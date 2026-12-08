using System.Text;
using System.Text.RegularExpressions;
using DevDialogue.Api.Data;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;
using Xunit;
using Xunit.Abstractions;

namespace DevDialogue.Api.Tests;

/// <summary>
/// Writes every prompt the interviewer sends to the model during scripted interviews, so two
/// versions of the code can be compared with a plain diff. Off by default: set DD_PROMPT_DUMP
/// to the output file. Question texts, reference answers and the random tone are masked,
/// because they are picked at random.
/// </summary>
public class PromptSnapshot(ITestOutputHelper output)
{
    [Fact]
    public async Task Dump()
    {
        var path = Environment.GetEnvironmentVariable("DD_PROMPT_DUMP");
        if (string.IsNullOrWhiteSpace(path))
        {
            output.WriteLine("Skipped: set DD_PROMPT_DUMP to an output file.");
            return;
        }

        await File.WriteAllTextAsync(path, await RunAll(Collect), Encoding.UTF8);
        output.WriteLine($"Written to {path}");
    }

    /// <summary>Runs every scripted interview; <paramref name="collect"/> turns the requests of one into text.</summary>
    internal static async Task<string> RunAll(Func<InterviewTestHost, string, Task<string>> collect)
    {
        var sb = new StringBuilder();
        foreach (var language in new[] { "uk", "en" })
        {
            foreach (var adaptive in new[] { false, true })
            {
                sb.Append(await RunScript(language, adaptive, collect));
            }
            foreach (var level in new[] { "senior", "junior" })
            {
                sb.Append(await RunLevelScript(language, level, collect));
            }
        }
        return sb.ToString();
    }

    private static async Task<string> RunScript(string language, bool adaptive, Func<InterviewTestHost, string, Task<string>> collect)
    {
        using var host = new InterviewTestHost(technicalQuestions: 4);
        await UseOneReference(host, language == "uk");
        if (adaptive)
        {
            host.EnableAdaptiveProfile(known: ["React", "SQL"], unknown: ["Kafka"], level: "middle");
        }
        var uk = language == "uk";
        var id = (await host.Start("backend", "middle", language)).InterviewId;
        await host.Answer(id, uk ? "Я бекенд-розробник, два роки на C# і PostgreSQL." : "I'm a backend developer, two years with C# and PostgreSQL.");

        // 1: gibberish twice, then both buttons.
        await host.Answer(id, "asdfgh qwerty zxcvb");
        await host.Answer(id, "asdfgh qwerty zxcvb");
        await host.Act(id, "explain_answer");
        await host.Act(id, "explain_reference");
        await host.Act(id, "next_question");

        // 2: small talk, then "I don't know" (scored).
        await host.Answer(id, uk ? "привіт" : "hello");
        await host.Answer(id, uk ? "не знаю" : "i don't know");
        await host.Act(id, "next_question");
        await host.Act(id, "next_question");

        // 3: too short, then a wrong answer and its explanation.
        await host.Answer(id, uk ? "так" : "yes");
        host.Ollama.EvaluationVerdict = "wrong";
        host.Ollama.EvaluationScore = 5;
        await host.Answer(id, uk ? "Це щось про дизайн кнопок і кольори в інтерфейсі, як на мене." : "It is something about button design and colors in the interface, I think.");
        await host.Act(id, "explain_answer");
        await host.Act(id, "next_question");

        // 4: model calls it nonsense (retry), then a partial answer with both buttons, then the report.
        host.Ollama.EvaluationVerdict = "nonsense";
        await host.Answer(id, uk ? "Вчора дивився футбол, наші виграли два нуль, було круто." : "Yesterday I watched football, our team won two nil, it was great.");
        host.Ollama.EvaluationVerdict = "partial";
        host.Ollama.EvaluationScore = 55;
        await host.Answer(id, uk ? "Індекс прискорює пошук, але сповільнює запис, бо його треба оновлювати при кожній вставці." : "An index speeds up reads but slows down writes, because it must be updated on every insert.");
        await host.Act(id, "explain_answer");
        await host.Act(id, "explain_reference");
        await host.Complete(id);

        return await collect(host, $"{language} · adaptive={adaptive}");
    }

