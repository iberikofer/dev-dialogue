import * as THREE from 'three';
import { RoundedBoxGeometry } from 'three/addons/geometries/RoundedBoxGeometry.js';
import { RectAreaLightUniformsLib } from 'three/addons/lights/RectAreaLightUniformsLib.js';
import { EffectComposer } from 'three/addons/postprocessing/EffectComposer.js';
import { RenderPass } from 'three/addons/postprocessing/RenderPass.js';
import { UnrealBloomPass } from 'three/addons/postprocessing/UnrealBloomPass.js';
import { OutputPass } from 'three/addons/postprocessing/OutputPass.js';

import { STUDIO_INTENTS, StudioIntentId } from './types';
import {
  AVATAR_TILE_RECT,
  createBrushedMetalPbrTextures,
  createContactShadowTexture,
  createEspressoCremaTexture,
  createFabricTextures,
  createGithubScreenTexture,
  createLaptopInstallerTexture,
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
import { AvatarStudioHandle, createAvatarStudio } from './avatarStudio';

export interface StudioSceneCallbacks {
  onIntentChange?: (intentId: StudioIntentId) => void;
  onHoverIntentChange?: (intentId: StudioIntentId | null) => void;
  onHoverPosition?: (x: number, y: number) => void;
  onLoadProgress?: (percent: number) => void;
  onReady?: () => void;
}

export interface StudioSceneController {
  focusIntent: (intentId: StudioIntentId) => void;
  setScrollProgress: (progress: number) => void;
  setFaqPage: (pageIndex: number) => void;
  setInstallVersion: (versionTag: string) => void;
  dispose: () => void;
}

/**
 * Custom Twilight-Studio PMREM Environment for authentic blue-hour + warm tungsten PBR reflections
 */
function createTwilightReflectionEnv(renderer: THREE.WebGLRenderer): THREE.Texture {
  const pmrem = new THREE.PMREMGenerator(renderer);
  const envScene = new THREE.Scene();
  envScene.background = new THREE.Color(0x0b101b);

  const shell = new THREE.Mesh(
    new THREE.BoxGeometry(12, 8, 12),
    new THREE.MeshBasicMaterial({ color: 0x131824, side: THREE.BackSide })
  );
  envScene.add(shell);

  // Cool twilight window reflection emitter on -X
  const coolWin = new THREE.Mesh(
    new THREE.PlaneGeometry(6.5, 4.2),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(1.4, 2.0, 3.2) })
  );
  coolWin.position.set(-5.8, 1.2, 0.5);
  coolWin.rotation.y = Math.PI / 2;
  envScene.add(coolWin);

  // Warm tungsten lamp reflection panels on +X and -Z
  const warmDesk = new THREE.Mesh(
    new THREE.PlaneGeometry(4.2, 2.6),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(3.4, 2.1, 1.0) })
  );
  warmDesk.position.set(4.2, 1.6, -2.5);
  warmDesk.lookAt(0, 0, 0);
  envScene.add(warmDesk);

  const warmCove = new THREE.Mesh(
    new THREE.PlaneGeometry(8, 0.9),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.4, 1.55, 0.8) })
  );
  warmCove.position.set(0, 3.85, -3.5);
  warmCove.rotation.x = Math.PI / 2;
  envScene.add(warmCove);

  // Soft floor oak bounce
  const floorBounce = new THREE.Mesh(
    new THREE.PlaneGeometry(11, 11),
    new THREE.MeshBasicMaterial({ color: 0x3b2a1e })
  );
  floorBounce.position.set(0, -3.85, 0);
  floorBounce.rotation.x = -Math.PI / 2;
  envScene.add(floorBounce);

  const envTex = pmrem.fromScene(envScene, 0.04).texture;
  envScene.traverse((obj) => {
    if (obj instanceof THREE.Mesh) {
      obj.geometry.dispose();
      (obj.material as THREE.Material).dispose();
    }
  });
  pmrem.dispose();
  return envTex;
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
 * Dynamic 3D bending sheet geometry pivoted at spine (x=0), smoothly curling as t goes 0 (right) -> 1 (left)
 */
