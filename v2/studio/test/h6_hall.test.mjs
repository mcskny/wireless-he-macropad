import assert from 'node:assert/strict';
import test from 'node:test';

import {
  HALL_FIELDS,
  HALL_MODES,
  applyHallFieldUpdate,
  clampHallField,
  clampKeyIndex,
  computeHallPreview,
  copyHallSettingsToAll,
  mount,
  normalizeHallArray,
  unmount,
} from '../js/page_hall.js';
import { configOK, createDefaultConfig, hallOK } from '../js/config.js';
import { store } from '../js/state.js';

test('HALL_MODES ve HALL_FIELDS Native.swift sınırlarıyla birebir eşleşir', () => {
  assert.deepEqual(HALL_MODES, ['Geleneksel', 'Rapid Trigger']);
  const byKey = Object.fromEntries(HALL_FIELDS.map((f) => [f.key, f]));
  assert.deepEqual([byKey.point.min, byKey.point.max], [0, 100]);
  assert.deepEqual([byKey.hysteresis.min, byKey.hysteresis.max], [0, 50]);
  assert.deepEqual([byKey.press.min, byKey.press.max], [1, 100]);
  assert.deepEqual([byKey.release.min, byKey.release.max], [1, 100]);
  assert.deepEqual([byKey.min.min, byKey.min.max], [0, 99]);
  assert.deepEqual([byKey.max.min, byKey.max.max], [1, 100]);
});

test('clampKeyIndex ve clampHallField geçersiz değerleri sınırlar', () => {
  assert.equal(clampKeyIndex(0), 0);
  assert.equal(clampKeyIndex(11), 11);
  assert.equal(clampKeyIndex(-1), 4);
  assert.equal(clampKeyIndex(12), 4);
  assert.equal(clampKeyIndex(NaN), 4);

  assert.equal(clampHallField('hysteresis', 80), 50);
  assert.equal(clampHallField('hysteresis', -5), 0);
  assert.equal(clampHallField('press', 0), 1);
  assert.equal(clampHallField('min', 100), 99);
  assert.equal(clampHallField('max', 0), 1);
  assert.equal(clampHallField('point', 42.6), 43);
});

test('normalizeHallArray 12 elemanlı geçerli HallConfig dizisi üretir', () => {
  const empty = normalizeHallArray(null);
  assert.equal(empty.length, 12);
  assert.equal(empty.every(hallOK), true);

  const partial = Array.from({ length: 12 }, (_, i) => (
    i === 2 ? { mode: 'Bilinmeyen', point: 150, min: 99, max: 0 } : { point: 30 + i }
  ));
  const normalized = normalizeHallArray(partial);
  assert.equal(normalized[2].mode, 'Geleneksel');
  assert.equal(normalized[2].point, 100);
  assert.equal(normalized[2].min, 99);
  assert.equal(normalized[2].max, 1);
  assert.equal(normalized[5].point, 35);
  assert.equal(normalized.every(hallOK), true);
});

test('applyHallFieldUpdate tek tuş ve tüm tuşlar modunda doğru çalışır', () => {
  const base = normalizeHallArray(null);
  base[1].point = 25;
  base[3].hysteresis = 12;

  const single = applyHallFieldUpdate(base, 1, false, 'mode', 'Rapid Trigger');
  assert.equal(single[1].mode, 'Rapid Trigger');
  assert.equal(single[0].mode, 'Geleneksel');
  assert.equal(single[1].point, 25);

  const all = applyHallFieldUpdate(single, 1, true, 'press', 18);
  assert.equal(all.every((h) => h.press === 18), true);
  // Diğer alanlar tuş bazında korunmalı
  assert.equal(all[1].mode, 'Rapid Trigger');
  assert.equal(all[0].mode, 'Geleneksel');
  assert.equal(all[3].hysteresis, 12);
});

test('copyHallSettingsToAll tüm 12 tuşa bağımsız kopyalar ve geri alma anlık görüntüsü döndürür', () => {
  const base = normalizeHallArray(null);
  base[4] = { mode: 'Rapid Trigger', point: 32, hysteresis: 4, press: 7, release: 9, min: 10, max: 90 };
  base[0].point = 77;

  const { previousHall, nextHall } = copyHallSettingsToAll(base, 4);
  assert.equal(previousHall[0].point, 77);
  assert.equal(previousHall[4].point, 32);
  assert.equal(nextHall.every((h) => h.point === 32 && h.mode === 'Rapid Trigger' && h.release === 9), true);

  // Kopyalanan nesneler birbirinden bağımsız olmalı
  nextHall[0].point = 60;
  assert.equal(nextHall[1].point, 32);

  const cfg = createDefaultConfig();
  cfg.hall = nextHall;
  assert.equal(configOK(cfg), true);
});

test('computeHallPreview eşik karşılaştırmasını ve kapsül yüksekliğini hesaplar', () => {
  const hall = { point: 50 };
  const below = computeHallPreview(hall, 35);
  assert.equal(below.above, false);
  assert.equal(below.statusText, 'Eşiğin altında');
  assert.equal(below.barHeightPx, 63);

  const exact = computeHallPreview(hall, 50);
  assert.equal(exact.above, true);
  assert.equal(exact.statusText, 'Eşiğin üzerinde');
  assert.equal(exact.barHeightPx, 90);

  const zero = computeHallPreview(hall, 0);
  assert.equal(zero.barHeightPx, 4);

  const full = computeHallPreview(hall, 100);
  assert.equal(full.barHeightPx, 180);
});

test('mount ve unmount temel DOM yaşam döngüsü ve metinler', () => {
  const prevDoc = globalThis.document;
  const fakeStyleTarget = { appendChild() {} };
  const fakeDoc = {
    head: fakeStyleTarget,
    getElementById() { return null; },
    createElement(tag) {
      return { tagName: tag.toUpperCase(), id: '', textContent: '' };
    },
  };
  globalThis.document = fakeDoc;

  const fakeRoot = {
    _html: '',
    set innerHTML(v) { this._html = v; },
    get innerHTML() { return this._html; },
    querySelector() { return null; },
    querySelectorAll() { return []; },
  };

  try {
    store.set('selected', 4);
    mount(fakeRoot);
    assert.match(fakeRoot.innerHTML, /Tetikleme ayarları/);
    assert.match(fakeRoot.innerHTML, /Yazdır ile seçili katmanın görevlerine kaydedilir/);
    assert.match(fakeRoot.innerHTML, /Seçili tuş/);
    assert.match(fakeRoot.innerHTML, /Tüm tuşlar/);
    assert.match(fakeRoot.innerHTML, /RAPID TRIGGER/);
    assert.match(fakeRoot.innerHTML, /Seçili tuşun tüm ayarlarını 12 tuşa kopyala/);
    assert.match(fakeRoot.innerHTML, /Hareket önizlemesi/);
    assert.match(fakeRoot.innerHTML, /KEY 4/);
    assert.match(fakeRoot.innerHTML, /Aktivasyon {2}· {2}%50/);
    assert.match(fakeRoot.innerHTML, /Eşiğin altında/);
    unmount();
    assert.equal(fakeRoot.innerHTML, '');
  } finally {
    globalThis.document = prevDoc;
  }
});
