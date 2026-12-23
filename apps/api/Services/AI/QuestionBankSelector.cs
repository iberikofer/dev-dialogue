using System.Collections.Concurrent;
using System.Text.Json;
using DevDialogue.Api.Data;
using DevDialogue.Api.Models.Dtos;
using DevDialogue.Api.Models.Entities;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.DependencyInjection;

namespace DevDialogue.Api.Services.AI;

public sealed record SelectedQuestion(string QuestionText, string Topic, string ExpectedAnswer);

public sealed record DebugTraceEntry(DateTime Timestamp, string Stage, string Detail);

/// <summary>
/// Thread-safe ring buffer of recent DB question-selection &amp; AI evaluation events for the Debug panel.
/// </summary>
public static class DebugTraceLog
{
    private static readonly ConcurrentQueue<DebugTraceEntry> Entries = new();

    public static void Add(string stage, string detail)
    {
        Entries.Enqueue(new DebugTraceEntry(DateTime.UtcNow, stage, detail));
        while (Entries.Count > 25 && Entries.TryDequeue(out _)) { }
    }

    public static List<DebugTraceEntry> Snapshot() => Entries.Reverse().ToList();
}

/// <summary>
/// Picks interview questions and reference answers from the active database (SQLite / Postgres / InMemory),
/// falling back to the built-in curated pool when no unused database rows remain.
/// </summary>
public static class QuestionBankSelector
{
    private static readonly Dictionary<string, List<SelectedQuestion>> UkrainianFallback = new()
    {
        ["backend"] = new()
        {
            new(
                "Поясніть різницю між TCP та UDP. У яких сценаріях UDP є кращим вибором?",
                "Networking & Protocols",
                "TCP встановлює з'єднання, гарантує доставку, порядок пакетів і контроль перевантаження; UDP працює без з'єднання і гарантій, але має мінімальну затримку, тому краще підходить для відеострімінгу, VoIP, онлайн-ігор та DNS."
            ),
            new(
                "Як працюють індекси в базах даних (зокрема B-Tree) та коли індекс може нашкодити продуктивності?",
                "Databases & Indexing",
                "B-Tree індекс зберігає впорядковані ключі у збалансованому дереві для пошуку за O(log N) без повного сканування таблиці; шкодить при частих INSERT/UPDATE/DELETE, бо БД мусить оновлювати індекс і витрачає додаткову пам'ять."
            ),
            new(
                "Що таке Dependency Injection і як налаштовуються Scoped, Transient та Singleton сервіси в ASP.NET Core?",
                "Dependency Injection",
                "DI передає залежності ззовні через контейнер; Transient створюється при кожному запиті сервісу, Scoped — один раз на HTTP-запит, Singleton — один екземпляр на весь час життя застосунку."
            ),
            new(
                "Поясніть принципи REST і різницю між методами PUT та PATCH.",
                "REST API Design",
                "REST базується на ресурсах, stateless-взаємодії та стандартних HTTP-діях/кодах. PUT повністю замінює ресурс (ідемпотентно), а PATCH застосовує часткове оновлення окремих полів."
            ),
            new(
                "Як ви реалізуєте обробку помилок і транзакційність у мікросервісній або модульній системі?",
                "Reliability & Transactions",
                "Використовують глобальний middleware обробки винятків, idempotency keys, retry із backoff, Circuit Breaker та патерни Outbox або Saga для узгодженості між сервісами без розподіленого 2PC."
            )
        },
        ["devops"] = new()
        {
            new(
                "Поясніть різницю між Docker контейнером та віртуальною машиною.",
                "Docker Fundamentals",
                "Контейнер ізолює процеси в user space і ділить спільне ядро хостової ОС (швидкий старт, мала вага), а віртуальна машина емулює апаратне забезпечення через гіпервізор і запускає повноцінну гостьову ОС."
            ),
            new(
                "Як організувати безпечний CI/CD пайплайн з тестуванням та захистом секретів?",
                "CI/CD Security",
                "Автоматичні тести та статичний аналіз (SAST) перед збіркою, секрети лише в захищених сховищах CI (ніколи в коді), принцип найменших привілеїв, перевірка вразливостей образів і затвердження деплою."
            ),
            new(
                "Що таке Kubernetes Pod, Service та Ingress і як вони взаємодіють?",
                "Kubernetes Networking",
                "Pod — найменша одиниця деплою з одним або кількома контейнерами; Service дає стабільну внутрішню IP-адресу та балансування на поди; Ingress керує зовнішнім HTTP/HTTPS-трафіком і маршрутизацією до сервісів."
            ),
            new(
                "Які метрики та інструменти ви використовуєте для моніторингу навантаження систем?",
                "Observability",
                "Золоті сигнали: latency, traffic, errors, saturation (CPU, RAM, disk I/O), а також централізовані логи та трейсинг (Prometheus, Grafana, OpenTelemetry, ELK)."
            ),
            new(
                "Що таке Infrastructure as Code (IaC) і навіщо потрібні Terraform або Ansible?",
                "Infrastructure as Code",
                "IaC описує інфраструктуру декларативно у версіонованому коді (відтворюваність, code review, уникнення ручного дрейфу конфігурацій). Terraform керує створенням ресурсів, Ansible — конфігурацією ОС/сервісів."
            )
        },
        ["qa"] = new()
        {
            new(
                "Яка різниця між регресійним і санітарним (smoke/sanity) тестуванням?",
                "Testing Types",
                "Smoke перевіряє базову працездатність збірки; sanity — точкова перевірка після фіксу конкретного багу/фічі; регресійне тестування перевіряє, що зміни не зламали існуючий функціонал."
            ),
            new(
                "Як ви підходите до складання тест-плану для нового функціоналу авторизації?",
                "Test Planning",
                "Аналіз вимог, перевірка позитивних і негативних сценаріїв (валідні/невалідні дані, блокування, відновлення пароля, токени/сесії), безпеки, кросбраузерності, локалізації та критеріїв входу/виходу."
            ),
            new(
                "Опишіть техніки тест-дизайну: еквівалентне розбиття та аналіз граничних значень.",
                "Test Design",
                "Еквівалентне розбиття ділить вхідні дані на класи, що поводяться однаково; аналіз граничних значень тестує межі цих класів (min-1, min, min+1, max-1, max, max+1), де найчастіше виникають помилки."
            ),
            new(
                "Як правильно скласти баг-репорт і чим відрізняються Severity та Priority?",
                "Bug Reporting",
                "Баг-репорт містить заголовок, кроки відтворення, фактичний і очікуваний результати, середовище та логи/скріншоти. Severity — технічна критичність впливу на систему, Priority — терміновість виправлення для бізнесу."
            ),
            new(
                "Яка різниця між верифікацією та валідацією, і що таке піраміда тестування?",
                "QA Strategy",
                "Верифікація перевіряє чи будуємо продукт правильно (відповідність специфікаціям), валідація — чи правильний продукт будуємо (потреби користувача). Піраміда тестування: багато швидких unit-тестів, менше integration і мінімум повільних E2E."
            )
        },
        ["pm"] = new()
        {
            new(
                "Як ви керуєте ризиками на проекті у випадку зриву дедлайну командою?",
                "Risk Management",
                "Рання ідентифікація блокувань, оцінка критичного шляху, пріоритезація скоупу (MoSCoW/MVP), прозора комунікація зі стейкхолдерами, перерозподіл ресурсів або узгодження нового плану."
            ),
            new(
                "Яка різниця між методологіями Scrum та Kanban і коли яку обирати?",
                "Agile Methodologies",
                "Scrum працює фіксованими спринтами з ролями й церемоніями (добре для продуктової розробки); Kanban — неперервний потік із WIP-лімітами без спринтів (краще для підтримки, операційних задач чи непередбачуваних запитів)."
            ),
            new(
                "Як ви вирішуєте міжособистісні або технічні конфлікти всередині команди?",
                "Conflict Resolution",
                "Індивідуальні 1-on-1 для розуміння позицій, переведення дискусії на факти, цілі продукту й метрики (а не особистості), фасилітація спільного рішення та фіксація домовленостей."
            ),
            new(
                "Які метрики ви використовуєте для оцінки прогресу та здоров'я спринту?",
                "Agile Metrics",
                "Velocity, Sprint Burndown/Burnup, Cycle Time і Lead Time, WIP, процент виконаних задач у спринті та кількість багів/переробок (escaped defects)."
            ),
            new(
                "Як ви пріоритезуєте беклог, коли всі стейкхолдери кажуть, що їхня фіча найважливіша?",
                "Backlog Prioritization",
                "Використовуються об'єктивні фреймворки (RICE, WSJF, MoSCoW) з оцінкою бізнес-цінності, охоплення та вартості розробки (effort), узгоджені зі стратегічними OKR на спільному грумінгу."
            )
        }
    };

