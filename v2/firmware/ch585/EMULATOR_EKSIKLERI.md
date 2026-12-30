# CH585M emülatörü — eksikler ve istekler (23.11.2026)

Bağlam: Macropad v2 klavye firmware'i (`v2/firmware/ch585/build/klavye/klavye.elf`) emülatörde 8 testle denendi; testler `crates/ch585-core/tests/macropad_klavye_tests.rs` içinde ve 8/8 geçiyor. Aşağıdakiler test sırasında görülen ya da kod okunarak bulunan eksikler. **[görüldü]** = testte gözlendi, **[kod]** = emülatör kaynağından çıkarıldı, test edilmedi.

## A. Hata gibi davranan (öncelikli)
1. **USB yeniden bağlanma — sanal bilgisayar cihazı tekrar tanımıyor [görüldü].** Firmware VBUS kesilince `usb_hs_hid_deinit()` yapıyor (ctrl=0, pll=0, adres=0), VBUS gelince yeniden `init` ediyor (ctrl=0xB8, pll=0x4, yalnız EP0 açık). Emülatörde `enumerated` bayrağı `true` kalıyor ve bus reset/enum hiç yeniden başlamıyor; cihaz adres 0'da sonsuza dek bekliyor. Testte elle `usbhs.trigger_enumerate()` çağırmak gerekti.
   - İstek: cihaz USBHS'yi kapatınca (ctrl/pll sıfırlanınca ya da pull-up kalkınca) host "çıkarıldı" saysın, `enumerated=false` yapsın; cihaz yeniden açılınca kendiliğinden bus reset + enum yapsın. Ayrıca `host_attached`'i dışarıdan çekip takmak için bir API (`usbhs.detach()` / `usbhs.attach()`) ve CLI bayrağı olsun (ör. `--usb-unplug 200 --usb-plug 400` ms).
2. **CLI'de yalnız sabit giriş var [görüldü].** `--pin` ve `--adc` başlangıçta bir kez uygulanıyor; tuşa basma, kablo çekme gibi zamana bağlı olaylar için Rust testi yazmak gerekiyor.
   - İstek: zamanlı olay listesi, ör. `--at 200ms:adc:1=2800 --at 250ms:adc:1=1650 --at 300ms:pin:PB9=0` ya da bir senaryo dosyası (`--senaryo test.json`).
3. **`--usb` çıktısı paketin yalnız ilk 16 baytını basıyor [görüldü].** 64 B'lik vendor/telemetri paketleri okunamıyor.
   - İstek: `--usb-full` ya da `--hex` ile tam paket; HID raporlarını çözümlü göstermek de faydalı olur (NKRO bit haritası → basılı tuş kodları; vendor metin telemetrisini birleştirip satır olarak basmak).

## B. Kart modeli eksikleri (firmware'in gerçek davranışını görmek için)
4. **Harici dirençler/kart elemanları yok [kod].** Pinler ya dışarıdan sürülüyor ya da yüzer kalıyor. Bizde önemli olanlar: PB7 CHG_EN'de R66 100 k aşağı çekme, PB8 CHG_STAT (BQ25300 STAT, açık-drenaj), PB0 WAKEUP'ta R38 100 k yukarı çekme + KTM çıkışları.
   - İstek: CLI/API ile pin başına pull-up/pull-down tanımı (`--pull PB7:down`), çakışma (iki tarafın aynı anda sürmesi) uyarısı.
5. **Ratiometrik besleme bağımlılığı yok [kod].** VANA (PA14, AIN4) ve tuş ADC'leri birbirinden bağımsız sabit değerler. Gerçekte DRV5055 çıkışı ve VANA bölücüsü VCC_ANALOG'a bağlı; VCC_ANALOG da PB16 (LP5907 EN) ile açılıp kapanıyor. PB16 LOW iken analog girişler 0 V olmalı.
   - İstek: isteğe bağlı "kart profili": `VCC_ANALOG = PB16 ? 3300 : 0`, tuş kanalı = VCC_ANALOG × oran, VANA = VCC_ANALOG/2. Böylece besleme dalgalanması ve analog rayı kapalıyken okuma test edilebilir.
