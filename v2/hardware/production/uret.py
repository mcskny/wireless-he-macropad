#!/usr/bin/env python3
"""Uretim dosyalarini asil KiCad projesinden yeniden uretir.

Kullanim:  python3 v2/hardware/production/uret.py
Cikti (bu klasore):
  gerber_jlc.zip   -> JLCPCB kart siparisi (4 katman, drill dahil, dolgular yeniden doldurulur)
  jlc_bom.csv      -> JLCPCB dizgi BOM'u (sadece DIZGI listesindeki parcalar)
  jlc_cpl.csv      -> JLCPCB dizgi konum dosyasi
  konumlar_tum.csv -> tum parcalarin konumu
  stencil_jlc.zip  -> el ile lehim icin stencil: dizilen parcalarin pedleri cikarilmis,
                      yerlerine govde boyutunda bosluk penceresi konmus (stencil duz otursun diye)
"""
import csv, os, shutil, subprocess, tempfile, zipfile

OUT = os.path.dirname(os.path.abspath(__file__))
K = os.path.normpath(os.path.join(OUT, "..", "kicad_v2"))
CLI = "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli"
KPY = "/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/3.9/bin/python3"

# JLC'nin dizecegi parcalar: ref -> (deger, kilif, LCSC, CPL aci duzeltmesi, govde g x y mm)
DIZGI = {
    "U1":  ("CH585M", "QFN-48 5x5 0.35mm", "C42381469", 0, (5.0, 5.0)),
    "U40": ("CH585M", "QFN-48 5x5 0.35mm", "C42381469", 0, (5.0, 5.0)),
    "Z1":  ("BQ25300RTER", "WQFN-16 3x3", "C2763848", 0, (3.0, 3.0)),
    "U33": ("TPS61023DRLR", "SOT-563", "C919459", 90, None),  # footprint standarda gore 90 donuk; JLC onizlemede kontrol
    "X1":  ("32.768kHz 12.5pF", "SMD2012-2P", "C7462229", 0, (2.0, 1.2)),
    "X2":  ("32MHz 12pF", "SMD3225-4P", "C55155770", 0, (3.2, 2.5)),
    "X10": ("32MHz 12pF", "SMD3225-4P", "C55155770", 0, (3.2, 2.5)),
}
PAY = 0.25  # stencil penceresi: govde + her yone pay (mm)

STENCIL_PY = r'''
import pcbnew, sys, json
b = pcbnew.LoadBoard(sys.argv[1]); M = pcbnew.FromMM; T = pcbnew.ToMM
dizgi = json.loads(sys.argv[2]); pay = float(sys.argv[3])
for ref, body in dizgi.items():
    f = b.FindFootprintByReference(ref)
    for p in f.Pads():
        ls = p.GetLayerSet(); ls.RemoveLayer(pcbnew.F_Paste); p.SetLayerSet(ls)
    if body:
        w, h = body
        if round(f.GetOrientationDegrees()) % 180 == 90: w, h = h, w
    else:  # govde bilinmiyorsa pedlerden olc
        xs = [p.GetPosition().x for p in f.Pads()]; ys = [p.GetPosition().y for p in f.Pads()]
        w = T(max(xs) - min(xs)) + 0.6; h = T(max(ys) - min(ys)) - 0.2
    c = f.GetPosition()
    r = pcbnew.PCB_SHAPE(b); r.SetShape(pcbnew.SHAPE_T_RECT); r.SetLayer(pcbnew.F_Paste); r.SetFilled(True); r.SetWidth(0)
    r.SetStart(pcbnew.VECTOR2I(c.x - M(w / 2 + pay), c.y - M(h / 2 + pay)))
    r.SetEnd(pcbnew.VECTOR2I(c.x + M(w / 2 + pay), c.y + M(h / 2 + pay)))
    b.Add(r)
# pencere baska parcanin pedine tasmasin
pads = [(f.GetReference(), p) for f in b.GetFootprints() for p in f.Pads() if p.IsOnLayer(pcbnew.F_Paste)]
bad = []
for d in b.GetDrawings():
    if d.GetLayer() == pcbnew.F_Paste:
        bb = d.GetBoundingBox()
        bad += [r + "." + p.GetNumber() for r, p in pads if bb.Intersects(p.GetBoundingBox())]
print(json.dumps(bad))
pcbnew.SaveBoard(sys.argv[1], b)
'''


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"HATA: {' '.join(cmd[:4])}...\n{r.stdout}\n{r.stderr}")
    return r.stdout


