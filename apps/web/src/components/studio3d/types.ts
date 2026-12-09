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
    title: 'Готуйся до реальної IT-співбесіди вдома',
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
    label: 'Автори',
    hoverLabel: 'Автори',
    title: 'Команда розробників',
    description:
      'Dev Dialogue створено командою студентів Вінницького національного технічного університету (ІПЗ ФІТКІ).',
    cameraPos: [-0.12, 2.04, 1.05],
    cameraTarget: [-0.12, 2.04, -2.31],
    mobileCameraPos: [-0.12, 2.02, 1.25],
    mobileCameraTarget: [-0.12, 1.98, -2.31],
    fov: 34,
    mobileFov: 48,
    avatarClip: 'Idle_Realistic',
  },
  {
    id: 'authors',
    label: 'Звʼязок',
    hoverLabel: 'Звʼязок',
    title: 'Зворотний звʼязок і підтримка',
    description:
      'Якщо знайшли помилку, маєте ідею або хочете долучитися до розвитку проєкту — напишіть нам через GitHub.',
    team: [
      {
        name: 'Команда розробників',
        role: 'ВНТУ ІПЗ ФІТКІ · Desktop (Qt 6), Backend (.NET 9), 3D',
        contactLabel: 'GitHub профіль',
        contactHref: 'https://github.com/iberikofer',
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
        question: 'Чи працює програма без інтернету та API-ключів?',
        answer:
          'Так. Після встановлення ви обираєте один із 3 рівнів локальних моделей Ollama прямо у вкладці «Профіль → Модель» — від легкої (~1 GB для слабких ПК) до максимальної (~5.5 GB). Кнопка «Визначити модель» підкаже оптимальний варіант під ваш ПК.',
      },
      {
        question: 'Чому Windows SmartScreen може показати попередження?',
        answer:
          'Open-source студентські збірки не підписуються платним сертифікатом. Натисніть «Докладніше» → «Виконати в будь-якому разі», або перевірте код збірки в GitHub Actions.',
      },
      {
        question: 'Де зберігається історія моїх співбесід і чи зникає вона при оновленні?',
        answer:
          'Усі дані, історія співбесід, досягнення й профіль зберігаються локально в зашифрованій базі SQLite (SQLCipher AES-256) у %LocalAppData%\\DevDialogue\\data — вони повністю зберігаються під час автооновлень.',
      },
      {
        question: 'Чи проєкт безкоштовний?',
        answer:
          'Повністю безкоштовний і з відкритим кодом на GitHub — без підписок і платних API-ключів.',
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
