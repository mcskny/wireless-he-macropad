import assert from 'node:assert/strict';
import test from 'node:test';

import { configOK, createDefaultConfig } from '../js/config.js';
import { store } from '../js/state.js';
import {
  BATTERY_NOTIFICATIONS,
  POWER_MODES,
  clampPowerBrightness,
  clampPowerIdle,
  computeRateTelemetryMetrics,
  getModeDescription,
  getPacketDescription,
  isUsingBLE,
  mount,
  normalizePowerMode,
  normalizePowerState,
  unmount,
} from '../js/page_guc.js';

function createMiniDom() {
  const nodesById = new Map();

  function makeElement(tagName = 'div') {
    const listeners = new Map();
    const attrs = new Map();
    const classes = new Set();
    let _innerHTML = '';
    let _textContent = '';

    const el = {
      tagName: tagName.toUpperCase(),
      dataset: {},
      disabled: false,
      hidden: false,
      value: '',
      classList: {
        add: (...cls) => cls.forEach((c) => classes.add(c)),
        remove: (...cls) => cls.forEach((c) => classes.delete(c)),
        toggle: (c, force) => {
          if (force === undefined) {
            if (classes.has(c)) classes.delete(c);
            else classes.add(c);
          } else if (force) {
            classes.add(c);
          } else {
            classes.delete(c);
          }
        },
        contains: (c) => classes.has(c),
      },
      setAttribute(k, v) {
        attrs.set(k, String(v));
      },
      getAttribute(k) {
        return attrs.get(k) ?? null;
      },
      addEventListener(type, fn) {
        if (!listeners.has(type)) listeners.set(type, []);
        listeners.get(type).push(fn);
      },
      dispatch(type, extra = {}) {
        for (const fn of listeners.get(type) || []) {
          fn({ target: el, ...extra });
        }
      },
      get textContent() {
        return _textContent;
      },
      set textContent(v) {
        _textContent = String(v ?? '');
      },
      get innerHTML() {
        return _innerHTML;
      },
      set innerHTML(html) {
        _innerHTML = String(html ?? '');
        if (el === root) {
          rebuildFromHtml(_innerHTML);
        }
      },
      querySelector(sel) {
        if (sel.startsWith('#')) return nodesById.get(sel.slice(1)) || null;
        return null;
      },
      querySelectorAll(sel) {
        if (sel === '[data-power-mode]') return modeButtons;
        return [];
      },
    };
    return el;
  }

  const root = makeElement('div');
  let modeButtons = [];

  function rebuildFromHtml(html) {
    nodesById.clear();
    modeButtons = [];

    const rateState = makeElement('span');
    rateState.hidden = true;
    const rateBody = makeElement('div');
    const idleVal = makeElement('span');
    const brightVal = makeElement('span');
    const idleRange = makeElement('input');
    const brightRange = makeElement('input');

    const idleMatch = html.match(/id="h7-idle-range"[^>]*value="(\d+)"([^>]*disabled)?/);
    if (idleMatch) {
      idleRange.value = idleMatch[1];
      idleRange.disabled = /id="h7-idle-range"[^>]*\bdisabled\b/.test(html);
    }
    const brightMatch = html.match(/id="h7-brightness-range"[^>]*value="(\d+)"/);
    if (brightMatch) {
      brightRange.value = brightMatch[1];
    }

    nodesById.set('h7-rate-state', rateState);
    nodesById.set('h7-rate-body', rateBody);
    nodesById.set('h7-idle-val', idleVal);
    nodesById.set('h7-brightness-val', brightVal);
    nodesById.set('h7-idle-range', idleRange);
    nodesById.set('h7-brightness-range', brightRange);

    const btnRegex = /data-power-mode="([^"]+)"([^>]*)>/g;
    let m;
    while ((m = btnRegex.exec(html)) !== null) {
      const btn = makeElement('button');
      btn.dataset.powerMode = m[1];
      btn.disabled = /\bdisabled\b/.test(m[2]);
      modeButtons.push(btn);
    }
  }

  return root;
}

