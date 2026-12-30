const $ = id => document.getElementById(id);
const fmt = (n, places) => n.toLocaleString('tr-TR', {minimumFractionDigits: places, maximumFractionDigits: places});
const bindings = ['Digit2','Digit1','Digit3','KeyQ','KeyW','KeyE','KeyA','KeyS','KeyD','KeyZ','KeyX','KeyC'];
const legend = bindings.map(k => k.slice(-1));
const order = [1,0,2,3,4,5,6,7,8,9,10,11];
const colors = ['#e36951','#4ca169','#e36951','#4ca169'];
let data, scene, state, online = false, selected = 1;
let queue = Promise.resolve();
const travel = Array(12).fill(0);
// Sunucu her tuşta uyguladığı son komutun kimliğini geri yollar.
let nextId = Date.now() * 1000;
const pending = new Map();
function preview() {
    if (state) scene?.update(state, pending);
}
const held = new Set();
const releases = new Set();

const monitor = [];
function logMonitor(message) {
    const time = new Date().toLocaleTimeString('tr-TR');
    monitor.push(time + ' · ' + message);
    if (monitor.length > 100) monitor.shift();
    $('monitor-log').textContent = monitor.slice().reverse().join('\n');
}
$('monitor-clear').addEventListener('click', () => {
    monitor.length = 0;
    $('monitor-log').textContent = 'Kayıt temizlendi.';
});
let monitorState = null;
function observeMonitor(s) {
    const fields = [['vbus','USB'], ['active_transport','Taşıyıcı'], ['ble_connected','Bluetooth'],
        ['rf_connected','2,4 GHz'], ['guc_modu','Güç modu'], ['katman','Katman']];
    if (monitorState) for (const [key, label] of fields) {
        if (s[key] !== undefined && monitorState[key] !== s[key])
            logMonitor(label + ' · ' + String(monitorState[key]) + ' → ' + String(s[key]));
    }
    monitorState = s;
}
function connection(ok) {
    online = ok;
    $('connection').textContent = ok ? 'Emülatör bağlı' : 'Sunucu kapalı';
    $('connection').classList.toggle('online', ok);
    document.querySelectorAll('[data-live]').forEach(el => { el.disabled = !ok; });
}
function send(obj) {
    if (!online) return;
    logMonitor('İstek · ' + JSON.stringify(obj));
    queue = queue.then(async () => {
        const response = await fetch('./komut', {method:'POST', headers:{'Content-Type':'application/json'},
            body:JSON.stringify(obj), signal:AbortSignal.timeout(2000)});
        if (!response.ok) throw Error('Komut işlenemedi (' + response.status + ')');
    }).catch(e => {
        if (obj.id && pending.get(obj.tus)?.id === obj.id) {
            pending.delete(obj.tus); preview(); $('lag').textContent = 'Komut iletilemedi';
        }
        logMonitor('Hata · ' + e.message);
        $('warnings').textContent = e.message;
    });
}
function select(i) {
    selected = i;
    preview();
    if (!data) return;
    const k = data.keys[i];
    $('key-label').textContent = [k.mx, k.drv, k.ktm].join(' · ');
    document.querySelectorAll('#keygrid button').forEach(b => b.setAttribute('aria-current', Number(b.dataset.i) === i));
    updateTravel();
}
function updateTravel() {
    const mm = state?.tus_mm[selected] ?? 0;
    $('travel-value').textContent = state ? fmt(mm,2) + ' mm' : '— mm';
    if (document.activeElement !== $('travel')) $('travel').value = mm;
    $('ktm-thresholds').textContent = state?.ktm_tetik_mm ? 'Tetik eşiği ' + fmt(state.ktm_tetik_mm[selected],2) + ' mm · Bırakma eşiği ' + fmt(state.ktm_birak_mm[selected],2) + ' mm' : '';
    $('ktm-value').textContent = 'KTM ' + (state ? state.ktm[selected] ? 'tetik' : 'serbest' : '—');
}
let lastEvents;
function updateEvents(snapshot) {
    const events = snapshot.ktm_olaylari || [];
    const stamp = events.length ? JSON.stringify(events[events.length - 1]) : '';
    if (lastEvents === stamp || !data) return;
    lastEvents = stamp;
    const rows = events.slice().reverse().map(event => {
        const key = data.keys[event.tus];
        const row = document.createElement('tr');
        for (const value of [
            fmt(event.zaman_us / 1000, 3) + ' ms',
            key.mx + ' · ' + key.ktm,
            (event.aktif ? 'Tetiklendi' : 'Bırakıldı') + (event.dig ? '' : ' (besleme kapalı)'),
            fmt(event.mm, 2) + ' mm', fmt(event.esik_mm, 2) + ' mm'
        ]) {
            const td = row.insertCell();
            td.textContent = value;
        }
        return row;
    });
    $('ktm-events').replaceChildren(...rows);
    $('ktm-empty').hidden = rows.length > 0;
}
function setTravel(i, mm) {
    if (!online) return;
    select(i);
    travel[i] = Math.round(Math.min(3.9,Math.max(0,mm))*100)/100;
    const id = ++nextId;
    pending.set(i, {id, mm:travel[i], start:performance.now()});
    preview();
    $('lag').textContent = 'Kart yanıtı bekleniyor…';
    send({tus:i, mm:travel[i], id});
}
function press(i) {
    select(i);
    if (!online || held.has(i)) return;
    held.add(i);
    setTravel(i,1.95);
    setTravel(i,3.9);
}
function release(i) {
    if (!held.delete(i)) return;
    setTravel(i,1.95);
    setTravel(i,0);
}
function selectWheel(i, sign) { setTravel(i, travel[i] + sign * .15); }
function momentary(el, down, up) {
    let active=false;
    const start=() => { if (!active) {active=true; down();} };
    const end=() => { if (active) {active=false; up();} };
    el.addEventListener('pointerdown', e => {
        if(e.button!==0 || el.disabled) return;
        el.setPointerCapture(e.pointerId); start();
    });
    for (const event of ['pointerup','pointercancel','lostpointercapture','blur']) el.addEventListener(event,end);
    el.addEventListener('keydown',e=>{if(['Space','Enter'].includes(e.code)){e.preventDefault();start();}});
    el.addEventListener('keyup',e=>{if(['Space','Enter'].includes(e.code)){e.preventDefault();end();}});
    releases.add(end);
}
function initKeys() {
    for (const i of order) {
        const b = document.createElement('button');
        b.dataset.i = i; b.dataset.live = ''; b.disabled=!online;
        const name=document.createElement('b'), ref=document.createElement('span');
        name.textContent=legend[i]; ref.textContent=data.keys[i].mx; b.append(name,ref);
        b.title = [data.keys[i].mx, data.keys[i].drv, data.keys[i].ktm].join(' · ');
        $('keygrid').append(b);
        momentary(b,()=>press(i),()=>release(i));
        b.addEventListener('focus',()=>select(i));
        b.addEventListener('wheel',e=>{e.preventDefault();selectWheel(i,-Math.sign(e.deltaY));},{passive:false});
    }
    select(selected);
}
for (let i=0;i<4;i++) {
    const lamp = document.createElement('span'), dot=document.createElement('i');
    lamp.append(dot,'D'+(i+8)); dot.className='lamp'; dot.style.setProperty('--led',colors[i]);
    lamp.title = 'Katman ' + i;
    $('leds').append(lamp);
}
for (let i=0;i<12;i++) {
    const dot = document.createElement('i'); dot.title='NEO'+(i+1); $('pixels').append(dot);
}
for (const [key,name] of [['sarj','Şarj'],['v5','5 V'],['analog','Analog'],['dig','Dijital']]) {
    const tag=document.createElement('span'); tag.dataset.key=key;
    tag.append(document.createElement('i'),name); $('rails').append(tag);
}
let lastSpeedSample = -1;
function renderSpeed(s) {
    if (lastSpeedSample === s.hiz_toplam) return;
    lastSpeedSample = s.hiz_toplam;
    const samples = s.hiz_son || [];
    const current = samples.at(-1);
    if (current != null && current < 0.98) logMonitor('Yavaş ölçüm · ' + fmt(current, 3) + '× · USB ' + (s.vbus ? 'takılı' : 'çıkarılmış') + ' · taşıyıcı ' + (s.active_transport ?? 'bilinmiyor'));
    $('rt-now').textContent = current == null ? '—' : fmt(current, 3) + '×';
    $('rt-session').textContent = samples.length
        ? 'Son ölçümlerde en düşük ' + fmt(Math.min(...samples), 3) + '× · Bu oturumda ' + s.hiz_toplam + ' ölçümün ' + s.hiz_yavas + ' tanesi yavaş.'
        : 'Ölçüm bekleniyor.';
    $('rt-history').replaceChildren(...samples.map(ratio => {
        const bar = document.createElement('i');
        bar.style.height = Math.min(100, Math.max(2,ratio * 80)) + '%';
        bar.classList.toggle('slow', ratio < 0.98);
        bar.title = fmt(ratio, 3) + '×';
        return bar;
    }));
}
function render(s) {
    observeMonitor(s);
    renderSpeed(s);
    if (state && s.zaman_us < state.zaman_us) pending.clear();
    state=s;
    for (const [i, cmd] of pending) {
        if (s.tus_id[i] === cmd.id) {
            pending.delete(i);
            $('lag').textContent = (data?.keys[i].mx || 'Tuş') + ' · ' + Math.round(performance.now()-cmd.start) + ' ms (kart yanıtı)';
        } else if (performance.now()-cmd.start > 5000) {
            pending.delete(i); $('lag').textContent = 'Kart yanıtı gözlenmedi';
        }
    }
    $('revision').hidden=false;
    $('revision').textContent=s.rev===22?'Rev 2.2':'Rev 2.1';
    $('active-layer').textContent=s.katman===null?'Belirsiz':s.katman+' · D'+(8+s.katman);
    const modes={Active:'Aktif', Idle:'Boşta', Sleep:'Uyku', Halt:'Duraklatıldı', Shutdown:'Kapalı'};
    $('power').textContent=(modes[s.guc_modu] || s.guc_modu)+' · Çip ort. '+fmt(s.ortalama_ua/1000,2)+' mA (tahmin)';
    $('transport').textContent=s.usb_tanindi?'USB tanındı':s.kopru_olayi?'Son köprü olayı · '+s.kopru_olayi:'Gözlenmedi';
    $('rev22-controls').hidden=s.rev!==22;
    $('wireless-controls').hidden=!s.wireless_ready;
    $('wireless-link').hidden=!!s.wireless_ready;
    if(s.wireless_ready){
        $('ble-status').textContent=s.ble_connected?'Bağlı':s.ble_advertising?'Bağlantı bekliyor':'Kapalı';
        $('ble-toggle').textContent=s.ble_connected?'Bağlantıyı kes':'Bağla';
        $('ble-toggle').disabled=!online || (!s.ble_connected && !s.ble_advertising);
        $('rf-status').textContent=s.rf_connected?'Bağlı':s.rf_enabled?'Bağlantı bekliyor':'Bağlantı kesildi';
        $('rf-toggle').textContent=s.rf_enabled?'Kanalı kapat':'Kanalı aç';
    }
    const other=$('ktm-other');
    const front=s.ktm_tetik_mm?.[0]<1;
    const standardPort=location.port===(front?'8776':'8775') && s.rev===21;
    $('ktm-profiles').hidden=!standardPort;
    if(standardPort){
        other.href=front?'http://127.0.0.1:8775/':'http://127.0.0.1:8776/';
        other.textContent=front?'Arka yüz · 1,92 mm’ye geç':'Ön yüz deneyi · 0,62 mm’ye geç';
    }
    if (s.rev===22) {
        $('source').value=s.cc_mv;
        $('ichg').textContent=fmt(s.ichg_ma/1000,2)+' A';
        $('mux').textContent=(s.mux_cc?'CC_AVG':'VANA_SENSE')+' · '+fmt(s.pa14_mv/1000,3)+' V';
        $('cc-note').textContent='Aktif CC ≈ '+fmt((s.vbus?s.cc_mv:0)/1000,2)+' V · Donanımda doğrulanmadı';
    }
    $('clock').textContent=fmt(s.zaman_us/1e6,3)+' s';
    $('rt-avg').textContent=fmt(s.oran,2)+' ×';
    $('usb').checked=s.vbus; $('usb').title=s.usb_tanindi?'USB tanındı':'USB tanınmadı';
    $('battery-value').textContent=s.pil_mv+' mV';
    if (document.activeElement!==$('battery')) $('battery').value=s.pil_mv;
    $('layer').classList.toggle('held',s.layer_btn);
    $('dial').classList.toggle('held',s.enc_btn);
    const ids=s.hid.map(n=> (n>=4 && n<=29 ? String.fromCharCode(65+n-4)+' ' : '')+'0x'+n.toString(16).padStart(2,'0'));
    if (s.modifier) ids.unshift('Mod 0x'+s.modifier.toString(16));
    $('hid').textContent=s.usb_tanindi?(ids.join(' · ')||'Tuş yok'):(s.vbus?'Tanıma bekleniyor':'USB çıkarıldı');
    $('text').textContent=s.metin || '—';
    $('uart').textContent=s.uart.join('\n') || 'UART2 verisi bekleniyor.';
    $('warnings').textContent=s.uyarilar.join(' · ') || 'Kart uyarısı yok.';
    $('warnings').classList.toggle('warn',s.uyarilar.length>0);
    $('rgb-note').textContent=(s.kare ? s.kare+' RGB karesi alındı' : s.pencere_disi ? 'PB10 verisi var, geçerli RGB karesi bekleniyor' : 'Firmware henüz RGB göndermiyor')+' · '+fmt(s.rgb_fps,1)+' FPS (duvar saati) · Zamanlama ihlali '+s.pencere_disi;
    [...$('leds').children].forEach((el,i)=>el.firstChild.classList.toggle('on',s.led[i]));
    [...$('pixels').children].forEach((el,i)=>el.style.backgroundColor='rgb('+s.rgb[i].join(',')+')');
    [...$('rails').children].forEach(el=>el.classList.toggle('on',s[el.dataset.key]));
    [...$('keygrid').children].forEach(el=>{
        const i=Number(el.dataset.i);
        el.style.setProperty('--travel',s.tus_mm[i]/3.9*100+'%');
        el.classList.toggle('trigger',s.ktm[i] && s.dig);
    });
    updateEvents(s); updateTravel(); preview();
}
async function poll() {
    try {
        const res=await fetch('./durum',{cache:'no-store',signal:AbortSignal.timeout(1500)});
        if (!res.ok) throw Error();
        const s=await res.json(); if (!Array.isArray(s.tus_mm)) throw Error();
        if (!online) {connection(true);s.tus_mm.forEach((v,i)=>travel[i]=v);}
        render(s);
    } catch {
        connection(false);
        if (state) {
            state=null; lastSpeedSample=-1; $('rt-history').replaceChildren(); $('rt-session').textContent='Bağlantı kesildi.'; pending.clear(); $('revision').hidden=$('rev22-controls').hidden=true; scene?.update(null); $('rgb-note').textContent='Canlı veri yok.';
            for (const id of ['hid','text','uart','clock','rt-avg','rt-now','battery-value','warnings','active-layer','power','transport','lag']) $(id).textContent='—';
            document.querySelectorAll('.on,.trigger,.held').forEach(el=>el.classList.remove('on','trigger','held'));
            [...$('pixels').children].forEach(el=>el.style.backgroundColor='transparent');
            [...$('keygrid').children].forEach(el=>el.style.setProperty('--travel','0%'));
            $('usb').checked=false;updateTravel();
        }
    } finally {setTimeout(poll,online ? 40 : 1500);}
}
$('ble-toggle').onclick=()=>send({ble_connect:!state?.ble_connected});
$('rf-toggle').onclick=()=>send({rf_connect:!state?.rf_enabled});
$('source').onchange=e=>send({cc_mv:Number(e.target.value)});
$('usb').onchange=e=>send({usb:e.target.checked});
$('battery').oninput=e=>{$('battery-value').textContent=e.target.value+' mV';};
$('battery').onchange=e=>send({pil:Number(e.target.value)});
$('travel').oninput=e=>setTravel(selected,Number(e.target.value));
$('reset').onclick=()=>{layerSources.clear();held.clear();pending.clear();travel.fill(0);$('lag').textContent='—';send({reset:true});};
momentary($('enc-press'),()=>send({enc_btn:true}),()=>send({enc_btn:false}));
const layerSources=new Set();
function layerHold(source,down) {
    const wasHeld=layerSources.size>0;
    if(down)layerSources.add(source);else layerSources.delete(source);
    const isHeld=layerSources.size>0;
    if(wasHeld!==isHeld && online)send({layer_btn:isHeld});
}
momentary($('layer'),()=>layerHold('control',true),()=>layerHold('control',false));
let degrees=0;
function turn(n) {
    if (!online || !n) return;
    degrees+=n*18; $('dial').style.transform='rotate('+degrees+'deg)'; send({enc:n});
}
$('enc-minus').onclick=()=>turn(-1); $('enc-plus').onclick=()=>turn(1);
const dial=$('dial'); let drag=null;
dial.onpointerdown=e=>{ if(e.button!==0)return;dial.setPointerCapture(e.pointerId); drag={x:e.clientX,y:e.clientY,turned:false}; };
dial.onpointermove=e=>{
    if (!drag) return;
    const d=e.clientX-drag.x-(e.clientY-drag.y);
    if (Math.abs(d)>9) {turn(Math.sign(d));drag={x:e.clientX,y:e.clientY,turned:true};}
};
dial.onpointerup=()=>{if(drag && !drag.turned){send({enc_btn:true});setTimeout(()=>send({enc_btn:false}),300);} drag=null;};
dial.onpointercancel=()=>{drag=null;};
dial.onkeydown=e=>{
    if (e.code==='ArrowLeft' || e.code==='ArrowRight') {e.preventDefault();turn(e.code==='ArrowLeft'?-1:1);}
    if (['Space','Enter'].includes(e.code)) {e.preventDefault();if(!e.repeat)send({enc_btn:true});}
};
dial.onkeyup=e=>{if(['Space','Enter'].includes(e.code)){e.preventDefault();send({enc_btn:false});}};
dial.onblur=()=>{if(online)send({enc_btn:false});};
dial.addEventListener('wheel',e=>{e.preventDefault();turn(-Math.sign(e.deltaY));},{passive:false});

