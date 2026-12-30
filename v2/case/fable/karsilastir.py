# v1 ile v2'yi aynı açı ve ayarlarla render eder (Workbench): onizleme/v1_karsilastirma_*.png
# Blender -b <dosya> --python karsilastir.py -- <v1|v2>
import bpy, sys, os
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "onizleme"); os.makedirs(OUT, exist_ok=True)
which = sys.argv[sys.argv.index("--") + 1]
sc = bpy.context.scene; sc.render.engine = 'BLENDER_WORKBENCH'; sc.render.image_settings.media_type = 'IMAGE'; sc.render.image_settings.file_format = 'PNG'
sc.render.resolution_x, sc.render.resolution_y = 1000, 760; sc.render.film_transparent = True
sh = sc.display.shading; sh.light = 'STUDIO'; sh.color_type = 'SINGLE'; sh.single_color = (0.8, 0.8, 0.78); sh.show_cavity = True; sh.cavity_type = 'BOTH'
k = 0.001 if which == "v1" else 1.0
if which == "v1":
    c = Vector((0.0085, 0.0006, 0.004))
    for o in sc.objects:
        if o.name in ("Plane",): o.hide_render = True
else:
    c = Vector((44.25, 51.75, 4.0))
    keep = ("KASA (fable)", "PLAKA (fable)", "ENCODER + DUGME", "GORSEL (kapak, switch, kablo)")
    for o in bpy.data.objects:
        o.hide_render = not any(col.name in keep for col in o.users_collection) or o.name.startswith(("kablo", "led_tipa"))
cd = bpy.data.cameras.new("c"); cam = bpy.data.objects.new("c", cd); sc.collection.objects.link(cam); sc.camera = cam
cd.clip_start = 1 * k; cd.clip_end = 5000 * k
for nm, off, ortho in (("iso", Vector((150, -205, 190)), None), ("ust", Vector((0, 0, 400)), 128)):
    cam.location = c + off * k
    cam.rotation_euler = (c - cam.location).to_track_quat('-Z', 'Y').to_euler()
    if ortho: cd.type = 'ORTHO'; cd.ortho_scale = ortho * k
    else: cd.type = 'PERSP'; cd.lens = 55
    sc.render.filepath = os.path.join(OUT, f"_kars_{which}_{nm}.png"); bpy.ops.render.render(write_still=True)
