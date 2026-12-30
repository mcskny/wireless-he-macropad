/**
 * Wireless HE Studio — Ortak durum deposu (CONTRACT.md).
 * API:
 *   store.get(path)
 *   store.set(path, value)
 *   store.on(event, fn) / store.off(event, fn) / store.emit(event, data)
 */

import {
  START_PAGE_NAMES,
  VALID_APPEARANCES,
  LEGACY_GAME_KEYS,
  buildBackupPayload,
  createDefaultConfig,
  migrateLegacyGame,
  normalizeConfig,
} from './config.js';

export const STORAGE_KEYS = Object.freeze({
  CONFIG: 'native-config-v1',
  LAYERS_PREFIX: 'native-layers-',
  LAYERS_ACTIVE: 'native-layers-active',
  PROFILES: 'native-layer-profiles-v1',
  CUSTOM_COLORS: 'custom-light-colors-v1',
  APPEARANCE: 'studio-appearance',
  START_PAGE: 'studio-start-page',
  VIEW_3D: 'studio-view-3d',
  LANGUAGE: 'studio-language',
  BLE_SLOT_1: 'ble-slot-name-1',
  BLE_SLOT_2: 'ble-slot-name-2',
  BLE_SLOT_3: 'ble-slot-name-3',
});

function createMemoryStorage() {
  const map = new Map();
  return {
    getItem(k) {
      return map.has(k) ? map.get(k) : null;
    },
    setItem(k, v) {
      map.set(k, String(v));
    },
    removeItem(k) {
      map.delete(k);
    },
  };
}

function resolveStorage(customStorage) {
  if (customStorage) return customStorage;
  try {
    if (typeof globalThis.localStorage !== 'undefined' && globalThis.localStorage) {
      const testKey = '__whe_test__';
      globalThis.localStorage.setItem(testKey, '1');
      globalThis.localStorage.removeItem(testKey);
      return globalThis.localStorage;
    }
  } catch {
    // Depolama engelliyse bellek içi yedek kullanılır.
  }
  return createMemoryStorage();
}

function readJSON(storage, key, fallback) {
  try {
    const raw = storage.getItem(key);
    if (raw == null) return fallback;
    return JSON.parse(raw);
  } catch {
    return fallback;
  }
}

function writeJSON(storage, key, value) {
  try {
    storage.setItem(key, JSON.stringify(value));
    return true;
  } catch {
    return false;
  }
}

const FORBIDDEN_PATH_KEYS = new Set(['__proto__', 'constructor', 'prototype']);

function getByPath(root, path) {
  if (!path) return root;
  const parts = String(path).split('.');
  let cur = root;
  for (const part of parts) {
    if (!part || FORBIDDEN_PATH_KEYS.has(part)) return undefined;
    if (cur == null || typeof cur !== 'object') return undefined;
    if (!Object.prototype.hasOwnProperty.call(cur, part)) return undefined;
    cur = cur[part];
  }
  return cur;
}

function setByPath(root, path, value) {
  const parts = String(path).split('.');
  if (parts.length === 0 || !parts[0]) return false;
  if (parts.some((part) => !part || FORBIDDEN_PATH_KEYS.has(part))) return false;
  let cur = root;
  for (let i = 0; i < parts.length - 1; i++) {
    const part = parts[i];
    if (!Object.prototype.hasOwnProperty.call(cur, part) || cur[part] == null || typeof cur[part] !== 'object') {
      const nextIsIndex = /^\d+$/.test(parts[i + 1]);
      cur[part] = nextIsIndex ? [] : {};
    }
    cur = cur[part];
  }
  const last = parts[parts.length - 1];
  cur[last] = value;
  return true;
}

