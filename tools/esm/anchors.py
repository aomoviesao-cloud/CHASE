"""Extracts primary exterior Load Door anchors per site and zone from Fallout4.esm.

Scans Commonwealth exterior cells (worldspace 0x0000003C) for active exterior Load Doors
(REFR records with an XTEL teleport destination subrecord, excluding Deleted 0x20 and
InitiallyDisabled 0x800). Resolves each door's outward-facing normal heading (game degrees
clockwise from North, matching DPLC headingRight/headingForward) by pairing it with the
linked interior door's back-link XTEL marker and the door base form's OBND axes.

Writes compact plain ASCII JSON:
  {"anchors": {"<id>": {"x": 0.0, "y": 0.0, "z": 0.0, "facing": 0.0, "kind": "door"}}}

usage: anchors.py <Fallout4.esm> <sites.json> <zones.json> <out.json> [radius=2200]
"""
import json
import math
import struct
import sys
import zlib

if len(sys.argv) not in (5, 6):
    sys.stderr.write(
        "usage: anchors.py <Fallout4.esm> <sites.json> <zones.json> <out.json> [radius=2200]\n"
    )
    sys.exit(2)

esm_path, sites_path, zones_path, out_path = sys.argv[1:5]
radius = float(sys.argv[5]) if len(sys.argv) == 6 else 2200.0
data = open(esm_path, "rb").read()

COMMONWEALTH = 0x0000003C
FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000
HATCH_WORDS = ("trapdoor", "hatch", "manhole", "cellar")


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


def body(p, size, flags):
    b = data[p + 24 : p + 24 + size]
    return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b


def ang_dist(a, b):
    d = abs((a - b + 180.0) % 360.0 - 180.0)
    return d


def heading_right(deg):
    r = math.radians(deg)
    return math.cos(r), -math.sin(r)


def heading_forward(deg):
    r = math.radians(deg)
    return math.sin(r), math.cos(r)


# Pass over Fallout4.esm: DOOR base forms, LCTN parents, CELL metadata, and all XTEL REFRs.
doors_base = {}    # base_fid -> (edid, obnd)
lctn_parent = {}   # lctn_fid -> parent_lctn_fid
ext_doors = []     # (fid, base_fid, pos6, scale, dest_fid, has_xesp, ext_xlcn)
back_xtels = {}    # dest_fid -> list of (src_fid, src_cell_edid, src_cell_xlcn, exit_pos6)

cur_cell_edid = ""
cur_cell_xlcn = None


def walk(start, end, world):
    global cur_cell_edid, cur_cell_xlcn
    p = start
    while p < end:
        typ = data[p : p + 4]
        size = struct.unpack_from("<I", data, p + 4)[0]
        if typ == b"GRUP":
            label, gtype = struct.unpack_from("<Ii", data, p + 8)
            walk(p + 24, p + size, label if gtype == 1 else world)
            p += size
            continue
        flags, fid = struct.unpack_from("<II", data, p + 8)
        if typ == b"DOOR":
            edid = ""
            obnd = None
            for st, sv in subs(body(p, size, flags)):
                if st == b"EDID":
                    edid = sv.rstrip(b"\0").decode("latin1")
                elif st == b"OBND" and len(sv) >= 12:
                    obnd = struct.unpack_from("<6h", sv)
            doors_base[fid] = (edid, obnd)
        elif typ == b"LCTN":
            for st, sv in subs(body(p, size, flags)):
                if st == b"PNAM" and len(sv) >= 4:
                    lctn_parent[fid] = struct.unpack_from("<I", sv)[0]
                    break
        elif typ == b"CELL":
            cur_cell_edid = ""
            cur_cell_xlcn = None
            for st, sv in subs(body(p, size, flags)):
                if st == b"EDID":
                    cur_cell_edid = sv.rstrip(b"\0").decode("latin1")
                elif st == b"XLCN" and len(sv) >= 4:
                    cur_cell_xlcn = struct.unpack_from("<I", sv)[0]
        elif typ == b"REFR" and not (flags & FLAG_DELETED):
            buf = body(p, size, flags)
            if b"XTEL" in buf:
                base_fid = None
                pos = None
                scale = 1.0
                has_xesp = False
                xtel = None
                for st, sv in subs(buf):
                    if st == b"NAME" and len(sv) >= 4:
                        base_fid = struct.unpack_from("<I", sv)[0]
                    elif st == b"DATA" and len(sv) >= 24:
                        pos = struct.unpack_from("<6f", sv)
                    elif st == b"XSCL" and len(sv) >= 4:
                        scale = struct.unpack_from("<f", sv)[0]
                    elif st == b"XESP":
                        has_xesp = True
                    elif st == b"XTEL" and len(sv) >= 32:
                        dest_fid = struct.unpack_from("<I", sv, 0)[0]
                        dpos = struct.unpack_from("<6f", sv, 4)
                        xtel = (dest_fid, dpos)
                if xtel is not None:
                    dest_fid, dpos = xtel
                    back_xtels.setdefault(dest_fid, []).append(
                        (fid, cur_cell_edid, cur_cell_xlcn, dpos)
                    )
                    if (
                        world == COMMONWEALTH
                        and pos is not None
                        and base_fid is not None
                        and not (flags & FLAG_DISABLED)
                    ):
                        ext_doors.append(
                            (fid, base_fid, pos, scale, dest_fid, has_xesp, cur_cell_xlcn)
                        )
        p += 24 + size


