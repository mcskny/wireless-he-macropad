/**
 * Wireless HE Studio — Macropad v2 (CH585M) WebHID Vendor sürücüsü.
 * Kaynak: v2/firmware/ch585/common/usb_vendor_proto.{h,c},
 *         v2/firmware/ch585/klavye/studio_ctrl.{h,c},
 *         v2/firmware/ch585/dongle/studio_bridge.{h,c}.
 */

import {
  V2_HALL_PROFILE_SIZE,
  V2_PID_DONGLE,
  V2_PID_KEYBOARD,
  V2_STUDIO_CTRL,
  V2_STUDIO_OP,
  V2_USB_VID,
  V2_VENDOR_MAGIC,
  V2_VENDOR_PKT_SIZE,
  V2_VENDOR_USAGE_PAGE,
  V2_VENDOR_VERSION,
  V2_VERR,
  V2_VMSG,
  decodeV2HallProfile,
  decodeV2ProtoCtrlFrame,
  decodeV2TelemetryBin,
  encodeV2ProfileChunks,
  encodeV2ProtoCtrlFrame,
  encodeV2VendorPacket,
} from './protocol.js';

const V2_VERR_MESSAGES = Object.freeze({
  [V2_VERR.OK]: 'Tamam',
  [V2_VERR.BAD_HEADER]: 'Geçersiz paket başlığı',
  [V2_VERR.UNKNOWN_CMD]: 'Bilinmeyen komut',
  [V2_VERR.BAD_ARG]: 'Geçersiz parametre',
  [V2_VERR.UNSUPPORTED]: 'Desteklenmeyen işlem',
  [V2_VERR.ERR]: 'Cihaz işlem/kayıt hatası',
  [V2_VERR.BUSY]: 'Cihaz meşgul',
  [V2_VERR.TIMEOUT]: 'Cihaz iç zaman aşımı',
});

function verrText(code) {
  return V2_VERR_MESSAGES[code] || `Bilinmeyen cihaz hatası (0x${(code & 0xff).toString(16)})`;
}

function readU16LE(bytes, offset) {
  return bytes[offset] | (bytes[offset + 1] << 8);
}

function readU32LE(bytes, offset) {
  return (
    (bytes[offset] |
      (bytes[offset + 1] << 8) |
      (bytes[offset + 2] << 16) |
      (bytes[offset + 3] << 24)) >>>
    0
  );
}

function viewToUint8(data) {
  if (data instanceof Uint8Array) return data;
  if (data instanceof DataView) {
    return new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
  }
  if (data instanceof ArrayBuffer) return new Uint8Array(data);
  if (ArrayBuffer.isView(data)) {
    return new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
  }
  return new Uint8Array(0);
}

export function isWebHidSupported() {
  return (
    typeof navigator !== 'undefined' &&
    'hid' in navigator &&
    typeof navigator.hid?.requestDevice === 'function'
  );
}

export class WebHidV2Transport {
  constructor(handlers = {}, options = {}) {
    this.handlers = handlers;
    this.timeoutMs = options.timeoutMs ?? 2000;
    this.device = null;
    this.connected = false;
    this._tag = 0;
    this._txId = 0;
    this._pending = null;
    this._txChain = Promise.resolve();
    this._lastLayer = null;

    this._onInputReport = (event) => {
      const bytes = viewToUint8(event?.data);
      if (bytes.length < 4) return;
      this._handleIncomingPacket(bytes);
    };

    this._onHidDisconnect = (event) => {
      if (this.device && event?.device === this.device) {
        this._cleanup('USB v2 (WebHID) bağlantısı kesildi');
      }
    };
  }

  get ready() {
    return Boolean(this.connected && this.device && this.device.opened);
  }

  get isDongle() {
    return this.device?.productId === V2_PID_DONGLE;
  }

