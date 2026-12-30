/**
 * Wireless HE Studio — 3B Macropad Görünümü (Model3D.swift karşılığı)
 * Three.js ile GLB model yükleme, yörünge kamera kontrolü, malzeme ayarları,
 * tuş basılma derinliği animasyonu, LED önizleme, katman göstergesi,
 * raycast tuş tıklama ve PCB gizleme / patlatılmış görünüm desteği.
 */

import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { DRACOLoader } from 'three/addons/loaders/DRACOLoader.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';

export const KEY_COUNT = 12;
export const LAYER_COUNT = 4;
export const KEY_TRAVEL_MAX = 0.0032;
export const LAYER_PRESS_TRAVEL = 0.002;
const LAYER_TINT_BASE = srgbColorConst(0.45);      // katman kapağının normal rengi
const LAYER_TINT_PRESSED = srgbColorConst(0.86);   // tam basılıyken (hafif beyaz)
function srgbColorConst(v, g = v, b = v) { return new THREE.Color().setRGB(v, g, b, THREE.SRGBColorSpace); }
const KEY_TINT_BASE = srgbColorConst(0.80);                 // tuş kapağı normal rengi
const KEY_TINT_PRESSED = srgbColorConst(0.70, 0.95, 0.78);  // tam basılı: hafif yeşil
const KNOB_TINT_BASE = srgbColorConst(0.08);                // metalik siyah düğme
const KNOB_TINT_PRESSED = srgbColorConst(0.42);             // basılıyken açılır
const KNOB_PRESS_TRAVEL = 0.0015;
function tintMaterials(list, a, b, t) {   // doğrusal renk uzayında a -> b arası
  for (const m of list) m.color.setRGB(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t);
}

export const CAMERA_LIMITS = Object.freeze({
  elevationMin: 0.36,
  elevationMax: 1.48,
  distanceMin: 0.14,
  distanceMax: 0.48,
});

export const DEFAULT_CAMERA_STATE = Object.freeze({
  azimuth: -0.92,
  elevation: 0.70,
  distance: 0.255,
});

// v2 kasa merkezi: USDZ Z-up (0.012, 0.002, 0.004) -> Three.js Y-up (x, z, -y)
export const CAMERA_FOCUS = Object.freeze({ x: 0.012, y: 0.004, z: -0.002 });

const EXPLODED_KEY_OFFSETS = [0, 0.035, 0.075, 0.095, 0.120];
const EXPLODED_PARTS_OFFSETS = [0, 0, 0.035, 0.055, 0.080];
const EXPLODED_PLATE_OFFSETS = [0, 0, 0, 0.020, 0.048];
const EXPLODED_FOAM_OFFSETS = [0, 0, 0, 0.010, 0.038];   // plaka–PCB köpüğü
const EXPLODED_BOARD_OFFSETS = [0, 0, 0, 0, 0.028];      // 5. aşama: PCB (+ USB-C, katman switch'i) kalkar, alt köpük görünür
const EXPLODED_MAX_STAGE = EXPLODED_KEY_OFFSETS.length - 1;

const DRACO_DECODER_PATH = 'https://cdn.jsdelivr.net/npm/three@0.160.0/examples/jsm/libs/draco/gltf/';
const DEFAULT_MODEL_URL = new URL('../assets/macropad.glb', import.meta.url).href;

// v2 (rev3 kasa): tuş aralığı 19,1 mm, dış kapak kenarı ile pencere duvarı arası 0,8 mm.
const LED_PITCH_X = 0.0191;
const LED_PITCH_Z = 0.0191;
const LED_EDGE_PAD = 0.0004;
const LED_PLANE_Y = 0.01430; // kapak altı 14,8 mm, plaka üstü 9,8 mm arası

// Katman LED yarıkları (3,6 × 1,0 mm). Konum modeldeki LAYER_LED_0..3 boş nesnelerinden
// okunur; bulunamazsa bu yedek değerler (v2 kasa ölçüsü) kullanılır.
const LAYER_LED_W = 0.0036;
const LAYER_LED_H = 0.0010;
const LAYER_LED_X = -0.00677;
const LAYER_LED_Y = 0.01605;
const LAYER_LED_START_USD_Y = 0.04809;
const LAYER_LED_STEP_USD_Y = 0.00457;

export function clamp(value, min, max) {
  return Math.min(max, Math.max(min, value));
}

export function clampCameraState(state) {
  return {
    azimuth: Number.isFinite(state.azimuth) ? state.azimuth : DEFAULT_CAMERA_STATE.azimuth,
    elevation: clamp(
      Number.isFinite(state.elevation) ? state.elevation : DEFAULT_CAMERA_STATE.elevation,
      CAMERA_LIMITS.elevationMin,
      CAMERA_LIMITS.elevationMax
    ),
    distance: clamp(
      Number.isFinite(state.distance) ? state.distance : DEFAULT_CAMERA_STATE.distance,
      CAMERA_LIMITS.distanceMin,
      CAMERA_LIMITS.distanceMax
    ),
  };
}

/**
 * Model3D.swift'teki küresel kamera hesabını Three.js Y-yukarı koordinatına çevirir.
 */
export function computeCameraPosition(state, focus = CAMERA_FOCUS) {
  const { azimuth, elevation, distance } = clampCameraState(state);
  const horizontal = distance * Math.cos(elevation);
  return {
    x: focus.x + horizontal * Math.cos(azimuth),
    y: focus.y + distance * Math.sin(elevation),
    z: focus.z - horizontal * Math.sin(azimuth),
  };
}

/**
 * Verilen LED renk girişini { r, g, b, opacity } (0..1 sRGB + opaklık) biçimine ayrıştırır.
 */
