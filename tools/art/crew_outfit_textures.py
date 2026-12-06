"""The restoration crew outfit's textures and materials, from the game's own (crew_outfit_game.py
pulled them out): recoloured to the concept's palette, nothing painted in.

  MinutemanWork   the militia outfit's texture: its tan shirt colonial blue (#2E4D73), the
                  trousers (the UV triangles crew_outfit_blender.py wrote) workwear brown (#7A5A43)
  Bandana         the game's red bandana, faded cream (#E6D0C4)
  Apron           a plain piece of the game's leather (Armor\\Leather\\Torso), laid over the whole
                  apron, leather brown (#6B4A33)

Each: _d / _n / _s .dds into <assets>\\Textures\\DPLC\\Crew (and .png into <art>\\textures\\dplc\\crew
for Blender's previews), and a .BGSM into <assets>\\Materials\\DPLC\\Crew: the game's own material
for that piece with its texture paths pointed at ours (its render settings kept).

usage: crew_outfit_textures.py <art folder> <assets folder>
"""
import json
import os
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "esm"))
import clean_flags as cf  # noqa: E402

COLONIAL_BLUE = (46, 77, 115)
WORKWEAR_BROWN = (122, 90, 67)
FADED_CREAM = (150, 124, 92)  # the concept's cream dulled to its dusty tan: lighter, it read as a white neck brace in game (2026-12-06)
LEATHER = (107, 74, 51)


def colorize(img, colour, mask):
    """img's light and shade in colour where mask is white: the luminance divided by its mean
    under the mask, times the colour (the grain, folds and dirt kept)."""
    lum = img.convert("L")
    stat_src = lum.resize((1, 1), Image.BOX) if mask is None else None
    if mask is not None:
        hist = lum.histogram(mask=mask.point(lambda v: 255 if v > 127 else 0))
        n = sum(hist) or 1
        mean = sum(i * c for i, c in enumerate(hist)) / n
    else:
        mean = stat_src.getpixel((0, 0))
    mean = max(mean, 1.0)
    # the shade kept softer than the source's (x0.75 round the mean): a worn, muted cloth, not a
    # bright one
    bands = [lum.point(lambda v, c=c: max(0, min(255, int((mean + (v - mean) * 0.75) / mean * c)))) for c in colour]
    out = Image.merge("RGB", bands)
    # a fifth of the way back to grey: sun-faded, as the concept's cloth
    out = Image.blend(out, out.convert("L").convert("RGB"), 0.2)
    if mask is None:
        return out
    return Image.composite(out, img.convert("RGB"), mask)


def hue_mask(img, lo, hi, min_sat):
    """White where the hue (degrees) is in [lo, hi] and the saturation over min_sat."""
    hsv = img.convert("RGB").convert("HSV")
    h, s, _ = hsv.split()
    lo8, hi8, s8 = int(lo / 360 * 255), int(hi / 360 * 255), int(min_sat * 255)
    mh = h.point(lambda v: 255 if lo8 <= v <= hi8 else 0)
    ms = s.point(lambda v: 255 if v >= s8 else 0)
    return ImageChops.multiply(mh, ms).filter(ImageFilter.GaussianBlur(1.2))


def uv_mask(size, files):
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    w, h = size
    for fn in files:
        if not os.path.exists(fn):
            continue
        for tri in json.load(open(fn, encoding="utf-8")):
            d.polygon([(u * w, (1.0 - v) * h) for u, v in tri], fill=255)
    return m.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(2))


def save(img, art, assets, name):
    cf.write_dds_bc3(img.convert("RGBA"), os.path.join(assets, "Textures", "DPLC", "Crew", name + ".dds"))
    p = os.path.join(art, "textures", "dplc", "crew", name.lower() + ".png")
    os.makedirs(os.path.dirname(p), exist_ok=True)
    img.save(p)


def tex(art, rel):
    return Image.open(os.path.join(art, "textures", rel + ".png")).convert("RGB")


def material(art, assets, src_rel, name, vanilla_base):
    blob = open(os.path.join(art, "materials", src_rel), "rb").read()
    out = cf.patch_bgsm_textures(blob, {
        vanilla_base + "_d.dds": "DPLC/Crew/" + name + "_d.dds",
        vanilla_base + "_n.dds": "DPLC/Crew/" + name + "_n.dds",
        vanilla_base + "_s.dds": "DPLC/Crew/" + name + "_s.dds",
    })
    if out == blob:
        print("warning: no texture path replaced in", src_rel)
    p = os.path.join(assets, "Materials", "DPLC", "Crew", name + ".BGSM")
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        f.write(out)


