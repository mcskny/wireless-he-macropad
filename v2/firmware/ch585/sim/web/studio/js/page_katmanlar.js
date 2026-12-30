import { store } from './state.js';
import { device } from './device.js';

export const DEFAULT_CHANNEL_MAP = [1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11];
export const BLE_UNSUPPORTED_PRESET_IDS = [
  'Euro Truck Simulator 2',
  'Assetto Corsa',
  'Microsoft Flight Simulator',
  'Farming Simulator',
];

export const MEDIA_KEYS = {
  'Ses artır': 0,
  'Sesi artır': 0,
  'Ses azalt': 1,
  'Sesi azalt': 1,
  'Ekran parlaklığını artır': 2,
  'Ekran parlaklığını azalt': 3,
  'Sesi kapat': 7,
  'Sessize al': 7,
  'Sesi kapat / aç': 7,
  'Oynat / Duraklat': 16,
  'Önceki parça': 18,
  'Sonraki parça': 17,
};

export const MEDIA_HID_CODES = {
  'Oynat / Duraklat': 0xf0,
  'Önceki parça': 0xf1,
  'Sonraki parça': 0xf2,
  'Ses artır': 0xf3,
  'Sesi artır': 0xf3,
  'Ses azalt': 0xf4,
  'Sesi azalt': 0xf4,
  'Sesi kapat': 0xf5,
  'Sessize al': 0xf5,
  'Sesi kapat / aç': 0xf5,
  'Ekran parlaklığını artır': 0xf6,
  'Ekran parlaklığını azalt': 0xf7,
  'Oynatmayı durdur': 0xf8,
  'İleri sar': 0xf9,
  'Geri sar': 0xfa,
};

export const CUSTOM_PRESET_ACTIONS = {
  'OBS Studio': [
    'Sahne 1', 'Sahne 2', 'Sahne 3', 'Mikrofon aç/kapat',
    'Kamera aç/kapat', 'Masaüstü sesi', 'Yayın başlat', 'Yayın durdur',
    'Kayıt başlat/durdur', 'Geçiş', 'Stüdyo modu', 'İşaretleyici',
  ],
  Minecraft: ['Etkileşim'],
  FPS: ['Yetenek 1', 'Yetenek 2', 'Eğil', 'Zıpla', 'Koş', 'Yeniden doldur', 'Etkileşim', 'Harita'],
  'Euro Truck Simulator 2': ['Korna', 'Kamera', 'Sol sinyal', 'Dörtlü', 'Sağ sinyal', 'Far', 'Park freni', 'Silecek'],
  'Assetto Corsa': ['Debriyaj', 'El freni', 'Kamera', 'ABS', 'Çekiş kontrolü', 'Yeniden başlat'],
  'Fusion 360': ['Çizim', 'Döndürerek oluştur', 'Birleştir', 'Görünümü sıfırla'],
  Discord: ['Bas-konuş', 'Bildirimler', 'Kamera aç/kapat', 'Ekran paylaşımı', 'Görüşmeden ayrıl'],
  'DaVinci Resolve': ['Yakınlaştır −', 'Yakınlaştır +'],
  'Microsoft Flight Simulator': [
    'İniş takımı', 'Kamera', 'Fren', 'Kanatçık azalt',
    'Kanatçık artır', 'Motor gücü −', 'Motor gücü +', 'Pilot görünümü',
  ],
  'Farming Simulator': ['Araç değiştir', 'Kamera', 'Alet kaldır', 'Alet aç/kapat', 'Alet indir', 'Motor', 'Araç seç', 'Harita'],
};

export const STANDARD_SHORTCUTS = {
  'Geri al': [29, 8],
  Kaydet: [22, 8],
  Spotlight: [44, 8],
  'Ekranı kilitle': [20, 9],
  'Mission Control': [82, 1],
  'Uygulama pencerelerini göster': [81, 1],
  'Tüm ekranın görüntüsü': [32, 10],
  'Seçili alanın görüntüsü': [33, 10],
  'Yeni sekme aç': [23, 8],
  'Sekmeyi kapat': [26, 8],
  'Sayfayı yenile': [21, 8],
  'Geri git': [47, 8],
  'İleri git': [48, 8],
  'Önceki sekme': [43, 3],
  'Sonraki sekme': [43, 1],
};

export const PRESET_KEY_SHORTCUTS = {
  Minecraft: {
    Envanter: [8, 0], Zıpla: [44, 0], Eğil: [225, 0], Koş: [224, 0],
    'Eşya 1': [30, 0], 'Eşya 2': [31, 0], 'Eşya 3': [32, 0],
  },
  'Assetto Corsa': {
    'Vites küçült': [224, 0], 'Vites büyüt': [44, 0],
  },
  Photoshop: {
    'Katman ekle': [17, 10],
  },
  'Fusion 360': {
    Ekstrüzyon: [8, 0], Taşı: [16, 0], Ölç: [12, 0],
    Dikdörtgen: [21, 0], Çember: [6, 0], Çizgi: [15, 0],
  },
  'DaVinci Resolve': {
    'Oynat / Duraklat': [44, 0], 'İleri al': [15, 0], Kes: [5, 0], Böl: [49, 8],
    'Seçim aracı': [4, 0], 'Önceki işaret': [82, 2], 'İşaret ekle': [16, 0], 'Sonraki işaret': [81, 2],
  },
  Spotify: {
    Karıştır: [22, 4], Tekrar: [21, 4], Beğen: [5, 6],
    'Çalma listesi': [30, 6], Arama: [14, 8], Kitaplık: [39, 6],
  },
  Discord: {
    'Mikrofon aç/kapat': [16, 10], 'Kulaklık aç/kapat': [7, 10],
    'Önceki kanal': [82, 4], 'Sonraki kanal': [81, 4],
  },
};

export const HID_SUPPORTED_CODES = new Set([
  4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
  30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
  40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 51, 52, 53, 54, 55, 56, 57,
  58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69,
  74, 75, 76, 77, 78, 79, 80, 81, 82,
  224, 225, 226, 227, 228, 229, 230, 231,
]);

export const KEYBOARD_GROUPS = [
  ['Harfler', Array.from('ABCDEFGHIJKLMNOPQRSTUVWXYZ', (ch, idx) => [ch, 4 + idx])],
  ['Rakamlar', Array.from('1234567890', (ch, idx) => [ch, 30 + idx])],
  ['Temel', [['Enter', 40], ['Escape', 41], ['Backspace', 42], ['Tab', 43], ['Space', 44], ['Caps Lock', 57], ['Delete', 76]]],
  ['Sembol tuşları', [
    ['Eksi', 45], ['Eşittir', 46], ['Sol köşeli parantez', 47], ['Sağ köşeli parantez', 48],
    ['Ters eğik çizgi', 49], ['Noktalı virgül', 51], ['Kesme işareti', 52], ['Grave', 53],
    ['Virgül', 54], ['Nokta', 55], ['Eğik çizgi', 56],
  ]],
  ['Yön ve gezinme', [
    ['Sağ ok', 79], ['Sol ok', 80], ['Aşağı ok', 81], ['Yukarı ok', 82],
    ['Home', 74], ['End', 77], ['Page Up', 75], ['Page Down', 78],
  ]],
  ['F tuşları', Array.from({ length: 12 }, (_, i) => [`F${i + 1}`, 58 + i])],
  ['Değiştiriciler', [
    ['Sol Ctrl', 224], ['Sol Shift', 225], ['Sol Alt / Option', 226], ['Sol Win / Cmd', 227],
    ['Sağ Ctrl', 228], ['Sağ Shift', 229], ['Sağ Alt / Option', 230], ['Sağ Win / Cmd', 231],
  ]],
];

export const QUICK_ACTIONS = [
  ['Medya oynatma', ['Oynat / Duraklat', 'Önceki parça', 'Sonraki parça', 'Oynatmayı durdur', 'İleri sar', 'Geri sar']],
  ['Ses', ['Ses artır', 'Ses azalt', 'Sesi kapat / aç', 'Mikrofonu sessize al / aç', 'Ses çıkışını değiştir', 'Ses girişini değiştir']],
  ['Ekran ve ışık', ['Ekran parlaklığını artır', 'Ekran parlaklığını azalt', 'Ekranı kapat', 'Klavye ışığını artır', 'Klavye ışığını azalt', 'Klavye ışığını aç / kapat']],
  ['Pencere ve sistem', ['Ekranı kilitle', 'Uykuya geçir', 'Mission Control', 'Uygulama pencerelerini göster', 'Masaüstünü göster', 'Bildirim Merkezi', 'Denetim Merkezi', 'Spotlight', 'Rahatsız Etme aç / kapat']],
  ['Ekran görüntüsü', ['Tüm ekranın görüntüsü', 'Seçili alanın görüntüsü', 'Ekran kaydını başlat / durdur']],
  ['Tarayıcı', ['Geri git', 'İleri git', 'Sayfayı yenile', 'Ana sayfayı aç', 'Yeni sekme aç', 'Sekmeyi kapat', 'Önceki sekme', 'Sonraki sekme']],
  ['Görüşme', ['Mikrofonu aç / kapat', 'Kamerayı aç / kapat', 'Ekran paylaşımını aç / kapat', 'Görüşmeden ayrıl']],
];

export const ENCODER_ROTATION_ACTIONS = [
  ['Ses', ['Ses azalt', 'Ses artır']],
  ['Ekran', ['Ekran parlaklığını azalt', 'Ekran parlaklığını artır']],
  ['Medya', ['Önceki parça', 'Sonraki parça']],
  ['Fare tekerleği', ['Yukarı kaydır', 'Aşağı kaydır']],
];

export const ENCODER_PRESS_ACTIONS = [
  ['Medya', ['Oynat / Duraklat', 'Önceki parça', 'Sonraki parça', 'Oynatmayı durdur']],
  ['Ses', ['Sesi kapat / aç']],
];

function rowsToKeys(rows) {
  return Array.from({ length: 12 }, (_, index) => rows[(index % 4) * 3 + Math.floor(index / 4)]);
}

