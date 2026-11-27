"""Adds each site's grounds to data/DPLC/sites.json: the Commonwealth's exterior cells
(4096 x 4096, by grid) that carry the site's own Location in Fallout4.esm, within
GROUND_MAX of its map marker (a Location named for a whole district would claim too
much). The war map gives a place these cells as its grounds (seen 2026-11-21: the
Gunners' Quincy sector covered part of the Atom Cats' yard, the Atom Cats holding only
2000 round their marker). Only rewrites the "grounds" field of each line.
usage: site_grounds.py <Fallout4.esm> <sites.json>"""
import math, re, struct, sys, zlib

esm, sites_path = sys.argv[1:3]
data = open(esm, 'rb').read()
CELL = 4096.0
GROUND_MAX = 6000.0  # a ground cell's centre at most this far from the marker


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


cells_of = {}  # LCTN fid -> [(gx, gy)]


def walk(start, end, world):
    p = start
    while p < end:
        typ = data[p:p + 4]
        size = struct.unpack_from('<I', data, p + 4)[0]
        if typ == b'GRUP':
            label, gtype = struct.unpack_from('<Ii', data, p + 8)
            walk(p + 24, p + size, label if gtype == 1 else world)
            p += size
            continue
        flags = struct.unpack_from('<I', data, p + 8)[0]
        if typ == b'CELL' and world == 0x3C:
            grid = loc = None
            for t, v in subs(body(p, size, flags)):
                if t == b'XCLC' and len(v) >= 8:
                    grid = struct.unpack_from('<ii', v)
                elif t == b'XLCN' and len(v) >= 4:
                    loc = struct.unpack_from('<I', v)[0]
            if grid and loc:
                cells_of.setdefault(loc, []).append(grid)
        p += 24 + size


walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)

lines = open(sites_path, encoding='utf-8').read().split('\n')
site_re = re.compile(r'^\s*\{"id": "([^"]+)".*"pos": \[(-?\d+), (-?\d+)\]')
loc_re = re.compile(r'"location": "Fallout4\.esm\|0x([0-9A-Fa-f]+)"')
with_grounds = 0
for i, l in enumerate(lines):
    m = site_re.match(l)
    if not m:
        continue
    l = re.sub(r', "grounds": \[\[.*?\]\]', '', l)
    lm = loc_re.search(l)
    x, y = float(m.group(2)), float(m.group(3))
    cells = []
    # a place with its own "reach" (a ship: its Location's cells are the whole yard round
    # it) holds only that much round itself: no cells
    if lm and '"reach":' not in l:
        for gx, gy in sorted(set(cells_of.get(int(lm.group(1), 16), []))):
            if math.hypot((gx + 0.5) * CELL - x, (gy + 0.5) * CELL - y) <= GROUND_MAX:
                cells.append((gx, gy))
    if cells:
        with_grounds += 1
        l = re.sub(r'\}(,?)\s*$', ', "grounds": [%s]}\\1' % ', '.join('[%d, %d]' % c for c in cells), l)
        if m.group(1) in sys.argv[3:]:
            print(m.group(1), cells, file=sys.stderr)
    lines[i] = l
open(sites_path, 'w', encoding='utf-8', newline='').write('\n'.join(lines))
print('%d exterior cells carry %d Locations; %d sites have grounds' %
      (sum(len(v) for v in cells_of.values()), len(cells_of), with_grounds), file=sys.stderr)
