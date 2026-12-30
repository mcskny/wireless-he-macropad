import assert from 'node:assert/strict';
import fs from 'node:fs';
import { registerHooks } from 'node:module';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const rootDir = path.resolve(__dirname, '..');

// Three.js ve addons modülleri için hafif Node sahte (mock) kayıtları
const threeMockSource = `
export const SRGBColorSpace = 'srgb';
export const ACESFilmicToneMapping = 4;
export const PCFSoftShadowMap = 2;

export class Vector2 {
  constructor(x = 0, y = 0) { this.x = x; this.y = y; }
  set(x, y) { this.x = x; this.y = y; return this; }
}

export class Vector3 {
  constructor(x = 0, y = 0, z = 0) { this.x = x; this.y = y; this.z = z; }
  set(x, y, z) { this.x = x; this.y = y; this.z = z; return this; }
  copy(v) { this.x = v.x; this.y = v.y; this.z = v.z; return this; }
  clone() { return new Vector3(this.x, this.y, this.z); }
}

export class Color {
  constructor() { this.r = 1; this.g = 1; this.b = 1; }
  setRGB(r, g, b) { this.r = r; this.g = g; this.b = b; return this; }
  copy(c) { this.r = c.r; this.g = c.g; this.b = c.b; return this; }
  setStyle(str) {
    if (str === 'red') return this.setRGB(1, 0, 0);
    if (str === 'black') return this.setRGB(0, 0, 0);
    return this.setRGB(0.5, 0.6, 0.7);
  }
  getRGB(target) { target.r = this.r; target.g = this.g; target.b = this.b; return target; }
}

export class Object3D {
  constructor() {
    this.name = '';
    this.children = [];
    this.parent = null;
    this.position = new Vector3();
    this.rotation = new Vector3();
    this.visible = true;
    this.userData = {};
  }
  add(child) {
    child.parent = this;
    this.children.push(child);
  }
  attach(child) {
    if (child.parent) {
      child.parent.children = child.parent.children.filter((c) => c !== child);
    }
    this.add(child);
  }
  updateMatrixWorld() {}
  traverse(fn) {
    fn(this);
    for (const c of this.children) c.traverse(fn);
  }
  getObjectByName(name) {
    if (this.name === name) return this;
    for (const c of this.children) {
      const f = c.getObjectByName(name);
      if (f) return f;
    }
    return null;
  }
}

export class Group extends Object3D {}
export class Scene extends Object3D { constructor() { super(); this.background = null; this.environment = null; } }
export class PerspectiveCamera extends Object3D {
  constructor() { super(); this.up = new Vector3(0, 1, 0); this.aspect = 1; }
  lookAt() {}
  updateProjectionMatrix() {}
}
export class Mesh extends Object3D {
  constructor(geometry, material) { super(); this.geometry = geometry; this.material = material; this.isMesh = true; }
}
export class Material {
  constructor(opts = {}) { Object.assign(this, opts); this.color = opts.color || new Color(); this.emissive = new Color().setRGB(0, 0, 0); }
  clone() { return new Material({ ...this, color: new Color().copy(this.color) }); }
  dispose() {}
}
export class MeshStandardMaterial extends Material {}
export class MeshBasicMaterial extends Material {}
export class BufferGeometry { dispose() {} }
export class PlaneGeometry extends BufferGeometry {}
export class BoxGeometry extends BufferGeometry {}
export class CylinderGeometry extends BufferGeometry {}
export class Shape { moveTo() {} lineTo() {} quadraticCurveTo() {} }
export class ShapeGeometry extends BufferGeometry {}
export class AmbientLight extends Object3D {}
export class HemisphereLight extends Object3D {}
export class DirectionalLight extends Object3D {
  constructor() {
    super();
    this.target = new Object3D();
    this.shadow = {
      mapSize: new Vector2(),
      camera: { left: 0, right: 0, top: 0, bottom: 0, near: 0, far: 0 },
    };
  }
}
export class Raycaster {
  setFromCamera() {}
  intersectObject() { return globalThis.__mockRaycastHits || []; }
}
export class PMREMGenerator {
  fromScene() { return { texture: {}, dispose() {} }; }
  dispose() {}
}
export class WebGLRenderer {
  constructor() {
    this.shadowMap = {};
    const listeners = new Map();
    this.domElement = {
      style: {},
      addEventListener(type, fn) { listeners.set(type, fn); },
      removeEventListener(type) { listeners.delete(type); },
      dispatch(type, evt) { listeners.get(type)?.(evt); },
      getBoundingClientRect() { return { left: 0, top: 0, width: 400, height: 300 }; },
      setPointerCapture() {},
      releasePointerCapture() {},
      hasPointerCapture() { return false; },
      parentNode: null,
    };
  }
  setPixelRatio() {}
  setSize() {}
  render() {}
  dispose() {}
}
`;