6. **Harici çipler yok [kod].** 74HC165 kaydırma yazmacı (PB3 veri / PB5 latch / PB6 clock — dijital tuşlar), enkoder (PB1/PB2), WS2812/NeoPixel zinciri (PB10, TMR1 PWM+DMA), BQ25300 şarj durumu. Firmware bunları sürse de karşılığında hiçbir şey olmuyor.
   - İstek: basit modeller: 74HC165 (16 bitlik giriş değeri ayarlanabilir), kuadratür enkoder (adım ver), WS2812 kod çözücü (PB10 dalga biçiminden 12 LED'in RGB değerini çıkarıp basan), BQ25300 (VBUS + EN'e göre STAT pinini süren).
7. **Uyku / düşük güç yok [kod].** `WFI` yalnız durma bayrağı; `slp_*` yazmaçları saklanıyor ama Sleep / Power-down / Shutdown modları, GPIO ve RTC ile uyanma, uykuda saatlerin durması ve **akım tahmini** yok. Pil ömrü ve KTM ile uyanma testi için kritik.
   - İstek: en azından uyku moduna girişi ve GPIO/RTC ile uyanmayı modelle; her modda geçen süreyi (ve yaklaşık akımı) `--stats`'a ekle.

## C. Kapsam dışı ama not edilmeli
8. **BLE yalnız API köprüsü [kod].** RF/baseband yok; `HidDev_Report` gibi kütüphane çağrıları yakalanıyor. Bağlanma, eşleşme, bağlantı aralığı, kopma ve yeniden bağlanma senaryoları yok. İstek: sanal "merkez" (bağlan/kop/rapor oku) olayları.
9. **USB askıya alma / uyandırma [kod, doğrulanmadı].** Suspend, resume ve remote wakeup senaryoları test API'sinde görünmüyor. Firmware'de `usb_hs_hid_send_remote_wakeup()` var; test edilebilmesi için host tarafında suspend/resume tetikleyicisi gerekli.
10. **USB FS (USB1, PB10/PB11), I2C, TouchKey yok [kod].** Bizim firmware bunları kullanmıyor (FS bilerek kapalı); şimdilik gerekmiyor.
11. **ADC dönüşümü WCH'nin kazanç formülünü kullanıyor [kod].** Örneğin −6 dB'de `(mV+1050)·1024/1050`: 1650 mV → 2633 sayım. Gürültü, örnekleme süresi ve kanal geçiş yerleşme süresi yok; bu yüzden histerezis ve EMA filtresinin gürültü altındaki davranışı görülemiyor. İstek: kanal başına isteğe bağlı gürültü (`--adc-noise 5mV`).
12. **LSE her zaman "OK" [görüldü: `LSE=OK`].** 32 kHz kristalin çalışmadığı durum (X2 sorunu) test edilemiyor. İstek: `--lse-fail`.

## Doğrulanan, sorunsuz çalışanlar (değiştirmeye gerek yok)
Açılış, saat, DC-DC, IWDG, ADC kalibrasyonu ve taraması, USB HS tanıma ve 4 HID arayüzü, EP1–EP4 IN/OUT, vendor komutları, VBUS ile USB'nin kapanıp açılması (firmware tarafı), 12 tuş ve NKRO, histerezis, `UnknownMMIO=[]`.

---

# 2. tur kontrolü (23.11.2026, düzeltmelerden sonra)

Emülatörün kendi testleri ve bizim testlerimiz dahil **27/27 test geçti**. Yeni özellikler `klavye.elf` ile CLI'den ayrıca denendi.

## Çalışanlar (kapandı)
- **A1 USB yeniden bağlanma:** firmware USB'yi kapatıp açınca host kendiliğinden yeniden tanıyor; çek-tak sonrası basılan tuş geldi. `--usb-unplug` ve `--usb-plug` çalışıyor.
- **A2 zamanlı olaylar:** `--at 200ms:adc:1=2800` biçimi ile `pin`, `rail` ve `usb` olayları çalışıyor.
- **A3 çıktı:** `--usb-full` ve `--usb-decode` çalışıyor (NKRO → "A", "F"; vendor telemetrisi satır satır).
- **B4 dirençler:** `--pull` var; kart profili R66 (PB7 aşağı) ve R38 (PB0 yukarı) çekmelerini ekliyor; çakışma listesi boş.
- **B5 ratiometrik ray:** `rail:3000` ile VANA 2998 mV oldu ve tuş ADC'leri oransal düştü; sahte basış yok. `rail:0` ile VANA 0 oldu, yine sahte basış yok.
- **C11 ADC gürültüsü:** 30 mV gürültüde 2 s boyunca sahte basış yok (POS en fazla 4/255).
- **C12 LSE arızası:** `--lse-fail` ile firmware 1,6 s bekleyip `LSE=FALLBACK_LSI` ile açıldı ve USB tanındı (beklenen davranış).
- **B7 uyku modeli, C8 BLE, C9 suspend/remote wakeup:** emülatörün kendi testleri geçiyor. Bizim firmware henüz uykuya girmediği için (tüm süre "Active", tahmini 4 mA) kendi kodumuzla denenemedi.

