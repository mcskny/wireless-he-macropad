# Ölçüm / çarpışma doğrulaması.  Blender -b kasa_v2.blend --python dogrula.py
# Çıktı: dogrulama.json + dogrulama.txt (Türkçe özet)
import bpy, bmesh, math, os, sys, json
from mathutils import Vector
from mathutils.bvhtree import BVHTree
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from ortak import *
P = json.load(open(os.path.join(HERE, "parametreler.json")))
O = bpy.data.objects
TOP, BOT, PLATE = O["ust_kapak"], O["alt_kapak"], O["switch_plate"]
KASA = {"ust_kapak": TOP, "alt_kapak": BOT}
C_TMP = coll("_dogrulama_tmp")
res = {"carpisma": [], "olcum": {}, "manifold": {}, "kalinlik": {}, "uyari": []}
lines = []
def log(s): print(s); lines.append(s)

def tmpbox(name, mn, mx, grow=0.0, grow_z=None):
    gz = grow if grow_z is None else grow_z
    return box(name, mn[0] - grow, mx[0] + grow, mn[1] - grow, mx[1] + grow, mn[2] - gz, mx[2] + gz, C_TMP)

def check(a_name, a, b_name, b, limit=0.01):
    v = intersect_volume(a, b)
    ok = v <= limit
    res["carpisma"].append(dict(a=a_name, b=b_name, hacim_mm3=round(v, 4), ok=ok))
    if not ok: log(f"  !! ÇARPIŞMA {a_name} ∩ {b_name} = {v:.3f} mm³")
    return v

# ------------------------------------------------------------------ hacimler
vols = {}
for o in O:
    if o.name.startswith("chk_"): vols[o.name[4:]] = o
# kart (gerçek dış ölçü) ve 0,15 mm büyütülmüş hali (yan boşluk >= 0,15 denetimi; nominal 0,2)
kart = box("kart_kutusu", 0, 65.0, 0, 100.2, 0, 1.6, C_TMP)
kart_g = box("kart_+0.15", -0.15, 65.15, -0.15, 100.35, 0.001, 1.6, C_TMP)
# kart bileşenleri (GLB kutuları + doğrulanmadı zarflar)
bot_parts, top_parts = [], []
for o in bpy.data.collections["KART (dokunma)"].all_objects:
    if o.type != 'MESH': continue
    mn, mx = bbox(o)
    if mx[0] - mn[0] > 60: continue
    if mn[2] < -0.02: bot_parts.append((o.name, mn, mx))
    elif mx[2] > 1.62: top_parts.append((o.name, mn, mx))
bot_parts.append(("J1_zarf", [58.8, 3.7, -5.0], [64.8, 9.7, 0.0]))
bot_parts.append(("SW2_pin_merkez_cikintisi_zarf", [12.116 - 7.0, 90.43 - 7.0, -2.3], [12.116 + 7.0, 100.2, 0.0]))
bot_parts.append(("J4_govde+pin(alttan)", [1.846 - 1.27, 70.27 - 1.27, -8.5], [1.846 + 1.27, 80.43 + 1.27, 0.0]))
top_parts.append(("J4_ust_pin_uclari", [1.846 - 0.4, 70.27 - 0.4, 1.6], [1.846 + 0.4, 80.43 + 0.4, 3.1]))
# switch gövdeleri (MX standart: plaka altı 14×14, üst gövde 15,6×15,6, plaka üstünden 6,6) + SW2 sapı
sw = [o for o in O if o.name.startswith("sw_")]
# ------------------------------------------------------------------ 1) KASA ↔ yasak hacimler
log("== 1) Kasa parçaları ↔ yasak hacimler (hedef 0 mm³)")
for kn, K in KASA.items():
    for vn, V in vols.items(): check(kn, K, vn, V)
    check(kn, K, "kart", kart)
    check(kn, K, "kart+0.15 (yan boşluk)", kart_g)
    for (n, mn, mx) in bot_parts:
        b = box("bp", mn[0] - 0.5, mx[0] + 0.5, mn[1] - 0.5, mx[1] + 0.5, mn[2] - 0.5, mx[2], C_TMP); check(kn, K, f"alt_bilesen {n} +0.5", b); delete(b)
    for (n, mn, mx) in top_parts:
        b = box("tp", mn[0] - 0.45, mx[0] + 0.45, mn[1] - 0.45, mx[1] + 0.45, mn[2], mx[2] + 0.45, C_TMP); check(kn, K, f"ust_bilesen {n} +0.45", b); delete(b)
    for s in sw: check(kn, K, s.name, s)
    check(kn, K, "plaka", PLATE)