let rafQueue = [];
function buildMockGltfScene(T) {
  const root = new T.Group();
  const node0 = new T.Group(); node0.name = 'Node0';
  for (let i = 0; i < 12; i += 1) {
    const col = Math.floor(i / 4);
    const row = i % 4;
    const key = new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'mat0' }));
    key.name = 'HE_KEY_' + String(i).padStart(2, '0');
    key.position.set(-0.02064 + col * 0.019349, 0.02112, -0.01826 + row * 0.019162);
    node0.add(key);
  }
  const layerKey = new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'Material_007' }));
  layerKey.name = 'Node1_001';
  layerKey.position.set(-0.0199, 0.01941, -0.04041);
  node0.add(layerKey);
  root.add(node0);

  const pcb = new T.Group(); pcb.name = 'Node_0';
  const j2 = new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'mat_21' }));
  j2.name = 'J2';
  pcb.add(j2);
  const mx12 = new T.Group(); mx12.name = 'MX12';
  mx12.add(new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'Material_002' })));
  pcb.add(mx12);
  const sw2 = new T.Group(); sw2.name = 'SW2';
  sw2.add(new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'mat_10' })));
  pcb.add(sw2);
  const u27 = new T.Group(); u27.name = 'U27';
  u27.add(new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'mat_10' })));
  pcb.add(u27);
  root.add(pcb);

  for (const n of ['Case_Top', 'Case_Bottom', 'Switch_Plate', 'Cylinder', '_2_1879314_1', 'Layer_LEDs_Original']) {
    const m = new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: n === '_2_1879314_1' ? 'Material_009' : 'mat' }));
    m.name = n;
    root.add(m);
  }
  return root;
}

