"""(KiCad Python) 1,5 A şarj deneme kartı yerleşimi: 72 × 50 mm, 4 katman (ana kartla aynı yığın), tüm parçalar üst yüzde.
Özel kütüphaneli ayak izleri (CH585, BQ25300, RT9080, kristaller, L2) ana karttan kopyalanır; diğerleri KiCad standart kütüphanesinden.
Rota yok. Şema eşleşmesi: footprint yolu = /<sembol uuid>. Çalıştırma: <KiCad python> uretici/yerlesim.py  (PCB'nin ÜZERİNE YAZAR)"""
import pcbnew, json, os, shutil
PRJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FPL = "/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints"
ANA = pcbnew.LoadBoard(os.path.normpath(os.path.join(PRJ, "..", "kicad_v2", "macropad.kicad_pcb")))
ANAFP = {f.GetReference(): f for f in ANA.GetFootprints()}
E = json.load(open(f"{PRJ}/uretici/esleme.json"))
SHEET, PARCA = E["sheet"], E["parcalar"]
mm = pcbnew.FromMM; V = lambda x, y: pcbnew.VECTOR2I(mm(x), mm(y))
PCB = f"{PRJ}/sarj_1p5a.kicad_pcb"
b = pcbnew.NewBoard(PCB)
b.SetCopperLayerCount(4)
ds = b.GetDesignSettings(); ds.m_TrackMinWidth = mm(0.1); ds.m_MinClearance = mm(0.1)
netler = {}
def net(ad):
    if ad not in netler:
        n = pcbnew.NETINFO_ITEM(b, ad if ad in ("GND",) else "/" + ad); b.Add(n); netler[ad] = n
    return netler[ad]
TUT = []
def net_ham(ad):
    n = pcbnew.NETINFO_ITEM(b, ad); b.Add(n); return n
def koy(ref, x, y, aci=0):
    d = PARCA[ref]; lib, ad = d["fp"].split(":")
    if os.path.exists(f"{FPL}/{lib}.pretty/{ad}.kicad_mod"):
        f = pcbnew.FootprintLoad(f"{FPL}/{lib}.pretty", ad)
    else:
        f = pcbnew.Cast_to_FOOTPRINT(ANAFP[ref].Duplicate(False))
        if f.IsFlipped(): f.Flip(f.GetPosition(), pcbnew.FLIP_DIRECTION_LEFT_RIGHT)
    f.SetFPID(pcbnew.LIB_ID(lib, ad)); f.SetParent(b); b.Add(f); TUT.append(f)
    f.SetReference(ref); f.SetValue(d["deger"]); f.SetPath(pcbnew.KIID_PATH(f"/{d['uuid']}"))
    f.SetPosition(V(x, y)); f.SetOrientationDegrees(aci)
    if d.get("dnp"):
        try: f.SetDNP(True)
        except Exception: pass
    for fld in list(f.GetFields()):
        if fld.GetName() in ("Datasheet", "Description"): fld.SetText("")
        if fld.GetName() in ("LCSC", "MPN") and fld.GetName() not in d.get("ek", {}): f.RemoveField(fld.GetName()) if hasattr(f, "RemoveField") else fld.SetText("")
    for k, v in d.get("ek", {}).items():
        mevcut = [fl for fl in f.GetFields() if fl.GetName() == k]
        if mevcut: mevcut[0].SetText(v)
        else:
            nf = pcbnew.PCB_FIELD(f, f.GetNextFieldOrdinal(), k); nf.SetText(v); nf.SetVisible(False); f.Add(nf)
    for p in f.Pads():
        no = p.GetNumber()
        if no not in d["netler"]: continue
        n = d["netler"][no]
        if n: p.SetNet(net(n))
        else:
            ad = d["pin_ad"].get(no, "").replace("/", "{slash}")
            p.SetNet(netler.setdefault(f"nc_{ref}_{no}", None) or net_ham(f"unconnected-({ref}-{ad}-Pad{no})"))
    return f
def delik(x, y):
    f = pcbnew.FootprintLoad(f"{FPL}/MountingHole.pretty", "MountingHole_3.2mm_M3"); f.SetParent(b); b.Add(f); TUT.append(f)
    f.SetPosition(V(x, y)); f.SetReference(f"H{len([t for t in TUT if t.GetReference().startswith('H')])}")
    try: f.SetBoardOnly(True); f.SetExcludedFromBOM(True)
    except Exception: pass

