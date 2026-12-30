/**
 * Wireless HE Studio — Uygulama kabuğu:
 * Kenar menü, dinamik sayfa yönlendirme, Seri/BLE bağlantı düğmeleri,
 * conn:status durum çubuğu, tema yönetimi ve yedekleme/ayarlar penceresi.
 */

import { store } from './state.js';
import {
  DESKTOP_APP_URL,
  getDesktopFeatureInfo,
  hasWebBluetooth,
  hasWebSerial,
  notifyDesktopOnly,
} from './desktop_notice.js';
import {
  MAX_BACKUP_BYTES,
  START_PAGE_NAMES,
  STUDIO_PAGES,
  buildBackupPayload,
  configOK,
  inspectStudioConfig,
  normalizeConfig,
  parseBackupJSON,
  triggerJSONDownload,
} from './config.js';

const PAGE_MODULES = Object.freeze({
  'Canlı test': './page_canli.js',
  'Katmanlar': './page_katmanlar.js',
  'Oyun profili': './page_oyun.js',
  'Hall ayarları': './page_hall.js',
  'Aydınlatma': './page_aydinlatma.js',
  'Güç ve pil': './page_guc.js',
  'Gelişmiş': './page_gelismis.js',
  'Özellikler': './page_ozellikler.js',
});

const ICON_PATHS = Object.freeze({
  waveform: '<path d="M2 12h3l2.5-6 3 12 2.5-9 2 5 1.5-2H22"/>',
  grid: '<rect x="3" y="3" width="7" height="7" rx="1.5"/><rect x="14" y="3" width="7" height="7" rx="1.5"/><rect x="3" y="14" width="7" height="7" rx="1.5"/><rect x="14" y="14" width="7" height="7" rx="1.5"/>',
  gamepad: '<rect x="2" y="6" width="20" height="12" rx="6"/><path d="M7 10v4M5 12h4"/><circle cx="15.5" cy="11" r="1"/><circle cx="17.5" cy="13" r="1"/>',
  switch: '<rect x="3" y="5" width="18" height="6" rx="3"/><circle cx="8" cy="8" r="1.5"/><rect x="3" y="13" width="18" height="6" rx="3"/><circle cx="16" cy="16" r="1.5"/>',
  sparkles: '<path d="m12 3 1.9 5.1L19 10l-5.1 1.9L12 17l-1.9-5.1L5 10l5.1-1.9Z"/><path d="M19 3v3M20.5 4.5h-3"/>',
  battery: '<rect x="2" y="7" width="18" height="10" rx="2"/><path d="M22 10v4"/><rect x="5" y="10" width="9" height="4" rx="1" fill="currentColor" stroke="none"/>',
  sliders: '<path d="M4 6h16M4 12h16M4 18h16"/><circle cx="8" cy="6" r="2"/><circle cx="16" cy="12" r="2"/><circle cx="10" cy="18" r="2"/>',
  cube: '<path d="m12 2 8 4.5v11L12 22l-8-4.5v-11Z"/><path d="M12 22V11m0 0 8-4.5M12 11 4 6.5"/>',
});

let activeModule = null;
let navigationToken = 0;
let deviceModulePromise = null;
let resolvedDevice = null;

const dom = {};

function cacheDom() {
  dom.navList = document.getElementById('nav-list');
  dom.sidebarToggle = document.getElementById('sidebar-toggle');
  dom.sidebarCollapsible = document.getElementById('sidebar-collapsible');
  dom.connPanel = document.querySelector('.conn-panel');
  dom.connBadge = document.getElementById('conn-badge');
  dom.connDetail = document.getElementById('conn-detail');
  dom.connNote = document.getElementById('conn-note');
  dom.btnConnectSerial = document.getElementById('btn-connect-serial');
  dom.btnConnectBle = document.getElementById('btn-connect-ble');
  dom.btnConnectHid = document.getElementById('btn-connect-hid');
  dom.btnDisconnect = document.getElementById('btn-disconnect');
  dom.btnOpenSettings = document.getElementById('btn-open-settings');
  dom.btnExportBackup = document.getElementById('btn-export-backup');
  dom.btnImportBackup = document.getElementById('btn-import-backup');
  dom.pageTitle = document.getElementById('page-title');
  dom.pageSubtitle = document.getElementById('page-subtitle');
  dom.modePill = document.getElementById('mode-pill');
  dom.modePillText = document.getElementById('mode-pill-text');
  dom.btnWriteHid = document.getElementById('btn-write-hid');
  dom.writeStatusText = document.getElementById('write-status-text');
  dom.appError = document.getElementById('app-error');
  dom.liveRegion = document.getElementById('app-live-region');
  dom.mainContent = document.getElementById('main-content');
  dom.backupFileInput = document.getElementById('backup-file-input');

  dom.settingsDialog = document.getElementById('settings-dialog');
  dom.btnCloseSettings = document.getElementById('btn-close-settings');
  dom.prefAppearance = document.getElementById('pref-appearance');
  dom.prefStartPage = document.getElementById('pref-start-page');
  dom.bleSlot1 = document.getElementById('ble-slot-1');
  dom.bleSlot2 = document.getElementById('ble-slot-2');
  dom.bleSlot3 = document.getElementById('ble-slot-3');
  dom.dlgReadProfileV2 = document.getElementById('dlg-read-profile-v2');
  dom.dlgExportBackup = document.getElementById('dlg-export-backup');
  dom.dlgImportBackup = document.getElementById('dlg-import-backup');
  dom.dlgExportConfig = document.getElementById('dlg-export-config');
  dom.dlgValidateConfig = document.getElementById('dlg-validate-config');
  dom.dlgResetConfig = document.getElementById('dlg-reset-config');
  dom.validationOutput = document.getElementById('validation-output');
  dom.envSerialSupport = document.getElementById('env-serial-support');
  dom.envBleSupport = document.getElementById('env-ble-support');
  dom.envHidSupport = document.getElementById('env-hid-support');

  dom.confirmDialog = document.getElementById('confirm-dialog');
  dom.confirmTitle = document.getElementById('confirm-title');
  dom.confirmMessage = document.getElementById('confirm-message');
  dom.confirmCancel = document.getElementById('confirm-cancel');
  dom.confirmOk = document.getElementById('confirm-ok');

  dom.dlgFirmwareUpdate = document.getElementById('dlg-firmware-update');
  dom.dlgDesktopOutput = document.getElementById('dlg-desktop-output');
  dom.iapFirmwareInput = document.getElementById('iap-firmware-input');
  dom.iapProgressText = document.getElementById('iap-progress-text');

  dom.desktopOnlyDialog = document.getElementById('desktop-only-dialog');
  dom.desktopOnlyTitle = document.getElementById('desktop-only-title');
  dom.desktopOnlyFeature = document.getElementById('desktop-only-feature');
  dom.desktopOnlyDesc = document.getElementById('desktop-only-desc');
  dom.desktopOnlyDetail = document.getElementById('desktop-only-detail');
  dom.desktopOnlyLink = document.getElementById('desktop-only-link');
  dom.desktopOnlyUrlText = document.getElementById('desktop-only-url-text');
  dom.desktopOnlyCloseTop = document.getElementById('desktop-only-close-top');
  dom.desktopOnlyCancel = document.getElementById('desktop-only-cancel');
}

