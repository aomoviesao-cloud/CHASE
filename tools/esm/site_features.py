"""What stands round every post and held sector, read the way a soldier would (Fallout4.esm,
read-only): the walls and what they are made of (wood, brick, concrete, metal, junk) and
whether they are ruined, the streets (every road and street piece, crossings too: world.bin's
road lines leave the crossings out), the decks of wrecks standing in the water (from the
navmesh: world.bin knows no deck), and how Bethesda patched walls: for each wall model, the
boards and sheets it nailed on, in that wall's own frame, so the planner can patch the same
wall the same way wherever it stands near a post.

usage:
  site_features.py <Fallout4.esm> <roads.json> <zones.json> <road_pieces.json> <features.json>
"""
import collections
import json
import math
import os
import re
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import chokes  # noqa: E402  (the navmesh reader)

COMMONWEALTH = 0x3C
NODE_REACH = 1900.0
ZONE_REACH = 3200.0

MATERIALS = ['other', 'wood', 'brick', 'concrete', 'metal', 'junk']
MAT = [
    ('junk', re.compile(r'Junk|Scrap|Shanty', re.I)),
    ('wood', re.compile(r'Wood|Shack|Plank|Plywood|Barn|Shed|Picket|Log(?!o)|Timber|Cabin|Farm|Lumber|Board', re.I)),
    ('brick', re.compile(r'Brick|Brownstone|Downtown|Dtn|Hotel|Storefront|Apartment|Tenement|Church|Victorian|Bld(?!.*(Concrete|Metal))', re.I)),
    ('concrete', re.compile(r'Concrete|Cement|Overpass|Highway|Hwy|Jersey|Bunker|Military|Pillar|Stone', re.I)),
    ('metal', re.compile(r'Metal|Container|Steel|Corrugated|Train|Truck|Car(?![a-z])|Bus|Tank|Trailer|Silo|Hangar', re.I)),
]
RUIN = re.compile(r'Ruin|Broken|Brkn|Dmg|Damaged|Destroyed|Collapsed|Hole|Rubble|Burnt|Burned|Frame|Gutted', re.I)
NOT_WALL = re.compile(r'Tree|Rock|Boulder|Cliff|Bush|Shrub|Grass|Weed|Vine|Ivy|Mist|Fog|Water|Puddle|Decal|Light|Lamp|'
                      r'Sign|Billboard|Flag|Banner|Pole|Wire|Cable|Pipe|Marker|Trigger|FX|Sky|Cloud|Bridge|Road|Street|Sidewalk|'
                      r'Curb|Rubble|Debris|Trash|Leaves|Root|Stump|Fern|Moss|Dirt|Mud|Sand', re.I)
STREET = re.compile(r'(?<!Side)(Road|Street|Alley|Intersection|Crosswalk|Asphalt)', re.I)
NOT_STREET = re.compile(r'Sidewalk|Sign|Barrier|Bridge|Overpass|Pillar|Rail|Curb|Debris|Cone|Wall|Ramp|Hwy|Highway', re.I)
REPAIR = re.compile(r'Plank|Plywood|Board(?!walk)|Boarded|SheetMetal|MetalSheet|Corrugated(?!Wall)|Tarp|PatchWall', re.I)
BASE_TYPES = {b'STAT', b'SCOL', b'MSTT'}


def subs(buf):
    i, big = 0, None
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        if t == b'XXXX':
            big = struct.unpack_from('<I', buf, i + 6)[0]
            i += 6 + n
            continue
        if big is not None:
            n, big = big, None
        yield t, buf[i + 6:i + 6 + n]
        i += 6 + n


def strip(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))


