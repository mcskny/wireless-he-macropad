# 4×4 KTM yerleşim deney kartı — şartname (28.11.2026)

Amaç: KTM1301TA-ST3 dijital Hall sensörünü dört farklı yerleşimde, en risklisinden en güvenlisine denemek; tetiği olabildiğince erkene (sığa) çekmek. Her tuşta merkezde analog DRV5055A4 referansı → her KTM'nin gerçek tetik/bırakma derinliği ölçülür. Kaynaklar: `deney_karti/TASARIM_NOTU.md` (§13–§34, model ve ölçümler), `deney_karti/model/birlesik_sonuc.json` (model parametreleri), `deney_karti/simulasyon/alan.js` (alan fonksiyonu `silindir`), macropad ön yüz taraması `../../docs/bringup/ktm_tarama/` (SONUC.md, tarama.cjs, sonuc.json). Eski 4 tuşlu kart (`kicad/`) DEĞİŞMEZ; yeni kart `deney_karti_4x4/kicad/`.

## Mekanik
- 4 sıra × 4 sütun, adım 19,05 mm (MX), Geon Raptor HE switch (yol 3,91 mm). Satır numarası yukarıdan aşağıya S1..S4, sütun C1..C4; tuş adı `K<s><c>` (ör. K23).
- Kart 2 katman, 1,6 mm. Boyut serbest (~85 × 100 mm hedef), köşelerde 4 × M3 delik.
- Her tuş: ön yüz merkezde analog DRV5055A4 (SOT-23, mevcut kartla aynı konum/yön), switch ayak izi (Hall/MX, mekanik pimler — mevcut `kicad/Tubitak.pretty` ve eski karttaki switch footprint'i).

## Sıralar (KTM1301TA-ST3, SOT-23, hassas eksen paketin uzun kenarı = 1–2 bacak sırası)
Koordinatlar tuş merkezine göre, KiCad üst görünüşü: X sağa, Y aşağıya; açı +X'ten +Y'ye, hassas eksen yönü.
| Sıra | Yüz | X, Y (mm) | Eksen açısı | Kaynak tahmini (tek mıknatıs / komşulu boşta) | Risk |
|---|---|---|---|---|---|
| S1 | ön (F.Cu) | −0,8; −4,4 | 30° | tetik 0,62 mm; boşta 3,58 / 3,92 mT | en riskli: bırakmayabilir |
| S2 | ön | −0,6; −4,4 | 26° | 1,02; 3,09 / 3,43 | riskli |
| S3 | ön | +1,4; −4,0 | 172° | 1,41; 2,61 / 2,94 | sınırda |
| S4 | arka (B.Cu) | 0; −3,0 (r = 3,0, kuzey... ürün Rev 2.1 güneyde) | radyal | 1,66; 2,22 | güvenli (Rev 2.1 referansı) |
Not: ön yüz adayları macropad Rev 2.1 geometrisinde (3×4 tuş, o kartın engelleriyle) bulundu. Bu kartta yeniden doğrulanacak (model ajanı). S4 için ürünle aynı olsun diye **güney, Y = +3,0** kullanılabilir; model ajanı karar verir ve gerekçe yazar.
- Her KTM'nin 100 nF dekuplajı VDD bacağına ≤1,5 mm (aynı yüzde). Ön yüzde KTM, DRV5055 ve switch pim delikleriyle çakışmamalı (macropad taramasındaki engel kontrolü gibi).

## Elektrik
- MCU: Seeed XIAO ESP32-S3 (soket, `Tubitak:XIAO_ESP32S3_Soket`), 3V3 kendi regülatöründen. USB-C ile beslenir.
- **MUX_A** CD74HC4067 (SSOP-24 ya da TSSOP-24): giriş Yn = DRV5055 çıkışı K_n; çıkış → **MCP3202** (SOIC-8) CH0. MCP3202 CH1 → ANA hattı besleme gerilimi bölücü (oranlı ölçüm için VCC_ANA/2, 2×10k).
- **MUX_D** CD74HC4067: giriş Yn = KTM çıkışı K_n; çıkış → GPIO (DIG_OUT). İki mux'ın S0–S3 seçme hatları ORTAK, /E ikisinde GND (her zaman açık).
- Kanal eşlemesi: n = (sıra−1)*4 + (sütun−1) → Y0..Y15.
- Güç hatları (eski kartla aynı mantık): VCC_ANA (16 DRV5055 + MUX_A + MCP3202) ve VCC_DIG (16 KTM + MUX_D), her biri: 3V3 → AO3401A P-MOSFET (kapı XIAO pininden, 100k pull-up ile varsayılan KAPALI) → ölçüm jumper'ı (2 pin başlık, ampermetre için) paralelinde 0R köprü (DNP değil, kesilebilir) → hat. VCC_DIG'de ek 10R şönt + 2 pin test noktası (µA ölçümü için).
- XIAO pinleri (11 GPIO): D0..D3 = S0..S3 · D4 = DIG_OUT · D5 = ANA_EN_N · D6 = DIG_EN_N · D7 = MCP3202 /CS · D8 = SCK · D9 = MISO (MCP DOUT) · D10 = MOSI (MCP DIN). (D8/D9/D10 XIAO'nun SPI pinleri.)
- DRV5055 çıkışında 1 nF (ön yüz değil arka yüz, isteğe bağlı DNP) ve VCC'de 100 nF.

## Firmware
- ESP-IDF 5.4+, hedef esp32s3, `v2/firmware/ktm_deney_4x4/`. Eski `firmware/c6_alan_olcum/` (mux+MCP3202+web) temel alınabilir.
