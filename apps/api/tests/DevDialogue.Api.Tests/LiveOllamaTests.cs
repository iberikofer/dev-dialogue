using System.Text.RegularExpressions;
using Xunit.Abstractions;

namespace DevDialogue.Api.Tests;

/// <summary>
/// Runs a short interview against a real local Ollama (gemma4:e4b) and prints every reply.
/// Skipped unless DD_LIVE_OLLAMA=1, because it needs the model and takes minutes.
/// </summary>
public class LiveOllamaTests(ITestOutputHelper output)
{
    private static readonly string[] Farewells =
        ["до побачення", "дякую за співбесіду", "успіхів", "бувай", "goodbye", "good luck", "thank you for your time"];

    private static readonly string[] StockPhrases =
        ["чудове питання", "звісно!", "гарна відповідь", "давайте розглянемо", "great question", "great answer"];

    [Fact]
    public async Task LiveSession_SoundsHuman_AndEndsWithFinishButton()
    {
        if (Environment.GetEnvironmentVariable("DD_LIVE_OLLAMA") != "1")
        {
            output.WriteLine("Skipped: set DD_LIVE_OLLAMA=1 to run against a local Ollama.");
            return;
        }

        using var host = new InterviewTestHost(technicalQuestions: 3, liveOllamaUrl: "http://127.0.0.1:11434");
        var replies = new List<string>();

        var start = await host.Start();
        Log("greeting", start.FirstQuestion, replies);

        var afterIntro = await host.Answer(start.InterviewId,
            "Привіт, я Макс, рік пишу фронтенд на React і TypeScript, до цього робив верстку.");
        Log("intro reaction + Q1", afterIntro.Message, replies);
        var question = afterIntro.Message.Split("\n\n").Last();

        // Q1: a strong answer, then both explanations.
        var strong = await host.Answer(start.InterviewId, await host.ReferenceFor(question));
        Log($"strong answer ({strong.LastScore})", strong.Message, replies);
        Log("explain_answer", (await host.Act(start.InterviewId, "explain_answer")).Message, replies);
        Log("explain_reference", (await host.Act(start.InterviewId, "explain_reference")).Message, replies);

        // Q2: a weak answer.
        question = (await host.Act(start.InterviewId, "next_question")).Message;
        Log("Q2", question, replies);
        var weak = await host.Answer(start.InterviewId, "Ну це щось про React, точно не пам'ятаю.");
        Log($"weak answer ({weak.LastScore})", weak.Message, replies);
        if (!weak.AwaitingNextAction)
        {
            // The interviewer may ask once more; the second weak try must be scored.
            weak = await host.Answer(start.InterviewId, "Там є якісь етапи, але я їх не пам'ятаю.");
            Log($"weak answer, 2nd try ({weak.LastScore})", weak.Message, replies);
        }
        Assert.True(weak.AwaitingNextAction);

        // Q3: the last one, a wrong answer.
        question = (await host.Act(start.InterviewId, "next_question")).Message;
        Log("Q3", question, replies);
        var last = await host.Answer(start.InterviewId, "Це база даних для зберігання стилів CSS.");
        Log($"last answer ({last.LastScore})", last.Message, replies);
        if (!last.AwaitingNextAction)
        {
            last = await host.Answer(start.InterviewId, "Я думаю, що це база даних для стилів.");
            Log($"last answer, 2nd try ({last.LastScore})", last.Message, replies);
        }
        output.WriteLine("actions after last answer: " + string.Join(", ", last.SuggestedActions ?? []));

        var result = await host.Complete(start.InterviewId);
        output.WriteLine($"final score: {result.Score}; per question: {string.Join(", ", result.Feedback.QuestionScores.Select(q => q.Score))}");
        output.WriteLine("summary: " + result.Feedback.Summary);

        Assert.Contains("finish", last.SuggestedActions!);
        Assert.DoesNotContain("next_question", last.SuggestedActions!);
        Assert.True(strong.LastScore > weak.LastScore, $"strong {strong.LastScore} vs weak {weak.LastScore}");
        Assert.True(weak.LastScore <= 40, $"weak {weak.LastScore}");
        Assert.Equal(3, result.Feedback.QuestionScores.Count);
        foreach (var text in replies)
        {
            var low = text.ToLowerInvariant();
            Assert.DoesNotMatch(@"\*\*|^\s*[-•]|/100|\d+\s*%", text);
            Assert.DoesNotContain(Farewells, f => low.Contains(f));
            Assert.DoesNotContain(StockPhrases, p => low.Contains(p));
        }
    }