## Yeni bulunan hatalar
1. **BQ25300 EN kutbu ters.** `board.rs` `Bq25300::step`: `charging = vbus && chg_en && ...`. Bizim kartta EN **HIGH = şarj KAPALI** (R66 100 k aşağı çekmeyle varsayılan açık). Doğrusu `charging = vbus && !chg_en && ...` olmalı. Şu an VBUS varken ve PB7 yüzer/LOW iken model `Charging=false` gösteriyor ve STAT (PB8) yüksek kalıyor; firmware de `CHG=0` görüyor. (EN kutbu proje notu `board_pins.h`'den alındı; BQ25300 datasheet'iyle ayrıca doğrulanmadı.)
2. **`run_us` 50 milyon komutta sessizce duruyor.** `soc.rs:742` `steps < 50_000_000`: 62,4 MHz'de yaklaşık 0,8 s. `--ms 3000` verince `TimeUs=801364` ile bitiyor ve hiçbir uyarı yok. `--at` olayları arasında 0,8 s'den uzun boşluk varsa olaylar da kayıyor. İstek: sınırı kaldır ya da süreye göre hesapla (ör. `us × sysclk/1e6 × 2`), sınıra çarparsa uyarı bas.
3. **Kart profilinde VBAT varsayılanı gerçekçi değil.** `--board macropad_v2` açıkken AIN13 (PA9) varsayılan 1650 mV kalıyor → firmware VBAT = 5161 mV okuyor (Li-ion en fazla 4,2 V). İstek: kart profilinde pil modeli, ör. varsayılan 3,7 V → PA9 = 3700 × 470 / 1470 ≈ 1183 mV, ve `--at …:bat:3600` olayı.

## Firmware tarafında görülenler (emülatör hatası değil)
- 74HC165, enkoder ve WS2812 modelleri hazır ama dalga 2 firmware'i bunları henüz kullanmıyor (`WS2812 Frames=0`, `74HC165=0xFFFF`). İlgili firmware adımları yazılınca test edilecek.
- Firmware henüz uyku moduna girmiyor (Active %100); pil ömrü testi düşük güç adımı yazılınca yapılabilir.

# 3. tur kontrolü (24.11.2026)
Tüm testler geçti (emülatörün kendi testleri ve bizim 8 testimiz, toplam 28). 2. turdaki 3 hata kapandı:
1. **BQ25300 EN kutbu:** VBUS var ve PB7 yüzer (R66 aşağı çekme) iken `Charging=true`, firmware `CHG=1`; PB7 HIGH iken `Charging=false`, `CHG=0`; VBUS yokken `CHG=0`. ✔
2. **Süre sınırı:** `--ms 3000` → `TimeUs=3000000`. ✔
3. **VBAT:** kart profilinde varsayılan 3700 mV (AIN13 = 1183 mV), firmware 3697 mV okuyor; `--bat` ve `--at 300ms:bat:3500` çalışıyor (firmware 3500 mV okudu). ✔
Açık emülatör hatası kalmadı. Kalanlar firmware tarafında: 74HC165, enkoder, WS2812 ve uyku adımları yazılınca test edilecek.

