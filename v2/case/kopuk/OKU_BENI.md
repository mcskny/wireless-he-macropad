# Köpük katmanları (21.11.2026)

Rev 3 kasa için üç köpük. DXF'ler üstten bakış, kart koordinatında. Ölçüler fiziksel parçayla **doğrulanmadı**; sipariş/kesimden önce ölçülmeli.

| Dosya | Ne | Malzeme / kalınlık | Adet |
|---|---|---|---|
| `plaka_kopugu.dxf` | Plaka ile PCB arası (sandwich foam), **tek parça**. Dış hat plakadan 0,5 mm içeride; 12 switch için 14,6 × 14,6 mm boşluk (Hall sensörleri ve NeoPixel bu boşluğun içinde). Plaka altındaki diğer SMD parçalar en fazla 1,6 mm yüksek (3D modelden ölçüldü) → köpük üstlerinde sıkışır, delik yok. Yalnız J4 (debug başlığı) ve SW3 (reset düğmesi, 2 mm) için köşe çentiği. | PORON ya da EVA, **iletken olmayan** (karbon katkılı siyah köpük anten bölgesini bozabilir), 3,5 mm | 1 |
| `alt_kopuk.dxf` | Alt kapak tabanına serilir (taban üstü z = −9,0). Dış hat kartı taşıyan 1,2 mm kenar şeridinin içi (+0,3 mm); delikler: 9 kart destek ayağı (Ø4 → Ø5) + J konnektörleri (J1, J2, J4). Kart altı ile köpük üstü arasında ~5 mm hava kalır; en uzun alt yüz parçası 4,3 mm olduğundan küçük parçalara delik gerekmez. Tek parça. | PORON/EVA, iletken olmayan, 4 mm | 1 |
| `pil_kopugu.dxf` | 18650 yatağının iki ucuna 16 × 16 mm ped (65 mm pil, yatakta ~3 mm boşluk). Korumalı L69 pilde gerekmez. | EVA/PORON, 3 mm | 2 |

- Koordinat: kart koordinatı (mm), `v2/case/fable/switch_plate.dxf` ile aynı; DXF yalnız LINE (KESIM katmanı) + NOT katmanı.
- Varsayımlar: plaka altı z = 5,1, kart üstü z = 1,6 → boşluk 3,5 mm (`v2/case/fable/RAPOR.md` varsayımı); switch alt gövdesi ≤ 14,6 mm.
- Hall ölçümü etkilenmez: switch yüksekliğini plaka belirler, köpük mıknatıs–sensör mesafesini değiştirmez.
- Parça yükseklikleri: `parca_yukseklik.json` (Blender: `v2/case/kopuk/parca_yukseklik.py`, uygulama modelinden); 1,8 mm'den yüksek ya da yüksekliği bilinmeyen parçalar açılır. Kart değişirse önce model, sonra bu betik, sonra köpük yeniden üretilmeli.
- Yeniden üret: `v2/case/kopuk/kopuk_uret.sh` (KiCad'den parça konumları → `parcalar.json` → DXF, `kopuk.json`, `onizleme_plaka_kopugu.png`). Sonra 3D model: `uret_model.py` → `web_glb_sikistir.sh` → USDZ kopyala → `build_app.sh`.
- 3D: `Bottom_Foam` (alt kapak tabanında, sabit), `Plate_Foam` (plaka–PCB arası, patlatılmış görünümde plakanın yarısı kadar kalkar) ve `Battery_Foam_0/1` (pil uçları).
