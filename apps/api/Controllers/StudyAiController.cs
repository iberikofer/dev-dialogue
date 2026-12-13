using System.Net.Http.Json;
using System.Text.Json;
using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;

namespace DevDialogue.Api.Controllers;

[ApiController]
[AllowAnonymous]
public class StudyAiController : ControllerBase
{
    public sealed record LibraryTopicRefDto(string Id, string Title);

    public sealed record PreparationAnalyzeRequestDto(
        string Direction,
        string Level,
        string Language,
        string? PlanName,
        string Description,
        List<LibraryTopicRefDto>? LibraryTopics
    );

    public sealed record TrainingGenerateRequestDto(
        string Direction,
        string Level,
        string? Topic,
        string Kind,
        int Count,
        string Language,
        List<string>? SampleQuestions
    );

    public sealed record CaseTransformRequestDto(
        string Question,
        string Answer,
        string Direction,
        string Level,
        string Language
    );

    public sealed record StudyPlanChatQuestionRefDto(string Id, string Tag, string Question);

    public sealed record StudyPlanChatMessageDto(string Role, string Text);

    public sealed record StudyPlanChatRequestDto(
        string PlanTitle,
        string Direction,
        string Level,
        string Language,
        string Summary,
        List<StudyPlanChatQuestionRefDto>? GapQuestions,
        List<StudyPlanChatQuestionRefDto>? KnownQuestions,
        List<string>? SessionNames,
        List<StudyPlanChatMessageDto>? History,
        string UserMessage
    );

    private readonly AiRuntimeModeState _aiMode;
    private readonly IConfiguration _config;
    private readonly ILogger<StudyAiController> _logger;

    public StudyAiController(
        AiRuntimeModeState aiMode,
        IConfiguration config,
        ILogger<StudyAiController> logger)
    {
        _aiMode = aiMode;
        _config = config;
        _logger = logger;
    }

    private (string Url, string Model) ResolveOllama()
    {
        var url = (_aiMode.OllamaUrl
                   ?? _config["AI:OllamaUrl"]
                   ?? "http://127.0.0.1:11434").TrimEnd('/');
        var model = _aiMode.OllamaModel;
        return (url, model);
    }

    private static JsonElement? ExtractJsonObject(string raw)
    {
        if (string.IsNullOrWhiteSpace(raw)) return null;
        var text = raw.Trim();
        var start = text.IndexOf('{');
        var end = text.LastIndexOf('}');
        if (start < 0 || end <= start) return null;
        var slice = text.Substring(start, end - start + 1);
        try
        {
            using var doc = JsonDocument.Parse(slice);
            return doc.RootElement.Clone();
        }
        catch
        {
            return null;
        }
    }

