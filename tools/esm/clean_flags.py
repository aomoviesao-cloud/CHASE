"""Clean American flag dressing for held places: textures and materials built from the game's own.

The game has a clean U.S. flag cloth (PrewarFlag01.BGSM, the same layout as the torn
ClothFlag01Alpha), but no clean bunting or half-circle drape. This tool makes them from the
game's own textures: every pixel is put back to the clean flag's red, white or blue (taken from
PrewarFlag01_d), the grime and holes are dropped, and torn edges are closed. The normal maps
stay the game's, so the folds are unchanged. A material per texture is written next to it,
copied from the game's own with only the diffuse path changed.

Output (not kept in git, built from the game's archives; `xmake dplc-package` ships it):
  <out>/Textures/DPLC/Flags/HalfCircleFlag01Clean_d.dds
  <out>/Textures/DPLC/Flags/FlagSwags01Clean_d.dds
  <out>/Materials/DPLC/Flags/HalfCircleFlag01Clean.BGSM
  <out>/Materials/DPLC/Flags/FlagSwags01Clean.BGSM
  <out>/Materials/DPLC/Flags/ClothFlag01Clean*.BGSM, FlagUSA01Clean*.BGSM (the torn cloth
      materials with the game's clean flag textures, render settings kept)
  <out>/preview/*.png (before / after)

The DPLC material swap (one MSWP record in DPLC.esp, its remap list set by the scripts at
load) points the torn materials at these.

usage: clean_flags.py <Fallout 4 Data folder> <out folder>
"""
import io
import os
import struct
import sys
import zlib

from PIL import Image, ImageFilter

TEXTURE_ARCHIVES = ["Fallout4 - Textures%d.ba2" % i for i in range(1, 10)]
MATERIALS = "Fallout4 - Materials.ba2"

# (vanilla diffuse, vanilla material, our name)
JOBS = [
    ("textures\\setdressing\\halfcircleflag01_d.dds", "materials\\setdressing\\halfcircleflag01.bgsm", "HalfCircleFlag01Clean"),
    ("textures\\setdressing\\signage\\flagswags01_d.dds", "materials\\setdressing\\signage\\flagswags01.bgsm", "FlagSwags01Clean"),
]
PREWAR = "textures\\setdressing\\prewarflag01_d.dds"

# The torn flag cloth materials get clean twins that keep their own render settings
# (two-sided, alpha test, backlight): PrewarFlag01.BGSM itself is one-sided, so a waving
# flag's back would vanish with it. Same layout, so only the textures change.
CLOTH_TWINS = [
    ("materials\\setdressing\\clothflag01alpha.bgsm", "ClothFlag01Clean"),
    ("materials\\setdressing\\clothflag01alphaonesided.bgsm", "ClothFlag01CleanOneSided"),
    ("materials\\setdressing\\minutemen\\flagminutemen01.bgsm", "FlagUSA01Clean"),
    ("materials\\setdressing\\minutemen\\flagminutemen01onesided.bgsm", "FlagUSA01CleanOneSided"),
    ("materials\\setdressing\\minutemen\\flagminutemen01backlit.bgsm", "FlagUSA01CleanBacklit"),
]
CLOTH_TEXTURES = {
    "setdressing/flag01_d.dds": "SetDressing/PrewarFlag01_d.dds",
    "setdressing/flag01_s.dds": "SetDressing/PrewarFlag01_s.dds",
    "setdressing/minutemen/flagminutemen01_d.dds": "SetDressing/PrewarFlag01_d.dds",
    "setdressing/minutemen/flagminutemen01_s.dds": "SetDressing/PrewarFlag01_s.dds",
    "setdressing/minutemen/flagminutemen01_n.dds": "SetDressing/Flag01_n.dds",
}


# ---------------------------------------------------------------- archives

def read_dx10(ba2, wanted):
    """{lower name: DDS bytes} for the wanted names found in a DX10 texture archive."""
    out = {}
    with open(ba2, "rb") as f:
        magic, _, kind, count, names_at = struct.unpack("<4sI4sIQ", f.read(24))
        if magic != b"BTDX" or kind != b"DX10":
            return out
        recs = []
        for _ in range(count):
            _, _, _, _, nchunks, _, h, w, mips, fmt, cube, _ = struct.unpack("<I4sIBBHHHBBBB", f.read(24))
            chunks = [struct.unpack("<QIIHHI", f.read(24)) for _ in range(nchunks)]
            recs.append((h, w, mips, fmt, cube, chunks))
        f.seek(names_at)
        names = []
        for _ in range(count):
            n = struct.unpack("<H", f.read(2))[0]
            names.append(f.read(n).decode("latin1").lower())
        for name, (h, w, mips, fmt, cube, chunks) in zip(names, recs):
            if name not in wanted:
                continue
            body = b""
            for off, packed, size, _, _, _ in chunks:
                f.seek(off)
                blob = f.read(packed or size)
                body += zlib.decompress(blob) if packed else blob
            flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000
            head = struct.pack("<4sIIIIIII44x", b"DDS ", 124, flags, h, w, 0, 0, mips)
            head += struct.pack("<II4s20x", 32, 0x4, b"DX10")
            head += struct.pack("<IIIII", 0x1000, 0, 0, 0, 0)
            head += struct.pack("<IIIII", fmt, 3, 0, 1, 0)
            out[name] = head + body
    return out


