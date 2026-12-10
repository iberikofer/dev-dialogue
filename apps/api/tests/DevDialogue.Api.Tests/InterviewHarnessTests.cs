using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Services.AI;
using Microsoft.Extensions.Configuration;
using K = DevDialogue.Api.Services.AI.InterviewHarness.Kinds;

namespace DevDialogue.Api.Tests;

public class InterviewHarnessTests
{
    private static InterviewMessageDto A(string kind, int? total = null) =>
        new("assistant", kind, DateTime.UtcNow,
            total.HasValue ? new Dictionary<string, int> { ["total"] = total.Value } : null, kind);

    private static InterviewMessageDto U(string text = "answer") => new("user", text, DateTime.UtcNow);

    [Fact]
    public void TechnicalQuestions_DefaultsToFive_AndReadsConfig()
    {
        Assert.Equal(5, InterviewHarness.TechnicalQuestions(null));

        var config = new ConfigurationBuilder()
            .AddInMemoryCollection(new Dictionary<string, string?> { ["Interview:TechnicalQuestions"] = "7" })
            .Build();
        Assert.Equal(7, InterviewHarness.TechnicalQuestions(config));
    }

    [Fact]
    public void ReadProgress_IntroIsNotCountedAsQuestion()
    {
        var transcript = new List<InterviewMessageDto>
        {
            A(K.Intro), U(), A(K.IntroReaction), A(K.Question)
        };

        var progress = InterviewHarness.ReadProgress(transcript);

        Assert.True(progress.IntroDone);
        Assert.Equal(1, progress.QuestionsAsked);
        Assert.Equal(0, progress.QuestionsAnswered);
        Assert.False(progress.AwaitingFollowUp);
    }

    [Fact]
    public void ReadProgress_RetryDoesNotCountAsAnswer()
    {
        var transcript = new List<InterviewMessageDto>
        {
            A(K.Intro), U(), A(K.IntroReaction), A(K.Question), U("asdf"), A(K.Retry)
        };

        var progress = InterviewHarness.ReadProgress(transcript);

        Assert.Equal(0, progress.QuestionsAnswered);
        Assert.False(progress.AwaitingFollowUp);
    }

    [Fact]
    public void FollowUpActions_OfferNextQuestionUntilLimit_ThenFinish()
    {
        var afterFirst = new List<InterviewMessageDto>
        {
            A(K.Intro), U(), A(K.IntroReaction), A(K.Question), U(), A(K.Evaluation, 70)
        };
        Assert.Equal(
            ["explain_reference", "explain_answer", "next_question"],
            InterviewHarness.FollowUpActions(InterviewHarness.ReadProgress(afterFirst), 5));

        Assert.Equal(
            ["explain_reference", "explain_answer", "finish"],
            InterviewHarness.FollowUpActions(InterviewHarness.ReadProgress(afterFirst), 1));
    }

    [Fact]
    public void FollowUpActions_HideButtonsAlreadyUsed()
    {
        var transcript = new List<InterviewMessageDto>
        {
            A(K.Question), U(), A(K.Evaluation, 70), A(K.Reference)
        };

        var actions = InterviewHarness.FollowUpActions(InterviewHarness.ReadProgress(transcript), 5);

        Assert.Equal(["explain_answer", "next_question"], actions);
    }

    [Fact]
    public void NextQuestionLevel_WithoutAdaptiveMode_StaysOnChosenLevel()
    {
        Assert.Equal("junior", InterviewHarness.NextQuestionLevel("junior", [95, 95, 95], adaptive: false));
    }

    [Fact]
    public void NextQuestionLevel_InAdaptiveMode_FollowsScores()
    {
        Assert.Equal("junior", InterviewHarness.NextQuestionLevel("junior", [], adaptive: true));
        Assert.Equal("middle", InterviewHarness.NextQuestionLevel("junior", [85], adaptive: true));
        Assert.Equal("senior", InterviewHarness.NextQuestionLevel("junior", [85, 90, 95], adaptive: true));
        Assert.Equal("junior", InterviewHarness.NextQuestionLevel("middle", [20], adaptive: true));
        Assert.Equal("middle", InterviewHarness.NextQuestionLevel("middle", [60], adaptive: true));
    }

    [Fact]
    public void Calibrate_WrongVerdict_CapsScores()
    {
        var result = InterviewHarness.Calibrate("wrong", new(80, 80, 80, 80), "junior",
            "This is a long enough answer with plenty of words to avoid the short answer cap here.");

        Assert.True(result.Accuracy <= 25);
        Assert.True(result.Completeness <= 35);
    }

    [Fact]
    public void Calibrate_ShortAnswer_CannotBeComplete()
    {
        var result = InterviewHarness.Calibrate("solid", new(90, 90, 90, 90), "junior", "useEffect runs after render");

        Assert.True(result.Completeness <= 30);
    }

    [Fact]
    public void Calibrate_SeniorNeedsMoreDepthThanJunior()
    {
        var answer = string.Join(' ', Enumerable.Repeat("word", 30));
        var junior = InterviewHarness.Calibrate("solid", new(90, 90, 90, 90), "junior", answer);
        var senior = InterviewHarness.Calibrate("solid", new(90, 90, 90, 90), "senior", answer);

        Assert.Equal(90, junior.Completeness);
        Assert.True(senior.Completeness <= 70);
    }

