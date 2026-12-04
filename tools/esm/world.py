"""Writes the whole Commonwealth as the planner needs it to world.bin (version 2):
the landscape of every exterior cell (LAND), the water level of each cell, every solid
thing placed in Fallout4.esm as a footprint seen from above: road pieces (as centre lines),
floors laid on the land (slabs, lots, decks), obstacles (buildings, walls, rocks, tree
trunks, furniture, containers), and walkable elevated rooftop slabs extracted from building
NIFs in Fallout4 - Meshes.ba2. Large concave building hulls are decomposed into tight
ground-level sub-boxes to reclaim open plazas and courtyards. Static collections (SCOL)
are opened up into their parts.

Binary, little endian (read by core/src/world.cpp, loadWorld):
  "DPLW", u32 version (2), f32 default water, u32 cells, u32 floors, u32 obstacles, u32 roads
  cell:     i16 cx, i16 cy, f32 water, f32 base, u16[33*33] heights above base, rows along +y
  floor:    f32 centre x, centre y, z min; u16 half x, half y, height (z max = z min +
            height: its top), heading x 100 (game degrees, half sizes along its own axes)
  obstacle: as a floor, then u8 kind (0 thing, 1 tree trunk, 2 furniture, 3 container)
  road:     f32[7] ax, ay, bx, by, half width, z min, z max (a stretch of centre line)
  rooftops: u32 count, then count shapes packed identically to floor (20 bytes each)
Built, not kept in git: `xmake dplc-world` writes data/DPLC/world.bin from the game's own
Fallout4.esm (and Fallout4 - Meshes.ba2 in the same folder).
usage: world.py [--ba2 <Meshes.ba2>] <Fallout4.esm> [<road_pieces.json>] <out.bin>"""
import argparse
import json
import math
import os
import re
import struct
import sys
import zlib

_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if _SCRIPT_DIR not in sys.path:
    sys.path.insert(0, _SCRIPT_DIR)
import nif_footprint

parser = argparse.ArgumentParser(
    description='Build world.bin v2 from Fallout4.esm and Fallout4 - Meshes.ba2.'
)
parser.add_argument(
    '--ba2',
    default=None,
    help='Path to Fallout4 - Meshes.ba2 (auto-detected next to Fallout4.esm if omitted).',
)
parser.add_argument('args', nargs='+', help='<Fallout4.esm> [<road_pieces.json>] <out.bin>')
ns = parser.parse_args()

if len(ns.args) == 3:
    esm, pieces_path, out = ns.args
elif len(ns.args) == 2:
    esm, out = ns.args
    cand_pieces = os.path.join(os.path.dirname(os.path.abspath(out)), 'road_pieces.json')
    if os.path.isfile(cand_pieces):
        pieces_path = cand_pieces
    else:
        pieces_path = os.path.normpath(os.path.join(_SCRIPT_DIR, '..', '..', 'data', 'DPLC', 'road_pieces.json'))
else:
    parser.error('expected <Fallout4.esm> [<road_pieces.json>] <out.bin>')

ba2_path = ns.ba2
if ba2_path is None:
    cand_ba2 = os.path.join(os.path.dirname(os.path.abspath(esm)), 'Fallout4 - Meshes.ba2')
    if os.path.isfile(cand_ba2):
        ba2_path = cand_ba2

data = open(esm, 'rb').read()


def strip_comments(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))


road_forms = {
    int(p['form'], 16): p['edid']
    for p in json.loads(strip_comments(open(pieces_path).read()))['roadPieces']
}
CROSSING = re.compile(r'3Way|4Way|RoadInt|AlleyY|RoadY')
SOLID = {b'STAT', b'SCOL', b'MSTT', b'FURN', b'CONT', b'TREE', b'DOOR', b'FLOR', b'TERM', b'ACTI'}
GROUND = re.compile(r'Cliff|Shrub|Bush|Fern|Grass|Weed|Ivy|Vine|Leaves|Decal|Plant|Moss|Roots|Dirt|Mud|Puddle', re.I)
TREE = re.compile(r'Tree|Trunk|Stump', re.I)
SKIP_NIF = re.compile(
    r'Bridge|Overpass|Highway|Hwy|Freeway|Pier|Dock|Sidewalk|Tree|Rock|Boulder|Cliff|Rubble',
    re.I,
)


def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        yield t, buf[i + 6:i + 6 + n]
        i += 6 + n


