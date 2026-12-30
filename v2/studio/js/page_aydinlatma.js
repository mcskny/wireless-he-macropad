import { store } from './state.js';
import { device } from './device.js';
import { createModelView } from './model3d.js';
import {
  defaultLightConfig,
  ensureH5Styles,
  escapeHtml,
  getActiveLayerIndex,
  getChannelMap,
  isUsingBLE,
  normalizeConfig,
  sensorPercent,
  setActiveLayerIndex,
} from './page_katmanlar.js';

export const LIGHT_EFFECT_CODES = {
  Kapalı: 0,
  Sabit: 1,
  Nefes: 2,
  Dalga: 3,
  Gökkuşağı: 4,
  'Kayan ışık': 5,
  Tepkisel: 6,
  'Basılan yerden dalga': 7,
  Starlight: 8,
  Yılan: 9,
};

export const LIGHT_EFFECT_ORDER = [
  'Kapalı',
  'Sabit',
  'Nefes',
  'Dalga',
  'Gökkuşağı',
  'Kayan ışık',
  'Starlight',
  'Yılan',
  'Tepkisel',
  'Basılan yerden dalga',
];

export const IDLE_TIMEOUT_OPTIONS = [
  [0, 'Asla'],
  [1, '1 dakika'],
  [2, '5 dakika'],
  [3, '10 dakika'],
  [4, '30 dakika'],
];

const BUILTIN_SWATCHES = [
  ['Mint', '#A6F0CA'],
  ['Buz', '#88CFFF'],
  ['Lavanta', '#BC9BFF'],
  ['Mercan', '#FF8F86'],
  ['Amber', '#FFC36A'],
  ['Beyaz', '#FFFFFF'],
];

const CUSTOM_COLORS_KEY = 'custom-light-colors-v1';
const SNAKE_ORDER = [0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11];
const SWEEP_PULSE_HALF = 0.18;
const SWEEP_PERIOD = 11 / 12 + 2 * SWEEP_PULSE_HALF;

export function getBaseEffect(light) {
  const eff = light?.effect || 'Sabit';
  if (eff === 'Derinliğe duyarlı') return 'Tepkisel';
  if (eff === 'Derinliğe duyarlı dalga') return 'Basılan yerden dalga';
  return eff;
}

export function isStaticLightEffect(light) {
  const base = getBaseEffect(light);
  return base === 'Kapalı' || base === 'Sabit';
}

export function shouldRunLightAnimationLoop(light, { hidden = false, previewPressedCount = 0 } = {}) {
  if (hidden) return false;
  if (previewPressedCount > 0) return true;
  return !isStaticLightEffect(light);
}

export function isLightColorful(light) {
  const base = getBaseEffect(light);
  switch (base) {
    case 'Kayan ışık': return Boolean(light?.rainbowSweep);
    case 'Basılan yerden dalga': return Boolean(light?.rainbowWave);
    case 'Tepkisel': return Boolean(light?.rainbowReactive);
    case 'Nefes': return Boolean(light?.rainbowBreath);
    case 'Dalga': return Boolean(light?.rainbowFlow);
    case 'Starlight': return true;
    case 'Yılan': return light?.rainbowSnake ?? true;
    default: return false;
  }
}

