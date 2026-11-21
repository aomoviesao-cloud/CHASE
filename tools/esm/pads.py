"""Writes the real ground round every roads.json node and sites.json place in Fallout4.esm
to ground.json: a grid of heights (the landscape, LAND, or a floor laid on it: road
pieces, slabs) and, for each node, a pad: the nearest flat, dry spot clear of what stands
there, where a post can stand when no road piece is near. Map markers often float above
the ground (Neponset Park's stands 400 up), so their height is no ground to build on.
usage: pads.py <Fallout4.esm> <roads.json> <sites.json> <road_pieces.json> <out.json>"""
import json, math, re, struct, sys, zlib

esm, roads_path, sites_path, pieces_path, out = sys.argv[1:6]
STEP, HALF = 128, 12            # grid: 25 x 25 points, 128 apart (3072 across)
PAD_RADIUS = 320.0              # a post's core (the planner nudges the rest round what stands there)
PAD_SEARCH = 1400.0             # how far from the node a pad may be
PAD_FLAT = 128.0                # highest minus lowest ground under it
PAD_BLOCK = 100.0               # smaller things do not stop a pad (the planner works round them)
PAD_CLEAR = 220.0               # the core kept clear of bigger things
data = open(esm, 'rb').read()

def strip_comments(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))

nodes = json.loads(strip_comments(open(roads_path, encoding='utf-8').read()))['nodes']
sites = json.loads(strip_comments(open(sites_path, encoding='utf-8').read()))
sites = sites['sites'] if isinstance(sites, dict) else sites
road_forms = {int(p['form'], 16) for p in json.loads(strip_comments(open(pieces_path).read()))['roadPieces']}
places = [(n['id'], n['pos'][0], n['pos'][1], True, n['pos'][2] if len(n['pos']) > 2 else None) for n in nodes]
places += [(s['id'], s['pos'][0], s['pos'][1], False, s.get('z')) for s in sites if 'pos' in s]
# and along every road as the map draws it (data/DPLC/road_paths.json), every 2800: an
# ambush on the road stands on the ground too (seen 2026-11-21: the SOS marker sat under
# the ground, at a height between two nodes)
import os
paths_file = os.path.join(os.path.dirname(roads_path), 'road_paths.json')
if os.path.exists(paths_file):
    for road in json.loads(strip_comments(open(paths_file, encoding='utf-8').read())).get('paths', []):
        pts = road.get('points', [])
        left = 0.0
        for (ax, ay), (bx, by) in zip(pts, pts[1:]):
            seg = math.hypot(bx - ax, by - ay)
            t = left
            while t < seg:
                f = t / seg
                places.append((f"road:{road['a']}:{road['b']}:{len(places)}", ax + (bx - ax) * f, ay + (by - ay) * f, False, None))
                t += 2800.0
            left = t - seg

SOLID = {b'STAT', b'SCOL', b'MSTT', b'FURN', b'CONT', b'TREE', b'DOOR', b'FLOR', b'TERM', b'ACTI'}
GROUND = re.compile(r'Cliff|Shrub|Bush|Fern|Grass|Weed|Ivy|Vine|Leaves|Decal|Plant|Moss|Roots|Dirt|Mud|Puddle', re.I)
TREE = re.compile(r'Tree|Trunk|Stump', re.I)

def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        yield t, buf[i+6:i+6+n]
        i += 6 + n

