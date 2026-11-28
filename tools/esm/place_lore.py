"""What each place was, who lived there, where they slept and what they used, from Fallout4.esm.

For every site in sites.json that has a Location:
  - lore: the Location's own keywords (Bethesda tagged them): LocSet* (what it was: Military,
    Hospital, Factory, Ship, Office...), LocEnc* (who lives there: Raiders, Gunners,
    SuperMutants...), LocType* (Settlement, Dungeon...); a Location without them takes its
    parent's;
  - beds: every bed Bethesda placed for the people there (sleep furniture in its interior
    cells, or outdoors in its cells / round it): how many inside, outside, outside under a roof
    (world.bin: something solid over it), and the interior ones with their cell and place;
  - kit: the things its people used, by the camp's roles (beds, tables, crates, barriers,
    seats, lights): the base forms placed there most, with their bounds. Containers are left
    out (a copy would carry loot).
Also the share of beds inside for each kind of place (LocSet + LocEnc), for places with no beds
of their own.

usage: place_lore.py <Fallout4.esm> <sites.json> <world.bin> <out.json>
"""
import json
import math
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from flags import WorldBin, parse_form_id, strip_comments, subs  # noqa: E402

COMMONWEALTH = 0x0000003C
FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000
FLAG_INTERIOR_CELL = 0x0001  # CELL DATA flags

EXTERIOR_REACH = 2200.0  # outdoor refs this close to a site are its people's
MAX_KIT_PER_ROLE = 3
MAX_INTERIOR_BEDS = 24
FORBIDDEN_FORMS = {0x000E0F8C, 0x0017FE26, 0x0017FE2C, 0x0017FE47, 0x0017FE37, 0x0017FE3A}

BASE_TYPES = (b"STAT", b"FURN", b"MSTT", b"LIGH", b"SCOL")


def has(e, words):
    return any(w in e for w in words)


def sleeps_here(typ, edid):
    """Sleep furniture of any kind, the invisible ground markers too: where people slept."""
    e = edid.lower()
    return typ == b"FURN" and "sleep" in e and has(e, ("bed", "mattress", "sleepingbag", "bedroll", "cot"))


def role_of(typ, edid, box):
    """The camp role a base form can stand in for (something seen, not a marker), or None."""
    e = edid.lower()
    if has(e, ("workshop", "test", "child", "vault", "dlc", "vertibird", "powerarmor", "broken", "destroyed",
               "debris", "pile", "burnt", "rubble", "decal", "dead", "_lod", "lod0", "dest", "ground",
               "candle")) or e.startswith(("default", "sm")):
        return None
    w = max(box[3] - box[0], box[4] - box[1])
    d = min(box[3] - box[0], box[4] - box[1])
    h = box[5] - box[2]
    if typ == b"FURN":
        if has(e, ("bed", "mattress", "sleepingbag", "bedroll", "cot")) and "sleep" in e and not has(e, ("bunk",)):
            return "bed" if 60 <= w <= 260 and h <= 120 else None
        if "sit" in e and has(e, ("chair", "stool", "bench", "couch", "seat")):
            return "seat" if w <= 220 else None
        return None
    if typ == b"LIGH" or typ in (b"STAT", b"MSTT"):
        if has(e, ("lantern", "oillamp", "candle")) and not has(e, ("post", "street", "off")):
            return "light" if w <= 70 and h <= 90 else None
    if typ not in (b"STAT", b"MSTT", b"SCOL"):
        return None
    if has(e, ("sandbag", "barricade", "barrier", "jersey")) and not has(e, ("sign", "tape")):
        return "barrier" if 60 <= w <= 420 and 30 <= h <= 260 else None
    if has(e, ("table", "desk")) and not has(e, ("tablet", "lamp", "fan", "radio", "workbench", "chem",
                                               "terminal", "saw", "pool", "clutter", "top", "leg")):
        return "table" if 60 <= w <= 280 and 50 <= h <= 120 and d >= 35 else None
    if has(e, ("crate", "footlocker", "pallet", "ammobox", "woodbox", "metalbox", "barrel")) and not has(
        e, ("fire", "tank", "flammable", "mailbox", "jukebox", "fusebox", "boxcar", "toxic", "nuka", "rad", "glow", "oil")
    ):
        return "crate" if 25 <= w <= 170 and h <= 160 else None
    return None