  get deviceLabel() {
    if (!this.device) return 'USB v2 (WebHID)';
    if (this.device.productName) return this.device.productName;
    if (this.device.productId === V2_PID_DONGLE) return 'Macropad v2 Dongle (WebHID)';
    if (this.device.productId === V2_PID_KEYBOARD) return 'Macropad v2 Klavye (WebHID)';
    const vid = (this.device.vendorId ?? 0).toString(16).toUpperCase().padStart(4, '0');
    const pid = (this.device.productId ?? 0).toString(16).toUpperCase().padStart(4, '0');
    return `USB v2 HID (${vid}:${pid})`;
  }

  _nextTag() {
    this._tag = (this._tag + 1) & 0xff;
    return this._tag;
  }

  _nextTxId() {
    this._txId = (this._txId + 1) & 0xffff;
    if (this._txId === 0) this._txId = 1;
    return this._txId;
  }

  async connect(options = {}) {
    if (!options.device && !isWebHidSupported()) {
      throw new Error('Bu tarayıcı WebHID API desteklemiyor. Chrome veya Edge kullan.');
    }

    await this.disconnect();

    let dev = options.device ?? null;
    if (!dev) {
      const devices = await navigator.hid.requestDevice({
        filters: [
          { vendorId: V2_USB_VID, productId: V2_PID_KEYBOARD, usagePage: V2_VENDOR_USAGE_PAGE },
          { vendorId: V2_USB_VID, productId: V2_PID_DONGLE, usagePage: V2_VENDOR_USAGE_PAGE },
        ],
      });
      if (!Array.isArray(devices) || devices.length === 0) {
        const err = new Error('USB v2 HID cihazı seçilmedi.');
        err.name = 'NotFoundError';
        throw err;
      }
      dev = devices[0];
    }

    if (!dev.opened) {
      await dev.open();
    }

    this.device = dev;
    this.connected = true;
    this._lastLayer = null;
    dev.addEventListener?.('inputreport', this._onInputReport);
    if (typeof navigator !== 'undefined' && navigator.hid?.addEventListener) {
      navigator.hid.addEventListener('disconnect', this._onHidDisconnect);
    }

    this.handlers.onStatus?.({
      connected: true,
      info: this.deviceLabel,
      productId: dev.productId,
      isDongle: this.isDongle,
    });

    return { device: dev, label: this.deviceLabel, isDongle: this.isDongle };
  }

  async disconnect() {
    const dev = this.device;
    this._cleanup('Bağlı değil');
    if (dev && dev.opened && typeof dev.close === 'function') {
      try {
        await dev.close();
      } catch {
        // Zaten kapalıysa yoksay
      }
    }
  }

  _cleanup(info) {
    const wasConnected = this.connected;
    const dev = this.device;

    if (this._pending) {
      const p = this._pending;
      this._pending = null;
      clearTimeout(p.timer);
      p.reject(new Error(info || 'Bağlantı kesildi.'));
    }

    if (dev) {
      try {
        dev.removeEventListener?.('inputreport', this._onInputReport);
      } catch {
        // Yoksay
      }
    }
    if (typeof navigator !== 'undefined' && navigator.hid?.removeEventListener) {
      try {
        navigator.hid.removeEventListener('disconnect', this._onHidDisconnect);
      } catch {
        // Yoksay
      }
    }

    this.connected = false;
    this.device = null;
    this._lastLayer = null;

    if (wasConnected) {
      this.handlers.onStatus?.({
        connected: false,
        info: info || 'Bağlı değil',
      });
    }
  }

  _handleIncomingPacket(bytes) {
    this.handlers.onRawPacket?.(bytes);
    if (bytes[0] !== V2_VENDOR_MAGIC || bytes[1] !== V2_VENDOR_VERSION) {
      return;
    }

    const msgType = bytes[2];
    if (msgType === V2_VMSG.TELEMETRY_BIN) {
      const pkt = decodeV2TelemetryBin(bytes);
      if (pkt) {
        this.handlers.onSensorFrame?.(pkt);
        if (pkt.activeLayer >= 0 && pkt.activeLayer < 4 && pkt.activeLayer !== this._lastLayer) {
          this._lastLayer = pkt.activeLayer;
          this.handlers.onLayerStatus?.({ layer: pkt.activeLayer, pressed: false });
        }
      }
      return;
    }

    const pending = this._pending;
    if (!pending) return;

    const tag = bytes[3];
    if (tag !== pending.tag) return;

    if (msgType === V2_VMSG.RSP_ERROR) {
      this._pending = null;
      clearTimeout(pending.timer);
      const origCmd = bytes[4];
      const errCode = bytes[5];
      const err = new Error(`Cihaz komut hatası (0x${origCmd.toString(16)}): ${verrText(errCode)}`);
      err.code = errCode;
      err.origCmd = origCmd;
      pending.reject(err);
      return;
    }

    if (msgType === pending.expectedRspType) {
      this._pending = null;
      clearTimeout(pending.timer);
      pending.resolve(new Uint8Array(bytes));
    }
  }