export function parseLedColor(input) {
  if (input == null || input === false || input === '' || input === 'off' || input === 'transparent') {
    return { r: 0, g: 0, b: 0, opacity: 0 };
  }

  if (typeof input === 'object' && !Array.isArray(input)) {
    const scale = (input.r > 1 || input.g > 1 || input.b > 1) ? 255 : 1;
    const r = clamp((Number(input.r) || 0) / scale, 0, 1);
    const g = clamp((Number(input.g) || 0) / scale, 0, 1);
    const b = clamp((Number(input.b) || 0) / scale, 0, 1);
    const a = input.a == null ? 1 : clamp(Number(input.a), 0, 1);
    if (a <= 0 || (r === 0 && g === 0 && b === 0)) {
      return { r: 0, g: 0, b: 0, opacity: 0 };
    }
    return { r, g, b, opacity: a };
  }

  if (Array.isArray(input) && input.length >= 3) {
    const scale = (input[0] > 1 || input[1] > 1 || input[2] > 1) ? 255 : 1;
    const r = clamp((Number(input[0]) || 0) / scale, 0, 1);
    const g = clamp((Number(input[1]) || 0) / scale, 0, 1);
    const b = clamp((Number(input[2]) || 0) / scale, 0, 1);
    const a = input[3] == null ? 1 : clamp(Number(input[3]), 0, 1);
    if (a <= 0 || (r === 0 && g === 0 && b === 0)) {
      return { r: 0, g: 0, b: 0, opacity: 0 };
    }
    return { r, g, b, opacity: a };
  }

  const str = String(input).trim();
  if (!str || str === 'none') {
    return { r: 0, g: 0, b: 0, opacity: 0 };
  }

  const hexMatch = /^#([0-9a-f]{3,4}|[0-9a-f]{6}|[0-9a-f]{8})$/i.exec(str);
  if (hexMatch) {
    let hex = hexMatch[1];
    if (hex.length === 3 || hex.length === 4) {
      hex = [...hex].map((ch) => ch + ch).join('');
    }
    const r = parseInt(hex.slice(0, 2), 16) / 255;
    const g = parseInt(hex.slice(2, 4), 16) / 255;
    const b = parseInt(hex.slice(4, 6), 16) / 255;
    const a = hex.length === 8 ? parseInt(hex.slice(6, 8), 16) / 255 : 1;
    if (a <= 0 || (r === 0 && g === 0 && b === 0)) {
      return { r: 0, g: 0, b: 0, opacity: 0 };
    }
    return { r, g, b, opacity: a };
  }

  const rgbMatch = /^rgba?\(\s*([0-9.]+%?)\s*[,\s]\s*([0-9.]+%?)\s*[,\s]\s*([0-9.]+%?)(?:\s*[,/]\s*([0-9.]+%?))?\s*\)$/i.exec(str);
  if (rgbMatch) {
    const parseChannel = (token) => token.endsWith('%')
      ? clamp(parseFloat(token) / 100, 0, 1)
      : clamp(parseFloat(token) / 255, 0, 1);
    const parseAlpha = (token) => {
      if (!token) return 1;
      return token.endsWith('%') ? clamp(parseFloat(token) / 100, 0, 1) : clamp(parseFloat(token), 0, 1);
    };
    const r = parseChannel(rgbMatch[1]);
    const g = parseChannel(rgbMatch[2]);
    const b = parseChannel(rgbMatch[3]);
    const a = parseAlpha(rgbMatch[4]);
    if (a <= 0 || (r === 0 && g === 0 && b === 0)) {
      return { r: 0, g: 0, b: 0, opacity: 0 };
    }
    return { r, g, b, opacity: a };
  }

  // hsl(...) / hsla(...) veya isimli CSS renkleri için THREE.Color fallback
  const color = new THREE.Color();
  try {
    color.setStyle(str, THREE.SRGBColorSpace);
    const out = { r: 0, g: 0, b: 0 };
    color.getRGB(out, THREE.SRGBColorSpace);
    if (out.r === 0 && out.g === 0 && out.b === 0) {
      return { r: 0, g: 0, b: 0, opacity: 0 };
    }
    return { r: out.r, g: out.g, b: out.b, opacity: 1 };
  } catch {
    return { r: 0, g: 0, b: 0, opacity: 0 };
  }
}

/**
 * Tuş konumlarına göre kenardan kenara oturan LED yüzey boyutlarını ve kaymalarını hesaplar.
 */
export function computeLedPanelLayout(positions) {
  const valid = positions.filter(Boolean);
  if (valid.length === 0) return [];
  const xs = valid.map((p) => p.x);
  const zs = valid.map((p) => p.z);
  const minX = Math.min(...xs);
  const maxX = Math.max(...xs);
  const minZ = Math.min(...zs);
  const maxZ = Math.max(...zs);

  return positions.map((p) => {
    if (!p) return null;
    const left = Math.abs(p.x - minX) < 0.001 ? LED_EDGE_PAD : 0;
    const right = Math.abs(p.x - maxX) < 0.001 ? LED_EDGE_PAD : 0;
    const back = Math.abs(p.z - minZ) < 0.001 ? LED_EDGE_PAD : 0;
    const front = Math.abs(p.z - maxZ) < 0.001 ? LED_EDGE_PAD : 0;
    return {
      width: LED_PITCH_X + left + right,
      height: LED_PITCH_Z + front + back,
      groupX: p.x,
      groupY: LED_PLANE_Y,
      groupZ: p.z,
      offsetX: (right - left) / 2,
      offsetZ: (front - back) / 2,
    };
  });
}

function srgbColor(r, g, b) {
  return new THREE.Color().setRGB(r, g, b, THREE.SRGBColorSpace);
}

function materialNameMatches(mat, prefix) {
  return mat?.name === prefix || Boolean(mat?.name?.startsWith(`${prefix}.`));
}

function findObjectByNames(root, names) {
  for (const name of names) {
    const found = root.getObjectByName(name);
    if (found) return found;
  }
  return null;
}

function parseKeyIndex(name) {
  if (!name || !name.startsWith('HE_KEY_')) return null;
  const idx = Number.parseInt(name.slice(7), 10);
  return Number.isInteger(idx) && idx >= 0 && idx < KEY_COUNT ? idx : null;
}

function createRoundedRectGeometry(width, height, radius) {
  const w = width / 2;
  const h = height / 2;
  const r = Math.min(radius, w, h);
  const shape = new THREE.Shape();
  shape.moveTo(-w + r, -h);
  shape.lineTo(w - r, -h);
  shape.quadraticCurveTo(w, -h, w, -h + r);
  shape.lineTo(w, h - r);
  shape.quadraticCurveTo(w, h, w - r, h);
  shape.lineTo(-w + r, h);
  shape.quadraticCurveTo(-w, h, -w, h - r);
  shape.lineTo(-w, -h + r);
  shape.quadraticCurveTo(-w, -h, -w + r, -h);
  return new THREE.ShapeGeometry(shape, 4);
}

function cloneMaterialsOnSubtree(node, configure) {
  const list = [];
  node.traverse((child) => {
    if (!child.isMesh || !child.material) return;
    if (Array.isArray(child.material)) {
      child.material = child.material.map((m) => {
        const cloned = m.clone();
        configure?.(cloned, m);
        list.push(cloned);
        return cloned;
      });
    } else {
      const orig = child.material;
      const cloned = orig.clone();
      configure?.(cloned, orig);
      child.material = cloned;
      list.push(cloned);
    }
  });
  return list;
}

/**
 * GLB yüklenemezse kullanılacak gerçek tuş aralıklı prosedürel yer tutucu model.
 */
