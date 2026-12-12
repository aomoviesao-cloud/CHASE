"""Append hostile sites outside the current sectors, then prove their approaches.

The existing zone and route records are retained as bytes. Run with --esm and
--world to add walking routes, or omit both to update the zone table only.
"""

import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
from statistics import median

from bridge_surfaces import BridgeSurfaces
from chokes import read_navmeshes
from repair_crossings import DryNavGround
from site_ids import canonical_site_id
from smooth_walk_routes import Surface, smooth
from walk_routes import Navigation, cell, read_json, round_points, sample_segment


PERMANENT_HOSTILES = {
    'cultists', 'forged', 'ghouls', 'gunners', 'machines', 'mirelurks', 'raiders', 'supermutants',
}


def append_rows(path, closing, rows):
    if not rows:
        return
    before = path.read_bytes()
    newline = b'\r\n' if b'\r\n' in before else b'\n'
    marker = newline + closing
    position = before.rindex(marker)
    additions = [b'    ' + json.dumps(row, ensure_ascii=True).encode('ascii') for row in rows]
    inserted = b',' + newline + (b',' + newline).join(additions)
    path.write_bytes(before[:position] + inserted + before[position:])


def infer_zones(sites, zones, roads):
    by_location = {s.get('location'): s for s in sites if s.get('location')}
    settlements = [n for n in roads['nodes'] if n['kind'] == 'settlement']
    settlement_cells = defaultdict(set)
    for n in settlements:
        s = by_location.get(n.get('location'), {})
        settlement_cells[n['id']].add(cell(n['pos'], 4096))
        settlement_cells[n['id']].update(tuple(g) for g in s.get('grounds', ()))
    coverage = set().union(*settlement_cells.values())
    occupied_locations = {n.get('location') for n in settlements if n.get('location')}
    zone_ids = {canonical_site_id(z['id']) for z in zones}
    added, excluded = [], {}
    for s in sites:
        sid, faction = canonical_site_id(s['id']), s.get('native')
        outdoor, indoor = s.get('folk', (0, 0))
        # An outdoor count at an unbounded marker can include nearby wanderers.
        # A Location ties the encounter to a place in the game.
        if sid in zone_ids or outdoor < 10 or faction not in PERMANENT_HOSTILES or not s.get('location'):
            continue
        if any(math.dist(s['pos'], z['center']) <= z['radius'] for z in zones):
            continue
        if s.get('location') in occupied_locations or cell(s['pos'], 4096) in coverage:
            excluded[sid] = 'Marker lies on the grounds of a workshop settlement.'
            continue
        parallels = [z for z in zones if z['faction'] == faction and z.get('clear') != 'none']
        if not parallels:
            parallels = zones
        typical_radius = median(z['radius'] for z in parallels)
        typical_strength = median(z['strength'] for z in parallels)
        patrol = sorted(math.dist(p, s['pos']) for p in s.get('people', ()))
        spread = patrol[(len(patrol) - 1) * 4 // 5] if patrol else 0
        grounds = 4096 * math.sqrt(len(s.get('grounds', ())) / math.pi)
        radius = 500 * round(max(3000, min(typical_radius * 1.5, max(spread + 800, grounds))) / 500)
        population = outdoor + indoor * 0.3
        strength = min(5.0, max(1.0, round(typical_strength * math.sqrt(population / 18) * 2) / 2))
        z = dict(id=sid, name=s['name'], faction=faction, center=s['pos'], radius=radius, strength=strength)
        z['location'] = s['location']
        # Extensively spread outdoor encounters may never clear their Location.
        if grounds > typical_radius or (not s.get('boss') and outdoor >= 2 * indoor):
            z['clear'] = 'area'
        added.append(z)
    return added, excluded


def prove_approaches(esm, world, roads, zones, existing, wider=False):
    nodes = {n['id']: n for n in roads['nodes']}
    anchors = {}
    for path in existing['paths']:
        if not path['verified'] or not path['points']:
            continue
        for key, pos in ((path['a'], path['points'][0]), (path['b'], path['points'][-1])):
            if key in nodes:
                anchors.setdefault(key, set()).add(tuple(pos))
    # An approach must join the exact proven endpoint of one of the present roads.
    # Conflicting endpoints need a road repair before a new connection can use them.
    anchors = {key: next(iter(points)) for key, points in anchors.items() if len(points) == 1}
    candidates = {}
    for z in zones:
        choices = sorted((math.dist(z['center'], pos[:2]), key) for key, pos in anchors.items())
        distance, count = (48000, 14) if wider else (30000, 8)
        candidates[z['id']] = [key for d, key in choices if d <= distance][:count]
    seeds = [p for z in zones for key in candidates[z['id']]
             for p in sample_segment(anchors[key][:2], z['center'], 4096)]
    if not seeds:
        return [], [], {z['id']: 'No verified road endpoint within search distance.' for z in zones}
    reach = 10000
    bounds = (min(x for x, y in seeds) - reach, min(y for x, y in seeds) - reach,
              max(x for x, y in seeds) + reach, max(y for x, y in seeds) + reach)
    ground = DryNavGround(world, BridgeSurfaces(esm, bounds))
    mesh = read_navmeshes(esm, [{'pos': p} for p in set(seeds)], reach)
    nav = Navigation(mesh, ground)
    surface = Surface(mesh)
    anchor_triangles = {key: [i for i in nav.nearest(pos, 1, 1) if math.dist(pos, nav.centers[i]) < 0.03]
                        for key, pos in anchors.items()}
    approaches, paths, refused = [], [], {}
    for z in zones:
        name, center = z['id'], z['center']
        starts = [(key, tri) for key in candidates[name] for tri in anchor_triangles[key][:1]]
        nearby = nav.nearest(center, min(6000 if wider else 4000, z['radius']))
        goals = {}
        for goal in nearby:
            p = nav.centers[goal]
            if nav.neighbors(goal):
                goals.setdefault((cell(p, 500), round(p[2] / 200)), goal)
            if len(goals) == 12:
                break
        routes = []
        for goal in goals.values():
            end = nav.centers[goal]
            for key, start in starts:
                trace = [nav.centers[start], end]
                points, _ = nav.route(start, goal, trace, 6500)
                if points:
                    length = sum(math.dist(a, b) for a, b in zip(points, points[1:]))
                    routes.append((length, key, points))
            if routes:
                break
        if not routes:
            refused[name] = ('No exact verified road anchor in the supported navmesh.' if not starts else
                             'No supported navmesh near the sector centre.' if not goals else
                             'No connected dry navmesh from a verified road endpoint.')
            print(f'{name}: {refused[name]}', flush=True)
            continue
        _, key, points = min(routes, key=lambda result: result[:2])
        straight = smooth(surface, ground, points) if len(points) > 2 else points
        line = round_points(straight)
        assert tuple(line[0]) == anchors[key], (key, line[0], anchors[key])
        target = 'approach_' + name
        approaches.append(dict(id=target, zone=name, name=z.get('name', name), pos=line[-1], via=key))
        paths.append(dict(a=key, b=target, points=line, reason='', verified=True))
        print(f'{name}: verified from {key}', flush=True)
    return approaches, paths, refused


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data', type=Path)
    parser.add_argument('--esm', type=Path)
    parser.add_argument('--world', type=Path)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    if bool(args.esm) != bool(args.world):
        parser.error('--esm and --world must be supplied together')
    zone_file = args.data / 'zones.json'
    zones = [dict(z, id=canonical_site_id(z['id'])) for z in read_json(zone_file)['zones']]
    roads = read_json(args.data / 'roads.json')
    routes = args.data / 'walk_routes.json'
    existing = read_json(routes)
    added, excluded = infer_zones(read_json(args.data / 'sites.json')['sites'], zones, roads)
    if len(zones) + len(added) > 100:
        parser.error('The sector list must leave space in the 128-row Papyrus arrays')
    append_rows(zone_file, b'  ]', added)
    approaches, paths, refused = [], [], {}
    if args.esm:
        linked = {canonical_site_id(p['zone']) for p in existing['approaches']}
        linked.update(canonical_site_id(n['zone']) for n in roads['nodes'] if n.get('zone'))
        pending = [z for z in zones + added if z['id'] not in linked and not z.get('skipWith')]
        approaches, paths, refused = prove_approaches(args.esm, args.world, roads, pending, existing)
        if refused:
            print('Trying a wider search for the remaining approaches', flush=True)
            retry = [z for z in pending if z['id'] in refused]
            more, more_paths, refused = prove_approaches(args.esm, args.world, roads, retry, existing, wider=True)
            approaches.extend(more)
            paths.extend(more_paths)
        append_rows(routes, b'], "paths": [', approaches)
        append_rows(routes, b']}', paths)
    report = dict(added=added, excluded=excluded, approaches=approaches, refused=refused)
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + '\n', encoding='utf8')
    print(f'{len(added)} sectors, {len(paths)} new approaches, {len(refused)} refused')


if __name__ == '__main__':
    main()
