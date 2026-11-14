"""Extract textures whose path contains a needle from a DX10 (texture) BA2 as .dds.
usage: ba2_dds.py <ba2> <outdir> <needle>"""
import os, struct, sys, zlib

ba2, outdir, needle = sys.argv[1:]
f = open(ba2, 'rb')
magic, ver, kind, count, names_at = struct.unpack('<4sI4sIQ', f.read(24))
assert magic == b'BTDX' and kind == b'DX10', (magic, kind)
records = []
for _ in range(count):
    _, _, _, _, nchunks, _, height, width, mips, fmt, cube, _ = struct.unpack('<I4sIBBHHHBBBB', f.read(24))
    chunks = [struct.unpack('<QIIHHI', f.read(24)) for _ in range(nchunks)]
    records.append((height, width, mips, fmt, cube, chunks))
f.seek(names_at)
names = []
for _ in range(count):
    n = struct.unpack('<H', f.read(2))[0]
    names.append(f.read(n).decode('latin1'))

for name, (height, width, mips, fmt, cube, chunks) in zip(names, records):
    if needle.lower() not in name.lower():
        continue
    body = b''
    for off, packed, size, _, _, _ in chunks:
        f.seek(off)
        blob = f.read(packed or size)
        body += zlib.decompress(blob) if packed else blob
    # DDS header with the DX10 extension (DXGI format as stored)
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000
    head = struct.pack('<4sIIIIIII44x', b'DDS ', 124, flags, height, width, len(body) // max(1, mips) if mips else 0, 0, mips)
    head += struct.pack('<II4s20x', 32, 0x4, b'DX10')
    head += struct.pack('<IIIII', 0x1000 | (0x400008 if mips > 1 else 0), 0x200 if cube else 0, 0, 0, 0)
    head += struct.pack('<IIIII', fmt, 3, 0x4 if cube else 0, 1, 0)
    dst = os.path.join(outdir, name.replace('\\', '/').split('/')[-1])
    open(dst, 'wb').write(head + body)
    print(name, width, height, 'fmt', fmt, 'mips', mips)