first_rec = 24 + struct.unpack_from("<I", data, 4)[0]
walk(first_rec, len(data), None)


def is_hatch(edid):
    low = edid.lower()
    return any(w in low for w in HATCH_WORDS)


def outward_heading(pos, scale, obnd, edid, back_list):
    # In FO4 ESM, REFR DATA rotZ (radians) maps directly to DPLC game heading
    # (degrees clockwise from North): heading = (rotZ * 180 / pi) mod 360.
    door_h = math.degrees(pos[5]) % 360.0
    ref_h = None
    if back_list:
        exit_pos = back_list[0][3]
        ref_h = math.degrees(exit_pos[5]) % 360.0
    if obnd is not None and not is_hatch(edid):
        dx = obnd[3] - obnd[0]
        dy = obnd[4] - obnd[1]
        if min(dx, dy) > 0 and max(dx, dy) >= 2 * min(dx, dy):
            if dx > dy:
                normals = (door_h, (door_h + 180.0) % 360.0)
            else:
                normals = ((door_h + 90.0) % 360.0, (door_h + 270.0) % 360.0)
            if ref_h is not None:
                best = min(normals, key=lambda n: ang_dist(n, ref_h))
                return best
            if back_list:
                exit_pos = back_list[0][3]
                ox = (obnd[0] + obnd[3]) * 0.5 * scale
                oy = (obnd[1] + obnd[4]) * 0.5 * scale
                rx, ry = heading_right(door_h)
                fx, fy = heading_forward(door_h)
                px = pos[0] + rx * ox + fx * oy
                py = pos[1] + ry * ox + fy * oy
                bear = math.degrees(math.atan2(exit_pos[0] - px, exit_pos[1] - py)) % 360.0
                return min(normals, key=lambda n: ang_dist(n, bear))
    if ref_h is not None:
        return ref_h
    return door_h


def lctn_matches(door_lctn, target_lctn):
    if door_lctn is None or target_lctn is None:
        return False
    cur = door_lctn
    for _ in range(4):
        if cur == target_lctn:
            return True
        cur = lctn_parent.get(cur)
        if cur is None:
            break
    return False


# Pre-process usable exterior Load Doors.
usable_doors = []
for fid, base_fid, pos, scale, dest_fid, has_xesp, ext_xlcn in ext_doors:
    edid, obnd = doors_base.get(base_fid, ("", None))
    low = edid.lower()
    if "vertibird" in low:
        continue
    backs = back_xtels.get(fid, [])
    dest_cell = backs[0][1] if backs else ""
    dest_xlcn = backs[0][2] if backs else None
    if dest_cell.upper() == "CTEST":
        continue
    facing = outward_heading(pos, scale, obnd, edid, backs)
    usable_doors.append(
        {
            "fid": fid,
            "edid": edid,
            "x": pos[0],
            "y": pos[1],
            "z": pos[2],
            "facing": facing,
            "hatch": is_hatch(edid),
            "xesp": has_xesp,
            "ext_xlcn": ext_xlcn,
            "dest_xlcn": dest_xlcn,
            "dest_cell": dest_cell,
        }
    )