def body(p, size, flags):
    b = data[p+24:p+24+size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b

need = set()  # exterior cells whose landscape we read
for _, x, y, _, _ in places:
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            need.add((math.floor((x + dx * 2048) / 4096), math.floor((y + dy * 2048) / 4096)))

land = {}       # (cx, cy) -> 33 x 33 heights
water = {}      # (cx, cy) -> water height
default_water = 0.0
bases, refs = {}, []
cell = None
def walk(start, end, world):
    global cell, default_water
    p = start
    while p < end:
        typ = data[p:p+4]
        size = struct.unpack_from('<I', data, p+4)[0]
        if typ == b'GRUP':
            label, gtype = struct.unpack_from('<Ii', data, p+8)
            walk(p + 24, p + size, label if gtype == 1 else world)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p+8)
        if typ == b'WRLD' and fid == 0x3C:
            for t, v in subs(body(p, size, flags)):
                if t == b'DNAM': default_water = struct.unpack_from('<2f', v)[1]
        elif typ == b'CELL' and world == 0x3C:
            cell = None
            wat = None
            for t, v in subs(body(p, size, flags)):
                if t == b'XCLC': cell = struct.unpack_from('<2i', v)
                elif t == b'XCLW': wat = struct.unpack_from('<f', v)[0]
            if cell and wat is not None and abs(wat) < 1e6: water[cell] = wat
        elif typ == b'LAND' and world == 0x3C and cell in need and cell not in land:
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
        elif typ == b'REFR' and world == 0x3C and not flags & 0x800:
            name = pos = None
            scale = 1.0
            for t, v in subs(body(p, size, flags)):
                if t == b'NAME': name = struct.unpack_from('<I', v)[0]
                elif t == b'DATA': pos = struct.unpack_from('<6f', v)
                elif t == b'XSCL': scale = struct.unpack_from('<f', v)[0]
            if name and pos and (math.floor(pos[0] / 4096), math.floor(pos[1] / 4096)) in need:
                refs.append((name, pos, scale))
        elif typ in SOLID:
            bounds, parts, part, edid = None, [], None, ''
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID': edid = v.rstrip(b'\0').decode('latin1')
                elif t == b'OBND': bounds = struct.unpack_from('<6h', v)
                elif t == b'ONAM': part = struct.unpack_from('<I', v)[0]
                elif t == b'DATA' and typ == b'SCOL' and part is not None:
                    for k in range(len(v) // 28):
                        parts.append((part, struct.unpack_from('<7f', v, k * 28)))
            bases[fid] = (typ, bounds, parts, edid)
        p += 24 + size

walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)

def right(h):
    r = math.radians(h); return (math.cos(r), -math.sin(r))
def forward(h):
    r = math.radians(h); return (math.sin(r), math.cos(r))

floors, obstacles, roads = [], [], []   # footprints [cx, cy, hx, hy, heading, zmin, zmax]
def footprint(bounds, x, y, z, heading, scale):
    x0, y0, z0, x1, y1, z1 = bounds
    ox, oy = (x0 + x1) / 2 * scale, (y0 + y1) / 2 * scale
    rx, ry = right(heading); fx, fy = forward(heading)
    return [x + rx * ox + fx * oy, y + ry * ox + fy * oy, (x1 - x0) / 2 * scale, (y1 - y0) / 2 * scale,
            heading % 360, z + z0 * scale, z + z1 * scale]

def add(base, x, y, z, heading, scale):
    if base not in bases or base < 0x800:
        return
    typ, bounds, parts, edid = bases[base]
    if typ == b'SCOL' and parts:
        for part, (px, py, pz, _, _, prz, ps) in parts:
            rx, ry = right(heading); fx, fy = forward(heading)
            add(part, x + (rx * px + fx * py) * scale, y + (ry * px + fy * py) * scale, z + pz * scale,
                heading + math.degrees(prz), scale * ps)
        return
    if not bounds:
        return
    f = footprint(bounds, x, y, z, heading, scale)
    if base in road_forms:
        floors.append(f)
        roads.append(f)
        return
    if typ != b'SCOL' and GROUND.search(edid):
        return
    tall = f[6] - f[5]
    wide = min(f[2], f[3])
    # a slab, a lot, a deck laid on the ground: a floor (its top is where one stands)
    if tall < 64 and max(f[2], f[3]) >= 100:
        floors.append(f)
    # something broad and low walked over (a courtyard, a dirt mound, a ground chunk: the
    # Castle's yard is 1540 across, 203 high): no obstacle, and no floor either, as its
    # box top is its highest point, not where one stands (seen 2026-11-21: a mound 1540
    # across put Neponset's pad 123 over the grass)
    elif wide >= 200 and tall <= 300 and tall <= 0.5 * wide:
        pass
    elif max(f[2], f[3]) >= 20 and tall >= 40:
        if typ == b'TREE' or TREE.search(edid):
            f[0], f[1] = x, y
            f[2] = f[3] = min(f[2], f[3], 48)
        obstacles.append(f)

