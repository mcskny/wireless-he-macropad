import test from 'node:test';
import assert from 'node:assert/strict';
import { registerHooks } from 'node:module';

// Register a lightweight synchronous ESM loader hook so H5 page modules can be imported in Node
// even when sibling modules (state.js, device.js, model3d.js) use browser globals or are built in parallel.
const sentMessages = [];
globalThis.__h5TestSent = sentMessages;

registerHooks({
  resolve(specifier, context, nextResolve) {
    if (specifier === './state.js' || specifier === './device.js' || specifier === './model3d.js') {
      return { shortCircuit: true, url: 'h5-mock://' + specifier.slice(2) };
    }
    return nextResolve(specifier, context);
  },
  load(url, context, nextLoad) {
    if (url === 'h5-mock://state.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: `
          const listeners = new Map();
          const state = { config: {}, conn: { kind: null, connected: false } };
          export const store = {
            get(path) {
              if (!path) return state;
              return path.split('.').reduce((acc, k) => (acc && k in acc ? acc[k] : undefined), state);
            },
            set(path, val) {
              const parts = path.split('.');
              let cur = state;
              for (let i = 0; i < parts.length - 1; i += 1) {
                if (!cur[parts[i]] || typeof cur[parts[i]] !== 'object') cur[parts[i]] = {};
                cur = cur[parts[i]];
              }
              cur[parts[parts.length - 1]] = val;
              store.emit('config:changed', { path });
            },
            on(ev, fn) {
              if (!listeners.has(ev)) listeners.set(ev, new Set());
              listeners.get(ev).add(fn);
            },
            off(ev, fn) {
              listeners.get(ev)?.delete(fn);
            },
            emit(ev, data) {
              for (const fn of listeners.get(ev) || []) fn(data);
            },
          };
        `,
      };
    }
    if (url === 'h5-mock://device.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: `
          export const device = {
            send(type, payload) {
              globalThis.__h5TestSent.push({ type, payload });
              return true;
            },
          };
        `,
      };
    }
    if (url === 'h5-mock://model3d.js') {
      return {
        shortCircuit: true,
        format: 'module',
        source: 'export function createModelView(){ return { setKeyDepth(){}, setLeds(){}, setLayer(){}, dispose(){} }; }',
      };
    }
    return nextLoad(url, context);
  },
});

const katmanlar = await import('../js/page_katmanlar.js');
const oyun = await import('../js/page_oyun.js');
const aydinlatma = await import('../js/page_aydinlatma.js');

const {
  CUSTOM_PRESET_ACTIONS,
  DEFAULT_CHANNEL_MAP,
  MEDIA_KEYS,
  PRESETS,
  buildLayerHIDBytes,
  customPresetShortcut,
  fromHID,
  normalizeConfig,
  presetKey,
  resolveHIDAssignment,
  resolveKey,
  unsupportedOverBLE,
} = katmanlar;

test('Assetto Corsa preset bindings and explicit keyboard override (mirrors test_hid_task_mapping.py)', () => {
  const down = presetKey('Vites küçült', 'Assetto Corsa');
  const up = presetKey('Vites büyüt', 'Assetto Corsa');
  assert.deepEqual(down, fromHID(224, 0));
  assert.deepEqual(up, fromHID(44, 0));

  const custom = { keyCode: 11, modifiers: 2, label: 'Vites küçült' };
  assert.deepEqual(resolveKey(custom, 'Vites küçült'), fromHID(11, 2));
  assert.equal(resolveKey(custom, 'Başka görev'), null);
});

test('Every preset (13x12 = 156 tasks) resolves to an output and customPresetActions use unique F1..F12 with modifiers=7', () => {
  assert.equal(PRESETS.length, 13);
  for (const preset of PRESETS) {
    assert.equal(preset.rows.length, 12);
    assert.equal(preset.keys.length, 12);
    for (const task of preset.rows) {
      const resolved =
        resolveKey(null, task) !== null ||
        MEDIA_KEYS[task] !== undefined ||
        presetKey(task, preset.id) !== null;
      assert.equal(resolved, true, `unresolved: ${preset.id} / ${task}`);
    }
  }

  for (const [profile, tasks] of Object.entries(CUSTOM_PRESET_ACTIONS)) {
    const seen = new Set();
    for (const task of tasks) {
      const sc = customPresetShortcut(task, profile);
      assert.ok(sc, `missing suggestion for ${profile} / ${task}`);
      assert.equal(sc.modifiers, 7);
      assert.equal(seen.has(sc.keyCode), false, `duplicate keyCode in ${profile}`);
      seen.add(sc.keyCode);
    }
  }

  assert.deepEqual(presetKey('Oynat / Duraklat', 'DaVinci Resolve'), fromHID(44, 0));
});

test('unsupportedOverBLE marks only analog game profiles when BLE is active', () => {
  const bleOnlyUnsupported = [
    'Euro Truck Simulator 2',
    'Assetto Corsa',
    'Microsoft Flight Simulator',
    'Farming Simulator',
  ];
  for (const p of PRESETS) {
    assert.equal(unsupportedOverBLE(p, false), false);
    assert.equal(unsupportedOverBLE(p, true), bleOnlyUnsupported.includes(p.id));
  }
});

test('buildLayerHIDBytes encodes 192-byte layer payload with channel mapping, twoStage, Rapid Trigger, and SOCD', () => {
  const cfg = normalizeConfig({});
  for (let ch = 0; ch < 12; ch += 1) {
    cfg.calibration[ch] = { free: 2400, pressed: 1200 };
  }
  cfg.layers[0].presetID = 'Blender';
  cfg.layers[0].keys[0] = 'Taşı · G'; // G = HID 10, modifiers 0
  cfg.layers[0].keys[1] = 'Oynat / Duraklat'; // Media 0xf0
  cfg.layers[0].keyBehaviors[0].mode = 'twoStage';
  cfg.layers[0].keyBehaviors[0].secondAction = 'Kaydet · Cmd S'; // S = HID 22, Cmd = 8
  cfg.layers[0].keyBehaviors[0].secondPoint = 80;

  cfg.hall[0].mode = 'Rapid Trigger';
  cfg.hall[0].press = 8;
  cfg.hall[0].release = 6;
  cfg.hall[0].min = 10;
  cfg.hall[0].max = 90;

  cfg.layers[0].socdSettings = { enabled: true, a: 0, b: 1, follows: null };

  const res = buildLayerHIDBytes(cfg, 0);
  assert.equal(res.error, undefined);
  assert.equal(res.bytes.length, 192);
  assert.equal(res.hex.length, 384);

  const ch0 = DEFAULT_CHANNEL_MAP[0];
  const ch1 = DEFAULT_CHANNEL_MAP[1];
  const off0 = ch0 * 16;
  const off1 = ch1 * 16;

  // free=2400 (0x0960), pressed=1200 (0x04b0)
  assert.equal(res.bytes[off0] | (res.bytes[off0 + 1] << 8), 2400);
  assert.equal(res.bytes[off0 + 2] | (res.bytes[off0 + 3] << 8), 1200);
  assert.equal(res.bytes[off0 + 4], 10); // G
  assert.equal(res.bytes[off0 + 5], 0);
  assert.equal(res.bytes[off0 + 6], 50); // hall.point
  assert.equal(res.bytes[off0 + 7], 5);  // hall.hysteresis
  assert.equal(res.bytes[off0 + 8], 22); // S
  assert.equal(res.bytes[off0 + 9], 8);  // Cmd
  assert.equal(res.bytes[off0 + 10], 80); // secondPoint
  // flags: RT (0x40) | SOCD (0x80) | partner channel (ch1)
  assert.equal(res.bytes[off0 + 11], 0x40 | 0x80 | ch1);
  assert.deepEqual(Array.from(res.bytes.slice(off0 + 12, off0 + 16)), [8, 6, 10, 90]);

  assert.equal(res.bytes[off1 + 4], 0xf0); // media play/pause
  assert.equal(res.bytes[off1 + 11], 0x80 | ch0);

  // Explicit assignment validation on resolveHIDAssignment
  assert.deepEqual(resolveHIDAssignment({ keyCode: 11, modifiers: 2, label: 'Özel' }, 'Özel', ''), [11, 2]);
});

test('buildLayerHIDBytes rejects missing calibration and invalid thresholds', () => {
  const cfg = normalizeConfig({});
  cfg.layers[0].keys[4] = 'İleri · W';
  const uncalibrated = buildLayerHIDBytes(cfg, 0);
  assert.match(uncalibrated.error, /kalibrasyonunu yap/);

  cfg.calibration[DEFAULT_CHANNEL_MAP[4]] = { free: 2000, pressed: 1500 };
  cfg.layers[0].keyBehaviors[4].mode = 'twoStage';
  cfg.layers[0].keyBehaviors[4].secondAction = 'Koş · Shift';
  cfg.layers[0].keyBehaviors[4].secondPoint = 40; // <= hall point 50
  const badSecond = buildLayerHIDBytes(cfg, 0);
  assert.match(badSecond.error, /ikinci eşik ilk eşikten yüksek/);
});

test('computeJoystickPreview handles driving deadzone/steering and WASD run threshold', () => {
  const driving = { enabled: true, kind: 'driving', forward: 4, left: 1, back: 5, right: 9, deadzone: 20, runPoint: 75 };
  const inDeadzone = oyun.computeJoystickPreview(driving, { 4: 50, 1: 10, 5: 0, 9: 20 });
  assert.equal(inDeadzone.x, 0);
  assert.equal(inDeadzone.status, 'Direksiyon ortada');

  const steerRight = oyun.computeJoystickPreview(driving, { 4: 80, 1: 0, 5: 0, 9: 60 });
  assert.equal(steerRight.status, 'Sağa dönüyor');
  assert.ok(Math.abs(steerRight.x - 0.5) < 1e-9);

  const walk = { enabled: true, kind: null, forward: 4, left: 1, back: 5, right: 9, deadzone: 10, runPoint: 75 };
  assert.equal(oyun.computeJoystickPreview(walk, { 4: 80, 1: 0, 5: 0, 9: 0 }).status, 'Koşma eşiğinde');
  assert.equal(oyun.computeJoystickPreview(walk, { 4: 40, 1: 0, 5: 0, 9: 0 }).status, 'Yürüme');
});

test('buildLightingProfiles encodes effect, RGB, capped brightness, speed, and idle/colorful flags', () => {
  const cfg = normalizeConfig({});
  cfg.brightness = 40;
  cfg.lightingIdleCode = 2; // 5 dk
  cfg.layers[0].light.effect = 'Kayan ışık';
  cfg.layers[0].light.color = '#FF8010';
  cfg.layers[0].light.brightness = 85;
  cfg.layers[0].light.speed = 70;
  cfg.layers[0].light.rainbowSweep = true;
  cfg.layers[0].light.sweepColorStyle = 'tur';

  const profiles = aydinlatma.buildLightingProfiles(cfg);
  assert.equal(profiles.length, 4);
  // effect=5, R=255, G=128, B=16, cappedBrightness=40, speed=70, flags = 1 (colorful) + 4 (tur) + (2 << 3) = 21
  assert.deepEqual(profiles[0], [5, 255, 128, 16, 40, 70, 21]);
});

test('H5 defaults and normalized config pass H1 configOK / validateBackup schema checks', async () => {
  const { configOK, inspectStudioConfig } = await import('../js/config.js');
  const { createStore } = await import('../js/state.js');
  const realStore = createStore();
  const baseCfg = realStore.get('config');
  assert.equal(configOK(baseCfg), true);

  const normalized = normalizeConfig(baseCfg);
  assert.equal(configOK(normalized), true);

  const preflight = inspectStudioConfig(normalized);
  assert.equal(preflight.schema, 1);
  assert.deepEqual(preflight.unresolved, []);
});