    [Fact]
    public void Calibrate_NonsenseIsZero()
    {
        Assert.Equal(new InterviewHarness.CriteriaScores(0, 0, 0, 0),
            InterviewHarness.Calibrate("nonsense", new(50, 50, 50, 50), "junior", "whatever"));
    }

    // Same weights as the interview score: accuracy 45%, completeness 25%, terminology and clarity 15% each.
    private static double Weighted(InterviewHarness.CriteriaScores s)
        => s.Accuracy * 0.45 + s.Completeness * 0.25 + s.Terminology * 0.15 + s.Clarity * 0.15;

    private static readonly string LongAnswer = string.Join(' ', Enumerable.Repeat("word", 45));

    [Theory]
    [InlineData("junior")]
    [InlineData("senior")]
    public void Calibrate_VagueAnswer_StaysBelowFifty(string level)
    {
        var result = InterviewHarness.Calibrate("vague", new(60, 60, 80, 85), level, LongAnswer);

        Assert.True(Weighted(result) < 50, $"weighted {Weighted(result)}");
    }

    [Fact]
    public void Calibrate_PartialAnswer_IsWorthLessFromSenior()
    {
        var junior = InterviewHarness.Calibrate("partial", new(70, 70, 80, 80), "junior", LongAnswer);
        var senior = InterviewHarness.Calibrate("partial", new(70, 70, 80, 80), "senior", LongAnswer);

        Assert.True(Weighted(senior) < Weighted(junior));
    }

    [Fact]
    public void Calibrate_WordingCannotOutweighSubstance()
    {
        var result = InterviewHarness.Calibrate("partial", new(40, 40, 95, 95), "junior", LongAnswer);

        Assert.True(result.Terminology <= 60);
        Assert.True(result.Clarity <= 65);
    }

    [Theory]
    [InlineData("Ого, ")]
    [InlineData("Слухай,")]
    [InlineData("Ти правильно вловив ідею ізоляції та різниці у")]
    public void Humanize_DropsReplyCutByAStraightQuote(string fragment)
    {
        Assert.Equal(string.Empty, InterviewHarness.Humanize(fragment));
    }

    [Fact]
    public void Humanize_KeepsFinishedSentencesBeforeAFragment()
    {
        var result = InterviewHarness.Humanize("Ви згадали ізоляцію процесів. Але про спільне ядро ви");

        Assert.Equal("Ви згадали ізоляцію процесів.", result);
    }

    [Fact]
    public void Humanize_DropsALoneShortFragment()
    {
        Assert.Equal(string.Empty, InterviewHarness.Humanize("Ви згадали про"));
        Assert.Equal(string.Empty, InterviewHarness.Humanize("Ви згадали"));
    }

    [Theory]
    [InlineData("Правило з !important перемагає. Добре!", "Правило з !important перемагає. Добре.")]
    [InlineData("Ви назвали важливість !important над специфічністю.", "Ви назвали важливість !important над специфічністю.")]
    [InlineData("Клас .item сильніший за тег, а в .NET інакше.", "Клас .item сильніший за тег, а в .NET інакше.")]
    [InlineData("Порівняння a != b тут зайве !", "Порівняння a != b тут зайве.")]
    public void Humanize_KeepsCodeThatStartsWithAnExclamationMarkOrADot(string reply, string expected)
    {
        Assert.Equal(expected, InterviewHarness.Humanize(reply));
        Assert.Equal(expected, InterviewHarness.HumanizeLong(reply, 10));
    }

    [Theory]
    [InlineData("Var має функціональну область видимості і завжди", true)]
    [InlineData("Var has function scope and is always ", true)]
    [InlineData("Var має функціональну область видимості.", false)]
    [InlineData("Var має функціональну область видимості. А let і const", false)]
    [InlineData("Ось приклад:\n\n```js\nlet a = 1;\n```", false)]
    [InlineData("", false)]
    public void CutInFirstSentence_FindsAReplyWithNoWholeSentence(string reply, bool cut)
        => Assert.Equal(cut, InterviewHarness.CutInFirstSentence(reply));

    [Fact]
    public void HumanizeLong_KeepsParagraphsAndCode()
    {
        var raw = "useEffect запускає код після рендеру. Він приймає функцію і масив залежностей.\n\n" +
                  "```js\nuseEffect(() => {\n  const id = setInterval(tick, 1000);\n  return () => clearInterval(id);\n}, []);\n```\n\n" +
                  "Часта помилка — **забути** прибирання. Тоді таймер живе після демонтажу.";

        var text = InterviewHarness.HumanizeLong(raw, 10);

        var parts = text.Split("\n\n");
        Assert.Equal(3, parts.Length);
        Assert.Equal("useEffect запускає код після рендеру. Він приймає функцію і масив залежностей.", parts[0]);
        Assert.StartsWith("```js\n", parts[1]);
        Assert.Contains("  return () => clearInterval(id);\n", parts[1]);
        Assert.EndsWith("```", parts[1]);
        Assert.Equal("Часта помилка — забути прибирання. Тоді таймер живе після демонтажу.", parts[2]);
    }

    [Fact]
    public void HumanizeLong_LimitsSentencesOutsideCode()
    {
        var raw = "Перше. Друге.\n\n```\nlet a = 1;\n```\n\nТретє. Четверте. П'яте.";

        var text = InterviewHarness.HumanizeLong(raw, 4);

        Assert.Equal("Перше. Друге.\n\n```\nlet a = 1;\n```\n\nТретє. Четверте.", text);
    }

