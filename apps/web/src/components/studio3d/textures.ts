import * as THREE from 'three';

export interface PbrTextureSet {
  map: THREE.CanvasTexture;
  bumpMap: THREE.CanvasTexture;
  roughnessMap: THREE.CanvasTexture;
}

function configureTexture(
  canvas: HTMLCanvasElement,
  isColor: boolean,
  anisotropy: number,
  repeatX = 1,
  repeatY = 1
): THREE.CanvasTexture {
  const tex = new THREE.CanvasTexture(canvas);
  tex.colorSpace = isColor ? THREE.SRGBColorSpace : THREE.NoColorSpace;
  tex.wrapS = THREE.RepeatWrapping;
  tex.wrapT = THREE.RepeatWrapping;
  tex.repeat.set(repeatX, repeatY);
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Wide-plank European oak / walnut PBR texture generator (albedo + bump + roughness)
 */
export function createWoodPbrTextures(
  opts: {
    baseColors: string[];
    grainColor: string;
    planks: number;
    repeatX?: number;
    repeatY?: number;
    baseRoughness?: number;
    size?: number;
  },
  anisotropy: number
): PbrTextureSet {
  const size = opts.size ?? 1024;
  const albedoC = document.createElement('canvas');
  const bumpC = document.createElement('canvas');
  const roughC = document.createElement('canvas');
  albedoC.width = bumpC.width = roughC.width = size;
  albedoC.height = bumpC.height = roughC.height = size;

  const actx = albedoC.getContext('2d')!;
  const bctx = bumpC.getContext('2d')!;
  const rctx = roughC.getContext('2d')!;

  const baseR = Math.round((opts.baseRoughness ?? 0.58) * 255);
  bctx.fillStyle = '#808080';
  bctx.fillRect(0, 0, size, size);
  rctx.fillStyle = `rgb(${baseR},${baseR},${baseR})`;
  rctx.fillRect(0, 0, size, size);

  const plankH = size / opts.planks;

  for (let i = 0; i < opts.planks; i++) {
    const y = i * plankH;
    const baseHex = opts.baseColors[i % opts.baseColors.length];
    actx.fillStyle = baseHex;
    actx.fillRect(0, y, size, plankH);

    // Subtle tonal variation per plank
    const rShift = Math.round(Math.sin(i * 4.1) * 18);
    const pr = THREE.MathUtils.clamp(baseR + rShift, 60, 235);
    rctx.fillStyle = `rgb(${pr},${pr},${pr})`;
    rctx.fillRect(0, y, size, plankH);

    // Fine organic wood fibers
    for (let f = 0; f < 34; f++) {
      const fy = y + ((f + 0.5) / 34) * plankH;
      const waveA = Math.sin(i * 2.1 + f * 0.7) * 5.5;
      const waveB = Math.cos(i * 1.4 + f * 0.9) * 4.2;
      const alpha = 0.05 + ((f * 7 + i * 3) % 5) * 0.025;

      actx.strokeStyle = opts.grainColor;
      actx.globalAlpha = alpha;
      actx.lineWidth = 1 + (f % 3) * 0.7;
      actx.beginPath();
      actx.moveTo(0, fy);
      actx.bezierCurveTo(size * 0.33, fy + waveA, size * 0.66, fy + waveB, size, fy);
      actx.stroke();

      bctx.strokeStyle = f % 2 === 0 ? 'rgba(205,205,205,0.16)' : 'rgba(60,60,60,0.18)';
      bctx.lineWidth = 1.2;
      bctx.beginPath();
      bctx.moveTo(0, fy);
      bctx.bezierCurveTo(size * 0.33, fy + waveA, size * 0.66, fy + waveB, size, fy);
      bctx.stroke();

      rctx.strokeStyle = f % 3 === 0 ? 'rgba(255,255,255,0.08)' : 'rgba(0,0,0,0.06)';
      rctx.lineWidth = 1.5;
      rctx.beginPath();
      rctx.moveTo(0, fy);
      rctx.bezierCurveTo(size * 0.33, fy + waveA, size * 0.66, fy + waveB, size, fy);
      rctx.stroke();
    }
    actx.globalAlpha = 1;

    // Occasional subtle wood knot
    if (i % 3 === 1) {
      const kx = ((i * 271) % 720) + 140;
      const ky = y + plankH * 0.52;
      const knotGrad = actx.createRadialGradient(kx, ky, 2, kx, ky, 22);
      knotGrad.addColorStop(0, 'rgba(24,14,8,0.45)');
      knotGrad.addColorStop(0.55, 'rgba(35,20,12,0.18)');
      knotGrad.addColorStop(1, 'rgba(0,0,0,0)');
      actx.fillStyle = knotGrad;
      actx.beginPath();
      actx.ellipse(kx, ky, 26, 9, 0, 0, Math.PI * 2);
      actx.fill();
    }

    // Beveled dark plank seam & staggered end joint
    actx.fillStyle = 'rgba(14, 9, 6, 0.52)';
    actx.fillRect(0, y, size, 2.5);
    bctx.fillStyle = '#181818';
    bctx.fillRect(0, y, size, 3);
    rctx.fillStyle = '#e8e8e8';
    rctx.fillRect(0, y, size, 3);

    const jointX = ((i * 389 + 150) % 780) + 90;
    actx.fillStyle = 'rgba(14, 9, 6, 0.45)';
    actx.fillRect(jointX, y, 2, plankH);
    bctx.fillStyle = '#222222';
    bctx.fillRect(jointX, y, 2.5, plankH);
  }

  return {
    map: configureTexture(albedoC, true, anisotropy, opts.repeatX ?? 1, opts.repeatY ?? 1),
    bumpMap: configureTexture(bumpC, false, anisotropy, opts.repeatX ?? 1, opts.repeatY ?? 1),
    roughnessMap: configureTexture(roughC, false, anisotropy, opts.repeatX ?? 1, opts.repeatY ?? 1),
  };
}

/**
 * Architectural Venetian matte plaster texture for walls
 */
export function createPlasterPbrTextures(
  baseHex: string,
  anisotropy: number
): PbrTextureSet {
  const size = 512;
  const albedoC = document.createElement('canvas');
  const bumpC = document.createElement('canvas');
  const roughC = document.createElement('canvas');
  albedoC.width = bumpC.width = roughC.width = size;
  albedoC.height = bumpC.height = roughC.height = size;

  const actx = albedoC.getContext('2d')!;
  const bctx = bumpC.getContext('2d')!;
  const rctx = roughC.getContext('2d')!;

  actx.fillStyle = baseHex;
  actx.fillRect(0, 0, size, size);
  bctx.fillStyle = '#808080';
  bctx.fillRect(0, 0, size, size);
  rctx.fillStyle = '#d8d8d8';
  rctx.fillRect(0, 0, size, size);

  // Soft mineral trowel mottling
  for (let i = 0; i < 160; i++) {
    const x = (i * 137) % size;
    const y = (i * 211) % size;
    const rad = 28 + (i % 5) * 16;
    const light = i % 2 === 0;
    const g = actx.createRadialGradient(x, y, 2, x, y, rad);
    g.addColorStop(0, light ? 'rgba(255,250,242,0.032)' : 'rgba(0,0,0,0.04)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    actx.fillStyle = g;
    actx.fillRect(x - rad, y - rad, rad * 2, rad * 2);

    const bg = bctx.createRadialGradient(x, y, 2, x, y, rad);
    bg.addColorStop(0, light ? 'rgba(215,215,215,0.12)' : 'rgba(40,40,40,0.12)');
    bg.addColorStop(1, 'rgba(128,128,128,0)');
    bctx.fillStyle = bg;
    bctx.fillRect(x - rad, y - rad, rad * 2, rad * 2);
  }

  // Fine plaster mineral grain tiled via createPattern (replaces 4,500 individual fillRects)
  const grainTile = document.createElement('canvas');
  grainTile.width = grainTile.height = 128;
  const gCtx = grainTile.getContext('2d')!;
  for (let i = 0; i < 360; i++) {
    const x = (i * 73 + (i % 19) * 13) % 128;
    const y = (i * 151 + (i % 23) * 17) % 128;
    gCtx.fillStyle = i % 2 === 0 ? 'rgba(255,255,255,0.09)' : 'rgba(0,0,0,0.09)';
    gCtx.fillRect(x, y, 1.5, 1.5);
  }
  const grainPat = bctx.createPattern(grainTile, 'repeat');
  if (grainPat) {
    bctx.fillStyle = grainPat;
    bctx.fillRect(0, 0, size, size);
  }

  return {
    map: configureTexture(albedoC, true, anisotropy, 2.5, 1.5),
    bumpMap: configureTexture(bumpC, false, anisotropy, 2.5, 1.5),
    roughnessMap: configureTexture(roughC, false, anisotropy, 2.5, 1.5),
  };
}

/**
 * Woven wool & boucle textile PBR textures for armchair and floor rug
 */
export function createFabricTextures(
  baseHex: string,
  accentHex: string,
  anisotropy: number,
  isRug = false
): { map: THREE.CanvasTexture; bumpMap: THREE.CanvasTexture } {
  const size = isRug ? 1024 : 512;
  const c = document.createElement('canvas');
  const b = document.createElement('canvas');
  c.width = b.width = size;
  c.height = b.height = size;
  const ctx = c.getContext('2d')!;
  const bctx = b.getContext('2d')!;

  ctx.fillStyle = baseHex;
  ctx.fillRect(0, 0, size, size);
  bctx.fillStyle = '#808080';
  bctx.fillRect(0, 0, size, size);

  // Fast pattern-tiled woven checkerboard (replaces ~32,000 fillRect calls with 2 fillRects!)
  const step = isRug ? 8 : 6;
  const tileSize = step * 2;
  const aTile = document.createElement('canvas');
  const bTile = document.createElement('canvas');
  aTile.width = aTile.height = bTile.width = bTile.height = tileSize;
  const atCtx = aTile.getContext('2d')!;
  const btCtx = bTile.getContext('2d')!;

  for (let ty = 0; ty < 2; ty++) {
    for (let tx = 0; tx < 2; tx++) {
      const alt = (tx + ty) % 2 === 0;
      atCtx.fillStyle = alt ? 'rgba(255,255,255,0.045)' : 'rgba(0,0,0,0.065)';
      atCtx.fillRect(tx * step, ty * step, step - 1, step - 1);
      btCtx.fillStyle = alt ? '#b8b8b8' : '#4a4a4a';
      btCtx.fillRect(tx * step, ty * step, step - 1, step - 1);
    }
  }
  const aPat = ctx.createPattern(aTile, 'repeat');
  if (aPat) {
    ctx.fillStyle = aPat;
    ctx.fillRect(0, 0, size, size);
  }
  const bPat = bctx.createPattern(bTile, 'repeat');
  if (bPat) {
    bctx.fillStyle = bPat;
    bctx.fillRect(0, 0, size, size);
  }

  if (isRug) {
    // Minimal Scandinavian architectural rug lines
    ctx.strokeStyle = accentHex;
    ctx.globalAlpha = 0.28;
    ctx.lineWidth = 10;
    ctx.strokeRect(48, 48, size - 96, size - 96);
    ctx.lineWidth = 3;
    ctx.strokeRect(76, 76, size - 152, size - 152);

    // Subtle transverse weave bands
    ctx.globalAlpha = 0.14;
    ctx.lineWidth = 4;
    for (let k = 1; k <= 3; k++) {
      const yy = (size / 4) * k;
      ctx.beginPath();
      ctx.moveTo(90, yy);
      ctx.lineTo(size - 90, yy);
      ctx.stroke();
    }
    ctx.globalAlpha = 1;
  }

  return {
    map: configureTexture(c, true, anisotropy, isRug ? 1 : 4, isRug ? 1 : 4),
    bumpMap: configureTexture(b, false, anisotropy, isRug ? 1 : 4, isRug ? 1 : 4),
  };
}

/**
 * Atmospheric European blue-hour twilight panorama outside the apartment window
 */
export function createTwilightCityTexture(anisotropy: number): THREE.CanvasTexture {
  const w = 2048;
  const h = 1280;
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  const ctx = c.getContext('2d')!;

  // Smooth photorealistic blue-hour to warm golden-peach horizon
  const sky = ctx.createLinearGradient(0, 0, 0, h);
  sky.addColorStop(0.0, '#091122');
  sky.addColorStop(0.28, '#13223e');
  sky.addColorStop(0.54, '#24375a');
  sky.addColorStop(0.72, '#4a4766');
  sky.addColorStop(0.84, '#84595e');
  sky.addColorStop(0.94, '#b87659');
  sky.addColorStop(1.0, '#7c4d44');
  ctx.fillStyle = sky;
  ctx.fillRect(0, 0, w, h);

  // Soft sunset afterglow low on the horizon
  const sunGlow = ctx.createRadialGradient(w * 0.34, h * 0.88, 20, w * 0.34, h * 0.88, 860);
  sunGlow.addColorStop(0.0, 'rgba(255, 188, 122, 0.45)');
  sunGlow.addColorStop(0.35, 'rgba(220, 128, 102, 0.22)');
  sunGlow.addColorStop(0.72, 'rgba(92, 108, 158, 0.08)');
  sunGlow.addColorStop(1.0, 'rgba(0, 0, 0, 0)');
  ctx.fillStyle = sunGlow;
  ctx.fillRect(0, 0, w, h);

  // Subtle high twilight stars (delicate pinpoints, not blotches)
  for (let i = 0; i < 90; i++) {
    const sx = (i * 293 + 41) % w;
    const sy = (i * 137 + 19) % Math.floor(h * 0.42);
    const alpha = 0.14 + ((i * 19) % 5) * 0.09;
    ctx.fillStyle = `rgba(225, 238, 255, ${alpha})`;
    ctx.beginPath();
    ctx.arc(sx, sy, (i % 3 === 0 ? 1.3 : 0.85), 0, Math.PI * 2);
    ctx.fill();
  }

  // Layered wispy backlit dusk clouds
  const cloudBands = [
    [320, 380, 420, 42, 'rgba(148, 166, 208, 0.12)'],
    [980, 310, 520, 48, 'rgba(140, 162, 204, 0.11)'],
    [1640, 420, 460, 44, 'rgba(165, 164, 198, 0.12)'],
    [540, 620, 580, 46, 'rgba(222, 156, 132, 0.14)'],
    [1360, 590, 560, 44, 'rgba(205, 148, 136, 0.13)'],
    [760, 760, 640, 38, 'rgba(248, 178, 128, 0.16)'],
  ] as const;

  cloudBands.forEach(([cx, cy, rx, ry, col]) => {
    const cg = ctx.createRadialGradient(cx, cy, 10, cx, cy, rx);
    cg.addColorStop(0, col);
    cg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = cg;
    ctx.beginPath();
    ctx.ellipse(cx, cy, rx, ry, -0.03, 0, Math.PI * 2);
    ctx.fill();
  });

  // Distant atmospheric ridge / hills
  ctx.fillStyle = '#1b2338';
  ctx.beginPath();
  ctx.moveTo(0, h);
  ctx.lineTo(0, h * 0.78);
  for (let x = 0; x <= w; x += 64) {
    const ridgeY =
      h * 0.78 -
      Math.sin(x * 0.0028) * 38 -
      Math.cos(x * 0.0065) * 18 -
      Math.sin(x * 0.012) * 8;
    ctx.lineTo(x, ridgeY);
  }
  ctx.lineTo(w, h);
  ctx.closePath();
  ctx.fill();

  // Midground misty European skyline (fine realistic scale, pitched roofs & towers)
  let mx = 0;
  let mIdx = 0;
  while (mx < w) {
    const bw = 42 + ((mIdx * 37) % 68);
    const bh = 110 + ((mIdx * 71 + (mIdx % 3) * 43) % 165);
    const topY = h * 0.88 - bh;
    ctx.fillStyle = mIdx % 2 === 0 ? '#151c2e' : '#182034';
    ctx.fillRect(mx, topY, bw + 2, h - topY);

    // Occasional pitched European roof or subtle spire
    if (mIdx % 4 === 1) {
      ctx.beginPath();
      ctx.moveTo(mx - 2, topY);
      ctx.lineTo(mx + bw * 0.5, topY - 22);
      ctx.lineTo(mx + bw + 2, topY);
      ctx.closePath();
      ctx.fill();
    }

    // Tiny realistic distant micro-windows
    for (let wy = topY + 14; wy < h * 0.9; wy += 16) {
      for (let wx = mx + 7; wx < mx + bw - 8; wx += 11) {
        const hsh = (wx * 17 + wy * 31 + mIdx * 23) % 19;
        if (hsh === 0 || hsh === 4) {
          ctx.fillStyle =
            hsh === 0 ? 'rgba(255, 206, 136, 0.42)' : 'rgba(182, 214, 255, 0.25)';
          ctx.fillRect(wx, wy, 3.5, 5);
        }
      }
    }
    mx += bw;
    mIdx++;
  }

  // Atmospheric valley haze veil separating midground from foreground
  const mist = ctx.createLinearGradient(0, h * 0.68, 0, h * 0.96);
  mist.addColorStop(0, 'rgba(62, 68, 96, 0)');
  mist.addColorStop(0.55, 'rgba(128, 98, 102, 0.26)');
  mist.addColorStop(1, 'rgba(30, 34, 52, 0.55)');
  ctx.fillStyle = mist;
  ctx.fillRect(0, h * 0.68, w, h * 0.32);

  // Foreground dark tree canopy & soft distant street bokeh along bottom edge
  for (let i = 0; i < 36; i++) {
    const tx = (i / 35) * w + Math.sin(i * 4.3) * 28;
    const ty = h * 0.93 + Math.cos(i * 2.1) * 28;
    const rad = 52 + (i % 4) * 24;
    ctx.fillStyle = i % 2 === 0 ? '#0c111b' : '#101624';
    ctx.beginPath();
    ctx.arc(tx, ty, rad, 0, Math.PI * 2);
    ctx.fill();
  }

  // Delicate warm evening streetlight bokeh peeking through trees
  for (let i = 0; i < 24; i++) {
    const lx = 60 + i * 84 + ((i * 29) % 30);
    const ly = h * 0.87 + ((i * 17) % 45);
    const lg = ctx.createRadialGradient(lx, ly, 0.5, lx, ly, 16);
    lg.addColorStop(0, 'rgba(255, 205, 130, 0.72)');
    lg.addColorStop(0.35, 'rgba(255, 180, 96, 0.22)');
    lg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = lg;
    ctx.beginPath();
    ctx.arc(lx, ly, 16, 0, Math.PI * 2);
    ctx.fill();
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Open Laptop Screen: Windows Installer (DevDialogue-Setup-x64.exe)
 */
export function createLaptopInstallerTexture(anisotropy: number): {
  texture: THREE.CanvasTexture;
  update: (elapsed: number, versionTag?: string) => void;
} {
  const c = document.createElement('canvas');
  c.width = 1024;
  c.height = 640;
  const ctx = c.getContext('2d')!;
  const texture = new THREE.CanvasTexture(c);
  texture.colorSpace = THREE.SRGBColorSpace;
  texture.anisotropy = anisotropy;

  const draw = (elapsed: number, versionTag = 'v1.0.0') => {
    // Sleek dark Windows 11 wallpaper backdrop
    const bg = ctx.createLinearGradient(0, 0, 1024, 640);
    bg.addColorStop(0, '#0a1224');
    bg.addColorStop(0.5, '#132544');
    bg.addColorStop(1, '#0c1628');
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, 1024, 640);

    // Subtle soft ambient wallpaper wave
    const orb = ctx.createRadialGradient(780, 180, 20, 780, 180, 360);
    orb.addColorStop(0, 'rgba(56, 189, 248, 0.28)');
    orb.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = orb;
    ctx.fillRect(0, 0, 1024, 640);

    // Centered Installer Dialog Window
    const wx = 132;
    const wy = 72;
    const ww = 760;
    const wh = 456;

    ctx.fillStyle = 'rgba(13, 18, 29, 0.94)';
    ctx.beginPath();
    ctx.roundRect(wx, wy, ww, wh, 20);
    ctx.fill();
    ctx.strokeStyle = 'rgba(255,255,255,0.14)';
    ctx.lineWidth = 2;
    ctx.stroke();

    // Title bar
    const cleanVer = versionTag.replace(/^v/i, '');
    ctx.fillStyle = '#94a3b8';
    ctx.font = '500 18px system-ui, sans-serif';
    ctx.fillText(`DevDialogue-Setup-${cleanVer}-x64.exe`, wx + 32, wy + 44);
    ctx.fillStyle = '#38bdf8';
    ctx.font = '600 16px ui-monospace, monospace';
    ctx.fillText(`${versionTag.toUpperCase()} · WINDOWS x64`, wx + ww - 235, wy + 44);

    // App Icon Badge
    const ix = wx + 44;
    const iy = wy + 84;
    const iconGrad = ctx.createLinearGradient(ix, iy, ix + 84, iy + 84);
    iconGrad.addColorStop(0, '#f59e0b');
    iconGrad.addColorStop(1, '#d97706');
    ctx.fillStyle = iconGrad;
    ctx.beginPath();
    ctx.roundRect(ix, iy, 84, 84, 18);
    ctx.fill();
    ctx.fillStyle = '#111827';
    ctx.font = '800 36px ui-monospace, monospace';
    ctx.fillText('>_', ix + 18, iy + 56);

    // Installer Heading
    ctx.fillStyle = '#f8fafc';
    ctx.font = '700 34px system-ui, sans-serif';
    ctx.fillText('Dev Dialogue Setup', ix + 112, iy + 38);
    ctx.fillStyle = '#94a3b8';
    ctx.font = '400 20px system-ui, sans-serif';
    ctx.fillText('Qt 6 Desktop · Офлайн AI · 3D Аватар · SQLite AES-256', ix + 112, iy + 72);

    // Animated install progress bar
    const cycle = (elapsed * 0.22) % 1;
    const pct = Math.min(1, cycle * 1.18);
    const bx = wx + 44;
    const by = wy + 224;
    const bw = ww - 88;
    ctx.fillStyle = '#1e293b';
    ctx.beginPath();
    ctx.roundRect(bx, by, bw, 18, 9);
    ctx.fill();

    const barGrad = ctx.createLinearGradient(bx, by, bx + bw, by);
    barGrad.addColorStop(0, '#38bdf8');
    barGrad.addColorStop(1, '#f2b458');
    ctx.fillStyle = barGrad;
    ctx.beginPath();
    ctx.roundRect(bx, by, Math.max(24, bw * pct), 18, 9);
    ctx.fill();

    ctx.fillStyle = '#cbd5e1';
    ctx.font = '500 18px ui-monospace, monospace';
    const stageText =
      pct < 0.35
        ? 'Розпакування Qt 6 Runtime...'
        : pct < 0.72
          ? 'Налаштування локального AI та 3D-аватара...'
          : pct < 0.98
            ? 'Створення ярлика на робочому столі...'
            : 'Готово до запуску — DevDialogue.exe';
    ctx.fillText(stageText, bx, by + 50);
    ctx.fillStyle = '#f2b458';
    ctx.fillText(`${Math.round(pct * 100)}%`, bx + bw - 56, by + 50);

    // Checklist pills
    const checks = ['Без SDK та терміналу', 'Офлайн-режим', 'Автооновлення з GitHub'];
    checks.forEach((label, idx) => {
      const px = bx + idx * 224;
      const py = wy + 318;
      ctx.fillStyle = 'rgba(255,255,255,0.05)';
      ctx.beginPath();
      ctx.roundRect(px, py, 210, 42, 10);
      ctx.fill();
      ctx.fillStyle = '#34d399';
      ctx.font = '700 16px system-ui, sans-serif';
      ctx.fillText('✓', px + 14, py + 27);
      ctx.fillStyle = '#e2e8f0';
      ctx.font = '500 15px system-ui, sans-serif';
      ctx.fillText(label, px + 36, py + 26);
    });

    // Primary button
    ctx.fillStyle = '#f2b458';
    ctx.beginPath();
    ctx.roundRect(wx + ww - 236, wy + wh - 70, 192, 46, 10);
    ctx.fill();
    ctx.fillStyle = '#141008';
    ctx.font = '700 18px system-ui, sans-serif';
    ctx.fillText('Встановити', wx + ww - 186, wy + wh - 40);

    // Taskbar
    ctx.fillStyle = 'rgba(8, 12, 20, 0.85)';
    ctx.fillRect(0, 592, 1024, 48);
    for (let i = 0; i < 5; i++) {
      ctx.fillStyle = i === 2 ? '#f2b458' : 'rgba(255,255,255,0.22)';
      ctx.beginPath();
      ctx.roundRect(432 + i * 36, 605, 22, 22, 5);
      ctx.fill();
    }

    texture.needsUpdate = true;
  };

  draw(0.8);
  return { texture, update: draw };
}

/**
 * Vertical Side Monitor: GitHub Repository & Source Code View
 */
export function createGithubScreenTexture(anisotropy: number): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 640;
  c.height = 1024;
  const ctx = c.getContext('2d')!;

  ctx.fillStyle = '#0d1117';
  ctx.fillRect(0, 0, 640, 1024);

  // GitHub Top Header
  ctx.fillStyle = '#161b22';
  ctx.fillRect(0, 0, 640, 118);
  ctx.fillStyle = '#30363d';
  ctx.fillRect(0, 118, 640, 2);

  // Octocat minimalist emblem circle
  ctx.fillStyle = '#f0f6fc';
  ctx.beginPath();
  ctx.arc(52, 58, 22, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#0d1117';
  ctx.font = '800 22px ui-monospace, monospace';
  ctx.fillText('GH', 39, 66);

  ctx.fillStyle = '#58a6ff';
  ctx.font = '700 26px system-ui, sans-serif';
  ctx.fillText('iberikofer / dev-dialogue', 92, 56);
  ctx.fillStyle = '#8b949e';
  ctx.font = '500 18px ui-monospace, monospace';
  ctx.fillText('Public · Open Source · MIT', 92, 88);

  // Branch & Repo Stats Row
  const badges = [
    ['main', '#238636'],
    ['C++20 / Qt6', '#38bdf8'],
    ['.NET 9', '#a78bfa'],
    ['Next.js', '#f2b458'],
  ];
  let bx = 32;
  badges.forEach(([txt, col]) => {
    const bw = txt.length * 11 + 32;
    ctx.fillStyle = 'rgba(255,255,255,0.06)';
    ctx.beginPath();
    ctx.roundRect(bx, 144, bw, 36, 18);
    ctx.fill();
    ctx.fillStyle = col;
    ctx.beginPath();
    ctx.arc(bx + 16, 162, 5, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#e6edf3';
    ctx.font = '600 16px ui-monospace, monospace';
    ctx.fillText(txt, bx + 28, 168);
    bx += bw + 12;
  });

  // Repository Tree Panel
  ctx.fillStyle = '#161b22';
  ctx.beginPath();
  ctx.roundRect(32, 206, 576, 218, 14);
  ctx.fill();
  ctx.strokeStyle = '#30363d';
  ctx.lineWidth = 2;
  ctx.stroke();

  const folders = [
    ['apps/desktop', 'Qt 6 + QML + C++20 native client'],
    ['apps/api', 'ASP.NET Core .NET 9 + SQLCipher'],
    ['apps/web', 'Next.js 14 + Three.js 3D studio'],
    ['.github/workflows', 'Automated Windows .exe releases'],
  ];
  folders.forEach(([dir, desc], i) => {
    const y = 248 + i * 48;
    if (i > 0) {
      ctx.fillStyle = '#21262d';
      ctx.fillRect(50, y - 28, 540, 1.5);
    }
    ctx.fillStyle = '#58a6ff';
    ctx.font = '600 18px ui-monospace, monospace';
    ctx.fillText(dir, 52, y);
    ctx.fillStyle = '#8b949e';
    ctx.font = '400 15px system-ui, sans-serif';
    ctx.fillText(desc, 270, y);
  });

  // Code Preview Block
  ctx.fillStyle = '#0a0e14';
  ctx.beginPath();
  ctx.roundRect(32, 448, 576, 392, 14);
  ctx.fill();
  ctx.strokeStyle = '#30363d';
  ctx.stroke();

  const codeLines: Array<[string, string][]> = [
    [['// apps/desktop/src/services/InterviewEngine.cpp', '#6e7681']],
    [['class ', '#ff7b72'], ['InterviewSession ', '#ffa657'], ['final {', '#e6edf3']],
    [['  public:', '#ff7b72']],
    [['    explicit ', '#ff7b72'], ['InterviewSession', '#d2a8ff'], ['(Track track, Level lvl);', '#e6edf3']],
    [['    Scorecard ', '#79c0ff'], ['evaluateAnswer', '#d2a8ff'], ['(QStringView reply);', '#e6edf3']],
    [['    void ', '#ff7b72'], ['syncEncryptedSqlite', '#d2a8ff'], ['();', '#e6edf3']],
    [['};', '#e6edf3']],
    [['', '#e6edf3']],
    [['// Automated Release Pipeline', '#6e7681']],
    [['tag: ', '#79c0ff'], ['"latest"', '#a5d6ff']],
    [['artifact: ', '#79c0ff'], ['"DevDialogue-Setup-x64.exe"', '#a5d6ff']],
    [['status: ', '#79c0ff'], ['"passing · verified"', '#3fb950']],
  ];

  codeLines.forEach((parts, idx) => {
    const y = 492 + idx * 29;
    ctx.fillStyle = '#484f58';
    ctx.font = '400 15px ui-monospace, monospace';
    ctx.fillText(String(idx + 1).padStart(2, ' '), 48, y);

    let x = 88;
    parts.forEach(([txt, col]) => {
      ctx.fillStyle = col;
      ctx.font = '500 16px ui-monospace, monospace';
      ctx.fillText(txt, x, y);
      x += ctx.measureText(txt).width;
    });
  });

  // Contribution Heatmap Grid at bottom
  ctx.fillStyle = '#8b949e';
  ctx.font = '600 16px system-ui, sans-serif';
  ctx.fillText('Активність розробки · VNTU IPZ FITKI', 32, 876);

  const greens = ['#161b22', '#0e4429', '#006d32', '#26a641', '#39d353'];
  for (let row = 0; row < 5; row++) {
    for (let col = 0; col < 26; col++) {
      const level = (row * 7 + col * 11 + (col % 3) * 5) % 5;
      ctx.fillStyle = greens[level];
      ctx.beginPath();
      ctx.roundRect(32 + col * 22, 894 + row * 22, 16, 16, 4);
      ctx.fill();
    }
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Smartphone OLED Screen: Direct Developer Contacts & Team Chat
 */
export function createPhoneContactsTexture(anisotropy: number): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 512;
  c.height = 1024;
  const ctx = c.getContext('2d')!;

  const bg = ctx.createLinearGradient(0, 0, 0, 1024);
  bg.addColorStop(0, '#0e1626');
  bg.addColorStop(1, '#090e18');
  ctx.fillStyle = bg;
  ctx.fillRect(0, 0, 512, 1024);

  // Dynamic Island & time
  ctx.fillStyle = '#000000';
  ctx.beginPath();
  ctx.roundRect(182, 24, 148, 36, 18);
  ctx.fill();
  ctx.fillStyle = '#e2e8f0';
  ctx.font = '600 22px system-ui, sans-serif';
  ctx.fillText('21:30', 40, 50);

  // Chat Header
  ctx.fillStyle = '#141f35';
  ctx.beginPath();
  ctx.roundRect(26, 92, 460, 118, 24);
  ctx.fill();
  ctx.strokeStyle = 'rgba(255,255,255,0.1)';
  ctx.lineWidth = 2;
  ctx.stroke();

  ctx.fillStyle = '#f2b458';
  ctx.beginPath();
  ctx.arc(82, 151, 34, 0, Math.PI * 2);
  ctx.fill();
  ctx.fillStyle = '#141008';
  ctx.font = '800 26px system-ui, sans-serif';
  ctx.fillText('DD', 62, 160);

  ctx.fillStyle = '#f8fafc';
  ctx.font = '700 26px system-ui, sans-serif';
  ctx.fillText('Команда Dev Dialogue', 132, 144);
  ctx.fillStyle = '#34d399';
  ctx.font = '500 18px system-ui, sans-serif';
  ctx.fillText('● ВНТУ · ІПЗ ФІТКІ · онлайн', 132, 178);

  // Incoming Message Bubble
  ctx.fillStyle = '#1b2944';
  ctx.beginPath();
  ctx.roundRect(26, 240, 412, 172, 24);
  ctx.fill();
  ctx.fillStyle = '#f1f5f9';
  ctx.font = '500 23px system-ui, sans-serif';
  ctx.fillText('Привіт! Ми створили Dev Dialogue,', 50, 290);
  ctx.fillText('щоб кожен міг спокійно готуватись', 50, 326);
  ctx.fillText('до IT-співбесід просто вдома.', 50, 362);
  ctx.fillStyle = '#94a3b8';
  ctx.font = '400 16px ui-monospace, monospace';
  ctx.fillText('21:28', 370, 396);

  // Team Contact & Feedback Cards
  const members = [
    ['Звʼязатися з авторами', 'Команда ВНТУ · ІПЗ ФІТКІ', 'github.com/iberikofer', '#38bdf8'],
    ['Повідомити про помилку', 'Баги інсталятора, AI, аудіо', 'issues/new · GitHub', '#f2b458'],
    ['Запропонувати ідею', 'Нові треки та покращення', 'dev-dialogue · Open Source', '#34d399'],
  ];

  members.forEach(([name, role, handle, dot], idx) => {
    const y = 446 + idx * 144;
    ctx.fillStyle = 'rgba(255,255,255,0.055)';
    ctx.beginPath();
    ctx.roundRect(26, y, 460, 124, 22);
    ctx.fill();
    ctx.strokeStyle = 'rgba(255,255,255,0.09)';
    ctx.stroke();

    ctx.fillStyle = dot;
    ctx.beginPath();
    ctx.arc(76, y + 62, 26, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#f8fafc';
    ctx.font = '700 22px system-ui, sans-serif';
    ctx.fillText(name, 122, y + 48);
    ctx.fillStyle = '#cbd5e1';
    ctx.font = '400 18px system-ui, sans-serif';
    ctx.fillText(role, 122, y + 78);
    ctx.fillStyle = '#f2b458';
    ctx.font = '500 16px ui-monospace, monospace';
    ctx.fillText(handle, 122, y + 105);
  });

  // Bottom quick action button
  ctx.fillStyle = '#f2b458';
  ctx.beginPath();
  ctx.roundRect(26, 912, 460, 74, 22);
  ctx.fill();
  ctx.fillStyle = '#141008';
  ctx.font = '700 23px system-ui, sans-serif';
  ctx.fillText('Повідомити про помилку', 110, 958);

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

export interface NotebookSpreadData {
  pageNumLeft: string;
  pageNumRight: string;
  leftTitle: string;
  leftBody: string[];
  leftBadge: string;
  rightTitle: string;
  rightPoints: Array<[string, string]>;
}

const FAQ_SPREADS: NotebookSpreadData[] = [
  {
    pageNumLeft: '01',
    pageNumRight: '02',
    leftTitle: 'Офлайн AI та API-ключі',
    leftBody: [
      'Програма працює повністю локально',
      'одразу після встановлення — жодних',
      'ключів, реєстрацій чи інтернету.',
      '',
      'Вбудований рушій генерує реальні',
      'питання й детальний scorecard.',
    ],
    leftBadge: 'ОФЛАЙН РЕЖИМ · ГОТОВО',
    rightTitle: 'Гнучке підключення LLM',
    rightPoints: [
      ['Локальний режим', 'Миттєві відповіді без затримок'],
      ['Groq (Llama 3.1)', 'Опціонально в налаштуваннях'],
      ['OpenRouter / OpenAI', 'Будь-який сумісний API-ключ'],
    ],
  },
  {
    pageNumLeft: '03',
    pageNumRight: '04',
    leftTitle: 'Windows SmartScreen',
    leftBody: [
      'Open-source студентські інсталятори',
      'не мають платного EV-сертифіката,',
      'тому Windows може показати синій',
      'екран перевірки видавця.',
      '',
      'Увесь код білду відкритий у GitHub.',
    ],
    leftBadge: 'GITHUB ACTIONS · ВІДКРИТО',
    rightTitle: 'Як запустити за 2 кліки',
    rightPoints: [
      ['Крок 1', 'Натисніть «Докладніше» у вікні'],
      ['Крок 2', 'Оберіть «Виконати в будь-якому разі»'],
      ['Перевірка', 'Workflow: desktop-release.yml'],
    ],
  },
  {
    pageNumLeft: '05',
    pageNumRight: '06',
    leftTitle: 'Приватність даних',
    leftBody: [
      'Історія співбесід, транскрипти та',
      'оцінки залишаються виключно на',
      'твоєму ПК у локальній базі даних.',
      '',
      'Шифрування SQLCipher AES-256 +',
      'ключ захищений Windows DPAPI.',
    ],
    leftBadge: 'SQLCIPHER · AES-256',
    rightTitle: 'Локально чи сервер',
    rightPoints: [
      ['Encrypted SQLite', 'Перемикач у меню Акаунт → Сервер'],
      ['Нуль трекінгу', 'Дані не передаються третім особам'],
      ['Експорт звітів', 'Повна історія прогресу вдома'],
    ],
  },
  {
    pageNumLeft: '07',
    pageNumRight: '08',
    leftTitle: 'Безкоштовний Open Source',
    leftBody: [
      'Dev Dialogue створено студентами',
      'ВНТУ (ІПЗ ФІТКІ) для підготовки',
      'розробників до перших співбесід.',
      '',
      'Без підписок, лімітів чи реклами —',
      'увесь код доступний на GitHub.',
    ],
    leftBadge: '100% БЕЗКОШТОВНО · MIT',
    rightTitle: 'Напрямки та рівні',
    rightPoints: [
      ['5 IT-треків', 'Frontend · Backend · DevOps · QA · PM'],
      ['3 рівні', 'Trainee · Junior · Middle'],
      ['2 мови', 'Українська та English інтервʼю'],
    ],
  },
];

function renderSingleNotebookPage(
  ctx: CanvasRenderingContext2D,
  xOffset: number,
  pageW: number,
  pageH: number,
  side: 'left' | 'right',
  spread: NotebookSpreadData
): void {
  // Warm archival paper base
  ctx.fillStyle = '#ddd3c2';
  ctx.fillRect(xOffset, 0, pageW, pageH);

  // Subtle paper grain & vignette near spine
  const spineGrad =
    side === 'left'
      ? ctx.createLinearGradient(xOffset + pageW - 68, 0, xOffset + pageW, 0)
      : ctx.createLinearGradient(xOffset, 0, xOffset + 68, 0);
  if (side === 'left') {
    spineGrad.addColorStop(0, 'rgba(50, 34, 18, 0)');
    spineGrad.addColorStop(1, 'rgba(42, 28, 15, 0.34)');
  } else {
    spineGrad.addColorStop(0, 'rgba(42, 28, 15, 0.34)');
    spineGrad.addColorStop(1, 'rgba(50, 34, 18, 0)');
  }
  ctx.fillStyle = spineGrad;
  ctx.fillRect(side === 'left' ? xOffset + pageW - 68 : xOffset, 0, 68, pageH);

  // Fine ruled lines
  ctx.strokeStyle = 'rgba(90, 106, 132, 0.24)';
  ctx.lineWidth = 1.5;
  for (let y = 104; y < pageH - 64; y += 44) {
    ctx.beginPath();
    ctx.moveTo(xOffset + 42, y);
    ctx.lineTo(xOffset + pageW - 42, y);
    ctx.stroke();
  }

  // Page number in outer bottom corner
  ctx.fillStyle = '#786b59';
  ctx.font = '600 18px ui-monospace, monospace';
  const num = side === 'left' ? spread.pageNumLeft : spread.pageNumRight;
  ctx.fillText(num, side === 'left' ? xOffset + 44 : xOffset + pageW - 72, pageH - 34);

  if (side === 'left') {
    ctx.fillStyle = '#0f172a';
    ctx.font = '700 32px Georgia, serif';
    ctx.fillText(spread.leftTitle, xOffset + 44, 86);

    ctx.fillStyle = 'rgba(217, 138, 36, 0.4)';
    ctx.fillRect(xOffset + 42, 94, Math.min(pageW - 96, spread.leftTitle.length * 16), 8);

    ctx.fillStyle = '#1e293b';
    ctx.font = '500 22px system-ui, sans-serif';
    spread.leftBody.forEach((line, idx) => {
      if (line) ctx.fillText(line, xOffset + 44, 168 + idx * 44);
    });

    // Bottom stamp badge
    ctx.strokeStyle = 'rgba(180, 112, 28, 0.55)';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.roundRect(xOffset + 44, pageH - 134, pageW - 96, 48, 10);
    ctx.stroke();
    ctx.fillStyle = '#925414';
    ctx.font = '700 17px ui-monospace, monospace';
    ctx.fillText(spread.leftBadge, xOffset + 64, pageH - 104);
  } else {
    ctx.fillStyle = '#0f172a';
    ctx.font = '700 32px Georgia, serif';
    ctx.fillText(spread.rightTitle, xOffset + 48, 86);

    ctx.fillStyle = 'rgba(56, 132, 212, 0.34)';
    ctx.fillRect(xOffset + 46, 94, Math.min(pageW - 96, spread.rightTitle.length * 15), 8);

    spread.rightPoints.forEach(([title, desc], idx) => {
      const py = 172 + idx * 144;
      ctx.fillStyle = '#c47c24';
      ctx.beginPath();
      ctx.arc(xOffset + 58, py - 8, 6, 0, Math.PI * 2);
      ctx.fill();

      ctx.fillStyle = '#0b1220';
      ctx.font = '700 24px system-ui, sans-serif';
      ctx.fillText(title, xOffset + 78, py);

      ctx.fillStyle = '#334155';
      ctx.font = '500 20px system-ui, sans-serif';
      ctx.fillText(desc, xOffset + 78, py + 38);
    });
  }
}

export interface NotebookTextureBank {
  leftTextures: THREE.CanvasTexture[];
  rightTextures: THREE.CanvasTexture[];
  ensureSpread: (index: number) => void;
  dispose: () => void;
}

/**
 * Generates individual left & right page textures for all 4 FAQ spreads
 * so the 3D open book can physically flip pages between spreads!
 */
export function createNotebookSpreadBank(anisotropy: number): NotebookTextureBank {
  const pageW = 512;
  const pageH = 768;
  const leftTextures: THREE.CanvasTexture[] = [];
  const rightTextures: THREE.CanvasTexture[] = [];
  const rendered: boolean[] = [];
  let idleHandle: number | null = null;
  let disposed = false;

  const leftCanvases: HTMLCanvasElement[] = [];
  const rightCanvases: HTMLCanvasElement[] = [];

  FAQ_SPREADS.forEach((spread, idx) => {
    const lc = document.createElement('canvas');
    lc.width = pageW;
    lc.height = pageH;
    const rc = document.createElement('canvas');
    rc.width = pageW;
    rc.height = pageH;
    leftCanvases.push(lc);
    rightCanvases.push(rc);

    // Draw spread 0 immediately so the notebook is crisp from frame 1; defer spreads 1..3 to idle time
    if (idx === 0) {
      renderSingleNotebookPage(lc.getContext('2d')!, 0, pageW, pageH, 'left', spread);
      renderSingleNotebookPage(rc.getContext('2d')!, 0, pageW, pageH, 'right', spread);
      rendered.push(true);
    } else {
      rendered.push(false);
    }

    const lTex = new THREE.CanvasTexture(lc);
    lTex.colorSpace = THREE.SRGBColorSpace;
    lTex.anisotropy = anisotropy;
    leftTextures.push(lTex);

    const rTex = new THREE.CanvasTexture(rc);
    rTex.colorSpace = THREE.SRGBColorSpace;
    rTex.anisotropy = anisotropy;
    rightTextures.push(rTex);
  });

  const ensureSpread = (idx: number) => {
    if (disposed || idx < 0 || idx >= FAQ_SPREADS.length || rendered[idx]) return;
    rendered[idx] = true;
    const spread = FAQ_SPREADS[idx];
    renderSingleNotebookPage(leftCanvases[idx].getContext('2d')!, 0, pageW, pageH, 'left', spread);
    renderSingleNotebookPage(rightCanvases[idx].getContext('2d')!, 0, pageW, pageH, 'right', spread);
    leftTextures[idx].needsUpdate = true;
    rightTextures[idx].needsUpdate = true;
  };

  // Progressively hydrate spreads 1..3 during browser idle frames (zero startup blocking!)
  const scheduleNextIdle = (nextIdx: number) => {
    if (disposed || nextIdx >= FAQ_SPREADS.length) return;
    const ric = (window as unknown as { requestIdleCallback?: (cb: () => void, opts?: { timeout: number }) => number })
      .requestIdleCallback;
    const run = () => {
      if (disposed) return;
      ensureSpread(nextIdx);
      scheduleNextIdle(nextIdx + 1);
    };
    idleHandle = ric ? ric(run, { timeout: 1200 }) : window.setTimeout(run, 180);
  };
  scheduleNextIdle(1);

  return {
    leftTextures,
    rightTextures,
    ensureSpread,
    dispose() {
      disposed = true;
      if (idleHandle !== null) {
        const cic = (window as unknown as { cancelIdleCallback?: (id: number) => void })
          .cancelIdleCallback;
        if (cic) cic(idleHandle);
        else window.clearTimeout(idleHandle);
      }
      leftTextures.forEach((t) => t.dispose());
      rightTextures.forEach((t) => t.dispose());
    },
  };
}

/**
 * Framed Architectural Blueprint Prints above Credenza
 */
export function createWallPosterTexture(
  variant: 'vntu' | 'architecture',
  anisotropy: number
): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 512;
  c.height = 640;
  const ctx = c.getContext('2d')!;

  if (variant === 'vntu') {
    ctx.fillStyle = '#141923';
    ctx.fillRect(0, 0, 512, 640);
    ctx.strokeStyle = 'rgba(242, 180, 88, 0.45)';
    ctx.lineWidth = 3;
    ctx.strokeRect(36, 36, 440, 568);

    // Geometric architectural arcs
    ctx.strokeStyle = 'rgba(96, 165, 250, 0.25)';
    ctx.lineWidth = 2;
    for (let r = 55; r <= 185; r += 32) {
      ctx.beginPath();
      ctx.arc(256, 260, r, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.fillStyle = '#f2b458';
    ctx.beginPath();
    ctx.arc(256, 260, 26, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#f8fafc';
    ctx.font = '700 34px system-ui, sans-serif';
    ctx.fillText('DEV DIALOGUE', 124, 488);
    ctx.fillStyle = '#94a3b8';
    ctx.font = '500 18px ui-monospace, monospace';
    ctx.fillText('VNTU · IPZ FITKI · 2026', 126, 526);
  } else {
    ctx.fillStyle = '#181f2c';
    ctx.fillRect(0, 0, 512, 640);
    ctx.strokeStyle = 'rgba(242, 180, 88, 0.35)';
    ctx.lineWidth = 2.5;
    ctx.strokeRect(42, 42, 428, 556);

    // Minimal dark architectural Bauhaus geometry
    ctx.fillStyle = '#253247';
    ctx.fillRect(92, 110, 148, 220);
    ctx.fillStyle = '#d98c32';
    ctx.beginPath();
    ctx.arc(325, 220, 82, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = '#2e5748';
    ctx.fillRect(92, 362, 328, 86);

    ctx.fillStyle = '#cbd5e1';
    ctx.font = '600 18px ui-monospace, monospace';
    ctx.fillText('QT 6 · .NET 9 · 3D AVATAR', 112, 526);
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Soft radial bokeh particle / steam wisp texture
 */
export function createSoftParticleTexture(): THREE.CanvasTexture {
  const size = 128;
  const c = document.createElement('canvas');
  c.width = c.height = size;
  const ctx = c.getContext('2d')!;
  const g = ctx.createRadialGradient(size / 2, size / 2, 0, size / 2, size / 2, size / 2);
  g.addColorStop(0, 'rgba(255, 250, 240, 0.9)');
  g.addColorStop(0.35, 'rgba(255, 244, 225, 0.35)');
  g.addColorStop(1, 'rgba(255, 240, 220, 0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, size, size);

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

/**
 * Soft radial contact shadow decal texture (grounds furniture realistically)
 */
export function createContactShadowTexture(): THREE.CanvasTexture {
  const size = 256;
  const c = document.createElement('canvas');
  c.width = c.height = size;
  const ctx = c.getContext('2d')!;
  const g = ctx.createRadialGradient(size / 2, size / 2, 0, size / 2, size / 2, size / 2);
  g.addColorStop(0, 'rgba(0, 0, 0, 0.58)');
  g.addColorStop(0.55, 'rgba(0, 0, 0, 0.22)');
  g.addColorStop(1, 'rgba(0, 0, 0, 0)');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, size, size);

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

/**
 * Authentic Dev Dialogue Qt 6 Desktop Application UI (2048x1024)
 * with a clean transparent rounded cutout over the live 3D interviewer video tile.
 * Video tile normalized bounds:
 *   x: 316..1212 (896px), y: 110..866 (756px)
 */
export const AVATAR_TILE_RECT = {
  uMin: 316 / 2048,
  uMax: 1212 / 2048,
  vMin: 1 - 866 / 1024,
  vMax: 1 - 110 / 1024,
  aspect: 896 / 756,
};

export function createMonitorHudTexture(
  anisotropy: number,
  compact = false
): {
  texture: THREE.CanvasTexture;
  update: (elapsed: number, activeLine: string) => void;
} {
  // Logical design space stays 2048x1024 while physical canvas is scaled cleanly (saves 61-75% GPU texImage2D bandwidth!)
  const logicalW = 2048;
  const logicalH = 1024;
  const scale = compact ? 0.5 : 0.625; // 1024x512 on mobile, 1280x640 on desktop
  const physW = Math.round(logicalW * scale);
  const physH = Math.round(logicalH * scale);

  const staticBase = document.createElement('canvas');
  staticBase.width = physW;
  staticBase.height = physH;
  const sctx = staticBase.getContext('2d')!;
  sctx.scale(scale, scale);

  // Paint the entire static Qt 6 desktop app shell ONCE into staticBase!
  // 1. Desktop App Base Canvas (#0a0b0f — Geist dark surface)
  sctx.fillStyle = '#0a0b0f';
  sctx.fillRect(0, 0, logicalW, logicalH);

  // 2. Left Navigation Sidebar (matching apps/desktop/qml/components/Sidebar.qml)
  const sbX = 20;
  const sbY = 20;
  const sbW = 276;
  const sbH = 984;
  const sbGrad = sctx.createLinearGradient(sbX, sbY, sbX, sbY + sbH);
  sbGrad.addColorStop(0, '#16171d');
  sbGrad.addColorStop(1, '#101116');
  sctx.fillStyle = sbGrad;
  sctx.beginPath();
  sctx.roundRect(sbX, sbY, sbW, sbH, 22);
  sctx.fill();
  sctx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
  sctx.lineWidth = 2;
  sctx.stroke();

  // Brand Mark inside Sidebar
  sctx.fillStyle = 'rgba(59, 130, 246, 0.16)';
  sctx.beginPath();
  sctx.roundRect(42, 44, 48, 48, 12);
  sctx.fill();
  sctx.strokeStyle = 'rgba(96, 165, 250, 0.5)';
  sctx.stroke();
  sctx.fillStyle = '#60a5fa';
  sctx.font = '800 22px ui-monospace, monospace';
  sctx.fillText('>_', 52, 76);

  sctx.fillStyle = '#f4f4f5';
  sctx.font = '700 24px system-ui, sans-serif';
  sctx.fillText('Dev Dialogue', 104, 70);
  sctx.fillStyle = '#71717a';
  sctx.font = '500 13px ui-monospace, monospace';
  sctx.fillText('DESKTOP · QT 6', 104, 90);

  // Sidebar Navigation Entries
  const navItems = [
    { label: 'Головна', active: false },
    { label: 'Співбесіда', active: true },
    { label: 'Підготовка', active: false },
    { label: 'Історія сесій', active: false },
    { label: 'Налаштування', active: false },
  ];
  navItems.forEach((item, i) => {
    const ny = 148 + i * 64;
    if (item.active) {
      sctx.fillStyle = 'rgba(59, 130, 246, 0.14)';
      sctx.beginPath();
      sctx.roundRect(36, ny, 244, 52, 12);
      sctx.fill();
      sctx.fillStyle = '#60a5fa';
      sctx.beginPath();
      sctx.roundRect(20, ny + 12, 4, 28, 2);
      sctx.fill();
    }
    sctx.fillStyle = item.active ? '#f4f4f5' : '#a1a1aa';
    sctx.font = item.active ? '600 20px system-ui, sans-serif' : '500 20px system-ui, sans-serif';
    sctx.fillText(item.label, 62, ny + 33);
  });

  // Sidebar Bottom Encrypted SQLite Status Card
  sctx.fillStyle = 'rgba(16, 185, 129, 0.08)';
  sctx.beginPath();
  sctx.roundRect(36, 868, 244, 114, 16);
  sctx.fill();
  sctx.strokeStyle = 'rgba(16, 185, 129, 0.25)';
  sctx.stroke();

  sctx.fillStyle = '#34d399';
  sctx.beginPath();
  sctx.arc(58, 902, 6, 0, Math.PI * 2);
  sctx.fill();
  sctx.fillStyle = '#e4e4e7';
  sctx.font = '600 17px system-ui, sans-serif';
  sctx.fillText('SQLite AES-256', 74, 908);
  sctx.fillStyle = '#a1a1aa';
  sctx.font = '400 15px system-ui, sans-serif';
  sctx.fillText('Офлайн AI активний', 52, 938);
  sctx.fillStyle = '#71717a';
  sctx.font = '500 14px ui-monospace, monospace';
  sctx.fillText('localhost:5238', 52, 964);

  // 3. Top Session Status Bar
  sctx.fillStyle = '#12141b';
  sctx.beginPath();
  sctx.roundRect(316, 20, 1712, 72, 18);
  sctx.fill();
  sctx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
  sctx.stroke();

  sctx.fillStyle = '#f4f4f5';
  sctx.font = '700 22px system-ui, sans-serif';
  sctx.fillText('Технічна співбесіда · Backend (.NET 9 / EF Core)', 344, 64);

  const drawStaticPill = (x: number, text: string, accent: string, pw: number) => {
    sctx.fillStyle = 'rgba(255, 255, 255, 0.05)';
    sctx.beginPath();
    sctx.roundRect(x, 36, pw, 40, 12);
    sctx.fill();
    sctx.fillStyle = accent;
    sctx.font = '600 17px ui-monospace, monospace';
    sctx.fillText(text, x + 16, 62);
  };
  drawStaticPill(1480, 'Junior / Middle', '#60a5fa', 180);
  drawStaticPill(1674, 'Питання 3/6', '#e4e4e7', 148);
  drawStaticPill(1940, 'REC', '#f87171', 68);

  // 4. Right Live Transcript + AI Scorecard Panel (x: 1234..2028, y: 110..1004)
  const rx = 1234;
  const ry = 110;
  const rw = 794;
  const rh = 894;
  sctx.fillStyle = '#12141b';
  sctx.beginPath();
  sctx.roundRect(rx, ry, rw, rh, 22);
  sctx.fill();
  sctx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
  sctx.stroke();

  sctx.fillStyle = '#e4e4e7';
  sctx.font = '700 22px system-ui, sans-serif';
  sctx.fillText('Діалог та оцінка в реальному часі', rx + 28, ry + 48);
  sctx.fillStyle = 'rgba(255,255,255,0.06)';
  sctx.fillRect(rx + 28, ry + 68, rw - 56, 2);

  // Chat Bubble 1: Interviewer
  sctx.fillStyle = '#181c27';
  sctx.beginPath();
  sctx.roundRect(rx + 28, ry + 92, rw - 92, 142, 16);
  sctx.fill();
  sctx.fillStyle = '#60a5fa';
  sctx.font = '600 16px system-ui, sans-serif';
  sctx.fillText('Владислав · Інтервʼюер', rx + 48, ry + 124);
  sctx.fillStyle = '#e4e4e7';
  sctx.font = '400 20px system-ui, sans-serif';
  sctx.fillText('Поясни різницю між AsNoTracking() та звичайним', rx + 48, ry + 162);
  sctx.fillText('запитом в Entity Framework Core. Де це критично?', rx + 48, ry + 194);

  // Chat Bubble 2: Candidate
  sctx.fillStyle = 'rgba(59, 130, 246, 0.14)';
  sctx.beginPath();
  sctx.roundRect(rx + 68, ry + 256, rw - 96, 146, 16);
  sctx.fill();
  sctx.strokeStyle = 'rgba(96, 165, 250, 0.25)';
  sctx.stroke();
  sctx.fillStyle = '#f2b458';
  sctx.font = '600 16px system-ui, sans-serif';
  sctx.fillText('Ви · Голосова відповідь (STT)', rx + 88, ry + 288);
  sctx.fillStyle = '#f4f4f5';
  sctx.font = '400 20px system-ui, sans-serif';
  sctx.fillText('AsNoTracking вимикає Change Tracker у DbContext.', rx + 88, ry + 324);
  sctx.fillText('Це економить памʼять і прискорює read-only API.', rx + 88, ry + 356);

  // Live AI Scorecard Box
  const scY = ry + 432;
  sctx.fillStyle = '#161923';
  sctx.beginPath();
  sctx.roundRect(rx + 28, scY, rw - 56, 306, 18);
  sctx.fill();
  sctx.strokeStyle = 'rgba(242, 180, 88, 0.28)';
  sctx.stroke();

  sctx.fillStyle = '#f2b458';
  sctx.font = '800 54px system-ui, sans-serif';
  sctx.fillText('94', rx + 56, scY + 76);
  sctx.fillStyle = '#71717a';
  sctx.font = '500 22px ui-monospace, monospace';
  sctx.fillText('/ 100', rx + 128, scY + 76);

  sctx.fillStyle = '#f4f4f5';
  sctx.font = '700 21px system-ui, sans-serif';
  sctx.fillText('Миттєвий аналіз відповіді', rx + 224, scY + 52);
  sctx.fillStyle = '#a1a1aa';
  sctx.font = '400 17px system-ui, sans-serif';
  sctx.fillText('Точно названо оптимізацію памʼяті та read-only сценарій.', rx + 224, scY + 82);

  const metrics: Array<[string, number, string]> = [
    ['Технічна точність', 0.96, '#34d399'],
    ['Архітектурна глибина', 0.94, '#60a5fa'],
    ['Структура пояснення', 0.91, '#f2b458'],
  ];
  metrics.forEach(([lbl, val, col], idx) => {
    const my = scY + 132 + idx * 54;
    sctx.fillStyle = '#d4d4d8';
    sctx.font = '500 18px system-ui, sans-serif';
    sctx.fillText(lbl, rx + 56, my);
    sctx.fillStyle = '#e4e4e7';
    sctx.font = '600 17px ui-monospace, monospace';
    sctx.fillText(`${Math.round(val * 100)}%`, rx + rw - 110, my);
    sctx.fillStyle = '#27272a';
    sctx.beginPath();
    sctx.roundRect(rx + 56, my + 12, rw - 112, 10, 5);
    sctx.fill();
    sctx.fillStyle = col;
    sctx.beginPath();
    sctx.roundRect(rx + 56, my + 12, (rw - 112) * val, 10, 5);
    sctx.fill();
  });

  // Input composer bar at bottom of right panel
  sctx.fillStyle = '#0c0e14';
  sctx.beginPath();
  sctx.roundRect(rx + 28, ry + rh - 102, rw - 56, 74, 16);
  sctx.fill();
  sctx.strokeStyle = 'rgba(255,255,255,0.1)';
  sctx.stroke();
  sctx.fillStyle = '#71717a';
  sctx.font = '400 19px system-ui, sans-serif';
  sctx.fillText('Напишіть відповідь або утримуйте пробіл для голосу...', rx + 52, ry + rh - 58);

  // 5. Bottom Zoom-Style Call Controls Bar under the Video Tile
  sctx.fillStyle = '#12141b';
  sctx.beginPath();
  sctx.roundRect(316, 888, 896, 116, 20);
  sctx.fill();
  sctx.strokeStyle = 'rgba(255,255,255,0.08)';
  sctx.stroke();

  const controls = [
    { label: 'Мікрофон', bg: 'rgba(52, 211, 153, 0.16)', fg: '#34d399', w: 164 },
    { label: 'Камера', bg: 'rgba(255, 255, 255, 0.07)', fg: '#e4e4e7', w: 146 },
    { label: 'Офлайн AI', bg: 'rgba(96, 165, 250, 0.14)', fg: '#60a5fa', w: 164 },
    { label: 'Завершити', bg: 'rgba(239, 68, 68, 0.22)', fg: '#fca5a5', w: 174 },
  ];
  let cx = 426;
  controls.forEach((btn) => {
    sctx.fillStyle = btn.bg;
    sctx.beginPath();
    sctx.roundRect(cx, 916, btn.w, 60, 14);
    sctx.fill();
    sctx.fillStyle = btn.fg;
    sctx.font = '600 19px system-ui, sans-serif';
    sctx.fillText(btn.label, cx + 28, 953);
    cx += btn.w + 18;
  });

  // 6. PUNCH TRANSPARENT ROUNDED WINDOW FOR LIVE 3D INTERVIEWER (x: 316..1212, y: 110..866)
  sctx.save();
  sctx.globalCompositeOperation = 'destination-out';
  sctx.beginPath();
  sctx.roundRect(316, 110, 896, 756, 22);
  sctx.fill();
  sctx.restore();

  // Static bottom vignette + speaker badge container inside video tile
  sctx.save();
  sctx.beginPath();
  sctx.roundRect(316, 110, 896, 756, 22);
  sctx.clip();
  const tileVignette = sctx.createLinearGradient(0, 710, 0, 866);
  tileVignette.addColorStop(0, 'rgba(9, 12, 20, 0)');
  tileVignette.addColorStop(0.65, 'rgba(9, 12, 20, 0.72)');
  tileVignette.addColorStop(1, 'rgba(9, 12, 20, 0.96)');
  sctx.fillStyle = tileVignette;
  sctx.fillRect(316, 710, 896, 156);

  sctx.fillStyle = 'rgba(10, 14, 24, 0.74)';
  sctx.beginPath();
  sctx.roundRect(340, 134, 314, 46, 23);
  sctx.fill();
  sctx.fillStyle = '#f4f4f5';
  sctx.font = '600 19px system-ui, sans-serif';
  sctx.fillText('Владислав · AI Інтервʼюер', 386, 164);
  sctx.restore();

  // Crisp rounded inner border framing the live 3D video tile
  sctx.strokeStyle = 'rgba(96, 165, 250, 0.28)';
  sctx.lineWidth = 2.5;
  sctx.beginPath();
  sctx.roundRect(316, 110, 896, 756, 22);
  sctx.stroke();

  // Live dynamic output canvas (only blits staticBase + repaints timer, pulsing dot, equalizer & caption!)
  const c = document.createElement('canvas');
  c.width = physW;
  c.height = physH;
  const ctx = c.getContext('2d')!;
  const texture = new THREE.CanvasTexture(c);
  texture.colorSpace = THREE.SRGBColorSpace;
  texture.anisotropy = anisotropy;

  const update = (elapsed: number, activeLine: string) => {
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, physW, physH);
    ctx.drawImage(staticBase, 0, 0);

    ctx.scale(scale, scale);

    // Live session timer pill
    const secs = 522 + Math.floor(elapsed);
    const mm = String(Math.floor(secs / 60)).padStart(2, '0');
    const ss = String(secs % 60).padStart(2, '0');
    ctx.fillStyle = 'rgba(255, 255, 255, 0.05)';
    ctx.beginPath();
    ctx.roundRect(1836, 36, 92, 40, 12);
    ctx.fill();
    ctx.fillStyle = '#f2b458';
    ctx.font = '600 17px ui-monospace, monospace';
    ctx.fillText(`${mm}:${ss}`, 1852, 62);

    // Live pulsing green mic dot inside speaker badge
    const pulse = 0.55 + Math.sin(elapsed * 3.4) * 0.45;
    ctx.fillStyle = `rgba(52, 211, 153, ${pulse})`;
    ctx.beginPath();
    ctx.arc(366, 157, 6.5, 0, Math.PI * 2);
    ctx.fill();

    // Bottom live speech spectrum + caption inside video tile
    for (let i = 0; i < 18; i++) {
      const barH = 8 + Math.abs(Math.sin(elapsed * 4.4 + i * 0.52)) * 28;
      ctx.fillStyle = i % 3 === 0 ? '#f2b458' : '#60a5fa';
      ctx.beginPath();
      ctx.roundRect(346 + i * 11, 822 - barH / 2, 5.5, barH, 3);
      ctx.fill();
    }
    ctx.fillStyle = '#e4e4e7';
    ctx.font = '500 19px system-ui, sans-serif';
    ctx.fillText(activeLine, 566, 829);

    texture.needsUpdate = true;
  };

  update(0, '«Розкажи про архітектуру проєкту...»');
  return { texture, update };
}

function makeCanvas(w: number, h: number): HTMLCanvasElement {
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  return c;
}

function mulberry32(seed: number): () => number {
  let a = seed >>> 0;
  return () => {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/**
 * Rich espresso crema & subtle microfoam rosette for the Authors close-up
 */
export function createEspressoCremaTexture(anisotropy = 4): THREE.CanvasTexture {
  const c = makeCanvas(256, 256);
  const ctx = c.getContext('2d')!;
  const cx = 128;
  const cy = 128;

  const baseGrad = ctx.createRadialGradient(cx, cy, 12, cx, cy, 128);
  baseGrad.addColorStop(0, '#a66b38');
  baseGrad.addColorStop(0.42, '#7d4923');
  baseGrad.addColorStop(0.82, '#4a2713');
  baseGrad.addColorStop(1, '#2c1509');
  ctx.fillStyle = baseGrad;
  ctx.fillRect(0, 0, 256, 256);

  // Subtle caramelized tiger-stripe crema swirls
  const rand = mulberry32(8191);
  for (let i = 0; i < 48; i++) {
    const angle = rand() * Math.PI * 2;
    const rad = 16 + rand() * 88;
    ctx.strokeStyle = rand() > 0.45 ? 'rgba(218, 168, 114, 0.24)' : 'rgba(54, 24, 10, 0.25)';
    ctx.lineWidth = 1.5 + rand() * 4;
    ctx.beginPath();
    ctx.arc(cx, cy, rad, angle, angle + 0.55 + rand() * 0.9);
    ctx.stroke();
  }

  // Delicate latte-art heart/rosette microfoam center
  ctx.save();
  ctx.translate(cx, cy);
  ctx.rotate(-0.4);
  const foamGrad = ctx.createRadialGradient(0, -6, 4, 0, 0, 48);
  foamGrad.addColorStop(0, 'rgba(248, 232, 210, 0.78)');
  foamGrad.addColorStop(0.55, 'rgba(226, 192, 152, 0.44)');
  foamGrad.addColorStop(1, 'rgba(180, 125, 76, 0)');
  ctx.fillStyle = foamGrad;
  ctx.beginPath();
  ctx.moveTo(0, 32);
  ctx.bezierCurveTo(-46, 6, -38, -36, 0, -14);
  ctx.bezierCurveTo(38, -36, 46, 6, 0, 32);
  ctx.fill();
  ctx.restore();

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Fine archival linen-paper grain bump map for raking-light close-up realism on FAQ pages
 */
export function createPaperBumpTexture(anisotropy = 4): THREE.CanvasTexture {
  const c = makeCanvas(256, 256);
  const ctx = c.getContext('2d')!;
  const rand = mulberry32(4327);

  ctx.fillStyle = '#808080';
  ctx.fillRect(0, 0, 256, 256);

  // Fast tiled 128x128 linen-paper grain pattern (replaces 4,200 strokes with 320!)
  const tile = makeCanvas(128, 128);
  const tCtx = tile.getContext('2d')!;
  tCtx.fillStyle = '#808080';
  tCtx.fillRect(0, 0, 128, 128);
  for (let i = 0; i < 320; i++) {
    const x = rand() * 128;
    const y = rand() * 128;
    const len = 3 + rand() * 12;
    const v = 112 + Math.floor(rand() * 34);
    tCtx.strokeStyle = `rgb(${v},${v},${v})`;
    tCtx.lineWidth = 0.8;
    tCtx.beginPath();
    tCtx.moveTo(x, y);
    tCtx.lineTo(x + (rand() - 0.5) * len, y + (rand() - 0.5) * len * 0.4);
    tCtx.stroke();
  }
  const pat = ctx.createPattern(tile, 'repeat');
  if (pat) {
    ctx.fillStyle = pat;
    ctx.fillRect(0, 0, 256, 256);
  }

  const tex = new THREE.CanvasTexture(c);
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.repeat.set(3, 3);
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Stacked cream paper page-edge striations for hardcover books & FAQ notebook
 */
export function createPageBlockEdgeTexture(anisotropy = 4): THREE.CanvasTexture {
  const c = makeCanvas(128, 128);
  const ctx = c.getContext('2d')!;
  const rand = mulberry32(9907);

  ctx.fillStyle = '#d4cab6';
  ctx.fillRect(0, 0, 128, 128);

  for (let y = 0; y < 128; y += 3) {
    const shade = 186 + Math.floor(rand() * 34);
    ctx.fillStyle = `rgb(${shade}, ${shade - 10}, ${shade - 26})`;
    ctx.fillRect(0, y, 128, 1.5);
    ctx.fillStyle = 'rgba(78, 62, 46, 0.22)';
    ctx.fillRect(0, y + 1.5, 128, 1);
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.wrapS = tex.wrapT = THREE.RepeatWrapping;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Full-grain pebbled saddle leather PBR set (with optional perimeter saddle stitching baked cleanly in texture!)
 */
export function createLeatherPbrTextures(
  baseHex: string,
  anisotropy = 4,
  withStitchBorder = false
): PbrTextureSet {
  const size = 512;
  const albedoC = makeCanvas(size, size);
  const bumpC = makeCanvas(size, size);
  const roughC = makeCanvas(size, size);
  const aCtx = albedoC.getContext('2d')!;
  const bCtx = bumpC.getContext('2d')!;
  const rCtx = roughC.getContext('2d')!;
  const rand = mulberry32(3109);

  aCtx.fillStyle = baseHex;
  aCtx.fillRect(0, 0, size, size);
  bCtx.fillStyle = '#7c7c7c';
  bCtx.fillRect(0, 0, size, size);
  rCtx.fillStyle = '#b4b4b4';
  rCtx.fillRect(0, 0, size, size);

  // Subtle organic leather tonal mottling
  for (let i = 0; i < 42; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const rad = 35 + rand() * 85;
    const g = aCtx.createRadialGradient(x, y, 2, x, y, rad);
    g.addColorStop(0, rand() > 0.5 ? 'rgba(255,240,220,0.035)' : 'rgba(0,0,0,0.08)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    aCtx.fillStyle = g;
    aCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);
  }

  // Fast tiled 128x128 pebbled leather grain stamped across 512x512 (~15x faster than 5,500 arc() calls!)
  const tileSize = 128;
  const aTile = makeCanvas(tileSize, tileSize);
  const bTile = makeCanvas(tileSize, tileSize);
  const rTile = makeCanvas(tileSize, tileSize);
  const atCtx = aTile.getContext('2d')!;
  const btCtx = bTile.getContext('2d')!;
  const rtCtx = rTile.getContext('2d')!;
  btCtx.fillStyle = '#7c7c7c';
  btCtx.fillRect(0, 0, tileSize, tileSize);
  rtCtx.fillStyle = '#b4b4b4';
  rtCtx.fillRect(0, 0, tileSize, tileSize);

  for (let i = 0; i < 340; i++) {
    const x = rand() * tileSize;
    const y = rand() * tileSize;
    const r = 1.2 + rand() * 2.1;
    const bright = rand() > 0.45;
    atCtx.fillStyle = bright ? 'rgba(255,245,232,0.04)' : 'rgba(0,0,0,0.09)';
    atCtx.beginPath();
    atCtx.arc(x, y, r, 0, Math.PI * 2);
    atCtx.fill();

    const bv = bright ? 152 : 92;
    btCtx.fillStyle = `rgb(${bv},${bv},${bv})`;
    btCtx.beginPath();
    btCtx.arc(x, y, r, 0, Math.PI * 2);
    btCtx.fill();

    const rv = bright ? 162 : 198;
    rtCtx.fillStyle = `rgb(${rv},${rv},${rv})`;
    rtCtx.beginPath();
    rtCtx.arc(x, y, r, 0, Math.PI * 2);
    rtCtx.fill();
  }

  const aPat = aCtx.createPattern(aTile, 'repeat');
  if (aPat) {
    aCtx.fillStyle = aPat;
    aCtx.fillRect(0, 0, size, size);
  }
  const bPat = bCtx.createPattern(bTile, 'repeat');
  if (bPat) {
    bCtx.fillStyle = bPat;
    bCtx.fillRect(0, 0, size, size);
  }
  const rPat = rCtx.createPattern(rTile, 'repeat');
  if (rPat) {
    rCtx.fillStyle = rPat;
    rCtx.fillRect(0, 0, size, size);
  }

  if (withStitchBorder) {
    const pad = 22;
    // Recessed debossed perimeter groove
    bCtx.strokeStyle = '#383838';
    bCtx.lineWidth = 4;
    bCtx.strokeRect(pad, pad, size - pad * 2, size - pad * 2);
    aCtx.strokeStyle = 'rgba(0,0,0,0.45)';
    aCtx.lineWidth = 3;
    aCtx.strokeRect(pad, pad, size - pad * 2, size - pad * 2);

    // Subtle warm waxed-thread saddle stitching along perimeter (anti-aliased, zero z-fighting!)
    aCtx.save();
    aCtx.strokeStyle = 'rgba(176, 134, 86, 0.58)';
    aCtx.lineWidth = 2.2;
    aCtx.setLineDash([8, 6]);
    aCtx.strokeRect(pad, pad, size - pad * 2, size - pad * 2);
    aCtx.restore();
  }

  return {
    map: configureTexture(albedoC, true, anisotropy, withStitchBorder ? 1 : 2, withStitchBorder ? 1 : 2),
    bumpMap: configureTexture(bumpC, false, anisotropy, withStitchBorder ? 1 : 2, withStitchBorder ? 1 : 2),
    roughnessMap: configureTexture(roughC, false, anisotropy, withStitchBorder ? 1 : 2, withStitchBorder ? 1 : 2),
  };
}

/**
 * Directional fine hairline brushed-metal PBR bump + roughness maps for realistic aluminum & brass specular streaks
 */
export function createBrushedMetalPbrTextures(anisotropy = 4): {
  bumpMap: THREE.CanvasTexture;
  roughnessMap: THREE.CanvasTexture;
} {
  const size = 512;
  const bumpC = makeCanvas(size, size);
  const roughC = makeCanvas(size, size);
  const bCtx = bumpC.getContext('2d')!;
  const rCtx = roughC.getContext('2d')!;
  const rand = mulberry32(6073);

  bCtx.fillStyle = '#808080';
  bCtx.fillRect(0, 0, size, size);
  rCtx.fillStyle = '#888888';
  rCtx.fillRect(0, 0, size, size);

  for (let y = 0; y < size; y++) {
    const shade = 114 + Math.floor(rand() * 28);
    bCtx.fillStyle = `rgb(${shade},${shade},${shade})`;
    bCtx.fillRect(0, y, size, 1);

    const rShade = 110 + Math.floor(rand() * 44);
    rCtx.fillStyle = `rgb(${rShade},${rShade},${rShade})`;
    rCtx.fillRect(0, y, size, 1);
  }

  // Subtle horizontal micro-scratches
  for (let i = 0; i < 650; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const len = 32 + rand() * 140;
    const v = rand() > 0.5 ? 168 : 96;
    bCtx.strokeStyle = `rgba(${v},${v},${v},0.35)`;
    bCtx.lineWidth = 0.8;
    bCtx.beginPath();
    bCtx.moveTo(x, y);
    bCtx.lineTo(x + len, y);
    bCtx.stroke();
  }

  return {
    bumpMap: configureTexture(bumpC, false, anisotropy, 2, 2),
    roughnessMap: configureTexture(roughC, false, anisotropy, 2, 2),
  };
}

/**
 * Realistic indoor botanical Ficus / Monstera leaf PBR (midrib + lateral veins + waxy cuticle roughness)
 */
export function createLeafPbrTextures(anisotropy = 4): PbrTextureSet {
  const size = 512;
  const albedoC = makeCanvas(size, size);
  const bumpC = makeCanvas(size, size);
  const roughC = makeCanvas(size, size);
  const aCtx = albedoC.getContext('2d')!;
  const bCtx = bumpC.getContext('2d')!;
  const rCtx = roughC.getContext('2d')!;
  const rand = mulberry32(2719);

  // Rich organic emerald-olive leaf gradient
  const grad = aCtx.createLinearGradient(0, size, 0, 0);
  grad.addColorStop(0, '#1c442d');
  grad.addColorStop(0.55, '#27593a');
  grad.addColorStop(1, '#316a45');
  aCtx.fillStyle = grad;
  aCtx.fillRect(0, 0, size, size);

  bCtx.fillStyle = '#7a7a7a';
  bCtx.fillRect(0, 0, size, size);
  rCtx.fillStyle = '#848484';
  rCtx.fillRect(0, 0, size, size);

  // Organic chlorophyll mottling
  for (let i = 0; i < 120; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const rad = 18 + rand() * 55;
    const mg = aCtx.createRadialGradient(x, y, 2, x, y, rad);
    mg.addColorStop(0, rand() > 0.5 ? 'rgba(78,136,88,0.14)' : 'rgba(14,38,24,0.18)');
    mg.addColorStop(1, 'rgba(0,0,0,0)');
    aCtx.fillStyle = mg;
    aCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);
  }

  // Central midrib vein & curved lateral veins
  const drawVeins = (ctx: CanvasRenderingContext2D, midColor: string, latColor: string, midW: number, latW: number) => {
    ctx.strokeStyle = midColor;
    ctx.lineWidth = midW;
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.moveTo(size * 0.5, size);
    ctx.lineTo(size * 0.5, 24);
    ctx.stroke();

    ctx.strokeStyle = latColor;
    ctx.lineWidth = latW;
    for (let i = 1; i <= 9; i++) {
      const y = size - i * 48;
      [-1, 1].forEach((dir) => {
        ctx.beginPath();
        ctx.moveTo(size * 0.5, y);
        ctx.quadraticCurveTo(size * 0.5 + dir * 105, y - 22, size * 0.5 + dir * 235, y - 78);
        ctx.stroke();
      });
    }
  };

  drawVeins(aCtx, 'rgba(124, 174, 114, 0.55)', 'rgba(104, 152, 98, 0.34)', 7, 2.8);
  drawVeins(bCtx, '#d8d8d8', '#a8a8a8', 9, 4);
  drawVeins(rCtx, '#b8b8b8', '#a0a0a0', 8, 3);

  return {
    map: configureTexture(albedoC, true, anisotropy, 1, 1),
    bumpMap: configureTexture(bumpC, false, anisotropy, 1, 1),
    roughnessMap: configureTexture(roughC, false, anisotropy, 1, 1),
  };
}

/**
 * Artisan wheel-thrown speckled ceramic stoneware PBR for espresso cup, saucer & vases
 */
export function createStonewarePbrTextures(anisotropy = 4): {
  map: THREE.CanvasTexture;
  bumpMap: THREE.CanvasTexture;
} {
  const size = 512;
  const albedoC = makeCanvas(size, size);
  const bumpC = makeCanvas(size, size);
  const aCtx = albedoC.getContext('2d')!;
  const bCtx = bumpC.getContext('2d')!;
  const rand = mulberry32(5153);

  aCtx.fillStyle = '#e7dfd3';
  aCtx.fillRect(0, 0, size, size);
  bCtx.fillStyle = '#808080';
  bCtx.fillRect(0, 0, size, size);

  // Delicate wheel-throwing concentric ridges
  for (let y = 0; y < size; y += 3) {
    const v = 122 + Math.floor(Math.sin(y * 0.25) * 14 + (rand() - 0.5) * 10);
    bCtx.fillStyle = `rgb(${v},${v},${v})`;
    bCtx.fillRect(0, y, size, 3);
    aCtx.fillStyle = rand() > 0.5 ? 'rgba(255,250,242,0.08)' : 'rgba(130,115,96,0.06)';
    aCtx.fillRect(0, y, size, 2);
  }

  // Fine mineral iron-fleck ceramic speckles
  for (let i = 0; i < 620; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const r = 0.6 + rand() * 1.4;
    aCtx.fillStyle = `rgba(82, 68, 56, ${0.14 + rand() * 0.28})`;
    aCtx.beginPath();
    aCtx.arc(x, y, r, 0, Math.PI * 2);
    aCtx.fill();
  }

  return {
    map: configureTexture(albedoC, true, anisotropy, 2, 1),
    bumpMap: configureTexture(bumpC, false, anisotropy, 2, 1),
  };
}

/**
 * Concentric spun-copper studio speaker woofer cone texture
 */
export function createSpunCopperTexture(anisotropy = 4): THREE.CanvasTexture {
  const size = 256;
  const c = makeCanvas(size, size);
  const ctx = c.getContext('2d')!;
  const cx = 128;
  const cy = 128;

  const grad = ctx.createRadialGradient(cx, cy, 12, cx, cy, 128);
  grad.addColorStop(0, '#784824');
  grad.addColorStop(0.45, '#c4834b');
  grad.addColorStop(0.78, '#9e6232');
  grad.addColorStop(1, '#5c3418');
  ctx.fillStyle = grad;
  ctx.fillRect(0, 0, size, size);

  // Fine concentric lathe-spun metallic grooves
  for (let r = 16; r < 126; r += 3) {
    ctx.strokeStyle = r % 6 === 0 ? 'rgba(255, 220, 178, 0.22)' : 'rgba(42, 20, 8, 0.2)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.arc(cx, cy, r, 0, Math.PI * 2);
    ctx.stroke();
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}
