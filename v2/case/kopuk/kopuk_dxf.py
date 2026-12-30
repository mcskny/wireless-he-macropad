"""Plaka köpüğü (plaka–PCB arası) ve pil köpüğü: lazer kesim DXF + 3D model için JSON + önizleme.
Koordinat: kart koordinatı (mm), plaka ile aynı (v2/case/govde/plaka_dxf.py). Ölçüler 'doğrulanmadı' (fiziksel ölçüm yok)."""
import json, os
import ezdxf
from shapely.geometry import box, Polygon, MultiPolygon, Point
from shapely.ops import unary_union
from PIL import Image, ImageDraw

H = os.path.dirname(os.path.abspath(__file__))
P = json.load(open(os.path.join(H, "..", "govde", "parametreler.json")))
X0, Y0, X1, Y1, R = P["plate"]
MX = {"MX1": (50.316, 66.897), "MX2": (31.216, 66.824), "MX3": (12.164, 66.901),
      "MX4": (50.276, 47.797), "MX5": (31.176, 47.824), "MX6": (12.116, 47.797),
      "MX7": (50.316, 28.697), "MX8": (31.196, 28.73), "MX9": (12.116, 28.697),
      "MX10": (50.316, 9.597), "MX11": (31.196, 9.624), "MX12": (12.116, 9.597)}
PLATE_ALT, PCB_UST = 5.1, 1.6          # plaka altı / kart üstü (mm) -> boşluk 3,5 mm (doğrulanmadı)
KENAR_PAY = 0.5                        # köpük dış hattı plakadan 0,5 mm içeride
SW_KESIK = 14.6                        # switch alt gövdesi için (14,0 plaka kesiği + 0,3 pay/yan)
PARCA_PAY = 0.3                        # parça avlusu etrafına pay
EN_INCE = 0.8                          # bundan ince köprüler kesimde kopar -> kaldırılır

def rrect(x0, y0, x1, y1, r):
    return box(x0 + r, y0 + r, x1 - r, y1 - r).buffer(r, quad_segs=8)

dis = rrect(X0 + KENAR_PAY, Y0 + KENAR_PAY, X1 - KENAR_PAY, Y1 - KENAR_PAY, max(R - KENAR_PAY, 0.5))
kesik = [rrect(x - SW_KESIK / 2, y - SW_KESIK / 2, x + SW_KESIK / 2, y + SW_KESIK / 2, 0.5) for x, y in MX.values()]
parcalar = json.load(open(os.path.join(H, "parcalar.json")))
# Parça yükseklikleri (parca_yukseklik.py, 3D modelden). Plaka altındaki SMD parçalar ≤ 1,6 mm: 3,5 mm köpük
# bunların üstünde sıkışır, delik gerekmez -> köpük tek parça kalır. Yalnız yüksek (> 1,8 mm) ya da yüksekliği
# bilinmeyen parçalar (konnektör/başlık, düğme) açılır. NeoPixel ve Hall sensörleri zaten switch boşluğunun içinde.
YUKSEK = 1.8
HY = json.load(open(os.path.join(H, "parca_yukseklik.json"))) if os.path.exists(os.path.join(H, "parca_yukseklik.json")) else {}
def acilacak(p):
    if not p["ref"] or p["ref"].startswith(("MX", "NEO")): return False
    h = HY.get(p["ref"])
    return h is None or h > YUKSEK or p["ref"].startswith(("J", "SW"))
alt = [p for p in parcalar if p.get("yuz", "F") == "F" and acilacak(p)
       and box(p["x0"], p["y0"], p["x1"], p["y1"]).intersects(dis)]
print("PLAKA_ALTI_ACILAN", sorted(p["ref"] for p in alt))
for p in alt:
    kesik.append(box(p["x0"], p["y0"], p["x1"], p["y1"]).buffer(PARCA_PAY, join_style="mitre"))
kopuk = dis.difference(unary_union(kesik))
kopuk = kopuk.buffer(-EN_INCE / 2, join_style="mitre").buffer(EN_INCE / 2, join_style="mitre")  # ince köprüleri at
parcalar_k = [g for g in (kopuk.geoms if isinstance(kopuk, MultiPolygon) else [kopuk]) if g.area > 15.0]   # çok küçük adacıklar montajda kaybolur

# --- alt köpük: alt kapak tabanına serilir (taban üstü z = -9,0), 4 mm; kart altı ile arasında ~5 mm hava kalır.
# Dış hat: kartı taşıyan 1,2 mm kenar şeridinin içi (+0,3 pay); delikler: kart destek ayakları (Ø4 → Ø5) + konnektörler.
KART_X, KART_Y, SERIT = 65.0, 100.0, 1.2
TABAN_UST, ALT_KAL = -9.0, 4.0
a_dis = rrect(SERIT + 0.3, SERIT + 0.3, KART_X - SERIT - 0.3, KART_Y - SERIT - 0.3, 0.5)
a_kesik = [box(p["x0"], p["y0"], p["x1"], p["y1"]).buffer(PARCA_PAY, join_style="mitre")
           for p in parcalar if p.get("yuz") == "B" and p["ref"].startswith("J")
           and box(p["x0"], p["y0"], p["x1"], p["y1"]).intersects(a_dis)]
