# Macropad v2 kasası (fable): rapor

17.11.2026. Klasör: `v2/case/fable/`. Tüm ölçüler mm. Koordinat sistemi kart koordinatıdır: (0,0,0) kartın sol alt köşesi ve alt yüzü, +Y USB-C tarafı.

## 0. Ne değişti (rev 3: kart sahibinin rev 2 geri bildirimi)
- **Kapak–duvar boşluğu her yanda 0,8 mm** (eski 1,5 mm kuralı kaldırıldı).
  - Pencere kenarı = kapak zarfı (18,2 mm; 18,0 ± 0,2) + 0,8 mm.
  - Pencere köşesi R1,8 = varsayılan kapak köşesi R1,0 + 0,8, eş merkezli.
  - Çakışma kontrolü de aynı yuvarlatılmış 0,8 mm hacimle yapıldı.
- **12 tuş penceresi:** tek pencere, tuşlar arasında duvar yok. Kenarlar x 2,22–60,22, y −0,30–76,80.
  - Işınla ölçülen boşluk: 18,2 mm zarfa her yanda **0,80**, 18,0 mm gerçek kapağa **0,90** mm.
  - MX3'ün sol kenarında 0,85: sütunlar 0,05 mm kaymış.
- **SW2 penceresi:** (12,116; 90,43) merkezli **19,8 × 19,8 mm** kare (x 2,22–22,02, y 80,53–100,33).
  - Boşluk ölçüldü: dört yanda 0,80.
  - **Pencere ile LED yarığı arasındaki perde 1,88 mm** (yüzeyde, 0,3 mm pahla 1,78); önceki revizyonda 0,88 idi.
- **Pahlar:** iki pencerenin üst kenar pahı 0,3 mm'ye indirildi, dar boşluk geniş görünmesin diye.
- **Tuş kapağı görselleri yeniden yapıldı:** geniş taban altta, üst yüzde silindirik çukur (dish), alt etek içi boş. Yalnız görsel.
- **Küçültme:** dış ölçü 95,5 × 113 × 24'ten **94,3 × 112,2 × 24 mm**'ye indi.
  - **Plaka** artık x 0,0–63,4, y −2,0–80,0 (63,4 × 82,0 mm). Tutma dudağı, yani pencere kenarının plakaya bindiği pay: solda 2,2, önde 1,7, sağda 3,2, arkada 3,2 mm. Kesikten plaka kenarına en az 4,6 mm kalıyor.
  - **Duvarlar:** sol ve ön dış kenarlar 1,2 / 0,8 mm içeri alındı. Duvarlar ölçüldü: üst kapak en az 2,05, alt kapak en az 2,0 mm.
  - **Ön tırnaklar** korundu. Tırnağın esneyeceği yerde kart çerçevesi 9,2 mm boyunca kesildi.
  - **Pil:** pil 0,7 mm arkaya alındı (y 2,0–71,0, dayanma 73,5). D vidası (87,4; −1,05), A vidası (1,35; 103,35).
- **Doğrulama:** 512 çiftte **0 çarpışma**. 4 STL su geçirmez. DXF 13 kapalı kontur, yalnız LINE + ARC.
- **Yeni önizleme:** `20_ustten_onden_izometrik.png`, kart sahibinin baktığı açıya benzer.

## 0b. Rev 2 (LED taşıma + SW2 koordinat düzeltmesi)
Kaynak: `kasa/led_tasima/RAPOR.md`. Yeni başlangıç dosyası ve GLB kullanıldı (kopya: `ref/kasa_baslangic.blend`). Önceki betik `ref/kasa_fable_led_tasima_oncesi.py` olarak saklandı.

