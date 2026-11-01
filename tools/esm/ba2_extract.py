"""Extract files whose path contains a needle from a GNRL BA2.
usage: ba2_extract.py <ba2> <outdir> <needle>"""
import os, struct, sys, zlib

ba2, outdir, needle = sys.argv[1:]
f = open(ba2, 'rb')
magic, ver, kind, count, names_at = struct.unpack('<4sI4sIQ', f.read(24))
assert magic == b'BTDX' and kind == b'GNRL', (magic, kind)
entries = [struct.unpack('<I4sIIQIII', f.read(36)) for _ in range(count)]
f.seek(names_at)
names = []
for _ in range(count):
    n = struct.unpack('<H', f.read(2))[0]
    names.append(f.read(n).decode('latin1'))
for name, (_, _, _, _, off, packed, size, _) in zip(names, entries):
    if needle.lower() not in name.lower():
        continue
    f.seek(off)
    blob = f.read(packed or size)
    if packed:
        blob = zlib.decompress(blob)
    dst = os.path.join(outdir, name.replace('\\', '/').split('/')[-1])
    open(dst, 'wb').write(blob)
    print(name, len(blob))
