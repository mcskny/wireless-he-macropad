# Ortak geometri yardımcıları (Blender bpy/bmesh). Birim: mm (1 BU = 1 mm, scale_length 0.001).
# kasa_govde.py, dogrula.py ve render.py tarafından içe aktarılır.
import bpy, bmesh, math
from mathutils import Vector

# ---------------------------------------------------------------- 2B profiller
def rrect(x0, y0, x1, y1, r, n=10):
    """Köşeleri r yarıçaplı dikdörtgen (CCW). Her köşede n+1 nokta -> sabit nokta sayısı."""
    r = max(min(r, (x1 - x0) / 2 - 1e-4, (y1 - y0) / 2 - 1e-4), 1e-3)
    pts = []
    for (cx, cy, a0) in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts

def circle(cx, cy, r, n=64):
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]

def stadium(cx, cy, L, W, n=10, axis='X'):
    """Uzunluk L, genişlik W, uçları yarım daire."""
    r = W / 2; h = L / 2 - r
    pts = []
    for i in range(n + 1):
        a = math.radians(-90 + 180 * i / n); pts.append((h + r * math.cos(a), r * math.sin(a)))
    for i in range(n + 1):
        a = math.radians(90 + 180 * i / n); pts.append((-h + r * math.cos(a), r * math.sin(a)))
    if axis == 'Y':
        pts = [(-y, x) for x, y in pts]
    return [(cx + x, cy + y) for x, y in pts]

def hexagon(cx, cy, af):
    R = af / 2 / math.cos(math.radians(30))
    return [(cx + R * math.cos(math.radians(30 + 60 * i)), cy + R * math.sin(math.radians(30 + 60 * i))) for i in range(6)]

# ---------------------------------------------------------------- koleksiyon / malzeme
def coll(name, parent=None, color=None):
    c = bpy.data.collections.get(name)
    if c is None:
        c = bpy.data.collections.new(name)
        (parent or bpy.context.scene.collection).children.link(c)
    if color: c.color_tag = color
    return c

def mat(name, rgba, metal=0.0, rough=0.5, alpha=None):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = rgba
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    if b:
        b.inputs["Base Color"].default_value = rgba
        b.inputs["Metallic"].default_value = metal
        b.inputs["Roughness"].default_value = rough
        if alpha is not None:
            b.inputs["Alpha"].default_value = alpha
            try: m.surface_render_method = 'BLENDED'
            except Exception: pass
    m.metallic = metal; m.roughness = rough
    return m

# ---------------------------------------------------------------- katı oluşturma
def _new_obj(name, bm, c=None, m=None):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me)
    (c or bpy.context.scene.collection).objects.link(o)
    if m: o.data.materials.append(m)
    return o

