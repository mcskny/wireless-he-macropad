/**
 * Wireless HE Studio — Config şeması, varsayılan değerler,
 * Mac uygulaması (Native.swift) uyumlu yedek dışa/içe aktarma ve
 * Firmware/tools/validate_studio_config.py ön doğrulama kuralları.
 */

export const KEY_COUNT = 12;
export const LAYER_COUNT = 4;
export const MAX_BACKUP_BYTES = 5_000_000;

/** 1 Kasım fiziksel ölçümüne göre sütun-sıralı KEY -> ham ADC kanal eşlemesi. */
export const TEST_CHANNEL_FOR_KEY = Object.freeze([1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11]);

/** Mac uygulamasındaki sayfa listesi (Native.swift MainView.pages). */
export const STUDIO_PAGES = Object.freeze([
  { id: 'Canlı test', icon: 'waveform', subtitle: '12 analog kanal · USB üzerinden gerçek zamanlı izleme' },
  { id: 'Katmanlar', icon: 'grid', subtitle: 'Dört katman için tuş ve encoder taslaklarını düzenle' },
  { id: 'Oyun profili', icon: 'gamepad', subtitle: 'Analog hareket için yön ve hız taslağı' },
  { id: 'Hall ayarları', icon: 'switch', subtitle: 'Seçili tuş için tetikleme davranışını planla' },
  { id: 'Aydınlatma', icon: 'sparkles', subtitle: 'NeoPixel ayarlarını ekran üzerinde önizle' },
  { id: 'Güç ve pil', icon: 'battery', subtitle: 'Hedef cihazın güç tercihlerini tasarla' },
  { id: 'Gelişmiş', icon: 'sliders', subtitle: 'SOCD, joystick ve makro taslakları' },
  { id: 'Özellikler', icon: 'cube', subtitle: 'Macropad’in parçalarını katman katman incele' },
]);

export const START_PAGE_NAMES = Object.freeze([
  'Canlı test',
  'Katmanlar',
  'Oyun profili',
  'Hall ayarları',
  'Aydınlatma',
  'Güç ve pil',
  'Gelişmiş',
]);

export const LEGACY_GAME_KEYS = Object.freeze([
  'game-w',
  'game-a',
  'game-s',
  'game-d',
  'game-deadzone',
  'game-run',
]);

export const VALID_HALL_MODES = Object.freeze(['Geleneksel', 'Rapid Trigger']);
export const VALID_KEY_BEHAVIOR_MODES = Object.freeze(['normal', 'twoStage']);
export const VALID_APPEARANCES = Object.freeze(['system', 'dark', 'light']);

export function createDefaultLightConfig() {
  return {
    effect: 'Sabit',
    color: '#A6F0CA',
    brightness: 60.0,
    speed: 50.0,
  };
}

export function createDefaultGameSettings() {
  return {
    enabled: false,
    forward: 4,
    left: 1,
    back: 5,
    right: 9,
    deadzone: 10.0,
    runPoint: 75.0,
  };
}

export function createDefaultSOCDSettings(enabled = false, a = 0, b = 1) {
  return {
    enabled,
    a,
    b,
  };
}

export function createDefaultKeyBehavior() {
  return {
    mode: 'normal',
    secondAction: '',
    secondPoint: 75.0,
  };
}

export function createDefaultLayerConfig(index = 0) {
  return {
    name: `Layer ${index + 1}`,
    keys: Array(KEY_COUNT).fill(''),
    left: '',
    right: '',
    push: '',
    light: createDefaultLightConfig(),
  };
}

export function createDefaultHallConfig() {
  return {
    mode: 'Geleneksel',
    point: 50.0,
    hysteresis: 5.0,
    press: 5.0,
    release: 5.0,
    min: 5.0,
    max: 95.0,
  };
}

export function createDefaultCal() {
  return {};
}

export function createDefaultConfig() {
  return {
    layers: Array.from({ length: LAYER_COUNT }, (_, i) => createDefaultLayerConfig(i)),
    hall: Array.from({ length: KEY_COUNT }, () => createDefaultHallConfig()),
    mode: 'Hibrit',
    idle: 15.0,
    brightness: 60.0,
    socd: false,
    socdA: 0,
    socdB: 1,
    joyXM: 0,
    joyXP: 0,
    joyYM: 0,
    joyYP: 0,
    macro: '',
    calibration: Array.from({ length: KEY_COUNT }, () => createDefaultCal()),
  };
}

