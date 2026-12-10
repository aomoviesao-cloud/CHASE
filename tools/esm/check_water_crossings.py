"""Find unverified map traces crossing sustained open water in world.bin."""

import json
import math
from pathlib import Path
import struct
import sys

from walk_routes import Ground, cell, read_json, sample_segment


def open_water(ground, x, y):
    gx, gy = cell((x, y), 4096)
    entry = ground.cells.get((gx, gy))
    if not entry:
        return False
    water, base, heights = entry
    if water < -1e8:
        return False
    fx, fy = (x - gx * 4096) / 128, (y - gy * 4096) / 128
    ix, iy = min(31, int(fx)), min(31, int(fy))
    tx, ty = fx - ix, fy - iy
    offset = heights + (iy * 33 + ix) * 2
    a, b = struct.unpack_from('<2H', ground.data, offset)
    c, d = struct.unpack_from('<2H', ground.data, offset + 66)
    land = base + (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty
    if land >= water - 48:
        return False
    for cx, cy, top, hx, hy, angle in ground.decks.get(cell((x, y), 512), ()):
        if top < water:
            continue
        dx, dy = x - cx, y - cy
        cos, sin = math.cos(angle), math.sin(angle)
        if abs(dx * cos - dy * sin) <= hx + 12 and abs(dx * sin + dy * cos) <= hy + 12:
            return False
    return True


def water_run(ground, trace):
    longest, run = 0.0, 0.0
    for a, b in zip(trace, trace[1:]):
        samples = list(sample_segment(a, b, 100))
        for start, end in zip(samples, samples[1:]):
            if open_water(ground, (start[0] + end[0]) / 2, (start[1] + end[1]) / 2):
                run += math.dist(start, end)
                longest = max(longest, run)
            else:
                run = 0.0
    return longest


def validate(data, path):
    routes = read_json(path)
    roads = read_json(data / 'roads.json')
    nodes = {n['id']: n['pos'][:2] for n in roads['nodes']}
    traces = {frozenset((r['a'], r['b'])): r['points'] for r in read_json(data / 'road_paths.json')['paths']}
    ground = Ground(data / 'world.bin')
    changes = []
    for route in routes['paths']:
        if route['verified']:
            continue
        a, b = route['a'], route['b']
        trace = traces.get(frozenset((a, b)), [nodes[a], nodes[b]])
        run = water_run(ground, trace)
        if run >= 650:
            route.update(points=[], verified=True, reason='Unverified crossing over open water')
            changes.append((a, b, round(run)))
    return routes, changes


if __name__ == '__main__':
    data, path, output = map(Path, sys.argv[1:])
    result, changes = validate(data, path)
    for a, b, width in changes:
        print(f'{a} -> {b}: {width} units of open water')
    print(f'Closed {len(changes)} unverified open-water routes')
    output.write_text('{"approaches": [\n' + ',\n'.join(map(json.dumps, result['approaches'])) +
                      '\n], "paths": [\n' + ',\n'.join(map(json.dumps, result['paths'])) + '\n]}\n', encoding='utf-8')