W, H = 72.0, 50.0
# --- 1) USB-C girişi (sol kenar)
koy("J2", 3.6, 25.0, 270)
koy("U31", 12.0, 25.0, 90)
koy("R21", 9.5, 17.5, 90); koy("R52", 12.0, 17.5, 90)
koy("R22", 9.5, 32.5, 90); koy("R53", 12.0, 32.5, 90)
koy("C12", 16.0, 21.0, 90); koy("R51", 16.0, 29.0, 90)
koy("R49", 8.0, 41.0, 90); koy("R50", 10.0, 41.0, 90); koy("C57", 12.0, 41.0, 90)
koy("TP1", 8.0, 5.0); koy("TP2", 12.0, 5.0); koy("TP3", 16.0, 5.0)
# --- 2) BQ25300 (orta sol)
koy("Z1", 23.0, 25.0, 0)
koy("C16", 23.0, 19.5, 0); koy("C14", 19.0, 25.0, 90); koy("C13", 27.0, 20.5, 90)
koy("L2", 31.0, 25.0, 0)
koy("C15", 36.0, 21.5, 90); koy("C19", 36.0, 28.5, 90)
koy("R34", 19.0, 29.5, 90); koy("R66", 21.5, 30.5, 90)
koy("R33", 20.0, 12.0, 0); koy("D7", 24.0, 12.0, 0); koy("D12", 28.0, 12.0, 180)
# ICHG kademeleri
koy("R29", 24.5, 32.0, 0); koy("R54", 24.5, 34.5, 0); koy("R55", 24.5, 37.0, 0)
koy("Q7", 29.0, 34.5, 270); koy("Q8", 29.0, 38.5, 270)
koy("R56", 32.5, 34.5, 90); koy("R57", 32.5, 38.5, 90)
koy("TP4", 21.0, 36.5); koy("TP5", 17.0, 37.0)
# NTC
koy("R32", 17.0, 33.0, 90); koy("R31", 17.0, 41.0, 90)
koy("J3", 21.0, 45.5, 0)
# --- 3) Pil girişi ve koruma (alt orta)
koy("J1", 40.0, 45.5, 0)
koy("U32", 41.0, 37.5, 0); koy("R27", 37.5, 36.0, 90); koy("C11", 37.5, 39.5, 90); koy("R28", 44.5, 31.5, 0)
koy("Q3", 47.0, 35.5, 0); koy("Q4", 47.0, 39.5, 0)
koy("R47", 50.0, 37.0, 90); koy("R48", 52.0, 37.0, 90); koy("C56", 54.0, 37.0, 90)
koy("TP6", 34.0, 44.0); koy("TP7", 52.0, 45.0)
# --- 4) Güç yolu ve 3,3 V (üst orta)
koy("Q5", 40.0, 19.0, 0); koy("D13", 40.0, 13.0, 0)
koy("C32", 44.0, 12.0, 90); koy("C58", 44.0, 18.5, 90)
koy("U36", 48.5, 15.0, 0)
koy("C33", 53.0, 12.0, 90); koy("C52", 53.0, 18.0, 90)
koy("TP8", 56.0, 6.0)
# --- 5) CH585M (sağ)
koy("U1", 60.0, 28.0, 0)
koy("L4", 54.0, 23.0, 90); koy("C49", 51.5, 23.0, 90); koy("C50", 54.0, 28.0, 90)
koy("C51", 54.0, 32.0, 90); koy("C53", 59.0, 22.0, 0); koy("C6", 62.5, 22.0, 0); koy("C7", 66.0, 25.0, 90)
koy("X2", 65.0, 35.5, 45); koy("X1", 67.5, 30.5, 90)
koy("C8", 61.0, 35.0, 0); koy("SW3", 60.0, 44.0, 0); koy("SW1", 66.0, 40.5, 0)
koy("J4", 69.0, 10.0, 0)
koy("R58", 61.0, 9.0, 0); koy("D14", 64.5, 9.0, 0)
# delikler ve kenar
for x, y in ((3.5, 3.5), (W - 3.5, 3.5), (3.5, H - 3.5), (W - 3.5, H - 3.5)): delik(x, y)
e = pcbnew.PCB_SHAPE(b, pcbnew.SHAPE_T_RECTANGLE); e.SetLayer(pcbnew.Edge_Cuts); e.SetWidth(mm(0.1))
e.SetStart(V(0, 0)); e.SetEnd(V(W, H)); b.Add(e)
pro = f"{PRJ}/sarj_1p5a.kicad_pro"; shutil.copy(pro, pro + ".tmp")
pcbnew.SaveBoard(PCB, b)
shutil.move(pro + ".tmp", pro)
print("kaydedildi", len(TUT), "ayak izi")
