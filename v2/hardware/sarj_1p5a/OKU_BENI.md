# 1,5 A şarj deneme kartı (ayrı KiCad projesi)

Ana karttan (macropad v2) bağımsız deneme projesi: USB-C girişi + BQ25300 + 18650 pil girişi + CH585M.
Parçalar ve pin atamaları ana kartla aynı; deneme sonucu ana karta (Rev 2.2) aktarılmak üzere.

- Şema: `sarj_1p5a.kicad_sch` (üretici: `python3 uretici/uret_sema.py` — şemanın ÜZERİNE YAZAR). PDF/PNG: `sarj_1p5a_sema.*`.
- PCB: `sarj_1p5a.kicad_pcb` — **yalnız yerleşim** (72 × 50 mm, 4 katman, tüm parçalar üstte, 4 × M3 delik). Üretici: `<KiCad python> uretici/yerlesim.py` (PCB'nin ÜZERİNE YAZAR; rota çizildikten sonra çalıştırma). Özel ayak izleri (U1, Z1, U36, X1, X2, L2) ana karttan kopyalanır. DRC: 0 hata, parity 0, avlu çakışması yok; 162 bağlantısız (rota yok); 49 serigrafi uyarısı. Görüntü `sarj_1p5a_yerlesim.png`.

## Ana karttan farklar
| Konu | Ana kart | Bu kart |
|---|---|---|
| Şarj akımı | R29 53,6 k → 0,75 A sabit | R29 100 k (0,40 A) + R54 115 k/Q7 + R55 53,6 k/Q8 (2N7002, GPIO ICHG_A=PB21, ICHG_B=PB20) → 0,40 / 0,75 / 1,15 / 1,50 A |
| USB kaynak algılama | CC1/CC2 yalnız 5,1 k | CC1/CC2 → 1 k → ADC (PA4/A0, PA5/A1). Kural: >1,23 V (3 A) → 1,50 A; 0,66–1,23 V (1,5 A) → 1,15 A (yalnız Q8); <0,66 V (500/900 mA) → 0,40 A; 0,75 A (yalnız Q7) ısı/yedek kademesi |
| Pil girişi | Würth 648102131822 (1 A) | JST-XH 2 pin (3 A) |
| NTC | TH1 DNP, TS sabit REGN/2 | J3 (JST-PH) ile pil üstü 10 k 103AT; R31 DNP, R32 10 k (TS eşikleri **doğrulanmadı**) |
| Durum LED'i | — | D14 (PB19) |

## Doğrulanmadı / yapılacak
- KICHG ±%10 → 1,5 A ayarında en kötü 1,65 A (Molicel M35A maks. 1,7 A). İstenirse R55 = 61,9 k ile 1,4 A.
- BQ25300 TS eşikleri ve NTC bölücü değerleri datasheet'ten hesaplanmalı.
- DW01A'nın şarj yönü aşırı akım eşiği (2× AO3400A ile) 1,5 A'da tetiklenir mi — datasheet.
- PCB çiziminde: batt+/batt−/Q3-Q4 arası/VBUS/SW izleri ≥ 0,6 mm, Z1 termal ped via'ları.
- ERC: 4 "pin_not_driven" hatası kristal sembollerinin pin tipinden (ana kartta da aynı); bağlantı hatası değil.