for base, pos, scale in refs:
    add(base, pos[0], pos[1], pos[2], math.degrees(pos[5]), scale)

def inside(f, x, y, margin=0.0):
    rx, ry = right(f[4]); fx, fy = forward(f[4])
    dx, dy = x - f[0], y - f[1]
    return abs(dx * rx + dy * ry) <= f[2] + margin and abs(dx * fx + dy * fy) <= f[3] + margin

def land_at(x, y):
    c = (math.floor(x / 4096), math.floor(y / 4096))
    h = land.get(c)
    if h is None:
        return None
    u, v = (x - c[0] * 4096) / 128.0, (y - c[1] * 4096) / 128.0
    i, j = min(int(u), 31), min(int(v), 31)
    fu, fv = u - i, v - j
    return (h[j][i] * (1 - fu) * (1 - fv) + h[j][i + 1] * fu * (1 - fv) +
            h[j + 1][i] * (1 - fu) * fv + h[j + 1][i + 1] * fu * fv)

def bucket(items):  # by cell, for speed
    out = {}
    for f in items:
        r = max(f[2], f[3]) * 1.5
        for cx in range(math.floor((f[0] - r) / 4096), math.floor((f[0] + r) / 4096) + 1):
            for cy in range(math.floor((f[1] - r) / 4096), math.floor((f[1] + r) / 4096) + 1):
                out.setdefault((cx, cy), []).append(f)
    return out
floor_at_cell, obstacle_at_cell = bucket(floors), bucket(obstacles)

STEP_UP = 150.0  # a surface this far above where we stand is still ours (kerbs, steps)
def surfaces(x, y):
    g = land_at(x, y)
    if g is None:
        return []
    out = [g]
    for f in floor_at_cell.get((math.floor(x / 4096), math.floor(y / 4096)), []):
        if f[6] >= g - 50 and inside(f, x, y):
            out.append(f[6])
    return out

# The ground as something dropped from just above z would find it: the highest surface
# (landscape or floor) no more than STEP_UP over z; none: the lowest. The same rule in the
# DLL (GroundMap::at).
def ground_at(x, y, z=None):
    s = surfaces(x, y)
    if not s:
        return None
    if z is None:
        return min(s)
    under = [h for h in s if h <= z + STEP_UP]
    return max(under) if under else min(s)

def water_at(x, y):
    return water.get((math.floor(x / 4096), math.floor(y / 4096)), default_water)

def blocked(x, y, r):
    for f in obstacle_at_cell.get((math.floor(x / 4096), math.floor(y / 4096)), []):
        # (one bigger than a block of town is the land itself: hills, rock faces, shores)
        if not PAD_BLOCK <= max(f[2], f[3]) <= 2000 or math.hypot(f[0] - x, f[1] - y) > r + math.hypot(f[2], f[3]):
            continue
        if inside(f, x, y, r):  # the round (as a square) touches it
            return True
    return False

def road_near(x, y):
    best, heading = 1e9, None
    for f in roads:
        d = math.hypot(f[0] - x, f[1] - y)
        if d < best:
            best, heading = d, f[4] + 90.0  # road kit pieces run along their own x axis
    return best, heading

