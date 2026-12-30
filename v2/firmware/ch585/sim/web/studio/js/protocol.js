/**
 * Wireless HE Studio — USB Seri ve BLE protokol kodlayıcı / çözümleyici.
 * Kaynak: mac_app/BLEStudio.swift, mac_app/Native.swift, server.py.
 * Tarayıcı API'lerine bağımlı değildir; Node.js testlerinde doğrudan çalışır.
 */

export const BAUD_RATE = 115200;

export const TEST_CHANNEL_FOR_KEY = [1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11];

export const BLE_SERVICE_UUID = 'c49b0001-6a38-46af-a8f1-2996df5a00a1';
export const BLE_COMMAND_CHAR_UUID = 'c49b0002-6a38-46af-a8f1-2996df5a00a1';
export const BLE_SLOTS_CHAR_UUID = 'c49b0003-6a38-46af-a8f1-2996df5a00a1';
export const BLE_DEVICE_NAME = 'Wireless HE';

// 2001-01-01T00:00:00Z (Apple reference date offset, server.py: 978307200 s)
export const APPLE_EPOCH_OFFSET_MS = 978307200000;

export const LIGHT_EFFECT_CODES = Object.freeze({
  'Kapalı': 0,
  'Sabit': 1,
  'Nefes': 2,
  'Dalga': 3,
  'Gökkuşağı': 4,
  'Kayan ışık': 5,
  'Tepkisel': 6,
  'Basılan yerden dalga': 7,
  'Starlight': 8,
  'Yılan': 9,
});

export const BRIDGE_DIAGNOSTIC_KEYS = Object.freeze([
  'rx',
  'invalid',
  'sequence_gaps',
  'restarts',
  'pending',
  'usb',
  'usb_drop',
]);

const UINT32_MAX = 0xffffffff;
const DECIMAL_RE = /^\d+$/;

function parseDecimalRange(token, min, max) {
  if (typeof token !== 'string' || !DECIMAL_RE.test(token)) return null;
  const n = Number(token);
  if (!Number.isSafeInteger(n) || n < min || n > max) return null;
  return n;
}

function clamp(value, min, max) {
  return Math.min(max, Math.max(min, value));
}

export function crc16CcittFalse(bytes) {
  let c = 0xffff;
  for (let i = 0; i < bytes.length; i++) {
    c ^= (bytes[i] & 0xff) << 8;
    for (let bit = 0; bit < 8; bit++) {
      c = (c & 0x8000) !== 0 ? ((c << 1) ^ 0x1021) & 0xffff : (c << 1) & 0xffff;
    }
  }
  return c;
}

export function bytesToHex(bytes) {
  let out = '';
  for (let i = 0; i < bytes.length; i++) {
    out += (bytes[i] & 0xff).toString(16).padStart(2, '0');
  }
  return out;
}

export function hexToBytes(hex) {
  if (typeof hex !== 'string' || hex.length % 2 !== 0 || !/^[0-9a-fA-F]*$/.test(hex)) {
    throw new Error('Geçersiz hex veri.');
  }
  const out = new Uint8Array(hex.length / 2);
  for (let i = 0; i < out.length; i++) {
    out[i] = parseInt(hex.slice(i * 2, i * 2 + 2), 16);
  }
  return out;
}

export function resolveChannelMap(testChannelMap) {
  if (!Array.isArray(testChannelMap) || testChannelMap.length !== 12) {
    return [...TEST_CHANNEL_FOR_KEY];
  }
  const seen = new Set();
  for (let i = 0; i < 12; i++) {
    const ch = testChannelMap[i];
    if (!Number.isInteger(ch) || ch < 0 || ch > 11 || seen.has(ch)) {
      return [...TEST_CHANNEL_FOR_KEY];
    }
    seen.add(ch);
  }
  return [...testChannelMap];
}

export function mapChannelsToKeys(adcValues, channelMap = TEST_CHANNEL_FOR_KEY) {
  if (!Array.isArray(adcValues) || adcValues.length !== 12) {
    throw new Error('12 elemanlı ADC dizisi gerekli.');
  }
  const map = resolveChannelMap(channelMap);
  const out = new Array(12);
  for (let key = 0; key < 12; key++) {
    out[key] = adcValues[map[key]];
  }
  return out;
}

/* -------------------------------------------------------------------------- */
/* USB Seri: Gelen satır çözümleyicileri (server.py birebir)                 */
/* -------------------------------------------------------------------------- */

