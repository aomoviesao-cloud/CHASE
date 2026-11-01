"""Adds a "location" (LCTN) to every roads.json node that has none: the Location of
the Commonwealth exterior cell the node stands in (CELL XCLC grid -> XLCN), so the
holotape marker can name it. Prints what it picked.
usage: node_locations.py <Fallout4.esm> <Fallout4_en.STRINGS> <roads.json>"""
import json, re, struct, sys, zlib

esm, strings, roads = sys.argv[1:]
data = open(esm, 'rb').read()

sb = open(strings, 'rb').read()
cnt = struct.unpack_from('<I', sb, 0)[0]
base = 8 + cnt * 8
names = {}
for i in range(cnt):
    sid, off = struct.unpack_from('<II', sb, 8 + i * 8)
    names[sid] = sb[base + off:sb.index(b'\0', base + off)].decode('cp1252', 'replace')

def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        yield t, buf[i+6:i+6+n]
        i += 6 + n

def body(p, size, flags):
    b = data[p+24:p+24+size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b

cell_loc = {}   # (gx, gy) -> LCTN
loc_name = {}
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
        if typ == b'CELL' and world == 0x3C:
            grid = loc = None
            for t, v in subs(body(p, size, flags)):
                if t == b'XCLC': grid = struct.unpack_from('<ii', v)
                elif t == b'XLCN': loc = struct.unpack_from('<I', v)[0]
            if grid and loc:
                cell_loc[grid] = loc
        elif typ == b'LCTN':
            for t, v in subs(body(p, size, flags)):
                if t == b'FULL' and len(v) == 4:
                    loc_name[fid] = names.get(struct.unpack_from('<I', v)[0], '?')
        p += 24 + size

walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)

text = open(roads, encoding='utf-8').read()
out = []
for line in text.split('\n'):
    m = re.match(r'\s*(\{"id": "([^"]+)".*"pos": \[(-?\d+), (-?\d+)(?:, -?\d+)?\].*)\}(,?)\s*$', line)
    if m and '"location"' not in line:
        x, y = int(m.group(3)), int(m.group(4))
        gx, gy = x // 4096, y // 4096
        loc = cell_loc.get((gx, gy))
        if not loc:  # a cell without a Location: the nearest neighbour that has one
            ring = [(gx + dx, gy + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if (dx, dy) != (0, 0)]
            ring.sort(key=lambda c: ((c[0] + 0.5) * 4096 - x) ** 2 + ((c[1] + 0.5) * 4096 - y) ** 2)
            loc = next((cell_loc[c] for c in ring if c in cell_loc), None)
        if loc:
            line = line.replace('}' + m.group(5), f', "location": "Fallout4.esm|0x{loc:08X}"}}' + m.group(5), 1)
            print(f'{m.group(2)}: {loc_name.get(loc, "?")} 0x{loc:08X}')
        else:
            print(f'{m.group(2)}: no location')
    out.append(line)
open(roads, 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
