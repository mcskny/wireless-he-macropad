/**
 * Wireless HE Studio — Demo / Taslak sensör veri üreteci.
 * ÖNEMLİ: Donanım bağlı değilken yalnızca açıkça "DEMO" etiketli sahte veri üretir;
 * gerçek cihaz bağlantısı (conn:status.connected = true) olarak sunulmaz.
 */

export const DEMO_LABEL = 'DEMO · Sahte sensör verisi (cihaz bağlı değil)';
export const DEMO_FREE_ADC = 1900;
export const DEMO_PRESSED_ADC = 700;

export function demoDepthToAdc(percent, free = DEMO_FREE_ADC, pressed = DEMO_PRESSED_ADC) {
  const p = Math.min(100, Math.max(0, Number.isFinite(percent) ? percent : 0)) / 100;
  return Math.max(0, Math.min(4095, Math.round(free - (free - pressed) * p)));
}

export function createDemoSource({ emitFrame, emitEvent, isDeviceConnected } = {}) {
  let active = false;
  let mode = 'wave';
  let timer = null;
  let seq = 0;
  let startedAt = 0;
  let selectedKey = 4;
  const depths = new Array(12).fill(0);

  function computeDepths(nowMs) {
    if (mode === 'manual') {
      return depths.slice();
    }
    if (mode === 'idle') {
      return new Array(12).fill(0);
    }
    // 'wave' modu: fiziksel tuş sırasıyla yumuşak basış dalgası
    const t = (nowMs - startedAt) / 1000;
    const out = new Array(12);
    for (let key = 0; key < 12; key++) {
      const col = Math.floor(key / 4);
      const row = key % 4;
      const orderIdx = row * 3 + col;
      const phase = ((t * 1.4 - orderIdx * 0.14) % 2 + 2) % 2;
      const pulse = phase < 0.7 ? Math.sin((phase / 0.7) * Math.PI) : 0;
      out[key] = Math.round(pulse * 85);
    }
    return out;
  }

  function buildFrame(nowMs = Date.now()) {
    const currentDepths = computeDepths(nowMs);
    const raw = new Array(12);
    for (let key = 0; key < 12; key++) {
      // Küçük sensör gürültüsü (±2 ADC) simülasyonu, kesinlikle sahte etiketli
      const jitter = mode === 'manual' ? 0 : ((seq + key * 3) % 5) - 2;
      raw[key] = Math.max(0, Math.min(4095, demoDepthToAdc(currentDepths[key]) + jitter));
    }
    seq += 1;
    return {
      t: nowMs,
      raw,
      extra: {
        seq,
        demo: true,
        isDemo: true,
        label: DEMO_LABEL,
        mode,
        depths: currentDepths,
        selectedKey,
      },
    };
  }

  function emitOnce() {
    if (!active) return null;
    if (isDeviceConnected?.()) {
      stop();
      return null;
    }
    const frame = buildFrame(Date.now());
    emitFrame?.(frame);
    return frame;
  }

  function start(options = {}) {
    if (isDeviceConnected?.()) {
      return false;
    }
    mode = options.mode === 'manual' || options.mode === 'idle' ? options.mode : 'wave';
    if (Number.isInteger(options.selectedKey) && options.selectedKey >= 0 && options.selectedKey < 12) {
      selectedKey = options.selectedKey;
    }
    const intervalMs = Math.max(20, Math.min(1000, options.intervalMs ?? 40));

    clearInterval(timer);
    active = true;
    startedAt = Date.now();
    emitEvent?.({
      type: 'demo:status',
      active: true,
      mode,
      demo: true,
      label: DEMO_LABEL,
    });
    emitOnce();
    timer = setInterval(emitOnce, intervalMs);
    return true;
  }

  function stop() {
    if (!active && !timer) return;
    clearInterval(timer);
    timer = null;
    active = false;
    emitEvent?.({
      type: 'demo:status',
      active: false,
      mode,
      demo: true,
      label: DEMO_LABEL,
    });
  }

  function setKeyDepth(keyIndex, percent) {
    if (!Number.isInteger(keyIndex) || keyIndex < 0 || keyIndex >= 12) return;
    depths[keyIndex] = Math.min(100, Math.max(0, Number(percent) || 0));
    selectedKey = keyIndex;
    if (active && mode === 'manual' && !isDeviceConnected?.()) {
      emitOnce();
    }
  }

  function setAllDepths(values) {
    if (!Array.isArray(values) || values.length !== 12) return;
    for (let i = 0; i < 12; i++) {
      depths[i] = Math.min(100, Math.max(0, Number(values[i]) || 0));
    }
    if (active && mode === 'manual' && !isDeviceConnected?.()) {
      emitOnce();
    }
  }

  function setMode(nextMode) {
    if (nextMode !== 'wave' && nextMode !== 'manual' && nextMode !== 'idle') return;
    mode = nextMode;
    if (active) {
      emitEvent?.({
        type: 'demo:status',
        active: true,
        mode,
        demo: true,
        label: DEMO_LABEL,
      });
      emitOnce();
    }
  }

  return {
    get active() {
      return active;
    },
    get mode() {
      return mode;
    },
    get label() {
      return DEMO_LABEL;
    },
    start,
    stop,
    setMode,
    setKeyDepth,
    setAllDepths,
    buildFrame,
  };
}