test('Güç modları, açıklamalar, paket boyutları ve pil bildirimleri Native.swift ile birebir', () => {
  assert.deepEqual(POWER_MODES, ['Dijital', 'Hibrit', 'Agresif']);
  assert.equal(
    getModeDescription('Dijital'),
    'Dijital algılama ile uyanma ve düşük güçte bekleme hedeflenir.',
  );
  assert.equal(
    getModeDescription('Hibrit'),
    'Dijital algılama analog beslemeyi açar; hareketsizlikte uykuya dönülür.',
  );
  assert.equal(
    getModeDescription('Agresif'),
    'Analog sensörler sürekli açık tutulur; tam veri paketi hedeflenir.',
  );

  assert.equal(getPacketDescription('Dijital'), '5 bayt');
  assert.equal(getPacketDescription('Hibrit'), '5 / 23 bayt');
  assert.equal(getPacketDescription('Agresif'), '23 bayt');
  assert.equal(getPacketDescription('Bilinmeyen'), '5 / 23 bayt');

  assert.deepEqual(BATTERY_NOTIFICATIONS, [
    { threshold: 50, detail: '6 LED uyarısı' },
    { threshold: 25, detail: '3 LED · parlaklık sınırı' },
    { threshold: 15, detail: 'Katman LED uyarısı' },
    { threshold: 5, detail: 'Kritik kapanma' },
  ]);
});

test('Sınırlandırma ve normalizePowerState configOK kurallarına uyar', () => {
  assert.equal(normalizePowerMode('Dijital'), 'Dijital');
  assert.equal(normalizePowerMode('Geçersiz'), 'Hibrit');

  assert.equal(clampPowerIdle(0), 1);
  assert.equal(clampPowerIdle(300), 240);
  assert.equal(clampPowerIdle(42.6), 43);
  assert.equal(clampPowerIdle(Number.NaN), 15);

  assert.equal(clampPowerBrightness(-10), 0);
  assert.equal(clampPowerBrightness(150), 100);
  assert.equal(clampPowerBrightness(74.4), 74);
  assert.equal(clampPowerBrightness(undefined), 60);

  const normalized = normalizePowerState({ mode: 'Agresif', idle: 500, brightness: -5 });
  assert.deepEqual(normalized, { mode: 'Agresif', idle: 240, brightness: 0 });

  const cfg = createDefaultConfig();
  Object.assign(cfg, normalized);
  assert.equal(configOK(cfg), true);
});

test('isUsingBLE ve computeRateTelemetryMetrics doğru çalışır', () => {
  assert.equal(isUsingBLE(null), false);
  assert.equal(isUsingBLE({ kind: 'ble', connected: false }), false);
  assert.equal(isUsingBLE({ kind: 'serial', connected: true }), false);
  assert.equal(isUsingBLE({ kind: 'ble', connected: true }), true);

  assert.deepEqual(computeRateTelemetryMetrics(null, null), {
    present: false,
    valid: false,
    active: null,
  });

  assert.deepEqual(computeRateTelemetryMetrics({ active: false, stats_valid: false }, null), {
    present: true,
    valid: false,
    active: false,
  });

  const activeMetrics = computeRateTelemetryMetrics(
    {
      active: true,
      app_open: false,
      gate_enabled: true,
      stats_valid: true,
      scans: 1000,
      submitted: 995,
      interval_ms: 1000,
      gate_on_us: 750000,
    },
    { rx: 990, sequence_gaps: 2 },
  );
  assert.equal(activeMetrics.valid, true);
  assert.equal(activeMetrics.scanRate, 1000);
  assert.equal(activeMetrics.scanTarget, 1000);
  assert.equal(activeMetrics.sendRate, 995);
  assert.equal(activeMetrics.sendTarget, 1000);
  assert.equal(activeMetrics.rxText, '~990 / s');
  assert.equal(activeMetrics.gapsText, '2');
  assert.equal(activeMetrics.gatePercent, 75);

  const idleAppClosed = computeRateTelemetryMetrics(
    {
      active: false,
      app_open: false,
      gate_enabled: false,
      stats_valid: true,
      scans: 100,
      submitted: 10,
      interval_ms: 1000,
      gate_on_us: 100000,
    },
    null,
  );
  assert.equal(idleAppClosed.scanTarget, 100);
  assert.equal(idleAppClosed.sendTarget, 10);
  assert.equal(idleAppClosed.rxText, '—');
  assert.equal(idleAppClosed.gapsText, '—');
  assert.equal(idleAppClosed.gatePercent, null);
});

