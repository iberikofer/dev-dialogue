import { StudioIntent, StudioIntentId } from './types';

export type StudioLocale = 'uk' | 'en';

export interface StudioUiCopy {
  loading: string;
  canvasAria: string;
  navAria: string;
  releaseVersion: string;
  loadingVersions: string;
  latest: string;
  downloadStartedPrefix: string;
  downloadStartedSuffix: string;
  dateLocale: string;
}

export const STUDIO_UI_COPY: Record<StudioLocale, StudioUiCopy> = {
  uk: {
    loading: 'Завантаження...',
    canvasAria: 'Інтерактивна 3D-квартира Dev Dialogue',
    navAria: 'Навігація по 3D-кімнаті',
    releaseVersion: 'Версія релізу',
    loadingVersions: 'Отримуємо список версій...',
    latest: 'Остання',
    downloadStartedPrefix: 'Завантаження',
    downloadStartedSuffix: 'розпочато',
    dateLocale: 'uk-UA',
  },
  en: {
    loading: 'Loading...',
    canvasAria: 'Interactive 3D Dev Dialogue studio',
    navAria: '3D room navigation',
    releaseVersion: 'Release version',
    loadingVersions: 'Fetching releases...',
    latest: 'Latest',
    downloadStartedPrefix: 'Download of',
    downloadStartedSuffix: 'started',
    dateLocale: 'en-US',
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
    label: 'Authors',
    hoverLabel: 'Authors',
    title: 'Development Team',
    description:
      'Dev Dialogue is built by students of Vinnytsia National Technical University (IPZ FITKI).',
  },
  authors: {
    label: 'Contact',
    hoverLabel: 'Contact',
    title: 'Feedback & Support',
    description:
      'Found a bug, have an idea, or want to contribute? Reach out to us on GitHub.',
    team: [
      {
        name: 'Development Team',
        role: 'VNTU IPZ FITKI · Desktop (Qt 6), Backend (.NET 9), 3D',
        contactLabel: 'GitHub profile',
        contactHref: 'https://github.com/iberikofer',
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
        question: 'Does the app work without internet and API keys?',
        answer:
          'Yes. After installing, choose one of 3 local Ollama model tiers under Profile → Model — from Lite (~1 GB for modest PCs) to Pro (~5.5 GB). The "Detect model" button recommends the best fit for your hardware.',
      },
      {
        question: 'Why might Windows SmartScreen show a warning?',
        answer:
          'Open-source student builds are not signed with a paid code-signing certificate. Click "More info" → "Run anyway", or inspect the build workflow in GitHub Actions.',
      },
      {
        question: 'Where is my interview history stored and does it survive updates?',
        answer:
          'All data, interview history, achievements, and your profile are stored locally in an encrypted SQLite database (SQLCipher AES-256) in %LocalAppData%\\DevDialogue\\data — completely preserved across auto-updates.',
      },
      {
        question: 'Is the project free?',
        answer:
          'Completely free and open-source on GitHub — no subscriptions and no paid API keys.',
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

