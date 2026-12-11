"""The restoration crew outfit's textures and materials (round 3), from the game's own textures
(crew_outfit_game.py pulled them out) with new layers made here: cloth weaves, wear, stitching,
pockets, the Minutemen emblem (the game's own wall decal, its alpha the emblem's shape).

  MinutemanWork  the settlers' work clothes' texture: the shirt dusty tan canvas (#C2A77C) with two
                 chest pockets, the trousers colonial blue denim (#2E4D73) with leather knee patches
  Vest           the same layout (the vest is made of the shirt's faces): denim, its pockets, the
                 emblem on the left breast, brass buttons down its front
  Leather        plain worn leather (#5A3B28): belt, pouches, straps
  Apron          the leather with the emblem on the bib and a stitched front pocket
  Metal          worn steel: the buckle
  Bandana        the game's bandana, colonial blue
  Armband        dark colonial blue cloth, the emblem on its outer side

Where the marks go (pockets, emblem, buttons, knees, the apron's bib, the armband's size) comes from
crew_outfit_blender.py (<art>\\marks_<m|f>.json, apron_<m|f>.json, armband_<m|f>.json); a mark that
on both is painted once, between the two (one far apart on the woman's UVs at both).

Each: _d / _n / _s .dds into <assets>\\Textures\\DPLC\\Crew (and .png into <art>\\textures\\dplc\\crew
for Blender's previews), and a .BGSM into <assets>\\Materials\\DPLC\\Crew: the game's own material
for that kind of piece with its texture paths pointed at ours (its render settings kept).

usage: crew_outfit_textures.py <art folder> <assets folder>
"""
import json
import os
import random
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "esm"))
import clean_flags as cf  # noqa: E402

COLONIAL_BLUE = (46, 77, 115)   # #2E4D73
DENIM = (38, 60, 92)            # the colonial blue as worn, dark denim (the concept's jeans)
BOOT_LEATHER = (112, 80, 54)
DUSTY_TAN = (194, 167, 124)     # #C2A77C
LEATHER = (90, 59, 40)          # #5A3B28
EMBLEM_CREAM = (216, 204, 178)
BRASS = (150, 118, 62)
STEEL = (92, 90, 86)            # dark worn steel, as the concept's buckle

# ---------------------------------------------------------------- helpers


def colorize(img, colour, mask, contrast=0.75, fade=0.2):
    """img's light and shade in colour where mask is white: the luminance divided by its mean
    under the mask, times the colour (the grain, folds and dirt kept), the shade softened round
    the mean (contrast) and faded a little toward grey (sun-faded cloth)."""
    lum = img.convert("L")
    if mask is not None:
        hist = lum.histogram(mask=mask.point(lambda v: 255 if v > 127 else 0))
        n = sum(hist) or 1
        mean = sum(i * c for i, c in enumerate(hist)) / n
    else:
        mean = lum.resize((1, 1), Image.BOX).getpixel((0, 0))
    mean = max(mean, 1.0)
    bands = [lum.point(lambda v, c=c: max(0, min(255, int((mean + (v - mean) * contrast) / mean * c)))) for c in colour]
    out = Image.merge("RGB", bands)
    out = Image.blend(out, out.convert("L").convert("RGB"), fade)
    if mask is None:
        return out
    return Image.composite(out, img.convert("RGB"), mask)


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


def noise(size, cells, seed, blur=0.0):
    """Smooth noise in 0..255: random cells x cells scaled up."""
    rng = np.random.default_rng(seed)
    small = Image.fromarray((rng.random((cells, cells)) * 255).astype(np.uint8))
    out = small.resize(size, Image.BICUBIC)
    return out.filter(ImageFilter.GaussianBlur(blur)) if blur else out


def modulate(img, pattern, amount, mask=None):
    """img lightened and darkened by pattern (128 = no change) by up to +-amount (0..1)."""
    a = np.asarray(img.convert("RGB"), dtype=np.float32)
    p = (np.asarray(pattern, dtype=np.float32) - 128.0) / 128.0
    k = 1.0 + p[..., None] * amount
    out = np.clip(a * k, 0, 255).astype(np.uint8)
    res = Image.fromarray(out)
    return res if mask is None else Image.composite(res, img.convert("RGB"), mask)


