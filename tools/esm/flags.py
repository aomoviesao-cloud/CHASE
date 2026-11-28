"""Clean U.S. flags at the places we hold: swaps, covers and ceremonial hoists.

Scans Fallout4.esm for:
  1. All CELL XCRI precombined reference FormIDs (never touched).
  2. Every U.S. flag REFR matching sites/zones (pole flags, wall flags, waving flags,
     half-circle drapes, bunting; see US_FLAG_BASES). Not precombined: a swap entry (the
     game's ref is disabled, ours stands in its place). Precombined: cover entries (ours is
     laid over it, nothing of the game's is touched). Refs with their own material swap
     (XMSP, e.g. the Memory Den's drapes) are left alone. "dress": the scripts put DPLC's
     clean material swap on ours (materials from tools/esm/clean_flags.py).
  3. Key pre-war U.S. military/federal sites whose exterior FlagpoleUSA01 is baked
     into XCRI, placing a verified clear ceremonial PrewarFlagpoleUSA01 hoist spot
     from world.bin terrain, obstacles, and roads.

Also verifies .nif vertex bounding boxes inside Fallout4 - Meshes.ba2 for the
clean and tattered flag meshes.

usage:
  flags.py <Fallout4.esm> <Meshes.ba2> <sites.json> <zones.json> <anchors.json> <world.bin> <out.json>
"""
import json
import math
import struct
import sys
import zlib

COMMONWEALTH = 0x0000003C
FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000

CLEAN_USA_FLAG = 0x000F15C4  # PrewarFlagpoleUSA01
CLEAN_USA_OBND = (-23, -17, 0, 24, 26, 217)

# Every American flag the game places, and how a place we hold shows it clean.
#   not precombined -> "swap": the game's ref is disabled and ours stands in its place;
#   precombined (XCRI, never touched) -> "cover": ours is laid over it.
# clean: the form we place (None: the same base); dress: the clean material swap goes on it
# (DPLC.esp's MSWP, remapped by the scripts to the clean cloth / drape / bunting materials).
# cover: "wrap" = scaled up round it (the pole flag hangs round its own pole),
#        "front" = moved out from its wall along -Y (only that side is seen),
#        "both" = a twin on each side along Y (a cloth seen from both sides).
US_FLAG_BASES = {
    0x0001EE9D: {"name": "FlagpoleUSA01", "clean": CLEAN_USA_FLAG, "dress": False, "cover": "wrap"},
    0x0017FE50: {"name": "FlagpoleUSAFlag02", "clean": None, "dress": True, "cover": "both"},
    0x0017FE29: {"name": "FlagWallUSA", "clean": None, "dress": True, "cover": "front"},
    0x0017FE31: {"name": "FlagWavingUSA01", "clean": None, "dress": True, "cover": "both"},
    0x0017FE34: {"name": "FlagWavingUSA02", "clean": None, "dress": True, "cover": "both"},
    0x0001CBA6: {"name": "HalfCircleFlag01", "clean": None, "dress": True, "cover": "front"},
    0x0001CBA7: {"name": "HalfCircleFlag02", "clean": None, "dress": True, "cover": "front"},
    0x00023D46: {"name": "BannerFlagSwag01", "clean": None, "dress": True, "cover": "both"},
}
TATTERED_USA_BASES = {fid: info["name"] for fid, info in US_FLAG_BASES.items()}
COVER_GAP = 1.5        # units off the covered cloth ("front", "both")
WRAP_SCALE = 1.06      # "wrap": PrewarFlagpoleUSA01 is the same mesh, a little bigger
WRAP_MIDDLE = 170.0    # ... lowered so it grows round the cloth's middle, not up the pole

FORBIDDEN_BOS_FORMS = {
    0x000E0F8C,
    0x0017FE26,
    0x0017FE2C,
    0x0017FE47,
    0x0017FE37,
    0x0017FE3A,
}

VERIFY_NIFS = (
    "SetDressing\\Flag\\PrewarFlagpoleUSA01.nif",
    "SetDressing\\Flag\\FlagpoleUSA01.nif",
    "SetDressing\\Minutemen\\FlagWavingMinutemen01.nif",
    "SetDressing\\Minutemen\\FlagWavingMinutemen02.nif",
    "SetDressing\\Minutemen\\FlagpoleMinutemen02.nif",
)

# Pre-war U.S. military and federal sites guaranteed to fly a clean U.S. flag on capture.
# Tuples of (site_id, zone_id).
MILITARY_HOIST_SITES = (
    ("national_guard_training_yard", "national_guard"),
    ("fort_strong", "fort_strong"),
    ("fort_hagen", "fort_hagen"),
    ("usaf_satellite_station_olivia", ""),
    ("s_boston_military_checkpoint", ""),
    ("listening_post_bravo", ""),
    ("recon_bunker_theta", ""),
    ("federal_ration_stockpile", "federal_ration"),
    ("boston_police_rationing_site", ""),
)