    [Fact]
    public void HumanizeLong_DropsCodeCutOffMidway()
    {
        var raw = "Ось приклад.\n\n```js\nconst x = await fetch(";

        Assert.Equal("Ось приклад.", InterviewHarness.HumanizeLong(raw, 10));
    }

    [Fact]
    public void HumanizeLong_KeepsCodeRightAfterTheLastAllowedSentence()
    {
        var raw = "Мікрозадачі виконуються першими. Ось як це виглядає:\n\n```js\nPromise.resolve().then(log);\n```\n\nЩе одне речення.";

        Assert.Equal("Мікрозадачі виконуються першими. Ось як це виглядає:\n\n```js\nPromise.resolve().then(log);\n```",
            InterviewHarness.HumanizeLong(raw, 2));
    }

    [Fact]
    public void HumanizeLong_DropsTheLeadInToCodeThatWasCutOff()
    {
        var raw = "Мікрозадачі виконуються першими.\n\nОсь як це виглядає:\n\n```js\nPromise.resolve().then(";

        Assert.Equal("Мікрозадачі виконуються першими.", InterviewHarness.HumanizeLong(raw, 10));
    }

    [Fact]
    public void HumanizeLong_CodeAloneIsNotAnExplanation()
    {
        Assert.Equal(string.Empty, InterviewHarness.HumanizeLong("```\nlet a = 1;\n```", 10));
    }

    [Fact]
    public void Humanize_RemovesMarkdownListsEmojiAndScores()
    {
        var raw = "**Чудове питання!** 😊\n- Точність (45%): 80/100\n- Ти правильно назвав cleanup.\nАле бракує масиву залежностей.";

        var text = InterviewHarness.Humanize(raw);

        Assert.DoesNotContain("**", text);
        Assert.DoesNotContain("😊", text);
        Assert.DoesNotContain("/100", text);
        Assert.DoesNotContain("%", text);
        Assert.DoesNotContain("Чудове питання", text);
        Assert.DoesNotContain("\n", text);
        Assert.DoesNotContain("- ", text);
        Assert.Contains("cleanup", text);
    }

    [Fact]
    public void Humanize_DropsStockOpenerButKeepsTheRest()
    {
        Assert.Equal("Тут бракує прикладу.", InterviewHarness.Humanize("Звісно, тут бракує прикладу."));
        Assert.Equal("You missed the cleanup.", InterviewHarness.Humanize("Great question! You missed the cleanup."));
    }

    [Fact]
    public void Humanize_KeepsAtMostThreeSentences()
    {
        var text = InterviewHarness.Humanize("Перше. Друге. Третє. Четверте. П'яте.");

        Assert.Equal("Перше. Друге. Третє.", text);
    }

    [Theory]
    [InlineData("Ви згадали синхронізацію із зовнішніми системами; про масив залежностей не сказано.",
        "Ви згадали синхронізацію із зовнішніми системами. Про масив залежностей не сказано.")]
    [InlineData("Так. Cleanup прибирає підписки; useEffect без масиву запускається щоразу.",
        "Так. Cleanup прибирає підписки. useEffect без масиву запускається щоразу.")]
    [InlineData("Цикл for (let i = 0; i < n; i++) тут зайвий.", "Цикл for (let i = 0; i < n; i++) тут зайвий.")]
    public void Humanize_SplitsSemicolonsIntoSentences(string text, string expected)
        => Assert.Equal(expected, InterviewHarness.Humanize(text));

    [Theory]
    [InlineData("У controlled компонентах значення керується станом React, а це правильно.", "це правильно")]
    [InlineData("Ви правильно визначили ключовий момент.", "ви правильно")]
    [InlineData("Це гарна база для старту.", "гарна база")]
    [InlineData("That's right, the state lives in React.", "that's right")]
    public void FindPhrases_CatchesVerdicts(string text, string expected)
        => Assert.Contains(expected, InterviewHarness.FindPhrases(text, InterviewHarness.VerdictPhrases));

    [Theory]
    [InlineData("Ви щось заплуталися, коли сказали «досвіду не має»?", "заплутал")]
    [InlineData("Тут ви помилилися з масивом залежностей.", "помилил")]
    [InlineData("I'm not sure what you meant by that.", "not sure what you meant")]
    [InlineData("Seriously? You gave me 'jjjjjjj ' when I asked about testing?", "seriously")]
    [InlineData("Really? That is your answer about REST?", "really?")]
    [InlineData("Серйозно? Ви написали «фывфыв» замість відповіді.", "серйозно?")]
    public void FindPhrases_CatchesReproaches(string text, string expected)
        => Assert.Contains(expected, InterviewHarness.FindPhrases(text, InterviewHarness.ReproachPhrases));

    [Theory]
    [InlineData("Ви згадали «Huck-юз-ефект», але бракує масиву.", "Huck-юз-ефект запускає код", "Huck-юз-ефект")]
    [InlineData("You mentioned 'hook', but the cleanup is missing.", "the hook runs after render", "hook")]
    [InlineData("Ви сказали \"ракет\", а йдеться про React.", "цикл у ракет", "ракет")]
    public void FindQuotedAnswerWords_CatchesQuotesOfTheAnswer(string reply, string answer, string expected)
        => Assert.Contains(expected, InterviewHarness.FindQuotedAnswerWords(reply, answer));

    [Theory]
    [InlineData("Бракує «масиву залежностей»: від нього залежить, коли ефект спрацює.", "useEffect запускає код після рендеру")]
    [InlineData("It's fine, but don't forget the cleanup.", "the hook runs after render")]
    public void FindQuotedAnswerWords_LeavesOtherQuotes(string reply, string answer)
        => Assert.Empty(InterviewHarness.FindQuotedAnswerWords(reply, answer));

