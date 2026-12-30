/**
 * Wireless HE Studio — Canlı test sayfası (H4).
 * Native.swift içindeki LiveView, KeyPad, RateStatusCard, BLEDeviceSlotsView,
 * SensorToolsView, SerialSelectionView, SessionLogsView ve sensör/kalibrasyon
 * mantığını (SensorMath, LocalTrigger, LocalSOCD) tarayıcıya birebir taşır.
 */

import { store } from './state.js';
import { device } from './device.js';
import { createSignalChart } from './charts.js';
import { hasWebBluetooth, hasWebSerial, notifyDesktopOnly } from './desktop_notice.js';

export const KEY_COUNT = 12;
export const LAYER_COUNT = 4;

/** 1 Kasım fiziksel test düzeneği: sütun-sıralı KEY 0..11 -> ham ADC/mux kanalı. */
export const TEST_CHANNEL_FOR_KEY = Object.freeze([1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11]);

/** 3 sütun x 4 satır ızgaradaki satır-bazlı gezinti sırası (KEY 0,4,8, 1,5,9, ...). */
export const PHYSICAL_ORDER = Object.freeze(
  Array.from({ length: KEY_COUNT }, (_, pos) => (pos % 3) * 4 + Math.floor(pos / 3)),
);

export const DEFAULT_HALL_CONFIG = Object.freeze({
  mode: 'Geleneksel',
  point: 50.0,
  hysteresis: 5.0,
  press: 5.0,
  release: 5.0,
  min: 5.0,
  max: 95.0,
});

/* -------------------------------------------------------------------------- */
/* Saf Sensör Matematiği ve Tetik / SOCD Durum Makineleri (Native.swift)      */
/* -------------------------------------------------------------------------- */

export const SensorMath = {
  /**
   * Native.swift SensorMath.percent(raw:free:pressed:exponent:) ile birebir aynı.
   * @param {number} raw
   * @param {number} free
   * @param {number} pressed
   * @param {number} [exponent=1]
   * @returns {number|null}
   */
  percent(raw, free, pressed, exponent = 1) {
    if (
      !Number.isFinite(raw) ||
      !Number.isFinite(free) ||
      !Number.isFinite(pressed) ||
      !Number.isFinite(exponent)
    ) {
      return null;
    }
    if (Math.abs(free - pressed) < 10) return null;
    if (exponent < 0.4 || exponent > 2.5) return null;
    const linear = Math.max(0, Math.min(1, (free - raw) / (free - pressed)));
    return Math.pow(linear, exponent) * 100;
  },
};

export class LocalTrigger {
  constructor() {
    this.pressed = false;
    this.highest = 0.0;
    this.lowest = 0.0;
  }

  reset() {
    this.pressed = false;
    this.highest = 0.0;
    this.lowest = 0.0;
  }

  /**
   * Native.swift LocalTrigger.update(_:_:) ile birebir aynı.
   * @param {number} position 0..100
   * @param {object} [h] HallConfig
   * @returns {boolean}
   */
  update(position, h = DEFAULT_HALL_CONFIG) {
    const p = Math.max(0, Math.min(100, position));
    const mode = h?.mode ?? 'Geleneksel';
    const point = Number.isFinite(h?.point) ? h.point : 50.0;
    const hysteresis = Number.isFinite(h?.hysteresis) ? h.hysteresis : 5.0;
    const press = Number.isFinite(h?.press) ? h.press : 5.0;
    const release = Number.isFinite(h?.release) ? h.release : 5.0;
    const min = Number.isFinite(h?.min) ? h.min : 5.0;
    const max = Number.isFinite(h?.max) ? h.max : 95.0;

    if (mode !== 'Rapid Trigger' || min >= max) {
      this.pressed = this.pressed ? p > Math.max(0, point - hysteresis) : p >= point;
      this.highest = p;
      this.lowest = p;
      return this.pressed;
    }
    if (p <= min) {
      this.pressed = false;
      this.highest = p;
      this.lowest = p;
      return false;
    }
    if (p >= max) {
      this.pressed = true;
      this.highest = p;
      this.lowest = p;
      return true;
    }
    if (this.pressed) {
      this.highest = Math.max(this.highest, p);
      if (p < this.highest - release) {
        this.pressed = false;
        this.lowest = p;
      }
    } else {
      this.lowest = Math.min(this.lowest, p);
      if (p > this.lowest + press) {
        this.pressed = true;
        this.highest = p;
      }
    }
    return this.pressed;
  }
}

export class LocalSOCD {
  constructor() {
    this.last = null;
  }

  reset() {
    this.last = null;
  }

  /**
   * Native.swift LocalSOCD.resolve(_:previous:a:b:) ile birebir aynı.
   * @param {boolean[]} states (yerinde güncellenir)
   * @param {boolean[]} previous
   * @param {number} a
   * @param {number} b
   * @returns {boolean[]}
   */
  resolve(states, previous, a, b) {
    if (
      !Array.isArray(states) ||
      !Array.isArray(previous) ||
      a < 0 ||
      a >= states.length ||
      b < 0 ||
      b >= states.length ||
      a === b
    ) {
      this.last = null;
      return states;
    }
    const newA = Boolean(states[a]) && !Boolean(previous[a]);
    const newB = Boolean(states[b]) && !Boolean(previous[b]);
    if (newA && newB) this.last = null;
    else if (newA) this.last = a;
    else if (newB) this.last = b;

    if (states[a] && states[b]) {
      if (this.last === a) states[b] = false;
      else if (this.last === b) states[a] = false;
      else {
        states[a] = false;
        states[b] = false;
      }
    }
    return states;
  }
}

export function resolveChannelMap(testChannelMap) {
  if (!Array.isArray(testChannelMap) || testChannelMap.length !== KEY_COUNT) {
    return [...TEST_CHANNEL_FOR_KEY];
  }
  const seen = new Set();
  for (let i = 0; i < KEY_COUNT; i++) {
    const ch = testChannelMap[i];
    if (!Number.isInteger(ch) || ch < 0 || ch >= KEY_COUNT || seen.has(ch)) {
      return [...TEST_CHANNEL_FOR_KEY];
    }
    seen.add(ch);
  }
  return [...testChannelMap];
}

export function swapChannelMapping(map, channel, toKey) {
  if (!Number.isInteger(channel) || channel < 0 || channel >= KEY_COUNT) return [...map];
  if (!Number.isInteger(toKey) || toKey < 0 || toKey >= KEY_COUNT) return [...map];
  const next = resolveChannelMap(map);
  const other = next.indexOf(channel);
  if (other < 0) return next;
  const tmp = next[toKey];
  next[toKey] = next[other];
  next[other] = tmp;
  return next;
}

export function getResponseCurve(config, key, channelMap) {
  if (!Number.isInteger(key) || key < 0 || key >= KEY_COUNT) return 1.0;
  const curves = config?.responseCurves;
  const ch = channelMap[key];
  if (!Array.isArray(curves) || curves.length !== KEY_COUNT || !Number.isFinite(curves[ch])) {
    return 1.0;
  }
  return Math.min(2.5, Math.max(0.4, curves[ch]));
}

export function computeEstimatedDepth(value, freeBaseline) {
  if (!Number.isFinite(value) || !Number.isFinite(freeBaseline) || freeBaseline < 100) {
    return null;
  }
  const deadband = Math.max(15, freeBaseline * 0.02);
  return Math.max(
    0,
    Math.min(100, ((freeBaseline - value - deadband) / Math.max(1, freeBaseline - deadband)) * 100),
  );
}

export function evaluateFreeCapture(samples) {
  if (!Array.isArray(samples) || samples.length < 5) {
    return { ok: false, error: 'Yeterli örnek yok; tekrar dene.' };
  }
  const means = new Array(KEY_COUNT);
  const spans = new Array(KEY_COUNT);
  for (let ch = 0; ch < KEY_COUNT; ch++) {
    let sum = 0;
    let min = Infinity;
    let max = -Infinity;
    for (const s of samples) {
      const v = s[ch];
      sum += v;
      if (v < min) min = v;
      if (v > max) max = v;
    }
    spans[ch] = max - min;
    means[ch] = Math.round(sum / samples.length);
  }
  if (Math.max(...spans) > 50) {
    return { ok: false, error: 'Serbest ölçüm çok değişken; tuşları bırakıp tekrar ölç.' };
  }
  return { ok: true, means, spans };
}

export function evaluatePressedCapture(samples, channel, freeValue) {
  if (!Array.isArray(samples) || samples.length < 5) {
    return { ok: false, error: 'Yeterli örnek yok; tekrar dene.' };
  }
  let sum = 0;
  let min = Infinity;
  let max = -Infinity;
  for (const s of samples) {
    const v = s[channel];
    sum += v;
    if (v < min) min = v;
    if (v > max) max = v;
  }
  const span = max - min;
  const value = Math.round(sum / samples.length);
  if (span > 50 || Math.abs(value - freeValue) < 30) {
    return { ok: false, error: 'Basış yeterince sabit değil veya aralık çok küçük; tekrar ölç.' };
  }
  return { ok: true, value, span };
}

export function evaluateNoiseCapture(samples, elapsed) {
  if (!Array.isArray(samples) || samples.length < 5) {
    return { ok: false, error: 'Yeterli örnek yok; tekrar dene.' };
  }
  const spans = new Array(KEY_COUNT);
  const deviations = new Array(KEY_COUNT);
  for (let ch = 0; ch < KEY_COUNT; ch++) {
    let sum = 0;
    let min = Infinity;
    let max = -Infinity;
    for (const s of samples) {
      const v = s[ch];
      sum += v;
      if (v < min) min = v;
      if (v > max) max = v;
    }
    const mean = sum / samples.length;
    let sq = 0;
    for (const s of samples) {
      const d = s[ch] - mean;
      sq += d * d;
    }
    spans[ch] = max - min;
    deviations[ch] = Math.sqrt(sq / samples.length);
  }
  return { ok: true, samples: samples.length, elapsed, spans, deviations };
}

export function isWizardAllReleased(rawValues, freeMeans, pressedValues) {
  if (
    !Array.isArray(rawValues) ||
    rawValues.length !== KEY_COUNT ||
    !Array.isArray(freeMeans) ||
    freeMeans.length !== KEY_COUNT ||
    !Array.isArray(pressedValues) ||
    pressedValues.some((v) => v == null)
  ) {
    return false;
  }
  for (let ch = 0; ch < KEY_COUNT; ch++) {
    const span = Math.abs(freeMeans[ch] - pressedValues[ch]);
    if (Math.abs(rawValues[ch] - freeMeans[ch]) > Math.max(50, Math.floor(span / 20))) {
      return false;
    }
  }
  return true;
}

/* -------------------------------------------------------------------------- */
/* JSONL Oturum Kaydı (server.py & SessionLogsView uyumlu)                    */
/* -------------------------------------------------------------------------- */

function formatSessionId(date = new Date()) {
  const p = (n, w = 2) => String(n).padStart(w, '0');
  return (
    `${date.getFullYear()}${p(date.getMonth() + 1)}${p(date.getDate())}_` +
    `${p(date.getHours())}${p(date.getMinutes())}${p(date.getSeconds())}`
  );
}

export class SessionRecorder {
  constructor({ port = 'web-serial', demo = false, maxLines = 25000 } = {}) {
    this.id = formatSessionId();
    this.port = port;
    this.demo = Boolean(demo);
    this.maxLines = maxLines;
    this.startedAt = Date.now();
    this.lastValidAt = this.startedAt;
    this.samples = 0;
    this.invalid = 0;
    this.missing = 0;
    this.resets = 0;
    this.lastSeq = null;
    this.sequenced = 0;
    this.unsequenced = 0;
    this.closed = false;
    this.truncated = false;
    this.lines = [];
    this._write({ event: 'start', port: this.port, ...(this.demo ? { demo: true } : {}) });
  }

  _write(obj) {
    const entry = {
      ...obj,
      time: new Date().toISOString(),
      elapsed_s: Number(((Date.now() - this.startedAt) / 1000).toFixed(3)),
    };
    const json = JSON.stringify(entry);
    if (this.lines.length < this.maxLines) {
      this.lines.push(json);
    } else {
      this.truncated = true;
    }
  }

  recordSample(seq, values) {
    if (this.closed) return;
    if (Number.isInteger(seq) && seq >= 0 && seq <= 0xffffffff) {
      this.sequenced += 1;
      if (this.lastSeq !== null) {
        const delta = (seq - this.lastSeq) >>> 0;
        if (delta > 1 && delta < 0x80000000) {
          this.missing += delta - 1;
          this._write({ event: 'gap', after: this.lastSeq, before: seq, missing: delta - 1 });
        } else if (delta === 0 || delta >= 0x80000000) {
          this.resets += 1;
          this._write({
            event: 'sequence_restart_or_duplicate',
            previous: this.lastSeq,
            sequence: seq,
          });
        }
      }
      this.lastSeq = seq;
    } else {
      this.unsequenced += 1;
      this.lastSeq = null;
    }
    this.samples += 1;
    this.lastValidAt = Date.now();
    this._write({ event: 'sample', sequence: seq ?? null, values });
  }

  recordInvalid(line = '') {
    if (this.closed) return;
    this.invalid += 1;
    this._write({ event: 'invalid_packet', line: String(line).slice(0, 500) });
  }

  recordRateStatus(status) {
    if (this.closed || !status) return;
    this._write({ event: 'rate_status', ...status });
  }

  recordBridgeStatus(diag) {
    if (this.closed || !diag) return;
    this._write({ event: 'bridge_diagnostics', ...diag });
  }

  close(reason = 'kullanıcı durdurdu') {
    if (this.closed) return this.summary();
    this.closed = true;
    const duration = Math.max(0, (this.lastValidAt - this.startedAt) / 1000);
    const completeness = this.unsequenced ? 'unknown' : 'sequence_gaps_only';
    this._write({
      event: 'end',
      reason,
      signal_duration_s: Number(duration.toFixed(3)),
      valid_packets: this.samples,
      invalid_packets: this.invalid,
      sequenced_packets: this.sequenced,
      unsequenced_packets: this.unsequenced,
      missing_packets_detected: this.missing,
      sequence_restarts_or_duplicates: this.resets,
      completeness,
    });
    return this.summary();
  }

