"""All map markers in the Commonwealth (WRLD 0x3C) with names and positions.
usage: map_markers.py <esm> <strings> > markers.tsv"""
import struct, sys, zlib

esm, strings = sys.argv[1:]
data = open(esm, 'rb').read()

sb = open(strings, 'rb').read()
cnt, size = struct.unpack_from('<II', sb, 0)
base = 8 + cnt * 8
names = {}
for i in range(cnt):
    sid, off = struct.unpack_from('<II', sb, 8 + i * 8)
    s = base + off
    e = sb.index(b'\0', s)
    names[sid] = sb[s:e].decode('cp1252', 'replace')

def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        yield t, buf[i+6:i+6+n]
        i += 6 + n

out = []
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
        if typ == b'REFR' and world == 0x3C:
            b = data[p+24:p+24+size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            base_ = None; full = None; pos = None; mtype = None
            for t, v in subs(b):
                if t == b'NAME': base_ = struct.unpack_from('<I', v)[0]
                elif t == b'FULL' and len(v) == 4: full = struct.unpack_from('<I', v)[0]
                elif t == b'TNAM' and len(v) >= 1: mtype = v[0]
                elif t == b'DATA': pos = struct.unpack_from('<fff', v)
            if base_ == 0x10 and pos:
                out.append((names.get(full, f'?{full}'), fid, pos, mtype))
        p += 24 + size

walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)
for name, fid, (x, y, z), t in sorted(out, key=lambda r: r[0]):
    print(f'{name}\t{fid:08X}\t{x:.0f}\t{y:.0f}\t{z:.0f}\t{t}')
