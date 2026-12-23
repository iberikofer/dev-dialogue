using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// Routes IAiService calls to the interviewer harness (OllamaAiService) in every mode.
/// In "Mock" (demo) mode the harness calls no model and uses its own templates, so a demo interview
/// counts answers, moves through its stages and ends in a report like a real one.
/// </summary>
public sealed class RuntimeAiServiceRouter : IAiService
{
    private readonly OllamaAiService _harnessService;

    public RuntimeAiServiceRouter(OllamaAiService harnessService)
    {
        _harnessService = harnessService;
    }

    private IAiService ActiveService => _harnessService;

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
        CancellationToken cancellationToken = default)
        => ActiveService.HandleTurnActionAsync(interview, transcript, action, cancellationToken);
}

