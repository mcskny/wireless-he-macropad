import { buildLightingProfiles } from './page_aydinlatma.js';
import { computeLedColors } from './page_canli.js';
import { store } from './state.js';

const el = id => document.getElementById(id);
const key = el('sim-key');
const depth = el('sim-depth');
const release = el('sim-release');
const format = (n, digits) => n.toLocaleString('tr-TR', {minimumFractionDigits: digits, maximumFractionDigits: digits});
let keys, snapshot, lastEvent, lastSeq, connected = false, lastConnection = null;
let pending = Promise.resolve();
const physical = [1,0,2,3,4,5,6,7,8,9,10,11];

function sendDepth(mm) {
  const tus = Number(key.value);
  pending = pending.then(async () => {
    const response = await fetch('/komut', {method:'POST', headers:{'Content-Type':'application/json'},
      body:JSON.stringify({tus, mm}), signal:AbortSignal.timeout(2000)});
    if (!response.ok) throw Error();
  }).catch(() => {el('sim-reading').textContent = 'Tuş komutu iletilemedi.';});
}
depth.addEventListener('input', () => sendDepth(Number(depth.value)));
release.addEventListener('click', () => sendDepth(0));
const studioKey = pos => (pos % 3)*4 + Math.floor(pos/3);
key.addEventListener('change', () => {
  store.set('selected', studioKey(physical.indexOf(Number(key.value))));
  if (snapshot) render(snapshot);
});
store.on('selected:change', ({selected}) => {
  if (keys) key.value = physical.find((_, pos) => studioKey(pos) === selected);
  if (snapshot) render(snapshot);
});

function render(s) {
  const i = Number(key.value);
  const mm = s.tus_mm[i];
  if (document.activeElement !== depth || !depth.matches(':active')) depth.value = mm;
  el('sim-mm').textContent = format(mm, 2) + ' mm';
  el('sim-reading').textContent = (s.dig ? (s.ktm[i] ? 'KTM tetikte' : 'KTM serbest') : 'Dijital besleme kapalı')
    + ' · Tetik ' + format(s.ktm_tetik_mm[i],2) + ' mm · Bırakma ' + format(s.ktm_birak_mm[i],2)
    + ' mm · ADC ' + (s.adc_raw?.[i] ?? '—') + ' · Kart zamanı ' + format(s.zaman_us / 1e6,3) + ' s';
  const events = s.ktm_olaylari;
  const stamp = JSON.stringify(events.at(-1) ?? null);
  if (stamp !== lastEvent) {
    const rows = events.slice().reverse().map(e => {
      const row = document.createElement('div');
      row.textContent = format(e.zaman_us / 1000,3) + ' ms · ' + keys[e.tus].mx + ' / ' + keys[e.tus].ktm + ' · '
        + (e.aktif ? 'Tetiklendi' : 'Bırakıldı') + ' · ' + format(e.mm,2) + ' mm (eşik ' + format(e.esik_mm,2) + ' mm)'
        + (e.dig ? '' : ' · besleme kapalı');
      return row;
    });
    el('sim-events').replaceChildren(...(rows.length ? rows : ['Henüz geçiş yok.']));
    lastEvent = stamp;
  }
}

let requestedLayer = null;
let readingLayer = false;
let previousFrame = null;
let eventId = -1;
let lastActivity = performance.now();
const hits = [];
const hues = [];
let waves = [];
let hitCount = 0;
function requestLayer(layer) {
  if (!readingLayer && Number.isInteger(layer) && layer >= 0 && layer < 4) {
    requestedLayer = layer;
    lastActivity = performance.now();
  }
}
store.on('layer:change', ({layer}) => requestLayer(layer));
store.on('config:changed', () => { lastActivity = performance.now(); });

function registerHit(index, peak = 1) {
  if (!Number.isInteger(index) || index < 0 || index >= 12) return;
  lastActivity = performance.now();
  const time = lastActivity / 1000;
  const speed = store.get('config').layers[store.get('layer')]?.light?.speed ?? 50;
  const hue = (++hitCount * 0.61803398875) % 1;
  hits[index] = {key:index, time};
  hues[index] = hue;
  waves.push({key:index, time, peak, hue, duration:Math.max(0.3, 3 - speed * 0.025)});
}

async function command(payload) {
  const response = await fetch('/komut', {method:'POST', headers:{'Content-Type':'application/json'},
    body:JSON.stringify(payload), signal:AbortSignal.timeout(4000)});
  if (!response.ok) throw Error('HTTP ' + response.status);
}

function connection(s) {
  const active = s.active_transport;
  const allows = n => active == null || active === n;
  if (allows(1) && s.usb_tanindi && s.vbus) return {kind:'usb', connected:true, info:'USB · CH585M'};
  if (allows(3) && s.ble_connected) return {kind:'ble', connected:true, info:'Bluetooth · CH585M'};
  if (allows(2) && s.rf_connected) return {kind:'rf', connected:true, info:'2,4 GHz · Dongle'};
  return {kind:null, connected:false, info:active === 3 ? 'Bluetooth bağlı değil' : active === 2 ? '2,4 GHz dongle bağlı değil' : 'Cihaz bağlantısı yok'};
}

