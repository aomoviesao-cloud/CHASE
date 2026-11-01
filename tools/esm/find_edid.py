"""Lists Fallout4.esm records whose EditorID contains any of the words given.
usage: find_edid.py <Fallout4.esm> <TYPE,TYPE|*> <word>...   e.g. STAT,SCOL sandbag"""
import struct, sys, zlib

esm, types, *words = sys.argv[1:]
want = None if types == '*' else {t.encode() for t in types.split(',')}
data = open(esm, 'rb').read()

def edid(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        if t == b'EDID':
            return buf[i+6:i+6+n].rstrip(b'\0').decode('latin1')
        i += 6 + n
    return ''

def walk(s, e):
    p = s
    while p < e:
        typ = data[p:p+4]; size = struct.unpack_from('<I', data, p+4)[0]
        if typ == b'GRUP':
            label = data[p+8:p+12]
            gtype = struct.unpack_from('<i', data, p+12)[0]
            if gtype != 0 or want is None or label in want:  # skip unwanted top groups
                walk(p + 24, p + size)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p+8)
        if want is None or typ in want:
            b = data[p+24:p+24+size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            name = edid(b)
            if any(w.lower() in name.lower() for w in words):
                print(f'{typ.decode()} {fid:08X} {name}')
        p += 24 + size

walk(24 + struct.unpack_from('<I', data, 4)[0], len(data))
