import assert from 'node:assert/strict';
import test from 'node:test';
import {
  TEST_CHANNEL_FOR_KEY,
  buildBackupPayload,
  configOK,
  createDefaultConfig,
  inspectStudioConfig,
  migrateLegacyGame,
  parseBackupJSON,
  stringifySortedJSON,
  validateBackup,
} from '../js/config.js';
import { STORAGE_KEYS, createStore, store } from '../js/state.js';

function makeMockStorage() {
  const map = new Map();
  return {
    getItem: (k) => (map.has(k) ? map.get(k) : null),
    setItem: (k, v) => map.set(k, String(v)),
    removeItem: (k) => map.delete(k),
    dump: () => map,
  };
}

test('varsayılan Config şeması Native.swift ile birebir eşleşir', () => {
  const cfg = createDefaultConfig();
  assert.equal(cfg.layers.length, 4);
  assert.equal(cfg.hall.length, 12);
  assert.equal(cfg.calibration.length, 12);
  assert.equal(cfg.layers[0].name, 'Layer 1');
  assert.equal(cfg.layers[3].name, 'Layer 4');
  assert.equal(cfg.layers[0].light.effect, 'Sabit');
  assert.equal(cfg.layers[0].light.color, '#A6F0CA');
  assert.equal(cfg.hall[0].mode, 'Geleneksel');
  assert.equal(cfg.mode, 'Hibrit');
  assert.equal(cfg.idle, 15);
  assert.equal(cfg.brightness, 60);
  assert.deepEqual(TEST_CHANNEL_FOR_KEY, [1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11]);
  assert.equal(configOK(cfg), true);
});

test('StudioBackup oluşturma, sıralı JSON ve geri yükleme doğrulaması', () => {
  const cfg = createDefaultConfig();
  cfg.layers[0].keys[0] = 'Kopyala';
  cfg.testChannelMap = [...TEST_CHANNEL_FOR_KEY];
  cfg.responseCurves = Array(12).fill(1.2);

  const backup = buildBackupPayload({
    config: cfg,
    profiles: [{ id: '11111111-1111-1111-1111-111111111111', name: 'Özel', layer: cfg.layers[0] }],
    game: { 'game-w': 4, 'game-deadzone': 12 },
    preferences: { 'studio-appearance': 'dark', 'studio-start-page': 'Katmanlar' },
    customColors: ['#A6F0CA', '#FF5500'],
  });

  assert.equal(validateBackup(backup), true);
  const text = stringifySortedJSON(backup);
  const parsed = parseBackupJSON(text);
  assert.equal(parsed.version, 1);
  assert.equal(parsed.config.layers[0].keys[0], 'Kopyala');

  // Geçersiz durumlar reddedilmeli
  const badColor = structuredClone(backup);
  badColor.config.layers[0].light.color = 'red';
  assert.equal(validateBackup(badColor), false);

  const badCurve = structuredClone(backup);
  badCurve.config.responseCurves[0] = 3.0;
  assert.equal(validateBackup(badCurve), false);

  const badMap = structuredClone(backup);
  badMap.config.testChannelMap[1] = badMap.config.testChannelMap[0];
  assert.equal(validateBackup(badMap), false);

  // Yalnızca Config dosyası tam yedek olarak kabul edilmemeli
  assert.throws(() => parseBackupJSON(JSON.stringify(cfg)), /yalnızca Config taslağıdır/);
});

test('inspectStudioConfig validate_studio_config.py kurallarıyla eşleşir', () => {
  const cfg = createDefaultConfig();
  const emptyRes = inspectStudioConfig(cfg);
  assert.deepEqual(emptyRes, {
    schema: 1,
    structured_keyboard_actions: 0,
    unresolved: [],
    device_write_supported: false,
    note: 'Read-only preflight; this is not a complete device configuration.',
  });

  cfg.layers[0].keys[0] = 'Kaydet · Cmd S';
  cfg.layers[0].keys[1] = 'Kopyala';
  cfg.layers[0].keyBehaviors = Array.from({ length: 12 }, () => ({
    mode: 'normal',
    secondAction: '',
    secondPoint: 75,
  }));
  cfg.layers[0].keyBehaviors[0].primaryKey = { keyCode: 22, modifiers: 8, label: 'Kaydet · Cmd S' };
  cfg.layers[0].keyBehaviors[1].primaryKey = { keyCode: 2, modifiers: 0, label: 'Kopyala' };

  const res = inspectStudioConfig({ version: 1, config: cfg });
  assert.equal(res.structured_keyboard_actions, 1);
  assert.equal(res.unresolved.length, 1);
  assert.match(res.unresolved[0], /Layer 1, KEY 1, primaryKey: unsupported HID key or modifiers/);
});

test('migrateLegacyGame katmanlara game ve socdSettings taşır', () => {
  const cfg = createDefaultConfig();
  const migrated = migrateLegacyGame(cfg, { 'game-w': 2, 'game-deadzone': 18, 'game-run': 80 });
  assert.equal(migrated.layers[0].game.forward, 2);
  assert.equal(migrated.layers[0].game.deadzone, 18);
  assert.equal(migrated.layers[0].game.runPoint, 80);
  assert.equal(migrated.layers[0].socdSettings.enabled, false);
});

test('state.js get/set, olay yayımı ve localStorage kalıcılığı', () => {
  const storage = makeMockStorage();
  const s1 = createStore(storage);

  let changedEvent = null;
  const onChanged = (ev) => {
    changedEvent = ev;
  };
  s1.on('config:changed', onChanged);

  s1.set('config.layers.0.name', 'Tasarım');
  assert.equal(s1.get('config.layers.0.name'), 'Tasarım');
  assert.deepEqual(changedEvent, { path: 'config.layers.0.name' });

  // Dinleyici kaldırma
  s1.off('config:changed', onChanged);
  changedEvent = null;
  s1.set('config.brightness', 80);
  assert.equal(changedEvent, null);

  // Kalıcılık kontrolü
  const s2 = createStore(storage);
  assert.equal(s2.get('config.layers.0.name'), 'Tasarım');
  assert.equal(s2.get('config.brightness'), 80);
  assert.ok(storage.getItem(STORAGE_KEYS.CONFIG));

  // conn:status ve page:change olayları
  let lastConn = null;
  s2.on('conn:status', (d) => {
    lastConn = d;
  });
  s2.emit('conn:status', { kind: 'serial', connected: true, info: 'COM3' });
  assert.deepEqual(lastConn, { kind: 'serial', connected: true, info: 'COM3' });
  assert.equal(s2.get('conn.kind'), 'serial');

  let lastPage = null;
  s2.on('page:change', (d) => {
    lastPage = d;
  });
  s2.set('page', 'Özellikler');
  assert.deepEqual(lastPage, { page: 'Özellikler' });

  // Global singleton store mevcut olmalı
  assert.equal(typeof store.get, 'function');
  assert.equal(typeof store.set, 'function');
  assert.equal(typeof store.on, 'function');
  assert.equal(typeof store.off, 'function');
  assert.equal(typeof store.emit, 'function');
});