function buildProceduralFallbackModel() {
  const root = new THREE.Group();
  root.name = 'ProceduralMacropad';

  const caseBottom = new THREE.Mesh(
    new THREE.BoxGeometry(0.0855, 0.0109, 0.1096),
    new THREE.MeshStandardMaterial({ name: 'Electronic_matte_plastic', color: srgbColor(0.075, 0.075, 0.075), roughness: 0.68 })
  );
  caseBottom.name = 'Case_Bottom';
  caseBottom.position.set(0.00845, -0.00165, -0.0006);
  root.add(caseBottom);

  const caseTop = new THREE.Mesh(
    new THREE.BoxGeometry(0.0855, 0.0112, 0.1096),
    new THREE.MeshStandardMaterial({ name: 'Electronic_matte_plastic', color: srgbColor(0.075, 0.075, 0.075), roughness: 0.68 })
  );
  caseTop.name = 'Case_Top';
  caseTop.position.set(0.00845, 0.0091, -0.0006);
  root.add(caseTop);

  const plate = new THREE.Mesh(
    new THREE.BoxGeometry(0.058, 0.0015, 0.0768),
    new THREE.MeshStandardMaterial({ name: 'Brushed_Aluminum_3', color: srgbColor(0.48, 0.48, 0.48), metalness: 0.85, roughness: 0.36 })
  );
  plate.name = 'Switch_Plate';
  plate.position.set(-0.001, 0.008, 0.011);
  root.add(plate);

  const board = new THREE.Group();
  board.name = 'Node_0';
  const pcbMesh = new THREE.Mesh(
    new THREE.BoxGeometry(0.078, 0.0016, 0.102),
    new THREE.MeshStandardMaterial({ color: srgbColor(0.05, 0.14, 0.10), roughness: 0.65 })
  );
  pcbMesh.position.set(0.00845, 0.0016, -0.0006);
  board.add(pcbMesh);

  const j2 = new THREE.Mesh(
    new THREE.BoxGeometry(0.009, 0.0032, 0.0075),
    new THREE.MeshStandardMaterial({ name: 'mat_21', color: srgbColor(0.68, 0.68, 0.68), metalness: 0.85, roughness: 0.32 })
  );
  j2.name = 'J2';
  j2.position.set(-0.0028, 0.0005, -0.052);
  board.add(j2);

  const switches = new THREE.Group();
  switches.name = 'MX12';
  board.add(switches);
  root.add(board);

  const keyGroup = new THREE.Group();
  keyGroup.name = 'Node0';
  const keyGeo = new THREE.BoxGeometry(0.0172, 0.0078, 0.0172);
  const swGeo = new THREE.BoxGeometry(0.0138, 0.006, 0.0138);
  const swMat = new THREE.MeshStandardMaterial({ name: 'Material_002', color: srgbColor(0.62, 0.018, 0.035), roughness: 0.28 });

  for (let i = 0; i < KEY_COUNT; i += 1) {
    const col = Math.floor(i / 4);
    const row = i % 4;
    const x = -0.02064 + col * 0.019349;
    const z = -0.01826 + row * 0.019162;

    const key = new THREE.Mesh(
      keyGeo,
      new THREE.MeshStandardMaterial({ name: 'mat0', color: srgbColor(0.80, 0.80, 0.80), roughness: 0.62 })
    );
    key.name = `HE_KEY_${String(i).padStart(2, '0')}`;
    key.position.set(x, 0.02112, z);
    keyGroup.add(key);

    const sw = new THREE.Mesh(swGeo, swMat);
    sw.position.set(x, 0.0135, z);
    switches.add(sw);
  }

  const layerKey = new THREE.Mesh(
    new THREE.BoxGeometry(0.0155, 0.0072, 0.0155),
    new THREE.MeshStandardMaterial({ name: 'Material_007', color: srgbColor(0.12, 0.12, 0.12), roughness: 0.65 })
  );
  layerKey.name = 'Node1_001';
  layerKey.position.set(-0.0199, 0.01941, -0.04041);
  keyGroup.add(layerKey);
  root.add(keyGroup);

  const knob = new THREE.Mesh(
    new THREE.CylinderGeometry(0.01, 0.01, 0.0073, 32),
    new THREE.MeshStandardMaterial({ name: 'Brushed_Aluminum', color: srgbColor(0.48, 0.48, 0.48), metalness: 0.7, roughness: 0.38 })
  );
  knob.name = 'Cylinder';
  knob.position.set(0.03666, 0.01552, -0.038);
  root.add(knob);

  return root;
}

function disposeObjectTree(root) {
  const geometries = new Set();
  const materials = new Set();
  const textures = new Set();

  root.traverse((obj) => {
    if (obj.geometry) geometries.add(obj.geometry);
    if (obj.material) {
      const mats = Array.isArray(obj.material) ? obj.material : [obj.material];
      for (const m of mats) {
        materials.add(m);
        for (const val of Object.values(m)) {
          if (val && val.isTexture) textures.add(val);
        }
      }
    }
  });

  for (const g of geometries) g.dispose();
  for (const t of textures) t.dispose();
  for (const m of materials) m.dispose();
}

/**
 * Verilen DOM kapsayıcısına 3B macropad sahnesi kurar.
 * @param {HTMLElement} el
 * @param {object} [options]
 * @param {(index: number) => void} [options.onKeyClick]
 * @param {() => void} [options.onLayerClick]
 * @param {number} [options.explodedStage]
 * @param {boolean} [options.showPcb]
 * @param {string} [options.modelUrl]
 */
