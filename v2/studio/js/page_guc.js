/**
 * Wireless HE Studio — "Güç ve pil" sayfası (Native.swift PowerView + RateStatusCard karşılığı).
 * Hedef cihazın güç tercihleri (Dijital / Hibrit / Agresif), hareketsizlik süresi,
 * temel parlaklık üst sınırı, planlanan paket/pil bildirimleri ve canlı hız telemetrisi.
 */

import { store } from './state.js';
import { notifyDesktopOnly } from './desktop_notice.js';

export const POWER_MODES = Object.freeze(['Dijital', 'Hibrit', 'Agresif']);

export const IDLE_MIN = 1;
export const IDLE_MAX = 240;
export const BRIGHTNESS_MIN = 0;
export const BRIGHTNESS_MAX = 100;

export const BATTERY_NOTIFICATIONS = Object.freeze([
  { threshold: 50, detail: '6 LED uyarısı' },
  { threshold: 25, detail: '3 LED · parlaklık sınırı' },
  { threshold: 15, detail: 'Katman LED uyarısı' },
  { threshold: 5, detail: 'Kritik kapanma' },
]);

export function normalizePowerMode(mode) {
  return POWER_MODES.includes(mode) ? mode : 'Hibrit';
}

export function clampPowerIdle(value) {
  const num = Number(value);
  if (!Number.isFinite(num)) return 15;
  return Math.max(IDLE_MIN, Math.min(IDLE_MAX, Math.round(num)));
}

export function clampPowerBrightness(value) {
  const num = Number(value);
  if (!Number.isFinite(num)) return 60;
  return Math.max(BRIGHTNESS_MIN, Math.min(BRIGHTNESS_MAX, Math.round(num)));
}

export function normalizePowerState(rawConfig) {
  const cfg = rawConfig && typeof rawConfig === 'object' ? rawConfig : {};
  return {
    mode: normalizePowerMode(cfg.mode),
    idle: clampPowerIdle(cfg.idle),
    brightness: clampPowerBrightness(cfg.brightness),
  };
}

export function getModeDescription(mode) {
  switch (normalizePowerMode(mode)) {
    case 'Dijital':
      return 'Dijital algılama ile uyanma ve düşük güçte bekleme hedeflenir.';
    case 'Agresif':
      return 'Analog sensörler sürekli açık tutulur; tam veri paketi hedeflenir.';
    default:
      return 'Dijital algılama analog beslemeyi açar; hareketsizlikte uykuya dönülür.';
  }
}

export function getPacketDescription(mode) {
  switch (normalizePowerMode(mode)) {
    case 'Dijital':
      return '5 bayt';
    case 'Agresif':
      return '23 bayt';
    default:
      return '5 / 23 bayt';
  }
}

export function isUsingBLE(conn) {
  return Boolean(conn && conn.connected && conn.kind === 'ble');
}

export function computeRateTelemetryMetrics(rateStatus, bridgeStatus) {
  if (!rateStatus || typeof rateStatus !== 'object') {
    return { present: false, valid: false, active: null };
  }

  const active = Boolean(rateStatus.active);
  if (!rateStatus.stats_valid) {
    return { present: true, valid: false, active };
  }

  const appOpen = Boolean(rateStatus.app_open);
  const gateEnabled = Boolean(rateStatus.gate_enabled);
  const intervalMs = Number(rateStatus.interval_ms);
  const validInterval = Number.isFinite(intervalMs) && intervalMs > 0 ? intervalMs : 0;
  const scans = Number(rateStatus.scans);
  const submitted = Number(rateStatus.submitted);

  const scanTarget = active ? 1000 : 100;
  const sendTarget = active ? 1000 : (appOpen ? 100 : 10);
  const scanRate = validInterval > 0 && Number.isFinite(scans)
    ? Math.round((scans * 1000) / validInterval)
    : 0;
  const sendRate = validInterval > 0 && Number.isFinite(submitted)
    ? Math.round((submitted * 1000) / validInterval)
    : 0;

  const hasBridge = Boolean(bridgeStatus && typeof bridgeStatus === 'object');
  const rxText = hasBridge && bridgeStatus.rx != null ? `~${bridgeStatus.rx} / s` : '—';
  const gapsText = hasBridge && bridgeStatus.sequence_gaps != null
    ? String(bridgeStatus.sequence_gaps)
    : '—';

  let gatePercent = null;
  if (gateEnabled && rateStatus.gate_on_us != null && validInterval > 0) {
    const gateOnUs = Number(rateStatus.gate_on_us);
    if (Number.isFinite(gateOnUs)) {
      gatePercent = Math.min(100, Math.max(0, (gateOnUs / (validInterval * 1000)) * 100));
    }
  }

  return {
    present: true,
    valid: true,
    active,
    appOpen,
    gateEnabled,
    scanTarget,
    sendTarget,
    scanRate,
    sendRate,
    rxText,
    gapsText,
    gatePercent,
  };
}