def twill(size, period=5.0, seed=1):
    """Denim's diagonal twill: fine slanted ribs, broken up by the yarn's unevenness."""
    w, h = size
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    ribs = np.sin((x + y * 0.55) * (2 * np.pi / period))
    slub = (np.asarray(noise(size, w // 6, seed), dtype=np.float32) - 128.0) / 128.0
    v = 128.0 + 70.0 * ribs * (0.6 + 0.4 * slub) + 30.0 * slub
    return Image.fromarray(np.clip(v, 0, 255).astype(np.uint8))


def canvas(size, period=4.0, seed=2):
    """A plain canvas weave: warp and weft crossing."""
    w, h = size
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    v = np.sin(x * 2 * np.pi / period) * np.sin(y * 2 * np.pi / period)
    slub = (np.asarray(noise(size, w // 8, seed), dtype=np.float32) - 128.0) / 128.0
    return Image.fromarray(np.clip(128.0 + 55.0 * v + 25.0 * slub, 0, 255).astype(np.uint8))


def dust(img, size, seed, colour, amount, mask, cells=(34, 150)):
    """Dust and wear in blotches (the concept's mottled, sun-and-dirt worn cloth)."""
    big = noise(size, cells[0], seed)
    mid = noise(size, cells[1], seed + 1)
    a = np.asarray(big, dtype=np.float32) * 0.6 + np.asarray(mid, dtype=np.float32) * 0.4
    a = np.clip((a - 120.0) * 2.2, 0, 255) * amount
    m = Image.fromarray(a.astype(np.uint8))
    if mask is not None:
        m = ImageChops.multiply(m, mask)
    layer = Image.new("RGB", size, colour)
    return Image.composite(layer, img.convert("RGB"), m)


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
    p = os.path.join(assets, "Materials", "DPLC", "Crew", name + ".BGSM")
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        f.write(out)


def normal_from_height(hgt, strength=8):
    gx = hgt.filter(ImageFilter.Kernel((3, 3), (-1, 0, 1, -2, 0, 2, -1, 0, 1), strength, 128))
    gy = hgt.filter(ImageFilter.Kernel((3, 3), (-1, -2, -1, 0, 0, 0, 1, 2, 1), strength, 128))
    return Image.merge("RGB", (gx, gy, Image.new("L", hgt.size, 255)))


# ---------------------------------------------------------------- marks (painted in UV space)

def load_marks(art, stem):
    """The m and f files' marks; the f one kept only where it lands elsewhere than the m one."""
    got = [json.load(open(p, encoding="utf-8")) for p in
           (os.path.join(art, f"{stem}_{s}.json") for s in ("m", "f")) if os.path.exists(p)]
    return got


def merged_marks(got):
    """The man's and the woman's marks as one: the same mark on both (their UVs a hair apart) at
    the middle of the two, painted once (2026-12-11: painted at both, the emblem, pockets, buttons and
    knee patches showed twice, a little apart); one far apart on the two kept twice."""
    if len(got) < 2:
        return got[0] if got else {}

    def avg(a, b):
        if abs(a["c"][0] - b["c"][0]) > 0.03 or abs(a["c"][1] - b["c"][1]) > 0.03:
            return None
        out = dict(a)
        for k in ("c", "x", "z"):
            out[k] = [(a[k][0] + b[k][0]) / 2, (a[k][1] + b[k][1]) / 2]
        return out

    m, f = got[0], got[1]
    res = {}
    for key in set(m) | set(f):
        a, b = m.get(key), f.get(key)
        if isinstance(a, list) or isinstance(b, list):
            a, b = a or [], b or []
            items = []
            for i in range(max(len(a), len(b))):
                x = a[i] if i < len(a) else None
                y = b[i] if i < len(b) else None
                both = avg(x, y) if x and y else None
                items += [both] if both else [v for v in (x, y) if v]
            res[key] = items
        else:
            both = avg(a, b) if a and b else None
            res[key] = both or a or b
    return res


def place(layer_rgba, mark, size, mirror=True):
    """layer_rgba (a picture of the mark as seen from the front, w x h units of the mark) laid on
    a texture of `size` where the mark says: the UVs of its centre, a unit across (+X, the man's
    right: the viewer's left) and a unit up. Returns the full-size RGBA layer."""
    S_w, S_h = size
    cu, cv = mark["c"]
    xu, xv = mark["x"]
    zu, zv = mark["z"]
    w, h = mark["w"], mark["h"]
    # texture pixel of (a, b) units from the centre: P = C + A a + B b
    C = np.array([cu * S_w, (1.0 - cv) * S_h])
    A = np.array([(xu - cu) * S_w, -(xv - cv) * S_h])
    B = np.array([(zu - cu) * S_w, -(zv - cv) * S_h])
    M = np.array([[A[0], B[0]], [A[1], B[1]]])
    Minv = np.linalg.inv(M)
    Iw, Ih = layer_rgba.size
    # source pixel of (a, b): sx = (w/2 - a)/w Iw (the viewer's right is -X), sy = (h/2 - b)/h Ih
    sa = -Iw / w if mirror else Iw / w
    sb = -Ih / h
    # (a, b) = Minv (P - C); s = S0 + diag(sa, sb) (a, b)
    T = np.diag([sa, sb]) @ Minv
    off = np.array([Iw / 2.0, Ih / 2.0]) - T @ C
    coeffs = (T[0, 0], T[0, 1], off[0], T[1, 0], T[1, 1], off[1])
    return layer_rgba.transform((S_w, S_h), Image.AFFINE, coeffs, resample=Image.BICUBIC,
                                fillcolor=(0, 0, 0, 0))


def paint(img, layer_rgba):
    base = img.convert("RGBA")
    base.alpha_composite(layer_rgba)
    return base.convert("RGB")


def emblem_layer(art, colour, px, wear_seed, opacity=0.9):
    """The emblem as an RGBA picture px wide: colour where the game's decal has alpha, worn."""
    src = Image.open(os.path.join(art, "textures", "decals", "logominutemen01_d.png")).convert("RGBA")
    a = src.split()[3].resize((px, px), Image.LANCZOS)
    wear = noise((px, px), max(4, px // 10), wear_seed)
    wear = wear.point(lambda v: 255 if v > 70 else int(v * 3.6))
    a = ImageChops.multiply(a, wear).point(lambda v: int(v * opacity))
    out = Image.new("RGBA", (px, px), colour + (0,))
    out.putalpha(a)
    return out


def pocket_layer(px_per_unit, w, h, cloth_rgb, stitch_rgb, button=None):
    """A patch pocket with its flap, seen from the front: w x h units, drawn px_per_unit."""
    W, H = int(w * px_per_unit), int(h * px_per_unit)
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(out)
    edge = max(2, px_per_unit // 6)
    # the pocket's body: its edge a little darker (the seam's shadow), stitches inside it
    d.rectangle((0, 0, W - 1, H - 1), outline=tuple(int(c * 0.55) for c in cloth_rgb) + (200,), width=edge)
    flap_h = int(H * 0.32)
    d.rectangle((0, 0, W - 1, flap_h), fill=tuple(int(c * 0.82) for c in cloth_rgb) + (150,))
    d.line((0, flap_h, W - 1, flap_h), fill=tuple(int(c * 0.45) for c in cloth_rgb) + (230,), width=edge)
    dash = max(3, px_per_unit // 3)
    for y in (edge * 2, H - edge * 2):
        for x in range(edge * 2, W - edge * 2, dash * 2):
            d.line((x, y, min(W - edge * 2, x + dash), y), fill=stitch_rgb + (170,), width=max(1, edge // 2))
    for x in (edge * 2, W - edge * 2):
        for y in range(flap_h + edge * 2, H - edge * 2, dash * 2):
            d.line((x, y, x, min(H - edge * 2, y + dash)), fill=stitch_rgb + (170,), width=max(1, edge // 2))
    if button:
        r = max(3, px_per_unit // 3)
        cx, cy = W // 2, flap_h - r * 2
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=button + (255,), outline=(40, 32, 20, 255))
    return out


def knee_layer(leather, px_per_unit, w, h, seed):
    """A sewn-on leather knee patch: rounded, its edge stitched, a little shadow round it."""
    W, H = int(w * px_per_unit), int(h * px_per_unit)
    rng = random.Random(seed)
    lx, ly = rng.randint(0, leather.width - W - 1), rng.randint(0, leather.height - H - 1)
    piece = leather.crop((lx, ly, lx + W, ly + H)).point(lambda v: int(v * 0.85)).convert("RGBA")
    m = Image.new("L", (W, H), 0)
    pad = max(2, px_per_unit // 4)
    ImageDraw.Draw(m).rounded_rectangle((pad, pad, W - pad, H - pad), radius=int(px_per_unit * 1.6), fill=255)
    rough = noise((W, H), 12, seed).point(lambda v: 255 if v > 22 else 0)  # a worn hole here and there
    m = ImageChops.multiply(m, rough.filter(ImageFilter.MaxFilter(3))).filter(ImageFilter.GaussianBlur(1))
    piece.putalpha(m)
    d = ImageDraw.Draw(piece)
    inset = pad + max(3, px_per_unit // 3)
    dash = max(3, px_per_unit // 3)
    st = (205, 180, 140, 200)
    for x in range(inset, W - inset, dash * 2):
        d.line((x, inset, x + dash, inset), fill=st, width=max(1, px_per_unit // 8))
        d.line((x, H - inset, x + dash, H - inset), fill=st, width=max(1, px_per_unit // 8))
    for y in range(inset, H - inset, dash * 2):
        d.line((inset, y, inset, y + dash), fill=st, width=max(1, px_per_unit // 8))
        d.line((W - inset, y, W - inset, y + dash), fill=st, width=max(1, px_per_unit // 8))
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shadow.putalpha(m.filter(ImageFilter.GaussianBlur(px_per_unit // 3)).point(lambda v: int(v * 0.45)))
    shadow.alpha_composite(piece)
    return shadow


# ---------------------------------------------------------------- the textures

def leather_texture(art, size=1024, seed=4417):
    """Plain worn leather: the grain of the militia outfit's own brown leather (its collar piece),
    its fine detail only, laid in overlapping pieces at random places and turns (no pattern), on a
    flat leather brown, a little uneven and scuffed. Returns (colour, grain)."""
    src = tex(art, "armor\\minutemanunderarmor\\minutemenunderarmor_d").convert("L")
    w, h = src.size
    patch = src.crop((int(w * 0.34), int(h * 0.10), int(w * 0.34) + 260, int(h * 0.10) + 260))
    detail = ImageChops.subtract(patch, patch.filter(ImageFilter.GaussianBlur(6)), 1.0, 128)
    acc = Image.new("L", (size, size), 128)
    feather = Image.new("L", (260, 260), 0)
    ImageDraw.Draw(feather).rectangle((40, 40, 220, 220), fill=255)
    feather = feather.filter(ImageFilter.GaussianBlur(25))
    rng = random.Random(seed)
    for _ in range(int(90 * (size / 1024) ** 2)):
        piece = detail.rotate(rng.choice((0, 90, 180, 270)))
        if rng.random() < 0.5:
            piece = piece.transpose(Image.FLIP_LEFT_RIGHT)
        acc.paste(piece, (rng.randint(-130, size - 130), rng.randint(-130, size - 130)), feather)
    grain = acc.point(lambda v: max(0, min(255, int(128 + (v - 128) * 1.4))))
    col = Image.new("RGB", (size, size), LEATHER)
    col = modulate(col, grain, 0.35)
    col = modulate(col, noise((size, size), 16, seed + 1), 0.12)      # uneven tanning
    col = dust(col, (size, size), seed + 2, (122, 96, 70), 0.22, None, (40, 160))  # scuffed, dusty
    return col, grain


def main():
    art, assets = sys.argv[1], sys.argv[2]
    leather, grain = leather_texture(art)

    # ---- the shirt (dusty tan canvas, two chest pockets) and the jeans (denim, knee patches)
    d = tex(art, "clothes\\wastelandcommon\\wastelandcommon_d")
    size = d.size
    px_unit = int(size[0] * 0.0098)  # about the cloth's own: 0.0098 UV a unit (seen on the front)
    shirt = uv_mask(size, [os.path.join(art, "uv_shirt_m.json"), os.path.join(art, "uv_shirt_f.json")])
    trousers = uv_mask(size, [os.path.join(art, "uv_trousers_m.json"), os.path.join(art, "uv_trousers_f.json")])
    marks = [merged_marks(load_marks(art, "marks"))]
    work = colorize(d, DUSTY_TAN, shirt, contrast=0.7, fade=0.15)
    work = modulate(work, canvas(size), 0.07, shirt)
    work = dust(work, size, 11, (150, 128, 96), 0.45, shirt)
    work = colorize(work, DENIM, trousers, contrast=0.85, fade=0.12)
    work = modulate(work, twill(size), 0.16, trousers)
    work = dust(work, size, 21, (112, 100, 84), 0.42, trousers)          # dust on the legs
    work = modulate(work, noise(size, 48, 22), 0.12, trousers)           # faded and worn patches
    boots = uv_mask(size, [os.path.join(art, "uv_boots_m.json"), os.path.join(art, "uv_boots_f.json")])
    work = colorize(work, BOOT_LEATHER, boots, contrast=0.95, fade=0.05)
    painted = []
    for mk in marks:
        for p in mk.get("pockets", []):
            if any(abs(p["c"][0] - q["c"][0]) < 0.004 and abs(p["c"][1] - q["c"][1]) < 0.004 for q in painted):
                continue
            painted.append(p)
            work = paint(work, place(pocket_layer(px_unit, p["w"], p["h"], DUSTY_TAN, (120, 100, 70)), p, size))
        for k, p in enumerate(mk.get("knees", [])):
            if any(abs(p["c"][0] - q["c"][0]) < 0.004 and abs(p["c"][1] - q["c"][1]) < 0.004 for q in painted):
                continue
            painted.append(p)
            work = paint(work, place(knee_layer(leather, px_unit * 2, p["w"], p["h"], 70 + k), p, size))
    save(work, art, assets, "MinutemanWork_d")
    save(tex(art, "clothes\\wastelandcommon\\wastelandcommon_n"), art, assets, "MinutemanWork_n")
    save(tex(art, "clothes\\wastelandcommon\\wastelandcommon_s"), art, assets, "MinutemanWork_s")
    material(art, assets, "clothes\\wastelandcommon\\wastelandcommon.bgsm", "MinutemanWork",
             "clothes/wastelandcommon/wastelandcommon")

    # ---- the vest: the shirt's layout in a darker denim, its pockets, buttons and the emblem
    vest_blue = tuple(int(c * 0.9) for c in COLONIAL_BLUE)
    vest = colorize(d, vest_blue, shirt, contrast=0.85, fade=0.08)
    vest = modulate(vest, twill(size, 5.0, 7), 0.18, shirt)
    vest = dust(vest, size, 31, (112, 100, 84), 0.45, shirt)
    vest = modulate(vest, noise(size, 24, 32), 0.15, shirt)
    painted = []
    for mk in marks:
        for p in mk.get("pockets", []):
            if any(abs(p["c"][0] - q["c"][0]) < 0.004 and abs(p["c"][1] - q["c"][1]) < 0.004 for q in painted):
                continue
            painted.append(p)
            vest = paint(vest, place(pocket_layer(px_unit, p["w"], p["h"], vest_blue, (170, 150, 110), BRASS), p, size))
        e = mk.get("emblem")
        if e and not any(abs(e["c"][0] - q["c"][0]) < 0.004 and abs(e["c"][1] - q["c"][1]) < 0.004 for q in painted):
            painted.append(e)
            vest = paint(vest, place(emblem_layer(art, EMBLEM_CREAM, px_unit * 6, 41), e, size))
        for b in mk.get("buttons", []):
            if any(abs(b["c"][0] - q["c"][0]) < 0.003 and abs(b["c"][1] - q["c"][1]) < 0.003 for q in painted):
                continue
            painted.append(b)
            r = px_unit * 2
            btn = Image.new("RGBA", (r * 2, r * 2), (0, 0, 0, 0))
            bd = ImageDraw.Draw(btn)
            bd.ellipse((2, 2, r * 2 - 3, r * 2 - 3), fill=BRASS + (255,), outline=(52, 40, 22, 255), width=max(1, r // 5))
            bd.ellipse((r - r // 3, r - r // 3, r + r // 3, r + r // 3), outline=(80, 62, 34, 255), width=1)
            vest = paint(vest, place(btn, b, size))
    save(vest, art, assets, "Vest_d")
    save(tex(art, "clothes\\wastelandcommon\\wastelandcommon_n"), art, assets, "Vest_n")
    save(tex(art, "clothes\\wastelandcommon\\wastelandcommon_s"), art, assets, "Vest_s")
    material(art, assets, "clothes\\wastelandcommon\\wastelandcommon.bgsm", "Vest",
             "clothes/wastelandcommon/wastelandcommon")

    # ---- leather (belt, pouches, straps) and the apron (the same, the emblem on its bib)
    hgt = grain.filter(ImageFilter.GaussianBlur(1.2))
    leather_n = normal_from_height(hgt)
    leather_s = Image.new("RGB", leather.size, (34, 46, 0))  # low shine, as worn leather
    save(leather, art, assets, "Leather_d")
    save(leather_n, art, assets, "Leather_n")
    save(leather_s, art, assets, "Leather_s")
    material(art, assets, "armor\\minutemanunderarmor\\minutemanunderarmor.bgsm", "Leather",
             "armor/minutemanunderarmor/minutemenunderarmor")
    apron = leather.copy()
    aprons = load_marks(art, "apron")
    if aprons:
        a = aprons[0]
        S = apron.size[0]
        span = a["bib"] - a["hem"]
        # the emblem: 7 units across, its middle 6.5 below the bib's top, in the middle (u 0.5)
        e_units = 7.0
        ew, eh = int(S * e_units / a["across"]), int(S * e_units / span)
        em = emblem_layer(art, (178, 150, 108), max(ew, eh), 51, 0.8).resize((ew, eh), Image.LANCZOS)
        em = em.transpose(Image.FLIP_LEFT_RIGHT)  # u grows with +X, the viewer's left: seen mirrored
        cy = int((1.0 - (a["bib"] - 6.5 - a["hem"]) / span) * S)
        apron.paste(em, (S // 2 - ew // 2, cy - eh // 2), em)
        # a stitched pocket on the skirt at the man's left (-X: u (x + 20) / 40), below the belt
        pw, ph = int(S * 9.0 / a["across"]), int(S * 8.0 / span)
        pcx = int(S * (-6.5 + a["across"] / 2) / a["across"])
        py0 = int((1.0 - (a.get("belt", a["waist"]) - 5.5 - a["hem"]) / span) * S)  # its top a little under the belt
        pocket = pocket_layer(max(6, pw // 9), 9.0, 8.0, LEATHER, (170, 140, 100)).resize((pw, ph), Image.LANCZOS)
        apron.paste(pocket, (pcx - pw // 2, py0), pocket)
    save(apron, art, assets, "Apron_d")
    save(leather_n, art, assets, "Apron_n")
    save(leather_s, art, assets, "Apron_s")
    material(art, assets, "armor\\minutemanunderarmor\\minutemanunderarmor.bgsm", "Apron",
             "armor/minutemanunderarmor/minutemenunderarmor")

    # ---- the belt: a strip once round the waist (u 0 at the man's right side, the buckle at u 0.25,
    # his left at 0.5), the leather darker, its edges burnished dark, a stitch line along each
    # edge, holes beside the buckle on his left
    belts = load_marks(art, "belt")
    BW, BH = 2048, 96
    strip = Image.new("RGB", (BW, BH))
    dark = leather.point(lambda v: int(v * 0.78))
    for x in range(0, BW, dark.width):
        strip.paste(dark.crop((0, 0, dark.width, BH)), (x, 0))
    edge = Image.new("L", (1, BH))
    for y in range(BH):
        t = min(y, BH - 1 - y) / 10.0
        edge.putpixel((0, y), int(255 * max(0.0, 1.0 - t) * 0.6))
    strip = Image.composite(Image.new("RGB", (BW, BH), (34, 22, 14)), strip, edge.resize((BW, BH)))
    sd = ImageDraw.Draw(strip)
    for y in (13, BH - 14):
        for x in range(0, BW, 14):
            sd.line((x, y, x + 8, y), fill=(150, 118, 82), width=2)
    if belts:
        around = belts[0]["around"]
        for n_ in range(5):
            u = 0.25 + (3.0 + n_ * 1.5) / around
            hx, hy, r = int(u * BW), BH // 2, 5
            sd.ellipse((hx - r, hy - r, hx + r, hy + r), fill=(18, 12, 8), outline=(60, 40, 26))
    save(strip, art, assets, "Belt_d")
    save(normal_from_height(strip.convert("L").filter(ImageFilter.GaussianBlur(1.0)), 6), art, assets, "Belt_n")
    save(Image.new("RGB", (BW, BH), (40, 52, 0)), art, assets, "Belt_s")
    material(art, assets, "armor\\minutemanunderarmor\\minutemanunderarmor.bgsm", "Belt",
             "armor/minutemanunderarmor/minutemenunderarmor")

    # ---- the pouches: the front of each piece (pouch, flap) is the left half of the texture, a
    # leather panel with a stitch line round it and its edge darkened; the rest the plain right half
    pouch = leather.copy()
    P = pouch.size[0]
    pd = ImageDraw.Draw(pouch)
    x0, x1, y0, y1 = int(P * 0.02), int(P * 0.48), int(P * 0.02), int(P * 0.98)
    rim = Image.new("L", pouch.size, 0)
    ImageDraw.Draw(rim).rectangle((x0, y0, x1, y1), outline=170, width=int(P * 0.03))
    pouch = Image.composite(Image.new("RGB", pouch.size, (30, 20, 13)), pouch, rim.filter(ImageFilter.GaussianBlur(10)))
    pd = ImageDraw.Draw(pouch)
    ins = int(P * 0.055)
    dash = 22
    for x in range(x0 + ins, x1 - ins, dash * 2):
        for y in (y0 + ins, y1 - ins):
            pd.line((x, y, min(x1 - ins, x + dash), y), fill=(176, 140, 96), width=5)
    for y in range(y0 + ins, y1 - ins, dash * 2):
        for x in (x0 + ins, x1 - ins):
            pd.line((x, y, x, min(y1 - ins, y + dash)), fill=(176, 140, 96), width=5)
    save(pouch, art, assets, "Pouch_d")
    save(leather_n, art, assets, "Pouch_n")
    save(leather_s, art, assets, "Pouch_s")
    material(art, assets, "armor\\minutemanunderarmor\\minutemanunderarmor.bgsm", "Pouch",
             "armor/minutemanunderarmor/minutemenunderarmor")

    # ---- metal: worn steel for the buckle
    ms = 512
    metal = Image.new("RGB", (ms, ms), STEEL)
    brushed = noise((ms, ms // 16), 64, 61).resize((ms, ms), Image.BICUBIC)
    metal = modulate(metal, brushed, 0.18)
    metal = modulate(metal, noise((ms, ms), 10, 62), 0.25)
    metal = dust(metal, (ms, ms), 63, (96, 80, 60), 0.5, None)
    save(metal, art, assets, "Metal_d")
    save(normal_from_height(brushed.filter(ImageFilter.GaussianBlur(1)), 4), art, assets, "Metal_n")
    save(Image.new("RGB", (ms, ms), (150, 170, 0)), art, assets, "Metal_s")
    material(art, assets, "armor\\leather\\torsometalpieces.bgsm", "Metal", "armor/leather/torso")

    # ---- the bandana: colonial blue
    b = tex(art, "armor\\doggear\\bandanared_d")
    save(colorize(b, COLONIAL_BLUE, None, contrast=0.85, fade=0.1), art, assets, "Bandana_d")
    save(tex(art, "armor\\doggear\\bandanared_n"), art, assets, "Bandana_n")
    save(tex(art, "armor\\doggear\\bandanared_s"), art, assets, "Bandana_s")
    material(art, assets, "armor\\doggear\\bandanared.bgsm", "Bandana", "armor/doggear/bandanared")

    # ---- the armband: dark blue cloth round the arm (u), the emblem at u 0.5 (its outer side)
    bands = load_marks(art, "armband")
    aw, ah = 1024, 128
    cloth = colorize(b, (30, 48, 78), None, contrast=0.8, fade=0.05)
    cloth = cloth.resize((ah, ah)).crop((0, 0, ah, ah))
    band = Image.new("RGB", (aw, ah))
    for x in range(0, aw, ah):
        band.paste(cloth, (x, 0))
    band = modulate(band, twill((aw, ah), 4.0, 81), 0.1)
    if bands:
        around, height = bands[0]["around"], bands[0]["height"]
        e_units = height * 0.78
        ew, eh = max(8, int(aw * e_units / around)), int(ah * e_units / height)
        em = emblem_layer(art, EMBLEM_CREAM, max(ew, eh), 91).resize((ew, eh), Image.LANCZOS)
        # turned round: the band's v runs from the shoulder (0) to the elbow and its u to the front,
        # so drawn upright it showed upside down and mirrored on the arm (2026-12-11)
        em = em.rotate(180)
        band.paste(em, (aw // 2 - ew // 2, ah // 2 - eh // 2), em)
    save(band, art, assets, "Armband_d")
    save(Image.new("RGB", (aw, ah), (128, 128, 255)), art, assets, "Armband_n")
    save(Image.new("RGB", (aw, ah), (20, 30, 0)), art, assets, "Armband_s")
    material(art, assets, "armor\\doggear\\bandanared.bgsm", "Armband", "armor/doggear/bandanared")
    print("crew textures and materials written")


if __name__ == "__main__":
    main()