window.addEventListener('keydown',e=>{
    if (e.code==='ShiftLeft' && online && !e.target.closest('input,textarea,select')) {
        e.preventDefault();layerHold('keyboard',true);return;
    }
    const i=bindings.indexOf(e.code);
    if (i<0 || !online || !data || e.ctrlKey || e.altKey || e.metaKey || e.target.closest('input,textarea,select')) return;
    e.preventDefault();if(!e.repeat) press(i);
});
window.addEventListener('keyup',e=>{if(e.code==='ShiftLeft')layerHold('keyboard',false);const i=bindings.indexOf(e.code);if(i>=0) release(i);});
window.addEventListener('blur',()=>{for(const i of [...held]) release(i); for(const end of releases) end();layerHold('keyboard',false);});

poll();
try {
    const res=await fetch('./parcalar.json'); if(!res.ok) throw Error();
    data=await res.json();initKeys();
    // CDN erişimi gecikirse kurulumdaki çevrimdışı görüntüleyiciyi kullan.
    let runtime;
    try {
        runtime=await Promise.race([import('./scene.js'),new Promise((_,reject)=>setTimeout(()=>reject(Error('CDN zaman aşımı')),4000))]);
    } catch {
        await window.yerelBetik('./yerel-3d.js');runtime=window.MacropadGorunum;
    }
    const {initScene}=runtime;
    scene=await initScene(data,{selected:()=>selected,legend,press,release,selectWheel,select,layer:(v,source)=>layerHold(source,v),online:()=>online});
    preview();
} catch (e) {
    $('model-state').textContent='3D yüklenemedi · KiCad üst görünüşü';
    $('detail').disabled=$('caps').disabled=true;
    document.querySelectorAll('#views button').forEach(b=>b.disabled=true);
    console.error('3D görüntüleyici',e);
}