def body(p, size, flags):
    b = data[p + 24:p + 24 + size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b


land, water = {}, {}
default_water = 0.0
NO_WATER = -1.0e9  # a cell without water (world.bin readers: below -1e8 means none)
bases, refs = {}, []
cell = None


def walk(start, end, world):
    global cell, default_water
    p = start
    while p < end:
        typ = data[p:p + 4]
        size = struct.unpack_from('<I', data, p + 4)[0]
        if typ == b'GRUP':
            label, gtype = struct.unpack_from('<Ii', data, p + 8)
            walk(p + 24, p + size, label if gtype == 1 else world)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p + 8)
        if typ == b'WRLD' and fid == 0x3C:
            for t, v in subs(body(p, size, flags)):
                if t == b'DNAM':
                    default_water = struct.unpack_from('<2f', v)[1]
        elif typ == b'CELL' and world == 0x3C:
            cell, wat, cflags = None, None, None
            for t, v in subs(body(p, size, flags)):
                if t == b'XCLC':
                    cell = struct.unpack_from('<2i', v)
                elif t == b'XCLW':
                    wat = struct.unpack_from('<f', v)[0]
                elif t == b'DATA' and v:
                    cflags = struct.unpack_from('<H', v)[0] if len(v) >= 2 else v[0]
            if cell:
                # a cell whose "has water" flag (DATA 0x2) is off has none; one with it at its
                # own height, or the world's default when XCLW is missing or the largest float
                if cflags is not None and not cflags & 0x2:
                    water[cell] = NO_WATER
                elif wat is not None and abs(wat) < 1e6:
                    water[cell] = wat
        elif typ == b'LAND' and world == 0x3C and cell and cell not in land:
            for t, v in subs(body(p, size, flags)):
                if t == b'VHGT':
                    off = struct.unpack_from('<f', v)[0]
                    g = struct.unpack_from('<1089b', v, 4)
                    h, row = [], off
                    for r in range(33):
                        row += g[r * 33]
                        c, line = row, [row * 8]
                        for k in range(1, 33):
                            c += g[r * 33 + k]
                            line.append(c * 8)
                        h.append(line)
                    land[cell] = h
        elif typ == b'REFR' and world == 0x3C and not flags & 0x800:  # not initially disabled
            name = pos = None
            scale = 1.0
            for t, v in subs(body(p, size, flags)):
                if t == b'NAME':
                    name = struct.unpack_from('<I', v)[0]
                elif t == b'DATA':
                    pos = struct.unpack_from('<6f', v)
                elif t == b'XSCL':
                    scale = struct.unpack_from('<f', v)[0]
            if name and pos:
                refs.append((name, pos, scale))
        elif typ in SOLID:
            bounds, parts, part, edid, modl = None, [], None, '', ''
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID':
                    edid = v.rstrip(b'\0').decode('latin1')
                elif t == b'OBND':
                    bounds = struct.unpack_from('<6h', v)
                elif t == b'MODL':
                    modl = v.rstrip(b'\0').decode('latin1')
                elif t == b'ONAM':
                    part = struct.unpack_from('<I', v)[0]
                elif t == b'DATA' and typ == b'SCOL' and part is not None:
                    for k in range(len(v) // 28):
                        parts.append((part, struct.unpack_from('<7f', v, k * 28)))
            bases[fid] = (typ, bounds, parts, edid, modl)
        p += 24 + size


walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)

ba2_fh, ba2_index = None, {}
if ba2_path and os.path.isfile(ba2_path):
    try:
        ba2_fh, ba2_index = nif_footprint.load_ba2_index(ba2_path)
    except Exception as exc:
        print('warning: failed to load BA2 index from', ba2_path, ':', exc, file=sys.stderr)
        ba2_fh, ba2_index = None, {}
else:
    print('warning: Fallout4 - Meshes.ba2 not found; skipping NIF decomposition and rooftops', file=sys.stderr)


def right(h):
    r = math.radians(h)
    return (math.cos(r), -math.sin(r))


def forward(h):
    r = math.radians(h)
    return (math.sin(r), math.cos(r))


def wrap_rad(a):
    return (a + math.pi) % (2.0 * math.pi) - math.pi


def footprint(bounds, x, y, z, heading, scale):
    x0, y0, z0, x1, y1, z1 = bounds
    ox, oy = (x0 + x1) / 2 * scale, (y0 + y1) / 2 * scale
    rx, ry = right(heading)
    fx, fy = forward(heading)
    return [x + rx * ox + fx * oy, y + ry * ox + fy * oy, (x1 - x0) / 2 * scale, (y1 - y0) / 2 * scale,
            heading % 360, z + z0 * scale, z + z1 * scale]


