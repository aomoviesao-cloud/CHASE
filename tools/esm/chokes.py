"""Where a checkpoint really has to close the way: the narrowest lines across the game's own
exterior navmesh round every road node (Fallout4.esm NAVM, read-only).

Walls, wrecks, buildings, water and cliffs are already holes in the navmesh, so a minimum
cut between one side of a node and the other is the set of open gaps that must be filled;
what Bethesda (or the land) already blocks costs nothing. For each node the cut is taken
along 8 axes (every 22.5 degrees; the enemy side is +axis, ours -axis, the same cut serves
the opposite direction) and within 3 radii (a near, middle and far line), from the node's
own walkable surface (flooded from the triangle under the node, so a bridge deck is not
mixed with the river bank below).

Each cut is written as spans: a connected run of navmesh openings straightened to the line
between its two ends (the ends touch a hole: a wall, a wreck, the water), with the open
width it closes.

Besides the 8 axes, each road that leaves the node (road_paths.json) gives its own cut: the
enemy comes in where that road crosses the disc's edge, ours is where the other roads leave
(a dead end: the far side of the disc). Those cuts carry "road": the node at the road's other
end, and their axis is the direction the road leaves in (not an axis: one way only).

usage:
  chokes.py <Fallout4.esm> <roads.json> <road_paths.json> <chokes.json>
"""
import collections
import json
import math
import struct
import sys
import zlib

COMMONWEALTH = 0x3C
AXES = [i * 22.5 for i in range(8)]   # game degrees, clockwise from north
RADII = [900.0, 1300.0, 1700.0]
RIM = 0.8                             # outside RIM * r: the edge of the disc (sources/sinks)
CONE = 0.6                            # cos of the half angle of each side's rim
STITCH = 12.0                         # border edges of two meshes this close are joined


def subs(buf):
    i, big = 0, None
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        if t == b'XXXX':  # the next subrecord is longer than 65535 bytes
            big = struct.unpack_from('<I', buf, i + 6)[0]
            i += 6 + n
            continue
        if big is not None:
            n, big = big, None
        yield t, buf[i + 6:i + 6 + n]
        i += 6 + n


def load_nodes(path):
    text = open(path, encoding='utf-8').read()
    text = '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))
    return json.loads(text)['nodes']


