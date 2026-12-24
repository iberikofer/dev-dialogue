using System.Text.Json.Serialization;
using System.ComponentModel.DataAnnotations;
namespace DevDialogue.Api.Models.Dtos;

public record CreateInterviewDto(
    [Required(ErrorMessage = "Напрямок (Direction) є обов'язковим")]
    string Direction,

    [Required(ErrorMessage = "Рівень (Level) є обов'язковим")]
    string Level,

    [Required(ErrorMessage = "Мова (Language) є обов'язковою")]
    string Language,

    [property: JsonPropertyName("studyPlanContext")]
    string? StudyPlanContext = null
);

public record AvatarUiCommandDto(
    [property: JsonPropertyName("action")] string Action,
    [property: JsonPropertyName("target")] string Target
);

public record CreateInterviewResponseDto(
    Guid InterviewId,
    string FirstQuestion,
    [property: JsonPropertyName("emotion")] string Emotion = "smile",
    [property: JsonPropertyName("actionsSequence")] List<string>? ActionsSequence = null,
    [property: JsonPropertyName("uiCommands")] List<AvatarUiCommandDto>? UiCommands = null,
    [property: JsonPropertyName("totalQuestions")] int? TotalQuestions = null
);

public record SendMessageDto(
    [Required(ErrorMessage = "Повідомлення не може бути порожнім")]
    [MaxLength(3000, ErrorMessage = "Відповідь перевищує ліміт у 3000 символів")]
    string Content,

    [property: JsonPropertyName("action")] string? Action = null,

    // The answer came from the microphone: speech recognition may have garbled terms («ракет» for React).
    [property: JsonPropertyName("voice")] bool Voice = false
);

public record CriterionScoreDto(
    [property: JsonPropertyName("name")] string Name,
    [property: JsonPropertyName("score")] int Score,
    [property: JsonPropertyName("weight")] double Weight
);

public record SendMessageResponseDto(
    string Message,
    int QuestionCount,
    bool IsCompleted = false,
    [property: JsonPropertyName("awaitingNextAction")] bool AwaitingNextAction = false,
    [property: JsonPropertyName("lastScore")] int? LastScore = null,
    [property: JsonPropertyName("criteriaBreakdown")] List<CriterionScoreDto>? CriteriaBreakdown = null,
    [property: JsonPropertyName("suggestedActions")] List<string>? SuggestedActions = null,
    [property: JsonPropertyName("emotion")] string Emotion = "neutral",
    [property: JsonPropertyName("actionsSequence")] List<string>? ActionsSequence = null,
    [property: JsonPropertyName("uiCommands")] List<AvatarUiCommandDto>? UiCommands = null,
    [property: JsonPropertyName("questionNumber")] int? QuestionNumber = null,
    [property: JsonPropertyName("totalQuestions")] int? TotalQuestions = null,
    [property: JsonPropertyName("answeredQuestions")] int? AnsweredQuestions = null
);

public record InterviewMessageDto(
    [property: JsonPropertyName("role")] string Role,
    [property: JsonPropertyName("content")] string Content,
    [property: JsonPropertyName("timestamp")] DateTime Timestamp,
    [property: JsonPropertyName("criteria")] Dictionary<string, int>? Criteria = null,
    [property: JsonPropertyName("kind"), JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Kind = null
);

public record QuestionScoreDto(
    [property: JsonPropertyName("question")] string Question,
    [property: JsonPropertyName("score")] int Score,
    [property: JsonPropertyName("comment")] string Comment,
    [property: JsonPropertyName("response_seconds")] int ResponseSeconds = 0,
    [property: JsonPropertyName("user_answer")] string UserAnswer = "",
    [property: JsonPropertyName("criteria")] Dictionary<string, int>? Criteria = null
);

public record RecommendationDto(
    [property: JsonPropertyName("topic")] string Topic,
    [property: JsonPropertyName("resource")] string Resource
);

public record InterviewFeedbackDto(
    [property: JsonPropertyName("summary")] string Summary,
    [property: JsonPropertyName("score")] int Score,
    [property: JsonPropertyName("strengths")] List<string> Strengths,
    [property: JsonPropertyName("weaknesses")] List<string> Weaknesses,
    [property: JsonPropertyName("recommendations")] List<RecommendationDto> Recommendations,
    [property: JsonPropertyName("question_scores")] List<QuestionScoreDto> QuestionScores,
    [property: JsonPropertyName("average_response_seconds")] int AverageResponseSeconds = 0,
    [property: JsonPropertyName("total_duration_seconds")] int TotalDurationSeconds = 0,
    [property: JsonPropertyName("timing_analysis")] string TimingAnalysis = ""
);

public record CompleteInterviewResponseDto(
    int Score,
    InterviewFeedbackDto Feedback
);

public record InterviewSummaryDto(
    Guid Id,
    Guid UserId,
    string Direction,
    string Level,
    string Language,
    string Stage,
    string Status,
    int? Score,
    int QuestionCount,
    DateTime CreatedAt,
    DateTime UpdatedAt,
    bool AdaptiveMode = false,
    bool IsArchived = false,
    DateTime? ArchivedAt = null
);

public record InterviewDetailDto(
    Guid Id,
    Guid UserId,
    string Direction,
    string Level,
    string Language,
    string Stage,
    string Status,
    int? Score,
    int QuestionCount,
    List<InterviewMessageDto> Transcript,
    InterviewFeedbackDto? Feedback,
    DateTime CreatedAt,
    DateTime UpdatedAt,
    bool AdaptiveMode = false,
    int? QuestionNumber = null,
    int? TotalQuestions = null,
    int? AnsweredQuestions = null,
    bool AwaitingNextAction = false,
    List<string>? SuggestedActions = null,
    bool IsArchived = false,
    DateTime? ArchivedAt = null
);

public record DashboardStatsDto(
    int TotalInterviews,
    double AverageScore,
    int DailyInterviewsCount,
    int DailyLimit,
    int RemainingToday,
    int ArchivedCount = 0
);

public record SyncInterviewDto(
    string ClientInterviewId,
    string Direction,
    string Level,
    string Language,
    string Stage,
    int Score,
    int QuestionCount,
    DateTimeOffset StartedAt,
    DateTimeOffset CompletedAt,
    List<InterviewMessageDto> Transcript,
    InterviewFeedbackDto Feedback
);

public record SyncInterviewResponseDto(
    Guid InterviewId,
    bool AlreadySynced
);
