"""Writes data/DPLC/sites.json: every Commonwealth map marker with a role for the war.
The role comes from the marker's kind (its map icon) and, for places whose lore says otherwise, from the
table below. Workshop settlements, faction homes and quest places get no role: they
stay as the game made them. Interiors are never touched (markers stand outside).
usage: sites.py <Fallout4.esm> <Fallout4_en.STRINGS> > data/DPLC/sites.json"""
import json, re, struct, sys, zlib
from site_ids import canonical_site_id

esm, strings = sys.argv[1:]
data = open(esm, 'rb').read()

sb = open(strings, 'rb').read()
cnt = struct.unpack_from('<I', sb, 0)[0]
base = 8 + cnt * 8
names = {}
for i in range(cnt):
    sid, off = struct.unpack_from('<II', sb, 8 + i * 8)
    s = base + off
    names[sid] = sb[s:sb.index(b'\0', s)].decode('cp1252', 'replace')

def subs(buf):
    i = 0
    while i + 6 <= len(buf):
        t = buf[i:i+4]; n = struct.unpack_from('<H', buf, i+4)[0]
        yield t, buf[i+6:i+6+n]
        i += 6 + n

markers = []
# The two cities with worldspaces of their own: their map marker (by its kind) stands
# there. Goodneighbor's world shares the Commonwealth's coordinates; Diamond City's does
# not, so it is put where its gate door opens in the Commonwealth (XTEL of 0xC4486).
CITY_WORLDS = {0xF94: (2, (-13832.0, -29680.0, 1352.0)), 0x54BD5: (29, None)}
loc_of_marker = {}  # map marker REFR -> the LCTN that names it (LCTN MNAM)
cell_loc = {}       # exterior cell grid -> its LCTN (XLCN), for markers no LCTN names
def walk(start, end, world):
    p = start
    while p < end:
        typ = data[p:p+4]; size = struct.unpack_from('<I', data, p+4)[0]
        if typ == b'GRUP':
            label, gtype = struct.unpack_from('<Ii', data, p+8)
            walk(p + 24, p + size, label if gtype == 1 else world)
            p += size
            continue
        flags, fid = struct.unpack_from('<II', data, p+8)
        if typ == b'LCTN':
            b = data[p+24:p+24+size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            for t, v in subs(b):
                if t == b'MNAM' and len(v) >= 4:
                    loc_of_marker[struct.unpack_from('<I', v)[0]] = fid
        if typ == b'CELL' and world == 0x3C:
            b = data[p+24:p+24+size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            grid = loc = None
            for t, v in subs(b):
                if t == b'XCLC': grid = struct.unpack_from('<ii', v)
                elif t == b'XLCN': loc = struct.unpack_from('<I', v)[0]
            if grid and loc:
                cell_loc[grid] = loc
        if typ == b'REFR' and (world == 0x3C or world in CITY_WORLDS):
            b = data[p+24:p+24+size]
            if flags & 0x40000:
                b = zlib.decompress(b[4:])
            base_ = full = pos = mtype = None
            for t, v in subs(b):
                if t == b'NAME': base_ = struct.unpack_from('<I', v)[0]
                elif t == b'FULL' and len(v) == 4: full = struct.unpack_from('<I', v)[0]
                elif t == b'TNAM' and len(v) >= 1: mtype = v[0]
                elif t == b'DATA': pos = struct.unpack_from('<fff', v)
            if base_ == 0x10 and pos and (world == 0x3C or mtype == CITY_WORLDS[world][0]):
                if world != 0x3C and CITY_WORLDS[world][1]:
                    pos = CITY_WORLDS[world][1]  # where its gate opens in the Commonwealth
                markers.append((names.get(full, ''), fid, pos, mtype))
        p += 24 + size
walk(24 + struct.unpack_from('<I', data, 4)[0], len(data), None)

# Map icon kind -> role.
BY_KIND = {
    1: 'town', 10: 'town', 11: 'town', 13: 'town', 18: 'town', 26: 'town', 44: 'town', 56: 'town',
    7: 'base', 58: 'base', 16: 'base',
    31: 'hospital', 20: 'hospital',
    33: 'factory', 4: 'factory', 32: 'factory', 35: 'factory',
    36: 'depot', 40: 'depot', 61: 'depot', 38: 'depot', 9: 'depot', 51: 'depot', 27: 'depot',
    42: 'watch', 62: 'watch', 54: 'watch', 24: 'watch', 19: 'watch', 22: 'watch', 52: 'watch',
}
# Lore first.
BY_NAME = {
    'Saugus Ironworks': 'foundry',
    # Gunner HQ: ours to hold unless SS2 Chapter 2 (or 3, which needs it) is loaded.
    'Gunners Plaza': 'base',
    'Fort Strong': 'base', 'National Guard Training Yard': 'base', 'Navy Yard': 'base',
    'Camp Kendall': 'base', 'Cambridge Raider Base': 'base', 'Waypoint Echo': 'base',
    'S. Boston Military Checkpoint': 'base', 'Coast Guard Pier': 'base',
    'Quincy Ruins': 'town', 'University Point': 'town', 'Concord': 'town', 'Lexington': 'town',
    'Salem': 'town', 'Malden Center': 'town', 'Natick Banks': 'town', 'Hyde Park': 'town',
    'Mass Bay Medical Center': 'hospital', 'Kendall Hospital': 'hospital',
    'Milton General Hospital': 'hospital', 'Medford Memorial Hospital': 'hospital',
    'Corvega Assembly Plant': 'factory', 'General Atomics Factory': 'factory',
    'Wilson Atomatoys Factory': 'factory', 'Gwinnett Brewery': 'factory',
    'Irish Pride Industries Shipyard': 'factory', 'Poseidon Energy': 'factory',
    'NH&M Freight Depot': 'depot', 'Federal Ration Stockpile': 'depot',
    'Federal Supply Cache 84NE': 'depot', 'Boston Police Rationing Site': 'depot',
    'Hardware Town': 'depot', 'Super Duper Mart': 'depot', 'Long Wharf': 'depot',
    'Custom House Tower': 'watch', 'Trinity Tower': 'watch', 'Jimbo\'s Tower': 'watch',
    'Hub 360': 'watch', 'Dorchester Heights Monument': 'watch', 'Mass Pike Interchange': 'watch',
    'Recon Bunker Theta': 'watch', 'Listening Post Bravo': 'watch',
}
# Left as they are: workshop settlements, faction homes, quest places, vaults, nature.
NO_ROLE = {
    'Abernathy Farm', 'Sanctuary', 'Red Rocket Truck Stop', 'Starlight Drive In', 'County Crossing',
    'Finch Farm', 'Graygarden', 'Greentop Nursery', 'Somerville Place', 'Tenpines Bluff', 'The Slog',
    'Warwick Homestead', 'Oberland Station', 'Nordhagen Beach', 'Coastal Cottage', 'Croup Manor',
    'Hangman\'s Alley', 'Jamaica Plain', 'Kingsport Lighthouse', 'Murkwater Construction Site',
    'Outpost Zimonja', 'Spectacle Island', 'Sunshine Tidings Co-op', 'Taffington Boathouse',
    'Egret Tours Marina', 'Boston Airport', 'Bunker Hill', 'Covenant', 'The Castle',
    'Vault 81', 'Vault 81 Atrium', 'Vault 111', 'Vault 114', 'Vault 75', 'Vault 95', 'Vault-Tec Regional HQ',
    'Railroad HQ', 'Mercer Safehouse', 'The Institute', 'The Prydwen', 'Old North Church',
    'USS Constitution', 'Mass Fusion Building', 'Mass Fusion Executive Suite', 'Fort Hagen',
    'Parsons State Insane Asylum', 'Cabot House', 'Sentinel Site', 'Crater of Atom', 'Crater House',
    'Libertalia', 'Yangtze', 'Swan\'s Pond', 'Museum of Witchcraft', 'Pickman Gallery',
    'ArcJet Systems', 'Cambridge Police Station', 'Boston Public Library', 'Museum of Freedom',
    'Massachusetts State House', 'Faneuil Hall', 'Boston Common', 'Edge of the Glowing Sea',
    'Combat Zone', 'Diamond City', 'Goodneighbor', 'Hubris Comics',
}
# Another mod owns the place (as zones.json skipWith). Gunners Plaza is in the war with SS2
# Chapter 2 too (its sector is): taken in SS2's quest, it falls here as well.
SKIP_WITH = {}
# A place far smaller than the reach of a place (Balance::nativeReach 2000): how far round
# its marker it holds. The ship's Location covers whole cells of the yard round it.
REACH = {'USS Constitution': 1200}
# Where it lies is the game's own secret: known only once the player was in it.
SECRET = {'The Institute'}

def slug(name, fid):
    s = re.sub(r'[^a-z0-9]+', '_', name.lower()).strip('_')
    return canonical_site_id(s) or f'marker_{fid:x}'

sites, seen = [], set()
for name, fid, (x, y, z), kind in sorted(markers, key=lambda m: (m[0], m[1])):
    if not name:
        continue
    sid = slug(name, fid)
    if sid == 'libertalia':
        name = 'Libertalia'
    role = 'none' if name in NO_ROLE else BY_NAME.get(name, BY_KIND.get(kind, 'none'))
    while sid in seen:
        sid += '_2'
    seen.add(sid)
    site = {'id': sid, 'name': name, 'pos': [round(x), round(y)], 'z': round(z), 'role': role,
            'marker': f'Fallout4.esm|0x{fid:06X}', 'kind': kind}
    loc = loc_of_marker.get(fid) or cell_loc.get((int(x) // 4096, int(y) // 4096))
    if loc:
        site['location'] = f'Fallout4.esm|0x{loc:08X}'
    if name in SKIP_WITH:
        site['skipWith'] = SKIP_WITH[name]
    if name in REACH:
        site['reach'] = REACH[name]
    if name in SECRET:
        site['secret'] = True
    sites.append(site)

print('{')
print('  // Written by tools/esm/sites.py from Fallout4.esm map markers.')
print('  // role: town, base, hospital, factory, foundry, depot, watch, none. Edit freely;')
print('  // "pieces": [["0xFORM", x, y, rot], ...] lays a site out by hand (else automatic).')
print('  "sites": [')
print(',\n'.join('    ' + json.dumps(s, ensure_ascii=True) for s in sites))
print('  ]')
print('}')