# alt ↔ üst kapak
check("ust_kapak", TOP, "alt_kapak", BOT)
# ------------------------------------------------------------------ 2) encoder, düğme, pil
log("== 2) Encoder + düğme + pil")
enc = [o for o in bpy.data.collections["ENCODER + DUGME"].objects]
bat = [o for o in bpy.data.collections["PIL 18650"].objects if "L69" in o.name]
for e in enc + bat:
    for kn, K in KASA.items(): check(kn, K, e.name, e)
    check("plaka", PLATE, e.name, e)
    check("kart", kart, e.name, e)
for e in enc:
    for b in bat: check(e.name, e, b.name, b)
# LED tıpaları
for o in O:
    if o.name.startswith("led_tipa"): check("ust_kapak", TOP, o.name, o)
# plaka ↔ kapak hacimleri ve kart
for vn, V in vols.items():
    if "kapak" in vn: check("plaka", PLATE, vn, V)
check("plaka", PLATE, "kart", kart)
# ------------------------------------------------------------------ 3) anten bölgesinde metal yok
log("== 3) Anten bölgesi (x 46–65, y 89–100,2): metal")
ant = box("anten", 46, 65, 89, 100.2, -15, 40, C_TMP)
inserts = [cyl("insert_" + n, sx, sy, 1.8, 3.0, 7.0, 32, C_TMP) for n, (sx, sy) in P["screws"].items()]
for m in [PLATE] + enc + inserts:
    check("anten_bolgesi", ant, m.name, m)
# antene en yakın metal mesafesi (xy düzleminde, kutu ile)
def dist_box(mn, mx, bmn, bmx):
    dx = max(bmn[0] - mx[0], mn[0] - bmx[0], 0); dy = max(bmn[1] - mx[1], mn[1] - bmx[1], 0)
    return math.hypot(dx, dy)
dmin = min((dist_box(*bbox(m), [46, 89], [65, 100.2]), m.name) for m in [PLATE] + enc + inserts)
res["olcum"]["anten_en_yakin_metal_mm"] = [round(dmin[0], 2), dmin[1]]
log(f"  antene en yakın metal: {dmin[1]} {dmin[0]:.2f} mm (xy)")
# antenin üstündeki plastik
def ray_hits(obj, origin, direction, maxd=200):
    bm = bm_of(obj); t = BVHTree.FromBMesh(bm); bm.free()
    hits = []; o = Vector(origin); d = Vector(direction).normalized(); travelled = 0
    while True:
        loc, nor, idx, dist = t.ray_cast(o, d, maxd)
        if loc is None: break
        travelled += dist; hits.append(round(travelled, 3)); o = loc + d * 1e-4; travelled += 1e-4
        if len(hits) > 40: break
    return hits
h = ray_hits(TOP, (55, 95, 2.0), (0, 0, 1))
res["olcum"]["anten_ustu_plastik_mm"] = round(h[1] - h[0], 3) if len(h) >= 2 else None
h = ray_hits(BOT, (55, 95, -1.0), (0, 0, -1))
res["olcum"]["anten_alti_taban_mm"] = round(h[1] - h[0], 3) if len(h) >= 2 else None
# ------------------------------------------------------------------ 4) düğme / çukur ölçümleri
log("== 4) Düğme – çukur")
E = P["encoder"]; ex, ey = P["encoder"]["E_X"], P["encoder"]["E_Y"]
knob = [o for o in enc if o.name.startswith("dugme")][0]
kmn, kmx = bbox(knob)
deck = ray_hits(TOP, (85, 40, 30), (0, 0, -1))
deck_z = 30 - deck[0]
res["olcum"]["kasa_ust_yuzu_Z"] = round(deck_z, 3)
res["olcum"]["dugme_ustu_kasa_ustunden_mm"] = round(kmx[2] - deck_z, 3)
res["olcum"]["dugme_cukur_icindeki_yukseklik_mm"] = round(deck_z - kmn[2], 3)
# radyal boşluk: düğme orta yüksekliğinde eksenden dışa ışın
zr = (kmn[2] + deck_z) / 2
gaps = []
for i in range(72):
    a = 2 * math.pi * i / 72; d = (math.cos(a), math.sin(a), 0)
    hk = ray_hits(knob, (ex, ey, zr), d); ht = ray_hits(TOP, (ex, ey, zr), d)
    if hk and ht:
        r_k = max(x for x in hk if x < 10.6); r_t = ht[0]
        gaps.append(r_t - r_k)
