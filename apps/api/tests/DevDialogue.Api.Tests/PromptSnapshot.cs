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
/// to the output file. Question texts, reference answers and the random tone line are masked,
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

        var sb = new StringBuilder();
        foreach (var language in new[] { "uk", "en" })
        {
            foreach (var adaptive in new[] { false, true })
            {
                sb.Append(await RunScript(language, adaptive));
            }
        }
        await File.WriteAllTextAsync(path, sb.ToString(), Encoding.UTF8);
        output.WriteLine($"Written to {path}");
    }

    private static async Task<string> RunScript(string language, bool adaptive)
    {
        using var host = new InterviewTestHost(technicalQuestions: 4);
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
            return Regex.Replace(text, @"^(Тон|Tone):.*$", "$1: <TONE>", RegexOptions.Multiline);
        }

        var sb = new StringBuilder();
        sb.AppendLine($"######## {language} · adaptive={adaptive}");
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
