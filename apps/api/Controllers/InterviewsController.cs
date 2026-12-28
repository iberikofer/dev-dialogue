using System.Collections.Concurrent;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using DevDialogue.Api.Data;
using DevDialogue.Api.Helpers;
using DevDialogue.Api.Models;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;
using DevDialogue.Api.Security;
using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;

namespace DevDialogue.Api.Controllers;

[ApiController]
[Route("api/[controller]")]
[Authorize]
public class InterviewsController : ControllerBase
{
    private readonly AppDbContext _context;
    private readonly IAiService _aiService;
    // Optional so tests can run the interview flow without starting local model or 3D servers.
    private readonly LocalModelManager? _localModelManager;
    private readonly AvatarSpeechService? _avatarSpeech;
    private readonly IConfiguration _config;
    private readonly ILogger<InterviewsController> _logger;
    private readonly UserProfileService? _userProfile;

    public InterviewsController(
        AppDbContext context,
        IAiService aiService,
        LocalModelManager? localModelManager,
        AvatarSpeechService? avatarSpeech,
        IConfiguration config,
        ILogger<InterviewsController> logger,
        UserProfileService? userProfile = null)
    {
        _context = context;
        _aiService = aiService;
        _localModelManager = localModelManager;
        _avatarSpeech = avatarSpeech;
        _config = config;
        _logger = logger;
        _userProfile = userProfile;
    }

    [HttpPost]
    public async Task<ActionResult<CreateInterviewResponseDto>> CreateInterview([FromBody] CreateInterviewDto dto)
    {
        // Валідація мови: якщо мову не підтримується/не знайдено -> 404 Not Found
        if (!SupportedOptions.Languages.Contains(dto.Language.ToLowerInvariant()))
        {
            return NotFound(new
            {
                error = $"Language '{dto.Language}' not found. Supported languages: {string.Join(", ", SupportedOptions.Languages)}",
                code = "LANGUAGE_NOT_FOUND"
            });
        }

        // Валідація напрямку
        if (!SupportedOptions.Directions.Contains(dto.Direction.ToLowerInvariant()))
        {
            return BadRequest(new
            {
                error = $"Invalid direction '{dto.Direction}'. Supported: {string.Join(", ", SupportedOptions.Directions)}",
                code = "INVALID_DIRECTION"
            });
        }

        // Валідація рівня
        if (!SupportedOptions.Levels.Contains(dto.Level.ToLowerInvariant()))
        {
            return BadRequest(new
            {
                error = $"Invalid level '{dto.Level}'. Supported: {string.Join(", ", SupportedOptions.Levels)}",
                code = "INVALID_LEVEL"
            });
        }

        var modelReadyTask = _localModelManager != null
            ? _localModelManager.EnsureReadyForInterviewAsync()
            : Task.FromResult(true);

        // Kick off 3D avatar/TTS servers in background so they never block interview creation latency.
        if (_avatarSpeech != null)
        {
            _ = Task.Run(async () =>
            {
                try { await _avatarSpeech.Ensure3DServersRunningAsync(forceRestart: false); }
                catch { /* best-effort background warmup */ }
            });
        }

        if (!await modelReadyTask)
        {
            return BadRequest(new
            {
                error = $"Local AI model '{_localModelManager!.ModelName}' is not downloaded. Please download it before starting an interview.",
                code = "LOCAL_MODEL_REQUIRED",
                model = _localModelManager.ModelName
            });
        }

        var userId = User.GetUserId();
        var today = DateOnly.FromDateTime(DateTime.UtcNow);

        var user = await _context.Users.FirstOrDefaultAsync(u => u.Id == userId);
        if (user == null)
        {
            user = new User
            {
                Id = userId,
                Email = User.GetUserEmail(),
                Role = "user",
                DailyInterviewsCount = 0,
                LastInterviewDate = today
            };
            _context.Users.Add(user);
        }

        // Reset daily counter if it is a new day
        if (user.LastInterviewDate != today)
        {
            user.DailyInterviewsCount = 0;
            user.LastInterviewDate = today;
        }

        // Lookup starting topic from QuestionBank if available (exact level first, then direction fallback)
        var directionKey = dto.Direction.ToLowerInvariant();
        var levelKey = dto.Level.ToLowerInvariant();
        var seedQuestion = await _context.QuestionsBank
            .AsNoTracking()
            .Where(q => q.Direction == directionKey && q.Level == levelKey && q.IsActive)
            .OrderBy(_ => EF.Functions.Random())
            .FirstOrDefaultAsync()
            ?? await _context.QuestionsBank
                .AsNoTracking()
                .Where(q => q.Direction == directionKey && q.IsActive)
                .OrderBy(_ => EF.Functions.Random())
                .FirstOrDefaultAsync();

        var firstQuestion = await _aiService.GenerateFirstQuestionAsync(dto, seedQuestion?.Topic);

        var firstKind = _aiService.FirstMessageKind;
        var initialTranscript = new List<InterviewMessageDto>
        {
            new("assistant", firstQuestion, DateTime.UtcNow, Kind: firstKind)
        };
        var harnessSession = firstKind != null;

        var interview = new Interview
        {
            Id = Guid.NewGuid(),
            UserId = userId,
            Direction = dto.Direction.ToLowerInvariant(),
            Level = dto.Level.ToLowerInvariant(),
            Language = dto.Language.ToLowerInvariant(),
            Stage = "hard_skills",
            Status = "active",
            Transcript = JsonSerializer.Serialize(initialTranscript),
            // With the harness the intro is not a technical question.
            QuestionCount = harnessSession ? 0 : 1,
            AdaptiveMode = _userProfile?.GetProfile().AdaptiveMode ?? false,
            CreatedAt = DateTime.UtcNow,
            UpdatedAt = DateTime.UtcNow
        };

        _context.Interviews.Add(interview);
        user.DailyInterviewsCount++;
        user.UpdatedAt = DateTime.UtcNow;

        await _context.SaveChangesAsync();

        return Ok(new CreateInterviewResponseDto(
            interview.Id,
            firstQuestion,
            Emotion: "smile",
            ActionsSequence: ["Smile"],
            TotalQuestions: harnessSession ? InterviewHarness.TechnicalQuestions(_config) : null
        ));
    }