registerHooks({
  resolve(specifier, context, nextResolve) {
    if (specifier === 'three' || specifier.startsWith('three/addons/')) {
      return { shortCircuit: true, url: `mock:///${specifier}` };
    }
    return nextResolve(specifier, context);
  },
  load(url, context, nextLoad) {
    if (url === 'mock:///three') {
      return { shortCircuit: true, format: 'module', source: threeMockSource };
    }
    if (url === 'mock:///three/addons/loaders/GLTFLoader.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: `
          import * as T from 'three';
          export class GLTFLoader {
            setDRACOLoader() {}
            load(url, onLoad, onProg, onErr) {
              if (globalThis.__mockFailGltf) {
                onErr?.(new Error('mock-no-network'));
              } else {
                onLoad?.({ scene: globalThis.__buildMockGltfScene(T) });
              }
            }
          }`,
      };
    }
    if (url === 'mock:///three/addons/loaders/DRACOLoader.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: `export class DRACOLoader { setDecoderPath() {} dispose() {} }`,
      };
    }
    if (url === 'mock:///three/addons/environments/RoomEnvironment.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: `export class RoomEnvironment { dispose() {} }`,
      };
    }
    return nextLoad(url, context);
  },
});

globalThis.__buildMockGltfScene = buildMockGltfScene;
globalThis.__mockFailGltf = true;
globalThis.__mockRaycastHits = [];

// Minimal DOM globals
globalThis.document = {
  createElement() {
    return {
      style: {},
      textContent: '',
      remove() {},
    };
  },
};
globalThis.requestAnimationFrame = (fn) => { rafQueue.push(fn); return rafQueue.length; };
globalThis.cancelAnimationFrame = () => {};

const mod = await import('../js/model3d.js');

// 1. parseLedColor testleri
assert.deepEqual(mod.parseLedColor(null), { r: 0, g: 0, b: 0, opacity: 0 });
assert.deepEqual(mod.parseLedColor('#000000'), { r: 0, g: 0, b: 0, opacity: 0 });
const mint = mod.parseLedColor('#A6F0CA');
assert.ok(Math.abs(mint.r - 166 / 255) < 1e-6);
assert.ok(Math.abs(mint.g - 240 / 255) < 1e-6);
assert.ok(Math.abs(mint.b - 202 / 255) < 1e-6);
assert.equal(mint.opacity, 1);

const semi = mod.parseLedColor('rgba(255, 128, 0, 0.4)');
assert.equal(semi.r, 1);
assert.ok(Math.abs(semi.g - 128 / 255) < 1e-6);
assert.equal(semi.b, 0);
assert.equal(semi.opacity, 0.4);

const hex8 = mod.parseLedColor('#ff00ff80');
assert.equal(hex8.r, 1);
assert.equal(hex8.g, 0);
assert.equal(hex8.b, 1);
assert.ok(Math.abs(hex8.opacity - 128 / 255) < 1e-6);

// 2. Kamera sınırları ve koordinat dönüşümü
const clamped = mod.clampCameraState({ azimuth: 1.5, elevation: 99, distance: 0.01 });
assert.equal(clamped.elevation, mod.CAMERA_LIMITS.elevationMax);
assert.equal(clamped.distance, mod.CAMERA_LIMITS.distanceMin);

const camPos = mod.computeCameraPosition(mod.DEFAULT_CAMERA_STATE);
assert.ok(camPos.x > 0.1 && camPos.y > 0.15 && camPos.z > 0.14);

// 3. LED yüzey yerleşimi
const layout = mod.computeLedPanelLayout([
  { x: -0.02, z: -0.018 },
  { x: 0.0, z: 0.0 },
  { x: 0.018, z: 0.039 },
]);
assert.equal(layout.length, 3);
// v2: iç yüzeyler 19,1 mm aralıkta, dış sıradakiler 0,4 mm kenar payı alır
assert.ok(Math.abs(layout[1].width - 0.0191) < 1e-9);
assert.ok(Math.abs(layout[0].width - 0.0195) < 1e-9 && layout[0].width > layout[1].width);

// 4. createModelView yaşam döngüsü testi (fallback model üzerinden)
const container = {
  clientWidth: 640,
  clientHeight: 400,
  style: {},
  children: [],
  replaceChildren(...nodes) { this.children = nodes; },
  appendChild(node) { this.children.push(node); },
  removeChild(node) { this.children = this.children.filter((n) => n !== node); },
};

const view = mod.createModelView(container, { onKeyClick() {} });
assert.equal(typeof view.setKeyDepth, 'function');
assert.equal(typeof view.setLeds, 'function');
assert.equal(typeof view.setLayer, 'function');
assert.equal(typeof view.setExplodedStage, 'function');
assert.equal(typeof view.setPcbVisible, 'function');
assert.equal(typeof view.dispose, 'function');

view.setKeyDepth(0, 0.75);
view.setLeds(new Array(12).fill('#A6F0CA'));
view.setLayer(2);
view.setExplodedStage(3);
view.setPcbVisible(false);
view.dispose();

// 4b. Başarılı GLB yüklemesi + PCB gizleme + raycast tıklama testi
globalThis.__mockFailGltf = false;
rafQueue = [];
let clickedKey = -1;
let clickedLayer = 0;
let capturedSceneRoot = null;
const origBuild = globalThis.__buildMockGltfScene;
globalThis.__buildMockGltfScene = (T) => {
  capturedSceneRoot = origBuild(T);
  return capturedSceneRoot;
};

const view2 = mod.createModelView(container, {
  onKeyClick(i) { clickedKey = i; },
  onLayerClick() { clickedLayer += 1; },
});
assert.ok(capturedSceneRoot, 'GLB sahnesi kurulmalı');
const pcbNode = capturedSceneRoot.getObjectByName('Node_0');
const j2Node = capturedSceneRoot.getObjectByName('J2');
assert.equal(pcbNode.visible, false, 'Varsayılan sayfada PCB gizli olmalı');
assert.equal(j2Node.parent, capturedSceneRoot, 'USB-C (J2) kök düğüme taşınmış olmalı');

view2.setExplodedStage(1);
assert.equal(pcbNode.visible, true, 'Patlatılmış aşamada PCB görünür olmalı');
view2.setExplodedStage(0);
view2.setPcbVisible(false);
assert.equal(pcbNode.visible, false, 'PCB tekrar gizlenebilmeli');

// Tuş basılma animasyonu (kanal 3)
view2.setKeyDepth(3, 1.0);
for (let step = 0; step < 25; step += 1) {
  const fn = rafQueue.shift();
  if (fn) fn((step + 1) * 16);
}
const key3 = capturedSceneRoot.getObjectByName('HE_KEY_03');
assert.ok(key3.position.y < 0.02112 - 0.0025, 'Tuş aşağı hareket etmeli');

// Raycast tıklama testi
const canvasEl = container.children[0];
globalThis.__mockRaycastHits = [{ object: capturedSceneRoot.getObjectByName('HE_KEY_05') }];
canvasEl.dispatch('pointerdown', { button: 0, pointerType: 'mouse', pointerId: 1, clientX: 100, clientY: 100 });
canvasEl.dispatch('pointerup', { button: 0, pointerType: 'mouse', pointerId: 1, clientX: 101, clientY: 101 });
assert.equal(clickedKey, 5, 'Raycast tıklama onKeyClick(5) çağırmalı');

globalThis.__mockRaycastHits = [{ object: capturedSceneRoot.getObjectByName('Node1_001') }];
canvasEl.dispatch('pointerdown', { button: 0, pointerType: 'mouse', pointerId: 1, clientX: 120, clientY: 120 });
canvasEl.dispatch('pointerup', { button: 0, pointerType: 'mouse', pointerId: 1, clientX: 120, clientY: 120 });
assert.equal(clickedLayer, 1, 'Katman tuşuna tıklama onLayerClick çağırmalı');

view2.dispose();

// 5. assets/macropad.glb doğrulaması
const glbPath = path.join(rootDir, 'assets/macropad.glb');
const glbBuf = fs.readFileSync(glbPath);
assert.equal(glbBuf.subarray(0, 4).toString('ascii'), 'glTF');
assert.equal(glbBuf.readUInt32LE(4), 2);
const chunkLen = glbBuf.readUInt32LE(12);
const gltfJson = JSON.parse(glbBuf.subarray(20, 20 + chunkLen).toString('utf8'));
const nodeNames = new Set((gltfJson.nodes || []).map((n) => n.name));
for (let i = 0; i < 12; i += 1) {
  assert.ok(nodeNames.has(`HE_KEY_${String(i).padStart(2, '0')}`), `Eksik tuş düğümü: ${i}`);
}
// v2 modeli: katman switch'i (SW2) MX12 grubunda, C3 modülü (U27) yok; katman LED işaretleri eklendi
for (const required of ['Node1_001', 'Node_0', 'J2', 'MX12', '_2_1879314_1', 'Case_Top', 'Case_Bottom', 'Switch_Plate', 'Cylinder',
  'LAYER_LED_0', 'LAYER_LED_1', 'LAYER_LED_2', 'LAYER_LED_3']) {
  assert.ok(nodeNames.has(required), `Eksik GLB düğümü: ${required}`);
}

console.log('H3_MODEL3D_TEST_OK');
