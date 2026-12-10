using System.Text.RegularExpressions;
using DevDialogue.Api.Models.Dtos;

namespace DevDialogue.Api.Services.AI;

/// <summary>
/// Rules of one interview session: how many questions, where the session is now,
/// which follow-up buttons to offer, how strict a score is for a level, how the
/// difficulty moves in adaptive mode, and how a reply must sound.
/// Pure logic without I/O, so it can be unit-tested.
/// </summary>
public static class InterviewHarness
{
    public const int DefaultTechnicalQuestions = 5;

    /// <summary>Kind of a transcript message, stored in <see cref="InterviewMessageDto.Kind"/>.</summary>
    public static class Kinds
    {
        public const string Intro = "intro";                  // greeting: "tell me about yourself"
        public const string IntroReaction = "intro_reaction"; // short reply to the intro, not scored
        public const string Question = "question";            // technical question
        public const string Evaluation = "evaluation";        // reply to a scored answer (criteria with "total")
        public const string Retry = "retry";                  // answer not accepted, asks again
        public const string Reference = "reference";          // reference answer in plain words
        public const string Explanation = "explanation";      // why the answer got its score
        public const string Notice = "notice";                // a note that changes nothing, e.g. the model was too slow
        public const string VoiceAnswer = "voice";            // candidate's answer dictated through the microphone
    }

    /// <summary>Shown when the model gave no reply in time; the button stays, so the candidate can ask again.</summary>
    public static string SlowModelReply(bool isUk)
        => isUk
            ? "Модель відповідає довго. Спробуйте ще раз."
            : "The model is taking too long to reply. Please try again.";

    public static class Actions
    {
        public const string ExplainReference = "explain_reference";
        public const string ExplainAnswer = "explain_answer";
        public const string NextQuestion = "next_question";
        public const string Finish = "finish";
    }

    public static readonly string[] Levels = ["junior", "middle", "senior"];

    public static int TechnicalQuestions(IConfiguration? config)
    {
        var configured = config?.GetValue<int?>("Interview:TechnicalQuestions") ?? DefaultTechnicalQuestions;
        return Math.Clamp(configured, 1, 15);
    }

    // ---------- Session progress ----------

    public sealed record Progress(
        bool IntroDone,
        int QuestionsAsked,
        int QuestionsAnswered,
        bool AwaitingFollowUp,
        bool ReferenceShown,
        bool ExplanationShown);

    /// <summary>True when the transcript was written by this harness (messages carry a kind).</summary>
    public static bool UsesKinds(IReadOnlyList<InterviewMessageDto> transcript)
        => transcript.Any(m => !string.IsNullOrEmpty(m.Kind));

    /// <summary>
    /// Older reports kept only the first 180 characters of an answer plus «...».
    /// The transcript has the whole answer, so it goes back into the report.
    /// </summary>
    public static InterviewFeedbackDto RestoreFullAnswers(InterviewFeedbackDto feedback, IReadOnlyList<InterviewMessageDto> transcript)
    {
        const int oldLimit = 180;
        return feedback.QuestionScores is null ? feedback : feedback with
        {
            QuestionScores = feedback.QuestionScores.Select(q =>
            {
                if (q.UserAnswer.Length != oldLimit + 3 || !q.UserAnswer.EndsWith("...", StringComparison.Ordinal))
                {
                    return q;
                }
                var full = transcript.FirstOrDefault(m => m.Role == "user"
                    && Regex.Replace(m.Content.Trim(), @"\s+", " ").StartsWith(q.UserAnswer[..oldLimit], StringComparison.Ordinal));
                return full is null ? q : q with { UserAnswer = full.Content.Trim() };
            }).ToList()
        };
    }

    /// <summary>
    /// How many times the interviewer may ask to answer the same question again.
    /// After that a weak answer is scored, so a candidate who does not know never gets stuck.
    /// </summary>
    public const int MaxRetriesPerQuestion = 1;

    /// <summary>"Try again" replies since the current question (or the intro) was asked.</summary>
    public static int RetriesForCurrentQuestion(IReadOnlyList<InterviewMessageDto> transcript)
    {
        var start = -1;
        for (var i = transcript.Count - 1; i >= 0; i--)
        {
            if (transcript[i].Kind is Kinds.Question or Kinds.Intro)
            {
                start = i;
                break;
            }
        }
        var retries = 0;
        for (var i = start + 1; i < transcript.Count; i++)
        {
            if (transcript[i].Kind == Kinds.Retry)
            {
                retries++;
            }
        }
        return retries;
    }

    public static bool CanAskToRetry(IReadOnlyList<InterviewMessageDto> transcript)
        => !UsesKinds(transcript) || RetriesForCurrentQuestion(transcript) < MaxRetriesPerQuestion;

    // The interviewer speaks Ukrainian on "ви". The prompt asks for it; when the model still
    // slips into "ти", FindInformalUk catches it and the reply is asked for again.
    private static readonly HashSet<string> InformalWords = new(StringComparer.OrdinalIgnoreCase)
    {
        "ти", "тебе", "тобі", "тобою",
        "твій", "твоя", "твоє", "твої", "твою", "твого", "твоєї", "твоєму", "твоїй", "твоїм", "твоїх", "твоєю",
        "розкажи", "поясни", "спробуй", "напиши", "опиши", "наведи", "назви", "уяви", "скажи", "подумай",
        "відповідай", "давай", "глянь", "подивись", "подивися", "порівняй", "зверни", "згадай", "уточни", "додай",
        "продовж", "повтори", "переходь", "тримай", "почни", "покажи", "перевір", "врахуй", "зосередься",
        "хвилюйся", "вибач", "звертай", "повернись", "постарайся", "дивись", "пам'ятай", "знай", "слухай"
    };

    private static readonly Regex Word = new(@"[\p{L}'’]+", RegexOptions.Compiled);
    // Present tense, 2nd person singular: "знаєш", "можеш", "говориш", "сміється" is not one of them.
    private static readonly Regex SecondPersonVerb = new(@"^\p{L}{2,}(єш|еш|иш|їш)(ся)?$", RegexOptions.Compiled | RegexOptions.IgnoreCase);
    // Tech words that only look like "знаєш"-type verbs.
    private static readonly HashSet<string> NotVerbs = new(StringComparer.OrdinalIgnoreCase)
    {
        "рефреш", "фреш", "флеш", "кліш", "фетиш", "англіш", "бекеш"
    };

    private static bool IsSecondPersonVerb(string word)
        => word.Length >= 5 && SecondPersonVerb.IsMatch(word) && !NotVerbs.Contains(word);

    /// <summary>"Ти" forms in a Ukrainian reply (pronouns, imperatives, 2nd person verbs); empty when there are none.</summary>
    public static List<string> FindInformalUk(string? text)
    {
        var found = new List<string>();
        if (string.IsNullOrWhiteSpace(text))
        {
            return found;
        }
        foreach (Match m in Word.Matches(text))
        {
            var low = m.Value.ToLowerInvariant().Replace('’', '\'');
            if (InformalWords.Contains(low) || IsSecondPersonVerb(m.Value))
            {
                found.Add(m.Value);
            }
        }
        return found;
    }