function escapeHtml(text) {
  return String(text ?? '')
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

function ensureH7Styles() {
  if (typeof document === 'undefined') return;
  if (document.getElementById('h7-power-styles')) return;
  const style = document.createElement('style');
  style.id = 'h7-power-styles';
  style.textContent = `
    .h7-power-page {
      display: grid;
      gap: 16px;
    }
    .h7-columns {
      display: grid;
      grid-template-columns: minmax(0, 1fr) minmax(270px, 340px);
      gap: 16px;
      align-items: start;
    }
    @media (max-width: 960px) {
      .h7-columns {
        grid-template-columns: 1fr;
      }
    }
    .h7-card {
      display: grid;
      gap: 16px;
    }
    .h7-card-spacious {
      gap: 20px;
    }
    .h7-card-head {
      display: flex;
      align-items: flex-start;
      justify-content: space-between;
      gap: 12px;
      flex-wrap: wrap;
    }
    .h7-state-tag {
      display: inline-flex;
      align-items: center;
      padding: 5px 11px;
      border-radius: 999px;
      font-size: 11px;
      font-weight: 720;
      letter-spacing: 0.04em;
      border: 1px solid var(--border);
      background: var(--surface-subtle);
      color: var(--muted);
    }
    .h7-state-tag.is-active {
      color: var(--accent);
      border-color: color-mix(in srgb, var(--accent) 42%, transparent);
      background: color-mix(in srgb, var(--accent) 13%, transparent);
    }
    .h7-metrics-4 {
      display: grid;
      grid-template-columns: repeat(4, minmax(0, 1fr));
      gap: 12px;
    }
    @media (max-width: 760px) {
      .h7-metrics-4 {
        grid-template-columns: repeat(2, minmax(0, 1fr));
      }
    }
    .h7-metric {
      display: flex;
      flex-direction: column;
      gap: 4px;
      min-inline-size: 0;
      padding: 13px 14px;
      border-radius: var(--radius-inner, 14px);
      background: var(--surface-subtle);
      border: 1px solid var(--border);
      box-shadow: inset 0 1px 0 var(--specular, rgba(255,255,255,0.1));
    }
    .h7-metric-lbl {
      font-size: 12px;
      color: var(--muted);
    }
    .h7-metric-val {
      font-size: 23px;
      font-weight: 720;
      letter-spacing: -0.02em;
      line-height: 1.2;
      color: var(--accent);
      font-family: var(--font-mono);
      font-variant-numeric: tabular-nums;
    }
    .h7-metric-note {
      font-size: 11px;
      color: var(--muted);
    }
    .h7-row-between {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
      flex-wrap: wrap;
    }
    .h7-status-pair {
      font-size: 11.5px;
      color: var(--muted);
    }
    .h7-gate-head {
      font-size: 12.5px;
      font-weight: 600;
    }
    .h7-gate-val {
      color: var(--accent);
      font-family: var(--font-mono);
      font-variant-numeric: tabular-nums;
    }
    .h7-progress {
      inline-size: 100%;
      block-size: 8px;
      border-radius: 999px;
      border: 1px solid var(--border);
      overflow: hidden;
      background: var(--surface-inset, var(--surface-subtle));
      accent-color: var(--accent);
      appearance: none;
    }
    .h7-progress::-webkit-progress-bar {
      background: var(--surface-inset, var(--surface-subtle));
      border-radius: 999px;
    }
    .h7-progress::-webkit-progress-value {
      background: linear-gradient(90deg, var(--accent-strong, var(--accent)), var(--accent));
      border-radius: 999px;
    }
    .h7-progress::-moz-progress-bar {
      background: var(--accent);
      border-radius: 999px;
    }
    .h7-segmented {
      display: grid;
      grid-template-columns: repeat(3, minmax(0, 1fr));
      gap: 4px;
      padding: 4px;
      border-radius: 12px;
      background: var(--surface-inset, var(--surface-subtle));
      border: 1px solid var(--border);
    }
    .h7-segmented.is-disabled {
      opacity: 0.45;
    }
    .h7-seg-btn {
      border: 1px solid transparent;
      border-radius: 8px;
      padding: 7px 10px;
      background: transparent;
      color: var(--muted);
      font-size: 12.5px;
      font-weight: 620;
      cursor: pointer;
      transition: background-color var(--dur-base, 180ms) var(--ease-out, ease), color var(--dur-base, 180ms) var(--ease-out, ease);
    }
    .h7-seg-btn:hover:not(:disabled):not(.active) {
      color: var(--text);
      background: var(--surface-subtle);
    }
    .h7-seg-btn.active {
      background: linear-gradient(180deg, var(--accent) 0%, var(--accent-strong, var(--accent)) 100%);
      color: var(--accent-ink);
      font-weight: 720;
      box-shadow: 0 4px 12px -4px var(--accent-glow, transparent), inset 0 1px 0 rgba(255,255,255,0.42);
    }
    .h7-seg-btn:disabled {
      cursor: not-allowed;
    }
    .h7-mode-callout {
      display: flex;
      align-items: flex-start;
      gap: 12px;
      padding: 16px;
      border-radius: 14px;
      background: linear-gradient(155deg, color-mix(in srgb, var(--accent) 12%, transparent), color-mix(in srgb, var(--accent) 4%, transparent));
      border: 1px solid color-mix(in srgb, var(--accent) 28%, transparent);
      box-shadow: inset 0 1px 0 var(--specular, rgba(255,255,255,0.1));
    }
    .h7-mode-icon {
      inline-size: 24px;
      block-size: 24px;
      flex-shrink: 0;
      color: var(--accent);
      margin-block-start: 1px;
    }
    .h7-mode-callout h3 {
      margin: 0 0 5px;
      font-size: 15px;
      font-weight: 700;
    }
    .h7-mode-callout p {
      margin: 0;
      font-size: 12px;
      color: var(--muted);
      line-height: 1.45;
    }
    .h7-range {
      display: grid;
      gap: 6px;
    }
    .h7-range.is-disabled {
      opacity: 0.45;
    }
    .h7-range-head {
      display: flex;
      align-items: baseline;
      justify-content: space-between;
      gap: 10px;
      font-size: 13.5px;
      font-weight: 550;
    }
    .h7-range-val {
      color: var(--accent);
      font-family: var(--font-mono);
      font-variant-numeric: tabular-nums;
      font-weight: 650;
    }
    .h7-range input[type="range"] {
      inline-size: 100%;
      margin: 0;
      accent-color: var(--accent);
    }
    .h7-range input[type="range"]:disabled {
      cursor: not-allowed;
    }
    .h7-caption {
      margin: 0;
      font-size: 12px;
      color: var(--muted);
      line-height: 1.45;
    }
    .h7-caption-sm {
      margin: 0;
      font-size: 11px;
      color: var(--muted);
      line-height: 1.45;
    }
    .h7-divider {
      border: 0;
      block-size: 1px;
      background: var(--border);
      margin: 0;
    }
    .h7-packet-row {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
    }
    .h7-packet-label {
      display: inline-flex;
      align-items: center;
      gap: 8px;
      font-size: 13.5px;
      font-weight: 600;
    }
    .h7-packet-icon {
      inline-size: 16px;
      block-size: 16px;
      color: var(--muted);
      flex-shrink: 0;
    }
    .h7-packet-val {
      font-size: 16px;
      font-weight: 700;
      color: var(--accent);
      font-family: var(--font-mono);
      font-variant-numeric: tabular-nums;
    }
    .h7-battery-eyebrow {
      margin: 0;
      font-size: 10.5px;
      font-weight: 750;
      letter-spacing: 1px;
      text-transform: uppercase;
      color: var(--accent);
    }
    .h7-battery-list {
      list-style: none;
      margin: 0;
      padding: 0;
      display: grid;
      gap: 8px;
    }
    .h7-battery-item {
      display: flex;
      align-items: center;
      gap: 10px;
      padding: 7px 10px;
      border-radius: 10px;
      background: var(--surface-subtle);
      border: 1px solid var(--border);
      font-size: 12px;
    }
    .h7-battery-pct {
      inline-size: 42px;
      flex-shrink: 0;
      font-weight: 700;
      color: var(--accent);
      font-family: var(--font-mono);
      font-variant-numeric: tabular-nums;
    }
    .h7-battery-item[data-level="25"] .h7-battery-pct,
    .h7-battery-item[data-level="15"] .h7-battery-pct {
      color: var(--warn);
    }
    .h7-battery-item[data-level="5"] .h7-battery-pct {
      color: var(--danger);
    }
    .h7-battery-detail {
      color: var(--muted);
    }
    @media (forced-colors: active) {
      .h7-mode-callout,
      .h7-segmented,
      .h7-progress {
        border: 1px solid CanvasText;
      }
      .h7-seg-btn.active {
        background: Highlight;
        color: HighlightText;
      }
    }
  `;
  document.head.appendChild(style);
}

let containerEl = null;
let unsubscribers = [];

export function mount(el) {
  unmount();
  ensureH7Styles();
  containerEl = el;

  let connState = store.get('conn') || { kind: null, connected: false };
  let rateStatus = null;
  let bridgeStatus = null;
  let suppressConfigRender = false;

  function renderRateSection() {
    if (!containerEl) return;
    const badgeEl = containerEl.querySelector('#h7-rate-state');
    const bodyEl = containerEl.querySelector('#h7-rate-body');
    if (!badgeEl || !bodyEl) return;

    const metrics = computeRateTelemetryMetrics(rateStatus, bridgeStatus);
    if (metrics.present) {
      badgeEl.hidden = false;
      badgeEl.textContent = metrics.active ? 'AKTİF' : 'BEKLEMEDE';
      badgeEl.classList.toggle('is-active', metrics.active);
    } else {
      badgeEl.hidden = true;
      badgeEl.textContent = '';
      badgeEl.classList.remove('is-active');
    }

    if (!metrics.valid) {
      bodyEl.innerHTML = `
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

    const gateHtml = metrics.gatePercent != null
      ? `
        <div class="h7-row-between h7-gate-head">
          <span>Komutlanan analog besleme</span>
          <span class="h7-gate-val">${metrics.gatePercent.toFixed(1)}%</span>
        </div>
        <progress class="h7-progress" max="100" value="${metrics.gatePercent.toFixed(1)}" aria-label="Komutlanan analog besleme"></progress>
        <p class="h7-caption-sm">Bu oran GPIO açma süresidir; voltaj ve güç tüketimi ölçümü değildir.</p>
      `
      : '';

    bodyEl.innerHTML = `
      <div class="h7-metrics-4">
        <div class="h7-metric">
          <span class="h7-metric-lbl">C6 tarama</span>
          <span class="h7-metric-val">${metrics.scanRate} Hz</span>
          <span class="h7-metric-note">Hedef: ${metrics.scanTarget} Hz</span>
        </div>
        <div class="h7-metric">
          <span class="h7-metric-lbl">C6 gönderim</span>
          <span class="h7-metric-val">${metrics.sendRate} Hz</span>
          <span class="h7-metric-note">Hedef: ${metrics.sendTarget} Hz</span>
        </div>
        <div class="h7-metric">
          <span class="h7-metric-lbl">S3 alım</span>
          <span class="h7-metric-val">${escapeHtml(metrics.rxText)}</span>
          <span class="h7-metric-note">Alınan paket</span>
        </div>
        <div class="h7-metric">
          <span class="h7-metric-lbl">Sıra boşluğu</span>
          <span class="h7-metric-val">${escapeHtml(metrics.gapsText)}</span>
          <span class="h7-metric-note">Son aralık</span>
        </div>
      </div>
      <div class="h7-row-between h7-status-pair">
        <span>${metrics.appOpen ? 'Uygulama bildirimi: açık' : 'Uygulama bildirimi: kapalı'}</span>
        <span>${metrics.gateEnabled ? 'MOSFET kontrolü: açık' : 'MOSFET kontrolü: kapalı'}</span>
      </div>
      ${gateHtml}
      <p class="h7-caption-sm">C6 gönderimi radyo sürücüsüne iletilen örneklerdir; alınma garantisi değildir. MOSFET durumu enerji ölçümü değildir.</p>
    `;
  }

  function render() {
    if (!containerEl) return;

    const power = normalizePowerState(store.get('config'));
    const usingBLE = isUsingBLE(connState);
    const modeDesc = getModeDescription(power.mode);
    const packetDesc = getPacketDescription(power.mode);

    containerEl.innerHTML = `
      <div class="h7-power-page">
        <section class="glass-card h7-card" aria-labelledby="h7-rate-title">
          <div class="h7-card-head">
            <div class="section-title">
              <h2 id="h7-rate-title">Canlı hız ve güç durumu</h2>
              <p>C6 ve S3 ölçümü · son yaklaşık 1 saniye</p>
            </div>
            <span class="h7-state-tag" id="h7-rate-state" hidden></span>
          </div>
          <div id="h7-rate-body" class="h7-card"></div>
        </section>

        <div class="h7-columns">
          <section class="glass-card h7-card h7-card-spacious" aria-labelledby="h7-power-title">
            <div class="section-title">
              <h2 id="h7-power-title">Güç davranışı</h2>
              <p>Algoritma taslağı · cihazda uygulanmaz</p>
            </div>

            <div class="h7-segmented ${usingBLE ? 'is-disabled' : ''}" role="radiogroup" aria-label="Mod">
              ${POWER_MODES.map((m) => `
                <button
                  type="button"
                  role="radio"
                  aria-checked="${power.mode === m ? 'true' : 'false'}"
                  class="h7-seg-btn ${power.mode === m ? 'active' : ''}"
                  data-power-mode="${escapeHtml(m)}"
                  ${usingBLE ? 'disabled' : ''}
                >${escapeHtml(m)}</button>
              `).join('')}
            </div>

            <div class="h7-mode-callout">
              <svg class="h7-mode-icon" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
                <path d="M12 2a10 10 0 1 0 10 10A10 10 0 0 0 12 2Zm1.1 11.4-2.3 4.6a.6.6 0 0 1-1.1-.4l.8-4.1H8.1a.6.6 0 0 1-.5-.9l3.3-6.6a.6.6 0 0 1 1.1.4l-.8 4.1h2.4a.6.6 0 0 1 .5.9Z"/>
              </svg>
              <div>
                <h3 id="h7-mode-heading">${escapeHtml(power.mode)} mod</h3>
                <p id="h7-mode-desc">${escapeHtml(modeDesc)}</p>
              </div>
            </div>

            <div class="h7-range ${usingBLE ? 'is-disabled' : ''}">
              <div class="h7-range-head">
                <label for="h7-idle-range">Hibrit hareketsizlik süresi</label>
                <span class="h7-range-val" id="h7-idle-val">${power.idle} dk</span>
              </div>
              <input
                type="range"
                id="h7-idle-range"
                min="${IDLE_MIN}"
                max="${IDLE_MAX}"
                step="1"
                value="${power.idle}"
                aria-valuetext="${power.idle} dk"
                ${usingBLE ? 'disabled' : ''}
              >
            </div>

            <div class="h7-range">
              <div class="h7-range-head">
                <label for="h7-brightness-range">Temel parlaklık</label>
                <span class="h7-range-val" id="h7-brightness-val">${power.brightness}%</span>
              </div>
              <input
                type="range"
                id="h7-brightness-range"
                min="${BRIGHTNESS_MIN}"
                max="${BRIGHTNESS_MAX}"
                step="1"
                value="${power.brightness}"
                aria-valuetext="${power.brightness}%"
              >
            </div>

            <p class="h7-caption">Katman parlaklığı için üst sınırdır; fiziksel ışıklara uygulanır. Önizleme parlaklık ayarıyla orantılanır.</p>
            <p class="h7-caption">Seçimler yerel taslak olarak saklanır. Pil seviyesi ve güç tüketimi ölçülmüyor.</p>
          </section>

          <section class="glass-card h7-card" aria-labelledby="h7-planned-title">
            <div class="section-title">
              <h2 id="h7-planned-title">Planlanan sistem</h2>
              <p>Paylaşılan C6 algoritmasına göre</p>
            </div>

            <div class="h7-packet-row">
              <span class="h7-packet-label">
                <svg class="h7-packet-icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
                  <path d="M16.5 9.4 7.55 4.24"/>
                  <path d="M21 16V8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73l7 4a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16Z"/>
                  <polyline points="3.29 7 12 12 20.71 7"/>
                  <line x1="12" y1="22" x2="12" y2="12"/>
                </svg>
                <span>Paket</span>
              </span>
              <span class="h7-packet-val" id="h7-packet-val">${escapeHtml(packetDesc)}</span>
            </div>

            <p class="h7-caption">Hibrit modda dijital bekleme ve analog aktif durum için farklı paketler planlanıyor.</p>

            <hr class="h7-divider">

            <p class="h7-battery-eyebrow">PİL BİLDİRİMLERİ</p>
            <ul class="h7-battery-list">
              ${BATTERY_NOTIFICATIONS.map((item) => `
                <li class="h7-battery-item" data-level="${item.threshold}">
                  <span class="h7-battery-pct">%${item.threshold}</span>
                  <span class="h7-battery-detail">${escapeHtml(item.detail)}</span>
                </li>
              `).join('')}
            </ul>

            <p class="h7-caption">Bunlar hedef davranışlardır; mevcut test platformunda pil okunmaz.</p>
          </section>
        </div>
      </div>
    `;

    renderRateSection();
    bindEvents();
  }

  function bindEvents() {
    if (!containerEl) return;

    containerEl.querySelectorAll('[data-power-mode]').forEach((btn) => {
      btn.addEventListener('click', () => {
        if (isUsingBLE(connState)) return;
        const nextMode = normalizePowerMode(btn.dataset.powerMode);
        store.set('config.mode', nextMode);
        notifyDesktopOnly('power-behavior');
      });
    });

    const idleInput = containerEl.querySelector('#h7-idle-range');
    idleInput?.addEventListener('input', (e) => {
      if (isUsingBLE(connState)) return;
      const val = clampPowerIdle(e.target.value);
      const valEl = containerEl.querySelector('#h7-idle-val');
      if (valEl) valEl.textContent = `${val} dk`;
      e.target.setAttribute('aria-valuetext', `${val} dk`);
      suppressConfigRender = true;
      try {
        store.set('config.idle', val);
      } finally {
        suppressConfigRender = false;
      }
    });
    idleInput?.addEventListener('change', () => {
      if (isUsingBLE(connState)) return;
      notifyDesktopOnly('power-behavior');
    });

    const brightInput = containerEl.querySelector('#h7-brightness-range');
    brightInput?.addEventListener('input', (e) => {
      const val = clampPowerBrightness(e.target.value);
      const valEl = containerEl.querySelector('#h7-brightness-val');
      if (valEl) valEl.textContent = `${val}%`;
      e.target.setAttribute('aria-valuetext', `${val}%`);
      suppressConfigRender = true;
      try {
        store.set('config.brightness', val);
      } finally {
        suppressConfigRender = false;
      }
    });
  }

  const onConn = (status) => {
    connState = status || { kind: null, connected: false };
    if (!connState.connected || isUsingBLE(connState)) {
      rateStatus = null;
      bridgeStatus = null;
    }
    render();
  };

  const onDeviceEvent = (ev) => {
    if (!ev || typeof ev !== 'object') return;
    const type = ev.type;
    if (type === 'rate' || type === 'rate_status' || ev.rate_status) {
      rateStatus = ev.rate_status || ev;
      renderRateSection();
    } else if (type === 'bridge' || type === 'bridge_status' || type === 'bridge_diagnostics' || ev.bridge_status) {
      bridgeStatus = ev.bridge_status || ev;
      renderRateSection();
    }
  };

  const onConfigChanged = (detail) => {
    if (suppressConfigRender) return;
    const path = detail?.path ?? '';
    if (
      !path ||
      path === 'config' ||
      path.startsWith('config.mode') ||
      path.startsWith('config.idle') ||
      path.startsWith('config.brightness')
    ) {
      render();
    }
  };

  store.on('conn:status', onConn);
  store.on('device:event', onDeviceEvent);
  store.on('config:changed', onConfigChanged);
  unsubscribers = [
    () => store.off('conn:status', onConn),
    () => store.off('device:event', onDeviceEvent),
    () => store.off('config:changed', onConfigChanged),
  ];

  render();
}

export function unmount() {
  for (const off of unsubscribers) {
    try {
      off();
    } catch {}
  }
  unsubscribers = [];
  if (containerEl) {
    containerEl.innerHTML = '';
    containerEl = null;
  }
}
