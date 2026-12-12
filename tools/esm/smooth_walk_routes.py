"""Straighten the walked routes of walk_routes.json without leaving walkable ground.

The search steps from triangle centre to edge middle to triangle centre, so its line
zig-zags and walks far longer than the way really is. Every stretch that can be walked in a
straight line is replaced by that line: each sample on it lies in the navmesh, on one
connected strip of triangles, with room for a Brahmin on both sides, on dry supported ground.
A stretch that cannot be proved straight keeps its points. Ends, roads and reasons stay.

usage: smooth_walk_routes.py <Fallout4.esm> <data/DPLC> <output.json>
"""

import argparse
from collections import defaultdict
import math
from pathlib import Path

from bridge_surfaces import BridgeSurfaces
from chokes import read_navmeshes
from refine_walk_routes import write_result
from walk_routes import Ground, cell, read_json, sample_segment

STEP = 40.0        # between two samples on a straight line
SIDE = 45.0        # room kept on both sides
BUCKET = 256
HEIGHT = 90.0      # a sample's surface this far from the line's own height is another floor
REACH = 6000.0     # longest straight stretch tried


class Surface:
    """The navmesh's triangles by place: is a point on walkable ground, and how high."""

    def __init__(self, meshes):
        self.buckets = defaultdict(list)
        for verts, tris, _ in meshes.values():
            for t in tris:
                if max(t[:3]) >= len(verts) or t[7] & 0x00040004:
                    continue
                a, b, c = (verts[i] for i in t[:3])
                det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
                if abs(det) < 1e-6:
                    continue
                tri = (a, b, c, det)
                for x in range(int(min(a[0], b[0], c[0]) // BUCKET), int(max(a[0], b[0], c[0]) // BUCKET) + 1):
                    for y in range(int(min(a[1], b[1], c[1]) // BUCKET), int(max(a[1], b[1], c[1]) // BUCKET) + 1):
                        self.buckets[x, y].append(tri)

    def height(self, x, y, z):
        best = None
        for a, b, c, det in self.buckets.get((int(x // BUCKET), int(y // BUCKET)), ()):
            u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / det
            v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / det
            if u < -0.01 or v < -0.01 or u + v > 1.01:
                continue
            h = u * a[2] + v * b[2] + (1 - u - v) * c[2]
            if abs(h - z) <= HEIGHT and (best is None or abs(h - z) < abs(best - z)):
                best = h
        return best


def walk_straight(surface, ground, a, b):
    """The points of a straight walk from a to b (its own heights), or None."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = math.hypot(dx, dy)
    if length < 1.0:
        return [a, b]
    nx, ny = -dy / length * SIDE, dx / length * SIDE
    steps = max(1, math.ceil(length / STEP))
    z = a[2]
    line = [a]
    for i in range(1, steps + 1):
        t = i / steps
        x, y = a[0] + dx * t, a[1] + dy * t
        h = surface.height(x, y, z)
        if h is None or not ground.supports((x, y, h)):
            return None
        if i < steps and (surface.height(x + nx, y + ny, h) is None or surface.height(x - nx, y - ny, h) is None):
            return None
        z = h
        line.append((x, y, h))
    if abs(z - b[2]) > 60.0:
        return None  # came out on another floor
    line[-1] = b
    return line


def keep_heights(line, tolerance=25.0):
    """Only the points where the ground's slope changes (the way is straight from above)."""
    out = [line[0]]
    first = 0
    while first + 1 < len(line):
        last = first + 1
        while last + 1 < len(line):
            a, b = line[first], line[last + 1]
            fits = all(abs(line[k][2] - (a[2] + (b[2] - a[2]) * (k - first) / (last + 1 - first))) <= tolerance
                       for k in range(first + 1, last + 1))
            if not fits:
                break
            last += 1
        out.append(line[last])
        first = last
    return out


def smooth(surface, ground, points):
    points = [tuple(p) for p in points]
    along = [0.0]
    for a, b in zip(points, points[1:]):
        along.append(along[-1] + math.dist(a[:2], b[:2]))
    out = [points[0]]
    i = 0
    while i + 1 < len(points):
        best, best_line = i + 1, None
        near = [j for j in range(i + 2, len(points))
                if math.dist(points[i][:2], points[j][:2]) <= REACH and along[j] - along[i] <= 4 * REACH]
        # the farthest first, thinned out, then every one near the first that fits
        for j in sorted(set(near[::-1][::4]), reverse=True):
            line = walk_straight(surface, ground, points[i], points[j])
            if line:
                best, best_line = j, line
                break
        for j in range(min(best + 3, len(points) - 1), best, -1):
            if j in near:
                line = walk_straight(surface, ground, points[i], points[j])
                if line:
                    best, best_line = j, line
                    break
        if best_line is None:
            for j in range(min(i + 5, len(points) - 1), i + 1, -1):
                line = walk_straight(surface, ground, points[i], points[j])
                if line:
                    best, best_line = j, line
                    break
        out += keep_heights(best_line)[1:] if best_line else [points[best]]
        i = best
    return out


def length(points):
    return sum(math.dist(a[:2], b[:2]) for a, b in zip(points, points[1:]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('esm', 'data', 'output'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    result = read_json(args.data / 'walk_routes.json')
    walked = [p for p in result['paths'] if len(p['points']) > 2]
    seeds, seen = [], set()
    for path in walked:
        for p in path['points']:
            key = cell(p, 4096)
            if key not in seen:
                seen.add(key)
                seeds.append({'pos': ((key[0] + 0.5) * 4096, (key[1] + 0.5) * 4096)})
    surface = Surface(read_navmeshes(args.esm, seeds, 4096))
    ground = Ground(args.data / 'world.bin', BridgeSurfaces(args.esm))
    print(f'{len(walked)} walked roads, navmesh read', flush=True)
    before = after = count_before = count_after = 0
    for path in walked:
        old = path['points']
        new = old
        for _ in range(4):  # a second look starts from the straightened line's own corners
            # corners lie far apart by now: points between give the next look places to cut from
            dense = [tuple(new[0])]
            for a, b in zip(new, new[1:]):
                parts = list(sample_segment(tuple(a), tuple(b), 400))
                dense += parts[1:]
            again = smooth(surface, ground, dense)
            if length(again) > length(new) - 20 and len(again) >= len(new):
                break
            new = again
        new = [[round(v, 2) for v in p] for p in new]
        new = [p for k, p in enumerate(new) if k == 0 or p != new[k - 1]]
        assert new[0] == list(old[0]) and new[-1] == list(old[-1])
        path['points'] = new
        before += length(old)
        after += length(new)
        count_before += len(old)
        count_after += len(new)
        print(f"{path['a']} -> {path['b']}: {length(old):.0f} -> {length(new):.0f}, {len(old)} -> {len(new)} points", flush=True)
    write_result(args.output, result)
    print(f'all: {before:.0f} -> {after:.0f} units, {count_before} -> {count_after} points')


if __name__ == '__main__':
    main()