    [Theory]
    [InlineData("Зрозуміло, що ви забули цю деталь.", "Я не знаю.", "забули")]
    [InlineData("Ми не можемо поставити оцінку, бо відповіді немає.", "Я не знаю.", "не можемо поставити")]
    [InlineData("I can't score this, since there's no answer.", "I don't know.", "can't score")]
    public void FindRefusalFalseClaims_CatchesForgettingAndUnscorable(string reply, string answer, string expected)
        => Assert.Contains(expected, InterviewHarness.FindRefusalFalseClaims(reply, answer));

    [Theory]
    [InlineData("Буває, що деталь вилітає з голови. Гляньте, яку відповідь я чекав.", "Я забув.")]
    [InlineData("Ви сказали, що не знаєте. Гляньте, яку відповідь я чекав.", "Я не знаю.")]
    public void FindRefusalFalseClaims_LeavesTrueReplies(string reply, string answer)
        => Assert.Empty(InterviewHarness.FindRefusalFalseClaims(reply, answer));

    [Theory]
    [InlineData("Про масив залежностей не сказано, а від нього залежить, коли спрацює ефект.")]
    [InlineData("Так. Cleanup прибирає підписки перед наступним запуском.")]
    [InlineData("Люди часто помиляються з масивом залежностей.")]
    [InlineData("Витік пам'яті — серйозно проблема для довгих сесій, тому cleanup потрібен.")]
    public void FindPhrases_IgnoresPlainStatements(string text)
    {
        Assert.Empty(InterviewHarness.FindPhrases(text, InterviewHarness.VerdictPhrases));
        Assert.Empty(InterviewHarness.FindPhrases(text, InterviewHarness.ReproachPhrases));
    }

    [Fact]
    public void HumanizeLong_JoinsALastParagraphOfOneSentence_ToThePreviousOne()
    {
        var text = InterviewHarness.HumanizeLong(
            "Перше речення. Друге речення.\n\nТретє речення. Четверте речення.\n\nП'яте речення.", 10);

        Assert.Equal("Перше речення. Друге речення.\n\nТретє речення. Четверте речення. П'яте речення.", text);
    }

    [Fact]
    public void HumanizeLong_MovesALastSentenceAfterCode_IntoTheTextBeforeTheCodeLeadIn()
    {
        var text = InterviewHarness.HumanizeLong(
            "Перше речення. Друге речення.\n\nОсь приклад:\n\n```js\nuseEffect(f, []);\n```\n\nТипова помилка — забути залежність.", 10);

        Assert.Equal("Перше речення. Друге речення. Типова помилка — забути залежність.\n\nОсь приклад:\n\n```js\nuseEffect(f, []);\n```", text);
    }

    [Theory]
    [InlineData("Ви правильно описали механізм controlled компонентів.", "Ви описали механізм controlled компонентів.")]
    [InlineData("У controlled компонентах значення керується станом React, а це правильно.", "У controlled компонентах значення керується станом React.")]
    [InlineData("You correctly stated that the value lives in state.", "You stated that the value lives in state.")]
    [InlineData("Ви згадали cleanup. Люди часто помиляються з масивом.", "Ви згадали cleanup. Люди часто помиляються з масивом.")]
    [InlineData("Вірно. При роботі з uncontrolled доступ до значення дає ref.", "При роботі з uncontrolled доступ до значення дає ref.")]
    [InlineData("Так. useEffect реагує на масив залежностей.", "useEffect реагує на масив залежностей.")]
    [InlineData("Right. One uses state, the other a ref.", "One uses state, the other a ref.")]
    [InlineData("Так, саме так. Значення живе в DOM.", "Так, саме так. Значення живе в DOM.")]
    [InlineData("Вірно.", "Вірно.")]
    [InlineData("It correctly points out that useEffect handles side effects.", "It points out that useEffect handles side effects.")]
    [InlineData("It also correctly states that useEffect handles side effects.", "It also states that useEffect handles side effects.")]
    [InlineData("The description correctly points out how useEffect works.", "The description points out how useEffect works.")]
    [InlineData("You stated correctly that one uses state. I expected a ref.", "You stated that one uses state. I expected a ref.")]
    [InlineData("You stated where data is stored. That part was accurate. I expected a ref.", "You stated where data is stored. I expected a ref.")]
    [InlineData("The input works correctly only with a ref.", "The input works correctly only with a ref.")]
    [InlineData("Ви назвали три фази. Це правильно відображає загальну ідею. Бракувало очищення.", "Ви назвали три фази. Бракувало очищення.")]
    [InlineData("Це правильно відображає загальну ідею. Бракувало очищення.", "Бракувало очищення.")]
    [InlineData("You named three phases. This accurately reflects the general idea. Cleanup was missing.", "You named three phases. Cleanup was missing.")]
    [InlineData("Цей хук відображає зміни стану в DOM.", "Цей хук відображає зміни стану в DOM.")]
    [InlineData("Ще важливо зазначити механізм очищення від useEffect: функція з ефекту прибирає підписки.",
        "Механізм очищення від useEffect: функція з ефекту прибирає підписки.")]
    [InlineData("Ви назвали фази. Важливо зазначити, що useEffect повертає cleanup.", "Ви назвали фази. useEffect повертає cleanup.")]
    [InlineData("Також варто зазначити: ключі мають бути стабільними.", "Ключі мають бути стабільними.")]
    [InlineData("It's also worth noting that cleanup runs on unmount.", "Cleanup runs on unmount.")]
    [InlineData("Мені потрібно було чіткіше проговорити роль cleanup.", "Вам варто було чіткіше проговорити роль cleanup.")]
    [InlineData("Ви назвали фази. Мені треба було назвати залежності.", "Ви назвали фази. Вам варто було назвати залежності.")]
    [InlineData("Я мав би пояснити залежності.", "Варто було пояснити залежності.")]
    [InlineData("You named the phases. I needed to explain the dependency array.", "You named the phases. You needed to explain the dependency array.")]
    [InlineData("I should have mentioned cleanup.", "You could have mentioned cleanup.")]
    [InlineData("Мені треба було почути про очищення.", "Мені треба було почути про очищення.")]
    [InlineData("I needed to hear about cleanup.", "I needed to hear about cleanup.")]
    [InlineData("Не вистачило того, що важливо зазначити в документації.", "Не вистачило того, що важливо зазначити в документації.")]
    public void StripVerdicts_KeepsTheFact_DropsTheGrade(string text, string expected)
        => Assert.Equal(expected, InterviewHarness.StripVerdicts(text));

