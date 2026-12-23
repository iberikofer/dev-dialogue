using System.Net;
using System.Security.Claims;
using System.Text;
using System.Text.Json;
using DevDialogue.Api.Controllers;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Services.AI;
using Microsoft.AspNetCore.Http;
using Microsoft.AspNetCore.Mvc;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging.Abstractions;

namespace DevDialogue.Api.Tests;

/// <summary>
/// Answers Ollama chat calls without a model. Which answer it gives depends on the
/// system prompt: scoring, greeting, report summary or a plain reply.
/// </summary>
public sealed class FakeOllamaHandler : HttpMessageHandler
{
    public int EvaluationScore { get; set; } = 90;
    public string EvaluationVerdict { get; set; } = "solid";
    public string Reply { get; set; } = "Так, по суті правильно. Але я ще чекав почути про очищення ефекту.";
    /// <summary>Reply to the second request after a reply slipped into «ти»; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedForVy { get; set; }
    /// <summary>Reply to the second request after a reaction asked the candidate something; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedNoQuestion { get; set; }
    /// <summary>Reply to the second request after a reply reproached the candidate; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedNoReproach { get; set; }
    /// <summary>Reply to the second request after a reply quoted a dictated answer; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedNotToQuote { get; set; }
    /// <summary>Reply to the second request after a reaction called a 60+ answer wrong; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedNotWrong { get; set; }
    /// <summary>Reply to the second request after a reaction to a 70+ answer named nothing missing; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedForGap { get; set; }
    /// <summary>Reply to the second request after a reply kept silent about a missing example; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedForExample { get; set; }
    /// <summary>Raw JSON of the reply when only a code example is asked for; null means the same <see cref="Reply"/>.</summary>
    public string? CodeReply { get; set; }
    /// <summary>Reply to the second request after a reply came back cut off or with mixed letters; null means the same <see cref="Reply"/>.</summary>
    public string? ReplyWhenAskedAgain { get; set; }
    /// <summary>The raw JSON of the first ordinary reply, for example cut off by a straight quote; null means a normal one.</summary>
    public string? FirstRawReply { get; set; }
    /// <summary>The first long reply (reference, explanation) comes back cut off, as invalid JSON.</summary>
    public bool BreakFirstLongReply { get; set; }
    /// <summary>How long a long reply (reference, explanation) takes; the request may be cancelled meanwhile.</summary>
    public TimeSpan LongReplyDelay { get; set; } = TimeSpan.Zero;
    public List<string> SystemPrompts { get; } = new();
    /// <summary>Every request sent to the model: system prompt and user prompt.</summary>
    public List<(string System, string User)> Requests { get; } = new();

    protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
    {
        var body = await request.Content!.ReadAsStringAsync(cancellationToken);
        using var doc = JsonDocument.Parse(body);
        var system = doc.RootElement.GetProperty("messages")[0].GetProperty("content").GetString() ?? string.Empty;
        if (LongReplyDelay > TimeSpan.Zero && system.Contains("Абзаци розділяй", StringComparison.Ordinal))
        {
            await Task.Delay(LongReplyDelay, cancellationToken);
        }
        SystemPrompts.Add(system);
        Requests.Add((system, doc.RootElement.GetProperty("messages")[1].GetProperty("content").GetString() ?? string.Empty));

        string content;
        if (system.Contains("{\"verdict\"", StringComparison.Ordinal))
        {
            var s = EvaluationScore;
            content = JsonSerializer.Serialize(new { verdict = EvaluationVerdict, accuracy = s, completeness = s, terminology = s, clarity = s });
        }
        else if (system.Contains("\"summary\"", StringComparison.Ordinal))
        {
            content = JsonSerializer.Serialize(new { summary = "Загалом впевнено, але є прогалини в деталях." });
        }
        else if (IsGreeting(system))
        {
            // The model greets on its own although the code says the greeting; the code drops it.
            content = JsonSerializer.Serialize(new
            {
                reply = system.Contains("Це початок розмови", StringComparison.Ordinal)
                    ? "Добрий день, я Владислав. Розкажіть коротко про себе і свій стек?"
                    : "Hi there, I'm Vladyslav. Tell me briefly about yourself and your stack?"
            });
        }
        else if (BreakFirstLongReply && (system.Contains("Абзаци розділяй", StringComparison.Ordinal)
                                         || system.Contains("Separate paragraphs", StringComparison.Ordinal)))
        {
            BreakFirstLongReply = false;
            content = "{\"reply\":\"Ви згадали cleanup. Але коли ви кажете про масив";
        }
        else if (ReplyWhenAskedNoReproach != null && (system.Contains("напиши заново без докорів", StringComparison.Ordinal)
                                                      || system.Contains("write it again without reproach", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedNoReproach, emotion = "thinking" });
        }
        else if (ReplyWhenAskedNotToQuote != null && (system.Contains("не цитуючи і не повторюючи слів кандидата", StringComparison.Ordinal)
                                                      || system.Contains("without quoting or repeating the candidate's words", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedNotToQuote, emotion = "thinking" });
        }
        else if (ReplyWhenAskedNotWrong != null && (system.Contains("вірне у відповіді не заперечуй", StringComparison.Ordinal)
                                                    || system.Contains("don't deny what is true in the answer", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedNotWrong, emotion = "thinking" });
        }
        else if (CodeReply != null && (system.Contains("Дай тільки короткий приклад коду", StringComparison.Ordinal)
                                       || system.Contains("Give only a short code example", StringComparison.Ordinal)))
        {
            content = CodeReply;
        }
        else if (ReplyWhenAskedForExample != null && (system.Contains("у відповіді кандидата прикладу немає", StringComparison.Ordinal)
                                                      || system.Contains("the candidate's answer has no example", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedForExample, emotion = "thinking" });
        }
        else if (ReplyWhenAskedForGap != null && (system.Contains("Напиши заново і скажи, чого бракує", StringComparison.Ordinal)
                                                  || system.Contains("Write it again and say what is missing", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedForGap, emotion = "thinking" });
        }
        else if (ReplyWhenAskedAgain != null && (system.Contains("Цитати бери тільки в лапки «»", StringComparison.Ordinal)
                                                 || system.Contains("змішано кирилицю й латиницю", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedAgain, emotion = "thinking" });
        }
        else if (ReplyWhenAskedNoQuestion != null && (system.Contains("Напиши заново без жодного питання", StringComparison.Ordinal)
                                                      || system.Contains("Write it again with no question", StringComparison.Ordinal)))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedNoQuestion, emotion = "thinking" });
        }
        else if (ReplyWhenAskedForVy != null && system.Contains("Напиши заново тільки на «ви»", StringComparison.Ordinal))
        {
            content = JsonSerializer.Serialize(new { reply = ReplyWhenAskedForVy, emotion = "thinking" });
        }
        else if (FirstRawReply != null && !IsGreeting(system))
        {
            content = FirstRawReply;
            FirstRawReply = null;
        }
        else
        {
            content = JsonSerializer.Serialize(new { reply = Reply, emotion = "thinking" });
        }

        var envelope = JsonSerializer.Serialize(new { message = new { role = "assistant", content } });
        return new HttpResponseMessage(HttpStatusCode.OK)
        {
            Content = new StringContent(envelope, Encoding.UTF8, "application/json")
        };
    }

    private static bool IsGreeting(string system)
        => system.Contains("Це початок розмови", StringComparison.Ordinal)
           || system.Contains("This is the start of the conversation", StringComparison.Ordinal);
}

/// <summary>Interview API with an in-memory database and a fake Ollama.</summary>
public sealed class InterviewTestHost : IDisposable
{
    public FakeOllamaHandler Ollama { get; } = new();
    public Guid UserId { get; } = Guid.NewGuid();
    public UserProfileService Profile { get; }
    public IServiceProvider Services { get; }

    private readonly string _profilePath;
    private readonly IConfiguration _config;
    private readonly OllamaAiService _ai;
    private readonly IAiService _service;

    /// <param name="liveOllamaUrl">Talk to a real Ollama at this address instead of the fake one.</param>
    /// <param name="liveClient">A new HttpClient for the real Ollama (for example with a time limit per request); the service sets its address, so it cannot be shared.</param>
    /// <param name="longReplyTimeoutSeconds">Time limit for a long reply (the service's default is 180 s).</param>
    /// <param name="mock">Run the offline demo mode (no model, the harness's templates) through the same router as the API.</param>
    public InterviewTestHost(int technicalQuestions = 5, string? liveOllamaUrl = null, HttpClient? liveClient = null,
        double? longReplyTimeoutSeconds = null, double? replyTimeoutSeconds = null, bool mock = false)
    {
        _config = new ConfigurationBuilder()
            .AddInMemoryCollection(new Dictionary<string, string?>
            {
                ["AI:Provider"] = mock ? "Mock" : "Ollama",
                ["AI:OllamaUrl"] = liveOllamaUrl ?? "http://fake-ollama",
                ["AI:OllamaModel"] = liveOllamaUrl == null ? "fake" : "gemma4:e4b",
                ["Interview:TechnicalQuestions"] = technicalQuestions.ToString(),
                ["AI:LongReplyTimeoutSeconds"] = longReplyTimeoutSeconds?.ToString(System.Globalization.CultureInfo.InvariantCulture),
                ["AI:ReplyTimeoutSeconds"] = replyTimeoutSeconds?.ToString(System.Globalization.CultureInfo.InvariantCulture)
            })
            .Build();

        var dbName = "interviews-" + Guid.NewGuid();
        var services = new ServiceCollection();
        services.AddDbContext<AppDbContext>(o => o.UseInMemoryDatabase(dbName));
        Services = services.BuildServiceProvider();

        using (var scope = Services.CreateScope())
        {
            var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
            db.QuestionsBank.AddRange(QuestionBankSelector.BuildDefaultSeedQuestions());
            db.SaveChanges();
        }

        var mode = new AiRuntimeModeState(_config);
        _profilePath = Path.Combine(Path.GetTempPath(), $"dd-profile-{Guid.NewGuid()}.json");
        Profile = new UserProfileService(mode, _config, NullLogger<UserProfileService>.Instance, _profilePath);
        _ai = new OllamaAiService(
            liveOllamaUrl == null ? new HttpClient(Ollama) : liveClient ?? new HttpClient(),
            _config,
            Services.GetRequiredService<IServiceScopeFactory>(),
            NullLogger<OllamaAiService>.Instance,
            mode,
            Profile);
        _service = new RuntimeAiServiceRouter(_ai);
        if (liveClient != null)
        {
            // The service sets a 60 s limit on its client; the given client has its own limit per request and a retry.
            liveClient.Timeout = Timeout.InfiniteTimeSpan;
        }
    }

