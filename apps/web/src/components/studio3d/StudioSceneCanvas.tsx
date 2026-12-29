'use client';

import React, { useEffect, useRef, useState, useCallback } from 'react';
import { ArrowUpRight, ArrowUp, Download, ChevronDown, ChevronLeft, ChevronRight, CheckCircle2, Package, Lightbulb, X, Smartphone, Send, Monitor, Copy, Check, MessageSquare } from 'lucide-react';
import type { ReleaseAssetItem, ReleaseVersionItem } from '@/app/api/releases/route';
import { STUDIO_INTENTS, StudioIntentId } from './types';
import { getLocalizedIntent, STUDIO_UI_COPY, StudioLocale } from './i18n';
import { mountApartmentStudio, StudioAnchorProjection, StudioLoadStage, StudioSceneController } from './apartmentScene';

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
  const railVelRef = useRef<number>(0);
  const progressFillRef = useRef<HTMLDivElement | null>(null);
  const progressDotRef = useRef<HTMLDivElement | null>(null);
  const railDotRefs = useRef<Array<HTMLSpanElement | null>>([]);
  const horizProgressFillRef = useRef<HTMLDivElement | null>(null);
  const horizProgressDotRef = useRef<HTMLDivElement | null>(null);
  const horizRailDotRefs = useRef<Array<HTMLSpanElement | null>>([]);
  const cooldownRingRefs = useRef<Array<SVGCircleElement | null>>([]);
  const lightsHintRef = useRef<HTMLDivElement | null>(null);
  const phoneHintRef = useRef<HTMLDivElement | null>(null);
  const phoneBlurRef = useRef<HTMLDivElement | null>(null);
  const phoneScreenBoxRef = useRef<HTMLDivElement | null>(null);
  const sectionLayerRef = useRef<HTMLElement | null>(null);
  const messageInputRef = useRef<HTMLTextAreaElement | null>(null);
  const lineRetractRef = useRef<number>(1);
  const lastLineTickRef = useRef<number>(0);
  const phoneOpenRef = useRef<boolean>(false);
  const phoneFlyTRef = useRef<number>(0);
  const frameExitLockUntilRef = useRef<number>(0);
  const introHoverLockRef = useRef<boolean>(false);
  const faqWrapperRef = useRef<HTMLDivElement | null>(null);
  const hoverStateRef = useRef<{
    phone: boolean;
    sw: boolean;
    lightsOn: boolean;
    authorLabel: string | null;
    intent: StudioIntentId | null;
  }>({ phone: false, sw: false, lightsOn: false, authorLabel: null, intent: null });
  const faqListRef = useRef<HTMLDivElement | null>(null);
  const featuresListRef = useRef<HTMLDivElement | null>(null);
  const accordionScrollTimerRef = useRef<number | null>(null);
  const phoneSubmitTimerRef = useRef<number | null>(null);
  const phoneBlurResetTimerRef = useRef<number | null>(null);
  const prevSmoothRef = useRef<number>(0);
  const pendingLockIdxRef = useRef<number | null>(null);
  const linesIntroStartRef = useRef<number | null>(null);
  const linesIntroDoneRef = useRef<boolean>(false);
  const pointerStartRef = useRef<{ x: number; y: number } | null>(null);
  const cursorVortexRef = useRef<SVGGElement | null>(null);
  const vortexOuterRef = useRef<SVGCircleElement | null>(null);
  const vortexInnerRef = useRef<SVGCircleElement | null>(null);
  const initialLightsOnRef = useRef<boolean>(false);
  const initialRestoredRef = useRef<boolean>(false);

  const [locale, setLocale] = useState<StudioLocale>('uk');
  const [activeIntent, setActiveIntent] = useState<StudioIntentId>('overview');
  const [openFaqIndex, setOpenFaqIndex] = useState(0);
  const [openFeatureId, setOpenFeatureId] = useState<string>('interview');
  const [loadProgress, setLoadProgress] = useState(0);
  const [loadStage, setLoadStage] = useState<StudioLoadStage>('ibl');
  const loaderTargetProgressRef = useRef(12);
  const loaderDisplayProgressRef = useRef(0);
  const sceneFinishedRef = useRef(false);
  const revealTriggeredRef = useRef(false);
  const [isFirstVisit, setIsFirstVisit] = useState(true);
  const [sceneReady, setSceneReady] = useState(false);
  const [preloaderGone, setPreloaderGone] = useState(false);
  const [showLightsHint, setShowLightsHint] = useState(false);
  const [showReturnTopHint, setShowReturnTopHint] = useState(false);
  const [showPhoneHint, setShowPhoneHint] = useState(false);
  const showPhoneHintRef = useRef<boolean>(false);
  const [showTeamHint, setShowTeamHint] = useState(false);
  const [focusedAuthorIdx, setFocusedAuthorIdx] = useState<number | null>(null);
  const focusedAuthorIdxRef = useRef<number | null>(null);
  const [contactModalOpen, setContactModalOpen] = useState(false);
  const contactModalOpenRef = useRef<boolean>(false);
  const [phoneOpen, setPhoneOpen] = useState(false);
  const [phoneArrived, setPhoneArrived] = useState(false);
  const [phoneSubmitting, setPhoneSubmitting] = useState(false);
  const [phoneSubmitStatus, setPhoneSubmitStatus] = useState<'idle' | 'success' | 'error'>('idle');
  const [contactDraft, setContactDraft] = useState({
    name: '',
    email: '',
    subject: '',
    message: '',
  });

  // Live GitHub Releases & Version Picker state
  const [releases, setReleases] = useState<ReleaseVersionItem[]>([]);
  const [releasesLoading, setReleasesLoading] = useState(true);
  const [selectedTag, setSelectedTag] = useState<string>('');
  const [downloadedAsset, setDownloadedAsset] = useState<string | null>(null);
  const [isWindowsDesktop, setIsWindowsDesktop] = useState(true);
  const [linkCopied, setLinkCopied] = useState(false);

  const checkWindowsDesktop = useCallback(() => {
    if (typeof window === 'undefined') return true;
    const ua = navigator.userAgent || '';
    const isMobileUa = /Android|webOS|iPhone|iPad|iPod|BlackBerry|IEMobile|Opera Mini/i.test(ua);
    const platform =
      (navigator as Navigator & { userAgentData?: { platform?: string } }).userAgentData?.platform ||
      navigator.platform ||
      '';
    const isWin = /Win/i.test(platform) || /Windows/i.test(ua);
    return isWin && !isMobileUa && window.innerWidth > 900;
  }, []);

  useEffect(() => {
    setIsWindowsDesktop(checkWindowsDesktop());
    const onWinResize = () => setIsWindowsDesktop(checkWindowsDesktop());
    window.addEventListener('resize', onWinResize);
    return () => window.removeEventListener('resize', onWinResize);
  }, [checkWindowsDesktop]);

  const handleCopyDownloadLink = useCallback(async (urlToCopy: string) => {
    try {
      await navigator.clipboard.writeText(urlToCopy);
      setLinkCopied(true);
      window.setTimeout(() => setLinkCopied(false), 2400);
    } catch {
      // Fallback ignored if clipboard blocked
    }
  }, []);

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
    if (!initialRestoredRef.current) return;
    syncUrlSection(activeIntent);
  }, [activeIntent, syncUrlSection]);

  const updateHoverPill = useCallback(() => {
    const pill = hoverPillRef.current;
    const lbl = hoverPillLabelRef.current;
    if (!pill || !lbl) return;
    const hs = hoverStateRef.current;
    if (hs.sw) {
      lbl.textContent =
        localeRef.current === 'uk'
          ? `Світло в кімнаті: ${hs.lightsOn ? 'УВІМК' : 'ВИМК'} (вимкніть, якщо низький FPS)`
          : `Room Lights: ${hs.lightsOn ? 'ON' : 'OFF'} (turn off if FPS drops)`;
      pill.style.opacity = '1';
      return;
    }
    if (hs.authorLabel) {
      lbl.textContent = hs.authorLabel;
      pill.style.opacity = '1';
      return;
    }
    if (hs.phone) {
      lbl.textContent = localeRef.current === 'uk' ? 'ЗВʼЯЗОК З НАМИ' : 'CONTACT US';
      pill.style.opacity = '1';
      return;
    }
    if (hs.intent && hs.intent !== activeIntentRef.current) {
      const rawMeta = STUDIO_INTENTS.find((i) => i.id === hs.intent) ?? null;
      const meta = rawMeta ? getLocalizedIntent(rawMeta, localeRef.current) : null;
      if (meta) {
        lbl.textContent = meta.hoverLabel;
        pill.style.opacity = '1';
        return;
      }
    }
    pill.style.opacity = '0';
  }, []);

  const closePhoneOverlay = useCallback(() => {
    if (phoneSubmitTimerRef.current) {
      window.clearTimeout(phoneSubmitTimerRef.current);
      phoneSubmitTimerRef.current = null;
    }
    if (phoneBlurResetTimerRef.current) {
      window.clearTimeout(phoneBlurResetTimerRef.current);
      phoneBlurResetTimerRef.current = null;
    }
    phoneOpenRef.current = false;
    contactModalOpenRef.current = false;
    setPhoneOpen(false);
    setContactModalOpen(false);
    setPhoneArrived(false);
    setPhoneSubmitStatus('idle');
    try {
      window.sessionStorage.removeItem('dd_studio_phone_open');
    } catch {
      // Ignore storage errors
    }
    controllerRef.current?.setPhoneScreenBlack(false);
    controllerRef.current?.setPhoneOpen(false);
    phoneBlurResetTimerRef.current = window.setTimeout(() => {
      phoneBlurResetTimerRef.current = null;
      if (phoneOpenRef.current) return;
      const blurEl = phoneBlurRef.current;
      if (blurEl) {
        blurEl.style.opacity = '0';
        blurEl.style.pointerEvents = 'none';
        blurEl.style.backdropFilter = 'none';
        blurEl.style.clipPath = 'none';
      }
      if (sectionLayerRef.current) {
        sectionLayerRef.current.style.opacity = '';
        sectionLayerRef.current.style.transitionDuration = '';
        sectionLayerRef.current.style.clipPath = 'none';
      }
    }, 750);
  }, []);

  const handleSelectIntent = useCallback(
    (intentId: StudioIntentId) => {
      if (phoneOpenRef.current) {
        closePhoneOverlay();
      }
      activeIntentRef.current = intentId;
      setActiveIntent(intentId);
      if (hoverPillRef.current) hoverPillRef.current.style.opacity = '0';
      syncScrollToIntent(intentId);
      controllerRef.current?.focusIntent(intentId);
    },
    [closePhoneOverlay, syncScrollToIntent]
  );

  const scrollAccordionItemIntoView = useCallback(
    (listEl: HTMLDivElement | null, itemEl: HTMLElement | null) => {
      if (!listEl || !itemEl) return;
      if (accordionScrollTimerRef.current) {
        window.clearTimeout(accordionScrollTimerRef.current);
      }
      accordionScrollTimerRef.current = window.setTimeout(() => {
        accordionScrollTimerRef.current = null;
        const listRect = listEl.getBoundingClientRect();
        const itemRect = itemEl.getBoundingClientRect();
        const overflowTop = itemRect.top - listRect.top - 4;
        const overflowBottom = itemRect.bottom - listRect.bottom + 8;
        if (overflowTop < 0) {
          listEl.scrollBy({ top: overflowTop, behavior: 'smooth' });
        } else if (overflowBottom > 0) {
          const maxScroll = Math.max(0, itemRect.top - listRect.top - 4);
          listEl.scrollBy({ top: Math.min(overflowBottom, maxScroll), behavior: 'smooth' });
        }
      }, 260);
    },
    []
  );

  const handleSelectFaq = useCallback(
    (idx: number, itemEl?: HTMLElement | null) => {
      setOpenFaqIndex(idx);
      controllerRef.current?.setFaqPage(idx);
      scrollAccordionItemIntoView(faqListRef.current, itemEl ?? null);
    },
    [scrollAccordionItemIntoView]
  );

  const handleSelectFeature = useCallback(
    (featureId: string, itemEl?: HTMLElement | null) => {
      setOpenFeatureId(featureId);
      controllerRef.current?.setFeaturePreview(featureId);
      scrollAccordionItemIntoView(featuresListRef.current, itemEl ?? null);
    },
    [scrollAccordionItemIntoView]
  );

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
      } else {
        const sysLang = (navigator.language || 'uk').toLowerCase();
        const detected: StudioLocale = sysLang.startsWith('uk') ? 'uk' : 'en';
        localeRef.current = detected;
        setLocale(detected);
      }
      const visited = window.localStorage.getItem('dd_studio_visited') === '1';
      setIsFirstVisit(!visited);
      const savedLights = window.localStorage.getItem('dd_studio_lights_on');
      const lightsOn = savedLights === 'true';
      initialLightsOnRef.current = lightsOn;
      const hintSeen = window.localStorage.getItem('dd_studio_lights_hint_seen') === '1';
      if (!lightsOn && !hintSeen) {
        setShowLightsHint(true);
      }
      const savedDraft = window.sessionStorage.getItem('dd_studio_contact_draft');
      if (savedDraft) {
        const parsed = JSON.parse(savedDraft) as Partial<typeof contactDraft>;
        setContactDraft({
          name: parsed.name ?? '',
          email: parsed.email ?? '',
          subject: parsed.subject ?? '',
          message: parsed.message ?? '',
        });
      }
    } catch {
      // Ignore storage errors
    }
  }, []);

  useEffect(() => {
    if (activeIntent !== 'faq') return;
    if (typeof window !== 'undefined' && window.innerWidth <= 900) {
      setShowReturnTopHint(false);
      return;
    }
    try {
      if (window.localStorage.getItem('dd_studio_top_hint_seen') !== '1') {
        setShowReturnTopHint(true);
      }
    } catch {
      // Ignore storage errors
    }
  }, [activeIntent]);

  useEffect(() => {
    if (activeIntent !== 'team') {
      setShowTeamHint(false);
      return;
    }
    try {
      if (window.localStorage.getItem('dd_studio_team_hint_seen') !== '1') {
        setShowTeamHint(true);
      }
    } catch {
      // Ignore storage errors
    }
  }, [activeIntent]);

  const dismissTeamHint = useCallback(() => {
    setShowTeamHint(false);
    try {
      window.localStorage.setItem('dd_studio_team_hint_seen', '1');
    } catch {
      // Ignore storage errors
    }
  }, []);

  useEffect(() => {
    if (activeIntent !== 'authors') {
      if (phoneOpenRef.current || contactModalOpenRef.current) {
        closePhoneOverlay();
      }
      showPhoneHintRef.current = false;
      setShowPhoneHint(false);
      controllerRef.current?.setPhoneHintActive(false);
      return;
    }
    if (typeof window !== 'undefined' && window.innerWidth <= 900) {
      showPhoneHintRef.current = false;
      setShowPhoneHint(false);
      controllerRef.current?.setPhoneHintActive(false);
      return;
    }
    try {
      const seen = window.localStorage.getItem('dd_studio_phone_hint_seen') === '1';
      const phoneWasOpen = window.sessionStorage.getItem('dd_studio_phone_open') === '1';
      if (!seen && !phoneWasOpen) {
        showPhoneHintRef.current = true;
        setShowPhoneHint(true);
        controllerRef.current?.setPhoneHintActive(true);
      }
    } catch {
      // Ignore storage errors
    }
  }, [activeIntent, closePhoneOverlay]);

  const dismissPhoneHint = useCallback(() => {
    showPhoneHintRef.current = false;
    setShowPhoneHint(false);
    controllerRef.current?.setPhoneHintActive(false);
    try {
      window.localStorage.setItem('dd_studio_phone_hint_seen', '1');
    } catch {
      // Ignore storage errors
    }
  }, []);

  const updateContactField = useCallback(
    (field: 'name' | 'email' | 'subject' | 'message', value: string) => {
      setContactDraft((prev) => {
        const next = { ...prev, [field]: value };
        try {
          window.sessionStorage.setItem('dd_studio_contact_draft', JSON.stringify(next));
        } catch {
          // Ignore storage errors
        }
        return next;
      });
    },
    []
  );

  const handleContactSubmit = useCallback(
    async (e: React.FormEvent) => {
      e.preventDefault();
      if (phoneSubmitting || phoneSubmitStatus !== 'idle') return;
      if (!contactDraft.name.trim() || !contactDraft.email.trim() || !contactDraft.message.trim()) {
        return;
      }
      setPhoneSubmitting(true);
      let ok = false;
      try {
        const res = await fetch('/api/contact', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(contactDraft),
        });
        const data = (await res.json().catch(() => ({}))) as {
          ok?: boolean;
          fallbackClient?: boolean;
          accessKey?: string;
        };
        if (res.ok && data.ok === true) {
          ok = true;
        } else if (data.fallbackClient && data.accessKey) {
          const w3Res = await fetch('https://api.web3forms.com/submit', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json', Accept: 'application/json' },
            body: JSON.stringify({
              access_key: data.accessKey,
              name: contactDraft.name.trim(),
              email: contactDraft.email.trim(),
              replyto: contactDraft.email.trim(),
              subject:
                contactDraft.subject.trim() ||
                `Dev Dialogue Contact from ${contactDraft.name.trim()}`,
              message: `From: ${contactDraft.name.trim()} <${contactDraft.email.trim()}>\n\n${contactDraft.message.trim()}`,
            }),
          });
          const w3Data = (await w3Res.json().catch(() => ({}))) as { success?: boolean };
          ok = w3Res.ok && w3Data.success === true;
        }
      } catch {
        ok = false;
      } finally {
        setPhoneSubmitting(false);
        controllerRef.current?.setPhoneScreenBlack(true);
        if (ok) {
          setPhoneSubmitStatus('success');
          try {
            window.sessionStorage.removeItem('dd_studio_contact_draft');
          } catch {
            // Ignore storage errors
          }
          setContactDraft({ name: '', email: '', subject: '', message: '' });
          if (phoneSubmitTimerRef.current) window.clearTimeout(phoneSubmitTimerRef.current);
          phoneSubmitTimerRef.current = window.setTimeout(() => {
            closePhoneOverlay();
          }, 3000);
        } else {
          setPhoneSubmitStatus('error');
        }
      }
    },
    [closePhoneOverlay, contactDraft, phoneSubmitStatus, phoneSubmitting]
  );

  const dismissLightsHint = useCallback(() => {
    setShowLightsHint(false);
    try {
      window.localStorage.setItem('dd_studio_lights_hint_seen', '1');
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
      if (phoneOpenRef.current && e.target instanceof HTMLTextAreaElement) {
        return;
      }
      if (window.innerWidth <= 900) {
        if (e.target instanceof Element && e.target.closest('[data-allow-touch-scroll="true"]')) {
          return;
        }
        e.preventDefault();
        return;
      }
      if (
        phoneOpenRef.current ||
        pendingLockIdxRef.current !== null ||
        performance.now() < scrollLockUntilRef.current
      ) {
        e.preventDefault();
      }
    };

    const handleScroll = () => {
      if (programmaticScrollRef.current || !controller) return;
      if (window.innerWidth <= 900) return;
      const now = performance.now();
      if (phoneOpenRef.current || pendingLockIdxRef.current !== null || now < scrollLockUntilRef.current) {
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
      if (e.key === 'Escape') {
        if (contactModalOpenRef.current) {
          e.preventDefault();
          closePhoneOverlay();
          return;
        }
        if (phoneOpenRef.current) {
          e.preventDefault();
          closePhoneOverlay();
          return;
        }
        if (phoneFlyTRef.current > 0.005) {
          e.preventDefault();
          return;
        }
        if (performance.now() < frameExitLockUntilRef.current) {
          e.preventDefault();
          return;
        }
        if (focusedAuthorIdxRef.current !== null) {
          e.preventDefault();
          controllerRef.current?.focusAuthorFrame(null);
          return;
        }
        if (activeIntentRef.current !== 'overview') {
          e.preventDefault();
          if (activeIntentRef.current === 'faq') {
            setShowReturnTopHint(false);
            try {
              window.localStorage.setItem('dd_studio_top_hint_seen', '1');
            } catch {
              // Ignore storage errors
            }
          }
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
      }
      if (e.key !== 'ArrowRight' && e.key !== 'ArrowLeft') return;
      if (focusedAuthorIdxRef.current !== null) {
        e.preventDefault();
        const curFrame = focusedAuthorIdxRef.current;
        const nextFrame = e.key === 'ArrowRight' ? (curFrame + 1) % 4 : (curFrame - 1 + 4) % 4;
        controllerRef.current?.focusAuthorFrame(nextFrame);
        return;
      }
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
      const omega = 10.5;
      const diff = target - cur;
      let vel = railVelRef.current + (diff * omega * omega - 2 * omega * railVelRef.current) * dt;
      let next = cur + vel * dt;
      if (Math.abs(target - next) < 0.00025 && Math.abs(vel) < 0.001) {
        next = target;
        vel = 0;
      }
      railVelRef.current = vel;
      const velocity = Math.abs(vel);
      prevSmoothRef.current = next;
      smoothProgressRef.current = next;

      if (progressFillRef.current) {
        progressFillRef.current.style.height = `${(next * 100).toFixed(3)}%`;
      }
      if (horizProgressFillRef.current) {
        horizProgressFillRef.current.style.width = `${(next * 100).toFixed(3)}%`;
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
        const hDotEl = horizRailDotRefs.current[i];
        if (!dotEl && !hDotEl) continue;

        const rawArrive = Math.max(0, 1 - dist / 0.055);
        const arrive = rawArrive * rawArrive * (3 - 2 * rawArrive);
        const passed = next > stop;

        const applyDotStyle = (el: HTMLSpanElement | null, isHoriz: boolean) => {
          if (!el) return;
          if (arrive > 0.005) {
            // Smoothly blend from base (unreached or passed) into full glowing amber
            const baseR = passed ? 107 : isHoriz ? 13 : 9;
            const baseG = passed ? 78 : isHoriz ? 20 : 13;
            const baseB = passed ? 27 : isHoriz ? 32 : 20;
            const r = Math.round(baseR + (251 - baseR) * arrive);
            const g = Math.round(baseG + (191 - baseG) * arrive);
            const b = Math.round(baseB + (36 - baseB) * arrive);

            el.style.backgroundColor = `rgb(${r}, ${g}, ${b})`;
            el.style.borderColor = `rgba(251, 191, 36, ${(0.55 + 0.45 * arrive).toFixed(3)})`;
            el.style.transform = `scale(${(1 + 0.25 * arrive).toFixed(3)})`;
            el.style.boxShadow = `0 0 ${((isHoriz ? 10 : 12) * arrive).toFixed(1)}px rgba(242, 180, 88, ${(0.85 * arrive).toFixed(3)})`;
          } else if (passed) {
            el.style.backgroundColor = '#6b4e1b';
            el.style.borderColor = 'rgba(251, 191, 36, 0.8)';
            el.style.transform = 'scale(1)';
            el.style.boxShadow = 'none';
          } else {
            el.style.backgroundColor = isHoriz ? '#0d1420' : '#090d14';
            el.style.borderColor = isHoriz ? 'rgba(255, 255, 255, 0.55)' : 'rgba(255, 255, 255, 0.45)';
            el.style.transform = 'scale(1)';
            el.style.boxShadow = 'none';
          }
        };

        applyDotStyle(dotEl, false);
        applyDotStyle(hDotEl, true);
      }

      const fadeIn = Math.min(1, Math.max(0, (minDist - 0.0015) / 0.016));
      const nearSection = 1 - Math.min(1, minDist / 0.048);
      const stretchLong = 1 + Math.min(1.15, velocity * 0.65) + nearSection * 0.55;
      const squashCross = Math.max(0.56, 1 - Math.min(0.35, velocity * 0.18) - nearSection * 0.2);

      if (progressDotRef.current) {
        progressDotRef.current.style.top = `${(next * 100).toFixed(3)}%`;
        progressDotRef.current.style.opacity = fadeIn.toFixed(3);
        progressDotRef.current.style.transform = `translate(-50%, -50%) scale(${squashCross.toFixed(3)}, ${stretchLong.toFixed(3)})`;
      }
      if (horizProgressDotRef.current) {
        horizProgressDotRef.current.style.left = `${(next * 100).toFixed(3)}%`;
        horizProgressDotRef.current.style.opacity = fadeIn.toFixed(3);
        horizProgressDotRef.current.style.transform = `translate(-50%, -50%) scale(${stretchLong.toFixed(3)}, ${squashCross.toFixed(3)})`;
      }
      progressRaf = window.requestAnimationFrame(tickProgressRail);
    };
    progressRaf = window.requestAnimationFrame(tickProgressRail);

    const handleResize = () => {
      if (window.innerWidth <= 900) {
        setShowReturnTopHint(false);
        return;
      }
      syncScrollToIntent(activeIntentRef.current);
    };

    window.addEventListener('pointermove', handlePointerMove, { passive: true });
    document.addEventListener('pointerleave', handlePointerLeave);
    window.addEventListener('wheel', handleWheel, { passive: false });
    window.addEventListener('scroll', handleScroll, { passive: true });
    window.addEventListener('resize', handleResize);
    window.addEventListener('keydown', handleKeyDown);

    // Smoothly interpolate displayed progress bar so cached/fast loads glide evenly instead of jumping to 88%/100%.
    loaderTargetProgressRef.current = 12;
    loaderDisplayProgressRef.current = 0;
    sceneFinishedRef.current = false;
    revealTriggeredRef.current = false;
    let loaderProgressRaf = 0;
    let lastProgressTs = performance.now();

    const triggerFastReveal = () => {
      if (disposed || revealTriggeredRef.current) return;
      revealTriggeredRef.current = true;
      revealTimer = window.setTimeout(() => {
        if (disposed) return;
        setSceneReady(true);
        unmountTimer = window.setTimeout(() => {
          if (disposed) return;
          setPreloaderGone(true);
          controllerRef.current?.onLoaderHidden();
        }, 520);
      }, 60);
    };

    const tickProgress = (ts: number) => {
      if (disposed || revealTriggeredRef.current) return;
      const dt = Math.min(0.05, Math.max(0.001, (ts - lastProgressTs) / 1000));
      lastProgressTs = ts;
      const target = loaderTargetProgressRef.current;
      const cur = loaderDisplayProgressRef.current;
      if (cur < target) {
        // Gentle capped speed so the bar always fills fluidly even if the scene finishes in <200ms
        const maxStep = sceneFinishedRef.current ? 115 * dt : 70 * dt;
        const easedStep = Math.max(12 * dt, (target - cur) * 6.5 * dt);
        const next = Math.min(target, cur + Math.min(maxStep, easedStep));
        loaderDisplayProgressRef.current = next;
        const rounded = Math.round(next);
        setLoadProgress((prev) => (prev === rounded ? prev : rounded));
      }
      if (sceneFinishedRef.current && loaderDisplayProgressRef.current >= 99.6) {
        loaderDisplayProgressRef.current = 100;
        setLoadProgress(100);
        setLoadStage('ready');
        triggerFastReveal();
        return;
      }
      loaderProgressRaf = window.requestAnimationFrame(tickProgress);
    };
    loaderProgressRaf = window.requestAnimationFrame(tickProgress);

    const fallbackTimer = window.setTimeout(() => {
      loaderTargetProgressRef.current = 100;
      sceneFinishedRef.current = true;
      setLoadStage('ready');
    }, 18000);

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
              window.localStorage.setItem('dd_studio_lights_hint_seen', '1');
            } catch {
              // Ignore storage errors
            }
            setShowLightsHint(false);
          },
          onPhoneProject: ({ x, y, visible }) => {
            const el = phoneHintRef.current;
            if (!el) return;
            if (!visible) {
              el.style.opacity = '0';
              el.style.pointerEvents = 'none';
            } else {
              const clampedX = Math.max(160, Math.min(window.innerWidth - 160, x));
              const clampedY = Math.max(150, y - 16);
              el.style.transform = `translate3d(${clampedX}px, ${clampedY}px, 0) translate(-50%, -100%)`;
              el.style.opacity = '1';
              el.style.pointerEvents = 'auto';
            }
          },
          onPhoneOpenChange: (open, arrived) => {
            phoneOpenRef.current = open;
            setPhoneOpen(open);
            setPhoneArrived(arrived);
            if (open) {
              try {
                window.sessionStorage.setItem('dd_studio_phone_open', '1');
              } catch {
                // Ignore storage errors
              }
              if (sectionLayerRef.current) {
                sectionLayerRef.current.style.transitionDuration = '140ms';
                sectionLayerRef.current.style.opacity = '0';
              }
              if (phoneBlurResetTimerRef.current) {
                window.clearTimeout(phoneBlurResetTimerRef.current);
                phoneBlurResetTimerRef.current = null;
              }
              if (hoverPillRef.current) {
                hoverPillRef.current.style.opacity = '0';
              }
              showPhoneHintRef.current = false;
              setShowPhoneHint(false);
              controllerRef.current?.setPhoneHintActive(false);
              try {
                window.localStorage.setItem('dd_studio_phone_hint_seen', '1');
              } catch {
                // Ignore storage errors
              }
            }
          },
          onPhoneFlyFrame: (flyT, bodyRect, screenRect) => {
            phoneFlyTRef.current = flyT <= 0.005 ? 0 : flyT;
            const blurEl = phoneBlurRef.current;
            const secEl = sectionLayerRef.current;
            if (flyT <= 0.005) {
              if (phoneBlurResetTimerRef.current) {
                window.clearTimeout(phoneBlurResetTimerRef.current);
                phoneBlurResetTimerRef.current = null;
              }
              if (blurEl) {
                blurEl.style.opacity = '0';
                blurEl.style.pointerEvents = 'none';
                blurEl.style.backdropFilter = 'none';
                blurEl.style.clipPath = 'none';
              }
              if (secEl) {
                secEl.style.opacity = '';
                secEl.style.transitionDuration = '';
                secEl.style.clipPath = 'none';
              }
            } else {
              const l = bodyRect.left + 1.5;
              const t = bodyRect.top + 1.5;
              const r = bodyRect.right - 1.5;
              const b = bodyRect.bottom - 1.5;
              const blurEase = Math.pow(flyT, 0.58);
              if (blurEl) {
                blurEl.style.opacity = '1';
                blurEl.style.pointerEvents = phoneOpenRef.current ? 'auto' : 'none';
                blurEl.style.backdropFilter = `blur(${(blurEase * 10).toFixed(2)}px)`;
                blurEl.style.backgroundColor = `rgba(6, 9, 17, ${(blurEase * 0.55).toFixed(3)})`;
                const pad = 24;
                const bl = l + pad;
                const bt = t + pad;
                const br = r + pad;
                const bb = b + pad;
                const W = blurEl.offsetWidth || window.innerWidth + pad * 2;
                const H = blurEl.offsetHeight || window.innerHeight + pad * 2;
                if (br - bl > 2 && bb - bt > 2) {
                  const rad = Math.min(20 * flyT, (br - bl) * 0.2, (bb - bt) * 0.2);
                  blurEl.style.clipPath = `path(evenodd, "M 0 0 H ${W} V ${H} H 0 Z M ${(bl + rad).toFixed(1)} ${bt.toFixed(1)} H ${(br - rad).toFixed(1)} Q ${br.toFixed(1)} ${bt.toFixed(1)} ${br.toFixed(1)} ${(bt + rad).toFixed(1)} V ${(bb - rad).toFixed(1)} Q ${br.toFixed(1)} ${bb.toFixed(1)} ${(br - rad).toFixed(1)} ${bb.toFixed(1)} H ${(bl + rad).toFixed(1)} Q ${bl.toFixed(1)} ${bb.toFixed(1)} ${bl.toFixed(1)} ${(bb - rad).toFixed(1)} V ${(bt + rad).toFixed(1)} Q ${bl.toFixed(1)} ${bt.toFixed(1)} ${(bl + rad).toFixed(1)} ${bt.toFixed(1)} Z")`;
                } else {
                  blurEl.style.clipPath = 'none';
                }
              }
              if (secEl) {
                if (phoneOpenRef.current) {
                  secEl.style.transitionDuration = '140ms';
                  secEl.style.opacity = '0';
                } else {
                  const returnOpacity = Math.min(1, Math.max(0, (0.85 - flyT) / 0.72));
                  secEl.style.transitionDuration = '0ms';
                  secEl.style.opacity = returnOpacity.toFixed(3);
                }
                const sl = Math.max(0, bodyRect.left - 1);
                const st = Math.max(0, bodyRect.top - 1);
                const sr = bodyRect.right + 1;
                const sb = bodyRect.bottom + 1;
                const sW = secEl.offsetWidth || window.innerWidth;
                const sH = secEl.offsetHeight || window.innerHeight;
                if (sr - sl > 2 && sb - st > 2) {
                  const rad = Math.min(20 * flyT, (sr - sl) * 0.2, (sb - st) * 0.2);
                  secEl.style.clipPath = `path(evenodd, "M 0 0 H ${sW} V ${sH} H 0 Z M ${(sl + rad).toFixed(1)} ${st.toFixed(1)} H ${(sr - rad).toFixed(1)} Q ${sr.toFixed(1)} ${st.toFixed(1)} ${sr.toFixed(1)} ${(st + rad).toFixed(1)} V ${(sb - rad).toFixed(1)} Q ${sr.toFixed(1)} ${sb.toFixed(1)} ${(sr - rad).toFixed(1)} ${sb.toFixed(1)} H ${(sl + rad).toFixed(1)} Q ${sl.toFixed(1)} ${sb.toFixed(1)} ${sl.toFixed(1)} ${(sb - rad).toFixed(1)} V ${(st + rad).toFixed(1)} Q ${sl.toFixed(1)} ${st.toFixed(1)} ${(sl + rad).toFixed(1)} ${st.toFixed(1)} Z")`;
                } else {
                  secEl.style.clipPath = 'none';
                }
              }
            }
            const boxEl = phoneScreenBoxRef.current;
            if (boxEl) {
              boxEl.style.left = `${screenRect.left.toFixed(1)}px`;
              boxEl.style.top = `${screenRect.top.toFixed(1)}px`;
              boxEl.style.width = `${screenRect.width.toFixed(1)}px`;
              boxEl.style.height = `${screenRect.height.toFixed(1)}px`;
            }
          },
          onPhoneHoverChange: (hovered) => {
            hoverStateRef.current.phone = hovered;
            updateHoverPill();
          },
          onAuthorLinkHover: (link) => {
            hoverStateRef.current.authorLabel = link ? link.label : null;
            updateHoverPill();
          },
          onAuthorFrameFocus: (idx) => {
            if (idx === null && focusedAuthorIdxRef.current !== null) {
              frameExitLockUntilRef.current = performance.now() + 950;
            }
            focusedAuthorIdxRef.current = idx;
            setFocusedAuthorIdx(idx);
            if (idx !== null) {
              setShowTeamHint(false);
              try {
                window.localStorage.setItem('dd_studio_team_hint_seen', '1');
              } catch {
                // Ignore storage errors
              }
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
            hoverStateRef.current.intent = intentId;
            updateHoverPill();
          },
          onHoverPosition: (x, y) => {
            const el = hoverPillRef.current;
            if (el) {
              el.style.transform = `translate3d(${x + 14}px, ${y - 16}px, 0)`;
            }
          },
          onSwitchHoverChange: (hovered, lightsOn) => {
            hoverStateRef.current.sw = hovered;
            hoverStateRef.current.lightsOn = lightsOn;
            updateHoverPill();
          },
          onAnchorsProject: (anchors: StudioAnchorProjection[]) => {
            if (window.innerWidth <= 900) {
              linesIntroDoneRef.current = true;
              if (introHoverLockRef.current) {
                introHoverLockRef.current = false;
                controllerRef.current?.setIntroHoverLocked(false);
              }
              if (cursorVortexRef.current) cursorVortexRef.current.style.opacity = '0';
              if (guideLinesGroupRef.current) guideLinesGroupRef.current.style.opacity = '0';
              if (beaconRingGroupRef.current) beaconRingGroupRef.current.style.opacity = '0';
              return;
            }
            const cur = cursorPosRef.current;
            const hovered = hoveredIntentRef.current;
            const activeId = activeIntentRef.current;
            const phoneModalActive = phoneOpenRef.current;
            const showRing = !phoneModalActive && hovered !== null && hovered !== activeId;
            const canShowLines =
              !phoneModalActive && cur.active && !navHoveredRef.current && !showRing && activeId !== 'team';

            if (canShowLines && activeId === 'overview' && !linesIntroDoneRef.current && linesIntroStartRef.current === null) {
              if (!pointerStartRef.current) {
                pointerStartRef.current = { x: cur.x, y: cur.y };
              } else {
                const moved = Math.hypot(cur.x - pointerStartRef.current.x, cur.y - pointerStartRef.current.y);
                if (moved >= 90) {
                  linesIntroStartRef.current = performance.now();
                  if (!introHoverLockRef.current) {
                    introHoverLockRef.current = true;
                    controllerRef.current?.setIntroHoverLocked(true);
                  }
                }
              }
            }

            const introStarted = linesIntroStartRef.current !== null;
            const introElapsed = introStarted ? performance.now() - linesIntroStartRef.current! : 0;
            const vortexDurationMs = 520;
            const segDurationMs = 420;
            const linesElapsed = Math.max(0, introElapsed - vortexDurationMs);
            const linesTotalMs = anchors.length * segDurationMs;

            if (!linesIntroDoneRef.current && introStarted && linesElapsed >= linesTotalMs) {
              linesIntroDoneRef.current = true;
            }
            if (introHoverLockRef.current && introStarted && linesElapsed >= linesTotalMs + 450) {
              introHoverLockRef.current = false;
              controllerRef.current?.setIntroHoverLocked(false);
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

            const nowTs = performance.now();
            const dtSec = lastLineTickRef.current ? Math.min(0.05, (nowTs - lastLineTickRef.current) / 1000) : 0.016;
            lastLineTickRef.current = nowTs;
            const targetRetract = showRing ? 0 : 1;
            const retractDamp = 1 - Math.exp(-6.5 * dtSec);
            lineRetractRef.current =
              Math.abs(targetRetract - lineRetractRef.current) < 0.008
                ? targetRetract
                : lineRetractRef.current + (targetRetract - lineRetractRef.current) * retractDamp;

            const showLines =
              !phoneModalActive &&
              (canShowLines || lineRetractRef.current > 0.01) &&
              cur.active &&
              !navHoveredRef.current &&
              activeId !== 'team' &&
              (linesIntroDoneRef.current || (introStarted && introElapsed >= vortexDurationMs));
            const linesGroup = guideLinesGroupRef.current;
            if (linesGroup) {
              linesGroup.style.opacity = !phoneModalActive && (showLines || showRing) ? '1' : '0';
            }

            let ringAnchor: StudioAnchorProjection | null = null;
            for (let i = 0; i < anchors.length; i++) {
              const a = anchors[i];
              if (!phoneModalActive && showRing && a.id === hovered && a.visible) {
                ringAnchor = a;
              }
              const lineEl = guideLineRefs.current[i];
              const dotEl = guideDotRefs.current[i];
              const showTarget = showLines && a.visible && a.id !== activeId;

              let segT = 1;
              if (!linesIntroDoneRef.current && introStarted) {
                segT = Math.min(1, Math.max(0, (linesElapsed - i * segDurationMs) / segDurationMs));
              }
              const lineLenT = segT * lineRetractRef.current;

              if (lineEl) {
                if (showTarget && lineLenT > 0.015) {
                  const ex = cur.x + (a.x - cur.x) * lineLenT;
                  const ey = cur.y + (a.y - cur.y) * lineLenT;
                  lineEl.setAttribute('x1', String(cur.x));
                  lineEl.setAttribute('y1', String(cur.y));
                  lineEl.setAttribute('x2', String(ex));
                  lineEl.setAttribute('y2', String(ey));
                  lineEl.style.opacity = Math.min(1, lineLenT * 2).toFixed(3);
                } else {
                  lineEl.style.opacity = '0';
                }
              }
              if (dotEl) {
                const isHoveredZone = !phoneModalActive && hovered === a.id && a.visible && a.id !== activeId;
                if (isHoveredZone) {
                  dotEl.setAttribute('cx', String(a.x));
                  dotEl.setAttribute('cy', String(a.y));
                  dotEl.setAttribute('r', '14');
                  dotEl.style.fill = 'rgba(253, 224, 71, 0.16)';
                  dotEl.style.stroke = '#fde047';
                  dotEl.style.opacity = '1';
                } else if (showTarget && segT >= 0.92 && lineRetractRef.current > 0.35) {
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
          onLoadProgress: (pct, stage) => {
            loaderTargetProgressRef.current = Math.max(loaderTargetProgressRef.current, pct);
            if (stage) setLoadStage(stage);
          },
          onReady: () => {
            loaderTargetProgressRef.current = 100;
            sceneFinishedRef.current = true;
            try {
              window.localStorage.setItem('dd_studio_visited', '1');
            } catch {
              // Ignore storage errors
            }
          },
        });
        controller = mounted;
        controllerRef.current = mounted;
        if (showPhoneHintRef.current) {
          mounted.setPhoneHintActive(true);
        }
        mounted.setLocale(localeRef.current);

        const syncInitialScrollPose = () => {
          const urlSection = new URLSearchParams(window.location.search).get('section') as StudioIntentId | null;
          initialRestoredRef.current = true;
          if (urlSection && STUDIO_INTENTS.some((i) => i.id === urlSection)) {
            activeIntentRef.current = urlSection;
            setActiveIntent(urlSection);
            syncScrollToIntent(urlSection);
            mounted.focusIntent(urlSection);
            if (urlSection === 'authors') {
              try {
                if (window.sessionStorage.getItem('dd_studio_phone_open') === '1') {
                  mounted.setPhoneOpen(true);
                }
              } catch {
                // Ignore storage errors
              }
            }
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
          if (targetId === 'authors') {
            try {
              if (window.sessionStorage.getItem('dd_studio_phone_open') === '1') {
                mounted.setPhoneOpen(true);
              }
            } catch {
              // Ignore storage errors
            }
          }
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
      window.cancelAnimationFrame(loaderProgressRaf);
      window.removeEventListener('pointermove', handlePointerMove);
      document.removeEventListener('pointerleave', handlePointerLeave);
      window.removeEventListener('wheel', handleWheel);
      window.removeEventListener('scroll', handleScroll);
      window.removeEventListener('resize', handleResize);
      window.removeEventListener('keydown', handleKeyDown);
      if (scrollTimerRef.current) window.clearTimeout(scrollTimerRef.current);
      if (phoneSubmitTimerRef.current) window.clearTimeout(phoneSubmitTimerRef.current);
      if (revealTimer) window.clearTimeout(revealTimer);
      if (unmountTimer) window.clearTimeout(unmountTimer);
      if (restoreTimer) window.clearTimeout(restoreTimer);
      window.clearTimeout(fallbackTimer);
      controller?.dispose();
      controllerRef.current = null;
    };
  }, [closePhoneOverlay, syncScrollToIntent, updateHoverPill]);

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
  const isFaq = activeIntent === 'faq';

  useEffect(() => {
    const wrapper = faqWrapperRef.current;
    if (!wrapper || !isFaq) return;
    const onFaqWheel = (e: WheelEvent) => {
      const list = faqListRef.current;
      if (!list) return;
      const insideList = list.contains(e.target as Node);
      if (!insideList) {
        list.scrollTop += e.deltaY;
        e.preventDefault();
        return;
      }
      const atTop = list.scrollTop <= 0 && e.deltaY < 0;
      const atBottom =
        list.scrollTop + list.clientHeight >= list.scrollHeight - 1 && e.deltaY > 0;
      if (atTop || atBottom) {
        e.preventDefault();
      }
    };
    wrapper.addEventListener('wheel', onFaqWheel, { passive: false });
    return () => wrapper.removeEventListener('wheel', onFaqWheel);
  }, [isFaq]);

  const triggerAssetDownload = (asset: ReleaseAssetItem) => {
    setDownloadedAsset(asset.name);
  };

  const activeIdx = Math.max(
    0,
    STUDIO_INTENTS.findIndex((i) => i.id === activeIntent)
  );
  const prevIntent = activeIdx > 0 ? STUDIO_INTENTS[activeIdx - 1] : null;
  const nextIntent =
    activeIdx < STUDIO_INTENTS.length - 1 ? STUDIO_INTENTS[activeIdx + 1] : null;

  return (
    <div className="relative w-full overflow-x-hidden max-[900px]:h-screen max-[900px]:overflow-hidden bg-[#090d14]">
      {/* Minimal Studio Preloader with smooth dissolve into the twilight room */}
      {!preloaderGone && (
        <div
          aria-live="polite"
          className={`fixed inset-0 z-50 flex flex-col items-center justify-center transition-all duration-500 ease-[cubic-bezier(0.22,1,0.36,1)] ${
            sceneReady
              ? 'pointer-events-none opacity-0 scale-[1.03]'
              : 'opacity-100 scale-100'
          }`}
          style={{
            background:
              'radial-gradient(circle at 50% 48%, #0b101b 0%, #090d14 55%, #06090f 100%)',
          }}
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
            <div className="flex items-center gap-3.5">
              <img
                src="/logo.png"
                alt="Dev Dialogue"
                width={44}
                height={44}
                className="h-11 w-11 rounded-xl object-contain"
              />
              <span className="text-xl font-semibold tracking-tight text-zinc-100">
                Dev Dialogue
              </span>
            </div>

            <div className="h-[2px] w-48 overflow-hidden rounded-full bg-white/[0.08]">
              <div
                className="h-full rounded-full bg-gradient-to-r from-sky-400 via-amber-300 to-amber-400"
                style={{ width: `${loadProgress}%` }}
              />
            </div>

            <div className="flex flex-col items-center gap-2 text-center">
              <span className="font-mono text-[11px] font-medium text-amber-300/90">
                {ui.loadingStages[loadStage]} · {loadProgress}%
              </span>
              <p className="max-w-[340px] px-4 text-xs leading-relaxed text-zinc-400/90">
                {isFirstVisit ? ui.loadingFirstVisit : ui.loadingReturnVisit}
              </p>
            </div>
          </div>
        </div>
      )}

      {/* Top-Left Language Switcher (UA / EN) with blurred semi-transparent backdrop */}
      <div
        role="group"
        aria-label="Language"
        className="fixed left-5 top-5 sm:left-8 md:left-10 lg:left-14 z-30 inline-grid grid-cols-2 items-center rounded-full border border-white/20 bg-[#0b101a]/55 p-1 shadow-xl shadow-black/50 backdrop-blur-md"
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

      {/* Responsive Scrim: Left-to-Right on Desktop (> 900px), Bottom-to-Top on <= 900px (disabled on Authors) */}
      <div
        aria-hidden="true"
        className="pointer-events-none fixed inset-0 z-10 hidden min-[901px]:block transition-opacity duration-300"
        style={{
          opacity: isTeam ? 0 : 1,
          background: isOverview
            ? 'linear-gradient(90deg, rgba(7,10,16,0.88) 0%, rgba(7,10,16,0.6) 34%, rgba(7,10,16,0.1) 58%, transparent 100%)'
            : 'linear-gradient(90deg, rgba(7,10,16,0.88) 0%, rgba(7,10,16,0.58) 30%, rgba(7,10,16,0.06) 54%, transparent 100%)',
        }}
      />
      <div
        aria-hidden="true"
        className="pointer-events-none fixed inset-0 z-10 min-[901px]:hidden"
        style={{
          background: isTeam
            ? 'linear-gradient(0deg, rgba(7,10,16,0.72) 0%, rgba(7,10,16,0.42) 26%, transparent 50%)'
            : 'linear-gradient(0deg, rgba(7,10,16,0.86) 0%, rgba(7,10,16,0.66) 36%, rgba(7,10,16,0.28) 54%, transparent 72%)',
        }}
      />

      {/* Scroll Runway for Continuous 3D Camera Tour (5 sections, desktop only) */}
      <div className="pointer-events-none relative z-0 h-screen min-[901px]:h-[480vh]" aria-hidden="true" />

      {/* SVG Overlay above the shadow scrim (z-[15], desktop > 900px only): thin cursor-to-anchor lines + bright yellow ring */}
      <svg
        aria-hidden="true"
        className="pointer-events-none fixed inset-0 z-[15] hidden min-[901px]:block h-full w-full"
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
        ref={sectionLayerRef}
        aria-live="polite"
        className={`pointer-events-none fixed inset-0 z-20 flex items-end ${
          isTeam ? 'min-[901px]:items-start min-[901px]:pt-[76px]' : 'min-[901px]:items-center'
        } px-5 pb-24 min-[901px]:pb-7 pt-6 sm:px-8 md:px-10 lg:px-14 transition-all duration-500 ${
          !sceneReady
            ? 'opacity-0 translate-y-3 min-[901px]:translate-y-0 min-[901px]:-translate-x-4'
            : focusedAuthorIdx !== null
              ? 'opacity-0 pointer-events-none'
              : 'opacity-100 translate-y-0 min-[901px]:translate-x-0'
        }`}
      >
        <div
          key={activeIntent}
          data-allow-touch-scroll="true"
          style={{ animation: 'ddHeroTextIn 380ms cubic-bezier(0.22, 1, 0.36, 1) both' }}
          className={`${
            isOverview || phoneOpen || focusedAuthorIdx !== null ? 'pointer-events-none' : 'pointer-events-auto'
          } max-h-[52vh] min-[901px]:max-h-[calc(100vh-48px)] ${
            isFaq ? 'flex flex-col overflow-hidden' : 'overflow-y-auto'
          } pr-1 pb-1.5 ${
            isOverview
              ? 'w-full min-[901px]:w-[46%] lg:w-[43%] min-[901px]:max-w-[540px]'
              : isTeam
                ? 'w-full min-[901px]:w-auto min-[901px]:max-w-[780px]'
                : 'w-full min-[901px]:w-[46%] lg:w-[43%] min-[901px]:max-w-[540px]'
          }`}
        >
          {isOverview ? (
            <h1 className="whitespace-pre-line text-[1.75rem] sm:text-4xl md:text-[2.6rem] lg:text-[3.2rem] font-bold tracking-[-0.03em] leading-[1.06] text-zinc-50">
              {currentMeta.title}
            </h1>
          ) : (
            <h2 className="text-xl sm:text-3xl md:text-[2.1rem] lg:text-[2.45rem] font-bold tracking-[-0.028em] leading-[1.1] text-zinc-50">
              {currentMeta.title}
            </h2>
          )}

          <p
            className={`mt-3 md:mt-4 text-[13.5px] sm:text-sm md:text-[15px] leading-relaxed text-zinc-300/90 ${
              isTeam ? 'max-w-none min-[901px]:whitespace-nowrap' : 'max-w-[52ch] min-[901px]:max-w-[52ch] max-[900px]:max-w-none'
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
            <div
              ref={featuresListRef}
              data-allow-touch-scroll="true"
              className="mt-4 md:mt-5 divide-y divide-white/[0.09] border-y border-white/[0.09] max-[900px]:max-h-[168px] max-[900px]:overflow-y-auto max-[900px]:pr-1.5"
            >
              {currentMeta.features.map((feat, idx) => {
                const isOpen = openFeatureId === feat.id;
                return (
                  <div key={feat.id} className="py-2 md:py-2.5">
                    <button
                      type="button"
                      onClick={(e) =>
                        handleSelectFeature(feat.id, e.currentTarget.parentElement)
                      }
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
                <div className="flex flex-wrap items-center justify-between gap-x-3 gap-y-1 text-xs text-zinc-400 max-[375px]:flex-col max-[375px]:items-start">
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

              {/* Direct Downloadable Installer File (Windows PC) or OS-aware PC Link Copy */}
              {!isWindowsDesktop ? (
                <div className="space-y-2.5">
                  <div className="flex flex-wrap items-center justify-between gap-2">
                    <div className="inline-flex items-center gap-2 rounded-full border border-amber-400/35 bg-amber-400/12 px-3 py-1 text-xs font-medium text-amber-200">
                      <Monitor className="h-3.5 w-3.5 shrink-0 text-amber-300" />
                      <span>
                        {locale === 'uk'
                          ? 'Доступно лише для Windows 10/11 ПК'
                          : 'Available for Windows 10/11 PC only'}
                      </span>
                    </div>
                    <a
                      href="https://github.com/iberikofer/dev-dialogue/releases"
                      target="_blank"
                      rel="noopener noreferrer"
                      className="inline-flex items-center gap-1 text-xs font-medium text-zinc-400 underline underline-offset-4 decoration-zinc-500/70 transition-colors hover:text-amber-300 hover:decoration-amber-300"
                    >
                      <span>{ui.previousVersions}</span>
                      <ArrowUpRight className="h-3.5 w-3.5" />
                    </a>
                  </div>
                  <button
                    type="button"
                    onClick={() =>
                      handleCopyDownloadLink(
                        primaryInstallerAsset?.downloadUrl ||
                          `${window.location.origin}/?section=install`
                      )
                    }
                    className="btn-tactile flex w-full items-center justify-center gap-2 rounded-xl border border-white/20 bg-[#151e2e]/95 px-4 py-2.5 text-[13px] font-semibold text-zinc-100 shadow-lg transition-colors hover:border-amber-400/50 hover:bg-[#1c283d]"
                  >
                    {linkCopied ? (
                      <>
                        <Check className="h-4 w-4 text-emerald-400" />
                        <span className="text-emerald-300">
                          {locale === 'uk' ? 'Посилання скопійовано!' : 'Link copied!'}
                        </span>
                      </>
                    ) : (
                      <>
                        <Copy className="h-4 w-4 text-amber-300" />
                        <span>
                          {locale === 'uk'
                            ? 'Скопіювати посилання для ПК'
                            : 'Copy download link for PC'}
                        </span>
                      </>
                    )}
                  </button>
                </div>
              ) : (
                primaryInstallerAsset && (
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
                )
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

              {isWindowsDesktop && (
                <div className="pt-0.5">
                  <a
                    href="https://github.com/iberikofer/dev-dialogue/releases"
                    target="_blank"
                    rel="noopener noreferrer"
                    className="inline-flex items-center gap-1.5 text-xs font-medium text-zinc-400 underline underline-offset-4 decoration-zinc-500/70 transition-colors hover:text-amber-300 hover:decoration-amber-300"
                  >
                    <span>{ui.previousVersions}</span>
                    <ArrowUpRight className="h-3.5 w-3.5" />
                  </a>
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

          {/* Interactive FAQ Accordion synchronized with 3D Notebook Page Turns (with scroll safe-zone) */}
          {currentMeta.faq && (
            <div
              ref={faqWrapperRef}
              className="mt-2 -mx-3 flex min-h-0 flex-1 flex-col px-3 pt-2.5 pb-1"
            >
              <div
                ref={faqListRef}
                data-allow-touch-scroll="true"
                className="max-h-[30vh] min-[901px]:max-h-[42vh] overflow-y-auto overscroll-contain pr-1.5 divide-y divide-white/[0.1] border-y border-white/[0.1] max-[900px]:rounded-xl max-[900px]:border max-[900px]:border-white/12 max-[900px]:bg-[#090d14]/78 max-[900px]:px-3 max-[900px]:backdrop-blur-md"
              >
                {currentMeta.faq.map((item, idx) => {
                  const isOpen = openFaqIndex === idx;
                  return (
                    <div key={item.question} className="py-2.5 md:py-3">
                      <button
                        type="button"
                        onClick={(e) =>
                          handleSelectFaq(idx, e.currentTarget.parentElement)
                        }
                        aria-expanded={isOpen}
                        className="flex w-full items-center justify-between gap-3 text-left text-[13.5px] md:text-sm font-medium text-zinc-100 transition-colors hover:text-amber-200 focus:outline-none"
                      >
                        <span className="flex items-center gap-2.5">
                          <span
                            className={`font-mono text-[11px] transition-colors ${
                              isOpen ? 'text-amber-400' : 'text-zinc-500'
                            }`}
                          >
                            {String(idx + 1).padStart(2, '0')}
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
            </div>
          )}

          {/* Actions (for Overview / Authors) */}
          {(currentMeta.primaryAction || currentMeta.secondaryAction) && (
            <div
              className={`pointer-events-auto ${isTeam ? 'mt-3' : 'mt-4 md:mt-6'} flex flex-wrap items-center gap-2.5 md:gap-3 ${
                activeIntent === 'authors' ? 'max-[900px]:w-full' : ''
              }`}
            >
              {currentMeta.primaryAction &&
                (currentMeta.primaryAction.isDownload && !isWindowsDesktop ? (
                  <button
                    type="button"
                    onClick={() =>
                      handleCopyDownloadLink(`${window.location.origin}/?section=install`)
                    }
                    className="btn-tactile inline-flex items-center gap-2.5 rounded-xl border border-amber-400/35 bg-[#151e2e]/90 px-3.5 py-2 text-left shadow-lg backdrop-blur-md transition-colors hover:border-amber-400/60 hover:bg-[#1c283d]"
                  >
                    {linkCopied ? (
                      <Check className="h-4 w-4 shrink-0 text-emerald-400" />
                    ) : (
                      <Monitor className="h-4 w-4 shrink-0 text-amber-300" />
                    )}
                    <span className="flex flex-col leading-tight">
                      <span className="text-[12.5px] font-semibold text-amber-200">
                        {locale === 'uk' ? 'Лише для Windows 10/11' : 'Windows 10/11 only'}
                      </span>
                      <span
                        className={`mt-0.5 text-[10.5px] ${
                          linkCopied ? 'text-emerald-300 font-medium' : 'text-zinc-300/80'
                        }`}
                      >
                        {linkCopied
                          ? locale === 'uk'
                            ? 'Посилання скопійовано!'
                            : 'Link copied!'
                          : locale === 'uk'
                            ? 'Натисніть, щоб скопіювати лінк'
                            : 'Tap to copy PC link'}
                      </span>
                    </span>
                  </button>
                ) : currentMeta.primaryAction.navigateToIntent ? (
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
                    className={`btn-tactile inline-flex items-center gap-2 rounded-xl bg-amber-400 px-4 py-2 md:px-5 md:py-2.5 text-[13px] md:text-sm font-semibold text-zinc-950 shadow-lg shadow-amber-500/20 hover:bg-amber-300 ${
                      activeIntent === 'authors'
                        ? 'max-[900px]:flex-1 max-[900px]:min-w-[200px] max-[900px]:justify-center'
                        : ''
                    }`}
                  >
                    {currentMeta.primaryAction.isDownload ? (
                      <Download className="h-4 w-4" />
                    ) : (
                      <ArrowUpRight className="h-4 w-4" />
                    )}
                    <span>{currentMeta.primaryAction.label}</span>
                  </a>
                ))}

              {activeIntent === 'authors' && (
                <button
                  type="button"
                  onClick={() => {
                    setPhoneSubmitStatus('idle');
                    contactModalOpenRef.current = true;
                    setContactModalOpen(true);
                  }}
                  className="btn-tactile inline-flex min-[901px]:hidden flex-1 min-w-[200px] items-center justify-center gap-2 rounded-xl border border-white/20 bg-[#151e2e]/95 px-4 py-2 text-[13px] font-semibold text-zinc-100 shadow-lg hover:border-amber-400/50 hover:bg-[#1c283d]"
                >
                  <MessageSquare className="h-4 w-4 text-amber-300" />
                  <span>{locale === 'uk' ? 'Зворотній звʼязок' : 'Contact Us'}</span>
                </button>
              )}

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

      {/* Minimalist Vertical Right-Side Dot Rail with Scroll Progress Track (Desktop > 900px) */}
      <nav
        aria-label={ui.navAria}
        onMouseEnter={() => {
          navHoveredRef.current = true;
        }}
        onMouseLeave={() => {
          navHoveredRef.current = false;
        }}
        className="pointer-events-none fixed right-0.5 sm:right-1 lg:right-1.5 top-[24%] md:top-1/2 z-30 -translate-y-1/2 hidden min-[901px]:flex flex-col items-end"
      >
        <div className="relative flex flex-col items-end">
          {/* Vertical progress track spanning center-to-center between first and last dot */}
          <div
            aria-hidden="true"
            className="pointer-events-none absolute top-[18px] bottom-[18px] md:top-[21px] md:bottom-[21px] right-[15px] z-0 w-[2px] rounded-full bg-white/15"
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
              className="absolute left-1/2 h-3.5 w-3 rounded-full bg-amber-300 shadow-[0_0_14px_rgba(251,191,36,0.95)] will-change-transform"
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
              aria-label={intent.label}
              aria-current={isActive ? 'step' : undefined}
              className="pointer-events-auto group relative z-20 flex h-9 md:h-[42px] items-center justify-center pl-2.5 pr-2 focus:outline-none"
            >
              <span
                className={`pointer-events-none absolute right-full top-1/2 mr-1 -translate-y-1/2 whitespace-nowrap rounded-full border px-2.5 py-0.5 md:px-3 md:py-1 text-[11px] md:text-xs font-medium transition-all duration-200 ${
                  isActive && focusedAuthorIdx === null
                    ? 'translate-x-0 opacity-100 border-white/[0.14] bg-[#0b101a]/92 text-zinc-100 shadow-lg'
                    : 'translate-x-2 opacity-0 border-white/[0.1] bg-[#0b101a]/88 text-zinc-300 group-hover:translate-x-0 group-hover:opacity-100'
                }`}
              >
                {intent.label}
              </span>

              <span className="relative z-20 flex h-4 w-4 shrink-0 items-center justify-center">
                <svg
                  aria-hidden="true"
                  viewBox="0 0 22 22"
                  className="pointer-events-none absolute left-1/2 top-1/2 h-[26px] w-[26px] -translate-x-1/2 -translate-y-1/2 -rotate-90 overflow-visible"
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
                  className="relative z-20 h-3.5 w-3.5 rounded-full border will-change-transform"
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
          <div className="pointer-events-none absolute right-1 top-full mt-1.5 flex items-center gap-2.5 whitespace-nowrap">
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
                  window.localStorage.setItem('dd_studio_top_hint_seen', '1');
                } catch {
                  // Ignore storage errors
                }
                handleSelectIntent('overview');
              }}
              aria-label={ui.returnTopHint}
              className="pointer-events-auto group flex h-6 w-6 items-center justify-center rounded-full border border-amber-400/50 bg-[#0b101a]/90 text-amber-300 shadow-md transition-colors duration-200 hover:border-amber-300 hover:bg-amber-400/20"
            >
              <ArrowUp className="h-3.5 w-3.5 transition-transform duration-200 group-hover:-translate-y-0.5" />
            </button>
          </div>
        )}
      </nav>

      {/* Responsive Bottom Horizontal Navigation (<= 900px; >= 375px shows dots + arrows, < 375px shows 2 full-width arrow buttons) */}
      <nav
        aria-label={ui.navAria}
        className="fixed inset-x-3 bottom-3.5 z-30 flex flex-col items-center min-[374px]:inset-x-auto min-[374px]:left-1/2 min-[374px]:-translate-x-1/2 min-[901px]:hidden"
      >
        <div
          className={`pointer-events-none relative z-20 -mb-[1px] flex items-end justify-center max-[373px]:mb-1.5 transition-all duration-200 ${
            focusedAuthorIdx !== null ? 'opacity-0 translate-y-1' : 'opacity-100 translate-y-0'
          }`}
        >
          {/* Left concave fillet (opaque #151e2e covers the tab's vertical border and aligns 1:1 with dot-bar border-t) */}
          <svg
            aria-hidden="true"
            viewBox="0 0 12 12"
            className="relative z-10 -mr-[2px] h-3 w-3 shrink-0 max-[373px]:hidden"
          >
            <path d="M 11.5 0 Q 11.5 11.5 0 11.5 L 0 12 L 12 12 L 12 0 Z" fill="#151e2e" />
            <path d="M 11.5 0 Q 11.5 11.5 0 11.5" fill="none" stroke="rgba(255, 255, 255, 0.25)" strokeWidth="1" />
          </svg>
          <div className="rounded-t-xl border-x border-t border-b-0 border-white/25 bg-[#151e2e] px-3.5 py-1 text-[11px] font-medium text-zinc-100 max-[373px]:rounded-full max-[373px]:border">
            {currentMeta.label}
          </div>
          {/* Right concave fillet (opaque #151e2e covers the tab's vertical border and aligns 1:1 with dot-bar border-t) */}
          <svg
            aria-hidden="true"
            viewBox="0 0 12 12"
            className="relative z-10 -ml-[2px] h-3 w-3 shrink-0 max-[373px]:hidden"
          >
            <path d="M 0.5 0 Q 0.5 11.5 12 11.5 L 12 12 L 0 12 L 0 0 Z" fill="#151e2e" />
            <path d="M 0.5 0 Q 0.5 11.5 12 11.5" fill="none" stroke="rgba(255, 255, 255, 0.25)" strokeWidth="1" />
          </svg>
        </div>

        <div className="flex w-full items-center justify-center gap-2.5 min-[374px]:w-auto">
          <button
            type="button"
            disabled={!prevIntent}
            onClick={() => prevIntent && handleSelectIntent(prevIntent.id)}
            aria-label={prevIntent ? getLocalizedIntent(prevIntent, locale).label : 'Previous'}
            className="btn-tactile flex h-10 flex-1 items-center justify-center rounded-xl border border-white/25 bg-[#151e2e] px-3 text-zinc-100 shadow-xl shadow-black/60 transition-colors hover:border-white/40 hover:bg-[#1c283d] hover:text-white disabled:pointer-events-none disabled:opacity-40 min-[374px]:w-10 min-[374px]:flex-none min-[374px]:px-0"
          >
            <ChevronLeft className="h-4 w-4" />
          </button>

          <div className="relative flex h-10 items-center gap-3 rounded-xl border border-white/25 bg-[#151e2e] px-4 shadow-xl shadow-black/60 max-[373px]:hidden">
            <div
              aria-hidden="true"
              className="pointer-events-none absolute left-[26px] right-[26px] top-1/2 h-[2px] -translate-y-1/2 rounded-full bg-white/20"
            >
              <div
                ref={horizProgressFillRef}
                className="h-full rounded-full bg-amber-400/85"
                style={{ width: '0%' }}
              />
              <div
                ref={horizProgressDotRef}
                className="absolute top-1/2 h-2.5 w-3 rounded-full bg-amber-300 shadow-[0_0_12px_rgba(251,191,36,0.95)] will-change-transform"
                style={{ left: '0%', opacity: 0, transform: 'translate(-50%, -50%) scale(1, 1)' }}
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
                  aria-label={intent.label}
                  aria-current={isActive ? 'step' : undefined}
                  className="relative z-10 flex h-5 w-5 items-center justify-center focus:outline-none"
                >
                  <span
                    ref={(el) => {
                      horizRailDotRefs.current[idx] = el;
                    }}
                    className="h-2.5 w-2.5 rounded-full border will-change-transform"
                    style={{
                      backgroundColor: idx === 0 ? '#fbbf24' : '#0d1420',
                      borderColor: idx === 0 ? 'rgba(251, 191, 36, 1)' : 'rgba(255, 255, 255, 0.55)',
                      transform: idx === 0 ? 'scale(1.25)' : 'scale(1)',
                      boxShadow: idx === 0 ? '0 0 10px rgba(242, 180, 88, 0.85)' : 'none',
                    }}
                  />
                </button>
              );
            })}
          </div>

          <button
            type="button"
            disabled={!nextIntent}
            onClick={() => nextIntent && handleSelectIntent(nextIntent.id)}
            aria-label={nextIntent ? getLocalizedIntent(nextIntent, locale).label : 'Next'}
            className="btn-tactile flex h-10 flex-1 items-center justify-center rounded-xl border border-white/25 bg-[#151e2e] px-3 text-zinc-100 shadow-xl shadow-black/60 transition-colors hover:border-white/40 hover:bg-[#1c283d] hover:text-white disabled:pointer-events-none disabled:opacity-40 min-[374px]:w-10 min-[374px]:flex-none min-[374px]:px-0"
          >
            <ChevronRight className="h-4 w-4" />
          </button>
        </div>
      </nav>

      {/* First-Visit Eco Lighting Mode Hint Popup positioned above the 3D Wall Switch */}
      {sceneReady && showLightsHint && !phoneOpen && (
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

      {/* First-Visit Phone Contact Hint Popup positioned above the 3D Smartphone */}
      {sceneReady && showPhoneHint && !phoneOpen && activeIntent === 'authors' && (
        <div
          ref={phoneHintRef}
          role="status"
          style={{ opacity: 0, left: 0, top: 0 }}
          className="fixed z-40 w-[min(285px,calc(100vw-2rem))] rounded-2xl border border-amber-400/35 bg-[#0b101a]/95 p-3.5 text-zinc-100 shadow-2xl shadow-black/70 transition-opacity duration-200 will-change-transform"
        >
          <div className="flex items-start gap-2.5">
            <div className="mt-0.5 flex h-7 w-7 shrink-0 items-center justify-center rounded-lg bg-amber-400/15 text-amber-300">
              <Smartphone className="h-4 w-4" />
            </div>
            <div className="min-w-0 flex-1">
              <div className="flex items-center justify-between gap-2">
                <p className="text-xs font-semibold text-zinc-100">{ui.phoneHintTitle}</p>
                <button
                  type="button"
                  onClick={dismissPhoneHint}
                  aria-label="Close"
                  className="rounded-md p-0.5 text-zinc-400 transition-colors hover:bg-white/10 hover:text-white"
                >
                  <X className="h-3.5 w-3.5" />
                </button>
              </div>
              <p className="mt-1 text-[11.5px] leading-relaxed text-zinc-300/90">
                {ui.phoneHintBody}
              </p>
            </div>
          </div>
          <span
            aria-hidden="true"
            className="pointer-events-none absolute -bottom-1.5 left-1/2 h-3 w-3 -translate-x-1/2 rotate-45 border-b border-r border-amber-400/35 bg-[#0b101a]/95"
          />
        </div>
      )}

      {/* First-Visit Developer Frames Hint Popup positioned in top-right free space */}
      {sceneReady && showTeamHint && activeIntent === 'team' && focusedAuthorIdx === null && (
        <div
          role="status"
          className="fixed right-4 top-4 min-[901px]:right-14 min-[901px]:top-5 z-30 w-[min(300px,calc(100vw-2rem))] rounded-2xl border border-amber-400/35 bg-[#0b101a]/95 p-3.5 text-zinc-100 shadow-2xl shadow-black/70 backdrop-blur-md"
        >
          <div className="flex items-start gap-2.5">
            <div className="mt-0.5 flex h-7 w-7 shrink-0 items-center justify-center rounded-lg bg-amber-400/15 text-amber-300">
              <Lightbulb className="h-4 w-4" />
            </div>
            <div className="min-w-0 flex-1">
              <div className="flex items-center justify-between gap-2">
                <p className="text-xs font-semibold text-zinc-100">
                  {locale === 'uk' ? 'Детальний перегляд рамок' : 'Inspect Developer Frames'}
                </p>
                <button
                  type="button"
                  onClick={dismissTeamHint}
                  aria-label="Close"
                  className="rounded-md p-0.5 text-zinc-400 transition-colors hover:bg-white/10 hover:text-white"
                >
                  <X className="h-3.5 w-3.5" />
                </button>
              </div>
              <p className="mt-1 text-[11.5px] leading-relaxed text-zinc-300/90">
                {locale === 'uk'
                  ? 'Натисніть на будь-яку рамку розробника, щоб наблизити камеру й роздивитися інформацію ближче.'
                  : 'Click any developer frame to zoom in and inspect their details up close.'}
              </p>
            </div>
          </div>
        </div>
      )}

      {/* Developer Frame Focus Controls (Close + Prev/Next Frame) */}
      {focusedAuthorIdx !== null && activeIntent === 'team' && (
        <>
          <button
            type="button"
            onClick={() => controllerRef.current?.focusAuthorFrame(null)}
            aria-label={locale === 'uk' ? 'Вийти з перегляду рамки' : 'Exit frame view'}
            className="btn-tactile fixed right-4 top-5 sm:right-6 z-30 flex h-10 w-10 items-center justify-center rounded-xl border border-white/25 bg-[#151e2e]/95 text-zinc-100 shadow-xl shadow-black/60 backdrop-blur-md transition-colors hover:border-amber-400/60 hover:bg-[#1c283d] hover:text-white"
          >
            <X className="h-5 w-5" />
          </button>

          <div className="fixed left-3 sm:left-6 top-1/2 -translate-y-1/2 z-30">
            <button
              type="button"
              onClick={() =>
                controllerRef.current?.focusAuthorFrame((focusedAuthorIdx - 1 + 4) % 4)
              }
              aria-label={locale === 'uk' ? 'Попередній розробник' : 'Previous developer'}
              className="btn-tactile flex h-11 w-11 items-center justify-center rounded-xl border border-white/25 bg-[#151e2e]/95 text-zinc-100 shadow-xl shadow-black/60 backdrop-blur-md transition-colors hover:border-amber-400/60 hover:bg-[#1c283d] hover:text-white"
            >
              <ChevronLeft className="h-5 w-5" />
            </button>
          </div>

          <div className="fixed right-3 min-[901px]:right-14 top-1/2 -translate-y-1/2 z-30">
            <button
              type="button"
              onClick={() =>
                controllerRef.current?.focusAuthorFrame((focusedAuthorIdx + 1) % 4)
              }
              aria-label={locale === 'uk' ? 'Наступний розробник' : 'Next developer'}
              className="btn-tactile flex h-11 w-11 items-center justify-center rounded-xl border border-white/25 bg-[#151e2e]/95 text-zinc-100 shadow-xl shadow-black/60 backdrop-blur-md transition-colors hover:border-amber-400/60 hover:bg-[#1c283d] hover:text-white"
            >
              <ChevronRight className="h-5 w-5" />
            </button>
          </div>
        </>
      )}

      {/* Standalone Contact Form Modal for <= 900px (without 3D phone animation) */}
      {contactModalOpen && (
        <div
          onClick={closePhoneOverlay}
          className="fixed inset-0 z-40 flex items-center justify-center bg-black/65 p-4 backdrop-blur-md"
        >
          <div
            onClick={(e) => e.stopPropagation()}
            className="relative w-full max-w-[360px] rounded-2xl border border-white/20 bg-[#0b101a]/98 p-5 text-zinc-100 shadow-2xl shadow-black/80"
          >
            <button
              type="button"
              onClick={closePhoneOverlay}
              aria-label="Close"
              className="absolute right-3.5 top-3.5 rounded-lg p-1 text-zinc-400 transition-colors hover:bg-white/10 hover:text-white"
            >
              <X className="h-4 w-4" />
            </button>

            {phoneSubmitStatus === 'success' ? (
              <div className="flex flex-col items-center justify-center gap-3 py-8 text-center">
                <CheckCircle2 className="h-12 w-12 text-emerald-400" />
                <p className="text-sm font-semibold text-emerald-400">{ui.phoneFormSent}</p>
              </div>
            ) : phoneSubmitStatus === 'error' ? (
              <div className="flex flex-col items-center justify-center gap-3 py-6 text-center">
                <div className="flex h-12 w-12 items-center justify-center rounded-full border-2 border-orange-400 bg-orange-500/15 text-xl font-extrabold text-orange-400">
                  !
                </div>
                <p className="text-xs leading-relaxed font-medium text-orange-300">
                  {ui.phoneFormError}
                </p>
              </div>
            ) : (
              <>
                <h3 className="text-center text-base font-extrabold tracking-tight text-amber-400">
                  {ui.phoneFormHeading}
                </h3>
                <form onSubmit={handleContactSubmit} className="mt-3.5 space-y-2.5">
                  <div>
                    <label className="mb-1 block text-[11px] font-medium text-zinc-400">
                      {ui.phoneFormName} *
                    </label>
                    <input
                      type="text"
                      required
                      value={contactDraft.name}
                      onChange={(e) => updateContactField('name', e.target.value)}
                      className="w-full rounded-lg border border-white/15 bg-[#101622] px-3 py-2 text-xs text-zinc-100 outline-none transition-colors focus:border-amber-400/75"
                    />
                  </div>
                  <div>
                    <label className="mb-1 block text-[11px] font-medium text-zinc-400">
                      {ui.phoneFormEmail} *
                    </label>
                    <input
                      type="email"
                      required
                      value={contactDraft.email}
                      onChange={(e) => updateContactField('email', e.target.value)}
                      className="w-full rounded-lg border border-white/15 bg-[#101622] px-3 py-2 text-xs text-zinc-100 outline-none transition-colors focus:border-amber-400/75"
                    />
                  </div>
                  <div>
                    <div className="mb-1 flex items-center justify-between text-[11px] font-medium text-zinc-400">
                      <span>{ui.phoneFormSubject}</span>
                      <span className="text-[10px] text-zinc-500">{ui.phoneFormSubjectOpt}</span>
                    </div>
                    <input
                      type="text"
                      value={contactDraft.subject}
                      onChange={(e) => updateContactField('subject', e.target.value)}
                      className="w-full rounded-lg border border-white/15 bg-[#101622] px-3 py-2 text-xs text-zinc-100 outline-none transition-colors focus:border-amber-400/75"
                    />
                  </div>
                  <div>
                    <label className="mb-1 block text-[11px] font-medium text-zinc-400">
                      {ui.phoneFormMessage} *
                    </label>
                    <textarea
                      required
                      rows={3}
                      value={contactDraft.message}
                      onChange={(e) => updateContactField('message', e.target.value)}
                      className="w-full resize-none rounded-lg border border-white/15 bg-[#101622] px-3 py-2 text-xs text-zinc-100 outline-none transition-colors focus:border-amber-400/75"
                    />
                  </div>
                  <button
                    type="submit"
                    disabled={phoneSubmitting}
                    className="btn-tactile mt-1 flex w-full items-center justify-center gap-1.5 rounded-lg bg-amber-400 px-3 py-2.5 text-xs font-semibold text-zinc-950 shadow-lg shadow-amber-500/20 transition-colors hover:bg-amber-300 disabled:opacity-60"
                  >
                    <Send className="h-3.5 w-3.5" />
                    <span>{phoneSubmitting ? ui.phoneFormSending : ui.phoneFormSubmit}</span>
                  </button>
                </form>
              </>
            )}
          </div>
        </div>
      )}

      {/* Gradual Blur Backdrop with Unblurred 3D Phone Cutout (leaves UA/EN switcher & dot rail at z-30) */}
      <div
        ref={phoneBlurRef}
        onClick={closePhoneOverlay}
        style={{ opacity: 0, pointerEvents: 'none' }}
        className="fixed -inset-6 z-[25]"
      />

      {/* Interactive Contact Form aligned directly inside the 3D Phone's Screen */}
      {phoneOpen && (
        <div
          ref={phoneScreenBoxRef}
          onClick={(e) => e.stopPropagation()}
          className={`fixed z-[28] flex flex-col overflow-hidden rounded-[20px] transition-opacity duration-150 ${
            phoneArrived ? 'opacity-100' : 'pointer-events-none opacity-0'
          } ${phoneSubmitStatus !== 'idle' ? 'bg-black items-center justify-center' : 'bg-[#090e18] px-3.5 py-4 justify-between'}`}
        >
          <style>{`
            @keyframes ddPhoneHeadingSlide {
              from { opacity: 0.4; transform: translate3d(0, 90px, 0) scale(1.1); }
              to { opacity: 1; transform: translate3d(0, 0, 0) scale(1); }
            }
            @keyframes ddPhoneFieldsIn {
              from { opacity: 0; transform: translate3d(0, 14px, 0); }
              to { opacity: 1; transform: translate3d(0, 0, 0); }
            }
            @keyframes ddCheckCircle {
              from { stroke-dashoffset: 164; }
              to { stroke-dashoffset: 0; }
            }
            @keyframes ddCheckMark {
              from { stroke-dashoffset: 48; }
              to { stroke-dashoffset: 0; }
            }
          `}</style>

          {phoneSubmitStatus === 'success' ? (
            <div className="flex flex-1 flex-col items-center justify-center gap-3 px-4 text-center">
              <svg viewBox="0 0 60 60" className="h-16 w-16">
                <circle
                  cx="30"
                  cy="30"
                  r="26"
                  fill="none"
                  stroke="#22c55e"
                  strokeWidth="3"
                  strokeDasharray="164"
                  strokeDashoffset="164"
                  style={{ animation: 'ddCheckCircle 0.55s cubic-bezier(0.22, 1, 0.36, 1) forwards' }}
                />
                <path
                  d="M18 31l8 8 16-16"
                  fill="none"
                  stroke="#22c55e"
                  strokeWidth="3.5"
                  strokeLinecap="round"
                  strokeLinejoin="round"
                  strokeDasharray="48"
                  strokeDashoffset="48"
                  style={{ animation: 'ddCheckMark 0.4s cubic-bezier(0.22, 1, 0.36, 1) 0.35s forwards' }}
                />
              </svg>
              <p className="text-xs font-semibold text-emerald-400">{ui.phoneFormSent}</p>
            </div>
          ) : phoneSubmitStatus === 'error' ? (
            <div className="flex flex-1 flex-col items-center justify-center gap-3 px-4 text-center">
              <div className="flex h-16 w-16 items-center justify-center rounded-full border-2 border-orange-400 bg-orange-500/15 text-2xl font-extrabold text-orange-400">
                !
              </div>
              <p className="text-[11.5px] leading-relaxed font-medium text-orange-300">
                {ui.phoneFormError}
              </p>
              <p className="pt-1 text-[10.5px] font-medium text-zinc-300/90">
                {ui.phoneFormExitHint}
              </p>
            </div>
          ) : (
            <>
              <span className="pointer-events-none absolute left-4 top-2.5 text-[11px] font-semibold text-zinc-200">
                {new Intl.DateTimeFormat(locale === 'uk' ? 'uk-UA' : 'en-GB', {
                  hour: '2-digit',
                  minute: '2-digit',
                  hour12: false,
                }).format(new Date())}
              </span>
              <div className="flex flex-1 flex-col justify-center overflow-hidden pt-4">
                <h3
                  style={
                    phoneArrived
                      ? { animation: 'ddPhoneHeadingSlide 420ms cubic-bezier(0.22, 1, 0.36, 1) both' }
                      : undefined
                  }
                  className="text-center text-sm font-extrabold tracking-tight text-amber-400"
                >
                  {ui.phoneFormHeading}
                </h3>

                <form
                  onSubmit={handleContactSubmit}
                  style={
                    phoneArrived
                      ? { animation: 'ddPhoneFieldsIn 420ms cubic-bezier(0.22, 1, 0.36, 1) 80ms both' }
                      : undefined
                  }
                  className="mt-2.5 space-y-2"
                >
                  <div>
                    <label className="mb-0.5 block text-[10px] font-medium text-zinc-400">
                      {ui.phoneFormName} *
                    </label>
                    <input
                      type="text"
                      required
                      value={contactDraft.name}
                      onChange={(e) => updateContactField('name', e.target.value)}
                      style={{ outline: 'none', boxShadow: 'none', colorScheme: 'dark', backgroundColor: '#101622' }}
                      className="w-full rounded-lg border border-white/12 bg-[#101622] px-2.5 py-1.5 text-[11px] text-zinc-100 outline-none ring-0 transition-colors focus:border-amber-400/75 focus:bg-[#101622] focus:outline-none focus:ring-0 focus-visible:outline-none"
                    />
                  </div>

                  <div>
                    <label className="mb-0.5 block text-[10px] font-medium text-zinc-400">
                      {ui.phoneFormEmail} *
                    </label>
                    <input
                      type="email"
                      required
                      value={contactDraft.email}
                      onChange={(e) => updateContactField('email', e.target.value)}
                      style={{ outline: 'none', boxShadow: 'none', colorScheme: 'dark', backgroundColor: '#101622' }}
                      className="w-full rounded-lg border border-white/12 bg-[#101622] px-2.5 py-1.5 text-[11px] text-zinc-100 outline-none ring-0 transition-colors focus:border-amber-400/75 focus:bg-[#101622] focus:outline-none focus:ring-0 focus-visible:outline-none"
                    />
                  </div>

                  <div>
                    <div className="mb-0.5 flex items-center justify-between text-[10px] font-medium text-zinc-400">
                      <span>{ui.phoneFormSubject}</span>
                      <span className="text-[9px] text-zinc-500">{ui.phoneFormSubjectOpt}</span>
                    </div>
                    <input
                      type="text"
                      value={contactDraft.subject}
                      onChange={(e) => updateContactField('subject', e.target.value)}
                      style={{ outline: 'none', boxShadow: 'none', colorScheme: 'dark', backgroundColor: '#101622' }}
                      className="w-full rounded-lg border border-white/12 bg-[#101622] px-2.5 py-1.5 text-[11px] text-zinc-100 outline-none ring-0 transition-colors focus:border-amber-400/75 focus:bg-[#101622] focus:outline-none focus:ring-0 focus-visible:outline-none"
                    />
                  </div>

                  <div>
                    <label className="mb-0.5 block text-[10px] font-medium text-zinc-400">
                      {ui.phoneFormMessage} *
                    </label>
                    <div className="overflow-hidden rounded-lg border border-white/12 bg-[#101622] px-2.5 py-1.5 transition-colors focus-within:border-amber-400/75">
                      <textarea
                        ref={messageInputRef}
                        required
                        rows={2}
                        value={contactDraft.message}
                        onChange={(e) => {
                          updateContactField('message', e.target.value);
                          const el = e.currentTarget;
                          el.style.height = 'auto';
                          el.style.height = `${Math.min(114, Math.max(46, el.scrollHeight))}px`;
                        }}
                        style={{
                          outline: 'none',
                          boxShadow: 'none',
                          colorScheme: 'dark',
                          backgroundColor: '#101622',
                          minHeight: '46px',
                          maxHeight: '114px',
                        }}
                        className="block w-full resize-none overflow-y-auto border-0 bg-[#101622] p-0 pr-1 text-[11px] text-zinc-100 outline-none ring-0 focus:bg-[#101622] focus:outline-none focus:ring-0 focus-visible:outline-none"
                      />
                    </div>
                  </div>

                  <button
                    type="submit"
                    disabled={phoneSubmitting}
                    className="btn-tactile mt-1 flex w-full items-center justify-center gap-1.5 rounded-lg bg-amber-400 px-3 py-2 text-[11px] font-semibold text-zinc-950 shadow-lg shadow-amber-500/20 transition-colors hover:bg-amber-300 disabled:opacity-60"
                  >
                    <Send className="h-3 w-3" />
                    <span>{phoneSubmitting ? ui.phoneFormSending : ui.phoneFormSubmit}</span>
                  </button>
                </form>
              </div>

              <p className="pt-1.5 text-center text-[10px] font-medium text-zinc-300/90">
                {ui.phoneFormExitHint}
              </p>
            </>
          )}
        </div>
      )}

      {/* Floating Cursor Micro-Cue with frosted blur backdrop (fixed invalid /94 opacity class) */}
      <div
        ref={hoverPillRef}
        aria-hidden="true"
        style={{ opacity: 0 }}
        className="pointer-events-none fixed left-0 top-0 z-40 hidden md:flex items-center gap-1.5 rounded-full border border-white/20 bg-[#0a0f18]/80 px-3 py-1 text-[11px] font-medium text-zinc-100 shadow-xl backdrop-blur-md will-change-transform transition-opacity duration-150"
      >
        <span className="h-1.5 w-1.5 rounded-full bg-amber-400" />
        <span ref={hoverPillLabelRef} />
      </div>
    </div>
  );
};