    [Theory]
    [InlineData("Цей Hук запускає ефект.", new[] { "Hук" })]
    [InlineData("Хук useEffect і Reactу.", new[] { "Reactу" })]
    [InlineData("Хук useEffect, React-у, ref.", new string[0])]
    public void FindMixedWords_FindsWordsWithLatinAndCyrillicLetters(string text, string[] expected)
        => Assert.Equal(expected, InterviewHarness.FindMixedWords(text));

    [Theory]
    [InlineData("Цe пoтік даних.", "Це потік даних.")]
    [InlineData("Функцію повернете зі useEffect.", "Функцію повернете з useEffect.")]
    [InlineData("Зі useState простіше.", "З useState простіше.")]
    [InlineData("Беріть зі списку.", "Беріть зі списку.")]
    [InlineData("Hук useEffect запускає ефект.", "Хук useEffect запускає ефект.")]
    [InlineData("Ці hуки прості, а Hello лишається.", "Ці хуки прості, а Hello лишається.")]
    [InlineData("Цей Hеш не чіпаємо.", "Цей Hеш не чіпаємо.")]
    [InlineData("Повернення функції из useEffect.", "Повернення функції з useEffect.")]
    [InlineData("Из useEffect повертають функцію, а слово низ лишається.", "З useEffect повертають функцію, а слово низ лишається.")]
    public void FixMixedScript_FixesLookalikeLetters_AndZiBeforeLatin(string text, string expected)
        => Assert.Equal(expected, InterviewHarness.FixMixedScript(text));

    [Fact]
    public void FindPhrases_CatchesWrongClaims()
    {
        Assert.Equal(["це не так"], InterviewHarness.FindPhrases("Ви сказали, що ефект на кожному етапі, а це не так.", InterviewHarness.WrongClaimPhrases));
        Assert.Contains("not quite right", InterviewHarness.FindPhrases("That's not quite right: it reacts to dependencies.", InterviewHarness.WrongClaimPhrases));
        Assert.Empty(InterviewHarness.FindPhrases("Про масив залежностей не сказано.", InterviewHarness.WrongClaimPhrases));
    }

    [Fact]
    public void HumanizeLong_DropsCodeWrittenIntoSentences()
    {
        var text = InterviewHarness.HumanizeLong(
            "Controlled бере значення зі стану. Uncontrolled читає його через ref.\n\nВибирайте controlled для валідації. Controlled: const [name, setName] = useState(''); <input value={name} />.", 10);

        Assert.Equal("Controlled бере значення зі стану. Uncontrolled читає його через ref. Вибирайте controlled для валідації.", text);
        Assert.True(InterviewHarness.HasLooseCode("Приклад: const MyComponent = () => { useEffect(() => {}, []); }"));
        Assert.False(InterviewHarness.HasLooseCode("Порожній масив запускає ефект один раз.\n\n```\nuseEffect(() => {}, []);\n```"));
    }

    [Fact]
    public void HumanizeLong_JoinsParagraphsOfOneSentence()
        => Assert.Equal(
            "Ви згадали етапи компонента. Ще ви сказали, що useEffect спрацьовує на кожному з них. Я чекав масив залежностей і cleanup.",
            InterviewHarness.HumanizeLong(
                "Ви згадали етапи компонента.\n\nЩе ви сказали, що useEffect спрацьовує на кожному з них.\n\nЯ чекав масив залежностей і cleanup.", 10));

    [Fact]
    public void HumanizeLong_TurnsAParagraphOfQuotedCode_IntoACodeBlock()
    {
        var text = InterviewHarness.HumanizeLong(
            "Uncontrolled значення бере ref. Так простіше для простих форм.\n\n'const inputRef = useRef(null);'. 'inputRef.current.focus();'.", 10);

        Assert.Equal("Uncontrolled значення бере ref. Так простіше для простих форм.\n\n```\nconst inputRef = useRef(null);\ninputRef.current.focus();\n```", text);
    }

    [Fact]
    public void Humanize_KeepsTheBracketsOfACallInASentence()
        => Assert.Equal("Фокус ставить inputRef.current.focus() після монтування.",
            InterviewHarness.Humanize("Фокус ставить inputRef.current.focus() після монтування."));

