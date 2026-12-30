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

## Ortak durum: `js/state.js` (H1 yazar; diğerleri sadece kullanır)
```js
import { store } from './state.js';
store.get('config')            // tüm ayar nesnesi (Mac'teki model.config ile aynı JSON şekli)
store.set('config.layers', v)  // nokta yolu; 'config:changed' olayı yayar ve localStorage'a kaydeder
store.on('olay', fn) / store.off('olay', fn) / store.emit('olay', veri)
```
Olaylar:
- `conn:status`  {kind: 'serial'|'ble'|null, connected: bool, info?: string}      (H2 yayar)
- `sensor:frame` {t: ms, raw: number[12], extra?: {...}}  kanal sırası Mac'tekiyle aynı (KEY0..11) (H2 yayar)
- `device:event` {type, ...} seri/BLE'den gelen diğer durum paketleri (katman, hız, köprü, aydınlatma) (H2 yayar)
- `config:changed` {path}  (state.js yayar)
- `page:change` {page}     (H1 yayar)
Cihaza gönderme: `import { device } from './device.js'` → `device.send(type, payload)` (H2 yazar; bağlı değilse false döner).

## Sayfalar
Her sayfa modülü: `export function mount(el)`, `export function unmount()`. H1 menüden çağırır.
Sayfa adları (Mac ile aynı): "Canlı test", "Katmanlar", "Oyun profili", "Aydınlatma", "Özellikler".

## Dosya sahipliği (BAŞKASININ DOSYASINA YAZMA)
| Ajan | Dosyalar |
|---|---|
| H1 kabuk | `index.html`, `css/app.css`, `js/app.js`, `js/state.js`, `js/config.js` (config şeması, varsayılan, içe/dışa aktarma, doğrulama), `js/page_ozellikler.js`, `README.md` |
| H2 bağlantı | `js/device.js`, `js/serial.js`, `js/ble.js`, `js/protocol.js`, `js/demo_source.js` (bağlı değilken sahte veri, açıkça "demo" etiketli) |
| H3 3D | `js/model3d.js`, `assets/macropad.glb` (usdz'den dönüştür), `assets/` altındaki 3D ile ilgili dosyalar |
| H4 canlı test | `js/page_canli.js`, `js/charts.js` |
| H5 ayar sayfaları | `js/page_katmanlar.js`, `js/page_oyun.js`, `js/page_aydinlatma.js` |

Başka bir dosyaya ihtiyacın olursa kendi dosyanda yaz; başkasının dosyasından bir şey bekliyorsan sözleşmedeki imzaya güven ve `durum/` dosyana not düş.
3D görünüm sayfalarda kullanılacaksa: `import { createModelView } from './model3d.js'` → `createModelView(el, {onKeyClick(i){}})` → `{setKeyDepth(i, 0..1), setLeds(colors[12]), setLayer(n), dispose()}` (H3 yazar).

## İlerleme
Her ajan `durum/H<n>.md` dosyasına sık sık `SS:DD — ne yaptı / ne yapıyor` satırı ekler; bitince "BİTTİ" ve test özeti yazar.

## Ek görev (2. dalga) — eksik sayfalar
Mevcut dosyaların hepsi BİTTİ ve test edildi; bunlara DOKUNMA (gerekirse durum dosyana not düş).
| Ajan | Dosya | Swift kaynağı (Native.swift) |
|---|---|---|
| H6 | `js/page_hall.js` ("Hall ayarları") | `HallView` |
| H7 | `js/page_guc.js` ("Güç ve pil") | `PowerView` |
| H8 | `js/page_gelismis.js` ("Gelişmiş": SOCD, joystick ve makro taslakları) | `AdvancedView` |
app.js bu dosyaları zaten bu adlarla dinamik import ediyor. Mevcut sayfaların (ör. js/page_aydinlatma.js, js/page_katmanlar.js) stilini, store/device kullanımını ve css/app.css sınıflarını örnek al; config alanları js/config.js içinde (eksik alan gerekiyorsa config.js'i DEĞİŞTİRME, kendi dosyanda varsayılanla oku ve durum dosyana yaz).
