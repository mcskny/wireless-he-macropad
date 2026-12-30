/**
 * Wireless HE Studio — Web Serial API sürücüsü.
 * Kaynak: server.py (115200 baud, APP/LIGHT/CTRL/CFG protokolü, akış ayrıştırma).
 */

import {
  BAUD_RATE,
  buildSerialCfgCommands,
  encodeAppHeartbeat,
  encodeSerialLightControl,
  encodeSerialLighting,
  parseSerialLine,
} from './protocol.js';

export function isSerialSupported() {
  return typeof navigator !== 'undefined' && 'serial' in navigator;
}

export function formatSerialPortLabel(port) {
  if (!port || typeof port.getInfo !== 'function') return 'USB Seri';
  const info = port.getInfo();
  if (info && info.usbVendorId !== undefined) {
    const vid = info.usbVendorId.toString(16).toUpperCase().padStart(4, '0');
    const pid = (info.usbProductId ?? 0).toString(16).toUpperCase().padStart(4, '0');
    if (info.usbVendorId === 0x303a) return `ESP32 USB (${vid}:${pid})`;
    return `USB Seri (${vid}:${pid})`;
  }
  return 'USB Seri Port';
}

export class SerialTransport {
  constructor(handlers = {}) {
    this.handlers = handlers;
    this.port = null;
    this.reader = null;
    this.connected = false;
    this.reconnecting = false;
    this._manualDisconnect = false;
    this._autoReconnect = true;
    this._readLoopPromise = null;
    this._writeChain = Promise.resolve();
    this._activeWriter = null;
    this._writingPeriodic = false;
    this._heartbeatTimer = null;
    this._lightingTimer = null;
    this._controlTimer = null;
    this._cfgPollTimer = null;
    this._sensorWatchdogTimer = null;

    this._lightingProfiles = null;
    this._pendingLayer = null;
    this._pendingLayerUntil = 0;
    this._pendingEvents = [];
    this._hidWrite = null;
    this._lastSensorAt = 0;
    this._sensorTimeoutNotified = false;
    this._reconnectTimer = null;
    this._reconnectAttempts = 0;

    this._onPortDisconnect = (ev) => {
      if (this.port && ev.target === this.port) {
        this._handleUnexpectedDisconnect('USB seri bağlantısı kesildi.');
      }
    };
    this._onPortConnect = (ev) => {
      if (!this.connected && !this._manualDisconnect && this._autoReconnect && this.port && ev.target === this.port) {
        this._attemptReconnect();
      }
    };
  }

  get portLabel() {
    return formatSerialPortLabel(this.port);
  }

  async getKnownPorts() {
    if (!isSerialSupported()) return [];
    return navigator.serial.getPorts();
  }

  async connect(options = {}) {
    if (!isSerialSupported()) {
      throw new Error('Bu tarayıcı Web Serial API desteklemiyor. Windows’ta Chrome veya Edge kullan.');
    }

    await this.disconnect({ keepReconnectFlag: false });
    this._manualDisconnect = false;
    this._autoReconnect = options.autoReconnect ?? true;

    let port = options.port ?? null;
    if (!port) {
      port = await navigator.serial.requestPort();
    }

    this.port = port;
    navigator.serial.addEventListener('disconnect', this._onPortDisconnect);
    navigator.serial.addEventListener('connect', this._onPortConnect);

    await this._openPort(port);
    return { port, label: this.portLabel };
  }

  async _openPort(port) {
    if (!port.readable || !port.writable) {
      await port.open({ baudRate: BAUD_RATE });
    }
    this.connected = true;
    this.reconnecting = false;
    this._reconnectAttempts = 0;
    this._lastSensorAt = 0;
    this._sensorTimeoutNotified = false;

    this._startBackgroundTimers();
    this._readLoopPromise = this._readLoop(port);
    this.enqueueLine(encodeAppHeartbeat(true)).catch(() => {});

    this.handlers.onStatus?.({
      connected: true,
      reconnecting: false,
      info: this.portLabel,
    });
  }

  async disconnect() {
    this._manualDisconnect = true;
    this._clearReconnectTimer();
    await this._teardownConnection('Bağlantı kapatıldı.');
    if (isSerialSupported()) {
      navigator.serial.removeEventListener('disconnect', this._onPortDisconnect);
      navigator.serial.removeEventListener('connect', this._onPortConnect);
    }
    this.port = null;
    this.reconnecting = false;
    this.handlers.onStatus?.({
      connected: false,
      reconnecting: false,
      info: 'Bağlı değil',
    });
  }

