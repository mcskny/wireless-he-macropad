# Uygulama 3D modeli: rev3 kasa (v2/case/govde/kasa_v2.blend) + v2 kart -> Web Studio GLB + Mac USDZ.
# Çalıştır: /Applications/Blender.app/Contents/MacOS/Blender -b v2/case/govde/kasa_v2.blend --python v2/case/uygulama_modeli/uret_model.py
# Kaynak .blend DEĞİŞMEZ (kaydedilmez); çıktı ayrı dosyalara yazılır.
#
# Uygulamaların beklediği adlar (Model3D.swift / v2/studio/js/model3d.js):
#   HE_KEY_00..11  tuş kapakları (v1 modeli; kanal = sütun*4 + satır; sütun x'e göre soldan, satır y'ye göre üstten)
#   HallStem_XX    MX12 içinde switch sapı; uygulamalar basışta HE_KEY_XX ile birlikte indirir
#   Node1_001      katman tuşu kapağı (v1 modeli)   LayerStem = SW2 içinde katman switch sapı (kapakla iner)
#   MX12           tüm switch gövdelerini tutan grup (Material_002 = kırmızı üst, Material_001 = siyah alt)
#   _2_1879314_1   enkoder grubu (Material_009 = çelik)      Cylinder = düğme
#   Case_Top / Case_Bottom / Switch_Plate                     Node_0 = kart (J2 doğrudan çocuğu)
#   LAYER_LED_0..3 katman LED yarıklarının üst-orta noktası (boş nesne)
import bpy, os, sys, json
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
OUT_GLB = os.path.join(HERE, 'macropad_v2.glb')
OUT_USDZ = os.path.join(HERE, 'macropad_v2.usdz')
OUT_BLEND = os.path.join(HERE, 'macropad_v2_uygulama.blend')

# --- koordinat dönüşümü: kart mm -> uygulama metre (v1 ile aynı merkez, kasa tabanı z=-0.008)
MX = {"MX1": (50.316, 66.897), "MX2": (31.216, 66.824), "MX3": (12.164, 66.901),
      "MX4": (50.276, 47.797), "MX5": (31.176, 47.824), "MX6": (12.116, 47.797),
      "MX7": (50.316, 28.697), "MX8": (31.196, 28.73), "MX9": (12.116, 28.697),
      "MX10": (50.316, 9.597), "MX11": (31.196, 9.624), "MX12": (12.116, 9.597)}
KEY_C = Vector((31.216, 38.247, 0))
V1_C = Vector((-0.00125, -0.0105, 0))
Z_BOT = -11.2
Z_OFF = -0.008 - Z_BOT / 1000.0
S = 0.001
OFFSET = Vector((V1_C.x - KEY_C.x * S, V1_C.y - KEY_C.y * S, Z_OFF))

sc = bpy.context.scene

# --- 1. gereksiz koleksiyonları sil
SIL = ["KONTROL HACIMLERI", "TUSLAR", "YASAK BOLGELER", "REFERANS"]
for c in list(bpy.data.collections):
    if any(c.name.startswith(k) for k in SIL):
        for o in list(c.all_objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(c)
for o in list(bpy.data.objects):
    if o.name.startswith(("kablo_", "chk_", "_kesik")) or o.type in {'CAMERA', 'LIGHT'}:
        bpy.data.objects.remove(o, do_unlink=True)
    elif o.hide_render and o.name.startswith("pil_"):
        bpy.data.objects.remove(o, do_unlink=True)

# --- 1b. gerçek switch modelleri v1 GLB'sinden (Hall switch + katman tuşu Cherry MX1A)
# v1 ilişkileri (mm, v1_olcum): Hall switch alt ucu = plaka üstü - 8,81; MX1A alt ucu = PCB üstü - 3,22.
# xy: v1'deki switch kutu merkezi ile üstündeki kapağın merkezi arasındaki fark korunur.
V1_GLB = os.path.join(HERE, 'v1_macropad.glb.yedek')
PLATE_TOP, PCB_TOP = 6.6, 1.6
SW2_XY = (12.116, 90.43)   # katman tuşu kapağı merkezi (kart mm)
HALL_ALT = PLATE_TOP - 8.81
MX1A_ALT = PCB_TOP - 3.22
before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=V1_GLB)
yeni = [o for o in bpy.data.objects if o not in before]

def wbox(objs):
    p = [o.matrix_world @ Vector(v) for o in objs for v in o.bound_box if o.type == 'MESH']
    return Vector([min(q[i] for q in p) for i in range(3)]), Vector([max(q[i] for q in p) for i in range(3)])

def bake(o):  # dünya dönüşümünü mesh'e göm, kopya mesh döndür
    m = o.data.copy(); m.transform(o.matrix_world); return m

v1 = {o.name: o for o in yeni}
hall_src = v1["MX12"].children[0]
lo, hi = wbox([hall_src]); hall_c = (lo + hi) / 2
k_src = min((v1[f"HE_KEY_{i:02d}"] for i in range(12)),
            key=lambda k: ((k.matrix_world.translation.xy - hall_c.xy).length))
