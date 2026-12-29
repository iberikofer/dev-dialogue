import * as THREE from 'three';
import { RoundedBoxGeometry } from 'three/addons/geometries/RoundedBoxGeometry.js';
import { RectAreaLightUniformsLib } from 'three/addons/lights/RectAreaLightUniformsLib.js';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { ShaderPass } from 'three/addons/postprocessing/ShaderPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

import { STUDIO_INTENTS, StudioIntentId } from './types';
import {
  AVATAR_TILE_RECT,
  createBrushedMetalPbrTextures,
  createContactShadowTexture,
  createAuthorPlaqueTexture,
  createBrickFrameTexture,
  createEarbudsLidTexture,
  createRgbRoleMaskTexture,
  createEspressoCremaTexture,
  createFabricTextures,
  createGithubScreenTexture,
  createLaptopBadgeTexture,
  createLaptopBrandChinTexture,
  createLaptopInstallerTexture,
  createLaptopKeyboardTextures,
  createLeafPbrTextures,
  createLeatherPbrTextures,
  createMonitorHudTexture,
  createNotebookSpreadBank,
  createPageBlockEdgeTexture,
  createPaperBumpTexture,
  createPhoneContactsTexture,
  createPlasterPbrTextures,
  createSoftParticleTexture,
  createSpunCopperTexture,
  createStonewarePbrTextures,
  createTwilightCityTexture,
  createWallPosterTexture,
  createWoodPbrTextures,
} from './textures';

export interface StudioAnchorProjection {
  id: StudioIntentId;
  x: number;
  y: number;
  visible: boolean;
}

export type StudioLoadStage = 'ibl' | 'textures' | 'room' | 'shaders' | 'ready';

export interface StudioSceneCallbacks {
  initialAllLightsOn?: boolean;
  onIntentChange?: (intentId: StudioIntentId) => void;
  onHoverIntentChange?: (intentId: StudioIntentId | null) => void;
  onHoverPosition?: (x: number, y: number) => void;
  onSwitchHoverChange?: (hovered: boolean, allLightsOn: boolean) => void;
  onSwitchProject?: (pos: { x: number; y: number; visible: boolean }) => void;
  onPhoneProject?: (pos: { x: number; y: number; visible: boolean }) => void;
  onPhoneOpenChange?: (open: boolean, arrived: boolean) => void;
  onPhoneFlyFrame?: (
    flyT: number,
    bodyRect: { left: number; top: number; right: number; bottom: number },
    screenRect: { left: number; top: number; width: number; height: number }
  ) => void;
  onPhoneHoverChange?: (hovered: boolean) => void;
  onLightsChange?: (allLightsOn: boolean) => void;
  onAuthorLinkHover?: (link: { label: string; href: string } | null) => void;
  onAuthorFrameFocus?: (index: number | null) => void;
  onAnchorsProject?: (anchors: StudioAnchorProjection[]) => void;
  onLoadProgress?: (percent: number, stage?: StudioLoadStage) => void;
  onReady?: () => void;
}

export interface StudioSceneController {
  focusIntent: (intentId: StudioIntentId) => void;
  setScrollProgress: (progress: number) => void;
  setFaqPage: (pageIndex: number) => void;
  setInstallVersion: (versionTag: string) => void;
  setFeaturePreview: (featureId: string) => void;
  setLocale: (locale: 'uk' | 'en') => void;
  setAllLightsOn: (on: boolean) => void;
  setPhoneOpen: (open: boolean) => void;
  setPhoneHintActive: (active: boolean) => void;
  setPhoneScreenBlack: (black: boolean) => void;
  focusAuthorFrame: (index: number | null) => void;
  setIntroHoverLocked: (locked: boolean) => void;
  onLoaderHidden: () => void;
  dispose: () => void;
}

/**
 * Subtle single-tap linear HDR architectural split-tone, micro-contrast, lens vignette & 8-bit dither
 */
const ArchitecturalGradeShader = {
  uniforms: {
    tDiffuse: { value: null },
    vignetteStrength: { value: 0.24 },
    contrast: { value: 1.045 },
  },
  vertexShader: /* glsl */ `
    varying vec2 vUv;
    void main() {
      vUv = uv;
      gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
    }
  `,
  fragmentShader: /* glsl */ `
    uniform sampler2D tDiffuse;
    uniform float vignetteStrength;
    uniform float contrast;
    varying vec2 vUv;

    void main() {
      vec4 tex = texture2D(tDiffuse, vUv);
      vec3 col = max(tex.rgb, vec3(0.0));

      float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
      float shadowMask = smoothstep(0.32, 0.0, luma);
      float highMask = smoothstep(0.25, 1.15, luma);
      col *= mix(vec3(1.0), vec3(0.955, 0.985, 1.045), shadowMask * 0.55);
      col *= mix(vec3(1.0), vec3(1.03, 1.005, 0.965), highMask * 0.45);

      col = max(vec3(0.0), (col - 0.18) * contrast + 0.18);

      vec2 centered = (vUv - 0.5) * vec2(1.12, 1.0);
      float vig = 1.0 - smoothstep(0.36, 0.92, length(centered)) * vignetteStrength;
      col *= vig;

      float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
      col += (n - 0.5) * (1.0 / 255.0);

      gl_FragColor = vec4(col, tex.a);
    }
  `,
};

/**
 * Custom Twilight-Studio PMREM Environment with multi-layer sky gradient, studio specular strips & practical HDR emitters
 */
function createTwilightReflectionEnv(renderer: THREE.WebGLRenderer): THREE.Texture {
  const pmrem = new THREE.PMREMGenerator(renderer);
  const envScene = new THREE.Scene();
  envScene.background = new THREE.Color(0x090e18);

  const tempTextures: THREE.Texture[] = [];

  const shell = new THREE.Mesh(
    new THREE.BoxGeometry(12, 8, 12),
    new THREE.MeshBasicMaterial({ color: 0x121826, side: THREE.BackSide })
  );
  envScene.add(shell);

  // 1. Multi-layer Twilight Sky Gradient on -X (window side)
  const skyCanvas = document.createElement('canvas');
  skyCanvas.width = 256;
  skyCanvas.height = 128;
  const sCtx = skyCanvas.getContext('2d')!;
  const skyGrad = sCtx.createLinearGradient(0, 0, 0, 128);
  skyGrad.addColorStop(0.0, '#132447');
  skyGrad.addColorStop(0.42, '#3a6ec4');
  skyGrad.addColorStop(0.76, '#6f9ce0');
  skyGrad.addColorStop(0.92, '#b98d84');
  skyGrad.addColorStop(1.0, '#1a2030');
  sCtx.fillStyle = skyGrad;
  sCtx.fillRect(0, 0, 256, 128);

  const skyTex = new THREE.CanvasTexture(skyCanvas);
  skyTex.colorSpace = THREE.SRGBColorSpace;
  tempTextures.push(skyTex);

  const coolWin = new THREE.Mesh(
    new THREE.PlaneGeometry(7.2, 4.4),
    new THREE.MeshBasicMaterial({
      map: skyTex,
      color: new THREE.Color(2.4, 2.8, 3.6),
    })
  );
  coolWin.position.set(-5.85, 1.15, 0.45);
  coolWin.rotation.y = Math.PI / 2;
  envScene.add(coolWin);

  [-1.1, 1.2].forEach((mz) => {
    const mullion = new THREE.Mesh(
      new THREE.PlaneGeometry(0.16, 4.4),
      new THREE.MeshBasicMaterial({ color: 0x0b0f18 })
    );
    mullion.position.set(-5.78, 1.15, mz);
    mullion.rotation.y = Math.PI / 2;
    envScene.add(mullion);
  });

  // 2. Soft Plaster Ceiling Bounce + Recessed Warm Cove & Crisp Studio Specular Strips
  const ceilingBounce = new THREE.Mesh(
    new THREE.PlaneGeometry(11.4, 11.4),
    new THREE.MeshBasicMaterial({ color: 0x1d2332 })
  );
  ceilingBounce.position.set(0, 3.92, 0);
  ceilingBounce.rotation.x = Math.PI / 2;
  envScene.add(ceilingBounce);

  const warmCove = new THREE.Mesh(
    new THREE.PlaneGeometry(8.8, 0.42),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(3.6, 2.25, 1.1) })
  );
  warmCove.position.set(0, 3.86, -4.4);
  warmCove.rotation.x = Math.PI / 2;
  envScene.add(warmCove);

  const coolStrip = new THREE.Mesh(
    new THREE.PlaneGeometry(6.2, 0.24),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.8, 3.6, 5.2) })
  );
  coolStrip.position.set(-4.6, 3.65, 0.2);
  coolStrip.rotation.set(Math.PI / 2.6, Math.PI / 2, 0);
  envScene.add(coolStrip);

  const warmStrip = new THREE.Mesh(
    new THREE.PlaneGeometry(4.4, 0.22),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.4, 1.55, 0.78) })
  );
  warmStrip.position.set(3.2, 3.55, -2.2);
  warmStrip.lookAt(0, 0.4, -1.2);
  envScene.add(warmStrip);

  // 3. Practical Warm Lamp HDR Emitters (controlled velvet catchlights — no specular blowout)
  const addEmitter = (r: number, color: THREE.Color, x: number, y: number, z: number) => {
    const m = new THREE.Mesh(
      new THREE.SphereGeometry(r, 12, 10),
      new THREE.MeshBasicMaterial({ color })
    );
    m.position.set(x, y, z);
    envScene.add(m);
  };
  addEmitter(0.48, new THREE.Color(3.2, 1.95, 0.85), 2.4, 1.6, -2.6);
  addEmitter(0.65, new THREE.Color(2.8, 1.7, 0.72), 4.6, 1.3, -3.4);
  addEmitter(0.6, new THREE.Color(2.5, 1.5, 0.65), -3.8, 2.2, 3.4);

  const biasPanel = new THREE.Mesh(
    new THREE.PlaneGeometry(3.2, 1.2),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.6, 1.45, 0.62) })
  );
  biasPanel.position.set(-0.8, 0.8, -5.8);
  envScene.add(biasPanel);

  // 4. Warm Oiled-Oak Floor Bounce
  const floorBounce = new THREE.Mesh(
    new THREE.PlaneGeometry(11.4, 11.4),
    new THREE.MeshBasicMaterial({ color: 0x3f2c1e })
  );
  floorBounce.position.set(0, -3.9, 0);
  floorBounce.rotation.x = -Math.PI / 2;
  envScene.add(floorBounce);

  const envTex = pmrem.fromScene(envScene, 0.03).texture;
  envScene.traverse((obj) => {
    if (obj instanceof THREE.Mesh) {
      obj.geometry.dispose();
      (obj.material as THREE.Material).dispose();
    }
  });
  tempTextures.forEach((t) => t.dispose());
  pmrem.dispose();
  return envTex;
}

/**
 * Solid curved monitor chassis (front at z=0, gently domed rear shell, closed perimeter rim)
 */
function createCurvedChassisGeometry(
  width: number,
  height: number,
  thickness: number,
  curveRadius: number,
  segs = 32
): THREE.BufferGeometry {
  const hh = height * 0.5;
  const positions: number[] = [];
  const indices: number[] = [];
  const zAt = (x: number) =>
    curveRadius - Math.sqrt(Math.max(0.01, curveRadius * curveRadius - x * x));

  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const x = (u - 0.5) * width;
    const zf = zAt(x);
    const dome = Math.sin(u * Math.PI) * 0.008;
    const zb = zf - thickness - dome;
    positions.push(x, hh, zf, x, -hh, zf, x, -hh, zb, x, hh, zb);
  }
  for (let i = 0; i < segs; i++) {
    const a = i * 4;
    const b = (i + 1) * 4;
    indices.push(a + 0, a + 1, b + 1, a + 0, b + 1, b + 0);
    indices.push(a + 1, a + 2, b + 2, a + 1, b + 2, b + 1);
    indices.push(a + 2, a + 3, b + 3, a + 2, b + 3, b + 2);
    indices.push(a + 3, a + 0, b + 0, a + 3, b + 0, b + 3);
  }
  const r = segs * 4;
  indices.push(0, 3, 2, 0, 2, 1, r + 0, r + 1, r + 2, r + 0, r + 2, r + 3);

  const geo = new THREE.BufferGeometry();
  geo.setAttribute('position', new THREE.Float32BufferAttribute(positions, 3));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * Sinusoidally fluted vertical-ribbed glass cylinder with smooth rolled lip transition
 */
function createFlutedGlassGeometry(
  rTop: number,
  rBot: number,
  height: number,
  flutes = 20,
  radialSegs = 80,
  heightSegs = 8
): THREE.CylinderGeometry {
  const geo = new THREE.CylinderGeometry(rTop, rBot, height, radialSegs, heightSegs, true);
  const pos = geo.attributes.position;
  for (let i = 0; i < pos.count; i++) {
    const x = pos.getX(i);
    const y = pos.getY(i);
    const z = pos.getZ(i);
    const r = Math.hypot(x, z);
    if (r < 0.0001) continue;
    const ny = (y + height * 0.5) / height;
    const fade = Math.sin(THREE.MathUtils.clamp(ny, 0, 1) * Math.PI);
    const angle = Math.atan2(z, x);
    const rib = Math.sin(angle * flutes) * 0.0014 * Math.pow(fade, 0.35);
    const scale = (r + rib) / r;
    pos.setX(i, x * scale);
    pos.setZ(i, z * scale);
  }
  pos.needsUpdate = true;
  geo.computeVertexNormals();
  return geo;
}

/**
 * Single curved resting half-page (left spans [-halfW..0], right spans [0..+halfW])
 */
function createRestingHalfPageGeometry(
  halfW: number,
  depth: number,
  side: 'left' | 'right'
): THREE.PlaneGeometry {
  const geo = new THREE.PlaneGeometry(halfW, depth, 18, 6);
  geo.rotateX(-Math.PI / 2);
  const pos = geo.attributes.position;
  for (let i = 0; i < pos.count; i++) {
    const rawX = pos.getX(i); // [-halfW/2 .. +halfW/2]
    const x = side === 'right' ? rawX + halfW * 0.5 : rawX - halfW * 0.5;
    const norm = Math.abs(x) / halfW; // 0 at spine, 1 at outer page edge
    const arch = Math.sin(norm * Math.PI) * 0.015 + norm * 0.004;
    pos.setX(i, x);
    pos.setY(i, arch);
  }
  pos.needsUpdate = true;
  geo.computeVertexNormals();
  return geo;
}

/**
 * Dynamic 2D-curling 3D turning sheet pivoted at spine (x=0) with 24x10 mesh for realistic corner-peel physics
 */
function createTurningSheetGeometry(halfW: number, depth: number, flipUvX: boolean): THREE.PlaneGeometry {
  const geo = new THREE.PlaneGeometry(halfW, depth, 24, 10);
  geo.rotateX(-Math.PI / 2);
  const uv = geo.attributes.uv;
  if (flipUvX) {
    for (let i = 0; i < uv.count; i++) {
      uv.setX(i, 1 - uv.getX(i));
    }
    uv.needsUpdate = true;
  }
  return geo;
}

function deformTurningSheet(
  geo: THREE.PlaneGeometry,
  halfW: number,
  depth: number,
  t: number,
  yOffset = 0
): void {
  const pos = geo.attributes.position;
  const segX = 24;
  const sinT = Math.sin(t * Math.PI);
  for (let i = 0; i < pos.count; i++) {
    const col = i % (segX + 1);
    const s = col / segX; // 0 at spine, 1 at outer page edge
    const z = pos.getZ(i);
    const vBottom = THREE.MathUtils.clamp((z / (depth * 0.5) + 1) * 0.5, 0, 1); // 0=top edge, 1=bottom-outer corner

    // Bottom-outer corner leads the lift first like a real finger peeling a heavy archival page!
    const localT = THREE.MathUtils.clamp(t + (vBottom - 0.35) * 0.16 * sinT * s, 0, 1);
    const baseAngle = localT * Math.PI;
    const curlAmount = Math.sin(baseAngle) * (0.48 + vBottom * 0.14);
    const localAngle = Math.max(0, Math.min(Math.PI, baseAngle - curlAmount * s * s));

    const r = s * halfW;
    const arch = Math.sin(s * Math.PI) * 0.017 * (1 - Math.sin(baseAngle) * 0.52);
    const cornerFlutter = Math.sin(baseAngle) * s * s * vBottom * 0.006;
    const x = Math.cos(localAngle) * r;
    const y = Math.sin(localAngle) * r + arch + cornerFlutter + 0.0028 + yOffset;
    pos.setX(i, x);
    pos.setY(i, y);
  }
  pos.needsUpdate = true;
  geo.computeVertexNormals();
}

/**
 * Curved panel facing +Z with intact 0..1 UVs (no mirrored text or inverted normals)
 */
function createCurvedPanelGeometry(
  width: number,
  height: number,
  curveRadius: number,
  segments = 32
): THREE.PlaneGeometry {
  const geo = new THREE.PlaneGeometry(width, height, segments, 1);
  const pos = geo.attributes.position;
  for (let i = 0; i < pos.count; i++) {
    const x = pos.getX(i);
    const zCurve = curveRadius - Math.sqrt(Math.max(0.01, curveRadius * curveRadius - x * x));
    pos.setZ(i, zCurve);
  }
  pos.needsUpdate = true;
  geo.computeVertexNormals();
  return geo;
}

/**
 * Curved sub-rectangle aligned precisely to normalized (u, v) bounds on the curved ultrawide monitor
 */
function createCurvedSubPanelGeometry(
  fullWidth: number,
  fullHeight: number,
  curveRadius: number,
  uMin: number,
  uMax: number,
  vMin: number,
  vMax: number,
  segments = 24
): THREE.PlaneGeometry {
  const geo = new THREE.PlaneGeometry(1, 1, segments, 1);
  const pos = geo.attributes.position;
  const uv = geo.attributes.uv;
  for (let i = 0; i < pos.count; i++) {
    const s = uv.getX(i);
    const t = uv.getY(i);
    const u = uMin + s * (uMax - uMin);
    const v = vMin + t * (vMax - vMin);
    const x = (u - 0.5) * fullWidth;
    const y = (v - 0.5) * fullHeight;
    const zCurve = curveRadius - Math.sqrt(Math.max(0.01, curveRadius * curveRadius - x * x));
    pos.setXYZ(i, x, y, zCurve);
  }
  pos.needsUpdate = true;
  geo.computeVertexNormals();
  return geo;
}

/**
 * Coiled aviator keyboard cable curve across the desk pad
 */
function createCoiledCableCurve(): THREE.CatmullRomCurve3 {
  const pts: THREE.Vector3[] = [];
  pts.push(new THREE.Vector3(-0.08, 0.774, 0.13));
  pts.push(new THREE.Vector3(-0.08, 0.764, 0.055));
  pts.push(new THREE.Vector3(-0.04, 0.764, 0.03));

  // Tight horizontal coil segment
  const turns = 14;
  const coilSteps = turns * 8;
  for (let i = 0; i <= coilSteps; i++) {
    const t = i / coilSteps;
    const angle = t * turns * Math.PI * 2;
    const x = -0.02 + t * 0.19;
    const y = 0.766 + Math.sin(angle) * 0.0085;
    const z = 0.03 + Math.cos(angle) * 0.0085;
    pts.push(new THREE.Vector3(x, y, z));
  }
  pts.push(new THREE.Vector3(0.21, 0.764, 0.01));
  pts.push(new THREE.Vector3(0.23, 0.76, -0.18));
  pts.push(new THREE.Vector3(0.22, 0.752, -0.4));
  return new THREE.CatmullRomCurve3(pts);
}

/**
 * Folded sheer linen curtain plane
 */
function createCurtainGeometry(width: number, height: number): THREE.PlaneGeometry {
  const geo = new THREE.PlaneGeometry(width, height, 28, 12);
  const pos = geo.attributes.position;
  for (let i = 0; i < pos.count; i++) {
    const x = pos.getX(i);
    const y = pos.getY(i);
    const fold = Math.sin(x * 26) * 0.042 * (0.75 + 0.25 * (1 - (y + height * 0.5) / height));
    pos.setZ(i, fold);
  }
  pos.needsUpdate = true;
  geo.computeVertexNormals();
  return geo;
}

/**
 * Organic sculpted curved tropical leaf mesh with normalized [0..1] UVs for midrib & lateral veins
 */
function createLeafGeometry(length: number, width: number): THREE.ShapeGeometry {
  const shape = new THREE.Shape();
  shape.moveTo(0, 0);
  shape.bezierCurveTo(width * 0.65, length * 0.22, width * 0.72, length * 0.7, 0, length);
  shape.bezierCurveTo(-width * 0.72, length * 0.7, -width * 0.65, length * 0.22, 0, 0);

  const geo = new THREE.ShapeGeometry(shape, 12);
  const pos = geo.attributes.position;
  const uv = geo.attributes.uv;
  const maxHalfW = Math.max(0.001, width * 0.56);
  for (let i = 0; i < pos.count; i++) {
    const x = pos.getX(i);
    const y = pos.getY(i);
    const t = y / length;
    const droop = -t * t * length * 0.28;
    const cup = Math.abs(x) * 0.24;
    pos.setZ(i, droop + cup);
    // Normalize UVs cleanly so leaf midrib aligns along u=0.5 and runs base->tip
    uv.setXY(i, THREE.MathUtils.clamp(0.5 + x / (maxHalfW * 2), 0, 1), THREE.MathUtils.clamp(t, 0, 1));
  }
  pos.needsUpdate = true;
  uv.needsUpdate = true;
  geo.computeVertexNormals();
  return geo;
}

