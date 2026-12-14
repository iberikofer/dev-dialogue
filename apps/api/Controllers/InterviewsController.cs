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
    public async Task<ActionResult<PagedResult<InterviewSummaryDto>>> GetInterviews([FromQuery] int page = 1, [FromQuery] int pageSize = 20)
    {
        var userId = User.GetUserId();

        var query = _context.Interviews
            .AsNoTracking()
            .Where(i => i.UserId == userId)
            .OrderByDescending(i => i.CreatedAt)
            .ThenByDescending(i => i.Id)
            .Select(i => new InterviewSummaryDto(
                i.Id, i.UserId, i.Direction, i.Level, i.Language, 
                i.Stage, i.Status, i.Score, i.QuestionCount, 
                i.CreatedAt, i.UpdatedAt, i.AdaptiveMode ?? false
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
            suggestedActions
        ));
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
        [FromBody(EmptyBodyBehavior = Microsoft.AspNetCore.Mvc.ModelBinding.EmptyBodyBehavior.Allow)]
        CompleteInterviewRequestDto? request = null,
        [FromServices] MockAiService? fallbackAi = null)
    {
        var userId = User.GetUserId();

        var interview = await _context.Interviews
            .FirstOrDefaultAsync(i => i.Id == id && i.UserId == userId);

        if (interview == null) return NotFound();

        if (string.Equals(interview.Status, "active", StringComparison.OrdinalIgnoreCase)
            && _localModelManager.IsLocalModelRequired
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
        var resolvedVisual = request?.VisualAssessment ?? _visualAggregator.GetAggregate(interview.Id.ToString());
        if (resolvedVisual is not null && resolvedVisual.SamplesAnalyzed > 0)
        {
            feedback = EnrichFeedbackWithVisual(feedback, resolvedVisual, interview.Language);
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

    [HttpGet("stats")]
    public async Task<ActionResult<DashboardStatsDto>> GetStats()
    {
        var userId = User.GetUserId();
        var dailyLimit = _config.GetValue<int>("DailyInterviewLimit", 10);
        var today = DateOnly.FromDateTime(DateTime.UtcNow);

        var user = await _context.Users.AsNoTracking().FirstOrDefaultAsync(u => u.Id == userId);
        var interviews = await _context.Interviews
            .AsNoTracking()
            .Where(i => i.UserId == userId && i.Status == "completed")
            .ToListAsync();

        var countToday = (user != null && user.LastInterviewDate == today) ? user.DailyInterviewsCount : 0;
        var avgScore = interviews.Count > 0 ? interviews.Average(i => i.Score ?? 0) : 0;

        return Ok(new DashboardStatsDto(
            TotalInterviews: interviews.Count,
            AverageScore: Math.Round(avgScore, 1),
            DailyInterviewsCount: countToday,
            DailyLimit: dailyLimit,
            RemainingToday: Math.Max(0, dailyLimit - countToday)
        ));
    }
}
