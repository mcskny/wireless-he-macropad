# XIAO ESP32-S3 ile CH585M funprog

Bu proje cnlohr'un funprog uygulamasının XIAO ESP32-S3 için uyarlamasıdır. Firmware ve USB iletişimi gerçek kart ve CH585M üzerinde **doğrulanmadı**. Önce ölçüm ve yedekleme yapın; hedefin flash içeriği yazma sırasında silinebilir.

## Bağlantılar

Hedef kendi 3,3 V beslemesini kullanır. XIAO'nun 3V3 çıkışını hedefe bağlamayın. İki kartın GND hattı ortak olmalıdır. Sinyal seviyelerinin 3,3 V ile uyumlu olduğunu ve aşağıdaki kart pin eşleşmelerini kendi donanımınızda doğrulayın; verilen J4/TP eşleşmeleri görevdeki bilgilerdir, bağımsız olarak **doğrulanmadı**.

| Sinyal | XIAO ESP32-S3 | Klavye J4 | Dongle |
|---|---|---|---|
| GND | GND | 2 | TP2 |
| TIO | D0 / GPIO1 | 3 | TP3 |
| TCK | D1 / GPIO2 | 4 | TP4 |
| 3V3 | bağlamayın | 1 | — |
| RST | bağlamayın | 5 | — |

İç pull-up etkindir; ayrı pull-up kontrol veya hedef VDD anahtarlama pini kullanılmaz. Kabloları kısa tutun. Gerekirse uygun harici pull-up değerini donanıma göre belirleyin; yeterliliği **doğrulanmadı**.

## XIAO'ya yükleme

Kart henüz programlanmadı. Kart sahibi USB veri kablosuyla bağlayıp BOOT tuşunu basılı tutarken RESET'e basıp bırakmalı, ardından BOOT'u bırakmalıdır; gerekirse BOOT basılıyken USB'yi takabilir. Seri port adını kontrol edip proje kökünden çalıştırın:

```sh
. "$IDF_PATH/export.sh"   # ESP-IDF v6.1 kurulumunuzun export.sh betiği
cd xiao_s3_programmer
IDF_COMPONENT_MANAGER=0 idf.py -p /dev/cu.usbmodemPORT flash
```

`PORT` yerine gerçek portu yazın. Komut bootloader, bölüm tablosu ve uygulamayı yükler. İşlem sonrasında RESET veya USB'nin çıkarılıp takılması gerekebilir. BOOT ve USB enumerasyonu bu kartta **doğrulanmadı**.

## CH585M kullanımı

Proje kökünden, hedef kendi beslemesiyle açıkken:

```sh
./bin/minichlink -C funprog -i
./bin/minichlink -C funprog -w dosya.bin flash -b
```

`-C funprog` programlayıcıyı seçer; `-i` algılanan çipi gösterir; `-w` görüntüyü yazar ve `-b` hedefi yeniden başlatır. Kaynaktaki CH585 tanımı CH5xx protokolünü ve `flash` için 0x00000000 başlangıcını kullanır; ayrı bir CH585 seçme bayrağı bulunmadı, çip otomatik algılanır. Doğru CH585M algılama ve yazma gerçek cihazda **doğrulanmadı**. `-3`, `-5`, `-t`, `-f` hedefin beslemesini bu donanımda kontrol etmez. Koruma kaldırma (`-p`) veya toplu silme (`-E`) veri kaybına yol açabilir; gerekli olduğundan emin olmadan kullanmayın.

## Derleme ve sınırlamalar

ESP-IDF 6.1 ile proje dizininde `IDF_COMPONENT_MANAGER=0 idf.py build` kullanın. Bileşen yöneticisi, bu ortamda macOS süreç listesi erişim kısıtı nedeniyle kapatılmıştır; projedeki yerel TinyUSB bileşenleri kullanılır. macOS arm64 `bin/minichlink` Homebrew libusb'ya (`/opt/homebrew/opt/libusb/lib/libusb-1.0.0.dylib`) dinamik bağlıdır.

CH5xx desteği yeni ve deneysel kabul edilmelidir. 240 MHz CPU, S2 döngüsünü yaklaşık karşılayan ccount gecikmesi ve S3 GPIO işlemleri derlenmiştir; darbe genişliklerinin S2 ile eşdeğerliği ve CH585M ile uyumu **doğrulanmadı**. Osiloskop veya mantık analizörüyle TIO/TCK zamanlamasını ölçün. USB HID VID/PID, seri numarası ve rapor tanımları kaynak düzeyinde eşleştirildi; USB haberleşmesi **doğrulanmadı**.