export function mountApartmentStudio(
  canvas: HTMLCanvasElement,
  callbacks: StudioSceneCallbacks = {}
): StudioSceneController {
  const bootStartMs = performance.now();
  RectAreaLightUniformsLib.init();

  const reducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  const isCompactViewport = () => window.innerWidth <= 900;
  const compactInit = isCompactViewport();
  const renderer = new THREE.WebGLRenderer({
    canvas,
    antialias: true,
    powerPreference: 'high-performance',
  });
  const dpr = Math.min(window.devicePixelRatio, compactInit ? 1.0 : 1.2);
  renderer.setPixelRatio(dpr);
  renderer.setSize(window.innerWidth, window.innerHeight);
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.04;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFShadowMap;

  const maxAniso = Math.min(renderer.capabilities.getMaxAnisotropy(), compactInit ? 4 : 8);

  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x090d14);
  scene.fog = new THREE.FogExp2(0x0a0f18, 0.026);

  // ---------------------------------------------------------------------------
  // Startup State (poster & MP4 video load lazily AFTER loader disappears)
  // ---------------------------------------------------------------------------
  let disposed = false;
  let sceneBuilt = false;
  let loaderHidden = false;
  let posterRequested = false;
  let posterLoaded = false;
  let posterFade = 0;
  let posterTex: THREE.Texture | null = null;
  let videoEl: HTMLVideoElement | null = null;
  let videoTex: THREE.VideoTexture | null = null;
  let videoFrameReady = false;
  let videoFade = 0;
  let videoPlayingRequested = false;
  let videoPrewarmTimer = 0;

  const camera = new THREE.PerspectiveCamera(
    compactInit ? STUDIO_INTENTS[0].mobileFov : STUDIO_INTENTS[0].fov,
    window.innerWidth / Math.max(1, window.innerHeight),
    0.08,
    55
  );

  // 4x MSAA HalfFloat EffectComposer (desktop) with half-res UnrealBloomPass for smooth edges + 60fps
  const composerTarget = new THREE.WebGLRenderTarget(window.innerWidth, window.innerHeight, {
    type: THREE.HalfFloatType,
    samples: compactInit ? 0 : 4,
  });
  const composer = new EffectComposer(renderer, composerTarget);
  composer.setPixelRatio(dpr);
  composer.setSize(window.innerWidth, window.innerHeight);

  const renderPass = new RenderPass(scene, camera);
  const bloomPass = new UnrealBloomPass(
    new THREE.Vector2(
      Math.max(1, Math.floor(window.innerWidth * 0.5)),
      Math.max(1, Math.floor(window.innerHeight * 0.5))
    ),
    0.11,
    0.42,
    1.42
  );
  const gradePass = new ShaderPass(ArchitecturalGradeShader);
  const outputPass = new OutputPass();
  composer.addPass(renderPass);
  composer.addPass(bloomPass);
  composer.addPass(gradePass);
  composer.addPass(outputPass);

  // Track disposable GPU resources
  const disposableTextures: THREE.Texture[] = [];
  const trackTex = <T extends THREE.Texture>(t: T): T => {
    disposableTextures.push(t);
    return t;
  };

  const yieldToMain = () =>
    new Promise<void>((resolve) => {
      window.setTimeout(() => {
        window.requestAnimationFrame(() => resolve());
      }, 0);
    });
  const reportProgress = (percent: number, stage: StudioLoadStage) => {
    if (!disposed) {
      callbacks.onLoadProgress?.(percent, stage);
    }
  };
  const cleanupFns: Array<() => void> = [];
  let liveController: Omit<StudioSceneController, 'dispose'> | null = null;
  let queuedIntent: StudioIntentId | null = null;
  let queuedScroll: number | null = null;
  let queuedFaq: number | null = null;
  let queuedInstall: string | null = null;
  let queuedFeature: string | null = null;
  let queuedLocale: 'uk' | 'en' | null = null;
  let queuedLights: boolean | null = null;
  let queuedPhoneOpen: boolean | null = null;
  let queuedPhoneHint: boolean | null = null;
  let phoneOpen = false;
  let phoneFlyT = 0;
  let phoneArrived = false;
  let phoneHintActive = false;
  let phoneScreenBlack = false;
  let candleGlowT = 0;
  let phoneHovered = false;
  let focusedAuthorIndex: number | null = null;
  let hoveredAuthorIndex: number | null = null;
  let frameHovered = false;
  let introHoverLocked = false;
  const phoneRestWorldPos = new THREE.Vector3();
  const phoneRestWorldQuat = new THREE.Quaternion();
  const phoneCamForward = new THREE.Vector3();
  const phoneTargetWorldPos = new THREE.Vector3();
  const phoneCornerA = new THREE.Vector3();
  const phoneCornerB = new THREE.Vector3();
  let lastFlyReported = 0;

  (async function initScene() {
    reportProgress(16, 'ibl');
    await yieldToMain();
    if (disposed) return;

    // Custom Warm-Twilight Architectural IBL for richer wood, brass, aluminum & ceramic reflections
    const envTex = trackTex(createTwilightReflectionEnv(renderer));
    scene.environment = envTex;
    scene.environmentIntensity = 0.48;
    reportProgress(22, 'textures');

    await yieldToMain();
    if (disposed) return;

    // ---------------------------------------------------------------------------
    // PBR Materials Library
    // ---------------------------------------------------------------------------
  // Small placeholder resolution since real photographic .webp maps replace these right after startup
  const woodRes = 256;
  const floorPbr = createWoodPbrTextures(
    {
      baseColors: ['#70533b', '#664a34', '#785a40', '#5e432e', '#6c4f38'],
      grainColor: '#2d1c11',
      planks: 12,
      repeatX: 2.8,
      repeatY: 2.8,
      baseRoughness: 0.56,
      size: woodRes,
    },
    maxAniso
  );
  trackTex(floorPbr.map);
  trackTex(floorPbr.bumpMap);
  trackTex(floorPbr.roughnessMap);
  reportProgress(26, 'textures');
  await yieldToMain();
  if (disposed) return;

  const walnutPbr = createWoodPbrTextures(
    {
      baseColors: ['#4a3425', '#422d1f', '#513929', '#3e2a1d'],
      grainColor: '#1f120a',
      planks: 6,
      repeatX: 1.5,
      repeatY: 1,
      baseRoughness: 0.42,
      size: woodRes,
    },
    maxAniso
  );
  trackTex(walnutPbr.map);
  trackTex(walnutPbr.bumpMap);
  trackTex(walnutPbr.roughnessMap);
  reportProgress(30, 'textures');
  await yieldToMain();
  if (disposed) return;

  const oakPbr = createWoodPbrTextures(
    {
      baseColors: ['#8c6c4d', '#826345', '#957554'],
      grainColor: '#4c3623',
      planks: 6,
      repeatX: 1.4,
      repeatY: 1,
      baseRoughness: 0.5,
      size: woodRes,
    },
    maxAniso
  );
  trackTex(oakPbr.map);
  trackTex(oakPbr.bumpMap);
  trackTex(oakPbr.roughnessMap);
  reportProgress(34, 'textures');
  await yieldToMain();
  if (disposed) return;

  const plasterPbr = createPlasterPbrTextures('#242934', maxAniso);
  trackTex(plasterPbr.map);
  trackTex(plasterPbr.bumpMap);
  trackTex(plasterPbr.roughnessMap);
  reportProgress(38, 'textures');
  await yieldToMain();
  if (disposed) return;

  const rugTex = createFabricTextures('#2b313d', '#f2b458', maxAniso, true);
  trackTex(rugTex.map);
  trackTex(rugTex.bumpMap);
  reportProgress(41, 'textures');
  await yieldToMain();
  if (disposed) return;

  const boucleTex = createFabricTextures('#334e45', '#d9a452', maxAniso, false);
  trackTex(boucleTex.map);
  trackTex(boucleTex.bumpMap);
  reportProgress(44, 'textures');
  await yieldToMain();
  if (disposed) return;

  const chairFabricTex = createFabricTextures('#273040', '#60a5fa', maxAniso, false);
  trackTex(chairFabricTex.map);
  trackTex(chairFabricTex.bumpMap);
  reportProgress(48, 'room');
  await yieldToMain();
  if (disposed) return;

  const contactShadowTex = trackTex(createContactShadowTexture());
  const matContactShadow = new THREE.MeshBasicMaterial({
    map: contactShadowTex,
    transparent: true,
    opacity: 0.65,
    depthWrite: false,
  });

  const matFloor = new THREE.MeshStandardMaterial({
    color: 0xb69574,
    map: floorPbr.map,
    bumpMap: floorPbr.bumpMap,
    bumpScale: 0.014,
    roughnessMap: floorPbr.roughnessMap,
    roughness: 0.9,
    metalness: 0.04,
  });

  const matWall = new THREE.MeshStandardMaterial({
    map: plasterPbr.map,
    bumpMap: plasterPbr.bumpMap,
    bumpScale: 0.01,
    roughnessMap: plasterPbr.roughnessMap,
    roughness: 0.95,
    metalness: 0.02,
  });

  const matTrim = new THREE.MeshStandardMaterial({
    color: 0x161a22,
    roughness: 0.65,
    metalness: 0.06,
  });

  const matAcousticFelt = new THREE.MeshStandardMaterial({
    color: 0x151820,
    roughness: 0.98,
    metalness: 0.0,
  });

  const brushedMetalPbr = createBrushedMetalPbrTextures(maxAniso);
  trackTex(brushedMetalPbr.bumpMap);
  trackTex(brushedMetalPbr.roughnessMap);
  await yieldToMain();
  if (disposed) return;

  const deskPadLeatherPbr = createLeatherPbrTextures('#171b24', maxAniso, false);
  trackTex(deskPadLeatherPbr.map);
  trackTex(deskPadLeatherPbr.bumpMap);
  trackTex(deskPadLeatherPbr.roughnessMap);
  await yieldToMain();
  if (disposed) return;

  const laptopMatLeatherPbr = createLeatherPbrTextures('#1e1916', maxAniso, true);
  trackTex(laptopMatLeatherPbr.map);
  trackTex(laptopMatLeatherPbr.bumpMap);
  trackTex(laptopMatLeatherPbr.roughnessMap);
  await yieldToMain();
  if (disposed) return;

  const bookLeatherPbr = createLeatherPbrTextures('#2d1e17', maxAniso, false);
  trackTex(bookLeatherPbr.map);
  trackTex(bookLeatherPbr.bumpMap);
  trackTex(bookLeatherPbr.roughnessMap);
  await yieldToMain();
  if (disposed) return;

  const stonewarePbr = createStonewarePbrTextures(maxAniso);
  trackTex(stonewarePbr.map);
  trackTex(stonewarePbr.bumpMap);
  await yieldToMain();
  if (disposed) return;

  const leafPbr = createLeafPbrTextures(maxAniso);
  trackTex(leafPbr.map);
  trackTex(leafPbr.bumpMap);
  trackTex(leafPbr.roughnessMap);
  await yieldToMain();
  if (disposed) return;

  const spunCopperTex = trackTex(createSpunCopperTexture(maxAniso));

  // Photographic Macro PBR WebP Loader (upgrades procedural placeholders seamlessly with real Albedo + Tangent-Space Normal + Roughness!)
  const texLoader = new THREE.TextureLoader();
  const loadPhotoPbr = (
    albedoPath: string,
    normalPath: string,
    roughPath: string,
    repeatX: number,
    repeatY: number,
    normalStrength: number,
    materials: Array<THREE.MeshStandardMaterial | THREE.MeshPhysicalMaterial>
  ) => {
    const setupTex = (url: string, isColor: boolean) => {
      const tex = texLoader.load(url, () => {
        if (disposed) return;
        materials.forEach((m) => {
          m.needsUpdate = true;
        });
      });
      tex.colorSpace = isColor ? THREE.SRGBColorSpace : THREE.NoColorSpace;
      tex.wrapS = THREE.RepeatWrapping;
      tex.wrapT = THREE.RepeatWrapping;
      tex.repeat.set(repeatX, repeatY);
      tex.anisotropy = maxAniso;
      return trackTex(tex);
    };

    const map = setupTex(albedoPath, true);
    const normalMap = setupTex(normalPath, false);
    const roughnessMap = setupTex(roughPath, false);

    materials.forEach((m) => {
      m.map = map;
      m.bumpMap = null;
      m.normalMap = normalMap;
      m.normalScale = new THREE.Vector2(normalStrength, normalStrength);
      m.roughnessMap = roughnessMap;
      m.needsUpdate = true;
    });
  };

  const matWalnut = new THREE.MeshPhysicalMaterial({
    map: walnutPbr.map,
    bumpMap: walnutPbr.bumpMap,
    bumpScale: 0.0085,
    roughnessMap: walnutPbr.roughnessMap,
    roughness: 0.94,
    metalness: 0.02,
    clearcoat: 0.04,
    clearcoatRoughness: 0.74,
  });

  const matOak = new THREE.MeshPhysicalMaterial({
    map: oakPbr.map,
    bumpMap: oakPbr.bumpMap,
    bumpScale: 0.0085,
    roughnessMap: oakPbr.roughnessMap,
    roughness: 0.95,
    metalness: 0.02,
    clearcoat: 0.03,
    clearcoatRoughness: 0.78,
  });

  const matAnodized = new THREE.MeshStandardMaterial({
    color: 0x1b202a,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0012,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.52,
    metalness: 0.78,
  });

  const matSpaceBlackAlum = new THREE.MeshStandardMaterial({
    color: 0x262c38,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0014,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.52,
    metalness: 0.76,
  });

  const matBrushedAlum = new THREE.MeshStandardMaterial({
    color: 0x868f9c,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0018,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.46,
    metalness: 0.82,
  });

  const matBrass = new THREE.MeshStandardMaterial({
    color: 0xcfa054,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0016,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.36,
    metalness: 0.88,
  });

  const matDeskPad = new THREE.MeshStandardMaterial({
    color: 0x3b414e,
    map: deskPadLeatherPbr.map,
    bumpMap: deskPadLeatherPbr.bumpMap,
    bumpScale: 0.004,
    roughnessMap: deskPadLeatherPbr.roughnessMap,
    roughness: 0.96,
    metalness: 0.01,
  });

  // Dedicated Ultra-Fine Bead-Blasted Matte Space-Black Aluminum for Laptop Unibody (ZERO stripes & ZERO harsh glare!)
  const matLaptopUnibody = new THREE.MeshPhysicalMaterial({
    color: 0xdfe3ea,
    roughness: 0.58,
    metalness: 0.76,
    clearcoat: 0.04,
    clearcoatRoughness: 0.68,
  });
  loadPhotoPbr(
    '/textures/anodized-albedo.webp',
    '/textures/anodized-normal.webp',
    '/textures/anodized-roughness.webp',
    3.0,
    3.0,
    0.34,
    [matLaptopUnibody]
  );

  // Laser-Drilled Staggered Micro-Perforated Speaker Grille texture for Laptop
  const speakerGrilleTex = trackTex(texLoader.load('/textures/speaker-grille-albedo.webp'));
  speakerGrilleTex.colorSpace = THREE.SRGBColorSpace;
  speakerGrilleTex.anisotropy = maxAniso;
  const matSpeakerGrille = new THREE.MeshStandardMaterial({
    map: speakerGrilleTex,
    roughness: 0.65,
    metalness: 0.55,
  });

  // Wire real photographic CC0 PBR WebP maps (Albedo + Tangent-Space Normal + Roughness) onto hero architectural materials
  loadPhotoPbr('/textures/oak-albedo.webp', '/textures/oak-normal.webp', '/textures/oak-roughness.webp', 2.6, 2.6, 0.88, [matFloor]);
  loadPhotoPbr('/textures/oak-albedo.webp', '/textures/oak-normal.webp', '/textures/oak-roughness.webp', 1.35, 1.35, 0.82, [matOak]);
  loadPhotoPbr('/textures/walnut-albedo.webp', '/textures/walnut-normal.webp', '/textures/walnut-roughness.webp', 1.5, 1.0, 0.86, [matWalnut]);
  loadPhotoPbr('/textures/plaster-albedo.webp', '/textures/plaster-normal.webp', '/textures/plaster-roughness.webp', 2.4, 1.4, 0.74, [matWall]);
  loadPhotoPbr('/textures/leather-matte-albedo.webp', '/textures/leather-matte-normal.webp', '/textures/leather-matte-roughness.webp', 2.6, 1.5, 0.85, [matDeskPad]);

  const matChairFabric = new THREE.MeshStandardMaterial({
    color: 0x455066,
    map: chairFabricTex.map,
    bumpMap: chairFabricTex.bumpMap,
    bumpScale: 0.006,
    roughness: 0.96,
    metalness: 0.01,
  });
  loadPhotoPbr('/textures/herringbone-albedo.webp', '/textures/herringbone-normal.webp', '/textures/herringbone-roughness.webp', 3.2, 3.2, 0.95, [matChairFabric]);

  const matBoucle = new THREE.MeshPhysicalMaterial({
    color: 0x5c7568,
    map: boucleTex.map,
    bumpMap: boucleTex.bumpMap,
    bumpScale: 0.01,
    roughness: 0.96,
    sheen: 0.3,
    sheenRoughness: 0.82,
    sheenColor: new THREE.Color(0x6b9080),
  });
  loadPhotoPbr('/textures/boucle-albedo.webp', '/textures/boucle-normal.webp', '/textures/boucle-roughness.webp', 3.2, 3.2, 1.1, [matBoucle]);

  const matPillow = new THREE.MeshPhysicalMaterial({
    color: 0xd08844,
    roughness: 0.96,
    sheen: 0.22,
    sheenRoughness: 0.85,
    sheenColor: new THREE.Color(0xffd4a0),
  });
  loadPhotoPbr('/textures/linen-albedo.webp', '/textures/linen-normal.webp', '/textures/linen-roughness.webp', 3.6, 3.6, 1.05, [matPillow]);

  const matCeramic = new THREE.MeshPhysicalMaterial({
    map: stonewarePbr.map,
    bumpMap: stonewarePbr.bumpMap,
    bumpScale: 0.0028,
    roughness: 0.24,
    metalness: 0.02,
    clearcoat: 0.84,
    clearcoatRoughness: 0.12,
  });
  loadPhotoPbr('/textures/stoneware-albedo.webp', '/textures/stoneware-normal.webp', '/textures/stoneware-roughness.webp', 2.0, 1.5, 0.55, [matCeramic]);

  const matTerracotta = new THREE.MeshStandardMaterial({
    color: 0x9b5740,
    bumpMap: stonewarePbr.bumpMap,
    bumpScale: 0.004,
    roughness: 0.84,
    metalness: 0.02,
  });

  const matLeaf = new THREE.MeshPhysicalMaterial({
    map: leafPbr.map,
    bumpMap: leafPbr.bumpMap,
    bumpScale: 0.0045,
    roughnessMap: leafPbr.roughnessMap,
    roughness: 0.44,
    clearcoat: 0.32,
    clearcoatRoughness: 0.34,
    side: THREE.DoubleSide,
  });

  const matRug = new THREE.MeshStandardMaterial({
    map: rugTex.map,
    bumpMap: rugTex.bumpMap,
    bumpScale: 0.012,
    roughness: 0.96,
  });

  const matCurtain = new THREE.MeshPhysicalMaterial({
    color: 0xd8d3c8,
    roughness: 0.9,
    transparent: true,
    opacity: 0.52,
    sheen: 0.4,
    side: THREE.DoubleSide,
  });

  const matWarmBulb = new THREE.MeshBasicMaterial({ color: new THREE.Color(2.4, 1.85, 1.15) });

  function addContactShadow(
    parent: THREE.Object3D,
    w: number,
    d: number,
    x: number,
    y: number,
    z: number,
    opacity = 0.62
  ): void {
    const mat =
      opacity === 0.65 ? matContactShadow : matContactShadow.clone();
    if (mat !== matContactShadow) mat.opacity = opacity;
    const plane = new THREE.Mesh(new THREE.PlaneGeometry(w, d), mat);
    plane.rotation.x = -Math.PI / 2;
    plane.position.set(x, y, z);
    parent.add(plane);
  }

  function addRoundedBox(
    parent: THREE.Object3D,
    w: number,
    h: number,
    d: number,
    radius: number,
    mat: THREE.Material,
    x: number,
    y: number,
    z: number,
    shadow = true
  ): THREE.Mesh {
    const mesh = new THREE.Mesh(new RoundedBoxGeometry(w, h, d, 3, radius), mat);
    mesh.position.set(x, y, z);
    if (shadow) {
      mesh.castShadow = true;
      mesh.receiveShadow = true;
    }
    parent.add(mesh);
    return mesh;
  }

  reportProgress(52, 'room');
  await yieldToMain();
  if (disposed) return;

  // ---------------------------------------------------------------------------
  // 1. ARCHITECTURAL APARTMENT SHELL (Modern Twilight Home Studio)
  // ---------------------------------------------------------------------------
  const room = new THREE.Group();
  scene.add(room);

  // Cutaway plinth slab & wide-plank European oak floor (y = 0)
  const plinth = new THREE.Mesh(new THREE.BoxGeometry(7.35, 0.24, 5.75), matTrim);
  plinth.position.set(-0.02, -0.14, 0.12);
  plinth.receiveShadow = true;
  room.add(plinth);

  const floor = new THREE.Mesh(new THREE.BoxGeometry(7.05, 0.04, 5.45), matFloor);
  floor.position.set(-0.02, -0.02, 0.12);
  floor.receiveShadow = true;
  room.add(floor);

  // Back Wall (inner face z = -2.55)
  const backWall = new THREE.Mesh(new THREE.BoxGeometry(7.3, 3.25, 0.22), matWall);
  backWall.position.set(-0.02, 1.625, -2.66);
  backWall.castShadow = true;
  backWall.receiveShadow = true;
  room.add(backWall);

  // Baseboards
  addRoundedBox(room, 7.05, 0.12, 0.03, 0.006, matTrim, -0.02, 0.06, -2.535, false);
  addRoundedBox(room, 0.03, 0.12, 5.45, 0.006, matTrim, -3.53, 0.06, 0.12, false);

  // Recessed Ceiling Architectural Soffit + Warm Cove LED Strip + Downlight Cans
  addRoundedBox(room, 7.3, 0.14, 0.56, 0.01, matWall, -0.02, 3.18, -2.38, true);
  addRoundedBox(room, 0.56, 0.14, 5.65, 0.01, matWall, -3.38, 3.18, 0.16, true);
  const coveLedBackMat = new THREE.MeshBasicMaterial({ color: new THREE.Color(1.95, 1.42, 0.85) });
  const coveLedBack = new THREE.Mesh(
    new THREE.BoxGeometry(6.6, 0.016, 0.016),
    coveLedBackMat
  );
  coveLedBack.position.set(0.05, 3.105, -2.14);
  room.add(coveLedBack);

  // Volumetric LED halo & downward light curtain (visible only when room lights turn ON)
  const coveGlowMat = new THREE.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    uniforms: {
      uIntensity: { value: 0 },
      uColor: { value: new THREE.Color(1.0, 0.76, 0.45) },
    },
    vertexShader: `
      varying vec2 vUv;
      void main() {
        vUv = uv;
        gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
      }
    `,
    fragmentShader: `
      uniform float uIntensity;
      uniform vec3 uColor;
      varying vec2 vUv;
      void main() {
        float xFade = smoothstep(0.0, 0.015, vUv.x) * smoothstep(1.0, 0.985, vUv.x);
        float yDist = abs(vUv.y - 0.5) * 2.0;
        float core = exp(-yDist * yDist * 7.5);
        float alpha = core * xFade * uIntensity * 0.34;
        if (alpha < 0.002) discard;
        gl_FragColor = vec4(uColor * alpha, alpha);
      }
    `,
  });
  const coveHaloStrip = new THREE.Mesh(new THREE.PlaneGeometry(6.7, 0.24), coveGlowMat);
  coveHaloStrip.position.set(0.05, 3.105, -2.132);
  coveHaloStrip.visible = false;
  room.add(coveHaloStrip);

  const coveCurtainMat = new THREE.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    blending: THREE.AdditiveBlending,
    side: THREE.DoubleSide,
    uniforms: {
      uIntensity: coveGlowMat.uniforms.uIntensity,
      uColor: { value: new THREE.Color(1.0, 0.74, 0.42) },
    },
    vertexShader: `
      varying vec2 vUv;
      void main() {
        vUv = uv;
        gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
      }
    `,
    fragmentShader: `
      uniform float uIntensity;
      uniform vec3 uColor;
      varying vec2 vUv;
      void main() {
        float xFade = smoothstep(0.0, 0.015, vUv.x) * smoothstep(1.0, 0.985, vUv.x);
        float topEdge = smoothstep(1.0, 0.86, vUv.y);
        float downFalloff = pow(clamp(vUv.y, 0.0, 1.0), 2.1);
        float alpha = topEdge * downFalloff * xFade * uIntensity * 0.22;
        if (alpha < 0.002) discard;
        gl_FragColor = vec4(uColor * alpha, alpha);
      }
    `,
  });
  const coveVolumetricCurtain = new THREE.Mesh(new THREE.PlaneGeometry(6.6, 0.58), coveCurtainMat);
  coveVolumetricCurtain.position.set(0.05, 2.815, -2.145);
  coveVolumetricCurtain.visible = false;
  room.add(coveVolumetricCurtain);
  const coveColorOff = new THREE.Color(1.95, 1.42, 0.85);
  const coveColorOn = new THREE.Color(4.2, 3.05, 1.85);

  [-2.2, -0.4, 1.85].forEach((dx) => {
    const canTrim = new THREE.Mesh(new THREE.CylinderGeometry(0.055, 0.055, 0.012, 20), matAnodized);
    canTrim.position.set(dx, 3.108, -2.32);
    room.add(canTrim);
    const canLens = new THREE.Mesh(
      new THREE.CircleGeometry(0.036, 18),
      new THREE.MeshBasicMaterial({ color: new THREE.Color(1.75, 1.32, 0.82) })
    );
    canLens.rotation.x = Math.PI / 2;
    canLens.position.set(dx, 3.101, -2.32);
    room.add(canLens);
  });

  // Acoustic Walnut Slats behind the workspace
  const slatBacking = new THREE.Mesh(new THREE.BoxGeometry(3.45, 2.94, 0.02), matAcousticFelt);
  slatBacking.position.set(-0.62, 1.59, -2.54);
  slatBacking.receiveShadow = true;
  room.add(slatBacking);

  const slatGeo = new RoundedBoxGeometry(0.055, 2.94, 0.042, 2, 0.006);
  const slatInst = new THREE.InstancedMesh(slatGeo, matWalnut, 28);
  slatInst.castShadow = true;
  slatInst.receiveShadow = true;
  const slatDummy = new THREE.Object3D();
  for (let i = 0; i < 28; i++) {
    slatDummy.position.set(-2.28 + i * 0.123, 1.59, -2.515);
    slatDummy.updateMatrix();
    slatInst.setMatrixAt(i, slatDummy.matrix);
  }
  room.add(slatInst);

  // Left Wall (inner face x = -3.54) with deep recessed panoramic twilight window
  // Below window
  const lwBottom = new THREE.Mesh(new THREE.BoxGeometry(0.24, 0.74, 5.55), matWall);
  lwBottom.position.set(-3.66, 0.37, 0.12);
  lwBottom.castShadow = true;
  lwBottom.receiveShadow = true;
  room.add(lwBottom);

  // Above window
  const lwTop = new THREE.Mesh(new THREE.BoxGeometry(0.24, 0.52, 5.55), matWall);
  lwTop.position.set(-3.66, 2.99, 0.12);
  lwTop.castShadow = true;
  lwTop.receiveShadow = true;
  room.add(lwTop);

  // Back pillar next to window
  const lwBack = new THREE.Mesh(new THREE.BoxGeometry(0.24, 2.0, 1.45), matWall);
  lwBack.position.set(-3.66, 1.74, -1.94);
  lwBack.castShadow = true;
  lwBack.receiveShadow = true;
  room.add(lwBack);

  // Front pillar next to window
  const lwFront = new THREE.Mesh(new THREE.BoxGeometry(0.24, 2.0, 0.96), matWall);
  lwFront.position.set(-3.66, 1.74, 2.42);
  lwFront.castShadow = true;
  lwFront.receiveShadow = true;
  room.add(lwFront);

  // Oak Window Sill & Bronze Aluminum Mullions
  addRoundedBox(room, 0.36, 0.045, 3.3, 0.008, matOak, -3.55, 0.74, 0.38, true);
  // Outer window frames
  addRoundedBox(room, 0.08, 0.05, 3.22, 0.005, matAnodized, -3.66, 0.77, 0.38, false);
  addRoundedBox(room, 0.08, 0.05, 3.22, 0.005, matAnodized, -3.66, 2.71, 0.38, false);
  addRoundedBox(room, 0.08, 1.98, 0.05, 0.005, matAnodized, -3.66, 1.74, -1.21, true);
  addRoundedBox(room, 0.08, 1.98, 0.05, 0.005, matAnodized, -3.66, 1.74, 1.95, true);
  // Two sleek vertical architectural mullions + realistic sash handle + valance box
  addRoundedBox(room, 0.05, 1.94, 0.036, 0.004, matAnodized, -3.66, 1.74, -0.16, true);
  addRoundedBox(room, 0.05, 1.94, 0.036, 0.004, matAnodized, -3.66, 1.74, 0.9, true);
  // Metallic window casement handle
  addRoundedBox(room, 0.024, 0.095, 0.016, 0.004, matBrushedAlum, -3.61, 1.48, 0.87, false);
  // Minimalist ceramic vases on warm oak windowsill
  const sillVaseA = new THREE.Mesh(
    new THREE.LatheGeometry(
      [
        new THREE.Vector2(0, 0),
        new THREE.Vector2(0.038, 0),
        new THREE.Vector2(0.048, 0.065),
        new THREE.Vector2(0.026, 0.14),
        new THREE.Vector2(0.03, 0.16),
      ],
      24
    ),
    matCeramic
  );
  sillVaseA.position.set(-3.47, 0.762, -0.45);
  sillVaseA.castShadow = true;
  room.add(sillVaseA);
  const sillVaseB = new THREE.Mesh(
    new THREE.LatheGeometry(
      [
        new THREE.Vector2(0, 0),
        new THREE.Vector2(0.032, 0),
        new THREE.Vector2(0.04, 0.05),
        new THREE.Vector2(0.024, 0.1),
      ],
      24
    ),
    matTerracotta
  );
  sillVaseB.position.set(-3.46, 0.762, -0.32);
  sillVaseB.castShadow = true;
  room.add(sillVaseB);

  // Animated Twilight Raindrop Condensation Glass Shader on Panoramic Window
  const windowRainUniforms = { uTime: { value: 0 } };
  const windowGlass = new THREE.Mesh(
    new THREE.PlaneGeometry(3.16, 1.94),
    new THREE.ShaderMaterial({
      uniforms: windowRainUniforms,
      transparent: true,
      depthWrite: false,
      vertexShader: /* glsl */ `
        varying vec2 vUv;
        void main() {
          vUv = uv;
          gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
        }
      `,
      fragmentShader: /* glsl */ `
        uniform float uTime;
        varying vec2 vUv;

        float hash21(vec2 p) {
          p = fract(p * vec2(123.34, 456.21));
          p += dot(p, p + 45.32);
          return fract(p.x * p.y);
        }

        float rainLayer(vec2 uv, float t, vec2 grid) {
          vec2 st = uv * grid;
          vec2 id = floor(st);
          float colShift = hash21(vec2(id.x, 1.0));
          st.y += t * (0.22 + colShift * 0.28) + colShift * 6.28;
          id = floor(st);
          vec2 f = fract(st) - 0.5;
          float n = hash21(id);
          float xOff = (n - 0.5) * 0.55 + sin(st.y * 2.4 + n * 6.28) * 0.08;
          float yDrop = -sin(t * 1.4 + n * 6.28) * 0.18;
          vec2 p = f - vec2(xOff, yDrop);
          float d = length(p * vec2(1.4, 1.0));
          float drop = smoothstep(0.16, 0.03, d) * step(0.45, n);
          // Subtle glistening trail above sliding drop
          float trail = smoothstep(0.08, 0.01, abs(f.x - xOff)) * smoothstep(-0.45, 0.35, f.y - yDrop) * 0.28 * step(0.55, n);
          return drop + trail;
        }

        void main() {
          float drops = rainLayer(vUv, uTime, vec2(22.0, 8.0)) + rainLayer(vUv + 0.37, uTime * 1.35, vec2(34.0, 12.0)) * 0.65;
          // Subtle cool glass sheen + warm horizon mist tint at lower pane
          float baseAlpha = 0.065 + (1.0 - vUv.y) * 0.035;
          vec3 glassCol = mix(vec3(0.76, 0.87, 1.0), vec3(1.0, 0.84, 0.68), (1.0 - vUv.y) * 0.32);
          vec3 col = mix(glassCol, vec3(0.95, 0.97, 1.0), clamp(drops, 0.0, 1.0));
          float alpha = clamp(baseAlpha + drops * 0.28, 0.0, 0.45);
          gl_FragColor = vec4(col, alpha);
        }
      `,
    })
  );
  windowGlass.position.set(-3.66, 1.74, 0.38);
  windowGlass.rotation.y = Math.PI / 2;
  room.add(windowGlass);

  // Diagonal Twilight Rain Streaks Falling Outside the Window (lightweight single LineSegments draw call!)
  const rainCount = 130;
  const rainPositions = new Float32Array(rainCount * 6);
  const rainSpeeds = new Float32Array(rainCount);
  for (let i = 0; i < rainCount; i++) {
    const rx = -3.92 - Math.random() * 0.56;
    const ry = 0.72 + Math.random() * 2.15;
    const rz = -1.25 + Math.random() * 3.35;
    const len = 0.075 + Math.random() * 0.065;
    rainSpeeds[i] = 1.85 + Math.random() * 1.25;
    rainPositions[i * 6 + 0] = rx;
    rainPositions[i * 6 + 1] = ry;
    rainPositions[i * 6 + 2] = rz;
    rainPositions[i * 6 + 3] = rx;
    rainPositions[i * 6 + 4] = ry - len;
    rainPositions[i * 6 + 5] = rz - len * 0.16;
  }
  const rainGeo = new THREE.BufferGeometry();
  rainGeo.setAttribute('position', new THREE.BufferAttribute(rainPositions, 3));
  const rainLines = new THREE.LineSegments(
    rainGeo,
    new THREE.LineBasicMaterial({
      color: 0xb8d4ff,
      transparent: true,
      opacity: 0.46,
      depthWrite: false,
    })
  );
  room.add(rainLines);

  // Atmospheric twilight vista outside the window
  const cityTex = trackTex(createTwilightCityTexture(maxAniso));
  const cityBackdrop = new THREE.Mesh(
    new THREE.PlaneGeometry(4.8, 3.0),
    new THREE.MeshBasicMaterial({ map: cityTex })
  );
  cityBackdrop.position.set(-4.65, 1.76, 0.38);
  cityBackdrop.rotation.y = Math.PI / 2;
  room.add(cityBackdrop);

  // Sheer folded linen curtains framing the panoramic window + bronze curtain rings + wall brackets
  const curtainRod = new THREE.Mesh(new THREE.CylinderGeometry(0.012, 0.012, 3.65, 12), matAnodized);
  curtainRod.rotation.x = Math.PI / 2;
  curtainRod.position.set(-3.44, 2.86, 0.38);
  room.add(curtainRod);
  [-1.42, 2.18].forEach((bz) => {
    addRoundedBox(room, 0.1, 0.02, 0.016, 0.003, matBrass, -3.49, 2.86, bz, false);
  });

  for (let i = 0; i < 6; i++) {
    const ringA = new THREE.Mesh(new THREE.TorusGeometry(0.02, 0.0035, 8, 16), matBrass);
    ringA.position.set(-3.44, 2.855, -1.42 + i * 0.105);
    room.add(ringA);
    const ringB = new THREE.Mesh(new THREE.TorusGeometry(0.02, 0.0035, 8, 16), matBrass);
    ringB.position.set(-3.44, 2.855, 1.66 + i * 0.105);
    room.add(ringB);
  }

  const curtainGeo = createCurtainGeometry(0.68, 2.82);
  const curtainBack = new THREE.Mesh(curtainGeo, matCurtain);
  curtainBack.rotation.y = Math.PI / 2;
  curtainBack.position.set(-3.44, 1.44, -1.16);
  room.add(curtainBack);

  const curtainFront = new THREE.Mesh(curtainGeo, matCurtain);
  curtainFront.rotation.y = Math.PI / 2;
  curtainFront.position.set(-3.44, 1.44, 1.92);
  room.add(curtainFront);

  // Subtle Atmospheric Twilight Sunbeam Shafts slanting from the window across the room
  const beamCanvas = document.createElement('canvas');
  beamCanvas.width = 256;
  beamCanvas.height = 256;
  const bmCtx = beamCanvas.getContext('2d')!;
  const bmGrad = bmCtx.createLinearGradient(0, 0, 256, 0);
  bmGrad.addColorStop(0, 'rgba(148, 188, 255, 0.55)');
  bmGrad.addColorStop(0.55, 'rgba(168, 190, 240, 0.16)');
  bmGrad.addColorStop(1, 'rgba(168, 190, 240, 0)');
  bmCtx.fillStyle = bmGrad;
  bmCtx.fillRect(0, 0, 256, 256);
  const beamTex = trackTex(new THREE.CanvasTexture(beamCanvas));
  beamTex.colorSpace = THREE.SRGBColorSpace;
  const beamMat = new THREE.MeshBasicMaterial({
    map: beamTex,
    transparent: true,
    opacity: 0.045,
    blending: THREE.AdditiveBlending,
    depthWrite: false,
    side: THREE.DoubleSide,
  });
  [-0.5, 0.85].forEach((bz) => {
    const shaft = new THREE.Mesh(new THREE.PlaneGeometry(3.2, 1.4), beamMat);
    shaft.position.set(-1.95, 1.25, bz);
    shaft.rotation.z = -0.34;
    shaft.rotation.y = 0.16;
    room.add(shaft);
  });

  // Woven Wool Floor Rug
  const rug = addRoundedBox(room, 3.7, 0.016, 2.75, 0.006, matRug, -0.82, 0.008, 0.65, false);
  rug.receiveShadow = true;

  reportProgress(58, 'room');
  await yieldToMain();
  if (disposed) return;

  // ---------------------------------------------------------------------------
  // 2. WORKSPACE DESK (Holds Interview Monitor, Install Laptop+USB, GitHub Screen)
  // ---------------------------------------------------------------------------
  const desk = new THREE.Group();
  desk.position.set(-0.55, 0, -1.72);
  room.add(desk);

  // Chamfered solid walnut slab (top y = 0.75)
  addRoundedBox(desk, 2.66, 0.048, 0.92, 0.012, matWalnut, 0, 0.726, 0, true);
  // Subtle recessed underside rail & cable tray
  addRoundedBox(desk, 2.1, 0.04, 0.08, 0.006, matAnodized, 0, 0.68, -0.32, false);

  // Architectural matte-black steel sled legs
  [-1.18, 1.18].forEach((lx) => {
    addRoundedBox(desk, 0.042, 0.71, 0.05, 0.006, matAnodized, lx, 0.355, -0.35, true);
    addRoundedBox(desk, 0.042, 0.71, 0.05, 0.006, matAnodized, lx, 0.355, 0.35, true);
    addRoundedBox(desk, 0.042, 0.036, 0.76, 0.006, matAnodized, lx, 0.018, 0, true);
    addRoundedBox(desk, 0.036, 0.036, 0.72, 0.006, matAnodized, lx, 0.685, 0, false);
    addContactShadow(desk, 0.24, 0.96, lx, 0.002, 0, 0.55);
  });

  // Wool-felt dark desk mat
  const deskMat = addRoundedBox(desk, 1.06, 0.006, 0.44, 0.002, matDeskPad, -0.05, 0.753, 0.18, false);
  deskMat.receiveShadow = true;

  // --- ZONE 1: INTERVIEW (Curved 34" Monitor with LIVE 3D interviewer.glb + Webcam + Mic + Keyboard) ---
  const interviewZone = new THREE.Group();
  desk.add(interviewZone);

  const monitorGroup = new THREE.Group();
  monitorGroup.position.set(-0.05, 0.75, -0.24);
  interviewZone.add(monitorGroup);

  // Cantilevered brushed-aluminum monitor arm clamped to desk edge
  addRoundedBox(monitorGroup, 0.1, 0.06, 0.1, 0.008, matAnodized, 0, 0.03, -0.18, true);
  const armPost = new THREE.Mesh(new THREE.CylinderGeometry(0.022, 0.024, 0.38, 20), matAnodized);
  armPost.position.set(0, 0.21, -0.18);
  armPost.castShadow = true;
  monitorGroup.add(armPost);
  addRoundedBox(monitorGroup, 0.06, 0.045, 0.17, 0.01, matAnodized, 0, 0.38, -0.1, true);

  // Curved Ultrawide Monitor Solid Extruded Chassis (1800R curve) + VESA Hub
  const monW = 0.88;
  const monH = 0.44;
  const monCurveR = 1.95;

  const monBackGeo = createCurvedChassisGeometry(monW + 0.026, monH + 0.028, 0.017, monCurveR, 32);
  const monBack = new THREE.Mesh(
    monBackGeo,
    new THREE.MeshStandardMaterial({
      color: 0x141821,
      roughness: 0.32,
      metalness: 0.72,
    })
  );
  monBack.position.set(0, 0.39, -0.0012);
  monBack.castShadow = true;
  monitorGroup.add(monBack);
  addRoundedBox(monitorGroup, 0.108, 0.108, 0.014, 0.004, matAnodized, 0, 0.38, -0.028, true);
  const armCollar = new THREE.Mesh(new THREE.CylinderGeometry(0.026, 0.026, 0.012, 20), matBrass);
  armCollar.position.set(0, 0.38, -0.18);
  monitorGroup.add(armCollar);

  // Slim metallic chin trim
  const monChin = new THREE.Mesh(createCurvedPanelGeometry(monW + 0.026, 0.016, monCurveR, 32), matAnodized);
  monChin.position.set(0, 0.165, -0.006);
  monitorGroup.add(monChin);

  // Warm ambient LED bias bar glued behind the monitor back
  const biasStrip = new THREE.Mesh(
    new THREE.BoxGeometry(0.68, 0.018, 0.012),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.2, 1.45, 0.75) })
  );
  biasStrip.position.set(0, 0.39, -0.028);
  monitorGroup.add(biasStrip);

  // Interviewer Video Tile Sub-Panel (poster first after loader hides, smooth crossfade to MP4 on Features)
  const avatarTileGeo = createCurvedSubPanelGeometry(
    monW,
    monH,
    monCurveR,
    AVATAR_TILE_RECT.uMin,
    AVATAR_TILE_RECT.uMax,
    AVATAR_TILE_RECT.vMin,
    AVATAR_TILE_RECT.vMax,
    24
  );
  const avatarScreenMat = new THREE.MeshStandardMaterial({
    color: 0x050810,
    emissive: new THREE.Color(0xffffff),
    emissiveIntensity: 0.0,
    roughness: 0.72,
    metalness: 0.0,
  });
  const avatarScreenMesh = new THREE.Mesh(avatarTileGeo, avatarScreenMat);
  avatarScreenMesh.position.set(0, 0.39, 0.0004);
  monitorGroup.add(avatarScreenMesh);

  const avatarVideoMat = new THREE.MeshStandardMaterial({
    color: 0x000000,
    emissive: new THREE.Color(0xffffff),
    emissiveIntensity: 0.88,
    transparent: true,
    opacity: 0,
    depthWrite: false,
    roughness: 0.72,
    metalness: 0.0,
  });
  const avatarVideoMesh = new THREE.Mesh(avatarTileGeo, avatarVideoMat);
  avatarVideoMesh.position.set(0, 0.39, 0.0006);
  avatarVideoMesh.visible = false;
  monitorGroup.add(avatarVideoMesh);

  // Authentic Dev Dialogue Qt 6 Desktop UI Layer (cached static base + lightweight dynamic overlay)
  const monitorHud = createMonitorHudTexture(maxAniso, compactInit);
  trackTex(monitorHud.texture);
  const hudMesh = new THREE.Mesh(
    createCurvedPanelGeometry(monW, monH, monCurveR, 32),
    new THREE.MeshStandardMaterial({
      color: 0x000000,
      emissiveMap: monitorHud.texture,
      emissive: 0xffffff,
      emissiveIntensity: 0.86,
      map: monitorHud.texture,
      transparent: true,
      depthWrite: false,
      roughness: 0.8,
      metalness: 0.0,
    })
  );
  hudMesh.position.set(0, 0.39, 0.0028);
  hudMesh.renderOrder = 2;
  monitorGroup.add(hudMesh);

  // Subtle Anti-Glare Monitor Glass Sheen (keeps deep OLED contrast)
  const monGlass = new THREE.Mesh(
    createCurvedPanelGeometry(monW + 0.018, monH + 0.018, monCurveR, 32),
    new THREE.MeshPhysicalMaterial({
      color: 0xffffff,
      transparent: true,
      opacity: 0.018,
      roughness: 0.08,
      metalness: 0.04,
      clearcoat: 0.7,
      clearcoatRoughness: 0.1,
      depthWrite: false,
    })
  );
  monGlass.position.set(0, 0.39, 0.0052);
  monGlass.renderOrder = 3;
  monitorGroup.add(monGlass);

  // 4K Webcam + Sleek Anodized Aluminum Monitor Light Bar (ScreenBar Halo style)
  addRoundedBox(monitorGroup, 0.092, 0.032, 0.04, 0.007, matAnodized, 0, 0.632, 0.002, true);
  const camBezel = new THREE.Mesh(new THREE.CylinderGeometry(0.011, 0.011, 0.012, 20), matBrushedAlum);
  camBezel.rotation.x = Math.PI / 2;
  camBezel.position.set(0, 0.632, 0.022);
  monitorGroup.add(camBezel);
  const camGlass = new THREE.Mesh(
    new THREE.CircleGeometry(0.0085, 16),
    new THREE.MeshPhysicalMaterial({ color: 0x0b132b, roughness: 0.05, metalness: 0.2, clearcoat: 1.0 })
  );
  camGlass.position.set(0, 0.632, 0.029);
  monitorGroup.add(camGlass);
  const camInnerRing = new THREE.Mesh(new THREE.TorusGeometry(0.0085, 0.0013, 10, 20), matAnodized);
  camInnerRing.position.set(0, 0.632, 0.0282);
  monitorGroup.add(camInnerRing);
  const camLed = new THREE.Mesh(
    new THREE.SphereGeometry(0.0038, 10, 10),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.3, 2.2, 1.1) })
  );
  camLed.position.set(0.024, 0.632, 0.024);
  monitorGroup.add(camLed);

  // ScreenBar mounting brackets joining light bar cleanly to monitor top edge
  [-0.056, 0.056].forEach((bx) => {
    addRoundedBox(monitorGroup, 0.014, 0.014, 0.032, 0.003, matAnodized, bx, 0.633, 0.008, false);
  });

  // Brushed gunmetal monitor light bar flanking webcam (casts subtle warm grazing light onto keyboard)
  [-0.145, 0.145].forEach((lx) => {
    const barTube = new THREE.Mesh(
      new THREE.CylinderGeometry(0.0095, 0.0095, 0.195, 18),
      matSpaceBlackAlum
    );
    barTube.rotation.z = Math.PI / 2;
    barTube.position.set(lx, 0.633, 0.022);
    monitorGroup.add(barTube);
    const barCap = new THREE.Mesh(
      new THREE.CylinderGeometry(0.0098, 0.0098, 0.006, 18),
      matBrass
    );
    barCap.rotation.z = Math.PI / 2;
    barCap.position.set(lx + Math.sign(lx) * 0.098, 0.633, 0.022);
    monitorGroup.add(barCap);
    const diffuser = new THREE.Mesh(
      new THREE.PlaneGeometry(0.18, 0.007),
      new THREE.MeshBasicMaterial({ color: new THREE.Color(1.9, 1.62, 1.24) })
    );
    diffuser.rotation.x = Math.PI / 2;
    diffuser.position.set(lx, 0.623, 0.022);
    monitorGroup.add(diffuser);
  });

  // Broadcast Condenser Microphone on Sculpted Scissor Boom Arm
  const micRig = new THREE.Group();
  micRig.position.set(0.42, 0.75, -0.34);
  interviewZone.add(micRig);

  addRoundedBox(micRig, 0.06, 0.05, 0.06, 0.006, matAnodized, 0, 0.025, 0, true);
  const boomCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.04, 0),
    new THREE.Vector3(0.04, 0.34, 0.08),
    new THREE.Vector3(-0.08, 0.44, 0.28),
    new THREE.Vector3(-0.22, 0.3, 0.44),
  ]);
  const boomTube = new THREE.Mesh(new THREE.TubeGeometry(boomCurve, 28, 0.01, 10, false), matAnodized);
  boomTube.castShadow = true;
  micRig.add(boomTube);

  // Brass articulating joint knobs
  [
    [0.04, 0.34, 0.08],
    [-0.08, 0.44, 0.28],
  ].forEach(([jx, jy, jz]) => {
    const knob = new THREE.Mesh(new THREE.CylinderGeometry(0.016, 0.016, 0.024, 16), matBrass);
    knob.rotation.z = Math.PI / 2;
    knob.position.set(jx, jy, jz);
    micRig.add(knob);
  });

  // Sleek Walnut Monitor Riser Shelf tucked neatly beneath the curved ultrawide monitor
  const deskRiser = new THREE.Group();
  deskRiser.position.set(-0.05, 0.75, -0.25);
  interviewZone.add(deskRiser);
  addRoundedBox(deskRiser, 0.86, 0.022, 0.24, 0.005, matWalnut, 0, 0.088, 0, true);
  [-0.36, 0.36].forEach((rx) => {
    addRoundedBox(deskRiser, 0.018, 0.078, 0.21, 0.003, matAnodized, rx, 0.039, 0, true);
  });
  addContactShadow(deskRiser, 0.92, 0.28, 0, 0.0015, 0, 0.42);

  // Desktop USB Studio Audio Interface / DAC resting on the right side of the walnut riser
  const audioDac = new THREE.Group();
  audioDac.position.set(0.24, 0.099, 0.02);
  audioDac.rotation.y = -0.14;
  deskRiser.add(audioDac);
  addRoundedBox(audioDac, 0.148, 0.044, 0.102, 0.006, matSpaceBlackAlum, 0, 0.022, 0, true);
  // Glossy obsidian glass front faceplate
  addRoundedBox(
    audioDac,
    0.14,
    0.036,
    0.004,
    0.002,
    new THREE.MeshPhysicalMaterial({ color: 0x0b0f17, roughness: 0.12, clearcoat: 0.9 }),
    0,
    0.022,
    0.051,
    false
  );
  // Large knurled brushed-aluminum monitor volume dial + chamfered cap + amber halo & position tick
  const dacKnob = new THREE.Mesh(new THREE.CylinderGeometry(0.014, 0.015, 0.016, 24), matBrushedAlum);
  dacKnob.rotation.x = Math.PI / 2;
  dacKnob.position.set(0.032, 0.022, 0.058);
  audioDac.add(dacKnob);
  const dacKnobCap = new THREE.Mesh(new THREE.CylinderGeometry(0.0125, 0.014, 0.0025, 24), matSpaceBlackAlum);
  dacKnobCap.rotation.x = Math.PI / 2;
  dacKnobCap.position.set(0.032, 0.022, 0.0665);
  audioDac.add(dacKnobCap);
  const dacTick = new THREE.Mesh(
    new THREE.BoxGeometry(0.0014, 0.0052, 0.001),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.2, 1.55, 0.65) })
  );
  dacTick.position.set(0.032, 0.028, 0.068);
  audioDac.add(dacTick);
  const dacHalo = new THREE.Mesh(
    new THREE.TorusGeometry(0.0165, 0.0016, 8, 24),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.1, 1.45, 0.52) })
  );
  dacHalo.position.set(0.032, 0.022, 0.0535);
  audioDac.add(dacHalo);
  // Recessed 6.35mm TRS headphone jack with hex brass nut
  const trsNut = new THREE.Mesh(new THREE.CylinderGeometry(0.0046, 0.0046, 0.0022, 6), matBrass);
  trsNut.rotation.x = Math.PI / 2;
  trsNut.position.set(-0.058, 0.013, 0.0538);
  audioDac.add(trsNut);
  const trsBore = new THREE.Mesh(
    new THREE.CircleGeometry(0.0025, 12),
    new THREE.MeshStandardMaterial({ color: 0x05070a, roughness: 0.95 })
  );
  trsBore.position.set(-0.058, 0.013, 0.0551);
  audioDac.add(trsBore);
  // Twin precision brass preamp gain knobs
  [-0.044, -0.012].forEach((gx) => {
    const gKnob = new THREE.Mesh(new THREE.CylinderGeometry(0.0072, 0.0078, 0.013, 18), matBrass);
    gKnob.rotation.x = Math.PI / 2;
    gKnob.position.set(gx, 0.022, 0.057);
    audioDac.add(gKnob);
  });
  // 4 micro LED level meter dots (emerald -> amber) animated live in RAF!
  const dacLedMeshes: THREE.Mesh[] = [];
  [0, 1, 2, 3].forEach((li) => {
    const led = new THREE.Mesh(
      new THREE.CircleGeometry(0.002, 10),
      new THREE.MeshBasicMaterial({
        color: li < 3 ? new THREE.Color(0.35, 1.9, 1.1) : new THREE.Color(2.2, 1.5, 0.45),
      })
    );
    led.position.set(0.058, 0.012 + li * 0.0068, 0.054);
    audioDac.add(led);
    dacLedMeshes.push(led);
  });
  addContactShadow(audioDac, 0.17, 0.125, 0, 0.001, 0, 0.36);

  // Minimalist Anodized Desk Catch-All Tray + Brass Stylus resting on left side of walnut riser
  const deskTray = new THREE.Group();
  deskTray.position.set(-0.24, 0.099, 0.02);
  deskTray.rotation.y = 0.08;
  deskRiser.add(deskTray);
  addRoundedBox(deskTray, 0.135, 0.01, 0.074, 0.004, matAnodized, 0, 0.005, 0, true);
  addRoundedBox(deskTray, 0.122, 0.003, 0.062, 0.002, matDeskPad, 0, 0.0095, 0, false);
  const deskStylus = new THREE.Mesh(new THREE.CylinderGeometry(0.0038, 0.0035, 0.105, 12), matBrass);
  deskStylus.rotation.z = Math.PI / 2;
  deskStylus.rotation.y = 0.12;
  deskStylus.position.set(0, 0.014, 0.004);
  deskTray.add(deskStylus);
  // Subtle wireless charging MagSafe puck next to tray
  const deskPuck = new THREE.Mesh(new THREE.CylinderGeometry(0.028, 0.029, 0.007, 24), matBrushedAlum);
  deskPuck.position.set(0.115, 0.0035, 0.005);
  deskTray.add(deskPuck);
  const deskPuckPad = new THREE.Mesh(
    new THREE.CylinderGeometry(0.024, 0.024, 0.002, 24),
    matDeskPad
  );
  deskPuckPad.position.set(0.115, 0.0075, 0.005);
  deskTray.add(deskPuckPad);

  // Mic capsule + spider shock mount + circular acoustic mesh pop-filter
  const micHead = new THREE.Group();
  micHead.position.set(-0.23, 0.24, 0.45);
  micHead.rotation.z = 0.28;
  micHead.rotation.x = -0.2;
  micRig.add(micHead);

  const micBody = new THREE.Mesh(new THREE.CylinderGeometry(0.024, 0.022, 0.13, 24), matAnodized);
  micBody.castShadow = true;
  micHead.add(micBody);
  // Machined brass XLR connector collar at base of broadcast mic
  const micXlr = new THREE.Mesh(new THREE.CylinderGeometry(0.011, 0.009, 0.032, 16), matBrass);
  micXlr.position.y = -0.078;
  micHead.add(micXlr);
  const shockRing = new THREE.Mesh(new THREE.TorusGeometry(0.036, 0.0035, 10, 24), matAnodized);
  shockRing.rotation.x = Math.PI / 2;
  shockRing.position.y = -0.02;
  micHead.add(shockRing);
  const shockRingUpper = new THREE.Mesh(new THREE.TorusGeometry(0.035, 0.0025, 8, 24), matBrushedAlum);
  shockRingUpper.rotation.x = Math.PI / 2;
  shockRingUpper.position.y = 0.004;
  micHead.add(shockRingUpper);
  const micFoam = new THREE.Mesh(
    new THREE.CapsuleGeometry(0.025, 0.036, 8, 18),
    new THREE.MeshStandardMaterial({ color: 0x14171f, roughness: 0.96 })
  );
  micFoam.position.y = 0.062;
  micHead.add(micFoam);
  const micRing = new THREE.Mesh(
    new THREE.TorusGeometry(0.0245, 0.0026, 8, 24),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.35, 1.55, 2.2) })
  );
  micRing.rotation.x = Math.PI / 2;
  micRing.position.y = 0.022;
  micHead.add(micRing);
  // Circular acoustic pop-filter hovering delicately in front of capsule
  const popRim = new THREE.Mesh(new THREE.TorusGeometry(0.044, 0.003, 10, 28), matAnodized);
  popRim.position.set(-0.045, 0.055, 0.035);
  popRim.rotation.y = -0.55;
  micHead.add(popRim);
  const popMesh = new THREE.Mesh(
    new THREE.CircleGeometry(0.043, 24),
    new THREE.MeshStandardMaterial({
      color: 0x12151d,
      transparent: true,
      opacity: 0.58,
      roughness: 0.95,
      side: THREE.DoubleSide,
    })
  );
  popMesh.position.copy(popRim.position);
  popMesh.rotation.copy(popRim.rotation);
  micHead.add(popMesh);

  // Acoustic metal grille basket, brass collar, instanced spider struts/cords & pop-filter gooseneck
  const micGrilleWire = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0256, 0.0256, 0.038, 18, 6, true),
    new THREE.MeshStandardMaterial({
      color: 0x454e60,
      roughness: 0.38,
      metalness: 0.82,
      wireframe: true,
      transparent: true,
      opacity: 0.45,
    })
  );
  micGrilleWire.position.y = 0.062;
  micHead.add(micGrilleWire);

  const micGrilleBand = new THREE.Mesh(new THREE.TorusGeometry(0.0255, 0.0016, 8, 28), matBrass);
  micGrilleBand.rotation.x = Math.PI / 2;
  micGrilleBand.position.y = 0.044;
  micHead.add(micGrilleBand);

  const strutInst = new THREE.InstancedMesh(new THREE.CylinderGeometry(0.0018, 0.0018, 0.026, 8), matAnodized, 4);
  const cordInst = new THREE.InstancedMesh(
    new THREE.CylinderGeometry(0.001, 0.001, 1, 6),
    new THREE.MeshStandardMaterial({ color: 0x1a1e26, roughness: 0.9 }),
    8
  );
  const mDummy = new THREE.Object3D();
  const upVec = new THREE.Vector3(0, 1, 0);
  const pA = new THREE.Vector3();
  const pB = new THREE.Vector3();
  const dirV = new THREE.Vector3();
  for (let i = 0; i < 4; i++) {
    const a = (i / 4) * Math.PI * 2 + Math.PI / 4;
    mDummy.position.set(Math.cos(a) * 0.0355, -0.008, Math.sin(a) * 0.0355);
    mDummy.rotation.set(0, 0, 0);
    mDummy.scale.set(1, 1, 1);
    mDummy.updateMatrix();
    strutInst.setMatrixAt(i, mDummy.matrix);

    [-1, 1].forEach((s, si) => {
      const a2 = a + s * 0.42;
      pA.set(Math.cos(a) * 0.035, si === 0 ? 0.004 : -0.02, Math.sin(a) * 0.035);
      pB.set(Math.cos(a2) * 0.024, si === 0 ? -0.02 : 0.004, Math.sin(a2) * 0.024);
      dirV.subVectors(pB, pA);
      mDummy.position.copy(pA).addScaledVector(dirV, 0.5);
      mDummy.quaternion.setFromUnitVectors(upVec, dirV.clone().normalize());
      mDummy.scale.set(1, dirV.length(), 1);
      mDummy.updateMatrix();
      cordInst.setMatrixAt(i * 2 + si, mDummy.matrix);
    });
  }
  micHead.add(strutInst, cordInst);

  const popArmCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0.035, -0.02, 0.0),
    new THREE.Vector3(0.015, -0.028, 0.032),
    new THREE.Vector3(-0.03, -0.012, 0.042),
    new THREE.Vector3(-0.045, 0.012, 0.035),
  ]);
  micHead.add(new THREE.Mesh(new THREE.TubeGeometry(popArmCurve, 18, 0.0024, 8, false), matAnodized));

  // Custom 75% Aluminum Mechanical Keyboard + Instanced Keycaps
  const keyboard = new THREE.Group();
  keyboard.position.set(-0.08, 0.766, 0.2);
  keyboard.rotation.x = 0.075;
  interviewZone.add(keyboard);

  addRoundedBox(keyboard, 0.355, 0.022, 0.138, 0.006, matAnodized, 0, 0, 0, true);
  // Subtle brass rear accent strip on keyboard
  addRoundedBox(keyboard, 0.357, 0.006, 0.012, 0.002, matBrass, 0, 0.005, -0.064, false);

  const keyGeo = new RoundedBoxGeometry(0.017, 0.011, 0.017, 2, 0.0025);
  const keyMat = new THREE.MeshStandardMaterial({ color: 0xffffff, roughness: 0.52, metalness: 0.05 });
  const rows = 5;
  const cols = 15;
  const keyMesh = new THREE.InstancedMesh(keyGeo, keyMat, rows * cols);
  keyMesh.castShadow = true;
  keyMesh.receiveShadow = true;
  const kDummy = new THREE.Object3D();
  const colDark = new THREE.Color(0x282f3e);
  const colMid = new THREE.Color(0x3a4357);
  const colAmber = new THREE.Color(0xe8a848);
  let kIdx = 0;
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      const isSpace = r === 4 && c >= 4 && c <= 9;
      const isKnob = r === 0 && c === 14;
      if (isSpace || isKnob) {
        kDummy.scale.set(0.0001, 0.0001, 0.0001);
        kDummy.position.set(0, 0, 0);
      } else {
        kDummy.scale.set(1, 1, 1);
        kDummy.position.set(-0.155 + c * 0.022, 0.014, -0.044 + r * 0.022);
      }
      kDummy.updateMatrix();
      keyMesh.setMatrixAt(kIdx, kDummy.matrix);
      const isAccent = (r === 0 && c === 0) || (r === 3 && c === 14);
      const isMod = c === 0 || c === 14 || r === 4;
      keyMesh.setColorAt(kIdx, isAccent ? colAmber : isMod ? colDark : colMid);
      kIdx++;
    }
  }
  keyboard.add(keyMesh);
  // 6.25u sculpted spacebar + machined brass 75% rotary volume encoder knob
  addRoundedBox(
    keyboard,
    0.128,
    0.011,
    0.017,
    0.0025,
    new THREE.MeshStandardMaterial({ color: 0x282f3e, roughness: 0.52, metalness: 0.05 }),
    -0.012,
    0.014,
    -0.044 + 4 * 0.022,
    true
  );
  const kbKnob = new THREE.Mesh(new THREE.CylinderGeometry(0.0086, 0.0094, 0.013, 20), matBrass);
  kbKnob.position.set(-0.155 + 14 * 0.022, 0.0155, -0.044);
  keyboard.add(kbKnob);

  // Sculpted Solid Walnut Keyboard Wrist Rest catching warm monitor light bar highlights
  const wristRest = addRoundedBox(interviewZone, 0.355, 0.015, 0.068, 0.006, matWalnut, -0.08, 0.761, 0.312, true);
  wristRest.rotation.x = 0.04;
  addContactShadow(interviewZone, 0.38, 0.09, -0.08, 0.757, 0.312, 0.36);

  // Sculpted Ergonomic Wireless Mouse (MX Master style: contoured shell, thumb wing, dual wheels, side buttons & DPI LED)
  const mouseGroup = new THREE.Group();
  mouseGroup.position.set(0.24, 0.756, 0.21);
  mouseGroup.rotation.y = -0.08;
  interviewZone.add(mouseGroup);
  const matMouseBody = new THREE.MeshPhysicalMaterial({
    color: 0x1a1e27,
    roughness: 0.44,
    metalness: 0.08,
    clearcoat: 0.22,
    clearcoatRoughness: 0.48,
  });
  // Main arched ergonomic palm shell
  const mouseShell = new THREE.Mesh(new THREE.CapsuleGeometry(0.025, 0.044, 12, 22), matMouseBody);
  mouseShell.rotation.x = Math.PI / 2;
  mouseShell.scale.set(1.16, 1.0, 0.68);
  mouseShell.position.set(0, 0.015, 0.004);
  mouseShell.castShadow = true;
  mouseShell.receiveShadow = true;
  mouseGroup.add(mouseShell);
  // Sculpted left thumb-rest skirt wing
  const thumbWing = addRoundedBox(mouseGroup, 0.014, 0.007, 0.046, 0.003, matMouseBody, -0.028, 0.005, 0.006, true);
  thumbWing.rotation.z = 0.22;
  // Split left/right click seam channel + recessed scroll-wheel well
  addRoundedBox(mouseGroup, 0.0014, 0.002, 0.032, 0.0005, new THREE.MeshStandardMaterial({ color: 0x07090d, roughness: 0.95 }), 0, 0.0315, -0.02, false);
  addRoundedBox(mouseGroup, 0.009, 0.004, 0.018, 0.002, new THREE.MeshStandardMaterial({ color: 0x0b0e14, roughness: 0.9 }), 0, 0.03, -0.018, false);
  // Machined metallic magnetic flywheel scroll wheel
  const scrollWheel = new THREE.Mesh(new THREE.CylinderGeometry(0.0065, 0.0065, 0.0052, 20), matBrushedAlum);
  scrollWheel.rotation.z = Math.PI / 2;
  scrollWheel.position.set(0, 0.032, -0.018);
  mouseGroup.add(scrollWheel);
  // Thumb horizontal metallic scroll wheel + forward/back side buttons + DPI micro-LED
  const thumbWheel = new THREE.Mesh(new THREE.CylinderGeometry(0.0036, 0.0036, 0.011, 14), matBrass);
  thumbWheel.rotation.x = Math.PI / 2;
  thumbWheel.position.set(-0.0265, 0.0155, -0.004);
  mouseGroup.add(thumbWheel);
  addRoundedBox(mouseGroup, 0.0022, 0.0042, 0.012, 0.0008, matSpaceBlackAlum, -0.0285, 0.014, 0.012, false);
  addRoundedBox(mouseGroup, 0.0022, 0.0042, 0.012, 0.0008, matSpaceBlackAlum, -0.0285, 0.014, 0.026, false);
  const mouseLed = new THREE.Mesh(
    new THREE.CircleGeometry(0.0015, 8),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.45, 2.0, 1.2) })
  );
  mouseLed.rotation.x = -Math.PI / 2;
  mouseLed.position.set(0, 0.0322, -0.002);
  mouseGroup.add(mouseLed);
  addContactShadow(interviewZone, 0.11, 0.145, 0.24, 0.757, 0.21, 0.48);

  // Coiled Braided Aviator Keyboard Cable + Gold GX16 Detachable Coupler across desk mat
  const coiledCable = new THREE.Mesh(
    new THREE.TubeGeometry(createCoiledCableCurve(), 140, 0.0032, 8, false),
    new THREE.MeshStandardMaterial({ color: 0x3b4252, roughness: 0.75, metalness: 0.15 })
  );
  coiledCable.castShadow = true;
  interviewZone.add(coiledCable);
  const aviatorCoupler = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0062, 0.0062, 0.036, 16),
    matBrushedAlum
  );
  aviatorCoupler.rotation.z = Math.PI / 2;
  aviatorCoupler.position.set(0.188, 0.766, 0.028);
  interviewZone.add(aviatorCoupler);
  const aviatorRing = new THREE.Mesh(
    new THREE.CylinderGeometry(0.007, 0.007, 0.007, 16),
    matBrass
  );
  aviatorRing.rotation.z = Math.PI / 2;
  aviatorRing.position.set(0.188, 0.766, 0.028);
  interviewZone.add(aviatorRing);

  // Pair of Studio Reference Monitors (Walnut & Spun-Copper Drivers) flanking the desk
  const makeSpeaker = (sx: number, rotY: number) => {
    const sp = new THREE.Group();
    sp.position.set(sx, 0.75, -0.28);
    sp.rotation.y = rotY;
    // Angled foam acoustic isolation pad
    addRoundedBox(sp, 0.135, 0.018, 0.165, 0.004, matDeskPad, 0, 0.009, 0, true);
    // Walnut cabinet enclosure
    addRoundedBox(sp, 0.132, 0.215, 0.16, 0.01, matWalnut, 0, 0.125, 0, true);
    // Matte acoustic front baffle
    addRoundedBox(sp, 0.116, 0.198, 0.01, 0.005, matAnodized, 0, 0.125, 0.078, false);
    // Sculpted rubber roll surround + shallow conical spun-copper woofer
    const wooferProfile = [
      new THREE.Vector2(0.01, 0.0005),
      new THREE.Vector2(0.031, 0.0038),
      new THREE.Vector2(0.0355, 0.0062),
      new THREE.Vector2(0.0395, 0.0038),
      new THREE.Vector2(0.041, 0.0002),
    ];
    const wooferConeGeo = new THREE.LatheGeometry(wooferProfile.slice(0, 2), 32);
    wooferConeGeo.rotateX(Math.PI / 2);
    const wooferCone = new THREE.Mesh(
      wooferConeGeo,
      new THREE.MeshStandardMaterial({ map: spunCopperTex, roughness: 0.28, metalness: 0.8 })
    );
    wooferCone.position.set(0, 0.088, 0.0832);
    sp.add(wooferCone);

    const surroundGeo = new THREE.LatheGeometry(wooferProfile.slice(1), 32);
    surroundGeo.rotateX(Math.PI / 2);
    const wooferSurround = new THREE.Mesh(surroundGeo, matAnodized);
    wooferSurround.position.set(0, 0.088, 0.0832);
    sp.add(wooferSurround);

    const dustCap = new THREE.Mesh(new THREE.SphereGeometry(0.011, 16, 10), matAnodized);
    dustCap.scale.set(1, 1, 0.48);
    dustCap.position.set(0, 0.088, 0.0836);
    sp.add(dustCap);

    // Acoustic flared tweeter waveguide + brass trim ring + silk dome + bass-reflex slot & amber LED
    const wgPts = [
      new THREE.Vector2(0.0135, 0.0004),
      new THREE.Vector2(0.019, 0.0022),
      new THREE.Vector2(0.0245, 0.0042),
      new THREE.Vector2(0.0255, 0.0002),
    ];
    const wgGeo = new THREE.LatheGeometry(wgPts, 28);
    wgGeo.rotateX(Math.PI / 2);
    const waveguide = new THREE.Mesh(wgGeo, matSpaceBlackAlum);
    waveguide.position.set(0, 0.172, 0.0832);
    sp.add(waveguide);

    const tweeterTrim = new THREE.Mesh(new THREE.TorusGeometry(0.0142, 0.001, 8, 24), matBrass);
    tweeterTrim.position.set(0, 0.172, 0.0846);
    sp.add(tweeterTrim);

    const tweeter = new THREE.Mesh(new THREE.SphereGeometry(0.0135, 16, 12), matAnodized);
    tweeter.scale.set(1, 1, 0.42);
    tweeter.position.set(0, 0.172, 0.0838);
    sp.add(tweeter);

    addRoundedBox(
      sp,
      0.072,
      0.009,
      0.0022,
      0.001,
      new THREE.MeshStandardMaterial({ color: 0x06080c, roughness: 0.96 }),
      0,
      0.036,
      0.0832,
      false
    );
    const spLed = new THREE.Mesh(
      new THREE.CircleGeometry(0.0018, 10),
      new THREE.MeshBasicMaterial({ color: new THREE.Color(2.0, 1.45, 0.65) })
    );
    spLed.position.set(0.045, 0.036, 0.084);
    sp.add(spLed);
    addContactShadow(sp, 0.19, 0.22, 0, 0.0015, 0, 0.45);
    desk.add(sp);
  };
  makeSpeaker(-0.56, 0.24);
  makeSpeaker(0.52, -0.26);

  reportProgress(64, 'room');
  await yieldToMain();
  if (disposed) return;

  // --- ZONE 2: INSTALL (Photorealistic Unibody Space-Black Laptop + Backlit Keys + USB-C + Brass Lamp) ---
  const installZone = new THREE.Group();
  desk.add(installZone);

  const laptop = new THREE.Group();
  laptop.position.set(0.88, 0.75, 0.08);
  laptop.rotation.y = -0.46;
  installZone.add(laptop);

  // Full-Grain Pebbled Saddle-Leather Desk Mat backed by real macro photographic WebP PBR maps
  const matSaddleLeather = new THREE.MeshPhysicalMaterial({
    map: laptopMatLeatherPbr.map,
    bumpMap: laptopMatLeatherPbr.bumpMap,
    bumpScale: 0.0042,
    roughnessMap: laptopMatLeatherPbr.roughnessMap,
    roughness: 0.78,
    metalness: 0.02,
    clearcoat: 0.14,
    clearcoatRoughness: 0.62,
  });
  loadPhotoPbr(
    '/textures/leather-stitched-albedo.webp',
    '/textures/leather-normal.webp',
    '/textures/leather-roughness.webp',
    1.0,
    1.0,
    0.72,
    [matSaddleLeather]
  );
  addRoundedBox(laptop, 0.442, 0.0052, 0.308, 0.0024, matSaddleLeather, 0, 0.0026, 0.004, false);

  // Sculpted Unibody Bead-Blasted Space-Black Aluminum Chassis (zero horizontal stripes!)
  await yieldToMain();
  if (disposed) return;
  addRoundedBox(laptop, 0.356, 0.013, 0.246, 0.005, matLaptopUnibody, 0, 0.012, 0, true);
  // Subtle lower tapered chassis lip + 4 tiny rubber feet
  addRoundedBox(laptop, 0.34, 0.004, 0.23, 0.002, matAnodized, 0, 0.006, 0, false);
  // Front thumb-open indent notch on palm rest
  addRoundedBox(laptop, 0.068, 0.004, 0.009, 0.002, matAnodized, 0, 0.0175, 0.121, false);
  // Precision side USB-C ports (left flank visible in close-up)
  addRoundedBox(laptop, 0.004, 0.0042, 0.012, 0.0015, matAnodized, -0.178, 0.012, -0.055, false);
  addRoundedBox(laptop, 0.004, 0.0042, 0.012, 0.0015, matAnodized, -0.178, 0.012, -0.036, false);

  // Recessed Brushed-Aluminum Desk Cable Grommet behind the laptop where the USB-C power cord drops cleanly
  const grommetRing = new THREE.Mesh(
    new THREE.CylinderGeometry(0.024, 0.024, 0.003, 24),
    matBrushedAlum
  );
  grommetRing.position.set(-0.22, 0.0015, -0.255);
  laptop.add(grommetRing);
  const grommetHole = new THREE.Mesh(
    new THREE.CylinderGeometry(0.018, 0.018, 0.0036, 20),
    new THREE.MeshStandardMaterial({ color: 0x090b10, roughness: 0.95 })
  );
  grommetHole.position.set(-0.22, 0.0016, -0.255);
  laptop.add(grommetHole);
  const grommetLip = new THREE.Mesh(new THREE.TorusGeometry(0.0195, 0.0016, 10, 28), matBrass);
  grommetLip.rotation.x = Math.PI / 2;
  grommetLip.position.set(-0.22, 0.0032, -0.255);
  laptop.add(grommetLip);

  // Braided USB-C Power Cable + Ribbed Strain-Relief Collar plugged directly into left port
  addRoundedBox(laptop, 0.022, 0.0075, 0.013, 0.0025, matBrushedAlum, -0.19, 0.012, -0.055, true);
  const strainPts = [
    new THREE.Vector2(0.0042, 0.0),
    new THREE.Vector2(0.004, 0.003),
    new THREE.Vector2(0.0031, 0.0042),
    new THREE.Vector2(0.0036, 0.0065),
    new THREE.Vector2(0.0029, 0.0078),
    new THREE.Vector2(0.0033, 0.0102),
    new THREE.Vector2(0.0026, 0.013),
  ];
  const strainCollar = new THREE.Mesh(
    new THREE.LatheGeometry(strainPts, 16),
    new THREE.MeshStandardMaterial({ color: 0x1a1e26, roughness: 0.78 })
  );
  strainCollar.rotation.z = Math.PI / 2;
  strainCollar.position.set(-0.201, 0.012, -0.055);
  laptop.add(strainCollar);
  const chargeLed = new THREE.Mesh(
    new THREE.SphereGeometry(0.0017, 8, 8),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.2, 1.45, 0.45) })
  );
  chargeLed.position.set(-0.186, 0.016, -0.055);
  laptop.add(chargeLed);
  const lapCableCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(-0.201, 0.012, -0.055),
    new THREE.Vector3(-0.238, 0.007, -0.072),
    new THREE.Vector3(-0.252, 0.0032, -0.15),
    new THREE.Vector3(-0.234, 0.0032, -0.228),
    new THREE.Vector3(-0.22, 0.002, -0.255),
    new THREE.Vector3(-0.22, -0.018, -0.255),
  ]);
  const lapCable = new THREE.Mesh(
    new THREE.TubeGeometry(lapCableCurve, 32, 0.0025, 8, false),
    new THREE.MeshStandardMaterial({ color: 0x222630, roughness: 0.82, metalness: 0.1 })
  );
  lapCable.castShadow = true;
  laptop.add(lapCable);

  // Recessed Matte-Black Keyboard Well + Warm Subtle Under-Key Backlight Plane
  addRoundedBox(laptop, 0.284, 0.0025, 0.12, 0.002, new THREE.MeshStandardMaterial({ color: 0x0a0d13, roughness: 0.94 }), 0, 0.0174, -0.025, false);
  const kbBacklight = new THREE.Mesh(
    new THREE.PlaneGeometry(0.274, 0.112),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.62, 0.54, 0.42), transparent: true, opacity: 0.28 })
  );
  kbBacklight.rotation.x = -Math.PI / 2;
  kbBacklight.position.set(0, 0.01875, -0.025);
  laptop.add(kbBacklight);

  // Authentic 6-Row ANSI 3D Sculpted Backlit Keyboard (78 individual UV-mapped 3D keycaps merged into 1 draw call!)
  const lapKb = createLaptopKeyboardTextures(maxAniso);
  trackTex(lapKb.map);
  trackTex(lapKb.emissiveMap);

  const kbW = 0.276;
  const kbD = 0.114;
  const kbZCenter = -0.025;
  const lapKPos: number[] = [];
  const lapKUv: number[] = [];
  const lapKIdx: number[] = [];
  const pushQuad = (
    p0: [number, number, number],
    p1: [number, number, number],
    p2: [number, number, number],
    p3: [number, number, number],
    uv0: [number, number],
    uv1: [number, number],
    uv2: [number, number],
    uv3: [number, number]
  ) => {
    const base = lapKPos.length / 3;
    lapKPos.push(...p0, ...p1, ...p2, ...p3);
    lapKUv.push(...uv0, ...uv1, ...uv2, ...uv3);
    lapKIdx.push(base, base + 1, base + 2, base, base + 2, base + 3);
  };

  for (const k of lapKb.keys) {
    const x0 = (k.u - 0.5) * kbW;
    const x1 = (k.u + k.uw - 0.5) * kbW;
    const z0 = (k.v - 0.5) * kbD + kbZCenter;
    const z1 = (k.v + k.vh - 0.5) * kbD + kbZCenter;
    const inset = 0.00075;
    const x0i = x0 + inset;
    const x1i = x1 - inset;
    const z0i = z0 + inset;
    const z1i = z1 - inset;
    const y0 = 0.0187;
    const y1 = k.isFn ? 0.0206 : 0.0211;

    const u0 = k.u;
    const u1 = k.u + k.uw;
    const vTop = 1 - k.v;
    const vBot = 1 - (k.v + k.vh);
    const sideUv: [number, number] = [0.004, 0.996];

    // Sculpted top face with exact backlit legend UVs (+Y normal)
    pushQuad(
      [x0i, y1, z0i],
      [x0i, y1, z1i],
      [x1i, y1, z1i],
      [x1i, y1, z0i],
      [u0, vTop],
      [u0, vBot],
      [u1, vBot],
      [u1, vTop]
    );
    // 4 tapered matte keycap skirt walls
    pushQuad([x0i, y1, z1i], [x0, y0, z1], [x1, y0, z1], [x1i, y1, z1i], sideUv, sideUv, sideUv, sideUv);
    pushQuad([x1i, y1, z0i], [x1, y0, z0], [x0, y0, z0], [x0i, y1, z0i], sideUv, sideUv, sideUv, sideUv);
    pushQuad([x0i, y1, z0i], [x0, y0, z0], [x0, y0, z1], [x0i, y1, z1i], sideUv, sideUv, sideUv, sideUv);
    pushQuad([x1i, y1, z1i], [x1, y0, z1], [x1, y0, z0], [x1i, y1, z0i], sideUv, sideUv, sideUv, sideUv);
  }

  const lapKeyDeckGeo = new THREE.BufferGeometry();
  lapKeyDeckGeo.setAttribute('position', new THREE.Float32BufferAttribute(lapKPos, 3));
  lapKeyDeckGeo.setAttribute('uv', new THREE.Float32BufferAttribute(lapKUv, 2));
  lapKeyDeckGeo.setIndex(lapKIdx);
  lapKeyDeckGeo.computeVertexNormals();

  const lapKeyDeck = new THREE.Mesh(
    lapKeyDeckGeo,
    new THREE.MeshStandardMaterial({
      map: lapKb.map,
      emissiveMap: lapKb.emissiveMap,
      emissive: new THREE.Color(0xfff1dc),
      emissiveIntensity: 0.72,
      roughness: 0.62,
      metalness: 0.08,
    })
  );
  laptop.add(lapKeyDeck);

  // Twin Laser-Drilled Micro-Perforated Speaker Grille Strips flanking keyboard
  [-0.157, 0.157].forEach((gx) => {
    addRoundedBox(
      laptop,
      0.018,
      0.0012,
      0.114,
      0.0005,
      matSpeakerGrille,
      gx,
      0.0183,
      -0.025,
      false
    );
  });

  // Metallic Hardware & Warranty Foil Stickers on Palm Rest (Valkyrie Core X9, Aether NPU, NovaTech 3Y Care)
  const makePalmBadge = (
    kind: 'cpu' | 'npu' | 'warranty',
    w: number,
    h: number,
    x: number,
    z: number,
    rotY: number
  ) => {
    const bTex = trackTex(createLaptopBadgeTexture(kind, maxAniso));
    const badge = new THREE.Mesh(
      new THREE.PlaneGeometry(w, h),
      new THREE.MeshPhysicalMaterial({
        map: bTex,
        transparent: true,
        roughness: 0.34,
        metalness: 0.52,
        clearcoat: 0.24,
        clearcoatRoughness: 0.28,
        polygonOffset: true,
        polygonOffsetFactor: -2,
      })
    );
    badge.rotation.x = -Math.PI / 2;
    badge.rotation.z = rotY;
    badge.position.set(x, 0.01872, z);
    laptop.add(badge);
  };
  makePalmBadge('cpu', 0.0185, 0.0185, -0.145, 0.091, 0.012);
  makePalmBadge('npu', 0.0185, 0.0185, -0.123, 0.091, -0.008);
  makePalmBadge('warranty', 0.029, 0.013, 0.132, 0.094, 0.006);

  // Precision Etched Dark-Glass Force-Touch Trackpad with razor-thin machined chamfer frame
  addRoundedBox(laptop, 0.116, 0.0016, 0.072, 0.002, matAnodized, 0, 0.0178, 0.074, false);
  addRoundedBox(
    laptop,
    0.112,
    0.0017,
    0.068,
    0.002,
    new THREE.MeshPhysicalMaterial({
      color: 0x1e222b,
      roughness: 0.38,
      metalness: 0.34,
      clearcoat: 0.22,
      clearcoatRoughness: 0.32,
    }),
    0,
    0.0181,
    0.074,
    false
  );
  addContactShadow(laptop, 0.48, 0.35, 0, 0.0012, 0.004, 0.52);

  // Cylindrical Machined Aluminum Hinge Barrel + Clutch Caps + 12 Instanced Rear Thermal Vents
  const hingeBarrel = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0068, 0.0068, 0.236, 16),
    matAnodized
  );
  hingeBarrel.rotation.z = Math.PI / 2;
  hingeBarrel.position.set(0, 0.0185, -0.116);
  laptop.add(hingeBarrel);
  [-0.124, 0.124].forEach((hx) => {
    const cap = new THREE.Mesh(new THREE.CylinderGeometry(0.0071, 0.0071, 0.012, 16), matSpaceBlackAlum);
    cap.rotation.z = Math.PI / 2;
    cap.position.set(hx, 0.0185, -0.116);
    laptop.add(cap);
  });
  const ventInst = new THREE.InstancedMesh(
    new THREE.BoxGeometry(0.014, 0.0022, 0.004),
    new THREE.MeshStandardMaterial({ color: 0x090b10, roughness: 0.95 }),
    12
  );
  const vDummy = new THREE.Object3D();
  for (let i = 0; i < 12; i++) {
    vDummy.position.set(-0.099 + i * 0.018, 0.0158, -0.1225);
    vDummy.updateMatrix();
    ventInst.setMatrixAt(i, vDummy.matrix);
  }
  laptop.add(ventInst);

  // Hinged Ultra-Thin Aluminum Display Lid (angled 106 deg) + perimeter rubber gasket
  const lidPivot = new THREE.Group();
  lidPivot.position.set(0, 0.019, -0.118);
  lidPivot.rotation.x = -0.22;
  laptop.add(lidPivot);
  const gasketMat = new THREE.MeshStandardMaterial({ color: 0x10131a, roughness: 0.85 });
  addRoundedBox(lidPivot, 0.352, 0.0022, 0.0018, 0.0005, gasketMat, 0, 0.2335, 0.0042, false);
  addRoundedBox(lidPivot, 0.352, 0.0022, 0.0018, 0.0005, gasketMat, 0, 0.0035, 0.0042, false);
  addRoundedBox(lidPivot, 0.0022, 0.232, 0.0018, 0.0005, gasketMat, -0.175, 0.118, 0.0042, false);
  addRoundedBox(lidPivot, 0.0022, 0.232, 0.0018, 0.0005, gasketMat, 0.175, 0.118, 0.0042, false);

  // Outer bead-blasted Space-Black aluminum shell + dark glossy front glass bezel
  addRoundedBox(lidPivot, 0.356, 0.236, 0.0072, 0.0035, matLaptopUnibody, 0, 0.118, 0, true);
  addRoundedBox(
    lidPivot,
    0.348,
    0.228,
    0.002,
    0.002,
    new THREE.MeshStandardMaterial({ color: 0x0b0d12, roughness: 0.22, metalness: 0.1 }),
    0,
    0.118,
    0.0034,
    false
  );
  // Precision Laptop Webcam Module (glass pill + machined lens ring + sapphire optics + dual mic pinholes + privacy dot)
  addRoundedBox(lidPivot, 0.048, 0.0095, 0.0015, 0.0015, matAnodized, 0, 0.2245, 0.0047, false);
  const lapCamRing = new THREE.Mesh(
    new THREE.RingGeometry(0.0022, 0.003, 18),
    new THREE.MeshStandardMaterial({ color: 0x3b4454, roughness: 0.35, metalness: 0.8 })
  );
  lapCamRing.position.set(0, 0.2245, 0.0056);
  lidPivot.add(lapCamRing);
  const lapCamLens = new THREE.Mesh(
    new THREE.CircleGeometry(0.0022, 16),
    new THREE.MeshPhysicalMaterial({ color: 0x162844, roughness: 0.1, metalness: 0.2, clearcoat: 1.0 })
  );
  lapCamLens.position.set(0, 0.2245, 0.00565);
  lidPivot.add(lapCamLens);
  const lapCamPrivacy = new THREE.Mesh(
    new THREE.CircleGeometry(0.0008, 10),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.32, 1.35, 0.62) })
  );
  lapCamPrivacy.position.set(0.007, 0.2245, 0.00565);
  lidPivot.add(lapCamPrivacy);
  [-0.014, 0.014].forEach((mx) => {
    const micHole = new THREE.Mesh(
      new THREE.CircleGeometry(0.00075, 10),
      new THREE.MeshBasicMaterial({ color: 0x05070a })
    );
    micHole.position.set(mx, 0.2245, 0.00565);
    lidPivot.add(micHole);
  });

  // Understated metallic brand wordmark centered on lower display chin ("NOVABOOK PRO")
  const chinTex = trackTex(createLaptopBrandChinTexture(maxAniso));
  const chinLogo = new THREE.Mesh(
    new THREE.PlaneGeometry(0.072, 0.009),
    new THREE.MeshBasicMaterial({ map: chinTex, transparent: true, opacity: 0.78 })
  );
  chinLogo.position.set(0, 0.0095, 0.0051);
  lidPivot.add(chinLogo);

  const laptopInstaller = createLaptopInstallerTexture(maxAniso);
  trackTex(laptopInstaller.texture);
  const laptopScreen = new THREE.Mesh(
    new THREE.PlaneGeometry(0.334, 0.205),
    new THREE.MeshStandardMaterial({
      color: 0x000000,
      emissiveMap: laptopInstaller.texture,
      emissive: 0xffffff,
      emissiveIntensity: 0.82,
      roughness: 0.82,
      metalness: 0.0,
    })
  );
  laptopScreen.position.set(0, 0.1195, 0.0049);
  lidPivot.add(laptopScreen);

  // Precision Matte Gunmetal Swivel USB 3.2 Flash Drive resting cleanly on bare walnut
  const usbGroup = new THREE.Group();
  usbGroup.position.set(0.62, 0.75, 0.28);
  usbGroup.rotation.y = 0.44;
  installZone.add(usbGroup);

  const matUsbDark = new THREE.MeshStandardMaterial({
    color: 0x202530,
    roughness: 0.62,
    metalness: 0.72,
  });
  const matUsbPortCavity = new THREE.MeshStandardMaterial({
    color: 0x090b10,
    roughness: 0.92,
  });
  const matUsbBlueTongue = new THREE.MeshStandardMaterial({
    color: 0x1d5bbf,
    roughness: 0.55,
    metalness: 0.12,
  });

  // Main low-profile bead-blasted gunmetal body (lifted slightly so swivel frame rests flush at y=0)
  addRoundedBox(usbGroup, 0.052, 0.0086, 0.0185, 0.0022, matUsbDark, -0.006, 0.0058, 0, true);
  // 3 machined tactile grip grooves on top face
  [-0.018, -0.013, -0.008].forEach((gx) => {
    addRoundedBox(usbGroup, 0.0018, 0.0008, 0.0125, 0.0003, matAnodized, gx, 0.0102, 0, false);
  });
  // Recessed satin brass brand inlay strip + micro pinhole LED
  addRoundedBox(usbGroup, 0.014, 0.0007, 0.007, 0.0002, matBrass, 0.006, 0.0102, 0, false);
  const usbLed = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0009, 0.0009, 0.0008, 10),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(1.4, 0.92, 0.36) })
  );
  usbLed.position.set(-0.025, 0.0102, 0);
  usbGroup.add(usbLed);

  // Articulated U-shaped matte brushed metal swivel guard (angled slightly open, flush on desk)
  const swivelPivot = new THREE.Group();
  swivelPivot.position.set(-0.006, 0.0058, 0);
  swivelPivot.rotation.y = -0.22;
  usbGroup.add(swivelPivot);
  addRoundedBox(swivelPivot, 0.036, 0.0014, 0.0205, 0.0005, matSpaceBlackAlum, -0.014, 0.0051, 0, false);
  addRoundedBox(swivelPivot, 0.036, 0.0014, 0.0205, 0.0005, matSpaceBlackAlum, -0.014, -0.0049, 0, false);
  addRoundedBox(swivelPivot, 0.003, 0.0114, 0.0205, 0.001, matSpaceBlackAlum, -0.032, 0.0001, 0, true);
  // Satin brass pivot rivet on top of swivel
  const usbRivet = new THREE.Mesh(new THREE.CylinderGeometry(0.0036, 0.0036, 0.0016, 16), matBrass);
  usbRivet.position.set(0, 0.0055, 0);
  swivelPivot.add(usbRivet);

  // Authentic USB-A 3.2 metal connector shell + 2 square latch holes + sapphire-blue tongue
  addRoundedBox(usbGroup, 0.0155, 0.0054, 0.0124, 0.0006, matBrushedAlum, 0.0265, 0.0058, 0, true);
  [-0.003, 0.003].forEach((hz) => {
    addRoundedBox(usbGroup, 0.0032, 0.0008, 0.0028, 0.0002, matUsbPortCavity, 0.028, 0.0086, hz, false);
  });
  addRoundedBox(usbGroup, 0.0014, 0.0038, 0.0102, 0.0003, matUsbPortCavity, 0.0341, 0.0058, 0, false);
  addRoundedBox(usbGroup, 0.0016, 0.0014, 0.0094, 0.0002, matUsbBlueTongue, 0.0342, 0.0066, 0, false);

  // Subtle matte gunmetal keyring loop at rear of swivel
  const usbLoop = new THREE.Mesh(new THREE.TorusGeometry(0.0068, 0.0013, 8, 18), matAnodized);
  usbLoop.rotation.x = Math.PI / 2;
  usbLoop.position.set(-0.044, 0.0058, 0.002);
  usbGroup.add(usbLoop);
  addContactShadow(usbGroup, 0.105, 0.042, 0.002, 0.0012, 0, 0.45);

  // Upgraded Two-Piece Premium Wireless Earbuds Charging Case ("AURA") resting cleanly on walnut
  const earbudsCase = new THREE.Group();
  earbudsCase.position.set(0.82, 0.75, 0.34);
  earbudsCase.rotation.y = -0.34;
  installZone.add(earbudsCase);

  const matEarbudsShell = new THREE.MeshPhysicalMaterial({
    color: 0x222732,
    roughness: 0.74,
    metalness: 0.14,
    clearcoat: 0.08,
    clearcoatRoughness: 0.55,
  });
  loadPhotoPbr(
    '/textures/anodized-albedo.webp',
    '/textures/anodized-normal.webp',
    '/textures/anodized-roughness.webp',
    2.4,
    2.4,
    0.32,
    [matEarbudsShell]
  );

  // Sculpted lower pebble body + inset recessed parting groove + flush upper clamshell lid
  addRoundedBox(earbudsCase, 0.058, 0.0152, 0.042, 0.0062, matEarbudsShell, 0, 0.0076, 0, true);
  // Inset dark precision parting groove (flush inside silhouette — zero overhang)
  addRoundedBox(earbudsCase, 0.0548, 0.0024, 0.0388, 0.0052, matUsbPortCavity, 0, 0.0154, 0, false);
  // Separate upper hinged clamshell lid matching exact footprint
  addRoundedBox(earbudsCase, 0.0578, 0.0092, 0.0418, 0.0044, matEarbudsShell, 0, 0.0201, 0, true);

  // Subtle recessed front thumb-open lip chamfer + satin brass micro-accent
  addRoundedBox(earbudsCase, 0.018, 0.0018, 0.0018, 0.0005, matUsbPortCavity, 0, 0.0156, 0.0202, false);
  addRoundedBox(earbudsCase, 0.016, 0.0009, 0.0012, 0.0003, matBrass, 0, 0.0164, 0.0205, false);

  // Subtle embossed AURA monogram decal centered on top of lid
  const budsLidTex = trackTex(createEarbudsLidTexture(maxAniso));
  const budsLidDecal = new THREE.Mesh(
    new THREE.PlaneGeometry(0.024, 0.024),
    new THREE.MeshBasicMaterial({ map: budsLidTex, transparent: true, opacity: 0.85 })
  );
  budsLidDecal.rotation.x = -Math.PI / 2;
  budsLidDecal.position.set(0, 0.0248, 0);
  earbudsCase.add(budsLidDecal);

  // Flush brushed-aluminum rear hinge bar
  addRoundedBox(earbudsCase, 0.027, 0.0046, 0.0024, 0.0009, matBrushedAlum, 0, 0.0158, -0.0208, false);

  // Recessed front charging LED diffuser pinhole (dark bezel + flush soft emerald lens)
  const budsLedCollar = new THREE.Mesh(new THREE.RingGeometry(0.001, 0.0017, 14), matUsbPortCavity);
  budsLedCollar.position.set(0, 0.0108, 0.0211);
  earbudsCase.add(budsLedCollar);
  const budsLed = new THREE.Mesh(
    new THREE.CircleGeometry(0.001, 12),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.36, 1.48, 0.72) })
  );
  budsLed.position.set(0, 0.0108, 0.02115);
  earbudsCase.add(budsLed);

  // Side metallic lanyard loop anchor (right flank) + visible USB-C charging port (left-front flank)
  addRoundedBox(earbudsCase, 0.0014, 0.0075, 0.0036, 0.0006, matBrushedAlum, 0.0289, 0.0095, 0.002, false);
  [-0.0018, 0.0018].forEach((ly) => {
    const hole = new THREE.Mesh(new THREE.CircleGeometry(0.0007, 10), matUsbPortCavity);
    hole.rotation.y = Math.PI / 2;
    hole.position.set(0.0297, 0.0095 + ly, 0.002);
    earbudsCase.add(hole);
  });
  // Left-flank recessed USB-C port bezel + dark cavity
  addRoundedBox(earbudsCase, 0.0012, 0.0036, 0.0094, 0.0008, matBrushedAlum, -0.0289, 0.0062, 0.002, false);
  addRoundedBox(earbudsCase, 0.0014, 0.002, 0.0072, 0.0005, matUsbPortCavity, -0.0291, 0.0062, 0.002, false);

  addContactShadow(earbudsCase, 0.082, 0.068, 0, 0.0012, 0, 0.5);

  // Ribbed Aluminum Pocket NVMe SSD Drive resting cleanly on walnut between desk mat and laptop pad
  const ssdGroup = new THREE.Group();
  ssdGroup.position.set(0.56, 0.75, 0.13);
  ssdGroup.rotation.y = 0.34;
  installZone.add(ssdGroup);
  addRoundedBox(ssdGroup, 0.098, 0.014, 0.054, 0.004, matSpaceBlackAlum, 0, 0.007, 0, true);
  // 7 precision-milled cooling heatsink ribs (single InstancedMesh = -6 draw calls!) + recessed USB-C port
  const ssdFinInst = new THREE.InstancedMesh(
    new RoundedBoxGeometry(0.076, 0.0022, 0.0032, 1, 0.0006),
    matBrushedAlum,
    7
  );
  const fDummy = new THREE.Object3D();
  for (let i = 0; i < 7; i++) {
    fDummy.position.set(-0.004, 0.0145, -0.018 + i * 0.006);
    fDummy.updateMatrix();
    ssdFinInst.setMatrixAt(i, fDummy.matrix);
  }
  ssdGroup.add(ssdFinInst);
  // Brushed-brass chamfered connector end-cap + recessed USB-C port + micro sky-blue activity LED
  addRoundedBox(ssdGroup, 0.009, 0.0142, 0.0542, 0.002, matBrass, 0.046, 0.007, 0, false);
  addRoundedBox(
    ssdGroup,
    0.0012,
    0.0034,
    0.0105,
    0.0008,
    new THREE.MeshStandardMaterial({ color: 0x07090d, roughness: 0.95 }),
    0.0507,
    0.007,
    0,
    false
  );
  const ssdLed = new THREE.Mesh(
    new THREE.SphereGeometry(0.0019, 8, 8),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.45, 1.85, 2.5) })
  );
  ssdLed.position.set(0.036, 0.0144, 0.018);
  ssdGroup.add(ssdLed);
  addContactShadow(ssdGroup, 0.13, 0.082, 0, 0.0015, 0, 0.42);

  // Sculpted Architect Brass Desk Lamp (weighted stepped base + tactile switch + seamless brass socket + spun-gold inner dome)
  const deskLamp = new THREE.Group();
  deskLamp.position.set(1.16, 0.75, -0.28);
  deskLamp.rotation.y = -0.58;
  desk.add(deskLamp);

  const dlBase = new THREE.Mesh(new THREE.CylinderGeometry(0.088, 0.104, 0.024, 36), matAnodized);
  dlBase.position.y = 0.012;
  dlBase.castShadow = true;
  dlBase.receiveShadow = true;
  deskLamp.add(dlBase);
  // Machined brass base collar & tactile brass power toggle button
  const dlCollar = new THREE.Mesh(new THREE.CylinderGeometry(0.024, 0.028, 0.016, 24), matBrass);
  dlCollar.position.y = 0.028;
  deskLamp.add(dlCollar);
  const dlSwitch = new THREE.Mesh(new THREE.CylinderGeometry(0.006, 0.006, 0.009, 16), matBrass);
  dlSwitch.position.set(-0.048, 0.026, 0.046);
  deskLamp.add(dlSwitch);
  // Braided fabric cord exiting rear of weighted base
  const lampCordCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0.095, 0.008, -0.025),
    new THREE.Vector3(0.145, 0.0035, -0.085),
    new THREE.Vector3(0.175, 0.003, -0.155),
    new THREE.Vector3(0.185, -0.038, -0.185),
  ]);
  deskLamp.add(
    new THREE.Mesh(
      new THREE.TubeGeometry(lampCordCurve, 22, 0.0026, 8, false),
      new THREE.MeshStandardMaterial({ color: 0x26221e, roughness: 0.92 })
    )
  );
  addContactShadow(deskLamp, 0.27, 0.27, 0, 0.0015, 0, 0.54);

  const lampTip = new THREE.Vector3(-0.275, 0.495, 0.165);
  const lampArcCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.032, 0),
    new THREE.Vector3(-0.015, 0.31, -0.01),
    new THREE.Vector3(-0.11, 0.525, 0.06),
    new THREE.Vector3(-0.23, 0.535, 0.14),
    lampTip,
  ]);
  const lampStem = new THREE.Mesh(new THREE.TubeGeometry(lampArcCurve, 40, 0.0085, 16, false), matBrass);
  lampStem.castShadow = true;
  deskLamp.add(lampStem);

  // Seamless Head Group centered right at the brass stem tip (zero gap/kink!)
  const dlHead = new THREE.Group();
  dlHead.position.copy(lampTip);
  dlHead.rotation.set(0.08, 0, 0.14);
  deskLamp.add(dlHead);

  // Knurled brass socket finial joining stem cleanly to shade apex
  const dlFinial = new THREE.Mesh(new THREE.CylinderGeometry(0.018, 0.022, 0.028, 24), matBrass);
  dlFinial.position.y = -0.006;
  dlHead.add(dlFinial);

  // Smooth 48-segment spun matte-black outer aluminum dome shade (bottom-to-top for outward normals!)
  const shadeOuterPts = [
    new THREE.Vector2(0.114, -0.106),
    new THREE.Vector2(0.095, -0.064),
    new THREE.Vector2(0.057, -0.026),
    new THREE.Vector2(0.02, -0.014),
  ];
  const dlShadeOuter = new THREE.Mesh(
    new THREE.LatheGeometry(shadeOuterPts, 48),
    new THREE.MeshPhysicalMaterial({
      color: 0x161a22,
      bumpMap: brushedMetalPbr.bumpMap,
      bumpScale: 0.001,
      roughness: 0.3,
      metalness: 0.76,
      clearcoat: 0.25,
      clearcoatRoughness: 0.34,
      side: THREE.FrontSide,
    })
  );
  dlHead.add(dlShadeOuter);

  // Warm Spun-Gold Reflective Inner Dome Liner (top-to-bottom for inward-facing normals strictly inside the shade!)
  const shadeInnerPts = [
    new THREE.Vector2(0.018, -0.018),
    new THREE.Vector2(0.053, -0.029),
    new THREE.Vector2(0.09, -0.065),
    new THREE.Vector2(0.111, -0.105),
  ];
  const dlShadeInner = new THREE.Mesh(
    new THREE.LatheGeometry(shadeInnerPts, 48),
    new THREE.MeshStandardMaterial({
      color: 0xd9a24c,
      emissive: 0xff9f40,
      emissiveIntensity: 0.48,
      roughness: 0.32,
      metalness: 0.85,
      side: THREE.FrontSide,
    })
  );
  dlHead.add(dlShadeInner);

  // Frosted warm tungsten Edison globe bulb + swivel brass thumbscrew + rolled brass lower rim
  const dlBulb = new THREE.Mesh(new THREE.SphereGeometry(0.029, 20, 14), matWarmBulb);
  dlBulb.position.set(0, -0.072, 0);
  dlHead.add(dlBulb);
  const yokeAxle = new THREE.Mesh(new THREE.CylinderGeometry(0.0036, 0.0036, 0.032, 12), matAnodized);
  yokeAxle.rotation.x = Math.PI / 2;
  yokeAxle.position.set(0, 0.004, 0);
  dlHead.add(yokeAxle);
  const thumbScrew = new THREE.Mesh(new THREE.CylinderGeometry(0.0095, 0.0095, 0.0065, 20), matBrass);
  thumbScrew.rotation.x = Math.PI / 2;
  thumbScrew.position.set(0, 0.004, 0.017);
  dlHead.add(thumbScrew);
  const shadeRim = new THREE.Mesh(new THREE.TorusGeometry(0.1135, 0.0022, 10, 48), matBrass);
  shadeRim.rotation.x = Math.PI / 2;
  shadeRim.position.y = -0.106;
  dlHead.add(shadeRim);

  reportProgress(70, 'room');
  await yieldToMain();
  if (disposed) return;

  // --- ZONE 3: GITHUB (Vertical 24" Code Monitor + Studio Headphones on Walnut Stand) ---
  const githubZone = new THREE.Group();
  desk.add(githubZone);

  const sideMonitor = new THREE.Group();
  sideMonitor.position.set(-0.91, 0.75, -0.08);
  sideMonitor.rotation.y = 0.44;
  githubZone.add(sideMonitor);

  addRoundedBox(sideMonitor, 0.2, 0.018, 0.16, 0.005, matAnodized, 0, 0.009, -0.03, true);
  addRoundedBox(sideMonitor, 0.042, 0.36, 0.036, 0.006, matAnodized, 0, 0.19, -0.055, true);
  addRoundedBox(sideMonitor, 0.355, 0.575, 0.026, 0.007, matAnodized, 0, 0.38, 0, true);
  addContactShadow(sideMonitor, 0.26, 0.22, 0, 0.0015, -0.03, 0.48);

  const githubTex = trackTex(createGithubScreenTexture(maxAniso));
  const githubScreen = new THREE.Mesh(
    new THREE.PlaneGeometry(0.33, 0.545),
    new THREE.MeshStandardMaterial({
      map: githubTex,
      emissiveMap: githubTex,
      emissive: 0xffffff,
      emissiveIntensity: 0.82,
      roughness: 0.18,
    })
  );
  githubScreen.position.set(0, 0.38, 0.014);
  sideMonitor.add(githubScreen);

  // Studio Headphones on Curved Walnut & Brass Stand
  const hpStand = new THREE.Group();
  hpStand.position.set(-1.14, 0.75, 0.26);
  hpStand.rotation.y = 0.55;
  githubZone.add(hpStand);

  const hpBase = new THREE.Mesh(new THREE.CylinderGeometry(0.068, 0.072, 0.016, 24), matWalnut);
  hpBase.position.y = 0.008;
  hpBase.castShadow = true;
  hpStand.add(hpBase);
  const hpPost = new THREE.Mesh(new THREE.CylinderGeometry(0.007, 0.008, 0.25, 12), matBrass);
  hpPost.position.y = 0.135;
  hpPost.castShadow = true;
  hpStand.add(hpPost);
  // Headphone arch
  const hpBand = new THREE.Mesh(new THREE.TorusGeometry(0.078, 0.012, 12, 28, Math.PI), matAnodized);
  hpBand.position.set(0, 0.185, 0);
  hpBand.castShadow = true;
  hpStand.add(hpBand);
  // Earcups
  [-0.078, 0.078].forEach((ex) => {
    const cup = new THREE.Mesh(new THREE.CylinderGeometry(0.04, 0.04, 0.032, 20), matAnodized);
    cup.rotation.z = Math.PI / 2;
    cup.position.set(ex, 0.15, 0);
    cup.castShadow = true;
    hpStand.add(cup);
    const pad = new THREE.Mesh(new THREE.TorusGeometry(0.034, 0.011, 10, 20), matDeskPad);
    pad.rotation.y = Math.PI / 2;
    pad.position.set(ex * 0.82, 0.15, 0);
    hpStand.add(pad);
  });
  addContactShadow(hpStand, 0.18, 0.18, 0, 0.0015, 0, 0.42);

  // Compact Anodized Aluminum Mini-Workstation tucked neatly beneath vertical GitHub monitor
  const miniPc = new THREE.Group();
  miniPc.position.set(-0.96, 0.75, 0.05);
  miniPc.rotation.y = 0.28;
  githubZone.add(miniPc);
  addRoundedBox(miniPc, 0.17, 0.072, 0.17, 0.014, matSpaceBlackAlum, 0, 0.04, 0, true);
  addRoundedBox(miniPc, 0.15, 0.008, 0.15, 0.004, matAnodized, 0, 0.004, 0, false);
  const pcLed = new THREE.Mesh(
    new THREE.SphereGeometry(0.0028, 8, 8),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.0, 1.8, 1.4) })
  );
  pcLed.position.set(0.06, 0.025, 0.086);
  miniPc.add(pcLed);
  addContactShadow(miniPc, 0.22, 0.22, 0, 0.0015, 0, 0.46);

  // Vertical side monitor stays as authentic studio decor (GitHub page removed per user request)

  // Upgraded Contoured Studio Ergonomic Chair (angled invitingly out from desk)
  const chair = new THREE.Group();
  chair.position.set(-1.12, 0, -0.66);
  chair.rotation.y = 0.64;
  room.add(chair);

  const piston = new THREE.Mesh(new THREE.CylinderGeometry(0.026, 0.03, 0.34, 16), matAnodized);
  piston.position.y = 0.24;
  chair.add(piston);
  for (let i = 0; i < 5; i++) {
    const a = (i / 5) * Math.PI * 2;
    const spoke = addRoundedBox(chair, 0.032, 0.024, 0.32, 0.006, matBrushedAlum, Math.sin(a) * 0.15, 0.07, Math.cos(a) * 0.15, true);
    spoke.rotation.y = a;
    const wheel = new THREE.Mesh(new THREE.CylinderGeometry(0.026, 0.026, 0.028, 12), matAnodized);
    wheel.rotation.z = Math.PI / 2;
    wheel.position.set(Math.sin(a) * 0.29, 0.028, Math.cos(a) * 0.29);
    chair.add(wheel);
  }
  // Contoured waterfall seat + rear brushed aluminum spine
  addRoundedBox(chair, 0.52, 0.082, 0.49, 0.036, matChairFabric, 0, 0.45, 0, true);
  const spineCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.41, 0.08),
    new THREE.Vector3(0, 0.46, 0.27),
    new THREE.Vector3(0, 0.78, 0.28),
    new THREE.Vector3(0, 1.06, 0.24),
  ]);
  const chairSpine = new THREE.Mesh(new THREE.TubeGeometry(spineCurve, 24, 0.018, 10, false), matBrushedAlum);
  chairSpine.castShadow = true;
  chair.add(chairSpine);

  const backrest = addRoundedBox(chair, 0.46, 0.52, 0.068, 0.032, matChairFabric, 0, 0.77, 0.22, true);
  backrest.rotation.x = 0.09;
  // Sculpted headrest cushion
  const headrest = addRoundedBox(chair, 0.28, 0.14, 0.065, 0.03, matChairFabric, 0, 1.11, 0.21, true);
  headrest.rotation.x = 0.18;
  // Armrests
  [-0.275, 0.275].forEach((ax) => {
    addRoundedBox(chair, 0.048, 0.026, 0.26, 0.01, matAnodized, ax, 0.62, 0.02, true);
    addRoundedBox(chair, 0.022, 0.16, 0.024, 0.006, matBrushedAlum, ax, 0.53, 0.02, false);
  });
  addContactShadow(chair, 0.78, 0.78, 0, 0.003, 0, 0.52);

  // ---------------------------------------------------------------------------
  // 3. ZONE 4: AUTHORS & CONTACTS (Walnut Credenza + Smartphone + Espresso + VNTU Prints)
  // ---------------------------------------------------------------------------
  await yieldToMain();
  if (disposed) return;
  const authorsZone = new THREE.Group();
  room.add(authorsZone);

  const credenza = new THREE.Group();
  credenza.position.set(1.94, 0, -2.14);
  authorsZone.add(credenza);

  // Credenza cabinet body (top at y = 0.78)
  addRoundedBox(credenza, 1.72, 0.56, 0.52, 0.012, matWalnut, 0, 0.5, 0, true);
  // Three subtle recessed vertical front door panels + slender brass handles
  [-0.54, 0, 0.54].forEach((dx) => {
    addRoundedBox(credenza, 0.51, 0.5, 0.016, 0.005, matWalnut, dx, 0.5, 0.262, false);
    addRoundedBox(credenza, 0.012, 0.14, 0.018, 0.004, matBrass, dx + 0.18, 0.54, 0.275, false);
  });
  // Tapered black steel legs
  [
    [-0.76, -0.19],
    [0.76, -0.19],
    [-0.76, 0.19],
    [0.76, 0.19],
  ].forEach(([lx, lz]) => {
    const leg = new THREE.Mesh(new THREE.CylinderGeometry(0.016, 0.011, 0.22, 12), matAnodized);
    leg.position.set(lx, 0.11, lz);
    leg.castShadow = true;
    credenza.add(leg);
    const cFerrule = new THREE.Mesh(new THREE.CylinderGeometry(0.0124, 0.0112, 0.036, 12), matBrass);
    cFerrule.position.set(lx, 0.018, lz);
    credenza.add(cFerrule);
  });
  addContactShadow(credenza, 1.76, 0.56, 0, 0.002, 0, 0.62);

  // Smartphone on Angled Walnut MagSafe Stand (HERO OBJECT FOR AUTHORS / CONTACTS)
  const phoneGroup = new THREE.Group();
  phoneGroup.position.set(-0.22, 0.78, 0.08);
  phoneGroup.rotation.y = -0.22;
  credenza.add(phoneGroup);

  // Walnut charging dock base & angled backrest + brushed-brass inlay & charging LED strip
  addRoundedBox(phoneGroup, 0.095, 0.016, 0.095, 0.005, matOak, 0, 0.008, 0, true);
  addRoundedBox(phoneGroup, 0.086, 0.002, 0.086, 0.002, matBrass, 0, 0.0162, 0, false);
  const dockLed = new THREE.Mesh(
    new THREE.BoxGeometry(0.022, 0.0022, 0.002),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.0, 1.45, 0.65) })
  );
  dockLed.position.set(0, 0.007, 0.048);
  phoneGroup.add(dockLed);
  const standArm = addRoundedBox(phoneGroup, 0.044, 0.11, 0.014, 0.004, matBrass, 0, 0.062, -0.022, true);
  standArm.rotation.x = -0.32;
  addRoundedBox(phoneGroup, 0.054, 0.007, 0.012, 0.003, matOak, 0, 0.02, 0.026, true);
  addContactShadow(phoneGroup, 0.15, 0.15, 0, 0.0015, 0, 0.45);

  // Modern Titanium Smartphone Chassis with slim side buttons, antenna bands & braided charging cable
  const phoneRestAnchor = new THREE.Object3D();
  phoneRestAnchor.position.set(0, 0.118, 0.002);
  phoneRestAnchor.rotation.x = -0.3;
  phoneGroup.add(phoneRestAnchor);

  const phoneTilt = new THREE.Group();
  phoneTilt.position.set(0, 0.118, 0.002);
  phoneTilt.rotation.x = -0.3;
  phoneGroup.add(phoneTilt);

  const phoneHintEdgeMat = new THREE.LineBasicMaterial({
    color: 0xfbbf24,
    transparent: true,
    opacity: 0,
  });
  const phoneHintEdges = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(0.088, 0.174, 0.014)),
    phoneHintEdgeMat
  );
  phoneTilt.add(phoneHintEdges);

  const phoneHitbox = new THREE.Mesh(
    new THREE.BoxGeometry(0.13, 0.22, 0.08),
    new THREE.MeshBasicMaterial({ visible: false })
  );
  phoneHitbox.position.set(0, 0.118, 0.002);
  phoneGroup.add(phoneHitbox);

  addRoundedBox(phoneTilt, 0.082, 0.168, 0.01, 0.004, matBrushedAlum, 0, 0, 0, true);
  addRoundedBox(phoneTilt, 0.077, 0.163, 0.0105, 0.003, matAnodized, 0, 0, 0.0005, false);
  // Subtle titanium antenna break inlays & top earpiece slit
  addRoundedBox(phoneTilt, 0.083, 0.0018, 0.008, 0.0005, matAnodized, 0, 0.064, 0, false);
  addRoundedBox(phoneTilt, 0.083, 0.0018, 0.008, 0.0005, matAnodized, 0, -0.064, 0, false);
  addRoundedBox(phoneTilt, 0.016, 0.0018, 0.001, 0.0004, matBrushedAlum, 0, 0.079, 0.0058, false);
  // Machined side power & volume buttons + rear triple-lens camera plateau + bottom ports
  addRoundedBox(phoneTilt, 0.003, 0.022, 0.004, 0.001, matBrushedAlum, 0.042, 0.018, 0, false);
  addRoundedBox(phoneTilt, 0.003, 0.016, 0.004, 0.001, matBrushedAlum, -0.042, 0.026, 0, false);
  addRoundedBox(phoneTilt, 0.003, 0.016, 0.004, 0.001, matBrushedAlum, -0.042, 0.004, 0, false);
  addRoundedBox(phoneTilt, 0.032, 0.034, 0.0026, 0.005, matSpaceBlackAlum, -0.018, 0.056, -0.006, false);
  const phoneLensMat = new THREE.MeshPhysicalMaterial({ color: 0x091020, roughness: 0.06, metalness: 0.25, clearcoat: 1.0 });
  [
    [-0.025, 0.063],
    [-0.025, 0.049],
    [-0.011, 0.056],
  ].forEach(([lx, ly]) => {
    const ring = new THREE.Mesh(new THREE.CylinderGeometry(0.0062, 0.0065, 0.0022, 18), matBrushedAlum);
    ring.rotation.x = Math.PI / 2;
    ring.position.set(lx, ly, -0.0082);
    phoneTilt.add(ring);
    const glass = new THREE.Mesh(new THREE.CircleGeometry(0.0046, 14), phoneLensMat);
    glass.rotation.y = Math.PI;
    glass.position.set(lx, ly, -0.0094);
    phoneTilt.add(glass);
  });
  const portMat = new THREE.MeshStandardMaterial({ color: 0x080a0f, roughness: 0.95 });
  addRoundedBox(phoneTilt, 0.01, 0.001, 0.0032, 0.0005, portMat, 0, -0.0842, 0, false);
  [-0.02, -0.014, 0.014, 0.02].forEach((sx) => {
    const hole = new THREE.Mesh(new THREE.CircleGeometry(0.0011, 8), portMat);
    hole.rotation.x = Math.PI / 2;
    hole.position.set(sx, -0.0843, 0);
    phoneTilt.add(hole);
  });

  const phoneCableCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.008, -0.048),
    new THREE.Vector3(0.015, 0.006, -0.14),
    new THREE.Vector3(0.04, 0.004, -0.26),
    new THREE.Vector3(0.05, -0.06, -0.34),
  ]);
  const phoneCable = new THREE.Mesh(
    new THREE.TubeGeometry(phoneCableCurve, 22, 0.0025, 8, false),
    matAnodized
  );
  phoneGroup.add(phoneCable);

  const phoneTexUk = trackTex(createPhoneContactsTexture(maxAniso, 'uk'));
  let phoneTexEn: THREE.CanvasTexture | null = null;
  const phoneScreenMat = new THREE.MeshStandardMaterial({
    color: 0x000000,
    emissiveMap: phoneTexUk,
    emissive: 0xffffff,
    emissiveIntensity: 0.82,
    roughness: 0.88,
    metalness: 0.0,
  });
  const phoneScreen = new THREE.Mesh(
    new THREE.PlaneGeometry(0.073, 0.154),
    phoneScreenMat
  );
  phoneScreen.position.z = 0.0062;
  phoneTilt.add(phoneScreen);

  // Steaming Hand-Thrown Ceramic Espresso Cup & Saucer seated cleanly atop Walnut & Cork Coaster
  const espresso = new THREE.Group();
  espresso.position.set(-0.56, 0.78, 0.06);
  credenza.add(espresso);

  const coaster = new THREE.Mesh(new THREE.CylinderGeometry(0.082, 0.084, 0.004, 28), matWalnut);
  coaster.position.y = 0.002;
  coaster.receiveShadow = true;
  espresso.add(coaster);
  const corkInlay = new THREE.Mesh(
    new THREE.CylinderGeometry(0.074, 0.074, 0.0008, 28),
    new THREE.MeshStandardMaterial({ color: 0x7a593a, roughness: 0.9 })
  );
  corkInlay.position.y = 0.0041;
  espresso.add(corkInlay);

  const saucerAssembly = new THREE.Group();
  saucerAssembly.position.y = 0.004;
  espresso.add(saucerAssembly);

  const saucerPts = [
    new THREE.Vector2(0.0, 0.0),
    new THREE.Vector2(0.045, 0.0),
    new THREE.Vector2(0.072, 0.012),
    new THREE.Vector2(0.068, 0.015),
    new THREE.Vector2(0.04, 0.005),
    new THREE.Vector2(0.0, 0.005),
  ];
  const saucer = new THREE.Mesh(new THREE.LatheGeometry(saucerPts, 32), matCeramic);
  saucer.castShadow = true;
  saucer.receiveShadow = true;
  saucerAssembly.add(saucer);

  const cupPts = [
    new THREE.Vector2(0.0, 0.006),
    new THREE.Vector2(0.024, 0.006),
    new THREE.Vector2(0.027, 0.009),
    new THREE.Vector2(0.041, 0.042),
    new THREE.Vector2(0.0445, 0.076),
    new THREE.Vector2(0.0435, 0.0792),
    new THREE.Vector2(0.0412, 0.08),
    new THREE.Vector2(0.039, 0.0788),
    new THREE.Vector2(0.036, 0.016),
    new THREE.Vector2(0.0, 0.014),
  ];
  const cup = new THREE.Mesh(new THREE.LatheGeometry(cupPts, 36), matCeramic);
  cup.castShadow = true;
  saucerAssembly.add(cup);

  const cupHandle = new THREE.Mesh(new THREE.TorusGeometry(0.02, 0.0045, 10, 18, Math.PI), matCeramic);
  cupHandle.rotation.z = -Math.PI / 2;
  cupHandle.position.set(0.042, 0.046, 0);
  saucerAssembly.add(cupHandle);

  const cremaTex = trackTex(createEspressoCremaTexture(maxAniso));
  const crema = new THREE.Mesh(
    new THREE.CircleGeometry(0.038, 28),
    new THREE.MeshPhysicalMaterial({
      map: cremaTex,
      roughness: 0.14,
      clearcoat: 0.72,
      clearcoatRoughness: 0.18,
    })
  );
  crema.rotation.x = -Math.PI / 2;
  crema.position.y = 0.068;
  saucerAssembly.add(crema);
  // Glossy liquid coffee meniscus ring where crema meets the stoneware inner rim
  const meniscus = new THREE.Mesh(
    new THREE.TorusGeometry(0.0372, 0.0014, 10, 32),
    new THREE.MeshPhysicalMaterial({ color: 0x2a1409, roughness: 0.06, clearcoat: 1.0, clearcoatRoughness: 0.05 })
  );
  meniscus.rotation.x = Math.PI / 2;
  meniscus.position.y = 0.0686;
  saucerAssembly.add(meniscus);
  // Embossed 2x2 artisan dark-chocolate bar resting on crinkled gold foil on the saucer edge
  addRoundedBox(saucerAssembly, 0.026, 0.0014, 0.026, 0.0005, matBrass, -0.046, 0.0125, 0.022, false);
  const matChoc = new THREE.MeshPhysicalMaterial({ color: 0x26140c, roughness: 0.36, clearcoat: 0.22, clearcoatRoughness: 0.4 });
  addRoundedBox(saucerAssembly, 0.02, 0.0032, 0.02, 0.001, matChoc, -0.046, 0.0145, 0.022, true);
  [
    [-0.0046, -0.0046],
    [0.0046, -0.0046],
    [-0.0046, 0.0046],
    [0.0046, 0.0046],
  ].forEach(([px, pz]) => {
    addRoundedBox(saucerAssembly, 0.0078, 0.0026, 0.0078, 0.0009, matChoc, -0.046 + px, 0.0168, 0.022 + pz, false);
  });
  // Sculpted brushed-brass espresso spoon with arched handle & hollow concave bowl
  const spoonGroup = new THREE.Group();
  spoonGroup.position.set(0.022, 0.013, 0.05);
  spoonGroup.rotation.y = 0.55;
  saucerAssembly.add(spoonGroup);
  const spoonCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(-0.028, 0.001, 0),
    new THREE.Vector3(0.0, 0.0022, 0),
    new THREE.Vector3(0.036, 0.0055, 0),
  ]);
  spoonGroup.add(new THREE.Mesh(new THREE.TubeGeometry(spoonCurve, 14, 0.0016, 8, false), matBrass));
  const matBrassDouble = matBrass.clone();
  matBrassDouble.side = THREE.DoubleSide;
  const spoonBowl = new THREE.Mesh(
    new THREE.SphereGeometry(0.0085, 16, 10, 0, Math.PI * 2, Math.PI * 0.54, Math.PI * 0.46),
    matBrassDouble
  );
  spoonBowl.scale.set(1.38, 0.52, 0.82);
  spoonBowl.position.set(-0.036, 0.0048, 0);
  spoonGroup.add(spoonBowl);
  addContactShadow(espresso, 0.2, 0.2, 0, 0.0012, 0, 0.42);

  // Stacked Architectural 3-Piece Hardcover Design Books + Brass Prism + Hollow-Rim Bud Vase
  const pageBlockTex = trackTex(createPageBlockEdgeTexture(maxAniso));
  const matPageStriated = new THREE.MeshStandardMaterial({
    map: pageBlockTex,
    roughness: 0.9,
  });
  const credenzaBooks = new THREE.Group();
  credenzaBooks.position.set(0.14, 0.78, -0.02);
  credenzaBooks.rotation.y = 0.14;
  credenza.add(credenzaBooks);

  const addHardcoverBook = (
    parent: THREE.Object3D,
    w: number,
    h: number,
    d: number,
    coverHex: number,
    withGoldStripe: boolean
  ) => {
    const coverMat = new THREE.MeshStandardMaterial({ color: coverHex, roughness: 0.8 });
    const boardT = 0.0028;
    addRoundedBox(parent, w, boardT, d, 0.0012, coverMat, 0, boardT * 0.5, 0, true);
    addRoundedBox(parent, w, boardT, d, 0.0012, coverMat, 0, h - boardT * 0.5, 0, true);
    addRoundedBox(parent, 0.007, h, d, 0.0028, coverMat, -w * 0.5 + 0.0035, h * 0.5, 0, true);
    addRoundedBox(parent, w - 0.009, h - boardT * 2, d - 0.008, 0.0008, matPageStriated, 0.0015, h * 0.5, 0, false);
    const hbMat = new THREE.MeshStandardMaterial({ color: 0x7c1d2c, roughness: 0.85 });
    [-(d * 0.5 - 0.004), d * 0.5 - 0.004].forEach((hz) => {
      addRoundedBox(parent, 0.004, h - boardT * 2.2, 0.0024, 0.0008, hbMat, -w * 0.5 + 0.008, h * 0.5, hz, false);
    });
    if (withGoldStripe) {
      addRoundedBox(parent, 0.0015, h - 0.004, d - 0.022, 0.0004, matBrass, -w * 0.5 - 0.0004, h * 0.5, 0, false);
    }
  };
  addHardcoverBook(credenzaBooks, 0.22, 0.026, 0.162, 0x243347, true);

  // Top warm sand-linen hardcover book rotated slightly organically
  const topBook = new THREE.Group();
  topBook.position.set(0.008, 0.026, 0.004);
  topBook.rotation.y = -0.11;
  credenzaBooks.add(topBook);
  addHardcoverBook(topBook, 0.188, 0.02, 0.138, 0xbfb39e, false);
  // Heavy brushed-brass geometric octahedron paperweight catching golden dome-lamp glint
  const brassPrism = new THREE.Mesh(new THREE.OctahedronGeometry(0.026, 0), matBrass);
  brassPrism.position.set(-0.042, 0.042, 0.018);
  brassPrism.rotation.set(0.32, 0.55, 0.18);
  brassPrism.castShadow = true;
  topBook.add(brassPrism);
  // Petite ceramic bud vase with hollow inner lip & twin delicate botanical stems
  const budVase = new THREE.Mesh(
    new THREE.LatheGeometry(
      [
        new THREE.Vector2(0, 0),
        new THREE.Vector2(0.024, 0),
        new THREE.Vector2(0.032, 0.038),
        new THREE.Vector2(0.014, 0.088),
        new THREE.Vector2(0.016, 0.105),
        new THREE.Vector2(0.013, 0.105),
        new THREE.Vector2(0.01, 0.085),
      ],
      28
    ),
    matCeramic
  );
  budVase.position.set(0.042, 0.02, -0.015);
  budVase.castShadow = true;
  topBook.add(budVase);
  const sprigCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0.042, 0.085, -0.015),
    new THREE.Vector3(0.056, 0.155, -0.01),
    new THREE.Vector3(0.075, 0.215, 0.005),
  ]);
  topBook.add(new THREE.Mesh(new THREE.TubeGeometry(sprigCurve, 12, 0.0018, 6, false), matLeaf));
  const sprigLeafGeo = createLeafGeometry(0.046, 0.022);
  [
    [0.052, 0.135, -0.012, 0.4, 0.5],
    [0.064, 0.175, -0.004, -0.6, 0.6],
    [0.074, 0.21, 0.005, 0.2, 0.4],
  ].forEach(([lx, ly, lz, ry, rx]) => {
    const sl = new THREE.Mesh(sprigLeafGeo, matLeaf);
    sl.position.set(lx, ly, lz);
    sl.rotation.set(rx, ry, 0);
    topBook.add(sl);
  });
  addContactShadow(credenzaBooks, 0.26, 0.21, 0, 0.0012, 0, 0.4);

  // Soft feathered sprite wisps for realistic rising helical espresso steam (6 layered wisps)
  const softParticleTex = trackTex(createSoftParticleTexture());
  const steamPuffs: THREE.Sprite[] = [];
  for (let i = 0; i < 6; i++) {
    const sprite = new THREE.Sprite(
      new THREE.SpriteMaterial({
        map: softParticleTex,
        color: 0xffeed8,
        transparent: true,
        opacity: 0.12,
        depthWrite: false,
      })
    );
    sprite.userData.phase = i / 6;
    espresso.add(sprite);
    steamPuffs.push(sprite);
  }

  // Sculpted Smoked-Glass Mushroom Table Dome Lamp (right edge of credenza)
  const domeLamp = new THREE.Group();
  domeLamp.position.set(0.46, 0.78, -0.02);
  credenza.add(domeLamp);

  const domeBasePts = [
    new THREE.Vector2(0, 0),
    new THREE.Vector2(0.082, 0),
    new THREE.Vector2(0.082, 0.009),
    new THREE.Vector2(0.072, 0.018),
    new THREE.Vector2(0.044, 0.055),
    new THREE.Vector2(0.029, 0.105),
    new THREE.Vector2(0.032, 0.155),
    new THREE.Vector2(0.043, 0.195),
    new THREE.Vector2(0.036, 0.202),
  ];
  const domeStem = new THREE.Mesh(new THREE.LatheGeometry(domeBasePts, 40), matBrass);
  domeStem.castShadow = true;
  domeLamp.add(domeStem);

  // Smoked-glass mushroom shade with real 3D light bulb visible inside
  const domeShade = new THREE.Mesh(
    new THREE.SphereGeometry(0.145, 32, 20, 0, Math.PI * 2, 0, Math.PI * 0.56),
    new THREE.MeshPhysicalMaterial({
      color: 0xfff3e0,
      emissive: 0xffa94d,
      emissiveIntensity: 0.06,
      roughness: 0.32,
      clearcoat: 0.35,
      clearcoatRoughness: 0.25,
      transparent: true,
      opacity: 0.28,
      depthWrite: false,
      side: THREE.DoubleSide,
    })
  );
  domeShade.position.y = 0.175;
  domeShade.renderOrder = 4;
  domeLamp.add(domeShade);

  // Real 3D bulb inside the mushroom lamp (brass socket + glowing glass bulb + filament)
  const domeSocket = new THREE.Mesh(
    new THREE.CylinderGeometry(0.016, 0.018, 0.028, 16),
    matBrass
  );
  domeSocket.position.y = 0.135;
  domeLamp.add(domeSocket);

  const domeBulbMat = new THREE.MeshStandardMaterial({
    color: 0xfff6dc,
    emissive: 0xffc864,
    emissiveIntensity: 0.08,
    roughness: 0.18,
  });
  const domeBulb = new THREE.Mesh(new THREE.SphereGeometry(0.041, 20, 16), domeBulbMat);
  domeBulb.position.y = 0.184;
  domeLamp.add(domeBulb);

  const domeFilamentMat = new THREE.MeshBasicMaterial({ color: 0xffe49e });
  const domeFilament = new THREE.Mesh(
    new THREE.TorusGeometry(0.013, 0.0024, 8, 18),
    domeFilamentMat
  );
  domeFilament.position.y = 0.184;
  domeLamp.add(domeFilament);
  const domeFinial = new THREE.Mesh(new THREE.CylinderGeometry(0.013, 0.017, 0.008, 24), matBrass);
  domeFinial.position.y = 0.321;
  domeLamp.add(domeFinial);
  const domeDiffuser = new THREE.Mesh(
    new THREE.CircleGeometry(0.136, 32),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(1.85, 1.38, 0.82), transparent: true, opacity: 0.72 })
  );
  domeDiffuser.rotation.x = Math.PI / 2;
  domeDiffuser.position.y = 0.148;
  domeLamp.add(domeDiffuser);
  addContactShadow(domeLamp, 0.22, 0.22, 0, 0.0015, 0, 0.42);

  // Twin Framed Architectural Prints above Credenza
  const makeFramedPrint = (variant: 'vntu' | 'architecture', x: number, y: number) => {
    const fg = new THREE.Group();
    fg.position.set(x, y, -2.53);
    addRoundedBox(fg, 0.56, 0.7, 0.032, 0.006, matTrim, 0, 0, 0, true);
    const artTex = trackTex(createWallPosterTexture(variant, maxAniso));
    const art = new THREE.Mesh(
      new THREE.PlaneGeometry(0.5, 0.64),
      new THREE.MeshStandardMaterial({ map: artTex, roughness: 0.42 })
    );
    art.position.z = 0.017;
    fg.add(art);
    // Subtle frame glass glint
    const glass = new THREE.Mesh(
      new THREE.PlaneGeometry(0.5, 0.64),
      new THREE.MeshPhysicalMaterial({
        color: 0xffffff,
        transparent: true,
        opacity: 0.07,
        roughness: 0.05,
        clearcoat: 1.0,
      })
    );
    glass.position.z = 0.02;
    fg.add(glass);
    authorsZone.add(fg);
  };
  makeFramedPrint('vntu', 1.56, 1.62);
  makeFramedPrint('architecture', 2.26, 1.62);

  // Floating Oak Bookshelf above Framed Prints
  const floatingShelf = new THREE.Group();
  floatingShelf.position.set(1.94, 2.34, -2.38);
  authorsZone.add(floatingShelf);
  addRoundedBox(floatingShelf, 1.56, 0.038, 0.28, 0.006, matOak, 0, 0, 0, true);

  const bookPalette = [0x264653, 0x2a9d8f, 0xc97b4b, 0x3b4d6b, 0xd8cfc2, 0x8d4a4a, 0x455a64];
  let bx = -0.68;
  for (let i = 0; i < 11; i++) {
    const bw = 0.032 + (i % 3) * 0.012;
    const bh = 0.21 + ((i * 7) % 4) * 0.028;
    const bMat = new THREE.MeshStandardMaterial({ color: bookPalette[i % bookPalette.length], roughness: 0.82 });
    const book = addRoundedBox(floatingShelf, bw, bh, 0.19, 0.004, bMat, bx + bw / 2, 0.019 + bh / 2, 0.01, true);
    if (i === 10) {
      book.rotation.z = 0.22;
      book.position.x += 0.04;
    }
    bx += bw + 0.008;
  }

  // Small ceramic decorative bowl on floating shelf
  const decorSphere = new THREE.Mesh(new THREE.SphereGeometry(0.062, 20, 16), matCeramic);
  decorSphere.scale.set(1.1, 0.78, 1.1);
  decorSphere.position.set(0.42, 0.062, 0.02);
  decorSphere.castShadow = true;
  floatingShelf.add(decorSphere);

  // ---------------------------------------------------------------------------
  // 4. ZONE 5: FAQ (Cozy Boucle Armchair + Oak Coffee Table + Open Notebook + Floor Lamp)
  // ---------------------------------------------------------------------------
  reportProgress(76, 'room');
  await yieldToMain();
  if (disposed) return;
  const faqZone = new THREE.Group();
  room.add(faqZone);

  // Sculpted Mid-Century Designer Boucle Armchair with Bolsters & Draped Throw Blanket
  const armchair = new THREE.Group();
  armchair.position.set(-2.34, 0, 0.82);
  armchair.rotation.y = 0.72;
  faqZone.add(armchair);

  // Structural oak base cradle
  addRoundedBox(armchair, 0.8, 0.045, 0.74, 0.012, matOak, 0, 0.29, 0, true);
  // Plush rounded seat cushion + tailored stitched piping welt
  addRoundedBox(armchair, 0.78, 0.17, 0.76, 0.068, matBoucle, 0, 0.4, 0.01, true);
  const matPiping = new THREE.MeshPhysicalMaterial({ color: 0x263d35, roughness: 0.9, sheen: 0.4 });
  const seatPipePts = [
    new THREE.Vector3(-0.34, 0.483, -0.32),
    new THREE.Vector3(0.34, 0.483, -0.32),
    new THREE.Vector3(0.34, 0.483, 0.34),
    new THREE.Vector3(-0.34, 0.483, 0.34),
  ];
  armchair.add(
    new THREE.Mesh(
      new THREE.TubeGeometry(new THREE.CatmullRomCurve3(seatPipePts, true, 'catmullrom', 0.2), 48, 0.0055, 8, true),
      matPiping
    )
  );
  // Gently reclined plush back cushion + lower lumbar bolster
  const acBack = addRoundedBox(armchair, 0.76, 0.52, 0.18, 0.072, matBoucle, 0, 0.71, -0.3, true);
  acBack.rotation.x = -0.16;
  // Soft rounded enveloping side arms
  addRoundedBox(armchair, 0.145, 0.31, 0.74, 0.062, matBoucle, -0.375, 0.54, 0.01, true);
  addRoundedBox(armchair, 0.145, 0.31, 0.74, 0.062, matBoucle, 0.375, 0.54, 0.01, true);

  // Tapered oak armchair legs with machined brass ferrule tips
  [
    [-0.32, -0.28, -0.1, 0.1],
    [0.32, -0.28, 0.1, 0.1],
    [-0.32, 0.28, -0.1, -0.1],
    [0.32, 0.28, 0.1, -0.1],
  ].forEach(([lx, lz, rz, rx]) => {
    const legGroup = new THREE.Group();
    legGroup.position.set(lx, 0.145, lz);
    legGroup.rotation.set(rx, 0, rz);
    const leg = new THREE.Mesh(new THREE.CylinderGeometry(0.024, 0.016, 0.24, 14), matOak);
    leg.position.y = 0.03;
    leg.castShadow = true;
    legGroup.add(leg);
    const ferrule = new THREE.Mesh(new THREE.CylinderGeometry(0.016, 0.014, 0.062, 14), matBrass);
    ferrule.position.y = -0.118;
    legGroup.add(ferrule);
    armchair.add(legGroup);
  });

  // Warm ochre linen throw pillow
  const pillow = addRoundedBox(armchair, 0.34, 0.3, 0.11, 0.05, matPillow, -0.14, 0.59, -0.13, true);
  pillow.rotation.set(-0.26, 0.3, 0.14);
  addContactShadow(armchair, 1.08, 1.02, 0, 0.004, 0, 0.55);

  // Round Sculpted Oak Coffee Table
  const coffeeTable = new THREE.Group();
  coffeeTable.position.set(-1.42, 0, 1.24);
  faqZone.add(coffeeTable);

  const ctTop = new THREE.Mesh(new THREE.CylinderGeometry(0.45, 0.44, 0.034, 40), matOak);
  ctTop.position.y = 0.42;
  ctTop.castShadow = true;
  ctTop.receiveShadow = true;
  coffeeTable.add(ctTop);
  // Recessed perimeter rim on coffee table
  const ctRim = new THREE.Mesh(new THREE.TorusGeometry(0.44, 0.012, 12, 48), matOak);
  ctRim.rotation.x = Math.PI / 2;
  ctRim.position.y = 0.436;
  coffeeTable.add(ctRim);

  for (let i = 0; i < 3; i++) {
    const a = (i / 3) * Math.PI * 2 + 0.4;
    const tleg = new THREE.Mesh(new THREE.CylinderGeometry(0.02, 0.014, 0.42, 14), matOak);
    tleg.position.set(Math.cos(a) * 0.24, 0.21, Math.sin(a) * 0.24);
    tleg.rotation.z = Math.cos(a) * 0.08;
    tleg.rotation.x = -Math.sin(a) * 0.08;
    tleg.castShadow = true;
    coffeeTable.add(tleg);
    const ctFerrule = new THREE.Mesh(new THREE.CylinderGeometry(0.0148, 0.014, 0.045, 14), matBrass);
    ctFerrule.position.set(Math.cos(a) * 0.256, 0.022, Math.sin(a) * 0.256);
    ctFerrule.rotation.copy(tleg.rotation);
    coffeeTable.add(ctFerrule);
  }
  const ctApron = new THREE.Mesh(new THREE.CylinderGeometry(0.25, 0.24, 0.022, 24), matOak);
  ctApron.position.y = 0.394;
  coffeeTable.add(ctApron);
  addContactShadow(coffeeTable, 0.96, 0.96, 0, 0.005, 0, 0.52);

  // Open Leather-Bound FAQ Notebook with Animated 3D Page Turning + Sculpted Fountain Pen
  const notebook = new THREE.Group();
  notebook.position.set(-0.02, 0.442, -0.02);
  notebook.rotation.y = 0.52;
  coffeeTable.add(notebook);

  const bookHalfW = 0.205;
  const bookDepth = 0.286;
  const matLeather = new THREE.MeshPhysicalMaterial({
    map: bookLeatherPbr.map,
    bumpMap: bookLeatherPbr.bumpMap,
    bumpScale: 0.0045,
    roughnessMap: bookLeatherPbr.roughnessMap,
    roughness: 0.72,
    metalness: 0.04,
    clearcoat: 0.18,
    clearcoatRoughness: 0.56,
  });
  loadPhotoPbr(
    '/textures/leather-albedo.webp',
    '/textures/leather-normal.webp',
    '/textures/leather-roughness.webp',
    1.5,
    1.5,
    0.68,
    [matLeather]
  );
  const paperBumpTex = trackTex(createPaperBumpTexture(maxAniso));

  // Stitched dark leather hardcover + rounded spine binding + 4 brass corner protectors
  addRoundedBox(notebook, 0.432, 0.01, 0.304, 0.004, matLeather, 0, -0.002, 0, true);
  [
    [-0.212, -0.148],
    [0.212, -0.148],
    [-0.212, 0.148],
    [0.212, 0.148],
  ].forEach(([cx, cz]) => {
    addRoundedBox(notebook, 0.016, 0.0115, 0.016, 0.002, matBrass, cx, -0.0018, cz, false);
  });
  const bookSpine = new THREE.Mesh(
    new THREE.CylinderGeometry(0.011, 0.011, 0.304, 16, 1, false, 0, Math.PI),
    matLeather
  );
  bookSpine.rotation.x = Math.PI / 2;
  bookSpine.rotation.z = Math.PI;
  bookSpine.position.set(0, 0.003, 0);
  notebook.add(bookSpine);
  const nbHeadbandMat = new THREE.MeshStandardMaterial({ color: 0x7c1d2c, roughness: 0.8 });
  [-0.143, 0.143].forEach((hz) => {
    const hb = new THREE.Mesh(new THREE.TorusGeometry(0.0085, 0.002, 8, 16, Math.PI), nbHeadbandMat);
    hb.position.set(0, 0.004, hz);
    notebook.add(hb);
  });

  // Thick layered paper block stacks (visible striated cream page edges)
  addRoundedBox(notebook, bookHalfW - 0.004, 0.012, bookDepth - 0.004, 0.002, matPageStriated, -bookHalfW * 0.5, 0.008, 0, true);
  addRoundedBox(notebook, bookHalfW - 0.004, 0.012, bookDepth - 0.004, 0.002, matPageStriated, bookHalfW * 0.5, 0.008, 0, true);

  // 4 Color-Coded Translucent Index Bookmark Tabs along right fore-edge (linked to FAQ 01..04!)
  const faqTabColors = [0xf2b458, 0x60a5fa, 0x34d399, 0xe07a5f];
  const faqTabMeshes: THREE.Mesh[] = [];
  faqTabColors.forEach((hex, idx) => {
    const tabMat = new THREE.MeshStandardMaterial({
      color: hex,
      emissive: hex,
      emissiveIntensity: idx === 0 ? 0.32 : 0.04,
      roughness: 0.45,
    });
    const tab = new THREE.Mesh(new RoundedBoxGeometry(0.016, 0.0018, 0.036, 1, 0.0005), tabMat);
    tab.position.set(bookHalfW + (idx === 0 ? 0.005 : 0.002), 0.012 - idx * 0.0012, -0.088 + idx * 0.058);
    notebook.add(tab);
    faqTabMeshes.push(tab);
  });

  // Silk burgundy ribbon bookmark trailing gently onto the oak coffee table
  const ribbonCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.014, 0.14),
    new THREE.Vector3(0.012, 0.004, 0.175),
    new THREE.Vector3(0.032, -0.002, 0.215),
    new THREE.Vector3(0.024, -0.002, 0.245),
  ]);
  const ribbon = new THREE.Mesh(
    new THREE.TubeGeometry(ribbonCurve, 18, 0.0032, 6, false),
    new THREE.MeshPhysicalMaterial({ color: 0x7c1d2c, roughness: 0.65, sheen: 0.7 })
  );
  ribbon.scale.set(1.6, 0.35, 1);
  notebook.add(ribbon);

  // Multi-Spread Texture Bank (4 distinct FAQ spreads)
  const bookBank = createNotebookSpreadBank(maxAniso);

  const leftPageMat = new THREE.MeshStandardMaterial({
    color: 0xd4cfc6,
    map: bookBank.leftTextures[0],
    bumpMap: paperBumpTex,
    bumpScale: 0.0022,
    roughness: 0.92,
  });
  const rightPageMat = new THREE.MeshStandardMaterial({
    color: 0xd4cfc6,
    map: bookBank.rightTextures[0],
    bumpMap: paperBumpTex,
    bumpScale: 0.0022,
    roughness: 0.92,
  });

  const leftPageMesh = new THREE.Mesh(
    createRestingHalfPageGeometry(bookHalfW, bookDepth, 'left'),
    leftPageMat
  );
  leftPageMesh.position.y = 0.0145;
  leftPageMesh.receiveShadow = true;
  notebook.add(leftPageMesh);

  const rightPageMesh = new THREE.Mesh(
    createRestingHalfPageGeometry(bookHalfW, bookDepth, 'right'),
    rightPageMat
  );
  rightPageMesh.position.y = 0.0145;
  rightPageMesh.receiveShadow = true;
  notebook.add(rightPageMesh);

  // Dynamic 3D Turning Page Sheet (front + back faces with real bending curl!)
  const turningSheetGroup = new THREE.Group();
  turningSheetGroup.position.y = 0.015;
  turningSheetGroup.visible = false;
  notebook.add(turningSheetGroup);

  const turnFrontGeo = createTurningSheetGeometry(bookHalfW, bookDepth, false);
  const turnBackGeo = createTurningSheetGeometry(bookHalfW, bookDepth, true);
  const turnFrontMat = new THREE.MeshStandardMaterial({
    map: bookBank.rightTextures[0],
    bumpMap: paperBumpTex,
    bumpScale: 0.0022,
    roughness: 0.86,
    side: THREE.FrontSide,
  });
  const turnBackMat = new THREE.MeshStandardMaterial({
    map: bookBank.leftTextures[1],
    bumpMap: paperBumpTex,
    bumpScale: 0.0022,
    roughness: 0.86,
    side: THREE.BackSide,
  });
  const turnFrontMesh = new THREE.Mesh(turnFrontGeo, turnFrontMat);
  turnFrontMesh.castShadow = true;
  const turnBackMesh = new THREE.Mesh(turnBackGeo, turnBackMat);
  // Dynamic soft shadow curtain gliding across underlying spread beneath the lifting page!
  const turnShadowMat = new THREE.MeshBasicMaterial({
    map: contactShadowTex,
    transparent: true,
    opacity: 0,
    depthWrite: false,
  });
  const turnShadowMesh = new THREE.Mesh(new THREE.PlaneGeometry(bookHalfW * 0.85, bookDepth * 0.96), turnShadowMat);
  turnShadowMesh.rotation.x = -Math.PI / 2;
  turnShadowMesh.position.set(0, 0.0158, 0);
  notebook.add(turnShadowMesh);
  turningSheetGroup.add(turnFrontMesh, turnBackMesh);

  // Page-Turn State Machine
  let currentFaqSpread = 0;
  let queuedFaqSpread = 0;
  let flipState: {
    active: boolean;
    dir: 1 | -1;
    progress: number;
    from: number;
    to: number;
  } = { active: false, dir: 1, progress: 0, from: 0, to: 0 };

  const startNextFlip = (targetIdx: number) => {
    const clamped = Math.max(0, Math.min(bookBank.leftTextures.length - 1, targetIdx));
    queuedFaqSpread = clamped;
    // Highlight the active bookmark tab proportionally across all FAQ items
    const activeTabIdx = Math.min(
      faqTabMeshes.length - 1,
      Math.floor((clamped / Math.max(1, bookBank.leftTextures.length)) * faqTabMeshes.length)
    );
    faqTabMeshes.forEach((tab, idx) => {
      const active = idx === activeTabIdx;
      tab.position.x = bookHalfW + (active ? 0.006 : 0.002);
      (tab.material as THREE.MeshStandardMaterial).emissiveIntensity = active ? 0.36 : 0.04;
    });
    if (flipState.active || clamped === currentFaqSpread) return;

    const dir: 1 | -1 = clamped > currentFaqSpread ? 1 : -1;
    const nextStep = currentFaqSpread + dir;
    bookBank.ensureSpread(currentFaqSpread);
    bookBank.ensureSpread(nextStep);
    flipState = { active: true, dir, progress: 0, from: currentFaqSpread, to: nextStep };

    if (dir === 1) {
      // Flipping right -> left: reveal incoming right page immediately beneath the lifting sheet
      rightPageMat.map = bookBank.rightTextures[nextStep];
      rightPageMat.needsUpdate = true;
      leftPageMat.map = bookBank.leftTextures[currentFaqSpread];
      leftPageMat.needsUpdate = true;
      turnFrontMat.map = bookBank.rightTextures[currentFaqSpread];
      turnBackMat.map = bookBank.leftTextures[nextStep];
    } else {
      // Flipping left -> right: reveal incoming left page immediately beneath the lifting sheet
      leftPageMat.map = bookBank.leftTextures[nextStep];
      leftPageMat.needsUpdate = true;
      rightPageMat.map = bookBank.rightTextures[currentFaqSpread];
      rightPageMat.needsUpdate = true;
      turnFrontMat.map = bookBank.rightTextures[nextStep];
      turnBackMat.map = bookBank.leftTextures[currentFaqSpread];
    }
    turnFrontMat.needsUpdate = true;
    turnBackMat.needsUpdate = true;
    turningSheetGroup.visible = true;
  };

  // Sculpted Fountain Pen on a Carved Concave Walnut Pen Rest (spade gold nib + slit + breather hole + feed)
  const penGroup = new THREE.Group();
  penGroup.position.set(0.268, 0.008, 0.02);
  penGroup.rotation.y = 1.24;
  notebook.add(penGroup);
  const restShape = new THREE.Shape();
  restShape.moveTo(-0.011, -0.004);
  restShape.lineTo(0.011, -0.004);
  restShape.lineTo(0.011, 0.003);
  restShape.absarc(0, 0.0055, 0.006, -0.35, Math.PI + 0.35, true);
  restShape.lineTo(-0.011, -0.004);
  const restGeo = new THREE.ExtrudeGeometry(restShape, {
    depth: 0.024,
    bevelEnabled: true,
    bevelThickness: 0.0012,
    bevelSize: 0.001,
    bevelSegments: 2,
  });
  restGeo.center();
  restGeo.rotateY(Math.PI / 2);
  const penRest = new THREE.Mesh(restGeo, matWalnut);
  penRest.position.set(-0.01, -0.0065, 0);
  penRest.castShadow = true;
  penGroup.add(penRest);

  const penResinMat = new THREE.MeshPhysicalMaterial({ color: 0x161922, roughness: 0.22, clearcoat: 0.9 });
  const penBarrel = new THREE.Mesh(new THREE.CylinderGeometry(0.0052, 0.0042, 0.125, 16), penResinMat);
  penBarrel.rotation.z = Math.PI / 2;
  penBarrel.castShadow = true;
  penGroup.add(penBarrel);
  const penRearCap = new THREE.Mesh(new THREE.SphereGeometry(0.0042, 12, 10), matBrass);
  penRearCap.position.x = -0.0625;
  penGroup.add(penRearCap);
  const penBand = new THREE.Mesh(new THREE.CylinderGeometry(0.0056, 0.0056, 0.012, 16), matBrass);
  penBand.rotation.z = Math.PI / 2;
  penBand.position.x = 0.015;
  penGroup.add(penBand);
  const penGrip = new THREE.Mesh(new THREE.CylinderGeometry(0.0034, 0.0045, 0.016, 16), penResinMat);
  penGrip.rotation.z = -Math.PI / 2;
  penGrip.position.x = 0.068;
  penGroup.add(penGrip);

  const nibShape = new THREE.Shape();
  nibShape.moveTo(0, -0.0022);
  nibShape.quadraticCurveTo(0.007, -0.0034, 0.011, -0.0026);
  nibShape.lineTo(0.022, 0);
  nibShape.lineTo(0.011, 0.0026);
  nibShape.quadraticCurveTo(0.007, 0.0034, 0, 0.0022);
  nibShape.closePath();
  const nibGeo = new THREE.ExtrudeGeometry(nibShape, {
    depth: 0.0009,
    bevelEnabled: true,
    bevelThickness: 0.0003,
    bevelSize: 0.0002,
    bevelSegments: 1,
  });
  nibGeo.rotateX(Math.PI / 2);
  const penNib = new THREE.Mesh(nibGeo, matBrass);
  penNib.position.set(0.075, 0.0012, 0);
  penGroup.add(penNib);
  addRoundedBox(penGroup, 0.015, 0.0022, 0.0036, 0.0008, new THREE.MeshStandardMaterial({ color: 0x10131a, roughness: 0.85 }), 0.082, -0.0008, 0, false);
  const nibSlit = new THREE.Mesh(new THREE.BoxGeometry(0.011, 0.0004, 0.00045), new THREE.MeshBasicMaterial({ color: 0x1a140a }));
  nibSlit.position.set(0.09, 0.0016, 0);
  penGroup.add(nibSlit);
  const breatherHole = new THREE.Mesh(new THREE.CircleGeometry(0.0008, 10), new THREE.MeshBasicMaterial({ color: 0x1a140a }));
  breatherHole.rotation.x = -Math.PI / 2;
  breatherHole.position.set(0.084, 0.00165, 0);
  penGroup.add(breatherHole);
  const penClip = addRoundedBox(penGroup, 0.045, 0.002, 0.0024, 0.0006, matBrass, -0.022, 0.0062, 0, false);
  penClip.castShadow = false;
  addContactShadow(notebook, 0.48, 0.36, 0, -0.005, 0, 0.42);

  // Folded Slim-Frame Reading Glasses with Nose Pads, Brass Rivets & Curved Ear-Tip Temple Arms
  const glassesGroup = new THREE.Group();
  glassesGroup.position.set(-0.25, 0.439, 0.19);
  glassesGroup.rotation.y = 0.42;
  coffeeTable.add(glassesGroup);
  const matTortoise = new THREE.MeshPhysicalMaterial({
    color: 0x3b2314,
    roughness: 0.24,
    clearcoat: 0.85,
    clearcoatRoughness: 0.15,
  });
  const matLensGlass = new THREE.MeshPhysicalMaterial({
    color: 0xe6f2ff,
    transparent: true,
    opacity: 0.18,
    roughness: 0.04,
    metalness: 0.1,
    clearcoat: 1.0,
    side: THREE.DoubleSide,
  });
  const glassesFront = new THREE.Group();
  glassesFront.position.set(0, 0.016, 0.018);
  glassesFront.rotation.x = -0.32;
  glassesGroup.add(glassesFront);
  [-0.025, 0.025].forEach((gx) => {
    const rim = new THREE.Mesh(new THREE.TorusGeometry(0.018, 0.0024, 10, 24), matTortoise);
    rim.position.set(gx, 0, 0);
    rim.castShadow = true;
    glassesFront.add(rim);
    const lens = new THREE.Mesh(new THREE.CircleGeometry(0.017, 20), matLensGlass);
    lens.position.set(gx, 0, 0);
    glassesFront.add(lens);
  });
  const bridge = new THREE.Mesh(new THREE.CylinderGeometry(0.0014, 0.0014, 0.014, 10), matBrass);
  bridge.rotation.z = Math.PI / 2;
  bridge.position.set(0, 0.002, 0);
  glassesFront.add(bridge);
  const matNosePad = new THREE.MeshPhysicalMaterial({ color: 0xf4eee2, transparent: true, opacity: 0.65, roughness: 0.35 });
  [-1, 1].forEach((s) => {
    addRoundedBox(glassesFront, 0.005, 0.004, 0.006, 0.001, matBrass, s * 0.044, 0.003, -0.002, false);
    const padArm = new THREE.Mesh(new THREE.CylinderGeometry(0.0005, 0.0005, 0.0065, 6), matBrass);
    padArm.position.set(s * 0.0075, -0.0045, -0.0032);
    padArm.rotation.set(0.5, 0, s * 0.35);
    glassesFront.add(padArm);
    const pad = new THREE.Mesh(new THREE.SphereGeometry(0.0024, 10, 8), matNosePad);
    pad.scale.set(0.55, 1.35, 0.35);
    pad.position.set(s * 0.0085, -0.0065, -0.0055);
    glassesFront.add(pad);
    const rivet = new THREE.Mesh(new THREE.CircleGeometry(0.0011, 8), matBrass);
    rivet.position.set(s * 0.0415, 0.003, 0.0025);
    glassesFront.add(rivet);

    const armCurve = new THREE.CatmullRomCurve3([
      new THREE.Vector3(s * 0.044, 0.017, 0.015),
      new THREE.Vector3(s * 0.045, 0.013, -0.022),
      new THREE.Vector3(s * 0.042, 0.008, -0.064),
      new THREE.Vector3(s * 0.036, 0.003, -0.088),
    ]);
    const armMesh = new THREE.Mesh(new THREE.TubeGeometry(armCurve, 18, 0.0017, 8, false), matTortoise);
    armMesh.castShadow = true;
    glassesGroup.add(armMesh);
  });
  addContactShadow(glassesGroup, 0.12, 0.12, 0, 0.001, -0.018, 0.34);

  // 20-Flute Ribbed Amber Glass Candle Votive + Concave Melted Wax Pool + Charred Cotton Wick
  const candleGroup = new THREE.Group();
  candleGroup.position.set(-0.22, 0.437, -0.23);
  coffeeTable.add(candleGroup);
  const candleGlassMat = new THREE.MeshPhysicalMaterial({
    color: 0xc26e24,
    transparent: true,
    opacity: 0.48,
    roughness: 0.15,
    clearcoat: 1.0,
    clearcoatRoughness: 0.1,
    side: THREE.DoubleSide,
    depthWrite: false,
  });
  const candleGlass = new THREE.Mesh(createFlutedGlassGeometry(0.036, 0.032, 0.072, 20, 80, 8), candleGlassMat);
  candleGlass.position.y = 0.036;
  candleGlass.renderOrder = 3;
  candleGroup.add(candleGlass);
  const candleBaseGlass = new THREE.Mesh(new THREE.CylinderGeometry(0.0315, 0.031, 0.007, 28), candleGlassMat);
  candleBaseGlass.position.y = 0.0035;
  candleGroup.add(candleBaseGlass);
  const candleLip = new THREE.Mesh(new THREE.TorusGeometry(0.036, 0.0017, 10, 40), candleGlassMat);
  candleLip.rotation.x = Math.PI / 2;
  candleLip.position.y = 0.072;
  candleGroup.add(candleLip);

  const waxPts = [
    new THREE.Vector2(0.0, 0.007),
    new THREE.Vector2(0.029, 0.007),
    new THREE.Vector2(0.0312, 0.044),
    new THREE.Vector2(0.025, 0.0425),
    new THREE.Vector2(0.014, 0.0385),
    new THREE.Vector2(0.0, 0.0378),
  ];
  const candleWaxMat = new THREE.MeshPhysicalMaterial({
    color: 0xe6d2b5,
    emissive: 0xff7b1c,
    emissiveIntensity: 0.45,
    roughness: 0.52,
    clearcoat: 0.18,
  });
  const candleWax = new THREE.Mesh(new THREE.LatheGeometry(waxPts, 28), candleWaxMat);
  candleGroup.add(candleWax);

  const wickCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.037, 0),
    new THREE.Vector3(0.0006, 0.042, 0.0003),
    new THREE.Vector3(0.0014, 0.0465, 0.0006),
  ]);
  candleGroup.add(
    new THREE.Mesh(
      new THREE.TubeGeometry(wickCurve, 8, 0.0009, 6, false),
      new THREE.MeshStandardMaterial({ color: 0x161210, roughness: 0.96 })
    )
  );
  const candleFlame = new THREE.Group();
  candleFlame.position.set(0.0014, 0.047, 0.0006);
  const candleFlameCore = new THREE.Mesh(
    new THREE.SphereGeometry(0.0036, 12, 12),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(3.2, 2.2, 0.95) })
  );
  candleFlameCore.scale.set(0.75, 2.1, 0.75);
  candleFlameCore.position.y = 0.0065;
  const candleFlameOuter = new THREE.Mesh(
    new THREE.SphereGeometry(0.0058, 12, 12),
    new THREE.MeshBasicMaterial({
      color: new THREE.Color(2.2, 0.85, 0.16),
      transparent: true,
      opacity: 0.75,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
    })
  );
  candleFlameOuter.scale.set(0.82, 2.25, 0.82);
  candleFlameOuter.position.y = 0.0075;
  candleFlame.add(candleFlameCore, candleFlameOuter);
  candleFlame.renderOrder = 2;
  candleGroup.add(candleFlame);
  const candleHaloMat = new THREE.SpriteMaterial({
    map: softParticleTex,
    color: 0xff9429,
    transparent: true,
    opacity: 0.78,
    blending: THREE.AdditiveBlending,
    depthWrite: false,
  });
  const candleHalo = new THREE.Sprite(candleHaloMat);
  candleHalo.position.set(0.0014, 0.056, 0.0006);
  candleHalo.scale.set(0.11, 0.11, 1);
  candleHalo.renderOrder = 4;
  candleGroup.add(candleHalo);
  addContactShadow(candleGroup, 0.1, 0.1, 0, 0.001, 0, 0.42);

  // Sculptural Arched Linen Floor Lamp behind Armchair
  const floorLamp = new THREE.Group();
  floorLamp.position.set(-2.88, 0, 1.92);
  faqZone.add(floorLamp);

  const flBase = new THREE.Mesh(new THREE.CylinderGeometry(0.16, 0.17, 0.036, 32), matAnodized);
  flBase.position.y = 0.018;
  flBase.castShadow = true;
  floorLamp.add(flBase);
  addContactShadow(floorLamp, 0.42, 0.42, 0, 0.004, 0, 0.5);

  const flCurve = new THREE.CatmullRomCurve3([
    new THREE.Vector3(0, 0.03, 0),
    new THREE.Vector3(0, 1.48, 0),
    new THREE.Vector3(0.14, 1.88, -0.14),
    new THREE.Vector3(0.36, 1.84, -0.32),
  ]);
  const flStem = new THREE.Mesh(new THREE.TubeGeometry(flCurve, 32, 0.013, 12, false), matBrass);
  flStem.castShadow = true;
  floorLamp.add(flStem);

  const flShade = new THREE.Mesh(
    new THREE.CylinderGeometry(0.17, 0.23, 0.3, 32, 1, true),
    new THREE.MeshPhysicalMaterial({
      color: 0xfff0d4,
      emissive: 0xffb35c,
      emissiveIntensity: 0.78,
      roughness: 0.86,
      transparent: true,
      opacity: 0.9,
      side: THREE.DoubleSide,
    })
  );
  flShade.position.set(0.36, 1.66, -0.32);
  floorLamp.add(flShade);

  const flSocket = new THREE.Mesh(new THREE.CylinderGeometry(0.024, 0.028, 0.048, 16), matBrass);
  flSocket.position.set(0.36, 1.66, -0.32);
  floorLamp.add(flSocket);

  const flBulbMat = new THREE.MeshStandardMaterial({
    color: 0xfff7e0,
    emissive: 0xffd27a,
    emissiveIntensity: 0.05,
    roughness: 0.16,
  });
  const flBulb = new THREE.Mesh(new THREE.SphereGeometry(0.056, 18, 16), flBulbMat);
  flBulb.scale.set(1, 1.18, 1);
  flBulb.position.set(0.36, 1.58, -0.32);
  floorLamp.add(flBulb);

  const flInnerHalo = new THREE.Sprite(
    new THREE.SpriteMaterial({
      map: softParticleTex,
      color: 0xffd282,
      transparent: true,
      opacity: 0,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
    })
  );
  flInnerHalo.position.set(0.36, 1.58, -0.32);
  flInnerHalo.scale.setScalar(0.48);
  floorLamp.add(flInnerHalo);
  // Brass drop rod & 3-spoke harp joining arched stem cleanly to linen shade
  const flDrop = new THREE.Mesh(new THREE.CylinderGeometry(0.005, 0.005, 0.14, 10), matBrass);
  flDrop.position.set(0.36, 1.77, -0.32);
  floorLamp.add(flDrop);
  for (let i = 0; i < 3; i++) {
    const a = (i / 3) * Math.PI * 2;
    const spoke = new THREE.Mesh(new THREE.CylinderGeometry(0.002, 0.002, 0.17, 6), matBrass);
    spoke.position.set(0.36 + Math.cos(a) * 0.085, 1.795, -0.32 + Math.sin(a) * 0.085);
    spoke.rotation.set(0, -a, Math.PI / 2);
    floorLamp.add(spoke);
  }

  await yieldToMain();
  if (disposed) return;

  // ---------------------------------------------------------------------------
  // 5. BOTANICAL PLANTS (Sculpted Leaves — Organic Home Life)
  // ---------------------------------------------------------------------------
  function createSculptedPlant(scale = 1): THREE.Group {
    const pg = new THREE.Group();
    const potPts = [
      new THREE.Vector2(0, 0),
      new THREE.Vector2(0.14 * scale, 0),
      new THREE.Vector2(0.19 * scale, 0.26 * scale),
      new THREE.Vector2(0.2 * scale, 0.32 * scale),
      new THREE.Vector2(0.18 * scale, 0.32 * scale),
      new THREE.Vector2(0.17 * scale, 0.28 * scale),
    ];
    const pot = new THREE.Mesh(new THREE.LatheGeometry(potPts, 28), matTerracotta);
    pot.castShadow = true;
    pot.receiveShadow = true;
    pg.add(pot);

    const soil = new THREE.Mesh(
      new THREE.CircleGeometry(0.17 * scale, 20),
      new THREE.MeshStandardMaterial({ color: 0x241a13, roughness: 0.96 })
    );
    soil.rotation.x = -Math.PI / 2;
    soil.position.y = 0.285 * scale;
    pg.add(soil);

    const leafGeoLarge = createLeafGeometry(0.34 * scale, 0.16 * scale);
    const leafGeoMed = createLeafGeometry(0.24 * scale, 0.12 * scale);

    const stems = 11;
    for (let i = 0; i < stems; i++) {
      const a = (i / stems) * Math.PI * 2 + (i % 3) * 0.22;
      const h = (0.34 + (i % 4) * 0.12) * scale;
      const spread = (0.14 + (i % 3) * 0.08) * scale;

      const sCurve = new THREE.CatmullRomCurve3([
        new THREE.Vector3(Math.cos(a) * 0.03 * scale, 0.27 * scale, Math.sin(a) * 0.03 * scale),
        new THREE.Vector3(Math.cos(a) * spread * 0.55, 0.28 * scale + h * 0.55, Math.sin(a) * spread * 0.55),
        new THREE.Vector3(Math.cos(a) * spread, 0.28 * scale + h, Math.sin(a) * spread),
      ]);
      const stemMesh = new THREE.Mesh(new THREE.TubeGeometry(sCurve, 10, 0.006 * scale, 6, false), matLeaf);
      pg.add(stemMesh);

      const leaf = new THREE.Mesh(i % 2 === 0 ? leafGeoLarge : leafGeoMed, matLeaf);
      leaf.position.set(Math.cos(a) * spread, 0.28 * scale + h, Math.sin(a) * spread);
      leaf.rotation.y = -a + Math.PI / 2;
      leaf.rotation.x = 0.55 + (i % 3) * 0.18;
      leaf.castShadow = true;
      leaf.receiveShadow = true;
      pg.add(leaf);
    }

    addContactShadow(pg, 0.52 * scale, 0.52 * scale, 0, 0.003, 0, 0.52);
    return pg;
  }

  // Mid-century oak stand lifting the window Monstera planter
  const plantStand = new THREE.Group();
  plantStand.position.set(-2.96, 0, -0.58);
  room.add(plantStand);
  for (let i = 0; i < 4; i++) {
    const a = (i / 4) * Math.PI * 2 + Math.PI / 4;
    const leg = new THREE.Mesh(new THREE.CylinderGeometry(0.014, 0.012, 0.34, 10), matOak);
    leg.position.set(Math.cos(a) * 0.21, 0.17, Math.sin(a) * 0.21);
    leg.castShadow = true;
    plantStand.add(leg);
  }
  addRoundedBox(plantStand, 0.42, 0.024, 0.028, 0.005, matOak, 0, 0.14, 0, false);
  addRoundedBox(plantStand, 0.028, 0.024, 0.42, 0.005, matOak, 0, 0.14, 0, false);

  const windowPlant = createSculptedPlant(1.12);
  windowPlant.position.set(0, 0.14, 0);
  plantStand.add(windowPlant);

  const cornerPlant = createSculptedPlant(0.92);
  cornerPlant.position.set(0.95, 0, -2.18);
  room.add(cornerPlant);

  // Subtle Atmospheric Floating Dust Motes in Twilight Air
  const moteCount = 95;
  const motePos = new Float32Array(moteCount * 3);
  for (let i = 0; i < moteCount; i++) {
    motePos[i * 3] = (Math.random() - 0.5) * 6.0;
    motePos[i * 3 + 1] = 0.35 + Math.random() * 2.55;
    motePos[i * 3 + 2] = (Math.random() - 0.5) * 4.4;
  }
  const moteGeo = new THREE.BufferGeometry();
  moteGeo.setAttribute('position', new THREE.BufferAttribute(motePos, 3));
  const dustMotes = new THREE.Points(
    moteGeo,
    new THREE.PointsMaterial({
      map: softParticleTex,
      color: 0xffdfa8,
      size: 0.036,
      transparent: true,
      opacity: 0.34,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
    })
  );
  scene.add(dustMotes);

  reportProgress(81, 'room');
  await yieldToMain();
  if (disposed) return;

  // ---------------------------------------------------------------------------
  // 6. CINEMATIC STUDIO LIGHTING RIG (Blue-Hour Key + Baked Practical Shadows)
  // ---------------------------------------------------------------------------
  const shadowHeroSize = compactInit ? 512 : 1024;
  const shadowSunSize = compactInit ? 1024 : 2048;

  const hemi = new THREE.HemisphereLight(0x7ca8f0, 0x2a1d14, 0.34);
  scene.add(hemi);

  // Cool Blue-Hour Twilight Sunlight grazing through the left window mullions
  const windowSun = new THREE.DirectionalLight(0x8ab8ff, 1.35);
  windowSun.position.set(-7.2, 4.4, 1.3);
  windowSun.target.position.set(0.25, 0.4, -0.35);
  windowSun.castShadow = true;
  windowSun.shadow.mapSize.set(shadowSunSize, shadowSunSize);
  windowSun.shadow.camera.left = -5.5;
  windowSun.shadow.camera.right = 5.5;
  windowSun.shadow.camera.top = 4.5;
  windowSun.shadow.camera.bottom = -4.0;
  windowSun.shadow.camera.near = 2.0;
  windowSun.shadow.camera.far = 15.5;
  windowSun.shadow.normalBias = 0.018;
  windowSun.shadow.bias = -0.00018;
  windowSun.shadow.radius = 2.6;
  windowSun.shadow.intensity = 0.78;
  windowSun.shadow.autoUpdate = false;
  windowSun.shadow.needsUpdate = true;
  scene.add(windowSun, windowSun.target);

  // Soft Window Area Light (silky sky reflections across oak floor, laptop & armchair)
  const windowArea = new THREE.RectAreaLight(0x78aef8, 1.45, 3.1, 1.9);
  windowArea.position.set(-3.42, 1.74, 0.38);
  windowArea.lookAt(0.5, 1.1, 0.1);
  scene.add(windowArea);

  // Architectural Ceiling Cove Wall-Wash grazing down the 28 fluted walnut slats & framed prints
  const coveWash = new THREE.RectAreaLight(0xffbe76, compactInit ? 1.2 : 1.85, 6.6, 0.28);
  coveWash.position.set(0.05, 3.04, -2.26);
  coveWash.lookAt(0.05, 1.2, -2.54);
  scene.add(coveWash);

  // Warm Monitor Rear Bias Area Light (glows softly onto the fluted walnut wall slats!)
  const biasArea = new THREE.RectAreaLight(0xff9d42, 3.2, 1.15, 0.24);
  biasArea.position.set(-0.6, 1.14, -2.02);
  biasArea.lookAt(-0.6, 1.14, -2.55);
  scene.add(biasArea);

  // Subtle Cool Monitor Screen Spill onto mechanical keyboard & walnut desk
  const monitorSpill = new THREE.RectAreaLight(0x70b4ff, 0.78, 0.86, 0.42);
  monitorSpill.position.set(-0.6, 1.14, -1.92);
  monitorSpill.lookAt(-0.6, 0.88, -1.1);
  scene.add(monitorSpill);

  // Warm-Neutral Monitor Top Light Bar SpotLight (downward-only beam onto keyboard & DAC — zero glare on monitor glass!)
  const lightBarLight = new THREE.SpotLight(0xffe9cc, 1.85, 2.2, Math.PI / 3.1, 0.9, 2);
  lightBarLight.castShadow = true;
  lightBarLight.shadow.mapSize.set(512, 512);
  lightBarLight.shadow.bias = -0.0003;
  lightBarLight.shadow.normalBias = 0.015;
  lightBarLight.shadow.autoUpdate = false;
  lightBarLight.shadow.needsUpdate = true;
  lightBarLight.position.set(-0.6, 1.34, -1.74);
  lightBarLight.target.position.set(-0.6, 0.75, -1.5);
  scene.add(lightBarLight, lightBarLight.target);

  // Subtle Cool Twilight Grazing Rim on Install Laptop & Ribbed SSD
  const laptopRimLight = new THREE.PointLight(0x88bcff, 0.32, 1.85, 2);
  laptopRimLight.position.set(-0.08, 1.04, -1.28);
  scene.add(laptopRimLight);

  // Warm Tungsten Architect Desk Lamp SpotLight (soft diffused cone — zero blown-out wood glare!)
  const deskSpot = new THREE.SpotLight(0xffc878, 2.25, 4.2, Math.PI / 3.1, 1.0, 2);
  deskSpot.position.set(0.36, 1.24, -1.62);
  deskSpot.target.position.set(0.24, 0.75, -1.52);
  deskSpot.castShadow = true;
  deskSpot.shadow.mapSize.set(shadowHeroSize, shadowHeroSize);
  deskSpot.shadow.camera.near = 0.08;
  deskSpot.shadow.focus = 0.78;
  deskSpot.shadow.bias = -0.00025;
  deskSpot.shadow.normalBias = 0.008;
  deskSpot.shadow.radius = 2.6;
  deskSpot.shadow.intensity = 0.82;
  deskSpot.shadow.autoUpdate = false;
  deskSpot.shadow.needsUpdate = true;
  scene.add(deskSpot, deskSpot.target);

  // Warm Credenza Dome Lamp: Baked-Shadow Key SpotLight (espresso, phone stand, books, brass prism)
  const credenzaSpot = new THREE.SpotLight(0xffb45c, 2.85, 3.8, Math.PI / 2.25, 0.92, 2);
  credenzaSpot.position.set(2.4, 1.1, -2.08);
  credenzaSpot.target.position.set(1.72, 0.78, -2.06);
  credenzaSpot.castShadow = true;
  credenzaSpot.shadow.mapSize.set(shadowHeroSize, shadowHeroSize);
  credenzaSpot.shadow.camera.near = 0.08;
  credenzaSpot.shadow.focus = 0.76;
  credenzaSpot.shadow.bias = -0.00012;
  credenzaSpot.shadow.normalBias = 0.005;
  credenzaSpot.shadow.radius = 2.6;
  credenzaSpot.shadow.intensity = 0.96;
  credenzaSpot.shadow.autoUpdate = false;
  credenzaSpot.shadow.needsUpdate = true;
  scene.add(credenzaSpot, credenzaSpot.target);

  // Soft unshadowed 360° smoked-glass dome glow onto VNTU framed prints & credenza right (kept above floor)
  const credenzaFill = new THREE.PointLight(0xffa94d, 0.72, 1.05, 2);
  credenzaFill.position.set(2.4, 1.12, -2.14);
  scene.add(credenzaFill);

  // Warm Arched Floor Lamp: Baked-Shadow SpotLight (FAQ open notebook, pen, glasses & armchair)
  const loungeLamp = new THREE.SpotLight(0xffb662, 6.8, 3.6, Math.PI / 2.25, 0.9, 1.7);
  const loungeShadeGlow = new THREE.PointLight(0xffc978, 0, 2.8, 1.8);
  loungeShadeGlow.position.set(-2.52, 1.58, 1.6);
  loungeShadeGlow.castShadow = false;
  scene.add(loungeShadeGlow);

  // Tight left-corner fill behind floor lamp & curtains (zero spill onto right-wall frames)
  const loungeCornerFill = new THREE.PointLight(0xffbe6b, 0, 2.7, 1.6);
  loungeCornerFill.position.set(-3.12, 1.65, 1.95);
  loungeCornerFill.castShadow = false;
  scene.add(loungeCornerFill);

  // Soft room-wide ambient fill when full lights are ON (brightens dark corners)
  const roomFullFill = new THREE.PointLight(0xffe6c8, 0, 10.5, 1.2);
  roomFullFill.position.set(-0.2, 2.55, 0.2);
  roomFullFill.castShadow = false;
  scene.add(roomFullFill);
  loungeLamp.position.set(-2.52, 1.64, 1.6);
  loungeLamp.target.position.set(-1.82, 0.44, 1.32);
  loungeLamp.castShadow = true;
  loungeLamp.shadow.mapSize.set(shadowHeroSize, shadowHeroSize);
  loungeLamp.shadow.focus = 0.72;
  loungeLamp.shadow.bias = -0.00018;
  loungeLamp.shadow.normalBias = 0.01;
  loungeLamp.shadow.radius = 2.8;
  loungeLamp.shadow.intensity = 0.78;
  loungeLamp.shadow.autoUpdate = false;
  loungeLamp.shadow.needsUpdate = true;
  scene.add(loungeLamp, loungeLamp.target);

  // Soft Flickering Amber Candle Micro-Light (controlled inverse-square falloff — warm kiss without book blowout)
  const candleLight = new THREE.PointLight(0xff9c3b, 0.13, 0.78, 2.0);
  candleLight.position.set(-1.64, 0.545, 1.01);
  scene.add(candleLight);

  // Lightweight Invisible Proxy Hitboxes for <0.02ms Zero-Lag Raycasting!
  const hitboxMat = new THREE.MeshBasicMaterial({ visible: false });
  const interactiveHitboxes: THREE.Mesh[] = [];
  const addHitbox = (
    intentId: StudioIntentId,
    w: number,
    h: number,
    d: number,
    x: number,
    y: number,
    z: number
  ) => {
    const box = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), hitboxMat);
    box.position.set(x, y, z);
    box.userData.intentId = intentId;
    room.add(box);
    interactiveHitboxes.push(box);
  };
  // Detailed Physical Lever Wall Light Switch on the left wall (next to curtain/corner)
  let allLightsOn = callbacks.initialAllLightsOn ?? false;
  let switchHovered = false;
  const wallSwitchGroup = new THREE.Group();
  wallSwitchGroup.position.set(-3.533, 1.16, -2.06);
  wallSwitchGroup.rotation.y = Math.PI / 2;
  room.add(wallSwitchGroup);

  const switchPlateMat = new THREE.MeshStandardMaterial({
    color: 0x1e2430,
    roughness: 0.36,
    metalness: 0.55,
  });
  const switchPlate = new THREE.Mesh(new THREE.BoxGeometry(0.11, 0.165, 0.014), switchPlateMat);
  wallSwitchGroup.add(switchPlate);

  // Constant thin border + outer border that turns on for thicker hover feedback
  const switchHoverEdgeMat = new THREE.LineBasicMaterial({
    color: 0x94a3b8,
    transparent: true,
    opacity: 0.55,
  });
  const switchHoverEdges = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(0.114, 0.169, 0.016)),
    switchHoverEdgeMat
  );
  wallSwitchGroup.add(switchHoverEdges);

  const switchOuterHoverMat = new THREE.LineBasicMaterial({
    color: 0xfbbf24,
    transparent: true,
    opacity: 0,
  });
  const switchOuterHoverEdges = new THREE.LineSegments(
    new THREE.EdgesGeometry(new THREE.BoxGeometry(0.124, 0.179, 0.018)),
    switchOuterHoverMat
  );
  wallSwitchGroup.add(switchOuterHoverEdges);

  // Recessed inner bezel & brass corner screws
  const switchInnerBezel = new THREE.Mesh(
    new THREE.BoxGeometry(0.072, 0.11, 0.016),
    new THREE.MeshStandardMaterial({ color: 0x11151d, roughness: 0.5, metalness: 0.3 })
  );
  wallSwitchGroup.add(switchInnerBezel);

  [-0.064, 0.064].forEach((sy) => {
    const screw = new THREE.Mesh(new THREE.CylinderGeometry(0.004, 0.004, 0.005, 10), matBrass);
    screw.rotation.x = Math.PI / 2;
    screw.position.set(0, sy, 0.008);
    wallSwitchGroup.add(screw);
  });

  // Brass mounting collar nut + vertical lever slot
  const switchCollar = new THREE.Mesh(new THREE.CylinderGeometry(0.015, 0.018, 0.014, 6), matBrass);
  switchCollar.rotation.x = Math.PI / 2;
  switchCollar.position.set(0, 0, 0.011);
  wallSwitchGroup.add(switchCollar);

  // Physical metal toggle lever (tilts up when ON, down when OFF)
  const switchRocker = new THREE.Group();
  switchRocker.position.set(0, 0, 0.016);
  switchRocker.rotation.x = allLightsOn ? -0.45 : 0.45;
  wallSwitchGroup.add(switchRocker);

  const leverShaft = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0045, 0.0075, 0.052, 12),
    matBrushedAlum
  );
  leverShaft.rotation.x = Math.PI / 2;
  leverShaft.position.set(0, 0, 0.024);
  switchRocker.add(leverShaft);

  const leverTip = new THREE.Mesh(new THREE.SphereGeometry(0.009, 12, 12), matBrass);
  leverTip.position.set(0, 0, 0.052);
  switchRocker.add(leverTip);

  // Blue (Eco/OFF) / Amber (ON) indicator LED bar on the plate
  const switchLedMat = new THREE.MeshBasicMaterial({ color: allLightsOn ? 0xfbbf24 : 0x38bdf8 });
  const switchLedBar = new THREE.Mesh(new THREE.BoxGeometry(0.038, 0.006, 0.005), switchLedMat);
  switchLedBar.position.set(0, -0.042, 0.01);
  wallSwitchGroup.add(switchLedBar);

  const switchHitbox = new THREE.Mesh(
    new THREE.BoxGeometry(0.26, 0.30, 0.16),
    new THREE.MeshBasicMaterial({ visible: false })
  );
  switchHitbox.userData.isLightSwitch = true;
  wallSwitchGroup.add(switchHitbox);

  addHitbox('features', 0.95, 0.48, 0.35, -0.6, 1.1, -1.86);
  addHitbox('install', 0.68, 0.38, 0.56, 0.25, 0.9, -1.58);
  addHitbox('team', 2.4, 0.82, 0.25, -0.12, 2.08, -2.26);
  addHitbox('authors', 1.65, 1.25, 0.58, 1.92, 1.2, -2.14);
  addHitbox('faq', 0.92, 0.36, 0.92, -1.42, 0.48, 1.24);

  // ---------------------------------------------------------------------------
  // 6b. 4 CUSTOM 3D AUTHOR FRAMES ON THE SLAT WALL (Solid Wood + Glass + Protruding Plaques)
  // ---------------------------------------------------------------------------
  const authorWallGroup = new THREE.Group();
  authorWallGroup.position.set(-0.12, 2.08, -2.31);
  room.add(authorWallGroup);

  const solidWoodMat = new THREE.MeshStandardMaterial({
    color: 0x3b2719,
    roughness: 0.48,
    metalness: 0.06,
  });
  // Static brushed-gold material for all 4 gallery picture-light bars (no moving sheen band).
  const picLightBarMat = new THREE.MeshStandardMaterial({
    color: 0xc9a33c,
    roughness: 0.62,
    metalness: 0.55,
    envMapIntensity: 0.6,
  });
  // Oleksandr's baroque gold frame: subtle uniform warm luster pulse (no right-to-left traveling dot).
  const baroqueGoldMat = new THREE.MeshStandardMaterial({
    color: 0xc9a33c,
    roughness: 0.62,
    metalness: 0.55,
    envMapIntensity: 0.6,
    emissive: 0xffd56a,
    emissiveIntensity: 0.08,
  });
  const baroqueGoldTopRightMat = new THREE.MeshStandardMaterial({
    color: 0xb38d2d,
    roughness: 0.94,
    metalness: 0.18,
    envMapIntensity: 0.28,
    emissive: 0xffd56a,
    emissiveIntensity: 0.05,
  });
  const titaniumFrameMat = new THREE.MeshStandardMaterial({
    color: 0x262c38,
    roughness: 0.32,
    metalness: 0.72,
  });
  const brickFrame = createBrickFrameTexture(maxAniso);
  trackTex(brickFrame.map);
  trackTex(brickFrame.emissiveMap);
  trackTex(brickFrame.glowMap);
  const brickFrameMat = new THREE.MeshStandardMaterial({
    map: brickFrame.map,
    emissive: 0xffffff,
    emissiveMap: brickFrame.emissiveMap,
    emissiveIntensity: 0,
    roughness: 0.78,
    metalness: 0.04,
  });
  // Additive pre-blurred halo plane: delivers a silky threshold-free white glow regardless of room lights / bloomPass.
  const brickGlowMat = new THREE.MeshBasicMaterial({
    map: brickFrame.glowMap,
    color: 0xffffff,
    transparent: true,
    opacity: 0,
    blending: THREE.AdditiveBlending,
    depthWrite: false,
  });
  const rgbShimmerUniforms = { uTime: { value: 0 } };
  // Yaroslav's middle-step symmetric beam shader:
  // Order: Red -> Cyan-Blue -> Lime-Green -> Yellow -> Red (Yellow and Blue never touch!)
  const yaroslavStepUniforms = {
    uTime: rgbShimmerUniforms.uTime,
    uFrameCenter: { value: new THREE.Vector3(-0.12 - 0.84, 2.08, -2.31) },
  };
  const yaroslavBeamMat = new THREE.ShaderMaterial({
    uniforms: yaroslavStepUniforms,
    vertexShader: `
      varying vec3 vWorldPos;
      void main() {
        vec4 wp = modelMatrix * vec4(position, 1.0);
        vWorldPos = wp.xyz;
        gl_Position = projectionMatrix * viewMatrix * wp;
      }
    `,
    fragmentShader: `
      uniform float uTime;
      uniform vec3 uFrameCenter;
      varying vec3 vWorldPos;

      vec3 paletteColor(int idx) {
        // Deep saturated ACES-safe linear RGB so colors stay vivid (never pastel/bleached) under lights or bloom
        if (idx == 0) return vec3(0.72, 0.015, 0.025); // Rich Crimson Red
        if (idx == 1) return vec3(0.00, 0.36, 0.84);   // Vivid Cyan-Blue
        if (idx == 2) return vec3(0.14, 0.68, 0.01);   // Vibrant Lime-Green
        return vec3(0.84, 0.56, 0.00);                 // Rich Golden Yellow
      }

      void main() {
        vec2 lp = vWorldPos.xy - uFrameCenter.xy;
        // Middle step centerline half-extents (matches mitered baguette Step 2: hw=0.211, hh=0.281)
        float hw = 0.211;
        float hh = 0.281;
        float halfP = 2.0 * (hw + hh);
        // Split symmetrically along exact 45-degree corner diagonals from top-left (q=0) to bottom-right (q=1)
        bool horizRail = (abs(lp.y) - hh) > (abs(lp.x) - hw);
        float d;
        if (horizRail) {
          if (lp.y >= 0.0) {
            d = clamp(lp.x + hw, 0.0, 2.0 * hw);                // Top rail: TL -> TR
          } else {
            d = 2.0 * hh + clamp(lp.x + hw, 0.0, 2.0 * hw);     // Bottom rail: BL -> BR
          }
        } else {
          if (lp.x <= 0.0) {
            d = clamp(hh - lp.y, 0.0, 2.0 * hh);                // Left rail: TL -> BL
          } else {
            d = 2.0 * hw + clamp(hh - lp.y, 0.0, 2.0 * hh);     // Right rail: TR -> BR
          }
        }
        float q = clamp(d / halfP, 0.0, 1.0);

        float phaseDur = 2.6;
        float totalT = uTime / phaseDur;
        float phaseF = mod(totalT, 4.0);
        int idx = int(floor(phaseF));
        float u = fract(phaseF);
        int nextIdx = idx + 1;
        if (nextIdx >= 4) nextIdx = 0;

        // Alternate diagonal sweep direction every phase:
        // 0: Red->Blue (TL->BR), 1: Blue->Green (BR->TL), 2: Green->Yellow (TL->BR), 3: Yellow->Red (BR->TL)
        float p = (idx == 0 || idx == 2) ? q : (1.0 - q);

        vec3 bgCol = paletteColor(idx);
        vec3 nextCol = paletteColor(nextIdx);

        // Travel cleanly from behind the entry corner (-0.26) past the exit corner (1.26)
        // so converging lines visibly enter the corner and vanish completely before resting.
        float travelStart = 0.06;
        float travelEnd = 0.84;
        float travelT = clamp((u - travelStart) / (travelEnd - travelStart), 0.0, 1.0);
        float head = mix(-0.26, 1.26, travelT);

        // Strictly ascending smoothstep edges (GLSL ES safe) to repaint cleanly behind the traveling beam
        float fillMask = 1.0 - smoothstep(head - 0.10, head + 0.015, p);
        vec3 baseCol = mix(bgCol, nextCol, fillMask);

        // Vivid saturated comet beam (uses safe squaring to avoid pow(negative, 2.0) NaN/flicker on WebGL)
        float dist = p - head;
        float coreD = dist / 0.042;
        float haloD = dist / 0.085;
        float core = exp(-coreD * coreD);
        float halo = exp(-haloD * haloD);
        // Strictly 0 before leaving entry corner and after sinking into exit corner (zero lingering glow)
        float beamActive = smoothstep(-0.26, -0.14, head) * (1.0 - smoothstep(1.12, 1.26, head));

        vec3 beamCol = mix(nextCol, vec3(1.0, 0.98, 0.95), 0.22);
        // Uniform time breath on baseCol only (independent of nextCol & p) ensures a seamless phase boundary
        vec3 finalCol = baseCol * (0.82 + 0.025 * sin(uTime * 2.2))
          + beamCol * (halo * 0.34 + core * 0.56) * beamActive;
        gl_FragColor = vec4(finalCol, 1.0);
      }
    `,
  });
  // Anti-reflective museum glass: removes the milky haze over photos and dark plaque typography.
  const frameGlassMat = new THREE.MeshStandardMaterial({
    color: 0xffffff,
    transparent: true,
    opacity: 0.035,
    roughness: 0.14,
    metalness: 0.05,
    envMapIntensity: 0.35,
    depthWrite: false,
  });

  const rgbPerimeterMat = new THREE.ShaderMaterial({
    uniforms: rgbShimmerUniforms,
    vertexShader: `
      varying vec3 vWorldPos;
      void main() {
        vec4 wp = modelMatrix * vec4(position, 1.0);
        vWorldPos = wp.xyz;
        gl_Position = projectionMatrix * viewMatrix * wp;
      }
    `,
    fragmentShader: `
      uniform float uTime;
      varying vec3 vWorldPos;
      vec3 hsv2rgb(vec3 c) {
        vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
        vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
        return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
      }
      void main() {
        float phase = fract(vWorldPos.x * 1.45 - uTime * 0.22);
        // Controlled linear luminance so Vitalii's RGB rainbow stays vividly saturated under bloom/full lights
        vec3 col = hsv2rgb(vec3(phase, 0.96, 0.62));
        gl_FragColor = vec4(col, 1.0);
      }
    `,
  });

  reportProgress(86, 'room');
  await yieldToMain();
  if (disposed) return;

  const authorsData = [
    {
      x: -0.84,
      name: 'YAROSLAV SYCH',
      roleUk: 'ТІМ ЛІД · ДОКУМЕНТАЦІЯ',
      descUk: 'Візія, харнес агента, документація та практична/теоретична участь у всіх частинах проєкту',
      roleEn: 'TEAM LEAD · DOCUMENTATION',
      descEn: 'Vision, agent harness, documentation & practical/theoretical involvement in all parts of the project',
      email: 'yaroslav.sych.official@gmail.com',
      github: 'github.com/iberikofer',
      githubUrl: 'https://github.com/iberikofer',
      photoUrl: '/team/yaroslav.png',
      accent: '#69d719',
      style: 'titanium' as const,
      roleStyle: 'solid' as const,
    },
    {
      x: -0.28,
      name: 'OLEKSANDR KOVAL',
      roleUk: 'ШІ · 3Д',
      descUk: 'AI-пайплайн, локальні й хмарні LLM, STT/TTS, 3D-аватар та інтерактивна сцена',
      roleEn: 'AI · 3D',
      descEn: 'AI pipeline, local & cloud LLMs, STT/TTS, 3D avatar & interactive studio scene',
      email: 'oleksandr.kov.dm@gmail.com',
      github: 'github.com/oleksandkov',
      githubUrl: 'https://github.com/oleksandkov',
      photoUrl: '/team/oleksandr.png',
      accent: '#fbbf24',
      style: 'baroque' as const,
      roleStyle: 'solid' as const,
    },
    {
      x: 0.28,
      name: 'RUDENKO DANYIL',
      roleUk: 'БЕКЕНД · АРХІТЕКТУРА',
      descUk: '.NET 9 API, PostgreSQL, JWT, SQLCipher, хмарна синхронізація й автотести',
      roleEn: 'BACKEND · ARCHITECTURE',
      descEn: '.NET 9 API, PostgreSQL, JWT, SQLCipher, cloud sync & automated test suites',
      email: 'twnckc@gmail.com',
      github: 'github.com/DidoraRudenko',
      githubUrl: 'https://github.com/DidoraRudenko',
      accent: '#c85a44',
      style: 'brick' as const,
      roleStyle: 'solid' as 'solid' | 'brick' | 'rgb',
    },
    {
      x: 0.84,
      name: 'KAPLANSKYI VITALII',
      roleUk: 'UI/UX · ВЕБ/ДЕСКТОП',
      descUk: 'Qt 6 Desktop, Next.js Web, дизайн-система, адаптивні екрани та локалізація',
      roleEn: 'UI/UX · WEB/DESKTOP',
      descEn: 'Qt 6 Desktop, Next.js Web, design system, responsive UI & UK/EN localization',
      email: 'peakmartial0@gmail.com',
      github: 'github.com/immmn',
      githubUrl: 'https://github.com/immmn',
      accent: '#38bdf8',
      style: 'rgb' as const,
      roleStyle: 'solid' as 'solid' | 'brick' | 'rgb',
    },
  ];

  const fw = 0.44;
  const fh = 0.58;
  const railT = 0.032;
  const railD = 0.042;
  const authorWashMats: THREE.MeshBasicMaterial[] = [];
  const authorLedMats: THREE.MeshStandardMaterial[] = [];
  const authorLinkHitboxes: THREE.Mesh[] = [];
  const authorFrameHitboxes: THREE.Mesh[] = [];
  const authorFocusBlends: number[] = [];

  // Single shared rear wall-grazer PointLight that glides to the hovered/focused frame.
  // Eliminates 7 PointLights from every room shader (prevents ANGLE/D3D11 compile hangs & boosts FPS!).
  const authorHoverLight = new THREE.PointLight(0xffc368, 0, 1.9, 1.35);
  authorHoverLight.position.set(-0.84, -0.39, -0.09);
  authorHoverLight.castShadow = false;
  authorWallGroup.add(authorHoverLight);
  let lastActiveAuthorLightIdx = 0;

  // Feathered vertical spotlight cone painted onto the walnut slats behind & BELOW each frame
  const createGallerySpotWashTex = () => {
    const c = document.createElement('canvas');
    c.width = 256;
    c.height = 512;
    const ctx = c.getContext('2d')!;
    ctx.clearRect(0, 0, c.width, c.height);

    // Rich focused warm gallery pool descending far past the bottom edge of the frame onto the slats
    const topCone = ctx.createRadialGradient(128, 92, 16, 128, 285, 235);
    topCone.addColorStop(0.0, 'rgba(255, 228, 170, 0.98)');
    topCone.addColorStop(0.28, 'rgba(255, 202, 122, 0.72)');
    topCone.addColorStop(0.62, 'rgba(255, 178, 86, 0.36)');
    topCone.addColorStop(1.0, 'rgba(255, 162, 68, 0.0)');
    ctx.fillStyle = topCone;
    ctx.fillRect(0, 0, c.width, c.height);

    // Soft side fade so the beam forms a crisp vertical gallery pool on the slats
    ctx.globalCompositeOperation = 'destination-in';
    const sideMask = ctx.createLinearGradient(0, 0, c.width, 0);
    sideMask.addColorStop(0.0, 'rgba(0,0,0,0)');
    sideMask.addColorStop(0.16, 'rgba(0,0,0,1)');
    sideMask.addColorStop(0.84, 'rgba(0,0,0,1)');
    sideMask.addColorStop(1.0, 'rgba(0,0,0,0)');
    ctx.fillStyle = sideMask;
    ctx.fillRect(0, 0, c.width, c.height);

    const tex = new THREE.CanvasTexture(c);
    tex.colorSpace = THREE.SRGBColorSpace;
    tex.minFilter = THREE.LinearFilter;
    tex.magFilter = THREE.LinearFilter;
    return tex;
  };
  const gallerySpotWashTex = trackTex(createGallerySpotWashTex());
  const authorLocaleBindings: Array<{
    a: (typeof authorsData)[number];
    plaqueMat: THREE.MeshStandardMaterial;
    texUk: THREE.CanvasTexture;
    texEn: THREE.CanvasTexture | null;
    rgbMat?: THREE.ShaderMaterial;
    maskUk?: THREE.CanvasTexture;
    maskEn?: THREE.CanvasTexture | null;
  }> = [];

  authorsData.forEach((a, idx) => {
    const fg = new THREE.Group();
    fg.position.set(a.x, 0, 0);
    authorWallGroup.add(fg);

    const frameHit = new THREE.Mesh(
      new THREE.BoxGeometry(a.style === 'titanium' ? 0.506 : fw + 0.04, a.style === 'titanium' ? 0.646 : fh + 0.04, 0.085),
      new THREE.MeshBasicMaterial({ visible: false })
    );
    frameHit.position.set(0, 0, railD / 2);
    frameHit.userData = { authorIndex: idx };
    fg.add(frameHit);
    authorFrameHitboxes.push(frameHit);

    if (a.style === 'brick') {
      // Full-aspect 1:1.32 backing box so Tetris brick polyominoes render at true proportions
      const brickBacking = new THREE.Mesh(
        new THREE.BoxGeometry(fw, fh, railD),
        brickFrameMat
      );
      brickBacking.position.set(0, 0, railD / 2);
      fg.add(brickBacking);
      // Positioned cleanly between brick front (z=0.042) and opaque plaque front (z=0.043) so glow wraps only the mortar border.
      const brickGlowOverlay = new THREE.Mesh(
        new THREE.PlaneGeometry(fw, fh),
        brickGlowMat
      );
      brickGlowOverlay.position.set(0, 0, railD + 0.0004);
      fg.add(brickGlowOverlay);
    } else if (a.style === 'titanium') {
      // Classic mitered 3-stepped black baguette frame (45° corner seams + sloped chamfers like a real gallery molding):
      // Sweeps a [inwardOffset, zHeight] profile around all 4 corners with unshared flat-faceted normals so every ridge catches light!
      const buildMiteredBaguette = (
        outerW: number,
        outerH: number,
        profile: Array<[number, number]>,
        mat: THREE.Material,
        facetShade?: number[]
      ) => {
        const hw = outerW * 0.5;
        const hh = outerH * 0.5;
        const corners: Array<[number, number, number, number]> = [
          [-hw, hh, 1, -1],   // TL
          [hw, hh, -1, -1],   // TR
          [hw, -hh, -1, 1],   // BR
          [-hw, -hh, 1, 1],   // BL
        ];
        const pos: number[] = [];
        const cols: number[] = [];
        const pushQuad = (
          ax: number, ay: number, az: number,
          bx: number, by: number, bz: number,
          cx: number, cy: number, cz: number,
          dx: number, dy: number, dz: number,
          shade: number
        ) => {
          pos.push(ax, ay, az, bx, by, bz, cx, cy, cz);
          pos.push(ax, ay, az, cx, cy, cz, dx, dy, dz);
          if (facetShade) {
            for (let k = 0; k < 6; k++) cols.push(shade, shade, shade);
          }
        };
        for (let s = 0; s < 4; s++) {
          const [c0x, c0y, d0x, d0y] = corners[s];
          const [c1x, c1y, d1x, d1y] = corners[(s + 1) % 4];
          // Give top/left ridges slightly brighter subtle catchlight vs bottom/right for real 3D sculptural depth
          const sideBias = s === 0 ? 1.12 : s === 3 ? 0.92 : s === 1 ? 0.96 : 0.80;
          for (let p = 0; p < profile.length - 1; p++) {
            const [off0, z0] = profile[p];
            const [off1, z1] = profile[p + 1];
            const a0x = c0x + d0x * off0;
            const a0y = c0y + d0y * off0;
            const b0x = c1x + d1x * off0;
            const b0y = c1y + d1y * off0;
            const b1x = c1x + d1x * off1;
            const b1y = c1y + d1y * off1;
            const a1x = c0x + d0x * off1;
            const a1y = c0y + d0y * off1;
            const sVal = facetShade ? (facetShade[p] ?? 1.0) * sideBias : 1.0;
            pushQuad(
              a1x, a1y, z1,
              b1x, b1y, z1,
              b0x, b0y, z0,
              a0x, a0y, z0,
              sVal
            );
          }
        }
        const geo = new THREE.BufferGeometry();
        geo.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3));
        if (facetShade) {
          geo.setAttribute('color', new THREE.Float32BufferAttribute(cols, 3));
        }
        geo.computeVertexNormals();
        const mesh = new THREE.Mesh(geo, mat);
        fg.add(mesh);
      };

      const outerW = 0.496;
      const outerH = 0.636;
      // Outer matte-black baguette stair with baked per-facet relief so every chamfer reads clearly straight-on
      const outerProfile: Array<[number, number]> = [
        [0.000, 0.000],
        [0.000, 0.072],
        [0.006, 0.082],
        [0.020, 0.082],
        [0.026, 0.068],
        [0.029, 0.064],
      ];
      const outerShade = [0.46, 1.35, 0.92, 0.42, 0.68];
      // Middle recessed animated beam channel (carries alternating TL<->BR diagonal shader)
      const middleBeamProfile: Array<[number, number]> = [
        [0.029, 0.064],
        [0.032, 0.059],
        [0.044, 0.059],
        [0.047, 0.052],
      ];
      // Inner narrow baguette bezel stepping down right onto the portrait (proud of plaque front z=0.043)
      const innerProfile: Array<[number, number]> = [
        [0.047, 0.052],
        [0.052, 0.046],
        [0.062, 0.046],
        [0.066, 0.038],
      ];
      const innerShade = [1.28, 0.85, 0.48];

      // Readable dark graphite (never collapses into flat #000000) so the stepped baguette volume shines
      const baguetteBlackMat = new THREE.MeshStandardMaterial({
        color: 0x3b4352,
        roughness: 0.44,
        metalness: 0.46,
        envMapIntensity: 1.2,
        vertexColors: true,
        side: THREE.DoubleSide,
      });
      const baguetteInnerMat = new THREE.MeshStandardMaterial({
        color: 0x4b5568,
        roughness: 0.38,
        metalness: 0.50,
        envMapIntensity: 1.28,
        vertexColors: true,
        side: THREE.DoubleSide,
      });
      const yaroslavBeamDoubleMat = yaroslavBeamMat;
      yaroslavBeamDoubleMat.side = THREE.DoubleSide;

      buildMiteredBaguette(outerW, outerH, outerProfile, baguetteBlackMat, outerShade);
      buildMiteredBaguette(outerW, outerH, middleBeamProfile, yaroslavBeamDoubleMat);
      buildMiteredBaguette(outerW, outerH, innerProfile, baguetteInnerMat, innerShade);
    } else {
      const outerMat =
        a.style === 'baroque'
          ? baroqueGoldMat
          : solidWoodMat;

      const topRail = new THREE.Mesh(new THREE.BoxGeometry(fw, railT, railD), outerMat);
      topRail.position.set(0, fh / 2 - railT / 2, railD / 2);
      const botRail = new THREE.Mesh(new THREE.BoxGeometry(fw, railT, railD), outerMat);
      botRail.position.set(0, -fh / 2 + railT / 2, railD / 2);
      const leftRail = new THREE.Mesh(new THREE.BoxGeometry(railT, fh - railT * 2, railD), outerMat);
      leftRail.position.set(-fw / 2 + railT / 2, 0, railD / 2);
      const rightRail = new THREE.Mesh(new THREE.BoxGeometry(railT, fh - railT * 2, railD), outerMat);
      rightRail.position.set(fw / 2 - railT / 2, 0, railD / 2);
      fg.add(topRail, botRail, leftRail, rightRail);
    }

    if (a.style === 'rgb') {
      const stripT = 0.015;
      const stripD = 0.01;
      const stripZ = railD + 0.003;
      const totalW = fw + 0.008;
      const totalH = fh + 0.008;
      const sTop = new THREE.Mesh(new THREE.BoxGeometry(totalW, stripT, stripD), rgbPerimeterMat);
      sTop.position.set(0, totalH / 2 - stripT / 2, stripZ);
      const sBot = new THREE.Mesh(new THREE.BoxGeometry(totalW, stripT, stripD), rgbPerimeterMat);
      sBot.position.set(0, -totalH / 2 + stripT / 2, stripZ);
      const sLeft = new THREE.Mesh(
        new THREE.BoxGeometry(stripT, totalH - stripT * 2, stripD),
        rgbPerimeterMat
      );
      sLeft.position.set(-totalW / 2 + stripT / 2, 0, stripZ);
      const sRight = new THREE.Mesh(
        new THREE.BoxGeometry(stripT, totalH - stripT * 2, stripD),
        rgbPerimeterMat
      );
      sRight.position.set(totalW / 2 - stripT / 2, 0, stripZ);
      fg.add(sTop, sBot, sLeft, sRight);
    } else if (a.style === 'baroque') {
      // Inner ornate stepped gold molding
      const innerT = 0.012;
      const innerW = fw - railT * 1.5;
      const innerH = fh - railT * 1.5;
      const iTop = new THREE.Mesh(new THREE.BoxGeometry(innerW, innerT, 0.014), baroqueGoldMat);
      iTop.position.set(0, innerH / 2 - innerT / 2, railD + 0.004);
      const iBot = new THREE.Mesh(new THREE.BoxGeometry(innerW, innerT, 0.014), baroqueGoldMat);
      iBot.position.set(0, -innerH / 2 + innerT / 2, railD + 0.004);
      const iLeft = new THREE.Mesh(new THREE.BoxGeometry(innerT, innerH - innerT * 2, 0.014), baroqueGoldMat);
      iLeft.position.set(-innerW / 2 + innerT / 2, 0, railD + 0.004);
      const iRight = new THREE.Mesh(new THREE.BoxGeometry(innerT, innerH - innerT * 2, 0.014), baroqueGoldMat);
      iRight.position.set(innerW / 2 - innerT / 2, 0, railD + 0.004);
      fg.add(iTop, iBot, iLeft, iRight);

      // Double-tiered corner rosettes
      const corners = [
        [-fw / 2 + 0.016, fh / 2 - 0.016],
        [fw / 2 - 0.016, fh / 2 - 0.016],
        [-fw / 2 + 0.016, -fh / 2 + 0.016],
        [fw / 2 - 0.016, -fh / 2 + 0.016],
      ];
      corners.forEach(([cx, cy]) => {
        // Tone down specular reflection on the top-right rosette so it matches the left corner without bloom glare.
        const rosetteMat = cx > 0 && cy > 0 ? baroqueGoldTopRightMat : baroqueGoldMat;
        const outerR = new THREE.Mesh(new THREE.CylinderGeometry(0.028, 0.032, 0.016, 40), rosetteMat);
        outerR.rotation.x = Math.PI / 2;
        outerR.position.set(cx, cy, railD + 0.006);
        const innerR = new THREE.Mesh(new THREE.CylinderGeometry(0.014, 0.016, 0.012, 32), rosetteMat);
        innerR.rotation.x = Math.PI / 2;
        innerR.position.set(cx, cy, railD + 0.014);
        fg.add(outerR, innerR);
      });

      // Top & bottom baroque crest medallions (tone down top crest to avoid white specular glare)
      [fh / 2 - 0.006, -fh / 2 + 0.006].forEach((cy) => {
        const crestMat = cy > 0 ? baroqueGoldTopRightMat : baroqueGoldMat;
        const crest = new THREE.Mesh(new THREE.CylinderGeometry(0.022, 0.028, 0.018, 48), crestMat);
        crest.rotation.x = Math.PI / 2;
        crest.scale.set(1.6, 1, 0.85);
        crest.position.set(0, cy, railD + 0.008);
        fg.add(crest);
      });
    } else if (a.style === 'titanium') {
      // Stepped matte-black frame + animated middle-step beam shader are built above.
    }

    const texUk = trackTex(
      createAuthorPlaqueTexture(
        a.name,
        a.roleUk,
        a.descUk,
        a.accent,
        false,
        maxAniso,
        a.roleStyle,
        a.email,
        a.github,
        a.photoUrl
      )
    );
    // Matte photo-print finish with subtle soft self-illumination so portraits & text stay vivid without washout.
    const plaqueMat = new THREE.MeshStandardMaterial({
      map: texUk,
      emissive: 0xffffff,
      emissiveMap: texUk,
      emissiveIntensity: 0.30,
      roughness: 0.92,
      metalness: 0.0,
      envMapIntensity: 0.16,
    });
    const plaque = new THREE.Mesh(
      new THREE.BoxGeometry(fw - railT * 2.1, fh - railT * 2.1, 0.022),
      plaqueMat
    );
    plaque.position.set(0, 0, 0.032);
    fg.add(plaque);

    const emailHit = new THREE.Mesh(new THREE.BoxGeometry(fw - 0.06, 0.03, 0.024), hitboxMat);
    emailHit.position.set(0, -0.171, 0.048);
    emailHit.userData.label = a.email;
    emailHit.userData.href = `mailto:${a.email}`;
    emailHit.userData.authorIndex = idx;
    fg.add(emailHit);
    authorLinkHitboxes.push(emailHit);

    const githubHit = new THREE.Mesh(new THREE.BoxGeometry(fw - 0.06, 0.03, 0.024), hitboxMat);
    githubHit.position.set(0, -0.201, 0.048);
    githubHit.userData.label = a.github;
    githubHit.userData.href = a.githubUrl;
    githubHit.userData.authorIndex = idx;
    fg.add(githubHit);
    authorLinkHitboxes.push(githubHit);

    if (a.roleStyle === 'rgb') {
      const maskUk = trackTex(createRgbRoleMaskTexture(a.roleUk, maxAniso));
      const rgbRoleMat = new THREE.ShaderMaterial({
        transparent: true,
        uniforms: {
          uTime: rgbShimmerUniforms.uTime,
          uMask: { value: maskUk },
        },
        vertexShader: `
          varying vec2 vUv;
          varying vec3 vWorldPos;
          void main() {
            vUv = uv;
            vec4 wp = modelMatrix * vec4(position, 1.0);
            vWorldPos = wp.xyz;
            gl_Position = projectionMatrix * viewMatrix * wp;
          }
        `,
        fragmentShader: `
          uniform float uTime;
          uniform sampler2D uMask;
          varying vec2 vUv;
          varying vec3 vWorldPos;
          vec3 hsv2rgb(vec3 c) {
            vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
            vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
            return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
          }
          void main() {
            float alpha = texture2D(uMask, vUv).a;
            if (alpha < 0.05) discard;
            float phase = fract(vWorldPos.x * 1.45 - uTime * 0.22);
            gl_FragColor = vec4(hsv2rgb(vec3(phase, 0.85, 0.98)), alpha);
          }
        `,
      });
      const roleOverlay = new THREE.Mesh(
        new THREE.PlaneGeometry(fw - railT * 2.1, (fh - railT * 2.1) * 0.125),
        rgbRoleMat
      );
      roleOverlay.position.set(0, -0.0633, 0.044);
      fg.add(roleOverlay);
      authorLocaleBindings.push({ a, plaqueMat, texUk, texEn: null, rgbMat: rgbRoleMat, maskUk, maskEn: null });
    } else {
      authorLocaleBindings.push({ a, plaqueMat, texUk, texEn: null });
    }

    const glass = new THREE.Mesh(
      new THREE.PlaneGeometry(fw - railT * 1.9, fh - railT * 1.9),
      frameGlassMat
    );
    glass.position.set(0, 0, a.style === 'titanium' ? 0.0445 : railD + 0.004);
    fg.add(glass);

    // Mini gallery picture-light bar above each frame + warm emissive LED strip
    const picLightArm = new THREE.Mesh(
      new THREE.BoxGeometry(0.014, 0.012, 0.11),
      titaniumFrameMat
    );
    picLightArm.position.set(0, fh / 2 + 0.045, 0.055);
    fg.add(picLightArm);

    const picLightBar = new THREE.Mesh(
      new THREE.BoxGeometry(0.2, 0.016, 0.026),
      picLightBarMat
    );
    picLightBar.position.set(0, fh / 2 + 0.045, 0.11);
    fg.add(picLightBar);

    const ledMat = new THREE.MeshStandardMaterial({
      color: 0xffdf9e,
      emissive: 0xffc870,
      emissiveIntensity: 0.15,
      roughness: 0.2,
    });
    authorLedMats.push(ledMat);
    const picLightLed = new THREE.Mesh(
      new THREE.BoxGeometry(0.18, 0.005, 0.014),
      ledMat
    );
    picLightLed.position.set(0, fh / 2 + 0.036, 0.11);
    fg.add(picLightLed);

    // Soft wall-wash decal directly on the walnut slats behind and far BELOW the frame (lights the wall without touching the portrait!)
    const washMat = new THREE.MeshBasicMaterial({
      map: gallerySpotWashTex,
      color: 0xffcf7d,
      transparent: true,
      opacity: 0,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
    });
    const washMesh = new THREE.Mesh(new THREE.PlaneGeometry(0.76, 1.56), washMat);
    washMesh.position.set(0, -0.26, -0.174);
    fg.add(washMesh);
    authorWashMats.push(washMat);
    authorFocusBlends.push(0);
  });

  // 3D Hover Beacon Ring disabled in-scene; rendered in z-[15] SVG overlay above the scrim so it stays bright
  const beaconMat = new THREE.MeshBasicMaterial({
    color: 0xffcf66,
    transparent: true,
    opacity: 0,
    depthTest: false,
    side: THREE.DoubleSide,
  });
  const hoverBeacon = new THREE.Mesh(new THREE.RingGeometry(0.032, 0.044, 28), beaconMat);
  hoverBeacon.visible = false;
  hoverBeacon.renderOrder = 10;
  scene.add(hoverBeacon);

  const intentBeaconAnchors: Record<StudioIntentId, THREE.Vector3> = {
    overview: new THREE.Vector3(0, 1.5, 0),
    features: new THREE.Vector3(-0.6, 1.16, -1.86),
    install: new THREE.Vector3(0.32, 1.08, -1.56),
    team: new THREE.Vector3(-0.12, 2.08, -2.22),
    authors: new THREE.Vector3(1.72, 1.06, -1.96),
    faq: new THREE.Vector3(-1.42, 0.54, 1.24),
  };

  // ---------------------------------------------------------------------------
  // 7. LAZY POSTER & MP4 VIDEO LOADER (loads strictly AFTER preloader disappears) + SHADER WARMUP
  // ---------------------------------------------------------------------------
    // Lazily pre-warm MP4 video shortly after loader hides (never blocks initial load or first Features click)
    const scheduleVideoPrewarm = () => {
      if (disposed || videoPrewarmTimer) return;
      videoPrewarmTimer = window.setTimeout(() => {
        videoPrewarmTimer = 0;
        if (!disposed) ensureVideoLoaded();
      }, 950);
    };
    const ensurePosterLoaded = () => {
    if (disposed || posterRequested) return;
    posterRequested = true;
    const loader = new THREE.TextureLoader();
    loader.load(
      '/video/interviewer-poster.webp',
      (tex) => {
        if (disposed) {
          tex.dispose();
          return;
        }
        tex.colorSpace = THREE.SRGBColorSpace;
        tex.minFilter = THREE.LinearFilter;
        tex.magFilter = THREE.LinearFilter;
        tex.generateMipmaps = false;
        posterTex = tex;
        avatarScreenMat.color.setHex(0x000000);
        avatarScreenMat.emissiveMap = tex;
        avatarScreenMat.needsUpdate = true;
        posterLoaded = true;
        scheduleVideoPrewarm();
      },
      undefined,
      () => {
        // Leave dark backing if poster fails to load
        scheduleVideoPrewarm();
      }
    );
  };

  const ensureVideoLoaded = () => {
    if (disposed || videoEl) return;
    const vid = document.createElement('video');
    vid.src = '/video/interviewer-loop.mp4';
    vid.muted = true;
    vid.defaultMuted = true;
    vid.loop = true;
    vid.playsInline = true;
    vid.preload = 'auto';
    vid.setAttribute('playsinline', '');
    vid.setAttribute('muted', '');

    const markFrameReady = () => {
      if (disposed || videoFrameReady) return;
      if (vid.readyState >= 2) {
        videoFrameReady = true;
      }
    };
    vid.addEventListener('loadeddata', markFrameReady);
    vid.addEventListener('canplay', markFrameReady);
    vid.addEventListener('playing', () => {
      if (typeof vid.requestVideoFrameCallback === 'function') {
        vid.requestVideoFrameCallback(() => {
          if (!disposed) videoFrameReady = true;
        });
      } else {
        markFrameReady();
      }
    });

    const tex = new THREE.VideoTexture(vid);
    tex.colorSpace = THREE.SRGBColorSpace;
    tex.minFilter = THREE.LinearFilter;
    tex.magFilter = THREE.LinearFilter;
    tex.generateMipmaps = false;

    videoEl = vid;
    videoTex = tex;
    avatarVideoMat.emissiveMap = tex;
    avatarVideoMat.needsUpdate = true;
  };

  let readyFired = false;
  let bootReadyMs = 0;

  const finalizeReady = async () => {
    if (disposed || readyFired || !sceneBuilt) return;
    readyFired = true;
    reportProgress(90, 'shaders');
    try {
      // Compile shaders asynchronously (KHR_parallel_shader_compile) before first render
      await renderer.compileAsync(scene, camera);
    } catch {
      // Ignore if parallel shader compile is unavailable
    }
    if (disposed) return;
    reportProgress(96, 'shaders');
    await yieldToMain();
    if (disposed) return;
    if (mobileMode || bypassPostFx) {
      renderer.render(scene, camera);
    } else {
      composer.render();
    }
    reportProgress(100, 'ready');
    await yieldToMain();
    if (disposed) return;
    bootReadyMs = Math.round(performance.now() - bootStartMs);
    callbacks.onReady?.();
  };

  // ---------------------------------------------------------------------------
  // 8. RESPONSIVE CAMERA CHOREOGRAPHY (Desktop / Laptop / Mobile Portrait)
  // ---------------------------------------------------------------------------
  let mobileMode = isCompactViewport();

  let mode: 'scroll' | 'intent' = 'intent';
  let targetScrollProgress = 0;
  let smoothScrollProgress = 0;
  let activeIntentId: StudioIntentId = 'overview';

  const getIntentPose = (intentId: StudioIntentId) => {
    const found = STUDIO_INTENTS.find((it) => it.id === intentId) ?? STUDIO_INTENTS[0];
    const basePos: [number, number, number] = mobileMode
      ? [...found.mobileCameraPos]
      : [...found.cameraPos];
    const baseTarget: [number, number, number] = mobileMode
      ? [...found.mobileCameraTarget]
      : [...found.cameraTarget];
    let fov = mobileMode ? found.mobileFov : found.fov;

    const vw = window.innerWidth;
    const vh = Math.max(1, window.innerHeight);
    const aspect = vw / vh;

    // Dynamically pull back / widen FOV on narrower viewports so the 4 developer frames always fit
    if (intentId === 'team') {
      const targetFov = mobileMode ? Math.min(64, fov + Math.max(0, (580 - vw) / 260) * 16) : fov;
      const halfTan = Math.tan(THREE.MathUtils.degToRad(targetFov * 0.5));
      const neededDist = 1.22 / Math.max(0.18, halfTan * aspect);
      const minZ = -2.31 + neededDist;
      if (minZ > basePos[2]) {
        basePos[2] = Math.min(3.6, minZ);
      }
      if (mobileMode) {
        fov = targetFov;
      } else if (minZ > 3.6) {
        // If even at z=3.6 it's tight, bump FOV slightly
        fov = Math.min(42, fov + (minZ - 3.6) * 3);
      }
    } else if (vw < 580) {
      // Narrow portrait screens (< 580px): compensate horizontal FOV loss so monitor/laptop/phone stay framed
      const t = THREE.MathUtils.clamp((580 - vw) / (580 - 320), 0, 1);
      if (intentId === 'features') {
        fov = Math.min(68, fov + 18 * t);
        basePos[2] += 0.52 * t;
        baseTarget[1] -= 0.05 * t;
      } else {
        fov = Math.min(66, fov + 10 * t);
      }
    }

    return {
      pos: basePos,
      target: baseTarget,
      fov,
      clip: found.avatarClip,
    };
  };

  const initPose = getIntentPose('overview');
  // Silky S-curve Bézier arc transition state (eliminates linear mechanical feel)
  const currentPos = new THREE.Vector3(
    initPose.pos[0] + 0.75,
    initPose.pos[1] + 0.48,
    initPose.pos[2] + 0.85
  );
  const currentTarget = new THREE.Vector3(...initPose.target);
  const desiredPos = new THREE.Vector3(...initPose.pos);
  const desiredTarget = currentTarget.clone();
  let currentFov = initPose.fov + 4;
  let desiredFov = initPose.fov;

  const arcTransition = {
    active: true,
    t: 0,
    duration: 1.25,
    startPos: currentPos.clone(),
    midPos: currentPos.clone().lerp(desiredPos, 0.5).add(new THREE.Vector3(0, 0.22, 0.15)),
    endPos: desiredPos.clone(),
    startTarget: currentTarget.clone(),
    endTarget: desiredTarget.clone(),
    startFov: currentFov,
    endFov: desiredFov,
  };

  const smootherstep = (x: number) => {
    const c = Math.max(0, Math.min(1, x));
    return c * c * c * (c * (c * 6 - 15) + 10);
  };

  camera.position.copy(currentPos);
  camera.lookAt(currentTarget);

  const hudLines: Record<StudioIntentId, string> = {
    overview: '«Вітаю вдома. Готовий до співбесіди?»',
    features: '«Як оновити сутність після AsNoTracking()?»',
    install: '«Інсталятор готовий — запуск за хвилину»',
    team: '«Познайомтесь із командою Dev Dialogue!»',
    authors: '«Привіт від команди ВНТУ ІПЗ ФІТКІ!»',
    faq: '«Працює локально без API-ключів»',
  };

  function setIntentInternal(intentId: StudioIntentId, notify: boolean): void {
    const found = STUDIO_INTENTS.find((it) => it.id === intentId);
    if (!found) return;
    if (activeIntentId !== intentId) {
      if (intentId !== 'authors' && phoneOpen) {
        phoneOpen = false;
        phoneArrived = false;
        phoneScreenBlack = false;
        callbacks.onPhoneOpenChange?.(false, false);
      }
      if (intentId !== 'team' && focusedAuthorIndex !== null) {
        focusedAuthorIndex = null;
        callbacks.onAuthorFrameFocus?.(null);
      }
      activeIntentId = intentId;
      if (notify) callbacks.onIntentChange?.(intentId);
    }
  }

  function focusIntent(intentId: StudioIntentId): void {
    const pose = getIntentPose(intentId);
    mode = 'intent';
    desiredPos.set(...pose.pos);
    desiredTarget.set(...pose.target);
    desiredFov = pose.fov;

    // Launch smooth 3D curved arc from current camera pose to destination pose
    const dist = currentPos.distanceTo(desiredPos);
    arcTransition.active = !reducedMotion && dist > 0.05;
    arcTransition.t = 0;
    arcTransition.duration = THREE.MathUtils.clamp(0.75 + dist * 0.11, 0.85, 1.35);
    arcTransition.startPos.copy(currentPos);
    arcTransition.endPos.copy(desiredPos);
    arcTransition.midPos
      .copy(currentPos)
      .lerp(desiredPos, 0.5)
      .add(new THREE.Vector3(0, Math.min(0.45, dist * 0.14), Math.min(0.35, dist * 0.08)));
    arcTransition.startTarget.copy(currentTarget);
    arcTransition.endTarget.copy(desiredTarget);
    arcTransition.startFov = currentFov;
    arcTransition.endFov = desiredFov;

    if (hoveredIntent !== null) {
      hoveredIntent = null;
      canvas.style.cursor = 'default';
      callbacks.onHoverIntentChange?.(null);
    }
    setIntentInternal(intentId, true);
  }

  function setScrollProgress(progress: number): void {
    targetScrollProgress = THREE.MathUtils.clamp(progress, 0, 1);
    mode = 'scroll';
    arcTransition.active = false;

    const segCount = STUDIO_INTENTS.length - 1;
    const nearestIdx = Math.min(segCount, Math.max(0, Math.round(targetScrollProgress * segCount)));
    setIntentInternal(STUDIO_INTENTS[nearestIdx].id, true);
  }

  // Zero-Lag Raycasting Against 4 Lightweight Proxy Hitboxes (Evaluated in RAF loop, never sync in pointermove!)
  const raycaster = new THREE.Raycaster();
  const ndcPointer = new THREE.Vector2();
  let pointerX = 0;
  let pointerY = 0;
  let smoothPointerX = 0;
  let smoothPointerY = 0;
  let lastClientX = 0;
  let lastClientY = 0;
  let pointerOverCanvas = false;
  let pointerDirty = false;
  let hoveredIntent: StudioIntentId | null = null;
  let hoveredAuthorLink: { label: string; href: string } | null = null;
  let pointerDownX = 0;
  let pointerDownY = 0;
  let lastInteractionMs = performance.now();
  let lastRenderMs = 0;
  const markInteraction = () => {
    lastInteractionMs = performance.now();
  };

  const pickAuthorLinkAt = (clientX: number, clientY: number): { label: string; href: string; authorIndex: number | null } | null => {
    if (activeIntentId !== 'team') return null;
    ndcPointer.x = (clientX / window.innerWidth) * 2 - 1;
    ndcPointer.y = -(clientY / window.innerHeight) * 2 + 1;
    raycaster.setFromCamera(ndcPointer, camera);
    const hits = raycaster.intersectObjects(authorLinkHitboxes, false);
    if (hits.length > 0) {
      const { label, href, authorIndex } = hits[0].object.userData as { label?: string; href?: string; authorIndex?: number };
      if (label && href) return { label, href, authorIndex: typeof authorIndex === 'number' ? authorIndex : null };
    }
    return null;
  };

  const pickIntentAt = (clientX: number, clientY: number): StudioIntentId | null => {
    ndcPointer.x = (clientX / window.innerWidth) * 2 - 1;
    ndcPointer.y = -(clientY / window.innerHeight) * 2 + 1;
    raycaster.setFromCamera(ndcPointer, camera);
    const hits = raycaster.intersectObjects(interactiveHitboxes, false);
    if (hits.length > 0) {
      return (hits[0].object.userData?.intentId as StudioIntentId) ?? null;
    }
    return null;
  };

  function focusAuthorFrame(index: number | null): void {
    if (index === null) {
      if (focusedAuthorIndex === null) return;
      focusedAuthorIndex = null;
      callbacks.onAuthorFrameFocus?.(null);
      focusIntent('team');
      return;
    }
    const clamped = ((index % authorsData.length) + authorsData.length) % authorsData.length;
    focusedAuthorIndex = clamped;
    const frameX = -0.12 + authorsData[clamped].x;
    mode = 'intent';
    desiredPos.set(frameX, 2.09, mobileMode ? -0.50 : -0.58);
    desiredTarget.set(frameX, 2.09, -2.31);
    desiredFov = mobileMode ? 40 : 30;

    const dist = currentPos.distanceTo(desiredPos);
    arcTransition.active = !reducedMotion && dist > 0.03;
    arcTransition.t = 0;
    arcTransition.duration = THREE.MathUtils.clamp(0.45 + dist * 0.25, 0.45, 0.85);
    arcTransition.startPos.copy(currentPos);
    arcTransition.endPos.copy(desiredPos);
    arcTransition.midPos.copy(currentPos).lerp(desiredPos, 0.5);
    arcTransition.startTarget.copy(currentTarget);
    arcTransition.endTarget.copy(desiredTarget);
    arcTransition.startFov = currentFov;
    arcTransition.endFov = desiredFov;

    if (activeIntentId !== 'team') {
      setIntentInternal('team', true);
    }
    callbacks.onAuthorFrameFocus?.(clamped);
  }

  const pickPhoneAt = (clientX: number, clientY: number): boolean => {
    if (mobileMode || activeIntentId !== 'authors' || phoneOpen) return false;
    ndcPointer.x = (clientX / window.innerWidth) * 2 - 1;
    ndcPointer.y = -(clientY / window.innerHeight) * 2 + 1;
    raycaster.setFromCamera(ndcPointer, camera);
    return raycaster.intersectObject(phoneHitbox, false).length > 0;
  };

  const pickAuthorFrameAt = (clientX: number, clientY: number): number | null => {
    if (activeIntentId !== 'team') return null;
    ndcPointer.x = (clientX / window.innerWidth) * 2 - 1;
    ndcPointer.y = -(clientY / window.innerHeight) * 2 + 1;
    raycaster.setFromCamera(ndcPointer, camera);
    const hits = raycaster.intersectObjects(authorFrameHitboxes, false);
    if (hits.length > 0) {
      const idx = hits[0].object.userData?.authorIndex;
      return typeof idx === 'number' ? idx : null;
    }
    return null;
  };

  const pickSwitchAt = (clientX: number, clientY: number): boolean => {
    ndcPointer.x = (clientX / window.innerWidth) * 2 - 1;
    ndcPointer.y = -(clientY / window.innerHeight) * 2 + 1;
    raycaster.setFromCamera(ndcPointer, camera);
    return raycaster.intersectObject(switchHitbox, false).length > 0;
  };

  const onPointerMove = (e: PointerEvent) => {
    markInteraction();
    lastClientX = e.clientX;
    lastClientY = e.clientY;
    pointerX = (e.clientX / window.innerWidth - 0.5) * 2;
    pointerY = (e.clientY / window.innerHeight - 0.5) * 2;
    pointerOverCanvas = e.target === canvas;

    // Immediately dismiss 3D hover cue whenever cursor enters foreground UI controls/text
    if (!pointerOverCanvas) {
      if (switchHovered) {
        switchHovered = false;
        switchHoverEdgeMat.opacity = 0.55;
        switchHoverEdgeMat.color.setHex(allLightsOn ? 0xf59e0b : 0x94a3b8);
        switchOuterHoverMat.opacity = 0;
        callbacks.onSwitchHoverChange?.(false, allLightsOn);
      }
      if (phoneHovered) {
        phoneHovered = false;
        callbacks.onPhoneHoverChange?.(false);
      }
      if (hoveredIntent !== null) {
        hoveredIntent = null;
        canvas.style.cursor = 'default';
        callbacks.onHoverIntentChange?.(null);
      }
      if (hoveredAuthorLink !== null) {
        hoveredAuthorLink = null;
        callbacks.onAuthorLinkHover?.(null);
      }
      hoveredAuthorIndex = null;
      frameHovered = false;
      return;
    }

    pointerDirty = true;

    // Direct zero-React-render cursor pill position update
    if (hoveredIntent || hoveredAuthorLink || switchHovered || phoneHovered) {
      callbacks.onHoverPosition?.(lastClientX, lastClientY);
    }
  };

  const onPointerDown = (e: PointerEvent) => {
    markInteraction();
    pointerDownX = e.clientX;
    pointerDownY = e.clientY;
  };

  const onPointerUp = (e: PointerEvent) => {
    markInteraction();
    if (Math.hypot(e.clientX - pointerDownX, e.clientY - pointerDownY) > 6) return;
    if (e.target !== canvas) return;
    const authorLink = pickAuthorLinkAt(e.clientX, e.clientY);
    if (authorLink) {
      if (authorLink.href.startsWith('mailto:')) {
        window.location.href = authorLink.href;
      } else {
        window.open(authorLink.href, '_blank', 'noopener,noreferrer');
      }
      return;
    }
    if (activeIntentId === 'team') {
      const hitFrame = pickAuthorFrameAt(e.clientX, e.clientY);
      if (hitFrame !== null) {
        focusAuthorFrame(hitFrame);
        return;
      }
      if (focusedAuthorIndex !== null) {
        focusAuthorFrame(null);
        return;
      }
    }
    if (pickPhoneAt(e.clientX, e.clientY)) {
      phoneOpen = true;
      phoneHovered = false;
      callbacks.onPhoneHoverChange?.(false);
      callbacks.onPhoneOpenChange?.(true, false);
      return;
    }
    if (pickSwitchAt(e.clientX, e.clientY)) {
      allLightsOn = !allLightsOn;
      switchRocker.rotation.x = allLightsOn ? -0.45 : 0.45;
      switchLedMat.color.setHex(allLightsOn ? 0xfbbf24 : 0x38bdf8);
      callbacks.onSwitchHoverChange?.(true, allLightsOn);
      callbacks.onLightsChange?.(allLightsOn);
      return;
    }
    const hitIntent = pickIntentAt(e.clientX, e.clientY);
    if (hitIntent) {
      focusIntent(hitIntent);
    }
  };

  const onResize = () => {
    const w = window.innerWidth;
    const h = Math.max(1, window.innerHeight);
    mobileMode = isCompactViewport();
    if (focusedAuthorIndex === null && !phoneOpen && !arcTransition.active) {
      const pose = getIntentPose(activeIntentId);
      desiredPos.set(...pose.pos);
      desiredTarget.set(...pose.target);
      desiredFov = pose.fov;
    }
    const nextDpr = Math.min(window.devicePixelRatio, mobileMode ? 1.0 : 1.2);
    if (renderer.getPixelRatio() !== nextDpr) {
      renderer.setPixelRatio(nextDpr);
      composer.setPixelRatio(nextDpr);
    }
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    renderer.setSize(w, h);
    composer.setSize(w, h);
    bloomPass.resolution.set(Math.max(1, Math.floor(w * 0.5)), Math.max(1, Math.floor(h * 0.5)));
    if (!disposed) {
      markInteraction();
      if (mobileMode || bypassPostFx) {
        renderer.render(scene, camera);
      } else {
        composer.render();
      }
    }
  };

  let tabHidden = document.hidden;
  const onVisibilityChange = () => {
    tabHidden = document.hidden;
    if (tabHidden) {
      renderer.setAnimationLoop(null);
    } else if (!disposed) {
      lastInteractionMs = performance.now();
      timer.update();
      renderer.setAnimationLoop(animate);
    }
  };

  window.addEventListener('pointermove', onPointerMove, { passive: true });
  window.addEventListener('pointerdown', onPointerDown, { passive: true });
  window.addEventListener('pointerup', onPointerUp, { passive: true });
  window.addEventListener('resize', onResize);
  document.addEventListener('visibilitychange', onVisibilityChange);

  // ---------------------------------------------------------------------------
  // 9. OPTIMIZED ANIMATION LOOP (THREE.Timer, Baked Shadows, Throttled Canvases)
  // ---------------------------------------------------------------------------
  const timer = new THREE.Timer();
  timer.connect(document);

  const tmpPos = new THREE.Vector3();
  const tmpTarget = new THREE.Vector3();
  const tmpProj = new THREE.Vector3();
  const anchorIds: StudioIntentId[] = ['features', 'install', 'team', 'authors', 'faq'];
  const projectedAnchors: StudioAnchorProjection[] = anchorIds.map((id) => ({
    id,
    x: 0,
    y: 0,
    visible: false,
  }));
  let lastHudTick = -1;
  let lastLaptopTick = -1;
  let lastRainTick = -1;
  let lastRaycastTick = -1;
  let activeInstallVersion = 'v1.0.0';
  let activeFeaturePreview = 'interview';
  let smoothFps = 60;
  let lastPerfPublish = 0;
  let lowFpsAccum = 0;
  let bypassPostFx = false;

  const animate = () => {
    if (tabHidden) return;
    timer.update();
    const rawDt = timer.getDelta();
    const dt = Math.min(rawDt, 0.05);
    const elapsed = timer.getElapsed();
    rgbShimmerUniforms.uTime.value = elapsed;
    // Soft uniform gold shimmer on Oleksandr's baroque frame (no traveling spot; lamps stay static).
    const goldPulse = reducedMotion ? 0.35 : 0.5 - 0.5 * Math.cos((elapsed / 5.8) * Math.PI * 2);
    baroqueGoldMat.emissiveIntensity = 0.04 + 0.11 * goldPulse;
    baroqueGoldTopRightMat.emissiveIntensity = 0.02 + 0.065 * goldPulse;
    // Danyil's Tetris mortar glow: continuous slow C-infinity wave (7.6s period, zero flat hold at peak).
    // Keeps emissiveIntensity strictly below bloomPass hard cutoff (1.42) and uses additive pre-blurred
    // brickGlowMat so the glow halo fades in and out seamlessly with room lights ON or OFF.
    if (reducedMotion) {
      brickFrameMat.emissiveIntensity = 0;
      brickGlowMat.opacity = 0;
    } else {
      const waveRaw = 0.5 - 0.5 * Math.cos((elapsed / 7.6) * Math.PI * 2);
      const brickGlow = Math.pow(waveRaw, 1.35);
      brickFrameMat.emissiveIntensity = 0.56 * brickGlow;
      brickGlowMat.opacity = 0.34 * brickGlow;
    }

    const fullMode = allLightsOn;
    bloomPass.enabled = fullMode;
    moteGeo.setDrawRange(0, fullMode ? moteCount : 24);
    beamMat.opacity = fullMode ? 0.045 : 0.015;
    const isFeatures = activeIntentId === 'features' || hoveredIntent === 'features';
    const isInstall = activeIntentId === 'install' || hoveredIntent === 'install';
    const isTeam = activeIntentId === 'team' || hoveredIntent === 'team';
    const isAuthors = activeIntentId === 'authors' || hoveredIntent === 'authors';
    const isFaq = activeIntentId === 'faq' || hoveredIntent === 'faq';

    // Smooth 2-mode lighting transitions (hover, Esc, dot-rail, arrows, and light switch)
    const lightDamp = 1 - Math.exp(-6.5 * dt);
    scene.environmentIntensity = THREE.MathUtils.lerp(scene.environmentIntensity, fullMode ? 0.78 : 0.52, lightDamp);
    hemi.intensity = THREE.MathUtils.lerp(hemi.intensity, fullMode ? 0.68 : 0.48, lightDamp);
    roomFullFill.intensity = THREE.MathUtils.lerp(roomFullFill.intensity, fullMode ? 1.85 : 0.45, lightDamp);
    windowSun.intensity = THREE.MathUtils.lerp(windowSun.intensity, fullMode ? 1.75 : 2.35, lightDamp);
    windowArea.intensity = THREE.MathUtils.lerp(windowArea.intensity, fullMode ? 1.85 : 2.55, lightDamp);
    coveWash.intensity = THREE.MathUtils.lerp(coveWash.intensity, fullMode ? (compactInit ? 2.2 : 3.5) : 0, lightDamp);
    coveGlowMat.uniforms.uIntensity.value = THREE.MathUtils.lerp(
      coveGlowMat.uniforms.uIntensity.value,
      fullMode ? 1 : 0,
      lightDamp
    );
    const coveGlowVisible = coveGlowMat.uniforms.uIntensity.value > 0.004;
    coveHaloStrip.visible = coveGlowVisible;
    coveVolumetricCurtain.visible = coveGlowVisible;
    coveLedBackMat.color.lerp(fullMode ? coveColorOn : coveColorOff, lightDamp);
    biasArea.intensity = THREE.MathUtils.lerp(biasArea.intensity, fullMode ? 3.6 : isFeatures ? 2.0 : isInstall ? 1.6 : 0, lightDamp);
    monitorSpill.intensity = THREE.MathUtils.lerp(monitorSpill.intensity, fullMode || isFeatures ? 0.78 : 0, lightDamp);
    lightBarLight.intensity = THREE.MathUtils.lerp(lightBarLight.intensity, fullMode || isFeatures ? 1.85 : 0, lightDamp);
    laptopRimLight.intensity = THREE.MathUtils.lerp(laptopRimLight.intensity, fullMode || isInstall ? 0.32 : 0, lightDamp);
    deskSpot.intensity = THREE.MathUtils.lerp(deskSpot.intensity, fullMode || isInstall ? 2.5 : 0, lightDamp);
    credenzaSpot.intensity = THREE.MathUtils.lerp(credenzaSpot.intensity, fullMode || isAuthors ? 3.2 : 0, lightDamp);
    credenzaFill.intensity = THREE.MathUtils.lerp(credenzaFill.intensity, fullMode || isAuthors ? 0.85 : 0, lightDamp);

    const domeShadeMat = domeShade.material as THREE.MeshPhysicalMaterial;
    domeShadeMat.emissiveIntensity = 0;
    domeBulbMat.emissiveIntensity = THREE.MathUtils.lerp(domeBulbMat.emissiveIntensity, fullMode || isAuthors ? 4.2 : 0.05, lightDamp);
    domeFilament.visible = fullMode || isAuthors;
    domeDiffuser.visible = false;

    loungeLamp.intensity = THREE.MathUtils.lerp(loungeLamp.intensity, fullMode || isFaq ? 6.8 : 0, lightDamp);
    loungeShadeGlow.intensity = THREE.MathUtils.lerp(loungeShadeGlow.intensity, fullMode || isFaq ? 6.5 : 0, lightDamp);
    loungeCornerFill.intensity = THREE.MathUtils.lerp(loungeCornerFill.intensity, fullMode || isFaq ? 7.5 : 0, lightDamp);
    flBulbMat.emissiveIntensity = THREE.MathUtils.lerp(flBulbMat.emissiveIntensity, fullMode || isFaq ? 6.5 : 0.05, lightDamp);
    (flInnerHalo.material as THREE.SpriteMaterial).opacity = THREE.MathUtils.lerp(
      (flInnerHalo.material as THREE.SpriteMaterial).opacity,
      fullMode || isFaq ? 0.85 : 0,
      lightDamp
    );
    const flShadeMat = flShade.material as THREE.MeshPhysicalMaterial;
    flShadeMat.emissiveIntensity = THREE.MathUtils.lerp(flShadeMat.emissiveIntensity, fullMode || isFaq ? 1.85 : 0.03, lightDamp);

    const authorsLit = fullMode || isTeam;
    const frameLightDamp = 1 - Math.exp(-5.5 * dt);
    const activeLightIdx = isTeam ? (focusedAuthorIndex !== null ? focusedAuthorIndex : hoveredAuthorIndex) : null;
    if (activeLightIdx !== null) {
      lastActiveAuthorLightIdx = activeLightIdx;
    }
    const targetLightX = authorsData[lastActiveAuthorLightIdx]?.x ?? -0.84;
    authorHoverLight.position.x = THREE.MathUtils.lerp(
      authorHoverLight.position.x,
      targetLightX,
      1 - Math.exp(-8.5 * dt)
    );
    authorHoverLight.intensity = THREE.MathUtils.lerp(
      authorHoverLight.intensity,
      activeLightIdx !== null ? 0.95 : 0,
      frameLightDamp
    );

    // Keep portrait content evenly exposed when full room lights turn on (prevents washout!)
    const targetPlaqueEmissive = fullMode ? 0.18 : 0.30;
    for (let i = 0; i < authorLocaleBindings.length; i++) {
      const pm = authorLocaleBindings[i].plaqueMat;
      pm.emissiveIntensity = THREE.MathUtils.lerp(pm.emissiveIntensity, targetPlaqueEmissive, lightDamp);
    }

    for (let i = 0; i < authorWashMats.length; i++) {
      const isHighlightedFrame = isTeam && (hoveredAuthorIndex === i || focusedAuthorIndex === i);
      const targetBlend = isHighlightedFrame ? 1 : 0;
      authorFocusBlends[i] = THREE.MathUtils.lerp(authorFocusBlends[i], targetBlend, frameLightDamp);
      const b = authorFocusBlends[i];
      const baseWash = authorsLit ? 0.08 : 0;
      const baseLed = authorsLit ? 0.85 : 0.15;

      // Subtle, controlled spotlight cone behind/below the hovered or focused frame
      authorWashMats[i].opacity = baseWash + (0.34 - baseWash) * b;
      // Overhead LED strip intensifies smoothly without blowing out
      authorLedMats[i].emissiveIntensity = baseLed + (1.75 - baseLed) * b;
    }
    if (rawDt > 0.0005 && rawDt < 0.25) {
      smoothFps = THREE.MathUtils.lerp(smoothFps, 1 / rawDt, 0.08);
      if (!mobileMode && !bypassPostFx && elapsed > 2.0) {
        if (smoothFps < 46) {
          lowFpsAccum += rawDt;
          if (lowFpsAccum > 1.0) {
            bypassPostFx = true;
          }
        } else {
          lowFpsAccum = Math.max(0, lowFpsAccum - rawDt * 0.5);
        }
      }
    }

    // Throttled zero-lag proxy hitbox raycast (~30Hz max, only when pointer moved and intro hover lock is off)
    if (!mobileMode && !introHoverLocked && pointerDirty && elapsed - lastRaycastTick > 0.032) {
      pointerDirty = false;
      lastRaycastTick = elapsed;
      const overSwitch = pointerOverCanvas ? pickSwitchAt(lastClientX, lastClientY) : false;
      if (overSwitch !== switchHovered) {
        switchHovered = overSwitch;
        switchHoverEdgeMat.opacity = overSwitch ? 0.95 : 0.55;
        switchHoverEdgeMat.color.setHex(overSwitch ? 0xfbbf24 : (allLightsOn ? 0xf59e0b : 0x94a3b8));
        switchOuterHoverMat.opacity = overSwitch ? 0.95 : 0;
        callbacks.onSwitchHoverChange?.(overSwitch, allLightsOn);
      }
      const authorLink = !overSwitch && pointerOverCanvas ? pickAuthorLinkAt(lastClientX, lastClientY) : null;
      if (authorLink?.href !== hoveredAuthorLink?.href) {
        hoveredAuthorLink = authorLink;
        callbacks.onAuthorLinkHover?.(authorLink);
      }
      const overPhone = !overSwitch && !authorLink && pointerOverCanvas ? pickPhoneAt(lastClientX, lastClientY) : false;
      if (overPhone !== phoneHovered) {
        phoneHovered = overPhone;
        callbacks.onPhoneHoverChange?.(overPhone);
      }
      // Keep the frame hover spotlight lit when hovering contact links inside that frame.
      const pickedFrameIdx =
        !overSwitch && !overPhone && pointerOverCanvas
          ? (pickAuthorFrameAt(lastClientX, lastClientY) ?? authorLink?.authorIndex ?? null)
          : null;
      hoveredAuthorIndex = pickedFrameIdx;
      const overFrame = pickedFrameIdx !== null;
      frameHovered = overFrame;
      const hit = !overSwitch && !authorLink && !overPhone && !overFrame && pointerOverCanvas ? pickIntentAt(lastClientX, lastClientY) : null;
      if (hit !== hoveredIntent) {
        hoveredIntent = hit;
        callbacks.onHoverIntentChange?.(hit);
      }
      canvas.style.cursor = overSwitch || authorLink || overPhone || frameHovered || (hit && hit !== activeIntentId) ? 'pointer' : 'default';
      if (hit || overSwitch || authorLink || overPhone) {
        callbacks.onHoverPosition?.(lastClientX, lastClientY);
      }
    }

    // Compute desired camera target & FOV with silky S-curve arcs and damped scroll inertia
    let bankRoll = 0;
    if (mode === 'scroll') {
      smoothScrollProgress = THREE.MathUtils.lerp(
        smoothScrollProgress,
        targetScrollProgress,
        reducedMotion ? 1 : 1 - Math.exp(-6.5 * dt)
      );
      const segFloat = smoothScrollProgress * (STUDIO_INTENTS.length - 1);
      const i0 = Math.floor(segFloat);
      const i1 = Math.min(STUDIO_INTENTS.length - 1, i0 + 1);
      const frac = smootherstep(segFloat - i0);
      const p0 = getIntentPose(STUDIO_INTENTS[i0].id);
      const p1 = getIntentPose(STUDIO_INTENTS[i1].id);
      tmpPos.set(
        THREE.MathUtils.lerp(p0.pos[0], p1.pos[0], frac),
        THREE.MathUtils.lerp(p0.pos[1], p1.pos[1], frac),
        THREE.MathUtils.lerp(p0.pos[2], p1.pos[2], frac)
      );
      tmpTarget.set(
        THREE.MathUtils.lerp(p0.target[0], p1.target[0], frac),
        THREE.MathUtils.lerp(p0.target[1], p1.target[1], frac),
        THREE.MathUtils.lerp(p0.target[2], p1.target[2], frac)
      );
      desiredFov = THREE.MathUtils.lerp(p0.fov, p1.fov, frac);

      const damp = reducedMotion ? 1 : 1 - Math.exp(-6.2 * dt);
      currentPos.lerp(tmpPos, damp);
      currentTarget.lerp(tmpTarget, damp);
      currentFov = THREE.MathUtils.lerp(currentFov, desiredFov, damp);
    } else if (arcTransition.active) {
      arcTransition.t = Math.min(1, arcTransition.t + dt / arcTransition.duration);
      const e = smootherstep(arcTransition.t);
      const inv = 1 - e;
      // Quadratic Bézier position arc
      currentPos.set(
        inv * inv * arcTransition.startPos.x +
          2 * inv * e * arcTransition.midPos.x +
          e * e * arcTransition.endPos.x,
        inv * inv * arcTransition.startPos.y +
          2 * inv * e * arcTransition.midPos.y +
          e * e * arcTransition.endPos.y,
        inv * inv * arcTransition.startPos.z +
          2 * inv * e * arcTransition.midPos.z +
          e * e * arcTransition.endPos.z
      );
      currentTarget.lerpVectors(arcTransition.startTarget, arcTransition.endTarget, e);
      currentFov = THREE.MathUtils.lerp(arcTransition.startFov, arcTransition.endFov, e);
      // Gentle cinematic lateral bank during sweep
      const lateralDir = Math.sign(arcTransition.endPos.x - arcTransition.startPos.x);
      bankRoll = Math.sin(e * Math.PI) * 0.014 * lateralDir;
      if (arcTransition.t >= 1) {
        arcTransition.active = false;
      }
    } else {
      const damp = reducedMotion ? 1 : 1 - Math.exp(-5.0 * dt);
      currentPos.lerp(desiredPos, damp);
      currentTarget.lerp(desiredTarget, damp);
      currentFov = THREE.MathUtils.lerp(currentFov, desiredFov, damp);
    }

    // Apply subtle smoothed organic parallax offset around settled pose
    const ptrDamp = 1 - Math.exp(-8 * dt);
    smoothPointerX = THREE.MathUtils.lerp(smoothPointerX, pointerX, ptrDamp);
    smoothPointerY = THREE.MathUtils.lerp(smoothPointerY, pointerY, ptrDamp);

    const renderPos = tmpPos.copy(currentPos);
    if (!reducedMotion && !mobileMode) {
      const parallaxScale =
        activeIntentId === 'overview' ? 0.16 : activeIntentId === 'team' ? 0.095 : 0.045;
      renderPos.x += smoothPointerX * parallaxScale;
      renderPos.y += -smoothPointerY * parallaxScale * 0.55;
    }

    if (Math.abs(camera.fov - currentFov) > 0.01) {
      camera.fov = currentFov;
      camera.updateProjectionMatrix();
    }
    camera.position.copy(renderPos);
    camera.lookAt(currentTarget);
    if (Math.abs(bankRoll) > 0.0001) {
      camera.rotateZ(bankRoll);
    }
    camera.updateMatrixWorld();

    // 3D Animated FAQ Notebook 2D Corner-Peel Page Turning Physics + Gliding Cast Shadow
    if (flipState.active) {
      const chained = queuedFaqSpread !== flipState.to;
      const turnDur = reducedMotion ? 0.04 : chained ? 0.32 : 0.48;
      flipState.progress = Math.min(1, flipState.progress + dt / turnDur);
      const eased = smootherstep(flipState.progress);
      const sheetT = flipState.dir === 1 ? eased : 1 - eased;
      deformTurningSheet(turnFrontGeo, bookHalfW, bookDepth, sheetT, 0);
      deformTurningSheet(turnBackGeo, bookHalfW, bookDepth, sheetT, -0.0006);

      // Soft moving shadow beneath the turning page across the spread
      const liftArc = Math.sin(sheetT * Math.PI);
      turnShadowMesh.position.x = Math.cos(sheetT * Math.PI) * bookHalfW * 0.42;
      turnShadowMat.opacity = liftArc * 0.32;

      if (flipState.progress >= 1) {
        currentFaqSpread = flipState.to;
        leftPageMat.map = bookBank.leftTextures[currentFaqSpread];
        leftPageMat.needsUpdate = true;
        rightPageMat.map = bookBank.rightTextures[currentFaqSpread];
        rightPageMat.needsUpdate = true;
        turningSheetGroup.visible = false;
        turnShadowMat.opacity = 0;
        flipState.active = false;

        // If user clicked a further page (e.g. 1 -> 4), seamlessly chain the next page turn!
        if (queuedFaqSpread !== currentFaqSpread) {
          startNextFlip(queuedFaqSpread);
        }
      }
    }

    // Subtle living apartment ambience (rain, curtains, botanical breeze, DAC VU meter, LEDs, steam & candle)
    if (!reducedMotion) {
      // 1. Twilight raindrop condensation shader + exterior diagonal falling rain streaks (~30Hz CPU update)
      windowRainUniforms.uTime.value = elapsed;
      if (elapsed - lastRainTick > 0.032) {
        const rainDt = lastRainTick < 0 ? dt : Math.min(elapsed - lastRainTick, 0.08);
        lastRainTick = elapsed;
        const rPos = rainGeo.attributes.position as THREE.BufferAttribute;
        for (let i = 0; i < rainCount; i++) {
          const dy = rainSpeeds[i] * rainDt;
          const dz = dy * 0.16;
          let y0 = rPos.getY(i * 2) - dy;
          let z0 = rPos.getZ(i * 2) - dz;
          const len = rPos.getY(i * 2) - rPos.getY(i * 2 + 1);
          if (y0 < 0.72) {
            y0 = 2.86;
            z0 = -1.25 + ((i * 0.73 + elapsed * 0.37) % 3.35);
          }
          rPos.setY(i * 2, y0);
          rPos.setZ(i * 2, z0);
          rPos.setY(i * 2 + 1, y0 - len);
          rPos.setZ(i * 2 + 1, z0 - len * 0.16);
        }
        rPos.needsUpdate = true;
      }

      // 2. Gentle evening breeze swaying sheer linen curtains & indoor plants
      curtainBack.rotation.z = Math.sin(elapsed * 0.85) * 0.012;
      curtainFront.rotation.z = Math.sin(elapsed * 0.78 + 1.4) * 0.014;
      windowPlant.rotation.z = Math.sin(elapsed * 0.92) * 0.008;
      cornerPlant.rotation.x = Math.cos(elapsed * 0.72 + 0.6) * 0.007;

      // 3. Live Audio DAC VU meter LEDs + gentle breathing hardware status LEDs
      dacLedMeshes.forEach((led, li) => {
        const level = 0.5 + 0.5 * Math.sin(elapsed * 5.2 + li * 1.1) * Math.cos(elapsed * 2.7 - li * 0.5);
        led.scale.setScalar(level > li * 0.22 ? 1.0 : 0.45);
      });
      const chargePulse = 0.72 + Math.sin(elapsed * 2.2) * 0.28;
      (chargeLed.material as THREE.MeshBasicMaterial).color.setRGB(2.2 * chargePulse, 1.45 * chargePulse, 0.45 * chargePulse);
      const ssdBlink = Math.sin(elapsed * 9.5) > 0.35 ? 1.1 : 0.35;
      (ssdLed.material as THREE.MeshBasicMaterial).color.setRGB(0.45 * ssdBlink, 1.85 * ssdBlink, 2.5 * ssdBlink);
      const camPulse = 0.78 + Math.sin(elapsed * 3.1) * 0.22;
      (camLed.material as THREE.MeshBasicMaterial).color.setRGB(0.3 * camPulse, 2.2 * camPulse, 1.1 * camPulse);

      // 4. Helical rising espresso steam wisps
      steamPuffs.forEach((puff) => {
        const cycle = (elapsed * 0.34 + (puff.userData.phase as number)) % 1;
        const spiral = elapsed * 1.3 + (puff.userData.phase as number) * Math.PI * 2;
        const spread = 0.008 + cycle * 0.018;
        puff.position.set(
          Math.sin(spiral) * spread,
          0.088 + cycle * 0.21,
          Math.cos(spiral * 0.85) * spread * 0.75
        );
        const sz = 0.036 + cycle * 0.085;
        puff.scale.set(sz, sz * 1.25, 1);
        (puff.material as THREE.SpriteMaterial).opacity = Math.sin(cycle * Math.PI) * 0.13;
      });

      dustMotes.rotation.y = elapsed * 0.014;
      const dustMat = dustMotes.material as THREE.PointsMaterial;
      dustMat.opacity = fullMode ? (activeIntentId === 'overview' ? 0.58 : 0.42) : 0.36;
      dustMat.size = fullMode ? 0.048 : 0.038;

      // 5. Gentle organic candle flicker on the FAQ coffee table with smooth ignite/fade
      const flicker =
        1 + Math.sin(elapsed * 7.3) * 0.06 + Math.sin(elapsed * 13.7) * 0.04;
      const candleOn = fullMode || isFaq;
      const candleDamp = 1 - Math.exp(-2.8 * dt);
      candleGlowT = THREE.MathUtils.lerp(candleGlowT, candleOn ? 1 : 0, candleDamp);
      if (candleGlowT < 0.002 && !candleOn) candleGlowT = 0;

      candleLight.intensity = candleGlowT * 0.24 * flicker;
      candleFlame.visible = candleGlowT > 0.01;
      candleFlame.scale.set(
        candleGlowT,
        candleGlowT * (0.94 + (flicker - 1) * 1.4),
        candleGlowT
      );
      candleFlame.rotation.z = Math.sin(elapsed * 5.2) * 0.05;
      candleWaxMat.emissiveIntensity = 0.02 + candleGlowT * (0.53 * flicker);
      candleHaloMat.opacity = candleGlowT * 0.78 * flicker;
      candleHalo.scale.setScalar(Math.max(0.001, candleGlowT * 0.14 * flicker));
    }

    // Project 4 interactive anchor positions to screen space for the SVG ring + cursor guide lines
    if (callbacks.onAnchorsProject && !mobileMode) {
      const vw = window.innerWidth;
      const vh = window.innerHeight;
      for (let i = 0; i < anchorIds.length; i++) {
        const id = anchorIds[i];
        tmpProj.copy(intentBeaconAnchors[id]).project(camera);
        const inFront = tmpProj.z >= -1 && tmpProj.z <= 1;
        const sx = (tmpProj.x * 0.5 + 0.5) * vw;
        const sy = (-tmpProj.y * 0.5 + 0.5) * vh;
        projectedAnchors[i].x = sx;
        projectedAnchors[i].y = sy;
        projectedAnchors[i].visible =
          inFront && sx >= -40 && sx <= vw + 40 && sy >= -40 && sy <= vh + 40;
      }
      callbacks.onAnchorsProject(projectedAnchors);
    }

    if (callbacks.onSwitchProject) {
      const vw = window.innerWidth;
      const vh = window.innerHeight;
      tmpProj.set(-3.533, 1.26, -2.06).project(camera);
      const inFront = tmpProj.z >= -1 && tmpProj.z <= 1;
      const sx = (tmpProj.x * 0.5 + 0.5) * vw;
      const sy = (-tmpProj.y * 0.5 + 0.5) * vh;
      const visible = inFront && sx >= 20 && sx <= vw - 20 && sy >= 20 && sy <= vh - 20;
      callbacks.onSwitchProject({ x: sx, y: sy, visible });
    }

    // 3D Phone Contact Fly-To-Camera Animation + Hint Border + Screen Anchor
    const targetFly = phoneOpen ? 1 : 0;
    if (Math.abs(phoneFlyT - targetFly) > 0.001) {
      const step = dt / 0.68;
      phoneFlyT = targetFly > phoneFlyT ? Math.min(1, phoneFlyT + step) : Math.max(0, phoneFlyT - step);
    } else {
      phoneFlyT = targetFly;
    }

    const nextArrived = phoneOpen && phoneFlyT >= 0.72;
    if (nextArrived !== phoneArrived) {
      phoneArrived = nextArrived;
      callbacks.onPhoneOpenChange?.(phoneOpen, phoneArrived);
    }

    if (phoneFlyT > 0.001) {
      if (phoneTilt.parent !== scene) {
        scene.add(phoneTilt);
      }
      phoneRestAnchor.getWorldPosition(phoneRestWorldPos);
      phoneRestAnchor.getWorldQuaternion(phoneRestWorldQuat);
      camera.getWorldDirection(phoneCamForward);
      phoneTargetWorldPos.copy(camera.position).addScaledVector(phoneCamForward, 0.36);

      const e = smootherstep(phoneFlyT);
      phoneTilt.position.lerpVectors(phoneRestWorldPos, phoneTargetWorldPos, e);
      phoneTilt.quaternion.slerpQuaternions(phoneRestWorldQuat, camera.quaternion, e);
    } else if (phoneTilt.parent !== phoneGroup) {
      phoneGroup.add(phoneTilt);
      phoneTilt.position.set(0, 0.118, 0.002);
      phoneTilt.rotation.set(-0.3, 0, 0);
    }

    phoneHintEdgeMat.opacity =
      phoneHintActive && !phoneOpen && activeIntentId === 'authors'
        ? 0.55 + Math.sin(elapsed * 4.2) * 0.3
        : phoneHovered && !phoneOpen
          ? 0.75
          : 0;
    phoneScreenMat.emissiveIntensity = phoneScreenBlack
      ? 0
      : phoneOpen
        ? phoneArrived
          ? 0.12
          : 0.82
        : 0.82 * (1 - phoneFlyT);

    if (callbacks.onPhoneFlyFrame && (phoneFlyT > 0.001 || lastFlyReported > 0.001)) {
      const clampedFlyT = phoneFlyT <= 0.001 ? 0 : smootherstep(phoneFlyT);
      lastFlyReported = phoneFlyT <= 0.001 ? 0 : phoneFlyT;
      const vw = window.innerWidth;
      const vh = window.innerHeight;
      phoneTilt.updateMatrixWorld();

      // Project all 8 corners of phone chassis so tilted fly-up frames enclose the full 3D body
      let bLeft = Infinity;
      let bRight = -Infinity;
      let bTop = Infinity;
      let bBottom = -Infinity;
      for (const sx of [-0.0412, 0.0412]) {
        for (const sy of [-0.0842, 0.0842]) {
          for (const sz of [-0.0055, 0.0055]) {
            phoneCornerA.set(sx, sy, sz).applyMatrix4(phoneTilt.matrixWorld).project(camera);
            const px = (phoneCornerA.x * 0.5 + 0.5) * vw;
            const py = (-phoneCornerA.y * 0.5 + 0.5) * vh;
            if (px < bLeft) bLeft = px;
            if (px > bRight) bRight = px;
            if (py < bTop) bTop = py;
            if (py > bBottom) bBottom = py;
          }
        }
      }

      // Project inner screen area for the HTML form
      phoneCornerA.set(-0.0365, 0.077, 0.0062).applyMatrix4(phoneTilt.matrixWorld).project(camera);
      phoneCornerB.set(0.0365, -0.077, 0.0062).applyMatrix4(phoneTilt.matrixWorld).project(camera);
      const sLeft = Math.min((phoneCornerA.x * 0.5 + 0.5) * vw, (phoneCornerB.x * 0.5 + 0.5) * vw);
      const sRight = Math.max((phoneCornerA.x * 0.5 + 0.5) * vw, (phoneCornerB.x * 0.5 + 0.5) * vw);
      const sTop = Math.min((-phoneCornerA.y * 0.5 + 0.5) * vh, (-phoneCornerB.y * 0.5 + 0.5) * vh);
      const sBottom = Math.max((-phoneCornerA.y * 0.5 + 0.5) * vh, (-phoneCornerB.y * 0.5 + 0.5) * vh);

      callbacks.onPhoneFlyFrame(
        clampedFlyT,
        { left: bLeft, top: bTop, right: bRight, bottom: bBottom },
        { left: sLeft, top: sTop, width: Math.max(1, sRight - sLeft), height: Math.max(1, sBottom - sTop) }
      );
    }

    if (callbacks.onPhoneProject) {
      const vw = window.innerWidth;
      const vh = window.innerHeight;
      phoneRestAnchor.getWorldPosition(tmpProj);
      tmpProj.y += 0.11;
      tmpProj.project(camera);
      const inFront = tmpProj.z >= -1 && tmpProj.z <= 1;
      const sx = (tmpProj.x * 0.5 + 0.5) * vw;
      const sy = (-tmpProj.y * 0.5 + 0.5) * vh;
      const visible =
        !phoneOpen &&
        activeIntentId === 'authors' &&
        inFront &&
        sx >= 20 &&
        sx <= vw - 20 &&
        sy >= 20 &&
        sy <= vh - 20;
      callbacks.onPhoneProject({ x: sx, y: sy, visible });
    }

    // Pause dynamic 2D canvas GPU uploads during camera sweeps so transitions stay silky smooth!
    const cameraInFlight =
      arcTransition.active ||
      (mode === 'scroll' && Math.abs(targetScrollProgress - smoothScrollProgress) > 0.008);
    const monitorVisible = activeIntentId === 'overview' || activeIntentId === 'features';
    const effectivePreview = activeIntentId === 'features' ? activeFeaturePreview : 'interview';
    const tileVisible = effectivePreview === 'interview';
    const videoWanted = loaderHidden && activeIntentId === 'features' && tileVisible;
    avatarScreenMesh.visible = tileVisible;

    // Fade poster smoothly in after loader hides (loaded strictly last)
    if (posterLoaded && posterFade < 1) {
      posterFade = Math.min(1, posterFade + dt * 3.0);
      avatarScreenMat.emissiveIntensity = 0.88 * posterFade;
    }

    // Pre-warmed MP4 video plays on Features -> Interview; wait until camera sweep settles before first decode if uncached
    if (videoWanted) {
      if (videoEl || !cameraInFlight) {
        ensureVideoLoaded();
      }
      if (videoEl && !videoPlayingRequested && (videoEl.readyState >= 2 || !cameraInFlight)) {
        videoPlayingRequested = true;
        void videoEl.play().catch(() => {
          videoPlayingRequested = false;
        });
      }
      if (videoFrameReady && videoFade < 1) {
        videoFade = Math.min(1, videoFade + dt * 3.2);
      }
    } else {
      if (videoFade > 0) {
        videoFade = Math.max(0, videoFade - dt * 4.0);
      }
      if (videoFade <= 0.005 && videoEl && !videoEl.paused) {
        videoEl.pause();
        videoPlayingRequested = false;
      }
    }
    avatarVideoMesh.visible = tileVisible && videoFade > 0.005;
    avatarVideoMat.opacity = videoFade;

    // Drive equalizer waves strictly during the actual opening (0-4.0s) & closing (11.55-14.93s) speech windows
    let speechAmp = 0;
    if (videoWanted && videoEl && !videoEl.paused && videoFade > 0.25) {
      const vt = videoEl.currentTime;
      const smooth = (edge0: number, edge1: number, x: number) => {
        const k = Math.max(0, Math.min(1, (x - edge0) / Math.max(0.0001, edge1 - edge0)));
        return k * k * (3 - 2 * k);
      };
      const openingEnv = vt <= 4.1 ? smooth(0.0, 0.22, vt) * (1 - smooth(3.5, 4.1, vt)) : 0;
      const closingEnv = vt >= 11.55 ? smooth(11.55, 11.82, vt) * (1 - smooth(14.6, 14.93, vt)) : 0;
      speechAmp = Math.max(openingEnv, closingEnv);
    }
    const hudInterval = speechAmp > 0.04 ? 0.05 : 0.16;
    if (!cameraInFlight && monitorVisible && elapsed - lastHudTick > hudInterval) {
      monitorHud.update(elapsed, hudLines[activeIntentId], effectivePreview, speechAmp);
      lastHudTick = elapsed;
    }
    if (
      !cameraInFlight &&
      (activeIntentId === 'overview' || activeIntentId === 'install') &&
      elapsed - lastLaptopTick > 0.22
    ) {
      laptopInstaller.update(elapsed, activeInstallVersion);
      lastLaptopTick = elapsed;
    }

    // Adaptive idle frame pacing: full 60fps during transitions/interaction/video/phone fly, 30fps when idle
    const nowMs = performance.now();
    const phoneAnimating = Math.abs(phoneFlyT - (phoneOpen ? 1 : 0)) > 0.001;
    const videoAnimating = (videoWanted && videoFrameReady) || (videoFade > 0.005 && videoFade < 0.995) || (posterLoaded && posterFade < 0.995);
    const isIdle =
      !cameraInFlight &&
      !arcTransition.active &&
      !videoAnimating &&
      !phoneAnimating &&
      nowMs - lastInteractionMs > 1600;
    if (isIdle && nowMs - lastRenderMs < 32) {
      return;
    }
    lastRenderMs = nowMs;

    if (mobileMode || bypassPostFx) {
      renderer.render(scene, camera);
    } else {
      composer.render();
    }

    // Lightweight perf snapshot on window.__STUDIO_PERF__ (updated 2x/sec for easy DevTools inspection)
    if (elapsed - lastPerfPublish > 0.5) {
      lastPerfPublish = elapsed;
      (window as unknown as Record<string, unknown>).__STUDIO_PERF__ = {
        syncInitMs,
        bootReadyMs,
        fps: Math.round(smoothFps),
        calls: renderer.info.render.calls,
        triangles: renderer.info.render.triangles,
        geometries: renderer.info.memory.geometries,
        textures: renderer.info.memory.textures,
        dpr: renderer.getPixelRatio(),
        bloomActive: !mobileMode,
      };
    }
  };

  sceneBuilt = true;
  void finalizeReady();

  const syncInitMs = Math.round(performance.now() - bootStartMs);
  if (!tabHidden && !disposed) {
    renderer.setAnimationLoop(animate);
  }

  liveController = {
    focusIntent(intentId: StudioIntentId) {
      markInteraction();
      focusIntent(intentId);
    },
    setScrollProgress(progress: number) {
      markInteraction();
      setScrollProgress(progress);
    },
    setFaqPage(pageIndex: number) {
      markInteraction();
      startNextFlip(pageIndex);
    },
    setInstallVersion(versionTag: string) {
      markInteraction();
      activeInstallVersion = versionTag;
      laptopInstaller.update(timer.getElapsed(), activeInstallVersion);
    },
    setFeaturePreview(featureId: string) {
      markInteraction();
      activeFeaturePreview = featureId || 'interview';
      const effective = activeIntentId === 'features' ? activeFeaturePreview : 'interview';
      const tileVisible = effective === 'interview';
      avatarScreenMesh.visible = tileVisible;
      avatarVideoMesh.visible = tileVisible && videoFade > 0.005;
      monitorHud.update(timer.getElapsed(), hudLines[activeIntentId], effective);
    },
    setLocale(nextLocale: 'uk' | 'en') {
      markInteraction();
      bookBank.setLocale(nextLocale, currentFaqSpread);
      leftPageMat.map = bookBank.leftTextures[currentFaqSpread];
      leftPageMat.needsUpdate = true;
      rightPageMat.map = bookBank.rightTextures[currentFaqSpread];
      rightPageMat.needsUpdate = true;
      if (nextLocale === 'en' && !phoneTexEn) {
        phoneTexEn = trackTex(createPhoneContactsTexture(maxAniso, 'en'));
      }
      phoneScreenMat.emissiveMap = nextLocale === 'en' ? (phoneTexEn ?? phoneTexUk) : phoneTexUk;
      phoneScreenMat.needsUpdate = true;
      for (let i = 0; i < authorLocaleBindings.length; i++) {
        const b = authorLocaleBindings[i];
        if (nextLocale === 'en' && !b.texEn) {
          b.texEn = trackTex(
            createAuthorPlaqueTexture(
              b.a.name,
              b.a.roleEn,
              b.a.descEn,
              b.a.accent,
              false,
              maxAniso,
              b.a.roleStyle,
              b.a.email,
              b.a.github,
              b.a.photoUrl
            )
          );
        }
        const nextPlaqueTex = nextLocale === 'en' ? (b.texEn ?? b.texUk) : b.texUk;
        b.plaqueMat.map = nextPlaqueTex;
        b.plaqueMat.emissiveMap = nextPlaqueTex;
        b.plaqueMat.needsUpdate = true;
        if (b.rgbMat && b.maskUk) {
          if (nextLocale === 'en' && !b.maskEn) {
            b.maskEn = trackTex(createRgbRoleMaskTexture(b.a.roleEn, maxAniso));
          }
          b.rgbMat.uniforms.uMask.value = nextLocale === 'en' ? (b.maskEn ?? b.maskUk) : b.maskUk;
        }
      }
    },
    setAllLightsOn(on: boolean) {
      markInteraction();
      allLightsOn = on;
      switchRocker.rotation.x = allLightsOn ? -0.45 : 0.45;
      switchLedMat.color.setHex(allLightsOn ? 0xfbbf24 : 0x38bdf8);
      callbacks.onLightsChange?.(allLightsOn);
    },
    setPhoneOpen(open: boolean) {
      markInteraction();
      phoneOpen = open;
      if (!open) {
        phoneArrived = false;
        phoneScreenBlack = false;
        pointerDirty = true;
      }
      callbacks.onPhoneOpenChange?.(phoneOpen, phoneArrived);
    },
    setPhoneHintActive(active: boolean) {
      phoneHintActive = active;
    },
    setPhoneScreenBlack(black: boolean) {
      phoneScreenBlack = black;
    },
    focusAuthorFrame(index: number | null) {
      focusAuthorFrame(index);
    },
    setIntroHoverLocked(locked: boolean) {
      introHoverLocked = locked;
      if (locked) {
        if (hoveredIntent !== null) {
          hoveredIntent = null;
          callbacks.onHoverIntentChange?.(null);
        }
        if (phoneHovered) {
          phoneHovered = false;
          callbacks.onPhoneHoverChange?.(false);
        }
        if (switchHovered) {
          switchHovered = false;
          callbacks.onSwitchHoverChange?.(false, allLightsOn);
        }
        if (hoveredAuthorLink !== null) {
          hoveredAuthorLink = null;
          callbacks.onAuthorLinkHover?.(null);
        }
        canvas.style.cursor = 'default';
      } else {
        pointerDirty = true;
      }
    },
    onLoaderHidden() {
      loaderHidden = true;
      ensurePosterLoaded();
    },
  };

  if (loaderHidden) liveController.onLoaderHidden();
  if (queuedLights !== null) liveController.setAllLightsOn(queuedLights);
  if (queuedLocale !== null) liveController.setLocale(queuedLocale);
  if (queuedInstall !== null) liveController.setInstallVersion(queuedInstall);
  if (queuedFeature !== null) liveController.setFeaturePreview(queuedFeature);
  if (queuedFaq !== null) liveController.setFaqPage(queuedFaq);
  if (queuedIntent !== null) liveController.focusIntent(queuedIntent);
  if (queuedScroll !== null) liveController.setScrollProgress(queuedScroll);
  if (queuedPhoneHint !== null) liveController.setPhoneHintActive(queuedPhoneHint);
  if (queuedPhoneOpen !== null) liveController.setPhoneOpen(queuedPhoneOpen);

  cleanupFns.push(() => {
    renderer.setAnimationLoop(null);
    timer.dispose();
    window.removeEventListener('pointermove', onPointerMove);
    window.removeEventListener('pointerdown', onPointerDown);
    window.removeEventListener('pointerup', onPointerUp);
    window.removeEventListener('resize', onResize);
    document.removeEventListener('visibilitychange', onVisibilityChange);
    bookBank.dispose();
  });
  })();

  return {
    focusIntent(intentId) {
      if (liveController) liveController.focusIntent(intentId);
      else queuedIntent = intentId;
    },
    setScrollProgress(progress) {
      if (liveController) liveController.setScrollProgress(progress);
      else queuedScroll = progress;
    },
    setFaqPage(pageIndex) {
      if (liveController) liveController.setFaqPage(pageIndex);
      else queuedFaq = pageIndex;
    },
    setInstallVersion(versionTag) {
      if (liveController) liveController.setInstallVersion(versionTag);
      else queuedInstall = versionTag;
    },
    setFeaturePreview(featureId) {
      if (liveController) liveController.setFeaturePreview(featureId);
      else queuedFeature = featureId;
    },
    setLocale(nextLocale) {
      if (liveController) liveController.setLocale(nextLocale);
      else queuedLocale = nextLocale;
    },
    setAllLightsOn(on) {
      if (liveController) liveController.setAllLightsOn(on);
      else queuedLights = on;
    },
    setPhoneOpen(open) {
      if (liveController) liveController.setPhoneOpen(open);
      else queuedPhoneOpen = open;
    },
    setPhoneHintActive(active) {
      if (liveController) liveController.setPhoneHintActive(active);
      else queuedPhoneHint = active;
    },
    setPhoneScreenBlack(black) {
      if (liveController) liveController.setPhoneScreenBlack(black);
    },
    focusAuthorFrame(index) {
      if (liveController) liveController.focusAuthorFrame(index);
    },
    setIntroHoverLocked(locked) {
      if (liveController) liveController.setIntroHoverLocked(locked);
    },
    onLoaderHidden() {
      loaderHidden = true;
      if (liveController) liveController.onLoaderHidden();
    },
    dispose() {
      disposed = true;
      if (videoPrewarmTimer) {
        window.clearTimeout(videoPrewarmTimer);
        videoPrewarmTimer = 0;
      }
      cleanupFns.forEach((fn) => fn());
      if (videoEl) {
        videoEl.pause();
        videoEl.removeAttribute('src');
        videoEl.load();
        videoEl = null;
      }
      videoTex?.dispose();
      videoTex = null;
      posterTex?.dispose();
      posterTex = null;
      gradePass.dispose();
      composer.dispose();
      composerTarget.dispose();

      scene.traverse((obj) => {
        if (obj instanceof THREE.Mesh || obj instanceof THREE.Points || obj instanceof THREE.Sprite) {
          obj.geometry.dispose();
          const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
          mats.forEach((m) => m.dispose());
        }
      });
      disposableTextures.forEach((t) => t.dispose());
      renderer.dispose();
    },
  };
}
