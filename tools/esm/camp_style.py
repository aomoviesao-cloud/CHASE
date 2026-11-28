"""Learns how Bethesda pitched its own camps in Fallout4.esm -> data/DPLC/camp_style.json.

Read like style.py does for the barriers: every bed (NPC bedrolls, sleeping bags, cots) and
every fire (camp fires, burning barrels, cooking fires) the game places, and what stands
round them in world.bin. Measured, not guessed:
  wallRow  beds against something solid outdoors: how far off it, head to it or along it,
           how far apart side by side;
  ring     small camps in the open (2-3 beds round a fire, nothing solid near the fire):
           how far from the fire, at what angle to it;
  rows     beds side by side indoors (wards, barracks): how far apart;
  fire     how far a fire stands from the beds of a wall camp, how often it is against
           something solid (a burning barrel by a wall), and which kind where.
Every number carries how many samples it came from.

usage: camp_style.py <Fallout4.esm> <world.bin> <out.json>
"""
import json
import math
import re
import struct
import sys
import zlib

from flags import WorldBin, subs

COMMONWEALTH = 0x3C


def turn(a, b):
    d = abs((a - b) % 360.0)
    return min(d, 360.0 - d)


def fold90(a):
    """An axis angle folded to 0..90 (0: the same line, 90: square to it)."""
    a = a % 180.0
    return min(a, 180.0 - a)


def bearing(a, b):
    return math.degrees(math.atan2(b[0] - a[0], b[1] - a[1])) % 360.0


def median(v):
    v = sorted(v)
    return v[len(v) // 2] if v else None


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p / 100.0))] if v else None