function isPlainObject(v) {
  return v !== null && typeof v === 'object' && !Array.isArray(v);
}

function isFiniteNumber(v) {
  return typeof v === 'number' && Number.isFinite(v);
}

function inRange(v, min, max) {
  return isFiniteNumber(v) && v >= min && v <= max;
}

function isIntInRange(v, min, max) {
  return Number.isInteger(v) && v >= min && v <= max;
}

export function isHexColor(v) {
  return typeof v === 'string' && /^#[0-9A-Fa-f]{6}$/.test(v);
}

function isValidPermutation12(arr) {
  if (!Array.isArray(arr) || arr.length !== KEY_COUNT) return false;
  const seen = new Set();
  for (const x of arr) {
    if (!isIntInRange(x, 0, KEY_COUNT - 1) || seen.has(x)) return false;
    seen.add(x);
  }
  return seen.size === KEY_COUNT;
}

export function hallOK(h) {
  if (!isPlainObject(h)) return false;
  if (!VALID_HALL_MODES.includes(h.mode)) return false;
  return ['point', 'hysteresis', 'press', 'release', 'min', 'max'].every((k) => inRange(h[k], 0, 100));
}

function keyAssignmentOK(a) {
  if (a == null) return true;
  if (!isPlainObject(a)) return false;
  if (!isIntInRange(a.keyCode, 0, 255)) return false;
  if (a.modifiers != null && !isIntInRange(a.modifiers, 0, 255)) return false;
  if (a.label != null && typeof a.label !== 'string') return false;
  return true;
}

export function layerOK(l) {
  if (!isPlainObject(l)) return false;
  if (typeof l.name !== 'string') return false;
  if (!Array.isArray(l.keys) || l.keys.length !== KEY_COUNT || !l.keys.every((k) => typeof k === 'string')) {
    return false;
  }
  if (typeof l.left !== 'string' || typeof l.right !== 'string' || typeof l.push !== 'string') {
    return false;
  }
  const light = l.light;
  if (!isPlainObject(light)) return false;
  if (!inRange(light.brightness, 0, 100) || !inRange(light.speed, 1, 100) || !isHexColor(light.color)) {
    return false;
  }
  if (light.effectSpeeds != null) {
    if (!isPlainObject(light.effectSpeeds)) return false;
    if (!Object.values(light.effectSpeeds).every((v) => inRange(v, 1, 100))) return false;
  }
  if (l.keyBehaviors != null) {
    if (!Array.isArray(l.keyBehaviors) || l.keyBehaviors.length !== KEY_COUNT) return false;
    for (const b of l.keyBehaviors) {
      if (!isPlainObject(b)) return false;
      if (!VALID_KEY_BEHAVIOR_MODES.includes(b.mode) || !inRange(b.secondPoint, 1, 100)) return false;
      if (b.secondAction != null && typeof b.secondAction !== 'string') return false;
      if (!keyAssignmentOK(b.primaryKey) || !keyAssignmentOK(b.secondaryKey)) return false;
    }
  }
  if (l.socdSettings != null) {
    const s = l.socdSettings;
    if (!isPlainObject(s) || typeof s.enabled !== 'boolean') return false;
    if (!isIntInRange(s.a, 0, KEY_COUNT - 1) || !isIntInRange(s.b, 0, KEY_COUNT - 1)) return false;
    if (s.follows != null && !['ad', 'ws'].includes(s.follows)) return false;
  }
  if (l.game != null) {
    const g = l.game;
    if (!isPlainObject(g) || typeof g.enabled !== 'boolean') return false;
    if (g.kind != null && !['driving', 'flight'].includes(g.kind)) return false;
    if (g.managedRunKeys != null) {
      if (!Array.isArray(g.managedRunKeys) || g.managedRunKeys.length !== 4) return false;
      const set = new Set(g.managedRunKeys);
      if (set.size !== 4 || !g.managedRunKeys.every((k) => isIntInRange(k, 0, KEY_COUNT - 1))) return false;
    }
    if (![g.forward, g.left, g.back, g.right].every((k) => isIntInRange(k, 0, KEY_COUNT - 1))) return false;
    if (!inRange(g.deadzone, 0, 50) || !inRange(g.runPoint, 1, 100)) return false;
  }
  return true;
}