SKIP_CELL_PREFIXES = ("packin", "ctest", "prewar", "qasmoke", "warehouse")


def strip_comments(text):
    return "\n".join(line for line in text.split("\n") if not line.lstrip().startswith("//"))


def parse_form_id(spec):
    if not spec or "|" not in spec:
        return None
    try:
        return int(spec.split("|", 1)[1], 16)
    except ValueError:
        return None


def subs(buf):
    i = 0
    n = len(buf)
    while i + 6 <= n:
        t = buf[i : i + 4]
        sz = struct.unpack_from("<H", buf, i + 4)[0]
        if t == b"XXXX" and sz == 4 and i + 10 <= n:
            ext_sz = struct.unpack_from("<I", buf, i + 6)[0]
            i += 10
            if i + 6 + ext_sz > n:
                break
            t = buf[i : i + 4]
            yield t, buf[i + 6 : i + 6 + ext_sz]
            i += 6 + ext_sz
            continue
        yield t, buf[i + 6 : i + 6 + sz]
        i += 6 + sz


def heading_right(deg):
    r = math.radians(deg)
    return math.cos(r), -math.sin(r)


def heading_forward(deg):
    r = math.radians(deg)
    return math.sin(r), math.cos(r)


# ---- BA2 / NIF bounding-box verification ----

def _mat_mul(a, b):
    out = [0.0] * 9
    for r in range(3):
        for c in range(3):
            out[r * 3 + c] = (
                a[r * 3 + 0] * b[0 * 3 + c]
                + a[r * 3 + 1] * b[1 * 3 + c]
                + a[r * 3 + 2] * b[2 * 3 + c]
            )
    return tuple(out)


def _mat_vec(m, v):
    return (
        m[0] * v[0] + m[1] * v[1] + m[2] * v[2],
        m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
        m[6] * v[0] + m[7] * v[1] + m[8] * v[2],
    )


def _compose_xform(parent, local):
    pt, pr, ps = parent
    lt, lr, ls = local
    rl = _mat_vec(pr, lt)
    return (
        (pt[0] + rl[0] * ps, pt[1] + rl[1] * ps, pt[2] + rl[2] * ps),
        _mat_mul(pr, lr),
        ps * ls,
    )


def _parse_niavobject(buf):
    off = 4  # name_idx
    num_extra = struct.unpack_from("<I", buf, off)[0]
    off += 4 + 4 * num_extra
    off += 8  # controller + flags (u32 in bs_ver 130)
    t = struct.unpack_from("<3f", buf, off)
    off += 12
    rot = struct.unpack_from("<9f", buf, off)
    off += 36
    scale = struct.unpack_from("<f", buf, off)[0]
    off += 8  # scale + collision_ref
    return (t, rot, scale), off


