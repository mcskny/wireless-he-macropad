import assert from 'node:assert/strict';
import test from 'node:test';

import { configOK, createDefaultConfig } from '../js/config.js';
import { store } from '../js/state.js';
import {
  buildUpdatedLayersWithSocd,
  clampAxisValue,
  clampKeyIndex,
  getJoystickAxesState,
  getLayerSocd,
  mount,
  normalizeAdvancedConfig,
  unmount,
} from '../js/page_gelismis.js';

function makeMockHost() {
  const listeners = new Map();
  let html = '';

  function createControl(id, attrs = {}) {
    const ctrlListeners = new Map();
    return {
      id,
      dataset: attrs.dataset || {},
      checked: Boolean(attrs.checked),
      value: attrs.value ?? '',
      addEventListener(type, fn) {
        if (!ctrlListeners.has(type)) ctrlListeners.set(type, []);
        ctrlListeners.get(type).push(fn);
      },
      trigger(type, eventPatch = {}) {
        for (const fn of ctrlListeners.get(type) || []) {
          fn({ target: this, ...eventPatch });
        }
      },
    };
  }

  let controls = {};

  function rebuildControls() {
    controls = {
      '#h8-socd-enabled': createControl('h8-socd-enabled', {
        checked: /id="h8-socd-enabled"[^>]*checked/.test(html),
      }),
      '#h8-socd-a': createControl('h8-socd-a'),
      '#h8-socd-b': createControl('h8-socd-b'),
      '#h8-joy-xm': createControl('h8-joy-xm'),
      '#h8-joy-xp': createControl('h8-joy-xp'),
      '#h8-joy-ym': createControl('h8-joy-ym'),
      '#h8-joy-yp': createControl('h8-joy-yp'),
      '#h8-macro-editor': createControl('h8-macro-editor'),
      '#h8-export-config': createControl('h8-export-config'),
    };
  }

  return {
    get innerHTML() {
      return html;
    },
    set innerHTML(val) {
      html = String(val);
      rebuildControls();
    },
    querySelector(sel) {
      return controls[sel] || null;
    },
    querySelectorAll(sel) {
      if (sel === '[data-adv-layer]') {
        return [0, 1, 2, 3].map((i) => createControl(`layer-${i}`, { dataset: { advLayer: String(i) } }));
      }
      return [];
    },
    control(sel) {
      return controls[sel];
    },
    listeners,
  };
}

test('clampKeyIndex ve clampAxisValue sınır kontrolleri', () => {
  assert.equal(clampKeyIndex(0, 5), 0);
  assert.equal(clampKeyIndex(11, 5), 11);
  assert.equal(clampKeyIndex(-1, 5), 5);
  assert.equal(clampKeyIndex(12, 5), 5);
  assert.equal(clampKeyIndex('3', 0), 3);

  assert.equal(clampAxisValue(0, 2), 0);
  assert.equal(clampAxisValue(12, 2), 12);
  assert.equal(clampAxisValue(13, 2), 2);
  assert.equal(clampAxisValue(-1, 2), 2);
});

test('normalizeAdvancedConfig eksik ve geçersiz alanları varsayılana tamamlar', () => {
  const norm = normalizeAdvancedConfig({
    socd: 1,
    socdA: 99,
    socdB: 4,
    joyXM: 3,
    joyXP: 99,
    joyYM: '7',
    joyYP: null,
    macro: 123,
  });

  assert.equal(norm.socd, true);
  assert.equal(norm.socdA, 0);
  assert.equal(norm.socdB, 4);
  assert.equal(norm.joyXM, 3);
  assert.equal(norm.joyXP, 0);
  assert.equal(norm.joyYM, 7);
  assert.equal(norm.joyYP, 0);
  assert.equal(norm.macro, '');
});

test('getLayerSocd ve buildUpdatedLayersWithSocd Native.swift davranışıyla eşleşir', () => {
  const cfg = createDefaultConfig();
  cfg.socd = true;
  cfg.socdA = 2;
  cfg.socdB = 5;

  // Katmanda socdSettings yoksa genel config.socd/socdA/socdB kullanılır
  assert.deepEqual(getLayerSocd(cfg, 0), { enabled: true, a: 2, b: 5, follows: null });

  // follows='ad' varken enabled açılıp kapatılırsa follows korunur
  cfg.layers[1].socdSettings = { enabled: false, a: 1, b: 9, follows: 'ad' };
  const toggleRes = buildUpdatedLayersWithSocd(cfg, 1, { enabled: true });
  assert.deepEqual(toggleRes.nextSocd, { enabled: true, a: 1, b: 9, follows: 'ad' });

  // a veya b elle değiştirildiğinde follows null olur
  const cfgWithUpdated = { ...cfg, layers: toggleRes.nextLayers };
  const keyRes = buildUpdatedLayersWithSocd(cfgWithUpdated, 1, { a: 4 });
  assert.deepEqual(keyRes.nextSocd, { enabled: true, a: 4, b: 9, follows: null });

  // Üretilen config Config şema doğrulamasından geçer
  const nextCfg = { ...cfg, layers: keyRes.nextLayers };
  assert.equal(configOK(nextCfg), true);
});