function showError(msg) {
  if (!dom.appError) return;
  if (!msg) {
    dom.appError.hidden = true;
    dom.appError.textContent = '';
    return;
  }
  dom.appError.textContent = msg;
  dom.appError.hidden = false;
}

function announce(msg) {
  if (!dom.liveRegion || !msg) return;
  dom.liveRegion.textContent = '';
  requestAnimationFrame(() => {
    dom.liveRegion.textContent = msg;
  });
}

function applyAppearance(appearance) {
  const meta = document.querySelector('meta[name="color-scheme"]');
  if (!meta) return;
  meta.content = appearance === 'dark' ? 'dark' : appearance === 'light' ? 'light' : 'light dark';
}

function isUsingBLE() {
  const conn = store.get('conn');
  return Boolean(conn?.connected && conn?.kind === 'ble');
}

function renderNav() {
  const activePage = store.get('page');
  const bleMode = isUsingBLE();
  const frag = document.createDocumentFragment();

  for (const page of STUDIO_PAGES) {
    const li = document.createElement('li');
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.className = 'nav-item';
    btn.dataset.page = page.id;

    const isCurrent = page.id === activePage;
    if (isCurrent) {
      btn.setAttribute('aria-current', 'page');
    }

    const bleDisabled = page.id === 'Oyun profili' && bleMode;
    if (bleDisabled) {
      btn.classList.add('is-ble-disabled');
      btn.title = 'Oyun profili BLE bağlantısında desteklenmiyor.';
    }

    const iconSvg = ICON_PATHS[page.icon] || ICON_PATHS.cube;
    btn.innerHTML = `
      <svg class="nav-icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
        ${iconSvg}
      </svg>
      <span>${page.id}</span>
    `;
    btn.addEventListener('click', () => navigate(page.id));
    li.appendChild(btn);
    frag.appendChild(li);
  }

  dom.navList.replaceChildren(frag);
}

function renderUnavailableBLEView(container, featureName) {
  const card = document.createElement('section');
  card.className = 'glass-card placeholder-card';
  card.innerHTML = `
    <div class="placeholder-icon" aria-hidden="true">
      <svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
        <path d="m7 7 10 10-5 4V3l5 4L7 17"/>
      </svg>
    </div>
    <h2>${featureName}</h2>
    <p>Bu özellik BLE bağlantısında kullanılamıyor. ESP-NOW / S3 bağlantısına geç.</p>
  `;
  container.replaceChildren(card);
}

function renderPlaceholderView(container, pageName, modulePath, error) {
  const card = document.createElement('section');
  card.className = 'glass-card placeholder-card';

  const icon = document.createElement('div');
  icon.className = 'placeholder-icon';
  icon.setAttribute('aria-hidden', 'true');
  icon.innerHTML = `
    <svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
      <circle cx="12" cy="12" r="9"/>
      <path d="M12 8v4M12 16h.01"/>
    </svg>
  `;

  const heading = document.createElement('h2');
  heading.textContent = pageName;

  const desc = document.createElement('p');
  desc.textContent = `Bu sayfa modülü (${modulePath}) henüz yüklenmedi veya hazırlanıyor. Sayfa hazır olduğunda otomatik olarak açılacaktır.`;

  card.append(icon, heading, desc);
  if (error?.message) {
    const meta = document.createElement('p');
    meta.className = 'placeholder-meta';
    meta.textContent = `Ayrıntı: ${error.message}`;
    card.appendChild(meta);
  }
  container.replaceChildren(card);
}

async function mountCurrentPage() {
  const pageName = store.get('page');
  const pageMeta = STUDIO_PAGES.find((p) => p.id === pageName) || STUDIO_PAGES[0];
  const token = ++navigationToken;

  dom.pageTitle.textContent = pageMeta.id;
  dom.pageSubtitle.textContent = pageMeta.subtitle;
  document.title = `${pageMeta.id} — Wireless HE Studio`;

  renderNav();

  if (activeModule && typeof activeModule.unmount === 'function') {
    try {
      activeModule.unmount();
    } catch (err) {
      console.error('[app] Sayfa unmount hatası:', err);
    }
  }
  activeModule = null;
  dom.mainContent.replaceChildren();

  if (pageMeta.id === 'Oyun profili' && isUsingBLE()) {
    renderUnavailableBLEView(dom.mainContent, 'Oyun profili');
    return;
  }

  const modulePath = PAGE_MODULES[pageMeta.id];
  if (!modulePath) {
    renderPlaceholderView(dom.mainContent, pageMeta.id, '(tanımsız modül)');
    return;
  }

  try {
    const mod = await import(modulePath);
    if (token !== navigationToken) return;
    if (typeof mod.mount !== 'function') {
      renderPlaceholderView(dom.mainContent, pageMeta.id, modulePath, new Error('mount(el) dışa aktarılmamış'));
      return;
    }
    activeModule = mod;
    mod.mount(dom.mainContent);
  } catch (err) {
    if (token !== navigationToken) return;
    renderPlaceholderView(dom.mainContent, pageMeta.id, modulePath, err);
  }
}