export function createStore(customStorage) {
  const storage = resolveStorage(customStorage);
  const listeners = new Map();

  // Başlangıç yapılandırmasını Mac StudioModel.init() kurallarıyla yükle.
  const rawConfig = readJSON(storage, STORAGE_KEYS.CONFIG, null);
  let config = normalizeConfig(rawConfig);

  const storedBank = storage.getItem(STORAGE_KEYS.LAYERS_ACTIVE);
  let layerBank = storedBank === 'ble' ? 'ble' : 'espnow';

  for (const bank of ['ble', 'espnow']) {
    if (storage.getItem(STORAGE_KEYS.LAYERS_PREFIX + bank) == null) {
      writeJSON(storage, STORAGE_KEYS.LAYERS_PREFIX + bank, config.layers);
    }
  }
  const bankLayers = readJSON(storage, STORAGE_KEYS.LAYERS_PREFIX + layerBank, null);
  if (Array.isArray(bankLayers) && bankLayers.length === 4) {
    const candidate = { ...config, layers: bankLayers };
    config = normalizeConfig(candidate);
  }

  const legacyGame = {};
  for (const key of LEGACY_GAME_KEYS) {
    const rawVal = storage.getItem(key);
    if (rawVal != null) {
      const num = Number(rawVal);
      if (Number.isFinite(num)) legacyGame[key] = num;
    }
  }
  config = migrateLegacyGame(config, legacyGame);
  writeJSON(storage, STORAGE_KEYS.CONFIG, config);

  const rawAppearance = storage.getItem(STORAGE_KEYS.APPEARANCE);
  const appearance = VALID_APPEARANCES.includes(rawAppearance) ? rawAppearance : 'system';

  const rawStartPage = storage.getItem(STORAGE_KEYS.START_PAGE);
  const startPage = START_PAGE_NAMES.includes(rawStartPage) ? rawStartPage : 'Canlı test';

  const rawView3D = storage.getItem(STORAGE_KEYS.VIEW_3D);
  const view3D = rawView3D == null ? true : rawView3D !== 'false';

  const rawLang = storage.getItem(STORAGE_KEYS.LANGUAGE);
  const language = rawLang === 'en' ? 'en' : 'tr';

  const rawProfiles = readJSON(storage, STORAGE_KEYS.PROFILES, []);
  const profiles = Array.isArray(rawProfiles) ? rawProfiles : [];

  const rawColors = readJSON(storage, STORAGE_KEYS.CUSTOM_COLORS, []);
  const customColors = Array.isArray(rawColors) ? rawColors : [];

  const state = {
    config,
    page: startPage,
    layer: 0,
    selected: 4,
    layerBank,
    profiles,
    customColors,
    preferences: {
      'studio-appearance': appearance,
      'studio-start-page': startPage,
      'studio-view-3d': view3D,
      'studio-language': language,
    },
    bleSlots: [
      storage.getItem(STORAGE_KEYS.BLE_SLOT_1) || 'Cihaz 1',
      storage.getItem(STORAGE_KEYS.BLE_SLOT_2) || 'Cihaz 2',
      storage.getItem(STORAGE_KEYS.BLE_SLOT_3) || 'Cihaz 3',
    ],
    conn: {
      kind: null,
      connected: false,
      info: 'Cihaz bağlantısı bekleniyor',
    },
  };

  function persistConfig() {
    writeJSON(storage, STORAGE_KEYS.CONFIG, state.config);
    writeJSON(storage, STORAGE_KEYS.LAYERS_PREFIX + state.layerBank, state.config.layers);
  }

  function persistPreferences() {
    const prefs = state.preferences;
    storage.setItem(STORAGE_KEYS.APPEARANCE, prefs['studio-appearance'] || 'system');
    storage.setItem(STORAGE_KEYS.START_PAGE, prefs['studio-start-page'] || 'Canlı test');
    storage.setItem(STORAGE_KEYS.VIEW_3D, String(prefs['studio-view-3d'] !== false));
    storage.setItem(STORAGE_KEYS.LANGUAGE, prefs['studio-language'] === 'en' ? 'en' : 'tr');
  }

  function on(event, fn) {
    if (typeof fn !== 'function') return () => {};
    let set = listeners.get(event);
    if (!set) {
      set = new Set();
      listeners.set(event, set);
    }
    set.add(fn);
    return () => off(event, fn);
  }

  function off(event, fn) {
    const set = listeners.get(event);
    if (!set) return;
    set.delete(fn);
    if (set.size === 0) listeners.delete(event);
  }

  function emit(event, data) {
    if (event === 'conn:status' && data && typeof data === 'object') {
      state.conn = { ...data };
    }
    const set = listeners.get(event);
    if (!set) return;
    for (const fn of [...set]) {
      try {
        fn(data);
      } catch (err) {
        console.error(`[state] "${event}" dinleyicisinde hata:`, err);
      }
    }
  }

  function get(path) {
    return getByPath(state, path);
  }

  function set(path, value) {
    if (!path) return;
    const key = String(path);

    if (key === 'config') {
      state.config = normalizeConfig(value);
      persistConfig();
      emit('config:changed', { path: 'config' });
      return;
    }

    if (key.startsWith('config.')) {
      if (!setByPath(state, key, value)) return;
      persistConfig();
      emit('config:changed', { path: key });
      return;
    }

    if (key === 'page') {
      if (state.page === value) return;
      state.page = value;
      emit('page:change', { page: value });
      return;
    }

    if (key === 'profiles' || key.startsWith('profiles.')) {
      if (!setByPath(state, key, value)) return;
      writeJSON(storage, STORAGE_KEYS.PROFILES, state.profiles);
      emit('profiles:changed', { path: key });
      return;
    }

    if (key === 'customColors' || key.startsWith('customColors.')) {
      if (!setByPath(state, key, value)) return;
      writeJSON(storage, STORAGE_KEYS.CUSTOM_COLORS, state.customColors);
      emit('config:changed', { path: key });
      return;
    }

    if (key === 'preferences' || key.startsWith('preferences.')) {
      if (!setByPath(state, key, value)) return;
      persistPreferences();
      emit('preferences:changed', { path: key });
      return;
    }

    if (key === 'bleSlots' || key.startsWith('bleSlots.')) {
      if (!setByPath(state, key, value)) return;
      storage.setItem(STORAGE_KEYS.BLE_SLOT_1, state.bleSlots[0] || 'Cihaz 1');
      storage.setItem(STORAGE_KEYS.BLE_SLOT_2, state.bleSlots[1] || 'Cihaz 2');
      storage.setItem(STORAGE_KEYS.BLE_SLOT_3, state.bleSlots[2] || 'Cihaz 3');
      emit('preferences:changed', { path: key });
      return;
    }

    if (key === 'layerBank') {
      if (value !== 'ble' && value !== 'espnow') return;
      if (value === state.layerBank) return;
      writeJSON(storage, STORAGE_KEYS.LAYERS_PREFIX + state.layerBank, state.config.layers);
      state.layerBank = value;
      storage.setItem(STORAGE_KEYS.LAYERS_ACTIVE, value);
      const saved = readJSON(storage, STORAGE_KEYS.LAYERS_PREFIX + value, null);
      if (Array.isArray(saved) && saved.length === 4) {
        state.config = normalizeConfig({ ...state.config, layers: saved });
        writeJSON(storage, STORAGE_KEYS.CONFIG, state.config);
      }
      emit('config:changed', { path: 'config.layers' });
      return;
    }

    if (!setByPath(state, key, value)) return;
    if (key === 'layer' || key === 'selected') {
      emit(`${key}:change`, { [key]: value });
    }
  }

  function exportBackup() {
    const game = {};
    for (const k of LEGACY_GAME_KEYS) {
      const rawVal = storage.getItem(k);
      if (rawVal != null) {
        const num = Number(rawVal);
        if (Number.isFinite(num)) game[k] = num;
      }
    }
    return buildBackupPayload({
      config: state.config,
      profiles: state.profiles,
      game,
      preferences: state.preferences,
      customColors: state.customColors,
    });
  }

  function restoreBackup(backup) {
    state.profiles = Array.isArray(backup.profiles) ? structuredClone(backup.profiles) : [];
    writeJSON(storage, STORAGE_KEYS.PROFILES, state.profiles);

    for (const key of LEGACY_GAME_KEYS) {
      if (backup.game && typeof backup.game[key] === 'number') {
        storage.setItem(key, String(backup.game[key]));
      } else {
        storage.removeItem(key);
      }
    }

    let nextConfig = normalizeConfig(backup.config);
    nextConfig = migrateLegacyGame(nextConfig, backup.game || {});
    state.config = nextConfig;
    persistConfig();

    const nextAppearance = backup.preferences?.['studio-appearance'];
    if (VALID_APPEARANCES.includes(nextAppearance)) {
      state.preferences['studio-appearance'] = nextAppearance;
      storage.setItem(STORAGE_KEYS.APPEARANCE, nextAppearance);
    } else {
      state.preferences['studio-appearance'] = 'system';
      storage.removeItem(STORAGE_KEYS.APPEARANCE);
    }

    const nextStartPage = backup.preferences?.['studio-start-page'];
    if (START_PAGE_NAMES.includes(nextStartPage)) {
      state.preferences['studio-start-page'] = nextStartPage;
      storage.setItem(STORAGE_KEYS.START_PAGE, nextStartPage);
    } else {
      state.preferences['studio-start-page'] = 'Canlı test';
      storage.removeItem(STORAGE_KEYS.START_PAGE);
    }

    if (Array.isArray(backup.customColors)) {
      state.customColors = [...backup.customColors];
      writeJSON(storage, STORAGE_KEYS.CUSTOM_COLORS, state.customColors);
    }

    emit('config:changed', { path: 'config' });
    emit('profiles:changed', { path: 'profiles' });
    emit('preferences:changed', { path: 'preferences' });
  }

  function resetConfig() {
    state.config = migrateLegacyGame(createDefaultConfig(), {});
    persistConfig();
    emit('config:changed', { path: 'config' });
  }

  return {
    get,
    set,
    on,
    off,
    emit,
    exportBackup,
    restoreBackup,
    resetConfig,
  };
}

export const store = createStore();
