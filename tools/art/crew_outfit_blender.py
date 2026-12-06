"""The restoration crew's work outfit, put together in Blender from the game's own pieces (the
concept: base outfit + carpenter / labourer / foreman variants) and written out as a Fallout 4
outfit mesh with PyNifly.

  base       the settlers' work shirt and trousers (ClothesWastelandCommon: a collared shirt with
             rolled sleeves, work trousers, boots: the concept's shape; the militia outfit's open
             jacket was not it, 2026-12-06); recoloured by crew_outfit_textures.py (colonial
             blue shirt, workwear brown trousers)
  suspenders new: leather braces over the shoulders, crossed on the back (carpenter, foreman)
  tool belt  Sturges's (Clothes\\Sturgess), its pouches and tools, without what hangs above the
             waist (his welding mask, the bib straps)
  knee pads  the leather leg pieces, light (Armor\\Leather\\*_Leg_Lite_*): carpenter and foreman
  bandana    the game's bandana (Armor\\DogGear), brought down from the mouth and tied round the
             neck, in a dusty tan: labourer
  apron      new: a leather work apron (carpenter), laid on the outfit's front, skinned with the
             outfit's own weights
  armband    new: a band round the left upper arm (foreman), with the sleeve's weights
  clipboard  the game's clipboard (Props\\Clipboard), stood up and tucked in at the left hip
             (foreman), on the pelvis

Gloves and hats are not built here: the outfit's records use the game's own meshes for them
(Sturges's gloves, the hard hat, the Minutemen hat).

Writes <assets>\\Meshes\\DPLC\\Crew\\<Variant><M|F>.nif and <art>\\uv_lower_<m|f>.json (the
trousers' UV triangles, for the recolour).

usage: blender -b --factory-startup -P tools/art/crew_outfit_blender.py -- <art> <assets> <m|f> <carpenter|labourer|foreman>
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
NAME = {"carpenter": "Carpenter", "labourer": "Labourer", "foreman": "Foreman"}[VARIANT] + ("F" if F else "M")
OUT = os.path.join(ASSETS, "Meshes", "DPLC", "Crew", NAME + ".nif")

BASE = "meshes\\clothes\\wastelandcommon\\" + ("outfitf.nif" if F else "outfitm.nif")
STURGES = "meshes\\clothes\\sturgess\\" + ("sturgesftorso.nif" if F else "sturgesstorso.nif")
KNEES = ["meshes\\armor\\leather\\" + ("f" if F else "m") + "_leg_lite_" + s + ".nif" for s in ("l", "r")]
BANDANA = "meshes\\armor\\doggear\\" + ("bandanaf.nif" if F else "bandanam.nif")  # AA_Bandana
CLIPBOARD = "meshes\\props\\clipboard.nif"          # Clipboard01
WAIST_TOP = 92.0      # of Sturges's belt mesh only what is below this (his mask and straps are above)
LOWER_Z = 87.0        # outfit faces below this are the trousers (recoloured brown)

# our materials (crew_outfit_textures.py writes them and their textures)
MAT_SHIRT = ("Materials\\DPLC\\Crew\\MinutemanWork.BGSM", "textures\\DPLC\\Crew\\MinutemanWork")
MAT_BANDANA = ("Materials\\DPLC\\Crew\\Bandana.BGSM", "textures\\DPLC\\Crew\\Bandana")
MAT_APRON = ("Materials\\DPLC\\Crew\\Apron.BGSM", "textures\\DPLC\\Crew\\Apron")
MAT_ARMBAND = ("Materials\\DPLC\\Crew\\Armband.BGSM", "textures\\DPLC\\Crew\\Armband")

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
    return o.type == "MESH" and (o.name.startswith("Collidable") or o.name.startswith("Cloth:"))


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
shirt, trousers = [], []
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
        trousers += fan     # (the boots, all below 30, keep their own; the waistband, once
                            # hidden under the shirt, shows now that it is tucked in)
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
    tails = [fc for fc in ob.faces if fc.index in shirt_faces and max((mw @ v.co).z for v in fc.verts) < BELT_Z - 1.0]
    bmesh.ops.delete(ob, geom=tails, context="FACES_ONLY")
    ob.to_mesh(outfit.data)
    ob.free()
    outfit.data.update()
    print(f"waist at {BELT_Z:.1f}: shirt tucked in, {tucked} points, {len(tails)} tail faces off")

# ---- knee pads, bandana
extra = []
if VARIANT in ("carpenter", "foreman"):
    for k in KNEES:
        got = load(k)
        drop([o for o in got if physics(o) or (o.type == "MESH" and "Body" in o.name)])
        extra += [o for o in got if o.type == "MESH" and o.name in bpy.data.objects]
onto(arma, extra)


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


# the labourer's bandana (2026-12-06: the metal helmet's scarf stood round the neck like a
# collar): the game's own bandana, which is worn over the mouth, brought down and tied round the
# neck over the collar, with the outfit's weights there
if VARIANT == "labourer":
    got = load(BANDANA)
    drop([o for o in got if physics(o) or (o.type == "MESH" and "Body" in o.name)])
    cloth = [o for o in got if o.type == "MESH" and o.name in bpy.data.objects]
    onto(arma, cloth)
    collar = [outfit.matrix_world @ v.co for v in outfit.data.vertices]
    top = max(p.z for p in collar)
    ring = [p for p in collar if p.z > top - 3.0]
    neck = Vector((sum(p.x for p in ring) / len(ring), sum(p.y for p in ring) / len(ring), top))
    neck_r = sum(((p.x - neck.x) ** 2 + (p.y - neck.y) ** 2) ** 0.5 for p in ring) / len(ring)
    for o in cloth:
        pts = [o.matrix_world @ v.co for v in o.data.vertices]
        c = Vector((sum(p.x for p in pts) / len(pts), sum(p.y for p in pts) / len(pts), max(p.z for p in pts)))
        r = sum(((p.x - c.x) ** 2 + (p.y - c.y) ** 2) ** 0.5 for p in pts) / len(pts)
        k = max(0.8, min(1.6, (neck_r + 1.0) / max(r, 0.1)))
        inv = o.matrix_world.inverted()
        for v, p in zip(o.data.vertices, pts):
            q = Vector((neck.x + (p.x - c.x) * k, neck.y + (p.y - c.y) * k, neck.z + 2.5 + (p.z - c.z)))
            v.co = inv @ q
        o.data.update()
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
        set_material(o, *MAT_BANDANA)
        print(f"bandana: round the neck at {neck.z:.1f}, scaled {k:.2f}")
    extra += cloth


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
        # the sleeve's points round the arm there (the slab across the arm also cuts the chest:
        # only those near the arm's line)
        radial = sorted(d for d in ((p - mid - axis * (p - mid).dot(axis)).length
                                    for p in pts if abs((p - mid).dot(axis)) < 2.0) if d < 9.0)
        r = (radial[int(len(radial) * 0.6)] if radial else 5.0) + 0.35
        side = axis.orthogonal().normalized()
        up = axis.cross(side).normalized()
        bm = bmesh.new()
        uvl = bm.loops.layers.uv.new("UVMap")
        seg, height = 24, 3.6
        rings = []
        for k in (-0.5, 0.5):
            ring = []
            for i in range(seg):
                a = 2 * math.pi * i / seg
                ring.append(bm.verts.new(mid + axis * (k * height) + (side * math.cos(a) + up * math.sin(a)) * r))
            rings.append(ring)
        for i in range(seg):
            j = (i + 1) % seg
            f = bm.faces.new((rings[0][i], rings[0][j], rings[1][j], rings[1][i]))
            for loop, (u, v) in zip(f.loops, ((i / seg, 0), ((i + 1) / seg, 0), ((i + 1) / seg, 1), (i / seg, 1))):
                loop[uvl].uv = (u, v)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        mesh = bpy.data.meshes.new("CrewArmband")
        bm.to_mesh(mesh)
        bm.free()
        band = bpy.data.objects.new("CrewArmband", mesh)
        bpy.context.scene.collection.objects.link(band)
        sol = band.modifiers.new("thick", "SOLIDIFY")
        sol.thickness = 0.3
        bpy.context.view_layer.objects.active = band
        bpy.ops.object.modifier_apply(modifier="thick")
        mat = bpy.data.materials.new("CrewArmband")
        mat.use_nodes = True
        tex_node = mat.node_tree.nodes.new("ShaderNodeTexImage")
        png = os.path.join(ART, "textures", "dplc", "crew", "armband_d.png")
        if os.path.exists(png):
            tex_node.image = bpy.data.images.load(png)
            mat.node_tree.links.new(tex_node.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
        mesh.materials.append(mat)
        set_material(band, *MAT_ARMBAND)
        # no weights of its own: it takes the sleeve's under it (below), so it moves as the sleeve does
        band.parent = arma
        m = band.modifiers.new("Armature", "ARMATURE")
        m.object = arma
        extra.append(band)
        print(f"armband: radius {r:.1f} round {bone.name}")
    got = load(CLIPBOARD)
    clip = [o for o in got if o.type == "MESH"]
    drop([o for o in got if o.type != "MESH" and o.type != "ARMATURE"])
    if clip:
        # it lies flat on the floor in the game: stood up, facing out (+Y), its clip on top,
        # tucked into the belt at the left hip (the character's left is -X)
        from mathutils import Matrix
        rot = Matrix.Rotation(math.radians(180), 4, "Z") @ Matrix.Rotation(math.radians(90), 4, "X") @ Matrix.Rotation(math.radians(-8), 4, "Y")
        zs = [(outfit.matrix_world @ v.co).z for v in outfit.data.vertices]
        top = max(zs)
        cx, cz = -10.5, top * 0.62
        hit = tree.ray_cast(Vector((cx, 60.0, cz)), Vector((0, -1, 0)), 200.0)
        cy = (hit[0].y if hit[0] else 9.0) + 1.6
        for o in clip:
            o.matrix_world = Matrix.Translation(Vector((cx, cy, cz))) @ rot @ Matrix.Scale(0.62, 4) @ o.matrix_world
            bpy.context.view_layer.objects.active = o
            o.select_set(True)
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
            o.select_set(False)
            skin_to_bone(o, "Pelvis")
        extra += clip
        print("clipboard at the left hip")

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
        n = max(4, int(2 * hw / step))
        row = []
        for i in range(n + 1):
            x = -hw + 2 * hw * i / n
            hit = tree.ray_cast(Vector((x, 60.0, z)), Vector((0, -1, 0)), 200.0)
            row.append([x, hit[0].y if hit[0] else None, z])
        ys = [p[1] for p in row if p[1] is not None]
        front = max(ys) if ys else 8.0
        # below z_flat the skirt hangs straight across the thighs (a little flared); above it lies
        # on the body; between them, one into the other
        flat_w = min(1.0, max(0.0, (z_flat + 6.0 - z) / 6.0))
        for p in row:
            hug = (p[1] if p[1] is not None else front) + 0.6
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
            ta = i / (len(b) - 1)
            j = min(len(a) - 2, int(ta * (len(a) - 1)))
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


if VARIANT in ("carpenter", "foreman"):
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
        set_material(o, *MAT_APRON)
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
    under_belt = surface_tree([outfit] + [o for o in extra if o.name.startswith("CrewApron")])
    ring_pts = [p for p in tpts if abs(p.z - BELT_Z) < 3.0]
    cx = sum(p.x for p in ring_pts) / max(1, len(ring_pts))
    cy = sum(p.y for p in ring_pts) / max(1, len(ring_pts))
    seg, half = 96, 2.4
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    rings = []
    for dz in (-half, half):
        ring = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            d = Vector((math.cos(a), math.sin(a), 0.0))
            o_ = Vector((cx, cy, BELT_Z + dz)) + d * 60.0
            hit = under_belt.ray_cast(o_, -d, 120.0)
            p = hit[0] + hit[1].normalized() * 0.7 if hit[0] is not None else Vector((cx, cy, BELT_Z + dz)) + d * 14.0
            ring.append(bm.verts.new(Vector((p.x, p.y, BELT_Z + dz))))
        rings.append(ring)
    for k in range(seg):
        j = (k + 1) % seg
        f = bm.faces.new((rings[0][k], rings[0][j], rings[1][j], rings[1][k]))
        for loop, (u, w) in zip(f.loops, ((k / seg, 0.0), ((k + 1) / seg, 0.0), ((k + 1) / seg, 0.12), (k / seg, 0.12))):
            loop[uvl].uv = (u, w)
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
    sol.thickness = 0.35
    sol.offset = 1.0
    bpy.context.view_layer.objects.active = belt
    bpy.ops.object.modifier_apply(modifier="thick")
    mesh.materials.append(bpy.data.materials.new("CrewBelt"))
    set_material(belt, *MAT_APRON)
    weights_from_outfit(belt)
    extra.append(belt)
    print(f"belt: round the waist at {BELT_Z:.1f}")

# ---- nothing sunk into the clothes: the game's pieces made for other outfits (the belt, the
# knee pads, the bandana) moved out over the shirt, the trousers (and the apron, which the belt
# goes over)
apron_objs = [o for o in extra if o.name.startswith("CrewApron")]
over_shirt = surface_tree([outfit] + apron_objs)
for b in belts:
    print(f"push out: {b.name}: {push_out(b, over_shirt, 0.6)} points")
for o in extra:
    if "leg_lite" in o.name.lower():
        print(f"push out: {o.name}: {push_out(o, over_shirt, 0.4)} points")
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