export function navigate(pageName) {
  const valid = STUDIO_PAGES.some((p) => p.id === pageName);
  const target = valid ? pageName : 'Canlı test';
  const changed = store.get('page') !== target;
  if (changed) {
    store.set('page', target);
  } else {
    mountCurrentPage();
  }
  if (window.matchMedia('(max-width: 900px)').matches && dom.sidebarCollapsible) {
    dom.sidebarCollapsible.hidden = true;
    dom.sidebarToggle.setAttribute('aria-expanded', 'false');
  }
}

function updateConnectionUI(status) {
  const conn = status || { kind: null, connected: false, info: '' };
  const connected = Boolean(conn.connected);
  const kind = connected ? conn.kind : null;

  dom.connPanel.dataset.connected = connected ? 'true' : 'false';
  dom.btnDisconnect.hidden = !connected;

  if (connected && kind === 'serial') {
    dom.connBadge.textContent = 'CİHAZ GÖRÜLÜYOR';
    dom.connDetail.textContent = 'USB · sensör verisi geliyor';
    dom.connNote.textContent = conn.info || 'Web Serial bağlantısı aktif';
    dom.modePill.dataset.state = 'serial';
    dom.modePillText.textContent = 'USB Seri · Canlı veri';
    dom.btnWriteHid.disabled = false;
    dom.btnWriteHid.title = 'Seçili layer’ın klavye ve medya görevlerini S3’e kaydet.';
    dom.writeStatusText.dataset.state = '';
    dom.writeStatusText.textContent = 'Seçili layer’ın klavye ve medya görevlerini S3’e kaydet';
  } else if (connected && kind === 'hid') {
    dom.connBadge.textContent = 'CİHAZ GÖRÜLÜYOR';
    dom.connDetail.textContent = 'USB v2 (HID) · canlı veri ve ayarlar';
    dom.connNote.textContent = conn.info || 'WebHID v2 bağlantısı aktif';
    dom.modePill.dataset.state = 'serial';
    dom.modePillText.textContent = 'USB v2 (HID) · Canlı veri';
    dom.btnWriteHid.disabled = false;
    dom.btnWriteHid.title = 'Katman ve Hall profilini USB v2 (HID) cihazına kaydet.';
    dom.writeStatusText.dataset.state = '';
    dom.writeStatusText.textContent = 'Katman ve Hall profilini cihaza kaydet (v2)';
  } else if (connected && kind === 'ble') {
    dom.connBadge.textContent = 'CİHAZ GÖRÜLÜYOR';
    dom.connDetail.textContent = 'BLE · ayar bağlantısı hazır';
    dom.connNote.textContent = 'BLE üzerinden sensör verisi henüz desteklenmiyor';
    dom.modePill.dataset.state = 'ble';
    dom.modePillText.textContent = 'BLE · Ayar bağlantısı';
    dom.btnWriteHid.disabled = false;
    dom.btnWriteHid.title = 'Seçili layer’ın klavye ve medya görevlerini C6’ya kaydet.';
    dom.writeStatusText.dataset.state = '';
    dom.writeStatusText.textContent = 'Seçili layer’ın klavye ve medya görevlerini C6’ya kaydet';
  } else {
    dom.connBadge.textContent = 'CİHAZ BAĞLI DEĞİL';
    dom.connDetail.textContent = conn.info || 'Cihaz bağlantısı bekleniyor';
    dom.connNote.textContent = 'Bağlı değilken arayüz yerel taslak ve demo modunda çalışır.';
    dom.modePill.dataset.state = 'disconnected';
    dom.modePillText.textContent = 'Bağlı değil · Taslak/Demo';
    dom.btnWriteHid.disabled = true;
    dom.btnWriteHid.title = 'Cihaz bağlı değilken yazılamaz.';
    dom.writeStatusText.dataset.state = '';
    dom.writeStatusText.textContent = 'Seçili layer’ın klavye ve medya görevlerini kaydet';
  }

  renderNav();
  if (store.get('page') === 'Oyun profili') {
    mountCurrentPage();
  }
}

async function getDevice() {
  if (resolvedDevice) return resolvedDevice;
  if (!deviceModulePromise) {
    deviceModulePromise = import('./device.js')
      .then((mod) => {
        resolvedDevice = mod.device || mod.default || mod;
        return resolvedDevice;
      })
      .catch((err) => {
        deviceModulePromise = null;
        throw err;
      });
  }
  return deviceModulePromise;
}

