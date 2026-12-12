"""Adds each site's own people ("native") to data/DPLC/sites.json: who Fallout4.esm
places there. Every actor placed in the site's location cells (interiors) or outside
within NEAR units of its map marker is counted by its factions (its NPC record's, or
those of its template or levelled list); generic hostile robots count as "machines" and
the wildlife that attacks as "critters"; the strongest group is the site's. OVERRIDES below win where the lore says more than the head count.
Also writes "people": where the site's people stand outdoors (see below).
usage: site_factions.py <Fallout4.esm> <sites.json>   (rewrites sites.json in place)"""
import collections, json, math, re, struct, sys, zlib

esm, sites_path = sys.argv[1:3]
SHOW = set(sys.argv[3:])  # site ids whose head count is printed
data = open(esm, 'rb').read()
NEAR = 2500.0

# faction EditorID words -> our faction names, the first match wins (order matters)
SIDES = [
    ('triggerm', 'triggermen'), ('forged', 'forged'), ('childrenofatom', 'cultists'),
    ('supermutant', 'supermutants'), ('mutanthound', 'supermutants'), ('mirelurk', 'mirelurks'),
    ('feralghoul', 'ghouls'), ('deathclaw', 'deathclaws'), ('gunner', 'gunners'), ('raider', 'raiders'),
    ('brotherhood', 'brotherhood'), ('bos', 'brotherhood'), ('railroad', 'railroad'),
    ('institute', 'institute'), ('synth', 'institute'), ('minutem', 'minutemen'),
    ('diamondcity', 'diamondcity'), ('dmnd', 'diamondcity'), ('goodneighbor', 'goodneighbor'),
    ('vault81', 'vault81'), ('covenant', 'covenant'), ('atomcat', 'atomcats'),
    ('bunkerhill', 'bunkerhill'), ('workshopnpc', 'settlers'), ('settler', 'settlers'),
]
# Read from the actor's own EditorID before its factions (seen 2026-11-15: Listening Post
# Bravo's hostile robots carry a Brotherhood quest's name and counted as the Brotherhood;
# Milton General's robots and the insects round Lake Quannapowitt were not counted):
# hostile robots ("machines") and the wildlife that attacks ("critters", wild on the map).
BODY = [
    ('protectron', 'machines'), ('mrgutsy', 'machines'), ('assaultron', 'machines'),
    ('sentrybot', 'machines'), ('eyebot', 'machines'), ('mrhandy', 'machines'),
    ('drhandy', 'machines'), ('robobrain', 'machines'),
    ('bloatfly', 'critters'), ('bloodbug', 'critters'), ('stingwing', 'critters'),
    ('radscorpion', 'critters'), ('molerat', 'critters'), ('radroach', 'critters'),
    ('viciousdog', 'critters'), ('yaoguai', 'critters'),
]
TURRET_OWNERS = ('dmnd', 'diamondcity', 'raider', 'gunner', 'minutem', 'settler', 'workshop', 'triggerm',
                 'goodneighbor', 'bunkerhill', 'covenant', 'vault81')
# A place is its strongest people's, not its most numerous (seen 2026-11-15: a few
# molerats outvoted Listening Post Bravo's robots, insects Lake Quannapowitt's mirelurks):
# votes weigh by fighting strength (as Doctrine::unitPower in the sim).
# (Not the armies and towns: a Brotherhood squad of a Railroad quest would outvote the
# Railroad's own HQ.)
PEOPLE_RACES = {0x00013746, 0x000EAFB6}  # HumanRace, GhoulRace
RESIDENT = 'resident'  # a named person of no faction: settlers where no other side is counted
QUEST_ACTOR = re.compile(r'(MQ|Mq|RE|DN|MS|POI)[0-9A-Z_]')  # quest, random-encounter, dungeon actors
POWER = {'raiders': 0.9, 'supermutants': 2.5, 'ghouls': 0.7, 'mirelurks': 1.5, 'deathclaws': 6.0,
         'critters': 0.5, 'machines': 1.2}
