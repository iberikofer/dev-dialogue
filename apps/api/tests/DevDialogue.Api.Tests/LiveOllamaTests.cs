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

    private void Log(string label, string text, List<string> replies)
    {
        replies.Add(text);
        var sentences = Regex.Matches(text, @"[.!?](\s|$)").Count;
        output.WriteLine($"--- {label} [{sentences} sentences]\n{text}");
    }
}
