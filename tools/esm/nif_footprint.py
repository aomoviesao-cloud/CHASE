"""Offline .nif concave footprint decomposer reading directly from Fallout4 - Meshes.ba2.

Reads BSTriShape, BSMeshLODTriShape, and BSSubIndexTriShape geometry from a FO4 NIF
inside a GNRL BA2 archive, transforms all triangles through the NiNode scene graph,
clips triangles against a ground-level Z slab (default height 350u from ground base),
rasterizes exact 2D triangle coverage onto a grid, and decomposes the occupied footprint
into a minimal set of tight axis-aligned 2D sub-boxes via maximal-rectangle cover.

Reports open plaza/courtyard area reclaimed compared to the monolithic OBND bounding box.

usage:
  nif_footprint.py <Meshes.ba2> <nif_path_or_substring> [z_min z_max cell_size]
  nif_footprint.py --esm <Fallout4.esm> <Meshes.ba2> <0xBaseFormID> [cell_size]
"""
import json
import math
import struct
import sys
import zlib


def load_ba2_index(ba2_path):
    fh = open(ba2_path, "rb")
    magic, _, kind, count, names_at = struct.unpack("<4sI4sIQ", fh.read(24))
    assert magic == b"BTDX" and kind == b"GNRL", (magic, kind)
    entries = [struct.unpack("<I4sIIQIII", fh.read(36)) for _ in range(count)]
    fh.seek(names_at)
    index = {}
    for e in entries:
        n = struct.unpack("<H", fh.read(2))[0]
        name = fh.read(n).decode("latin1")
        index[name.lower().replace("/", "\\")] = (name, e)
    return fh, index


def read_ba2_blob(fh, entry):
    _, _, _, _, off, packed, size, _ = entry
    fh.seek(off)
    blob = fh.read(packed or size)
    if packed:
        blob = zlib.decompress(blob)
    return blob


def _mat_mul(a, b):
    return tuple(
        a[r * 3 + 0] * b[0 + c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c]
        for r in range(3)
        for c in range(3)
    )


def _mat_vec(m, v):
    return (
        m[0] * v[0] + m[1] * v[1] + m[2] * v[2],
        m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
        m[6] * v[0] + m[7] * v[1] + m[8] * v[2],
    )


def _compose(parent, local):
    pt, pr, ps = parent
    lt, lr, ls = local
    rl = _mat_vec(pr, lt)
    return (
        (pt[0] + rl[0] * ps, pt[1] + rl[1] * ps, pt[2] + rl[2] * ps),
        _mat_mul(pr, lr),
        ps * ls,
    )


def _parse_niavobject(buf):
    p = 4  # name index
    n_extra = struct.unpack_from("<I", buf, p)[0]
    p += 4 + 4 * n_extra + 8  # extra + controller + flags(u32)
    t = struct.unpack_from("<3f", buf, p)
    p += 12
    rot = struct.unpack_from("<9f", buf, p)
    p += 36
    scale = struct.unpack_from("<f", buf, p)[0]
    p += 8  # scale + collision
    return (t, rot, scale), p


