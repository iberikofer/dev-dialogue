import { StudioIntent, StudioIntentId } from './types';

export type StudioLocale = 'uk' | 'en';

export interface StudioUiCopy {
  loading: string;
  loadingFirstVisit: string;
  loadingReturnVisit: string;
  loadingStages: {
    ibl: string;
    textures: string;
    room: string;
    shaders: string;
    ready: string;
  };
  canvasAria: string;
  navAria: string;
  releaseVersion: string;
  loadingVersions: string;
  latest: string;
  downloadStartedPrefix: string;
  downloadStartedSuffix: string;
  previousVersions: string;
  dateLocale: string;
  lightsHintTitle: string;
  lightsHintBody: string;
  lightsHintTurnOn: string;
  returnTopHint: string;
  phoneHintTitle: string;
  phoneHintBody: string;
  phoneFormHeading: string;
  phoneFormName: string;
  phoneFormEmail: string;
  phoneFormSubject: string;
  phoneFormSubjectOpt: string;
  phoneFormMessage: string;
  phoneFormSubmit: string;
  phoneFormSending: string;
  phoneFormSent: string;
  phoneFormError: string;
  phoneFormExitHint: string;
}

export const STUDIO_UI_COPY: Record<StudioLocale, StudioUiCopy> = {
  uk: {
    loading: 'Завантаження...',
    loadingFirstVisit:
      'Зачекайте, будь ласка — триває завантаження 3D-ресурсів. Наш сайт-презентація містить інтерактивні 3D-елементи, тому перше завантаження може тривати трохи довше. Очікування будуть варті того.',
    loadingReturnVisit: 'Зачекайте, будь ласка — завантажуємо потрібні ресурси.',
    loadingStages: {
      ibl: 'Налаштування освітлення...',
      textures: 'Генерація текстур та матеріалів...',
      room: 'Побудова 3D-інтерʼєру...',
      shaders: 'Компіляція шейдерів...',
      ready: 'Готово!',
    },
    canvasAria: 'Інтерактивна 3D-квартира Dev Dialogue',
    navAria: 'Навігація по 3D-кімнаті',
    releaseVersion: 'Актуальна версія',
    loadingVersions: 'Отримуємо останню версію...',
    latest: 'Остання',
    downloadStartedPrefix: 'Завантаження',
    downloadStartedSuffix: 'розпочато',
    previousVersions: 'Подивитись попередні версії',
    dateLocale: 'uk-UA',
    lightsHintTitle: 'Еко-режим освітлення',
    lightsHintBody:
      'За замовчуванням кімната увімкнена в режимі економії FPS — світло й частинки активуються лише для вибраної зони. Перемикач на стіні вмикає повне освітлення та ефекти.',
    lightsHintTurnOn: 'Увімкнути світло',
    returnTopHint: 'Натисніть ↑ або Esc, щоб повернутися на початок',
    phoneHintTitle: 'Напишіть розробникам',
    phoneHintBody: 'Натисніть на смартфон, щоб відкрити форму зворотного звʼязку й надіслати нам повідомлення.',
    phoneFormHeading: 'ЗВʼЯЗОК З НАМИ!',
    phoneFormName: 'Імʼя',
    phoneFormEmail: 'Email',
    phoneFormSubject: 'Тема',
    phoneFormSubjectOpt: 'Необовʼязково',
    phoneFormMessage: 'Повідомлення',
    phoneFormSubmit: 'Надіслати',
    phoneFormSending: 'Надсилаємо...',
    phoneFormSent: 'Повідомлення надіслано',
    phoneFormError: 'Щось пішло не так — повідомлення не надіслано. Звʼяжіться за контактами в розділі «Розробники».',
    phoneFormExitHint: 'Esc або клік поза телефоном, щоб закрити',
  },
  en: {
    loading: 'Loading...',
    loadingFirstVisit:
      'Please wait — loading 3D resources. Our showcase features interactive 3D elements, so the first load may take a little longer. It will be worth the wait.',
    loadingReturnVisit: 'Please wait — loading required resources.',
    loadingStages: {
      ibl: 'Preparing studio lighting...',
      textures: 'Generating textures & materials...',
      room: 'Building 3D interior...',
      shaders: 'Compiling shaders...',
      ready: 'Ready!',
    },
    canvasAria: 'Interactive 3D Dev Dialogue studio',
    navAria: '3D room navigation',
    releaseVersion: 'Latest release',
    loadingVersions: 'Fetching latest release...',
    latest: 'Latest',
    downloadStartedPrefix: 'Download of',
    downloadStartedSuffix: 'started',
    previousVersions: 'View previous versions',
    dateLocale: 'en-US',
    lightsHintTitle: 'Eco Lighting Mode',
    lightsHintBody:
      'The room starts in performance-friendly mode — lights and particles focus on the active zone only. Use the wall switch anytime for full lighting and effects.',
    lightsHintTurnOn: 'Turn lights on',
    returnTopHint: 'Press ↑ or Esc to return to the top',
    phoneHintTitle: 'Contact the developers',
    phoneHintBody: 'Click the smartphone to open the contact form and send us a message directly.',
    phoneFormHeading: 'CONTACT US!',
    phoneFormName: 'Name',
    phoneFormEmail: 'Email',
    phoneFormSubject: 'Subject',
    phoneFormSubjectOpt: 'Optional',
    phoneFormMessage: 'Message',
    phoneFormSubmit: 'Submit',
    phoneFormSending: 'Sending...',
    phoneFormSent: 'Message sent',
    phoneFormError: 'Something went wrong — message not sent. Please reach out via the Developers section contacts.',
    phoneFormExitHint: 'Press Esc or click outside to close',
  },
};