def read_gnrl(ba2, wanted):
    out = {}
    with open(ba2, "rb") as f:
        magic, _, kind, count, names_at = struct.unpack("<4sI4sIQ", f.read(24))
        entries = [struct.unpack("<I4sIIQIII", f.read(36)) for _ in range(count)]
        f.seek(names_at)
        names = []
        for _ in range(count):
            n = struct.unpack("<H", f.read(2))[0]
            names.append(f.read(n).decode("latin1").lower())
        for name, e in zip(names, entries):
            if name in wanted:
                _, _, _, _, off, packed, size, _ = e
                f.seek(off)
                blob = f.read(packed or size)
                out[name] = zlib.decompress(blob) if packed else blob
    return out


def load_rgba(dds_bytes):
    im = Image.open(io.BytesIO(dds_bytes))
    im.load()
    return im.convert("RGBA")


# ---------------------------------------------------------------- DDS out (BC3 + mips)

def write_dds_bc3(img, path):
    """BC3 (DXT5) with the full mip chain; Pillow encodes one level at a time."""
    levels = []
    cur = img
    while True:
        buf = io.BytesIO()
        cur.save(buf, format="DDS", pixel_format="DXT5")
        levels.append(buf.getvalue()[128:])
        if cur.width <= 4 or cur.height <= 4:
            break
        cur = cur.resize((max(4, cur.width // 2), max(4, cur.height // 2)), Image.LANCZOS)
    w, h = img.size
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000
    head = struct.pack("<4sIIIIIII44x", b"DDS ", 124, flags, h, w, len(levels[0]), 0, len(levels))
    head += struct.pack("<II4s20x", 32, 0x4, b"DXT5")
    head += struct.pack("<IIIII", 0x1000 | 0x400008, 0, 0, 0, 0)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(head + b"".join(levels))


# ---------------------------------------------------------------- material out

def patch_bgsm_textures(blob, mapping):
    """The game's material with the texture paths in `mapping` (lower case, '/') replaced."""
    data = bytes(blob)
    out = bytearray()
    i = 0
    changed = 0
    while i < len(data):
        if i + 4 < len(data):
            n = struct.unpack_from("<I", data, i)[0]
            if 4 < n < 260 and i + 4 + n <= len(data) and data[i + 4 + n - 1] == 0:
                s = data[i + 4 : i + 4 + n - 1]
                if s.lower().endswith(b".dds") and all(32 <= c < 127 for c in s):
                    key = s.decode("ascii").lower().replace("\\", "/")
                    new = mapping.get(key)
                    enc = (new.encode("ascii") if new else s) + b"\0"
                    changed += 1 if new else 0
                    out += struct.pack("<I", len(enc)) + enc
                    i += 4 + n
                    continue
        out.append(data[i])
        i += 1
    if not changed:
        raise ValueError("no texture of the mapping in material")
    return bytes(out)


def patch_bgsm_diffuse(blob, new_path):
    """The game's material with only its first texture (the diffuse) changed."""
    data = bytearray(blob)
    # the diffuse is the first length-prefixed path that ends in .dds
    i = 0
    while i + 4 < len(data):
        n = struct.unpack_from("<I", data, i)[0]
        if 4 < n < 260 and i + 4 + n <= len(data) and data[i + 4 + n - 1] == 0:
            s = bytes(data[i + 4 : i + 4 + n - 1])
            if s.lower().endswith(b".dds") and all(32 <= c < 127 for c in s):
                enc = new_path.encode("ascii") + b"\0"
                return bytes(data[:i]) + struct.pack("<I", len(enc)) + enc + bytes(data[i + 4 + n :])
        i += 1
    raise ValueError("no diffuse path in material")


# ---------------------------------------------------------------- cleaning

def palette_from_prewar(img):
    """Median red, white and blue of the game's clean flag."""
    px = img.convert("RGB").getdata()
    reds, whites, blues = [], [], []
    for r, g, b in px:
        if r > 120 and r > g + 60 and r > b + 50:
            reds.append((r, g, b))
        elif b > 70 and b > r + 30:
            blues.append((r, g, b))
        elif r > 170 and g > 170 and b > 170:
            whites.append((r, g, b))

    def med(lst):
        if not lst:
            return (255, 255, 255)
        return tuple(sorted(c[k] for c in lst)[len(lst) // 2] for k in range(3))

    return med(reds), med(whites), med(blues)


def classify(img, dark_is_blue):
    """0 white, 85 red, 170 blue per pixel. Each colour's map is blurred and the strongest
    wins, so grime specks and the painted fold lines do not break a band.
    dark_is_blue: the half-circle drape's blue has faded to dark grey (no blue hue left),
    so there the dark cloth is the blue band."""
    w, h = img.size
    rgb = img.convert("RGB")
    maps = [Image.new("L", (w, h)) for _ in range(3)]
    src = rgb.load()
    dst = [m.load() for m in maps]
    for y in range(h):
        for x in range(w):
            r, g, b = src[x, y]
            redness = r - (g + b) * 0.5
            lum = r * 0.3 + g * 0.59 + b * 0.11
            if redness > 15:
                k = 1
            elif (dark_is_blue and lum < 100) or (not dark_is_blue and b - r > 12):
                k = 2
            else:
                k = 0
            dst[k][x, y] = 255
    radius = max(3, w // 80)
    maps = [m.filter(ImageFilter.GaussianBlur(radius)) for m in maps]
    mp = [m.load() for m in maps]
    lab = Image.new("L", (w, h))
    lp = lab.load()
    for y in range(h):
        for x in range(w):
            v = (mp[0][x, y], mp[1][x, y], mp[2][x, y])
            lp[x, y] = (0, 85, 170)[v.index(max(v))]
    return lab


def recolour(img, lab, pal, keep_shading):
    red, white, blue = pal
    w, h = img.size
    out = Image.new("RGBA", (w, h))
    s = img.load()
    l = lab.load()
    o = out.load()
    for y in range(h):
        for x in range(w):
            r, g, b, a = s[x, y]
            v = l[x, y]
            base = blue if v >= 128 else red if v >= 43 else white
            if keep_shading:
                lum = (r * 0.3 + g * 0.59 + b * 0.11) / 255.0
                k = min(1.05, 0.82 + 0.25 * lum)
                base = tuple(min(255, int(c * k)) for c in base)
            o[x, y] = (base[0], base[1], base[2], a)
    return out


def clean_half_circle(img, pal):
    """The drape is three bands drawn as half ellipses round the middle of its top edge:
    blue inside, then white, then red out to the cut-out's edge. Both ellipses are fitted to
    the game's faded colours (left-right symmetric, centred on the drape), so the grime
    cannot bend a band. Holes in the cut-out are closed first."""
    import numpy as np

    w, h = img.size
    a = img.getchannel("A").point(lambda v: 255 if v > 24 else 0)
    a = a.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.MinFilter(9))
    inside = np.array(a) > 0
    lab = np.array(classify(img, dark_is_blue=True))
    cls = np.where(lab >= 128, 2, np.where(lab >= 43, 1, 0))  # 0 white, 1 red, 2 blue
    out_lab = np.full((h, w), 85, dtype=np.uint8)

    def fit(px, py, target, cx, cy, max_ax=None, max_ay=None):
        best = (-1.0, 1.0, 1.0)
        for ax in np.arange(w * 0.04, max_ax or w * 0.5, w * 0.005):
            for ay in np.arange(h * 0.02, max_ay or h * 0.5, h * 0.004):
                inn = ((px - cx) / ax) ** 2 + ((py - cy) / ay) ** 2 < 1.0
                score = float(np.count_nonzero(inn == target)) / len(px)
                if score > best[0]:
                    best = (score, ax, ay)
        return best

    for y0, y1 in ((0, h // 2), (h // 2, h)):
        ins = inside[y0:y1]
        py, px = np.nonzero(ins)
        if len(py) == 0:
            continue
        cx = (px.min() + px.max()) * 0.5
        col = np.nonzero(ins[:, int(round(cx))])[0]
        cy = float(col.min()) if len(col) else 0.0
        c = cls[y0:y1][py, px]
        sel = np.arange(0, len(py), 7)
        fx, fy, fc = px[sel].astype(np.float32), py[sel].astype(np.float32), c[sel]
        s1, ax1, ay1 = fit(fx, fy, fc != 1, cx, cy)  # white + blue vs red
        # blue vs white, inside the white ellipse only (grime at the top corners is not blue)
        inner = ((fx - cx) / ax1) ** 2 + ((fy - cy) / ay1) ** 2 < 1.0
        s2, ax2, ay2 = fit(fx[inner], fy[inner], fc[inner] == 2, cx, cy, ax1 * 0.8, ay1 * 0.8)
        r1 = ((px - cx) / ax1) ** 2 + ((py - cy) / ay1) ** 2
        r2 = ((px - cx) / ax2) ** 2 + ((py - cy) / ay2) ** 2
        band = np.where(r2 < 1.0, 170, np.where(r1 < 1.0, 0, 85)).astype(np.uint8)
        out_lab[y0:y1][py, px] = band
        print("  half-circle bands: white %.0fx%.0f (%.0f%%), blue %.0fx%.0f (%.0f%%)"
              % (ax1, ay1, 100 * s1, ax2, ay2, 100 * s2))
    out = recolour(img, Image.fromarray(out_lab), pal, keep_shading=False)
    out.putalpha(a)
    return out

def clean_swags(img, pal):
    w, h = img.size
    lab = classify(img, dark_is_blue=False)
    # torn lower edge: per column the lowest red row, then the upper envelope over neighbours
    lp = lab.load()
    lowest = [-1] * w
    for x in range(w):
        for y in range(h - 1, -1, -1):
            if 43 <= lp[x, y] < 128:
                lowest[x] = y
                break
    win = max(4, w // 24)
    edge = []
    for x in range(w):
        ys = [lowest[i] for i in range(max(0, x - win), min(w, x + win + 1)) if lowest[i] >= 0]
        edge.append(max(ys) if ys else -1)
    out = recolour(img, lab, pal, keep_shading=True)
    o = out.load()
    s = img.load()
    red = pal[0]
    for x in range(w):
        # below the drape (another part of the sheet): the game's own pixels
        for y in range(max(0, edge[x] + 1), h):
            o[x, y] = s[x, y]
        if edge[x] < 0:
            continue
        for y in range(0, edge[x] + 1):
            r, g, b, a = o[x, y]
            if lp[x, y] == 0 and y > edge[x] - h // 16 and lowest[x] < edge[x] - 2:
                # a tear in the outer red band: red cloth again
                r, g, b = red
            o[x, y] = (r, g, b, 255)
    return out


def main():
    if len(sys.argv) != 3:
        sys.stderr.write(__doc__)
        sys.exit(2)
    data_dir, out_dir = sys.argv[1:3]
    wanted = {PREWAR} | {j[0] for j in JOBS}
    tex = {}
    for name in TEXTURE_ARCHIVES:
        p = os.path.join(data_dir, name)
        if os.path.isfile(p):
            tex.update(read_dx10(p, wanted - set(tex)))
        if wanted <= set(tex):
            break
    missing = wanted - set(tex)
    if missing:
        raise SystemExit("textures not found: %s" % sorted(missing))
    mats = read_gnrl(os.path.join(data_dir, MATERIALS), {j[1] for j in JOBS} | {c[0] for c in CLOTH_TWINS})
    for src, ours in CLOTH_TWINS:
        mpath = os.path.join(out_dir, "Materials", "DPLC", "Flags", ours + ".BGSM")
        os.makedirs(os.path.dirname(mpath), exist_ok=True)
        with open(mpath, "wb") as f:
            f.write(patch_bgsm_textures(mats[src], CLOTH_TEXTURES))
        print("wrote", mpath)

    pal = palette_from_prewar(load_rgba(tex[PREWAR]))
    print("clean palette (red, white, blue):", pal)
    prev = os.path.join(out_dir, "preview")
    os.makedirs(prev, exist_ok=True)
    for diffuse, material, ours in JOBS:
        src = load_rgba(tex[diffuse])
        clean = clean_half_circle(src, pal) if "halfcircle" in diffuse else clean_swags(src, pal)
        dds = os.path.join(out_dir, "Textures", "DPLC", "Flags", ours + "_d.dds")
        write_dds_bc3(clean, dds)
        bgsm = patch_bgsm_diffuse(mats[material], "DPLC/Flags/%s_d.dds" % ours)
        mpath = os.path.join(out_dir, "Materials", "DPLC", "Flags", ours + ".BGSM")
        os.makedirs(os.path.dirname(mpath), exist_ok=True)
        with open(mpath, "wb") as f:
            f.write(bgsm)
        # before | after, alpha shown over magenta
        side = Image.new("RGB", (src.width * 2, src.height), (0, 0, 0))
        for i, im in enumerate((src, clean)):
            bg = Image.new("RGBA", im.size, (255, 0, 255, 255))
            bg.alpha_composite(im)
            side.paste(bg.convert("RGB"), (i * src.width, 0))
        side.save(os.path.join(prev, ours + ".png"))
        print("wrote", dds, "and", mpath)


if __name__ == "__main__":
    main()
