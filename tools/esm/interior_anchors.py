"""Extracts verified interior camp placement anchors from Fallout4.esm.

Finds interior CELLs belonging to capturable zones in data/DPLC/zones.json whose
interior has a Commonwealth (0x0000003C) exterior load door. For each interior cell,
locates the primary entrance XTEL arrival door, parses the cell's NAVM walkable
triangles (NVNM v15) and compact solid interior REFR footprints, runs navmesh
reachability from the entrance door, and selects the flattest, most unobstructed
lobby spot 160-520u inside the entrance door (within +-90u of door Z,
clearRadius >= 110u, preferring >= 160u), facing away from the entrance into the lobby.

Writes plain ASCII JSON:
  {"anchors": [{"id": "...", "zoneId": "...", "cellEdid": "...", "cellForm": "0x...",
                "locationForm": "0x...", "x": 0.0, "y": 0.0, "z": 0.0,
                "heading": 0.0, "clearRadius": 180.0}]}

usage:
  interior_anchors.py <Fallout4.esm> <zones.json> <sites.json> <anchors.json> <out.json>
"""
import collections
import json
import math
import re
import struct
import sys
import zlib

COMMONWEALTH = 0x0000003C
FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000

SOLID_TYPES = {b"STAT", b"SCOL", b"MSTT", b"FURN", b"CONT", b"ACTI", b"TERM"}
HATCH_WORDS = ("trapdoor", "hatch", "manhole", "cellar", "roof", "elevator")
SKIP_PROP_RE = re.compile(
    r"(?:Rug|Carpet|Mat|Decal|Floor|Ceiling|Roof|Light|Lamp|Wire|Cable|Sign|Poster|"
    r"Marker|Trigger|Collision|Portal|Bound|Room|DebrisFlat|Paper|Trash|Dirt|Puddle|"
    r"Stair|Ramp|Curtain|Banner|FlagWall|SpiderWeb|Cobweb|Trim|Molding|Beam|Rafter|"
    r"Arch|Frame|Pipe|Duct|Vent|Grate|Chandelier|Fan|Clock|Flag|Picture|Painting|"
    r"Glass|Window|Sill|Ledge|Awning|Canopy|Scaffold|Catwalk|Balcony|Track|Rail)",
    re.I,
)
SKIP_CELL_RE = re.compile(r"(?:^PackIn|^CTEST|^Prewar|^QASmoke|^Warehouse|Elevator)", re.I)

# Zones that are guaranteed to emit verified interior anchors.
PRIORITY_ZONES = ("faneuil_hall", "mass_bay", "corvega", "national_guard")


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