# places where the head count is not the story (the owner's word, the lore)
OVERRIDES = {
    'wrvr_broadcast_station': 'diamondcity',  # Travis's station (Diamond City Radio)
    'diamond_city': 'diamondcity',            # their people stand in worldspaces of their own
    'goodneighbor': 'goodneighbor',
    # checked against game guides 2026-11-15 where the head count looked wrong
    'libertalia': 'raiders',                  # a raider shanty town on the boats
    'back_alley_camp': 'raiders',             # the Fens raider camp
    'charles_view_amphitheater': '',          # the Pillars of the Community, a neutral cult
    'cabot_house': '',                        # the Cabots and their guards (a few roaches outside)
    'uss_constitution': 'ironsides',          # Ironsides and his robot crew (friendly)
    'uss_constitution_2': 'ironsides',
    'uss_constitution_2_2': 'ironsides',
    'general_atomics_galleria': 'robots',     # the Galleria's shop robots, friendly unless the Director turns them
    'swan_s_pond': 'supermutants',            # Swan, the behemoth in the pond (not placed in the open)
    'museum_of_witchcraft': 'deathclaws',
    'rocky_cave': 'virgil',                 # Virgil's lab inside (a friend; the deathclaw outside is a passer-by)
    'crater_of_atom': 'craterofatom',         # the Children of Atom at the Crater: at peace with the player (Kingsport's are not)     # the deathclaw (not placed: an encounter); the Gunners are its dead
    # no source found and the count is a quest's few: left to nobody rather than guessed
    'weatherby_savings_loan': '',
    'fort_hagen_filling_station': '',
    'hesters_consumer_robotics': '',
}


def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i + 4]
        n = struct.unpack_from('<H', buf, i + 4)[0]
        yield t, buf[i + 6:i + 6 + n]
        i += 6 + n


def body(p, size, flags):
    b = data[p + 24:p + 24 + size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b


fac_edid = {}        # FACT fid -> EditorID
npc = {}             # NPC_ fid -> (edid, [faction fids], template fid)
npc_race = {}        # NPC_ fid -> RNAM race fid
lvln = {}            # LVLN fid -> (edid, [entry fids])
cell_loc = {}        # CELL fid -> XLCN location fid
actors = []          # (base fid, cell fid, world, x, y)


def walk(start, end, world, cell):
    p = start
    while p < end:
        typ = data[p:p + 4]
        size = struct.unpack_from('<I', data, p + 4)[0]
        if typ == b'GRUP':
            label, gtype = struct.unpack_from('<Ii', data, p + 8)
            walk(p + 24, p + size, label if gtype == 1 else world, label if gtype == 6 else cell)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p + 8)
        if typ == b'FACT':
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID':
                    fac_edid[fid] = v.rstrip(b'\0').decode('latin1')
        elif typ == b'NPC_':
            edid, facs, tpl = '', [], 0
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID':
                    edid = v.rstrip(b'\0').decode('latin1')
                elif t == b'SNAM' and len(v) >= 4:
                    facs.append(struct.unpack_from('<I', v)[0])
                elif t == b'TPLT' and len(v) >= 4:
                    tpl = struct.unpack_from('<I', v)[0]
                elif t == b'RNAM' and len(v) >= 4:
                    npc_race[fid] = struct.unpack_from('<I', v)[0]
            npc[fid] = (edid, facs, tpl)
        elif typ == b'LVLN':
            edid, entries = '', []
            for t, v in subs(body(p, size, flags)):
                if t == b'EDID':
                    edid = v.rstrip(b'\0').decode('latin1')
                elif t == b'LVLO' and len(v) >= 8:
                    entries.append(struct.unpack_from('<I', v, 4)[0])
            lvln[fid] = (edid, entries)
        elif typ == b'CELL':
            for t, v in subs(body(p, size, flags)):
                if t == b'XLCN' and len(v) >= 4:
                    cell_loc[fid] = struct.unpack_from('<I', v)[0]
        # initially disabled (0x800): quest people who come later; starts dead (0x200):
        # bodies laid out for a story (the Gunners the Museum of Witchcraft's deathclaw killed)
        elif typ == b'ACHR' and not flags & 0x800 and not flags & 0x200:
            name = pos = None
            for t, v in subs(body(p, size, flags)):
                if t == b'NAME':
                    name = struct.unpack_from('<I', v)[0]
                elif t == b'DATA':
                    pos = struct.unpack_from('<6f', v)
            if name and pos:
                actors.append((name, cell, world, pos[0], pos[1]))
        p += 24 + size


walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None, None)


def side_of_words(text):
    t = text.lower()
    for word, side in SIDES:
        if word in t:
            return side
    return ''


memo = {}