    private static readonly Dictionary<string, List<SelectedQuestion>> EnglishFallback = new()
    {
        ["backend"] = new()
        {
            new(
                "Explain the difference between TCP and UDP. When is UDP preferred in real-world distributed systems?",
                "Networking & Protocols",
                "TCP is connection-oriented with guaranteed ordered delivery and congestion control; UDP is connectionless with minimal latency overhead, preferred for video streaming, VoIP, gaming, and DNS."
            ),
            new(
                "How do database transactions work and what are the ACID properties?",
                "Databases & ACID",
                "Transactions group operations into an atomic unit. ACID stands for Atomicity (all or nothing), Consistency (valid invariants), Isolation (concurrent safety), and Durability (persisted after commit)."
            ),
            new(
                "Can you explain the differences between horizontal and vertical scaling for API services?",
                "Scalability",
                "Vertical scaling adds CPU/RAM to a single node (simpler but has hardware limits and SPOF); horizontal scaling adds more instances behind a load balancer (requires stateless services and shared storage)."
            ),
            new(
                "How do asynchronous programming and async/await work under the hood in modern runtimes?",
                "Async Execution",
                "async/await compiles into a state machine that yields the thread during I/O waits and resumes via callbacks/continuations on completion, freeing threads to handle other requests."
            ),
            new(
                "How do database indexes (like B-Tree) work and when can an index hurt performance?",
                "Databases & Indexing",
                "B-Tree indexes keep sorted keys for O(log N) lookups without full table scans; they slow down INSERT/UPDATE/DELETE operations and consume extra memory/storage."
            )
        },
        ["devops"] = new()
        {
            new(
                "What is the difference between container virtualization and hypervisor virtualization?",
                "Containers vs VMs",
                "Containers isolate user-space processes sharing the host OS kernel (fast, lightweight); VMs emulate hardware via a hypervisor and run a full guest OS kernel."
            ),
            new(
                "How do you design a zero-downtime rolling deployment strategy in Kubernetes?",
                "Kubernetes Deployments",
                "Use readiness/liveness probes, RollingUpdate strategy with maxUnavailable=0 and maxSurge>=1, PodDisruptionBudgets, and graceful shutdown (SIGTERM handling)."
            ),
            new(
                "What practices do you recommend for Infrastructure as Code (IaC) governance?",
                "IaC Governance",
                "Version control with PR reviews, remote locked state, modular reusable templates, automated drift detection, and policy-as-code checks before apply."
            ),
            new(
                "How would you build a secure CI/CD pipeline with tests and secret protection?",
                "CI/CD Security",
                "Run automated tests and static analysis (SAST) before the build, keep secrets only in the CI secret store (never in code), apply least privilege, scan images for vulnerabilities and require approval for production deploys."
            ),
            new(
                "Which metrics and tools do you use to monitor system load and health?",
                "Observability",
                "The golden signals: latency, traffic, errors and saturation (CPU, RAM, disk I/O), plus centralized logs and tracing with tools like Prometheus, Grafana, OpenTelemetry or the ELK stack."
            )
        },
        ["qa"] = new()
        {
            new(
                "What is the difference between functional and non-functional testing?",
                "Testing Fundamentals",
                "Functional testing verifies what the system does against requirements (features, APIs, workflows); non-functional testing verifies how well it performs (load, security, usability, reliability)."
            ),
            new(
                "How do you design an automated integration test suite for REST APIs?",
                "API Automation",
                "Test contracts, status codes, auth, validation, and DB persistence using isolated test databases/containers, deterministic seed data, and cleanup between tests."
            ),
            new(
                "What is the difference between regression, smoke and sanity testing?",
                "Testing Types",
                "Smoke checks that a build basically works; sanity is a narrow check after a specific fix or feature; regression testing checks that changes did not break existing functionality."
            ),
            new(
                "Explain equivalence partitioning and boundary value analysis.",
                "Test Design",
                "Equivalence partitioning splits inputs into classes that behave the same; boundary value analysis tests the edges of those classes (min-1, min, min+1, max-1, max, max+1), where defects cluster."
            ),
            new(
                "How do you write a good bug report, and what is the difference between severity and priority?",
                "Bug Reporting",
                "A bug report has a title, steps to reproduce, actual and expected results, environment and logs or screenshots. Severity is the technical impact on the system; priority is how urgently the business needs the fix."
            )
        },
        ["pm"] = new()
        {
            new(
                "How do you prioritize backlog items when stakeholders have competing requirements?",
                "Backlog Prioritization",
                "Align on business goals and impact using frameworks like RICE or MoSCoW, make trade-offs transparent with capacity data, and facilitate agreement among stakeholders."
            ),
            new(
                "How do you identify and mitigate technical debt during rapid iteration cycles?",
                "Tech Debt Management",
                "Track debt explicitly in the backlog with business impact (velocity drag, outages), allocate a consistent capacity percentage (e.g., 15-20%) per sprint, and pair refactoring with related features."
            ),
            new(
                "What is the difference between Scrum and Kanban, and when would you choose each?",
                "Agile Methodologies",
                "Scrum works in fixed sprints with roles and ceremonies, which suits product development; Kanban is a continuous flow with WIP limits and no sprints, which suits support, operations and unpredictable requests."
            ),
            new(
                "How do you manage risk when the team is about to miss a deadline?",
                "Risk Management",
                "Spot blockers early, check the critical path, cut scope by priority (MoSCoW or MVP), tell stakeholders openly, and rebalance people or agree on a new plan."
            ),
            new(
                "Which metrics do you use to judge sprint progress and health?",
                "Agile Metrics",
                "Velocity, sprint burndown or burnup, cycle time and lead time, WIP, the share of committed work finished, and escaped defects or rework."
            )
        }
    };

