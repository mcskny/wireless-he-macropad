# Switch plakası: DXF (yalnız LINE + ARC, kapalı konturlar, mm) + STEP (build123d) + kendi denetimi.
# Çalıştır: python3 plaka_dxf.py   (ezdxf, isteğe bağlı build123d gerekir)
# Koordinat: kart koordinatı (0,0 = kartın sol alt köşesi). Plaka dış hattı parametreler.json'dan okunur.
import json, math, os
import ezdxf
HERE = os.path.dirname(os.path.abspath(__file__))
P = json.load(open(os.path.join(HERE, "parametreler.json")))
X0, Y0, X1, Y1, R = P["plate"]
T = 1.5
CUT, CR = 14.0, 0.3
MX = {"MX1": (50.316, 66.897), "MX2": (31.216, 66.824), "MX3": (12.164, 66.901),
      "MX4": (50.276, 47.797), "MX5": (31.176, 47.824), "MX6": (12.116, 47.797),
      "MX7": (50.316, 28.697), "MX8": (31.196, 28.73), "MX9": (12.116, 28.697),
      "MX10": (50.316, 9.597), "MX11": (31.196, 9.624), "MX12": (12.116, 9.597)}

def rrect_entities(x0, y0, x1, y1, r):
    """Köşeleri r yarıçaplı dikdörtgen: 4 LINE + 4 ARC (CCW)."""
    L = [((x0 + r, y0), (x1 - r, y0)), ((x1, y0 + r), (x1, y1 - r)), ((x1 - r, y1), (x0 + r, y1)), ((x0, y1 - r), (x0, y0 + r))]
    A = [((x1 - r, y0 + r), 270, 360), ((x1 - r, y1 - r), 0, 90), ((x0 + r, y1 - r), 90, 180), ((x0 + r, y0 + r), 180, 270)]
    return L, A

doc = ezdxf.new("R2000"); doc.units = ezdxf.units.MM
doc.header["$INSUNITS"] = 4; doc.header["$MEASUREMENT"] = 1
msp = doc.modelspace()
doc.layers.add("DIS_HAT", color=7); doc.layers.add("KESIKLER", color=1)
contours = []
def add(x0, y0, x1, y1, r, layer):
    L, A = rrect_entities(x0, y0, x1, y1, r)
    for a, b in L: msp.add_line(a, b, dxfattribs={"layer": layer})
    for c, s, e in A: msp.add_arc(c, r, s, e, dxfattribs={"layer": layer})
    contours.append((x0, y0, x1, y1, r))
add(X0, Y0, X1, Y1, R, "DIS_HAT")
for n, (x, y) in MX.items():
    add(x - CUT / 2, y - CUT / 2, x + CUT / 2, y + CUT / 2, CR, "KESIKLER")
dxf_path = os.path.join(HERE, "switch_plate.dxf")
doc.saveas(dxf_path)

# ---- bağımsız denetim: dosyayı yeniden oku, varlık türleri, uç noktaların kapanması
d2 = ezdxf.readfile(dxf_path)
types = sorted({e.dxftype() for e in d2.modelspace()})
pts = []
for e in d2.modelspace():
    if e.dxftype() == "LINE": pts += [tuple(e.dxf.start)[:2], tuple(e.dxf.end)[:2]]
    else:
        c = e.dxf.center; r = e.dxf.radius
        for a in (e.dxf.start_angle, e.dxf.end_angle):
            pts.append((c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a))))
from collections import Counter
key = lambda p: (round(p[0], 4), round(p[1], 4))
cnt = Counter(key(p) for p in pts)
open_ends = [k for k, v in cnt.items() if v % 2]
# kesikler arası en ince köprü ve dış hatta mesafe
cuts = [(x - 7, y - 7, x + 7, y + 7) for x, y in MX.values()]
web = min(min(abs(a[0] - b[2]), abs(b[0] - a[2])) if abs(a[1] - b[1]) < 1 else min(abs(a[1] - b[3]), abs(b[1] - a[3]))
          for i, a in enumerate(cuts) for b in cuts[i + 1:] if (abs(a[1] - b[1]) < 1 or abs(a[0] - b[0]) < 1))
edge = min(min(c[0] - X0, X1 - c[2], c[1] - Y0, Y1 - c[3]) for c in cuts)
rep = dict(dosya="switch_plate.dxf", varlik_turleri=types, kontur_sayisi=len(contours), acik_uc=len(open_ends),
           dis_olcu_mm=[round(X1 - X0, 3), round(Y1 - Y0, 3)], kalinlik_mm=T, kesik="14.00 x 14.00, R0.3",
           kesikler_arasi_en_ince_kopru_mm=round(web, 3), kesik_dis_kenar_min_mm=round(edge, 3),
           koordinat="kart koordinati (0,0 = kart sol alt kosesi); plaka sol alt kosesi = (%.2f, %.2f)" % (X0, Y0))

# ---- STEP (build123d)
try:
    from build123d import BuildPart, BuildSketch, RectangleRounded, Locations, extrude, Mode, export_step, export_stl
    with BuildPart() as bp:
        with BuildSketch():
            with Locations(((X0 + X1) / 2, (Y0 + Y1) / 2)):
                RectangleRounded(X1 - X0, Y1 - Y0, R)
            for x, y in MX.values():
                with Locations((x, y)):
                    RectangleRounded(CUT, CUT, CR, mode=Mode.SUBTRACT)
        extrude(amount=T)
    part = bp.part.moved(__import__("build123d").Location((0, 0, P["Z_S"] * 0 + 5.1)))
    export_step(part, os.path.join(HERE, "switch_plate.step"))
    rep["step"] = "switch_plate.step (Z 5,1–6,6, kart koordinatı)"
    rep["step_hacim_mm3"] = round(part.volume, 2)
except Exception as ex:
    rep["step"] = "uretilemedi: %s" % ex
json.dump(rep, open(os.path.join(HERE, "plaka_dogrulama.json"), "w"), indent=1, ensure_ascii=False)
print(json.dumps(rep, indent=1, ensure_ascii=False))
