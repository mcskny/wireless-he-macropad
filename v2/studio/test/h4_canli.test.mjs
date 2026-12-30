import assert from 'node:assert/strict';
import test from 'node:test';

import {
  DEFAULT_HALL_CONFIG,
  LocalSOCD,
  LocalTrigger,
  PHYSICAL_ORDER,
  SensorMath,
  SessionRecorder,
  TEST_CHANNEL_FOR_KEY,
  computeEstimatedDepth,
  computeLedColors,
  evaluateFreeCapture,
  evaluateNoiseCapture,
  evaluatePressedCapture,
  getResponseCurve,
  isWizardAllReleased,
  resolveChannelMap,
  swapChannelMapping,
} from '../js/page_canli.js';
import { computeChartGeometry } from '../js/charts.js';

function near(value, expected, eps = 1e-5) {
  return value !== null && value !== undefined && Math.abs(value - expected) < eps;
}

test('SensorMath.percent: test_sensor_logic.py ile birebir vakalar', () => {
  assert.ok(near(SensorMath.percent(1900, 1900, 700, 1), 0));
  assert.ok(near(SensorMath.percent(700, 1900, 700, 1), 100));
  assert.ok(near(SensorMath.percent(1300, 1900, 700, 1), 50));
  assert.ok(near(SensorMath.percent(1300, 1900, 700, 2), 25));
  assert.ok(near(SensorMath.percent(1300, 700, 1900, 1), 50));
  assert.equal(SensorMath.percent(100, 100, 95, 1), null);
  assert.equal(SensorMath.percent(100, 100, 0, 0), null);
  assert.equal(SensorMath.percent(100, 100, 0, 2.6), null);
  assert.equal(SensorMath.percent(100, 100, 0, 0.39), null);
});

test('LocalTrigger: Geleneksel ve Rapid Trigger (test_sensor_logic.py vakaları)', () => {
  const h = { ...DEFAULT_HALL_CONFIG };
  const normal = new LocalTrigger();
  assert.equal(normal.update(49, h), false);
  assert.equal(normal.update(51, h), true);
  assert.equal(normal.update(47, h), true);
  assert.equal(normal.update(44, h), false);

  const rtCfg = { ...h, mode: 'Rapid Trigger', min: 5, max: 95, press: 5, release: 5 };
  const rt = new LocalTrigger();
  assert.equal(rt.update(0, rtCfg), false);
  assert.equal(rt.update(20, rtCfg), true);
  assert.equal(rt.update(50, rtCfg), true);
  assert.equal(rt.update(44, rtCfg), false);
  assert.equal(rt.update(40, rtCfg), false);
  assert.equal(rt.update(46, rtCfg), true);
  assert.equal(rt.update(2, rtCfg), false);
  assert.equal(rt.update(98, rtCfg), true);
});

test('LocalSOCD: son basılana öncelik ve eşzamanlı nötr (test_sensor_logic.py vakaları)', () => {
  const socd = new LocalSOCD();
  let pair = [true, false];
  socd.resolve(pair, [false, false], 0, 1);
  assert.deepEqual(pair, [true, false]);

  pair = [true, true];
  socd.resolve(pair, [true, false], 0, 1);
  assert.deepEqual(pair, [false, true]);

  pair = [true, false];
  socd.resolve(pair, [true, true], 0, 1);
  assert.deepEqual(pair, [true, false]);

  const tie = new LocalSOCD();
  pair = [true, true];
  tie.resolve(pair, [false, false], 0, 1);
  assert.deepEqual(pair, [false, false]);
});

test('Tuş haritası (KEY0..11 sütun sırası) ve kanal eşleme değişimi', () => {
  assert.deepEqual(TEST_CHANNEL_FOR_KEY, [1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11]);
  assert.deepEqual(PHYSICAL_ORDER, [0, 4, 8, 1, 5, 9, 2, 6, 10, 3, 7, 11]);

  const defMap = resolveChannelMap(null);
  assert.deepEqual(defMap, TEST_CHANNEL_FOR_KEY);
  assert.deepEqual(resolveChannelMap([0, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]), TEST_CHANNEL_FOR_KEY);

  // KEY 0 normalde kanal 1; kanal 4'ü KEY 0'a atayınca KEY 5 (kanal 4) ile yer değiştirmeli
  const swapped = swapChannelMapping(defMap, 4, 0);
  assert.equal(swapped[0], 4);
  assert.equal(swapped[5], 1);
  assert.equal(new Set(swapped).size, 12);

  // Tepki eğrisi kanal indeksinden okunur ve 0.4..2.5 arasına sınırlandırılır
  const cfg = { responseCurves: [1.5, 1, 1, 1, 0.2, 3.0, 1, 1, 1, 1, 1, 1] };
  assert.equal(getResponseCurve(cfg, 4, defMap), 1.5); // KEY 4 -> ADC 0 -> 1.5
  assert.equal(getResponseCurve(cfg, 5, defMap), 0.4); // KEY 5 -> ADC 4 -> clamp(0.2)=0.4
  assert.equal(getResponseCurve(cfg, 9, defMap), 2.5); // KEY 9 -> ADC 5 -> clamp(3.0)=2.5
});