export function parseSensorPacket(line) {
  if (typeof line !== 'string' || !line.startsWith('K,')) return null;
  const parts = line.split(',');
  let seq = null;
  let valueParts;
  if (parts.length === 14) {
    seq = parseDecimalRange(parts[1], 0, UINT32_MAX);
    if (seq === null) return null;
    valueParts = parts.slice(2);
  } else if (parts.length === 13) {
    valueParts = parts.slice(1);
  } else {
    return null;
  }
  const values = new Array(12);
  for (let i = 0; i < 12; i++) {
    const v = parseDecimalRange(valueParts[i], 0, 4095);
    if (v === null) return null;
    values[i] = v;
  }
  return { kind: 'sensor', seq, values };
}

export function parseBridgeDiagnostics(line) {
  if (typeof line !== 'string' || !line.startsWith('D,')) return null;
  const fields = line.split(',');
  if (fields.length !== BRIDGE_DIAGNOSTIC_KEYS.length + 1) return null;
  const result = {};
  for (let i = 1; i < fields.length; i++) {
    const eq = fields[i].indexOf('=');
    if (eq <= 0) return null;
    const key = fields[i].slice(0, eq);
    const valStr = fields[i].slice(eq + 1);
    if (!BRIDGE_DIAGNOSTIC_KEYS.includes(key) || Object.prototype.hasOwnProperty.call(result, key)) {
      return null;
    }
    const num = parseDecimalRange(valStr, 0, UINT32_MAX);
    if (num === null) return null;
    result[key] = num;
  }
  for (const key of BRIDGE_DIAGNOSTIC_KEYS) {
    if (!Object.prototype.hasOwnProperty.call(result, key)) return null;
  }
  return { kind: 'bridge_status', ...result };
}

export function parseRateStatus(line) {
  if (typeof line !== 'string' || !line.startsWith('P,')) return null;
  const parts = line.split(',');
  if (parts.length !== 11 && parts.length !== 12) return null;

  const epoch = parseDecimalRange(parts[1], 0, UINT32_MAX);
  const active = parseDecimalRange(parts[2], 0, 1);
  const app = parseDecimalRange(parts[3], 0, 1);
  const gate = parseDecimalRange(parts[4], 0, 1);
  const valid = parseDecimalRange(parts[5], 0, 1);
  const scans = parseDecimalRange(parts[6], 0, 65535);
  const sent = parseDecimalRange(parts[7], 0, 65535);
  const skipped = parseDecimalRange(parts[8], 0, 65535);
  const replaced = parseDecimalRange(parts[9], 0, 65535);
  const interval = parseDecimalRange(parts[10], 0, 65535);

  if (
    epoch === null ||
    active === null ||
    app === null ||
    gate === null ||
    valid === null ||
    scans === null ||
    sent === null ||
    skipped === null ||
    replaced === null ||
    interval === null
  ) {
    return null;
  }

  if (valid === 1 && (interval < 100 || interval > 10000)) {
    return null;
  }

  let gateOnUs = null;
  if (parts.length === 12) {
    gateOnUs = parseDecimalRange(parts[11], 0, 10002000);
    if (gateOnUs === null) return null;
    if (valid === 1 && gateOnUs > interval * 1000 + 2000) return null;
  }

  return {
    kind: 'rate_status',
    epoch,
    active: active === 1,
    app_open: app === 1,
    gate_enabled: gate === 1,
    stats_valid: valid === 1,
    scans,
    submitted: sent,
    skipped,
    replaced,
    interval_ms: interval,
    gate_on_us: gateOnUs,
  };
}

export function parseLayerStatus(line) {
  if (typeof line !== 'string' || !line.startsWith('L,')) return null;
  const parts = line.split(',');
  if (parts.length !== 3) return null;
  const layer = parseDecimalRange(parts[1], 0, 3);
  const pressed = parseDecimalRange(parts[2], 0, 1);
  if (layer === null || pressed === null) return null;
  return { kind: 'layer_status', layer, pressed: pressed === 1 };
}

export function parseCfgAck(line) {
  if (typeof line !== 'string' || !line.startsWith('R,CFG,')) return null;
  const parts = line.split(',');
  if (parts.length !== 6) return null;
  return {
    kind: 'cfg_ack',
    cmdKind: parts[2],
    tx: parts[3],
    arg: parts[4],
    status: parts[5],
    ok: parts[5] === 'OK',
  };
}

export function parseSerialLine(rawLine) {
  if (typeof rawLine !== 'string') return null;
  const line = rawLine.trim();
  if (!line) return null;
  if (line.startsWith('K,')) return parseSensorPacket(line);
  if (line.startsWith('R,CFG,')) return parseCfgAck(line);
  if (line.startsWith('L,')) return parseLayerStatus(line);
  if (line.startsWith('P,')) return parseRateStatus(line);
  if (line.startsWith('D,')) return parseBridgeDiagnostics(line);
  return null;
}