def main():
    if len(sys.argv) != 5:
        sys.stderr.write(__doc__)
        sys.exit(2)
    esm_path, sites_path, world_path, out_path = sys.argv[1:5]
    data = open(esm_path, "rb").read()
    sites = json.loads(strip_comments(open(sites_path, encoding="utf-8").read()))["sites"]
    world = WorldBin(world_path)

    def body(p, size, flags):
        b = data[p + 24 : p + 24 + size]
        return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b

    kywd = {}
    lctn = {}  # fid -> {"edid", "kw": [fid], "parent"}
    bases = {}  # fid -> (typ, edid, box, role)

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
            if typ == b"KYWD":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        kywd[fid] = sv.rstrip(b"\0").decode("latin1")
                        break
            elif typ == b"LCTN":
                rec = {"edid": "", "kw": [], "parent": None}
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        rec["edid"] = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"KWDA":
                        rec["kw"] = list(struct.unpack_from(f"<{len(sv) // 4}I", sv))
                    elif st == b"PNAM" and len(sv) >= 4:
                        rec["parent"] = struct.unpack_from("<I", sv)[0]
                lctn[fid] = rec
            elif typ in BASE_TYPES:
                edid, box = "", None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        box = struct.unpack_from("<6h", sv)
                if box is not None and fid not in FORBIDDEN_FORMS:
                    bases[fid] = (typ, edid, box, role_of(typ, edid, box), sleeps_here(typ, edid))
            p += 24 + size

    first = 24 + struct.unpack_from("<I", data, 4)[0]
    pass1(first, len(data))

    def tags_of(loc):
        """LocSet / LocEnc / LocType words of a Location (its parent's when it has none)."""
        out = {"set": set(), "enc": set(), "type": set()}
        cur, depth = loc, 0
        while cur in lctn and depth < 4:
            for k in lctn[cur]["kw"]:
                name = kywd.get(k, "")
                for pre, key in (("LocSet", "set"), ("LocEnc", "enc"), ("LocType", "type")):
                    if name.startswith(pre):
                        out[key].add(name[len(pre):])
            if out["set"] or out["enc"]:
                break
            cur, depth = lctn[cur]["parent"], depth + 1
        return {k: sorted(v) for k, v in out.items()}

    site_by_loc = {}
    for s in sites:
        loc = parse_form_id(s.get("location"))
        if loc is not None:
            site_by_loc.setdefault(loc, s["id"])

    def site_of_loc(loc):
        cur = loc
        for _ in range(6):
            if cur is None:
                return None
            if cur in site_by_loc:
                return site_by_loc[cur]
            cur = lctn.get(cur, {}).get("parent")
        return None

    located = [s for s in sites if parse_form_id(s.get("location")) is not None]
    grid = {}
    for s in located:
        grid.setdefault((math.floor(s["pos"][0] / 4096), math.floor(s["pos"][1] / 4096)), []).append(s)

    def nearest_site(x, y):
        best, bd = None, EXTERIOR_REACH
        cx, cy = math.floor(x / 4096), math.floor(y / 4096)
        for gx in (cx - 1, cx, cx + 1):
            for gy in (cy - 1, cy, cy + 1):
                for s in grid.get((gx, gy), ()):
                    d = math.hypot(s["pos"][0] - x, s["pos"][1] - y)
                    if d < bd:
                        best, bd = s["id"], d
        return best

    def covered(x, y, z):
        for idx in world._query_bucket(world.obs_grid, x, y, 32.0):
            ox, oy, oz0, ohx, ohy, oz1, ohd, _ = world.obstacles[idx]
            if not (z + 110.0 <= oz0 <= z + 700.0):
                continue
            r = math.radians(ohd)
            rx, ry = math.cos(r), -math.sin(r)
            ux, uy = math.sin(r), math.cos(r)
            dx, dy = x - ox, y - oy
            if abs(dx * rx + dy * ry) <= ohx and abs(dx * ux + dy * uy) <= ohy:
                return True
        return False

    places = {}
    with_interior = set()

    def place(sid):
        if sid not in places:
            places[sid] = {"bedsIn": 0, "bedsOut": 0, "bedsCovered": 0, "kit": {}, "interiorBeds": []}
        return places[sid]

    cell = {"fid": 0, "interior": False, "loc": None}

    def pass2(start, end, wrld):
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", data, p + 8)
                pass2(p + 24, p + size, label if gtype == 1 else wrld)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL":
                cell["fid"], cell["interior"], cell["loc"] = fid, False, None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"DATA" and len(sv) >= 1:
                        cell["interior"] = bool(sv[0] & FLAG_INTERIOR_CELL)
                    elif st == b"XLCN" and len(sv) >= 4:
                        cell["loc"] = struct.unpack_from("<I", sv)[0]
            elif typ == b"REFR" and not flags & (FLAG_DELETED | FLAG_DISABLED):
                base, pos = None, None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"NAME" and len(sv) >= 4:
                        base = struct.unpack_from("<I", sv)[0]
                    elif st == b"DATA" and len(sv) >= 24:
                        pos = struct.unpack_from("<6f", sv)
                info = bases.get(base)
                if info is None or (info[3] is None and not info[4]) or pos is None:
                    p += 24 + size
                    continue
                inside = cell["interior"] and wrld is None
                if inside:
                    sid = site_of_loc(cell["loc"])
                    if sid:
                        with_interior.add(sid)
                elif wrld == COMMONWEALTH:
                    sid = site_of_loc(cell["loc"]) or nearest_site(pos[0], pos[1])
                else:
                    sid = None
                if sid:
                    pl = place(sid)
                    role = info[3]
                    if role:
                        pl["kit"].setdefault(role, {}).setdefault(base, 0)
                        pl["kit"][role][base] += 1
                    if info[4]:
                        if inside:
                            pl["bedsIn"] += 1
                            pl["interiorBeds"].append(
                                [f"0x{cell['fid']:08X}", round(pos[0], 1), round(pos[1], 1), round(pos[2], 1),
                                 round(math.degrees(pos[5]) % 360.0, 1), f"0x{base:08X}"]
                            )
                        else:
                            pl["bedsOut"] += 1
                            if covered(pos[0], pos[1], pos[2]):
                                pl["bedsCovered"] += 1
            p += 24 + size

    pass2(first, len(data), None)

    out_places = {}
    used_forms = set()
    groups = {}
    for s in located:
        sid = s["id"]
        tags = tags_of(parse_form_id(s["location"]))
        pl = places.get(sid, {"bedsIn": 0, "bedsOut": 0, "bedsCovered": 0, "kit": {}, "interiorBeds": []})
        kit = {}
        for role, counts in sorted(pl["kit"].items()):
            top = sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))[:MAX_KIT_PER_ROLE]
            kit[role] = [[f"0x{f:08X}", n] for f, n in top]
            used_forms.update(f for f, _ in top)
        beds = sorted(pl["interiorBeds"])[:MAX_INTERIOR_BEDS]
        if not (tags["set"] or tags["enc"] or tags["type"] or kit or sid in with_interior):
            continue
        out_places[sid] = {
            "set": tags["set"], "enc": tags["enc"], "type": tags["type"],
            "interior": sid in with_interior,
            "bedsIn": pl["bedsIn"], "bedsOut": pl["bedsOut"], "bedsCovered": pl["bedsCovered"],
            "kit": kit, "interiorBeds": beds,
        }
        if pl["bedsIn"] + pl["bedsOut"]:
            key = "+".join(tags["set"][:1] + tags["enc"][:1]) or "none"
            g = groups.setdefault(key, [0, 0])
            g[0] += pl["bedsIn"]
            g[1] += pl["bedsOut"]

    payload = {
        "places": out_places,
        "groups": {k: {"inside": round(v[0] / (v[0] + v[1]), 3), "beds": v[0] + v[1]} for k, v in sorted(groups.items())},
        "bounds": {f"0x{f:08X}": [*bases[f][2], bases[f][1]] for f in sorted(used_forms)},
    }
    text = json.dumps(payload, indent=1, ensure_ascii=True)
    with open(out_path, "w", encoding="ascii", newline="\n") as fh:
        fh.write("// Written by tools/esm/place_lore.py from Fallout4.esm; do not edit by hand.\n" + text + "\n")

    n_in = sum(p["bedsIn"] for p in out_places.values())
    n_out = sum(p["bedsOut"] for p in out_places.values())
    n_cov = sum(p["bedsCovered"] for p in out_places.values())
    print(f"{len(out_places)} places with lore or kit; beds inside {n_in}, outside {n_out} "
          f"(under a roof {n_cov}); {len(used_forms)} kit forms")
    print("inside share by kind of place:")
    for k, v in sorted(payload["groups"].items(), key=lambda kv: -kv[1]["beds"])[:25]:
        print(f"  {k:28s} {v['inside']:5.2f} of {v['beds']}")
    for sid in ("back_street_apparel", "cambridge_police_station", "corvega_assembly_plant", "uss_riptide",
                "milton_general_hospital", "national_guard_training_yard", "abernathy_farm", "faneuil_hall",
                "gunners_plaza"):
        p = out_places.get(sid)
        if p:
            kit = {r: [bases[int(f, 16)][1] for f, _ in v] for r, v in p["kit"].items()}
            print(f"  {sid}: set={p['set']} enc={p['enc']} type={p['type']} in={p['bedsIn']} out={p['bedsOut']} "
                  f"covered={p['bedsCovered']} kit={kit}")


if __name__ == "__main__":
    main()
