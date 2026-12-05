"""The insides of the places, for the Places page's 3D view (data/DPLC/interiors.json).

Per site: its exterior load doors (where the door stands outside, which way it faces, the
interior cell it leads to and where one comes out inside) and, per interior cell of the site
(the cells its doors lead to, the cells its restore.json things are in), the cell's name, the
box round its references and its precombined meshes: Bethesda combined each cell's static
architecture into a few .nif files in Fallout4 - MeshesExtra.ba2 (Meshes\\Precombined\\
<cell form id>_<hash>_OC.nif); loaded together they are the rooms as they stand.

usage: interiors.py <Fallout 4 Data folder> <data/DPLC folder> [door reach=1600]
"""
import json
import math
import os
import struct
import sys
import zlib

FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000
COMMONWEALTH = 0x0000003C
OUT_NEAR = 2500.0   # a place's own ground, in full detail
OUT_FAR = 9000.0    # the land and buildings round it, from the game's LOD


def strip_comments(text):
    return "\n".join(line for line in text.split("\n") if not line.lstrip().startswith("//"))


def form_of(spec):
    if not spec or "|" not in spec:
        return None
    try:
        return int(spec.split("|", 1)[1], 16)
    except ValueError:
        return None


def subs(buf):
    i, n = 0, len(buf)
    while i + 6 <= n:
        t = buf[i:i + 4]
        sz = struct.unpack_from("<H", buf, i + 4)[0]
        if t == b"XXXX" and sz == 4 and i + 10 <= n:
            ext = struct.unpack_from("<I", buf, i + 6)[0]
            i += 10
            yield buf[i:i + 4], buf[i + 6:i + 6 + ext]
            i += 6 + ext
            continue
        yield t, buf[i + 6:i + 6 + sz]
        i += 6 + sz


def precombined_names(data_dir):
    """{cell form id: [mesh paths]} from the archive's name table."""
    out = {}
    for name in ("Fallout4 - MeshesExtra.ba2", "Fallout4 - Meshes.ba2"):
        path = os.path.join(data_dir, name)
        if not os.path.exists(path):
            continue
        with open(path, "rb") as f:
            magic, _, kind, count, names_at = struct.unpack("<4sI4sIQ", f.read(24))
            if magic != b"BTDX":
                continue
            f.seek(names_at)
            for _ in range(count):
                n = struct.unpack("<H", f.read(2))[0]
                s = f.read(n).decode("latin1")
                low = s.lower()
                # the combined geometry (_OC); <cell>_Physics.nif is the cell's collision
                if not low.startswith("meshes\\precombined\\") or not low.endswith("_oc.nif"):
                    continue
                stem = low.rsplit("\\", 1)[1]
                try:
                    cell = int(stem.split("_", 1)[0], 16)
                except ValueError:
                    continue
                out.setdefault(cell, []).append(s[len("meshes\\"):])
    return out


