using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Entities;
using DevDialogue.Api.Security;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Caching.Memory;

namespace DevDialogue.Api.Controllers;

public static class AchievementCatalog
{
    public sealed record Definition(string Id, int BasePoints);

    // Mirrors apps/desktop/src/services/AchievementService.cpp catalog.
    public static readonly IReadOnlyList<Definition> All = new[]
    {
        new Definition("explorer",          10),
        new Definition("first_card",        10),
        new Definition("ten_cards",         20),
        new Definition("deck_master",       35),
        new Definition("polymath",          35),
        new Definition("prep_analyzer",     10),
        new Definition("plan_builder",      20),
        new Definition("plan_finisher",     35),
        new Definition("daily_habit",       10),
        new Definition("streak_3",          35),
        new Definition("first_interview",   20),
        new Definition("interview_veteran", 50),
        new Definition("high_scorer",       50),
        new Definition("track_challenger",  35),
    };

    public static readonly IReadOnlyDictionary<string, Definition> ById =
        All.ToDictionary(d => d.Id, StringComparer.OrdinalIgnoreCase);

    public static readonly HashSet<string> ValidIds =
        All.Select(d => d.Id).ToHashSet(StringComparer.OrdinalIgnoreCase);

    public static string TierForPoints(int points) => points switch
    {
        >= 50 => "epic",
        >= 35 => "rare",
        >= 20 => "uncommon",
        _ => "common"
    };

    public static (int Points, string Tier) RarityFor(string id, double percent, int totalActiveUsers)
    {
        // Only switch from curated difficulty tiers to live rarity once we have
        // enough active synced users for percentages to be statistically meaningful.
        if (totalActiveUsers < 3)
        {
            var basePts = ById.TryGetValue(id, out var def) ? def.BasePoints : 15;
            return (basePts, TierForPoints(basePts));
        }

        if (percent < 10.0)  return (50, "epic");
        if (percent < 30.0)  return (35, "rare");
        if (percent < 60.0)  return (20, "uncommon");
        return (10, "common");
    }

    public static (Dictionary<string, double> Percentages, Dictionary<string, int> Points, Dictionary<string, string> Tiers, int TotalActiveUsers, int MaxPossiblePoints)
        ComputeStats(IReadOnlyDictionary<string, int> countsById, int totalActiveUsers)
    {
        var percentages = new Dictionary<string, double>(StringComparer.OrdinalIgnoreCase);
        var points = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        var tiers = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var maxPossible = 0;

        foreach (var def in All)
        {
            countsById.TryGetValue(def.Id, out var count);
            var pct = totalActiveUsers > 0
                ? Math.Clamp(Math.Round(count * 100.0 / totalActiveUsers, 1, MidpointRounding.AwayFromZero), 0.0, 100.0)
                : 0.0;
            var (pts, tier) = RarityFor(def.Id, pct, totalActiveUsers);

            percentages[def.Id] = pct;
            points[def.Id] = pts;
            tiers[def.Id] = tier;
            maxPossible += pts;
        }

        return (percentages, points, tiers, totalActiveUsers, Math.Max(1, maxPossible));
    }
}

[ApiController]
[Route("api/[controller]")]
public class AchievementsController : ControllerBase
{
    public sealed record AchievementSyncRequest(
        IReadOnlyList<string>? UnlockedIds,
        Dictionary<string, string>? UnlockedDates,
        int CurrentStreak = 0,
        int BestStreak = 0,
        int TotalQuizAnswers = 0,
        string? LastAnsweredDate = null
    );

    public sealed record AchievementHolderDto(
        string Nickname,
        string UnlockedAt
    );

    public sealed record AchievementStatItem(
        string Id,
        int UnlockedCount,
        double Percent,
        int Points,
        string Tier,
        IReadOnlyList<AchievementHolderDto> Holders
    );

    public sealed record AchievementStatsResponse(
        int TotalActiveUsers,
        int TotalAchievements,
        int MaxPossiblePoints,
        Dictionary<string, double> Percentages,
        Dictionary<string, int> Points,
        Dictionary<string, string> Tiers,
        IReadOnlyList<AchievementStatItem> Items
    );

    private readonly AppDbContext _context;
    private readonly IMemoryCache _cache;
    private readonly LeaderboardCacheState _leaderboardCache;

    public AchievementsController(
        AppDbContext context,
        IMemoryCache cache,
        LeaderboardCacheState leaderboardCache)
    {
        _context = context;
        _cache = cache;
        _leaderboardCache = leaderboardCache;
    }