- **SW2 merkezi düzeltildi:** (14,656; 95,51) → **(12,116; 90,43)**. Eski değer ayak izinin orijiniydi (pim 1), anahtarın merkezi değil. Gerçek merkez Ø4 orta delik ve MX3 ile aynı sütunda.
  - Pencere, kapak + pay sınırından 0,3 mm büyük, çentiksiz düz bir dikdörtgen: x 1,22–23,02, y 79,53–101,33, köşeler R1.
  - Pencere pahı 0,6'dan 0,25 mm'ye indirildi. Böylece LED yarığına kalan perde yüzeyde de dolu kalır.
- **LED'ler yeni yerde:** x 25,70; y 96,84 / 92,27 / 87,70 / 83,13.
  - Eğik kanal kaldırıldı. Her LED'in **tam üstünde düz dikey baca** var: kesit 3,6 × 1,4 mm, karttan tablaya kadar sabit.
  - Üst yüzde **3,6 × 1,0 mm** yatay yarık, x 23,90–27,50 aralığında.
  - LED'den yarığın tamamı doğrudan görünüyor (önceki tasarımda %40'ı görünüyordu).
- **Perdeler** (ışınla ölçüldü):
  - SW2 penceresi ile yarık arası: yüzeyden 1 mm aşağıda **0,88 mm**, yüzeyde (pahla birlikte) **0,83 mm**.
  - Komşu yarıklar arası 3,57 mm, komşu bacalar arası 3,17 mm.
  - Perdeler karta 0,3 mm'ye kadar iner.
  - R40/R41/R44/R45 dirençlerinin üstünde **0,94 mm yüksek cep** var.
  - J2'nin üst yüze çıkan lehimlerinin (doğrulanmadı) üstünde 1,5 mm cep var.
- **Boy kısaldı:** SW2 artık kartı aşmıyor, arka kenar 110,0'dan 107,0'a çekildi. Dış ölçü **95,5 × 113,0 × 24,0** (önce 95,5 × 116,0).
  - A, B, C vidaları y 103,4'e taşındı. Arkadaki iki ayak (9; 100) ve (86; 90) konumlarına alındı.
- Değişmeyenler: Boot/Reset deliksiz, encoder ve düğme (ölçümler aynı), pil yatağı, plaka.
- Doğrulama: 512 çiftte **0 çarpışma**, 4 STL su geçirmez, DXF 13 kapalı kontur.
- Yeni önizlemeler: `18_led_bolgesi_ustten.png` (LED bölgesi, üstten yakın) ve `19_led_bolgesi_kapaksiz.png`.

## 1. Özet
- Kasa iki parçadan oluşur: **alt kapak** (tepsi) ve **üst kapak**. Dış ölçü **94,3 × 112,2 × 24,0 mm**. v1'in ölçüleri 85,5 × 109,6 × 21,8 mm idi.
- Görünüş v1'den alındı. Gövde düz bir levha. Dikey köşeler R4, üst kenar R2,2, alt kenar R1 yuvarlatıldı. 12 tuş tek pencerede, katman tuşu (SW2) ayrı pencerede. SW2'nin yanında v1'deki gibi 4 yatay LED yarığı var. Encoder düğmesi sağ üstte gömülü. Sağdaki geniş düz tabla ve boyuna yatan pil de v1'deki gibi. İki kapağın birleştiği yerde 0,35 mm'lik bir V-yiv var. Bu yiv baskıdan kalan ek yerini gizler.
- Doğrulama sonucu (`dogrulama.json`, 512 parça çifti):
  - **Çakışma yok (0 mm³).**
  - 4 baskı STL'si su geçirmez ve yönleri tutarlı (`stl_denetim.json`).
  - Plaka DXF'i 13 kapalı kontur içeriyor ve yalnız LINE ve ARC varlıklarından oluşuyor (`plaka_dogrulama.json`).
- Model tamamen betikle yeniden üretilir:
  ```
  Blender -b ref/kasa_baslangic.blend --python kasa_fable.py
  Blender -b kasa_v2.blend --python dogrula.py
  Blender -b kasa_v2.blend --python render.py -- son
  ../.venv/bin/python plaka_dxf.py
  ```