def main():
    art, assets = sys.argv[1], sys.argv[2]
    # the militia outfit: shirt blue, trousers brown
    d = tex(art, "armor\\minutemanunderarmor\\minutemenunderarmor_d")
    # the cloth pieces crew_outfit_blender.py found (UV islands): the shirt's tan colonial blue
    # (its blue inner shirt left as it is), the trousers workwear brown
    shirt = uv_mask(d.size, [os.path.join(art, "uv_shirt_m.json"), os.path.join(art, "uv_shirt_f.json")])
    trousers = uv_mask(d.size, [os.path.join(art, "uv_trousers_m.json"), os.path.join(art, "uv_trousers_f.json")])
    tan = ImageChops.multiply(hue_mask(d, 18, 60, 0.12), shirt)
    d2 = colorize(d, COLONIAL_BLUE, tan)
    d2 = colorize(d2, WORKWEAR_BROWN, trousers)
    save(d2, art, assets, "MinutemanWork_d")
    save(tex(art, "armor\\minutemanunderarmor\\minutemenunderarmor_n"), art, assets, "MinutemanWork_n")
    save(tex(art, "armor\\minutemanunderarmor\\minutemenunderarmor_s"), art, assets, "MinutemanWork_s")
    material(art, assets, "armor\\minutemanunderarmor\\minutemanunderarmor.bgsm", "MinutemanWork",
             "armor/minutemanunderarmor/minutemenunderarmor")
    # the bandana: faded cream
    b = tex(art, "armor\\doggear\\bandanared_d")
    save(colorize(b, FADED_CREAM, None), art, assets, "Bandana_d")
    save(tex(art, "armor\\doggear\\bandanared_n"), art, assets, "Bandana_n")
    save(tex(art, "armor\\doggear\\bandanared_s"), art, assets, "Bandana_s")
    material(art, assets, "armor\\doggear\\bandanared.bgsm", "Bandana", "armor/doggear/bandanared")
    # the apron: the grain of the militia outfit's own brown leather (its collar piece), its fine
    # detail only (the piece minus its blur), laid in overlapping pieces at random places and
    # turns so nothing repeats in a pattern; the colour flat leather brown under it, a little
    # uneven; the normal map from that grain (the game's leather armour texture is all straps)
    src = tex(art, "armor\\minutemanunderarmor\\minutemenunderarmor_d").convert("L")
    w, h = src.size
    patch = src.crop((int(w * 0.34), int(h * 0.10), int(w * 0.34) + 260, int(h * 0.10) + 260))
    detail = ImageChops.subtract(patch, patch.filter(ImageFilter.GaussianBlur(6)), 1.0, 128)
    size = 1024
    acc = Image.new("L", (size, size), 128)
    feather = Image.new("L", (260, 260), 0)
    ImageDraw.Draw(feather).rectangle((40, 40, 220, 220), fill=255)
    feather = feather.filter(ImageFilter.GaussianBlur(25))
    rng = random.Random(4417)
    for _ in range(90):
        piece = detail.rotate(rng.choice((0, 90, 180, 270)))
        if rng.random() < 0.5:
            piece = piece.transpose(Image.FLIP_LEFT_RIGHT)
        acc.paste(piece, (rng.randint(-130, size - 130), rng.randint(-130, size - 130)), feather)
    grain = acc.point(lambda v: max(0, min(255, int(128 + (v - 128) * 1.4))))
    uneven = Image.effect_noise((64, 64), 40).resize((size, size), Image.BICUBIC).filter(ImageFilter.GaussianBlur(30))
    base = Image.new("RGB", (size, size), LEATHER)
    shade = ImageChops.add(ImageChops.subtract(grain, Image.new("L", (size, size), 128), 1.0, 0),
                           ImageChops.subtract(uneven, Image.new("L", (size, size), 128), 0.6, 0))
    dark = ImageChops.subtract(Image.new("L", (size, size), 128), grain, 1.0, 0)
    col = ImageChops.add(base, Image.merge("RGB", (shade, shade, shade)))
    col = ImageChops.subtract(col, Image.merge("RGB", (dark, dark, dark)))
    save(col, art, assets, "Apron_d")
    hgt = grain.filter(ImageFilter.GaussianBlur(1.2))
    gx = hgt.filter(ImageFilter.Kernel((3, 3), (-1, 0, 1, -2, 0, 2, -1, 0, 1), 8, 128))
    gy = hgt.filter(ImageFilter.Kernel((3, 3), (-1, -2, -1, 0, 0, 0, 1, 2, 1), 8, 128))
    save(Image.merge("RGB", (gx, gy, Image.new("L", (size, size), 255))), art, assets, "Apron_n")
    save(Image.new("RGB", (size, size), (34, 46, 0)), art, assets, "Apron_s")  # low shine, as worn leather
    material(art, assets, "armor\\minutemanunderarmor\\minutemanunderarmor.bgsm", "Apron",
             "armor/minutemanunderarmor/minutemenunderarmor")
    # the foreman's armband: the bandana's cloth in a dark colonial blue
    save(colorize(b, (30, 48, 78), None), art, assets, "Armband_d")
    save(tex(art, "armor\\doggear\\bandanared_n"), art, assets, "Armband_n")
    save(tex(art, "armor\\doggear\\bandanared_s"), art, assets, "Armband_s")
    material(art, assets, "armor\\doggear\\bandanared.bgsm", "Armband", "armor/doggear/bandanared")
    print("crew textures and materials written")


if __name__ == "__main__":
    main()