test('getJoystickAxesState oyun modu açık/kapalı durumlarını doğru yansıtır', () => {
  const cfg = createDefaultConfig();
  cfg.joyXM = 2;
  cfg.joyXP = 6;
  cfg.joyYM = 0;
  cfg.joyYP = 12;

  cfg.layers[0].game = {
    enabled: false,
    forward: 4,
    left: 1,
    back: 5,
    right: 9,
    deadzone: 10,
    runPoint: 75,
  };

  assert.deepEqual(getJoystickAxesState(cfg, 0), {
    gameEnabled: false,
    joyXM: 2,
    joyXP: 6,
    joyYM: 0,
    joyYP: 12,
  });

  // Oyun modu açıkken katmanın yönleri +1 olarak gösterilir
  cfg.layers[0].game.enabled = true;
  assert.deepEqual(getJoystickAxesState(cfg, 0), {
    gameEnabled: true,
    joyXM: 2, // left(1) + 1
    joyXP: 10, // right(9) + 1
    joyYM: 6, // back(5) + 1
    joyYP: 5, // forward(4) + 1
  });
});

test('mount/unmount Türkçe metinleri, SOCD uyarısını, BLE kilidini ve store güncellemelerini yönetir', () => {
  const initialCfg = createDefaultConfig();
  store.set('config', initialCfg);
  store.set('layer', 0);
  store.emit('conn:status', { kind: null, connected: false });

  const host = makeMockHost();
  mount(host);

  assert.match(host.innerHTML, /Snap Tap \/ SOCD/);
  assert.match(host.innerHTML, /Joystick eksenleri/);
  assert.match(host.innerHTML, /Oyun modu kapalı · genel taslak/);
  assert.match(host.innerHTML, /Makro taslağı/);
  assert.match(host.innerHTML, /Demo taslağı/);
  assert.match(host.innerHTML, /Taslağı JSON olarak dışa aktar…/);
  assert.doesNotMatch(host.innerHTML, /İki farklı tuş seç\./);

  // SOCD etkin + aynı tuşlar seçilince uyarı görünmeli
  host.control('#h8-socd-enabled').checked = true;
  host.control('#h8-socd-enabled').trigger('change');
  host.control('#h8-socd-b').value = '0';
  host.control('#h8-socd-b').trigger('change');
  assert.match(host.innerHTML, /İki farklı tuş seç\./);

  // Makro girişi store'u güncellemeli
  host.control('#h8-macro-editor').value = 'W -> bekle 20ms -> Space';
  host.control('#h8-macro-editor').trigger('input');
  assert.equal(store.get('config.macro'), 'W -> bekle 20ms -> Space');

  // Joystick ekseni güncelleme
  host.control('#h8-joy-xm').value = '4';
  host.control('#h8-joy-xm').trigger('change');
  assert.equal(store.get('config.joyXM'), 4);

  // Oyun modu açıkken yönlerin kilitlendiğini ve genel taslağın korunduğunu doğrula
  const withGameCfg = createDefaultConfig();
  withGameCfg.joyXM = 4;
  withGameCfg.layers[0].game = {
    enabled: true,
    forward: 4,
    left: 1,
    back: 5,
    right: 9,
    deadzone: 10,
    runPoint: 75,
  };
  store.set('config', withGameCfg);
  assert.match(host.innerHTML, /Seçili katmanın oyun yönleri kullanılıyor/);
  assert.match(host.innerHTML, /Yönleri Oyun profili bölümünden değiştir\. Genel eksen taslağı oyun modu kapanınca korunur\./);
  assert.match(host.innerHTML, /id="h8-joy-xm" disabled/);
  assert.equal(store.get('config.joyXM'), 4);

  // BLE bağlantısında Joystick eksenleri ve Makro taslağı devre dışı kalmalı
  store.emit('conn:status', { kind: 'ble', connected: true, info: 'BLE' });
  assert.match(host.innerHTML, /class="h5-card h8-card-disabled"/);
  assert.match(host.innerHTML, /id="h8-macro-editor"[^>]*disabled/);

  unmount();
  assert.equal(host.innerHTML, '');

  // Temiz başlangıç durumuna döndür
  store.emit('conn:status', { kind: null, connected: false });
  store.set('config', createDefaultConfig());
});