export function configOK(c) {
  if (!isPlainObject(c)) return false;
  if (c.lightingIdleCode != null && !isIntInRange(c.lightingIdleCode, 0, 4)) return false;
  if (c.testChannelMap != null && !isValidPermutation12(c.testChannelMap)) return false;
  if (c.responseCurves != null) {
    if (!Array.isArray(c.responseCurves) || c.responseCurves.length !== KEY_COUNT) return false;
    if (!c.responseCurves.every((v) => inRange(v, 0.4, 2.5))) return false;
  }
  if (!Array.isArray(c.layers) || c.layers.length !== LAYER_COUNT || !c.layers.every(layerOK)) return false;
  if (!Array.isArray(c.hall) || c.hall.length !== KEY_COUNT || !c.hall.every(hallOK)) return false;
  if (!Array.isArray(c.calibration) || c.calibration.length !== KEY_COUNT) return false;
  for (const cal of c.calibration) {
    if (!isPlainObject(cal)) return false;
    if (cal.free != null && !isIntInRange(cal.free, 0, 4095)) return false;
    if (cal.pressed != null && !isIntInRange(cal.pressed, 0, 4095)) return false;
  }
  if (!inRange(c.brightness, 0, 100) || !inRange(c.idle, 1, 240)) return false;
  if (!isIntInRange(c.socdA, 0, KEY_COUNT - 1) || !isIntInRange(c.socdB, 0, KEY_COUNT - 1)) return false;
  if (![c.joyXM, c.joyXP, c.joyYM, c.joyYP].every((v) => isIntInRange(v, 0, KEY_COUNT))) return false;
  if (typeof c.mode !== 'string' || typeof c.macro !== 'string' || typeof c.socd !== 'boolean') return false;
  return true;
}

/**
 * Mac AppDelegate.valid(_ b: StudioBackup) ile birebir yedek doğrulaması.
 */
export function validateBackup(b) {
  if (!isPlainObject(b)) return false;
  if (b.version !== 1) return false;
  if (!configOK(b.config)) return false;
  if (!Array.isArray(b.profiles) || b.profiles.length > 1000) return false;
  for (const p of b.profiles) {
    if (!isPlainObject(p) || typeof p.name !== 'string' || !layerOK(p.layer)) return false;
    if (p.hall != null && (!Array.isArray(p.hall) || p.hall.length !== KEY_COUNT || !p.hall.every(hallOK))) {
      return false;
    }
  }
  if (!isPlainObject(b.game)) return false;
  for (const key of ['game-w', 'game-a', 'game-s', 'game-d']) {
    if (key in b.game && !isIntInRange(b.game[key], 0, KEY_COUNT - 1)) return false;
  }
  for (const key of ['game-deadzone', 'game-run']) {
    if (key in b.game && !inRange(b.game[key], 0, 100)) return false;
  }
  if (!isPlainObject(b.preferences)) return false;
  if ('studio-appearance' in b.preferences && !VALID_APPEARANCES.includes(b.preferences['studio-appearance'])) {
    return false;
  }
  if ('studio-start-page' in b.preferences && !START_PAGE_NAMES.includes(b.preferences['studio-start-page'])) {
    return false;
  }
  if (b.customColors != null) {
    if (!Array.isArray(b.customColors) || b.customColors.length > 256) return false;
    if (!b.customColors.every(isHexColor)) return false;
  }
  return true;
}

/**
 * Firmware/tools/validate_studio_config.py -> inspect(backup) fonksiyonunun
 * birebir JavaScript uygulaması. Salt-okunur ön kontrol sonucunu döndürür.
 */
