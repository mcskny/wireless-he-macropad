"""(Blender) Uygulama modelinden (macropad_v2_uygulama.blend) kartın üst yüz parçalarının PCB üstünden yüksekliğini (mm) yazar.
Çalıştır: Blender -b v2/case/uygulama_modeli/macropad_v2_uygulama.blend --python v2/case/kopuk/parca_yukseklik.py"""
import bpy, json, os
from mathutils import Vector
k = bpy.data.objects["Node_0"]
pcb = max([o for o in k.children_recursive if o.type == 'MESH'], key=lambda o: o.dimensions.x * o.dimensions.y)
zt = max((pcb.matrix_world @ Vector(v)).z for v in pcb.bound_box)
h = {}
for o in k.children:
    ms = [o] if o.type == 'MESH' else []
    ms += [c for c in o.children_recursive if c.type == 'MESH']
    if not ms or o == pcb: continue
    z = max((m.matrix_world @ Vector(v)).z for m in ms for v in m.bound_box)
    ref = o.name.split(".")[0]
    h[ref] = max(h.get(ref, 0), round((z - zt) * 1000, 2))
out = os.path.join(os.path.dirname(bpy.data.filepath), "..", "kopuk", "parca_yukseklik.json")
json.dump(h, open(out, "w"), indent=0, sort_keys=True); print("YUKSEKLIK", len(h))
