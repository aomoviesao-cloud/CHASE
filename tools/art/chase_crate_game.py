"""The C.H.A.S.E. supply crate's game files, from chase_crate.py's atlas.

Writes (not kept in git; xmake dplc-package ships out/assets):
  out/assets/Textures/DPLC/ChaseCrate_d.dds, _n.dds, _s.dds  (BC3 with mips)
  out/assets/Materials/DPLC/ChaseCrate.BGSM   the game's own footlocker material, its texture
                                              paths pointed at ours (render settings kept)
  <art>/footlocker01_template.nif             the game's footlocker, read by the Blender export
                                              for its root, flags and collision setup (its own
                                              mesh is dropped there)

usage: chase_crate_game.py <Fallout 4 Data folder> <art folder (out/art/crate)> <assets folder (out/assets)>
"""
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "esm"))
import clean_flags as cf  # noqa: E402


def main():
    data, art, assets = sys.argv[1], sys.argv[2], sys.argv[3]
    tex = os.path.join(assets, "Textures", "DPLC")
    for suffix in ("d", "n", "s"):
        img = Image.open(os.path.join(art, f"crate_{suffix}.png")).convert("RGBA")
        cf.write_dds_bc3(img, os.path.join(tex, f"ChaseCrate_{suffix}.dds"))
    mats = cf.read_gnrl(os.path.join(data, "Fallout4 - Materials.ba2"), {"materials\\props\\footlocker01.bgsm"})
    if not mats:
        raise SystemExit("Materials\\Props\\FootLocker01.BGSM not found")
    blob = cf.patch_bgsm_textures(list(mats.values())[0], {
        "props/footlocker01_d.dds": "DPLC/ChaseCrate_d.dds",
        "props/footlocker01_n.dds": "DPLC/ChaseCrate_n.dds",
        "props/footlocker01_s.dds": "DPLC/ChaseCrate_s.dds",
    })
    mat_dir = os.path.join(assets, "Materials", "DPLC")
    os.makedirs(mat_dir, exist_ok=True)
    with open(os.path.join(mat_dir, "ChaseCrate.BGSM"), "wb") as f:
        f.write(blob)
    nifs = cf.read_gnrl(os.path.join(data, "Fallout4 - Meshes.ba2"), {"meshes\\props\\footlocker01.nif"})
    if not nifs:
        raise SystemExit("Meshes\\Props\\FootLocker01.nif not found")
    with open(os.path.join(art, "footlocker01_template.nif"), "wb") as f:
        f.write(list(nifs.values())[0])
    print("textures, material and template written")


if __name__ == "__main__":
    main()