  async _teardownConnection(reason) {
    this.connected = false;
    this._stopBackgroundTimers();

    if (this._hidWrite) {
      const active = this._hidWrite;
      this._hidWrite = null;
      clearTimeout(active.overallTimer);
      const status = { state: 'error', message: 'Yazma sırasında bağlantı kesildi.', layer: active.layer };
      active.onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      active.resolve(false);
    }

    this._pendingLayer = null;
    this._pendingEvents = [];

    if (this.reader) {
      try {
        await this.reader.cancel();
      } catch {
        // Port zaten kapanmış olabilir
      }
    }
    if (this._readLoopPromise) {
      try {
        await this._readLoopPromise;
      } catch {
        // Kapanış hatası yoksayılır
      }
      this._readLoopPromise = null;
    }

    // İnceleme #6: port.close() öncesi aktif yazıcıyı temiz bekle / zaman aşımında iptal et
    let writeTimeoutId = null;
    try {
      await Promise.race([
        this._writeChain.catch(() => {}),
        new Promise((resolve) => {
          writeTimeoutId = setTimeout(resolve, 300);
        }),
      ]);
    } finally {
      clearTimeout(writeTimeoutId);
    }
    if (this._activeWriter) {
      const writer = this._activeWriter;
      this._activeWriter = null;
      try {
        await writer.abort(reason || 'Seri bağlantı kapatıldı.');
      } catch {
        // Yoksay
      }
      try {
        writer.releaseLock();
      } catch {
        // Yoksay
      }
    }
    this._writeChain = Promise.resolve();
    this._writingPeriodic = false;

    if (this.port) {
      try {
        await this.port.close();
      } catch {
        // Zaten kapalıysa yoksay
      }
    }
    void reason;
  }

  async _handleUnexpectedDisconnect(reason) {
    if (this._manualDisconnect || (!this.connected && this.reconnecting)) return;
    await this._teardownConnection(reason);

    if (this._autoReconnect && this.port) {
      this.reconnecting = true;
      this.handlers.onStatus?.({
        connected: false,
        reconnecting: true,
        info: 'Seri bağlantı kesildi · yeniden bağlanılıyor…',
      });
      this._scheduleReconnect();
    } else {
      this.handlers.onStatus?.({
        connected: false,
        reconnecting: false,
        info: reason || 'Bağlantı kesildi',
      });
    }
  }

  _clearReconnectTimer() {
    if (this._reconnectTimer) {
      clearTimeout(this._reconnectTimer);
      this._reconnectTimer = null;
    }
  }

  _scheduleReconnect() {
    this._clearReconnectTimer();
    if (this._manualDisconnect || !this._autoReconnect || !this.port) return;
    if (this._reconnectAttempts >= 20) {
      this.reconnecting = false;
      this.handlers.onStatus?.({
        connected: false,
        reconnecting: false,
        info: 'Seri porta yeniden bağlanılamadı',
      });
      return;
    }
    const delay = Math.min(4000, 1000 + this._reconnectAttempts * 250);
    this._reconnectTimer = setTimeout(() => {
      this._attemptReconnect();
    }, delay);
  }

  async _attemptReconnect() {
    if (this._manualDisconnect || this.connected || !this.port) return;
    this._reconnectAttempts += 1;
    try {
      const known = await this.getKnownPorts();
      if (!known.includes(this.port)) {
        this._scheduleReconnect();
        return;
      }
      await this._openPort(this.port);
    } catch {
      this._scheduleReconnect();
    }
  }

  async _readLoop(port) {
    const decoder = new TextDecoder('utf-8');
    let buffer = '';

    while (port.readable && this.connected && !this._manualDisconnect) {
      let reader;
      try {
        reader = port.readable.getReader();
        this.reader = reader;
        while (this.connected && !this._manualDisconnect) {
          const { value, done } = await reader.read();
          if (done) break;
          if (!value || value.length === 0) continue;
          buffer += decoder.decode(value, { stream: true });
          let nl;
          while ((nl = buffer.indexOf('\n')) !== -1) {
            const line = buffer.slice(0, nl).replace(/\r$/, '');
            buffer = buffer.slice(nl + 1);
            if (line.length > 0) this._handleLine(line);
          }
        }
      } catch (err) {
        if (!this._manualDisconnect) {
          this.reader = null;
          this._handleUnexpectedDisconnect(err?.message || 'Seri okuma hatası');
          return;
        }
        break;
      } finally {
        if (reader) {
          try {
            reader.releaseLock();
          } catch {
            // Yoksay
          }
        }
        this.reader = null;
      }
    }

    const tail = decoder.decode();
    if (tail) buffer += tail;
    if (buffer.trim()) this._handleLine(buffer.trim());

    if (!this._manualDisconnect && this.connected) {
      this._handleUnexpectedDisconnect('Seri akış sona erdi.');
    }
  }