def parse_nif_geometry(blob):
    """Extracts transformed world-local (vertices, triangles) from a FO4 NIF."""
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

    children, nxform, shapes = {}, {}, {}
    for idx, (typ, buf) in enumerate(blocks):
        if typ in ("NiNode", "BSFadeNode", "BSMultiBoundNode", "BSLeafAnimNode", "BSOrderedNode"):
            xf, p = _parse_niavobject(buf)
            nch = struct.unpack_from("<I", buf, p)[0]
            children[idx] = [c for c in struct.unpack_from(f"<{nch}i", buf, p + 4) if c >= 0]
            nxform[idx] = xf
        elif typ in ("BSTriShape", "BSMeshLODTriShape", "BSSubIndexTriShape"):
            xf, p = _parse_niavobject(buf)
            p += 28  # NiBound(16) + skin/shader/alpha(12)
            vdesc = struct.unpack_from("<Q", buf, p)[0]
            p += 8
            ntris = struct.unpack_from("<I", buf, p)[0]
            p += 4
            nverts = struct.unpack_from("<H", buf, p)[0]
            p += 2
            dsize = struct.unpack_from("<I", buf, p)[0]
            p += 4
            vsize = (vdesc & 0xF) * 4
            vflags = (vdesc >> 44) & 0xFFFF
            full_prec = bool(vflags & 0x400)
            verts = []
            tris = []
            if (vflags & 1) and dsize > 0 and nverts > 0 and vsize > 0 and p + nverts * vsize <= len(buf):
                fmt = "<3f" if full_prec else "<3e"
                for i in range(nverts):
                    verts.append(struct.unpack_from(fmt, buf, p + i * vsize))
                toff = p + nverts * vsize
                if toff + ntris * 6 <= len(buf):
                    for ti in range(ntris):
                        a, b, c = struct.unpack_from("<3H", buf, toff + ti * 6)
                        if a < nverts and b < nverts and c < nverts:
                            tris.append((a, b, c))
            shapes[idx] = (typ, xf, verts, tris)

    ident = ((0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0), 1.0)
    wx = {}

    def dfs(i, cur):
        if i in nxform:
            nxt = _compose(cur, nxform[i])
            wx[i] = nxt
            for c in children.get(i, []):
                dfs(c, nxt)
        elif i in shapes:
            wx[i] = _compose(cur, shapes[i][1])

    dfs(0, ident)
    all_v = []
    all_t = []
    for i, (_, lx, vs, ts) in shapes.items():
        wt, wr, ws = wx.get(i, lx)
        base_i = len(all_v)
        for v in vs:
            rv = _mat_vec(wr, v)
            all_v.append((wt[0] + rv[0] * ws, wt[1] + rv[1] * ws, wt[2] + rv[2] * ws))
        for a, b, c in ts:
            all_t.append((base_i + a, base_i + b, base_i + c))
    return all_v, all_t


def _clip_poly_z(poly, z_plane, keep_above):
    """Sutherland-Hodgman polygon clip against horizontal plane z = z_plane."""
    if not poly:
        return []
    out = []
    n = len(poly)
    for i in range(n):
        a = poly[i]
        b = poly[(i + 1) % n]
        da = (a[2] - z_plane) if keep_above else (z_plane - a[2])
        db = (b[2] - z_plane) if keep_above else (z_plane - b[2])
        if da >= 0.0:
            out.append(a)
            if db < 0.0:
                t = da / (da - db)
                out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, z_plane))
        elif db >= 0.0:
            t = da / (da - db)
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, z_plane))
    return out


def _point_in_poly_2d(px, py, poly):
    inside = False
    n = len(poly)
    j = n - 1
    for i in range(n):
        xi, yi = poly[i][0], poly[i][1]
        xj, yj = poly[j][0], poly[j][1]
        if ((yi > py) != (yj > py)) and (px < (xj - xi) * (py - yi) / (yj - yi + 1e-12) + xi):
            inside = not inside
        j = i
    return inside


def _seg_intersects_aabb_2d(ax, ay, bx, by, x0, y0, x1, y1):
    t0, t1 = 0.0, 1.0
    dx, dy = bx - ax, by - ay
    for p, q in ((-dx, ax - x0), (dx, x1 - ax), (-dy, ay - y0), (dy, y1 - ay)):
        if abs(p) < 1e-12:
            if q < 0.0:
                return False
        else:
            r = q / p
            if p < 0.0:
                if r > t1:
                    return False
                if r > t0:
                    t0 = r
            else:
                if r < t0:
                    return False
                if r < t1:
                    t1 = r
    return t0 <= t1


def _poly_overlaps_cell(poly, x0, y0, x1, y1):
    # Check if any polygon vertex is inside the cell, any cell corner is inside the polygon,
    # or any polygon edge intersects the cell.
    for v in poly:
        if x0 <= v[0] <= x1 and y0 <= v[1] <= y1:
            return True
    for cx, cy in ((x0, y0), (x1, y0), (x1, y1), (x0, y1), ((x0 + x1) * 0.5, (y0 + y1) * 0.5)):
        if _point_in_poly_2d(cx, cy, poly):
            return True
    n = len(poly)
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        if _seg_intersects_aabb_2d(a[0], a[1], b[0], b[1], x0, y0, x1, y1):
            return True
    return False