    [Fact]
    public void HumanizeLong_KeepsAOneSentenceParagraph_BeforeCode()
    {
        var text = InterviewHarness.HumanizeLong("Перше речення. Друге речення.\n\nОсь приклад:\n\n```js\nuseEffect(f, []);\n```", 10);

        Assert.EndsWith("Ось приклад:\n\n```js\nuseEffect(f, []);\n```", text);
    }

    [Theory]
    [InlineData("Поясніть різницю між TCP та UDP.")]
    [InlineData("Ви згадали кеш і рефреш токен, я чекав ще про інвалідацію.")]
    [InlineData("Як ви це використовуєте? Що скажете про ризики?")]
    [InlineData("You missed the cleanup, try again.")]
    public void FindInformalUk_IgnoresFormalAndEnglishText(string text)
    {
        Assert.Empty(InterviewHarness.FindInformalUk(text));
    }

    [Theory]
    [InlineData("Розкажи коротко про себе.", "Розкажи")]
    [InlineData("Що ти знаєш про індекси?", "ти")]
    [InlineData("Твоя відповідь неповна.", "Твоя")]
    [InlineData("Як це працює, знаєш?", "знаєш")]
    [InlineData("Давай далі.", "Давай")]
    public void FindInformalUk_CatchesTiForms(string text, string expected)
    {
        Assert.Contains(expected, InterviewHarness.FindInformalUk(text));
    }

    [Theory]
    [InlineData("Ви згадали, що useEffect синхронізує компонент із зовнішніми системами; уточніть, як масив залежностей впливає на ефект.", "уточніть")]
    [InlineData("Ви згадали cleanup. А як саме він працює при оновленні.", "А як")]
    [InlineData("Ви згадали cleanup. Що буде з масивом залежностей?", "?")]
    [InlineData("Поясніть, навіщо тут масив залежностей.", "Поясніть")]
    [InlineData("Чи можете навести приклад з масивом залежностей.", "Чи можете")]
    [InlineData("You mentioned cleanup. Could you say more about the dependency array.", "Could you")]
    [InlineData("Did you consider the dependency array?", "?")]
    [InlineData("You mentioned cleanup. Explain how the dependency array works.", "Explain")]
    [InlineData("Ви згадали ефекти на кожному етапі. Варто уточнити, як масив залежностей впливає на хук.", "Варто уточнити")]
    [InlineData("You should clarify how the dependency array works.", "You should clarify")]
    public void FindQuestion_CatchesQuestionsAndRequests(string text, string expected)
        => Assert.Contains(expected, InterviewHarness.FindQuestion(text));

    [Theory]
    [InlineData("Про масив залежностей не сказано, а від нього залежить, коли спрацює ефект.")]
    [InlineData("Ви не пояснили масив залежностей, а від нього залежить повторний запуск.")]
    [InlineData("Так. Cleanup прибирає підписки перед наступним запуском.")]
    [InlineData("The dependency array wasn't mentioned, and it decides when the effect runs.")]
    [InlineData("Right. You didn't explain how the cleanup runs.")]
    public void FindQuestion_IgnoresStatements(string text)
        => Assert.Empty(InterviewHarness.FindQuestion(text));

    private static readonly List<InterviewHarness.GapForm> Gaps = InterviewHarness.ParseGapForms(
        "не сказано | Про <що> не сказано, а <чому це важливо>.\n" +
        "бракує | Бракує <чого>: <чому це важливо>.\n" +
        "ще важливо | Ще важливо <що>: <чому це важливо>.\n" +
        "не вистачило | Не вистачило <чого>, а <чому це важливо>.\n" +
        "пропущено | Пропущено <що>, а <чому це важливо>.");

    [Theory]
    [InlineData("Про масив залежностей не сказано, а від нього залежить, коли спрацює ефект.", "не сказано")]
    [InlineData("Так. Бракує cleanup: без нього підписка лишиться.", "бракує")]
    [InlineData("Не сказано про масив залежностей, хоча бракує й cleanup.", "не сказано")]
    [InlineData("Cleanup прибирає підписки перед наступним запуском.", null)]
    public void GapFormOf_FindsTheFormThatComesFirst(string reaction, string? marker)
        => Assert.Equal(marker, InterviewHarness.GapFormOf(reaction, Gaps)?.Marker);

    [Theory]
    [InlineData("Так. Пропущено функцію очищення, а без неї підписка лишиться.", true)]
    [InlineData("Згоден. По суті тут додати нічого.", true)]
    [InlineData("Значення у controlled компоненті керує React state.", false)]
    [InlineData("Згоден. Ви згадали про масив залежностей.", false)]
    public void NamesGap_TrueForAGapFormOrForNothingMissing(string reaction, bool expected)
        => Assert.Equal(expected, InterviewHarness.NamesGap(reaction, Gaps, new InterviewHarness.GapForm("додати нічого", "По суті тут додати нічого.")));

    [Fact]
    public void PickGapForm_NeverRepeatsAFormWithinTheInterview_WhileOthersAreLeft()
    {
        for (var seed = 0; seed < 30; seed++)
        {
            var random = new Random(seed);
            var said = new List<string> { "Так. Cleanup прибирає підписки." };
            for (var i = 0; i < Gaps.Count; i++)
            {
                var gap = InterviewHarness.PickGapForm(Gaps, said, random);
                said.Add(gap.Text.Replace("<", "").Replace(">", ""));
            }

            var used = said.Select(r => InterviewHarness.GapFormOf(r, Gaps)).OfType<InterviewHarness.GapForm>().ToList();
            Assert.Equal(Gaps.Count, used.Distinct().Count());
            Assert.NotEqual(used[^1], InterviewHarness.PickGapForm(Gaps, said, random));
        }
    }

