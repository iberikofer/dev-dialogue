using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// Routes IAiService calls dynamically according to AiRuntimeModeState:
/// - "Cloud" / "Ollama" -> full interviewer harness (OllamaAiService)
/// - "Mock" -> deterministic offline MockAiService
/// </summary>
public sealed class RuntimeAiServiceRouter : IAiService
{
    private readonly AiRuntimeModeState _modeState;
    private readonly OllamaAiService _harnessService;
    private readonly MockAiService _mockService;

    public RuntimeAiServiceRouter(
        AiRuntimeModeState modeState,
        OllamaAiService harnessService,
        MockAiService mockService)
    {
        _modeState = modeState;
        _harnessService = harnessService;
        _mockService = mockService;
    }

    private IAiService ActiveService => _modeState.IsMock ? _mockService : _harnessService;

    public string? FirstMessageKind => ActiveService.FirstMessageKind;

    public Task<string> GenerateFirstQuestionAsync(
        CreateInterviewDto dto,
        string? topicHint,
        CancellationToken cancellationToken = default)
        => ActiveService.GenerateFirstQuestionAsync(dto, topicHint, cancellationToken);

    public Task<string> GenerateNextResponseAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        CancellationToken cancellationToken = default)
        => ActiveService.GenerateNextResponseAsync(interview, transcript, cancellationToken);

    public Task<InterviewFeedbackDto> GenerateFeedbackAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        CancellationToken cancellationToken = default)
        => ActiveService.GenerateFeedbackAsync(interview, transcript, cancellationToken);

    public Task<AiTurnOutcome> HandleTurnActionAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        string? action,
        CancellationToken cancellationToken = default,
        VisualContextDto? visualContext = null)
        => ActiveService.HandleTurnActionAsync(interview, transcript, action, cancellationToken, visualContext);
}

