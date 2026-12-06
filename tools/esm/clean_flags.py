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


def whole_cloth(blob):
    """The cloth with no alpha test: the torn flag meshes cut their holes and frayed edges with the
    alpha of their vertices, which no texture can fill (2026-12-06: the clean flag still showed
    rows of small three-cornered holes). A clean flag is a whole cloth: nothing of it is cut away.
    BGSM v2: byte 42 is AlphaTest (41 its reference)."""
    data = bytearray(blob)
    if data[:4] != b"BGSM" or len(data) < 43:
        raise ValueError("not a BGSM material")
    data[42] = 0
    return bytes(data)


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


def fit_ellipse(px, py, target, cx, cy_range, ax_range, ay_range):
    """(score, ax, ay, cy) of the ellipse round (cx, cy) whose inside agrees best with target;
    coarse grid, then a finer one round the best."""
    import numpy as np

    def search(cys, axs, ays):
        best = (-1.0, 1.0, 1.0, 0.0)
        for cy in cys:
            dy2 = (py - cy) ** 2
            dx2 = (px - cx) ** 2
            for ax in axs:
                qx = dx2 / (ax * ax)
                for ay in ays:
                    inn = qx + dy2 / (ay * ay) < 1.0
                    score = float(np.count_nonzero(inn == target)) / len(px)
                    if score > best[0]:
                        best = (score, ax, ay, cy)
        return best

    (c0, c1), (a0, a1), (b0, b1) = cy_range, ax_range, ay_range
    s, ax, ay, cy = search(np.linspace(c0, c1, 9), np.linspace(a0, a1, 24), np.linspace(b0, b1, 24))
    dc, da, db = (c1 - c0) / 8, (a1 - a0) / 23, (b1 - b0) / 23
    return search(np.linspace(cy - dc, cy + dc, 7), np.linspace(max(a0, ax - da), ax + da, 9),
                  np.linspace(max(b0, ay - db), ay + db, 9))


def cloth_shade(img, mask, amount):
    """The game's cloth (weave, the soft fold streaks) as a gentle light/dark factor, with its
    specks and stains taken out: 1 +- amount."""
    import numpy as np

    lum = np.array(img.convert("L").filter(ImageFilter.MedianFilter(7)).filter(ImageFilter.GaussianBlur(1.5)),
                   dtype=np.float32)
    if not np.any(mask):
        return np.ones_like(lum)
    lo, hi = np.percentile(lum[mask], 10), np.percentile(lum[mask], 90)
    z = np.clip((lum - (lo + hi) * 0.5) / max(1.0, (hi - lo) * 0.5), -1.0, 1.0)
    return 1.0 + amount * z


def draw_bands(shape, bands, colours, shade, ss=4, base=None):
    """Paints bands (a function giving each sample its band index from x, y arrays; -1 =
    outside, the base image's own pixel) with ss x ss samples a pixel, so the band edges are
    smooth, then the cloth shading. Returns (rgb, how much of each pixel is band 0..1)."""
    import numpy as np

    h, w = shape
    acc = np.zeros((h, w, 3), dtype=np.float32)
    cover = np.zeros((h, w), dtype=np.float32)
    pal = np.array(list(colours) + [(0, 0, 0)], dtype=np.float32)  # -1 -> the last (black, weight 0)
    ys, xs = np.mgrid[0:h, 0:w].astype(np.float32)
    for i in range(ss):
        for j in range(ss):
            idx = bands(xs + (j + 0.5) / ss - 0.5, ys + (i + 0.5) / ss - 0.5)
            acc += pal[idx]
            cover += idx >= 0
    acc /= ss * ss
    cover /= ss * ss
    acc *= shade[..., None]
    if base is not None:
        acc += (1.0 - cover)[..., None] * base[..., :3].astype(np.float32)
    return np.clip(acc + 0.5, 0, 255).astype(np.uint8), cover


