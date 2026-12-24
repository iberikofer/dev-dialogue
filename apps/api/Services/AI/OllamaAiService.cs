using System.Net.Http.Json;
using System.Text.Json;
using System.Text.RegularExpressions;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// Local Ollama-backed AI interviewer (lfm3-omni:2b) using the Vladyslav 3D Face Import harness:
/// - Picks questions + reference answers from the active DB (SQLite / Postgres / InMemory).
/// - Evaluates answers across 4 weighted criteria (0..100 each):
///   Accuracy (0.45), Completeness (0.25), Terminology (0.15), Clarity (0.15).
/// - Supports interactive follow-up actions: explain_reference, explain_answer, next_question.
/// </summary>
public class OllamaAiService : IAiService
{
    private const double WeightAccuracy = 0.45;
    private const double WeightCompleteness = 0.25;
    private const double WeightTerminology = 0.15;
    private const double WeightClarity = 0.15;
    /// <summary>From this score a reaction may say nothing is missing; below it, it names what was.</summary>
    private const int NothingMissingFrom = 85;

    private readonly HttpClient _httpClient;
    private readonly IConfiguration _config;
    private readonly IServiceScopeFactory _scopeFactory;
    private readonly ILogger<OllamaAiService> _logger;
    private readonly MockAiService _fallback;
    private readonly AiRuntimeModeState? _aiMode;
    private readonly UserProfileService? _userProfile;
    private readonly PromptLibrary _prompts;

    // The answer of this turn when it was dictated, else null. Speech recognition garbles words («Huck-юз-ефект»),
    // and quoting such a word back reads as mockery, so no reply of the turn quotes the candidate.
    private static readonly AsyncLocal<string?> DictatedAnswer = new();

    public OllamaAiService(
        HttpClient httpClient,
        IConfiguration config,
        IServiceScopeFactory scopeFactory,
        ILogger<OllamaAiService> logger,
        AiRuntimeModeState? aiMode = null,
        UserProfileService? userProfile = null,
        PromptLibrary? prompts = null)
    {
        _httpClient = httpClient;
        _config = config;
        _scopeFactory = scopeFactory;
        _logger = logger;
        _aiMode = aiMode;
        _userProfile = userProfile;
        _prompts = prompts ?? PromptLibrary.Load(logger);
        _fallback = new MockAiService(scopeFactory);

        var ollamaUrl = _aiMode?.OllamaUrl
                        ?? _config["AI:OllamaUrl"]
                        ?? Environment.GetEnvironmentVariable("OLLAMA_URL")
                        ?? "http://127.0.0.1:11434";
        _httpClient.BaseAddress = new Uri(ollamaUrl.TrimEnd('/') + "/");

        // Each model call has its own limit: short replies 60 s; the reference answer and the explanation
        // of the score may run to ~900 tokens, which a weak PC with a Lite model can't write in a minute.
        _replyLimit = TimeSpan.FromSeconds(_config.GetValue("AI:ReplyTimeoutSeconds", 60.0));
        _longReplyLimit = TimeSpan.FromSeconds(_config.GetValue("AI:LongReplyTimeoutSeconds", 180.0));
        // Only a safety net above both limits.
        _httpClient.Timeout = _longReplyLimit + TimeSpan.FromSeconds(30);
    }

    private readonly TimeSpan _replyLimit;
    private readonly TimeSpan _longReplyLimit;

    public async Task<string> GenerateFirstQuestionAsync(
        CreateInterviewDto dto,
        string? topicHint,
        CancellationToken cancellationToken = default)
    {
        var isUk = dto.Language.Equals("uk", StringComparison.OrdinalIgnoreCase);
        var dir = (dto.Direction ?? "frontend").Trim().ToLowerInvariant();
        var level = (dto.Level ?? "junior").Trim().ToLowerInvariant();

        var domainExamplesUk = dir switch
        {
            "frontend" => "фреймворки та інструменти (наприклад React, Next.js, Vue, Angular, TypeScript)",
            "backend" => "мови, фреймворки та бази даних (наприклад C#/.NET, Node.js, Python, PostgreSQL, Redis, Docker)",
            "devops" => "CI/CD, контейнеризацію та хмарні платформи (Docker, Kubernetes, Terraform, AWS/Azure/GCP)",
            "qa" => "типи тестування, тест-дизайн та інструменти автоматизації (Playwright, Cypress, Postman, Selenium)",
            "pm" => "методології (Scrum, Kanban), інструменти планування та керування ризиками",
            _ => "основні технології та інструменти"
        };

        var lang = Lang(isUk);
        // The same «Hi there, I'm Vladyslav» in every interview sounds like a robot: the code says a greeting
        // the latest interviews in this language did not start with, and the model only asks about the candidate.
        var greetings = _prompts.Text("greeting", $"{lang} greetings")
            .Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
        var earlier = await RecentFirstMessagesAsync(dto.Language.ToLowerInvariant(), greetings.Length, cancellationToken);
        var greeting = InterviewHarness.PickGreeting(greetings, earlier, Random.Shared);

        var planCtx = (dto.StudyPlanContext ?? string.Empty).Trim();
        var hasPlanCtx = !string.IsNullOrWhiteSpace(planCtx);

        // Instant Turn-0 greeting for standard interviews (0 ms instead of 3-6 s LLM wait).
        // Still uses the rotated greeting so consecutive interviews never repeat the opening line.
        if (!hasPlanCtx)
        {
            return greeting + " " + (isUk
                ? $"Розкажіть коротко про себе: який у вас досвід, на яку посаду у {InterviewHarness.DirectionName(dir, true, inside: true)} ви йдете і з якими технологіями працюєте?"
                : $"Tell me briefly about yourself: your experience, the {InterviewHarness.DirectionName(dir, false)} role you're aiming for and the tech you work with?");
        }

        var systemPrompt = isUk
            ? "Ти — Владислав, розумний український IT-інтерв'ювер.\n" +
              $"Привітання «{greeting}» вже буде додано перед твоєю відповіддю — НЕ повторюй привітання.\n" +
              "Ця співбесіда розпочата з персонального плану навчання кандидата. Підтвердь, що ви йдете за його планом підготовки, і одразу постав перше технічне запитання, спираючись на контекст плану та прогалини нижче.\n" +
              "Пиши коротко, природно, на «ти», БЕЗ емодзі та БЕЗ зайвої води. Поверни ТІЛЬКИ JSON: {\"emotion\":\"smile\",\"actions_sequence\":[\"Smile\"],\"reply\":\"...\"}."
            : "You are Vladyslav, a smart IT interviewer.\n" +
              $"The greeting \"{greeting}\" is already prepended — do NOT repeat a greeting.\n" +
              "This interview was started from the candidate's personal study plan. Acknowledge the study plan focus and ask the first technical question grounded in the plan context and selected gaps below.\n" +
              "Keep it concise and natural, no emojis. Return ONLY JSON: {\"emotion\":\"smile\",\"actions_sequence\":[\"Smile\"],\"reply\":\"...\"}.";

        var userPrompt = isUk
            ? $"Напрямок: {dir.ToUpperInvariant()}, рівень: {level}.\nКонтекст плану навчання:\n{planCtx}"
            : $"Track: {dir.ToUpperInvariant()}, level: {level}.\nStudy plan context:\n{planCtx}";

        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 180, temperature: 0.35);
        reply = InterviewHarness.DropOwnGreeting(reply);

        if (!string.IsNullOrWhiteSpace(reply) &&
            reply.Contains('?') &&
            !reply.StartsWith("текст привітання", StringComparison.OrdinalIgnoreCase))
        {
            return greeting + " " + reply;
        }

