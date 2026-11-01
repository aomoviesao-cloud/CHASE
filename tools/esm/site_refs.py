"""Writes what stands around every roads.json node in Fallout4.esm: the road surface
pieces (road_pieces.json) and the obstacles, as footprints, to site_refs.json. In the
game most vanilla statics are precombined and never loaded as references, so the DLL
cannot see them; it adds the references it does see (other mods' objects) to these.
Static collections (SCOL) are opened up into their parts.
Road: [ax, ay, bx, by, half width, z min, z max], a stretch of centre line. Road kit
pieces run along their own x axis through their origin, the asphalt across y; a
crossing (3Way/4Way/RoadInt/AlleyY/RoadY in its name) also runs along y.
Obstacle: [centre x, centre y, half x, half y, heading, z min, z max] (heading in game
degrees, half sizes along the object's own x and y axes).
usage: site_refs.py <Fallout4.esm> <roads.json> <road_pieces.json> <out.json> [radius=1500]"""
import json, math, re, struct, sys, zlib

esm, roads_path, pieces_path, out = sys.argv[1:5]
radius = float(sys.argv[5]) if len(sys.argv) > 5 else 1500.0
data = open(esm, 'rb').read()

def strip_comments(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))

nodes = json.loads(strip_comments(open(roads_path, encoding='utf-8').read()))['nodes']
road_forms = {int(p['form'], 16): p['edid'] for p in json.loads(strip_comments(open(pieces_path).read()))['roadPieces']}
CROSSING = re.compile(r'3Way|4Way|RoadInt|AlleyY|RoadY')

# Things that stand in the way; markers, lights, sounds, decals, items are not. Nor
# are ground meshes and plants without collision; a tree stands in the way only by
# its trunk (its bounds are the crown).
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

bases = {}   # fid -> (type, bounds or None, scol parts)
refs = []    # (base, pos, rot, scale)
def walk(start, end, world):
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
        if typ == b'REFR' and world == 0x3C and not flags & 0x800:  # not initially disabled
            name = pos = None
            scale = 1.0
            for t, v in subs(body(p, size, flags)):
                if t == b'NAME': name = struct.unpack_from('<I', v)[0]
                elif t == b'DATA': pos = struct.unpack_from('<6f', v)
                elif t == b'XSCL': scale = struct.unpack_from('<f', v)[0]
            if name and pos and any(math.hypot(pos[0] - n['pos'][0], pos[1] - n['pos'][1]) <= radius + 2500 for n in nodes):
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

def footprint(bounds, x, y, z, heading, scale):
    x0, y0, z0, x1, y1, z1 = bounds
    ox, oy = (x0 + x1) / 2 * scale, (y0 + y1) / 2 * scale
    rx, ry = right(heading); fx, fy = forward(heading)
    return [round(x + rx * ox + fx * oy), round(y + ry * ox + fy * oy), round((x1 - x0) / 2 * scale),
            round((y1 - y0) / 2 * scale), round(heading % 360, 1), round(z + z0 * scale), round(z + z1 * scale)]

pieces = []  # (is road, footprint)
def add(base, x, y, z, heading, scale):
    if base not in bases or base < 0x800:  # hard-coded markers
        return
    typ, bounds, parts, edid = bases[base]
    if typ == b'SCOL' and parts:
        for part, (px, py, pz, _, _, prz, ps) in parts:
            rx, ry = right(heading); fx, fy = forward(heading)
            wx = x + (rx * px + fx * py) * scale
            wy = y + (ry * px + fy * py) * scale
            add(part, wx, wy, z + pz * scale, heading + math.degrees(prz), scale * ps)
        return
    if not bounds:
        return
    if base in road_forms:
        x0, y0, z0, x1, y1, z1 = bounds
        rx, ry = right(heading); fx, fy = forward(heading)
        half = min(abs(y0) or 9999, abs(y1) or 9999, 600) * scale
        zr = [round(z + z0 * scale), round(z + z1 * scale)]
        def seg(ax, ay, bx, by, w):  # local points -> world centre line
            pieces.append((True, [round(x + (rx * ax + fx * ay) * scale), round(y + (ry * ax + fy * ay) * scale),
                                  round(x + (rx * bx + fx * by) * scale), round(y + (ry * bx + fy * by) * scale),
                                  round(w)] + zr))
        if CROSSING.search(road_forms[base]):
            half = min(half, 376 * scale)
            seg(0, y0, 0, y1, half)
        seg(x0, 0, x1, 0, half)
        return
    if typ != b'SCOL' and GROUND.search(edid):
        return
    f = footprint(bounds, x, y, z, heading, scale)
    if max(f[2], f[3]) >= 20 and f[6] - f[5] >= 40:
        if typ == b'TREE' or TREE.search(edid):  # the trunk, at the reference
            f[0], f[1] = round(x), round(y)
            f[2] = f[3] = min(f[2], f[3], 48)
        pieces.append((False, f))

for base, pos, scale in refs:
    add(base, pos[0], pos[1], pos[2], math.degrees(pos[5]), scale)

result = {}
for n in nodes:
    nx, ny = n['pos'][0], n['pos'][1]
    roads = [f for r, f in pieces if r and min(math.hypot(f[0] - nx, f[1] - ny), math.hypot(f[2] - nx, f[3] - ny),
                                                math.hypot((f[0] + f[2]) / 2 - nx, (f[1] + f[3]) / 2 - ny)) <= radius]
    obstacles = [f for r, f in pieces if not r and math.hypot(f[0] - nx, f[1] - ny) <= radius + max(f[2], f[3])]
    result[n['id']] = {'roads': roads, 'obstacles': obstacles}

with open(out, 'w', newline='\n') as fh:
    fh.write('// What stands around each road node in Fallout4.esm, written by tools/esm/site_refs.py.\n')
    fh.write('// [centre x, centre y, half x, half y, heading, z min, z max] per footprint.\n{\n')
    rows = []
    for nid, v in result.items():
        rows.append(f'  "{nid}": {{"roads": {json.dumps(v["roads"], separators=(",", ":"))},\n'
                    f'    "obstacles": {json.dumps(v["obstacles"], separators=(",", ":"))}}}')
    fh.write(',\n'.join(rows) + '\n}\n')
print(len(result), 'nodes,', sum(len(v['roads']) for v in result.values()), 'road pieces,',
      sum(len(v['obstacles']) for v in result.values()), 'obstacles')
print('drumlin_diner roads:', result.get('drumlin_diner', {}).get('roads'))
