"""Places where Sim Settlements 2's people settle during its story: data/DPLC/guest_bases.json.

  - "bases": a place of the game that the Commonwealth Police Department moves into. Its people
    stand under enable markers that the mod named by quest stage; the markers of people who live
    there are kept, those of a battle ("During") or of the quest's failure ("Fail") are not.
  - "sites": the mod's own places with a map marker of their own, in the form of sites.json. They
    hold nothing while the mod keeps the marker off.

Only FormIDs, positions and names of map markers are written.
usage: guest_bases.py <Fallout 4 Data folder> <out guest_bases.json>
"""
import json
import os
import struct
import sys
import zlib

CHAPTER2 = "SS2_XPAC_Chapter2.esm"
CHAPTER3 = "SS2_XPAC_Chapter3.esm"
# enable marker name prefix -> our site
CPD_BASES = (
    ("SS2C2_CPD_BADTFL_HQ_", "badtfl_regional_office"),
    ("SS2C2_CPD_SBPD_Ext_", "south_boston_police_department"),
    ("SS2C2_CPD_EBPD_", "east_boston_police_station"),
    ("SS2C2_CPD_P8_", "police_precinct_8"),
    ("SS2C2_CPD_2_1a_Staff", "police_precinct_8"),
)
NOT_LIVING_THERE = ("_During", "_Fail")
# map marker name -> (plugin, id, people)
OWN_PLACES = {
    "Nightingale Camp": (CHAPTER2, "nightingale_camp", "nightingales"),
    "Supplier Safehouse": (CHAPTER3, "nltc_safehouse", "nltc"),
}


def subs(b):
    p, big = 0, None
    while p + 6 <= len(b):
        tag = b[p:p + 4]
        n = struct.unpack_from("<H", b, p + 4)[0]
        p += 6
        if tag == b"XXXX":
            big = struct.unpack_from("<I", b, p)[0]
            p += n
            continue
        if big is not None:
            n, big = big, None
        yield tag, b[p:p + n]
        p += n


def references(path):
    """(type, FormID without its plugin byte, off at the start, first value of each field) of the
    plugin's own references."""
    data = open(path, "rb").read()
    header = struct.unpack_from("<I", data, 4)[0]
    own = sum(1 for tag, _ in subs(data[24:24 + header]) if tag == b"MAST")

    def walk(p, end):
        while p < end:
            size = struct.unpack_from("<I", data, p + 4)[0]
            if data[p:p + 4] == b"GRUP":
                yield from walk(p + 24, p + size)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if data[p:p + 4] in (b"REFR", b"ACHR") and fid >> 24 == own:
                body = data[p + 24:p + 24 + size]
                if flags & 0x40000:
                    body = zlib.decompress(body[4:])
                if b"EDID" in body or b"XMRK" in body or b"XESP" in body:
                    fields = {}
                    for tag, value in subs(body):
                        fields.setdefault(tag, value)
                    yield data[p:p + 4], fid & 0xFFFFFF, bool(flags & 0x800), fields
            p += 24 + size

    yield from walk(24 + header, len(data))


def text(value):
    return value.rstrip(b"\0").decode("latin1")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    folder, out = sys.argv[1:]
    bases, places = {}, []
    for plugin in (CHAPTER2, CHAPTER3):
        rows = list(references(os.path.join(folder, plugin)))
        # the markers people stand under (an enable parent of an actor)
        of_people = {struct.unpack_from("<I", f[b"XESP"])[0] & 0xFFFFFF for kind, _, _, f in rows
                     if kind == b"ACHR" and b"XESP" in f}
        for _, fid, off, fields in rows:
            name = text(fields.get(b"EDID", b""))
            if plugin == CHAPTER2 and off and fid in of_people:
                for prefix, site in CPD_BASES:
                    if name.startswith(prefix) and not any(word in name for word in NOT_LIVING_THERE):
                        bases.setdefault(site, []).append(f"0x{fid:06X}")
            if b"XMRK" in fields:
                known = OWN_PLACES.get(text(fields.get(b"FULL", b"")))
                if known and known[0] == plugin:
                    x, y, z = struct.unpack_from("<3f", fields[b"DATA"])
                    places.append({"id": known[1], "name": text(fields[b"FULL"]), "pos": [round(x), round(y)], "z": round(z),
                                   "role": "none", "biome": "urban", "marker": f"{plugin}|0x{fid:06X}",
                                   "kind": fields.get(b"TNAM", b"\0")[0], "native": known[2], "needs": plugin})
    missing = {site for _, site in CPD_BASES} - set(bases)
    missing |= {name for name in OWN_PLACES if name not in {p["name"] for p in places}}
    if missing:
        sys.exit(f"not found: {sorted(missing)}")
    rows = [{"site": site, "people": "cpd", "plugin": CHAPTER2, "enable": sorted(ids)} for site, ids in sorted(bases.items())]
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write('{\n  "sites": [\n' + ",\n".join("    " + json.dumps(p) for p in places) + "\n  ],\n")
        f.write('  "bases": [\n' + ",\n".join("    " + json.dumps(b) for b in rows) + "\n  ]\n}\n")
    print(f"{len(rows)} bases, {len(places)} places")


if __name__ == "__main__":
    main()