def side_of(fid, depth=0):
    """Our faction name for an actor base (NPC_ or LVLN), '' unknown or wildlife."""
    if (fid, depth == 0) in memo or depth > 6:
        return memo.get((fid, depth == 0), '')
    side = ''
    own = (npc.get(fid) or lvln.get(fid) or ('',))[0].lower()
    # generic ones only (levelled, "Defense", "Enc"): a named robot is a character
    # (Graygarden's supervisors, the Cabots' sentry bot, Ironsides' crew)
    generic = any(w in own for w in ('lvl', 'defense', 'enc'))
    # only by the placed actor's own name: a named one (whose template is a generic
    # robot) is not a machine, nor counted through its template
    for word, s in BODY if depth == 0 else ():
        if word in own and generic and 'corpse' not in own:
            memo[(fid, depth == 0)] = s
            return s
    # a turret counts for its builders (raiders', Diamond City's...), else for nobody
    # (the Peabodys' own turret, a quest's turrets)
    if 'turret' in own and not any(w in own for w in TURRET_OWNERS):
        memo[(fid, depth == 0)] = ''
        return ''
    if fid in npc:
        edid, facs, tpl = npc[fid]
        for f in facs:
            side = side_of_words(fac_edid.get(f, ''))
            if side:
                break
        if not side and tpl:
            side = side_of(tpl, depth + 1)
        if not side:
            side = side_of_words(edid)
    elif fid in lvln:
        edid, entries = lvln[fid]
        side = side_of_words(edid)
        if not side:
            votes = collections.Counter(s for s in (side_of(e, depth + 1) for e in entries) if s)
            side = votes.most_common(1)[0][0] if votes else ''
    # A named person of no faction who lives there (seen 2026-11-21: the Peabodys at
    # Peabody House, Trudy and Patrick at Drumlin Diner counted for nobody, so a camp of
    # ours took their homes): a resident, a settler where nobody else is counted (below).
    # Only people (human or ghoul, not children), only by the placed actor's own record,
    # never through a generic template; not a quest's or an encounter's actors, nor bodies.
    if (not side and depth == 0 and fid in npc and not generic and npc_race.get(fid) in PEOPLE_RACES and
            not QUEST_ACTOR.match(npc[fid][0]) and not any(w in own for w in ('corpse', 'cryo', 'dead'))):
        side = RESIDENT
    memo[(fid, depth == 0)] = side
    return side


lines = open(sites_path, encoding='utf-8').read().split('\n')
site_re = re.compile(r'^\s*\{"id": "([^"]+)".*"pos": \[(-?\d+), (-?\d+)\]')
loc_re = re.compile(r'"location": "Fallout4\.esm\|0x([0-9A-Fa-f]+)"')
sites = []
for i, l in enumerate(lines):
    m = site_re.match(l)
    if m:
        lm = loc_re.search(l)
        sites.append((i, m.group(1), float(m.group(2)), float(m.group(3)), int(lm.group(1), 16) if lm else 0))