k_lo, k_hi = wbox([k_src])
hall_dxy = hall_c.xy - (k_lo + k_hi).xy / 2
hall_mesh = bake(hall_src)
hall_mesh.transform(Matrix.Translation(Vector((-hall_c.x, -hall_c.y, -lo.z))))   # merkez xy=0, alt z=0
hall_mesh.name = "Hall_Switch_v1"
# v1 tuş kapağı (rev3'ün basit kapağı yerine). Switch'e göre konumu v1'deki gibi: merkez xy, alt z farkı.
key_mesh = bake(k_src); kc = (k_lo + k_hi) / 2
key_mesh.transform(Matrix.Translation(Vector((-kc.x, -kc.y, -k_lo.z))))        # merkez xy=0, alt z=0
key_mesh.name = "Tus_Kapagi_v1"
KEY_DZ = k_lo.z - lo.z                     # kapak altı - switch altı (v1)
# switch sapını (stem) gövdeden ayır: basınca kapakla birlikte insin.
# Kırmızı üst gövdenin üstüne çıkan, sap bölgesindeki siyah yüzler = sap.
import bmesh
u = (hi.z - lo.z) / 17.80                  # sahne birimi / mm (v1 Hall switch boyu 17,80 mm)
i_alt = [k for k, m in enumerate(hall_mesh.materials) if m.name.startswith("Material_001")][0]
i_ust = [k for k, m in enumerate(hall_mesh.materials) if m.name.startswith("Material_002")][0]
bm = bmesh.new(); bm.from_mesh(hall_mesh)
red_top = max(v.co.z for f in bm.faces if f.material_index == i_ust for v in f.verts)
top = max(v.co.z for v in bm.verts)
tv = [v.co for v in bm.verts if v.co.z > top - 0.2 * u]
sxy = sum((Vector((c.x, c.y, 0)) for c in tv), Vector()) / len(tv)
R = 2.8 * u
def sap_mi(f):
    return (f.material_index == i_alt and max(v.co.z for v in f.verts) > red_top + 0.05 * u
            and all(abs(v.co.x - sxy.x) < R and abs(v.co.y - sxy.y) < R for v in f.verts))
bm2 = bm.copy()
bmesh.ops.delete(bm, geom=[f for f in bm.faces if sap_mi(f)], context='FACES')
bmesh.ops.delete(bm2, geom=[f for f in bm2.faces if not sap_mi(f)], context='FACES')
for f in bm2.faces: f.material_index = 0   # tek malzeme (USDZ/SceneKit için)
stem_mesh = bpy.data.meshes.new("Hall_Sap_v1"); bm2.to_mesh(stem_mesh)
stem_mesh.materials.append(hall_mesh.materials[i_alt])
bm.to_mesh(hall_mesh); bm.free(); bm2.free()
print("SAP", "yuz", len(stem_mesh.polygons), "kirmizi_ust_mm", round(red_top / u, 2), "sap_ust_mm", round(top / u, 2),
      "kapak_dz_mm", round(KEY_DZ / u, 2))

sw2_src = [c for c in v1["SW2"].children_recursive if c.type == 'MESH']
lo2, hi2 = wbox(sw2_src); c2 = (lo2 + hi2) / 2
l_lo, l_hi = wbox([v1["Node1_001"]])
sw2_dxy = c2.xy - (l_lo + l_hi).xy / 2
sw2_meshes = []
for s in sw2_src:
    m = bake(s); m.transform(Matrix.Translation(Vector((-c2.x, -c2.y, -lo2.z)))); sw2_meshes.append(m)
# katman switch'inin sapı (Material_006) ayrı nesne: basışta katman kapağıyla iner, patlatılmışta switch'te kalır
def srgb_(v): return ((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92
lstem_meshes = []
for m in sw2_meshes:
    i6 = [k for k, mm in enumerate(m.materials) if mm and mm.name.startswith("Material_006")]
    if not i6: continue
    bm = bmesh.new(); bm.from_mesh(m); bm2 = bm.copy()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index == i6[0]], context='FACES')
    bmesh.ops.delete(bm2, geom=[f for f in bm2.faces if f.material_index != i6[0]], context='FACES')
    sap_mat = m.materials[i6[0]]   # kahverengi sap (Cherry MX Brown gibi)
    sap_mat.diffuse_color = (srgb_(0.36), srgb_(0.19), srgb_(0.09), 1)
    if sap_mat.use_nodes and sap_mat.node_tree.nodes.get("Principled BSDF"):
        sap_mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = sap_mat.diffuse_color
    for f in bm2.faces: f.material_index = 0   # sapta tek malzeme: SceneKit (USDZ) alt kümeleri okumayıp ilk malzemeyi kullanıyordu
    sm = bpy.data.meshes.new("MX1A_Sap"); bm2.to_mesh(sm)
    sm.materials.append(sap_mat)
    bm.to_mesh(m); bm.free(); bm2.free(); lstem_meshes.append(sm)
