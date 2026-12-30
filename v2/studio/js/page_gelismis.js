/**
 * Wireless HE Studio — "Gelişmiş" sayfası (Native.swift AdvancedView karşılığı).
 * Snap Tap / SOCD, Joystick eksenleri, Makro taslağı ve Demo JSON dışa aktarımı.
 */

import { store } from './state.js';
import { device } from './device.js';
import { triggerJSONDownload } from './config.js';
import { notifyDesktopOnly } from './desktop_notice.js';
import {
  defaultGameSettings,
  ensureH5Styles,
  escapeHtml,
  getActiveLayerIndex,
  isUsingBLE,
  normalizeConfig,
  setActiveLayerIndex,
} from './page_katmanlar.js';

export const ADV_LAYER_COUNT = 4;
export const ADV_KEY_COUNT = 12;

export function clampKeyIndex(value, fallback = 0) {
  const n = Number(value);
  return Number.isInteger(n) && n >= 0 && n < ADV_KEY_COUNT ? n : fallback;
}

export function clampAxisValue(value, fallback = 0) {
  const n = Number(value);
  return Number.isInteger(n) && n >= 0 && n <= ADV_KEY_COUNT ? n : fallback;
}

export function normalizeAdvancedConfig(raw) {
  const cfg = normalizeConfig(raw);
  const src = raw && typeof raw === 'object' ? raw : {};
  cfg.socd = Boolean(src.socd);
  cfg.socdA = clampKeyIndex(src.socdA, 0);
  cfg.socdB = clampKeyIndex(src.socdB, 1);
  cfg.joyXM = clampAxisValue(src.joyXM, 0);
  cfg.joyXP = clampAxisValue(src.joyXP, 0);
  cfg.joyYM = clampAxisValue(src.joyYM, 0);
  cfg.joyYP = clampAxisValue(src.joyYP, 0);
  cfg.macro = typeof src.macro === 'string' ? src.macro : '';
  return cfg;
}

export function getLayerSocd(cfg, layerIndex) {
  const idx = Math.max(0, Math.min(ADV_LAYER_COUNT - 1, Number(layerIndex) || 0));
  const rawSocd = cfg?.layers?.[idx]?.socdSettings;
  if (rawSocd && typeof rawSocd === 'object') {
    const follows = rawSocd.follows === 'ad' || rawSocd.follows === 'ws' ? rawSocd.follows : null;
    return {
      enabled: Boolean(rawSocd.enabled),
      a: clampKeyIndex(rawSocd.a, clampKeyIndex(cfg?.socdA, 0)),
      b: clampKeyIndex(rawSocd.b, clampKeyIndex(cfg?.socdB, 1)),
      follows,
    };
  }
  return {
    enabled: Boolean(cfg?.socd),
    a: clampKeyIndex(cfg?.socdA, 0),
    b: clampKeyIndex(cfg?.socdB, 1),
    follows: null,
  };
}

export function buildUpdatedLayersWithSocd(cfg, layerIndex, patch) {
  const idx = Math.max(0, Math.min(ADV_LAYER_COUNT - 1, Number(layerIndex) || 0));
  const current = getLayerSocd(cfg, idx);
  const nextSocd = {
    enabled: 'enabled' in patch ? Boolean(patch.enabled) : current.enabled,
    a: 'a' in patch ? clampKeyIndex(patch.a, current.a) : current.a,
    b: 'b' in patch ? clampKeyIndex(patch.b, current.b) : current.b,
    follows: ('a' in patch || 'b' in patch) ? null : ('follows' in patch ? patch.follows : current.follows),
  };
  const nextLayers = (cfg.layers || []).map((layer, i) => (
    i === idx ? { ...layer, socdSettings: nextSocd } : layer
  ));
  return { nextLayers, nextSocd };
}