    public static IReadOnlyList<QuestionBank> BuildDefaultSeedQuestions()
    {
        var list = new List<QuestionBank>();

        // The built-in bank: one row per language, so English interviews also come from the database.
        foreach (var q in QuestionCatalog.Questions)
        {
            foreach (var isUk in new[] { true, false })
            {
                list.Add(new QuestionBank
                {
                    Direction = q.Direction,
                    Level = q.Level,
                    Stage = "hard_skills",
                    Topic = q.Topic,
                    QuestionText = q.Question(isUk),
                    ExpectedAnswer = q.Answer(isUk),
                    IsActive = true
                });
            }
        }
        // Distribute seeded questions evenly across all supported DB levels: junior, middle, senior.
        string[] levels = ["junior", "junior", "middle", "middle", "senior"];

        foreach (var (direction, items) in UkrainianFallback)
        {
            for (int i = 0; i < items.Count; i++)
            {
                var item = items[i];
                var level = levels[i % levels.Length];
                list.Add(new QuestionBank
                {
                    Direction = direction,
                    Level = level,
                    Stage = "hard_skills",
                    Topic = item.Topic,
                    QuestionText = item.QuestionText,
                    ExpectedAnswer = item.ExpectedAnswer,
                    IsActive = true
                });
            }
        }

        // Ensure every direction has dedicated Senior & Middle questions as well.
        var extraQuestions = new List<(string Direction, string Level, string Topic, string Question, string Expected)>
        {
            ("backend", "senior", "Distributed Systems",
             "Як реалізувати надійну узгодженість даних між кількома сервісами без розподілених транзакцій 2PC?",
             "Використовують Outbox pattern для атомарного запису бізнес-даних і подій в одній БД, ідемпотентні консьюмери, патерн Saga (хореографія або оркестрація) з компенсуючими діями та моніторинг DLQ."),
            ("devops", "senior", "High Availability & DR",
             "Як ви будуєте стратегію Disaster Recovery (RPO/RTO) та multi-region відмовостійкість для продакшн-інфраструктури?",
             "Визначають цільові RPO/RTO, налаштовують реплікацію БД, актив-актив або актив-пасив маршрутизацію (DNS/Global LB), автоматичний бекап із регулярним тестуванням відновлення та IaC для швидкого розгортання."),
            ("qa", "senior", "Quality Engineering",
             "Як ви вибудовуєте стратегію якості (Shift-Left, Contract Testing, CI Quality Gates) для команди з частими релізами?",
             "Впровадження контрактного тестування (Pact/OpenAPI), швидкі unit/integration тести в кожному PR, ефемерні тестові середовища, автоматичні quality gates, аналіз flaky-тестів і моніторинг помилок у продакшні."),
            ("pm", "senior", "Product Strategy & Scaling",
             "Як ви масштабуєте процеси розробки та узгоджуєте roadmap, коли продукт росте з однієї команди до кількох автономних стрімів?",
             "Перехід на доменну структуру команд із чіткими зонами відповідальності, синхронізація через спільні OKR/метрики, керування міжкомандними залежностями, регулярний огляд ризиків і збереження автономності команд.")
        };

        foreach (var q in extraQuestions)
        {
            list.Add(new QuestionBank
            {
                Direction = q.Direction,
                Level = q.Level,
                Stage = "hard_skills",
                Topic = q.Topic,
                QuestionText = q.Question,
                ExpectedAnswer = q.Expected,
                IsActive = true
            });
        }

        return list;
    }

