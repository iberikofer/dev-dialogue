import { NextResponse } from 'next/server';

export interface ReleaseAssetItem {
  name: string;
  kind: 'setup' | 'bootstrap' | 'other';
  label: string;
  subtitle: string;
  sizeBytes: number;
  sizeLabel: string;
  downloadUrl: string;
}

export interface ReleaseVersionItem {
  id: number;
  tag: string;
  name: string;
  publishedAt: string;
  htmlUrl: string;
  isLatest: boolean;
  prerelease: boolean;
  assets: ReleaseAssetItem[];
}

const GITHUB_RELEASES_API =
  'https://api.github.com/repos/iberikofer/dev-dialogue/releases?per_page=30';

function formatBytesUk(bytes: number): string {
  if (!bytes || bytes <= 0) return '';
  const mb = bytes / (1024 * 1024);
  if (mb >= 1) return `${mb.toFixed(1)} МБ`;
  return `${Math.round(bytes / 1024)} КБ`;
}

function classifyAsset(name: string): {
  kind: 'setup' | 'bootstrap' | 'other';
  label: string;
  subtitle: string;
} {
  const lower = name.toLowerCase();
  if (lower.includes('bootstrap')) {
    return {
      kind: 'bootstrap',
      label: 'Онлайн-завантажувач (Bootstrapper)',
      subtitle: 'Легкий інсталятор · підтягує актуальні файли',
    };
  }
  if (lower.includes('setup') || lower.endsWith('.exe') || lower.endsWith('.msi')) {
    return {
      kind: 'setup',
      label: 'Завантажити Windows x64',
      subtitle: 'Легкий інсталятор · вибір локальної AI-моделі всередині',
    };
  }
  return {
    kind: 'other',
    label: name,
    subtitle: 'Архів релізу',
  };
}

const FALLBACK_RELEASES: ReleaseVersionItem[] = [
  {
    id: 1,
    tag: 'v1.0.0',
    name: 'Dev Dialogue 1.0.0',
    publishedAt: '2026-11-16T19:24:40Z',
    htmlUrl: 'https://github.com/iberikofer/dev-dialogue/releases/tag/v1.0.0',
    isLatest: true,
    prerelease: false,
    assets: [
      {
        name: 'DevDialogue-Setup-1.0.0-x64.exe',
        kind: 'setup',
        label: 'Завантажити Windows x64',
        subtitle: 'Легкий інсталятор · вибір локальної AI-моделі всередині',
        sizeBytes: 29957000,
        sizeLabel: '28.6 МБ',
        downloadUrl:
          'https://github.com/iberikofer/dev-dialogue/releases/download/v1.0.0/DevDialogue-Setup-1.0.0-x64.exe',
      },
    ],
  },
];

interface GitHubAssetRaw {
  name: string;
  size: number;
  browser_download_url: string;
}

interface GitHubReleaseRaw {
  id: number;
  tag_name: string;
  name: string | null;
  published_at: string;
  html_url: string;
  draft: boolean;
  prerelease: boolean;
  assets: GitHubAssetRaw[];
}

export async function GET() {
  try {
    const res = await fetch(GITHUB_RELEASES_API, {
      headers: {
        Accept: 'application/vnd.github+json',
        'User-Agent': 'dev-dialogue-web',
      },
      next: { revalidate: 300 },
    });

    if (!res.ok) {
      return NextResponse.json({ releases: FALLBACK_RELEASES, source: 'fallback' });
    }

    const rawList = (await res.json()) as GitHubReleaseRaw[];
    const mapped: ReleaseVersionItem[] = rawList
      .filter((r) => !r.draft)
      .map((r, idx) => {
        const exeAssets: ReleaseAssetItem[] = (r.assets || [])
          .filter((a) => /\.(exe|msi|zip)$/i.test(a.name))
          .map((a) => {
            const meta = classifyAsset(a.name);
            return {
              name: a.name,
              kind: meta.kind,
              label: meta.label,
              subtitle: meta.subtitle,
              sizeBytes: a.size,
              sizeLabel: formatBytesUk(a.size),
              downloadUrl: a.browser_download_url,
            };
          })
          // Always show Full Setup first, then Bootstrapper
          .sort((a, b) => {
            const rank = (k: ReleaseAssetItem['kind']) =>
              k === 'setup' ? 0 : k === 'bootstrap' ? 1 : 2;
            return rank(a.kind) - rank(b.kind);
          });

        return {
          id: r.id,
          tag: r.tag_name,
          name: r.name?.trim() || `Dev Dialogue ${r.tag_name}`,
          publishedAt: r.published_at,
          htmlUrl: r.html_url,
          isLatest: idx === 0,
          prerelease: r.prerelease,
          assets: exeAssets,
        };
      })
      .filter((r) => r.assets.length > 0);

    if (mapped.length === 0) {
      return NextResponse.json({ releases: FALLBACK_RELEASES, source: 'fallback' });
    }

    return NextResponse.json({ releases: mapped, source: 'github' });
  } catch {
    return NextResponse.json({ releases: FALLBACK_RELEASES, source: 'fallback' });
  }
}