  summary() {
    const duration = Math.max(0, (this.lastValidAt - this.startedAt) / 1000);
    return {
      id: this.id,
      port: this.port,
      demo: this.demo,
      closed: this.closed,
      duration,
      valid: this.samples,
      missing: this.missing,
      invalid: this.invalid,
      completeness: this.unsequenced ? 'unknown' : 'sequence_gaps_only',
      truncated: this.truncated,
      jsonl: this.lines.join('\n') + '\n',
    };
  }
}

/* -------------------------------------------------------------------------- */
/* Aydınlatma Önizleme Matematiği (Native.swift KeyPad + StudioModel uyumlu)  */
/* -------------------------------------------------------------------------- */

function hsvToRgb(h, s, v) {
  const hue = ((h % 1) + 1) % 1;
  const i = Math.floor(hue * 6);
  const f = hue * 6 - i;
  const p = v * (1 - s);
  const q = v * (1 - f * s);
  const t = v * (1 - (1 - f) * s);
  let r = 0;
  let g = 0;
  let b = 0;
  switch (i % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    case 5: r = v; g = p; b = q; break;
  }
  return [Math.round(r * 255), Math.round(g * 255), Math.round(b * 255)];
}

function rgbToHex(r, g, b) {
  const clampByte = (x) => Math.max(0, Math.min(255, Math.round(x)));
  return (
    '#' +
    [clampByte(r), clampByte(g), clampByte(b)]
      .map((x) => x.toString(16).padStart(2, '0'))
      .join('')
  );
}