def nif_vertex_bounds(blob):
    """Returns (minx, miny, minz, maxx, maxy, maxz, vert_count) from a FO4 NIF."""
    nl = blob.index(b"\n")
    off = nl + 1
    _, _, _, num_blocks, bs_ver = struct.unpack_from("<IBIII", blob, off)
    off += 17
    for _ in range(4 if bs_ver >= 130 else 3):
        off += 1 + blob[off]
    num_types = struct.unpack_from("<H", blob, off)[0]
    off += 2
    types = []
    for _ in range(num_types):
        tlen = struct.unpack_from("<I", blob, off)[0]
        off += 4
        types.append(blob[off : off + tlen].decode("ascii"))
        off += tlen
    btypes = [types[t] for t in struct.unpack_from(f"<{num_blocks}H", blob, off)]
    off += 2 * num_blocks
    bsizes = struct.unpack_from(f"<{num_blocks}I", blob, off)
    off += 4 * num_blocks
    nstr = struct.unpack_from("<I", blob, off)[0]
    off += 8
    for _ in range(nstr):
        slen = struct.unpack_from("<I", blob, off)[0]
        off += 4 + slen
    ngrp = struct.unpack_from("<I", blob, off)[0]
    off += 4 + 4 * ngrp

    blocks = []
    for i in range(num_blocks):
        sz = bsizes[i]
        blocks.append((btypes[i], blob[off : off + sz]))
        off += sz

    children = {}
    nxform = {}
    shapes = {}
    for idx, (typ, buf) in enumerate(blocks):
        if typ in ("NiNode", "BSFadeNode", "BSMultiBoundNode", "BSLeafAnimNode", "BSOrderedNode"):
            xf, p = _parse_niavobject(buf)
            nch = struct.unpack_from("<I", buf, p)[0]
            children[idx] = [c for c in struct.unpack_from(f"<{nch}i", buf, p + 4) if c >= 0]
            nxform[idx] = xf
        elif typ in ("BSTriShape", "BSMeshLODTriShape", "BSSubIndexTriShape"):
            xf, p = _parse_niavobject(buf)
            p += 28  # NiBound (16) + skin/shader/alpha (12)
            vdesc = struct.unpack_from("<Q", buf, p)[0]
            p += 8
            p += 4  # ntris
            nverts = struct.unpack_from("<H", buf, p)[0]
            p += 2
            dsize = struct.unpack_from("<I", buf, p)[0]
            p += 4
            vsize = (vdesc & 0xF) * 4
            vflags = (vdesc >> 44) & 0xFFFF
            has_vert = bool(vflags & 0x01)
            full_prec = bool(vflags & 0x400)
            verts = []
            if has_vert and dsize > 0 and nverts > 0 and vsize > 0 and p + nverts * vsize <= len(buf):
                for i in range(nverts):
                    vo = p + i * vsize
                    if full_prec:
                        verts.append(struct.unpack_from("<3f", buf, vo))
                    else:
                        verts.append(struct.unpack_from("<3e", buf, vo))
            shapes[idx] = (xf, verts)

    ident = ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0), 1.0)
    wx = {}

    def dfs(idx, cur):
        if idx in nxform:
            nxt = _compose_xform(cur, nxform[idx])
            wx[idx] = nxt
            for c in children.get(idx, []):
                dfs(c, nxt)
        elif idx in shapes:
            wx[idx] = _compose_xform(cur, shapes[idx][0])

    dfs(0, ident)
    xs, ys, zs = [], [], []
    for idx, (lx, verts) in shapes.items():
        wt, wr, ws = wx.get(idx, lx)
        for v in verts:
            rv = _mat_vec(wr, v)
            xs.append(wt[0] + rv[0] * ws)
            ys.append(wt[1] + rv[1] * ws)
            zs.append(wt[2] + rv[2] * ws)
    if not xs:
        return None
    return (min(xs), min(ys), min(zs), max(xs), max(ys), max(zs), len(xs))


def verify_ba2_nifs(ba2_path):
    results = {}
    with open(ba2_path, "rb") as fh:
        magic, _, kind, count, names_at = struct.unpack("<4sI4sIQ", fh.read(24))
        assert magic == b"BTDX" and kind == b"GNRL", (magic, kind)
        entries = [struct.unpack("<I4sIIQIII", fh.read(36)) for _ in range(count)]
        fh.seek(names_at)
        by_name = {}
        for e in entries:
            n = struct.unpack("<H", fh.read(2))[0]
            nm = fh.read(n).decode("latin1").lower().replace("/", "\\")
            by_name[nm] = e
        for rel in VERIFY_NIFS:
            key = "meshes\\" + rel.lower()
            e = by_name.get(key)
            assert e is not None, f"Missing NIF in BA2: {rel}"
            _, _, _, _, off, packed, size, _ = e
            fh.seek(off)
            blob = fh.read(packed or size)
            if packed:
                blob = zlib.decompress(blob)
            bbox = nif_vertex_bounds(blob)
            assert bbox is not None, f"Failed to parse NIF vertices: {rel}"
            results[rel] = bbox
    return results


# ---- world.bin terrain / obstacle / road query ----

