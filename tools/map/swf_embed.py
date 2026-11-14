"""Put a picture into a SWF as a library bitmap the SWF's code can create.

usage: swf_embed.py <in.swf> <out.swf> <image> <ClassName>

Adds, before the first frame ends: DefineBitsLossless format 5 (32-bit, zlib-packed,
as the game's own SWFs store theirs, e.g. CreditsMenu), a small DoABC with
`public dynamic class <ClassName> extends flash.display.BitmapData` (constructor
(w, h) that calls super(w, h)) and a SymbolClass entry linking the two. ActionScript
then gets the picture with `new <ClassName>(width, height)`: seen in game 2026-11-14,
the game's Scaleform makes a bitmap of the size asked for, so (0, 0) gave an empty
one (the game's own linked bitmaps pass their real size). FFDec's script import only
replaces classes the SWF already has, so the class is written here as bytecode.
"""
import struct
import sys
import zlib

DEFINE_TAGS = {2, 6, 7, 10, 11, 12, 14, 20, 21, 22, 32, 33, 34, 35, 36, 37, 39, 46, 48, 60, 75, 83, 84, 87, 90, 91}


def u30(v):
    out = b''
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out += bytes([b | 0x80])
        else:
            return out + bytes([b])


def abc_class(name):
    strings = ['', name, 'flash.display', 'BitmapData', 'Object']
    s_idx = {s: i + 1 for i, s in enumerate(strings)}
    pool = u30(0) + u30(0) + u30(0)  # no ints, uints, doubles
    pool += u30(len(strings) + 1)
    for s in strings:
        b = s.encode('utf-8')
        pool += u30(len(b)) + b
    # namespaces: 1 = package "", 2 = package flash.display
    pool += u30(3) + bytes([0x16]) + u30(s_idx['']) + bytes([0x16]) + u30(s_idx['flash.display'])
    pool += u30(0)  # no namespace sets
    # multinames: 1 = <name>, 2 = flash.display::BitmapData, 3 = Object
    pool += u30(4)
    pool += bytes([0x07]) + u30(1) + u30(s_idx[name])
    pool += bytes([0x07]) + u30(2) + u30(s_idx['BitmapData'])
    pool += bytes([0x07]) + u30(1) + u30(s_idx['Object'])

    methods = u30(3)
    methods += u30(2) + u30(0) + u30(0) + u30(0) + u30(0) + bytes([0])  # 0 iinit(w, h)
    methods += u30(0) + u30(0) + u30(0) + bytes([0])                    # 1 cinit
    methods += u30(0) + u30(0) + u30(0) + bytes([0])                    # 2 script init

    body = u30(0)  # no metadata
    body += u30(1)  # one class
    body += u30(1) + u30(2) + bytes([0x00]) + u30(0) + u30(0) + u30(0)  # instance: dynamic, iinit 0, no traits
    body += u30(1) + u30(0)                                                # class: cinit 1, no traits
    body += u30(1) + u30(2) + u30(1) + u30(1) + bytes([0x04]) + u30(1) + u30(0)  # script: init 2, trait Class slot 1 class 0

    def method_body(index, max_stack, locals_, init_depth, max_depth, code):
        return (u30(index) + u30(max_stack) + u30(locals_) + u30(init_depth) + u30(max_depth) +
                u30(len(code)) + code + u30(0) + u30(0))

    iinit = bytes([0xD0, 0x30, 0xD0, 0xD1, 0xD2, 0x49, 0x02, 0x47])  # this.super(w, h)
    cinit = bytes([0xD0, 0x30, 0x47])
    script = bytes([0xD0, 0x30,           # getlocal0, pushscope
                    0x65, 0x00,           # getscopeobject 0
                    0x60, 0x03, 0x30,     # getlex Object, pushscope
                    0x60, 0x02, 0x30,     # getlex BitmapData, pushscope
                    0x60, 0x02,           # getlex BitmapData
                    0x58, 0x00,           # newclass 0
                    0x1D, 0x1D,           # popscope x2
                    0x68, 0x01,           # initproperty <name>
                    0x47])                # returnvoid
    bodies = u30(3)
    bodies += method_body(0, 3, 3, 4, 5, iinit)
    bodies += method_body(1, 1, 1, 3, 4, cinit)
    bodies += method_body(2, 2, 1, 1, 4, script)
    return struct.pack('<HH', 16, 46) + pool + methods + body + bodies


def lossless(path):
    """DefineBitsLossless body after the character id: format 5 (32-bit, as the game's
    own SWFs store their bitmaps), and the picture's size."""
    from PIL import Image
    img = Image.open(path).convert('RGB')
    w, h = img.size
    r, g, b = img.split()
    a = Image.new('L', img.size, 255)
    argb = Image.merge('RGBA', (a, r, g, b)).tobytes()  # byte order A R G B
    return struct.pack('<BHH', 5, w, h) + zlib.compress(argb, 9), w, h


def tag(code, data):
    if len(data) < 0x3F and code not in (20, 21, 35, 36):
        return struct.pack('<H', (code << 6) | len(data)) + data
    return struct.pack('<HI', (code << 6) | 0x3F, len(data)) + data


def main():
    src, dst, jpg, name = sys.argv[1:]
    raw = open(src, 'rb').read()
    sig, ver = raw[:3], raw[3]
    if sig == b'CWS':
        body = zlib.decompress(raw[8:])
    elif sig == b'FWS':
        body = raw[8:]
    else:
        raise SystemExit('unsupported SWF compression: %r' % sig)
    nbits = body[0] >> 3
    pos = (5 + 4 * nbits + 7) // 8 + 4
    max_id = 0
    first_frame = None
    while pos < len(body):
        start = pos
        code_len = struct.unpack('<H', body[pos:pos + 2])[0]
        code, ln = code_len >> 6, code_len & 0x3F
        pos += 2
        if ln == 0x3F:
            ln = struct.unpack('<I', body[pos:pos + 4])[0]
            pos += 4
        if code in DEFINE_TAGS and ln >= 2:
            max_id = max(max_id, struct.unpack('<H', body[pos:pos + 2])[0])
        if code == 76 and name.encode() in body[pos:pos + ln]:
            raise SystemExit('%s is already in %s' % (name, src))
        if code == 1 and first_frame is None:
            first_frame = start
        pos += ln
        if code == 0:
            break
    if first_frame is None:
        raise SystemExit('no frame in ' + src)
    char_id = max_id + 1
    picture, pw, ph = lossless(jpg)
    extra = tag(20, struct.pack('<H', char_id) + picture)
    extra += tag(82, struct.pack('<I', 1) + name.encode() + b'\0' + abc_class(name))
    extra += tag(76, struct.pack('<HH', 1, char_id) + name.encode() + b'\0')
    body = body[:first_frame] + extra + body[first_frame:]
    out = b'CWS' + bytes([ver]) + struct.pack('<I', len(body) + 8) + zlib.compress(body, 9)
    open(dst, 'wb').write(out)
    print('%s: %s as character %d, %d x %d (%d KB packed)' % (dst, name, char_id, pw, ph, len(picture) // 1024))


if __name__ == '__main__':
    main()