  _handleLine(line) {
    const pkt = parseSerialLine(line);
    if (!pkt) {
      if (line.startsWith('K,')) {
        this.handlers.onInvalidPacket?.(line);
      }
      return;
    }

    switch (pkt.kind) {
      case 'sensor':
        this._lastSensorAt = Date.now();
        this._sensorTimeoutNotified = false;
        this.handlers.onSensorFrame?.(pkt);
        break;
      case 'rate_status':
        this.handlers.onRateStatus?.(pkt);
        break;
      case 'bridge_status':
        this.handlers.onBridgeStatus?.(pkt);
        break;
      case 'layer_status':
        if (this._pendingLayer === pkt.layer) {
          this._pendingLayer = null;
          this._maybeStopControlTimer();
        }
        this.handlers.onLayerStatus?.(pkt);
        break;
      case 'cfg_ack':
        this._handleCfgAck(pkt);
        break;
      default:
        break;
    }
  }

  _startBackgroundTimers() {
    this._stopBackgroundTimers();
    this._heartbeatTimer = setInterval(() => {
      if (!this.connected || this._writingPeriodic) return;
      this._writingPeriodic = true;
      this.enqueueLine(encodeAppHeartbeat(true))
        .catch(() => {})
        .finally(() => {
          this._writingPeriodic = false;
        });
    }, 250);

    this._lightingTimer = setInterval(() => {
      if (!this.connected || !this._lightingProfiles || this._writingPeriodic) return;
      let line;
      try {
        line = encodeSerialLighting(this._lightingProfiles);
      } catch {
        // Geçersiz profil sessizce atlanır
        return;
      }
      this._writingPeriodic = true;
      this.enqueueLine(line)
        .catch(() => {})
        .finally(() => {
          this._writingPeriodic = false;
        });
    }, 1000);

    this._sensorWatchdogTimer = setInterval(() => {
      if (!this.connected || this._lastSensorAt === 0) return;
      if (!this._sensorTimeoutNotified && Date.now() - this._lastSensorAt > 2000) {
        this._sensorTimeoutNotified = true;
        this.handlers.onWarning?.('2 saniyedir geçerli sensör paketi gelmiyor.');
      }
    }, 500);
  }

  _stopBackgroundTimers() {
    clearInterval(this._heartbeatTimer);
    clearInterval(this._lightingTimer);
    clearInterval(this._controlTimer);
    clearInterval(this._cfgPollTimer);
    clearInterval(this._sensorWatchdogTimer);
    this._heartbeatTimer = null;
    this._lightingTimer = null;
    this._controlTimer = null;
    this._cfgPollTimer = null;
    this._sensorWatchdogTimer = null;
  }

  _ensureControlTimer() {
    if (this._controlTimer) return;
    this._controlTimer = setInterval(() => {
      this._flushControlTick();
    }, 25);
  }

  _maybeStopControlTimer() {
    if (this._pendingLayer === null && this._pendingEvents.length === 0 && this._controlTimer) {
      clearInterval(this._controlTimer);
      this._controlTimer = null;
    }
  }

  _flushControlTick() {
    if (!this.connected) {
      this._maybeStopControlTimer();
      return;
    }
    const now = Date.now();
    if (this._pendingLayer !== null && now > this._pendingLayerUntil) {
      this._pendingLayer = null;
    }

    let line = null;
    if (this._pendingLayer !== null) {
      line = encodeSerialLightControl({ kind: 'layer', layer: this._pendingLayer });
    } else if (this._pendingEvents.length > 0) {
      const item = this._pendingEvents[0];
      line = encodeSerialLightControl(item);
      item.remaining -= 1;
      if (item.remaining <= 0) {
        this._pendingEvents.shift();
      }
    }

    if (line) {
      this.enqueueLine(line).catch(() => {});
    }
    this._maybeStopControlTimer();
  }

  enqueueLine(line) {
    if (!this.connected || !this.port?.writable) {
      return Promise.reject(new Error('Seri port bağlı değil.'));
    }
    const bytes = new TextEncoder().encode(line);
    const run = async () => {
      if (!this.connected || !this.port?.writable) return;
      const writer = this.port.writable.getWriter();
      this._activeWriter = writer;
      try {
        await writer.write(bytes);
      } finally {
        if (this._activeWriter === writer) {
          this._activeWriter = null;
        }
        try {
          writer.releaseLock();
        } catch {
          // Kapatma sırasında kilit zaten bırakılmış olabilir
        }
      }
    };
    this._writeChain = this._writeChain.then(run, run);
    return this._writeChain;
  }

