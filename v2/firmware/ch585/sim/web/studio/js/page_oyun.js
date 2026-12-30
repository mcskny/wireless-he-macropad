import { store } from './state.js';
import { device } from './device.js';
import { notifyDesktopOnly } from './desktop_notice.js';
import {
  cloneValue,
  defaultGameSettings,
  ensureH5Styles,
  escapeHtml,
  getActiveLayerIndex,
  getChannelMap,
  isUsingBLE,
  normalizeConfig,
  sensorPercent,
  setActiveLayerIndex,
} from './page_katmanlar.js';

export function computeJoystickPreview(game, amounts) {
  const g = { ...defaultGameSettings(), ...(game || {}) };
  const driving = g.kind === 'driving';
  const flying = g.kind === 'flight';
  const analog = driving || flying;
  const assignments = [g.forward, g.left, g.back, g.right];
  const conflict = new Set(assignments).size !== 4;
  const hasSignal = assignments.every((k) => amounts[k] != null);

  const rawX = ((amounts[g.right] ?? 0) - (amounts[g.left] ?? 0)) / 100;
  let x = rawX;
  if (driving) {
    const zone = Math.min(0.5, Math.max(0, (g.deadzone ?? 10) / 100));
    x = Math.abs(rawX) <= zone ? 0 : (rawX < 0 ? -1 : 1) * Math.min(1, (Math.abs(rawX) - zone) / Math.max(0.0001, 1 - zone));
  }
  const y = ((amounts[g.forward] ?? 0) - (amounts[g.back] ?? 0)) / 100;
  const magnitude = Math.min(1, Math.hypot(x, y)) * 100;
  const maxKeyDepth = Math.max(...assignments.map((k) => amounts[k] ?? 0));

  let status = 'Yürüme';
  if (!g.enabled) status = 'Oyun modu kapalı';
  else if (!hasSignal) status = 'Veri bekleniyor';
  else if (conflict) status = 'Yönleri ayır';
  else if (flying) status = magnitude <= g.deadzone ? 'Kumanda merkezde' : 'Uçuş kumandası';
  else if (driving) status = x === 0 ? 'Direksiyon ortada' : x < 0 ? 'Sola dönüyor' : 'Sağa dönüyor';
  else if (magnitude <= g.deadzone) status = 'Bekliyor';
  else status = maxKeyDepth >= g.runPoint ? 'Koşma eşiğinde' : 'Yürüme';

  const activeDot = hasSignal && !conflict && g.enabled && (driving || magnitude > g.deadzone);
  const dotX = activeDot ? x * 65 : 0;
  const dotY = (hasSignal && !conflict && g.enabled && magnitude > g.deadzone) ? -y * 65 : 0;

  return { driving, flying, analog, conflict, hasSignal, x, y, magnitude, maxKeyDepth, status, dotX, dotY };
}

let containerEl = null;
let unsubscribers = [];