def point_seg_dist_2d(px, py, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    l2 = vx * vx + vy * vy
    if l2 <= 1e-6:
        return math.hypot(px - ax, py - ay)
    t = max(0.0, min(1.0, ((px - ax) * vx + (py - ay) * vy) / l2))
    return math.hypot(px - (ax + vx * t), py - (ay + vy * t))


def point_obb_dist_2d(px, py, cx, cy, hx, hy, rx, ry, ux, uy):
    dx, dy = px - cx, py - cy
    lx = abs(dx * rx + dy * ry) - hx
    ly = abs(dx * ux + dy * uy) - hy
    if lx <= 0.0 and ly <= 0.0:
        return max(lx, ly)
    return math.hypot(max(0.0, lx), max(0.0, ly))


def parse_nvnm_tris(navm_fid, nvnm):
    """Parses FO4 NVNM v15 vertices, 21-byte triangles, and 11-byte external connections."""
    if len(nvnm) < 24:
        return None
    nver, magic, _, _ = struct.unpack_from("<IIII", nvnm, 0)
    if nver != 15 or magic != 0xA5E9A03C:
        return None
    off = 16
    nv = struct.unpack_from("<I", nvnm, off)[0]
    off += 4
    if off + nv * 12 + 4 > len(nvnm):
        return None
    verts = [struct.unpack_from("<3f", nvnm, off + i * 12) for i in range(nv)]
    off += nv * 12
    nt = struct.unpack_from("<I", nvnm, off)[0]
    off += 4
    if off + nt * 21 > len(nvnm):
        return None
    tris = [struct.unpack_from("<6HfIB", nvnm, off + i * 21) for i in range(nt)]
    off += nt * 21
    exts = []
    if off + 4 <= len(nvnm):
        n_ext = struct.unpack_from("<I", nvnm, off)[0]
        off += 4
        if off + n_ext * 11 <= len(nvnm):
            exts = [struct.unpack_from("<IIHB", nvnm, off + i * 11) for i in range(n_ext)]
    return navm_fid, verts, tris, exts


def analyze_interior_lobby(spawn_x, spawn_y, spawn_z, door_x, door_y, navms, solid_obs):
    """Finds the best flat unobstructed lobby spot 160-520u inside the entrance door."""
    if not navms:
        return None

    # First map each NAVM FormID -> base global triangle offset so intra-cell seams connect seamlessly.
    all_tris = []
    navm_base = {}
    for navm_fid, verts, tris, exts in navms:
        navm_base[navm_fid] = (len(all_tris), len(tris))
        all_tris.extend([None] * len(tris))

    for navm_fid, verts, tris, exts in navms:
        base_idx, nt = navm_base[navm_fid]
        for ti, t in enumerate(tris):
            v0, v1, v2, e0, e1, e2, height, tflags, _ = t
            if v0 >= len(verts) or v1 >= len(verts) or v2 >= len(verts):
                continue
            p0, p1, p2 = verts[v0], verts[v1], verts[v2]
            cx = (p0[0] + p1[0] + p2[0]) / 3.0
            cy = (p0[1] + p1[1] + p2[1]) / 3.0
            cz = (p0[2] + p1[2] + p2[2]) / 3.0
            ux, uy, uz = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
            vx, vy, vz = p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]
            nx = uy * vz - uz * vy
            ny = uz * vx - ux * vz
            nz = ux * vy - uy * vx
            nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
            area = 0.5 * nlen
            norm_z = abs(nz) / nlen if nlen > 1e-6 else 0.0

            nbrs = []
            borders = []
            edge_verts = ((p0, p1), (p1, p2), (p2, p0))
            for ei, ev in enumerate((e0, e1, e2)):
                is_ext_link = bool(tflags & (1 << (8 + ei)))
                if is_ext_link and ev < len(exts):
                    _, dest_navm, dest_tri, _ = exts[ev]
                    if dest_navm in navm_base and dest_tri < navm_base[dest_navm][1]:
                        nbrs.append(navm_base[dest_navm][0] + dest_tri)
                    else:
                        borders.append(edge_verts[ei])
                elif ev != 0xFFFF and not is_ext_link and ev < nt:
                    nbrs.append(base_idx + ev)
                else:
                    borders.append(edge_verts[ei])
            all_tris[base_idx + ti] = {
                "cx": cx,
                "cy": cy,
                "cz": cz,
                "area": area,
                "norm_z": norm_z,
                "height": height,
                "nbrs": nbrs,
                "borders": borders,
                "verts": (p0, p1, p2),
            }

    # Seed BFS from the walkable triangle(s) closest to the entrance spawn point.
    seed_cands = []
    for idx, tr in enumerate(all_tris):
        if tr is None:
            continue
        dz = abs(tr["cz"] - spawn_z)
        if dz > 140.0:
            continue
        d = math.hypot(tr["cx"] - spawn_x, tr["cy"] - spawn_y)
        if d <= 260.0:
            seed_cands.append((d + dz * 1.5, idx))
    if not seed_cands:
        # Fallback: nearest triangle within 500u.
        for idx, tr in enumerate(all_tris):
            if tr is None:
                continue
            dz = abs(tr["cz"] - spawn_z)
            if dz > 200.0:
                continue
            d = math.hypot(tr["cx"] - spawn_x, tr["cy"] - spawn_y)
            if d <= 500.0:
                seed_cands.append((d + dz * 1.5, idx))
    if not seed_cands:
        return None
    seed_cands.sort()
    seed_idx = seed_cands[0][1]

    # BFS up to 1100u from entrance to stay within the entrance lobby & connected halls.
    visited = {seed_idx}
    queue = collections.deque([seed_idx])
    while queue:
        cur = queue.popleft()
        ctr = all_tris[cur]
        for nb in ctr["nbrs"]:
            if nb in visited or all_tris[nb] is None:
                continue
            ntr = all_tris[nb]
            if abs(ntr["cz"] - spawn_z) > 160.0:
                continue
            if math.hypot(ntr["cx"] - spawn_x, ntr["cy"] - spawn_y) > 1100.0:
                continue
            visited.add(nb)
            queue.append(nb)

    # Collect border edges of all nearby triangles (within 1100u & +-140u Z) for wall/ledge clearance,
    # PLUS steep step edges between adjacent triangles (|dz| > 36u).
    border_segs = []
    for idx in visited:
        tr = all_tris[idx]
        if abs(tr["cz"] - spawn_z) > 140.0:
            continue
        for pa, pb in tr["borders"]:
            border_segs.append((pa[0], pa[1], pb[0], pb[1], (pa[2] + pb[2]) * 0.5))
        # Also mark unwalkable steep triangles (norm_z < 0.80) as edges.
        if tr["norm_z"] < 0.80:
            p0, p1, p2 = tr["verts"]
            border_segs.append((p0[0], p0[1], p1[0], p1[1], tr["cz"]))
            border_segs.append((p1[0], p1[1], p2[0], p2[1], tr["cz"]))
            border_segs.append((p2[0], p2[1], p0[0], p0[1], tr["cz"]))

    # Pre-filter compact solid obstacles near the entrance lobby Z band.
    lobby_obs = []
    for ox, oy, oz0, oz1, hx, hy, rx, ry, ux, uy in solid_obs:
        if math.hypot(ox - spawn_x, oy - spawn_y) > 1200.0:
            continue
        if oz1 < spawn_z - 100.0 or oz0 > spawn_z + 250.0:
            continue
        lobby_obs.append((ox, oy, oz0, oz1, hx, hy, rx, ry, ux, uy))

    # Build candidate sample points from flat reachable triangles (centroids + subdivided midpoints on big tris).
    def eval_candidates(d_min, d_max, z_tol):
        samples = []
        seen_grid = set()
        for idx in visited:
            tr = all_tris[idx]
            if tr["norm_z"] < 0.88 or tr["area"] < 40.0 or tr["height"] < 105.0:
                continue
            if abs(tr["cz"] - spawn_z) > z_tol:
                continue
            pts = [(tr["cx"], tr["cy"], tr["cz"], tr["norm_z"])]
            # Also sample edge midpoints and inset interior points of large triangles.
            if tr["area"] >= 2500.0:
                p0, p1, p2 = tr["verts"]
                for a, b in ((p0, p1), (p1, p2), (p2, p0)):
                    mx = (a[0] + b[0] + tr["cx"]) / 3.0
                    my = (a[1] + b[1] + tr["cy"]) / 3.0
                    mz = (a[2] + b[2] + tr["cz"]) / 3.0
                    pts.append((mx, my, mz, tr["norm_z"]))
                    mx2 = (a[0] + b[0]) * 0.5
                    my2 = (a[1] + b[1]) * 0.5
                    mz2 = (a[2] + b[2]) * 0.5
                    pts.append((mx2, my2, mz2, tr["norm_z"]))
            for px, py, pz, nz in pts:
                dist = math.hypot(px - door_x, py - door_y)
                if not (d_min <= dist <= d_max):
                    continue
                gk = (round(px / 24.0), round(py / 24.0))
                if gk in seen_grid:
                    continue
                seen_grid.add(gk)
                samples.append((px, py, pz, nz, dist))

        best = None
        for px, py, pz, nz, dist in samples:
            # Clearance from navmesh walls/borders/holes.
            d_clear = 400.0
            for ax, ay, bx, by, ez in border_segs:
                if abs(ez - pz) > 95.0:
                    continue
                if max(abs(px - ax), abs(px - bx)) > d_clear + 400.0:
                    continue
                d = point_seg_dist_2d(px, py, ax, ay, bx, by)
                if d < d_clear:
                    d_clear = d
                    if d_clear < 60.0:
                        break
            if d_clear < 60.0:
                continue
            # Clearance from compact solid interior furniture/props.
            for ox, oy, oz0, oz1, hx, hy, rx, ry, ux, uy in lobby_obs:
                if oz1 <= pz + 18.0 or oz0 >= pz + 135.0:
                    continue
                d = point_obb_dist_2d(px, py, ox, oy, hx, hy, rx, ry, ux, uy)
                if d < d_clear:
                    d_clear = d
                    if d_clear < 60.0:
                        break
            if d_clear < 60.0:
                continue
            # Score: strongly reward clearRadius >= 160u (and >= 110u), flatness, and sweet-spot distance ~280-360u.
            tier = 2 if d_clear >= 160.0 else (1 if d_clear >= 110.0 else 0)
            score = (
                min(d_clear, 260.0) * 2.5
                + nz * 120.0
                - abs(dist - 310.0) * 0.25
                - abs(pz - spawn_z) * 0.5
            )
            key = (tier, score)
            if best is None or key > best[0]:
                best = (key, px, py, pz, d_clear)
        return best

    # Primary band: 160-520u from door, +-90u Z, clearRadius >= 110u (preferring >= 160u).
    res = eval_candidates(160.0, 520.0, 90.0)
    if res is not None and res[4] >= 110.0:
        _, px, py, pz, clr = res
    else:
        # Wider lobby fallback (130-820u, +-145u Z) for foyers with a short entry stair into main hall.
        res2 = eval_candidates(130.0, 820.0, 145.0)
        if res2 is not None and (res is None or res2[4] > res[4]):
            res = res2
        if res is None or res[4] < 110.0:
            return None
        _, px, py, pz, clr = res

    # Heading facing away from the entrance door into the lobby (clockwise degrees from North).
    heading = math.degrees(math.atan2(px - door_x, py - door_y)) % 360.0
    if heading >= 359.95 or heading < 0.05:
        heading = 0.0
    return (round(px, 1), round(py, 1), round(pz, 1), round(heading, 1), round(min(clr, 360.0), 1))


