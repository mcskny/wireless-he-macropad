/**
 * Wireless HE Studio — CH585M 8 KB USBHS IAP Bootloader v2 istemcisi.
 * Kaynak: v2/firmware/ch585/bootloader/iap_proto.{h,c} ve bootloader/main.c.
 *
 * Paket zarfı (64 B Vendor HID, Report ID 0):
 *   [0] = 0x57 ('W'), [1] = 0x01, [2] = 0x16 (istek) / 0x96 (yanıt),
 *   [3] = seq, [4] = subcmd, [5..] = yük (yanıtta [5] = iap_status_t).
 */

import {
  V2_PID_BOOT_DONGLE,
  V2_PID_BOOT_KBD,
  V2_USB_VID,
  V2_VENDOR_MAGIC,
  V2_VENDOR_PKT_SIZE,
  V2_VENDOR_USAGE_PAGE,
  V2_VENDOR_VERSION,
  V2_VMSG,
  crc32IEEE,
} from './protocol.js';
import { isWebHidSupported } from './webhid_v2.js';

export const IAP_APP_BASE = 0x00002000;
export const IAP_APP_END = 0x00070000;
export const IAP_APP_MAX_SIZE = IAP_APP_END - IAP_APP_BASE; // 440 KB
export const IAP_FLASH_SECTOR_SIZE = 4096;
export const IAP_IMG_HDR_SIZE = 64;
export const IAP_IMG_MAGIC = 0x474d4950; // "PIMG"
export const IAP_WRITE_HDR_SIZE = 12;
export const IAP_WRITE_MAX_CHUNK = 52;

export const IAP_BOARD = Object.freeze({
  UNKNOWN: 0,
  KEYBOARD: 1,
  DONGLE: 2,
});

export const IAP_SUBCMD = Object.freeze({
  INFO: 0x01,
  ERASE: 0x02,
  BEGIN: 0x02, // ERASE takma adı
  WRITE: 0x03,
  DATA: 0x03,  // WRITE takma adı
  VERIFY: 0x04,
  COMMIT: 0x05,
  REBOOT: 0x06,
  ENTER: 0x49,
});

export const IAP_STATUS = Object.freeze({
  OK: 0x00,
  ERR_BAD_HEADER: 0x01,
  ERR_UNKNOWN_CMD: 0x02,
  ERR_BAD_ARG: 0x03,
  ERR_UNSUPPORTED: 0x04,
  ERR_BOUNDS: 0x05,
  ERR_ALIGN: 0x06,
  ERR_STATE: 0x07,
  ERR_BOARD_ID: 0x08,
  ERR_CRC: 0x09,
  ERR_HEADER: 0x0a,
  ERR_IO: 0x0b,
});

export const IAP_STATUS_MESSAGES = Object.freeze({
  [IAP_STATUS.OK]: 'Başarılı',
  [IAP_STATUS.ERR_BAD_HEADER]: 'IAP paket başlığı geçersiz',
  [IAP_STATUS.ERR_UNKNOWN_CMD]: 'Bilinmeyen IAP komutu',
  [IAP_STATUS.ERR_BAD_ARG]: 'Geçersiz IAP parametresi',
  [IAP_STATUS.ERR_UNSUPPORTED]: 'Desteklenmeyen IAP işlemi',
  [IAP_STATUS.ERR_BOUNDS]: 'Flash adres/boyut sınırı aşıldı (bootloader alanı korunur)',
  [IAP_STATUS.ERR_ALIGN]: 'Flash adres/boyut hizalama hatası',
  [IAP_STATUS.ERR_STATE]: 'IAP oturum durumu uyumsuz (sıra hatası)',
  [IAP_STATUS.ERR_BOARD_ID]: 'Kart kimliği uyuşmuyor (klavye/dongle yazılımı yanlış)',
  [IAP_STATUS.ERR_CRC]: 'CRC-32 bütünlük doğrulaması başarısız',
  [IAP_STATUS.ERR_HEADER]: 'İmaj başlığı (PIMG) veya giriş adresi geçersiz',
  [IAP_STATUS.ERR_IO]: 'Flash okuma/silme/yazma donanım hatası',
});

