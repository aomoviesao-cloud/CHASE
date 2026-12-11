"""The restoration crew's work outfit: the game's own pieces it is built from, pulled out of the
archives for the Blender build (not kept in git).

Writes under <art folder> (out/art/crew):
  meshes\\<path>.nif        each piece's male and female mesh, as the game has them
  materials\\<path>.bgsm    their materials
  textures\\<path>.dds      the textures those materials use (and a .png beside each, for Blender)
  pieces.json               which file is which piece

usage: crew_outfit_game.py <Fallout 4 Data folder> <art folder>
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "esm"))
import clean_flags as cf  # noqa: E402  (the archive readers)

# piece -> (male mesh, female mesh), relative to Meshes\ (Fallout4.esm's armor addons)
PIECES = {
    "settler": ("clothes\\wastelandcommon\\outfitm.nif", "clothes\\wastelandcommon\\outfitf.nif"),  # the work shirt and trousers (ClothesWastelandCommon)
    "base": ("clothes\\sturgess\\sturgesstorso.nif", "clothes\\sturgess\\sturgesftorso.nif"),        # AASturgesClothes (his tool belt)
    "gloves": ("clothes\\sturgess\\sturgessgloves.nif", "clothes\\sturgess\\sturgesfgloves.nif"),    # AASturgesGloves
    "knee_l": ("armor\\leather\\m_leg_lite_l.nif", "armor\\leather\\f_leg_lite_l.nif"),              # AA_Leather_Leg_Left_1_Lite
    "knee_r": ("armor\\leather\\m_leg_lite_r.nif", "armor\\leather\\f_leg_lite_r.nif"),              # AA_Leather_Leg_Right_1_Lite
    "bandana": ("armor\\doggear\\bandanam.nif", "armor\\doggear\\bandanaf.nif"),                     # AA_Bandana
    "hardhat": ("clothes\\hats\\mhardhat.nif", "clothes\\hats\\fhardhat.nif"),                       # AAClothesHardHat
    "mm_hat": ("armor\\minutemanunderarmor\\mhat.nif", "armor\\minutemanunderarmor\\fhat.nif"),      # AAClothesMinutemanHat
    "goggles": ("clothes\\piper\\pipergogglesm.nif", "clothes\\piper\\pipergogglesf.nif"),           # AAClothesPiperGoggles
    "mm_outfit": ("armor\\minutemanunderarmor\\munderarmor.nif", "armor\\minutemanunderarmor\\funderarmor.nif"),  # its patch art
    "scarf": ("armor\\metal\\mscarf.nif", "armor\\metal\\mscarf.nif"),                               # AA_Metal_Helmet_Scarf (one size)
    "clipboard": ("props\\clipboard.nif", "props\\clipboard.nif"),                                   # Clipboard01
    "pencil": ("animobjects\\animobjectpencil.nif", "animobjects\\animobjectpencil.nif"),            # Pencil
    "hammer": ("animobjects\\animobjecthammer.nif", "animobjects\\animobjecthammer.nif"),            # the carpenter's, in its loop
}
# textures no mesh above names: the Minutemen emblem as the game paints it on walls (its alpha is
# the emblem's shape: printed on the vest, the apron and the armband)
EXTRA_TEXTURES = {"textures\\decals\\logominutemen01_d.dds",
                  # the hammer's own (its mesh names them itself, with no material file): for the previews
                  "textures\\props\\garage\\garagetoolhammer01_d.dds", "textures\\props\\garage\\garagetoolhammer01_n.dds"}

MAT_RE = re.compile(rb"[A-Za-z0-9_\\/ .:-]{4,}\.bgsm", re.I)
TEX_RE = re.compile(rb"[A-Za-z0-9_\\/ .-]{4,}\.dds", re.I)


def norm(path, root):
    p = path.replace("/", "\\").lower()
    i = p.find(root + "\\")
    return p[i + len(root) + 1:] if i >= 0 else p.lstrip("\\")


def main():
    data, art = sys.argv[1], sys.argv[2]
    wanted = {"meshes\\" + m for pair in PIECES.values() for m in pair}
    nifs = cf.read_gnrl(os.path.join(data, "Fallout4 - Meshes.ba2"), wanted)
    missing = sorted(wanted - set(nifs))
    if missing:
        print("not in the archive:", ", ".join(missing))
    mats = set()
    for name, blob in nifs.items():
        out = os.path.join(art, name)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "wb") as f:
            f.write(blob)
        for m in MAT_RE.findall(blob):
            mats.add("materials\\" + norm(m.decode("latin1"), "materials"))
    got = cf.read_gnrl(os.path.join(data, cf.MATERIALS), mats)
    texs = set()
    for name, blob in got.items():
        out = os.path.join(art, name)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "wb") as f:
            f.write(blob)
        for t in TEX_RE.findall(blob):
            texs.add("textures\\" + norm(t.decode("latin1"), "textures"))
    texs |= EXTRA_TEXTURES
    found = {}
    for a in cf.TEXTURE_ARCHIVES:
        p = os.path.join(data, a)
        if os.path.exists(p):
            found.update(cf.read_dx10(p, texs - set(found)))
    for name, blob in found.items():
        out = os.path.join(art, name)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "wb") as f:
            f.write(blob)
        try:
            cf.load_rgba(blob).save(out[:-4] + ".png")
        except Exception as e:  # noqa: BLE001 (a format Pillow cannot read: the .dds is kept)
            print("no png for", name, e)
    with open(os.path.join(art, "pieces.json"), "w", encoding="utf-8") as f:
        json.dump({"pieces": PIECES, "materials": sorted(got), "textures": sorted(found)}, f, indent=1)
    print(f"{len(nifs)} meshes, {len(got)} of {len(mats)} materials, {len(found)} of {len(texs)} textures -> {art}")


if __name__ == "__main__":
    main()