  _sendAndWait(reqPkt, expectedRspType, timeoutMs = this.timeoutMs) {
    const run = async () => {
      if (!this.ready) {
        throw new Error('USB v2 (WebHID) cihazı bağlı değil.');
      }
      const tag = reqPkt[3];
      const waitPromise = new Promise((resolve, reject) => {
        const timer = setTimeout(() => {
          if (this._pending && this._pending.tag === tag) {
            this._pending = null;
            reject(new Error(`USB v2 (WebHID) yanıt zaman aşımı (${timeoutMs} ms).`));
          }
        }, timeoutMs);
        this._pending = { tag, expectedRspType, resolve, reject, timer };
      });

      try {
        await this.device.sendReport(0, reqPkt);
      } catch (err) {
        if (this._pending && this._pending.tag === tag) {
          clearTimeout(this._pending.timer);
          this._pending = null;
        }
        throw err;
      }

      return waitPromise;
    };

    const next = this._txChain.then(run, run);
    this._txChain = next.catch(() => {});
    return next;
  }

  async ping(echoToken = null) {
    const payload = new Uint8Array(4);
    if (echoToken) {
      payload.set(echoToken.slice(0, 4), 0);
    }
    const pkt = encodeV2VendorPacket(V2_VMSG.PING, this._nextTag(), payload);
    const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_PONG);
    if (rsp[4] !== V2_VERR.OK) {
      throw new Error(`PING hatası: ${verrText(rsp[4])}`);
    }
    const res = {
      ok: true,
      highSpeed: rsp[5] !== 0,
      activeLayer: rsp[6],
      streamMask: rsp[7],
      echo: rsp.slice(8, 12),
      scanHz: readU16LE(rsp, 12),
    };
    if (rsp[14] !== 0) {
      res.bridgeRev = rsp[14];
      res.rfFlags = rsp[15];
      res.pairState = rsp[16];
      res.kbdBatteryPct = rsp[17];
      res.kbdVbatMv = readU16LE(rsp, 18);
    }
    return res;
  }

  async getInfo() {
    const pkt = encodeV2VendorPacket(V2_VMSG.GET_INFO, this._nextTag());
    const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_INFO);
    if (rsp[4] !== V2_VERR.OK) {
      throw new Error(`GET_INFO hatası: ${verrText(rsp[4])}`);
    }
    const info = {
      ok: true,
      chipId: rsp[5],
      hwRev: rsp[6],
      keys: rsp[7],
      layers: rsp[8],
      activeLayer: rsp[9],
      highSpeed: rsp[10] !== 0,
      streamMask: rsp[11],
      sysclkHz: readU32LE(rsp, 12),
      scanHz: readU16LE(rsp, 16),
      periodMs: readU16LE(rsp, 18),
    };
    if (rsp[20] !== 0) {
      info.bridgeRev = rsp[20];
      info.rfFlags = rsp[21];
      info.pairState = rsp[22];
      info.kbdBatteryPct = rsp[23];
      info.kbdActiveLayer = rsp[24];
      info.pendingCtrl = rsp[25];
      info.kbdVbatMv = readU16LE(rsp, 26);
    }
    return info;
  }

  async setStreamCfg(mask, periodMs = 20) {
    const payload = new Uint8Array(3);
    payload[0] = mask & 0xff;
    payload[1] = periodMs & 0xff;
    payload[2] = (periodMs >>> 8) & 0xff;
    const pkt = encodeV2VendorPacket(V2_VMSG.STREAM_CFG, this._nextTag(), payload);
    const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_STREAM_CFG);
    if (rsp[4] !== V2_VERR.OK) {
      throw new Error(`STREAM_CFG hatası: ${verrText(rsp[4])}`);
    }
    return {
      ok: true,
      streamMask: rsp[5],
      periodMs: readU16LE(rsp, 6),
    };
  }

  async sendProtoCtrlFrame(frame) {
    if (!(frame instanceof Uint8Array) || frame.length < 5 || frame.length > V2_VENDOR_PKT_SIZE - 5) {
      throw new Error('Geçersiz proto_control çerçeve uzunluğu.');
    }
    const payload = new Uint8Array(1 + frame.length);
    payload[0] = frame.length;
    payload.set(frame, 1);
    const pkt = encodeV2VendorPacket(V2_VMSG.PROTO_CTRL, this._nextTag(), payload);
    const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_PROTO_CTRL);
    const status = rsp[4];
    const rlen = rsp[5];
    let embedded = null;
    if (rlen >= 5 && 6 + rlen <= rsp.length) {
      embedded = decodeV2ProtoCtrlFrame(rsp.subarray(6, 6 + rlen));
    }
    if (status !== V2_VERR.OK) {
      const err = new Error(`PROTO_CTRL hatası: ${verrText(status)}`);
      err.code = status;
      throw err;
    }
    return { ok: true, status, result: embedded };
  }

  async sendProtoCtrl(ctrlType, data = null) {
    const frame = encodeV2ProtoCtrlFrame(ctrlType, this._nextTxId(), data);
    return this.sendProtoCtrlFrame(frame);
  }

  async setLayer(layer, save = false) {
    if (!Number.isInteger(layer) || layer < 0 || layer >= 4) {
      throw new Error('Katman indeksi 0–3 arasında olmalıdır.');
    }
    if (save) {
      await this.sendProtoCtrl(V2_STUDIO_CTRL.ACTIVE_LAYER, new Uint8Array([layer, 1]));
      this._lastLayer = layer;
      return { ok: true, layer, saved: true };
    }
    const pkt = encodeV2VendorPacket(V2_VMSG.SET_LAYER, this._nextTag(), [layer]);
    const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_SET_LAYER);
    if (rsp[4] !== V2_VERR.OK) {
      throw new Error(`SET_LAYER hatası: ${verrText(rsp[4])}`);
    }
    this._lastLayer = rsp[5];
    return { ok: true, layer: rsp[5], saved: false };
  }

  async sendRgb(mode, bri, r, g, b, save = false) {
    const data = new Uint8Array([
      mode & 0xff,
      bri & 0xff,
      r & 0xff,
      g & 0xff,
      b & 0xff,
      save ? 1 : 0,
      0,
    ]);
    return this.sendProtoCtrl(V2_STUDIO_CTRL.LIGHT_PROFILE, data);
  }

  async sendRgbFrame(enabled, rgb36 = null) {
    const payload = new Uint8Array(37);
    payload[0] = enabled ? 1 : 0;
    if (enabled && rgb36) {
      const src = rgb36 instanceof Uint8Array ? rgb36 : Uint8Array.from(rgb36);
      if (src.length !== 36) {
        throw new Error('Canlı RGB karesi tam 36 bayt (12×RGB) olmalıdır.');
      }
      payload.set(src, 1);
    }
    const pkt = encodeV2VendorPacket(V2_VMSG.SET_RGB_FRAME, this._nextTag(), payload);
    const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_SET_RGB_FRAME);
    if (rsp[4] !== V2_VERR.OK) {
      throw new Error(`SET_RGB_FRAME hatası: ${verrText(rsp[4])}`);
    }
    return { ok: true, enabled: rsp[5] !== 0 };
  }

  async sendProfile(blob772, onProgress = null) {
    const bytes = blob772 instanceof Uint8Array ? blob772 : new Uint8Array(blob772);
    if (bytes.length !== V2_HALL_PROFILE_SIZE) {
      throw new Error(`v2 profil gönderimi için 772 bayt gerekli (verilen: ${bytes.length}).`);
    }

    const frames = encodeV2ProfileChunks(bytes, this._nextTxId(), 0, 48);
    // TxId sayacını ilerlet (dedup çakışmasını önle)
    for (let i = 1; i < frames.length; i++) {
      this._nextTxId();
    }

    const startStatus = {
      state: 'writing',
      message: `USB v2 · 0/${frames.length}`,
      layer: null,
      progress: 0,
      total: frames.length,
    };
    this.handlers.onHidWriteStatus?.(startStatus);

    try {
      let bytesSent = 0;
      for (let i = 0; i < frames.length; i++) {
        await this.sendProtoCtrlFrame(frames[i]);
        const chunkDataLen = Math.max(0, frames[i][4] - 5);
        bytesSent = Math.min(V2_HALL_PROFILE_SIZE, bytesSent + chunkDataLen);
        const done = i + 1;
        const percent = Math.round((done / frames.length) * 100);
        onProgress?.({
          done,
          total: frames.length,
          bytesSent,
          totalBytes: V2_HALL_PROFILE_SIZE,
          percent,
        });
        if (done < frames.length) {
          this.handlers.onHidWriteStatus?.({
            state: 'writing',
            message: `USB v2 · ${done}/${frames.length}`,
            layer: null,
            progress: done,
            total: frames.length,
          });
        }
      }

      this.handlers.onHidWriteStatus?.({
        state: 'saved',
        message: 'USB v2 · CH585M’e kaydedildi',
        layer: null,
        progress: frames.length,
        total: frames.length,
      });
      return true;
    } catch (err) {
      this.handlers.onHidWriteStatus?.({
        state: 'error',
        message: err?.message || 'USB v2 profil yazımı başarısız.',
        layer: null,
      });
      throw err;
    }
  }

  async readProfile() {
    const out = new Uint8Array(V2_HALL_PROFILE_SIZE);
    let offset = 0;
    let expectedTotal = V2_HALL_PROFILE_SIZE;

    while (offset < expectedTotal) {
      const reqLen = Math.min(48, expectedTotal - offset);
      const payload = new Uint8Array([offset & 0xff, (offset >>> 8) & 0xff, reqLen]);
      const pkt = encodeV2VendorPacket(V2_VMSG.READ_PROFILE, this._nextTag(), payload);
      const rsp = await this._sendAndWait(pkt, V2_VMSG.RSP_READ_PROFILE);
      const status = rsp[4];
      if (status !== V2_VERR.OK) {
        throw new Error(`Profil okuma hatası (ofset ${offset}): ${verrText(status)}`);
      }
      const totalLen = readU16LE(rsp, 5);
      const rspOffset = readU16LE(rsp, 7);
      const chunkLen = rsp[9];

      if (totalLen !== V2_HALL_PROFILE_SIZE) {
        throw new Error(`Beklenmeyen profil boyutu: ${totalLen} (beklenen 772).`);
      }
      if (rspOffset !== offset) {
        throw new Error(`Profil ofset uyuşmazlığı: beklenen ${offset}, gelen ${rspOffset}.`);
      }
      if (chunkLen < 1 || chunkLen > 48 || offset + chunkLen > V2_HALL_PROFILE_SIZE) {
        throw new Error(`Geçersiz profil parça uzunluğu: ${chunkLen}.`);
      }

      out.set(rsp.subarray(10, 10 + chunkLen), offset);
      offset += chunkLen;
      expectedTotal = totalLen;
    }

    const profile = decodeV2HallProfile(out);
    return {
      bytes: out,
      profile,
      crc32: profile.crc32,
    };
  }

  async sendOp(op, args = []) {
    const argBytes = args instanceof Uint8Array ? args : Uint8Array.from(args || []);
    const data = new Uint8Array(1 + argBytes.length);
    data[0] = op & 0xff;
    if (argBytes.length > 0) {
      data.set(argBytes, 1);
    }
    return this.sendProtoCtrl(V2_STUDIO_CTRL.STUDIO_OP, data);
  }

  async enterIap() {
    return this.sendOp(V2_STUDIO_OP.ENTER_IAP);
  }
}