# v1 katman tuşu kapağı: switch'e göre konumu v1'deki gibi
lkey_mesh = bake(v1["Node1_001"]); lkc = (l_lo + l_hi) / 2
lkey_mesh.transform(Matrix.Translation(Vector((-lkc.x, -lkc.y, -l_lo.z))))
lkey_mesh.name = "Katman_Kapagi_v1"
LKEY_DZ = l_lo.z - lo2.z
for o in yeni:
    bpy.data.objects.remove(o, do_unlink=True)
print("V1_SWITCH", "hall_boy", [round(x, 2) for x in (hi - lo)], "dxy", [round(x, 2) for x in hall_dxy],
      "mx1a_boy", [round(x, 2) for x in (hi2 - lo2)], "dxy", [round(x, 2) for x in sw2_dxy])
# rev3'teki kutu switch'leri sil
for o in list(bpy.data.objects):
    if o.name.startswith(("sw_ust_", "sw_alt_")):
        bpy.data.objects.remove(o, do_unlink=True)

# --- 2. v1 renkleri (uygulamaların kendi uyguladığı değerlerle aynı)
def mat(name, rgb, metal=0.0, rough=0.6, alpha=1.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*rgb, alpha)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    m.diffuse_color = (*rgb, alpha)
    return m

def srgb(v):  # uygulamalar sRGB veriyor; Blender doğrusal ister
    return ((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92

def gri(v): return (srgb(v),) * 3

M_KASA = mat("Kasa_Mat_Plastik", gri(0.075), 0.0, 0.68)
M_PLAKA = mat("Plaka_Metal", gri(0.48), 0.85, 0.36)
M_KAPAK = mat("Tus_Kapagi", gri(0.80), 0.0, 0.62)
M_KATMAN = mat("Katman_Kapagi", gri(0.45), 0.0, 0.62)   # gri katman kapağı
M_SW_UST = mat("Material_002", (srgb(0.62), srgb(0.018), srgb(0.035)), 0.0, 0.28, alpha=0.72)
# gerçek switch gibi yarı saydam kırmızı üst gövde
M_SW_UST.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.72
for a, v in (("surface_render_method", "BLENDED"), ("blend_method", "BLEND")):
    try: setattr(M_SW_UST, a, v)
    except Exception: pass
M_SW_ALT = mat("Material_001", gri(0.035), 0.0, 0.55)
M_CELIK = mat("Material_009", gri(0.68), 0.85, 0.32)
M_DUGME = mat("Dugme_Metal", gri(0.08), 0.85, 0.42)    # metalik siyah düğme
M_DIFUZOR = mat("Led_Difuzor", gri(0.92), 0.0, 0.3)
M_PIL = mat("Pil_Govde", (srgb(0.10), srgb(0.36), srgb(0.78)), 0.0, 0.16)   # mavi 18650 kılıfı (parlak)

def set_mat(o, m):
    o.data.materials.clear(); o.data.materials.append(m)

# --- 3. yeniden adlandır + malzeme
def obj(n):
    o = bpy.data.objects.get(n)
    if o is None: raise RuntimeError("Eksik nesne: " + n)
    return o

obj("ust_kapak").name = "Case_Top"; set_mat(obj("Case_Top"), M_KASA)
obj("alt_kapak").name = "Case_Bottom"; set_mat(obj("Case_Bottom"), M_KASA)
obj("switch_plate").name = "Switch_Plate"; set_mat(obj("Switch_Plate"), M_PLAKA)

# tuş kanal eşlemesi (v1 ile aynı konum düzeni)
xs = sorted({round(x) for x, _ in MX.values()})
ys = sorted({round(y) for _, y in MX.values()}, reverse=True)
kanal = {}
for ref, (x, y) in MX.items():
    kanal[ref] = xs.index(round(x)) * 4 + ys.index(round(y))
assert sorted(kanal.values()) == list(range(12)), kanal

for ref, ch in kanal.items():   # rev3 kapağı yerine v1 kapağı, switch'e oturur
    bpy.data.objects.remove(obj(f"kapak_{ref}"), do_unlink=True)
    o = bpy.data.objects.new(f"HE_KEY_{ch:02d}", key_mesh.copy()); sc.collection.objects.link(o)   # ayrı mesh: origin_center her birini ayrı kaydırır
    x, y = MX[ref]; o.location = (x, y, HALL_ALT + KEY_DZ); set_mat(o, M_KAPAK)
bpy.data.objects.remove(obj("kapak_SW2"), do_unlink=True)   # rev3 kapağı yerine v1 katman kapağı
o = bpy.data.objects.new("Node1_001", lkey_mesh); sc.collection.objects.link(o)
# yükseklik: üst yüzü 12 tuş kapağının üst yüzüyle aynı hizada (v1 konumunda ~2 mm yüksek kalıyordu)
KEY_H = max(v.co.z for v in key_mesh.vertices); LKEY_H = max(v.co.z for v in lkey_mesh.vertices)
o.location = (SW2_XY[0], SW2_XY[1], HALL_ALT + KEY_DZ + KEY_H - LKEY_H); set_mat(o, M_KATMAN)

sw_grup = bpy.data.objects.new("MX12", None); sc.collection.objects.link(sw_grup)
for ref, (x, y) in MX.items():   # 12 Hall switch, aynı mesh (bağlı kopya)
    o = bpy.data.objects.new(f"HallSwitch_{ref}", hall_mesh); sc.collection.objects.link(o)
    o.location = (x + hall_dxy.x, y + hall_dxy.y, HALL_ALT); o.parent = sw_grup
# katman tuşu: Cherry MX1A, PCB'ye lehimli (plakasız). Uygulamalar SW2 alt ağacında
# mat_10 / Gray_Plastic__Plastic_ malzemesini koyu griye boyar.
gri_plastik = mat("Gray_Plastic__Plastic_", gri(0.92), 0.0, 0.5)   # beyaz katman switch gövdesi
# SW2 grubun DIŞINDA: patlatılmış görünümde switch'ler kalkarken katman switch'i PCB'de kalır.
sw2 = bpy.data.objects.new("SW2", None); sc.collection.objects.link(sw2)
for i, m in enumerate(sw2_meshes):
    for k, slot in enumerate(m.materials):
        if slot and (slot.name.startswith("mat_10") or slot.name.startswith("Gray_Plastic")):
            m.materials[k] = gri_plastik
    o = bpy.data.objects.new(f"MX1A_11NN_{i}", m); sc.collection.objects.link(o)
    o.location = (SW2_XY[0] + sw2_dxy.x, SW2_XY[1] + sw2_dxy.y, MX1A_ALT); o.parent = sw2
for i, m in enumerate(lstem_meshes):   # uygulamalar "LayerStem"i katman kapağıyla birlikte indirir
    o = bpy.data.objects.new("LayerStem" if i == 0 else f"LayerStem_{i}", m); sc.collection.objects.link(o)
    o.location = (SW2_XY[0] + sw2_dxy.x, SW2_XY[1] + sw2_dxy.y, MX1A_ALT); o.parent = sw2

enc = bpy.data.objects.new("_2_1879314_1", None); sc.collection.objects.link(enc)
for o in list(bpy.data.objects):
    if o.name.startswith("enc_"): set_mat(o, M_CELIK); o.parent = enc
obj("dugme_Ada5527").name = "Cylinder"; set_mat(obj("Cylinder"), M_DUGME)

for o in list(bpy.data.objects):
    if o.name.startswith("pil_"):
        # rev3'ün düz silindiri yerine v1'deki gerçek 18650 modeli (dokusu .blend içinde paketli).
        # Uzunluk 65 mm'ye (nominal 18650) ölçeklenir, rev3 pil yatağının merkezine konur.
        bpy.context.view_layer.update()
        pts = [o.matrix_world @ Vector(v) for v in o.bound_box]
        hedef = sum(pts, Vector()) / 8
        bpy.data.objects.remove(o, do_unlink=True)
        V1_BLEND = os.path.join(ROOT, "case", "govde", "ref", "macropadv1_kopya.blend")
        with bpy.data.libraries.load(V1_BLEND, link=False) as (src, dst):
            dst.objects = ["18650 Li-ion battery"]
        pil = dst.objects[0]; sc.collection.objects.link(pil); pil.name = "Battery_18650"
        pil.parent = None; pil.animation_data_clear(); pil.constraints.clear()
        # v1 dokusu uygulamalarda pembe görünüyordu: gövde (dokulu) malzemesi düz yeşil kılıfla değiştirilir
        for i, m in enumerate(pil.data.materials):   # mesh düzeyinde (glTF dışa aktarıcısı nesne bağlantısını yok sayıyor)
            if m and m.use_nodes and any(n.type == 'TEX_IMAGE' for n in m.node_tree.nodes):
                pil.data.materials[i] = M_PIL
        bpy.context.view_layer.update()
        pp = [pil.matrix_world @ Vector(v) for v in pil.bound_box]
        lo = Vector([min(q[i] for q in pp) for i in range(3)]); hi = Vector([max(q[i] for q in pp) for i in range(3)])
        boy = hi - lo; k = 65.0 / max(boy)
        cen = (lo + hi) / 2
        pil.matrix_world = Matrix.Translation(hedef) @ Matrix.Scale(k, 4) @ Matrix.Translation(-cen) @ pil.matrix_world
        bpy.context.view_layer.update()
        print("PIL_V1", "olcek", round(k, 1), "boy_mm", [round(x * k, 1) for x in boy], "merkez", [round(x, 1) for x in hedef])
        break

# katman LED'leri: tıpalar + üst-orta işaretleri (D8 en üstte = katman 0)
for i, d in enumerate(["D8", "D9", "D10", "D11"]):
    t = obj(f"led_tipa_{d}"); t.name = f"Layer_LED_Diffuser_{i}"; set_mat(t, M_DIFUZOR)
    bb = [t.matrix_world @ Vector(v) for v in t.bound_box]
    c = sum(bb, Vector()) / 8; c.z = max(v.z for v in bb)
    e = bpy.data.objects.new(f"LAYER_LED_{i}", None); sc.collection.objects.link(e)
    e.location = c

# --- 3a. 12 NeoPixel (SK6812MINI, NEO1–12): led_glb.sh çıktısı, kart koordinatında. Kartın (Node_0) parçası:
# PCB gizlenince onlar da gizlenir.
before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "neopixel_ledler.glb"))
led_yeni = [o for o in bpy.data.objects if o not in before]
bpy.context.view_layer.update()
kart = obj("Node_0"); led_mesh = 0
for o in led_yeni:
    if o.type == 'MESH':
        w = o.matrix_world.copy(); o.parent = kart; o.matrix_world = w; led_mesh += 1
        for s in o.material_slots:
            if s.material and not s.material.name.startswith("NeoPixel_"):
                s.material.name = "NeoPixel_" + s.material.name.split(".")[0]