    /// <summary>
    /// How often Ukrainian model replies slipped into "ти" since the process started:
    /// replies checked, replies asked for again, and replies replaced by a template.
    /// </summary>
    public static class FormalAddressStats
    {
        private static int _checked, _retried, _fellBack;

        public static int Checked => Volatile.Read(ref _checked);
        public static int Retried => Volatile.Read(ref _retried);
        public static int FellBack => Volatile.Read(ref _fellBack);

        public static void CountChecked() => Interlocked.Increment(ref _checked);
        public static void CountRetried() => Interlocked.Increment(ref _retried);
        public static void CountFellBack() => Interlocked.Increment(ref _fellBack);
    }

    // After the reaction to a scored answer the candidate can only ask for an explanation or go on,
    // so a question there leaves them stuck. FindQuestion catches one and the reaction is asked for again.
    private static readonly HashSet<string> RequestWordsUk = new(StringComparer.OrdinalIgnoreCase)
    {
        "уточніть", "поясніть", "розкажіть", "опишіть", "додайте", "доповніть", "наведіть",
        "розкрийте", "назвіть", "скажіть", "покажіть"
    };

    private static readonly Regex RequestPhrase = new(
        @"(?:^|[.!…]\s+)а\s+(?:як|що|чому|чи|де|коли)(?!\p{L})"
        + @"|(?<!\p{L})чи\s+(?:могли|можете|можна)(?!\p{L})"
        + @"|(?<!\p{L})варто\s+(?:уточнити|пояснити|розповісти|описати|додати|доповнити)(?!\p{L})"
        + @"|\byou\s+(?:should|might\s+want\s+to)\s+(?:clarify|explain|elaborate|describe|add)\b"
        + @"|\b(?:could|can|would|will)\s+you\b"
        + @"|\b(?:did|have)\s+you\s+(?:consider|considered|think|thought|try|tried)\b"
        + @"|\b(?:what|how)\s+about\b"
        + @"|(?:^|[.!…]\s+)(?:explain|clarify|elaborate|describe|tell\s+me|walk\s+me\s+through|expand|add|name)\b",
        RegexOptions.Compiled | RegexOptions.IgnoreCase);

    /// <summary>A question or a request to clarify, add or explain in a reply (the words found); empty when there is none.</summary>
    public static List<string> FindQuestion(string? text)
    {
        var found = new List<string>();
        if (string.IsNullOrWhiteSpace(text))
        {
            return found;
        }
        if (text.Contains('?'))
        {
            found.Add("?");
        }
        found.AddRange(Word.Matches(text).Select(m => m.Value).Where(RequestWordsUk.Contains));
        found.AddRange(RequestPhrase.Matches(text).Select(m => m.Value.TrimStart('.', '!', '…', ' ')));
        return found;
    }

    /// <summary>Words that grade an answer like a teacher would; the interviewer states facts instead.</summary>
    public static readonly IReadOnlyList<string> VerdictPhrases =
    [
        "чітко опис", "чітко поясн", "добре опис", "добре поясн", "це достатньо", "цього достатньо",
        "правильно зрозумі", "ви правильно", "це правильно", "чудово", "відмінно", "гарна база", "хороша база", "гарний старт", "це цікаво", "цікава думка",
        "clearly described", "clearly explained", "well explained", "explained well", "described well",
        "that's enough", "that is enough", "understood correctly", "understood it correctly", "you correctly", "you rightly",
        "that's right", "that is right", "that's correct", "that is correct", "great", "excellent",
        "correctly point", "correctly identif", "correctly stat", "correctly not", "stated correctly", "was accurate", "were accurate",
        "good foundation", "solid foundation", "good base", "good start", "interesting"
    ];

    /// <summary>Reproaches: the interviewer never tells the candidate they got confused or made a mistake, and never mocks them.</summary>
    public static readonly IReadOnlyList<string> ReproachPhrases =
    [
        "заплутал", "помилил", "незрозуміло, що ви мали на увазі", "не зрозумів, що ви мали на увазі",
        "не зовсім зрозуміло, що ви мали на увазі",
        "you got confused", "you're confused", "you are confused", "you made a mistake", "you were wrong",
        "unclear what you meant", "not sure what you meant", "not clear what you meant",
        // Sarcasm at a junk answer: «Серйозно? Ви написали…», "Seriously? You gave me…".
        "серйозно?", "seriously", "really?"
    ];

    /// <summary>
    /// Quoted words of a reply that come from the candidate's answer: «Huck-юз-ефект», "useEffect", 'hook'.
    /// A dictated answer must not be quoted back, since speech recognition may have garbled those words.
    /// </summary>
    public static List<string> FindQuotedAnswerWords(string? reply, string? answer)
    {
        if (string.IsNullOrWhiteSpace(reply) || string.IsNullOrWhiteSpace(answer)) return [];
        static HashSet<string> Words(string text) => Regex.Matches(text.ToLowerInvariant(), @"[\p{L}\p{N}][\p{L}\p{N}'’-]{2,}")
            .Select(m => m.Value).ToHashSet();
        var answerWords = Words(answer);
        var quotes = Regex.Matches(reply, @"«([^«»]{1,80})»|[""“„]([^""“”„]{1,80})[""”]|(?<!\p{L})'([^']{1,80})'(?!\p{L})");
        return quotes
            .Select(m => m.Groups[1].Success ? m.Groups[1].Value : m.Groups[2].Success ? m.Groups[2].Value : m.Groups[3].Value)
            .Where(q => Words(q).Overlaps(answerWords))
            .Select(q => q.Trim())
            .Distinct()
            .ToList();
    }

    /// <summary>
    /// Untrue things said about an «I don't know» answer: that the candidate forgot (unless they said so)
    /// and that the answer can't be scored (it is scored 0).
    /// </summary>
    public static List<string> FindRefusalFalseClaims(string? reply, string? answer)
    {
        var said = Regex.IsMatch(answer ?? string.Empty, @"забу|не пам|forg|don'?t remember", RegexOptions.IgnoreCase);
        return FindPhrases(reply, said ? RefusalScoreClaims : [.. RefusalForgotClaims, .. RefusalScoreClaims]);
    }

    private static readonly IReadOnlyList<string> RefusalForgotClaims =
        ["забули", "забувся", "забулася", "вилетіло з голови", "you forgot", "forgotten", "slipped your mind"];

    private static readonly IReadOnlyList<string> RefusalScoreClaims =
    [
        "не можемо поставити", "не можу поставити", "неможливо поставити", "не можна поставити",
        "не можемо оцінити", "не можу оцінити", "неможливо оцінити",
        "can't score", "cannot score", "can't give a score", "cannot give a score", "can't grade", "cannot grade",
        "can't rate", "cannot rate", "unable to score", "unable to rate"
    ];

    /// <summary>Phrases that call an answer wrong; a reaction to a 60+ answer that is only incomplete must not use them.</summary>
    public static readonly IReadOnlyList<string> WrongClaimPhrases =
    [
        "це не так", "не зовсім так", "не зовсім правильно", "це неправильно",
        "це хибн", "це помилк", "насправді це не",
        "that's not quite", "that is not quite", "not quite right", "not quite accurate", "that's not right", "that's not true",
        "that's not accurate", "isn't accurate", "is not accurate", "that's incorrect", "is incorrect", "that's not how"
    ];

