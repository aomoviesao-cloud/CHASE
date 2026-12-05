"""Builds the C.H.A.S.E. supply crate in Blender from its design (sizes in cm) and the
atlas made by chase_crate.py, and renders it for approval.

usage (Blender in the background):
  blender -b --factory-startup -P tools/art/chase_crate_blender.py -- out/art/crate

Writes <out>/chase_crate.blend and <out>/renders/*.png. Sizes: 1 Blender unit = 1 metre here;
the game export scales to Fallout 4 units (1 unit = 1.428 cm) later.
"""
import json
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Vector

OUT = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "out/art/crate"
OUT = os.path.abspath(OUT)
atlas = json.load(open(os.path.join(OUT, "atlas.json"), encoding="utf-8"))
SIZE = atlas["size"]
PX = atlas["pxPerCm"]
R = atlas["regions"]
BW, BD, BH = atlas["body"]
LW, LD, LH = atlas["lid"]
rng = random.Random(198)
CM = 0.01

# ---------------------------------------------------------------- scene
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def to_uv(region, u, v):
    """u, v in 0..1 over a region (v = 1 at the region's top) -> atlas UV."""
    x, y, w, h = R[region]
    return ((x + u * w) / SIZE, 1.0 - (y + (1.0 - v) * h) / SIZE)


def box(bm, x0, y0, z0, x1, y1, z1):
    """An axis-aligned box in cm; returns its faces."""
    v = [bm.verts.new((x * CM, y * CM, z * CM)) for x, y, z in (
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))]
    quads = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    faces = [bm.faces.new([v[i] for i in q]) for q in quads]
    for f in faces:
        f.normal_update()  # outward by winding; needed before the faces are mapped
    return faces


def face_axes(n):
    """(horizontal axis, vertical axis, flip u) for a face looked at from outside."""
    n = Vector(n)
    if abs(n.z) > 0.9:  # top / bottom: front of the crate at the image's bottom
        return 0, 1, n.z < 0
    if abs(n.y) > abs(n.x):  # front (-Y) / back (+Y)
        return 0, 2, n.y > 0
    return 1, 2, n.x < 0     # left (-X) / right (+X)


def map_face(f, uv, region, bounds=None):
    """Projects a face onto a region: bounds (cm) of the part side, else the face itself."""
    ax, ay, flip = face_axes(f.normal)
    pts = [Vector(l.vert.co) / CM for l in f.loops]
    if bounds is None:
        lo = [min(p[k] for p in pts) for k in range(3)]
        hi = [max(p[k] for p in pts) for k in range(3)]
    else:
        lo, hi = bounds
    for l, p in zip(f.loops, pts):
        u = (p[ax] - lo[ax]) / max(1e-6, hi[ax] - lo[ax])
        v = (p[ay] - lo[ay]) / max(1e-6, hi[ay] - lo[ay])
        if flip:
            u = 1.0 - u
        l[uv].uv = to_uv(region, u, v)


def map_cm(f, uv, region):
    """Projects a small face into a region at the atlas scale, at a free random spot."""
    ax, ay, flip = face_axes(f.normal)
    pts = [Vector(l.vert.co) / CM for l in f.loops]
    lo = [min(p[k] for p in pts) for k in range(3)]
    x, y, w, h = R[region]
    fw = max(1.0, (max(p[ax] for p in pts) - lo[ax]) * PX)
    fh = max(1.0, (max(p[ay] for p in pts) - lo[ay]) * PX)
    ox = x + rng.uniform(0, max(0.0, w - fw))
    oy = y + rng.uniform(0, max(0.0, h - fh))
    for l, p in zip(f.loops, pts):
        px = ox + (p[ax] - lo[ax]) * PX
        py = oy + fh - (p[ay] - lo[ay]) * PX
        if flip:
            px = ox + fw - (p[ax] - lo[ax]) * PX
        l[uv].uv = (px / SIZE, 1.0 - py / SIZE)


bm = bmesh.new()
uv = bm.loops.layers.uv.new("UVMap")

# body (front at -Y)
hb = (BW / 2, BD / 2)
body = box(bm, -hb[0], -hb[1], 0, hb[0], hb[1], BH)
bb = ([-hb[0], -hb[1], 0], [hb[0], hb[1], BH])
for f in body:
    n = f.normal
    region = ("front" if n.y < -0.9 else "back" if n.y > 0.9 else "left" if n.x < -0.9 else
              "right" if n.x > 0.9 else "bottom" if n.z < -0.9 else "paint")
    if region == "paint":
        map_cm(f, uv, "paint")
    else:
        map_face(f, uv, region, bb)

