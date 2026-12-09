using DevDialogue.Api.Services.AI;

namespace DevDialogue.Api.Tests;

public class QuestionBankTests
{
    private const string Intro = "Привіт, я Олег, junior frontend-розробник, рік працюю з React і TypeScript.";

    [Fact]
    public void Catalog_HasFifteenQuestionsPerLevel_InBothLanguages_WithoutRepeats()
    {
        Assert.True(QuestionCatalog.Covers("frontend"));
        foreach (var direction in QuestionCatalog.Questions.Select(q => q.Direction).Distinct())
        {
            var questions = QuestionCatalog.Questions.Where(q => q.Direction == direction).ToList();
            foreach (var level in new[] { "junior", "middle", "senior" })
            {
                Assert.True(questions.Count(q => q.Level == level) >= 15, $"{direction}/{level}");
            }
            foreach (var q in questions)
            {
                Assert.True(QuestionBankSelector.IsInLanguage(q.UkQuestion, true), q.UkQuestion);
                Assert.True(QuestionBankSelector.IsInLanguage(q.EnQuestion, false), q.EnQuestion);
                Assert.False(string.IsNullOrWhiteSpace(q.UkAnswer) || string.IsNullOrWhiteSpace(q.EnAnswer), q.EnQuestion);
            }
            Assert.Equal(questions.Count, questions.Select(q => q.UkQuestion).Distinct().Count());
            Assert.Equal(questions.Count, questions.Select(q => q.EnQuestion).Distinct().Count());
        }
    }

    [Fact]
    public void Seed_HasEveryCatalogQuestionOnceInEachLanguage()
    {
        var seed = QuestionBankSelector.BuildDefaultSeedQuestions();
        var texts = seed.Select(q => q.QuestionText).ToList();
        Assert.Equal(texts.Count, texts.Distinct().Count());
        foreach (var q in QuestionCatalog.Questions)
        {
            Assert.Contains(q.UkQuestion, texts);
            Assert.Contains(q.EnQuestion, texts);
        }
    }

    [Theory]
    [InlineData("uk")]
    [InlineData("en")]
    public async Task ThreeInterviewsInARow_ForOneUser_DoNotRepeatQuestions(string language)
    {
        using var host = new InterviewTestHost(technicalQuestions: 5);
        var asked = new List<string>();
        for (var i = 0; i < 3; i++)
        {
            asked.AddRange(await RunInterview(host, "junior", language));
        }

        Assert.Equal(15, asked.Count);
        Assert.Equal(asked.Count, asked.Distinct().Count());
    }

    [Fact]
    public async Task OneInterview_CoversDifferentTopics()
    {
        using var host = new InterviewTestHost(technicalQuestions: 5);
        var asked = await RunInterview(host, "middle", "uk");

        var topics = asked.Select(q => QuestionCatalog.Questions.Single(c => c.UkQuestion == q).Topic).ToList();
        Assert.Equal(topics.Count, topics.Distinct().Count());
    }

    [Fact]
    public async Task JuniorAndSenior_GetQuestionsOfTheirOwnLevel()
    {
        using var host = new InterviewTestHost(technicalQuestions: 5);
        var junior = await RunInterview(host, "junior", "uk");
        var senior = await RunInterview(host, "senior", "uk");

        Assert.All(junior, q => Assert.Equal("junior", QuestionCatalog.Questions.Single(c => c.UkQuestion == q).Level));
        Assert.All(senior, q => Assert.Equal("senior", QuestionCatalog.Questions.Single(c => c.UkQuestion == q).Level));
        Assert.Empty(junior.Intersect(senior));
    }

    [Fact]
    public async Task WhenTheLevelIsUsedUp_RecentQuestionsComeBackRatherThanNone()
    {
        // 4 interviews x 5 questions > 15 junior questions: the fourth still gets junior questions.
        using var host = new InterviewTestHost(technicalQuestions: 5);
        for (var i = 0; i < 3; i++)
        {
            await RunInterview(host, "junior", "uk");
        }
        var fourth = await RunInterview(host, "junior", "uk");

        Assert.Equal(5, fourth.Count);
        Assert.All(fourth, q => Assert.Equal("junior", QuestionCatalog.Questions.Single(c => c.UkQuestion == q).Level));
    }

    [Theory]
    [InlineData("backend", "uk")]
    [InlineData("backend", "en")]
    [InlineData("devops", "uk")]
    [InlineData("devops", "en")]
    [InlineData("qa", "uk")]
    [InlineData("qa", "en")]
    [InlineData("pm", "uk")]
    [InlineData("pm", "en")]
    public async Task DirectionsWithTheOldQuestions_StillFillAFiveQuestionInterview(string direction, string language)
    {
        Assert.False(QuestionCatalog.Covers(direction));
        using var host = new InterviewTestHost(technicalQuestions: 5);
        var start = await host.Start(direction, "junior", language);
        var reply = await host.Answer(start.InterviewId, language == "uk" ? "Привіт, я Олег, рік досвіду." : "Hi, I'm Oleh, one year of experience.");
        var asked = new List<string>();
        for (var i = 0; i < 5; i++)
        {
            var question = reply.Message.Split("\n\n").Last();
            Assert.False(string.IsNullOrWhiteSpace(question));
            asked.Add(question);
            var answered = await host.Answer(start.InterviewId, language == "uk" ? "Я не знаю." : "I don't know.");
            Assert.Equal(i + 1, answered.AnsweredQuestions);
            if (i < 4)
            {
                reply = await host.Act(start.InterviewId, InterviewHarness.Actions.NextQuestion);
            }
        }

        Assert.Equal(5, asked.Distinct().Count());
        var report = await host.Complete(start.InterviewId);
        Assert.Equal(5, report.Feedback.QuestionScores.Count);
    }

    /// <summary>Runs one interview through all its questions and returns the questions asked.</summary>
    private static async Task<List<string>> RunInterview(InterviewTestHost host, string level, string language)
    {
        var start = await host.Start("frontend", level, language);
        var intro = language == "uk" ? Intro : "Hi, I'm Oleh, a junior frontend developer, one year with React and TypeScript.";
        var reply = await host.Answer(start.InterviewId, intro);
        var asked = new List<string>();
        for (var i = 0; i < 5; i++)
        {
            asked.Add(BankQuestionIn(reply.Message, language));
            await host.Answer(start.InterviewId, language == "uk" ? "Я не знаю." : "I don't know.");
            if (i < 4)
            {
                reply = await host.Act(start.InterviewId, InterviewHarness.Actions.NextQuestion);
            }
        }
        await host.Complete(start.InterviewId);
        return asked;
    }

    private static string BankQuestionIn(string message, string language)
        => QuestionCatalog.Questions
            .Select(q => q.Question(language == "uk"))
            .Single(q => message.Contains(q, StringComparison.Ordinal));
}