    /// <summary>
    /// Short honest introductions (no experience, a student, typos), then the interview from the user's report
    /// (frontend junior, controlled vs uncontrolled components) in uk and en. Writes a markdown log to DD_LIVE_OUT.
    /// Skipped unless DD_LIVE_INTROS=1.
    /// </summary>
    [Fact]
    public async Task LiveIntros_AndTheReportedInterview()
    {
        var outPath = Environment.GetEnvironmentVariable("DD_LIVE_OUT");
        if (Environment.GetEnvironmentVariable("DD_LIVE_INTROS") != "1" || string.IsNullOrWhiteSpace(outPath))
        {
            output.WriteLine("Skipped: set DD_LIVE_INTROS=1 and DD_LIVE_OUT to a markdown file.");
            return;
        }

        var log = new System.Text.StringBuilder("# Introductions and the reported interview\n");
        (string Lang, string Text)[] intros =
        [
            ("uk", "Доброго дня, досвіду не має, на веб дизайнера"),
            ("uk", "Студент"),
            ("uk", "я студент 3 курсу, вчу JS"),
            ("uk", "досвиду немаэ поки, вчуся сам по ютубу"),
            ("uk", "Привіт. Комерційного досвіду ще нема, робив пару лендингів для себе"),
            ("en", "Hi, no experience yet, I want to be a web designer"),
            ("en", "I'm a student"),
            ("en", "learnig JS rn, no job yet"),
        ];
        log.AppendLine("\n## Introductions\n");
        foreach (var (lang, text) in intros)
        {
            using var host = new InterviewTestHost(technicalQuestions: 1, liveOllamaUrl: "http://127.0.0.1:11434");
            var start = await host.Start("frontend", "junior", lang);
            var reply = await host.Answer(start.InterviewId, text);
            var accepted = reply.QuestionNumber == 1;
            log.AppendLine($"**{lang} · Кандидат:** {text}\n\n**Агент ({(accepted ? "прийняв" : "ПОВТОР")}):** {reply.Message.Split("\n\n")[0]}\n");
        }

        // The reported interview: the lifecycle question, then controlled vs uncontrolled, with the candidate's answers.
        // DD_LIVE_REPLAY_LANGS=uk and DD_LIVE_REPLAY_RUNS=1 make a short check; by default uk and en, twice each.
        var langs = (Environment.GetEnvironmentVariable("DD_LIVE_REPLAY_LANGS") ?? "uk,en").Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
        var runs = int.TryParse(Environment.GetEnvironmentVariable("DD_LIVE_REPLAY_RUNS"), out var r) && r > 0 ? r : 2;
        foreach (var lang in langs)
        {
            for (var run = 1; run <= runs; run++)
            {
                var uk = lang == "uk";
                using var host = new InterviewTestHost(technicalQuestions: 2, liveOllamaUrl: "http://127.0.0.1:11434");
                await OnlyFrontendQuestion(host, "lifecycle");
                log.AppendLine($"\n## The reported interview, {lang}, run {run}\n");
                var start = await host.Start("frontend", "junior", lang);
                var intro = uk ? "Доброго дня, досвіду не має, на веб дизайнера" : "Hi, no experience yet, I want to be a web designer";
                log.AppendLine($"**Кандидат:** {intro}\n");
                var afterIntro = await host.Answer(start.InterviewId, intro);
                log.AppendLine($"**Агент:** {afterIntro.Message}\n");

                var lifecycle = uk
                    ? "Компонент проходить монтування, оновлення і розмонтування. useEffect дозволяє виконувати побічні ефекти на кожному з цих етапів. Раніше в класових компонентах для цього використовували componentDidMount, componentDidUpdate, componentWillUnmount. У сучасному React один хук useEffect об'єднує всі ці можливості."
                    : "A component goes through mounting, updating and unmounting. useEffect lets you run side effects at each of these stages. Class components used componentDidMount, componentDidUpdate and componentWillUnmount for this. In modern React one useEffect hook combines all of these.";
                await AnswerAndExplain(host, start.InterviewId, lifecycle, log);

                await OnlyFrontendQuestion(host, "controlled");
                var next = await host.Act(start.InterviewId, "next_question");
                log.AppendLine($"**Агент:** {next.Message}\n");
                var controlled = uk
                    ? "Головна різниця в тому, хто зберігає та контролює дані форми: стан (state) самого компонента чи DOM-дерево браузера."
                    : "The main difference is who stores and controls the form data: the component's own state or the browser's DOM tree.";
                await AnswerAndExplain(host, start.InterviewId, controlled, log);
            }
        }

        await File.WriteAllTextAsync(outPath, log.ToString(), System.Text.Encoding.UTF8);
        output.WriteLine(log.ToString());
    }