// Studio ve firmware efektleri farklı sırada numaralandırıyor.
const fwEffect = [0, 1, 2, 5, 6, 7, 4, null, 9, 8];
function lightProfile(cfg, layer) {
  const [effect, r, g, b, brightness] = buildLightingProfiles(cfg)[layer];
  if (fwEffect[effect] == null) return null;
  return [fwEffect[effect], Math.round(brightness * 255 / 100), r, g, b, 0, 0]
    .map(v => v.toString(16).padStart(2, '0')).join('');
}
async function syncControls(s) {
  const status = el('sim-control-status');
  const link = connection(s);
  if (!link.connected || (link.kind !== 'usb' && s.active_transport == null)) {
    previousFrame = null;
    requestedLayer = null;
    status.textContent = link.connected ? 'Kablosuz Studio için güncel simülatör gerekiyor.' : link.info;
    return;
  }
  if (requestedLayer !== null) {
    const layer = requestedLayer;
    if (s.katman !== layer) await command({layer});
    if (requestedLayer !== layer) return;
    requestedLayer = null;
  } else if (Number.isInteger(s.katman) && s.katman !== store.get('layer')) {
    readingLayer = true;
    try { store.set('layer', s.katman); } finally { readingLayer = false; }
    lastActivity = performance.now();
  }
  const cfg = store.get('config');
  const light = cfg.layers[store.get('layer')]?.light;
  if (!light) return;
  if (link.kind !== 'usb') {
    const layer = store.get('layer');
    const profile = lightProfile(cfg, layer);
    if (!profile) {
      status.textContent = link.info + ' · Basılan yerden dalga yalnız USB üzerinden destekleniyor.';
      return;
    }
    const stamp = link.kind + '/' + layer + '/' + profile;
    if (previousFrame !== stamp) {
      await command({light_profile:profile});
      previousFrame = stamp;
    }
    status.textContent = link.info + ' · Katman ve ışık profili etkin';
    return;
  }
  const percents = Array(12);
  physical.forEach((http, pos) => { percents[studioKey(pos)] = Math.min(100, s.tus_mm[http] / 3.9 * 100); });
  for (const e of s.ktm_olaylari) {
    if (e.id > eventId && e.aktif) registerHit(studioKey(physical.indexOf(e.tus)), Math.min(1,e.mm/3.9));
    eventId = Math.max(eventId, e.id);
  }
  const now = performance.now();
  waves = waves.filter(w => now / 1000 - w.time < 5);
  const idleMinutes = [0,1,5,10,30][cfg.lightingIdleCode] || 0;
  const brightness = light.brightness ?? 60;
  const colors = computeLedColors({light, active:!idleMinutes || now-lastActivity < idleMinutes*60000,
    timeSec:now/1000, brightnessScale:brightness ? Math.min(brightness,cfg.brightness ?? 60)/brightness : 0,
    keyLightHits:hits, keyLightHues:hues, lightWaves:waves, visualPercents:percents});
  const frame = Array(12);
  physical.forEach((http,pos) => { frame[Number(keys[http].neo.slice(3))-1] = colors[studioKey(pos)].slice(1); });
  const rgb = frame.join('');
  if (rgb !== previousFrame) {
    await command({rgb_hex:rgb});
    previousFrame = rgb;
  }
  status.textContent = 'Katman ve aydınlatma · canlı USB bağlantısı';
}

async function poll() {
  try {
    if (!keys) {
      const response = await fetch('/parcalar.json');
      if (!response.ok) throw Error();
      keys = (await response.json()).keys;
      key.replaceChildren(...physical.map(i => new Option(keys[i].mx + ' · ' + keys[i].ktm, i)));
      store.set('selected', studioKey(0));
    }
    const response = await fetch('/durum', {cache:'no-store', signal:AbortSignal.timeout(1500)});
    if (!response.ok) throw Error();
    const s = await response.json();
    render(s);
    if (!snapshot || s.zaman_us < snapshot.zaman_us) {
      previousFrame = null;
      eventId = s.ktm_olaylari.at(-1)?.id ?? -1;
      waves = []; hits.length = 0;
    }
    snapshot = s;
    const link=connection(s);
    const connectionStamp=JSON.stringify(link);
    if (connectionStamp !== lastConnection) {
      previousFrame = null;
      store.emit('conn:status',link);
      lastConnection=connectionStamp;
    }
    connected = true;
    depth.disabled = release.disabled = false;
    if (link.kind !== 'ble' && link.connected && Array.isArray(s.adc_raw) && s.adc_seq !== lastSeq) {
      // Studio labels KEYs by column; the board API numbers sockets in PCB order.
      const raw = Array(12);
      physical.forEach((index, pos) => {raw[studioKey(pos)] = s.adc_raw[index];});
      store.emit('sensor:frame',{t:Date.now(),raw,extra:{sampleId:s.adc_seq,demo:false}});
    }
    lastSeq = s.adc_seq;
    try { await syncControls(s); }
    catch (error) { el('sim-control-status').textContent = 'Kart komutu onaylanmadı · ' + error.message; }
  } catch {
    requestedLayer = null; previousFrame = null;
    if (connected) store.emit('conn:status',{kind:null,connected:false,info:'Simülatör çevrimdışı'});
    lastConnection = null;
    connected = false; snapshot = null; lastSeq = null;
    depth.disabled = release.disabled = true;
    el('sim-reading').textContent = 'Simülatör bağlantısı bekleniyor…';
    el('sim-control-status').textContent = 'Simülatör bağlantısı bekleniyor…';
  } finally {setTimeout(poll, connected ? 80 : 1000);}
}
poll();

export const device = {
  demo:{active:false},
  send(type, payload) {
    if (type === 'layer') requestLayer(payload.layer);
    else if ((type === 'light-control' || type === 'light_control') && payload.kind === 'hit') registerHit(payload.key);
    else if (type === 'lighting') previousFrame = null;
    else return false;
    return Boolean(snapshot && connection(snapshot).connected);
  }
};

window.addEventListener('pagehide', () => {
  if (snapshot && connection(snapshot).kind === 'usb' && previousFrame !== null) navigator.sendBeacon('/komut', new Blob([JSON.stringify({rgb_live:false})], {type:'application/json'}));
  previousFrame = null;
});