- Encoder ve düğme ölçülerinin kaynakları `ref/datasheet/` klasöründe: Bourns PEC11R veri sayfası ve Adafruit 5527 çizimi.

## 2. Dosyalar
| Dosya | İçerik |
|---|---|
| `kasa_v2.blend` | Koleksiyonlar: KART, KASA (fable), PLAKA, ENCODER + DUGME, PIL 18650, GORSEL (tuş kapağı, switch, kablo yolu), KONTROL HACIMLERI |
| `ust_kapak.stl` | Baskı yönünde: üst yüzü tablada, ters çevrilmiş |
| `alt_kapak.stl` | Baskı yönünde: tabanı tablada |
| `led_tipa_x4.stl` | İsteğe bağlı şeffaf ya da beyaz PETG yarık tıpaları (4 adet) |
| `switch_plate.dxf` / `.stl` / `.step` | 1,5 mm alüminyum plaka. DXF kart koordinatında; plakanın sol alt köşesi (0,0; −2,0) |
| `onizleme/*.png` | 01–10 genel görünüş, üstten, patlatılmış ve iç yerleşim; 11–16 kesitler (turuncu kesit yüzeyi kasa, mavi parça); 17 v1–v2 karşılaştırması; 18–19 LED bölgesi yakın üstten |
| `kasa_fable.py`, `ortak.py`, `dogrula.py`, `render.py`, `karsilastir.py`, `plaka_dxf.py` | Model, doğrulama, görsel ve plaka betikleri |
| `parametreler.json`, `dogrulama.json/.txt`, `stl_denetim.json`, `plaka_dogrulama.json` | Ölçüm çıktıları |
| `ref/` | v1 ve başlangıç dosyasının kopyaları, veri sayfaları. Orijinal dosyalara dokunulmadı |

