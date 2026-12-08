using System.Net.Http.Json;
using System.Text.Json;
using System.Text.RegularExpressions;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;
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

    private readonly HttpClient _httpClient;
    private readonly IConfiguration _config;
    private readonly IServiceScopeFactory _scopeFactory;
    private readonly ILogger<OllamaAiService> _logger;
    private readonly MockAiService _fallback;
    private readonly AiRuntimeModeState? _aiMode;
    private readonly UserProfileService? _userProfile;

    public OllamaAiService(
        HttpClient httpClient,
        IConfiguration config,
        IServiceScopeFactory scopeFactory,
        ILogger<OllamaAiService> logger,
        AiRuntimeModeState? aiMode = null,
        UserProfileService? userProfile = null)
    {
        _httpClient = httpClient;
        _config = config;
        _scopeFactory = scopeFactory;
        _logger = logger;
        _aiMode = aiMode;
        _userProfile = userProfile;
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

        var systemPrompt = isUk
            ? "Ти — Владислав, інтерв'ювер на технічній співбесіді. Це початок розмови.\n" +
              "Привітайся одним коротким реченням, назви себе і попроси кандидата коротко розповісти про себе: досвід, на яку посаду йде і з якими технологіями працює за цим напрямком. Одне питання, 2-3 речення разом.\n" +
              "Звертайся до кандидата на «ви», вітайся «Добрий день» або «Вітаю», без «Привіт». Говори як людина вголос. Без емодзі, списків, markdown і шаблонних фраз на кшталт «Чудово, що ви тут!». Поверни ТІЛЬКИ JSON: {\"reply\":\"...\"}."
            : "You are Vladyslav, an interviewer in a technical interview. This is the start of the conversation.\n" +
              "Greet in one short sentence, say your name and ask the candidate to briefly tell about themselves: experience, the role they're aiming for and the tech they use in this track. One question, 2-3 sentences in total.\n" +
              "Talk like a person speaking out loud. No emojis, lists, markdown or stock phrases like \"Great to have you here!\". Return ONLY JSON: {\"reply\":\"...\"}.";

        var userPrompt = isUk
            ? $"Напрямок: {dir.ToUpperInvariant()}, рівень: {level}. Уточни про {domainExamplesUk}."
            : $"Track: {dir.ToUpperInvariant()}, level: {level}. Ask about their experience, role, and stack.";

        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 180, temperature: 0.35);

        if (!string.IsNullOrWhiteSpace(reply) &&
            reply.Contains('?') &&
            !reply.StartsWith("текст привітання", StringComparison.OrdinalIgnoreCase))
        {
            return reply;
        }

        return isUk
            ? $"Добрий день, я Владислав. Розкажіть коротко про себе: який у вас досвід, на яку посаду в {dir.ToUpperInvariant()} ви йдете і з якими технологіями працюєте?"
            : $"Hi, I'm Vladyslav. Tell me briefly about yourself: your experience, the {dir.ToUpperInvariant()} role you're aiming for and the tech you work with?";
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
        CancellationToken cancellationToken = default,
        VisualContextDto? visualContext = null)
    {
        var normalizedAction = string.IsNullOrWhiteSpace(action) ? "answer" : action.Trim().ToLowerInvariant();
        var isUk = interview.Language.Equals("uk", StringComparison.OrdinalIgnoreCase);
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
                => await HandleEvaluateAnswerAsync(interview, transcript, isUk, progress, totalQuestions, visualContext, cancellationToken),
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
        VisualContextDto? visualContext,
        CancellationToken cancellationToken)
    {
        var lastUserAnswer = transcript.LastOrDefault(m => m.Role == "user")?.Content ?? string.Empty;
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

        var precheck = AssessCandidateAnswerQuality(lastUserAnswer, expectedAnswer);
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
            if (visualContext is { CameraActive: true, IncludeInScore: true } && !visualContext.PersonPresent)
            {
                reaction += isUk
                    ? " І ще: камера увімкнена, але вас зараз не видно в кадрі."
                    : " Also, your camera is on, but you are not visible in the frame.";
            }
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
                visualContext,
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
            evaluation = BuildCriteriaResult(0, 0, 0, 0, isUk, precheck.ToString().ToLowerInvariant(), visualContext);
            reaction = isSpamOrGibberish
                ? InterviewHarness.NotCountedReply(isUk)
                : await GeneratePrecheckReactionAsync(precheck, questionText, lastUserAnswer, isUk, cancellationToken, scored: true);
            if (visualContext is { CameraActive: true, IncludeInScore: true } && !visualContext.PersonPresent)
            {
                reaction += isUk
                    ? " І ще: камера увімкнена, але вас зараз не видно в кадрі."
                    : " Also, your camera is on, but you are not visible in the frame.";
            }
            emotion = precheck switch
            {
                AnswerPrecheckKind.Refusal => "sad",
                AnswerPrecheckKind.Gibberish => "anger",
                AnswerPrecheckKind.CasualOrJunk => "smirk",
                _ => "skeptical"
            };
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
                visualContext,
                cancellationToken);

            var (evalReaction, evalSuggestedEmotion) = await GenerateEvaluationReactionStyledAsync(
                questionText,
                expectedAnswer,
                lastUserAnswer,
                evaluation,
                visualContext,
                isUk,
                adaptive,
                cancellationToken,
                retryAttempt,
                recentRetryReplies);
            reaction = evalReaction;

            emotion = evaluation.Verdict == "nonsense"
                ? (evalSuggestedEmotion ?? "skeptical")
                : evaluation.TotalScore >= 75 ? "smile"
                : evaluation.TotalScore >= 40 ? "thinking"
                : evaluation.TotalScore <= 15 ? "anger"
                : "skeptical";

            sequence = evaluation.TotalScore >= 92
                ? ["Smile", "Laugh"]
                : [ToClipName(emotion)];

            if (evaluation.Verdict == "nonsense" && !canAskToRetry)
            {
                // Already asked once: score it (calibrated to 0) and move on.
                reaction = InterviewHarness.NotCountedReply(isUk);
                emotion = "skeptical";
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

        var systemPrompt = (isUk
            ? "Ти — Владислав, інтерв'ювер на технічній співбесіді. Кандидат попросив пояснити, яку відповідь ти чекав. " +
              "Поясни тему своїми словами, як колега вголос, спираючись на Еталон. " +
              "Розкажи по черзі: що це таке, як воно працює, у яких ситуаціях його застосовують (назви хоча б одну конкретну) і яку помилку тут часто роблять. " +
              "2-3 короткі абзаци, разом 5-10 речень. Якщо тема технічна, додай короткий приклад коду на кілька рядків. " +
              "Не починай з «Еталонна відповідь» і не оцінюй кандидата.\n" +
              "Поверни ТІЛЬКИ JSON: {\"reply\":\"...\"}."
            : "You are Vladyslav, the interviewer. The candidate asked what answer you were expecting. " +
              "Explain the topic in your own words, the way a colleague explains out loud, based on the Reference. " +
              "Cover in turn: what it is, how it works, in which situations it is used (name at least one concrete case) and a common mistake people make with it. " +
              "2-3 short paragraphs, 5-10 sentences in total. If the topic is technical, add a short code example of a few lines. " +
              "Don't start with \"Reference answer\" and don't grade the candidate.\n" +
              "Return ONLY JSON: {\"reply\":\"...\"}.") + InterviewHarness.StyleRules(isUk, longForm: true);

        var userPrompt = isUk
            ? $"Питання: {questionText}\nЕталон: {expected}"
            : $"Question: {questionText}\nReference: {expected}";

        var (explanation, timedOut) = await GenerateLongReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken,
            numPredict: 900, temperature: 0.3, maxSentences: 10);
        if (timedOut)
        {
            return SlowModelOutcome(progress, totalQuestions, isUk);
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
        for (int i = transcript.Count - 1; i > lastUserIdx; i--)
        {
            if (transcript[i].Kind == InterviewHarness.Kinds.Evaluation && transcript[i].Criteria is { Count: > 0 })
            {
                criteria = transcript[i].Criteria;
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
            var systemPrompt = (isUk
                ? "Ти — Владислав, інтерв'ювер на технічній співбесіді. Кандидат питає, чому ти поставив саме такий бал. " +
                  "Поясни цей бал, а не тему загалом. Бал і оцінки за критеріями дано нижче; самі числа не називай. " +
                  ExplainScoreTask(total, true) + " " +
                  "Перш ніж сказати, що чогось бракує, перевір текст відповіді: якщо кандидат це вже сказав, це не прогалина. " +
                  "Не давай загальних порад, яких ця відповідь не стосується. 3-6 речень.\n" +
                  "Поверни ТІЛЬКИ JSON: {\"reply\":\"...\"}."
                : "You are Vladyslav, the interviewer. The candidate asks why you gave this exact score. " +
                  "Explain this score, not the topic in general. The score and the criteria marks are below; don't say the numbers. " +
                  ExplainScoreTask(total, false) + " " +
                  "Before you say something is missing, check the answer: if the candidate already said it, it is not a gap. " +
                  "No general advice the answer has nothing to do with. 3-6 sentences.\n" +
                  "Return ONLY JSON: {\"reply\":\"...\"}.")
                + InterviewHarness.StyleRules(isUk, longForm: true);

            var userPrompt = isUk
                ? $"Питання: {questionText}\nЕталон: {expected}\nВідповідь кандидата: {userAnswer}\n" +
                  $"Бал: {total} зі 100. {DescribeCriteria(criteria, true)}"
                : $"Question: {questionText}\nReference: {expected}\nCandidate answer: {userAnswer}\n" +
                  $"Score: {total} out of 100. {DescribeCriteria(criteria, false)}";

            bool timedOut;
            (comment, timedOut) = await GenerateLongReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken,
                numPredict: 450, temperature: 0.3, maxSentences: 6);
            if (timedOut)
            {
                return SlowModelOutcome(progress, totalQuestions, isUk);
            }

            if (string.IsNullOrWhiteSpace(comment))
            {
                comment = total >= 80
                    ? (isUk
                        ? "Відповідь сильна: головне ви пояснили правильно. До повного балу бракувало хіба що дрібних деталей чи прикладу."
                        : "A strong answer: you got the main point right. Only small details or an example were missing for a full score.")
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

    /// <summary>What an explanation of the score has to say, by the score itself.</summary>
    private static string ExplainScoreTask(int total, bool isUk) => total switch
    {
        >= 80 => isUk
            ? "Бал високий: скажи, що саме у відповіді було добре, і назви одну-дві дрібниці, яких бракувало до повного балу. Якщо відповідь майже повна, так і скажи."
            : "The score is high: say what exactly was good in the answer and name one or two small things it lacked for a full score. If the answer is nearly complete, say so.",
        >= 50 => isUk
            ? "Бал середній: скажи, що було правильно, і чого саме не вистачило до сильної відповіді."
            : "The score is middling: say what was right and what exactly was missing for a strong answer.",
        _ => isUk
            ? "Бал низький: скажи, чого не вистачило або що було неправильно. Якщо щось було сказано правильно, згадай це коротко, без похвали."
            : "The score is low: say what was missing or wrong. If something was right, mention it briefly, without praise."
    };

    /// <summary>The criteria marks for the explanation prompt; the weakest one is named so the model knows where the score went.</summary>
    private static string DescribeCriteria(Dictionary<string, int>? criteria, bool isUk)
    {
        if (criteria is not { Count: > 0 })
        {
            return string.Empty;
        }

        var names = isUk
            ? new[] { ("accuracy", "точність"), ("completeness", "повнота"), ("terminology", "термінологія"), ("clarity", "структура") }
            : new[] { ("accuracy", "accuracy"), ("completeness", "completeness"), ("terminology", "terminology"), ("clarity", "clarity") };
        var marks = names.Select(n => (Name: n.Item2, Mark: criteria.GetValueOrDefault(n.Item1))).ToList();
        var weakest = marks.MinBy(m => m.Mark);
        var list = string.Join(", ", marks.Select(m => $"{m.Name} {m.Mark}"));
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

        var withCamera = criteria.ContainsKey("visual");
        var list = new List<CriterionScoreDto>
        {
            new(isUk ? "Точність" : "Accuracy", criteria.GetValueOrDefault("accuracy"), withCamera ? 0.38 : WeightAccuracy),
            new(isUk ? "Повнота" : "Completeness", criteria.GetValueOrDefault("completeness"), withCamera ? 0.22 : WeightCompleteness),
            new(isUk ? "Термінологія" : "Terminology", criteria.GetValueOrDefault("terminology"), withCamera ? 0.13 : WeightTerminology),
            new(isUk ? "Структура" : "Clarity", criteria.GetValueOrDefault("clarity"), withCamera ? 0.12 : WeightClarity)
        };
        if (withCamera)
        {
            list.Add(new(isUk ? "Камера та невербаліка" : "Camera & Demeanor", criteria.GetValueOrDefault("visual"), 0.15));
        }
        return list;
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
            avoidedSkills);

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
        VisualContextDto? visualContext,
        CancellationToken cancellationToken)
    {
        var heuristic = ComputeKeywordFallbackCriteria(expectedAnswer, userAnswer);
        var levelNorm = (level ?? "junior").Trim().ToLowerInvariant();

        var systemPrompt = isUk
            ? "Ти — Владислав, вимогливий і справедливий український технічний інтерв'ювер.\n" +
              $"Рівень кандидата: {levelNorm.ToUpperInvariant()}. {InterviewHarness.LevelRubric(levelNorm, true)}\n" +
              "Оціни відповідь за змістом (verdict) та 4 технічними критеріями від 0 до 100:\n" +
              "- accuracy: технічна правильність суті та відсутність фактичних помилок.\n" +
              "- completeness: наскільки повно розкрито ключові механізми, сценарії та компроміси з Еталону.\n" +
              "- terminology: точне й доречне використання професійних термінів.\n" +
              "- clarity: логічна структура, причинно-наслідкові зв'язки та чіткість пояснення.\n" +
              "Класифікація verdict:\n" +
              "- \"nonsense\": спам, оффтоп або абсурд -> ВСІ 4 критерії став 0!\n" +
              "- \"refusal\": відмова відповідати -> ВСІ 4 критерії став 0!\n" +
              "- \"wrong\": спроба по темі, але суть невірна -> accuracy 5-25.\n" +
              "- \"vague\": по темі, але лише загальні слова, здогадки чи «ну, якось так» без механізму і конкретики -> accuracy 25-45.\n" +
              "- \"partial\": базова ідея вірна і пояснена своїми словами, але бракує важливих деталей з Еталону -> accuracy 45-70.\n" +
              "- \"solid\": точна відповідь, що відповідає вимогам рівня -> accuracy 75-95.\n" +
              "Не завищуй: загальні слова без механізму — це vague, а не partial чи solid. Невпевнені слова («напевно», «типу», «якось») без пояснення знижують оцінку.\n" +
              "Обов'язково заповни ВСІ 4 числові поля (не залишай нулями, якщо відповідь змістовна). Поверни ТІЛЬКИ JSON: {\"verdict\":\"solid\",\"accuracy\":86,\"completeness\":82,\"terminology\":88,\"clarity\":84}"
            : "You are Vladyslav, a demanding but fair technical interviewer.\n" +
              $"Candidate level: {levelNorm.ToUpperInvariant()}. {InterviewHarness.LevelRubric(levelNorm, false)}\n" +
              "Classify verdict ('nonsense'|'refusal'|'wrong'|'vague'|'partial'|'solid') and score accuracy (technical correctness), completeness (key points of the Reference), terminology, clarity (0..100).\n" +
              "'wrong' -> accuracy 5-25; 'vague' (on topic, but only general words, guesses or hedging, no mechanism) -> accuracy 25-45; 'partial' (core idea right in their own words, details missing) -> accuracy 45-70; 'solid' -> accuracy 75-95.\n" +
              "Don't inflate: general words without the mechanism are 'vague', not 'partial' or 'solid'. Hedging ('I guess', 'kind of', 'basically') without an explanation lowers the score.\n" +
              "If verdict is 'nonsense' or 'refusal', all 4 scores MUST be 0. Return ONLY JSON: {\"verdict\":\"solid\",\"accuracy\":86,\"completeness\":82,\"terminology\":88,\"clarity\":84}.";

        if (adaptive)
        {
            systemPrompt += _userProfile?.BuildInterviewBackgroundPrompt(isUk) ?? string.Empty;
        }

        var userPrompt = $"Питання ({levelNorm}): {questionText}\nЕталон: {expectedAnswer}\nВідповідь кандидата: {userAnswer}";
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
                return BuildCriteriaResult(0, 0, 0, 0, isUk, verdict, visualContext);
            }

            // Guard against 2B model leaving secondary criteria at 0 when accuracy is positive
            if (acc >= 40)
            {
                if (comp <= 15) comp = Math.Max(heuristic.comp, acc - 6);
                if (term <= 15) term = Math.Max(heuristic.term, acc - 4);
                if (clar <= 15) clar = Math.Max(heuristic.clar, acc - 5);
            }

            // Blend LLM judgment (65%) with deterministic semantic-stem & reasoning analysis (35%) for calibrated stability
            if (heuristic.acc > 0)
            {
                acc = (int)Math.Round(acc * 0.65 + heuristic.acc * 0.35);
                comp = (int)Math.Round(comp * 0.62 + heuristic.comp * 0.38);
                term = (int)Math.Round(term * 0.62 + heuristic.term * 0.38);
                clar = (int)Math.Round(clar * 0.62 + heuristic.clar * 0.38);
            }

            var calibrated = InterviewHarness.Calibrate(verdict, new(acc, comp, term, clar), levelNorm, userAnswer);
            return BuildCriteriaResult(calibrated.Accuracy, calibrated.Completeness, calibrated.Terminology, calibrated.Clarity,
                isUk, string.IsNullOrWhiteSpace(verdict) ? "evaluated" : verdict, visualContext);
        }

        var fbVerdict = heuristic.acc == 0 && heuristic.comp == 0 ? "nonsense" : (heuristic.acc >= 75 ? "solid" : "partial");
        var fbScores = InterviewHarness.Calibrate(fbVerdict, new(heuristic.acc, heuristic.comp, heuristic.term, heuristic.clar), levelNorm, userAnswer);
        return BuildCriteriaResult(fbScores.Accuracy, fbScores.Completeness, fbScores.Terminology, fbScores.Clarity, isUk, fbVerdict, visualContext);
    }

    private async Task<(string Text, string? Emotion)> GenerateEvaluationReactionStyledAsync(
        string questionText,
        string expectedAnswer,
        string userAnswer,
        CriteriaEvaluationResult evaluation,
        VisualContextDto? visualContext,
        bool isUk,
        bool adaptive,
        CancellationToken cancellationToken,
        int retryAttempt = 1,
        IReadOnlyList<string>? recentAssistantReplies = null)
    {
        if (evaluation.Verdict is "nonsense" or "refusal" || (evaluation.CriteriaMap.GetValueOrDefault("accuracy") <= 10 && evaluation.TotalScore <= 20))
        {
            if (evaluation.Verdict == "refusal")
            {
                var (refText, refEmo) = await GeneratePrecheckReactionStyledAsync(
                    AnswerPrecheckKind.Refusal, questionText, userAnswer, isUk, cancellationToken,
                    explainMode: false, retryAttempt: retryAttempt, recentAssistantReplies: recentAssistantReplies, scored: true);
                return (AppendCameraFeedbackIfActive(refText, visualContext, isUk), refEmo);
            }

            var (nonText, nonEmo) = await GenerateNonsenseExplainCommentStyledAsync(
                questionText, userAnswer, evaluation.TotalScore, isUk, cancellationToken,
                retryMode: evaluation.Verdict == "nonsense", retryAttempt: retryAttempt, recentAssistantReplies: recentAssistantReplies);
            return (AppendCameraFeedbackIfActive(nonText, visualContext, isUk), nonEmo);
        }

        var camContextPrompt = string.Empty;
        if (visualContext is { CameraActive: true, IncludeInScore: true })
        {
            camContextPrompt = isUk
                ? $"\nДані вебкамери (враховано в балі): присутність={(visualContext.PersonPresent ? $"{visualContext.PresenceScore}%" : "НЕ ВИДНО У КАДРІ")}, освітлення={visualContext.LightingScore}/100, постава={visualContext.PostureScore}/100, емоція={visualContext.Emotion}."
                : $"\nWebcam telemetry (included in score): present={(visualContext.PersonPresent ? $"{visualContext.PresenceScore}%" : "NOT IN FRAME")}, lighting={visualContext.LightingScore}/100, posture={visualContext.PostureScore}/100, emotion={visualContext.Emotion}.";
        }

        var systemPrompt = (isUk
            ? "Ти — Владислав, інтерв'ювер на технічній співбесіді, звертаєшся до кандидата на «ви» (не називай його «кандидат»).\n" +
              "Кандидат щойно відповів. Відреагуй як людина: коротко скажи, що в його словах по суті правильно або неправильно, і якої ключової думки з Еталону бракує. " +
              "Якщо відповідь сильна — просто коротко визнай це без захвату. Якщо передано Дані вебкамери і кандидата не видно або погане світло — згадай це одним реченням.\n" +
              "Тільки JSON: {\"reply\":\"...\"}."
            : "You are Vladyslav, an interviewer in a technical interview, talking to the candidate as 'you'.\n" +
              "The candidate just answered. React like a person: briefly say what in their words is right or wrong in substance and which key point from the Reference is missing. " +
              "If the answer is strong, just acknowledge it briefly without excitement. If Webcam telemetry shows they are not visible or the lighting is poor, mention it in one sentence.\n" +
              "Return ONLY JSON: {\"reply\":\"...\"}.") + InterviewHarness.StyleRules(isUk);

        if (adaptive)
        {
            systemPrompt += _userProfile?.BuildInterviewBackgroundPrompt(isUk) ?? string.Empty;
        }

        var userPrompt = isUk
            ? $"Питання: {questionText}\nЕталон: {expectedAnswer}\nВідповідь кандидата: {userAnswer}\nЗагальне враження: {DescribeScoreBand(evaluation.TotalScore, true)}{camContextPrompt}"
            : $"Question: {questionText}\nReference: {expectedAnswer}\nCandidate answer: {userAnswer}\nOverall impression: {DescribeScoreBand(evaluation.TotalScore, false)}{camContextPrompt}";

        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 250, temperature: 0.3);

        var echoedUser = !string.IsNullOrWhiteSpace(reply)
            && !string.IsNullOrWhiteSpace(userAnswer)
            && (reply.Trim().Equals(userAnswer.Trim(), StringComparison.OrdinalIgnoreCase)
                || (userAnswer.Length >= 24 && reply.Contains(userAnswer[..24], StringComparison.OrdinalIgnoreCase)));

        if (!string.IsNullOrWhiteSpace(reply) && !echoedUser)
        {
            return (AppendCameraFeedbackIfActive(reply, visualContext, isUk), null);
        }

        var smartFallback = BuildSmartConceptReaction(expectedAnswer, userAnswer, evaluation, isUk);
        return (AppendCameraFeedbackIfActive(smartFallback, visualContext, isUk), null);
    }

    private static string BuildSmartConceptReaction(
        string expectedAnswer,
        string userAnswer,
        CriteriaEvaluationResult evaluation,
        bool isUk)
    {
        var lowUser = (userAnswer ?? string.Empty).ToLowerInvariant();
        var expTokens = Regex.Matches((expectedAnswer ?? string.Empty).ToLowerInvariant(), @"[\p{L}\p{N}-]{4,}")
            .Select(m => m.Value)
            .Distinct()
            .ToList();

        var covered = new List<string>();
        var missed = new List<string>();
        foreach (var token in expTokens)
        {
            var stem = token.Length >= 6 ? token[..Math.Max(5, token.Length - 2)] : token;
            if (lowUser.Contains(stem, StringComparison.Ordinal))
            {
                if (covered.Count < 4) covered.Add(token);
            }
            else if (token.Length >= 5 && missed.Count < 3)
            {
                missed.Add(token);
            }
        }

        if (isUk)
        {
            var coveredPart = covered.Count > 0
                ? $"Ви згадали {string.Join(", ", covered)}, це по суті."
                : "Напрямок думки правильний, але конкретики мало.";
            var missedPart = missed.Count > 0 && evaluation.TotalScore < 88
                ? $" Я ще чекав почути про {string.Join(", ", missed)}."
                : " Тут мені додати нічого.";
            return coveredPart + missedPart;
        }
        else
        {
            var coveredPart = covered.Count > 0
                ? $"You mentioned {string.Join(", ", covered)}, that's the substance."
                : "The direction is right, but there are few specifics.";
            var missedPart = missed.Count > 0 && evaluation.TotalScore < 88
                ? $" I was also expecting {string.Join(", ", missed)}."
                : " Nothing to add here.";
            return coveredPart + missedPart;
        }
    }

    private static string AppendCameraFeedbackIfActive(string text, VisualContextDto? vc, bool isUk)
    {
        if (vc is not { CameraActive: true, IncludeInScore: true })
        {
            return text;
        }

        var low = text.ToLowerInvariant();
        if (low.Contains("камер") || low.Contains("кадр") || low.Contains("освітл") || low.Contains("camera") || low.Contains("frame"))
        {
            return text;
        }

        if (!vc.PersonPresent || vc.PresenceScore < 28)
        {
            return text + (isUk
                ? " І ще: камера увімкнена, але вас зараз не видно в кадрі."
                : " Also, your camera is on, but you aren't visible in the frame.");
        }

        if (vc.LightingScore < 45)
        {
            return text + (isUk
                ? " І світла на обличчі замало, варто додати лампу спереду."
                : " Also, there's too little light on your face; a lamp in front would help.");
        }

        return text;
    }

    private async Task<string> GenerateIntroReactionAsync(
        string direction,
        string level,
        string userAnswer,
        VisualContextDto? visualContext,
        bool isUk,
        CancellationToken cancellationToken)
    {
        var systemPrompt = (isUk
            ? "Ти — Владислав, інтерв'ювер на технічній співбесіді. Кандидат щойно розповів про себе, досвід і стек.\n" +
              "Дай коротку реакцію (1-2 речення, звертайся на «ви»): покажи, що почув щось конкретне з його розповіді, і скажи, що переходиш до технічних питань. Саме питання не став, його додадуть окремо. Тільки JSON: {\"reply\":\"...\"}."
            : "You are Vladyslav, an interviewer in a technical interview. The candidate just told you about themselves, their experience and stack.\n" +
              "Reply briefly (1-2 sentences, 'you'): show you heard something specific from their story and say you're moving on to technical questions. Don't ask the question itself, it is added separately. Return ONLY JSON: {\"reply\":\"...\"}.")
            + InterviewHarness.StyleRules(isUk);

        var userPrompt = $"Напрямок: {direction} ({level}).\nРозповідь кандидата: {userAnswer}";
        var (reply, _) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 160, temperature: 0.35, maxSentences: 2);

        if (!string.IsNullOrWhiteSpace(reply) && !reply.Contains('?'))
        {
            return AppendCameraFeedbackIfActive(reply, visualContext, isUk);
        }

        var fallback = isUk
            ? "Зрозумів, дякую. Тоді перейдемо до технічних питань."
            : "Got it, thanks. Let's move on to the technical questions.";
        return AppendCameraFeedbackIfActive(fallback, visualContext, isUk);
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
        string systemPrompt;

        if (isUk)
        {
            var actionNote = explainMode
                ? "Відповідь уже оцінено, повторної спроби не буде, тож НЕ проси відповісти ще раз. У 2-3 коротких реченнях поясни, чому за неї майже нічого не можна поставити: що саме написав кандидат і чого чекало Питання. Можна порадити глянути еталон."
                : scored
                ? "Відповідь уже оцінено, повторної спроби не буде. Спокійно прийми це в 1-2 коротких реченнях, без докору й без іронії, НЕ проси відповісти ще раз. Можна порадити глянути еталон."
                : (kind == AnswerPrecheckKind.Refusal
                    ? "Дай живу реакцію в 1-2 реченнях на цей ввід БЕЗ жодних балів чи цифр (не пиши 0/100!) і запропонуй або відповісти по суті, або глянути еталон."
                    : "Дай живу, природну й нешаблонну реакцію в 1-2 реченнях БЕЗ жодних балів чи цифр (не пиши 0/100!) і попроси кандидата спробувати написати нормальну відповідь по суті ще раз.");

            systemPrompt = kind switch
            {
                AnswerPrecheckKind.Gibberish =>
                    "Ти — Владислав, живий український IT-інтерв'ювер. Спілкуйся простою українською, до кандидата звертайся на «ви» (БЕЗ слова «Кандидат»).\n" +
                    $"Користувач прислав абракадабру або клавіатурний спам. {actionNote}\n" +
                    "Обов'язково згадай фрагмент його вводу та коротко поверни до теми Питання. Уникай сухих казенних фраз на кшталт «це просто набір символів без технічного змісту». ЗАБОРОНЕНО хвалити, пояснювати теорію, пропонувати пропустити питання або називати бали (0/100).\n" +
                    $"{variationHint}Підбери emotion до свого тону (smirk|laugh|wink|surprise|skeptical|thinking|anger). Тільки JSON: {{\"reply\":\"...\",\"emotion\":\"...\"}}.",
                AnswerPrecheckKind.Refusal =>
                    "Ти — Владислав, живий український IT-інтерв'ювер. Спілкуйся простою українською, до кандидата звертайся на «ви».\n" +
                    $"Користувач чесно визнав, що не знає або забув відповідь. {actionNote}\n" +
                    "Обов'язково згадай тему саме з Питання нижче. ЗАБОРОНЕНО розкривати теорію або називати бали (0/100).\n" +
                    $"{variationHint}Тільки JSON: {{\"reply\":\"...\",\"emotion\":\"sad|thinking|smile\"}}.",
                AnswerPrecheckKind.CasualOrJunk =>
                    "Ти — Владислав, живий український IT-інтерв'ювер. Спілкуйся простою українською, до кандидата звертайся на «ви».\n" +
                    $"Користувач замість технічної відповіді написав побутову репліку або випадкове слово не по темі. {actionNote}\n" +
                    "Обов'язково живо відреагуй саме на його слова і поверни до теми з Питання нижче. ЗАБОРОНЕНО називати бали.\n" +
                    $"{variationHint}Підбери emotion до свого тону (smirk|laugh|wink|surprise|skeptical|thinking|anger). Тільки JSON: {{\"reply\":\"...\",\"emotion\":\"...\"}}.",
                _ =>
                    "Ти — Владислав, живий український IT-інтерв'ювер. Спілкуйся простою українською, до кандидата звертайся на «ви».\n" +
                    $"Користувач написав надто коротке або пусте повідомлення без суті. {actionNote}\n" +
                    "Згадай тему з Питання нижче. ЗАБОРОНЕНО хвалити, пояснювати теорію або називати бали.\n" +
                    $"{variationHint}Тільки JSON: {{\"reply\":\"...\",\"emotion\":\"skeptical|thinking|smirk|anger\"}}."
            };
        }
        else
        {
            var enAction = explainMode
                ? "The answer is already scored and there is no second try, so do NOT ask them to answer again. In 2-3 short sentences explain why it gets almost nothing: what they actually wrote and what the question was after. You may suggest looking at the reference answer."
                : scored
                ? "The answer is already scored and there is no second try. Calmly accept it in 1-2 short sentences, without reproach or sarcasm, and do NOT ask them to answer again. You may suggest looking at the reference answer."
                : "Give a fresh, natural 1-2 sentence reaction without mentioning numeric scores, and ask them to write a proper technical answer again.";
            systemPrompt =
                $"You are Vladyslav, a real IT interviewer. Address the user directly ('you') for a ({kind}) reply. {enAction}\n" +
                $"Reference their actual text and the specific question topic. Never repeat canned phrasing or previous replies.\n" +
                $"{variationHint}Pick an emotion matching your tone (smirk|laugh|wink|surprise|skeptical|thinking|anger|sad). Return ONLY JSON: {{\"reply\":\"...\",\"emotion\":\"...\"}}.";
        }

        var userPrompt = isUk
            ? $"Питання: {questionText}\nВідповідь користувача: {snippet}"
            : $"Question: {questionText}\nCandidate input: {snippet}";

        systemPrompt += InterviewHarness.StyleRules(isUk);
        var temp = explainMode ? 0.35 : 0.7;
        var (reply, json) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 180, temperature: temp, maxSentences: explainMode ? 3 : 2);
        var llmEmotion = ExtractJsonString(json, "emotion");

        if (!string.IsNullOrWhiteSpace(reply)
            && !ContainsFalsePraise(reply)
            && !IsTooSimilarToRecentReply(reply, recentAssistantReplies))
        {
            var resolvedEmo = kind == AnswerPrecheckKind.Refusal
                ? NormalizeAvatarEmotion(llmEmotion, "sad")
                : NormalizeAvatarEmotion(llmEmotion, InferRetryEmotion(reply, styleIdx, retryAttempt));
            return (reply, resolvedEmo);
        }

        if (explainMode || scored)
        {
            return (BuildPrecheckExplainComment(kind, userAnswer, isUk), kind == AnswerPrecheckKind.Refusal ? "sad" : "skeptical");
        }
        return BuildPrecheckReactionStyled(kind, userAnswer, isUk, retryAttempt, recentAssistantReplies, styleIdx);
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

        string systemPrompt;
        if (isUk)
        {
            systemPrompt = retryMode
                ? "Ти — Владислав, живий український IT-інтерв'ювер. Спілкуйся простою українською, до кандидата звертайся на «ви» (БЕЗ слова «Кандидат»).\n" +
                  "Користувач на технічне запитання написав оффтоп, жарт або технічну нісенітницю.\n" +
                  "За 1-2 живих і нешаблонних речення чесно підміть його конкретні слова, поверни до суті Питання і попроси написати нормальну відповідь ще раз. ЗАБОРОНЕНО казати «відкрий еталонну відповідь» або називати бали (0/100).\n" +
                  $"{variationHint}Підбери emotion до свого тону (smirk|laugh|wink|surprise|skeptical|thinking|anger). Тільки JSON: {{\"reply\":\"...\",\"emotion\":\"...\"}}."
                : "Ти — Владислав, живий український IT-інтерв'ювер. Спілкуйся простою українською, до кандидата звертайся на «ви» (БЕЗ слова «Кандидат»).\n" +
                  "Користувач на технічне запитання написав оффтоп або технічну нісенітницю.\n" +
                  "Відповідь уже оцінено, повторної спроби не буде, тож НЕ проси відповісти ще раз. За 2-3 короткі речення чесно вкажи саме на невідповідність його конкретних слів темі Питання, без похвали, без викладання теорії і БЕЗ згадування балів (жодних 0/100). Тільки JSON: {\"reply\":\"...\",\"emotion\":\"skeptical|anger\"}.";
        }
        else
        {
            systemPrompt = retryMode
                ? "You are Vladyslav, a real IT interviewer. The candidate wrote off-topic nonsense instead of a technical answer.\n" +
                  "Give a fresh, natural 1-2 sentence reaction ('you') referencing their actual words, steer back to the question, and ask them to try answering properly again. Do NOT tell them to open a reference answer or mention numeric scores.\n" +
                  $"{variationHint}Pick an emotion matching your tone (smirk|laugh|wink|surprise|skeptical|thinking|anger). Return ONLY JSON: {{\"reply\":\"...\",\"emotion\":\"...\"}}."
                : "You are Vladyslav, a real IT interviewer. The candidate wrote off-topic nonsense instead of a technical answer.\n" +
                  "The answer is already scored and there is no second try, so do NOT ask them to answer again. Reply honestly in 2-3 short sentences ('you'), calling out their actual words relative to the question topic without praising, teaching, or mentioning numeric scores. Return ONLY JSON: {\"reply\":\"...\",\"emotion\":\"skeptical|anger\"}.";
        }

        var userPrompt = isUk
            ? $"Питання: {questionText}\nВідповідь користувача: {TruncateSnippet(userAnswer, 180)}"
            : $"Question: {questionText}\nCandidate answer: {TruncateSnippet(userAnswer, 180)}";

        systemPrompt += InterviewHarness.StyleRules(isUk);
        var (reply, json) = await GenerateReplyAsync(systemPrompt, userPrompt, isUk, cancellationToken, numPredict: 200, temperature: retryMode ? 0.7 : 0.45, maxSentences: retryMode ? 2 : 3);
        var llmEmotion = ExtractJsonString(json, "emotion");

        if (!string.IsNullOrWhiteSpace(reply)
            && !ContainsFalsePraise(reply)
            && (!retryMode || !IsTooSimilarToRecentReply(reply, recentAssistantReplies)))
        {
            var resolvedEmo = NormalizeAvatarEmotion(llmEmotion, InferRetryEmotion(reply, styleIdx, retryAttempt));
            return (reply, resolvedEmo);
        }

        return BuildNonsenseFallbackCommentStyled(userAnswer, isUk, retryMode, retryAttempt, recentAssistantReplies, styleIdx);
    }

    private async Task<string> GenerateNextQuestionLeadInAsync(
        List<InterviewMessageDto> transcript,
        string nextTopic,
        bool isUk,
        CancellationToken cancellationToken)
    {
        int? lastScore = null;
        for (int i = transcript.Count - 1; i >= 0; i--)
        {
            if (transcript[i].Role == "assistant" && transcript[i].Criteria is { Count: > 0 } crit && crit.TryGetValue("total", out var t))
            {
                lastScore = t;
                break;
            }
            var m = Regex.Match(transcript[i].Content, @"(?:Оцінка|Score)\s*:\s*(\d{1,3})\s*/\s*100", RegexOptions.IgnoreCase);
            if (m.Success && int.TryParse(m.Groups[1].Value, out var parsed))
            {
                lastScore = parsed;
                break;
            }
        }

        var systemPrompt = isUk
            ? "Ти — Владислав, живий український IT-інтерв'ювер. Напиши ОДНЕ коротке природне речення-перехід (до 12 слів) до наступного технічного запитання, враховуючи бал попередньої відповіді. Без привітань, закінчуй двокрапкою. Тільки JSON: {\"lead\":\"...\"}."
            : "You are Vladyslav, a technical interviewer. Write ONE short natural transition phrase (under 12 words, ending with a colon) to the next topic based on the previous score. Return ONLY JSON: {\"lead\":\"...\"}.";

        var userPrompt = isUk
            ? $"Попередній бал: {(lastScore.HasValue ? $"{lastScore}/100" : "невідомо")}\nНаступна тема: {nextTopic}"
            : $"Previous score: {(lastScore.HasValue ? $"{lastScore}/100" : "unknown")}\nNext topic: {nextTopic}";

        var json = await TryCallOllamaJsonAsync(systemPrompt, userPrompt, cancellationToken, numPredict: 80, temperature: 0.4);
        var lead = ExtractJsonString(json, "lead")?.Trim();

        if (!string.IsNullOrWhiteSpace(lead) && lead.Length <= 110)
        {
            return lead.EndsWith(':') || lead.EndsWith('.') ? lead : lead + ":";
        }

        if (isUk)
        {
            return lastScore is <= 15
                ? "Гаразд, рухаємось далі до наступного питання:"
                : "Добре, переходимо до наступної теми:";
        }
        return "Alright, moving on to the next question:";
    }

    private static CriteriaEvaluationResult BuildCriteriaResult(
        int acc,
        int comp,
        int term,
        int clar,
        bool isUk,
        string verdict = "evaluated",
        VisualContextDto? visualContext = null)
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

        var useCamera = visualContext is { CameraActive: true, IncludeInScore: true };
        int camScore = 0;
        if (useCamera)
        {
            camScore = (!visualContext!.PersonPresent || visualContext.PresenceScore < 28)
                ? Math.Clamp(Math.Min(visualContext.VisualScore, 18), 0, 18)
                : Math.Clamp(visualContext.VisualScore, 0, 100);
        }

        int total;
        List<CriterionScoreDto> breakdown;
        var map = new Dictionary<string, int>
        {
            ["accuracy"] = acc,
            ["completeness"] = comp,
            ["terminology"] = term,
            ["clarity"] = clar
        };

        if (useCamera)
        {
            const double wAcc = 0.38;
            const double wComp = 0.22;
            const double wTerm = 0.13;
            const double wClar = 0.12;
            const double wCam = 0.15;

            var combined = (int)Math.Round(
                acc * wAcc +
                comp * wComp +
                term * wTerm +
                clar * wClar +
                camScore * wCam);

            if (acc < 20)
            {
                combined = Math.Min(combined, acc == 0 && comp == 0 && term == 0 ? (int)Math.Round(camScore * 0.10) : 18);
            }

            total = Math.Clamp(combined, 0, 100);
            breakdown = new List<CriterionScoreDto>
            {
                new(isUk ? "Точність" : "Accuracy", acc, wAcc),
                new(isUk ? "Повнота" : "Completeness", comp, wComp),
                new(isUk ? "Термінологія" : "Terminology", term, wTerm),
                new(isUk ? "Структура" : "Clarity", clar, wClar),
                new(isUk ? "Камера та невербаліка" : "Camera & Demeanor", camScore, wCam)
            };

            map["visual"] = camScore;
            map["presence"] = Math.Clamp(visualContext!.PresenceScore, 0, 100);
            map["lighting"] = Math.Clamp(visualContext.LightingScore, 0, 100);
            map["emotion_score"] = Math.Clamp(visualContext.EmotionScore, 0, 100);
        }
        else
        {
            total = Math.Clamp(techWeighted, 0, 100);
            breakdown = new List<CriterionScoreDto>
            {
                new(isUk ? "Точність" : "Accuracy", acc, WeightAccuracy),
                new(isUk ? "Повнота" : "Completeness", comp, WeightCompleteness),
                new(isUk ? "Термінологія" : "Terminology", term, WeightTerminology),
                new(isUk ? "Структура" : "Clarity", clar, WeightClarity)
            };
        }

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
            ? InterviewHarness.HumanizeLong(ExtractJsonString(reply, field), maxSentences)
            : InterviewHarness.Humanize(TrimIncompleteTrailingSentence(ExtractJsonString(reply, field)), maxSentences);
        var limit = longForm ? _longReplyLimit : _replyLimit;

        var (json, timedOut) = await CallModelAsync(systemPrompt, userPrompt, cancellationToken, numPredict, temperature, limit);
        if (timedOut)
        {
            return (string.Empty, null, true);
        }
        var reply = Clean(json);
        if (longForm && reply.Length == 0)
        {
            // A long reply that came back empty (cut off, a failed call): one more try.
            DebugTraceLog.Add("AI Reply", "empty long reply -> asking the model again");
            (json, timedOut) = await CallModelAsync(systemPrompt + (isUk
                ? "\nЦитати бери тільки в лапки «», ніколи не в прямі лапки."
                : "\nQuote only in single quotes, never in double quotes."), userPrompt, cancellationToken, numPredict, temperature, limit);
            if (timedOut)
            {
                return (string.Empty, null, true);
            }
            reply = Clean(json);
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
        var stricter = systemPrompt +
            $"\nУ попередній спробі ти звернувся до кандидата на «ти» ({string.Join(", ", informal)}). Це помилка. " +
            "Напиши заново тільки на «ви»: ви, вас, вам, ваш, «розкажіть», «поясніть», «спробуйте».";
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
                num_ctx = 8192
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
        if (CasualJunkPhrases.Contains(normalized))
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
                    ($"«{snippet}» не відповідає на питання, тому я її не зарахував. Подивіться, яку відповідь я чекав.", "skeptical"),
                    ($"У «{snippet}» немає того, про що я питав. Порівняйте з відповіддю, яку я чекав.", "thinking")
                ]
                : [
                    ($"\"{snippet}\" doesn't answer the question, so I didn't count it. See what answer I expected.", "skeptical"),
                    ($"\"{snippet}\" doesn't touch what I asked. Compare it with the answer I expected.", "thinking")
                ];
            return PickDistinctStyledTemplate(explainTemplates, snippet, recentAssistantReplies, retryAttempt, preferredStyleIdx);
        }

        IReadOnlyList<(string Text, string Emotion)> retryTemplates = isUk
            ? [
                ($"Не бачу, як «{snippet}» стосується питання. Спробуйте ще раз по темі.", "skeptical"),
                ($"Це не те, про що я питав. Як ви розумієте саме це питання?", "thinking"),
                ($"«{snippet}» тут не підходить. Відповідайте по суті, і підемо далі.", "smirk"),
                ("Це не про те питання. Спробуйте ще раз, по темі.", "skeptical")
            ]
            : [
                ($"I don't see how \"{snippet}\" relates to the question. Try again on topic.", "skeptical"),
                ("That's not what I asked. How do you understand this question?", "thinking"),
                ($"\"{snippet}\" doesn't fit here. Answer the substance and we'll move on.", "smirk"),
                ("That's off topic. Try once more on the question itself.", "skeptical")
            ];
        return PickDistinctStyledTemplate(retryTemplates, snippet, recentAssistantReplies, retryAttempt, preferredStyleIdx);
    }

    private static (int StyleIndex, string GuidanceText) BuildRetryVariationGuidance(
        int retryAttempt,
        IReadOnlyList<string>? recentAssistantReplies,
        bool isUk)
    {
        var styleIdx = retryAttempt >= 3
            ? (Random.Shared.Next(0, 2) == 0 ? 2 : 3)
            : (Math.Max(0, retryAttempt - 1) + Random.Shared.Next(0, 4)) % 4;
        string angleLine = isUk
            ? styleIdx switch
            {
                0 => "Тон: спокійний, задумливий і прямий, без шаблонів (емоція thinking).",
                1 => "Тон: жартівливий, з легкою доброзичливою іронією інтерв'ювера (емоція smirk, laugh або wink).",
                2 => "Тон: здивований або скептичний — підміть дивність вводу та поверни до суті (емоція surprise або skeptical).",
                _ => "Тон: суворіший і наполегливий — наголоси, що без реальної відповіді не можна рухатися далі (емоція anger)."
            }
            : styleIdx switch
            {
                0 => "Tone: calm, thoughtful, and direct without boilerplate (emotion: thinking).",
                1 => "Tone: playful, lightly witty interviewer calling out the odd input (emotion: smirk, laugh, or wink).",
                2 => "Tone: surprised or skeptical — highlight how off-track the input is (emotion: surprise or skeptical).",
                _ => "Tone: firmer and strict — note we cannot move forward without a real answer (emotion: anger)."
            };

        if (retryAttempt >= 2)
        {
            angleLine += isUk
                ? $" Це вже {retryAttempt}-тя спроба підряд без технічної відповіді — зроби реакцію трохи наполегливішою і сформулюй її зовсім інакше."
                : $" This is attempt #{retryAttempt} in a row without a real answer — be noticeably firmer and phrase it completely differently.";
        }

        if (recentAssistantReplies is { Count: > 0 })
        {
            var prev = string.Join(" | ", recentAssistantReplies.TakeLast(3).Select(r => $"\"{TruncateSnippet(r, 90)}\""));
            angleLine += isUk
                ? $" СУВОРО уникай повторення початку або фраз із попередніх відповідей: [{prev}]."
                : $" STRICTLY avoid repeating openings or phrasing from previous replies: [{prev}].";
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

    private static string InferRetryEmotion(string reply, int styleIdx, int retryAttempt)
    {
        var low = (reply ?? string.Empty).ToLowerInvariant();
        if (low.Contains("ха,") || low.Contains("хаха") || low.Contains("haha") || low.Contains("кіт") || low.Contains("cat"))
        {
            return "laugh";
        }
        if (low.Contains("шифр") || low.Contains("дешифр") || low.Contains("жарт") || low.Contains("кав") || low.Contains("cipher") || low.Contains("coffee") || low.Contains("joke"))
        {
            return "smirk";
        }
        if (low.Contains("ого") || low.Contains("несподівано") || low.Contains("whoa") || low.Contains("wow") || low.Contains("фреймворк"))
        {
            return "surprise";
        }
        if (retryAttempt >= 3 || styleIdx == 3)
        {
            return "anger";
        }
        return styleIdx switch
        {
            0 => "thinking",
            1 => "smirk",
            2 => "skeptical",
            _ => "anger"
        };
    }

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
        return kind switch
        {
            AnswerPrecheckKind.Gibberish => isUk
                ? $"«{snippet}» — це набір символів, а не відповідь, тому зараховувати тут нічого."
                : $"\"{snippet}\" is random characters, not an answer, so there's nothing to count.",
            AnswerPrecheckKind.Refusal => isUk
                ? "Ви не відповіли на питання, тому тут і оцінювати нічого. Це нормально, краще чесно, ніж вигадувати."
                : "You didn't answer the question, so there's nothing to rate. That's fine, honesty beats making things up.",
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
                        UserAnswer: TruncateSnippet(userAnswer, 180),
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
            sb.AppendLine($"{i + 1}) \"{TruncateSnippet(q.Question, 90)}\" -> \"{TruncateSnippet(q.UserAnswer, 80)}\" | {q.Score}/100 | {q.ResponseSeconds}s");
        }

        var systemPrompt = isUk
            ? "Ти — Владислав, старший український IT-інтерв'ювер. Дай живий, чесний і стислий підсумковий коментар (2-3 речення, звертайся до кандидата на «ви») про всю сесію загалом, спираючись на відповіді та темп.\n" +
              "Якщо більшість відповідей провальні або спам — скажи про це прямо без вигаданої похвали. НЕ повторюй дослівно список питань.\n" +
              "Поверни ТІЛЬКИ JSON: {\"summary\":\"...\"}"
            : "You are Vladyslav, a senior technical interviewer. Write an honest 2-3 sentence overall assessment addressing the candidate as 'you' based on their answers, scores, and pacing. Return ONLY JSON: {\"summary\":\"...\"}.";

        systemPrompt += isUk
            ? "\nБез списків, markdown, емодзі і шаблонних фраз. Не прощайся."
            : "\nNo lists, markdown, emojis or stock phrases. Don't say goodbye.";
        if (interview.AdaptiveMode == true)
        {
            systemPrompt += _userProfile?.BuildInterviewBackgroundPrompt(isUk) ?? string.Empty;
        }

        var userPrompt = isUk
            ? $"Напрямок: {interview.Direction.ToUpperInvariant()} ({interview.Level}). Середній бал: {avgScore}/100. Середній час відповіді: {avgResponseSec}с.\nАналіз темпу: {timingAnalysis}\nЗапитання та результати:\n{sb}"
            : $"Track: {interview.Direction.ToUpperInvariant()} ({interview.Level}). Avg score: {avgScore}/100. Avg response time: {avgResponseSec}s.\nPacing: {timingAnalysis}\nTurns:\n{sb}";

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
                >= 80 => $"Сильна співбесіда за напрямком {interview.Direction.ToUpperInvariant()} ({interview.Level}) — середній бал {avgScore}/100 при середньому темпі {avgResponseSec}с на запитання. Ви впевнено володієте ключовою теорією та аргументацією.",
                >= 50 => $"Непоганий базовий результат ({avgScore}/100 за {scores.Count} запитань, середній час {avgResponseSec}с). Є розуміння основ, але частину важливих деталей варто доопрацювати.",
                >= 20 => $"Результат нижче очікуваного для {interview.Direction.ToUpperInvariant()} ({interview.Level}) — {avgScore}/100 (середній час {avgResponseSec}с). Потрібно системно повторити прогалини за наведеними темами нижче.",
                _ => $"Ця сесія показала критичну прогалину в підготовці ({avgScore}/100 за {scores.Count} запитань, середній час {avgResponseSec}с) — більшість відповідей не містили технічної суті. Рекомендую почати з базових тем у списку нижче."
            };
        }

        return $"Completed {scores.Count} questions in {interview.Direction.ToUpperInvariant()} ({interview.Level}) with an average score of {avgScore}/100 and {avgResponseSec}s average response time.";
    }

    private static string BuildTimingAnalysis(List<QuestionScoreDto> scores, int avgSec, bool isUk)
    {
        if (scores.Count == 0)
        {
            return isUk ? "Дані про час відсутні." : "No timing data available.";
        }

        var fastest = scores.MinBy(q => q.ResponseSeconds)!;
        var slowest = scores.MaxBy(q => q.ResponseSeconds)!;
        var rushedPoorCount = scores.Count(q => q.ResponseSeconds <= 5 && q.Score <= 15);
        var thoughtfulGoodCount = scores.Count(q => q.ResponseSeconds >= 10 && q.Score >= 65);

        if (isUk)
        {
            var parts = new List<string>
            {
                $"Середній час на відповідь — {FormatSecondsUk(avgSec)} (від {FormatSecondsUk(fastest.ResponseSeconds)} до {FormatSecondsUk(slowest.ResponseSeconds)})."
            };

            if (rushedPoorCount > 0)
            {
                parts.Add(rushedPoorCount == scores.Count
                    ? "Усі відповіді надіслано за лічені секунди без технічного розбору."
                    : $"Зафіксовано {rushedPoorCount} миттєвих відповідей (≤5с) із низьким або нульовим результатом — варто не поспішати й формулювати думку повніше.");
            }
            else if (thoughtfulGoodCount == scores.Count)
            {
                parts.Add("Рівний, вдумливий темп — достатньо часу на обдумування без втрати якості.");
            }
            else if (slowest.ResponseSeconds >= 45 && slowest.Score < 50)
            {
                parts.Add($"Найдовші роздуми ({FormatSecondsUk(slowest.ResponseSeconds)}) на складному питанні не дали точного результату — цю тему варто закріпити.");
            }
            else
            {
                parts.Add(avgSec <= 12
                    ? "Темп швидкий; на розгорнутих питаннях корисно додавати більше прикладів."
                    : "Спокійний і послідовний темп відповідей упродовж сесії.");
            }

            return string.Join(" ", parts);
        }

        return $"Average response time is {avgSec}s (range {fastest.ResponseSeconds}s–{slowest.ResponseSeconds}s)" +
               (rushedPoorCount > 0
                   ? $", with {rushedPoorCount} rushed (≤5s) low-score replies."
                   : ".");
    }

    private static (List<string> Strengths, List<string> Weaknesses) BuildFactualStrengthsAndWeaknesses(
        List<QuestionScoreDto> scores,
        int avgScore,
        bool isUk)
    {
        var strengths = new List<string>();
        var weaknesses = new List<string>();

        foreach (var q in scores.Where(s => s.Score >= 65).OrderByDescending(s => s.Score).Take(3))
        {
            strengths.Add(isUk
                ? $"Впевнена відповідь ({q.Score}/100 за {q.ResponseSeconds}с): «{TruncateSnippet(q.Question, 68)}»"
                : $"Strong answer ({q.Score}/100 in {q.ResponseSeconds}s): \"{TruncateSnippet(q.Question, 68)}\"");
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
                ("Структура", "Clarity", avgClar)
            };

            var best = metrics.MaxBy(m => m.Val);
            var worst = metrics.MinBy(m => m.Val);

            if (best.Val >= 60 && strengths.Count < 3)
            {
                strengths.Add(isUk
                    ? $"Найсильніший критерій сесії — {best.LabelUk} ({best.Val}/100)"
                    : $"Strongest criterion across session: {best.LabelEn} ({best.Val}/100)");
            }
            if (worst.Val < 70)
            {
                weaknesses.Add(isUk
                    ? $"Найслабший критерій — {worst.LabelUk} ({worst.Val}/100)"
                    : $"Weakest criterion across session: {worst.LabelEn} ({worst.Val}/100)");
            }
        }

        foreach (var q in scores.Where(s => s.Score < 60).OrderBy(s => s.Score).Take(3))
        {
            weaknesses.Add(isUk
                ? $"Прогалина ({q.Score}/100 за {q.ResponseSeconds}с): «{TruncateSnippet(q.Question, 68)}»"
                : $"Gap ({q.Score}/100 in {q.ResponseSeconds}s): \"{TruncateSnippet(q.Question, 68)}\"");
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
                ? "Критичних прогалин не виявлено — для росту до Senior варто поглиблювати edge-cases та архітектурні компроміси."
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

        TryAdd("react", "React — офіційна документація (Hooks & Rendering)", "React Docs — Hooks & Rendering", "https://react.dev/reference/react");
        TryAdd("virtual dom", "React Reconciliation & Rendering", "React Reconciliation & Rendering", "https://react.dev/learn/preserving-and-resetting-state");
        TryAdd("css", "MDN CSS Layout (Flexbox & Grid)", "MDN CSS Layout (Flexbox & Grid)", "https://developer.mozilla.org/en-US/docs/Learn/CSS/CSS_layout");
        TryAdd("tcp", "MDN / Cloudflare — TCP vs UDP & Мережі", "TCP vs UDP & Networking Basics", "https://www.cloudflare.com/learning/ddos/glossary/tcp-ip/");
        TryAdd("b-tree", "Use The Index, Luke — B-Tree та SQL індекси", "Use The Index, Luke — SQL Indexing", "https://use-the-index-luke.com");
        TryAdd("dependency injection", "ASP.NET Core Dependency Injection", "ASP.NET Core Dependency Injection", "https://learn.microsoft.com/en-us/aspnet/core/fundamentals/dependency-injection");
        TryAdd("rest", "RESTful API Design Best Practices", "RESTful API Design Best Practices", "https://learn.microsoft.com/en-us/azure/architecture/best-practices/api-design");
        TryAdd("docker", "Docker Docs — Контейнери та образи", "Docker Docs — Containers & Images", "https://docs.docker.com/get-started/");
        TryAdd("kubernetes", "Kubernetes — Pods, Services & Ingress", "Kubernetes — Pods, Services & Ingress", "https://kubernetes.io/docs/concepts/");
        TryAdd("верифікац", "Піраміда тестування та QA-стратегія (Martin Fowler)", "Practical Test Pyramid (Martin Fowler)", "https://martinfowler.com/articles/practical-test-pyramid.html");
        TryAdd("тест-дизайн", "ISTQB — Техніки тест-дизайну", "ISTQB — Test Design Techniques", "https://www.istqb.org/certifications/certified-tester-foundation-level");
        TryAdd("scrum", "Офіційний Scrum Guide", "The Official Scrum Guide", "https://scrumguides.org/scrum-guide.html");

        if (recs.Count == 0)
        {
            var dir = direction.ToLowerInvariant();
            if (dir == "frontend") recs.Add(new(isUk ? "React та сучасний Frontend (react.dev)" : "React Docs", "https://react.dev/learn"));
            else if (dir == "backend") recs.Add(new(isUk ? "Архітектура та БД (System Design Primer)" : "System Design Primer", "https://github.com/donnemartin/system-design-primer"));
            else if (dir == "devops") recs.Add(new(isUk ? "Docker та Kubernetes Основи" : "Kubernetes Concepts", "https://kubernetes.io/docs/concepts/"));
            else if (dir == "qa") recs.Add(new(isUk ? "Практична піраміда тестування" : "Practical Test Pyramid", "https://martinfowler.com/articles/practical-test-pyramid.html"));
            else recs.Add(new(isUk ? "Agile, Scrum та управління ризиками" : "The Official Scrum Guide", "https://scrumguides.org/scrum-guide.html"));
        }

        return recs;
    }

    private static string FormatSecondsUk(int seconds)
    {
        if (seconds < 60)
        {
            return $"{seconds}с";
        }
        var mins = seconds / 60;
        var rem = seconds % 60;
        return rem == 0 ? $"{mins}хв" : $"{mins}хв {rem}с";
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