        return greeting + " " + (isUk
            ? $"Розкажіть коротко про себе: який у вас досвід, на яку посаду у {InterviewHarness.DirectionName(dir, true, inside: true)} ви йдете і з якими технологіями працюєте?"
            : $"Tell me briefly about yourself: your experience, the {InterviewHarness.DirectionName(dir, false)} role you're aiming for and the tech you work with?");
    }

    /// <summary>First messages of the latest interviews in this language, oldest first; empty when the database can't say.</summary>
    private async Task<List<string>> RecentFirstMessagesAsync(string language, int count, CancellationToken cancellationToken)
    {
        try
        {
            using var scope = _scopeFactory.CreateScope();
            var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
            var transcripts = await db.Interviews
                .Where(i => i.Language == language).OrderByDescending(i => i.CreatedAt).Take(count).Select(i => i.Transcript)
                .ToListAsync(cancellationToken);
            return transcripts
                .Select(t => JsonSerializer.Deserialize<List<InterviewMessageDto>>(t)?.FirstOrDefault(m => m.Role == "assistant")?.Content)
                .OfType<string>()
                .Reverse()
                .ToList();
        }
        catch (Exception ex) when (ex is not OperationCanceledException)
        {
            _logger.LogWarning(ex, "Could not read the latest greetings; any greeting will do");
            return [];
        }
    }

    public string? FirstMessageKind => InterviewHarness.Kinds.Intro;

    public async Task<string> GenerateNextResponseAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        CancellationToken cancellationToken = default)
    {
        var outcome = await HandleTurnActionAsync(interview, transcript, null, cancellationToken);
        return outcome.Message;
    }

    public async Task<AiTurnOutcome> HandleTurnActionAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        string? action,
        CancellationToken cancellationToken = default)
    {
        var normalizedAction = string.IsNullOrWhiteSpace(action) ? "answer" : action.Trim().ToLowerInvariant();
        var isUk = interview.Language.Equals("uk", StringComparison.OrdinalIgnoreCase);
        var lastAnswer = transcript.LastOrDefault(m => m.Role == "user");
        DictatedAnswer.Value = lastAnswer?.Kind == InterviewHarness.Kinds.VoiceAnswer ? lastAnswer.Content : null;
        var totalQuestions = InterviewHarness.TechnicalQuestions(_config);
        var progress = InterviewHarness.ReadProgress(transcript);

        // Follow-up buttons only make sense right after a scored answer, and an answer
        // only while a question is open; anything else changes nothing.
        var answerOpen = !progress.AwaitingFollowUp && progress.QuestionsAnswered < totalQuestions;
        return normalizedAction switch
        {
            InterviewHarness.Actions.ExplainReference when progress.AwaitingFollowUp && !progress.ReferenceShown
                => await HandleExplainReferenceAsync(interview, transcript, isUk, progress, totalQuestions, cancellationToken),
            InterviewHarness.Actions.ExplainAnswer when progress.AwaitingFollowUp && !progress.ExplanationShown
                => await HandleExplainAnswerAsync(interview, transcript, isUk, progress, totalQuestions, cancellationToken),
            InterviewHarness.Actions.NextQuestion when progress.AwaitingFollowUp && progress.QuestionsAnswered < totalQuestions
                => await HandleNextQuestionAsync(interview, transcript, cancellationToken),
            "answer" when answerOpen
                => await HandleEvaluateAnswerAsync(interview, transcript, isUk, progress, totalQuestions, cancellationToken),
            _ => NoReplyOutcome(progress, totalQuestions)
        };
    }

    private static AiTurnOutcome NoReplyOutcome(InterviewHarness.Progress progress, int totalQuestions)
    {
        var actions = InterviewHarness.FollowUpActions(progress, totalQuestions);
        return new AiTurnOutcome(
            Message: string.Empty,
            AwaitingNextAction: actions.Count > 0,
            SuggestedActions: actions,
            AdvancesQuestion: false,
            Emotion: "neutral",
            ActionsSequence: new List<string>());
    }

    private async Task<AiTurnOutcome> HandleEvaluateAnswerAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        bool isUk,
        InterviewHarness.Progress progress,
        int totalQuestions,
        CancellationToken cancellationToken)
    {
        var lastUserMessage = transcript.LastOrDefault(m => m.Role == "user");
        var lastUserAnswer = lastUserMessage?.Content ?? string.Empty;
        var voiceAnswer = lastUserMessage?.Kind == InterviewHarness.Kinds.VoiceAnswer;
        var questionPromptMessage = FindQuestionMessageForLastUserAnswer(transcript);
        var isIntroTurn = !progress.IntroDone;
        var adaptive = interview.AdaptiveMode == true;

        var askedReference = isIntroTurn
            ? null
            : await QuestionBankSelector.FindReferenceForAskedQuestionAsync(
                _scopeFactory,
                interview.Direction,
                interview.Language,
                questionPromptMessage,
                cancellationToken);

        var questionText = askedReference?.QuestionText ?? questionPromptMessage;
        var expectedAnswer = askedReference?.ExpectedAnswer ?? string.Empty;

        var precheck = isIntroTurn ? AssessIntroAnswer(lastUserAnswer) : AssessCandidateAnswerQuality(lastUserAnswer, expectedAnswer);
        var (explicitActions, explicitUiCommands) = ExtractExplicitAvatarCommands(lastUserAnswer);
        var (retryAttempt, recentRetryReplies) = ExtractRetryContext(transcript);
        CriteriaEvaluationResult evaluation;
        string reaction;
        string emotion;
        List<string> sequence;

        var isSpamOrGibberish = precheck is AnswerPrecheckKind.Gibberish
            or AnswerPrecheckKind.EmptyOrTooShort
            or AnswerPrecheckKind.CasualOrJunk;
        // One "try again" per question; after that the answer is scored.
        var canAskToRetry = InterviewHarness.CanAskToRetry(transcript);

        if (isSpamOrGibberish && canAskToRetry)
        {
            var (precheckReply, precheckEmotion) = await GeneratePrecheckReactionStyledAsync(
                precheck,
                questionText,
                lastUserAnswer,
                isUk,
                cancellationToken,
                explainMode: false,
                retryAttempt: retryAttempt,
                recentAssistantReplies: recentRetryReplies);
            reaction = precheckReply;
            reaction = EnsureRetryPromptSuffix(reaction, isUk);
            emotion = precheckEmotion;
            sequence = explicitActions.Count > 0 ? explicitActions : [ToClipName(emotion)];
            DebugTraceLog.Add("AI Retry", $"{precheck} ({emotion}) -> keep input open for \"{TruncateSnippet(lastUserAnswer, 32)}\"");

            return new AiTurnOutcome(
                Message: reaction.Trim(),
                AwaitingNextAction: false,
                Score: null,
                CriteriaBreakdown: null,
                SuggestedActions: new List<string>(),
                StoredCriteria: null,
                AdvancesQuestion: false,
                Emotion: explicitActions.Count > 0 ? explicitActions[^1].ToLowerInvariant() : emotion,
                ActionsSequence: sequence,
                UiCommands: explicitUiCommands.Count > 0 ? explicitUiCommands : null,
                Kind: InterviewHarness.Kinds.Retry
            );
        }

        if (isIntroTurn)
        {
            // The introduction is not scored: a short human reply, then the first technical question.
            var introReaction = await GenerateIntroReactionAsync(
                interview.Direction,
                interview.Level,
                lastUserAnswer,
                isUk,
                cancellationToken);
            var firstQuestion = await PickNextTechnicalQuestionAsync(interview, transcript, cancellationToken);
            var introSequence = explicitActions.Count > 0 ? explicitActions : ["Smile"];

            return new AiTurnOutcome(
                Message: introReaction,
                AwaitingNextAction: false,
                SuggestedActions: new List<string>(),
                AdvancesQuestion: true,
                Emotion: explicitActions.Count > 0 ? explicitActions[^1].ToLowerInvariant() : "smile",
                ActionsSequence: introSequence,
                UiCommands: explicitUiCommands.Count > 0 ? explicitUiCommands : null,
                Kind: InterviewHarness.Kinds.IntroReaction,
                FollowUpQuestion: firstQuestion.QuestionText
            );
        }

        if (precheck != AnswerPrecheckKind.None)
        {
            evaluation = BuildCriteriaResult(0, 0, 0, 0, isUk, precheck.ToString().ToLowerInvariant());
            reaction = isSpamOrGibberish
                ? InterviewHarness.NotCountedReply(isUk)
                : await GeneratePrecheckReactionAsync(precheck, questionText, lastUserAnswer, isUk, cancellationToken, scored: true);
            // A calm face for junk too: no anger or smirk at a candidate.
            emotion = precheck == AnswerPrecheckKind.Refusal ? "sad" : "thinking";
            sequence = [ToClipName(emotion)];
            DebugTraceLog.Add("AI Precheck", $"{precheck} -> {evaluation.TotalScore}/100 for \"{TruncateSnippet(lastUserAnswer, 32)}\"");
        }
        else
        {
            evaluation = await EvaluateByCriteriaAsync(
                questionText,
                expectedAnswer,
                lastUserAnswer,
                interview.Level,
                isUk,
                adaptive,
                cancellationToken,
                voiceAnswer);

            var (evalReaction, evalSuggestedEmotion) = await GenerateEvaluationReactionStyledAsync(
                questionText,
                expectedAnswer,
                lastUserAnswer,
                evaluation,
                isUk,
                adaptive,
                cancellationToken,
                retryAttempt,
                recentRetryReplies,
                // Reactions to the earlier strong answers, so this one starts differently.
                transcript.Where(m => m.Kind == InterviewHarness.Kinds.Evaluation
                                      && m.Criteria?.GetValueOrDefault("total") >= 80)
                    .Select(m => m.Content).ToList(),
                // All earlier reactions, so a fallback phrase doesn't repeat the previous one.
                transcript.Where(m => m.Kind == InterviewHarness.Kinds.Evaluation).Select(m => m.Content).ToList());
            reaction = evalReaction;

            emotion = evaluation.Verdict == "nonsense"
                ? CalmEmotion(evalSuggestedEmotion)
                : evaluation.TotalScore >= 75 ? "smile"
                : evaluation.TotalScore >= 40 ? "thinking"
                : "skeptical";

            sequence = evaluation.TotalScore >= 92
                ? ["Smile", "Laugh"]
                : [ToClipName(emotion)];

            if (evaluation.Verdict == "nonsense" && !canAskToRetry)
            {
                // Already asked once: score it (calibrated to 0) and move on.
                reaction = InterviewHarness.NotCountedReply(isUk);
                emotion = "thinking";
                sequence = [ToClipName(emotion)];
            }
            else if (evaluation.Verdict == "nonsense")
            {
                var retryMsg = EnsureRetryPromptSuffix(reaction, isUk);
                var retrySeq = explicitActions.Count > 0 ? explicitActions : sequence;
                var retryEmo = explicitActions.Count > 0 ? explicitActions[^1].ToLowerInvariant() : emotion;
                DebugTraceLog.Add("AI Retry", $"LLM nonsense ({retryEmo}) -> keep input open for \"{TruncateSnippet(lastUserAnswer, 32)}\"");
                return new AiTurnOutcome(
                    Message: retryMsg.Trim(),
                    AwaitingNextAction: false,
                    Score: null,
                    CriteriaBreakdown: null,
                    SuggestedActions: new List<string>(),
                    StoredCriteria: null,
                    AdvancesQuestion: false,
                    Emotion: retryEmo,
                    ActionsSequence: retrySeq,
                    UiCommands: explicitUiCommands.Count > 0 ? explicitUiCommands : null,
                    Kind: InterviewHarness.Kinds.Retry
                );
            }
        }

        if (explicitActions.Count > 0)
        {
            sequence = explicitActions;
            emotion = explicitActions[^1].ToLowerInvariant();
        }

        // The score stays out of the chat text: the interface shows it on request and in the report.
        var fullMessage = string.IsNullOrWhiteSpace(reaction)
            ? (isUk ? "Зрозумів, фіксую." : "Got it, noted.")
            : reaction.Trim();

        DebugTraceLog.Add(
            "AI Evaluation",
            $"Verdict={evaluation.Verdict}, Emotion={emotion}, StoredTotal={evaluation.TotalScore}/100 (acc={evaluation.CriteriaMap["accuracy"]}, comp={evaluation.CriteriaMap["completeness"]}, term={evaluation.CriteriaMap["terminology"]}, clar={evaluation.CriteriaMap["clarity"]})");

        var afterThisAnswer = progress with
        {
            QuestionsAnswered = progress.QuestionsAnswered + 1,
            AwaitingFollowUp = true,
            ReferenceShown = false,
            ExplanationShown = false
        };

        return new AiTurnOutcome(
            Message: fullMessage,
            AwaitingNextAction: true,
            Score: evaluation.TotalScore,
            CriteriaBreakdown: evaluation.Breakdown,
            SuggestedActions: InterviewHarness.FollowUpActions(afterThisAnswer, totalQuestions),
            StoredCriteria: evaluation.CriteriaMap,
            AdvancesQuestion: false,
            Emotion: emotion,
            ActionsSequence: sequence,
            UiCommands: explicitUiCommands.Count > 0 ? explicitUiCommands : null,
            Kind: InterviewHarness.Kinds.Evaluation
        );
    }

    private async Task<AiTurnOutcome> HandleExplainReferenceAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        bool isUk,
        InterviewHarness.Progress progress,
        int totalQuestions,
        CancellationToken cancellationToken)
    {
        var questionMsg = FindQuestionMessageForLastUserAnswer(transcript);
        var askedReference = await QuestionBankSelector.FindReferenceForAskedQuestionAsync(
            _scopeFactory,
            interview.Direction,
            interview.Language,
            questionMsg,
            cancellationToken);

        var questionText = askedReference?.QuestionText ?? questionMsg;
        var expected = askedReference?.ExpectedAnswer ?? string.Empty;

        var lang = Lang(isUk);
        // Code belongs only to Frontend and Backend questions; QA, DevOps and PM references are explained in words.
        var codeDirection = interview.Direction?.ToLowerInvariant() is "frontend" or "backend";
        var codeRule = _prompts.Text("reference", $"{lang} {(codeDirection ? "code rule" : "no code rule")}");
        var systemPrompt = _prompts.Text("reference", $"{lang} system", ("code", codeRule)) + Style(isUk, longForm: true);
        var userPrompt = _prompts.Text("reference", $"{lang} user", ("question", questionText), ("reference", expected));

        var (explanation, timedOut) = await GenerateLongReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken,
            numPredict: 900, temperature: 0.3, maxSentences: 10);
        if (timedOut)
        {
            return SlowModelOutcome(progress, totalQuestions, isUk);
        }

        if (!codeDirection && explanation.Contains("```"))
        {
            DebugTraceLog.Add("AI Reference", $"code block in a {interview.Direction} reference -> removed");
            explanation = InterviewHarness.WithoutCodeBlocks(explanation);
        }

        // Half the technical references came without a code example. Asking for the whole reference again doubles
        // the wait, so only a code block is asked for and added at the end; the model gives none if the question is not about code.
        if (codeDirection && !string.IsNullOrWhiteSpace(explanation) && !explanation.Contains("```"))
        {
            var (codeJson, codeTimedOut) = await CallModelAsync(_prompts.Text("reference", $"{lang} code system"), userPrompt,
                cancellationToken, numPredict: 250, temperature: 0.3, _replyLimit);
            var code = codeTimedOut ? null : InterviewHarness.CodeBlockOf(ExtractJsonString(codeJson, "reply"));
            DebugTraceLog.Add("AI Reference", code == null ? "no code block, none given when asked" : "no code block -> added the one asked for");
            if (code != null)
            {
                explanation += "\n\n" + code;
            }
        }

        if (string.IsNullOrWhiteSpace(explanation))
        {
            explanation = !string.IsNullOrWhiteSpace(expected)
                ? InterviewHarness.HumanizeLong((isUk ? "Я чекав приблизно такого: " : "I was expecting something like this: ") + expected, 10)
                : (isUk ? "Я чекав, що ви поясните сам механізм і де його варто, а де не варто застосовувати." : "I was expecting the core mechanism and when it is or isn't worth using.");
        }

        var remaining = InterviewHarness.FollowUpActions(progress with { ReferenceShown = true }, totalQuestions);

        return new AiTurnOutcome(
            Message: explanation,
            AwaitingNextAction: true,
            SuggestedActions: remaining,
            AdvancesQuestion: false,
            Emotion: "thinking",
            ActionsSequence: ["Thinking"],
            Kind: InterviewHarness.Kinds.Reference
        );
    }

    private async Task<AiTurnOutcome> HandleExplainAnswerAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        bool isUk,
        InterviewHarness.Progress progress,
        int totalQuestions,
        CancellationToken cancellationToken)
    {
        var lastUserIdx = transcript.FindLastIndex(m => m.Role == "user");
        var userAnswer = lastUserIdx >= 0 ? transcript[lastUserIdx].Content : string.Empty;
        var questionMsg = FindQuestionMessageForLastUserAnswer(transcript);
        var askedReference = await QuestionBankSelector.FindReferenceForAskedQuestionAsync(
            _scopeFactory,
            interview.Direction,
            interview.Language,
            questionMsg,
            cancellationToken);

        Dictionary<string, int>? criteria = null;
        var reaction = string.Empty;
        for (int i = transcript.Count - 1; i > lastUserIdx; i--)
        {
            if (transcript[i].Kind == InterviewHarness.Kinds.Evaluation && transcript[i].Criteria is { Count: > 0 })
            {
                criteria = transcript[i].Criteria;
                reaction = transcript[i].Content;
                break;
            }
        }

        var questionText = askedReference?.QuestionText ?? questionMsg;
        var expected = askedReference?.ExpectedAnswer ?? string.Empty;
        var precheck = AssessCandidateAnswerQuality(userAnswer, expected);
        var total = criteria?.GetValueOrDefault("total") ?? 0;
        var acc = criteria?.GetValueOrDefault("accuracy") ?? 0;

        string comment;
        if (precheck != AnswerPrecheckKind.None)
        {
            comment = await GeneratePrecheckReactionAsync(precheck, questionText, userAnswer, isUk, cancellationToken, explainMode: true);
        }
        else if (total <= 15 && acc <= 15)
        {
            comment = await GenerateNonsenseExplainCommentAsync(questionText, userAnswer, total, isUk, cancellationToken);
        }
        else
        {
            // What to say depends on the score itself.
            var lang = Lang(isUk);
            var task = _prompts.Text("explanation", $"{lang} task {(total >= 90 ? "top" : total >= 80 ? "high" : total >= 50 ? "middle" : "low")}");
            var systemPrompt = _prompts.Text("explanation", $"{lang} system", ("task", task))
                + QuestionAsksPrompt(questionText, isUk) + Style(isUk, longForm: true);
            var userPrompt = _prompts.Text("explanation", $"{lang} user",
                ("question", questionText), ("reference", expected), ("answer", userAnswer),
                ("score", total), ("criteria", DescribeCriteria(criteria, isUk)), ("reaction", reaction));

            bool timedOut;
            (comment, timedOut) = await GenerateLongReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken,
                numPredict: 450, temperature: 0.3, maxSentences: 6);
            if (timedOut)
            {
                return SlowModelOutcome(progress, totalQuestions, isUk);
            }
            if (MissesAskedExample(questionText, userAnswer, comment))
            {
                DebugTraceLog.Add("AI Explain", "the question asks for an example, the answer has none, the explanation is silent -> asking the model again");
                var (second, secondTimedOut) = await GenerateLongReplyAsync(
                    systemPrompt + "\n" + _prompts.Text("corrections", $"{lang} missing example"), userPrompt, isUk, cancellationToken,
                    numPredict: 450, temperature: 0.3, maxSentences: 6);
                if (!secondTimedOut && InterviewHarness.MentionsExample(second))
                {
                    comment = second;
                }
            }
            comment = InterviewHarness.StripVerdicts(comment);

            if (string.IsNullOrWhiteSpace(comment))
            {
                comment = total >= 80
                    ? (isUk
                        ? "Головне у відповіді є. До повного бала бракувало хіба що дрібних деталей чи прикладу."
                        : "The main point is in the answer. Only small details or an example were missing for a full score.")
                    : (isUk
                        ? "Суть ви схопили, але бракувало деталей і прикладів, які я чекав почути."
                        : "You got the gist, but the details and examples I was looking for were missing.");
            }
        }

        var remaining = InterviewHarness.FollowUpActions(progress with { ExplanationShown = true }, totalQuestions);
        var explainEmotion = total >= 75 ? "smile" : (total >= 35 ? "thinking" : "skeptical");

        return new AiTurnOutcome(
            Message: comment,
            AwaitingNextAction: true,
            Score: criteria != null ? total : null,
            CriteriaBreakdown: BuildBreakdownFromStoredCriteria(criteria, isUk),
            SuggestedActions: remaining,
            AdvancesQuestion: false,
            Emotion: explainEmotion,
            ActionsSequence: [ToClipName(explainEmotion)],
            Kind: InterviewHarness.Kinds.Explanation
        );
    }

    private static string DescribeScoreBand(int total, bool isUk) => total switch
    {
        >= 80 => isUk ? "сильна відповідь" : "strong answer",
        >= 60 => isUk ? "непогано, але з прогалинами" : "decent, with gaps",
        >= 35 => isUk ? "частково правильно" : "partly right",
        _ => isUk ? "слабко" : "weak"
    };

    /// <summary>
    /// The model gave no long reply in time. A template would pass for a real explanation, so the candidate
    /// is told the model is slow, and the button stays to ask again.
    /// </summary>
    private static AiTurnOutcome SlowModelOutcome(InterviewHarness.Progress progress, int totalQuestions, bool isUk)
        => new(
            Message: InterviewHarness.SlowModelReply(isUk),
            AwaitingNextAction: true,
            SuggestedActions: InterviewHarness.FollowUpActions(progress, totalQuestions),
            AdvancesQuestion: false,
            Emotion: "thinking",
            ActionsSequence: ["Thinking"],
            Kind: InterviewHarness.Kinds.Notice);

    private static string Lang(bool isUk) => isUk ? "uk" : "en";

    /// <summary>How the interviewer talks (Prompts/style.md), added to the system prompt of a reply the candidate sees.</summary>
    private string Style(bool isUk, bool longForm = false)
        => "\n" + _prompts.Text("style", $"{Lang(isUk)} {(longForm ? "long" : "short")}")
            + (DictatedAnswer.Value == null ? string.Empty : " " + _prompts.Text("style", $"{Lang(isUk)} voice"));

    /// <summary>
    /// The criteria marks for the explanation prompt. The weakest one is named so the model knows where the score went,
    /// but only when it is below 80: a high lowest mark is not a flaw, and naming it made the model invent one.
    /// </summary>
    private static string DescribeCriteria(Dictionary<string, int>? criteria, bool isUk)
    {
        if (criteria is not { Count: > 0 })
        {
            return string.Empty;
        }

        var names = isUk
            ? new[] { ("accuracy", "точність"), ("completeness", "повнота"), ("terminology", "термінологія"), ("clarity", "ясність") }
            : new[] { ("accuracy", "accuracy"), ("completeness", "completeness"), ("terminology", "terminology"), ("clarity", "clarity") };
        var marks = names.Select(n => (Name: n.Item2, Mark: criteria.GetValueOrDefault(n.Item1))).ToList();
        var weakest = marks.MinBy(m => m.Mark);
        var list = string.Join(", ", marks.Select(m => $"{m.Name} {m.Mark}"));
        if (weakest.Mark >= 80)
        {
            return isUk ? $"Критерії: {list}." : $"Criteria: {list}.";
        }
        return isUk
            ? $"Критерії: {list}. Найнижче оцінено: {weakest.Name}."
            : $"Criteria: {list}. Lowest mark: {weakest.Name}.";
    }

    /// <summary>Criteria of a scored answer for the interface (the chat text never carries numbers).</summary>
    private static List<CriterionScoreDto>? BuildBreakdownFromStoredCriteria(Dictionary<string, int>? criteria, bool isUk)
    {
        if (criteria is not { Count: > 0 } || !criteria.ContainsKey("total"))
        {
            return null;
        }

        return new List<CriterionScoreDto>
        {
            new(isUk ? "Точність" : "Accuracy", criteria.GetValueOrDefault("accuracy"), WeightAccuracy),
            new(isUk ? "Повнота" : "Completeness", criteria.GetValueOrDefault("completeness"), WeightCompleteness),
            new(isUk ? "Термінологія" : "Terminology", criteria.GetValueOrDefault("terminology"), WeightTerminology),
            new(isUk ? "Ясність" : "Clarity", criteria.GetValueOrDefault("clarity"), WeightClarity)
        };
    }

    private async Task<AiTurnOutcome> HandleNextQuestionAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        CancellationToken cancellationToken)
    {
        var nextQuestion = await PickNextTechnicalQuestionAsync(interview, transcript, cancellationToken);

        // Only the question itself: no filler lead-in.
        return new AiTurnOutcome(
            Message: nextQuestion.QuestionText,
            AwaitingNextAction: false,
            SuggestedActions: new List<string>(),
            AdvancesQuestion: true,
            Emotion: "thinking",
            ActionsSequence: ["Thinking"],
            Kind: InterviewHarness.Kinds.Question
        );
    }

    /// <summary>
    /// What the question explicitly asks for (example, comparison, when to use), as a line for the system prompt
    /// of the reaction and the score explanation; empty when it asks for nothing beyond the explanation.
    /// </summary>
    private string QuestionAsksPrompt(string questionText, bool isUk)
    {
        var asks = InterviewHarness.FindQuestionAsks(questionText);
        if (asks.Count == 0)
        {
            return string.Empty;
        }
        var lang = Lang(isUk);
        var items = string.Join(", ", asks.Select(a => _prompts.Text("reaction", $"{lang} ask {a}")));
        return "\n" + _prompts.Text("reaction", $"{lang} asks", ("items", items));
    }

    /// <summary>The question asked for an example, the answer gives none, and the reply does not say so.</summary>
    private static bool MissesAskedExample(string questionText, string userAnswer, string reply)
        => !string.IsNullOrWhiteSpace(reply)
           && InterviewHarness.FindQuestionAsks(questionText).Contains(InterviewHarness.Asks.Example)
           && !InterviewHarness.AnswerHasExample(userAnswer)
           && !InterviewHarness.MentionsExample(reply);

    /// <summary>
    /// Next technical question. Without adaptive mode: the chosen level, any topic.
    /// With adaptive mode: the level moves with the previous scores, and topics from the
    /// profile's known stack are preferred while the stack it marks as unknown is avoided.
    /// </summary>
    private async Task<SelectedQuestion> PickNextTechnicalQuestionAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        CancellationToken cancellationToken)
    {
        var adaptive = interview.AdaptiveMode == true;
        var level = InterviewHarness.NextQuestionLevel(interview.Level, InterviewHarness.AnsweredScores(transcript), adaptive);

        IReadOnlyCollection<string>? preferredSkills = null;
        IReadOnlyCollection<string>? avoidedSkills = null;
        if (adaptive && _userProfile != null)
        {
            var profile = _userProfile.GetProfile();
            if (profile.HasProfile)
            {
                preferredSkills = profile.KnownSkills;
                avoidedSkills = profile.UnknownSkills;
            }
        }

        var askedTexts = transcript
            .Where(m => m.Role == "assistant")
            .Select(m => m.Content)
            .ToList();
        var recentlyAsked = await QuestionBankSelector.RecentlyAskedAsync(_scopeFactory, interview, cancellationToken: cancellationToken);

        var picked = await QuestionBankSelector.PickNextQuestionAsync(
            _scopeFactory,
            interview.Direction,
            level,
            interview.Language,
            null,
            askedTexts,
            InterviewHarness.ReadProgress(transcript).QuestionsAsked,
            cancellationToken,
            preferredSkills,
            avoidedSkills,
            recentlyAsked);

        DebugTraceLog.Add("Harness", $"Next question: level={level}, adaptive={adaptive}, topic='{picked.Topic}'");
        return picked;
    }

    public async Task<InterviewFeedbackDto> GenerateFeedbackAsync(
        Interview interview,
        List<InterviewMessageDto> transcript,
        CancellationToken cancellationToken = default)
    {
        var isUk = interview.Language.Equals("uk", StringComparison.OrdinalIgnoreCase);
        var questionScores = ExtractTurnScoresFromTranscript(transcript, isUk);

        if (questionScores.Count == 0)
        {
            return new InterviewFeedbackDto(
                Summary: isUk
                    ? "Співбесіду завершено достроково без наданих відповідей."
                    : "The interview ended before any candidate answers were evaluated.",
                Score: 0,
                Strengths: new List<string>(),
                Weaknesses: new List<string>
                {
                    isUk ? "Не надано жодної оціненої відповіді на запитання." : "No evaluated answers were provided."
                },
                Recommendations: BuildTargetedRecommendations(interview.Direction, questionScores, isUk),
                QuestionScores: questionScores,
                AverageResponseSeconds: 0,
                TotalDurationSeconds: 0,
                TimingAnalysis: isUk ? "Дані про час відповідей відсутні." : "No response timing data recorded."
            );
        }

        var avgScore = (int)Math.Round(questionScores.Average(q => q.Score));
        var avgResponseSec = (int)Math.Round(questionScores.Average(q => q.ResponseSeconds));
        var totalDurationSec = transcript.Count >= 2
            ? Math.Max(avgResponseSec * questionScores.Count,
                (int)Math.Round((transcript.Last().Timestamp - transcript.First().Timestamp).TotalSeconds))
            : avgResponseSec * questionScores.Count;

        var timingAnalysis = BuildTimingAnalysis(questionScores, avgResponseSec, isUk);
        var (strengths, weaknesses) = BuildFactualStrengthsAndWeaknesses(questionScores, avgScore, isUk);
        var recommendations = BuildTargetedRecommendations(interview.Direction, questionScores, isUk);
        var aiSummary = await SynthesizeReportSummaryWithAiAsync(
            interview, questionScores, avgScore, avgResponseSec, timingAnalysis, isUk, cancellationToken);

        DebugTraceLog.Add(
            "Final Report",
            $"AI+Transcript Report: {questionScores.Count} Qs, avgScore={avgScore}/100, avgTime={avgResponseSec}s, total={totalDurationSec}s");

        return new InterviewFeedbackDto(
            Summary: aiSummary,
            Score: avgScore,
            Strengths: strengths,
            Weaknesses: weaknesses,
            Recommendations: recommendations,
            QuestionScores: questionScores,
            AverageResponseSeconds: avgResponseSec,
            TotalDurationSeconds: totalDurationSec,
            TimingAnalysis: timingAnalysis
        );
    }

    private async Task<CriteriaEvaluationResult> EvaluateByCriteriaAsync(
        string questionText,
        string expectedAnswer,
        string userAnswer,
        string level,
        bool isUk,
        bool adaptive,
        CancellationToken cancellationToken,
        bool voiceAnswer = false)
    {
        var heuristic = ComputeKeywordFallbackCriteria(expectedAnswer, userAnswer);
        var levelNorm = (level ?? "junior").Trim().ToLowerInvariant();

        var lang = Lang(isUk);
        var rubric = _prompts.Text("evaluation", $"{lang} rubric {(levelNorm is "senior" or "middle" ? levelNorm : "junior")}");
        var systemPrompt = _prompts.Text("evaluation", $"{lang} system",
            ("level", levelNorm.ToUpperInvariant()), ("rubric", rubric));

        if (adaptive)
        {
            systemPrompt += _userProfile?.BuildInterviewBackgroundPrompt(isUk) ?? string.Empty;
        }

        // A dictated answer: the model grades the content, not the terms speech recognition garbled.
        if (voiceAnswer)
        {
            systemPrompt += "\n" + _prompts.Text("evaluation", $"{lang} voice");
        }

        var userPrompt = _prompts.Text("evaluation", "user",
            ("level", levelNorm), ("question", questionText), ("reference", expectedAnswer), ("answer", userAnswer));
        var json = await TryCallOllamaJsonAsync(systemPrompt, userPrompt, cancellationToken, numPredict: 140, temperature: 0.15);

        if (json.HasValue
            && TryReadScore(json.Value, "accuracy", out var acc)
            && TryReadScore(json.Value, "completeness", out var comp)
            && TryReadScore(json.Value, "terminology", out var term)
            && TryReadScore(json.Value, "clarity", out var clar))
        {
            var verdict = ExtractJsonString(json, "verdict")?.ToLowerInvariant() ?? string.Empty;
            if (verdict is "nonsense" or "refusal")
            {
                return BuildCriteriaResult(0, 0, 0, 0, isUk, verdict);
            }

            // Guard against 2B model leaving secondary criteria at 0 when accuracy is positive
            if (acc >= 40)
            {
                if (comp <= 15) comp = Math.Max(heuristic.comp, acc - 6);
                if (term <= 15) term = Math.Max(heuristic.term, acc - 4);
                if (clar <= 15) clar = Math.Max(heuristic.clar, acc - 5);
            }

            // Blend LLM judgment (65%) with deterministic semantic-stem & reasoning analysis (35%) for calibrated stability.
            // The stems are words of the reference: in a dictated answer «ракет» misses «React», so there the blend may only raise a score.
            if (heuristic.acc > 0)
            {
                acc = Blend(acc, heuristic.acc, 0.65);
                comp = Blend(comp, heuristic.comp, 0.62);
                term = Blend(term, heuristic.term, 0.62);
                clar = Blend(clar, heuristic.clar, 0.62);
            }

            int Blend(int model, int stems, double modelWeight)
            {
                var blended = (int)Math.Round(model * modelWeight + stems * (1 - modelWeight));
                return voiceAnswer ? Math.Max(model, blended) : blended;
            }

            var calibrated = InterviewHarness.Calibrate(verdict, new(acc, comp, term, clar), levelNorm, userAnswer);
            return BuildCriteriaResult(calibrated.Accuracy, calibrated.Completeness, calibrated.Terminology, calibrated.Clarity,
                isUk, string.IsNullOrWhiteSpace(verdict) ? "evaluated" : verdict);
        }

        var fbVerdict = heuristic.acc == 0 && heuristic.comp == 0 ? "nonsense" : (heuristic.acc >= 75 ? "solid" : "partial");
        var fbScores = InterviewHarness.Calibrate(fbVerdict, new(heuristic.acc, heuristic.comp, heuristic.term, heuristic.clar), levelNorm, userAnswer);
        return BuildCriteriaResult(fbScores.Accuracy, fbScores.Completeness, fbScores.Terminology, fbScores.Clarity, isUk, fbVerdict);
    }

    private async Task<(string Text, string? Emotion)> GenerateEvaluationReactionStyledAsync(
        string questionText,
        string expectedAnswer,
        string userAnswer,
        CriteriaEvaluationResult evaluation,
        bool isUk,
        bool adaptive,
        CancellationToken cancellationToken,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null,
        IReadOnlyList<string>? earlierStrongReactions = null,
        IReadOnlyList<string>? earlierReactions = null)
    {
        if (evaluation.Verdict is "nonsense" or "refusal" || (evaluation.CriteriaMap.GetValueOrDefault("accuracy") <= 10 && evaluation.TotalScore <= 20))
        {
            if (evaluation.Verdict == "refusal")
            {
                var (refText, refEmo) = await GeneratePrecheckReactionStyledAsync(
                    AnswerPrecheckKind.Refusal, questionText, userAnswer, isUk, cancellationToken,
                    explainMode: false, retryAttempt: retryAttempt, recentAssistantReplies: recentAssistantReplies, scored: true);
                return (refText, refEmo);
            }

            var (nonText, nonEmo) = await GenerateNonsenseExplainCommentStyledAsync(
                questionText, userAnswer, evaluation.TotalScore, isUk, cancellationToken,
                retryMode: evaluation.Verdict == "nonsense", retryAttempt: retryAttempt, recentAssistantReplies: recentAssistantReplies);
            return (nonText, nonEmo);
        }

        var lang = Lang(isUk);

        var confirmations = _prompts.Text("reaction", $"{lang} confirmations")
            .Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
        // A confirmation word only for a strong answer: given one, the model also confirmed a 64.
        var word = evaluation.TotalScore >= 80
            ? InterviewHarness.PickOpening(confirmations, earlierStrongReactions ?? [], Random.Shared)
            : null;
        var opening = word == null
            ? _prompts.Text("reaction", $"{lang} opening none")
            : _prompts.Text("reaction", $"{lang} opening with", ("word", word));
        // A different way to say what was missing each time: the same form over and over sounds like a robot.
        var gapForms = InterviewHarness.ParseGapForms(_prompts.Text("reaction", $"{lang} gaps"));
        var gap = InterviewHarness.PickGapForm(gapForms, earlierReactions ?? [], Random.Shared);
        // An 85+ answer may have all that matters: then the reaction says so instead of inventing a gap.
        // Below 85 it is not complete, so that way out is not offered.
        var nothing = evaluation.TotalScore >= NothingMissingFrom
            ? InterviewHarness.ParseGapForms(_prompts.Text("reaction", $"{lang} nothing missing")).FirstOrDefault()
            : null;
        var complete = nothing == null ? string.Empty : _prompts.Text("reaction", $"{lang} complete", ("nothing", nothing.Text));
        var systemPrompt = _prompts.Text("reaction", $"{lang} system", ("opening", opening), ("gap", gap.Text), ("complete", complete))
            + QuestionAsksPrompt(questionText, isUk) + Style(isUk);

        if (adaptive)
        {
            systemPrompt += _userProfile?.BuildInterviewBackgroundPrompt(isUk) ?? string.Empty;
        }

        var userPrompt = _prompts.Text("reaction", $"{lang} user",
            ("question", questionText), ("reference", expectedAnswer), ("answer", userAnswer),
            ("impression", DescribeScoreBand(evaluation.TotalScore, isUk)));

        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 250, temperature: 0.3);

        // After the reaction the candidate can't answer it, so a question leaves them stuck: ask once more, then a template.
        var asked = InterviewHarness.FindQuestion(reply);
        if (asked.Count > 0)
        {
            InterviewHarness.ReactionQuestionStats.CountRetried();
            DebugTraceLog.Add("AI Reaction", $"question ({string.Join(", ", asked)}) -> asking the model again");
            var stricter = systemPrompt + "\n" + _prompts.Text("corrections", $"{lang} no question", ("words", string.Join(", ", asked.Distinct())));
            (reply, _) = await GenerateReplyAsync(stricter, userPrompt, isUk, cancellationToken, numPredict: 250, temperature: 0.3);
            if (InterviewHarness.FindQuestion(reply).Count > 0)
            {
                InterviewHarness.ReactionQuestionStats.CountFellBack();
                DebugTraceLog.Add("AI Reaction", "question again -> template");
                reply = string.Empty;
            }
        }

        // Incomplete is not wrong: a 60+ answer is right in substance, so the reaction must not deny it.
        var wrongClaim = evaluation.TotalScore >= 60 ? InterviewHarness.FindPhrases(reply, InterviewHarness.WrongClaimPhrases) : [];
        if (wrongClaim.Count > 0)
        {
            DebugTraceLog.Add("AI Reaction", $"calls a {evaluation.TotalScore} answer wrong ({string.Join(", ", wrongClaim)}) -> asking the model again");
            var stricter = systemPrompt + "\n" + _prompts.Text("corrections", $"{lang} not wrong", ("words", string.Join(", ", wrongClaim.Distinct())));
            var (second, _) = await GenerateReplyAsync(stricter, userPrompt, isUk, cancellationToken, numPredict: 250, temperature: 0.3);
            if (!string.IsNullOrWhiteSpace(second) && InterviewHarness.FindQuestion(second).Count == 0)
            {
                reply = second;
            }
        }

        // A reaction to a 70+ answer that only retells a fact («Значення керує React state…») tells the candidate nothing:
        // it must say what was missing, or (from 85) that nothing was. Asked once more; the second reply is kept only if it does.
        if (evaluation.TotalScore >= 70 && !string.IsNullOrWhiteSpace(reply) && !InterviewHarness.NamesGap(reply, gapForms, nothing))
        {
            DebugTraceLog.Add("AI Reaction", $"a {evaluation.TotalScore} answer, no gap named -> asking the model again");
            var completeHint = nothing == null ? string.Empty : _prompts.Text("corrections", $"{lang} name gap complete", ("nothing", nothing.Text));
            var stricter = systemPrompt + "\n" + _prompts.Text("corrections", $"{lang} name gap", ("gap", gap.Text), ("complete", completeHint));
            var (second, _) = await GenerateReplyAsync(stricter, userPrompt, isUk, cancellationToken, numPredict: 250, temperature: 0.3);
            if (!string.IsNullOrWhiteSpace(second) && InterviewHarness.FindQuestion(second).Count == 0
                && InterviewHarness.NamesGap(second, gapForms, nothing))
            {
                reply = second;
            }
        }

        // The question asked for an example and the answer has none: that is the main gap, so a reaction silent about it is asked again.
        if (MissesAskedExample(questionText, userAnswer, reply))
        {
            DebugTraceLog.Add("AI Reaction", "the question asks for an example, the answer has none, the reaction is silent -> asking the model again");
            var stricter = systemPrompt + "\n" + _prompts.Text("corrections", $"{lang} missing example");
            var (second, _) = await GenerateReplyAsync(stricter, userPrompt, isUk, cancellationToken, numPredict: 250, temperature: 0.3);
            if (!string.IsNullOrWhiteSpace(second) && InterviewHarness.FindQuestion(second).Count == 0
                && InterviewHarness.MentionsExample(second))
            {
                reply = second;
            }
        }

        var echoedUser = !string.IsNullOrWhiteSpace(reply)
            && !string.IsNullOrWhiteSpace(userAnswer)
            && (reply.Trim().Equals(userAnswer.Trim(), StringComparison.OrdinalIgnoreCase)
                || (userAnswer.Length >= 24 && reply.Contains(userAnswer[..24], StringComparison.OrdinalIgnoreCase)));

        if (!string.IsNullOrWhiteSpace(reply) && !echoedUser)
        {
            return (InterviewHarness.StripVerdicts(reply), null);
        }

        DebugTraceLog.Add("AI Reaction", echoedUser ? $"echoes the answer -> template: \"{TruncateSnippet(reply, 80)}\"" : "empty reply -> template");
        // No words from the reference or the answer: glued together they read as nonsense.
        var neutral = InterviewHarness.NeutralReaction(isUk, earlierReactions ?? []);
        return (neutral, null);
    }

    private async Task<string> GenerateIntroReactionAsync(
        string direction,
        string level,
        string userAnswer,
        bool isUk,
        CancellationToken cancellationToken)
    {
        var systemPrompt = _prompts.Text("intro-reaction", $"{Lang(isUk)} system") + Style(isUk);
        var userPrompt = _prompts.Text("intro-reaction", "user", ("direction", direction), ("level", level), ("answer", userAnswer));
        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 160, temperature: 0.35, maxSentences: 2);

        // No question, no quoted words of the candidate and no grading («гарна база»): the introduction is not scored.
        if (!string.IsNullOrWhiteSpace(reply) && !reply.Contains('?')
            && !Regex.IsMatch(reply, @"[«»""“”]|(?:^|\s)'")
            && InterviewHarness.FindPhrases(reply, InterviewHarness.VerdictPhrases).Count == 0)
        {
            return reply;
        }

        var fallback = isUk
            ? "Зрозумів, дякую. Тоді перейдемо до технічних питань."
            : "Got it, thanks. Let's move on to the technical questions.";
        return fallback;
    }

    private async Task<string> GeneratePrecheckReactionAsync(
        AnswerPrecheckKind kind,
        string questionText,
        string userAnswer,
        bool isUk,
        CancellationToken cancellationToken,
        bool explainMode = false,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null,
        bool scored = false)
    {
        var (text, _) = await GeneratePrecheckReactionStyledAsync(
            kind, questionText, userAnswer, isUk, cancellationToken, explainMode, retryAttempt, recentAssistantReplies, scored);
        return text;
    }

    private async Task<(string Text, string Emotion)> GeneratePrecheckReactionStyledAsync(
        AnswerPrecheckKind kind,
        string questionText,
        string userAnswer,
        bool isUk,
        CancellationToken cancellationToken,
        bool explainMode = false,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null,
        bool scored = false)
    {
        var snippet = TruncateSnippet(userAnswer, 120);
        var (styleIdx, variationHint) = explainMode || scored
            ? (2, string.Empty)
            : BuildRetryVariationGuidance(retryAttempt, recentAssistantReplies, isUk);
        var lang = Lang(isUk);
        var action = _prompts.Text("precheck", $"{lang} action " + (explainMode ? "explain"
            : scored ? "scored"
            : isUk && kind == AnswerPrecheckKind.Refusal ? "retry refusal"
            : "retry"));
        var system = !isUk ? "en system" : kind switch
        {
            AnswerPrecheckKind.Gibberish => "uk gibberish",
            AnswerPrecheckKind.Refusal => "uk refusal",
            AnswerPrecheckKind.CasualOrJunk => "uk casual",
            _ => "uk short"
        };
        var systemPrompt = _prompts.Text("precheck", system, ("kind", kind), ("action", action), ("variation", variationHint))
            + Style(isUk);
        var userPrompt = _prompts.Text("precheck", $"{lang} user", ("question", questionText), ("answer", snippet));
        var temp = explainMode ? 0.35 : 0.7;
        var (reply, json) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 180, temperature: temp, maxSentences: explainMode ? 3 : 2);
        var llmEmotion = ExtractJsonString(json, "emotion");

        // «Я не знаю» is not «ви забули», and a 0 is a score: such a reply says what is not true, so a template goes instead.
        var falseClaims = kind == AnswerPrecheckKind.Refusal ? InterviewHarness.FindRefusalFalseClaims(reply, userAnswer) : [];
        if (falseClaims.Count > 0)
        {
            DebugTraceLog.Add("AI Refusal", $"says what is not true ({string.Join(", ", falseClaims)}) -> template");
        }

        if (!string.IsNullOrWhiteSpace(reply)
            && falseClaims.Count == 0
            && !ContainsFalsePraise(reply)
            && !IsTooSimilarToRecentReply(reply, recentAssistantReplies))
        {
            var resolvedEmo = kind == AnswerPrecheckKind.Refusal
                ? NormalizeAvatarEmotion(llmEmotion, "sad")
                : CalmEmotion(llmEmotion);
            return (reply, resolvedEmo);
        }

        if (explainMode || scored)
        {
            return (BuildPrecheckExplainComment(kind, userAnswer, isUk), kind == AnswerPrecheckKind.Refusal ? "sad" : "thinking");
        }
        var (templateText, templateEmotion) = BuildPrecheckReactionStyled(kind, userAnswer, isUk, retryAttempt, recentAssistantReplies, styleIdx);
        return (templateText, CalmEmotion(templateEmotion));
    }

    private async Task<string> GenerateNonsenseExplainCommentAsync(
        string questionText,
        string userAnswer,
        int totalScore,
        bool isUk,
        CancellationToken cancellationToken,
        bool retryMode = false,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null)
    {
        var (text, _) = await GenerateNonsenseExplainCommentStyledAsync(
            questionText, userAnswer, totalScore, isUk, cancellationToken, retryMode, retryAttempt, recentAssistantReplies);
        return text;
    }

    private async Task<(string Text, string Emotion)> GenerateNonsenseExplainCommentStyledAsync(
        string questionText,
        string userAnswer,
        int totalScore,
        bool isUk,
        CancellationToken cancellationToken,
        bool retryMode = false,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null)
    {
        var (styleIdx, variationHint) = retryMode
            ? BuildRetryVariationGuidance(retryAttempt, recentAssistantReplies, isUk)
            : (2, string.Empty);

        var lang = Lang(isUk);
        var systemPrompt = _prompts.Text("nonsense", $"{lang} {(retryMode ? "retry" : "scored")}", ("variation", variationHint))
            + Style(isUk);
        var userPrompt = _prompts.Text("nonsense", $"{lang} user", ("question", questionText), ("answer", TruncateSnippet(userAnswer, 180)));

        var (reply, json) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 200, temperature: retryMode ? 0.7 : 0.45, maxSentences: retryMode ? 2 : 3);
        var llmEmotion = ExtractJsonString(json, "emotion");

        if (!string.IsNullOrWhiteSpace(reply)
            && !ContainsFalsePraise(reply)
            && (!retryMode || !IsTooSimilarToRecentReply(reply, recentAssistantReplies)))
        {
            var resolvedEmo = CalmEmotion(llmEmotion);
            return (reply, resolvedEmo);
        }

        return BuildNonsenseFallbackCommentStyled(userAnswer, isUk, retryMode, retryAttempt, recentAssistantReplies, styleIdx);
    }

    private static CriteriaEvaluationResult BuildCriteriaResult(
        int acc,
        int comp,
        int term,
        int clar,
        bool isUk,
        string verdict = "evaluated")
    {
        acc = Math.Clamp(acc, 0, 100);
        comp = Math.Clamp(comp, 0, 100);
        term = Math.Clamp(term, 0, 100);
        clar = Math.Clamp(clar, 0, 100);

        var techWeighted = (int)Math.Round(
            acc * WeightAccuracy +
            comp * WeightCompleteness +
            term * WeightTerminology +
            clar * WeightClarity);

        if (acc < 25)
        {
            techWeighted = Math.Min(techWeighted, acc == 0 && comp == 0 && term == 0 ? 0 : 15);
        }

        var total = Math.Clamp(techWeighted, 0, 100);
        var breakdown = new List<CriterionScoreDto>
        {
            new(isUk ? "Точність" : "Accuracy", acc, WeightAccuracy),
            new(isUk ? "Повнота" : "Completeness", comp, WeightCompleteness),
            new(isUk ? "Термінологія" : "Terminology", term, WeightTerminology),
            new(isUk ? "Ясність" : "Clarity", clar, WeightClarity)
        };
        var map = new Dictionary<string, int>
        {
            ["accuracy"] = acc,
            ["completeness"] = comp,
            ["terminology"] = term,
            ["clarity"] = clar
        };

        map["total"] = total;
        return new CriteriaEvaluationResult(total, breakdown, map, verdict);
    }

    private static string FindQuestionMessageForLastUserAnswer(List<InterviewMessageDto> transcript)
    {
        var lastUserIdx = transcript.FindLastIndex(m => m.Role == "user");
        if (InterviewHarness.UsesKinds(transcript))
        {
            var questionIdx = InterviewHarness.FindQuestionIndexBefore(transcript, lastUserIdx >= 0 ? lastUserIdx : transcript.Count);
            return questionIdx >= 0 ? transcript[questionIdx].Content : string.Empty;
        }
        if (lastUserIdx <= 0)
        {
            return transcript.LastOrDefault(m => m.Role == "assistant")?.Content ?? string.Empty;
        }

        // Skip assistant retry/reaction replies (which follow a user message) and pick the question prompt.
        for (int i = lastUserIdx - 1; i >= 0; i--)
        {
            if (transcript[i].Role == "assistant" && (i == 0 || transcript[i - 1].Role != "user"))
            {
                return transcript[i].Content;
            }
        }
        for (int i = lastUserIdx - 1; i >= 0; i--)
        {
            if (transcript[i].Role == "assistant")
            {
                return transcript[i].Content;
            }
        }
        return string.Empty;
    }

    private static (int RetryAttempt, List<string> RecentAssistantReplies) ExtractRetryContext(List<InterviewMessageDto> transcript)
    {
        var recent = new List<string>();
        var lastUserIdx = transcript.FindLastIndex(m => m.Role == "user");
        for (int i = lastUserIdx - 1; i >= 0; i--)
        {
            var msg = transcript[i];
            if (!string.Equals(msg.Role, "assistant", StringComparison.Ordinal))
            {
                continue;
            }
            if (msg.Criteria is { Count: > 0 } || i == 0 || !string.Equals(transcript[i - 1].Role, "user", StringComparison.Ordinal))
            {
                break;
            }
            if (!string.IsNullOrWhiteSpace(msg.Content))
            {
                recent.Add(msg.Content.Trim());
            }
        }
        recent.Reverse();
        return (recent.Count + 1, recent);
    }

    /// <summary>
    /// Asks the model for a reply and turns it into plain spoken text (see <see cref="InterviewHarness.Humanize"/>;
    /// a long reply keeps its paragraphs and code, see <see cref="InterviewHarness.HumanizeLong"/>).
    /// A Ukrainian reply must address the candidate on «ви». If it slips into «ти», the model is asked once more;
    /// if the second reply slips too, the reply is empty and the caller uses its own template.
    /// </summary>
    private async Task<(string Reply, JsonElement? Json)> GenerateReplyAsync(
        string systemPrompt,
        string userPrompt,
        bool isUk,
        CancellationToken cancellationToken,
        int numPredict,
        double temperature,
        int maxSentences = 3,
        string field = "reply")
    {
        var (reply, json, _) = await GenerateReplyCoreAsync(
            systemPrompt, userPrompt, isUk, cancellationToken, numPredict, temperature, maxSentences, field, longForm: false);
        return (reply, json);
    }

    /// <summary>
    /// A long reply (reference answer, explanation of the score): paragraphs and code are kept, and the model
    /// gets more time (<see cref="_longReplyLimit"/>). TimedOut says the model gave no reply in that time.
    /// </summary>
    private async Task<(string Reply, bool TimedOut)> GenerateLongReplyAsync(
        string systemPrompt,
        string userPrompt,
        bool isUk,
        CancellationToken cancellationToken,
        int numPredict,
        double temperature,
        int maxSentences)
    {
        var (reply, _, timedOut) = await GenerateReplyCoreAsync(
            systemPrompt, userPrompt, isUk, cancellationToken, numPredict, temperature, maxSentences, "reply", longForm: true);
        return (reply, timedOut);
    }

    private async Task<(string Reply, JsonElement? Json, bool TimedOut)> GenerateReplyCoreAsync(
        string systemPrompt,
        string userPrompt,
        bool isUk,
        CancellationToken cancellationToken,
        int numPredict,
        double temperature,
        int maxSentences,
        string field,
        bool longForm)
    {
        string Clean(JsonElement? reply) => longForm
            ? (InterviewHarness.CutInFirstSentence(ExtractJsonString(reply, field))
                ? string.Empty
                : InterviewHarness.HumanizeLong(ExtractJsonString(reply, field), maxSentences))
            : InterviewHarness.Humanize(TrimIncompleteTrailingSentence(ExtractJsonString(reply, field)), maxSentences);
        var limit = longForm ? _longReplyLimit : _replyLimit;

        var (json, timedOut) = await CallModelAsync(systemPrompt, userPrompt, cancellationToken, numPredict, temperature, limit);
        if (timedOut)
        {
            return (string.Empty, null, true);
        }
        var reply = Clean(json);
        if (reply.Length == 0)
        {
            // A reply that came back empty or cut off (a straight quote inside the JSON ends it early): one more try.
            DebugTraceLog.Add("AI Reply", "empty or cut-off reply -> asking the model again");
            (json, timedOut) = await CallModelAsync(systemPrompt + "\n" + _prompts.Text("corrections", $"{Lang(isUk)} quotes"),
                userPrompt, cancellationToken, numPredict, temperature, limit);
            if (timedOut)
            {
                return (string.Empty, null, true);
            }
            reply = Clean(json);
        }

        // Code written into the sentences of a long reply is dropped by the cleanup: ask once for a proper ``` block.
        if (longForm && InterviewHarness.HasLooseCode(ExtractJsonString(json, field)))
        {
            DebugTraceLog.Add("AI Reply", "code inside the text -> asking the model again");
            var (again, againTimedOut) = await CallModelAsync(systemPrompt + "\n" + _prompts.Text("corrections", $"{Lang(isUk)} code block"),
                userPrompt, cancellationToken, numPredict, temperature, limit);
            if (againTimedOut)
            {
                return (string.Empty, null, true);
            }
            if (!InterviewHarness.HasLooseCode(ExtractJsonString(again, field)) && Clean(again) is { Length: > 0 } cleaned)
            {
                (json, reply) = (again, cleaned);
            }
        }

        // «Hук»: a word with a Latin letter in the middle of Cyrillic ones. Ask once more; if it stays, the first reply stays.
        var mixed = InterviewHarness.FindMixedWords(reply);
        if (mixed.Count > 0)
        {
            DebugTraceLog.Add("AI Script", $"mixed letters ({string.Join(", ", mixed)}) -> asking the model again");
            (json, timedOut) = await CallModelAsync(
                systemPrompt + "\n" + _prompts.Text("corrections", $"{Lang(isUk)} mixed script", ("words", string.Join(", ", mixed))),
                userPrompt, cancellationToken, numPredict, temperature, limit);
            if (timedOut)
            {
                return (string.Empty, null, true);
            }
            var again = Clean(json);
            if (again.Length > 0 && InterviewHarness.FindMixedWords(again).Count == 0)
            {
                reply = again;
            }
        }

        // The interviewer never reproaches the candidate («ви заплуталися»): ask once more, then the caller's template.
        var reproach = InterviewHarness.FindPhrases(reply, InterviewHarness.ReproachPhrases);
        if (reproach.Count > 0)
        {
            DebugTraceLog.Add("AI Reproach", $"({string.Join(", ", reproach)}) -> asking the model again");
            (json, timedOut) = await CallModelAsync(
                systemPrompt + "\n" + _prompts.Text("corrections", $"{Lang(isUk)} reproach", ("words", string.Join(", ", reproach))),
                userPrompt, cancellationToken, numPredict, temperature, limit);
            if (timedOut)
            {
                return (string.Empty, null, true);
            }
            reply = Clean(json);
            if (InterviewHarness.FindPhrases(reply, InterviewHarness.ReproachPhrases).Count > 0)
            {
                DebugTraceLog.Add("AI Reproach", "again -> template");
                return (string.Empty, json, false);
            }
        }

        // A dictated answer is not quoted back: ask once more, then the caller's template.
        if (DictatedAnswer.Value is { } dictated && reply.Length > 0)
        {
            var quoted = InterviewHarness.FindQuotedAnswerWords(reply, dictated);
            if (quoted.Count > 0)
            {
                DebugTraceLog.Add("AI Voice", $"quotes the dictated answer ({string.Join(", ", quoted)}) -> asking the model again");
                (json, timedOut) = await CallModelAsync(
                    systemPrompt + "\n" + _prompts.Text("corrections", $"{Lang(isUk)} voice quote", ("words", string.Join(", ", quoted))),
                    userPrompt, cancellationToken, numPredict, temperature, limit);
                if (timedOut)
                {
                    return (string.Empty, null, true);
                }
                reply = Clean(json);
                if (InterviewHarness.FindQuotedAnswerWords(reply, dictated).Count > 0)
                {
                    DebugTraceLog.Add("AI Voice", "quotes it again -> template");
                    return (string.Empty, json, false);
                }
            }
        }

        if (!isUk || reply.Length == 0)
        {
            return (reply, json, false);
        }

        InterviewHarness.FormalAddressStats.CountChecked();
        var informal = InterviewHarness.FindInformalUk(reply);
        if (informal.Count == 0)
        {
            return (reply, json, false);
        }

        InterviewHarness.FormalAddressStats.CountRetried();
        DebugTraceLog.Add("AI Formal", $"«ти» ({string.Join(", ", informal)}) -> asking the model again");
        var stricter = systemPrompt + "\n" + _prompts.Text("corrections", "uk informal", ("words", string.Join(", ", informal)));
        (json, timedOut) = await CallModelAsync(stricter, userPrompt, cancellationToken, numPredict, temperature, limit);
        if (timedOut)
        {
            return (string.Empty, null, true);
        }
        reply = Clean(json);
        if (reply.Length > 0 && InterviewHarness.FindInformalUk(reply).Count == 0)
        {
            return (reply, json, false);
        }

        InterviewHarness.FormalAddressStats.CountFellBack();
        DebugTraceLog.Add("AI Formal", "«ти» again -> template");
        return (string.Empty, json, false);
    }

    private async Task<JsonElement?> TryCallOllamaJsonAsync(
        string systemPrompt,
        string userPrompt,
        CancellationToken cancellationToken,
        int numPredict = 200,
        double temperature = 0.2)
        => (await CallModelAsync(systemPrompt, userPrompt, cancellationToken, numPredict, temperature, _replyLimit)).Json;

    /// <summary>One call to the model with its own time limit; TimedOut says the limit ran out.</summary>
    private async Task<(JsonElement? Json, bool TimedOut)> CallModelAsync(
        string systemPrompt,
        string userPrompt,
        CancellationToken cancellationToken,
        int numPredict,
        double temperature,
        TimeSpan limit)
    {
        // Demo mode: no model at all. Every reply falls back to the harness's own templates and heuristics,
        // so the interview still runs to its report the same way, only without the model's words.
        if (_aiMode?.IsMock == true)
        {
            return (null, false);
        }

        using var timer = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        timer.CancelAfter(limit);
        JsonElement? json = null;
        try
        {
            json = await CallModelOnceAsync(systemPrompt, userPrompt, timer.Token, numPredict, temperature);
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            // The time limit ran out; reported below.
        }

        if (timer.IsCancellationRequested && !cancellationToken.IsCancellationRequested)
        {
            _logger.LogWarning("The model gave no reply in {Seconds} s.", limit.TotalSeconds);
            DebugTraceLog.Add("AI Timeout", $"no reply in {limit.TotalSeconds:0} s");
            return (null, true);
        }
        return (json, false);
    }

    private async Task<JsonElement?> CallModelOnceAsync(
        string systemPrompt,
        string userPrompt,
        CancellationToken cancellationToken,
        int numPredict,
        double temperature)
    {
        if (_aiMode is { IsCloud: true })
        {
            return await TryCallCloudJsonAsync(systemPrompt, userPrompt, cancellationToken, numPredict, temperature);
        }

        var model = _aiMode?.OllamaModel
                    ?? _config["AI:OllamaModel"]
                    ?? Environment.GetEnvironmentVariable("OLLAMA_MODEL")
                    ?? "gemma4:e4b";
        var ollamaUrl = (_aiMode?.OllamaUrl
                         ?? _config["AI:OllamaUrl"]
                         ?? Environment.GetEnvironmentVariable("OLLAMA_URL")
                         ?? "http://127.0.0.1:11434").TrimEnd('/');

        var payload = new
        {
            model,
            messages = new object[]
            {
                new { role = "system", content = systemPrompt },
                new { role = "user", content = userPrompt }
            },
            format = "json",
            think = false,
            stream = false,
            keep_alive = "30m",
            options = new
            {
                temperature,
                repeat_penalty = 1.15,
                num_predict = numPredict,
                num_ctx = 4096
            }
        };

        try
        {
            using var response = await _httpClient.PostAsJsonAsync($"{ollamaUrl}/api/chat", payload, cancellationToken);
            response.EnsureSuccessStatusCode();

            var body = await response.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
            var rawText = string.Empty;
            if (body.TryGetProperty("message", out var msgProp)
                && msgProp.TryGetProperty("content", out var contentProp)
                && contentProp.ValueKind == JsonValueKind.String)
            {
                rawText = contentProp.GetString()?.Trim() ?? string.Empty;
            }
            else if (body.TryGetProperty("response", out var respProp)
                     && respProp.ValueKind == JsonValueKind.String)
            {
                rawText = respProp.GetString()?.Trim() ?? string.Empty;
            }

            return ExtractJsonElementFromModelText(rawText);
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Local Ollama call failed for model {Model}; using deterministic fallback.", model);
            return null;
        }
    }

    private async Task<JsonElement?> TryCallCloudJsonAsync(
        string systemPrompt,
        string userPrompt,
        CancellationToken cancellationToken,
        int numPredict,
        double temperature)
    {
        var baseUrl = (_aiMode?.CloudBaseUrl
                       ?? _config["AI:BaseUrl"]
                       ?? Environment.GetEnvironmentVariable("AI_BASE_URL")
                       ?? "https://api.groq.com/openai/v1").Trim().TrimEnd('/');
        var apiKey = (_aiMode?.CloudApiKey
                      ?? _config["AI:ApiKey"]
                      ?? Environment.GetEnvironmentVariable("AI_API_KEY")
                      ?? string.Empty).Trim();
        var model = (_aiMode?.CloudModel
                     ?? _config["AI:Model"]
                     ?? Environment.GetEnvironmentVariable("AI_MODEL")
                     ?? "openai/gpt-oss-120b").Trim();

        if (string.IsNullOrWhiteSpace(apiKey))
        {
            _logger.LogWarning("Cloud AI provider selected, but AI:ApiKey is empty. Add your key to apps/api/appsettings.Local.json.");
            DebugTraceLog.Add("AI Error", "Cloud API key is missing in appsettings.Local.json (AI:ApiKey)");
            return null;
        }

        try
        {
            var (status, responseBody) = await SendCloudChatCompletionAsync(baseUrl, apiKey, model, systemPrompt, userPrompt, numPredict, temperature, cancellationToken);
            if (status == System.Net.HttpStatusCode.NotFound)
            {
                var discoveredModel = await TryDiscoverAvailableCloudChatModelAsync(baseUrl, apiKey, model, cancellationToken);
                if (!string.IsNullOrWhiteSpace(discoveredModel) && !discoveredModel.Equals(model, StringComparison.OrdinalIgnoreCase))
                {
                    _logger.LogWarning("Cloud model '{OldModel}' returned HTTP 404; switching to '{NewModel}'.", model, discoveredModel);
                    DebugTraceLog.Add("AI Switch", $"Cloud 404 on {model} -> switched to {discoveredModel}");
                    _aiMode?.UpdateCloudModel(discoveredModel);
                    model = discoveredModel;
                    (status, responseBody) = await SendCloudChatCompletionAsync(baseUrl, apiKey, model, systemPrompt, userPrompt, numPredict, temperature, cancellationToken);
                }
            }

            if ((int)status < 200 || (int)status >= 300)
            {
                _logger.LogWarning("Cloud AI call failed ({Status}) for model {Model}: {Body}",
                    (int)status, model, responseBody);
                DebugTraceLog.Add("AI Error", $"Cloud HTTP {(int)status} ({model})");
                return null;
            }

            using var doc = JsonDocument.Parse(responseBody);
            var body = doc.RootElement;
            string rawText = string.Empty;
            if (body.TryGetProperty("choices", out var choices)
                && choices.ValueKind == JsonValueKind.Array
                && choices.GetArrayLength() > 0)
            {
                var message = choices[0].GetProperty("message");
                if (message.TryGetProperty("content", out var contentProp) && contentProp.ValueKind == JsonValueKind.String)
                {
                    rawText = contentProp.GetString()?.Trim() ?? string.Empty;
                }
            }

            return ExtractJsonElementFromModelText(rawText);
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Cloud AI call failed for model {Model}; using deterministic fallback.", model);
            DebugTraceLog.Add("AI Error", $"Cloud call failed ({model}): {ex.Message}");
            return null;
        }
    }

    private async Task<(System.Net.HttpStatusCode Status, string Body)> SendCloudChatCompletionAsync(
        string baseUrl,
        string apiKey,
        string model,
        string systemPrompt,
        string userPrompt,
        int numPredict,
        double temperature,
        CancellationToken cancellationToken)
    {
        var payload = new
        {
            model,
            messages = new[]
            {
                new { role = "system", content = systemPrompt },
                new { role = "user", content = userPrompt }
            },
            temperature,
            max_tokens = Math.Max(numPredict, 256)
        };

        using var request = new HttpRequestMessage(HttpMethod.Post, $"{baseUrl}/chat/completions")
        {
            Content = JsonContent.Create(payload)
        };
        request.Headers.Authorization = new System.Net.Http.Headers.AuthenticationHeaderValue("Bearer", apiKey);

        using var response = await _httpClient.SendAsync(request, cancellationToken);
        var text = await response.Content.ReadAsStringAsync(cancellationToken);
        return (response.StatusCode, text);
    }

    private async Task<string?> TryDiscoverAvailableCloudChatModelAsync(
        string baseUrl,
        string apiKey,
        string failedModel,
        CancellationToken cancellationToken)
    {
        try
        {
            using var request = new HttpRequestMessage(HttpMethod.Get, $"{baseUrl}/models");
            request.Headers.Authorization = new System.Net.Http.Headers.AuthenticationHeaderValue("Bearer", apiKey);
            using var response = await _httpClient.SendAsync(request, cancellationToken);
            if (!response.IsSuccessStatusCode) return null;

            var body = await response.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
            if (!body.TryGetProperty("data", out var data) || data.ValueKind != JsonValueKind.Array) return null;

            var candidates = new List<string>();
            foreach (var item in data.EnumerateArray())
            {
                if (!item.TryGetProperty("id", out var idProp) || idProp.ValueKind != JsonValueKind.String) continue;
                var id = idProp.GetString()?.Trim();
                if (string.IsNullOrWhiteSpace(id) || id.Equals(failedModel, StringComparison.OrdinalIgnoreCase)) continue;
                var low = id.ToLowerInvariant();
                if (low.Contains("whisper") || low.Contains("guard") || low.Contains("orpheus") || low.Contains("tts") || low.Contains("embed"))
                {
                    continue;
                }
                candidates.Add(id);
            }

            if (candidates.Count == 0) return null;
            string[] preferred = ["openai/gpt-oss-120b", "qwen/qwen3.8-27b", "openai/gpt-oss-20b", "llama-3.3-70b-versatile", "llama-3.1-8b-instant"];
            foreach (var pref in preferred)
            {
                var found = candidates.FirstOrDefault(c => c.Equals(pref, StringComparison.OrdinalIgnoreCase));
                if (found != null) return found;
            }
            return candidates[0];
        }
        catch
        {
            return null;
        }
    }

    private static JsonElement? ExtractJsonElementFromModelText(string rawText)
    {
        if (string.IsNullOrWhiteSpace(rawText))
        {
            return null;
        }
        var match = Regex.Match(rawText, @"\{[\s\S]*\}");
        if (!match.Success)
        {
            return null;
        }
        using var doc = JsonDocument.Parse(match.Value);
        return doc.RootElement.Clone();
    }

    private static bool TryReadScore(JsonElement json, string propName, out int value)
    {
        value = 0;
        if (!json.TryGetProperty(propName, out var prop))
        {
            return false;
        }
        if (prop.ValueKind == JsonValueKind.Number && prop.TryGetInt32(out value))
        {
            return true;
        }
        if (prop.ValueKind == JsonValueKind.String && int.TryParse(prop.GetString(), out value))
        {
            return true;
        }
        return false;
    }

    private static string? ExtractJsonString(JsonElement? element, string propertyName)
    {
        if (element.HasValue
            && element.Value.TryGetProperty(propertyName, out var prop)
            && prop.ValueKind == JsonValueKind.String)
        {
            return prop.GetString()?.Trim();
        }
        return null;
    }

    private static (int acc, int comp, int term, int clar) ComputeKeywordFallbackCriteria(string expectedAnswer, string userAnswer)
    {
        if (AssessCandidateAnswerQuality(userAnswer, expectedAnswer) != AnswerPrecheckKind.None)
        {
            return (0, 0, 0, 0);
        }

        var low = userAnswer.ToLowerInvariant().Trim();
        if (string.IsNullOrWhiteSpace(expectedAnswer))
        {
            var baseVal = Math.Clamp(35 + Math.Min(45, userAnswer.Length / 4), 20, 85);
            return (baseVal, baseVal, baseVal, baseVal);
        }

        var expectedTokens = Regex.Matches(expectedAnswer.ToLowerInvariant(), @"[\p{L}\p{N}]{4,}")
            .Select(m => m.Value)
            .Distinct()
            .ToList();

        if (expectedTokens.Count == 0)
        {
            return (60, 55, 60, 65);
        }

        // Stem-aware matching (matches 5-char stems so Ukrainian/English inflections match reliably)
        var hits = 0;
        foreach (var token in expectedTokens)
        {
            var stem = token.Length >= 6 ? token[..Math.Max(5, token.Length - 2)] : token;
            if (low.Contains(stem, StringComparison.Ordinal))
            {
                hits++;
            }
        }

        if (hits == 0)
        {
            return (0, 0, 0, 0);
        }

        var hasReasoning = Regex.IsMatch(low, @"(?:тому що|оскільки|за рахунок|дозволяє|забезпечує|на відміну|компроміс|складність|наприклад|because|allows|ensures|whereas|trade-?off|for example)");
        var reasoningBonus = hasReasoning ? 8 : 0;

        var ratio = (double)hits / Math.Min(expectedTokens.Count, 8);
        var acc = Math.Clamp((int)Math.Round(28 + ratio * 66 + reasoningBonus), 20, 96);
        var comp = Math.Clamp((int)Math.Round(18 + ratio * 74 + (userAnswer.Length >= 90 ? 6 : 0)), 12, 95);
        var term = Math.Clamp((int)Math.Round(26 + ratio * 68), 20, 95);
        var clar = Math.Clamp((userAnswer.Length > 45 ? 76 : 54) + reasoningBonus, 20, 94);
        return (acc, comp, term, clar);
    }

    private static readonly HashSet<string> ConsonantTechTerms = new(StringComparer.OrdinalIgnoreCase)
    {
        "http", "https", "html", "html5", "css3", "scss", "less", "json", "xml", "yml", "yaml",
        "sql", "nosql", "jwt", "mvc", "mvvm", "mvp", "tdd", "bdd", "ddd", "cqrs", "grpc", "rpc",
        "tcp", "udp", "dns", "tls", "ssl", "ssh", "vpn", "cdn", "waf", "vpc", "k8s", "npm", "npx",
        "cli", "sdk", "jdk", "jvm", "clr", "cpu", "ram", "hdd", "ssd", "dry", "kiss", "srp", "ocp",
        "lsp", "isp", "dip", "2pc", "3nf", "ttl", "rps", "qps", "mttr", "mttf", "sync", "ctrl",
        "prop", "props", "nginx", "csrf", "cors", "xss", "crud", "rest", "soap", "wasm", "vite",
        "next", "nuxt", "jest", "mock", "refs", "helm", "lint", "cron", "bash", "grep", "curl",
        "ping", "port", "host", "root", "sudo", "chmod", "chown", "push", "pull", "fork", "diff",
        "blob", "tree", "hash", "salt", "scrum", "sprint", "burn", "risk", "plan", "test", "bugs",
        "spec", "user", "stub", "flux", "hook", "hooks", "form", "grid", "flex", "post", "drop",
        "join", "view", "lock", "acid", "http2", "http3", "smtp", "icmp", "ipv4", "ipv6", "pods",
        "node", "nodes", "kind", "sast", "dast", "trivy", "vault", "logs", "rbac", "oidc", "saml",
        "oauth", "dom", "api", "orm", "e2e"
    };

    private static readonly string[] KeyboardSmashSequences =
    {
        "qwerty", "qwert", "asdf", "zxcv", "йцуке", "фіва", "олдж", "ячсм",
        "ghbds", "ghbdt", "ntcn", "ghjcnj", "rfr ltk"
    };

    private static readonly HashSet<string> RefusalPhrases = new(StringComparer.OrdinalIgnoreCase)
    {
        "не знаю", "незнаю", "хз", "не пам'ятаю", "не памятаю", "не впевнений", "не шарю",
        "поняття не маю", "без поняття", "пропустити", "далі", "наступне", "забув", "забула",
        "idk", "i don't know", "dont know", "no idea", "pass", "skip", "next", "-", "?"
    };

    private static readonly HashSet<string> CasualJunkPhrases = new(StringComparer.OrdinalIgnoreCase)
    {
        "привіт", "хай", "ку", "добрий день", "здарова", "hello", "hi", "hey",
        "тест", "перевірка", "норм", "ок", "окей", "ok", "okay", "добре",
        "пофіг", "байдуже", "шлак", "фігня", "дурниця", "маячня", "нічого",
        "бла бла", "бла-бла", "bla bla", "blah", "lol", "лол", "haha", "ахах", "хаха"
    };

    private static readonly Regex ProfanityOrAbuseRegex = new(
        @"(^|[^\p{L}])(нахуй|нахер|пошел\s+на|іди\s+на|іді\s+на|йди\s+на|пизд|хуй|хує|єба|еба|блять|блядь|сука|курва|мудак|долбо|їба|дебіл|дурень|тупий|fuck|shit|bitch|asshole|idiot|stfu)($|[^\p{L}])",
        RegexOptions.IgnoreCase | RegexOptions.Compiled | RegexOptions.CultureInvariant);

    /// <summary>
    /// The introduction is not scored: a short honest story («досвіду немає», «я студент», typos included) is fine.
    /// Empty answers, keyboard smashes, refusals, profanity/abuse or bare «ок»/«привіт» are asked for again.
    /// </summary>
    private static AnswerPrecheckKind AssessIntroAnswer(string userAnswer)
    {
        var kind = AssessCandidateAnswerQuality(userAnswer, string.Empty);
        if (kind is AnswerPrecheckKind.Gibberish
            or AnswerPrecheckKind.EmptyOrTooShort
            or AnswerPrecheckKind.CasualOrJunk
            or AnswerPrecheckKind.Refusal)
        {
            return kind;
        }
        var normalized = Regex.Replace((userAnswer ?? string.Empty).Trim().ToLowerInvariant(), @"\s+", " ").TrimEnd('.', '!', '?');
        if (ProfanityOrAbuseRegex.IsMatch(normalized))
        {
            return AnswerPrecheckKind.CasualOrJunk;
        }
        return CasualJunkPhrases.Contains(normalized) ? AnswerPrecheckKind.CasualOrJunk : AnswerPrecheckKind.None;
    }

    private static AnswerPrecheckKind AssessCandidateAnswerQuality(string userAnswer, string expectedAnswer)
    {
        var trimmed = (userAnswer ?? string.Empty).Trim();
        if (string.IsNullOrWhiteSpace(trimmed))
        {
            return AnswerPrecheckKind.EmptyOrTooShort;
        }

        var normalized = Regex.Replace(trimmed.ToLowerInvariant(), @"\s+", " ").TrimEnd('.', '!', '?');
        if (RefusalPhrases.Contains(normalized))
        {
            return AnswerPrecheckKind.Refusal;
        }
        if (CasualJunkPhrases.Contains(normalized) || ProfanityOrAbuseRegex.IsMatch(normalized))
        {
            return AnswerPrecheckKind.CasualOrJunk;
        }

        var alnumMatches = Regex.Matches(normalized, @"[\p{L}\p{N}]");
        if (alnumMatches.Count < 4)
        {
            return AnswerPrecheckKind.EmptyOrTooShort;
        }

        var wordTokens = Regex.Matches(normalized, @"[\p{L}]+")
            .Select(m => m.Value)
            .ToList();

        if (wordTokens.Count == 0)
        {
            return AnswerPrecheckKind.Gibberish;
        }

        var compact = Regex.Replace(normalized, @"[^a-zа-яіїєґ0-9]", "");
        if (KeyboardSmashSequences.Any(seq => compact.Contains(seq, StringComparison.Ordinal))
            || Regex.IsMatch(compact, @"(.)\1{3,}")
            || (compact.Length >= 6 && Regex.IsMatch(compact, @"^(.{2,4})\1+$")))
        {
            return AnswerPrecheckKind.Gibberish;
        }

        var badTokens = 0;
        foreach (var token in wordTokens)
        {
            if (token.Length >= 4 && !ConsonantTechTerms.Contains(token))
            {
                var hasVowel = Regex.IsMatch(token, @"[aeiouyаеєиіїоуюяёыэ]");
                var tooManyConsonants = Regex.IsMatch(token, @"[^aeiouyаеєиіїоуюяёыэ]{6,}");
                if (!hasVowel || tooManyConsonants)
                {
                    badTokens++;
                }
            }
        }

        if (badTokens > 0 && badTokens * 2 >= wordTokens.Count)
        {
            return AnswerPrecheckKind.Gibberish;
        }

        if (wordTokens.Count <= 8)
        {
            var hasExpectedHit = !string.IsNullOrWhiteSpace(expectedAnswer)
                && wordTokens.Any(w => w.Length >= 4 && expectedAnswer.Contains(w, StringComparison.OrdinalIgnoreCase));

            if (!hasExpectedHit)
            {
                if (Regex.IsMatch(normalized, @"(?:^|\b)(?:не знаю|незнаю|не пам'ятаю|не памятаю|забув|забула|не шарю|поняття не маю|без поняття|хз|idk|don't know|dont know|no idea)(?:\b|$)"))
                {
                    return AnswerPrecheckKind.Refusal;
                }

                if (Regex.IsMatch(normalized, @"^(?:привіт|хай|здарова|добрий день|доброго дня|як справи|як твої справи|як ти|hello|hi|hey|how are you)(?:\b|,|$)"))
                {
                    return AnswerPrecheckKind.CasualOrJunk;
                }
            }
        }

        if (wordTokens.Count == 1 && normalized.Length < 15)
        {
            var single = wordTokens[0];
            var inExpected = !string.IsNullOrWhiteSpace(expectedAnswer)
                && expectedAnswer.Contains(single, StringComparison.OrdinalIgnoreCase);
            if (!inExpected && !ConsonantTechTerms.Contains(single))
            {
                return AnswerPrecheckKind.CasualOrJunk;
            }
        }

        return AnswerPrecheckKind.None;
    }

    private static (string Text, string Emotion) BuildPrecheckReactionStyled(
        AnswerPrecheckKind kind,
        string userAnswer,
        bool isUk,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null,
        int preferredStyleIdx = -1)
    {
        var snippet = TruncateSnippet(userAnswer, 48);
        IReadOnlyList<(string Text, string Emotion)> templates = (kind, isUk) switch
        {
            (AnswerPrecheckKind.Gibberish, true) =>
            [
                ($"«{snippet}» я не можу прочитати як відповідь. Спробуйте ще раз своїми словами.", "smirk"),
                ($"Схоже, випадково натиснулись клавіші. Розкажіть своїми словами, як це працює.", "thinking"),
                ($"З «{snippet}» я не зрозумію ваш хід думок. Спробуйте пояснити ще раз.", "skeptical"),
                ($"Це не схоже на відповідь. Напишіть, будь ласка, по суті питання.", "skeptical"),
                ($"Набір символів я не зарахую. Дайте відповідь по суті, і підемо далі.", "anger"),
                ($"Спробуйте ще раз, коротко і по суті питання.", "skeptical")
            ],
            (AnswerPrecheckKind.Gibberish, false) =>
            [
                ($"I can't read \"{snippet}\" as an answer. Try again in your own words.", "smirk"),
                ($"Looks like some keys got pressed by accident. Tell me in your own words how it works.", "thinking"),
                ($"\"{snippet}\" doesn't show me how you think. Try explaining it again.", "skeptical"),
                ($"That doesn't look like an answer. Please answer the question itself.", "skeptical"),
                ($"I can't count random characters. Give me a real answer and we'll move on.", "anger"),
                ($"Try once more, briefly and on the question itself.", "skeptical")
            ],
            (AnswerPrecheckKind.Refusal, true) =>
            [
                ("Добре, буває. Можете глянути, яку відповідь я чекав, або підемо далі.", "sad"),
                ("Зрозумів, без підказки зараз складно. Можу розповісти, що я хотів почути.", "thinking"),
                ("Окей, чесно. Подивіться, яку відповідь я чекав, це швидко освіжить тему.", "thinking")
            ],
            (AnswerPrecheckKind.Refusal, false) =>
            [
                ("Okay, that happens. You can see what answer I expected, or we move on.", "sad"),
                ("Got it, hard without a hint right now. I can tell you what I wanted to hear.", "thinking"),
                ("Fair enough. Look at the answer I expected, it will refresh the topic quickly.", "thinking")
            ],
            (AnswerPrecheckKind.CasualOrJunk, true) =>
            [
                ($"«{snippet}» залишимо на потім. Що скажете саме по питанню?", "smirk"),
                ("Це не про питання. Спробуйте відповісти по темі.", "skeptical"),
                ("Давайте повернемось до питання. Як ви це розумієте?", "thinking"),
                ("Без відповіді по темі я не зможу оцінити. Спробуйте ще раз.", "anger")
            ],
            (AnswerPrecheckKind.CasualOrJunk, false) =>
            [
                ($"Let's leave \"{snippet}\" for later. What do you say about the question itself?", "smirk"),
                ("That's not about the question. Try answering on topic.", "skeptical"),
                ("Let's get back to the question. How do you understand it?", "thinking"),
                ("I can't rate it without an answer on topic. Try again.", "anger")
            ],
            (_, true) =>
            [
                ("Замало, щоб зрозуміти вашу думку. Розкажіть трохи детальніше.", "thinking"),
                ("Тут майже нічого немає. Спробуйте пояснити своїми словами.", "skeptical"),
                ("Дуже коротко. Додайте кілька речень по суті.", "anger")
            ],
            (_, false) =>
            [
                ("That's too little to follow your thinking. Tell me a bit more.", "thinking"),
                ("There's almost nothing here. Try explaining it in your own words.", "skeptical"),
                ("Very short. Add a few sentences on the substance.", "anger")
            ]
        };

        return PickDistinctStyledTemplate(templates, snippet, recentAssistantReplies, retryAttempt, preferredStyleIdx);
    }

    private static (string Text, string Emotion) BuildNonsenseFallbackCommentStyled(
        string userAnswer,
        bool isUk,
        bool retryMode,
        int retryAttempt,
        IReadOnlyList<string>? recentAssistantReplies,
        int preferredStyleIdx = -1)
    {
        var snippet = TruncateSnippet(userAnswer, 48);
        if (!retryMode)
        {
            IReadOnlyList<(string Text, string Emotion)> explainTemplates = isUk
                ? [
                    ($"«{snippet}» не відповідає на питання, тому я її не зарахував. Подивіться, яку відповідь я чекав.", "thinking"),
                    ($"У «{snippet}» немає того, про що я питав. Порівняйте з відповіддю, яку я чекав.", "thinking"),
                    ("Ця відповідь не про те, що я питав, тому я її не зарахував. Подивіться, яку відповідь я чекав.", "thinking")
                ]
                : [
                    ($"\"{snippet}\" doesn't answer the question, so I didn't count it. See what answer I expected.", "thinking"),
                    ($"\"{snippet}\" doesn't touch what I asked. Compare it with the answer I expected.", "thinking"),
                    ("This answer isn't about what I asked, so I didn't count it. See what answer I expected.", "thinking")
                ];
            return PickDistinctStyledTemplate(explainTemplates, snippet, recentAssistantReplies, retryAttempt, preferredStyleIdx);
        }

        IReadOnlyList<(string Text, string Emotion)> retryTemplates = isUk
            ? [
                ($"Не бачу, як «{snippet}» стосується питання. Спробуйте ще раз по темі.", "thinking"),
                ($"Це не те, про що я питав. Як ви розумієте саме це питання?", "thinking"),
                ($"«{snippet}» тут не підходить. Відповідайте по суті, і підемо далі.", "thinking"),
                ("Це не про те питання. Спробуйте ще раз, по темі.", "thinking")
            ]
            : [
                ($"I don't see how \"{snippet}\" relates to the question. Try again on topic.", "thinking"),
                ("That's not what I asked. How do you understand this question?", "thinking"),
                ($"\"{snippet}\" doesn't fit here. Answer the substance and we'll move on.", "thinking"),
                ("That's off topic. Try once more on the question itself.", "thinking")
            ];
        return PickDistinctStyledTemplate(retryTemplates, snippet, recentAssistantReplies, retryAttempt, preferredStyleIdx);
    }

    private (int StyleIndex, string GuidanceText) BuildRetryVariationGuidance(
        int retryAttempt,
        IReadOnlyList<string>? recentAssistantReplies,
        bool isUk)
    {
        var styleIdx = retryAttempt >= 3
            ? (Random.Shared.Next(0, 2) == 0 ? 2 : 3)
            : (Math.Max(0, retryAttempt - 1) + Random.Shared.Next(0, 4)) % 4;
        var lang = Lang(isUk);
        var angleLine = _prompts.Text("retry-tone", $"{lang} tone {styleIdx}");

        if (retryAttempt >= 2)
        {
            angleLine += " " + _prompts.Text("retry-tone", $"{lang} attempt", ("attempt", retryAttempt));
        }

        if (recentAssistantReplies is { Count: > 0 })
        {
            var prev = string.Join(" | ", recentAssistantReplies.TakeLast(3).Select(r => $"\"{TruncateSnippet(r, 90)}\""));
            angleLine += " " + _prompts.Text("retry-tone", $"{lang} avoid", ("previous", prev));
        }

        return (styleIdx, angleLine + "\n");
    }

    private static (string Text, string Emotion) PickDistinctStyledTemplate(
        IReadOnlyList<(string Text, string Emotion)> templates,
        string snippet,
        IReadOnlyList<string>? recentAssistantReplies,
        int retryAttempt,
        int preferredStyleIdx = -1)
    {
        if (DictatedAnswer.Value != null && snippet.Length > 0)
        {
            // A dictated answer is never quoted back: only the templates that don't insert it.
            var plain = templates.Where(t => !t.Text.Contains(snippet, StringComparison.Ordinal)).ToList();
            if (plain.Count > 0) templates = plain;
        }
        if (templates.Count == 0) return (string.Empty, "skeptical");
        if (templates.Count == 1) return templates[0];

        var normalizedRecent = (recentAssistantReplies ?? Array.Empty<string>())
            .Select(NormalizeForRepeatCheck)
            .Where(s => s.Length > 0)
            .ToList();

        var fresh = new List<(string Text, string Emotion)>();
        foreach (var tpl in templates)
        {
            var tplSkeleton = NormalizeForRepeatCheck(tpl.Text.Replace(snippet, string.Empty, StringComparison.Ordinal));
            var alreadyUsed = normalizedRecent.Any(prev =>
                prev == tplSkeleton
                || (tplSkeleton.Length >= 18 && prev.Contains(tplSkeleton[..18], StringComparison.Ordinal)));
            if (!alreadyUsed)
            {
                fresh.Add(tpl);
            }
        }

        var pool = fresh.Count > 0 ? fresh : templates;
        if (preferredStyleIdx >= 0)
        {
            var preferredMatches = pool.Where(t => preferredStyleIdx switch
            {
                0 => t.Emotion is "thinking" or "sad",
                1 => t.Emotion is "smirk" or "laugh" or "wink",
                2 => t.Emotion is "skeptical" or "surprise",
                _ => t.Emotion is "anger"
            }).ToList();
            if (preferredMatches.Count > 0)
            {
                return preferredMatches[Random.Shared.Next(preferredMatches.Count)];
            }
        }
        if (retryAttempt >= 3)
        {
            var firmMatches = pool.Where(t => t.Emotion is "anger" or "skeptical").ToList();
            if (firmMatches.Count > 0)
            {
                return firmMatches[Random.Shared.Next(firmMatches.Count)];
            }
        }
        return pool[Random.Shared.Next(pool.Count)];
    }

    private static string NormalizeAvatarEmotion(string? rawEmotion, string fallback)
    {
        var clean = (rawEmotion ?? string.Empty).Trim().ToLowerInvariant();
        return clean switch
        {
            "smile" or "laugh" or "thinking" or "skeptical" or "surprise" or "anger" or "wink" or "smirk" or "sad" => clean,
            "angry" => "anger",
            "funny" or "joke" or "playful" => "smirk",
            "surprised" => "surprise",
            _ => fallback
        };
    }

    /// <summary>The avatar stays calm when the answer is junk: no smirk, laugh, skepticism or anger.</summary>
    private static string CalmEmotion(string? rawEmotion)
        => NormalizeAvatarEmotion(rawEmotion, "thinking") switch { "smile" => "smile", "sad" => "sad", _ => "thinking" };

    private static bool IsTooSimilarToRecentReply(string reply, IReadOnlyList<string>? recentAssistantReplies)
    {
        if (recentAssistantReplies is not { Count: > 0 }) return false;
        var normReply = NormalizeForRepeatCheck(reply);
        if (normReply.Length < 12) return false;

        foreach (var prev in recentAssistantReplies)
        {
            var normPrev = NormalizeForRepeatCheck(prev);
            if (normReply == normPrev) return true;
            var prefixLen = Math.Min(28, Math.Min(normReply.Length, normPrev.Length));
            if (prefixLen >= 18 && normReply[..prefixLen] == normPrev[..prefixLen])
            {
                return true;
            }
        }
        return false;
    }

    private static string NormalizeForRepeatCheck(string text)
    {
        if (string.IsNullOrWhiteSpace(text)) return string.Empty;
        var withoutQuotes = Regex.Replace(text, @"«[^»]*»|""[^""]*""", " ");
        return Regex.Replace(withoutQuotes.ToLowerInvariant(), @"\s+", " ").Trim();
    }

    private static string EnsureRetryPromptSuffix(string text, bool isUk)
    {
        var trimmed = (text ?? string.Empty).Trim();
        if (string.IsNullOrEmpty(trimmed))
        {
            return isUk
                ? "Спробуйте написати відповідь ще раз у полі нижче."
                : "Please try writing your answer again below.";
        }

        var low = trimmed.ToLowerInvariant();
        if (trimmed.EndsWith('?')
            || Regex.IsMatch(low, @"\b(розкажіть|поясніть|опишіть|напишіть|спробуйте|наведіть|назвіть|відповідайте)\b")
            || Regex.IsMatch(low, @"\b(explain|describe|tell me|walk me through|give me|write)\b")
            || low.Contains("ще раз") || low.Contains("знову") || low.Contains("повтори")
            || low.Contains("спробуй") || low.Contains("напиши") || low.Contains("відповідай")
            || low.Contains("чекаю") || low.Contains("по суті") || low.Contains("у полі нижче")
            || low.Contains("try again") || low.Contains("another shot") || low.Contains("another try")
            || low.Contains("write your answer") || low.Contains("write a proper") || low.Contains("box below"))
        {
            return trimmed;
        }

        return isUk
            ? $"{trimmed} Спробуйте написати відповідь ще раз."
            : $"{trimmed} Please try writing your answer again.";
    }

    private static string BuildPrecheckExplainComment(AnswerPrecheckKind kind, string userAnswer, bool isUk)
    {
        var snippet = TruncateSnippet(userAnswer, 48);
        var dictated = DictatedAnswer.Value != null;
        return kind switch
        {
            AnswerPrecheckKind.Gibberish when dictated => isUk
                ? "Тут набір звуків, а не відповідь, тому зараховувати нічого."
                : "That's a jumble of sounds, not an answer, so there's nothing to count.",
            AnswerPrecheckKind.CasualOrJunk when dictated => isUk
                ? "Ця відповідь не стосується питання, тому я її не зарахував."
                : "This answer isn't about the question, so I didn't count it.",
            AnswerPrecheckKind.Gibberish => isUk
                ? $"«{snippet}» — це набір символів, а не відповідь, тому зараховувати тут нічого."
                : $"\"{snippet}\" is random characters, not an answer, so there's nothing to count.",
            AnswerPrecheckKind.Refusal => isUk
                ? "Ви сказали, що не знаєте, тому балів за цю відповідь немає. Це нормально: краще чесно, ніж вигадувати."
                : "You said you don't know, so this answer gets no points. That's fine: honesty beats making things up.",
            AnswerPrecheckKind.CasualOrJunk => isUk
                ? $"«{snippet}» не стосується питання, тому я цю відповідь не зарахував."
                : $"\"{snippet}\" isn't about the question, so I didn't count it.",
            _ => isUk
                ? "Відповідь надто коротка, з неї не зрозуміло, що ви знаєте про тему."
                : "The answer is too short to tell what you know about the topic."
        };
    }

    private static string TruncateSnippet(string text, int maxLen)
    {
        var clean = Regex.Replace((text ?? string.Empty).Trim(), @"\s+", " ");
        return clean.Length <= maxLen ? clean : clean[..maxLen] + "...";
    }

    private static bool ContainsFalsePraise(string reply)
    {
        var low = reply.ToLowerInvariant();
        return low.Contains("правильну основу")
            || low.Contains("чудовий приклад")
            || low.Contains("гарна відповідь")
            || low.Contains("молодець")
            || low.Contains("добре відповів")
            || low.Contains("добре відповіли")
            || low.Contains("вірно вказав")
            || low.Contains("вірно вказали");
    }

    private static string TrimIncompleteTrailingSentence(string? text)
    {
        var clean = (text ?? string.Empty).Trim();
        if (string.IsNullOrEmpty(clean))
        {
            return string.Empty;
        }

        if (clean.EndsWith('.') || clean.EndsWith('!') || clean.EndsWith('?') || clean.EndsWith('»') || clean.EndsWith('"'))
        {
            return clean;
        }

        var lastPunct = clean.LastIndexOfAny(new[] { '.', '!', '?' });
        if (lastPunct >= 20)
        {
            return clean[..(lastPunct + 1)].Trim();
        }

        return clean;
    }

    private static List<QuestionScoreDto> ExtractTurnScoresFromTranscript(List<InterviewMessageDto> transcript, bool isUk)
    {
        var results = new List<QuestionScoreDto>();
        var usesKinds = InterviewHarness.UsesKinds(transcript);
        for (int i = 0; i < transcript.Count; i++)
        {
            if (transcript[i].Role != "user")
            {
                continue;
            }

            string? questionText = null;
            DateTime questionTime = transcript[i].Timestamp;
            if (usesKinds)
            {
                // Only answers to technical questions count; the introduction is not scored.
                var askedIdx = InterviewHarness.FindQuestionIndexBefore(transcript, i);
                if (askedIdx < 0 || transcript[askedIdx].Kind != InterviewHarness.Kinds.Question)
                {
                    continue;
                }
                questionText = transcript[askedIdx].Content.Trim();
                questionTime = transcript[askedIdx].Timestamp;
            }
            for (int qIdx = i - 1; questionText is null && qIdx >= 0; qIdx--)
            {
                if (transcript[qIdx].Role == "assistant" && (qIdx == 0 || transcript[qIdx - 1].Role != "user"))
                {
                    questionText = ExtractCleanQuestionText(transcript[qIdx].Content);
                    questionTime = transcript[qIdx].Timestamp;
                    break;
                }
            }
            if (questionText is null)
            {
                for (int qIdx = i - 1; qIdx >= 0; qIdx--)
                {
                    if (transcript[qIdx].Role == "assistant")
                    {
                        questionText = ExtractCleanQuestionText(transcript[qIdx].Content);
                        questionTime = transcript[qIdx].Timestamp;
                        break;
                    }
                }
            }

            var responseSeconds = Math.Max(0, (int)Math.Round((transcript[i].Timestamp - questionTime).TotalSeconds));
            var userAnswer = transcript[i].Content.Trim();

            for (int eIdx = i + 1; eIdx < transcript.Count && transcript[eIdx].Role == "assistant"; eIdx++)
            {
                var content = transcript[eIdx].Content;
                int score = -1;
                bool matchedTurn = false;

                if (transcript[eIdx].Criteria is { Count: > 0 } crit && crit.TryGetValue("total", out var critTotal))
                {
                    score = critTotal;
                    matchedTurn = true;
                }
                else
                {
                    var scoreMatch = Regex.Match(content, @"(?:Оцінка|Score)\s*:\s*(\d{1,3})\s*/\s*100", RegexOptions.IgnoreCase);
                    if (scoreMatch.Success && int.TryParse(scoreMatch.Groups[1].Value, out var parsedScore))
                    {
                        score = parsedScore;
                        matchedTurn = true;
                    }
                }

                if (matchedTurn)
                {
                    var reactionComment = Regex.Replace(content, @"^(?:Оцінка|Score)\s*:\s*\d{1,3}\s*/\s*100\s*", "", RegexOptions.IgnoreCase).Trim();
                    if (string.IsNullOrWhiteSpace(reactionComment))
                    {
                        for (int bIdx = eIdx + 1; bIdx < transcript.Count && transcript[bIdx].Role == "assistant"; bIdx++)
                        {
                            if (transcript[bIdx].Content.StartsWith("Розбір балу", StringComparison.Ordinal)
                                || transcript[bIdx].Content.StartsWith("Score breakdown", StringComparison.Ordinal))
                            {
                                var split = transcript[bIdx].Content.Split("\n\n", 2, StringSplitOptions.RemoveEmptyEntries);
                                reactionComment = split.Length > 1 ? split[1].Trim() : transcript[bIdx].Content;
                                break;
                            }
                        }
                    }

                    if (string.IsNullOrWhiteSpace(reactionComment))
                    {
                        reactionComment = isUk
                            ? "Оцінено інтерв'юером Владиславом."
                            : "Evaluated by Vladyslav.";
                    }

                    results.Add(new QuestionScoreDto(
                        Question: questionText ?? "Question",
                        Score: Math.Clamp(score, 0, 100),
                        Comment: reactionComment,
                        ResponseSeconds: responseSeconds,
                        UserAnswer: userAnswer,
                        Criteria: transcript[eIdx].Criteria
                    ));
                    break;
                }
            }
        }
        return results;
    }

    private static string ExtractCleanQuestionText(string assistantText)
    {
        var lines = assistantText.Split('\n', StringSplitOptions.RemoveEmptyEntries)
            .Select(l => l.Trim())
            .Where(l => !string.IsNullOrWhiteSpace(l))
            .ToList();

        if (lines.Count == 0)
        {
            return assistantText.Trim();
        }

        var last = lines.Last();
        var colonIdx = last.IndexOf("першого запитання:", StringComparison.OrdinalIgnoreCase);
        if (colonIdx >= 0)
        {
            var after = last[(colonIdx + "першого запитання:".Length)..].Trim();
            if (!string.IsNullOrWhiteSpace(after))
            {
                return after;
            }
        }
        return last;
    }

    private async Task<string> SynthesizeReportSummaryWithAiAsync(
        Interview interview,
        List<QuestionScoreDto> scores,
        int avgScore,
        int avgResponseSec,
        string timingAnalysis,
        bool isUk,
        CancellationToken cancellationToken)
    {
        var sb = new System.Text.StringBuilder();
        for (int i = 0; i < scores.Count; i++)
        {
            var q = scores[i];
            sb.AppendLine($"{i + 1}) \"{TruncateSnippet(q.Question, 90)}\" -> \"{TruncateSnippet(q.UserAnswer, 80)}\" | {q.Score}/100 | {FormatSeconds(q.ResponseSeconds, isUk)}");
        }

        var lang = Lang(isUk);
        var systemPrompt = _prompts.Text("report-summary", $"{lang} system") + "\n" + _prompts.Text("report-summary", $"{lang} rules");
        if (interview.AdaptiveMode == true)
        {
            systemPrompt += _userProfile?.BuildInterviewBackgroundPrompt(isUk) ?? string.Empty;
        }

        var userPrompt = _prompts.Text("report-summary", $"{lang} user",
            ("direction", InterviewHarness.DirectionName(interview.Direction, isUk)), ("level", interview.Level),
            ("avg_score", avgScore), ("avg_seconds", FormatSeconds(avgResponseSec, isUk)), ("pacing", timingAnalysis), ("turns", sb));

        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 220, temperature: 0.3, maxSentences: 4, field: "summary");

        if (!string.IsNullOrWhiteSpace(reply)
            && !reply.StartsWith("Напрямок:", StringComparison.OrdinalIgnoreCase)
            && !reply.StartsWith("Track:", StringComparison.OrdinalIgnoreCase)
            && !(avgScore < 20 && ContainsFalsePraise(reply)))
        {
            return reply;
        }

        if (isUk)
        {
            return avgScore switch
            {
                >= 80 => $"Сильна співбесіда у {InterviewHarness.DirectionName(interview.Direction, true, inside: true)} ({interview.Level}) — середній бал {avgScore}/100 при середньому темпі {FormatSeconds(avgResponseSec, true)} на запитання. Ви впевнено володієте ключовою теорією та аргументацією.",
                >= 50 => $"Непоганий базовий результат ({avgScore}/100 за {scores.Count} запитань, середній час {FormatSeconds(avgResponseSec, true)}). Є розуміння основ, але частину важливих деталей варто доопрацювати.",
                >= 20 => $"Результат нижче очікуваного у {InterviewHarness.DirectionName(interview.Direction, true, inside: true)} ({interview.Level}) — {avgScore}/100 (середній час {FormatSeconds(avgResponseSec, true)}). Потрібно системно повторити прогалини за наведеними темами нижче.",
                _ => $"Ця сесія показала критичну прогалину в підготовці ({avgScore}/100 за {scores.Count} запитань, середній час {FormatSeconds(avgResponseSec, true)}) — більшість відповідей не містили технічної суті. Рекомендую почати з базових тем у списку нижче."
            };
        }

        return $"Completed {scores.Count} questions in {InterviewHarness.DirectionName(interview.Direction, false)} ({interview.Level}) with an average score of {avgScore}/100 and {FormatSeconds(avgResponseSec, false)} average response time.";
    }

    /// <summary>
    /// The parts of a stored report that follow from its scores (strengths, gaps, pace), built again by today's rules:
    /// an older report cut the questions with «...» and called 68/100 a strong answer.
    /// </summary>
    public static InterviewFeedbackDto RefreshFacts(InterviewFeedbackDto feedback, bool isUk)
    {
        // The demo feedback is not built from scored answers.
        if (feedback.QuestionScores is not { Count: > 0 } scores || scores.All(q => string.IsNullOrEmpty(q.UserAnswer)))
        {
            return feedback;
        }
        var (strengths, weaknesses) = BuildFactualStrengthsAndWeaknesses(scores, feedback.Score, isUk);
        return feedback with
        {
            Strengths = strengths,
            Weaknesses = weaknesses,
            TimingAnalysis = BuildTimingAnalysis(scores, feedback.AverageResponseSeconds, isUk)
        };
    }

    private static string BuildTimingAnalysis(List<QuestionScoreDto> scores, int avgSec, bool isUk)
    {
        if (scores.Count == 0)
        {
            return isUk ? "Дані про час відсутні." : "No timing data available.";
        }

        var fastest = scores.MinBy(q => q.ResponseSeconds)!;
        var slowest = scores.MaxBy(q => q.ResponseSeconds)!;
        // One answer has no range.
        var range = scores.Count == 1 ? string.Empty : isUk
            ? $" (від {FormatSeconds(fastest.ResponseSeconds, true)} до {FormatSeconds(slowest.ResponseSeconds, true)})"
            : $" (range {FormatSeconds(fastest.ResponseSeconds, false)}–{FormatSeconds(slowest.ResponseSeconds, false)})";
        var rushedPoorCount = scores.Count(q => q.ResponseSeconds <= 5 && q.Score <= 15);
        var thoughtfulGoodCount = scores.Count(q => q.ResponseSeconds >= 10 && q.Score >= 65);

        if (isUk)
        {
            var parts = new List<string>
            {
                $"Середній час на відповідь — {FormatSeconds(avgSec, true)}{range}."
            };

            if (rushedPoorCount > 0)
            {
                parts.Add(rushedPoorCount == scores.Count
                    ? "Усі відповіді надіслано за лічені секунди без технічного розбору."
                    : $"Зафіксовано {rushedPoorCount} миттєвих відповідей (≤5 с) із низьким або нульовим результатом — варто не поспішати й формулювати думку повніше.");
            }
            else if (thoughtfulGoodCount == scores.Count)
            {
                parts.Add("Рівний, вдумливий темп — достатньо часу на обдумування без втрати якості.");
            }
            else if (slowest.ResponseSeconds >= 45 && slowest.Score < 50)
            {
                parts.Add($"Найдовші роздуми ({FormatSeconds(slowest.ResponseSeconds, true)}) на складному питанні не дали точного результату — цю тему варто закріпити.");
            }
            else
            {
                parts.Add(avgSec <= 12
                    ? "Темп швидкий; на розгорнутих питаннях корисно додавати більше прикладів."
                    : "Спокійний і послідовний темп відповідей упродовж сесії.");
            }

            return string.Join(" ", parts);
        }

        return $"Average response time is {FormatSeconds(avgSec, false)}{range}" +
               (rushedPoorCount > 0
                   ? $", with {rushedPoorCount} rushed (≤5s) low-score replies."
                   : ".");
    }

    // A strong answer is 75 or more, a gap is below 70; what lies between goes to neither list.
    private const int StrongFrom = 75;
    private const int GapBelow = 70;

    private static (List<string> Strengths, List<string> Weaknesses) BuildFactualStrengthsAndWeaknesses(
        List<QuestionScoreDto> scores,
        int avgScore,
        bool isUk)
    {
        var strengths = new List<string>();
        var weaknesses = new List<string>();

        foreach (var q in scores.Where(s => s.Score >= StrongFrom).OrderByDescending(s => s.Score).Take(3))
        {
            strengths.Add(isUk
                ? $"Впевнена відповідь ({q.Score}/100 за {FormatSeconds(q.ResponseSeconds, true)}): «{q.Question}»"
                : $"Strong answer ({q.Score}/100 in {FormatSeconds(q.ResponseSeconds, false)}): \"{q.Question}\"");
        }

        var withCriteria = scores.Where(s => s.Criteria is { Count: > 0 }).ToList();
        if (withCriteria.Count > 0)
        {
            var avgAcc = (int)Math.Round(withCriteria.Average(s => s.Criteria!.GetValueOrDefault("accuracy")));
            var avgComp = (int)Math.Round(withCriteria.Average(s => s.Criteria!.GetValueOrDefault("completeness")));
            var avgTerm = (int)Math.Round(withCriteria.Average(s => s.Criteria!.GetValueOrDefault("terminology")));
            var avgClar = (int)Math.Round(withCriteria.Average(s => s.Criteria!.GetValueOrDefault("clarity")));

            var metrics = new (string LabelUk, string LabelEn, int Val)[]
            {
                ("Точність", "Accuracy", avgAcc),
                ("Повнота", "Completeness", avgComp),
                ("Термінологія", "Terminology", avgTerm),
                ("Ясність", "Clarity", avgClar)
            };

            var best = metrics.MaxBy(m => m.Val);
            var worst = metrics.MinBy(m => m.Val);

            if (best.Val >= StrongFrom && strengths.Count < 3)
            {
                strengths.Add(isUk
                    ? $"Найсильніший критерій сесії — {best.LabelUk} ({best.Val}/100)"
                    : $"Strongest criterion across session: {best.LabelEn} ({best.Val}/100)");
            }
            if (worst.Val < GapBelow)
            {
                weaknesses.Add(isUk
                    ? $"Найслабший критерій — {worst.LabelUk} ({worst.Val}/100)"
                    : $"Weakest criterion across session: {worst.LabelEn} ({worst.Val}/100)");
            }
        }

        foreach (var q in scores.Where(s => s.Score < GapBelow).OrderBy(s => s.Score).Take(3))
        {
            weaknesses.Add(isUk
                ? $"Прогалина ({q.Score}/100 за {FormatSeconds(q.ResponseSeconds, true)}): «{q.Question}»"
                : $"Gap ({q.Score}/100 in {FormatSeconds(q.ResponseSeconds, false)}): \"{q.Question}\"");
        }

        if (strengths.Count == 0 && avgScore >= 40)
        {
            strengths.Add(isUk
                ? "Є базове уявлення про частину тем, але відповідям бракує глибини та чітких прикладів."
                : "Shows partial familiarity with topics, though answers need deeper technical detail.");
        }

        if (weaknesses.Count == 0 && avgScore >= 85)
        {
            weaknesses.Add(isUk
                ? "Критичних прогалин не виявлено — для росту до Senior варто глибше розібрати граничні випадки та архітектурні компроміси."
                : "No critical gaps found; focus on production edge cases and architectural trade-offs.");
        }

        return (strengths, weaknesses);
    }

    private static List<RecommendationDto> BuildTargetedRecommendations(
        string direction,
        List<QuestionScoreDto> scores,
        bool isUk)
    {
        var recs = new List<RecommendationDto>();
        var weakText = string.Join(" ", scores.Where(s => s.Score < 75).Select(s => s.Question)).ToLowerInvariant();

        void TryAdd(string keyword, string topicUk, string topicEn, string url)
        {
            if (recs.Count >= 4 || recs.Any(r => r.Resource == url))
            {
                return;
            }
            if (weakText.Contains(keyword, StringComparison.Ordinal))
            {
                recs.Add(new RecommendationDto(isUk ? topicUk : topicEn, url));
            }
        }

        TryAdd("react", "React — офіційна документація (хуки та рендеринг)", "React Docs — Hooks & Rendering", "https://react.dev/reference/react");
        TryAdd("virtual dom", "React — узгодження та рендеринг", "React Reconciliation & Rendering", "https://react.dev/learn/preserving-and-resetting-state");
        TryAdd("css", "MDN — розкладка в CSS (Flexbox і Grid)", "MDN CSS Layout (Flexbox & Grid)", "https://developer.mozilla.org/en-US/docs/Learn/CSS/CSS_layout");
        TryAdd("tcp", "Cloudflare — TCP, UDP і основи мереж", "TCP vs UDP & Networking Basics", "https://www.cloudflare.com/learning/ddos/glossary/tcp-ip/");
        TryAdd("b-tree", "Use The Index, Luke — B-Tree та SQL індекси", "Use The Index, Luke — SQL Indexing", "https://use-the-index-luke.com");
        TryAdd("dependency injection", "ASP.NET Core — впровадження залежностей", "ASP.NET Core Dependency Injection", "https://learn.microsoft.com/en-us/aspnet/core/fundamentals/dependency-injection");
        TryAdd("rest", "Як проєктувати REST API", "RESTful API Design Best Practices", "https://learn.microsoft.com/en-us/azure/architecture/best-practices/api-design");
        TryAdd("docker", "Docker Docs — Контейнери та образи", "Docker Docs — Containers & Images", "https://docs.docker.com/get-started/");
        TryAdd("kubernetes", "Kubernetes — Pods, Services та Ingress", "Kubernetes — Pods, Services & Ingress", "https://kubernetes.io/docs/concepts/");
        TryAdd("верифікац", "Піраміда тестування та QA-стратегія (Martin Fowler)", "Practical Test Pyramid (Martin Fowler)", "https://martinfowler.com/articles/practical-test-pyramid.html");
        TryAdd("тест-дизайн", "ISTQB — Техніки тест-дизайну", "ISTQB — Test Design Techniques", "https://www.istqb.org/certifications/certified-tester-foundation-level");
        TryAdd("scrum", "Офіційний Scrum Guide", "The Official Scrum Guide", "https://scrumguides.org/scrum-guide.html");

        if (recs.Count == 0)
        {
            var dir = direction.ToLowerInvariant();
            if (dir == "frontend") recs.Add(new(isUk ? "React і сучасний фронтенд (react.dev)" : "React Docs", "https://react.dev/learn"));
            else if (dir == "backend") recs.Add(new(isUk ? "Архітектура та БД (System Design Primer)" : "System Design Primer", "https://github.com/donnemartin/system-design-primer"));
            else if (dir == "devops") recs.Add(new(isUk ? "Основи Docker і Kubernetes" : "Kubernetes Concepts", "https://kubernetes.io/docs/concepts/"));
            else if (dir == "qa") recs.Add(new(isUk ? "Практична піраміда тестування" : "Practical Test Pyramid", "https://martinfowler.com/articles/practical-test-pyramid.html"));
            else recs.Add(new(isUk ? "Agile, Scrum та управління ризиками" : "The Official Scrum Guide", "https://scrumguides.org/scrum-guide.html"));
        }

        return recs;
    }

    private static string FormatSeconds(int seconds, bool isUk)
    {
        var (min, sec) = isUk ? (" хв", " с") : ("m", "s");
        var (mins, rem) = (seconds / 60, seconds % 60);
        return mins == 0 ? $"{rem}{sec}" : rem == 0 ? $"{mins}{min}" : $"{mins}{min} {rem}{sec}";
    }

    private enum AnswerPrecheckKind
    {
        None,
        EmptyOrTooShort,
        Gibberish,
        Refusal,
        CasualOrJunk
    }

    private static string ToClipName(string emotion) => emotion.ToLowerInvariant() switch
    {
        "laugh" => "Laugh",
        "smile" => "Smile",
        "sad" => "Sad",
        "surprise" => "Surprise",
        "thinking" => "Thinking",
        "anger" => "Anger",
        "skeptical" => "Skeptical",
        "wink" => "Wink",
        "fear" => "Fear",
        "shy" => "Shy",
        "disgust" => "Disgust",
        "smirk" => "Smirk",
        _ => "Smile"
    };

    private static (List<string> Actions, List<AvatarUiCommandDto> UiCommands) ExtractExplicitAvatarCommands(string text)
    {
        var actions = new List<string>();
        var uiCommands = new List<AvatarUiCommandDto>();
        if (string.IsNullOrWhiteSpace(text)) return (actions, uiCommands);

        var low = text.ToLowerInvariant();
        var emotionPatterns = new (string Clip, string Pattern)[]
        {
            ("Smile", @"(?<![\w\u0400-\u04FF])(?:посміхн\w*|усміхн\w*|усміш\w*|посміш\w*|улиб\w*|smile\w*)"),
            ("Laugh", @"(?<![\w\u0400-\u04FF])(?:посмій\w*|засмій\w*|смійс\w*|сміх\w*|регот\w*|ха-?ха\w*|laugh\w*)"),
            ("Anger", @"(?<![\w\u0400-\u04FF])(?:назмур\w*|нахмур\w*|хмур\w*|насуп\w*|розізл\w*|злис\w*|сердит\w*|гнів\w*|anger|angry|frown\w*)"),
            ("Sad", @"(?<![\w\u0400-\u04FF])(?:засуму\w*|посуму\w*|сумуй\w*|поплач\w*|плач\w*|sad\w*)"),
            ("Surprise", @"(?<![\w\u0400-\u04FF])(?:здиву\w*|подиву\w*|зроби подив|surprise\w*)"),
            ("Thinking", @"(?<![\w\u0400-\u04FF])(?:подума\w*|задума\w*|помірку\w*|thinking|think\w*)"),
            ("Skeptical", @"(?<![\w\u0400-\u04FF])(?:скептич\w*|прищур\w*|недовір\w*|skeptical)"),
            ("Wink", @"(?<![\w\u0400-\u04FF])(?:підморг\w*|моргн\w*|wink\w*)"),
            ("Fear", @"(?<![\w\u0400-\u04FF])(?:зляка\w*|наляка\w*|зроби страх|fear\w*)"),
            ("Shy", @"(?<![\w\u0400-\u04FF])(?:засором\w*|зніяков\w*|почервон\w*|shy)"),
            ("Disgust", @"(?<![\w\u0400-\u04FF])(?:скриви\w*|відраз\w*|гид\w*|disgust\w*)"),
            ("Smirk", @"(?<![\w\u0400-\u04FF])(?:ухмил\w*|хмил\w*|лукав\w*|smirk\w*)"),
        };

        var hits = new List<(int Index, string Clip)>();
        foreach (var (clip, pattern) in emotionPatterns)
        {
            foreach (Match m in Regex.Matches(low, pattern))
            {
                hits.Add((m.Index, clip));
            }
        }
        hits.Sort((a, b) => a.Index.CompareTo(b.Index));
        foreach (var (_, clip) in hits)
        {
            if (actions.Count == 0 || actions[^1] != clip)
                actions.Add(clip);
        }

        var accessoryPatterns = new (string Name, string Pattern)[]
        {
            ("Hat", @"(?:капелюх\w*|шляп\w*|\bhat\b)"),
            ("Horns", @"(?:рог\w*|ріжк\w*|\bhorns?\b)"),
            ("Halo", @"(?:німб\w*|\bhalo\b)"),
            ("Glasses", @"(?:окуляр\w*|\bglasses\b)"),
            ("Tie", @"(?:краватк\w*|галстук\w*|\btie\b)"),
        };

        var clauses = Regex.Split(low, @"[,;.!]|\s+(?:і|та|й|або|потім|далі|після чого)\s+");
        foreach (var rawClause in clauses)
        {
            var c = rawClause.Trim();
            if (string.IsNullOrEmpty(c)) continue;

            var isOff = Regex.IsMatch(c, @"(?:зніми|знять|прибер|вимкн|виключ|видал|схова|без\s+|off|remove|hide)");
            var isOn = Regex.IsMatch(c, @"(?:одягн|надін|вдягн|дода|увімкн|включ|покаж|постав|надяг|wear|put|enable|\bon\b)");

            if (Regex.IsMatch(c, @"(?:зніми|прибер|вимкн|без).*(?:все|усе|аксесуар|одяг)"))
            {
                foreach (var (name, _) in accessoryPatterns)
                    uiCommands.Add(new("accessory_off", name));
                continue;
            }

            foreach (var (accName, accPat) in accessoryPatterns)
            {
                if (Regex.IsMatch(c, accPat))
                {
                    var act = isOff ? "accessory_off" : (isOn ? "accessory_on" : "accessory_toggle");
                    uiCommands.Add(new(act, accName));
                }
            }

            if (Regex.IsMatch(c, @"(?:жіноч\w*|жінк\w*|дівчин\w*|\bfemale\b)") &&
                Regex.IsMatch(c, @"(?:модел|аватар|персонаж|перемкн|зміни|стань|будь|переключ|switch|model|avatar)"))
            {
                uiCommands.Add(new("set_gender", "Female"));
            }
            else if (Regex.IsMatch(c, @"(?:чоловіч\w*|чоловік\w*|хлопц\w*|\bmale\b)") &&
                     Regex.IsMatch(c, @"(?:модел|аватар|персонаж|перемкн|зміни|стань|будь|переключ|switch|model|avatar)"))
            {
                uiCommands.Add(new("set_gender", "Male"));
            }
        }

        return (actions, uiCommands);
    }

    private sealed record CriteriaEvaluationResult(
        int TotalScore,
        List<CriterionScoreDto> Breakdown,
        Dictionary<string, int> CriteriaMap,
        string Verdict = "evaluated");
}