async function handleConnect(kind) {
  showError('');
  if (kind === 'serial' && !hasWebSerial()) {
    notifyDesktopOnly('web-serial');
    return;
  }
  if (kind === 'ble' && !hasWebBluetooth()) {
    notifyDesktopOnly('web-ble');
    return;
  }

  if (kind === 'hid') {
    if (typeof navigator === 'undefined' || !('hid' in navigator)) {
      showError('Bu tarayıcı veya bağlam WebHID API’yi desteklemiyor. USB v2 (HID) bağlantısı için güvenli bağlamda (http://localhost veya https://) Chrome veya Edge kullan.');
      return;
    }
  }

  try {
    const dev = await getDevice();
    if (kind === 'serial') {
      if (typeof dev.connectSerial === 'function') {
        await dev.connectSerial();
      } else if (typeof dev.connect === 'function') {
        await dev.connect('serial');
      } else {
        throw new Error('device.js içinde connectSerial() veya connect("serial") tanımlı değil.');
      }
    } else if (kind === 'ble') {
      if (typeof dev.connectBLE === 'function') {
        await dev.connectBLE();
      } else if (typeof dev.connect === 'function') {
        await dev.connect('ble');
      } else {
        throw new Error('device.js içinde connectBLE() veya connect("ble") tanımlı değil.');
      }
    } else if (kind === 'hid') {
      if (typeof dev.connectHid === 'function') {
        await dev.connectHid();
      } else if (typeof dev.connect === 'function') {
        await dev.connect('hid');
      } else {
        throw new Error('WebHID v2 sürücüsü (device.connectHid) henüz yüklenmedi.');
      }
    }
  } catch (err) {
    if (err?.name === 'NotFoundError') {
      // Kullanıcı tarayıcı port/cihaz seçicisini iptal etti.
      return;
    }
    showError(`Bağlantı başlatılamadı: ${err?.message || err}`);
  }
}

async function handleDisconnect() {
  showError('');
  try {
    const dev = await getDevice();
    if (typeof dev.disconnect === 'function') {
      await dev.disconnect();
    }
  } catch (err) {
    showError(`Bağlantı kesilirken hata oluştu: ${err?.message || err}`);
  }
}

async function handleWriteHID() {
  showError('');
  const conn = store.get('conn');
  if (!conn?.connected) {
    dom.writeStatusText.dataset.state = 'error';
    dom.writeStatusText.textContent = 'Cihaz bağlı değil.';
    return;
  }
  const layerIndex = store.get('layer') ?? 0;
  const config = store.get('config');

  dom.btnWriteHid.disabled = true;
  dom.writeStatusText.dataset.state = '';
  dom.writeStatusText.textContent = conn.kind === 'ble'
    ? 'BLE · yazılıyor…'
    : conn.kind === 'hid'
      ? 'USB v2 (HID) · yazılıyor…'
      : 'S3’e yazılıyor…';

  try {
    const dev = await getDevice();
    let ok = false;
    if (conn.kind === 'hid' && typeof dev.writeHidProfile === 'function') {
      ok = await dev.writeHidProfile({ config });
    } else if (typeof dev.writeLayer === 'function') {
      ok = await dev.writeLayer(layerIndex, { config });
    } else if (typeof dev.send === 'function') {
      ok = dev.send('hid_write', { layer: layerIndex, config });
    }
    if (ok === false) {
      dom.writeStatusText.dataset.state = 'error';
      if (!dom.writeStatusText.textContent || dom.writeStatusText.textContent.includes('yazılıyor')) {
        dom.writeStatusText.textContent = 'Yazma başlatılamadı; cihaz bağlantısını kontrol et.';
      }
    } else if (ok === true) {
      dom.writeStatusText.dataset.state = '';
      dom.writeStatusText.textContent = conn.kind === 'ble'
        ? 'BLE · C6’ya kaydedildi'
        : conn.kind === 'hid'
          ? 'USB v2 (HID) · cihaza kaydedildi'
          : 'S3’e kaydedildi';
    }
  } catch (err) {
    dom.writeStatusText.dataset.state = 'error';
    dom.writeStatusText.textContent = err?.message || 'Yazma başarısız.';
  } finally {
    dom.btnWriteHid.disabled = !store.get('conn')?.connected;
  }
}

let supportsDisplayTransition;

function canTransitionDisplay() {
  if (supportsDisplayTransition !== undefined) return supportsDisplayTransition;
  if (!window.CSS?.supports?.('transition-behavior', 'allow-discrete') || !document.body) {
    return false;
  }
  const probe = document.createElement('div');
  probe.style.cssText = 'transition: display 1s allow-discrete !important; display: block;';
  document.body.appendChild(probe);
  getComputedStyle(probe).display;
  probe.style.display = 'none';
  supportsDisplayTransition = getComputedStyle(probe).display === 'block';
  probe.remove();
  return supportsDisplayTransition;
}

function supportsTopLayerExit() {
  return Boolean(window.CSS?.supports?.('overlay', 'auto') && canTransitionDisplay());
}

async function closeTopLayer(dialog) {
  if (!dialog || !dialog.open) return;
  if (!supportsTopLayerExit()) {
    if (dialog.hasAttribute('data-closing')) return;
    dialog.setAttribute('data-closing', '');
    const animations = typeof dialog.getAnimations === 'function'
      ? dialog.getAnimations({ subtree: true })
      : [];
    if (animations.length > 0) {
      await Promise.race([
        Promise.allSettled(animations.map((a) => a.finished)),
        new Promise((r) => setTimeout(r, 2000)),
      ]);
    }
    if (!dialog.hasAttribute('data-closing')) return;
    dialog.removeAttribute('data-closing');
  }
  if (dialog.open) dialog.close();
}

function setupDialogLightDismiss(dialog) {
  if (!dialog || 'closedBy' in HTMLDialogElement.prototype) return;
  const outside = (e) => {
    const r = dialog.getBoundingClientRect();
    return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
  };
  let pressedOutside = false;
  dialog.addEventListener('pointerdown', (e) => {
    pressedOutside = outside(e);
  });
  dialog.addEventListener('pointerup', (e) => {
    if (pressedOutside && outside(e)) {
      closeTopLayer(dialog);
    }
    pressedOutside = false;
  });
}

