import struct, sys, zlib

path, *needles = sys.argv[1:]
data = open(path, 'rb').read()

def subrecords(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4].decode('latin1'); n = struct.unpack_from('<H', buf, i+4)[0]
        yield t, buf[i+6:i+6+n]
        i += 6 + n

# walk top-level groups, find GRUP with label MISC
pos = struct.unpack_from('<I', data, 4)[0] + 24  # skip TES4
while pos < len(data):
    size = struct.unpack_from('<I', data, pos+4)[0]
    label = data[pos+8:pos+12]
    if label in (b'MISC', b'CMPO'):
        p = pos + 24; end = pos + size
        while p < end:
            typ = data[p:p+4]; dsz, flags, fid = struct.unpack_from('<III', data, p+4)
            body = data[p+24:p+24+dsz]
            if flags & 0x40000:
                body = zlib.decompress(body[4:])
            edid = ''
            for t, v in subrecords(body):
                if t == 'EDID':
                    edid = v.rstrip(b'\0').decode('latin1'); break
            if any(nd.lower() in edid.lower() for nd in needles):
                print(typ.decode(), f'{fid:08X}', edid)
            p += 24 + dsz
    pos += size