export function mount(el) {
  ensureH5Styles();
  unmount();
  containerEl = el;

  let preview = false;
  let previewKey = 4;
  let depth = 45;
  let confirmDirections = false;
  let undoGameState = null; // { index, layer }
  let connState = store.get('conn') || { kind: null, connected: false };
  let lastSensorFrame = null;
  let suppressConfigRender = false;

  function getConfig() {
    return normalizeConfig(store.get('config'));
  }

  function currentLayerIdx(cfg) {
    return getActiveLayerIndex(cfg.layers.length);
  }

  function saveLayers(layers, silent = false) {
    if (silent) suppressConfigRender = true;
    try {
      store.set('config.layers', layers);
    } finally {
      suppressConfigRender = false;
    }
  }

  function updateGameField(field, value, silent = false) {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const layer = cfg.layers[idx];
    const old = { ...defaultGameSettings(), ...(layer.game || {}) };
    const behaviors = layer.keyBehaviors;

    if (field === 'runPoint') {
      const blocked = [old.forward, old.left, old.back, old.right].some((k) => {
        const b = behaviors[k];
        return b && b.mode === 'twoStage' && b.secondAction === 'Koş · Shift' && value <= (cfg.hall[k]?.point ?? 50);
      });
      if (blocked) return;
    }

    const g = { ...old, [field]: value };
    layer.game = g;

    const oldKeys = [old.forward, old.left, old.back, old.right];
    const newKeys = [g.forward, g.left, g.back, g.right];
    const mappings = [
      [old.forward, g.forward, 'İleri · W'],
      [old.left, g.left, 'Sol · A'],
      [old.back, g.back, 'Geri · S'],
      [old.right, g.right, 'Sağ · D'],
    ];

    if (new Set(newKeys).size === 4) {
      for (const [before, after, name] of mappings) {
        if (before !== after && layer.keys[before] === name && (!layer.keys[after] || layer.keys[after] === name)) {
          layer.keys[before] = '';
          layer.keys[after] = name;
        }
      }
    }

    if (layer.socdSettings) {
      const socd = { ...layer.socdSettings };
      if (!socd.follows && new Set(oldKeys).size === 4) {
        if (socd.a === old.left && socd.b === old.right) socd.follows = 'ad';
        else if (socd.a === old.forward && socd.b === old.back) socd.follows = 'ws';
      }
      if (new Set(newKeys).size === 4) {
        if (socd.follows === 'ad') { socd.a = g.left; socd.b = g.right; }
        else if (socd.follows === 'ws') { socd.a = g.forward; socd.b = g.back; }
      }
      layer.socdSettings = socd;
    }

    if (Array.isArray(behaviors) && behaviors.length === 12 && new Set(newKeys).size === 4) {
      const owned = Array.isArray(old.managedRunKeys)
        ? old.managedRunKeys
        : (new Set(oldKeys).size === 4 && oldKeys.every((k) => behaviors[k]?.mode === 'twoStage' && behaviors[k]?.secondAction === 'Koş · Shift') ? oldKeys : null);
      if (owned && owned.length === 4 && owned.every((k) => k >= 0 && k < 12) && new Set(owned).size === 4) {
        const safe = owned.every((k) => behaviors[k]?.mode === 'twoStage' && behaviors[k]?.secondAction === 'Koş · Shift')
          && newKeys.every((k) => (owned.includes(k) || (!behaviors[k]?.secondAction && behaviors[k]?.mode === 'normal')) && g.runPoint > (cfg.hall[k]?.point ?? 50));
        if (safe) {
          for (const k of owned) {
            if (!newKeys.includes(k) && behaviors[k].mode === 'twoStage' && behaviors[k].secondAction === 'Koş · Shift') {
              behaviors[k].mode = 'normal';
              behaviors[k].secondAction = '';
            }
          }
          for (const k of newKeys) {
            behaviors[k].mode = 'twoStage';
            behaviors[k].secondAction = 'Koş · Shift';
            behaviors[k].secondPoint = g.runPoint;
          }
          g.managedRunKeys = newKeys;
          layer.game = g;
        }
      }
    }

    if (field === 'runPoint') {
      for (const k of newKeys) {
        if (behaviors[k]?.mode === 'twoStage' && behaviors[k]?.secondAction === 'Koş · Shift') {
          behaviors[k].secondPoint = g.runPoint;
        }
      }
    }

    if (!newKeys.includes(previewKey)) previewKey = g.forward;
    saveLayers(cfg.layers, silent);
    if (!silent) render();
  }

  function snapshotGameChange(cfg, idx) {
    undoGameState = { index: idx, layer: cloneValue(cfg.layers[idx]) };
  }

  function undoGameChange() {
    if (!undoGameState) return;
    const cfg = getConfig();
    if (undoGameState.index < cfg.layers.length) {
      cfg.layers[undoGameState.index] = undoGameState.layer;
      setActiveLayerIndex(undoGameState.index);
      saveLayers(cfg.layers);
    }
    undoGameState = null;
    render();
  }

  function applyDirections() {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    snapshotGameChange(cfg, idx);
    const layer = cfg.layers[idx];
    const g = layer.game || defaultGameSettings();
    const mappings = [
      [g.forward, 'İleri · W'],
      [g.left, 'Sol · A'],
      [g.back, 'Geri · S'],
      [g.right, 'Sağ · D'],
    ];
    const names = new Set(mappings.map(([, n]) => n));
    for (let i = 0; i < layer.keys.length; i += 1) {
      if (names.has(layer.keys[i])) layer.keys[i] = '';
    }
    for (const [key, name] of mappings) {
      layer.keys[key] = name;
    }
    confirmDirections = false;
    saveLayers(cfg.layers);
    render();
  }

  function applyRunStages() {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    snapshotGameChange(cfg, idx);
    const layer = cfg.layers[idx];
    const g = layer.game || defaultGameSettings();
    const assignments = [g.forward, g.left, g.back, g.right];
    for (const key of assignments) {
      layer.keyBehaviors[key].mode = 'twoStage';
      layer.keyBehaviors[key].secondPoint = g.runPoint;
      layer.keyBehaviors[key].secondAction = 'Koş · Shift';
    }
    g.managedRunKeys = assignments;
    layer.game = g;
    saveLayers(cfg.layers);
    render();
  }

  function setSOCD(a, b, follows) {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    snapshotGameChange(cfg, idx);
    cfg.layers[idx].socdSettings = { enabled: true, a, b, follows };
    saveLayers(cfg.layers);
    render();
  }

  function buildAmountsMap(cfg, g) {
    const assignments = [g.forward, g.left, g.back, g.right];
    const map = {};
    const channelMap = getChannelMap(cfg);
    const isRealSensor = Boolean(connState?.connected) && lastSensorFrame && !lastSensorFrame.extra?.demo;
    for (const k of assignments) {
      if (preview) {
        map[k] = previewKey === k ? depth : 0;
      } else if (isRealSensor && Array.isArray(lastSensorFrame.raw)) {
        const ch = channelMap[k];
        const cal = cfg.calibration[ch] || {};
        const exp = Array.isArray(cfg.responseCurves) ? cfg.responseCurves[ch] : 1;
        map[k] = sensorPercent(lastSensorFrame.raw[k], cal.free, cal.pressed, exp);
      } else {
        map[k] = null;
      }
    }
    return map;
  }

  function updatePreviewDOM() {
    if (!containerEl) return;
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const g = cfg.layers[idx].game || defaultGameSettings();
    const amounts = buildAmountsMap(cfg, g);
    const p = computeJoystickPreview(g, amounts);

    const dot = containerEl.querySelector('#h5-joy-dot');
    if (dot) {
      dot.style.transform = `translate(${p.dotX.toFixed(1)}px, ${p.dotY.toFixed(1)}px)`;
    }
    const statusEl = containerEl.querySelector('#h5-joy-status');
    if (statusEl) statusEl.textContent = p.status;

    const metricEl = containerEl.querySelector('#h5-joy-metric');
    if (metricEl) {
      if (p.flying) {
        metricEl.textContent = p.hasSignal
          ? `Roll ${p.x >= 0 ? '+' : ''}${Math.round(p.x * 100)}% · Pitch ${p.y >= 0 ? '+' : ''}${Math.round(p.y * 100)}%`
          : 'Roll — · Pitch —';
      } else if (p.driving) {
        metricEl.textContent = p.hasSignal
          ? `${p.x >= 0 ? '+' : ''}${Math.round(p.x * 100)}% · direksiyon`
          : '— · direksiyon';
      } else {
        metricEl.textContent = `${p.hasSignal ? `${Math.round(p.magnitude)}%` : '—'} · hareket miktarı`;
      }
    }

    const pedalsEl = containerEl.querySelector('#h5-joy-pedals');
    if (pedalsEl && p.driving) {
      const fVal = amounts[g.forward];
      const bVal = amounts[g.back];
      pedalsEl.innerHTML = `<span>Gaz: <b>${fVal != null ? `${Math.round(fVal)}%` : '—'}</b></span><span>Fren: <b>${bVal != null ? `${Math.round(bVal)}%` : '—'}</b></span>`;
    }
  }

  function keyOptionsHtml(selectedVal) {
    return Array.from({ length: 12 }, (_, k) => `<option value="${k}" ${k === selectedVal ? 'selected' : ''}>KEY ${k}</option>`).join('');
  }

  function render() {
    if (!containerEl) return;
    const usingBLE = isUsingBLE(connState);

    if (usingBLE) {
      containerEl.innerHTML = `
        <div class="h5-page">
          <div class="h5-card">
            <div class="h5-card-head">
              <div>
                <h2 class="h5-title">Oyun profili</h2>
                <p class="h5-sub">BLE bağlantısı algılandı</p>
              </div>
              <span class="h5-badge warn">BLE DESTEKLENMİYOR</span>
            </div>
            <p class="h5-warn">Bu özellik BLE bağlantısında kullanılamıyor. ESP-NOW / S3 bağlantısına geç.</p>
            <p class="h5-note">Analog oyun kumandası eksenleri (WASD joystick, direksiyon/gaz/fren ve uçuş roll/pitch) yalnızca USB / ESP-NOW S3 bağlantısında kullanılabilir.</p>
          </div>
        </div>
      `;
      return;
    }

    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const layer = cfg.layers[idx];
    const g = { ...defaultGameSettings(), ...(layer.game || {}) };
    const driving = g.kind === 'driving';
    const flying = g.kind === 'flight';
    const analog = driving || flying;
    const assignments = [g.forward, g.left, g.back, g.right];
    const conflict = new Set(assignments).size !== 4;
    const behaviors = layer.keyBehaviors;

    const directionsMismatch = [
      [g.forward, 'İleri · W'],
      [g.left, 'Sol · A'],
      [g.back, 'Geri · S'],
      [g.right, 'Sağ · D'],
    ].some(([k, name]) => layer.keys[k] !== name);

    const stageConflict = assignments.some((k) => g.runPoint <= (cfg.hall[k]?.point ?? 50));
    const runStagesMismatch = assignments.some((k) => (
      behaviors[k]?.mode !== 'twoStage' || behaviors[k]?.secondAction !== 'Koş · Shift' || behaviors[k]?.secondPoint !== g.runPoint
    ));
    const stageActionConflict = assignments.some((k) => (
      Boolean(behaviors[k]?.secondAction) && behaviors[k]?.secondAction !== 'Koş · Shift'
    ));

    if (!assignments.includes(previewKey)) previewKey = g.forward;
    const amounts = buildAmountsMap(cfg, g);
    const p = computeJoystickPreview(g, amounts);

    const labels = flying
      ? ['Pitch ileri', 'Roll sol', 'Pitch geri', 'Roll sağ']
      : driving
        ? ['Gaz', 'Direksiyon sol', 'Fren', 'Direksiyon sağ']
        : ['W · İleri', 'A · Sol', 'S · Geri', 'D · Sağ'];

    const segLabels = driving
      ? ['Gaz', 'Sol', 'Fren', 'Sağ']
      : ['W', 'A', 'S', 'D'];

    containerEl.innerHTML = `
      <div class="h5-page">
        <div class="h5-grid-2-preview">
          <div class="h5-card">
            <div>
              <h2 class="h5-title">Katmana özel oyun ayarları</h2>
              <p class="h5-sub">Seçili katman ve kayıtlı profille birlikte saklanır</p>
            </div>

            <div class="h5-segmented" role="tablist" aria-label="Katman seçimi">
              ${cfg.layers.map((l, i) => `
                <button class="h5-seg-btn ${i === idx ? 'active' : ''}" data-layer-idx="${i}">
                  ${escapeHtml(l.name || `Layer ${i + 1}`)}
                </button>
              `).join('')}
            </div>

            <label class="h5-check">
              <input type="checkbox" id="h5-game-enabled" ${g.enabled ? 'checked' : ''}>
              <span>Bu katmanda oyun modu</span>
            </label>
            <p class="h5-note">Oyun modu yerel bir taslaktır; kapalıyken ayarlar korunur.</p>

            <div class="h5-field">
              <span class="h5-label">Oyun profili türü</span>
              <div class="h5-segmented">
                <button class="h5-seg-btn ${!g.kind ? 'active' : ''}" data-game-kind="">Genel (WASD)</button>
                <button class="h5-seg-btn ${g.kind === 'driving' ? 'active' : ''}" data-game-kind="driving">Sürüş (Direksiyon/Gaz/Fren)</button>
                <button class="h5-seg-btn ${g.kind === 'flight' ? 'active' : ''}" data-game-kind="flight">Uçuş (Roll/Pitch)</button>
              </div>
            </div>

            <hr class="h5-divider">
            <div>
              <h3 class="h5-title" style="font-size:15px;">${flying ? 'Uçuş kontrolleri' : driving ? 'Sürüş kontrolleri' : 'Yön atamaları'}</h3>
              <p class="h5-sub">${flying ? 'Pitch ve roll eksenleri için tuş seç' : driving ? 'Gaz, fren ve analog direksiyon için tuş seç' : '12 Hall tuşundan dört farklı tuş seç'}</p>
            </div>

            <div class="h5-grid-2">
              <div class="h5-field">
                <label class="h5-label" for="h5-game-fwd">${labels[0]}</label>
                <select class="h5-select" id="h5-game-fwd">${keyOptionsHtml(g.forward)}</select>
              </div>
              <div class="h5-field">
                <label class="h5-label" for="h5-game-left">${labels[1]}</label>
                <select class="h5-select" id="h5-game-left">${keyOptionsHtml(g.left)}</select>
              </div>
              <div class="h5-field">
                <label class="h5-label" for="h5-game-back">${labels[2]}</label>
                <select class="h5-select" id="h5-game-back">${keyOptionsHtml(g.back)}</select>
              </div>
              <div class="h5-field">
                <label class="h5-label" for="h5-game-right">${labels[3]}</label>
                <select class="h5-select" id="h5-game-right">${keyOptionsHtml(g.right)}</select>
              </div>
            </div>
            ${conflict ? `<p class="h5-warn">Her yön için farklı bir tuş seç.</p>` : ''}

            <hr class="h5-divider">
            <div class="h5-eyebrow">${flying ? 'UÇUŞ KUMANDASI' : driving ? 'DİREKSİYON AYARLARI' : 'HAREKET EŞİKLERİ'}</div>

            <div class="h5-range-wrap">
              <div class="h5-row-between"><span class="h5-label">Ölü bölge</span><span class="h5-ok" id="h5-deadzone-val">${Math.round(g.deadzone)}%</span></div>
              <input type="range" id="h5-game-deadzone" min="0" max="50" value="${Math.round(g.deadzone)}">
            </div>

            ${!analog ? `
              <div class="h5-range-wrap">
                <div class="h5-row-between"><span class="h5-label">Koşma başlangıcı</span><span class="h5-ok" id="h5-runpoint-val">${Math.round(g.runPoint)}%</span></div>
                <input type="range" id="h5-game-runpoint" min="1" max="100" value="${Math.round(g.runPoint)}">
              </div>
              ${g.deadzone >= g.runPoint ? `<p class="h5-warn">Koşma eşiği ölü bölgeden büyük olmalı.</p>` : ''}
            ` : ''}

            <p class="h5-note">Oyun modu açıkken joystick yönleri bu seçimleri kullanır. Katman görevlerini değiştirmek için aşağıdaki düğmeyi kullan.</p>
            ${directionsMismatch ? `<p class="h5-warn">Yön görevleri oyun yönleriyle eşleşmiyor. Otomatik taşıma yalnız boş hedeflerde yapılır.</p>` : ''}

            ${!confirmDirections ? `
              <div class="h5-row">
                <button class="h5-btn" id="h5-dir-confirm-open" ${conflict ? 'disabled' : ''}>Yön görevlerini katmana uygula</button>
              </div>
            ` : `
              <div class="h5-callout-warn">
                <strong>Yön görevleri güncellensin mi?</strong>
                <p class="h5-note">Seçili tuşların görevleri W/A/S/D ile değiştirilir; eski aynı yön görevleri temizlenir.</p>
                <div class="h5-row">
                  <button class="h5-btn primary" id="h5-dir-apply">Görevleri uygula</button>
                  <button class="h5-btn" id="h5-dir-cancel">Vazgeç</button>
                </div>
              </div>
            `}

            ${!analog ? `
              ${runStagesMismatch ? `<p class="h5-note">Yönlerin koşma görevleri bu eşikle tam eşleşmiyor.</p>` : ''}
              <div>
                <button class="h5-btn" id="h5-apply-run" ${(conflict || g.deadzone >= g.runPoint || stageConflict || stageActionConflict) ? 'disabled' : ''}>Yönlere koşma görevini ata</button>
              </div>
              ${stageActionConflict ? `<p class="h5-warn">Bir yönün ikinci kademesinde başka bir görev var; önce o görevi düzenle.</p>` : ''}
              ${stageConflict ? `<p class="h5-warn">Koşma eşiği, yön tuşlarının her birinin Hall aktivasyon eşiğinden büyük olmalı.</p>` : ''}
              <p class="h5-note">Koş · Shift ikinci kademe olarak atanır. Koşma eşiği değişirse bu görevlerin eşiği güncellenir. Hall ilk eşikleri ortaktır.</p>
              <div class="h5-row">
                <button class="h5-btn" id="h5-socd-ad" ${conflict ? 'disabled' : ''}>A/D çiftini SOCD’ye aktar</button>
                <button class="h5-btn" id="h5-socd-ws" ${conflict ? 'disabled' : ''}>W/S çiftini SOCD’ye aktar</button>
              </div>
              <p class="h5-note">SOCD seçili katmana aittir; seçilen çift bu katmandaki önceki çifti değiştirir.</p>
            ` : `
              <p class="h5-note">${flying
                ? 'Roll ve pitch karşılıklı tuşların basılma farkından hesaplanır. Eksen yönlerini oyunda ayarlayabilirsin.'
                : 'Direksiyon = sağ basılma − sol basılma; ölü bölgeden sonra tam aralığa ölçeklenir. Gaz ve fren ayrı tuşlardır.'}</p>
            `}

            ${undoGameState && undoGameState.index === idx ? `
              <div><button class="h5-btn" id="h5-game-undo">Son işlemi geri al</button></div>
            ` : ''}
            <div class="h5-row">
              <button type="button" class="h5-btn" id="h5-desktop-bridge-btn">CrossOver / UDP masaüstü köprüsünü aç</button>
            </div>
            <p class="h5-note">Ayarlar bu tarayıcıda taslaktır.</p>
          </div>

          <div class="h5-card">
            <div class="h5-card-head">
              <div>
                <h3 class="h5-title">${flying ? 'Uçuş kumandası önizlemesi' : driving ? 'Direksiyon önizlemesi' : 'Hareket önizlemesi'}</h3>
                <p class="h5-sub">${preview ? 'Sanal tuş ve basılma' : 'Kalibre edilmiş sensör verileri'}</p>
              </div>
              <span class="h5-badge ${preview ? 'demo' : ''}">${preview ? 'DEMO · SİMÜLASYON' : 'CANLI VERİ'}</span>
            </div>

            <div class="h5-segmented">
              <button class="h5-seg-btn ${preview ? 'active' : ''}" data-source-mode="sim">Simülasyon</button>
              <button class="h5-seg-btn ${!preview ? 'active' : ''}" data-source-mode="live">Canlı veri</button>
            </div>

            <div class="h5-joy-stage">
              <div class="h5-joy-ring-outer" aria-hidden="true"></div>
              <div class="h5-joy-ring-inner" aria-hidden="true"></div>
              <div class="h5-joy-axis-v" aria-hidden="true"></div>
              <div class="h5-joy-axis-h" aria-hidden="true"></div>
              <div id="h5-joy-dot" class="h5-joy-dot" style="transform:translate(${p.dotX.toFixed(1)}px, ${p.dotY.toFixed(1)}px);">
                <div class="h5-joy-dot-core"></div>
              </div>
            </div>

            <div>
              <div id="h5-joy-status" class="h5-joy-status">${escapeHtml(p.status)}</div>
              <div id="h5-joy-metric" class="h5-joy-metric"></div>
            </div>

            ${driving ? `<div id="h5-joy-pedals" class="h5-row-between h5-note"></div>` : ''}

            ${preview ? `
              <div class="h5-segmented">
                ${[g.forward, g.left, g.back, g.right].map((k, idxSeg) => `
                  <button class="h5-seg-btn ${previewKey === k ? 'active' : ''}" data-preview-key="${k}" ${conflict ? 'disabled' : ''}>${escapeHtml(segLabels[idxSeg])}</button>
                `).join('')}
              </div>
              <div class="h5-range-wrap">
                <div class="h5-row-between"><span class="h5-label">Örnek basılma</span><span class="h5-ok" id="h5-sim-depth-val">${Math.round(depth)}%</span></div>
                <input type="range" id="h5-sim-depth" min="0" max="100" value="${Math.round(depth)}">
              </div>
              <p class="h5-note">${flying
                ? 'Simülasyon tek tuşu gösterir. Canlı modda her eksen iki tuşun farkını kullanır.'
                : driving
                  ? 'Simülasyon tek tuşu gösterir. Canlı modda iki direksiyon tuşunun farkı alınır.'
                  : 'Simülasyon tek yönü gösterir. Koşma eşiği her tuşun derinliğine ayrı bakar.'}</p>
            ` : `
              <p class="h5-note">Canlı önizleme için dört yönün de kalibre edilmesi gerekir.</p>
            `}
          </div>
        </div>
      </div>
    `;

    updatePreviewDOM();
    bindEvents();
  }

  function bindEvents() {
    containerEl.querySelectorAll('[data-layer-idx]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const next = Number(btn.dataset.layerIdx);
        setActiveLayerIndex(next);
        device.send?.('layer', { layer: next });
        render();
      });
    });

    containerEl.querySelector('#h5-game-enabled')?.addEventListener('change', (e) => {
      updateGameField('enabled', e.target.checked);
      if (e.target.checked) {
        notifyDesktopOnly('desktop-bridge');
      }
    });
    containerEl.querySelector('#h5-desktop-bridge-btn')?.addEventListener('click', () => {
      notifyDesktopOnly('desktop-bridge');
    });

    containerEl.querySelectorAll('[data-game-kind]').forEach((btn) => {
      btn.addEventListener('click', () => {
        updateGameField('kind', btn.dataset.gameKind || null);
      });
    });

    const wireKeySelect = (id, field) => {
      containerEl.querySelector(id)?.addEventListener('change', (e) => {
        updateGameField(field, Number(e.target.value));
      });
    };
    wireKeySelect('#h5-game-fwd', 'forward');
    wireKeySelect('#h5-game-left', 'left');
    wireKeySelect('#h5-game-back', 'back');
    wireKeySelect('#h5-game-right', 'right');

    containerEl.querySelector('#h5-game-deadzone')?.addEventListener('input', (e) => {
      const val = Number(e.target.value);
      updateGameField('deadzone', val, true);
      const valEl = containerEl.querySelector('#h5-deadzone-val');
      if (valEl) valEl.textContent = `${Math.round(val)}%`;
      updatePreviewDOM();
    });
    containerEl.querySelector('#h5-game-deadzone')?.addEventListener('change', () => render());

    containerEl.querySelector('#h5-game-runpoint')?.addEventListener('input', (e) => {
      const val = Number(e.target.value);
      updateGameField('runPoint', val, true);
      const valEl = containerEl.querySelector('#h5-runpoint-val');
      if (valEl) valEl.textContent = `${Math.round(val)}%`;
      updatePreviewDOM();
    });
    containerEl.querySelector('#h5-game-runpoint')?.addEventListener('change', () => render());

    containerEl.querySelector('#h5-dir-confirm-open')?.addEventListener('click', () => {
      confirmDirections = true;
      render();
    });
    containerEl.querySelector('#h5-dir-cancel')?.addEventListener('click', () => {
      confirmDirections = false;
      render();
    });
    containerEl.querySelector('#h5-dir-apply')?.addEventListener('click', applyDirections);
    containerEl.querySelector('#h5-apply-run')?.addEventListener('click', applyRunStages);

    containerEl.querySelector('#h5-socd-ad')?.addEventListener('click', () => {
      const g = getConfig().layers[currentLayerIdx(getConfig())].game || defaultGameSettings();
      setSOCD(g.left, g.right, 'ad');
    });
    containerEl.querySelector('#h5-socd-ws')?.addEventListener('click', () => {
      const g = getConfig().layers[currentLayerIdx(getConfig())].game || defaultGameSettings();
      setSOCD(g.forward, g.back, 'ws');
    });
    containerEl.querySelector('#h5-game-undo')?.addEventListener('click', undoGameChange);

    containerEl.querySelectorAll('[data-source-mode]').forEach((btn) => {
      btn.addEventListener('click', () => {
        preview = btn.dataset.sourceMode === 'sim';
        render();
      });
    });

    containerEl.querySelectorAll('[data-preview-key]').forEach((btn) => {
      btn.addEventListener('click', () => {
        previewKey = Number(btn.dataset.previewKey);
        render();
      });
    });

    containerEl.querySelector('#h5-sim-depth')?.addEventListener('input', (e) => {
      depth = Number(e.target.value);
      const valEl = containerEl.querySelector('#h5-sim-depth-val');
      if (valEl) valEl.textContent = `${Math.round(depth)}%`;
      updatePreviewDOM();
    });
  }

  const onConn = (status) => {
    connState = status || { kind: null, connected: false };
    render();
  };
  const onSensor = (frame) => {
    lastSensorFrame = frame;
    if (!preview) updatePreviewDOM();
  };
  const onDeviceEvent = (ev) => {
    if (ev?.type === 'layer' && Number.isInteger(ev.layer)) {
      setActiveLayerIndex(ev.layer);
      render();
    }
  };
  const onConfigChanged = () => {
    if (!suppressConfigRender) render();
  };
  const onLayerChange = (ev) => {
    if (ev && Number.isInteger(ev.layer)) render();
  };

  store.on('conn:status', onConn);
  store.on('sensor:frame', onSensor);
  store.on('device:event', onDeviceEvent);
  store.on('config:changed', onConfigChanged);
  store.on('layer:change', onLayerChange);
  unsubscribers = [
    () => store.off('conn:status', onConn),
    () => store.off('sensor:frame', onSensor),
    () => store.off('device:event', onDeviceEvent),
    () => store.off('config:changed', onConfigChanged),
    () => store.off('layer:change', onLayerChange),
  ];

  render();
}

export function unmount() {
  for (const off of unsubscribers) off();
  unsubscribers = [];
  if (containerEl) containerEl.innerHTML = '';
  containerEl = null;
}