def read_esm(esm):
    data = open(esm, 'rb').read()
    bases, refs, water, land = {}, [], {}, {}
    state = {'cell': None}

    def body(p, size, flags):
        b = data[p + 24:p + 24 + size]
        return zlib.decompress(b[4:]) if flags & 0x40000 else b

    def walk(s, e, world):
        p = s
        while p < e:
            typ = data[p:p + 4]
            size = struct.unpack_from('<I', data, p + 4)[0]
            if typ == b'GRUP':
                label, gt = struct.unpack_from('<Ii', data, p + 8)
                walk(p + 24, p + size, label if gt == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from('<II', data, p + 8)
            if typ == b'WRLD' and fid == COMMONWEALTH:
                for t, v in subs(body(p, size, flags)):
                    if t == b'DNAM':
                        water['default'] = struct.unpack_from('<2f', v)[1]  # cells without XCLW
            elif typ in BASE_TYPES:
                edid, ob = '', None
                for t, v in subs(body(p, size, flags)):
                    if t == b'EDID':
                        edid = v.rstrip(b'\0').decode('latin1')
                    elif t == b'OBND':
                        ob = struct.unpack_from('<6h', v)
                if ob:
                    bases[fid] = (edid, ob)
            elif world == COMMONWEALTH and typ == b'CELL':
                cell, wat, cflags = None, None, None
                for t, v in subs(body(p, size, flags)):
                    if t == b'XCLC':
                        cell = struct.unpack_from('<2i', v)
                    elif t == b'XCLW':
                        wat = struct.unpack_from('<f', v)[0]
                    elif t == b'DATA' and v:
                        cflags = struct.unpack_from('<H', v)[0] if len(v) >= 2 else v[0]
                state['cell'] = cell
                if cell:
                    # "has water" (DATA 0x2) off: none; else its own height or the default
                    if cflags is not None and not cflags & 0x2:
                        water[cell] = None
                    elif wat is not None and abs(wat) < 1e6:
                        water[cell] = wat
            elif world == COMMONWEALTH and typ == b'LAND' and state['cell'] and state['cell'] not in land:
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
                        land[state['cell']] = h
            elif world == COMMONWEALTH and typ == b'REFR' and not flags & 0x820:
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
            p += 24 + size

    walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)
    return bases, refs, water, land


def land_at(land, x, y):
    cx, cy = math.floor(x / 4096.0), math.floor(y / 4096.0)
    h = land.get((cx, cy))
    if not h:
        return None
    u, v = (x - cx * 4096.0) / 128.0, (y - cy * 4096.0) / 128.0
    i, j = min(31, max(0, int(u))), min(31, max(0, int(v)))
    return h[j][i]


def shape_of(ob, scale=1.0):
    x0, y0, z0, x1, y1, z1 = ob
    return [round((x1 - x0) / 2 * scale, 1), round((y1 - y0) / 2 * scale, 1), round((x0 + x1) / 2 * scale, 1),
            round((y0 + y1) / 2 * scale, 1), round((z1 - z0) * scale, 1), round(z0 * scale, 1), round(z1 * scale, 1)]


def material(edid):
    for name, rx in MAT:
        if rx.search(edid):
            return MATERIALS.index(name)
    return 0