def _largest_rect(grid, nx, ny):
    """Exact largest rectangle of True cells in a boolean grid using histogram stack."""
    heights = [0] * nx
    best = (0, 0, 0, 0, 0)  # area, x0, y0, x1, y1 (exclusive)
    for y in range(ny):
        row = grid[y]
        for x in range(nx):
            heights[x] = heights[x] + 1 if row[x] else 0
        stack = []
        for x in range(nx + 1):
            h = heights[x] if x < nx else 0
            start = x
            while stack and stack[-1][1] > h:
                sx, sh = stack.pop()
                area = sh * (x - sx)
                if area > best[0]:
                    best = (area, sx, y - sh + 1, x, y + 1)
                start = sx
            stack.append((start, h))
    return best


def decompose_footprint(verts, tris, z_lo, z_hi, cell_size=64.0, obnd=None):
    """Clips mesh geometry to z in [z_lo, z_hi] and decomposes 2D occupancy into tight sub-boxes."""
    if not verts or not tris:
        return None
    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    if obnd is not None:
        min_x, min_y, min_z, max_x, max_y, max_z = [float(v) for v in obnd]
    else:
        min_x, max_x = min(xs), max(xs)
        min_y, max_y = min(ys), max(ys)
        min_z, max_z = min(zs), max(zs)

    gx0 = math.floor(min_x / cell_size) * cell_size
    gy0 = math.floor(min_y / cell_size) * cell_size
    nx = max(1, int(math.ceil((max_x - gx0) / cell_size)))
    ny = max(1, int(math.ceil((max_y - gy0) / cell_size)))
    grid = [[False] * nx for _ in range(ny)]

    clipped_polys = 0
    for a, b, c in tris:
        pa, pb, pc = verts[a], verts[b], verts[c]
        tz0 = min(pa[2], pb[2], pc[2])
        tz1 = max(pa[2], pb[2], pc[2])
        if tz1 < z_lo or tz0 > z_hi:
            continue
        poly = _clip_poly_z([pa, pb, pc], z_lo, True)
        poly = _clip_poly_z(poly, z_hi, False)
        if len(poly) < 3:
            continue
        clipped_polys += 1
        px0 = min(p[0] for p in poly)
        px1 = max(p[0] for p in poly)
        py0 = min(p[1] for p in poly)
        py1 = max(p[1] for p in poly)
        rx0 = int(math.floor((px0 - gx0) / cell_size))
        rx1 = int(math.floor((px1 - gx0) / cell_size))
        ry0 = int(math.floor((py0 - gy0) / cell_size))
        ry1 = int(math.floor((py1 - gy0) / cell_size))
        if rx1 < 0 or rx0 >= nx or ry1 < 0 or ry0 >= ny:
            continue
        if rx0 == rx1 and ry0 == ry1:
            grid[ry0][rx0] = True
            continue
        ix0 = 0 if rx0 < 0 else rx0
        ix1 = nx - 1 if rx1 >= nx else rx1
        iy0 = 0 if ry0 < 0 else ry0
        iy1 = ny - 1 if ry1 >= ny else ry1
        for iy in range(iy0, iy1 + 1):
            cy0 = gy0 + iy * cell_size
            cy1 = cy0 + cell_size
            row = grid[iy]
            for ix in range(ix0, ix1 + 1):
                if row[ix]:
                    continue
                cx0 = gx0 + ix * cell_size
                if _poly_overlaps_cell(poly, cx0, cy0, cx0 + cell_size, cy1):
                    row[ix] = True

    # Fill enclosed interior cavities of solid building walls so hollow LOD shells
    # stay solid inside the building walls while keeping open exterior plazas/courtyards free!
    visited = [[False] * nx for _ in range(ny)]
    q = []
    for ix in range(nx):
        for iy in (0, ny - 1):
            if not grid[iy][ix] and not visited[iy][ix]:
                visited[iy][ix] = True
                q.append((ix, iy))
    for iy in range(ny):
        for ix in (0, nx - 1):
            if not grid[iy][ix] and not visited[iy][ix]:
                visited[iy][ix] = True
                q.append((ix, iy))
    qi = 0
    while qi < len(q):
        cx, cy = q[qi]
        qi += 1
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx_, ny_ = cx + dx, cy + dy
            if 0 <= nx_ < nx and 0 <= ny_ < ny and not grid[ny_][nx_] and not visited[ny_][nx_]:
                visited[ny_][nx_] = True
                q.append((nx_, ny_))
    # Any unoccupied cell not reachable from the exterior boundary is inside the building shell.
    solid = [[grid[iy][ix] or (not visited[iy][ix]) for ix in range(nx)] for iy in range(ny)]

    # Decompose solid occupancy grid into tight non-overlapping 2D sub-boxes.
    rem = [row[:] for row in solid]
    boxes = []
    while True:
        area_cells, bx0, by0, bx1, by1 = _largest_rect(rem, nx, ny)
        if area_cells == 0:
            break
        for iy in range(by0, by1):
            for ix in range(bx0, bx1):
                rem[iy][ix] = False
        x0 = max(min_x, gx0 + bx0 * cell_size)
        y0 = max(min_y, gy0 + by0 * cell_size)
        x1 = min(max_x, gx0 + bx1 * cell_size)
        y1 = min(max_y, gy0 + by1 * cell_size)
        boxes.append(
            {
                "x0": round(x0, 1),
                "y0": round(y0, 1),
                "x1": round(x1, 1),
                "y1": round(y1, 1),
                "cx": round((x0 + x1) * 0.5, 1),
                "cy": round((y0 + y1) * 0.5, 1),
                "halfX": round((x1 - x0) * 0.5, 1),
                "halfY": round((y1 - y0) * 0.5, 1),
            }
        )

    mono_area = (max_x - min_x) * (max_y - min_y)
    sub_area = sum((b["x1"] - b["x0"]) * (b["y1"] - b["y0"]) for b in boxes)
    reclaimed = max(0.0, mono_area - sub_area)
    reclaimed_pct = 100.0 * reclaimed / mono_area if mono_area > 0.0 else 0.0
    return {
        "bounds": [round(min_x, 1), round(min_y, 1), round(min_z, 1), round(max_x, 1), round(max_y, 1), round(max_z, 1)],
        "zSlice": [round(z_lo, 1), round(z_hi, 1)],
        "cellSize": cell_size,
        "verts": len(verts),
        "tris": len(tris),
        "clippedTris": clipped_polys,
        "monoArea": round(mono_area, 1),
        "subBoxArea": round(sub_area, 1),
        "reclaimedArea": round(reclaimed, 1),
        "reclaimedPct": round(reclaimed_pct, 2),
        "subBoxes": boxes,
    }


