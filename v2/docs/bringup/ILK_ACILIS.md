# Kablosuz Hall-Effect Macropad v2 — İlk Açılış (Bring-Up) Kılavuzu

Bu kılavuz, **WCH CH585M** tabanlı **Macropad v2 (klavye + USB dongle)** kartları dizgiden geldiğinde ilk enerji verme, ölçüm, şarj/pil koruması doğrulama, ilk programlama ve çevre birimi testlerini **donanıma zarar vermeden** adım adım yürütmek için hazırlanmıştır.

> [!CAUTION]
> **İlk Güç Vermeden Önce Mutlaka Bilinmesi Gereken 8 Karar ve Kısıt**
> 1. **WCH-LinkE yok; birincil programlayıcı XIAO ESP32-S3:** [v2/firmware/programlayici_s3](../../firmware/programlayici_s3/README_TR.md) altındaki `xiao_s3_programmer` + `minichlink` (`-C funprog`) kullanılır. XIAO ile hedef kart arasında **yalnızca TIO (`D0/GPIO1`), TCK (`D1/GPIO2`) ve `GND`** bağlanır; **XIAO'nun 3V3 çıkışı bağlanmaz** (hedef kendi beslemesiyle çalışır).
> 2. **Type-C portundan ROM USB ISP YOKTUR:** CH585 dahili ROM USB ISP yalnızca **USB FS (`PB10 UD-`, `PB11 UD+`)** portunda çalışır. Hem klavye (`J2`) hem dongle (`J10`) USB-C portları **USB HS (`PB12 U2D-`, `PB13 U2D+`)** hatlarına bağlıdır. İlk yükleme Type-C üzerinden `wchisp -u` ile **yapılamaz**.
> 3. **Harici reset (`CFG_RESET_EN`) varsayılan KAPALI — AÇMAYIN:** CH585M datasheet Tablo 2-3 notuna göre 1/2-telli debug arayüzü yalnızca `CFG_DEBUG_EN=1, CFG_RESET_EN=0, CFG_ROM_READ=1` iken etkindir. Bring-up sırasında `CFG_RESET_EN`'i açarsanız (`minichlink -d` veya `UserOptionByteConfig` ile) **2-telli SWD debug kapanır**. Bu yüzden `SW3` ve `J4.5`/`TP5` donanımsal reset olarak ilk başta çalışmaz; reset için güç döngüsü veya debug komutu kullanın.
> 4. **`J4` kartın ALT yüzünden (`B.Cu`) takılacak:** Üst yüzde (`F.Cu`) switch plate ile mekanik çakışma olduğundan 1×5 `2,54 mm` pin header alt yüzden lehimlenmelidir.
> 5. **İki kart varyantı:** **1. kartta dijital Hall sensörleri (`U2–U13`) YOK** (`DIG_KEY_0..11` hatları `R7–R18` 47 kΩ ile `3.3v`'ye çekili olduğundan boşta HIGH kalır); **2. kartta `U2–U13` VAR**.
> 6. **`U26` ve `C56` ilk yüklemeye kadar takılmayabilir (UART1 ISP yedeği):** XIAO + `minichlink` ile sorun yaşanırsa yedek olarak `PA8 (RXD1)` = `U26` pad 2 ve `PA9 (TXD1)` = `C56` pad 1 / `R48` pad 1 üzerinden `BOOT (PB22)` = `SW1` basılıyken `wchisp -s` kullanılabilir. `U26` ve `C56` sonradan lehimlenir.
> 7. **Şarj akımı ~0,75 A, pil sıcaklığı izlenmiyor:** `R29 = 53,6 kΩ` ile şarj ~0,75 A ayarlıdır; `TH1` **DNP** olduğundan (`R31/R32 = 10 kΩ` ile `BQ_TS` sabit) **otomatik pil sıcaklık koruması yoktur**. Şarj testinde hücre ve kart sıcaklığı elle/termometreyle izlenmelidir.
> 8. **Pilsiz USB'de `5V` boost / NeoPixel testi YAPILMAZ:** `U33` (`TPS61023`) ve `L3` doğrudan `batt+` hattındadır; `Q5`/`D13` güç seçimi yalnızca `LDO_IN` yolunu besler. RGB (`5V`) testi yalnızca pil bağlıyken yapılır.

---

## 0. Gerekli Aletler ve Ön Hazırlık

| Araç / Malzeme | Kullanım Amacı | Not |
|---|---|---|
| Akım sınırlı DC laboratuvar güç kaynağı (`0–5 V`, `0,05–2 A` sınır) **veya** USB akım/gerilim ölçer + akım sınırlı port | Kademeli güç verme ve şarj akımı izleme | İlk enerjide akım sınırı **100 mA** olmalı |
| İnce uçlu (needle-probe) multimetre | Direnç (Ω), diyot modu ve DC gerilim ölçümü | `0,35 mm` QFN pinlerine değil, pasif pedlere değin |
| Büyüteç veya stereo mikroskop (en az 10×–20×) | QFN-48, WQFN-16 ve SOT-563 köprü/kayma kontrolü | Özellikle `U1`, `U40`, `Z1`, `U33` |
| **Seeed XIAO ESP32-S3** + 3 adet kısa dişi-dişi / jumper kablo (`≤ 10–15 cm`) | Birincil 2-telli RVSWD programlayıcı (`funprog`) | `v2/firmware/programlayici_s3/xiao_s3_programmer` yüklü olmalı |
| Mac/PC üzerinde `minichlink` | CH585M'ye yazılım yükleme | `cnlohr/ch32fun` içinden derlenen `minichlink` ikilisi |
| **3,3 V TTL** USB–UART adaptörü (yalnızca yedek gerekirse) | UART1 ISP kurtarma (`wchisp -s`) | **5 V UART kesinlikle bağlanmaz!** |
| Temassız IR termometre veya termokupl | Şarj sırasında pil, `Z1`, `L2`, `U36` sıcaklık takibi | `TH1` DNP olduğu için zorunlu |
| Koruma devreli veya bilinen sağlam 1S Li-ion hücre (`~3,7–3,9 V` yarı dolu) | Şarj ve `5V` boost testi | İlk şarj testi tam dolu veya aşırı boş pille yapılmaz |
| Osiloskop / lojik analizör *(isteğe bağlı, önerilen)* | `VSW` anahtarlama, `X1`/`X2` kristal, TIO/TCK zamanlaması, NeoPixel PWM | XIAO S3 bit-bang zamanlamasını doğrulamak için faydalı |
| İzopropil alkol (IPA), fırça, kapton bant, ince uçlu havya + lehim | Flux temizliği, `J4`/`J1` montajı, `U26`/`C56` sonradan lehimleme | Panel ayrımı sonrası kenar çapak temizliği |

**Panelden ayırma:** Üretim panelinde klavye (`65 × 100 mm`) ile 3 adet dongle (`18 × 30 mm`; yalnızca ilk dongle dizili, diğer ikisi boş) `mouse-bite` köprülerle bağlıdır ([OKU_BENI_dizgi_notlari.txt](../../hardware/production/dizgici/OKU_BENI_dizgi_notlari.txt)). Ayırma sırasında kartı bükmeyin (seramik kondansatör çatlamasını önlemek için yan keski ile köprüleri kesip kenarı düzleyin).

---

## 1. Adım — Görsel ve Lehim Kontrolü (Enerji Vermeden Önce)

Kartlara güç vermeden önce tüm kritik kılıfları mikroskop/büyüteç altında kontrol edin.

### 1.1 Kritik SMD Kılıflar

| Ref | Parça / Kılıf | Yüz | Pin-1 Konumu (PCB Üstten/Alttan Bakış) | Kontrol Edilecekler |
|---|---|---|---|---|
| **U1** | `CH585M` (QFN-48, `5×5 mm`, **0,35 mm aralık**) | Üst (`F.Cu`) | Sol-üst köşede **pin 1** (`+1V3`, `X=115,14 Y=74,41`); `10/14/10/14` pin düzeni | Kenarlarda lehim köprüsü (özellikle `1:+1V3`–`2:VSW`–`3:3.3v` ve `33:VINTA`–`34:ANT`–`35:+1V3`), yatay kayma, solder ball |
| **U40** | `CH585M` (Dongle, QFN-48, **0,35 mm aralık**) | Üst (`F.Cu`) | `-90°` döndürülmüş: **pin 1** sağ-üst tarafta (`X=59,17 Y=121,50`) | Aynı şekilde bitişik pin köprüleri ve `X10`/`L10` yakınında solder ball |
| **Z1** | `BQ25300RTER` (WQFN-16, `3×3 mm`, `0,5 mm`) | Üst (`F.Cu`) | Sol-üst köşede **pin 1** (`VBUS`, `X=104,57 Y=79,55`) | `1:VBUS`, `13/14:SW`, `10:batt+` ile `6/11/12/17:GND` arasında köprü olmaması; EPAD düzgün oturmuş mu |
| **U33** | `TPS61023DRLR` (**SOT-563**, `0,5 mm` aralık) | Üst (`F.Cu`) | **Pin 1** sol-alt (`FB`, `X=127,26 Y=124,04`), pin 3 `batt+`, pin 4 `GND`, pin 5 `SW`, pin 6 `5V` | **Pin-1 yönü çok kritik** (montaj çizimiyle karşılaştırın!); `3:batt+`–`4:GND` veya `5:SW`–`6:5V` köprüsü |
| **U36** | `RT9080-33GJ5` (SOT-23-5) | Üst (`F.Cu`) | `+90°`: **pin 1** sol-alt (`LDO_IN`), pin 2 alt-orta (`GND`), pin 5 sol-üst (`3.3v`) | `1/3:LDO_IN` ile `2:GND` veya `5:3.3v` arası köprü |
| **U37** | `LP5907MFX-3.3` (SOT-23-5) | **Alt (`B.Cu`)** | `180°`: **pin 1** (`LDO_IN`), pin 2 (`GND`), pin 3 (`ANALOG_PWR_EN`), pin 5 (`VCC_ANALOG`) | Doğru parça takılmış mı, pin-1 yönü montaj alt çizimine uyuyor mu |
| **U32** | `DW01A` (SOT-23-6) | **Alt (`B.Cu`)** | `-90°`: **pin 1** (`OD -> Q4.G`), pin 5 (`VCC`), pin 6 (`batt-`) | Yön ve `Q3`/`Q4` (`AO3400A`) yönleri |
| **U31 / U41** | `USBLC6-2SC6` (SOT-23-6) | Üst (`F.Cu`) | `U31` `0°`, `U41` `180°` | USB `D+`/`D-` ve `VBUS` pinlerinde köprü olmaması |
| **U29 / U30** | `SN74HC165PWR` (TSSOP-16) | **Alt (`B.Cu`)** | `0°`: pin 1 (`SR_LATCH`), pin 16 (`3.3v`) | Tüm 16 bacakta köprü/havada kalma kontrolü |
| **U34** | `SN74AHCT1G125` (SC-70-5) | Üst (`F.Cu`) | `180°`: pin 1 (`GND`), pin 4 (`Y`), pin 5 (`5V`) | `4:Y`–`5:5V` kısa devresi olmaması |
| **J2 / J10** | USB-C 16P (`TYPE-C-31-M-12`) | `J2` **Alt (`B.Cu`)**, `J10` Üst (`F.Cu`) | Gövde kalkanı ve arka ince sinyal pinleri | `VBUS` (`A4/A9/B4/B9`), `CC1/CC2` (`A5/B5`), `D+/D-` (`A6/A7/B6/B7`) ve `GND` (`A1/A12/B1/B12`) arasında köprü |
| **X1 / X2 / X10** | Kristaller (`32,768 kHz` / `32 MHz`) | Üst (`F.Cu`) | `X2`/`X10`: pin 1 & 3 kristal, pin 2 & 4 `GND` | Yanlış dönme (`90°` dönükse kristal kısa devre olur!) ve lehim köprüsü |
| **D7, D8–D11, D12, D13, D20** | LED ve diyotlar | Üst (`F.Cu`) | `D7/D8–D11/D20`: **pad 1 = Katot**, pad 2 = Anot. `D13` (`B5819W`): **pad 1 = Katot (`LDO_IN`)**, pad 2 = Anot (`VBUS`). `D12` (`BAT54WS`): **pad 1 = Katot (`BQ_STAT`)**, pad 2 = Anot (`CHG_STAT`) | Katot işareti (çizgi/yeşil nokta) yönünü tek tek doğrulayın |

### 1.2 Varyant, DNP ve Elle Lehim Kontrolü

- **DNP olması gerekenler (BOŞ kalmalı):** `C55`, `C62–C73`, `C88`, `C89`, `TH1`.
- **1. kart:** `U2–U13` (dijital Hall) padleri **BOŞ** olmalı. **2. kart:** `U2–U13` (`HAL1506SU-A` veya deneysel `DRV5021A3QDBZR`) dizili olmalı; yön kontrolü (`pad 1=3.3v`, `pad 2=DIG_KEY_x`, `pad 3=GND`).
- **Opsiyonel DNP (yedek UART1 ISP için):** İlk programlama tamamlanana kadar `U26` (sağ-alt köşe analog Hall sensörü, `ANA_KEY_11`, `F.Cu`) ve `C56` (`100 nF`, `VBAT_SENSE`, `F.Cu`) takılı değilse bunu not edin; ilk enerjiden sonra gerekirse UART1 ISP için açık bırakılacaktır.
- **Elle lehimlenecek parçaların montaj sırası:**
  1. **`J4` (1×5 `2,54 mm` erkek pin header):** **Kartın ALT yüzünden (`B.Cu`)** takıp üst yüzden (`F.Cu`) lehimleyin (ya da ilk testlerde geçici pogo/kablo yerine alt yüze dik/açılı header lehimleyin). `J4` pad 1 (`3.3v`) kare peddir ve üst kenara (`Y=82,60 mm`) en yakındır; aşağı doğru `2=GND`, `3=SWD_TIO`, `4=SWD_TCK`, `5=RST` sıralanır.
  2. **`J1` (pil konnektörü `648102131822`):** Alt yüze (`B.Cu`) takılır; **`pad 1 = batt-` (`Y=155,55`), `pad 2 = batt+` (`Y=157,05`)**. Lehimlemeden sonra iki pad arasında kısa devre olmadığını ölçün.
  3. **`SW2` ve `NEO1–NEO12` (SK6812MINI):** İlk güç ve MCU doğrulaması bitene kadar `NEO1–NEO12` lehimlenmemişse elle lehimlemeyi **Adım 4 sonrası** da yapabilirsiniz; zaten dizilmiş/lehimlenmişse devam etmeden önce `5V`–`GND` kısa devresi olmadığını Adım 2'de doğrulayın.

---

## 2. Adım — Enerjisiz Ray–GND Direnç (Kısa Devre) Ölçümleri

Multimetreyi **direnç (Ω)** kademesine alın (önce süreklilik/bip modunda bariz kısa devreleri tarayın, ardından Ω modunda değeri okuyun; büyük kapasitörler yüzünden okuma birkaç saniye yükselebilir, stabilize olmasını bekleyin). Tüm ölçümleri **pil ve USB çıkarılıyken** yapın.

> [!NOTE]
> Aşağıdaki "Beklenen Direnç" sütunundaki pasif pull-down katkıları şema/PCB'den doğrulanmıştır; yarı iletken sızıntılarına bağlı kesin megaohm/kiloohm değerleri ölçüme kadar **doğrulanmadı** (yalnızca alt sınır ve kısa devre eşiği kesindir).

| Ray / Net | Kırmızı Prob (+) — Ref ve Pad (Yüz) | Siyah Prob (−) — GND Ref ve Pad | Beklenen Değer / Yorum | Kırmızı Alarm (DUR!) |
|---|---|---|---|---|
| **`VBUS`** | `C12` pad 1 (Üst `F.Cu`) veya `R49` pad 1 (Üst `F.Cu`) | `J4` pad 2 (Alt/Üst) veya `C12` pad 2 | **`> 10 kΩ`** (`R51 = 100 kΩ` ve `R49+R50 = 200 kΩ` paralel → pasif eşdeğer **~66,7 kΩ**; gerçek okuma ~`50–67 kΩ` civarı beklenir, *doğrulanmadı*) | `< 1 kΩ` (özellikle `J2` USB-C bacaklarında veya `Z1.1` altında köprü) |
| **`LDO_IN`** | `C32` pad 2 (Üst `F.Cu`) veya `C58` pad 1 (Alt `B.Cu`) | `C32` pad 1 (Üst) veya `C58` pad 2 (Alt) | **`> 10 kΩ`** (başlangıçta hızlı şarj olup yükselir; doğrudan GND'ye pull-down yok, LDO giriş direnci yüksek) | `< 500 Ω` (`Q5`, `D13`, `U36`, `U37` veya `C32`/`C58` kısa devresi) |
| **`3.3v`** | `J4` pad 1 (Alt/Üst) veya `C33` pad 2 (Üst `F.Cu`) | `J4` pad 2 (Alt/Üst) | **`> 5 kΩ`** (`C33`, `C52`, `C53`, `C6`, `C7` nedeniyle birkaç saniye şarj olur; 2. kartta `U2–U13` ve `R7–R18` bağlı, açık halde yüksek direnç beklenir, *doğrulanmadı*) | `< 200 Ω` (`U1` QFN-48 köprüsü, `U36` hatası veya ters `C33`) |
| **`+1V3`** | `C49` pad 1 (Üst `F.Cu`) veya `L4` pad 2 (Üst `F.Cu`) | `C49` pad 2 (Üst `F.Cu`) | **`> 1 kΩ`** (`4,7 µF + 0,1 µF` şarjı sonrası yükselir) | `< 100 Ω` (`U1` pad 1/35 veya `C49`/`C50` kısa devresi) |
| **`VSW`** | `L4` pad 1 (Üst `F.Cu`) | `C49` pad 2 (Üst `F.Cu`) | `L4` (`10 µH`) üzerinden **`+1V3` ile seri**; `+1V3`–`VSW` arası `< 2 Ω` (bobin sağlamlık testi), `VSW`–`GND` arası `+1V3` ile aynı | `VSW`–`+1V3` arası açık devre (`OL`, `L4` kopuk/lehimsiz) veya `VSW`–`GND < 100 Ω` |
| **`VINTA`** | `C51` pad 1 (Üst `F.Cu`) | `C51` pad 2 (Üst `F.Cu`) | **`> 10 kΩ`** (VINTA ADC referans çıkışı yüksüz) | `< 500 Ω` (`U1` pad 33–32/34 köprüsü) |
| **`VCC_ANALOG`** | `C59` pad 1 (Alt `B.Cu`) veya `C5` pad 1 (Alt `B.Cu`) | `C59` pad 2 (Alt `B.Cu`) | **`> 10 kΩ`** (`R52+R53 = 200 kΩ` bölücü paralel; `U15–U26` kapalıyken yüksek, pasif üst sınır **≤ 200 kΩ**, *kesin değer doğrulanmadı*) | `< 500 Ω` (`U37` veya `U15–U26` kısa devresi) |
| **`5V`** | `C17` pad 1 (Üst `F.Cu`) veya `C61` pad 1 (Alt `B.Cu`) | `C17` pad 2 (Üst `F.Cu`) | **`> 10 kΩ`** (`R35+R36 = 850 kΩ` geri besleme bölücüsü paralel; `100 µF + 2×22 µF` yüzünden şarj olması birkaç saniye sürer) | `< 200 Ω` (`U33` pin 6–4 köprüsü veya `NEO1–NEO12` ters/kısa) |
| **`batt+`** | `J1` pad 2 (Alt `B.Cu`) veya `C15` pad 1 (Üst `F.Cu`) | `C15` pad 2 (Üst `F.Cu`, **sistem `GND`**) | **`> 10 kΩ`** (`R47+R48 = 1,47 MΩ` paralel; `L2` `2,2 µH` ile `Z1` SW'ye, `L3` `1,5 µH` ile `U33` SW'ye bağlı) | `< 500 Ω` (`Z1`, `U33`, `C15`, `C19` veya `L2`/`L3` kısa devresi) |
| **`J1.1 (batt−)` ↔ `J1.2 (batt+)`** | `J1` pad 2 (Alt `B.Cu`) | `J1` pad 1 (Alt `B.Cu`) | **Açık / MΩ** (`Q3`/`Q4` kapalıyken `batt−`–`GND` ayrıdır; kesin değer *doğrulanmadı*) | `< 100 Ω` (doğrudan pil kısa devresi — PİLİ ASLA TAKMA!) |
| **Kontrol pull-down'ları** | `R6` pad 2 (`ANALOG_PWR_EN`, Alt) / `R30` pad 2 (`TPS_EN`, Üst) | `GND` | **`~100 kΩ`** (`R6 = 100 kΩ`, `R30 = 100 kΩ`) | `< 10 kΩ` veya açık (`OL`) — açık ise `EN` havada kalıp sensör/5V istenmeden açılabilir |
| **USB `D+`/`D-`** | `C57` yakını değil; `U31` pad 4 (`IO13`/`D+`) ve pad 6 (`IO12`/`D-`) | `GND` ve kendi aralarında (`pad 4` ↔ `pad 6`) | Birbirine karşı **MΩ** (açık devre); `GND`'ye karşı yüksek empedans | `D+`–`D-` arası veya `GND`'ye `< 1 kΩ` (USB-C bacaklarında veya `U31`'de köprü) |

---

## 3. Adım — Kademeli Güç Verme (Önce Pilsiz USB) ve Akım Sınırı

> [!IMPORTANT]
> **İlk güçlendirme daima PİLSİZ (`J1` boş) yapılır.** Bu sayede `U33` (`5V` boost) ve `NEO1–NEO12` devreden tamamen izole kalır; olası bir `Z1` veya `LDO`/`MCU` arızasında Li-ion pilin yüksek kısa devre akımı kartı yakmaz.

### 3.1 Başlangıç Koşulları ve Akım Sınırı

1. `J1` konnektöründe **pil yok** (`batt+` boş).
2. `J4` üzerinden XIAO programlayıcı henüz **takılı değil**.
3. Güç kaynağını **5,00 V** ve **100 mA akım sınırı** (`CC` limiti) ile ayarlayın (laboratuvar kaynağından bir USB-C breakout/kablo ile `J2`'ye besleme verin, ya da USB akım ölçer kullanın).
4. **Hızlı koku/sıcaklık testi:** Gücü verin ve ilk 3 saniye akımı gözleyin. Akım hemen `100 mA` sınırına yapışırsa veya gerilim `5 V`'tan çökerse **anında gücü kesin**.

### 3.2 Beklenen Boşta Akım Değerleri (Pilsiz, Fabrika Boş CH585M)

CH585M fabrika çıkışında kullanıcı Flash'ı boştur (veya bootloader/varsayılan 5,33 MHz / HSI clock durumu); DC-DC kapalı başlar, `ANALOG_PWR_EN` (`R6` ile) ve `TPS_EN` (`R30` ile) kapalıdır:

- **Klavye MCU (`U1`, DC-DC kapalı, HSI):** Datasheet Tablo 22-2'ye göre 8–16 MHz HSI/HSE statik akımı **~2,2–3,5 mA** (boş çipte 5,33 MHz civarı daha düşük olabilir).
- **1. kart (`U2–U13` yok) toplam USB giriş akımı:** `U1` + `Z1` (`BQ25300` pil yokken bekleme/algılama) + `U36` sessiz akım + bölücü kaçakları (`R51` 50 µA, `R49/R50` 25 µA) → **tahmini ~3–15 mA** (*gerçek toplam kart akımı doğrulanmadı*). Not: Pil yokken `Z1` şarj başlatmaya çalışıp periyodik küçük akım darbeleri veya `D7` yanıp sönmesi gösterebilir (*doğrulanmadı*).
- **2. kart (`U2–U13` takılı) toplam USB giriş akımı:** 12 adet `HAL1506SU-A` sürekli `3.3v` üzerinde beslenir (~`19 mA` tipik, datasheet maks `2,4 mA × 12 = 28,8 mA`). Toplam akım **~22–40 mA** beklenir (*gerçek toplam kart akımı doğrulanmadı*).
- **Alarm eşiği:** Pilsiz ilk açılışta (özellikle 1. kartta) sürekli **> 60–80 mA** akım çekiliyorsa veya `U1`/`U36`/`Z1` parmakla hissedilir biçimde ısınıyorsa gücü kesin ve kısa devre arayın.

---

## 4. Adım — Ray Gerilimleri ve Kontrol Sinyalleri Ölçümü

USB (`5,0 V`) bağlı ve pilsiz durumdayken aşağıdaki sırayla ölçüm yapın. `GND` referansı olarak `J4` pad 2'yi (veya en yakın GND kondansatör padini) kullanın.

| Sıra | Ray / Sinyal | Ölçüm Noktası (**Ref + Pad + Yüz**) | Koşul | Beklenen Gerilim | Hata Durumunda İlk Bakılacak Yer |
|---|---|---|---|---|---|
| 1 | **`VBUS`** | `C12` pad 1 (Üst `F.Cu`) veya `R49` pad 1 (Üst) | USB takılı | **4,85 – 5,15 V** | `J2` USB-C, `R21/R22` (`5,1 kΩ` CC1/CC2) |
| 2 | **`VBUS_SENSE`** (`PB9`) | `C57` pad 1 veya `R50` pad 1 (Üst `F.Cu`) | USB takılı (`R49=100k`, `R50=100k`) | **~2,42 – 2,58 V** (`VBUS / 2`) | `R49`/`R50` lehim/değer kontrolü |
| 3 | **`LDO_IN`** | `C32` pad 2 (Üst `F.Cu`) veya `C58` pad 1 (Alt `B.Cu`) | Pilsiz USB (`D13` B5819W üzerinden; `Q5` kapalı) | **~4,5 – 4,8 V** (`VBUS − V_f(D13)`) | `D13` yönü (pad 1 Katot=`LDO_IN`, pad 2 Anot=`VBUS`) |
| 4 | **`3.3v`** | `J4` pad 1 (Alt/Üst) veya `C33` pad 2 (Üst `F.Cu`) | `U36` RT9080-33GJ5 çıkışı | **3,23 – 3,37 V** (USB HS için şart: **3,15–3,45 V**) | `U36` pin 1/3 (`LDO_IN`), pin 5 (`3.3v`), pin 2 (`GND`) |
| 5 | **`+1V3` (`VDCID/VDCIA`)** | `C49` pad 1 veya `C50` pad 1 (Üst `F.Cu`) | DC-DC kapalıyken (dahili LDO devrede) | **~1,18 – 1,38 V** (datasheet `Vdci` typ `1,3 V`; DC-DC kapalıyken kesin değer *doğrulanmadı*, ~1,05–1,35 V aralığı beklenir) | `C49`/`C50` kısa devre, `U1` pad 1/35 |
| 6 | **`VSW`** | `L4` pad 1 (Üst `F.Cu`) | DC-DC kapalıyken: DC (`+1V3` ile aynı). Firmware'de DC-DC açılınca: kare dalga (osiloskop) | Kapalıyken `+1V3` ile eşit; açıkken osiloskopta anahtarlama darbesi | `L4` (`10 µH`) soğuk lehim veya kopuk |
| 7 | **`VINTA`** | `C51` pad 1 (Üst `F.Cu`) | ADC kapalıyken (`0 V` olabilir, *doğrulanmadı*); ADC aktifken referans | ADC aktifken **1,035 – 1,065 V** (datasheet `Vref` typ `1,05 V`) | `C51` (`0,47 µF`) kısa devre |
| 8 | **`ANALOG_PWR_EN`** (`PB16`) | `R6` pad 2 (Alt `B.Cu`) veya `U37` pad 3 (Alt) | Varsayılan (`R6=100k` pull-down) | **0,00 V** (KAPALI) | `R6` lehimi, `U1.10` kısa devre |
| 9 | **`VCC_ANALOG`** | `C59` pad 1 (Alt `B.Cu`) veya `C5` pad 1 (Alt) | Varsayılan (`PB16=0`): **0 V**. Firmware `PB16=1` yapınca: **~3,3 V** | Kapalı: **< 0,1 V** · Açık (`PB16=1`): **3,23–3,37 V** | `U37` (`LP5907`) yönü; `C59`/`C5`/`C37–C48` |
| 10 | **`VANA_SENSE`** (`PA14`) | `C60` pad 1 veya `R53` pad 1 (Alt `B.Cu`) | `VCC_ANALOG` açıkken (`R52=100k`, `R53=100k`) | **~1,62 – 1,68 V** (`VCC_ANALOG / 2`) | `R52`/`R53` lehimi |
| 11 | **`TPS_EN`** (`PB17`) | `R30` pad 2 (Üst `F.Cu`) | Varsayılan (`R30=100k` pull-down) | **0,00 V** (KAPALI) | `R30` lehimi, `U1.9` kısa devre |
| 12 | **`5V` boost** | `C17` pad 1 (Üst `F.Cu`) veya `C61` pad 1 (Alt `B.Cu`) | **Pilsiz USB'de 0 V** (`batt+` boş!). **Pil takılı + `PB17=1` iken** | Pil takılı `PB17=0`: `0 V` (veya `TPS61023` yük bağlantısı kesme davranışına göre ~`batt+` sızıntısı — *doğrulanmadı*!). `PB17=1`: **~5,05 – 5,15 V** (`0,6 V × (1 + 750k/100k) = 5,10 V`) | `U33` pin-1 yönü, `L3` (`1,5 µH`), `R35`/`R36` |
| 13 | **`BQ_TS`** | `R31` pad 1 veya `R32` pad 1 (Üst `F.Cu`) | USB takılı (`R31=10k`, `R32=10k`, `TH1` DNP) | **`REGN / 2`** (`C14` pad 1 üzerinden `REGN` ölçün; ~2,4–2,5 V civarı beklenir, *kesin REGN değeri doğrulanmadı*) | `R31`/`R32` açık/yanlış değer |
| 14 | **`CHG_STAT`** (`PB8`) & `BQ_STAT` | `D12` pad 2 (`CHG_STAT`) ve `D12` pad 1 (`BQ_STAT`, Üst) | Pil yokken: `D7` durumu gözlenir; `PB8` pull-up kapalıysa `CHG_STAT` yüksek-Z olabilir | Şarj olurken `BQ_STAT ≈ 0 V`, `CHG_STAT ≈ 0,2–0,4 V` (`D12` üzerinden); şarj bitince açık-drain (`PB8` dahili pull-up ile `3,3 V`) | `D12` katot yönü (`pad 1=BQ_STAT`) |

---

## 5. Adım — Pil Bağlantısı, Pil Koruma (`U32`) ve Şarj Testi (`~0,75 A`, `D7`)

Adım 4'teki tüm pilsiz raylar temizse USB'yi çıkarın ve pil devresine geçin.

### 5.1 `J1` Polarite Doğrulaması (Hücreyi Takmadan Önce!)

- `J1` (`648102131822`, Alt `B.Cu`):
  - **`J1` pad 1 = `batt−`** (`Y=155,55 mm`, `C11` pad 1 ve `Q4` pad 2'ye bağlı; `C11` pad 1 ile `J1` pad 1 arası `< 0,5 Ω` süreklilik olmalı).
  - **`J1` pad 2 = `batt+`** (`Y=157,05 mm`, `C15`/`C19`/`L2`/`L3` bağlı; `R47` pad 1 ile `< 0,5 Ω` olmalı).
- Pil kablonuzdaki kırmızı (`+`) ve siyah (`−`) tellerin **`J1` pad 2 (`batt+`) ve pad 1 (`batt−`) ile eşleştiğini** multimetreyle takmadan önce iki kez doğrulayın. Ters polarite `Z1`, `U33`, `U32` ve `Q5`'i anında yakar!

### 5.2 Pil Koruma Testi (`U32` DW01A + `Q3`/`Q4` AO3400A)

1. **Pilsiz/simüle edilmiş ilk koruma kontrolü (önerilen güvenli yöntem):** Eğer elinizde akım sınırlı güç kaynağı varsa, gerçek Li-ion hücre yerine önce `J1` pad 2 (`batt+`) ↔ pad 1 (`batt−`) uçlarına **3,80 V, 200 mA sınırlı** güç kaynağı bağlayın:
   - `U32` pad 5 (`VCC`) = `R27` pad 1 (Alt `B.Cu`): **~3,80 V** (`R27 = 100 Ω`).
   - `Q3`/`Q4` açılmış mı? **`J1` pad 1 (`batt−`) ↔ `J4` pad 2 (`GND`)** arası voltajı ölçün: `Q3` ve `Q4` iletimdeyse **< 10 mV** olmalı (yüksüzken ~`0–2 mV`).
   - Aynı anda **`LDO_IN`** (`C32` pad 2, Üst) ≈ **`3,75–3,80 V`** (`Q5` Gate `R51 = 100 kΩ` ile `GND`'de olduğundan P-FET `Q5` iletimdedir!) ve **`3.3v`** (`J4` pad 1) = **`3,3 V`** olmalıdır.
   - **Aşırı deşarj kesme testi (opsiyonel, güç kaynağıyla):** Kaynağı yavaşça `3,8 V`'tan `2,3 V` altına indirin (DW01A tipik aşırı deşarj eşiği `~2,4 V` sınıfındadır, *seçilen DW01A varyantının kesin kesme/kurtarma eşiği doğrulanmadı*): `Q4` kesime gidip `3.3v` düşmelidir; `3,1 V` üstüne çıkarınca (veya kısa şarj darbesiyle) tekrar açılmalıdır.
2. **Gerçek pil ile:** `~3,7–3,9 V` yarı boş hücreyi `J1`'e takın. `batt−` ↔ `GND` arası `< 10 mV` ve `3.3v = 3,3 V` olduğunu tekrar doğrulayın.
3. **Kısa devre / aşırı akım testi:** Gerçek hücreyle `batt+`–`GND`'yi kısa devre etmeyin; gerekirse yalnız akım sınırlı kaynak/elektronik yükle test edin (*DW01A `R28 = 1 kΩ` ile aşırı akım kesme eşiği doğrulanmadı*).

### 5.3 Şarj Testi (`Z1` BQ25300, `R29 = 53,6 kΩ` ≈ `0,75 A`, `D7`)

> [!WARNING]
> `TH1` **DNP** olduğundan pil sıcaklığı izlenmiyor (`BQ_TS` sabit `REGN/2`). Şarj testini **asla gözetimsiz bırakmayın**; pil, `Z1` (`BQ25300`) ve `L2` (`2,2 µH`) sıcaklığını parmak/IR termometreyle takip edin. `> 55–60 °C` olursa USB'yi hemen çıkarın.

1. Yarı boş hücre (`~3,7–3,9 V`) `J1`'e bağlıyken `J2`'ye **en az 1,5 A** verebilen bir USB kaynağı (mümkünse akım ölçerli veya `1,5 A` sınırlı güç kaynağı) bağlayın.
2. **Durum LED'i `D7` (Üst `F.Cu`, sol-üst kenarda):** Şarj başladığında **`D7` YANMALIDIR** (`Z1.3 BQ_STAT` LOW çeker → `R33 = 1,5 kΩ` → `D7`).
3. **`CHG_STAT` kontrolü:** `D12` pad 2 (Üst `F.Cu`) ≈ **`0,2–0,4 V`** (LOW).
4. **Şarj akımı doğrulaması:**
   - `R29 = 53,6 kΩ` ile `BQ25300` hedef şarj akımı **~0,75 A**'dır (`J1` konnektörü 1 A sınıfıdır).
   - `5 V` USB girişinden beklenen akım (pil ~3,8–4,0 V, ~0,75 A şarj, %90 verim varsayımıyla + MCU yükü): **~0,65 – 0,80 A** (*kesin verim doğrulanmadı*).
   - `1,0 A` üzerinde sürekli çekiş varsa veya pil `4,25 V`'u aşarsa USB'yi hemen çıkarın (`R29` ve `R34 = 10 kΩ` kontrolü).
5. **Şarj sonu (opsiyonel gözlem):** Pil `~4,20 V`'a ulaşıp şarj akımı kesilince `D7` sönmelidir.
6. **Güç seçimi (`Q5`/`D13`) doğrulaması:** USB takılıyken `LDO_IN` (`C32` pad 2) = `VBUS − V_f(D13) ≈ 4,6 V` > `batt+`; yani MCU beslemesi USB'den alınır, `Q5` gövde diyotu ters kutupludur. USB çıkarıldığında kesintisiz biçimde `Q5` üzerinden `batt+`'ya geçer (`3.3v` düşmemelidir).

---

## 6. Adım — İlk Programlama (XIAO ESP32-S3 + `minichlink` ve Yedek UART1 ISP)

### 6.1 XIAO ESP32-S3 Programlayıcısını Hazırlama (Tek Seferlik)

XIAO ESP32-S3 henüz programlanmadıysa [v2/firmware/programlayici_s3/README_TR.md](../../firmware/programlayici_s3/README_TR.md) adımlarını izleyin:
1. XIAO ESP32-S3'ü USB-C ile Mac'e bağlayın; **BOOT** tuşunu basılı tutarken **RESET**'e basıp bırakın, sonra **BOOT**'u bırakın (gerekirse BOOT basılıyken USB'yi takın).
2. Portu (`/dev/cu.usbmodem...`) bularak yükleyin:
   ```sh
   . "$IDF_PATH/export.sh"   # ESP-IDF v6.1 kurulumunuzun export.sh betiği
   cd v2/firmware/programlayici_s3/xiao_s3_programmer
   IDF_COMPONENT_MANAGER=0 idf.py -p /dev/cu.usbmodemPORT flash
   ```
   *(Not: XIAO ESP32-S3 üzerindeki firmware gerçek CH585M üzerinde henüz **doğrulanmadı**; ilk bağlantı başarısız olursa osiloskop/lojik analizör ile `D0/D1` zamanlamasını doğrulayın.)*

### 6.2 Bağlantı Tablosu (Birincil: 2-Telli RVSWD)

Hedef kart (`macropad` veya `dongle`) **kendi USB-C beslemesiyle** `3.3v` alırken, XIAO ESP32-S3 yalnızca 3 kablo ile bağlanır:

| Sinyal | XIAO ESP32-S3 Pini | Klavye `J4` (Alt Yüz `B.Cu`) | Dongle Test Pedi (Alt Yüz `B.Cu`) | Not |
|---|---|---|---|---|
| **GND** | `GND` | **Pin 2** (`GND`) | **`TP2`** (`GND`) | Ortak toprak şart |
| **TIO (SWDIO)** | **`D0` (`GPIO1`)** | **Pin 3** (`SWD_TIO`, `PB14`) | **`TP3`** (`SWD_TIO`, `PB14`) | Kısa tutun (`≤ 10–15 cm`) |
| **TCK (SWCLK)** | **`D1` (`GPIO2`)** | **Pin 4** (`SWD_TCK`, `PB15`) | **`TP4`** (`SWD_TCK`, `PB15`) | Kısa tutun (`≤ 10–15 cm`) |
| `3V3` | **BAĞLAMAYIN** | Pin 1 (`3.3v`) | `TP1` (`3V3`) | Hedef kendi LDO'sundan beslenir |
| `RST` | **BAĞLAMAYIN** | Pin 5 (`RST`, `PB23`) | `TP5` (`RST`, `PB23`) | `CFG_RESET_EN` varsayılan 0 |

> [!TIP]
> **`J4` Pin-1 Yönünü Karıştırmayın:** Kartı **alt yüzü (`B.Cu`) yukarı** çevirdiğinizde `J4` sağ kenara yakın konumlanır; USB-C (`J2`) üst kenardadır ve `J4` **Pin 1 (`3.3v`, kare ped)** `J2`'ye en yakın (en üstteki) pindir; sırasıyla `1=3.3v`, `2=GND`, `3=TIO`, `4=TCK`, `5=RST`.

### 6.3 İlk Bağlantı ve Yazma Komutları (`minichlink`)

1. Önce klavyeyi `J2` USB-C ile besleyin (`3.3v` varlığını doğrulayın), ardından XIAO ESP32-S3'ü Mac'e takın.
2. Çip algılama testi:
   ```sh
   minichlink -C funprog -i
   ```
   *(Başarılıysa CH585 chip ID / flash boyutu yazdırılır. İlk denemede gerçek S3 + CH585M iletişimi **doğrulanmadı**.)*
3. Firmware derleme ([v2/firmware/ch585/Makefile](../../firmware/ch585/Makefile)):
   ```sh
   cd v2/firmware/ch585
   make PROJE=<test_klasoru>
   ```
4. Flash yazma ve başlatma:
   ```sh
   minichlink -C funprog -w build/<test_klasoru>/<test_klasoru>.bin flash -b
   ```

> [!CAUTION]
> **ASLA `minichlink -d` veya `UserOptionByteConfig(ENABLE, ...)` ÇALIŞTIRMAYIN:**
> `CFG_RESET_EN = 1` yapıldığında CH585M'de 1/2-telli SWD debug **kapanır** (`CH585DS1_EN.PDF` Tablo 2-3). Eğer yanlışlıkla debug kapanırsa veya firmware uyku/hata nedeniyle TIO/TCK cevap vermezse kurtarma için aşağıdaki **Yedek UART1 ISP** prosedürü gerekir.

### 6.4 Yedek Programlama: UART1 ISP (`wchisp -s`) — Klavye

Bu yol yalnızca **`U26` ve `C56` takılı değilken** (veya geçici olarak söküldüğünde) güvenle çalışır; çünkü `U26` (`DRV5055A4`) kapalıyken çıkışı `PA8` hattını ESD diyotu üzerinden aşağı çeker ve `C56` (`100 nF`) `PA9` TX sinyalini bozar (`R47 = 1 MΩ` / `R48 = 470 kΩ` yüksek empedanslıdır, engel olmaz).

1. **3,3 V TTL USB–UART adaptörü** kullanın (5 V TX kullanmayın; `PA8`/`PA9` 5 V tolerant değildir, mutlak maks `VIO33 + 0,4 V`):

| UART Adaptör | Klavye Bağlantı Noktası (`Ref + Pad`, Üst `F.Cu`) | CH585M Pini |
|---|---|---|
| **GND** | `J4` pad 2 (`GND`) | `GND` |
| **TXD** *(adaptörden çıkan)* | **`U26` pad 2** (`ANA_KEY_11`, orta-sol/alt pad; `C73` pad 1 DNP de aynı nettedir) | `PA8` (`RXD1`) |
| **RXD** *(adaptöre giren)* | **`C56` pad 1** (DNP ise boş sol pad) veya **`R48` pad 1** (sol pad) | `PA9` (`TXD1`) |
| **3V3** | **BAĞLAMAYIN** (kart kendi USB-C `J2` üzerinden beslenir) | — |

2. **Bootloader'a giriş (`PB22`):** Kartın enerjisini tamamen kesin (USB + pil yok). **`SW1` (Boot tuşu, sağ-üst kenar `F.Cu`)** basılı tutarken `J2` USB-C kablosunu takın, sonra `SW1`'i bırakın (`PB22` güç verilirken GND'de tutulmuş olur).
3. Sorgulama ve yazma (`wchisp` kurulu ve `PATH` içinde olmalıdır):
   ```sh
   wchisp -s -p /dev/cu.usbserial-PORT info
   wchisp -s -p /dev/cu.usbserial-PORT flash /yol/dosya.bin
   ```
4. Yedek işiniz bitip 2-telli debug doğrulandıktan sonra **`U26` (`DRV5055A4`)** ve **`C56` (`100 nF`)** elemanlarını lehimleyebilirsiniz. *(Not: Dongle'da `PA8`/`PA9` harici pedlere çıkarılmadığı için dongle'da bu UART1 ISP yedeği pratik olarak yoktur; `U40` pad 5/6 QFN kenarına mikro-tel lehimlemedikçe kullanılamaz.)*

---

## 7. Adım — İlk Firmware Test Sırası

> [!IMPORTANT]
> Depodaki `v2/firmware/ch585/Makefile` ile hem ürün firmware'leri (`klavye`, `dongle`, `bootloader`) hem de SDK örnekleri (`ble_klavye`, `usb_hid`) derlenebilir. Her aşama için küçük, izole bir test firmware'i (veya adım adım açılan test bayrakları) ile ilerleyin; **önce çalışan basit bir testle kristali ve GPIO'yu doğrulamadan karmaşık radyo/USB koduna geçmeyin.**

| Sıra | Alt Sistem | Kullanılan Pinler / Parçalar | Doğrulama Adımı ve Beklenen Sonuç |
|---|---|---|---|
| **1** | **Durum LED'leri (`D8–D11`)** | `PB18` (`LED_D8` → `R40` 270 Ω → `D8`), `PB19` (`LED_D9` → `R41` → `D9`), `PB20` (`LED_D10` → `R44` → `D10`), `PB21` (`LED_D11` → `R45` → `D11`) | `GPIO_ModeOut_PP_5mA` ile sırayla yakıp söndürün (`1 = YANIK`). Her LED'in `~5 mA` ile net yandığını görün. İlk "kalp atışı" (heartbeat) doğrulamasıdır. |
| **2** | **Saatler (`X2` HSE, `X1` LSE) + Dahili DC-DC** | `X2` (`32 MHz`, `HSECap_18p`), `X1` (`32,768 kHz` `PA10/PA11`), `L4` (`VSW`–`+1V3`) | `HSE` + `LSE` başlatın (**UYARI:** SDK TMR örneğindeki `PWR_UnitModCfg(DISABLE, UNIT_SYS_LSE)` çağrısını **ASLA yapmayın!**). DC-DC'yi açtıktan sonra `C49` pad 1'de (`+1V3`) `~1,3 V` ve `L4` pad 1'de (`VSW`) osiloskopla anahtarlama görün; USB akımının düştüğünü teyit edin. |
| **3** | **Analog Hall 12 Sensör + `VCC_ANALOG`** | `PB16` (`ANALOG_PWR_EN`, **aktif YÜKSEK**), `U37` (`LP5907`), `U15–U26` (`DRV5055A4`), `VANA_SENSE` (`PA14`/`AIN4`), `VBAT_SENSE` (`PA9`/`AIN13`) | 1) `PB16 = 1` yapın; `C59` pad 1'de `3,3 V` görün; kondansatörlerin (`~2,3 µF` toplam) oturması için `≥ 1–2 ms` bekleyin.<br>2) `ADC_ExtSingleChSampInit(..., ADC_PGA_1_2)` (**−6 dB**, `BUF` açık) ayarlayın — **0 dB KULLANMAYIN** (`0–2,1 V` üstü kırpılır; DRV5055 `3,1 V`'a çıkar).<br>3) Tuş 0–11 kanal sırası: `A0, A1, A10, A9, A8, A7, A6, A5, A3, A2, A11, A12` (**dikkat:** `U16 = ANA_KEY_0`, `U15 = ANA_KEY_1`!). Mıknatıssız orta nokta `~1,65 V` (`~VCC_ANALOG/2`), mıknatıs yaklaştırınca salınım görün. `U26` takılı değilse kanal 11 (`PA8`) havada/gürültülü olacaktır. |
| **4** | **Seri Yazmaç (`U29/U30`), Butonlar & Enkoder** | `PB6` (`SPI_SCK`), `PB5` (`SR_LATCH`), `PB3` (`SR_DATA`), `PB0` (`WAKEUP`), `PB1` (`ENC_A_f`), `PB2` (`ENC_B_f`), `SW2` (`LAYER_BTN`), `J3` | Yazılımsal bit-bang ile (`SR_LATCH` darbesi + 16 saat darbesi) `U29`/`U30` okuyun.<br>- **1. kart:** `DIG_KEY_0..11` hep `1` (`R7–R18` pull-up); `SW2` basınca ilgili bit (`U30.F`, pad 4 `LAYER_BTN`) `0` olmalı, `J3` enkoder butonu (`U30.E`, pad 3 `ENC_BTN`) `0` olmalı.<br>- **2. kart:** Mıknatıslı switch basılınca ilgili `DIG_KEY` biti `0` ve `PB0` (`WAKEUP`) LOW olmalı.<br>- Enkoderi çevirip `PB1`/`PB2` kare faz sinyallerini kontrol edin. |
| **5** | **NeoPixel `5V` Boost & LED Zinciri** | `PB17` (`TPS_EN`, aktif YÜKSEK), `U33` (`TPS61023`), `PB10` (TMR1 PWM+DMA remap), `U34`, `R37`, `NEO1–NEO12` | **Pil `J1`'e takılı olmalı!** USB HS/FS'den **USB FS kapalı kalmalı**. Önce `PB17 = 1` yapıp `C17` pad 1'de `~5,1 V` ölçün. Sonra **düşük parlaklıkla** (ör. `%10` beyaz/kırmızı) 12 LED'e veri gönderin (tüm LED'leri tek tek kontrol). Kapatırken önce `PB10 = 0` yapın, ardından `PB17 = 0` yapın (aksi halde `U34` girişinden geri besleme olur). |
| **6** | **BLE / 2,4 GHz Radyo** | `X2` (`32 MHz`), `X1` (`32,768 kHz`), `R46` (`0 Ω`), `C54` (`0,5 pF`), `AE1` | Önce `make PROJE=ble_klavye` veya basit TX/advertising testi ile telefon/dongle üzerinden görünürlüğü ve RSSI'ı ölçün. `RB_RF_ANT_SW_EN` kapalı kalmalıdır. |
| **7** | **USB HS (`480 Mbps`)** | `J2` → `U31` → `PB12` (`U2D-`), `PB13` (`U2D+`) | `make PROJE=usb_hid` (`USB/USBHS/DEVICE/CompatibilityHID`) derleyip yükleyin. Mac'te `ioreg -p IOUSB` / Sistem Bilgileri altında **High-Speed (480 Mbps)** cihaz olarak göründüğünü ve veri aktarımının kararlı olduğunu doğrulayın (`U31` kapasitesi etkisi *doğrulanmadı*). |

---

## 8. USB Dongle (`U40`) Bring-Up Bölümü

Dongle kartını panelden ayırıp mouse-bite kenar çapaklarını temizledikten sonra klavyeden bağımsız olarak aşağıdaki adımlarla açın:

1. **Görsel kontrol:** `U40` (`CH585M` QFN-48, `-90°` dönük; **pin 1** sağ-üst köşe `X=59,17 Y=121,50`), `U41` (`USBLC6-2SC6`), `U42` (`RT9080-33GJ5`, alt yüz `B.Cu`), `X10` (`32 MHz`, `F.Cu`), `L10` (`10 µH`, `F.Cu`), `AE10` (seramik/çip anten `RFECA3216060A1T`, `F.Cu`), `D20` (LED `F.Cu`) + `R83` (`1 kΩ`, `B.Cu`). `C88` ve `C89` **DNP** olmalı.
2. **Enerjisiz direnç ölçümleri (Alt/Üst pedler):**
   - `/Dongle/VBUS` (`C86` pad 1, Alt `B.Cu` ↔ `TP2` `GND`): `> 10 kΩ` (alarm `< 1 kΩ`).
   - `/Dongle/3V3` (`TP1` `3V3`, Alt `B.Cu` ↔ `TP2` `GND`): `> 5 kΩ` (alarm `< 200 Ω`).
   - `/Dongle/+1V3` (`C80` pad 1 veya `L10` pad 2, Üst `F.Cu` ↔ `C80` pad 2): `> 1 kΩ` (alarm `< 100 Ω`), `L10` pad 1–2 arası `< 2 Ω`.
   - `/Dongle/VINTA` (`C84` pad 1, Üst `F.Cu` ↔ `C84` pad 2): `> 10 kΩ` (alarm `< 500 Ω`).
3. **Kademeli güç ve gerilim ölçümü:** `J10`'u akım sınırlı (`100 mA`) `5,0 V` USB kaynağına takın. Beklenen akım: **~3–15 mA** (*gerçek kart akımı doğrulanmadı*).
   - `C86` pad 1 (`B.Cu`, `/Dongle/VBUS`): **4,85 – 5,15 V**.
   - `TP1` (`B.Cu`, `/Dongle/3V3`): **3,15 – 3,45 V** (USB HS için şart; nominal **~3,30 V**).
   - `C80` pad 1 (`F.Cu`, `/Dongle/+1V3`): **~1,18 – 1,38 V**.
   - `C84` pad 1 (`F.Cu`, `/Dongle/VINTA`, ADC aktifse): **~1,05 V**.
4. **Programlama (Alt yüz `TP1–TP6` üzerinden):**
   - `TP2` → XIAO `GND`, `TP3` → XIAO `D0/GPIO1` (`TIO`), `TP4` → XIAO `D1/GPIO2` (`TCK`). **`TP1` (`3V3`) ve `TP5` (`RST`) bağlanmaz!**
   - `minichlink -C funprog -i` ve `minichlink -C funprog -w <firmware>.bin flash -b`.
   - *Not:* Dongle'da `PA8`/`PA9` pinleri harici test pedine bağlı olmadığından klavyedeki gibi kolay bir UART1 ISP yedeği yoktur; `CFG_RESET_EN`'i kesinlikle açmayın! (`TP6` `BOOT` mevcuttur ama USB HS portundan `wchisp -u` çalışmaz.)
5. **Dongle ilk firmware testleri:**
   - **Durum LED'i `D20`:** `U40` pin 8 (**`PB8`**) → `R83` (`1 kΩ`, Alt) → `D20` pad 2 Anot (Üst). `PB8 = 1` yapıldığında `D20` yanmalı (`~1,5 mA`).
   - **USB HS (`J10` → `U41` → `PB12/PB13`):** `make PROJE=usb_hid` yükleyip bilgisayarda **480 Mbps High-Speed** HID cihaz olarak tanındığını doğrulayın.
   - **RF (`AE10` + `R82` `0 Ω`):** Klavye ile 2,4 GHz / BLE paket alışverişi yapıp bağlantı kararlılığını ve menzili test edin (`C88`/`C89` gerekirse VNA ayarı içindir).

---

## 9. Hata Giderme Tablosu

| Belirti | Olası Neden | Kontrol Edilecek Ref / Pad | Çözüm |
|---|---|---|---|
| USB takılır takılmaz akım sınırına çarpıyor (`> 100 mA`) | `VBUS`, `LDO_IN`, `3.3v` veya `+1V3` kısa devresi; ters diyot/LED | `C12.1`, `C32.2`, `C33.2`, `C49.1` ↔ `GND` direnç; `U1`/`Z1`/`U36`/`D13` mikroskop | Köprüyü flux + lehim fitili/sıcak hava ile temizleyin; ters `D13` veya `C33` varsa düzeltin |
| `VBUS = 5 V` ama `LDO_IN = 0 V` | `D13` (`B5819W`) ters takılı veya lehimsiz | `D13` pad 2 (`VBUS`) ve pad 1 (`LDO_IN`) | Katot çizgisi `LDO_IN` (`C32.2`) tarafına bakacak şekilde düzeltin |
| `LDO_IN ≈ 4,6 V` ama `3.3v = 0 V` veya `< 3,0 V` | `U36` (`RT9080-33GJ5`) yanlış/ters, `3.3v` kısa devresi veya `U1` QFN altında köprü | `U36` pad 1/3 (`LDO_IN`), pad 5 (`3.3v`), `C33.2` ↔ `GND` | `3.3v` kısa devresini giderin; `U36` pin-1 yönünü ve lehimini kontrol edin |
| `minichlink -C funprog -i` çipi görmüyor | 1) `3.3v` yok; 2) `TIO`/`TCK` ters (`D0`/`D1`); 3) Kablolar uzun; 4) `CFG_RESET_EN` açılmış; 5) XIAO S3 zamanlaması uyumsuz | `J4.1` (`3.3v`), `J4.3` (`TIO`) ↔ `D0`, `J4.4` (`TCK`) ↔ `D1`, `U1` pin 11/12 lehimi | Kabloları kısaltın; `TIO/TCK` kontrol edin; osiloskopla XIAO S3 darbe genişliğini doğrulayın; gerekirse klavyede Adım 6.4 UART1 ISP ile test edin |
| `VCC_ANALOG` hep `0 V` (firmware açtığı halde) | Firmware aktif-düşük sanıyor (`PB16 = 0` yazıyor) veya `U37` lehimsiz | `R6` pad 2 (`ANALOG_PWR_EN`) ve `C59` pad 1 (`VCC_ANALOG`) | Firmware'de `PB16 = 1` (aktif YÜKSEK) yapın; `U37` pin 1/3/5 kontrol edin |
| Analog tuş okumaları `~2,1 V` üzerinde sabitleniyor (kırpılıyor) | ADC PGA `0 dB` bırakılmış (`0–2,1 V` sınırı) | Yazılım `ADC_ExtSingleChSampInit` ayarı | PGA'yı **`-6 dB`** (`ADC_PGA_1_2`) veya `-12 dB` yapın |
| İlk 2 analog tuş (`0` ve `1`) yer değiştirmiş | Firmware `U15 = KEY_0` varsaymış | Şema/PCB: `U16 = ANA_KEY_0`, `U15 = ANA_KEY_1` | Firmware pin eşleme tablosunu güncelleyin |
| `5V` açılmıyor (`C17.1 = 0 V`) | Pil takılı değil, `PB17` (`TPS_EN`) `0` veya `U33` yön/köprü hatası | `J1.2` (`batt+`), `R30.2` (`TPS_EN`), `U33` pin-1 yönü, `L3` | Önce `J1`'e pil takın; `PB17 = 1` yapın; `U33` SOT-563 yönünü kontrol edin |
| NeoPixel yanmıyor veya rastgele renk yanıyor | `PB17=0` (`5V` yok), `PB10` remap eksik, USB FS açık kalmış, veya `U34` lehim hatası | `C17.1` (`5V`), `U34` pad 2 (`Neopixel`) ve pad 4 (`Y`), `R37` (`100 Ω`), `NEO1` yönü | USB FS kapalı tutun; `TMR1` `PB10` remap'ini doğrulayın; `NEO1` pin sırasını kontrol edin |
| `D7` şarjda yanmıyor veya akım `0 A` | Pil zaten dolu (`> 4,15 V`), `D7` ters, `Q3`/`Q4` kapalı (`batt−` kopuk), veya `R31/R32` hatalı | `J1.1` (`batt−`) ↔ `GND` voltajı, `C14.1` (`REGN`), `R31.1` (`BQ_TS = REGN/2`), `D7` yönü | Yarı boş pil kullanın; `D7` katot/anot yönünü ve `U32`/`Q3`/`Q4` korumayı kontrol edin |
| USB HS bilgisayarda tanınmıyor | `3.3v < 3,15 V`, `X2`/`X10` 32 MHz kristal çalışmıyor, `U31`/`U41` köprüsü veya USB-C `J2`/`J10` lehim hatası | `J4.1` / `TP1` (`3,15–3,45 V`), `X2`/`X10` osiloskop, `U31`/`U41` pad 1/3/4/6 | `3.3v`'yi doğrulayın; kristal (`32 MHz`, `HSECap_18p`) çalıştığını teyit edin; `U31`/`J2` pinlerini mikroskopla kontrol edin |
| `SW3` Reset tuşuna basınca kart sıfırlanmıyor | Beklenen durum: `CFG_RESET_EN` varsayılan `0` | `PB23` (`RST`) | **Normaldir.** Bring-up bitene kadar `CFG_RESET_EN` açmayın (debug kapanır); reset için USB/pil çıkarıp takın |

---

## İlgili Belgeler

- [OKU_BENI_dizgi_notlari.txt](../../hardware/production/dizgici/OKU_BENI_dizgi_notlari.txt) — Dizgi ve DNP listesi
- [BOM_dizgici.csv](../../hardware/production/dizgici/BOM_dizgici.csv) — Güncel bileşen değerleri (`R29 = 53,6 kΩ` vb.)
- [README_TR.md](../../firmware/programlayici_s3/README_TR.md) — XIAO ESP32-S3 programlayıcı ve `minichlink` kullanımı
- `CH585DS1_EN.PDF` — WCH CH585/CH584 resmi veri sayfası (`openwch/ch585` SDK içinde)
