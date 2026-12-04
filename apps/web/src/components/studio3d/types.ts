export type StudioIntentId =
  | 'overview'
  | 'interview'
  | 'install'
  | 'authors'
  | 'faq';

export interface StudioFaqItem {
  question: string;
  answer: string;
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
    id: 'interview',
    label: 'Можливості',
    hoverLabel: 'Можливості',
    title: 'Інтерактивний 3D-інтервʼюер голосом або текстом',
    description:
      'Відчуй формат реального відеодзвінка ще до першого інтервʼю в компанії. Спілкуйся з Владиславом українською або англійською та отримуй детальний розбір відповідей.',
    bullets: [
      '5 напрямків: Frontend, Backend, DevOps, QA та PM (Trainee / Junior / Middle)',
      'Офлайн AI-рушій одразу після запуску або підключення Groq / OpenRouter',
      'Миттєвий scorecard із балами, сильними сторонами та планом навчання',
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
      'Нативний клієнт на C++20 і Qt 6 вже містить усі бібліотеки, розпізнавання голосу та 3D-аватара. Оберіть версію релізу нижче та запустіть інсталятор.',
    cameraPos: [-0.42, 1.13, -0.74],
    cameraTarget: [0.02, 0.87, -1.56],
    mobileCameraPos: [-0.08, 1.14, -0.68],
    mobileCameraTarget: [0.28, 0.72, -1.58],
    fov: 30,
    mobileFov: 44,
    avatarClip: 'Phrase_GoodJob',
  },
  {
    id: 'authors',
    label: 'Звʼязок та автори',
    hoverLabel: 'Звʼязок та автори',
    title: 'Про команду та зворотний звʼязок',
    description:
      'Dev Dialogue створено командою студентів Вінницького національного технічного університету (ІПЗ ФІТКІ). Якщо знайшли помилку або хочете запропонувати ідею — напишіть нам напряму.',
    team: [
      {
        name: 'Звʼязатися з авторами',
        role: 'Команда ВНТУ ІПЗ ФІТКІ · Desktop, Backend, 3D',
        contactLabel: 'Написати команді',
        contactHref: 'https://github.com/iberikofer',
      },
      {
        name: 'Повідомити про помилку',
        role: 'Збої інсталятора, мікрофона, AI або інтерфейсу',
        contactLabel: 'Повідомити про баг',
        contactHref: 'https://github.com/iberikofer/dev-dialogue/issues/new',
      },
      {
        name: 'Запропонувати покращення',
        role: 'Нові треки співбесід, запитання та функції',
        contactLabel: 'Поділитися ідеєю',
        contactHref: 'https://github.com/iberikofer/dev-dialogue/issues',
      },
    ],
    primaryAction: {
      label: 'Повідомити про помилку',
      href: 'https://github.com/iberikofer/dev-dialogue/issues/new',
      external: true,
    },
    secondaryAction: {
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
      'Усе, що варто знати про офлайн-роботу, приватність даних і запуск інсталятора на Windows.',
    faq: [
      {
        question: 'Чи працює програма без інтернету та API-ключів?',
        answer:
          'Так. Вбудований локальний рушій дозволяє тренуватися офлайн одразу після встановлення. Хмарні моделі Groq чи OpenRouter підключаються за бажанням.',
      },
      {
        question: 'Чому Windows SmartScreen може показати попередження?',
        answer:
          'Open-source студентські збірки не підписуються платним сертифікатом. Натисніть «Докладніше» → «Виконати в будь-якому разі», або перевірте код збірки в GitHub Actions.',
      },
      {
        question: 'Де зберігається історія моїх співбесід?',
        answer:
          'Локально на вашому компʼютері у зашифрованій базі даних SQLite (SQLCipher AES-256), без передачі третім сторонам.',
      },
      {
        question: 'Чи проєкт безкоштовний?',
        answer:
          'Повністю безкоштовний і з відкритим кодом на GitHub — для студентів і початківців в IT.',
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
