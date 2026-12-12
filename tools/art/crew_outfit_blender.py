"""The restoration crew's work outfit, put together in Blender from the game's own pieces (the
concept: base outfit + carpenter / labourer / foreman variants) and written out as a Fallout 4
outfit mesh with PyNifly.

  shirt, jeans  the settlers' work shirt and trousers (ClothesWastelandCommon: a collared shirt
             with rolled sleeves, work trousers, boots); crew_outfit_textures.py makes the shirt
             tan canvas with two chest pockets and the trousers blue denim with leather knee
             patches (painted where this script says they go: marks_<m|f>.json)
  vest       new: a denim work vest (base, labourer): the shirt's own body faces without the
             sleeves and the collar, a V at the neck, a little off the shirt, ending at the belt;
             same UVs as the shirt, its own texture (Vest: pockets, the button line, the emblem)
  belt       new: a leather belt round the trousers' top with a metal buckle and leather pouches
             (every variant), the carpenter's hammer hung at his right hip
  suspenders new: leather straps over the shoulders, crossed on the back (carpenter: his apron's)
  bandana    the game's bandana (Armor\\DogGear), brought down from the mouth and tied round the
             neck, colonial blue: labourer
  apron      new: a leather work apron (carpenter), laid on the outfit's front, skinned with the
             outfit's own weights; the emblem on the bib
  armband    new: a band round the left upper arm (foreman), cut out of the sleeve itself with its
             weights, the emblem on its outer side
  clipboard  the game's clipboard (Props\\Clipboard), flat against the left hip behind the belt
             (foreman), on the pelvis; pencils in his right breast pocket

Gloves and hats are not built here: the outfit's records use the game's own meshes for them
(Sturges's gloves, the hard hat, the Minutemen hat).

Writes <assets>\\Meshes\\DPLC\\Crew\\<Variant><M|F>.nif (variant "base": <art>\\preview\\Base<M|F>.nif,
for the previews only), <art>\\uv_shirt_/uv_trousers_<m|f>.json (the cloth's UV triangles) and
<art>\\marks_<m|f>.json (where the pockets, the emblem, the buttons and the knee patches go in UV).

usage: blender -b --factory-startup -P tools/art/crew_outfit_blender.py -- <art> <assets> <m|f> <base|carpenter|labourer|foreman>
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

args = sys.argv[sys.argv.index("--") + 1:]
ART, ASSETS = (os.path.abspath(a) for a in args[:2])
SEX, VARIANT = args[2], args[3]
F = SEX == "f"
NAME = {"base": "Base", "carpenter": "Carpenter", "labourer": "Labourer", "foreman": "Foreman"}[VARIANT] + ("F" if F else "M")
OUT = (os.path.join(ART, "preview", NAME + ".nif") if VARIANT == "base"
       else os.path.join(ASSETS, "Meshes", "DPLC", "Crew", NAME + ".nif"))

BASE = "meshes\\clothes\\wastelandcommon\\" + ("outfitf.nif" if F else "outfitm.nif")
BANDANA = "meshes\\armor\\doggear\\" + ("bandanaf.nif" if F else "bandanam.nif")  # AA_Bandana
CLIPBOARD = "meshes\\props\\clipboard.nif"          # Clipboard01
PENCIL = "meshes\\animobjects\\animobjectpencil.nif"  # Pencil
HAMMER = "meshes\\animobjects\\animobjecthammer.nif"  # the hammer the kneeling hammer furniture gives

# our materials (crew_outfit_textures.py writes them and their textures)
MAT_SHIRT = ("Materials\\DPLC\\Crew\\MinutemanWork.BGSM", "textures\\DPLC\\Crew\\MinutemanWork")
MAT_VEST = ("Materials\\DPLC\\Crew\\Vest.BGSM", "textures\\DPLC\\Crew\\Vest")
MAT_BANDANA = ("Materials\\DPLC\\Crew\\Bandana.BGSM", "textures\\DPLC\\Crew\\Bandana")
MAT_APRON = ("Materials\\DPLC\\Crew\\Apron.BGSM", "textures\\DPLC\\Crew\\Apron")
MAT_LEATHER = ("Materials\\DPLC\\Crew\\Leather.BGSM", "textures\\DPLC\\Crew\\Leather")
MAT_METAL = ("Materials\\DPLC\\Crew\\Metal.BGSM", "textures\\DPLC\\Crew\\Metal")
MAT_BELT = ("Materials\\DPLC\\Crew\\Belt.BGSM", "textures\\DPLC\\Crew\\Belt")
MAT_POUCH = ("Materials\\DPLC\\Crew\\Pouch.BGSM", "textures\\DPLC\\Crew\\Pouch")
MAT_ARMBAND = ("Materials\\DPLC\\Crew\\Armband.BGSM", "textures\\DPLC\\Crew\\Armband")
VEST = VARIANT in ("base", "labourer")

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.preferences.addon_enable(module="io_scene_nifly")
os.chdir(ART)  # PyNifly finds the textures against the folder that holds meshes\ and textures\


def load(rel):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.pynifly(filepath=os.path.join(ART, rel))
    return [o for o in bpy.data.objects if o not in before]


def drop(objs):
    for o in objs:
        bpy.data.objects.remove(o, do_unlink=True)


def physics(o):
    # (and a prop's collision shape, bhkPhysicsSystem: taken for the pencil itself, it hid it)
    return o.type == "MESH" and (o.name.startswith("Collidable") or o.name.startswith("Cloth:") or o.name.startswith("bhk"))


def onto(arma, objs):
    """Meshes skinned to another import's skeleton moved onto ours (the same bone names)."""
    for o in objs:
        mw = o.matrix_world.copy()
        o.parent = arma
        o.matrix_world = mw
        for m in o.modifiers:
            if m.type == "ARMATURE":
                m.object = arma


def keep_parts(o, keep):
    """Of a mesh, only the loose parts keep(lowest z, highest z, middle) allows."""
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.verts.ensure_lookup_table()
    seen, gone = set(), []
    for v in bm.verts:
        if v.index in seen:
            continue
        stack, part = [v], []
        seen.add(v.index)
        while stack:
            x = stack.pop()
            part.append(x)
            for e in x.link_edges:
                y = e.other_vert(x)
                if y.index not in seen:
                    seen.add(y.index)
                    stack.append(y)
        zs = [(o.matrix_world @ p.co).z for p in part]
        if not keep(min(zs), max(zs), sum(zs) / len(zs)):
            gone.extend(part)
    bmesh.ops.delete(bm, geom=gone, context="VERTS")
    bm.to_mesh(o.data)
    bm.free()
    o.data.update()
    return len(gone)


def set_material(o, mat_path, tex_base):
    """Our material and textures on a mesh: the custom properties PyNifly writes and the image
    nodes it may read the texture names from (as for the supply crate)."""
    for mat in o.data.materials:
        if not mat:
            continue
        mat["BS_Shader_Block_Name"] = "BSLightingShaderProperty"
        mat["BSLSP_Shader_Name"] = mat_path
        mat["BSShaderTextureSet_Diffuse"] = tex_base + "_d.dds"
        mat["BSShaderTextureSet_Normal"] = tex_base + "_n.dds"
        mat["BSShaderTextureSet_Specular"] = tex_base + "_s.dds"
        if not mat.node_tree:
            continue
        for node in mat.node_tree.nodes:
            if node.type == "TEX_IMAGE" and node.image:
                stem = os.path.splitext(os.path.basename(node.image.filepath))[0].lower()
                for k in ("d", "n", "s"):
                    if stem.endswith("_" + k):
                        node.image.filepath = os.path.join(ART, tex_base.lower() + "_" + k + ".png")


# ---- the base outfit and its skeleton
base = load(BASE)
arma = next(o for o in base if o.type == "ARMATURE")
drop([o for o in base if physics(o)])
outfit = max((o for o in bpy.data.objects if o.type == "MESH" and "Body" not in o.name),  # only the base is in yet
             key=lambda o: len(o.data.vertices))
body = [o for o in bpy.data.objects if o.type == "MESH" and "Body" in o.name]
set_material(outfit, *MAT_SHIRT)


def drop_scraps(o):
    """The settlers' shirt has torn threads standing on its shoulder seams: loose scraps of a few
    faces each. The crew's shirt is whole: they go (in the game they looked like ragged seams)."""
    bm = bmesh.new()
    bm.from_mesh(o.data)
    welded = {}  # points at one place are one point (the cloth is split along its UV seams)
    for v in bm.verts:
        welded.setdefault(tuple(round(x, 2) for x in v.co), []).append(v)
    seen, gone = set(), []
    for f0 in bm.faces:
        if f0 in seen:
            continue
        stack, part = [f0], []
        seen.add(f0)
        while stack:
            fc = stack.pop()
            part.append(fc)
            for v in fc.verts:
                for w in welded[tuple(round(x, 2) for x in v.co)]:
                    for g in w.link_faces:
                        if g not in seen:
                            seen.add(g)
                            stack.append(g)
        if len(part) < 20 and min((o.matrix_world @ v.co).z for fc in part for v in fc.verts) > 100.0:
            gone += part
    count = len(gone)
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    bm.to_mesh(o.data)
    bm.free()
    o.data.update()
    return count


print("shoulder seams:", drop_scraps(outfit), "faces of torn threads off")
print("base:", outfit.name, [b.name for b in body], "bones", len(arma.data.bones))

