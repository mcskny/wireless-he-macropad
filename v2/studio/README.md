# Wireless HE Studio — Web Sürümü (Windows / Chrome & Edge)

Bu klasör, macOS uygulaması **Wireless HE Studio**’nun kurulum veya derleme gerektirmeyen, düz HTML + ES modülleri tabanlı web sürümünü içerir.

## Nasıl açılır?

Uygulama ES modülleri (`<script type="module">`) ve Web Serial / Web Bluetooth API kullandığı için doğrudan `file://` ile açılmamalı, yerel bir HTTP sunucusu üzerinden sunulmalıdır.

`v2/studio/` klasörünün içinde bir terminal açıp çalıştırın:

```bash
python3 -m http.server 8000
```

Ardından tarayıcıda şu adresi açın:

```text
http://localhost:8000
```

> Windows’ta Python `py -m http.server 8000` komutuyla da başlatılabilir.

## Tarayıcı gereksinimleri

- **Önerilen tarayıcılar (Windows 10 / 11):** **Google Chrome** veya **Microsoft Edge** (Chromium tabanlı güncel masaüstü sürümleri).
- **Güvenli bağlam zorunluluğu:** Web Serial API ve Web Bluetooth API yalnızca `http://localhost`, `http://127.0.0.1` veya `https://` adreslerinde çalışır. Yerel ağ IP’si üzerinden (`http://192.168.x.x`) HTTP ile açılırsa tarayıcı seri/BLE API’lerini kapatır.
- **Desteklenmeyen tarayıcılar:** Firefox ve Safari Web Serial / Web Bluetooth API’lerini desteklemediği için donanım bağlantısı kurulamaz (arayüzün taslak/demo görünümü yine açılır).

## Windows için özel notlar

1. **USB Seri Bağlantı (S3 / DevKit):**
   - Kenar menüdeki **Seri bağlan** düğmesine tıkladığınızda tarayıcı uygun COM portunu seçmenizi ister.
   - Windows’ta ESP32-S3 USB-CDC veya USB-UART köprüsü (CP210x / CH340) için ilgili sürücünün yüklü olduğundan ve aygıtın Aygıt Yöneticisi’nde bir `COMx` portu olarak göründüğünden emin olun.
   - Aynı COM portunu aynı anda başka bir program (Arduino Serial Monitor, PuTTY, `idf.py monitor`, `server.py` vb.) kullanıyorsa tarayıcı porta erişemez.
2. **Bluetooth (BLE) Bağlantı (C6):**
   - Kenar menüdeki **BLE bağlan** düğmesi Web Bluetooth seçicisini açar.
   - Windows Bluetooth’un açık olduğundan emin olun. Cihaz daha önce Windows’ta HID klavye olarak eşleşmiş olsa bile BLE GATT kontrolü için tarayıcı izni gerekir.
   - Mac uygulamasında olduğu gibi BLE üzerinden canlı sensör grafiği ve **Oyun profili** sayfası desteklenmez; yalnızca ayar/aydınlatma aktarımı içindir.
3. **3B Görünüm:**
   - 3B model (`three@0.160.0` CDN `importmap` üzerinden yüklenir) için ilk açılışta internet erişimi ve WebGL desteği gerekir.

## Donanım yokken kullanım (Taslak / Demo)

- Donanım bağlı değilken üst çubukta **Bağlı değil · Taslak/Demo** ve kenar menüde **CİHAZ BAĞLI DEĞİL** gösterilir.
- Katman, Hall, oyun, aydınlatma ve güç ayarları tarayıcının `localStorage` deposunda yerel taslak olarak saklanır; cihaza otomatik yazılmaz.
- Gerçek cihaz verisi ile demo/taslak verisi arayüzde açıkça ayrılır.

## Yedekleme ve Mac uygulamasıyla uyumluluk

- **Ayarlar… → Yedeği Dışa Aktar…** (`wireless-he-yedek.json`): Mac uygulamasındaki `StudioBackup` (sürüm 1) biçimiyle birebir uyumludur; Mac ve Web sürümleri arasında yedek taşınabilir.
- **Ayarlar… → Yedeği Geri Yükle…**: Boyut, şema ve değer aralığı doğrulaması (`Native.swift` kuralları) yaptıktan sonra onay alarak geri yükler.
- **Ayarlar… → Taslağı JSON olarak dışa aktar…** (`wireless-he-demo.json`): Yalnızca `Config` nesnesini dışa aktarır.
- **Ayarlar… → Yapılandırmayı doğrula**: `Firmware/tools/validate_studio_config.py` kurallarıyla salt-okunur HID atama ön kontrolü yapar.
