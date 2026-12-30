import test from 'node:test';
import assert from 'node:assert/strict';

import {
  V2_BLE_CTRL_CHAR_UUID,
  V2_BLE_SERVICE_UUID,
  V2_BLE_STATUS_CHAR_UUID,
  V2_HALL_PROFILE_SIZE,
  V2_PID_BOOT_DONGLE,
  V2_PID_BOOT_KBD,
  V2_PID_DONGLE,
  V2_PID_KEYBOARD,
  V2_STREAM_MASK,
  V2_STUDIO_CTRL,
  V2_STUDIO_OP,
  V2_USB_VID,
  V2_VENDOR_MAGIC,
  V2_VENDOR_USAGE_PAGE,
  V2_VENDOR_VERSION,
  V2_VERR,
  V2_VMSG,
  buildLightingProfiles,
  crc32IEEE,
  decodeV2HallProfile,
  decodeV2ProtoCtrlFrame,
  decodeV2TelemetryBin,
  encodeV2HallProfile,
  encodeV2ProfileChunks,
  encodeV2ProtoCtrlFrame,
  encodeV2VendorPacket,
} from '../js/protocol.js';
import { WebHidV2Transport, isWebHidSupported } from '../js/webhid_v2.js';
import {
  IAP_APP_BASE,
  IAP_BOARD,
  IAP_IMG_HDR_SIZE,
  IAP_STATUS,
  IAP_SUBCMD,
  IapV2Client,
  buildIapImageHeader,
} from '../js/iap_v2.js';
import { BleTransport } from '../js/ble.js';
import { SerialTransport } from '../js/serial.js';
import { createDeviceManager } from '../js/device.js';
import { createStore } from '../js/state.js';

function makeV2TestConfig() {
  const layers = Array.from({ length: 4 }, (_, i) => ({
    name: `Layer ${i + 1}`,
    keys: Array(12).fill(''),
    left: '',
    right: '',
    push: '',
    light: { effect: 'Sabit', color: '#11AAFF', brightness: 80, speed: 50 },
    keyBehaviors: Array.from({ length: 12 }, () => ({
      mode: 'normal',
      secondAction: '',
      secondPoint: 75,
      primaryKey: null,
      secondaryKey: null,
    })),
    game: { enabled: false, forward: 4, left: 1, back: 5, right: 9, deadzone: 10, runPoint: 75 },
    socdSettings: { enabled: false, a: 0, b: 1 },
  }));

  const hall = Array.from({ length: 12 }, () => ({
    mode: 'Geleneksel',
    point: 50,
    hysteresis: 5,
    press: 5,
    release: 5,
    min: 5,
    max: 95,
  }));

  const calibration = Array.from({ length: 12 }, () => ({ free: 2600, pressed: 3500 }));

  return {
    lightingIdleCode: 0,
    testChannelMap: null,
    layers,
    hall,
    mode: 'Hibrit',
    idle: 15,
    brightness: 100,
    calibration,
  };
}

function u16LE(b, o) {
  return b[o] | (b[o + 1] << 8);
}