# the trousers' UV triangles (faces below LOWER_Z), for the recolour
# by the outfit's UV islands (pieces of cloth in the texture): a piece that reaches up past the
# chest is the shirt (its hem hangs over the trousers: a height alone cannot tell them apart),
# one between the boots and the waist the trousers; the boots and the forearms' wraps keep theirs
uv = outfit.data.uv_layers.active.data
polys = outfit.data.polygons
parent = list(range(len(polys)))
def find(i):
    while parent[i] != i:
        parent[i] = parent[parent[i]]
        i = parent[i]
    return i
edge_owner = {}
loops = outfit.data.loops
for p in polys:
    li_list = list(p.loop_indices)
    for k, li in enumerate(li_list):
        nxt = li_list[(k + 1) % len(li_list)]
        a, b = loops[li].vertex_index, loops[nxt].vertex_index
        ua = (round(uv[li].uv.x, 5), round(uv[li].uv.y, 5))
        ub = (round(uv[nxt].uv.x, 5), round(uv[nxt].uv.y, 5))
        # an edge whose two ends have the same UVs on both faces: one island (a seam does not)
        key = (a, ua, b, ub) if a < b else (b, ub, a, ua)
        other = edge_owner.get(key)
        if other is not None:
            parent[find(p.index)] = find(other)
        else:
            edge_owner[key] = p.index
islands = {}
for p in polys:
    islands.setdefault(find(p.index), []).append(p)
shirt, trousers, boots = [], [], []
shirt_verts = set()  # the shirt's points, for tucking it in under the belt
trousers_verts = set()  # the trousers' points: where the waist is
shirt_faces = set()  # the shirt's faces: its tails below the belt go
for faces in islands.values():
    cs = [outfit.matrix_world @ f.center for f in faces]
    zmax, zmin = max(c.z for c in cs), min(c.z for c in cs)
    xmax = max(abs(c.x) for c in cs)
    fan = []
    for f in faces:
        loop = [tuple(uv[i].uv) for i in f.loop_indices]
        fan += [[loop[0], loop[k], loop[k + 1]] for k in range(1, len(loop) - 1)]
    if xmax > 27.0 and zmin > 70.0:
        continue            # a forearm's wrap
    if zmax > 98.0:
        shirt += fan
        for f in faces:
            shirt_verts.update(f.vertices)
            shirt_faces.add(f.index)
    elif zmax > 30.0:
        for f in faces:
            trousers_verts.update(f.vertices)
        trousers += fan     # (the waistband, once hidden under the shirt, shows now that it is
                            # tucked in)
    else:
        boots += fan        # all below 30: the boots (made brown leather, as the concept's)
with open(os.path.join(ART, f"uv_boots_{SEX}.json"), "w", encoding="utf-8") as fh:
    json.dump(boots, fh)
with open(os.path.join(ART, f"uv_shirt_{SEX}.json"), "w", encoding="utf-8") as fh:
    json.dump(shirt, fh)
with open(os.path.join(ART, f"uv_trousers_{SEX}.json"), "w", encoding="utf-8") as fh:
    json.dump(trousers, fh)
print(f"uv islands: {len(islands)}, shirt {len(shirt)} tris, trousers {len(trousers)} tris")

# ---- the waist: no game belt (2026-12-06: Sturges's tool belt, made for his overalls, lost its
# strap round these trousers and its pouches hung in the air: "the belt is very bad"); our own
# leather belt goes round the trousers' top (made below, once the apron is on), and the shirt is
# tucked in under the trousers' waistband (drawn inside it, never lifted: lifting it left a gap
# between the shirt and the trousers)
belts = []
mw, inv = outfit.matrix_world, outfit.matrix_world.inverted()
tpts = [mw @ outfit.data.vertices[i].co for i in trousers_verts]
front = [p for p in tpts if abs(p.x) < 10.0 and p.y > 0.0]
BELT_Z = (max(p.z for p in front) - 3.2) if front else 0.0
# the jeans' top dips at the fly: the belt goes low enough to cover it (2026-12-11: the shirt and
# the fly's edges showed under the belt), the vest coming down over the waistband at the sides
fly = [p for p in tpts if abs(p.x) < 2.0 and p.y > 0.0]
if fly and BELT_Z > 0.0:
    fly_top = max(p.z for p in fly)
    print(f"jeans: top {BELT_Z + 3.2:.1f}, at the fly {fly_top:.1f}")
    BELT_Z = min(BELT_Z, fly_top + 0.6)
TOP = max((mw @ v.co).z for v in outfit.data.vertices)  # the collar's top

# ---- where the texture's painted marks go: each a point on the front of the clothes and the UVs a
# unit to its side and a unit up from it (crew_outfit_textures.py fits each mark through those
# three, so a pocket is the same size on the man and the woman whatever their UVs)
from mathutils.geometry import barycentric_transform  # noqa: E402

_mb = bmesh.new()
_mb.from_mesh(outfit.data)
_mb.transform(mw)
bmesh.ops.triangulate(_mb, faces=_mb.faces[:])
_mb.faces.ensure_lookup_table()
_uvl = _mb.loops.layers.uv.active
_mtree = BVHTree.FromBMesh(_mb)


def uv_front(x, z):
    hit = _mtree.ray_cast(Vector((x, 60.0, z)), Vector((0, -1, 0)), 200.0)
    if hit[0] is None:
        return None
    f = _mb.faces[hit[2]]
    a, b, c = (lp.vert.co for lp in f.loops)
    ua, ub, uc = (lp[_uvl].uv.to_3d() for lp in f.loops)
    p = barycentric_transform(hit[0], a, b, c, ua, ub, uc)
    return [round(p.x, 5), round(p.y, 5)]


def mark(x, z, w, h):
    """A mark of w x h units centred at (x, z) on the front: its UV centre and the UVs one unit
    across (+X, the man's left is -X) and one up."""
    c, ax, az = uv_front(x, z), uv_front(x + 1.0, z), uv_front(x, z + 1.0)
    if None in (c, ax, az):
        print("mark missed at", x, z)
        return None
    return {"c": c, "x": ax, "z": az, "w": w, "h": h}


calf = [arma.matrix_world @ arma.data.bones[n].head_local for n in ("Leg_Calf.L", "Leg_Calf.R") if n in arma.data.bones]
z_pocket = TOP * 0.835
marks = {
    # two chest pockets with flaps (the shirt, and the vest over it)
    "pockets": [mark(s * 6.3, z_pocket, 5.2, 5.6) for s in (-1, 1)],
    # the emblem on the vest's left breast, above the pocket
    "emblem": mark(-6.3, z_pocket + 5.6, 4.6, 4.6),
    # the vest's buttons down its front, from the V to the belt
    "buttons": [mark(0.0, z, 0.9, 0.9) for z in [BELT_Z + 3.0 + k * 3.6 for k in range(8)] if z < TOP - 19.0],
    # leather patches on the knees
    "knees": [mark(p.x, p.z + 1.5, 9.5, 12.0) for p in calf],
}
marks = {k: ([m for m in v if m] if isinstance(v, list) else v) for k, v in marks.items()}
with open(os.path.join(ART, f"marks_{SEX}.json"), "w", encoding="utf-8") as fh:
    json.dump(marks, fh)  # (_mb stays: uv_front is used again for the waistband)
print("marks:", {k: (len(v) if isinstance(v, list) else bool(v)) for k, v in marks.items()})

# ---- the vest (base, labourer): the shirt's own body faces (no sleeves, no collar), a V at the
# neck in front, ending at the belt, a little off the shirt with its weights and UVs
if VEST and BELT_Z > 0.0:
    armish = {g.index for g in outfit.vertex_groups
              if any(k in g.name for k in ("UpperArm", "ForeArm", "Arm_Hand", "UpperFat", "UpperTwist"))}

    def arm_weight(vi):
        return sum(g.weight for g in outfit.data.vertices[vi].groups if g.group in armish)

    # the shirt's body roughly (its sleeves by their weights), then cut clean with planes: the hem at
    # the belt, the neck under the collar, the armholes beside the chest, a V in front (faces cut
    # one by one left a saw-toothed edge, 2026-12-11)
    torso = [mw @ outfit.data.vertices[i].co for i in shirt_verts if arm_weight(i) < 0.05]
    chest = [p for p in torso if TOP * 0.76 < p.z < TOP * 0.86]
    X_CUT = (max(abs(p.x) for p in chest) + 0.8) if chest else 15.0
    keep_faces = {f.index for f in outfit.data.polygons
                  if f.index in shirt_faces and (mw @ f.center).z > BELT_Z - 3.0
                  and sum(arm_weight(i) for i in f.vertices) / len(f.vertices) <= 0.6}
    vest = outfit.copy()
    vest.data = outfit.data.copy()
    vest.name = "CrewVest"
    bpy.context.scene.collection.objects.link(vest)
    vb = bmesh.new()
    vb.from_mesh(vest.data)
    vb.faces.ensure_lookup_table()
    bmesh.ops.delete(vb, geom=[fc for fc in vb.faces if fc.index not in keep_faces], context="FACES")
    vb.transform(mw)

    def cut(co, no, clear):
        bmesh.ops.bisect_plane(vb, geom=vb.verts[:] + vb.edges[:] + vb.faces[:], dist=0.0001,
                               plane_co=Vector(co), plane_no=Vector(no).normalized(), clear_outer=clear)

    cut((0, 0, BELT_Z + 0.5), (0, 0, -1), True)
    cut((0, 0, TOP - 6.0), (0, 0, 1), True)
    cut((X_CUT, 0, 0), (1, 0, 0), True)
    cut((-X_CUT, 0, 0), (-1, 0, 0), True)
    v_top = TOP - 19.0  # the V's point
    for s in (1.0, -1.0):  # its two sides: s x = (z - v_top) / 2
        cut((0, 0, v_top), (s, 0, -0.5), False)
    vb.faces.ensure_lookup_table()
    inside = []
    for fc in vb.faces:
        c = fc.calc_center_median()
        if c.y > 0.0 and c.z > v_top and abs(c.x) < (c.z - v_top) * 0.5:
            inside.append(fc)
    bmesh.ops.delete(vb, geom=inside, context="FACES")
    vb.transform(mw.inverted())
    print(f"vest: armholes at x {X_CUT:.1f}, V from {v_top:.1f}")
    vb.normal_update()
    for v in vb.verts:
        v.co += v.normal * 0.55
    vb.to_mesh(vest.data)
    vb.free()
    vest.data.update()
    # a cloth thickness, so its inside shows through the armholes (the skinning taken off while
    # the thickness is made, then put back: the new points keep the weights)
    for m in list(vest.modifiers):
        vest.modifiers.remove(m)
    sol = vest.modifiers.new("thick", "SOLIDIFY")
    sol.thickness = 0.3
    sol.offset = -1.0
    bpy.context.view_layer.objects.active = vest
    bpy.ops.object.modifier_apply(modifier="thick")
    vest.parent = arma
    am = vest.modifiers.new("Armature", "ARMATURE")
    am.object = arma
    vest.data.materials.clear()
    vmat = outfit.data.materials[0].copy()
    for node in (vmat.node_tree.nodes if vmat.node_tree else []):
        if node.type == "TEX_IMAGE" and node.image:
            node.image = node.image.copy()  # its own images: the shirt keeps its own
    vest.data.materials.append(vmat)
    set_material(vest, *MAT_VEST)
    print(f"vest: {len(keep_faces)} of the shirt's faces, {len(vest.data.vertices)} verts")