# 4. tur — performans (24.11.2026)
**Sorun:** emülasyon gerçek zamanın yalnız ~0,09 katı (62,4 MHz çekirdekte saniyede ~6 milyon komut). Etkileşimli kullanım ve uzun senaryolar için çok yavaş.
**Ölçüm** (macOS `sample`, 4 s, release derleme, tipik bir GPIO/ADC/USB kullanan firmware; dış kod payı ihmal edilebilir). Fonksiyon başına örnek sayısı, toplam ≈ 3000:
| Fonksiyon | Örnek | Pay |
|---|---|---|
| `Gpio::effective_pb_pin` | 1353 | ~%45–55 |
| `Gpio::check_port_contention` | 392 | ~%13 |
| `Gpio::evaluate_interrupts` | 314 | ~%10 |
| `SysBus::step_peripherals` | 216 | |
| `Uart::step` | 122 | |
| `UsbHs::step` | 106 | |
| `Timer::step` | 97 | |
| `Pfic::pick_pending_irq` | 97 | |
| `Spi::step` | 77 | |
| `accumulate_power_ns` | 74 | |
| CPU çözme + yürütme (`decode_16/32`, `exec_insn`, `Cpu::step`) | ~250 | ~%8 |

**İstek:**
- Pin durumu (etkin seviye, çakışma, kesme girişleri) **yalnız değiştiğinde** yeniden hesaplansın: GPIO/PIN_CONFIG yazmacı yazıldığında, dış sürme veya çekme değiştiğinde ya da çevre birimi çıkışı değiştiğinde. Her komutta 24 + 16 pinlik tarama yapılmasın; önbelleğe alınmış maske kullanılsın.
- Çevre birimleri her komutta değil, **toplu adımla** ilerlesin: bir sonraki olay zamanına kadar sayaç atlama ya da N döngüde bir `step`. Kesme gecikmesi doğruluğu ayarla korunsun (ör. `--exact`).
- Hedef: aynı firmware ile ≥ 1× gerçek zaman. Hız `--stats` çıktısında görünsün (zaten var).
- Dış kod için `effective_pb_pin()` hızlı kalsın, ya da tek pin okuyan ucuz bir API olsun (`pin_level(port, idx)`).

## 5. tur — dış kart modeliyle gerçek zaman (25.11.2026, kapandı)

Canlı macropad simülatöründe `Kart::calis_us()` her komutta `Ch585Machine::step()` çağırıyor. Çekirdekteki blok yürütmenin kazancı bu yola ulaşmıyor.

Rev 2.1 klavye ELF’iyle release derlemede her koşu aynı 120 ms kart açılışından başlatıldı. Sonraki 200 ms için üç yol dönüşümlü sırayla üçer kez ölçüldü. Hız, emüle sürenin geçen gerçek süreye oranıdır.

| Yürütme yolu | Ortanca hız |
|---|---:|
| Canlı kart döngüsü (`step()` + kart kontrolleri) | 0,322× |
| Yalnız `step()` | 0,340× |
| Çekirdeğin blok yolu (`run_us()`) | 4,440× |

Son iki koşuda ölçüm aralığı boyunca dış kart güncellemeleri kapalıydı. 4,440× çekirdeğin bu koşuldaki hızıdır. Kart bağlıyken aynı davranış ve hız henüz doğrulanmadı.

**Çekirdek geliştiricisinden istek.** Dış kart modeli blok yürütmeyi kullanabilsin. İzlenen pinin çıkış seviyesi veya yönü değiştiğinde (çevre biriminin ürettiği kenarlar dahil) modele emüle zaman damgasıyla bildirim verilsin. Firmware dış girişe bağlı bir değeri okumadan önce kart modeli girişleri güncelleyebilsin. Model ayrıca enkoder geçişi veya RGB latch süresinin dolması gibi bir sonraki olay zamanını belirtebilsin. Aynı blok içindeki kısa darbelerin her iki kenarı sırasıyla korunmalı.

**Kabul testi.** Aynı ELF ve zaman damgalı basış, bırakış ve uyandırma dizisini mevcut tek-adım yolunda ve yeni yolda çalıştır. HID raporlarını, 74HC165’ten okunan bitleri, RGB kenar zamanlarını ve uyanma sırasını karşılaştır. Çıktılar eşleşirken dış kart modeli açık ve gerçek zaman sınırlayıcısı kapalı olarak aktif tarama senaryosunda ortanca hız ≥ 1× olmalı.

