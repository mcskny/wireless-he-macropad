/**
 * Wireless HE Studio — Web Bluetooth API sürücüsü.
 * v1 (ESP32-C6 BLEStudio.swift) ve v2 (CH585M Studio Control GATT) uyumlu,
 * tek-gözlü birleştirme (coalescing) kuyruklu.
 */

import {
  BLE_COMMAND_CHAR_UUID,
  BLE_DEVICE_NAME,
  BLE_SERVICE_UUID,
  BLE_SLOTS_CHAR_UUID,
  BleSequenceCounter,
  V2_BLE_CTRL_CHAR_UUID,
  V2_BLE_SERVICE_UUID,
  V2_BLE_STATUS_CHAR_UUID,
  V2_HALL_PROFILE_SIZE,
  V2_STUDIO_CTRL,
  V2_STUDIO_OP,
  encodeBleLights,
  encodeBleSelectLayer,
  encodeBleWriteLayer,
  encodeV2ProfileChunks,
  encodeV2ProtoCtrlFrame,
  parseBleSlots,
  v1EffectToV2RgbMode,
} from './protocol.js';

export function isBleSupported() {
  return typeof navigator !== 'undefined' && 'bluetooth' in navigator;
}

export class BleTransport {
  constructor(handlers = {}) {
    this.handlers = handlers;
    this.device = null;
    this.server = null;
    this.commandChar = null;
    this.slotsChar = null;
    this.statusChar = null;
    this.protocolVersion = null; // 'v1' | 'v2' | null
    this.connected = false;
    this._seq = new BleSequenceCounter(0);
    this._batchID = 0;
    this._inFlight = false;
    this._writingLayer = false;
    this._slotsTimer = null;
    this._activeLayer = 0;

    // İnceleme #5: tek-gözlü birleştirme (coalescing) kuyruğu
    this._pendingLayer = null;
    this._pendingLights = null;
    this._pendingLayerResolvers = [];
    this._pendingLightsResolvers = [];
    this._draining = false;

    this._onGattDisconnected = () => {
      this._reset('BLE bağlantısı kesildi');
    };
    this._onSlotsChanged = (ev) => {
      const value = ev?.target?.value;
      if (value) this._emitSlots(value);
    };
    this._onV2StatusChanged = (ev) => {
      const value = ev?.target?.value;
      if (!value) return;
      const bytes =
        value instanceof DataView
          ? new Uint8Array(value.buffer, value.byteOffset, value.byteLength)
          : new Uint8Array(value);
      if (bytes.length >= 4 && bytes[0] === 0x01) {
        const txId = bytes[1] | (bytes[2] << 8);
        const status = bytes[3];
        this.handlers.onV2Ack?.({ txId, status, ok: status === 0 });
      }
    };
  }

  get ready() {
    return Boolean(this.connected && this.device?.gatt?.connected && this.commandChar);
  }

  get deviceLabel() {
    return this.device?.name || (this.protocolVersion === 'v2' ? 'Macropad v2' : BLE_DEVICE_NAME);
  }