# actors by where they stand: interior location, or the exterior grid (for NEAR)
by_loc = collections.defaultdict(list)
grid = collections.defaultdict(list)
for base, cell, world, x, y in actors:
    side = side_of(base)
    if not side:
        continue
    if world == 0x3C:
        grid[(int(x // NEAR), int(y // NEAR))].append((x, y, side))
    elif side == 'critters':
        continue  # vermin indoors do not make a place theirs (seen 2026-11-15: Vault 111's roaches)
    elif cell in cell_loc:
        by_loc[cell_loc[cell]].append(side)

# Who a place's people are: those inside its Location, and every outdoor actor whose
# nearest place it is, within VOTE (seen 2026-11-15: a fixed 2500 round the marker missed
# Forest Grove Marsh's ghouls, who stand 2500-4000 from it).
VOTE = 4000.0
outvotes = collections.defaultdict(collections.Counter)
for cellpeople in grid.values():
    for ax, ay, side in cellpeople:
        best, bd = None, VOTE
        for k, (i, sid, x, y, loc) in enumerate(sites):
            d = math.hypot(ax - x, ay - y)
            if d < bd:
                best, bd = k, d
        if best is not None:
            outvotes[best][side] += 1
natives = {}
counts = collections.Counter()
for k, (i, sid, x, y, loc) in enumerate(sites):
    heads_here = collections.Counter(by_loc.get(loc, []))
    heads_here.update(outvotes.get(k, {}))
    # residents are settlers only where no other side is counted
    residents = heads_here.pop(RESIDENT, 0)
    if residents and not heads_here:
        heads_here['settlers'] = residents
    votes = collections.Counter({s: n * POWER.get(s, 1.0) for s, n in heads_here.items()})
    native = OVERRIDES.get(sid, votes.most_common(1)[0][0] if votes else '')
    if sid in SHOW:
        print(sid, dict(votes), '->', native or '(none)', file=sys.stderr)
    counts[native or '(none)'] += 1
    natives[k] = native

# Where each place's people stand outdoors ("people": its ground on the war map, seen
# 2026-11-15: a circle round the place left downtown Boston empty though its streets are
# full of raiders, super mutants and ghouls, and drew a raider brewery whose people stay
# inside as a wide camp): every outdoor actor goes to the nearest place of its own side
# within FAR; one with no such place is a wanderer (small groups in the wilds) and holds
# nothing. Points are snapped to SNAP units and merged.
FAR = 9000.0
SNAP = 250.0
people = collections.defaultdict(set)  # site index -> {(x, y)} snapped
heads = collections.Counter()           # site index -> its people outdoors (not merged)
lost = collections.Counter()
# Creatures with no place of their kind near hold where they stand all the same (seen
# 2026-11-15: the Charles River's mirelurks): data/DPLC/wild.json, next to sites.json.
WILD = {'ghouls', 'mirelurks', 'deathclaws'}  # not stray insects and molerats (specks everywhere)
CREATURES = WILD | {'critters'}
wild = set()
outdoor = [(ax, ay, side) for cellpeople in grid.values() for ax, ay, side in cellpeople]
for ax, ay, side in outdoor:
    if side == RESIDENT:
        side = 'settlers'  # a resident stands for the settlers of the place
    best, bd = None, FAR
    for k, (i, sid, x, y, loc) in enumerate(sites):
        # creatures are one "wild" on the map: the insects round Lake Quannapowitt are
        # its mirelurks' ground too (seen 2026-11-15)
        if natives.get(k) != side and not (side in CREATURES and natives.get(k) in CREATURES):
            continue
        d = math.hypot(ax - x, ay - y)
        if d < bd:
            best, bd = k, d
    if best is None:
        lost[side] += 1
        if side in WILD:
            wild.add((int(round(ax / SNAP) * SNAP), int(round(ay / SNAP) * SNAP), side))
        continue
    people[best].add((int(round(ax / SNAP) * SNAP), int(round(ay / SNAP) * SNAP)))
    heads[best] += 1
print('outdoor people with no place of their side within %d:' % FAR, dict(lost), file=sys.stderr)

for k, (i, sid, x, y, loc) in enumerate(sites):
    native = natives[k]
    pts = sorted(people.get(k, ())) if native else []
    # "folk": how many they are, [outdoors, inside its Location] (a big gang holds more
    # land round it than a small one, seen 2026-11-15: the map was mostly nobody's)
    inside = sum(1 for s in by_loc.get(loc, []) if s == native or (s == RESIDENT and native == 'settlers')) if native else 0
    folk = [heads.get(k, 0), inside] if native else [0, 0]
    if sid in SHOW:
        print(sid, 'people', len(pts), 'folk', folk, file=sys.stderr)
    l = re.sub(r', "native": "[^"]*"', '', lines[i])
    l = re.sub(r', "reach": \d+', '', l)
    l = re.sub(r', "people": \[\[.*?\]\]', '', l)
    l = re.sub(r', "folk": \[\d+, \d+\]', '', l)
    if native:
        l = re.sub(r'\}(,?)\s*$', ', "native": "%s"}\\1' % native, l)
    if pts:
        l = re.sub(r'\}(,?)\s*$', ', "people": [%s]}\\1' % ', '.join('[%d, %d]' % p for p in pts), l)
    if folk[0] or folk[1]:
        l = re.sub(r'\}(,?)\s*$', ', "folk": [%d, %d]}\\1' % tuple(folk), l)
    lines[i] = l
open(sites_path, 'w', encoding='utf-8', newline='').write('\n'.join(lines))
import os
wild_path = os.path.join(os.path.dirname(sites_path), 'wild.json')
with open(wild_path, 'w', encoding='utf-8', newline='') as f:
    f.write('{\n  "comment": "Creatures with no place of their kind within 9000: they hold where they stand. '
            'Written by tools/esm/site_factions.py from Fallout4.esm.",\n  "wild": [\n')
    f.write(',\n'.join('    [%d, %d, "%s"]' % p for p in sorted(wild)))
    f.write('\n  ]\n}\n')
print(len(wild), 'wild points ->', wild_path, file=sys.stderr)
print(len(sites), 'sites:', ', '.join('%s %d' % kv for kv in counts.most_common()), file=sys.stderr)