nif_cache = {}
mesh_result_cache = {}
decomposed_bases = 0
rooftop_bases = 0
nif_errors = 0


def _merge_boxes_to_limit(boxes, max_boxes):
    """Conservatively merges box pairs adding minimum empty area until len <= max_boxes."""
    if len(boxes) <= max_boxes:
        return boxes
    cur = [[b['x0'], b['y0'], b['x1'], b['y1']] for b in boxes]
    while len(cur) > max_boxes:
        best_cost = float('inf')
        best_pair = (0, 1)
        n = len(cur)
        for i in range(n):
            ax0, ay0, ax1, ay1 = cur[i]
            aa = (ax1 - ax0) * (ay1 - ay0)
            for j in range(i + 1, n):
                bx0, by0, bx1, by1 = cur[j]
                ux0 = ax0 if ax0 < bx0 else bx0
                uy0 = ay0 if ay0 < by0 else by0
                ux1 = ax1 if ax1 > bx1 else bx1
                uy1 = ay1 if ay1 > by1 else by1
                ox = min(ax1, bx1) - max(ax0, bx0)
                oy = min(ay1, by1) - max(ay0, by0)
                ov = (ox * oy) if (ox > 0.0 and oy > 0.0) else 0.0
                ua = (ux1 - ux0) * (uy1 - uy0)
                ba = (bx1 - bx0) * (by1 - by0)
                cost = ua - (aa + ba - ov)
                if cost < best_cost:
                    best_cost = cost
                    best_pair = (i, j)
        i, j = best_pair
        a, b = cur[i], cur[j]
        cur[i] = [
            a[0] if a[0] < b[0] else b[0],
            a[1] if a[1] < b[1] else b[1],
            a[2] if a[2] > b[2] else b[2],
            a[3] if a[3] > b[3] else b[3],
        ]
        cur.pop(j)
    return [
        {
            'x0': round(x0, 1),
            'y0': round(y0, 1),
            'x1': round(x1, 1),
            'y1': round(y1, 1),
            'cx': round((x0 + x1) * 0.5, 1),
            'cy': round((y0 + y1) * 0.5, 1),
            'halfX': round((x1 - x0) * 0.5, 1),
            'halfY': round((y1 - y0) * 0.5, 1),
        }
        for x0, y0, x1, y1 in cur
    ]


def analyze_base_nif(base, bounds, modl):
    global decomposed_bases, rooftop_bases, nif_errors
    if base in nif_cache:
        return nif_cache[base]
    key = modl.lower().replace('/', '\\').lstrip('\\')
    hit = ba2_index.get(key) or ba2_index.get('meshes\\' + key)
    if not hit:
        nif_cache[base] = None
        return None
    full_name, entry = hit
    cache_key = (full_name, bounds)
    if cache_key in mesh_result_cache:
        val = mesh_result_cache[cache_key]
        nif_cache[base] = val
        if val is not None:
            if val[0]:
                decomposed_bases += 1
            if val[1]:
                rooftop_bases += 1
        return val
    try:
        blob = nif_footprint.read_ba2_blob(ba2_fh, entry)
        verts, tris = nif_footprint.parse_nif_geometry(blob)
        if not verts or not tris:
            mesh_result_cache[cache_key] = None
            nif_cache[base] = None
            return None
        mesh_z0 = min(v[2] for v in verts)
        if abs(mesh_z0) > 64.0:
            z_lo, z_hi = mesh_z0, mesh_z0 + 350.0
        else:
            z_lo, z_hi = 0.0, 350.0
        res = nif_footprint.decompose_footprint(verts, tris, z_lo, z_hi, cell_size=64.0, obnd=bounds)
        sub_boxes = []
        if res and res['reclaimedPct'] >= 18.0 and res['subBoxes']:
            cand = res['subBoxes']
            if len(cand) > 64:
                res128 = nif_footprint.decompose_footprint(verts, tris, z_lo, z_hi, cell_size=128.0, obnd=bounds)
                if res128 and res128['subBoxes']:
                    cand = res128['subBoxes']
            if len(cand) > 12:
                cand = _merge_boxes_to_limit(cand, 12)
            mono_area = res['monoArea']
            merged_area = sum((b['x1'] - b['x0']) * (b['y1'] - b['y0']) for b in cand)
            merged_recl = 100.0 * max(0.0, mono_area - merged_area) / mono_area if mono_area > 0.0 else 0.0
            if merged_recl >= 18.0 and 1 <= len(cand) <= 12:
                sub_boxes = cand
                decomposed_bases += 1
        roof_slabs = nif_footprint.extract_rooftops(
            verts, tris, min_z_above_base=220.0, cell_size=64.0, obnd=bounds
        )
        if roof_slabs:
            rooftop_bases += 1
        val = (sub_boxes, roof_slabs)
        mesh_result_cache[cache_key] = val
        nif_cache[base] = val
        return val
    except Exception:
        nif_errors += 1
        mesh_result_cache[cache_key] = None
        nif_cache[base] = None
        return None