for o in led_yeni:
    if o.type != 'MESH': bpy.data.objects.remove(o, do_unlink=True)
print("NEOPIXEL", led_mesh)

# --- 3a2. Modeli eksik parçalar (MCU U1, şarj Z1, bobinler, küçük entegreler, J1): parca_glb.sh çıktısı.
# KiCad düğüm adı = referans; mesh'ler o adla Node_0'a bağlanır.
before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=os.path.join(HERE, "eksik_parcalar.glb"))
p_yeni = [o for o in bpy.data.objects if o not in before]
bpy.context.view_layer.update(); p_say = {}
refs = {o: o.name.split(".")[0] for o in p_yeni if o.type != 'MESH'}
for o in refs: o.name = "_kicad_" + o.name   # ad çakışmasın: mesh'ler referans adını alacak
for o in p_yeni:
    if o.type != 'MESH': continue
    ref = refs.get(o.parent, o.name.split(".")[0])
    w = o.matrix_world.copy(); o.parent = kart; o.matrix_world = w
    p_say[ref] = p_say.get(ref, 0) + 1
    o.name = ref if p_say[ref] == 1 else f"{ref}_{p_say[ref]}"
    for sl in o.material_slots:
        if sl.material and not sl.material.name.startswith("Parca_"):
            sl.material.name = "Parca_" + sl.material.name.split(".")[0]
