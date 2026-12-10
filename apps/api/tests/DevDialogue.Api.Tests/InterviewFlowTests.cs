using DevDialogue.Api.Services.AI;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Entities;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;

namespace DevDialogue.Api.Tests;

public class InterviewFlowTests
{
    private const string Intro = "Я фронтенд-розробник, рік працюю з React і TypeScript, шукаю позицію джуніора.";

    /// <summary>Intro, then answers every question with its reference answer until the finish button shows up.</summary>
    private static async Task<(Guid Id, List<string> Questions, List<SendMessageResponseDtoView> Replies)> RunFullSession(
        InterviewTestHost host, int total = 5, string language = "uk")
    {
        var start = await host.Start(language: language);
        var questions = new List<string>();
        var replies = new List<SendMessageResponseDtoView>();

        var afterIntro = await host.Answer(start.InterviewId, Intro);
        var question = afterIntro.Message.Split("\n\n").Last();
        questions.Add(question);

        for (var i = 0; i < total; i++)
        {
            var evaluation = await host.Answer(start.InterviewId, await host.ReferenceFor(question));
            replies.Add(new(evaluation.Message, evaluation.SuggestedActions ?? [], evaluation.QuestionNumber, evaluation.AnsweredQuestions));
            if (i < total - 1)
            {
                var next = await host.Act(start.InterviewId, "next_question");
                question = next.Message;
                questions.Add(question);
            }
        }
        return (start.InterviewId, questions, replies);
    }

    public sealed record SendMessageResponseDtoView(string Message, List<string> Actions, int? QuestionNumber, int? Answered);

    [Fact]
    public async Task Start_GreetsAndAsksAboutTheCandidate()
    {
        using var host = new InterviewTestHost();

        var start = await host.Start();

        Assert.Equal(5, start.TotalQuestions);
        Assert.Contains("?", start.FirstQuestion);
        var detail = await host.Detail(start.InterviewId);
        Assert.Equal(0, detail.QuestionNumber);
        Assert.Equal(0, detail.QuestionCount);
    }

    [Theory]
    [InlineData("uk", "Владислав")]
    [InlineData("en", "Vladyslav")]
    public async Task Start_GreetsDifferently_InTheNextInterviews(string language, string name)
    {
        using var host = new InterviewTestHost();
        var prompts = PromptLibrary.Load(Microsoft.Extensions.Logging.Abstractions.NullLogger.Instance);
        var greetings = prompts.Text("greeting", $"{language} greetings").Split('\n');

        var firsts = new List<string>();
        for (var i = 0; i <= greetings.Length; i++)
        {
            firsts.Add((await host.Start(language: language)).FirstQuestion);
        }

        // The model's own greeting is gone: the name comes once, in the greeting the code picked.
        Assert.All(firsts, f => Assert.Single(System.Text.RegularExpressions.Regex.Matches(f, name)));
        var used = firsts.Select(f => InterviewHarness.GreetingOf(f, greetings)).ToList();
        Assert.DoesNotContain(null, used);
        Assert.Equal(greetings.Length, used.Take(greetings.Length).Distinct().Count());
        Assert.NotEqual(used[^2], used[^1]);
        Assert.All(firsts, f => Assert.EndsWith("?", f));
    }

    [Fact]
    public async Task Intro_IsNotScored_AndLeadsStraightToTheFirstQuestion()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();

        var reply = await host.Answer(start.InterviewId, Intro);