const RAW_PRESETS = [
  { id: 'Blender', detail: 'Modelleme ve görünüm', rows: ['Taşı · G', 'Döndür · R', 'Ölçekle · S', 'Dışa uzat · E', 'İçe ekle · I', 'Kes · K', 'Nesne/Sekme · Tab', 'Kopyala · Shift D', 'Sil · X', 'Geri al · Cmd Z', 'Kaydet · Cmd S', 'Arama · F3'], encoder: ['Yakınlaştır −', 'Yakınlaştır +', 'Görünüm sıfırla'] },
  { id: 'OBS Studio', detail: 'Yayın ve sahneler', rows: ['Sahne 1', 'Sahne 2', 'Sahne 3', 'Mikrofon aç/kapat', 'Kamera aç/kapat', 'Masaüstü sesi', 'Yayın başlat', 'Yayın durdur', 'Kayıt başlat/durdur', 'Geçiş', 'Stüdyo modu', 'İşaretleyici'], encoder: ['Ses azalt', 'Ses artır', 'Sesi kapat'] },
  { id: 'Photoshop', detail: 'Düzenleme araçları', rows: ['Taşı · V', 'Seçim · M', 'Fırça · B', 'Silgi · E', 'Damlalık · I', 'Metin · T', 'El · H', 'Yakınlaştır · Z', 'Kırp · C', 'Geri al · Cmd Z', 'Kaydet · Cmd S', 'Katman ekle'], encoder: ['Fırça küçült', 'Fırça büyüt', 'Yakınlaştır'] },
  { id: 'Minecraft', detail: 'Hareket ve envanter', rows: ['Envanter', 'İleri · W', 'Etkileşim', 'Sol · A', 'Geri · S', 'Sağ · D', 'Eğil', 'Zıpla', 'Koş', 'Eşya 1', 'Eşya 2', 'Eşya 3'], encoder: ['Önceki eşya', 'Sonraki eşya', 'Eşya kullan'] },
  { id: 'FPS', detail: 'Genel oyun taslağı', rows: ['Yetenek 1', 'İleri · W', 'Yetenek 2', 'Sol · A', 'Geri · S', 'Sağ · D', 'Eğil', 'Zıpla', 'Koş', 'Yeniden doldur', 'Etkileşim', 'Harita'], encoder: ['Önceki silah', 'Sonraki silah', 'Ses kapat'] },
  { id: 'Euro Truck Simulator 2', detail: 'Analog direksiyon · kamyon', rows: ['Korna', 'İleri · W', 'Kamera', 'Sol · A', 'Geri · S', 'Sağ · D', 'Sol sinyal', 'Dörtlü', 'Sağ sinyal', 'Far', 'Park freni', 'Silecek'], encoder: ['Kamera sola', 'Kamera sağa', 'Kamera değiştir'] },
  { id: 'Assetto Corsa', detail: 'Analog direksiyon · yarış', rows: ['Vites küçült', 'İleri · W', 'Vites büyüt', 'Sol · A', 'Geri · S', 'Sağ · D', 'Debriyaj', 'El freni', 'Kamera', 'ABS', 'Çekiş kontrolü', 'Yeniden başlat'], encoder: ['Fren ayarı −', 'Fren ayarı +', 'Kamera değiştir'] },
  { id: 'Fusion 360', detail: 'CAD · modelleme', rows: ['Çizim', 'Ekstrüzyon', 'Döndürerek oluştur', 'Taşı', 'Ölç', 'Birleştir', 'Dikdörtgen', 'Çember', 'Çizgi', 'Geri al', 'Kaydet', 'Görünümü sıfırla'], encoder: ['Yakınlaştır −', 'Yakınlaştır +', 'Görünümü sıfırla'] },
  { id: 'Discord', detail: 'Sesli görüşme', rows: ['Mikrofon aç/kapat', 'Kulaklık aç/kapat', 'Bas-konuş', 'Önceki kanal', 'Sonraki kanal', 'Bildirimler', 'Kamera aç/kapat', 'Ekran paylaşımı', 'Görüşmeden ayrıl', 'Sesi azalt', 'Sesi artır', 'Sessize al'], encoder: ['Ses azalt', 'Ses artır', 'Sesi kapat'] },
  { id: 'Spotify', detail: 'Müzik ve medya', rows: ['Önceki parça', 'Oynat / Duraklat', 'Sonraki parça', 'Sesi azalt', 'Sessize al', 'Sesi artır', 'Karıştır', 'Tekrar', 'Beğen', 'Çalma listesi', 'Arama', 'Kitaplık'], encoder: ['Ses azalt', 'Ses artır', 'Oynat / Duraklat'] },
  { id: 'DaVinci Resolve', detail: 'Kurgu · zaman çizelgesi', rows: ['Geri al', 'Oynat / Duraklat', 'İleri al', 'Kes', 'Böl', 'Seçim aracı', 'Önceki işaret', 'İşaret ekle', 'Sonraki işaret', 'Kaydet', 'Yakınlaştır −', 'Yakınlaştır +'], encoder: ['Bir kare geri', 'Bir kare ileri', 'Oynat / Duraklat'] },
  { id: 'Microsoft Flight Simulator', detail: 'Analog uçuş · roll / pitch', rows: ['İniş takımı', 'İleri · W', 'Kamera', 'Sol · A', 'Geri · S', 'Sağ · D', 'Fren', 'Kanatçık azalt', 'Kanatçık artır', 'Motor gücü −', 'Motor gücü +', 'Pilot görünümü'], encoder: ['Motor gücü azalt', 'Motor gücü artır', 'Kamera değiştir'] },
  { id: 'Farming Simulator', detail: 'Analog direksiyon · tarım', rows: ['Araç değiştir', 'İleri · W', 'Kamera', 'Sol · A', 'Geri · S', 'Sağ · D', 'Alet kaldır', 'Alet aç/kapat', 'Alet indir', 'Motor', 'Araç seç', 'Harita'], encoder: ['Kamera sola', 'Kamera sağa', 'Kamera değiştir'] },
];

export const PRESETS = RAW_PRESETS.map((p) => ({
  ...p,
  keys: rowsToKeys(p.rows),
}));

const EXPLICIT_KEY_NAMES = {
  TAB: 43, SPACE: 44, ENTER: 40, ESC: 41, SHIFT: 225, CTRL: 224, OPTION: 226, CMD: 227,
  F1: 58, F2: 59, F3: 60, F4: 61, F5: 62, F6: 63, F7: 64, F8: 65, F9: 66, F10: 67, F11: 68, F12: 69,
};

export function customPresetShortcut(label, profile) {
  const actions = CUSTOM_PRESET_ACTIONS[profile];
  if (!actions) return null;
  const index = actions.indexOf(label);
  if (index < 0 || index >= 12) return null;
  return { keyCode: 58 + index, modifiers: 0x07 };
}

export function customPresetShortcutText(label, profile) {
  const sc = customPresetShortcut(label, profile);
  if (!sc) return null;
  return `⌃⌥⇧ F${sc.keyCode - 57}`;
}

export function fromHID(keyCode, modifiers = 0) {
  if (!HID_SUPPORTED_CODES.has(keyCode)) return null;
  return { keyCode, modifiers };
}

/**
 * Resolves a key label (with optional explicit KeyboardAssignment) into HID keyCode + modifiers.
 * Mirrors MacKeyOutput.resolve in Native.swift.
 */
export function resolveKey(assignment, label) {
  if (assignment && assignment.label === label) {
    return fromHID(assignment.keyCode, assignment.modifiers ?? 0);
  }
  const std = STANDARD_SHORTCUTS[label];
  if (std) return fromHID(std[0], std[1]);

  const parts = String(label || '').split(' · ');
  if (parts.length !== 2) return null;
  const tokens = parts[1].trim().split(/\s+/).filter(Boolean);
  if (tokens.length === 0) return null;
  const name = tokens[tokens.length - 1];
  let modifiers = 0;
  for (const token of tokens.slice(0, -1)) {
    switch (token.toLowerCase()) {
      case 'cmd': modifiers |= 8; break;
      case 'shift': modifiers |= 2; break;
      case 'ctrl': modifiers |= 1; break;
      case 'option': modifiers |= 4; break;
      default: return null;
    }
  }
  const upper = name.toUpperCase();
  if (EXPLICIT_KEY_NAMES[upper] != null) return fromHID(EXPLICIT_KEY_NAMES[upper], modifiers);
  if (upper.length === 1) {
    const code = upper.charCodeAt(0);
    if (code >= 65 && code <= 90) return fromHID(code - 65 + 4, modifiers);
    if (code >= 49 && code <= 57) return fromHID(code - 49 + 30, modifiers);
    if (upper === '0') return fromHID(39, modifiers);
  }
  return null;
}

/**
 * Resolves profile-specific shortcuts or suggested customPresetShortcut.
 * Mirrors MacKeyOutput.presetKey in Native.swift.
 */
export function presetKey(label, profile) {
  const table = PRESET_KEY_SHORTCUTS[profile];
  const found = (table && table[label]) || null;
  if (found) return fromHID(found[0], found[1]);
  const suggested = customPresetShortcut(label, profile);
  return suggested ? fromHID(suggested.keyCode, suggested.modifiers) : null;
}

/**
 * Resolves a key task into firmware HID usage & modifiers (0xf0..0xfa for media).
 * Mirrors StudioModel.writeHIDProfiles -> assignment() in Native.swift.
 */
export function resolveHIDAssignment(explicit, label, profile) {
  if (!label) return null;
  if (explicit && explicit.label === label) {
    return [explicit.keyCode, explicit.modifiers ?? 0];
  }
  const preset = presetKey(label, profile);
  if (!preset && MEDIA_HID_CODES[label] != null) {
    return [MEDIA_HID_CODES[label], 0];
  }
  const key = resolveKey(null, label) || preset;
  if (!key || !HID_SUPPORTED_CODES.has(key.keyCode)) return null;
  return [key.keyCode, key.modifiers];
}

export function isTaskSupportedForOutput(behavior, label, profile) {
  if (!label) return false;
  if (resolveKey(behavior?.primaryKey, label) != null) return true;
  if (!behavior?.primaryKey && (MEDIA_KEYS[label] != null || presetKey(label, profile) != null)) {
    return true;
  }
  return false;
}

export function unsupportedOverBLE(itemOrId, usingBLE = true) {
  if (!usingBLE) return false;
  const id = typeof itemOrId === 'string' ? itemOrId : itemOrId?.id;
  return BLE_UNSUPPORTED_PRESET_IDS.includes(id);
}

export function isLayerTaskUnsupportedOverBLE(layer, usingBLE = true) {
  if (!usingBLE || !layer) return false;
  if (BLE_UNSUPPORTED_PRESET_IDS.includes(layer.presetID || layer.name)) return true;
  if (layer.game?.enabled && (layer.game?.kind === 'driving' || layer.game?.kind === 'flight')) return true;
  return false;
}

export function defaultLightConfig() {
  return {
    effect: 'Sabit',
    color: '#A6F0CA',
    brightness: 60,
    speed: 50,
    effectSpeeds: {},
    depthSensitive: false,
    rainbowSweep: false,
    rainbowWave: false,
    rainbowReactive: false,
    sweepColorStyle: 'karisik',
    rainbowBreath: false,
    rainbowFlow: false,
    rainbowStarlight: true,
    rainbowSnake: true,
  };
}

export function defaultKeyBehavior() {
  return { mode: 'normal', secondAction: '', secondPoint: 75, primaryKey: null, secondaryKey: null };
}

export function defaultGameSettings() {
  return { enabled: false, forward: 4, left: 1, back: 5, right: 9, deadzone: 10, runPoint: 75, managedRunKeys: null, kind: null };
}

