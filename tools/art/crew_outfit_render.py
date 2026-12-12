"""Turnaround previews of the crew outfit meshes (front, side, back), for approval before they
are shipped: each .nif imported with PyNifly (its textures from the art folder's .png copies),
the arms brought down from the bind pose, rendered with Eevee on a plain dark ground.

Writes <out>\\<stem>_front.png, _side.png, _back.png for each .nif given.

usage: blender -b --factory-startup -P tools/art/crew_outfit_render.py -- <art> <out> <nif> [<nif> ...]
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index("--") + 1:]
ART, OUT = os.path.abspath(args[0]), os.path.abspath(args[1])
NIFS = [os.path.abspath(a) for a in args[2:]]

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.preferences.addon_enable(module="io_scene_nifly")
os.chdir(ART)
os.makedirs(OUT, exist_ok=True)
scene = bpy.context.scene
for engine in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE", "CYCLES"):
    try:
        scene.render.engine = engine
        break
    except TypeError:
        continue
scene.render.resolution_x = 700
scene.render.resolution_y = 1150
scene.render.film_transparent = False
world = bpy.data.worlds.new("World")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.035, 0.035, 0.037, 1.0)
world.node_tree.nodes["Background"].inputs[1].default_value = 1.0


def light(name, kind, loc, energy, size=None):
    data = bpy.data.lights.new(name, kind)
    data.energy = energy
    if size is not None:
        data.size = size
    ob = bpy.data.objects.new(name, data)
    ob.location = loc
    scene.collection.objects.link(ob)
    direction = Vector((0, 0, 60)) - Vector(loc)
    ob.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return ob


light("Key", "AREA", (120, 260, 190), 1.0e6, 120)
light("Fill", "AREA", (-220, 160, 90), 3.5e5, 160)
light("Rim", "AREA", (40, -260, 200), 6.0e5, 120)
light("Back", "AREA", (-60, -260, 120), 3.5e5, 160)

cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
cam.data.type = "ORTHO"
cam.data.ortho_scale = 140.0
cam.data.clip_end = 2000.0
scene.collection.objects.link(cam)
scene.camera = cam


def arms_down(arma):
    """The upper arms turned down from the bind pose (out to the sides) toward the body, round the
    shoulder joint, so the clothes are seen as worn."""
    bpy.context.view_layer.objects.active = arma
    bpy.ops.object.mode_set(mode="POSE")
    for name, angle in (("Arm_UpperArm.L", -58.0), ("Arm_UpperArm.R", 58.0)):
        pb = arma.pose.bones.get(name)
        if not pb:
            continue
        head = pb.head.copy()
        rot = Matrix.Translation(head) @ Matrix.Rotation(math.radians(angle), 4, "Y") @ Matrix.Translation(-head)
        pb.matrix = rot @ pb.matrix
        bpy.context.view_layer.update()
    # the forearms brought forward (as when a man holds his rifle) with the twist the game gives the
    # upper arm's helper bones: what is bound to the upper arm alone parts from the sleeve here
    for name, angle in (("Arm_UpperArm.L", 30.0), ("Arm_UpperArm.R", 30.0)):
        pb = arma.pose.bones.get(name)
        if not pb:
            continue
        head = pb.head.copy()
        pb.matrix = (Matrix.Translation(head) @ Matrix.Rotation(math.radians(angle), 4, "X") @ Matrix.Translation(-head)
                     @ pb.matrix)
        bpy.context.view_layer.update()
    # the upper arm rolled inward, its twist bones taking part of the roll back (most at the shoulder)
    ROLL = 40.0
    for s, sign in (("L", 1.0), ("R", -1.0)):
        joint, elbow = arma.pose.bones.get(f"Arm_UpperArm.{s}"), arma.pose.bones.get(f"Arm_ForeArm1.{s}")
        if not joint or not elbow:
            continue
        line = (elbow.head - joint.head).normalized()
        at = joint.head.copy()

        def turned(degrees):
            return Matrix.Translation(at) @ Matrix.Rotation(math.radians(degrees * sign), 4, line) @ Matrix.Translation(-at)
        twists = [pb for pb in arma.pose.bones if pb.name.endswith("." + s) and "UpperTwist" in pb.name]
        before = {pb.name: pb.matrix.copy() for pb in twists}
        joint.matrix = turned(ROLL) @ joint.matrix
        bpy.context.view_layer.update()
        for pb in sorted(twists, key=lambda p: len(p.parent_recursive)):
            pb.matrix = turned(ROLL * (0.35 if "UpperTwist1" in pb.name else 0.7)) @ before[pb.name]
            bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode="OBJECT")


for nif in NIFS:
    for o in list(bpy.data.objects):
        if o.type in ("MESH", "ARMATURE", "EMPTY"):
            bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.import_scene.pynifly(filepath=nif)
    arma = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    for o in list(bpy.data.objects):
        if o.type == "MESH" and (o.name.startswith("Collidable") or o.name.startswith("Cloth:") or o.name.startswith("bhk")):
            bpy.data.objects.remove(o, do_unlink=True)
    if arma:
        arms_down(arma)
    # every material built again from its texture set (the art folder's newest .png copies; PyNifly
    # leaves out a texture it cannot find in the game's Data): colour, the normal map (DirectX:
    # green flipped), a dull cloth sheen, steel a little metallic
    missing = []
    for o in bpy.data.objects:
        if o.type != "MESH":
            continue
        for m in o.data.materials:
            if not m or "BSShaderTextureSet_Diffuse" not in m.keys():
                continue

            def png(key):
                p = str(m.get(key, "")).replace("/", "\\").lower()
                if not p:
                    return None
                if not p.startswith("textures\\"):
                    p = "textures\\" + p
                f = os.path.join(ART, os.path.splitext(p)[0] + ".png")
                if not os.path.exists(f):
                    missing.append(f)
                    return None
                return bpy.data.images.load(f, check_existing=True)
            m.use_nodes = True
            nt = m.node_tree
            nt.nodes.clear()
            outn = nt.nodes.new("ShaderNodeOutputMaterial")
            bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
            nt.links.new(bsdf.outputs[0], outn.inputs[0])
            bsdf.inputs["Roughness"].default_value = 0.8
            if "Metal" in str(m.get("BSLSP_Shader_Name", "")):
                bsdf.inputs["Metallic"].default_value = 0.6
                bsdf.inputs["Roughness"].default_value = 0.45
            dimg = png("BSShaderTextureSet_Diffuse")
            if dimg:
                tn = nt.nodes.new("ShaderNodeTexImage")
                tn.image = dimg
                nt.links.new(tn.outputs["Color"], bsdf.inputs["Base Color"])
            nimg = png("BSShaderTextureSet_Normal")
            if nimg:
                nimg.colorspace_settings.name = "Non-Color"
                tn = nt.nodes.new("ShaderNodeTexImage")
                tn.image = nimg
                sep = nt.nodes.new("ShaderNodeSeparateColor")
                inv = nt.nodes.new("ShaderNodeMath")
                inv.operation = "SUBTRACT"
                inv.inputs[0].default_value = 1.0
                comb = nt.nodes.new("ShaderNodeCombineColor")
                nm = nt.nodes.new("ShaderNodeNormalMap")
                nm.inputs["Strength"].default_value = 0.7
                nt.links.new(tn.outputs["Color"], sep.inputs[0])
                nt.links.new(sep.outputs[0], comb.inputs[0])
                nt.links.new(sep.outputs[1], inv.inputs[1])
                nt.links.new(inv.outputs[0], comb.inputs[1])
                nt.links.new(sep.outputs[2], comb.inputs[2])
                nt.links.new(comb.outputs[0], nm.inputs["Color"])
                nt.links.new(nm.outputs[0], bsdf.inputs["Normal"])
    if missing:
        print("textures not found:", sorted(set(missing)))
    stem = os.path.splitext(os.path.basename(nif))[0]
    # the waist close (the belt, its buckle and pouches), a little from the man's left
    zs = [(o.matrix_world @ v.co).z for o in bpy.data.objects if o.type == "MESH" and o.name.startswith("CrewBelt")
          for v in o.data.vertices]
    waist_z = sum(zs) / len(zs) if zs else 74.0
    for view, loc, look_z, scale, res in (("front", (0, 400, 62), 62, 140.0, (700, 1150)),
                                          ("side", (-400, 0, 62), 62, 140.0, (700, 1150)),
                                          ("back", (0, -400, 62), 62, 140.0, (700, 1150)),
                                          ("waist", (-150, 370, waist_z + 6), waist_z, 44.0, (1100, 620)),
                                          ("waistback", (150, -370, waist_z + 6), waist_z, 44.0, (1100, 620)),
                                          ("chest", (-110, 380, 112), 104, 40.0, (1000, 760)),
                                          ("arm", (-390, 60, 110), 96, 46.0, (900, 900)),
                                          ("armback", (-330, -230, 120), 94, 46.0, (900, 900)),
                                          ("collar", (-60, 380, 190), 110, 40.0, (900, 760)),
                                          ("collarback", (120, -370, 170), 108, 40.0, (900, 760))):
        scene.render.resolution_x, scene.render.resolution_y = res
        cam.data.ortho_scale = scale
        cam.location = loc
        cam.rotation_euler = (Vector((0, 0, look_z)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(OUT, f"{stem}_{view}.png")
        bpy.ops.render.render(write_still=True)
    print("rendered", stem)
