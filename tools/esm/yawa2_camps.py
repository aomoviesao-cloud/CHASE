"""Writes data/DPLC/footholds.json: the Minutemen camps (waystations) that You and What
Army 2 places in the Commonwealth. Its references there hang on a few enable markers
(one per stage of the Minutemen's rebuilding); each tight group of them is a camp. In
play the game layer asks whether a camp's marker is enabled: then it is ours.
usage: yawa2_camps.py <YouAndWhatArmy2.esm> <sites.json> <footholds.json>"""
import collections, json, math, re, struct, sys, zlib

esm, sites_path, out_path = sys.argv[1:4]
PLUGIN = 'YouAndWhatArmy2.esm'
LINK = 1500.0      # refs this close belong to one camp
MIN_REFS = 30      # fewer is not a camp (signs, a lone marker)
data = open(esm, 'rb').read()


def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        yield t, buf[i + 6:i + 6 + n]
        i += 6 + n


hdr = struct.unpack_from('<I', data, 4)[0]
own = sum(1 for t, _ in subs(data[24:24 + hdr]) if t == b'MAST')  # its own forms' load index
refs = []  # (x, y, enable parent, opposite)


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
        flags, fid = struct.unpack_from('<II', data, p + 8)
        if typ == b'REFR' and world == 0x3C and fid >> 24 == own:
            body = data[p + 24:p + 24 + size]
            if flags & 0x40000:
                body = zlib.decompress(body[4:])
            pos = par = None
            opposite = False
            for t, v in subs(body):
                if t == b'DATA':
                    pos = struct.unpack_from('<2f', v)
                elif t == b'XESP' and len(v) >= 8:
                    par, f = struct.unpack_from('<II', v)
                    opposite = bool(f & 1)
            if pos and par:
                refs.append((pos[0], pos[1], par, opposite))
        p += 24 + size


walk(24 + hdr, len(data), None)

# tight groups under the same marker
camps = []
by_marker = collections.defaultdict(list)
for r in refs:
    by_marker[(r[2], r[3])].append(r)
for (marker, opposite), rs in by_marker.items():
    grid = collections.defaultdict(list)
    for i, r in enumerate(rs):
        grid[(int(r[0] // LINK), int(r[1] // LINK))].append(i)
    left = set(range(len(rs)))
    while left:
        i = left.pop()
        todo, group = [i], [i]
        while todo:
            x, y = rs[todo[-1]][0], rs[todo.pop()][1]
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for k in grid[(int(x // LINK) + dx, int(y // LINK) + dy)]:
                        if k in left and math.hypot(rs[k][0] - x, rs[k][1] - y) <= LINK:
                            left.discard(k)
                            todo.append(k)
                            group.append(k)
        if len(group) >= MIN_REFS:
            cx = sum(rs[g][0] for g in group) / len(group)
            cy = sum(rs[g][1] for g in group) / len(group)
            camps.append((cx, cy, marker & 0xFFFFFF, opposite, len(group)))

# named after the nearest place
site_re = re.compile(r'"id": "([^"]+)", "name": "([^"]+)", "pos": \[(-?\d+), (-?\d+)\]')
sites = [(m.group(2), float(m.group(3)), float(m.group(4)))
         for m in (site_re.search(l) for l in open(sites_path, encoding='utf-8')) if m]
camps.sort(key=lambda c: (c[2], c[0]))
lines = []
for n, (x, y, marker, opposite, count) in enumerate(camps, 1):
    near = min(sites, key=lambda s: math.hypot(s[1] - x, s[2] - y)) if sites else ('the wastes', x, y)
    entry = {"id": "yawa2_%d" % n, "name": "Minutemen camp near " + near[0], "pos": [round(x), round(y)],
             "plugin": PLUGIN, "enable": "0x%06X" % marker}
    if opposite:
        entry["opposite"] = True
    lines.append('  ' + json.dumps(entry))
with open(out_path, 'w', encoding='utf-8', newline='\n') as f:
    f.write('// Minutemen camps of You and What Army 2 (YouAndWhatArmy2.esm), written by\n')
    f.write('// tools/esm/yawa2_camps.py: ours on the war map while their enable marker is on.\n')
    f.write('{"footholds": [\n' + ',\n'.join(lines) + '\n]}\n')
print(len(camps), 'camps:', ', '.join('%s %d' % kv for kv in collections.Counter('0x%06X' % c[2] for c in camps).items()),
      file=sys.stderr)
