"""Adds each site's leaders ("boss") to data/DPLC/sites.json: the references Fallout4.esm
tags with the location ref type Boss in the site's Location (its LCTN's static reference
lists, ACSR/LCSR), the ones the game itself counts to call a place cleared. An agent
sent to find a sector's leader marks one of these for the player (the game checks at
runtime that he lives and is no essential or protected actor).
usage: site_bosses.py <Fallout4.esm> <sites.json>   (rewrites sites.json in place)"""
import re, struct, sys, zlib

esm, sites_path = sys.argv[1:3]
data = open(esm, 'rb').read()


def subs(buf):
    i, big = 0, None
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        i += 6
        if t == b'XXXX':
            big = struct.unpack_from('<I', buf, i)[0]
            i += n
            continue
        if big is not None:
            n, big = big, None
        yield t, buf[i:i + n]
        i += n


def records(want):
    out = []

    def walk(s, e):
        p = s
        while p < e:
            typ = data[p:p + 4]
            size = struct.unpack_from('<I', data, p + 4)[0]
            if typ == b'GRUP':
                label = data[p + 8:p + 12]
                if struct.unpack_from('<i', data, p + 12)[0] != 0 or label in want:
                    walk(p + 24, p + size)
                p += size
                continue
            flags, fid = struct.unpack_from('<II', data, p + 8)
            if typ in want:
                b = data[p + 24:p + 24 + size]
                if flags & 0x40000:
                    b = zlib.decompress(b[4:])
                out.append((typ, fid, b))
            p += 24 + size

    walk(24 + struct.unpack_from('<I', data, 4)[0], len(data))
    return out


boss_type = None
for typ, fid, b in records({b'LCRT'}):
    for t, d in subs(b):
        if t == b'EDID' and d.rstrip(b'\0') == b'Boss':
            boss_type = fid
if boss_type is None:
    sys.exit('no LCRT Boss')

bosses = {}  # location form id -> [reference ids]
for typ, fid, b in records({b'LCTN'}):
    for t, d in subs(b):
        if t in (b'ACSR', b'LCSR'):
            for k in range(0, len(d) - 15, 16):
                ref_type, ref = struct.unpack_from('<II', d, k)
                if ref_type == boss_type and ref and ref >> 24 == 0:
                    bosses.setdefault(fid, [])
                    if ref not in bosses[fid]:
                        bosses[fid].append(ref)

lines = open(sites_path, encoding='utf-8').read().split('\n')
tagged = 0
for i, l in enumerate(lines):
    m = re.search(r'"location": "Fallout4\.esm\|0x([0-9A-Fa-f]+)"', l)
    l = re.sub(r', "boss": \[[^\]]*\]', '', l)
    if m:
        refs = bosses.get(int(m.group(1), 16), [])[:6]
        if refs:
            l = re.sub(r'\}(,?)\s*$', ', "boss": [%s]}\\1' % ', '.join('"0x%06X"' % r for r in refs), l)
            tagged += 1
    lines[i] = l
open(sites_path, 'w', encoding='utf-8', newline='').write('\n'.join(lines))
print('Boss type %08X; %d locations with bosses; %d sites tagged' % (boss_type, len(bosses), tagged))