floors, obstacles, roads, rooftops = [], [], [], []
replaced_instances = 0
reclaimed_sub_boxes = 0


def add(base, x, y, z, heading, scale, ax=0.0, ay=0.0):
    global replaced_instances, reclaimed_sub_boxes
    if base not in bases or base < 0x800:  # hard-coded markers
        return
    typ, bounds, parts, edid, modl = bases[base]
    if typ == b'SCOL' and parts:
        rx, ry = right(heading)
        fx, fy = forward(heading)
        for part, (px, py, pz, prx, pry, prz, ps) in parts:
            pax = max(abs(ax), abs(wrap_rad(prx)))
            pay = max(abs(ay), abs(wrap_rad(pry)))
            add(part, x + (rx * px + fx * py) * scale, y + (ry * px + fy * py) * scale, z + pz * scale,
                heading + math.degrees(prz), scale * ps, pax, pay)
        return
    if not bounds:
        return
    f = footprint(bounds, x, y, z, heading, scale)
    if base in road_forms:
        x0, y0, z0, x1, y1, z1 = bounds
        rx, ry = right(heading)
        fx, fy = forward(heading)
        half = min(abs(y0) or 9999, abs(y1) or 9999, 600) * scale
        zr = [z + z0 * scale, z + z1 * scale]

        def seg(ax_, ay_, bx_, by_, w):  # local points -> world centre line
            roads.append([x + (rx * ax_ + fx * ay_) * scale, y + (ry * ax_ + fy * ay_) * scale,
                          x + (rx * bx_ + fx * by_) * scale, y + (ry * bx_ + fy * by_) * scale, w] + zr)
        if CROSSING.search(road_forms[base]):
            half = min(half, 376 * scale)
            seg(0, y0, 0, y1, half)
        seg(x0, 0, x1, 0, half)
        # one stands on the asphalt; a sloped piece's box top is its high end, not where
        # one stands along it (the land under it is near enough)
        if f[6] - f[5] < 64:
            floors.append(f)
        return
    if typ != b'SCOL' and GROUND.search(edid):
        return
    tall = f[6] - f[5]
    wide = min(f[2], f[3])
    kind = 2 if typ == b'FURN' else 3 if typ == b'CONT' else 0
    # a slab, a lot, a deck laid on the ground: a floor (its top is where one stands)
    if tall < 64 and max(f[2], f[3]) >= 100 and kind == 0:
        floors.append(f)
    # something broad and low walked over (a courtyard, a dirt mound): neither an obstacle
    # nor a floor, as its box top is its highest point, not where one stands
    elif wide >= 200 and tall <= 300 and tall <= 0.5 * wide and kind == 0:
        pass
    # bigger than any building (seen at Lexington: boxes 25000 across and 10000 high round
    # the town, the game's own invisible pieces): not something that stands in the way
    elif max(f[2], f[3]) > 2500 or tall > 4000:
        pass
    elif (max(f[2], f[3]) >= 20 and tall >= 40) or kind:
        if typ == b'TREE' or TREE.search(edid):  # the trunk, at the reference
            f[0], f[1] = x, y
            f[2] = f[3] = min(f[2], f[3], 48)
            kind = 1
        if (kind == 0 and ba2_index and modl and
                max(f[2], f[3]) >= 360.0 and tall >= 240.0 and
                abs(ax) < 0.15 and abs(ay) < 0.15 and
                not SKIP_NIF.search(edid) and not SKIP_NIF.search(modl)):
            cached = analyze_base_nif(base, bounds, modl)
            if cached is not None:
                sub_boxes, roof_slabs = cached
                rx, ry = right(heading)
                fx, fy = forward(heading)
                hdg = heading % 360
                if sub_boxes:
                    replaced_instances += 1
                    for sb in sub_boxes:
                        wx = x + (rx * sb['cx'] + fx * sb['cy']) * scale
                        wy = y + (ry * sb['cx'] + fy * sb['cy']) * scale
                        whx = sb['halfX'] * scale
                        why = sb['halfY'] * scale
                        if whx > 0.0 and why > 0.0:
                            obstacles.append(([wx, wy, whx, why, hdg, f[5], f[6]], base, 0))
                            reclaimed_sub_boxes += 1
                else:
                    obstacles.append((f, base, kind))
                for rs in roof_slabs:
                    wx = x + (rx * rs['cx'] + fx * rs['cy']) * scale
                    wy = y + (ry * rs['cx'] + fy * rs['cy']) * scale
                    whx = rs['halfX'] * scale
                    why = rs['halfY'] * scale
                    wz0 = z + rs['zMin'] * scale
                    wz1 = z + rs['zMax'] * scale
                    if whx >= 64.0 and why >= 64.0 and wz0 > -5000.0:
                        whx = min(whx, 2000.0)
                        why = min(why, 2000.0)
                        rooftops.append([wx, wy, whx, why, hdg, wz0, max(wz0 + 1.0, wz1)])
                return
        obstacles.append((f, base, kind))


