#include "services/TrainingQuestionBank.hpp"

#include "models/ApiContracts.hpp"
#include "viewmodels/ViewModelSupport.hpp"

namespace devdialogue::services::training_bank {

namespace {

using models::FlashcardItem;
using models::InterviewDirection;
using models::InterviewLevel;
using viewmodels::support::enumToString;

struct RawCard {
    const char* id;
    InterviewDirection direction;
    const char* topicId;
    const char* topicTitleEn;
    const char* topicTitleUk;
    InterviewLevel level;
    const char* questionEn;
    const char* questionUk;
    const char* answerEn;
    const char* answerUk;
    const char* resourceTitleEn;
    const char* resourceTitleUk;
    const char* resourceUrl;
};

constexpr RawCard kRawCards[] = {
    // =========================================================================
    // FRONTEND (20 cards across 5 Preparation topics)
    // =========================================================================
    {
        "fe-01", InterviewDirection::Frontend, "fe-html-css",
        "Semantic HTML5 & Modern CSS Layouts", "Семантичний HTML5 та сучасні CSS-макети",
        InterviewLevel::Junior,
        "Why use semantic HTML tags like <main>, <article>, and <nav> instead of generic <div> elements?",
        "Навіщо використовувати семантичні теги HTML на кшталт <main>, <article> і <nav> замість звичайних <div>?",
        "Semantic elements communicate document structure to screen readers and search engines, improving accessibility and SEO without extra ARIA roles.",
        "Семантичні елементи передають структуру документа зчитувачам екрана та пошуковим системам, покращуючи доступність і SEO без зайвих ARIA-атрибутів.",
        "MDN Web Docs: HTML", "MDN Web Docs: Довідник HTML",
        "https://developer.mozilla.org/docs/Web/HTML"
    },
    {
        "fe-02", InterviewDirection::Frontend, "fe-html-css",
        "Semantic HTML5 & Modern CSS Layouts", "Семантичний HTML5 та сучасні CSS-макети",
        InterviewLevel::Junior,
        "What is the difference between content-box and border-box in the CSS box model?",
        "У чому різниця між content-box та border-box у блоковій моделі CSS?",
        "With content-box, width and height cover only the content area; with border-box, width and height include content, padding, and border.",
        "У content-box ширина й висота задають лише область контенту, а в border-box вони включають контент, внутрішні відступи (padding) та рамку (border).",
        "MDN: The CSS box model", "MDN: Блокова модель CSS",
        "https://developer.mozilla.org/docs/Web/CSS/CSS_box_model/Introduction_to_the_CSS_box_model"
    },
    {
        "fe-03", InterviewDirection::Frontend, "fe-html-css",
        "Semantic HTML5 & Modern CSS Layouts", "Семантичний HTML5 та сучасні CSS-макети",
        InterviewLevel::Junior,
        "When should you prefer CSS Grid over Flexbox?",
        "Коли варто обрати CSS Grid замість Flexbox?",
        "Use Flexbox for one-dimensional alignment along a row or column, and CSS Grid for two-dimensional layouts controlling both rows and columns together.",
        "Flexbox оптимальний для одновимірного вирівнювання в рядок або стовпець, а CSS Grid — для двовимірних макетів із одночасним керуванням рядками та колонками.",
        "MDN: CSS Grid Layout", "MDN: Посібник із CSS Grid",
        "https://developer.mozilla.org/docs/Web/CSS/CSS_grid_layout"
    },
    {
        "fe-04", InterviewDirection::Frontend, "fe-html-css",
        "Semantic HTML5 & Modern CSS Layouts", "Семантичний HTML5 та сучасні CSS-макети",
        InterviewLevel::Senior,
        "How is CSS selector specificity calculated from highest to lowest weight?",
        "Як обчислюється специфічність CSS-селекторів від найбільшої ваги до найменшої?",
        "Inline styles outrank ID selectors, which outrank classes/attributes/pseudo-classes, which outrank type selectors and pseudo-elements.",
        "Вбудовані стилі (style) мають вищий пріоритет за ID-селектори, далі йдуть класи/атрибути/псевдокласи, і найнижчий пріоритет мають теги та псевдоелементи.",
        "MDN: Specificity", "MDN: Специфічність у CSS",
        "https://developer.mozilla.org/docs/Web/CSS/Specificity"
    },
    {
        "fe-05", InterviewDirection::Frontend, "fe-js-ts",
        "TypeScript & Modern JavaScript (ES6+, Async)", "TypeScript та сучасний JavaScript (ES6+, Async)",
        InterviewLevel::Junior,
        "How do let and const differ from var in JavaScript?",
        "Чим let і const відрізняються від var у JavaScript?",
        "let and const are block-scoped and stay in the temporal dead zone before initialization; var is function-scoped and hoisted with undefined.",
        "let і const мають блокову область видимості та перебувають у тимчасовій мертвій зоні до ініціалізації, тоді як var має функціональну область і піднімається зі значенням undefined.",
        "MDN: JavaScript Declarations", "MDN: Оголошення змінних у JS",
        "https://developer.mozilla.org/docs/Web/JavaScript/Guide/Grammar_and_types"
    },
    {
        "fe-06", InterviewDirection::Frontend, "fe-js-ts",
        "TypeScript & Modern JavaScript (ES6+, Async)", "TypeScript та сучасний JavaScript (ES6+, Async)",
        InterviewLevel::Middle,
        "What is a closure in JavaScript?",
        "Що таке замикання (closure) в JavaScript?",
        "A closure is the combination of a function and its lexical environment, allowing an inner function to keep access to outer variables after the outer function returns.",
        "Замикання — це поєднання функції та її лексичного оточення, завдяки чому внутрішня функція зберігає доступ до змінних зовнішньої навіть після її завершення.",
        "MDN: Closures", "MDN: Замикання в JavaScript",
        "https://developer.mozilla.org/docs/Web/JavaScript/Closures"
    },
    {
        "fe-07", InterviewDirection::Frontend, "fe-js-ts",
        "TypeScript & Modern JavaScript (ES6+, Async)", "TypeScript та сучасний JavaScript (ES6+, Async)",
        InterviewLevel::Junior,
        "In the JS Event Loop, which queue runs first after the call stack empties: microtasks or macrotasks?",
        "У Event Loop JavaScript яка черга виконується першою після очищення стека викликів: мікрозадачі чи макрозадачі?",
        "The microtask queue (e.g., Promise callbacks and queueMicrotask) is drained completely before the event loop takes the next macrotask such as setTimeout.",
        "Черга мікрозадач (наприклад, обробники Promise і queueMicrotask) очищається повністю до того, як Event Loop візьме наступну макрозадачу на кшталт setTimeout.",
        "MDN: Event Loop", "MDN: Цикл подій (Event Loop)",
        "https://developer.mozilla.org/docs/Web/JavaScript/Event_loop"
    },
    {
        "fe-08", InterviewDirection::Frontend, "fe-js-ts",
        "TypeScript & Modern JavaScript (ES6+, Async)", "TypeScript та сучасний JavaScript (ES6+, Async)",
        InterviewLevel::Senior,
        "Why is unknown safer than any in TypeScript?",
        "Чому тип unknown безпечніший за any у TypeScript?",
        "any disables type checking for operations on the value, whereas unknown requires narrowing or a type guard before accessing properties or calling methods.",
        "any повністю вимикає перевірку типів, а unknown змушує звузити тип або виконати перевірку (type guard) перед доступом до властивостей чи методів.",
        "TypeScript Handbook: unknown", "Документація TypeScript: тип unknown",
        "https://www.typescriptlang.org/docs/handbook/2/functions.html#unknown"
    },
    {
        "fe-09", InterviewDirection::Frontend, "fe-react-core",
        "React Framework, Hooks & Component Lifecycle", "React: хуки, стан та життєвий цикл компонентів",
        InterviewLevel::Junior,
        "Why must list items have stable key props in React?",
        "Навіщо елементам списку в React потрібні стабільні пропси key?",
        "Keys let React match elements across renders so it can preserve component state and update only changed items instead of recreating DOM nodes.",
        "Ключі дозволяють React зіставляти елементи між рендерами, щоб зберігати стан компонентів і оновлювати лише змінені вузли замість перестворення всього списку.",
        "React Docs: Rendering Lists", "Документація React: Списки",
        "https://react.dev/learn/rendering-lists"
    },
    {
        "fe-10", InterviewDirection::Frontend, "fe-react-core",
        "React Framework, Hooks & Component Lifecycle", "React: хуки, стан та життєвий цикл компонентів",
        InterviewLevel::Middle,
        "When does the cleanup function returned from useEffect execute?",
        "Коли виконується функція очищення (cleanup), повернута з useEffect?",
        "React runs the cleanup function before re-running the effect for new dependencies and once when the component unmounts.",
        "React викликає функцію очищення перед повторним запуском ефекту при зміні залежностей та під час розмонтування компонента.",
        "React Docs: Synchronizing with Effects", "Документація React: useEffect",
        "https://react.dev/learn/synchronizing-with-effects"
    },
    {
        "fe-11", InterviewDirection::Frontend, "fe-react-core",
        "React Framework, Hooks & Component Lifecycle", "React: хуки, стан та життєвий цикл компонентів",
        InterviewLevel::Junior,
        "What is the difference between a controlled and an uncontrolled form input in React?",
        "У чому різниця між керованим (controlled) та некерованим (uncontrolled) інпутом у React?",
        "A controlled input's value is driven by React state via value and onChange, while an uncontrolled input keeps its value in the DOM and is read via a ref.",
        "Значення керованого інпуту зберігається у стані React через value та onChange, а некерований зберігає значення в самому DOM і зчитується через ref.",
        "React Docs: Sharing State", "Документація React: Стан форм",
        "https://react.dev/learn/sharing-state-between-components"
    },
    {
        "fe-12", InterviewDirection::Frontend, "fe-react-core",
        "React Framework, Hooks & Component Lifecycle", "React: хуки, стан та життєвий цикл компонентів",
        InterviewLevel::Senior,
        "Why should hooks never be called inside conditions or loops?",
        "Чому хуки React не можна викликати всередині умов чи циклів?",
        "React tracks hooks by their consistent call order across renders; conditional calls shift indices and corrupt state matching.",
        "React зіставляє дані кожного хука за фіксованим порядком викликів між рендерами; умовний виклик зміщує порядок і ламає прив'язку стану.",
        "React Docs: Rules of Hooks", "Документація React: Правила хуків",
        "https://react.dev/reference/rules/rules-of-hooks"
    },
    {
        "fe-13", InterviewDirection::Frontend, "fe-nextjs",
        "Next.js App Router & Server Components (SSR/SSG)", "Next.js: App Router, серверні компоненти (SSR/SSG)",
        InterviewLevel::Middle,
        "What is the default component type in the Next.js App Router, and when do you add 'use client'?",
        "Який тип компонентів є стандартним у Next.js App Router і коли потрібно додавати 'use client'?",
        "Components in the App Router are Server Components by default; add 'use client' only when the component uses browser APIs, event handlers, or React state/effects.",
        "В App Router компоненти за замовчуванням серверні (RSC); директиву 'use client' додають лише там, де потрібні події, стан/ефекти React або браузерні API.",
        "Next.js Docs: Server and Client Components", "Документація Next.js: Компоненти",
        "https://nextjs.org/docs/app/building-your-application/rendering/server-components"
    },
    {
        "fe-14", InterviewDirection::Frontend, "fe-nextjs",
        "Next.js App Router & Server Components (SSR/SSG)", "Next.js: App Router, серверні компоненти (SSR/SSG)",
        InterviewLevel::Junior,
        "How do SSR and SSG differ in Next.js?",
        "Чим відрізняються SSR та SSG у Next.js?",
        "SSG generates HTML once at build time for fast CDN caching, while SSR renders HTML dynamically on the server for every incoming request.",
        "SSG генерує HTML один раз під час білду для кешування, а SSR формує HTML на сервері динамічно на кожен запит користувача.",
        "Next.js Docs: Rendering", "Документація Next.js: Рендеринг",
        "https://nextjs.org/docs"
    },
    {
        "fe-15", InterviewDirection::Frontend, "fe-nextjs",
        "Next.js App Router & Server Components (SSR/SSG)", "Next.js: App Router, серверні компоненти (SSR/SSG)",
        InterviewLevel::Senior,
        "What happens during React hydration after server-rendered HTML arrives in the browser?",
        "Що відбувається під час гідратації (hydration) після завантаження HTML із сервера в браузері?",
        "React attaches event listeners and reconciles client component trees with the existing server-rendered DOM without recreating all markup.",
        "React прив'язує обробники подій і синхронізує клієнтське дерево компонентів із уже наявним DOM від сервера без повного перемальовування розмітки.",
        "React Docs: hydrateRoot", "Документація React: Гідратація",
        "https://react.dev/reference/react-dom/client/hydrateRoot"
    },
    {
        "fe-16", InterviewDirection::Frontend, "fe-nextjs",
        "Next.js App Router & Server Components (SSR/SSG)", "Next.js: App Router, серверні компоненти (SSR/SSG)",
        InterviewLevel::Senior,
        "Why can importing a Server-only secret module inside a Client Component leak or fail?",
        "Чому імпорт серверного модуля із секретами в Client Component небезпечний або спричиняє помилку?",
        "Client Components are bundled into browser JavaScript, so server secrets or Node-only APIs would either be exposed to users or fail during client bundling.",
        "Client Components потрапляють у браузерний бандл, тому серверні секрети можуть витекти на клієнт, а Node-залежності не працюватимуть у браузері.",
        "Next.js Docs: Composition Patterns", "Документація Next.js: Сервер і клієнт",
        "https://nextjs.org/docs/app/building-your-application/rendering/composition-patterns"
    },
    {
        "fe-17", InterviewDirection::Frontend, "fe-state-mgmt",
        "Global State Management (Zustand, Redux Toolkit)", "Керування глобальним станом (Zustand, Redux Toolkit)",
        InterviewLevel::Junior,
        "What does lifting state up mean in React architecture?",
        "Що означає підняття стану (lifting state up) в архітектурі React?",
        "Moving shared state to the closest common ancestor component so sibling components stay synchronized through props.",
        "Перенесення спільного стану до найближчого спільного батьківського компонента, щоб дочірні компоненти отримували узгоджені дані через пропси.",
        "React Docs: Lifting State Up", "Документація React: Підняття стану",
        "https://react.dev/learn/sharing-state-between-components"
    },
    {
        "fe-18", InterviewDirection::Frontend, "fe-state-mgmt",
        "Global State Management (Zustand, Redux Toolkit)", "Керування глобальним станом (Zustand, Redux Toolkit)",
        InterviewLevel::Middle,
        "Why must Redux reducers remain pure functions?",
        "Чому редьюсери в Redux мають залишатися чистими функціями?",
        "Predictable state updates and time-travel debugging rely on reducers computing the next immutable state solely from current state and action without side effects.",
        "Передбачуване оновлення стану потребує, щоб редьюсер обчислював новий стан лише з поточного стану та action без побічних ефектів чи мутацій.",
        "Redux Toolkit: Core Concepts", "Посібник із Redux Toolkit",
        "https://redux.js.org/introduction/getting-started"
    },
    {
        "fe-19", InterviewDirection::Frontend, "fe-state-mgmt",
        "Global State Management (Zustand, Redux Toolkit)", "Керування глобальним станом (Zustand, Redux Toolkit)",
        InterviewLevel::Junior,
        "Why should selectors in Zustand subscribe only to the needed slice rather than the whole store?",
        "Чому селектори в Zustand мають підписуватися лише на потрібну частину стану, а не на весь стор?",
        "Selecting only the fields a component actually reads prevents unnecessary re-renders whenever unrelated fields in the store change.",
        "Вибірка лише потрібних полів запобігає зайвим перерендерам компонента, коли у сторі змінюються інші, не пов'язані з ним дані.",
        "React Docs: Scaling Up State", "Документація React: Масштабування стану",
        "https://react.dev/learn/scaling-up-with-reducer-and-context"
    },
    {
        "fe-20", InterviewDirection::Frontend, "fe-state-mgmt",
        "Global State Management (Zustand, Redux Toolkit)", "Керування глобальним станом (Zustand, Redux Toolkit)",
        InterviewLevel::Senior,
        "How does Redux Toolkit's createSlice let you write mutating syntax safely?",
        "Як createSlice у Redux Toolkit дозволяє писати синтаксис мутацій без порушення незмінності стану?",
        "Redux Toolkit uses Immer internally to record draft changes and produce a new immutable state object automatically.",
        "Redux Toolkit використовує всередині бібліотеку Immer, яка перехоплює зміни чернетки та повертає новий незмінний об'єкт стану.",
        "Redux Toolkit: createSlice", "Документація Redux Toolkit: createSlice",
        "https://redux-toolkit.js.org/api/createSlice"
    },

    // =========================================================================
    // BACKEND (20 cards across 5 Preparation topics)
    // =========================================================================
    {
        "be-01", InterviewDirection::Backend, "be-csharp",
        "C# Language Features & .NET Runtime", "Мова C# та платформа .NET",
        InterviewLevel::Junior,
        "How do value types (struct) differ from reference types (class) in C#?",
        "Чим типи значень (struct) відрізняються від посилальних типів (class) у C#?",
        "Value types hold their data directly and copy on assignment, whereas reference type variables hold a reference to an object allocated on the managed heap.",
        "Типи значень зберігають дані безпосередньо й копіюються при присвоєнні, а змінні посилальних типів зберігають посилання на об'єкт у керованій купі.",
        "Microsoft Learn: C# Type System", "Microsoft Learn: Система типів C#",
        "https://learn.microsoft.com/dotnet/csharp/fundamentals/types/"
    },
    {
        "be-02", InterviewDirection::Backend, "be-csharp",
        "C# Language Features & .NET Runtime", "Мова C# та платформа .NET",
        InterviewLevel::Middle,
        "What is the purpose of record types introduced in C#?",
        "Для чого в C# призначені типи record?",
        "Records provide built-in value-based equality, concise immutable syntax, and non-destructive copying via the with expression for DTOs and domain models.",
        "Типи record забезпечують порівняння за значенням, лаконічний незмінний синтаксис і копіювання з модифікацією через with — ідеально для DTO та моделей.",
        "Microsoft Learn: Records", "Microsoft Learn: Типи record у C#",
        "https://learn.microsoft.com/dotnet/csharp/fundamentals/types/records"
    },
    {
        "be-03", InterviewDirection::Backend, "be-csharp",
        "C# Language Features & .NET Runtime", "Мова C# та платформа .NET",
        InterviewLevel::Junior,
        "Why does LINQ defer execution for queries like Where and Select?",
        "Чому запити LINQ на кшталт Where та Select використовують відкладене виконання (deferred execution)?",
        "Deferred execution evaluates the query only when enumerated (e.g., foreach or ToList), allowing composition without intermediate allocations.",
        "Відкладене виконання обчислює запит лише під час ітерації (foreach або ToList), що дає змогу комбінувати фільтри без проміжних колекцій у пам'яті.",
        "Microsoft Learn: LINQ Execution", "Microsoft Learn: Виконання LINQ",
        "https://learn.microsoft.com/dotnet/csharp/linq/get-started/introduction-to-linq-queries"
    },
    {
        "be-04", InterviewDirection::Backend, "be-csharp",
        "C# Language Features & .NET Runtime", "Мова C# та платформа .NET",
        InterviewLevel::Senior,
        "When should a class implement IDisposable in .NET?",
        "Коли клас у .NET має реалізовувати інтерфейс IDisposable?",
        "Implement IDisposable when a type owns unmanaged resources (file handles, sockets) or wraps other disposable objects that must be released deterministically.",
        "IDisposable реалізують, коли тип володіє некерованими ресурсами (файли, сокети) або іншими IDisposable-об'єктами, які потрібно звільняти детерміновано.",
        "Microsoft Learn: IDisposable", "Microsoft Learn: Звільнення ресурсів",
        "https://learn.microsoft.com/dotnet/standard/garbage-collection/implementing-dispose"
    },
    {
        "be-05", InterviewDirection::Backend, "be-aspnet",
        "ASP.NET Core REST API, Controllers & Middleware", "ASP.NET Core: REST API, контролери та Middleware",
        InterviewLevel::Junior,
        "What is middleware in the ASP.NET Core request pipeline?",
        "Що таке middleware у конвеєрі обробки запитів ASP.NET Core?",
        "Middleware components form a chain where each component can process an HTTP request, pass it to the next delegate, and inspect or modify the response on the way back.",
        "Middleware утворюють ланцюжок обробки: кожен компонент може обробити запит, передати керування далі та змінити відповідь на зворотному шляху.",
        "Microsoft Learn: ASP.NET Core Middleware", "Microsoft Learn: Middleware",
        "https://learn.microsoft.com/aspnet/core/fundamentals/middleware/"
    },
    {
        "be-06", InterviewDirection::Backend, "be-aspnet",
        "ASP.NET Core REST API, Controllers & Middleware", "ASP.NET Core: REST API, контролери та Middleware",
        InterviewLevel::Middle,
        "How do Transient, Scoped, and Singleton lifetimes differ in ASP.NET Core DI?",
        "Чим відрізняються часи життя сервісів Transient, Scoped і Singleton у DI ASP.NET Core?",
        "Transient creates a new instance every time requested, Scoped creates one instance per HTTP request, and Singleton shares one instance for the application lifetime.",
        "Transient створює екземпляр на кожне звернення, Scoped — один на весь HTTP-запит, а Singleton — єдиний екземпляр на весь час роботи застосунку.",
        "Microsoft Learn: Dependency Injection", "Microsoft Learn: DI в ASP.NET Core",
        "https://learn.microsoft.com/aspnet/core/fundamentals/dependency-injection"
    },
    {
        "be-07", InterviewDirection::Backend, "be-aspnet",
        "ASP.NET Core REST API, Controllers & Middleware", "ASP.NET Core: REST API, контролери та Middleware",
        InterviewLevel::Junior,
        "Which HTTP methods are idempotent according to HTTP semantics: GET, PUT, DELETE, or POST?",
        "Які HTTP-методи є ідемпотентними за специфікацією: GET, PUT, DELETE чи POST?",
        "GET, PUT, and DELETE are idempotent (repeating the same request leaves the server state the same after the first call), whereas POST is generally not idempotent.",
        "GET, PUT і DELETE є ідемпотентними (повторний однаковий запит не змінює результат понад перший виклик), тоді як POST зазвичай не ідемпотентний.",
        "MDN: Idempotent Methods", "MDN: Ідемпотентність HTTP",
        "https://developer.mozilla.org/docs/Glossary/Idempotent"
    },
    {
        "be-08", InterviewDirection::Backend, "be-aspnet",
        "ASP.NET Core REST API, Controllers & Middleware", "ASP.NET Core: REST API, контролери та Middleware",
        InterviewLevel::Senior,
        "Why is Captive Dependency a bug in ASP.NET Core Dependency Injection?",
        "Чому Captive Dependency (захоплена залежність) є помилкою в DI ASP.NET Core?",
        "Injecting a Scoped service into a Singleton captures the scoped instance for the app's entire lifetime, causing concurrency bugs and stale DbContext state.",
        "Впровадження Scoped-сервісу в Singleton утримує його на весь час життя програми, що призводить до гонок даних і некоректного стану DbContext.",
        "Microsoft Learn: Service Lifetimes", "Microsoft Learn: Життєвий цикл DI",
        "https://learn.microsoft.com/dotnet/core/extensions/dependency-injection#service-lifetimes"
    },
    {
        "be-09", InterviewDirection::Backend, "be-sql-db",
        "Relational Databases, PostgreSQL & SQL Optimization", "Реляційні БД, PostgreSQL та оптимізація SQL",
        InterviewLevel::Junior,
        "How do WHERE and HAVING differ in a SQL SELECT query?",
        "У чому різниця між WHERE та HAVING у SQL-запиті SELECT?",
        "WHERE filters individual rows before grouping, whereas HAVING filters aggregated groups produced by GROUP BY.",
        "WHERE фільтрує окремі рядки до групування, а HAVING фільтрує вже згруповані результати після GROUP BY.",
        "PostgreSQL Docs: SELECT", "Документація PostgreSQL: SELECT",
        "https://www.postgresql.org/docs/current/sql-select.html"
    },
    {
        "be-10", InterviewDirection::Backend, "be-sql-db",
        "Relational Databases, PostgreSQL & SQL Optimization", "Реляційні БД, PostgreSQL та оптимізація SQL",
        InterviewLevel::Middle,
        "What is the trade-off of adding B-tree indexes to a database table?",
        "Який компроміс виникає при додаванні B-tree індексів до таблиці БД?",
        "Indexes speed up read queries and sorting, but require extra disk space and slightly slow down INSERT, UPDATE, and DELETE operations because indexes must also be updated.",
        "Індекси прискорюють пошук і сортування, але займають додаткове місце й трохи сповільнюють INSERT, UPDATE і DELETE через необхідність оновлювати індекс.",
        "PostgreSQL Docs: Indexes", "Документація PostgreSQL: Індекси",
        "https://www.postgresql.org/docs/current/indexes.html"
    },
    {
        "be-11", InterviewDirection::Backend, "be-sql-db",
        "Relational Databases, PostgreSQL & SQL Optimization", "Реляційні БД, PostgreSQL та оптимізація SQL",
        InterviewLevel::Junior,
        "What do the ACID properties stand for in relational database transactions?",
        "Що означають властивості ACID у транзакціях реляційних баз даних?",
        "Atomicity (all-or-nothing), Consistency (valid state transitions), Isolation (concurrent transactions do not corrupt each other), and Durability (committed data persists).",
        "Атомарність (усе або нічого), Узгодженість (коректні переходи даних), Ізольованість (відсутність взаємного псування транзакцій) та Надійність збереження.",
        "PostgreSQL Docs: Transactions", "Документація PostgreSQL: Транзакції",
        "https://www.postgresql.org/docs/current/tutorial-transactions.html"
    },
    {
        "be-12", InterviewDirection::Backend, "be-sql-db",
        "Relational Databases, PostgreSQL & SQL Optimization", "Реляційні БД, PostgreSQL та оптимізація SQL",
        InterviewLevel::Senior,
        "When does PostgreSQL EXPLAIN ANALYZE help diagnose a slow query?",
        "Чим команда EXPLAIN ANALYZE у PostgreSQL допомагає в діагностиці повільних запитів?",
        "EXPLAIN ANALYZE executes the query and reports the real execution plan, actual row counts, and time spent at each node so you can spot sequential scans or bad estimates.",
        "EXPLAIN ANALYZE реально виконує запит і показує фактичний план виконання, кількість рядків і час кожного вузла, виявляючи Sequential Scan чи хибні оцінки.",
        "PostgreSQL Docs: Using EXPLAIN", "Документація PostgreSQL: EXPLAIN",
        "https://www.postgresql.org/docs/current/using-explain.html"
    },
    {
        "be-13", InterviewDirection::Backend, "be-efcore",
        "Entity Framework Core & Data Access", "Entity Framework Core та доступ до даних",
        InterviewLevel::Junior,
        "What is the role of DbContext in Entity Framework Core?",
        "Яка роль DbContext у Entity Framework Core?",
        "DbContext represents a database session used to query entities, track changes in memory, and persist updates via SaveChangesAsync.",
        "DbContext представляє сесію роботи з базою даних: виконує запити, відстежує зміни сутностей у пам'яті та зберігає їх через SaveChangesAsync.",
        "Microsoft Learn: DbContext", "Microsoft Learn: Контекст DbContext",
        "https://learn.microsoft.com/ef/core/dbcontext-configuration/"
    },
    {
        "be-14", InterviewDirection::Backend, "be-efcore",
        "Entity Framework Core & Data Access", "Entity Framework Core та доступ до даних",
        InterviewLevel::Middle,
        "Why use AsNoTracking() on read-only EF Core queries?",
        "Навіщо використовувати AsNoTracking() у запитах EF Core лише для читання?",
        "AsNoTracking() skips building change-tracker snapshots, reducing memory overhead and CPU cost when entities will not be modified.",
        "AsNoTracking() вимикає відстеження змін у пам'яті, що зменшує споживання пам'яті та навантаження на CPU для read-only запитів.",
        "Microsoft Learn: Tracking vs No-Tracking", "Microsoft Learn: No-Tracking запити",
        "https://learn.microsoft.com/ef/core/querying/tracking"
    },
    {
        "be-15", InterviewDirection::Backend, "be-efcore",
        "Entity Framework Core & Data Access", "Entity Framework Core та доступ до даних",
        InterviewLevel::Junior,
        "What is the N+1 query problem in ORMs like EF Core and how do you fix it?",
        "Що таке проблема запитів N+1 в ORM як EF Core і як її виправити?",
        "N+1 occurs when loading 1 parent query triggers N separate queries for related children; fix it with eager loading (Include), projection (Select), or split queries.",
        "Проблема N+1 виникає, коли завантаження N батьківських записів породжує N додаткових запитів для дочірніх; це вирішують Include або проєкцією через Select.",
        "Microsoft Learn: Loading Related Data", "Microsoft Learn: Завантаження зв'язаних даних",
        "https://learn.microsoft.com/ef/core/querying/related-data/"
    },
    {
        "be-16", InterviewDirection::Backend, "be-efcore",
        "Entity Framework Core & Data Access", "Entity Framework Core та доступ до даних",
        InterviewLevel::Senior,
        "Why is IQueryable dangerous if exposed carelessly outside the data layer?",
        "Чому повернення IQueryable без контролю за межі шару даних може бути небезпечним?",
        "Callers can append untranslatable C# expressions causing runtime failures or trigger unexpected database queries and leaked data shape assumptions.",
        "Зовнішній код може додати вирази, які не транслюються в SQL і впадуть у рантаймі, або спричинити неконтрольовані запити до бази даних.",
        "Microsoft Learn: Client vs Server Evaluation", "Microsoft Learn: Обчислення запитів у EF",
        "https://learn.microsoft.com/ef/core/querying/client-eval"
    },
    {
        "be-17", InterviewDirection::Backend, "be-async",
        "Asynchronous Programming & Concurrency", "Асинхронне програмування (async/await) та багатопоточність",
        InterviewLevel::Junior,
        "Why should you avoid calling .Result or .Wait() on a Task in ASP.NET Core?",
        "Чому в ASP.NET Core слід уникати виклику .Result або .Wait() на Task?",
        "Blocking on tasks wastes thread-pool threads under load and can cause deadlocks when synchronization contexts are involved; prefer async/await all the way.",
        "Блокування потоку на Task марнує потоки пулу під навантаженням і може призвести до deadlock; слід використовувати await на всьому шляху викликів.",
        "Microsoft Learn: Async Best Practices", "Microsoft Learn: Асинхронне програмування",
        "https://learn.microsoft.com/dotnet/csharp/asynchronous-programming/"
    },
    {
        "be-18", InterviewDirection::Backend, "be-async",
        "Asynchronous Programming & Concurrency", "Асинхронне програмування (async/await) та багатопоточність",
        InterviewLevel::Middle,
        "Why is async void discouraged outside UI event handlers?",
        "Чому async void не рекомендується використовувати поза обробниками подій UI?",
        "Callers cannot await an async void method, and unhandled exceptions inside it cannot be caught by normal try/catch blocks around the call.",
        "Викликаючий код не може дочекатися завершення async void (через await), а неперехоплені винятки всередині можуть аварійно завершити процес.",
        "Microsoft Learn: Async Return Types", "Microsoft Learn: Типи повернення async",
        "https://learn.microsoft.com/dotnet/csharp/asynchronous-programming/async-return-types"
    },
    {
        "be-19", InterviewDirection::Backend, "be-async",
        "Asynchronous Programming & Concurrency", "Асинхронне програмування (async/await) та багатопоточність",
        InterviewLevel::Junior,
        "What is CancellationToken used for in ASP.NET Core endpoints?",
        "Навіщо передавати CancellationToken в ендпоінти ASP.NET Core?",
        "CancellationToken notifies database queries and HTTP calls when a client disconnects or times out so the server can abort unnecessary work cleanly.",
        "CancellationToken дозволяє скасувати запит до БД або зовнішній HTTP-виклик, якщо клієнт розірвав з'єднання, не витрачаючи ресурси сервера даремно.",
        "Microsoft Learn: Cancellation in Managed Threads", "Microsoft Learn: CancellationToken",
        "https://learn.microsoft.com/dotnet/standard/threading/cancellation-in-managed-threads"
    },
    {
        "be-20", InterviewDirection::Backend, "be-async",
        "Asynchronous Programming & Concurrency", "Асинхронне програмування (async/await) та багатопоточність",
        InterviewLevel::Senior,
        "When does Task.WhenAll outperform awaiting tasks sequentially in a loop?",
        "Коли Task.WhenAll працює швидше, ніж послідовний await задач у циклі?",
        "When tasks perform independent I/O operations (e.g., separate HTTP calls), Task.WhenAll runs them concurrently and finishes in max latency instead of their sum.",
        "Коли задачі виконують незалежні операції вводу-виводу (наприклад, різні HTTP-запити), Task.WhenAll запускає їх паралельно замість послідовного очікування.",
        "Microsoft Learn: Task.WhenAll", "Microsoft Learn: Паралельне очікування Task",
        "https://learn.microsoft.com/dotnet/api/system.threading.tasks.task.whenall"
    },

    // =========================================================================
    // DEVOPS (20 cards across 5 Preparation topics)
    // =========================================================================
    {
        "do-01", InterviewDirection::DevOps, "do-linux",
        "Linux Administration, Shell & Process Management", "Адміністрування Linux, Shell та керування процесами",
        InterviewLevel::Junior,
        "What do the digits mean in chmod 755 on Linux?",
        "Що означають цифри у команді chmod 755 у Linux?",
        "7 (rwx) grants read, write, and execute to the owner; 5 (r-x) grants read and execute to the group and all other users.",
        "7 (rwx) дає власнику читання, запис і виконання; 5 (r-x) дає групі та іншим користувачам лише читання й виконання.",
        "Ubuntu Linux Command Line", "Посібник Linux CLI",
        "https://ubuntu.com/tutorials/command-line-for-beginners"
    },
    {
        "do-02", InterviewDirection::DevOps, "do-linux",
        "Linux Administration, Shell & Process Management", "Адміністрування Linux, Shell та керування процесами",
        InterviewLevel::Middle,
        "How does SIGTERM differ from SIGKILL when stopping a process?",
        "Чим сигнал SIGTERM відрізняється від SIGKILL при зупинці процесу?",
        "SIGTERM asks the process to shut down gracefully so it can flush data and release locks, whereas SIGKILL immediately terminates the process at kernel level without cleanup.",
        "SIGTERM просить процес завершитися коректно (зі збереженням даних), а SIGKILL миттєво знищує процес на рівні ядра без можливості перехоплення.",
        "Ubuntu Server Docs", "Документація Ubuntu",
        "https://ubuntu.com/tutorials/command-line-for-beginners"
    },
    {
        "do-03", InterviewDirection::DevOps, "do-linux",
        "Linux Administration, Shell & Process Management", "Адміністрування Linux, Shell та керування процесами",
        InterviewLevel::Junior,
        "Which systemd command displays live logs for a service unit?",
        "Яка команда у systemd показує живі логи сервісу?",
        "Use journalctl -u <service> -f to stream live journal logs for a specific systemd service.",
        "Команда journalctl -u <service> -f транслює логи конкретного сервісу systemd в реальному часі.",
        "Ubuntu Server Guide", "Довідник команд Linux",
        "https://ubuntu.com/tutorials/command-line-for-beginners"
    },
    {
        "do-04", InterviewDirection::DevOps, "do-linux",
        "Linux Administration, Shell & Process Management", "Адміністрування Linux, Shell та керування процесами",
        InterviewLevel::Senior,
        "What happens to disk space if you delete an open log file while a process still writes to it?",
        "Що відбувається з місцем на диску, якщо видалити відкритий файл журналу, поки процес ще пише в нього?",
        "The directory entry disappears immediately, but the kernel does not free the disk blocks until the process closes the open file descriptor.",
        "Ім'я файлу зникає з каталогу, але дисковий простір не звільняється, доки процес не закриє відкритий файловий дескриптор.",
        "Ubuntu Command Line Guide", "Керування файлами в Linux",
        "https://ubuntu.com/tutorials/command-line-for-beginners"
    },
    {
        "do-05", InterviewDirection::DevOps, "do-docker",
        "Docker Containers & Multi-Stage Builds", "Docker: контейнери та багатоетапні збірки",
        InterviewLevel::Junior,
        "What is the difference between a Docker image and a Docker container?",
        "У чому різниця між Docker-образом (image) та контейнером (container)?",
        "An image is an immutable read-only template with app binaries and dependencies, whereas a container is a running (or stopped) writable instance created from that image.",
        "Образ — це незмінний шаблон зібраного застосунку й залежностей, а контейнер — запущений (або зупинений) екземпляр цього образу з власним шаром запису.",
        "Docker Get Started", "Посібник Docker",
        "https://docs.docker.com/get-started/"
    },
    {
        "do-06", InterviewDirection::DevOps, "do-docker",
        "Docker Containers & Multi-Stage Builds", "Docker: контейнери та багатоетапні збірки",
        InterviewLevel::Middle,
        "Why use multi-stage builds in a Dockerfile?",
        "Навіщо використовувати багатоетапні збірки (multi-stage builds) у Dockerfile?",
        "Multi-stage builds compile in a full SDK image and copy only the built artifacts into a minimal runtime image, shrinking image size and attack surface.",
        "Вони дозволяють компілювати код у повному SDK-образі, а у фінальний мінімальний образ скопіювати лише готові бінарники, зменшуючи розмір і ризики безпеки.",
        "Docker Docs: Multi-stage Builds", "Docker: Багатоетапні збірки",
        "https://docs.docker.com/build/building/multi-stage/"
    },
    {
        "do-07", InterviewDirection::DevOps, "do-docker",
        "Docker Containers & Multi-Stage Builds", "Docker: контейнери та багатоетапні збірки",
        InterviewLevel::Junior,
        "Why copy dependency manifests (like package.json or *.csproj) before the rest of source code in a Dockerfile?",
        "Навіщо в Dockerfile копіювати файли залежностей (наприклад package.json чи *.csproj) раніше за решту коду?",
        "Docker caches layers sequentially; placing dependency installation before source copy reuses the dependency layer when only application code changes.",
        "Docker кешує шари послідовно: раннє встановлення залежностей дозволяє перевикористовувати цей кешований шар при зміні лише вихідного коду.",
        "Docker Best Practices", "Кращі практики Dockerfile",
        "https://docs.docker.com/develop/develop-images/guidelines/"
    },
    {
        "do-08", InterviewDirection::DevOps, "do-docker",
        "Docker Containers & Multi-Stage Builds", "Docker: контейнери та багатоетапні збірки",
        InterviewLevel::Senior,
        "How do bind mounts differ from Docker named volumes for persistent data?",
        "Чим bind mounts відрізняються від іменованих Docker volumes для збереження даних?",
        "Named volumes are managed directly by Docker and decoupled from host layout, while bind mounts map a specific host file or directory path into the container.",
        "Named volumes керуються самим Docker і не прив'язані до структури хоста, тоді як bind mount підключає конкретний локальний каталог чи файл хоста.",
        "Docker Docs: Storage", "Docker: Збереження даних",
        "https://docs.docker.com/storage/"
    },
    {
        "do-09", InterviewDirection::DevOps, "do-k8s",
        "Kubernetes Architecture, Pods & Services", "Kubernetes: архітектура, поди та сервіси",
        InterviewLevel::Junior,
        "What is the smallest deployable unit in Kubernetes?",
        "Яка найменша одиниця розгортання в Kubernetes?",
        "A Pod is the smallest deployable unit; it encapsulates one or more tightly coupled containers sharing network IP and storage volumes.",
        "Pod (под) — найменша одиниця розгортання в Kubernetes, яка об'єднує один або кілька контейнерів зі спільною мережевою адресою та сховищем.",
        "Kubernetes Docs: Pods", "Документація Kubernetes: Поди",
        "https://kubernetes.io/docs/concepts/workloads/pods/"
    },
    {
        "do-10", InterviewDirection::DevOps, "do-k8s",
        "Kubernetes Architecture, Pods & Services", "Kubernetes: архітектура, поди та сервіси",
        InterviewLevel::Middle,
        "How do livenessProbe and readinessProbe differ in Kubernetes?",
        "Чим відрізняються livenessProbe та readinessProbe у Kubernetes?",
        "Liveness checks whether a container is stuck and needs a restart; readiness checks whether the Pod is ready to receive Service traffic.",
        "Liveness перевіряє, чи контейнер не завис і чи не час його перезапустити, а readiness визначає, чи готовий под приймати трафік від Service.",
        "Kubernetes Docs: Probes", "Документація Kubernetes: Проби",
        "https://kubernetes.io/docs/tasks/configure-pod-container/configure-liveness-readiness-startup-probes/"
    },
    {
        "do-11", InterviewDirection::DevOps, "do-k8s",
        "Kubernetes Architecture, Pods & Services", "Kubernetes: архітектура, поди та сервіси",
        InterviewLevel::Junior,
        "Why do you need a Kubernetes Service in front of a Deployment?",
        "Навіщо потрібен Kubernetes Service перед Deployment?",
        "Pods have ephemeral IPs that change on restarts or scaling; a Service provides a stable virtual IP, DNS name, and load balancing across matching Pods.",
        "Поди мають тимчасові IP, що змінюються при перезапусках; Service дає стабільний IP, DNS-ім'я та балансування навантаження між активними подами.",
        "Kubernetes Docs: Services", "Документація Kubernetes: Сервіси",
        "https://kubernetes.io/docs/concepts/services-networking/service/"
    },
    {
        "do-12", InterviewDirection::DevOps, "do-k8s",
        "Kubernetes Architecture, Pods & Services", "Kubernetes: архітектура, поди та сервіси",
        InterviewLevel::Senior,
        "What is the difference between a ConfigMap and a Secret in Kubernetes?",
        "Чим ConfigMap відрізняється від Secret у Kubernetes?",
        "ConfigMap stores non-confidential configuration key-value pairs, whereas Secret is designed for sensitive data like tokens and keys with stricter access controls.",
        "ConfigMap зберігає неконфіденційну конфігурацію, а Secret призначений для чутливих даних (паролі, ключі, токени) з посиленим контролем доступу.",
        "Kubernetes Docs: Secrets", "Документація Kubernetes: Secrets",
        "https://kubernetes.io/docs/concepts/configuration/secret/"
    },
    {
        "do-13", InterviewDirection::DevOps, "do-cicd",
        "CI/CD Pipelines (GitHub Actions, Build & Deploy)", "CI/CD пайплайни (GitHub Actions, збірка та деплой)",
        InterviewLevel::Junior,
        "What is the difference between Continuous Integration (CI) and Continuous Delivery/Deployment (CD)?",
        "У чому різниця між Continuous Integration (CI) та Continuous Delivery/Deployment (CD)?",
        "CI automatically builds and tests every code change merged or opened in PRs; CD automates packaging and releasing verified builds to staging or production.",
        "CI автоматично збирає й тестує зміни коду на кожному коміті/PR, а CD автоматизує пакування та доставку перевіреної збірки в оточення чи продакшн.",
        "GitHub Actions Docs", "Документація GitHub Actions",
        "https://docs.github.com/actions"
    },
    {
        "do-14", InterviewDirection::DevOps, "do-cicd",
        "CI/CD Pipelines (GitHub Actions, Build & Deploy)", "CI/CD пайплайни (GitHub Actions, збірка та деплой)",
        InterviewLevel::Middle,
        "Why should secrets never be printed directly in CI/CD workflow logs?",
        "Чому секрети ніколи не можна виводити напряму в логи CI/CD пайплайнів?",
        "CI logs are often visible to repository collaborators or persisted in build history, and printing manipulated values can bypass automatic log masking.",
        "Логи CI зазвичай доступні ширшому колу учасників і зберігаються в історії; пряме виведення чи трансформація секретів може обійти маскування в логах.",
        "GitHub Docs: Using Secrets", "GitHub: Безпечне використання секретів",
        "https://docs.github.com/actions/security-for-github-actions/security-guides/using-secrets-in-github-actions"
    },
    {
        "do-15", InterviewDirection::DevOps, "do-cicd",
        "CI/CD Pipelines (GitHub Actions, Build & Deploy)", "CI/CD пайплайни (GitHub Actions, збірка та деплой)",
        InterviewLevel::Junior,
        "Why use frozen lockfiles (e.g., pnpm install --frozen-lockfile) in CI?",
        "Навіщо використовувати frozen lockfile (наприклад pnpm install --frozen-lockfile) у CI?",
        "It ensures reproducible builds by failing immediately if package.json and the lockfile are out of sync rather than silently upgrading dependencies.",
        "Це гарантує відтворюваність збірок: пайплайн зупиниться при розбіжності package.json і lock-файлу замість непомітного оновлення пакетів.",
        "GitHub Actions: Building & Testing", "GitHub Actions: Збірка та тестування",
        "https://docs.github.com/actions/automating-builds-and-tests"
    },
    {
        "do-16", InterviewDirection::DevOps, "do-cicd",
        "CI/CD Pipelines (GitHub Actions, Build & Deploy)", "CI/CD пайплайни (GitHub Actions, збірка та деплой)",
        InterviewLevel::Senior,
        "How does a Blue-Green deployment reduce release downtime and rollback risk?",
        "Як стратегія Blue-Green деплою зменшує простій та ризик під час релізу?",
        "Two identical environments run side by side; traffic switches atomically to the new environment after health checks pass, allowing instant rollback by switching back.",
        "Два ідентичні оточення працюють паралельно: після перевірки здоров'я трафік перемикається на нову версію, а відкат відбувається миттєво поверненням маршрутизації.",
        "Kubernetes Docs: Deployments", "Документація по деплоях",
        "https://kubernetes.io/docs/concepts/workloads/controllers/deployment/"
    },
    {
        "do-17", InterviewDirection::DevOps, "do-networking",
        "Networking, DNS, TLS & Reverse Proxies (Nginx)", "Мережі, DNS, TLS/SSL та Reverse Proxy (Nginx)",
        InterviewLevel::Junior,
        "What is the primary role of DNS in web requests?",
        "Яка основна роль DNS під час веб-запиту?",
        "DNS translates human-readable domain names like api.example.com into the IP addresses computers use to route packets.",
        "DNS перетворює зрозумілі людині доменні імена на IP-адреси серверів для маршрутизації мережевого трафіку.",
        "MDN: What is DNS?", "MDN: Що таке DNS?",
        "https://developer.mozilla.org/docs/Learn_web_development/Howto/Web_mechanics/What_is_a_domain_name"
    },
    {
        "do-18", InterviewDirection::DevOps, "do-networking",
        "Networking, DNS, TLS & Reverse Proxies (Nginx)", "Мережі, DNS, TLS/SSL та Reverse Proxy (Nginx)",
        InterviewLevel::Middle,
        "Why place Nginx as a reverse proxy in front of an ASP.NET Core or Node backend?",
        "Навіщо ставити Nginx як reverse proxy перед бекендом на ASP.NET Core чи Node?",
        "Nginx handles TLS termination, static file serving, response compression, connection buffering, and load balancing efficiently before requests reach app workers.",
        "Nginx бере на себе TLS-термінацію, роздачу статики, стиснення, буферизацію з'єднань та балансування перед тим, як запит дійде до сервера застосунку.",
        "NGINX Beginner's Guide", "Посібник для початківців NGINX",
        "https://nginx.org/en/docs/beginners_guide.html"
    },
    {
        "do-19", InterviewDirection::DevOps, "do-networking",
        "Networking, DNS, TLS & Reverse Proxies (Nginx)", "Мережі, DNS, TLS/SSL та Reverse Proxy (Nginx)",
        InterviewLevel::Junior,
        "What does TLS (HTTPS) protect against compared to plain HTTP?",
        "Від чого захищає TLS (HTTPS) порівняно зі звичайним HTTP?",
        "TLS encrypts data in transit, verifies server identity via certificates, and guarantees message integrity against eavesdropping and tampering.",
        "TLS шифрує трафік у дорозі, підтверджує автентичність сервера сертифікатом і гарантує цілісність даних від прослуховування та підміни.",
        "MDN: Transport Layer Security", "MDN: Протокол TLS",
        "https://developer.mozilla.org/docs/Web/Security/Transport_Layer_Security"
    },
    {
        "do-20", InterviewDirection::DevOps, "do-networking",
        "Networking, DNS, TLS & Reverse Proxies (Nginx)", "Мережі, DNS, TLS/SSL та Reverse Proxy (Nginx)",
        InterviewLevel::Senior,
        "What is the difference between a 502 Bad Gateway and a 504 Gateway Timeout from a reverse proxy?",
        "У чому різниця між відповідями 502 Bad Gateway та 504 Gateway Timeout від reverse proxy?",
        "502 means the proxy received an invalid response or connection error from the upstream server, whereas 504 means the upstream failed to respond before the proxy timeout.",
        "502 означає, що проксі отримав некоректну відповідь або розрив від upstream-сервера, а 504 — що upstream не встиг відповісти у відведений таймаут.",
        "MDN: HTTP Status 502 / 504", "MDN: Коди статусів HTTP",
        "https://developer.mozilla.org/docs/Web/HTTP/Reference/Status"
    },

    // =========================================================================
    // QA (20 cards across 5 Preparation topics)
    // =========================================================================
    {
        "qa-01", InterviewDirection::Qa, "qa-fundamentals",
        "QA Fundamentals, SDLC & Test Design Techniques", "Основи тестування, SDLC та техніки тест-дизайну",
        InterviewLevel::Junior,
        "How do Verification and Validation differ in QA?",
        "У чому різниця між верифікацією (Verification) та валідацією (Validation) у QA?",
        "Verification checks whether the product matches specifications ('building the product right'), while Validation checks whether it meets real user needs ('building the right product').",
        "Верифікація перевіряє відповідність продукту специфікації (чи правильно ми будуємо), а валідація — чи вирішує продукт реальні потреби користувача.",
        "ISTQB Foundation Syllabus", "Програма сертифікації ISTQB",
        "https://www.istqb.org/certifications/certified-tester-foundation-level"
    },
    {
        "qa-02", InterviewDirection::Qa, "qa-fundamentals",
        "QA Fundamentals, SDLC & Test Design Techniques", "Основи тестування, SDLC та техніки тест-дизайну",
        InterviewLevel::Middle,
        "How do Equivalence Partitioning and Boundary Value Analysis complement each other?",
        "Як класи еквівалентності (Equivalence Partitioning) та аналіз граничних значень (BVA) доповнюють одне одного?",
        "Equivalence Partitioning splits inputs into representative groups so one case represents a partition, and BVA tests edges where off-by-one defects frequently hide.",
        "Класи еквівалентності групують вхідні дані зі спільною поведінкою, а BVA прицільно перевіряє межі цих діапазонів, де найчастіше трапляються помилки.",
        "ISTQB Foundation Syllabus", "Техніки тест-дизайну ISTQB",
        "https://www.istqb.org/certifications/certified-tester-foundation-level"
    },
    {
        "qa-03", InterviewDirection::Qa, "qa-fundamentals",
        "QA Fundamentals, SDLC & Test Design Techniques", "Основи тестування, SDLC та техніки тест-дизайну",
        InterviewLevel::Junior,
        "What distinguishes Smoke Testing from Regression Testing?",
        "Чим Smoke-тестування відрізняється від регресійного тестування?",
        "Smoke testing is a quick surface check confirming a new build starts and core paths work; regression testing verifies that new changes did not break existing features.",
        "Smoke-тест — це швидка перевірка, що білд стабільний і базові сценарії працюють; регресія перевіряє, що нові зміни не зламали існуючу функціональність.",
        "ISTQB Foundation Syllabus", "Види тестування ISTQB",
        "https://www.istqb.org/certifications/certified-tester-foundation-level"
    },
    {
        "qa-04", InterviewDirection::Qa, "qa-fundamentals",
        "QA Fundamentals, SDLC & Test Design Techniques", "Основи тестування, SDLC та техніки тест-дизайну",
        InterviewLevel::Senior,
        "What does the Test Pyramid recommend about the proportion of Unit, Integration, and E2E tests?",
        "Яке співвідношення Unit, Integration та E2E тестів рекомендує Піраміда тестування?",
        "Maintain a wide base of fast, cheap unit tests, a middle layer of integration/API tests, and a focused top layer of slower UI end-to-end tests.",
        "Піраміда радить мати широку базу швидких юніт-тестів, середній шар інтеграційних/API-тестів і невеликий набір критичних E2E-сценаріїв у UI.",
        "Martin Fowler: Practical Test Pyramid", "Посібник ISTQB",
        "https://www.istqb.org/certifications/certified-tester-foundation-level"
    },
    {
        "qa-05", InterviewDirection::Qa, "qa-artifacts",
        "Test Documentation & Bug Reporting", "Тестова документація та складання баг-репортів",
        InterviewLevel::Junior,
        "What essential fields should every clear bug report include?",
        "Які обов'язкові поля повинен містити якісний баг-репорт?",
        "Summary, environment/build version, clear steps to reproduce, actual result vs expected result, severity/priority, and supporting evidence (screenshot/logs).",
        "Заголовок, оточення/версія, чіткі кроки відтворення, фактичний та очікуваний результати, критичність/пріоритет і докази (скріншоти або логи).",
        "Bug Reporting Guide", "Посібник із баг-репортів",
        "https://www.softwaretestinghelp.com/how-to-write-good-bug-report/"
    },
    {
        "qa-06", InterviewDirection::Qa, "qa-artifacts",
        "Test Documentation & Bug Reporting", "Тестова документація та складання баг-репортів",
        InterviewLevel::Middle,
        "How do Severity and Priority differ when triaging a defect?",
        "Чим відрізняються Severity (серйозність) та Priority (пріоритет) дефекту?",
        "Severity measures the technical impact of the defect on the system, while Priority defines how urgently the business wants it fixed.",
        "Severity визначає технічний вплив помилки на систему, а Priority — терміновість її виправлення з точки зору бізнесу.",
        "Atlassian Bug Triage", "Пріоритизація дефектів",
        "https://www.atlassian.com/agile/software-development/bug-triage"
    },
    {
        "qa-07", InterviewDirection::Qa, "qa-artifacts",
        "Test Documentation & Bug Reporting", "Тестова документація та складання баг-репортів",
        InterviewLevel::Junior,
        "When is a Checklist more practical than detailed step-by-step Test Cases?",
        "Коли чекліст практичніший за детальні покрокові тест-кейси?",
        "Checklists fit fast-changing features and experienced testers who need broad coverage quickly, while formal test cases suit regulated domains or complex onboarding flows.",
        "Чеклісти зручні для швидких ітерацій і досвідченої команди, коли важлива швидкість покриття; детальні тест-кейси кращі для складних або регламентованих систем.",
        "ISTQB Documentation Guide", "Тестова документація",
        "https://www.istqb.org/certifications/certified-tester-foundation-level"
    },
    {
        "qa-08", InterviewDirection::Qa, "qa-artifacts",
        "Test Documentation & Bug Reporting", "Тестова документація та складання баг-репортів",
        InterviewLevel::Senior,
        "What is the goal of a Requirements Traceability Matrix (RTM)?",
        "Яка мета матриці трасування вимог (RTM)?",
        "An RTM maps product requirements directly to test cases and defects to verify 100% coverage and spot untested requirements before release.",
        "RTM пов'язує вимоги продукту з тест-кейсами та дефектами, щоб гарантувати повне покриття й виявити неперевірені вимоги до релізу.",
        "ISTQB Syllabus: Test Management", "Керування тестуванням ISTQB",
        "https://www.istqb.org/certifications/certified-tester-foundation-level"
    },
    {
        "qa-09", InterviewDirection::Qa, "qa-api",
        "API Testing, HTTP Protocols & Postman", "Тестування API, протокол HTTP та Postman",
        InterviewLevel::Junior,
        "What is the difference between HTTP status codes 401 Unauthorized and 403 Forbidden?",
        "У чому різниця між HTTP-кодами 401 Unauthorized та 403 Forbidden?",
        "401 means the client is not authenticated (missing or invalid credentials), whereas 403 means the client is authenticated but lacks permission for the resource.",
        "401 означає відсутність або невалідність автентифікації, а 403 — що користувач автентифікований, але не має прав доступу до ресурсу.",
        "MDN: HTTP Status Codes", "MDN: Статус-коди HTTP",
        "https://developer.mozilla.org/docs/Web/HTTP/Reference/Status"
    },
    {
        "qa-10", InterviewDirection::Qa, "qa-api",
        "API Testing, HTTP Protocols & Postman", "Тестування API, протокол HTTP та Postman",
        InterviewLevel::Middle,
        "What should you validate beyond HTTP 200 OK when testing a REST endpoint?",
        "Що потрібно перевіряти при тестуванні REST-ендпоінту окрім коду 200 OK?",
        "Verify response body schema and data types, boundary/negative inputs, authorization headers, database side effects, and response headers/latency.",
        "Слід перевірити схему й типи полів відповіді, негативні й граничні кейси, авторизацію, зміни в базі даних, заголовки та час відповіді.",
        "Postman Learning Center", "Центр навчання Postman",
        "https://learning.postman.com/docs/introduction/overview/"
    },
    {
        "qa-11", InterviewDirection::Qa, "qa-api",
        "API Testing, HTTP Protocols & Postman", "Тестування API, протокол HTTP та Postman",
        InterviewLevel::Junior,
        "How do PUT and PATCH requests differ in REST API testing?",
        "Чим запити PUT і PATCH відрізняються під час тестування REST API?",
        "PUT replaces the target resource representation completely, whereas PATCH applies a partial update to specific fields.",
        "PUT повністю замінює ресурс новим представленням, тоді як PATCH виконує часткове оновлення лише вказаних полів.",
        "MDN: HTTP Request Methods", "MDN: Методи HTTP-запитів",
        "https://developer.mozilla.org/docs/Web/HTTP/Reference/Methods"
    },
    {
        "qa-12", InterviewDirection::Qa, "qa-api",
        "API Testing, HTTP Protocols & Postman", "Тестування API, протокол HTTP та Postman",
        InterviewLevel::Senior,
        "What does contract testing catch that isolated unit tests miss?",
        "Що виявляє контрактне тестування API, чого не ловлять ізольовані юніт-тести?",
        "Contract testing detects mismatches in request/response schemas, renamed fields, or changed status codes between API providers and consumers before integration.",
        "Контрактне тестування виявляє розбіжності в схемах запитів/відповідей, перейменування полів чи зміну статус-кодів між сервісом і клієнтом.",
        "Postman Docs: Testing APIs", "Postman: Автоматизація API-тестів",
        "https://learning.postman.com/docs/writing-scripts/test-scripts/"
    },
    {
        "qa-13", InterviewDirection::Qa, "qa-automation",
        "Test Automation (Playwright, Cypress, Selenium)", "Автоматизація тестування (Playwright, Cypress, Selenium)",
        InterviewLevel::Junior,
        "Which DOM locators are the most resilient against UI styling changes?",
        "Які локатори в автотестах найбільш стійкі до змін дизайну та стилів?",
        "Dedicated test attributes (like data-testid) and accessible roles/labels (getByRole) are far more stable than brittle XPath chains or generated CSS class names.",
        "Спеціальні тестові атрибути (data-testid) та доступні ролі/мітки (getByRole) значно надійніші за крихкі довгі XPath або згенеровані CSS-класи.",
        "Playwright Docs: Locators", "Документація Playwright: Локатори",
        "https://playwright.dev/docs/locators"
    },
    {
        "qa-14", InterviewDirection::Qa, "qa-automation",
        "Test Automation (Playwright, Cypress, Selenium)", "Автоматизація тестування (Playwright, Cypress, Selenium)",
        InterviewLevel::Middle,
        "Why should automated UI tests avoid fixed sleep calls like waitForTimeout?",
        "Чому в автоматизованих UI-тестах слід уникати фіксованих пауз (sleep / waitForTimeout)?",
        "Fixed sleeps make suites unnecessarily slow when elements load quickly and still cause flaky failures when CI is slightly slower; use auto-waiting assertions instead.",
        "Жорсткі паузи сповільнюють тести, коли сторінка завантажується швидко, і все одно спричиняють нестабільність (flakiness) під навантаженням; краще використовувати явні очікування стану.",
        "Playwright Docs: Auto-waiting", "Документація Playwright: Очікування",
        "https://playwright.dev/docs/actionability"
    },
    {
        "qa-15", InterviewDirection::Qa, "qa-automation",
        "Test Automation (Playwright, Cypress, Selenium)", "Автоматизація тестування (Playwright, Cypress, Selenium)",
        InterviewLevel::Junior,
        "What is the benefit of the Page Object Model (POM) pattern in E2E suites?",
        "У чому перевага патерну Page Object Model (POM) в автотестах?",
        "POM encapsulates page selectors and UI interactions in one place, reducing duplication so a UI change only requires updating one page class instead of many tests.",
        "POM інкапсулює селектори та дії зі сторінкою в одному класі: при зміні інтерфейсу достатньо оновити один Page Object замість десятків тестів.",
        "Playwright Docs: Page Object Models", "Playwright: Page Object Model",
        "https://playwright.dev/docs/pom"
    },
    {
        "qa-16", InterviewDirection::Qa, "qa-automation",
        "Test Automation (Playwright, Cypress, Selenium)", "Автоматизація тестування (Playwright, Cypress, Selenium)",
        InterviewLevel::Senior,
        "Why should tests never depend on the execution order or state left by a previous test?",
        "Чому автотести не повинні залежати від порядку запуску чи стану, залишеного попереднім тестом?",
        "Order-dependent tests fail unpredictably when run in parallel, retried individually, or filtered; each test must prepare and isolate its own test data.",
        "Залежні тести падають при паралельному запуску, вибірковому перезапуску або зміні фільтра; кожен тест має бути ізольованим.",
        "Playwright Docs: Best Practices", "Playwright: Кращі практики",
        "https://playwright.dev/docs/best-practices"
    },
    {
        "qa-17", InterviewDirection::Qa, "qa-sql",
        "SQL Queries for QA & Database Verification", "SQL-запити та перевірка стану бази даних",
        InterviewLevel::Junior,
        "How do INNER JOIN and LEFT JOIN differ when verifying related records?",
        "Чим INNER JOIN відрізняється від LEFT JOIN під час перевірки пов'язаних записів?",
        "INNER JOIN returns only rows matching in both tables, whereas LEFT JOIN preserves all rows from the left table and fills missing right columns with NULL.",
        "INNER JOIN повертає лише рядки збігу в обох таблицях, а LEFT JOIN зберігає всі рядки лівої таблиці, підставляючи NULL за відсутності пари справа.",
        "PostgreSQL Docs: Joins", "Документація PostgreSQL: JOIN",
        "https://www.postgresql.org/docs/current/tutorial-join.html"
    },
    {
        "qa-18", InterviewDirection::Qa, "qa-sql",
        "SQL Queries for QA & Database Verification", "SQL-запити та перевірка стану бази даних",
        InterviewLevel::Middle,
        "Why can COUNT(*) and COUNT(column_name) return different numbers in SQL?",
        "Чому COUNT(*) та COUNT(column_name) можуть повертати різні значення у SQL?",
        "COUNT(*) counts every row including NULLs, whereas COUNT(column_name) counts only rows where that specific column is not NULL.",
        "COUNT(*) рахує всі рядки включно з NULL, тоді як COUNT(column_name) підраховує лише рядки, де значення цього стовпця не є NULL.",
        "PostgreSQL Docs: Aggregate Functions", "Документація PostgreSQL: Агрегатні функції",
        "https://www.postgresql.org/docs/current/functions-aggregate.html"
    },
    {
        "qa-19", InterviewDirection::Qa, "qa-sql",
        "SQL Queries for QA & Database Verification", "SQL-запити та перевірка стану бази даних",
        InterviewLevel::Junior,
        "How do you write a SQL query to find duplicate email addresses in a users table?",
        "Як за допомогою SQL знайти дублікати email у таблиці users?",
        "Group by email and filter with HAVING COUNT(*) > 1: SELECT email, COUNT(*) FROM users GROUP BY email HAVING COUNT(*) > 1.",
        "Згрупувати за email і відфільтрувати через HAVING COUNT(*) > 1: SELECT email, COUNT(*) FROM users GROUP BY email HAVING COUNT(*) > 1.",
        "PostgreSQL Docs: GROUP BY", "Документація PostgreSQL: GROUP BY",
        "https://www.postgresql.org/docs/current/queries-table-expressions.html#QUERIES-GROUP"
    },
    {
        "qa-20", InterviewDirection::Qa, "qa-sql",
        "SQL Queries for QA & Database Verification", "SQL-запити та перевірка стану бази даних",
        InterviewLevel::Senior,
        "Why is checking database state directly important alongside UI verification?",
        "Чому важливо перевіряти стан БД напряму на додачу до перевірки UI?",
        "UI caches or optimistic updates can hide persistence bugs, constraint violations, orphan records, or wrong timestamps that only direct DB verification exposes.",
        "Кеш у UI чи оптимістичні оновлення можуть приховати помилки збереження, зайві записи або невірні типи даних, які видно лише при прямій перевірці БД.",
        "PostgreSQL Docs: SQL Reference", "Документація PostgreSQL: SQL",
        "https://www.postgresql.org/docs/current/sql.html"
    },

    // =========================================================================
    // PM (20 cards across 5 Preparation topics)
    // =========================================================================
    {
        "pm-01", InterviewDirection::Pm, "pm-scrum",
        "Agile, Scrum & Kanban Frameworks", "Методології Agile, Scrum та Kanban",
        InterviewLevel::Junior,
        "What are the three official accountabilities defined in the Scrum Guide?",
        "Які три ролі (відповідальності) визначені в офіційному Scrum Guide?",
        "The Scrum Team consists of one Product Owner, one Scrum Master, and Developers — with no sub-teams or hierarchies.",
        "Scrum-команда складається з Product Owner, Scrum Master та Developers — без підкоманд та ієрархії всередині.",
        "Official Scrum Guide", "Офіційний Scrum Guide",
        "https://scrumguides.org/scrum-guide.html"
    },
    {
        "pm-02", InterviewDirection::Pm, "pm-scrum",
        "Agile, Scrum & Kanban Frameworks", "Методології Agile, Scrum та Kanban",
        InterviewLevel::Middle,
        "How does Kanban limit Work in Progress (WIP), and why?",
        "Навіщо в Kanban встановлюють WIP-ліміти (Work in Progress)?",
        "WIP limits cap how many items can sit in a workflow column at once, exposing bottlenecks early and encouraging finishing work before starting new tasks.",
        "WIP-ліміти обмежують кількість одночасних задач на етапі, щоб швидко виявляти вузькі місця й доводити розпочате до кінця замість перемикання контексту.",
        "Atlassian Agile: Kanban", "Atlassian: Посібник із Kanban",
        "https://www.atlassian.com/agile/kanban"
    },
    {
        "pm-03", InterviewDirection::Pm, "pm-scrum",
        "Agile, Scrum & Kanban Frameworks", "Методології Agile, Scrum та Kanban",
        InterviewLevel::Junior,
        "What is the difference between a Sprint Review and a Sprint Retrospective?",
        "У чому різниця між Sprint Review та Sprint Retrospective?",
        "Sprint Review inspects the product increment with stakeholders and adapts the backlog; Sprint Retrospective inspects team processes and tools to improve effectiveness.",
        "Sprint Review оцінює готовий інкремент продукту разом зі стейкхолдерами, а Sprint Retrospective аналізує процеси й взаємодію команди для покращення роботи.",
        "Official Scrum Guide: Events", "Scrum Guide: Події Scrum",
        "https://scrumguides.org/scrum-guide.html"
    },
    {
        "pm-04", InterviewDirection::Pm, "pm-scrum",
        "Agile, Scrum & Kanban Frameworks", "Методології Agile, Scrum та Kanban",
        InterviewLevel::Senior,
        "How does Definition of Ready (DoR) differ from Definition of Done (DoD)?",
        "Чим Definition of Ready (DoR) відрізняється від Definition of Done (DoD)?",
        "DoR ensures a backlog item has clear scope and dependencies before entering a Sprint, while DoD defines the shared quality criteria an Increment must meet to be releasable.",
        "DoR підтверджує готовність задачі до взяття в спринт (чіткі вимоги та критерії), а DoD визначає стандарти якості, без яких інкремент не вважається завершеним.",
        "Official Scrum Guide: Commitments", "Scrum Guide: Зобов'язання",
        "https://scrumguides.org/scrum-guide.html"
    },
    {
        "pm-05", InterviewDirection::Pm, "pm-requirements",
        "Requirements Breakdown & User Stories Definition", "Аналіз вимог, створення User Stories та критеріїв прийомки",
        InterviewLevel::Junior,
        "What is the standard structure of a User Story?",
        "Яка стандартна структура User Story?",
        "As a [user role], I want [capability/goal], so that [business or user value] — keeping focus on user outcomes rather than implementation details.",
        "Як [роль користувача], я хочу [можливість/дію], щоб [цінність/результат], що фокусує команду на користі для користувача.",
        "Agile Alliance: User Stories", "Посібник із User Stories",
        "https://www.agilealliance.org/glossary/user-stories/"
    },
    {
        "pm-06", InterviewDirection::Pm, "pm-requirements",
        "Requirements Breakdown & User Stories Definition", "Аналіз вимог, створення User Stories та критеріїв прийомки",
        InterviewLevel::Middle,
        "What do the letters in the INVEST criteria for good User Stories stand for?",
        "Що означає абревіатура INVEST для якісних User Stories?",
        "Independent, Negotiable, Valuable, Estimable, Small, and Testable.",
        "Independent (незалежна), Negotiable (обговорювана), Valuable (цінна), Estimable (оцінювана), Small (невелика) та Testable (перевірювана).",
        "Agile Alliance: INVEST", "Agile Alliance: Критерії INVEST",
        "https://www.agilealliance.org/glossary/invest/"
    },
    {
        "pm-07", InterviewDirection::Pm, "pm-requirements",
        "Requirements Breakdown & User Stories Definition", "Аналіз вимог, створення User Stories та критеріїв прийомки",
        InterviewLevel::Junior,
        "Why write explicit Acceptance Criteria before development begins?",
        "Навіщо формулювати чіткі Acceptance Criteria до початку розробки?",
        "Acceptance Criteria establish shared scope boundaries for developers, QA, and stakeholders, preventing ambiguity and mid-sprint scope creep.",
        "Критерії прийомки фіксують межі задачі для розробників, QA і замовника, усуваючи двозначності та неконтрольоване розширення скоупу.",
        "Atlassian: User Stories", "Atlassian: Критерії прийомки",
        "https://www.atlassian.com/agile/project-management/user-stories"
    },
    {
        "pm-08", InterviewDirection::Pm, "pm-requirements",
        "Requirements Breakdown & User Stories Definition", "Аналіз вимог, створення User Stories та критеріїв прийомки",
        InterviewLevel::Senior,
        "How do Functional Requirements differ from Non-Functional Requirements (NFRs)?",
        "Чим функціональні вимоги відрізняються від нефункціональних (NFR)?",
        "Functional requirements define what the system must do (features/workflows), while NFRs define how well it operates (latency, security, availability, scalability).",
        "Функціональні вимоги описують, що система робить (бізнес-логіка), а нефункціональні — як вона працює (швидкодія, безпека, надійність, масштабованість).",
        "Atlassian Agile Coach", "Посібник Atlassian Agile",
        "https://www.atlassian.com/agile"
    },
    {
        "pm-09", InterviewDirection::Pm, "pm-planning",
        "Sprint Planning, Estimation & Backlog Refinement", "Планування спринту, оцінка задач та пріоритизація беклогу",
        InterviewLevel::Junior,
        "What three factors do Story Points estimate instead of direct hours?",
        "Які три фактори оцінюють у Story Points замість годин?",
        "Story Points represent relative effort combining complexity, amount of work, and uncertainty/risk.",
        "Story Points оцінюють відносні зусилля, поєднуючи складність задачі, обсяг роботи та невизначеність/ризики.",
        "Atlassian: Agile Estimation", "Atlassian: Оцінка в Agile",
        "https://www.atlassian.com/agile/project-management/estimation"
    },
    {
        "pm-10", InterviewDirection::Pm, "pm-planning",
        "Sprint Planning, Estimation & Backlog Refinement", "Планування спринту, оцінка задач та пріоритизація беклогу",
        InterviewLevel::Middle,
        "What does MoSCoW prioritization stand for?",
        "Що означають категорії пріоритизації MoSCoW?",
        "Must have, Should have, Could have, and Won't have (this time) — helping stakeholders agree on release scope boundaries.",
        "Must have (критично), Should have (важливо), Could have (бажано) та Won't have (не в цьому релізі) — допомагає узгодити межі релізу зі стейкхолдерами.",
        "Atlassian: Prioritization", "Atlassian: Керування беклогом",
        "https://www.atlassian.com/agile/scrum/backlogs"
    },
    {
        "pm-11", InterviewDirection::Pm, "pm-planning",
        "Sprint Planning, Estimation & Backlog Refinement", "Планування спринту, оцінка задач та пріоритизація беклогу",
        InterviewLevel::Junior,
        "Why run Backlog Refinement before Sprint Planning?",
        "Навіщо проводити Backlog Refinement перед плануванням спринту?",
        "Refinement splits large epics, clarifies requirements, and estimates upcoming items ahead of time so Sprint Planning stays focused and fast.",
        "Refinement дозволяє заздалегідь декомпозувати великі задачі, уточнити деталі й оцінити обсяг, щоб планування спринту проходило швидко й продуктивно.",
        "Atlassian: Backlog Grooming", "Atlassian: Підготовка беклогу",
        "https://www.atlassian.com/agile/scrum/backlogs"
    },
    {
        "pm-12", InterviewDirection::Pm, "pm-planning",
        "Sprint Planning, Estimation & Backlog Refinement", "Планування спринту, оцінка задач та пріоритизація беклогу",
        InterviewLevel::Senior,
        "Why should you avoid comparing Story Point velocity across two different teams?",
        "Чому не можна порівнювати velocity в Story Points між двома різними командами?",
        "Story Points are calibrated internally per team as a relative scale, so comparing raw numbers across teams leads to metric gaming and inaccurate forecasts.",
        "Story Points калібруються кожною командою індивідуально як відносна шкала, тому порівняння між командами спотворює оцінки та стимулює накрутку балів.",
        "Atlassian: Velocity & Estimation", "Atlassian: Швидкість та оцінювання",
        "https://www.atlassian.com/agile/project-management/estimation"
    },
    {
        "pm-13", InterviewDirection::Pm, "pm-risk",
        "Project Risk Management & Mitigation Strategies", "Управління проектними ризиками та шляхи їх зменшення",
        InterviewLevel::Junior,
        "How does a project risk differ from a project issue?",
        "Чим проєктний ризик (risk) відрізняється від проблеми (issue)?",
        "A risk is an uncertain future event that may impact the project, whereas an issue is a problem that has already occurred and requires immediate resolution.",
        "Ризик — це ймовірна подія в майбутньому, яка може вплинути на проєкт, а проблема (issue) — це вже наявна перешкода, що вимагає реагування зараз.",
        "PMI: Risk Management", "Управління ризиками проєктів",
        "https://www.atlassian.com/agile"
    },
    {
        "pm-14", InterviewDirection::Pm, "pm-risk",
        "Project Risk Management & Mitigation Strategies", "Управління проектними ризиками та шляхи їх зменшення",
        InterviewLevel::Middle,
        "How is a qualitative Risk Score usually evaluated for prioritization?",
        "За якими двома параметрами зазвичай оцінюють пріоритет ризику?",
        "Multiply or map Probability (likelihood of occurrence) by Impact (severity on scope, schedule, cost, or quality).",
        "Ризик оцінюють поєднанням імовірності настання (Probability) та ступеня впливу (Impact) на терміни, бюджет чи якість.",
        "Atlassian Risk Management", "Аналіз ризиків у проєктах",
        "https://www.atlassian.com/agile"
    },
    {
        "pm-15", InterviewDirection::Pm, "pm-risk",
        "Project Risk Management & Mitigation Strategies", "Управління проектними ризиками та шляхи їх зменшення",
        InterviewLevel::Junior,
        "What is the difference between Risk Mitigation and a Contingency Plan?",
        "У чому різниця між пом'якшенням ризику (Mitigation) та планом реагування (Contingency Plan)?",
        "Mitigation acts proactively beforehand to lower a risk's probability or impact, while a contingency plan defines actions to execute if the risk actually happens.",
        "Mitigation — це превентивні дії заздалегідь для зменшення ймовірності чи наслідків, а Contingency Plan — заготовлений план дій на випадок, якщо ризик спрацював.",
        "Atlassian Risk Strategies", "Стратегії роботи з ризиками",
        "https://www.atlassian.com/agile"
    },
    {
        "pm-16", InterviewDirection::Pm, "pm-risk",
        "Project Risk Management & Mitigation Strategies", "Управління проектними ризиками та шляхи їх зменшення",
        InterviewLevel::Senior,
        "What is a timeboxed Technical Spike used for when managing technical uncertainty?",
        "Для чого використовують обмежений у часі Technical Spike для зниження ризиків?",
        "A Spike gives developers a short, fixed timebox to prototype or research an unknown dependency or API so the team can estimate and lower delivery risk.",
        "Technical Spike дає команді короткий фіксований відрізок часу на дослідження чи прототип невідомої технології, щоб зняти невизначеність перед оцінкою.",
        "Atlassian Agile Practices", "Гнучкі практики Atlassian",
        "https://www.atlassian.com/agile"
    },
    {
        "pm-17", InterviewDirection::Pm, "pm-metrics",
        "Agile Delivery Metrics (Velocity, Burndown, Lead Time)", "Метрики ефективності команди (Velocity, Burndown, Lead Time)",
        InterviewLevel::Junior,
        "What does a Sprint Burndown Chart show?",
        "Що відображає графік згоряння спринту (Sprint Burndown Chart)?",
        "It plots remaining work (in story points or tasks) against time over the sprint, showing whether the team is tracking toward its sprint goal.",
        "Він показує залишок роботи відносно днів спринту, допомагаючи оцінити, чи встигає команда виконати запланований обсяг до завершення спринту.",
        "Atlassian: Burndown Charts", "Atlassian: Графіки згоряння",
        "https://www.atlassian.com/agile/tutorials/burndown-charts"
    },
    {
        "pm-18", InterviewDirection::Pm, "pm-metrics",
        "Agile Delivery Metrics (Velocity, Burndown, Lead Time)", "Метрики ефективності команди (Velocity, Burndown, Lead Time)",
        InterviewLevel::Middle,
        "How do Lead Time and Cycle Time differ?",
        "Чим Lead Time відрізняється від Cycle Time?",
        "Lead Time measures total time from request creation to delivery to the customer; Cycle Time measures active work time from starting development until completion.",
        "Lead Time вимірює повний час від створення запиту до доставки користувачу, а Cycle Time — час безпосередньої роботи з моменту старту до готовності.",
        "Atlassian: Agile Metrics", "Atlassian: Метрики доставки",
        "https://www.atlassian.com/agile/project-management/metrics"
    },
    {
        "pm-19", InterviewDirection::Pm, "pm-metrics",
        "Agile Delivery Metrics (Velocity, Burndown, Lead Time)", "Метрики ефективності команди (Velocity, Burndown, Lead Time)",
        InterviewLevel::Junior,
        "When is Velocity useful for release planning?",
        "Коли метрика Velocity корисна для планування релізів?",
        "After 3–5 stable sprints, average Velocity helps forecast roughly how many sprints a prioritized backlog will take — assuming team size stays steady.",
        "Після 3–5 стабільних спринтів середня швидкість допомагає спрогнозувати, за скільки спринтів команда зможе закрити пріоритетний обсяг беклогу.",
        "Atlassian: Burndown & Velocity", "Atlassian: Швидкість команди",
        "https://www.atlassian.com/agile/tutorials/burndown-charts"
    },
    {
        "pm-20", InterviewDirection::Pm, "pm-metrics",
        "Agile Delivery Metrics (Velocity, Burndown, Lead Time)", "Метрики ефективності команди (Velocity, Burndown, Lead Time)",
        InterviewLevel::Senior,
        "What does a widening horizontal band on a Cumulative Flow Diagram (CFD) warn about?",
        "Про що сигналізує розширення смуги певного статусу на Cumulative Flow Diagram (CFD)?",
        "A widening status band indicates work piling up in that stage (for example QA or Code Review), revealing an active workflow bottleneck.",
        "Розширення смуги означає накопичення задач у відповідному статусі (наприклад, Code Review або QA), що вказує на активне вузьке місце у процесі.",
        "Atlassian: Cumulative Flow", "Atlassian: Аналіз потоку CFD",
        "https://www.atlassian.com/agile/project-management/kanban-metrics"
    },
};

} // namespace

const QVector<FlashcardItem>& allFlashcards() {
    static const QVector<FlashcardItem> cards = []() {
        QVector<FlashcardItem> out;
        out.reserve(static_cast<int>(std::size(kRawCards)));
        for (const RawCard& raw : kRawCards) {
            FlashcardItem item;
            item.id = QString::fromLatin1(raw.id);
            item.direction = enumToString(raw.direction);
            item.topicId = QString::fromLatin1(raw.topicId);
            item.topicTitleEn = QString::fromUtf8(raw.topicTitleEn);
            item.topicTitleUk = QString::fromUtf8(raw.topicTitleUk);
            item.level = enumToString(raw.level);
            item.questionEn = QString::fromUtf8(raw.questionEn);
            item.questionUk = QString::fromUtf8(raw.questionUk);
            item.answerEn = QString::fromUtf8(raw.answerEn);
            item.answerUk = QString::fromUtf8(raw.answerUk);
            item.resourceTitleEn = QString::fromUtf8(raw.resourceTitleEn);
            item.resourceTitleUk = QString::fromUtf8(raw.resourceTitleUk);
            item.resourceUrl = QString::fromLatin1(raw.resourceUrl);
            out.append(std::move(item));
        }
        return out;
    }();
    return cards;
}

} // namespace devdialogue::services::training_bank
