using System.Security.Claims;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models;
using DevDialogue.Api.Security;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Caching.Memory;

namespace DevDialogue.Api.Controllers;

public sealed class LeaderboardCacheState
{
    private long _version;

    public long Version => Interlocked.Read(ref _version);

    public void Invalidate()
    {
        Interlocked.Increment(ref _version);
    }
}

[ApiController]
[Route("api/[controller]")]
[Authorize]
public class LeaderboardController : ControllerBase
{
    private sealed record CachedLeaderboardEntry(
        Guid UserId,
        int Rank,
        string Nickname,
        double AverageScore,
        int CompletedInterviews,
        int BestScore
    );

    public sealed record LeaderboardEntryDto(
        int Rank,
        string Nickname,
        double AverageScore,
        int CompletedInterviews,
        int BestScore
    );

    public sealed record LeaderboardResponseDto(
        IReadOnlyList<LeaderboardEntryDto> Items,
        LeaderboardEntryDto? MyEntry,
        int TotalCount,
        int Page,
        int PageSize,
        int TotalPages,
        int MinCompletedInterviews
    );

    private readonly AppDbContext _context;
    private readonly IMemoryCache _cache;
    private readonly LeaderboardCacheState _cacheState;
    private readonly IConfiguration _configuration;

    public LeaderboardController(
        AppDbContext context,
        IMemoryCache cache,
        LeaderboardCacheState cacheState,
        IConfiguration configuration)
    {
        _context = context;
        _cache = cache;
        _cacheState = cacheState;
        _configuration = configuration;
    }

    [HttpGet]
    public async Task<ActionResult<LeaderboardResponseDto>> GetLeaderboard(
        [FromQuery] string? direction = null,
        [FromQuery] string? level = null,
        [FromQuery] string? period = "all",
        [FromQuery] int page = 1,
        [FromQuery] int pageSize = 20,
        CancellationToken cancellationToken = default)
    {
        var normalizedDirection = (direction ?? string.Empty).Trim().ToLowerInvariant();
        if (!string.IsNullOrEmpty(normalizedDirection) &&
            !SupportedOptions.Directions.Contains(normalizedDirection, StringComparer.OrdinalIgnoreCase))
        {
            return BadRequest(new { error = "Invalid direction filter.", code = "INVALID_FILTER" });
        }

        var normalizedLevel = (level ?? string.Empty).Trim().ToLowerInvariant();
        if (!string.IsNullOrEmpty(normalizedLevel) &&
            !SupportedOptions.Levels.Contains(normalizedLevel, StringComparer.OrdinalIgnoreCase))
        {
            return BadRequest(new { error = "Invalid level filter.", code = "INVALID_FILTER" });
        }

        var normalizedPeriod = string.IsNullOrWhiteSpace(period)
            ? "all"
            : period.Trim().ToLowerInvariant();
        if (normalizedPeriod != "all" && normalizedPeriod != "week")
        {
            return BadRequest(new { error = "Invalid period filter. Use 'all' or 'week'.", code = "INVALID_FILTER" });
        }

        page = Math.Max(1, page);
        pageSize = Math.Clamp(pageSize, 1, 100);

        var minCompleted = Math.Max(1, _configuration.GetValue<int?>("Leaderboard:MinCompletedInterviews") ?? 1);
        var minPassingScore = Math.Clamp(_configuration.GetValue<int?>("Leaderboard:MinPassingScore") ?? 50, 0, 100);
        var cacheSeconds = Math.Clamp(_configuration.GetValue<int?>("Leaderboard:CacheSeconds") ?? 45, 30, 60);

        var cacheKey = $"lb:v{_cacheState.Version}:{normalizedDirection}:{normalizedLevel}:{normalizedPeriod}:{minCompleted}:{minPassingScore}";
        if (!_cache.TryGetValue(cacheKey, out List<CachedLeaderboardEntry>? rankedList) || rankedList == null)
        {
            var query = _context.Interviews
                .AsNoTracking()
                .Where(i => i.Status == "completed"
                            && i.Score != null
                            && i.Score >= minPassingScore
                            && i.User != null
                            && i.User.LeaderboardOptIn
                            && i.User.Nickname != null
                            && i.User.Nickname != string.Empty);

            if (!string.IsNullOrEmpty(normalizedDirection))
            {
                query = query.Where(i => i.Direction == normalizedDirection);
            }

            if (!string.IsNullOrEmpty(normalizedLevel))
            {
                query = query.Where(i => i.Level == normalizedLevel);
            }

            if (normalizedPeriod == "week")
            {
                var cutoffUtc = DateTime.UtcNow.AddDays(-7);
                query = query.Where(i => i.CreatedAt >= cutoffUtc);
            }

            // Single aggregated query without N+1 calls
            var aggregated = await query
                .GroupBy(i => new { i.UserId, i.User!.Nickname })
                .Select(g => new
                {
                    g.Key.UserId,
                    Nickname = g.Key.Nickname!,
                    AverageScore = g.Average(x => (double)x.Score!.Value),
                    CompletedInterviews = g.Count(),
                    BestScore = g.Max(x => x.Score!.Value)
                })
                .Where(x => x.CompletedInterviews >= minCompleted)
                .OrderByDescending(x => x.AverageScore)
                .ThenByDescending(x => x.CompletedInterviews)
                .ThenBy(x => x.UserId)
                .ToListAsync(cancellationToken);

            rankedList = aggregated
                .Select((row, index) => new CachedLeaderboardEntry(
                    row.UserId,
                    index + 1,
                    row.Nickname,
                    Math.Round(row.AverageScore, 1, MidpointRounding.AwayFromZero),
                    row.CompletedInterviews,
                    row.BestScore))
                .ToList();

            _cache.Set(cacheKey, rankedList, TimeSpan.FromSeconds(cacheSeconds));
        }

        var totalCount = rankedList.Count;
        var totalPages = totalCount == 0 ? 0 : (int)Math.Ceiling(totalCount / (double)pageSize);

        var items = rankedList
            .Skip((page - 1) * pageSize)
            .Take(pageSize)
            .Select(e => new LeaderboardEntryDto(
                e.Rank,
                e.Nickname,
                e.AverageScore,
                e.CompletedInterviews,
                e.BestScore))
            .ToList();

        LeaderboardEntryDto? myEntry = null;
        var currentUserId = User.GetUserId();
        var myRow = rankedList.FirstOrDefault(e => e.UserId == currentUserId);
        if (myRow != null)
        {
            myEntry = new LeaderboardEntryDto(
                myRow.Rank,
                myRow.Nickname,
                myRow.AverageScore,
                myRow.CompletedInterviews,
                myRow.BestScore);
        }

        return Ok(new LeaderboardResponseDto(
            items,
            myEntry,
            totalCount,
            page,
            pageSize,
            totalPages,
            minCompleted));
    }
}