function openDesktopOnlyDialog(payload) {
  const dialog = dom.desktopOnlyDialog;
  if (!dialog) return;
  const info = payload && typeof payload === 'object' && payload.reason
    ? { ...payload, url: payload.url || DESKTOP_APP_URL }
    : getDesktopFeatureInfo(payload?.key);

  if (dom.desktopOnlyTitle) dom.desktopOnlyTitle.textContent = info.title;
  if (dom.desktopOnlyFeature) dom.desktopOnlyFeature.textContent = info.featureLabel;
  if (dom.desktopOnlyDesc) dom.desktopOnlyDesc.textContent = info.reason;
  if (dom.desktopOnlyDetail) {
    dom.desktopOnlyDetail.textContent = info.detail || '';
    dom.desktopOnlyDetail.hidden = !info.detail;
  }
  if (dom.desktopOnlyLink) dom.desktopOnlyLink.href = info.url;
  if (dom.desktopOnlyUrlText) dom.desktopOnlyUrlText.textContent = info.url;

  if (dom.settingsDialog?.open) {
    dom.settingsDialog.close();
  }
  dialog.removeAttribute('data-closing');
  if (!dialog.open) {
    dialog.showModal();
  }
}

function askConfirm({ title, message, okLabel = 'Onayla' }) {
  return new Promise((resolve) => {
    dom.confirmTitle.textContent = title;
    dom.confirmMessage.textContent = message;
    dom.confirmOk.textContent = okLabel;

    const cleanup = (result) => {
      dom.confirmOk.removeEventListener('click', onOk);
      dom.confirmCancel.removeEventListener('click', onCancel);
      dom.confirmDialog.removeEventListener('cancel', onCancel);
      if (dom.confirmDialog.open) dom.confirmDialog.close();
      resolve(result);
    };
    const onOk = () => cleanup(true);
    const onCancel = () => cleanup(false);

    dom.confirmOk.addEventListener('click', onOk);
    dom.confirmCancel.addEventListener('click', onCancel);
    dom.confirmDialog.addEventListener('cancel', onCancel);
    dom.confirmDialog.showModal();
  });
}

function syncSettingsDialog() {
  const prefs = store.get('preferences') || {};
  const slots = store.get('bleSlots') || ['Cihaz 1', 'Cihaz 2', 'Cihaz 3'];
  dom.prefAppearance.value = prefs['studio-appearance'] || 'system';
  dom.prefStartPage.value = prefs['studio-start-page'] || 'Canlı test';
  dom.bleSlot1.value = slots[0] || 'Cihaz 1';
  dom.bleSlot2.value = slots[1] || 'Cihaz 2';
  dom.bleSlot3.value = slots[2] || 'Cihaz 3';
  dom.envSerialSupport.textContent = 'serial' in navigator ? 'Destekleniyor' : 'Desteklenmiyor (Chrome/Edge + localhost gerekir)';
  dom.envBleSupport.textContent = 'bluetooth' in navigator ? 'Destekleniyor' : 'Desteklenmiyor (Chrome/Edge + localhost gerekir)';
  if (dom.envHidSupport) {
    dom.envHidSupport.textContent = 'hid' in navigator ? 'Destekleniyor' : 'Desteklenmiyor (Chrome/Edge + localhost gerekir)';
  }
  dom.validationOutput.hidden = true;
  dom.validationOutput.textContent = '';
}

function setIapProgress(text, isError = false) {
  if (!dom.iapProgressText) return;
  if (!text) {
    dom.iapProgressText.hidden = true;
    dom.iapProgressText.textContent = '';
    dom.iapProgressText.style.color = '';
    return;
  }
  dom.iapProgressText.hidden = false;
  dom.iapProgressText.textContent = text;
  dom.iapProgressText.style.color = isError ? 'var(--danger, #ff948d)' : '';
}

function formatV2UsageLabel(usage, modifiers = 0) {
  const mediaNames = {
    0xf0: 'Oynat / Duraklat',
    0xf1: 'Önceki parça',
    0xf2: 'Sonraki parça',
    0xf3: 'Ses artır',
    0xf4: 'Ses azalt',
    0xf5: 'Sesi kapat / aç',
    0xf6: 'Ekran parlaklığını artır',
    0xf7: 'Ekran parlaklığını azalt',
    0xf8: 'Oynatmayı durdur',
    0xf9: 'İleri sar',
    0xfa: 'Geri sar',
  };
  if (mediaNames[usage]) return mediaNames[usage];
  const modTokens = [];
  if (modifiers & 1) modTokens.push('Ctrl');
  if (modifiers & 2) modTokens.push('Shift');
  if (modifiers & 4) modTokens.push('Option');
  if (modifiers & 8) modTokens.push('Cmd');
  let keyName = `HID ${usage}`;
  if (usage >= 4 && usage <= 29) keyName = String.fromCharCode(65 + usage - 4);
  else if (usage >= 30 && usage <= 38) keyName = String(usage - 29);
  else if (usage === 39) keyName = '0';
  else if (usage >= 58 && usage <= 69) keyName = `F${usage - 57}`;
  else if (usage === 40) keyName = 'Enter';
  else if (usage === 41) keyName = 'Esc';
  else if (usage === 43) keyName = 'Tab';
  else if (usage === 44) keyName = 'Space';
  return modTokens.length ? `Cihaz · ${modTokens.join(' ')} ${keyName}` : `Cihaz · ${keyName}`;
}

