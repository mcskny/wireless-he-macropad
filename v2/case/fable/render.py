# Önizleme render'ları.  Blender -b kasa_v2.blend --python render.py -- [hizli|son]
import bpy, math, os, sys
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from ortak import *
mode = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "hizli"
OUT = os.path.join(HERE, "onizleme"); os.makedirs(OUT, exist_ok=True)
sc = bpy.context.scene
sc.render.image_settings.file_format = 'PNG'
sc.render.resolution_x, sc.render.resolution_y = (1600, 1100)
if mode == "son":
    sc.render.engine = 'BLENDER_EEVEE'
    try:
        sc.eevee.taa_render_samples = 64
        sc.eevee.use_shadows = True
        sc.eevee.use_raytracing = True
    except Exception: pass
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.82, 0.84, 0.88, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    for nm, loc, en, sz in (("key", (-150, -220, 260), 9e6, 250), ("fill", (260, -60, 140), 3e6, 300), ("rim", (60, 300, 200), 4e6, 200)):
        l = bpy.data.lights.new(nm, 'AREA'); l.energy = en; l.size = sz
        o = bpy.data.objects.new(nm, l); sc.collection.objects.link(o); o.location = loc
        o.rotation_euler = (Vector((44, 50, 0)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    sc.view_settings.view_transform = 'AgX'
else:
    sc.render.engine = 'BLENDER_WORKBENCH'
    sh = sc.display.shading; sh.light = 'STUDIO'; sh.color_type = 'MATERIAL'
    sh.show_cavity = True; sh.cavity_type = 'BOTH'; sh.show_shadows = False; sh.show_specular_highlight = True
    sh.show_object_outline = True
    sc.display.shading.background_type = 'VIEWPORT' if hasattr(sc.display.shading, 'background_type') else None

cam_d = bpy.data.cameras.new("cam"); cam = bpy.data.objects.new("cam", cam_d); sc.collection.objects.link(cam); sc.camera = cam
cam_d.clip_start = 1; cam_d.clip_end = 5000

def show_only(names_or_colls):
    vis = set()
    for o in bpy.data.objects:
        o.hide_render = True
    for key in names_or_colls:
        c = bpy.data.collections.get(key)
        if c:
            for o in c.all_objects: vis.add(o)
        elif bpy.data.objects.get(key): vis.add(bpy.data.objects[key])
    for o in vis:
        if o.type in ('MESH',): o.hide_render = False
    for o in bpy.data.objects:
        if o.type == 'LIGHT': o.hide_render = False
        if "(YOK SAYILDI)" in o.name or o.name.startswith("chk_") or "nominal" in o.name: o.hide_render = True

ONLY_SEC = "kesit" in sys.argv
def shot(name, loc, tgt, lens=55, ortho=None):
    if ONLY_SEC and int(name[:2]) < 11: return
    cam.location = Vector(loc)
    cam.rotation_euler = (Vector(tgt) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    if ortho: cam_d.type = 'ORTHO'; cam_d.ortho_scale = ortho
    else: cam_d.type = 'PERSP'; cam_d.lens = lens
    sc.render.filepath = os.path.join(OUT, name); bpy.ops.render.render(write_still=True)

KART = "KART (dokunma)"
ALL = ["KASA (fable)", "PLAKA (fable)", "ENCODER + DUGME", "PIL 18650", "GORSEL (kapak, switch, kablo)", KART]
C = (44, 52, 4)
for o in bpy.data.objects:
    if o.name.startswith("led_tipa"): o.hide_render = True

# 1) izometrik montaj
show_only(ALL)
for o in bpy.data.objects:
    if o.name.startswith("led_tipa"): o.hide_render = True
shot("01_izometrik.png", (210, -170, 190), C, lens=60)
shot("02_izometrik_arka.png", (-150, 300, 160), C, lens=60)
# 2) üstten
shot("03_ustten.png", (44, 52, 400), (44, 52, 0), ortho=135)
# 3) yandan
shot("04_onden.png", (44, -400, 6), (44, 0, 6), ortho=110)
shot("05_sagdan.png", (400, 52, 6), (0, 52, 6), ortho=135)
# 4) üst kapaksız (iç yerleşim)
show_only([c for c in ALL if c != "KASA (fable)"] + ["alt_kapak"])
shot("06_ic_yerlesim.png", (190, -150, 210), C, lens=60)
show_only(["alt_kapak", "PIL 18650", "ENCODER + DUGME"])
shot("07_alt_kapak_pil.png", (180, -120, 200), C, lens=55)
# 5) patlatılmış
offs = {"ust_kapak": 60, "ENCODER + DUGME": 75, "PLAKA (fable)": 30, "GORSEL (kapak, switch, kablo)": 30, KART: 12, "PIL 18650": 0}
moved = []
def move(key, dz):
    c = bpy.data.collections.get(key)
    objs = list(c.all_objects) if c else [bpy.data.objects[key]]
    for o in objs:
        if o.parent is None: o.location.z += dz; moved.append((o, dz))
show_only(ALL)
for o in bpy.data.objects:
    if o.name.startswith("led_tipa"): o.hide_render = True
for k, dz in offs.items(): move(k, dz)
for o in bpy.data.objects:
    if o.name.startswith("kablo"): o.hide_render = True
shot("08_patlatilmis.png", (260, -230, 230), (44, 52, 35), lens=50)
for o, dz in moved: o.location.z -= dz
# 6) üst kapak alttan
show_only(["ust_kapak"])
shot("09_ust_kapak_alttan.png", (170, -120, -190), C, lens=55)
show_only(["alt_kapak"])
shot("10_alt_kapak_alttan.png", (170, -140, -200), C, lens=55)

# 7) kesitler: kopyalar yarı-uzay kutusuyla kesilir
M_KESIT_K = mat("kesit_kasa", (0.95, 0.45, 0.1, 1))
M_KESIT = mat("kesit_parca", (0.2, 0.55, 0.95, 1))
def section(name, axis, val, keep_side, view_loc, view_tgt, ortho, extra_hide=()):
    copies = []
    kart_gizli = []
    for o in bpy.data.collections[KART].all_objects:
        if not o.hide_render: o.hide_render = True; kart_gizli.append(o)
    px = box("kart_vekil", 0, 65, 0, 100.2, 0, 1.6, bpy.data.collections[KART], mat("kart_yesil", (0.05, 0.35, 0.15, 1)))
    srcs = [o for o in bpy.data.objects if o.type == 'MESH' and not o.hide_render]
    for o in srcs:
        d = dup(o, o.name + "_kes", o.users_collection[0])
        big = 1000
        # keep_side: -1 -> eksenin küçük tarafı kaldırılır (kamera o tarafta), +1 -> büyük tarafı kaldırılır
        lo, hi = (-big, val) if keep_side < 0 else (val, big)
        if axis == 'X':
            cut = box("_c", lo, hi, -big, big, -big, big)
        else:
            cut = box("_c", -big, big, lo, hi, -big, big)
        boolean(d, cut, 'DIFFERENCE')
        # kesit yüzlerini renklendir
        mk = M_KESIT_K if d.name.startswith(("ust_kapak", "alt_kapak")) else M_KESIT
        d.data.materials.append(mk); mi = len(d.data.materials) - 1
        ax = 0 if axis == 'X' else 1
        for pl in d.data.polygons:
            if all(abs(d.data.vertices[v].co[ax] - val) < 1e-3 for v in pl.vertices): pl.material_index = mi
        o.hide_render = True; copies.append((o, d))
    shot(name, view_loc, view_tgt, ortho=ortho)
    for o, d in copies:
        o.hide_render = False; delete(d)
    delete(bpy.data.objects["kart_vekil"])
    for o in kart_gizli: o.hide_render = False

show_only(ALL)
for o in bpy.data.objects:
    if o.name.startswith("led_tipa") or o.name.startswith("kablo"): o.hide_render = True
# encoder/düğme kesiti (Y = E_Y düzlemi), önden bakış
section("11_kesit_encoder.png", 'Y', 93.0, -1, (78, -300, 4), (78, 93, 4), 46)
# LED kanalları kesiti (Y = D9) ve (X = 24,3) yandan
section("12_kesit_led_D9.png", 'Y', 92.27, -1, (22, -300, 7), (22, 92, 7), 26)
section("13_kesit_led_boyuna.png", 'X', 25.7, 1, (400, 90, 7), (0, 90, 7), 34)
# genel kesit: tuş sırası + pil (Y = 47,8)
section("14_kesit_tus_pil.png", 'Y', 47.8, -1, (44, -400, 2), (44, 47.8, 2), 104)
# USB ve J4 kesitleri
section("15_kesit_usb.png", 'X', 26.5, 1, (400, 100, -1), (0, 100, -1), 34)
section("16_kesit_on_tirnak.png", 'X', 15.0, 1, (400, 0, 0), (0, 0, 0), 30)
# LED bölgesi yakın, üstten (ortografik)
show_only(ALL)
for o in bpy.data.objects:
    if o.name.startswith("led_tipa") or o.name.startswith("kablo"): o.hide_render = True
ONLY_SEC_OLD = ONLY_SEC; ONLY_SEC = False
shot("18_led_bolgesi_ustten.png", (20, 90, 300), (20, 90, 0), ortho=34)
show_only(ALL); bpy.data.objects["kapak_SW2"].hide_render = True
for o in bpy.data.objects:
    if o.name.startswith("led_tipa") or o.name.startswith("kablo"): o.hide_render = True
shot("19_led_bolgesi_kapaksiz.png", (20, 90, 300), (20, 90, 0), ortho=34)
show_only(ALL)
for o in bpy.data.objects:
    if o.name.startswith("led_tipa") or o.name.startswith("kablo"): o.hide_render = True
shot("20_ustten_onden_izometrik.png", (44, -95, 165), (40, 50, 8), lens=45)
print("RENDER BITTI")