else:
    vest = None

if BELT_Z > 0.0:
    tb = bmesh.new()
    tb.from_mesh(outfit.data)
    tb.transform(mw)
    bmesh.ops.delete(tb, geom=[fc for fc in tb.faces if not set(v.index for v in fc.verts) <= trousers_verts], context="FACES")
    trousers_tree = BVHTree.FromBMesh(tb)
    tb.free()
    # each point of the shirt below the belt's top drawn in toward the body's middle until it is
    # inside the trousers there (the trousers' outside found by a ray from outside in)
    wpts = [p for p in tpts if abs(p.z - BELT_Z) < 3.0]
    mx = sum(p.x for p in wpts) / max(1, len(wpts))
    my = sum(p.y for p in wpts) / max(1, len(wpts))
    tucked = 0
    for i in shirt_verts:
        v = outfit.data.vertices[i]
        p = mw @ v.co
        if p.z >= BELT_Z + 1.5:
            continue
        d = Vector((p.x - mx, p.y - my, 0.0))
        if d.length < 0.5:
            continue
        d.normalize()
        hit = trousers_tree.ray_cast(Vector((mx, my, p.z)) + d * 60.0, -d, 120.0)
        if hit[0] is None:
            continue
        r_in = (Vector((hit[0].x - mx, hit[0].y - my, 0.0))).length - 0.5
        if (Vector((p.x - mx, p.y - my, 0.0))).length > r_in:
            v.co = inv @ Vector((mx + d.x * r_in, my + d.y * r_in, p.z))
            tucked += 1
    outfit.data.update()
    # what of the shirt still hangs below the belt (its front tails, cut as pieces of their own)
    # is taken off: tucked in, it would be inside the trousers
    ob = bmesh.new()
    ob.from_mesh(outfit.data)
    ob.faces.ensure_lookup_table()
    # (any face of it reaching under the belt's bottom edge: its front hung to the jeans' pockets and
    # stood out over them there, 2026-12-11)
    belt_low = BELT_Z - 1.6

    def zmin(fc):
        return min((mw @ v.co).z for v in fc.verts)

    tails = [fc for fc in ob.faces if fc.index in shirt_faces and zmin(fc) < belt_low]
    # the jeans' waistband trim, a loose piece of its own laid over the jeans' top (the legs' cloth
    # goes up under it): it stood out under the belt; below the belt it goes, the legs' cloth shows
    seen, trim = set(), []
    for f0 in ob.faces:
        if f0.index in seen or f0.index in shirt_faces:
            continue
        stack, part = [f0], []
        seen.add(f0.index)
        while stack:
            fc = stack.pop()
            part.append(fc)
            for e in fc.edges:
                for g in e.link_faces:
                    if g.index not in seen and g.index not in shirt_faces:
                        seen.add(g.index)
                        stack.append(g)
        zs = [(mw @ v.co).z for fc in part for v in fc.verts]
        if min(zs) > 55.0 and max(zs) < BELT_Z + 6.0 and len(part) < 400:
            trim += [fc for fc in part if zmin(fc) < belt_low]
    bmesh.ops.delete(ob, geom=tails + trim, context="FACES_ONLY")
    # the jeans' pocket mouths under the belt: a pale ledge standing out in front where the shirt hid
    # it (2026-12-11; cutting it off opened the pocket's inside, darkening it in the texture darkened
    # other places sharing its UVs): its points moved back behind the jeans' front there
    ob.faces.index_update()
    ob.faces.ensure_lookup_table()
    lips, rest = [], []
    for fc in ob.faces:  # (the shirt has nothing left under the belt: only the jeans there)
        c = mw @ fc.calc_center_median()
        nrm = (mw.to_3x3() @ fc.normal).normalized()
        if 3.0 < abs(c.x) < 13.0 and BELT_Z - 10.0 < c.z < belt_low and c.y > 4.0 and nrm.y > 0.6 and nrm.z > -0.3:
            lips.append(fc)
        else:
            rest.append(fc)
    if lips:
        lip_ids = {fc.index for fc in lips}
        ob2 = ob.copy()
        bmesh.ops.delete(ob2, geom=[fc for fc in ob2.faces if fc.index in lip_ids], context="FACES_ONLY")
        ob2.transform(mw)
        behind = BVHTree.FromBMesh(ob2)
        ob2.free()
        moved = 0
        for v in {v for fc in lips for v in fc.verts}:
            p = mw @ v.co
            hit = behind.ray_cast(Vector((p.x, p.y + 30.0, p.z)), Vector((0, -1, 0)), 60.0)
            if hit[0] is not None and p.y > hit[0].y - 0.3:
                v.co = mw.inverted() @ Vector((p.x, hit[0].y - 0.3, p.z))
                moved += 1
        print(f"pocket mouths: {len(lips)} faces, {moved} points moved behind the jeans' front")
    ob.to_mesh(outfit.data)
    ob.free()
    outfit.data.update()
    print(f"waist at {BELT_Z:.1f}: shirt tucked in, {tucked} points, {len(tails)} shirt faces and {len(trim)} trim faces off under the belt")

# ---- the pieces laid over the clothes (the knee pads of round 2 are now leather patches painted
# on the jeans, as in the concept)
extra = [vest] if vest else []


def surface_tree(objs):
    """One BVH of the given meshes as they stand (world space)."""
    deps = bpy.context.evaluated_depsgraph_get()
    bm = bmesh.new()
    for o in objs:
        ev = o.evaluated_get(deps)
        me = ev.to_mesh()
        part = bmesh.new()
        part.from_mesh(me)
        part.transform(o.matrix_world)
        tmp = bpy.data.meshes.new("tmp")
        part.to_mesh(tmp)
        part.free()
        bm.from_mesh(tmp)
        bpy.data.meshes.remove(tmp)
        ev.to_mesh_clear()
    t = BVHTree.FromBMesh(bm)
    bm.free()
    return t


def push_out(o, tree, margin, rigid_max=400):
    """Nothing of o inside the surface: each loose part a little outside it (2026-12-06: the tool
    belt and the knee pads sank into the work shirt and trousers). A small part (a tool, a
    pouch) is moved out whole, so it keeps its shape; a big one (the belt's strap, a knee pad)
    point by point. Returns how many points moved."""
    mw, inv = o.matrix_world, o.matrix_world.inverted()
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bm.verts.ensure_lookup_table()
    seen, moved = set(), 0
    for v0 in bm.verts:
        if v0.index in seen:
            continue
        stack, part = [v0], []
        seen.add(v0.index)
        while stack:
            x = stack.pop()
            part.append(x)
            for e in x.link_edges:
                y = e.other_vert(x)
                if y.index not in seen:
                    seen.add(y.index)
                    stack.append(y)
        needs = []
        for v in part:
            p = mw @ v.co
            loc, nrm, _, _ = tree.find_nearest(p)
            if loc is None:
                continue
            need = margin - (p - loc).dot(nrm)
            if need > 0.0:
                needs.append((v, nrm.normalized(), need, p))
        if not needs:
            continue
        if len(part) <= rigid_max:
            n = sum((x[1] for x in needs), Vector()).normalized()
            # out whole, but never far: a tool pushed further would hang in the air off the belt
            shift = n * min(max(x[2] for x in needs), 3.0)
            for v in part:
                v.co = inv @ (mw @ v.co + shift)
            moved += len(part)
        else:
            for v, nrm, need, p in needs:
                v.co = inv @ (p + nrm * need)
            moved += len(needs)
    bm.to_mesh(o.data)
    bm.free()
    o.data.update()
    return moved