export function getJoystickAxesState(cfg, layerIndex) {
  const idx = Math.max(0, Math.min(ADV_LAYER_COUNT - 1, Number(layerIndex) || 0));
  const rawGame = cfg?.layers?.[idx]?.game;
  const game = { ...defaultGameSettings(), ...(rawGame && typeof rawGame === 'object' ? rawGame : {}) };
  const gameEnabled = Boolean(game.enabled);

  return {
    gameEnabled,
    joyXM: gameEnabled ? clampKeyIndex(game.left, 1) + 1 : clampAxisValue(cfg?.joyXM, 0),
    joyXP: gameEnabled ? clampKeyIndex(game.right, 9) + 1 : clampAxisValue(cfg?.joyXP, 0),
    joyYM: gameEnabled ? clampKeyIndex(game.back, 5) + 1 : clampAxisValue(cfg?.joyYM, 0),
    joyYP: gameEnabled ? clampKeyIndex(game.forward, 4) + 1 : clampAxisValue(cfg?.joyYP, 0),
  };
}

function ensureH8Styles() {
  if (typeof document === 'undefined') return;
  if (document.getElementById('h8-gelismis-styles')) return;
  const style = document.createElement('style');
  style.id = 'h8-gelismis-styles';
  style.textContent = `
    .h8-card-disabled { opacity: 0.45; }
    .h8-key-row { display: flex; flex-wrap: wrap; gap: 16px; align-items: center; }
    .h8-picker-inline { display: inline-flex; align-items: center; gap: 8px; flex-wrap: wrap; }
    .h8-axis-grid { display: grid; grid-template-columns: repeat(4, minmax(120px, 1fr)); gap: 12px; }
    @media (max-width: 720px) { .h8-axis-grid { grid-template-columns: repeat(2, minmax(0, 1fr)); } }
    .h8-macro-editor {
      width: 100%;
      min-height: 110px;
      height: 110px;
      resize: vertical;
      padding: 10px 12px;
      border-radius: var(--radius-control, 10px);
      border: 1px solid var(--border, rgba(255,255,255,0.12));
      background: var(--surface-inset, rgba(0,0,0,0.28));
      color: var(--text, #f1f7f4);
      font-family: var(--font-mono, monospace);
      font-size: 12.5px;
      line-height: 1.55;
      transition: border-color var(--dur-base, 180ms) var(--ease-out, ease);
    }
    .h8-macro-editor:hover:not(:disabled) { border-color: var(--border-strong, rgba(255,255,255,0.22)); }
    .h8-macro-editor:disabled { cursor: not-allowed; }
  `;
  document.head.appendChild(style);
}

function keyOptionsHtml(selectedVal) {
  return Array.from({ length: ADV_KEY_COUNT }, (_, k) => (
    `<option value="${k}" ${k === selectedVal ? 'selected' : ''}>KEY ${k}</option>`
  )).join('');
}

function axisOptionsHtml(selectedVal) {
  const opts = [`<option value="0" ${selectedVal === 0 ? 'selected' : ''}>Yok</option>`];
  for (let k = 0; k < ADV_KEY_COUNT; k += 1) {
    const v = k + 1;
    opts.push(`<option value="${v}" ${v === selectedVal ? 'selected' : ''}>KEY ${k}</option>`);
  }
  return opts.join('');
}

function layerTabsHtml(activeIdx, groupName, disabled = false) {
  return `
    <div class="h5-segmented" role="tablist" aria-label="Katman (${escapeHtml(groupName)})">
      ${Array.from({ length: ADV_LAYER_COUNT }, (_, i) => `
        <button
          type="button"
          class="h5-seg-btn ${i === activeIdx ? 'active' : ''}"
          role="tab"
          aria-selected="${i === activeIdx ? 'true' : 'false'}"
          data-adv-layer="${i}"
          ${disabled ? 'disabled' : ''}
        >Layer ${i + 1}</button>
      `).join('')}
    </div>
  `;
}

let containerEl = null;
let unsubscribers = [];

