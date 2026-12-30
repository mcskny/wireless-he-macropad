# Fusion için kasa tasarım paketi

## Dosyalar
| Dosya | Ne | Fusion'da |
|---|---|---|
| `klavye_karti.step` | **Sadece klavye kartı** (dongle ve mouse bite yok), parçalarıyla, 17.11.2026 son KiCad kaydından | Insert → Insert Mesh/CAD → Upload; ya da Dosya → Aç |
| `kart_J4_altta.step` | Astra'nın kullandığı kart montajı (J4 alt yüze çevrilmiş) | Referans |
| `kart_kenar_ve_parcalar.dxf` | Kart dış hattı (Edge.Cuts) + parça çizimleri (F.Fab), mm | Sketch → Insert DXF |
| `referans_plate_astra.dxf` | Astra'nın plate'i (12 × 14 mm kesik, Reset U çentiği) | İstersen başlangıç |

**Orijin:** `klavye_karti.step`'te (0,0) = klavye kartının **sol alt köşesi** (Edge.Cuts), +X sağa, +Y yukarı (USB-C tarafı), Z=0 kartın alt yüzü, kart üstü Z=1,6.

**Eksik 3D modeller (STEP'te yok):** 12 Geon Raptor HE switch + SW2 (MX), 12 SK6812MINI, U1/U40 QFN, Z1. Switch için GrabCAD/Gateron'dan bir MX/HE switch STEP'i indirip kesik merkezlerine yerleştir.

## Kart
- Klavye kartı **65,0 × 100,2 × 1,6 mm**. **Vida deliği yok** → kart kenarlardan (tutma dudağı/klips) tutulmalı. Kenarlarda en az ~1,4 mm basılabilecek bakırsız şerit var (Astra `PCB_LEDGE = 1.4`).
- Alt yüzde parça var: **USB-C (J2) alt yüzde**, üst kenarda (x≈26,5, y≈95,9; ağız +Y'ye bakıyor); J1 pil konnektörü (x≈61,8, y≈6,7); J3 enkoder konnektörü (x≈61,7, y≈71,6); RT9080, R'ler vb. Alt kapakla en az 0,5 mm boşluk bırak.

## Konumlar (kart sol alt köşeye göre, mm)
| Ne | X | Y | Not |
|---|---|---|---|
| Switch merkezleri, sütunlar | 12,1 / 31,2 / 50,3 | | aralık ~19,1 |
| Switch merkezleri, satırlar | | 9,6 / 28,7 / 47,8 / 66,9 | (alttan üste) |
| SW2 (katman tuşu, MX) | 14,7 | 95,5 | plate'te yok; kapakta 14 mm delik/tutucu |
| Boot (SW1) | 61,9 | 82,6 | iğne deliği ~Ø1,5 |
| Reset (SW3) | 61,9 | 78,9 | iğne deliği ~Ø2; plate kenarına çok yakın |
| J4 debug başlığı (5 pin, 2,54 mm) | 1,9 | 80,4 | dikey; üstten takılırsa plate'e çarpar → alttan tak ya da plate'te boşluk |
| PCB anteni (AE1) | ~46–65 | ~89–100 | sağ üst köşe: üstüne/yanına metal koyma, plate buraya uzanmasın |
| USB-C (J2) | 26,5 | 95,9 | alt yüz, kenara hizalı |

Tam liste: `../../hardware/production/konumlar_tum.csv` (KiCad koordinatı; dönüşüm X = x − 68,604, Y = 163,03 − y).

## Ölçerek bulunan sınırlar (Astra)
- Tuş kapağı ~18,0 ± 0,2 mm → kapak ile duvar arası **≥ 1,5 mm** (14 mm kesik kenarından duvara ≥ 3,6 mm).
- Plate alt yüzü kart üstünden **~3,5 mm** yukarıda (switch belirler; gerçek switch ile teyit et). Plate 1,5 mm Al.
- Switch plate üstünde ~4,8 mm, kapak tabanı ~5 mm, kapak yüksekliği ~6 mm (Splite).
- Duvar ≥ 2 mm, taban ≥ 1,6 mm; vida için M2 heat insert kullanıldı.
- 18650 pil kart dışında, kasanın içinde ayrı yatakta; J1'e kabloyla bağlanır.