    [HttpGet]
    public async Task<ActionResult<PagedResult<InterviewSummaryDto>>> GetInterviews(
        [FromQuery] int page = 1,
        [FromQuery] int pageSize = 20,
        [FromQuery] bool includeArchived = false,
        [FromQuery] bool archivedOnly = false)
    {
        var userId = User.GetUserId();

        var queryBase = _context.Interviews
            .AsNoTracking()
            .Where(i => i.UserId == userId);

        if (archivedOnly)
        {
            queryBase = queryBase.Where(i => i.IsArchived);
        }
        else if (!includeArchived)
        {
            queryBase = queryBase.Where(i => !i.IsArchived);
        }

        var query = queryBase
            .OrderByDescending(i => i.CreatedAt)
            .ThenByDescending(i => i.Id)
            .Select(i => new InterviewSummaryDto(
                i.Id, i.UserId, i.Direction, i.Level, i.Language, 
                i.Stage, i.Status, i.Score, i.QuestionCount, 
                i.CreatedAt, i.UpdatedAt, i.AdaptiveMode ?? false,
                i.IsArchived, i.ArchivedAt
            ));

        var pagedResult = await query.ToPagedAsync(page, pageSize);

        return Ok(pagedResult);
    }

    [HttpGet("{id:guid}")]
    public async Task<ActionResult<InterviewDetailDto>> GetInterview(Guid id)
    {
        var userId = User.GetUserId();

        var interview = await _context.Interviews
            .AsNoTracking()
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);

        if (interview == null) return NotFound();

        if (string.Equals(interview.Status, "active", StringComparison.OrdinalIgnoreCase))
        {
            _ = _localModelManager?.EnsureReadyForInterviewAsync();
            _ = _avatarSpeech?.Ensure3DServersRunningAsync(forceRestart: false);
        }