export function formatIapError(code) {
  return IAP_STATUS_MESSAGES[code] || `Bilinmeyen IAP hatası (0x${(code & 0xff).toString(16)})`;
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

function writeU32LE(bytes, offset, value) {
  bytes[offset] = value & 0xff;
  bytes[offset + 1] = (value >>> 8) & 0xff;
  bytes[offset + 2] = (value >>> 16) & 0xff;
  bytes[offset + 3] = (value >>> 24) & 0xff;
}

function toBytes(input) {
  if (input instanceof Uint8Array) return input;
  if (input instanceof ArrayBuffer) return new Uint8Array(input);
  if (ArrayBuffer.isView(input)) {
    return new Uint8Array(input.buffer, input.byteOffset, input.byteLength);
  }
  throw new Error('Geçersiz ikili veri.');
}

/**
 * 64 B iap_img_hdr_t imaj başlığı oluşturucu (test ve paketleme yardımcısı).
 */
export function buildIapImageHeader({ boardId, fwVer = 0x00020000, payload }) {
  const body = toBytes(payload);
  const out = new Uint8Array(IAP_IMG_HDR_SIZE);
  out.fill(0xff, 24, 60);
  writeU32LE(out, 0, IAP_IMG_MAGIC);
  writeU32LE(out, 4, boardId >>> 0);
  writeU32LE(out, 8, fwVer >>> 0);
  writeU32LE(out, 12, IAP_IMG_HDR_SIZE + body.length);
  writeU32LE(out, 16, crc32IEEE(body));
  writeU32LE(out, 20, IAP_IMG_HDR_SIZE);
  writeU32LE(out, 60, crc32IEEE(out.subarray(0, 60)));
  return out;
}

export class IapV2Client {
  constructor(options = {}) {
    this.timeoutMs = options.timeoutMs ?? 5000;
    this.chunkSize = options.chunkSize ?? IAP_WRITE_MAX_CHUNK;
    this.device = null;
    this._seq = 0;
    this._pending = null;

    this._onInputReport = (event) => {
      const data = event?.data;
      if (!data) return;
      const bytes =
        data instanceof Uint8Array
          ? data
          : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
      this._handleReport(bytes);
    };
  }

  get connected() {
    return Boolean(this.device && this.device.opened);
  }

  static formatVersion(fwVer) {
    const major = (fwVer >>> 16) & 0xff;
    const minor = (fwVer >>> 8) & 0xff;
    const patch = fwVer & 0xff;
    return `${major}.${minor}.${patch}`;
  }

  /**
   * 64 B iap_img_hdr_t başlığını ve gövde CRC-32'sini iap_proto.c kurallarıyla doğrular.
   */
  static parseImageHeader(binBytes) {
    const bytes = toBytes(binBytes);
    if (bytes.length < IAP_IMG_HDR_SIZE) {
      throw new Error(`Firmware dosyası çok kısa (${bytes.length} B < 64 B başlık).`);
    }

    const magic = readU32LE(bytes, 0);
    if (magic !== IAP_IMG_MAGIC) {
      throw new Error(
        `Geçersiz imaj başlığı (magic 0x${magic.toString(16)}, beklenen PIMG 0x${IAP_IMG_MAGIC.toString(16)}).`
      );
    }

    const boardId = readU32LE(bytes, 4);
    const fwVer = readU32LE(bytes, 8);
    const imageSize = readU32LE(bytes, 12);
    const imageCrc32 = readU32LE(bytes, 16);
    const entryOffset = readU32LE(bytes, 20);
    const headerCrc32 = readU32LE(bytes, 60);

    const calcHeaderCrc = crc32IEEE(bytes.subarray(0, 60));
    if (headerCrc32 !== calcHeaderCrc) {
      throw new Error('İmaj başlığı CRC-32 doğrulaması başarısız.');
    }

    if (boardId !== IAP_BOARD.KEYBOARD && boardId !== IAP_BOARD.DONGLE) {
      throw new Error(`Desteklenmeyen kart kimliği (board_id=${boardId}).`);
    }

    if (imageSize <= IAP_IMG_HDR_SIZE || imageSize > IAP_APP_MAX_SIZE) {
      throw new Error(`Geçersiz imaj boyutu: ${imageSize} B (sınır: 65..${IAP_APP_MAX_SIZE} B).`);
    }

    if (entryOffset !== IAP_IMG_HDR_SIZE || (entryOffset & 3) !== 0) {
      throw new Error(`Geçersiz giriş ofseti: 0x${entryOffset.toString(16)} (beklenen 0x40).`);
    }

    if (bytes.length < imageSize) {
      throw new Error(`Firmware dosyası eksik (${bytes.length} B / ${imageSize} B).`);
    }

    if (imageSize >= IAP_IMG_HDR_SIZE + 4) {
      const entryWord = readU32LE(bytes, entryOffset);
      if (entryWord === 0x00000000 || entryWord === 0xffffffff) {
        throw new Error('İmaj giriş komutu boş/silinmiş (0x00000000 veya 0xFFFFFFFF).');
      }
    }

    const calcImageCrc = crc32IEEE(bytes.subarray(IAP_IMG_HDR_SIZE, imageSize));
    if (calcImageCrc !== imageCrc32) {
      throw new Error(
        `İmaj gövde CRC-32 doğrulaması başarısız (beklenen 0x${imageCrc32.toString(16)}, hesaplanan 0x${calcImageCrc.toString(16)}).`
      );
    }

    return {
      magic,
      boardId,
      boardName: boardId === IAP_BOARD.KEYBOARD ? 'Klavye' : 'Dongle',
      fwVer,
      fwVerString: IapV2Client.formatVersion(fwVer),
      imageSize,
      payloadSize: imageSize - IAP_IMG_HDR_SIZE,
      imageCrc32,
      entryOffset,
      headerCrc32,
    };
  }

  _nextSeq() {
    this._seq = (this._seq + 1) & 0xff;
    return this._seq;
  }

  _makePacket(subcmd) {
    const pkt = new Uint8Array(V2_VENDOR_PKT_SIZE);
    pkt[0] = V2_VENDOR_MAGIC;
    pkt[1] = V2_VENDOR_VERSION;
    pkt[2] = V2_VMSG.IAP_REQ;
    pkt[3] = this._nextSeq();
    pkt[4] = subcmd & 0xff;
    return pkt;
  }

  _handleReport(bytes) {
    if (
      bytes.length < 6 ||
      bytes[0] !== V2_VENDOR_MAGIC ||
      bytes[1] !== V2_VENDOR_VERSION ||
      bytes[2] !== V2_VMSG.RSP_IAP
    ) {
      return;
    }
    const p = this._pending;
    if (!p) return;
    if (bytes[3] !== p.seq || bytes[4] !== p.subcmd) return;
    this._pending = null;
    clearTimeout(p.timer);
    p.resolve(new Uint8Array(bytes));
  }

  async _transact(pkt, timeoutMs = this.timeoutMs) {
    if (!this.connected) {
      throw new Error('IAP bootloader cihazı bağlı değil.');
    }
    const seq = pkt[3];
    const subcmd = pkt[4];
    const wait = new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        if (this._pending && this._pending.seq === seq) {
          this._pending = null;
          reject(new Error(`IAP yanıt zaman aşımı (alt komut 0x${subcmd.toString(16)}).`));
        }
      }, timeoutMs);
      this._pending = { seq, subcmd, resolve, reject, timer };
    });

    try {
      await this.device.sendReport(0, pkt);
    } catch (err) {
      if (this._pending && this._pending.seq === seq) {
        clearTimeout(this._pending.timer);
        this._pending = null;
      }
      throw err;
    }

    const rsp = await wait;
    const status = rsp[5];
    if (status !== IAP_STATUS.OK) {
      const err = new Error(`IAP hatası (0x${subcmd.toString(16)}): ${formatIapError(status)}`);
      err.code = status;
      err.subcmd = subcmd;
      throw err;
    }
    return rsp;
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
          { vendorId: V2_USB_VID, productId: V2_PID_BOOT_KBD, usagePage: V2_VENDOR_USAGE_PAGE },
          { vendorId: V2_USB_VID, productId: V2_PID_BOOT_DONGLE, usagePage: V2_VENDOR_USAGE_PAGE },
        ],
      });
      if (!Array.isArray(devices) || devices.length === 0) {
        const err = new Error('IAP bootloader cihazı seçilmedi.');
        err.name = 'NotFoundError';
        throw err;
      }
      dev = devices[0];
    }

    if (!dev.opened) {
      await dev.open();
    }
    this.device = dev;
    dev.addEventListener?.('inputreport', this._onInputReport);
    return {
      device: dev,
      productId: dev.productId,
      boardId:
        dev.productId === V2_PID_BOOT_DONGLE
          ? IAP_BOARD.DONGLE
          : dev.productId === V2_PID_BOOT_KBD
            ? IAP_BOARD.KEYBOARD
            : IAP_BOARD.UNKNOWN,
    };
  }

  async disconnect() {
    if (this._pending) {
      const p = this._pending;
      this._pending = null;
      clearTimeout(p.timer);
      p.reject(new Error('IAP bağlantısı kapatıldı.'));
    }
    const dev = this.device;
    this.device = null;
    if (dev) {
      try {
        dev.removeEventListener?.('inputreport', this._onInputReport);
      } catch {
        // Yoksay
      }
      if (dev.opened && typeof dev.close === 'function') {
        try {
          await dev.close();
        } catch {
          // Yoksay
        }
      }
    }
  }

  async getInfo() {
    const pkt = this._makePacket(IAP_SUBCMD.INFO);
    const rsp = await this._transact(pkt);
    return {
      protoVersion: rsp[6],
      boardId: rsp[7],
      appBase: readU32LE(rsp, 8),
      appEnd: readU32LE(rsp, 12),
      sectorSize: readU32LE(rsp, 16) || IAP_FLASH_SECTOR_SIZE,
      pageSize: readU32LE(rsp, 20),
      sessionState: rsp[24],
      hasValidImage: rsp[25] !== 0,
      fwVer: readU32LE(rsp, 26),
      imageSize: readU32LE(rsp, 30),
      bootFailCnt: readU32LE(rsp, 34),
    };
  }

  async erase(addr, len, boardId) {
    const pkt = this._makePacket(IAP_SUBCMD.ERASE);
    writeU32LE(pkt, 5, addr >>> 0);
    writeU32LE(pkt, 9, len >>> 0);
    writeU32LE(pkt, 13, boardId >>> 0);
    const rsp = await this._transact(pkt);
    return {
      addr: readU32LE(rsp, 6),
      len: readU32LE(rsp, 10),
    };
  }

  async writeChunk(addr, chunkBytes) {
    if (chunkBytes.length < 1 || chunkBytes.length > IAP_WRITE_MAX_CHUNK) {
      throw new Error(`Geçersiz IAP yazma parça boyutu: ${chunkBytes.length} (1–52 B).`);
    }
    const pkt = this._makePacket(IAP_SUBCMD.WRITE);
    writeU32LE(pkt, 5, addr >>> 0);
    pkt[9] = chunkBytes.length & 0xff;
    pkt[10] = 0;
    pkt[11] = 0;
    pkt.set(chunkBytes, IAP_WRITE_HDR_SIZE);
    const rsp = await this._transact(pkt);
    return {
      addr: readU32LE(rsp, 6),
      len: rsp[10],
    };
  }

  async verify(imageSize, imageCrc32) {
    const pkt = this._makePacket(IAP_SUBCMD.VERIFY);
    writeU32LE(pkt, 5, imageSize >>> 0);
    writeU32LE(pkt, 9, imageCrc32 >>> 0);
    const rsp = await this._transact(pkt);
    return {
      calcCrc32: readU32LE(rsp, 6),
      imageSize: readU32LE(rsp, 10),
      fwVer: readU32LE(rsp, 14),
    };
  }

  async commit() {
    const pkt = this._makePacket(IAP_SUBCMD.COMMIT);
    const rsp = await this._transact(pkt);
    return {
      activeSeq: readU32LE(rsp, 6),
    };
  }

  async reboot(mode = 0) {
    const pkt = this._makePacket(IAP_SUBCMD.REBOOT);
    pkt[5] = mode & 0xff;
    const rsp = await this._transact(pkt);
    return {
      mode: rsp[6],
    };
  }

  /**
   * Tam IAP yazılım yükleme akışı:
   *   1. İmaj başlığı ve gövde CRC-32 ön doğrulaması
   *   2. INFO ile bootloader ve kart kimliği sorgusu
   *   3. ERASE (BEGIN) — 4 KB hizalı sektör silme
   *   4. WRITE (DATA) — 52 B (veya yapılandırılmış 48 B) parçalarla yazma
   *   5. VERIFY + COMMIT (END) — Flash CRC-32 doğrulama ve DataFlash A/B onay
   *   6. REBOOT — Uygulamayı başlatma
   */
  async flashFirmware(binBytes, { onProgress, onStatus } = {}) {
    const bytes = toBytes(binBytes);
    onStatus?.('İmaj başlığı ve CRC-32 doğrulanıyor…');
    const header = IapV2Client.parseImageHeader(bytes);

    if (!this.connected) {
      onStatus?.('Bootloader cihazı seçiliyor…');
      await this.connect();
    }

    onStatus?.('Bootloader bilgisi okunuyor…');
    const info = await this.getInfo();
    if (info.boardId !== IAP_BOARD.UNKNOWN && info.boardId !== header.boardId) {
      throw new Error(
        `Kart kimliği uyuşmuyor: cihaz=${info.boardId}, yazılım=${header.boardId} (${header.boardName}).`
      );
    }

    const appBase = info.appBase || IAP_APP_BASE;
    const sectorSize = info.sectorSize || IAP_FLASH_SECTOR_SIZE;
    const eraseLen = Math.ceil(header.imageSize / sectorSize) * sectorSize;

    onStatus?.(`Uygulama alanı siliniyor (${eraseLen} B)…`);
    onProgress?.({ phase: 'erase', bytesSent: 0, totalBytes: header.imageSize, percent: 0 });
    await this.erase(appBase, eraseLen, header.boardId);

    const step = Math.min(IAP_WRITE_MAX_CHUNK, Math.max(4, this.chunkSize & ~3));
    onStatus?.(`Yazılım aktarılıyor (${header.imageSize} B)…`);
    for (let off = 0; off < header.imageSize; off += step) {
      const len = Math.min(step, header.imageSize - off);
      const chunk = bytes.subarray(off, off + len);
      await this.writeChunk(appBase + off, chunk);
      const bytesSent = off + len;
      const percent = Math.round((bytesSent / header.imageSize) * 100);
      onProgress?.({
        phase: 'write',
        bytesSent,
        totalBytes: header.imageSize,
        percent,
      });
    }

    onStatus?.('Flash bütünlüğü (CRC-32) doğrulanıyor…');
    const verified = await this.verify(header.imageSize, header.imageCrc32);
    if (verified.calcCrc32 !== header.imageCrc32) {
      throw new Error(formatIapError(IAP_STATUS.ERR_CRC));
    }

    onStatus?.('Yeni yazılım onaylanıyor (COMMIT)…');
    const committed = await this.commit();

    onStatus?.('Cihaz yeniden başlatılıyor…');
    await this.reboot(0);

    onProgress?.({
      phase: 'done',
      bytesSent: header.imageSize,
      totalBytes: header.imageSize,
      percent: 100,
    });
    onStatus?.(`Yazılım v${header.fwVerString} başarıyla yüklendi.`);

    return {
      ok: true,
      boardId: header.boardId,
      boardName: header.boardName,
      fwVer: header.fwVer,
      fwVerString: header.fwVerString,
      imageSize: header.imageSize,
      crc32: header.imageCrc32,
      activeSeq: committed.activeSeq,
    };
  }
}