    private static readonly (Regex Pattern, string Replacement)[] VerdictFixes =
    [
        // A bare «Вірно.» or «Right.» before the substance is a grade, not a reaction: the sentence goes.
        (new Regex(@"^\s*(?:вірно|правильно|так|correct|right)[.!]\s+(?=\S)", RegexOptions.IgnoreCase), ""),
        // «Ви правильно описали» -> «Ви описали»: the fact stays, the grade goes.
        (new Regex(@"(?<!\p{L})(ви|you)\s+(правильно|вірно|чітко|добре|correctly|rightly|clearly)\s+(?=\p{L})", RegexOptions.IgnoreCase), "$1 "),
        // «…, а це правильно.» -> «….»
        (new Regex(@",?\s*(?:(?:а|і|й|and)\s+)?(?:це|that's|that\s+is)\s+(?:правильно|вірно|right|correct)(?=[.!;]|$)", RegexOptions.IgnoreCase), ""),
        // «It correctly points out», «You stated correctly that» -> without «correctly».
        (new Regex(@"\s+(?:correctly|rightly)(?=\s+(?:states?|stated|points?|pointed|notes?|noted|identifies|identified|describes?|described|explains?|explained|mentions?|mentioned|says?|said)\b)|(?<=\b(?:stated|noted|pointed out|identified|described|explained|mentioned|said))\s+(?:correctly|rightly)(?=\s+that\b)", RegexOptions.IgnoreCase), ""),
        // A whole sentence that only grades: «That part was accurate.»
        (new Regex(@"(?:(?<=[.!?])\s+|^)(?:that|this)(?:\s+part)?\s+(?:was|is)\s+(?:accurate|correct|right)\.(?=\s|$)", RegexOptions.IgnoreCase), ""),
        // A whole sentence that grades how the answer matches: «Це правильно відображає загальну ідею.»
        (new Regex(@"(?:(?<=[.!?])\s+|^)(?:це|ця\s+відповідь|this|that|it|your\s+answer)\s+(?:загалом\s+|в\s+цілому\s+|цілком\s+|generally\s+)?(?:правильно|вірно|добре|точно|correctly|accurately|well)\s+(?:відображає|передає|описує|розкриває|відповідає|reflects|captures|conveys|describes|covers)[^.!?]*[.!](?=\s|$)", RegexOptions.IgnoreCase), ""),
    ];

    // «Ще важливо зазначити механізм очищення…» -> «Механізм очищення…»: the prompt bans it, but the model
    // still opens sentences with it, so the code cuts it like a verdict. Group 1 is the next letter.
    private static readonly Regex FillerOpening = new(
        @"(?<=^\s*|[.!?]\s+)(?:ще\s+|також\s+|і\s+|й\s+|also\s+|but\s+)?"
        + @"(?:(?:також\s+)?(?:важливо|варто|слід)\s+(?:також\s+)?(?:зазначити|відзначити|згадати|додати|підкреслити)"
        + @"|it(?:'s|\s+is)\s+(?:also\s+)?(?:worth\s+(?:noting|mentioning)|important\s+to\s+(?:note|mention)))"
        + @"(?:\s*,?\s*(?:що|that)(?!\p{L}))?\s*[:,]?\s*(\p{L})",
        RegexOptions.IgnoreCase);

    // The interviewer talks about the candidate, not himself: «Мені потрібно було чіткіше проговорити» ->
    // «Вам варто було…». «Мені треба було почути» is the interviewer's own wish and stays.
    private static readonly (Regex Pattern, string Replacement)[] FirstPersonFixes =
    [
        (new Regex(@"(?<!\p{L})мені\s+(?:потрібно|треба|варто|слід)\s+було(?!\p{L})(?!\s+(?:почути|чути|побачити|дізнатися|знати))", RegexOptions.IgnoreCase), "вам варто було"),
        (new Regex(@"(?<!\p{L})я\s+(?:мав|мала|мусив|мусила)\s+би(?!\p{L})(?!\s+(?:почути|побачити|дізнатися))", RegexOptions.IgnoreCase), "варто було"),
        (new Regex(@"(?<!\p{L})I\s+(?:needed|had)\s+to(?!\p{L})(?!\s+(?:hear|see|know|learn))"), "you needed to"),
        (new Regex(@"(?<!\p{L})I\s+should\s+have(?!\p{L})(?!\s+(?:heard|seen))"), "you could have"),
    ];

    /// <summary>
    /// Takes the grade out of a sentence that states a fact («Ви правильно описали X» becomes «Ви описали X»)
    /// and cuts filler openings like «Ще важливо зазначити».
    /// </summary>
    public static string StripVerdicts(string text)
    {
        var result = VerdictFixes.Aggregate(text ?? string.Empty, (current, fix) => fix.Pattern.Replace(current, fix.Replacement));
        // A replacement that opens a sentence gets a capital: «Мені…» -> «Вам…», «…, мені…» -> «…, вам…».
        result = FirstPersonFixes.Aggregate(result, (current, fix) => fix.Pattern.Replace(current, m =>
            StartsSentence(current, m.Index) ? char.ToUpperInvariant(fix.Replacement[0]) + fix.Replacement[1..] : fix.Replacement));
        // A Cyrillic word now opens the sentence and gets a capital; a Latin one (useEffect) stays as it is.
        result = FillerOpening.Replace(result, m =>
        {
            var letter = m.Groups[1].Value[0];
            return (letter is >= 'а' and <= 'я' or 'і' or 'ї' or 'є' or 'ґ' ? char.ToUpperInvariant(letter) : letter).ToString();
        });
        return CapitalizeFirst(result.TrimStart());
    }

    // Latin letters that look like Cyrillic ones. H is not here: in «Hук» it stands for «Х», not «Н».
    private static readonly Dictionary<char, char> LatinLookalikes = new()
    {
        ['A'] = 'А', ['B'] = 'В', ['C'] = 'С', ['E'] = 'Е', ['I'] = 'І', ['K'] = 'К', ['M'] = 'М',
        ['O'] = 'О', ['P'] = 'Р', ['T'] = 'Т', ['X'] = 'Х', ['a'] = 'а', ['c'] = 'с', ['e'] = 'е', ['i'] = 'і',
        ['o'] = 'о', ['p'] = 'р', ['x'] = 'х', ['y'] = 'у'
    };

    private static readonly Regex MixedWord = new(@"\p{L}*(?:\p{IsCyrillic}[A-Za-z]|[A-Za-z]\p{IsCyrillic})\p{L}*", RegexOptions.Compiled);

