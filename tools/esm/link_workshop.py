"""Prove a workshop's route to an existing road endpoint and append the link."""

import argparse
import math
from pathlib import Path

from add_sectors import append_rows
from bridge_surfaces import BridgeSurfaces
from chokes import read_navmeshes
from repair_crossings import DryNavGround
from smooth_walk_routes import Surface, smooth
from walk_routes import Navigation, read_json, round_points, sample_segment, select_anchor


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data', type=Path)
    parser.add_argument('esm', type=Path)
    parser.add_argument('world', type=Path)
    parser.add_argument('workshop')
    parser.add_argument('road_endpoint')
    args = parser.parse_args()
    roads_file = args.data / 'roads.json'
    paths_file = args.data / 'walk_routes.json'
    roads = read_json(roads_file)
    walks = read_json(paths_file)
    pair = {args.workshop, args.road_endpoint}
    if any({p['a'], p['b']} == pair for p in walks['paths']):
        print('This pair already has a path record')
        return
    nodes = {n['id']: n for n in roads['nodes']}
    home = nodes.get(args.workshop)
    if not home or home['kind'] != 'settlement' or args.road_endpoint not in nodes or len(pair) != 2:
        parser.error('expected a workshop and a different road node')
    endpoints = set()
    for path in walks['paths']:
        if not path['verified'] or not path['points']:
            continue
        for name, point in ((path['a'], path['points'][0]), (path['b'], path['points'][-1])):
            if name == args.road_endpoint:
                endpoints.add(tuple(point))
    if len(endpoints) != 1:
        parser.error('road endpoint must have one exact verified anchor')
    point = endpoints.pop()

    reach = 20000
    seeds = list(sample_segment(home['pos'][:2], point[:2], 4096))
    bounds = (min(x for x, y in seeds) - reach, min(y for x, y in seeds) - reach,
              max(x for x, y in seeds) + reach, max(y for x, y in seeds) + reach)
    ground = DryNavGround(args.world, BridgeSurfaces(args.esm, bounds))
    mesh = read_navmeshes(args.esm, [{'pos': p} for p in seeds], reach)
    nav = Navigation(mesh, ground)
    start = select_anchor(nav, home)
    end = next((i for i in nav.nearest(point, 1, 1) if math.dist(nav.centers[i], point) < 0.03), None)
    if start is None or end is None:
        parser.error('no exact supported navmesh anchor for this link')
    points, _ = nav.route(start, end, [nav.centers[start], point], reach)
    if not points:
        parser.error('no connected dry navmesh for this pair')
    path = round_points(smooth(Surface(mesh), ground, points))
    assert tuple(path[-1]) == point

    if not any({e['a'], e['b']} == pair for e in roads['edges']):
        append_rows(roads_file, b'  ]', [dict(a=args.workshop, b=args.road_endpoint, road='dirt')])
    append_rows(paths_file, b']}', [dict(a=args.workshop, b=args.road_endpoint, points=path,
                                       reason='Verified dry route from the workshop', verified=True)])
    print(f'{args.workshop} to {args.road_endpoint}: verified dry route with {len(path)} points')


if __name__ == '__main__':
    main()