/* -------------------------------------------------------------------------- */
/* Aydınlatma profilleri (Native.swift syncLighting + server.py doğrulama)    */
/* -------------------------------------------------------------------------- */

export function resolveLightBaseEffect(effect) {
  if (effect === 'Derinliğe duyarlı') return 'Tepkisel';
  if (effect === 'Derinliğe duyarlı dalga') return 'Basılan yerden dalga';
  return effect || 'Sabit';
}

export function isLightColorful(light) {
  const base = resolveLightBaseEffect(light?.effect);
  switch (base) {
    case 'Kayan ışık':
      return Boolean(light?.rainbowSweep);
    case 'Basılan yerden dalga':
      return Boolean(light?.rainbowWave);
    case 'Tepkisel':
      return Boolean(light?.rainbowReactive);
    case 'Nefes':
      return Boolean(light?.rainbowBreath);
    case 'Dalga':
      return Boolean(light?.rainbowFlow);
    case 'Starlight':
      return true;
    case 'Yılan':
      return light?.rainbowSnake ?? true;
    default:
      return false;
  }
}

function parseHexColor(hex) {
  if (typeof hex !== 'string' || !/^#[0-9a-fA-F]{6}$/.test(hex)) return null;
  const n = parseInt(hex.slice(1), 16);
  return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
}

export function buildLightingProfiles(config) {
  const layers = config?.layers;
  if (!Array.isArray(layers) || layers.length !== 4) {
    throw new Error('Aydınlatma için 4 katman gerekli.');
  }
  const idleCode =
    Number.isInteger(config?.lightingIdleCode) &&
    config.lightingIdleCode >= 0 &&
    config.lightingIdleCode <= 4
      ? config.lightingIdleCode
      : 0;
  const globalBrightness = Number.isFinite(config?.brightness) ? config.brightness : 100;

  const profiles = [];
  for (let i = 0; i < 4; i++) {
    const light = layers[i]?.light ?? {};
    const baseEffect = resolveLightBaseEffect(light.effect);
    const effect = LIGHT_EFFECT_CODES[baseEffect];
    if (effect === undefined) {
      throw new Error(`Desteklenmeyen aydınlatma efekti: ${baseEffect}`);
    }
    const rgb = parseHexColor(light.color ?? '#A6F0CA');
    if (!rgb) {
      throw new Error(`Geçersiz renk değeri: ${light.color}`);
    }
    const colorful = isLightColorful(light);
    const sweepTurn = baseEffect === 'Kayan ışık' && colorful && light.sweepColorStyle === 'tur';
    const flags = (colorful ? 1 : 0) + (sweepTurn ? 4 : 0) + (idleCode << 3);
    const layerBrightness = Number.isFinite(light.brightness) ? light.brightness : 60;
    const brightness = Math.round(clamp(Math.min(globalBrightness, layerBrightness), 0, 100));
    const speed = Math.round(clamp(Number.isFinite(light.speed) ? light.speed : 50, 1, 100));
    profiles.push([effect, rgb[0], rgb[1], rgb[2], brightness, speed, flags]);
  }
  return profiles;
}

export function validateLightingProfiles(profiles) {
  if (!Array.isArray(profiles) || profiles.length !== 4) {
    throw new Error('Aydınlatma profilleri 4 satır olmalıdır.');
  }
  for (const row of profiles) {
    if (!Array.isArray(row) || row.length !== 7) {
      throw new Error('Her aydınlatma satırı 7 bayt olmalıdır.');
    }
    for (const v of row) {
      if (!Number.isInteger(v) || v < 0 || v > 255) {
        throw new Error('Aydınlatma baytları 0–255 arası tam sayı olmalıdır.');
      }
    }
    const [effect, , , , brightness, speed, flags] = row;
    if (
      effect > 9 ||
      brightness > 100 ||
      speed < 1 ||
      speed > 100 ||
      (flags & ~0x3d) !== 0 ||
      ((flags >> 3) & 7) > 4 ||
      ((flags & 4) !== 0 && effect !== 5)
    ) {
      throw new Error('Aydınlatma profili değer sınırları geçersiz.');
    }
  }
  return true;
}

/* -------------------------------------------------------------------------- */
/* USB Seri: Giden komut kodlayıcıları (server.py birebir)                    */
/* -------------------------------------------------------------------------- */

export function encodeAppHeartbeat(open = true) {
  return `APP,${open ? 1 : 0}\n`;
}

export function encodeSerialLighting(profiles, nowMs = Date.now()) {
  validateLightingProfiles(profiles);
  const flat = new Uint8Array(28);
  let idx = 0;
  for (let r = 0; r < 4; r++) {
    for (let c = 0; c < 7; c++) {
      flat[idx++] = profiles[r][c];
    }
  }
  const referenceMs = Math.trunc(nowMs - APPLE_EPOCH_OFFSET_MS);
  return `LIGHT,${bytesToHex(flat)},${referenceMs}\n`;
}

export function encodeSerialLightControl(payload) {
  if (!payload || typeof payload !== 'object') {
    throw new Error('Geçersiz ışık kontrol yükü.');
  }
  const { kind, layer, key, id } = payload;
  if (!Number.isInteger(layer) || layer < 0 || layer >= 4) {
    throw new Error('Geçersiz katman indeksi (0–3).');
  }
  if (kind === 'layer') {
    return `CTRL,1,${layer},${layer},0\n`;
  }
  if (kind !== 'hit' && kind !== 'physical_hit') {
    throw new Error('Geçersiz ışık kontrol türü.');
  }
  if (!Number.isInteger(key) || key < 0 || key >= 12) {
    throw new Error('Geçersiz tuş indeksi (0–11).');
  }
  if (!Number.isInteger(id) || id <= 0 || id > UINT32_MAX) {
    throw new Error('Geçersiz olay kimliği.');
  }
  const code = kind === 'physical_hit' ? 3 : 2;
  return `CTRL,${code},${key},${layer},${id}\n`;
}

export function randomCfgTx() {
  if (typeof globalThis.crypto?.getRandomValues === 'function') {
    const buf = new Uint32Array(1);
    globalThis.crypto.getRandomValues(buf);
    return (buf[0] % 2147483646) + 1;
  }
  return Math.floor(Math.random() * 2147483646) + 1;
}

export function buildSerialCfgCommands({ layer = null, data, tx = randomCfgTx() }) {
  const bytes = data instanceof Uint8Array ? data : typeof data === 'string' ? hexToBytes(data) : new Uint8Array(data);
  if (!Number.isInteger(tx) || tx <= 0 || tx > 2147483646) {
    throw new Error('Geçersiz CFG işlem kimliği.');
  }

  let chunkStart;
  let count;
  const commands = [];

  if (layer === null || layer === undefined) {
    if (bytes.length !== 768) {
      throw new Error('Tüm katmanlar için 768 bayt profil gerekli.');
    }
    chunkStart = 0;
    count = 16;
    commands.push({ line: `CFG,B2,${tx}\n`, expectedAck: ['B', String(tx), '0'] });
  } else {
    if (!Number.isInteger(layer) || layer < 0 || layer >= 4 || bytes.length !== 192) {
      throw new Error('Tek katman için 0–3 arası indeks ve 192 bayt profil gerekli.');
    }
    chunkStart = layer * 4;
    count = 4;
    commands.push({ line: `CFG,L2,${tx},${layer}\n`, expectedAck: ['L', String(tx), String(layer)] });
  }

  for (let part = 0; part < count; part++) {
    const index = chunkStart + part;
    const chunk = bytes.subarray(part * 48, (part + 1) * 48);
    commands.push({
      line: `CFG,D,${tx},${index},${bytesToHex(chunk)}\n`,
      expectedAck: ['D', String(tx), String(index)],
    });
  }

  const crc = crc16CcittFalse(bytes);
  commands.push({
    line: `CFG,C,${tx},${crc}\n`,
    expectedAck: ['C', String(tx), '0'],
  });

  return { tx, layer: layer ?? null, commands };
}

/* -------------------------------------------------------------------------- */
/* Katman -> 192 bayt HID/Hall/SOCD ikili kodlama (Native.swift birebir)      */
/* -------------------------------------------------------------------------- */

export const HID_MEDIA_CODES = Object.freeze({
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
});

const STANDARD_SHORTCUTS = Object.freeze({
  'Geri al': [29, 8],
  'Kaydet': [22, 8],
  'Spotlight': [44, 8],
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
});

const CUSTOM_PRESET_ACTIONS = Object.freeze({
  'OBS Studio': ['Sahne 1', 'Sahne 2', 'Sahne 3', 'Mikrofon aç/kapat', 'Kamera aç/kapat', 'Masaüstü sesi', 'Yayın başlat', 'Yayın durdur', 'Kayıt başlat/durdur', 'Geçiş', 'Stüdyo modu', 'İşaretleyici'],
  'Minecraft': ['Etkileşim'],
  'FPS': ['Yetenek 1', 'Yetenek 2', 'Eğil', 'Zıpla', 'Koş', 'Yeniden doldur', 'Etkileşim', 'Harita'],
  'Euro Truck Simulator 2': ['Korna', 'Kamera', 'Sol sinyal', 'Dörtlü', 'Sağ sinyal', 'Far', 'Park freni', 'Silecek'],
  'Assetto Corsa': ['Debriyaj', 'El freni', 'Kamera', 'ABS', 'Çekiş kontrolü', 'Yeniden başlat'],
  'Fusion 360': ['Çizim', 'Döndürerek oluştur', 'Birleştir', 'Görünümü sıfırla'],
  'Discord': ['Bas-konuş', 'Bildirimler', 'Kamera aç/kapat', 'Ekran paylaşımı', 'Görüşmeden ayrıl'],
  'DaVinci Resolve': ['Yakınlaştır −', 'Yakınlaştır +'],
  'Microsoft Flight Simulator': ['İniş takımı', 'Kamera', 'Fren', 'Kanatçık azalt', 'Kanatçık artır', 'Motor gücü −', 'Motor gücü +', 'Pilot görünümü'],
  'Farming Simulator': ['Araç değiştir', 'Kamera', 'Alet kaldır', 'Alet aç/kapat', 'Alet indir', 'Motor', 'Araç seç', 'Harita'],
});

const PRESET_SHORTCUTS = Object.freeze({
  'Minecraft': { 'Envanter': [8, 0], 'Zıpla': [44, 0], 'Eğil': [225, 0], 'Koş': [224, 0], 'Eşya 1': [30, 0], 'Eşya 2': [31, 0], 'Eşya 3': [32, 0] },
  'Assetto Corsa': { 'Vites küçült': [224, 0], 'Vites büyüt': [44, 0] },
  'Photoshop': { 'Katman ekle': [17, 10] },
  'Fusion 360': { 'Ekstrüzyon': [8, 0], 'Taşı': [16, 0], 'Ölç': [12, 0], 'Dikdörtgen': [21, 0], 'Çember': [6, 0], 'Çizgi': [15, 0] },
  'DaVinci Resolve': { 'Oynat / Duraklat': [44, 0], 'İleri al': [15, 0], 'Kes': [5, 0], 'Böl': [49, 8], 'Seçim aracı': [4, 0], 'Önceki işaret': [82, 2], 'İşaret ekle': [16, 0], 'Sonraki işaret': [81, 2] },
  'Spotify': { 'Karıştır': [22, 4], 'Tekrar': [21, 4], 'Beğen': [5, 6], 'Çalma listesi': [30, 6], 'Arama': [14, 8], 'Kitaplık': [39, 6] },
  'Discord': { 'Mikrofon aç/kapat': [16, 10], 'Kulaklık aç/kapat': [7, 10], 'Önceki kanal': [82, 4], 'Sonraki kanal': [81, 4] },
});

const SUPPORTED_HID_KEYCODES = new Set([
  4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
  30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
  40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 51, 52, 53, 54, 55, 56, 57,
  58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 74, 75, 76, 77, 78, 79, 80, 81, 82,
  224, 225, 226, 227, 228, 229, 230, 231,
]);

const NAMED_HID_KEYS = Object.freeze({
  TAB: 43, SPACE: 44, ENTER: 40, ESC: 41, SHIFT: 225, CTRL: 224, OPTION: 226, CMD: 227,
  F1: 58, F2: 59, F3: 60, F4: 61, F5: 62, F6: 63, F7: 64, F8: 65, F9: 66, F10: 67, F11: 68, F12: 69,
});

function resolveShortcutLabel(label) {
  if (typeof label !== 'string' || !label) return null;
  if (STANDARD_SHORTCUTS[label]) {
    return STANDARD_SHORTCUTS[label];
  }
  const parts = label.split(' · ');
  if (parts.length !== 2) return null;
  const tokens = parts[1].split(' ').filter(Boolean);
  if (tokens.length === 0) return null;
  const name = tokens[tokens.length - 1];
  let modifiers = 0;
  for (let i = 0; i < tokens.length - 1; i++) {
    switch (tokens[i].toLowerCase()) {
      case 'cmd': modifiers |= 8; break;
      case 'shift': modifiers |= 2; break;
      case 'ctrl': modifiers |= 1; break;
      case 'option': modifiers |= 4; break;
      default: return null;
    }
  }
  const upper = name.toUpperCase();
  if (NAMED_HID_KEYS[upper] !== undefined) {
    return [NAMED_HID_KEYS[upper], modifiers];
  }
  if (upper.length === 1) {
    const code = upper.charCodeAt(0);
    if (code >= 65 && code <= 90) return [code - 65 + 4, modifiers];
    if (code >= 49 && code <= 57) return [code - 49 + 30, modifiers];
    if (upper === '0') return [39, modifiers];
  }
  return null;
}

function resolvePresetKey(label, profile) {
  const byProfile = PRESET_SHORTCUTS[profile];
  if (byProfile && byProfile[label]) return byProfile[label];
  const customList = CUSTOM_PRESET_ACTIONS[profile];
  if (customList) {
    const idx = customList.indexOf(label);
    if (idx >= 0 && idx < 12) return [58 + idx, 0x07];
  }
  return null;
}

export function resolveHidAssignment(explicit, label, profile = '') {
  if (explicit && explicit.label === label && Number.isInteger(explicit.keyCode) && Number.isInteger(explicit.modifiers)) {
    return [explicit.keyCode & 0xff, explicit.modifiers & 0xff];
  }
  const preset = resolvePresetKey(label, profile);
  if (!preset && HID_MEDIA_CODES[label] !== undefined) {
    return [HID_MEDIA_CODES[label], 0];
  }
  const resolved = resolveShortcutLabel(label) ?? preset;
  if (!resolved) return null;
  const [usage, mods] = resolved;
  if (!SUPPORTED_HID_KEYCODES.has(usage)) return null;
  return [usage, mods];
}

export function encodeLayerProfile(layerIndex, config) {
  if (!Number.isInteger(layerIndex) || layerIndex < 0 || layerIndex >= 4) {
    return { ok: false, error: 'Geçersiz katman indeksi.' };
  }
  const layerConfig = config?.layers?.[layerIndex];
  if (!layerConfig || !Array.isArray(layerConfig.keys) || layerConfig.keys.length !== 12) {
    return { ok: false, error: `Layer ${layerIndex + 1}: eksik katman verisi.` };
  }
  const channelMap = resolveChannelMap(config?.testChannelMap);
  const bytes = new Uint8Array(12 * 16);
  const behaviors =
    Array.isArray(layerConfig.keyBehaviors) && layerConfig.keyBehaviors.length === 12
      ? layerConfig.keyBehaviors
      : Array.from({ length: 12 }, () => ({ mode: 'normal', secondAction: '', secondPoint: 75 }));
  const taskProfile = layerConfig.presetID ?? layerConfig.name ?? '';

  for (let key = 0; key < 12; key++) {
    const label = layerConfig.keys[key] ?? '';
    const behavior = behaviors[key] ?? {};
    if (!label) {
      if (behavior.mode === 'twoStage' && behavior.secondAction) {
        return { ok: false, error: `Layer ${layerIndex + 1}, KEY ${key}: önce birinci görevi seç.` };
      }
      continue;
    }

    const first = resolveHidAssignment(behavior.primaryKey, label, taskProfile);
    if (!first) {
      return {
        ok: false,
        error: `Layer ${layerIndex + 1}, KEY ${key}: ‘${label}’ USB tuş görevi olarak desteklenmiyor. Klavye veya medya görevi seç.`,
      };
    }

    const channel = channelMap[key];
    const cal = config?.calibration?.[channel] ?? {};
    const hall = config?.hall?.[key] ?? {};

    if (hall.mode !== 'Geleneksel' && hall.mode !== 'Rapid Trigger') {
      return { ok: false, error: `KEY ${key}: desteklenmeyen tetikleme modu.` };
    }
    const free = cal.free;
    const pressed = cal.pressed;
    if (
      !Number.isInteger(free) ||
      !Number.isInteger(pressed) ||
      free < 0 ||
      free > 4095 ||
      pressed < 0 ||
      pressed > 4095 ||
      Math.abs(free - pressed) < 30
    ) {
      return {
        ok: false,
        error: `Layer ${layerIndex + 1}, KEY ${key}: serbest ve tam basılı kalibrasyonunu yap.`,
      };
    }

    const point = Math.round(hall.point);
    const hyst = Math.round(hall.hysteresis);
    if (!Number.isFinite(point) || point < 1 || point > 100 || !Number.isFinite(hyst) || hyst < 0 || hyst >= point) {
      return { ok: false, error: `KEY ${key}: tetikleme eşiğini ve histerezisi kontrol et.` };
    }

    let second = [0, 0];
    let point2 = 0;
    if (behavior.mode === 'twoStage') {
      const a = behavior.secondAction ? resolveHidAssignment(behavior.secondaryKey, behavior.secondAction, taskProfile) : null;
      if (!a) {
        return { ok: false, error: `Layer ${layerIndex + 1}, KEY ${key}: ikinci kademe için desteklenen bir görev seç.` };
      }
      second = a;
      point2 = Math.round(behavior.secondPoint);
      if (!Number.isFinite(point2) || point2 <= point || point2 > 100) {
        return { ok: false, error: `Layer ${layerIndex + 1}, KEY ${key}: ikinci eşik ilk eşikten yüksek olmalı.` };
      }
    }

    let flags = 0;
    let rt = [0, 0, 0, 0];
    if (hall.mode === 'Rapid Trigger') {
      const press = Math.round(hall.press);
      const release = Math.round(hall.release);
      const minimum = Math.round(hall.min);
      const maximum = Math.round(hall.max);
      if (
        press < 1 || press > 100 ||
        release < 1 || release > 100 ||
        minimum < 0 || minimum > 100 ||
        maximum < 0 || maximum > 100 ||
        minimum >= maximum
      ) {
        return { ok: false, error: `KEY ${key}: Rapid Trigger hassasiyetlerini ve sınırlarını kontrol et.` };
      }
      flags = 0x40;
      rt = [press, release, minimum, maximum];
    }

    const offset = channel * 16;
    bytes.set(
      [
        free & 0xff, (free >> 8) & 0xff,
        pressed & 0xff, (pressed >> 8) & 0xff,
        first[0], first[1],
        point, hyst,
        second[0], second[1],
        point2, flags,
        rt[0], rt[1], rt[2], rt[3],
      ],
      offset
    );
  }

  const socd = layerConfig.socdSettings;
  if (socd && socd.enabled) {
    if (!Number.isInteger(socd.a) || !Number.isInteger(socd.b) || socd.a < 0 || socd.a >= 12 || socd.b < 0 || socd.b >= 12 || socd.a === socd.b) {
      return { ok: false, error: `Layer ${layerIndex + 1}: SOCD için iki farklı tuş seç.` };
    }
    const a = channelMap[socd.a];
    const b = channelMap[socd.b];
    if (bytes[a * 16 + 4] === 0 || bytes[b * 16 + 4] === 0) {
      return { ok: false, error: `Layer ${layerIndex + 1}: SOCD tuşlarının ikisine de görev ata.` };
    }
    bytes[a * 16 + 11] |= 0x80 | b;
    bytes[b * 16 + 11] |= 0x80 | a;
  }

  return { ok: true, layer: layerIndex, bytes };
}

export function encodeAllLayerProfiles(config) {
  const out = new Uint8Array(768);
  for (let layer = 0; layer < 4; layer++) {
    const res = encodeLayerProfile(layer, config);
    if (!res.ok) return res;
    out.set(res.bytes, layer * 192);
  }
  return { ok: true, bytes: out };
}

export function decodeLayerProfile(bytes) {
  if (!(bytes instanceof Uint8Array) || bytes.length !== 192) {
    throw new Error('192 bayt katman profili gerekli.');
  }
  const channels = [];
  for (let ch = 0; ch < 12; ch++) {
    const o = ch * 16;
    const flags = bytes[o + 11];
    channels.push({
      channel: ch,
      free: bytes[o] | (bytes[o + 1] << 8),
      pressed: bytes[o + 2] | (bytes[o + 3] << 8),
      firstKeyCode: bytes[o + 4],
      firstModifiers: bytes[o + 5],
      point: bytes[o + 6],
      hysteresis: bytes[o + 7],
      secondKeyCode: bytes[o + 8],
      secondModifiers: bytes[o + 9],
      secondPoint: bytes[o + 10],
      flags,
      rapidTrigger: (flags & 0x40) !== 0,
      socdEnabled: (flags & 0x80) !== 0,
      socdPartnerChannel: (flags & 0x80) !== 0 ? (flags & 0x0f) : null,
      rtPress: bytes[o + 12],
      rtRelease: bytes[o + 13],
      rtMin: bytes[o + 14],
      rtMax: bytes[o + 15],
    });
  }
  return channels;
}

/* -------------------------------------------------------------------------- */
/* BLE paket kodlayıcı / çözümleyici (BLEStudio.swift birebir)                 */
/* -------------------------------------------------------------------------- */

export class BleSequenceCounter {
  constructor(initial = 0) {
    this.value = initial & 0xffff;
  }
  next() {
    this.value = (this.value + 1) & 0xffff;
    if (this.value === 0) this.value = 1;
    return this.value;
  }
}

export function parseBleSlots(raw) {
  const bytes =
    raw instanceof DataView
      ? new Uint8Array(raw.buffer, raw.byteOffset, raw.byteLength)
      : raw instanceof Uint8Array
        ? raw
        : new Uint8Array(raw);
  if (bytes.length !== 4 || bytes[0] !== 1) return null;
  return {
    kind: 'ble_slots',
    index: bytes[1],
    mask: bytes[2],
    layer: bytes[3],
  };
}

export function encodeBleCommandFrame(op, layer, payload, seq) {
  if (!Number.isInteger(layer) || layer < 0 || layer > 255) {
    throw new Error('Geçersiz BLE katman değeri.');
  }
  if (!Array.isArray(payload) && !(payload instanceof Uint8Array)) {
    throw new Error('BLE yükü dizi olmalıdır.');
  }
  const frame = new Uint8Array(6 + payload.length + 2);
  frame[0] = 87; // 'W'
  frame[1] = 1;
  frame[2] = op & 0xff;
  frame[3] = layer & 0xff;
  frame[4] = seq & 0xff;
  frame[5] = (seq >> 8) & 0xff;
  for (let i = 0; i < payload.length; i++) {
    frame[6 + i] = payload[i] & 0xff;
  }
  const crc = crc16CcittFalse(frame.subarray(0, 6 + payload.length));
  frame[6 + payload.length] = crc & 0xff;
  frame[7 + payload.length] = (crc >> 8) & 0xff;
  return frame;
}

export function encodeBleSelectLayer(layer, seq) {
  if (!Number.isInteger(layer) || layer < 0 || layer >= 4) {
    throw new Error('BLE katman seçimi 0–3 olmalıdır.');
  }
  return [encodeBleCommandFrame(1, layer, [0, 0, 0, 0, 0, 0, 0], seq)];
}

export function encodeBleLights(profiles, nextSeq) {
  if (
    !Array.isArray(profiles) ||
    profiles.length !== 4 ||
    !profiles.every((row) => Array.isArray(row) && row.length === 7 && row.every((v) => Number.isInteger(v) && v >= 0 && v <= 255))
  ) {
    throw new Error('BLE aydınlatma profilleri 4×7 bayt olmalıdır.');
  }
  const getSeq = typeof nextSeq === 'function' ? nextSeq : () => nextSeq.next();
  return profiles.map((row, layer) => encodeBleCommandFrame(2, layer, row, getSeq()));
}

export function encodeBleWriteLayer(layer, bytes, tx) {
  if (!Number.isInteger(layer) || layer < 0 || layer >= 4) {
    throw new Error('BLE katman yazımı için 0–3 arası indeks gerekli.');
  }
  if (!(bytes instanceof Uint8Array) || bytes.length !== 192) {
    throw new Error('BLE katman yazımı için 192 bayt gerekli.');
  }
  const lo = tx & 0xff;
  const hi = (tx >> 8) & 0xff;
  const frames = [new Uint8Array([0x10, lo, hi, layer & 0xff])];
  for (let i = 0; i < 24; i++) {
    const chunk = new Uint8Array(12);
    chunk[0] = 0x11;
    chunk[1] = lo;
    chunk[2] = hi;
    chunk[3] = i;
    chunk.set(bytes.subarray(i * 8, i * 8 + 8), 4);
    frames.push(chunk);
  }
  const crc = crc16CcittFalse(bytes);
  frames.push(new Uint8Array([0x12, lo, hi, crc & 0xff, (crc >> 8) & 0xff]));
  return frames;
}

/* -------------------------------------------------------------------------- */
/* Sürüş köprüsü UDP paketi (Native.swift DrivingBridge referansı)            */
/* -------------------------------------------------------------------------- */

export function encodeDrivingPacket({ steering = 0, throttle = 0, brake = 0 } = {}) {
  const axis = (v) => Math.max(-32767, Math.min(32767, Math.round(v * 32767)));
  const pedal = (v) => Math.max(-32768, Math.min(32767, Math.round(-32768 + clamp(v, 0, 1) * 65535)));
  const buf = new Uint8Array(10);
  buf[0] = 87; buf[1] = 72; buf[2] = 69; buf[3] = 49; // "WHE1"
  const view = new DataView(buf.buffer);
  view.setInt16(4, axis(steering), true);
  view.setInt16(6, pedal(throttle), true);
  view.setInt16(8, pedal(brake), true);
  return buf;
}
