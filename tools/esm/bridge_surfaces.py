"""Read the walking surfaces of placed Commonwealth bridge models."""

from collections import defaultdict
from functools import lru_cache
import math
import mmap
import re
import struct
import zlib

from chokes import COMMONWEALTH, subs
from nif_footprint import load_ba2_index, parse_nif_geometry, read_ba2_blob


BRIDGE_MODEL = re.compile(rb'bridge|overpass|viaduct|damconcrete|damlock|catwalk|causeway', re.I)


@lru_cache(maxsize=1)
def bridge_placements(esm):
    models = {}
    placements = []
    with esm.open('rb') as src, mmap.mmap(src.fileno(), 0, access=mmap.ACCESS_READ) as data:
        def walk(start, end, world=0):
            pos = start
            while pos < end:
                tag, size, flags, form = struct.unpack_from('<4sIII', data, pos)
                if tag == b'GRUP':
                    group = form
                    if (group != 0 or data[pos + 8:pos + 12] in (b'STAT', b'WRLD')) and (
                        group != 1 or flags == COMMONWEALTH
                    ):
                        walk(pos + 24, pos + size, flags if group == 1 else world)
                    pos += size
                    continue
                if not flags & 0x820 and (tag == b'STAT' or tag == b'REFR' and world == COMMONWEALTH):
                    body = data[pos + 24:pos + 24 + size]
                    if flags & 0x40000:
                        body = zlib.decompress(body[4:])
                    fields = dict(subs(body))
                    if tag == b'STAT':
                        model = fields.get(b'MODL', b'').rstrip(b'\0')
                        name = fields.get(b'EDID', b'')
                        if model and BRIDGE_MODEL.search(name + b' ' + model):
                            models[form] = model.decode('latin1').lower().replace('/', '\\').lstrip('\\')
                    elif b'NAME' in fields and len(fields.get(b'DATA', b'')) == 24 and not fields.get(b'XESP'):
                        base, = struct.unpack('<I', fields[b'NAME'])
                        scale, = struct.unpack('<f', fields.get(b'XSCL', b'\0\0\x80\x3f'))
                        placement = struct.unpack('<6f', fields[b'DATA'])
                        if max(abs(angle) for angle in placement[3:5]) < 0.01:
                            placements.append((base, placement, scale))
                pos += 24 + size

        walk(0, len(data))
    return [(models[base], pos, scale) for base, pos, scale in placements if base in models]


class BridgeSurfaces:
    def __init__(self, esm, bounds=None):
        self.buckets = defaultdict(list)
        self.surface_count = 0
        archive_path = esm.with_name('Fallout4 - Meshes.ba2')
        if not archive_path.is_file():
            return
        archive, index = load_ba2_index(archive_path)
        geometry = {}
        with archive:
            for model, (x, y, z, _, _, heading), scale in bridge_placements(esm):
                if bounds and not (bounds[0] <= x <= bounds[2] and bounds[1] <= y <= bounds[3]):
                    continue
                if model not in geometry:
                    entry = index.get(model) or index.get('meshes\\' + model)
                    geometry[model] = parse_nif_geometry(read_ba2_blob(archive, entry[1])) if entry else ((), ())
                vertices, triangles = geometry[model]
                cos, sin = math.cos(heading), math.sin(heading)
                placed = [(x + scale * (cos * u + sin * v), y + scale * (-sin * u + cos * v), z + scale * w)
                          for u, v, w in vertices]
                for i, j, k in triangles:
                    self.add(placed[i], placed[j], placed[k])

    def add(self, a, b, c):
        u = tuple(y - x for x, y in zip(a, b))
        v = tuple(y - x for x, y in zip(a, c))
        normal = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        if normal[2] <= 0.65 * math.hypot(*normal) or normal[2] < 24:
            return
        surface = a, b, c, normal[2]
        for x in range(math.floor(min(a[0], b[0], c[0]) / 256), math.floor(max(a[0], b[0], c[0]) / 256) + 1):
            for y in range(math.floor(min(a[1], b[1], c[1]) / 256), math.floor(max(a[1], b[1], c[1]) / 256) + 1):
                self.buckets[x, y].append(surface)
        self.surface_count += 1

    def supports(self, p):
        x, y, z = p
        for a, b, c, area in self.buckets.get((int(x // 256), int(y // 256)), ()):
            u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / area
            v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / area
            w = 1 - u - v
            if min(u, v, w) >= -0.002 and abs(z - u * a[2] - v * b[2] - w * c[2]) <= 52:
                return True
        return False
