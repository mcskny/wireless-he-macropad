# Wireless HE Studio — Web sürümü (Windows/Chrome/Edge) — ortak sözleşme

Kaynak (SADECE OKU, değiştirme): `../../examples/macropad_12_idf/`
- `mac_app/Native.swift` (ana arayüz + model + config), `mac_app/BLEStudio.swift` (BLE kontrol), `mac_app/Model3D.swift` (3D),
  `mac_app/Studio.swift`, `mac_app/README.md`, `mac_app/assets/` (macropad.usdz, ikonlar), `server.py` (USB seri → yerel arayüz köprüsü),
  `main/index.html`, `main/studio.html` (eski web arayüzleri — işine yarayan kısımları al), `../../Firmware/tools/validate_studio_config.py`.

Hedef: Mac uygulamasının yaptığı her şeyi tarayıcıda yapan, Windows'ta Chrome/Edge ile çalışan web uygulaması.
- Kurulum/derleme YOK: düz HTML + ES modülleri. `python3 -m http.server` ile `v2/studio/` kökünden açılınca çalışmalı.
- Seri: **Web Serial API** (server.py'nin yaptığı ayrıştırmayı tarayıcıda yap). BLE: **Web Bluetooth** (BLEStudio.swift ile aynı servis/karakteristik).
- 3D: three.js, importmap ile sabit sürüm: `https://cdn.jsdelivr.net/npm/three@0.160.0/build/three.module.js` ve `.../examples/jsm/`.
- Arayüz dili Türkçe, metinler Mac uygulamasıyla aynı. Görünüm Mac uygulamasına benzesin (koyu/açık tema, kartlar).
- Donanım yokken de açılmalı: "bağlı değil" durumunda demo/taslak verisi gösterilebilir ama gerçek veri gibi sunulmamalı (Mac README'deki kural).

## Ortak durum: `js/state.js` (yalnız kabuk yazar)
```js
import { store } from './state.js';
store.get('config')            // tüm ayar nesnesi (Mac'teki model.config ile aynı JSON şekli)
store.set('config.layers', v)  // nokta yolu; 'config:changed' olayı yayar ve localStorage'a kaydeder
store.on('olay', fn) / store.off('olay', fn) / store.emit('olay', veri)
```
Olaylar:
- `conn:status`  {kind: 'serial'|'ble'|null, connected: bool, info?: string}     
- `sensor:frame` {t: ms, raw: number[12], extra?: {...}}  kanal sırası Mac'tekiyle aynı (KEY0..11)
- `device:event` {type, ...} seri/BLE'den gelen diğer durum paketleri (katman, hız, köprü, aydınlatma)
- `config:changed` {path}  (state.js yayar)
- `page:change` {page}
Cihaza gönderme: `import { device } from './device.js'` → `device.send(type, payload)` (bağlı değilse false döner).

## Sayfalar
Her sayfa modülü: `export function mount(el)`, `export function unmount()`. Kabuk menüden çağırır.
Sayfa adları (Mac ile aynı): "Canlı test", "Katmanlar", "Oyun profili", "Aydınlatma", "Özellikler".

## Modüller
| Modül | Dosyalar |
|---|---|
| kabuk | `index.html`, `css/app.css`, `js/app.js`, `js/state.js`, `js/config.js` (config şeması, varsayılan, içe/dışa aktarma, doğrulama), `js/page_ozellikler.js`, `README.md` |
| bağlantı | `js/device.js`, `js/serial.js`, `js/ble.js`, `js/protocol.js`, `js/demo_source.js` (bağlı değilken sahte veri, açıkça "demo" etiketli) |
| 3D | `js/model3d.js`, `assets/macropad.glb` (usdz'den dönüştür), `assets/` altındaki 3D ile ilgili dosyalar |
| canlı test | `js/page_canli.js`, `js/charts.js` |
| ayar sayfaları | `js/page_katmanlar.js`, `js/page_oyun.js`, `js/page_aydinlatma.js` |

3D görünüm sayfalarda kullanılacaksa: `import { createModelView } from './model3d.js'` → `createModelView(el, {onKeyClick(i){}})` → `{setKeyDepth(i, 0..1), setLeds(colors[12]), setLayer(n), dispose()}`.

