"""How Bethesda lays barriers: learnt from every barrier placed by hand in the Commonwealth
(Fallout4.esm, read-only), per family of pieces (jersey barriers, sandbag walls, barricade
panels, junk walls...).

For each family it measures the runs the pieces form (a piece and the next one along its own
long axis): how far apart they stand as a share of a piece's length (pitch: under 1 they
overlap), how far the next one steps aside (stagger), how much its angle turns (jitter), how
long runs grow, the gaps left inside a line (gates, breaks), whether runs cross a road or run
beside it, and which other families stand with them. The planner uses these to lay its own
runs and to score how close a layout is to the game's own; nothing is copied.

usage:
  style.py <Fallout4.esm> <road_pieces.json> <style.json> [sites.json]
  (with sites.json: each faction's own share of the families round its people, "factions")
"""
import collections
import json
import math
import re
import statistics
import struct
import sys
import zlib

COMMONWEALTH = 0x3C
FAMILIES = [
    ('jersey', re.compile(r'^JerseyBarricade\d', re.I)),
    ('sandbag_wall', re.compile(r'^SandbagWall', re.I)),
    ('sandbag_single', re.compile(r'^Sand[Bb]agSingle', re.I)),
    ('sandbag_pile', re.compile(r'^SandbagPile', re.I)),
    ('barricade_panel', re.compile(r'^BarricadePanel', re.I)),
    ('barricade_wall', re.compile(r'^BarricadeWall', re.I)),
    ('military_base', re.compile(r'^BOSBarricadeBase01(Military|Gunners)?$', re.I)),
    ('concrete_barrier', re.compile(r'^(ConcreteBarrier|ConstructionBarrier|TrafficBarrier)', re.I)),
    ('junk_wall', re.compile(r'^JunkWall', re.I)),
    ('shack_wall', re.compile(r'^Shack(Metal)?Wall', re.I)),
    ('chainlink', re.compile(r'^FenceChainlink\d', re.I)),
]


def subs(buf):
    i, big = 0, None
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        if t == b'XXXX':
            big = struct.unpack_from('<I', buf, i + 6)[0]
            i += 6 + n
            continue
        if big is not None:
            n, big = big, None
        yield t, buf[i + 6:i + 6 + n]
        i += 6 + n


def strip_comments(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))


def read(esm, road_forms):
    data = open(esm, 'rb').read()
    bases, refs, roads = {}, [], []

    def walk(s, e, world):
        p = s
        while p < e:
            typ = data[p:p + 4]
            size = struct.unpack_from('<I', data, p + 4)[0]
            if typ == b'GRUP':
                label, gt = struct.unpack_from('<Ii', data, p + 8)
                walk(p + 24, p + size, label if gt == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from('<II', data, p + 8)
            if typ in (b'STAT', b'SCOL', b'MSTT'):
                b = data[p + 24:p + 24 + size]
                if flags & 0x40000:
                    b = zlib.decompress(b[4:])
                edid, ob = '', None
                for t, v in subs(b):
                    if t == b'EDID':
                        edid = v.rstrip(b'\0').decode('latin1')
                    elif t == b'OBND':
                        ob = struct.unpack_from('<6h', v)
                fam = next((f for f, rx in FAMILIES if rx.search(edid)), None)
                if fam and ob:
                    bases[fid] = (fam, edid, ob)
            elif world == COMMONWEALTH and typ == b'REFR' and not flags & 0x820:
                b = data[p + 24:p + 24 + size]
                if flags & 0x40000:
                    b = zlib.decompress(b[4:])
                name = pos = None
                scale = 1.0
                for t, v in subs(b):
                    if t == b'NAME':
                        name = struct.unpack_from('<I', v)[0]
                    elif t == b'DATA':
                        pos = struct.unpack_from('<6f', v)
                    elif t == b'XSCL':
                        scale = struct.unpack_from('<f', v)[0]
                if name and pos:
                    if name in road_forms:
                        roads.append((pos[0], pos[1], -pos[5]))
                    else:
                        refs.append((name, pos, scale))
            p += 24 + size

    walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)
    pieces = []
    for name, pos, scale in refs:
        if name not in bases:
            continue
        fam, edid, ob = bases[name]
        x0, y0, z0, x1, y1, z1 = ob
        long_x = (x1 - x0) >= (y1 - y0)
        length = (x1 - x0 if long_x else y1 - y0) * scale
        width = (y1 - y0 if long_x else x1 - x0) * scale
        yaw = -pos[5] + (0.0 if long_x else math.pi / 2)  # direction of the long axis (math angle)
        pieces.append({'fam': fam, 'form': name, 'edid': edid, 'x': pos[0], 'y': pos[1], 'z': pos[2],
                       'yaw': yaw, 'len': max(1.0, length), 'wid': max(1.0, width)})
    return pieces, roads, bases