    /// <summary>
    /// A word with Cyrillic and Latin letters together («Hук») gets its look-alike Latin letters in Cyrillic.
    /// A word with other Latin letters is left as it is. «зі useEffect» becomes «з useEffect».
    /// </summary>
    public static string FixMixedScript(string text)
    {
        // «Hук», «Hуки»: the model writes this root with a Latin H every time, and it means «Х». Only this root.
        text = Regex.Replace(text, @"(?<!\p{L})H(?=ук)", "Х");
        text = Regex.Replace(text, @"(?<!\p{L})h(?=ук)", "х");
        // A Russian «из» in Ukrainian text: «з».
        text = Regex.Replace(text, @"(?<!\p{L})Из(?!\p{L})", "З");
        text = Regex.Replace(text, @"(?<!\p{L})из(?!\p{L})", "з");
        text = MixedWord.Replace(text, m =>
            m.Value.All(c => !(c is >= 'A' and <= 'Z' or >= 'a' and <= 'z') || LatinLookalikes.ContainsKey(c))
                ? new string(m.Value.Select(c => LatinLookalikes.TryGetValue(c, out var cyr) ? cyr : c).ToArray())
                : m.Value);
        return Regex.Replace(text, @"(?<!\p{L})([Зз])і(\s+)(?=[A-Za-z])", "$1$2");
    }

    // Russian words the model slips into Ukrainian text, each with the one Ukrainian word that fits in its place,
    // and «здійснювати»-type officialese with a plain verb of the same form. Words with more than one possible
    // replacement («работает», «здійснення») are not here: the live-run judge only flags them.
    private static readonly (string From, string To)[] UkrainianWordFixes =
    [
        ("при работе", "під час роботи"), ("потому что", "тому що"),
        ("это", "це"), ("также", "також"), ("если", "якщо"), ("чтобы", "щоб"), ("что", "що"), ("как", "як"),
        ("нужно", "потрібно"), ("только", "тільки"), ("когда", "коли"), ("или", "або"), ("еще", "ще"), ("ещё", "ще"),
        ("который", "який"), ("которая", "яка"), ("которое", "яке"), ("которые", "які"), ("которого", "якого"),
        ("которой", "якої"), ("которых", "яких"), ("котором", "якому"), ("которым", "яким"),
        ("здійснюється", "відбувається"), ("здійснюються", "відбуваються"), ("здійснює", "робить"),
        ("здійснюють", "роблять"), ("здійснити", "зробити"), ("здійснювати", "робити")
    ];

    private static readonly Regex UkrainianWordFix = new(
        @"(?<!\p{L})(?:" + string.Join("|", UkrainianWordFixes.Select(f => Regex.Escape(f.From).Replace(@"\ ", @"\s+"))) + @")(?!\p{L})",
        RegexOptions.Compiled | RegexOptions.IgnoreCase);

    /// <summary>Russian words in Ukrainian text («это», «который») and «здійснюється» become the Ukrainian words a person says.</summary>
    public static string FixUkrainianWords(string text)
        => UkrainianWordFix.Replace(text, m =>
        {
            var key = Regex.Replace(m.Value.ToLowerInvariant(), @"\s+", " ");
            var to = UkrainianWordFixes.First(f => f.From == key).To;
            return char.IsUpper(m.Value[0]) ? char.ToUpper(to[0]) + to[1..] : to;
        });

    /// <summary>Words outside code that still mix Cyrillic and Latin letters («Hук») after <see cref="FixMixedScript"/>.</summary>
    public static List<string> FindMixedWords(string? text)
        => string.IsNullOrEmpty(text) ? [] : MixedWord.Matches(CodeFence.Replace(text, " ")).Select(m => m.Value).Distinct().ToList();

    /// <summary>The <paramref name="phrases"/> found in a reply (each counts from the start of a word), case ignored.</summary>
    public static List<string> FindPhrases(string? text, IReadOnlyList<string> phrases)
        => string.IsNullOrWhiteSpace(text)
            ? []
            : phrases.Where(p => Regex.IsMatch(text, $@"(?<!\p{{L}}){Regex.Escape(p)}", RegexOptions.IgnoreCase)).ToList();

    /// <summary>How often reactions to a scored answer asked the candidate something: asked for again, then replaced by a template.</summary>
    public static class ReactionQuestionStats
    {
        private static int _retried, _fellBack;

        public static int Retried => Volatile.Read(ref _retried);
        public static int FellBack => Volatile.Read(ref _fellBack);

        public static void CountRetried() => Interlocked.Increment(ref _retried);
        public static void CountFellBack() => Interlocked.Increment(ref _fellBack);
    }

    /// <summary>Reply when an answer that misses the question is scored instead of retried.</summary>
    public static string NotCountedReply(bool isUk)
        => isUk
            ? "Це не відповідь на питання, тому зарахувати її не можу."
            : "That does not answer the question, so I can't count it.";

    public static Progress ReadProgress(IReadOnlyList<InterviewMessageDto> transcript)
    {
        var introDone = transcript.Any(m => m.Kind == Kinds.IntroReaction);
        var asked = transcript.Count(m => m.Kind == Kinds.Question);
        var answered = transcript.Count(m => m.Kind == Kinds.Evaluation);

        // Follow-up buttons stay open from the last evaluation until the next question.
        var lastEvaluation = LastIndexOfKind(transcript, Kinds.Evaluation);
        var lastQuestion = LastIndexOfKind(transcript, Kinds.Question);
        var awaiting = lastEvaluation >= 0 && lastEvaluation > lastQuestion;
        var referenceShown = false;
        var explanationShown = false;
        if (awaiting)
        {
            for (var i = lastEvaluation + 1; i < transcript.Count; i++)
            {
                referenceShown |= transcript[i].Kind == Kinds.Reference;
                explanationShown |= transcript[i].Kind == Kinds.Explanation;
            }
        }

        return new Progress(introDone, asked, answered, awaiting, referenceShown, explanationShown);
    }

    /// <summary>Buttons offered after an answer was scored.</summary>
    public static List<string> FollowUpActions(Progress progress, int totalQuestions)
    {
        var actions = new List<string>();
        if (!progress.AwaitingFollowUp)
        {
            return actions;
        }
        if (!progress.ReferenceShown) actions.Add(Actions.ExplainReference);
        if (!progress.ExplanationShown) actions.Add(Actions.ExplainAnswer);
        actions.Add(progress.QuestionsAnswered >= totalQuestions ? Actions.Finish : Actions.NextQuestion);
        return actions;
    }

    /// <summary>Index of the question (or intro) the user message at <paramref name="userIndex"/> answers, or -1.</summary>
    public static int FindQuestionIndexBefore(IReadOnlyList<InterviewMessageDto> transcript, int userIndex)
    {
        for (var i = userIndex - 1; i >= 0; i--)
        {
            if (transcript[i].Kind is Kinds.Question or Kinds.Intro)
            {
                return i;
            }
        }
        return -1;
    }

    /// <summary>Scores of all answered technical questions, in order.</summary>
    public static List<int> AnsweredScores(IReadOnlyList<InterviewMessageDto> transcript)
        => transcript
            .Where(m => m.Kind == Kinds.Evaluation && m.Criteria != null && m.Criteria.ContainsKey("total"))
            .Select(m => m.Criteria!["total"])
            .ToList();

    private static int LastIndexOfKind(IReadOnlyList<InterviewMessageDto> transcript, string kind)
    {
        for (var i = transcript.Count - 1; i >= 0; i--)
        {
            if (transcript[i].Kind == kind) return i;
        }
        return -1;
    }

    // ---------- Difficulty ----------

