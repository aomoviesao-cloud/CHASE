"""Writes the road surface pieces of Fallout4.esm (STAT form IDs) to a JSON file. The
DLL looks for references of these near a checkpoint to find the asphalt and its
direction, so 3D checkpoint sets stand on the real road wherever they are built.
usage: road_pieces.py <Fallout4.esm> <out.json>"""
import json, re, struct, sys, zlib

esm, out = sys.argv[1:]
data = open(esm, 'rb').read()

# Road surfaces only: no signs, lamps, curbs, sidewalks, rubble or bridge supports.
ROAD = re.compile(r'^(Road|RuralRoad|DirtRoad|SancRoad|OLDRoad|HWSurface|PlateMetalStreet)', re.I)  # RRoad = railroad
NOT_ROAD = re.compile(r'Sign|Lamp|Banner|Curb|Sidewalk|Chunk|Rubble|Debris|Support|Marker|Clock|Block', re.I)

def fields(buf):
    i, out = 0, {}
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        out.setdefault(t, buf[i+6:i+6+n])
        i += 6 + n
    return out

pieces = []

def walk(s, e):
    p = s
    while p < e:
        typ = data[p:p+4]; size = struct.unpack_from('<I', data, p+4)[0]
        if typ == b'GRUP':
            gtype = struct.unpack_from('<i', data, p+12)[0]
            if gtype != 0 or data[p+8:p+12] == b'STAT':
                walk(p + 24, p + size)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p+8)
        if typ == b'STAT':
            b = data[p+24:p+24+size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            f = fields(b)
            name = f.get(b'EDID', b'').rstrip(b'\0').decode('latin1')
            if ROAD.match(name) and not NOT_ROAD.search(name) and b'OBND' in f:
                x0, y0, z0, x1, y1, z1 = struct.unpack('<6h', f[b'OBND'][:12])
                if x1 - x0 >= 128 and y1 - y0 >= 128:  # a surface, not a prop
                    pieces.append({'form': f'0x{fid:08X}', 'edid': name})
        p += 24 + size

walk(24 + struct.unpack_from('<I', data, 4)[0], len(data))
pieces.sort(key=lambda r: r['edid'].lower())
with open(out, 'w', newline='\n') as fh:
    fh.write('// Road surface pieces of Fallout4.esm, written by tools/esm/road_pieces.py.\n')
    fh.write('// The DLL finds the asphalt under a checkpoint from references of these.\n')
    fh.write('{"roadPieces": [\n')
    fh.write(',\n'.join(f'  {{"form": "{r["form"]}", "edid": "{r["edid"]}"}}' for r in pieces))
    fh.write('\n]}\n')
print(len(pieces), 'road pieces')
