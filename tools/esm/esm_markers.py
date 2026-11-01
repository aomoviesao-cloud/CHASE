"""Location map markers from Fallout4.esm: LCTN MNAM -> REFR position.
usage: esm_markers.py <esm> <lctn hex>...   (prints id, marker ref, x y z)"""
import struct, sys, zlib

path, *ids = sys.argv[1:]
want = {int(x, 16) for x in ids}
data = open(path, 'rb').read()

def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        if t == b'XXXX':
            big = struct.unpack_from('<I', buf, i+6)[0]
            t2 = buf[i+10:i+14]
            yield t2, buf[i+16:i+16+big]
            i += 16 + big
            continue
        yield t, buf[i+6:i+6+n]
        i += 6 + n

def records(start, end):
    p = start
    while p < end:
        typ = data[p:p+4]
        size = struct.unpack_from('<I', data, p+4)[0]
        if typ == b'GRUP':
            yield from records(p + 24, p + size)
            p += size
        else:
            flags, fid = struct.unpack_from('<II', data, p+8)
            yield typ, flags, fid, p + 24, size
            p += 24 + size

def body(flags, off, size):
    b = data[off:off+size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b

markers = {}
first = 24 + struct.unpack_from('<I', data, 4)[0]
for typ, flags, fid, off, size in records(first, len(data)):
    if typ == b'LCTN' and fid in want:
        for t, v in subs(body(flags, off, size)):
            if t == b'MNAM':
                markers[struct.unpack_from('<I', v)[0]] = fid
refs = set(markers)
for typ, flags, fid, off, size in records(first, len(data)):
    if typ == b'REFR' and fid in refs:
        for t, v in subs(body(flags, off, size)):
            if t == b'DATA':
                x, y, z = struct.unpack_from('<fff', v)
                print(f'LCTN {markers[fid]:08X} marker {fid:08X} pos [{x:.0f}, {y:.0f}, {z:.0f}]')
for m, l in markers.items():
    pass
missing = want - set(markers.values())
if missing: print('no MNAM:', ' '.join(f'{x:08X}' for x in missing))