export function createModelView(el, options = {}) {
  if (!el) {
    throw new Error('createModelView: hedef DOM elemanı gerekli.');
  }

  let onKeyClick = typeof options.onKeyClick === 'function' ? options.onKeyClick : null;
  let onLayerClick = typeof options.onLayerClick === 'function' ? options.onLayerClick : null;

  const scene = new THREE.Scene();
  scene.background = srgbColor(0.045, 0.065, 0.065);

  const width = Math.max(1, el.clientWidth || 400);
  const height = Math.max(1, el.clientHeight || 310);

  const camera = new THREE.PerspectiveCamera(30, width / height, 0.001, 30);
  camera.up.set(0, 1, 0);

  const renderer = new THREE.WebGLRenderer({
    antialias: true,
    alpha: false,
    powerPreference: 'high-performance',
  });
  renderer.setPixelRatio(Math.min(typeof window !== 'undefined' ? (window.devicePixelRatio || 1) : 1, 2));
  renderer.setSize(width, height, false);
  renderer.outputColorSpace = THREE.SRGBColorSpace;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.08;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;

  const canvas = renderer.domElement;
  canvas.style.width = '100%';
  canvas.style.height = '100%';
  canvas.style.display = 'block';
  canvas.style.touchAction = 'none';
  canvas.style.cursor = 'grab';
  el.replaceChildren(canvas);

  const loadingBadge = document.createElement('div');
  loadingBadge.textContent = '3B model yükleniyor…';
  loadingBadge.style.cssText = [
    'position:absolute',
    'left:12px',
    'bottom:12px',
    'padding:5px 10px',
    'border-radius:8px',
    'font-size:12px',
    'line-height:1.2',
    'color:rgba(235,245,242,0.88)',
    'background:rgba(12,18,18,0.72)',
    'border:1px solid rgba(255,255,255,0.12)',
    'pointer-events:none',
    'backdrop-filter:blur(6px)',
  ].join(';');
  if (typeof getComputedStyle === 'function' && getComputedStyle(el).position === 'static') {
    el.style.position = 'relative';
  }
  el.appendChild(loadingBadge);

  // Metalik yüzey yansımaları için stüdyo ortam haritası
  const pmremGenerator = new THREE.PMREMGenerator(renderer);
  const roomEnv = new RoomEnvironment();
  const envRT = pmremGenerator.fromScene(roomEnv, 0.04);
  scene.environment = envRT.texture;
  roomEnv.dispose();
  pmremGenerator.dispose();

  // Zemin (Model3D.swift: 20x20, (0.008, 0, -0.008) USDZ -> (0.008, -0.008, 0) Three.js)
  const floorMat = new THREE.MeshStandardMaterial({
    color: srgbColor(0.11, 0.14, 0.14),
    roughness: 0.9,
    metalness: 0.0,
    envMapIntensity: 0.15,
  });
  const floor = new THREE.Mesh(new THREE.PlaneGeometry(20, 20), floorMat);
  floor.rotation.x = -Math.PI / 2;
  floor.position.set(0.008, -0.008, 0);
  floor.receiveShadow = true;
  scene.add(floor);

  // Işıklandırma (Model3D.swift: ambient 400, key directional 800 + shadow, cool fill 220)
  const ambientLight = new THREE.AmbientLight(0xffffff, 0.65);
  scene.add(ambientLight);

  const hemiLight = new THREE.HemisphereLight(0xdff2f5, 0x161d1d, 0.35);
  scene.add(hemiLight);

  const keyLight = new THREE.DirectionalLight(0xffffff, 1.85);
  keyLight.position.set(0.14, 0.24, 0.18);
  keyLight.target.position.set(CAMERA_FOCUS.x, CAMERA_FOCUS.y, CAMERA_FOCUS.z);
  keyLight.castShadow = true;
  keyLight.shadow.mapSize.set(2048, 2048);
  keyLight.shadow.camera.left = -0.11;
  keyLight.shadow.camera.right = 0.11;
  keyLight.shadow.camera.top = 0.11;
  keyLight.shadow.camera.bottom = -0.11;
  keyLight.shadow.camera.near = 0.05;
  keyLight.shadow.camera.far = 0.9;
  keyLight.shadow.bias = -0.0005;
  keyLight.shadow.normalBias = 0.001;
  keyLight.shadow.radius = 4;
  scene.add(keyLight);
  scene.add(keyLight.target);

  const fillLight = new THREE.DirectionalLight(srgbColor(0.80, 0.90, 1.0), 0.65);
  fillLight.position.set(-0.22, 0.18, -0.16);
  fillLight.target.position.set(CAMERA_FOCUS.x, CAMERA_FOCUS.y, CAMERA_FOCUS.z);
  scene.add(fillLight);
  scene.add(fillLight.target);

  // Durum değişkenleri
  let cameraState = { ...DEFAULT_CAMERA_STATE };
  let disposed = false;
  let modelLoaded = false;
  let needsRender = true;
  let rafId = 0;
  let lastFrameTime = typeof performance !== 'undefined' ? performance.now() : Date.now();

  const targetDepths = new Float32Array(KEY_COUNT);
  const currentDepths = new Float32Array(KEY_COUNT);
  const targetLedColors = Array.from({ length: KEY_COUNT }, () => ({ r: 0, g: 0, b: 0, opacity: 0 }));
  let highlightedKeys = new Set();
  let currentLayer = 0;
  let targetExplodedStage = options.explodedStage == null ? 0 : clamp(Math.round(options.explodedStage), 0, EXPLODED_MAX_STAGE);
  let showPcb = Boolean(options.showPcb);
  let currentExplodedFactor = targetExplodedStage;
  let hardwareLayerPressed = false;
  let layerBounceTimer = 0;
  let currentLayerDepth = 0;
  let layerKeyMaterials = []; // basılırken kapak açık renge döner (LAYER_TINT_*)
  const lastKeyTint = new Array(KEY_COUNT).fill(0);  // tuşlar basılırken hafif yeşile döner
  let knobNode = null;
  let knobMaterials = [];
  let knobBounceTimer = 0;
  let currentKnobDepth = 0;
  let lastKnobTint = 0;
  let lastLayerTint = 0;

  // Sahne referansları (model yüklenince dolar)
  let modelRoot = null;
  let pcbNode = null;
  const keyNodes = new Array(KEY_COUNT).fill(null);
  const keyOrigins = new Array(KEY_COUNT).fill(null);
  const stemNodes = new Array(KEY_COUNT).fill(null);
  const stemOrigins = new Array(KEY_COUNT).fill(null);
  const keyMaterials = Array.from({ length: KEY_COUNT }, () => []);
  const ledPanels = [];
  const layerLedMeshes = [];
  let layerKeyNode = null;
  let layerKeyOrigin = null;
  let layerStemNode = null; // SW2 içindeki katman switch sapı: katman kapağıyla iner
  let layerStemOrigin = null;
  let explodedPlate = null; // { node, originY }
  let explodedFoam = null; // { node, originY } plaka–PCB köpüğü
  const explodedBoard = []; // { node, originY }: PCB, ondan ayrılan USB-C (J2) ve katman switch'i (SW2)
  const explodedParts = []; // Array<{ node, originY }>

  function requestRender() {
    if (disposed) return;
    needsRender = true;
    if (!rafId) {
      lastFrameTime = typeof performance !== 'undefined' ? performance.now() : Date.now();
      rafId = requestAnimationFrame(frame);
    }
  }

  function updateCamera() {
    const pos = computeCameraPosition(cameraState, CAMERA_FOCUS);
    camera.position.set(pos.x, pos.y, pos.z);
    camera.lookAt(CAMERA_FOCUS.x, CAMERA_FOCUS.y, CAMERA_FOCUS.z);
    requestRender();
  }

  function applyPcbAndLedVisibility() {
    if (pcbNode) {
      pcbNode.visible = showPcb || targetExplodedStage > 0;
    }
    const hideLeds = showPcb || targetExplodedStage > 0;
    for (const panel of ledPanels) {
      panel.group.visible = !hideLeds;
    }
    requestRender();
  }

  function applyLayerIndicators() {
    for (let i = 0; i < layerLedMeshes.length; i += 1) {
      const mat = layerLedMeshes[i].material;
      if (i === currentLayer) {
        mat.color.setRGB(1, 1, 1, THREE.SRGBColorSpace);
      } else {
        mat.color.setRGB(0.35, 0.35, 0.35, THREE.SRGBColorSpace);
      }
    }
    requestRender();
  }

  function applyLedColors() {
    for (let i = 0; i < ledPanels.length; i += 1) {
      const entry = ledPanels[i];
      const c = targetLedColors[i];
      entry.material.color.setRGB(c.r, c.g, c.b, THREE.SRGBColorSpace);
      entry.material.opacity = c.opacity;
      entry.mesh.visible = c.opacity > 0.001;
    }
    requestRender();
  }

  function applyKeyHighlights() {
    for (let i = 0; i < KEY_COUNT; i += 1) {
      const active = highlightedKeys.has(i);
      for (const mat of keyMaterials[i]) {
        if (!mat.emissive) continue;
        if (active) {
          mat.emissive.setRGB(0.10, 0.32, 0.20, THREE.SRGBColorSpace);
        } else {
          mat.emissive.setRGB(0, 0, 0, THREE.SRGBColorSpace);
        }
      }
    }
    requestRender();
  }

  function setupLoadedModel(root) {
    modelRoot = root;

    // 1. Genel malzeme temeli ve gölge ayarları (Model3D.swift 89-93)
    root.traverse((node) => {
      if (!node.isMesh) return;
      node.castShadow = true;
      node.receiveShadow = true;
      const mats = Array.isArray(node.material) ? node.material : [node.material];
      for (const m of mats) {
        if (!m) continue;
        m.roughness = 0.75;
        m.metalness = 0.0;
        m.envMapIntensity = 0.45;
        if (m.emissive) m.emissive.setRGB(0, 0, 0, THREE.SRGBColorSpace);
      }
    });

    // 2. Hall switch gövdeleri (MX12: kırmızı üst gövde, siyah alt/stem)
    const switches = root.getObjectByName('MX12');
    if (switches) {
      cloneMaterialsOnSubtree(switches, (mat, orig) => {
        if (materialNameMatches(orig, 'Material_002')) {
          mat.color.copy(srgbColor(0.62, 0.018, 0.035));
          mat.roughness = 0.28;
          mat.metalness = 0.0;
          mat.transparent = true; // gerçek switch gibi yarı saydam kırmızı gövde
          mat.opacity = 0.72;
          mat.depthWrite = false;
        } else if (materialNameMatches(orig, 'Material_001')) {
          mat.color.copy(srgbColor(0.035, 0.035, 0.035));
          mat.roughness = 0.55;
          mat.metalness = 0.0;
        }
      });
    }

    // 3. Layer tactile switch (SW2)
    const layerSwitch = root.getObjectByName('SW2');
    if (layerSwitch) {
      cloneMaterialsOnSubtree(layerSwitch, (mat, orig) => {
        if (materialNameMatches(orig, 'mat_10') || materialNameMatches(orig, 'Gray_Plastic__Plastic_')) {
          mat.color.copy(srgbColor(0.92, 0.92, 0.92)); // beyaz gövde
          mat.roughness = 0.5;
          mat.metalness = 0.0;
        } else if (materialNameMatches(orig, 'Material_006')) {
          mat.color.copy(srgbColor(0.36, 0.19, 0.09)); // kahverengi sap
          mat.roughness = 0.5;
          mat.metalness = 0.0;
        }
      });
    }

    // 4. ESP32-C3 modülü metalik kalkan (U27)
    const c3Module = root.getObjectByName('U27');
    if (c3Module) {
      cloneMaterialsOnSubtree(c3Module, (mat, orig) => {
        if (materialNameMatches(orig, 'mat_10')) {
          mat.color.copy(srgbColor(0.65, 0.65, 0.65));
          mat.metalness = 0.85;
          mat.roughness = 0.34;
          mat.envMapIntensity = 0.85;
        }
      });
    }

    // 5. PCB gizleme + USB-C konnektörünü (J2) görünür tutma
    pcbNode = root.getObjectByName('Node_0') || null;
    if (pcbNode) {
      root.updateMatrixWorld(true);
      const usbConnector = pcbNode.getObjectByName('J2');
      if (usbConnector) {
        root.attach(usbConnector);
        explodedBoard.push({ node: usbConnector, originY: usbConnector.position.y });
      }
      explodedBoard.push({ node: pcbNode, originY: pcbNode.position.y });
    }
    const layerSwitchNode = root.getObjectByName('SW2');
    if (layerSwitchNode) explodedBoard.push({ node: layerSwitchNode, originY: layerSwitchNode.position.y });

    // 6. Enkoder metal donanımı (_2_1879314_1) ve switch plate
    const encoder = root.getObjectByName('_2_1879314_1');
    if (encoder) {
      cloneMaterialsOnSubtree(encoder, (mat, orig) => {
        if (materialNameMatches(orig, 'Material_009')) {
          mat.color.copy(srgbColor(0.68, 0.68, 0.68));
          mat.metalness = 0.85;
          mat.roughness = 0.32;
          mat.envMapIntensity = 0.85;
        }
      });
    }

    const plate = findObjectByNames(root, ['Switch_Plate', 'Cube_002']);
    if (plate) {
      cloneMaterialsOnSubtree(plate, (mat) => {
        mat.color.copy(srgbColor(0.48, 0.48, 0.48));
        mat.metalness = 0.85;
        mat.roughness = 0.36;
        mat.envMapIntensity = 0.75;
      });
      explodedPlate = { node: plate, originY: plate.position.y };
      const foam = root.getObjectByName('Plate_Foam');
      if (foam) explodedFoam = { node: foam, originY: foam.position.y };
    }

    // 7. Üst ve alt kasa koyu mat plastik
    const caseTop = findObjectByNames(root, ['Case_Top', 'Plane_003']);
    const caseBottom = findObjectByNames(root, ['Case_Bottom', 'Plane_002']);
    for (const part of [caseBottom, caseTop]) {
      if (!part) continue;
      cloneMaterialsOnSubtree(part, (mat) => {
        mat.color.copy(srgbColor(0.075, 0.075, 0.075));
        mat.roughness = 0.68;
        mat.metalness = 0.0;
        mat.envMapIntensity = 0.25;
      });
    }

    // 8. 12 adet HE tuş kapağı (HE_KEY_00 .. HE_KEY_11)
    root.traverse((node) => {
      const idx = parseKeyIndex(node.name);
      if (idx === null) return;
      keyNodes[idx] = node;
      keyOrigins[idx] = node.position.clone();
      keyMaterials[idx] = cloneMaterialsOnSubtree(node, (mat) => {
        mat.color.copy(srgbColor(0.80, 0.80, 0.80));
        mat.roughness = 0.62;
        mat.metalness = 0.0;
        mat.envMapIntensity = 0.35;
      });
      // switch sapı (MX12 içinde): basışta kapakla aynı miktar iner
      const stem = root.getObjectByName(`HallStem_${String(idx).padStart(2, '0')}`);
      stemNodes[idx] = stem || null;
      stemOrigins[idx] = stem ? stem.position.clone() : null;
    });

    // 9. Enkoder düğmesi (Cylinder)
    const knob = root.getObjectByName('Cylinder');
    knobNode = knob || null;
    if (knob) {
      knobMaterials = cloneMaterialsOnSubtree(knob, (mat) => {
        mat.map = null;
        mat.roughnessMap = null;
        mat.metalnessMap = null;
        mat.color.copy(srgbColor(0.08, 0.08, 0.08)); // metalik siyah düğme
        mat.metalness = 0.85;
        mat.roughness = 0.42;
        mat.envMapIntensity = 0.35; // parlak yansıma düğmeyi griye çevirmesin
      });
    }

    // 10. Katman tuşu (Node1_001)
    layerKeyNode = root.getObjectByName('Node1_001') || null;
    layerStemNode = root.getObjectByName('LayerStem') || null;
    layerStemOrigin = layerStemNode ? layerStemNode.position.clone() : null;
    if (layerKeyNode) {
      layerKeyOrigin = layerKeyNode.position.clone();
      layerKeyMaterials = cloneMaterialsOnSubtree(layerKeyNode, (mat) => {
        mat.color.copy(srgbColor(0.45, 0.45, 0.45)); // gri katman kapağı
        mat.roughness = 0.62;
        mat.metalness = 0.0;
      });
    }

    // 11. Tuş altı LED yüzeyleri (Model3D.swift 198-213)
    const ledLayout = computeLedPanelLayout(keyOrigins);
    for (let i = 0; i < ledLayout.length; i += 1) {
      const spec = ledLayout[i];
      if (!spec) continue;
      const group = new THREE.Group();
      group.position.set(spec.groupX, spec.groupY, spec.groupZ);

      const mat = new THREE.MeshBasicMaterial({
        color: 0x000000,
        transparent: true,
        opacity: 0,
        depthWrite: false,
        toneMapped: false,
      });
      const mesh = new THREE.Mesh(new THREE.PlaneGeometry(spec.width, spec.height), mat);
      mesh.rotation.x = -Math.PI / 2;
      mesh.position.set(spec.offsetX, 0, spec.offsetZ);
      mesh.castShadow = false;
      mesh.receiveShadow = false;
      mesh.renderOrder = 1;
      mesh.visible = false;
      mesh.userData.isLedOverlay = true;

      group.add(mesh);
      root.add(group);
      ledPanels[i] = { group, mesh, material: mat };
    }

    // 12. 4 adet katman göstergesi LED'i (Cube_017 yerine ayrı ayrı 4 gösterge)
    const origLayerLeds = findObjectByNames(root, ['Layer_LEDs_Original', 'Cube_017']);
    if (origLayerLeds) {
      origLayerLeds.visible = false;
    }
    const indicatorGeo = createRoundedRectGeometry(LAYER_LED_W, LAYER_LED_H, 0.0003);
    root.updateMatrixWorld(true);
    for (let i = 0; i < LAYER_COUNT; i += 1) {
      const mat = new THREE.MeshBasicMaterial({
        color: srgbColor(0.35, 0.35, 0.35),
        toneMapped: false,
      });
      const mesh = new THREE.Mesh(indicatorGeo, mat);
      mesh.rotation.x = -Math.PI / 2;
      const marker = root.getObjectByName(`LAYER_LED_${i}`);
      if (marker) {
        const p = root.worldToLocal(marker.getWorldPosition(new THREE.Vector3()));
        mesh.position.set(p.x, p.y + 0.00005, p.z);
      } else {
        const usdY = LAYER_LED_START_USD_Y - i * LAYER_LED_STEP_USD_Y;
        mesh.position.set(LAYER_LED_X, LAYER_LED_Y, -usdY);
      }
      mesh.castShadow = false;
      mesh.receiveShadow = false;
      mesh.userData.isLedOverlay = true;
      root.add(mesh);
      layerLedMeshes.push(mesh);
      explodedParts.push({ node: mesh, originY: mesh.position.y });
    }

    // 13. Patlatılmış görünüm parçaları
    const layerDiffusers = [0, 1, 2, 3].map((i) => root.getObjectByName(`Layer_LED_Diffuser_${i}`));
    for (const part of [caseTop, knob, switches, layerKeyNode, ...layerDiffusers]) {
      if (part) {
        explodedParts.push({ node: part, originY: part.position.y });
      }
    }

    scene.add(root);
    modelLoaded = true;
    applyPcbAndLedVisibility();
    applyLayerIndicators();
    applyLedColors();
    applyKeyHighlights();
    requestRender();
  }

  // GLB Yükleme (+ başarısız olursa prosedürel yedek)
  const modelUrl = options.modelUrl || DEFAULT_MODEL_URL;
  const dracoLoader = new DRACOLoader();
  dracoLoader.setDecoderPath(DRACO_DECODER_PATH);
  const gltfLoader = new GLTFLoader();
  gltfLoader.setDRACOLoader(dracoLoader);

  gltfLoader.load(
    modelUrl,
    (gltf) => {
      if (disposed) {
        disposeObjectTree(gltf.scene);
        return;
      }
      loadingBadge.remove();
      setupLoadedModel(gltf.scene);
    },
    undefined,
    (err) => {
      if (disposed) return;
      console.warn('[model3d] GLB yüklenemedi, prosedürel yedek model kullanılıyor:', err);
      loadingBadge.textContent = 'Basit yedek 3B model';
      setTimeout(() => {
        if (!disposed) loadingBadge.remove();
      }, 2200);
      setupLoadedModel(buildProceduralFallbackModel());
    }
  );

  // Yörünge kamera kontrolleri & raycast tuş tıklama
  let activePointerId = null;
  let downX = 0;
  let downY = 0;
  let lastX = 0;
  let lastY = 0;
  let moved = false;

  const raycaster = new THREE.Raycaster();
  const pointerNdc = new THREE.Vector2();

  function pickTargetAt(clientX, clientY) {
    if (!modelRoot) return null;
    const rect = canvas.getBoundingClientRect();
    if (rect.width <= 0 || rect.height <= 0) return null;

    pointerNdc.x = ((clientX - rect.left) / rect.width) * 2 - 1;
    pointerNdc.y = -((clientY - rect.top) / rect.height) * 2 + 1;
    raycaster.setFromCamera(pointerNdc, camera);

    const hits = raycaster.intersectObject(modelRoot, true);
    for (const hit of hits) {
      if (hit.object.userData?.isLedOverlay) continue;
      let node = hit.object;
      while (node) {
        if (node.name === 'Cylinder') {
          return { kind: 'knob' };
        }
        if (node.name === 'Node1_001') {
          return { kind: 'layer' };
        }
        const keyIdx = parseKeyIndex(node.name);
        if (keyIdx !== null) {
          return { kind: 'key', index: keyIdx };
        }
        node = node.parent;
      }
      // İlk katı nesneye çarpıp tuş bulamadıysak arkadaki tuşa geçme
      return null;
    }
    return null;
  }

  function onPointerDown(e) {
    if (disposed || (e.button !== 0 && e.pointerType === 'mouse')) return;
    activePointerId = e.pointerId;
    downX = e.clientX;
    downY = e.clientY;
    lastX = e.clientX;
    lastY = e.clientY;
    moved = false;
    canvas.style.cursor = 'grabbing';
    try {
      canvas.setPointerCapture(e.pointerId);
    } catch {}
  }

  function onPointerMove(e) {
    if (disposed) return;
    if (activePointerId !== e.pointerId) {
      if (activePointerId === null && e.pointerType === 'mouse' && targetExplodedStage === 0) {
        const hit = pickTargetAt(e.clientX, e.clientY);
        canvas.style.cursor = hit ? 'pointer' : 'grab';
      }
      return;
    }

    const dx = e.clientX - lastX;
    const dy = e.clientY - lastY;
    if (Math.hypot(e.clientX - downX, e.clientY - downY) > 4) {
      moved = true;
    }

    cameraState.azimuth -= dx * 0.008;
    cameraState.elevation = clamp(
      cameraState.elevation + dy * 0.007,
      CAMERA_LIMITS.elevationMin,
      CAMERA_LIMITS.elevationMax
    );

    lastX = e.clientX;
    lastY = e.clientY;
    updateCamera();
  }

  function onPointerUp(e) {
    if (disposed || activePointerId !== e.pointerId) return;
    activePointerId = null;
    canvas.style.cursor = 'grab';
    try {
      if (canvas.hasPointerCapture(e.pointerId)) {
        canvas.releasePointerCapture(e.pointerId);
      }
    } catch {}

    const interactionEnabled = !showPcb || targetExplodedStage === 0;
    if (moved || !interactionEnabled) return;

    const hit = pickTargetAt(e.clientX, e.clientY);
    if (!hit) return;

    if (hit.kind === 'knob') {
      knobBounceTimer = 0.18;   // düğmeye bas: hafif iner ve açık renge döner
      requestRender();
    } else if (hit.kind === 'layer') {
      layerBounceTimer = 0.18;
      requestRender();
      onLayerClick?.();
    } else if (hit.kind === 'key') {
      onKeyClick?.(hit.index);
    }
  }

  function onPointerCancel(e) {
    if (activePointerId === e.pointerId) {
      activePointerId = null;
      canvas.style.cursor = 'grab';
    }
  }

  function onWheel(e) {
    if (disposed) return;
    e.preventDefault();
    const step = clamp(e.deltaY, -120, 120);
    cameraState.distance = clamp(
      cameraState.distance * Math.exp(step * 0.0022),
      CAMERA_LIMITS.distanceMin,
      CAMERA_LIMITS.distanceMax
    );
    updateCamera();
  }

  canvas.addEventListener('pointerdown', onPointerDown);
  canvas.addEventListener('pointermove', onPointerMove);
  canvas.addEventListener('pointerup', onPointerUp);
  canvas.addEventListener('pointercancel', onPointerCancel);
  canvas.addEventListener('wheel', onWheel, { passive: false });

  // Boyut değişikliklerini izle
  let resizeObserver = null;
  function handleResize() {
    if (disposed) return;
    const w = Math.max(1, el.clientWidth);
    const h = Math.max(1, el.clientHeight);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    renderer.setSize(w, h, false);
    requestRender();
  }

  if (typeof ResizeObserver === 'function') {
    resizeObserver = new ResizeObserver(handleResize);
    resizeObserver.observe(el);
  } else if (typeof window !== 'undefined') {
    window.addEventListener('resize', handleResize);
  }

  // Animasyon ve talep üzerine kare çizim döngüsü

  function interpolateExplodedOffset(offsets, factor) {
    const clamped = clamp(factor, 0, offsets.length - 1);
    const lo = Math.floor(clamped);
    const hi = Math.min(offsets.length - 1, lo + 1);
    const t = clamped - lo;
    return offsets[lo] + (offsets[hi] - offsets[lo]) * t;
  }

  function stepAnimations(dt) {
    let animating = false;
    const keyAlpha = 1 - Math.exp(-36 * dt);
    const stageAlpha = 1 - Math.exp(-9 * dt);

    if (Math.abs(targetExplodedStage - currentExplodedFactor) > 0.0005) {
      currentExplodedFactor += (targetExplodedStage - currentExplodedFactor) * stageAlpha;
      animating = true;
    } else if (currentExplodedFactor !== targetExplodedStage) {
      currentExplodedFactor = targetExplodedStage;
      animating = true;
    }

    const keyLiftOffset = interpolateExplodedOffset(EXPLODED_KEY_OFFSETS, currentExplodedFactor);
    const partsLiftOffset = interpolateExplodedOffset(EXPLODED_PARTS_OFFSETS, currentExplodedFactor);
    const plateLiftOffset = interpolateExplodedOffset(EXPLODED_PLATE_OFFSETS, currentExplodedFactor);
    const foamLiftOffset = interpolateExplodedOffset(EXPLODED_FOAM_OFFSETS, currentExplodedFactor);
    const boardLiftOffset = interpolateExplodedOffset(EXPLODED_BOARD_OFFSETS, currentExplodedFactor);

    if (modelLoaded) {
      for (let i = 0; i < KEY_COUNT; i += 1) {
        const node = keyNodes[i];
        const origin = keyOrigins[i];
        if (!node || !origin) continue;

        const target = targetExplodedStage === 0 ? targetDepths[i] : 0;
        if (Math.abs(target - currentDepths[i]) > 0.0005) {
          currentDepths[i] += (target - currentDepths[i]) * keyAlpha;
          animating = true;
        } else if (currentDepths[i] !== target) {
          currentDepths[i] = target;
          animating = true;
        }

        const pressOffset = currentExplodedFactor < 0.01 ? currentDepths[i] * KEY_TRAVEL_MAX : 0;
        const keyTint = currentExplodedFactor < 0.01 ? Math.round(clamp(currentDepths[i], 0, 1) * 100) / 100 : 0;
        if (keyTint !== lastKeyTint[i]) {   // basılırken hafif yeşil, bırakınca eski rengi
          lastKeyTint[i] = keyTint;
          tintMaterials(keyMaterials[i], KEY_TINT_BASE, KEY_TINT_PRESSED, keyTint);
          animating = true;
        }
        const targetY = origin.y + keyLiftOffset - pressOffset;
        const stem = stemNodes[i];
        if (stem && Math.abs(stem.position.y - (stemOrigins[i].y - pressOffset)) > 1e-6) {
          stem.position.y = stemOrigins[i].y - pressOffset;
          animating = true;
        }
        if (Math.abs(node.position.y - targetY) > 1e-6) {
          node.position.y = targetY;
          animating = true;
        }
      }

      for (const entry of explodedBoard) {
        const targetBoardY = entry.originY + boardLiftOffset;
        if (Math.abs(entry.node.position.y - targetBoardY) > 1e-6) {
          entry.node.position.y = targetBoardY;
          animating = true;
        }
      }
      if (explodedFoam) {
        const targetFoamY = explodedFoam.originY + foamLiftOffset;
        if (Math.abs(explodedFoam.node.position.y - targetFoamY) > 1e-6) {
          explodedFoam.node.position.y = targetFoamY;
          animating = true;
        }
      }
      if (explodedPlate) {
        const targetPlateY = explodedPlate.originY + plateLiftOffset;
        if (Math.abs(explodedPlate.node.position.y - targetPlateY) > 1e-6) {
          explodedPlate.node.position.y = targetPlateY;
          animating = true;
        }
      }

      for (const entry of explodedParts) {
        let extraLayerPress = 0;
        if (entry.node === layerKeyNode) {
          if (targetExplodedStage > 0) {
            layerBounceTimer = 0;
          } else if (layerBounceTimer > 0) {
            layerBounceTimer = Math.max(0, layerBounceTimer - dt);
            const phase = 1 - layerBounceTimer / 0.18;
            const bounce = phase < 0.39 ? phase / 0.39 : 1 - (phase - 0.39) / 0.61;
            extraLayerPress = clamp(bounce, 0, 1) * LAYER_PRESS_TRAVEL;
            animating = true;
          } else if (hardwareLayerPressed && targetExplodedStage === 0) {
            extraLayerPress = LAYER_PRESS_TRAVEL;
          }
          if (Math.abs(extraLayerPress - currentLayerDepth) > 1e-6) {
            currentLayerDepth += (extraLayerPress - currentLayerDepth) * keyAlpha;
            animating = true;
          } else if (currentLayerDepth !== extraLayerPress) {
            currentLayerDepth = extraLayerPress;
            animating = true;
          }
          extraLayerPress = currentLayerDepth;
          // basılırken hafif beyazlaşma: derinliğe göre griden açık griye, bırakınca eski rengine
          const tint = Math.round(clamp(currentLayerDepth / LAYER_PRESS_TRAVEL, 0, 1) * 100) / 100;
          if (tint !== lastLayerTint) {
            lastLayerTint = tint;
            tintMaterials(layerKeyMaterials, LAYER_TINT_BASE, LAYER_TINT_PRESSED, tint);
            animating = true;
          }
          if (layerStemNode && Math.abs(layerStemNode.position.y - (layerStemOrigin.y - currentLayerDepth)) > 1e-6) {
            layerStemNode.position.y = layerStemOrigin.y - currentLayerDepth;
            animating = true;
          }
        }

        if (entry.node === knobNode) {
          let knobTarget = 0;
          if (targetExplodedStage > 0) {
            knobBounceTimer = 0;
          } else if (knobBounceTimer > 0) {
            knobBounceTimer = Math.max(0, knobBounceTimer - dt);
            const phase = 1 - knobBounceTimer / 0.18;
            knobTarget = clamp(phase < 0.39 ? phase / 0.39 : 1 - (phase - 0.39) / 0.61, 0, 1);
            animating = true;
          }
          if (Math.abs(knobTarget - currentKnobDepth) > 1e-4) {
            currentKnobDepth += (knobTarget - currentKnobDepth) * keyAlpha;
            animating = true;
          } else if (currentKnobDepth !== knobTarget) {
            currentKnobDepth = knobTarget;
            animating = true;
          }
          extraLayerPress = currentKnobDepth * KNOB_PRESS_TRAVEL;
          const kt = Math.round(currentKnobDepth * 100) / 100;
          if (kt !== lastKnobTint) {
            lastKnobTint = kt;
            tintMaterials(knobMaterials, KNOB_TINT_BASE, KNOB_TINT_PRESSED, kt);
            animating = true;
          }
        }
        // katman kapağı patlatılmış görünümde tuş kapaklarıyla birlikte kalkar
        const lift = entry.node === layerKeyNode ? keyLiftOffset : partsLiftOffset;
        const targetPartY = entry.originY + lift - extraLayerPress;
        if (Math.abs(entry.node.position.y - targetPartY) > 1e-6) {
          entry.node.position.y = targetPartY;
          animating = true;
        }
      }
    }

    return animating;
  }

  function frame(now) {
    rafId = 0;
    if (disposed) return;
    const dt = Math.min(0.05, Math.max(0.001, (now - lastFrameTime) / 1000));
    lastFrameTime = now;

    const animating = stepAnimations(dt);
    if (needsRender || animating) {
      renderer.render(scene, camera);
      needsRender = false;
    }

    if (needsRender || animating) {
      rafId = requestAnimationFrame(frame);
    }
  }

  updateCamera();

  return {
    /**
     * Belirtilen tuşun basılma derinliğini ayarlar (0..1 arası).
     */
    setKeyDepth(index, depth) {
      if (disposed || index < 0 || index >= KEY_COUNT) return;
      const clamped = clamp(Number(depth) || 0, 0, 1);
      if (targetDepths[index] !== clamped) {
        targetDepths[index] = clamped;
        requestRender();
      }
    },

    /**
     * 12 tuşun altındaki LED renklerini ayarlar.
     */
    setLeds(colors) {
      if (disposed || !Array.isArray(colors)) return;
      for (let i = 0; i < KEY_COUNT; i += 1) {
        targetLedColors[i] = parseLedColor(colors[i]);
      }
      if (modelLoaded) applyLedColors();
    },

    /**
     * Aktif katman LED göstergesini günceller (0..3).
     */
    setLayer(layer) {
      if (disposed) return;
      const next = clamp(Math.round(Number(layer) || 0), 0, LAYER_COUNT - 1);
      if (currentLayer !== next) {
        currentLayer = next;
        if (modelLoaded) applyLayerIndicators();
      }
    },

    /**
     * Seçili / vurgulanan tuş indekslerini ayarlar (isteğe bağlı).
     */
    setHighlightedKeys(indices) {
      if (disposed) return;
      highlightedKeys = new Set(Array.isArray(indices) || indices instanceof Set ? indices : []);
      if (modelLoaded) applyKeyHighlights();
    },

    /**
     * Donanım katman tuşunun basılı olma durumunu ayarlar (isteğe bağlı).
     */
    setLayerPressed(pressed) {
      if (disposed) return;
      hardwareLayerPressed = Boolean(pressed);
      requestRender();
    },

    /**
     * Özellikler sayfasındaki 5 aşamalı patlatılmış görünümü ayarlar (0..4).
     */
    setExplodedStage(stage) {
      if (disposed) return;
      const next = clamp(Math.round(Number(stage) || 0), 0, EXPLODED_MAX_STAGE);
      if (next > 0) {
        layerBounceTimer = 0;
        knobBounceTimer = 0;
        currentLayerDepth = 0;
        currentKnobDepth = 0;
        if (lastLayerTint !== 0) {
          lastLayerTint = 0;
          tintMaterials(layerKeyMaterials, LAYER_TINT_BASE, LAYER_TINT_PRESSED, 0);
        }
        if (lastKnobTint !== 0) {
          lastKnobTint = 0;
          tintMaterials(knobMaterials, KNOB_TINT_BASE, KNOB_TINT_PRESSED, 0);
        }
        for (let i = 0; i < KEY_COUNT; i += 1) {
          if (lastKeyTint[i] !== 0) {
            lastKeyTint[i] = 0;
            tintMaterials(keyMaterials[i], KEY_TINT_BASE, KEY_TINT_PRESSED, 0);
          }
        }
      }
      if (targetExplodedStage !== next) {
        targetExplodedStage = next;
        if (modelLoaded) applyPcbAndLedVisibility();
        requestRender();
      } else if (next > 0) {
        requestRender();
      }
    },

    /**
     * PCB (Node_0) görünürlüğünü ayarlar (USB-C J2 her zaman görünür kalır).
     */
    setPcbVisible(visible) {
      if (disposed) return;
      showPcb = Boolean(visible);
      if (modelLoaded) applyPcbAndLedVisibility();
    },

    /**
     * Kamera açısını varsayılana sıfırlar (isteğe bağlı).
     */
    resetCamera() {
      if (disposed) return;
      cameraState = { ...DEFAULT_CAMERA_STATE };
      updateCamera();
    },

    /**
     * Geri çağırma fonksiyonlarını günceller (isteğe bağlı).
     */
    setCallbacks(next = {}) {
      if (typeof next.onKeyClick === 'function') onKeyClick = next.onKeyClick;
      if (typeof next.onLayerClick === 'function') onLayerClick = next.onLayerClick;
    },

    /**
     * Tüm WebGL kaynaklarını ve olay dinleyicilerini temizler.
     */
    dispose() {
      if (disposed) return;
      disposed = true;
      if (rafId) {
        cancelAnimationFrame(rafId);
        rafId = 0;
      }

      canvas.removeEventListener('pointerdown', onPointerDown);
      canvas.removeEventListener('pointermove', onPointerMove);
      canvas.removeEventListener('pointerup', onPointerUp);
      canvas.removeEventListener('pointercancel', onPointerCancel);
      canvas.removeEventListener('wheel', onWheel);

      if (resizeObserver) {
        resizeObserver.disconnect();
      } else if (typeof window !== 'undefined') {
        window.removeEventListener('resize', handleResize);
      }

      dracoLoader.dispose();
      disposeObjectTree(scene);
      envRT.dispose();
      renderer.dispose();
      loadingBadge.remove();
      if (canvas.parentNode === el) {
        el.removeChild(canvas);
      }
    },
  };
}
