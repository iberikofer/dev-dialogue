export type StudioIntentId =
  | 'overview'
  | 'features'
  | 'install'
  | 'team'
  | 'authors'
  | 'faq';

export interface StudioFaqItem {
  question: string;
  answer: string;
}

export interface StudioFeatureItem {
  id:
    | 'interview'
    | 'preparation'
    | 'training'
    | 'study_plan'
    | 'daily'
    | 'achievements'
    | 'library'
    | 'model';
  title: string;
  badge?: string;
  description: string;
}

export interface StudioTeamMember {
  name: string;
  role: string;
  contactLabel: string;
  contactHref: string;
}

export interface StudioIntent {
  id: StudioIntentId;
  label: string;
  hoverLabel: string;
  title: string;
  description: string;
  bullets?: string[];
  features?: StudioFeatureItem[];
  steps?: Array<{ title: string; detail: string }>;
  faq?: StudioFaqItem[];
  team?: StudioTeamMember[];
  primaryAction?: {
    label: string;
    href?: string;
    navigateToIntent?: StudioIntentId;
    external?: boolean;
    isDownload?: boolean;
  };
  secondaryAction?: { label: string; href: string; external?: boolean };
  cameraPos: [number, number, number];
  cameraTarget: [number, number, number];
  /** Mobile portrait framing: places hero 3D object cleanly in upper half above bottom copy */
  mobileCameraPos: [number, number, number];
  mobileCameraTarget: [number, number, number];
  fov: number;
  mobileFov: number;
  avatarClip: string;
}