type LocalizedIntentPatch = Partial<
  Pick<StudioIntent, 'label' | 'hoverLabel' | 'title' | 'description' | 'features' | 'team' | 'faq'>
> & {
  primaryActionLabel?: string;
  secondaryActionLabel?: string;
};

const EN_INTENTS: Record<StudioIntentId, LocalizedIntentPatch> = {
  overview: {
    label: 'About',
    hoverLabel: 'About',
    title: 'Prepare for real IT interviews at home',
    description:
      'Dev Dialogue is a free Windows desktop app with a live 3D AI interviewer. Practice technical and behavioral interviews at your own pace — no rush, no stress, and no paid subscriptions.',
    primaryActionLabel: 'Download for Windows',
    secondaryActionLabel: 'GitHub Repository',
  },
  features: {
    label: 'Features',
    hoverLabel: 'Features',
    title: 'Every app module in one workspace',
    description:
      'Pick any section below — the 3D studio monitor previews how it works inside the desktop app.',
    features: [
      {
        id: 'interview',
        title: 'New Interview · 3D AI Interviewer',
        badge: '3D',
        description:
          'Live video call with Vladyslav in Ukrainian or English across 5 tracks (Frontend, Backend, DevOps, QA, PM) and Junior / Middle / Senior levels. Scored on 4 criteria with a detailed PDF report.',
      },
      {
        id: 'preparation',
        title: 'Preparation',
        description:
          'Analyzes your skills and experience to build a personal map of knowledge gaps and priority topics. In Adaptive Mode it automatically uses your AI profile.',
      },
      {
        id: 'training',
        title: 'Training',
        description:
          'Offline flashcard decks by track and Junior / Middle / Senior level with instant reference answers and progress tracking.',
      },
      {
        id: 'study_plan',
        title: 'Study Plan',
        description:
          'A personal topic checklist with priorities and documentation links, saved locally across sessions and app updates.',
      },
      {
        id: 'daily',
        title: 'Daily Quiz',
        badge: 'AI',
        description:
          'Daily streak checked by the local model: average score and clickable mini-reports with reference answers and AI feedback for every question.',
      },
      {
        id: 'achievements',
        title: 'Achievements & Holo Cards',
        badge: 'Holo',
        description:
          '14 awards for interviews, practice, quizzes, and study plans with collectible Pokémon-style holographic cards showcased in your Profile.',
      },
      {
        id: 'library',
        title: 'Library',
        description:
          'Structured knowledge base of technical topics, articles, and documentation with search, bookmarks, and personal notes.',
      },
      {
        id: 'model',
        title: 'Profile, Model & Adaptive Mode',
        badge: 'Offline',
        description:
          '3 tiers of local Ollama models (from ~1 GB for low-end PCs up to ~5.5 GB for top quality) with automatic hardware detection, candidate AI profile, and Adaptive Mode.',
      },
    ],
  },
  install: {
    label: 'Download',
    hoverLabel: 'Download',
    title: 'Choose a version and install',
    description:
      'A lightweight native C++20 and Qt 6 installer sets up the app with the 3D avatar in seconds. Pick and download a local AI model (Lite / Balanced / Pro) in 1 click inside the app with automatic hardware matching.',
  },
  team: {
    label: 'Developers',
    hoverLabel: 'Developers',
    title: 'Development Team',
    description:
      'Dev Dialogue is built by students of Vinnytsia National Technical University (IPZ FITKI).',
    primaryActionLabel: 'More about the team',
  },
  authors: {
    label: 'Contact',
    hoverLabel: 'Contact',
    title: 'Open Source & Feedback',
    description:
      'Found a bug, have an idea, want to explore the code, or want to contribute? Reach out to us on GitHub.',
    team: [
      {
        name: 'Public Project Repository',
        role: 'Qt 6 Desktop · .NET 9 API · Next.js · 3D',
        contactLabel: 'GitHub repo',
        contactHref: 'https://github.com/iberikofer/dev-dialogue',
      },
      {
        name: 'Report a Bug',
        role: 'Installer, local model, microphone, or UI issues',
        contactLabel: 'Create issue',
        contactHref: 'https://github.com/iberikofer/dev-dialogue/issues/new',
      },
      {
        name: 'Suggest an Improvement',
        role: 'New interview tracks, questions, and features',
        contactLabel: 'Discuss ideas',
        contactHref: 'https://github.com/iberikofer/dev-dialogue/issues',
      },
    ],
    primaryActionLabel: 'Project Code on GitHub',
  },
  faq: {
    label: 'FAQ',
    hoverLabel: 'FAQ',
    title: 'Frequently asked questions',
    description:
      'Everything you need to know about offline models, PC requirements, data privacy, and running the Windows installer.',
    faq: [
      {
        question: 'How is this different from just chatting with ChatGPT?',
        answer:
          'You get a full interview simulation with a 3D interviewer, pacing, voice input, 4-criteria scoring, a final PDF report, and a personal study plan.',
      },
      {
        question: 'Do I need a webcam and microphone to use the app?',
        answer:
          'No. Voice and camera make practice feel like a real call, but you can type your answers in chat and run interviews without a camera anytime.',
      },
      {
        question: 'Will a modest laptop handle the local AI model and 3D scene?',
        answer:
          'Yes. You can pick a lighter local setup, connect an external API key for zero local load, or monitor CPU/RAM live with Shift+Alt+X.',
      },
      {
        question: 'Do I need internet after installation?',
        answer:
          'Offline mode with a local model, flashcards, study plan, library, and progress tracking works without internet. You only need it for initial model download, updates, or cloud APIs.',
      },
      {
        question: 'Does anyone see my camera video or voice recordings?',
        answer:
          'No. Camera and microphone are processed locally on your PC — nothing is recorded or sent to third-party servers.',
      },
      {
        question: 'Which languages are supported for interviews?',
        answer:
          'Both Ukrainian and English are supported for the interface and the interview itself.',
      },
      {
        question: 'I am not sure whether I am Junior or Middle — where should I start?',
        answer:
          'Try one short baseline interview or open the Preparation tab — the app highlights weak topics and suggests what to focus on next.',
      },
      {
        question: 'What if I forget a term or freeze during an answer?',
        answer:
          'Explain it in your own words just like on a real interview. The AI evaluates your reasoning and shows missing terms in the breakdown.',
      },
      {
        question: 'Can I pause an interview mid-way and resume later?',
        answer:
          'Yes, your progress is saved — you can pause or finish early and still review the interim breakdown.',
      },
      {
        question: 'How much disk space does the app take with a local model?',
        answer:
          'The app itself takes a few hundred MB, and local offline models typically need an extra ~1.5 to ~5 GB of free space.',
      },
      {
        question: 'What if my microphone is noisy or not picking up speech?',
        answer:
          'Open Device Settings before starting, pick the right mic, and check input levels — or switch to text input anytime.',
      },
      {
        question: 'How is the final interview score calculated?',
        answer:
          'Each answer is scored on 4 criteria (Accuracy, Completeness, Terminology, Clarity), plus 15% for non-verbal delivery when the camera is enabled.',
      },
      {
        question: 'Why use Daily Quizzes when full interviews exist?',
        answer:
          'A full interview takes 15–30 minutes, while the Daily Quiz is a quick 2-minute warmup to keep your skills sharp.',
      },
      {
        question: 'Can I export interview results to share with a mentor?',
        answer:
          'Yes. Every session is saved in History & Analytics and can be exported to a clean PDF report in one click.',
      },
      {
        question: 'Will my achievements, notes, and history survive app updates?',
        answer:
          'Yes. All user data is stored locally separate from app binaries, so updates never overwrite your profile.',
      },
      {
        question: 'Why might Windows SmartScreen show a warning?',
        answer:
          'It is an open-source student project without a paid code-signing certificate. Click "More info" → "Run anyway", or inspect the build on GitHub.',
      },
      {
        question: 'Can I use my own API key instead of a local model?',
        answer:
          'Yes, you can connect a compatible API key in settings for faster responses with zero local hardware load.',
      },
      {
        question: 'Is the app useful for QA or PM roles, not just coding?',
        answer:
          'Yes. Alongside Frontend and Backend, there are dedicated tracks for QA, DevOps, and Project Management.',
      },
      {
        question: 'Where can I see what changed in the latest update?',
        answer:
          'All changelogs and releases are published on the GitHub Releases page.',
      },
      {
        question: 'I found a bug or want to suggest a question — where do I write?',
        answer:
          'Open an Issue on the public GitHub repository or reach out directly via the contacts in the Developers section.',
      },
    ],
  },
};

export function getLocalizedIntent(intent: StudioIntent, locale: StudioLocale): StudioIntent {
  if (locale === 'uk') return intent;
  const patch = EN_INTENTS[intent.id];
  return {
    ...intent,
    label: patch.label ?? intent.label,
    hoverLabel: patch.hoverLabel ?? intent.hoverLabel,
    title: patch.title ?? intent.title,
    description: patch.description ?? intent.description,
    features: patch.features ?? intent.features,
    team: patch.team ?? intent.team,
    faq: patch.faq ?? intent.faq,
    primaryAction: intent.primaryAction
      ? {
          ...intent.primaryAction,
          label: patch.primaryActionLabel ?? intent.primaryAction.label,
        }
      : undefined,
    secondaryAction: intent.secondaryAction
      ? {
          ...intent.secondaryAction,
          label: patch.secondaryActionLabel ?? intent.secondaryAction.label,
        }
      : undefined,
  };
}