export function defaultLayerConfig(index = 0) {
  return {
    name: `Layer ${index + 1}`,
    presetID: null,
    keys: Array(12).fill(''),
    left: '',
    right: '',
    push: '',
    encoderHold: { enabled: false, left: '', right: '', push: '' },
    light: defaultLightConfig(),
    keyBehaviors: Array.from({ length: 12 }, () => defaultKeyBehavior()),
    game: defaultGameSettings(),
    socdSettings: { enabled: false, a: 0, b: 1, follows: null },
  };
}

export function defaultHallConfig() {
  return { mode: 'Geleneksel', point: 50, hysteresis: 5, press: 5, release: 5, min: 5, max: 95 };
}

export function cloneValue(v) {
  return JSON.parse(JSON.stringify(v));
}

export function normalizeConfig(raw) {
  const cfg = raw && typeof raw === 'object' ? cloneValue(raw) : {};
  const rawLayers = Array.isArray(cfg.layers) && cfg.layers.length > 0
    ? cfg.layers
    : Array.from({ length: 4 }, (_, i) => defaultLayerConfig(i));

  cfg.layers = rawLayers.map((l, idx) => {
    const base = defaultLayerConfig(idx);
    const layer = l && typeof l === 'object' ? l : {};
    const keys = Array.isArray(layer.keys) && layer.keys.length === 12
      ? layer.keys.map((k) => (typeof k === 'string' ? k : ''))
      : base.keys;
    const behaviors = Array.isArray(layer.keyBehaviors) && layer.keyBehaviors.length === 12
      ? layer.keyBehaviors.map((b) => ({ ...defaultKeyBehavior(), ...(b || {}) }))
      : base.keyBehaviors;
    return {
      ...base,
      ...layer,
      keys,
      keyBehaviors: behaviors,
      light: { ...base.light, ...(layer.light || {}) },
      encoderHold: layer.encoderHold ? { ...base.encoderHold, ...layer.encoderHold } : base.encoderHold,
      game: layer.game ? { ...base.game, ...layer.game } : base.game,
      socdSettings: layer.socdSettings ? { ...base.socdSettings, ...layer.socdSettings } : base.socdSettings,
    };
  });

  if (!Array.isArray(cfg.hall) || cfg.hall.length !== 12) {
    cfg.hall = Array.from({ length: 12 }, () => defaultHallConfig());
  } else {
    cfg.hall = cfg.hall.map((h) => ({ ...defaultHallConfig(), ...(h || {}) }));
  }

  if (!Array.isArray(cfg.calibration) || cfg.calibration.length !== 12) {
    cfg.calibration = Array.from({ length: 12 }, () => ({ free: null, pressed: null }));
  }
  if (!Array.isArray(cfg.testChannelMap) || cfg.testChannelMap.length !== 12 || new Set(cfg.testChannelMap).size !== 12) {
    cfg.testChannelMap = [...DEFAULT_CHANNEL_MAP];
  }
  if (typeof cfg.brightness !== 'number' || !Number.isFinite(cfg.brightness)) cfg.brightness = 60;
  if (cfg.lightingIdleCode == null) cfg.lightingIdleCode = 0;
  return cfg;
}

export function getChannelMap(cfg) {
  const m = cfg?.testChannelMap;
  if (Array.isArray(m) && m.length === 12 && new Set(m).size === 12) return m;
  return DEFAULT_CHANNEL_MAP;
}

export function sensorPercent(rawVal, free, pressed, exponent = 1) {
  if (rawVal == null || free == null || pressed == null || Math.abs(free - pressed) < 10) return null;
  const exp = Number.isFinite(exponent) && exponent >= 0.4 && exponent <= 2.5 ? exponent : 1;
  const linear = Math.max(0, Math.min(1, (free - rawVal) / (free - pressed)));
  return Math.pow(linear, exp) * 100;
}

/**
 * Builds the 192-byte HID configuration block for a single layer (0..3).
 * Mirrors StudioModel.writeHIDProfiles in Native.swift.
 */
export function buildLayerHIDBytes(rawConfig, layerIndex = 0) {
  const config = normalizeConfig(rawConfig);
  if (layerIndex < 0 || layerIndex >= Math.min(4, config.layers.length)) {
    return { error: `Geçersiz katman indeksi: ${layerIndex + 1} (donanım ilk 4 katmanı destekler).` };
  }
  const bytes = new Uint8Array(12 * 16);
  const channelMap = getChannelMap(config);
  const l = layerIndex;
  const layerConfig = config.layers[l];
  const profile = layerConfig.presetID || layerConfig.name || '';
  const behaviors = layerConfig.keyBehaviors;

  for (let key = 0; key < 12; key += 1) {
    const label = layerConfig.keys[key] || '';
    const behavior = behaviors[key] || defaultKeyBehavior();
    if (!label) {
      if (behavior.mode === 'twoStage' && behavior.secondAction) {
        return { error: `Layer ${l + 1}, KEY ${key}: önce birinci görevi seç.` };
      }
      continue;
    }
    const first = resolveHIDAssignment(behavior.primaryKey, label, profile);
    if (!first) {
      return { error: `Layer ${l + 1}, KEY ${key}: ‘${label}’ USB tuş görevi olarak desteklenmiyor. Klavye veya medya görevi seç.` };
    }
    const channel = channelMap[key];
    const cal = config.calibration[channel] || {};
    const hall = config.hall[key] || defaultHallConfig();
    if (hall.mode !== 'Geleneksel' && hall.mode !== 'Rapid Trigger') {
      return { error: `KEY ${key}: desteklenmeyen tetikleme modu.` };
    }
    const free = cal.free;
    const pressed = cal.pressed;
    if (!Number.isInteger(free) || !Number.isInteger(pressed) || free < 0 || free > 4095 || pressed < 0 || pressed > 4095 || Math.abs(free - pressed) < 30) {
      return { error: `Layer ${l + 1}, KEY ${key}: serbest ve tam basılı kalibrasyonunu yap.` };
    }
    const point = Math.round(hall.point);
    const hyst = Math.round(hall.hysteresis);
    if (point < 1 || point > 100 || hyst < 0 || hyst >= point) {
      return { error: `KEY ${key}: tetikleme eşiğini ve histerezisi kontrol et.` };
    }

    let second = [0, 0];
    let point2 = 0;
    if (behavior.mode === 'twoStage') {
      if (!behavior.secondAction) {
        return { error: `Layer ${l + 1}, KEY ${key}: ikinci kademe için desteklenen bir görev seç.` };
      }
      const resolvedSecond = resolveHIDAssignment(behavior.secondaryKey, behavior.secondAction, profile);
      if (!resolvedSecond) {
        return { error: `Layer ${l + 1}, KEY ${key}: ikinci kademe için desteklenen bir görev seç.` };
      }
      second = resolvedSecond;
      point2 = Math.round(behavior.secondPoint);
      if (point2 <= point || point2 > 100) {
        return { error: `Layer ${l + 1}, KEY ${key}: ikinci eşik ilk eşikten yüksek olmalı.` };
      }
    }

    let flags = 0;
    let rt = [0, 0, 0, 0];
    if (hall.mode === 'Rapid Trigger') {
      const press = Math.round(hall.press);
      const release = Math.round(hall.release);
      const min = Math.round(hall.min);
      const max = Math.round(hall.max);
      if (press < 1 || press > 100 || release < 1 || release > 100 || min < 0 || min > 100 || max < 0 || max > 100 || min >= max) {
        return { error: `KEY ${key}: Rapid Trigger hassasiyetlerini ve sınırlarını kontrol et.` };
      }
      flags = 0x40;
      rt = [press, release, min, max];
    }

    const offset = channel * 16;
    bytes.set([
      free & 255, (free >> 8) & 255,
      pressed & 255, (pressed >> 8) & 255,
      first[0], first[1],
      point, hyst,
      second[0], second[1],
      point2, flags,
      rt[0], rt[1], rt[2], rt[3],
    ], offset);
  }

  const socd = layerConfig.socdSettings;
  if (socd && socd.enabled) {
    if (socd.a < 0 || socd.a >= 12 || socd.b < 0 || socd.b >= 12 || socd.a === socd.b) {
      return { error: `Layer ${l + 1}: SOCD için iki farklı tuş seç.` };
    }
    const a = channelMap[socd.a];
    const b = channelMap[socd.b];
    if (bytes[a * 16 + 4] === 0 || bytes[b * 16 + 4] === 0) {
      return { error: `Layer ${l + 1}: SOCD tuşlarının ikisine de görev ata.` };
    }
    bytes[a * 16 + 11] |= 0x80 | b;
    bytes[b * 16 + 11] |= 0x80 | a;
  }

  const hex = Array.from(bytes, (b) => b.toString(16).padStart(2, '0')).join('');
  return { bytes, hex, layer: l };
}

export function escapeHtml(str) {
  return String(str ?? '')
    .replaceAll('&', '&amp;')
    .replaceAll('<', '&lt;')
    .replaceAll('>', '&gt;')
    .replaceAll('"', '&quot;')
    .replaceAll("'", '&#39;');
}

const ACTIVE_LAYER_KEY = 'whe-active-layer';
let activeLayerMem = 0;

export function getActiveLayerIndex(layersLength = 4) {
  let idx = activeLayerMem;
  try {
    const storeLayer = store.get('layer');
    if (Number.isInteger(storeLayer) && storeLayer >= 0) {
      idx = storeLayer;
    } else if (typeof sessionStorage !== 'undefined') {
      const saved = Number(sessionStorage.getItem(ACTIVE_LAYER_KEY));
      if (Number.isInteger(saved) && saved >= 0) idx = saved;
    }
  } catch {}
  return Math.max(0, Math.min(Math.max(0, layersLength - 1), idx));
}

export function setActiveLayerIndex(idx) {
  activeLayerMem = Math.max(0, Number(idx) || 0);
  try {
    store.set('layer', activeLayerMem);
  } catch {}
  try {
    if (typeof sessionStorage !== 'undefined') sessionStorage.setItem(ACTIVE_LAYER_KEY, String(activeLayerMem));
  } catch {}
}

export function isUsingBLE(conn) {
  return Boolean(conn && conn.kind === 'ble' && conn.connected !== false);
}