def read_navmeshes(esm, nodes, reach):
    data = open(esm, 'rb').read()
    centers = [(n['pos'][0], n['pos'][1]) for n in nodes]
    cell = 4096.0
    near_cells = set()
    for x, y in centers:
        for gx in range(int((x - reach) // cell), int((x + reach) // cell) + 1):
            for gy in range(int((y - reach) // cell), int((y + reach) // cell) + 1):
                near_cells.add((gx, gy))
    meshes = {}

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
            if world == COMMONWEALTH and typ == b'NAVM' and not flags & 0x20:
                b = data[p + 24:p + 24 + size]
                if flags & 0x40000:
                    b = zlib.decompress(b[4:])
                for t, v in subs(b):
                    if t != b'NVNM' or len(v) < 24:
                        continue
                    nver, magic = struct.unpack_from('<II', v, 0)
                    if nver != 15 or magic != 0xA5E9A03C:
                        continue
                    nv = struct.unpack_from('<I', v, 16)[0]
                    verts = list(struct.iter_unpack('<3f', v[20:20 + nv * 12]))
                    if not verts or not any((int(q[0] // cell), int(q[1] // cell)) in near_cells for q in verts):
                        continue
                    off = 20 + nv * 12
                    nt = struct.unpack_from('<I', v, off)[0]
                    off += 4
                    tris = list(struct.iter_unpack('<6HfIB', v[off:off + nt * 21]))
                    off += nt * 21
                    exts = []
                    if off + 4 <= len(v):
                        ne = struct.unpack_from('<I', v, off)[0]
                        off += 4
                        exts = list(struct.iter_unpack('<IIHB', v[off:off + ne * 11]))
                    meshes[fid] = (verts, tris, exts)
            p += 24 + size

    walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)
    return meshes


class NavGraph:
    """Every kept triangle with its corners, centre and neighbours (links and stitches)."""

    def __init__(self, meshes):
        self.key = {}     # (mesh, tri) -> id
        self.corners = []  # id -> (a, b, c) as (x, y, z)
        self.center = []
        self.nbrs = []    # id -> [(other id, (x0, y0), (x1, y1))]
        for fid, (verts, tris, _) in meshes.items():
            for i, t in enumerate(tris):
                if max(t[0], t[1], t[2]) >= len(verts):
                    continue
                a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
                self.key[(fid, i)] = len(self.corners)
                self.corners.append((a, b, c))
                self.center.append(((a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3, (a[2] + b[2] + c[2]) / 3))
                self.nbrs.append([])
        loose = collections.defaultdict(list)
        linked = 0
        for fid, (verts, tris, exts) in meshes.items():
            for i, t in enumerate(tris):
                me = self.key.get((fid, i))
                if me is None:
                    continue
                a, b, c = self.corners[me]
                edge = ((a, b), (b, c), (c, a))
                for ei in range(3):
                    link = t[3 + ei]
                    other = None
                    if t[7] & (1 << (8 + ei)):  # an edge into another navmesh
                        if link < len(exts):
                            other = self.key.get((exts[link][1], exts[link][2]))
                    elif link != 0xFFFF:
                        other = self.key.get((fid, link))
                    p0, p1 = edge[ei]
                    if other is not None:
                        if other > me:
                            self._join(me, other, p0, p1)
                            linked += 1
                    else:
                        loose[self._edge_key(p0, p1)].append((me, p0, p1))
        stitched = 0
        for group in loose.values():
            for k in range(len(group)):
                for m in range(k + 1, len(group)):
                    if group[k][0] != group[m][0] and group[m][0] not in [n[0] for n in self.nbrs[group[k][0]]]:
                        self._join(group[k][0], group[m][0], group[k][1], group[k][2])
                        stitched += 1
        # border edges that run along each other without sharing corners (a bridge deck's
        # navmesh meeting the bank's in a T): joined over the length they overlap
        edges = [e for group in loose.values() for e in group]
        buckets = collections.defaultdict(list)
        for i, (_, p0, p1) in enumerate(edges):
            for p in (p0, p1, ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2)):
                buckets[(int(p[0] // 96), int(p[1] // 96))].append(i)
        overlapped = 0
        tried = set()
        for ids in buckets.values():
            for a in range(len(ids)):
                for b in range(a + 1, len(ids)):
                    i, j = ids[a], ids[b]
                    if i == j or (i, j) in tried:
                        continue
                    tried.add((i, j))
                    ti, a0, a1 = edges[i]
                    tj, b0, b1 = edges[j]
                    if ti == tj or any(n[0] == tj for n in self.nbrs[ti]):
                        continue
                    span = self._overlap(a0, a1, b0, b1)
                    if span:
                        self._join(ti, tj, span[0], span[1])
                        overlapped += 1
        stitched += overlapped
        print(f'navmesh: {len(meshes)} meshes, {len(self.corners)} triangles, {linked} links, {stitched} stitched',
              file=sys.stderr)

    @staticmethod
    def _edge_key(p0, p1):
        q0 = (round(p0[0] / STITCH), round(p0[1] / STITCH), round(p0[2] / (STITCH * 4)))
        q1 = (round(p1[0] / STITCH), round(p1[1] / STITCH), round(p1[2] / (STITCH * 4)))
        return (q0, q1) if q0 <= q1 else (q1, q0)

    @staticmethod
    def _overlap(a0, a1, b0, b1, tol=12.0, ztol=48.0, least=20.0):
        """The stretch where two edges lie on one line (within tol, heights within ztol)."""
        dx, dy = a1[0] - a0[0], a1[1] - a0[1]
        ll = math.hypot(dx, dy)
        if ll < least:
            return None
        ux, uy = dx / ll, dy / ll
        for p in (b0, b1):
            if abs(-(p[0] - a0[0]) * uy + (p[1] - a0[1]) * ux) > tol:
                return None
        tb0 = (b0[0] - a0[0]) * ux + (b0[1] - a0[1]) * uy
        tb1 = (b1[0] - a0[0]) * ux + (b1[1] - a0[1]) * uy
        lo, hi = max(0.0, min(tb0, tb1)), min(ll, max(tb0, tb1))
        if hi - lo < least:
            return None
        za = a0[2] + (a1[2] - a0[2]) * ((lo + hi) / 2 / ll)
        tb = (lo + hi) / 2
        wb = 0.0 if abs(tb1 - tb0) < 1e-6 else (tb - tb0) / (tb1 - tb0)
        zb = b0[2] + (b1[2] - b0[2]) * wb
        if abs(za - zb) > ztol:
            return None
        return ((a0[0] + ux * lo, a0[1] + uy * lo, za), (a0[0] + ux * hi, a0[1] + uy * hi, za))

    def _join(self, a, b, p0, p1):
        s0, s1 = (p0[0], p0[1]), (p1[0], p1[1])
        self.nbrs[a].append((b, s0, s1))
        self.nbrs[b].append((a, s0, s1))


def dist_point_tri(px, py, tri):
    a, b, c = tri

    def side(p, q, r):
        return (p[0] - r[0]) * (q[1] - r[1]) - (q[0] - r[0]) * (p[1] - r[1])

    d1, d2, d3 = side((px, py), a, b), side((px, py), b, c), side((px, py), c, a)
    if not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0)):
        return 0.0

    def seg(p, q):
        dx, dy = q[0] - p[0], q[1] - p[1]
        ll = dx * dx + dy * dy
        t = 0.0 if ll < 1e-9 else max(0.0, min(1.0, ((px - p[0]) * dx + (py - p[1]) * dy) / ll))
        return math.hypot(px - p[0] - t * dx, py - p[1] - t * dy)

    return min(seg(a, b), seg(b, c), seg(c, a))


def max_flow(n, edges, s, t):
    """Dinic on an undirected graph; returns (flow, reachable-from-s after the flow)."""
    head = [[] for _ in range(n)]
    to, cap = [], []
    for u, v, c in edges:
        head[u].append(len(to)); to.append(v); cap.append(c)
        head[v].append(len(to)); to.append(u); cap.append(c)
    flow = 0.0
    while True:
        level = [-1] * n
        level[s] = 0
        q = collections.deque([s])
        while q:
            u = q.popleft()
            for e in head[u]:
                if cap[e] > 1e-9 and level[to[e]] < 0:
                    level[to[e]] = level[u] + 1
                    q.append(to[e])
        if level[t] < 0:
            break
        it = [0] * n
        while True:
            # iterative blocking-flow DFS
            stack, path = [s], []
            pushed = 0.0
            while stack:
                u = stack[-1]
                if u == t:
                    f = min(cap[e] for e in path)
                    for e in path:
                        cap[e] -= f
                        cap[e ^ 1] += f
                    pushed = f
                    break
                advanced = False
                while it[u] < len(head[u]):
                    e = head[u][it[u]]
                    v = to[e]
                    if cap[e] > 1e-9 and level[v] == level[u] + 1:
                        stack.append(v)
                        path.append(e)
                        advanced = True
                        break
                    it[u] += 1
                if not advanced:
                    stack.pop()
                    if path:
                        path.pop()
                    if stack:
                        it[stack[-1]] += 1
            if pushed <= 0:
                break
            flow += pushed
    seen = [False] * n
    seen[s] = True
    q = collections.deque([s])
    while q:
        u = q.popleft()
        for e in head[u]:
            if cap[e] > 1e-9 and not seen[to[e]]:
                seen[to[e]] = True
                q.append(to[e])
    return flow, seen


def spans_of(cut, zs):
    """Group cut openings that touch into runs; each run becomes the straight line between
    its two farthest-apart loose ends, with the open width it closes."""
    keyed = collections.defaultdict(list)

    def k(p):
        return (round(p[0]), round(p[1]))

    for i, (p0, p1, w) in enumerate(cut):
        keyed[k(p0)].append(i)
        keyed[k(p1)].append(i)
    parent = list(range(len(cut)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for ids in keyed.values():
        for i in ids[1:]:
            parent[find(i)] = find(ids[0])
    runs = collections.defaultdict(list)
    for i in range(len(cut)):
        runs[find(i)].append(i)
    out = []
    for ids in runs.values():
        pts = {}
        degree = collections.Counter()
        width = 0.0
        for i in ids:
            p0, p1, w = cut[i]
            width += w
            for p in (p0, p1):
                pts[k(p)] = p
                degree[k(p)] += 1
        ends = [pts[q] for q in pts if degree[q] == 1] or list(pts.values())
        best = (ends[0], ends[-1])
        far = -1.0
        for a in range(len(ends)):
            for b in range(a + 1, len(ends)):
                d = math.hypot(ends[a][0] - ends[b][0], ends[a][1] - ends[b][1])
                if d > far:
                    far, best = d, (ends[a], ends[b])
        a, b = best
        out.append([round(a[0]), round(a[1]), round(zs.get(k(a), 0.0)), round(b[0]), round(b[1]),
                    round(zs.get(k(b), 0.0)), round(width)])
    return out


def load_paths(path):
    text = open(path, encoding='utf-8').read()
    text = '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))
    return json.loads(text)['paths']


def road_exits(node, paths, r):
    """Where each road from the node crosses the circle of radius r: [(other node, x, y)]."""
    x, y = node['pos'][0], node['pos'][1]
    out = []
    for p in paths:
        if node['id'] not in (p['a'], p['b']) or p['a'] == p['b']:
            continue
        pts = p['points'] if p['a'] == node['id'] else list(reversed(p['points']))
        other = p['b'] if p['a'] == node['id'] else p['a']
        prev = (x, y)
        hit = None
        for q in pts:
            dq = math.hypot(q[0] - x, q[1] - y)
            if dq >= r:
                dp = math.hypot(prev[0] - x, prev[1] - y)
                t = 0.0 if dq - dp < 1e-6 else (r - dp) / (dq - dp)
                hit = (prev[0] + (q[0] - prev[0]) * t, prev[1] + (q[1] - prev[1]) * t)
                break
            prev = q
        if hit is None:  # a short road: its last point's direction, out to r
            dx, dy = prev[0] - x, prev[1] - y
            d = math.hypot(dx, dy)
            if d < 1.0:
                continue
            hit = (x + dx / d * r, y + dy / d * r)
        out.append((other, hit[0], hit[1]))
    return out


def node_cuts(g, node, paths):
    x, y, z = node['pos']
    rmax = RADII[-1]
    near = [i for i, c in enumerate(g.center) if abs(c[0] - x) < rmax + 3000 and abs(c[1] - y) < rmax + 3000]
    inside = {i for i in near if dist_point_tri(x, y, g.corners[i]) <= rmax}
    if not inside:
        return None
    start = min(inside, key=lambda i: math.hypot(g.center[i][0] - x, g.center[i][1] - y) + 0.5 * abs(g.center[i][2] - z))
    keep = {start}
    q = collections.deque([start])
    while q:
        u = q.popleft()
        for v, _, _ in g.nbrs[u]:
            if v in inside and v not in keep:
                keep.add(v)
                q.append(v)
    zs = {}
    for i in keep:
        for p in g.corners[i]:
            zs[(round(p[0]), round(p[1]))] = p[2]
    cuts = []
    for r in RADII:
        tris = [i for i in keep if dist_point_tri(x, y, g.corners[i]) <= r]
        ids = {t: n + 2 for n, t in enumerate(tris)}
        base = []
        portals = {}
        for t in tris:
            for v, p0, p1 in g.nbrs[t]:
                if v in ids and ids[v] > ids[t]:
                    w = max(1.0, math.hypot(p1[0] - p0[0], p1[1] - p0[1]))
                    base.append((ids[t], ids[v], w))
                    portals[(ids[t], ids[v])] = (p0, p1, w)
        for axis in AXES:
            fx, fy = math.sin(math.radians(axis)), math.cos(math.radians(axis))
            edges = list(base)
            ns = nt = 0
            for t in tris:
                a, b, c = g.corners[t]
                src = snk = False
                for p in (a, b, c, g.center[t]):
                    d = math.hypot(p[0] - x, p[1] - y)
                    if d < r * RIM:
                        continue
                    cs = ((p[0] - x) * fx + (p[1] - y) * fy) / d
                    src |= cs > CONE
                    snk |= cs < -CONE
                if src:
                    edges.append((0, ids[t], 1e12)); ns += 1
                if snk:
                    edges.append((ids[t], 1, 1e12)); nt += 1
            if not ns or not nt:
                continue  # one side has no ground (water, a cliff): nothing comes from there
            flow, seen = max_flow(len(tris) + 2, edges, 0, 1)
            if flow > 1e9:
                cuts.append({'axis': axis, 'r': r, 'width': -1, 'spans': []})  # one triangle spans both sides
                continue
            cut = [portals[e] for e in portals if seen[e[0]] != seen[e[1]]]
            cuts.append({'axis': axis, 'r': r, 'width': round(flow), 'spans': spans_of(cut, zs)})
        # each road that leaves the node: in where it crosses the edge, out where the others do
        exits = road_exits(node, paths, r)
        rim = []
        for t in tris:
            far = [p for p in (*g.corners[t], g.center[t]) if math.hypot(p[0] - x, p[1] - y) >= r * RIM]
            if far:
                rim.append((t, far))
        window = max(350.0, 0.3 * r)

        def near_exit(t, ex, ey, w):
            # the whole triangle, not its corners: a bridge deck is a few huge triangles
            return dist_point_tri(ex, ey, g.corners[t]) <= w

        def at_exit(ex, ey):
            # the roads are traced from the Pip-Boy map: where one crosses the edge may miss a
            # narrow deck; then the edge's triangles nearest to it (within 1200)
            got = [t for t, _ in rim if near_exit(t, ex, ey, window)]
            if got or not rim:
                return got
            d = {t: dist_point_tri(ex, ey, g.corners[t]) for t, _ in rim}
            best = min(d.values())
            return [t for t, v in d.items() if v <= min(1200.0, best + 200.0)] if best <= 1200.0 else []

        for i, (other, ex, ey) in enumerate(exits):
            axis = math.degrees(math.atan2(ex - x, ey - y)) % 360.0
            src = at_exit(ex, ey)
            if len(exits) > 1:
                snk = sorted({t for j, (_, ox, oy) in enumerate(exits) if j != i for t in at_exit(ox, oy)})
            else:  # a dead end: the far side of the disc
                fx, fy = (ex - x) / r, (ey - y) / r
                snk = [t for t, far in rim
                       if any(((p[0] - x) * fx + (p[1] - y) * fy) / max(1.0, math.hypot(p[0] - x, p[1] - y)) < -0.5 for p in far)]
            src_set = set(src)
            snk = [t for t in snk if t not in src_set]
            if not src or not snk:
                continue
            edges = list(base)
            edges += [(0, ids[t], 1e12) for t in src]
            edges += [(ids[t], 1, 1e12) for t in snk]
            flow, seen = max_flow(len(tris) + 2, edges, 0, 1)
            if flow > 1e9:
                cuts.append({'axis': round(axis, 1), 'r': r, 'width': -1, 'spans': [], 'road': other})
                continue
            cut = [portals[e] for e in portals if seen[e[0]] != seen[e[1]]]
            cuts.append({'axis': round(axis, 1), 'r': r, 'width': round(flow), 'spans': spans_of(cut, zs), 'road': other})
    return {'pos': [round(x), round(y), round(z)], 'triangles': len(keep), 'cuts': cuts}


def main():
    esm, roads_path, paths_path, out_path = sys.argv[1:5]
    nodes = load_nodes(roads_path)
    paths = load_paths(paths_path)
    meshes = read_navmeshes(esm, nodes, RADII[-1] + 600)
    g = NavGraph(meshes)
    out = {}
    for n in nodes:
        res = node_cuts(g, n, paths)
        if res is None:
            print(f"{n['id']}: no navmesh", file=sys.stderr)
            continue
        out[n['id']] = res
        best = min((c['width'] for c in res['cuts'] if c['width'] >= 0), default=-1)
        roads = [c for c in res['cuts'] if 'road' in c and c['width'] >= 0]
        road_best = min((c['width'] for c in roads), default=-1)
        print(f"{n['id']}: {res['triangles']} triangles, {len(res['cuts'])} cuts ({len(roads)} by road, narrowest "
              f"{road_best}), narrowest {best}", file=sys.stderr)
    with open(out_path, 'w', encoding='utf-8') as f:
        f.write('{\n  "comment": "tools/esm/chokes.py: navmesh min-cuts round each road node (axis: enemy side, '
                'game degrees; r: disc radius; width: open width closed; spans: [ax, ay, az, bx, by, bz, width]; '
                'road: the cut of the road to that node, the enemy coming in along it)",\n'
                '  "nodes": {\n')
        items = list(out.items())
        for k, (nid, res) in enumerate(items):
            f.write(f'    "{nid}": ' + json.dumps(res, separators=(',', ':')) + (',\n' if k + 1 < len(items) else '\n'))
        f.write('  }\n}\n')


if __name__ == '__main__':
    main()