sites = json.loads(strip_comments(open(sites_path, encoding="utf-8").read()))["sites"]
zones = json.loads(strip_comments(open(zones_path, encoding="utf-8").read()))["zones"]

# Index sites by location so distant sites do not claim another site's own building door.
sites_by_lctn = {}
for s in sites:
    sloc = parse_form_id(s.get("location"))
    if sloc is not None:
        sites_by_lctn.setdefault(sloc, []).append((s["id"], s["pos"][0], s["pos"][1]))


def pick_primary_door(tx, ty, tz, tloc):
    cands = []
    for d in usable_doors:
        dist = math.hypot(d["x"] - tx, d["y"] - ty)
        if dist > radius:
            continue
        dest_lctn = d["dest_xlcn"]
        same_loc = lctn_matches(dest_lctn, tloc) or lctn_matches(d["ext_xlcn"], tloc)
        # Skip doors whose interior cell explicitly belongs to another site that is closer.
        if dest_lctn is not None and not same_loc and dest_lctn in sites_by_lctn:
            site_dist = min(
                math.hypot(d["x"] - ox, d["y"] - oy)
                for _, ox, oy in sites_by_lctn[dest_lctn]
            )
            if site_dist + 1.0 < dist:
                continue
        elevated = 1 if (tz is not None and d["z"] > tz + 300.0) else 0
        key = (
            elevated,
            1 if d["hatch"] else 0,
            1 if d["xesp"] else 0,
            0 if (tloc is not None and same_loc) else 1,
            dist,
        )
        cands.append((key, dist, d))
    if not cands:
        return None
    cands.sort(key=lambda item: item[0])
    return cands[0][2]


def format_anchor(d):
    facing = round(d["facing"] % 360.0, 1)
    if facing >= 360.0:
        facing = 0.0
    return {
        "x": round(d["x"], 1),
        "y": round(d["y"], 1),
        "z": round(d["z"], 1),
        "facing": facing,
        "kind": "door",
    }


anchors = {}
site_hits = 0
for s in sites:
    sid = s["id"]
    tx, ty = s["pos"][0], s["pos"][1]
    tz = s.get("z")
    tloc = parse_form_id(s.get("location"))
    door = pick_primary_door(tx, ty, tz, tloc)
    if door is not None:
        anchors[sid] = format_anchor(door)
        site_hits += 1

# Match zones to nearest site within 50 units to inherit reference Z and location when omitted.
zone_hits = 0
zone_added = 0
for z in zones:
    zid = z["id"]
    tx, ty = z["center"][0], z["center"][1]
    tloc = parse_form_id(z.get("location"))
    tz = None
    for s in sites:
        if math.hypot(s["pos"][0] - tx, s["pos"][1] - ty) <= 50.0:
            tz = s.get("z")
            if tloc is None:
                tloc = parse_form_id(s.get("location"))
            break
    door = pick_primary_door(tx, ty, tz, tloc)
    if door is not None:
        zone_hits += 1
        if zid not in anchors:
            anchors[zid] = format_anchor(door)
            zone_added += 1

ordered = {"anchors": {k: anchors[k] for k in sorted(anchors)}}
with open(out_path, "w", encoding="ascii", newline="\n") as fh:
    json.dump(ordered, fh, separators=(",", ":"))
    fh.write("\n")

print(
    f"Anchors: {len(usable_doors)} exterior load doors in 0x3C; "
    f"{site_hits}/{len(sites)} sites, {zone_hits}/{len(zones)} zones "
    f"({zone_added} zone-only IDs), {len(anchors)} total written to {out_path}"
)
for check in (
    "faneuil_hall",
    "mass_bay",
    "mass_bay_medical_center",
    "drumlin_diner",
    "national_guard",
    "national_guard_training_yard",
    "boston_common",
    "park_street",
    "park_street_station",
    "corvega",
    "concord",
):
    print(f"  {check:30s}: {anchors.get(check)}")