for o in p_yeni:
    if o.type != 'MESH': bpy.data.objects.remove(o, do_unlink=True)
print("EKSIK_PARCA", sorted(p_say))

# üretici logolarını gizle (EasyEDA modelleri: MCU U1 ve kristal X2 üst yüzü): üst yüzdeki tüm yüzler,
# en büyük üst yüzün malzemesine (gövde/kapak rengi) boyanır. Silinmez (üst yüz delinmesin).
# U1'de yalnız sağ yarı (pin-1 noktası sol üstte kalır).
def logo_gizle(o, sadece_sag):
    me = o.data
    if not me.vertices: return
    xs = [v.co.x for v in me.vertices]; zs = [v.co.z for v in me.vertices]
    cx, hw, top, h = (min(xs) + max(xs)) / 2, (max(xs) - min(xs)) / 2, max(zs), max(zs) - min(zs)
    ust = [p for p in me.polygons if all(me.vertices[k].co.z > top - 0.03 * h for k in p.vertices)]
    if not ust: return
    ana = max(ust, key=lambda p: p.area).material_index; n = 0
    for p in ust:
        if (not sadece_sag or p.center.x > cx + 0.15 * hw) and p.material_index != ana:
            p.material_index = ana; n += 1
    print("LOGO_GIZLENDI", o.name, n)
for ad, sag in (("U1", True), ("X2", False), ("X1", False)):
    o = bpy.data.objects.get(ad)
    if o is None: continue
    for m in ([o] if o.type == 'MESH' else []) + [c for c in o.children_recursive if c.type == 'MESH']:
        logo_gizle(m, sag)