function applyDecodedProfileToConfig(baseConfig, decoded) {
  const next = normalizeConfig(baseConfig);
  if (decoded?.config && configOK(decoded.config)) {
    return normalizeConfig(decoded.config);
  }
  if (configOK(decoded)) {
    return normalizeConfig(decoded);
  }
  if (!decoded || typeof decoded !== 'object' || !Array.isArray(decoded.layers) || decoded.layers.length !== 4) {
    return null;
  }
  for (let i = 0; i < 4; i += 1) {
    const srcLayer = decoded.layers[i];
    if (!srcLayer || typeof srcLayer !== 'object') return null;
    if (Array.isArray(srcLayer.keys) && srcLayer.keys.length === 12) {
      if (srcLayer.keys.every((k) => typeof k === 'string')) {
        next.layers[i].keys = [...srcLayer.keys];
        if (Array.isArray(srcLayer.keyBehaviors) && srcLayer.keyBehaviors.length === 12) {
          next.layers[i].keyBehaviors = structuredClone(srcLayer.keyBehaviors);
        }
      } else {
        for (let k = 0; k < 12; k += 1) {
          const entry = srcLayer.keys[k];
          if (!entry || typeof entry !== 'object') return null;
          if (!entry.configured || !entry.usage) {
            next.layers[i].keys[k] = '';
            next.layers[i].keyBehaviors[k] = {
              ...(next.layers[i].keyBehaviors[k] || {}),
              mode: 'normal',
              secondAction: '',
              secondPoint: 75,
              primaryKey: null,
              secondaryKey: null,
            };
            continue;
          }
          const label = formatV2UsageLabel(entry.usage, entry.modifiers ?? 0);
          next.layers[i].keys[k] = label;
          const beh = {
            ...(next.layers[i].keyBehaviors[k] || {}),
            mode: entry.usage2 ? 'twoStage' : 'normal',
            secondAction: '',
            secondPoint: Math.max(1, Math.min(100, Number(entry.point2) || 75)),
            primaryKey: { keyCode: entry.usage, modifiers: entry.modifiers ?? 0, label },
            secondaryKey: null,
          };
          if (entry.usage2) {
            const label2 = formatV2UsageLabel(entry.usage2, entry.modifiers2 ?? 0);
            beh.secondAction = label2;
            beh.secondaryKey = { keyCode: entry.usage2, modifiers: entry.modifiers2 ?? 0, label: label2 };
          }
          next.layers[i].keyBehaviors[k] = beh;
          if (Number.isInteger(entry.free) && entry.free >= 0 && entry.free <= 4095 &&
              Number.isInteger(entry.pressed) && entry.pressed >= 0 && entry.pressed <= 4095) {
            next.calibration[k] = { free: entry.free, pressed: entry.pressed };
          }
          if (entry.configured) {
            next.hall[k] = {
              mode: entry.rapidTrigger ? 'Rapid Trigger' : 'Geleneksel',
              point: Math.max(0, Math.min(100, Number(entry.point) || 50)),
              hysteresis: Math.max(0, Math.min(100, Number(entry.hysteresis) || 5)),
              press: Math.max(0, Math.min(100, Number(entry.rtPress) || 5)),
              release: Math.max(0, Math.min(100, Number(entry.rtRelease) || 5)),
              min: Math.max(0, Math.min(100, Number(entry.rtMin) || 5)),
              max: Math.max(0, Math.min(100, Number(entry.rtMax) || 95)),
            };
          }
        }
      }
    }
    const socdSrc = srcLayer.socdSettings || srcLayer.socd;
    if (socdSrc && typeof socdSrc === 'object') {
      if (socdSrc.enabled && Number.isInteger(socdSrc.a) && Number.isInteger(socdSrc.b)) {
        next.layers[i].socdSettings = { ...next.layers[i].socdSettings, enabled: true, a: socdSrc.a, b: socdSrc.b };
      } else {
        next.layers[i].socdSettings = { ...next.layers[i].socdSettings, enabled: false };
      }
    }
  }
  if (Array.isArray(decoded.hall) && decoded.hall.length === 12) {
    next.hall = structuredClone(decoded.hall);
  }
  if (Array.isArray(decoded.calibration) && decoded.calibration.length === 12) {
    next.calibration = structuredClone(decoded.calibration);
  }
  return configOK(next) ? next : null;
}

async function handleReadProfileV2() {
  showError('');
  if (typeof navigator === 'undefined' || !('hid' in navigator)) {
    const msg = 'WebHID API desteklenmiyor; cihazdan profil okuma (v2) için Chrome/Edge gerekir.';
    dom.validationOutput.textContent = msg;
    dom.validationOutput.hidden = false;
    return;
  }
  try {
    const dev = await getDevice();
    if (typeof dev.readProfile !== 'function') {
      throw new Error('device.js içinde readProfile() tanımlı değil.');
    }
    dom.validationOutput.textContent = 'Cihazdan v2 profili okunuyor…';
    dom.validationOutput.hidden = false;
    const raw = await dev.readProfile();
    let decoded = raw;
    const rawBytes = raw instanceof Uint8Array ? raw : (raw?.bytes instanceof Uint8Array ? raw.bytes : null);
    if (rawBytes) {
      const proto = await import('./protocol.js');
      if (typeof proto.decodeV2HallProfile !== 'function') {
        throw new Error('protocol.js içinde decodeV2HallProfile() bulunamadı.');
      }
      decoded = proto.decodeV2HallProfile(rawBytes);
    }
    const merged = applyDecodedProfileToConfig(store.get('config'), decoded);
    if (!merged) {
      throw new Error('Cihazdan okunan profil doğrulanamadı.');
    }
    store.set('config', merged);
    mountCurrentPage();
    dom.validationOutput.textContent = 'Cihazdaki v2 profili okundu, doğrulandı ve uygulandı.';
    dom.validationOutput.hidden = false;
    announce('Cihazdan v2 profili okundu.');
  } catch (err) {
    const msg = `Profil okuma hatası: ${err?.message || err}`;
    dom.validationOutput.textContent = msg;
    dom.validationOutput.hidden = false;
  }
}

