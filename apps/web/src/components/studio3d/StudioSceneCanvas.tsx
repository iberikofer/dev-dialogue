'use client';

import React, { useEffect, useRef, useState, useCallback } from 'react';
import { ArrowUpRight, ArrowUp, Download, ChevronDown, CheckCircle2, Package, Lightbulb, X } from 'lucide-react';
import type { ReleaseAssetItem, ReleaseVersionItem } from '@/app/api/releases/route';
import { STUDIO_INTENTS, StudioIntentId } from './types';
import { getLocalizedIntent, STUDIO_UI_COPY, StudioLocale } from './i18n';
import { mountApartmentStudio, StudioAnchorProjection, StudioSceneController } from './apartmentScene';

function formatReleaseDate(iso: string, dateLocale: string): string {
  try {
    return new Intl.DateTimeFormat(dateLocale, {
      day: 'numeric',
      month: 'short',
      year: 'numeric',
    }).format(new Date(iso));
  } catch {
    return '';
  }
}

export const StudioSceneCanvas: React.FC = () => {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const hoverPillRef = useRef<HTMLDivElement | null>(null);
  const hoverPillLabelRef = useRef<HTMLSpanElement | null>(null);
  const guideLinesGroupRef = useRef<SVGGElement | null>(null);
  const guideLineRefs = useRef<Array<SVGLineElement | null>>([]);
  const guideDotRefs = useRef<Array<SVGCircleElement | null>>([]);
  const beaconRingGroupRef = useRef<SVGGElement | null>(null);
  const cursorPosRef = useRef<{ x: number; y: number; active: boolean }>({ x: 0, y: 0, active: false });
  const hoveredIntentRef = useRef<StudioIntentId | null>(null);
  const navHoveredRef = useRef(false);
  const activeIntentRef = useRef<StudioIntentId>('overview');
  const localeRef = useRef<StudioLocale>('uk');
  const controllerRef = useRef<StudioSceneController | null>(null);
  const programmaticScrollRef = useRef(false);
  const scrollDrivingRef = useRef(false);
  const scrollTimerRef = useRef<number | null>(null);
  const scrollLockUntilRef = useRef<number>(0);
  const lockedSectionIdxRef = useRef<number>(0);
  const lockedScrollYRef = useRef<number>(0);
  const prevProgressRef = useRef<number>(0);
  const targetProgressRef = useRef<number>(0);
  const smoothProgressRef = useRef<number>(0);
  const progressFillRef = useRef<HTMLDivElement | null>(null);
  const progressDotRef = useRef<HTMLDivElement | null>(null);
  const railDotRefs = useRef<Array<HTMLSpanElement | null>>([]);
  const cooldownRingRefs = useRef<Array<SVGCircleElement | null>>([]);
  const lightsHintRef = useRef<HTMLDivElement | null>(null);
  const prevSmoothRef = useRef<number>(0);
  const pendingLockIdxRef = useRef<number | null>(null);
  const linesIntroStartRef = useRef<number | null>(null);
  const linesIntroDoneRef = useRef<boolean>(false);
  const pointerStartRef = useRef<{ x: number; y: number } | null>(null);
  const cursorVortexRef = useRef<SVGGElement | null>(null);
  const vortexOuterRef = useRef<SVGCircleElement | null>(null);
  const vortexInnerRef = useRef<SVGCircleElement | null>(null);
  const initialLightsOnRef = useRef<boolean>(false);

  const [locale, setLocale] = useState<StudioLocale>('uk');
  const [activeIntent, setActiveIntent] = useState<StudioIntentId>('overview');
  const [openFaqIndex, setOpenFaqIndex] = useState(0);
  const [openFeatureId, setOpenFeatureId] = useState<string>('interview');
  const [loadProgress, setLoadProgress] = useState(14);
  const [sceneReady, setSceneReady] = useState(false);
  const [preloaderGone, setPreloaderGone] = useState(false);
  const [showLightsHint, setShowLightsHint] = useState(false);
  const [showReturnTopHint, setShowReturnTopHint] = useState(false);

  // Live GitHub Releases & Version Picker state
  const [releases, setReleases] = useState<ReleaseVersionItem[]>([]);
  const [releasesLoading, setReleasesLoading] = useState(true);
  const [selectedTag, setSelectedTag] = useState<string>('');
  const [downloadedAsset, setDownloadedAsset] = useState<string | null>(null);

  const syncScrollToIntent = useCallback((intentId: StudioIntentId) => {
    const idx = STUDIO_INTENTS.findIndex((i) => i.id === intentId);
    if (idx === -1) return;
    const segCount = Math.max(STUDIO_INTENTS.length - 1, 1);
    const progress = idx / segCount;
    const maxScroll = Math.max(document.documentElement.scrollHeight - window.innerHeight, 1);
    const targetY = progress * maxScroll;

    lockedSectionIdxRef.current = idx;
    lockedScrollYRef.current = Math.round(targetY);
    prevProgressRef.current = progress;
    targetProgressRef.current = progress;
    pendingLockIdxRef.current = null;
    scrollLockUntilRef.current = 0;

    programmaticScrollRef.current = true;
    window.scrollTo({ top: targetY, behavior: 'instant' as ScrollBehavior });
    if (scrollTimerRef.current) window.clearTimeout(scrollTimerRef.current);
    scrollTimerRef.current = window.setTimeout(() => {
      programmaticScrollRef.current = false;
    }, 360);
    if (document.activeElement instanceof HTMLElement) {
      document.activeElement.blur();
    }
  }, []);

  const syncUrlSection = useCallback((intentId: StudioIntentId) => {
    try {
      const url = new URL(window.location.href);
      if (intentId === 'overview') {
        url.searchParams.delete('section');
      } else {
        url.searchParams.set('section', intentId);
      }
      window.history.replaceState(null, '', url.pathname + url.search + url.hash);
    } catch {
      // Ignore history errors in restricted contexts
    }
  }, []);

  useEffect(() => {
    syncUrlSection(activeIntent);
  }, [activeIntent, syncUrlSection]);

  const handleSelectIntent = useCallback(
    (intentId: StudioIntentId) => {
      activeIntentRef.current = intentId;
      setActiveIntent(intentId);
      if (hoverPillRef.current) hoverPillRef.current.style.opacity = '0';
      syncScrollToIntent(intentId);
      controllerRef.current?.focusIntent(intentId);
    },
    [syncScrollToIntent]
  );

  const handleSelectFaq = useCallback((idx: number) => {
    setOpenFaqIndex(idx);
    controllerRef.current?.setFaqPage(idx);
  }, []);

  const handleSelectFeature = useCallback((featureId: string) => {
    setOpenFeatureId(featureId);
    controllerRef.current?.setFeaturePreview(featureId);
  }, []);

  const handleSelectLocale = useCallback((nextLocale: StudioLocale) => {
    localeRef.current = nextLocale;
    setLocale(nextLocale);
    controllerRef.current?.setLocale(nextLocale);
    try {
      window.localStorage.setItem('dd_studio_locale', nextLocale);
    } catch {
      // Ignore storage errors in restricted contexts
    }
  }, []);

  useEffect(() => {
    try {
      const saved = window.localStorage.getItem('dd_studio_locale');
      if (saved === 'en' || saved === 'uk') {
        localeRef.current = saved;
        setLocale(saved);
      }
      const savedLights = window.localStorage.getItem('dd_studio_lights_on');
      const lightsOn = savedLights === 'true';
      initialLightsOnRef.current = lightsOn;
      const hintSeen = window.sessionStorage.getItem('dd_studio_lights_hint_seen') === '1';
      if (!lightsOn && !hintSeen) {
        setShowLightsHint(true);
      }
    } catch {
      // Ignore storage errors
    }
  }, []);

  useEffect(() => {
    if (activeIntent !== 'faq') return;
    try {
      if (window.sessionStorage.getItem('dd_studio_top_hint_seen') !== '1') {
        setShowReturnTopHint(true);
      }
    } catch {
      // Ignore storage errors
    }
  }, [activeIntent]);

  const dismissLightsHint = useCallback(() => {
    setShowLightsHint(false);
    try {
      window.sessionStorage.setItem('dd_studio_lights_hint_seen', '1');
    } catch {
      // Ignore storage errors
    }
  }, []);

  const handleTurnLightsOnFromHint = useCallback(() => {
    controllerRef.current?.setAllLightsOn(true);
    dismissLightsHint();
  }, [dismissLightsHint]);

  // Fetch live GitHub Releases from our server-cached /api/releases endpoint
  useEffect(() => {
    let active = true;
    fetch('/api/releases')
      .then((res) => res.json())
      .then((data: { releases?: ReleaseVersionItem[] }) => {
        if (!active) return;
        const list = data.releases ?? [];
        setReleases(list);
        if (list.length > 0) {
          setSelectedTag(list[0].tag);
          controllerRef.current?.setInstallVersion(list[0].tag);
        }
      })
      .catch(() => {
        // Fallback handled server-side; keep clean state if offline
      })
      .finally(() => {
        if (active) setReleasesLoading(false);
      });
    return () => {
      active = false;
    };
  }, []);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;

    let revealTimer: number | null = null;
    let unmountTimer: number | null = null;
    let raf1 = 0;
    let raf2 = 0;
    let disposed = false;
    let controller: StudioSceneController | null = null;
    let restoreTimer: number | null = null;

    const handlePointerMove = (e: PointerEvent) => {
      cursorPosRef.current = { x: e.clientX, y: e.clientY, active: true };
    };
    const handlePointerLeave = () => {
      cursorPosRef.current.active = false;
    };

    const handleWheel = (e: WheelEvent) => {
      if (pendingLockIdxRef.current !== null || performance.now() < scrollLockUntilRef.current) {
        e.preventDefault();
      }
    };

    const handleScroll = () => {
      if (programmaticScrollRef.current || !controller) return;
      const now = performance.now();
      if (pendingLockIdxRef.current !== null || now < scrollLockUntilRef.current) {
        if (Math.abs(window.scrollY - lockedScrollYRef.current) > 2) {
          programmaticScrollRef.current = true;
          window.scrollTo({ top: lockedScrollYRef.current, behavior: 'instant' as ScrollBehavior });
          window.requestAnimationFrame(() => {
            programmaticScrollRef.current = false;
          });
        }
        return;
      }

      const maxScroll = Math.max(document.documentElement.scrollHeight - window.innerHeight, 1);
      const progress = Math.min(1, Math.max(0, window.scrollY / maxScroll));
      const prev = prevProgressRef.current;
      prevProgressRef.current = progress;

      const segCount = Math.max(STUDIO_INTENTS.length - 1, 1);
      const step = progress >= prev ? 1 : -1;
      const start = step > 0 ? 0 : segCount;
      const end = step > 0 ? segCount + 1 : -1;
      let hitIdx: number | null = null;

      for (let i = start; i !== end; i += step) {
        if (i === lockedSectionIdxRef.current) continue;
        const stop = i / segCount;
        const crossedDown = prev < stop && progress >= stop;
        const crossedUp = prev > stop && progress <= stop;
        if (crossedDown || crossedUp) {
          hitIdx = i;
          break;
        }
      }

      if (hitIdx !== null) {
        const stopProgress = hitIdx / segCount;
        const snapY = Math.round(stopProgress * maxScroll);
        lockedSectionIdxRef.current = hitIdx;
        lockedScrollYRef.current = snapY;
        prevProgressRef.current = stopProgress;
        targetProgressRef.current = stopProgress;
        pendingLockIdxRef.current = hitIdx;
        scrollLockUntilRef.current = 0;

        programmaticScrollRef.current = true;
        window.scrollTo({ top: snapY, behavior: 'instant' as ScrollBehavior });
        window.requestAnimationFrame(() => {
          programmaticScrollRef.current = false;
        });

        scrollDrivingRef.current = true;
        controller.setScrollProgress(stopProgress);
        scrollDrivingRef.current = false;
        return;
      }

      if (lockedSectionIdxRef.current >= 0) {
        const lastStop = lockedSectionIdxRef.current / segCount;
        if (Math.abs(progress - lastStop) > 0.015) {
          lockedSectionIdxRef.current = -1;
        }
      }

      targetProgressRef.current = progress;
      scrollDrivingRef.current = true;
      controller.setScrollProgress(progress);
      scrollDrivingRef.current = false;
    };

    const handleKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape' && activeIntentRef.current !== 'overview') {
        e.preventDefault();
        if (document.activeElement instanceof HTMLElement) {
          document.activeElement.blur();
        }
        activeIntentRef.current = 'overview';
        setActiveIntent('overview');
        if (hoverPillRef.current) hoverPillRef.current.style.opacity = '0';
        syncScrollToIntent('overview');
        controller?.focusIntent('overview');
        return;
      }
      if (e.key !== 'ArrowRight' && e.key !== 'ArrowLeft') return;
      setActiveIntent((prev) => {
        const cur = STUDIO_INTENTS.findIndex((i) => i.id === prev);
        const nextIdx =
          e.key === 'ArrowRight'
            ? (cur + 1) % STUDIO_INTENTS.length
            : (cur - 1 + STUDIO_INTENTS.length) % STUDIO_INTENTS.length;
        const nextId = STUDIO_INTENTS[nextIdx].id;
        activeIntentRef.current = nextId;
        syncScrollToIntent(nextId);
        controller?.focusIntent(nextId);
        return nextId;
      });
    };

    let progressRaf = 0;
    let lastRailTime = performance.now();
    const tickProgressRail = (now: number) => {
      const dt = Math.min(0.05, Math.max(0.001, (now - lastRailTime) / 1000));
      lastRailTime = now;

      const target = targetProgressRef.current;
      const cur = smoothProgressRef.current;
      const damp = 1 - Math.exp(-11 * dt);
      const next = Math.abs(target - cur) < 0.0003 ? target : cur + (target - cur) * damp;
      const velocity = Math.abs(next - prevSmoothRef.current) / dt;
      prevSmoothRef.current = next;
      smoothProgressRef.current = next;

      if (progressFillRef.current) {
        progressFillRef.current.style.height = `${(next * 100).toFixed(3)}%`;
      }

      const segCount = Math.max(STUDIO_INTENTS.length - 1, 1);
      if (pendingLockIdxRef.current !== null) {
        const pendingStop = pendingLockIdxRef.current / segCount;
        if (Math.abs(next - pendingStop) < 0.008) {
          scrollLockUntilRef.current = now + 1000;
          pendingLockIdxRef.current = null;
        }
      }

      const lockRemaining = Math.max(0, scrollLockUntilRef.current - now);
      const lockedIdx = lockedSectionIdxRef.current;

      let minDist = 1;
      for (let i = 0; i <= segCount; i++) {
        const stop = i / segCount;
        const dist = Math.abs(next - stop);
        if (dist < minDist) minDist = dist;

        const ringEl = cooldownRingRefs.current[i];
        if (ringEl) {
          if (lockRemaining > 0 && lockedIdx === i) {
            const lockElapsed = 1 - lockRemaining / 1000;
            const fadeOut = Math.min(1, lockRemaining / 160);
            const startPulse = 1 + 0.12 * Math.sin(Math.min(1, lockElapsed * 4.5) * Math.PI);
            ringEl.style.opacity = fadeOut.toFixed(3);
            ringEl.style.strokeDashoffset = (53.4 * lockElapsed).toFixed(2);
            ringEl.style.transform = `scale(${startPulse.toFixed(3)})`;
          } else {
            ringEl.style.opacity = '0';
          }
        }

        const dotEl = railDotRefs.current[i];
        if (!dotEl) continue;

        const rawArrive = Math.max(0, 1 - dist / 0.028);
        const arrive = rawArrive * rawArrive * (3 - 2 * rawArrive);
        const passed = next > stop;

        if (arrive > 0.005) {
          // Smoothly blend from base (unreached or passed) into full glowing amber
          const baseR = passed ? 107 : 9;
          const baseG = passed ? 78 : 13;
          const baseB = passed ? 27 : 20;
          const r = Math.round(baseR + (251 - baseR) * arrive);
          const g = Math.round(baseG + (191 - baseG) * arrive);
          const b = Math.round(baseB + (36 - baseB) * arrive);

          dotEl.style.backgroundColor = `rgb(${r}, ${g}, ${b})`;
          dotEl.style.borderColor = `rgba(251, 191, 36, ${(0.55 + 0.45 * arrive).toFixed(3)})`;
          dotEl.style.transform = `scale(${(1 + 0.25 * arrive).toFixed(3)})`;
          dotEl.style.boxShadow = `0 0 ${(12 * arrive).toFixed(1)}px rgba(242, 180, 88, ${(0.85 * arrive).toFixed(3)})`;
        } else if (passed) {
          dotEl.style.backgroundColor = '#6b4e1b';
          dotEl.style.borderColor = 'rgba(251, 191, 36, 0.8)';
          dotEl.style.transform = 'scale(1)';
          dotEl.style.boxShadow = 'none';
        } else {
          dotEl.style.backgroundColor = '#090d14';
          dotEl.style.borderColor = 'rgba(255, 255, 255, 0.45)';
          dotEl.style.transform = 'scale(1)';
          dotEl.style.boxShadow = 'none';
        }
      }

      if (progressDotRef.current) {
        const fadeIn = Math.min(1, Math.max(0, (minDist - 0.0008) / 0.006));
        const nearSection = 1 - Math.min(1, minDist / 0.036);
        const stretchY = 1 + Math.min(1.25, velocity * 0.65) + nearSection * 0.65;
        const squashX = Math.max(0.58, 1 - Math.min(0.35, velocity * 0.18) - nearSection * 0.22);
        progressDotRef.current.style.top = `${(next * 100).toFixed(3)}%`;
        progressDotRef.current.style.opacity = fadeIn.toFixed(3);
        progressDotRef.current.style.transform = `translate(-50%, -50%) scale(${squashX.toFixed(3)}, ${stretchY.toFixed(3)})`;
      }
      progressRaf = window.requestAnimationFrame(tickProgressRail);
    };
    progressRaf = window.requestAnimationFrame(tickProgressRail);

    window.addEventListener('pointermove', handlePointerMove, { passive: true });
    document.addEventListener('pointerleave', handlePointerLeave);
    window.addEventListener('wheel', handleWheel, { passive: false });
    window.addEventListener('scroll', handleScroll, { passive: true });
    window.addEventListener('keydown', handleKeyDown);

    const fallbackTimer = window.setTimeout(() => {
      setLoadProgress(100);
      setSceneReady(true);
      unmountTimer = window.setTimeout(() => setPreloaderGone(true), 650);
    }, 6000);

    // Defer heavy synchronous 3D scene construction by 2 frames so the preloader paints & animates smoothly first.
    raf1 = window.requestAnimationFrame(() => {
      raf2 = window.requestAnimationFrame(() => {
        if (disposed) return;
        const mounted = mountApartmentStudio(canvas, {
          initialAllLightsOn: initialLightsOnRef.current,
          onIntentChange: (intentId) => {
            activeIntentRef.current = intentId;
            setActiveIntent(intentId);
            if (!scrollDrivingRef.current) {
              syncScrollToIntent(intentId);
            }
          },
          onLightsChange: (lightsOn) => {
            try {
              window.localStorage.setItem('dd_studio_lights_on', String(lightsOn));
              window.sessionStorage.setItem('dd_studio_lights_hint_seen', '1');
            } catch {
              // Ignore storage errors
            }
            setShowLightsHint(false);
          },
          onAuthorLinkHover: (link) => {
            const pill = hoverPillRef.current;
            const lbl = hoverPillLabelRef.current;
            if (pill) {
              pill.style.opacity = link ? '1' : '0';
            }
            if (lbl && link) {
              lbl.textContent = link.label;
            }
          },
          onSwitchProject: ({ x, y, visible }) => {
            const el = lightsHintRef.current;
            if (!el) return;
            if (!visible) {
              el.style.opacity = '0';
              el.style.pointerEvents = 'none';
            } else {
              const clampedX = Math.max(175, Math.min(window.innerWidth - 175, x));
              const clampedY = Math.max(170, y - 16);
              el.style.transform = `translate3d(${clampedX}px, ${clampedY}px, 0) translate(-50%, -100%)`;
              el.style.opacity = '1';
              el.style.pointerEvents = 'auto';
            }
          },
          onHoverIntentChange: (intentId) => {
            hoveredIntentRef.current = intentId;
            const pill = hoverPillRef.current;
            const lbl = hoverPillLabelRef.current;
            const rawMeta =
              intentId && intentId !== activeIntentRef.current
                ? STUDIO_INTENTS.find((i) => i.id === intentId) ?? null
                : null;
            const meta = rawMeta ? getLocalizedIntent(rawMeta, localeRef.current) : null;
            if (pill) {
              pill.style.opacity = meta ? '1' : '0';
            }
            if (lbl && meta) {
              lbl.textContent = meta.hoverLabel;
            }
          },
          onHoverPosition: (x, y) => {
            const el = hoverPillRef.current;
            if (el) {
              el.style.transform = `translate3d(${x + 14}px, ${y - 16}px, 0)`;
            }
          },
          onSwitchHoverChange: (hovered, lightsOn) => {
            const pill = hoverPillRef.current;
            const lbl = hoverPillLabelRef.current;
            if (pill) {
              pill.style.opacity = hovered ? '1' : '0';
            }
            if (lbl && hovered) {
              lbl.textContent =
                localeRef.current === 'uk'
                  ? `Світло в кімнаті: ${lightsOn ? 'УВІМК' : 'ВИМК'} (вимкніть, якщо низький FPS)`
                  : `Room Lights: ${lightsOn ? 'ON' : 'OFF'} (turn off if FPS drops)`;
            }
          },
          onAnchorsProject: (anchors: StudioAnchorProjection[]) => {
            const cur = cursorPosRef.current;
            const hovered = hoveredIntentRef.current;
            const activeId = activeIntentRef.current;
            const showRing = hovered !== null && hovered !== activeId;
            const canShowLines = cur.active && !navHoveredRef.current && !showRing && activeId !== 'team';

            if (canShowLines && !linesIntroDoneRef.current && linesIntroStartRef.current === null) {
              if (!pointerStartRef.current) {
                pointerStartRef.current = { x: cur.x, y: cur.y };
              } else {
                const moved = Math.hypot(cur.x - pointerStartRef.current.x, cur.y - pointerStartRef.current.y);
                if (moved >= 90) {
                  linesIntroStartRef.current = performance.now();
                }
              }
            }

            const introStarted = linesIntroStartRef.current !== null;
            const introElapsed = introStarted ? performance.now() - linesIntroStartRef.current! : 0;
            const vortexDurationMs = 520;
            const segDurationMs = 420;
            const linesElapsed = Math.max(0, introElapsed - vortexDurationMs);

            if (!linesIntroDoneRef.current && introStarted && linesElapsed >= anchors.length * segDurationMs) {
              linesIntroDoneRef.current = true;
            }

            const vortexGroup = cursorVortexRef.current;
            if (vortexGroup) {
              if (introStarted && !linesIntroDoneRef.current && introElapsed < vortexDurationMs + 220 && cur.active) {
                const vt = Math.min(1, introElapsed / vortexDurationMs);
                const fadeOut = introElapsed > vortexDurationMs ? Math.max(0, 1 - (introElapsed - vortexDurationMs) / 220) : 1;
                const fadeIn = Math.min(1, introElapsed / 110);
                const scale = vt < 0.7 ? 0.35 + (vt / 0.7) * 0.85 : 1.2 - ((vt - 0.7) / 0.3) * 0.65;
                vortexGroup.setAttribute('transform', `translate(${cur.x}, ${cur.y}) scale(${scale.toFixed(3)})`);
                vortexGroup.style.opacity = (fadeIn * fadeOut).toFixed(3);
                if (vortexOuterRef.current) {
                  vortexOuterRef.current.style.transform = `rotate(${(vt * 540).toFixed(1)}deg)`;
                }
                if (vortexInnerRef.current) {
                  vortexInnerRef.current.style.transform = `rotate(${(-vt * 420).toFixed(1)}deg)`;
                }
              } else {
                vortexGroup.style.opacity = '0';
              }
            }

            const showLines = canShowLines && (linesIntroDoneRef.current || (introStarted && introElapsed >= vortexDurationMs));
            const linesGroup = guideLinesGroupRef.current;
            if (linesGroup) {
              linesGroup.style.opacity = showLines ? '1' : '0';
            }

            let ringAnchor: StudioAnchorProjection | null = null;
            for (let i = 0; i < anchors.length; i++) {
              const a = anchors[i];
              if (showRing && a.id === hovered && a.visible) {
                ringAnchor = a;
              }
              const lineEl = guideLineRefs.current[i];
              const dotEl = guideDotRefs.current[i];
              const showTarget = showLines && a.visible && a.id !== activeId;

              let segT = 1;
              if (!linesIntroDoneRef.current && introStarted) {
                segT = Math.min(1, Math.max(0, (linesElapsed - i * segDurationMs) / segDurationMs));
              }

              if (lineEl) {
                if (showTarget && segT > 0.01) {
                  const ex = cur.x + (a.x - cur.x) * segT;
                  const ey = cur.y + (a.y - cur.y) * segT;
                  lineEl.setAttribute('x1', String(cur.x));
                  lineEl.setAttribute('y1', String(cur.y));
                  lineEl.setAttribute('x2', String(ex));
                  lineEl.setAttribute('y2', String(ey));
                  lineEl.style.opacity = '1';
                } else {
                  lineEl.style.opacity = '0';
                }
              }
              if (dotEl) {
                const isHoveredZone = hovered === a.id && a.visible && a.id !== activeId;
                if (isHoveredZone) {
                  dotEl.setAttribute('cx', String(a.x));
                  dotEl.setAttribute('cy', String(a.y));
                  dotEl.setAttribute('r', '6');
                  dotEl.style.fill = 'rgba(253, 224, 71, 0.35)';
                  dotEl.style.stroke = '#fde047';
                  dotEl.style.opacity = '1';
                } else if (showTarget && segT >= 0.92) {
                  dotEl.setAttribute('cx', String(a.x));
                  dotEl.setAttribute('cy', String(a.y));
                  dotEl.setAttribute('r', '4.5');
                  dotEl.style.fill = 'rgba(228, 228, 231, 0.2)';
                  dotEl.style.stroke = 'rgba(228, 228, 231, 0.72)';
                  dotEl.style.opacity = '1';
                } else {
                  dotEl.style.opacity = '0';
                }
              }
            }

            const ringGroup = beaconRingGroupRef.current;
            if (ringGroup) {
              if (ringAnchor) {
                ringGroup.setAttribute('transform', `translate(${ringAnchor.x}, ${ringAnchor.y}) scale(1)`);
                ringGroup.style.opacity = '1';
              } else {
                ringGroup.style.opacity = '0';
              }
            }
          },
          onLoadProgress: (pct) => {
            setLoadProgress((prev) => Math.max(prev, pct));
          },
          onReady: () => {
            setLoadProgress(100);
            revealTimer = window.setTimeout(() => {
              setSceneReady(true);
              unmountTimer = window.setTimeout(() => setPreloaderGone(true), 650);
            }, 220);
          },
        });
        controller = mounted;
        controllerRef.current = mounted;
        mounted.setLocale(localeRef.current);

        const syncInitialScrollPose = () => {
          const urlSection = new URLSearchParams(window.location.search).get('section') as StudioIntentId | null;
          if (urlSection && STUDIO_INTENTS.some((i) => i.id === urlSection)) {
            activeIntentRef.current = urlSection;
            setActiveIntent(urlSection);
            syncScrollToIntent(urlSection);
            mounted.focusIntent(urlSection);
            return;
          }
          if (window.scrollY <= 20) return;
          const maxScroll = Math.max(document.documentElement.scrollHeight - window.innerHeight, 1);
          const progress = Math.min(1, Math.max(0, window.scrollY / maxScroll));
          const segCount = STUDIO_INTENTS.length - 1;
          const nearestIdx = Math.min(segCount, Math.max(0, Math.round(progress * segCount)));
          const targetId = STUDIO_INTENTS[nearestIdx].id;
          activeIntentRef.current = targetId;
          setActiveIntent(targetId);
          syncScrollToIntent(targetId);
          mounted.focusIntent(targetId);
        };

        syncInitialScrollPose();
        restoreTimer = window.setTimeout(syncInitialScrollPose, 60);
      });
    });

    return () => {
      disposed = true;
      window.cancelAnimationFrame(raf1);
      window.cancelAnimationFrame(raf2);
      window.cancelAnimationFrame(progressRaf);
      window.removeEventListener('pointermove', handlePointerMove);
      document.removeEventListener('pointerleave', handlePointerLeave);
      window.removeEventListener('wheel', handleWheel);
      window.removeEventListener('scroll', handleScroll);
      window.removeEventListener('keydown', handleKeyDown);
      if (scrollTimerRef.current) window.clearTimeout(scrollTimerRef.current);
      if (revealTimer) window.clearTimeout(revealTimer);
      if (unmountTimer) window.clearTimeout(unmountTimer);
      if (restoreTimer) window.clearTimeout(restoreTimer);
      window.clearTimeout(fallbackTimer);
      controller?.dispose();
      controllerRef.current = null;
    };
  }, [syncScrollToIntent]);

  const rawMeta =
    STUDIO_INTENTS.find((i) => i.id === activeIntent) ?? STUDIO_INTENTS[0];
  const currentMeta = getLocalizedIntent(rawMeta, locale);
  const ui = STUDIO_UI_COPY[locale];

  const activeRelease =
    releases.find((r) => r.tag === selectedTag) ?? releases[0] ?? null;
  const primaryInstallerAsset =
    activeRelease?.assets.find((a) => a.kind === 'setup') ??
    activeRelease?.assets[0] ??
    null;

  const isOverview = activeIntent === 'overview';
  const isInstall = activeIntent === 'install';
  const isTeam = activeIntent === 'team';

  const triggerAssetDownload = (asset: ReleaseAssetItem) => {
    setDownloadedAsset(asset.name);
  };

  return (
    <div className="relative w-full bg-[#090d14]">
      {/* Minimal Studio Preloader (clean visual pulse, no technical loading text) */}
      {!preloaderGone && (
        <div
          aria-live="polite"
          className={`fixed inset-0 z-50 flex flex-col items-center justify-center bg-[#080b12] transition-all duration-700 ease-out ${
            sceneReady ? 'pointer-events-none opacity-0 scale-[1.02]' : 'opacity-100 scale-100'
          }`}
        >
          <div
            aria-hidden="true"
            className="pointer-events-none absolute h-64 w-64 rounded-full opacity-35 blur-3xl"
            style={{
              background:
                'radial-gradient(circle, rgba(242,180,88,0.42) 0%, rgba(56,189,248,0.14) 55%, transparent 100%)',
            }}
          />

          <div className="relative flex flex-col items-center gap-5">
            <style>{`
              @keyframes ddBlueLayerFade {
                0%, 100% { opacity: 0; }
                50% { opacity: 1; }
              }
              @keyframes ddBadgePulse {
                0%, 100% { transform: scale(1); }
                50% { transform: scale(1.06); }
              }
              @keyframes ddBorderSpin {
                from { transform: rotate(0deg); }
                to { transform: rotate(360deg); }
              }
            `}</style>
            <div className="flex items-center gap-3.5">
              <div
                className="relative flex h-11 w-11 items-center justify-center rounded-xl p-[1.5px]"
                style={{ animation: 'ddBadgePulse 2.8s ease-in-out infinite', willChange: 'transform' }}
              >
                {/* GPU-composited yellow -> blue ambient glow */}
                <span
                  aria-hidden="true"
                  className="pointer-events-none absolute -inset-1 rounded-2xl bg-amber-400/20 blur-sm"
                />
                <span
                  aria-hidden="true"
                  className="pointer-events-none absolute -inset-1 rounded-2xl bg-sky-400/25 blur-sm"
                  style={{ animation: 'ddBlueLayerFade 2.8s ease-in-out infinite', willChange: 'opacity' }}
                />

                {/* Animated rotating yellow/blue border */}
                <span
                  aria-hidden="true"
                  className="pointer-events-none absolute inset-0 overflow-hidden rounded-xl"
                >
                  <span
                    className="absolute -inset-4 bg-[conic-gradient(from_0deg,rgba(251,191,36,0.9),rgba(56,189,248,0.95),rgba(253,224,71,0.85),rgba(59,130,246,0.95),rgba(251,191,36,0.9))]"
                    style={{ animation: 'ddBorderSpin 3.6s linear infinite', willChange: 'transform' }}
                  />
                </span>

                {/* Inner badge surface with smooth yellow -> blue wash */}
                <div className="relative flex h-full w-full items-center justify-center overflow-hidden rounded-[10.5px] bg-[#0b101a] font-mono text-sm font-bold">
                  <span
                    aria-hidden="true"
                    className="pointer-events-none absolute inset-0 bg-gradient-to-br from-amber-400/30 via-amber-500/15 to-amber-300/25"
                  />
                  <span
                    aria-hidden="true"
                    className="pointer-events-none absolute inset-0 bg-gradient-to-br from-sky-400/35 via-cyan-400/20 to-blue-500/35"
                    style={{ animation: 'ddBlueLayerFade 2.8s ease-in-out infinite', willChange: 'opacity' }}
                  />
                  <span className="relative z-10 text-amber-200">&gt;_</span>
                </div>
              </div>
              <span className="text-xl font-semibold tracking-tight text-zinc-100">
                Dev Dialogue
              </span>
            </div>

            <div className="h-[2px] w-48 overflow-hidden rounded-full bg-white/[0.08]">
              <div
                className="h-full rounded-full bg-gradient-to-r from-sky-400 via-amber-300 to-amber-400 transition-all duration-300 ease-out"
                style={{ width: `${loadProgress}%` }}
              />
            </div>

            <span className="text-xs text-zinc-400/80">{ui.loading}</span>
          </div>
        </div>
      )}

      {/* Top-Left Language Switcher (UA / EN) with smooth sliding pill */}
      <div
        role="group"
        aria-label="Language"
        className="fixed left-5 top-5 sm:left-8 md:left-10 lg:left-14 z-30 inline-grid grid-cols-2 items-center rounded-full border border-white/[0.14] bg-[#0b101a]/88 p-1 shadow-lg"
      >
        <span
          aria-hidden="true"
          className="pointer-events-none absolute inset-y-1 left-1 w-[calc(50%-4px)] rounded-full bg-amber-400 shadow-sm transition-transform duration-300 ease-out"
          style={{ transform: locale === 'uk' ? 'translateX(0%)' : 'translateX(100%)' }}
        />
        {(['uk', 'en'] as const).map((code) => {
          const isCurrent = locale === code;
          return (
            <button
              key={code}
              type="button"
              onClick={() => handleSelectLocale(code)}
              aria-pressed={isCurrent}
              className={`relative z-10 rounded-full px-2.5 py-1 font-mono text-[11px] font-semibold transition-colors duration-200 ${
                isCurrent ? 'text-zinc-950' : 'text-zinc-300 hover:text-white'
              }`}
            >
              {code === 'uk' ? 'UA' : 'EN'}
            </button>
          );
        })}
      </div>

      {/* Fullscreen Fixed Interactive 3D Apartment Viewport */}
      <canvas
        ref={canvasRef}
        className="fixed inset-0 z-0 block h-full w-full touch-pan-y"
        aria-label={ui.canvasAria}
      />

      {/* Responsive Scrim: Left-to-Right on Desktop/Laptop, Bottom-to-Top on Mobile (disabled on Authors) */}
      <div
        aria-hidden="true"
        className="pointer-events-none fixed inset-0 z-10 hidden md:block transition-opacity duration-300"
        style={{
          opacity: isTeam ? 0 : 1,
          background: isOverview
            ? 'linear-gradient(90deg, rgba(7,10,16,0.88) 0%, rgba(7,10,16,0.6) 34%, rgba(7,10,16,0.1) 58%, transparent 100%)'
            : 'linear-gradient(90deg, rgba(7,10,16,0.88) 0%, rgba(7,10,16,0.58) 30%, rgba(7,10,16,0.06) 54%, transparent 100%)',
        }}
      />
      <div
        aria-hidden="true"
        className="pointer-events-none fixed inset-0 z-10 md:hidden"
        style={{
          background:
            'linear-gradient(0deg, rgba(7,10,16,0.97) 0%, rgba(7,10,16,0.86) 44%, rgba(7,10,16,0.14) 68%, transparent 100%)',
        }}
      />

      {/* Scroll Runway for Continuous 3D Camera Tour (5 sections) */}
      <div className="pointer-events-none relative z-0 h-[480vh]" aria-hidden="true" />

      {/* SVG Overlay above the shadow scrim (z-[15]): thin cursor-to-anchor lines + bright yellow ring */}
      <svg
        aria-hidden="true"
        className="pointer-events-none fixed inset-0 z-[15] hidden md:block h-full w-full"
      >
        <g
          ref={guideLinesGroupRef}
          style={{ opacity: 0, transition: 'opacity 150ms ease-out' }}
        >
          {[0, 1, 2, 3, 4].map((idx) => (
            <React.Fragment key={idx}>
              <line
                ref={(el) => {
                  guideLineRefs.current[idx] = el;
                }}
                stroke="rgba(228, 228, 231, 0.46)"
                strokeWidth="1.25"
                strokeDasharray="4 4"
              />
              <circle
                ref={(el) => {
                  guideDotRefs.current[idx] = el;
                }}
                r="4.5"
                fill="rgba(228, 228, 231, 0.2)"
                stroke="rgba(228, 228, 231, 0.72)"
                strokeWidth="1.25"
                style={{ transition: 'fill 260ms ease-out, stroke 260ms ease-out, r 260ms ease-out, opacity 200ms ease-out' }}
              />
            </React.Fragment>
          ))}
        </g>

        <g ref={cursorVortexRef} style={{ opacity: 0 }}>
          <circle
            ref={vortexOuterRef}
            r="22"
            fill="none"
            stroke="rgba(251, 191, 36, 0.55)"
            strokeWidth="1.5"
            strokeDasharray="10 7 4 7"
            style={{ transformOrigin: '0px 0px' }}
          />
          <circle
            ref={vortexInnerRef}
            r="12"
            fill="none"
            stroke="rgba(228, 228, 231, 0.78)"
            strokeWidth="1.5"
            strokeDasharray="6 5"
            style={{ transformOrigin: '0px 0px' }}
          />
          <circle r="3" fill="rgba(251, 191, 36, 0.9)" />
        </g>

        <g
          ref={beaconRingGroupRef}
          style={{ opacity: 0, transition: 'opacity 140ms ease-out' }}
        >
          <circle
            r="17"
            fill="none"
            stroke="rgba(253, 224, 71, 0.35)"
            strokeWidth="5"
          />
          <circle
            r="14"
            fill="none"
            stroke="#fde047"
            strokeWidth="2.5"
          />
        </g>
      </svg>

      {/* Foreground Editorial Layer: Bottom on Mobile, Left ~42-52% on Laptop/Desktop (top-aligned on Authors) */}
      <style>{`
        @keyframes ddHeroTextIn {
          from { opacity: 0; transform: translate3d(0, 14px, 0); }
          to { opacity: 1; transform: translate3d(0, 0, 0); }
        }
      `}</style>
      <section
        aria-live="polite"
        className={`pointer-events-none fixed inset-0 z-20 flex items-end ${
          isTeam ? 'md:items-start md:pt-[76px]' : 'md:items-center'
        } px-5 pb-7 pt-6 sm:px-8 md:px-10 lg:px-14 transition-all duration-500 ${
          !sceneReady
            ? 'opacity-0 translate-y-3 md:translate-y-0 md:-translate-x-4'
            : 'opacity-100 translate-y-0 md:translate-x-0'
        }`}
      >
        <div
          key={activeIntent}
          style={{ animation: 'ddHeroTextIn 380ms cubic-bezier(0.22, 1, 0.36, 1) both' }}
          className={`pointer-events-auto max-h-[56vh] md:max-h-[calc(100vh-48px)] overflow-y-auto pr-1 ${
            isOverview
              ? 'w-full md:w-[54%] lg:w-[50%] max-w-[620px]'
              : isTeam
                ? 'w-full md:w-auto max-w-[780px]'
                : 'w-full md:w-[46%] lg:w-[43%] max-w-[540px]'
          }`}
        >
          {isOverview ? (
            <h1 className="text-[1.75rem] sm:text-4xl md:text-[2.6rem] lg:text-[3.2rem] font-bold tracking-[-0.03em] leading-[1.06] text-zinc-50">
              {currentMeta.title}
            </h1>
          ) : (
            <h2 className="text-xl sm:text-3xl md:text-[2.1rem] lg:text-[2.45rem] font-bold tracking-[-0.028em] leading-[1.1] text-zinc-50">
              {currentMeta.title}
            </h2>
          )}

          <p
            className={`mt-3 md:mt-4 text-[13.5px] sm:text-sm md:text-[15px] leading-relaxed text-zinc-300/90 ${
              isTeam ? 'max-w-none md:whitespace-nowrap' : 'max-w-[52ch]'
            }`}
          >
            {currentMeta.description}
          </p>

          {/* Feature Bullets */}
          {currentMeta.bullets && (
            <ul className="mt-4 md:mt-5 space-y-2 border-t border-white/[0.1] pt-3.5 text-[13px] md:text-sm text-zinc-300">
              {currentMeta.bullets.map((b) => (
                <li key={b} className="flex items-start gap-2.5 leading-snug">
                  <span className="mt-1.5 h-1.5 w-1.5 shrink-0 rounded-full bg-amber-400/80" />
                  <span>{b}</span>
                </li>
              ))}
            </ul>
          )}

          {/* Interactive Feature Tabs Accordion synchronized with the 3D Monitor */}
          {currentMeta.features && (
            <div className="mt-4 md:mt-5 divide-y divide-white/[0.09] border-y border-white/[0.09]">
              {currentMeta.features.map((feat, idx) => {
                const isOpen = openFeatureId === feat.id;
                return (
                  <div key={feat.id} className="py-2 md:py-2.5">
                    <button
                      type="button"
                      onClick={() => handleSelectFeature(feat.id)}
                      aria-expanded={isOpen}
                      className="flex w-full items-center justify-between gap-3 text-left text-[13px] md:text-[13.5px] font-medium text-zinc-100 transition-colors hover:text-amber-200 focus:outline-none"
                    >
                      <span className="flex items-center gap-2.5 min-w-0">
                        <span
                          className={`font-mono text-[11px] shrink-0 transition-colors ${
                            isOpen ? 'text-amber-400' : 'text-zinc-500'
                          }`}
                        >
                          0{idx + 1}
                        </span>
                        <span className="truncate">{feat.title}</span>
                        {feat.badge && (
                          <span className="shrink-0 rounded bg-amber-400/15 px-1.5 py-0.5 font-mono text-[10px] font-semibold text-amber-300">
                            {feat.badge}
                          </span>
                        )}
                      </span>
                      <ChevronDown
                        className={`h-4 w-4 shrink-0 text-amber-300/80 transition-transform duration-300 ${
                          isOpen ? 'rotate-180' : ''
                        }`}
                      />
                    </button>
                    <div
                      className={`grid transition-all duration-300 ease-out ${
                        isOpen ? 'grid-rows-[1fr] opacity-100 mt-1.5' : 'grid-rows-[0fr] opacity-0'
                      }`}
                    >
                      <p className="overflow-hidden pl-6 text-xs md:text-[12.5px] leading-relaxed text-zinc-300/90">
                        {feat.description}
                      </p>
                    </div>
                  </div>
                );
              })}
            </div>
          )}

          {/* Latest Release Version & Direct Real .exe Download (Install Section) */}
          {isInstall && (
            <div className="mt-4 md:mt-5 space-y-3 border-t border-white/[0.1] pt-4">
              {releasesLoading ? (
                <div className="flex items-center gap-2 text-xs text-zinc-400 py-1">
                  <span className="h-1.5 w-1.5 animate-pulse rounded-full bg-amber-400" />
                  <span>{ui.loadingVersions}</span>
                </div>
              ) : (
                <div className="flex items-center justify-between text-xs text-zinc-400">
                  <div className="flex items-center gap-2">
                    <Package className="h-3.5 w-3.5 text-amber-300" />
                    <span>{ui.releaseVersion}</span>
                    {activeRelease?.tag && (
                      <span className="font-mono font-semibold text-zinc-400">
                        {activeRelease.tag}
                      </span>
                    )}
                  </div>
                  {activeRelease?.publishedAt && (
                    <span className="font-mono text-[11px] text-zinc-500">
                      {formatReleaseDate(activeRelease.publishedAt, ui.dateLocale)}
                    </span>
                  )}
                </div>
              )}

              {/* Direct Downloadable Installer File for Selected Version */}
              {primaryInstallerAsset && (
                <div>
                  <a
                    href={primaryInstallerAsset.downloadUrl}
                    download={primaryInstallerAsset.name}
                    onClick={() => triggerAssetDownload(primaryInstallerAsset)}
                    className="btn-tactile group flex w-full items-center justify-between gap-3 rounded-xl border border-amber-300/50 bg-amber-400 px-4 py-3 text-zinc-950 shadow-lg shadow-amber-500/15 transition-all hover:bg-amber-300"
                  >
                    <div className="min-w-0">
                      <div className="flex items-center gap-2 text-[13.5px] md:text-sm font-semibold">
                        <Download className="h-4 w-4 shrink-0" />
                        <span className="truncate">{primaryInstallerAsset.label}</span>
                      </div>
                      <div className="mt-0.5 truncate text-[11.5px] text-zinc-900/80">
                        {primaryInstallerAsset.subtitle}
                      </div>
                    </div>
                    <span className="shrink-0 rounded-md bg-zinc-950/12 px-2 py-1 font-mono text-[11px] font-semibold text-zinc-950">
                      {primaryInstallerAsset.sizeLabel || '.exe'}
                    </span>
                  </a>
                </div>
              )}

              {/* Subtle Download Confirmation */}
              {downloadedAsset && (
                <div className="flex items-center gap-2 rounded-lg border border-emerald-500/30 bg-emerald-500/10 px-3 py-2 text-xs text-emerald-200">
                  <CheckCircle2 className="h-4 w-4 shrink-0 text-emerald-400" />
                  <span className="truncate">
                    {ui.downloadStartedPrefix} <strong className="font-mono">{downloadedAsset}</strong> {ui.downloadStartedSuffix}
                  </span>
                </div>
              )}
            </div>
          )}

          {/* Team Contact Rows */}
          {currentMeta.team && (
            <div className="mt-4 md:mt-5 divide-y divide-white/[0.09] border-y border-white/[0.09]">
              {currentMeta.team.map((member) => (
                <div
                  key={member.name}
                  className="flex items-center justify-between gap-4 py-2.5 md:py-3"
                >
                  <div>
                    <div className="text-[13.5px] md:text-sm font-semibold text-zinc-100">
                      {member.name}
                    </div>
                    <div className="text-[11.5px] md:text-xs text-zinc-400">{member.role}</div>
                  </div>
                  <a
                    href={member.contactHref}
                    target="_blank"
                    rel="noopener noreferrer"
                    className="inline-flex items-center gap-1 text-xs font-medium text-amber-300 hover:text-amber-200 hover:underline underline-offset-4"
                  >
                    <span>{member.contactLabel}</span>
                    <ArrowUpRight className="h-3.5 w-3.5" />
                  </a>
                </div>
              ))}
            </div>
          )}

          {/* Interactive FAQ Accordion synchronized with 3D Notebook Page Turns */}
          {currentMeta.faq && (
            <div className="mt-4 md:mt-5 max-h-[42vh] overflow-y-auto pr-1.5 divide-y divide-white/[0.1] border-y border-white/[0.1]">
              {currentMeta.faq.map((item, idx) => {
                const isOpen = openFaqIndex === idx;
                return (
                  <div key={item.question} className="py-2.5 md:py-3">
                    <button
                      type="button"
                      onClick={() => handleSelectFaq(idx)}
                      aria-expanded={isOpen}
                      className="flex w-full items-center justify-between gap-3 text-left text-[13.5px] md:text-sm font-medium text-zinc-100 transition-colors hover:text-amber-200 focus:outline-none"
                    >
                      <span className="flex items-center gap-2.5">
                        <span
                          className={`font-mono text-[11px] transition-colors ${
                            isOpen ? 'text-amber-400' : 'text-zinc-500'
                          }`}
                        >
                          0{idx + 1}
                        </span>
                        <span>{item.question}</span>
                      </span>
                      <ChevronDown
                        className={`h-4 w-4 shrink-0 text-amber-300/80 transition-transform duration-300 ${
                          isOpen ? 'rotate-180' : ''
                        }`}
                      />
                    </button>
                    <div
                      className={`grid transition-all duration-300 ease-out ${
                        isOpen ? 'grid-rows-[1fr] opacity-100 mt-2' : 'grid-rows-[0fr] opacity-0'
                      }`}
                    >
                      <p className="overflow-hidden pl-6 text-xs md:text-[13px] leading-relaxed text-zinc-300/90">
                        {item.answer}
                      </p>
                    </div>
                  </div>
                );
              })}
            </div>
          )}

          {/* Actions (for Overview / Authors) */}
          {(currentMeta.primaryAction || currentMeta.secondaryAction) && (
            <div className={`${isTeam ? 'mt-3' : 'mt-4 md:mt-6'} flex flex-wrap items-center gap-2.5 md:gap-3`}>
              {currentMeta.primaryAction &&
                (currentMeta.primaryAction.navigateToIntent ? (
                  <button
                    type="button"
                    onClick={() =>
                      handleSelectIntent(currentMeta.primaryAction!.navigateToIntent!)
                    }
                    className="btn-tactile inline-flex items-center gap-2 rounded-xl bg-amber-400 px-4 py-2 md:px-5 md:py-2.5 text-[13px] md:text-sm font-semibold text-zinc-950 shadow-lg shadow-amber-500/20 hover:bg-amber-300"
                  >
                    {currentMeta.primaryAction.isDownload ? (
                      <Download className="h-4 w-4" />
                    ) : (
                      <ArrowUpRight className="h-4 w-4" />
                    )}
                    <span>{currentMeta.primaryAction.label}</span>
                  </button>
                ) : (
                  <a
                    href={currentMeta.primaryAction.href}
                    target={currentMeta.primaryAction.external ? '_blank' : undefined}
                    rel={currentMeta.primaryAction.external ? 'noopener noreferrer' : undefined}
                    className="btn-tactile inline-flex items-center gap-2 rounded-xl bg-amber-400 px-4 py-2 md:px-5 md:py-2.5 text-[13px] md:text-sm font-semibold text-zinc-950 shadow-lg shadow-amber-500/20 hover:bg-amber-300"
                  >
                    {currentMeta.primaryAction.isDownload ? (
                      <Download className="h-4 w-4" />
                    ) : (
                      <ArrowUpRight className="h-4 w-4" />
                    )}
                    <span>{currentMeta.primaryAction.label}</span>
                  </a>
                ))}

              {currentMeta.secondaryAction && (
                <a
                  href={currentMeta.secondaryAction.href}
                  target={currentMeta.secondaryAction.external ? '_blank' : undefined}
                  rel={currentMeta.secondaryAction.external ? 'noopener noreferrer' : undefined}
                  className="btn-tactile inline-flex items-center gap-1.5 rounded-xl border border-white/[0.16] bg-[#121722]/85 px-3.5 py-2 md:px-4 md:py-2.5 text-[13px] md:text-sm font-medium text-zinc-100 hover:border-white/30 hover:bg-[#1a2233]"
                >
                  <span>{currentMeta.secondaryAction.label}</span>
                  <ArrowUpRight className="h-3.5 w-3.5 text-zinc-400" />
                </a>
              )}
            </div>
          )}
        </div>
      </section>

      {/* Minimalist Vertical Right-Side Dot Rail with Scroll Progress Track */}
      <nav
        aria-label={ui.navAria}
        onMouseEnter={() => {
          navHoveredRef.current = true;
        }}
        onMouseLeave={() => {
          navHoveredRef.current = false;
        }}
        className="fixed right-3.5 sm:right-5 lg:right-7 top-[24%] md:top-1/2 z-30 -translate-y-1/2 flex flex-col items-end"
      >
        <div className="relative flex flex-col items-end gap-3 md:gap-3.5">
          {/* Vertical progress track spanning center-to-center between first and last dot */}
          <div
            aria-hidden="true"
            className="pointer-events-none absolute top-3 bottom-3 md:top-3.5 md:bottom-3.5 right-[5px] z-0 w-[2px] rounded-full bg-white/15"
          >
            {/* Already-scrolled amber fill (60fps RAF-smoothed) */}
            <div
              ref={progressFillRef}
              className="w-full rounded-full bg-amber-400/80"
              style={{ height: '0%' }}
            />
            {/* Traveling yellow liquid droplet that glides along the line and merges into section dots */}
            <div
              ref={progressDotRef}
              className="absolute left-1/2 h-3 w-2.5 rounded-full bg-amber-300 shadow-[0_0_12px_rgba(251,191,36,0.95)] will-change-transform"
              style={{ top: '0%', opacity: 0, transform: 'translate(-50%, -50%) scale(1, 1)' }}
            />
          </div>

          {STUDIO_INTENTS.map((rawIntent, idx) => {
          const intent = getLocalizedIntent(rawIntent, locale);
          const isActive = intent.id === activeIntent;
          return (
            <button
              key={intent.id}
              type="button"
              onClick={() => handleSelectIntent(intent.id)}
              aria-current={isActive ? 'step' : undefined}
              className="group relative z-20 flex h-6 md:h-7 items-center gap-2.5 md:gap-3 focus:outline-none"
            >
              <span
                className={`rounded-full border px-2.5 py-0.5 md:px-3 md:py-1 text-[11px] md:text-xs font-medium transition-all duration-200 ${
                  isActive
                    ? 'translate-x-0 opacity-100 border-white/[0.14] bg-[#0b101a]/92 text-zinc-100 shadow-lg'
                    : 'translate-x-2 opacity-0 pointer-events-none border-white/[0.1] bg-[#0b101a]/88 text-zinc-300 group-hover:translate-x-0 group-hover:opacity-100'
                }`}
              >
                {intent.label}
              </span>

              <span className="relative z-20 flex h-3 w-3 shrink-0 items-center justify-center">
                <svg
                  aria-hidden="true"
                  viewBox="0 0 22 22"
                  className="pointer-events-none absolute left-1/2 top-1/2 h-[22px] w-[22px] -translate-x-1/2 -translate-y-1/2 -rotate-90 overflow-visible"
                >
                  <circle
                    ref={(el) => {
                      cooldownRingRefs.current[idx] = el;
                    }}
                    cx="11"
                    cy="11"
                    r="8.5"
                    fill="none"
                    stroke="rgba(251, 191, 36, 0.88)"
                    strokeWidth="1.6"
                    strokeLinecap="round"
                    strokeDasharray="53.4"
                    strokeDashoffset="0"
                    style={{ opacity: 0, transformOrigin: 'center', transition: 'opacity 120ms ease-out' }}
                  />
                </svg>
                <span
                  ref={(el) => {
                    railDotRefs.current[idx] = el;
                  }}
                  className="relative z-20 h-2.5 w-2.5 rounded-full border will-change-transform"
                  style={{
                    backgroundColor: idx === 0 ? '#fbbf24' : '#090d14',
                    borderColor: idx === 0 ? 'rgba(251, 191, 36, 1)' : 'rgba(255, 255, 255, 0.45)',
                    transform: idx === 0 ? 'scale(1.25)' : 'scale(1)',
                    boxShadow: idx === 0 ? '0 0 12px rgba(242, 180, 88, 0.85)' : 'none',
                  }}
                />
              </span>
            </button>
          );
        })}
        </div>
        {activeIntent === 'faq' && (
          <div className="mt-3 flex items-center gap-2.5">
            {showReturnTopHint && (
              <span className="rounded-full border border-amber-400/25 bg-[#0b101a]/95 px-2.5 py-1 text-[11px] font-medium text-amber-200 shadow-lg">
                {ui.returnTopHint}
              </span>
            )}
            <button
              type="button"
              onClick={() => {
                setShowReturnTopHint(false);
                try {
                  window.sessionStorage.setItem('dd_studio_top_hint_seen', '1');
                } catch {
                  // Ignore storage errors
                }
                handleSelectIntent('overview');
              }}
              aria-label={ui.returnTopHint}
              className="group flex h-6 w-6 items-center justify-center rounded-full border border-amber-400/50 bg-[#0b101a]/90 text-amber-300 shadow-md transition-colors duration-200 hover:border-amber-300 hover:bg-amber-400/20"
            >
              <ArrowUp className="h-3.5 w-3.5 transition-transform duration-200 group-hover:-translate-y-0.5" />
            </button>
          </div>
        )}
      </nav>

      {/* First-Visit Eco Lighting Mode Hint Popup positioned above the 3D Wall Switch */}
      {sceneReady && showLightsHint && (
        <div
          ref={lightsHintRef}
          role="status"
          style={{ opacity: 0, left: 0, top: 0 }}
          className="fixed z-40 w-[min(310px,calc(100vw-2rem))] rounded-2xl border border-amber-400/30 bg-[#0b101a]/95 p-3.5 text-zinc-100 shadow-2xl shadow-black/70 transition-opacity duration-200 will-change-transform"
        >
          <div className="flex items-start gap-2.5">
            <div className="mt-0.5 flex h-7 w-7 shrink-0 items-center justify-center rounded-lg bg-amber-400/15 text-amber-300">
              <Lightbulb className="h-4 w-4" />
            </div>
            <div className="min-w-0 flex-1">
              <div className="flex items-center justify-between gap-2">
                <p className="text-xs font-semibold text-zinc-100">{ui.lightsHintTitle}</p>
                <button
                  type="button"
                  onClick={dismissLightsHint}
                  aria-label="Close"
                  className="rounded-md p-0.5 text-zinc-400 transition-colors hover:bg-white/10 hover:text-white"
                >
                  <X className="h-3.5 w-3.5" />
                </button>
              </div>
              <p className="mt-1 text-[11.5px] leading-relaxed text-zinc-300/90">
                {ui.lightsHintBody}
              </p>
              <button
                type="button"
                onClick={handleTurnLightsOnFromHint}
                className="mt-2.5 inline-flex items-center gap-1.5 rounded-lg border border-amber-400/40 bg-amber-400/15 px-2.5 py-1 text-[11px] font-semibold text-amber-200 transition-colors hover:bg-amber-400/25"
              >
                <Lightbulb className="h-3 w-3" />
                <span>{ui.lightsHintTurnOn}</span>
              </button>
            </div>
          </div>
          {/* Downward pointer arrow pointing at the 3D wall switch */}
          <span
            aria-hidden="true"
            className="pointer-events-none absolute -bottom-1.5 left-1/2 h-3 w-3 -translate-x-1/2 rotate-45 border-b border-r border-amber-400/30 bg-[#0b101a]/95"
          />
        </div>
      )}

      {/* Zero-Lag, Zero-Re-Render Floating Cursor Micro-Cue (no backdrop-blur over WebGL) */}
      <div
        ref={hoverPillRef}
        aria-hidden="true"
        style={{ opacity: 0 }}
        className="pointer-events-none fixed left-0 top-0 z-40 hidden md:flex items-center gap-1.5 rounded-full border border-white/[0.16] bg-[#0a0f18]/94 px-2.5 py-1 text-[11px] font-medium text-zinc-100 shadow-lg will-change-transform transition-opacity duration-150"
      >
        <span className="h-1.5 w-1.5 rounded-full bg-amber-400" />
        <span ref={hoverPillLabelRef} />
      </div>
    </div>
  );
};