  async connect() {
    if (!isBleSupported()) {
      throw new Error('Bu tarayıcı Web Bluetooth API desteklemiyor. Windows’ta Chrome veya Edge kullan.');
    }

    await this.disconnect();

    const device = await navigator.bluetooth.requestDevice({
      filters: [
        { name: BLE_DEVICE_NAME },
        { namePrefix: 'Macropad' },
        { services: [BLE_SERVICE_UUID] },
        { services: [V2_BLE_SERVICE_UUID] },
      ],
      optionalServices: [BLE_SERVICE_UUID, V2_BLE_SERVICE_UUID],
    });

    this.device = device;
    device.addEventListener('gattserverdisconnected', this._onGattDisconnected);

    try {
      const server = await device.gatt.connect();
      this.server = server;

      // Önce v1 servisini dene (mevcut ESP32-C6 ve testlerle tam geriye uyumluluk);
      // bulunamazsa v2 CH585M Studio Control GATT servisine geç.
      let v1Service = null;
      try {
        v1Service = await server.getPrimaryService(BLE_SERVICE_UUID);
      } catch {
        v1Service = null;
      }

      if (v1Service) {
        this.protocolVersion = 'v1';
        this.commandChar = await v1Service.getCharacteristic(BLE_COMMAND_CHAR_UUID);
        try {
          this.slotsChar = await v1Service.getCharacteristic(BLE_SLOTS_CHAR_UUID);
        } catch {
          this.slotsChar = null;
        }
        this.statusChar = null;
        this.connected = true;

        if (this.slotsChar) {
          if (this.slotsChar.properties?.notify) {
            try {
              await this.slotsChar.startNotifications();
              this.slotsChar.addEventListener('characteristicvaluechanged', this._onSlotsChanged);
            } catch {
              // Bildirim açılamazsa 4 saniyelik okuma döngüsü kullanılır
            }
          }
          await this.readSlots();
        }

        // BLEStudio.swift line 24 & 27: 4 saniyede bir slot durumunu oku
        this._slotsTimer = setInterval(() => {
          if (this.ready && this.slotsChar) {
            this.readSlots().catch(() => {});
          }
        }, 4000);
      } else {
        const v2Service = await server.getPrimaryService(V2_BLE_SERVICE_UUID);
        this.protocolVersion = 'v2';
        this.commandChar = await v2Service.getCharacteristic(V2_BLE_CTRL_CHAR_UUID);
        this.slotsChar = null;
        try {
          this.statusChar = await v2Service.getCharacteristic(V2_BLE_STATUS_CHAR_UUID);
        } catch {
          this.statusChar = null;
        }
        this.connected = true;

        if (this.statusChar && this.statusChar.properties?.notify) {
          try {
            await this.statusChar.startNotifications();
            this.statusChar.addEventListener('characteristicvaluechanged', this._onV2StatusChanged);
          } catch {
            // Bildirim açılamazsa sessiz devam
          }
        }
      }

      this.handlers.onStatus?.({
        connected: true,
        info: this.deviceLabel,
        protocolVersion: this.protocolVersion,
      });

      return { device, label: this.deviceLabel, protocolVersion: this.protocolVersion };
    } catch (err) {
      this._reset('BLE bağlantısı kurulamadı');
      throw err;
    }
  }

  async disconnect() {
    const dev = this.device;
    if (dev?.gatt?.connected) {
      try {
        dev.gatt.disconnect();
      } catch {
        // Yoksay
      }
    }
    this._reset('Bağlı değil');
  }

  _flushPendingResolvers(result) {
    const layerRes = this._pendingLayerResolvers.splice(0);
    const lightsRes = this._pendingLightsResolvers.splice(0);
    this._pendingLayer = null;
    this._pendingLights = null;
    for (const r of layerRes) r(result);
    for (const r of lightsRes) r(result);
  }

  _reset(info) {
    const wasConnected = this.connected;
    clearInterval(this._slotsTimer);
    this._slotsTimer = null;

    if (this.slotsChar) {
      try {
        this.slotsChar.removeEventListener('characteristicvaluechanged', this._onSlotsChanged);
      } catch {
        // Yoksay
      }
    }
    if (this.statusChar) {
      try {
        this.statusChar.removeEventListener('characteristicvaluechanged', this._onV2StatusChanged);
      } catch {
        // Yoksay
      }
    }
    if (this.device) {
      try {
        this.device.removeEventListener('gattserverdisconnected', this._onGattDisconnected);
      } catch {
        // Yoksay
      }
    }

    this.connected = false;
    this.protocolVersion = null;
    this.commandChar = null;
    this.slotsChar = null;
    this.statusChar = null;
    this.server = null;
    this.device = null;
    this._inFlight = false;
    this._writingLayer = false;
    this._draining = false;
    this._batchID += 1;
    this._flushPendingResolvers(false);

    if (wasConnected) {
      this.handlers.onStatus?.({
        connected: false,
        info: info || 'Bağlı değil',
      });
    }
  }

  async readSlots() {
    if (!this.ready || !this.slotsChar) return null;
    const dataView = await this.slotsChar.readValue();
    return this._emitSlots(dataView);
  }

  _emitSlots(dataView) {
    const parsed = parseBleSlots(dataView);
    if (!parsed) return null;
    if (parsed.layer >= 0 && parsed.layer < 4) {
      this._activeLayer = parsed.layer;
    }
    this.handlers.onSlotStatus?.(parsed);
    return parsed;
  }

  async _writeWithResponse(packet) {
    const char = this.commandChar;
    if (!char) throw new Error('BLE komut karakteristiği hazır değil.');
    if (typeof char.writeValueWithResponse === 'function') {
      await char.writeValueWithResponse(packet);
    } else {
      await char.writeValue(packet);
    }
  }