    [Fact]
    public void NeutralReaction_GoesInTurnAndNeverRepeatsThePreviousOne()
    {
        var used = new List<string>();
        for (var i = 0; i < 4; i++)
        {
            used.Add(InterviewHarness.NeutralReaction(isUk: true, used));
        }

        Assert.Equal(["Зрозуміло.", "Добре, далі.", "Прийнято.", "Зрозуміло."], used);
    }

    [Fact]
    public void NeutralReaction_ContinuesAfterTheLastPhraseUsed_EvenWithModelReactionsBetween()
    {
        string[] earlier = ["Got it.", "Okay, moving on. Also, your camera is on, but you are not visible in the frame.", "Right. Cleanup removes subscriptions."];

        Assert.Equal("Noted.", InterviewHarness.NeutralReaction(isUk: false, earlier));
    }

    [Fact]
    public void FindQuestionIndexBefore_SkipsRetries()
    {
        var transcript = new List<InterviewMessageDto>
        {
            A(K.Intro), U(), A(K.IntroReaction), A(K.Question), U("x"), A(K.Retry), U("real answer")
        };

        Assert.Equal(3, InterviewHarness.FindQuestionIndexBefore(transcript, 6));
    }

    private static readonly string[] Confirmations = ["Так.", "Вірно.", "Добре.", "Згоден.", "Так, саме так."];

    [Theory]
    [InlineData("Так, саме так. Ви згадали cleanup.", "Так, саме так.")]
    [InlineData("Так, вірно. Ви згадали cleanup.", "Так.")]
    [InlineData("вірно, і ще про масив залежностей.", "Вірно.")]
    [InlineData("Ви згадали cleanup.", null)]
    [InlineData("Таким чином, ефект запускається.", null)]
    public void OpeningOf_FindsTheConfirmationAReactionStartsWith(string reaction, string? expected)
        => Assert.Equal(expected, InterviewHarness.OpeningOf(reaction, Confirmations));

    [Fact]
    public void PickOpening_SkipsEveryOpeningUsedEarlierInTheInterview()
    {
        string[] earlier = ["Так. Ви згадали cleanup.", "Добре, і масив залежностей теж.", "Ви згадали порожній масив."];

        for (var seed = 0; seed < 50; seed++)
        {
            var picked = InterviewHarness.PickOpening(Confirmations, earlier, new Random(seed));
            Assert.Contains(picked, new[] { "Вірно.", "Згоден.", "Так, саме так." });
        }
    }

    [Fact]
    public void PickOpening_OnceAllAreUsed_OnlyAvoidsTheLastOne()
    {
        string[] earlier = ["Так. А.", "Вірно. Б.", "Добре. В.", "Згоден. Г.", "Так, саме так. Д.", "Ви згадали Е."];
        var picked = Enumerable.Range(0, 200).Select(seed => InterviewHarness.PickOpening(Confirmations, earlier, new Random(seed))).ToHashSet();

        Assert.DoesNotContain(null, picked);
        Assert.Equal(5, picked.Count);
    }

    [Theory]
    [InlineData("Это важливо, если стан змінюється.", "Це важливо, якщо стан змінюється.")]
    [InlineData("Компонент, который рендериться, також оновлюється.", "Компонент, який рендериться, також оновлюється.")]
    [InlineData("Дані, которые приходять з API, кешуються.", "Дані, які приходять з API, кешуються.")]
    [InlineData("Ключ потрібен, чтобы React знав, что змінилось.", "Ключ потрібен, щоб React знав, що змінилось.")]
    [InlineData("Помилка буває при работе з формами.", "Помилка буває під час роботи з формами.")]
    [InlineData("Запит здійснюється через fetch, а оновлення здійснюються пакетно.", "Запит відбувається через fetch, а оновлення відбуваються пакетно.")]
    [InlineData("Хук здійснює підписку, а сервіси здійснюють запити.", "Хук робить підписку, а сервіси роблять запити.")]
    [InlineData("Здійснити це можна через ref.", "Зробити це можна через ref.")]
    public void FixUkrainianWords_ReplacesRussianWordsAndOfficialese(string text, string expected)
        => Assert.Equal(expected, InterviewHarness.FixUkrainianWords(text));

    [Theory]
    [InlineData("Ефект потрібно очистити, щоб уникнути витоку пам'яті.")]
    [InlineData("This is only an example, if anything.")]
    [InlineData("Здійснення запиту тут не головне.")]
    public void FixUkrainianWords_LeavesUkrainianAndEnglishAlone(string text)
        => Assert.Equal(text, InterviewHarness.FixUkrainianWords(text));

    [Fact]
    public void Humanize_FixesRussianWords()
        => Assert.Equal("Це значення читається через ref.", InterviewHarness.Humanize("Это значення читається через ref."));