    [HttpGet("stats")]
    [AllowAnonymous]
    public async Task<ActionResult<AchievementStatsResponse>> GetStats(CancellationToken cancellationToken)
    {
        var cacheKey = $"ach:stats:v{_leaderboardCache.Version}";
        if (_cache.TryGetValue(cacheKey, out AchievementStatsResponse? cached) && cached != null)
        {
            return Ok(cached);
        }

        // Smart denominator: ALL real registered users (excluding any demo emails),
        // even if they haven't unlocked any achievement yet.
        var totalActiveUsers = await _context.Users
            .AsNoTracking()
            .Where(u => u.Email != "admin@devdialogue.local" && u.Email != "candidate@devdialogue.local")
            .CountAsync(cancellationToken);

        var rawCounts = await _context.UserAchievements
            .AsNoTracking()
            .GroupBy(a => a.AchievementId)
            .Select(g => new { Id = g.Key, Count = g.Count() })
            .ToListAsync(cancellationToken);

        var countsById = rawCounts.ToDictionary(x => x.Id, x => x.Count, StringComparer.OrdinalIgnoreCase);
        var (percentages, points, tiers, activeBase, maxPossible) =
            AchievementCatalog.ComputeStats(countsById, totalActiveUsers);

        // Public holders (only opted-in users with a public nickname — never expose emails/IDs)
        var rawHolders = await _context.UserAchievements
            .AsNoTracking()
            .Where(a => a.User != null
                        && a.User.LeaderboardOptIn
                        && a.User.Nickname != null
                        && a.User.Nickname != string.Empty)
            .OrderByDescending(a => a.UnlockedAt)
            .Select(a => new
            {
                a.AchievementId,
                Nickname = a.User!.Nickname!,
                a.UnlockedAt
            })
            .ToListAsync(cancellationToken);

        var holdersById = rawHolders
            .GroupBy(h => h.AchievementId, StringComparer.OrdinalIgnoreCase)
            .ToDictionary(
                g => g.Key,
                g => (IReadOnlyList<AchievementHolderDto>)g
                    .Take(25)
                    .Select(h => new AchievementHolderDto(
                        h.Nickname,
                        h.UnlockedAt.ToString("yyyy-MM-dd")))
                    .ToList(),
                StringComparer.OrdinalIgnoreCase);

        var items = AchievementCatalog.All
            .Select(def =>
            {
                countsById.TryGetValue(def.Id, out var c);
                holdersById.TryGetValue(def.Id, out var hList);
                return new AchievementStatItem(
                    def.Id,
                    c,
                    percentages[def.Id],
                    points[def.Id],
                    tiers[def.Id],
                    hList ?? Array.Empty<AchievementHolderDto>());
            })
            .ToList();

        var response = new AchievementStatsResponse(
            activeBase,
            AchievementCatalog.All.Count,
            maxPossible,
            percentages,
            points,
            tiers,
            items);

        _cache.Set(cacheKey, response, TimeSpan.FromSeconds(60));
        return Ok(response);
    }

    [HttpPost("sync")]
    [Authorize]
    public async Task<ActionResult<AchievementStatsResponse>> Sync(
        [FromBody] AchievementSyncRequest request,
        CancellationToken cancellationToken)
    {
        var userId = User.GetUserId();
        var user = await _context.Users.FirstOrDefaultAsync(u => u.Id == userId, cancellationToken);
        if (user == null)
        {
            return NotFound(new { error = "User profile not found.", code = "USER_NOT_FOUND" });
        }

        var changed = false;

        // 1. Idempotently insert any newly unlocked valid achievements
        var requestedIds = (request.UnlockedIds ?? Array.Empty<string>())
            .Select(id => (id ?? string.Empty).Trim().ToLowerInvariant())
            .Where(id => AchievementCatalog.ValidIds.Contains(id))
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .ToList();

        if (requestedIds.Count > 0)
        {
            var existingIds = await _context.UserAchievements
                .Where(a => a.UserId == userId)
                .Select(a => a.AchievementId)
                .ToListAsync(cancellationToken);
            var existingSet = existingIds.ToHashSet(StringComparer.OrdinalIgnoreCase);

            foreach (var achId in requestedIds)
            {
                if (existingSet.Contains(achId))
                {
                    continue;
                }

                var unlockedAt = DateTime.UtcNow;
                if (request.UnlockedDates != null &&
                    request.UnlockedDates.TryGetValue(achId, out var dateStr) &&
                    DateTime.TryParse(dateStr, out var parsed))
                {
                    unlockedAt = DateTime.SpecifyKind(parsed.Date, DateTimeKind.Utc);
                }

                _context.UserAchievements.Add(new UserAchievement
                {
                    UserId = userId,
                    AchievementId = achId,
                    UnlockedAt = unlockedAt
                });
                changed = true;
            }
        }

        // 2. Sync daily quiz streak (best streak & total answers never regress)
        var safeCurrent = Math.Clamp(request.CurrentStreak, 0, 10000);
        var safeBest = Math.Clamp(Math.Max(request.BestStreak, safeCurrent), 0, 10000);
        var safeTotal = Math.Clamp(request.TotalQuizAnswers, 0, 100000);
        var safeDate = string.IsNullOrWhiteSpace(request.LastAnsweredDate)
            ? null
            : request.LastAnsweredDate.Trim()[..Math.Min(16, request.LastAnsweredDate.Trim().Length)];

        if (user.QuizCurrentStreak != safeCurrent)
        {
            user.QuizCurrentStreak = safeCurrent;
            changed = true;
        }
        if (safeBest > user.QuizBestStreak)
        {
            user.QuizBestStreak = safeBest;
            changed = true;
        }
        if (safeTotal > user.QuizTotalAnswers)
        {
            user.QuizTotalAnswers = safeTotal;
            changed = true;
        }
        if (!string.IsNullOrEmpty(safeDate) && !string.Equals(user.QuizLastAnsweredDate, safeDate, StringComparison.Ordinal))
        {
            user.QuizLastAnsweredDate = safeDate;
            changed = true;
        }

        if (changed)
        {
            user.UpdatedAt = DateTime.UtcNow;
            await _context.SaveChangesAsync(cancellationToken);
            _leaderboardCache.Invalidate();
        }

        return await GetStats(cancellationToken);
    }
}