  async _drainPending() {
    if (this._draining) return;
    this._draining = true;
    try {
      while (this.ready && !this._inFlight) {
        if (this._pendingLayer !== null) {
          const pending = this._pendingLayer;
          const resolvers = this._pendingLayerResolvers.splice(0);
          this._pendingLayer = null;
          const ok = await this._sendLayerNow(pending.layer, pending.save);
          for (const resolve of resolvers) resolve(ok);
          continue;
        }
        if (this._pendingLights !== null) {
          const pending = this._pendingLights;
          const resolvers = this._pendingLightsResolvers.splice(0);
          this._pendingLights = null;
          const ok = await this._sendLightsNow(pending.profiles, pending.activeLayer);
          for (const resolve of resolvers) resolve(ok);
          continue;
        }
        break;
      }
    } finally {
      this._draining = false;
    }
  }

  async _sendBatch(packets, onPacketAck) {
    if (!this.ready || this._inFlight) {
      return false;
    }
    this._inFlight = true;
    this._batchID += 1;
    const id = this._batchID;
    let timedOut = false;

    // BLEStudio.swift line 48: 15 saniye yanıt zaman aşımı
    const timeoutId = setTimeout(() => {
      if (this._batchID !== id || !this._inFlight) return;
      timedOut = true;
      const dev = this.device;
      if (dev?.gatt?.connected) {
        try {
          dev.gatt.disconnect();
        } catch {
          // Yoksay
        }
      }
      this._reset('BLE yazma zaman aşımı (15 sn)');
    }, 15000);

    try {
      for (let i = 0; i < packets.length; i++) {
        if (timedOut || this._batchID !== id || !this.ready) {
          return false;
        }
        await this._writeWithResponse(packets[i]);
        onPacketAck?.(i + 1, packets.length);
      }
      return !timedOut && this._batchID === id;
    } catch {
      return false;
    } finally {
      clearTimeout(timeoutId);
      if (this._batchID === id) {
        this._inFlight = false;
        if (
          this.ready &&
          !this._draining &&
          (this._pendingLayer !== null || this._pendingLights !== null)
        ) {
          queueMicrotask(() => {
            this._drainPending().catch(() => {});
          });
        }
      }
    }
  }

  _sendLayerNow(layer, save = false) {
    this._activeLayer = layer;
    if (this.protocolVersion === 'v2') {
      const data = save ? [layer & 0xff, 1] : [layer & 0xff];
      const frame = encodeV2ProtoCtrlFrame(V2_STUDIO_CTRL.ACTIVE_LAYER, this._seq.next(), data);
      return this._sendBatch([frame]);
    }
    const frames = encodeBleSelectLayer(layer, this._seq.next());
    return this._sendBatch(frames);
  }

  _sendLightsNow(profiles, activeLayer = null) {
    if (this.protocolVersion === 'v2') {
      const idx =
        Number.isInteger(activeLayer) && activeLayer >= 0 && activeLayer < 4
          ? activeLayer
          : this._activeLayer;
      const row = profiles[idx] ?? profiles[0];
      const [v1Effect, r, g, b, bri100] = row;
      const mode = v1EffectToV2RgbMode(v1Effect);
      const bri = Math.round((Math.min(100, Math.max(0, bri100)) * 255) / 100);
      const frame = encodeV2ProtoCtrlFrame(
        V2_STUDIO_CTRL.LIGHT_PROFILE,
        this._seq.next(),
        [mode, bri, r, g, b, 0, 0]
      );
      return this._sendBatch([frame]);
    }
    const frames = encodeBleLights(profiles, this._seq);
    return this._sendBatch(frames);
  }

  async selectLayer(layer, save = false) {
    if (!this.ready) return false;
    if (!Number.isInteger(layer) || layer < 0 || layer >= 4) {
      throw new Error('BLE katman seçimi 0–3 olmalıdır.');
    }
    if (this._inFlight) {
      this._pendingLayer = { layer, save };
      return new Promise((resolve) => {
        this._pendingLayerResolvers.push(resolve);
      });
    }
    return this._sendLayerNow(layer, save);
  }