    /// <summary>
    /// Level of the next question. Without adaptive mode it is always the chosen level.
    /// In adaptive mode it starts at the chosen level, goes one step up after a strong
    /// answer (80+) and one step down after a weak one (40 or less).
    /// </summary>
    public static string NextQuestionLevel(string baseLevel, IEnumerable<int> previousScores, bool adaptive)
    {
        var normalized = (baseLevel ?? "junior").Trim().ToLowerInvariant();
        var index = Array.IndexOf(Levels, normalized);
        if (index < 0) index = 0;
        if (!adaptive)
        {
            return Levels[index];
        }

        foreach (var score in previousScores)
        {
            if (score >= 80) index++;
            else if (score <= 40) index--;
            index = Math.Clamp(index, 0, Levels.Length - 1);
        }
        return Levels[index];
    }

    // ---------- Scoring ----------

    public sealed record CriteriaScores(int Accuracy, int Completeness, int Terminology, int Clarity);

    /// <summary>
    /// Keeps the four criteria consistent with the verdict, the answer length and the level,
    /// so the same kind of answer gets the same kind of score.
    /// </summary>
    public static CriteriaScores Calibrate(string verdict, CriteriaScores raw, string level, string answer)
    {
        int acc = Math.Clamp(raw.Accuracy, 0, 100);
        int comp = Math.Clamp(raw.Completeness, 0, 100);
        int term = Math.Clamp(raw.Terminology, 0, 100);
        int clar = Math.Clamp(raw.Clarity, 0, 100);

        var normalizedLevel = (level ?? "junior").Trim().ToLowerInvariant();
        var normalizedVerdict = (verdict ?? string.Empty).Trim().ToLowerInvariant();
        switch (normalizedVerdict)
        {
            case "nonsense":
            case "refusal":
                return new CriteriaScores(0, 0, 0, 0);
            case "wrong":
                acc = Math.Min(acc, 25);
                comp = Math.Min(comp, 35);
                term = Math.Min(term, 40);
                clar = Math.Min(clar, 50);
                break;
            case "vague":
                // On topic, but only general words: stays below 50.
                acc = Math.Clamp(acc, 20, 45);
                comp = Math.Min(comp, 35);
                term = Math.Min(term, 50);
                clar = Math.Min(clar, 55);
                break;
            case "partial":
                // The same half-answer is worth less from a senior than from a junior.
                var (accCap, compCap) = normalizedLevel switch
                {
                    "senior" => (60, 55),
                    "middle" => (65, 65),
                    _ => (70, 70)
                };
                acc = Math.Clamp(acc, 35, accCap);
                comp = Math.Min(comp, compCap);
                break;
            case "solid":
                acc = Math.Max(acc, 70);
                break;
        }

        if (normalizedVerdict != "solid")
        {
            // Good wording cannot make up for missing substance.
            term = Math.Min(term, acc + 20);
            clar = Math.Min(clar, acc + 25);
        }

        var words = CountWords(answer);
        if (words < 8)
        {
            comp = Math.Min(comp, 30);
            clar = Math.Min(clar, 50);
        }
        else if (words < 20)
        {
            comp = Math.Min(comp, 60);
        }

        if (normalizedLevel == "senior" && words < 40)
        {
            comp = Math.Min(comp, 70);
        }
        else if (normalizedLevel == "middle" && words < 25)
        {
            comp = Math.Min(comp, 75);
        }

        return new CriteriaScores(acc, comp, term, clar);
    }

    public static int CountWords(string? text)
        => Regex.Matches(text ?? string.Empty, @"[\p{L}\p{N}][\p{L}\p{N}'’\-\.#+]*").Count;

    // ---------- How the interviewer talks ----------

    /// <summary>
    /// How the reaction to a strong answer starts: one of <paramref name="confirmations"/>, or null for none
    /// (straight to a detail). Openings of the earlier reactions in this interview are skipped; once all are used,
    /// only the last one is, so two reactions in a row never start the same way.
    /// </summary>
    public static string? PickOpening(IReadOnlyList<string> confirmations, IReadOnlyList<string> earlierReactions, Random random)
    {
        var options = confirmations.Select(c => (string?)c).Append(null).ToList();
        var used = earlierReactions.Select(r => OpeningOf(r, confirmations)).ToList();
        return PickUnused(options, used, random);
    }

    // An option not used yet; once all are, any but the last used one.
    private static T PickUnused<T>(IReadOnlyList<T> options, IReadOnlyList<T> used, Random random)
    {
        var fresh = options.Where(o => !used.Contains(o)).ToList();
        if (fresh.Count == 0)
        {
            fresh = options.Where(o => !EqualityComparer<T>.Default.Equals(o, used[^1])).ToList();
        }
        return fresh[random.Next(fresh.Count)];
    }

    /// <summary>A way to say what was missing: <see cref="Text"/> goes to the model, <see cref="Marker"/> finds it in a reaction.</summary>
    public sealed record GapForm(string Marker, string Text);

