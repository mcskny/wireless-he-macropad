/**
 * Wireless HE Studio — Tarayıcı sınırına takılan özellikler için masaüstü uygulama uyarısı.
 * Yalnızca store olayı yayınlar; Node test ortamında DOM gerektirmez.
 */

import { store } from './state.js';

export const DESKTOP_APP_URL = 'https://whestudio.mlickn.com';
export const DESKTOP_APP_HOST = 'whestudio.mlickn.com';

const DEFAULT_TITLE = 'Bu özellik uygulamada çalışır';

export const DESKTOP_ONLY_FEATURES = Object.freeze({
  'web-serial': Object.freeze({
    featureLabel: 'USB Seri Bağlantı',
    title: DEFAULT_TITLE,
    reason: 'Kullandığın tarayıcı veya bağlam Web Serial API’yi desteklemiyor; USB üzerinden canlı sensör akışı ve kart yazımı kurulamaz.',
    detail: 'Masaüstü uygulaması USB seri portlarına tarayıcı kısıtı olmadan doğrudan bağlanır (veya masaüstü için Chrome/Edge kullanabilirsin).',
  }),
  'web-ble': Object.freeze({
    featureLabel: 'Bluetooth (BLE) Bağlantı',
    title: DEFAULT_TITLE,
    reason: 'Kullandığın tarayıcı Web Bluetooth API’yi desteklemiyor; kablosuz BLE ayar ve aydınlatma aktarımı başlatılamaz.',
    detail: 'Masaüstü uygulaması işletim sisteminin yerel Bluetooth GATT yığınını doğrudan kullanır.',
  }),
  'power-behavior': Object.freeze({
    featureLabel: 'Güç davranışı ve uyku süresi',
    title: DEFAULT_TITLE,
    reason: 'Güç modu (Dijital / Hibrit / Agresif) ve hareketsizlik süresi seçimleri web sürümünde yalnızca yerel taslak olarak saklanır, cihaza gönderilmez.',
    detail: 'Güç algoritmasını ve kalıcı uyku eşiklerini karta uygulamak için masaüstü uygulamasını yükle.',
  }),
  'macro-editor': Object.freeze({
    featureLabel: 'Makro çalıştırma ve yazma',
    title: DEFAULT_TITLE,
    reason: 'Web sürümündeki makro alanı yalnızca metin taslağıdır; tarayıcı üzerinden makro derlenip cihaza veya sisteme gönderilemez.',
    detail: 'Makro derleme, gecikme zamanlaması ve cihaza yazım desteği masaüstü uygulamasında çalışır.',
  }),
  'joystick-axes': Object.freeze({
    featureLabel: 'Genel joystick eksenleri',
    title: DEFAULT_TITLE,
    reason: 'Web sürümünde genel joystick eksen eşlemeleri yalnızca taslak olarak tutulur; sanal oyun kumandası çıkışı ve köprü aktarımı tarayıcıdan yapılamaz.',
    detail: 'Analog joystick eksenlerini masaüstü köprüsüne veya karta uygulamak için uygulamayı yükle.',
  }),
  'desktop-bridge': Object.freeze({
    featureLabel: 'Masaüstü oyun köprüsü (CrossOver / UDP)',
    title: DEFAULT_TITLE,
    reason: 'Analog sürüş/uçuş köprüsü yerel UDP soketi ve işletim sistemi köprüsü gerektirir; tarayıcı güvenlik sınırları nedeniyle web’den çalıştırılamaz.',
    detail: 'CrossOver/UDP köprüsünü ve canlı analog eksen yönlendirmesini kullanmak için masaüstü uygulamasını yükle.',
  }),
  'desktop-key-output': Object.freeze({
    featureLabel: 'Sistem geneli kısayollar ve menü çubuğu',
    title: DEFAULT_TITLE,
    reason: 'Aktif uygulamayı algılama, işletim sistemi düzeyinde tuş enjeksiyonu (CGEvent) ve arka plan menü çubuğu entegrasyonu tarayıcıdan yapılamaz.',
    detail: 'Sistem geneli kısayol tetikleme ve arka plan çalışma modu masaüstü uygulamasında yer alır.',
  }),
  'firmware-update': Object.freeze({
    featureLabel: 'Kalıcı firmware güncelleme',
    title: DEFAULT_TITLE,
    reason: 'Bootloader / ISP üzerinden kalıcı firmware yazma ve ilk programlama işlemi tarayıcıdan gerçekleştirilemez.',
    detail: 'Cihaz yazılımını güncellemek ve bootloader araçlarını kullanmak için masaüstü uygulamasını yükle.',
  }),
});

export function hasWebSerial(nav = globalThis.navigator) {
  return Boolean(nav && 'serial' in nav);
}

export function hasWebBluetooth(nav = globalThis.navigator) {
  return Boolean(nav && 'bluetooth' in nav);
}

export function getDesktopFeatureInfo(featureKey, overrides = {}) {
  const entry = DESKTOP_ONLY_FEATURES[featureKey] || {
    featureLabel: 'Masaüstü özelliği',
    title: DEFAULT_TITLE,
    reason: 'Bu işlem tarayıcı güvenlik sınırları nedeniyle web sürümünde çalışmaz; masaüstü uygulaması gerektirir.',
    detail: 'Tam donanım ve sistem entegrasyonu için masaüstü uygulamasını yükle.',
  };
  const cleanOverrides = overrides && typeof overrides === 'object' ? overrides : {};
  return {
    key: typeof featureKey === 'string' && featureKey ? featureKey : 'unknown',
    featureLabel: cleanOverrides.featureLabel || entry.featureLabel,
    title: cleanOverrides.title || entry.title || DEFAULT_TITLE,
    reason: cleanOverrides.reason || entry.reason,
    detail: cleanOverrides.detail || entry.detail,
    url: DESKTOP_APP_URL,
  };
}

export function notifyDesktopOnly(featureKey, overrides = {}) {
  const info = getDesktopFeatureInfo(featureKey, overrides);
  store.emit('app:desktop-only', info);
  return info;
}