# the labourer's neckerchief (the concept's: a blue bandana tied round the neck over the collar, its
# point hanging in front): made here, a band round the collar and a triangle down into the vest's V
# (2026-12-11: the game's bandana, a mask over the mouth brought down to the neck, sat above the
# collar in pieces), the outfit's weights, the bandana's cloth
if VARIANT == "labourer":
    pts_all = [mw @ v.co for v in outfit.data.vertices]
    top = max(p.z for p in pts_all)
    ring = [p for p in pts_all if p.z > top - 3.0]
    neck = Vector((sum(p.x for p in ring) / len(ring), sum(p.y for p in ring) / len(ring), top))
    neck_r = sum(((p.x - neck.x) ** 2 + (p.y - neck.y) ** 2) ** 0.5 for p in ring) / len(ring)
    tree_n = surface_tree([outfit] + ([vest] if vest else []))
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    seg = 48
    rows = []
    # on the neck inside the collar, showing over its edge (round the collar it stood like a neck
    # brace, 2026-12-11)
    for z in (top - 2.2, top - 1.2, top - 0.1, top + 0.8):
        zr = min(z, top - 0.8)  # above the collar's edge nothing to rest on: as just under it
        row = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            d = Vector((math.cos(a), math.sin(a), 0.0))
            o_ = Vector((neck.x, neck.y, zr))
            hit = tree_n.ray_cast(o_ + d * 40.0, -d, 80.0)
            r = (hit[0] - o_).dot(d) if hit[0] is not None else neck_r
            # rolled: thickest in the middle of its height
            bulge = 0.35 if z in (top - 1.2, top - 0.1) else 0.0
            row.append(bm.verts.new(Vector((neck.x, neck.y, z)) + d * (max(neck_r * 0.8, r - 1.0) + bulge)))
        rows.append(row)
    for r_ in range(len(rows) - 1):
        for k in range(seg):
            j = (k + 1) % seg
            f = bm.faces.new((rows[r_][k], rows[r_][j], rows[r_ + 1][j], rows[r_ + 1][k]))
            for lp, (u, w) in zip(f.loops, ((k, r_), (k + 1, r_), (k + 1, r_ + 1), (k, r_ + 1))):
                lp[uvl].uv = (u / seg * 2.0, w * 0.12)
    # the point in front: rows from the band's lower edge down into the V, narrowing to a tip, each
    # point laid on the shirt (or the vest) seen from the front, a little off it
    n_rows, n_cols = 10, 8
    z0, z1, half0 = top - 0.5, top - 9.0, 4.0
    grid = []
    for j in range(n_rows + 1):
        t = j / n_rows
        z = z0 + (z1 - z0) * t
        hw = max(0.15, half0 * (1.0 - t))
        xs = [neck.x + (i / n_cols - 0.5) * 2 * hw for i in range(n_cols + 1)]
        # one sheet in front of everything at that height (the collar's lapels, the shirt between
        # them): laid point by point it went behind the lapels, 2026-12-11
        ys = []
        for x in xs + [neck.x - hw - 1.0, neck.x + hw + 1.0]:
            hit = tree_n.ray_cast(Vector((x, 60.0, z)), Vector((0, -1, 0)), 200.0)
            if hit[0] is not None:
                ys.append(hit[0].y)
        y = (max(ys) if ys else neck.y + neck_r) + 0.5
        # curved round the chest, its sides falling back (a flat plate read as a bib)
        grid.append([bm.verts.new(Vector((x, y - 1.2 * ((x - neck.x) / max(hw, 0.5)) ** 2, z))) for x in xs])
    for j in range(n_rows):
        for i in range(n_cols):
            f = bm.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
            for lp in f.loops:
                co = lp.vert.co
                lp[uvl].uv = ((co.x - neck.x) / 9.0 + 0.5, (co.z - z1) / 9.0)  # the cloth's print at its size
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new("CrewNeckerchief")
    bm.to_mesh(mesh)
    bm.free()
    nk = bpy.data.objects.new("CrewNeckerchief", mesh)
    bpy.context.scene.collection.objects.link(nk)
    for fc in mesh.polygons:  # facing out (away from the neck, the point toward the front)
        if fc.normal.dot(Vector((fc.center.x - neck.x, fc.center.y - neck.y, 0.0))) < 0:
            fc.flip()
    sol = nk.modifiers.new("thick", "SOLIDIFY")
    sol.thickness = 0.2
    sol.offset = -1.0
    bpy.context.view_layer.objects.active = nk
    bpy.ops.object.modifier_apply(modifier="thick")
    mesh.materials.append(bpy.data.materials.new("CrewNeckerchief"))
    set_material(nk, *MAT_BANDANA)
    for vg in outfit.vertex_groups:
        nk.vertex_groups.new(name=vg.name)
    dt = nk.modifiers.new("weights", "DATA_TRANSFER")
    dt.object = outfit
    dt.use_vert_data = True
    dt.data_types_verts = {"VGROUP_WEIGHTS"}
    dt.vert_mapping = "POLYINTERP_NEAREST"
    dt.layers_vgroup_select_src = "ALL"
    dt.layers_vgroup_select_dst = "NAME"
    bpy.ops.object.modifier_apply(modifier="weights")
    nk.parent = arma
    am = nk.modifiers.new("Armature", "ARMATURE")
    am.object = arma
    extra.append(nk)
    print(f"bandana: round the collar at {top:.1f}, its point down to {z1:.1f}")


def skin_to_bone(o, bone):
    """A mesh moved with one bone only (its weights all 1 on it)."""
    for vg in list(o.vertex_groups):
        o.vertex_groups.remove(vg)
    vg = o.vertex_groups.new(name=bone)
    vg.add([v.index for v in o.data.vertices], 1.0, "REPLACE")
    o.parent = arma
    if not any(m.type == "ARMATURE" for m in o.modifiers):
        m = o.modifiers.new("Armature", "ARMATURE")
        m.object = arma


def outfit_tree():
    deps = bpy.context.evaluated_depsgraph_get()
    ev = outfit.evaluated_get(deps)
    me = ev.to_mesh()
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(outfit.matrix_world)
    t = BVHTree.FromBMesh(bm)
    pts = [v.co.copy() for v in bm.verts]
    bm.free()
    ev.to_mesh_clear()
    return t, pts


