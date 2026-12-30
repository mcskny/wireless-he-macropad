"""(KiCad Python) 4×4 deney kartı yerleşimi. Girdi: şema ajanının ürettiği deney4x4.kicad_pcb (netli, park edilmiş)
ve model ajanının yerlesim.json'u. Footprint'leri taşır/döndürür/çevirir, kart kenarını çizer. Yol çizmez.
Çalıştırma: /usr/bin/python3 v2/hardware/ktm_deney_4x4/sema/yerlesim.py
KTM hassas ekseni = SOT-23 1–2 bacak sırası (TASARIM_NOTU §30). Açı tanımı: +X'ten +Y'ye (KiCad ekranı, Y aşağı).
Yerleştirdikten sonra her KTM'de pad1→pad2 doğrultusu ölçülür ve istenen açıyla karşılaştırılır."""
import pcbnew, json, math, os, sys

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB = f"{KOK}/kicad/deney4x4.kicad_pcb"
Y = json.load(open(f"{KOK}/model/yerlesim.json"))["sira"]
mm = pcbnew.FromMM; T = pcbnew.ToMM
V = lambda x, y: pcbnew.VECTOR2I(mm(x), mm(y))

P = 19.05                     # MX adımı
KENAR = 4.0                   # tuş hücresi dışındaki kenar payı
UST = 30.0                    # üst elektronik şerit yüksekliği
GEN = 4 * P + 2 * KENAR
X0 = KENAR + P / 2
Y0 = UST + P / 2
YUK = UST + 4 * P + KENAR

b = pcbnew.LoadBoard(PCB)
F = {f.GetReference(): f for f in b.GetFootprints()}

