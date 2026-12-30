import assert from 'node:assert/strict';
import fs from 'node:fs';
import { registerHooks } from 'node:module';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const rootDir = path.resolve(__dirname, '..');

// Three.js ve addons modülleri için hafif Node sahte (mock) kayıtları (H3_model3d_test uyumlu)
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
  setStyle() { return this.setRGB(0.5, 0.6, 0.7); }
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
  add(child) { child.parent = this; this.children.push(child); }
  attach(child) {
    if (child.parent) child.parent.children = child.parent.children.filter((c) => c !== child);
    this.add(child);
  }
  updateMatrixWorld() {}
  traverse(fn) { fn(this); for (const c of this.children) c.traverse(fn); }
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
    this.shadow = { mapSize: new Vector2(), camera: { left: 0, right: 0, top: 0, bottom: 0, near: 0, far: 0 } };
  }
}
export class Raycaster {
  setFromCamera() {}
  intersectObject() { return globalThis.__h12RaycastHits || []; }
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
  render() { globalThis.__h12RenderCount = (globalThis.__h12RenderCount || 0) + 1; }
  dispose() {}
}
`;

registerHooks({
  resolve(specifier, context, nextResolve) {
    if (specifier === 'three' || specifier.startsWith('three/addons/')) {
      return { shortCircuit: true, url: `h12-mock:///${specifier}` };
    }
    return nextResolve(specifier, context);
  },
  load(url, context, nextLoad) {
    if (url === 'h12-mock:///three') {
      return { shortCircuit: true, format: 'module', source: threeMockSource };
    }
    if (url === 'h12-mock:///three/addons/loaders/GLTFLoader.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: `
          import * as T from 'three';
          export class GLTFLoader {
            setDRACOLoader() {}
            load(url, onLoad) {
              onLoad?.({ scene: globalThis.__h12BuildGltfScene(T) });
            }
          }`,
      };
    }
    if (url === 'h12-mock:///three/addons/loaders/DRACOLoader.js') {
      return { shortCircuit: true, format: 'module', source: 'export class DRACOLoader { setDecoderPath() {} dispose() {} }' };
    }
    if (url === 'h12-mock:///three/addons/environments/RoomEnvironment.js') {
      return { shortCircuit: true, format: 'module', source: 'export class RoomEnvironment { dispose() {} }' };
    }
    return nextLoad(url, context);
  },
});

globalThis.__h12BuildGltfScene = (T) => {
  const root = new T.Group();
  const node0 = new T.Group();
  node0.name = 'Node0';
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

  const pcb = new T.Group();
  pcb.name = 'Node_0';
  const j2 = new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'mat_21' }));
  j2.name = 'J2';
  pcb.add(j2);
  root.add(pcb);

  for (const n of ['Case_Top', 'Case_Bottom', 'Switch_Plate', 'Cylinder', '_2_1879314_1', 'Layer_LEDs_Original']) {
    const m = new T.Mesh(new T.BoxGeometry(), new T.MeshStandardMaterial({ name: 'mat' }));
    m.name = n;
    root.add(m);
  }
  return root;
};

const { createStore, store } = await import('../js/state.js');
const { MAX_BACKUP_BYTES, buildBackupPayload, configOK, createDefaultConfig, validateBackup } = await import('../js/config.js');
const { device } = await import('../js/device.js');
const { createModelView } = await import('../js/model3d.js');
const katmanlar = await import('../js/page_katmanlar.js');
const aydinlatma = await import('../js/page_aydinlatma.js');
const { mount: mountGuc, unmount: unmountGuc } = await import('../js/page_guc.js');

function makeMemoryStorage() {
  const map = new Map();
  return {
    getItem: (k) => (map.has(k) ? map.get(k) : null),
    setItem: (k, v) => map.set(k, String(v)),
    removeItem: (k) => map.delete(k),
  };
}

function makeFakeElement(tag = 'div') {
  const listeners = new Map();
  return {
    tagName: tag.toUpperCase(),
    dataset: {},
    style: {},
    children: [],
    value: '',
    checked: false,
    disabled: false,
    hidden: false,
    clientWidth: 640,
    clientHeight: 400,
    textContent: '',
    addEventListener(type, fn) {
      if (!listeners.has(type)) listeners.set(type, []);
      listeners.get(type).push(fn);
    },
    dispatch(type, extra = {}) {
      for (const fn of listeners.get(type) || []) {
        fn({ target: this, ...extra });
      }
    },
    appendChild(child) { this.children.push(child); },
    removeChild(child) { this.children = this.children.filter((c) => c !== child); },
    replaceChildren(...nodes) { this.children = nodes; },
    replaceWith() {},
    remove() {},
    querySelector() { return null; },
    querySelectorAll() { return []; },
  };
}

function makeFakeDocument() {
  const docListeners = new Map();
  return {
    hidden: false,
    head: { appendChild() {} },
    getElementById() { return null; },
    createElement(tag) { return makeFakeElement(tag); },
    addEventListener(type, fn) {
      if (!docListeners.has(type)) docListeners.set(type, []);
      docListeners.get(type).push(fn);
    },
    removeEventListener(type, fn) {
      const list = docListeners.get(type);
      if (list) docListeners.set(type, list.filter((f) => f !== fn));
    },
    dispatchEvent(type) {
      for (const fn of docListeners.get(type) || []) fn({ type });
    },
  };
}

test('Inceleme #17: state.js setByPath ve getByPath __proto__/constructor/prototype korumasi', () => {
  const s = createStore(makeMemoryStorage());
  const before = Object.prototype.polluted;
  try {
    s.set('__proto__.polluted', 'bad');
    s.set('config.__proto__.polluted', 'bad');
    s.set('config.constructor.prototype.polluted', 'bad');
    s.set('preferences.prototype.polluted', 'bad');
    assert.equal(({}).polluted, before);
    assert.equal(Object.prototype.polluted, before);
    assert.equal(s.get('__proto__'), undefined);
    assert.equal(s.get('config.constructor'), undefined);
    assert.equal(s.get('config.__proto__.polluted'), undefined);
  } finally {
    delete Object.prototype.polluted;
  }
});

test('Inceleme #12: config.js validateBackup keyBehaviors primaryKey/secondaryKey ve lightingIdleCode dogrulamasi', () => {
  const cfg = createDefaultConfig();
  cfg.lightingIdleCode = 4;
  cfg.layers[0].keyBehaviors = Array.from({ length: 12 }, () => ({
    mode: 'normal',
    secondAction: '',
    secondPoint: 75,
    primaryKey: null,
    secondaryKey: null,
  }));
  cfg.layers[0].keyBehaviors[0].primaryKey = { keyCode: 22, modifiers: 8, label: 'Kaydet · Cmd S' };
  cfg.layers[0].keyBehaviors[0].secondaryKey = { keyCode: 255, modifiers: 0, label: 'Medya' };

  const backup = buildBackupPayload({
    config: cfg,
    profiles: [{ id: 'p1', name: 'Test', layer: structuredClone(cfg.layers[0]) }],
  });
  assert.equal(validateBackup(backup), true);

  const badPrimaryOutOfRange = structuredClone(backup);
  badPrimaryOutOfRange.config.layers[0].keyBehaviors[0].primaryKey.keyCode = 256;
  assert.equal(validateBackup(badPrimaryOutOfRange), false);

  const badPrimaryNeg = structuredClone(backup);
  badPrimaryNeg.config.layers[0].keyBehaviors[0].primaryKey.keyCode = -1;
  assert.equal(validateBackup(badPrimaryNeg), false);

  const badSecondaryFloat = structuredClone(backup);
  badSecondaryFloat.config.layers[0].keyBehaviors[0].secondaryKey.keyCode = 12.5;
  assert.equal(validateBackup(badSecondaryFloat), false);

  const badProfileKey = structuredClone(backup);
  badProfileKey.profiles[0].layer.keyBehaviors[0].primaryKey = { keyCode: 'A', modifiers: 0 };
  assert.equal(validateBackup(badProfileKey), false);

  const badIdleHigh = structuredClone(backup);
  badIdleHigh.config.lightingIdleCode = 5;
  assert.equal(validateBackup(badIdleHigh), false);

  const badIdleNeg = structuredClone(backup);
  badIdleNeg.config.lightingIdleCode = -1;
  assert.equal(validateBackup(badIdleNeg), false);
  assert.equal(configOK(badIdleHigh.config), false);
});

test('Inceleme #12: app.js yedek ice aktarmada file.text() oncesi MAX_BACKUP_BYTES denetimi', () => {
  const appSrc = fs.readFileSync(path.join(rootDir, 'js', 'app.js'), 'utf8');
  const sizeCheckIdx = appSrc.indexOf('file.size >= MAX_BACKUP_BYTES');
  const fileTextIdx = appSrc.indexOf('await file.text()');
  assert.ok(sizeCheckIdx > -1, 'app.js file.size >= MAX_BACKUP_BYTES kontrolu icermeli');
  assert.ok(fileTextIdx > sizeCheckIdx, 'boyut kontrolu file.text() oncesinde olmali');
  assert.equal(MAX_BACKUP_BYTES, 5_000_000);
});

test('Inceleme #11 & #14: page_katmanlar.js tek #btn-write-hid, store.selected senkronu ve profil silme onayi', async () => {
  const prevDoc = globalThis.document;
  const prevWin = globalThis.window;
  const prevLS = globalThis.localStorage;
  const fakeDoc = makeFakeDocument();
  globalThis.document = fakeDoc;
  let confirmResult = false;
  let confirmCount = 0;
  globalThis.window = {
    confirm() {
      confirmCount += 1;
      return confirmResult;
    },
  };
  const memStorage = makeMemoryStorage();
  globalThis.localStorage = memStorage;

  const keyButtons = new Map();
  let deleteBtn = null;
  const root = {
    _html: '',
    set innerHTML(html) {
      this._html = String(html);
      keyButtons.clear();
      const keyMatches = this._html.matchAll(/data-key="(\d+)"/g);
      for (const m of keyMatches) {
        const btn = makeFakeElement('button');
        btn.dataset.key = m[1];
        keyButtons.set(Number(m[1]), btn);
      }
      deleteBtn = this._html.includes('id="h5-profile-delete"') ? makeFakeElement('button') : null;
    },
    get innerHTML() { return this._html; },
    querySelector(sel) {
      if (sel === '#h5-profile-delete') return deleteBtn;
      return null;
    },
    querySelectorAll(sel) {
      if (sel === '[data-key]') return [...keyButtons.values()];
      return [];
    },
  };

  try {
    const cfg = createDefaultConfig();
    store.set('config', cfg);
    store.set('selected', 2);
    store.set('profiles', [{ id: 'prof-1', name: 'Deneme', layer: structuredClone(cfg.layers[0]), hall: structuredClone(cfg.hall) }]);

    katmanlar.mount(root);
    // #h5-write-hid DOM'da olmamali
    assert.equal(root.innerHTML.includes('id="h5-write-hid"'), false);
    assert.match(root.innerHTML, /sağ üstteki Yazdır/);
    // Baslangicta store.selected (2) secili olmali
    assert.match(root.innerHTML, /KEY 2/);

    // Baska tusa tiklaninca store.selected guncellenmeli
    keyButtons.get(7).dispatch('click');
    assert.equal(store.get('selected'), 7);

    // Harici selected degisiminde sayfa senkronize olmali
    store.set('selected', 9);
    assert.match(root.innerHTML, /KEY 9/);

    // Profil silme onay verilmezse silinmemeli
    confirmResult = false;
    deleteBtn.dispatch('click');
    await new Promise((r) => setTimeout(r, 0));
    assert.equal(confirmCount, 1);
    assert.equal(store.get('profiles').length, 1);

    // Onay verilince silinmeli
    confirmResult = true;
    deleteBtn.dispatch('click');
    await new Promise((r) => setTimeout(r, 0));
    assert.equal(confirmCount, 2);
    assert.equal(store.get('profiles').length, 0);

    katmanlar.unmount();
  } finally {
    globalThis.document = prevDoc;
    globalThis.window = prevWin;
    globalThis.localStorage = prevLS;
  }
});

test('Inceleme #8: page_aydinlatma.js statik/gizli rAF duraklatma, setKeyDepth, hit vs physical_hit ve cift gonderim olmamasi', () => {
  assert.equal(aydinlatma.isStaticLightEffect({ effect: 'Sabit' }), true);
  assert.equal(aydinlatma.isStaticLightEffect({ effect: 'Kapalı' }), true);
  assert.equal(aydinlatma.isStaticLightEffect({ effect: 'Nefes' }), false);

  assert.equal(aydinlatma.shouldRunLightAnimationLoop({ effect: 'Sabit' }, { hidden: false, previewPressedCount: 0 }), false);
  assert.equal(aydinlatma.shouldRunLightAnimationLoop({ effect: 'Kapalı' }, { hidden: false, previewPressedCount: 0 }), false);
  assert.equal(aydinlatma.shouldRunLightAnimationLoop({ effect: 'Sabit' }, { hidden: false, previewPressedCount: 1 }), true);
  assert.equal(aydinlatma.shouldRunLightAnimationLoop({ effect: 'Nefes' }, { hidden: false, previewPressedCount: 0 }), true);
  assert.equal(aydinlatma.shouldRunLightAnimationLoop({ effect: 'Nefes' }, { hidden: true, previewPressedCount: 0 }), false);

  const prevDoc = globalThis.document;
  const prevRaf = globalThis.requestAnimationFrame;
  const prevCancelRaf = globalThis.cancelAnimationFrame;
  const origSend = device.send;

  const fakeDoc = makeFakeDocument();
  globalThis.document = fakeDoc;

  let nextRafId = 1;
  const activeRafs = new Map();
  globalThis.requestAnimationFrame = (fn) => {
    const id = nextRafId++;
    activeRafs.set(id, fn);
    return id;
  };
  globalThis.cancelAnimationFrame = (id) => {
    activeRafs.delete(id);
  };

  const sent = [];
  device.send = (type, payload) => {
    sent.push({ type, payload });
    return true;
  };

  const elements = new Map();
  let keyButtons = [];
  let viewModeButtons = [];
  const root = {
    _html: '',
    set innerHTML(html) {
      this._html = String(html);
      elements.clear();
      keyButtons = [];
      viewModeButtons = [];
      for (const id of ['h5-light-3d-host', 'h5-idle-select', 'h5-global-bright', 'h5-effect-select', 'h5-light-sync-status']) {
        elements.set(id, makeFakeElement('div'));
      }
      for (const m of this._html.matchAll(/data-view-mode="([^"]+)"/g)) {
        const btn = makeFakeElement('button');
        btn.dataset.viewMode = m[1];
        viewModeButtons.push(btn);
      }
      const keyMatches = this._html.matchAll(/data-light-key="(\d+)"/g);
      for (const m of keyMatches) {
        const btn = makeFakeElement('button');
        btn.dataset.lightKey = m[1];
        keyButtons.push(btn);
      }
    },
    get innerHTML() { return this._html; },
    querySelector(sel) {
      if (sel.startsWith('#')) return elements.get(sel.slice(1)) || null;
      return null;
    },
    querySelectorAll(sel) {
      if (sel === '[data-light-key]') return keyButtons;
      if (sel === '[data-view-mode]') return viewModeButtons;
      return [];
    },
  };

  try {
    const cfg = createDefaultConfig();
    cfg.layers[0].light.effect = 'Sabit';
    cfg.calibration[0] = { free: 2400, pressed: 1200 };
    store.set('preferences.studio-view-3d', true);
    store.set('config', cfg);
    store.set('layer', 0);

    aydinlatma.mount(root);
    // Ilk 3B model karesi cizildikten sonra Sabit efektinde hic rAF dongusu kalmamali
    for (const [id, fn] of [...activeRafs.entries()]) {
      activeRafs.delete(id);
      fn(16);
    }
    assert.equal(activeRafs.size, 0);

    // Efekt Nefes yapilinca rAF baslamali
    cfg.layers[0].light.effect = 'Nefes';
    store.set('config', cfg);
    assert.ok(activeRafs.size >= 1);

    // Sekme gizlenince (document.hidden = true) aydinlatma rAF'i durdurulmali
    fakeDoc.hidden = true;
    fakeDoc.dispatchEvent('visibilitychange');
    for (const [id, fn] of [...activeRafs.entries()]) {
      activeRafs.delete(id);
      fn(32);
    }
    assert.equal(activeRafs.size, 0);

    // Sekme gorunur olunca rAF yeniden baslamali
    fakeDoc.hidden = false;
    fakeDoc.dispatchEvent('visibilitychange');
    assert.ok(activeRafs.size >= 1);

    // lightingIdleCode ve config.brightness degisimlerinde page_aydinlatma ek lighting gondermemeli
    store.emit('conn:status', { kind: 'serial', connected: true, info: 'COM3' });
    sent.length = 0;
    const idleSelect = elements.get('h5-idle-select');
    idleSelect.value = '2';
    idleSelect.dispatch('change');
    const globalBright = elements.get('h5-global-bright');
    globalBright.value = '55';
    globalBright.dispatch('input');
    assert.equal(sent.filter((m) => m.type === 'lighting').length, 0);

    // 2B gorunume gec; fare tiklamasi hit, fiziksel sensor basisi physical_hit gondermeli (yalniz katman eslesince)
    const btn2d = viewModeButtons.find((b) => b.dataset.viewMode === '2d');
    assert.ok(btn2d, '2B dugmesi bulunmali');
    btn2d.dispatch('click');
    assert.equal(keyButtons.length, 12);

    // Cihaz katmani farkliyken gonderilmemeli
    store.emit('device:event', { type: 'layer', layer: 1, pressed: false });
    store.set('layer', 0);
    sent.length = 0;
    keyButtons[0].dispatch('click');
    assert.equal(sent.filter((m) => m.type === 'light-control').length, 0);

    // Cihaz katmani eslesince fare tiklamasi kind:'hit', fiziksel basis kind:'physical_hit' gondermeli
    store.emit('device:event', { type: 'layer', layer: 0, pressed: false });
    sent.length = 0;
    keyButtons[0].dispatch('click');
    const clickMsg = sent.find((m) => m.type === 'light-control');
    assert.equal(clickMsg?.payload?.kind, 'hit');

    sent.length = 0;
    const rawFrame = Array(12).fill(2400);
    rawFrame[4] = 1500; // KEY 4 -> DEFAULT_CHANNEL_MAP[4] = 0
    store.emit('sensor:frame', { t: Date.now(), raw: rawFrame, extra: { demo: false } });
    const physMsg = sent.find((m) => m.type === 'light-control');
    assert.equal(physMsg?.payload?.kind, 'physical_hit');
    assert.equal(physMsg?.payload?.key, 4);
  } finally {
    aydinlatma.unmount();
    store.emit('conn:status', { kind: null, connected: false, info: 'Bağlı değil' });
    device.send = origSend;
    globalThis.document = prevDoc;
    globalThis.requestAnimationFrame = prevRaf;
    globalThis.cancelAnimationFrame = prevCancelRaf;
  }
});

test('Inceleme #9: model3d.js talep uzerine cizim (rAF durmasi) ve setExplodedStage showPcb/LED/ton sifirlama', () => {
  const prevDoc = globalThis.document;
  const prevRaf = globalThis.requestAnimationFrame;
  const prevCancelRaf = globalThis.cancelAnimationFrame;

  globalThis.document = {
    createElement() { return { style: {}, textContent: '', remove() {} }; },
  };
  let rafQueue = [];
  let nextId = 1;
  globalThis.requestAnimationFrame = (fn) => {
    const id = nextId++;
    rafQueue.push({ id, fn });
    return id;
  };
  globalThis.cancelAnimationFrame = (id) => {
    rafQueue = rafQueue.filter((item) => item.id !== id);
  };

  let capturedRoot = null;
  const origBuilder = globalThis.__h12BuildGltfScene;
  globalThis.__h12BuildGltfScene = (T) => {
    capturedRoot = origBuilder(T);
    return capturedRoot;
  };

  const container = makeFakeElement('div');
  try {
    globalThis.__h12RenderCount = 0;
    const view = createModelView(container, { explodedStage: 0 });
    assert.equal(rafQueue.length, 1, 'Ilk cizim icin tek rAF planlanmali');

    // Ilk kare cizilince ve animasyon yokken rAF dongusu durmali
    const first = rafQueue.shift();
    first.fn(16);
    assert.equal(rafQueue.length, 0, 'Animasyon yokken bos rAF dongusu durmali');

    const pcbNode = capturedRoot.getObjectByName('Node_0');
    assert.equal(pcbNode.visible, false);

    // Patlatma asamasina gecilince PCB acilmali, geri 0'a alininca PCB kapanip LED panelleri acilmali
    view.setExplodedStage(2);
    assert.equal(pcbNode.visible, true);
    assert.equal(rafQueue.length, 1, 'Patlatma gecisi rAF baslatmali');

    // Yeterli kare sonra patlatma animasyonu bitince rAF durmali
    let t = 32;
    for (let step = 0; step < 120 && rafQueue.length > 0; step += 1) {
      const item = rafQueue.shift();
      t += 16;
      item.fn(t);
    }
    assert.equal(rafQueue.length, 0, 'Patlatma animasyonu bitince rAF durmali');

    view.setExplodedStage(0);
    assert.equal(pcbNode.visible, false, 'setExplodedStage(0) sonrasi showPcb kalici true kalmamali');
    // LED panel gruplari tekrar gorunur olmali
    const ledGroup = capturedRoot.children.find((c) => c.children?.some((m) => m.userData?.isLedOverlay));
    assert.ok(ledGroup, 'LED panel grubu bulunmali');
    assert.equal(ledGroup.visible, true, 'setExplodedStage(0) LED panellerini geri acmali');

    view.dispose();
  } finally {
    globalThis.__h12BuildGltfScene = origBuilder;
    globalThis.document = prevDoc;
    globalThis.requestAnimationFrame = prevRaf;
    globalThis.cancelAnimationFrame = prevCancelRaf;
  }
});

test('Inceleme #15 & v2 arayuz: page_guc.js metni ve index.html ID butunlugu', () => {
  const prevDoc = globalThis.document;
  globalThis.document = undefined;
  try {
    store.set('config', createDefaultConfig());
    const root = makeFakeElement('div');
    let htmlOut = '';
    const host = {
      set innerHTML(v) { htmlOut = String(v); },
      get innerHTML() { return htmlOut; },
      querySelector() { return null; },
      querySelectorAll() { return []; },
    };
    mountGuc(host);
    assert.match(host.innerHTML, /Önizleme parlaklık ayarıyla orantılanır/);
    assert.doesNotMatch(host.innerHTML, /Önizleme parlaklıktan etkilenmez/);
    unmountGuc();
    void root;
  } finally {
    globalThis.document = prevDoc;
  }

  const indexHtml = fs.readFileSync(path.join(rootDir, 'index.html'), 'utf8');
  for (const requiredId of [
    'btn-connect-serial',
    'btn-connect-ble',
    'btn-connect-hid',
    'btn-disconnect',
    'btn-write-hid',
    'dlg-read-profile-v2',
    'dlg-firmware-update',
    'iap-firmware-input',
    'iap-progress-text',
    'desktop-only-dialog',
  ]) {
    assert.ok(indexHtml.includes(`id="${requiredId}"`), `index.html icinde #${requiredId} bulunmali`);
  }
  assert.match(indexHtml, /USB v2 \(HID\)/);
  assert.match(indexHtml, /Cihazdan oku \(v2\)/);
});
