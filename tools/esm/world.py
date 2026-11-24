"""Writes the whole Commonwealth as the planner needs it to world.bin: the landscape of
every exterior cell (LAND), the water level of each cell, and every solid thing placed in
Fallout4.esm as a footprint seen from above: road pieces (as centre lines), floors laid on
the land (slabs, lots, decks) and obstacles (buildings, walls, rocks, tree trunks,
furniture, containers). In the game most vanilla statics are precombined and never loaded
as references, so the DLL cannot see them; it adds the loaded references (other mods'
objects) to these. Static collections (SCOL) are opened up into their parts.

Binary, little endian (read by core/src/world.cpp, loadWorld):
  "DPLW", u32 version (1), f32 default water, u32 cells, u32 floors, u32 obstacles, u32 roads
  cell:     i16 cx, i16 cy, f32 water, f32 base, u16[33*33] heights above base, rows along +y
  floor:    f32 centre x, centre y, z min; u16 half x, half y, height (z max = z min +
            height: its top), heading x 100 (game degrees, half sizes along its own axes)
  obstacle: as a floor, then u8 kind (0 thing, 1 tree trunk, 2 furniture, 3 container)
  road:     f32[7] ax, ay, bx, by, half width, z min, z max (a stretch of centre line)
Built, not kept in git: `xmake dplc-world` writes data/DPLC/world.bin from the game's own
Fallout4.esm.
usage: world.py <Fallout4.esm> <road_pieces.json> <out.bin>"""
import json, math, re, struct, sys, zlib

esm, pieces_path, out = sys.argv[1:4]
data = open(esm, 'rb').read()


def strip_comments(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))


road_forms = {int(p['form'], 16): p['edid'] for p in json.loads(strip_comments(open(pieces_path).read()))['roadPieces']}
CROSSING = re.compile(r'3Way|4Way|RoadInt|AlleyY|RoadY')
SOLID = {b'STAT', b'SCOL', b'MSTT', b'FURN', b'CONT', b'TREE', b'DOOR', b'FLOR', b'TERM', b'ACTI'}
GROUND = re.compile(r'Cliff|Shrub|Bush|Fern|Grass|Weed|Ivy|Vine|Leaves|Decal|Plant|Moss|Roots|Dirt|Mud|Puddle', re.I)
TREE = re.compile(r'Tree|Trunk|Stump', re.I)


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
            cell, wat = None, None
            for t, v in subs(body(p, size, flags)):
                if t == b'XCLC':
                    cell = struct.unpack_from('<2i', v)
                elif t == b'XCLW':
                    wat = struct.unpack_from('<f', v)[0]
            if cell and wat is not None and abs(wat) < 1e6:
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
            bounds, parts, part, edid = None, [], None, ''
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID':
                    edid = v.rstrip(b'\0').decode('latin1')
                elif t == b'OBND':
                    bounds = struct.unpack_from('<6h', v)
                elif t == b'ONAM':
                    part = struct.unpack_from('<I', v)[0]
                elif t == b'DATA' and typ == b'SCOL' and part is not None:
                    for k in range(len(v) // 28):
                        parts.append((part, struct.unpack_from('<7f', v, k * 28)))
            bases[fid] = (typ, bounds, parts, edid)
        p += 24 + size


walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)


def right(h):
    r = math.radians(h)
    return (math.cos(r), -math.sin(r))


def forward(h):
    r = math.radians(h)
    return (math.sin(r), math.cos(r))


def footprint(bounds, x, y, z, heading, scale):
    x0, y0, z0, x1, y1, z1 = bounds
    ox, oy = (x0 + x1) / 2 * scale, (y0 + y1) / 2 * scale
    rx, ry = right(heading)
    fx, fy = forward(heading)
    return [x + rx * ox + fx * oy, y + ry * ox + fy * oy, (x1 - x0) / 2 * scale, (y1 - y0) / 2 * scale,
            heading % 360, z + z0 * scale, z + z1 * scale]


floors, obstacles, roads = [], [], []


def add(base, x, y, z, heading, scale):
    if base not in bases or base < 0x800:  # hard-coded markers
        return
    typ, bounds, parts, edid = bases[base]
    if typ == b'SCOL' and parts:
        for part, (px, py, pz, _, _, prz, ps) in parts:
            rx, ry = right(heading)
            fx, fy = forward(heading)
            add(part, x + (rx * px + fx * py) * scale, y + (ry * px + fy * py) * scale, z + pz * scale,
                heading + math.degrees(prz), scale * ps)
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

        def seg(ax, ay, bx, by, w):  # local points -> world centre line
            roads.append([x + (rx * ax + fx * ay) * scale, y + (ry * ax + fy * ay) * scale,
                          x + (rx * bx + fx * by) * scale, y + (ry * bx + fy * by) * scale, w] + zr)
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
        obstacles.append((f, base, kind))


for base, pos, scale in refs:
    add(base, pos[0], pos[1], pos[2], math.degrees(pos[5]), scale)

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

with open(out, 'wb') as fh:
    fh.write(b'DPLW')
    fh.write(struct.pack('<IfIIII', 1, default_water, len(land), len(floors), len(obstacles), len(roads)))
    clipped = 0
    for (cx, cy), h in sorted(land.items()):
        flat = [v for line in h for v in line]
        base = min(flat)
        vals = []
        for v in flat:
            d = round(v - base)
            if d > 65535:
                clipped += 1
                d = 65535
            vals.append(d)
        fh.write(struct.pack('<hhff', cx, cy, water.get((cx, cy), default_water), base))
        fh.write(struct.pack('<1089H', *vals))
    def u16(v):
        return max(0, min(65535, round(v)))

    def shape(f):
        return struct.pack('<3f4H', f[0], f[1], f[5], u16(f[2]), u16(f[3]), u16(f[6] - f[5]),
                           u16((f[4] % 360) * 100) % 36000)
    for f in floors:
        fh.write(shape(f))
    for f, base, kind in obstacles:
        fh.write(shape(f) + struct.pack('<B', kind))
    for r in roads:
        fh.write(struct.pack('<7f', *r))

kinds = [0, 0, 0, 0]
for _, _, k in obstacles:
    kinds[k] += 1
print(len(land), 'cells,', len(floors), 'floors,', len(obstacles), 'obstacles (things, trees, furniture, containers:',
      kinds, '),', len(roads), 'road lines; default water', default_water, '; heights clipped', clipped)
