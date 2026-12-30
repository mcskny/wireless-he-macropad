# Hall çekirdeği

C99, platformdan bağımsızdır. Çalışma kodunda float/double yoktur. `make test` host üzerinde `cc` ile testleri ve `ref/hid_engine.c` referansını derler. `make clean` test programını siler.

## API

`hall_core_load_layer(&state, profile, layer)` 0–3 katmanını doğrular ve durumu sıfırlar; hatada eski durum korunur. `hall_core_validate_profile` dört katmanı doğrular. Profil arabelleği en az `HALL_PROFILE_SIZE` bayt olmalıdır. İlk yüklemeden önce state içeriğinin sıfırlanması gerekmez.

`hall_core_update(&state, adc, now_us)` 12 ADC değerini işler. Çağrı döngüsüzdür; her kanal için sınırlı sayıda işlem yapar. `now_us` saklanır ve `uint32_t` olarak taşabilir. Zaman aşımı veya host bağlantı kontrolü uygulanmaz; sistem bunları dışarıda ele almalıdır. API null adres kabul etmez. Katman değiştirmek yeniden yükleme yapar, önceki aktivasyon ve SOCD geçmişi silinir.

`hall_core_report` klavye modifier baytı, 0x04–0x65 HID usage bitleri (13 bayt), ilk consumer usage ve dört joystick ekseni üretir. `hall_report_add_usage` rapora harici katman veya encoder düğmesi ekler. Birden fazla consumer varsa kanal ve aşama sırasına göre ilki seçilir. Aynı eksene birden fazla tuş atanırsa en büyük değer kullanılır. SOCD her katmanda tek bir eşleşmiş çift için son basılana öncelik verir; eşzamanlı basışta ikisi de bastırılır. SOCD iki aşamayı da bastırır. Joystick kanalı klavye çıktısı üretmez.

## Profil biçimi

Dört katman, her birinde 12 kanal, her kayıtta 16 bayt; alanlar ve sıralama `ref/hid_profile.c` ile aynıdır: 0–1 bırakılmış ADC, 2–3 basılmış ADC (little endian), 4 usage, 5 modifier, 6 aktivasyon yüzdesi, 7 histerezis, 8–10 ikinci usage/modifier/eşik; 11 bayrağı: bit 7 SOCD, alt dört bit eş kanal, bit 6 Rapid Trigger, bit 5 ayrılmış; 12–15 Rapid Trigger basma/bırakma/min/maks yüzdeleri. Boş kayıt tamamen sıfırdır. ADC aralığı 0–4095, kalibrasyon farkı en az 30 olmalıdır.

**Geriye uyumlu uzantı:** bayt 11 bit 4 joystick modudur. Bit sıfırsa eski biçim değişmez. Bit birse usage 0x04–0x07 sırasıyla 0–3 eksenini seçer, ikinci aşama alanları sıfır olmalıdır. Eski profil okuyucular bu yeni modu reddeder; eski profiller yeni okuyucuda aynı yorumlanır. Rapid Trigger ve SOCD bayrakları teknik olarak eksen kaydında da kabul edilir, fakat eksen değeri onlardan bağımsızdır.

## Ölçekler ve sınırlar

Konum 0–65535 arası tamsayıdır; uçlarda doyurulur, ters kalibrasyon desteklenir. Başlangıçta hesaplanan Q16 çarpan ile tarama sırasında 64 bit çarpma ve kaydırma yapılır; taramada bölme yoktur. Yüzde eşikleri yükleme sırasında Q16 konuma çevrilir. Eksen `position * 255 / 65536` ölçeğine en yakın tamsayıdır. RT minimum ve maksimum sınırları dahildir; ara bölgede hareket farkı kesin olarak eşiği aşmalıdır.

## Testler ve bilinen farklar

Host testi aktivasyon, histerezis, 12 tuş NKRO, modifier, consumer, ikinci aşama, joystick, SOCD ve Rapid Trigger örneklerini çalıştırır. Aynı 20.000 sözde rastgele tarama float motora da verilir; çıktı bitleri karşılaştırılır. Bu dizide bir Rapid Trigger durumu farklıdır: 8088. taramada kanal 0 konumu 7692 iken, eşik yakınında Q16 yuvarlama yüzünden karar farklılaşır. Test bu tekniği gözlemleyip durumları yeniden eşleyerek devam eder; farkın ±1 LSB içinde olduğunu otomatik doğrulamaz. Dolayısıyla tüm girişler için birebir eşdeğerlik henüz sağlanmış veya kanıtlanmış değildir. Float motorun host-ready/zaman aşımı, 6KRO kodlaması ve tüm referans test senaryoları bu kütüphaneye taşınmamıştır. Test sonucu: `core scenarios and 20000 float comparison scans: ok; rapid discrepancies: 1 (resynchronized)`.

## Yaklaşık işlem maliyeti

Bunlar ölçüm değil, kaynak düzeyinde kaba tahmindir; işlem bir CPU çevrimi değildir. Dallanma, derleyici, bellek beklemeleri ve RV32 üzerinde 64 bit çarpma yardımcı rutini etkileri nedeniyle süre garanti edilemez. 78 MHz için aşağıdaki süreler, yalnızca varsayımsal olarak işlem başına 1 çevrim ve 64 bit çarpma başına 20 çevrim alınarak hesaplanmıştır. 16 kHz bütçesi 62,5 µs'dir; gerçek kartta sayaç/GPIO ile en kötü durum mutlaka ölçülmelidir.

| Fonksiyon | Kaba maliyet | 78 MHz yaklaşık |
|---|---:|---:|
| `hall_core_update` / `update_key`, 12 etkin kanal, iki aşama ve RT | 12 × (45 işlem + 20 çevrim çarpma) + 25 | 10,3 µs |
| `hall_core_report`, 12 kanal ve iki aşama | 350–600 işlem | 4,5–7,7 µs |
| `hall_report_add_usage`, bir kullanım | 8–20 işlem | 0,10–0,26 µs |
| `hall_core_load_layer` | 500–1200 işlem ve 12 tamsayı bölmesi | 6,4–15,4 µs + bölmeler |
| `hall_core_validate_profile` | dört yükleme | 25,6–61,6 µs + bölmeler |

Yardımcı `valid_usage`, `get16`, `pct` sırasıyla yaklaşık 5–12, 3 ve 3 işlem kullanır; `pct` yalnızca yüklemede sabit 100'e böler. Bu tahminlere fonksiyon çağrısı ve kütüphane implementasyonu maliyetleri güvenilir biçimde dahil değildir.