async function handleIapFileSelected(e) {
  const file = e.target.files?.[0];
  if (!file) return;
  showError('');
  if (typeof file.size === 'number' && file.size > 2_000_000) {
    setIapProgress('Firmware dosyası (.bin) beklenen boyuttan büyük.', true);
    return;
  }
  if (dom.dlgFirmwareUpdate) dom.dlgFirmwareUpdate.disabled = true;
  setIapProgress('IAP v2 modülü yükleniyor…');
  try {
    const [iapMod, arrayBuf] = await Promise.all([
      import('./iap_v2.js'),
      file.arrayBuffer(),
    ]);
    const ClientCtor = iapMod.IapV2Client || iapMod.default;
    if (typeof ClientCtor !== 'function') {
      throw new Error('iap_v2.js içinde IapV2Client sınıfı bulunamadı.');
    }
    const binBytes = new Uint8Array(arrayBuf);
    const client = new ClientCtor();
    if (!client.connected && !client.device && typeof client.connect === 'function') {
      setIapProgress('Bootloader cihazı (USB v2 IAP) seçiliyor…');
      await client.connect();
    }
    if (typeof client.flashFirmware !== 'function') {
      throw new Error('IapV2Client.flashFirmware() tanımlı değil.');
    }
    await client.flashFirmware(binBytes, {
      onProgress(info) {
        const pct = typeof info === 'number'
          ? info
          : (info && typeof info.percent === 'number'
            ? info.percent
            : (info && info.total > 0 ? Math.round((info.sent / info.total) * 100) : null));
        if (pct != null) {
          setIapProgress(`Firmware yazılıyor: %${Math.max(0, Math.min(100, Math.round(pct)))}`);
        }
      },
      onStatus(msg) {
        if (msg) {
          setIapProgress(typeof msg === 'string' ? msg : (msg.message || String(msg)));
        }
      },
    });
    setIapProgress('Firmware güncellemesi tamamlandı; cihaz yeniden başlatılıyor.');
    announce('Firmware güncellemesi tamamlandı.');
  } catch (err) {
    if (err?.name === 'NotFoundError') {
      setIapProgress('Bootloader cihazı seçimi iptal edildi.');
    } else {
      setIapProgress(`Firmware güncelleme hatası: ${err?.message || err}`, true);
    }
  } finally {
    if (dom.dlgFirmwareUpdate) dom.dlgFirmwareUpdate.disabled = false;
  }
}

function handleExportBackup() {
  const payload = store.exportBackup();
  triggerJSONDownload('wireless-he-yedek.json', payload);
  announce('Yedek dosyası indirildi: wireless-he-yedek.json');
}

function handleExportConfig() {
  const config = store.get('config');
  triggerJSONDownload('wireless-he-demo.json', config);
  announce('Taslak dosyası indirildi: wireless-he-demo.json');
}

function triggerImportBackup() {
  dom.backupFileInput.value = '';
  dom.backupFileInput.click();
}

async function handleBackupFileSelected(e) {
  const file = e.target.files?.[0];
  if (!file) return;
  showError('');
  try {
    if (typeof file.size === 'number' && file.size >= MAX_BACKUP_BYTES) {
      throw new Error('Yedek dosyası çok büyük.');
    }
    const text = await file.text();
    const backup = parseBackupJSON(text);
    const confirmed = await askConfirm({
      title: 'Yedek geri yüklensin mi?',
      message: 'Mevcut katmanlar, Hall ayarları, profiller ve oyun ayarları yedekteki değerlerle değiştirilecek.',
      okLabel: 'Geri yükle',
    });
    if (!confirmed) return;
    store.restoreBackup(backup);
    applyAppearance(store.get('preferences.studio-appearance'));
    syncSettingsDialog();
    mountCurrentPage();
    announce('Yedek geri yüklendi.');
  } catch (err) {
    showError(err?.message || 'Yedek geri yüklenemedi.');
  }
}

function handleValidateConfig() {
  try {
    const backup = buildBackupPayload({
      config: store.get('config'),
      profiles: store.get('profiles'),
      preferences: store.get('preferences'),
      customColors: store.get('customColors'),
    });
    const result = inspectStudioConfig(backup);
    dom.validationOutput.textContent = JSON.stringify(result, null, 2);
    dom.validationOutput.hidden = false;
  } catch (err) {
    dom.validationOutput.textContent = `Doğrulama hatası: ${err?.message || err}`;
    dom.validationOutput.hidden = false;
  }
}

function setupResponsiveSidebar() {
  const mq = window.matchMedia('(max-width: 900px)');
  const apply = () => {
    if (mq.matches) {
      dom.sidebarCollapsible.hidden = true;
      dom.sidebarToggle.setAttribute('aria-expanded', 'false');
    } else {
      dom.sidebarCollapsible.hidden = false;
      dom.sidebarToggle.setAttribute('aria-expanded', 'true');
    }
  };
  apply();
  mq.addEventListener('change', apply);

  dom.sidebarToggle.addEventListener('click', () => {
    const isHidden = dom.sidebarCollapsible.hidden;
    dom.sidebarCollapsible.hidden = !isHidden;
    dom.sidebarToggle.setAttribute('aria-expanded', String(isHidden));
  });
}