def main():
    esm, roads_path, zones_path, pieces_path, out_path = sys.argv[1:6]
    nodes = json.loads(strip(open(roads_path, encoding='utf-8').read()))['nodes']
    zones = json.loads(strip(open(zones_path, encoding='utf-8').read()))
    zones = zones['zones'] if isinstance(zones, dict) else zones
    road_forms = {int(p['form'], 16) for p in json.loads(strip(open(pieces_path).read()))['roadPieces']}
    places = [(n['pos'][0], n['pos'][1], NODE_REACH) for n in nodes] + \
             [(z['center'][0], z['center'][1], ZONE_REACH) for z in zones if 'center' in z]
    grid = collections.defaultdict(list)
    for i, (x, y, r) in enumerate(places):
        for gx in range(int((x - r) // 2048), int((x + r) // 2048) + 1):
            for gy in range(int((y - r) // 2048), int((y + r) // 2048) + 1):
                grid[(gx, gy)].append(i)

    def near_place(x, y, pad=0.0):
        for i in grid.get((int(x // 2048), int(y // 2048)), ()):
            px, py, r = places[i]
            if math.hypot(x - px, y - py) <= r + pad:
                return True
        return False

    bases, refs, water, land = read_esm(esm)
    print(f'{len(bases)} bases, {len(refs)} refs', file=sys.stderr)
    base_index, base_list = {}, []

    def bidx(f):
        if f not in base_index:
            base_index[f] = len(base_list)
            base_list.append(f)
        return base_index[f]

    walls, streets, all_walls = [], [], []
    repairs = []
    for name, pos, scale in refs:
        b = bases.get(name)
        if not b:
            continue
        edid, ob = b
        sh = shape_of(ob, scale)
        x, y, z = pos[0], pos[1], pos[2]
        rot = math.degrees(pos[5]) % 360.0
        if REPAIR.search(edid):
            repairs.append((name, x, y, z, rot, scale, sh, math.degrees(pos[3]) % 360.0, math.degrees(pos[4]) % 360.0))
            continue
        is_street = name in road_forms or (STREET.search(edid) and not NOT_STREET.search(edid))
        if is_street:
            if near_place(x, y, max(sh[0], sh[1])):
                streets.append([round(x), round(y), round(z), round(rot, 1), bidx(name)])
            continue
        if sh[4] < 150 or max(sh[0], sh[1]) < 90 or NOT_WALL.search(edid):
            continue
        rec = [round(x), round(y), round(z), round(rot, 1), bidx(name), material(edid), 1 if RUIN.search(edid) else 0]
        all_walls.append((name, x, y, z, rot, scale, sh))
        if near_place(x, y, max(sh[0], sh[1])):
            walls.append(rec)
    print(f'{len(walls)} walls and {len(streets)} street pieces near posts and sectors', file=sys.stderr)

    # how Bethesda patched each wall model: the boards near a wall, in the wall's frame
    wgrid = collections.defaultdict(list)
    for k, w in enumerate(all_walls):
        wgrid[(int(w[1] // 1024), int(w[2] // 1024))].append(k)

    def local(wx, wy, wrot, x, y):
        h = math.radians(wrot)
        dx, dy = x - wx, y - wy
        # game rotation: clockwise from north; local x = right, y = forward
        return dx * math.cos(h) - dy * math.sin(h), dx * math.sin(h) + dy * math.cos(h)

    by_wall = collections.defaultdict(list)
    for rp in repairs:
        name, x, y, z, rot, scale, sh = rp[:7]
        best = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for k in wgrid.get((int(x // 1024) + dx, int(y // 1024) + dy), ()):
                    w = all_walls[k]
                    lx, ly = local(w[1], w[2], w[4], x, y)
                    ws = w[6]
                    # within 60 of the wall's box (a board nailed on it, or in its gap)
                    ex = max(0.0, abs(lx - ws[2]) - ws[0])
                    ey = max(0.0, abs(ly - ws[3]) - ws[1])
                    d = math.hypot(ex, ey)
                    if d <= 60 and ws[5] - 40 <= z - w[3] <= ws[6] + 40 and (best is None or d < best[0]):
                        best = (d, k, lx, ly)
        if best:
            _, k, lx, ly = best
            w = all_walls[k]
            by_wall[k].append([bidx(name), round(lx), round(ly), round(z - w[3]), round((rot - w[4]) % 360.0, 1),
                               round(scale, 2), round(rp[7], 1), round(rp[8], 1)])
    templates = collections.defaultdict(list)
    for k, pieces in by_wall.items():
        if 1 <= len(pieces) <= 12:
            templates[all_walls[k][0]].append(pieces)
    templates = {f: sorted(ex, key=len, reverse=True)[:4] for f, ex in templates.items()}
    print(f'{sum(len(v) for v in by_wall.values())} boards on {len(by_wall)} walls; templates for {len(templates)} wall models',
          file=sys.stderr)
    for f in templates:
        bidx(f)

    # the boards a wood line is built of: the most used whole planks and plywood sheets
    use = collections.Counter(r[0] for r in repairs)
    palette = [f for f, _ in use.most_common(40)
               if re.search(r'Plank|Plywood', bases[f][0], re.I) and not re.search(r'Brkn|Broken|Door', bases[f][0], re.I)][:6]
    palette_broken = [f for f, _ in use.most_common(60) if re.search(r'Brkn', bases[f][0], re.I)][:6]
    for f in palette + palette_broken:
        bidx(f)

    # decks: places mostly on water (a wreck), the navmesh's flat floor above the water
    decks = []
    wet_zones = []
    for z in zones:
        if 'center' not in z:
            continue
        cx, cy = z['center']
        wet = tot = 0
        for a in range(0, 360, 15):
            for rr in (300, 900, 1500, 2100, 2700):
                x, y = cx + rr * math.sin(math.radians(a)), cy + rr * math.cos(math.radians(a))
                h = land_at(land, x, y)
                w = water.get((math.floor(x / 4096), math.floor(y / 4096)), water.get('default'))
                if h is None:
                    continue
                tot += 1
                wet += 1 if (w is not None and h < w) else 0
        if tot and wet / tot >= 0.25:
            print(f"  {z['id']}: {wet}/{tot} points under water", file=sys.stderr)
        if tot and wet / tot >= 0.6:
            wet_zones.append({'id': z['id'], 'pos': [cx, cy, 0.0]})
    if wet_zones:
        meshes = chokes.read_navmeshes(esm, wet_zones, ZONE_REACH)
        for fid, (verts, tris, _) in meshes.items():
            for t in tris:
                if max(t[0], t[1], t[2]) >= len(verts):
                    continue
                a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
                mx, my, mz = (a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3
                if not any(math.hypot(mx - zz['pos'][0], my - zz['pos'][1]) <= ZONE_REACH for zz in wet_zones):
                    continue
                ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
                vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
                nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
                ln = math.sqrt(nx * nx + ny * ny + nz * nz)
                if ln < 1e-6 or abs(nz) / ln < 0.97 or 0.5 * ln < 1500:
                    continue
                w = water.get((math.floor(mx / 4096), math.floor(my / 4096)), water.get('default'))
                h = land_at(land, mx, my)
                if w is None or h is None or not (h < w and mz > w + 40):
                    continue
                xs, ys = [a[0], b[0], c[0]], [a[1], b[1], c[1]]
                hx, hy = (max(xs) - min(xs)) * 0.3, (max(ys) - min(ys)) * 0.3
                if min(hx, hy) < 20:
                    continue
                decks.append([round(mx), round(my), round(mz), round(hx), round(hy)])
    print(f'{len(wet_zones)} sectors mostly on water ({", ".join(z["id"] for z in wet_zones)}): {len(decks)} deck patches',
          file=sys.stderr)

    out = {
        'comment': 'tools/esm/site_features.py: walls [x, y, z, rot, base, material, ruined] (material: ' +
                   ', '.join(f'{i} {m}' for i, m in enumerate(MATERIALS)) + '); streets [x, y, z, rot, base]; '
                   'decks [x, y, z, halfX, halfY] (a wreck\'s floor over the water); bases [form, halfX, halfY, offX, '
                   'offY, height, minZ, maxZ]; templates: wall base form -> examples of boards [base, dx, dy, dz, yaw, '
                   'scale, angleX, angleY] in the wall\'s frame; palette: boards a wood line is built of (whole, broken)',
        'bases': [[f'0x{f:08X}'] + shape_of(bases[f][1]) for f in base_list],
        'walls': walls,
        'streets': streets,
        'decks': decks,
        'templates': {f'0x{f:08X}': ex for f, ex in templates.items()},
        'palette': [f'0x{f:08X}' for f in palette],
        'paletteBroken': [f'0x{f:08X}' for f in palette_broken],
    }
    with open(out_path, 'w', encoding='utf-8') as f:
        json.dump(out, f, separators=(',', ':'))
    print(f'wrote {out_path}: {os.path.getsize(out_path)} bytes; palette ' +
          ', '.join(bases[f][0] for f in palette), file=sys.stderr)


if __name__ == '__main__':
    main()
