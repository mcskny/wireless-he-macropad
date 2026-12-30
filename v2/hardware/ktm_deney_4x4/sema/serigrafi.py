"""(KiCad Python) Serigrafi düzeni: küçük parçaların referanslarını gizler (Fab katmanında kalır), sıra etiketleri ve
kart başlığı ekler. Bakıra dokunmaz (yalnız metin), rota sonrası güvenle çalışır. Çalıştırma: /usr/bin/python3 sema/serigrafi.py"""
import pcbnew, os, json

KOK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCB = f"{KOK}/kicad/deney4x4.kicad_pcb"
Y = json.load(open(f"{KOK}/model/yerlesim.json"))["sira"]
mm = pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(mm(x), mm(y))
pro = open(PCB.replace(".kicad_pcb", ".kicad_pro")).read()
b = pcbnew.LoadBoard(PCB)

GORUNUR = ("U1", "U2", "U3", "U4", "JP1", "JP2", "TP1", "TP2", "Q1", "Q2")
gizli = 0
for f in b.GetFootprints():          # küçük parça referansları gizlenir; tuş adları aşağıda ayrı metin (K11…K44)
    if f.GetReference() not in GORUNUR:
        f.Reference().SetVisible(False); gizli += 1

# eski eklenmiş metinleri sil (yeniden çalıştırılabilir olsun)
for d in list(b.GetDrawings()):
    if isinstance(d, pcbnew.PCB_TEXT) and d.GetText().startswith(("S1 ", "S2 ", "S3 ", "S4 ", "KTM 4x4", "K1", "K2", "K3", "K4")):
        b.Remove(d)

def metin(s, x, y, boy=1.0, aci=0, lay=pcbnew.F_SilkS, kalin=0.15):
    t = pcbnew.PCB_TEXT(b); t.SetText(s); t.SetPosition(V(x, y)); t.SetLayer(lay)
    t.SetTextSize(V(boy, boy)); t.SetTextThickness(mm(kalin)); t.SetTextAngleDegrees(aci)
    if lay == pcbnew.B_SilkS: t.SetMirrored(True)
    b.Add(t)

P, KENAR, UST = 19.05, 4.0, 30.0
X0, Y0 = KENAR + P / 2, UST + P / 2
for s in range(4):
    sr = Y[s]; yuz = "on" if sr["yuz"] == "F" else "arka"
    metin(f"S{s+1} {yuz} {sr['dx']:+.1f},{sr['dy']:+.1f} {sr['aci_derece']:g}°", 1.9, Y0 + s * P, 0.9, 90)
    for c in range(4):
        metin(f"K{s+1}{c+1}", X0 + c * P, Y0 + s * P + 8.2, 1.0)   # switch gövdesinin hemen altı
metin("KTM 4x4 yerlesim deneyi v1 · 2026-11-29", 42.1, 108.4, 1.0, 0, pcbnew.F_SilkS)
metin("KTM 4x4 yerlesim deneyi v1", 42.1, 108.4, 1.2, 0, pcbnew.B_SilkS)
pcbnew.SaveBoard(PCB, b)
open(PCB.replace(".kicad_pcb", ".kicad_pro"), "w").write(pro)
print("gizlenen referans", gizli)