    private static async Task AnswerAndExplain(InterviewTestHost host, Guid interviewId, string answer, System.Text.StringBuilder log)
    {
        log.AppendLine($"**Кандидат:** {answer}\n");
        var scored = await host.Answer(interviewId, answer);
        log.AppendLine($"**Агент [реакція, бал {scored.LastScore}]:** {scored.Message}\n");
        log.AppendLine($"**Агент [еталон]:** {(await host.Act(interviewId, "explain_reference")).Message}\n");
        log.AppendLine($"**Агент [чому такий бал]:** {(await host.Act(interviewId, "explain_answer")).Message}\n");
    }

    /// <summary>
    /// Leaves one frontend question active: "lifecycle" (component lifecycle and useEffect)
    /// or "controlled" (controlled vs uncontrolled components), in Ukrainian and in English.
    /// </summary>
    private static async Task OnlyFrontendQuestion(InterviewTestHost host, string which)
    {
        using var scope = Microsoft.Extensions.DependencyInjection.ServiceProviderServiceExtensions.CreateScope(host.Services);
        var db = Microsoft.Extensions.DependencyInjection.ServiceProviderServiceExtensions
            .GetRequiredService<DevDialogue.Api.Data.AppDbContext>(scope.ServiceProvider);
        // The seeded bank has Ukrainian questions only; English ones come from a built-in list at random.
        if (!db.QuestionsBank.Any(q => q.QuestionText.StartsWith("What is the difference between controlled")))
        {
            db.QuestionsBank.AddRange(
                new DevDialogue.Api.Models.Entities.QuestionBank
                {
                    Direction = "frontend",
                    Level = "junior",
                    Topic = "React Components & State",
                    QuestionText = "What is the difference between controlled and uncontrolled components in React forms?",
                    ExpectedAnswer = "Controlled components store value in React state updated via onChange; uncontrolled components keep value in the DOM accessed via ref."
                },
                new DevDialogue.Api.Models.Entities.QuestionBank
                {
                    Direction = "frontend",
                    Level = "junior",
                    Topic = "React Lifecycle & Hooks",
                    QuestionText = "Tell me about the React component lifecycle and how the useEffect hook relates to it.",
                    ExpectedAnswer = "The lifecycle covers mounting, updating and unmounting; useEffect runs side effects after render, reacts to its dependency array and returns a cleanup function that runs before the next effect and on unmount."
                });
            await db.SaveChangesAsync();
        }
        foreach (var q in db.QuestionsBank.Where(q => q.Direction == "frontend").ToList())
        {
            q.IsActive = which == "controlled"
                ? q.QuestionText.Contains("controlled", StringComparison.OrdinalIgnoreCase)
                : q.QuestionText.Contains("життєвий цикл", StringComparison.OrdinalIgnoreCase) || q.QuestionText.Contains("lifecycle", StringComparison.OrdinalIgnoreCase);
        }
        await db.SaveChangesAsync();
    }

    private void Log(string label, string text, List<string> replies)
    {
        replies.Add(text);
        var sentences = Regex.Matches(text, @"[.!?](\s|$)").Count;
        output.WriteLine($"--- {label} [{sentences} sentences]\n{text}");
    }
}
