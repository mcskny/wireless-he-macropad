import test from 'node:test';
import assert from 'node:assert/strict';

import {
  APPLE_EPOCH_OFFSET_MS,
  BAUD_RATE,
  BLE_COMMAND_CHAR_UUID,
  BLE_DEVICE_NAME,
  BLE_SERVICE_UUID,
  BLE_SLOTS_CHAR_UUID,
  BleSequenceCounter,
  TEST_CHANNEL_FOR_KEY,
  buildLightingProfiles,
  buildSerialCfgCommands,
  bytesToHex,
  crc16CcittFalse,
  decodeLayerProfile,
  encodeAllLayerProfiles,
  encodeAppHeartbeat,
  encodeBleCommandFrame,
  encodeBleLights,
  encodeBleSelectLayer,
  encodeBleWriteLayer,
  encodeDrivingPacket,
  encodeLayerProfile,
  encodeSerialLightControl,
  encodeSerialLighting,
  hexToBytes,
  mapChannelsToKeys,
  parseBleSlots,
  parseBridgeDiagnostics,
  parseCfgAck,
  parseLayerStatus,
  parseRateStatus,
  parseSensorPacket,
  parseSerialLine,
  resolveChannelMap,
  resolveHidAssignment,
  validateLightingProfiles,
} from '../js/protocol.js';
import { SerialTransport } from '../js/serial.js';
import { BleTransport } from '../js/ble.js';
import { DEMO_LABEL, createDemoSource, demoDepthToAdc } from '../js/demo_source.js';
import { createDeviceManager } from '../js/device.js';
import { createStore } from '../js/state.js';

