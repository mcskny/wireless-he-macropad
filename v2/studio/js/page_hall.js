import { store } from './state.js';
import {
  cloneValue,
  defaultHallConfig,
  ensureH5Styles,
  escapeHtml,
  normalizeConfig,
} from './page_katmanlar.js';

export const HALL_MODES = Object.freeze(['Geleneksel', 'Rapid Trigger']);

export const HALL_FIELDS = Object.freeze([
  { key: 'point', label: 'Aktivasyon noktası', min: 0, max: 100, section: 'general' },
  { key: 'hysteresis', label: 'Histerezis', min: 0, max: 50, section: 'general' },
  { key: 'press', label: 'Basma hassasiyeti', min: 1, max: 100, section: 'rt' },
  { key: 'release', label: 'Bırakma hassasiyeti', min: 1, max: 100, section: 'rt' },
  { key: 'min', label: 'Alt sınır', min: 0, max: 99, section: 'rt' },
  { key: 'max', label: 'Üst sınır', min: 1, max: 100, section: 'rt' },
]);

export function clampKeyIndex(index) {
  const n = Number(index);
  if (!Number.isInteger(n) || n < 0 || n >= 12) return 4;
  return n;
}

export function clampHallField(field, value) {
  const def = HALL_FIELDS.find((f) => f.key === field);
  if (!def) return value;
  const num = Number(value);
  if (!Number.isFinite(num)) return defaultHallConfig()[field];
  return Math.max(def.min, Math.min(def.max, Math.round(num)));
}

export function normalizeHallArray(hallList) {
  if (!Array.isArray(hallList) || hallList.length !== 12) {
    return Array.from({ length: 12 }, () => defaultHallConfig());
  }
  return hallList.map((entry) => {
    const merged = { ...defaultHallConfig(), ...(entry || {}) };
    if (!HALL_MODES.includes(merged.mode)) merged.mode = 'Geleneksel';
    for (const f of HALL_FIELDS) {
      merged[f.key] = clampHallField(f.key, merged[f.key]);
    }
    return merged;
  });
}

export function applyHallFieldUpdate(hallList, selectedKey, allKeys, field, rawValue) {
  const list = normalizeHallArray(hallList);
  const key = clampKeyIndex(selectedKey);
  const value = field === 'mode'
    ? (HALL_MODES.includes(rawValue) ? rawValue : 'Geleneksel')
    : clampHallField(field, rawValue);

  if (allKeys) {
    return list.map((item) => ({ ...item, [field]: value }));
  }
  const next = list.map((item) => ({ ...item }));
  next[key] = { ...next[key], [field]: value };
  return next;
}

export function copyHallSettingsToAll(hallList, selectedKey) {
  const list = normalizeHallArray(hallList);
  const key = clampKeyIndex(selectedKey);
  const source = { ...list[key] };
  return {
    previousHall: list.map((item) => ({ ...item })),
    nextHall: Array.from({ length: 12 }, () => ({ ...source })),
  };
}

export function computeHallPreview(hallEntry, previewDepth) {
  const hall = { ...defaultHallConfig(), ...(hallEntry || {}) };
  const depth = Math.max(0, Math.min(100, Math.round(Number(previewDepth) || 0)));
  const point = Math.max(0, Math.min(100, Math.round(Number(hall.point) || 0)));
  const above = depth >= point;
  const barHeightPx = Math.max(4, Math.round((180 * depth) / 100));
  return {
    depth,
    point,
    above,
    statusText: above ? 'Eşiğin üzerinde' : 'Eşiğin altında',
    barHeightPx,
  };
}