function createTurningSheetGeometry(halfW: number, depth: number, flipUvX: boolean): THREE.PlaneGeometry {
  const geo = new THREE.PlaneGeometry(halfW, depth, 20, 4);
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
  t: number,
  yOffset = 0
): void {
  const pos = geo.attributes.position;
  const baseAngle = t * Math.PI;
  const curlAmount = Math.sin(baseAngle) * 0.44;
  const segX = 20;
  for (let i = 0; i < pos.count; i++) {
    const col = i % (segX + 1);
    const s = col / segX; // 0 at spine, 1 at outer edge
    const r = s * halfW;
    // Outer paper edge trails slightly behind the spine rotation for organic paper bend
    const localAngle = Math.max(0, Math.min(Math.PI, baseAngle - curlAmount * s * s));
    const arch = Math.sin(s * Math.PI) * 0.015 * (1 - Math.sin(baseAngle) * 0.6);
    const x = Math.cos(localAngle) * r;
    const y = Math.sin(localAngle) * r + arch + 0.0025 + yOffset;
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
  const isCompactViewport = () => window.innerWidth < 768;
  const compactInit = isCompactViewport();
  const renderer = new THREE.WebGLRenderer({
    canvas,
    antialias: true,
    powerPreference: 'high-performance',
  });
  const dpr = Math.min(window.devicePixelRatio, compactInit ? 1.25 : 1.75);
  renderer.setPixelRatio(dpr);
  renderer.setSize(window.innerWidth, window.innerHeight);
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.08;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFShadowMap;

  const maxAniso = Math.min(renderer.capabilities.getMaxAnisotropy(), compactInit ? 4 : 8);

  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x090d14);
  scene.fog = new THREE.FogExp2(0x090d14, 0.036);

  // Custom Warm-Twilight Architectural IBL for richer wood, brass, aluminum & ceramic reflections
  const envTex = createTwilightReflectionEnv(renderer);
  scene.environment = envTex;
  scene.environmentIntensity = 0.56;

  // Kick off /models/interviewer.glb download + Meshopt decode immediately IN PARALLEL with room construction!
  let disposed = false;
  let avatarLoaded = false;
  let avatarStudio: AvatarStudioHandle | null = null;
  let pendingClip = STUDIO_INTENTS[0].avatarClip;
  let onAvatarReadyCallback: (() => void) | null = null;

  const avatarPromise = createAvatarStudio(
    envTex,
    (pct) => {
      if (!disposed) callbacks.onLoadProgress?.(pct);
    },
    () => {
      avatarLoaded = true;
      onAvatarReadyCallback?.();
    },
    compactInit
  );

  const camera = new THREE.PerspectiveCamera(
    compactInit ? STUDIO_INTENTS[0].mobileFov : STUDIO_INTENTS[0].fov,
    window.innerWidth / Math.max(1, window.innerHeight),
    0.08,
    55
  );

  // MSAA HalfFloat EffectComposer (desktop) -> mobile renders directly via renderer.render() to save 5-mip bloom fill-rate
  const composerTarget = new THREE.WebGLRenderTarget(window.innerWidth, window.innerHeight, {
    type: THREE.HalfFloatType,
    samples: compactInit ? 0 : 4,
  });
  const composer = new EffectComposer(renderer, composerTarget);
  composer.setPixelRatio(dpr);
  composer.setSize(window.innerWidth, window.innerHeight);

  const renderPass = new RenderPass(scene, camera);
  const bloomPass = new UnrealBloomPass(
    new THREE.Vector2(window.innerWidth, window.innerHeight),
    0.14,
    0.42,
    1.28
  );
  const outputPass = new OutputPass();
  composer.addPass(renderPass);
  composer.addPass(bloomPass);
  composer.addPass(outputPass);

  // Track disposable GPU resources
  const disposableTextures: THREE.Texture[] = [envTex];
  const trackTex = <T extends THREE.Texture>(t: T): T => {
    disposableTextures.push(t);
    return t;
  };

  // ---------------------------------------------------------------------------
  // PBR Materials Library
  // ---------------------------------------------------------------------------
  const woodRes = compactInit ? 512 : 1024;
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

  const plasterPbr = createPlasterPbrTextures('#242934', maxAniso);
  trackTex(plasterPbr.map);
  trackTex(plasterPbr.bumpMap);
  trackTex(plasterPbr.roughnessMap);

  const rugTex = createFabricTextures('#2b313d', '#f2b458', maxAniso, true);
  trackTex(rugTex.map);
  trackTex(rugTex.bumpMap);

  const boucleTex = createFabricTextures('#334e45', '#d9a452', maxAniso, false);
  trackTex(boucleTex.map);
  trackTex(boucleTex.bumpMap);

  const chairFabricTex = createFabricTextures('#273040', '#60a5fa', maxAniso, false);
  trackTex(chairFabricTex.map);
  trackTex(chairFabricTex.bumpMap);

  const contactShadowTex = trackTex(createContactShadowTexture());
  const matContactShadow = new THREE.MeshBasicMaterial({
    map: contactShadowTex,
    transparent: true,
    opacity: 0.65,
    depthWrite: false,
  });

  const matFloor = new THREE.MeshStandardMaterial({
    map: floorPbr.map,
    bumpMap: floorPbr.bumpMap,
    bumpScale: 0.014,
    roughnessMap: floorPbr.roughnessMap,
    roughness: 0.92,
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

  const deskPadLeatherPbr = createLeatherPbrTextures('#171b24', maxAniso, false);
  trackTex(deskPadLeatherPbr.map);
  trackTex(deskPadLeatherPbr.bumpMap);
  trackTex(deskPadLeatherPbr.roughnessMap);

  const laptopMatLeatherPbr = createLeatherPbrTextures('#1e1916', maxAniso, true);
  trackTex(laptopMatLeatherPbr.map);
  trackTex(laptopMatLeatherPbr.bumpMap);
  trackTex(laptopMatLeatherPbr.roughnessMap);

  const bookLeatherPbr = createLeatherPbrTextures('#2d1e17', maxAniso, false);
  trackTex(bookLeatherPbr.map);
  trackTex(bookLeatherPbr.bumpMap);
  trackTex(bookLeatherPbr.roughnessMap);

  const stonewarePbr = createStonewarePbrTextures(maxAniso);
  trackTex(stonewarePbr.map);
  trackTex(stonewarePbr.bumpMap);

  const leafPbr = createLeafPbrTextures(maxAniso);
  trackTex(leafPbr.map);
  trackTex(leafPbr.bumpMap);
  trackTex(leafPbr.roughnessMap);

  const spunCopperTex = trackTex(createSpunCopperTexture(maxAniso));

  const matWalnut = new THREE.MeshPhysicalMaterial({
    map: walnutPbr.map,
    bumpMap: walnutPbr.bumpMap,
    bumpScale: 0.0085,
    roughnessMap: walnutPbr.roughnessMap,
    roughness: 0.72,
    metalness: 0.04,
    clearcoat: 0.24,
    clearcoatRoughness: 0.42,
  });

  const matOak = new THREE.MeshPhysicalMaterial({
    map: oakPbr.map,
    bumpMap: oakPbr.bumpMap,
    bumpScale: 0.0085,
    roughnessMap: oakPbr.roughnessMap,
    roughness: 0.74,
    metalness: 0.04,
    clearcoat: 0.2,
    clearcoatRoughness: 0.46,
  });

  const matAnodized = new THREE.MeshStandardMaterial({
    color: 0x1b202a,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0012,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.36,
    metalness: 0.84,
  });

  const matSpaceBlackAlum = new THREE.MeshStandardMaterial({
    color: 0x2b313e,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0014,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.34,
    metalness: 0.82,
  });

  const matBrushedAlum = new THREE.MeshStandardMaterial({
    color: 0xa2abb9,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0018,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.3,
    metalness: 0.88,
  });

  const matBrass = new THREE.MeshStandardMaterial({
    color: 0xdba756,
    bumpMap: brushedMetalPbr.bumpMap,
    bumpScale: 0.0016,
    roughnessMap: brushedMetalPbr.roughnessMap,
    roughness: 0.25,
    metalness: 0.92,
  });

  const matDeskPad = new THREE.MeshStandardMaterial({
    map: deskPadLeatherPbr.map,
    bumpMap: deskPadLeatherPbr.bumpMap,
    bumpScale: 0.004,
    roughnessMap: deskPadLeatherPbr.roughnessMap,
    roughness: 0.92,
    metalness: 0.02,
  });

  const matChairFabric = new THREE.MeshStandardMaterial({
    map: chairFabricTex.map,
    bumpMap: chairFabricTex.bumpMap,
    bumpScale: 0.006,
    roughness: 0.88,
    metalness: 0.02,
  });

  const matBoucle = new THREE.MeshPhysicalMaterial({
    map: boucleTex.map,
    bumpMap: boucleTex.bumpMap,
    bumpScale: 0.01,
    roughness: 0.92,
    sheen: 0.55,
    sheenRoughness: 0.75,
    sheenColor: new THREE.Color(0x6b9080),
  });

  const matPillow = new THREE.MeshPhysicalMaterial({
    color: 0xd49448,
    roughness: 0.88,
    sheen: 0.45,
    sheenColor: new THREE.Color(0xffdba8),
  });

  const matCeramic = new THREE.MeshPhysicalMaterial({
    map: stonewarePbr.map,
    bumpMap: stonewarePbr.bumpMap,
    bumpScale: 0.0028,
    roughness: 0.24,
    metalness: 0.02,
    clearcoat: 0.84,
    clearcoatRoughness: 0.12,
  });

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
  const coveLedBack = new THREE.Mesh(
    new THREE.BoxGeometry(6.6, 0.016, 0.016),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(1.95, 1.42, 0.85) })
  );
  coveLedBack.position.set(0.05, 3.105, -2.14);
  room.add(coveLedBack);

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

  // Subtle translucent reflective window glass pane
  const windowGlass = new THREE.Mesh(
    new THREE.PlaneGeometry(3.16, 1.94),
    new THREE.MeshPhysicalMaterial({
      color: 0xdbeafe,
      transparent: true,
      opacity: 0.07,
      roughness: 0.05,
      metalness: 0.06,
      clearcoat: 1.0,
    })
  );
  windowGlass.position.set(-3.66, 1.74, 0.38);
  windowGlass.rotation.y = Math.PI / 2;
  room.add(windowGlass);

  // Atmospheric twilight vista outside the window
  const cityTex = trackTex(createTwilightCityTexture(maxAniso));
  const cityBackdrop = new THREE.Mesh(
    new THREE.PlaneGeometry(4.8, 3.0),
    new THREE.MeshBasicMaterial({ map: cityTex })
  );
  cityBackdrop.position.set(-4.65, 1.76, 0.38);
  cityBackdrop.rotation.y = Math.PI / 2;
  room.add(cityBackdrop);

  // Sheer folded linen curtains framing the panoramic window + bronze curtain rings
  const curtainRod = new THREE.Mesh(new THREE.CylinderGeometry(0.012, 0.012, 3.65, 12), matAnodized);
  curtainRod.rotation.x = Math.PI / 2;
  curtainRod.position.set(-3.44, 2.86, 0.38);
  room.add(curtainRod);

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

  // Curved Ultrawide Monitor Body (1800R curve)
  const monW = 0.88;
  const monH = 0.44;
  const monCurveR = 1.95;

  const monBackGeo = createCurvedPanelGeometry(monW + 0.026, monH + 0.028, monCurveR, 32);
  const monBack = new THREE.Mesh(
    monBackGeo,
    new THREE.MeshStandardMaterial({
      color: 0x141821,
      roughness: 0.32,
      metalness: 0.72,
      side: THREE.DoubleSide,
    })
  );
  monBack.position.set(0, 0.39, -0.018);
  monBack.castShadow = true;
  monitorGroup.add(monBack);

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

  // Live 3D Avatar Video Tile Sub-Panel (aligned pixel-perfectly behind the rounded UI cutout!)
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
    emissiveIntensity: 0.88,
    roughness: 0.72,
    metalness: 0.0,
  });
  const avatarScreenMesh = new THREE.Mesh(avatarTileGeo, avatarScreenMat);
  avatarScreenMesh.position.set(0, 0.39, 0.0004);
  monitorGroup.add(avatarScreenMesh);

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
  const camLed = new THREE.Mesh(
    new THREE.SphereGeometry(0.0038, 10, 10),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.3, 2.2, 1.1) })
  );
  camLed.position.set(0.024, 0.632, 0.024);
  monitorGroup.add(camLed);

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
  // Large knurled brushed-aluminum monitor volume dial + glowing amber halo ring
  const dacKnob = new THREE.Mesh(new THREE.CylinderGeometry(0.014, 0.015, 0.016, 24), matBrushedAlum);
  dacKnob.rotation.x = Math.PI / 2;
  dacKnob.position.set(0.032, 0.022, 0.058);
  audioDac.add(dacKnob);
  const dacHalo = new THREE.Mesh(
    new THREE.TorusGeometry(0.0165, 0.0016, 8, 24),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.1, 1.45, 0.52) })
  );
  dacHalo.position.set(0.032, 0.022, 0.0535);
  audioDac.add(dacHalo);
  // Twin precision brass preamp gain knobs
  [-0.044, -0.012].forEach((gx) => {
    const gKnob = new THREE.Mesh(new THREE.CylinderGeometry(0.0072, 0.0078, 0.013, 18), matBrass);
    gKnob.rotation.x = Math.PI / 2;
    gKnob.position.set(gx, 0.022, 0.057);
    audioDac.add(gKnob);
  });
  // 4 micro LED level meter dots (emerald -> amber)
  [0, 1, 2, 3].forEach((li) => {
    const led = new THREE.Mesh(
      new THREE.CircleGeometry(0.002, 10),
      new THREE.MeshBasicMaterial({
        color: li < 3 ? new THREE.Color(0.35, 1.9, 1.1) : new THREE.Color(2.2, 1.5, 0.45),
      })
    );
    led.position.set(0.058, 0.012 + li * 0.0068, 0.054);
    audioDac.add(led);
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
      kDummy.position.set(-0.155 + c * 0.022, 0.014, -0.044 + r * 0.022);
      kDummy.updateMatrix();
      keyMesh.setMatrixAt(kIdx, kDummy.matrix);
      const isAccent = (r === 0 && c === 0) || (r === 3 && c === 14);
      const isMod = c === 0 || c === 14 || r === 4;
      keyMesh.setColorAt(kIdx, isAccent ? colAmber : isMod ? colDark : colMid);
      kIdx++;
    }
  }
  keyboard.add(keyMesh);

  // Sculpted Solid Walnut Keyboard Wrist Rest catching warm monitor light bar highlights
  const wristRest = addRoundedBox(interviewZone, 0.355, 0.015, 0.068, 0.006, matWalnut, -0.08, 0.761, 0.312, true);
  wristRest.rotation.x = 0.04;
  addContactShadow(interviewZone, 0.38, 0.09, -0.08, 0.757, 0.312, 0.36);

  // Sculpted Wireless Mouse with brushed-aluminum scroll wheel & subtle side accent
  const mouse = new THREE.Mesh(new THREE.CapsuleGeometry(0.022, 0.042, 8, 16), matAnodized);
  mouse.rotation.x = Math.PI / 2;
  mouse.scale.set(1.15, 1.0, 0.62);
  mouse.position.set(0.24, 0.768, 0.21);
  mouse.castShadow = true;
  interviewZone.add(mouse);
  const scrollWheel = new THREE.Mesh(new THREE.CylinderGeometry(0.0055, 0.0055, 0.0045, 14), matBrushedAlum);
  scrollWheel.rotation.z = Math.PI / 2;
  scrollWheel.position.set(0.24, 0.781, 0.186);
  interviewZone.add(scrollWheel);
  addContactShadow(interviewZone, 0.1, 0.14, 0.24, 0.757, 0.21, 0.45);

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
    // Spun-copper woofer cone & black dust cap
    const wooferRing = new THREE.Mesh(new THREE.TorusGeometry(0.036, 0.005, 10, 24), matAnodized);
    wooferRing.position.set(0, 0.088, 0.084);
    sp.add(wooferRing);
    const wooferCone = new THREE.Mesh(
      new THREE.CircleGeometry(0.034, 28),
      new THREE.MeshStandardMaterial({
        map: spunCopperTex,
        roughness: 0.3,
        metalness: 0.78,
      })
    );
    wooferCone.position.set(0, 0.088, 0.0835);
    sp.add(wooferCone);
    const dustCap = new THREE.Mesh(new THREE.SphereGeometry(0.011, 14, 10), matAnodized);
    dustCap.scale.set(1, 1, 0.5);
    dustCap.position.set(0, 0.088, 0.084);
    sp.add(dustCap);
    // Silk dome tweeter
    const tweeter = new THREE.Mesh(new THREE.SphereGeometry(0.014, 16, 12), matAnodized);
    tweeter.scale.set(1, 1, 0.45);
    tweeter.position.set(0, 0.172, 0.084);
    sp.add(tweeter);
    addContactShadow(sp, 0.19, 0.22, 0, 0.0015, 0, 0.45);
    desk.add(sp);
  };
  makeSpeaker(-0.56, 0.24);
  makeSpeaker(0.52, -0.26);

  // --- ZONE 2: INSTALL (Photorealistic Unibody Space-Black Laptop + Backlit Keys + USB-C + Brass Lamp) ---
  const installZone = new THREE.Group();
  desk.add(installZone);

  const laptop = new THREE.Group();
  laptop.position.set(0.88, 0.75, 0.08);
  laptop.rotation.y = -0.46;
  installZone.add(laptop);

  // Full-Grain Pebbled Saddle-Leather Desk Mat with texture-baked perimeter stitching (zero z-fighting!)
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
  addRoundedBox(laptop, 0.442, 0.0052, 0.308, 0.0024, matSaddleLeather, 0, 0.0026, 0.004, false);

  // Sculpted Unibody Space-Black Aluminum Chassis with beveled edge & micro rubber feet
  addRoundedBox(laptop, 0.356, 0.013, 0.246, 0.005, matSpaceBlackAlum, 0, 0.012, 0, true);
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

  // Braided USB-C Power Cable plugged directly into the laptop's left port -> cleanly into the desk grommet!
  addRoundedBox(laptop, 0.022, 0.0075, 0.013, 0.0025, matBrushedAlum, -0.19, 0.012, -0.055, true);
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
  addRoundedBox(laptop, 0.284, 0.0025, 0.112, 0.002, new THREE.MeshStandardMaterial({ color: 0x0e1118, roughness: 0.92 }), 0, 0.0172, -0.026, false);
  const kbBacklight = new THREE.Mesh(
    new THREE.PlaneGeometry(0.272, 0.098),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(0.55, 0.48, 0.38), transparent: true, opacity: 0.35 })
  );
  kbBacklight.rotation.x = -Math.PI / 2;
  kbBacklight.position.set(0, 0.0186, -0.026);
  laptop.add(kbBacklight);

  // 70 Real Sculpted Chiclet Laptop Keycaps (InstancedMesh — single draw call!)
  const lapKeyGeo = new RoundedBoxGeometry(0.0158, 0.0032, 0.0148, 1, 0.001);
  const lapKeyMat = new THREE.MeshStandardMaterial({
    color: 0x181c24,
    roughness: 0.48,
    metalness: 0.12,
  });
  const lapRows = 5;
  const lapCols = 14;
  const lapKeys = new THREE.InstancedMesh(lapKeyGeo, lapKeyMat, lapRows * lapCols);
  const lkDummy = new THREE.Object3D();
  let lkIdx = 0;
  for (let r = 0; r < lapRows; r++) {
    for (let c = 0; c < lapCols; c++) {
      // Skip middle columns on bottom row where sculpted wider spacebar sits
      const isSpaceArea = r === 4 && c >= 4 && c <= 9;
      if (isSpaceArea) {
        lkDummy.scale.set(0.001, 0.001, 0.001);
        lkDummy.position.set(0, 0.01, 0);
      } else {
        lkDummy.scale.set(1, 1, 1);
        lkDummy.position.set(-0.126 + c * 0.0194, 0.0198, -0.064 + r * 0.019);
      }
      lkDummy.updateMatrix();
      lapKeys.setMatrixAt(lkIdx++, lkDummy.matrix);
    }
  }
  laptop.add(lapKeys);
  // Subtle brushed-titanium Touch ID sensor ring on top-right key
  const touchIdRing = new THREE.Mesh(new THREE.RingGeometry(0.0044, 0.0056, 20), matBrushedAlum);
  touchIdRing.rotation.x = -Math.PI / 2;
  touchIdRing.position.set(-0.126 + 13 * 0.0194, 0.0216, -0.064);
  laptop.add(touchIdRing);
  // Wide sculpted spacebar key
  addRoundedBox(laptop, 0.112, 0.0032, 0.0148, 0.001, lapKeyMat, 0, 0.0198, -0.064 + 4 * 0.019, false);

  // Twin Micro-Perforated Speaker Grille Strips flanking keyboard
  [-0.157, 0.157].forEach((gx) => {
    addRoundedBox(
      laptop,
      0.018,
      0.0012,
      0.106,
      0.0005,
      new THREE.MeshStandardMaterial({ color: 0x151922, roughness: 0.85, metalness: 0.4 }),
      gx,
      0.0183,
      -0.026,
      false
    );
  });

  // Precision Glass Force-Touch Trackpad with crisp recessed aluminum hairline surround
  addRoundedBox(laptop, 0.116, 0.0016, 0.074, 0.002, matAnodized, 0, 0.0178, 0.072, false);
  addRoundedBox(
    laptop,
    0.112,
    0.0018,
    0.07,
    0.002,
    new THREE.MeshPhysicalMaterial({
      color: 0x2a303c,
      roughness: 0.22,
      metalness: 0.48,
      clearcoat: 0.65,
      clearcoatRoughness: 0.16,
    }),
    0,
    0.0181,
    0.072,
    false
  );
  addContactShadow(laptop, 0.48, 0.35, 0, 0.0012, 0.004, 0.52);

  // Cylindrical Machined Aluminum Hinge Barrel joining base & lid
  const hingeBarrel = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0068, 0.0068, 0.236, 16),
    matAnodized
  );
  hingeBarrel.rotation.z = Math.PI / 2;
  hingeBarrel.position.set(0, 0.0185, -0.116);
  laptop.add(hingeBarrel);

  // Hinged Ultra-Thin Aluminum Display Lid (angled 106 deg)
  const lidPivot = new THREE.Group();
  lidPivot.position.set(0, 0.019, -0.118);
  lidPivot.rotation.x = -0.22;
  laptop.add(lidPivot);

  // Outer machined Space-Black aluminum shell + dark glossy front glass bezel
  addRoundedBox(lidPivot, 0.356, 0.236, 0.0072, 0.0035, matSpaceBlackAlum, 0, 0.118, 0, true);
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
  // Subtle centered laptop webcam notch & tiny glass lens
  addRoundedBox(lidPivot, 0.044, 0.009, 0.0015, 0.001, matAnodized, 0, 0.224, 0.0048, false);
  const lapCamLens = new THREE.Mesh(
    new THREE.CircleGeometry(0.0024, 12),
    new THREE.MeshBasicMaterial({ color: 0x26354d })
  );
  lapCamLens.position.set(0, 0.224, 0.0058);
  lidPivot.add(lapCamLens);

  const laptopInstaller = createLaptopInstallerTexture(maxAniso);
  trackTex(laptopInstaller.texture);
  const laptopScreen = new THREE.Mesh(
    new THREE.PlaneGeometry(0.334, 0.208),
    new THREE.MeshStandardMaterial({
      color: 0x000000,
      emissiveMap: laptopInstaller.texture,
      emissive: 0xffffff,
      emissiveIntensity: 0.82,
      roughness: 0.82,
      metalness: 0.0,
    })
  );
  laptopScreen.position.set(0, 0.118, 0.0049);
  lidPivot.add(laptopScreen);

  // Machined Aluminum & Brass USB-C Installer Flash Drive resting right in front of laptop
  const usbGroup = new THREE.Group();
  usbGroup.position.set(0.62, 0.75, 0.28);
  usbGroup.rotation.y = 0.52;
  installZone.add(usbGroup);

  addRoundedBox(usbGroup, 0.074, 0.014, 0.024, 0.004, matBrushedAlum, 0, 0.007, 0, true);
  // Dark chamfered recessed badge plate + knurled brass collar
  addRoundedBox(usbGroup, 0.036, 0.002, 0.014, 0.001, matAnodized, 0.006, 0.0142, 0, false);
  addRoundedBox(usbGroup, 0.008, 0.0155, 0.0255, 0.0015, matBrass, 0.03, 0.007, 0, false);
  // Machined USB-C connector tip
  addRoundedBox(usbGroup, 0.018, 0.008, 0.014, 0.002, matBrass, 0.044, 0.007, 0, true);
  // Subtle glowing amber activity ring + rear machined brass keyring loop on USB drive
  const usbLed = new THREE.Mesh(
    new THREE.BoxGeometry(0.004, 0.015, 0.025),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(2.2, 1.5, 0.55) })
  );
  usbLed.position.set(-0.022, 0.007, 0);
  usbGroup.add(usbLed);
  const usbLoop = new THREE.Mesh(new THREE.TorusGeometry(0.009, 0.0018, 8, 18), matBrass);
  usbLoop.rotation.x = Math.PI / 2;
  usbLoop.position.set(-0.043, 0.007, 0);
  usbGroup.add(usbLoop);
  addContactShadow(usbGroup, 0.11, 0.05, 0.006, 0.0015, 0, 0.42);

  // Ribbed Aluminum Pocket NVMe SSD Drive resting cleanly on walnut between desk mat and laptop pad
  const ssdGroup = new THREE.Group();
  ssdGroup.position.set(0.56, 0.75, 0.13);
  ssdGroup.rotation.y = 0.34;
  installZone.add(ssdGroup);
  addRoundedBox(ssdGroup, 0.098, 0.014, 0.054, 0.004, matSpaceBlackAlum, 0, 0.007, 0, true);
  // 7 precision-milled cooling heatsink ribs along the top face
  for (let i = 0; i < 7; i++) {
    addRoundedBox(
      ssdGroup,
      0.076,
      0.0022,
      0.0032,
      0.0006,
      matBrushedAlum,
      -0.004,
      0.0145,
      -0.018 + i * 0.006,
      false
    );
  }
  // Brushed-brass chamfered connector end-cap + micro sky-blue activity LED
  addRoundedBox(ssdGroup, 0.009, 0.0142, 0.0542, 0.002, matBrass, 0.046, 0.007, 0, false);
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

  // Frosted warm tungsten Edison globe bulb tucked inside dome
  const dlBulb = new THREE.Mesh(new THREE.SphereGeometry(0.029, 20, 14), matWarmBulb);
  dlBulb.position.set(0, -0.072, 0);
  dlHead.add(dlBulb);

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
  });
  addContactShadow(credenza, 1.95, 0.72, 0, 0.002, 0, 0.58);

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
  addContactShadow(phoneGroup, 0.15, 0.15, 0, 0.0015, 0, 0.45);

  // Modern Titanium Smartphone Chassis with slim side buttons, antenna bands & braided charging cable
  const phoneTilt = new THREE.Group();
  phoneTilt.position.set(0, 0.118, 0.002);
  phoneTilt.rotation.x = -0.3;
  phoneGroup.add(phoneTilt);

  addRoundedBox(phoneTilt, 0.082, 0.168, 0.01, 0.004, matBrushedAlum, 0, 0, 0, true);
  addRoundedBox(phoneTilt, 0.077, 0.163, 0.0105, 0.003, matAnodized, 0, 0, 0.0005, false);
  // Subtle titanium antenna break inlays & top earpiece slit
  addRoundedBox(phoneTilt, 0.083, 0.0018, 0.008, 0.0005, matAnodized, 0, 0.064, 0, false);
  addRoundedBox(phoneTilt, 0.083, 0.0018, 0.008, 0.0005, matAnodized, 0, -0.064, 0, false);
  addRoundedBox(phoneTilt, 0.016, 0.0018, 0.001, 0.0004, matBrushedAlum, 0, 0.079, 0.0058, false);
  // Machined side power & volume buttons
  addRoundedBox(phoneTilt, 0.003, 0.022, 0.004, 0.001, matBrushedAlum, 0.042, 0.018, 0, false);
  addRoundedBox(phoneTilt, 0.003, 0.016, 0.004, 0.001, matBrushedAlum, -0.042, 0.026, 0, false);
  addRoundedBox(phoneTilt, 0.003, 0.016, 0.004, 0.001, matBrushedAlum, -0.042, 0.004, 0, false);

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

  const phoneTex = trackTex(createPhoneContactsTexture(maxAniso));
  const phoneScreen = new THREE.Mesh(
    new THREE.PlaneGeometry(0.073, 0.154),
    new THREE.MeshStandardMaterial({
      color: 0x000000,
      emissiveMap: phoneTex,
      emissive: 0xffffff,
      emissiveIntensity: 0.82,
      roughness: 0.88,
      metalness: 0.0,
    })
  );
  phoneScreen.position.z = 0.0062;
  phoneTilt.add(phoneScreen);

  // Steaming Hand-Thrown Ceramic Espresso Cup & Saucer (beside smartphone)
  const espresso = new THREE.Group();
  espresso.position.set(-0.56, 0.78, 0.06);
  credenza.add(espresso);

  const saucerPts = [
    new THREE.Vector2(0.0, 0.0),
    new THREE.Vector2(0.045, 0.0),
    new THREE.Vector2(0.072, 0.012),
    new THREE.Vector2(0.068, 0.015),
    new THREE.Vector2(0.04, 0.005),
    new THREE.Vector2(0.0, 0.005),
  ];
  const saucer = new THREE.Mesh(new THREE.LatheGeometry(saucerPts, 28), matCeramic);
  saucer.castShadow = true;
  saucer.receiveShadow = true;
  espresso.add(saucer);

  const cupPts = [
    new THREE.Vector2(0.0, 0.006),
    new THREE.Vector2(0.028, 0.006),
    new THREE.Vector2(0.042, 0.042),
    new THREE.Vector2(0.044, 0.078),
    new THREE.Vector2(0.039, 0.078),
    new THREE.Vector2(0.036, 0.014),
    new THREE.Vector2(0.0, 0.014),
  ];
  const cup = new THREE.Mesh(new THREE.LatheGeometry(cupPts, 28), matCeramic);
  cup.castShadow = true;
  espresso.add(cup);

  const cupHandle = new THREE.Mesh(new THREE.TorusGeometry(0.02, 0.0045, 10, 18, Math.PI), matCeramic);
  cupHandle.rotation.z = -Math.PI / 2;
  cupHandle.position.set(0.042, 0.046, 0);
  espresso.add(cupHandle);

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
  espresso.add(crema);
  // Cork-inlaid dark walnut drink coaster grounding the saucer
  const coaster = new THREE.Mesh(new THREE.CylinderGeometry(0.082, 0.084, 0.004, 28), matWalnut);
  coaster.position.y = 0.002;
  coaster.receiveShadow = true;
  espresso.add(coaster);
  // Small dark artisan chocolate square resting on gold foil on the saucer edge
  addRoundedBox(espresso, 0.024, 0.0014, 0.024, 0.0005, matBrass, -0.046, 0.0125, 0.022, false);
  addRoundedBox(
    espresso,
    0.019,
    0.005,
    0.019,
    0.0015,
    new THREE.MeshStandardMaterial({ color: 0x26150e, roughness: 0.42 }),
    -0.046,
    0.0155,
    0.022,
    true
  );
  // Delicate brushed-brass espresso spoon resting on saucer
  const spoonHandle = new THREE.Mesh(new THREE.CylinderGeometry(0.0018, 0.0024, 0.075, 10), matBrass);
  spoonHandle.rotation.z = Math.PI / 2;
  spoonHandle.rotation.y = 0.55;
  spoonHandle.position.set(0.025, 0.015, 0.048);
  espresso.add(spoonHandle);
  const spoonBowl = new THREE.Mesh(new THREE.SphereGeometry(0.0085, 12, 8), matBrass);
  spoonBowl.scale.set(1.3, 0.28, 0.85);
  spoonBowl.position.set(-0.008, 0.014, 0.068);
  spoonBowl.rotation.y = 0.55;
  espresso.add(spoonBowl);
  addContactShadow(espresso, 0.2, 0.2, 0, 0.0012, 0, 0.42);

  // Stacked Architectural Hardcover Design Books + Brass Prism + Ribbed Bud Vase beside Smartphone
  const pageBlockTex = trackTex(createPageBlockEdgeTexture(maxAniso));
  const matPageStriated = new THREE.MeshStandardMaterial({
    map: pageBlockTex,
    roughness: 0.9,
  });
  const credenzaBooks = new THREE.Group();
  credenzaBooks.position.set(0.14, 0.78, -0.02);
  credenzaBooks.rotation.y = 0.14;
  credenza.add(credenzaBooks);

  // Bottom large slate-navy hardcover book
  addRoundedBox(
    credenzaBooks,
    0.22,
    0.026,
    0.162,
    0.003,
    new THREE.MeshStandardMaterial({ color: 0x243347, roughness: 0.78 }),
    0,
    0.013,
    0,
    true
  );
  addRoundedBox(credenzaBooks, 0.212, 0.021, 0.154, 0.001, matPageStriated, 0.004, 0.013, 0, false);
  // Gold-foil spine stripe
  addRoundedBox(credenzaBooks, 0.003, 0.024, 0.14, 0.0005, matBrass, -0.1095, 0.013, 0, false);

  // Top warm sand-linen hardcover book rotated slightly organically
  const topBook = new THREE.Group();
  topBook.position.set(0.008, 0.026, 0.004);
  topBook.rotation.y = -0.11;
  credenzaBooks.add(topBook);
  addRoundedBox(
    topBook,
    0.188,
    0.02,
    0.138,
    0.003,
    new THREE.MeshStandardMaterial({ color: 0xbfb39e, roughness: 0.85 }),
    0,
    0.01,
    0,
    true
  );
  addRoundedBox(topBook, 0.18, 0.016, 0.13, 0.001, matPageStriated, 0.004, 0.01, 0, false);
  // Heavy brushed-brass geometric octahedron paperweight catching golden dome-lamp glint
  const brassPrism = new THREE.Mesh(new THREE.OctahedronGeometry(0.026, 0), matBrass);
  brassPrism.position.set(-0.042, 0.042, 0.018);
  brassPrism.rotation.set(0.32, 0.55, 0.18);
  brassPrism.castShadow = true;
  topBook.add(brassPrism);
  // Petite ceramic bud vase with twin delicate botanical stems
  const budVase = new THREE.Mesh(
    new THREE.LatheGeometry(
      [
        new THREE.Vector2(0, 0),
        new THREE.Vector2(0.024, 0),
        new THREE.Vector2(0.032, 0.038),
        new THREE.Vector2(0.014, 0.088),
        new THREE.Vector2(0.016, 0.105),
      ],
      24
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

  // Soft feathered sprite wisps for realistic espresso steam
  const softParticleTex = trackTex(createSoftParticleTexture());
  const steamPuffs: THREE.Sprite[] = [];
  for (let i = 0; i < 4; i++) {
    const sprite = new THREE.Sprite(
      new THREE.SpriteMaterial({
        map: softParticleTex,
        color: 0xffeed8,
        transparent: true,
        opacity: 0.12,
        depthWrite: false,
      })
    );
    sprite.userData.phase = i * 0.25;
    espresso.add(sprite);
    steamPuffs.push(sprite);
  }

  // Sculpted Smoked-Glass Mushroom Table Dome Lamp (right edge of credenza)
  const domeLamp = new THREE.Group();
  domeLamp.position.set(0.46, 0.78, -0.02);
  credenza.add(domeLamp);

  const domeBasePts = [
    new THREE.Vector2(0, 0),
    new THREE.Vector2(0.075, 0),
    new THREE.Vector2(0.065, 0.06),
    new THREE.Vector2(0.045, 0.15),
    new THREE.Vector2(0.04, 0.2),
  ];
  const domeStem = new THREE.Mesh(new THREE.LatheGeometry(domeBasePts, 28), matBrass);
  domeStem.castShadow = true;
  domeLamp.add(domeStem);

  // Smoked-glass mushroom shade without expensive full-scene transmission pass (+30-50% GPU FPS!)
  const domeShade = new THREE.Mesh(
    new THREE.SphereGeometry(0.145, 32, 20, 0, Math.PI * 2, 0, Math.PI * 0.56),
    new THREE.MeshPhysicalMaterial({
      color: 0xffe4be,
      emissive: 0xffa94d,
      emissiveIntensity: 0.78,
      roughness: 0.22,
      clearcoat: 0.65,
      clearcoatRoughness: 0.18,
      transparent: true,
      opacity: 0.92,
      side: THREE.DoubleSide,
    })
  );
  domeShade.position.y = 0.175;
  domeLamp.add(domeShade);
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
  const faqZone = new THREE.Group();
  room.add(faqZone);

  // Sculpted Mid-Century Designer Boucle Armchair with Bolsters & Draped Throw Blanket
  const armchair = new THREE.Group();
  armchair.position.set(-2.34, 0, 0.82);
  armchair.rotation.y = 0.72;
  faqZone.add(armchair);

  // Structural oak base cradle
  addRoundedBox(armchair, 0.8, 0.045, 0.74, 0.012, matOak, 0, 0.29, 0, true);
  // Plush rounded seat cushion
  addRoundedBox(armchair, 0.78, 0.17, 0.76, 0.068, matBoucle, 0, 0.4, 0.01, true);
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
  }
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
    map: bookBank.leftTextures[0],
    bumpMap: paperBumpTex,
    bumpScale: 0.0022,
    roughness: 0.88,
  });
  const rightPageMat = new THREE.MeshStandardMaterial({
    map: bookBank.rightTextures[0],
    bumpMap: paperBumpTex,
    bumpScale: 0.0022,
    roughness: 0.88,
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
    // Highlight the active bookmark tab cleanly
    faqTabMeshes.forEach((tab, idx) => {
      const active = idx === clamped;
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

  // Sculpted Fountain Pen on a Curved Walnut Pen Rest (obsidian resin barrel + brass band + clip + gold nib)
  const penGroup = new THREE.Group();
  penGroup.position.set(0.268, 0.008, 0.02);
  penGroup.rotation.y = 1.24;
  notebook.add(penGroup);
  addRoundedBox(penGroup, 0.026, 0.007, 0.022, 0.003, matWalnut, -0.01, -0.0075, 0, true);
  const penBarrel = new THREE.Mesh(
    new THREE.CylinderGeometry(0.0052, 0.0042, 0.125, 14),
    new THREE.MeshPhysicalMaterial({ color: 0x161922, roughness: 0.22, clearcoat: 0.9 })
  );
  penBarrel.rotation.z = Math.PI / 2;
  penBarrel.castShadow = true;
  penGroup.add(penBarrel);
  const penBand = new THREE.Mesh(new THREE.CylinderGeometry(0.0056, 0.0056, 0.012, 14), matBrass);
  penBand.rotation.z = Math.PI / 2;
  penBand.position.x = 0.015;
  penGroup.add(penBand);
  const penNib = new THREE.Mesh(new THREE.ConeGeometry(0.0042, 0.022, 12), matBrass);
  penNib.rotation.z = -Math.PI / 2;
  penNib.position.x = 0.072;
  penGroup.add(penNib);
  const penClip = addRoundedBox(penGroup, 0.045, 0.002, 0.0024, 0.0006, matBrass, -0.022, 0.0062, 0, false);
  penClip.castShadow = false;
  addContactShadow(notebook, 0.48, 0.36, 0, -0.005, 0, 0.42);

  // Folded Slim-Frame Reading Glasses resting naturally flat beside the FAQ notebook on the oak table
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
  // Frame front lying gently tilted (frames face up-slightly-angled while resting on folded arms)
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
  // Delicate brass nose bridge & temple hinges connected cleanly to outer rims
  const bridge = new THREE.Mesh(new THREE.CylinderGeometry(0.0014, 0.0014, 0.014, 10), matBrass);
  bridge.rotation.z = Math.PI / 2;
  bridge.position.set(0, 0.002, 0);
  glassesFront.add(bridge);
  [-0.044, 0.044].forEach((hx) => {
    const hinge = addRoundedBox(glassesFront, 0.005, 0.004, 0.006, 0.001, matBrass, hx, 0.003, -0.002, false);
    hinge.castShadow = false;
  });
  // Open sculpted temple arms resting neatly backward on the oak tabletop
  const armL = addRoundedBox(glassesGroup, 0.0032, 0.0036, 0.095, 0.0012, matTortoise, -0.044, 0.011, -0.028, true);
  armL.rotation.x = 0.14;
  armL.rotation.y = 0.08;
  const armR = addRoundedBox(glassesGroup, 0.0032, 0.0036, 0.095, 0.0012, matTortoise, 0.044, 0.011, -0.028, true);
  armR.rotation.x = 0.14;
  armR.rotation.y = -0.08;
  addContactShadow(glassesGroup, 0.12, 0.12, 0, 0.001, -0.018, 0.34);

  // Amber Ribbed-Glass Candle Votive casting living warm golden highlights across the FAQ pages
  const candleGroup = new THREE.Group();
  candleGroup.position.set(-0.22, 0.437, -0.23);
  coffeeTable.add(candleGroup);
  const candleGlass = new THREE.Mesh(
    new THREE.CylinderGeometry(0.036, 0.032, 0.072, 24, 1, true),
    new THREE.MeshPhysicalMaterial({
      color: 0xc26e24,
      transparent: true,
      opacity: 0.56,
      roughness: 0.18,
      clearcoat: 1.0,
      side: THREE.DoubleSide,
    })
  );
  candleGlass.position.y = 0.036;
  candleGroup.add(candleGlass);
  const candleWax = new THREE.Mesh(
    new THREE.CylinderGeometry(0.031, 0.029, 0.042, 20),
    new THREE.MeshStandardMaterial({
      color: 0xebd8be,
      emissive: 0xd97a26,
      emissiveIntensity: 0.22,
      roughness: 0.72,
    })
  );
  candleWax.position.y = 0.021;
  candleGroup.add(candleWax);
  const candleFlame = new THREE.Mesh(
    new THREE.ConeGeometry(0.0046, 0.016, 12),
    new THREE.MeshBasicMaterial({ color: new THREE.Color(1.9, 1.25, 0.48) })
  );
  candleFlame.position.y = 0.052;
  candleGroup.add(candleFlame);
  const candleHalo = new THREE.Sprite(
    new THREE.SpriteMaterial({
      map: softParticleTex,
      color: 0xffa642,
      transparent: true,
      opacity: 0.28,
      blending: THREE.AdditiveBlending,
      depthWrite: false,
    })
  );
  candleHalo.position.y = 0.055;
  candleHalo.scale.set(0.06, 0.06, 1);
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
      side: THREE.DoubleSide,
    })
  );
  flShade.position.set(0.36, 1.66, -0.32);
  floorLamp.add(flShade);

  const flBulb = new THREE.Mesh(new THREE.SphereGeometry(0.04, 14, 12), matWarmBulb);
  flBulb.position.set(0.36, 1.66, -0.32);
  floorLamp.add(flBulb);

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

  // ---------------------------------------------------------------------------
  // 6. CINEMATIC STUDIO LIGHTING RIG (Physically Scaled + Area Lights)
  // ---------------------------------------------------------------------------
  const hemi = new THREE.HemisphereLight(0x88b0f0, 0x2d2219, 0.42);
  scene.add(hemi);

  // Cool Blue-Hour Twilight Sunlight grazing through the left window mullions
  const windowSun = new THREE.DirectionalLight(0x9ec4ff, 1.15);
  windowSun.position.set(-7.2, 4.4, 1.3);
  windowSun.target.position.set(0.3, 0.4, -0.35);
  windowSun.castShadow = true;
  windowSun.shadow.mapSize.set(2048, 2048);
  windowSun.shadow.camera.left = -5.2;
  windowSun.shadow.camera.right = 5.2;
  windowSun.shadow.camera.top = 4.6;
  windowSun.shadow.camera.bottom = -4.2;
  windowSun.shadow.camera.near = 1.5;
  windowSun.shadow.camera.far = 18;
  windowSun.shadow.normalBias = 0.024;
  windowSun.shadow.bias = -0.00025;
  windowSun.shadow.radius = 3.5;
  windowSun.shadow.intensity = 0.7;
  // Static apartment geometry: bake directional shadow map once instead of every frame!
  windowSun.shadow.autoUpdate = false;
  windowSun.shadow.needsUpdate = true;
  scene.add(windowSun, windowSun.target);

  // Soft Window Area Light (silky sky reflections across oak floor, laptop & armchair)
  const windowArea = new THREE.RectAreaLight(0x82b2f5, 1.15, 3.1, 1.9);
  windowArea.position.set(-3.42, 1.74, 0.38);
  windowArea.lookAt(0.5, 1.1, 0.1);
  scene.add(windowArea);

  // Warm Monitor Rear Bias Area Light (glows softly onto the fluted walnut wall slats!)
  const biasArea = new THREE.RectAreaLight(0xffa952, 2.8, 1.15, 0.24);
  biasArea.position.set(-0.6, 1.14, -2.02);
  biasArea.lookAt(-0.6, 1.14, -2.55);
  scene.add(biasArea);

  // Subtle Cool Monitor Screen Spill onto mechanical keyboard & walnut desk
  const monitorSpill = new THREE.RectAreaLight(0x7bbaff, 0.9, 0.86, 0.42);
  monitorSpill.position.set(-0.6, 1.14, -1.92);
  monitorSpill.lookAt(-0.6, 0.88, -1.1);
  scene.add(monitorSpill);

  // Warm-Neutral Monitor Top Light Bar SpotLight (downward-only beam onto keyboard & DAC — zero glare on monitor glass!)
  const lightBarLight = new THREE.SpotLight(0xffe7c2, 1.35, 2.2, Math.PI / 3.1, 0.92, 2);
  lightBarLight.position.set(-0.6, 1.34, -1.74);
  lightBarLight.target.position.set(-0.6, 0.75, -1.5);
  scene.add(lightBarLight, lightBarLight.target);

  // Subtle Cool Twilight Grazing Rim on Install Laptop & Ribbed SSD (fast PointLight instead of extra RectAreaLight!)
  const laptopRimLight = new THREE.PointLight(0x88bcff, 0.62, 1.9, 2);
  laptopRimLight.position.set(-0.08, 1.02, -1.28);
  scene.add(laptopRimLight);

  // Warm Tungsten Architect Desk Lamp SpotLight (physically tuned for laptop keys, USB & walnut grain)
  const deskSpot = new THREE.SpotLight(0xffcf88, 3.1, 5.5, Math.PI / 2.1, 0.92, 2);
  deskSpot.position.set(0.32, 1.16, -1.66);
  deskSpot.target.position.set(0.24, 0.75, -1.52);
  deskSpot.castShadow = true;
  deskSpot.shadow.mapSize.set(1024, 1024);
  deskSpot.shadow.bias = -0.0003;
  deskSpot.shadow.normalBias = 0.015;
  deskSpot.shadow.radius = 3.0;
  deskSpot.shadow.autoUpdate = false;
  deskSpot.shadow.needsUpdate = true;
  scene.add(deskSpot, deskSpot.target);

  // Warm Credenza Smoked-Glass Dome Lamp (illuminates Smartphone + Espresso + VNTU Prints + Brass Prism)
  const credenzaLamp = new THREE.PointLight(0xffb866, 2.35, 4.4, 2);
  credenzaLamp.position.set(2.4, 1.02, -2.08);
  scene.add(credenzaLamp);

  // Warm Arched Floor Lamp (illuminates FAQ Open Notebook + Boucle Armchair without blowout)
  const loungeLamp = new THREE.PointLight(0xffb45c, 4.1, 6.2, 2);
  loungeLamp.position.set(-2.52, 1.56, 1.6);
  scene.add(loungeLamp);

  // Soft Flickering Amber Candle Micro-Light grazing across FAQ paper grain, glasses & oak table
  const candleLight = new THREE.PointLight(0xffa448, 0.56, 1.35, 2);
  candleLight.position.set(-1.64, 0.52, 1.01);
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
  addHitbox('interview', 1.1, 0.65, 0.65, -0.6, 1.08, -1.72);
  addHitbox('install', 0.68, 0.38, 0.56, 0.25, 0.9, -1.58);
  addHitbox('authors', 1.65, 1.25, 0.58, 1.92, 1.2, -2.14);
  addHitbox('faq', 1.75, 0.95, 1.45, -1.85, 0.55, 1.05);

  // Subtle Zero-Cost 3D Hover Beacon Ring (glides to hovered object, no shader light cost)
  const beaconMat = new THREE.MeshBasicMaterial({
    color: 0xf2b458,
    transparent: true,
    opacity: 0,
    depthTest: false,
    side: THREE.DoubleSide,
  });
  const hoverBeacon = new THREE.Mesh(new THREE.RingGeometry(0.032, 0.044, 28), beaconMat);
  hoverBeacon.renderOrder = 10;
  scene.add(hoverBeacon);

  const intentBeaconAnchors: Record<StudioIntentId, THREE.Vector3> = {
    overview: new THREE.Vector3(0, 1.5, 0),
    interview: new THREE.Vector3(-0.6, 1.44, -1.9),
    install: new THREE.Vector3(0.32, 1.08, -1.56),
    authors: new THREE.Vector3(1.72, 1.06, -1.96),
    faq: new THREE.Vector3(-1.42, 0.54, 1.24),
  };

  // ---------------------------------------------------------------------------
  // 7. LIVE 3D INTERVIEWER AVATAR (Already preloading in parallel!) + SHADER WARMUP
  // ---------------------------------------------------------------------------
  let readyFired = false;
  let bootReadyMs = 0;

  const finalizeReady = () => {
    if (disposed || readyFired) return;
    readyFired = true;
    // Warm up avatar & main scene frame while preloader is still covering viewport (zero shader stall on reveal!)
    if (avatarStudio) {
      avatarStudio.update(0.016, 0, 0, 0);
      avatarStudio.render(renderer);
    }
    if (mobileMode) {
      renderer.render(scene, camera);
    } else {
      composer.render();
    }
    bootReadyMs = Math.round(performance.now() - bootStartMs);
    callbacks.onReady?.();
  };

  avatarPromise.then((handle) => {
    if (disposed) {
      handle.dispose();
      return;
    }
    avatarStudio = handle;
    avatarScreenMat.map = handle.texture;
    avatarScreenMat.emissiveMap = handle.texture;
    avatarScreenMat.color.setHex(0x000000);
    avatarScreenMat.needsUpdate = true;
    handle.playClip(pendingClip);

    if (avatarLoaded) {
      finalizeReady();
    } else {
      onAvatarReadyCallback = finalizeReady;
    }
  });

  // ---------------------------------------------------------------------------
  // 8. RESPONSIVE CAMERA CHOREOGRAPHY (Desktop / Laptop / Mobile Portrait)
  // ---------------------------------------------------------------------------
  const buildCurves = (mobile: boolean) => ({
    pos: new THREE.CatmullRomCurve3(
      STUDIO_INTENTS.map((i) => new THREE.Vector3(...(mobile ? i.mobileCameraPos : i.cameraPos))),
      false,
      'catmullrom',
      0.4
    ),
    target: new THREE.CatmullRomCurve3(
      STUDIO_INTENTS.map(
        (i) => new THREE.Vector3(...(mobile ? i.mobileCameraTarget : i.cameraTarget))
      ),
      false,
      'catmullrom',
      0.4
    ),
  });

  let mobileMode = isCompactViewport();
  let curves = buildCurves(mobileMode);

  let mode: 'scroll' | 'intent' = 'intent';
  let targetScrollProgress = 0;
  let smoothScrollProgress = 0;
  let activeIntentId: StudioIntentId = 'overview';

  const getIntentPose = (intentId: StudioIntentId) => {
    const found = STUDIO_INTENTS.find((it) => it.id === intentId) ?? STUDIO_INTENTS[0];
    return {
      pos: mobileMode ? found.mobileCameraPos : found.cameraPos,
      target: mobileMode ? found.mobileCameraTarget : found.cameraTarget,
      fov: mobileMode ? found.mobileFov : found.fov,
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
    interview: '«Як оновити сутність після AsNoTracking()?»',
    install: '«Інсталятор готовий — запуск за хвилину»',
    authors: '«Привіт від команди ВНТУ ІПЗ ФІТКІ!»',
    faq: '«Працює локально без API-ключів»',
  };

  function setIntentInternal(intentId: StudioIntentId, notify: boolean): void {
    const found = STUDIO_INTENTS.find((it) => it.id === intentId);
    if (!found) return;
    if (activeIntentId !== intentId) {
      activeIntentId = intentId;
      pendingClip = found.avatarClip;
      avatarStudio?.playClip(found.avatarClip);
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
  let lastClientX = 0;
  let lastClientY = 0;
  let pointerOverCanvas = false;
  let pointerDirty = false;
  let hoveredIntent: StudioIntentId | null = null;
  let pointerDownX = 0;
  let pointerDownY = 0;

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

  const onPointerMove = (e: PointerEvent) => {
    lastClientX = e.clientX;
    lastClientY = e.clientY;
    pointerX = (e.clientX / window.innerWidth - 0.5) * 2;
    pointerY = (e.clientY / window.innerHeight - 0.5) * 2;
    pointerOverCanvas = e.target === canvas;

    // Immediately dismiss 3D hover cue whenever cursor enters foreground UI controls/text
    if (!pointerOverCanvas) {
      if (hoveredIntent !== null) {
        hoveredIntent = null;
        canvas.style.cursor = 'default';
        callbacks.onHoverIntentChange?.(null);
      }
      return;
    }

    pointerDirty = true;

    // Direct zero-React-render cursor pill position update
    if (hoveredIntent) {
      callbacks.onHoverPosition?.(lastClientX, lastClientY);
    }
  };

  const onPointerDown = (e: PointerEvent) => {
    pointerDownX = e.clientX;
    pointerDownY = e.clientY;
  };

  const onPointerUp = (e: PointerEvent) => {
    if (Math.hypot(e.clientX - pointerDownX, e.clientY - pointerDownY) > 6) return;
    if (e.target !== canvas) return;
    const hitIntent = pickIntentAt(e.clientX, e.clientY);
    if (hitIntent) {
      focusIntent(hitIntent);
    }
  };

  const onResize = () => {
    const w = window.innerWidth;
    const h = Math.max(1, window.innerHeight);
    const nextMobile = isCompactViewport();
    if (nextMobile !== mobileMode) {
      mobileMode = nextMobile;
      curves = buildCurves(mobileMode);
      const pose = getIntentPose(activeIntentId);
      desiredPos.set(...pose.pos);
      desiredTarget.set(...pose.target);
      desiredFov = pose.fov;
    }
    const nextDpr = Math.min(window.devicePixelRatio, mobileMode ? 1.25 : 1.75);
    renderer.setPixelRatio(nextDpr);
    composer.setPixelRatio(nextDpr);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    renderer.setSize(w, h);
    composer.setSize(w, h);
  };

  let tabHidden = document.hidden;
  const onVisibilityChange = () => {
    tabHidden = document.hidden;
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
  let lastHudTick = -1;
  let lastLaptopTick = -1;
  let lastAvatarOffscreenTick = -1;
  let lastRaycastTick = -1;
  let activeInstallVersion = 'v1.0.0';
  let smoothFps = 60;
  let lastPerfPublish = 0;

  const animate = () => {
    if (tabHidden) return;
    timer.update();
    const rawDt = timer.getDelta();
    const dt = Math.min(rawDt, 0.05);
    const elapsed = timer.getElapsed();
    if (rawDt > 0.0005 && rawDt < 0.25) {
      smoothFps = THREE.MathUtils.lerp(smoothFps, 1 / rawDt, 0.08);
    }

    // Throttled zero-lag proxy hitbox raycast (~30Hz max, only when pointer moved)
    if (!mobileMode && pointerDirty && elapsed - lastRaycastTick > 0.032) {
      pointerDirty = false;
      lastRaycastTick = elapsed;
      const hit = pointerOverCanvas ? pickIntentAt(lastClientX, lastClientY) : null;
      if (hit !== hoveredIntent) {
        hoveredIntent = hit;
        canvas.style.cursor = hit && hit !== activeIntentId ? 'pointer' : 'default';
        callbacks.onHoverIntentChange?.(hit);
      }
      if (hit) {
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
      curves.pos.getPointAt(smoothScrollProgress, tmpPos);
      curves.target.getPointAt(smoothScrollProgress, tmpTarget);

      const segFloat = smoothScrollProgress * (STUDIO_INTENTS.length - 1);
      const i0 = Math.floor(segFloat);
      const i1 = Math.min(STUDIO_INTENTS.length - 1, i0 + 1);
      const frac = segFloat - i0;
      const fov0 = mobileMode ? STUDIO_INTENTS[i0].mobileFov : STUDIO_INTENTS[i0].fov;
      const fov1 = mobileMode ? STUDIO_INTENTS[i1].mobileFov : STUDIO_INTENTS[i1].fov;
      desiredFov = THREE.MathUtils.lerp(fov0, fov1, frac);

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

    // Apply subtle organic parallax offset around settled pose
    const renderPos = tmpPos.copy(currentPos);
    if (!reducedMotion && !mobileMode) {
      const parallaxScale = activeIntentId === 'overview' ? 0.14 : 0.042;
      renderPos.x += pointerX * parallaxScale;
      renderPos.y += -pointerY * parallaxScale * 0.55;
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

    // 3D Animated FAQ Notebook Page Turning Physics
    if (flipState.active) {
      flipState.progress = Math.min(1, flipState.progress + dt / (reducedMotion ? 0.05 : 0.62));
      const eased = smootherstep(flipState.progress);
      const sheetT = flipState.dir === 1 ? eased : 1 - eased;
      deformTurningSheet(turnFrontGeo, bookHalfW, sheetT, 0);
      deformTurningSheet(turnBackGeo, bookHalfW, sheetT, -0.0006);

      if (flipState.progress >= 1) {
        currentFaqSpread = flipState.to;
        leftPageMat.map = bookBank.leftTextures[currentFaqSpread];
        leftPageMat.needsUpdate = true;
        rightPageMat.map = bookBank.rightTextures[currentFaqSpread];
        rightPageMat.needsUpdate = true;
        turningSheetGroup.visible = false;
        flipState.active = false;

        // If user clicked a further page (e.g. 1 -> 4), seamlessly chain the next page turn!
        if (queuedFaqSpread !== currentFaqSpread) {
          startNextFlip(queuedFaqSpread);
        }
      }
    }

    // Subtle living apartment ambience
    if (!reducedMotion) {
      steamPuffs.forEach((puff) => {
        const cycle = (elapsed * 0.36 + (puff.userData.phase as number)) % 1;
        puff.position.set(
          Math.sin(elapsed * 1.4 + (puff.userData.phase as number) * 6) * 0.015,
          0.085 + cycle * 0.18,
          Math.cos(elapsed * 1.1 + (puff.userData.phase as number) * 5) * 0.01
        );
        const sz = 0.04 + cycle * 0.075;
        puff.scale.set(sz, sz * 1.2, 1);
        (puff.material as THREE.SpriteMaterial).opacity = Math.sin(cycle * Math.PI) * 0.14;
      });

      dustMotes.rotation.y = elapsed * 0.014;

      // Gentle organic candle flicker on the FAQ coffee table
      const flicker =
        1 + Math.sin(elapsed * 7.3) * 0.06 + Math.sin(elapsed * 13.7) * 0.04;
      candleLight.intensity = 0.42 * flicker;
      candleFlame.scale.set(0.96 + flicker * 0.04, 0.9 + flicker * 0.12, 0.96 + flicker * 0.04);
      candleHalo.scale.setScalar(0.056 * flicker);
    }

    // Subtle zero-cost 3D hover beacon ring (snaps cleanly to new anchor while faded out!)
    const showBeacon = hoveredIntent !== null && hoveredIntent !== activeIntentId;
    const prevBeaconOpacity = beaconMat.opacity;
    beaconMat.opacity = THREE.MathUtils.lerp(beaconMat.opacity, showBeacon ? 0.8 : 0, 1 - Math.exp(-12 * dt));
    if (hoveredIntent && beaconMat.opacity > 0.02) {
      if (prevBeaconOpacity < 0.04) {
        hoverBeacon.position.copy(intentBeaconAnchors[hoveredIntent]);
      } else {
        hoverBeacon.position.lerp(intentBeaconAnchors[hoveredIntent], 1 - Math.exp(-14 * dt));
      }
      hoverBeacon.lookAt(camera.position);
      const pulse = 1 + Math.sin(elapsed * 5) * 0.12;
      hoverBeacon.scale.setScalar(pulse);
    }

    // Pause dynamic 2D canvas GPU uploads during camera sweeps so transitions stay silky smooth!
    const cameraInFlight =
      arcTransition.active ||
      (mode === 'scroll' && Math.abs(targetScrollProgress - smoothScrollProgress) > 0.008);
    const monitorVisible = activeIntentId === 'overview' || activeIntentId === 'interview';
    if (!cameraInFlight && monitorVisible && elapsed - lastHudTick > 0.16) {
      monitorHud.update(elapsed, hudLines[activeIntentId]);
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

    // Render live 3D interviewer bust at full rate when visible, throttled when off-screen
    if (avatarStudio) {
      if (monitorVisible || elapsed - lastAvatarOffscreenTick > 0.35) {
        avatarStudio.update(dt, elapsed, pointerX, pointerY);
        avatarStudio.render(renderer);
        lastAvatarOffscreenTick = elapsed;
      }
    }

    if (mobileMode) {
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

  const syncInitMs = Math.round(performance.now() - bootStartMs);
  renderer.setAnimationLoop(animate);

  return {
    focusIntent,
    setScrollProgress,
    setFaqPage(pageIndex: number) {
      startNextFlip(pageIndex);
    },
    setInstallVersion(versionTag: string) {
      activeInstallVersion = versionTag;
      laptopInstaller.update(timer.getElapsed(), activeInstallVersion);
    },
    dispose() {
      disposed = true;
      renderer.setAnimationLoop(null);
      timer.dispose();
      window.removeEventListener('pointermove', onPointerMove);
      window.removeEventListener('pointerdown', onPointerDown);
      window.removeEventListener('pointerup', onPointerUp);
      window.removeEventListener('resize', onResize);
      document.removeEventListener('visibilitychange', onVisibilityChange);

      avatarStudio?.dispose();
      bookBank.dispose();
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
