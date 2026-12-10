"""Find dry detours for closures that cut off important locations."""

from collections import defaultdict
from pathlib import Path
import gc
import json
import math
import sys

from bridge_surfaces import BridgeSurfaces
from check_water_crossings import open_water
from chokes import read_navmeshes
from refine_walk_routes import traces_for, write_result
from walk_routes import Ground, Navigation, cell, read_json, round_points, sample_segment, select_anchor


class DryNavGround(Ground):
    def supports(self, point):
        if super().supports(point):
            return True
        entry = self.cells.get(cell(point, 4096))
        return bool(entry and point[2] > entry[0] + 10 and not open_water(self, *point[:2]))


def main():
    esm, data, input_routes, output = map(Path, sys.argv[1:])
    roads = read_json(data / 'roads.json')
    nodes = {n['id']: n for n in roads['nodes']}
    traces = traces_for(roads['edges'], read_json(data / 'road_paths.json')['paths'], nodes)
    result = read_json(input_routes)
    known = {}
    groups = defaultdict(list)
    crossings = {
        'sanctuary_bridge', 'boston_airport', 'nordhagen_beach', 'croup_manor',
        'taffington_boathouse', 'murkwater_construction_site', 'hyde_park', 'charles_bridge',
    }
    closed = 'Unverified crossing over open water'
    for path in result['paths']:
        a, b = path['a'], path['b']
        if path['points']:
            known[a], known[b] = path['points'][0], path['points'][-1]
        elif path['reason'] == closed and ({a, b} & crossings):
            trace = traces[a, b]
            groups[cell(tuple((u + v) / 2 for u, v in zip(trace[0], trace[-1])), 30000)].append(path)
    write_result(output, result)

    def repair(group):
        seeds = [p for path in group for trace in (traces[path['a'], path['b']],)
                 for a, b in zip(trace, trace[1:]) for p in sample_segment(a, b, 4096)]
        reach = 15000
        bounds = (min(x for x, y in seeds) - reach, min(y for x, y in seeds) - reach,
                  max(x for x, y in seeds) + reach, max(y for x, y in seeds) + reach)
        ground = DryNavGround(data / 'world.bin', BridgeSurfaces(esm, bounds))
        nav = Navigation(read_navmeshes(esm, [{'pos': p} for p in seeds], reach), ground)

        def anchor(key):
            if key not in known:
                return select_anchor(nav, nodes[key])
            return next((k for k in nav.nearest(known[key], 1, 1)
                         if math.dist(known[key], nav.centers[k]) < 0.03), None)

        for path in group:
            a, b = path['a'], path['b']
            start, end = anchor(a), anchor(b)
            points = None
            if start is not None and end is not None:
                points, _ = nav.route(start, end, traces[a, b], reach)
            if points:
                path['points'] = round_points(points)
                known[a], known[b] = path['points'][0], path['points'][-1]
                path['reason'] = 'Verified dry detour around open water'
                write_result(output, result)
            print(f'{a} -> {b}: {"dry detour" if points else "no supported dry detour"}', flush=True)
        Navigation.neighbors.cache_clear()
        Ground.segment.cache_clear()

    for group in groups.values():
        repair(group)
        gc.collect()


if __name__ == '__main__':
    main()