# --- 3b. PCB dokusu (pcb_doku.py çıktısı): üst yüze pcb_ust.jpg, alt yüze pcb_alt.jpg
import bmesh
bpy.context.view_layer.update()
kart_mesh = [o for o in obj("Node_0").children_recursive if o.type == 'MESH']
pcb = max(kart_mesh, key=lambda o: o.dimensions.x * o.dimensions.y)
def doku_mat(name, png):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes.get("Principled BSDF")
    t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(os.path.join(HERE, png))
    t.interpolation = 'Cubic'
    nt.links.new(t.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.45; b.inputs["Metallic"].default_value = 0.0
    return m
m_ust, m_alt = doku_mat("PCB_Ust", "pcb_ust.jpg"), doku_mat("PCB_Alt", "pcb_alt.jpg")
pcb.data = pcb.data.copy()
pcb.data.materials.append(m_ust); pcb.data.materials.append(m_alt)
i_ust, i_alt = len(pcb.data.materials) - 2, len(pcb.data.materials) - 1
bm = bmesh.new(); bm.from_mesh(pcb.data)
uv = bm.loops.layers.uv.verify()
mw = pcb.matrix_world; nmat = mw.to_3x3().inverted().transposed()
wpts = [mw @ v.co for v in bm.verts]
xmin, ymin = min(p.x for p in wpts), min(p.y for p in wpts)
xmax, ymax = max(p.x for p in wpts), max(p.y for p in wpts)
for f in bm.faces:
    n = (nmat @ f.normal).normalized()
    if abs(n.z) < 0.5: continue
    f.material_index = i_ust if n.z > 0 else i_alt
    for lp in f.loops:
        p = mw @ lp.vert.co
        lp[uv].uv = ((p.x - xmin) / (xmax - xmin), (p.y - ymin) / (ymax - ymin))
bm.to_mesh(pcb.data); bm.free()
print("PCB_DOKU", pcb.name, "xy", round(xmin, 2), round(ymin, 2), round(xmax, 2), round(ymax, 2))

# --- 3c. köpükler (v2/case/kopuk/kopuk_uret.sh çıktısı kopuk.json): plaka–PCB arası köpük + pil uç pedleri
from mathutils.geometry import tessellate_polygon
M_KOPUK = mat("Kopuk", gri(0.30), 0.0, 0.95)   # koyu gri: siyah kasadan ayırt edilsin
KJ = json.load(open(os.path.join(ROOT, "case", "kopuk", "kopuk.json")))
def ekstrude(ad, poligonlar, z0, z1):
    me = bpy.data.meshes.new(ad); vs, fs = [], []
    for pg in poligonlar:
        halkalar = [pg["dis"]] + pg["delikler"]
        for z, ters in ((z1, False), (z0, True)):          # üst ve alt yüz (delikli)
            b = len(vs); duz = [p for h in halkalar for p in h]
            vs += [(x, y, z) for x, y in duz]
            for t in tessellate_polygon([[Vector((x, y, 0)) for x, y in h] for h in halkalar]):
                fs.append(tuple(b + i for i in (reversed(t) if ters else t)))
        for h in halkalar:                                  # yan duvarlar
            b = len(vs); n = len(h)
            vs += [(x, y, z0) for x, y in h] + [(x, y, z1) for x, y in h]
            fs += [(b + i, b + (i + 1) % n, b + n + (i + 1) % n, b + n + i) for i in range(n)]
    me.from_pydata(vs, [], fs); me.validate(); me.update()
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(ad, me); sc.collection.objects.link(o); set_mat(o, M_KOPUK); return o
pk = KJ["plaka_kopugu"]
ekstrude("Plate_Foam", pk["poligonlar"], pk["z0"], pk["z1"])
ak = KJ["alt_kopuk"]   # alt kapak tabanına serili 4 mm köpük (kart altında ~5 mm hava)
ekstrude("Bottom_Foam", ak["poligonlar"], ak["z0"], ak["z1"])
bpy.context.view_layer.update()
pil = obj("Battery_18650")
pp = [pil.matrix_world @ Vector(v) for v in pil.bound_box]
lo = Vector([min(p[i] for p in pp) for i in range(3)]); hi = Vector([max(p[i] for p in pp) for i in range(3)])
ax = max(range(3), key=lambda i: hi[i] - lo[i]); c = (lo + hi) / 2
ped, kal = KJ["pil_kopugu"]["ped"], KJ["pil_kopugu"]["kalinlik"]
for k, (a0, a1) in enumerate(((lo[ax] - kal, lo[ax]), (hi[ax], hi[ax] + kal))):
    q0, q1 = [c[i] - ped / 2 for i in range(3)], [c[i] + ped / 2 for i in range(3)]
    q0[ax], q1[ax] = a0, a1
    kare = [(q0[0], q0[1]), (q1[0], q0[1]), (q1[0], q1[1]), (q0[0], q1[1])]
    ekstrude(f"Battery_Foam_{k}", [dict(dis=kare, delikler=[])], q0[2], q1[2])   # pil ekseni yatay (x/y)
print("KOPUK", KJ["ozet"], KJ["alt_ozet"], "pil_ekseni", "xyz"[ax], "pil_boy", round(hi[ax] - lo[ax], 1))

# --- 3d. takılı fişler ve kablolar: J1 (pil, Würth WR-WTB 1,5 mm 2P) ve J3 (enkoder, JST SH 1,0 mm 5P), ikisi de
# kartın alt yüzünde; kasadaki geçitlerden (gecit_J1 / gecit_J3_enc) pil bölmesine ve enkodere gider.
# Fiş ölçüleri ve kablo yolu temsilidir (doğrulanmadı). Fişler/kablolar kartın parçası değil: 5. patlatma
# aşamasında PCB kalkınca yerinde kalırlar (fiş çıkarılmış gibi).
def wbox_(objs):
    p = [o.matrix_world @ Vector(v) for o in objs for v in o.bound_box]
    return Vector([min(q[i] for q in p) for i in range(3)]), Vector([max(q[i] for q in p) for i in range(3)])
def meshler(ad):
    o = obj(ad); return [m for m in [o] + list(o.children_recursive) if m.type == 'MESH']
M_FIS = mat("Fis_Beyaz", gri(0.90), 0.0, 0.5)
KAB = {"k": mat("Kablo_Kirmizi", (srgb(0.75), srgb(0.06), srgb(0.05)), 0.0, 0.45),
       "s": mat("Kablo_Siyah", gri(0.04), 0.0, 0.45), "y": mat("Kablo_Sari", (srgb(0.85), srgb(0.70), srgb(0.08)), 0.0, 0.45),
       "g": mat("Kablo_Yesil", (srgb(0.10), srgb(0.55), srgb(0.20)), 0.0, 0.45), "m": mat("Kablo_Mavi", (srgb(0.10), srgb(0.30), srgb(0.80)), 0.0, 0.45)}
def kutu(ad, lo, hi, m):
    me = bpy.data.meshes.new(ad); x0, y0, z0 = lo; x1, y1, z1 = hi
    v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    me.from_pydata(v, [], [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
    o = bpy.data.objects.new(ad, me); sc.collection.objects.link(o); set_mat(o, m); return o
def kablo(ad, noktalar, r, m):
    cu = bpy.data.curves.new(ad, 'CURVE'); cu.dimensions = '3D'; cu.bevel_depth = r; cu.bevel_resolution = 2
    sp = cu.splines.new('NURBS'); sp.points.add(len(noktalar) - 1)
    for p, q in zip(sp.points, noktalar): p.co = (*q, 1.0)
    sp.order_u = 3; sp.use_endpoint_u = True; sp.resolution_u = 10; cu.use_fill_caps = True
    co = bpy.data.objects.new(ad + "_egri", cu); sc.collection.objects.link(co)
    bpy.context.view_layer.update()
    me = bpy.data.meshes.new_from_object(co.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(co, do_unlink=True); bpy.data.curves.remove(cu)
    o = bpy.data.objects.new(ad, me); sc.collection.objects.link(o); set_mat(o, m); return o
bpy.context.view_layer.update()
# J1 -> pil: fiş konnektörün +x yüzüne (kart kenarına/geçide bakan yüz) takılı
lo1, hi1 = wbox_(meshler("J1")); c1 = (lo1 + hi1) / 2
kutu("Battery_Plug", (hi1.x, c1.y - 2.2, c1.z - 1.5), (hi1.x + 4.0, c1.y + 2.2, c1.z + 1.5), M_FIS)
plo, phi = wbox_([obj("Battery_18650")]); bx_, bz_ = (plo.x + phi.x) / 2, (plo.z + phi.z) / 2
xe = hi1.x + 4.0
kablo("Cable_Battery_Pos", [(xe, c1.y + 0.75, c1.z), (xe + 2.0, c1.y + 0.75, c1.z), (bx_ - 4.0, plo.y + 0.6, bz_ + 6.0),
                            (bx_, plo.y + 0.3, phi.z - 1.2)], 0.6, KAB["k"])                       # + : ön uç
kablo("Cable_Battery_Neg", [(xe, c1.y - 0.75, c1.z), (xe + 1.5, c1.y - 0.75, c1.z - 1.0), (plo.x - 1.0, plo.y + 8.0, plo.z + 2.5),
                            (plo.x - 1.0, phi.y - 8.0, plo.z + 2.5), (bx_ - 3.0, phi.y - 0.3, plo.z + 2.0)], 0.6, KAB["s"])  # − : gövde boyunca arka uca
# J3 -> enkoder: 5 kablo (A, C, B + düğmenin 2 ucu)
lo3, hi3 = wbox_(meshler("J3")); c3 = (lo3 + hi3) / 2
kutu("Encoder_Plug", (hi3.x, c3.y - 3.0, c3.z - 1.4), (hi3.x + 4.2, c3.y + 3.0, c3.z + 1.4), M_FIS)
pinler = []
for ad in ("enc_pin_0", "enc_pin_1", "enc_pin_2", "enc_sw_pin_0", "enc_sw_pin_1"):
    o = bpy.data.objects.get(ad)
    if o: l, h = wbox_([o]); pinler.append(Vector(((l.x + h.x) / 2, (l.y + h.y) / 2, l.z)))
xe3 = hi3.x + 4.2
renk = ["s", "k", "y", "g", "m"]
for i, pn in enumerate(sorted(pinler, key=lambda v: (v.y, v.x))):
    y0 = c3.y + (i - 2) * 1.0
    yan = -3.5 if pn.y < 93.0 else 3.5   # enkoder gövdesinin ön/arka tarafı
    kablo(f"Cable_Encoder_{i}", [(xe3, y0, c3.z), (xe3 + 2.5, y0, c3.z - 0.5), (pn.x - 2.0, pn.y + yan, pn.z - 2.0),
                                (pn.x, pn.y + yan * 0.3, pn.z - 1.2), (pn.x, pn.y, pn.z + 0.3)], 0.35, KAB[renk[i]])
print("KABLO", "J1", [round(x, 1) for x in c1], "J3", [round(x, 1) for x in c3], "enk_pin", len(pinler))

# --- 4. hareketli parçaların orijinini geometri merkezine al (uygulamalar node.position kullanıyor)
def origin_center(o):
    if o.type != 'MESH': return
    bb = [Vector(v) for v in o.bound_box]
    c = sum(bb, Vector()) / 8
    o.data.transform(Matrix.Translation(-c))
    o.matrix_world = o.matrix_world @ Matrix.Translation(c)

for o in bpy.data.objects:
    if o.name.startswith(("HE_KEY_", "Case_", "Switch_Plate", "Battery", "Layer_LED_Diffuser")) or o.name in ("Node1_001", "Cylinder"):
        origin_center(o)
# switch sapları MX12 grubunda (patlatılmış görünümde switch'te kalır); uygulamalar basışta
# HallStem_XX'i HE_KEY_XX ile aynı miktar indirir.
bpy.context.view_layer.update()
for ref, ch in kanal.items():
    k = obj(f"HE_KEY_{ch:02d}"); x, y = MX[ref]
    st = bpy.data.objects.new(f"HallStem_{ch:02d}", stem_mesh); sc.collection.objects.link(st)
    st.location = (x + hall_dxy.x, y + hall_dxy.y, HALL_ALT)
    bpy.context.view_layer.update()
    mw = st.matrix_world.copy(); st.parent = sw_grup; st.matrix_world = mw
# grupların orijini: içeriklerinin merkezi
def group_center(g):
    bpy.context.view_layer.update()   # yeni oluşturulan nesnelerin matrix_world'ü güncel olsun
    ch = list(g.children)
    meshes = [c for c in g.children_recursive if c.type == 'MESH']
    pts = [c.matrix_world @ Vector(v) for c in meshes for v in c.bound_box]
    cen = sum(pts, Vector()) / len(pts)
    mw = {c: c.matrix_world.copy() for c in ch}
    g.location = cen
    bpy.context.view_layer.update()
    for c in ch:
        c.matrix_parent_inverse = g.matrix_world.inverted()
        c.matrix_world = mw[c]
group_center(sw_grup); group_center(enc)

# --- 5. ölçek + öteleme: tüm üst düzey nesneleri metreye taşı
bpy.context.view_layer.update()
T = Matrix.Translation(OFFSET) @ Matrix.Scale(S, 4)
tops = [o for o in bpy.data.objects if o.parent is None]
for o in tops:
    o.matrix_world = T @ o.matrix_world
bpy.context.view_layer.update()
# ölçeği mesh'lere uygula (USD/SceneKit'te 0.001 ölçekli düğüm kalmasın)
bpy.ops.object.select_all(action='DESELECT')
for o in bpy.data.objects:
    o.select_set(True)
bpy.context.view_layer.objects.active = tops[0]
bpy.ops.object.make_single_user(object=True, obdata=True)   # bağlı kopyalara ölçek uygulanabilsin
bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
sc.unit_settings.scale_length = 1.0

# --- 6. rapor: uygulama sabitleri için ölçüler
def wbb(o):
    pts = [o.matrix_world @ Vector(v) for v in o.bound_box]
    return [min(p[i] for p in pts) for i in range(3)], [max(p[i] for p in pts) for i in range(3)]
olc = {"keys": {}, "layer_leds": {}}
for i in range(12):
    o = obj(f"HE_KEY_{i:02d}"); lo, hi = wbb(o)
    olc["keys"][i] = {"pos": list(o.matrix_world.translation), "z_alt": lo[2], "z_ust": hi[2], "boy": [hi[0]-lo[0], hi[1]-lo[1]]}
for i in range(4):
    olc["layer_leds"][i] = list(obj(f"LAYER_LED_{i}").matrix_world.translation)
for n in ["Case_Top", "Case_Bottom", "Switch_Plate", "Node1_001", "Cylinder"]:
    lo, hi = wbb(obj(n)); olc[n] = {"min": lo, "max": hi}
json.dump(olc, open(os.path.join(HERE, "olculer.json"), "w"), indent=1)

# --- 7. dışa aktar
bpy.ops.object.select_all(action='DESELECT')
bpy.ops.export_scene.gltf(filepath=OUT_GLB, export_format='GLB', use_selection=False,
                          export_apply=True, export_yup=True, export_extras=False,
                          export_draco_mesh_compression_enable=False,
                          export_image_format='JPEG', export_jpeg_quality=92)
bpy.ops.wm.usd_export(filepath=OUT_USDZ, selected_objects_only=False, export_animation=False,
                      export_materials=True, root_prim_path="/root")
bpy.ops.wm.save_as_mainfile(filepath=OUT_BLEND, copy=True)
print("CIKTI", OUT_GLB, OUT_USDZ, OUT_BLEND)
print("KANAL", json.dumps(kanal))