def loft(name, loops, c=None, m=None):
    """loops: [[(x,y,z),...], ...] aynı nokta sayılı kapalı halkalar, alttan üste. Uçlar kapatılır."""
    bm = bmesh.new()
    vl = [[bm.verts.new(p) for p in L] for L in loops]
    n = len(loops[0])
    for a, b in zip(vl[:-1], vl[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    f0 = bm.faces.new(list(reversed(vl[0]))); f1 = bm.faces.new(vl[-1])
    bmesh.ops.triangulate(bm, faces=[f0, f1])
    return _new_obj(name, bm, c, m)

def prism(name, poly, a0, a1, axis='Z', c=None, m=None):
    """poly 2B (u,v); axis='Z': (u,v)=(x,y), z a0..a1; axis='Y': (u,v)=(x,z), y a0..a1; axis='X': (u,v)=(y,z)."""
    def P(u, v, w):
        if axis == 'Z': return (u, v, w)
        if axis == 'Y': return (u, w, v)
        return (w, u, v)
    return loft(name, [[P(u, v, a0) for u, v in poly], [P(u, v, a1) for u, v in poly]], c, m)

def box(name, x0, x1, y0, y1, z0, z1, c=None, m=None):
    return prism(name, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], z0, z1, 'Z', c, m)

def cyl(name, cx, cy, r, z0, z1, n=64, c=None, m=None):
    return prism(name, circle(cx, cy, r, n), z0, z1, 'Z', c, m)

def cyl_axis(name, p0, p1, r, n=32, c=None, m=None):
    """p0->p1 ekseni boyunca silindir."""
    v = Vector(p1) - Vector(p0); L = v.length
    o = cyl(name, 0, 0, r, 0, L, n, c, m)
    q = v.normalized().to_track_quat('Z', 'Y')
    o.rotation_mode = 'QUATERNION'; o.rotation_quaternion = q; o.location = Vector(p0)
    apply_tf(o)
    return o

def apply_tf(o):
    """Konum/dönüş/ölçeği doğrudan ağa uygular (arka planda matrix_world güncel olmayabilir)."""
    from mathutils import Matrix
    if o.rotation_mode == 'QUATERNION': R = o.rotation_quaternion.to_matrix().to_4x4()
    else: R = o.rotation_euler.to_matrix().to_4x4()
    M = Matrix.Translation(o.location) @ R @ Matrix.Diagonal((*o.scale, 1.0))
    o.data.transform(M)
    o.location = (0, 0, 0); o.rotation_mode = 'XYZ'; o.rotation_euler = (0, 0, 0); o.scale = (1, 1, 1)

# ---------------------------------------------------------------- boolean
def boolean(target, cutter, op='DIFFERENCE', keep=False):
    mod = target.modifiers.new("b", 'BOOLEAN')
    mod.operation = op; mod.solver = 'MANIFOLD'; mod.object = cutter
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(target.evaluated_get(dg))
    target.modifiers.remove(mod)
    old = target.data; target.data = me
    if old.users == 0: bpy.data.meshes.remove(old)
    if not keep: delete(cutter)
    return target

def union_all(target, objs, keep=False):
    for o in objs: boolean(target, o, 'UNION', keep)
    return target

def cut_all(target, objs, keep=False):
    for o in objs: boolean(target, o, 'DIFFERENCE', keep)
    return target

def delete(o):
    me = o.data if o.type == 'MESH' else None
    bpy.data.objects.remove(o, do_unlink=True)
    if me is not None and me.users == 0: bpy.data.meshes.remove(me)

def dup(o, name, c=None):
    n = o.copy(); n.data = o.data.copy(); n.name = name
    for m in list(n.modifiers): n.modifiers.remove(m)
    (c or bpy.context.scene.collection).objects.link(n)
    return n

# ---------------------------------------------------------------- ölçüm
def bm_of(o):
    bm = bmesh.new(); bm.from_mesh(o.data); bm.transform(o.matrix_world); return bm

def volume(o):
    bm = bm_of(o); v = bm.calc_volume(signed=False); bm.free(); return v

def manifold_report(o):
    bm = bm_of(o)
    nm_e = sum(1 for e in bm.edges if not e.is_manifold)
    nm_v = sum(1 for v in bm.verts if not v.is_manifold)
    bnd = sum(1 for e in bm.edges if e.is_boundary)
    vol = bm.calc_volume(signed=True)
    r = dict(tris=len(bm.faces), nonmanifold_edges=nm_e, nonmanifold_verts=nm_v, boundary_edges=bnd, volume_mm3=round(vol, 2))
    bm.free(); return r

def bbox(o):
    ws = [o.matrix_world @ Vector(c) for c in o.bound_box]
    return [min(v[i] for v in ws) for i in range(3)], [max(v[i] for v in ws) for i in range(3)]

def intersect_volume(a, b):
    """a ∩ b hacmi (mm³). İki girdi değişmez."""
    ta = dup(a, "_tmp_a"); tb = dup(b, "_tmp_b")
    boolean(ta, tb, 'INTERSECT')
    v = volume(ta) if len(ta.data.polygons) else 0.0
    delete(ta)
    return v