def extract_rooftops(verts, tris, min_z_above_base=220.0, cell_size=64.0, obnd=None):
    """Extracts elevated walkable flat/gentle rooftop slabs with clear standing headroom."""
    if not verts or not tris:
        return []
    mesh_z0 = min(v[2] for v in verts)
    if obnd is not None:
        min_x, min_y, _, max_x, max_y, _ = [float(v) for v in obnd]
    else:
        min_x = min(v[0] for v in verts)
        max_x = max(v[0] for v in verts)
        min_y = min(v[1] for v in verts)
        max_y = max(v[1] for v in verts)
    if max_x <= min_x or max_y <= min_y:
        return []

    gx0 = math.floor(min_x / cell_size) * cell_size
    gy0 = math.floor(min_y / cell_size) * cell_size
    nx = max(1, int(math.ceil((max_x - gx0) / cell_size)))
    ny = max(1, int(math.ceil((max_y - gy0) / cell_size)))
    if nx > 256 or ny > 256:
        return []

    z_thresh = mesh_z0 + min_z_above_base
    bands = {}
    band_area = {}
    tri_z = []
    for a, b, c in tris:
        pa, pb, pc = verts[a], verts[b], verts[c]
        tz0 = min(pa[2], pb[2], pc[2])
        tz1 = max(pa[2], pb[2], pc[2])
        tri_z.append((pa, pb, pc, tz0, tz1))
        cz = (pa[2] + pb[2] + pc[2]) / 3.0
        if cz < z_thresh:
            continue
        ux, uy, uz = pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]
        vx, vy, vz = pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]
        nx_v = uy * vz - uz * vy
        ny_v = uz * vx - ux * vz
        nz_v = ux * vy - uy * vx
        norm_len = math.sqrt(nx_v * nx_v + ny_v * ny_v + nz_v * nz_v)
        if norm_len < 1e-6 or nz_v < 0.85 * norm_len:
            continue
        band = round(cz / 64.0)
        if band not in bands:
            bands[band] = []
            band_area[band] = 0.0
        bands[band].append((pa, pb, pc, cz))
        band_area[band] += 0.5 * nz_v

    if not bands:
        return []

    # Consider up to the top 3 non-empty elevation bands large enough to support a 128x128 slab.
    non_trivial = [b for b in bands if band_area[b] >= 4096.0]
    if not non_trivial:
        return []
    top_bands = sorted(non_trivial, reverse=True)[:3]

    slabs = []
    min_slab_area = 128.0 * 128.0
    cell_area = cell_size * cell_size
    for band in top_bands:
        btris = bands[band]
        czs = sorted(item[3] for item in btris)
        mid = len(czs) // 2
        roof_z = czs[mid] if (len(czs) & 1) else 0.5 * (czs[mid - 1] + czs[mid])

        grid = [[False] * nx for _ in range(ny)]
        for pa, pb, pc, _ in btris:
            px0 = min(pa[0], pb[0], pc[0])
            px1 = max(pa[0], pb[0], pc[0])
            py0 = min(pa[1], pb[1], pc[1])
            py1 = max(pa[1], pb[1], pc[1])
            rx0 = int(math.floor((px0 - gx0) / cell_size))
            rx1 = int(math.floor((px1 - gx0) / cell_size))
            ry0 = int(math.floor((py0 - gy0) / cell_size))
            ry1 = int(math.floor((py1 - gy0) / cell_size))
            if rx1 < 0 or rx0 >= nx or ry1 < 0 or ry0 >= ny:
                continue
            if rx0 == rx1 and ry0 == ry1:
                grid[ry0][rx0] = True
                continue
            poly = (pa, pb, pc)
            ix0 = 0 if rx0 < 0 else rx0
            ix1 = nx - 1 if rx1 >= nx else rx1
            iy0 = 0 if ry0 < 0 else ry0
            iy1 = ny - 1 if ry1 >= ny else ry1
            for iy in range(iy0, iy1 + 1):
                cy0 = gy0 + iy * cell_size
                cy1 = cy0 + cell_size
                row = grid[iy]
                for ix in range(ix0, ix1 + 1):
                    if row[ix]:
                        continue
                    cx0 = gx0 + ix * cell_size
                    if _poly_overlaps_cell(poly, cx0, cy0, cx0 + cell_size, cy1):
                        row[ix] = True

        act_x0, act_y0, act_x1, act_y1 = nx, ny, -1, -1
        for iy in range(ny):
            row = grid[iy]
            for ix in range(nx):
                if row[ix]:
                    if ix < act_x0:
                        act_x0 = ix
                    if ix > act_x1:
                        act_x1 = ix
                    if iy < act_y0:
                        act_y0 = iy
                    if iy > act_y1:
                        act_y1 = iy
        if act_x1 < act_x0:
            continue

        # Verify clear standing headroom: reject cells overlapped in XY by any triangle
        # spanning [roof_z + 24.0, roof_z + 144.0].
        hr_lo = roof_z + 24.0
        hr_hi = roof_z + 144.0
        for pa, pb, pc, tz0, tz1 in tri_z:
            if tz1 < hr_lo or tz0 > hr_hi:
                continue
            px0 = min(pa[0], pb[0], pc[0])
            px1 = max(pa[0], pb[0], pc[0])
            py0 = min(pa[1], pb[1], pc[1])
            py1 = max(pa[1], pb[1], pc[1])
            rx0 = int(math.floor((px0 - gx0) / cell_size))
            rx1 = int(math.floor((px1 - gx0) / cell_size))
            ry0 = int(math.floor((py0 - gy0) / cell_size))
            ry1 = int(math.floor((py1 - gy0) / cell_size))
            if rx1 < act_x0 or rx0 > act_x1 or ry1 < act_y0 or ry0 > act_y1:
                continue
            poly = _clip_poly_z([pa, pb, pc], hr_lo, True)
            poly = _clip_poly_z(poly, hr_hi, False)
            if len(poly) < 3:
                continue
            px0 = min(p[0] for p in poly)
            px1 = max(p[0] for p in poly)
            py0 = min(p[1] for p in poly)
            py1 = max(p[1] for p in poly)
            rx0 = int(math.floor((px0 - gx0) / cell_size))
            rx1 = int(math.floor((px1 - gx0) / cell_size))
            ry0 = int(math.floor((py0 - gy0) / cell_size))
            ry1 = int(math.floor((py1 - gy0) / cell_size))
            if rx1 < act_x0 or rx0 > act_x1 or ry1 < act_y0 or ry0 > act_y1:
                continue
            if rx0 == rx1 and ry0 == ry1:
                grid[ry0][rx0] = False
                continue
            ix0 = act_x0 if rx0 < act_x0 else rx0
            ix1 = act_x1 if rx1 > act_x1 else rx1
            iy0 = act_y0 if ry0 < act_y0 else ry0
            iy1 = act_y1 if ry1 > act_y1 else ry1
            for iy in range(iy0, iy1 + 1):
                row = grid[iy]
                cy0 = gy0 + iy * cell_size
                cy1 = cy0 + cell_size
                for ix in range(ix0, ix1 + 1):
                    if not row[ix]:
                        continue
                    cx0 = gx0 + ix * cell_size
                    if _poly_overlaps_cell(poly, cx0, cy0, cx0 + cell_size, cy1):
                        row[ix] = False

        rem = [row[:] for row in grid]
        while True:
            area_cells, bx0, by0, bx1, by1 = _largest_rect(rem, nx, ny)
            if area_cells == 0 or area_cells * cell_area < min_slab_area:
                break
            for iy in range(by0, by1):
                for ix in range(bx0, bx1):
                    rem[iy][ix] = False
            x0 = max(min_x, gx0 + bx0 * cell_size)
            y0 = max(min_y, gy0 + by0 * cell_size)
            x1 = min(max_x, gx0 + bx1 * cell_size)
            y1 = min(max_y, gy0 + by1 * cell_size)
            w = x1 - x0
            h = y1 - y0
            if w >= 128.0 and h >= 128.0:
                slabs.append(
                    {
                        "cx": round((x0 + x1) * 0.5, 1),
                        "cy": round((y0 + y1) * 0.5, 1),
                        "halfX": round(w * 0.5, 1),
                        "halfY": round(h * 0.5, 1),
                        "zMin": round(roof_z, 1),
                        "zMax": round(roof_z + 24.0, 1),
                    }
                )

    slabs.sort(key=lambda s: s["halfX"] * s["halfY"], reverse=True)
    return slabs[:6]


