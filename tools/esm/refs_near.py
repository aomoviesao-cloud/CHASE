"""Lists the Commonwealth references of Fallout4.esm near a point: distance, base
record type, EditorID, position, rotation (z, degrees) and bounds. Used to see what
a road is made of where the checkpoint sets look for road pieces.
usage: refs_near.py <Fallout4.esm> <x> <y> [radius=1500] [word filter]"""
import math, struct, sys, zlib

esm, x0, y0 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
radius = float(sys.argv[4]) if len(sys.argv) > 4 else 1500.0
word = sys.argv[5].lower() if len(sys.argv) > 5 else ''
data = open(esm, 'rb').read()

def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        yield t, buf[i+6:i+6+n]
        i += 6 + n

def body(p, size, flags):
    b = data[p+24:p+24+size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b

bases = {}   # fid -> (type, edid, bounds)
refs = []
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
            name = pos = None
            for t, v in subs(body(p, size, flags)):
                if t == b'NAME': name = struct.unpack_from('<I', v)[0]
                elif t == b'DATA': pos = struct.unpack_from('<6f', v)
            if name and pos and math.hypot(pos[0] - x0, pos[1] - y0) <= radius:
                refs.append((math.hypot(pos[0] - x0, pos[1] - y0), fid, name, pos))
        elif typ not in (b'REFR', b'ACHR', b'NAVM', b'LAND', b'CELL', b'WRLD', b'PGRE', b'PHZD'):
            edid, bounds = '', None
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID': edid = v.rstrip(b'\0').decode('latin1')
                elif t == b'OBND': bounds = struct.unpack_from('<6h', v)
            bases[fid] = (typ.decode(), edid, bounds)
        p += 24 + size

walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)
for d, fid, name, pos in sorted(refs):
    typ, edid, b = bases.get(name, ('?', '?', None))
    if word and word not in edid.lower():
        continue
    size = f'{b[3]-b[0]}x{b[4]-b[1]}x{b[5]-b[2]}' if b else '-'
    print(f'{d:6.0f} {typ} {name:08X} {edid:40s} at {pos[0]:.0f},{pos[1]:.0f},{pos[2]:.0f} rz {math.degrees(pos[5]):.0f} size {size}')