    /// <summary>A bank question as the picker sees it; an empty level fits any level.</summary>
    private sealed record BankItem(string Text, string Topic, string Level, string? Expected);

    /// <summary>
    /// Picks the next question for an interview. Questions already asked in it never repeat. Then, while
    /// there is a choice: the interview's level first, questions this user did not get in recent interviews
    /// (<paramref name="recentlyAsked"/>), and a topic not covered yet in this interview.
    /// </summary>
    public static async Task<SelectedQuestion> PickNextQuestionAsync(
        IServiceScopeFactory? scopeFactory,
        string direction,
        string level,
        string language,
        string? topicHint,
        IReadOnlyCollection<string> askedAssistantTexts,
        int fallbackIndex,
        CancellationToken cancellationToken = default,
        IReadOnlyCollection<string>? preferredSkills = null,
        IReadOnlyCollection<string>? avoidedSkills = null,
        IReadOnlyCollection<string>? recentlyAsked = null)
    {
        var directionKey = direction.ToLowerInvariant();
        var levelKey = level.ToLowerInvariant();
        var isUk = language.Equals("uk", StringComparison.OrdinalIgnoreCase);

        if (scopeFactory != null)
        {
            try
            {
                using var scope = scopeFactory.CreateScope();
                var db = scope.ServiceProvider.GetService<AppDbContext>();
                if (db != null)
                {
                    var candidates = await db.QuestionsBank
                        .AsNoTracking()
                        .Where(q => q.IsActive && q.Direction == directionKey)
                        .ToListAsync(cancellationToken);

                    // The bank has no language column: tell the language by the script,
                    // so an English interview never gets a Ukrainian question.
                    var pool = candidates
                        .Where(q => !string.IsNullOrWhiteSpace(q.QuestionText) && IsInLanguage(q.QuestionText, isUk))
                        .Select(q => new BankItem(q.QuestionText, q.Topic, q.Level, q.ExpectedAnswer))
                        .ToList();

                    var (picked, choices) = Choose(pool, levelKey, topicHint, askedAssistantTexts, recentlyAsked, preferredSkills, avoidedSkills);
                    if (picked != null)
                    {
                        var expected = !string.IsNullOrWhiteSpace(picked.Expected)
                            ? picked.Expected!
                            : ResolveDefaultExpectedAnswer(picked.Text, picked.Topic, isUk);

                        var provider = db.Database.ProviderName ?? "Unknown";
                        DebugTraceLog.Add("DB Question Pick", $"[{provider}] {directionKey}/{levelKey}: picked '{picked.Topic}' ({picked.Level}) from {choices} choices of {candidates.Count} DB rows");

                        return new SelectedQuestion(picked.Text, picked.Topic, expected);
                    }
                }
            }
            catch (Exception ex)
            {
                DebugTraceLog.Add("DB Question Error", ex.Message);
            }
        }

        var fallback = GetFallbackPool(directionKey, isUk);
        var (chosen, _) = Choose(fallback, levelKey, topicHint, askedAssistantTexts, recentlyAsked, preferredSkills, avoidedSkills);
        chosen ??= fallback[Math.Abs(fallbackIndex) % fallback.Count];

        DebugTraceLog.Add("Fallback Question Pick", $"{directionKey}/{levelKey}: picked '{chosen.Topic}' from fallback pool");
        return new SelectedQuestion(chosen.Text, chosen.Topic, chosen.Expected ?? ResolveDefaultExpectedAnswer(chosen.Text, chosen.Topic, isUk));
    }

