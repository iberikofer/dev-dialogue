import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { MeshoptDecoder } from 'three/addons/libs/meshopt_decoder.module.js';
import { AVATAR_TILE_RECT } from './textures';

export interface AvatarStudioHandle {
  texture: THREE.Texture;
  playClip: (clipName: string) => void;
  update: (dt: number, elapsed: number, pointerX: number, pointerY: number) => void;
  render: (renderer: THREE.WebGLRenderer) => void;
  dispose: () => void;
}

function createStudioBackdropTexture(): THREE.CanvasTexture {
  const c = document.createElement('canvas');
  c.width = 512;
  c.height = 512;
  const ctx = c.getContext('2d')!;

  const base = ctx.createLinearGradient(0, 0, 512, 512);
  base.addColorStop(0, '#0c1220');
  base.addColorStop(0.5, '#131d31');
  base.addColorStop(1, '#0b101b');
  ctx.fillStyle = base;
  ctx.fillRect(0, 0, 512, 512);

  // Soft cinematic portrait studio bokeh behind Vladyslav
  const glowA = ctx.createRadialGradient(355, 160, 12, 355, 160, 210);
  glowA.addColorStop(0, 'rgba(96, 165, 250, 0.24)');
  glowA.addColorStop(1, 'rgba(0, 0, 0, 0)');
  ctx.fillStyle = glowA;
  ctx.fillRect(0, 0, 512, 512);

  const glowB = ctx.createRadialGradient(135, 340, 12, 135, 340, 190);
  glowB.addColorStop(0, 'rgba(242, 180, 88, 0.18)');
  glowB.addColorStop(1, 'rgba(0, 0, 0, 0)');
  ctx.fillStyle = glowB;
  ctx.fillRect(0, 0, 512, 512);

  const tex = new THREE.CanvasTexture(c);
  tex.colorSpace = THREE.SRGBColorSpace;
  return tex;
}