    public void EnableAdaptiveProfile(List<string> known, List<string> unknown, string level = "junior")
    {
        Profile.SaveManualProfile(new DevDialogue.Api.Services.AI.UserProfileDto(
            HasProfile: true, AdaptiveMode: false, RawParagraph: "test", TargetRole: "Frontend Developer",
            Direction: "frontend", Level: level, KnownSkills: known, UnknownSkills: unknown,
            ExperienceSummary: "1 year", EditedSummary: "test", UpdatedAtUtc: string.Empty));
        Profile.SetAdaptiveMode(true);
    }

    /// <summary>Runs an action against a fresh controller and database context, like one HTTP request.</summary>
    public async Task<T> Call<T>(Func<InterviewsController, Task<ActionResult<T>>> action)
    {
        using var scope = Services.CreateScope();
        var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
        var controller = new InterviewsController(
            db, _service, null, null, _config,
            NullLogger<InterviewsController>.Instance, Profile)
        {
            ControllerContext = new ControllerContext
            {
                HttpContext = new DefaultHttpContext
                {
                    User = new ClaimsPrincipal(new ClaimsIdentity(
                        [new Claim(ClaimTypes.NameIdentifier, UserId.ToString()), new Claim(ClaimTypes.Email, "test@example.com")],
                        "test"))
                }
            }
        };

        var result = await action(controller);
        var value = result.Value ?? (T?)(result.Result as ObjectResult)?.Value;
        Assert.NotNull(value);
        return value!;
    }

    public Task<CreateInterviewResponseDto> Start(string direction = "frontend", string level = "junior", string language = "uk")
        => Call<CreateInterviewResponseDto>(c => c.CreateInterview(new CreateInterviewDto(direction, level, language)));

    public Task<SendMessageResponseDto> Answer(Guid id, string text)
        => Call<SendMessageResponseDto>(c => c.SendMessage(id, new SendMessageDto(text)));

    public Task<SendMessageResponseDto> AnswerByVoice(Guid id, string text)
        => Call<SendMessageResponseDto>(c => c.SendMessage(id, new SendMessageDto(text, Voice: true)));

    public Task<SendMessageResponseDto> Act(Guid id, string action)
        => Call<SendMessageResponseDto>(c => c.SendMessage(id, new SendMessageDto(action, action)));

    public Task<InterviewDetailDto> Detail(Guid id)
        => Call<InterviewDetailDto>(c => c.GetInterview(id));

    public Task<CompleteInterviewResponseDto> Complete(Guid id)
        => Call<CompleteInterviewResponseDto>(c => c.CompleteInterview(id));

    public Task<DashboardStatsDto> Stats()
        => Call<DashboardStatsDto>(c => c.GetStats());

    /// <summary>Reference answer of a question from the seeded bank, used as a strong answer.</summary>
    public async Task<string> ReferenceFor(string questionText)
    {
        using var scope = Services.CreateScope();
        var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
        var row = await db.QuestionsBank.FirstOrDefaultAsync(q => questionText.Contains(q.QuestionText));
        return row?.ExpectedAnswer ?? "Детальна відповідь з механізмом, прикладом і компромісами для цього питання.";
    }

    public async Task<string?> LevelOf(string questionText)
    {
        using var scope = Services.CreateScope();
        var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
        var row = await db.QuestionsBank.FirstOrDefaultAsync(q => questionText.Contains(q.QuestionText));
        return row?.Level;
    }

    public void Dispose()
    {
        if (File.Exists(_profilePath))
        {
            File.Delete(_profilePath);
        }
    }
}