    /// <summary>
    /// Narrows the pool step by step and keeps a step only when it leaves something to pick from:
    /// not asked in this interview (always), then the level, then not asked in recent interviews,
    /// then a new topic, then the candidate's skills. Returns null when everything was asked.
    /// </summary>
    private static (BankItem? Picked, int Choices) Choose(
        List<BankItem> pool,
        string levelKey,
        string? topicHint,
        IReadOnlyCollection<string> askedInThisInterview,
        IReadOnlyCollection<string>? recentlyAsked,
        IReadOnlyCollection<string>? preferredSkills,
        IReadOnlyCollection<string>? avoidedSkills)
    {
        static bool AskedIn(IReadOnlyCollection<string>? texts, string question)
            => texts != null && texts.Any(t => t.Contains(question, StringComparison.OrdinalIgnoreCase));

        var unused = pool.Where(q => !AskedIn(askedInThisInterview, q.Text)).ToList();
        if (unused.Count == 0)
        {
            return (null, 0);
        }

        var askedTopics = pool
            .Where(q => AskedIn(askedInThisInterview, q.Text))
            .Select(q => q.Topic)
            .ToHashSet(StringComparer.OrdinalIgnoreCase);

        static List<BankItem> Narrow(List<BankItem> items, Func<BankItem, bool> keep)
        {
            var narrowed = items.Where(keep).ToList();
            return narrowed.Count > 0 ? narrowed : items;
        }

        var choices = Narrow(unused, q => q.Level.Length == 0 || string.Equals(q.Level, levelKey, StringComparison.OrdinalIgnoreCase));
        choices = Narrow(choices, q => !AskedIn(recentlyAsked, q.Text));
        choices = Narrow(choices, q => !askedTopics.Contains(q.Topic));
        choices = PreferBySkills(choices, q => q.Topic + " " + q.Text, preferredSkills, avoidedSkills);

        var picked = (!string.IsNullOrWhiteSpace(topicHint)
                ? choices.FirstOrDefault(q => string.Equals(q.Topic, topicHint, StringComparison.OrdinalIgnoreCase))
                : null)
            ?? choices[Random.Shared.Next(choices.Count)];
        return (picked, choices.Count);
    }