# ---- the foreman: an armband on the left upper arm, a clipboard tucked in at the left hip
if VARIANT == "foreman":
    tree, pts = outfit_tree()
    bone = arma.data.bones.get("Arm_UpperArm.L") or arma.data.bones.get("LArm_UpperArm")  # PyNifly's name for LArm_UpperArm
    elbow = arma.data.bones.get("Arm_ForeArm1.L") or arma.data.bones.get("LArm_ForeArm1")
    if bone and elbow:
        # the arm's line from the shoulder joint to the elbow joint (the imported bones' own
        # tails do not point along the limb)
        head = arma.matrix_world @ bone.head_local
        tail = arma.matrix_world @ elbow.head_local
        axis = (tail - head).normalized()
        mid = head + (tail - head) * 0.45
        # cut out of the sleeve itself: its own faces between two planes across the arm, a little off
        # it, with its own weights, so the band bends, twists and creases with the sleeve and never
        # stands off it (a stiff ring on the upper arm's bone stood clear of the sleeve in the game: the
        # sleeve also follows the arm's twist and shoulder bones)
        height = 4.6
        sleeve = outfit.copy()
        sleeve.data = outfit.data.copy()
        bm = bmesh.new()
        bm.from_mesh(sleeve.data)
        bm.transform(mw)

        def off_axis(p):
            q = p - mid
            return (q - axis * q.dot(axis)).length

        # the sleeve is one piece of cloth of its own: the piece with the most faces close round the
        # arm's line there (by distance alone bits of the shirt's side came along)
        seen, best = set(), []
        for f0 in bm.faces:
            if f0 in seen:
                continue
            stack, part = [f0], []
            seen.add(f0)
            while stack:
                fc = stack.pop()
                part.append(fc)
                for e in fc.edges:
                    for g in e.link_faces:
                        if g not in seen:
                            seen.add(g)
                            stack.append(g)
            # (how far along the arm it goes: the shirt's body, though big, stops at the shoulder)
            far = max((v.co - head).dot(axis) for fc in part for v in fc.verts)
            if far < (tail - head).length * 0.7 or min(v.co.z for fc in part for v in fc.verts) < 80.0:
                continue
            near = [fc for fc in part if off_axis(fc.calc_center_median()) < 10.0
                    and abs((fc.calc_center_median() - mid).dot(axis)) < height]
            if len(near) > len(best):
                best, sleeve_part = near, part
        keep_ = set(sleeve_part)
        bmesh.ops.delete(bm, geom=[fc for fc in bm.faces if fc not in keep_], context="FACES")
        for s in (1.0, -1.0):
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=0.0001,
                                   plane_co=mid + axis * (s * height / 2), plane_no=axis * s, clear_outer=True)
        bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=0.02)  # one ring (the sleeve is split at its seam)
        sleeve_tree = BVHTree.FromBMesh(bm)
        bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=1, use_grid_fill=True)
        bm.normal_update()
        for v in bm.verts:  # (facing away from the arm, whichever way the sleeve's faces wound)
            out = (v.co - mid - axis * (v.co - mid).dot(axis)).normalized()
            v.co += out * 0.45
        ends = {v for v in bm.verts if v.is_boundary}
        for _ in range(2):  # the cloth of the band lies over the sleeve's finest creases
            bmesh.ops.smooth_vert(bm, verts=[v for v in bm.verts if v not in ends], factor=0.5,
                                  use_axis_x=True, use_axis_y=True, use_axis_z=True)
        for v in bm.verts:  # never in the sleeve, nowhere far off it
            out = (v.co - mid - axis * (v.co - mid).dot(axis)).normalized()
            near = sleeve_tree.find_nearest(v.co)[0]
            gap = (v.co - near).dot(out)
            if gap < 0.28:
                v.co += out * (0.28 - gap)
        # the middle of the band's texture (its emblem) on the arm's outer side: up in the bind pose
        # (the arms out to the sides), out once the arm hangs down, and turned to the front from
        # there as the arm rolls inward round a rifle or a tool
        want = Vector((0.0, 0.15, 0.99))
        side = (want - axis * want.dot(axis)).normalized()
        up = axis.cross(side).normalized()

        def turn(p):
            q = p - mid
            return math.atan2(q.dot(up), q.dot(side))

        # u by the way round the cloth itself (the arm is not round: by the angle alone the emblem
        # came out stretched), 0.5 at the outer side
        bins = 72
        reach = [0.0] * bins
        for k in range(bins):
            ang = 2 * math.pi * (k + 0.5) / bins - math.pi
            ray = side * math.cos(ang) + up * math.sin(ang)
            hit = sleeve_tree.ray_cast(mid + ray * 15.0, -ray, 30.0)
            reach[k] = (hit[0] - mid).dot(ray) if hit[0] is not None else 0.0
        known = [x for x in reach if x > 0.5]
        r = sum(known) / len(known) + 0.4
        reach = [(x if x > 0.5 else r - 0.4) + 0.4 for x in reach]
        path = [0.0]
        for k in range(bins):
            path.append(path[-1] + reach[k] * 2 * math.pi / bins)
        around = path[-1]
        half_way = path[bins // 2]

        def round_at(ang):
            x = (ang + math.pi) / (2 * math.pi) * bins
            k = min(bins - 1, max(0, int(x)))
            s = path[k] + (path[k + 1] - path[k]) * (x - k) - half_way
            return 0.5 + s / around

        uvl = bm.loops.layers.uv.active
        for fc in bm.faces:
            mid_a = turn(fc.calc_center_median())
            for lp in fc.loops:
                ang = turn(lp.vert.co)
                wrap = 0.0
                if ang - mid_a > math.pi:  # across the seam, on the arm's inner side
                    ang, wrap = ang - 2 * math.pi, -1.0
                elif mid_a - ang > math.pi:
                    ang, wrap = ang + 2 * math.pi, 1.0
                u = round_at(ang - wrap * 2 * math.pi) + wrap
                lp[uvl].uv = (u, (lp.vert.co - mid).dot(axis) / height + 0.5)
        bm.normal_update()
        outward = sum(1 if fc.normal.dot(fc.calc_center_median() - mid) > 0 else -1 for fc in bm.faces)
        if outward < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
        bm.transform(inv)
        mesh = sleeve.data
        mesh.name = "CrewArmband"
        bm.to_mesh(mesh)
        bm.free()
        band = sleeve
        band.name = "CrewArmband"
        bpy.context.scene.collection.objects.link(band)
        for m in list(band.modifiers):  # (put back below: the thickness is made on the resting mesh)
            band.modifiers.remove(m)
        sol = band.modifiers.new("thick", "SOLIDIFY")
        sol.thickness = 0.22
        sol.offset = 1.0
        bpy.context.view_layer.objects.active = band
        bpy.ops.object.modifier_apply(modifier="thick")
        mesh.materials.clear()
        mat = bpy.data.materials.new("CrewArmband")
        mat.use_nodes = True
        tex_node = mat.node_tree.nodes.new("ShaderNodeTexImage")
        png = os.path.join(ART, "textures", "dplc", "crew", "armband_d.png")
        if os.path.exists(png):
            tex_node.image = bpy.data.images.load(png)
            mat.node_tree.links.new(tex_node.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
        mesh.materials.append(mat)
        set_material(band, *MAT_ARMBAND)
        band.parent = arma
        am = band.modifiers.new("Armature", "ARMATURE")
        am.object = arma
        extra.append(band)
        with open(os.path.join(ART, f"armband_{SEX}.json"), "w", encoding="utf-8") as fh:
            json.dump({"around": around, "height": height}, fh)  # its size, for the emblem's shape
        print(f"armband: {around:.1f} round the sleeve, {len(band.data.vertices)} verts, the sleeve's weights")
    got = load(CLIPBOARD)
    clip = [o for o in got if o.type == "MESH" and not physics(o)]
    drop([o for o in got if o not in clip and o.type != "ARMATURE"])
    if clip:
        # it lies flat on the floor in the game: stood up, its clip on top, flat against his left
        # hip (the character's left is -X) with its face out, tucked in behind the belt, which is
        # laid over it below (facing the front it stood out from the hip like a fin: from the side
        # only its edge showed, two thin sticks at the belt)
        from mathutils import Matrix
        S = 0.62
        theta = math.radians(-68.0)  # round from the front, - to the man's left
        d = Vector((math.sin(theta), math.cos(theta), 0.0))
        across = Vector((0, 0, 1)).cross(d).normalized()
        pts_ = [S * (o.matrix_world @ v.co) for o in clip for v in o.data.vertices]
        lo = [min(p[i] for p in pts_) for i in range(3)]
        hi = [max(p[i] for p in pts_) for i in range(3)]
        w, h = hi[0] - lo[0], hi[1] - lo[1]
        z_low, z_high = BELT_Z - h * 0.42, BELT_Z + h * 0.58

        def reach_at(z):
            """How far out the clothes stand at that height over the board's width."""
            got_ = []
            for k in range(7):
                o_ = Vector((mx, my, z)) + across * ((k / 6.0 - 0.5) * w)
                hit = tree.ray_cast(o_ + d * 60.0, -d, 60.0)
                if hit[0] is not None:
                    got_.append((hit[0] - o_).dot(d))
            return max(got_) if got_ else 12.0

        zs = [z_low + (z_high - z_low) * k / 8.0 for k in range(9)]
        rs = [reach_at(z) for z in zs]
        # leaning as the hip does (it is wider than the waist), clear of the cloth over its height
        lean = max(-0.25, min(0.25, (rs[0] - rs[4]) / (zs[4] - zs[0])))
        base_r = max(r_ + lean * (z - BELT_Z) for r_, z in zip(rs, zs)) + 0.25
        turn_ = (Matrix.Rotation(math.atan2(-d.x, d.y), 4, "Z") @ Matrix.Rotation(math.atan(lean), 4, "X")
                 @ Matrix.Rotation(math.radians(180), 4, "Z") @ Matrix.Rotation(math.radians(90), 4, "X"))
        centre = Vector(((lo[0] + hi[0]) / 2, lo[1] + h * 0.42, lo[2]))  # its back, at the belt's height
        at = Vector((mx, my, BELT_Z)) + d * base_r
        for o in clip:
            o.matrix_world = Matrix.Translation(at) @ turn_ @ Matrix.Translation(-centre) @ Matrix.Scale(S, 4) @ o.matrix_world
            bpy.context.view_layer.objects.active = o
            o.select_set(True)
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
            o.select_set(False)
            skin_to_bone(o, "Pelvis")
            o.name = "CrewClipboard"
        extra += clip
        print(f"clipboard flat on the left hip, {w:.1f} x {h:.1f}, leaning {math.degrees(math.atan(lean)):.0f} degrees")

# ---- the apron (carpenter): a leather apron laid on the outfit's front (+Y), under the belt
if VARIANT == "carpenter":
    deps = bpy.context.evaluated_depsgraph_get()
    ev = outfit.evaluated_get(deps)
    me = ev.to_mesh()
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(outfit.matrix_world)
    tree = BVHTree.FromBMesh(bm)
    bm.free()
    ev.to_mesh_clear()
    zs = [(outfit.matrix_world @ v.co).z for v in outfit.data.vertices]
    top = max(zs)
    # proportions from the concept: the bib from the chest to the waist, the skirt to above the knee
    z_bib, z_waist, z_hem = top * 0.905, top * 0.715, top * 0.40
    z_flat = z_waist - 14.0  # down to here the apron lies on the body (the belt goes over it)
    def half_width(z):
        if z >= z_waist:
            t = (z - z_waist) / (z_bib - z_waist)
            return 11.0 - 2.0 * t
        t = (z_waist - z) / (z_waist - z_hem)
        return 13.0 + 1.5 * t
    step = 1.4
    rows = []
    z = z_bib
    while z >= z_hem - 0.01:
        hw = half_width(z)
        n = 22  # the same in every row (rows of different counts joined left holes, 2026-12-11)
        row = []
        for i in range(n + 1):
            x = -hw + 2 * hw * i / n
            hit = tree.ray_cast(Vector((x, 60.0, z)), Vector((0, -1, 0)), 200.0)
            row.append([x, hit[0].y if hit[0] else None, z])
        ys = [p[1] for p in row if p[1] is not None]
        front = max(ys) if ys else 8.0
        # stiff leather bridges a hollow under it (2026-12-11: it sank into the tucked shirt's fold
        # over the belly, a dark notch above the belt): each point at least as far out as the lower
        # of the highest points on its two sides
        got = [p[1] if p[1] is not None else front for p in row]
        for i in range(len(row)):
            left, right = max(got[:i + 1]), max(got[i:])
            row[i][1] = max(got[i], min(left, right))
        # below z_flat the skirt hangs straight across the thighs (a little flared); above it lies
        # on the body; between them, one into the other
        flat_w = min(1.0, max(0.0, (z_flat + 6.0 - z) / 6.0))
        for p in row:
            hug = (p[1] if p[1] is not None else front) + 1.0
            hang = front + 0.9 + max(0.0, z_flat - z) * 0.05
            p[1] = hug * (1.0 - flat_w) + max(hug, hang) * flat_w
        rows.append(row)
        z -= step
    bm = bmesh.new()
    grid = [[bm.verts.new(Vector(p)) for p in row] for row in rows]
    uvl = bm.loops.layers.uv.new("UVMap")
    for r in range(len(grid) - 1):
        a, b = grid[r], grid[r + 1]
        # rows differ in count: join by position along the row
        for i in range(len(b) - 1):
            j = i
            f = bm.faces.new((b[i], b[i + 1], a[j + 1], a[j]))
            for loop in f.loops:
                co = loop.vert.co
                loop[uvl].uv = ((co.x + 20.0) / 40.0, (co.z - z_hem) / (z_bib - z_hem))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new("CrewApron")
    bm.to_mesh(mesh)
    bm.free()
    apron = bpy.data.objects.new("CrewApron", mesh)
    bpy.context.scene.collection.objects.link(apron)
    for f in mesh.polygons:  # facing out (+Y)
        if f.normal.y < 0:
            f.flip()
    sol = apron.modifiers.new("thick", "SOLIDIFY")
    sol.thickness = 0.35
    sol.offset = 1.0
    bpy.context.view_layer.objects.active = apron
    bpy.ops.object.modifier_apply(modifier="thick")
    # the outfit's own weights, from the nearest place on it
    for vg in outfit.vertex_groups:
        apron.vertex_groups.new(name=vg.name)
    dt = apron.modifiers.new("weights", "DATA_TRANSFER")
    dt.object = outfit
    dt.use_vert_data = True
    dt.data_types_verts = {"VGROUP_WEIGHTS"}
    dt.vert_mapping = "POLYINTERP_NEAREST"
    dt.layers_vgroup_select_src = "ALL"
    dt.layers_vgroup_select_dst = "NAME"
    bpy.ops.object.modifier_apply(modifier="weights")
    mat =bpy.data.materials.new("CrewApron")
    mat.use_nodes = True
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    png = os.path.join(ART, "textures", "dplc", "crew", "apron_d.png")
    if os.path.exists(png):
        tex.image = bpy.data.images.load(png)
        mat.node_tree.links.new(tex.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    mesh.materials.append(mat)
    set_material(apron, *MAT_APRON)
    apron.parent = arma
    arm = apron.modifiers.new("Armature", "ARMATURE")
    arm.object = arma
    extra.append(apron)
    with open(os.path.join(ART, f"apron_{SEX}.json"), "w", encoding="utf-8") as fh:
        # its UVs: u = (x + 20) / 40, v = (z - hem) / (bib - hem): where its emblem and pocket go
        json.dump({"bib": z_bib, "waist": z_waist, "hem": z_hem, "across": 40.0, "belt": BELT_Z}, fh)
    print(f"apron: {len(mesh.vertices)} verts, bib {z_bib:.1f}, waist {z_waist:.1f}, hem {z_hem:.1f}")

# ---- suspenders (carpenter, foreman): leather braces from the belt up the chest, over the
# shoulders and crossed on the back down to the belt (the concept's base and foreman); laid on the
# outfit's surface, a little off it, with the outfit's own weights
def surface_path(tree, pts):
    """Each (x, z, side) point put on the outfit: side 'f' from the front (+Y), 'b' from the back,
    't' from above (the shoulder's top, x and y given as (x, y) with z None)."""
    out = []
    for p in pts:
        if p[2] == "t":
            hit = tree.ray_cast(Vector((p[0], p[1], 400.0)), Vector((0, 0, -1)), 800.0)
        elif p[2] == "f":
            hit = tree.ray_cast(Vector((p[0], 80.0, p[1])), Vector((0, -1, 0)), 200.0)
        else:
            hit = tree.ray_cast(Vector((p[0], -80.0, p[1])), Vector((0, 1, 0)), 200.0)
        if hit[0] is not None:
            out.append((hit[0].copy(), hit[1].copy()))
    return out


def strap(name, path, width, lift):
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    left, right = [], []
    run = 0.0
    for i, (p, n) in enumerate(path):
        a = path[max(0, i - 1)][0]
        b = path[min(len(path) - 1, i + 1)][0]
        t = (b - a).normalized()
        side = t.cross(n).normalized() * (width / 2)
        q = p + n.normalized() * lift
        left.append(bm.verts.new(q - side))
        right.append(bm.verts.new(q + side))
        if i:
            run += (path[i][0] - path[i - 1][0]).length
            f = bm.faces.new((left[i - 1], right[i - 1], right[i], left[i]))
            for loop, uvp in zip(f.loops, ((0, run0), (1, run0), (1, run), (0, run))):
                loop[uvl].uv = (uvp[0] * 0.1, uvp[1] / 60.0)
        run0 = run
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    o = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(o)
    sol = o.modifiers.new("thick", "SOLIDIFY")
    sol.thickness = 0.3
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier="thick")
    return o


if VARIANT == "carpenter":  # the apron's straps (the foreman wears no braces in the concept)
    tree, _ = outfit_tree()
    zs = [(outfit.matrix_world @ v.co).z for v in outfit.data.vertices]
    top = max(zs)
    z_belt, z_chest, z_shoulder = (BELT_Z or top * 0.69), top * 0.86, top * 0.925
    braces = []
    for s in (-1, 1):  # the character's left is -X
        front = [(s * 7.0, z, "f") for z in [z_belt + k * (z_chest - z_belt) / 6 for k in range(7)]]
        front += [(s * 8.0, z_chest + (z_shoulder - z_chest) * k / 3, "f") for k in (1, 2, 3)]
        over = [(s * 8.5, y, "t") for y in (4.0, 1.5, -1.0, -3.5)]
        # down the back to the other side's hip, crossing in the middle of the back
        back = []
        for k in range(1, 9):
            t = k / 8
            back.append((s * 8.0 * (1 - t) - s * 7.0 * t, z_shoulder - (z_shoulder - z_belt) * t, "b"))
        path = surface_path(tree, front + over + back)
        if len(path) >= 6:
            braces.append(strap("CrewBrace" + ("L" if s < 0 else "R"), path, 3.2, 0.55 + (0.12 if s > 0 else 0.0)))
    leather = bpy.data.materials.new("CrewBrace")
    for o in braces:
        o.data.materials.append(leather)
        set_material(o, *MAT_LEATHER)
        for vg in outfit.vertex_groups:
            o.vertex_groups.new(name=vg.name)
        dt = o.modifiers.new("weights", "DATA_TRANSFER")
        dt.object = outfit
        dt.use_vert_data = True
        dt.data_types_verts = {"VGROUP_WEIGHTS"}
        dt.vert_mapping = "POLYINTERP_NEAREST"
        dt.layers_vgroup_select_src = "ALL"
        dt.layers_vgroup_select_dst = "NAME"
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier="weights")
        o.parent = arma
        arm = o.modifiers.new("Armature", "ARMATURE")
        arm.object = arma
        extra.append(o)
    print(f"suspenders: {len(braces)} braces")

# ---- our leather belt: a band round the trousers' top (over the tucked-in shirt and, for the
# carpenter, over the apron), a hand's breadth wide, a little off the clothes, with their weights
def weights_from_outfit(o):
    for vg in list(o.vertex_groups):
        o.vertex_groups.remove(vg)
    for vg in outfit.vertex_groups:
        o.vertex_groups.new(name=vg.name)
    dt = o.modifiers.new("weights", "DATA_TRANSFER")
    dt.object = outfit
    dt.use_vert_data = True
    dt.data_types_verts = {"VGROUP_WEIGHTS"}
    dt.vert_mapping = "POLYINTERP_NEAREST"
    dt.layers_vgroup_select_src = "ALL"
    dt.layers_vgroup_select_dst = "NAME"
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier="weights")
    o.parent = arma
    arm = o.modifiers.new("Armature", "ARMATURE")
    arm.object = arma