test('Kalibrasyon yakalama ve gürültü değerlendirmesi', () => {
  // Yetersiz örnek reddi
  assert.equal(evaluateFreeCapture([[1900, 1900]]).ok, false);

  // Kararlı serbest ölçüm
  const freeSamples = Array.from({ length: 8 }, (_, k) =>
    Array.from({ length: 12 }, () => 1900 + (k % 3)),
  );
  const freeRes = evaluateFreeCapture(freeSamples);
  assert.equal(freeRes.ok, true);
  assert.equal(freeRes.means[0], 1901);

  // Aşırı değişken serbest ölçüm (>50) reddi
  const noisyFree = freeSamples.map((s) => [...s]);
  noisyFree[0][2] = 1800;
  assert.equal(evaluateFreeCapture(noisyFree).ok, false);

  // Basılı ölçüm: yeterli fark (>=30) ve kararlı (span <= 50)
  const pressedSamples = Array.from({ length: 8 }, () =>
    Array.from({ length: 12 }, (_, ch) => (ch === 3 ? 720 : 1900)),
  );
  const okPress = evaluatePressedCapture(pressedSamples, 3, 1900);
  assert.equal(okPress.ok, true);
  assert.equal(okPress.value, 720);

  // Çok küçük aralık (<30) reddi
  const tinySamples = Array.from({ length: 8 }, () =>
    Array.from({ length: 12 }, () => 1885),
  );
  assert.equal(evaluatePressedCapture(tinySamples, 3, 1900).ok, false);

  // Gürültü hesaplama: Δ ve σ
  const noiseSamples = [
    Array(12).fill(100),
    Array(12).fill(100),
    Array(12).fill(102),
    Array(12).fill(102),
    Array(12).fill(101),
  ];
  const nr = evaluateNoiseCapture(noiseSamples, 5.0);
  assert.equal(nr.ok, true);
  assert.equal(nr.spans[0], 2);
  assert.ok(nr.deviations[0] > 0.7 && nr.deviations[0] < 1.0);

  // Sihirbaz kaydetme öncesi tüm tuşların serbeste dönmesi kontrolü
  const freeAll = Array(12).fill(1900);
  const pressedAll = Array(12).fill(700);
  assert.equal(isWizardAllReleased(Array(12).fill(1890), freeAll, pressedAll), true);
  const stillHeld = Array(12).fill(1900);
  stillHeld[4] = 1200;
  assert.equal(isWizardAllReleased(stillHeld, freeAll, pressedAll), false);

  // Yaklaşık derinlik (kalibrasyonsuz önizleme)
  assert.equal(computeEstimatedDepth(1900, 50), null);
  assert.equal(computeEstimatedDepth(1900, 1900), 0);
  assert.ok(computeEstimatedDepth(950, 1900) > 40);
});

test('SessionRecorder: JSONL kayıt, sıra boşluğu, sıralı/sırasız tamamlık', () => {
  const rec = new SessionRecorder({ port: 'COM3' });
  rec.recordSample(10, Array(12).fill(1900));
  rec.recordSample(11, Array(12).fill(1899));
  rec.recordSample(14, Array(12).fill(1898)); // 12 ve 13 kayıp -> 2 sıra boşluğu
  rec.recordSample(14, Array(12).fill(1898)); // tekrar -> restart/duplicate
  rec.recordInvalid('K,bad,line');
  const summary = rec.close('test bitti');

  assert.equal(summary.closed, true);
  assert.equal(summary.valid, 4);
  assert.equal(summary.missing, 2);
  assert.equal(summary.invalid, 1);
  assert.equal(summary.completeness, 'sequence_gaps_only');
  const lines = summary.jsonl.trim().split('\n').map((l) => JSON.parse(l));
  assert.equal(lines[0].event, 'start');
  assert.equal(lines.at(-1).event, 'end');
  assert.equal(lines.at(-1).missing_packets_detected, 2);

  const unseq = new SessionRecorder({ port: 'COM4' });
  unseq.recordSample(null, Array(12).fill(1800));
  const sumUnseq = unseq.close('test');
  assert.equal(sumUnseq.completeness, 'unknown');
});

test('charts.js computeChartGeometry ve LED önizleme renkleri', () => {
  const geom = computeChartGeometry([0, 2047.5, 4095], { width: 248, height: 122 });
  assert.equal(geom.coords.length, 3);
  assert.ok(near(geom.coords[0].y, geom.plotBottom, 0.1));
  assert.ok(near(geom.coords[1].y, (geom.plotTop + geom.plotBottom) / 2, 0.5));
  assert.ok(near(geom.coords[2].y, geom.plotTop, 0.1));

  const off = computeLedColors({ light: { effect: 'Kapalı' }, active: true, timeSec: 1 });
  assert.ok(off.every((c) => c === '#000000'));

  const solid = computeLedColors({
    light: { effect: 'Sabit', color: '#A6F0CA', brightness: 100 },
    active: true,
    timeSec: 1,
    brightnessScale: 1,
  });
  assert.equal(solid[0], '#a6f0ca');
});