function makeTestConfig() {
  const layers = Array.from({ length: 4 }, (_, i) => ({
    name: `Layer ${i + 1}`,
    keys: Array(12).fill(''),
    left: '',
    right: '',
    push: '',
    light: {
      effect: 'Sabit',
      color: '#A6F0CA',
      brightness: 60,
      speed: 50,
    },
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

  const calibration = Array.from({ length: 12 }, () => ({ free: 1900, pressed: 700 }));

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

test('Sabitler server.py ve BLEStudio.swift ile birebir uyumlu', () => {
  assert.equal(BAUD_RATE, 115200);
  assert.deepEqual(TEST_CHANNEL_FOR_KEY, [1, 3, 6, 9, 0, 4, 7, 10, 2, 5, 8, 11]);
  assert.equal(BLE_SERVICE_UUID, 'c49b0001-6a38-46af-a8f1-2996df5a00a1');
  assert.equal(BLE_COMMAND_CHAR_UUID, 'c49b0002-6a38-46af-a8f1-2996df5a00a1');
  assert.equal(BLE_SLOTS_CHAR_UUID, 'c49b0003-6a38-46af-a8f1-2996df5a00a1');
  assert.equal(BLE_DEVICE_NAME, 'Wireless HE');
});

test('test_serial_integration.py sensör paketleri (sıralı ve eski sırasız biçim)', () => {
  // tests/test_serial_integration.py satır 43 & 61
  const sequenced = parseSerialLine('K,42,100,101,102,103,104,105,106,107,108,109,110,111\r\n');
  assert.deepEqual(sequenced, {
    kind: 'sensor',
    seq: 42,
    values: [100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111],
  });

  const legacy = parseSerialLine('K,200,201,202,203,204,205,206,207,208,209,210,211\n');
  assert.deepEqual(legacy, {
    kind: 'sensor',
    seq: null,
    values: [200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211],
  });

  const maxSeq = parseSensorPacket('K,4294967295,0,4095,1,2,3,4,5,6,7,8,9,10');
  assert.equal(maxSeq.seq, 0xffffffff);
  assert.equal(maxSeq.values[1], 4095);

  // Hatalı paketler reddedilmeli
  assert.equal(parseSensorPacket('K,4294967296,0,0,0,0,0,0,0,0,0,0,0,0'), null);
  assert.equal(parseSensorPacket('K,1,4096,0,0,0,0,0,0,0,0,0,0,0'), null);
  assert.equal(parseSensorPacket('K,1,-1,0,0,0,0,0,0,0,0,0,0,0'), null);
  assert.equal(parseSensorPacket('K,1,1.5,0,0,0,0,0,0,0,0,0,0,0'), null);
  assert.equal(parseSensorPacket('K,1,2,3,4,5'), null);
});

test('Kanal eşleme (KEY0..11 <-> ham ADC kanalları)', () => {
  const adc = [10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21];
  assert.deepEqual(resolveChannelMap(null), TEST_CHANNEL_FOR_KEY);
  assert.deepEqual(resolveChannelMap([0, 0, 1]), TEST_CHANNEL_FOR_KEY);
  assert.deepEqual(mapChannelsToKeys(adc), [11, 13, 16, 19, 10, 14, 17, 20, 12, 15, 18, 21]);
});

test('P (hız), D (köprü), L (katman) ve R,CFG durum paketleri', () => {
  const rate11 = parseSerialLine('P,7,1,1,1,1,1000,998,2,0,1000');
  assert.deepEqual(rate11, {
    kind: 'rate_status',
    epoch: 7,
    active: true,
    app_open: true,
    gate_enabled: true,
    stats_valid: true,
    scans: 1000,
    submitted: 998,
    skipped: 2,
    replaced: 0,
    interval_ms: 1000,
    gate_on_us: null,
  });

  const rate12 = parseRateStatus('P,8,0,1,1,1,100,10,0,0,1000,250000');
  assert.equal(rate12.gate_on_us, 250000);
  assert.equal(rate12.active, false);

  // stats_valid=1 iken interval_ms 100..10000 dışı veya gate_on_us > interval*1000+2000 reddedilir
  assert.equal(parseRateStatus('P,8,0,1,1,1,100,10,0,0,50,1000'), null);
  assert.equal(parseRateStatus('P,8,0,1,1,1,100,10,0,0,1000,1002001'), null);

  const diag = parseSerialLine('D,rx=500,invalid=0,sequence_gaps=1,restarts=0,pending=2,usb=499,usb_drop=0');
  assert.deepEqual(diag, {
    kind: 'bridge_status',
    rx: 500,
    invalid: 0,
    sequence_gaps: 1,
    restarts: 0,
    pending: 2,
    usb: 499,
    usb_drop: 0,
  });
  assert.equal(parseBridgeDiagnostics('D,rx=1,invalid=0'), null);
  assert.equal(parseBridgeDiagnostics('D,rx=1,rx=2,sequence_gaps=0,restarts=0,pending=0,usb=0,usb_drop=0'), null);

  assert.deepEqual(parseSerialLine('L,2,1'), { kind: 'layer_status', layer: 2, pressed: true });
  assert.equal(parseLayerStatus('L,4,0'), null);

  assert.deepEqual(parseSerialLine('R,CFG,D,12345,2,OK'), {
    kind: 'cfg_ack',
    cmdKind: 'D',
    tx: '12345',
    arg: '2',
    status: 'OK',
    ok: true,
  });
  assert.equal(parseCfgAck('R,CFG,C,12345,0,ERR').ok, false);
});

test('CRC-16/CCITT-FALSE Python binascii.crc_hqx(data, 0xffff) ile eşleşir', () => {
  const sample = new TextEncoder().encode('123456789');
  assert.equal(crc16CcittFalse(sample), 0x29b1);
});

test('Seri giden komutlar: APP, LIGHT, CTRL ve CFG', () => {
  assert.equal(encodeAppHeartbeat(true), 'APP,1\n');
  assert.equal(encodeAppHeartbeat(false), 'APP,0\n');

  const cfg = makeTestConfig();
  cfg.brightness = 50; // genel üst sınır
  cfg.lightingIdleCode = 2; // 5 dk -> flags bit 3..5 = 2 << 3 = 16
  cfg.layers[0].light = { effect: 'Kayan ışık', color: '#112233', brightness: 80, speed: 75, rainbowSweep: true, sweepColorStyle: 'tur' };
  cfg.layers[1].light = { effect: 'Starlight', color: '#FFFFFF', brightness: 40, speed: 30 };

  const profiles = buildLightingProfiles(cfg);
  assert.equal(profiles.length, 4);
  assert.deepEqual(profiles[0], [5, 0x11, 0x22, 0x33, 50, 75, 1 | 4 | (2 << 3)]);
  assert.deepEqual(profiles[1], [8, 0xff, 0xff, 0xff, 40, 30, 1 | (2 << 3)]);
  assert.equal(validateLightingProfiles(profiles), true);

  const lightCmd = encodeSerialLighting(profiles, APPLE_EPOCH_OFFSET_MS + 123456);
  assert.ok(lightCmd.startsWith('LIGHT,'));
  assert.ok(lightCmd.endsWith(',123456\n'));
  assert.equal(lightCmd.split(',')[1].length, 56);

  // flags & 4 sadece effect === 5 için geçerlidir (server.py satır 297)
  assert.throws(() => validateLightingProfiles([[1, 0, 0, 0, 50, 50, 4], [1, 0, 0, 0, 50, 50, 0], [1, 0, 0, 0, 50, 50, 0], [1, 0, 0, 0, 50, 50, 0]]));

  assert.equal(encodeSerialLightControl({ kind: 'layer', layer: 3 }), 'CTRL,1,3,3,0\n');
  assert.equal(encodeSerialLightControl({ kind: 'hit', key: 4, layer: 1, id: 9 }), 'CTRL,2,4,1,9\n');
  assert.equal(encodeSerialLightControl({ kind: 'physical_hit', key: 11, layer: 0, id: 10 }), 'CTRL,3,11,0,10\n');

  const blob192 = new Uint8Array(192);
  for (let i = 0; i < 192; i++) blob192[i] = i & 0xff;
  const single = buildSerialCfgCommands({ layer: 2, data: blob192, tx: 777 });
  assert.equal(single.commands.length, 6); // L2 + 4*D + C
  assert.equal(single.commands[0].line, 'CFG,L2,777,2\n');
  assert.deepEqual(single.commands[0].expectedAck, ['L', '777', '2']);
  assert.equal(single.commands[1].line.startsWith('CFG,D,777,8,'), true); // layer 2 -> chunkStart=8
  assert.equal(single.commands[5].line, `CFG,C,777,${crc16CcittFalse(blob192)}\n`);

  const blob768 = new Uint8Array(768);
  const all = buildSerialCfgCommands({ layer: null, data: blob768, tx: 888 });
  assert.equal(all.commands.length, 18); // B2 + 16*D + C
  assert.equal(all.commands[0].line, 'CFG,B2,888\n');
  assert.equal(all.commands[17].line, `CFG,C,888,${crc16CcittFalse(blob768)}\n`);
});

test('HID çözümleme ve 192/768 bayt katman serileştirme (Native.swift birebir)', () => {
  assert.deepEqual(resolveHidAssignment(null, 'Vites küçült', 'Assetto Corsa'), [224, 0]);
  assert.deepEqual(resolveHidAssignment(null, 'Vites büyüt', 'Assetto Corsa'), [44, 0]);
  assert.deepEqual(resolveHidAssignment(null, 'Oynat / Duraklat', 'DaVinci Resolve'), [44, 0]);
  assert.deepEqual(resolveHidAssignment(null, 'Oynat / Duraklat', 'Genel'), [0xf0, 0]);
  assert.deepEqual(resolveHidAssignment({ keyCode: 11, modifiers: 2, label: 'Özel' }, 'Özel', ''), [11, 2]);
  assert.equal(resolveHidAssignment(null, 'Desteklenmeyen görev', ''), null);

  const cfg = makeTestConfig();
  cfg.layers[0].presetID = 'Assetto Corsa';
  cfg.layers[0].keys[0] = 'Vites küçült'; // KEY 0 -> channel 1
  cfg.layers[0].keys[4] = 'Vites büyüt';  // KEY 4 -> channel 0
  cfg.layers[0].keyBehaviors[4] = { mode: 'twoStage', secondAction: 'Taşı · G', secondPoint: 80, primaryKey: null, secondaryKey: null };
  cfg.layers[0].socdSettings = { enabled: true, a: 0, b: 4 };
  cfg.hall[4] = { mode: 'Rapid Trigger', point: 40, hysteresis: 5, press: 6, release: 7, min: 10, max: 90 };

  const encoded = encodeLayerProfile(0, cfg);
  assert.equal(encoded.ok, true);
  assert.equal(encoded.bytes.length, 192);

  const decoded = decodeLayerProfile(encoded.bytes);
  // KEY 4 -> channel 0
  assert.equal(decoded[0].free, 1900);
  assert.equal(decoded[0].pressed, 700);
  assert.equal(decoded[0].firstKeyCode, 44);
  assert.equal(decoded[0].secondKeyCode, 10); // 'G' = 4 + 6 = 10
  assert.equal(decoded[0].secondPoint, 80);
  assert.equal(decoded[0].rapidTrigger, true);
  assert.equal(decoded[0].socdEnabled, true);
  assert.equal(decoded[0].socdPartnerChannel, 1);
  assert.equal(decoded[0].rtPress, 6);
  assert.equal(decoded[0].rtRelease, 7);
  assert.equal(decoded[0].rtMin, 10);
  assert.equal(decoded[0].rtMax, 90);

  // KEY 0 -> channel 1
  assert.equal(decoded[1].firstKeyCode, 224);
  assert.equal(decoded[1].socdEnabled, true);
  assert.equal(decoded[1].socdPartnerChannel, 0);

  const all = encodeAllLayerProfiles(cfg);
  assert.equal(all.ok, true);
  assert.equal(all.bytes.length, 768);

  // Doğrulama hatası Türkçe mesaj dönmeli
  cfg.layers[0].keys[2] = 'Bilinmeyen görev';
  const bad = encodeLayerProfile(0, cfg);
  assert.equal(bad.ok, false);
  assert.ok(bad.error.includes('USB tuş görevi olarak desteklenmiyor'));
});

test('BLE çerçeveleri (BLEStudio.swift birebir)', () => {
  const seq = new BleSequenceCounter(0xfffe);
  assert.equal(seq.next(), 0xffff);
  assert.equal(seq.next(), 1); // 0 atlanır

  assert.deepEqual(parseBleSlots(new Uint8Array([1, 2, 0x05, 3])), {
    kind: 'ble_slots',
    index: 2,
    mask: 5,
    layer: 3,
  });
  assert.equal(parseBleSlots(new Uint8Array([2, 0, 0, 0])), null);

  const sel = encodeBleSelectLayer(2, 5);
  assert.equal(sel.length, 1);
  assert.equal(sel[0].length, 15);
  assert.deepEqual(Array.from(sel[0].slice(0, 13)), [87, 1, 1, 2, 5, 0, 0, 0, 0, 0, 0, 0, 0]);
  const expectedCrc = crc16CcittFalse(sel[0].subarray(0, 13));
  assert.equal(sel[0][13] | (sel[0][14] << 8), expectedCrc);

  const lightFrames = encodeBleLights(
    [
      [1, 10, 20, 30, 60, 50, 0],
      [2, 40, 50, 60, 60, 50, 1],
      [3, 70, 80, 90, 60, 50, 0],
      [4, 0, 0, 0, 60, 50, 0],
    ],
    new BleSequenceCounter(0)
  );
  assert.equal(lightFrames.length, 4);
  assert.equal(lightFrames[0][2], 2);
  assert.equal(lightFrames[3][3], 3);
  assert.equal(lightFrames[3][4], 4);

  const payload192 = new Uint8Array(192).fill(0xab);
  const writeFrames = encodeBleWriteLayer(1, payload192, 0x1234);
  assert.equal(writeFrames.length, 26); // 1 begin + 24 chunk + 1 commit
  assert.deepEqual(Array.from(writeFrames[0]), [0x10, 0x34, 0x12, 1]);
  assert.deepEqual(Array.from(writeFrames[1]), [0x11, 0x34, 0x12, 0, ...new Array(8).fill(0xab)]);
  assert.equal(writeFrames[24][3], 23);
  const crc = crc16CcittFalse(payload192);
  assert.deepEqual(Array.from(writeFrames[25]), [0x12, 0x34, 0x12, crc & 0xff, (crc >> 8) & 0xff]);

  const customFrame = encodeBleCommandFrame(9, 0, [1, 2, 3], 1);
  assert.equal(customFrame.length, 11);
});

test('Sürüş köprüsü UDP paketi (WHE1)', () => {
  const pkt = encodeDrivingPacket({ steering: -1, throttle: 1, brake: 0 });
  assert.equal(pkt.length, 10);
  assert.equal(String.fromCharCode(...pkt.slice(0, 4)), 'WHE1');
  const view = new DataView(pkt.buffer);
  assert.equal(view.getInt16(4, true), -32767);
  assert.equal(view.getInt16(6, true), 32767);
  assert.equal(view.getInt16(8, true), -32768);
});

test('demo_source: açık demo etiketi ve gerçek bağlantı varken engelleme', () => {
  assert.equal(demoDepthToAdc(0, 1900, 700), 1900);
  assert.equal(demoDepthToAdc(100, 1900, 700), 700);
  assert.equal(demoDepthToAdc(50, 1900, 700), 1300);

  let connected = false;
  const frames = [];
  const events = [];
  const demo = createDemoSource({
    isDeviceConnected: () => connected,
    emitFrame: (f) => frames.push(f),
    emitEvent: (e) => events.push(e),
  });

  assert.equal(demo.start({ mode: 'manual', intervalMs: 500 }), true);
  demo.setKeyDepth(4, 100);
  assert.ok(frames.length >= 2);
  const last = frames[frames.length - 1];
  assert.equal(last.extra.demo, true);
  assert.equal(last.extra.isDemo, true);
  assert.equal(last.extra.label, DEMO_LABEL);
  assert.equal(last.raw[4], 700);
  demo.stop();

  connected = true;
  assert.equal(demo.start(), false);
});

test('SerialTransport akış ayrıştırma ve CFG ACK yazma döngüsü', async () => {
  const writtenLines = [];
  const sensors = [];
  const rates = [];
  let controllerRef;

  const fakePort = {
    getInfo: () => ({ usbVendorId: 0x303a, usbProductId: 0x1001 }),
    readable: new ReadableStream({
      start(ctrl) {
        controllerRef = ctrl;
      },
    }),
    writable: new WritableStream({
      write(chunk) {
        writtenLines.push(new TextDecoder().decode(chunk));
      },
    }),
    async open() {},
    async close() {},
  };

  // navigator.serial mock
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
    const transport = new SerialTransport({
      onSensorFrame: (pkt) => sensors.push(pkt),
      onRateStatus: (pkt) => rates.push(pkt),
    });

    await transport.connect({ port: fakePort, autoReconnect: false });
    // Parçalı satır gönderimi
    controllerRef.enqueue(new TextEncoder().encode('K,1,100,101,102,103,'));
    controllerRef.enqueue(new TextEncoder().encode('104,105,106,107,108,109,110,111\nP,1,1,1,1,1,500,500,0,0,1000\n'));
    await new Promise((r) => setTimeout(r, 30));

    assert.equal(sensors.length, 1);
    assert.equal(sensors[0].seq, 1);
    assert.equal(rates.length, 1);
    assert.equal(rates[0].scans, 500);

    // CFG yazma ve R,CFG ACK akışı
    const data192 = new Uint8Array(192).fill(7);
    const writePromise = transport.writeLayerProfile({ layer: 0, bytes: data192 });
    await new Promise((r) => setTimeout(r, 20));

    // İlk gönderilen CFG,L2 satırından tx'i yakala ve sırayla ACK gönder
    const cfgLine = writtenLines.find((l) => l.startsWith('CFG,L2,'));
    assert.ok(cfgLine);
    const tx = cfgLine.trim().split(',')[2];
    controllerRef.enqueue(new TextEncoder().encode(`R,CFG,L,${tx},0,OK\n`));
    await new Promise((r) => setTimeout(r, 20));
    for (let i = 0; i < 4; i++) {
      controllerRef.enqueue(new TextEncoder().encode(`R,CFG,D,${tx},${i},OK\n`));
      await new Promise((r) => setTimeout(r, 15));
    }
    controllerRef.enqueue(new TextEncoder().encode(`R,CFG,C,${tx},0,OK\n`));
    const ok = await writePromise;
    assert.equal(ok, true);

    await transport.disconnect();
  } finally {
    Object.defineProperty(navigator, 'serial', { configurable: true, value: origSerial });
  }
});

test('BleTransport paket kuyruğu ve slot okuma', async () => {
  const writes = [];
  const slotEvents = [];
  const fakeCmdChar = {
    async writeValueWithResponse(buf) {
      writes.push(new Uint8Array(buf));
    },
  };
  const fakeSlotsChar = {
    properties: { notify: false },
    async readValue() {
      return new DataView(new Uint8Array([1, 1, 0b111, 2]).buffer);
    },
  };
  const fakeDevice = {
    name: 'Wireless HE',
    addEventListener() {},
    removeEventListener() {},
    gatt: {
      connected: true,
      async connect() {
        return {
          async getPrimaryService(uuid) {
            assert.equal(uuid, BLE_SERVICE_UUID);
            return {
              async getCharacteristic(cuuid) {
                if (cuuid === BLE_COMMAND_CHAR_UUID) return fakeCmdChar;
                if (cuuid === BLE_SLOTS_CHAR_UUID) return fakeSlotsChar;
                throw new Error('unknown');
              },
            };
          },
        };
      },
      disconnect() {
        this.connected = false;
      },
    },
  };

  const origBt = navigator.bluetooth;
  Object.defineProperty(navigator, 'bluetooth', {
    configurable: true,
    value: { async requestDevice() { return fakeDevice; } },
  });

  try {
    const ble = new BleTransport({
      onSlotStatus: (s) => slotEvents.push(s),
    });
    await ble.connect();
    assert.deepEqual(slotEvents[0], { kind: 'ble_slots', index: 1, mask: 7, layer: 2 });

    const okSel = await ble.selectLayer(3);
    assert.equal(okSel, true);
    assert.equal(writes.length, 1);

    const okWrite = await ble.writeLayer(0, new Uint8Array(192).fill(3));
    assert.equal(okWrite, true);
    assert.equal(writes.length, 27); // 1 selectLayer + 26 writeLayer

    await ble.disconnect();
  } finally {
    Object.defineProperty(navigator, 'bluetooth', { configurable: true, value: origBt });
  }
});

test('device + state.js entegrasyonu: conn:status, sensor:frame kanal sırası, device:event ve send()', async () => {
  const store = createStore();
  let serialHandlers;
  const serialCalls = [];

  class MockSerial {
    constructor(h) {
      serialHandlers = h;
      this.connected = false;
      this.reconnecting = false;
      this.port = null;
    }
    async connect() {
      this.connected = true;
      serialHandlers.onStatus({ connected: true, reconnecting: false, info: 'Mock Serial' });
      return { label: 'Mock Serial' };
    }
    async disconnect() {
      this.connected = false;
      serialHandlers.onStatus({ connected: false, reconnecting: false, info: 'Bağlı değil' });
    }
    setLightingProfiles(p) {
      serialCalls.push(['lighting', p]);
      return true;
    }
    sendLightControl(c) {
      serialCalls.push(['ctrl', c]);
      return true;
    }
    writeLayerProfile(arg) {
      serialCalls.push(['cfg', arg.layer, arg.bytes.length]);
      serialHandlers.onHidWriteStatus({ state: 'saved', message: 'Kaydedildi', layer: arg.layer });
      return Promise.resolve(true);
    }
  }

  const dev = createDeviceManager(store, { SerialTransport: MockSerial });
  const statuses = [];
  const frames = [];
  const events = [];
  store.on('conn:status', (s) => statuses.push(s));
  store.on('sensor:frame', (f) => frames.push(f));
  store.on('device:event', (e) => events.push(e));

  // Bağlı değilken send() false dönmeli
  assert.equal(dev.send('layer', 1), false);
  assert.equal(dev.send('hid-write', { layer: 0 }), false);

  await dev.connectSerial();
  assert.equal(dev.connected, true);
  assert.equal(dev.kind, 'serial');
  assert.equal(statuses.at(-1).connected, true);

  // Ham ADC [100..111] -> KEY0..11 sırasına çevrilmeli
  serialHandlers.onSensorFrame({
    seq: 42,
    values: [100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111],
  });
  assert.equal(frames.length, 1);
  assert.deepEqual(frames[0].raw, [101, 103, 106, 109, 100, 104, 107, 110, 102, 105, 108, 111]);
  assert.equal(frames[0].extra.seq, 42);
  assert.equal(frames[0].extra.sampleId, 42);
  assert.deepEqual(frames[0].extra.rawAdc, [100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111]);
  assert.equal(frames[0].extra.demo, false);

  serialHandlers.onRateStatus({ kind: 'rate_status', epoch: 1, active: true, app_open: true, gate_enabled: true, stats_valid: true, scans: 1000, submitted: 1000, skipped: 0, replaced: 0, interval_ms: 1000, gate_on_us: null });
  serialHandlers.onBridgeStatus({ kind: 'bridge_status', rx: 100, invalid: 0, sequence_gaps: 0, restarts: 0, pending: 0, usb: 100, usb_drop: 0 });
  serialHandlers.onLayerStatus({ kind: 'layer_status', layer: 2, pressed: true });
  serialHandlers.onInvalidPacket('K,bad');
  assert.ok(events.some((e) => e.type === 'rate_status' && e.rate_status?.scans === 1000));
  assert.ok(events.some((e) => e.type === 'bridge_status' && e.bridge_status?.rx === 100));
  assert.ok(events.some((e) => e.type === 'layer' && e.layer === 2 && e.layer_status?.pressed === true));
  assert.ok(events.some((e) => e.type === 'invalid_packet' && e.line === 'K,bad'));

  // page_katmanlar.js / app.js ile uyumlu hid-write + hid_write_status olayı
  assert.equal(dev.send('layer', { layer: 2 }), true);
  const hidBytes = hexToBytes(bytesToHex(new Uint8Array(192).fill(1)));
  assert.equal(dev.send('hid-write', { layer: 0, bytes: hidBytes }), true);
  assert.ok(events.some((e) => e.type === 'hid_write_status' && e.state === 'saved' && e.status?.state === 'saved'));

  // app.js imzası: await dev.writeLayer(0, config)
  const cfg = store.get('config');
  cfg.layers[0].keys[0] = 'Kaydet';
  cfg.calibration[TEST_CHANNEL_FOR_KEY[0]] = { free: 1900, pressed: 700 };
  const okWrite = await dev.writeLayer(0, cfg);
  assert.equal(okWrite, true);

  await dev.disconnect();
  assert.equal(dev.connected, false);
  assert.equal(statuses.at(-1).connected, false);
});