export function ensureH5Styles() {
  if (typeof document === 'undefined') return;
  if (document.getElementById('h5-shared-styles')) return;
  const style = document.createElement('style');
  style.id = 'h5-shared-styles';
  style.textContent = `
    .h5-page { display: grid; gap: 18px; color: var(--text, #f1f7f4); }
    .h5-grid-2 { display: grid; grid-template-columns: minmax(0, 1.05fr) minmax(0, 1fr); gap: 16px; align-items: start; }
    .h5-grid-2-preview { display: grid; grid-template-columns: minmax(300px, 1fr) minmax(290px, 390px); gap: 16px; align-items: start; }
    @media (max-width: 960px) { .h5-grid-2, .h5-grid-2-preview { grid-template-columns: 1fr; } }
    .h5-card {
      position: relative;
      background: var(--card-bg, linear-gradient(160deg, rgba(255,255,255,0.068), rgba(255,255,255,0.024)));
      backdrop-filter: blur(22px) saturate(145%);
      -webkit-backdrop-filter: blur(22px) saturate(145%);
      border: 1px solid var(--border, rgba(214,244,232,0.11));
      border-radius: var(--radius-card, 20px);
      box-shadow: var(--shadow-card, none), inset 0 1px 0 var(--specular, rgba(255,255,255,0.12));
      padding: 20px 22px;
      display: grid;
      gap: 15px;
    }
    .h5-card-head { display: flex; align-items: flex-start; justify-content: space-between; gap: 12px; flex-wrap: wrap; }
    .h5-title { font-size: 15.5px; font-weight: 700; letter-spacing: -0.014em; margin: 0; }
    .h5-sub { font-size: 12px; color: var(--muted, #9ab0a6); margin: 3px 0 0; }
    .h5-eyebrow { font-size: 10.5px; font-weight: 760; letter-spacing: 0.13em; text-transform: uppercase; color: var(--accent, #a6f0ca); }
    .h5-badge {
      display: inline-flex; align-items: center; gap: 6px;
      font-size: 11px; font-weight: 720; letter-spacing: 0.04em; padding: 5px 11px; border-radius: 999px;
      background: color-mix(in srgb, var(--accent, #a6f0ca) 13%, transparent); color: var(--accent, #a6f0ca);
      border: 1px solid color-mix(in srgb, var(--accent, #a6f0ca) 38%, transparent); white-space: nowrap;
      box-shadow: inset 0 1px 0 var(--specular, rgba(255,255,255,0.12));
    }
    .h5-badge.warn,
    .h5-badge.demo { background: var(--warn-bg, rgba(246,178,94,0.14)); color: var(--warn, #f6b25e); border-color: var(--warn-border, rgba(246,178,94,0.36)); }
    .h5-badge.muted { background: var(--surface-subtle, rgba(255,255,255,0.046)); color: var(--muted, #9ab0a6); border-color: var(--border, rgba(255,255,255,0.11)); }
    .h5-row { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; }
    .h5-row-between { display: flex; align-items: center; justify-content: space-between; gap: 10px; flex-wrap: wrap; }
    .h5-segmented {
      display: inline-flex; gap: 4px; padding: 4px; border-radius: 12px;
      background: var(--surface-inset, rgba(0,0,0,0.3)); border: 1px solid var(--border, rgba(255,255,255,0.11));
      flex-wrap: wrap;
    }
    .h5-seg-btn {
      border: 1px solid transparent; background: transparent; color: var(--muted, #9ab0a6);
      padding: 6px 13px; border-radius: 8px; font-size: 12.5px; font-weight: 620; cursor: pointer;
      transition: background-color var(--dur-base, 180ms) var(--ease-out, ease), color var(--dur-base, 180ms) var(--ease-out, ease);
    }
    .h5-seg-btn:hover:not(:disabled):not(.active) { color: var(--text, #f1f7f4); background: var(--surface-subtle, rgba(255,255,255,0.046)); }
    .h5-seg-btn.active {
      background: linear-gradient(180deg, var(--accent, #a6f0ca) 0%, var(--accent-strong, #69e2aa) 100%);
      color: var(--accent-ink, #062117); font-weight: 720;
      box-shadow: 0 4px 12px -4px var(--accent-glow, rgba(166,240,202,0.24)), inset 0 1px 0 rgba(255,255,255,0.42);
    }
    .h5-seg-btn:disabled { opacity: 0.44; cursor: not-allowed; }
    .h5-btn {
      display: inline-flex; align-items: center; justify-content: center; gap: 6px;
      border: 1px solid var(--border, rgba(255,255,255,0.12));
      background: var(--surface-subtle, rgba(255,255,255,0.046)); color: var(--text, #f1f7f4);
      padding: 7px 13px; border-radius: var(--radius-control, 10px); font-size: 12.5px; font-weight: 620; cursor: pointer;
      box-shadow: inset 0 1px 0 var(--specular, rgba(255,255,255,0.1));
      transition: background-color var(--dur-base, 180ms) var(--ease-out, ease), border-color var(--dur-base, 180ms) var(--ease-out, ease), transform var(--dur-fast, 120ms) var(--ease-out, ease);
    }
    .h5-btn:hover:not(:disabled) { background: var(--surface-hover, rgba(255,255,255,0.09)); border-color: var(--border-strong, rgba(255,255,255,0.2)); }
    .h5-btn:active:not(:disabled) { transform: translateY(1px); }
    .h5-btn.primary {
      background: linear-gradient(180deg, var(--accent, #a6f0ca) 0%, var(--accent-strong, #69e2aa) 100%);
      color: var(--accent-ink, #062117); border-color: color-mix(in srgb, var(--accent, #a6f0ca) 60%, transparent);
      font-weight: 720; box-shadow: var(--shadow-btn-primary, none);
    }
    .h5-btn.danger { background: var(--danger-bg, rgba(255,107,107,0.14)); color: var(--danger, #ff948d); border-color: var(--danger-border, rgba(255,148,141,0.36)); }
    .h5-btn:disabled { opacity: 0.42; cursor: not-allowed; box-shadow: none; }
    .h5-input, .h5-select {
      background: var(--surface-inset, rgba(0,0,0,0.3)); color: var(--text, #f1f7f4);
      border: 1px solid var(--border, rgba(255,255,255,0.12));
      border-radius: var(--radius-control, 10px); padding: 8px 11px; font-size: 13px; min-width: 0;
      transition: border-color var(--dur-base, 180ms) var(--ease-out, ease);
    }
    .h5-input:hover:not(:disabled), .h5-select:hover:not(:disabled) { border-color: var(--border-strong, rgba(255,255,255,0.22)); }
    .h5-select { cursor: pointer; }
    .h5-field { display: grid; gap: 6px; }
    .h5-label { font-size: 12px; font-weight: 620; color: var(--muted, #9ab0a6); }
    .h5-note { font-size: 12px; color: var(--muted, #9ab0a6); line-height: 1.48; margin: 0; }
    .h5-warn {
      font-size: 12px; color: var(--warn, #f6b25e); line-height: 1.45; margin: 0;
      padding: 9px 12px; border-radius: var(--radius-control, 10px);
      background: var(--warn-bg, rgba(246,178,94,0.14)); border: 1px solid var(--warn-border, rgba(246,178,94,0.36));
    }
    .h5-warn[hidden] { display: none; }
    .h5-ok { font-family: var(--font-mono, monospace); font-variant-numeric: tabular-nums; font-size: 12.5px; font-weight: 660; color: var(--accent, #a6f0ca); line-height: 1.45; margin: 0; }
    .h5-divider { height: 1px; background: var(--border, rgba(255,255,255,0.1)); border: 0; margin: 2px 0; }
    .h5-pad-shell {
      width: min(100%, 312px); margin: 0 auto;
      background: linear-gradient(155deg, #272f2d, #121716);
      border: 1px solid rgba(255,255,255,0.14);
      border-radius: 20px; padding: 16px; display: grid; gap: 12px;
      box-shadow: 0 18px 36px rgba(0,0,0,0.42), inset 0 1px 0 rgba(255,255,255,0.14);
    }
    .h5-pad-top { display: flex; align-items: center; gap: 8px; }
    .h5-layer-cap {
      width: 52px; height: 52px; border-radius: 10px; border: 1px solid rgba(255,255,255,0.14);
      background: linear-gradient(145deg, #88908e, #4a5250); color: rgba(255,255,255,0.88);
      font-size: 9px; font-weight: 800; display: grid; place-items: center; cursor: pointer;
    }
    .h5-layer-leds { display: grid; gap: 5px; }
    .h5-layer-led { width: 10px; height: 4px; border-radius: 3px; background: #464e4c; }
    .h5-layer-led.on { background: var(--accent, #a6f0ca); box-shadow: 0 0 8px var(--accent, #a6f0ca); }
    .h5-encoder-knob {
      margin-left: auto; width: 54px; height: 54px; border-radius: 50%;
      border: 3px solid #121617;
      background: radial-gradient(circle at 32% 30%, #c7cfcc, #6f7a77 65%, #37403e);
    }
    .h5-keygrid {
      position: relative; display: grid; grid-template-columns: repeat(3, 1fr); gap: 7px;
      padding: 7px; border-radius: 12px; background: rgba(0,0,0,0.75);
    }
    .h5-keybtn {
      position: relative; min-height: 60px; border-radius: 8px;
      border: 1px solid rgba(255,255,255,0.22);
      background: linear-gradient(145deg, #f3f6f4, #ced6d2);
      color: #26332d; padding: 5px 4px; cursor: pointer;
      display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 2px;
      font-size: 10px; font-weight: 700; text-align: center;
      transition: transform 120ms ease, box-shadow 160ms ease, border-color 160ms ease;
    }
    .h5-keybtn.selected {
      background: linear-gradient(145deg, #bbfae0, #69d8a2);
      border-color: var(--accent, #a6f0ca);
      box-shadow: 0 0 0 2px var(--accent, #a6f0ca), 0 0 18px -2px var(--accent-glow, rgba(166,240,202,0.35));
    }
    .h5-keybtn.ble-warn { box-shadow: 0 0 0 2px var(--warn, #f6b25e); }
    .h5-keybtn small { font-size: 9px; opacity: 0.72; font-weight: 600; font-family: var(--font-mono, monospace); font-variant-numeric: tabular-nums; }
    .h5-keybtn .h5-key-label {
      font-size: 9px; line-height: 1.15; max-width: 100%;
      overflow: hidden; text-overflow: ellipsis; display: -webkit-box; -webkit-line-clamp: 2; -webkit-box-orient: vertical;
    }
    .h5-range-wrap { display: grid; gap: 5px; }
    .h5-range-wrap input[type="range"] { width: 100%; accent-color: var(--accent, #a6f0ca); }
    .h5-preset-grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(155px, 1fr)); gap: 10px; }
    .h5-preset-card {
      text-align: left; padding: 12px 13px; border-radius: var(--radius-inner, 14px); cursor: pointer;
      background: var(--surface-subtle, rgba(255,255,255,0.046)); border: 1px solid var(--border, rgba(255,255,255,0.1));
      color: var(--text, #f1f7f4); display: grid; gap: 4px;
      box-shadow: inset 0 1px 0 var(--specular, rgba(255,255,255,0.1));
      transition: transform 120ms ease, background-color 160ms ease, border-color 160ms ease, box-shadow 160ms ease;
    }
    .h5-preset-card.active {
      background: linear-gradient(155deg, color-mix(in srgb, var(--accent, #a6f0ca) 18%, transparent), color-mix(in srgb, var(--accent, #a6f0ca) 7%, transparent));
      border-color: color-mix(in srgb, var(--accent, #a6f0ca) 55%, transparent);
    }
    .h5-preset-card:disabled { opacity: 0.42; cursor: not-allowed; }
    .h5-preview-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 6px; }
    .h5-preview-cell {
      font-size: 11px; padding: 7px 6px; border-radius: 9px; text-align: center;
      background: var(--surface-inset, rgba(0,0,0,0.26)); border: 1px solid var(--border, rgba(255,255,255,0.08));
      overflow: hidden; text-overflow: ellipsis; white-space: nowrap;
    }
    .h5-disabled-block { opacity: 0.45; pointer-events: none; }
    .h5-task-box {
      padding: 10px 13px; border-radius: 11px; background: var(--surface-inset, rgba(0,0,0,0.28));
      border: 1px solid var(--border, rgba(255,255,255,0.11)); font-size: 13.5px; font-weight: 660;
    }
    .h5-checks { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }
    .h5-check { display: inline-flex; align-items: center; gap: 8px; font-size: 12.5px; cursor: pointer; }
    .h5-swatches { display: flex; gap: 9px; flex-wrap: wrap; align-items: center; }
    .h5-swatch {
      width: 28px; height: 28px; border-radius: 50%; border: 2px solid rgba(255,255,255,0.25);
      cursor: pointer; padding: 0;
    }
    .h5-swatch.active { outline: 2px solid var(--accent, #a6f0ca); outline-offset: 2px; }
    .h5-model-box {
      height: 336px; border-radius: 16px; overflow: hidden;
      background: var(--stage-bg, radial-gradient(circle at 50% 35%, #162221 0%, #080d0d 78%));
      border: 1px solid var(--border-strong, rgba(255,255,255,0.16));
      position: relative;
    }
  `;
  document.head.appendChild(style);
}