function ensureH6Styles() {
  if (typeof document === 'undefined') return;
  if (document.getElementById('h6-hall-styles')) return;
  const style = document.createElement('style');
  style.id = 'h6-hall-styles';
  style.textContent = `
    .h6-range-row { display: grid; gap: 6px; }
    .h6-range-head { display: flex; align-items: center; justify-content: space-between; gap: 10px; font-size: 13.5px; font-weight: 560; }
    .h6-range-val { color: var(--accent, #a6f0ca); font-family: var(--font-mono, monospace); font-variant-numeric: tabular-nums; font-weight: 680; }
    .h6-range-row input[type="range"],
    .h6-preview-slider { width: 100%; accent-color: var(--accent, #a6f0ca); }
    .h6-seg-full { display: grid; grid-template-columns: 1fr 1fr; width: 100%; }
    .h6-seg-full .h5-seg-btn { text-align: center; }
    .h6-preview-stage {
      display: flex; align-items: center; justify-content: center; gap: 22px;
      padding: 18px 14px;
      border-radius: 16px;
      background: var(--surface-subtle, rgba(255,255,255,0.046));
      border: 1px solid var(--border, rgba(255,255,255,0.11));
      box-shadow: inset 0 1px 0 var(--specular, rgba(255,255,255,0.1));
    }
    .h6-capsule-track {
      position: relative;
      width: 32px; height: 180px; border-radius: 999px;
      background: var(--surface-inset, rgba(0,0,0,0.3));
      border: 1px solid var(--border-strong, rgba(255,255,255,0.18));
      box-shadow: inset 0 2px 8px rgba(0,0,0,0.28);
      display: flex; align-items: flex-end; overflow: hidden; flex-shrink: 0;
    }
    .h6-capsule-fill {
      width: 100%; border-radius: 999px;
      background: linear-gradient(to top, color-mix(in srgb, var(--accent, #a6f0ca) 28%, transparent), var(--accent-strong, #69e2aa) 65%, var(--accent, #a6f0ca));
      box-shadow: 0 0 16px var(--accent-glow, rgba(166,240,202,0.24));
      transition: height 40ms linear;
    }
    .h6-preview-info { display: grid; gap: 7px; min-width: 140px; }
    .h6-preview-pct {
      font-family: var(--font-mono, monospace);
      font-size: 44px; font-weight: 720; line-height: 1.05; letter-spacing: -0.03em;
      font-variant-numeric: tabular-nums; margin: 2px 0 0;
    }
    .h6-preview-status {
      display: inline-flex; align-items: center; width: fit-content;
      padding: 4px 10px; border-radius: 999px; font-size: 11.5px; font-weight: 700; margin: 0;
    }
    .h6-preview-status.above {
      background: color-mix(in srgb, var(--accent, #a6f0ca) 16%, transparent);
      border: 1px solid color-mix(in srgb, var(--accent, #a6f0ca) 42%, transparent);
      color: var(--accent, #a6f0ca);
    }
    .h6-preview-status.below {
      background: var(--surface-inset, rgba(0,0,0,0.25));
      border: 1px solid var(--border, rgba(255,255,255,0.1));
      color: var(--muted, #9ab0a6);
    }
    .h6-key-picker { width: 145px; max-width: 100%; }
  `;
  document.head.appendChild(style);
}

let containerEl = null;
let unsubscribers = [];

