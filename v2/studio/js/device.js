/**
 * Wireless HE Studio — Ortak cihaz arayüzü (WebHID v2 + Web Serial + Web Bluetooth + Demo).
 * Sözleşme: CONTRACT.md
 * - Olaylar: conn:status, sensor:frame, device:event
 * - Komut gönderme: device.send(type, payload) (bağlı değilse false döner)
 */

import { store } from './state.js';
import {
  V2_HALL_PROFILE_SIZE,
  V2_STREAM_MASK,
  V2_STUDIO_OP,
  buildLightingProfiles,
  encodeAllLayerProfiles,
  encodeLayerProfile,
  encodeV2HallProfile,
  hexToBytes,
  mapChannelsToKeys,
  resolveChannelMap,
  v1EffectToV2RgbMode,
  validateLightingProfiles,
} from './protocol.js';
import { SerialTransport, isSerialSupported } from './serial.js';
import { BleTransport, isBleSupported } from './ble.js';
import { WebHidV2Transport, isWebHidSupported } from './webhid_v2.js';
import { createDemoSource } from './demo_source.js';

export function createDeviceManager(bus, deps = {}) {
  let activeKind = null; // 'serial' | 'ble' | 'hid' | null
  let connected = false;
  let statusInfo = 'Bağlı değil';
  let lastLightingSyncAt = 0;
  let lightingThrottleTimer = null;
  let lastBleLightsKey = '';
  let applyingDeviceLayer = false;

  const SerialCtor = deps.SerialTransport ?? SerialTransport;
  const BleCtor = deps.BleTransport ?? BleTransport;
  const HidCtor = deps.WebHidV2Transport ?? WebHidV2Transport;

  function getConfig() {
    return bus?.get?.('config') ?? null;
  }

  function getCurrentLayer() {
    const l = bus?.get?.('layer');
    return Number.isInteger(l) && l >= 0 && l < 4 ? l : 0;
  }

  function emitConnStatus(kind, isConn, info) {
    activeKind = isConn ? kind : (kind === 'serial' && serial.reconnecting ? 'serial' : null);
    connected = Boolean(isConn);
    const defaultLabel =
      kind === 'ble' ? 'BLE' : kind === 'hid' ? 'USB v2 (WebHID)' : 'USB Seri';
    statusInfo = info || (connected ? defaultLabel : 'Bağlı değil');
    bus?.emit?.('conn:status', {
      kind: connected ? kind : null,
      connected,
      info: statusInfo,
    });
  }

  function emitDeviceEvent(payload) {
    bus?.emit?.('device:event', payload);
  }

  function emitHidWriteStatus(source, st) {
    emitDeviceEvent({
      type: 'hid_write_status',
      source,
      state: st.state,
      message: st.message,
      layer: st.layer,
      progress: st.progress,
      total: st.total,
      status: st,
    });
  }

  // İnceleme #7: cihazdan gelen katman değişikliklerini store'a geri göndermeden uygula
  function emitDeviceLayer(source, layer, pressed = false) {
    const layerStatus = { layer, pressed: Boolean(pressed) };
    applyingDeviceLayer = true;
    try {
      if (Number.isInteger(layer) && layer >= 0 && layer < 4 && bus?.get?.('layer') !== layer) {
        bus?.set?.('layer', layer);
      }
      emitDeviceEvent({
        type: 'layer',
        source,
        ...layerStatus,
        layer_status: layerStatus,
      });
    } finally {
      applyingDeviceLayer = false;
    }
  }

  const serial = new SerialCtor({
    onStatus(st) {
      if (st.connected) {
        demo.stop();
        bus?.set?.('layerBank', 'espnow'); // USB seri / ESP-NOW alıcısı: ESP-NOW katman bankası
        emitConnStatus('serial', true, st.info);
        syncLightingFromConfig(true);
      } else {
        lastBleLightsKey = '';
        emitConnStatus(st.reconnecting ? 'serial' : null, false, st.info);
      }
    },
    onSensorFrame(pkt) {
      const cfg = getConfig();
      const channelMap = resolveChannelMap(cfg?.testChannelMap);
      const keyValues = mapChannelsToKeys(pkt.values, channelMap);
      bus?.emit?.('sensor:frame', {
        t: Date.now(),
        raw: keyValues,
        extra: {
          seq: pkt.seq,
          sampleId: pkt.seq,
          rawAdc: pkt.values,
          adcRaw: pkt.values,
          channelMap,
          demo: false,
        },
      });
    },
    onRateStatus(pkt) {
      const { kind: _kind, ...rest } = pkt;
      emitDeviceEvent({ type: 'rate_status', source: 'serial', ...rest, rate_status: rest });
    },
    onBridgeStatus(pkt) {
      const { kind: _kind, ...rest } = pkt;
      emitDeviceEvent({ type: 'bridge_status', source: 'serial', ...rest, bridge_status: rest });
    },
    onLayerStatus(pkt) {
      emitDeviceLayer('serial', pkt.layer, pkt.pressed);
    },
    onInvalidPacket(line) {
      emitDeviceEvent({ type: 'invalid_packet', source: 'serial', line });
    },
    onHidWriteStatus(st) {
      emitHidWriteStatus('serial', st);
    },
    onWarning(message) {
      emitDeviceEvent({ type: 'warning', source: 'serial', message });
    },
  });

  const ble = new BleCtor({
    onStatus(st) {
      if (st.connected) {
        demo.stop();
        lastBleLightsKey = '';
        bus?.set?.('layerBank', 'ble'); // Bluetooth: ayrı BLE katman bankası
        emitConnStatus('ble', true, st.info);
        syncLightingFromConfig(true);
      } else {
        lastBleLightsKey = '';
        emitConnStatus(null, false, st.info);
      }
    },
    onSlotStatus(slots) {
      emitDeviceEvent({
        type: 'ble_slots',
        source: 'ble',
        index: slots.index,
        mask: slots.mask,
        layer: slots.layer,
        deviceLayer: slots.layer,
      });
      if (slots.layer >= 0 && slots.layer < 4) {
        emitDeviceLayer('ble', slots.layer, false);
      }
    },
    onHidWriteStatus(st) {
      emitHidWriteStatus('ble', st);
    },
  });

  const hid = new HidCtor({
    onStatus(st) {
      if (st.connected) {
        demo.stop();
        bus?.set?.('layerBank', 'espnow');
        emitConnStatus('hid', true, st.info);
        syncLightingFromConfig(true);
      } else {
        emitConnStatus(null, false, st.info);
      }
    },
    onSensorFrame(pkt) {
      // CH585M v2 ikili telemetrisi adc[0..11] ve pos[0..11] doğrudan KEY0..11 sırasındadır
      bus?.emit?.('sensor:frame', {
        t: Date.now(),
        raw: pkt.adc,
        extra: {
          seq: pkt.seq,
          sampleId: pkt.seq,
          rawAdc: pkt.adc,
          adcRaw: pkt.adc,
          pos: pkt.pos,
          activeMask: pkt.activeMask,
          vanaMv: pkt.vanaMv,
          vbatMv: pkt.vbatMv,
          flags: pkt.flags,
          activeLayer: pkt.activeLayer,
          charging: pkt.charging,
          vbusPresent: pkt.vbusPresent,
          usbHighSpeed: pkt.usbHighSpeed,
          v2: true,
          demo: false,
        },
      });
    },
    onLayerStatus(pkt) {
      emitDeviceLayer('hid', pkt.layer, pkt.pressed);
    },
    onHidWriteStatus(st) {
      emitHidWriteStatus('hid', st);
    },
    onWarning(message) {
      emitDeviceEvent({ type: 'warning', source: 'hid', message });
    },
  });

  const demo = createDemoSource({
    isDeviceConnected: () => connected,
    emitFrame(frame) {
      bus?.emit?.('sensor:frame', frame);
    },
    emitEvent(ev) {
      emitDeviceEvent(ev);
    },
  });

  function resolveProfilesFromPayload(payload) {
    if (Array.isArray(payload)) {
      validateLightingProfiles(payload);
      return payload;
    }
    if (payload && Array.isArray(payload.profiles)) {
      validateLightingProfiles(payload.profiles);
      return payload.profiles;
    }
    const cfg = payload?.layers ? payload : getConfig();
    if (!cfg) return null;
    const profiles = buildLightingProfiles(cfg);
    validateLightingProfiles(profiles);
    return profiles;
  }

  function sendHidLighting(profiles) {
    const layerIdx = getCurrentLayer();
    const row = profiles[layerIdx] ?? profiles[0];
    const [v1Effect, r, g, b, bri100] = row;
    const mode = v1EffectToV2RgbMode(v1Effect);
    const bri = Math.round((Math.min(100, Math.max(0, bri100)) * 255) / 100);
    hid
      .sendRgb(mode, bri, r, g, b, false)
      .then(() => {
        emitDeviceEvent({ type: 'lighting', source: 'hid', profiles });
      })
      .catch(() => {});
    return true;
  }

  function syncLightingFromConfig(force = false) {
    if (!connected) return false;
    const cfg = getConfig();
    if (!cfg) return false;
    let profiles;
    try {
      profiles = buildLightingProfiles(cfg);
      validateLightingProfiles(profiles);
    } catch {
      return false;
    }

    const now = Date.now();
    const elapsed = now - lastLightingSyncAt;
    if (!force && elapsed < 1000) {
      if (!lightingThrottleTimer) {
        lightingThrottleTimer = setTimeout(() => {
          lightingThrottleTimer = null;
          syncLightingFromConfig(true);
        }, 1050 - elapsed);
      }
      return true;
    }
    lastLightingSyncAt = now;

    if (activeKind === 'serial') {
      serial.setLightingProfiles(profiles, true);
      emitDeviceEvent({ type: 'lighting', source: 'serial', profiles });
      return true;
    }
    if (activeKind === 'ble') {
      const key = JSON.stringify(profiles);
      if (key === lastBleLightsKey) return true;
      ble
        .sendLights(profiles, getCurrentLayer())
        .then((ok) => {
          if (ok === true) {
            lastBleLightsKey = key;
            emitDeviceEvent({ type: 'lighting', source: 'ble', profiles });
          }
        })
        .catch(() => {});
      return true;
    }
    if (activeKind === 'hid') {
      return sendHidLighting(profiles);
    }
    return false;
  }

  // Config değişince aydınlatmayı cihaza senkronize et
  bus?.on?.('config:changed', (detail) => {
    if (!connected) return;
    const path = detail?.path ?? '';
    if (
      !path ||
      path === 'config' ||
      path === 'config.layers' ||
      path.startsWith('config.brightness') ||
      path.startsWith('config.lightingIdleCode') ||
      path.includes('.light')
    ) {
      syncLightingFromConfig(false);
    }
  });

  // İnceleme #7: layer:change olayını merkezi dinle (cihazdan geleni geri yollama)
  bus?.on?.('layer:change', (detail) => {
    if (!connected || applyingDeviceLayer) return;
    const layer = typeof detail === 'number' ? detail : detail?.layer;
    if (!Number.isInteger(layer) || layer < 0 || layer >= 4) return;
    send('layer', layer);
  });

  async function disconnectOthers(exceptKind) {
    if (exceptKind !== 'serial' && (serial.connected || serial.reconnecting)) {
      await serial.disconnect();
    }
    if (exceptKind !== 'ble' && ble.connected) {
      await ble.disconnect();
    }
    if (exceptKind !== 'hid' && hid.connected) {
      await hid.disconnect();
    }
  }

  async function connectSerial(options = {}) {
    demo.stop();
    await disconnectOthers('serial');
    try {
      return await serial.connect(options);
    } catch (err) {
      emitDeviceEvent({ type: 'error', source: 'serial', message: err?.message || 'Seri bağlantı hatası' });
      throw err;
    }
  }

  async function connectBLE() {
    demo.stop();
    await disconnectOthers('ble');
    try {
      return await ble.connect();
    } catch (err) {
      emitDeviceEvent({ type: 'error', source: 'ble', message: err?.message || 'BLE bağlantı hatası' });
      throw err;
    }
  }

  async function connectHid(options = {}) {
    demo.stop();
    await disconnectOthers('hid');
    try {
      const res = await hid.connect(options);
      if (options.enableTelemetry !== false && typeof hid.setStreamCfg === 'function') {
        hid.setStreamCfg(V2_STREAM_MASK.BIN, options.telemetryPeriodMs ?? 20).catch(() => {});
      }
      return res;
    } catch (err) {
      emitDeviceEvent({
        type: 'error',
        source: 'hid',
        message: err?.message || 'USB v2 (WebHID) bağlantı hatası',
      });
      throw err;
    }
  }

  async function disconnect() {
    clearTimeout(lightingThrottleTimer);
    lightingThrottleTimer = null;
    lastBleLightsKey = '';
    if (serial.connected || serial.reconnecting || serial.port) {
      await serial.disconnect();
    }
    if (ble.connected || ble.device) {
      await ble.disconnect();
    }
    if (hid.connected || hid.device) {
      await hid.disconnect();
    }
    emitConnStatus(null, false, 'Bağlı değil');
  }

  function prepareLayerBytes(payload = {}) {
    const layer = payload.layer === undefined ? null : payload.layer;
    const rawBytes =
      payload.bytes instanceof Uint8Array
        ? payload.bytes
        : payload.data instanceof Uint8Array
          ? payload.data
          : null;
    if (rawBytes) {
      return { ok: true, layer, bytes: rawBytes };
    }
    const rawHex =
      typeof payload.hex === 'string'
        ? payload.hex
        : typeof payload.data === 'string'
          ? payload.data
          : null;
    if (rawHex !== null) {
      try {
        return { ok: true, layer, bytes: hexToBytes(rawHex) };
      } catch (err) {
        return { ok: false, error: err.message };
      }
    }
    const cfg = payload.config ?? getConfig();
    if (!cfg) {
      return { ok: false, error: 'Yapılandırma bulunamadı.' };
    }
    if (layer === null) {
      const res = encodeAllLayerProfiles(cfg);
      return res.ok ? { ok: true, layer: null, bytes: res.bytes } : res;
    }
    return encodeLayerProfile(layer, cfg);
  }

  async function writeHidProfile(options = {}) {
    if (!connected) return false;

    if (activeKind === 'hid') {
      let blob772;
      try {
        if (options.bytes instanceof Uint8Array && options.bytes.length === V2_HALL_PROFILE_SIZE) {
          blob772 = options.bytes;
        } else {
          const cfg = options.config ?? getConfig();
          if (!cfg) throw new Error('Yapılandırma bulunamadı.');
          blob772 = encodeV2HallProfile(cfg);
        }
      } catch (err) {
        const st = { state: 'error', message: err?.message || 'v2 profil kodlama hatası.', layer: null };
        options.onStatus?.(st);
        emitHidWriteStatus('hid', st);
        return false;
      }

      try {
        await hid.sendProfile(blob772, options.onProgress);
        return true;
      } catch {
        return false;
      }
    }

    // Serial / BLE: mevcut v1 192 B (veya Serial tüm katman 768 B) davranışını koru
    const layer = options.layer === undefined ? getCurrentLayer() : options.layer;
    return writeLayer(layer, options);
  }

  async function readProfile() {
    if (!connected || activeKind !== 'hid') {
      throw new Error('Profil geri okuma yalnızca USB v2 (WebHID) bağlantısında desteklenir.');
    }
    const res = await hid.readProfile();
    emitDeviceEvent({
      type: 'profile_read',
      source: 'hid',
      bytes: res.bytes,
      profile: res.profile,
      crc32: res.crc32,
    });
    return res;
  }

  async function enterIap() {
    if (!connected) {
      throw new Error('IAP moduna geçmek için cihaz bağlı olmalıdır.');
    }
    if (activeKind === 'hid') {
      const res = await hid.sendOp(V2_STUDIO_OP.ENTER_IAP);
      emitDeviceEvent({ type: 'enter_iap', source: 'hid' });
      return res;
    }
    if (activeKind === 'ble' && ble.protocolVersion === 'v2') {
      const ok = await ble.sendOp(V2_STUDIO_OP.ENTER_IAP);
      if (!ok) throw new Error('BLE üzerinden IAP komutu gönderilemedi.');
      emitDeviceEvent({ type: 'enter_iap', source: 'ble' });
      return { ok: true };
    }
    throw new Error('IAP moduna geçiş yalnızca v2 (WebHID veya v2 BLE) bağlantısında desteklenir.');
  }

  function send(type, payload = {}) {
    if (!connected) return false;

    switch (type) {
      case 'layer':
      case 'select_layer': {
        const layer = typeof payload === 'number' ? payload : payload?.layer;
        if (!Number.isInteger(layer) || layer < 0 || layer >= 4) return false;
        if (activeKind === 'serial') {
          return serial.sendLightControl({ kind: 'layer', layer });
        }
        if (activeKind === 'ble') {
          ble.selectLayer(layer, Boolean(payload?.save)).catch(() => {});
          return true;
        }
        if (activeKind === 'hid') {
          hid.setLayer(layer, Boolean(payload?.save)).catch(() => {});
          return true;
        }
        return false;
      }

      case 'lighting':
      case 'light': {
        let profiles;
        try {
          profiles = resolveProfilesFromPayload(payload);
        } catch (err) {
          emitDeviceEvent({ type: 'error', message: err.message });
          return false;
        }
        if (!profiles) return false;
        lastLightingSyncAt = Date.now();
        if (activeKind === 'serial') {
          const ok = serial.setLightingProfiles(profiles, true);
          if (ok) emitDeviceEvent({ type: 'lighting', source: 'serial', profiles });
          return ok;
        }
        if (activeKind === 'ble') {
          const key = JSON.stringify(profiles);
          // İnceleme #5: lastBleLightsKey YALNIZ ok === true olunca güncellenir
          ble
            .sendLights(profiles, getCurrentLayer())
            .then((ok) => {
              if (ok === true) {
                lastBleLightsKey = key;
                emitDeviceEvent({ type: 'lighting', source: 'ble', profiles });
              }
            })
            .catch(() => {});
          return true;
        }
        if (activeKind === 'hid') {
          return sendHidLighting(profiles);
        }
        return false;
      }

      case 'rgb_frame': {
        if (activeKind === 'hid') {
          hid.sendRgbFrame(Boolean(payload?.enabled), payload?.rgb ?? null).catch(() => {});
          return true;
        }
        return false;
      }

      case 'light_control':
      case 'light-control':
      case 'hit':
      case 'physical_hit': {
        const ctrl =
          type === 'hit' || type === 'physical_hit'
            ? { ...payload, kind: type }
            : payload;
        if (activeKind === 'serial') {
          try {
            return serial.sendLightControl(ctrl);
          } catch {
            return false;
          }
        }
        if (
          activeKind === 'ble' &&
          ctrl?.kind === 'layer' &&
          Number.isInteger(ctrl.layer) &&
          ctrl.layer >= 0 &&
          ctrl.layer < 4
        ) {
          ble.selectLayer(ctrl.layer).catch(() => {});
          return true;
        }
        if (
          activeKind === 'hid' &&
          ctrl?.kind === 'layer' &&
          Number.isInteger(ctrl.layer) &&
          ctrl.layer >= 0 &&
          ctrl.layer < 4
        ) {
          hid.setLayer(ctrl.layer).catch(() => {});
          return true;
        }
        return false;
      }

      case 'hid-write':
      case 'hid_write':
      case 'write_layer':
      case 'layer_profile':
      case 'game': {
        if (activeKind === 'hid') {
          writeHidProfile(payload);
          return true;
        }
        const prepared = prepareLayerBytes(payload);
        if (!prepared.ok) {
          const st = { state: 'error', message: prepared.error, layer: payload?.layer ?? null };
          payload?.onStatus?.(st);
          emitHidWriteStatus(activeKind, st);
          return false;
        }
        if (activeKind === 'serial') {
          serial.writeLayerProfile({
            layer: prepared.layer,
            bytes: prepared.bytes,
            onStatus: payload?.onStatus,
          });
          return true;
        }
        if (activeKind === 'ble') {
          if (
            !Number.isInteger(prepared.layer) ||
            prepared.layer < 0 ||
            prepared.layer >= 4 ||
            prepared.bytes.length !== 192
          ) {
            const st = {
              state: 'error',
              message: 'BLE üzerinden tek seferde yalnızca bir katman (0–3, 192 bayt) yazılabilir.',
              layer: prepared.layer,
            };
            payload?.onStatus?.(st);
            emitHidWriteStatus('ble', st);
            return false;
          }
          ble.writeLayer(prepared.layer, prepared.bytes, payload?.onStatus);
          return true;
        }
        return false;
      }

      default:
        return false;
    }
  }

  async function writeLayer(layer, arg2 = {}) {
    if (!connected) return false;
    const options =
      arg2 instanceof Uint8Array
        ? { bytes: arg2 }
        : arg2 && Array.isArray(arg2.layers)
          ? { config: arg2 }
          : (arg2 ?? {});

    if (activeKind === 'hid') {
      return writeHidProfile(options);
    }

    const prepared = prepareLayerBytes({ ...options, layer });
    if (!prepared.ok) {
      const st = { state: 'error', message: prepared.error, layer };
      options.onStatus?.(st);
      emitHidWriteStatus(activeKind, st);
      return false;
    }
    if (activeKind === 'serial') {
      return serial.writeLayerProfile({
        layer: prepared.layer,
        bytes: prepared.bytes,
        onStatus: options.onStatus,
      });
    }
    if (activeKind === 'ble') {
      if (!Number.isInteger(prepared.layer) || prepared.bytes.length !== 192) return false;
      return ble.writeLayer(prepared.layer, prepared.bytes, options.onStatus);
    }
    return false;
  }

  return {
    get kind() {
      return connected ? activeKind : null;
    },
    get connected() {
      return connected;
    },
    get status() {
      return { kind: connected ? activeKind : null, connected, info: statusInfo };
    },
    get serialSupported() {
      return isSerialSupported();
    },
    get bleSupported() {
      return isBleSupported();
    },
    get hidSupported() {
      return isWebHidSupported();
    },
    get demo() {
      return demo;
    },
    connectSerial,
    connectBLE,
    connectHid,
    disconnect,
    send,
    writeLayer,
    writeHidProfile,
    readProfile,
    enterIap,
    syncLighting: () => syncLightingFromConfig(true),
  };
}

export const device = createDeviceManager(store);