        var transcript = JsonSerializer.Deserialize<List<InterviewMessageDto>>(interview.Transcript)
                         ?? new List<InterviewMessageDto>();

        InterviewFeedbackDto? feedback = null;
        if (!string.IsNullOrWhiteSpace(interview.Feedback))
        {
            feedback = JsonSerializer.Deserialize<InterviewFeedbackDto>(interview.Feedback);
            feedback = feedback is null ? null : OllamaAiService.RefreshFacts(
                InterviewHarness.RestoreFullAnswers(feedback, transcript), interview.Language == "uk");
        }

        int? questionNumber = null, totalQuestions = null, answeredQuestions = null;
        var awaitingNextAction = false;
        List<string>? suggestedActions = null;
        if (InterviewHarness.UsesKinds(transcript))
        {
            var progress = InterviewHarness.ReadProgress(transcript);
            totalQuestions = InterviewHarness.TechnicalQuestions(_config);
            questionNumber = progress.QuestionsAsked;
            answeredQuestions = progress.QuestionsAnswered;
            awaitingNextAction = progress.AwaitingFollowUp;
            suggestedActions = InterviewHarness.FollowUpActions(progress, totalQuestions.Value);
        }

        return Ok(new InterviewDetailDto(
            interview.Id,
            interview.UserId,
            interview.Direction,
            interview.Level,
            interview.Language,
            interview.Stage,
            interview.Status,
            interview.Score,
            interview.QuestionCount,
            transcript,
            feedback,
            interview.CreatedAt,
            interview.UpdatedAt,
            interview.AdaptiveMode ?? false,
            questionNumber,
            totalQuestions,
            answeredQuestions,
            awaitingNextAction,
            suggestedActions,
            interview.IsArchived,
            interview.ArchivedAt
        ));
    }

    [HttpPost("{id:guid}/archive")]
    public async Task<ActionResult<InterviewSummaryDto>> ArchiveInterview(Guid id)
    {
        var userId = User.GetUserId();
        var interview = await _context.Interviews
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);
        if (interview == null) return NotFound();

        if (!interview.IsArchived)
        {
            interview.IsArchived = true;
            interview.ArchivedAt = DateTime.UtcNow;
            interview.UpdatedAt = DateTime.UtcNow;
            await _context.SaveChangesAsync();
        }

        return Ok(new InterviewSummaryDto(
            interview.Id, interview.UserId, interview.Direction, interview.Level, interview.Language,
            interview.Stage, interview.Status, interview.Score, interview.QuestionCount,
            interview.CreatedAt, interview.UpdatedAt, interview.AdaptiveMode ?? false,
            interview.IsArchived, interview.ArchivedAt
        ));
    }

    [HttpPost("{id:guid}/unarchive")]
    public async Task<ActionResult<InterviewSummaryDto>> UnarchiveInterview(Guid id)
    {
        var userId = User.GetUserId();
        var interview = await _context.Interviews
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);
        if (interview == null) return NotFound();

        if (interview.IsArchived)
        {
            interview.IsArchived = false;
            interview.ArchivedAt = null;
            interview.UpdatedAt = DateTime.UtcNow;
            await _context.SaveChangesAsync();
        }

        return Ok(new InterviewSummaryDto(
            interview.Id, interview.UserId, interview.Direction, interview.Level, interview.Language,
            interview.Stage, interview.Status, interview.Score, interview.QuestionCount,
            interview.CreatedAt, interview.UpdatedAt, interview.AdaptiveMode ?? false,
            interview.IsArchived, interview.ArchivedAt
        ));
    }

    [HttpDelete("{id:guid}")]
    public async Task<IActionResult> DeleteInterview(
        Guid id,
        [FromServices] LeaderboardCacheState leaderboardCache)
    {
        var userId = User.GetUserId();
        var interview = await _context.Interviews
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);
        if (interview == null) return NotFound();

        _context.Interviews.Remove(interview);
        await _context.SaveChangesAsync();
        leaderboardCache.Invalidate();

        return NoContent();
    }

    [HttpPost("{id:guid}/message")]
    public async Task<ActionResult<SendMessageResponseDto>> SendMessage(Guid id, [FromBody] SendMessageDto dto)
    {
        var userId = User.GetUserId();

        var interview = await _context.Interviews
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);

        if (interview == null) return NotFound();

        if (string.Equals(interview.Status, "active", StringComparison.OrdinalIgnoreCase))
        {
            _ = _localModelManager?.EnsureReadyForInterviewAsync();
            _ = _avatarSpeech?.Ensure3DServersRunningAsync(forceRestart: false);
        }
        if (interview.Status != "active")
        {
            return BadRequest(new { error = "interview_not_active", message = "This interview has already concluded." });
        }

        var transcript = JsonSerializer.Deserialize<List<InterviewMessageDto>>(interview.Transcript)
                         ?? new List<InterviewMessageDto>();

        var action = dto.Action?.Trim().ToLowerInvariant();
        var isCandidateAnswer = string.IsNullOrEmpty(action) || action == "answer";

        if (isCandidateAnswer)
        {
            transcript.Add(new InterviewMessageDto("user", dto.Content, DateTime.UtcNow,
                Kind: dto.Voice ? InterviewHarness.Kinds.VoiceAnswer : null));
        }

        // Get AI evaluation, explanation, or next question
        var outcome = await _aiService.HandleTurnActionAsync(
            interview,
            transcript,
            action,
            HttpContext.RequestAborted);

        // Append AI response (preserving optional 4-criteria scores in transcript metadata)
        if (!string.IsNullOrWhiteSpace(outcome.Message))
        {
            transcript.Add(new InterviewMessageDto("assistant", outcome.Message, DateTime.UtcNow, outcome.StoredCriteria, outcome.Kind));
        }
        if (!string.IsNullOrWhiteSpace(outcome.FollowUpQuestion))
        {
            transcript.Add(new InterviewMessageDto("assistant", outcome.FollowUpQuestion, DateTime.UtcNow, Kind: InterviewHarness.Kinds.Question));
        }

        var replyText = string.IsNullOrWhiteSpace(outcome.FollowUpQuestion)
            ? outcome.Message
            : (string.IsNullOrWhiteSpace(outcome.Message) ? outcome.FollowUpQuestion : $"{outcome.Message}\n\n{outcome.FollowUpQuestion}");

        int? questionNumber = null, totalQuestions = null, answeredQuestions = null;
        if (InterviewHarness.UsesKinds(transcript))
        {
            var progress = InterviewHarness.ReadProgress(transcript);
            totalQuestions = InterviewHarness.TechnicalQuestions(_config);
            questionNumber = progress.QuestionsAsked;
            answeredQuestions = progress.QuestionsAnswered;
            interview.QuestionCount = progress.QuestionsAsked;
        }
        else
        {
            interview.QuestionCount = transcript.Count(m => m.Role == "user") + (outcome.AdvancesQuestion ? 1 : 0);
        }

        interview.Transcript = JsonSerializer.Serialize(transcript);
        interview.UpdatedAt = DateTime.UtcNow;

        await _context.SaveChangesAsync();

        return Ok(new SendMessageResponseDto(
            replyText,
            interview.QuestionCount,
            IsCompleted: false,
            AwaitingNextAction: outcome.AwaitingNextAction,
            LastScore: outcome.Score,
            CriteriaBreakdown: outcome.CriteriaBreakdown,
            SuggestedActions: outcome.SuggestedActions,
            Emotion: outcome.Emotion,
            ActionsSequence: outcome.ActionsSequence,
            UiCommands: outcome.UiCommands,
            QuestionNumber: questionNumber,
            TotalQuestions: totalQuestions,
            AnsweredQuestions: answeredQuestions
        ));
    }

    [HttpPost("{id:guid}/complete")]
    public async Task<ActionResult<CompleteInterviewResponseDto>> CompleteInterview(
        Guid id,
        [FromServices] MockAiService? fallbackAi = null)
    {
        var userId = User.GetUserId();

        var interview = await _context.Interviews
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);

        if (interview == null) return NotFound();

        if (string.Equals(interview.Status, "active", StringComparison.OrdinalIgnoreCase)
            && _localModelManager?.IsLocalModelRequired == true
            && !OperatingSystem.IsLinux())
        {
            _ = _localModelManager?.EnsureReadyForInterviewAsync();
            _ = _avatarSpeech?.Ensure3DServersRunningAsync(forceRestart: false);
        }
        if (interview.Status is "completed" or "abandoned" && !string.IsNullOrWhiteSpace(interview.Feedback))
        {
            var existingFeedback = JsonSerializer.Deserialize<InterviewFeedbackDto>(interview.Feedback)!;
            return Ok(new CompleteInterviewResponseDto(interview.Score ?? existingFeedback.Score, existingFeedback));
        }

        var transcript = JsonSerializer.Deserialize<List<InterviewMessageDto>>(interview.Transcript)
                         ?? new List<InterviewMessageDto>();

        // Persist current progress before calling external AI so transcript/count are safe.
        var userTurns = transcript.Count(m => string.Equals(m.Role, "user", StringComparison.OrdinalIgnoreCase));
        if (userTurns > interview.QuestionCount)
        {
            interview.QuestionCount = userTurns;
            interview.UpdatedAt = DateTime.UtcNow;
            await _context.SaveChangesAsync();
        }

        InterviewFeedbackDto feedback;
        try
        {
            using var aiTimeoutCts = CancellationTokenSource.CreateLinkedTokenSource(HttpContext.RequestAborted);
            aiTimeoutCts.CancelAfter(TimeSpan.FromSeconds(25));
            feedback = await _aiService.GenerateFeedbackAsync(interview, transcript, aiTimeoutCts.Token);
        }
        catch (Exception ex) when (ex is not OperationCanceledException || !HttpContext.RequestAborted.IsCancellationRequested)
        {
            _logger.LogWarning(ex, "AI feedback generation failed or timed out for interview {InterviewId}; using deterministic fallback.", id);
            feedback = fallbackAi != null
                ? await fallbackAi.GenerateFeedbackAsync(interview, transcript, CancellationToken.None)
                : new InterviewFeedbackDto(
                    Summary: "Interview completed. Fallback evaluation applied after AI timeout.",
                    Score: Math.Clamp(50 + userTurns * 8, 50, 85),
                    Strengths: new List<string> { "Completed interview session" },
                    Weaknesses: new List<string> { "Detailed AI feedback was unavailable at completion time" },
                    Recommendations: new List<RecommendationDto>(),
                    QuestionScores: new List<QuestionScoreDto>());
        }

        // A session with no answered technical question has nothing to score:
        // it is kept as abandoned so it does not pull the statistics down.
        var nothingAnswered = InterviewHarness.UsesKinds(transcript)
                              && InterviewHarness.ReadProgress(transcript).QuestionsAnswered == 0;
        interview.Status = nothingAnswered ? "abandoned" : "completed";
        interview.Feedback = JsonSerializer.Serialize(feedback);
        interview.Score = nothingAnswered ? null : feedback.Score;
        interview.UpdatedAt = DateTime.UtcNow;

        await _context.SaveChangesAsync();

        return Ok(new CompleteInterviewResponseDto(feedback.Score, feedback));
    }

    [HttpPost("sync")]
    [RequestSizeLimit(MaxSyncPayloadBytes)]
    public async Task<ActionResult<SyncInterviewResponseDto>> SyncInterview(
        [FromBody] SyncInterviewDto? dto,
        [FromServices] LeaderboardCacheState leaderboardCache,
        CancellationToken cancellationToken)
    {
        if (Request.ContentLength is > MaxSyncPayloadBytes)
        {
            return StatusCode(StatusCodes.Status413PayloadTooLarge, new
            {
                error = "Payload exceeds the 256 KB limit.",
                code = "PAYLOAD_TOO_LARGE"
            });
        }

        if (dto is null)
        {
            return BadRequest(new
            {
                error = "Request body is required.",
                code = "VALIDATION_ERROR",
                details = new[] { new { field = "body", rule = "required" } }
            });
        }

        var userId = User.GetUserId();
        if (!SyncRateLimiter.TryAcquire(userId))
        {
            return StatusCode(StatusCodes.Status429TooManyRequests, new
            {
                error = "Sync rate limit exceeded (max 10/min and 100/day).",
                code = "RATE_LIMIT_EXCEEDED"
            });
        }

        var normalizedInputFeedback = dto.Feedback?.ToInterviewFeedbackDto();
        var validationDetails = ValidateSyncRequest(dto, normalizedInputFeedback, _logger);
        if (validationDetails.Count > 0)
        {
            return BadRequest(new
            {
                error = "Validation failed",
                code = "VALIDATION_ERROR",
                details = validationDetails.Select(d => new { field = d.Field, rule = d.Rule }).ToArray()
            });
        }

        var clientId = dto.ClientInterviewId.Trim();
        var deterministicId = ComputeDeterministicSyncId(userId, clientId);

        var alreadyExists = await _context.Interviews
            .AsNoTracking()
            .AnyAsync(i => i.Id == deterministicId, cancellationToken);
        if (alreadyExists)
        {
            return Ok(new SyncInterviewResponseDto(deterministicId, AlreadySynced: true));
        }

        var userExists = await _context.Users
            .AsNoTracking()
            .AnyAsync(u => u.Id == userId, cancellationToken);
        if (!userExists)
        {
            var email = User.GetUserEmail();
            _context.Users.Add(new User
            {
                Id = userId,
                Email = string.IsNullOrEmpty(email) ? "user@example.com" : email,
                FullName = User.FindFirst("name")?.Value,
                Nickname = null,
                LeaderboardOptIn = false,
                Role = "user",
                DailyInterviewsCount = 0,
                CreatedAt = DateTime.UtcNow,
                UpdatedAt = DateTime.UtcNow
            });
        }

        var startedUtc = dto.StartedAt.UtcDateTime;
        var completedUtc = dto.CompletedAt.UtcDateTime;
        var normalizedFeedback = normalizedInputFeedback! with { Score = dto.Score };

        var interview = new Interview
        {
            Id = deterministicId,
            UserId = userId,
            Direction = dto.Direction.Trim().ToLowerInvariant(),
            Level = dto.Level.Trim().ToLowerInvariant(),
            Language = dto.Language.Trim().ToLowerInvariant(),
            Stage = dto.Stage.Trim().ToLowerInvariant(),
            Status = "completed",
            Score = dto.Score,
            QuestionCount = dto.QuestionCount,
            Transcript = JsonSerializer.Serialize(dto.Transcript),
            Feedback = JsonSerializer.Serialize(normalizedFeedback),
            CreatedAt = startedUtc,
            UpdatedAt = completedUtc
        };

        _context.Interviews.Add(interview);
        try
        {
            await _context.SaveChangesAsync(cancellationToken);
        }
        catch (DbUpdateException)
        {
            // Concurrent duplicate sync with the same deterministic ID must remain idempotent.
            var createdConcurrently = await _context.Interviews
                .AsNoTracking()
                .AnyAsync(i => i.Id == deterministicId, cancellationToken);
            if (createdConcurrently)
            {
                return Ok(new SyncInterviewResponseDto(deterministicId, AlreadySynced: true));
            }
            throw;
        }

        leaderboardCache.Invalidate();
        return Ok(new SyncInterviewResponseDto(deterministicId, AlreadySynced: false));
    }

    private const int MaxSyncPayloadBytes = 256 * 1024;

    private static Guid ComputeDeterministicSyncId(Guid userId, string clientInterviewId)
    {
        var raw = $"{userId:D}:{clientInterviewId}";
        var hash = SHA256.HashData(Encoding.UTF8.GetBytes(raw));
        return new Guid(hash.AsSpan(0, 16));
    }

    private sealed record SyncValidationDetail(string Field, string Rule);

    private static List<SyncValidationDetail> ValidateSyncRequest(
        SyncInterviewDto dto,
        InterviewFeedbackDto? feedback,
        ILogger logger)
    {
        var details = new List<SyncValidationDetail>();

        var clientId = dto.ClientInterviewId?.Trim() ?? string.Empty;
        if (clientId.Length is < 1 or > 64)
        {
            details.Add(new SyncValidationDetail("clientInterviewId", "length_1_to_64"));
        }

        var direction = dto.Direction?.Trim() ?? string.Empty;
        if (!SupportedOptions.Directions.Contains(direction, StringComparer.OrdinalIgnoreCase))
        {
            details.Add(new SyncValidationDetail("direction", "unsupported_value"));
        }

        var level = dto.Level?.Trim() ?? string.Empty;
        if (!SupportedOptions.Levels.Contains(level, StringComparer.OrdinalIgnoreCase))
        {
            details.Add(new SyncValidationDetail("level", "unsupported_value"));
        }

        var language = dto.Language?.Trim() ?? string.Empty;
        if (!SupportedOptions.Languages.Contains(language, StringComparer.OrdinalIgnoreCase))
        {
            details.Add(new SyncValidationDetail("language", "unsupported_value"));
        }

        var stage = dto.Stage?.Trim() ?? string.Empty;
        if (!SupportedOptions.Stages.Contains(stage, StringComparer.OrdinalIgnoreCase))
        {
            details.Add(new SyncValidationDetail("stage", "unsupported_value"));
        }

        if (dto.Score is < 0 or > 100)
        {
            details.Add(new SyncValidationDetail("score", "range_0_to_100"));
        }

        if (dto.QuestionCount is < 1 or > 50)
        {
            details.Add(new SyncValidationDetail("questionCount", "range_1_to_50"));
        }

        var nowUtc = DateTimeOffset.UtcNow;
        if (dto.StartedAt > dto.CompletedAt)
        {
            details.Add(new SyncValidationDetail("startedAt", "must_not_exceed_completedAt"));
        }
        if (dto.CompletedAt > nowUtc.AddMinutes(5) || dto.CompletedAt < nowUtc.AddDays(-90))
        {
            details.Add(new SyncValidationDetail("completedAt", "within_last_90_days_and_not_future"));
        }

        if (dto.Transcript is null || dto.Transcript.Count > 100)
        {
            details.Add(new SyncValidationDetail("transcript", "required_max_100_items"));
        }
        else
        {
            for (var i = 0; i < dto.Transcript.Count; i++)
            {
                var msg = dto.Transcript[i];
                if (msg is null || string.IsNullOrWhiteSpace(msg.Role) || msg.Role.Length > 32)
                {
                    details.Add(new SyncValidationDetail("transcript.role", "length_1_to_32"));
                    break;
                }
                if (msg.Content is null || msg.Content.Length > 8000)
                {
                    details.Add(new SyncValidationDetail("transcript.content", "max_length_8000"));
                    break;
                }
            }
        }

        if (feedback is null)
        {
            details.Add(new SyncValidationDetail("feedback", "required"));
            return details;
        }

        if (feedback.Summary is null || feedback.Summary.Length > 4000)
        {
            details.Add(new SyncValidationDetail("feedback.summary", "max_length_4000"));
        }

        if (feedback.TimingAnalysis is { Length: > 1000 })
        {
            details.Add(new SyncValidationDetail("feedback.timing_analysis", "max_length_1000"));
        }

        if (feedback.Strengths is { Count: > 20 } || (feedback.Strengths?.Any(s => s is null || s.Length > 500) ?? false))
        {
            details.Add(new SyncValidationDetail("feedback.strengths", "max_20_items_up_to_500_chars"));
        }

        if (feedback.Weaknesses is { Count: > 20 } || (feedback.Weaknesses?.Any(w => w is null || w.Length > 500) ?? false))
        {
            details.Add(new SyncValidationDetail("feedback.weaknesses", "max_20_items_up_to_500_chars"));
        }

        if (feedback.Recommendations is { Count: > 20 }
            || (feedback.Recommendations?.Any(r => r is null || r.Topic is null || r.Topic.Length > 200 || r.Resource is null || r.Resource.Length > 500) ?? false))
        {
            details.Add(new SyncValidationDetail("feedback.recommendations", "max_20_valid_items"));
        }

        if (feedback.QuestionScores is { Count: > 50 })
        {
            details.Add(new SyncValidationDetail("feedback.question_scores", "max_50_items"));
        }
        else if (feedback.QuestionScores is { Count: > 0 } qScores)
        {
            foreach (var q in qScores)
            {
                if (q is null || q.Score is < 0 or > 100
                    || q.Question is null || q.Question.Length > 1000
                    || q.Comment is null || q.Comment.Length > 2000
                    || q.UserAnswer is null || q.UserAnswer.Length > 8000)
                {
                    details.Add(new SyncValidationDetail("feedback.question_scores", "invalid_item_length_or_score_range"));
                    break;
                }
            }

            var roundedAvg = (int)Math.Round(qScores.Average(q => q.Score), MidpointRounding.AwayFromZero);
            if (Math.Abs(dto.Score - roundedAvg) > 2)
            {
                logger.LogWarning("SyncInterview validation notice: score differs from rounded question_scores average by more than 2.");
            }
        }

        return details;
    }

    // Simple per-instance in-memory rate limiter for /api/interviews/sync.
    // Limitation: counters live in process memory per container instance and reset on restart.
    private static class SyncRateLimiter
    {
        private sealed class UserWindow
        {
            public readonly Queue<DateTime> MinuteHits = new();
            public DateOnly Day = DateOnly.FromDateTime(DateTime.UtcNow);
            public int DayCount;
        }

        private static readonly ConcurrentDictionary<Guid, UserWindow> Windows = new();

        public static bool TryAcquire(Guid userId)
        {
            var now = DateTime.UtcNow;
            var today = DateOnly.FromDateTime(now);
            var state = Windows.GetOrAdd(userId, _ => new UserWindow());

            lock (state)
            {
                if (state.Day != today)
                {
                    state.Day = today;
                    state.DayCount = 0;
                }

                while (state.MinuteHits.Count > 0 && (now - state.MinuteHits.Peek()).TotalSeconds >= 60)
                {
                    state.MinuteHits.Dequeue();
                }

                if (state.MinuteHits.Count >= 10 || state.DayCount >= 100)
                {
                    return false;
                }

                state.MinuteHits.Enqueue(now);
                state.DayCount++;
                return true;
            }
        }
    }

    [HttpGet("stats")]
    public async Task<ActionResult<DashboardStatsDto>> GetStats([FromQuery] bool includeArchived = true)
    {
        var userId = User.GetUserId();
        var dailyLimit = _config.GetValue<int>("DailyInterviewLimit", 10);
        var today = DateOnly.FromDateTime(DateTime.UtcNow);

        var user = await _context.Users.AsNoTracking().FirstOrDefaultAsync(u => u.Id == userId);
        var allCompleted = await _context.Interviews
            .AsNoTracking()
            .Where(i => i.UserId == userId && i.Status == "completed")
            .Select(i => new { i.Score, i.IsArchived })
            .ToListAsync();

        var archivedCount = await _context.Interviews
            .AsNoTracking()
            .CountAsync(i => i.UserId == userId && i.IsArchived);

        var interviews = includeArchived
            ? allCompleted
            : allCompleted.Where(i => !i.IsArchived).ToList();

        var countToday = (user != null && user.LastInterviewDate == today) ? user.DailyInterviewsCount : 0;
        var avgScore = interviews.Count > 0 ? interviews.Average(i => i.Score ?? 0) : 0;

        return Ok(new DashboardStatsDto(
            TotalInterviews: interviews.Count,
            AverageScore: Math.Round(avgScore, 1),
            DailyInterviewsCount: countToday,
            DailyLimit: dailyLimit,
            RemainingToday: Math.Max(0, dailyLimit - countToday),
            ArchivedCount: archivedCount
        ));
    }
}