    /// <summary>Gap forms from a prompt section, one «marker | form» per line.</summary>
    public static List<GapForm> ParseGapForms(string section)
        => section.Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries)
            .Select(line => line.Split('|', 2, StringSplitOptions.TrimEntries))
            .Where(parts => parts.Length == 2 && parts[0].Length > 0 && parts[1].Length > 0)
            .Select(parts => new GapForm(parts[0], parts[1]))
            .ToList();

    /// <summary>The gap form a reaction uses: the one whose marker comes first in it, or null.</summary>
    public static GapForm? GapFormOf(string reaction, IReadOnlyList<GapForm> forms)
        => forms.Select(f => (Form: f, At: reaction.IndexOf(f.Marker, StringComparison.OrdinalIgnoreCase)))
            .Where(x => x.At >= 0)
            .OrderBy(x => x.At)
            .Select(x => x.Form)
            .FirstOrDefault();

    /// <summary>What a question explicitly asks for besides the explanation: "example", "compare", "when".</summary>
    public static class Asks
    {
        public const string Example = "example";
        public const string Compare = "compare";
        public const string When = "when";
    }

    private static readonly (string Ask, Regex Pattern)[] AskPatterns =
    [
        // Asked for, not just named: «Наведіть приклад», «Give an example»; «(for example from JS to TS)» is not an ask.
        (Asks.Example, new Regex(@"(?<!\p{L})(?:наведіть|наведи|дайте|дай|покажіть|покажи)\s+(?:\p{L}+\s+){0,2}приклад|(?<!\p{L})(?:з|на)\s+приклад(?:ом|і|ах)(?!\p{L})|(?<!\p{L})(?:give|provide|show|share)\s+(?:\p{L}+\s+){0,2}examples?(?!\p{L})|with\s+an?\s+example", RegexOptions.IgnoreCase)),
        (Asks.Compare, new Regex(@"чим\s+(?:\p{L}+\s+){0,3}відрізня|різниц\p{L}*|порівня\p{L}*|(?<!\p{L})(?:differ\p{L}*|compare\p{L}*)|\bvs\.?\s", RegexOptions.IgnoreCase)),
        (Asks.When, new Regex(@"коли\s+(?:(?:варто|слід|краще|ви|його|її|їх)\s+){0,2}(?:використов|застосов|обира|вибира|бра)\p{L}*|(?:у|в)\s+яких\s+(?:сценаріях|випадках|ситуаціях)|when\s+(?:would|should|do|to)\s+(?:you\s+)?(?:use|choose|apply|pick|prefer)|in\s+(?:which|what)\s+(?:scenarios|cases|situations)", RegexOptions.IgnoreCase)),
    ];

    /// <summary>
    /// What the question explicitly asks for (an example, a comparison, when to use it). A missing one is
    /// the main gap of the answer, so the reaction and the score explanation are told to name it first.
    /// </summary>
    public static List<string> FindQuestionAsks(string question)
        => AskPatterns.Where(a => a.Pattern.IsMatch(question ?? string.Empty)).Select(a => a.Ask).ToList();

    private static readonly Regex ExampleInAnswer = new(
        @"(?<!\p{L})(?:наприклад|приклад\p{L}*|скажімо|уявімо|уявіть|як-от|for\s+example|for\s+instance|e\.g\.|example|such\s+as|let's\s+say|say\s+we)(?!\p{L})"
        + @"|```|=>|(?<!\p{L})(?:function|const|let|var|return)\s",
        RegexOptions.IgnoreCase);

    /// <summary>True when the answer gives some example: the words «наприклад», «скажімо», «for example» or a piece of code.</summary>
    public static bool AnswerHasExample(string answer) => ExampleInAnswer.IsMatch(answer ?? string.Empty);

    /// <summary>True when a reply talks about an example («прикладу», «an example»).</summary>
    public static bool MentionsExample(string reply)
        => Regex.IsMatch(reply ?? string.Empty, @"(?<!\p{L})(?:приклад\p{L}*|example\p{L}*)", RegexOptions.IgnoreCase);

    /// <summary>
    /// True when a reaction says what was missing in one of the gap <paramref name="forms"/>,
    /// or says plainly that nothing is (<paramref name="nothing"/>), instead of only retelling a fact.
    /// </summary>
    public static bool NamesGap(string reaction, IReadOnlyList<GapForm> forms, GapForm? nothing)
        => GapFormOf(reaction, forms) != null
           || (nothing != null && reaction.Contains(nothing.Marker, StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// How this reaction says what was missing: a form no earlier reaction in this interview used;
    /// once all are used, any but the last one used.
    /// </summary>
    public static GapForm PickGapForm(IReadOnlyList<GapForm> forms, IReadOnlyList<string> earlierReactions, Random random)
    {
        var used = earlierReactions.Select(r => GapFormOf(r, forms)).OfType<GapForm>().ToList();
        return PickUnused(forms, used, random);
    }

    /// <summary>The greeting a first message starts with, or null.</summary>
    public static string? GreetingOf(string message, IReadOnlyList<string> greetings)
        => greetings.OrderByDescending(g => g.Length)
            .FirstOrDefault(g => message.TrimStart().StartsWith(g, StringComparison.OrdinalIgnoreCase));

    /// <summary>
    /// The greeting for a new interview: one that none of <paramref name="earlierFirstMessages"/> (the latest interviews,
    /// oldest first) started with; once all are used, any but the last one used.
    /// </summary>
    /// <summary>
    /// The direction as people say it: «фронтенд», «QA»; with <paramref name="inside"/> the Ukrainian
    /// form after «у» («у фронтенді»). The code keys (frontend, qa) are never shown in capitals.
    /// </summary>
    public static string DirectionName(string direction, bool isUk, bool inside = false)
    {
        var key = direction.Trim().ToLowerInvariant();
        if (!isUk)
        {
            return key switch
            {
                "qa" => "QA",
                "devops" => "DevOps",
                "pm" => "PM",
                _ => key
            };
        }
        return key switch
        {
            "frontend" => inside ? "фронтенді" : "фронтенд",
            "backend" => inside ? "бекенді" : "бекенд",
            "qa" => "QA",
            "devops" => "DevOps",
            "pm" => "PM",
            _ => key
        };
    }

    public static string PickGreeting(IReadOnlyList<string> greetings, IReadOnlyList<string> earlierFirstMessages, Random random)
    {
        var used = earlierFirstMessages.Select(m => GreetingOf(m, greetings)).OfType<string>().ToList();
        return PickUnused(greetings, used, random);
    }

    private static readonly Regex GreetingWords = new(
        @"^\s*(?:добрий\s+день|доброго\s+дня|вітаю|привіт|hi\s+there|hi|hello|hey|good\s+(?:morning|afternoon|evening))(?!\p{L})[\s,.!]*",
        RegexOptions.Compiled | RegexOptions.IgnoreCase);
    private static readonly Regex OwnName = new(@"владислав|vladyslav", RegexOptions.Compiled | RegexOptions.IgnoreCase);

    /// <summary>
    /// The model's reply to the greeting prompt without a greeting of its own: the code says the greeting,
    /// so «Добрий день, я Владислав.» before the request goes. Empty when nothing but a greeting is left.
    /// </summary>
    public static string DropOwnGreeting(string? reply)
    {
        var text = GreetingWords.Replace(reply ?? string.Empty, string.Empty, 1).Trim();
        var name = OwnName.Match(text);
        var firstEnd = text.IndexOfAny(['.', '!', '?']);
        if (name.Success && (firstEnd < 0 || name.Index < firstEnd))
        {
            // «я Владислав, …» runs to the first stop after the name; the request comes after it.
            var end = text.IndexOfAny(['.', '!', '?', ';', ':'], name.Index);
            text = end < 0 || text[end] == '?' ? string.Empty : text[(end + 1)..].Trim();
        }
        return CapitalizeFirst(text);
    }

    private static readonly string[] NeutralReactionsUk = ["Зрозуміло.", "Добре, далі.", "Прийнято."];
    private static readonly string[] NeutralReactionsEn = ["Got it.", "Okay, moving on.", "Noted."];

    /// <summary>Every fallback phrase, uk and en: the style report flags one on a 40–89 answer.</summary>
    public static IReadOnlyList<string> NeutralReactions { get; } = [.. NeutralReactionsUk, .. NeutralReactionsEn];

    /// <summary>
    /// The reaction when the model gave none that fits: a neutral phrase with no words from the answer,
    /// the one after the last used in <paramref name="earlierReactions"/>, so the same never comes twice in a row.
    /// </summary>
    public static string NeutralReaction(bool isUk, IReadOnlyList<string> earlierReactions)
    {
        var phrases = isUk ? NeutralReactionsUk : NeutralReactionsEn;
        var last = earlierReactions
            .Select(r => Array.FindIndex(phrases, p => r.TrimStart().StartsWith(p, StringComparison.Ordinal)))
            .LastOrDefault(i => i >= 0, -1);
        return phrases[(last + 1) % phrases.Length];
    }

    /// <summary>The confirmation a reaction starts with («Так.» for «Так, саме так...» only if that one is not listed), or null.</summary>
    public static string? OpeningOf(string reaction, IReadOnlyList<string> confirmations)
    {
        var text = reaction.TrimStart();
        foreach (var confirmation in confirmations.OrderByDescending(c => c.Length))
        {
            var core = confirmation.TrimEnd('.', '!');
            if (text.StartsWith(core, StringComparison.OrdinalIgnoreCase)
                && (text.Length == core.Length || !char.IsLetter(text[core.Length])))
            {
                return confirmation;
            }
        }
        return null;
    }

    private static readonly string[] StockOpeners =
    [
        "чудове питання", "гарне питання", "хороше питання", "звісно", "звичайно", "гарна відповідь",
        "чудова відповідь", "відмінна відповідь", "хороша відповідь", "чудово", "відмінно", "супер",
        "давайте розглянемо", "давай розглянемо", "давайте розберемо", "давай розберемо",
        "great question", "good question", "excellent question", "of course", "certainly", "absolutely",
        "great answer", "good answer", "excellent answer", "excellent", "great", "let's dive in",
        "let's explore", "let's break it down", "let's take a look"
    ];

    private static readonly Regex Emoji = new(@"[\p{Cs}\p{So}☀-➿️‍]", RegexOptions.Compiled);
    private static readonly Regex ScoreMention = new(@"\(?\s*\b\d{1,3}\s*/\s*100\b\s*\)?|\(?\s*\b\d{1,3}\s*%\s*\)?", RegexOptions.Compiled);
    private static readonly Regex ListMarker = new(@"^\s*(?:[-*•·▪►]+|\d{1,2}[.)])\s+", RegexOptions.Compiled | RegexOptions.Multiline);
    private static readonly Regex Heading = new(@"^\s*#{1,6}\s*", RegexOptions.Compiled | RegexOptions.Multiline);

    /// <summary>
    /// Turns a model reply into plain spoken text: no markdown, lists, emojis, scores
    /// or stock openers, at most <paramref name="maxSentences"/> sentences.
    /// </summary>
    public static string Humanize(string? text, int maxSentences = 3)
        => JoinSentences(CleanSentences(text, dropUnfinishedTail: true).Take(Math.Max(1, maxSentences)).SelectMany(SplitSemicolons));

    /// <summary>"A; b" is one long sentence: said as two, "A. B". A ";" inside brackets (code) stays.</summary>
    private static IEnumerable<string> SplitSemicolons(string sentence)
    {
        var parts = new List<string>();
        var depth = 0;
        var start = 0;
        for (var i = 0; i < sentence.Length; i++)
        {
            var c = sentence[i];
            if (c == '(')
            {
                depth++;
            }
            else if (c == ')')
            {
                depth = Math.Max(0, depth - 1);
            }
            else if (c == ';' && depth == 0 && i + 1 < sentence.Length && char.IsWhiteSpace(sentence[i + 1]))
            {
                parts.Add(sentence[start..i].Trim() + ".");
                start = i + 1;
            }
        }
        parts.Add(sentence[start..].Trim());
        return parts.Where(p => p.Length > 1).Select(CapitalizeFirst);
    }

    // "useEffect" at the start is a name from code, not a word to capitalize.
    private static bool StartsSentence(string text, int index)
    {
        var i = index - 1;
        while (i >= 0 && char.IsWhiteSpace(text[i]))
        {
            i--;
        }
        return i < 0 || text[i] is '.' or '!' or '?';
    }

    private static string CapitalizeFirst(string text)
        => text.Length > 0 && !Regex.IsMatch(text, @"^\p{Ll}\w*\p{Lu}") ? char.ToUpper(text[0]) + text[1..] : text;

    /// <summary>
    /// True when a long reply stops in the middle of its only sentence: a straight quote inside the model's JSON
    /// ended it early («Var має функціональну область видимості і завжди»). That is no explanation to show or say.
    /// </summary>
    public static bool CutInFirstSentence(string? text)
    {
        var clean = (text ?? string.Empty).Trim();
        return clean.Length > 0 && !clean.Contains('\n')
            && !Regex.IsMatch(clean, @"[.!?…»""'`)\]]$") && SplitSentences(clean).Count == 1;
    }

    private static readonly Regex CodeFence = new(@"```[\s\S]*?```", RegexOptions.Compiled);

    /// <summary>
    /// Like <see cref="Humanize"/>, for a longer explanation in the chat: keeps paragraphs
    /// and ``` code blocks, and keeps at most <paramref name="maxSentences"/> sentences outside the code.
    /// </summary>
    public static string HumanizeLong(string? text, int maxSentences)
    {
        var raw = (text ?? string.Empty).Replace("\r\n", "\n").Trim();
        if (raw.Length == 0)
        {
            return string.Empty;
        }
        // An unclosed fence means the reply was cut inside the code: drop that code.
        if (Regex.Matches(raw, "```").Count % 2 == 1)
        {
            raw = raw[..raw.LastIndexOf("```", StringComparison.Ordinal)].TrimEnd();
        }

        // Text and code segments in order; text is split into paragraphs on blank lines.
        var segments = new List<(bool IsCode, string Text)>();
        var pos = 0;
        foreach (Match m in CodeFence.Matches(raw))
        {
            segments.AddRange(Paragraphs(raw[pos..m.Index]));
            segments.Add((true, m.Value.Trim()));
            pos = m.Index + m.Length;
        }
        segments.AddRange(Paragraphs(raw[pos..]));

        var output = new List<string>();
        var left = Math.Max(1, maxSentences);
        for (var i = 0; i < segments.Count; i++)
        {
            var (isCode, segment) = segments[i];
            if (isCode)
            {
                // Code right after the last allowed sentence ("Here is an example:") still belongs to it.
                output.Add(segment);
                continue;
            }
            if (left == 0)
            {
                break;
            }
            if (LooseCode.IsMatch(segment))
            {
                // Code written into a sentence instead of a ``` block: the cleanup would mangle it («= => {»), so it goes.
                segment = string.Join(" ", SplitSentences(segment).Where(s => !LooseCode.IsMatch(s)));
            }
            var sentences = CleanSentences(segment, dropUnfinishedTail: i == segments.Count - 1).Take(left).ToList();
            left -= sentences.Count;
            var paragraph = JoinSentences(sentences);
            if (paragraph.Length > 0)
            {
                output.Add(paragraph);
            }
        }
        // A paragraph of one sentence among other text reads as a list of remarks: it joins the text next to it.
        // A line that leads into code stays where it is.
        for (var i = 0; i < output.Count; i++)
        {
            if (IsCodeBlock(output[i]) || SplitSentences(output[i]).Count != 1 || (i + 1 < output.Count && IsCodeBlock(output[i + 1])))
            {
                continue;
            }
            if (i > 0 && !IsCodeBlock(output[i - 1]))
            {
                output[i - 1] += " " + output[i];
                output.RemoveAt(i--);
            }
            else if (i + 1 < output.Count && !IsCodeBlock(output[i + 1]))
            {
                output[i + 1] = output[i] + " " + output[i + 1];
                output.RemoveAt(i--);
            }
        }
        // A last paragraph of one sentence (often what the sentence limit left of it) reads as cut off:
        // it joins the last text paragraph before it. After code it skips the line that leads into the code («Ось приклад:»).
        if (output.Count >= 2 && !output[^1].StartsWith("```", StringComparison.Ordinal) && SplitSentences(output[^1]).Count == 1)
        {
            var target = output.Count - 2;
            var afterCode = false;
            while (target >= 0 && (output[target].StartsWith("```", StringComparison.Ordinal) || (afterCode && output[target].TrimEnd().EndsWith(':'))))
            {
                afterCode |= output[target].StartsWith("```", StringComparison.Ordinal);
                target--;
            }
            if (target >= 0)
            {
                output[target] += " " + output[^1];
                output.RemoveAt(output.Count - 1);
            }
        }
        // Code alone, without a word around it, is not an explanation.
        return output.Any(p => !p.StartsWith("```", StringComparison.Ordinal)) ? string.Join("\n\n", output) : string.Empty;
    }

    private static bool IsCodeBlock(string paragraph) => paragraph.StartsWith("```", StringComparison.Ordinal);

    // Code in plain text: «() =>», «const x =», «<input />», «= useRef(».
    private static readonly Regex LooseCode = new(@"=>|\b[Cc]onst\s+[\w\[\]{},\s]+?=|<\w+[^<>]*/>|=\s*use[A-Z]\w*\s*\(", RegexOptions.Compiled);

    /// <summary>The first finished ``` block with some code in it, or null: a code example asked for on its own.</summary>
    public static string? CodeBlockOf(string? reply)
    {
        var block = CodeFence.Match((reply ?? string.Empty).Replace("\r\n", "\n"));
        // «COMMIT;```»: the closing ``` goes on a line of its own.
        var text = Regex.Replace(block.Value, @"([^\n`])```$", "$1\n```");
        // Between the line that opens the block («```jsx») and the closing ```.
        var lines = text.Split('\n');
        return block.Success && lines.Length > 2 && lines[1..^1].Any(l => l.Trim().Length > 0) ? text : null;
    }

    /// <summary>The text with its ``` blocks taken out, for a reference that must have no code.</summary>
    public static string WithoutCodeBlocks(string text)
        => Regex.Replace(Regex.Replace(text.Replace("\r\n", "\n"), @"```[\s\S]*?(?:```|$)", string.Empty), @"\n{3,}", "\n\n").Trim();

    /// <summary>True when the text has code outside ``` blocks, written into the sentences.</summary>
    public static bool HasLooseCode(string? text)
        => !string.IsNullOrEmpty(text) && LooseCode.IsMatch(CodeFence.Replace(text, " "));

    private static IEnumerable<(bool, string)> Paragraphs(string text)
        => Regex.Split(text, @"\n\s*\n")
            .Select(p => p.Trim())
            .Where(p => p.Length > 0)
            .Select(p => QuotedCode.IsMatch(p) && Regex.IsMatch(p, @"[;=(){}]")
                // Code the model put in quotes instead of a ``` block: «'const r = useRef(null);'. 'r.current.focus();'».
                ? (true, "```\n" + string.Join("\n", Regex.Matches(p, "'([^']+)'").Select(m => m.Groups[1].Value.Trim())) + "\n```")
                : (false, p));

    // A paragraph made only of 'quoted' fragments.
    private static readonly Regex QuotedCode = new(@"^(?:'[^'\n]+'[.;,]?\s*)+$", RegexOptions.Compiled);

    private static string JoinSentences(IEnumerable<string> sentences)
    {
        var result = string.Join(" ", sentences.Where(s => s.Length > 0));
        result = Regex.Replace(result, @"\s+", " ").Trim();
        // «!important» and «!=» are code: only an exclamation mark that ends a sentence becomes a full stop.
        result = Regex.Replace(result, @"!(?![A-Za-z_=(])", ".");
        result = Regex.Replace(result, @"\.{2,}", ".");
        return CapitalizeFirst(result);
    }

    /// <summary>Sentences of a reply as plain spoken text: no markdown, lists, emojis, scores or stock phrases.</summary>
    private static List<string> CleanSentences(string? text, bool dropUnfinishedTail)
    {
        var clean = (text ?? string.Empty).Trim();
        if (clean.Length == 0)
        {
            return [];
        }

        // A straight quote inside the model's JSON string ends the reply early:
        // "Ого, " or "...різниці у". Such a tail is a fragment, not a sentence.
        var unfinished = dropUnfinishedTail && !clean.Contains('\n') && !Regex.IsMatch(clean, @"[.!?…»""')\]]$");

        clean = Heading.Replace(clean, string.Empty);
        clean = ListMarker.Replace(clean, string.Empty);
        clean = clean.Replace("**", string.Empty).Replace("__", string.Empty).Replace("`", string.Empty);
        clean = Regex.Replace(clean, @"(?<!\w)\*(?!\s)|(?<!\s)\*(?!\w)", string.Empty);
        clean = Emoji.Replace(clean, string.Empty);
        clean = ScoreMention.Replace(clean, string.Empty);
        clean = FixMixedScript(clean);
        clean = FixUkrainianWords(clean);

        // List items and line breaks become one spoken paragraph.
        var lines = clean.Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
        clean = string.Join(" ", lines.Select(l => Regex.IsMatch(l, @"[.!?:;,…]$") ? l : l + "."));
        clean = Regex.Replace(clean, @"\s+", " ").Trim();
        // The space stays before «!important», «.item» or «.NET».
        clean = Regex.Replace(clean, @"\s+([,?;:]|[.!](?![A-Za-z_=(]))", "$1");
        clean = Regex.Replace(clean, @"!{2,}", "!");
        // Brackets a removed score left empty; «useRef()» in a sentence keeps its brackets.
        clean = Regex.Replace(clean, @"(?<!\w)\(\s*\)", string.Empty);

        var sentences = SplitSentences(clean)
            .Where(s => !IsStockSentence(s))
            .ToList();
        if (unfinished && sentences.Count > 0)
        {
            var last = sentences[^1];
            var lastWord = Regex.Match(last, @"(\p{L}+)\W*$").Groups[1].Value;
            // A lone fragment of up to three words ("Ви згадали про") says nothing either.
            if (sentences.Count > 1 || Regex.IsMatch(last, @"[,:;—–-]\s*$") || lastWord.Length <= 2
                || Regex.Matches(last, @"\p{L}+").Count <= 3)
            {
                sentences.RemoveAt(sentences.Count - 1);
            }
        }
        if (sentences.Count == 0)
        {
            return sentences;
        }

        sentences[0] = StripStockOpener(sentences[0]);
        return sentences.Where(s => s.Length > 0).ToList();
    }

    private static List<string> SplitSentences(string text)
        => Regex.Split(text, @"(?<=[.!?…])\s+")
            .Select(s => s.Trim())
            .Where(s => s.Length > 0)
            .ToList();

    private static bool IsStockSentence(string sentence)
    {
        var core = Regex.Replace(sentence.ToLowerInvariant(), @"[^\p{L}\p{N}' ]", string.Empty).Trim();
        return StockOpeners.Any(p => core == p);
    }

    private static string StripStockOpener(string sentence)
    {
        foreach (var opener in StockOpeners)
        {
            var match = Regex.Match(sentence, $@"^\s*{Regex.Escape(opener)}\s*[,.!:—–-]+\s*", RegexOptions.IgnoreCase);
            if (match.Success && match.Length < sentence.Length)
            {
                var rest = sentence[match.Length..].Trim();
                return rest.Length > 0 ? char.ToUpper(rest[0]) + rest[1..] : rest;
            }
        }
        return sentence;
    }
}