export function mount(el) {
  ensureH5Styles();
  ensureH8Styles();
  unmount();
  containerEl = el;

  let connState = store.get('conn') || { kind: null, connected: false };
  let suppressConfigRender = false;

  function getConfig() {
    return normalizeAdvancedConfig(store.get('config'));
  }

  function currentLayerIdx() {
    return getActiveLayerIndex(ADV_LAYER_COUNT);
  }

  function updateSocd(patch) {
    const cfg = getConfig();
    const idx = currentLayerIdx();
    const { nextLayers } = buildUpdatedLayersWithSocd(cfg, idx, patch);
    store.set('config.layers', nextLayers);
  }

  function updateAxis(field, val) {
    const cfg = getConfig();
    const idx = currentLayerIdx();
    const axes = getJoystickAxesState(cfg, idx);
    if (axes.gameEnabled) return;
    store.set(`config.${field}`, clampAxisValue(val, 0));
  }

  function exportDraftConfig() {
    const raw = store.get('config');
    const cfg = raw && typeof raw === 'object' ? raw : getConfig();
    triggerJSONDownload('wireless-he-demo.json', cfg);
  }

  function render() {
    if (!containerEl) return;
    const cfg = getConfig();
    const idx = currentLayerIdx();
    const socd = getLayerSocd(cfg, idx);
    const axes = getJoystickAxesState(cfg, idx);
    const usingBLE = isUsingBLE(connState);
    const sameSocdKey = socd.enabled && socd.a === socd.b;

    containerEl.innerHTML = `
      <div class="h5-page">
        <section class="h5-card">
          <div>
            <h2 class="h5-title">Snap Tap / SOCD</h2>
            <p class="h5-sub">İki tuşa basıldığında son basılana öncelik verilmesi hedeflenir</p>
          </div>

          <div>${layerTabsHtml(idx, 'Snap Tap / SOCD', false)}</div>

          <div>
            <label class="h5-check">
              <input type="checkbox" id="h8-socd-enabled" ${socd.enabled ? 'checked' : ''}>
              <span>SOCD etkin</span>
            </label>
          </div>

          <div class="h8-key-row">
            <label class="h8-picker-inline">
              <span class="h5-label">Birinci tuş</span>
              <select class="h5-select" id="h8-socd-a">${keyOptionsHtml(socd.a)}</select>
            </label>
            <label class="h8-picker-inline">
              <span class="h5-label">İkinci tuş</span>
              <select class="h5-select" id="h8-socd-b">${keyOptionsHtml(socd.b)}</select>
            </label>
          </div>

          ${sameSocdKey ? `<p class="h5-warn" id="h8-socd-warn">İki farklı tuş seç.</p>` : ''}
        </section>

        <section class="h5-card ${usingBLE ? 'h8-card-disabled' : ''}" ${usingBLE ? 'aria-disabled="true"' : ''}>
          <div>
            <h2 class="h5-title">Joystick eksenleri</h2>
            <p class="h5-sub" id="h8-joy-sub">${axes.gameEnabled ? 'Seçili katmanın oyun yönleri kullanılıyor' : 'Oyun modu kapalı · genel taslak'}</p>
          </div>

          <div>${layerTabsHtml(idx, 'Joystick eksenleri', usingBLE)}</div>

          <div class="h8-axis-grid">
            <div class="h5-field">
              <label class="h5-label" for="h8-joy-xm">X−</label>
              <select class="h5-select" id="h8-joy-xm" ${(axes.gameEnabled || usingBLE) ? 'disabled' : ''}>${axisOptionsHtml(axes.joyXM)}</select>
            </div>
            <div class="h5-field">
              <label class="h5-label" for="h8-joy-xp">X+</label>
              <select class="h5-select" id="h8-joy-xp" ${(axes.gameEnabled || usingBLE) ? 'disabled' : ''}>${axisOptionsHtml(axes.joyXP)}</select>
            </div>
            <div class="h5-field">
              <label class="h5-label" for="h8-joy-ym">Y−</label>
              <select class="h5-select" id="h8-joy-ym" ${(axes.gameEnabled || usingBLE) ? 'disabled' : ''}>${axisOptionsHtml(axes.joyYM)}</select>
            </div>
            <div class="h5-field">
              <label class="h5-label" for="h8-joy-yp">Y+</label>
              <select class="h5-select" id="h8-joy-yp" ${(axes.gameEnabled || usingBLE) ? 'disabled' : ''}>${axisOptionsHtml(axes.joyYP)}</select>
            </div>
          </div>

          ${axes.gameEnabled ? `<p class="h5-note">Yönleri Oyun profili bölümünden değiştir. Genel eksen taslağı oyun modu kapanınca korunur.</p>` : ''}
        </section>

        <section class="h5-card ${usingBLE ? 'h8-card-disabled' : ''}" ${usingBLE ? 'aria-disabled="true"' : ''}>
          <div>
            <h2 class="h5-title">Makro taslağı</h2>
            <p class="h5-sub">Metin taslaktır; makro kodu veya HID raporu oluşturmaz</p>
          </div>

          <textarea
            id="h8-macro-editor"
            class="h8-macro-editor"
            aria-label="Makro taslağı"
            ${usingBLE ? 'disabled' : ''}
          >${escapeHtml(cfg.macro)}</textarea>

          <div class="h5-row">
            <button type="button" class="h5-btn" id="h8-macro-apply" ${usingBLE ? 'disabled' : ''}>Makroyu cihaza uygula</button>
          </div>
        </section>

        <section class="h5-card">
          <div>
            <h2 class="h5-title">Demo taslağı</h2>
            <p class="h5-sub">Yalnızca bu uygulamanın yerel ayarları</p>
          </div>

          <div class="h5-row">
            <button type="button" class="h5-btn" id="h8-export-config">Taslağı JSON olarak dışa aktar…</button>
          </div>
        </section>
      </div>
    `;

    bindEvents();
  }

  function bindEvents() {
    if (!containerEl) return;

    containerEl.querySelectorAll('[data-adv-layer]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const next = Number(btn.dataset.advLayer);
        if (!Number.isInteger(next) || next < 0 || next >= ADV_LAYER_COUNT) return;
        setActiveLayerIndex(next);
        device.send?.('layer', { layer: next });
        render();
      });
    });

    containerEl.querySelector('#h8-socd-enabled')?.addEventListener('change', (e) => {
      updateSocd({ enabled: Boolean(e.target.checked) });
    });

    containerEl.querySelector('#h8-socd-a')?.addEventListener('change', (e) => {
      updateSocd({ a: Number(e.target.value) });
    });

    containerEl.querySelector('#h8-socd-b')?.addEventListener('change', (e) => {
      updateSocd({ b: Number(e.target.value) });
    });

    const wireAxis = (id, field) => {
      containerEl.querySelector(id)?.addEventListener('change', (e) => {
        updateAxis(field, Number(e.target.value));
        notifyDesktopOnly('joystick-axes');
      });
    };
    wireAxis('#h8-joy-xm', 'joyXM');
    wireAxis('#h8-joy-xp', 'joyXP');
    wireAxis('#h8-joy-ym', 'joyYM');
    wireAxis('#h8-joy-yp', 'joyYP');

    containerEl.querySelector('#h8-macro-editor')?.addEventListener('input', (e) => {
      suppressConfigRender = true;
      try {
        store.set('config.macro', e.target.value);
      } finally {
        suppressConfigRender = false;
      }
    });
    containerEl.querySelector('#h8-macro-editor')?.addEventListener('change', (e) => {
      if (String(e.target.value || '').trim()) {
        notifyDesktopOnly('macro-editor');
      }
    });
    containerEl.querySelector('#h8-macro-apply')?.addEventListener('click', () => {
      notifyDesktopOnly('macro-editor');
    });

    containerEl.querySelector('#h8-export-config')?.addEventListener('click', exportDraftConfig);
  }

  const onConn = (status) => {
    connState = status || { kind: null, connected: false };
    render();
  };

  const onConfigChanged = () => {
    if (!suppressConfigRender) render();
  };

  const onLayerChange = (ev) => {
    if (ev && Number.isInteger(ev.layer)) render();
  };

  const onDeviceEvent = (ev) => {
    if (ev?.type === 'layer' && Number.isInteger(ev.layer)) {
      setActiveLayerIndex(Math.max(0, Math.min(ADV_LAYER_COUNT - 1, ev.layer)));
      render();
    }
  };

  store.on('conn:status', onConn);
  store.on('config:changed', onConfigChanged);
  store.on('layer:change', onLayerChange);
  store.on('device:event', onDeviceEvent);
  unsubscribers = [
    () => store.off('conn:status', onConn),
    () => store.off('config:changed', onConfigChanged),
    () => store.off('layer:change', onLayerChange),
    () => store.off('device:event', onDeviceEvent),
  ];

  render();
}

export function unmount() {
  for (const off of unsubscribers) off();
  unsubscribers = [];
  if (containerEl) containerEl.innerHTML = '';
  containerEl = null;
}
