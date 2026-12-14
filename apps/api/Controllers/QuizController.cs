using System.Net.Http.Json;
using System.Text;
using System.Text.Json;
using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Authorization;
using Microsoft.AspNetCore.Mvc;

namespace DevDialogue.Api.Controllers;

[ApiController]
[Route("api/[controller]")]
[Authorize]
public class QuizController : ControllerBase
{
    public sealed record QuizQuestionInputDto(
        string Id,
        string Direction,
        string Level,
        string Topic,
        string Question,
        string ExpectedAnswer,
        string UserAnswer
    );

    public sealed record EvaluateQuizRequestDto(
        string Language,
        List<QuizQuestionInputDto> Items
    );

    public sealed record QuizEvaluationItemDto(
        string Id,
        int Score,
        string Comment
    );

    public sealed record EvaluateQuizResponseDto(
        int AverageScore,
        List<QuizEvaluationItemDto> Items
    );

    private readonly AiRuntimeModeState _aiMode;
    private readonly IConfiguration _config;
    private readonly ILogger<QuizController> _logger;

    public QuizController(
        AiRuntimeModeState aiMode,
        IConfiguration config,
        ILogger<QuizController> logger)
    {
        _aiMode = aiMode;
        _config = config;
        _logger = logger;
    }

    [HttpPost("evaluate")]
    public async Task<ActionResult<EvaluateQuizResponseDto>> Evaluate(
        [FromBody] EvaluateQuizRequestDto request,
        CancellationToken cancellationToken)
    {
        if (request?.Items == null || request.Items.Count == 0)
        {
            return BadRequest(new { error = "Quiz items are required.", code = "EMPTY_QUIZ" });
        }

        var isUk = string.Equals(request.Language?.Trim(), "uk", StringComparison.OrdinalIgnoreCase);
        var model = _aiMode.OllamaModel;
        var ollamaUrl = (_aiMode.OllamaUrl
                         ?? _config["AI:OllamaUrl"]
                         ?? "http://127.0.0.1:11434").TrimEnd('/');

        var results = new List<QuizEvaluationItemDto>(request.Items.Count);
        using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(45) };

        foreach (var item in request.Items)
        {
            var trimmedAnswer = (item.UserAnswer ?? string.Empty).Trim();
            if (string.IsNullOrWhiteSpace(trimmedAnswer))
            {
                results.Add(new QuizEvaluationItemDto(
                    item.Id,
                    0,
                    isUk ? "Відповідь не надана." : "No answer was provided."
                ));
                continue;
            }

            var evaluated = await EvaluateSingleAsync(http, ollamaUrl, model, item, isUk, cancellationToken);
            results.Add(evaluated);
        }

        var avg = results.Count > 0
            ? (int)Math.Round(results.Average(r => r.Score))
            : 0;