    /// <summary>
    /// What the interviewer said in this user's last few interviews of the same direction,
    /// so their questions are not repeated while the bank still has others.
    /// </summary>
    public static async Task<List<string>> RecentlyAskedAsync(
        IServiceScopeFactory? scopeFactory,
        Interview interview,
        int interviews = 3,
        CancellationToken cancellationToken = default)
    {
        if (scopeFactory == null)
        {
            return [];
        }
        try
        {
            using var scope = scopeFactory.CreateScope();
            var db = scope.ServiceProvider.GetService<AppDbContext>();
            if (db == null)
            {
                return [];
            }
            var transcripts = await db.Interviews
                .AsNoTracking()
                .Where(i => i.UserId == interview.UserId && i.Id != interview.Id && i.Direction == interview.Direction)
                .OrderByDescending(i => i.CreatedAt)
                .Take(interviews)
                .Select(i => i.Transcript)
                .ToListAsync(cancellationToken);

            return transcripts
                .SelectMany(t => JsonSerializer.Deserialize<List<InterviewMessageDto>>(t) ?? [])
                .Where(m => m.Role == "assistant" && !string.IsNullOrWhiteSpace(m.Content))
                .Select(m => m.Content)
                .ToList();
        }
        catch (Exception ex)
        {
            DebugTraceLog.Add("DB Question Error", ex.Message);
            return [];
        }
    }