if BELT_Z > 0.0:
    # a piece of the thigh's denim for the belt loops (0.0098 UV a unit)
    denim_uv = None
    for zz in (BELT_Z - 12.0, BELT_Z - 9.0, BELT_Z - 15.0):
        denim_uv = uv_front(8.0, zz)
        if denim_uv:
            break
    under_belt = surface_tree([outfit] + [o for o in extra if o.name.startswith(("CrewApron", "CrewVest", "CrewClipboard"))])
    ring_pts = [p for p in tpts if abs(p.z - BELT_Z) < 3.0]
    cx = sum(p.x for p in ring_pts) / max(1, len(ring_pts))
    cy = sum(p.y for p in ring_pts) / max(1, len(ring_pts))
    # (2026-12-11, the owner: "the belt looks bad": it was a wide flat band standing off the clothes,
    # a plain plate for a buckle and square boxes for pouches) a narrower thick belt close round the
    # waist, its edges rounded, stitched along both edges (its own strip texture, once round), a
    # steel frame buckle with its prong and the strap's end through it, belt loops of the jeans' own
    # denim over it, and rounder pouches with a snap on the flap
    seg, half, off, thick = 120, 1.8, 0.35, 0.5

    def band_radius(d):
        """How far out from the waist's middle the belt stands in direction d: past everything under
        it over its whole height (it is a stiff band: resting its top on the vest and its bottom on
        the jeans tilted it, and the buckle sank into it, 2026-12-11)."""
        r = 0.0
        for dz in (-half, -half / 2, 0.0, half / 2, half):
            hit = under_belt.ray_cast(Vector((cx, cy, BELT_Z + dz)) + d * 60.0, -d, 120.0)
            if hit[0] is not None:
                r = max(r, (hit[0] - Vector((cx, cy, BELT_Z + dz))).dot(d))
        return r if r > 0.0 else 14.0

    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    rows = []
    radii = []
    for k in range(seg):
        a = 2 * math.pi * k / seg
        radii.append(band_radius(Vector((math.cos(a), math.sin(a), 0.0))))
    # smoothed round the waist (no dents between neighbours)
    radii = [max(radii[k], (radii[k - 1] + radii[(k + 1) % seg]) / 2) for k in range(seg)]
    profile = ((-half, -0.18), (-half + 0.35, 0.0), (half - 0.35, 0.0), (half, -0.18))  # rounded edges
    for dz, inset in profile:
        ring = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            d = Vector((math.cos(a), math.sin(a), 0.0))
            p = Vector((cx, cy, BELT_Z + dz)) + d * (radii[k] + off + inset)
            ring.append(bm.verts.new(p))
        rows.append((ring, (dz + half) / (2 * half)))
    for r in range(len(rows) - 1):
        (ra, va), (rb, vb_) = rows[r], rows[r + 1]
        for k in range(seg):
            j = (k + 1) % seg
            f = bm.faces.new((ra[k], ra[j], rb[j], rb[k]))
            u0, u1 = k / seg, (k + 1) / seg  # once round: the strip's stitches, holes and end are its own
            for loop, (u, w) in zip(f.loops, ((u0, va), (u1, va), (u1, vb_), (u0, vb_))):
                loop[uvl].uv = (u, w)
    around = sum((rows[1][0][k].co - rows[1][0][(k + 1) % seg].co).length for k in range(seg))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new("CrewBelt")
    bm.to_mesh(mesh)
    bm.free()
    belt = bpy.data.objects.new("CrewBelt", mesh)
    bpy.context.scene.collection.objects.link(belt)
    for fc in mesh.polygons:  # facing out
        if fc.normal.dot(Vector((fc.center.x - cx, fc.center.y - cy, 0.0))) < 0:
            fc.flip()
    sol = belt.modifiers.new("thick", "SOLIDIFY")
    sol.thickness = thick
    sol.offset = 1.0
    bpy.context.view_layer.objects.active = belt
    bpy.ops.object.modifier_apply(modifier="thick")
    mesh.materials.append(bpy.data.materials.new("CrewBelt"))
    set_material(belt, *MAT_BELT)
    weights_from_outfit(belt)
    extra.append(belt)
    with open(os.path.join(ART, f"belt_{SEX}.json"), "w", encoding="utf-8") as fh:
        # u 0 at +X, growing toward the front (+Y, u 0.25) and the man's left (-X, u 0.5)
        json.dump({"around": around, "height": 2 * half}, fh)
    print(f"belt: round the waist at {BELT_Z:.1f}")

    def belt_point(theta, z=None):
        """The belt's outside at theta (degrees round from the front, + to the man's right, +X),
        and the way out there (level)."""
        zz = BELT_Z if z is None else z
        d = Vector((math.sin(math.radians(theta)), math.cos(math.radians(theta)), 0.0))
        return Vector((cx, cy, zz)) + d * (band_radius(d) + off + thick), d  # on the belt's outside

    def make_box(name, centre, out, w, h, d, mat, taper=1.0, round_=0.22, segs=2, uv_base=None, panel=False):
        """A box w across, h high, d deep, its back to the body (out: level, away from it); taper
        narrows its bottom (a pouch is not a brick). UVs: the leather at its own size (a texture
        is 30 units) or, with uv_base, the jeans' cloth round that UV (0.0098 a unit)."""
        across = Vector((0, 0, 1)).cross(out).normalized()
        bm = bmesh.new()
        uvl = bm.loops.layers.uv.new("UVMap")
        res = bmesh.ops.create_cube(bm, size=1.0)
        for v in res["verts"]:
            q = v.co.copy()
            k = taper if q.z < 0 else 1.0
            v.co = centre + across * (q.x * w * k) + out * (q.y * d) + Vector((0, 0, q.z * h))
        for f in bm.faces:
            n = f.normal
            for lp in f.loops:
                co = lp.vert.co - centre
                a = co.dot(across) if abs(n.dot(out)) > 0.5 else co.dot(out)
                b = co.z if abs(n.z) < 0.5 else co.dot(out)
                if uv_base:
                    lp[uvl].uv = (uv_base[0] + a * 0.0098, uv_base[1] + b * 0.0098)
                elif panel:
                    # its front the stitched panel (the texture's left half), the rest plain (right)
                    if n.dot(out) > 0.5:
                        lp[uvl].uv = (0.02 + 0.46 * (co.dot(across) / (w * (taper if co.z < 0 else 1.0)) + 0.5),
                                      0.02 + 0.96 * (co.z / h + 0.5))
                    else:
                        lp[uvl].uv = (0.55 + 0.4 * (a / max(w, d) + 0.5), 0.05 + 0.9 * (b / max(h, d) + 0.5))
                else:
                    lp[uvl].uv = (a / 30.0 + 0.5, b / 30.0 + 0.5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        mesh_ = bpy.data.meshes.new(name)
        bm.to_mesh(mesh_)
        bm.free()
        ob = bpy.data.objects.new(name, mesh_)
        bpy.context.scene.collection.objects.link(ob)
        if round_ > 0:  # its edges rounded, as stitched leather and cast steel are
            bev = ob.modifiers.new("round", "BEVEL")
            bev.width = min(w, h, d) * round_
            bev.segments = segs
            bpy.context.view_layer.objects.active = ob
            bpy.ops.object.modifier_apply(modifier="round")
        mesh_.materials.append(bpy.data.materials.new(name))
        set_material(ob, *mat)
        skin_to_bone(ob, "Pelvis")
        return ob

    def joined(objs):
        bpy.ops.object.select_all(action="DESELECT")
        for o_ in objs:
            o_.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        bpy.ops.object.join()
        return objs[0]

    # the buckle: a steel frame round the belt's front, a bar down its middle and the prong across
    # to the man's left, where the strap's end comes through it and lies on the belt
    p, d = belt_point(0.0)
    across = Vector((0, 0, 1)).cross(d).normalized()  # toward the man's left (-X) at the front
    bw, bh, bar, bd = 4.0, 4.4, 0.55, 0.45
    c0 = p + d * (bd / 2 + 0.05)
    parts = [make_box("CrewBuckle", c0 + Vector((0, 0, (bh - bar) / 2)), d, bw, bar, bd, MAT_METAL, round_=0.3),
             make_box("CrewBuckleB", c0 - Vector((0, 0, (bh - bar) / 2)), d, bw, bar, bd, MAT_METAL, round_=0.3),
             make_box("CrewBuckleL", c0 + across * ((bw - bar) / 2), d, bar, bh, bd, MAT_METAL, round_=0.3),
             make_box("CrewBuckleR", c0 - across * ((bw - bar) / 2), d, bar, bh, bd, MAT_METAL, round_=0.3),
             make_box("CrewBuckleM", c0 - across * 0.35, d, bar * 0.8, bh - bar, bd * 0.8, MAT_METAL, round_=0.3),
             make_box("CrewBuckleP", c0 + across * 0.75 + d * 0.15, d, 1.9, 0.32, 0.3, MAT_METAL, round_=0.3)]
    extra.append(joined(parts))
    # the strap's end: one piece from the buckle round toward the man's left, lying on the belt, a
    # little narrower than it, its tip rounded; the strip texture's holes on it (u past the buckle)
    sb = bmesh.new()
    suv = sb.loops.layers.uv.new("UVMap")
    th_end, n_th = -40.0, 24
    s_rows = []
    for i_ in range(n_th + 1):
        th = -2.5 + (th_end + 2.5) * i_ / n_th
        tip_k = max(0.0, (i_ - (n_th - 3)) / 3.0)  # the last columns narrow to a round tip
        hw = (half - 0.3) * (1.0 - 0.55 * tip_k * tip_k)
        col = []
        for dz in (-hw, 0.0, hw):
            q, dq = belt_point(th, BELT_Z + dz)
            col.append(sb.verts.new(q + dq * 0.12))
        s_rows.append((col, th))
    for i_ in range(n_th):
        (ca, ta), (cb, tb_) = s_rows[i_], s_rows[i_ + 1]
        ua = 0.25 + math.radians(-ta) * 14.0 / around  # (a degree is about 14/57 units round the waist)
        ub = 0.25 + math.radians(-tb_) * 14.0 / around
        for r_ in range(2):
            f = sb.faces.new((ca[r_], cb[r_], cb[r_ + 1], ca[r_ + 1]))
            for lp, (u, w) in zip(f.loops, ((ua, r_ / 2), (ub, r_ / 2), (ub, (r_ + 1) / 2), (ua, (r_ + 1) / 2))):
                lp[suv].uv = (u, 0.1 + w * 0.8)
    bmesh.ops.recalc_face_normals(sb, faces=sb.faces[:])
    smesh = bpy.data.meshes.new("CrewStrap")
    sb.to_mesh(smesh)
    sb.free()
    strap_end = bpy.data.objects.new("CrewStrap", smesh)
    bpy.context.scene.collection.objects.link(strap_end)
    for fc in smesh.polygons:
        if fc.normal.dot(Vector((fc.center.x - cx, fc.center.y - cy, 0.0))) < 0:
            fc.flip()
    sol = strap_end.modifiers.new("thick", "SOLIDIFY")
    sol.thickness = 0.4
    sol.offset = 1.0
    bpy.context.view_layer.objects.active = strap_end
    bpy.ops.object.modifier_apply(modifier="thick")
    smesh.materials.append(bpy.data.materials.new("CrewStrap"))
    set_material(strap_end, *MAT_BELT)
    skin_to_bone(strap_end, "Pelvis")
    extra.append(strap_end)
    # (no belt loops over it: in the jeans' blue they cut the belt into pieces, front and back,
    # 2026-12-11, the owner)
    # leather pouches hung from the belt (the concept's: two at the front hips, two bigger at the
    # sides), rounded, a little narrower at the bottom, a brass snap on each flap; the carpenter's
    # apron covers the front, the foreman's clipboard his left hip
    pouches = {"base": (-108, -60, 58, 108), "labourer": (-108, -60, 58, 108),
               "carpenter": (-105, 122), "foreman": (55, 105)}[VARIANT]
    pouch_objs = []
    for k, theta in enumerate(pouches):
        big = abs(theta) > 80
        w, h, dd = (5.0, 6.4, 2.6) if big else (4.2, 5.2, 2.2)
        p, d = belt_point(theta)
        centre = p + d * (dd / 2 + 0.05) + Vector((0, 0, half - 0.2 - h / 2))
        box = make_box(f"CrewPouch{k}", centre, d, w, h, dd, MAT_POUCH, taper=0.88, round_=0.32, segs=3, panel=True)
        fc_ = centre + d * (dd / 2 + 0.12) + Vector((0, 0, h * 0.27))
        flap = make_box(f"CrewFlap{k}", fc_, d, w + 0.25, h * 0.48, 0.28, MAT_POUCH, round_=0.3, segs=2, panel=True)
        snap = make_box(f"CrewSnap{k}", fc_ + d * 0.2 + Vector((0, 0, -h * 0.17)), d, 0.7, 0.7, 0.25, MAT_METAL,
                        round_=0.45, segs=2)
        pouch_objs.append(joined([box, flap, snap]))
    extra += pouch_objs
    print(f"buckle, strap end, loops and {len(pouches)} pouches on the belt")

# ---- the carpenter's hammer, head up in a loop at his right hip, beside the apron
if VARIANT == "carpenter" and BELT_Z > 0.0:
    got = load(HAMMER)
    ham = [o for o in got if o.type == "MESH" and not physics(o)]
    drop([o for o in got if o not in ham and o.type != "ARMATURE"])
    if ham:
        from mathutils import Matrix
        h = ham[0]
        pts = [h.matrix_world @ v.co for v in h.data.vertices]
        y0, y1 = min(p.y for p in pts), max(p.y for p in pts)
        def width_near(y):
            xs = [p.x for p in pts if abs(p.y - y) < 4.0]
            return (max(xs) - min(xs)) if xs else 0.0
        head_up = 1.0 if width_near(y1) > width_near(y0) else -1.0  # the head is the wide end
        rot = Matrix.Rotation(math.radians(90 * head_up), 4, "X")  # its length (Y) upright, head on top
        p, d = belt_point(92.0)  # beside the apron, not under it
        at = p + d * 1.4 + Vector((0, 0, -3.5))
        h.matrix_world = Matrix.Translation(at) @ Matrix.Rotation(math.atan2(d.x, d.y), 4, "Z") @ rot @ Matrix.Scale(0.6, 4) @ h.matrix_world
        bpy.context.view_layer.objects.active = h
        h.select_set(True)
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        h.select_set(False)
        skin_to_bone(h, "Pelvis")
        extra.append(h)
        print("hammer at the right hip")

# ---- the foreman's pencils, in his right breast pocket
if VARIANT == "foreman":
    from mathutils import Matrix
    tree, _ = outfit_tree()
    for k, (x, tilt) in enumerate(((5.4, 6.0), (7.0, -4.0))):
        got = load(PENCIL)
        pen = [o for o in got if o.type == "MESH" and not physics(o)]
        drop([o for o in got if o not in pen and o.type != "ARMATURE"])
        if not pen:
            continue
        o = pen[0]
        # in the pocket: only what stands out of its top is kept (whole, it hung down over the
        # pocket like a chopstick, 2026-12-11)
        pocket_top = z_pocket + 1.2  # the painted flap's lower edge (the pocket's mouth as seen)
        z = pocket_top + 3.2 - 7.9 * 0.55  # its top a little over the pocket
        # lying back along the chest as the cloth above the pocket does (upright, they stood off it)
        def chest_y(z_):
            hit = tree.ray_cast(Vector((x, 60.0, z_)), Vector((0, -1, 0)), 200.0)
            return hit[0].y if hit[0] else 9.0
        y, y_up = chest_y(pocket_top), chest_y(pocket_top + 3.2)
        mouth = Vector((x, y + 0.22, pocket_top))
        back = Matrix.Rotation(math.atan2(y - y_up, 3.2), 4, "X")
        o.matrix_world = (Matrix.Translation(mouth) @ back @ Matrix.Translation(Vector((0.0, 0.0, z - pocket_top)))
                          @ Matrix.Rotation(math.radians(tilt), 4, "Y")
                          @ Matrix.Rotation(math.radians(90), 4, "X") @ Matrix.Scale(0.55, 4) @ o.matrix_world)
        bpy.context.view_layer.objects.active = o
        o.select_set(True)
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        o.select_set(False)
        pb_ = bmesh.new()
        pb_.from_mesh(o.data)
        bmesh.ops.bisect_plane(pb_, geom=pb_.verts[:] + pb_.edges[:] + pb_.faces[:], dist=0.0001,
                               plane_co=Vector((0, 0, pocket_top)), plane_no=Vector((0, 0, -1)), clear_outer=True)
        pb_.to_mesh(o.data)
        pb_.free()
        o.data.update()
        o.name = f"CrewPencil{k}"
        skin_to_bone(o, "Chest")
        # stiff, but moving as the pocket's cloth does: every point the weights the shirt has there
        nearest = min((v for v in outfit.data.vertices if v.groups), key=lambda v: (mw @ v.co - mouth).length)
        for vg in list(o.vertex_groups):
            o.vertex_groups.remove(vg)
        for g in nearest.groups:
            if g.weight > 0.0001:
                o.vertex_groups.new(name=outfit.vertex_groups[g.group].name).add(
                    [v.index for v in o.data.vertices], g.weight, "REPLACE")
        extra.append(o)
    print("pencils in the pocket")

# ---- nothing sunk into the clothes: the game's pieces made for other outfits (the belt, the
# knee pads, the bandana) moved out over the shirt, the trousers (and the apron, which the belt
# goes over)
apron_objs = [o for o in extra if o.name.startswith("CrewApron")]
over_shirt = surface_tree([outfit] + apron_objs)
for b in belts:
    print(f"push out: {b.name}: {push_out(b, over_shirt, 0.6)} points")
# (the pouches are hung on the belt's outside, clear of the clothes: pushing their pieces out one by
# one split them from their flaps, 2026-12-11)
if VARIANT == "labourer":
    over_neck = surface_tree([outfit] + body)
    for o in extra:
        if o.name.lower().startswith("bandana"):
            print(f"push out: {o.name}: {push_out(o, over_neck, 0.4, rigid_max=0)} points")

# ---- every vertex weighted: one with none takes the weights of the outfit's nearest vertex
from mathutils.kdtree import KDTree  # noqa: E402

src_w = outfit.matrix_world
kd = KDTree(len(outfit.data.vertices))
for v in outfit.data.vertices:
    kd.insert(src_w @ v.co, v.index)
kd.balance()
src_names = {g.index: g.name for g in outfit.vertex_groups}
bones = {b.name for b in arma.data.bones}
keep = [arma, outfit] + body + belts + extra
for o in keep:
    if o.type != "MESH":
        continue
    # weights on bones our skeleton does not have (the belt's pouch and the bandana's cloth
    # bones, for the game's cloth physics) go: those parts move with the outfit's nearest bones
    for vg in list(o.vertex_groups):
        if vg.name not in bones:
            o.vertex_groups.remove(vg)
    fixed = 0
    for v in o.data.vertices:
        if any(g.weight > 0.0001 for g in v.groups):
            continue
        _, idx, _ = kd.find(o.matrix_world @ v.co)
        for g in outfit.data.vertices[idx].groups:
            if g.weight <= 0.0001:
                continue
            name = src_names[g.group]
            vg = o.vertex_groups.get(name) or o.vertex_groups.new(name=name)
            vg.add([v.index], g.weight, "REPLACE")
        fixed += 1
    if fixed:
        print(f"weights: {o.name}: {fixed} unweighted vertices given the outfit's nearest")

# ---- out
bpy.ops.object.select_all(action="DESELECT")
for o in keep:
    if o.name in bpy.data.objects:
        o.select_set(True)
for o in bpy.data.objects:
    if o.type == "ARMATURE" and o is not arma:
        o.select_set(False)
bpy.context.view_layer.objects.active = arma
os.makedirs(os.path.dirname(OUT), exist_ok=True)
print("export", bpy.ops.export_scene.pynifly(filepath=OUT, target_game="FO4"))
print("written", OUT, os.path.getsize(OUT) if os.path.exists(OUT) else -1)