export function parseHexRgb(hex) {
  const clean = String(hex || '#A6F0CA').trim().replace(/^#/, '');
  const n = Number.parseInt(clean, 16);
  if (!Number.isFinite(n) || clean.length !== 6) return [166, 240, 202];
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

function rgbToHex(r, g, b) {
  const clamp = (v) => Math.max(0, Math.min(255, Math.round(v))).toString(16).padStart(2, '0');
  return `#${clamp(r)}${clamp(g)}${clamp(b)}`;
}

function hsvToRgb(h, s, v) {
  const hue = ((h % 1) + 1) % 1;
  const i = Math.floor(hue * 6);
  const f = hue * 6 - i;
  const p = v * (1 - s);
  const q = v * (1 - f * s);
  const t = v * (1 - (1 - f) * s);
  let r = 0; let g = 0; let b = 0;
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

/**
 * Encodes 4 layers of lighting settings into the 4x7 byte matrix expected by server.py / BLEStudio.swift.
 */
export function buildLightingProfiles(rawConfig) {
  const cfg = normalizeConfig(rawConfig);
  const idleCode = Number.isInteger(cfg.lightingIdleCode) && cfg.lightingIdleCode >= 0 && cfg.lightingIdleCode <= 4
    ? cfg.lightingIdleCode
    : 0;
  const maxBright = Math.max(0, Math.min(100, cfg.brightness ?? 60));

  return cfg.layers.slice(0, 4).map((entry) => {
    const light = { ...defaultLightConfig(), ...(entry.light || {}) };
    const base = getBaseEffect(light);
    const effect = LIGHT_EFFECT_CODES[base] ?? 1;
    const [r, g, b] = parseHexRgb(light.color);
    const colorful = isLightColorful(light);
    const flags = (colorful ? 1 : 0)
      + (base === 'Kayan ışık' && colorful && light.sweepColorStyle === 'tur' ? 4 : 0)
      + ((idleCode & 7) << 3);
    const effBrightness = Math.round(Math.max(0, Math.min(100, Math.min(maxBright, light.brightness ?? 60))));
    const speed = Math.round(Math.max(1, Math.min(100, light.speed ?? 50)));
    return [effect, r, g, b, effBrightness, speed, flags];
  });
}

function starlightKeys(cycle) {
  const groups = [[0, 2, 5, 7, 8, 10], [1, 3, 4, 6, 9, 11]];
  const candidates = groups[Number(BigInt(cycle) % 2n)];
  let hash = (BigInt(cycle) + 0x9E3779B97F4A7C15n) & 0xffffffffffffffffn;
  hash = ((hash ^ (hash >> 30n)) * 0xBF58476D1CE4E5B9n) & 0xffffffffffffffffn;
  hash = ((hash ^ (hash >> 27n)) * 0x94D049BB133111EBn) & 0xffffffffffffffffn;
  hash = hash ^ (hash >> 31n);
  let index = Number(hash % 15n);
  let excluded = [0, 1];
  for (let first = 0; first < 5; first += 1) {
    const count = 5 - first;
    if (index < count) {
      excluded = [first, first + 1 + index];
      break;
    }
    index -= count;
  }
  return candidates.filter((_, i) => i !== excluded[0] && i !== excluded[1]);
}

function loadCustomColors() {
  try {
    const fromStore = store.get('customColors');
    if (Array.isArray(fromStore)) {
      return fromStore.filter((c) => typeof c === 'string' && /^#[0-9A-Fa-f]{6}$/.test(c));
    }
  } catch {}
  try {
    if (typeof localStorage === 'undefined') return [];
    const raw = localStorage.getItem(CUSTOM_COLORS_KEY);
    if (!raw) return [];
    const arr = JSON.parse(raw);
    return Array.isArray(arr) ? arr.filter((c) => typeof c === 'string' && /^#[0-9A-Fa-f]{6}$/.test(c)) : [];
  } catch {
    return [];
  }
}

function persistCustomColors(colors) {
  try {
    store.set('customColors', colors);
  } catch {}
  try {
    if (typeof localStorage !== 'undefined') {
      localStorage.setItem(CUSTOM_COLORS_KEY, JSON.stringify(colors));
    }
  } catch {}
}

let containerEl = null;
let unsubscribers = [];
let modelView = null;
let rafId = null;

export function mount(el) {
  ensureH5Styles();
  unmount();
  containerEl = el;

  let show3D = store.get('preferences.studio-view-3d') !== false;
  let customColors = loadCustomColors();
  let connState = store.get('conn') || { kind: null, connected: false };
  let deviceLayerInfo = null;
  let lastSensorFrame = null;
  let lightHitID = 0;
  const keyLightHits = Array(12).fill(null);
  const keyLightHues = Array(12).fill(0);
  const lightWaves = [];
  const lightPressed = Array(12).fill(null);
  const previewPressed = new Set();
  const previewTimers = new Map();
  let syncStatus = '';
  let lastSyncSentAt = 0;
  let syncTimer = null;
  let suppressConfigRender = false;
  let lastFrameAt = 0;

  function getConfig() {
    return normalizeConfig(store.get('config'));
  }

  function currentLayerIdx(cfg) {
    return getActiveLayerIndex(cfg.layers.length);
  }

  function sendLightingToDevice(immediate = false) {
    const now = Date.now();
    const doSend = () => {
      lastSyncSentAt = Date.now();
      const profiles = buildLightingProfiles(getConfig());
      const ok = device.send?.('lighting', { profiles });
      if (ok === false) {
        syncStatus = 'Cihaz bağlı değil · yalnızca ekran önizlemesi';
      } else {
        syncStatus = isUsingBLE(connState)
          ? 'BLE · aydınlatma C6’ya gönderildi'
          : 'USB · aydınlatma S3’e gönderildi';
      }
      const noteEl = containerEl?.querySelector('#h5-light-sync-status');
      if (noteEl) noteEl.textContent = syncStatus;
    };

    if (syncTimer) {
      clearTimeout(syncTimer);
      syncTimer = null;
    }
    if (immediate || now - lastSyncSentAt >= 300) {
      doSend();
    } else {
      syncTimer = setTimeout(doSend, 320);
    }
  }

  function hasLiveSensor() {
    return Boolean(
      connState?.connected &&
      !isUsingBLE(connState) &&
      lastSensorFrame &&
      !lastSensorFrame.extra?.demo
    );
  }

  function triggerLight(key, kind = 'hit') {
    if (key < 0 || key >= 12) return;
    const now = performance.now() / 1000;
    lightHitID += 1;
    keyLightHues[key] = (lightHitID * 0.61803398875) % 1;
    keyLightHits[key] = { id: lightHitID, key, time: now };

    const cfg = getConfig();
    const activeLayer = currentLayerIdx(cfg);
    const light = cfg.layers[activeLayer].light;
    if (getBaseEffect(light) === 'Basılan yerden dalga') {
      const duration = Math.max(0.3, 3.0 - (light.speed ?? 50) * 0.025);
      while (lightWaves.length >= 64) lightWaves.shift();
      lightWaves.push({
        key,
        time: now,
        duration,
        hue: (lightHitID * 0.61803398875) % 1,
      });
    }

    previewPressed.add(key);
    // 3B görünümde tuş da basılsın (inip kalkar, basılıyken hafif yeşil). Canlı sensör bağlıyken derinliği sensör verir.
    const pressInView = !hasLiveSensor();
    if (pressInView) { try { modelView?.setKeyDepth?.(key, 1); } catch {} }
    if (previewTimers.has(key)) clearTimeout(previewTimers.get(key));
    previewTimers.set(key, setTimeout(() => {
      previewPressed.delete(key);
      if (!hasLiveSensor()) { try { modelView?.setKeyDepth?.(key, 0); } catch {} }
      syncPreviewLoop(true);
    }, 180));

    if (connState?.connected && deviceLayerInfo?.layer === activeLayer) {
      device.send?.('light-control', {
        kind: kind === 'physical_hit' ? 'physical_hit' : 'hit',
        key,
        layer: activeLayer,
        id: lightHitID,
      });
    }
    syncPreviewLoop(true);
  }

  function computeKeyLedRgba(key, timeSec, cfg) {
    const idx = currentLayerIdx(cfg);
    const light = cfg.layers[idx].light;
    const base = getBaseEffect(light);
    if (base === 'Kapalı') return { r: 0, g: 0, b: 0, alpha: 0, hex: '#000000' };

    const colorful = isLightColorful(light);
    const speed = Math.max(1, Math.min(100, light.speed ?? 50));
    const duration = Math.max(0.3, 3.0 - speed * 0.025);
    const maxBright = Math.max(0, Math.min(100, cfg.brightness ?? 60));
    const effBright = Math.max(0, Math.min(100, Math.min(maxBright, light.brightness ?? 60))) / 100;

    let anim = 1.0;
    if (base === 'Nefes' || base === 'Dalga') {
      const delay = base === 'Dalga' ? (key * duration) / 18 : 0;
      const phase = (((timeSec - delay) % duration) + duration) % duration / duration;
      anim = Math.abs(2 * phase - 1);
    } else if (base === 'Yılan') {
      const orderIdx = SNAKE_ORDER.indexOf(key);
      const phase = (timeSec / (duration / 4)) % 15;
      anim = orderIdx < 0 ? 0 : Math.max(0, 1 - Math.abs(phase - 2 - orderIdx) / 2);
    } else if (base === 'Starlight') {
      const t = timeSec / duration;
      const keys = starlightKeys(Math.max(0, Math.floor(t)));
      const kIdx = keys.indexOf(key);
      if (kIdx < 0) anim = 0;
      else {
        const phase = t - Math.floor(t);
        const progress = (phase - kIdx * 0.08) / 0.72;
        anim = progress > 0 && progress < 1 ? (1 - Math.cos(2 * Math.PI * progress)) / 2 : 0;
      }
    } else if (base === 'Kayan ışık') {
      if (colorful && light.sweepColorStyle === 'tur') {
        const t = timeSec / duration;
        const phase = t - Math.floor(t / SWEEP_PERIOD) * SWEEP_PERIOD;
        const elapsed = phase - key / 12;
        anim = (elapsed >= 0 && elapsed <= 2 * SWEEP_PULSE_HALF)
          ? Math.max(0, 1 - Math.abs(elapsed - SWEEP_PULSE_HALF) / SWEEP_PULSE_HALF)
          : 0;
      } else {
        const phase = (((timeSec / duration - key / 12) % 1) + 1) % 1;
        anim = Math.max(0.05, 1 - Math.abs(phase - 0.18) / 0.18);
      }
    } else if (base === 'Tepkisel') {
      anim = 0;
      const hit = keyLightHits[key];
      if (hit) {
        const elapsed = timeSec - hit.time;
        if (elapsed >= 0) anim = Math.max(0, 1 - elapsed / (duration * 0.45));
      }
    } else if (base === 'Basılan yerden dalga') {
      let sum = 0;
      for (const w of lightWaves) {
        const dx = Math.floor(key / 4) - Math.floor(w.key / 4);
        const dy = (key % 4) - (w.key % 4);
        const elapsed = timeSec - w.time - Math.hypot(dx, dy) * w.duration * 0.16;
        if (elapsed >= 0) sum += Math.max(0, 1 - elapsed / (w.duration * 0.45));
      }
      anim = Math.min(1, sum);
    }

    let rgb = parseHexRgb(light.color);
    if (colorful && base === 'Yılan') {
      const cycle = Math.floor(timeSec / ((duration * 15) / 4));
      rgb = hsvToRgb((cycle * 0.61803398875) % 1, 0.75, 1);
    } else if (colorful && base === 'Starlight') {
      const cycle = Math.floor(timeSec / duration);
      const keys = starlightKeys(Math.max(0, cycle));
      const offset = Math.max(0, keys.indexOf(key)) * 0.25;
      rgb = hsvToRgb((cycle * 0.61803398875 + offset) % 1, 0.75, 1);
    } else if (colorful && base === 'Kayan ışık') {
      const hue = light.sweepColorStyle === 'tur'
        ? (Math.floor(timeSec / duration / SWEEP_PERIOD) * 0.61803398875) % 1
        : (timeSec / duration / 6 + key / 12) % 1;
      rgb = hsvToRgb(hue, 0.8, 1);
    } else if (colorful && base === 'Basılan yerden dalga') {
      let rAcc = 0; let gAcc = 0; let bAcc = 0; let tot = 0;
      for (const w of lightWaves) {
        const dx = Math.floor(key / 4) - Math.floor(w.key / 4);
        const dy = (key % 4) - (w.key % 4);
        const elapsed = timeSec - w.time - Math.hypot(dx, dy) * w.duration * 0.16;
        if (elapsed >= 0) {
          const wt = Math.max(0, 1 - elapsed / (w.duration * 0.45));
          if (wt > 0) {
            const [cr, cg, cb] = hsvToRgb(w.hue, 0.8, 1);
            rAcc += cr * wt; gAcc += cg * wt; bAcc += cb * wt; tot += wt;
          }
        }
      }
      rgb = tot > 0 ? [rAcc / tot, gAcc / tot, bAcc / tot] : [0, 0, 0];
    } else if (colorful && base === 'Tepkisel') {
      rgb = hsvToRgb(keyLightHues[key], 0.8, 1);
    } else if (colorful && (base === 'Nefes' || base === 'Dalga')) {
      const delay = base === 'Dalga' ? (key * duration) / 18 : 0;
      const cycle = Math.floor((timeSec - delay) / duration + 0.5);
      rgb = hsvToRgb((cycle * 0.61803398875) % 1, 0.8, 1);
    } else if (base === 'Gökkuşağı') {
      rgb = hsvToRgb((timeSec / (duration * 6) + key / 12) % 1, 0.75, 1);
    }

    const alpha = Math.max(0, Math.min(1, anim * (0.2 + 0.8 * effBright)));
    const scaled = rgb.map((c) => Math.round(c * anim * effBright));
    return {
      r: Math.round(rgb[0]),
      g: Math.round(rgb[1]),
      b: Math.round(rgb[2]),
      alpha: anim * effBright,
      cssGlow: `rgba(${Math.round(rgb[0])}, ${Math.round(rgb[1])}, ${Math.round(rgb[2])}, ${alpha.toFixed(3)})`,
      hex: rgbToHex(scaled[0], scaled[1], scaled[2]),
    };
  }

  function updatePreviewVisuals(nowMs) {
    if (!containerEl) return;
    const timeSec = nowMs / 1000;
    for (let i = lightWaves.length - 1; i >= 0; i -= 1) {
      if (timeSec - lightWaves[i].time > lightWaves[i].duration * 1.1) lightWaves.splice(i, 1);
    }

    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const leds = [];
    for (let k = 0; k < 12; k += 1) {
      const c = computeKeyLedRgba(k, timeSec, cfg);
      leds.push(c.alpha <= 0.01 ? 'off' : { r: c.r, g: c.g, b: c.b, a: Math.max(0, Math.min(1, c.alpha)) });
      const cell = containerEl.querySelector(`[data-light-key="${k}"]`);
      if (cell) {
        cell.style.boxShadow = c.alpha > 0.02
          ? `0 0 18px ${c.cssGlow}, inset 0 0 10px ${c.cssGlow}`
          : 'none';
        cell.style.borderColor = c.alpha > 0.05 ? c.cssGlow : 'rgba(255,255,255,0.22)';
      }
    }
    if (modelView) {
      try {
        modelView.setLeds?.(leds);
        modelView.setLayer?.(idx);
        if (!hasLiveSensor()) {
          for (let k = 0; k < 12; k += 1) {
            modelView.setKeyDepth?.(k, previewPressed.has(k) ? 1 : 0);
          }
        } else if (previewPressed.size > 0) {
          for (const k of previewPressed) {
            modelView.setKeyDepth?.(k, 1);
          }
        }
      } catch {}
    }
  }

  function syncPreviewLoop(forceImmediate = false) {
    if (!containerEl) return;
    const hidden = typeof document !== 'undefined' && Boolean(document.hidden);
    if (forceImmediate && !hidden) {
      lastFrameAt = typeof performance !== 'undefined' ? performance.now() : Date.now();
      updatePreviewVisuals(lastFrameAt);
    }
    const cfg = getConfig();
    const light = cfg.layers[currentLayerIdx(cfg)]?.light;
    const shouldRun = shouldRunLightAnimationLoop(light, {
      hidden,
      previewPressedCount: previewPressed.size,
    });
    if (shouldRun && rafId == null && typeof requestAnimationFrame === 'function') {
      rafId = requestAnimationFrame(tickAnimation);
    } else if (!shouldRun && rafId != null) {
      if (typeof cancelAnimationFrame === 'function') cancelAnimationFrame(rafId);
      rafId = null;
    }
  }

  function tickAnimation(nowMs) {
    rafId = null;
    if (!containerEl) return;
    if (typeof document !== 'undefined' && document.hidden) return;
    if (nowMs - lastFrameAt >= 40) {
      lastFrameAt = nowMs;
      updatePreviewVisuals(nowMs);
    }
    const cfg = getConfig();
    const light = cfg.layers[currentLayerIdx(cfg)]?.light;
    if (shouldRunLightAnimationLoop(light, { hidden: false, previewPressedCount: previewPressed.size })) {
      rafId = requestAnimationFrame(tickAnimation);
    }
  }

  function disposeModelView() {
    if (modelView) {
      try { modelView.dispose?.(); } catch {}
      modelView = null;
    }
  }

  function mountModelViewIfNeeded() {
    disposeModelView();
    if (!show3D || !containerEl) return;
    const host = containerEl.querySelector('#h5-light-3d-host');
    if (!host) return;
    try {
      modelView = createModelView(host, {
        onKeyClick(k) {
          triggerLight(k);
        },
        onLayerClick() {   // 3B katman tuşu: diğer sayfalardaki gibi sonraki katmana geç
          const cfg = getConfig();
          const next = (currentLayerIdx(cfg) + 1) % Math.min(4, cfg.layers.length);
          setActiveLayerIndex(next);
          device.send?.('layer', { layer: next });
          render();
        },
      });
      modelView?.setLayer?.(currentLayerIdx(getConfig()));
    } catch {
      modelView = null;
      host.innerHTML = `<div style="height:100%;display:grid;place-items:center;padding:20px;text-align:center;" class="h5-note">3B görünüm şu an kullanılamıyor; 2B önizlemeye geçebilirsiniz.</div>`;
    }
  }

  function updateLight(updater, silent = false) {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const nextLight = { ...defaultLightConfig(), ...(cfg.layers[idx].light || {}) };
    updater(nextLight, cfg);
    cfg.layers[idx].light = nextLight;
    if (silent) suppressConfigRender = true;
    try {
      store.set('config.layers', cfg.layers);
    } finally {
      suppressConfigRender = false;
    }
    sendLightingToDevice(false);
    if (!silent) render();
  }

  function render() {
    if (!containerEl) return;
    // 3B görünümü her çizimde baştan kurma: kamera sıfırlanıyor, basış animasyonları yarıda kalıyordu.
    // Var olan görünümün kabını sakla, yeni HTML'deki yer tutucunun yerine geri koy.
    const keptHost = modelView && show3D ? containerEl.querySelector('#h5-light-3d-host') : null;
    if (!keptHost) disposeModelView();
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const light = { ...defaultLightConfig(), ...(cfg.layers[idx].light || {}) };
    const base = getBaseEffect(light);
    const colorful = isLightColorful(light);
    const supportsColorful = ['Kayan ışık', 'Basılan yerden dalga', 'Tepkisel', 'Nefes', 'Dalga', 'Yılan'].includes(base);
    const isConnected = Boolean(connState?.connected);
    const usingBLE = isUsingBLE(connState);
    const idleCode = Number.isInteger(cfg.lightingIdleCode) ? cfg.lightingIdleCode : 0;
    const maxBright = Math.round(cfg.brightness ?? 60);
    const layerBright = Math.round(light.brightness ?? 60);
    const effectiveBright = Math.min(maxBright, layerBright);

    let colorfulDesc = '';
    if (base === 'Kayan ışık') {
      colorfulDesc = light.sweepColorStyle === 'tur'
        ? 'Son ışık söndükten sonra yeni renkle sonraki tur başlar.'
        : 'Renkler ışık boyunca birlikte değişir.';
    } else if (base === 'Yılan') colorfulDesc = 'Son ışık söndükten sonra renk değişir.';
    else if (base === 'Starlight') colorfulDesc = 'Her parlamada renk değişir.';
    else if (base === 'Nefes' || base === 'Dalga') colorfulDesc = 'Her tur tamamlandığında renk değişir.';
    else if (base === 'Tepkisel') colorfulDesc = 'Her basış farklı renkte yanar.';
    else if (base === 'Basılan yerden dalga') colorfulDesc = 'Her basış farklı renkte bir dalga oluşturur.';

    containerEl.innerHTML = `
      <div class="h5-page">
        <div class="h5-grid-2-preview">
          <div class="h5-card">
            <div class="h5-card-head">
              <div>
                <h2 class="h5-title">Işık önizlemesi</h2>
                <p class="h5-sub">Model üzerinde · yalnızca bu tarayıcıda önizleme</p>
              </div>
              <div class="h5-row">
                <span class="h5-badge ${isConnected ? '' : 'demo'}">${isConnected ? (usingBLE ? 'BLE · HAZIR' : 'USB · CANLI') : 'BAĞLI DEĞİL'}</span>
                <div class="h5-segmented">
                  <button class="h5-seg-btn ${show3D ? 'active' : ''}" data-view-mode="3d">3B</button>
                  <button class="h5-seg-btn ${!show3D ? 'active' : ''}" data-view-mode="2d">2B</button>
                </div>
              </div>
            </div>

            ${show3D ? `
              <div id="h5-light-3d-host" class="h5-model-box"></div>
              <p class="h5-note">Sürükle: döndür · tuşa tıkla: tepkisel önizleme</p>
            ` : `
              <div class="h5-pad-shell">
                <div class="h5-pad-top">
                  <button class="h5-layer-cap" id="h5-light-next-layer" title="Sonraki katmana geç">LAYER</button>
                  <div class="h5-layer-leds">
                    ${[0, 1, 2, 3].map((ledIdx) => `<span class="h5-layer-led ${ledIdx === idx ? 'on' : ''}"></span>`).join('')}
                  </div>
                  <div class="h5-encoder-knob" title="Encoder"></div>
                </div>
                <div class="h5-keygrid">
                  ${Array.from({ length: 12 }, (_, gridIdx) => {
                    const k = (gridIdx % 3) * 4 + Math.floor(gridIdx / 3);
                    const hl = previewPressed.has(k) || lightPressed[k] === true;
                    return `
                      <button class="h5-keybtn ${hl ? 'selected' : ''}" data-light-key="${k}">
                        <span>KEY ${k}</span>
                      </button>
                    `;
                  }).join('')}
                </div>
              </div>
              <p class="h5-note">Tuşa tıkla: tepkisel / dalga önizlemesini dene</p>
            `}
            <p class="h5-note">Renk ve efektler görsel taslaktır; gerçek LED parlaklığını temsil etmez.</p>
          </div>

          <div class="h5-card">
            <div class="h5-card-head">
              <div>
                <h2 class="h5-title">Aydınlatma stüdyosu</h2>
                <p class="h5-sub">Katman ayarları cihaza canlı gönderilir</p>
              </div>
              <button class="h5-btn" id="h5-light-send-now" ${isConnected ? '' : 'disabled'}>Cihaza gönder</button>
            </div>

            ${deviceLayerInfo ? `
              <p class="${deviceLayerInfo.layer === idx ? 'h5-note' : 'h5-warn'}">
                Cihaz: Layer ${deviceLayerInfo.layer + 1} · Düzenlenen: Layer ${idx + 1}
              </p>
            ` : ''}

            <div class="h5-field">
              <label class="h5-label" for="h5-idle-select">Hareketsizlikte ışıkları kapat</label>
              <select class="h5-select" id="h5-idle-select">
                ${IDLE_TIMEOUT_OPTIONS.map(([code, label]) => `<option value="${code}" ${idleCode === code ? 'selected' : ''}>${escapeHtml(label)}</option>`).join('')}
              </select>
            </div>

            <div class="h5-segmented" role="tablist" aria-label="Katman seçimi">
              ${cfg.layers.slice(0, 4).map((l, i) => `
                <button class="h5-seg-btn ${i === idx ? 'active' : ''}" data-layer-idx="${i}">
                  ${escapeHtml(l.name || `Layer ${i + 1}`)}
                </button>
              `).join('')}
            </div>

            <div class="h5-field">
              <label class="h5-label" for="h5-effect-select">Efekt</label>
              <select class="h5-select" id="h5-effect-select">
                ${LIGHT_EFFECT_ORDER.map((eff) => `<option value="${escapeHtml(eff)}" ${base === eff ? 'selected' : ''}>${escapeHtml(eff)}</option>`).join('')}
              </select>
            </div>

            ${supportsColorful ? `
              <label class="h5-check">
                <input type="checkbox" id="h5-colorful-toggle" ${colorful ? 'checked' : ''}>
                <span>Rengârenk</span>
              </label>
              ${colorful && base === 'Kayan ışık' ? `
                <div class="h5-segmented">
                  <button class="h5-seg-btn ${(light.sweepColorStyle || 'karisik') === 'karisik' ? 'active' : ''}" data-sweep-style="karisik">Karışık</button>
                  <button class="h5-seg-btn ${light.sweepColorStyle === 'tur' ? 'active' : ''}" data-sweep-style="tur">Her tur tek renk</button>
                </div>
              ` : ''}
              ${colorful && colorfulDesc ? `<p class="h5-note">${escapeHtml(colorfulDesc)}</p>` : ''}
            ` : ''}

            ${base === 'Starlight' ? `<p class="h5-note">Dört farklı renk, farklı zamanlarda parlar.</p>` : ''}
            ${['Tepkisel', 'Basılan yerden dalga'].includes(base)
              ? `<p class="h5-note">Basılınca seçilen parlaklıkta yanar. Modelde bir tuşa tıklayarak deneyebilirsin.</p>`
              : ''}

            ${base !== 'Kapalı' ? `
              <hr class="h5-divider">
              <div class="${colorful ? 'h5-disabled-block' : ''}" style="display:grid;gap:10px;">
                <div class="h5-row-between">
                  <span class="h5-label">Renk</span>
                  <div class="h5-row">
                    <span class="h5-hex-pill">${escapeHtml(light.color.toUpperCase())}</span>
                    <input type="color" class="h5-color-input" id="h5-color-picker" value="${escapeHtml(light.color)}" ${colorful ? 'disabled' : ''}>
                  </div>
                </div>
                <div class="h5-swatches">
                  ${BUILTIN_SWATCHES.map(([name, hex]) => `
                    <button class="h5-swatch ${light.color.toUpperCase() === hex ? 'active' : ''}" style="background:${hex};" data-swatch="${hex}" title="${escapeHtml(name)}" aria-label="${escapeHtml(name)}"></button>
                  `).join('')}
                </div>
                <div class="h5-row-between">
                  <span class="h5-label">Özel renkler</span>
                  <button class="h5-btn" id="h5-save-color" ${colorful || customColors.includes(light.color.toUpperCase()) ? 'disabled' : ''}>Bu rengi kaydet</button>
                </div>
                ${customColors.length === 0
                  ? `<p class="h5-note">Kaydettiğin renkler tüm katmanlarda görünür.</p>`
                  : `<div class="h5-swatches">
                      ${customColors.map((hex) => `
                        <div class="h5-custom-swatch-wrap">
                          <button class="h5-swatch ${light.color.toUpperCase() === hex ? 'active' : ''}" style="background:${hex};" data-swatch="${hex}" title="Özel renk ${hex}"></button>
                          <button class="h5-btn h5-swatch-del" data-del-color="${hex}" title="${hex} rengini kaldır" aria-label="${hex} rengini kaldır">×</button>
                        </div>
                      `).join('')}
                    </div>`}
              </div>

              <div class="h5-range-wrap">
                <div class="h5-row-between"><span class="h5-label">Parlaklık</span><span class="h5-ok" id="h5-layer-bright-val">${layerBright}%</span></div>
                <input type="range" id="h5-layer-bright" min="0" max="100" value="${layerBright}">
              </div>

              <div class="h5-range-wrap">
                <div class="h5-row-between"><span class="h5-label">Genel parlaklık üst sınırı</span><span class="h5-ok" id="h5-global-bright-val">${maxBright}%</span></div>
                <input type="range" id="h5-global-bright" min="0" max="100" value="${maxBright}">
              </div>
              <p class="h5-note" id="h5-effective-bright">Etkin: %${effectiveBright} · genel üst sınır: %${maxBright}</p>

              ${base !== 'Sabit' ? `
                <div class="h5-range-wrap">
                  <div class="h5-row-between"><span class="h5-label">Hız</span><span class="h5-ok" id="h5-light-speed-val">${Math.round(light.speed ?? 50)}%</span></div>
                  <input type="range" id="h5-light-speed" min="1" max="100" value="${Math.round(light.speed ?? 50)}">
                </div>
              ` : ''}
            ` : ''}

            <p class="h5-note" id="h5-light-sync-status">${escapeHtml(syncStatus || 'Canlı gönderim · kalıcı cihaz kaydı henüz yok')}</p>
          </div>
        </div>
      </div>
    `;

    bindEvents();
    const placeholder = keptHost ? containerEl.querySelector('#h5-light-3d-host') : null;
    if (keptHost && placeholder) {
      placeholder.replaceWith(keptHost);
      try { modelView.setLayer?.(currentLayerIdx(getConfig())); } catch {}
    } else {
      if (keptHost) disposeModelView();
      mountModelViewIfNeeded();
    }
    syncPreviewLoop(true);
  }

  function bindEvents() {
    containerEl.querySelectorAll('[data-view-mode]').forEach((btn) => {
      btn.addEventListener('click', () => {
        show3D = btn.dataset.viewMode === '3d';
        try { store.set('preferences.studio-view-3d', show3D); } catch {}
        render();
      });
    });

    containerEl.querySelector('#h5-light-next-layer')?.addEventListener('click', () => {
      const cfg = getConfig();
      const next = (currentLayerIdx(cfg) + 1) % Math.min(4, cfg.layers.length);
      setActiveLayerIndex(next);
      device.send?.('layer', { layer: next });
      render();
    });

    containerEl.querySelectorAll('[data-light-key]').forEach((btn) => {
      btn.addEventListener('click', () => {
        triggerLight(Number(btn.dataset.lightKey), 'hit');
      });
    });

    containerEl.querySelector('#h5-light-send-now')?.addEventListener('click', () => {
      sendLightingToDevice(true);
    });

    containerEl.querySelector('#h5-idle-select')?.addEventListener('change', (e) => {
      const code = Number(e.target.value);
      suppressConfigRender = true;
      try {
        store.set('config.lightingIdleCode', code);
      } finally {
        suppressConfigRender = false;
      }
    });

    containerEl.querySelectorAll('[data-layer-idx]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const next = Number(btn.dataset.layerIdx);
        setActiveLayerIndex(next);
        device.send?.('layer', { layer: next });
        render();
      });
    });

    containerEl.querySelector('#h5-effect-select')?.addEventListener('change', (e) => {
      const nextEff = e.target.value;
      updateLight((light) => {
        const prevBase = getBaseEffect(light);
        const speeds = { ...(light.effectSpeeds || {}) };
        speeds[prevBase] = light.speed ?? 50;
        light.effect = nextEff;
        light.depthSensitive = false;
        light.speed = speeds[nextEff] ?? 50;
        light.effectSpeeds = speeds;
      });
    });

    containerEl.querySelector('#h5-colorful-toggle')?.addEventListener('change', (e) => {
      const val = e.target.checked;
      updateLight((light) => {
        switch (getBaseEffect(light)) {
          case 'Kayan ışık': light.rainbowSweep = val; break;
          case 'Basılan yerden dalga': light.rainbowWave = val; break;
          case 'Tepkisel': light.rainbowReactive = val; break;
          case 'Nefes': light.rainbowBreath = val; break;
          case 'Dalga': light.rainbowFlow = val; break;
          case 'Starlight': light.rainbowStarlight = val; break;
          case 'Yılan': light.rainbowSnake = val; break;
        }
      });
    });

    containerEl.querySelectorAll('[data-sweep-style]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const styleVal = btn.dataset.sweepStyle;
        updateLight((light) => {
          light.sweepColorStyle = styleVal;
        });
      });
    });

    containerEl.querySelector('#h5-color-picker')?.addEventListener('input', (e) => {
      const hex = e.target.value.toUpperCase();
      updateLight((light) => { light.color = hex; }, true);
      const label = containerEl.querySelector('#h5-color-picker')?.previousElementSibling;
      if (label) label.textContent = hex;
      syncPreviewLoop(true);
    });
    containerEl.querySelector('#h5-color-picker')?.addEventListener('change', () => render());

    containerEl.querySelectorAll('[data-swatch]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const hex = btn.dataset.swatch.toUpperCase();
        updateLight((light) => { light.color = hex; });
      });
    });

    containerEl.querySelector('#h5-save-color')?.addEventListener('click', () => {
      const cfg = getConfig();
      const hex = (cfg.layers[currentLayerIdx(cfg)].light.color || '#A6F0CA').toUpperCase();
      if (!customColors.includes(hex)) {
        customColors = [...customColors, hex];
        persistCustomColors(customColors);
        render();
      }
    });

    containerEl.querySelectorAll('[data-del-color]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const hex = btn.dataset.delColor.toUpperCase();
        customColors = customColors.filter((c) => c !== hex);
        persistCustomColors(customColors);
        render();
      });
    });

    containerEl.querySelector('#h5-layer-bright')?.addEventListener('input', (e) => {
      const val = Number(e.target.value);
      updateLight((light) => { light.brightness = val; }, true);
      const valEl = containerEl.querySelector('#h5-layer-bright-val');
      if (valEl) valEl.textContent = `${Math.round(val)}%`;
      const cfg = getConfig();
      const maxB = Math.round(cfg.brightness ?? 60);
      const effEl = containerEl.querySelector('#h5-effective-bright');
      if (effEl) effEl.textContent = `Etkin: %${Math.min(maxB, Math.round(val))} · genel üst sınır: %${maxB}`;
      syncPreviewLoop(true);
    });

    containerEl.querySelector('#h5-global-bright')?.addEventListener('input', (e) => {
      const val = Number(e.target.value);
      suppressConfigRender = true;
      try {
        store.set('config.brightness', val);
      } finally {
        suppressConfigRender = false;
      }
      const valEl = containerEl.querySelector('#h5-global-bright-val');
      if (valEl) valEl.textContent = `${Math.round(val)}%`;
      const cfg = getConfig();
      const layerB = Math.round(cfg.layers[currentLayerIdx(cfg)].light.brightness ?? 60);
      const effEl = containerEl.querySelector('#h5-effective-bright');
      if (effEl) effEl.textContent = `Etkin: %${Math.min(Math.round(val), layerB)} · genel üst sınır: %${Math.round(val)}`;
      syncPreviewLoop(true);
    });

    containerEl.querySelector('#h5-light-speed')?.addEventListener('input', (e) => {
      const val = Number(e.target.value);
      updateLight((light) => {
        light.speed = val;
        const speeds = { ...(light.effectSpeeds || {}) };
        speeds[getBaseEffect(light)] = val;
        light.effectSpeeds = speeds;
      }, true);
      const valEl = containerEl.querySelector('#h5-light-speed-val');
      if (valEl) valEl.textContent = `${Math.round(val)}%`;
      syncPreviewLoop(true);
    });
  }

  const onConn = (status) => {
    connState = status || { kind: null, connected: false };
    if (!connState.connected) {
      deviceLayerInfo = null;
      lastSensorFrame = null;
      lightPressed.fill(null);
    }
    render();
  };
  const onDeviceEvent = (ev) => {
    if (ev?.type === 'layer' && Number.isInteger(ev.layer)) {
      deviceLayerInfo = { layer: ev.layer, pressed: Boolean(ev.pressed) };
      setActiveLayerIndex(ev.layer);
      render();
    }
  };
  const onSensor = (frame) => {
    lastSensorFrame = frame;
    if (!frame || !Array.isArray(frame.raw) || frame.extra?.demo || !connState?.connected) return;
    const cfg = getConfig();
    const chMap = getChannelMap(cfg);
    for (let k = 0; k < 12; k += 1) {
      const ch = chMap[k];
      const cal = cfg.calibration[ch] || {};
      const exp = Array.isArray(cfg.responseCurves) ? cfg.responseCurves[ch] : 1;
      const p = sensorPercent(frame.raw[k], cal.free, cal.pressed, exp);
      if (modelView && p != null) {
        try { modelView.setKeyDepth?.(k, p / 100); } catch {}
      }
      if (p == null) {
        lightPressed[k] = null;
        continue;
      }
      const prev = lightPressed[k];
      const pressed = prev === true ? p > 5 : p >= 10;
      lightPressed[k] = pressed;
      if (prev !== true && pressed) {
        triggerLight(k, 'physical_hit');
      }
    }
  };
  const onConfigChanged = () => {
    if (!suppressConfigRender) {
      customColors = loadCustomColors();
      render();
    }
  };
  const onLayerChange = (ev) => {
    if (ev && Number.isInteger(ev.layer)) render();
  };
  const onVisibilityChange = () => {
    syncPreviewLoop(true);
  };

  store.on('conn:status', onConn);
  store.on('device:event', onDeviceEvent);
  store.on('sensor:frame', onSensor);
  store.on('config:changed', onConfigChanged);
  store.on('layer:change', onLayerChange);
  if (typeof document !== 'undefined' && typeof document.addEventListener === 'function') {
    document.addEventListener('visibilitychange', onVisibilityChange);
  }
  unsubscribers = [
    () => store.off('conn:status', onConn),
    () => store.off('device:event', onDeviceEvent),
    () => store.off('sensor:frame', onSensor),
    () => store.off('config:changed', onConfigChanged),
    () => store.off('layer:change', onLayerChange),
    () => {
      if (typeof document !== 'undefined' && typeof document.removeEventListener === 'function') {
        document.removeEventListener('visibilitychange', onVisibilityChange);
      }
    },
    () => {
      if (syncTimer) {
        clearTimeout(syncTimer);
        syncTimer = null;
      }
      for (const timer of previewTimers.values()) clearTimeout(timer);
      previewTimers.clear();
    },
  ];

  render();
}

export function unmount() {
  if (rafId != null) {
    cancelAnimationFrame(rafId);
    rafId = null;
  }
  for (const off of unsubscribers) off();
  unsubscribers = [];
  if (modelView) {
    try { modelView.dispose?.(); } catch {}
    modelView = null;
  }
  if (containerEl) containerEl.innerHTML = '';
  containerEl = null;
}