# Küçük alt yüz parçaları (R/C/entegre, en uzunu 4,3 mm) köpük üstüne (kart altından 5 mm) değmez -> delik yok.
# Yalnız konnektörler (J1 pil, J4 debug: yükseklikleri doğrulanmadı) için delik bırakılır.
a_kesik += [Point(x, y).buffer(2.0 + 0.5) for x, y in P["posts"]]
alt_k = a_dis.difference(unary_union(a_kesik))
alt_k = alt_k.buffer(-EN_INCE / 2, join_style="mitre").buffer(EN_INCE / 2, join_style="mitre")
alt_parca = [g for g in (alt_k.geoms if isinstance(alt_k, MultiPolygon) else [alt_k]) if g.area > 15.0]

# pil köpüğü: 18650 yatağının iki ucuna birer kare ped (65 mm pil yatakta ~3 mm boşlukla durur)
PIL_PED, PIL_KAL = 16.0, 3.0

# --- DXF (yalnız LINE, kapalı konturlar)
def dxf_yaz(ad, poligonlar, notlar):
    doc = ezdxf.new("R2000", setup=False); doc.units = ezdxf.units.MM
    doc.layers.add("KESIM", color=1); msp = doc.modelspace()
    for g in poligonlar:
        for ring in [g.exterior, *g.interiors]:
            c = list(ring.coords)
            for a, b in zip(c, c[1:]):
                msp.add_line(a, b, dxfattribs={"layer": "KESIM"})
    doc.layers.add("NOT", color=3)
    for i, t in enumerate(notlar):
        msp.add_text(t, height=2.0, dxfattribs={"layer": "NOT"}).set_placement((X0, Y0 - 6 - 3.5 * i))
    doc.saveas(os.path.join(H, ad))

dxf_yaz("plaka_kopugu.dxf", parcalar_k, [
    "PLAKA KOPUGU - 3.5 mm PORON/EVA (iletken olmayan), 1 adet",
    "KESIM katmani: dis hat + switch/parca bosluklari. Olcu mm, kart koordinati",
    "Bosluk 3.5 mm dogrulanmadi: siparisten once plaka-PCB arasi olculmeli"])
dxf_yaz("alt_kopuk.dxf", alt_parca, [
    "ALT KOPUK - 4 mm PORON/EVA (iletken olmayan), alt kapak tabanina, 1 takim",
    "KESIM: kart kenar seridinin ici; kart destek ayaklari (9 x O5) + J konnektorleri bos",
    "Kart alti ile taban arasi ~9 mm (3D modelde olculdu, dogrulanmadi)"])
ped = [box(0, 0, PIL_PED, PIL_PED), box(PIL_PED + 5, 0, 2 * PIL_PED + 5, PIL_PED)]
dxf_yaz("pil_kopugu.dxf", ped, ["PIL KOPUGU - 3 mm EVA/PORON, 2 adet 16x16 (18650 yatagi uclari)",
                                 "65 mm pil icin; korumali L69 pilde gerekmez"])

# --- 3D için JSON
json.dump(dict(
    plaka_kopugu=dict(z0=PCB_UST, z1=PLATE_ALT, poligonlar=[
        dict(dis=list(g.exterior.coords)[:-1], delikler=[list(r.coords)[:-1] for r in g.interiors]) for g in parcalar_k]),
    alt_kopuk=dict(z0=TABAN_UST, z1=TABAN_UST + ALT_KAL, poligonlar=[
        dict(dis=list(g.exterior.coords)[:-1], delikler=[list(r.coords)[:-1] for r in g.interiors]) for g in alt_parca]),
    alt_ozet=dict(alan_mm2=round(sum(g.area for g in alt_parca), 1), parca=len(alt_parca),
                  delik=sum(len(g.interiors) for g in alt_parca), atlanan_parca=len(a_kesik) - len(P["posts"])),
    pil_kopugu=dict(ped=PIL_PED, kalinlik=PIL_KAL),
    ozet=dict(alan_mm2=round(sum(g.area for g in parcalar_k), 1), parca=len(parcalar_k),
              delik=sum(len(g.interiors) for g in parcalar_k), atlanan_parca=len(alt))),
    open(os.path.join(H, "kopuk.json"), "w"), indent=0)

# --- önizleme
S = 10; W, Hh = int((X1 - X0) * S) + 40, int((Y1 - Y0) * S) + 40
im = Image.new("RGB", (W, Hh), (240, 240, 236)); d = ImageDraw.Draw(im)
f = lambda x, y: ((x - X0) * S + 20, (Y1 - y) * S + 20)
d.polygon([f(*c) for c in rrect(X0, Y0, X1, Y1, R).exterior.coords], outline=(150, 150, 150))
for g in parcalar_k:
    d.polygon([f(*c) for c in g.exterior.coords], fill=(60, 62, 66))
    for r in g.interiors: d.polygon([f(*c) for c in r.coords], fill=(240, 240, 236))
im.save(os.path.join(H, "onizleme_plaka_kopugu.png"))
W2, H2 = int(KART_X * S) + 40, int(KART_Y * S) + 40
im = Image.new("RGB", (W2, H2), (240, 240, 236)); d = ImageDraw.Draw(im)
f2 = lambda x, y: (x * S + 20, (KART_Y - y) * S + 20)
d.rectangle([f2(0, KART_Y), f2(KART_X, 0)], outline=(150, 150, 150))
for g in alt_parca:
    d.polygon([f2(*c) for c in g.exterior.coords], fill=(60, 62, 66))
    for r in g.interiors: d.polygon([f2(*c) for c in r.coords], fill=(240, 240, 236))
im.save(os.path.join(H, "onizleme_alt_kopuk.png"))
print("ALT_KOPUK", json.load(open(os.path.join(H, "kopuk.json")))["alt_ozet"])
print("PLAKA_KOPUGU", json.load(open(os.path.join(H, "kopuk.json")))["ozet"])