    private async Task<JsonElement?> CallOllamaJsonAsync(
        string systemPrompt,
        string userPrompt,
        int maxTokens,
        CancellationToken cancellationToken)
    {
        var (ollamaUrl, model) = ResolveOllama();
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
                temperature = 0.25,
                num_predict = maxTokens,
                num_ctx = 4096
            }
        };

        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(120) };
            using var resp = await http.PostAsJsonAsync($"{ollamaUrl}/api/chat", payload, cancellationToken);
            resp.EnsureSuccessStatusCode();

            var body = await resp.Content.ReadFromJsonAsync<JsonElement>(cancellationToken: cancellationToken);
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

            return ExtractJsonObject(rawText);
        }
        catch (HttpRequestException ex)
        {
            _logger.LogWarning(ex, "Local Ollama unreachable at {OllamaUrl}", ollamaUrl);
            throw new InvalidOperationException(
                "Локальна AI-модель зараз недоступна. Переконайтеся, що модель запущена у «Профіль → Модель».",
                ex);
        }
        catch (TaskCanceledException ex) when (!cancellationToken.IsCancellationRequested)
        {
            _logger.LogWarning(ex, "Local Ollama request timed out at {OllamaUrl}", ollamaUrl);
            throw new InvalidOperationException(
                "Локальна AI-модель відповідає занадто довго. Спробуйте зменшити кількість елементів або повторіть запит.",
                ex);
        }
    }

    private static string GetStr(JsonElement el, string key, string fallback = "")
    {
        if (el.ValueKind == JsonValueKind.Object && el.TryGetProperty(key, out var p) && p.ValueKind == JsonValueKind.String)
        {
            return (p.GetString() ?? string.Empty).Trim();
        }
        return fallback;
    }

    private static List<string> GetStrList(JsonElement el, string key)
    {
        var list = new List<string>();
        if (el.ValueKind == JsonValueKind.Object && el.TryGetProperty(key, out var arr) && arr.ValueKind == JsonValueKind.Array)
        {
            foreach (var item in arr.EnumerateArray())
            {
                if (item.ValueKind == JsonValueKind.String)
                {
                    var s = (item.GetString() ?? string.Empty).Trim();
                    if (!string.IsNullOrWhiteSpace(s)) list.Add(s);
                }
            }
        }
        return list;
    }

    [HttpPost("/api/preparation/analyze")]
    public async Task<IActionResult> AnalyzePreparation(
        [FromBody] PreparationAnalyzeRequestDto request,
        CancellationToken cancellationToken)
    {
        var desc = (request?.Description ?? string.Empty).Trim();
        if (desc.Length < 10)
        {
            return BadRequest(new { error = "Опис занадто короткий." });
        }

        var isUk = !string.Equals(request?.Language?.Trim(), "en", StringComparison.OrdinalIgnoreCase);
        var direction = (request?.Direction ?? "frontend").Trim().ToLowerInvariant();
        var level = (request?.Level ?? "junior").Trim().ToLowerInvariant();
        var (_, model) = ResolveOllama();

        var topicsText = string.Join("\n", (request?.LibraryTopics ?? new List<LibraryTopicRefDto>())
            .Select(t => $"- id=\"{t.Id}\": {t.Title}"));

        var systemPrompt = isUk
            ? "Ти — технічний ментор і кар'єрний аналітик. Проаналізуй бекграунд кандидата відносно цільової вакансії, напряму та рівня.\n" +
              "Поверни СТРОГО валідний JSON без markdown із полями:\n" +
              "{\n" +
              "  \"planTitle\": \"Коротка назва плану (наприклад Junior Python Developer)\",\n" +
              "  \"aiParagraph\": \"Короткий аналітичний абзац (3-5 речень українською), де ти хвалиш сильні сторони, прямо називаєш незгадані бібліотеки/фреймворки потрібні для вакансії, та ВСТАВЛЯЄШ клікабельні посилання формату [[gap-1|Назва теми]] або [[known-1|Назва теми]] прямо у текст!\",\n" +
              "  \"missingFrameworks\": [\"Незгадана бібліотека 1\", \"Незгаданий фреймворк 2\"],\n" +
              "  \"topicAssessments\": [{\"topicId\": \"id зі списку\", \"status\": \"known|unclear|not_mentioned\", \"reason\": \"коротке пояснення українською\"}],\n" +
              "  \"knownQuestions\": [{\"id\": \"known-1\", \"topicId\": \"id\", \"tag\": \"Технологія\", \"question\": \"Питання, на яке кандидат уже має знати відповідь\", \"answer\": \"Коротка еталонна відповідь\"}],\n" +
              "  \"gapQuestions\": [{\"id\": \"gap-1\", \"topicId\": \"id\", \"tag\": \"Незгадана бібліотека\", \"question\": \"Питання по вакансії, яке кандидат ще не знає\", \"answer\": \"Коротка еталонна відповідь\"}],\n" +
              "  \"flashcards\": [{\"question\": \"Питання для тренування\", \"answer\": \"Еталонна відповідь\", \"caseQuestion\": \"Уявімо, розробник у команді... (робочий кейс)\", \"level\": \"junior|middle|senior\", \"kind\": \"classic|cases\"}]\n" +
              "}\n" +
              "НЕ вигадуй жодних URL-посилань! Використовуй лише передані topicId (або порожній рядок для вузьких фреймворків). Згенеруй 3 knownQuestions, 4-5 gapQuestions та 6 flashcards."
            : "You are a technical mentor and career analyst. Analyze the candidate's background against their target role, track, and level.\n" +
              "Return STRICT valid JSON without markdown with fields:\n" +
              "{\n" +
              "  \"planTitle\": \"Short plan title (e.g. Junior Python Developer)\",\n" +
              "  \"aiParagraph\": \"Short 3-5 sentence paragraph highlighting strengths, explicitly naming unmentioned frameworks/libraries required for the role, and embedding clickable inline links using [[gap-1|Topic Name]] or [[known-1|Topic Name]] directly in the text!\",\n" +
              "  \"missingFrameworks\": [\"Missing lib 1\", \"Missing framework 2\"],\n" +
              "  \"topicAssessments\": [{\"topicId\": \"id from list\", \"status\": \"known|unclear|not_mentioned\", \"reason\": \"short explanation\"}],\n" +
              "  \"knownQuestions\": [{\"id\": \"known-1\", \"topicId\": \"id\", \"tag\": \"Tech\", \"question\": \"Question the candidate should already know\", \"answer\": \"Concise reference answer\"}],\n" +
              "  \"gapQuestions\": [{\"id\": \"gap-1\", \"topicId\": \"id\", \"tag\": \"Missing lib\", \"question\": \"Vacancy gap question\", \"answer\": \"Concise reference answer\"}],\n" +
              "  \"flashcards\": [{\"question\": \"Flashcard question\", \"answer\": \"Reference answer\", \"caseQuestion\": \"Imagine a developer on your team...\", \"level\": \"junior|middle|senior\", \"kind\": \"classic|cases\"}]\n" +
              "}\n" +
              "NEVER invent URLs. Only use provided topicId values (or empty string for niche frameworks). Produce 3 knownQuestions, 4-5 gapQuestions, and 6 flashcards.";

        var userPrompt =
            $"Track: {direction}\nLevel: {level}\nCustom plan name: {request?.PlanName ?? ""}\n" +
            $"Library topics:\n{topicsText}\n\nCandidate description:\n{desc}";

        try
        {
            var root = await CallOllamaJsonAsync(systemPrompt, userPrompt, 1500, cancellationToken);
            if (!root.HasValue)
            {
                return StatusCode(StatusCodes.Status502BadGateway, new { error = "Invalid JSON from local model." });
            }

            var r = root.Value;
            var planTitle = !string.IsNullOrWhiteSpace(request?.PlanName)
                ? request!.PlanName!.Trim()
                : GetStr(r, "planTitle", $"{char.ToUpper(level[0]) + level[1..]} {char.ToUpper(direction[0]) + direction[1..]}");

            var topicAssessments = new List<object>();
            if (r.TryGetProperty("topicAssessments", out var taArr) && taArr.ValueKind == JsonValueKind.Array)
            {
                foreach (var item in taArr.EnumerateArray())
                {
                    var tid = GetStr(item, "topicId");
                    var st = GetStr(item, "status", "not_mentioned").ToLowerInvariant();
                    if (st is not ("known" or "unclear" or "not_mentioned")) st = "not_mentioned";
                    var reason = GetStr(item, "reason");
                    if (!string.IsNullOrWhiteSpace(tid))
                    {
                        topicAssessments.Add(new { topicId = tid, status = st, reason });
                    }
                }
            }

            List<object> ParseQuestions(string propName, string prefix)
            {
                var res = new List<object>();
                if (r.TryGetProperty(propName, out var arr) && arr.ValueKind == JsonValueKind.Array)
                {
                    int idx = 1;
                    foreach (var item in arr.EnumerateArray())
                    {
                        var q = GetStr(item, "question");
                        var a = GetStr(item, "answer");
                        if (string.IsNullOrWhiteSpace(q)) continue;
                        var id = GetStr(item, "id", $"{prefix}-{idx}");
                        res.Add(new
                        {
                            id,
                            topicId = GetStr(item, "topicId"),
                            tag = GetStr(item, "tag", direction.ToUpperInvariant()),
                            question = q,
                            answer = a
                        });
                        idx++;
                    }
                }
                return res;
            }

            var flashcards = new List<object>();
            if (r.TryGetProperty("flashcards", out var fcArr) && fcArr.ValueKind == JsonValueKind.Array)
            {
                foreach (var item in fcArr.EnumerateArray())
                {
                    var q = GetStr(item, "question");
                    var a = GetStr(item, "answer");
                    if (string.IsNullOrWhiteSpace(q) || string.IsNullOrWhiteSpace(a)) continue;
                    var lv = GetStr(item, "level", level).ToLowerInvariant();
                    if (lv is not ("junior" or "middle" or "senior")) lv = level;
                    var kd = GetStr(item, "kind", "classic").ToLowerInvariant();
                    if (kd is not ("classic" or "cases")) kd = "classic";
                    flashcards.Add(new
                    {
                        question = q,
                        answer = a,
                        caseQuestion = GetStr(item, "caseQuestion"),
                        direction,
                        level = lv,
                        kind = kd
                    });
                }
            }

            return Ok(new
            {
                model,
                planTitle,
                aiParagraph = GetStr(r, "aiParagraph"),
                missingFrameworks = GetStrList(r, "missingFrameworks"),
                topicAssessments,
                knownQuestions = ParseQuestions("knownQuestions", "known"),
                gapQuestions = ParseQuestions("gapQuestions", "gap"),
                flashcards
            });
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Preparation AI analysis failed; client should fallback locally.");
            return StatusCode(StatusCodes.Status503ServiceUnavailable, new { error = ex.Message });
        }
    }

    [HttpPost("/api/training/generate")]
    public async Task<IActionResult> GenerateFlashcards(
        [FromBody] TrainingGenerateRequestDto request,
        CancellationToken cancellationToken)
    {
        var count = Math.Clamp(request?.Count ?? 5, 1, 20);
        var direction = (request?.Direction ?? "backend").Trim().ToLowerInvariant();
        if (direction == "all") direction = "backend";
        var level = (request?.Level ?? "middle").Trim().ToLowerInvariant();
        var kind = (request?.Kind ?? "any").Trim().ToLowerInvariant();
        var topic = (request?.Topic ?? string.Empty).Trim();
        var isUk = !string.Equals(request?.Language?.Trim(), "en", StringComparison.OrdinalIgnoreCase);
        var (_, model) = ResolveOllama();

        var kindInstruction = kind switch
        {
            "classic" => isUk
                ? "Генеруй класичні технічні питання для співбесіди з чіткими відповідями."
                : "Generate classic technical interview questions with crisp answers.",
            "cases" => isUk
                ? "Генеруй РЕАЛІСТИЧНІ РОБОЧІ КЕЙСИ у стилі «Уявімо, розробник у команді зіткнувся з проблемою... Як йому краще діяти?»."
                : "Generate REALISTIC WORKPLACE CASES like 'Imagine a developer on your team faces... What is the best action to take?'.",
            "transform" => isUk
                ? "Візьми передані базові питання і перетвори кожне з них на живий практичний кейс («Уявімо, робітник/розробник...»)."
                : "Take the provided base questions and transform each into a practical workplace case scenario.",
            _ => isUk
                ? "Зроби мікс класичних технічних питань та реалістичних практичних кейсів."
                : "Create a mix of classic technical questions and practical workplace case scenarios."
        };

        var samples = request?.SampleQuestions is { Count: > 0 }
            ? "\nBase questions to transform:\n" + string.Join("\n", request.SampleQuestions.Take(count).Select((q, i) => $"{i + 1}. {q}"))
            : string.Empty;

        var systemPrompt = isUk
            ? $"Ти — автор технічних флеш-карток для підготовки до IT-співбесід. {kindInstruction}\n" +
              $"Поверни СТРОГО валідний JSON: {{\"cards\": [{{\"question\": \"...\", \"answer\": \"...\", \"caseQuestion\": \"...\", \"level\": \"junior|middle|senior\", \"kind\": \"classic|cases\"}}]}}.\n" +
              $"Згенеруй рівно {count} унікальних карток українською мовою. Відповіді мають бути змістовними (2-4 речення)."
            : $"You are a technical flashcard author for software engineering interviews. {kindInstruction}\n" +
              $"Return STRICT valid JSON: {{\"cards\": [{{\"question\": \"...\", \"answer\": \"...\", \"caseQuestion\": \"...\", \"level\": \"junior|middle|senior\", \"kind\": \"classic|cases\"}}]}}.\n" +
              $"Generate exactly {count} unique flashcards in English. Answers should be concise (2-4 sentences).";

        var userPrompt = $"Track: {direction}\nLevel: {level}\nTopic/Stack: {(string.IsNullOrWhiteSpace(topic) ? direction : topic)}\nKind: {kind}\nCount: {count}{samples}";

        try
        {
            var root = await CallOllamaJsonAsync(systemPrompt, userPrompt, Math.Min(3200, 260 * count + 250), cancellationToken);
            if (!root.HasValue)
            {
                return StatusCode(StatusCodes.Status502BadGateway, new { error = "Invalid JSON from local model." });
            }

            var cards = new List<object>();
            if (root.Value.TryGetProperty("cards", out var arr) && arr.ValueKind == JsonValueKind.Array)
            {
                foreach (var item in arr.EnumerateArray())
                {
                    var q = GetStr(item, "question");
                    var a = GetStr(item, "answer");
                    if (string.IsNullOrWhiteSpace(q) || string.IsNullOrWhiteSpace(a)) continue;
                    var lv = GetStr(item, "level", level == "all" ? "middle" : level).ToLowerInvariant();
                    if (lv is not ("junior" or "middle" or "senior")) lv = "middle";
                    var kd = GetStr(item, "kind", kind == "cases" || kind == "transform" ? "cases" : "classic").ToLowerInvariant();
                    if (kd is not ("classic" or "cases")) kd = "classic";
                    cards.Add(new
                    {
                        question = q,
                        answer = a,
                        caseQuestion = GetStr(item, "caseQuestion"),
                        direction,
                        level = lv,
                        kind = kd
                    });
                }
            }

            return Ok(new { model, cards });
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Flashcard AI generation failed.");
            return StatusCode(StatusCodes.Status503ServiceUnavailable, new { error = ex.Message });
        }
    }

    [HttpPost("/api/training/case-from-question")]
    public async Task<IActionResult> TransformQuestionToCase(
        [FromBody] CaseTransformRequestDto request,
        CancellationToken cancellationToken)
    {
        var q = (request?.Question ?? string.Empty).Trim();
        if (string.IsNullOrWhiteSpace(q))
        {
            return BadRequest(new { error = "Question is required." });
        }

        var isUk = !string.Equals(request?.Language?.Trim(), "en", StringComparison.OrdinalIgnoreCase);
        var (_, model) = ResolveOllama();

        var systemPrompt = isUk
            ? "Ти — технічний інтерв'юер. Перетвори передане теоретичне питання на короткий живий практичний робочий кейс (2-3 речення українською у стилі «Уявімо, розробник у команді... Як йому краще діяти?»), який перевіряє ту саму тему.\n" +
              "Поверни ТІЛЬКИ JSON: {\"caseQuestion\": \"...\"}."
            : "You are a technical interviewer. Transform the given theoretical question into a short realistic workplace case scenario (2-3 sentences like 'Imagine a developer on your team... What should they do?') testing the same concept.\n" +
              "Return ONLY JSON: {\"caseQuestion\": \"...\"}.";

        var userPrompt = $"Track: {request?.Direction}\nLevel: {request?.Level}\nQuestion: {q}\nReference answer: {request?.Answer}";

        try
        {
            var root = await CallOllamaJsonAsync(systemPrompt, userPrompt, 260, cancellationToken);
            var caseQ = root.HasValue ? GetStr(root.Value, "caseQuestion") : string.Empty;
            if (string.IsNullOrWhiteSpace(caseQ))
            {
                return StatusCode(StatusCodes.Status502BadGateway, new { error = "Empty case response." });
            }
            return Ok(new { model, caseQuestion = caseQ });
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Case transformation failed.");
            return StatusCode(StatusCodes.Status503ServiceUnavailable, new { error = ex.Message });
        }
    }

    [HttpPost("/api/study-plan/chat")]
    public async Task<IActionResult> ChatWithStudyPlan(
        [FromBody] StudyPlanChatRequestDto request,
        CancellationToken cancellationToken)
    {
        var userMsg = (request?.UserMessage ?? string.Empty).Trim();
        if (string.IsNullOrWhiteSpace(userMsg))
        {
            return BadRequest(new { error = "UserMessage is required." });
        }

        var isUk = !string.Equals(request?.Language?.Trim(), "en", StringComparison.OrdinalIgnoreCase);
        var (_, model) = ResolveOllama();

        var gapsList = request?.GapQuestions is { Count: > 0 }
            ? string.Join("\n", request.GapQuestions.Select(q => $"- id={q.Id} | [{q.Tag}] {q.Question}"))
            : "(none)";
        var knownList = request?.KnownQuestions is { Count: > 0 }
            ? string.Join("\n", request.KnownQuestions.Select(q => $"- id={q.Id} | [{q.Tag}] {q.Question}"))
            : "(none)";
        var sessionsList = request?.SessionNames is { Count: > 0 }
            ? string.Join(", ", request.SessionNames)
            : "(none)";
        var historyText = request?.History is { Count: > 0 }
            ? string.Join("\n", request.History.TakeLast(6).Select(h => $"{h.Role}: {h.Text}"))
            : "(none)";

        var systemPrompt = isUk
            ? "Ти — технічний ментор по навчальному плану у Dev Dialogue. Відповідай лаконічно українською (2-4 речення, без емодзі).\n" +
              "Якщо користувач просить змінити навчальний план (додати питання у прогалини, перенести питання у «Маю знати», видалити питання, оновити опис плану чи додати сесію флеш-карток), поверни відповідні команди у масиві \"actions\". Якщо це просто порада чи запитання — поверни \"actions\": [].\n" +
              "Поверни ТІЛЬКИ валідний JSON формату:\n" +
              "{\n" +
              "  \"reply\": \"коротка відповідь ментора\",\n" +
              "  \"actions\": [\n" +
              "    {\"type\": \"add_gap_question\", \"tag\": \"Тема\", \"question\": \"Питання?\", \"answer\": \"Стисла точна відповідь\"},\n" +
              "    {\"type\": \"mark_known\", \"targetId\": \"id питання з GapQuestions\"},\n" +
              "    {\"type\": \"remove_question\", \"targetId\": \"id питання\"},\n" +
              "    {\"type\": \"update_summary\", \"summary\": \"Новий короткий абзац опису плану\"},\n" +
              "    {\"type\": \"add_session\", \"sessionName\": \"Назва сесії\", \"cards\": 5}\n" +
              "  ]\n" +
              "}\n" +
              "Включай у actions ТІЛЬКИ реально запитані зміни."
            : "You are a technical study-plan mentor in Dev Dialogue. Reply concisely in English (2-4 sentences, no emojis).\n" +
              "If the user asks to edit their study plan (add a gap question, mark a gap as known, remove a question, update summary, or add a flashcard session), include the matching items in \"actions\". Otherwise return \"actions\": [].\n" +
              "Return ONLY valid JSON with \"reply\" and \"actions\".";

        var userPrompt =
            $"Plan: {request?.PlanTitle} ({request?.Direction} · {request?.Level})\n" +
            $"Summary: {request?.Summary}\n" +
            $"Sessions: {sessionsList}\n" +
            $"GapQuestions:\n{gapsList}\n" +
            $"KnownQuestions:\n{knownList}\n" +
            $"RecentChat:\n{historyText}\n\n" +
            $"User request: {userMsg}";

        try
        {
            var root = await CallOllamaJsonAsync(systemPrompt, userPrompt, 700, cancellationToken);
            if (!root.HasValue)
            {
                return StatusCode(StatusCodes.Status502BadGateway, new { error = "Empty study plan chat response." });
            }

            var reply = GetStr(root.Value, "reply");
            var actions = new List<object>();
            if (root.Value.TryGetProperty("actions", out var arr) && arr.ValueKind == JsonValueKind.Array)
            {
                foreach (var item in arr.EnumerateArray())
                {
                    if (item.ValueKind != JsonValueKind.Object) continue;
                    var type = GetStr(item, "type").ToLowerInvariant();
                    if (string.IsNullOrWhiteSpace(type)) continue;
                    actions.Add(new
                    {
                        type,
                        tag = GetStr(item, "tag"),
                        question = GetStr(item, "question"),
                        answer = GetStr(item, "answer"),
                        targetId = GetStr(item, "targetId"),
                        summary = GetStr(item, "summary"),
                        sessionName = GetStr(item, "sessionName"),
                        cards = item.TryGetProperty("cards", out var cProp) && cProp.ValueKind == JsonValueKind.Number
                            ? Math.Clamp(cProp.GetInt32(), 3, 15) : 5
                    });
                }
            }

            return Ok(new
            {
                model,
                reply = string.IsNullOrWhiteSpace(reply)
                    ? (isUk ? "План оновлено відповідно до вашого запиту." : "Study plan updated.")
                    : reply,
                actions
            });
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Study plan chat failed.");
            return StatusCode(StatusCodes.Status503ServiceUnavailable, new { error = ex.Message });
        }
    }
}