class WorldBin:
    def __init__(self, path):
        buf = open(path, "rb").read()
        magic, ver, self.default_water, nc, nf, no, nr = struct.unpack_from("<4sIfIIII", buf, 0)
        assert magic == b"DPLW" and ver in (1, 2), (magic, ver)  # v2 adds rooftops after the roads
        off = 28
        self.cells = {}
        for _ in range(nc):
            cx, cy, wat, base = struct.unpack_from("<hhff", buf, off)
            off += 12
            h = struct.unpack_from("<1089H", buf, off)
            off += 2178
            self.cells[(cx, cy)] = (wat, base, h)
        self.floors = []
        self.floor_grid = {}
        for idx in range(nf):
            x, y, z, hx, hy, tall, hd = struct.unpack_from("<3f4H", buf, off)
            off += 20
            item = (x, y, z, float(hx), float(hy), z + float(tall), hd / 100.0)
            self.floors.append(item)
            self._index(self.floor_grid, x, y, math.hypot(hx, hy), idx)
        self.obstacles = []
        self.obs_grid = {}
        for idx in range(no):
            x, y, z, hx, hy, tall, hd, kind = struct.unpack_from("<3f4HB", buf, off)
            off += 21
            item = (x, y, z, float(hx), float(hy), z + float(tall), hd / 100.0, kind)
            self.obstacles.append(item)
            self._index(self.obs_grid, x, y, math.hypot(hx, hy), idx)
        self.roads = []
        self.road_grid = {}
        for idx in range(nr):
            r = struct.unpack_from("<7f", buf, off)
            off += 28
            self.roads.append(r)
            mx, my = (r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5
            rad = math.hypot(r[2] - r[0], r[3] - r[1]) * 0.5 + r[4]
            self._index(self.road_grid, mx, my, rad, idx)

    @staticmethod
    def _index(grid, cx, cy, rad, idx):
        x0 = math.floor((cx - rad) / 1024.0)
        x1 = math.floor((cx + rad) / 1024.0)
        y0 = math.floor((cy - rad) / 1024.0)
        y1 = math.floor((cy + rad) / 1024.0)
        for bx in range(x0, x1 + 1):
            for by in range(y0, y1 + 1):
                grid.setdefault((bx, by), []).append(idx)

    def land_at(self, px, py):
        cx, cy = math.floor(px / 4096.0), math.floor(py / 4096.0)
        c = self.cells.get((cx, cy))
        if not c:
            return None
        _, base, h = c
        u = (px - cx * 4096.0) / 128.0
        v = (py - cy * 4096.0) / 128.0
        i = max(0, min(31, int(u)))
        j = max(0, min(31, int(v)))
        fu = max(0.0, min(1.0, u - i))
        fv = max(0.0, min(1.0, v - j))
        return (
            base
            + h[j * 33 + i] * (1.0 - fu) * (1.0 - fv)
            + h[j * 33 + i + 1] * fu * (1.0 - fv)
            + h[(j + 1) * 33 + i] * (1.0 - fu) * fv
            + h[(j + 1) * 33 + i + 1] * fu * fv
        )

    def water_at(self, px, py):
        c = self.cells.get((math.floor(px / 4096.0), math.floor(py / 4096.0)))
        return c[0] if c else self.default_water

    def ground_at(self, px, py, z_ref, step_up=96.0):
        land = self.land_at(px, py)
        if land is None:
            return None
        under = land if land <= z_ref + step_up else -1e18
        lowest = land
        bx, by = math.floor(px / 1024.0), math.floor(py / 1024.0)
        for idx in self.floor_grid.get((bx, by), ()):
            fx, fy, _, hx, hy, zmax, hd = self.floors[idx]
            if zmax < land - 50.0:
                continue
            rx, ry = heading_right(hd)
            ux, uy = heading_forward(hd)
            dx, dy = px - fx, py - fy
            if abs(dx * rx + dy * ry) <= hx and abs(dx * ux + dy * uy) <= hy:
                lowest = min(lowest, zmax)
                if zmax <= z_ref + step_up:
                    under = max(under, zmax)
        return under if under > -1e17 else lowest

    def _query_bucket(self, grid, px, py, r):
        out = set()
        for bx in range(math.floor((px - r) / 1024.0), math.floor((px + r) / 1024.0) + 1):
            for by in range(math.floor((py - r) / 1024.0), math.floor((py + r) / 1024.0) + 1):
                for idx in grid.get((bx, by), ()):
                    out.add(idx)
        return out

    def overlaps_obstacle(self, px, py, zmin, zmax, half, margin=45.0):
        for idx in self._query_bucket(self.obs_grid, px, py, half + margin + 64.0):
            ox, oy, oz0, ohx, ohy, oz1, ohd, _ = self.obstacles[idx]
            if zmax < oz0 or oz1 < zmin:
                continue
            if math.hypot(px - ox, py - oy) > math.hypot(ohx, ohy) + half * 1.42 + margin:
                continue
            # 2D SAT between AABB(half, half) at (px, py) and OBB(ohx, ohy, ohd) at (ox, oy)
            rx, ry = heading_right(ohd)
            ux, uy = heading_forward(ohd)
            dx, dy = px - ox, py - oy
            axes = ((1.0, 0.0), (0.0, 1.0), (rx, ry), (ux, uy))
            sep = False
            for ax, ay in axes:
                ea = half * (abs(ax) + abs(ay))
                eb = ohx * abs(rx * ax + ry * ay) + ohy * abs(ux * ax + uy * ay)
                if abs(dx * ax + dy * ay) >= ea + eb + margin:
                    sep = True
                    break
            if not sep:
                return True
        return False

    def near_road(self, px, py, z, clearance=60.0):
        for idx in self._query_bucket(self.road_grid, px, py, clearance + 600.0):
            ax, ay, bx, by, hw, zmin, zmax = self.roads[idx]
            if z < zmin - 300.0 or z > zmax + 300.0:
                continue
            seg_len = math.hypot(bx - ax, by - ay)
            if seg_len <= 1.0:
                d = math.hypot(px - ax, py - ay)
            else:
                t = max(0.0, min(1.0, ((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / (seg_len * seg_len)))
                d = math.hypot(px - (ax + (bx - ax) * t), py - (ay + (by - ay) * t))
            if d <= hw + clearance:
                return True
        return False

    def supporting_obstacle_top(self, px, py, ref_z):
        """Returns top Z of a solid structure directly under (px, py) near ref_z, if any."""
        best = None
        for idx in self._query_bucket(self.obs_grid, px, py, 64.0):
            ox, oy, oz0, ohx, ohy, oz1, ohd, _ = self.obstacles[idx]
            if not (ref_z - 120.0 <= oz1 <= ref_z + 60.0):
                continue
            rx, ry = heading_right(ohd)
            ux, uy = heading_forward(ohd)
            dx, dy = px - ox, py - oy
            if abs(dx * rx + dy * ry) <= ohx + 8.0 and abs(dx * ux + dy * uy) <= ohy + 8.0:
                if best is None or abs(oz1 - ref_z) < abs(best - ref_z):
                    best = oz1
        return best


def main():
    if len(sys.argv) != 8:
        sys.stderr.write(
            "usage: flags.py <Fallout4.esm> <Meshes.ba2> <sites.json> <zones.json> "
            "<anchors.json> <world.bin> <out.json>\n"
        )
        sys.exit(2)

    esm_path, ba2_path, sites_path, zones_path, anchors_path, world_path, out_path = sys.argv[1:8]

    assert CLEAN_USA_FLAG not in FORBIDDEN_BOS_FORMS
    nif_bounds = verify_ba2_nifs(ba2_path)
    print("Verified BA2 flag NIF bounds:")
    for rel, b in nif_bounds.items():
        print(
            f"  {rel:48s}: x=[{b[0]:6.1f},{b[3]:6.1f}] y=[{b[1]:6.1f},{b[4]:6.1f}] "
            f"z=[{b[2]:6.1f},{b[5]:6.1f}] ({b[6]} verts)"
        )

    data = open(esm_path, "rb").read()
    sites = json.loads(strip_comments(open(sites_path, encoding="utf-8").read()))["sites"]
    zones = json.loads(strip_comments(open(zones_path, encoding="utf-8").read()))["zones"]
    anchors = json.loads(open(anchors_path, encoding="utf-8").read())["anchors"]
    world_bin = WorldBin(world_path)

    def body(p, size, flags):
        b = data[p + 24 : p + 24 + size]
        return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b

    # Pass 1: verify base forms, gather LCTN parent chains, and collect ALL CELL XCRI FormIDs.
    base_info = {}
    lctn_parent = {}
    all_xcri = set()

    def pass1(start, end):
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                pass1(p + 24, p + size)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ in (b"STAT", b"MSTT") and (fid == CLEAN_USA_FLAG or fid in TATTERED_USA_BASES):
                edid, obnd, modl = "", None, ""
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        obnd = struct.unpack_from("<6h", sv)
                    elif st == b"MODL":
                        modl = sv.rstrip(b"\0").decode("latin1")
                base_info[fid] = (typ.decode("ascii"), edid, obnd, modl)
            elif typ == b"LCTN":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"PNAM" and len(sv) >= 4:
                        lctn_parent[fid] = struct.unpack_from("<I", sv)[0]
                        break
            elif typ == b"CELL":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"XCRI" and len(sv) >= 8:
                        nmesh, nref = struct.unpack_from("<II", sv, 0)
                        off = 8 + nmesh * 4
                        if off + nref * 4 <= len(sv):
                            all_xcri.update(struct.unpack_from(f"<{nref}I", sv, off))
            p += 24 + size

    first_rec = 24 + struct.unpack_from("<I", data, 4)[0]
    pass1(first_rec, len(data))

    assert CLEAN_USA_FLAG in base_info, "PrewarFlagpoleUSA01 not found in ESM"
    assert base_info[CLEAN_USA_FLAG][1] == "PrewarFlagpoleUSA01", base_info[CLEAN_USA_FLAG]
    assert base_info[CLEAN_USA_FLAG][2] == CLEAN_USA_OBND, base_info[CLEAN_USA_FLAG]
    print("Verified ESM flag bases:")
    for fid in sorted(base_info):
        t, e, o, m = base_info[fid]
        print(f"  0x{fid:08X} {t:4s} {e:22s} OBND={o} MODL={m}")

    # Pass 2: collect all active U.S. flag REFRs (XCRI ones are covered, the others swapped).
    flag_refs = []
    xcri_flag_positions = []  # exterior (x, y, z) of baked XCRI flags
    stats = {"xcri_covered": 0, "disabled_skipped": 0, "deleted_skipped": 0, "cell_skipped": 0,
             "unmatched_skipped": 0, "own_swap_skipped": 0}

    cur_cell_fid = 0
    cur_cell_edid = ""
    cur_cell_xlcn = None

    def pass2(start, end, world):
        nonlocal cur_cell_fid, cur_cell_edid, cur_cell_xlcn
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", data, p + 8)
                pass2(p + 24, p + size, label if gtype == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL":
                cur_cell_fid = fid
                cur_cell_edid = ""
                cur_cell_xlcn = None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        cur_cell_edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"XLCN" and len(sv) >= 4:
                        cur_cell_xlcn = struct.unpack_from("<I", sv)[0]
            elif typ == b"REFR":
                buf = body(p, size, flags)
                base_fid = None
                pos = None
                scale = 1.0
                own_swap = False
                for st, sv in subs(buf):
                    if st == b"NAME" and len(sv) >= 4:
                        base_fid = struct.unpack_from("<I", sv)[0]
                    elif st == b"DATA" and len(sv) >= 24:
                        pos = struct.unpack_from("<6f", sv)
                    elif st == b"XSCL" and len(sv) >= 4:
                        scale = struct.unpack_from("<f", sv)[0]
                    elif st == b"XMSP":
                        own_swap = True
                if base_fid in TATTERED_USA_BASES and pos is not None:
                    xcri = fid in all_xcri
                    if flags & FLAG_DELETED:
                        stats["deleted_skipped"] += 1
                    elif flags & FLAG_DISABLED:
                        stats["disabled_skipped"] += 1
                    elif own_swap:
                        # its own material swap (e.g. the Memory Den's drapes): not a U.S. flag
                        stats["own_swap_skipped"] += 1
                    elif world in (COMMONWEALTH, None):
                        if xcri and world == COMMONWEALTH:
                            xcri_flag_positions.append((pos[0], pos[1], pos[2]))
                        flag_refs.append(
                            {
                                "fid": fid,
                                "base": base_fid,
                                "pos": pos,
                                "scale": scale,
                                "world": world,
                                "xcri": xcri,
                                "cell_fid": cur_cell_fid,
                                "cell_edid": cur_cell_edid,
                                "cell_xlcn": cur_cell_xlcn,
                            }
                        )
            p += 24 + size

    pass2(first_rec, len(data), None)

    # Index sites & zones for matching.
    site_by_id = {s["id"]: s for s in sites}
    zone_by_id = {z["id"]: z for z in zones}

    site_locs = {}
    for s in sites:
        loc = parse_form_id(s.get("location"))
        if loc is not None:
            site_locs.setdefault(loc, []).append(s["id"])

    zone_locs = {}
    for z in zones:
        loc = parse_form_id(z.get("location"))
        if loc is not None:
            zone_locs.setdefault(loc, []).append(z["id"])
    # Also inherit location from matching site within 50u for zones without explicit location.
    for z in zones:
        if parse_form_id(z.get("location")) is not None:
            continue
        zx, zy = z["center"]
        for s in sites:
            if math.hypot(s["pos"][0] - zx, s["pos"][1] - zy) <= 50.0:
                loc = parse_form_id(s.get("location"))
                if loc is not None:
                    zone_locs.setdefault(loc, []).append(z["id"])
                break

    def match_lctn(cell_lctn, table):
        cur = cell_lctn
        for _ in range(6):
            if cur is None:
                return ""
            if cur in table:
                return table[cur][0]
            cur = lctn_parent.get(cur)
        return ""

    def norm_deg(rad):
        d = math.degrees(rad) % 360.0
        if abs(d - 360.0) < 0.05 or abs(d) < 0.05:
            return 0.0
        return round(d, 1)

    swap_entries = []
    swap_refs = set()
    ext_swap_sites = set()
    ext_swap_zones = set()

    for r in flag_refs:
        cedid = r["cell_edid"]
        low = cedid.lower()
        if any(low.startswith(pref) for pref in SKIP_CELL_PREFIXES):
            stats["cell_skipped"] += 1
            continue

        x, y, z, rx_r, ry_r, rz_r = r["pos"]
        scale = r["scale"] if r["scale"] > 0.05 else 1.0
        is_interior = r["world"] is None

        if is_interior:
            site_id = match_lctn(r["cell_xlcn"], site_locs)
            zone_id = match_lctn(r["cell_xlcn"], zone_locs)
            if not site_id and not zone_id:
                stats["unmatched_skipped"] += 1
                continue
        else:
            best_s = min(sites, key=lambda s: math.hypot(s["pos"][0] - x, s["pos"][1] - y))
            s_dist = math.hypot(best_s["pos"][0] - x, best_s["pos"][1] - y)
            site_id = best_s["id"] if s_dist <= 4500.0 else ""

            best_z = min(zones, key=lambda zn: math.hypot(zn["center"][0] - x, zn["center"][1] - y))
            z_dist = math.hypot(best_z["center"][0] - x, best_z["center"][1] - y)
            zone_id = best_z["id"] if z_dist <= 4500.0 else ""

            if not site_id and not zone_id:
                stats["unmatched_skipped"] += 1
                continue

        info = US_FLAG_BASES[r["base"]]
        clean = info["clean"] or r["base"]
        rx_d, ry_d, rz_d = norm_deg(rx_r), norm_deg(ry_r), norm_deg(rz_r)

        def entry(ex, ey, ez, escale, ref, swap, cover):
            return {
                "ref": f"0x{ref:08X}",
                "origBase": f"0x{r['base']:08X}",
                "cleanForm": f"0x{clean:08X}",
                "x": round(ex, 2),
                "y": round(ey, 2),
                "z": round(ez, 2),
                "rx": rx_d,
                "ry": ry_d,
                "rz": rz_d,
                "scale": round(escale, 3),
                "siteId": site_id,
                "zoneId": zone_id,
                "cellEdid": cedid,
                "cellForm": f"0x{r['cell_fid']:08X}" if is_interior else "0x00000000",
                "interior": is_interior,
                "swap": swap,
                "cover": cover,
                "coverOf": f"0x{r['fid']:08X}" if cover else "0x00000000",
                "dress": info["dress"],
            }

        if not r["xcri"]:
            # not precombined: ours (clean form or same mesh, dressed) in its exact place
            assert r["fid"] not in all_xcri, f"XCRI leak on 0x{r['fid']:08X}"
            swap_refs.add(r["fid"])
            if not is_interior:
                if site_id:
                    ext_swap_sites.add(site_id)
                if zone_id:
                    ext_swap_zones.add(zone_id)
            swap_entries.append(entry(x, y, z, scale, r["fid"], True, False))
            continue

        # precombined: never touched; ours laid over it (ref 0: nothing to disable)
        stats["xcri_covered"] += 1
        fx, fy = heading_forward(math.degrees(rz_r))  # local +Y in the world (heading only)
        kind = info["cover"]
        if kind == "wrap":
            swap_entries.append(entry(x, y, z - (WRAP_SCALE - 1.0) * WRAP_MIDDLE * scale,
                                      scale * WRAP_SCALE, 0, False, True))
        elif kind == "front":
            g = COVER_GAP * scale
            swap_entries.append(entry(x - fx * g, y - fy * g, z, scale, 0, False, True))
        else:
            g = COVER_GAP * scale
            swap_entries.append(entry(x - fx * g, y - fy * g, z, scale, 0, False, True))
            swap_entries.append(entry(x + fx * g, y + fy * g, z, scale, 0, False, True))
    assert swap_refs.isdisjoint(all_xcri), "XCRI reference leaked into swap entries!"

    # Build ceremonial hoist entries ("swap": false) for pre-war U.S. military/federal sites
    # that do not already have an exterior non-XCRI swap flag.
    def find_clear_hoist_spot(site_id, zone_id):
        s = site_by_id.get(site_id)
        z_obj = zone_by_id.get(zone_id) if zone_id else None
        anc = anchors.get(site_id) or (anchors.get(zone_id) if zone_id else None)

        candidates = []
        if anc is not None:
            ax, ay, az, facing = anc["x"], anc["y"], anc["z"], anc["facing"]
            rx, ry = heading_right(facing)
            fx, fy = heading_forward(facing)
            # Ceremonial flanking positions in front of the primary entrance doorway.
            for fwd in (200.0, 260.0, 340.0, 440.0, 560.0, 700.0, 140.0):
                for side in (140.0, -140.0, 220.0, -220.0, 320.0, -320.0, 0.0, 440.0, -440.0):
                    px = ax + fx * fwd + rx * side
                    py = ay + fy * fwd + ry * side
                    candidates.append((px, py, az, facing, math.hypot(px - ax, py - ay)))
        if s is not None:
            sx, sy = s["pos"]
            sz = s.get("z", 0.0)
            for rad in (220.0, 340.0, 480.0, 650.0, 850.0, 1100.0, 1400.0, 1800.0, 2200.0):
                for deg in range(0, 360, 15):
                    r = math.radians(deg)
                    px = sx + math.sin(r) * rad
                    py = sy + math.cos(r) * rad
                    candidates.append((px, py, sz, float(deg), rad + 500.0))
        elif z_obj is not None:
            zx, zy = z_obj["center"]
            for rad in (220.0, 340.0, 480.0, 650.0, 850.0, 1100.0, 1600.0):
                for deg in range(0, 360, 15):
                    r = math.radians(deg)
                    px = zx + math.sin(r) * rad
                    py = zy + math.cos(r) * rad
                    candidates.append((px, py, 1000.0, float(deg), rad + 500.0))

        for margin, max_slope, road_clr in ((45.0, 18.0, 60.0), (24.0, 28.0, 45.0), (12.0, 40.0, 30.0), (4.0, 52.0, 20.0)):
            for px, py, zref, heading, _ in candidates:
                if anc is not None and math.hypot(px - anc["x"], py - anc["y"]) < 160.0:
                    continue
                # Stay well clear of any baked XCRI flagpole so we never double-stack poles.
                if any(math.hypot(px - fx, py - fy) < 180.0 for fx, fy, _ in xcri_flag_positions):
                    continue
                lz = world_bin.land_at(px, py)
                if lz is None:
                    continue
                gz = world_bin.ground_at(px, py, max(zref, lz) + 120.0)
                if gz is None:
                    continue
                if abs(gz - zref) > 650.0 and anc is not None:
                    continue
                wat = world_bin.water_at(px, py)
                if gz < wat + 20.0:
                    continue
                # Verify level footing over a 48x48u pad around the flagpole base.
                corners = []
                ok_pad = True
                for dx, dy in ((-24.0, -24.0), (24.0, -24.0), (-24.0, 24.0), (24.0, 24.0)):
                    cz = world_bin.ground_at(px + dx, py + dy, gz + 64.0)
                    if cz is None or abs(cz - gz) > max_slope:
                        ok_pad = False
                        break
                    corners.append(cz)
                if not ok_pad:
                    continue
                if world_bin.overlaps_obstacle(px, py, gz + 12.0, gz + 230.0, 24.0, margin=margin):
                    continue
                if world_bin.near_road(px, py, gz, clearance=road_clr):
                    continue
                return (px, py, min(corners) - 2.0, round(heading % 360.0, 1))
        return None

    hoist_entries = []
    for site_id, zone_id in MILITARY_HOIST_SITES:
        if site_id in ext_swap_sites or (zone_id and zone_id in ext_swap_zones):
            continue
        spot = find_clear_hoist_spot(site_id, zone_id)
        assert spot is not None, f"Could not find clear ceremonial hoist spot for {site_id}/{zone_id}"
        hx, hy, hz, hrz = spot
        hoist_entries.append(
            {
                "ref": "0x00000000",
                "origBase": "0x0001EE9D",
                "cleanForm": f"0x{CLEAN_USA_FLAG:08X}",
                "x": round(hx, 1),
                "y": round(hy, 1),
                "z": round(hz, 1),
                "rx": 0.0,
                "ry": 0.0,
                "rz": hrz,
                "scale": 1.0,
                "siteId": site_id,
                "zoneId": zone_id,
                "cellEdid": "",
                "cellForm": "0x00000000",
                "interior": False,
                "swap": False,
                "cover": False,
                "coverOf": "0x00000000",
                "dress": False,
            }
        )

    all_entries = sorted(
        swap_entries,
        key=lambda e: (e["interior"], e["siteId"], e["zoneId"], e["ref"], e["coverOf"], e["x"], e["y"]),
    ) + sorted(hoist_entries, key=lambda e: (e["siteId"], e["zoneId"]))

    # Final safety assertions.
    for e in all_entries:
        cf = int(e["cleanForm"], 16)
        assert cf not in FORBIDDEN_BOS_FORMS, f"Forbidden BoS form in flags.json: {e}"
        if e["swap"]:
            rf = int(e["ref"], 16)
            assert rf != 0 and rf not in all_xcri, f"Invalid swap ref: {e}"
        else:
            assert int(e["ref"], 16) == 0, f"A cover or hoist never names a ref to disable: {e}"

    payload = {
        "cleanBase": f"0x{CLEAN_USA_FLAG:08X}",
        "flags": all_entries,
    }
    text = json.dumps(payload, indent=2, ensure_ascii=True) + "\n"
    with open(out_path, "w", encoding="ascii", newline="\n") as fh:
        fh.write(text)

    print(
        f"Flags: {len(all_xcri)} total XCRI refs; {sum(1 for e in swap_entries if e['swap'])} swaps, "
        f"{sum(1 for e in swap_entries if e['cover'])} covers over {stats['xcri_covered']} precombined flags "
        f"({sum(1 for e in swap_entries if e['interior'])} interior, "
        f"{sum(1 for e in swap_entries if not e['interior'])} exterior), "
        f"{len(hoist_entries)} ceremonial military hoist entries -> {len(all_entries)} total written to {out_path}"
    )
    print(
        f"Skipped: own material swap={stats['own_swap_skipped']}, disabled={stats['disabled_skipped']}, "
        f"deleted={stats['deleted_skipped']}, cell={stats['cell_skipped']}, unmatched={stats['unmatched_skipped']}"
    )
    for e in all_entries:
        tag = "SWAP " if e["swap"] else "COVER" if e["cover"] else "HOIST"
        loc = f"INT:{e['cellEdid']}" if e["interior"] else f"EXT:{e['cellEdid']}"
        print(
            f"  [{tag}] ref={e['ref']} orig={e['origBase']} ({e['x']:8.1f},{e['y']:8.1f},{e['z']:6.1f}) "
            f"r=({e['rx']},{e['ry']},{e['rz']}) site={e['siteId'] or '-'} zone={e['zoneId'] or '-'} {loc}"
        )


if __name__ == "__main__":
    main()