    public static async Task<SelectedQuestion?> FindReferenceForAskedQuestionAsync(
        IServiceScopeFactory? scopeFactory,
        string direction,
        string language,
        string lastAssistantMessage,
        CancellationToken cancellationToken = default)
    {
        if (string.IsNullOrWhiteSpace(lastAssistantMessage))
        {
            return null;
        }

        var directionKey = direction.ToLowerInvariant();
        var isUk = language.Equals("uk", StringComparison.OrdinalIgnoreCase);

        if (scopeFactory != null)
        {
            try
            {
                using var scope = scopeFactory.CreateScope();
                var db = scope.ServiceProvider.GetService<AppDbContext>();
                if (db != null)
                {
                    var dbRows = await db.QuestionsBank
                        .AsNoTracking()
                        .Where(q => q.Direction == directionKey)
                        .ToListAsync(cancellationToken);

                    var match = dbRows.FirstOrDefault(q =>
                        !string.IsNullOrWhiteSpace(q.QuestionText)
                        && lastAssistantMessage.Contains(q.QuestionText, StringComparison.OrdinalIgnoreCase));

                    if (match != null)
                    {
                        var expected = !string.IsNullOrWhiteSpace(match.ExpectedAnswer)
                            ? match.ExpectedAnswer!
                            : ResolveDefaultExpectedAnswer(match.QuestionText, match.Topic, isUk);
                        return new SelectedQuestion(match.QuestionText, match.Topic, expected);
                    }
                }
            }
            catch
            {
                // Continue to curated fallback lookup
            }
        }

        var match2 = GetFallbackPool(directionKey, isUk).FirstOrDefault(q =>
            lastAssistantMessage.Contains(q.Text, StringComparison.OrdinalIgnoreCase));
        return match2 == null
            ? null
            : new SelectedQuestion(match2.Text, match2.Topic, match2.Expected ?? ResolveDefaultExpectedAnswer(match2.Text, match2.Topic, isUk));
    }

    /// <summary>True when the text is written in the interview language (Cyrillic for "uk", Latin otherwise).</summary>
    public static bool IsInLanguage(string text, bool isUk)
    {
        var hasCyrillic = text.Any(c => c is >= 'Ѐ' and <= 'ӿ');
        return isUk ? hasCyrillic : !hasCyrillic;
    }

    /// <summary>
    /// Narrows a pool by the candidate's skills: drops questions about skills the
    /// candidate does not know (unless nothing would be left) and keeps only the
    /// questions about known skills when there are any. Without skills the pool is unchanged.
    /// </summary>
    public static List<T> PreferBySkills<T>(
        List<T> pool,
        Func<T, string> textOf,
        IReadOnlyCollection<string>? preferredSkills,
        IReadOnlyCollection<string>? avoidedSkills)
    {
        static bool Mentions(string text, IReadOnlyCollection<string>? skills)
            => skills != null && skills.Any(s => !string.IsNullOrWhiteSpace(s)
                && text.Contains(s.Trim(), StringComparison.OrdinalIgnoreCase));

        var result = pool;
        var withoutAvoided = result.Where(q => !Mentions(textOf(q), avoidedSkills)).ToList();
        if (withoutAvoided.Count > 0)
        {
            result = withoutAvoided;
        }
        var preferred = result.Where(q => Mentions(textOf(q), preferredSkills)).ToList();
        return preferred.Count > 0 ? preferred : result;
    }

    private static List<BankItem> GetFallbackPool(string directionKey, bool isUk)
    {
        if (QuestionCatalog.Covers(directionKey))
        {
            return QuestionCatalog.Questions
                .Where(q => string.Equals(q.Direction, directionKey, StringComparison.OrdinalIgnoreCase))
                .Select(q => new BankItem(q.Question(isUk), q.Topic, q.Level, q.Answer(isUk)))
                .ToList();
        }
        var dict = isUk ? UkrainianFallback : EnglishFallback;
        if (!dict.TryGetValue(directionKey, out var list) || list.Count == 0)
        {
            list = dict["backend"];
        }
        return list.Select(q => new BankItem(q.QuestionText, q.Topic, "", q.ExpectedAnswer)).ToList();
    }

    private static string ResolveDefaultExpectedAnswer(string questionText, string topic, bool isUk)
    {
        var catalogMatch = QuestionCatalog.Questions.FirstOrDefault(q =>
            string.Equals(q.Question(isUk), questionText, StringComparison.OrdinalIgnoreCase));
        if (catalogMatch != null)
        {
            return catalogMatch.Answer(isUk);
        }

        var all = (isUk ? UkrainianFallback : EnglishFallback).Values.SelectMany(v => v);
        var match = all.FirstOrDefault(q =>
            string.Equals(q.Topic, topic, StringComparison.OrdinalIgnoreCase)
            || q.QuestionText.Contains(questionText, StringComparison.OrdinalIgnoreCase));

        if (match != null)
        {
            return match.ExpectedAnswer;
        }

        return isUk
            ? $"Чітке технічне пояснення теми «{topic}» з прикладами застосування та ключовими компромісами."
            : $"A clear technical explanation of '{topic}' with practical examples and key trade-offs.";
    }
}