const PROFILE_STORAGE_KEY = 'native-layer-profiles-v1';

function loadSavedProfiles() {
  try {
    const fromStore = store.get('profiles');
    if (Array.isArray(fromStore)) {
      return fromStore.filter((p) => p && p.layer && Array.isArray(p.layer.keys) && p.layer.keys.length === 12);
    }
  } catch {}
  try {
    if (typeof localStorage === 'undefined') return [];
    const raw = localStorage.getItem(PROFILE_STORAGE_KEY);
    if (!raw) return [];
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed) ? parsed.filter((p) => p && p.layer && Array.isArray(p.layer.keys) && p.layer.keys.length === 12) : [];
  } catch {
    return [];
  }
}

function persistSavedProfiles(profiles) {
  try {
    store.set('profiles', profiles);
  } catch {}
  try {
    if (typeof localStorage !== 'undefined') {
      localStorage.setItem(PROFILE_STORAGE_KEY, JSON.stringify(profiles));
    }
  } catch {}
}

function formatAssignmentName(assignment) {
  if (!assignment) return '';
  const mods = [
    [8, '⌘/Win'],
    [4, '⌥/Alt'],
    [1, '⌃/Ctrl'],
    [2, '⇧/Shift'],
  ].filter(([bit]) => (assignment.modifiers & bit) !== 0).map(([, text]) => text);
  let keyName = `HID ${assignment.keyCode}`;
  for (const [, items] of KEYBOARD_GROUPS) {
    const found = items.find(([, code]) => code === assignment.keyCode);
    if (found) {
      keyName = found[0];
      break;
    }
  }
  return [...mods, keyName].join(' ');
}

let containerEl = null;
let unsubscribers = [];