function parseHexRgb(hex) {
  if (typeof hex !== 'string') return [166, 240, 202];
  const clean = hex.replace(/^#/, '');
  if (clean.length !== 6) return [166, 240, 202];
  const n = parseInt(clean, 16);
  if (!Number.isFinite(n)) return [166, 240, 202];
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

function sweepTurnCycle(time, duration) {
  const period = 11 / 12 + 2 * 0.18;
  return Math.floor(time / duration / period);
}

function sweepTurnIntensity(key, time, duration) {
  const half = 0.18;
  const period = 11 / 12 + 2 * half;
  const t = time / duration;
  const phase = t - Math.floor(t / period) * period;
  const elapsed = phase - key / 12;
  if (elapsed < 0 || elapsed > 2 * half) return 0;
  return Math.max(0, 1 - Math.abs(elapsed - half) / half);
}

function starlightKeys(cycle) {
  const groups = [
    [0, 2, 5, 7, 8, 10],
    [1, 3, 4, 6, 9, 11],
  ];
  const c = BigInt(Math.max(0, Math.floor(cycle)));
  const candidates = groups[Number(c % 2n)];
  const mask64 = 0xffffffffffffffffn;
  let hash = (c + 0x9e3779b97f4a7c15n) & mask64;
  hash = ((hash ^ (hash >> 30n)) * 0xbf58476d1ce4e5b9n) & mask64;
  hash = ((hash ^ (hash >> 27n)) * 0x94d049bb133111ebn) & mask64;
  hash = hash ^ (hash >> 31n);
  let index = Number(hash % 15n);
  let excluded0 = 0;
  let excluded1 = 1;
  for (let first = 0; first < 5; first++) {
    const count = 5 - first;
    if (index < count) {
      excluded0 = first;
      excluded1 = first + 1 + index;
      break;
    }
    index -= count;
  }
  return candidates.filter((_, idx) => idx !== excluded0 && idx !== excluded1);
}

function baseEffectName(effect) {
  if (effect === 'Derinliğe duyarlı') return 'Tepkisel';
  if (effect === 'Derinliğe duyarlı dalga') return 'Basılan yerden dalga';
  return effect || 'Sabit';
}

function isColorfulLight(light) {
  const base = baseEffectName(light?.effect);
  switch (base) {
    case 'Kayan ışık': return Boolean(light.rainbowSweep);
    case 'Basılan yerden dalga': return Boolean(light.rainbowWave);
    case 'Tepkisel': return Boolean(light.rainbowReactive);
    case 'Nefes': return Boolean(light.rainbowBreath);
    case 'Dalga': return Boolean(light.rainbowFlow);
    case 'Starlight': return true;
    case 'Yılan': return light.rainbowSnake ?? true;
    default: return false;
  }
}

export function computeLedColors({
  light,
  active,
  timeSec,
  brightnessScale = 1,
  keyLightHits = [],
  keyLightHues = [],
  lightWaves = [],
  visualPercents = [],
}) {
  const out = new Array(KEY_COUNT).fill('#000000');
  const rawBase = baseEffectName(light?.effect);
  if (!active || rawBase === 'Kapalı') return out;

  const speed = Number.isFinite(light?.speed) ? light.speed : 50;
  const duration = Math.max(0.3, 3.0 - speed * 0.025);
  const colorful = isColorfulLight(light);
  const [baseR, baseG, baseB] = parseHexRgb(light?.color || '#A6F0CA');
  const layerBright = Math.max(0, Math.min(1, (Number(light?.brightness ?? 60) / 100) * brightnessScale));

  const waveContrib = (wave, i) => {
    const dx = Math.floor(i / 4) - Math.floor(wave.key / 4);
    const dy = (i % 4) - (wave.key % 4);
    const elapsed = timeSec - wave.time - Math.sqrt(dx * dx + dy * dy) * wave.duration * 0.16;
    if (elapsed < 0) return 0;
    const scale = light?.depthSensitive ? Math.min(1, wave.peak) : 1;
    return scale * Math.max(0, 1 - elapsed / (wave.duration * 0.45));
  };

  for (let i = 0; i < KEY_COUNT; i++) {
    let intensity = 1.0;

    if (rawBase === 'Nefes' || rawBase === 'Dalga') {
      const delay = rawBase === 'Dalga' ? (i * duration) / 18 : 0;
      const phase = ((((timeSec - delay) % duration) + duration) % duration) / duration;
      intensity = Math.abs(2 * phase - 1);
    } else if (rawBase === 'Yılan') {
      const order = [0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11];
      const idx = order.indexOf(i);
      const phase = (timeSec / (duration / 4)) % 15;
      intensity = idx < 0 ? 0 : Math.max(0, 1 - Math.abs(phase - 2 - idx) / 2);
    } else if (rawBase === 'Starlight') {
      const t = timeSec / duration;
      const keys = starlightKeys(Math.floor(t));
      const idx = keys.indexOf(i);
      if (idx < 0) intensity = 0;
      else {
        const progress = (t - Math.floor(t) - idx * 0.08) / 0.72;
        intensity = progress > 0 && progress < 1 ? (1 - Math.cos(2 * Math.PI * progress)) / 2 : 0;
      }
    } else if (rawBase === 'Kayan ışık') {
      if (colorful && light.sweepColorStyle === 'tur') {
        intensity = sweepTurnIntensity(i, timeSec, duration);
      } else {
        const phase = ((((timeSec / duration - i / 12) % 1) + 1) % 1);
        intensity = Math.max(0.05, 1 - Math.abs(phase - 0.18) / 0.18);
      }
    } else if (rawBase === 'Tepkisel') {
      if (light?.depthSensitive) {
        intensity = Math.min(1, Math.max(0, (visualPercents[i] ?? 0) / 100));
      } else {
        intensity = 0;
        const hit = keyLightHits[i];
        if (hit && hit.key === i) {
          const elapsed = timeSec - hit.time;
          if (elapsed >= 0) intensity = Math.max(0, 1 - elapsed / (duration * 0.45));
        }
      }
    } else if (rawBase === 'Basılan yerden dalga') {
      let sum = 0;
      for (const w of lightWaves) sum += waveContrib(w, i);
      intensity = Math.min(1, sum);
    }

    let rgb = [baseR, baseG, baseB];
    if (colorful && rawBase === 'Yılan') {
      const cycle = Math.floor(timeSec / ((duration * 15) / 4));
      rgb = hsvToRgb((cycle * 0.61803398875) % 1, 0.75, 1);
    } else if (colorful && rawBase === 'Starlight') {
      const cycle = Math.floor(timeSec / duration);
      const keys = starlightKeys(cycle);
      const offset = Math.max(0, keys.indexOf(i)) * 0.25;
      rgb = hsvToRgb((cycle * 0.61803398875 + offset) % 1, 0.75, 1);
    } else if (colorful && rawBase === 'Kayan ışık') {
      const hue =
        light.sweepColorStyle === 'tur'
          ? (sweepTurnCycle(timeSec, duration) * 0.61803398875) % 1
          : (timeSec / duration / 6 + i / 12) % 1;
      rgb = hsvToRgb(hue, 0.8, 1);
    } else if (colorful && rawBase === 'Basılan yerden dalga') {
      let r = 0;
      let g = 0;
      let b = 0;
      let total = 0;
      for (const w of lightWaves) {
        const wt = waveContrib(w, i);
        if (wt <= 0) continue;
        const [wr, wg, wb] = hsvToRgb(w.hue, 0.8, 1);
        r += wr * wt;
        g += wg * wt;
        b += wb * wt;
        total += wt;
      }
      rgb = total > 0 ? [r / total, g / total, b / total] : [0, 0, 0];
    } else if (colorful && rawBase === 'Tepkisel') {
      rgb = hsvToRgb(keyLightHues[i] ?? 0, 0.8, 1);
    } else if (colorful && (rawBase === 'Nefes' || rawBase === 'Dalga')) {
      const delay = rawBase === 'Dalga' ? (i * duration) / 18 : 0;
      const cycle = Math.floor((timeSec - delay) / duration + 0.5);
      const hue = (((cycle * 0.61803398875) % 1) + 1) % 1;
      rgb = hsvToRgb(hue, 0.8, 1);
    } else if (rawBase === 'Gökkuşağı') {
      const hue = (timeSec / (duration * 6) + i / 12) % 1;
      rgb = hsvToRgb(hue, 0.75, 1);
    }

    const alpha = Math.max(0, Math.min(1, intensity * layerBright));
    out[i] = rgbToHex(rgb[0] * alpha, rgb[1] * alpha, rgb[2] * alpha);
  }
  return out;
}

/* -------------------------------------------------------------------------- */
/* Scoped Sayfa Stilleri (H1 css/app.css ile uyumlu + bağımsız fallback)      */
/* -------------------------------------------------------------------------- */

const STYLE_ID = 'h4-canli-styles';

function ensureStyles() {
  if (typeof document === 'undefined' || document.getElementById(STYLE_ID)) return;
  const style = document.createElement('style');
  style.id = STYLE_ID;
  style.textContent = `
.h4-live {
  display: flex;
  flex-direction: column;
  gap: 16px;
}
.h4-card {
  position: relative;
  background: var(--card-bg, rgba(255, 255, 255, 0.045));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.11));
  border-radius: var(--radius-card, 20px);
  box-shadow: var(--shadow-card, none), inset 0 1px 0 var(--specular, rgba(255, 255, 255, 0.1));
  padding: 20px 22px;
  backdrop-filter: blur(22px) saturate(145%);
  -webkit-backdrop-filter: blur(22px) saturate(145%);
}
.h4-card-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
  margin-bottom: 14px;
}
.h4-title {
  margin: 0;
  font-size: 15.5px;
  font-weight: 700;
  letter-spacing: -0.014em;
  color: var(--text, #f1f7f4);
}
.h4-sub {
  margin: 3px 0 0;
  font-size: 12px;
  color: var(--muted, #9ab0a6);
}
.h4-badge {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 5px 11px;
  border-radius: 999px;
  font-size: 11px;
  font-weight: 720;
  letter-spacing: 0.04em;
  white-space: nowrap;
  border: 1px solid var(--border, rgba(255,255,255,0.12));
  color: var(--muted, #9ab0a6);
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  box-shadow: inset 0 1px 0 var(--specular, rgba(255, 255, 255, 0.1));
}
.h4-badge.is-accent {
  color: var(--accent, #a6f0ca);
  border-color: color-mix(in srgb, var(--accent, #a6f0ca) 42%, transparent);
  background: color-mix(in srgb, var(--accent, #a6f0ca) 13%, transparent);
}
.h4-badge.is-warn,
.h4-badge.is-demo {
  color: var(--warn, #f6b25e);
  border-color: var(--warn-border, rgba(246, 178, 94, 0.36));
  background: var(--warn-bg, rgba(246, 178, 94, 0.14));
}
.h4-badge.is-ble {
  color: var(--info, #7db8ff);
  border-color: var(--info-border, rgba(125, 184, 255, 0.36));
  background: var(--info-bg, rgba(125, 184, 255, 0.14));
}
.h4-metrics-4 {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 12px;
}
.h4-metrics-4 > div {
  padding: 13px 14px;
  border-radius: var(--radius-inner, 14px);
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.11));
  box-shadow: inset 0 1px 0 var(--specular, rgba(255, 255, 255, 0.1));
}
.h4-metric-val {
  font-family: var(--font-mono, monospace);
  font-size: 23px;
  font-weight: 720;
  letter-spacing: -0.02em;
  font-variant-numeric: tabular-nums;
  color: var(--accent, #a6f0ca);
  margin: 4px 0 2px;
}
.h4-metric-lbl { font-size: 12px; color: var(--muted, #9ab0a6); }
.h4-metric-note { font-size: 11px; color: var(--muted, #9ab0a6); opacity: 0.85; }
.h4-row-between {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  flex-wrap: wrap;
}
.h4-note {
  font-size: 11.5px;
  color: var(--muted, #9ab0a6);
  line-height: 1.48;
  margin: 8px 0 0;
}
.h4-progress {
  width: 100%;
  height: 9px;
  border-radius: 999px;
  background: var(--surface-inset, rgba(0, 0, 0, 0.3));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.11));
  overflow: hidden;
  position: relative;
}
.h4-progress-fill {
  height: 100%;
  width: 0%;
  border-radius: 999px;
  background: linear-gradient(90deg, var(--accent-strong, #69e2aa), var(--accent, #a6f0ca));
  box-shadow: 0 0 12px var(--accent-glow, rgba(166, 240, 202, 0.24));
  transition: none;
}
.h4-progress-mark {
  position: absolute;
  top: 0;
  bottom: 0;
  width: 2.5px;
  background: var(--warn, #f6b25e);
  box-shadow: 0 0 8px color-mix(in srgb, var(--warn, #f6b25e) 65%, transparent);
  pointer-events: none;
}
.h4-ble-slots {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 12px;
}
.h4-ble-slot {
  padding: 13px 14px;
  border-radius: var(--radius-inner, 14px);
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.11));
  box-shadow: inset 0 1px 0 var(--specular, rgba(255, 255, 255, 0.1));
  transition: border-color var(--dur-base, 180ms) var(--ease-out, ease), background-color var(--dur-base, 180ms) var(--ease-out, ease);
}
.h4-ble-slot:hover {
  border-color: var(--border-strong, rgba(255, 255, 255, 0.2));
}
.h4-ble-slot.is-active-slot {
  border-color: color-mix(in srgb, var(--accent, #a6f0ca) 48%, transparent);
  background: color-mix(in srgb, var(--accent, #a6f0ca) 9%, var(--surface-subtle, rgba(255, 255, 255, 0.046)));
}
.h4-ble-slot input {
  width: 100%;
  background: transparent;
  border: 0;
  border-bottom: 1px solid transparent;
  color: var(--text, #f1f7f4);
  font-size: 14px;
  font-weight: 650;
  padding: 2px 0;
}
.h4-ble-slot input:focus {
  outline: none;
  border-bottom-color: var(--accent, #a6f0ca);
}
.h4-main-grid {
  display: grid;
  grid-template-columns: minmax(320px, 1fr) minmax(320px, 1fr);
  gap: 16px;
  align-items: start;
}
.h4-stack {
  display: flex;
  flex-direction: column;
  gap: 16px;
}
.h4-seg {
  display: inline-flex;
  padding: 4px;
  border-radius: 12px;
  background: var(--surface-inset, rgba(0, 0, 0, 0.3));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.11));
  gap: 4px;
}
.h4-seg button {
  border: 1px solid transparent;
  background: transparent;
  color: var(--muted, #9ab0a6);
  padding: 5px 12px;
  border-radius: 8px;
  font-size: 12px;
  font-weight: 620;
  cursor: pointer;
  transition: background-color var(--dur-base, 180ms) var(--ease-out, ease), color var(--dur-base, 180ms) var(--ease-out, ease);
}
.h4-seg button:hover:not(.is-active) {
  color: var(--text, #f1f7f4);
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
}
.h4-seg button.is-active {
  background: linear-gradient(180deg, var(--accent, #a6f0ca) 0%, var(--accent-strong, #69e2aa) 100%);
  color: var(--accent-ink, #062117);
  font-weight: 720;
  box-shadow: 0 4px 12px -4px var(--accent-glow, rgba(166, 240, 202, 0.24)), inset 0 1px 0 rgba(255, 255, 255, 0.4);
}
.h4-viewport {
  position: relative;
  min-height: 316px;
  border-radius: 16px;
  display: flex;
  align-items: center;
  justify-content: center;
  overflow: hidden;
  background: var(--stage-bg, radial-gradient(circle at 50% 35%, #162221 0%, #080d0d 78%));
  border: 1px solid var(--border-strong, rgba(255, 255, 255, 0.16));
  box-shadow: inset 0 1px 0 var(--specular, rgba(255, 255, 255, 0.1)), inset 0 -20px 38px rgba(0, 0, 0, 0.34);
}
.h4-model3d-host {
  width: 100%;
  height: 316px;
}
.h4-overlay-badge {
  position: absolute;
  top: 10px;
  right: 10px;
  z-index: 4;
  pointer-events: none;
}
.h4-keypad-wrap {
  padding: 14px 8px;
  display: flex;
  justify-content: center;
  width: 100%;
}
.h4-keypad {
  width: 300px;
  padding: 16px 17px 19px;
  border-radius: 19px;
  background: linear-gradient(155deg, #272f2d, #121716);
  border: 1px solid rgba(255, 255, 255, 0.14);
  box-shadow: 0 18px 36px rgba(0, 0, 0, 0.46), inset 0 1px 0 rgba(255, 255, 255, 0.14);
  display: flex;
  flex-direction: column;
  gap: 12px;
}
.h4-keypad-top {
  display: flex;
  align-items: center;
  gap: 8px;
}
.h4-layer-btn {
  width: 54px;
  height: 54px;
  border-radius: 9px;
  border: 0;
  padding: 5px;
  background: linear-gradient(145deg, #7a7d7c, #444746);
  box-shadow: 0 4px 6px rgba(0, 0, 0, 0.55);
  color: rgba(255, 255, 255, 0.82);
  font-size: 8px;
  font-weight: 800;
  letter-spacing: 0.05em;
  cursor: pointer;
  transition: transform 80ms ease-out;
}
.h4-layer-btn.is-pressed {
  transform: translateY(2px) scale(0.94);
}
.h4-layer-leds {
  display: flex;
  flex-direction: column;
  gap: 5px;
}
.h4-layer-led {
  width: 10px;
  height: 3px;
  border-radius: 99px;
  background: #555b58;
}
.h4-layer-led.is-on {
  background: var(--accent, #a6f0ca);
  box-shadow: 0 0 8px var(--accent, #a6f0ca);
}
.h4-encoder {
  margin-left: auto;
  width: 56px;
  height: 56px;
  border-radius: 50%;
  background: radial-gradient(circle at 30% 25%, #c7ccca, #7a807e 55%, #444948);
  border: 3px solid #0e1010;
  box-shadow: 0 3px 6px rgba(0, 0, 0, 0.65);
}
.h4-keygrid {
  display: grid;
  grid-template-columns: repeat(3, 62px);
  gap: 6px;
  position: relative;
}
.h4-key-cell {
  position: relative;
  width: 62px;
  height: 62px;
  border-radius: 8px;
  background: #0d100f;
}
.h4-key-led {
  position: absolute;
  inset: -2px;
  border-radius: 10px;
  pointer-events: none;
  opacity: 0.85;
  filter: blur(5px);
}
.h4-key-btn {
  position: relative;
  width: 100%;
  height: 100%;
  border-radius: 7px;
  border: 1px solid rgba(255, 255, 255, 0.25);
  background: linear-gradient(145deg, #f8faf9, #dfe5e2);
  color: #36413d;
  cursor: pointer;
  padding: 4px;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 1px;
  box-shadow: 0 3px 0 #8a9490, 0 4px 7px rgba(0, 0, 0, 0.45);
  transform: translateY(calc(var(--depth, 0) * 3px));
  z-index: 1;
}
.h4-key-btn.is-selected {
  border: 2px solid var(--accent, #a6f0ca);
  background: linear-gradient(145deg, #bafae0, #61cf9c);
  color: #123325;
}
.h4-key-btn.is-triggered:not(.is-selected) {
  border-color: var(--accent, #a6f0ca);
  box-shadow: 0 1px 0 #8a9490, 0 0 0 2px color-mix(in srgb, var(--accent, #a6f0ca) 45%, transparent);
}
.h4-key-btn small {
  font-size: 9px;
  font-weight: 700;
  opacity: 0.78;
}
.h4-key-btn span {
  font-size: 10px;
  font-weight: 600;
  font-variant-numeric: tabular-nums;
}
.h4-toggles {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
  margin-top: 14px;
  font-size: 12.5px;
}
.h4-switch {
  display: inline-flex;
  align-items: center;
  gap: 9px;
  cursor: pointer;
  user-select: none;
}
.h4-sim-bar {
  display: flex;
  align-items: center;
  gap: 10px;
  margin-top: 12px;
  padding: 10px 12px;
  border-radius: 12px;
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.11));
  font-size: 12px;
}
.h4-sim-bar input[type="range"] { flex: 1; }
.h4-press-row {
  display: flex;
  align-items: flex-end;
  justify-content: space-between;
  gap: 12px;
  margin: 8px 0 14px;
}
.h4-press-big {
  font-family: var(--font-mono, monospace);
  font-size: 48px;
  line-height: 1;
  font-weight: 720;
  letter-spacing: -0.03em;
  font-variant-numeric: tabular-nums;
  color: var(--accent, #a6f0ca);
  text-shadow: 0 0 28px var(--accent-glow, rgba(166, 240, 202, 0.24));
}
.h4-adc-col { text-align: right; }
.h4-adc-val {
  font-family: var(--font-mono, monospace);
  font-size: 21px;
  font-weight: 680;
  font-variant-numeric: tabular-nums;
}
.h4-chart-box {
  position: relative;
  height: 170px;
  width: 100%;
}
.h4-chart-empty {
  position: absolute;
  inset: 10px;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  text-align: center;
  border-radius: 14px;
  background: color-mix(in srgb, var(--surface-inset, rgba(0, 0, 0, 0.26)) 72%, transparent);
  border: 1px dashed var(--border-strong, rgba(255, 255, 255, 0.16));
  backdrop-filter: blur(8px);
  pointer-events: none;
  gap: 6px;
}
.h4-btn {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  gap: 6px;
  border: 1px solid var(--border, rgba(255, 255, 255, 0.12));
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  color: var(--text, #f1f7f4);
  border-radius: var(--radius-control, 10px);
  padding: 7px 13px;
  font-size: 12.5px;
  font-weight: 620;
  cursor: pointer;
  box-shadow: inset 0 1px 0 var(--specular, rgba(255, 255, 255, 0.1));
  transition: background-color var(--dur-base, 180ms) var(--ease-out, ease), border-color var(--dur-base, 180ms) var(--ease-out, ease), transform var(--dur-fast, 120ms) var(--ease-out, ease);
}
.h4-btn:hover:not(:disabled) {
  background: var(--surface-hover, rgba(255, 255, 255, 0.09));
  border-color: var(--border-strong, rgba(255, 255, 255, 0.2));
}
.h4-btn:active:not(:disabled) { transform: translateY(1px); }
.h4-btn:disabled { opacity: 0.42; cursor: not-allowed; box-shadow: none; }
.h4-btn.is-primary {
  background: linear-gradient(180deg, var(--accent, #a6f0ca) 0%, var(--accent-strong, #69e2aa) 100%);
  color: var(--accent-ink, #062117);
  border-color: color-mix(in srgb, var(--accent, #a6f0ca) 60%, transparent);
  font-weight: 720;
  box-shadow: var(--shadow-btn-primary, none);
}
.h4-btn-row {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  align-items: center;
}
.h4-two-col {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 16px;
}
.h4-three-col {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 16px;
}
.h4-diag-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 8px;
  margin: 10px 0;
}
.h4-diag-cell {
  padding: 10px;
  border-radius: 12px;
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.1));
  display: flex;
  flex-direction: column;
  gap: 5px;
  font-size: 11px;
  transition: border-color var(--dur-base, 180ms) var(--ease-out, ease), background-color var(--dur-base, 180ms) var(--ease-out, ease);
}
.h4-diag-cell.is-selected {
  background: color-mix(in srgb, var(--accent, #a6f0ca) 9%, var(--surface-subtle, rgba(255, 255, 255, 0.046)));
  border-color: color-mix(in srgb, var(--accent, #a6f0ca) 60%, transparent);
}
.h4-diag-cell select {
  width: 100%;
  font-size: 11px;
  padding: 4px 6px;
  border-radius: 7px;
  background: var(--surface-inset, rgba(0, 0, 0, 0.3));
  color: inherit;
  border: 1px solid var(--border, rgba(255, 255, 255, 0.14));
}
.h4-diag-val {
  font-family: var(--font-mono, monospace);
  font-size: 14px;
  font-weight: 700;
  font-variant-numeric: tabular-nums;
}
.h4-diag-val.is-warn { color: var(--warn, #f6b25e); }
.h4-noise-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 6px;
  margin-top: 8px;
  font-family: var(--font-mono, monospace);
  font-size: 11px;
  font-variant-numeric: tabular-nums;
}
.h4-session-row {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 10px;
  padding: 10px 13px;
  border-radius: 12px;
  background: var(--surface-subtle, rgba(255, 255, 255, 0.046));
  border: 1px solid var(--border, rgba(255, 255, 255, 0.1));
  font-size: 12px;
  font-variant-numeric: tabular-nums;
  flex-wrap: wrap;
}
.h4-divider {
  border: 0;
  border-top: 1px solid var(--border, rgba(255, 255, 255, 0.1));
  margin: 12px 0;
}
.h4-hidden { display: none !important; }
@media (max-width: 960px) {
  .h4-main-grid, .h4-two-col, .h4-three-col { grid-template-columns: 1fr; }
  .h4-metrics-4 { grid-template-columns: repeat(2, minmax(0, 1fr)); }
}
`;
  document.head.appendChild(style);
}

/* -------------------------------------------------------------------------- */
/* Sayfa Durumu ve DOM Yaşam Döngüsü (mount / unmount)                        */
/* -------------------------------------------------------------------------- */

let activeCleanup = null;

export function unmount() {
  if (typeof activeCleanup === 'function') {
    activeCleanup();
    activeCleanup = null;
  }
}

export function mount(rootEl) {
  unmount();
  if (!rootEl) return;
  ensureStyles();

  // Canlı test sayfa durumu (Native.swift StudioModel alanları)
  const local = {
    selected: Number.isInteger(store.get('selected')) ? store.get('selected') : 4,
    layer: Number.isInteger(store.get('layer')) ? store.get('layer') : 0,
    show3D: store.get('preferences.studio-view-3d') !== false,
    showAdvanced: false,
    simulate: false,
    demoDepth: 0,
    lightingPreview: true,

    conn: store.get('conn') || { kind: null, connected: false, info: '' },
    isDemoStream: false,
    rawValues: null,
    values: null,
    previewFree: null,
    ranges: Array.from({ length: KEY_COUNT }, () => null),
    history: [],

    rateStatus: null,
    bridgeStatus: null,
    deviceLayer: null,
    bleSlotIndex: null,
    bleSlotMask: null,
    bleControlReady: false,
    bluetoothHIDPresent: false,

    lastSensorSampleAt: 0,
    lastSensorSampleSeq: null,

    triggerMemory: Array.from({ length: KEY_COUNT }, () => new LocalTrigger()),
    triggerStates: Array(KEY_COUNT).fill(false),
    triggerHallSnapshot: null,
    triggerMapSnapshot: null,
    socdLayerSnapshot: null,
    lastSOCDSnapshot: null,
    localSOCD: new LocalSOCD(),

    wizardActive: false,
    wizardStep: 0,
    wizardMessage: '',
    wizardFree: null,
    wizardPressed: Array(KEY_COUNT).fill(null),
    wizardMap: null,

    sensorCapture: null,
    noiseResult: null,
    noiseMessage: '',
    applyCurveAll: false,

    // Aydınlatma önizleme olayları
    previewPressedKeys: new Set(),
    previewPressTimers: new Map(),
    keyLightHits: Array(KEY_COUNT).fill(null),
    keyLightHues: Array(KEY_COUNT).fill(0),
    lightWaves: [],
    lightPressed: Array(KEY_COUNT).fill(null),
    lightHitID: 0,
    lightPeak: 0,

    // JSONL oturum kaydı
    autoRecord: true,
    activeRecorder: null,
    sessionSummaries: [],

    // 3B görünüm örneği
    modelView: null,
    model3dFailed: false,
    model3dNote: '',
  };

  function getConfig() {
    return store.get('config') || {};
  }

  function getChannelMap() {
    return resolveChannelMap(getConfig().testChannelMap);
  }

  function isFreshSensor(now = performance.now()) {
    return local.values !== null && local.lastSensorSampleAt > 0 && now - local.lastSensorSampleAt < 300;
  }

  function isUsingBLE(now = performance.now()) {
    const fresh = isFreshSensor(now);
    return (
      !fresh &&
      // layerBank artık bağlantıda ayarlanıyor; kalıcı tercih olduğu için 'BLE kullanılıyor' sayılmaz (bağlantı kesilince takılı kalıyordu)
      (local.bleControlReady || local.bluetoothHIDPresent || (local.conn.connected && local.conn.kind === 'ble'))
    );
  }

  function isDeviceVisible(now = performance.now()) {
    return isFreshSensor(now) || local.bluetoothHIDPresent || local.conn.kind === 'ble' || (local.conn.connected && local.conn.kind === 'hid');
  }

  function getPercent(key) {
    if (key < 0 || key >= KEY_COUNT || !local.values) return null;
    const cfg = getConfig();
    const map = getChannelMap();
    const cal = cfg.calibration?.[map[key]];
    if (!cal || !Number.isFinite(cal.free) || !Number.isFinite(cal.pressed)) return null;
    return SensorMath.percent(local.values[key], cal.free, cal.pressed, getResponseCurve(cfg, key, map));
  }

  function getEstimatedDepth(key) {
    if (key < 0 || key >= KEY_COUNT || !local.values || !local.previewFree) return null;
    const map = getChannelMap();
    return computeEstimatedDepth(local.values[key], local.previewFree[map[key]]);
  }

  function getVisualPercent(key) {
    if (local.simulate) return key === local.selected ? local.demoDepth : 0;
    return getPercent(key);
  }

  function getDisplayedPercent(key) {
    const actual = getVisualPercent(key) ?? getEstimatedDepth(key) ?? 0;
    if (local.previewPressedKeys.has(key) && !local.simulate) {
      return Math.max(actual, 100);
    }
    return actual;
  }

  function resetLocalTriggers() {
    for (const t of local.triggerMemory) t.reset();
    local.triggerStates = Array(KEY_COUNT).fill(false);
    local.localSOCD.reset();
    local.socdLayerSnapshot = null;
  }

  function updateLocalTriggers() {
    if (!isFreshSensor()) {
      resetLocalTriggers();
      return;
    }
    const cfg = getConfig();
    const map = getChannelMap();
    const hallArr = Array.isArray(cfg.hall) ? cfg.hall : [];
    const hallSig = JSON.stringify(hallArr);
    const mapSig = JSON.stringify(map);
    if (local.triggerHallSnapshot !== hallSig || local.triggerMapSnapshot !== mapSig || local.socdLayerSnapshot !== local.layer) {
      resetLocalTriggers();
      local.triggerHallSnapshot = hallSig;
      local.triggerMapSnapshot = mapSig;
      local.socdLayerSnapshot = local.layer;
    }

    const previous = local.triggerMemory.map((t) => t.pressed);
    for (let i = 0; i < KEY_COUNT; i++) {
      const p = getPercent(i);
      if (p !== null) {
        local.triggerMemory[i].update(p, hallArr[i] || DEFAULT_HALL_CONFIG);
      } else {
        local.triggerMemory[i].reset();
      }
    }

    const states = local.triggerMemory.map((t) => t.pressed);
    const layerCfg = cfg.layers?.[local.layer];
    const pair = layerCfg?.socdSettings ?? {
      enabled: Boolean(cfg.socd),
      a: cfg.socdA ?? 0,
      b: cfg.socdB ?? 1,
    };
    const socdSig = JSON.stringify(pair);
    if (local.lastSOCDSnapshot !== socdSig) {
      local.localSOCD.reset();
      local.lastSOCDSnapshot = socdSig;
    }
    if (pair.enabled && pair.a !== pair.b && pair.a >= 0 && pair.a < KEY_COUNT && pair.b >= 0 && pair.b < KEY_COUNT) {
      local.localSOCD.resolve(states, previous, pair.a, pair.b);
    } else {
      local.localSOCD.reset();
    }
    local.triggerStates = states;
  }

  function triggerLight(key) {
    if (key < 0 || key >= KEY_COUNT) return;
    const nowSec = performance.now() / 1000;
    const depth = (getVisualPercent(key) ?? 0) / 100;
    local.lightPeak = depth;
    local.lightHitID += 1;
    local.keyLightHues[key] = (local.lightHitID * 0.61803398875) % 1;
    local.keyLightHits[key] = { id: local.lightHitID, key, time: nowSec };

    const light = getConfig().layers?.[local.layer]?.light;
    const base = baseEffectName(light?.effect);
    if (base === 'Basılan yerden dalga') {
      const duration = Math.max(0.3, 3.0 - (light?.speed ?? 50) * 0.025);
      local.lightWaves = local.lightWaves.filter((w) => nowSec - w.time <= w.duration * 1.1);
      if (local.lightWaves.length >= 64) local.lightWaves.shift();
      local.lightWaves.push({
        key,
        time: nowSec,
        duration,
        hue: (local.lightHitID * 0.61803398875) % 1,
        peak: depth,
        held: depth > 0.05,
      });
    }
  }

  function updateLightPeak() {
    for (const wave of local.lightWaves) {
      if (!wave.held) continue;
      const depth = (getVisualPercent(wave.key) ?? 0) / 100;
      if (depth <= 0.05) wave.held = false;
      else wave.peak = Math.max(wave.peak, depth);
    }
  }

  function selectKey(key) {
    if (key < 0 || key >= KEY_COUNT) return;
    if (local.selected !== key) {
      local.selected = key;
      local.history = [];
      chart?.clear();
      store.set('selected', key);
    }
    triggerLight(key);
    if (!local.simulate) {
      local.previewPressedKeys.add(key);
      const oldTimer = local.previewPressTimers.get(key);
      if (oldTimer) clearTimeout(oldTimer);
      local.previewPressTimers.set(
        key,
        setTimeout(() => {
          local.previewPressedKeys.delete(key);
          local.previewPressTimers.delete(key);
          renderKeypad();
          syncModel3D();
        }, 180),
      );
      if (local.deviceLayer?.layer === local.layer) {
        device.send('light_control', { kind: 'hit', key, layer: local.layer, id: local.lightHitID });
      }
    }
    renderAll();
  }

  /* ------------------------------------------------------------------------ */
  /* DOM İskeleti                                                             */
  /* ------------------------------------------------------------------------ */

  rootEl.innerHTML = `
    <div class="h4-live">
      <!-- Canlı hız ve güç durumu -->
      <section class="h4-card" aria-labelledby="h4-rate-title">
        <div class="h4-card-head">
          <div>
            <h2 class="h4-title" id="h4-rate-title">Canlı hız ve güç durumu</h2>
            <p class="h4-sub">C6 ve S3 ölçümü · son yaklaşık 1 saniye</p>
          </div>
          <span class="h4-badge h4-hidden" data-el="rate-badge"></span>
        </div>
        <div data-el="rate-body"></div>
      </section>

      <!-- Bluetooth cihazları -->
      <section class="h4-card" data-el="ble-card" aria-labelledby="h4-ble-title">
        <div class="h4-card-head">
          <div>
            <h2 class="h4-title" id="h4-ble-title">Bluetooth cihazları</h2>
            <p class="h4-sub">Adlar bu tarayıcıda düzenlenebilir etiketlerdir</p>
          </div>
          <button type="button" class="h4-btn" data-el="ble-search">Cihazı ara</button>
        </div>
        <div class="h4-ble-slots" data-el="ble-slots"></div>
        <p class="h4-note">Layer + alt sıradaki sol, orta veya sağ tuşla cihazı seç. Adları Ayarlar… → Bluetooth bölümünde veya buradan düzenle.</p>
      </section>

      <!-- Ana görünüm: Cihaz görünümü + Anlık basılma & Sinyal geçmişi -->
      <div class="h4-main-grid">
        <section class="h4-card" aria-labelledby="h4-view-title">
          <div class="h4-card-head">
            <div>
              <h2 class="h4-title" id="h4-view-title">Cihaz görünümü</h2>
              <p class="h4-sub" data-el="view-sub">Sürükle: döndür · kaydır: yakınlaştır</p>
            </div>
            <div class="h4-seg" role="group" aria-label="Görünüm">
              <button type="button" data-el="btn-3d">3B</button>
              <button type="button" data-el="btn-2d">2B</button>
            </div>
          </div>

          <div class="h4-viewport">
            <span class="h4-badge h4-overlay-badge h4-hidden" data-el="conn-badge"></span>
            <div class="h4-model3d-host h4-hidden" data-el="model3d-host"></div>
            <div class="h4-keypad-wrap" data-el="keypad-wrap"></div>
          </div>
          <p class="h4-note h4-hidden" data-el="view-note"></p>

          <div class="h4-toggles">
            <label class="h4-switch"><input type="checkbox" data-el="toggle-sim"> Simülasyon</label>
            <label class="h4-switch"><input type="checkbox" data-el="toggle-light" checked> Işık önizleme</label>
          </div>
          <div class="h4-hidden" data-el="sim-controls">
            <div class="h4-sim-bar">
              <span>Demo</span>
              <input type="range" min="0" max="100" step="1" value="0" data-el="sim-slider" aria-label="Demo basılma derinliği">
              <span class="mono-num" data-el="sim-pct">0%</span>
              <button type="button" class="h4-btn" data-el="sim-btn">Bas</button>
            </div>
            <p class="h4-note">Simülasyon sensör verisini değiştirmez.</p>
          </div>
        </section>

        <div class="h4-stack" data-el="usb-right-col">
          <section class="h4-card" aria-labelledby="h4-press-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-press-title">Anlık basılma</h2>
                <p class="h4-sub" data-el="press-sub">Seçili tuş: KEY 4</p>
              </div>
              <span class="h4-badge" data-el="stream-badge">BAĞLANTI BEKLENİYOR</span>
            </div>
            <div class="h4-press-row">
              <div class="h4-press-big" data-el="press-pct">— %</div>
              <div class="h4-adc-col">
                <div class="h4-metric-lbl">HAM ADC</div>
                <div class="h4-adc-val" data-el="press-adc">—</div>
              </div>
            </div>
            <div class="h4-progress" aria-hidden="true">
              <div class="h4-progress-fill" data-el="press-bar"></div>
              <div class="h4-progress-mark" data-el="press-mark"></div>
            </div>
            <p class="h4-note" data-el="threshold-info"></p>
          </section>

          <section class="h4-card" aria-labelledby="h4-chart-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-chart-title">Sinyal geçmişi</h2>
                <p class="h4-sub" data-el="chart-sub">Ham ADC · 0–4095 · KEY 4</p>
              </div>
            </div>
            <div class="h4-chart-box" data-el="chart-host">
              <div class="h4-chart-empty" data-el="chart-empty">
                <div class="h4-chart-empty-icon" aria-hidden="true">
                  <svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
                    <path d="M2 12h3l2.5-6 3 12 2.5-9 2 5 1.5-2H22"/>
                  </svg>
                </div>
                <strong style="font-size:12.5px">Sinyal bekleniyor</strong>
                <span class="h4-sub">Cihaz bağlandığında grafik burada görünür</span>
              </div>
            </div>
          </section>
        </div>
      </div>

      <!-- Gelişmiş özellikler açılır bölümü -->
      <div class="h4-row-between">
        <button type="button" class="h4-btn" data-el="toggle-adv" aria-expanded="false">
          ▾ Gelişmiş özellikler
        </button>
      </div>

      <div class="h4-stack h4-hidden" data-el="adv-section">
        <div class="h4-two-col">
          <section class="h4-card" aria-labelledby="h4-cal-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-cal-title">Kalibrasyon</h2>
                <p class="h4-sub">Tuş başına serbest ve tam basılı değerleri</p>
              </div>
            </div>
            <p class="h4-note" data-el="cal-summary" style="font-size:12px;margin-bottom:10px"></p>
            <div class="h4-btn-row" style="margin-bottom:8px">
              <button type="button" class="h4-btn" data-el="cal-all-free">Tüm serbest konumları kaydet</button>
            </div>
            <div class="h4-btn-row">
              <button type="button" class="h4-btn" data-el="cal-sel-free">Seçili: serbest</button>
              <button type="button" class="h4-btn" data-el="cal-sel-pressed">Seçili: tam basılı</button>
            </div>
            <p class="h4-note">Bu değerler yalnızca bu tarayıcıda saklanır.</p>
          </section>

          <section class="h4-card" aria-labelledby="h4-diag-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-diag-title">Kanal tanılama</h2>
                <p class="h4-sub">Her tuş için bağlı olduğu ham ADC kanalını eşle</p>
              </div>
              <button type="button" class="h4-btn" data-el="diag-reset">Min / maks sıfırla</button>
            </div>
            <div class="h4-diag-grid" data-el="diag-grid"></div>
            <p class="h4-note">Aynı kanalı seçersen iki tuşun kanalları yer değiştirir. Kalibrasyon yokken tuş hareketi yaklaşık gösterilir; kesin derinlik için kalibrasyon yap.</p>
          </section>
        </div>

        <div class="h4-three-col">
          <section class="h4-card" aria-labelledby="h4-wiz-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-wiz-title">12 tuş kalibrasyonu</h2>
                <p class="h4-sub">Ölçümler tamamlanana kadar mevcut değerler korunur</p>
              </div>
            </div>
            <div data-el="wiz-body" class="h4-stack" style="gap:10px"></div>
          </section>

          <section class="h4-card" aria-labelledby="h4-curve-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-curve-title">Tepki eğrisi</h2>
                <p class="h4-sub">Kalibrasyonlu sensör yüzdesine uygulanır</p>
              </div>
            </div>
            <div class="h4-stack" style="gap:10px">
              <label class="h4-switch"><input type="checkbox" data-el="curve-all"> Tüm tuşlara uygula</label>
              <div class="h4-row-between">
                <span data-el="curve-key-lbl" style="font-size:12px;font-weight:600">KEY 4</span>
                <input type="range" min="0.4" max="2.5" step="0.05" value="1" data-el="curve-slider" style="flex:1" aria-label="Tepki eğrisi üssü">
                <span class="mono-num" data-el="curve-val" style="font-size:12px">1.00×</span>
              </div>
              <div class="h4-btn-row">
                <button type="button" class="h4-btn" data-el="curve-early">Erken tepki</button>
                <button type="button" class="h4-btn" data-el="curve-linear">Doğrusal</button>
                <button type="button" class="h4-btn" data-el="curve-soft">Yumuşak başlangıç</button>
              </div>
              <p class="h4-note">1,00 doğrusal; düşük değer erken, yüksek değer geç tepki verir. Mevcut ayarlar varsayılan olarak değişmez.</p>
            </div>
          </section>

          <section class="h4-card" aria-labelledby="h4-noise-title">
            <div class="h4-card-head">
              <div>
                <h2 class="h4-title" id="h4-noise-title">Boşta gürültü</h2>
                <p class="h4-sub">Tüm tuşlar bırakılmışken 5 saniye ölç</p>
              </div>
            </div>
            <div class="h4-stack" style="gap:8px">
              <div data-el="noise-trigger" style="font-size:12px">Seçili tuş tetik durumu: SERBEST · Yerel test</div>
              <div>
                <button type="button" class="h4-btn" data-el="noise-start">Ölçümü başlat</button>
              </div>
              <p class="h4-note" data-el="noise-msg"></p>
              <div data-el="noise-result"></div>
            </div>
          </section>
        </div>
      </div>

      <!-- Sensör verisinin USB portu / köprü hazırlığı -->
      <section class="h4-card" aria-labelledby="h4-serial-title">
        <div class="h4-card-head">
          <div>
            <h2 class="h4-title" id="h4-serial-title">Sensör verisinin USB portu</h2>
            <p class="h4-sub">Doğrudan C6 veya S3 üzerinden test için Web Serial bağlantısı</p>
          </div>
          <span class="h4-badge" data-el="serial-status-badge">Sensör verisi bekleniyor</span>
        </div>
        <div class="h4-row-between">
          <span style="font-size:12px" data-el="serial-info">Bağlı port yok.</span>
          <div class="h4-btn-row">
            <button type="button" class="h4-btn" data-el="demo-toggle">Demo akışını başlat</button>
            <button type="button" class="h4-btn" data-el="serial-connect">USB Seri Port Seç</button>
          </div>
        </div>
        <p class="h4-note">Doğrudan testte C6, kablosuz köprü testinde S3 portunu seç. Kablosuz test için S3 üzerinde uyumlu sensör köprüsü gerekir; HID modundaki S3 seri port göstermeyebilir.</p>
      </section>

      <!-- Sinyal oturumları (JSONL kayıt ve dışa aktarma) -->
      <section class="h4-card" aria-labelledby="h4-logs-title">
        <div class="h4-card-head">
          <div>
            <h2 class="h4-title" id="h4-logs-title">Sinyal oturumları</h2>
            <p class="h4-sub">Tarayıcı oturum kaydı · JSONL dışa aktarma</p>
          </div>
          <div class="h4-btn-row">
            <label class="h4-switch" style="font-size:12px"><input type="checkbox" data-el="log-auto" checked> Otomatik kaydet</label>
            <button type="button" class="h4-btn" data-el="log-toggle">Kaydı başlat</button>
          </div>
        </div>
        <div class="h4-stack" style="gap:8px" data-el="log-list">
          <div class="studio-empty">
            <div class="studio-empty-icon" aria-hidden="true">
              <svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
                <path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8Z"/>
                <path d="M14 2v6h6M8 13h8M8 17h5"/>
              </svg>
            </div>
            <div class="studio-empty-text"><span>Henüz oturum kaydı yok.</span></div>
          </div>
        </div>
        <p class="h4-note">Sıra boşlukları yalnız tespit edilenleri gösterir; tüm verinin eksiksiz ulaştığını veya sensör doğruluğunu kanıtlamaz.</p>
      </section>
    </div>
  `;

  const q = (name) => rootEl.querySelector(`[data-el="${name}"]`);

  // Grafik kurulumu
  const chart = createSignalChart(q('chart-host'), {
    min: 0,
    max: 4095,
    maxPoints: 120,
  });

  // 2B KeyPad oluşturma (bir kez; içerikleri güncellenir)
  const keypadWrap = q('keypad-wrap');
  keypadWrap.innerHTML = `
    <div class="h4-keypad">
      <div class="h4-keypad-top">
        <button type="button" class="h4-layer-btn" data-el="kp-layer" aria-label="Sonraki katmana geç; uygulama önizlemesi">LAYER</button>
        <div class="h4-layer-leds" aria-label="Düzenlenen katman göstergesi; canlı cihaz durumu değil">
          <span class="h4-layer-led" data-layer-led="0"></span>
          <span class="h4-layer-led" data-layer-led="1"></span>
          <span class="h4-layer-led" data-layer-led="2"></span>
          <span class="h4-layer-led" data-layer-led="3"></span>
        </div>
        <div class="h4-encoder" role="img" aria-label="Encoder; canlı veri yok"></div>
      </div>
      <div class="h4-keygrid" data-el="kp-grid"></div>
    </div>
  `;
  const kpGrid = q('kp-grid');
  const kpKeys = new Array(KEY_COUNT);
  const kpLeds = new Array(KEY_COUNT);
  for (let pos = 0; pos < KEY_COUNT; pos++) {
    const i = (pos % 3) * 4 + Math.floor(pos / 3);
    const cell = document.createElement('div');
    cell.className = 'h4-key-cell';
    const led = document.createElement('div');
    led.className = 'h4-key-led';
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'h4-key-btn';
    btn.setAttribute('aria-label', `${Math.floor(i / 4) + 1}. sütun, ${(i % 4) + 1}. satır, KEY ${i}`);
    btn.innerHTML = `<small>K${i}</small><span>—</span>`;
    btn.addEventListener('click', () => selectKey(i));
    cell.appendChild(led);
    cell.appendChild(btn);
    kpGrid.appendChild(cell);
    kpKeys[i] = btn;
    kpLeds[i] = led;
  }

  // Kanal tanılama ızgarası (bir kez oluşturulur, değerler güncellenir)
  const diagGrid = q('diag-grid');
  const diagCells = new Array(KEY_COUNT);
  for (let pos = 0; pos < KEY_COUNT; pos++) {
    const i = (pos % 3) * 4 + Math.floor(pos / 3);
    const row = Math.floor(pos / 3) + 1;
    const col = (pos % 3) + 1;
    const cell = document.createElement('div');
    cell.className = 'h4-diag-cell';
    const options = Array.from({ length: KEY_COUNT }, (_, ch) => `<option value="${ch}">Eşle · ADC ${ch}</option>`).join('');
    cell.innerHTML = `
      <div class="h4-row-between">
        <span style="opacity:0.75">${row}. sıra · ${col}. sütun</span>
        <strong>KEY ${i}</strong>
      </div>
      <select aria-label="KEY ${i} ADC kanalı">${options}</select>
      <div class="h4-row-between">
        <span class="h4-diag-val">—</span>
        <span class="h4-diag-pct" style="opacity:0.85">—</span>
      </div>
      <div class="h4-row-between" style="opacity:0.75">
        <span class="h4-diag-range">—</span>
        <span class="h4-diag-trig"></span>
      </div>
    `;
    const sel = cell.querySelector('select');
    sel.addEventListener('change', () => {
      const ch = Number(sel.value);
      const nextMap = swapChannelMapping(getChannelMap(), ch, i);
      store.set('config.testChannelMap', nextMap);
      if (local.rawValues) {
        local.values = nextMap.map((c) => local.rawValues[c]);
      }
      local.history = [];
      chart.clear();
      local.ranges = Array.from({ length: KEY_COUNT }, () => null);
      local.lightPressed = Array(KEY_COUNT).fill(null);
      renderAll();
    });
    cell.addEventListener('click', (e) => {
      if (e.target.tagName !== 'SELECT') selectKey(i);
    });
    diagGrid.appendChild(cell);
    diagCells[i] = {
      root: cell,
      select: sel,
      val: cell.querySelector('.h4-diag-val'),
      pct: cell.querySelector('.h4-diag-pct'),
      range: cell.querySelector('.h4-diag-range'),
      trig: cell.querySelector('.h4-diag-trig'),
    };
  }

  /* ------------------------------------------------------------------------ */
  /* 3B Model Görünümü (H3 model3d.js veya 2B fallback)                       */
  /* ------------------------------------------------------------------------ */

  let modelLoading = false;
  async function syncViewMode() {
    const btn3d = q('btn-3d');
    const btn2d = q('btn-2d');
    const host3d = q('model3d-host');
    const wrap2d = q('keypad-wrap');
    const viewSub = q('view-sub');
    const viewNote = q('view-note');

    btn3d.classList.toggle('is-active', local.show3D);
    btn2d.classList.toggle('is-active', !local.show3D);

    if (!local.show3D) {
      host3d.classList.add('h4-hidden');
      wrap2d.classList.remove('h4-hidden');
      viewSub.textContent = '2B cihaz görünümü';
      viewNote.classList.add('h4-hidden');
      return;
    }

    if (local.model3dFailed) {
      host3d.classList.add('h4-hidden');
      wrap2d.classList.remove('h4-hidden');
      viewSub.textContent = '2B cihaz görünümü (3B yedek)';
      viewNote.textContent = local.model3dNote || '3B modülü kullanılamıyor; 2B görünüme devam ediliyor.';
      viewNote.classList.remove('h4-hidden');
      return;
    }

    if (!local.modelView && !modelLoading) {
      modelLoading = true;
      host3d.classList.remove('h4-hidden');
      wrap2d.classList.add('h4-hidden');
      viewSub.textContent = 'Sürükle: döndür · kaydır: yakınlaştır';
      try {
        const mod = await import('./model3d.js');
        if (typeof mod?.createModelView !== 'function') {
          throw new Error('createModelView bulunamadı');
        }
        if (disposed) return;
        local.modelView = mod.createModelView(host3d, {
          onKeyClick: (i) => selectKey(i),
          onLayerClick: () => {
            local.layer = (local.layer + 1) % LAYER_COUNT;
            store.set('layer', local.layer);
            renderAll();
          },
        });
        syncModel3D();
      } catch (err) {
        local.model3dFailed = true;
        local.model3dNote = '3B görünüm yüklenemedi; 2B görünüm kullanılıyor.';
        host3d.classList.add('h4-hidden');
        wrap2d.classList.remove('h4-hidden');
        viewSub.textContent = '2B cihaz görünümü (3B yedek)';
        viewNote.textContent = local.model3dNote;
        viewNote.classList.remove('h4-hidden');
      } finally {
        modelLoading = false;
      }
    } else if (local.modelView) {
      host3d.classList.remove('h4-hidden');
      wrap2d.classList.add('h4-hidden');
      viewSub.textContent = 'Sürükle: döndür · kaydır: yakınlaştır';
      viewNote.classList.add('h4-hidden');
      syncModel3D();
    }
  }

  function currentLedColors() {
    const cfg = getConfig();
    const light = cfg.layers?.[local.layer]?.light;
    const nowSec = performance.now() / 1000;
    const baseBrightness = Number.isFinite(cfg.brightness) ? cfg.brightness / 100 : 0.6;
    const layerBrightness = Number.isFinite(light?.brightness) ? light.brightness / 100 : 0.6;
    const effectiveScale = layerBrightness > 0 ? Math.min(baseBrightness, layerBrightness) / layerBrightness : 0;
    const visualPercents = Array.from({ length: KEY_COUNT }, (_, i) => getVisualPercent(i) ?? 0);
    return computeLedColors({
      light,
      active: local.lightingPreview,
      timeSec: nowSec,
      brightnessScale: effectiveScale,
      keyLightHits: local.keyLightHits,
      keyLightHues: local.keyLightHues,
      lightWaves: local.lightWaves,
      visualPercents,
    });
  }

  function syncModel3D() {
    if (!local.modelView) return;
    try {
      for (let i = 0; i < KEY_COUNT; i++) {
        local.modelView.setKeyDepth?.(i, Math.max(0, Math.min(1, getDisplayedPercent(i) / 100)));
      }
      local.modelView.setLeds?.(currentLedColors());
      local.modelView.setLayer?.(local.layer);
      local.modelView.setLayerPressed?.(Boolean(local.deviceLayer?.pressed));
      local.modelView.setHighlightedKeys?.([]);
    } catch {
      // 3B güncelleme hatası 2B akışı bozmaz
    }
  }

  /* ------------------------------------------------------------------------ */
  /* Render Fonksiyonları                                                     */
  /* ------------------------------------------------------------------------ */

  function renderRateAndBridge() {
    const badge = q('rate-badge');
    const body = q('rate-body');
    const r = local.rateStatus;
    const b = local.bridgeStatus;

    if (!r || !r.stats_valid) {
      badge.classList.add('h4-hidden');
      body.innerHTML = `
        <div class="studio-empty">
          <div class="studio-empty-icon" aria-hidden="true">
            <svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
              <path d="M2 12h3l2.5-6 3 12 2.5-9 2 5 1.5-2H22"/>
            </svg>
          </div>
          <div class="studio-empty-text"><span>Kartın hız bilgisi bekleniyor.</span></div>
        </div>
      `;
      return;
    }

    badge.classList.remove('h4-hidden', 'is-accent');
    badge.textContent = r.active ? 'AKTİF' : 'BEKLEMEDE';
    if (r.active) badge.classList.add('is-accent');

    const scanTarget = r.active ? 1000 : 100;
    const sendTarget = r.active ? 1000 : r.app_open ? 100 : 10;
    const scanRate = r.interval_ms > 0 ? Math.round((r.scans * 1000) / r.interval_ms) : 0;
    const sendRate = r.interval_ms > 0 ? Math.round((r.submitted * 1000) / r.interval_ms) : 0;

    let gateHtml = '';
    if (r.gate_enabled && r.gate_on_us != null && r.interval_ms > 0) {
      const pct = Math.min(100, (r.gate_on_us / (r.interval_ms * 1000)) * 100);
      gateHtml = `
        <div class="h4-row-between" style="margin-top:10px;font-size:12px">
          <span>Komutlanan analog besleme</span>
          <strong style="color:var(--accent, #a6f0cf);font-variant-numeric:tabular-nums">${pct.toFixed(1)}%</strong>
        </div>
        <div class="h4-progress" style="margin-top:5px"><div class="h4-progress-fill" style="width:${pct.toFixed(1)}%"></div></div>
        <p class="h4-note">Bu oran GPIO açma süresidir; voltaj ve güç tüketimi ölçümü değildir.</p>
      `;
    }

    const bridgeDetails = b
      ? `<p class="h4-note">S3 köprü: USB ${b.usb ?? 0} · Düşen ${b.usb_drop ?? 0} · Geçersiz ${b.invalid ?? 0} · Yeniden başlatma ${b.restarts ?? 0} · Bekleyen ${b.pending ?? 0}</p>`
      : '';

    body.innerHTML = `
      <div class="h4-metrics-4">
        <div>
          <div class="h4-metric-lbl">C6 tarama</div>
          <div class="h4-metric-val">${scanRate} Hz</div>
          <div class="h4-metric-note">Hedef: ${scanTarget} Hz</div>
        </div>
        <div>
          <div class="h4-metric-lbl">C6 gönderim</div>
          <div class="h4-metric-val">${sendRate} Hz</div>
          <div class="h4-metric-note">Hedef: ${sendTarget} Hz</div>
        </div>
        <div>
          <div class="h4-metric-lbl">S3 alım</div>
          <div class="h4-metric-val">${b ? `~${b.rx} / s` : '—'}</div>
          <div class="h4-metric-note">Alınan paket</div>
        </div>
        <div>
          <div class="h4-metric-lbl">Sıra boşluğu</div>
          <div class="h4-metric-val">${b ? String(b.sequence_gaps) : '—'}</div>
          <div class="h4-metric-note">Son aralık</div>
        </div>
      </div>
      <div class="h4-row-between h4-note" style="margin-top:10px">
        <span>${r.app_open ? 'Uygulama bildirimi: açık' : 'Uygulama bildirimi: kapalı'}</span>
        <span>${r.gate_enabled ? 'MOSFET kontrolü: açık' : 'MOSFET kontrolü: kapalı'}</span>
      </div>
      ${gateHtml}
      ${bridgeDetails}
      <p class="h4-note">C6 gönderimi radyo sürücüsüne iletilen örneklerdir; alınma garantisi değildir. MOSFET durumu enerji ölçümü değildir.</p>
    `;
  }

  function renderBLECard() {
    const bleCard = q('ble-card');
    const usingBLE = isUsingBLE();
    // "Cihazı ara" yalnız BLE zaten bağlıyken ya da seri (ESP-NOW) bağlantı açıkken kilitli; aksi halde
    // kullanıcı tıklamasıyla Web Bluetooth araması başlatılabilmeli (eskiden her durumda kilitliydi).
    bleCard.style.opacity = '1';
    q('ble-search').disabled = local.bleControlReady || (local.conn.connected && (local.conn.kind === 'serial' || local.conn.kind === 'hid'));

    const names = store.get('bleSlots') || ['Cihaz 1', 'Cihaz 2', 'Cihaz 3'];
    const slotsEl = q('ble-slots');
    slotsEl.style.opacity = usingBLE ? '1' : '0.45';
    slotsEl.innerHTML = '';
    for (let i = 0; i < 3; i++) {
      const box = document.createElement('div');
      box.className = 'h4-ble-slot';
      const input = document.createElement('input');
      input.type = 'text';
      input.maxLength = 28;
      input.value = names[i] || `Cihaz ${i + 1}`;
      input.disabled = !usingBLE;
      input.setAttribute('aria-label', `Bluetooth cihaz yuvası ${i + 1} adı`);
      input.addEventListener('change', () => {
        const next = [...(store.get('bleSlots') || ['Cihaz 1', 'Cihaz 2', 'Cihaz 3'])];
        next[i] = input.value.trim() || `Cihaz ${i + 1}`;
        store.set('bleSlots', next);
      });

      const status = document.createElement('div');
      status.className = 'h4-note';
      status.style.marginTop = '4px';
      status.textContent =
        local.bleSlotMask == null
          ? 'Durum bilinmiyor'
          : (local.bleSlotMask & (1 << i)) !== 0
            ? 'Kayıtlı'
            : 'Boş';

      box.appendChild(input);
      box.appendChild(status);
      if (local.bleSlotIndex === i) {
        box.classList.add('is-active-slot');
        const sel = document.createElement('div');
        sel.style.fontSize = '10px';
        sel.style.fontWeight = '700';
        sel.style.color = 'var(--accent, #a6f0ca)';
        sel.style.marginTop = '4px';
        sel.textContent = 'SEÇİLİ';
        box.appendChild(sel);
      }
      slotsEl.appendChild(box);
    }
  }

  function renderKeypad() {
    const layerBtn = q('kp-layer');
    layerBtn.classList.toggle('is-pressed', Boolean(local.deviceLayer?.pressed));

    rootEl.querySelectorAll('[data-layer-led]').forEach((el) => {
      const idx = Number(el.dataset.layerLed);
      el.classList.toggle('is-on', idx === local.layer);
    });

    const colors = currentLedColors();
    for (let i = 0; i < KEY_COUNT; i++) {
      const btn = kpKeys[i];
      const led = kpLeds[i];
      const depth = getDisplayedPercent(i) / 100;
      const pct = getVisualPercent(i);
      const valText =
        pct !== null
          ? `${Math.round(pct)}%`
          : local.values
            ? String(local.values[i])
            : '—';
      btn.style.setProperty('--depth', depth.toFixed(3));
      btn.classList.toggle('is-selected', i === local.selected);
      btn.classList.toggle('is-triggered', Boolean(local.triggerStates[i]));
      btn.querySelector('span').textContent = valText;

      const c = colors[i];
      if (c && c !== '#000000' && local.lightingPreview) {
        led.style.background = c;
        led.style.opacity = '0.85';
      } else {
        led.style.background = 'transparent';
        led.style.opacity = '0';
      }
    }
  }

  function renderRightColumn() {
    const rightCol = q('usb-right-col');
    rightCol.classList.toggle('h4-hidden', isUsingBLE());

    // Connection badge inside Cihaz görünümü
    const connBadge = q('conn-badge');
    connBadge.classList.remove('is-warn', 'is-demo', 'is-ble', 'h4-hidden');
    if (local.isDemoStream && local.values) {
      connBadge.textContent = 'DEMO VERİSİ · GERÇEK DEĞİL';
      connBadge.classList.add('is-demo');
    } else if (!isDeviceVisible()) {
      connBadge.textContent = 'Cihaz bağlı değil';
      connBadge.classList.add('is-warn');
    } else if (local.bluetoothHIDPresent && !isFreshSensor()) {
      connBadge.textContent = 'BLE klavye algılandı · sensör verisi yok';
      connBadge.classList.add('is-ble');
    } else {
      connBadge.classList.add('h4-hidden');
    }

    // Anlık basılma (Native.swift: max calibrated key)
    let currentKey = null;
    let currentPress = null;
    for (let k = 0; k < KEY_COUNT; k++) {
      const p = getPercent(k);
      if (p !== null && (currentPress === null || p > currentPress)) {
        currentPress = p;
        currentKey = k;
      }
    }

    const streamBadge = q('stream-badge');
    streamBadge.classList.remove('is-accent', 'is-warn', 'is-demo');
    if (local.values == null) {
      streamBadge.textContent = 'BAĞLANTI BEKLENİYOR';
      streamBadge.classList.add('is-warn');
    } else if (local.isDemoStream) {
      streamBadge.textContent = 'DEMO · TASLAK';
      streamBadge.classList.add('is-demo');
    } else {
      streamBadge.textContent = 'USB · CANLI';
      streamBadge.classList.add('is-accent');
    }

    q('press-sub').textContent =
      currentKey !== null && currentKey !== local.selected
        ? `En derin: KEY ${currentKey} · Grafik: KEY ${local.selected}`
        : `Seçili tuş: KEY ${local.selected}`;

    q('press-pct').textContent = currentPress !== null ? `${currentPress.toFixed(1)}%` : '— %';
    q('press-adc').textContent =
      currentKey !== null && local.values
        ? String(local.values[currentKey])
        : local.values
          ? String(local.values[local.selected])
          : '—';
    q('press-bar').style.width = `${(currentPress ?? 0).toFixed(1)}%`;

    const cfg = getConfig();
    const hall = cfg.hall?.[local.selected] || DEFAULT_HALL_CONFIG;
    q('press-mark').style.left = `${Math.max(0, Math.min(100, hall.point))}%`;
    q('threshold-info').textContent =
      hall.mode === 'Rapid Trigger'
        ? `KEY ${local.selected} · Rapid Trigger (+%${hall.press} / -%${hall.release}, sınır %${hall.min}–%${hall.max}) · Tetik: ${local.triggerStates[local.selected] ? 'BASILI' : 'SERBEST'}`
        : `KEY ${local.selected} · Geleneksel (Aktivasyon: %${hall.point}, Histerezis: %${hall.hysteresis}) · Tetik: ${local.triggerStates[local.selected] ? 'BASILI' : 'SERBEST'}`;

    q('chart-sub').textContent = `Ham ADC · 0–4095 · KEY ${local.selected}`;
    q('chart-empty').classList.toggle('h4-hidden', local.history.length > 0);
  }

  function renderAdvanced() {
    const advSec = q('adv-section');
    const toggleBtn = q('toggle-adv');
    toggleBtn.setAttribute('aria-expanded', String(local.showAdvanced));
    toggleBtn.textContent = local.showAdvanced ? '▴ Gelişmiş özellikler' : '▾ Gelişmiş özellikler';
    advSec.classList.toggle('h4-hidden', !local.showAdvanced);
    if (!local.showAdvanced) return;

    const cfg = getConfig();
    const map = getChannelMap();
    const ch = map[local.selected];
    const cal = cfg.calibration?.[ch] || {};
    q('cal-summary').textContent = `KEY ${local.selected} (ADC ${ch}) — Serbest: ${cal.free ?? '—'} · Basılı: ${cal.pressed ?? '—'}`;
    q('cal-all-free').disabled = local.values == null;
    q('cal-sel-free').disabled = local.values == null;
    q('cal-sel-pressed').disabled = local.values == null;

    // Kanal tanılama
    for (let i = 0; i < KEY_COUNT; i++) {
      const d = diagCells[i];
      d.root.classList.toggle('is-selected', i === local.selected);
      if (Number(d.select.value) !== map[i]) d.select.value = String(map[i]);
      const v = local.values ? local.values[i] : null;
      d.val.textContent = v == null ? '—' : String(v);
      d.val.classList.toggle('is-warn', v === 0 || v === 4095);
      const p = getPercent(i);
      d.pct.textContent = p == null ? '—' : `${Math.round(p)}%`;
      const r = local.ranges[i];
      d.range.textContent = r ? `${r.min} – ${r.max}` : '—';
      d.trig.textContent = p == null ? '' : local.triggerStates[i] ? 'BASILI' : 'SERBEST';
    }

    // 12 tuş kalibrasyon sihirbazı
    const wizBody = q('wiz-body');
    const fresh = isFreshSensor();
    let wizHtml = '';
    if (!local.wizardActive) {
      wizHtml += `<div><button type="button" class="h4-btn" data-wiz="start" ${fresh ? '' : 'disabled'}>Kalibrasyonu başlat</button></div>`;
    } else if (!local.wizardFree) {
      wizHtml += `
        <div style="font-size:13px">Tüm tuşları bırak.</div>
        <div><button type="button" class="h4-btn" data-wiz="free" ${local.sensorCapture ? 'disabled' : ''}>Serbest konumları ölç · 0,8 sn</button></div>
      `;
    } else if (local.wizardStep < KEY_COUNT) {
      const pos = local.wizardStep;
      const targetKey = PHYSICAL_ORDER[pos];
      wizHtml += `
        <div style="font-size:13px">${Math.floor(pos / 3) + 1}. sıra · ${(pos % 3) + 1}. sütun (KEY ${targetKey}) — sonuna kadar bas ve tut</div>
        <div class="h4-progress"><div class="h4-progress-fill" style="width:${((pos / 12) * 100).toFixed(1)}%"></div></div>
        <div><button type="button" class="h4-btn" data-wiz="pressed" ${local.sensorCapture ? 'disabled' : ''}>Basılı konumu ölç · 0,8 sn</button></div>
      `;
    } else {
      const canSave = isWizardAllReleased(local.rawValues, local.wizardFree, local.wizardPressed);
      wizHtml += `
        <div class="h4-note" style="margin:0">Kaydetmeden önce tüm tuşları bırak.</div>
        <div><button type="button" class="h4-btn is-primary" data-wiz="save" ${canSave ? '' : 'disabled'}>12 tuşu kaydet</button></div>
      `;
    }
    if (local.wizardActive) {
      wizHtml += `<div><button type="button" class="h4-btn" data-wiz="cancel">İptal</button></div>`;
    }
    if (local.wizardMessage) {
      wizHtml += `<p class="h4-note" style="margin:0">${local.wizardMessage}</p>`;
    }
    wizBody.innerHTML = wizHtml;

    // Tepki eğrisi
    const curveVal = getResponseCurve(cfg, local.selected, map);
    q('curve-key-lbl').textContent = `KEY ${local.selected}`;
    q('curve-slider').value = String(curveVal);
    q('curve-val').textContent = `${curveVal.toFixed(2)}×`;

    // Boşta gürültü
    const trigEl = q('noise-trigger');
    trigEl.textContent = `Seçili tuş tetik durumu: ${local.triggerStates[local.selected] ? 'BASILI' : 'SERBEST'} · Yerel test`;
    trigEl.style.color = local.triggerStates[local.selected] ? 'var(--accent, #a6f0cf)' : 'var(--muted, #94a39d)';
    q('noise-start').disabled = !fresh || local.sensorCapture !== null || local.wizardActive;
    q('noise-msg').textContent = local.noiseMessage;

    const noiseResEl = q('noise-result');
    if (local.noiseResult) {
      const nr = local.noiseResult;
      const cells = PHYSICAL_ORDER.map((key) => {
        const c = map[key];
        return `<div>K${key}: Δ${nr.spans[c]} · σ${nr.deviations[c].toFixed(1)}</div>`;
      }).join('');
      noiseResEl.innerHTML = `
        <div style="font-size:12px;font-variant-numeric:tabular-nums">${nr.samples} farklı örnek · ${nr.elapsed.toFixed(1)} sn</div>
        <div class="h4-noise-grid">${cells}</div>
        <p class="h4-note">Δ: en büyük–en küçük ADC; σ: standart sapma. Ölçüm tanı koymaz.</p>
      `;
    } else {
      noiseResEl.innerHTML = '';
    }
  }

  function renderSerialAndLogs() {
    const sb = q('serial-status-badge');
    const si = q('serial-info');
    sb.classList.remove('is-accent', 'is-demo', 'is-warn');
    if (local.conn.connected && (local.conn.kind === 'serial' || local.conn.kind === 'hid')) {
      sb.textContent = local.conn.kind === 'hid' ? 'USB v2 (HID) · Bağlı' : 'USB Seri · Bağlı';
      sb.classList.add('is-accent');
      si.textContent = `Aktif: ${local.conn.info || (local.conn.kind === 'hid' ? 'WebHID v2 cihazı' : 'Web Serial portu')}`;
    } else if (local.isDemoStream && local.values) {
      sb.textContent = 'Demo akışı';
      sb.classList.add('is-demo');
      si.textContent = 'Gerçek seri port bağlı değil; demo verisi izleniyor.';
    } else if (local.conn.connected && local.conn.kind === 'ble') {
      sb.textContent = 'BLE · Sensör akışı yok';
      si.textContent = local.conn.info || 'Bluetooth kontrol bağlantısı aktif.';
    } else {
      sb.textContent = 'Sensör verisi bekleniyor';
      si.textContent = local.conn.info || 'Bağlı port yok.';
    }

    const demoBtn = q('demo-toggle');
    if (demoBtn) {
      const demoActive = Boolean(device.demo?.active || local.isDemoStream);
      demoBtn.disabled = Boolean(local.conn.connected);
      demoBtn.textContent = demoActive ? 'Demo akışını durdur' : 'Demo akışını başlat';
    }

    const logBtn = q('log-toggle');
    logBtn.textContent = local.activeRecorder ? 'Kaydı durdur' : 'Kaydı başlat';

    const listEl = q('log-list');
    const items = [];
    if (local.activeRecorder) items.push(local.activeRecorder.summary());
    for (const s of local.sessionSummaries) items.push(s);

    if (items.length === 0) {
      listEl.innerHTML = `
        <div class="studio-empty">
          <div class="studio-empty-icon" aria-hidden="true">
            <svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
              <path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8Z"/>
              <path d="M14 2v6h6M8 13h8M8 17h5"/>
            </svg>
          </div>
          <div class="studio-empty-text"><span>Henüz oturum kaydı yok.</span></div>
        </div>
      `;
      return;
    }

    listEl.innerHTML = '';
    for (const entry of items) {
      const row = document.createElement('div');
      row.className = 'h4-session-row';
      const demoTag = entry.demo ? `<span class="h4-badge is-demo">DEMO</span>` : '';
      const statusHtml = entry.closed
        ? `<span>${entry.duration.toFixed(1)} sn · ${entry.valid} örnek · ${entry.missing} sıra boşluğu · ${entry.invalid} geçersiz</span>` +
          (entry.completeness === 'unknown' ? `<span style="color:#f6c888">Tamlık bilinmiyor</span>` : '')
        : `<span style="color:var(--accent, #a6f0cf)">Kayıt sürüyor (${entry.valid} örnek)</span>`;

      row.innerHTML = `
        <div class="h4-btn-row">
          <strong>${entry.id}</strong>
          ${demoTag}
        </div>
        <div class="h4-btn-row">${statusHtml}</div>
      `;
      const dl = document.createElement('button');
      dl.type = 'button';
      dl.className = 'h4-btn';
      dl.textContent = 'JSONL indir';
      dl.addEventListener('click', () => {
        const s = entry.closed ? entry : local.activeRecorder?.summary();
        if (!s) return;
        const blob = new Blob([s.jsonl], { type: 'application/x-ndjson;charset=utf-8' });
        const url = URL.createObjectURL(blob);
        const a = document.createElement('a');
        a.href = url;
        a.download = `wireless-he-${s.id}${s.demo ? '-demo' : ''}.jsonl`;
        a.click();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
      });
      row.appendChild(dl);
      listEl.appendChild(row);
    }
  }

  function renderAll() {
    renderRateAndBridge();
    renderBLECard();
    renderKeypad();
    renderRightColumn();
    renderAdvanced();
    renderSerialAndLogs();
    syncModel3D();
  }

  /* ------------------------------------------------------------------------ */
  /* Ölçüm ve Kalibrasyon Aksiyonları                                         */
  /* ------------------------------------------------------------------------ */

  function setCurve(value, all) {
    const cfg = getConfig();
    const map = getChannelMap();
    const curves =
      Array.isArray(cfg.responseCurves) && cfg.responseCurves.length === KEY_COUNT
        ? [...cfg.responseCurves]
        : Array(KEY_COUNT).fill(1.0);
    const v = Math.min(2.5, Math.max(0.4, value));
    if (all) curves.fill(v);
    else curves[map[local.selected]] = v;
    store.set('config.responseCurves', curves);
    renderAll();
  }

  function captureSingle(pressed) {
    if (!local.values) return;
    const cfg = getConfig();
    const map = getChannelMap();
    const ch = map[local.selected];
    const nextCal = Array.from({ length: KEY_COUNT }, (_, i) => ({ ...(cfg.calibration?.[i] || {}) }));
    if (pressed) nextCal[ch].pressed = local.values[local.selected];
    else nextCal[ch].free = local.values[local.selected];
    store.set('config.calibration', nextCal);
    renderAll();
  }

  function captureAllFree() {
    if (!local.values) return;
    const cfg = getConfig();
    const map = getChannelMap();
    const nextCal = Array.from({ length: KEY_COUNT }, (_, i) => ({ ...(cfg.calibration?.[i] || {}) }));
    for (let i = 0; i < KEY_COUNT; i++) {
      nextCal[map[i]].free = local.values[i];
    }
    store.set('config.calibration', nextCal);
    renderAll();
  }

  function startWizard() {
    if (!isFreshSensor() || local.sensorCapture) {
      local.wizardMessage = 'Güncel sensör verisi bekleniyor.';
      renderAdvanced();
      return;
    }
    local.wizardActive = true;
    local.wizardStep = 0;
    local.wizardFree = null;
    local.wizardPressed = Array(KEY_COUNT).fill(null);
    local.wizardMap = getChannelMap();
    local.wizardMessage = 'Tüm tuşları bırak, ardından serbest ölçümü başlat.';
    renderAdvanced();
  }

  function cancelWizard(msg = 'Kalibrasyon iptal edildi; eski değerler korundu.') {
    local.sensorCapture = null;
    local.wizardActive = false;
    local.wizardMap = null;
    local.wizardMessage = msg;
    renderAdvanced();
  }

  function beginCapture(kind) {
    if (!isFreshSensor() || local.sensorCapture) {
      local.wizardMessage = 'Güncel sensör verisi bekleniyor.';
      renderAdvanced();
      return;
    }
    const map = getChannelMap();
    if (kind !== 'noise' && (!local.wizardActive || JSON.stringify(local.wizardMap) !== JSON.stringify(map))) {
      cancelWizard('Kanal eşlemesi değişti; yeniden başla.');
      return;
    }
    const key = kind === 'pressed' ? PHYSICAL_ORDER[local.wizardStep] : null;
    local.sensorCapture = {
      kind,
      started: performance.now(),
      mapping: map,
      key,
      samples: [],
    };
    if (kind === 'noise') {
      local.noiseResult = null;
      local.noiseMessage = 'Ölçülüyor: tuşlara dokunma.';
    } else {
      local.wizardMessage = 'Ölçülüyor; konumu koru.';
    }
    renderAdvanced();
  }

  function cancelSensorCapture(message) {
    if (!local.sensorCapture) return;
    const kind = local.sensorCapture.kind;
    local.sensorCapture = null;
    if (kind === 'noise') local.noiseMessage = message;
    else local.wizardMessage = message;
    renderAdvanced();
  }

  function receiveSensorCapture(raw) {
    const cap = local.sensorCapture;
    if (!cap) return;
    if (JSON.stringify(cap.mapping) !== JSON.stringify(getChannelMap())) {
      cancelSensorCapture('Kanal eşlemesi değişti; ölçüm iptal edildi.');
      return;
    }
    cap.samples.push(raw);
    const elapsed = (performance.now() - cap.started) / 1000;
    const duration = cap.kind === 'noise' ? 5.0 : 0.8;
    if (elapsed < duration) return;

    local.sensorCapture = null;
    if (cap.kind === 'noise') {
      const res = evaluateNoiseCapture(cap.samples, elapsed);
      if (!res.ok) {
        local.noiseMessage = res.error;
      } else {
        local.noiseResult = res;
        local.noiseMessage = 'Tuşlar bırakılmışsa bu değerler boşta değişimi gösterir.';
      }
    } else if (cap.kind === 'free') {
      const res = evaluateFreeCapture(cap.samples);
      if (!res.ok) {
        local.wizardMessage = res.error;
      } else {
        local.wizardFree = res.means;
        local.wizardMessage = 'İstenen tuşa sonuna kadar basıp ölçümü başlat ve basılı tut.';
      }
    } else if (cap.kind === 'pressed' && cap.key != null && local.wizardFree) {
      const ch = cap.mapping[cap.key];
      const res = evaluatePressedCapture(cap.samples, ch, local.wizardFree[ch]);
      if (!res.ok) {
        local.wizardMessage = res.error;
      } else {
        local.wizardPressed[ch] = res.value;
        local.wizardStep += 1;
        local.wizardMessage =
          local.wizardStep === KEY_COUNT
            ? 'Ölçüm tamamlandı. Eski kalibrasyonu değiştirmek için Kaydet’e bas.'
            : 'Sıradaki tuşa basıp basılı tut.';
      }
    }
    renderAdvanced();
  }

  function saveWizard() {
    if (
      !local.wizardActive ||
      local.wizardStep !== KEY_COUNT ||
      JSON.stringify(local.wizardMap) !== JSON.stringify(getChannelMap()) ||
      !isWizardAllReleased(local.rawValues, local.wizardFree, local.wizardPressed)
    ) {
      return;
    }
    const nextCal = Array.from({ length: KEY_COUNT }, (_, ch) => ({
      free: local.wizardFree[ch],
      pressed: local.wizardPressed[ch],
    }));
    store.set('config.calibration', nextCal);
    local.wizardActive = false;
    local.wizardMap = null;
    local.wizardMessage = '12 tuşun kalibrasyonu tarayıcıya kaydedildi.';
    renderAll();
  }

  /* ------------------------------------------------------------------------ */
  /* Kayıt Yönetimi                                                           */
  /* ------------------------------------------------------------------------ */

  function startRecording(portLabel, demo) {
    if (local.activeRecorder) return;
    local.activeRecorder = new SessionRecorder({ port: portLabel, demo });
    renderSerialAndLogs();
  }

  function stopRecording(reason = 'kullanıcı durdurdu') {
    if (!local.activeRecorder) return;
    const summary = local.activeRecorder.close(reason);
    local.activeRecorder = null;
    local.sessionSummaries.unshift(summary);
    if (local.sessionSummaries.length > 8) local.sessionSummaries.length = 8;
    renderSerialAndLogs();
  }

  /* ------------------------------------------------------------------------ */
  /* Etkileşim Dinleyicileri                                                  */
  /* ------------------------------------------------------------------------ */

  q('btn-3d').addEventListener('click', () => {
    local.show3D = true;
    store.set('preferences.studio-view-3d', true);
    syncViewMode();
  });
  q('btn-2d').addEventListener('click', () => {
    local.show3D = false;
    store.set('preferences.studio-view-3d', false);
    syncViewMode();
  });

  q('kp-layer').addEventListener('click', () => {
    local.layer = (local.layer + 1) % LAYER_COUNT;
    store.set('layer', local.layer);
    renderAll();
  });

  q('toggle-sim').addEventListener('change', (e) => {
    local.simulate = e.target.checked;
    q('sim-controls').classList.toggle('h4-hidden', !local.simulate);
    renderAll();
  });
  q('toggle-light').addEventListener('change', (e) => {
    local.lightingPreview = e.target.checked;
    renderKeypad();
    syncModel3D();
  });
  q('sim-slider').addEventListener('input', (e) => {
    const prev = local.demoDepth;
    local.demoDepth = Number(e.target.value);
    q('sim-pct').textContent = `${Math.round(local.demoDepth)}%`;
    if (local.simulate && prev < 10 && local.demoDepth >= 10) triggerLight(local.selected);
    updateLightPeak();
    q('sim-btn').textContent = local.demoDepth > 0 ? 'Bırak' : 'Bas';
    renderKeypad();
    syncModel3D();
  });
  q('sim-btn').addEventListener('click', () => {
    const prev = local.demoDepth;
    local.demoDepth = local.demoDepth > 0 ? 0 : 100;
    q('sim-slider').value = String(local.demoDepth);
    q('sim-pct').textContent = `${Math.round(local.demoDepth)}%`;
    q('sim-btn').textContent = local.demoDepth > 0 ? 'Bırak' : 'Bas';
    if (local.simulate && prev < 10 && local.demoDepth >= 10) triggerLight(local.selected);
    updateLightPeak();
    renderKeypad();
    syncModel3D();
  });

  q('toggle-adv').addEventListener('click', () => {
    local.showAdvanced = !local.showAdvanced;
    renderAdvanced();
  });

  q('cal-all-free').addEventListener('click', captureAllFree);
  q('cal-sel-free').addEventListener('click', () => captureSingle(false));
  q('cal-sel-pressed').addEventListener('click', () => captureSingle(true));
  q('diag-reset').addEventListener('click', () => {
    local.ranges = Array.from({ length: KEY_COUNT }, () => null);
    renderAdvanced();
  });

  q('wiz-body').addEventListener('click', (e) => {
    const btn = e.target.closest('[data-wiz]');
    if (!btn) return;
    const action = btn.dataset.wiz;
    if (action === 'start') startWizard();
    else if (action === 'free') beginCapture('free');
    else if (action === 'pressed') beginCapture('pressed');
    else if (action === 'save') saveWizard();
    else if (action === 'cancel') cancelWizard();
  });

  q('curve-all').addEventListener('change', (e) => {
    local.applyCurveAll = e.target.checked;
  });
  q('curve-slider').addEventListener('input', (e) => {
    setCurve(Number(e.target.value), local.applyCurveAll);
  });
  q('curve-early').addEventListener('click', () => setCurve(0.65, local.applyCurveAll));
  q('curve-linear').addEventListener('click', () => setCurve(1.0, local.applyCurveAll));
  q('curve-soft').addEventListener('click', () => setCurve(1.5, local.applyCurveAll));

  q('noise-start').addEventListener('click', () => beginCapture('noise'));

  q('ble-search').addEventListener('click', () => {
    if (!hasWebBluetooth()) {
      notifyDesktopOnly('web-ble');
      return;
    }
    if (typeof device.connectBLE === 'function') device.connectBLE();
    else device.send('ble_search', {});
  });

  q('serial-connect').addEventListener('click', () => {
    if (!hasWebSerial()) {
      notifyDesktopOnly('web-serial');
      return;
    }
    if (typeof device.connectSerial === 'function') device.connectSerial();
    else device.send('serial_connect', {});
  });

  q('demo-toggle')?.addEventListener('click', () => {
    if (!device.demo) return;
    if (device.demo.active) device.demo.stop();
    else device.demo.start({ mode: 'wave', selectedKey: local.selected });
  });

  q('log-auto').addEventListener('change', (e) => {
    local.autoRecord = e.target.checked;
  });
  q('log-toggle').addEventListener('click', () => {
    if (local.activeRecorder) {
      stopRecording('kullanıcı durdurdu');
    } else {
      startRecording(local.conn.info || 'manuel', local.isDemoStream);
    }
  });

  /* ------------------------------------------------------------------------ */
  /* Store Olayları: sensor:frame, device:event, conn:status, config:changed   */
  /* ------------------------------------------------------------------------ */

  const unsubs = [];

  unsubs.push(
    store.on('sensor:frame', (frame) => {
      if (!frame || !Array.isArray(frame.raw) || frame.raw.length !== KEY_COUNT) return;
      const now = performance.now();
      const map = getChannelMap();
      const demoFrame = Boolean(frame.extra?.demo || local.conn.kind === 'demo');
      local.isDemoStream = demoFrame;

      // H2 serial.js ham ADC sırasını extra.adcRaw (veya rawAdc) ile verirse onu kullan,
      // yoksa raw'ın KEY0..11 sırasını veya ham kanal sırasını güvenli biçimde çöz.
      const extraRaw = frame.extra?.adcRaw ?? frame.extra?.rawAdc;
      let rawAdc;
      let keyValues;
      if (Array.isArray(extraRaw) && extraRaw.length === KEY_COUNT) {
        rawAdc = extraRaw;
        keyValues = map.map((ch) => rawAdc[ch]);
      } else if (frame.extra?.mapped === false) {
        rawAdc = frame.raw;
        keyValues = map.map((ch) => rawAdc[ch]);
      } else {
        // CONTRACT.md: frame.raw KEY0..11 sırasındadır. Kalibrasyon/gürültü için
        // kanal haritasını ters eşleyerek ham kanal indekslerine koy.
        keyValues = frame.raw;
        rawAdc = new Array(KEY_COUNT);
        for (let k = 0; k < KEY_COUNT; k++) {
          rawAdc[map[k]] = keyValues[k];
        }
      }

      const seq = frame.extra?.sampleId ?? frame.extra?.seq ?? null;
      local.lastSensorSampleAt = now;
      local.lastSensorSampleSeq = seq;
      local.rawValues = rawAdc;
      local.values = keyValues;

      if (!local.previewFree) {
        local.previewFree = [...rawAdc];
      } else {
        for (let ch = 0; ch < KEY_COUNT; ch++) {
          if (rawAdc[ch] > local.previewFree[ch]) local.previewFree[ch] = rawAdc[ch];
        }
      }

      // Ölçüm yakalama (kalibrasyon sihirbazı / boşta gürültü)
      if (local.sensorCapture) {
        receiveSensorCapture(rawAdc);
      }

      // Tetik & SOCD güncelle
      updateLocalTriggers();

      // Reaktif ışık önizleme eşikleri (%10 bas / %5 bırak)
      if (!local.simulate) {
        for (let i = 0; i < KEY_COUNT; i++) {
          const p = getPercent(i) ?? getEstimatedDepth(i);
          if (p == null) {
            local.lightPressed[i] = null;
            continue;
          }
          const prev = local.lightPressed[i];
          const pressed = prev === true ? p > 5 : p >= 10;
          local.lightPressed[i] = pressed;
          if (prev !== true && pressed) {
            triggerLight(i);
            if (local.deviceLayer?.layer === local.layer) {
              device.send('light_control', { kind: 'physical_hit', key: i, layer: local.layer, id: local.lightHitID });
            }
          }
        }
      }
      updateLightPeak();

      // Min/maks aralıkları
      for (let i = 0; i < KEY_COUNT; i++) {
        const v = keyValues[i];
        const r = local.ranges[i];
        local.ranges[i] = r ? { min: Math.min(r.min, v), max: Math.max(r.max, v) } : { min: v, max: v };
      }

      // Grafik geçmişi (son 120 örnek)
      const selVal = keyValues[local.selected];
      local.history.push(selVal);
      if (local.history.length > 120) local.history.shift();
      chart.push(selVal);

      // Oturum kaydı (gerçek seri bağlantıda otomatik başlat)
      if (local.autoRecord && !demoFrame && local.conn.connected && !local.activeRecorder) {
        startRecording(local.conn.info || 'web-serial', false);
      }
      if (local.activeRecorder) {
        local.activeRecorder.recordSample(frame.extra?.seq ?? null, rawAdc);
      }

      renderAll();
    }),
  );

  unsubs.push(
    store.on('device:event', (ev) => {
      if (!ev || typeof ev !== 'object') return;
      const type = ev.type;
      if (type === 'rate' || type === 'rate_status' || ev.rate_status) {
        local.rateStatus = ev.rate_status || ev;
        if (local.activeRecorder) local.activeRecorder.recordRateStatus(local.rateStatus);
      } else if (type === 'bridge' || type === 'bridge_status' || type === 'bridge_diagnostics' || ev.bridge_status) {
        local.bridgeStatus = ev.bridge_status || ev;
        if (local.activeRecorder) local.activeRecorder.recordBridgeStatus(local.bridgeStatus);
      } else if (type === 'layer' || type === 'layer_status' || ev.layer_status) {
        const dl = ev.layer_status || ev;
        const prev = local.deviceLayer;
        local.deviceLayer = dl;
        if (Number.isInteger(dl.layer) && dl.layer >= 0 && dl.layer < LAYER_COUNT && prev?.layer !== dl.layer) {
          local.layer = dl.layer;
          store.set('layer', dl.layer);
        }
      } else if (type === 'ble:slots' || type === 'ble_slots' || type === 'slot_status') {
        local.bleSlotIndex = ev.index ?? ev.slotIndex ?? null;
        local.bleSlotMask = ev.mask ?? ev.slotMask ?? null;
        const dl = ev.layer ?? ev.deviceLayer;
        if (Number.isInteger(dl) && dl >= 0 && dl < LAYER_COUNT) {
          local.layer = dl;
          store.set('layer', dl);
        }
      } else if (type === 'demo:status') {
        local.isDemoStream = Boolean(ev.active);
        if (!ev.active && !local.conn.connected) {
          if (local.sensorCapture) cancelSensorCapture('Demo akışı durduruldu.');
          local.history = [];
          chart.clear();
          local.ranges = Array.from({ length: KEY_COUNT }, () => null);
          local.values = null;
          local.rawValues = null;
          local.previewFree = null;
          local.lightPressed = Array(KEY_COUNT).fill(null);
          resetLocalTriggers();
          if (local.activeRecorder?.demo) stopRecording('demo durduruldu');
        }
      } else if (type === 'invalid_packet') {
        if (local.activeRecorder) local.activeRecorder.recordInvalid(ev.line || '');
      }
      renderAll();
    }),
  );

  unsubs.push(
    store.on('conn:status', (status) => {
      local.conn = status || { kind: null, connected: false, info: '' };
      local.bleControlReady = local.conn.kind === 'ble' && Boolean(local.conn.connected);
      local.bluetoothHIDPresent = local.conn.kind === 'ble' && Boolean(local.conn.connected);
      local.isDemoStream = local.conn.kind === 'demo';

      if (!local.conn.connected && local.conn.kind !== 'demo') {
        if (local.sensorCapture) cancelSensorCapture('Bağlantı kesildi; ölçüm kaydedilmedi.');
        local.history = [];
        chart.clear();
        local.ranges = Array.from({ length: KEY_COUNT }, () => null);
        local.values = null;
        local.rawValues = null;
        local.previewFree = null;
        local.lightPressed = Array(KEY_COUNT).fill(null);
        local.rateStatus = null;
        local.bridgeStatus = null;
        local.deviceLayer = null;
        resetLocalTriggers();
        if (local.activeRecorder) stopRecording('bağlantı kesildi');
      }
      renderAll();
    }),
  );

  unsubs.push(
    store.on('config:changed', () => {
      updateLocalTriggers();
      renderAll();
    }),
  );

  unsubs.push(
    store.on('layer:change', (ev) => {
      if (Number.isInteger(ev?.layer) && ev.layer !== local.layer) {
        local.layer = ev.layer;
        updateLocalTriggers();
        renderAll();
      }
    }),
  );

  unsubs.push(
    store.on('selected:change', (ev) => {
      if (Number.isInteger(ev?.selected) && ev.selected !== local.selected) {
        local.selected = ev.selected;
        local.history = [];
        chart.clear();
        renderAll();
      }
    }),
  );

  // Bayat sensör ve aydınlatma animasyon zamanlayıcıları
  let disposed = false;
  const staleTimer = setInterval(() => {
    if (disposed) return;
    const now = performance.now();
    if (local.lastSensorSampleAt > 0 && now - local.lastSensorSampleAt >= 300) {
      if (local.triggerStates.some(Boolean)) {
        resetLocalTriggers();
        renderAll();
      }
      if (local.sensorCapture && now - local.lastSensorSampleAt >= 1000) {
        cancelSensorCapture('Yeni örnek gelmedi; ölçüm kaydedilmedi.');
      }
    }
  }, 150);

  // Aydınlatma önizlemesi yalnızca görünürken ve animasyonlu efekt aktifken 24fps çalışır
  const animTimer = setInterval(() => {
    if (disposed || (typeof document !== 'undefined' && document.hidden)) return;
    if (!local.lightingPreview) return;
    const light = getConfig().layers?.[local.layer]?.light;
    const base = baseEffectName(light?.effect);
    const nowSec = performance.now() / 1000;
    const hadWaves = local.lightWaves.length > 0;
    if (hadWaves) {
      local.lightWaves = local.lightWaves.filter((w) => nowSec - w.time <= w.duration * 1.1);
    }
    const hitDur = Math.max(0.3, 3.0 - (light?.speed ?? 50) * 0.025) * 0.45;
    let hadHits = false;
    for (let i = 0; i < KEY_COUNT; i++) {
      const h = local.keyLightHits[i];
      if (h) {
        hadHits = true;
        if (nowSec - h.time > hitDur) local.keyLightHits[i] = null;
      }
    }
    const continuous = ['Kayan ışık', 'Nefes', 'Dalga', 'Gökkuşağı', 'Starlight', 'Yılan'].includes(base);
    if (continuous || hadWaves || hadHits) {
      renderKeypad();
      syncModel3D();
    }
  }, 42);

  renderAll();
  syncViewMode();

  activeCleanup = () => {
    disposed = true;
    clearInterval(staleTimer);
    clearInterval(animTimer);
    for (const timer of local.previewPressTimers.values()) clearTimeout(timer);
    local.previewPressTimers.clear();
    for (const fn of unsubs) fn();
    if (local.activeRecorder) stopRecording('sayfadan çıkıldı');
    chart.dispose();
    local.modelView?.dispose?.();
    local.modelView = null;
    rootEl.innerHTML = '';
  };
}