def lookup_esm_base(esm_path, target_fid):
    data = open(esm_path, "rb").read()
    first = 24 + struct.unpack_from("<I", data, 4)[0]

    def walk(s, e):
        p = s
        while p < e:
            typ = data[p : p + 4]
            sz = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                gtype = struct.unpack_from("<i", data, p + 12)[0]
                lbl = data[p + 8 : p + 12]
                if gtype != 0 or lbl in (b"STAT", b"SCOL", b"MSTT"):
                    res = walk(p + 24, p + sz)
                    if res is not None:
                        return res
                p += sz
                continue
            fl, fid = struct.unpack_from("<II", data, p + 8)
            if fid == target_fid:
                b = data[p + 24 : p + 24 + sz]
                if fl & 0x40000:
                    b = zlib.decompress(b[4:])
                i = 0
                edid, obnd, modl = "", None, ""
                while i + 6 <= len(b):
                    t = b[i : i + 4]
                    n = struct.unpack_from("<H", b, i + 4)[0]
                    v = b[i + 6 : i + 6 + n]
                    if t == b"EDID":
                        edid = v.rstrip(b"\0").decode("latin1")
                    elif t == b"OBND" and len(v) >= 12:
                        obnd = struct.unpack_from("<6h", v)
                    elif t == b"MODL":
                        modl = v.rstrip(b"\0").decode("latin1")
                    i += 6 + n
                return edid, obnd, modl
            p += 24 + sz
        return None

    return walk(first, len(data))