def main():
    esm, wbin, out = sys.argv[1:4]
    data = open(esm, "rb").read()

    def body(p, size, flags):
        b = data[p + 24 : p + 24 + size]
        return zlib.decompress(b[4:]) if flags & 0x40000 else b

    bases = {}
    refs = []  # (kind, base, pos, scale, world, cell)
    cur_cell = [0]

    def kind_of(ed):
        l = ed.lower()
        if "workshop" in l or "preview" in l:
            return None
        if re.search(r"campfire|cookingfire|cookingstove|groundpot", l):
            return "fire"
        if re.search(r"barrel01fire", l):
            return "barrelfire"
        if re.search(r"npcbed|sleepingbag|bedroll|cot01frame|wallcot", l):
            return "bed"
        return None

    def walk(s, e, world):
        p = s
        while p < e:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gt = struct.unpack_from("<Ii", data, p + 8)
                walk(p + 24, p + size, label if gt == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL":
                cur_cell[0] = fid
            elif typ in (b"FURN", b"STAT", b"MSTT", b"ACTI"):
                ed, ob = "", None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        ed = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND":
                        ob = struct.unpack_from("<6h", sv)
                k = kind_of(ed)
                if k and ob:
                    bases[fid] = (k, ed, ob)
            elif typ == b"REFR" and not flags & 0x20:
                b = body(p, size, flags)
                base, pos, sc = None, None, 1.0
                for st, sv in subs(b):
                    if st == b"NAME":
                        base = struct.unpack_from("<I", sv)[0]
                    elif st == b"DATA":
                        pos = struct.unpack_from("<6f", sv)
                    elif st == b"XSCL":
                        sc = struct.unpack_from("<f", sv)[0]
                if pos and base in bases:
                    refs.append((bases[base][0], base, pos, sc, world, cur_cell[0]))
            p += 24 + size

    walk(24 + struct.unpack_from("<I", data, 4)[0], len(data), None)
    W = WorldBin(wbin)

    def beds_of(world_test):
        out_b = []
        for k, base, pos, sc, world, cell in refs:
            if k != "bed" or not world_test(world):
                continue
            ob = bases[base][2]
            hd = math.degrees(pos[5]) % 360.0
            # a cot's frame and its mattress are one bed
            if any(math.hypot(pos[0] - q[0][0], pos[1] - q[0][1]) < 40 and q[2] == cell for q in out_b):
                continue
            length = max(ob[3] - ob[0], ob[4] - ob[1]) * sc
            # the bed's long axis: along local Y when its box is longer that way
            axis = hd if (ob[4] - ob[1]) >= (ob[3] - ob[0]) else hd + 90.0
            out_b.append((pos, axis % 360.0, cell, length))
        return out_b

    def fires_of(world_test):
        return [(k, pos, cell) for k, base, pos, sc, world, cell in refs if k in ("fire", "barrelfire") and world_test(world)]

    ext = lambda w: w == COMMONWEALTH
    inn = lambda w: w is None
    ext_beds, int_beds = beds_of(ext), beds_of(inn)
    ext_fires, int_fires = fires_of(ext), fires_of(inn)

    def nearest_solid(p, z, reach=500.0):
        """(edge distance, direction along the nearest face) of the nearest solid thing at
        bed height at least 120 long (a wall, a rock, a car), from world.bin."""
        best = None
        for idx in W._query_bucket(W.obs_grid, p[0], p[1], reach):
            ox, oy, oz0, ohx, ohy, oz1, ohd, k = W.obstacles[idx]
            if oz1 < z + 40 or oz0 > z + 120 or max(ohx, ohy) < 60:
                continue
            rx, ry = math.cos(math.radians(ohd)), -math.sin(math.radians(ohd))
            ux, uy = math.sin(math.radians(ohd)), math.cos(math.radians(ohd))
            dx, dy = p[0] - ox, p[1] - oy
            lx, ly = dx * rx + dy * ry, dx * ux + dy * uy
            ex, ey = max(0.0, abs(lx) - ohx), max(0.0, abs(ly) - ohy)
            d = math.hypot(ex, ey)
            if best is None or d < best[0]:
                # the face nearest: along local X when the bed is beyond the Y faces
                face = ohd + 90.0 if ey >= ex else ohd
                best = (d, face % 360.0)
        return best

    # ---- wall rows (outdoors)
    wall_beds = []
    for pos, axis, cell, length in ext_beds:
        ns = nearest_solid(pos, pos[2])
        if ns and ns[0] <= 60.0:
            wall_beds.append((pos, axis, ns))
    gaps = [b[2][0] for b in wall_beds]
    rel = [fold90(b[1] - b[2][1]) for b in wall_beds]
    head_to_wall = sum(1 for a in rel if a >= 60.0)
    along = sum(1 for a in rel if a <= 30.0)
    spacing = []
    for i, (p, axis, ns) in enumerate(wall_beds):
        best = None
        for j, (q, ax2, _) in enumerate(wall_beds):
            if i == j:
                continue
            d = math.hypot(q[0] - p[0], q[1] - p[1])
            if 40.0 < d < 400.0 and fold90(axis - ax2) <= 20.0 and (best is None or d < best):
                best = d
        if best:
            spacing.append(best)

    # ---- rings in the open (2-3 beds round a fire with nothing solid by the fire)
    ring_r, ring_ang, ring_n = [], [], 0
    for k, f, cell in ext_fires:
        if k != "fire":
            continue
        near = [(pos, axis) for pos, axis, c, l in ext_beds if math.hypot(pos[0] - f[0], pos[1] - f[1]) < 450 and abs(pos[2] - f[2]) < 150]
        if not 2 <= len(near) <= 3:
            continue
        ns = nearest_solid(f, f[2], 400.0)
        if ns and ns[0] < 150.0:
            continue
        ring_n += 1
        for pos, axis in near:
            ring_r.append(math.hypot(pos[0] - f[0], pos[1] - f[1]))
            ring_ang.append(fold90(axis - bearing(pos, f)))

    # ---- rows indoors (side by side, parallel, the same cell)
    rows = []
    for i, (p, axis, cell, l) in enumerate(int_beds):
        best = None
        for j, (q, ax2, c2, l2) in enumerate(int_beds):
            if i == j or c2 != cell:
                continue
            d = math.hypot(q[0] - p[0], q[1] - p[1])
            if 40.0 < d < 300.0 and fold90(axis - ax2) <= 15.0 and abs(q[2] - p[2]) < 60 and (best is None or d < best):
                best = d
        if best:
            rows.append(best)

    # ---- fires
    fire_to_bed, fire_by_wall, kinds_open, kinds_wall = [], 0, {}, {}
    for k, f, cell in ext_fires:
        ns = nearest_solid(f, f[2], 400.0)
        by_wall = bool(ns and ns[0] < 80.0)
        fire_by_wall += 1 if by_wall else 0
        (kinds_wall if by_wall else kinds_open)[k] = (kinds_wall if by_wall else kinds_open).get(k, 0) + 1
    for pos, axis, ns in wall_beds:
        d = min((math.hypot(f[0] - pos[0], f[1] - pos[1]) for k, f, c in ext_fires if abs(f[2] - pos[2]) < 150), default=None)
        if d is not None and d < 900.0:
            fire_to_bed.append(d)

    style = {
        "source": "Fallout4.esm beds and fires with world.bin round them (tools/esm/camp_style.py)",
        "wallRow": {
            "samples": len(wall_beds),
            "gap": round(median(gaps) or 10.0, 1),
            "headToWallShare": round(head_to_wall / max(1, head_to_wall + along), 2),
            "spacing": round(median(spacing) or 130.0, 1),
            "spacingSamples": len(spacing),
        },
        "ring": {
            "camps": ring_n,
            "samples": len(ring_r),
            "radius": round(median(ring_r) or 220.0, 1),
            "radiusLow": round(pct(ring_r, 25) or 180.0, 1),
            "radiusHigh": round(pct(ring_r, 75) or 280.0, 1),
            "angleToFire": round(median(ring_ang) or 45.0, 1),
        },
        "rows": {
            "samples": len(rows),
            "spacing": round(median(rows) or 110.0, 1),
        },
        "fire": {
            "samples": len(ext_fires),
            "byWallShare": round(fire_by_wall / max(1, len(ext_fires)), 2),
            "toBeds": round(median(fire_to_bed) or 350.0, 1),
            "toBedsSamples": len(fire_to_bed),
            "kindsByWall": kinds_wall,
            "kindsInTheOpen": kinds_open,
        },
    }
    with open(out, "w", encoding="ascii", newline="\n") as fh:
        fh.write(json.dumps(style, indent=2) + "\n")
    print(json.dumps(style, indent=2))


if __name__ == "__main__":
    main()
