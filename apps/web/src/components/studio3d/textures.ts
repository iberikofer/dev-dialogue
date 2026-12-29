import * as THREE from 'three';
import { STUDIO_INTENTS } from './types';
import { getLocalizedIntent, StudioLocale } from './i18n';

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
 * Features cathedral-arch grain figures, open-pore hardwood micro-pits, plank-to-plank
 * warm/cool hue variation, and crisp beveled plank seams.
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
  const rand = mulberry32(opts.planks * 1337 + size);

  // Pre-build a fast tileable open-pore hardwood grain pattern (stamped once per map)
  const poreW = 256;
  const poreH = 128;
  const poreA = makeCanvas(poreW, poreH);
  const poreB = makeCanvas(poreW, poreH);
  const poreR = makeCanvas(poreW, poreH);
  const paCtx = poreA.getContext('2d')!;
  const pbCtx = poreB.getContext('2d')!;
  const prCtx = poreR.getContext('2d')!;

  for (let p = 0; p < 520; p++) {
    const px = rand() * poreW;
    const py = rand() * poreH;
    const len = 4 + rand() * 14;
    const thickness = 0.7 + rand() * 0.9;
    const alpha = 0.12 + rand() * 0.16;

    // Dark open wood vessel pores aligned along grain
    paCtx.fillStyle = `rgba(18, 10, 6, ${alpha.toFixed(3)})`;
    paCtx.fillRect(px, py, len, thickness);
    if (px + len > poreW) paCtx.fillRect(px - poreW, py, len, thickness);

    // Indented pore micro-grooves in bump
    pbCtx.fillStyle = `rgba(28, 28, 28, ${(0.22 + rand() * 0.24).toFixed(3)})`;
    pbCtx.fillRect(px, py, len, thickness * 1.1);
    if (px + len > poreW) pbCtx.fillRect(px - poreW, py, len, thickness * 1.1);

    // Slightly rougher matte interiors inside open pores
    prCtx.fillStyle = `rgba(242, 242, 242, ${(0.16 + rand() * 0.18).toFixed(3)})`;
    prCtx.fillRect(px, py, len, thickness * 1.15);
    if (px + len > poreW) prCtx.fillRect(px - poreW, py, len, thickness * 1.15);
  }

  for (let i = 0; i < opts.planks; i++) {
    const y = i * plankH;
    const baseHex = opts.baseColors[i % opts.baseColors.length];
    const jointX = ((i * 389 + 150) % Math.max(200, size - 220)) + 90;

    // Clip to individual plank bounds so cathedral arches & grain never bleed across seams
    actx.save();
    bctx.save();
    rctx.save();
    actx.beginPath();
    actx.rect(0, y, size, plankH);
    actx.clip();
    bctx.beginPath();
    bctx.rect(0, y, size, plankH);
    bctx.clip();
    rctx.beginPath();
    rctx.rect(0, y, size, plankH);
    rctx.clip();

    actx.fillStyle = baseHex;
    actx.fillRect(0, y, size, plankH);

    // Plank-to-plank warm/cool hue variation & subtle longitudinal sapwood/heartwood drift
    const hueSign = i % 3 === 0 ? 1 : i % 3 === 1 ? -1 : 0.4;
    const toneGrad = actx.createLinearGradient(0, y, size, y + plankH * 0.4);
    if (hueSign > 0) {
      toneGrad.addColorStop(0, 'rgba(214, 154, 86, 0.08)');
      toneGrad.addColorStop(0.55, 'rgba(170, 114, 62, 0.03)');
      toneGrad.addColorStop(1, 'rgba(120, 74, 38, 0.07)');
    } else {
      toneGrad.addColorStop(0, 'rgba(68, 76, 92, 0.07)');
      toneGrad.addColorStop(0.5, 'rgba(125, 108, 92, 0.03)');
      toneGrad.addColorStop(1, 'rgba(46, 42, 48, 0.08)');
    }
    actx.fillStyle = toneGrad;
    actx.fillRect(0, y, size, plankH);

    // Subtle tonal shift across the staggered end joint so both boards read as distinct planks
    actx.fillStyle = i % 2 === 0 ? 'rgba(255, 226, 188, 0.045)' : 'rgba(20, 14, 10, 0.065)';
    actx.fillRect(jointX, y, size - jointX, plankH);

    // Subtle plank-to-plank oiled satin sheen variation
    const rShift = Math.round(Math.sin(i * 4.1) * 16 + (rand() - 0.5) * 10);
    const pr = THREE.MathUtils.clamp(baseR + rShift, 64, 232);
    rctx.fillStyle = `rgb(${pr},${pr},${pr})`;
    rctx.fillRect(0, y, size, plankH);
    const pr2 = THREE.MathUtils.clamp(pr + (i % 2 === 0 ? -10 : 12), 64, 232);
    rctx.fillStyle = `rgb(${pr2},${pr2},${pr2})`;
    rctx.fillRect(jointX, y, size - jointX, plankH);

    // Cathedral-arch wood grain figures (tangential flat-sawn growth ring arches)
    const archCount = 2 + (i % 2);
    for (let a = 0; a < archCount; a++) {
      const archX = ((i * 257 + a * 419 + 140) % (size - 160)) + 80;
      const archY = y + plankH * (0.28 + ((i * 7 + a * 13) % 5) * 0.11);
      const maxRx = size * (0.22 + (a % 2) * 0.12);
      const maxRy = plankH * (0.38 + (i % 3) * 0.09);

      for (let ring = 1; ring <= 8; ring++) {
        const t = ring / 8;
        const rx = maxRx * (0.16 + t * 0.84);
        const ry = maxRy * (0.12 + t * 0.88);
        const ringAlpha = 0.075 + (1 - t) * 0.085;

        actx.strokeStyle = opts.grainColor;
        actx.globalAlpha = ringAlpha;
        actx.lineWidth = 1.1 + (ring % 2) * 0.85;
        actx.beginPath();
        actx.ellipse(archX, archY, rx, ry, (a - 0.5) * 0.03, 0, Math.PI * 2);
        actx.stroke();

        bctx.strokeStyle = ring % 2 === 0 ? 'rgba(198,198,198,0.16)' : 'rgba(54,54,54,0.20)';
        bctx.lineWidth = 1.3;
        bctx.beginPath();
        bctx.ellipse(archX, archY, rx, ry, (a - 0.5) * 0.03, 0, Math.PI * 2);
        bctx.stroke();

        rctx.strokeStyle = ring % 2 === 0 ? 'rgba(248,248,248,0.10)' : 'rgba(20,20,20,0.08)';
        rctx.lineWidth = 1.6;
        rctx.beginPath();
        rctx.ellipse(archX, archY, rx, ry, (a - 0.5) * 0.03, 0, Math.PI * 2);
        rctx.stroke();
      }
    }

    // Fine organic wood fibers & earlywood/latewood bands
    const fiberCount = 42;
    for (let f = 0; f < fiberCount; f++) {
      const fy = y + ((f + 0.5) / fiberCount) * plankH;
      const waveA = Math.sin(i * 2.1 + f * 0.62) * 6.5;
      const waveB = Math.cos(i * 1.4 + f * 0.85) * 4.8;
      const alpha = 0.045 + ((f * 7 + i * 3) % 5) * 0.024;

      actx.strokeStyle = opts.grainColor;
      actx.globalAlpha = alpha;
      actx.lineWidth = 0.85 + (f % 3) * 0.65;
      actx.beginPath();
      actx.moveTo(0, fy);
      actx.bezierCurveTo(size * 0.33, fy + waveA, size * 0.66, fy + waveB, size, fy);
      actx.stroke();

      // Subtle warm medullary ray highlight on alternating fibers
      if (f % 7 === 0) {
        actx.strokeStyle = 'rgba(248, 224, 186, 0.055)';
        actx.globalAlpha = 1;
        actx.lineWidth = 1.1;
        actx.beginPath();
        actx.moveTo(0, fy + 1);
        actx.bezierCurveTo(size * 0.33, fy + waveA + 1, size * 0.66, fy + waveB + 1, size, fy + 1);
        actx.stroke();
      }

      bctx.strokeStyle = f % 2 === 0 ? 'rgba(212,212,212,0.17)' : 'rgba(52,52,52,0.20)';
      bctx.lineWidth = 1.15;
      bctx.beginPath();
      bctx.moveTo(0, fy);
      bctx.bezierCurveTo(size * 0.33, fy + waveA, size * 0.66, fy + waveB, size, fy);
      bctx.stroke();

      rctx.strokeStyle = f % 3 === 0 ? 'rgba(255,255,255,0.09)' : 'rgba(0,0,0,0.07)';
      rctx.lineWidth = 1.4;
      rctx.beginPath();
      rctx.moveTo(0, fy);
      rctx.bezierCurveTo(size * 0.33, fy + waveA, size * 0.66, fy + waveB, size, fy);
      rctx.stroke();
    }
    actx.globalAlpha = 1;

    // Occasional organic timber knot with concentric deflected rings
    if (i % 3 === 1) {
      const kx = ((i * 271) % Math.max(240, size - 280)) + 140;
      const ky = y + plankH * 0.52;
      const knotGrad = actx.createRadialGradient(kx, ky, 1.5, kx, ky, 24);
      knotGrad.addColorStop(0, 'rgba(20,11,6,0.58)');
      knotGrad.addColorStop(0.45, 'rgba(34,19,10,0.28)');
      knotGrad.addColorStop(1, 'rgba(0,0,0,0)');
      actx.fillStyle = knotGrad;
      actx.beginPath();
      actx.ellipse(kx, ky, 28, 9.5, 0.04, 0, Math.PI * 2);
      actx.fill();

      bctx.fillStyle = 'rgba(42,42,42,0.45)';
      bctx.beginPath();
      bctx.ellipse(kx, ky, 14, 5, 0.04, 0, Math.PI * 2);
      bctx.fill();

      for (let kr = 1; kr <= 3; kr++) {
        actx.strokeStyle = opts.grainColor;
        actx.globalAlpha = 0.22 - kr * 0.04;
        actx.lineWidth = 1.1;
        actx.beginPath();
        actx.ellipse(kx, ky, 14 + kr * 11, 5 + kr * 3.8, 0.04, 0, Math.PI * 2);
        actx.stroke();
      }
      actx.globalAlpha = 1;
    }

    actx.restore();
    bctx.restore();
    rctx.restore();
  }

  // Stamp open-pore hardwood pattern across all 3 maps (fast createPattern pass)
  const pAPat = actx.createPattern(poreA, 'repeat');
  if (pAPat) {
    actx.fillStyle = pAPat;
    actx.fillRect(0, 0, size, size);
  }
  const pBPat = bctx.createPattern(poreB, 'repeat');
  if (pBPat) {
    bctx.fillStyle = pBPat;
    bctx.fillRect(0, 0, size, size);
  }
  const pRPat = rctx.createPattern(poreR, 'repeat');
  if (pRPat) {
    rctx.fillStyle = pRPat;
    rctx.fillRect(0, 0, size, size);
  }

  // Crisp micro-beveled plank seams & staggered end joints (drawn on top of pores)
  for (let i = 0; i < opts.planks; i++) {
    const y = i * plankH;
    const jointX = ((i * 389 + 150) % Math.max(200, size - 220)) + 90;

    // Horizontal beveled V-groove seam
    actx.fillStyle = 'rgba(12, 7, 4, 0.62)';
    actx.fillRect(0, y, size, 2.2);
    actx.fillStyle = 'rgba(255, 236, 206, 0.08)';
    actx.fillRect(0, y + 2.2, size, 1.5);
    actx.fillStyle = 'rgba(18, 11, 6, 0.22)';
    actx.fillRect(0, Math.max(0, y - 1.5), size, 1.5);

    bctx.fillStyle = '#484848';
    bctx.fillRect(0, Math.max(0, y - 2), size, 6.5);
    bctx.fillStyle = '#121212';
    bctx.fillRect(0, y, size, 2.5);
    bctx.fillStyle = '#9a9a9a';
    bctx.fillRect(0, y + 3.2, size, 1.5);

    rctx.fillStyle = '#ececec';
    rctx.fillRect(0, Math.max(0, y - 1), size, 4);

    // Staggered vertical end-joint chamfer
    actx.fillStyle = 'rgba(12, 7, 4, 0.54)';
    actx.fillRect(jointX, y, 2, plankH);
    actx.fillStyle = 'rgba(255, 236, 206, 0.07)';
    actx.fillRect(jointX + 2, y, 1.2, plankH);

    bctx.fillStyle = '#444444';
    bctx.fillRect(jointX - 1.5, y, 5, plankH);
    bctx.fillStyle = '#181818';
    bctx.fillRect(jointX, y, 2, plankH);

    rctx.fillStyle = '#e8e8e8';
    rctx.fillRect(jointX - 1, y, 3.5, plankH);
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
 * Layered sky glow, backlit twilight clouds, misty distant mountain ridge,
 * European roofline silhouettes, and multi-depth warm bokeh city lights.
 */
export function createTwilightCityTexture(anisotropy: number): THREE.CanvasTexture {
  const w = 2048;
  const h = 1280;
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  const ctx = c.getContext('2d')!;
  const rand = mulberry32(4099);

  // Smooth photorealistic blue-hour zenith to warm amber-rose horizon
  const sky = ctx.createLinearGradient(0, 0, 0, h);
  sky.addColorStop(0.0, '#070e1d');
  sky.addColorStop(0.24, '#101f3b');
  sky.addColorStop(0.48, '#1e3357');
  sky.addColorStop(0.66, '#3f4264');
  sky.addColorStop(0.79, '#79525e');
  sky.addColorStop(0.90, '#b97558');
  sky.addColorStop(0.97, '#ce8e62');
  sky.addColorStop(1.0, '#6e453e');
  ctx.fillStyle = sky;
  ctx.fillRect(0, 0, w, h);

  // Warm sunset afterglow low on the horizon
  const sunGlow = ctx.createRadialGradient(w * 0.34, h * 0.87, 16, w * 0.34, h * 0.87, 940);
  sunGlow.addColorStop(0.0, 'rgba(255, 202, 134, 0.54)');
  sunGlow.addColorStop(0.28, 'rgba(232, 138, 104, 0.28)');
  sunGlow.addColorStop(0.62, 'rgba(104, 112, 166, 0.10)');
  sunGlow.addColorStop(1.0, 'rgba(0, 0, 0, 0)');
  ctx.fillStyle = sunGlow;
  ctx.fillRect(0, 0, w, h);

  // Secondary cool-indigo zenith depth wash on the right
  const zenithCool = ctx.createRadialGradient(w * 0.82, h * 0.14, 40, w * 0.82, h * 0.14, 900);
  zenithCool.addColorStop(0.0, 'rgba(18, 38, 78, 0.36)');
  zenithCool.addColorStop(1.0, 'rgba(0, 0, 0, 0)');
  ctx.fillStyle = zenithCool;
  ctx.fillRect(0, 0, w, h);

  // Subtle high twilight stars (delicate pinpoints with slight color temperature spread)
  for (let i = 0; i < 110; i++) {
    const sx = (i * 293 + 41) % w;
    const sy = (i * 137 + 19) % Math.floor(h * 0.44);
    const fade = 1 - sy / (h * 0.46);
    const alpha = (0.12 + ((i * 19) % 5) * 0.09) * fade;
    ctx.fillStyle =
      i % 5 === 0
        ? `rgba(255, 232, 198, ${alpha.toFixed(3)})`
        : `rgba(220, 236, 255, ${alpha.toFixed(3)})`;
    ctx.beginPath();
    ctx.arc(sx, sy, i % 4 === 0 ? 1.35 : 0.8, 0, Math.PI * 2);
    ctx.fill();
  }

  // Realistic multi-layered sculpted twilight clouds (cool upper shadow + sunlit warm underbelly)
  const cloudClusters = [
    { x: 280, y: 340, rx: 410, ry: 44, top: 'rgba(24, 38, 68, 0.26)', lit: 'rgba(176, 162, 196, 0.15)' },
    { x: 960, y: 270, rx: 520, ry: 50, top: 'rgba(20, 34, 62, 0.24)', lit: 'rgba(154, 168, 208, 0.13)' },
    { x: 1650, y: 380, rx: 470, ry: 46, top: 'rgba(26, 38, 66, 0.24)', lit: 'rgba(174, 164, 196, 0.14)' },
    { x: 460, y: 555, rx: 560, ry: 46, top: 'rgba(42, 44, 74, 0.26)', lit: 'rgba(240, 168, 134, 0.20)' },
    { x: 1320, y: 530, rx: 580, ry: 44, top: 'rgba(38, 42, 70, 0.24)', lit: 'rgba(222, 154, 136, 0.17)' },
    { x: 740, y: 695, rx: 660, ry: 38, top: 'rgba(56, 46, 72, 0.22)', lit: 'rgba(255, 188, 132, 0.24)' },
    { x: 1580, y: 665, rx: 520, ry: 34, top: 'rgba(48, 44, 70, 0.20)', lit: 'rgba(242, 166, 128, 0.18)' },
  ];

  cloudClusters.forEach((cl) => {
    // Soft sunlit underside
    const litG = ctx.createRadialGradient(cl.x, cl.y + cl.ry * 0.28, 12, cl.x, cl.y + cl.ry * 0.2, cl.rx);
    litG.addColorStop(0, cl.lit);
    litG.addColorStop(0.65, cl.lit.replace(/0\.\d+\)/, '0.05)'));
    litG.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = litG;
    ctx.beginPath();
    ctx.ellipse(cl.x, cl.y + cl.ry * 0.25, cl.rx, cl.ry * 0.85, -0.025, 0, Math.PI * 2);
    ctx.fill();

    // Sculpted darker cloud belly slightly offset above
    for (let p = -2; p <= 2; p++) {
      const px = cl.x + p * cl.rx * 0.24;
      const py = cl.y - Math.abs(p) * 3 - 4;
      const prx = cl.rx * (0.42 - Math.abs(p) * 0.05);
      const pry = cl.ry * (0.72 - Math.abs(p) * 0.08);
      const topG = ctx.createRadialGradient(px, py, 6, px, py, prx);
      topG.addColorStop(0, cl.top);
      topG.addColorStop(1, 'rgba(0,0,0,0)');
      ctx.fillStyle = topG;
      ctx.beginPath();
      ctx.ellipse(px, py, prx, pry, -0.02, 0, Math.PI * 2);
      ctx.fill();
    }
  });

  // Far misty mountain range (soft atmospheric blue-violet silhouette)
  const farMtnGrad = ctx.createLinearGradient(0, h * 0.64, 0, h * 0.84);
  farMtnGrad.addColorStop(0, 'rgba(46, 54, 86, 0.72)');
  farMtnGrad.addColorStop(1, 'rgba(66, 62, 92, 0.35)');
  ctx.fillStyle = farMtnGrad;
  ctx.beginPath();
  ctx.moveTo(0, h);
  ctx.lineTo(0, h * 0.74);
  for (let x = 0; x <= w; x += 32) {
    const peakY =
      h * 0.735 -
      Math.sin(x * 0.0021 + 0.8) * 58 -
      Math.cos(x * 0.0049) * 28 -
      Math.sin(x * 0.0115) * 12;
    ctx.lineTo(x, peakY);
  }
  ctx.lineTo(w, h);
  ctx.closePath();
  ctx.fill();

  // Soft luminous mountain mist separating far peaks from closer hills
  const mountainMist = ctx.createLinearGradient(0, h * 0.68, 0, h * 0.82);
  mountainMist.addColorStop(0, 'rgba(138, 122, 152, 0)');
  mountainMist.addColorStop(0.55, 'rgba(176, 134, 136, 0.22)');
  mountainMist.addColorStop(1, 'rgba(54, 58, 86, 0.12)');
  ctx.fillStyle = mountainMist;
  ctx.fillRect(0, h * 0.68, w, h * 0.14);

  // Closer atmospheric hill ridge
  const nearRidgeGrad = ctx.createLinearGradient(0, h * 0.72, 0, h * 0.90);
  nearRidgeGrad.addColorStop(0, '#202840');
  nearRidgeGrad.addColorStop(1, '#161c2e');
  ctx.fillStyle = nearRidgeGrad;
  ctx.beginPath();
  ctx.moveTo(0, h);
  ctx.lineTo(0, h * 0.79);
  for (let x = 0; x <= w; x += 48) {
    const ridgeY =
      h * 0.79 -
      Math.sin(x * 0.0029) * 36 -
      Math.cos(x * 0.0068 + 1.2) * 18 -
      Math.sin(x * 0.014) * 7;
    ctx.lineTo(x, ridgeY);
  }
  ctx.lineTo(w, h);
  ctx.closePath();
  ctx.fill();

  // Warm city-glow dome rising softly behind the European skyline
  const cityGlow = ctx.createLinearGradient(0, h * 0.74, 0, h * 0.93);
  cityGlow.addColorStop(0, 'rgba(255, 178, 108, 0)');
  cityGlow.addColorStop(0.72, 'rgba(255, 164, 92, 0.16)');
  cityGlow.addColorStop(1, 'rgba(255, 146, 78, 0.06)');
  ctx.fillStyle = cityGlow;
  ctx.fillRect(0, h * 0.74, w, h * 0.19);

  // Midground misty European skyline (fine realistic scale, pitched roofs, mansards & spires)
  let mx = 0;
  let mIdx = 0;
  while (mx < w) {
    const bw = 40 + ((mIdx * 37) % 66);
    const bh = 104 + ((mIdx * 71 + (mIdx % 3) * 43) % 162);
    const topY = h * 0.885 - bh;
    ctx.fillStyle = mIdx % 2 === 0 ? '#141b2c' : '#182034';
    ctx.fillRect(mx, topY, bw + 2, h - topY);

    // Occasional pitched European roof or subtle church spire
    if (mIdx % 4 === 1) {
      ctx.beginPath();
      ctx.moveTo(mx - 2, topY);
      ctx.lineTo(mx + bw * 0.5, topY - 22);
      ctx.lineTo(mx + bw + 2, topY);
      ctx.closePath();
      ctx.fill();
    } else if (mIdx % 11 === 3) {
      ctx.beginPath();
      ctx.moveTo(mx + bw * 0.34, topY);
      ctx.lineTo(mx + bw * 0.5, topY - 54);
      ctx.lineTo(mx + bw * 0.66, topY);
      ctx.closePath();
      ctx.fill();
    }

    // Tiny realistic distant micro-windows
    for (let wy = topY + 14; wy < h * 0.9; wy += 15) {
      for (let wx = mx + 7; wx < mx + bw - 8; wx += 10.5) {
        const hsh = (wx * 17 + wy * 31 + mIdx * 23) % 19;
        if (hsh === 0 || hsh === 4 || hsh === 11) {
          ctx.fillStyle =
            hsh === 0
              ? 'rgba(255, 208, 134, 0.50)'
              : hsh === 11
                ? 'rgba(255, 178, 102, 0.36)'
                : 'rgba(182, 214, 255, 0.26)';
          ctx.fillRect(wx, wy, 3.2, 4.8);
        }
      }
    }
    mx += bw;
    mIdx++;
  }

  // Atmospheric valley haze veil separating midground skyline from foreground
  const mist = ctx.createLinearGradient(0, h * 0.69, 0, h * 0.96);
  mist.addColorStop(0, 'rgba(62, 68, 96, 0)');
  mist.addColorStop(0.55, 'rgba(134, 102, 104, 0.25)');
  mist.addColorStop(1, 'rgba(26, 30, 48, 0.58)');
  ctx.fillStyle = mist;
  ctx.fillRect(0, h * 0.69, w, h * 0.27);

  // Layer 1: Distant sparkling warm & cool city bokeh clusters along horizon
  for (let i = 0; i < 68; i++) {
    const lx = rand() * w;
    const ly = h * (0.81 + rand() * 0.10);
    const rad = 4 + rand() * 6;
    const warm = rand() > 0.22;
    const lg = ctx.createRadialGradient(lx, ly, 0.4, lx, ly, rad);
    lg.addColorStop(0, warm ? 'rgba(255, 218, 148, 0.72)' : 'rgba(196, 224, 255, 0.54)');
    lg.addColorStop(0.5, warm ? 'rgba(255, 174, 92, 0.24)' : 'rgba(130, 182, 245, 0.16)');
    lg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = lg;
    ctx.beginPath();
    ctx.arc(lx, ly, rad, 0, Math.PI * 2);
    ctx.fill();
  }

  // Foreground dark tree canopy along bottom edge
  for (let i = 0; i < 38; i++) {
    const tx = (i / 37) * w + Math.sin(i * 4.3) * 28;
    const ty = h * 0.935 + Math.cos(i * 2.1) * 26;
    const rad = 52 + (i % 4) * 24;
    ctx.fillStyle = i % 2 === 0 ? '#0b1019' : '#101624';
    ctx.beginPath();
    ctx.arc(tx, ty, rad, 0, Math.PI * 2);
    ctx.fill();
  }

  // Layer 2: Dreamy foreground warm evening streetlight bokeh discs peeking through trees
  for (let i = 0; i < 34; i++) {
    const lx = 44 + i * 60 + ((i * 29) % 34);
    const ly = h * 0.865 + ((i * 19) % 58);
    const rad = 11 + (i % 4) * 5.5;
    const lg = ctx.createRadialGradient(lx, ly, 0.5, lx, ly, rad);
    if (i % 5 === 0) {
      lg.addColorStop(0, 'rgba(255, 232, 182, 0.82)');
      lg.addColorStop(0.58, 'rgba(255, 186, 104, 0.34)');
      lg.addColorStop(0.84, 'rgba(255, 168, 86, 0.18)');
      lg.addColorStop(1, 'rgba(0,0,0,0)');
    } else {
      lg.addColorStop(0, 'rgba(255, 208, 134, 0.76)');
      lg.addColorStop(0.42, 'rgba(255, 174, 92, 0.26)');
      lg.addColorStop(1, 'rgba(0,0,0,0)');
    }
    ctx.fillStyle = lg;
    ctx.beginPath();
    ctx.arc(lx, ly, rad, 0, Math.PI * 2);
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
export function createPhoneContactsTexture(
  anisotropy: number,
  locale: 'uk' | 'en' = 'uk'
): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 512;
  c.height = 1024;
  const ctx = c.getContext('2d')!;

  const bg = ctx.createLinearGradient(0, 0, 0, 1024);
  bg.addColorStop(0, '#0e1626');
  bg.addColorStop(0.55, '#090e18');
  bg.addColorStop(1, '#060910');
  ctx.fillStyle = bg;
  ctx.fillRect(0, 0, 512, 1024);

  // Subtle ambient amber radial glow behind centered text
  const glow = ctx.createRadialGradient(256, 512, 16, 256, 512, 240);
  glow.addColorStop(0, 'rgba(251, 191, 36, 0.16)');
  glow.addColorStop(1, 'rgba(251, 191, 36, 0)');
  ctx.fillStyle = glow;
  ctx.fillRect(0, 260, 512, 520);

  // Dynamic Island & live local time
  ctx.fillStyle = '#000000';
  ctx.beginPath();
  ctx.roundRect(182, 24, 148, 36, 18);
  ctx.fill();

  let nowTime = '12:00';
  try {
    nowTime = new Intl.DateTimeFormat(locale === 'uk' ? 'uk-UA' : 'en-GB', {
      hour: '2-digit',
      minute: '2-digit',
      hour12: false,
    }).format(new Date());
  } catch {
    // Fallback if Intl fails
  }
  ctx.fillStyle = '#e2e8f0';
  ctx.font = '600 22px system-ui, sans-serif';
  ctx.fillText(nowTime, 40, 50);

  // Centered 2-row CONTACT / US text (no bottom tap button)
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillStyle = '#fbbf24';
  ctx.font = '800 66px system-ui, sans-serif';
  ctx.fillText(locale === 'uk' ? 'ЗВʼЯЗОК' : 'CONTACT', 256, 472);
  ctx.fillStyle = '#f8fafc';
  ctx.font = '800 66px system-ui, sans-serif';
  ctx.fillText(locale === 'uk' ? 'З НАМИ' : 'US', 256, 552);

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}



export interface NotebookSpreadData {
  questionNum: string;
  totalQuestions: string;
  pageNumLeft: string;
  pageNumRight: string;
  question: string;
  answer: string;
  locale: StudioLocale;
}

function wrapNotebookLines(ctx: CanvasRenderingContext2D, text: string, maxWidth: number): string[] {
  const words = text.trim().split(/\s+/);
  const lines: string[] = [];
  let current = '';
  for (let i = 0; i < words.length; i++) {
    const word = words[i];
    const candidate = current ? `${current} ${word}` : word;
    if (ctx.measureText(candidate).width <= maxWidth) {
      current = candidate;
    } else {
      if (current) lines.push(current);
      current = word;
    }
  }
  if (current) lines.push(current);
  return lines;
}

function buildFaqSpreads(locale: StudioLocale): NotebookSpreadData[] {
  const baseFaq = STUDIO_INTENTS.find((it) => it.id === 'faq');
  const localized = baseFaq ? getLocalizedIntent(baseFaq, locale) : null;
  const items = localized?.faq ?? [];
  const total = String(items.length).padStart(2, '0');
  return items.map((item, idx) => ({
    questionNum: String(idx + 1).padStart(2, '0'),
    totalQuestions: total,
    pageNumLeft: String(idx * 2 + 1).padStart(2, '0'),
    pageNumRight: String(idx * 2 + 2).padStart(2, '0'),
    question: item.question,
    answer: item.answer,
    locale,
  }));
}

function renderSingleNotebookPage(
  ctx: CanvasRenderingContext2D,
  xOffset: number,
  pageW: number,
  pageH: number,
  side: 'left' | 'right',
  spread: NotebookSpreadData
): void {
  // Clear & draw warm archival paper base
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

  const textMaxW = pageW - 92;

  if (side === 'left') {
    const header =
      spread.locale === 'uk'
        ? `Питання #${spread.questionNum} / ${spread.totalQuestions}`
        : `Question #${spread.questionNum} / ${spread.totalQuestions}`;
    ctx.fillStyle = '#0f172a';
    ctx.font = '700 30px Georgia, serif';
    ctx.fillText(header, xOffset + 44, 86);

    ctx.fillStyle = 'rgba(217, 138, 36, 0.45)';
    ctx.fillRect(xOffset + 42, 94, Math.min(textMaxW, ctx.measureText(header).width + 10), 8);

    // Wrapped question text aligned with ruled lines
    ctx.fillStyle = '#0f172a';
    ctx.font = '700 25px Georgia, serif';
    const qLines = wrapNotebookLines(ctx, spread.question, textMaxW);
    qLines.slice(0, 9).forEach((line, idx) => {
      ctx.fillText(line, xOffset + 44, 168 + idx * 44);
    });

    // Bottom stamp badge
    const badge =
      spread.locale === 'uk'
        ? `DEV DIALOGUE · FAQ #${spread.questionNum}`
        : `DEV DIALOGUE · FAQ #${spread.questionNum}`;
    ctx.strokeStyle = 'rgba(180, 112, 28, 0.55)';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.roundRect(xOffset + 44, pageH - 134, pageW - 96, 48, 10);
    ctx.stroke();
    ctx.fillStyle = '#925414';
    ctx.font = '700 17px ui-monospace, monospace';
    ctx.fillText(badge, xOffset + 64, pageH - 104);
  } else {
    const answerHeader =
      spread.locale === 'uk'
        ? `Відповідь · #${spread.questionNum}`
        : `Answer · #${spread.questionNum}`;
    ctx.fillStyle = '#0f172a';
    ctx.font = '700 30px Georgia, serif';
    ctx.fillText(answerHeader, xOffset + 48, 86);

    ctx.fillStyle = 'rgba(56, 132, 212, 0.36)';
    ctx.fillRect(xOffset + 46, 94, Math.min(textMaxW, ctx.measureText(answerHeader).width + 10), 8);

    ctx.fillStyle = '#1e293b';
    ctx.font = '500 22px system-ui, sans-serif';
    const aLines = wrapNotebookLines(ctx, spread.answer, textMaxW);
    aLines.slice(0, 12).forEach((line, idx) => {
      ctx.fillText(line, xOffset + 48, 168 + idx * 44);
    });
  }
}

export interface NotebookTextureBank {
  leftTextures: THREE.CanvasTexture[];
  rightTextures: THREE.CanvasTexture[];
  ensureSpread: (index: number) => void;
  setLocale: (locale: StudioLocale, activeIndex: number) => void;
  dispose: () => void;
}

/**
 * Generates individual left & right page textures for all FAQ spreads
 * so the 3D open book flips directly to each selected question #01..#20.
 */
export function createNotebookSpreadBank(
  anisotropy: number,
  initialLocale: StudioLocale = 'uk'
): NotebookTextureBank {
  const pageW = 1024;
  const pageH = 1536;
  const logicalW = 512;
  const logicalH = 768;
  const leftTextures: THREE.CanvasTexture[] = [];
  const rightTextures: THREE.CanvasTexture[] = [];
  let currentLocale: StudioLocale = initialLocale;
  let spreads = buildFaqSpreads(currentLocale);
  const rendered: boolean[] = [];
  let idleHandle: number | null = null;
  let disposed = false;

  const leftCanvases: HTMLCanvasElement[] = [];
  const rightCanvases: HTMLCanvasElement[] = [];

  const drawSpreadPair = (idx: number) => {
    const spread = spreads[idx];
    if (!spread) return;
    const lCtx = leftCanvases[idx].getContext('2d')!;
    lCtx.setTransform(2, 0, 0, 2, 0, 0);
    renderSingleNotebookPage(lCtx, 0, logicalW, logicalH, 'left', spread);
    const rCtx = rightCanvases[idx].getContext('2d')!;
    rCtx.setTransform(2, 0, 0, 2, 0, 0);
    renderSingleNotebookPage(rCtx, 0, logicalW, logicalH, 'right', spread);
    leftTextures[idx].needsUpdate = true;
    rightTextures[idx].needsUpdate = true;
  };

  spreads.forEach((_, idx) => {
    const lc = document.createElement('canvas');
    lc.width = pageW;
    lc.height = pageH;
    const rc = document.createElement('canvas');
    rc.width = pageW;
    rc.height = pageH;
    leftCanvases.push(lc);
    rightCanvases.push(rc);

    const lTex = new THREE.CanvasTexture(lc);
    lTex.colorSpace = THREE.SRGBColorSpace;
    lTex.anisotropy = anisotropy;
    leftTextures.push(lTex);

    const rTex = new THREE.CanvasTexture(rc);
    rTex.colorSpace = THREE.SRGBColorSpace;
    rTex.anisotropy = anisotropy;
    rightTextures.push(rTex);

    if (idx === 0) {
      drawSpreadPair(0);
      rendered.push(true);
    } else {
      rendered.push(false);
    }
  });

  const ensureSpread = (idx: number) => {
    if (disposed || idx < 0 || idx >= spreads.length || rendered[idx]) return;
    rendered[idx] = true;
    drawSpreadPair(idx);
  };

  // Pre-warm spreads 1..2 during idle frames; remaining spreads render on-demand in <2ms on click
  const scheduleNextIdle = (nextIdx: number) => {
    if (disposed || nextIdx >= Math.min(3, spreads.length)) return;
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
    setLocale(nextLocale: StudioLocale, activeIndex: number) {
      if (disposed || nextLocale === currentLocale) return;
      currentLocale = nextLocale;
      spreads = buildFaqSpreads(nextLocale);
      rendered.fill(false);
      ensureSpread(Math.max(0, Math.min(spreads.length - 1, activeIndex)));
    },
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
  update: (elapsed: number, activeLine: string, featureId?: string, speechAmp?: number) => void;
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

  const drawFeatureMockup = (
    c2: CanvasRenderingContext2D,
    featureId: string,
    elapsed: number
  ) => {
    // Opaque app content panel covering the main workspace right of sidebar
    const px = 310;
    const py = 20;
    const pw = 1718;
    const ph = 984;
    c2.fillStyle = '#0e0f14';
    c2.beginPath();
    c2.roundRect(px, py, pw, ph, 24);
    c2.fill();
    c2.strokeStyle = 'rgba(255,255,255,0.09)';
    c2.lineWidth = 2;
    c2.stroke();

    const drawHeader = (title: string, sub: string, badge?: string, badgeCol = '#60a5fa') => {
      c2.fillStyle = '#fafafa';
      c2.font = '700 40px system-ui, sans-serif';
      c2.fillText(title, px + 44, py + 76);
      c2.fillStyle = '#a1a1aa';
      c2.font = '400 22px system-ui, sans-serif';
      c2.fillText(sub, px + 44, py + 114);
      if (badge) {
        c2.fillStyle = 'rgba(59,130,246,0.16)';
        c2.beginPath();
        c2.roundRect(px + pw - 270, py + 42, 226, 44, 22);
        c2.fill();
        c2.strokeStyle = badgeCol;
        c2.lineWidth = 1.5;
        c2.stroke();
        c2.fillStyle = badgeCol;
        c2.font = '600 19px ui-monospace, monospace';
        c2.fillText(badge, px + pw - 242, py + 70);
      }
      c2.strokeStyle = 'rgba(255,255,255,0.08)';
      c2.beginPath();
      c2.moveTo(px + 44, py + 144);
      c2.lineTo(px + pw - 44, py + 144);
      c2.stroke();
    };

    const drawCard = (x: number, y: number, w: number, h: number, fill = '#151720', stroke = 'rgba(255,255,255,0.09)') => {
      c2.fillStyle = fill;
      c2.beginPath();
      c2.roundRect(x, y, w, h, 18);
      c2.fill();
      c2.strokeStyle = stroke;
      c2.lineWidth = 1.5;
      c2.stroke();
    };

    if (featureId === 'preparation') {
      drawHeader('Підготовка до співбесіди', 'Персональна карта тем на основі ваших навичок та профілю', 'Адаптивний', '#34d399');
      drawCard(px + 44, py + 174, pw - 88, 136, 'rgba(16,185,129,0.09)', 'rgba(52,211,153,0.45)');
      c2.fillStyle = '#6ee7b7';
      c2.font = '600 20px ui-monospace, monospace';
      c2.fillText('● АДАПТИВНИЙ ПРОФІЛЬ АКТИВНИЙ · Junior Backend Developer', px + 76, py + 220);
      c2.fillStyle = '#e4e4e7';
      c2.font = '400 22px system-ui, sans-serif';
      c2.fillText('Стек: C#, ASP.NET Core, PostgreSQL, EF Core · Поза досвідом: Kubernetes, Kafka', px + 76, py + 266);

      const topics = [
        ['Асинхронність (async / await & Task)', 'Високий пріоритет', '#f87171'],
        ['Індекси та оптимізація SQL-запитів', 'Високий пріоритет', '#f87171'],
        ['Dependency Injection та життєві цикли', 'Середній пріоритет', '#fbbf24'],
        ['REST API: ідемпотентність і статус-коди', 'Уже покрито', '#34d399'],
      ];
      topics.forEach(([name, tag, col], i) => {
        const cy = py + 344 + i * 136;
        drawCard(px + 44, cy, pw - 88, 114);
        c2.fillStyle = '#fafafa';
        c2.font = '600 25px system-ui, sans-serif';
        c2.fillText(name, px + 76, cy + 52);
        c2.fillStyle = '#a1a1aa';
        c2.font = '400 19px system-ui, sans-serif';
        c2.fillText('Рекомендовані матеріали · Офіційна документація + практика', px + 76, cy + 88);
        c2.fillStyle = col;
        c2.font = '600 18px ui-monospace, monospace';
        c2.fillText(tag, px + pw - 320, cy + 62);
      });
    } else if (featureId === 'training') {
      drawHeader('Тренування питань', 'Флешкартки по напрямках і рівнях Junior / Middle / Senior', '14 / 45 карток', '#60a5fa');
      drawCard(px + 120, py + 200, pw - 240, 520, '#141722', 'rgba(96,165,250,0.42)');
      c2.fillStyle = '#60a5fa';
      c2.font = '600 20px ui-monospace, monospace';
      c2.fillText('MIDDLE · BACKEND · БАЗИ ДАНИХ', px + 170, py + 262);
      c2.fillStyle = '#fafafa';
      c2.font = '700 34px system-ui, sans-serif';
      c2.fillText('У чому різниця між кластерним та', px + 170, py + 344);
      c2.fillText('некластерним індексом у SQL?', px + 170, py + 392);
      drawCard(px + 170, py + 440, pw - 340, 148, 'rgba(16,185,129,0.08)', 'rgba(52,211,153,0.32)');
      c2.fillStyle = '#6ee7b7';
      c2.font = '600 19px ui-monospace, monospace';
      c2.fillText('ЕТАЛОННА ВІДПОВІДЬ', px + 200, py + 480);
      c2.fillStyle = '#d4d4d8';
      c2.font = '400 21px system-ui, sans-serif';
      c2.fillText('Кластерний індекс визначає фізичний порядок рядків у таблиці (лише 1 на таблицю),', px + 200, py + 520);
      c2.fillText('а некластерний зберігає окрему B-Tree структуру з посиланнями на рядки.', px + 200, py + 554);

      drawCard(px + 260, py + 764, 520, 74, 'rgba(244,63,94,0.14)', 'rgba(244,63,94,0.48)');
      c2.fillStyle = '#fda4af';
      c2.font = '600 24px system-ui, sans-serif';
      c2.fillText('Повторити пізніше', px + 408, py + 810);
      drawCard(px + 840, py + 764, 520, 74, 'rgba(16,185,129,0.2)', 'rgba(52,211,153,0.6)');
      c2.fillStyle = '#6ee7b7';
      c2.fillText('Знаю впевнено ✓', px + 1005, py + 810);
    } else if (featureId === 'study_plan') {
      drawHeader('План навчання', 'Чекліст тем із пріоритетами та прогресом вивчення', '68% виконано', '#fbbf24');
      drawCard(px + 44, py + 176, pw - 88, 96);
      c2.fillStyle = '#27272a';
      c2.beginPath();
      c2.roundRect(px + 76, py + 216, pw - 152, 18, 9);
      c2.fill();
      c2.fillStyle = '#fbbf24';
      c2.beginPath();
      c2.roundRect(px + 76, py + 216, (pw - 152) * 0.68, 18, 9);
      c2.fill();

      const items = [
        [true, 'HTTP/2, CORS та безпека веб-застосунків', 'Frontend · Junior'],
        [true, 'Event Loop, Microtasks та Macrotasks у JS', 'Frontend · Middle'],
        [false, 'Оптимізація рендерингу React та мемоїзація', 'Frontend · Middle'],
        [false, 'Паттерни кешування та інвалідація (Redis)', 'Backend · Senior'],
      ] as const;
      items.forEach(([done, title, meta], i) => {
        const cy = py + 306 + i * 144;
        drawCard(px + 44, cy, pw - 88, 120, done ? 'rgba(16,185,129,0.07)' : '#151720');
        c2.fillStyle = done ? '#34d399' : '#52525b';
        c2.font = '700 28px system-ui, sans-serif';
        c2.fillText(done ? '✓' : '○', px + 78, cy + 68);
        c2.fillStyle = done ? '#a1a1aa' : '#fafafa';
        c2.font = '600 25px system-ui, sans-serif';
        c2.fillText(title, px + 128, cy + 56);
        c2.fillStyle = '#71717a';
        c2.font = '400 20px ui-monospace, monospace';
        c2.fillText(meta, px + 128, cy + 92);
      });
    } else if (featureId === 'daily') {
      drawHeader('Щоденний квіз', 'Перевірка відповідей локальною AI-моделлю та міні-репорти', 'Стрік: 5 днів', '#f59e0b');
      drawCard(px + 44, py + 178, pw - 88, 146, 'rgba(16,185,129,0.1)', 'rgba(52,211,153,0.45)');
      c2.fillStyle = '#a1a1aa';
      c2.font = '600 18px ui-monospace, monospace';
      c2.fillText('РЕЗУЛЬТАТ КВІЗУ', px + 78, py + 220);
      c2.fillStyle = '#34d399';
      c2.font = '700 44px system-ui, sans-serif';
      c2.fillText('Середня оцінка: 86%', px + 78, py + 278);

      drawCard(px + 44, py + 356, pw - 88, 520, '#141722', 'rgba(96,165,250,0.4)');
      c2.fillStyle = '#60a5fa';
      c2.font = '600 20px ui-monospace, monospace';
      c2.fillText('МІНІ-РЕПОРТ · JUNIOR · BACKEND · 92%', px + 78, py + 408);
      c2.fillStyle = '#fafafa';
      c2.font = '700 28px system-ui, sans-serif';
      c2.fillText('Для чого призначений тип record у C#?', px + 78, py + 458);
      drawCard(px + 78, py + 492, pw - 156, 128, '#1a1d28');
      c2.fillStyle = '#a1a1aa';
      c2.font = '600 17px ui-monospace, monospace';
      c2.fillText('ТВОЯ ВІДПОВІДЬ', px + 104, py + 528);
      c2.fillStyle = '#e4e4e7';
      c2.font = '400 21px system-ui, sans-serif';
      c2.fillText('Для імутабельних DTO-моделей із порівнянням за значенням та виразом with.', px + 104, py + 568);
      drawCard(px + 78, py + 644, pw - 156, 180, 'rgba(59,130,246,0.1)', 'rgba(96,165,250,0.35)');
      c2.fillStyle = '#93c5fd';
      c2.font = '600 17px ui-monospace, monospace';
      c2.fillText('КОМЕНТАР МОДЕЛІ', px + 104, py + 680);
      c2.fillStyle = '#e4e4e7';
      c2.font = '400 21px system-ui, sans-serif';
      c2.fillText('Точно названо value-based equality, незмінність та nondestructive mutation (with).', px + 104, py + 722);
      c2.fillText('Для 100% можна також згадати деконструкцію та різницю між record class і record struct.', px + 104, py + 760);
    } else if (featureId === 'achievements') {
      drawHeader('Досягнення', 'Колекційні голографічні Holo-картки за ваш прогрес', '6 / 14 відкрито', '#fbbf24');
      // Left: 2x3 badges grid
      const badges = [
        ['Перша співбесіда', 'Отримано', '#34d399'],
        ['Високий результат', 'Отримано', '#fbbf24'],
        ['Дослідник застосунку', 'Отримано', '#38bdf8'],
        ['Серія 3 дні', 'Отримано', '#f472b6'],
      ];
      badges.forEach(([title, st, col], i) => {
        const bx = px + 44;
        const by = py + 186 + i * 176;
        drawCard(bx, by, 980, 148, '#141720', 'rgba(251,191,36,0.35)');
        c2.fillStyle = col;
        c2.beginPath();
        c2.arc(bx + 72, by + 74, 34, 0, Math.PI * 2);
        c2.fill();
        c2.fillStyle = '#fafafa';
        c2.font = '600 26px system-ui, sans-serif';
        c2.fillText(title, bx + 132, by + 66);
        c2.fillStyle = '#34d399';
        c2.font = '600 19px ui-monospace, monospace';
        c2.fillText('● ' + st, bx + 132, by + 104);
      });
      // Right: Holo Pokémon-style Card preview with animated rainbow sheen
      const hx = px + 1090;
      const hy = py + 190;
      const hw = 540;
      const hh = 720;
      const shift = Math.sin(elapsed * 1.4) * 180;
      const hGrad = c2.createLinearGradient(hx + shift, hy, hx + hw + shift, hy + hh);
      hGrad.addColorStop(0, '#1e293b');
      hGrad.addColorStop(0.28, 'rgba(244,114,182,0.38)');
      hGrad.addColorStop(0.5, 'rgba(56,189,248,0.45)');
      hGrad.addColorStop(0.75, 'rgba(250,204,21,0.38)');
      hGrad.addColorStop(1, '#0f172a');
      drawCard(hx, hy, hw, hh, '#0c101b', '#fbbf24');
      c2.fillStyle = hGrad;
      c2.beginPath();
      c2.roundRect(hx + 10, hy + 10, hw - 20, hh - 20, 14);
      c2.fill();
      c2.fillStyle = '#38bdf8';
      c2.beginPath();
      c2.arc(hx + hw / 2, hy + 300, 118, 0, Math.PI * 2);
      c2.fill();
      c2.fillStyle = '#fafafa';
      c2.font = '700 32px system-ui, sans-serif';
      c2.fillText('Дослідник застосунку', hx + 92, hy + 580);
      c2.fillStyle = '#6ee7b7';
      c2.font = '600 20px ui-monospace, monospace';
      c2.fillText('HOLO EDITION · 08.12.2026', hx + 124, hy + 634);
    } else if (featureId === 'library') {
      drawHeader('Бібліотека знань', 'Документація, гайди, закладки та особисті нотатки', '32 матеріали', '#a78bfa');
      drawCard(px + 44, py + 178, pw - 88, 66, '#151720', 'rgba(255,255,255,0.14)');
      c2.fillStyle = '#71717a';
      c2.font = '400 22px system-ui, sans-serif';
      c2.fillText('Пошук тем, технологій та закладок…', px + 78, py + 219);
      const articles = [
        ['System Design: кешування та балансування навантаження', 'Backend · Senior', '★ Закладка'],
        ['TypeScript Generics & Type Narrowing у великих проєктах', 'Frontend · Middle', '★ Закладка'],
        ['Docker Multi-Stage Builds та оптимізація образів', 'DevOps · Junior', 'Нотатка'],
        ['Піраміда тестування та контрактні API-тести', 'QA · Middle', 'Офіційний гайд'],
      ];
      articles.forEach(([t, m, b], i) => {
        const ay = py + 278 + i * 164;
        drawCard(px + 44, ay, pw - 88, 138);
        c2.fillStyle = '#fafafa';
        c2.font = '600 25px system-ui, sans-serif';
        c2.fillText(t, px + 76, ay + 58);
        c2.fillStyle = '#a1a1aa';
        c2.font = '400 20px ui-monospace, monospace';
        c2.fillText(m, px + 76, ay + 100);
        c2.fillStyle = '#c4b5fd';
        c2.fillText(b, px + pw - 260, ay + 78);
      });
    } else if (featureId === 'model') {
      drawHeader('Профіль · Локальна модель', '3 рівні Ollama, визначення заліза ПК та Адаптивний режим', 'Ollama Ready', '#34d399');
      drawCard(px + 44, py + 174, pw - 88, 86, 'rgba(59,130,246,0.09)', 'rgba(96,165,250,0.4)');
      c2.fillStyle = '#e4e4e7';
      c2.font = '500 22px ui-monospace, monospace';
      c2.fillText('16 GB RAM · NVIDIA RTX 3060 (12 GB VRAM) · 84 GB вільно', px + 76, py + 225);

      const tiers = [
        ['Легка (Lite)', 'qwen2.5:1.5b · ~1.0 GB', 'Завантажити', false],
        ['Оптимальна (Balanced)', 'gemma3:4b · ~3.3 GB', 'Використовувати', false],
        ['Максимальна (Pro)', 'gemma4:e4b · ~5.5 GB', '● Активна', true],
      ] as const;
      tiers.forEach(([name, tag, btn, active], i) => {
        const ty = py + 288 + i * 136;
        drawCard(px + 44, ty, pw - 88, 112, active ? 'rgba(16,185,129,0.12)' : '#151720', active ? 'rgba(52,211,153,0.65)' : 'rgba(255,255,255,0.1)');
        c2.fillStyle = '#fafafa';
        c2.font = '600 26px system-ui, sans-serif';
        c2.fillText(name, px + 76, ty + 52);
        c2.fillStyle = '#a1a1aa';
        c2.font = '400 20px ui-monospace, monospace';
        c2.fillText(tag, px + 76, ty + 88);
        c2.fillStyle = active ? '#34d399' : '#60a5fa';
        c2.font = '600 21px system-ui, sans-serif';
        c2.fillText(btn, px + pw - 270, ty + 64);
      });

      drawCard(px + 44, py + 716, pw - 88, 224, '#141722', 'rgba(16,185,129,0.38)');
      c2.fillStyle = '#fafafa';
      c2.font = '600 26px system-ui, sans-serif';
      c2.fillText('Адаптивний режим програми', px + 76, py + 772);
      c2.fillStyle = '#34d399';
      c2.font = '600 20px ui-monospace, monospace';
      c2.fillText('[ АДАПТИВНИЙ АКТИВНИЙ ]', px + pw - 390, py + 772);
      c2.fillStyle = '#a1a1aa';
      c2.font = '400 21px system-ui, sans-serif';
      c2.fillText('Локальна модель проаналізувала ваш профіль та адаптує Щоденний квіз,', px + 76, py + 834);
      c2.fillText('Підготовку й оцінювання відповідей на технічній співбесіді.', px + 76, py + 874);
    }
  };

  const update = (elapsed: number, activeLine: string, featureId = 'interview', speechAmp = 0) => {
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, physW, physH);
    ctx.drawImage(staticBase, 0, 0);

    ctx.scale(scale, scale);

    if (featureId !== 'interview') {
      drawFeatureMockup(ctx, featureId, elapsed);
      texture.needsUpdate = true;
      return;
    }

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

    // Bottom speech spectrum inside video tile — animates organically ONLY when avatar is actively speaking
    const clampedAmp = Math.max(0, Math.min(1, speechAmp));
    // Asymmetric human-voice formant profile (distinct bass/mid peaks & quieter outer bins)
    const barWeights = [
      0.28, 0.48, 0.82, 0.62, 1.0, 0.76, 0.94, 0.58, 0.98,
      0.66, 0.88, 0.95, 0.52, 0.78, 0.64, 0.44, 0.36, 0.24,
    ];
    const barSeeds = [
      1.1, 4.3, 0.7, 5.9, 2.2, 4.8, 1.5, 6.4, 2.9,
      0.4, 5.2, 3.6, 4.1, 1.8, 6.1, 2.7, 0.9, 4.6,
    ];
    // Crisp syllable bursts + brief natural micro-pauses mimicking real spoken cadence
    const wordPulse = Math.pow(0.5 + 0.5 * Math.sin(elapsed * 5.8 + 0.4), 0.7);
    const syllableBurst =
      0.22 +
      0.56 * Math.abs(Math.sin(elapsed * 9.6 + Math.sin(elapsed * 2.7) * 1.4)) +
      0.34 * Math.max(0, Math.sin(elapsed * 16.4));
    const voiceEnv = Math.min(1.25, wordPulse * syllableBurst);
    for (let i = 0; i < 18; i++) {
      const seed = barSeeds[i];
      const wave =
        0.48 * Math.pow(Math.abs(Math.sin(elapsed * (10.8 + (i % 5) * 2.3) + seed)), 1.35) +
        0.34 * Math.pow(Math.abs(Math.cos(elapsed * (17.9 + (i % 4) * 3.2) - seed * 1.9)), 1.25) +
        0.18 * Math.abs(Math.sin(elapsed * 27.3 + i * 2.61));
      const dynamicH = Math.min(44, wave * voiceEnv * barWeights[i] * 56);
      const barH = 4 + dynamicH * clampedAmp;
      ctx.globalAlpha = 0.36 + clampedAmp * 0.64;
      ctx.fillStyle = i % 3 === 0 ? '#f2b458' : '#60a5fa';
      ctx.beginPath();
      ctx.roundRect(346 + i * 11, 822 - barH / 2, 5.5, barH, 3);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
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
 * Rich espresso crema with caramelized tiger-stripe mottling, micro-bubbles,
 * and a crisp layered latte-art rosetta for the Authors close-up.
 */
export function createEspressoCremaTexture(anisotropy = 4): THREE.CanvasTexture {
  const size = 512;
  const c = makeCanvas(size, size);
  const ctx = c.getContext('2d')!;
  const cx = size * 0.5;
  const cy = size * 0.5;
  const rand = mulberry32(8191);

  // Rich hazelnut-to-mahogany radial crema base with dark roasted ceramic rim meniscus
  const baseGrad = ctx.createRadialGradient(cx, cy, 18, cx, cy, size * 0.5);
  baseGrad.addColorStop(0.0, '#b97b42');
  baseGrad.addColorStop(0.38, '#8d5327');
  baseGrad.addColorStop(0.76, '#582e15');
  baseGrad.addColorStop(0.92, '#3a1b0b');
  baseGrad.addColorStop(1.0, '#220e05');
  ctx.fillStyle = baseGrad;
  ctx.fillRect(0, 0, size, size);

  // Caramelized tiger-stripe crema ribbons & mottling
  for (let i = 0; i < 92; i++) {
    const angle = rand() * Math.PI * 2;
    const rad = 28 + rand() * 185;
    const isLight = rand() > 0.48;
    ctx.strokeStyle = isLight
      ? `rgba(228, 178, 120, ${(0.14 + rand() * 0.16).toFixed(3)})`
      : `rgba(48, 20, 8, ${(0.18 + rand() * 0.2).toFixed(3)})`;
    ctx.lineWidth = 2 + rand() * 7;
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.arc(cx, cy, rad, angle, angle + 0.35 + rand() * 0.95);
    ctx.stroke();
  }

  // Fine caramelized crema micro-bubbles clustered near the outer ring & swirls
  for (let i = 0; i < 240; i++) {
    const a = rand() * Math.PI * 2;
    const dist = 82 + Math.pow(rand(), 0.72) * 155;
    const bx = cx + Math.cos(a) * dist;
    const by = cy + Math.sin(a) * dist;
    const br = 0.9 + rand() * 2.4;

    ctx.fillStyle = `rgba(44, 18, 7, ${(0.22 + rand() * 0.25).toFixed(3)})`;
    ctx.beginPath();
    ctx.arc(bx, by, br, 0, Math.PI * 2);
    ctx.fill();

    // Specular micro-bubble highlight crescent
    ctx.fillStyle = `rgba(255, 232, 198, ${(0.26 + rand() * 0.32).toFixed(3)})`;
    ctx.beginPath();
    ctx.arc(bx - br * 0.28, by - br * 0.28, br * 0.42, 0, Math.PI * 2);
    ctx.fill();
  }

  // Crisp layered latte-art rosetta (5 stacked feathered microfoam leaves + heart crown)
  ctx.save();
  ctx.translate(cx, cy);
  ctx.rotate(-0.42);

  // Soft golden milk-crema halo under the rosette
  const halo = ctx.createRadialGradient(0, -4, 14, 0, 0, 128);
  halo.addColorStop(0, 'rgba(226, 184, 134, 0.34)');
  halo.addColorStop(0.7, 'rgba(182, 126, 74, 0.14)');
  halo.addColorStop(1, 'rgba(120, 68, 32, 0)');
  ctx.fillStyle = halo;
  ctx.beginPath();
  ctx.arc(0, 0, 128, 0, Math.PI * 2);
  ctx.fill();

  const tiers = [
    { y: 54, w: 92, h: 30, alpha: 0.72 },
    { y: 26, w: 82, h: 27, alpha: 0.80 },
    { y: 0, w: 68, h: 24, alpha: 0.86 },
    { y: -24, w: 52, h: 20, alpha: 0.90 },
    { y: -44, w: 36, h: 16, alpha: 0.92 },
  ];

  tiers.forEach((tier) => {
    [-1, 1].forEach((dir) => {
      const leafGrad = ctx.createLinearGradient(0, tier.y, dir * tier.w, tier.y - tier.h);
      leafGrad.addColorStop(0, `rgba(252, 240, 222, ${tier.alpha})`);
      leafGrad.addColorStop(0.65, `rgba(238, 212, 178, ${(tier.alpha * 0.84).toFixed(2)})`);
      leafGrad.addColorStop(1, 'rgba(196, 144, 92, 0.15)');

      ctx.fillStyle = leafGrad;
      ctx.beginPath();
      ctx.moveTo(0, tier.y + 8);
      ctx.bezierCurveTo(
        dir * tier.w * 0.36,
        tier.y + tier.h * 0.65,
        dir * tier.w * 0.92,
        tier.y + tier.h * 0.12,
        dir * tier.w,
        tier.y - tier.h * 0.55
      );
      ctx.bezierCurveTo(
        dir * tier.w * 0.66,
        tier.y - tier.h * 0.85,
        dir * tier.w * 0.25,
        tier.y - tier.h * 0.25,
        0,
        tier.y - 6
      );
      ctx.closePath();
      ctx.fill();
    });
  });

  // Top tulip heart crown
  const heartGrad = ctx.createRadialGradient(0, -72, 4, 0, -68, 42);
  heartGrad.addColorStop(0, 'rgba(255, 246, 232, 0.94)');
  heartGrad.addColorStop(0.68, 'rgba(236, 208, 172, 0.72)');
  heartGrad.addColorStop(1, 'rgba(192, 138, 84, 0.08)');
  ctx.fillStyle = heartGrad;
  ctx.beginPath();
  ctx.moveTo(0, -44);
  ctx.bezierCurveTo(-36, -64, -30, -98, 0, -78);
  ctx.bezierCurveTo(30, -98, 36, -64, 0, -44);
  ctx.fill();

  // Pulled espresso crema center stem line
  const stemGrad = ctx.createLinearGradient(0, -86, 0, 82);
  stemGrad.addColorStop(0, 'rgba(92, 48, 22, 0.45)');
  stemGrad.addColorStop(0.5, 'rgba(116, 62, 28, 0.55)');
  stemGrad.addColorStop(1, 'rgba(64, 30, 12, 0.22)');
  ctx.strokeStyle = stemGrad;
  ctx.lineWidth = 3.2;
  ctx.lineCap = 'round';
  ctx.beginPath();
  ctx.moveTo(0, -80);
  ctx.lineTo(0, 74);
  ctx.stroke();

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
 * Full-grain pebbled saddle leather PBR set with deep organic pebble relief,
 * satin patina roughness variation, and realistic stitched saddle-seam shading.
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
  bCtx.fillStyle = '#6e6e6e';
  bCtx.fillRect(0, 0, size, size);
  rCtx.fillStyle = '#b0b0b0';
  rCtx.fillRect(0, 0, size, size);

  // Subtle organic leather tonal & satin patina mottling
  for (let i = 0; i < 48; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const rad = 36 + rand() * 92;
    const warm = rand() > 0.48;
    const g = aCtx.createRadialGradient(x, y, 2, x, y, rad);
    g.addColorStop(0, warm ? 'rgba(255,238,214,0.045)' : 'rgba(0,0,0,0.09)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    aCtx.fillStyle = g;
    aCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);

    // Subtle satin burnish vs matte patches in roughnessMap
    const rg = rCtx.createRadialGradient(x, y, 4, x, y, rad);
    rg.addColorStop(0, warm ? 'rgba(116,116,116,0.22)' : 'rgba(218,218,218,0.20)');
    rg.addColorStop(1, 'rgba(176,176,176,0)');
    rCtx.fillStyle = rg;
    rCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);
  }

  // Fast seamlessly wrapped 128x128 full-grain pebble tile stamped via createPattern()
  const tileSize = 128;
  const aTile = makeCanvas(tileSize, tileSize);
  const bTile = makeCanvas(tileSize, tileSize);
  const rTile = makeCanvas(tileSize, tileSize);
  const atCtx = aTile.getContext('2d')!;
  const btCtx = bTile.getContext('2d')!;
  const rtCtx = rTile.getContext('2d')!;
  btCtx.fillStyle = '#525252'; // deep pebble valley baseline
  btCtx.fillRect(0, 0, tileSize, tileSize);
  rtCtx.fillStyle = '#d4d4d4'; // matte crevice baseline
  rtCtx.fillRect(0, 0, tileSize, tileSize);

  const drawWrapped = (
    ctx: CanvasRenderingContext2D,
    x: number,
    y: number,
    r: number,
    drawFn: (ox: number, oy: number) => void
  ) => {
    for (let dx = -1; dx <= 1; dx++) {
      for (let dy = -1; dy <= 1; dy++) {
        const ox = x + dx * tileSize;
        const oy = y + dy * tileSize;
        if (ox + r < -2 || ox - r > tileSize + 2 || oy + r < -2 || oy - r > tileSize + 2) continue;
        drawFn(ox, oy);
      }
    }
  };

  for (let i = 0; i < 420; i++) {
    const x = rand() * tileSize;
    const y = rand() * tileSize;
    const rx = 1.6 + rand() * 2.5;
    const ry = rx * (0.72 + rand() * 0.56);
    const rot = rand() * Math.PI;
    const bright = rand() > 0.35;

    // Albedo: dark crevice rim + subtly lit pebble crown
    drawWrapped(atCtx, x, y, rx + 2, (ox, oy) => {
      atCtx.fillStyle = 'rgba(0,0,0,0.12)';
      atCtx.beginPath();
      atCtx.ellipse(ox + 0.5, oy + 0.6, rx + 0.5, ry + 0.5, rot, 0, Math.PI * 2);
      atCtx.fill();

      atCtx.fillStyle = bright ? 'rgba(255,244,228,0.055)' : 'rgba(24,14,8,0.06)';
      atCtx.beginPath();
      atCtx.ellipse(ox, oy, rx * 0.85, ry * 0.85, rot, 0, Math.PI * 2);
      atCtx.fill();
    });

    // Bump: raised domed pebble crowns rising out of matte crevices
    const bv = bright ? 176 + Math.floor(rand() * 32) : 132 + Math.floor(rand() * 26);
    drawWrapped(btCtx, x, y, rx + 1, (ox, oy) => {
      btCtx.fillStyle = `rgb(${bv},${bv},${bv})`;
      btCtx.beginPath();
      btCtx.ellipse(ox, oy, rx * 0.88, ry * 0.88, rot, 0, Math.PI * 2);
      btCtx.fill();
    });

    // Roughness: burnished satin crowns (lower roughness) vs rough crevices
    const rv = bright ? 136 + Math.floor(rand() * 24) : 162 + Math.floor(rand() * 22);
    drawWrapped(rtCtx, x, y, rx + 1, (ox, oy) => {
      rtCtx.fillStyle = `rgb(${rv},${rv},${rv})`;
      rtCtx.beginPath();
      rtCtx.ellipse(ox, oy, rx * 0.86, ry * 0.86, rot, 0, Math.PI * 2);
      rtCtx.fill();
    });
  }

  // Subtle organic hide micro-creases on the tile
  for (let i = 0; i < 18; i++) {
    const sx = rand() * tileSize;
    const sy = rand() * tileSize;
    const ex = sx + (rand() - 0.5) * 34;
    const ey = sy + (rand() - 0.5) * 34;
    atCtx.strokeStyle = 'rgba(0,0,0,0.08)';
    atCtx.lineWidth = 0.9;
    atCtx.beginPath();
    atCtx.moveTo(sx, sy);
    atCtx.lineTo(ex, ey);
    atCtx.stroke();

    btCtx.strokeStyle = 'rgba(38,38,38,0.45)';
    btCtx.lineWidth = 1.1;
    btCtx.beginPath();
    btCtx.moveTo(sx, sy);
    btCtx.lineTo(ex, ey);
    btCtx.stroke();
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
    const inner = size - pad * 2;

    // Raised leather welt lip flanking the debossed stitch channel
    bCtx.strokeStyle = '#b8b8b8';
    bCtx.lineWidth = 8;
    bCtx.strokeRect(pad, pad, inner, inner);

    // Recessed debossed perimeter stitch groove
    bCtx.strokeStyle = '#303030';
    bCtx.lineWidth = 4;
    bCtx.strokeRect(pad, pad, inner, inner);

    aCtx.strokeStyle = 'rgba(0,0,0,0.48)';
    aCtx.lineWidth = 3.5;
    aCtx.strokeRect(pad, pad, inner, inner);

    rCtx.strokeStyle = '#e0e0e0';
    rCtx.lineWidth = 4.5;
    rCtx.strokeRect(pad, pad, inner, inner);

    // Realistic individual saddle stitches: dark awl-hole indentations + warm waxed linen thread highlights
    const pitch = 14;
    const stitchLen = 8.2;
    const drawStitchRun = (x0: number, y0: number, dx: number, dy: number, count: number) => {
      const nx = -dy;
      const ny = dx;
      for (let s = 0; s < count; s++) {
        const sx = x0 + dx * (s * pitch + 3);
        const sy = y0 + dy * (s * pitch + 3);
        const ex = sx + dx * stitchLen + nx * 1.1;
        const ey = sy + dy * stitchLen + ny * 1.1;

        // Dark thread-hole indentations at each stitch entry/exit
        for (const [hx, hy] of [
          [sx, sy],
          [ex, ey],
        ]) {
          aCtx.fillStyle = 'rgba(10, 6, 4, 0.72)';
          aCtx.beginPath();
          aCtx.arc(hx, hy, 1.55, 0, Math.PI * 2);
          aCtx.fill();

          bCtx.fillStyle = '#141414';
          bCtx.beginPath();
          bCtx.arc(hx, hy, 1.8, 0, Math.PI * 2);
          bCtx.fill();
        }

        // Soft cast shadow under raised thread
        aCtx.strokeStyle = 'rgba(12, 7, 4, 0.45)';
        aCtx.lineWidth = 2.6;
        aCtx.lineCap = 'round';
        aCtx.beginPath();
        aCtx.moveTo(sx + 0.7, sy + 0.9);
        aCtx.lineTo(ex + 0.7, ey + 0.9);
        aCtx.stroke();

        // Warm waxed linen thread body
        aCtx.strokeStyle = 'rgba(196, 156, 108, 0.78)';
        aCtx.lineWidth = 2.1;
        aCtx.beginPath();
        aCtx.moveTo(sx, sy);
        aCtx.lineTo(ex, ey);
        aCtx.stroke();

        // Crisp linen specular crown highlight
        aCtx.strokeStyle = 'rgba(244, 222, 186, 0.55)';
        aCtx.lineWidth = 0.85;
        aCtx.beginPath();
        aCtx.moveTo(sx - 0.3, sy - 0.35);
        aCtx.lineTo(ex - 0.3, ey - 0.35);
        aCtx.stroke();

        // Raised thread ridge in bumpMap & fibrous matte response in roughnessMap
        bCtx.strokeStyle = '#dcdcdc';
        bCtx.lineWidth = 2.2;
        bCtx.lineCap = 'round';
        bCtx.beginPath();
        bCtx.moveTo(sx, sy);
        bCtx.lineTo(ex, ey);
        bCtx.stroke();

        rCtx.strokeStyle = '#dcdcdc';
        rCtx.lineWidth = 2.2;
        rCtx.lineCap = 'round';
        rCtx.beginPath();
        rCtx.moveTo(sx, sy);
        rCtx.lineTo(ex, ey);
        rCtx.stroke();
      }
    };

    const count = Math.floor((inner - 6) / pitch);
    drawStitchRun(pad, pad, 1, 0, count);
    drawStitchRun(pad + inner, pad, 0, 1, count);
    drawStitchRun(pad + inner, pad + inner, -1, 0, count);
    drawStitchRun(pad, pad + inner, 0, -1, count);
  }

  return {
    map: configureTexture(albedoC, true, anisotropy, withStitchBorder ? 1 : 2, withStitchBorder ? 1 : 2),
    bumpMap: configureTexture(bumpC, false, anisotropy, withStitchBorder ? 1 : 2, withStitchBorder ? 1 : 2),
    roughnessMap: configureTexture(roughC, false, anisotropy, withStitchBorder ? 1 : 2, withStitchBorder ? 1 : 2),
  };
}

/**
 * Directional fine anisotropic hairline brushed-metal PBR bump + roughness maps
 * for realistic Space-Black aluminum, brushed titanium, and satin brass specular streaks.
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
  rCtx.fillStyle = '#848484';
  rCtx.fillRect(0, 0, size, size);

  // Continuous fine 1px hairline grain modulated by subtle anisotropic sheen bands
  for (let y = 0; y < size; y++) {
    const sheenWave = Math.sin(y * 0.049) * 10 + Math.cos(y * 0.147) * 6;
    const bShade = THREE.MathUtils.clamp(Math.round(124 + (rand() - 0.5) * 34 + sheenWave * 0.45), 88, 168);
    bCtx.fillStyle = `rgb(${bShade},${bShade},${bShade})`;
    bCtx.fillRect(0, y, size, 1);

    const rShade = THREE.MathUtils.clamp(Math.round(122 + (rand() - 0.5) * 42 + sheenWave * 1.15), 76, 178);
    rCtx.fillStyle = `rgb(${rShade},${rShade},${rShade})`;
    rCtx.fillRect(0, y, size, 1);
  }

  // Seamlessly wrapped fine anisotropic hairline grooves & micro-specular streaks
  for (let i = 0; i < 920; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const len = 40 + rand() * 190;
    const isHighlight = rand() > 0.48;

    const bv = isHighlight ? 182 : 82;
    bCtx.strokeStyle = `rgba(${bv},${bv},${bv},${(0.18 + rand() * 0.24).toFixed(3)})`;
    bCtx.lineWidth = 0.55 + rand() * 0.55;
    bCtx.beginPath();
    bCtx.moveTo(x, y);
    bCtx.lineTo(x + len, y);
    if (x + len > size) {
      bCtx.moveTo(0, y);
      bCtx.lineTo(x + len - size, y);
    }
    bCtx.stroke();

    // Matching specular streak in roughnessMap (polished bright streak vs satin micro-groove)
    const rv = isHighlight ? 84 : 168;
    rCtx.strokeStyle = `rgba(${rv},${rv},${rv},${(0.16 + rand() * 0.22).toFixed(3)})`;
    rCtx.lineWidth = 0.65 + rand() * 0.7;
    rCtx.beginPath();
    rCtx.moveTo(x, y);
    rCtx.lineTo(x + len, y);
    if (x + len > size) {
      rCtx.moveTo(0, y);
      rCtx.lineTo(x + len - size, y);
    }
    rCtx.stroke();
  }

  return {
    bumpMap: configureTexture(bumpC, false, anisotropy, 2, 2),
    roughnessMap: configureTexture(roughC, false, anisotropy, 2, 2),
  };
}

/**
 * Realistic indoor botanical Ficus / Monstera leaf PBR with variegated emerald-to-forest
 * tonal depth, crisp primary/secondary/tertiary venation, and waxy cuticle specular variation.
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

  // Rich variegated emerald-to-deep-forest longitudinal gradient
  const grad = aCtx.createLinearGradient(0, size, 0, 0);
  grad.addColorStop(0.0, '#133220');
  grad.addColorStop(0.28, '#1d492f');
  grad.addColorStop(0.65, '#2a633e');
  grad.addColorStop(1.0, '#3a7a4c');
  aCtx.fillStyle = grad;
  aCtx.fillRect(0, 0, size, size);

  // Subtle translucent backlit edge glow near margins
  const marginGlow = aCtx.createRadialGradient(size * 0.5, size * 0.48, size * 0.14, size * 0.5, size * 0.48, size * 0.56);
  marginGlow.addColorStop(0, 'rgba(12, 34, 20, 0.18)');
  marginGlow.addColorStop(0.7, 'rgba(46, 108, 62, 0.04)');
  marginGlow.addColorStop(1, 'rgba(98, 156, 86, 0.18)');
  aCtx.fillStyle = marginGlow;
  aCtx.fillRect(0, 0, size, size);

  bCtx.fillStyle = '#767676';
  bCtx.fillRect(0, 0, size, size);
  // Waxy cuticle base (smooth glossy sheen)
  rCtx.fillStyle = '#686868';
  rCtx.fillRect(0, 0, size, size);

  // Organic chlorophyll mottling & waxy cuticle roughness patches
  for (let i = 0; i < 145; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const rad = 16 + rand() * 58;
    const bright = rand() > 0.48;
    const mg = aCtx.createRadialGradient(x, y, 2, x, y, rad);
    mg.addColorStop(0, bright ? 'rgba(92, 156, 94, 0.15)' : 'rgba(10, 30, 18, 0.22)');
    mg.addColorStop(1, 'rgba(0,0,0,0)');
    aCtx.fillStyle = mg;
    aCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);

    // Waxy specular variation across lamina lobes
    const rg = rCtx.createRadialGradient(x, y, 2, x, y, rad);
    rg.addColorStop(0, bright ? 'rgba(72,72,72,0.28)' : 'rgba(138,138,138,0.24)');
    rg.addColorStop(1, 'rgba(104,104,104,0)');
    rCtx.fillStyle = rg;
    rCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);
  }

  const drawBotanicalVeins = (
    ctx: CanvasRenderingContext2D,
    midColor: string,
    latColor: string,
    tertColor: string,
    midBaseW: number,
    latW: number,
    tertW: number,
    isBump = false
  ) => {
    ctx.lineCap = 'round';

    // Subtle dark crease alongside midrib on albedo for depth
    if (!isBump) {
      ctx.strokeStyle = 'rgba(10, 26, 16, 0.22)';
      ctx.lineWidth = midBaseW + 5;
      ctx.beginPath();
      ctx.moveTo(size * 0.5, size);
      ctx.lineTo(size * 0.5, 22);
      ctx.stroke();
    }

    // Tapered primary midrib vein (drawn in segments from thick petiole to fine tip)
    ctx.strokeStyle = midColor;
    const segs = 12;
    for (let s = 0; s < segs; s++) {
      const t0 = s / segs;
      const t1 = (s + 1) / segs;
      const y0 = size - t0 * (size - 20);
      const y1 = size - t1 * (size - 20);
      ctx.lineWidth = Math.max(1.5, midBaseW * (1 - t0 * 0.78));
      ctx.beginPath();
      ctx.moveTo(size * 0.5, y0);
      ctx.lineTo(size * 0.5, y1);
      ctx.stroke();
    }

    // Branching secondary lateral veins + delicate tertiary veinlets
    for (let i = 1; i <= 10; i++) {
      const t = i / 10.5;
      const y = size - i * 45;
      const reach = 238 - Math.abs(t - 0.45) * 75;
      const curveLift = 64 + i * 2.5;

      [-1, 1].forEach((dir) => {
        const cx1 = size * 0.5 + dir * reach * 0.46;
        const cy1 = y - curveLift * 0.34;
        const ex = size * 0.5 + dir * reach;
        const ey = y - curveLift;

        // Secondary lateral vein
        ctx.strokeStyle = latColor;
        ctx.lineWidth = Math.max(1.2, latW * (1 - t * 0.35));
        ctx.beginPath();
        ctx.moveTo(size * 0.5, y);
        ctx.quadraticCurveTo(cx1, cy1, ex, ey);
        ctx.stroke();

        // Branching tertiary veinlets sprouting off each secondary vein
        ctx.strokeStyle = tertColor;
        ctx.lineWidth = tertW;
        for (let b = 1; b <= 3; b++) {
          const bt = b * 0.25;
          const inv = 1 - bt;
          const bx = inv * inv * (size * 0.5) + 2 * inv * bt * cx1 + bt * bt * ex;
          const by = inv * inv * y + 2 * inv * bt * cy1 + bt * bt * ey;

          // Upward-forking tertiary veinlet
          ctx.beginPath();
          ctx.moveTo(bx, by);
          ctx.quadraticCurveTo(
            bx + dir * 24,
            by - 18,
            bx + dir * 44,
            by - 34
          );
          ctx.stroke();

          // Subtle downward cross-reticulation
          ctx.beginPath();
          ctx.moveTo(bx, by);
          ctx.lineTo(bx + dir * 26, by + 12);
          ctx.stroke();
        }
      });
    }
  };

  drawBotanicalVeins(
    aCtx,
    'rgba(148, 198, 126, 0.72)',
    'rgba(122, 174, 108, 0.46)',
    'rgba(116, 168, 102, 0.22)',
    8.5,
    3.2,
    1.1
  );
  drawBotanicalVeins(bCtx, '#e8e8e8', '#b8b8b8', '#969696', 10, 4.4, 1.5, true);
  drawBotanicalVeins(rCtx, '#c4c4c4', '#a8a8a8', '#8a8a8a', 9, 3.6, 1.4, true);

  return {
    map: configureTexture(albedoC, true, anisotropy, 1, 1),
    bumpMap: configureTexture(bumpC, false, anisotropy, 1, 1),
    roughnessMap: configureTexture(roughC, false, anisotropy, 1, 1),
  };
}

/**
 * Artisan wheel-thrown speckled ceramic stoneware PBR with subtle hand-thrown glaze gradient,
 * micro-iron mineral flecks with warm oxide halos, and delicate potter's wheel rings.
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

  // Hand-thrown reactive stoneware glaze gradient (toasted rim -> creamy oatmeal body -> warm clay foot)
  const glazeGrad = aCtx.createLinearGradient(0, 0, 0, size);
  glazeGrad.addColorStop(0.0, '#cbb79f');   // subtly thinned toasted-clay rim lip
  glazeGrad.addColorStop(0.08, '#e8dfd2');  // creamy glaze shoulder
  glazeGrad.addColorStop(0.55, '#ece5d9');  // lush satin oatmeal glaze body
  glazeGrad.addColorStop(0.86, '#dfd3c0');  // glaze pooling transition
  glazeGrad.addColorStop(1.0, '#c8b49b');   // warm raw stoneware foot
  aCtx.fillStyle = glazeGrad;
  aCtx.fillRect(0, 0, size, size);

  bCtx.fillStyle = '#808080';
  bCtx.fillRect(0, 0, size, size);

  // Subtle kiln-fired glaze pooling mottling
  for (let i = 0; i < 40; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const rad = 28 + rand() * 72;
    const g = aCtx.createRadialGradient(x, y, 2, x, y, rad);
    g.addColorStop(0, rand() > 0.5 ? 'rgba(255,250,242,0.08)' : 'rgba(156,134,108,0.08)');
    g.addColorStop(1, 'rgba(0,0,0,0)');
    aCtx.fillStyle = g;
    aCtx.fillRect(x - rad, y - rad, rad * 2, rad * 2);
  }

  // Delicate hand-thrown ceramic wheel rings (smooth undulating potter's ribs)
  for (let y = 0; y < size; y += 2) {
    const ribWave =
      Math.sin(y * 0.14) * 14 +
      Math.sin(y * 0.37 + 1.1) * 7 +
      (rand() - 0.5) * 6;
    const bv = THREE.MathUtils.clamp(Math.round(128 + ribWave), 92, 168);
    bCtx.fillStyle = `rgb(${bv},${bv},${bv})`;
    bCtx.fillRect(0, y, size, 2);

    // Subtle glaze pooling tint in the wheel-ring troughs
    if (ribWave < -4) {
      aCtx.fillStyle = 'rgba(138, 118, 94, 0.065)';
      aCtx.fillRect(0, y, size, 2);
    } else if (ribWave > 6) {
      aCtx.fillStyle = 'rgba(255, 252, 246, 0.075)';
      aCtx.fillRect(0, y, size, 2);
    }
  }

  // Multi-scale micro-iron mineral flecks with warm rust-oxide glaze halos
  for (let i = 0; i < 820; i++) {
    const x = rand() * size;
    const y = rand() * size;
    const isCoarse = i % 9 === 0;
    const r = isCoarse ? 1.2 + rand() * 1.4 : 0.45 + rand() * 0.95;

    if (isCoarse) {
      // Soft toasted-caramel iron bleed halo into surrounding glaze
      const hg = aCtx.createRadialGradient(x, y, r * 0.4, x, y, r * 3.2);
      hg.addColorStop(0, 'rgba(136, 92, 56, 0.24)');
      hg.addColorStop(1, 'rgba(136, 92, 56, 0)');
      aCtx.fillStyle = hg;
      aCtx.beginPath();
      aCtx.arc(x, y, r * 3.2, 0, Math.PI * 2);
      aCtx.fill();

      // Tiny recessed glaze dimple on coarse iron spots
      bCtx.fillStyle = 'rgba(64, 64, 64, 0.42)';
      bCtx.beginPath();
      bCtx.arc(x, y, r * 0.9, 0, Math.PI * 2);
      bCtx.fill();
    }

    aCtx.fillStyle = `rgba(68, 52, 40, ${(0.18 + rand() * 0.36).toFixed(3)})`;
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

export interface LaptopKeySpec {
  u: number;
  v: number;
  uw: number;
  vh: number;
  label: string;
  sub?: string;
  isTouchId?: boolean;
  isFn?: boolean;
}

/**
 * Authentic 6-Row ANSI Laptop Keyboard Texture Pair (Albedo + Backlit Legend Emissive + Exact Key Layout)
 */
export function createLaptopKeyboardTextures(anisotropy = 4): {
  map: THREE.CanvasTexture;
  emissiveMap: THREE.CanvasTexture;
  keys: LaptopKeySpec[];
} {
  const W = 1024;
  const H = 448;
  const albedoC = makeCanvas(W, H);
  const aCtx = albedoC.getContext('2d')!;
  const emissiveC = makeCanvas(W, H);
  const eCtx = emissiveC.getContext('2d')!;

  // Dark matte keyboard deck backing
  aCtx.fillStyle = '#090b10';
  aCtx.fillRect(0, 0, W, H);
  eCtx.fillStyle = '#000000';
  eCtx.fillRect(0, 0, W, H);

  type RawKey = [label: string, units: number, sub?: string, flags?: { touchId?: boolean; fn?: boolean }];
  const rows: Array<{ hWeight: number; items: RawKey[] }> = [
    {
      hWeight: 0.72,
      items: [
        ['esc', 1.45, undefined, { fn: true }],
        ['F1', 1, undefined, { fn: true }],
        ['F2', 1, undefined, { fn: true }],
        ['F3', 1, undefined, { fn: true }],
        ['F4', 1, undefined, { fn: true }],
        ['F5', 1, undefined, { fn: true }],
        ['F6', 1, undefined, { fn: true }],
        ['F7', 1, undefined, { fn: true }],
        ['F8', 1, undefined, { fn: true }],
        ['F9', 1, undefined, { fn: true }],
        ['F10', 1, undefined, { fn: true }],
        ['F11', 1, undefined, { fn: true }],
        ['F12', 1, undefined, { fn: true }],
        ['', 1.05, undefined, { touchId: true, fn: true }],
      ],
    },
    {
      hWeight: 1,
      items: [
        ['`', 1, '~'],
        ['1', 1, '!'],
        ['2', 1, '@'],
        ['3', 1, '#'],
        ['4', 1, '$'],
        ['5', 1, '%'],
        ['6', 1, '^'],
        ['7', 1, '&'],
        ['8', 1, '*'],
        ['9', 1, '('],
        ['0', 1, ')'],
        ['-', 1, '_'],
        ['=', 1, '+'],
        ['delete', 1.5],
      ],
    },
    {
      hWeight: 1,
      items: [
        ['tab', 1.5],
        ['Q', 1],
        ['W', 1],
        ['E', 1],
        ['R', 1],
        ['T', 1],
        ['Y', 1],
        ['U', 1],
        ['I', 1],
        ['O', 1],
        ['P', 1],
        ['[', 1, '{'],
        [']', 1, '}'],
        ['\\', 1, '|'],
      ],
    },
    {
      hWeight: 1,
      items: [
        ['caps', 1.75],
        ['A', 1],
        ['S', 1],
        ['D', 1],
        ['F', 1],
        ['G', 1],
        ['H', 1],
        ['J', 1],
        ['K', 1],
        ['L', 1],
        [';', 1, ':'],
        ["'", 1, '"'],
        ['return', 1.75],
      ],
    },
    {
      hWeight: 1,
      items: [
        ['shift', 2.25],
        ['Z', 1],
        ['X', 1],
        ['C', 1],
        ['V', 1],
        ['B', 1],
        ['N', 1],
        ['M', 1],
        [',', 1, '<'],
        ['.', 1, '>'],
        ['/', 1, '?'],
        ['shift', 2.25],
      ],
    },
    {
      hWeight: 1.04,
      items: [
        ['fn', 1],
        ['ctrl', 1],
        ['opt', 1],
        ['cmd', 1.25],
        ['', 5.0],
        ['cmd', 1.25],
        ['opt', 1],
        ['◀', 1],
        ['▲▼', 1],
        ['▶', 1],
      ],
    },
  ];

  const padX = 14;
  const padY = 12;
  const gapX = 6;
  const gapY = 7;
  const totalHWeight = rows.reduce((s, r) => s + r.hWeight, 0);
  const usableH = H - padY * 2 - gapY * (rows.length - 1);
  const usableW = W - padX * 2;
  const keys: LaptopKeySpec[] = [];

  let curY = padY;
  for (const row of rows) {
    const rowH = (usableH * row.hWeight) / totalHWeight;
    const totalUnits = row.items.reduce((s, k) => s + k[1], 0);
    const totalGapsW = gapX * (row.items.length - 1);
    const unitW = (usableW - totalGapsW) / totalUnits;

    let curX = padX;
    for (const [label, units, sub, flags] of row.items) {
      const kw = unitW * units;
      const isArrowsStacked = label === '▲▼';

      const drawKeyFace = (x: number, y: number, w: number, h: number, lbl: string, subLbl?: string) => {
        // Subtle perimeter under-key backlight halo
        eCtx.strokeStyle = 'rgba(232, 214, 186, 0.28)';
        eCtx.lineWidth = 2;
        eCtx.beginPath();
        eCtx.roundRect(x - 1, y - 1, w + 2, h + 2, 7);
        eCtx.stroke();

        // Sculpted dark matte PBT keycap surface gradient
        const kg = aCtx.createLinearGradient(x, y, x, y + h);
        kg.addColorStop(0, flags?.fn ? '#222733' : '#1b1f28');
        kg.addColorStop(0.14, flags?.fn ? '#1a1e28' : '#161a22');
        kg.addColorStop(0.88, '#13161e');
        kg.addColorStop(1, '#242936');
        aCtx.fillStyle = kg;
        aCtx.beginPath();
        aCtx.roundRect(x, y, w, h, 6);
        aCtx.fill();

        aCtx.strokeStyle = 'rgba(255,255,255,0.06)';
        aCtx.lineWidth = 1;
        aCtx.stroke();

        if (flags?.touchId) {
          // Brushed titanium Touch ID biometric sensor ring
          const cx = x + w * 0.5;
          const cy = y + h * 0.5;
          const rad = Math.min(w, h) * 0.34;
          aCtx.strokeStyle = '#7e8899';
          aCtx.lineWidth = 2.2;
          aCtx.beginPath();
          aCtx.arc(cx, cy, rad, 0, Math.PI * 2);
          aCtx.stroke();
          aCtx.fillStyle = '#0e1118';
          aCtx.beginPath();
          aCtx.arc(cx, cy, rad - 2, 0, Math.PI * 2);
          aCtx.fill();
          return;
        }

        if (lbl === 'caps') {
          // Subtle green Caps Lock indicator dot in upper-left corner
          aCtx.fillStyle = '#38d37a';
          aCtx.beginPath();
          aCtx.arc(x + 10, y + 10, 2.2, 0, Math.PI * 2);
          aCtx.fill();
          eCtx.fillStyle = '#58ff9a';
          eCtx.beginPath();
          eCtx.arc(x + 10, y + 10, 2.2, 0, Math.PI * 2);
          eCtx.fill();
        }

        if (!lbl) return;

        const isWord = lbl.length > 1 && !lbl.startsWith('F');
        const fontSize = isWord ? 13 : flags?.fn ? 12 : subLbl ? 18 : 21;
        const font = `600 ${fontSize}px system-ui, -apple-system, sans-serif`;

        const drawLegend = (ctx: CanvasRenderingContext2D, color: string, subColor: string) => {
          ctx.textAlign = 'center';
          ctx.textBaseline = 'middle';
          ctx.fillStyle = color;
          ctx.font = font;
          if (subLbl) {
            ctx.fillText(lbl, x + w * 0.5, y + h * 0.65);
            ctx.fillStyle = subColor;
            ctx.font = '500 12px system-ui, sans-serif';
            ctx.fillText(subLbl, x + w * 0.5, y + h * 0.28);
          } else {
            ctx.fillText(lbl, x + w * 0.5, y + h * 0.52);
          }
          // Tactile homing bars on F and J keys
          if (lbl === 'F' || lbl === 'J') {
            ctx.fillRect(x + w * 0.5 - 6, y + h - 8, 12, 1.8);
          }
        };

        drawLegend(aCtx, '#d6dce8', '#909bad');
        drawLegend(eCtx, 'rgba(240, 228, 208, 0.72)', 'rgba(220, 206, 185, 0.45)');
      };

      if (isArrowsStacked) {
        const halfH = (rowH - 4) * 0.5;
        drawKeyFace(curX, curY, kw, halfH, '▲');
        drawKeyFace(curX, curY + halfH + 4, kw, halfH, '▼');
        keys.push({ u: curX / W, v: curY / H, uw: kw / W, vh: halfH / H, label: '▲' });
        keys.push({ u: curX / W, v: (curY + halfH + 4) / H, uw: kw / W, vh: halfH / H, label: '▼' });
      } else {
        drawKeyFace(curX, curY, kw, rowH, label, sub);
        keys.push({
          u: curX / W,
          v: curY / H,
          uw: kw / W,
          vh: rowH / H,
          label,
          sub,
          isTouchId: flags?.touchId,
          isFn: flags?.fn,
        });
      }

      curX += kw + gapX;
    }
    curY += rowH + gapY;
  }

  const map = new THREE.CanvasTexture(albedoC);
  map.colorSpace = THREE.SRGBColorSpace;
  map.anisotropy = anisotropy;

  const emissiveMap = new THREE.CanvasTexture(emissiveC);
  emissiveMap.colorSpace = THREE.SRGBColorSpace;
  emissiveMap.anisotropy = anisotropy;

  return { map, emissiveMap, keys };
}

/**
 * Metallic Hardware & Warranty Foil Stickers for Laptop Palm Rest (Fictional Brand: NovaTech / Valkyrie)
 */
export function createLaptopBadgeTexture(
  kind: 'cpu' | 'npu' | 'warranty',
  anisotropy = 4
): THREE.CanvasTexture {
  const isWide = kind === 'warranty';
  const W = isWide ? 320 : 256;
  const H = isWide ? 144 : 256;
  const c = makeCanvas(W, H);
  const ctx = c.getContext('2d')!;

  ctx.clearRect(0, 0, W, H);
  const pad = 6;
  const rw = W - pad * 2;
  const rh = H - pad * 2;

  if (kind === 'cpu') {
    // Deep sapphire-metallic processor foil badge (VALKYRIE CORE X9)
    const g = ctx.createLinearGradient(0, 0, W, H);
    g.addColorStop(0, '#17386d');
    g.addColorStop(0.45, '#0e2447');
    g.addColorStop(0.75, '#1e4b8f');
    g.addColorStop(1, '#0c1b36');
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.roundRect(pad, pad, rw, rh, 18);
    ctx.fill();

    // Subtle brushed silver metallic sheen diagonal
    const sheen = ctx.createLinearGradient(0, 0, W, H * 0.7);
    sheen.addColorStop(0, 'rgba(255,255,255,0.22)');
    sheen.addColorStop(0.32, 'rgba(255,255,255,0.03)');
    sheen.addColorStop(0.55, 'rgba(130,190,255,0.16)');
    sheen.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = sheen;
    ctx.fill();

    ctx.strokeStyle = 'rgba(186, 214, 255, 0.55)';
    ctx.lineWidth = 4;
    ctx.stroke();

    // Accent cyan corner slash
    ctx.fillStyle = '#56b4ff';
    ctx.fillRect(26, 26, 54, 7);

    ctx.fillStyle = '#c9defa';
    ctx.font = '700 26px system-ui, sans-serif';
    ctx.fillText('VALKYRIE', 26, 74);

    ctx.fillStyle = '#ffffff';
    ctx.font = '800 58px system-ui, sans-serif';
    ctx.fillText('CORE', 24, 146);

    ctx.fillStyle = '#7ac5ff';
    ctx.font = '800 54px ui-monospace, monospace';
    ctx.fillText('X9', 26, 206);

    ctx.fillStyle = 'rgba(210, 228, 255, 0.78)';
    ctx.font = '600 19px ui-monospace, monospace';
    ctx.fillText('PRO', 112, 204);
  } else if (kind === 'npu') {
    // Gunmetal & warm gold neural accelerator badge (AETHER NPU AI)
    const g = ctx.createLinearGradient(0, 0, W, H);
    g.addColorStop(0, '#2a2e38');
    g.addColorStop(0.5, '#171a22');
    g.addColorStop(1, '#26211a');
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.roundRect(pad, pad, rw, rh, 18);
    ctx.fill();

    ctx.strokeStyle = 'rgba(222, 174, 96, 0.65)';
    ctx.lineWidth = 4;
    ctx.stroke();

    ctx.fillStyle = '#e5b25d';
    ctx.fillRect(26, 26, 56, 7);

    ctx.fillStyle = '#e5b25d';
    ctx.font = '700 25px system-ui, sans-serif';
    ctx.fillText('AETHER', 26, 74);

    ctx.fillStyle = '#f3f4f6';
    ctx.font = '800 56px system-ui, sans-serif';
    ctx.fillText('NPU', 26, 144);

    ctx.fillStyle = '#c8cfd9';
    ctx.font = '600 22px ui-monospace, monospace';
    ctx.fillText('LOCAL AI', 26, 196);
    ctx.fillStyle = 'rgba(229, 178, 93, 0.8)';
    ctx.font = '600 17px ui-monospace, monospace';
    ctx.fillText('80 TOPS', 26, 226);
  } else {
    // Sleek silver-graphite Warranty & Quality Assurance Hologram Seal (NOVATECH LABS)
    const g = ctx.createLinearGradient(0, 0, W, H);
    g.addColorStop(0, '#323845');
    g.addColorStop(0.35, '#20242d');
    g.addColorStop(0.68, '#3a3730');
    g.addColorStop(1, '#1c2028');
    ctx.fillStyle = g;
    ctx.beginPath();
    ctx.roundRect(pad, pad, rw, rh, 12);
    ctx.fill();

    ctx.strokeStyle = 'rgba(216, 184, 128, 0.5)';
    ctx.lineWidth = 3;
    ctx.stroke();

    // Left holographic verification shield emblem
    ctx.fillStyle = 'rgba(230, 184, 98, 0.16)';
    ctx.beginPath();
    ctx.arc(46, H / 2, 26, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = '#dfb15b';
    ctx.lineWidth = 3;
    ctx.stroke();
    ctx.fillStyle = '#f0c674';
    ctx.font = '800 22px system-ui, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText('✓', 46, H / 2 + 1);

    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = '#e8ecf2';
    ctx.font = '700 22px system-ui, sans-serif';
    ctx.fillText('NOVATECH CARE', 86, 48);

    ctx.fillStyle = '#d8ae62';
    ctx.font = '600 16px ui-monospace, monospace';
    ctx.fillText('3Y WARRANTY · QC OK', 86, 76);

    // Subtle micro barcode stripes along bottom
    ctx.fillStyle = 'rgba(210, 218, 232, 0.55)';
    let bx = 86;
    const widths = [3, 2, 5, 2, 3, 4, 2, 2, 6, 2, 3, 2, 5, 2, 4, 2, 3, 5, 2, 3, 2, 4];
    widths.forEach((bw, idx) => {
      if (idx % 2 === 0) ctx.fillRect(bx, 94, bw * 1.4, 24);
      bx += bw * 2.2;
    });
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Understated Lower-Bezel Metallic Wordmark for Laptop Screen Chin
 */
export function createLaptopBrandChinTexture(anisotropy = 4): THREE.CanvasTexture {
  const c = makeCanvas(512, 64);
  const ctx = c.getContext('2d')!;
  ctx.clearRect(0, 0, 512, 64);
  ctx.fillStyle = 'rgba(186, 196, 214, 0.72)';
  ctx.font = '600 22px system-ui, -apple-system, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText('N O V A B O O K   P R O', 256, 33);
  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

/**
 * Subtle Matte Silkscreen Monogram for Wireless Earbuds Case Lid
 */
export function createEarbudsLidTexture(anisotropy = 4): THREE.CanvasTexture {
  const c = makeCanvas(256, 256);
  const ctx = c.getContext('2d')!;
  ctx.clearRect(0, 0, 256, 256);

  // Subtle concentric ring emblem + AURA wordmark
  ctx.strokeStyle = 'rgba(196, 204, 218, 0.34)';
  ctx.lineWidth = 4;
  ctx.beginPath();
  ctx.arc(128, 108, 26, 0, Math.PI * 2);
  ctx.stroke();

  ctx.fillStyle = 'rgba(212, 168, 92, 0.42)';
  ctx.beginPath();
  ctx.arc(128, 108, 7, 0, Math.PI * 2);
  ctx.fill();

  ctx.fillStyle = 'rgba(196, 204, 218, 0.38)';
  ctx.font = '600 20px system-ui, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText('A U R A', 128, 164);

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;
  return tex;
}

export function createBrickFrameTexture(anisotropy = 4): {
  map: THREE.CanvasTexture;
  emissiveMap: THREE.CanvasTexture;
  glowMap: THREE.CanvasTexture;
} {
  const c = document.createElement('canvas');
  c.width = 512;
  c.height = 672;
  const ctx = c.getContext('2d')!;

  // Subtle dim white-grey glowing mortar mask between orange Tetris bricks (never blows out into bloom).
  const em = document.createElement('canvas');
  em.width = 512;
  em.height = 672;
  const emCtx = em.getContext('2d')!;

  // Clean white mortar base (visible with zero glow at rest) + pure white emissive mask
  // so only the gaps between terracotta Tetris blocks light up brightly at pulse peak.
  ctx.fillStyle = '#eceff4';
  ctx.fillRect(0, 0, c.width, c.height);
  emCtx.fillStyle = '#ffffff';
  emCtx.fillRect(0, 0, em.width, em.height);

  const cell = 32;
  const cols = 16;
  const rows = 21;
  const tones = ['#a8412d', '#bf5138', '#8d3322', '#c96844', '#9e4630', '#7e3a2c', '#b64a31'];

  const grid: number[][] = Array.from({ length: rows }, () => Array(cols).fill(-1));
  // Rich varied Tetris/polyomino set (every shape includes [0, 0] so no cell like the top-left corner is ever skipped!)
  const shapes: Array<Array<[number, number]>> = [
    [[0, 0], [1, 0], [2, 0], [1, 1]],                   // T down
    [[0, 0], [-1, 1], [0, 1], [1, 1]],                  // T up
    [[0, 0], [1, 0], [2, 0], [2, 1]],                   // J
    [[0, 0], [1, 0], [2, 0], [0, 1]],                   // L
    [[0, 0], [0, 1], [0, 2], [1, 2]],                   // L tall
    [[0, 0], [0, 1], [0, 2], [-1, 2]],                  // J tall
    [[0, 0], [1, 0], [1, 1], [2, 1]],                   // Z
    [[0, 0], [1, 0], [-1, 1], [0, 1]],                  // S
    [[0, 0], [0, 1], [1, 1], [1, 2]],                   // S vertical
    [[0, 0], [1, 0], [0, 1], [1, 1]],                   // O 2x2
    [[0, 0], [1, 0], [2, 0], [3, 0]],                   // I-4 horiz
    [[0, 0], [0, 1], [0, 2], [0, 3]],                   // I-4 vert
    [[0, 0], [1, 0], [2, 0]],                           // I-3 horiz
    [[0, 0], [0, 1], [0, 2]],                           // I-3 vert
    [[0, 0], [1, 0], [0, 1]],                           // L-3
    [[0, 0], [1, 0], [1, 1]],                           // L-3 rot
    [[0, 0], [-1, 1], [0, 1], [1, 1], [0, 2]],          // + cross pentomino
    [[0, 0], [2, 0], [0, 1], [1, 1], [2, 1]],           // U pentomino
    [[0, 0], [1, 0]],                                   // 2x1 domino
    [[0, 0], [0, 1]],                                   // 1x2 domino
    [[0, 0]],                                           // 1x1 monomino
  ];

  // Deterministic PRNG + Fisher-Yates shuffle so neighboring blocks never form repeating stripes
  const rand = mulberry32(20261229);
  const pieceTone: number[] = [];
  const shuffledIdx = shapes.map((_, i) => i);
  const shuffle = (arr: number[]) => {
    for (let i = arr.length - 1; i > 0; i--) {
      const j = Math.floor(rand() * (i + 1));
      const tmp = arr[i];
      arr[i] = arr[j];
      arr[j] = tmp;
    }
  };
  let pieceId = 0;
  for (let r = 0; r < rows; r++) {
    for (let col = 0; col < cols; col++) {
      if (grid[r][col] !== -1) continue;
      shuffle(shuffledIdx);
      let placed = false;
      for (let sOff = 0; sOff < shuffledIdx.length; sOff++) {
        const shape = shapes[shuffledIdx[sOff]];
        const fits = shape.every(([dx, dy]) => {
          const nx = col + dx;
          const ny = r + dy;
          return nx >= 0 && nx < cols && ny >= 0 && ny < rows && grid[ny][nx] === -1;
        });
        if (fits) {
          // Pick a tone different from immediate neighbors when possible
          const used = new Set<number>();
          shape.forEach(([dx, dy]) => {
            const nx = col + dx;
            const ny = r + dy;
            if (ny > 0 && grid[ny - 1][nx] !== -1) used.add(pieceTone[grid[ny - 1][nx]]);
            if (nx > 0 && grid[ny][nx - 1] !== -1) used.add(pieceTone[grid[ny][nx - 1]]);
          });
          let chosenTone = Math.floor(rand() * tones.length);
          for (let tries = 0; tries < 6 && used.has(chosenTone); tries++) {
            chosenTone = (chosenTone + 1) % tones.length;
          }
          shape.forEach(([dx, dy]) => {
            grid[r + dy][col + dx] = pieceId;
          });
          pieceTone[pieceId] = chosenTone;
          pieceId++;
          placed = true;
          break;
        }
      }
      if (!placed) {
        grid[r][col] = pieceId;
        pieceTone[pieceId] = Math.floor(rand() * tones.length);
        pieceId++;
      }
    }
  }

  // Split the middle 1x3 bar among the three consecutive vertical bars on the top-left border (col 0, rows 3..5)
  // into a 1x1 square (row 3) + a 1x2 bar (rows 4..5) so it doesn't look like repeating vertical stripes.
  if (grid[3][0] === grid[4][0] && grid[4][0] === grid[5][0]) {
    const splitId = pieceId++;
    const prevTone = pieceTone[grid[3][0]];
    const aboveTone = pieceTone[grid[2][0]];
    grid[3][0] = splitId;
    let newTone = (prevTone + 1) % tones.length;
    if (newTone === aboveTone || newTone === prevTone) {
      newTone = (newTone + 1) % tones.length;
    }
    pieceTone[splitId] = newTone;
  }

  const gap = 3;
  for (let r = 0; r < rows; r++) {
    for (let col = 0; col < cols; col++) {
      const id = grid[r][col];
      const color = tones[pieceTone[id]];
      const x = col * cell;
      const y = r * cell;
      const sameRight = col + 1 < cols && grid[r][col + 1] === id;
      const sameDown = r + 1 < rows && grid[r + 1][col] === id;
      const sameLeft = col - 1 >= 0 && grid[r][col - 1] === id;
      const sameUp = r - 1 >= 0 && grid[r - 1][col] === id;

      const x0 = x + (sameLeft ? 0 : gap);
      const y0 = y + (sameUp ? 0 : gap);
      const w = cell - (sameLeft ? 0 : gap) - (sameRight ? 0 : gap);
      const h = cell - (sameUp ? 0 : gap) - (sameDown ? 0 : gap);

      ctx.fillStyle = color;
      ctx.fillRect(x0, y0, w, h);
      emCtx.fillStyle = '#000000';
      emCtx.fillRect(x0, y0, w, h);

      ctx.fillStyle = 'rgba(255,255,255,0.16)';
      if (!sameUp) ctx.fillRect(x0, y0, w, 3);
      if (!sameLeft) ctx.fillRect(x0, y0, 3, h);
      ctx.fillStyle = 'rgba(0,0,0,0.24)';
      if (!sameDown) ctx.fillRect(x0, y0 + h - 3, w, 3);
      if (!sameRight) ctx.fillRect(x0 + w - 3, y0, 3, h);
    }
  }

  // Soft pre-blurred halo texture so the white mortar glow fades smoothly with zero UnrealBloomPass cutoff pop.
  const glowCanvas = document.createElement('canvas');
  glowCanvas.width = 256;
  glowCanvas.height = 336;
  const gCtx = glowCanvas.getContext('2d')!;
  gCtx.fillStyle = '#000000';
  gCtx.fillRect(0, 0, glowCanvas.width, glowCanvas.height);
  if ('filter' in gCtx) {
    gCtx.filter = 'blur(4.5px)';
  }
  gCtx.drawImage(em, 0, 0, glowCanvas.width, glowCanvas.height);
  if ('filter' in gCtx) {
    gCtx.filter = 'none';
  }

  const map = new THREE.CanvasTexture(c);
  map.colorSpace = THREE.SRGBColorSpace;
  map.anisotropy = anisotropy;
  const emissiveMap = new THREE.CanvasTexture(em);
  emissiveMap.colorSpace = THREE.SRGBColorSpace;
  emissiveMap.anisotropy = anisotropy;
  const glowMap = new THREE.CanvasTexture(glowCanvas);
  glowMap.colorSpace = THREE.SRGBColorSpace;
  glowMap.wrapS = THREE.ClampToEdgeWrapping;
  glowMap.wrapT = THREE.ClampToEdgeWrapping;
  return { map, emissiveMap, glowMap };
}

const authorPhotoCache = new Map<string, HTMLImageElement>();

function drawAuthorPhotoCover(
  ctx: CanvasRenderingContext2D,
  img: HTMLImageElement,
  px: number,
  py: number,
  pw: number,
  ph: number,
  accentHex: string
): void {
  const natW = img.naturalWidth || img.width;
  const natH = img.naturalHeight || img.height;
  if (!natW || !natH) return;
  const imgRatio = natW / natH;
  const boxRatio = pw / ph;
  let sx = 0;
  let sy = 0;
  let sw = natW;
  let sh = natH;
  if (imgRatio > boxRatio) {
    sw = natH * boxRatio;
    sx = (natW - sw) * 0.5;
  } else {
    sh = natW / boxRatio;
    sy = (natH - sh) * 0.25; // keep headroom for portraits
  }

  ctx.save();
  ctx.beginPath();
  ctx.roundRect(px, py, pw, ph, 28);
  ctx.clip();
  ctx.drawImage(img, sx, sy, sw, sh, px, py, pw, ph);
  ctx.restore();

  ctx.strokeStyle = accentHex;
  ctx.lineWidth = 6;
  ctx.beginPath();
  ctx.roundRect(px, py, pw, ph, 28);
  ctx.stroke();
}

export function createAuthorPlaqueTexture(
  name: string,
  role: string,
  description: string,
  accentHex: string,
  lightTheme = false,
  anisotropy = 4,
  roleStyle: 'solid' | 'brick' | 'rgb' = 'solid',
  email?: string,
  github?: string,
  photoUrl?: string
): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 768;
  c.height = 1020;
  const ctx = c.getContext('2d')!;
  ctx.scale(0.75, 0.75);

  ctx.fillStyle = lightTheme ? '#f4f4f5' : '#12151e';
  ctx.fillRect(0, 0, 1024, 1360);

  const logicalW = 1024;
  const px = 76;
  const py = 66;
  const pw = logicalW - 152;
  const ph = 610;
  const grad = ctx.createLinearGradient(px, py, px + pw, py + ph);
  if (lightTheme) {
    grad.addColorStop(0, '#e4e4e7');
    grad.addColorStop(1, '#d4d4d8');
  } else {
    grad.addColorStop(0, '#1b2130');
    grad.addColorStop(1, '#10141e');
  }
  ctx.fillStyle = grad;
  ctx.beginPath();
  ctx.roundRect(px, py, pw, ph, 28);
  ctx.fill();

  ctx.strokeStyle = accentHex;
  ctx.lineWidth = 6;
  ctx.stroke();

  const cx = logicalW / 2;
  const cy = py + ph * 0.44;
  ctx.fillStyle = lightTheme ? 'rgba(24, 24, 27, 0.22)' : 'rgba(255, 255, 255, 0.14)';
  ctx.beginPath();
  ctx.arc(cx, cy - 56, 86, 0, Math.PI * 2);
  ctx.fill();
  ctx.beginPath();
  ctx.arc(cx, cy + 172, 152, Math.PI, 0, false);
  ctx.fill();

  ctx.fillStyle = lightTheme ? '#18181b' : '#f4f4f5';
  ctx.font = '800 62px system-ui, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'top';
  ctx.fillText(name.toUpperCase(), cx, 732);

  if (roleStyle !== 'rgb') {
    ctx.font = '800 52px ui-monospace, monospace';
    if (roleStyle === 'brick') {
      const bc = document.createElement('canvas');
      bc.width = 64;
      bc.height = 32;
      const bctx = bc.getContext('2d')!;
      bctx.fillStyle = '#73757a';
      bctx.fillRect(0, 0, 64, 32);
      bctx.fillStyle = '#c85a44';
      bctx.fillRect(2, 2, 28, 13);
      bctx.fillRect(34, 2, 28, 13);
      bctx.fillRect(-12, 17, 28, 13);
      bctx.fillRect(20, 17, 28, 13);
      bctx.fillRect(52, 17, 28, 13);
      ctx.fillStyle = ctx.createPattern(bc, 'repeat') ?? '#c85a44';
    } else {
      ctx.fillStyle = accentHex;
    }
    ctx.fillText(role.toUpperCase(), cx, 822);
  }

  ctx.fillStyle = lightTheme ? 'rgba(24,24,27,0.14)' : 'rgba(255,255,255,0.14)';
  ctx.fillRect(120, 906, logicalW - 240, 3);

  ctx.fillStyle = lightTheme ? '#3f3f46' : '#d4d4d8';
  ctx.font = '500 38px system-ui, sans-serif';
  const words = description.split(' ');
  let line = '';
  let lineY = 942;
  const maxWidth = logicalW - 180;
  for (let i = 0; i < words.length; i++) {
    const test = line ? `${line} ${words[i]}` : words[i];
    if (ctx.measureText(test).width > maxWidth && line) {
      ctx.fillText(line, cx, lineY);
      line = words[i];
      lineY += 50;
    } else {
      line = test;
    }
  }
  if (line) ctx.fillText(line, cx, lineY);

  if (email || github) {
    ctx.fillStyle = lightTheme ? 'rgba(24,24,27,0.12)' : 'rgba(255,255,255,0.12)';
    ctx.fillRect(116, 1112, logicalW - 232, 2);

    ctx.font = '700 36px ui-monospace, monospace';
    if (email) {
      ctx.fillStyle = lightTheme ? '#27272a' : '#f4f4f5';
      ctx.fillText(`✉ ${email}`, cx, 1144);
    }
    if (github) {
      ctx.fillStyle = accentHex;
      ctx.fillText(`↗ ${github}`, cx, 1216);
    }
  }

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  tex.anisotropy = anisotropy;

  if (photoUrl) {
    const cached = authorPhotoCache.get(photoUrl);
    if (cached && cached.complete && cached.naturalWidth > 0) {
      drawAuthorPhotoCover(ctx, cached, px, py, pw, ph, accentHex);
      tex.needsUpdate = true;
    } else {
      const img = new Image();
      img.decoding = 'async';
      img.onload = () => {
        authorPhotoCache.set(photoUrl, img);
        drawAuthorPhotoCover(ctx, img, px, py, pw, ph, accentHex);
        tex.needsUpdate = true;
      };
      img.src = photoUrl;
    }
  }

  return tex;
}

export function createRgbRoleMaskTexture(role: string, anisotropy = 4): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 1024;
  c.height = 128;
  const ctx = c.getContext('2d')!;
  ctx.clearRect(0, 0, c.width, c.height);
  ctx.fillStyle = '#ffffff';
  ctx.font = '800 54px ui-monospace, monospace';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText(role.toUpperCase(), c.width / 2, c.height / 2);
  const tex = new THREE.CanvasTexture(c);
  tex.anisotropy = anisotropy;
  return tex;
}

