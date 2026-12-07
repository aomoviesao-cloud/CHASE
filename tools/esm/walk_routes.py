"""Build walkable Commonwealth routes from the read-only game NAVM and world.bin."""

import argparse
from collections import defaultdict
from functools import lru_cache
import heapq
import json
import math
from pathlib import Path
import struct

from chokes import read_navmeshes
from interior_anchors import point_seg_dist_2d, strip_comments


def read_json(path):
    return json.loads(strip_comments(path.read_text(encoding="utf-8-sig")))


def midpoint(a, b):
    return tuple((x + y) / 2 for x, y in zip(a, b))


def cell(p, size):
    return int(p[0] // size), int(p[1] // size)


class Ground:
    def __init__(self, path):
        self.data = data = path.read_bytes()
        magic, version, default, count, floors, obstacles, roads = struct.unpack_from("<4sIf4I", data)
        if magic != b"DPLW" or version != 2:
            raise ValueError("Expected world.bin version 2")
        self.cells = {}
        offset = 28
        for _ in range(count):
            x, y, water, base = struct.unpack_from("<hhff", data, offset)
            self.cells[x, y] = (water, base, offset + 12)
            offset += 12 + 33 * 33 * 2
        self.decks = defaultdict(list)
        for x, y, bottom, hx, hy, height, heading in struct.iter_unpack(
            "<fffHHHH", data[offset:offset + floors * 20]
        ):
            if height == 0:
                continue
            reach = math.hypot(hx, hy)
            for gx in range(int((x - reach) // 512), int((x + reach) // 512) + 1):
                for gy in range(int((y - reach) // 512), int((y + reach) // 512) + 1):
                    self.decks[gx, gy].append((x, y, bottom + height, hx, hy, math.radians(heading / 100)))

    def supports(self, p):
        x, y, z = p
        gx, gy = cell(p, 4096)
        entry = self.cells.get((gx, gy))
        if entry is None:
            return False
        water, base, heights = entry
        if z < water + 6:
            return False
        fx, fy = (x - gx * 4096) / 128, (y - gy * 4096) / 128
        ix, iy = min(31, int(fx)), min(31, int(fy))
        tx, ty = fx - ix, fy - iy
        offset = heights + (iy * 33 + ix) * 2
        a, b = struct.unpack_from("<2H", self.data, offset)
        c, d = struct.unpack_from("<2H", self.data, offset + 66)
        land = base + (a * (1-tx) + b * tx) * (1-ty) + (c * (1-tx) + d * tx) * ty
        if land >= water and abs(z - land) <= 180:
            return True
        for cx, cy, top, hx, hy, heading in self.decks.get(cell(p, 512), ()):
            if abs(top - z) > 140 or top < water:
                continue
            dx, dy = x - cx, y - cy
            c, s = math.cos(heading), math.sin(heading)
            if abs(dx*c - dy*s) <= hx + 12 and abs(dx*s + dy*c) <= hy + 12:
                return True
        return False

    @lru_cache(maxsize=160000)
    def segment(self, a, b):
        steps = max(1, math.ceil(math.dist(a, b) / 100))
        return all(self.supports(tuple(x + (y-x)*i/steps for x, y in zip(a, b)))
                   for i in range(steps + 1))


class Navigation:
    def __init__(self, meshes, ground):
        self.meshes = meshes
        self.ground = ground
        self.centers = {}
        self.buckets = defaultdict(list)
        for fid, (verts, tris, _) in meshes.items():
            for i, t in enumerate(tris):
                if max(t[:3]) >= len(verts) or t[7] & 0x00040004:
                    continue
                verts3 = [verts[v] for v in t[:3]]
                p = tuple(sum(v) / 3 for v in zip(*verts3))
                if not ground.supports(p):
                    continue
                key = (fid, i)
                self.centers[key] = p
                self.buckets[cell(p, 512)].append(key)

    def nearest(self, p, radius, height_limit=None):
        gx, gy = cell(p, 512)
        count = math.ceil(radius / 512)
        near = []
        for x in range(gx-count, gx+count+1):
            for y in range(gy-count, gy+count+1):
                for key in self.buckets.get((x, y), ()):
                    q = self.centers[key]
                    if height_limit is not None and abs(q[2] - p[2]) > height_limit:
                        continue
                    d = math.dist(q[:2], p[:2])
                    if d <= radius:
                        near.append((d, key))
        return [key for _, key in sorted(near)]

    @lru_cache(maxsize=100000)
    def neighbors(self, key):
        fid, i = key
        verts, tris, external = self.meshes[fid]
        tri = tris[i]
        p = self.centers[key]
        result = []
        for k, link in enumerate(tri[3:6]):
            if tri[7] & (0x100 << k):
                if link >= len(external):
                    continue
                _, other_mesh, other_tri, _ = external[link]
                other = other_mesh, other_tri
            else:
                other = fid, link
            q = self.centers.get(other)
            if q is None:
                continue
            a, b = verts[tri[k]], verts[tri[(k + 1) % 3]]
            if math.dist(a, b) < 24:
                continue
            # The portal must also lie on the destination triangle. This rules out
            # jumping between decks, through one-way drop links or across missing spans.
            other_verts, other_tris, _ = self.meshes[other[0]]
            other_indices = other_tris[other[1]]
            portal = midpoint(a, b)
            matching = None
            for j in range(3):
                c, d = other_verts[other_indices[j]], other_verts[other_indices[(j+1)%3]]
                if point_seg_dist_2d(*portal[:2], *c[:2], *d[:2]) > 12:
                    continue
                dx, dy = d[0] - c[0], d[1] - c[1]
                denom = dx*dx + dy*dy
                if denom == 0:
                    continue
                t = max(0, min(1, ((portal[0]-c[0])*dx + (portal[1]-c[1])*dy)/denom))
                target = tuple(u + (v-u)*t for u, v in zip(c, d))
                if math.dist(portal, target) <= 20:
                    matching = target
                    break
            if matching is None or not self.ground.segment(p, portal) or not self.ground.segment(matching, q):
                continue
            result.append((other, portal, matching))
        return result

    def route(self, start, goal, trace, limit):
        dest = self.centers[goal]
        segments = list(zip(trace, trace[1:]))

        @lru_cache(maxsize=None)
        def distance_from_trace(key):
            p = self.centers[key]
            return min(point_seg_dist_2d(*p[:2], *a[:2], *b[:2]) for a, b in segments)

        score = {start: 0.0}
        came_from = {}
        queue = [(math.dist(self.centers[start], dest), 0.0, start)]
        while queue:
            _, cost, key = heapq.heappop(queue)
            if cost != score[key]:
                continue
            if key == goal:
                points = [dest]
                width = 0.0
                while key != start:
                    width = max(width, distance_from_trace(key))
                    key, portal, matching = came_from[key]
                    points.extend((matching, portal, self.centers[key]))
                # Portals and centres are retained so a turn cannot cut a corner.
                return list(dict.fromkeys(reversed(points))), width
            p = self.centers[key]
            for other, portal, matching in self.neighbors(key):
                deviation = distance_from_trace(other)
                if deviation > limit and other != goal:
                    continue
                q = self.centers[other]
                leg = math.dist(p, portal) + math.dist(portal, matching) + math.dist(matching, q)
                total = cost + leg * (1 + deviation / 700)
                if total >= score.get(other, math.inf):
                    continue
                score[other] = total
                came_from[other] = key, portal, matching
                heapq.heappush(queue, (total + math.dist(q, dest), total, other))
        return None, 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("esm", type=Path)
    parser.add_argument("data", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    roads = read_json(args.data / "roads.json")
    traces = read_json(args.data / "road_paths.json")["paths"]
    zones = read_json(args.data / "zones.json")["zones"]
    nodes = {n["id"]: n for n in roads["nodes"]}
    trace_by_edge = {(p["a"], p["b"]): p["points"] for p in traces}
    for p in traces:
        trace_by_edge[p["b"], p["a"]] = list(reversed(p["points"]))
    seeds = list(nodes.values())
    seeds += [{"pos": p} for trace in traces for p in trace["points"]]
    seeds += [{"pos": z["center"]} for z in zones if "center" in z]
    ground = Ground(args.data / "world.bin")
    nav = Navigation(read_navmeshes(args.esm, seeds, 5800), ground)
    print(f"Surface-supported triangles: {len(nav.centers)}", flush=True)
    anchors = {}
    for key, n in nodes.items():
        near = nav.nearest(n["pos"], 1000, 260)
        if not near and n["kind"] != "bridge":
            near = nav.nearest(n["pos"], 1300, 1200)
        if near:
            anchors[key] = near[0]

    paths = []

    def record(a, b, result, reason="", blocked=False):
        points, _ = result
        points = [list(map(lambda v: round(v, 2), p)) for p in points] if points else []
        paths.append(dict(a=a, b=b, points=points, reason=reason, verified=bool(points) or blocked))
        if not points or reason:
            print(f"{a} -> {b}: {reason}", flush=True)

    for e in roads["edges"]:
        a, b = e["a"], e["b"]
        trace = trace_by_edge.get((a, b), [nodes[a]["pos"], nodes[b]["pos"]])
        if a not in anchors or b not in anchors:
            record(a, b, (None, 0), "Road endpoint has no walkable ground")
            continue
        result = nav.route(anchors[a], anchors[b], trace, 700)
        reason = ""
        if result[0] is None:
            result = nav.route(anchors[a], anchors[b], trace, 6000)
            reason = "Detour around blocked ground" if result[0] else "Walkable connection unverified"
        # This water crossing contain neither a mapped road nor a NavMesh connection.
        unsupported_crossing = {a, b} == {"warwick_homestead", "spectacle_island"}
        if unsupported_crossing and not result[0]:
            reason = "No connected dry crossing"
        record(a, b, result, reason, unsupported_crossing)

    approaches = []
    linked = {n["zone"] for n in nodes.values() if n.get("zone")}
    for z in zones:
        if z["id"] in linked or "center" not in z:
            continue
        center = z["center"]
        # Use the nearest several anchors, with the same distance limit for every zone.
        candidates = sorted(
            (math.dist(center, nodes[key]["pos"][:2]), key)
            for key in anchors
            if math.dist(center, nodes[key]["pos"][:2]) <= 24000
        )[:4]
        nearby = nav.nearest(center, min(1500, z["radius"]), None)
        for goal in nearby[:4]:
            p = nav.centers[goal]
            possible = []
            for _, key in candidates:
                trace = [nav.centers[anchors[key]], p]
                route = nav.route(anchors[key], goal, trace, 6500)
                if route[0]:
                    possible.append((sum(math.dist(a, b) for a, b in zip(route[0], route[0][1:])),
                                     key, trace, route))
            if possible:
                _, key, _, route = min(possible)
                target = "approach_" + z["id"]
                approaches.append(dict(id=target, zone=z["id"], name=z.get("name", z["id"]),
                                       pos=[round(v, 2) for v in p], via=key))
                record(key, target, route)
                break
        else:
            print(f"{z['id']}: no verified local approach", flush=True)

    args.output.write_text('{"approaches": [\n' +
                           ',\n'.join(json.dumps(p, ensure_ascii=True) for p in approaches) +
                           '\n], "paths": [\n' +
                           ',\n'.join(json.dumps(p, ensure_ascii=True) for p in paths) +
                           '\n]}\n', encoding="utf-8")
    print(f"{sum(bool(p['points']) for p in paths)}/{len(paths)} routes, {len(approaches)} approach nodes")


if __name__ == "__main__":
    main()
