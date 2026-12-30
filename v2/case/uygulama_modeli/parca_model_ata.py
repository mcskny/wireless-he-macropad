"""Geçici PCB kopyasında 3D modeli eksik parçalara model atar (yalnız görsel; asıl PCB değişmez).
KiCad standart kütüphanesinden en yakın kılıf kullanılır. 'temsili' = birebir parça modeli değil (doğrulanmadı)."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
KICAD_LIB = os.path.normpath(os.path.join(HERE, "..", "..", "hardware", "kicad_lib"))
L = "/Applications/KiCad/KiCad.app/Contents/SharedSupport/3dmodels"
# ref: (model yolu, offset mm, ölçek, dönüş derece)
MODEL = {
    "U1":  (f"{KICAD_LIB}/ch585.3dshapes/QFN-48_L5.0-W5.0-P0.35-TL-EP3.7-1.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),  # CH585M
    "Z1":  (f"{L}/Package_DFN_QFN.3dshapes/WQFN-16-1EP_3x3mm_P0.5mm_EP1.68x1.68mm.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),  # BQ25300 RTE (WQFN-16 3x3)
    "L2":  (f"{L}/Inductor_SMD.3dshapes/L_Bourns-SRN4018.step", (0, 0, 0), (1, 1, 1.67), (0, 0, 0)),          # SRN4030 temsili: SRN4018 boyu 3 mm'ye
    "L3":  (f"{L}/Inductor_SMD.3dshapes/L_1008_2520Metric.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),
    "U29": (f"{L}/Package_SO.3dshapes/TSSOP-16_4.4x5mm_P0.65mm.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),
    "U30": (f"{L}/Package_SO.3dshapes/TSSOP-16_4.4x5mm_P0.65mm.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),
    "U33": (f"{L}/Package_TO_SOT_SMD.3dshapes/SOT-563.step", (0, 0, 0), (1, 1, 1), (0, 0, 90)),
    "U34": (f"{L}/Package_TO_SOT_SMD.3dshapes/SOT-353_SC-70-5.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),
    "U36": (f"{L}/Package_TO_SOT_SMD.3dshapes/SOT-23-5.step", (0, 0, 0), (1, 1, 1), (0, 0, 0)),
    "J1":  (f"{L}/Connector_JST.3dshapes/JST_GH_SM02B-GHS-TB_1x02-1MP_P1.25mm_Horizontal.step", (-0.8, 0, 0), (1, 1, 1), (0, 0, 90)),  # Würth 648102131822 temsili
}
if sys.argv[1:] == ["--refs"]:
    print(",".join(MODEL)); sys.exit()

def blok_sonu(s, i):  # s[i] == '(' -> eşleşen ')' indeksi
    d = 0
    for k in range(i, len(s)):
        if s[k] == '(': d += 1
        elif s[k] == ')':
            d -= 1
            if d == 0: return k
    raise ValueError("parantez")

p = sys.argv[1]; s = open(p, encoding="utf-8").read(); n = 0
for ref, (yol, off, sc, rot) in MODEL.items():
    m = re.search(r'\(property "Reference" "%s"' % re.escape(ref), s)
    if not m: print("YOK", ref); continue
    a = s.rfind("\n\t(footprint ", 0, m.start()) + 1
    b = blok_sonu(s, a)
    fp = s[a:b + 1]
    while True:   # eski model bloklarını sil
        i = fp.find("(model ")
        if i < 0: break
        j = blok_sonu(fp, i); fp = fp[:i] + fp[j + 1:]
    yeni = (f'\t\t(model "{yol}"\n\t\t\t(offset (xyz {off[0]} {off[1]} {off[2]}))\n'
            f'\t\t\t(scale (xyz {sc[0]} {sc[1]} {sc[2]}))\n\t\t\t(rotate (xyz {rot[0]} {rot[1]} {rot[2]}))\n\t\t)\n\t')
    fp = fp[:-1].rstrip() + "\n" + yeni + ")"
    s = s[:a] + fp + s[b + 1:]; n += 1
open(p, "w", encoding="utf-8").write(s)
print("model atandi:", n)