# lid: 2 cm over the body all round, 5 thick
hl = (LW / 2, LD / 2)
lid = box(bm, -hl[0], -hl[1], BH, hl[0], hl[1], BH + LH)
lb = ([-hl[0], -hl[1], BH], [hl[0], hl[1], BH + LH])
for f in lid:
    n = f.normal
    region = ("lid_top" if n.z > 0.9 else "lid_front" if n.y < -0.9 else "lid_back" if n.y > 0.9 else
              "lid_left" if n.x < -0.9 else "lid_right" if n.x > 0.9 else None)
    if region:
        map_face(f, uv, region, lb)
    else:
        map_cm(f, uv, "paint")

top = BH + LH
# two painted straps across the lid, wrapping its front and back edges
for sx in (-LW * 0.25, LW * 0.25):
    for f in box(bm, sx - 3.0, -hl[1] - 0.6, BH - 0.4, sx + 3.0, hl[1] + 0.6, top + 0.8):
        map_face(f, uv, "paint")  # longer than the region: stretched over it, not past it

# corner guards (bare steel): on the lid's corners and the body's bottom corners
g = 8.0  # thin pressed caps, 3-4 mm proud, not blocks
for cx in (-1, 1):
    for cy in (-1, 1):
        # top: round the lid corner, down onto the body
        x, y = cx * hl[0], cy * hl[1]
        x0, x1 = sorted((x - cx * g, x + cx * 0.35))
        y0, y1 = sorted((y - cy * g, y + cy * 0.35))
        for f in box(bm, x0, y0, BH - 4.0, x1, y1, top + 0.3):
            map_cm(f, uv, "metal")
        # bottom: round the body corner
        x, y = cx * hb[0], cy * hb[1]
        x0, x1 = sorted((x - cx * g, x + cx * 0.4))
        y0, y1 = sorted((y - cy * g, y + cy * 0.4))
        for f in box(bm, x0, y0, -0.3, x1, y1, g):
            map_cm(f, uv, "metal")

# latches on the front: a plate on the lid's edge and the lever below it (4 cm out)
for sx in (-BW * 0.29, BW * 0.29):
    for f in box(bm, sx - 5.0, -hl[1] - 1.6, BH - 4.0, sx + 5.0, -hl[1], top - 0.5):
        map_cm(f, uv, "metal")
    for f in box(bm, sx - 3.0, -hb[1] - 4.0, BH - 12.0, sx + 3.0, -hb[1], BH - 2.0):
        map_cm(f, uv, "metal")
# hinges on the back
for sx in (-BW * 0.29, BW * 0.29):
    for f in box(bm, sx - 6.0, hb[1], BH - 7.0, sx + 6.0, hb[1] + 1.5, BH + 2.0):
        map_cm(f, uv, "metal")
# handles on each side (5 cm out): two mounts and the grip
for side in (-1, 1):
    x = side * hb[0]
    for my in (-9.0, 9.0):
        x0, x1 = sorted((x, x + side * 1.5))
        for f in box(bm, x0, my - 2.5, BH * 0.62, x1, my + 2.5, BH * 0.62 + 7.0):
            map_cm(f, uv, "metal")
        x0, x1 = sorted((x, x + side * 5.0))
        for f in box(bm, x0, my - 1.0, BH * 0.62 + 2.0, x1, my + 1.0, BH * 0.62 + 4.5):
            map_cm(f, uv, "metal")
    x0, x1 = sorted((x + side * 3.5, x + side * 5.5))
    for f in box(bm, x0, -10.0, BH * 0.62 + 2.0, x1, 10.0, BH * 0.62 + 4.5):
        map_cm(f, uv, "metal")

bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
mesh = bpy.data.meshes.new("ChaseCrate")
bm.to_mesh(mesh)
bm.free()
obj = bpy.data.objects.new("ChaseCrate", mesh)
scene.collection.objects.link(obj)
bev = obj.modifiers.new("Bevel", "BEVEL")
bev.width = 0.004
bev.segments = 1
bev.harden_normals = True

# ---------------------------------------------------------------- material
mat = bpy.data.materials.new("ChaseCrate")
mat.use_nodes = True
nt = mat.node_tree
bsdf = nt.nodes.get("Principled BSDF")