res["olcum"]["dugme_cukur_radyal_bosluk_mm"] = [round(min(gaps), 3), round(max(gaps), 3)]
# çukur çapı
ht = [ray_hits(TOP, (ex, ey, zr), (math.cos(a), math.sin(a), 0))[0] for a in (math.pi / 4, 3 * math.pi / 4, 5 * math.pi / 4, 7 * math.pi / 4)]
res["olcum"]["cukur_capi_mm"] = round((ht[0] + ht[2] + ht[1] + ht[3]) / 2, 3)
# düğme altı ↔ çukur tabanı
hb = ray_hits(TOP, (ex + 8.6, ey, kmn[2] - 0.001), (0, 0, -1))
res["olcum"]["dugme_alti_cukur_tabani_bosluk_mm"] = round(hb[0], 3) if hb else None
# düğmeye 0,5 mm basıldığında (encoder anahtarı) boşluk
res["olcum"]["dugme_basili_bosluk_mm"] = round(hb[0] - 0.5, 3) if hb else None
# boğaz/somun ↔ düğme etek boşluğu
nut = [o for o in enc if "somun" in o.name][0]; nmn, nmx = bbox(nut)
bush = [o for o in enc if "bogaz" in o.name][0]; bmn, bmx = bbox(bush)
shaft = [o for o in enc if "mil" in o.name][0]; smn, smx = bbox(shaft)
res["olcum"]["somun_ustu_etek_tavani_mm"] = round((kmn[2] + 3.0) - nmx[2], 3)
res["olcum"]["bogaz_ustu_etek_tavani_mm"] = round((kmn[2] + 3.0) - bmx[2], 3)
res["olcum"]["mil_ustu_Z"] = round(smx[2], 3); res["olcum"]["dugme_delik_tabani_Z"] = round(kmn[2] + 9.0, 3)
res["olcum"]["bogaz_panel_somun_dis_payi_mm"] = round(bmx[2] - nmx[2], 3)
# ------------------------------------------------------------------ 5) LED pencereleri
log("== 5) LED kanalları")
leds = {"D8": 96.84, "D9": 92.27, "D10": 87.70, "D11": 83.13}
led_r = {}
for n, ly in leds.items():
    up = ray_hits(TOP, (25.7, ly, 2.8), (0, 0, 1))
    # LED'den yarığın uzak ucuna görüş hattı
    vis = []
    for sx in [24.4 + 0.2 * i for i in range(15)]:
        d = Vector((sx, ly, P["Z_TOP"] + 0.05)) - Vector((25.7, ly, 2.8))
        hh = ray_hits(TOP, (25.7, ly, 2.8), d)
        vis.append(len(hh) == 0 or hh[0] > d.length - 0.01)
    # SW2 penceresi ile yarık arasındaki perde (yarığın sol ucundan -x yönünde, tabla yüzeyinin 0,2 mm altında)
    hp = ray_hits(TOP, (25.7, ly, P["Z_TOP"] - 0.2), (-1, 0, 0))
    perde = round(hp[1] - hp[0], 3) if len(hp) >= 2 else None
    hp2 = ray_hits(TOP, (25.7, ly, P["Z_TOP"] - 1.0), (-1, 0, 0))
    perde = dict(yuzeyden_0_2_altta=perde, yuzeyden_1_0_altta=round(hp2[1] - hp2[0], 3) if len(hp2) >= 2 else None)
    # kanal tabanı (perde altı) yüksekliği: kanalın ±1,2 mm dışında karttan yukarı ışın
    tab = {}
    for dy in (-1.3, 1.3):
        hh = ray_hits(TOP, (24.2, ly + dy, 1.61), (0, 0, 1)); tab[dy] = round(hh[0] + 1.61 - 1.6, 2) if hh else None
    led_r[n] = dict(dogrudan_gorunen_yarik_orani=round(sum(vis) / len(vis), 2), led_uzeri_ilk_engel_Z=round(2.8 + up[0], 2) if up else None,
                    pencere_yarik_perdesi_mm=perde, perde_tabani_kart_ustu_mm=tab)
res["olcum"]["led"] = led_r
# komşu kanallar arası en ince perde
ys = sorted(leds.values())
res["olcum"]["led_kanal_arasi_min_perde_mm"] = round(min(b - a for a, b in zip(ys, ys[1:])) - 1.4, 2)
res["olcum"]["led_yarik_arasi_perde_mm"] = round(min(b - a for a, b in zip(ys, ys[1:])) - 1.0, 2)
# ------------------------------------------------------------------ 6) Boot / Reset: delik yok
for n, (x, y) in {"Reset_SW3": (61.9, 78.87), "Boot_SW1": (61.89, 82.56)}.items():
    hit_p = ray_hits(PLATE, (x, y, 3.6), (0, 0, 1)); hit_t = ray_hits(TOP, (x, y, 3.6), (0, 0, 1))
    res["olcum"][n + "_ustu_kapali"] = dict(plaka=bool(hit_p), ust_kapak=bool(hit_t))
