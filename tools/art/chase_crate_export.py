"""Exports the C.H.A.S.E. supply crate to Fallout 4 (Meshes/DPLC/ChaseCrate.nif) with PyNifly.

The game's own footlocker (footlocker01_template.nif, written by chase_crate_game.py) gives the
nif's root, its flags and its collision setup, as Bethesda made them; its mesh and its lid's
armature are dropped, our crate (chase_crate.blend) goes in their place at the game's scale, and
the collision hull is fitted round the crate's body and lid.

usage (Blender in the background, PyNifly enabled):
  blender -b --factory-startup -P tools/art/chase_crate_export.py -- out/art/crate out/assets
"""
import os
import sys

import bmesh
import bpy
from mathutils import Matrix

args = sys.argv[sys.argv.index("--") + 1:]
ART, ASSETS = (os.path.abspath(a) for a in args[:2])
GAME_UNITS_PER_METRE = 70.0  # 1 Fallout 4 unit = 1.4286 cm
OUT = os.path.join(ASSETS, "Meshes", "DPLC", "ChaseCrate.nif")

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.preferences.addon_enable(module="io_scene_nifly")
bpy.ops.import_scene.pynifly(filepath=os.path.join(ART, "footlocker01_template.nif"), import_animations=False)

coll = next(o for o in bpy.data.objects if "pynCollisionBlockname" in o)
target = next(o for o in bpy.data.objects
              if any(c.type == "COPY_TRANSFORMS" and c.target == coll for c in o.constraints))
root = next(o for o in bpy.data.objects if o.get("pynRoot"))
for o in list(bpy.data.objects):  # the footlocker's own mesh and lid armature
    if o.type in ("MESH", "ARMATURE") and o is not coll:
        bpy.data.objects.remove(o, do_unlink=True)

# our crate, at the game's scale, its modifiers applied
with bpy.data.libraries.load(os.path.join(ART, "chase_crate.blend"), link=False) as (src, dst):
    dst.objects = ["ChaseCrate"]
crate = dst.objects[0]
bpy.context.scene.collection.objects.link(crate)
bpy.context.view_layer.objects.active = crate
crate.select_set(True)
for m in list(crate.modifiers):
    bpy.ops.object.modifier_apply(modifier=m.name)
crate.data.transform(Matrix.Scale(GAME_UNITS_PER_METRE, 4))
crate.data.update()
crate.parent = target
crate.matrix_parent_inverse = target.matrix_world.inverted()
crate.name = "ChaseCrate"
crate["pynBlockName"] = "BSTriShape"

# the material as the game reads it: our BGSM, our textures
mat = crate.data.materials[0]
mat["BS_Shader_Block_Name"] = "BSLightingShaderProperty"
mat["BSLSP_Shader_Name"] = "Materials\\DPLC\\ChaseCrate.BGSM"
mat["BSShaderTextureSet_Diffuse"] = "textures\\DPLC\\ChaseCrate_d.dds"
mat["BSShaderTextureSet_Normal"] = "textures\\DPLC\\ChaseCrate_n.dds"
mat["BSShaderTextureSet_Specular"] = "textures\\DPLC\\ChaseCrate_s.dds"
for node in mat.node_tree.nodes:  # image paths the exporter may read the texture names from
    if node.type == "TEX_IMAGE" and node.image:
        name = os.path.basename(node.image.filepath).replace("crate_", "ChaseCrate_").replace(".png", ".dds")
        node.image.filepath = os.path.join(ASSETS, "Textures", "DPLC", name)

# the collision hull: a box round the body and the lid (handles and latches stay out of it)
xs = [v.co.x for v in crate.data.vertices]
ys = [v.co.y for v in crate.data.vertices]
zs = [v.co.z for v in crate.data.vertices]
half_w = 50.0 * GAME_UNITS_PER_METRE / 100.0
half_d = 30.0 * GAME_UNITS_PER_METRE / 100.0
top = max(zs)
bm = bmesh.new()
bmesh.ops.create_cube(bm, size=1.0)
for v in bm.verts:
    v.co.x *= 2 * half_w
    v.co.y *= 2 * half_d
    v.co.z = (v.co.z + 0.5) * top
bm.to_mesh(coll.data)
bm.free()
coll.data.update()
print(f"crate {max(xs) - min(xs):.1f} x {max(ys) - min(ys):.1f} x {max(zs) - min(zs):.1f} game units; hull to {top:.1f}")

bpy.ops.object.select_all(action="DESELECT")
for o in (root, target, crate, coll):
    o.select_set(True)
for o in bpy.data.objects:
    if o.name.startswith("BSXFlags"):
        o.select_set(True)
bpy.context.view_layer.objects.active = root
os.makedirs(os.path.dirname(OUT), exist_ok=True)
print("export", bpy.ops.export_scene.pynifly(filepath=OUT, target_game="FO4", export_animations=False))
print("written", OUT, os.path.getsize(OUT) if os.path.exists(OUT) else -1)
