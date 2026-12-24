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
[AllowAnonymous]
public class LeaderboardController : ControllerBase
{
    private sealed record CachedLeaderboardEntry(
        Guid UserId,
        int Rank,
        string Nickname,
        double AverageScore,
        int CompletedInterviews,
        int BestScore,
        double PrimaryScore,
        int AchievementsCount,
        int AchievementPoints,
        int CurrentStreak,
        int BestStreak,
        int QuizTotalAnswers
    );

    public sealed record LeaderboardEntryDto(
        int Rank,
        string Nickname,
        double AverageScore,
        int CompletedInterviews,
        int BestScore,
        double PrimaryScore,
        int AchievementsCount,
        int AchievementPoints,
        int CurrentStreak,
        int BestStreak,
        int QuizTotalAnswers
    );

    public sealed record LeaderboardResponseDto(
        IReadOnlyList<LeaderboardEntryDto> Items,
        LeaderboardEntryDto? MyEntry,
        int TotalCount,
        int Page,
        int PageSize,
        int TotalPages,
        int MinCompletedInterviews,
        string Mode,
        int TotalAchievements,
        int MaxAchievementPoints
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
        [FromQuery] string? mode = "overall",
        [FromQuery] string? direction = null,
        [FromQuery] string? level = null,
        [FromQuery] string? period = "all",
        [FromQuery] int page = 1,
        [FromQuery] int pageSize = 20,
        CancellationToken cancellationToken = default)
    {
        var normalizedMode = string.IsNullOrWhiteSpace(mode)
            ? "overall"
            : mode.Trim().ToLowerInvariant();
        if (normalizedMode != "overall" && normalizedMode != "interviews" &&
            normalizedMode != "streaks" && normalizedMode != "achievements")
        {
            return BadRequest(new { error = "Invalid mode filter. Use 'overall', 'interviews', 'streaks', or 'achievements'.", code = "INVALID_FILTER" });
        }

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

        var cacheKey = $"lb:v{_cacheState.Version}:{normalizedMode}:{normalizedDirection}:{normalizedLevel}:{normalizedPeriod}:{minCompleted}:{minPassingScore}";
        if (!_cache.TryGetValue(cacheKey, out (List<CachedLeaderboardEntry> Ranked, int MaxPoints) cachedPayload))
        {
            // Dynamic rarity weights across all real registered users (excluding any demo emails)
            var totalActiveUsers = await _context.Users
                .AsNoTracking()
                .Where(u => u.Email != "admin@devdialogue.local" && u.Email != "candidate@devdialogue.local")
                .CountAsync(cancellationToken);

            var rawAchCounts = await _context.UserAchievements
                .AsNoTracking()
                .GroupBy(a => a.AchievementId)
                .Select(g => new { Id = g.Key, Count = g.Count() })
                .ToListAsync(cancellationToken);
            var countsById = rawAchCounts.ToDictionary(x => x.Id, x => x.Count, StringComparer.OrdinalIgnoreCase);
            var (_, pointsMap, _, _, maxPossiblePoints) =
                AchievementCatalog.ComputeStats(countsById, totalActiveUsers);

            // 2. Opted-in users with public nicknames
            var optedInUsers = await _context.Users
                .AsNoTracking()
                .Where(u => u.LeaderboardOptIn && u.Nickname != null && u.Nickname != string.Empty)
                .Select(u => new
                {
                    u.Id,
                    Nickname = u.Nickname!,
                    u.QuizCurrentStreak,
                    u.QuizBestStreak,
                    u.QuizTotalAnswers
                })
                .ToListAsync(cancellationToken);

            var optedInIds = optedInUsers.Select(u => u.Id).ToHashSet();

            // 3. Aggregated passing interviews
            var ivQuery = _context.Interviews
                .AsNoTracking()
                .Where(i => i.Status == "completed"
                            && i.Score != null
                            && i.Score >= minPassingScore
                            && optedInIds.Contains(i.UserId));

            if (normalizedMode == "interviews" || normalizedMode == "overall")
            {
                if (!string.IsNullOrEmpty(normalizedDirection))
                {
                    ivQuery = ivQuery.Where(i => i.Direction == normalizedDirection);
                }
                if (!string.IsNullOrEmpty(normalizedLevel))
                {
                    ivQuery = ivQuery.Where(i => i.Level == normalizedLevel);
                }
                if (normalizedPeriod == "week")
                {
                    var cutoffUtc = DateTime.UtcNow.AddDays(-7);
                    ivQuery = ivQuery.Where(i => i.CreatedAt >= cutoffUtc);
                }
            }

            var ivByUser = (await ivQuery
                .GroupBy(i => i.UserId)
                .Select(g => new
                {
                    UserId = g.Key,
                    AverageScore = g.Average(x => (double)x.Score!.Value),
                    CompletedInterviews = g.Count(),
                    BestScore = g.Max(x => x.Score!.Value)
                })
                .ToListAsync(cancellationToken))
                .ToDictionary(x => x.UserId);

            // 4. Achievements unlocked per opted-in user
            var userAchievements = await _context.UserAchievements
                .AsNoTracking()
                .Where(a => optedInIds.Contains(a.UserId))
                .Select(a => new { a.UserId, a.AchievementId })
                .ToListAsync(cancellationToken);

            var achStatsByUser = userAchievements
                .GroupBy(a => a.UserId)
                .ToDictionary(
                    g => g.Key,
                    g =>
                    {
                        var distinctIds = g.Select(x => x.AchievementId).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
                        var pts = distinctIds.Sum(id => pointsMap.TryGetValue(id, out var p) ? p : 0);
                        return (Count: distinctIds.Count, Points: pts);
                    });

            // 5. Build rows per requested mode
            var rows = new List<CachedLeaderboardEntry>(optedInUsers.Count);
            foreach (var u in optedInUsers)
            {
                ivByUser.TryGetValue(u.Id, out var iv);
                achStatsByUser.TryGetValue(u.Id, out var ach);

                var avg = iv != null ? Math.Round(iv.AverageScore, 1, MidpointRounding.AwayFromZero) : 0.0;
                var completed = iv?.CompletedInterviews ?? 0;
                var best = iv?.BestScore ?? 0;
                var achCount = ach.Count;
                var achPts = ach.Points;
                var achNormalized = maxPossiblePoints > 0
                    ? Math.Clamp(achPts * 100.0 / maxPossiblePoints, 0.0, 100.0)
                    : 0.0;

                double primaryScore;
                bool include;

                switch (normalizedMode)
                {
                    case "interviews":
                        include = completed >= minCompleted;
                        primaryScore = avg;
                        break;
                    case "streaks":
                        include = u.QuizBestStreak > 0 || u.QuizCurrentStreak > 0 || u.QuizTotalAnswers > 0;
                        primaryScore = u.QuizBestStreak;
                        break;
                    case "achievements":
                        include = achCount > 0;
                        primaryScore = achPts;
                        break;
                    default: // "overall" = 70% interviews + 30% rarity-weighted achievements
                        include = completed >= minCompleted || achCount > 0 || u.QuizBestStreak > 0;
                        primaryScore = Math.Round(avg * 0.7 + achNormalized * 0.3, 1, MidpointRounding.AwayFromZero);
                        break;
                }

                if (!include)
                {
                    continue;
                }

                rows.Add(new CachedLeaderboardEntry(
                    u.Id,
                    0,
                    u.Nickname,
                    avg,
                    completed,
                    best,
                    primaryScore,
                    achCount,
                    achPts,
                    u.QuizCurrentStreak,
                    u.QuizBestStreak,
                    u.QuizTotalAnswers));
            }

            IOrderedEnumerable<CachedLeaderboardEntry> ordered = normalizedMode switch
            {
                "interviews" => rows
                    .OrderByDescending(r => r.AverageScore)
                    .ThenByDescending(r => r.CompletedInterviews)
                    .ThenByDescending(r => r.BestScore),
                "streaks" => rows
                    .OrderByDescending(r => r.BestStreak)
                    .ThenByDescending(r => r.CurrentStreak)
                    .ThenByDescending(r => r.QuizTotalAnswers),
                "achievements" => rows
                    .OrderByDescending(r => r.AchievementsCount)
                    .ThenByDescending(r => r.AchievementPoints)
                    .ThenByDescending(r => r.AverageScore),
                _ => rows
                    .OrderByDescending(r => r.PrimaryScore)
                    .ThenByDescending(r => r.AverageScore)
                    .ThenByDescending(r => r.AchievementPoints)
            };

            var ranked = ordered
                .ThenBy(r => r.UserId)
                .Select((r, idx) => r with { Rank = idx + 1 })
                .ToList();

            cachedPayload = (ranked, maxPossiblePoints);
            _cache.Set(cacheKey, cachedPayload, TimeSpan.FromSeconds(cacheSeconds));
        }

        var rankedList = cachedPayload.Ranked;
        var maxPoints = cachedPayload.MaxPoints;
        var totalCount = rankedList.Count;
        var totalPages = totalCount == 0 ? 0 : (int)Math.Ceiling(totalCount / (double)pageSize);

        static LeaderboardEntryDto ToDto(CachedLeaderboardEntry e) => new(
            e.Rank,
            e.Nickname,
            e.AverageScore,
            e.CompletedInterviews,
            e.BestScore,
            e.PrimaryScore,
            e.AchievementsCount,
            e.AchievementPoints,
            e.CurrentStreak,
            e.BestStreak,
            e.QuizTotalAnswers);

        var items = rankedList
            .Skip((page - 1) * pageSize)
            .Take(pageSize)
            .Select(ToDto)
            .ToList();

        var currentUserId = (User.Identity?.IsAuthenticated == true) ? User.GetUserId() : Guid.Empty;
        var myRow = currentUserId != Guid.Empty ? rankedList.FirstOrDefault(e => e.UserId == currentUserId) : null;
        var myEntry = myRow != null ? ToDto(myRow) : null;

        return Ok(new LeaderboardResponseDto(
            items,
            myEntry,
            totalCount,
            page,
            pageSize,
            totalPages,
            minCompleted,
            normalizedMode,
            AchievementCatalog.All.Count,
            maxPoints));
    }
}