for base, pos, scale in refs:
    add(base, pos[0], pos[1], pos[2], math.degrees(pos[5]), scale,
        abs(wrap_rad(pos[3])), abs(wrap_rad(pos[4])))

if ba2_fh is not None:
    ba2_fh.close()

# The worldspace's landscape runs far past the playable land (empty sea and hills round the
# map): only cells with something placed in them, and the cells next to those, are kept.
used = set()
for f in floors + [o[0] for o in obstacles] + roads:
    used.add((math.floor(f[0] / 4096), math.floor(f[1] / 4096)))
near = {(cx + dx, cy + dy) for cx, cy in used for dx in (-1, 0, 1) for dy in (-1, 0, 1)}
land = {c: h for c, h in land.items() if c in near}


# One stands only on what is near some land: a footprint whose centre is off every cell
# with landscape (out at sea) is left out.
def on_land(f):
    return (math.floor(f[0] / 4096), math.floor(f[1] / 4096)) in land


floors = [f for f in floors if on_land(f)]
obstacles = [o for o in obstacles if on_land(o[0])]
roads = [r for r in roads if (math.floor(r[0] / 4096), math.floor(r[1] / 4096)) in land]
rooftops = [r for r in rooftops if on_land(r)]

with open(out, 'wb') as fh:
    fh.write(struct.pack('<4sIfIIII', b'DPLW', 2, default_water, len(land), len(floors), len(obstacles), len(roads)))
    clipped = 0
    for (cx, cy), h in sorted(land.items()):
        flat = [v for line in h for v in line]
        base_h = min(flat)
        vals = []
        for v in flat:
            d = round(v - base_h)
            if d > 65535:
                clipped += 1
                d = 65535
            vals.append(d)
        fh.write(struct.pack('<hhff', cx, cy, water.get((cx, cy), default_water), base_h))
        fh.write(struct.pack('<1089H', *vals))

    def u16(v):
        return max(0, min(65535, round(v)))

    def pack_shape(cx, cy, zmin, hx, hy, heading, tall):
        return struct.pack('<3f4H', cx, cy, zmin, u16(hx), u16(hy), u16(tall),
                           u16((heading % 360) * 100) % 36000)

    def shape(f):
        return pack_shape(f[0], f[1], f[5], f[2], f[3], f[4], f[6] - f[5])

    for f in floors:
        fh.write(shape(f))
    for f, base_fid, kind in obstacles:
        fh.write(shape(f) + struct.pack('<B', kind))
    for r in roads:
        fh.write(struct.pack('<7f', *r))
    fh.write(struct.pack('<I', len(rooftops)))
    for rt in rooftops:
        fh.write(shape(rt))

kinds = [0, 0, 0, 0]
for _, _, k in obstacles:
    kinds[k] += 1
out_bytes = os.path.getsize(out)
print(
    len(land), 'cells,', len(floors), 'floors,', len(obstacles),
    'obstacles (things, trees, furniture, containers:', kinds, '),',
    len(roads), 'road lines,', len(rooftops), 'rooftops; default water',
    default_water, '; heights clipped', clipped
)
print(
    f'NIF v2: {len(nif_cache)} bases analyzed ({decomposed_bases} decomposed, '
    f'{rooftop_bases} with rooftops, {nif_errors} errors); '
    f'{replaced_instances} building instances replaced -> {reclaimed_sub_boxes} sub-boxes; '
    f'{len(rooftops)} rooftops emitted; output {out_bytes:,} bytes ({out_bytes / (1024 * 1024):.2f} MB)'
)