  async sendLights(profiles, activeLayer = null) {
    if (!this.ready) return false;
    if (this._inFlight) {
      this._pendingLights = { profiles, activeLayer };
      return new Promise((resolve) => {
        this._pendingLightsResolvers.push(resolve);
      });
    }
    return this._sendLightsNow(profiles, activeLayer);
  }

  async sendProtoCtrl(ctrlType, data = null) {
    if (!this.ready || this.protocolVersion !== 'v2' || this._inFlight) {
      return false;
    }
    const frame = encodeV2ProtoCtrlFrame(ctrlType, this._seq.next(), data);
    return this._sendBatch([frame]);
  }

  async sendOp(op, args = []) {
    if (!this.ready || this.protocolVersion !== 'v2') return false;
    const argBytes = args instanceof Uint8Array ? args : Uint8Array.from(args || []);
    const payload = new Uint8Array(1 + argBytes.length);
    payload[0] = op & 0xff;
    if (argBytes.length > 0) payload.set(argBytes, 1);
    return this.sendProtoCtrl(V2_STUDIO_CTRL.STUDIO_OP, payload);
  }

  async enterIap() {
    return this.sendOp(V2_STUDIO_OP.ENTER_IAP);
  }

  async sendProfile(blob772, onProgress = null, maxChunkBytes = 10) {
    if (!this.ready || this.protocolVersion !== 'v2') return false;
    if (this._inFlight || this._writingLayer) return false;
    const bytes = blob772 instanceof Uint8Array ? blob772 : new Uint8Array(blob772);
    if (bytes.length !== V2_HALL_PROFILE_SIZE) {
      throw new Error('v2 BLE profil yazımı için 772 bayt gerekli.');
    }

    this._writingLayer = true;
    const frames = encodeV2ProfileChunks(bytes, this._seq.next(), 0, maxChunkBytes);
    for (let i = 1; i < frames.length; i++) {
      this._seq.next();
    }

    this.handlers.onHidWriteStatus?.({
      state: 'writing',
      message: `BLE v2 · 0/${frames.length}`,
      layer: null,
      progress: 0,
      total: frames.length,
    });

    try {
      const ok = await this._sendBatch(frames, (done, total) => {
        onProgress?.({ done, total, percent: Math.round((done / total) * 100) });
        if (done < total) {
          this.handlers.onHidWriteStatus?.({
            state: 'writing',
            message: `BLE v2 · ${done}/${total}`,
            layer: null,
            progress: done,
            total,
          });
        }
      });
      this.handlers.onHidWriteStatus?.({
        state: ok ? 'saved' : 'error',
        message: ok ? 'BLE v2 · CH585M’e kaydedildi' : 'BLE v2 profil yazımı başarısız',
        layer: null,
        progress: ok ? frames.length : undefined,
        total: frames.length,
      });
      return ok;
    } finally {
      this._writingLayer = false;
    }
  }

  async writeLayer(layer, bytes, onStatus) {
    if (!this.ready) {
      const status = { state: 'error', message: 'BLE cihazı bağlı değil.', layer };
      onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      return false;
    }
    if (this._inFlight || this._writingLayer) {
      const status = { state: 'error', message: 'Devam eden başka bir BLE yazma işlemi var.', layer };
      onStatus?.(status);
      return false;
    }

    this._writingLayer = true;
    const frames = encodeBleWriteLayer(layer, bytes, this._seq.next());
    const startStatus = {
      state: 'writing',
      message: `BLE · 0/${frames.length}`,
      layer,
      progress: 0,
      total: frames.length,
    };
    onStatus?.(startStatus);
    this.handlers.onHidWriteStatus?.(startStatus);

    try {
      const ok = await this._sendBatch(frames, (done, total) => {
        if (done < total) {
          const st = { state: 'writing', message: `BLE · ${done}/${total}`, layer, progress: done, total };
          onStatus?.(st);
          this.handlers.onHidWriteStatus?.(st);
        }
      });
      const finalStatus = {
        state: ok ? 'saved' : 'error',
        message: ok ? 'BLE · C6’ya kaydedildi' : 'BLE yazımı başarısız; bağlantıyı kontrol et',
        layer,
        progress: ok ? frames.length : undefined,
        total: frames.length,
      };
      onStatus?.(finalStatus);
      this.handlers.onHidWriteStatus?.(finalStatus);
      return ok;
    } finally {
      this._writingLayer = false;
    }
  }
}