export function mount(el) {
  ensureH5Styles();
  ensureH6Styles();
  unmount();
  containerEl = el;

  let previewDepth = 35;
  let allKeys = false;
  let previousHall = null;
  let suppressConfigRender = false;

  function getSelectedKey() {
    return clampKeyIndex(store.get('selected'));
  }

  function getHallArray() {
    const cfg = normalizeConfig(store.get('config'));
    return normalizeHallArray(cfg.hall);
  }

  function saveHallArray(nextHall, silent = false) {
    if (silent) suppressConfigRender = true;
    try {
      store.set('config.hall', cloneValue(nextHall));
    } finally {
      suppressConfigRender = false;
    }
  }

  function updatePreviewDOM(hallEntry) {
    if (!containerEl) return;
    const p = computeHallPreview(hallEntry, previewDepth);
    const fillEl = containerEl.querySelector('#h6-preview-fill');
    if (fillEl) fillEl.style.height = `${p.barHeightPx}px`;

    const pctEl = containerEl.querySelector('#h6-preview-pct');
    if (pctEl) pctEl.textContent = `${p.depth}%`;

    const pointEl = containerEl.querySelector('#h6-preview-point');
    if (pointEl) pointEl.textContent = `Aktivasyon  ·  %${p.point}`;

    const statusEl = containerEl.querySelector('#h6-preview-status');
    if (statusEl) {
      statusEl.textContent = p.statusText;
      statusEl.className = `h6-preview-status ${p.above ? 'above' : 'below'}`;
    }
  }

  function renderRangeControl(fieldDef, value) {
    const rounded = Math.round(value);
    return `
      <div class="h6-range-row">
        <div class="h6-range-head">
          <label for="h6-range-${fieldDef.key}">${escapeHtml(fieldDef.label)}</label>
          <span class="h6-range-val" id="h6-val-${fieldDef.key}">${rounded}%</span>
        </div>
        <input
          type="range"
          id="h6-range-${fieldDef.key}"
          data-hall-range="${fieldDef.key}"
          min="${fieldDef.min}"
          max="${fieldDef.max}"
          step="1"
          value="${rounded}"
          aria-label="${escapeHtml(fieldDef.label)}"
        >
      </div>
    `;
  }

  function render() {
    if (!containerEl) return;
    const selected = getSelectedKey();
    const hallList = getHallArray();
    const hall = hallList[selected] || defaultHallConfig();
    const preview = computeHallPreview(hall, previewDepth);
    const generalFields = HALL_FIELDS.filter((f) => f.section === 'general');
    const rtFields = HALL_FIELDS.filter((f) => f.section === 'rt');
    const minMaxInvalid = hall.min >= hall.max;

    containerEl.innerHTML = `
      <div class="h5-page">
        <div class="h5-grid-2-preview">
          <section class="h5-card">
            <div class="h5-card-head">
              <div>
                <h2 class="h5-title">Tetikleme ayarları</h2>
                <p class="h5-sub">Yazdır ile seçili katmanın görevlerine kaydedilir</p>
              </div>
              ${!allKeys ? `
                <select class="h5-select h6-key-picker" id="h6-key-select" aria-label="Tuş">
                  ${Array.from({ length: 12 }, (_, k) => `<option value="${k}" ${k === selected ? 'selected' : ''}>KEY ${k}</option>`).join('')}
                </select>
              ` : ''}
            </div>

            <div class="h5-segmented h6-seg-full" role="group" aria-label="Uygulama alanı">
              <button type="button" class="h5-seg-btn ${!allKeys ? 'active' : ''}" data-scope="single">Seçili tuş</button>
              <button type="button" class="h5-seg-btn ${allKeys ? 'active' : ''}" data-scope="all">Tüm tuşlar</button>
            </div>

            <p class="h5-note">${allKeys
              ? `Bir ayarı değiştirdiğinde o değer tüm 12 tuşa uygulanır. Gösterilen değerler KEY ${selected} tuşuna aittir; diğer tuşların değerleri farklı olabilir.`
              : 'Değişiklikler yalnızca seçili tuşa uygulanır.'}</p>

            <div class="h5-field">
              <span class="h5-label">Tetikleme</span>
              <div class="h5-segmented h6-seg-full" role="group" aria-label="Tetikleme">
                ${HALL_MODES.map((m) => `
                  <button type="button" class="h5-seg-btn ${hall.mode === m ? 'active' : ''}" data-hall-mode="${escapeHtml(m)}">${escapeHtml(m)}</button>
                `).join('')}
              </div>
            </div>

            ${generalFields.map((f) => renderRangeControl(f, hall[f.key])).join('')}

            <hr class="h5-divider">
            <div class="h5-eyebrow">RAPID TRIGGER</div>

            ${rtFields.map((f) => renderRangeControl(f, hall[f.key])).join('')}

            <p class="h5-warn" id="h6-min-max-warn" ${minMaxInvalid ? '' : 'hidden'}>Alt sınır üst sınırdan küçük olmalı.</p>

            <hr class="h5-divider">
            <div class="h5-row">
              <button type="button" class="h5-btn" id="h6-copy-all">Seçili tuşun tüm ayarlarını 12 tuşa kopyala</button>
              ${previousHall ? `<button type="button" class="h5-btn" id="h6-undo-copy">Geri al</button>` : ''}
            </div>
            <p class="h5-note">Kopyalama diğer tuşların Hall ayarlarını değiştirir; kalibrasyon değerlerine dokunmaz.</p>
          </section>

          <section class="h5-card">
            <div>
              <h2 class="h5-title">Hareket önizlemesi</h2>
              <p class="h5-sub">Seçili tuş · örnek basılma</p>
            </div>

            <div class="h6-preview-stage">
              <div class="h6-capsule-track" aria-hidden="true">
                <div class="h6-capsule-fill" id="h6-preview-fill" style="height:${preview.barHeightPx}px;"></div>
              </div>
              <div class="h6-preview-info">
                <span class="h5-eyebrow" id="h6-preview-key">KEY ${selected}</span>
                <div class="h6-preview-pct" id="h6-preview-pct">${preview.depth}%</div>
                <span class="h5-note">Örnek hareket</span>
                <hr class="h5-divider">
                <span class="h5-note" id="h6-preview-point" style="color:var(--text, inherit);">Aktivasyon  ·  %${preview.point}</span>
                <p class="h6-preview-status ${preview.above ? 'above' : 'below'}" id="h6-preview-status">${escapeHtml(preview.statusText)}</p>
              </div>
            </div>

            <input
              type="range"
              class="h6-preview-slider"
              id="h6-preview-depth"
              min="0"
              max="100"
              step="1"
              value="${preview.depth}"
              aria-label="Örnek hareket"
            >

            <p class="h5-note">Görsel yalnızca konumu ve aktivasyon eşiğini karşılaştırır; Rapid Trigger davranışını simüle etmez. Yüzdeler fiziksel mm değildir.</p>
          </section>
        </div>
      </div>
    `;

    bindEvents();
  }

  function bindEvents() {
    containerEl.querySelector('#h6-key-select')?.addEventListener('change', (e) => {
      const nextKey = clampKeyIndex(Number(e.target.value));
      if (store.get('selected') !== nextKey) {
        store.set('selected', nextKey);
      } else {
        render();
      }
    });

    containerEl.querySelectorAll('[data-scope]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const nextAll = btn.dataset.scope === 'all';
        if (allKeys !== nextAll) {
          allKeys = nextAll;
          render();
        }
      });
    });

    containerEl.querySelectorAll('[data-hall-mode]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const nextMode = btn.dataset.hallMode;
        const selected = getSelectedKey();
        const nextHall = applyHallFieldUpdate(getHallArray(), selected, allKeys, 'mode', nextMode);
        saveHallArray(nextHall);
      });
    });

    containerEl.querySelectorAll('[data-hall-range]').forEach((slider) => {
      slider.addEventListener('input', (e) => {
        const field = slider.dataset.hallRange;
        const val = Number(e.target.value);
        const selected = getSelectedKey();
        const nextHall = applyHallFieldUpdate(getHallArray(), selected, allKeys, field, val);
        saveHallArray(nextHall, true);

        const activeEntry = nextHall[selected];
        const valEl = containerEl.querySelector(`#h6-val-${field}`);
        if (valEl) valEl.textContent = `${Math.round(activeEntry[field])}%`;

        const warnEl = containerEl.querySelector('#h6-min-max-warn');
        if (warnEl) warnEl.hidden = !(activeEntry.min >= activeEntry.max);

        if (field === 'point') {
          updatePreviewDOM(activeEntry);
        }
      });

      slider.addEventListener('change', () => {
        // Eşik değişimi sonrası harici dinleyicilerin güncel hali alması için render senkronu gerekmez,
        // ancak tüm değerlerin kırpılmış haliyle uyumlu olmasını koru.
        const selected = getSelectedKey();
        const hallList = getHallArray();
        updatePreviewDOM(hallList[selected]);
      });
    });

    containerEl.querySelector('#h6-copy-all')?.addEventListener('click', () => {
      const selected = getSelectedKey();
      const res = copyHallSettingsToAll(getHallArray(), selected);
      previousHall = res.previousHall;
      saveHallArray(res.nextHall);
    });

    containerEl.querySelector('#h6-undo-copy')?.addEventListener('click', () => {
      if (!previousHall) return;
      const restored = cloneValue(previousHall);
      previousHall = null;
      saveHallArray(restored);
    });

    containerEl.querySelector('#h6-preview-depth')?.addEventListener('input', (e) => {
      previewDepth = Math.max(0, Math.min(100, Math.round(Number(e.target.value) || 0)));
      const selected = getSelectedKey();
      const hallList = getHallArray();
      updatePreviewDOM(hallList[selected]);
    });
  }

  const onConfigChanged = (ev) => {
    if (suppressConfigRender) return;
    if (ev?.path === 'config') previousHall = null;
    render();
  };

  const onSelectedChange = () => {
    render();
  };

  store.on('config:changed', onConfigChanged);
  store.on('selected:change', onSelectedChange);
  unsubscribers = [
    () => store.off('config:changed', onConfigChanged),
    () => store.off('selected:change', onSelectedChange),
  ];

  render();
}

export function unmount() {
  for (const off of unsubscribers) off();
  unsubscribers = [];
  if (containerEl) containerEl.innerHTML = '';
  containerEl = null;
}
