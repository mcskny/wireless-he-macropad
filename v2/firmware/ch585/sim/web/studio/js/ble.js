/**
 * Wireless HE Studio — Web Bluetooth API sürücüsü.
 * Kaynak: mac_app/BLEStudio.swift (servis/karakteristik UUID'leri, paket kuyruğu ve yanıt onayı).
 */

import {
  BLE_COMMAND_CHAR_UUID,
  BLE_DEVICE_NAME,
  BLE_SERVICE_UUID,
  BLE_SLOTS_CHAR_UUID,
  BleSequenceCounter,
  encodeBleLights,
  encodeBleSelectLayer,
  encodeBleWriteLayer,
  parseBleSlots,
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
    this.connected = false;
    this._seq = new BleSequenceCounter(0);
    this._batchID = 0;
    this._inFlight = false;
    this._writingLayer = false;
    this._slotsTimer = null;

    this._onGattDisconnected = () => {
      this._reset('BLE bağlantısı kesildi');
    };
    this._onSlotsChanged = (ev) => {
      const value = ev?.target?.value;
      if (value) this._emitSlots(value);
    };
  }

  get ready() {
    return Boolean(this.connected && this.device?.gatt?.connected && this.commandChar);
  }

  get deviceLabel() {
    return this.device?.name || BLE_DEVICE_NAME;
  }

  async connect() {
    if (!isBleSupported()) {
      throw new Error('Bu tarayıcı Web Bluetooth API desteklemiyor. Windows’ta Chrome veya Edge kullan.');
    }

    await this.disconnect();

    const device = await navigator.bluetooth.requestDevice({
      filters: [{ name: BLE_DEVICE_NAME }, { services: [BLE_SERVICE_UUID] }],
      optionalServices: [BLE_SERVICE_UUID],
    });

    this.device = device;
    device.addEventListener('gattserverdisconnected', this._onGattDisconnected);

    try {
      const server = await device.gatt.connect();
      this.server = server;

      const service = await server.getPrimaryService(BLE_SERVICE_UUID);
      const commandChar = await service.getCharacteristic(BLE_COMMAND_CHAR_UUID);
      this.commandChar = commandChar;

      try {
        this.slotsChar = await service.getCharacteristic(BLE_SLOTS_CHAR_UUID);
      } catch {
        this.slotsChar = null;
      }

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

      this.handlers.onStatus?.({
        connected: true,
        info: this.deviceLabel,
      });

      return { device, label: this.deviceLabel };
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
    if (this.device) {
      try {
        this.device.removeEventListener('gattserverdisconnected', this._onGattDisconnected);
      } catch {
        // Yoksay
      }
    }

    this.connected = false;
    this.commandChar = null;
    this.slotsChar = null;
    this.server = null;
    this.device = null;
    this._inFlight = false;
    this._writingLayer = false;
    this._batchID += 1;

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
      }
    }
  }

  async selectLayer(layer) {
    if (!this.ready || this._inFlight) return false;
    const frames = encodeBleSelectLayer(layer, this._seq.next());
    return this._sendBatch(frames);
  }

  async sendLights(profiles) {
    if (!this.ready || this._inFlight) return false;
    const frames = encodeBleLights(profiles, this._seq);
    return this._sendBatch(frames);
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