export function inspectStudioConfig(backup) {
  if (!isPlainObject(backup)) {
    throw new Error('Expected a JSON object');
  }
  const config = 'config' in backup ? backup.config : backup;
  if (!isPlainObject(config) || !Array.isArray(config.layers) || config.layers.length !== LAYER_COUNT) {
    throw new Error('Expected exactly four layers');
  }
  const issues = [];
  let accepted = 0;

  for (let idx = 0; idx < config.layers.length; idx++) {
    const layerNo = idx + 1;
    const layer = config.layers[idx];
    if (!isPlainObject(layer) || !Array.isArray(layer.keys) || layer.keys.length !== KEY_COUNT) {
      throw new Error(`Layer ${layerNo}: expected 12 key descriptions`);
    }
    let behaviors = layer.keyBehaviors;
    if (behaviors == null) {
      behaviors = Array.from({ length: KEY_COUNT }, () => ({}));
    }
    if (!Array.isArray(behaviors) || behaviors.length !== KEY_COUNT) {
      throw new Error(`Layer ${layerNo}: invalid key behavior array`);
    }
    for (let i = 0; i < KEY_COUNT; i++) {
      const label = layer.keys[i];
      const behavior = behaviors[i];
      if (typeof label !== 'string' || !isPlainObject(behavior)) {
        throw new Error(`Layer ${layerNo}, KEY ${i}: invalid entry`);
      }
      const pairs = [
        ['primaryKey', label],
        ['secondaryKey', behavior.secondAction == null ? '' : behavior.secondAction],
      ];
      for (const [field, description] of pairs) {
        if (typeof description !== 'string') {
          throw new Error(`Layer ${layerNo}, KEY ${i}: invalid description`);
        }
        const assignment = behavior[field] ?? null;
        if (!description && assignment === null) {
          continue;
        }
        const where = `Layer ${layerNo}, KEY ${i}, ${field}`;
        if (assignment === null) {
          issues.push(`${where}: description has no structured HID assignment`);
          continue;
        }
        if (!isPlainObject(assignment) || assignment.label !== description) {
          issues.push(`${where}: assignment does not match visible description`);
          continue;
        }
        const code = assignment.keyCode;
        const modifiers = assignment.modifiers;
        const validCode = Number.isInteger(code) && ((code >= 4 && code <= 0xA4) || (code >= 0xE0 && code <= 0xE7));
        const validMods = Number.isInteger(modifiers) && modifiers >= 0 && modifiers <= 255;
        if (!validCode || !validMods) {
          issues.push(`${where}: unsupported HID key or modifiers`);
          continue;
        }
        accepted += 1;
      }
    }
  }

  return {
    schema: 1,
    structured_keyboard_actions: accepted,
    unresolved: issues,
    device_write_supported: false,
    note: 'Read-only preflight; this is not a complete device configuration.',
  };
}

/**
 * Eksik alanları tamamlayarak güvenli bir Config nesnesi üretir;
 * temel dizi sayıları uyuşmazsa varsayılan yapıyı döndürür (Mac README kuralı).
 */
export function normalizeConfig(raw) {
  if (!isPlainObject(raw)) return createDefaultConfig();
  if (Array.isArray(raw.layers) && raw.layers.length > 0 && raw.layers.length !== LAYER_COUNT) {
    // Eski sürümün "Katman ekle/sil" düğmesiyle kaydedilmiş 1–8 katman: tüm ayarları sıfırlamak yerine
    // ilk 4 katmanı koru, eksikleri varsayılanla tamamla.
    const layers = raw.layers.slice(0, LAYER_COUNT);
    while (layers.length < LAYER_COUNT) layers.push(createDefaultLayerConfig(layers.length));
    raw = { ...raw, layers };
  }
  if (!Array.isArray(raw.layers) || raw.layers.length !== LAYER_COUNT) return createDefaultConfig();
  if (!Array.isArray(raw.hall) || raw.hall.length !== KEY_COUNT) return createDefaultConfig();
  if (!Array.isArray(raw.calibration) || raw.calibration.length !== KEY_COUNT) return createDefaultConfig();
  if (!configOK(raw)) return createDefaultConfig();
  return structuredClone(raw);
}

/**
 * Eski genel oyun ayarlarını (game-w/a/s/d/deadzone/run) katmanlara taşır
 * (Native.swift StudioModel.migrateLegacyGame birebir karşılığı).
 */