## 3. Katman yükseklikleri (Z)
| Z | Ne var |
|---|---|
| −11,2 | Alt yüz. Ø8 × 0,6 lastik ayak yuvaları, M2 vida havşaları |
| −9,0 | Taban iç yüzü (taban 2,2 mm). J4 ve encoder pimlerinin altında 0,4–0,6 mm cep var |
| −8,6 … 10,0 | 18650 pil (Ø18,6, ekseni Z 0,7'de) |
| 0 … 1,6 | Kart. Kenarlarda 1,2 mm şerit üzerine oturur, çevre boşluğu 0,2 mm |
| 3,0 | Ayrım çizgisi. Alt kapağın 1,0 × 1,2 mm dili üst kapaktaki oluğa girer (0,15 boşlukla) |
| 5,1 … 6,6 | Alüminyum plaka. Üst kapak çerçevesi plakayı kenarlarından bastırır |
| 7,6 … 17,6 | Tuş kapağı hareket hacmi (başlangıç dosyasındaki değer); duvar boşluğu 0,8 mm |
| 12,8 | Kasa üst yüzü. Kapağın 4,8 mm'si dışarıda kalır; v1'deki gibi kapak eteğinin yaklaşık %20'si gömülü |
| 19,8 | Düğme üstü (kasa üstünden 7,0 mm yukarıda) |

## 4. Kesin şartlar: madde madde

**1. Boot/Reset deliği yok.**
- Başlangıç dosyasındaki iğne hacimleri "YOK SAYILDI" diye işaretlenip gizlendi.
- Ölçüm: Reset (SW3) üstünde plaka ve üst kapak var. Boot (SW1) üstünde üst kapak var. İkisinin üstünde de hiçbir açıklık yok.

**2. Layer LED pencereleri (D8–D11).**
- Her LED'in tam üstünde düz dikey bir baca var: kesit 3,6 × 1,4 mm. Üst yüzde 3,6 × 1,0 mm yatay yarıkla biter (x 23,90–27,50), v1'deki yatay çizgi görünümünde.
- LED'den yarığın %100'ü doğrudan görünür.
- Komşu bacalar arasında 3,17 mm dolu perde var; perdeler karta 0,3 mm'ye kadar iner, ışık sızmaz.
- Dirençlerin üstünde 0,94 mm'lik cepler var.
- Yarık ile SW2 penceresi arasında 1,78–1,88 mm perde kalır (rev 3).
- İsteğe bağlı şeffaf tıpalar: `led_tipa_x4.stl` (3,5 mm).

**3. SW2 tutucusuz.**
- Merkez (12,116; 90,43). Plaka SW2'ye uzanmıyor (plaka arka kenarı y 80, SW2 gövdesi y ≥ 83,4). Kapakta klips ya da çerçeve yok.
- Pencere çentiksiz, 19,8 × 19,8 mm kare (kapak 18,2 + her yanda 0,8), köşeleri R1,8.
- MX varsayımı: plaka altı gövde 14 × 14, üst gövde 15,6 × 15,6 × 6,6 mm.
- Ölçüm: SW2 gövdesi ve pim çıkıntısı zarfı hiçbir kasa parçasına değmiyor. Kapakla pencere duvarı arasında dört yanda 0,80 mm boşluk var.

**4. Encoder: PEC11R-4220F-S0024, üst kapağa somunla.**
- Veri sayfasından alınan ölçüler:
  - Boğaz M7, LB = 7
  - Mil Ø6, L = 20 (montaj yüzeyinden), F = 10 (düz kısım), düz ölçüsü 4,5
  - Gövde 12,5 × 13,4, anahtarlı modelde yükseklik 6,5
  - Somun ve pul kutuyla birlikte geliyor
  - Montaj torku en fazla 10,2 kgf·cm
- Somun ve pul ölçüsü doğrulanmadı. Somun AF10 × 2, pul Ø11 × 0,5 varsayıldı. Diş adımı da doğrulanmadı: PDF metninde "M7 x 0,75" mi "0,5" mi olduğu net okunamadı.
- Montaj:
  - Çukur tabanı 4,0 mm. Boğaz Ø7,4 delikten geçer.
  - Üstte pul ve somun var. Somunun üstünde 0,5 mm diş payı kalır.
  - Gövde, üst kapağa asılı bir beşiğin içine oturur (0,3 mm boşluk). Bu beşik dönmeyi de engeller.
- **Dönme önleyici tırnak:** veri sayfasının PEC11R çizimlerinde tırnak ölçüsü yok (doğrulanmadı). Bu yüzden ayrı tırnak yuvası açılmadı; dönmeyi gövde beşiği engelliyor.
- Konum: merkez (77,8; 93,0), v1'deki gibi sağ üst. Gerekçe:
  - SW2 sırasıyla hizalı.
  - Anten bölgesinin dışında. Düğmenin anten kutusuna xy'deki mesafesi 2,8 mm; somun ve gövde daha uzakta.
- Kablo yolu: pimler → taban → bölme duvarındaki geçit (y 66,5–80) → J3. Pil bölmesinin arka duvarının üstünden geçer.

**5. Düğme: Adafruit 5527, gömülü.**
- Ölçülen değerler:
  - Çukur Ø22,0
  - Radyal boşluk her yanda 1,00
  - Düğme üstü kasa üstünden **7,0** mm yukarıda; 5,5 mm'si çukurun içinde
  - Düğme altı ile çukur tabanı arası 1,0 mm. Encoder anahtarına basılınca (0,5 mm yol) 0,5 mm kalır.
- **Mil kesimi gerekiyor.**
  - Mil 20 mm olduğu gibi kalırsa düğmenin delik tabanı mile oturur. Düğme altı Z 11,3'te kalır, düğme kasadan 13 mm çıkar.
  - Bu yüzden mil, montaj yüzeyinden **14,0 mm'ye kesilir** (ucundan 6,0 mm alınır).
  - Bu durumda düğme sonuna kadar itildiğinde delik tabanı mil ucuna oturur ve düğme kendiliğinden tam yüksekliğe gelir: altında 1,0 mm boşluk kalır. Daha aşağı itilemez, yani sürtmez.
  - Genel formül: **kesim boyu = 5,0 + düğmenin delik derinliği**. Çizimden türetilen delik derinliği 9,0 (doğrulanmadı); ölçüp formülü uygulayın.
- Etek ve encoder parçaları arasındaki boşluklar:
  - Somun düğmenin Ø15 eteğinin içinde kalır.
  - Somun üstü ile etek tavanı arası 1,5, boğaz üstü ile etek tavanı arası 1,0.
- **Set vidası:** çizime göre düğmenin altından yaklaşık 3,4 mm yukarıda (doğrulanmadı), yani çukurun içinde kalır. Bu yüzden sağ yan yüzde **20° eğik Ø2,6 servis deliği** var. Düğme döndürülüp vida deliğe getirilir, 2 mm bilyalı alyanla sıkılır. Deliğin dış ağzı üst kenar yuvarlatmasının altında kaldığı için yuvarlatma bozulmaz.
- **Uyarı:** Adafruit'in kendi çizimi (FX-200155) **Ø20 × 15,5** mm bir düğme gösteriyor. Bu, 12,5 mm tırtıllı gövde ile 3 mm'lik Ø18/Ø15 etek bileziğinden oluşuyor. Model sizin verdiğiniz 12,5 mm'ye göre yapıldı. Gerçek düğme 15,5 mm ise aynı formülle (delik 12 mm, kesim 17 mm) düğme 10 mm dışarıda kalır. Çukur bu durumda da uyar.

**6. 18650 yatağı.**
- Pil kartın sağında, boyuna yatar (v1 düzeni).
- Tutma:
  - İki adet geçmeli C-klips: iç Ø18,9, kol kalınlığı 1,1, ağız 17,5. Pil yukarıdan bastırılınca tık diye oturur, parmakla çekince çıkar.
  - Üç kavisli kızak.
  - Ön dayanma çıkıntıları ve arka dayanma duvarı.
  - Klipslerin altı desteksiz basılabilmesi için dolu.
- Uzunluk payı: y 1,3'ten 72,5'e kadar 71,2 mm. 69 mm'lik korumalı pil artı 2,2 mm uç ve kablo payı sığar. 65 mm'lik korumasız pilde 4 mm'lik köpük önerilir.
- Kablo pilin ön ucundan çıkar, bölme duvarındaki geçitten (y 1,5–11) J1'e gider.
- Ölçüm: L69 pil hiçbir parçaya değmiyor.

## 5. Diğer gereksinimler
- **Plaka.**
  - 63,4 × 82,0 × 1,5 mm, köşeler R1 (rev 3).
  - 12 kesik 14,00 × 14,00 R0,3, merkezler verilen koordinatlarda.
  - En ince köprü 5,0; kesikten dış kenara en az 4,6.
  - Plakayı üst kapak çerçevesi 1,7–3,2 mm bindirmeyle üstten bastırır. Yanlardan kenarına 0,3 mm boşlukla iç duvar oturur. Plaka alt yüzü Z 5,1.
  - Anten bölgesine en az 9 mm uzakta.
- **Kart.** Vida yok. Kart, kenarındaki 1,2 mm şerit üzerine ve bileşen olmayan 10 noktadaki Ø4 ayaklara oturur. Yan boşluk 0,2.
- **USB-C.** Alt kapakta köşeleri R0,9 olan 13,6 × 7,6 tünel ve dışta 0,6 mm pah var. Fiş zarfı + 0,3 mm. Fiş gövdesi 12 × 6,5 varsayıldı (doğrulanmadı).
- **Alt yüz bileşenleri.**
  - Alt kapak, bütün bileşen kutularından en az 0,5 mm uzakta (ölçüldü).
  - J1 modeli olmadığı için 6 × 6 × 5 mm zarf kullanıldı (doğrulanmadı).
  - SW2'nin pim ve orta çıkıntısı için 2,3 mm zarf eklendi.
- **J4.** Alttan takılı, gövde 2,5 + pin 6 mm varsayıldı. Taban cebiyle aradaki boşluk 0,9.
- **Anten.** Bölgede metal yok (plaka, encoder, düğme, somun, insert). Plastik üstte 1,6, altta 1,6 mm'ye inceltildi.
- **Kalınlıklar** (ışınla ölçüldü):
  - Dış duvar: üstte en az 2,28, altta en az 2,0
  - Taban: en az 1,6 (ayak yuvası altında)
  - Üst tabla: 1,6–2,0 (LED yarığı ağzında 0,8 mm'lik dudak tasarım gereği)
  - Çukur tabanı: 4,0 (boğaz çevresinde)
- **Bağlantı.** Ayaklar Ø8, konumları (9; 1), (82; 9), (9; 100), (86; 90).
  - 4 × M2 ısıl insert (Ø3,2 delik, 5,5 derin) üst kapakta. 4 × M2×16 vida alttan, havşalı.
  - Vida yerleri: A (1,35; 103,35), B (40; 103,4), C (87,4; 103,2), D (87,4; −1,05).
  - Ön kenarın solunda vida yeri yok: kart ön banda kadar dolu ve plaka kenarı orada. Bu yüzden ön kenarda (x 15 ve 45) **2 esnek tırnak** var. Tırnak 0,3 mm geçme yapar, 60° tutma yüzeyi sayesinde zorlanınca çıkar.

## 6. Baskı
| Parça | Yön | Ayar |
|---|---|---|
| Üst kapak | Üst yüzü tablada (STL bu yönde) | 0,2 mm katman, 3–4 çevre, %20 gyroid, **destek yok**. Ø22 çukur tabanı köprüyle basılır. LED kanalı eğimleri 45°. |
| Alt kapak | Taban tablada | 0,2 mm, 3 çevre, %20, destek yok. USB tüneli 13,6 mm köprü. Klipsler için **PETG önerilir** (PLA kırılabilir). |
| LED tıpaları | Üst yüzü tablada | Şeffaf ya da doğal PETG, 0,12 mm |

Kasa için **opak** filament kullanın. Açık renk ince PLA ışık geçirebilir; 0,84 mm'lik perdeden SW2 kuyusuna ışık sızabilir. Gerekirse kanal içini siyaha boyayın.

## 7. Montaj sırası
1. Üst kapağın A–D kulelerine M2 ısıl insertleri havyayla basın.
2. (İsteğe bağlı) LED tıpalarını yarıklara alttan takın.
3. Encoder hazırlığı:
   - Mili montaj yüzeyinden 14,0 mm'ye kesin (ya da 5,0 + ölçülen delik derinliği), çapağını alın.
   - Pimlere 5 telli JST-SH kablosunu lehimleyin. Pimleri gerekirse 2,5 mm'ye kısaltın.
4. Encoder montajı:
   - Encoderı alttan Ø7,4 delikten geçirin; gövde beşiğe girer, A-C-B pimleri öne bakar.
   - Çukura pul ve somunu takın, 10 mm lokma ile orta kuvvette sıkın (en fazla 1 N·m).
5. Düğme montajı:
   - Düğmeyi mile sonuna kadar itin (mil ucuna oturur).
   - Set vidasını sağ yandaki servis deliğine çevirin, 2 mm bilyalı alyanla sıkın.
6. Pil montajı:
   - Pil kablosunu J1'e takın, kabloyu bölme duvarı geçidinden geçirin.
   - Pili, kablo ucu öne bakacak şekilde klipslere bastırarak oturtun.
7. Kartın hazırlığı ve yerleşimi:
   - Kartta SW2 lehimli olmalı. Hall switch'leri plakaya takın.
   - Kartı alt kapaktaki çerçeveye yerleştirin.
   - Plaka ve switch grubunu kartın üstüne koyun.
   - Encoder kablosunu J3'e takın; kablo y 66,5–80 geçidinden geçer.
8. Üst kapağı takın:
   - Üst kapağı önden eğik tutun ve ön tırnakları geçirin, sonra arkasını indirin.
   - Plakanın çerçeveye oturduğunu kontrol edin.
   - Alttan 4 × M2×16 vidayı takın.
9. Lastik ayakları (Ø8) ve tuş kapaklarını takın.

## 8. Varsayımlar (doğrulanmadı)
- PEC11R somun ve pul ölçüleri, diş adımı, tırnak bulunmaması.
- Adafruit 5527: toplam yükseklik (12,5 ya da 15,5), delik derinliği 9,0, set vidası yüksekliği 3,4.
- Tuş kapağı 6 mm (başlangıç dosyasının hareket hacmi).
- Plaka–kart arası 3,5 mm (switch'e bağlı).
- J1 zarfı 6 × 6 × 5 mm. J4 gövdesi 2,5 + pin 6 mm. USB fişi 12 × 6,5 mm.
- SW2 MX gövde ölçüleri ve pim çıkıntısı (2,3 mm).
- M2 insert boyu 3–4 mm, OD yaklaşık 3,5 mm.

## 9. Sınırlar ve dürüst değerlendirme
- Kasa v1'den büyük: 94,3 × 112,2 mm, v1 85,5 × 109,6 mm. Sebepler:
  - Kart 65 × 100,2 mm. Pil kartın yanında olunca genişlik en az 65 + 0,2 + bölme 1,6 + klips 21,1 + 2 × 0,6 + duvar 2,4 ≈ 91,5 eder.
  - Boyu arkadaki vida kuleleri belirliyor: kart kenarı + 0,2 + kule Ø6 + 2 mm duvar.
- Daha küçük kasanın tek yolu pili kartın altına almak. Bu da yüksekliği yaklaşık 24'ten 38 mm'ye çıkarır ve v1 düzeninden çıkar; uygulamadım.
- Ön bant 4,4 mm: plaka bindirmesi ve tırnaklar için gereken en az ölçü.
- LED yarığı artık doğrudan görüşte. Gerçek parlaklık ve perdeden sızma filamente bağlı; ilk baskıda deneyin.

## 10. Kart sahibine sorular
1. **D7 (şarj LED'i, x 1,27, y 95,73):** pencere açılmadı. Düzeltilmiş SW2 merkezine göre D7'nin gövdesi (x 0,87–1,67) SW2 penceresinin sol kenarının (x 1,22) tam altında kalıyor. Bu yüzden ayrı bir yarık için yer yok; D7'nin ışığı büyük olasılıkla SW2 penceresinin sol kenar boşluğundan kısmen görünecek (doğrulanmadı). Ayrı bir pencere istenirse D7'nin PCB'de taşınması gerekir.
2. Düğmenin gerçek yüksekliği ne (12,5 mi, 15,5 mi)? Delik derinliği ve set vidasının yüksekliği nedir? Bunlara göre mil kesimi ve servis deliği yüksekliği ayarlanır.
3. Encoder somunu ve pulu (AF, kalınlık, diş adımı): kutudan çıkınca ölçebilir misiniz?
4. Tuş kapağı profili ne? Model 6 mm'lik alçak kapağa göre yapıldı. Daha yüksek kapakta görünüm v1'e daha da benzer, ölçüler değişmez.
5. Düğme anten bölgesine 2,8 mm uzakta (xy). Alüminyum düğmenin RF'ye etkisi denenmeli; sorun olursa plastik düğme ya da encoder'ı 3–4 mm sağa almak (kasa genişler) seçenek.
6. Pil korumalı mı, kabloları tek uçtan mı çıkıyor? Klipsler buna göre yapıldı.
7. Reset'e erişmek için üst kapağı ve plakayı sökmek gerekiyor (Reset plakanın altında). Bu kabul edilebilir mi?