**25.11 kabul sonucu.** Canlı kart modeli iki revizyonda da `run_us_with()` kullanıyor. Aynı ELF ve giriş dizisiyle komut-adımlı referansa göre HID raporları, 74HC165 bitleri, RGB kenar zamanları ve PB0 geçiş sırası eşleşti. 120 ms açılıştan sonra kart modeli açık ve sınırlayıcı kapalı üç adet 200 ms aktif tarama ölçümünün ortancası Rev 2.1 için 3,983×, Rev 2.2 için 3,863×. Gerçek zaman sınırlayıcısı açık yerel HTTP sunucusunda yaklaşık 1× doğrulandı.

Tekrarlamak için `sim/` içinde işlevsel testleri ve hız kabulünü sırayla çalıştır:

```sh
cargo test --release --offline -- --test-threads=1
cargo test --release --offline --test hizli_yol -- --ignored --nocapture --test-threads=1
```

## 6. tur — Rev 2.1 blok yürütmede ikinci RGB karesinin zamanlaması (25.11.2026, kapandı)

Yeni klavye ELF’iyle 5. turun mutlak kenar zamanı kabul testi Rev 2.1’de tekrar açıldı. USB üzerinden Studio komutu gönderilmeden de görülüyor. Test 120 ms açılıştan sonra bir tuşa 20 ms basıyor, bırakıp 20 ms ilerliyor, ardından katman düğmesine basıp 40 ms ilerliyor.

| Kart ve yürütme | İlk RGB karesi (576 kenar) | İkinci karenin ilk yükselen kenarı |
|---|---|---:|
| Rev 2.1, komut-adımlı referans | Eşleşiyor | 181.204.005 ns |
| Rev 2.1, dış kart modeliyle blok yürütme (varsayılan 256 çevrim) | Eşleşiyor | 181.218.892 ns |
| Rev 2.1, aynı dış kart modeliyle blok bütçesi 1 çevrim | Eşleşiyor | 181.204.005 ns |

Rev 2.1’de ilk fark sıfır tabanlı 576. kenarda. İkinci karenin 576 kenarının tamamı 14.887 veya 14.888 ns geç geliyor. Her iki revizyonda çözülen renkler, HID paketleri, 74HC165 veri bitleri ve PB0 geçiş sırası aynı. Rev 2.2’de varsayılan blok bütçesiyle de 1.152 kenarın zaman damgası birebir eşleşiyor. Aynı ELF ve aynı dış kart geri çağrılarıyla yalnızca `periph_batch_cycles` değerini 256’dan 1’e düşürmek Rev 2.1 farkını da kaldırıyor.

**Çekirdek geliştiricisinden istek.** Rev 2.1 ELF’iyle blok bütçesine bağlı zamanlama farkının ilk nedenini belirleyin. Özellikle ikinci RGB aktarımından önce zamanlayıcı, kesme ve çevre birimi erişimlerinin tek-adım yoluyla hangi noktada ayrıldığını izleyin. Normal blok bütçesinde iki revizyondaki 1.152 PB10 kenarının tamamı tek-adım referansıyla aynı zamanda oluşmalı. Tekrarlamak için `sim/` içinde `cargo test --release --offline --test hizli_yol iki_revizyonda_hid_sr_rgb_ve_uyanma_izleri -- --nocapture` çalıştırın.

## 7. tur — Rev 2.1, USB bağlıyken sürekli gerçek zaman (25.11.2026, kapandı)

Tekrar üretim: `v2/firmware/ch585/sim/` içinde `cargo run --offline --release --example hiz`. USB bağlı ve tuşlar serbest. Sunucudaki gibi 2 ms dilimlerle 500 ms kart zamanı ölçülür. HTTP, tarayıcı ve hız sınırlayıcısı devre dışıdır.

| Ölçüm başlangıcı | Kart modeliyle hız | Kart zamanının Idle payı | Uyku hızlı yolunda atlanan süre |
|---|---:|---:|---:|
| Açılıştan 120 ms sonra | 3,933× | %0,0 | 0 µs |
| Açılıştan 3 s sonra | 0,362× | %92,2 | 0 µs |

Aynı geç başlangıçtan dış kart geri çağrıları kaldırılınca Idle payı %3,9’a düşüyor ve hız 3,145× oluyor. Firmware farklı bir yürütme yoluna girdiği için bu sayı kart modelinin maliyetini izole etmiyor.