def main():
    if len(sys.argv) != 6:
        sys.stderr.write(
            "usage: interior_anchors.py <Fallout4.esm> <zones.json> <sites.json> <anchors.json> <out.json>\n"
        )
        sys.exit(2)

    esm_path, zones_path, sites_path, anchors_path, out_path = sys.argv[1:6]
    data = open(esm_path, "rb").read()
    zones = json.loads(strip_comments(open(zones_path, encoding="utf-8").read()))["zones"]
    sites = json.loads(strip_comments(open(sites_path, encoding="utf-8").read()))["sites"]
    ext_anchors = json.loads(open(anchors_path, encoding="utf-8").read())["anchors"]

    def body(p, size, flags):
        b = data[p + 24 : p + 24 + size]
        return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b

    # Pass 1: DOOR base forms, solid base forms, LCTN parent chains, interior CELLs, and all XTEL doors.
    doors_base = {}
    solid_bases = {}
    lctn_parent = {}
    int_cells = {}       # cell_fid -> (edid, xlcn)
    ext_xtels = []       # (ext_fid, base_fid, ext_pos, dest_ref_fid, spawn_pos, ext_xlcn)
    int_door_cell = {}   # int_door_fid -> (cell_fid, int_door_pos)

    cur_cell_fid = 0
    cur_cell_edid = ""
    cur_cell_xlcn = None

    def pass1(start, end, world):
        nonlocal cur_cell_fid, cur_cell_edid, cur_cell_xlcn
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", data, p + 8)
                pass1(p + 24, p + size, label if gtype == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"DOOR":
                edid = ""
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                        break
                doors_base[fid] = edid
            elif typ in SOLID_TYPES:
                edid, obnd = "", None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        obnd = struct.unpack_from("<6h", sv)
                if obnd is not None:
                    solid_bases[fid] = (typ.decode("ascii"), edid, obnd)
            elif typ == b"LCTN":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"PNAM" and len(sv) >= 4:
                        lctn_parent[fid] = struct.unpack_from("<I", sv)[0]
                        break
            elif typ == b"CELL":
                cur_cell_fid = fid
                cur_cell_edid = ""
                cur_cell_xlcn = None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        cur_cell_edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"XLCN" and len(sv) >= 4:
                        cur_cell_xlcn = struct.unpack_from("<I", sv)[0]
                if world is None:
                    int_cells[fid] = (cur_cell_edid, cur_cell_xlcn)
            elif typ == b"REFR" and not (flags & (FLAG_DELETED | FLAG_DISABLED)):
                buf = body(p, size, flags)
                if b"XTEL" in buf:
                    bfid, pos, xtel, has_xesp = None, None, None, False
                    for st, sv in subs(buf):
                        if st == b"NAME" and len(sv) >= 4:
                            bfid = struct.unpack_from("<I", sv)[0]
                        elif st == b"DATA" and len(sv) >= 24:
                            pos = struct.unpack_from("<6f", sv)
                        elif st == b"XESP":
                            has_xesp = True
                        elif st == b"XTEL" and len(sv) >= 32:
                            dest_fid = struct.unpack_from("<I", sv, 0)[0]
                            dpos = struct.unpack_from("<6f", sv, 4)
                            xtel = (dest_fid, dpos)
                    if xtel and pos and bfid:
                        if world == COMMONWEALTH:
                            ext_xtels.append((fid, bfid, pos, xtel[0], xtel[1], cur_cell_xlcn, has_xesp))
                        elif world is None:
                            int_door_cell[fid] = (cur_cell_fid, pos)
            p += 24 + size

    first_rec = 24 + struct.unpack_from("<I", data, 4)[0]
    pass1(first_rec, len(data), None)

    def lctn_matches(a, target):
        if a is None or target is None:
            return False
        cur = a
        for _ in range(5):
            if cur == target:
                return True
            cur = lctn_parent.get(cur)
            if cur is None:
                break
        return False

    # Pair each exterior Commonwealth load door with its destination interior cell.
    ext_links = []
    for efid, bfid, epos, dest_ref, spawn_pos, exlcn, has_xesp in ext_xtels:
        if dest_ref not in int_door_cell:
            continue
        icell_fid, idoor_pos = int_door_cell[dest_ref]
        icedid, icxlcn = int_cells.get(icell_fid, ("", None))
        if not icedid or SKIP_CELL_RE.search(icedid):
            continue
        dedid = doors_base.get(bfid, "")
        low = dedid.lower()
        if "vertibird" in low:
            continue
        is_hatch = any(w in low for w in HATCH_WORDS)
        ext_links.append(
            {
                "ext_fid": efid,
                "ext_pos": epos,
                "door_edid": dedid,
                "hatch": is_hatch,
                "xesp": has_xesp,
                "ext_xlcn": exlcn,
                "cell_fid": icell_fid,
                "cell_edid": icedid,
                "cell_xlcn": icxlcn,
                "int_door_pos": idoor_pos,
                "spawn_pos": spawn_pos,
            }
        )

    # Match each capturable zone in zones.json to its primary exterior-linked interior cell & door.
    zone_targets = []  # (zone_id, zone_loc, link_dict)
    needed_cells = set()

    for z in zones:
        zid = z["id"]
        if z.get("clear") == "none" or z.get("home") or zid in ("deathclaws", "glowing_sea"):
            continue
        zx, zy = z["center"]
        zloc = parse_form_id(z.get("location"))
        tz = None
        for s in sites:
            if math.hypot(s["pos"][0] - zx, s["pos"][1] - zy) <= 120.0:
                if zloc is None:
                    zloc = parse_form_id(s.get("location"))
                tz = s.get("z")
                break
        if zloc is None:
            continue

        ext_anc = ext_anchors.get(zid)
        cands = []
        for lk in ext_links:
            d_center = math.hypot(lk["ext_pos"][0] - zx, lk["ext_pos"][1] - zy)
            if d_center > 3200.0:
                continue
            loc_match = lctn_matches(lk["cell_xlcn"], zloc)
            if not loc_match:
                continue
            d_anc = (
                math.hypot(lk["ext_pos"][0] - ext_anc["x"], lk["ext_pos"][1] - ext_anc["y"])
                if ext_anc is not None
                else d_center
            )
            elev = 1 if (tz is not None and lk["ext_pos"][2] > tz + 300.0) else 0
            # Prefer primary exterior anchor door, ground level, non-hatch, non-XESP, and '01' main cell.
            is_main_cell = 0 if (lk["cell_edid"].endswith("01") or "main" in lk["cell_edid"].lower()) else 1
            key = (
                0 if d_anc <= 40.0 else 1,
                elev,
                1 if lk["hatch"] else 0,
                1 if lk["xesp"] else 0,
                is_main_cell,
                d_anc,
            )
            cands.append((key, lk))
        if not cands:
            continue
        cands.sort(key=lambda item: item[0])
        # Never fall back to a rooftop/elevated door when ground-level doors exist for this zone.
        ground_cands = [item for item in cands if item[0][1] == 0]
        if ground_cands:
            cands = ground_cands
        # Keep top candidate doors per zone.
        zone_targets.append((zid, zloc, [lk for _, lk in cands[:6]]))
        for _, lk in cands[:6]:
            needed_cells.add(lk["cell_fid"])

    # Pass 2: collect NAVMs and compact solid interior REFRs ONLY for needed_cells!
    cell_navms = collections.defaultdict(list)
    cell_obs = collections.defaultdict(list)
    cur_cell_fid = 0

    def pass2(start, end, world):
        nonlocal cur_cell_fid
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", data, p + 8)
                if gtype == 1 and label != 0:
                    p += size
                    continue
                pass2(p + 24, p + size, label if gtype == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL" and world is None:
                cur_cell_fid = fid
            elif world is None and cur_cell_fid in needed_cells:
                if typ == b"NAVM" and not (flags & FLAG_DELETED):
                    for st, sv in subs(body(p, size, flags)):
                        if st == b"NVNM":
                            parsed = parse_nvnm_tris(fid, sv)
                            if parsed is not None:
                                cell_navms[cur_cell_fid].append(parsed)
                elif typ == b"REFR" and not (flags & (FLAG_DELETED | FLAG_DISABLED)):
                    buf = body(p, size, flags)
                    bfid, pos, sc = None, None, 1.0
                    for st, sv in subs(buf):
                        if st == b"NAME" and len(sv) >= 4:
                            bfid = struct.unpack_from("<I", sv)[0]
                        elif st == b"DATA" and len(sv) >= 24:
                            pos = struct.unpack_from("<6f", sv)
                        elif st == b"XSCL" and len(sv) >= 4:
                            sc = struct.unpack_from("<f", sv)[0]
                    if bfid in solid_bases and pos:
                        btyp, bedid, obnd = solid_bases[bfid]
                        if SKIP_PROP_RE.search(bedid):
                            p += 24 + size
                            continue
                        x0, y0, z0, x1, y1, z1 = obnd
                        hx = (x1 - x0) * 0.5 * sc
                        hy = (y1 - y0) * 0.5 * sc
                        hz = (z1 - z0) * sc
                        # Compact solid furniture/containers/props (<=96u half-size, >=32u tall);
                        # walls, pillars, and modular room kits are already cut out by NAVM border edges.
                        max_half = 120.0 if btyp in ("FURN", "CONT") else 96.0
                        if 12.0 <= max(hx, hy) <= max_half and hz >= 32.0:
                            hd = math.degrees(pos[5]) % 360.0
                            rx, ry = heading_right(hd)
                            ux, uy = heading_forward(hd)
                            ox = (x0 + x1) * 0.5 * sc
                            oy = (y0 + y1) * 0.5 * sc
                            cx = pos[0] + rx * ox + ux * oy
                            cy = pos[1] + ry * ox + uy * oy
                            cell_obs[cur_cell_fid].append(
                                (cx, cy, pos[2] + z0 * sc, pos[2] + z1 * sc, hx, hy, rx, ry, ux, uy)
                            )
            p += 24 + size

    pass2(first_rec, len(data), None)

    anchors_out = []
    used_cell_fids = set()
    failed_zones = []

    for zid, zloc, link_cands in zone_targets:
        picked = None
        for lk in link_cands:
            cfid = lk["cell_fid"]
            if cfid in used_cell_fids:
                continue
            navms = cell_navms.get(cfid, [])
            obs = cell_obs.get(cfid, [])
            sp = lk["spawn_pos"]
            dp = lk["int_door_pos"]
            spot = analyze_interior_lobby(sp[0], sp[1], sp[2], dp[0], dp[1], navms, obs)
            if spot is not None:
                picked = (lk, spot)
                break
        if picked is None:
            failed_zones.append(zid)
            continue
        lk, (px, py, pz, heading, clr) = picked
        used_cell_fids.add(lk["cell_fid"])
        loc_fid = lk["cell_xlcn"] if lk["cell_xlcn"] is not None else zloc
        anchors_out.append(
            {
                "id": f"{zid}_interior",
                "zoneId": zid,
                "cellEdid": lk["cell_edid"],
                "cellForm": f"0x{lk['cell_fid']:08X}",
                "locationForm": f"0x{loc_fid:08X}",
                "x": px,
                "y": py,
                "z": pz,
                "heading": heading,
                "clearRadius": clr,
            }
        )

    anchors_out.sort(key=lambda a: a["zoneId"])
    found_zones = {a["zoneId"] for a in anchors_out}
    for pz in PRIORITY_ZONES:
        assert pz in found_zones, f"Missing guaranteed interior anchor for priority zone: {pz}"

    payload = {"anchors": anchors_out}
    with open(out_path, "w", encoding="ascii", newline="\n") as fh:
        json.dump(payload, fh, indent=2, ensure_ascii=True)
        fh.write("\n")

    ge160 = sum(1 for a in anchors_out if a["clearRadius"] >= 160.0)
    print(
        f"Interior anchors: {len(anchors_out)} verified ({ge160} with clearRadius >= 160u; "
        f"{len(failed_zones)} cramped/skipped) written to {out_path}"
    )
    if failed_zones:
        print(f"  Cramped/no-lobby zones: {', '.join(failed_zones)}")
    for a in anchors_out:
        tag = "*" if a["zoneId"] in PRIORITY_ZONES else " "
        print(
            f" {tag} {a['zoneId']:20s} {a['cellEdid']:34s} {a['cellForm']} "
            f"pos=({a['x']:7.1f},{a['y']:7.1f},{a['z']:7.1f}) h={a['heading']:5.1f} clr={a['clearRadius']:5.1f}"
        )


if __name__ == "__main__":
    main()