export async function createAvatarStudio(
  sharedEnv: THREE.Texture | null,
  onProgress?: (pct: number) => void,
  onLoaded?: () => void,
  compact = false
): Promise<AvatarStudioHandle> {
  const avatarScene = new THREE.Scene();
  avatarScene.background = new THREE.Color(0x0b101b);
  if (sharedEnv) {
    avatarScene.environment = sharedEnv;
    avatarScene.environmentIntensity = 0.2;
  }

  // Portrait camera matching exact Zoom-style video tile aspect (896 / 756 ≈ 1.185)
  const avatarCamera = new THREE.PerspectiveCamera(26, AVATAR_TILE_RECT.aspect, 0.1, 40);
  avatarCamera.position.set(0, 0.78, 8.2);
  avatarCamera.lookAt(0, 0.72, 0);

  // Offscreen linear HDR render target (lighter on mobile, 2x MSAA on desktop)
  const renderTarget = new THREE.WebGLRenderTarget(
    compact ? 512 : 768,
    compact ? 432 : 648,
    {
      type: THREE.HalfFloatType,
      samples: compact ? 0 : 2,
      minFilter: THREE.LinearFilter,
      magFilter: THREE.LinearFilter,
    }
  );

  // Soft bokeh studio wall behind interviewer
  const backdropTex = createStudioBackdropTexture();
  const backdrop = new THREE.Mesh(
    new THREE.PlaneGeometry(14, 14),
    new THREE.MeshBasicMaterial({ map: backdropTex })
  );
  backdrop.position.set(0, 0.6, -4.5);
  avatarScene.add(backdrop);

  // Sculpted natural portrait lighting (warm skin tones, crisp eye catchlights, zero blowout)
  const hemi = new THREE.HemisphereLight(0xdbeafe, 0x161c2c, 0.28);
  avatarScene.add(hemi);

  const keyLight = new THREE.DirectionalLight(0xffe6cc, 0.94);
  keyLight.position.set(2.8, 3.0, 4.4);
  avatarScene.add(keyLight);

  const fillLight = new THREE.DirectionalLight(0x9ec4ff, 0.3);
  fillLight.position.set(-3.4, 1.2, 3.4);
  avatarScene.add(fillLight);

  const rimLight = new THREE.DirectionalLight(0x7cc4ff, 0.62);
  rimLight.position.set(-2.6, 2.5, -2.5);
  avatarScene.add(rimLight);

  const warmRim = new THREE.DirectionalLight(0xffb86c, 0.32);
  warmRim.position.set(3.0, 1.6, -2.0);
  avatarScene.add(warmRim);

  let mixer: THREE.AnimationMixer | null = null;
  let avatarRoot: THREE.Object3D | null = null;
  const actions: Record<string, THREE.AnimationAction> = {};
  let activeAction: THREE.AnimationAction | null = null;
  let desiredClip = 'Idle_Realistic';
  let disposed = false;

  const playClip = (clipName: string) => {
    desiredClip = clipName;
    if (!mixer) return;
    const next = actions[clipName] || actions['Idle_Realistic'] || actions['Idle'];
    if (!next || next === activeAction) return;

    next.reset();
    next.setEffectiveTimeScale(1);
    next.setEffectiveWeight(1);
    next.play();

    if (activeAction) {
      activeAction.crossFadeTo(next, 0.55, false);
    }
    activeAction = next;
  };

  const loader = new GLTFLoader();
  loader.setMeshoptDecoder(MeshoptDecoder);

  loader.load(
    '/models/interviewer.glb',
    (gltf) => {
      if (disposed) return;

      const model = gltf.scene;
      avatarRoot = new THREE.Group();
      avatarRoot.add(model);

      // Hide novelty accessories & refine skin/eye/brow PBR realism
      model.traverse((obj) => {
        if (obj.name && obj.name.startsWith('Acc_')) {
          obj.visible = false;
        }
        if (obj instanceof THREE.Mesh) {
          const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
          mats.forEach((m) => {
            if (!(m instanceof THREE.MeshStandardMaterial)) return;
            if (m.name === 'basemeshmaterial' || m.name === 'basemeshmaterial_F') {
              m.roughness = 0.92;
              m.metalness = 0.0;
              m.needsUpdate = true;
            } else if (m.name === 'Mat_Eyebrow') {
              m.color.setHex(0x281b12);
              m.roughness = 0.84;
            } else if (m.name === 'Mat_Iris') {
              m.roughness = 0.08;
            } else if (m.name === 'Mat_Sclera') {
              m.roughness = 0.14;
            }
          });
        }
      });

      // Measure bust and crop cleanly from mid-collarbone up so the bottom seam is NEVER visible
      const box = new THREE.Box3();
      model.traverse((o) => {
        if (o instanceof THREE.Mesh && o.name && o.name.startsWith('Basemesh')) {
          box.expandByObject(o);
        }
      });
      if (box.isEmpty()) box.setFromObject(model);
      const size = new THREE.Vector3();
      const center = new THREE.Vector3();
      box.getSize(size);
      box.getCenter(center);

      model.position.set(-center.x, -center.y, -center.z);
      avatarScene.add(avatarRoot);

      // Crop strictly from upper-chest/collarbone (box.min.y + 38% height) to crisp headroom above crown
      const localBottom = -size.y * 0.5 + size.y * 0.36;
      const localTop = size.y * 0.5 + size.y * 0.1;
      const visibleHeight = localTop - localBottom;
      const targetY = (localBottom + localTop) * 0.5;
      const dist =
        (visibleHeight * 0.5) / Math.tan(THREE.MathUtils.degToRad(avatarCamera.fov * 0.5));

      avatarCamera.position.set(0, targetY + 0.04, dist);
      avatarCamera.lookAt(0, targetY, 0);

      mixer = new THREE.AnimationMixer(model);
      gltf.animations.forEach((clip) => {
        actions[clip.name] = mixer!.clipAction(clip);
      });

      playClip(desiredClip);
      onProgress?.(100);
      onLoaded?.();
    },
    (evt) => {
      if (evt.total > 0) {
        onProgress?.(Math.min(95, Math.round((evt.loaded / evt.total) * 95)));
      }
    },
    (err) => {
      console.warn('Could not load interviewer.glb:', err);
      onProgress?.(100);
      onLoaded?.();
    }
  );

  let smoothYaw = 0;
  let smoothPitch = 0;

  return {
    texture: renderTarget.texture,
    playClip,
    update(dt: number, elapsed: number, pointerX: number, pointerY: number) {
      if (mixer) {
        mixer.update(dt);
      }
      if (avatarRoot) {
        const targetYaw = pointerX * 0.14 + Math.sin(elapsed * 0.55) * 0.04;
        const targetPitch = pointerY * 0.07 + Math.cos(elapsed * 0.42) * 0.02;
        const k = 1 - Math.exp(-4.5 * dt);
        smoothYaw = THREE.MathUtils.lerp(smoothYaw, targetYaw, k);
        smoothPitch = THREE.MathUtils.lerp(smoothPitch, targetPitch, k);
        avatarRoot.rotation.y = smoothYaw;
        avatarRoot.rotation.x = smoothPitch;
      }
    },
    render(renderer: THREE.WebGLRenderer) {
      const prevTarget = renderer.getRenderTarget();
      const prevToneMapping = renderer.toneMapping;
      renderer.toneMapping = THREE.NoToneMapping;
      renderer.setRenderTarget(renderTarget);
      renderer.clear();
      renderer.render(avatarScene, avatarCamera);
      renderer.setRenderTarget(prevTarget);
      renderer.toneMapping = prevToneMapping;
    },
    dispose() {
      disposed = true;
      renderTarget.dispose();
      backdropTex.dispose();
      avatarScene.traverse((obj) => {
        if (obj instanceof THREE.Mesh) {
          obj.geometry.dispose();
          const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
          mats.forEach((m) => m.dispose());
        }
      });
    },
  };
}