# ------------------------------------------------------------------ 7) duvar / taban kalınlığı (ışın)
log("== 7) Kalınlık")
def thickness(obj, filt):
    bm = bm_of(obj); t = BVHTree.FromBMesh(bm)
    out = []
    for f in bm.faces:
        if f.calc_area() < 0.3: continue
        n = f.normal
        if not filt(f, n): continue
        c = f.calc_center_median()
        loc, nor, idx, dist = t.ray_cast(c - n * 1e-3, -n, 50)
        if loc is not None: out.append((dist + 1e-3, tuple(round(v, 1) for v in c)))
    bm.free(); out.sort(); return out
def summ(lst):
    if not lst: return None
    v = [a for a, _ in lst]
    return dict(min=round(v[0], 2), min_konum=lst[0][1], p5=round(v[len(v) // 20], 2), medyan=round(v[len(v) // 2], 2), n=len(v))
P_ = P
def outer_side(f, n):  # dış yan yüzler
    c = f.calc_center_median()
    return abs(n.z) < 0.2 and (c.x < P_["X_L"] + 0.6 or c.x > P_["X_R"] - 0.6 or c.y < P_["Y_F"] + 0.6 or c.y > P_["Y_B"] - 0.6)
res["kalinlik"]["ust_dis_duvar"] = summ(thickness(TOP, outer_side))
res["kalinlik"]["alt_dis_duvar"] = summ(thickness(BOT, outer_side))
res["kalinlik"]["alt_taban"] = summ(thickness(BOT, lambda f, n: n.z < -0.95 and f.calc_center_median().z < P_["Z_BOT"] + 0.7))
# üst tabla: ızgara örnekleme (pencere/çukur/yarık kenarına 1,5 mm'den yakın noktalar hariç)
def grid_thick(obj, z_from, zdir, xr, yr, step=2.0, accept=None):
    bm = bm_of(obj); t = BVHTree.FromBMesh(bm); bm.free(); out = []
    x = xr[0]
    while x <= xr[1]:
        y = yr[0]
        while y <= yr[1]:
            ok = True
            for dx in (-1.5, 0, 1.5):
                for dy in (-1.5, 0, 1.5):
                    l1 = t.ray_cast(Vector((x + dx, y + dy, z_from)), Vector((0, 0, zdir)), 100)
                    if l1[0] is None or (accept and not accept(l1[0].z)): ok = False
            if ok:
                l1 = t.ray_cast(Vector((x, y, z_from)), Vector((0, 0, zdir)), 100)
                l2 = t.ray_cast(l1[0] + Vector((0, 0, zdir)) * 1e-3, Vector((0, 0, zdir)), 100)
                if l2[0] is not None: out.append((abs(l2[0].z - l1[0].z), (round(x, 1), round(y, 1))))
            y += step
        x += step
    out.sort(); return out
res["kalinlik"]["ust_tabla"] = summ(grid_thick(TOP, 30, -1, (P_["X_L"] + 3, P_["X_R"] - 3), (P_["Y_F"] + 3, P_["Y_B"] - 3), accept=lambda z: z > P_["Z_TOP"] - 0.01))
res["kalinlik"]["alt_taban_izgara"] = summ(grid_thick(BOT, -30, 1, (P_["X_L"] + 3, P_["X_R"] - 3), (P_["Y_F"] + 3, P_["Y_B"] - 3), accept=lambda z: z < P_["Z_BOT"] + 0.65))
res["kalinlik"]["cukur_tabani"] = summ(thickness(TOP, lambda f, n: n.z > 0.95 and abs(f.calc_center_median().z - E["pocket_floor_z"]) < 0.05))
# ------------------------------------------------------------------ 8) manifold
for o in [TOP, BOT, PLATE] + [x for x in O if x.name.startswith("led_tipa")]:
    res["manifold"][o.name] = manifold_report(o)
# ------------------------------------------------------------------ özet
bad = [c for c in res["carpisma"] if not c["ok"]]
res["ozet"] = dict(carpisma_cifti=len(res["carpisma"]), carpisan=len(bad))
json.dump(res, open(os.path.join(HERE, "dogrulama.json"), "w"), indent=1, ensure_ascii=False)
log(f"== ÖZET: {len(res['carpisma'])} çift denetlendi, çarpışan {len(bad)}")
for k, v in res["olcum"].items(): log(f"  {k}: {v}")
for k, v in res["kalinlik"].items(): log(f"  kalınlık {k}: {v}")
for k, v in res["manifold"].items(): log(f"  manifold {k}: {v}")
open(os.path.join(HERE, "dogrulama.txt"), "w").write("\n".join(lines) + "\n")