export const STUDIO_INTENTS: StudioIntent[] = [
  {
    id: 'overview',
    label: 'Про проєкт',
    hoverLabel: 'Про проєкт',
    title: 'Готуйся до реальної\nIT-співбесіди вдома',
    description:
      'Dev Dialogue — безкоштовна настільна програма для Windows із живим 3D AI-інтервʼюером. Тренуйся проходити технічні й поведінкові інтервʼю у спокійному ритмі — без поспіху, стресу та платних підписок.',
    primaryAction: {
      label: 'Завантажити для Windows',
      navigateToIntent: 'install',
      isDownload: true,
    },
    secondaryAction: {
      label: 'GitHub репозиторій',
      href: 'https://github.com/iberikofer/dev-dialogue',
      external: true,
    },
    cameraPos: [3.25, 2.52, 4.35],
    cameraTarget: [-1.05, 1.02, -0.55],
    mobileCameraPos: [2.85, 2.55, 4.7],
    mobileCameraTarget: [-0.45, 0.55, -0.75],
    fov: 37,
    mobileFov: 52,
    avatarClip: 'Idle_Realistic',
  },
  {
    id: 'features',
    label: 'Можливості',
    hoverLabel: 'Можливості',
    title: 'Усі вкладки програми в одному просторі',
    description:
      'Оберіть будь-який розділ нижче — екран монітора в 3D-кімнаті покаже, як він виглядає в застосунку.',
    features: [
      {
        id: 'interview',
        title: 'Нова співбесіда · 3D AI-інтервʼюер',
        badge: '3D',
        description:
          'Живий відеодзвінок із Владиславом українською або англійською за 5 напрямками (Frontend, Backend, DevOps, QA, PM) та рівнями Junior / Middle / Senior. Оцінка за 4 критеріями й детальний PDF-звіт.',
      },
      {
        id: 'preparation',
        title: 'Підготовка',
        description:
          'Аналіз ваших навичок і досвіду формує персональну карту прогалин та пріоритетних тем. В Адаптивному режимі автоматично використовує ваш AI-профіль.',
      },
      {
        id: 'training',
        title: 'Тренування',
        description:
          'Офлайн-колоди флешкарток по напрямках і рівнях Junior / Middle / Senior із миттєвим переглядом еталонних відповідей і відстеженням прогресу.',
      },
      {
        id: 'study_plan',
        title: 'План навчання',
        description:
          'Персональний чекліст тем із пріоритетами та посиланнями на документацію, який зберігається локально між сесіями й оновленнями.',
      },
      {
        id: 'daily',
        title: 'Щоденний квіз',
        badge: 'AI',
        description:
          'Щоденна серія (streak) із перевіркою відповідей локальною моделлю: середній бал і клікабельні міні-репорти з еталоном та коментарем AI на кожне питання.',
      },
      {
        id: 'achievements',
        title: 'Досягнення та Holo-картки',
        badge: 'Holo',
        description:
          '14 нагород за співбесіди, практику, квізи й план навчання з колекційними голографічними картками у стилі Pokémon та вітриною в Профілі.',
      },
      {
        id: 'library',
        title: 'Бібліотека',
        description:
          'Структурована база технічних тем, статей і документації з пошуком, закладками та власними нотатками.',
      },
      {
        id: 'model',
        title: 'Профіль, Модель і Адаптивний режим',
        badge: 'Offline',
        description:
          '3 рівні локальних моделей Ollama (від ~1 GB для слабких ПК до ~5.5 GB для максимальної якості) з автопідбором під залізо ПК, AI-профіль кандидата та Адаптивний режим.',
      },
    ],
    cameraPos: [-0.92, 1.22, -0.42],
    cameraTarget: [-0.96, 1.13, -1.96],
    mobileCameraPos: [-0.56, 1.18, -0.35],
    mobileCameraTarget: [-0.6, 0.88, -1.96],
    fov: 34,
    mobileFov: 48,
    avatarClip: 'Talk',
  },
  {
    id: 'install',
    label: 'Завантажити',
    hoverLabel: 'Завантажити',
    title: 'Оберіть версію та встановіть',
    description:
      'Легкий нативний інсталятор на C++20 і Qt 6 швидко встановлює застосунок із 3D-аватаром. Локальну AI-модель (Lite / Balanced / Pro) ви обираєте та завантажуєте в 1 клік прямо всередині програми з автопідбором під ваш ПК.',
    cameraPos: [-0.42, 1.13, -0.74],
    cameraTarget: [0.02, 0.87, -1.56],
    mobileCameraPos: [-0.08, 1.14, -0.68],
    mobileCameraTarget: [0.28, 0.72, -1.58],
    fov: 30,
    mobileFov: 44,
    avatarClip: 'Phrase_GoodJob',
  },
  {
    id: 'team',
    label: 'Розробники',
    hoverLabel: 'Розробники',
    title: 'Команда розробників',
    description:
      'Dev Dialogue створено командою студентів Вінницького національного технічного університету (ІПЗ ФІТКІ).',
    primaryAction: {
      label: 'Детальніше про команду',
      href: 'https://github.com/iberikofer/dev-dialogue/blob/main/docs/DEVELOPERS_TEAM.md',
      external: true,
    },
    cameraPos: [-0.12, 2.04, 0.42],
    cameraTarget: [-0.12, 2.04, -2.31],
    mobileCameraPos: [-0.12, 2.02, 0.68],
    mobileCameraTarget: [-0.12, 1.98, -2.31],
    fov: 28,
    mobileFov: 42,
    avatarClip: 'Idle_Realistic',
  },
  {
    id: 'authors',
    label: 'Звʼязок',
    hoverLabel: 'Звʼязок',
    title: 'Спільнота та вихідний код',
    description:
      'Якщо знайшли помилку, маєте ідею, хочете подивитися код або долучитися до розвитку проєкту — відкрийте наш GitHub.',
    team: [
      {
        name: 'Публічний репозиторій проєкту',
        role: 'Qt 6 Desktop · .NET 9 API · Next.js · 3D',
        contactLabel: 'GitHub репо',
        contactHref: 'https://github.com/iberikofer/dev-dialogue',
      },
      {
        name: 'Повідомити про помилку',
        role: 'Збої інсталятора, локальної моделі, мікрофона чи інтерфейсу',
        contactLabel: 'Створити issue',
        contactHref: 'https://github.com/iberikofer/dev-dialogue/issues/new',
      },
      {
        name: 'Запропонувати покращення',
        role: 'Нові треки співбесід, запитання та функції',
        contactLabel: 'Обговорення ідей',
        contactHref: 'https://github.com/iberikofer/dev-dialogue/issues',
      },
    ],
    primaryAction: {
      label: 'Код проєкту на GitHub',
      href: 'https://github.com/iberikofer/dev-dialogue',
      external: true,
    },
    cameraPos: [1.14, 1.18, -0.84],
    cameraTarget: [1.46, 1.04, -2.14],
    mobileCameraPos: [1.54, 1.18, -0.82],
    mobileCameraTarget: [1.72, 0.82, -2.12],
    fov: 32,
    mobileFov: 46,
    avatarClip: 'Phrase_Hello',
  },
  {
    id: 'faq',
    label: 'Часті питання',
    hoverLabel: 'Часті питання',
    title: 'Часті питання перед стартом',
    description:
      'Усе, що варто знати про офлайн-моделі, вимоги до ПК, приватність даних і запуск інсталятора на Windows.',
    faq: [
      {
        question: 'Чим програма відрізняється від звичайного чату з ChatGPT?',
        answer:
          'Тут ви проходите повноцінну симуляцію співбесіди з 3D-інтервʼюером, таймінгом, голосовим введенням, оцінкою за 4 критеріями, фінальним PDF-звітом і персональним планом, що саме варто підтягнути.',
      },
      {
        question: 'Чи потрібно мати вебкамеру та мікрофон, щоб користуватися програмою?',
        answer:
          'Ні. Голос і камера роблять тренування максимально наближеним до реального дзвінка, але ви будь-коли можете відповідати текстом у чаті й проходити інтервʼю без камери.',
      },
      {
        question: 'У мене слабкий ноутбук — чи потягне він локальну AI-модель і 3D-сцену?',
        answer:
          'Так. Ви можете обрати легшу локальну конфігурацію, підключити зовнішній API-ключ для нульового навантаження на ПК або перевірити навантаження в реальному часі через вбудований монітор (Shift+Alt+X).',
      },
      {
        question: 'Чи потрібен інтернет після встановлення?',
        answer:
          'Для офлайн-режиму з локальною моделлю, флешкарток, плану навчання, бібліотеки та збереження прогресу інтернет не потрібен. Він знадобиться лише для початкового завантаження моделі, автооновлень або хмарних API.',
      },
      {
        question: 'Чи побачить хтось моє відео з камери або записи голосу?',
        answer:
          'Ні. Камера та мікрофон обробляються локально на вашому компʼютері — програма не записує й не відправляє відеопотік стороннім сервісам.',
      },
      {
        question: 'Якою мовою можна проходити співбесіду?',
        answer:
          'Доступні українська та англійська мови — і для інтерфейсу, і для самої співбесіди, щоб ви могли потренуватися перед міжнародними вакансіями.',
      },
      {
        question: 'Я не знаю свого точного рівня (Junior чи Middle) — з чого почати?',
        answer:
          'Пройдіть одну коротку співбесіду на базовому рівні або зазирніть у розділ «Підготовка» — програма підсвітить слабкі теми й підкаже, на чому зосередитися далі.',
      },
      {
        question: 'Що робити, якщо під час відповіді я забув термін або розгубився?',
        answer:
          'Відповідайте своїми словами, як на реальній співбесіді. AI-інтервʼюер оцінить хід думок і в детальному розборі покаже, яких саме термінів чи деталей не вистачило.',
      },
      {
        question: 'Чи можна перервати співбесіду посередині та повернутися пізніше?',
        answer:
          'Так, ваш прогрес не згорить — незавершену сесію можна поставити на паузу або завершити достроково й переглянути проміжний розбір.',
      },
      {
        question: 'Скільки місця на диску займає програма разом із локальною моделлю?',
        answer:
          'Сам застосунок займає кілька сотень мегабайтів, а локальні моделі для офлайн-роботи зазвичай потребують додатково від ~1.5 до ~5 GB вільного місця.',
      },
      {
        question: 'Що робити, якщо мікрофон не розпізнає голос або працює з шумом?',
        answer:
          'Відкрийте налаштування пристроїв перед стартом співбесіди, оберіть потрібний мікрофон і перевірте рівень сигналу. Якщо в кімнаті шумно, завжди можна переключитися на текстовий ввід.',
      },
      {
        question: 'Як саме формується підсумковий бал після співбесіди?',
        answer:
          'Кожна відповідь оцінюється за 4 критеріями (точність, повнота, термінологія, чіткість), а якщо увімкнена камера — додається 15% оцінки за невербальну подачу.',
      },
      {
        question: 'Навіщо потрібні щоденні квізи, якщо є повноцінні співбесіди?',
        answer:
          'Повна співбесіда займає 15–30 хвилин, а щоденний квіз — це швидка 2-хвилинна розминка, яка допомагає тримати технічні знання в тонусі щодня.',
      },
      {
        question: 'Чи можна зберегти результати співбесіди, щоб показати ментору?',
        answer:
          'Так. Усі результати зберігаються в історії та аналітиці, а будь-який звіт можна експортувати у зручний PDF-файл в один клік.',
      },
      {
        question: 'Чи зникнуть мої досягнення, нотатки й історія після оновлення програми?',
        answer:
          'Ні. Усі дані зберігаються локально окремо від файлів програми, тому оновлення до нової версії не затирає ваш профіль і прогрес.',
      },
      {
        question: 'Чому Windows SmartScreen попереджає про невідомого видавця?',
        answer:
          'Бо це відкритий студентський проєкт без платного сертифіката підпису коду. Натисніть «Докладніше» → «Виконати в будь-якому разі», або перевірте збірку у відкритому репозиторії на GitHub.',
      },
      {
        question: 'Чи можу я використовувати власний API-ключ замість локальної моделі?',
        answer:
          'Так, якщо ви хочете швидші або потужніші відповіді без навантаження на процесор чи відеокарту ноутбука, у налаштуваннях можна підключити сумісний API-ключ.',
      },
      {
        question: 'Чи підходить програма, якщо я готуюся не до програмування, а до QA або PM?',
        answer:
          'Так. Крім Frontend і Backend, у програмі є окремі напрямки для QA, DevOps та Project Management зі специфічними питаннями й сценаріями.',
      },
      {
        question: 'Де подивитися, що нового зʼявилося в останньому оновленні?',
        answer:
          'Усі зміни, виправлення та нові версії публікуються на сторінці Releases у нашому GitHub-репозиторії.',
      },
      {
        question: 'Знайшов баг або хочу запропонувати нове питання — куди писати?',
        answer:
          'Створіть Issue у публічному репозиторії проєкту на GitHub або напишіть безпосередньо команді розробників через контакти в розділі «Розробники».',
      },
    ],
    cameraPos: [-0.74, 1.18, 2.08],
    cameraTarget: [-1.72, 0.52, 1.15],
    mobileCameraPos: [-0.95, 1.24, 2.02],
    mobileCameraTarget: [-1.44, 0.25, 1.22],
    fov: 30,
    mobileFov: 44,
    avatarClip: 'Smile',
  },
];