**İstek.** USB HS etkin ve host bağlıyken `try_fast_forward_inner` WFI durumunda da doğrudan geri dönüyor. Idle sırasında tüm çevrimleri çalıştırmak yerine bir sonraki gözlenebilir olaya kadar ilerleyen bir yol sağlayın. USB mikroçerçevesi, transfer, IRQ, ADC tamamlanması, zamanlayıcı ve dış kart olaylarından en yakınını gözetin. USB ve ADC gibi eşzamanlı engelleri ayrı sayaçlarla ölçmek hangi durumun ne kadar süre tuttuğunu gösterecektir.

**Kabul.** Rev 2.1 ELF’i, dış kart modeli ve USB bağlıyken 3 s ısınma sonrası sınırlayıcısız hız ≥1× olsun. Ardından canlı sunucuda 60 saniye boyunca yaklaşık birer saniyelik pencereleri izleyin. USB HID basma/bırakma, EP4 katman/RGB, ADC taraması ve uyandırma davranışı referansla denetlensin.

**6. ve 7. tur kabul sonucu (25.11).** Güncel yerel çekirdekle Rev 2.1 ve 2.2 HID, SR, RGB kenar zamanları ve uyanma izleri referansla eşleşti. Rev 2.1 USB bağlı, 3 s ısınma sonrasında sınırlayıcısız 29,816× ölçüldü (önce 0,362×). 500 ms içindeki 460.986 µs bekleme hızlı yolla yürütüldü. Aktif tarama ortancası 3,880×. Rev 2.1 canlı sunucuda 60 ardışık ölçüm 0.9962–1.0038×, 0,98× altı sıfır. 23 işlevsel test ve ayrı hız kabulü geçti.

## 8. tur — WCH FreeRTOS V11.3.0 örneği (kapandı)

Kaynak: https://github.com/openwch/ch585/tree/bd4cc37d2089bad2ca132a433755ecb0b0d1438e/EVT/EXAM/FreeRTOS . Yayımlanmış `obj/FreeRTOS.hex` adres sıfırdan başlıyor. WCH binutils ile aşağıdaki gibi paketlenip çalıştırıldı.

```sh
riscv-wch-elf-objcopy -I ihex -O binary FreeRTOS.hex rtos.bin
riscv-wch-elf-ld -m elf32lriscv -b binary -Tdata=0 -e 0 -o rtos.elf rtos.bin
ch585-cli rtos.elf --ms 1250 --pin PA12:1 --at 700ms:pin:PA12=0 --stats
ch585-cli rtos.elf --exact --ms 50 --stats
```

Normal yürütmede 1,25 s içinde UART0 üzerinde 974 tam FreeRTOS açılış satırı var, beklenen task1/task2 mesajları yok. Exact yürütmede de 50 ms içinde 37 açılış satırı geldi. UnknownMMIO boş. İstek: ilk açılış tekrarına giden kontrol akışını ve görev başlatmayı inceleyin, üretici örneğini fiziksel kart veya bağımsız bir referansla karşılaştırın. Kök neden henüz belirlenmedi.

**25.11 kabul tekrarı.** Aynı ELF ve güncel yerel çekirdek ile 1,25 s boyunca hem normal hem de tek çevrim modunda UART0 çıktısı birebir eşleşti: bir açılış, task1 için beş, task2 için üç mesaj. PA12 700 ms’de düşürüldüğünde task3 semaforu bir kez aldı. PA12 yüksek tutulan kontrol koşusunda task3 mesajı görülmedi.

## 9. tur — birleşik BLE / 2,4 GHz klavye ve USB dongle ile gerçek zaman (27.11.2026, açık)

**Yeniden üretim.** Yerel native release sunucusu, Rev 2.1; bu ölçüm tarayıcıdaki WASM sürümünü kapsamıyor. `cd v2/firmware/ch585/sim && cargo run --release --example kablosuz_hiz`: canlı döngüdeki birleşik klavye ELF'i ve USB takılı RF dongle ELF'i, klavyede VBUS açık, kablosuz bağlantı kurulmamış. Sınırlayıcı ve HTTP olmadan 50 µs adımlarla iki ardışık 2 s pencere. Aynı makinedeki iki çalıştırmada ölçülen duvar süreleri:

| Pencere | Hız | Klavye | Dongle | RF ortamı + callback + swap |
|---|---:|---:|---:|---:|
| İlk 2 sim saniyesi | 0,535–0,641× | 1,609–1,956 s | 1,455–1,712 s | 0,051–0,065 s |
| Sonraki 2 sim saniyesi | 1,175–1,294× | 0,157–0,175 s | 1,340–1,463 s | 0,044–0,059 s |

**Tanı.** Açılışta iki çip birlikte bütçeyi aşıyor. Isındıktan sonra dongle tek başına yürütme süresinin %86–87'sini alıyor. RF paket aktarımına veya BLE yığınına tek başına bu maliyet yazılamaz. Entegrasyon BLE dahil her modda dongle'ı saniyede 20.000 defa ilerletiyor. Dongle firmware ana döngüsü USB ve RF durumunu sürekli yokluyor; bu döngüde WFI yok. Bunun içindeki en pahalı çekirdek fonksiyonu henüz ölçülmedi. Canlı 8779'da her iki bağlantı da kapalıyken dahi 1 s örneklerinde 0,404× görüldü; grafikte 1× üzeri değer, hız sınırlayıcının gecikmeyi telafi etmesinden de kaynaklanabilir. Sınırlayıcısız sıcak ortalama 1× üzerinde olsa da her saniyede gerçek zaman garantisi vermiyor.

**Emülatör geliştiricisine istek.** Önce dongle ELF'inde 50 µs çağrı başına yürütülen talimatları, CPU blok yürütme ve çevrebirim güncelleme maliyetlerini profilleyin. Sonuca göre aktif dongle yürütmesini hızlandırın. RF ortamının bir sonraki teslim/zaman aşımına kadar güvenli ilerleme için zaman bilgisi vermesini değerlendirin. Kart entegrasyonunda etkisiz dongle'ı sürekli yürütme tercihi ayrı iş; kopuk görünmesine dayanarak dongle saatini durdurmak USB ve eşleşme davranışını bozabilir.

**Kabul önerisi.** Aynı release ikilisiyle 3 s ısınma sonrası USB, BLE bağlı ve RF eşleşmiş durumlarını ayrı ayrı 60 s ölçün; her senaryoda en düşük, p5, medyan ve 0,98× altı bir saniyelik pencere sayısını raporlayın. Hedef: aynı makinede 0,98× altı pencere kalmaması. Başlatma ve tekrar bağlanma maliyetini ayrıca raporlayın. BLE bildirimleri, RF paket sırası, dongle USB HID bas/bırak ve yeniden eşleşme mevcut referansla aynı kalmalı.

**Gerçek bağlantılı kontrol.** `sim/tests/kablosuz.rs` testlerinin geçici süre ölçümlü kopyasında eşleşmeden sonra sınırlayıcısız 1 sim saniyesi: tek klavyeli BLE (`klavye_ble`) 1,032 duvar s = **0,969×**; iki çipli RF (`klavye_rf` + `dongle_rf`) 1,847 duvar s = **0,541×**. BLE bond ve her iki RF ucunun bağlı durumu ölçüm öncesi/sonrası doğrulandı, iki uçtan uca test geçti. Her biri tek örnek ve ayrı ELF ile ölçüldü; birleşik canlı ELF testinde bağlantı doğrulanamadı. Bağlı RF ölçümünde uç başına zaman ayrıca ayrıştırılmadı.

## 28.12.2026 — BLE bağlantı sırası (macropad zorlama testi)
- `central_connect()` yalnız `advertising_enabled` bayrağına bakıyor. Firmware'in `GAPROLE_ADVERTISING` geri çağrısı henüz işlenmeden bağlanılırsa `GAPROLE_CONNECTED` önce, `GAPROLE_ADVERTISING` 1–11 ms sonra geliyor; firmware durumu "bağlı"dan "reklam"a dönüyor ve HID raporu gitmiyor. Gerçek yığında bağlantı reklamdan önce gelemez.
- İstek: `ADVERT_ENABLED=true` sonrası `GAPROLE_ADVERTISING` işlenene ve en az bir reklam aralığı geçene kadar `ble_scan()`/`ble_connect()` başarısız olsun.
- Geçici çözüm: `sim/tests/zorlama.rs` sanal telefonu 40 ms bekletiyor. Canlı simülatörde aynı belirti görülürse neden budur.
