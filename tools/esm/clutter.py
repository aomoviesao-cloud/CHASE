"""Extracts precombine-safe vanilla enemy faction clutter references from Fallout4.esm.

Finds enemy camp gore, trophies, cages, chains, and camp props (Super Mutant and Raider
clutter) while excluding every reference listed in any CELL XCRI precombined-reference
table, every InitiallyDisabled (0x800) or Deleted (0x20) reference, and every reference
controlled by an Enable Parent (XESP).

Writes compact JSON: {"refs": ["0x0010D745", ...], "count": N}

usage: clutter.py <Fallout4.esm> <out.json>
"""
import json
import re
import struct
import sys
import zlib

if len(sys.argv) != 3:
    sys.stderr.write("usage: clutter.py <Fallout4.esm> <out.json>\n")
    sys.exit(2)

esm_path, out_path = sys.argv[1:3]
data = open(esm_path, "rb").read()

CLUTTER_TYPES = {b"CONT", b"STAT", b"SCOL", b"MSTT", b"ACTI", b"FURN"}

CLUTTER_EDID = re.compile(
    r"^(?:"
    r"MeatBag(?:001|002|_Floor001|_Floor002|_Fallen.*|_BagOnly)?"
    r"|SuperMutantCamp.*"
    r"|SuperMutant_Chain.*"
    r"|SuperMutantTotem.*"
    r"|Supermutant[-_]Clutter.*"
    r"|SupermutantCookingCauldron.*"
    r"|BonesSkullStatic.*"
    r"|RaiderCampPole.*"
    r"|RaiderCampCage.*"
    r"|RaiderDismembered.*"
    r"|RaiderBanner.*"
    r")$",
    re.I,
)

# Super mutant camp building pieces: scrap sheets, beams and brackets often close a hole in a
# roof or a floor, so the sweep never takes them (the sky showed through Faneuil Hall's ceiling
# where they had been taken away). They are written as "keep": the game puts back any an older
# sweep took.
BUILDING_EDID = re.compile(
    r"^SuperMutantCamp(?:Scrap|Beam|Bracket|Wall|Floor|Roof|Ramp|Stair|Platform|Plank|Walkway|Fence|Door|Gate|Shack|Tower|Bridge).*$",
    re.I,
)


def subs(buf):
    i = 0
    n = len(buf)
    while i + 6 <= n:
        t = buf[i : i + 4]
        sz = struct.unpack_from("<H", buf, i + 4)[0]
        yield t, buf[i + 6 : i + 6 + sz]
        i += 6 + sz


def body(p, size, flags):
    b = data[p + 24 : p + 24 + size]
    return zlib.decompress(b[4:]) if flags & 0x40000 else b


bases = {}
all_xcri = set()


def pass_bases_and_xcri(start, end):
    p = start
    while p < end:
        typ = data[p : p + 4]
        size = struct.unpack_from("<I", data, p + 4)[0]
        if typ == b"GRUP":
            pass_bases_and_xcri(p + 24, p + size)
            p += size
            continue
        flags, fid = struct.unpack_from("<II", data, p + 8)
        if typ in CLUTTER_TYPES:
            for st, sv in subs(body(p, size, flags)):
                if st == b"EDID":
                    edid = sv.rstrip(b"\0").decode("latin1")
                    if CLUTTER_EDID.match(edid):
                        bases[fid] = (typ.decode("ascii"), edid)
                    break
        elif typ == b"CELL":
            for st, sv in subs(body(p, size, flags)):
                if st == b"XCRI" and len(sv) >= 8:
                    nmesh, nref = struct.unpack_from("<II", sv, 0)
                    off = 8 + nmesh * 4
                    if off + nref * 4 <= len(sv):
                        all_xcri.update(struct.unpack_from(f"<{nref}I", sv, off))
        p += 24 + size


safe_refs = set()
keep_refs = set()
stats = {
    "xcri_skipped": 0,
    "disabled_skipped": 0,
    "deleted_skipped": 0,
    "xesp_skipped": 0,
}
faneuil_matches = []
cur_cell = ""


def pass_refs(start, end):
    global cur_cell
    p = start
    while p < end:
        typ = data[p : p + 4]
        size = struct.unpack_from("<I", data, p + 4)[0]
        if typ == b"GRUP":
            pass_refs(p + 24, p + size)
            p += size
            continue
        flags, fid = struct.unpack_from("<II", data, p + 8)
        if typ == b"CELL":
            cur_cell = ""
            for st, sv in subs(body(p, size, flags)):
                if st == b"EDID":
                    cur_cell = sv.rstrip(b"\0").decode("latin1")
                    break
        elif typ == b"REFR":
            name = None
            has_xesp = False
            for st, sv in subs(body(p, size, flags)):
                if st == b"NAME" and len(sv) >= 4:
                    name = struct.unpack_from("<I", sv, 0)[0]
                elif st == b"XESP":
                    has_xesp = True
            if name in bases:
                if flags & 0x20:
                    stats["deleted_skipped"] += 1
                elif flags & 0x800:
                    stats["disabled_skipped"] += 1
                elif fid in all_xcri:
                    stats["xcri_skipped"] += 1
                elif has_xesp:
                    stats["xesp_skipped"] += 1
                elif BUILDING_EDID.match(bases[name][1]):
                    keep_refs.add(fid)
                else:
                    safe_refs.add(fid)
                    if "faneuil" in cur_cell.lower():
                        faneuil_matches.append((fid, bases[name][0], bases[name][1], cur_cell))
        p += 24 + size


first_rec = 24 + struct.unpack_from("<I", data, 4)[0]
pass_bases_and_xcri(first_rec, len(data))
pass_refs(first_rec, len(data))

assert safe_refs.isdisjoint(all_xcri), "XCRI reference leaked into safe_refs!"

sorted_refs = [f"0x{fid:08X}" for fid in sorted(safe_refs)]
payload = {"refs": sorted_refs, "keep": [f"0x{fid:08X}" for fid in sorted(keep_refs)], "count": len(sorted_refs)}
with open(out_path, "w", encoding="ascii", newline="\n") as fh:
    json.dump(payload, fh, separators=(",", ":"))
    fh.write("\n")

print(
    f"Clutter: {len(bases)} matched bases, {len(all_xcri)} total XCRI refs, "
    f"{len(sorted_refs)} safe refs written to {out_path}"
)
print(
    f"Skipped: xcri={stats['xcri_skipped']}, disabled={stats['disabled_skipped']}, "
    f"deleted={stats['deleted_skipped']}, xesp={stats['xesp_skipped']}"
)
print(f"Faneuil Hall interior safe refs: {len(faneuil_matches)}")
for fid, rtype, edid, cell in sorted(faneuil_matches)[:10]:
    print(f"  0x{fid:08X} {rtype} {edid} ({cell})")
