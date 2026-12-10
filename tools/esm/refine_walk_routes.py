"""Recheck unresolved Commonwealth roads in small regions, saving after each region."""

import argparse
from collections import defaultdict
import gc
import json
import math
from pathlib import Path

from bridge_surfaces import BridgeSurfaces
from chokes import read_navmeshes
from walk_routes import Ground, Navigation, cell, read_json, road_route, round_points, sample_segment, select_anchor


def traces_for(roads, traces, nodes):
    mapped = {}
    for path in traces:
        a, b = path['a'], path['b']
        mapped[a, b] = path['points']
        mapped[b, a] = list(reversed(path['points']))
    return {(road['a'], road['b']): mapped.get((road['a'], road['b']),
            [nodes[road['a']]['pos'][:2], nodes[road['b']]['pos'][:2]]) for road in roads}


def write_result(output, result):
    temporary = output.with_suffix('.tmp')
    temporary.write_text('{"approaches": [\n' + ',\n'.join(map(json.dumps, result['approaches'])) +
                         '\n], "paths": [\n' + ',\n'.join(map(json.dumps, result['paths'])) +
                         '\n]}\n', encoding='utf-8')
    temporary.replace(output)


def refine_region(esm, world, paths, traces, nodes, known):
    seeds = [point for path in paths for trace in (traces[path['a'], path['b']],)
             for a, b in zip(trace, trace[1:]) for point in sample_segment(a, b, 4096)]
    margin = 16096  # corridor plus nearby bridge pieces whose origin is outside it
    bounds = (min(p[0] for p in seeds) - margin, min(p[1] for p in seeds) - margin,
              max(p[0] for p in seeds) + margin, max(p[1] for p in seeds) + margin)
    ground = Ground(world, BridgeSurfaces(esm, bounds))
    nav = Navigation(read_navmeshes(esm, [{'pos': p} for p in seeds], 12000), ground)

    def anchor(name):
        if name not in known:
            return select_anchor(nav, nodes[name])
        nearby = nav.nearest(known[name], 1, 1)
        return next((triangle for triangle in nearby if math.dist(nav.centers[triangle], known[name]) < 0.03), None)

    supported = 0
    try:
        for path in paths:
            a, b = path['a'], path['b']
            start, end = anchor(a), anchor(b)
            if start is None or end is None:
                path['reason'] = 'Road endpoint has no walkable ground'
                continue
            points, reason = road_route(nav, start, end, traces[a, b])
            path['reason'] = reason
            if points:
                path['points'] = round_points(points)
                path['verified'] = True
                known[a], known[b] = path['points'][0], path['points'][-1]
                supported += 1
                print(f'New supported road: {a} -> {b}', flush=True)
    finally:
        Navigation.neighbors.cache_clear()
        Ground.segment.cache_clear()
    return supported


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('esm', 'data', 'baseline', 'output'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    roads = read_json(args.data / 'roads.json')
    result = read_json(args.output if args.output.is_file() else args.baseline)
    assert args.baseline.resolve() != args.output.resolve(), 'write to a separate output file'
    nodes = {node['id']: node for node in roads['nodes']}
    traces = traces_for(roads['edges'], read_json(args.data / 'road_paths.json')['paths'], nodes)
    known = {}
    regions = defaultdict(list)
    for path in result['paths']:
        a, b = path['a'], path['b']
        if path['points']:
            known[a], known[b] = path['points'][0], path['points'][-1]
        elif not path['verified']:
            trace = traces[a, b]
            center = tuple((u + v) / 2 for u, v in zip(trace[0], trace[-1]))
            regions[cell(center, 32000)].append(path)
    print(f'Rechecking {sum(map(len, regions.values()))} unresolved roads in {len(regions)} regions', flush=True)
    for region, paths in regions.items():
        supported = refine_region(args.esm, args.data / 'world.bin', paths, traces, nodes, known)
        write_result(args.output, result)
        print(f'Region {region}: {supported} new supported roads from {len(paths)} checks', flush=True)
        gc.collect()


if __name__ == '__main__':
    main()