        return Ok(new EvaluateQuizResponseDto(avg, results));
    }

    private async Task<QuizEvaluationItemDto> EvaluateSingleAsync(
        HttpClient http,
        string ollamaUrl,
        string model,
        QuizQuestionInputDto item,
        bool isUk,
        CancellationToken cancellationToken)
    {
        var systemPrompt = isUk
            ? "Ти — технічний інтерв'ювер. Оціни відповідь кандидата на технічне питання у порівнянні з еталонною відповіддю.\n" +
              "Пиши коментар ВИКЛЮЧНО українською мовою. Будь конструктивним і лаконічним (2-3 речення): вкажи, що правильно і чого не вистачає.\n" +
              "Поверни ТІЛЬКИ JSON у форматі: {\"score\": <ціле число 0..100>, \"comment\": \"...\"}."
            : "You are a technical interviewer. Evaluate the candidate's answer against the reference answer.\n" +
              "Write the comment EXCLUSIVELY in English. Be constructive and concise (2-3 sentences): state what is accurate and what is missing.\n" +
              "Return ONLY JSON in format: {\"score\": <integer 0..100>, \"comment\": \"...\"}.";

        var userPrompt = isUk
            ? $"Рівень: {item.Level}, Напрям: {item.Direction}, Тема: {item.Topic}\n" +
              $"Питання: {item.Question}\n" +
              $"Еталонна відповідь: {item.ExpectedAnswer}\n" +
              $"Відповідь користувача: {item.UserAnswer}"
            : $"Level: {item.Level}, Track: {item.Direction}, Topic: {item.Topic}\n" +
              $"Question: {item.Question}\n" +
              $"Reference answer: {item.ExpectedAnswer}\n" +
              $"User answer: {item.UserAnswer}";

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
                temperature = 0.2,
                repeat_penalty = 1.15,
                num_predict = 220,
                num_ctx = 4096
            }
        };

        try
        {
            using var response = await http.PostAsJsonAsync($"{ollamaUrl}/api/chat", payload, cancellationToken);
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

            var parsed = ExtractJsonObject(rawText);
            if (parsed.HasValue)
            {
                var root = parsed.Value;
                var score = 50;
                if (root.TryGetProperty("score", out var sProp))
                {
                    if (sProp.ValueKind == JsonValueKind.Number && sProp.TryGetInt32(out var sInt))
                    {
                        score = Math.Clamp(sInt, 0, 100);
                    }
                    else if (sProp.ValueKind == JsonValueKind.String && int.TryParse(sProp.GetString(), out var sParsed))
                    {
                        score = Math.Clamp(sParsed, 0, 100);
                    }
                }
                var comment = root.TryGetProperty("comment", out var cProp) && cProp.ValueKind == JsonValueKind.String
                    ? cProp.GetString()?.Trim() ?? string.Empty
                    : string.Empty;

                if (!string.IsNullOrWhiteSpace(comment))
                {
                    return new QuizEvaluationItemDto(item.Id, score, comment);
                }
            }
        }
        catch (Exception ex)
        {
            _logger.LogWarning(ex, "Quiz evaluation via Ollama failed for question {QuestionId}; using deterministic fallback.", item.Id);
        }

        return FallbackEvaluate(item, isUk);
    }

    private static JsonElement? ExtractJsonObject(string text)
    {
        if (string.IsNullOrWhiteSpace(text))
        {
            return null;
        }
        var start = text.IndexOf('{');
        var end = text.LastIndexOf('}');
        if (start < 0 || end <= start)
        {
            return null;
        }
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

    private static QuizEvaluationItemDto FallbackEvaluate(QuizQuestionInputDto item, bool isUk)
    {
        var userTokens = Tokenize(item.UserAnswer);
        var refTokens = Tokenize(item.ExpectedAnswer);
        if (userTokens.Count == 0)
        {
            return new QuizEvaluationItemDto(
                item.Id,
                0,
                isUk ? "Відповідь порожня." : "Empty answer.");
        }

        var overlap = refTokens.Count(t => userTokens.Contains(t));
        var ratio = refTokens.Count > 0 ? (double)overlap / Math.Min(refTokens.Count, 8) : 0.4;
        var lengthBonus = Math.Min(0.25, userTokens.Count * 0.02);
        var score = Math.Clamp((int)Math.Round((ratio * 0.75 + lengthBonus) * 100), 15, 92);

        var comment = score >= 70
            ? (isUk
                ? "Хороша відповідь: ключова ідея розкрита правильно. Для вищого балу додайте більше деталей з еталонної відповіді."
                : "Good answer: the core idea is accurate. Add a bit more detail from the reference answer for a higher score.")
            : (isUk
                ? "Відповідь частково вірна, але бракує ключових технічних деталей та пояснення механізмів з еталонної відповіді."
                : "Partially accurate, but missing key technical details and mechanisms covered in the reference answer.");

        return new QuizEvaluationItemDto(item.Id, score, comment);
    }

    private static HashSet<string> Tokenize(string? text)
    {
        var set = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if (string.IsNullOrWhiteSpace(text))
        {
            return set;
        }
        var sb = new StringBuilder();
        foreach (var ch in text)
        {
            if (char.IsLetterOrDigit(ch))
            {
                sb.Append(char.ToLowerInvariant(ch));
            }
            else if (sb.Length > 0)
            {
                if (sb.Length >= 3)
                {
                    set.Add(sb.ToString());
                }
                sb.Clear();
            }
        }
        if (sb.Length >= 3)
        {
            set.Add(sb.ToString());
        }
        return set;
    }
}