test('mount/unmount yaşam döngüsü, config güncellemeleri, BLE kilidi ve telemetri olayları', () => {
  const prevDoc = globalThis.document;
  globalThis.document = undefined;

  try {
    store.set('config', createDefaultConfig());
    store.emit('conn:status', { kind: null, connected: false, info: 'Bağlı değil' });

    const root = createMiniDom();
    mount(root);

    assert.match(root.innerHTML, /Canlı hız ve güç durumu/);
    assert.match(root.innerHTML, /Güç davranışı/);
    assert.match(root.innerHTML, /Planlanan sistem/);
    assert.match(root.innerHTML, /PİL BİLDİRİMLERİ/);
    assert.match(root.innerHTML, /5 \/ 23 bayt/);
    assert.match(root.querySelector('#h7-rate-body').innerHTML, /Kartın hız bilgisi bekleniyor\./);

    // Mod seçimi -> Agresif
    const agresifBtn = root.querySelectorAll('[data-power-mode]').find((b) => b.dataset.powerMode === 'Agresif');
    agresifBtn.dispatch('click');
    assert.equal(store.get('config.mode'), 'Agresif');
    assert.match(root.innerHTML, /Agresif mod/);
    assert.match(root.innerHTML, /23 bayt/);

    // Sürgü güncellemeleri (idle ve brightness)
    const idleRange = root.querySelector('#h7-idle-range');
    idleRange.value = '45';
    idleRange.dispatch('input');
    assert.equal(store.get('config.idle'), 45);
    assert.equal(root.querySelector('#h7-idle-val').textContent, '45 dk');

    const brightRange = root.querySelector('#h7-brightness-range');
    brightRange.value = '85';
    brightRange.dispatch('input');
    assert.equal(store.get('config.brightness'), 85);
    assert.equal(root.querySelector('#h7-brightness-val').textContent, '85%');

    // Seri bağlantıda hız ve köprü telemetrisi
    store.emit('conn:status', { kind: 'serial', connected: true, info: 'COM4' });
    store.emit('device:event', {
      type: 'rate_status',
      rate_status: {
        active: true,
        app_open: true,
        gate_enabled: true,
        stats_valid: true,
        scans: 980,
        submitted: 970,
        interval_ms: 1000,
        gate_on_us: 642000,
      },
    });
    store.emit('device:event', {
      type: 'bridge_status',
      bridge_status: { rx: 965, sequence_gaps: 1 },
    });

    assert.equal(root.querySelector('#h7-rate-state').textContent, 'AKTİF');
    const rateHtml = root.querySelector('#h7-rate-body').innerHTML;
    assert.match(rateHtml, /980 Hz/);
    assert.match(rateHtml, /970 Hz/);
    assert.match(rateHtml, /~965 \/ s/);
    assert.match(rateHtml, /Komutlanan analog besleme/);
    assert.match(rateHtml, /64\.2%/);

    // BLE modunda mod ve idle kilitlenir, parlaklık açık kalır, hız kartı sıfırlanır
    store.emit('conn:status', { kind: 'ble', connected: true, info: 'BLE' });
    assert.equal(root.querySelector('#h7-idle-range').disabled, true);
    assert.equal(root.querySelectorAll('[data-power-mode]').every((b) => b.disabled), true);
    assert.equal(root.querySelector('#h7-brightness-range').disabled, false);
    assert.match(root.querySelector('#h7-rate-body').innerHTML, /Kartın hız bilgisi bekleniyor\./);

    // BLE'de mod butonuna tıklama config.mode'u değiştirmemeli
    const dijitalBtn = root.querySelectorAll('[data-power-mode]').find((b) => b.dataset.powerMode === 'Dijital');
    dijitalBtn.dispatch('click');
    assert.equal(store.get('config.mode'), 'Agresif');

    unmount();
    assert.equal(root.innerHTML, '');
  } finally {
    globalThis.document = prevDoc;
  }
});