function setupEvents() {
  for (const name of START_PAGE_NAMES) {
    const opt = document.createElement('option');
    opt.value = name;
    opt.textContent = name;
    dom.prefStartPage.appendChild(opt);
  }

  dom.btnConnectSerial.addEventListener('click', () => handleConnect('serial'));
  dom.btnConnectBle.addEventListener('click', () => handleConnect('ble'));
  dom.btnConnectHid?.addEventListener('click', () => handleConnect('hid'));
  dom.btnDisconnect.addEventListener('click', handleDisconnect);
  dom.btnWriteHid.addEventListener('click', handleWriteHID);

  dom.btnExportBackup.addEventListener('click', handleExportBackup);
  dom.btnImportBackup.addEventListener('click', triggerImportBackup);
  dom.backupFileInput.addEventListener('change', handleBackupFileSelected);

  dom.btnOpenSettings.addEventListener('click', () => {
    syncSettingsDialog();
    dom.settingsDialog.showModal();
  });
  dom.btnCloseSettings.addEventListener('click', () => dom.settingsDialog.close());

  dom.dlgFirmwareUpdate?.addEventListener('click', () => {
    if (typeof navigator !== 'undefined' && 'hid' in navigator && dom.iapFirmwareInput) {
      dom.iapFirmwareInput.value = '';
      dom.iapFirmwareInput.click();
    } else {
      notifyDesktopOnly('firmware-update');
    }
  });
  dom.iapFirmwareInput?.addEventListener('change', handleIapFileSelected);
  dom.dlgReadProfileV2?.addEventListener('click', handleReadProfileV2);
  dom.dlgDesktopOutput?.addEventListener('click', () => notifyDesktopOnly('desktop-key-output'));

  if (dom.desktopOnlyDialog) {
    setupDialogLightDismiss(dom.desktopOnlyDialog);
    dom.desktopOnlyCloseTop?.addEventListener('click', () => closeTopLayer(dom.desktopOnlyDialog));
    dom.desktopOnlyCancel?.addEventListener('click', () => closeTopLayer(dom.desktopOnlyDialog));
    dom.desktopOnlyDialog.addEventListener('cancel', (e) => {
      if (!supportsTopLayerExit()) {
        e.preventDefault();
        closeTopLayer(dom.desktopOnlyDialog);
      }
    });
    dom.desktopOnlyDialog.addEventListener('close', () => {
      dom.desktopOnlyDialog.removeAttribute('data-closing');
      dom.desktopOnlyDialog.returnValue = '';
    });
  }

  store.on('app:desktop-only', openDesktopOnlyDialog);
  store.on('app:confirm', async (req) => {
    if (!req || typeof req.resolve !== 'function') return;
    if (!dom.confirmDialog || typeof dom.confirmDialog.showModal !== 'function') return;
    req.handled = true;
    const ok = await askConfirm({
      title: req.title || 'Onay',
      message: req.message || '',
      okLabel: req.okLabel || 'Onayla',
    });
    req.resolve(ok);
  });

  dom.prefAppearance.addEventListener('change', (e) => {
    const val = e.target.value;
    store.set('preferences.studio-appearance', val);
    applyAppearance(val);
  });

  dom.prefStartPage.addEventListener('change', (e) => {
    store.set('preferences.studio-start-page', e.target.value);
  });

  [dom.bleSlot1, dom.bleSlot2, dom.bleSlot3].forEach((input, idx) => {
    input.addEventListener('change', (e) => {
      const next = [...(store.get('bleSlots') || ['Cihaz 1', 'Cihaz 2', 'Cihaz 3'])];
      next[idx] = e.target.value.trim() || `Cihaz ${idx + 1}`;
      store.set('bleSlots', next);
    });
  });

  dom.dlgExportBackup.addEventListener('click', handleExportBackup);
  dom.dlgImportBackup.addEventListener('click', triggerImportBackup);
  dom.dlgExportConfig.addEventListener('click', handleExportConfig);
  dom.dlgValidateConfig.addEventListener('click', handleValidateConfig);
  dom.dlgResetConfig.addEventListener('click', async () => {
    const ok = await askConfirm({
      title: 'Varsayılana sıfırlansın mı?',
      message: 'Tüm katman, Hall, oyun ve aydınlatma taslakları varsayılan değerlere döndürülecek.',
      okLabel: 'Sıfırla',
    });
    if (!ok) return;
    store.resetConfig();
    mountCurrentPage();
    announce('Yapılandırma varsayılana döndürüldü.');
  });

  store.on('page:change', () => {
    mountCurrentPage();
  });

  store.on('conn:status', (status) => {
    updateConnectionUI(status);
  });

  store.on('device:event', (ev) => {
    if (!ev || typeof ev !== 'object') return;
    if (ev.type === 'hid_write' || ev.type === 'hid_write_status') {
      const payload = ev.status || ev;
      const { state, message } = payload;
      if (state === 'error') {
        dom.writeStatusText.dataset.state = 'error';
        dom.writeStatusText.textContent = message || 'Yazma başarısız';
      } else if (state === 'saved') {
        dom.writeStatusText.dataset.state = '';
        dom.writeStatusText.textContent = message || (isUsingBLE() ? 'BLE · C6’ya kaydedildi' : 'S3’e kaydedildi');
      } else if (state === 'writing') {
        dom.writeStatusText.dataset.state = '';
        dom.writeStatusText.textContent = `Yazılıyor… ${message || ''}`.trim();
      }
    }
    if (ev.type === 'layer' && Number.isInteger(ev.layer) && ev.layer >= 0 && ev.layer < 4) {
      if (store.get('layer') !== ev.layer) {
        store.set('layer', ev.layer);
      }
    }
    if ((ev.type === 'error' || ev.type === 'warning') && ev.message) {
      showError(ev.message);
    }
  });

  window.addEventListener('storage', (e) => {
    if (e.key === 'studio-appearance') {
      applyAppearance(e.newValue || 'system');
    }
  });

  // Klavye kısayolları: Alt+1..8 sayfalar
  window.addEventListener('keydown', (e) => {
    if (!e.altKey || e.ctrlKey || e.metaKey || e.shiftKey) return;
    const tag = e.target?.tagName;
    if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT') return;
    const num = Number(e.key);
    if (num >= 1 && num <= STUDIO_PAGES.length) {
      e.preventDefault();
      navigate(STUDIO_PAGES[num - 1].id);
    }
  });
}

function init() {
  cacheDom();
  applyAppearance(store.get('preferences.studio-appearance'));
  setupResponsiveSidebar();
  setupEvents();
  updateConnectionUI(store.get('conn'));
  mountCurrentPage();
  // device.js varsa erken yükleyip dinleyicilerini başlat
  getDevice().catch(() => {});
}

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', init);
} else {
  init();
}
