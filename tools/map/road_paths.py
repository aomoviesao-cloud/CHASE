"""Writes data/DPLC/road_paths.json: each road of roads.json (a straight line from one
node to the next) as it really runs on the Pip-Boy map, found along the roads traced
from the map texture (worldmap.py road_mask). The war map draws our safe roads and the
dangerous ones there, and colours the ground they cross.
usage: road_paths.py <WorldMap_d.dds or .png> <roads.json> <road_paths.json>"""
import heapq, json, math, os, re, sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import worldmap  # noqa: E402

TEX = 2048
STEP = 2            # searched at half the texture's resolution
MARGIN = 40         # around the straight line's box, in search pixels
COST_ROAD, COST_LAND, COST_WATER = 1.0, 7.0, 14.0
MAX_DETOUR = 2.4    # longer than this x the straight line: keep the straight line
MAX_OFF_ROAD = 0.45  # more of the way off the roads than this: try the loose rule below
# Seen 2026-11-21: 37 of 106 roads drawn as straight red lines across buildings and hills
# (dirt tracks and lair spurs the map texture does not show). A way over land beats a
# straight line: kept if not much longer and not across the water (a boat link stays a
# straight line).
MAX_DETOUR_LOOSE = 3.0
MAX_WATER = 0.2
EPS = 1.2           # line tolerance, texture pixels
# the war map's world <-> texture transform (Workshop_CaravanMenu.as W2T)
WORLD_W, NW_X, NW_Y = 253952.0, -135168.0, 106496.0
GUT_L, GUT_R, GUT_T, GUT_B = 0.026855, 0.024541, 0.020020, 0.033267


def w2t(x, y):
    nx, ny = (x - NW_X) / WORLD_W, (NW_Y - y) / WORLD_W
    return TEX * (GUT_L + nx * (1 - GUT_L - GUT_R)), TEX * (GUT_T + ny * (1 - GUT_T - GUT_B))


def t2w(tx, ty):
    nx = (tx / TEX - GUT_L) / (1 - GUT_L - GUT_R)
    ny = (ty / TEX - GUT_T) / (1 - GUT_T - GUT_B)
    return NW_X + nx * WORLD_W, NW_Y - ny * WORLD_W


def strip_comments(text):
    return '\n'.join(l for l in text.split('\n') if not l.lstrip().startswith('//'))


def main():
    src, roads_path, out_path = sys.argv[1:4]
    img = Image.open(src).convert('RGB')
    if img.size != (TEX, TEX):
        img = img.resize((TEX, TEX), Image.LANCZOS)
    rgb = np.asarray(img, dtype=np.int32)
    lum = np.asarray(img.convert('L'), dtype=np.float32)
    wet = worldmap.wet_mask(rgb, lum)
    road = worldmap.road_mask(img, wet)
    # half resolution: a cell is road if any of its pixels is
    h = TEX // STEP
    road_s = road.reshape(h, STEP, h, STEP).any(axis=(1, 3))
    wet_s = wet.reshape(h, STEP, h, STEP).all(axis=(1, 3))
    cost = np.where(road_s, COST_ROAD, np.where(wet_s, COST_WATER, COST_LAND))

    data = json.loads(strip_comments(open(roads_path, encoding='utf-8').read()))
    pos = {n['id']: (n['pos'][0], n['pos'][1]) for n in data['nodes']}
    out, kept, straight = [], 0, 0
    for e in data['edges']:
        a, b = e['a'], e['b']
        if a not in pos or b not in pos:
            continue
        ta, tb = w2t(*pos[a]), w2t(*pos[b])
        sa = (int(ta[0] / STEP), int(ta[1] / STEP))
        sb = (int(tb[0] / STEP), int(tb[1] / STEP))
        x0 = max(0, min(sa[0], sb[0]) - MARGIN)
        x1 = min(h - 1, max(sa[0], sb[0]) + MARGIN)
        y0 = max(0, min(sa[1], sb[1]) - MARGIN)
        y1 = min(h - 1, max(sa[1], sb[1]) + MARGIN)
        path = search(cost, sa, sb, x0, y0, x1, y1)
        line = math.hypot(tb[0] - ta[0], tb[1] - ta[1])
        if not path:
            straight += 1
            print('straight: %s - %s (no way found)' % (a, b), file=sys.stderr)
            continue
        length = sum(math.hypot(path[i + 1][0] - path[i][0], path[i + 1][1] - path[i][1]) for i in range(len(path) - 1)) * STEP
        off = sum(1 for x, y in path if not road_s[y, x]) / len(path)
        water = sum(1 for x, y in path if wet_s[y, x] and not road_s[y, x]) / len(path)
        strict = length <= MAX_DETOUR * line and off <= MAX_OFF_ROAD
        loose = length <= MAX_DETOUR_LOOSE * line and water <= MAX_WATER
        if line > 1 and not strict and not loose:
            straight += 1
            print('straight: %s - %s (detour %.1f, off road %.0f%%, water %.0f%%)' % (a, b, length / line, off * 100, water * 100), file=sys.stderr)
            continue
        pts = [ta] + [((x + 0.5) * STEP, (y + 0.5) * STEP) for x, y in path[1:-1]] + [tb]
        pts = worldmap.simplify_open(pts, EPS)
        world = [t2w(x, y) for x, y in pts]
        out.append('  ' + json.dumps({"a": a, "b": b, "points": [[round(x), round(y)] for x, y in world]}))
        kept += 1
    with open(out_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// Each road of roads.json as it runs on the Pip-Boy map (world units), written by\n')
        f.write('// tools/map/road_paths.py from the roads traced on the map texture.\n')
        f.write('{"paths": [\n' + ',\n'.join(out) + '\n]}\n')
    print('%d roads follow the map, %d stay straight' % (kept, straight), file=sys.stderr)


def search(cost, start, goal, x0, y0, x1, y1):
    """Cheapest way through the cost grid inside the box (8 neighbours), or []."""
    if not (x0 <= start[0] <= x1 and y0 <= start[1] <= y1 and x0 <= goal[0] <= x1 and y0 <= goal[1] <= y1):
        return []
    best = {start: 0.0}
    came = {}
    heap = [(0.0, start)]
    steps = ((1, 0, 1.0), (-1, 0, 1.0), (0, 1, 1.0), (0, -1, 1.0),
             (1, 1, 1.4142), (1, -1, 1.4142), (-1, 1, 1.4142), (-1, -1, 1.4142))
    gx, gy = goal
    while heap:
        f, cur = heapq.heappop(heap)
        if cur == goal:
            path = [cur]
            while cur in came:
                cur = came[cur]
                path.append(cur)
            return path[::-1]
        g = best[cur]
        if f - math.hypot(gx - cur[0], gy - cur[1]) * 1.0 > g + 1e-6:
            continue  # a stale entry
        cx, cy = cur
        for dx, dy, d in steps:
            nx, ny = cx + dx, cy + dy
            if nx < x0 or nx > x1 or ny < y0 or ny > y1:
                continue
            ng = g + d * (cost[cy, cx] + cost[ny, nx]) * 0.5
            n = (nx, ny)
            if ng < best.get(n, 1e18):
                best[n] = ng
                came[n] = cur
                heapq.heappush(heap, (ng + math.hypot(gx - nx, gy - ny) * 1.0, n))
    return []


if __name__ == '__main__':
    main()