    [Theory]
    [InlineData("```jsx\nconst v = inputRef.current.value;\n```", "```jsx\nconst v = inputRef.current.value;\n```")]
    [InlineData("Ось приклад:\n\n```sql\nCREATE INDEX ix ON users(email);\n```\n\nІ все.", "```sql\nCREATE INDEX ix ON users(email);\n```")]
    [InlineData("```\nconst v = 1;\n```", "```\nconst v = 1;\n```")]
    [InlineData("```sql\nBEGIN;\nCOMMIT;```", "```sql\nBEGIN;\nCOMMIT;\n```")]
    [InlineData("Код тут не потрібен.", null)]
    [InlineData("```jsx\nconst v = inputRef.current", null)]
    [InlineData("```\n\n```", null)]
    [InlineData("", null)]
    public void CodeBlockOf_ReturnsTheFirstFinishedCodeBlock(string reply, string? expected)
        => Assert.Equal(expected, InterviewHarness.CodeBlockOf(reply));

    private static readonly string[] Greetings =
        ["Добрий день, я Владислав.", "Вітаю, мене звати Владислав.", "Вітаю на співбесіді, я Владислав."];

    [Theory]
    [InlineData("Вітаю, мене звати Владислав. Розкажіть про себе?", "Вітаю, мене звати Владислав.")]
    [InlineData("  Добрий день, я Владислав. Розкажіть про себе?", "Добрий день, я Владислав.")]
    [InlineData("Добрий день, мене звати Владислав. Розкажіть про себе?", null)]
    public void GreetingOf_FindsTheGreetingAFirstMessageStartsWith(string message, string? expected)
        => Assert.Equal(expected, InterviewHarness.GreetingOf(message, Greetings));

    [Fact]
    public void PickGreeting_SkipsGreetingsOfTheLatestInterviews_ThenOnlyTheLastOne()
    {
        for (var seed = 0; seed < 50; seed++)
        {
            var random = new Random(seed);
            var earlier = new List<string> { "Добрий день, мене звати Владислав. Старе привітання?" };
            for (var i = 0; i < Greetings.Length; i++)
            {
                earlier.Add(InterviewHarness.PickGreeting(Greetings, earlier, random) + " Розкажіть про себе?");
            }

            Assert.Equal(Greetings.Length, earlier.Select(m => InterviewHarness.GreetingOf(m, Greetings)).OfType<string>().Distinct().Count());
            Assert.NotEqual(InterviewHarness.GreetingOf(earlier[^1], Greetings), InterviewHarness.PickGreeting(Greetings, earlier, random));
        }
    }

    [Theory]
    [InlineData("Розкажіть коротко про себе: досвід і стек?", "Розкажіть коротко про себе: досвід і стек?")]
    [InlineData("Добрий день, я Владислав. Розкажіть коротко про себе?", "Розкажіть коротко про себе?")]
    [InlineData("Добрий день! Розкажіть коротко про себе?", "Розкажіть коротко про себе?")]
    [InlineData("Добрий день. Мене звати Владислав, я проводжу співбесіду. Розкажіть про себе?", "Розкажіть про себе?")]
    [InlineData("Hi there, I'm Vladyslav; could you briefly tell me about your background?", "Could you briefly tell me about your background?")]
    [InlineData("Hello, my name is Vladyslav. Tell me about yourself?", "Tell me about yourself?")]
    [InlineData("Hi there, I'm Vladyslav.", "")]
    public void DropOwnGreeting_LeavesOnlyTheRequest(string reply, string expected)
        => Assert.Equal(expected, InterviewHarness.DropOwnGreeting(reply));

    [Theory]
    [InlineData("Що таке замикання (closure) у JavaScript? Наведіть практичний приклад.", "example")]
    [InlineData("What is a closure in JavaScript? Give a practical example.", "example")]
    [InlineData("Чим debounce відрізняється від throttle? Наведіть приклади, де ви застосували б кожен.", "example,compare")]
    [InlineData("How does debounce differ from throttle? Give an example where you would use each.", "example,compare")]
    [InlineData("Коли варто використовувати useMemo?", "when")]
    [InlineData("In which cases would you pick SSR?", "when")]
    [InlineData("Чим props відрізняються від state у React?", "compare")]
    [InlineData("How would you gradually migrate a large legacy frontend (for example from JavaScript to TypeScript)?", "")]
    [InlineData("Що таке Virtual DOM?", "")]
    public void FindQuestionAsks_FindsWhatTheQuestionExplicitlyAsksFor(string question, string expected)
        => Assert.Equal(expected, string.Join(",", InterviewHarness.FindQuestionAsks(question)));

    [Theory]
    [InlineData("Замикання — це функція, яка запам'ятовує своє лексичне оточення.", false)]
    [InlineData("Замикання — функція з оточенням. Наприклад, лічильник, що рахує виклики.", true)]
    [InlineData("const add = x => y => x + y; тут внутрішня функція бачить x.", true)]
    [InlineData("A closure remembers its scope, for example a counter.", true)]
    public void AnswerHasExample_SeesExampleWordsOrCode(string answer, bool expected)
        => Assert.Equal(expected, InterviewHarness.AnswerHasExample(answer));

    [Theory]
    [InlineData("frontend", true, false, "фронтенд")]
    [InlineData("frontend", true, true, "фронтенді")]
    [InlineData("backend", true, true, "бекенді")]
    [InlineData("qa", true, true, "QA")]
    [InlineData("devops", true, false, "DevOps")]
    [InlineData("pm", true, false, "PM")]
    [InlineData("frontend", false, false, "frontend")]
    [InlineData("qa", false, false, "QA")]
    public void DirectionName_IsWhatPeopleSay(string direction, bool isUk, bool inside, string expected)
        => Assert.Equal(expected, InterviewHarness.DirectionName(direction, isUk, inside));
}