def main():
    if len(sys.argv) < 3:
        sys.stderr.write(
            "usage:\n"
            "  nif_footprint.py <Meshes.ba2> <nif_path_or_substring> [z_min z_max cell_size]\n"
            "  nif_footprint.py --esm <Fallout4.esm> <Meshes.ba2> <0xBaseFormID> [cell_size]\n"
        )
        sys.exit(2)

    obnd = None
    label = ""
    if sys.argv[1] == "--esm":
        esm_path, ba2_path, form_str = sys.argv[2:5]
        cell_size = float(sys.argv[5]) if len(sys.argv) >= 6 else 64.0
        fid = int(form_str, 16)
        found = lookup_esm_base(esm_path, fid)
        assert found is not None, f"FormID {form_str} not found in {esm_path}"
        edid, obnd, modl = found
        label = f"0x{fid:08X} {edid}"
        needle = modl
        z_override = None
    else:
        ba2_path, needle = sys.argv[1:3]
        z_override = (float(sys.argv[3]), float(sys.argv[4])) if len(sys.argv) >= 5 else None
        cell_size = float(sys.argv[5]) if len(sys.argv) >= 6 else 64.0

    fh, idx = load_ba2_index(ba2_path)
    key = needle.lower().replace("/", "\\")
    if key in idx:
        matched = [idx[key]]
    elif ("meshes\\" + key) in idx:
        matched = [idx["meshes\\" + key]]
    else:
        matched = [v for k, v in idx.items() if key in k and k.endswith(".nif")]
    assert matched, f"No NIF matching '{needle}' in {ba2_path}"

    for full_name, entry in matched[:5]:
        blob = read_ba2_blob(fh, entry)
        verts, tris = parse_nif_geometry(blob)
        zs = [v[2] for v in verts]
        mesh_z0 = min(zs)
        if z_override is not None:
            z_lo, z_hi = z_override
        elif mesh_z0 < -64.0:
            # Elevated-pivot LOD / landmark mesh: slice 350u upward from mesh ground base.
            z_lo, z_hi = mesh_z0, mesh_z0 + 350.0
        else:
            z_lo, z_hi = 0.0, 350.0
        res = decompose_footprint(verts, tris, z_lo, z_hi, cell_size=cell_size, obnd=obnd)
        hdr = f"{label} ({full_name})" if label else full_name
        print(f"=== {hdr} ===")
        print(f"  Geometry      : {res['verts']} verts, {res['tris']} tris ({res['clippedTris']} in ground slab z={res['zSlice']})")
        print(f"  Monolithic box: {res['bounds']}  area={res['monoArea']:,.1f} sq u")
        print(f"  Sub-boxes ({len(res['subBoxes']):2d}) : area={res['subBoxArea']:,.1f} sq u  (grid={res['cellSize']:.0f}u)")
        print(f"  Reclaimed open: {res['reclaimedArea']:,.1f} sq u ({res['reclaimedPct']:.1f}% open plaza/courtyard reclaimed!)")
        for bi, b in enumerate(res["subBoxes"][:12]):
            print(
                f"    box[{bi:2d}]: [{b['x0']:7.1f}, {b['y0']:7.1f}]..[{b['x1']:7.1f}, {b['y1']:7.1f}] "
                f"center=({b['cx']:7.1f}, {b['cy']:7.1f}) half=({b['halfX']:5.1f} x {b['halfY']:5.1f})"
            )
        if len(res["subBoxes"]) > 12:
            print(f"    ... (+{len(res['subBoxes']) - 12} more small boxes)")
        roofs = extract_rooftops(verts, tris, min_z_above_base=220.0, cell_size=cell_size, obnd=obnd)
        print(f"  Rooftops ({len(roofs):2d})  :")
        for ri, r in enumerate(roofs):
            print(
                f"    roof[{ri:2d}]: center=({r['cx']:7.1f}, {r['cy']:7.1f}) "
                f"half=({r['halfX']:5.1f} x {r['halfY']:5.1f}) z=[{r['zMin']:7.1f}, {r['zMax']:7.1f}]"
            )


if __name__ == "__main__":
    main()