        Assert.Null(reply.LastScore);
        Assert.False(reply.AwaitingNextAction);
        Assert.Equal(1, reply.QuestionNumber);
        Assert.Equal(0, reply.AnsweredQuestions);
        Assert.Contains("\n\n", reply.Message); // short reaction, then the question
    }

    [Theory]
    [InlineData("Доброго дня, досвіду не має, на веб дизайнера")]
    [InlineData("Студент")]
    [InlineData("я студент, вчу JS")]
    [InlineData("досвиду немаэ поки, вчуся сам")]
    [InlineData("Hi, no experience yet, I'm a student")]
    public async Task Intro_AShortHonestAnswer_IsAccepted(string intro)
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();

        var reply = await host.Answer(start.InterviewId, intro);

        Assert.Equal(1, reply.QuestionNumber);
        Assert.Contains("\n\n", reply.Message);
    }

    [Theory]
    [InlineData("ок")]
    [InlineData("привіт")]
    [InlineData("йцукенгшщ")]
    [InlineData("..")]
    public async Task Intro_JunkOrNothing_IsAskedForAgain(string intro)
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();

        var reply = await host.Answer(start.InterviewId, intro);

        Assert.NotEqual(1, reply.QuestionNumber);
        Assert.DoesNotContain("\n\n", reply.Message);
    }

    [Theory]
    [InlineData("Ви згадали «HTML, CSS і JavaScript». Тоді перейдемо до технічних питань.")]
    [InlineData("Це гарна база для старту. Тоді перейдемо до технічних питань.")]
    public async Task IntroReaction_WithQuotesOrGrading_IsReplacedByATemplate(string modelReply)
    {
        using var host = new InterviewTestHost();
        host.Ollama.Reply = modelReply;
        var start = await host.Start();

        var reply = await host.Answer(start.InterviewId, Intro);

        Assert.StartsWith("Зрозумів, дякую. Тоді перейдемо до технічних питань.", reply.Message);
    }

    [Fact]
    public async Task ReplyWithAReproach_IsAskedForAgainWithoutOne()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 74;
        host.Ollama.Reply = "Ви заплуталися з масивом залежностей. Про cleanup не сказано, а він прибирає підписки.";
        host.Ollama.ReplyWhenAskedNoReproach = "Про cleanup не сказано, а він прибирає підписки.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var reply = await host.Answer(start.InterviewId,
            "useEffect синхронізує компонент із зовнішніми системами, наприклад підписується на події.");

        Assert.Equal("Про cleanup не сказано, а він прибирає підписки.", reply.Message);
    }

    [Fact]
    public async Task ReactionCutOffByAStraightQuote_IsAskedForAgain_NotReplacedByAStockPhrase()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 63;
        host.Ollama.ReplyWhenAskedAgain = "Про те, як прочитати значення uncontrolled поля через ref, не сказано.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        host.Ollama.FirstRawReply = "{\"reply\":\"Ви зазначили, що це \"";

        var reply = await host.Answer(start.InterviewId,
            "Головна різниця в тому, хто зберігає дані форми: стан компонента чи DOM.");

        Assert.Equal("Про те, як прочитати значення uncontrolled поля через ref, не сказано.", reply.Message);
    }

    [Fact]
    public async Task ReactionThatCallsAGoodAnswerWrong_IsAskedForAgain()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 74;
        host.Ollama.Reply = "Ви зазначили, що useEffect спрацьовує на кожному етапі, а це не зовсім так. Він реагує на масив залежностей.";
        host.Ollama.ReplyWhenAskedNotWrong = "Не вистачило масиву залежностей і функції очищення, а від них залежить, коли спрацює ефект.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var reply = await host.Answer(start.InterviewId,
            "useEffect дозволяє виконувати побічні ефекти на кожному етапі життєвого циклу.");

        Assert.Equal("Не вистачило масиву залежностей і функції очищення, а від них залежить, коли спрацює ефект.", reply.Message);
    }

    [Fact]
    public async Task ReactionToA70PlusAnswer_ThatOnlyRetellsAFact_IsAskedToNameTheGap()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 72;
        host.Ollama.Reply = "Значення у controlled компоненті керує React state і оновлюється через onChange.";
        host.Ollama.ReplyWhenAskedForGap = "Пропущено, як прочитати значення uncontrolled поля через ref, а без цього форму не відправити.";
        var reply = await AnswerTheFirstQuestionWithItsReference(host);

        Assert.True(reply.LastScore >= 70, $"score {reply.LastScore}");
        Assert.Equal("Пропущено, як прочитати значення uncontrolled поля через ref, а без цього форму не відправити.", reply.Message);
    }

    [Theory]
    [InlineData(true)]
    [InlineData(false)]
    public async Task OnlyADictatedAnswer_TellsTheEvaluatorThatTermsMayBeGarbled(bool voice)
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        const string answer = "Життєвий цикл у ракет: монтування, оновлення, розмонтування. Юз-ефект запускає код після рендеру.";

        if (voice) await host.AnswerByVoice(start.InterviewId, answer);
        else await host.Answer(start.InterviewId, answer);

        Assert.Equal(voice, host.Ollama.Requests.Any(r => r.System.Contains("Відповідь продиктована голосом")));
    }

    [Fact]
    public async Task DictatedAnswer_IsNotScoredBelowTheModelForWordsThatMissTheReference()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 85;
        host.Ollama.EvaluationVerdict = "solid";
        var start = await host.Start();
        var question = (await host.Answer(start.InterviewId, Intro)).Message.Split("\n\n").Last();
        // A few words of the reference, then the rest in the candidate's own words with garbled terms:
        // little overlap with the reference, as in a dictated answer.
        var opening = string.Join(' ', (await host.ReferenceFor(question)).Split(' ').Take(4));
        var answer = opening + " Спочатку в ракет створюється стан, потім при зміні даних інтерфейс оновлюється сам, "
            + "а коли елемент зникає, юз-ефект прибирає підписки. Тому що так простіше підтримувати код, наприклад у великому застосунку.";

        var reply = await host.AnswerByVoice(start.InterviewId, answer);

        // Words that miss the reference would pull a typed answer below the model; a dictated one keeps the model's 85.
        Assert.True(reply.LastScore >= 85, $"dictated {reply.LastScore}");
    }

    [Fact]
    public async Task ReactionSayingNothingIsMissing_Below85_IsAskedToNameTheGap()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 78;
        host.Ollama.EvaluationVerdict = "partial";
        host.Ollama.Reply = "Згоден. По суті тут додати нічого.";
        host.Ollama.ReplyWhenAskedForGap = "Бракує функції очищення: без неї підписка лишиться після розмонтування.";
        var reply = await AnswerTheFirstQuestionWithItsReference(host);

        Assert.InRange(reply.LastScore ?? 0, 70, 84);
        Assert.Equal("Бракує функції очищення: без неї підписка лишиться після розмонтування.", reply.Message);
    }

    [Theory]
    [InlineData(72, "Бракує функції очищення: без неї підписка лишиться після розмонтування.")]
    [InlineData(90, "Згоден. По суті тут додати нічого.")]
    [InlineData(30, "Значення у controlled компоненті керує React state.")]
    public async Task ReactionThatNamesTheGap_OrIsBelow70_IsNotAskedAgain(int score, string reaction)
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = score;
        host.Ollama.EvaluationVerdict = score >= 80 ? "solid" : "partial";
        host.Ollama.Reply = reaction;
        host.Ollama.ReplyWhenAskedForGap = "Інша відповідь.";

        var reply = await AnswerTheFirstQuestionWithItsReference(host);

        Assert.Equal(score >= 70, reply.LastScore >= 70);
        Assert.Equal(reaction, reply.Message);
    }

    private static readonly string LongAnswer =
        "Замикання — це функція, яка запам'ятовує своє лексичне оточення і бачить змінні зовнішньої функції.\n\n"
        + string.Join(" ", Enumerable.Range(1, 12).Select(n =>
            $"Наприклад, лічильник номер {n} тримає приватну змінну count, і кожен виклик збільшує її на один."));

    [Fact]
    public async Task LongAnswer_ReachesTheReportWhole()
    {
        using var host = new InterviewTestHost();
        var id = await StartOnTheClosureQuestion(host);
        await host.Answer(id, LongAnswer);

        var done = await host.Complete(id);

        Assert.True(LongAnswer.Length > 500);
        Assert.Equal(LongAnswer, Assert.Single(done.Feedback.QuestionScores).UserAnswer);
        var opened = await host.Call<InterviewDetailDto>(c => c.GetInterview(id));
        Assert.Equal(LongAnswer, Assert.Single(opened.Feedback!.QuestionScores).UserAnswer);
    }

    private static InterviewFeedbackDto FeedbackWithScores(params int[] scores) => new(
        "", 0, [], [], [], scores.Select((s, i) => new QuestionScoreDto(
            $"Питання {i}: чим відрізняються контрольовані й неконтрольовані поля і що обрати для великої форми з валідацією?",
            s, "", 129, "відповідь")).ToList(), 129);

    [Fact]
    public void Report_CallsStrongOnlyFrom75_AndListsAsGapsOnlyBelow70()
    {
        var report = OllamaAiService.RefreshFacts(FeedbackWithScores(75, 74, 70, 69), isUk: true);

        Assert.Contains("75/100", Assert.Single(report.Strengths));
        Assert.Contains("69/100", Assert.Single(report.Weaknesses));
        Assert.EndsWith("для великої форми з валідацією?»", report.Strengths[0]);
        Assert.Contains("за 2 хв 9 с", report.Strengths[0]);
        Assert.Contains("2 хв 9 с", report.TimingAnalysis);
    }

    [Fact]
    public async Task TimesFromTheDatabase_AreMarkedAsUtc()
    {
        // SQLite keeps no time zone; without the mark the app took UTC for local time.
        await using var connection = new Microsoft.Data.Sqlite.SqliteConnection("DataSource=:memory:");
        await connection.OpenAsync();
        var options = new DbContextOptionsBuilder<AppDbContext>().UseSqlite(connection).Options;
        var created = new DateTime(2026, 12, 10, 6, 1, 0, DateTimeKind.Utc);
        await using (var db = new AppDbContext(options))
        {
            await db.Database.EnsureCreatedAsync();
            var user = new User { Email = "a@b.c" };
            db.Add(user);
            db.Add(new Interview { UserId = user.Id, CreatedAt = created });
            await db.SaveChangesAsync();
        }

        await using var read = new AppDbContext(options);
        var stored = await read.Interviews.Select(i => i.CreatedAt).SingleAsync();

        Assert.Equal("\"2026-12-10T06:01:00Z\"", System.Text.Json.JsonSerializer.Serialize(stored));
    }

    [Fact]
    public async Task OldReportWithACutAnswer_GetsTheWholeAnswerFromTheTranscript()
    {
        using var host = new InterviewTestHost();
        var id = await StartOnTheClosureQuestion(host);
        await host.Answer(id, LongAnswer);
        var done = await host.Complete(id);
        // What a report stored before: one line of the first 180 characters.
        var cut = LongAnswer.Replace("\n\n", " ")[..180] + "...";
        using (var scope = host.Services.CreateScope())
        {
            var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
            var row = await db.Interviews.FirstAsync(i => i.Id == id);
            row.Feedback = System.Text.Json.JsonSerializer.Serialize(done.Feedback with
            {
                QuestionScores = [done.Feedback.QuestionScores[0] with { UserAnswer = cut }]
            });
            await db.SaveChangesAsync();
        }

        var opened = await host.Call<InterviewDetailDto>(c => c.GetInterview(id));

        Assert.Equal(LongAnswer, Assert.Single(opened.Feedback!.QuestionScores).UserAnswer);
    }

    private const string ClosureNoExample = "Замикання — це функція, яка запам'ятовує своє лексичне оточення і бачить змінні зовнішньої функції.";
    private const string ExampleGap = "Бракує практичного прикладу: лічильник чи приватна змінна показали б, як замикання працює.";

    /// <summary>Leaves only the closure question («Наведіть практичний приклад») in the bank, so it is asked first.</summary>
    private static async Task<Guid> StartOnTheClosureQuestion(InterviewTestHost host)
    {
        using (var scope = host.Services.CreateScope())
        {
            var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
            db.QuestionsBank.RemoveRange(db.QuestionsBank.Where(q => q.Direction == "frontend" && !q.QuestionText.Contains("замикання")));
            await db.SaveChangesAsync();
        }
        var start = await host.Start();
        var asked = await host.Answer(start.InterviewId, Intro);
        Assert.Contains("Наведіть практичний приклад", asked.Message);
        return start.InterviewId;
    }

    [Fact]
    public async Task QuestionAsksForAnExample_TheAnswerHasNone_TheReactionNamesItFirst()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 70;
        host.Ollama.EvaluationVerdict = "partial";
        host.Ollama.Reply = "Бракує формулювання: функція разом із лексичним оточенням.";
        host.Ollama.ReplyWhenAskedForExample = ExampleGap;
        var id = await StartOnTheClosureQuestion(host);

        var reply = await host.Answer(id, ClosureNoExample);

        Assert.Equal(ExampleGap, reply.Message);
        var system = host.Ollama.Requests.First(r => r.System.Contains("Відреагуй як живий інтерв'юер")).System;
        Assert.Contains("Питання прямо просить кандидата навести приклад", system);
    }

    [Fact]
    public async Task QuestionAsksForAnExample_TheAnswerGivesOne_TheReactionIsNotAskedAgain()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 80;
        host.Ollama.Reply = "Бракує пояснення, коли замикання тримає пам'ять: великі об'єкти не звільняються.";
        host.Ollama.ReplyWhenAskedForExample = ExampleGap;
        var id = await StartOnTheClosureQuestion(host);

        var reply = await host.Answer(id, ClosureNoExample + " Наприклад, лічильник, що рахує виклики.");

        Assert.Equal(host.Ollama.Reply, reply.Message);
    }

    [Fact]
    public async Task QuestionAsksForAnExample_TheAnswerHasNone_TheScoreExplanationNamesIt()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 70;
        host.Ollama.EvaluationVerdict = "partial";
        host.Ollama.Reply = "Ви описали, що функція бачить змінні зовнішньої функції. Бракувало формулювання про оточення.";
        host.Ollama.ReplyWhenAskedForExample = ExampleGap;
        var id = await StartOnTheClosureQuestion(host);
        await host.Answer(id, ClosureNoExample);

        var explained = await host.Act(id, "explain_answer");

        Assert.Contains("прикладу", explained.Message);
        var system = host.Ollama.Requests.First(r => r.System.Contains("Поясни цей бал")).System;
        Assert.Contains("Питання прямо просить кандидата навести приклад", system);
    }

    /// <summary>
    /// The score blends the fake model's marks with the answer's overlap with the reference, so the answer is the
    /// reference itself: the overlap is full and the score follows the fake marks.
    /// </summary>
    private static async Task<SendMessageResponseDto> AnswerTheFirstQuestionWithItsReference(InterviewTestHost host)
    {
        var start = await host.Start();
        var question = (await host.Answer(start.InterviewId, Intro)).Message.Split("\n\n").Last();
        return await host.Answer(start.InterviewId, await host.ReferenceFor(question));
    }

    [Fact]
    public async Task ReactionThatCallsAWeakAnswerWrong_IsKept()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 30;
        host.Ollama.Reply = "Це не так: useEffect не викликається на кожен рендер, якщо є масив залежностей.";
        host.Ollama.ReplyWhenAskedNotWrong = "Інша відповідь.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var reply = await host.Answer(start.InterviewId, "useEffect викликається на кожен рендер завжди.");

        Assert.Equal("Це не так: useEffect не викликається на кожен рендер, якщо є масив залежностей.", reply.Message);
    }

    [Fact]
    public async Task Session_AsksExactlyTheConfiguredNumberOfQuestions_ThenOffersFinish()
    {
        using var host = new InterviewTestHost();

        var (id, questions, replies) = await RunFullSession(host);

        Assert.Equal(5, questions.Distinct().Count());
        Assert.All(replies.Take(4), r => Assert.Contains("next_question", r.Actions));
        Assert.Contains("finish", replies[^1].Actions);
        Assert.DoesNotContain("next_question", replies[^1].Actions);
        Assert.Equal(5, replies[^1].Answered);

        // No sixth question, and no closing speech: the request changes nothing.
        var extra = await host.Act(id, "next_question");
        Assert.Equal(string.Empty, extra.Message);
        Assert.Contains("finish", extra.SuggestedActions!);
    }

    [Fact]
    public async Task Replies_SoundHuman_WithoutMarkdownListsOrScores()
    {
        using var host = new InterviewTestHost();
        host.Ollama.Reply = "**Чудове питання!** 😊\n- Точність (45%): 80/100\n- Ти правильно назвав cleanup.\nАле бракує масиву залежностей. Ще. Ще. Ще.";
        var start = await host.Start();
        var afterIntro = await host.Answer(start.InterviewId, Intro);
        var question = afterIntro.Message.Split("\n\n").Last();

        var evaluation = await host.Answer(start.InterviewId, await host.ReferenceFor(question));
        var explanation = await host.Act(start.InterviewId, "explain_answer");
        var reference = await host.Act(start.InterviewId, "explain_reference");

        foreach (var text in new[] { evaluation.Message, explanation.Message, reference.Message })
        {
            Assert.DoesNotContain("**", text);
            Assert.DoesNotContain("/100", text);
            Assert.DoesNotContain("%", text);
            Assert.DoesNotContain("•", text);
            Assert.DoesNotContain("Чудове питання", text);
            Assert.DoesNotContain("\n", text);
        }

        // The numbers go to the interface instead.
        Assert.NotNull(explanation.CriteriaBreakdown);
        Assert.Equal(4, explanation.CriteriaBreakdown!.Count);
        Assert.NotNull(explanation.LastScore);
    }

    [Fact]
    public async Task ReferenceCutInItsFirstSentence_IsAskedForAgain()
    {
        const string whole = "Var має функціональну область видимості і піднімається вгору. Let і const живуть у межах блоку.";
        using var host = new InterviewTestHost();
        var id = await StartOnTheClosureQuestion(host);
        await host.Answer(id, ClosureNoExample);
        host.Ollama.ReplyWhenAskedAgain = whole;
        // A straight quote from the model closes the JSON string in the middle of the first sentence.
        host.Ollama.FirstRawReply = System.Text.Json.JsonSerializer.Serialize(new { reply = "Var має функціональну область видимості і завжди " });

        var reference = await host.Act(id, "explain_reference");

        Assert.StartsWith(whole, reference.Message);
    }

    private const string ReferenceText =
        "Uncontrolled поле тримає своє значення в DOM, а не в стані React. Значення читають через ref тоді, коли воно потрібне.\n\n" +
        "Так роблять у простих формах, де значення потрібне лише при відправці. Часта помилка — читати ref до монтування.";

    [Theory]
    [InlineData("frontend", true)]
    [InlineData("backend", true)]
    [InlineData("qa", false)]
    [InlineData("devops", false)]
    [InlineData("pm", false)]
    public async Task ReferenceWithoutCode_GetsACodeBlockAskedForSeparately_OnlyInFrontendAndBackend(string direction, bool expectCode)
    {
        using var host = new InterviewTestHost();
        host.Ollama.CodeReply = "{\"reply\":\"```jsx\\nconst value = inputRef.current.value;\\n```\"}";
        var start = await host.Start(direction);
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId, "Значення лежить у DOM, а читають його через ref, коли треба відправити форму.");
        host.Ollama.Reply = ReferenceText;

        var reference = await host.Act(start.InterviewId, "explain_reference");

        Assert.StartsWith(ReferenceText, reference.Message);
        Assert.Equal(expectCode, reference.Message.EndsWith("\n\n```jsx\nconst value = inputRef.current.value;\n```"));
        Assert.Equal(expectCode, host.Ollama.Requests.Any(r => r.System.Contains("Дай тільки короткий приклад коду")));
    }

    [Theory]
    [InlineData("qa")]
    [InlineData("devops")]
    [InlineData("pm")]
    public async Task ReferenceOutsideFrontendAndBackend_HasNoCode_EvenWhenTheModelAddsIt(string direction)
    {
        using var host = new InterviewTestHost();
        var start = await host.Start(direction);
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId, "Значення лежить у DOM, а читають його через ref, коли треба відправити форму.");
        host.Ollama.Reply = ReferenceText + "\n\n```bash\ndocker run -d nginx\n```";

        var reference = await host.Act(start.InterviewId, "explain_reference");

        Assert.Equal(ReferenceText, reference.Message);
        Assert.Contains(host.Ollama.Requests, r => r.System.Contains("Коду не додавай"));
    }

    [Theory]
    [InlineData("{\"reply\":\"\"}")]
    [InlineData("{\"reply\":\"Код тут не потрібен.\"}")]
    public async Task ReferenceWithoutCode_StaysAsItIs_WhenTheModelGivesNoCodeBlock(string codeReply)
    {
        using var host = new InterviewTestHost();
        host.Ollama.CodeReply = codeReply;
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId, "Значення лежить у DOM, а читають його через ref, коли треба відправити форму.");
        host.Ollama.Reply = ReferenceText;

        var reference = await host.Act(start.InterviewId, "explain_reference");

        Assert.Equal(ReferenceText, reference.Message);
    }

    [Fact]
    public async Task ReferenceWithCode_IsNotAskedForMoreCode()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId, "Значення лежить у DOM, а читають його через ref, коли треба відправити форму.");
        host.Ollama.Reply = ReferenceText + "\n\n```jsx\nconst value = inputRef.current.value;\n```";

        var reference = await host.Act(start.InterviewId, "explain_reference");

        Assert.Equal(host.Ollama.Reply, reference.Message);
        Assert.DoesNotContain(host.Ollama.Requests, r => r.System.Contains("Дай тільки короткий приклад коду"));
    }

    [Fact]
    public async Task UkrainianInterviewer_AddressesTheCandidateOnVy_InEveryReply()
    {
        using var host = new InterviewTestHost(technicalQuestions: 3);
        // The model slips into "ти"; nothing of it may reach the candidate.
        host.Ollama.Reply = "Ти згадав cleanup, але не пояснив масив залежностей. Спробуй розказати, як ти це використовуєш.";
        var start = await host.Start();
        var afterIntro = await host.Answer(start.InterviewId, Intro);
        var question = afterIntro.Message.Split("\n\n").Last();

        await host.Answer(start.InterviewId, "asdfgh qwerty zxcvb");   // retry template
        await host.Answer(start.InterviewId, "asdfgh qwerty zxcvb");   // scored 0, not counted reply
        await host.Act(start.InterviewId, "explain_answer");
        await host.Act(start.InterviewId, "explain_reference");
        await host.Act(start.InterviewId, "next_question");
        await host.Answer(start.InterviewId, "не знаю");                // refusal template
        question = (await host.Act(start.InterviewId, "next_question")).Message;
        await host.Answer(start.InterviewId, await host.ReferenceFor(question));
        await host.Complete(start.InterviewId);

        var detail = await host.Detail(start.InterviewId);
        var replies = detail.Transcript.Where(m => m.Role == "assistant").Select(m => m.Content)
            .Append(detail.Feedback!.Summary)
            .Concat(detail.Feedback.Strengths)
            .Concat(detail.Feedback.Weaknesses)
            .ToList();
        Assert.True(replies.Count >= 10);
        foreach (var reply in replies)
        {
            Assert.True(InterviewHarness.FindInformalUk(reply).Count == 0,
                $"\"ти\" form in: {reply} -> {string.Join(", ", InterviewHarness.FindInformalUk(reply))}");
        }
    }

    [Fact]
    public async Task ReplyOnTi_IsAskedForAgain_AndTheFormalOneIsShown()
    {
        using var host = new InterviewTestHost();
        host.Ollama.Reply = "Ти згадав cleanup, але не пояснив масив залежностей.";
        host.Ollama.ReplyWhenAskedForVy = "Ви згадали cleanup, але не пояснили масив залежностей.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        var retriedBefore = InterviewHarness.FormalAddressStats.Retried;

        var reply = await host.Answer(start.InterviewId,
            "useEffect запускається після рендеру, а функція cleanup прибирає підписки перед наступним запуском.");

        Assert.Equal("Ви згадали cleanup, але не пояснили масив залежностей.", reply.Message);
        Assert.True(InterviewHarness.FormalAddressStats.Retried > retriedBefore);
        Assert.Contains(host.Ollama.SystemPrompts, p => p.Contains("Напиши заново тільки на «ви»"));
    }

    [Fact]
    public async Task ReactionWithAQuestion_IsAskedForAgainWithoutOne()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 74;
        host.Ollama.Reply = "Ви згадали синхронізацію із зовнішніми системами. Уточніть, як масив залежностей впливає на ефект.";
        host.Ollama.ReplyWhenAskedNoQuestion = "Про масив залежностей не сказано, а від нього залежить, коли спрацює ефект.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        var retriedBefore = InterviewHarness.ReactionQuestionStats.Retried;

        var reply = await host.Answer(start.InterviewId,
            "useEffect синхронізує компонент із зовнішніми системами, наприклад підписується на події.");

        Assert.Equal("Про масив залежностей не сказано, а від нього залежить, коли спрацює ефект.", reply.Message);
        Assert.True(InterviewHarness.ReactionQuestionStats.Retried > retriedBefore);
    }

    [Fact]
    public async Task ReactionWithAQuestionTwice_FallsBackToATemplateWithoutOne()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 74;
        host.Ollama.Reply = "Ви згадали синхронізацію із зовнішніми системами. А як масив залежностей впливає на ефект?";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        var fellBackBefore = InterviewHarness.ReactionQuestionStats.FellBack;

        var reply = await host.Answer(start.InterviewId,
            "useEffect синхронізує компонент із зовнішніми системами, наприклад підписується на події.");

        Assert.Equal("Зрозуміло.", reply.Message);
        Assert.True(InterviewHarness.ReactionQuestionStats.FellBack > fellBackBefore);
    }

    [Fact]
    public async Task ExplainAnswer_ExplainsTheGivenScore()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 92;
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        var scored = await host.Answer(start.InterviewId,
            "useEffect запускається після рендеру, а функція cleanup прибирає підписки перед наступним запуском.");

        await host.Act(start.InterviewId, "explain_answer");

        var request = host.Ollama.Requests.Last();
        Assert.Contains($"Бал: {scored.LastScore} зі 100", request.User);
        Assert.Contains("Найнижче оцінено", request.User);
        // The explanation names the same main gap as the reaction, so it gets the reaction.
        Assert.Contains($"Твоя реакція на відповідь: {scored.Message}", request.User);
        Assert.Contains(scored.LastScore switch { >= 90 => "Бал дуже високий", >= 80 => "Бал високий", >= 50 => "Бал середній", _ => "Бал низький" }, request.System);
    }

    [Fact]
    public async Task StrongAnswers_InARow_StartTheirReactionsDifferently()
    {
        using var host = new InterviewTestHost(technicalQuestions: 3);
        host.Ollama.Reply = "Так, саме так. Ви згадали cleanup.";
        var start = await host.Start();
        var question = (await host.Answer(start.InterviewId, Intro)).Message.Split("\n\n").Last();
        await host.Answer(start.InterviewId, await host.ReferenceFor(question));
        question = (await host.Act(start.InterviewId, "next_question")).Message;

        await host.Answer(start.InterviewId, await host.ReferenceFor(question));

        // The first reaction started with «Так, саме так.», so the second is told to start some other way.
        var system = host.Ollama.Requests.Last(r => r.System.Contains("Відреагуй як живий інтерв'юер")).System;
        Assert.DoesNotContain("«Так, саме так.»", system);
        Assert.Matches("Почни з короткого підтвердження «(Так|Вірно|Добре|Згоден)\\.»|Не починай зі слова-підтвердження", system);
    }

    [Fact]
    public async Task PartialAnswer_GetsNoConfirmationWord()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationVerdict = "partial";
        host.Ollama.EvaluationScore = 60;
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var scored = await host.Answer(start.InterviewId,
            "useEffect запускається після рендеру, а функція cleanup прибирає підписки перед наступним запуском.");

        var system = host.Ollama.Requests.Last(r => r.System.Contains("Відреагуй як живий інтерв'юер")).System;
        Assert.True(scored.LastScore < 80, $"score {scored.LastScore}");
        Assert.Contains("Не починай зі слова-підтвердження", system);
        Assert.DoesNotContain("Почни з короткого підтвердження", system);
    }

    [Fact]
    public async Task ExplainAnswer_ToATopScore_NamesNoWeakestCriterion()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 95;
        var start = await host.Start();
        var afterIntro = await host.Answer(start.InterviewId, Intro);
        var scored = await host.Answer(start.InterviewId, await host.ReferenceFor(afterIntro.Message.Split("\n\n").Last()));

        await host.Act(start.InterviewId, "explain_answer");

        // A lowest mark of 80 or more is not a flaw: naming it made the model invent one.
        var request = host.Ollama.Requests.Last();
        Assert.True(scored.LastScore >= 90, $"score {scored.LastScore}");
        Assert.DoesNotContain("Найнижче оцінено", request.User);
        Assert.Contains("Бал дуже високий", request.System);
        Assert.Contains("Не вигадуй недоліків", request.System);
    }

    [Fact]
    public async Task LongReply_CutOff_IsAskedForAgain()
    {
        using var host = new InterviewTestHost();
        host.Ollama.Reply = "Ви пояснили механізм ефекту правильно. До повного балу бракувало прикладу з масивом залежностей. Решта по суті.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId,
            "useEffect запускається після рендеру, а функція cleanup прибирає підписки перед наступним запуском.");
        host.Ollama.BreakFirstLongReply = true;

        var explanation = await host.Act(start.InterviewId, "explain_answer");

        Assert.Equal(host.Ollama.Reply, explanation.Message);
        Assert.Contains("ніколи не в прямі лапки", host.Ollama.Requests.Last().System);
    }

    [Fact]
    public async Task SlowLongReply_SaysTheModelIsSlow_AndKeepsTheButton()
    {
        using var host = new InterviewTestHost(longReplyTimeoutSeconds: 0.3);
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId,
            "useEffect запускається після рендеру, а функція cleanup прибирає підписки перед наступним запуском.");
        host.Ollama.LongReplyDelay = TimeSpan.FromSeconds(5);

        var slow = await host.Act(start.InterviewId, "explain_reference");

        Assert.Equal(InterviewHarness.SlowModelReply(true), slow.Message);
        Assert.Contains("explain_reference", slow.SuggestedActions!);

        host.Ollama.LongReplyDelay = TimeSpan.Zero;
        var reference = await host.Act(start.InterviewId, "explain_reference");

        Assert.Equal(host.Ollama.Reply, reference.Message);
        Assert.DoesNotContain("explain_reference", reference.SuggestedActions!);
    }

    [Fact]
    public async Task LongReply_GetsMoreTimeThanAShortOne()
    {
        using var host = new InterviewTestHost(longReplyTimeoutSeconds: 5, replyTimeoutSeconds: 0.3);
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId,
            "useEffect запускається після рендеру, а функція cleanup прибирає підписки перед наступним запуском.");
        host.Ollama.LongReplyDelay = TimeSpan.FromSeconds(1);

        var explanation = await host.Act(start.InterviewId, "explain_answer");

        Assert.Equal(host.Ollama.Reply, explanation.Message);
    }

    [Fact]
    public async Task Gibberish_AsksAgain_WithoutCountingAnAnswer()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var retry = await host.Answer(start.InterviewId, "asdfgh qwerty zxcvb");

        Assert.False(retry.AwaitingNextAction);
        Assert.Equal(0, retry.AnsweredQuestions);
        Assert.Equal(1, retry.QuestionNumber);
        Assert.DoesNotContain("/100", retry.Message);
    }

    [Fact]
    public async Task SarcasticReactionToGibberish_IsAskedForAgain_Calmly()
    {
        using var host = new InterviewTestHost();
        host.Ollama.Reply = "Серйозно? Ви написали «asdfgh» замість відповіді про useEffect?";
        host.Ollama.ReplyWhenAskedNoReproach = "«asdfgh» не схоже на відповідь. Розкажіть, як працює useEffect.";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var retry = await host.Answer(start.InterviewId, "asdfgh qwerty zxcvb");

        Assert.StartsWith("«asdfgh» не схоже на відповідь.", retry.Message);
        Assert.DoesNotContain("Серйозно", retry.Message);
    }

    [Theory]
    [InlineData("jjjjjjj")]
    [InlineData("фвфвфвфвфв")]
    public async Task JunkAnswer_GetsACalmFace_OnTheRetryAndWhenScored(string junk)
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var retry = await host.Answer(start.InterviewId, junk);
        var scored = await host.Answer(start.InterviewId, junk);

        Assert.Equal(0, scored.LastScore);
        Assert.All(new[] { retry.Emotion, scored.Emotion }, e => Assert.DoesNotContain(e, new[] { "anger", "smirk", "skeptical" }));
    }

    [Theory]
    [InlineData(null)]
    [InlineData("Бракує масиву залежностей: від нього залежить, коли ефект спрацює знову.")]
    public async Task ReactionToADictatedAnswer_DoesNotQuoteTheCandidate(string? secondReply)
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        host.Ollama.Reply = "Ви згадали «Huck-юз-ефект», але бракує масиву залежностей.";
        host.Ollama.ReplyWhenAskedNotToQuote = secondReply;

        var reply = await host.AnswerByVoice(start.InterviewId,
            "Життєвий цикл у ракет: монтування, оновлення, розмонтування. Huck-юз-ефект запускає код після рендеру.");

        Assert.DoesNotContain("Huck", reply.Message);
        Assert.Contains(host.Ollama.SystemPrompts, p => p.Contains("Відповідь кандидата продиктована голосом"));
        if (secondReply != null) Assert.Contains("масиву залежностей", reply.Message);
    }

    [Fact]
    public async Task ReactionToATypedAnswer_MayQuoteTheCandidate()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        host.Ollama.Reply = "Ви згадали «юз-ефект», але бракує масиву залежностей.";

        var reply = await host.Answer(start.InterviewId,
            "Життєвий цикл: монтування, оновлення, розмонтування. юз-ефект запускає код після рендеру.");

        Assert.Contains("юз-ефект", reply.Message);
        Assert.DoesNotContain(host.Ollama.SystemPrompts, p => p.Contains("Відповідь кандидата продиктована голосом"));
    }

    [Fact]
    public async Task IDontKnow_IsNotCalledForgetting_AndItsZeroIsNotCalledUnscorable()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        host.Ollama.Reply = "Зрозуміло, що ви забули цю деталь про контрольовані компоненти.";

        var reaction = await host.Answer(start.InterviewId, "Я не знаю.");
        if (!reaction.AwaitingNextAction)
        {
            reaction = await host.Answer(start.InterviewId, "Я не знаю.");
        }
        host.Ollama.Reply = "Ми не можемо поставити оцінку, бо відповіді немає.";
        var explanation = await host.Act(start.InterviewId, "explain_answer");

        Assert.Equal(0, reaction.LastScore);
        Assert.DoesNotContain("забули", reaction.Message);
        Assert.DoesNotContain("не можемо поставити", explanation.Message);
        Assert.False(string.IsNullOrWhiteSpace(explanation.Message));
    }

    [Fact]
    public async Task Gibberish_Twice_IsScoredZero_SoTheCandidateIsNotStuck()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        await host.Answer(start.InterviewId, "asdfgh qwerty zxcvb");
        var second = await host.Answer(start.InterviewId, "asdfgh qwerty zxcvb");

        Assert.True(second.AwaitingNextAction);
        Assert.Equal(0, second.LastScore);
        Assert.Equal(1, second.AnsweredQuestions);
        Assert.Contains("next_question", second.SuggestedActions!);
    }

    [Fact]
    public async Task OffTopicAnswer_GetsOneRetry_ThenZero()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationVerdict = "nonsense";
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        var first = await host.Answer(start.InterviewId, "Це база даних для зберігання стилів CSS у браузері.");
        var second = await host.Answer(start.InterviewId, "Ну це щось про React, точно не пам'ятаю деталей.");

        Assert.False(first.AwaitingNextAction);
        Assert.Equal(0, first.AnsweredQuestions);
        Assert.True(second.AwaitingNextAction);
        Assert.Equal(0, second.LastScore);
        Assert.Equal(1, second.AnsweredQuestions);
    }

    [Fact]
    public async Task Complete_SavesScoreFromTechnicalAnswersOnly_AndCountsInStats()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 90;
        var (id, _, _) = await RunFullSession(host);

        var result = await host.Complete(id);

        Assert.Equal(5, result.Feedback.QuestionScores.Count); // the intro is not in the report
        Assert.Equal((int)Math.Round(result.Feedback.QuestionScores.Average(q => q.Score)), result.Score);
        Assert.NotEmpty(result.Feedback.Strengths);

        using (var scope = host.Services.CreateScope())
        {
            var db = scope.ServiceProvider.GetRequiredService<AppDbContext>();
            var saved = await db.Interviews.SingleAsync(i => i.Id == id);
            Assert.Equal("completed", saved.Status);
            Assert.Equal(result.Score, saved.Score);
            Assert.False(string.IsNullOrWhiteSpace(saved.Feedback));
        }

        var stats = await host.Stats();
        Assert.Equal(1, stats.TotalInterviews);
        Assert.Equal(result.Score, stats.AverageScore);

        var detail = await host.Detail(id);
        Assert.Equal("completed", detail.Status);
        Assert.Equal(5, detail.Feedback!.QuestionScores.Count);
    }

    // What an older desktop client sends with every answer: a poor camera picture.
    // At the end it also sent a camera summary; the complete endpoint no longer reads a body at all.
    private const string CameraContextJson =
        """{"camera_active":true,"include_in_score":true,"person_present":false,"visual_score":5,"presence_score":0,"hands_score":5,"lighting_score":10,"appearance_score":10,"posture_score":5,"emotion_score":5,"emotion":"absent"}""";

    private static readonly System.Text.Json.JsonSerializerOptions WebJson = new(System.Text.Json.JsonSerializerDefaults.Web);

    /// <summary>Sends a request body the way ASP.NET reads it, so fields the API does not know are dropped.</summary>
    private static T FromJson<T>(string json) => System.Text.Json.JsonSerializer.Deserialize<T>(json, WebJson)!;

    private static async Task<(Guid Id, List<int?> Scores, List<List<CriterionScoreDto>?> Breakdowns)> RunSessionWithCamera(
        InterviewTestHost host, bool sendCamera)
    {
        var start = await host.Start();
        async Task<SendMessageResponseDto> Send(string content, string? action = null)
        {
            var body = System.Text.Json.JsonSerializer.Serialize(new { content, action });
            if (sendCamera)
            {
                body = body.TrimEnd('}') + ",\"visual_context\":" + CameraContextJson + "}";
            }
            return await host.Call<SendMessageResponseDto>(c => c.SendMessage(start.InterviewId, FromJson<SendMessageDto>(body)));
        }

        var question = (await Send(Intro)).Message.Split("\n\n").Last();
        var scores = new List<int?>();
        var breakdowns = new List<List<CriterionScoreDto>?>();
        for (var i = 0; i < 5; i++)
        {
            var evaluation = await Send(await host.ReferenceFor(question));
            scores.Add(evaluation.LastScore);
            breakdowns.Add(evaluation.CriteriaBreakdown);
            if (i < 4)
            {
                question = (await Send("next_question", "next_question")).Message;
            }
        }
        return (start.InterviewId, scores, breakdowns);
    }

    [Fact]
    public async Task Score_ComesFromAnswersOnly_EvenWhenTheClientSendsCameraData()
    {
        using var plain = new InterviewTestHost();
        plain.Ollama.EvaluationScore = 88;
        var withoutCamera = await RunSessionWithCamera(plain, sendCamera: false);
        var plainResult = await plain.Complete(withoutCamera.Id);

        using var camera = new InterviewTestHost();
        camera.Ollama.EvaluationScore = 88;
        var withCamera = await RunSessionWithCamera(camera, sendCamera: true);
        var cameraResult = await camera.Complete(withCamera.Id);

        Assert.Equal(withoutCamera.Scores, withCamera.Scores);
        Assert.All(withCamera.Breakdowns, b => Assert.Equal(4, b!.Count));
        Assert.Equal(plainResult.Score, cameraResult.Score);
        Assert.Equal((int)Math.Round(cameraResult.Feedback.QuestionScores.Average(q => q.Score)), cameraResult.Score);
        Assert.All(cameraResult.Feedback.QuestionScores, q => Assert.False(q.Criteria?.ContainsKey("visual") ?? false));
        // Questions are picked at random, so the texts differ; none of them may talk about the camera.
        var texts = string.Join(" ", new[] { cameraResult.Feedback.Summary }
            .Concat(cameraResult.Feedback.Strengths)
            .Concat(cameraResult.Feedback.Weaknesses)
            .Concat(cameraResult.Feedback.QuestionScores.Select(q => q.Comment)));
        Assert.DoesNotContain("камер", texts, StringComparison.OrdinalIgnoreCase);
        Assert.DoesNotContain("кадр", texts, StringComparison.OrdinalIgnoreCase);
    }

    [Fact]
    public async Task DemoMode_CountsAnswers_MovesToQuestions_AndEndsInAReport_WithoutPraiseOrQuestions()
    {
        using var host = new InterviewTestHost(technicalQuestions: 2, mock: true);
        var start = await host.Start();

        var afterIntro = await host.Answer(start.InterviewId, Intro);
        Assert.Equal(1, afterIntro.QuestionNumber);
        var question = afterIntro.Message.Split("\n\n").Last();

        var first = await host.Answer(start.InterviewId, await host.ReferenceFor(question));
        Assert.Equal(1, first.AnsweredQuestions);
        Assert.True(first.AwaitingNextAction);
        Assert.NotNull(first.LastScore);

        var second = await host.Act(start.InterviewId, InterviewHarness.Actions.NextQuestion);
        Assert.Equal(2, second.QuestionNumber);
        var last = await host.Answer(start.InterviewId, "Я не знаю.");
        Assert.Equal(2, last.AnsweredQuestions);
        Assert.Contains(InterviewHarness.Actions.Finish, last.SuggestedActions!);

        foreach (var reaction in new[] { first.Message, last.Message })
        {
            Assert.DoesNotContain("?", reaction);
            Assert.Empty(InterviewHarness.FindPhrases(reaction, ["чудово", "відмінно", "гарне пояснення", "дякую за відповідь"]));
        }

        var report = await host.Complete(start.InterviewId);
        Assert.Equal(2, report.Feedback.QuestionScores.Count);
    }

    [Fact]
    public async Task OfflineDemoMode_StillRunsAnInterviewToItsReport_WithCameraDataIgnored()
    {
        using var host = new InterviewTestHost(mock: true);
        var start = await host.Start();
        Assert.False(string.IsNullOrWhiteSpace(start.FirstQuestion));

        var body = System.Text.Json.JsonSerializer.Serialize(new { content = Intro }).TrimEnd('}')
                   + ",\"visual_context\":" + CameraContextJson + "}";
        var reply = await host.Call<SendMessageResponseDto>(c => c.SendMessage(start.InterviewId, FromJson<SendMessageDto>(body)));
        Assert.False(string.IsNullOrWhiteSpace(reply.Message));
        var question = reply.Message.Split("\n\n").Last();
        await host.Answer(start.InterviewId, await host.ReferenceFor(question));

        var result = await host.Complete(start.InterviewId);
        Assert.NotEmpty(result.Feedback.QuestionScores);
        Assert.InRange(result.Score, 0, 100);
        Assert.DoesNotContain("камер", result.Feedback.Summary, StringComparison.OrdinalIgnoreCase);
    }

    [Theory]
    [InlineData("frontend", "uk", "у фронтенді")]
    [InlineData("qa", "uk", "у QA")]
    [InlineData("backend", "en", "the backend role")]
    public async Task Greeting_NamesTheDirectionInPlainWords(string direction, string language, string expected)
    {
        using var host = new InterviewTestHost(mock: true);
        var start = await host.Start(direction, "junior", language);

        Assert.Contains(expected, start.FirstQuestion);
        if (direction != "qa")
        {
            Assert.DoesNotContain(direction.ToUpperInvariant(), start.FirstQuestion);
        }
    }

    [Fact]
    public async Task ClarityCriterion_HasOneNameInTheAnswerAndTheReport()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);
        var reply = await host.Answer(start.InterviewId, "Хук useEffect запускає ефект після рендеру, а очищення прибирає підписки.");
        var result = await host.Complete(start.InterviewId);

        Assert.Contains(reply.CriteriaBreakdown!, c => c.Name == "Ясність");
        var report = string.Join(" ", [result.Feedback.Summary, result.Feedback.TimingAnalysis, .. result.Feedback.Strengths, .. result.Feedback.Weaknesses]);
        Assert.DoesNotContain("Структура", report);
    }

    [Fact]
    public async Task Complete_IsStricterForWrongAnswers()
    {
        using var strong = new InterviewTestHost();
        strong.Ollama.EvaluationScore = 90;
        var strongResult = await strong.Complete((await RunFullSession(strong)).Id);

        using var weak = new InterviewTestHost();
        weak.Ollama.EvaluationVerdict = "wrong";
        weak.Ollama.EvaluationScore = 90; // the model is too generous; calibration caps it
        var weakResult = await weak.Complete((await RunFullSession(weak)).Id);

        Assert.True(strongResult.Score >= 75, $"strong score {strongResult.Score}");
        Assert.True(weakResult.Score <= 40, $"weak score {weakResult.Score}");
    }

    [Fact]
    public async Task Complete_WithoutAnyAnswer_IsAbandoned_AndStaysOutOfStats()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        await host.Answer(start.InterviewId, Intro);

        await host.Complete(start.InterviewId);

        var detail = await host.Detail(start.InterviewId);
        Assert.Equal("abandoned", detail.Status);
        Assert.Null(detail.Score);
        Assert.Equal(0, (await host.Stats()).TotalInterviews);
    }

    [Fact]
    public async Task ReopenedInterview_RestoresProgressAndButtons()
    {
        using var host = new InterviewTestHost();
        var start = await host.Start();
        var afterIntro = await host.Answer(start.InterviewId, Intro);
        await host.Answer(start.InterviewId, await host.ReferenceFor(afterIntro.Message.Split("\n\n").Last()));

        var detail = await host.Detail(start.InterviewId);

        Assert.True(detail.AwaitingNextAction);
        Assert.Equal(["explain_reference", "explain_answer", "next_question"], detail.SuggestedActions);
        Assert.Equal(1, detail.AnsweredQuestions);
        Assert.Equal(5, detail.TotalQuestions);
    }

    [Fact]
    public async Task EnglishInterview_GetsOnlyEnglishQuestions()
    {
        using var host = new InterviewTestHost();

        var (_, questions, _) = await RunFullSession(host, language: "en");

        Assert.All(questions, q => Assert.DoesNotMatch("[Ѐ-ӿ]", q));
        Assert.Equal(5, questions.Distinct().Count());
    }

    [Fact]
    public async Task AdaptiveOff_StoresFlagFalse_AndKeepsChosenLevel()
    {
        using var host = new InterviewTestHost();
        host.Ollama.EvaluationScore = 95;

        var (id, questions, _) = await RunFullSession(host);

        Assert.False((await host.Detail(id)).AdaptiveMode);
        Assert.Equal("junior", await host.LevelOf(questions[0]));
        Assert.Equal("junior", await host.LevelOf(questions[1]));
        Assert.DoesNotContain(host.Ollama.SystemPrompts, p => p.Contains("Адаптивний режим"));
    }

    [Fact]
    public async Task AdaptiveOn_RaisesDifficultyAfterStrongAnswers_AndUsesProfile()
    {
        using var host = new InterviewTestHost();
        host.EnableAdaptiveProfile(known: ["React"], unknown: []);
        host.Ollama.EvaluationScore = 95;

        var (id, questions, _) = await RunFullSession(host);

        Assert.True((await host.Detail(id)).AdaptiveMode);
        Assert.Equal("junior", await host.LevelOf(questions[0]));
        Assert.Equal("middle", await host.LevelOf(questions[1]));
        Assert.Equal("senior", await host.LevelOf(questions[2]));
        Assert.Contains(host.Ollama.SystemPrompts, p => p.Contains("Адаптивний режим"));
    }

    [Fact]
    public async Task AdaptiveOn_PrefersKnownStack_AndAvoidsUnknownStack()
    {
        using var known = new InterviewTestHost();
        known.EnableAdaptiveProfile(known: ["useEffect"], unknown: []);
        var knownStart = await known.Start();
        var knownFirst = (await known.Answer(knownStart.InterviewId, Intro)).Message.Split("\n\n").Last();
        Assert.Contains("useEffect", knownFirst);

        using var unknown = new InterviewTestHost();
        unknown.EnableAdaptiveProfile(known: [], unknown: ["useEffect"]);
        var unknownStart = await unknown.Start();
        var unknownFirst = (await unknown.Answer(unknownStart.InterviewId, Intro)).Message.Split("\n\n").Last();
        Assert.DoesNotContain("useEffect", unknownFirst);
    }
}