    /// <summary>The branches the main script misses: the other levels, camera data, a high and a low score
    /// explained, "I don't know" as a first reply and a long reply that comes back cut off.</summary>
    private static async Task<string> RunLevelScript(string language, string level, Func<InterviewTestHost, string, Task<string>> collect)
    {
        using var host = new InterviewTestHost(technicalQuestions: 3);
        await UseOneReference(host, language == "uk");
        var uk = language == "uk";
        var id = (await host.Start("frontend", level, language)).InterviewId;
        await host.Answer(id, uk ? "Я фронтенд-розробник, три роки на React." : "I'm a frontend developer, three years with React.");

        await host.Answer(id, uk ? "не знаю" : "i don't know");
        await host.Act(id, "next_question");
        var camera = new DevDialogue.Api.Models.Dtos.VisualContextDto(CameraActive: true, IncludeInScore: true,
            PersonPresent: false, LightingScore: 30, PostureScore: 60, Emotion: "neutral");
        host.Ollama.EvaluationVerdict = "solid";
        host.Ollama.EvaluationScore = 90;
        await host.Answer(id, uk
            ? "Хук виконує ефект після рендеру, а функція очищення прибирає підписки перед наступним запуском. " +
              "Масив залежностей каже, коли ефект запускати знову: порожній масив означає один раз після монтування. " +
              "Типова помилка — забути залежність, тоді ефект бачить старе значення стану. На проді ми так ловили витік підписок на сокет."
            : "The hook runs the effect after render, and the cleanup function removes subscriptions before the next run. " +
              "The dependency array says when to run the effect again: an empty array means once after mount. " +
              "A common mistake is a missing dependency, so the effect sees a stale state value. In production we caught a socket subscription leak like that.");
        await host.Act(id, "explain_answer");
        await host.Act(id, "next_question");

        host.Ollama.EvaluationVerdict = "vague";
        host.Ollama.EvaluationScore = 30;
        // The reaction asks a question, so it is asked for again without one.
        var reply = host.Ollama.Reply;
        host.Ollama.Reply = uk ? "А що робить масив залежностей?" : "What does the dependency array do?";
        host.Ollama.ReplyWhenAskedNoQuestion = reply;
        await host.Call<DevDialogue.Api.Models.Dtos.SendMessageResponseDto>(c => c.SendMessage(id,
            new DevDialogue.Api.Models.Dtos.SendMessageDto(uk
                ? "Ну, це щось про стан компонента, якось так воно працює."
                : "Well, it's something about component state, it kind of works like that.",
                null, camera)));
        host.Ollama.Reply = reply;
        await host.Act(id, "explain_answer");
        host.Ollama.BreakFirstLongReply = true;
        await host.Act(id, "explain_reference");
        await host.Complete(id);

        return await collect(host, $"{language} · level={level}");
    }

    /// <summary>Questions are picked at random and the score depends on the reference answer,
    /// so every question gets the same reference: then two runs send the same prompts.</summary>
    private static async Task UseOneReference(InterviewTestHost host, bool uk)
    {
        using var scope = host.Services.CreateScope();
        var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
        foreach (var q in await db.QuestionsBank.ToListAsync())
        {
            q.ExpectedAnswer = uk
                ? "Ефект запускається після рендеру; функція очищення прибирає підписки, а масив залежностей каже, коли запускати знову."
                : "The effect runs after render; the cleanup function removes subscriptions, and the dependency array says when to run it again.";
        }
        await db.SaveChangesAsync();
    }

    private static async Task<string> Collect(InterviewTestHost host, string title)
    {
        // Mask what is picked at random.
        List<(string Q, string A)> bank;
        using (var scope = host.Services.CreateScope())
        {
            bank = await scope.ServiceProvider.GetRequiredService<AppDbContext>().QuestionsBank
                .Select(q => new ValueTuple<string, string>(q.QuestionText, q.ExpectedAnswer)).ToListAsync();
        }
        string Mask(string text)
        {
            foreach (var (q, a) in bank.OrderByDescending(x => x.Q.Length))
            {
                if (!string.IsNullOrEmpty(a)) text = text.Replace(a, "<REFERENCE>");
                if (!string.IsNullOrEmpty(q)) text = text.Replace(q, "<QUESTION>");
            }
            // English questions are translated, so they are not in the bank; the report cuts them to 90 characters.
            text = Regex.Replace(text, @"^(Question|Питання)( \(\w+\))?: .*$", "$1$2: <QUESTION>", RegexOptions.Multiline);
            text = Regex.Replace(text, @"^(Reference|Еталон): .*$", "$1: <REFERENCE>", RegexOptions.Multiline);
            text = Regex.Replace(text, @"^(\d+)\) ""[^""]*"" ->", "$1) \"<QUESTION>\" ->", RegexOptions.Multiline);
            // How a reaction to a strong answer starts is picked at random too.
            text = Regex.Replace(text, @"(Якщо відповідь сильна|If the answer is strong): [^\n]*?(без питання|not a question)\.", "$1: <OPENING>.");
            text = Regex.Replace(text, @"(за формою «)[^»]*(»)|(in the form "")[^""]*("")", "$1$3<GAP>$2$4");
            // Only the tone itself is random; the attempt number and the previous replies stay.
            return Regex.Replace(text, @"^(Тон|Tone):[^\n]*?\((?:емоція|emotion)[^)]*\)\.", "$1: <TONE>.", RegexOptions.Multiline);
        }

        var sb = new StringBuilder();
        sb.AppendLine($"######## {title}");
        var n = 0;
        foreach (var (system, user) in host.Ollama.Requests)
        {
            sb.AppendLine($"=== request {++n}");
            sb.AppendLine("--- system");
            sb.AppendLine(Mask(system));
            sb.AppendLine("--- user");
            sb.AppendLine(Mask(user));
        }
        return sb.ToString();
    }
}