why = {'flat': 0, 'water': 0, 'blocked': 0, 'unknown': 0}
def pad_for(nx, ny, nz):
    best = None
    steps = int(PAD_SEARCH // 96)
    for i in range(-steps, steps + 1):
        for j in range(-steps, steps + 1):
            x, y = nx + i * 96, ny + j * 96
            d = math.hypot(x - nx, y - ny)
            if d > PAD_SEARCH:
                continue
            zc = ground_at(x, y, nz)
            zs = [zc] + [None if zc is None else ground_at(x + a * PAD_RADIUS, y + b * PAD_RADIUS, zc) for a, b in
                         ((1, 0), (-1, 0), (0, 1), (0, -1), (0.7, 0.7), (-0.7, 0.7), (0.7, -0.7), (-0.7, -0.7))]
            if any(z is None for z in zs):
                why['unknown'] += 1
                continue
            flat = max(zs) - min(zs)
            if flat > PAD_FLAT:
                why['flat'] += 1
                continue
            if min(zs) < water_at(x, y) + 30:
                why['water'] += 1
                continue
            if blocked(x, y, PAD_CLEAR):
                why['blocked'] += 1
                continue
            score = d / PAD_SEARCH + 0.5 * flat / PAD_FLAT
            if best is None or score < best[0]:
                best = (score, x, y, zs[0])
    if not best:
        return None
    _, x, y, z = best
    dist, heading = road_near(x, y)
    if heading is None or dist > 2000:
        heading = math.degrees(math.atan2(nx - x, ny - y)) if (x, y) != (nx, ny) else 0.0
    return [round(x), round(y), round(z), round(heading % 360, 1)]

grids, pads, missing = [], 0, 0
used = set()  # floors round the places
for pid, x, y, is_node, z in places:
    x0, y0 = round(x / STEP) * STEP - HALF * STEP, round(y / STEP) * STEP - HALF * STEP
    hs = []
    for j in range(2 * HALF + 1):
        for i in range(2 * HALF + 1):
            g = land_at(x0 + i * STEP, y0 + j * STEP)
            hs.append(None if g is None else round(g))
    if all(h is None for h in hs):
        missing += 1
        continue
    fill = next(h for h in hs if h is not None)
    hs = [fill if h is None else h for h in hs]
    row = {'id': pid, 'x0': x0, 'y0': y0, 'water': round(water_at(x, y)), 'h': hs}
    if is_node:
        row['node'] = 1  # a road node (a place may share its id)
        pad = pad_for(x, y, z if z is not None else ground_at(x, y))
        if pad:
            row['pad'] = pad
            pads += 1
    grids.append(row)
    for cx in range(math.floor(x0 / 4096), math.floor((x0 + 2 * HALF * STEP) / 4096) + 1):
        for cy in range(math.floor(y0 / 4096), math.floor((y0 + 2 * HALF * STEP) / 4096) + 1):
            for f in floor_at_cell.get((cx, cy), []):
                if x0 - 600 <= f[0] <= x0 + 2 * HALF * STEP + 600 and y0 - 600 <= f[1] <= y0 + 2 * HALF * STEP + 600:
                    used.add(tuple(round(v) for v in (f[0], f[1], f[2], f[3], f[4], f[6])))

with open(out, 'w', newline='\n') as fh:
    fh.write('// The ground round each road node and place in Fallout4.esm, written by\n')
    fh.write('// tools/esm/pads.py. grids: the landscape from x0, y0, "step" apart, "n" a side, rows\n')
    fh.write('// along +y; a node\'s pad = [x, y, z, heading], a flat, dry, clear spot for a post.\n')
    fh.write('// floors: what is laid on the landscape (road pieces, slabs, lots): [centre x, centre y,\n')
    fh.write('// half x, half y, heading, top]. The ground at a point from height z is the highest\n')
    fh.write('// surface no more than "stepUp" over z (as a thing dropped there would land).\n')
    fh.write('{"step": %d, "n": %d, "stepUp": %d, "floors": [\n' % (STEP, 2 * HALF + 1, STEP_UP))
    fh.write(',\n'.join(json.dumps(list(f), separators=(',', ':')) for f in sorted(used)))
    fh.write('\n], "grids": [\n')
    fh.write(',\n'.join(json.dumps(g, separators=(',', ':')) for g in grids))
    fh.write('\n]}\n')
print(len(used), 'floors written')
print(len(grids), 'grids,', pads, 'pads,', missing, 'without landscape;', len(land), 'cells,',
      len(floors), 'floors,', len(obstacles), 'obstacles, default water', default_water)
print('spots turned down:', why)
for pid, x, y, _, z in places:
    if pid in ('neponset', 'andrew_station', 'sanctuary', 'concord'):
        g = next((g for g in grids if g['id'] == pid), None)
        print(pid, 'marker z', z, 'ground', round(ground_at(x, y, z)), 'land', round(land_at(x, y)),
              'pad', g.get('pad'), 'water', g['water'])
