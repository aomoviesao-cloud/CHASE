"""Writes the bounds (OBND) of the pieces the mod sets down to bounds.json, for dplc_cli's
plan pictures (the DLL reads the game's own). The forms are every hex number in
balance.json and in core/include/dplc/balance.hpp (the built-in kits and tiers) that is a
bound object in Fallout4.esm.
usage: bounds.py <Fallout4.esm> <balance.json> <balance.hpp> <out.json>"""
import json, re, struct, sys, zlib

esm, balance_json, balance_hpp, out = sys.argv[1:5]
HEX = re.compile(r'0x([0-9A-Fa-f]{4,8})')
want = set()
for path in (balance_json, balance_hpp):
    for m in HEX.finditer(open(path, encoding='utf-8').read()):
        want.add(int(m.group(1), 16))

data = open(esm, 'rb').read()
BOUND = {b'STAT', b'SCOL', b'MSTT', b'FURN', b'CONT', b'ACTI', b'TREE', b'DOOR', b'FLOR', b'TERM', b'LIGH', b'MISC'}
found = {}


def walk(s, e):
    p = s
    while p < e:
        typ = data[p:p + 4]
        size = struct.unpack_from('<I', data, p + 4)[0]
        if typ == b'GRUP':
            label = data[p + 8:p + 12]
            gtype = struct.unpack_from('<i', data, p + 12)[0]
            if gtype != 0 or label in BOUND:
                walk(p + 24, p + size)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p + 8)
        if typ in BOUND and fid in want:
            b = data[p + 24:p + 24 + size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            i = 0
            edid, bounds = '', None
            while i + 6 <= len(b):
                t = b[i:i + 4]
                n = struct.unpack_from('<H', b, i + 4)[0]
                if t == b'EDID':
                    edid = b[i + 6:i + 6 + n].rstrip(b'\0').decode('latin1')
                elif t == b'OBND':
                    bounds = list(struct.unpack_from('<6h', b, i + 6))
                i += 6 + n
            if bounds:
                found[fid] = (edid, bounds)
        p += 24 + size


walk(24 + struct.unpack_from('<I', data, 4)[0], len(data))
with open(out, 'w', newline='\n') as fh:
    fh.write('// Bounds of the pieces the mod sets down, from Fallout4.esm (tools/esm/bounds.py):\n')
    fh.write('// form: [x min, y min, z min, x max, y max, z max, editor id]. For dplc_cli pictures only.\n{\n')
    fh.write(',\n'.join(f'  "{fid:06X}": {json.dumps(b + [e])}' for fid, (e, b) in sorted(found.items())))
    fh.write('\n}\n')
print(len(found), 'of', len(want), 'numbers are pieces')