def koy(ref, x, y, aci=0.0, arka=False):
    f = F[ref]
    if f.IsFlipped() != arka:
        f.Flip(f.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
    f.SetOrientationDegrees(aci)
    f.SetPosition(V(x, y))
    return f

def eksen_acisi(f):
    p = {pd.GetNumber(): pd.GetPosition() for pd in f.Pads()}
    dx, dy = T(p["2"].x - p["1"].x), T(p["2"].y - p["1"].y)
    return math.degrees(math.atan2(dy, dx)) % 180

def ktm_koy(ref, x, y, a, arka):
    """Hassas eksen (pad1→pad2 doğrultusu) a derecede olacak şekilde döndür; 0,5° içinde tutturulur."""
    en_iyi = None
    for aday in [x / 2 for x in range(0, 720)]:
        koy(ref, x, y, aday, arka)
        fark = abs(((eksen_acisi(F[ref]) - a % 180) + 90) % 180 - 90)
        if en_iyi is None or fark < en_iyi[0]:
            en_iyi = (fark, aday)
        if fark < 0.01: break
    koy(ref, x, y, en_iyi[1], arka)
    return en_iyi

def kap_koy(ref, x, y, a, arka):
    """0603: padler yerel X boyunca; uzun eksen a derecede."""
    en_iyi = None
    for aday in (0, 90, 180, 270, -a, 90 - a):
        koy(ref, x, y, aday, arka)
        p = [pd.GetPosition() for pd in F[ref].Pads()]
        ac = math.degrees(math.atan2(T(p[1].y - p[0].y), T(p[1].x - p[0].x))) % 180
        fark = abs(((ac - a % 180) + 90) % 180 - 90)
        if en_iyi is None or fark < en_iyi[0]: en_iyi = (fark, aday)
    koy(ref, x, y, en_iyi[1], arka)

rapor = []
for s in range(4):
    sira = Y[s]; arka = sira["yuz"] == "B"
    for c in range(4):
        k = f"{s+1}{c+1}"
        cx, cy = X0 + c * P, Y0 + s * P
        koy(f"SW{k}", cx, cy)
        koy(f"UA{k}", cx, cy, 0)                     # analog, ön, merkez (eski kartla aynı yön)
        koy(f"CA{k}", cx - 3.0, cy, 270)             # analog dekuplaj, ön; pad1 (VCC) üstte, DRV pin1 tarafında
        koy(f"CF{k}", cx + 2.6, cy, 90, arka=True)   # analog çıkış 1 nF (DNP), arka
        fark, aci = ktm_koy(f"UD{k}", cx + sira["dx"], cy + sira["dy"], sira["aci_derece"], arka)
        d = sira["dekuplaj"]
        kap_koy(f"CD{k}", cx + d["dx"], cy + d["dy"], d["aci_derece"], arka)
        rapor.append((f"UD{k}", "B" if arka else "F", sira["dx"], sira["dy"], sira["aci_derece"], aci, round(fark, 2)))

# --- üst elektronik şerit
xm = GEN / 2
u1 = koy("U1", xm, 14.0, 0)
bb = u1.GetBoundingBox(False)
koy("U1", xm, 14.0 - (T(bb.GetTop()) - 0.8))            # XIAO üst kenara (USB-C dışarı bakar)
koy("U2", xm - 21.0, 12.0, 0)                             # analog mux
koy("U4", xm - 21.0, 24.0, 90)                            # MCP3202
koy("U3", xm + 21.0, 12.0, 0)                             # dijital mux
for ref, x, y, a in (("C3", xm - 25.5, 7.0, 0), ("C4", xm + 25.5, 7.0, 0), ("C5", xm - 26.0, 24.0, 90),
                     ("R6", xm - 14.5, 22.0, 90), ("R7", xm - 14.5, 26.5, 90)):
    koy(ref, x, y, a)
# sol: analog hat anahtarı ve ölçümü, sağ: dijital
koy("Q1", 6.5, 9.0, 0);  koy("R1", 11.5, 6.0, 0);  koy("JP1", 6.0, 18.0, 90); koy("R3", 12.5, 18.0, 90); koy("C1", 9.5, 25.5, 0)
koy("Q2", GEN - 6.5, 9.0, 0); koy("R2", GEN - 11.5, 6.0, 0); koy("JP2", GEN - 6.0, 18.0, 90); koy("R4", GEN - 12.5, 18.0, 90)
koy("R5", GEN - 14.0, 21.0, 90); koy("TP1", GEN - 14.0, 26.0); koy("TP2", GEN - 9.0, 26.0); koy("C2", GEN - 4.5, 21.5, 90)
# montaj delikleri: köşeler
for ref, x, y in (("H1", 3.2, 3.2), ("H2", GEN - 3.2, 3.2), ("H3", 3.2, YUK - 3.2), ("H4", GEN - 3.2, YUK - 3.2)):
    koy(ref, x, y)

# plaka için tuş bölgesinin üst köşelerinde iki ek M3 (yalnız kart, şemada yok)
for ref in ("H5", "H6"):
    if ref in F: b.Remove(F.pop(ref))
for ref, x in (("H5", 3.2), ("H6", GEN - 3.2)):
    f = pcbnew.FootprintLoad("/usr/share/kicad/footprints/MountingHole.pretty", "MountingHole_3.2mm_M3")
    f.SetFPID(pcbnew.LIB_ID("MountingHole", "MountingHole_3.2mm_M3")); f.SetReference(ref); f.SetValue("M3 plaka")
    f.SetBoardOnly(True); f.SetExcludedFromBOM(True); f.SetExcludedFromPosFiles(True)
    b.Add(f); f.SetPosition(V(x, UST + 0.6)); F[ref] = f

# --- kart kenarı (eski kenarları sil)
for d in list(b.GetDrawings()):
    if d.GetLayer() == pcbnew.Edge_Cuts: b.Remove(d)
e = pcbnew.PCB_SHAPE(b, pcbnew.SHAPE_T_RECTANGLE); e.SetLayer(pcbnew.Edge_Cuts); e.SetWidth(mm(0.1))
e.SetStart(V(0, 0)); e.SetEnd(V(GEN, YUK)); b.Add(e)
for t in list(b.GetTracks()): b.Remove(t)
for z in list(b.Zones()): b.Remove(z)

pro = open(PCB.replace(".kicad_pcb", ".kicad_pro")).read()
pcbnew.SaveBoard(PCB, b)
open(PCB.replace(".kicad_pcb", ".kicad_pro"), "w").write(pro)   # SaveBoard .kicad_pro'yu ezer
print(f"kart {GEN:.2f} × {YUK:.2f} mm")
for r in rapor: print("%s %s dx=%+.1f dy=%+.1f eksen=%.1f° → fp açısı %.1f° (sapma %.2f°)" % r)