def main():
    data_dir, dplc = sys.argv[1], sys.argv[2]
    reach = float(sys.argv[3]) if len(sys.argv) > 3 else 1600.0
    esm = open(os.path.join(data_dir, "Fallout4.esm"), "rb").read()

    def body(p, size, flags):
        b = esm[p + 24:p + 24 + size]
        return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b

    cells = {}        # cell fid -> {"edid", "name", "interior", "xlcn", "box": [x0,y0,z0,x1,y1,z1]}
    ref_cell = {}     # door ref fid -> cell fid
    doors = []        # (fid, cell, pos6, dest_ref, dest_pos6, disabled)
    lctn_parent = {}
    state = {"cell": None}

    def walk(start, end, world):
        p = start
        while p < end:
            typ = esm[p:p + 4]
            size = struct.unpack_from("<I", esm, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", esm, p + 8)
                walk(p + 24, p + size, label if gtype == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", esm, p + 8)
            if typ == b"LCTN":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"PNAM" and len(sv) >= 4:
                        lctn_parent[fid] = struct.unpack_from("<I", sv)[0]
            elif typ == b"CELL":
                c = {"edid": "", "name": "", "interior": False, "xlcn": None, "box": None, "world": world}
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        c["edid"] = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"DATA" and len(sv) >= 1:
                        c["interior"] = bool(sv[0] & 0x1)
                    elif st == b"XLCN" and len(sv) >= 4:
                        c["xlcn"] = struct.unpack_from("<I", sv)[0]
                    elif st == b"XCLC" and len(sv) >= 8:
                        c["grid"] = struct.unpack_from("<ii", sv)
                cells[fid] = c
                state["cell"] = fid
            elif typ in (b"REFR", b"ACHR") and not (flags & FLAG_DELETED):
                cell = state["cell"]
                buf = body(p, size, flags)
                pos = None
                xtel = None
                for st, sv in subs(buf):
                    if st == b"DATA" and len(sv) >= 24:
                        pos = struct.unpack_from("<6f", sv)
                    elif st == b"XTEL" and len(sv) >= 28:
                        xtel = (struct.unpack_from("<I", sv)[0], struct.unpack_from("<6f", sv, 4))
                c = cells.get(cell)
                if c is not None and c["interior"] and pos is not None and typ == b"REFR":
                    b = c["box"]
                    if b is None:
                        c["box"] = [pos[0], pos[1], pos[2], pos[0], pos[1], pos[2]]
                    else:
                        for k in range(3):
                            b[k] = min(b[k], pos[k])
                            b[k + 3] = max(b[k + 3], pos[k])
                if xtel is not None and pos is not None:
                    ref_cell[fid] = cell
                    doors.append((fid, cell, pos, xtel[0], xtel[1], bool(flags & FLAG_DISABLED)))
            p += 24 + size

    walk(24 + struct.unpack_from("<I", esm, 4)[0], len(esm), None)

    # cell names (FULL is localized in Fallout4.esm: the strings table is not read here; the
    # EDID stands in, spaced out)
    def pretty(edid):
        out = ""
        for i, ch in enumerate(edid):
            if i and ch.isupper() and (edid[i - 1].islower() or edid[i - 1].isdigit()):
                out += " "
            out += ch
        return out.replace("_", " ").strip()

    pre = precombined_names(data_dir)
    sites = json.loads(strip_comments(open(os.path.join(dplc, "sites.json"), encoding="utf-8").read()))["sites"]
    restore = json.loads(open(os.path.join(dplc, "restore.json"), encoding="utf-8").read())
    item_cells = {}
    for rows in restore.values():
        if not isinstance(rows, list):
            continue
        for r in rows:
            if isinstance(r, dict) and r.get("interior") and r.get("siteId"):
                cf = int(str(r.get("cellForm", "0")), 16)
                if cf:
                    item_cells.setdefault(r["siteId"], set()).add(cf)

    def in_lctn(loc, target):
        for _ in range(5):
            if loc is None:
                return False
            if loc == target:
                return True
            loc = lctn_parent.get(loc)
        return False

    ext_doors = []
    for fid, cell, pos, dest, dpos, disabled in doors:
        c = cells.get(cell)
        if disabled or c is None or c["interior"] or c["world"] != COMMONWEALTH:
            continue
        inner = ref_cell.get(dest)
        ic = cells.get(inner)
        if ic is None or not ic["interior"]:
            continue
        ext_doors.append((fid, pos, inner, dpos, ic))

    # the Commonwealth's exterior cells by grid, for a place's outside
    ext_grid = {}
    for fid, c in cells.items():
        if not c["interior"] and c["world"] == COMMONWEALTH and c.get("grid") is not None:
            ext_grid[c["grid"]] = fid
    lod_names = set()
    for name in ("Fallout4 - Meshes.ba2",):
        path = os.path.join(data_dir, name)
        with open(path, "rb") as f:
            magic, _, kind, count, names_at = struct.unpack("<4sI4sIQ", f.read(24))
            f.seek(names_at)
            for _ in range(count):
                n = struct.unpack("<H", f.read(2))[0]
                low = f.read(n).decode("latin1").lower()
                if low.startswith("meshes\\terrain\\commonwealth\\"):
                    lod_names.add(low[len("meshes\\"):])

    def outside_of(sx, sy, sz):
        """The place's outside: the precombined meshes of the cells within OUT_NEAR of it (full
        detail), and the level-4 terrain LOD blocks within OUT_FAR (the land round it; the object LOD
        is left out: it lies over the full-detail buildings)."""
        meshes = []
        g0x, g0y = int(math.floor(sx / 4096.0)), int(math.floor(sy / 4096.0))
        for gx in range(g0x - 2, g0x + 3):
            for gy in range(g0y - 2, g0y + 3):
                # the cell's nearest point to the place
                nx = min(max(sx, gx * 4096.0), gx * 4096.0 + 4096.0)
                ny = min(max(sy, gy * 4096.0), gy * 4096.0 + 4096.0)
                if math.hypot(nx - sx, ny - sy) > OUT_NEAR:
                    continue
                cf = ext_grid.get((gx, gy))
                if cf is not None:
                    meshes += sorted(pre.get(cf, []))
        lod = []
        b0x, b0y = (g0x // 4) * 4, (g0y // 4) * 4
        for bx in range(b0x - 4, b0x + 5, 4):
            for by in range(b0y - 4, b0y + 5, 4):
                nx = min(max(sx, bx * 4096.0), bx * 4096.0 + 16384.0)
                ny = min(max(sy, by * 4096.0), by * 4096.0 + 16384.0)
                if math.hypot(nx - sx, ny - sy) > OUT_FAR:
                    continue
                for kind, sub in (("btr", ""),):  # object LOD (.bto) would lie over the full buildings
                    nm = f"terrain\\commonwealth\\{sub}commonwealth.4.{bx}.{by}.{kind}"
                    if nm in lod_names:
                        lod.append(nm)
        return {"meshes": meshes, "lod": lod,
                "box": [round(sx - OUT_NEAR, 1), round(sy - OUT_NEAR, 1), round(sz, 1),
                        round(sx + OUT_NEAR, 1), round(sy + OUT_NEAR, 1), round(sz + 1500.0, 1)]}

    out = {}
    door_count = 0
    cell_count = 0
    outside_count = 0
    for s in sites:
        sx, sy = s["pos"]
        loc = form_of(s.get("location"))
        mine = []
        for fid, pos, inner, dpos, ic in ext_doors:
            d = math.hypot(pos[0] - sx, pos[1] - sy)
            if d > reach:
                continue
            same = loc is not None and in_lctn(ic["xlcn"], loc)
            # a door nearer another site whose own location it leads into is that site's
            if not same and loc is not None and ic["xlcn"] is not None and not in_lctn(ic["xlcn"], loc):
                other = [o for o in sites if form_of(o.get("location")) is not None and in_lctn(ic["xlcn"], form_of(o.get("location")))]
                if other and min(math.hypot(pos[0] - o["pos"][0], pos[1] - o["pos"][1]) for o in other) < d:
                    continue
            mine.append({"x": round(pos[0], 1), "y": round(pos[1], 1), "z": round(pos[2], 1),
                         "facing": round(math.degrees(pos[5]) % 360.0, 1),
                         "cell": "%08X" % inner,
                         "in": [round(dpos[0], 1), round(dpos[1], 1), round(dpos[2], 1), round(math.degrees(dpos[5]) % 360.0, 1)]})
        want = {int(d["cell"], 16) for d in mine} | item_cells.get(s["id"], set())
        rooms = {}
        for cf in sorted(want):
            c = cells.get(cf)
            meshes = sorted(pre.get(cf, []))
            if c is None or not c["interior"] or not meshes:
                continue
            rooms["%08X" % cf] = {"edid": c["edid"], "name": pretty(c["edid"]),
                                  "box": [round(v, 1) for v in (c["box"] or [0, 0, 0, 0, 0, 0])],
                                  "meshes": meshes}
        mine = [d for d in mine if d["cell"] in rooms]
        outside = outside_of(sx, sy, float(s.get("z", 0.0)))
        if not mine and not rooms and not outside["meshes"] and not outside["lod"]:
            continue
        out[s["id"]] = {"doors": mine, "cells": rooms, "outside": outside}
        door_count += len(mine)
        cell_count += len(rooms)
        outside_count += 1 if outside["meshes"] or outside["lod"] else 0
    dst = os.path.join(dplc, "interiors.json")
    with open(dst, "w", encoding="ascii", newline="\n") as f:
        json.dump({"sites": out}, f, separators=(",", ":"))
        f.write("\n")
    print(f"interiors: {len(out)} sites ({outside_count} with an outside), {door_count} doors, {cell_count} cells "
          f"({sum(len(m) for m in pre.values())} precombined meshes in {len(pre)} cells) -> {dst}")
    for check in ("east_boston_preparatory_school", "fallon_s_department_store", "faneuil_hall", "mass_bay_medical_center"):
        v = out.get(check)
        if v:
            print(f"  {check}: {len(v['doors'])} doors, cells " +
                  ", ".join(f"{k} {c['edid']} ({len(c['meshes'])} meshes)" for k, c in v["cells"].items()))


if __name__ == "__main__":
    main()