def clean_half_circle(img, pal):
    """The drape is three bands drawn as half ellipses round its top middle: blue inside, then
    white, then red out to the cut-out's edge. The bands are read from the cloth's blueness
    (the game's faded blue, white and red still differ there, while the grime is grey): three
    levels, then each band edge is the ellipse that agrees best (centre height free, as the
    drape's top dips in the middle). Drawn with smooth edges and the cloth's own soft shading
    (specks and stains taken out); holes in the cut-out closed."""
    import numpy as np

    w, h = img.size
    a = img.getchannel("A").point(lambda v: 255 if v > 24 else 0)
    a = a.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.MinFilter(9))
    inside = np.array(a) > 0
    rgb = np.array(img.convert("RGB").filter(ImageFilter.GaussianBlur(3)), dtype=np.float32)
    blu = rgb[..., 2] - (rgb[..., 0] + rgb[..., 1]) * 0.5
    redd = rgb[..., 0] - (rgb[..., 1] + rgb[..., 2]) * 0.5

    def two_means(v, lo_pct, hi_pct):
        cents = np.percentile(v, [lo_pct, hi_pct]).astype(np.float64)
        for _ in range(30):
            cut = cents.mean()
            lo, hi = v[v < cut], v[v >= cut]
            if len(lo) == 0 or len(hi) == 0:
                break
            cents = np.array([lo.mean(), hi.mean()])
        return cents.mean()

    # red against the rest by redness, then, among the rest, blue against white by blueness
    # (the blue is a small cap: started from the bluest few)
    cls = np.full((h, w), -1, dtype=np.int32)
    red_cut = two_means(redd[inside], 20, 80)
    is_red = inside & (redd >= red_cut)
    rest = inside & ~is_red
    # In the upper drape the blue has faded most at its lower part (grey there, no blue left),
    # but the whole half circle is still darker than the white round it: there blue = bluish
    # or dark among the rest. The lower drape's blue kept its tint (its grime is dark too).
    blue_cut = two_means(blu[rest], 50, 98)
    lum = rgb[..., 0] * 0.3 + rgb[..., 1] * 0.59 + rgb[..., 2] * 0.11
    upper = np.zeros_like(inside)
    upper[: h // 2] = True
    dark_cut = two_means(lum[rest & upper], 2, 50)
    blue = (blu >= blue_cut) | (upper & (lum < dark_cut))
    cls[is_red] = 0
    cls[rest] = np.where(blue[rest], 2, 1)  # 0 red, 1 white, 2 blue
    halves = []
    for y0, y1 in ((0, h // 2), (h // 2, h)):
        ins = inside[y0:y1]
        py, px = np.nonzero(ins)
        if len(py) == 0:
            continue
        cx = (px.min() + px.max()) * 0.5
        col = np.nonzero(ins[:, int(round(cx))])[0]
        top = float(col.min()) if len(col) else 0.0
        hh = float(y1 - y0)
        c = cls[y0:y1][py, px]
        sel = np.arange(0, len(py), 9)
        fx, fy, fc = px[sel].astype(np.float32), py[sel].astype(np.float32), c[sel]
        s1, ax1, ay1, cy1 = fit_ellipse(fx, fy, fc >= 1, cx, (top - 0.35 * hh, top + 0.05 * hh),
                                        (w * 0.1, w * 0.48), (hh * 0.2, hh * 1.0))
        inner = ((fx - cx) / ax1) ** 2 + ((fy - cy1) / ay1) ** 2 < 1.0
        s2, ax2, ay2, cy2 = fit_ellipse(fx[inner], fy[inner], fc[inner] == 2, cx, (top - 0.35 * hh, top + 0.05 * hh),
                                        (w * 0.04, ax1 * 0.85), (hh * 0.05, ay1 * 0.85))
        print("  half-circle bands: white %.0fx%.0f at %.0f (%.0f%%), blue %.0fx%.0f at %.0f (%.0f%%)"
              % (ax1, ay1, cy1 - top, 100 * s1, ax2, ay2, cy2 - top, 100 * s2))
        halves.append((y0, y1, cx, ax1, ay1, cy1 + y0, ax2, ay2, cy2 + y0))

    def bands(x, y):
        idx = np.zeros(x.shape, dtype=np.int32)  # 0 red
        for y0, y1, cx, ax1, ay1, cy1, ax2, ay2, cy2 in halves:
            m = (y >= y0) & (y < y1)
            in1 = ((x - cx) / ax1) ** 2 + ((y - cy1) / ay1) ** 2 < 1.0
            in2 = ((x - cx) / ax2) ** 2 + ((y - cy2) / ay2) ** 2 < 1.0
            idx[m & in1] = 1
            idx[m & in2] = 2
        return idx

    red, white, blue = pal
    paint, _ = draw_bands((h, w), bands, [red, white, blue], cloth_shade(img, inside, 0.07))
    out = np.dstack([paint, np.array(a, dtype=np.uint8)])
    return Image.fromarray(out, "RGBA")

def clean_swags(img, pal):
    """The bunting is a half rosette round the middle of its top edge: red in the middle, then
    white, blue, white and red outside, then the cloth behind it. Every band edge is a scaled
    copy of one ellipse; the ellipse's shape and the five band edges are the ones that agree
    best with the game's faded colours, so the fold lines, grime and tears cannot bend or break
    a band. Flat clean colours (the folds are in the normal map); outside the rosette the game's
    own pixels stay."""
    import numpy as np

    w, h = img.size
    cls = np.array(classify(img, dark_is_blue=False))
    cls = np.where(cls >= 128, 2, np.where(cls >= 43, 1, 0))  # 0 white, 1 red, 2 blue
    ys, xs = np.mgrid[0:h, 0:w]
    region = ys < int(h * 0.72)  # the sheet's lower part is another piece
    order = [1, 0, 2, 0, 1, 0]   # red, white, blue, white, red, the cloth behind (pale)
    cx = (w - 1) * 0.5
    sel = region & ((xs + ys) % 3 == 0)
    fx, fy, fc = xs[sel].astype(np.float32), ys[sel].astype(np.float32), cls[sel]
    best = (-1, None)
    for cy in np.linspace(-0.15 * h, 0.05 * h, 9):
        for k in np.linspace(0.45, 1.6, 24):
            r = np.sqrt((fx - cx) ** 2 + ((fy - cy) / k) ** 2).astype(np.int32)
            nb = int(r.max()) + 1
            hist = np.zeros((3, nb), dtype=np.int64)
            for c in range(3):
                hist[c] = np.bincount(r[fc == c], minlength=nb)
            # best split of the radii into the six bands in order (dynamic programming)
            seg = len(order)
            dp = np.full((seg, nb + 1), -1, dtype=np.int64)
            cut = np.zeros((seg, nb + 1), dtype=np.int64)
            cum = np.concatenate([np.zeros((3, 1), dtype=np.int64), np.cumsum(hist, axis=1)], axis=1)
            for j in range(seg):
                c = order[j]
                for e in range(nb + 1):
                    if j == 0:
                        dp[j, e] = cum[c, e]
                        continue
                    # the previous band ends at s <= e
                    gains = dp[j - 1, : e + 1] + (cum[c, e] - cum[c, : e + 1])
                    s = int(np.argmax(gains))
                    dp[j, e] = gains[s]
                    cut[j, e] = s
            score = int(dp[seg - 1, nb])
            if score > best[0]:
                edges = [nb]
                e = nb
                for j in range(seg - 1, 0, -1):
                    e = int(cut[j, e])
                    edges.append(e)
                best = (score, (cy, k, sorted(edges[1:])))
    cy, k, edges = best[1]
    print("  bunting bands: centre y %.0f, shape %.2f, edges %s (agree %.0f%%)"
          % (cy, k, edges, 100.0 * best[0] / len(fc)))
    r = np.sqrt((xs - cx) ** 2 + ((ys - cy) / k) ** 2)
    src = np.array(img)
    # the tears ate into the outer red band (holes, alpha ~0): the band's whole edge is where the
    # red and the holes reached before the tearing, a smooth ellipse like the others
    near = region & (r >= edges[3]) & (r < edges[4] + w * 0.12) & ((cls == 1) | (src[..., 3] < 60))
    whole = float(np.percentile(r[near], 98)) if np.any(near) else float(edges[4])
    whole = max(whole, float(edges[4]))
    print("  bunting outer edge: fitted %d, whole %.0f" % (edges[4], whole))
    cuts = np.array(list(edges[:4]) + [whole], dtype=np.float64)
    y_end = int(h * 0.72)

    def bands(x, y):
        rr = np.sqrt((x - cx) ** 2 + ((y - cy) / k) ** 2)
        idx = np.searchsorted(cuts, rr, side="right").astype(np.int32)  # 0..4 bands, 5 outside
        idx[(idx >= 5) | (y >= y_end)] = -1
        return idx

    red, white, blue = pal
    rosette = region & (r < whole)
    paint, cover = draw_bands((h, w), bands, [red, white, blue, white, red],
                              cloth_shade(img, rosette, 0.06), base=src)
    out = src.copy()
    out[..., 0:3] = paint
    out[..., 3] = np.where(cover > 0.0, 255, src[..., 3])
    return Image.fromarray(out, "RGBA")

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
            f.write(whole_cloth(patch_bgsm_textures(mats[src], CLOTH_TEXTURES)))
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