export function mount(el) {
  ensureH5Styles();
  containerEl = el;
  unmount();
  containerEl = el;

  let selectedKey = 4;
  let selectedPresetId = PRESETS[0].id;
  let keyboardModifiers = 0;
  let depthPreview = 0;
  let undoState = null; // { index, layer, hall, layersSnapshot }
  let savedProfiles = loadSavedProfiles();
  let selectedProfileId = savedProfiles[0]?.id || '';
  let restoreLight = true;
  let restoreHall = false;
  let connState = store.get('conn') || { kind: null, connected: false };
  let hidStatus = { state: 'idle', message: '' };
  let hidError = '';
  let lastSensorFrame = null;
  let suppressConfigRender = false;

  function getConfig() {
    return normalizeConfig(store.get('config'));
  }

  function currentLayerIdx(cfg) {
    return getActiveLayerIndex(cfg.layers.length);
  }

  function updateLayers(nextLayers, syncToDevice = false, silent = false) {
    if (silent) suppressConfigRender = true;
    try {
      store.set('config.layers', nextLayers);
    } finally {
      suppressConfigRender = false;
    }
    if (syncToDevice) {
      const idx = currentLayerIdx({ layers: nextLayers });
      device.send?.('layer', { layer: idx });
    }
  }

  function saveUndo(cfg, idx, includeHall = false, fullLayers = false) {
    undoState = {
      index: idx,
      layer: cloneValue(cfg.layers[idx]),
      hall: includeHall ? cloneValue(cfg.hall) : null,
      layersSnapshot: fullLayers ? cloneValue(cfg.layers) : null,
    };
  }

  function applyUndo() {
    if (!undoState) return;
    const cfg = getConfig();
    if (undoState.layersSnapshot) {
      store.set('config.layers', undoState.layersSnapshot);
      setActiveLayerIndex(Math.min(undoState.index, undoState.layersSnapshot.length - 1));
    } else if (undoState.index < cfg.layers.length) {
      cfg.layers[undoState.index] = undoState.layer;
      store.set('config.layers', cfg.layers);
      setActiveLayerIndex(undoState.index);
    }
    if (undoState.hall) {
      store.set('config.hall', undoState.hall);
    }
    undoState = null;
    hidError = '';
    render();
  }

  // Katman sayısı 4'te sabit (Mac uygulaması, StudioBackup v1 ve cihaz protokolü 4 katman bekliyor).
  // Eskiden buradaki "Katman ekle / sil" farklı sayıda katman kaydedip sayfa yenilenince tüm ayarları sıfırlatıyordu.

  function resetCurrentLayer() {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    saveUndo(cfg, idx, false, false);
    const preservedLight = cloneValue(cfg.layers[idx].light);
    const fresh = defaultLayerConfig(idx);
    fresh.light = preservedLight;
    cfg.layers[idx] = fresh;
    updateLayers(cfg.layers, false);
    render();
  }

  function applySelectedPreset() {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const usingBLE = isUsingBLE(connState);
    const preset = PRESETS.find((p) => p.id === selectedPresetId) || PRESETS[0];
    if (unsupportedOverBLE(preset, usingBLE)) return;

    saveUndo(cfg, idx, false, false);
    const layer = cloneValue(cfg.layers[idx]);
    layer.name = preset.id;
    layer.presetID = preset.id;
    layer.keys = [...preset.keys];
    layer.keyBehaviors = Array.from({ length: 12 }, () => defaultKeyBehavior());
    layer.left = preset.encoder[0];
    layer.right = preset.encoder[1];
    layer.push = preset.encoder[2];
    layer.encoderHold = { enabled: false, left: '', right: '', push: '' };
    if (['Minecraft', 'FPS', 'Euro Truck Simulator 2', 'Assetto Corsa', 'Microsoft Flight Simulator', 'Farming Simulator'].includes(preset.id)) {
      const game = defaultGameSettings();
      game.enabled = true;
      if (['Euro Truck Simulator 2', 'Assetto Corsa', 'Farming Simulator'].includes(preset.id)) game.kind = 'driving';
      if (preset.id === 'Microsoft Flight Simulator') game.kind = 'flight';
      layer.game = game;
    } else {
      layer.game = { ...(layer.game || defaultGameSettings()), enabled: false };
    }
    cfg.layers[idx] = layer;
    updateLayers(cfg.layers, false);
    render();
  }

  function setKeyboardTask(name, code, second) {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const modPrefix = [
      [8, '⌘'],
      [4, '⌥'],
      [1, '⌃'],
      [2, '⇧'],
    ].filter(([bit]) => (keyboardModifiers & bit) !== 0).map(([, s]) => s).join(' ');
    const label = modPrefix ? `${modPrefix} ${name}` : name;
    const assignment = { keyCode: code, modifiers: keyboardModifiers, label };
    const layer = cfg.layers[idx];
    if (second) {
      layer.keyBehaviors[selectedKey].secondAction = label;
      layer.keyBehaviors[selectedKey].secondaryKey = assignment;
    } else {
      layer.keys[selectedKey] = label;
      layer.keyBehaviors[selectedKey].primaryKey = assignment;
    }
    updateLayers(cfg.layers, false);
    render();
  }

  function bindTaskToKey(code, second) {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const layer = cfg.layers[idx];
    const label = second ? layer.keyBehaviors[selectedKey].secondAction : layer.keys[selectedKey];
    if (!label) return;
    const assignment = { keyCode: code, modifiers: keyboardModifiers, label };
    if (second) {
      layer.keyBehaviors[selectedKey].secondaryKey = assignment;
    } else {
      layer.keyBehaviors[selectedKey].primaryKey = assignment;
    }
    updateLayers(cfg.layers, false);
    render();
  }

  function setSpecialTask(name, second) {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const layer = cfg.layers[idx];
    if (second) {
      layer.keyBehaviors[selectedKey].secondAction = name;
      layer.keyBehaviors[selectedKey].secondaryKey = null;
    } else {
      layer.keys[selectedKey] = name;
      layer.keyBehaviors[selectedKey].primaryKey = null;
    }
    updateLayers(cfg.layers, false);
    render();
  }

  function writeToDevice() {
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const result = buildLayerHIDBytes(cfg, idx);
    if (result.error) {
      hidError = result.error;
      render();
      return;
    }
    hidError = '';
    const ok = device.send?.('hid-write', {
      layer: result.layer,
      bytes: result.bytes,
      data: result.hex,
    });
    if (ok === false) {
      hidStatus = { state: 'error', message: 'Cihaz bağlı değil; önce USB veya BLE bağlantısı kur.' };
    } else {
      hidStatus = { state: 'writing', message: isUsingBLE(connState) ? 'BLE · C6’ya yazılıyor…' : 'S3’e yazılıyor…' };
    }
    render();
  }

  function renderKeyboardOptions(prefix) {
    return `
      <option value="">${prefix}</option>
      ${KEYBOARD_GROUPS.map(([group, items]) => `
        <optgroup label="${escapeHtml(group)}">
          ${items.map(([name, code]) => `<option value="${code}" data-name="${escapeHtml(name)}">${escapeHtml(name)}</option>`).join('')}
        </optgroup>
      `).join('')}
    `;
  }

  function renderQuickOptions(prefix) {
    return `
      <option value="">${prefix}</option>
      <option value="__CLEAR__">Görevi temizle</option>
      ${QUICK_ACTIONS.map(([group, actions]) => `
        <optgroup label="${escapeHtml(group)}">
          ${actions.map((act) => `<option value="${escapeHtml(act)}">${escapeHtml(act)}</option>`).join('')}
        </optgroup>
      `).join('')}
    `;
  }

  function renderEncoderOptions(currentVal, isRotation) {
    const groups = isRotation ? ENCODER_ROTATION_ACTIONS : ENCODER_PRESS_ACTIONS;
    let html = `<option value="">Görev seç</option><option value="__CLEAR__">Görevi temizle</option>`;
    if (!isRotation) {
      html += `<optgroup label="Klavye tuşları">${Array.from('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789', (ch) => `<option value="${ch}" ${currentVal === ch ? 'selected' : ''}>${ch}</option>`).join('')}</optgroup>`;
    }
    html += groups.map(([group, items]) => `
      <optgroup label="${escapeHtml(group)}">
        ${items.map((act) => `<option value="${escapeHtml(act)}" ${currentVal === act ? 'selected' : ''}>${escapeHtml(act)}</option>`).join('')}
      </optgroup>
    `).join('');
    if (currentVal && !html.includes(`value="${escapeHtml(currentVal)}"`)) {
      html += `<option value="${escapeHtml(currentVal)}" selected>${escapeHtml(currentVal)}</option>`;
    }
    return html;
  }

  function render() {
    if (!containerEl) return;
    const cfg = getConfig();
    const idx = currentLayerIdx(cfg);
    const layer = cfg.layers[idx];
    const usingBLE = isUsingBLE(connState);
    const isConnected = Boolean(connState?.connected);
    const behavior = layer.keyBehaviors[selectedKey] || defaultKeyBehavior();
    const selectedTask = layer.keys[selectedKey] || '';
    const profile = layer.presetID || layer.name || '';
    const preset = PRESETS.find((p) => p.id === selectedPresetId) || PRESETS[0];
    const presetUnsupported = unsupportedOverBLE(preset, usingBLE);
    const layerBLEUnsupported = isLayerTaskUnsupportedOverBLE(layer, usingBLE);
    const assignedCount = layer.keys.filter((k) => k && k.trim().length > 0).length;
    const hallPoint = cfg.hall[selectedKey]?.point ?? 50;
    const channelMap = getChannelMap(cfg);

    const taskSupported = selectedTask ? isTaskSupportedForOutput(behavior, selectedTask, profile) : false;
    const customShortcutText = (!behavior.primaryKey && selectedTask) ? customPresetShortcutText(selectedTask, profile) : null;
    const customSetupList = CUSTOM_PRESET_ACTIONS[preset.id] || [];
    const selectedSavedProfile = savedProfiles.find((p) => p.id === selectedProfileId) || null;

    const hidStatusText = hidError
      ? hidError
      : hidStatus.state === 'saved'
        ? (hidStatus.message || (usingBLE ? 'BLE · C6’ya kaydedildi' : 'S3’e kaydedildi'))
        : hidStatus.state === 'writing'
          ? (hidStatus.message || 'Yazılıyor…')
          : hidStatus.state === 'error'
            ? (hidStatus.message || 'Yazma başarısız')
            : 'Seçili layer’ın klavye ve medya görevlerini kaydet';

    const canWrite = isConnected && idx < 4 && hidStatus.state !== 'writing';

    containerEl.innerHTML = `
      <div class="h5-page">
        <div class="h5-card">
          <div class="h5-card-head">
            <div>
              <h2 class="h5-title">Katmanlarını düzenle</h2>
              <p class="h5-sub">Dört donanım katmanı ve yerel taslaklar · önce düzenlenecek katmanı seç</p>
            </div>
            <div class="h5-row">
              <span class="h5-badge ${isConnected ? '' : 'demo'}">${isConnected ? (usingBLE ? 'BLE · C6' : 'USB · ESP-NOW / S3') : 'YEREL TASLAK · BAĞLI DEĞİL'}</span>
              <button class="h5-btn primary" id="h5-write-hid" ${canWrite ? '' : 'disabled'} title="${usingBLE ? 'Seçili layer’ın klavye ve medya görevlerini C6’ya kaydet.' : 'Seçili layer’ın klavye ve medya görevlerini S3’e kaydet.'}">Yazdır</button>
            </div>
          </div>
          <p class="${hidError || hidStatus.state === 'error' ? 'h5-warn' : 'h5-note'}">${escapeHtml(hidStatusText)}</p>

          <div class="h5-row-between">
            <div class="h5-row">
              <div class="h5-segmented" role="tablist" aria-label="Katman seçimi">
                ${cfg.layers.map((l, i) => `
                  <button class="h5-seg-btn ${i === idx ? 'active' : ''}" data-layer-idx="${i}">
                    ${escapeHtml(l.name || `Layer ${i + 1}`)}
                  </button>
                `).join('')}
              </div>
              <button class="h5-btn" id="h5-layer-reset">Katmanı temizle</button>
              ${undoState ? `<button class="h5-btn" id="h5-undo-btn">Katman değişikliğini geri al</button>` : ''}
            </div>
            <span class="h5-note">${assignedCount} / 12 atanmış · Bağlantı profili: <b>${usingBLE ? 'Bluetooth' : 'ESP-NOW · S3'}</b></span>
          </div>

          ${cfg.layers.length > 4 ? `<p class="h5-warn">Donanım C6/S3 yalnızca ilk 4 katmanı (Layer 1–4) destekler; ek katmanlar yerel taslaktır.</p>` : ''}
          ${layerBLEUnsupported ? `<p class="h5-warn">BLE uyarısı: Bu katmandaki analog oyun veya eksen görevleri BLE bağlantısında desteklenmiyor.</p>` : ''}
        </div>

        <div class="h5-grid-2">
          <div class="h5-card">
            <div>
              <h3 class="h5-title">Tuş düzeni</h3>
              <p class="h5-sub">Bir tuşa tıkla; sağ taraftan görevini seç</p>
            </div>
            <div class="h5-pad-shell">
              <div class="h5-pad-top">
                <button class="h5-layer-cap" id="h5-pad-next-layer" title="Sonraki katmana geç">LAYER</button>
                <div class="h5-layer-leds">
                  ${[0, 1, 2, 3].map((ledIdx) => `<span class="h5-layer-led ${ledIdx === idx ? 'on' : ''}"></span>`).join('')}
                </div>
                <div class="h5-encoder-knob" title="Encoder"></div>
              </div>
              <div class="h5-keygrid">
                ${Array.from({ length: 12 }, (_, gridIdx) => {
                  const k = (gridIdx % 3) * 4 + Math.floor(gridIdx / 3);
                  const lbl = layer.keys[k] || `KEY ${k}`;
                  const ch = channelMap[k];
                  const isRealFrame = isConnected && lastSensorFrame && !lastSensorFrame.extra?.demo;
                  const pct = isRealFrame ? sensorPercent(lastSensorFrame.raw?.[k], cfg.calibration[ch]?.free, cfg.calibration[ch]?.pressed) : null;
                  const bleWarn = usingBLE && (layer.game?.enabled && (layer.game?.kind === 'driving' || layer.game?.kind === 'flight') && [layer.game.forward, layer.game.left, layer.game.back, layer.game.right].includes(k));
                  return `
                    <button class="h5-keybtn ${k === selectedKey ? 'selected' : ''} ${bleWarn ? 'ble-warn' : ''}" data-key="${k}" title="${escapeHtml(lbl)}">
                      <span class="h5-key-label">${escapeHtml(lbl)}</span>
                      <small>${pct != null ? `${Math.round(pct)}%` : `KEY ${k}`}</small>
                    </button>
                  `;
                }).join('')}
              </div>
            </div>
            <p class="h5-note">Tuşların üzerindeki isimler yerel taslak veya Yazdır ile cihaza gönderilecek görevlerdir.</p>
          </div>

          <div class="h5-card">
            <div class="h5-row-between">
              <div>
                <h3 class="h5-title">Seçili tuş</h3>
                <p class="h5-sub">${(selectedKey % 4) + 1}. satır · ${Math.floor(selectedKey / 4) + 1}. sütun</p>
              </div>
              <span class="h5-badge">KEY ${selectedKey}</span>
            </div>

            <div class="h5-field">
              <label class="h5-label" for="h5-layer-name">Katman adı (yeniden adlandır)</label>
              <input class="h5-input" id="h5-layer-name" type="text" maxlength="40" value="${escapeHtml(layer.name)}" placeholder="Katman adı">
            </div>

            <div class="h5-eyebrow">TUŞ DAVRANIŞI</div>
            <div class="h5-segmented">
              <button class="h5-seg-btn ${behavior.mode !== 'twoStage' ? 'active' : ''}" data-beh-mode="normal">Normal tuş</button>
              <button class="h5-seg-btn ${behavior.mode === 'twoStage' ? 'active' : ''}" data-beh-mode="twoStage">İki kademeli</button>
            </div>
            <p class="h5-note">${behavior.mode === 'twoStage'
              ? 'İlk eşikte birinci görev, daha derinde ikinci görev de etkin olur.'
              : 'Tuş, tetikleme eşiği geçildiğinde tek görev için etkin olur.'}</p>

            <div class="h5-eyebrow">${behavior.mode === 'twoStage' ? '1. KADEME GÖREVİ' : 'TUŞUN GÖREVİ'}</div>
            <div class="h5-task-box">${escapeHtml(selectedTask || 'Henüz görev seçilmedi')}</div>
            ${selectedTask ? `
              <p class="${taskSupported ? 'h5-ok' : 'h5-warn'}">${taskSupported
                ? 'HID / masaüstü çıktısı: destekleniyor'
                : 'Bu görev henüz otomatik eşlenemiyor; aşağıdan klavye kısayolu seçebilirsin.'}</p>
              ${customShortcutText ? `<p class="h5-warn">Kurulum gerekli: Hedef uygulama veya oyunda ‘${escapeHtml(selectedTask)}’ görevinin kısayolunu ${escapeHtml(customShortcutText)} olarak ayarla.</p>` : ''}
            ` : ''}

            <div class="h5-checks" title="Seçeceğin klavye tuşuyla birlikte kullanılacak değiştiriciler">
              <label class="h5-check h5-mod-chip"><input type="checkbox" data-mod="8" ${(keyboardModifiers & 8) ? 'checked' : ''}> ⌘ / Win</label>
              <label class="h5-check h5-mod-chip"><input type="checkbox" data-mod="4" ${(keyboardModifiers & 4) ? 'checked' : ''}> ⌥ / Alt</label>
              <label class="h5-check h5-mod-chip"><input type="checkbox" data-mod="1" ${(keyboardModifiers & 1) ? 'checked' : ''}> ⌃ / Ctrl</label>
              <label class="h5-check h5-mod-chip"><input type="checkbox" data-mod="2" ${(keyboardModifiers & 2) ? 'checked' : ''}> ⇧ / Shift</label>
            </div>

            <div class="h5-row">
              <select class="h5-select" id="h5-kbd-1">${renderKeyboardOptions('Klavye tuşu seç…')}</select>
              ${selectedTask ? `<select class="h5-select" id="h5-bind-1">${renderKeyboardOptions('Göreve tuş bağla…')}</select>` : ''}
              <select class="h5-select" id="h5-quick-1">${renderQuickOptions('Hazır görev seç…')}</select>
            </div>

            ${behavior.primaryKey && behavior.primaryKey.label === selectedTask
              ? `<p class="h5-note">Bağlı tuş: <b>${escapeHtml(formatAssignmentName(behavior.primaryKey))}</b> (HID ${behavior.primaryKey.keyCode})</p>`
              : selectedTask
                ? `<p class="h5-note">Mevcut görev açıklaması korunuyor; özel HID tuş kodu için listeden yeniden seçebilirsin.</p>`
                : ''}

            ${behavior.mode === 'twoStage' ? `
              <hr class="h5-divider">
              <div class="h5-eyebrow">2. KADEME GÖREVİ</div>
              <div class="h5-task-box">${escapeHtml(behavior.secondAction || 'Henüz görev seçilmedi')}</div>
              <div class="h5-row">
                <select class="h5-select" id="h5-kbd-2">${renderKeyboardOptions('Klavye tuşu seç…')}</select>
                ${behavior.secondAction ? `<select class="h5-select" id="h5-bind-2">${renderKeyboardOptions('Göreve tuş bağla…')}</select>` : ''}
                <select class="h5-select" id="h5-quick-2">${renderQuickOptions('İkinci görev seç…')}</select>
              </div>
              ${behavior.secondaryKey && behavior.secondaryKey.label === behavior.secondAction
                ? `<p class="h5-note">Bağlı tuş: <b>${escapeHtml(formatAssignmentName(behavior.secondaryKey))}</b></p>`
                : ''}
              <div class="h5-range-wrap">
                <div class="h5-row-between"><span class="h5-label">2. kademe eşiği</span><span class="h5-ok">${Math.round(behavior.secondPoint)}%</span></div>
                <input type="range" id="h5-second-point" min="1" max="100" value="${Math.round(behavior.secondPoint)}">
              </div>
              <p class="h5-note">1. kademe eşiği: %${Math.round(hallPoint)} · Hall ayarlarından değiştirilebilir.</p>
              ${behavior.secondPoint <= hallPoint ? `<p class="h5-warn">2. kademe eşiği ilk eşikten büyük olmalı.</p>` : ''}
              <div class="h5-eyebrow">BASMA ÖNİZLEMESİ</div>
              <div class="h5-range-wrap">
                <div class="h5-row-between"><span class="h5-label">Örnek basılma</span><span class="h5-ok">${Math.round(depthPreview)}%</span></div>
                <input type="range" id="h5-depth-preview" min="0" max="100" value="${Math.round(depthPreview)}">
              </div>
              <div class="h5-row">
                <span class="h5-badge ${depthPreview >= hallPoint ? '' : 'muted'}">1. kademe ${depthPreview >= hallPoint ? '✓' : ''}</span>
                <span class="h5-badge ${depthPreview >= behavior.secondPoint && depthPreview >= hallPoint ? '' : 'muted'}">2. kademe ${depthPreview >= behavior.secondPoint && depthPreview >= hallPoint ? '✓' : ''}</span>
              </div>
            ` : ''}

            <hr class="h5-divider">
            ${usingBLE ? `<p class="h5-warn">Encoder görevleri BLE üzerinden kullanılamıyor.</p>` : ''}
            <div class="${usingBLE ? 'h5-disabled-block' : ''}" style="display:grid;gap:10px;">
              <div>
                <h4 class="h5-title" style="font-size:14px;">Encoder</h4>
                <p class="h5-sub">Her katman için döndürme ve basma görevleri</p>
              </div>
              <div class="h5-eyebrow">NORMAL</div>
              <div class="h5-row-between"><span class="h5-label">Sola çevir</span><select class="h5-select" id="h5-enc-left">${renderEncoderOptions(layer.left, true)}</select></div>
              <div class="h5-row-between"><span class="h5-label">Sağa çevir</span><select class="h5-select" id="h5-enc-right">${renderEncoderOptions(layer.right, true)}</select></div>
              <div class="h5-row-between"><span class="h5-label">Encoder’a bas</span><select class="h5-select" id="h5-enc-push">${renderEncoderOptions(layer.push, false)}</select></div>
              <label class="h5-check"><input type="checkbox" id="h5-enc-hold-toggle" ${layer.encoderHold?.enabled ? 'checked' : ''}> Layer basılıyken farklı görevler</label>
              ${layer.encoderHold?.enabled ? `
                <div class="h5-eyebrow">LAYER BASILIYKEN</div>
                <div class="h5-row-between"><span class="h5-label">Sola çevir</span><select class="h5-select" id="h5-enc-hold-left">${renderEncoderOptions(layer.encoderHold.left, true)}</select></div>
                <div class="h5-row-between"><span class="h5-label">Sağa çevir</span><select class="h5-select" id="h5-enc-hold-right">${renderEncoderOptions(layer.encoderHold.right, true)}</select></div>
                <div class="h5-row-between"><span class="h5-label">Encoder’a bas</span><select class="h5-select" id="h5-enc-hold-push">${renderEncoderOptions(layer.encoderHold.push, false)}</select></div>
                <button class="h5-btn" id="h5-enc-sample">Örnek: ses ve parlaklık</button>
              ` : ''}
            </div>
          </div>
        </div>

        <div class="h5-card">
          <div>
            <h3 class="h5-title">Hazır profiller</h3>
            <p class="h5-sub">Bir başlangıç seç, katmana uygula ve düzenleyip kendi profilin olarak kaydet</p>
          </div>
          ${usingBLE ? `<p class="h5-warn">BLE'de analog oyun kumandası ve encoder görevleri desteklenmiyor. Devre dışı profiller analog eksen gerektirir.</p>` : ''}
          <div class="h5-preset-grid">
            ${PRESETS.map((item) => {
              const dis = unsupportedOverBLE(item, usingBLE);
              return `
                <button class="h5-preset-card ${item.id === preset.id ? 'active' : ''}" data-preset-id="${escapeHtml(item.id)}" ${dis ? 'disabled title="BLE analog oyun kumandası desteklemiyor."' : ''}>
                  <strong style="font-size:13px;">${escapeHtml(item.id)}</strong>
                  <span class="h5-note" style="font-size:11px;">${escapeHtml(item.detail)}</span>
                  ${dis ? `<span class="h5-badge warn" style="font-size:9px;padding:2px 7px;">BLE desteklemiyor</span>` : ''}
                </button>
              `;
            }).join('')}
          </div>
          ${presetUnsupported ? `<p class="h5-warn">Bu profil BLE'de kullanılamaz; başka bir profil seç.</p>` : ''}
          <div class="h5-grid-2">
            <div>
              <div class="h5-eyebrow" style="margin-bottom:8px;">${escapeHtml(preset.id)} · ÖNİZLEME</div>
              <div class="h5-preview-grid">
                ${preset.rows.map((r) => `<div class="h5-preview-cell" title="${escapeHtml(r)}">${escapeHtml(r)}</div>`).join('')}
              </div>
            </div>
            <div style="display:grid;gap:8px;align-content:start;">
              <strong style="font-size:13px;">Encoder</strong>
              <p class="h5-note">← ${escapeHtml(preset.encoder[0])} · → ${escapeHtml(preset.encoder[1])}</p>
              <p class="h5-note">Bas · ${escapeHtml(preset.encoder[2])}</p>
              <p class="h5-note">Uygulamak seçili katmanın adını, tuşlarını, davranışlarını ve encoder görevlerini değiştirir; oyun modunu profile göre açar veya kapatır ve ışığı korur.</p>
              <div class="h5-row">
                <button class="h5-btn primary" id="h5-apply-preset" ${presetUnsupported ? 'disabled' : ''}>Layer ${idx + 1}’e uygula</button>
                ${undoState ? `<button class="h5-btn" id="h5-undo-preset">Katman değişikliğini geri al</button>` : ''}
              </div>
            </div>
          </div>
          ${customSetupList.length ? `
            <div class="h5-callout-warn">
              <strong>Hedef uygulamada kısayol ataması gerekli</strong>
              <p class="h5-note">Aşağıdaki öneriler varsayılan kısayol değildir. Aynı görevleri hedef uygulamada bu tuşlara bağla:</p>
              <div class="h5-row" style="gap:10px;">
                ${customSetupList.map((task) => `<span class="h5-hex-pill">${escapeHtml(task)} · ${escapeHtml(customPresetShortcutText(task, preset.id) || '')}</span>`).join('')}
              </div>
            </div>
          ` : ''}
        </div>

        <div class="h5-card">
          <div>
            <h3 class="h5-title">Kendi profillerim</h3>
            <p class="h5-sub">Seçili katmanın tuş, encoder ve ışık ayarlarını kaydet</p>
          </div>
          <div class="h5-row">
            <input class="h5-input" id="h5-profile-name" type="text" placeholder="Profil adı · örn. Blender kendi düzenim" style="flex:1;min-width:220px;">
            <button class="h5-btn primary" id="h5-profile-save">Yeni profil kaydet</button>
          </div>
          ${savedProfiles.length === 0 ? `
            <div class="studio-empty">
              <div class="studio-empty-icon" aria-hidden="true">
                <svg viewBox="0 0 24 24" width="15" height="15" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
                  <rect x="3" y="3" width="7" height="7" rx="1.5"/><rect x="14" y="3" width="7" height="7" rx="1.5"/><rect x="3" y="14" width="7" height="7" rx="1.5"/><rect x="14" y="14" width="7" height="7" rx="1.5"/>
                </svg>
              </div>
              <div class="studio-empty-text"><span>Henüz kayıtlı profil yok. Bir hazır profili uygula, düzenle ve buradan kaydet.</span></div>
            </div>
          ` : `
            <div class="h5-row">
              <select class="h5-select" id="h5-profile-select">
                <option value="">Profil seç</option>
                ${savedProfiles.map((p) => `<option value="${escapeHtml(p.id)}" ${p.id === selectedProfileId ? 'selected' : ''}>${escapeHtml(p.name)}</option>`).join('')}
              </select>
            </div>
            ${selectedSavedProfile ? `
              <div class="h5-grid-2">
                <div>
                  <div class="h5-eyebrow" style="margin-bottom:8px;">${escapeHtml(selectedSavedProfile.name)} · ÖNİZLEME</div>
                  <div class="h5-preview-grid">
                    ${Array.from({ length: 12 }, (_, i) => {
                      const k = (i % 3) * 4 + Math.floor(i / 3);
                      return `<div class="h5-preview-cell">${escapeHtml(selectedSavedProfile.layer.keys[k] || '—')}</div>`;
                    }).join('')}
                  </div>
                </div>
                <div style="display:grid;gap:8px;align-content:start;">
                  <p class="h5-note">Encoder · ışık · iki kademe · oyun · SOCD dahil</p>
                  <label class="h5-check"><input type="checkbox" id="h5-restore-light" ${restoreLight ? 'checked' : ''}> Kayıtlı ışığı uygula</label>
                  ${Array.isArray(selectedSavedProfile.hall) && selectedSavedProfile.hall.length === 12
                    ? `<label class="h5-check"><input type="checkbox" id="h5-restore-hall" ${restoreHall ? 'checked' : ''}> Ortak Hall ayarlarını da geri yükle</label>`
                    : `<p class="h5-note">Bu eski profilde Hall ayarı kaydı yok.</p>`}
                  <div class="h5-row">
                    <button class="h5-btn primary" id="h5-profile-apply">Layer ${idx + 1}’e uygula</button>
                    <button class="h5-btn" id="h5-profile-update">Seçili katmanla güncelle</button>
                    <button class="h5-btn danger" id="h5-profile-delete">Profili sil</button>
                  </div>
                  ${undoState ? `<button class="h5-btn" id="h5-undo-profile">Katman değişikliğini geri al</button>` : ''}
                </div>
              </div>
            ` : ''}
          `}
        </div>
      </div>
    `;

    bindEvents();
  }

  function bindEvents() {
    containerEl.querySelector('#h5-write-hid')?.addEventListener('click', writeToDevice);
    containerEl.querySelector('#h5-layer-reset')?.addEventListener('click', resetCurrentLayer);
    containerEl.querySelector('#h5-undo-btn')?.addEventListener('click', applyUndo);
    containerEl.querySelector('#h5-undo-preset')?.addEventListener('click', applyUndo);
    containerEl.querySelector('#h5-undo-profile')?.addEventListener('click', applyUndo);
    containerEl.querySelector('#h5-apply-preset')?.addEventListener('click', applySelectedPreset);

    containerEl.querySelector('#h5-pad-next-layer')?.addEventListener('click', () => {
      const cfg = getConfig();
      const next = (currentLayerIdx(cfg) + 1) % cfg.layers.length;
      setActiveLayerIndex(next);
      device.send?.('layer', { layer: next });
      render();
    });

    containerEl.querySelectorAll('[data-layer-idx]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const next = Number(btn.dataset.layerIdx);
        setActiveLayerIndex(next);
        device.send?.('layer', { layer: next });
        render();
      });
    });

    containerEl.querySelectorAll('[data-key]').forEach((btn) => {
      btn.addEventListener('click', () => {
        selectedKey = Number(btn.dataset.key);
        render();
      });
    });

    containerEl.querySelector('#h5-layer-name')?.addEventListener('input', (e) => {
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      cfg.layers[idx].name = e.target.value;
      updateLayers(cfg.layers, false, true);
      const tab = containerEl.querySelector(`[data-layer-idx="${idx}"]`);
      if (tab) tab.textContent = (e.target.value || `Layer ${idx + 1}`) + (idx >= 4 ? ' (Taslak)' : '');
    });

    containerEl.querySelectorAll('[data-beh-mode]').forEach((btn) => {
      btn.addEventListener('click', () => {
        const cfg = getConfig();
        const idx = currentLayerIdx(cfg);
        cfg.layers[idx].keyBehaviors[selectedKey].mode = btn.dataset.behMode;
        updateLayers(cfg.layers, false);
        render();
      });
    });

    containerEl.querySelectorAll('[data-mod]').forEach((cb) => {
      cb.addEventListener('change', () => {
        const bit = Number(cb.dataset.mod);
        keyboardModifiers = cb.checked ? (keyboardModifiers | bit) : (keyboardModifiers & ~bit);
      });
    });

    const wireKeyboardSelect = (selId, isSecond, isBindOnly) => {
      containerEl.querySelector(selId)?.addEventListener('change', (e) => {
        const sel = e.target;
        const code = Number(sel.value);
        if (!Number.isInteger(code) || sel.value === '') return;
        const opt = sel.options[sel.selectedIndex];
        const name = opt?.dataset?.name || opt?.textContent || '';
        if (isBindOnly) bindTaskToKey(code, isSecond);
        else setKeyboardTask(name, code, isSecond);
      });
    };
    wireKeyboardSelect('#h5-kbd-1', false, false);
    wireKeyboardSelect('#h5-bind-1', false, true);
    wireKeyboardSelect('#h5-kbd-2', true, false);
    wireKeyboardSelect('#h5-bind-2', true, true);

    const wireQuickSelect = (selId, isSecond) => {
      containerEl.querySelector(selId)?.addEventListener('change', (e) => {
        const val = e.target.value;
        if (!val) return;
        setSpecialTask(val === '__CLEAR__' ? '' : val, isSecond);
      });
    };
    wireQuickSelect('#h5-quick-1', false);
    wireQuickSelect('#h5-quick-2', true);

    containerEl.querySelector('#h5-second-point')?.addEventListener('input', (e) => {
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      cfg.layers[idx].keyBehaviors[selectedKey].secondPoint = Number(e.target.value);
      updateLayers(cfg.layers, false, true);
      const valEl = containerEl.querySelector('#h5-second-point')?.previousElementSibling?.querySelector('.h5-ok');
      if (valEl) valEl.textContent = `${Math.round(Number(e.target.value))}%`;
    });
    containerEl.querySelector('#h5-second-point')?.addEventListener('change', () => render());

    containerEl.querySelector('#h5-depth-preview')?.addEventListener('input', (e) => {
      depthPreview = Number(e.target.value);
      const wrap = e.target.parentElement;
      const valEl = wrap?.querySelector('.h5-ok');
      if (valEl) valEl.textContent = `${Math.round(depthPreview)}%`;
    });
    containerEl.querySelector('#h5-depth-preview')?.addEventListener('change', () => render());

    const wireEncoder = (id, key, isHold = false) => {
      containerEl.querySelector(id)?.addEventListener('change', (e) => {
        const cfg = getConfig();
        const idx = currentLayerIdx(cfg);
        const val = e.target.value === '__CLEAR__' ? '' : e.target.value;
        if (isHold) cfg.layers[idx].encoderHold[key] = val;
        else cfg.layers[idx][key] = val;
        updateLayers(cfg.layers, false);
        render();
      });
    };
    wireEncoder('#h5-enc-left', 'left', false);
    wireEncoder('#h5-enc-right', 'right', false);
    wireEncoder('#h5-enc-push', 'push', false);
    wireEncoder('#h5-enc-hold-left', 'left', true);
    wireEncoder('#h5-enc-hold-right', 'right', true);
    wireEncoder('#h5-enc-hold-push', 'push', true);

    containerEl.querySelector('#h5-enc-hold-toggle')?.addEventListener('change', (e) => {
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      cfg.layers[idx].encoderHold.enabled = e.target.checked;
      updateLayers(cfg.layers, false);
      render();
    });

    containerEl.querySelector('#h5-enc-sample')?.addEventListener('click', () => {
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      cfg.layers[idx].left = 'Ses azalt';
      cfg.layers[idx].right = 'Ses artır';
      cfg.layers[idx].encoderHold.enabled = true;
      cfg.layers[idx].encoderHold.left = 'Ekran parlaklığını azalt';
      cfg.layers[idx].encoderHold.right = 'Ekran parlaklığını artır';
      updateLayers(cfg.layers, false);
      render();
    });

    containerEl.querySelectorAll('[data-preset-id]').forEach((btn) => {
      btn.addEventListener('click', () => {
        selectedPresetId = btn.dataset.presetId;
        render();
      });
    });

    containerEl.querySelector('#h5-profile-save')?.addEventListener('click', () => {
      const input = containerEl.querySelector('#h5-profile-name');
      const name = (input?.value || '').trim();
      if (!name) return;
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      const id = typeof crypto !== 'undefined' && crypto.randomUUID ? crypto.randomUUID() : `p-${Date.now()}`;
      savedProfiles.push({
        id,
        name,
        layer: cloneValue(cfg.layers[idx]),
        hall: cloneValue(cfg.hall),
      });
      selectedProfileId = id;
      persistSavedProfiles(savedProfiles);
      render();
    });

    containerEl.querySelector('#h5-profile-select')?.addEventListener('change', (e) => {
      selectedProfileId = e.target.value;
      render();
    });

    containerEl.querySelector('#h5-restore-light')?.addEventListener('change', (e) => {
      restoreLight = e.target.checked;
    });

    containerEl.querySelector('#h5-restore-hall')?.addEventListener('change', (e) => {
      restoreHall = e.target.checked;
    });

    containerEl.querySelector('#h5-profile-apply')?.addEventListener('click', () => {
      const prof = savedProfiles.find((p) => p.id === selectedProfileId);
      if (!prof) return;
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      saveUndo(cfg, idx, restoreHall && Array.isArray(prof.hall) && prof.hall.length === 12, false);
      const replacement = cloneValue(prof.layer);
      if (!restoreLight) replacement.light = cloneValue(cfg.layers[idx].light);
      cfg.layers[idx] = replacement;
      store.set('config.layers', cfg.layers);
      if (restoreHall && Array.isArray(prof.hall) && prof.hall.length === 12) {
        store.set('config.hall', cloneValue(prof.hall));
      }
      render();
    });

    containerEl.querySelector('#h5-profile-update')?.addEventListener('click', () => {
      const idxP = savedProfiles.findIndex((p) => p.id === selectedProfileId);
      if (idxP < 0) return;
      const cfg = getConfig();
      const idx = currentLayerIdx(cfg);
      savedProfiles[idxP].layer = cloneValue(cfg.layers[idx]);
      savedProfiles[idxP].hall = cloneValue(cfg.hall);
      persistSavedProfiles(savedProfiles);
      render();
    });

    containerEl.querySelector('#h5-profile-delete')?.addEventListener('click', () => {
      savedProfiles = savedProfiles.filter((p) => p.id !== selectedProfileId);
      selectedProfileId = savedProfiles[0]?.id || '';
      persistSavedProfiles(savedProfiles);
      render();
    });
  }

  const onConn = (status) => {
    connState = status || { kind: null, connected: false };
    render();
  };
  const onDeviceEvent = (ev) => {
    if (!ev) return;
    if (ev.type === 'hid_write_status') {
      hidStatus = { state: ev.state || 'idle', message: ev.message || '' };
      render();
    } else if (ev.type === 'layer' && Number.isInteger(ev.layer)) {
      setActiveLayerIndex(ev.layer);
      render();
    }
  };
  const onSensor = (frame) => {
    lastSensorFrame = frame;
  };
  const onConfigChanged = () => {
    if (!suppressConfigRender) render();
  };

  const onProfilesChanged = () => {
    savedProfiles = loadSavedProfiles();
    render();
  };
  const onLayerChange = (ev) => {
    if (ev && Number.isInteger(ev.layer)) render();
  };

  store.on('conn:status', onConn);
  store.on('device:event', onDeviceEvent);
  store.on('sensor:frame', onSensor);
  store.on('config:changed', onConfigChanged);
  store.on('profiles:changed', onProfilesChanged);
  store.on('layer:change', onLayerChange);
  unsubscribers = [
    () => store.off('conn:status', onConn),
    () => store.off('device:event', onDeviceEvent),
    () => store.off('sensor:frame', onSensor),
    () => store.off('config:changed', onConfigChanged),
    () => store.off('profiles:changed', onProfilesChanged),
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
