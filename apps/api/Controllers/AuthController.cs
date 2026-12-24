using System.Text.Json;
using System.Text.RegularExpressions;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;
using DevDialogue.Api.Security;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;

namespace DevDialogue.Api.Controllers;

[ApiController]
[Route("api/[controller]")]
[Authorize]
public class AuthController : ControllerBase
{
    private static readonly Regex NicknameRegex = new(@"^[a-zA-Z0-9_-]{3,20}$", RegexOptions.Compiled);

    private readonly AppDbContext _context;
    private readonly ILogger<AuthController> _logger;

    public AuthController(AppDbContext context, ILogger<AuthController> logger)
    {
        _context = context;
        _logger = logger;
    }

    [HttpGet("me")]
    public async Task<ActionResult<AuthMeDto>> GetMe(
        [FromServices] LeaderboardCacheState leaderboardCache,
        CancellationToken cancellationToken)
    {
        var userId = User.GetUserId();
        var email = User.GetUserEmail();

        var user = await _context.Users.FirstOrDefaultAsync(u => u.Id == userId, cancellationToken);

        if (user == null)
        {
            var rawName = ExtractDisplayNameFromClaims();
            string? initialNickname = null;
            var initialOptIn = false;

            if (!string.IsNullOrEmpty(rawName) && NicknameRegex.IsMatch(rawName))
            {
                var lowerTarget = rawName.ToLowerInvariant();
                var taken = await _context.Users
                    .AsNoTracking()
                    .AnyAsync(u => u.Nickname != null && u.Nickname.ToLower() == lowerTarget, cancellationToken);
                if (!taken)
                {
                    initialNickname = rawName;
                    initialOptIn = true;
                }
            }

            // Self-healing: create profile if first login and seed nickname + leaderboard opt-in
            // when the user already registered with a valid nickname.
            user = new User
            {
                Id = userId,
                Email = string.IsNullOrEmpty(email) ? "user@example.com" : email,
                FullName = rawName,
                Nickname = initialNickname,
                LeaderboardOptIn = initialOptIn,
                Role = "user",
                DailyInterviewsCount = 0,
                CreatedAt = DateTime.UtcNow,
                UpdatedAt = DateTime.UtcNow
            };

            _context.Users.Add(user);
            await _context.SaveChangesAsync(cancellationToken);
            if (initialOptIn)
            {
                leaderboardCache.Invalidate();
            }
            _logger.LogInformation("Created new user record for {UserId} (leaderboardOptIn={OptIn})", userId, initialOptIn);
        }

        return Ok(new AuthMeDto(
            user.Id,
            user.Email,
            user.FullName,
            user.Nickname,
            user.AvatarUrl,
            user.Role,
            user.LeaderboardOptIn
        ));
    }

    private string? ExtractDisplayNameFromClaims()
    {
        var nameClaim = User.FindFirst("name")?.Value?.Trim();
        if (!string.IsNullOrEmpty(nameClaim))
        {
            return nameClaim;
        }

        var metaClaim = User.FindFirst("user_metadata")?.Value;
        if (!string.IsNullOrEmpty(metaClaim))
        {
            try
            {
                using var doc = JsonDocument.Parse(metaClaim);
                if (doc.RootElement.ValueKind == JsonValueKind.Object)
                {
                    if (doc.RootElement.TryGetProperty("full_name", out var fn) && fn.ValueKind == JsonValueKind.String)
                    {
                        var val = fn.GetString()?.Trim();
                        if (!string.IsNullOrEmpty(val)) return val;
                    }
                    if (doc.RootElement.TryGetProperty("nickname", out var nick) && nick.ValueKind == JsonValueKind.String)
                    {
                        var val = nick.GetString()?.Trim();
                        if (!string.IsNullOrEmpty(val)) return val;
                    }
                }
            }
            catch (JsonException)
            {
                // Ignore malformed metadata claim
            }
        }

        return null;
    }

    [HttpPut("profile")]
    public async Task<ActionResult<AuthMeDto>> UpdateProfile(
        [FromBody] UpdateProfileDto request,
        [FromServices] LeaderboardCacheState leaderboardCache,
        CancellationToken cancellationToken)
    {
        var userId = User.GetUserId();
        var user = await _context.Users.FirstOrDefaultAsync(u => u.Id == userId, cancellationToken);
        if (user == null)
        {
            return NotFound(new { error = "User profile not found.", code = "USER_NOT_FOUND" });
        }

        var trimmedNickname = request.Nickname?.Trim();
        var normalizedNickname = string.IsNullOrEmpty(trimmedNickname) ? null : trimmedNickname;

        if (normalizedNickname != null && !NicknameRegex.IsMatch(normalizedNickname))
        {
            return BadRequest(new
            {
                error = "Nickname must be 3 to 20 characters using English letters, digits, '_' or '-' (no spaces allowed).",
                code = "INVALID_NICKNAME"
            });
        }

        if (request.LeaderboardOptIn && normalizedNickname == null)
        {
            return BadRequest(new
            {
                error = "A public nickname is required to participate in the leaderboard.",
                code = "NICKNAME_REQUIRED"
            });
        }

        if (normalizedNickname != null)
        {
            var lowerTarget = normalizedNickname.ToLowerInvariant();
            var taken = await _context.Users
                .AsNoTracking()
                .AnyAsync(
                    u => u.Id != userId && u.Nickname != null && u.Nickname.ToLower() == lowerTarget,
                    cancellationToken);
            if (taken)
            {
                return Conflict(new
                {
                    error = "This nickname is already taken.",
                    code = "NICKNAME_TAKEN"
                });
            }
        }

        user.Nickname = normalizedNickname;
        user.LeaderboardOptIn = request.LeaderboardOptIn;
        user.UpdatedAt = DateTime.UtcNow;

        await _context.SaveChangesAsync(cancellationToken);
        leaderboardCache.Invalidate();

        return Ok(new AuthMeDto(
            user.Id,
            user.Email,
            user.FullName,
            user.Nickname,
            user.AvatarUrl,
            user.Role,
            user.LeaderboardOptIn
        ));
    }
}