export function migrateLegacyGame(config, legacyGame = {}) {
  const baseGame = createDefaultGameSettings();
  if (isIntInRange(legacyGame['game-w'], 0, 11)) baseGame.forward = legacyGame['game-w'];
  if (isIntInRange(legacyGame['game-a'], 0, 11)) baseGame.left = legacyGame['game-a'];
  if (isIntInRange(legacyGame['game-s'], 0, 11)) baseGame.back = legacyGame['game-s'];
  if (isIntInRange(legacyGame['game-d'], 0, 11)) baseGame.right = legacyGame['game-d'];
  if (inRange(legacyGame['game-deadzone'], 0, 50)) baseGame.deadzone = legacyGame['game-deadzone'];
  if (inRange(legacyGame['game-run'], 1, 100)) baseGame.runPoint = legacyGame['game-run'];

  const next = structuredClone(config);
  for (const layer of next.layers) {
    if (layer.game == null) {
      layer.game = { ...baseGame };
    }
    if (layer.socdSettings == null) {
      layer.socdSettings = createDefaultSOCDSettings(next.socd, next.socdA, next.socdB);
    }
  }
  return next;
}

/** Swift JSONEncoder([.prettyPrinted, .sortedKeys]) uyumlu anahtar sıralama. */
export function sortKeysDeep(value) {
  if (Array.isArray(value)) {
    return value.map(sortKeysDeep);
  }
  if (isPlainObject(value)) {
    const sorted = {};
    for (const key of Object.keys(value).sort()) {
      if (value[key] !== undefined) {
        sorted[key] = sortKeysDeep(value[key]);
      }
    }
    return sorted;
  }
  return value;
}

export function stringifySortedJSON(value) {
  return JSON.stringify(sortKeysDeep(value), null, 2);
}

export function buildBackupPayload({
  config,
  profiles = [],
  game = {},
  preferences = {},
  customColors = [],
}) {
  const cleanPreferences = {};
  for (const key of ['studio-appearance', 'studio-start-page']) {
    if (typeof preferences[key] === 'string') {
      cleanPreferences[key] = preferences[key];
    }
  }
  const cleanGame = {};
  for (const key of LEGACY_GAME_KEYS) {
    if (isFiniteNumber(game[key])) {
      cleanGame[key] = game[key];
    }
  }
  return {
    version: 1,
    config: structuredClone(config),
    profiles: structuredClone(Array.isArray(profiles) ? profiles : []),
    game: cleanGame,
    preferences: cleanPreferences,
    customColors: Array.isArray(customColors) ? [...customColors] : [],
  };
}

export function parseBackupJSON(text) {
  if (typeof text !== 'string') {
    throw new Error('Yedek geçersiz veya desteklenmiyor.');
  }
  const byteLength = new TextEncoder().encode(text).length;
  if (byteLength >= MAX_BACKUP_BYTES) {
    throw new Error('Yedek dosyası çok büyük.');
  }
  let parsed;
  try {
    parsed = JSON.parse(text);
  } catch {
    throw new Error('JSON dosyası çözümlenemedi.');
  }
  if (!validateBackup(parsed)) {
    if (configOK(parsed)) {
      throw new Error('Bu dosya tam yedek (StudioBackup) değil, yalnızca Config taslağıdır.');
    }
    throw new Error('Yedek geçersiz veya desteklenmiyor.');
  }
  return parsed;
}

export function parseConfigJSON(text) {
  if (typeof text !== 'string') {
    throw new Error('Taslak dosyası geçersiz.');
  }
  const byteLength = new TextEncoder().encode(text).length;
  if (byteLength >= MAX_BACKUP_BYTES) {
    throw new Error('Dosya çok büyük.');
  }
  let parsed;
  try {
    parsed = JSON.parse(text);
  } catch {
    throw new Error('JSON dosyası çözümlenemedi.');
  }
  const candidate = isPlainObject(parsed) && parsed.version === 1 && isPlainObject(parsed.config)
    ? parsed.config
    : parsed;
  if (!configOK(candidate)) {
    throw new Error('Yapılandırma şeması geçersiz veya desteklenmiyor.');
  }
  return candidate;
}

export function triggerJSONDownload(filename, data) {
  const json = stringifySortedJSON(data);
  const blob = new Blob([json], { type: 'application/json' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