  setLightingProfiles(profiles, immediate = true) {
    this._lightingProfiles = profiles;
    if (!this.connected || !profiles) return false;
    if (immediate) {
      const line = encodeSerialLighting(profiles);
      this.enqueueLine(line).catch(() => {});
    }
    return true;
  }

  sendLightControl(payload) {
    if (!this.connected) return false;
    if (payload.kind === 'layer') {
      encodeSerialLightControl(payload); // doğrula
      this._pendingLayer = payload.layer;
      this._pendingLayerUntil = Date.now() + 3000;
    } else {
      encodeSerialLightControl(payload); // doğrula
      if (this._pendingEvents.length >= 64) {
        this._pendingEvents.shift();
      }
      this._pendingEvents.push({ ...payload, remaining: 2 });
    }
    this._ensureControlTimer();
    this._flushControlTick();
    return true;
  }

  writeLayerProfile({ layer = null, bytes, onStatus } = {}) {
    if (!this.connected) {
      const status = { state: 'error', message: 'Seri port bağlı değil.', layer };
      onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      return Promise.resolve(false);
    }
    if (this._hidWrite) {
      const status = { state: 'error', message: 'Devam eden başka bir yazma işlemi var.', layer };
      onStatus?.(status);
      return Promise.resolve(false);
    }

    const { commands } = buildSerialCfgCommands({ layer, data: bytes });
    return new Promise((resolve) => {
      const overallTimer = setTimeout(() => {
        if (!this._hidWrite) return;
        this._hidWrite = null;
        clearInterval(this._cfgPollTimer);
        this._cfgPollTimer = null;
        const status = {
          state: 'error',
          message: 'S3 yanıtı zaman aşımına uğradı; bağlantıyı kontrol edip tekrar dene.',
          layer,
        };
        onStatus?.(status);
        this.handlers.onHidWriteStatus?.(status);
        resolve(false);
      }, 30000);

      this._hidWrite = {
        commands,
        index: 0,
        attempts: 0,
        nextAt: 0,
        layer,
        onStatus,
        overallTimer,
        resolve,
      };

      const startStatus = {
        state: 'writing',
        message: `0/${commands.length}`,
        layer,
        progress: 0,
        total: commands.length,
      };
      onStatus?.(startStatus);
      this.handlers.onHidWriteStatus?.(startStatus);

      this._pumpCfgWrite();
      this._cfgPollTimer = setInterval(() => this._pumpCfgWrite(), 50);
    });
  }

  _pumpCfgWrite() {
    const job = this._hidWrite;
    if (!job || !this.connected) return;
    const now = Date.now();
    if (now < job.nextAt) return;

    if (job.attempts >= 8) {
      clearTimeout(job.overallTimer);
      clearInterval(this._cfgPollTimer);
      this._cfgPollTimer = null;
      this._hidWrite = null;
      const status = {
        state: 'error',
        message: 'S3 yazma onayını göndermedi.',
        layer: job.layer,
      };
      job.onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      job.resolve(false);
      return;
    }

    const [line] = [job.commands[job.index].line];
    job.attempts += 1;
    job.nextAt = now + 400;
    this.enqueueLine(line).catch(() => {});
  }

  _handleCfgAck(pkt) {
    const job = this._hidWrite;
    if (!job) return;
    const expected = job.commands[job.index].expectedAck;
    if (pkt.cmdKind !== expected[0] || pkt.tx !== expected[1] || pkt.arg !== expected[2]) {
      return;
    }
    if (!pkt.ok) {
      clearTimeout(job.overallTimer);
      clearInterval(this._cfgPollTimer);
      this._cfgPollTimer = null;
      this._hidWrite = null;
      const status = { state: 'error', message: 'S3 profili reddetti.', layer: job.layer };
      job.onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      job.resolve(false);
      return;
    }

    job.index += 1;
    job.attempts = 0;
    job.nextAt = 0;
    if (job.index >= job.commands.length) {
      clearTimeout(job.overallTimer);
      clearInterval(this._cfgPollTimer);
      this._cfgPollTimer = null;
      this._hidWrite = null;
      const status = {
        state: 'saved',
        message:
          job.layer === null
            ? 'Tüm katmanlar S3’e kaydedildi.'
            : `Layer ${job.layer + 1} S3’e kaydedildi.`,
        layer: job.layer,
        progress: job.commands.length,
        total: job.commands.length,
      };
      job.onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      job.resolve(true);
    } else {
      const status = {
        state: 'writing',
        message: `${job.index}/${job.commands.length}`,
        layer: job.layer,
        progress: job.index,
        total: job.commands.length,
      };
      job.onStatus?.(status);
      this.handlers.onHidWriteStatus?.(status);
      this._pumpCfgWrite();
    }
  }
}