def angle_diff(a, b):
    """Smallest turn between two undirected axes (radians, 0..pi/2)."""
    d = abs((a - b) % math.pi)
    return min(d, math.pi - d)


def pct(xs, q):
    if not xs:
        return 0.0
    xs = sorted(xs)
    return xs[min(len(xs) - 1, max(0, int(round(q * (len(xs) - 1)))))]


def main():
    esm, road_pieces_path, out_path = sys.argv[1:4]
    road_forms = {int(p['form'], 16) for p in json.loads(strip_comments(open(road_pieces_path).read()))['roadPieces']}
    pieces, roads, bases = read(esm, road_forms)
    print(f'{len(pieces)} barrier pieces, {len(roads)} road pieces', file=sys.stderr)
    grid = collections.defaultdict(list)
    for i, p in enumerate(pieces):
        grid[(int(p['x'] // 512), int(p['y'] // 512))].append(i)
    road_grid = collections.defaultdict(list)
    for r in roads:
        road_grid[(int(r[0] // 1024), int(r[1] // 1024))].append(r)

    def near(i, r):
        p = pieces[i]
        gx, gy = int(p['x'] // 512), int(p['y'] // 512)
        span = int(r // 512) + 1
        for dx in range(-span, span + 1):
            for dy in range(-span, span + 1):
                for j in grid.get((gx + dx, gy + dy), ()):
                    if j != i and math.hypot(pieces[j]['x'] - p['x'], pieces[j]['y'] - p['y']) <= r:
                        yield j

    # the next piece of the same family along a piece's long axis
    pitch, stagger, jitter = collections.defaultdict(list), collections.defaultdict(list), collections.defaultdict(list)
    gaps = collections.defaultdict(list)
    parent = list(range(len(pieces)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for i, p in enumerate(pieces):
        ux, uy = math.cos(p['yaw']), math.sin(p['yaw'])
        best = None
        for j in near(i, p['len'] * 4.0 + 400):
            o = pieces[j]
            if o['fam'] != p['fam'] or abs(o['z'] - p['z']) > 120:
                continue
            dx, dy = o['x'] - p['x'], o['y'] - p['y']
            along = dx * ux + dy * uy
            side = -dx * uy + dy * ux
            if along <= 0 or abs(side) > p['wid'] * 1.5 or angle_diff(o['yaw'], p['yaw']) > math.radians(35):
                continue
            if best is None or along < best[0]:
                best = (along, side, j)
        if best is None:
            continue
        along, side, j = best
        ratio = along / p['len']
        if ratio <= 1.45:
            pitch[p['fam']].append(ratio)
            stagger[p['fam']].append(abs(side) / p['wid'])
            jitter[p['fam']].append(math.degrees(angle_diff(pieces[j]['yaw'], p['yaw'])))
            parent[find(i)] = find(j)
        elif along - p['len'] <= 700:
            gaps[p['fam']].append(along - p['len'])
    runs = collections.defaultdict(list)
    for i in range(len(pieces)):
        runs[find(i)].append(i)
    run_len = collections.defaultdict(list)
    across = collections.Counter()
    along_road = collections.Counter()
    near_road = collections.Counter()
    together = collections.defaultdict(collections.Counter)
    for ids in runs.values():
        fam = pieces[ids[0]]['fam']
        run_len[fam].append(len(ids))
        if len(ids) < 3:
            continue
        cx = sum(pieces[i]['x'] for i in ids) / len(ids)
        cy = sum(pieces[i]['y'] for i in ids) / len(ids)
        # the run's direction: its two farthest pieces
        a, b = max(((i, j) for i in ids for j in ids if i < j),
                   key=lambda ij: math.hypot(pieces[ij[0]]['x'] - pieces[ij[1]]['x'], pieces[ij[0]]['y'] - pieces[ij[1]]['y']))
        run_dir = math.atan2(pieces[b]['y'] - pieces[a]['y'], pieces[b]['x'] - pieces[a]['x'])
        best = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for r in road_grid.get((int(cx // 1024) + dx, int(cy // 1024) + dy), ()):
                    d = math.hypot(r[0] - cx, r[1] - cy)
                    if d < 900 and (best is None or d < best[0]):
                        best = (d, r)
        if best:
            near_road[fam] += 1
            t = math.degrees(angle_diff(run_dir, best[1][2]))
            if t >= 55:
                across[fam] += 1
            elif t <= 35:
                along_road[fam] += 1
        seen = set()
        for i in ids:
            for j in near(i, 400):
                f2 = pieces[j]['fam']
                if f2 != fam and j not in seen:
                    seen.add(j)
                    together[fam][f2] += 1
    out = {}
    for fam, _ in FAMILIES:
        fam_pieces = [p for p in pieces if p['fam'] == fam]
        if not fam_pieces:
            continue
        forms = collections.Counter(p['form'] for p in fam_pieces)
        n_runs = sum(1 for r in run_len[fam] if r >= 3)
        out[fam] = {
            'count': len(fam_pieces),
            'forms': [f'0x{f:08X}' for f, _ in forms.most_common()] +
                     [f'0x{f:08X}' for f, b in bases.items() if b[0] == fam and f not in forms],
            'length': round(statistics.median(p['len'] for p in fam_pieces)),
            'pitch': [round(pct(pitch[fam], q), 3) for q in (0.1, 0.5, 0.9)],
            'stagger': [round(pct(stagger[fam], q), 3) for q in (0.5, 0.9)],
            'jitter': [round(pct(jitter[fam], q), 1) for q in (0.5, 0.9)],
            'run': [pct(run_len[fam], q) for q in (0.5, 0.9)] + [max(run_len[fam])],
            'runs': n_runs,
            'gaps': [round(pct(gaps[fam], q)) for q in (0.25, 0.5, 0.75)],
            'acrossRoad': round(across[fam] / near_road[fam], 3) if near_road[fam] else 0.0,
            'alongRoad': round(along_road[fam] / near_road[fam], 3) if near_road[fam] else 0.0,
            'with': dict(together[fam].most_common(5)),
        }
        print(f"{fam:16s} {out[fam]['count']:5d} pieces, pitch {out[fam]['pitch']}, stagger {out[fam]['stagger']}, "
              f"jitter {out[fam]['jitter']}, run {out[fam]['run']}, gaps {out[fam]['gaps']}, "
              f"across {out[fam]['acrossRoad']} along {out[fam]['alongRoad']}", file=sys.stderr)
    # Each faction's own look (2026-12-04, posts by faction lore): which families stand where its
    # people stand in Fallout4.esm (sites.json "people", tied to their place's "native"), as a
    # share of the barriers round them. The Gunners' come out military, the raiders' junk.
    factions = {}
    sites_path = sys.argv[4] if len(sys.argv) > 4 else None
    if sites_path:
        sites = json.loads(strip_comments(open(sites_path, encoding='utf-8').read()))
        sites = sites['sites'] if isinstance(sites, dict) else sites
        people = collections.defaultdict(list)
        for s in sites:
            native = s.get('native', '')
            for q in s.get('people', []):
                if native and isinstance(q, (list, tuple)) and len(q) >= 2:
                    people[(int(q[0] // 1024), int(q[1] // 1024))].append((q[0], q[1], native))
        counts = collections.defaultdict(collections.Counter)
        for p in pieces:
            gx, gy = int(p['x'] // 1024), int(p['y'] // 1024)
            best = None
            for dx in (-2, -1, 0, 1, 2):
                for dy in (-2, -1, 0, 1, 2):
                    for (x, y, native) in people.get((gx + dx, gy + dy), ()):
                        d = math.hypot(x - p['x'], y - p['y'])
                        if d <= 1500 and (best is None or d < best[0]):
                            best = (d, native)
            if best:
                counts[best[1]][p['fam']] += 1
        for native, c in sorted(counts.items()):
            total = sum(c.values())
            if total < 10:
                continue
            factions[native] = {fam: round(n / total, 3) for fam, n in c.most_common()}
            print(f"{native:14s} {total:5d} barriers: {factions[native]}", file=sys.stderr)
    with open(out_path, 'w', encoding='utf-8') as f:
        f.write('{\n  "comment": "tools/esm/style.py: how Fallout4.esm lays barriers, per family. pitch: centre '
                'distance to the next piece in a run / piece length [p10, median, p90]; stagger: sideways step / '
                'piece width [median, p90]; jitter: turn between neighbours in degrees [median, p90]; run: pieces per '
                'run [median, p90, max]; gaps: open gaps inside a line [p25, median, p75]; acrossRoad/alongRoad: share '
                'of runs near a road crossing it / beside it; factions: share of each family among the barriers '
                'within 1500 of a faction\'s own people",\n  "families": {\n')
        items = list(out.items())
        for k, (fam, v) in enumerate(items):
            f.write(f'    "{fam}": ' + json.dumps(v, separators=(', ', ': ')) + (',\n' if k + 1 < len(items) else '\n'))
        f.write('  }')
        if factions:
            f.write(',\n  "factions": {\n')
            fitems = list(factions.items())
            for k, (fac, v) in enumerate(fitems):
                f.write(f'    "{fac}": ' + json.dumps(v, separators=(', ', ': ')) + (',\n' if k + 1 < len(fitems) else '\n'))
            f.write('  }')
        f.write('\n}\n')


if __name__ == '__main__':
    main()