def image(name, colour):
    img = bpy.data.images.load(os.path.join(OUT, name))
    img.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    node = nt.nodes.new("ShaderNodeTexImage")
    node.image = img
    return node


d = image("crate_d.png", True)
nt.links.new(d.outputs["Color"], bsdf.inputs["Base Color"])
s = image("crate_s.png", False)
sep = nt.nodes.new("ShaderNodeSeparateColor")
nt.links.new(s.outputs["Color"], sep.inputs["Color"])
inv = nt.nodes.new("ShaderNodeMath")
inv.operation = "SUBTRACT"
inv.inputs[0].default_value = 1.0
nt.links.new(sep.outputs["Green"], inv.inputs[1])  # Fallout 4 _s: green = gloss
nt.links.new(inv.outputs["Value"], bsdf.inputs["Roughness"])
nt.links.new(sep.outputs["Red"], bsdf.inputs["Specular IOR Level"])
n = image("crate_n.png", False)
flipg = nt.nodes.new("ShaderNodeSeparateColor")  # the game's normals: green flipped for Blender
nt.links.new(n.outputs["Color"], flipg.inputs["Color"])
g1 = nt.nodes.new("ShaderNodeMath")
g1.operation = "SUBTRACT"
g1.inputs[0].default_value = 1.0
nt.links.new(flipg.outputs["Green"], g1.inputs[1])
comb = nt.nodes.new("ShaderNodeCombineColor")
nt.links.new(flipg.outputs["Red"], comb.inputs["Red"])
nt.links.new(g1.outputs["Value"], comb.inputs["Green"])
nt.links.new(flipg.outputs["Blue"], comb.inputs["Blue"])
nm = nt.nodes.new("ShaderNodeNormalMap")
nt.links.new(comb.outputs["Color"], nm.inputs["Color"])
nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
obj.data.materials.append(mat)

# ---------------------------------------------------------------- lights, ground, cameras
ground_mesh = bpy.data.meshes.new("Ground")
gbm = bmesh.new()
bmesh.ops.create_grid(gbm, x_segments=1, y_segments=1, size=3.0)
gbm.to_mesh(ground_mesh)
gbm.free()
ground = bpy.data.objects.new("Ground", ground_mesh)
scene.collection.objects.link(ground)
gmat = bpy.data.materials.new("Ground")
gmat.use_nodes = True
gmat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.32, 0.30, 0.27, 1)
gmat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.95
ground.data.materials.append(gmat)

sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
sun.data.energy = 3.2
sun.rotation_euler = (math.radians(50), 0, math.radians(35))
scene.collection.objects.link(sun)
fill = bpy.data.objects.new("Fill", bpy.data.lights.new("Fill", "AREA"))
fill.data.energy = 120
fill.data.size = 2.0
fill.location = (-1.6, -1.8, 1.4)
fill.rotation_euler = (math.radians(60), 0, math.radians(-40))
scene.collection.objects.link(fill)
world = bpy.data.worlds.new("World")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.57, 0.6, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.7
scene.world = world

for engine in ("BLENDER_EEVEE", "BLENDER_EEVEE_NEXT", "CYCLES"):
    try:
        scene.render.engine = engine
        break
    except TypeError:
        continue
scene.render.resolution_x = 1600
scene.render.resolution_y = 1100
scene.render.film_transparent = False
os.makedirs(os.path.join(OUT, "renders"), exist_ok=True)

cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
scene.collection.objects.link(cam)
scene.camera = cam
centre = Vector((0, 0, 0.3))


def shoot(name, loc, ortho=None):
    cam.location = Vector(loc)
    d = centre - cam.location
    cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    if ortho:
        cam.data.type = "ORTHO"
        cam.data.ortho_scale = ortho
    else:
        cam.data.type = "PERSP"
        cam.data.lens = 50
    scene.render.filepath = os.path.join(OUT, "renders", name + ".png")
    bpy.ops.render.render(write_still=True)


shoot("three_quarter", (1.55, -2.05, 1.25))
shoot("three_quarter_back", (-1.6, 2.0, 1.2))
shoot("front", (0, -4, 0.3), ortho=1.25)
shoot("left", (-4, 0, 0.3), ortho=1.25)
shoot("top", (0, -0.001, 4), ortho=1.25)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "chase_crate.blend"))
print("crate built and rendered:", OUT)