UC_DONGLE = False  # True: klavye + 3 dongle paneli (panel_yap.py); False: asil kart (klavye + 1 dongle)
PANEL = os.path.join(OUT, "panel")


def panel_yap():
    """asil karttan klavye + 3 dongle panelini uretir (asil proje degismez)"""
    os.makedirs(PANEL, exist_ok=True)
    dst = os.path.join(PANEL, "panel.kicad_pcb")
    print(run([KPY, os.path.join(OUT, "panel_yap.py"), os.path.join(K, "macropad.kicad_pcb"), dst]).strip())
    shutil.copy2(os.path.join(K, "macropad.kicad_pro"), os.path.join(PANEL, "panel.kicad_pro"))
    return dst


def main():
    pcb = panel_yap() if UC_DONGLE else os.path.join(K, "macropad.kicad_pcb")
    kaynak = (lambda f: os.path.join(PANEL, "panel." + f)) if UC_DONGLE else (lambda f: os.path.join(K, "macropad." + f))
    tmp = tempfile.mkdtemp(prefix="uretim_")
    # 1) gerber + drill
    g = os.path.join(tmp, "gerber"); os.makedirs(g)
    run([CLI, "pcb", "export", "gerbers", "--check-zones", "--subtract-soldermask", "--layers",
         "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts", "-o", g + "/", pcb])
    run([CLI, "pcb", "export", "drill", "--format", "excellon", "--excellon-separate-th", "--excellon-units", "mm",
         "-o", g + "/", pcb])
    gz = os.path.join(OUT, "gerber_jlc.zip")
    with zipfile.ZipFile(gz, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(g)): z.write(os.path.join(g, f), f)
    # 2) konumlar + JLC BOM/CPL
    pos = os.path.join(OUT, "konumlar_tum.csv")
    run([CLI, "pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "both", "-o", pos, pcb])
    rows = {r["Ref"]: r for r in csv.DictReader(open(pos))}
    eksik = [r for r in DIZGI if r not in rows]
    if eksik: raise SystemExit(f"HATA: kartta bulunamayan dizgi parcalari: {eksik}")
    with open(os.path.join(OUT, "jlc_cpl.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for ref in sorted(DIZGI):
            r = rows[ref]; rot = (float(r["Rot"]) + DIZGI[ref][3]) % 360
            w.writerow([ref, f"{float(r['PosX']):.4f}mm", f"{float(r['PosY']):.4f}mm",
                        "Top" if r["Side"] == "top" else "Bottom", f"{rot:g}"])
    grp = {}
    for ref, (val, fp, lc, _, _) in DIZGI.items(): grp.setdefault((val, fp, lc), []).append(ref)
    with open(os.path.join(OUT, "jlc_bom.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (val, fp, lc), refs in grp.items(): w.writerow([val, ",".join(sorted(refs)), fp, lc])
    # 3) stencil
    s = os.path.join(tmp, "stencil"); os.makedirs(s)
    for f in ("kicad_pcb", "kicad_pro", "kicad_dru"):
        shutil.copy2(kaynak(f), os.path.join(s, "macropad." + f))
    import json
    sp = os.path.join(tmp, "stencil.py"); open(sp, "w").write(STENCIL_PY)
    out = run([KPY, sp, os.path.join(s, "macropad.kicad_pcb"),
               json.dumps({r: v[4] for r, v in DIZGI.items()}), str(PAY)])
    bad = json.loads([l for l in out.splitlines() if l.startswith("[")][-1])
    if bad: raise SystemExit(f"HATA: stencil penceresi baska pedlere tasiyor: {bad}")
    shutil.copy2(kaynak("kicad_pro"), os.path.join(s, "macropad.kicad_pro"))
    sg = os.path.join(s, "g"); os.makedirs(sg)
    run([CLI, "pcb", "export", "gerbers", "--layers", "F.Paste,B.Paste,Edge.Cuts", "-o", sg + "/",
         os.path.join(s, "macropad.kicad_pcb")])
    ad = {"F_Paste": "stencil_ust_F_Paste.gtp", "B_Paste": "stencil_alt_B_Paste.gbp", "Edge_Cuts": "kart_kenari_Edge_Cuts.gm1"}
    sz = os.path.join(OUT, "stencil_jlc.zip")
    with zipfile.ZipFile(sz, "w", zipfile.ZIP_DEFLATED) as z:
        for f in os.listdir(sg):
            for k, v in ad.items():
                if k in f: z.write(os.path.join(sg, f), v)
    # 4) dizgici paketi (Turkiye'de dizgi): tam Gerber, tam stencil, konum, montaj cizimleri
    dz = os.path.join(OUT, "dizgici")
    shutil.copy2(gz, os.path.join(dz, "gerber.zip"))
    st = os.path.join(tmp, "st"); os.makedirs(st)
    run([CLI, "pcb", "export", "gerbers", "--layers", "F.Paste,B.Paste,Edge.Cuts", "-o", st + "/", pcb])
    ad2 = {"F_Paste": "stencil_ust_F_Paste_tam.gtp", "B_Paste": "stencil_alt_B_Paste_tam.gbp", "Edge_Cuts": "kart_kenari_Edge_Cuts.gm1"}
    for zp in (os.path.join(dz, "stencil_tam.zip"), os.path.join(OUT, "stencil_tam.zip")):
        with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
            for f in os.listdir(st):
                for k, v in ad2.items():
                    if k in f: z.write(os.path.join(st, f), v)
    kd = os.path.join(dz, "konum_dizgi.csv")
    dizilecek = [r["Ref"] for r in csv.DictReader(open(kd))]  # liste sabit: hangi parcalar dizilecek
    # U1/U40/X1 footprint'leri KiCad'de THT isaretli; SMD filtresine takilmasinlar
    dizilecek += [r for r in sorted(DIZGI) if r not in dizilecek]
    with open(kd, "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Ref", "Val", "Package", "PosX", "PosY", "Rot", "Side"])
        for ref in dizilecek:
            r = rows[ref]; w.writerow([ref, r["Val"], r["Package"], r["PosX"], r["PosY"], r["Rot"], r["Side"]])
    # 1. kart: dijital sensorler (U2-U13) dizilmez
    ktm = {f"U{i}" for i in range(2, 14)}
    with open(os.path.join(dz, "konum_dizgi_kart1.csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(["Ref", "Val", "Package", "PosX", "PosY", "Rot", "Side"])
        for ref in dizilecek:
            if ref not in ktm: r = rows[ref]; w.writerow([ref, r["Val"], r["Package"], r["PosX"], r["PosY"], r["Rot"], r["Side"]])
    # sema her seferinde guncel semadan
    run([CLI, "sch", "export", "pdf", "-o", os.path.join(dz, "sema.pdf"), os.path.join(K, "macropad.kicad_sch")])
    # parca listesi kartla uyusuyor mu
    bom = {}
    for r in list(csv.reader(open(os.path.join(dz, "BOM_dizgici.csv"), encoding="utf-8")))[1:]:
        for x in r[0].split(","): bom[x.strip()] = r[1]
    fark = [x for x in dizilecek if x not in bom]
    r29 = rows["R29"]["Val"]
    if fark or bom.get("R29", "").lower() != r29.lower(): raise SystemExit(f"HATA: BOM_dizgici.csv eski. Eksik: {fark}; R29 BOM {bom.get('R29')} / kart {r29}")
    for side, lay, extra in (("ust", "F.Fab,F.Silkscreen,Edge.Cuts", []), ("alt", "B.Fab,B.Silkscreen,Edge.Cuts", ["--mirror"])):
        run([CLI, "pcb", "export", "pdf", "--layers", lay, "--mode-single", "--black-and-white", "--sketch-pads-on-fab-layers", "--crossout-DNP-footprints-on-fab-layers", *extra,
             "-o", os.path.join(dz, f"montaj_{side}.pdf"), pcb])
    zp = os.path.join(OUT, "dizgici_paketi.zip")
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(dz)): z.write(os.path.join(dz, f), os.path.join("dizgici", f))
    shutil.rmtree(tmp, ignore_errors=True)
    print("tamam:", gz, sz, os.path.join(OUT, "jlc_bom.csv"), os.path.join(OUT, "jlc_cpl.csv"))
    print(open(os.path.join(OUT, "jlc_cpl.csv")).read())


if __name__ == "__main__":
    main()