function u32LE(b, o) {
  return (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
}

function putU16LE(b, o, v) {
  b[o] = v & 0xff;
  b[o + 1] = (v >>> 8) & 0xff;
}

function putU32LE(b, o, v) {
  b[o] = v & 0xff;
  b[o + 1] = (v >>> 8) & 0xff;
  b[o + 2] = (v >>> 16) & 0xff;
  b[o + 3] = (v >>> 24) & 0xff;
}

function makeMockHidDevice({ vendorId = V2_USB_VID, productId = V2_PID_KEYBOARD, productName = 'Macropad v2', onReport }) {
  const listeners = new Set();
  const sentReports = [];
  const dev = {
    vendorId,
    productId,
    productName,
    opened: false,
    sentReports,
    async open() {
      this.opened = true;
    },
    async close() {
      this.opened = false;
    },
    addEventListener(type, fn) {
      if (type === 'inputreport') listeners.add(fn);
    },
    removeEventListener(type, fn) {
      if (type === 'inputreport') listeners.delete(fn);
    },
    emitInput(pktBytes) {
      const u8 = pktBytes instanceof Uint8Array ? pktBytes : Uint8Array.from(pktBytes);
      const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
      for (const fn of [...listeners]) {
        fn({ device: dev, reportId: 0, data: dv });
      }
    },
    async sendReport(reportId, data) {
      assert.equal(reportId, 0);
      const copy = new Uint8Array(data);
      sentReports.push(copy);
      if (onReport) {
        const rsp = onReport(copy, dev);
        if (rsp) {
          queueMicrotask(() => dev.emitInput(rsp));
        }
      }
    },
  };
  return dev;
}

test('v2 sabitleri ve IEEE 802.3 CRC-32 (0xEDB88320) doğrulaması', () => {
  assert.equal(V2_USB_VID, 0x1a86);
  assert.equal(V2_PID_KEYBOARD, 0xfe10);
  assert.equal(V2_PID_DONGLE, 0xfe11);
  assert.equal(V2_PID_BOOT_KBD, 0xfe12);
  assert.equal(V2_PID_BOOT_DONGLE, 0xfe13);
  assert.equal(V2_VENDOR_USAGE_PAGE, 0xff00);
  assert.equal(V2_BLE_SERVICE_UUID, '57484500-5632-4d41-4352-4f5041445632');
  assert.equal(V2_BLE_CTRL_CHAR_UUID, '57484501-5632-4d41-4352-4f5041445632');
  assert.equal(V2_BLE_STATUS_CHAR_UUID, '57484502-5632-4d41-4352-4f5041445632');
  assert.equal(V2_VMSG.TELEMETRY_BIN, 0x01);
  assert.equal(V2_VMSG.PING, 0x10);
  assert.equal(V2_VMSG.READ_PROFILE, 0x15);
  assert.equal(V2_VMSG.SET_RGB_FRAME, 0x17);
  assert.equal(V2_VMSG.RSP_READ_PROFILE, 0x95);
  assert.equal(V2_VMSG.RSP_ERROR, 0xff);

  assert.equal(crc32IEEE(new TextEncoder().encode('123456789')), 0xcbf43926);
  assert.equal(crc32IEEE(new Uint8Array(0)), 0x00000000);
});

test('v2 772 B Hall profili encode/decode round-trip (hall_core.c birebir)', () => {
  const cfg = makeV2TestConfig();
  cfg.layers[0].keys[0] = 'Kaydet'; // usage=22 ('s'), mods=8 (Cmd)
  cfg.layers[0].keys[1] = 'Oynat / Duraklat'; // consumer 0xf0, mods=0
  cfg.layers[0].keys[2] = 'Test · A'; // usage=4, mods=0
  cfg.layers[0].keyBehaviors[2] = {
    mode: 'twoStage',
    secondAction: 'Test · Shift B',
    secondPoint: 82,
    primaryKey: null,
    secondaryKey: null,
  };
  cfg.layers[0].keyBehaviors[3] = { mode: 'axis', axis: 2, secondAction: '', secondPoint: 75 };
  cfg.layers[0].socdSettings = { enabled: true, a: 0, b: 2 };
  cfg.hall[2] = { mode: 'Rapid Trigger', point: 35, hysteresis: 4, press: 8, release: 12, min: 10, max: 90 };
  cfg.calibration[2] = { free: 2633, pressed: 3533 };

  const blob = encodeV2HallProfile(cfg);
  assert.equal(blob.length, V2_HALL_PROFILE_SIZE);

  // Ham bayt dizilimi kontrolü (hall_core.c)
  const k2 = 2 * 16;
  assert.equal(u16LE(blob, k2), 2633);
  assert.equal(u16LE(blob, k2 + 2), 3533);
  assert.equal(blob[k2 + 4], 4); // 'A'
  assert.equal(blob[k2 + 5], 0);
  assert.equal(blob[k2 + 6], 35);
  assert.equal(blob[k2 + 7], 4);
  assert.equal(blob[k2 + 8], 5); // 'B'
  assert.equal(blob[k2 + 9], 2); // Shift
  assert.equal(blob[k2 + 10], 82);
  assert.equal(blob[k2 + 11], 0x40 | 0x80 | 0); // RT + SOCD partner=0
  assert.deepEqual(Array.from(blob.slice(k2 + 12, k2 + 16)), [8, 12, 10, 90]);

  // Boş tuş kaydı tam 16 sıfır olmalı (hall_core.c line 15)
  assert.ok(blob.slice(5 * 16, 6 * 16).every((b) => b === 0));

  // CRC-32LE kontrolü
  assert.equal(u32LE(blob, 768), crc32IEEE(blob.subarray(0, 768)));

  const decoded = decodeV2HallProfile(blob);
  assert.equal(decoded.valid, true);
  assert.equal(decoded.layers.length, 4);
  assert.deepEqual(decoded.layers[0].socd, { enabled: true, a: 0, b: 2 });
  assert.equal(decoded.layers[0].keys[0].usage, 22);
  assert.equal(decoded.layers[0].keys[0].modifiers, 8);
  assert.equal(decoded.layers[0].keys[0].socdPartner, 2);
  assert.equal(decoded.layers[0].keys[1].usage, 0xf0);
  assert.equal(decoded.layers[0].keys[2].rapidTrigger, true);
  assert.equal(decoded.layers[0].keys[2].usage2, 5);
  assert.equal(decoded.layers[0].keys[2].point2, 82);
  assert.equal(decoded.layers[0].keys[3].axis, 2);
  assert.equal(decoded.layers[0].keys[5].configured, false);

  // Bozuk CRC reddedilmeli
  const bad = new Uint8Array(blob);
  bad[10] ^= 0x01;
  assert.throws(() => decodeV2HallProfile(bad), /CRC-32/);

  // Geçersiz kalibrasyon aralığı (< 30) reddedilmeli
  cfg.calibration[0] = { free: 2000, pressed: 2010 };
  assert.throws(() => encodeV2HallProfile(cfg), /kalibrasyon/);
});

test('v2 Vendor paketi, proto_control, 0x01 telemetri ve profil parçaları', () => {
  const vpkt = encodeV2VendorPacket(V2_VMSG.PING, 7, [1, 2, 3, 4]);
  assert.equal(vpkt.length, 64);
  assert.deepEqual(Array.from(vpkt.slice(0, 8)), [0x57, 0x01, 0x10, 7, 1, 2, 3, 4]);

  const ctrl = encodeV2ProtoCtrlFrame(V2_STUDIO_CTRL.ACTIVE_LAYER, 0x1234, [2, 1]);
  assert.deepEqual(Array.from(ctrl), [0x01, 2, 0x34, 0x12, 2, 2, 1]);
  const decCtrl = decodeV2ProtoCtrlFrame(ctrl);
  assert.equal(decCtrl.type, 2);
  assert.equal(decCtrl.txId, 0x1234);
  assert.deepEqual(Array.from(decCtrl.data), [2, 1]);

  // 0x01 ikili telemetri çözümleme (usb_vendor_proto.c:34-92)
  const telemRaw = new Uint8Array(64);
  telemRaw[0] = 0x57;
  telemRaw[1] = 0x01;
  telemRaw[2] = 0x01;
  telemRaw[3] = 42; // seq
  putU32LE(telemRaw, 4, 123456);
  putU16LE(telemRaw, 8, 3305); // vana_mv
  putU16LE(telemRaw, 10, 4120); // vbat_mv
  putU16LE(telemRaw, 12, 0x0005); // active_mask (keys 0 & 2)
  telemRaw[14] = 0x07; // charging | vbus | hs
  telemRaw[15] = 2; // active_layer
  for (let i = 0; i < 12; i++) {
    putU16LE(telemRaw, 16 + i * 2, 2000 + i * 10);
    telemRaw[40 + i] = i * 20;
  }
  const telem = decodeV2TelemetryBin(telemRaw);
  assert.equal(telem.seq, 42);
  assert.equal(telem.timeMs, 123456);
  assert.equal(telem.vanaMv, 3305);
  assert.equal(telem.vbatMv, 4120);
  assert.equal(telem.activeMask, 0x0005);
  assert.equal(telem.activeLayer, 2);
  assert.equal(telem.charging, true);
  assert.equal(telem.vbusPresent, true);
  assert.equal(telem.usbHighSpeed, true);
  assert.equal(telem.adc[11], 2110);
  assert.equal(telem.pos[11], 220);
  assert.equal(decodeV2TelemetryBin(new Uint8Array(64)), null);

  // 772 B profil parçalama: ceil(772 / 48) = 17 parça
  const blob = encodeV2HallProfile(makeV2TestConfig());
  const chunks = encodeV2ProfileChunks(blob, 10);
  assert.equal(chunks.length, 17);
  assert.equal(chunks[0][1], V2_STUDIO_CTRL.PROFILE_CHUNK);
  assert.equal(chunks[0][4], 5 + 48);
  assert.equal(chunks[16][4], 5 + 4);
  assert.equal(u16LE(chunks[16], 8), 768); // offset = 768
});

test('WebHidV2Transport: ping, getInfo, sendProfile, readProfile (0x15/0x95) ve 0x01 telemetri', async () => {
  const cfg = makeV2TestConfig();
  cfg.layers[0].keys[0] = 'Kaydet';
  cfg.layers[1].keys[4] = 'Test · Z';
  const expectedBlob = encodeV2HallProfile(cfg);
  const storedProfile = new Uint8Array(V2_HALL_PROFILE_SIZE);
  let lastOp = null;
  let lastRgb = null;
  let lastRgbFrame = null;

  const mockDev = makeMockHidDevice({
    onReport(req) {
      const cmd = req[2];
      const tag = req[3];
      const rsp = new Uint8Array(64);
      rsp[0] = V2_VENDOR_MAGIC;
      rsp[1] = V2_VENDOR_VERSION;
      rsp[3] = tag;

      if (cmd === V2_VMSG.PING) {
        rsp[2] = V2_VMSG.RSP_PONG;
        rsp[4] = V2_VERR.OK;
        rsp[5] = 1;
        rsp[6] = 1;
        rsp[7] = V2_STREAM_MASK.BIN;
        rsp.set(req.subarray(4, 8), 8);
        putU16LE(rsp, 12, 1000);
        return rsp;
      }
      if (cmd === V2_VMSG.GET_INFO) {
        rsp[2] = V2_VMSG.RSP_INFO;
        rsp[4] = V2_VERR.OK;
        rsp[5] = 0x85;
        rsp[6] = 0x21;
        rsp[7] = 12;
        rsp[8] = 4;
        rsp[9] = 1;
        rsp[10] = 1;
        rsp[11] = V2_STREAM_MASK.BIN;
        putU32LE(rsp, 12, 62400000);
        putU16LE(rsp, 16, 1000);
        putU16LE(rsp, 18, 20);
        return rsp;
      }
      if (cmd === V2_VMSG.STREAM_CFG) {
        rsp[2] = V2_VMSG.RSP_STREAM_CFG;
        rsp[4] = V2_VERR.OK;
        rsp[5] = req[4];
        rsp[6] = req[5];
        rsp[7] = req[6];
        return rsp;
      }
      if (cmd === V2_VMSG.SET_LAYER) {
        rsp[2] = V2_VMSG.RSP_SET_LAYER;
        rsp[4] = V2_VERR.OK;
        rsp[5] = req[4];
        return rsp;
      }
      if (cmd === V2_VMSG.SET_RGB_FRAME) {
        lastRgbFrame = { enabled: req[4] === 1, rgb: req.slice(5, 41) };
        rsp[2] = V2_VMSG.RSP_SET_RGB_FRAME;
        rsp[4] = V2_VERR.OK;
        rsp[5] = req[4];
        return rsp;
      }
      if (cmd === V2_VMSG.PROTO_CTRL) {
        const flen = req[4];
        const frame = decodeV2ProtoCtrlFrame(req.subarray(5, 5 + flen));
        if (frame.type === V2_STUDIO_CTRL.PROFILE_CHUNK) {
          const offset = u16LE(frame.data, 3);
          const chunk = frame.data.subarray(5);
          storedProfile.set(chunk, offset);
        } else if (frame.type === V2_STUDIO_CTRL.LIGHT_PROFILE) {
          lastRgb = Array.from(frame.data);
        } else if (frame.type === V2_STUDIO_CTRL.STUDIO_OP) {
          lastOp = frame.data[0];
        }
        rsp[2] = V2_VMSG.RSP_PROTO_CTRL;
        rsp[4] = V2_VERR.OK;
        const ack = encodeV2ProtoCtrlFrame(V2_STUDIO_CTRL.APP_RESULT, frame.txId, [0]);
        rsp[5] = ack.length;
        rsp.set(ack, 6);
        return rsp;
      }
      if (cmd === V2_VMSG.READ_PROFILE) {
        const offset = u16LE(req, 4);
        const reqLen = req[6];
        const take = Math.min(reqLen, V2_HALL_PROFILE_SIZE - offset);
        rsp[2] = V2_VMSG.RSP_READ_PROFILE;
        rsp[4] = V2_VERR.OK;
        putU16LE(rsp, 5, V2_HALL_PROFILE_SIZE);
        putU16LE(rsp, 7, offset);
        rsp[9] = take;
        rsp.set(storedProfile.subarray(offset, offset + take), 10);
        return rsp;
      }
      return null;
    },
  });

  let requestedFilters = null;
  const origHid = navigator.hid;
  Object.defineProperty(navigator, 'hid', {
    configurable: true,
    value: {
      addEventListener() {},
      removeEventListener() {},
      async requestDevice(opts) {
        requestedFilters = opts.filters;
        return [mockDev];
      },
    },
  });

  try {
    assert.equal(isWebHidSupported(), true);
    const sensorFrames = [];
    const transport = new WebHidV2Transport({
      onSensorFrame: (f) => sensorFrames.push(f),
    });

    await transport.connect();
    assert.deepEqual(requestedFilters, [
      { vendorId: 0x1a86, productId: 0xfe10, usagePage: 0xff00 },
      { vendorId: 0x1a86, productId: 0xfe11, usagePage: 0xff00 },
    ]);

    const pong = await transport.ping([0xde, 0xad, 0xbe, 0xef]);
    assert.equal(pong.highSpeed, true);
    assert.deepEqual(Array.from(pong.echo), [0xde, 0xad, 0xbe, 0xef]);

    const info = await transport.getInfo();
    assert.equal(info.hwRev, 0x21);
    assert.equal(info.sysclkHz, 62400000);

    const sc = await transport.setStreamCfg(V2_STREAM_MASK.BIN, 25);
    assert.equal(sc.periodMs, 25);

    const lay = await transport.setLayer(2, false);
    assert.equal(lay.layer, 2);

    await transport.sendRgb(1, 200, 10, 20, 30, true);
    assert.deepEqual(lastRgb, [1, 200, 10, 20, 30, 1, 0]);

    const frame36 = new Uint8Array(36).fill(0x55);
    await transport.sendRgbFrame(true, frame36);
    assert.equal(lastRgbFrame.enabled, true);
    assert.equal(lastRgbFrame.rgb[0], 0x55);

    const progressSteps = [];
    await transport.sendProfile(expectedBlob, (p) => progressSteps.push(p));
    assert.equal(progressSteps.at(-1).percent, 100);
    assert.deepEqual(storedProfile, expectedBlob);

    const readBack = await transport.readProfile();
    assert.deepEqual(readBack.bytes, expectedBlob);
    assert.equal(readBack.profile.layers[1].keys[4].usage, 29); // 'Z'

    await transport.sendOp(V2_STUDIO_OP.ENTER_IAP);
    assert.equal(lastOp, V2_STUDIO_OP.ENTER_IAP);

    // Gelen 0x01 ikili telemetri kancaya iletilmeli
    const telemPkt = new Uint8Array(64);
    telemPkt[0] = 0x57;
    telemPkt[1] = 0x01;
    telemPkt[2] = 0x01;
    telemPkt[3] = 9;
    putU16LE(telemPkt, 16, 2700);
    mockDev.emitInput(telemPkt);
    assert.equal(sensorFrames.length, 1);
    assert.equal(sensorFrames[0].adc[0], 2700);

    await transport.disconnect();
  } finally {
    Object.defineProperty(navigator, 'hid', { configurable: true, value: origHid });
  }
});

test('IapV2Client: imaj başlığı doğrulama, tam mock IAP yükleme ve bozuk başlık/board reddi', async () => {
  const payload = new Uint8Array(300);
  payload[0] = 0x6f; // RISC-V j komutu (0x00000000 / 0xFFFFFFFF değil)
  payload[1] = 0x00;
  payload[2] = 0x40;
  payload[3] = 0x00;
  for (let i = 4; i < payload.length; i++) payload[i] = (i * 17) & 0xff;

  const hdr = buildIapImageHeader({
    boardId: IAP_BOARD.KEYBOARD,
    fwVer: 0x00020103,
    payload,
  });
  const image = new Uint8Array(IAP_IMG_HDR_SIZE + payload.length);
  image.set(hdr, 0);
  image.set(payload, IAP_IMG_HDR_SIZE);

  const parsed = IapV2Client.parseImageHeader(image);
  assert.equal(parsed.boardId, IAP_BOARD.KEYBOARD);
  assert.equal(parsed.fwVerString, '2.1.3');
  assert.equal(parsed.imageSize, image.length);

  // Bozuk magic reddi
  const badMagic = new Uint8Array(image);
  badMagic[0] = 0x00;
  assert.throws(() => IapV2Client.parseImageHeader(badMagic), /magic/i);

  // Bozuk gövde CRC reddi
  const badCrc = new Uint8Array(image);
  badCrc[IAP_IMG_HDR_SIZE + 10] ^= 0xff;
  assert.throws(() => IapV2Client.parseImageHeader(badCrc), /CRC-32/);

  // Sahte CH585M bootloader (iap_proto.c durum makinesi)
  const flashBuf = new Uint8Array(8192).fill(0xff);
  const subcmdsSeen = [];
  let rebooted = false;
  let simBoardId = IAP_BOARD.KEYBOARD;

  const bootDev = makeMockHidDevice({
    productId: V2_PID_BOOT_KBD,
    productName: 'Macropad IAP',
    onReport(req) {
      assert.equal(req[2], V2_VMSG.IAP_REQ);
      const seq = req[3];
      const sub = req[4];
      subcmdsSeen.push(sub);
      const rsp = new Uint8Array(64);
      rsp[0] = V2_VENDOR_MAGIC;
      rsp[1] = V2_VENDOR_VERSION;
      rsp[2] = V2_VMSG.RSP_IAP;
      rsp[3] = seq;
      rsp[4] = sub;
      rsp[5] = IAP_STATUS.OK;

      if (sub === IAP_SUBCMD.INFO) {
        rsp[6] = 1;
        rsp[7] = simBoardId;
        putU32LE(rsp, 8, IAP_APP_BASE);
        putU32LE(rsp, 12, 0x00070000);
        putU32LE(rsp, 16, 4096);
        putU32LE(rsp, 20, 256);
        return rsp;
      }
      if (sub === IAP_SUBCMD.ERASE) {
        const reqBoard = u32LE(req, 13);
        if (reqBoard !== simBoardId) {
          rsp[5] = IAP_STATUS.ERR_BOARD_ID;
          return rsp;
        }
        flashBuf.fill(0xff);
        putU32LE(rsp, 6, u32LE(req, 5));
        putU32LE(rsp, 10, u32LE(req, 9));
        return rsp;
      }
      if (sub === IAP_SUBCMD.WRITE) {
        const addr = u32LE(req, 5);
        const len = req[9];
        const off = addr - IAP_APP_BASE;
        flashBuf.set(req.subarray(12, 12 + len), off);
        putU32LE(rsp, 6, addr);
        rsp[10] = len;
        return rsp;
      }
      if (sub === IAP_SUBCMD.VERIFY) {
        const expSize = u32LE(req, 5);
        const calcCrc = crc32IEEE(flashBuf.subarray(IAP_IMG_HDR_SIZE, expSize));
        putU32LE(rsp, 6, calcCrc);
        putU32LE(rsp, 10, expSize);
        putU32LE(rsp, 14, 0x00020103);
        return rsp;
      }
      if (sub === IAP_SUBCMD.COMMIT) {
        putU32LE(rsp, 6, 2);
        return rsp;
      }
      if (sub === IAP_SUBCMD.REBOOT) {
        rebooted = true;
        rsp[6] = req[5];
        return rsp;
      }
      rsp[5] = IAP_STATUS.ERR_UNKNOWN_CMD;
      return rsp;
    },
  });

  const client = new IapV2Client();
  await client.connect({ device: bootDev });
  const statuses = [];
  const progresses = [];
  const res = await client.flashFirmware(image, {
    onStatus: (s) => statuses.push(s),
    onProgress: (p) => progresses.push(p),
  });

  assert.equal(res.ok, true);
  assert.equal(res.activeSeq, 2);
  assert.equal(rebooted, true);
  assert.deepEqual(flashBuf.subarray(0, image.length), image);
  assert.equal(subcmdsSeen[0], IAP_SUBCMD.INFO);
  assert.equal(subcmdsSeen[1], IAP_SUBCMD.ERASE);
  assert.ok(subcmdsSeen.includes(IAP_SUBCMD.VERIFY));
  assert.ok(subcmdsSeen.includes(IAP_SUBCMD.COMMIT));
  assert.equal(subcmdsSeen.at(-1), IAP_SUBCMD.REBOOT);
  assert.equal(progresses.at(-1).percent, 100);
  assert.ok(statuses.length >= 4);

  // Yanlış board_id (Dongle cihazına Klavye imajı) reddedilmeli
  simBoardId = IAP_BOARD.DONGLE;
  await assert.rejects(() => client.flashFirmware(image), /Kart kimliği uyuşmuyor/);

  await client.disconnect();
});

test('BleTransport: İnceleme #5 coalescing kuyruğu ve v2 GATT otomatik tanıma', async () => {
  // 1) Coalescing testi (v1)
  const writes = [];
  let releaseFirstWrite;
  let writeIndex = 0;

  const fakeV1CmdChar = {
    async writeValueWithResponse(buf) {
      writes.push(new Uint8Array(buf));
      writeIndex += 1;
      if (writeIndex === 1) {
        await new Promise((r) => {
          releaseFirstWrite = r;
        });
      }
    },
  };

  const makeFakeBtDevice = (isV2) => ({
    name: isV2 ? 'Macropad v2' : 'Wireless HE',
    addEventListener() {},
    removeEventListener() {},
    gatt: {
      connected: true,
      async connect() {
        return {
          async getPrimaryService(uuid) {
            if (!isV2 && uuid === 'c49b0001-6a38-46af-a8f1-2996df5a00a1') {
              return {
                async getCharacteristic(cuuid) {
                  if (cuuid === 'c49b0002-6a38-46af-a8f1-2996df5a00a1') return fakeV1CmdChar;
                  throw new Error('no slots');
                },
              };
            }
            if (isV2 && uuid === V2_BLE_SERVICE_UUID) {
              return {
                async getCharacteristic(cuuid) {
                  if (cuuid === V2_BLE_CTRL_CHAR_UUID) {
                    return {
                      async writeValueWithResponse(buf) {
                        writes.push(new Uint8Array(buf));
                      },
                    };
                  }
                  if (cuuid === V2_BLE_STATUS_CHAR_UUID) {
                    return {
                      properties: { notify: false },
                      addEventListener() {},
                      removeEventListener() {},
                    };
                  }
                  throw new Error('unknown char');
                },
              };
            }
            throw new Error('NotFoundError');
          },
        };
      },
      disconnect() {
        this.connected = false;
      },
    },
  });

  const origBt = navigator.bluetooth;
  let currentDev = makeFakeBtDevice(false);
  Object.defineProperty(navigator, 'bluetooth', {
    configurable: true,
    value: { async requestDevice() { return currentDev; } },
  });

  try {
    const ble = new BleTransport();
    await ble.connect();
    assert.equal(ble.protocolVersion, 'v1');

    const cfg = makeV2TestConfig();
    const profA = buildLightingProfiles(cfg);
    cfg.layers[0].light.color = '#FF0000';
    const profB = buildLightingProfiles(cfg);

    // İlk komut inFlight iken 2 katman ve 2 ışık isteği gönder -> düşmeden son değerlere birleşmeli
    const pFirst = ble.selectLayer(0);
    const pLay1 = ble.selectLayer(1);
    const pLay2 = ble.selectLayer(3);
    const pLightA = ble.sendLights(profA);
    const pLightB = ble.sendLights(profB);

    releaseFirstWrite();
    const results = await Promise.all([pFirst, pLay1, pLay2, pLightA, pLightB]);
    assert.deepEqual(results, [true, true, true, true, true]);

    // Yazılanlar: 1 (layer 0) + 1 (birleştirilmiş layer 3) + 4 (birleştirilmiş profB) = 6 çerçeve
    assert.equal(writes.length, 6);
    assert.equal(writes[0][3], 0); // layer 0
    assert.equal(writes[1][3], 3); // layer 1 atlandı, layer 3 gitti
    assert.equal(writes[2][6], 1); // Sabit
    assert.equal(writes[2][7], 0xff); // profB R=255
    await ble.disconnect();

    // 2) v2 GATT otomatik tanıma ve encodeV2ProtoCtrlFrame gönderimi
    writes.length = 0;
    currentDev = makeFakeBtDevice(true);
    await ble.connect();
    assert.equal(ble.protocolVersion, 'v2');

    assert.equal(await ble.selectLayer(2, true), true);
    const f0 = decodeV2ProtoCtrlFrame(writes[0]);
    assert.equal(f0.type, V2_STUDIO_CTRL.ACTIVE_LAYER);
    assert.deepEqual(Array.from(f0.data), [2, 1]);

    assert.equal(await ble.sendLights(profB, 0), true);
    const f1 = decodeV2ProtoCtrlFrame(writes[1]);
    assert.equal(f1.type, V2_STUDIO_CTRL.LIGHT_PROFILE);
    assert.equal(f1.data[2], 0xff); // R=255

    await ble.disconnect();
  } finally {
    Object.defineProperty(navigator, 'bluetooth', { configurable: true, value: origBt });
  }
});

test('SerialTransport: İnceleme #6 kapatma sırasında aktif yazıcı iptali ve _writingPeriodic koruması', async () => {
  let aborted = false;
  let closed = false;
  let writerLocked = false;

  const stalledWritable = {
    getWriter() {
      writerLocked = true;
      return {
        write() {
          return new Promise(() => {
            // Bilerek takılı kalan USB yazması
          });
        },
        async abort() {
          aborted = true;
          writerLocked = false;
        },
        releaseLock() {
          writerLocked = false;
        },
      };
    },
  };

  let readCtrl;
  const fakePort = {
    getInfo: () => ({ usbVendorId: 0x303a, usbProductId: 0x1001 }),
    readable: new ReadableStream({
      start(c) {
        readCtrl = c;
      },
    }),
    writable: stalledWritable,
    async open() {},
    async close() {
      assert.equal(writerLocked, false, 'port.close() sırasında yazıcı kilidi serbest olmalı');
      closed = true;
    },
  };

  const origSerial = navigator.serial;
  Object.defineProperty(navigator, 'serial', {
    configurable: true,
    value: {
      addEventListener() {},
      removeEventListener() {},
      async getPorts() { return [fakePort]; },
      async requestPort() { return fakePort; },
    },
  });

  try {
    const tr = new SerialTransport();
    await tr.connect({ port: fakePort, autoReconnect: false });
    // _openPort ilk APP,1 yazmasını başlattı ve şu an stalledWritable üzerinde takılı
    await new Promise((r) => setTimeout(r, 20));
    assert.equal(writerLocked, true);

    await tr.disconnect();
    assert.equal(aborted, true);
    assert.equal(closed, true);
    assert.equal(tr._writingPeriodic, false);
    void readCtrl;
  } finally {
    Object.defineProperty(navigator, 'serial', { configurable: true, value: origSerial });
  }
});

test('device.js: v2 HID entegrasyonu, merkezi layer:change koruması, lastBleLightsKey ve ölü kod temizliği', async () => {
  const store = createStore();
  let hidHandlers;
  const hidCalls = [];
  const bleCalls = [];
  let bleSendLightsResult = false;
  let bleHandlers;

  const cfg = store.get('config');
  cfg.layers[0].keys[0] = 'Kaydet';
  cfg.calibration[0] = { free: 2600, pressed: 3500 };

  class MockHid {
    constructor(h) {
      hidHandlers = h;
      this.connected = false;
      this.device = null;
    }
    async connect() {
      this.connected = true;
      this.device = { opened: true };
      hidHandlers.onStatus({ connected: true, info: 'Macropad v2 Klavye' });
      return { label: 'Macropad v2 Klavye' };
    }
    async disconnect() {
      this.connected = false;
      this.device = null;
      hidHandlers.onStatus({ connected: false, info: 'Bağlı değil' });
    }
    async setStreamCfg(mask, periodMs) {
      hidCalls.push(['stream', mask, periodMs]);
      return { ok: true };
    }
    async setLayer(layer, save) {
      hidCalls.push(['layer', layer, save]);
      return { ok: true, layer };
    }
    async sendRgb(mode, bri, r, g, b, save) {
      hidCalls.push(['rgb', mode, bri, r, g, b, save]);
      return { ok: true };
    }
    async sendProfile(blob) {
      hidCalls.push(['profile', blob.length]);
      return true;
    }
    async readProfile() {
      const blob = encodeV2HallProfile(store.get('config'));
      return { bytes: blob, profile: decodeV2HallProfile(blob), crc32: u32LE(blob, 768) };
    }
    async sendOp(op) {
      hidCalls.push(['op', op]);
      return { ok: true };
    }
  }

  class MockBle {
    constructor(h) {
      bleHandlers = h;
      this.connected = false;
      this.device = null;
      this.protocolVersion = 'v1';
    }
    async connect() {
      this.connected = true;
      this.device = {};
      bleHandlers.onStatus({ connected: true, info: 'Mock BLE' });
      return { label: 'Mock BLE' };
    }
    async disconnect() {
      this.connected = false;
      this.device = null;
      bleHandlers.onStatus({ connected: false, info: 'Bağlı değil' });
    }
    async selectLayer(layer) {
      bleCalls.push(['layer', layer]);
      return true;
    }
    async sendLights(profiles) {
      bleCalls.push(['lights', profiles.length]);
      return bleSendLightsResult;
    }
    async writeLayer(layer, bytes) {
      bleCalls.push(['writeLayer', layer, bytes.length]);
      return true;
    }
  }

  const dev = createDeviceManager(store, {
    WebHidV2Transport: MockHid,
    BleTransport: MockBle,
  });

  // İnceleme #17: ölü tryAutoReconnectSerial kaldırılmış olmalı
  assert.equal(dev.tryAutoReconnectSerial, undefined);

  // 1) WebHID v2 akışı
  const frames = [];
  store.on('sensor:frame', (f) => frames.push(f));

  await dev.connectHid();
  assert.equal(dev.kind, 'hid');
  assert.equal(dev.connected, true);

  // Merkezi layer:change -> cihaza gider
  store.set('layer', 2);
  assert.ok(hidCalls.some((c) => c[0] === 'layer' && c[1] === 2));

  // Cihazdan gelen katman değişimi geri gönderilmemeli (applyingDeviceLayer koruması)
  const layerCallsBefore = hidCalls.filter((c) => c[0] === 'layer').length;
  hidHandlers.onLayerStatus({ layer: 1, pressed: false });
  assert.equal(store.get('layer'), 1);
  assert.equal(hidCalls.filter((c) => c[0] === 'layer').length, layerCallsBefore);

  // v2 telemetri -> doğrudan KEY0..11 sırasıyla sensor:frame
  hidHandlers.onSensorFrame({
    seq: 7,
    adc: [10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120],
    pos: [0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 255],
    activeMask: 0x0800,
    vanaMv: 3300,
    vbatMv: 4100,
    flags: 0x06,
    activeLayer: 1,
    charging: false,
    vbusPresent: true,
    usbHighSpeed: true,
  });
  assert.equal(frames.length, 1);
  assert.deepEqual(frames[0].raw, [10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120]);
  assert.equal(frames[0].extra.v2, true);
  assert.equal(frames[0].extra.vbatMv, 4100);

  // writeHidProfile -> 772 B v2 profili gönderir
  const okWrite = await dev.writeHidProfile({ config: store.get('config') });
  assert.equal(okWrite, true);
  assert.ok(hidCalls.some((c) => c[0] === 'profile' && c[1] === 772));

  // readProfile ve enterIap
  const readRes = await dev.readProfile();
  assert.equal(readRes.bytes.length, 772);
  await dev.enterIap();
  assert.ok(hidCalls.some((c) => c[0] === 'op' && c[1] === V2_STUDIO_OP.ENTER_IAP));

  // 2) İnceleme #5: lastBleLightsKey yalnız ok === true olunca güncellenmeli
  await dev.connectBLE();
  assert.equal(dev.kind, 'ble');
  bleCalls.length = 0;

  bleSendLightsResult = false;
  dev.send('lighting', store.get('config'));
  await new Promise((r) => setTimeout(r, 10));
  assert.equal(bleCalls.filter((c) => c[0] === 'lights').length, 1);

  // Önceki başarısız olduğu için syncLighting aynı profili tekrar göndermeli
  bleSendLightsResult = true;
  dev.syncLighting();
  await new Promise((r) => setTimeout(r, 10));
  assert.equal(bleCalls.filter((c) => c[0] === 'lights').length, 2);

  // Şimdi ok===true ile key güncellendi -> aynı profil tekrar gönderilmemeli
  dev.syncLighting();
  await new Promise((r) => setTimeout(r, 10));
  assert.equal(bleCalls.filter((c) => c[0] === 'lights').length, 2);

  await dev.disconnect();
});
