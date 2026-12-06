"""What a place we have held a while gets back: lit street lamps, cleaned paintings, a flag by a
statue. Writes data/DPLC/restore.json (entries in flags.json's form, each with the stage the
place must reach first) and the cleaned painting materials and textures into the assets folder.

  - street lamps: every street lamp Bethesda placed round a place (outdoors, near it) gets a
    light at its head (StreetLights01NS, the game's own street light, no shadows); the lamps
    nearest the place first, a few per place.
  - paintings: every picture and painting at a place (its interiors and round it) without a
    material swap of its own: precombined ones get a clean copy laid just in front, the others
    are swapped for a clean copy, hung straight when they hang crooked. Their materials are the
    game's with the diffuse texture cleaned: the yellow-green cast of old varnish and grime
    taken out (grey world, partly), the blotches evened (the image divided by its own heavy
    blur), the darkest specks put back to their surroundings, levels stretched. Nothing is
    painted in: what is lost stays lost.
  - statues: a clean U.S. flag beside each statue at a place, on clear ground.

usage: restore.py <Fallout 4 Data folder> <sites.json> <zones.json> <world.bin> <out restore.json> <assets folder>
"""
import io
import json
import math
import os
import re
import struct
import sys
import zlib

from PIL import Image, ImageEnhance, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from clean_flags import (MATERIALS, TEXTURE_ARCHIVES, load_rgba, patch_bgsm_diffuse,  # noqa: E402
                         read_dx10, read_gnrl, write_dds_bc3)
from flags import WorldBin, heading_forward, heading_right, parse_form_id, strip_comments, subs  # noqa: E402

COMMONWEALTH = 0x0000003C
FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000
FLAG_INTERIOR_CELL = 0x0001

STREET_LIGHT = 0x00017A03     # StreetLights01NS (LIGH)
CLEAN_USA_FLAG = 0x000F15C4   # PrewarFlagpoleUSA01
PAINTING_EDID = re.compile(r"^(Picture|Painting)", re.I)
LAMP_EDID = re.compile(r"^(StreetLamp0[123]$|StreetLampBanner|ResidentialStreetLamp01|Prewar_ResidentialStreetLamp01|"
                       r"ColonialLamppost01$|ColonialLamppostTall01$)", re.I)
STATUE_EDID = re.compile(r"Statue", re.I)
HOLE_EDID = re.compile(r"SmFlrPlatHole|ShackMidFloorHole", re.I)  # a floor square with a hole in it
# the jagged edge of a floor whose next squares fell through (BldWoodPSmFlrPlatChunkEdge03): where
# the floor goes on a few squares further at the same height, the gap is bridged with the
# workshop's plank squares (2026-12-06: "why can't the wood be joined as a bridge")
EDGE_EDID = re.compile(r"FlrPlatChunkEdge\d+$", re.I)
BRIDGE_MAX_SQUARES = 3   # a gap of at most this many 256 squares is bridged
# what lies about in a gap and does not stop a bridge (dust, decals, rubble, lights, trims)
GAP_LITTER = re.compile(r"Decal|Debris|Rubble|RubChunk|Trash|Dust|Cobweb|Leaves|Puddle|Fog|Marker|Light|Ceil|Trim|Edge|"
                        r"Paper|Clutter|Vine|Ivy|Root|Plank", re.I)
BRIDGES_PER_PLACE = 30   # plank squares a place at most
# an interior wall kit piece with a hole (BldBrickBgWallBotHole03): the game has a patch made for
# each family (BldBrickBgWallBotHoleSealed01 / ...SealedConc01) that Bethesda sets at the very
# place and turn of the holed piece (379 pairs in Fallout4.esm, every one at 0 offset)
WALL_HOLE_EDID = re.compile(r"^(Bld\w+Wall\w*Hole)\d+$")
# exterior wall panels with damage and no patch of their own: plywood over the open side
WALL_DMG_EDID = re.compile(r"^HitExt\w*Wall\w*Dmg", re.I)
# the families where Bethesda mostly used the concrete patch (counted in Fallout4.esm)
CONC_PATCH = re.compile(r"^Bld(Conc(Bg|Md)|Deco(Bg|Md)|Wlp(Bg(Mid|Top)|Md)|WoodB(Bg|Md)|WoodPBg(Bot|Top)|BrickBgWallMid)", re.I)
# the game's plywood blockers (upright, ~100 x 168): PlywoodDoor01, BldgPlywoodDoorCity01
PLYWOOD = (0x0002F3BF, 0x001AE928)
REACH_UP = 400.0        # outdoors: a crew works no higher than this over the land (two storeys)
WALL_PATCHES_PER_PLACE = 40
BOARDED_PANELS_PER_PLACE = 12
SHEETS_PER_PANEL = 12
# loose debris the crew carries out (only refs NOT in a precombined mesh: those are never touched)
DEBRIS_EDID = re.compile(r"^(DebrisPile|Rubble_Pile|RubblePile|TrashEdge|TrashPile|TrashClump|OfficePaperDebris|PaperDebris|"
                         r"DebrisInteriorWoodPile|DecalDebris)", re.I)
# what super mutants and raiders hung round a place (meat bags, chains, cages, bones): taken
# down like the debris when not precombined (2026-12-06: a lamp "done" at Faneuil Hall still had
# its meat bags and chains on it; the gore wrapped round the post itself, SuperMutantTotem, is
# precombined there and stays)
GORE_EDID = re.compile(r"^(MeatBag|MeatSack|SuperMutant_?Chain|SuperMutantCampCage|SuperMutantMeatHook|MeatHook|GoreBag|"
                       r"BonesSkull|BonesRib|BonesPile|BonesHuman|Skeleton(Pile|Hanging))", re.I)
GORE_PER_PLACE = 40
GORE_REACH_UP = 700.0   # hung from a lamp's arm or a beam: the crew takes it down with a ladder
# broken fittings with an intact twin in the game (TerminalBroken01 -> Terminal01,
# Shack_Single_Plank01_Brkn -> Shack_Single_Plank01)
BROKEN_WORD = re.compile(r"_?Brkn|Broken", re.I)
DEBRIS_PER_PLACE = 60
BROKEN_PER_PLACE = 40
COVERED_PER_PLACE = 60  # precombined broken fittings with their intact twin laid over them
COVER_GROW = 1.012      # the twin a little bigger, so it hides the broken one inside it
RUGS_PER_ROOM = 10      # worn rugs over the floor's debris stains, a room at most
RUG_GROUP = 220.0       # stains this close are one patch
RUG_MIN_STAINS = 3      # a patch of fewer is left
# PlayerHouse_Ruin_Rug02 / 03 / 04: the game's own worn rugs (some 190 x 225), not new ones
WORN_RUGS = (0x000711B5, 0x00027EB8, 0x00027EB9)
STAGE_RUGS = 1.5        # rooms put in order with the paintings
STAGE_DEBRIS = 0.5      # the mess cleared first
STAGE_BROKEN = 1.0
PLANK_FLOOR = 0x000E0B88  # workshop_ShackMidFloor01: the workshop's plank floor square (256, top at 0)

STAGE_LAMPS = 1.0       # lamps lit once a place is settled
STAGE_PAINTINGS = 1.5   # rooms put in order a while later
STAGE_STATUE = 0.5
STAGE_BOARDS = 1.0      # holes in the floors boarded over once the place is settled
BOARD_LIFT = 1.5        # the boards lie this far over the floor square's top
BOARDS_PER_PLACE = 40
LAMPS_PER_PLACE = 10
LAMP_REACH = 3000.0
STATUE_REACH = 2500.0
PAINTING_GAP = 1.0
MAX_REMAPS = 121        # a Papyrus array holds 128; the flags use 7


def clean_painting(img):
    """Old varnish and grime off a painting, nothing painted in: mould and pale stains (grey,
    standing out from what is round them) put back to their surroundings' median, the blotches
    evened against the painting's own heavy blur, the yellow-green cast of old varnish halved,
    the colours a little less dulled. No contrast stretch (it would sharpen the grime too)."""
    rgba = img.convert("RGBA")
    alpha = rgba.getchannel("A")
    rgb = rgba.convert("RGB")
    w, h = rgb.size
    out = rgb
    for size in (7, 11, 19):
        med = out.filter(ImageFilter.MedianFilter(size))
        hsv = out.convert("HSV")
        po, pm, ph = out.load(), med.load(), hsv.load()
        nxt = Image.new("RGB", (w, h))
        pn = nxt.load()
        for y in range(h):
            for x in range(w):
                c, m = po[x, y], pm[x, y]
                dl = (c[0] + c[1] + c[2] - m[0] - m[1] - m[2]) / 3.0
                grey = ph[x, y][1] < 60
                if size >= 19:  # the wide pass takes only pale mould (grey, lighter than round it)
                    pn[x, y] = m if grey and dl > 12 else c
                else:
                    pn[x, y] = m if (grey and abs(dl) > 16) or dl < -40 else c
        out = nxt
    rad = max(8, min(w, h) // 10)
    blur = out.filter(ImageFilter.GaussianBlur(rad))
    pb = blur.load()
    tot = [0.0, 0.0, 0.0]
    cnt = 0
    for y in range(0, h, 4):
        for x in range(0, w, 4):
            c = pb[x, y]
            cnt += 1
            for k in range(3):
                tot[k] += c[k]
    mean = [t / max(1, cnt) for t in tot]
    grey = sum(mean) / 3.0
    gain = [1.0 + 0.5 * (grey / max(1.0, m) - 1.0) for m in mean]
    po = out.load()
    for y in range(h):
        for x in range(w):
            c, b = po[x, y], pb[x, y]
            lb = max(8.0, sum(b) / 3.0)
            flat = min(1.3, max(0.8, (0.5 * grey + 0.5 * lb) / lb))
            po[x, y] = tuple(max(0, min(255, int(c[k] * gain[k] * flat))) for k in range(3))
    out = ImageEnhance.Color(out).enhance(1.12)
    res = out.convert("RGBA")
    res.putalpha(alpha)
    return res


def nif_materials(blob):
    """The material paths (.bgsm) named in a NIF's strings."""
    out = []
    for m in re.finditer(rb"[ -~]{4,200}?\.bgsm", blob, re.I):
        s = m.group(0).decode("ascii")
        # the string table writes a 4-byte length before each; take from the last char that is
        # not a path character
        s = re.split(r"[^\w\\/ .\-]", s)[-1]
        if s.lower().endswith(".bgsm") and s not in out:
            out.append(s)
    return out


def material_key(path):
    p = path.replace("/", "\\")
    if p.lower().startswith("materials\\"):
        p = p[len("materials\\"):]
    return p


def main():
    if len(sys.argv) != 7:
        sys.stderr.write(__doc__)
        sys.exit(2)
    data_dir, sites_path, zones_path, world_path, out_path, assets = sys.argv[1:7]
    data = open(os.path.join(data_dir, "Fallout4.esm"), "rb").read()
    sites = json.loads(strip_comments(open(sites_path, encoding="utf-8").read()))["sites"]
    zones = json.loads(strip_comments(open(zones_path, encoding="utf-8").read()))["zones"]
    world = WorldBin(world_path)

    def body(p, size, flags):
        b = data[p + 24 : p + 24 + size]
        return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b

    bases = {}  # fid -> (kind, edid, obnd, modl)
    lctn_parent, xcri = {}, set()
    light_ok = False
    by_edid = {}       # edid (lower) -> fid of every STAT / MSTT / FURN, for intact twins
    broken_bases = {}  # fid -> (edid, obnd)
    shapes = {}        # fid -> (edid, obnd) of every STAT / MSTT / FURN / CONT: what stands round a hole

    def pass1(start, end):
        nonlocal light_ok
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                pass1(p + 24, p + size)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ in (b"FURN", b"CONT"):
                fed, fob = "", None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        fed = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        fob = struct.unpack_from("<6h", sv)
                if typ == b"FURN" and fed:
                    by_edid[fed.lower()] = fid
                if fob is not None:
                    shapes[fid] = (fed, fob)
                if typ == b"CONT" and fob is not None and GORE_EDID.search(fed):
                    bases[fid] = ("gore", fed, fob, "")
            if typ == b"MISC":
                med, mob = "", None
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        med = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        mob = struct.unpack_from("<6h", sv)
                if mob is not None and GORE_EDID.search(med):
                    bases[fid] = ("gore", med, mob, "")
            if typ in (b"STAT", b"MSTT"):
                edid, obnd, modl = "", None, ""
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        obnd = struct.unpack_from("<6h", sv)
                    elif st == b"MODL":
                        modl = sv.rstrip(b"\0").decode("latin1")
                if edid:
                    by_edid[edid.lower()] = fid
                if obnd is not None:
                    shapes[fid] = (edid, obnd)
                if obnd is not None and BROKEN_WORD.search(edid) and typ == b"STAT":
                    broken_bases[fid] = (edid, obnd, modl)
                if obnd is not None:
                    if DEBRIS_EDID.search(edid) and typ == b"STAT":
                        bases[fid] = ("debris", edid, obnd, modl)
                    elif GORE_EDID.search(edid):
                        bases[fid] = ("gore", edid, obnd, modl)
                    elif PAINTING_EDID.search(edid) and "dest" not in edid.lower():
                        bases[fid] = ("painting", edid, obnd, modl)
                    elif HOLE_EDID.search(edid) and abs((obnd[3] - obnd[0]) - 256) <= 8 and abs((obnd[4] - obnd[1]) - 256) <= 8:
                        bases[fid] = ("hole", edid, obnd, modl)
                    elif EDGE_EDID.search(edid) and typ == b"STAT":
                        bases[fid] = ("edge", edid, obnd, modl)
                    elif WALL_HOLE_EDID.match(edid) and typ == b"STAT":
                        bases[fid] = ("wallhole", edid, obnd, modl)
                    elif WALL_DMG_EDID.search(edid) and typ == b"STAT":
                        bases[fid] = ("walldmg", edid, obnd, modl)
                    elif LAMP_EDID.search(edid):
                        bases[fid] = ("lamp", edid, obnd, modl)
                    elif (STATUE_EDID.search(edid) and not re.search(r"bits|metro_|broken|plinth", edid, re.I)
                          and obnd[5] - obnd[2] >= 120):
                        bases[fid] = ("statue", edid, obnd, modl)
            elif typ == b"LIGH" and fid == STREET_LIGHT:
                light_ok = True
            elif typ == b"LCTN":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"PNAM" and len(sv) >= 4:
                        lctn_parent[fid] = struct.unpack_from("<I", sv)[0]
                        break
            elif typ == b"CELL":
                for st, sv in subs(body(p, size, flags)):
                    if st == b"XCRI" and len(sv) >= 8:
                        nm, nr = struct.unpack_from("<II", sv)
                        off = 8 + nm * 4
                        if off + nr * 4 <= len(sv):
                            xcri.update(struct.unpack_from(f"<{nr}I", sv, off))
            p += 24 + size

    first = 24 + struct.unpack_from("<I", data, 4)[0]
    pass1(first, len(data))
    assert light_ok, "StreetLights01NS (LIGH 0x17A03) not in Fallout4.esm"
    # a broken fitting's intact twin: its name without "Broken", or that with 01 at the end
    twins = {}
    for fid, (edid, obnd, modl) in broken_bases.items():
        plain = BROKEN_WORD.sub("", edid)
        for cand in (plain, re.sub(r"\d+$", "01", plain), plain.rstrip("_")):
            t = by_edid.get(cand.lower())
            if t and t != fid:
                twins[fid] = t
                bases[fid] = ("broken", edid, obnd, modl)
                break

    site_by_loc = {}
    for s in sites:
        loc = parse_form_id(s.get("location"))
        if loc is not None:
            site_by_loc.setdefault(loc, s["id"])

    def site_of_loc(loc):
        for _ in range(6):
            if loc is None:
                return None
            if loc in site_by_loc:
                return site_by_loc[loc]
            loc = lctn_parent.get(loc)
        return None

    def nearest(items, key, x, y, reach):
        best, bd = None, reach
        for it in items:
            px, py = key(it)
            d = math.hypot(px - x, py - y)
            if d < bd:
                best, bd = it, d
        return best, bd

    refs = []
    cell = {"fid": 0, "edid": "", "interior": False, "loc": None}

    def pass2(start, end, wrld):
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", data, p + 8)
                pass2(p + 24, p + size, label if gtype == 1 else wrld)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL":
                cell.update(fid=fid, edid="", interior=False, loc=None)
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        cell["edid"] = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"DATA" and len(sv) >= 1:
                        cell["interior"] = bool(sv[0] & FLAG_INTERIOR_CELL)
                    elif st == b"XLCN" and len(sv) >= 4:
                        cell["loc"] = struct.unpack_from("<I", sv)[0]
            elif typ == b"REFR" and not flags & (FLAG_DELETED | FLAG_DISABLED):
                base, pos, scale, xmsp = None, None, 1.0, False
                for st, sv in subs(body(p, size, flags)):
                    if st == b"NAME" and len(sv) >= 4:
                        base = struct.unpack_from("<I", sv)[0]
                    elif st == b"DATA" and len(sv) >= 24:
                        pos = struct.unpack_from("<6f", sv)
                    elif st == b"XSCL" and len(sv) >= 4:
                        scale = struct.unpack_from("<f", sv)[0]
                    elif st == b"XMSP":
                        xmsp = True
                if base in bases and pos is not None:
                    interior = cell["interior"] and wrld is None
                    if interior or wrld == COMMONWEALTH:
                        refs.append({"fid": fid, "base": base, "pos": pos, "scale": scale if scale > 0.05 else 1.0,
                                     "xmsp": xmsp, "xcri": fid in xcri, "interior": interior,
                                     "cell": cell["fid"], "cellEdid": cell["edid"], "loc": cell["loc"]})
            p += 24 + size

    pass2(first, len(data), None)

    # what stands round each floor square with a hole, in the cells that have one (a third pass:
    # every placed thing there, its base's bounds)
    hole_cells = {r["cell"] for r in refs if bases[r["base"]][0] in ("hole", "edge")}
    around = {}  # cell -> [(edid, obnd, pos, scale)]
    cur_cell = {"fid": 0}

    def pass3(start, end):
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                pass3(p + 24, p + size)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL":
                cur_cell["fid"] = fid
            elif typ == b"REFR" and cur_cell["fid"] in hole_cells and not flags & (FLAG_DELETED | FLAG_DISABLED):
                base, pos, scale = None, None, 1.0
                for st, sv in subs(body(p, size, flags)):
                    if st == b"NAME" and len(sv) >= 4:
                        base = struct.unpack_from("<I", sv)[0]
                    elif st == b"DATA" and len(sv) >= 24:
                        pos = struct.unpack_from("<6f", sv)
                    elif st == b"XSCL" and len(sv) >= 4:
                        scale = struct.unpack_from("<f", sv)[0]
                if base in shapes and pos is not None:
                    ed, ob = shapes[base]
                    around.setdefault(cur_cell["fid"], []).append((ed, ob, pos, scale if scale > 0.05 else 1.0))
            p += 24 + size

    pass3(first, len(data))
    KIT_PIECE = re.compile(r"(^Bld|Wall|Ceil|Rail|Trim|Flr|Floor|Debris|Decal|Trash|Clutter|Dust|Slime|RoomMarker|Light|Marker|"
                           r"Fog|Cobweb|Leaves|Puddle)", re.I)
    FLOOR_PIECE = re.compile(r"(Flr|Floor)", re.I)

    def real_hole(r, px, py, top):
        """A floor square with a hole is a hole to board over only when no other floor lies just
        under it (Bethesda layers a whole square below some of them: no hole is seen) and nothing
        stands on it (desks, chairs, boxes: a room's floor, not a breach)."""
        for ed, ob, pos, sc in around.get(r["cell"], []):
            if pos is r["pos"] or (pos[0] == r["pos"][0] and pos[1] == r["pos"][1] and pos[2] == r["pos"][2]):
                continue
            dx, dy = pos[0] - px, pos[1] - py
            if abs(dx) > 120 or abs(dy) > 120:
                continue
            otop = pos[2] + ob[5] * sc
            span = min(ob[3] - ob[0], ob[4] - ob[1]) * sc
            if FLOOR_PIECE.search(ed) and not HOLE_EDID.search(ed) and span >= 200 and top - 48 <= otop <= top + 4:
                return False, "a floor under it"
            if not KIT_PIECE.search(ed) and top - 6 <= pos[2] <= top + 90:
                return False, "things on it"
        return True, ""

    def place_of(r, reach):
        x, y = r["pos"][0], r["pos"][1]
        if r["interior"]:
            sid = site_of_loc(r["loc"])
            return sid or "", ""
        sid = site_of_loc(r["loc"])
        if not sid:
            s, _ = nearest(sites, lambda s: s["pos"], x, y, reach)
            sid = s["id"] if s else ""
        z, _ = nearest(zones, lambda z: z["center"], x, y, reach)
        return sid, (z["id"] if z else "")

    def entry(r, ex, ey, ez, rx, ry, rz, clean, site_id, zone_id, swap, cover, dress, stage, kind):
        return {
            "ref": f"0x{r['fid']:08X}" if swap else "0x00000000",
            "origBase": f"0x{r['base']:08X}",
            "cleanForm": f"0x{clean:08X}",
            "x": round(ex, 2), "y": round(ey, 2), "z": round(ez, 2),
            "rx": round(rx, 1), "ry": round(ry, 1), "rz": round(rz, 1),
            "scale": round(r["scale"], 3),
            "siteId": site_id, "zoneId": zone_id,
            "cellEdid": r["cellEdid"],
            "cellForm": f"0x{r['cell']:08X}" if r["interior"] else "0x00000000",
            "interior": r["interior"],
            "swap": swap, "cover": cover,
            "coverOf": f"0x{r['fid']:08X}" if cover else "0x00000000",
            "dress": dress, "minStage": stage, "kind": kind,
            # the game's piece this entry sets right (hidden, swapped, covered or boarded over): the
            # 3D view marks no damage there as beyond repair
            "fixes": f"0x{r['fid']:08X}",
        }

    def deg(rad):
        d = math.degrees(rad) % 360.0
        return 0.0 if d > 359.95 or d < 0.05 else d

    def reachable(r, z=None):
        """A crew on the ground can get at it: indoors always (the floors have stairs); outdoors no
        higher than REACH_UP over the land below it (2026-12-06: patches and plywood were set on a
        ruined tower's upper floors)."""
        if r["interior"]:
            return True
        land = world.land_at(r["pos"][0], r["pos"][1])
        return land is None or (r["pos"][2] if z is None else z) - land <= REACH_UP

    entries = []
    stats = {"boards": 0, "lamps": 0, "paintings_cover": 0, "paintings_swap": 0, "straightened": 0, "paintings_own_swap": 0,
             "statues": 0, "statue_no_room": 0}

    # ---- street lamps: a light at each head, the place's nearest few
    lamps_by_place = {}
    for r in refs:
        if bases[r["base"]][0] != "lamp" or r["interior"]:
            continue
        sid, zid = place_of(r, LAMP_REACH)
        if not sid:
            continue
        s = next(s for s in sites if s["id"] == sid)
        d = math.hypot(s["pos"][0] - r["pos"][0], s["pos"][1] - r["pos"][1])
        lamps_by_place.setdefault(sid, []).append((d, r, zid))
    for sid, lst in lamps_by_place.items():
        for d, r, zid in sorted(lst, key=lambda t: t[0])[:LAMPS_PER_PLACE]:
            x0, y0, z0, x1, y1, z1 = bases[r["base"]][2]
            sc = r["scale"]
            # the head: out along the arm when the lamp has one, at the top
            ly = 0.0
            if y0 < -80:
                ly = y0 * 0.92
            elif y1 > 80:
                ly = y1 * 0.92
            lz = z1 - (40.0 if abs(ly) > 0 else 20.0)
            hd = math.degrees(r["pos"][5])
            fx, fy = heading_forward(hd)
            hx, hy = r["pos"][0] + fx * ly * sc, r["pos"][1] + fy * ly * sc
            entries.append(entry(r, hx, hy, r["pos"][2] + lz * sc, 0.0, 0.0, 0.0, STREET_LIGHT, sid, zid,
                                 False, False, False, STAGE_LAMPS, "lamp"))
            stats["lamps"] += 1

    # ---- statues: a clean flag beside each, on clear ground
    statue_count = {}
    for r in refs:
        if bases[r["base"]][0] != "statue" or r["interior"]:
            continue
        sid, zid = place_of(r, STATUE_REACH)
        if not sid or statue_count.get(sid, 0) >= 2:
            continue
        x0, y0, z0, x1, y1, z1 = (v * r["scale"] for v in bases[r["base"]][2])
        hd = math.degrees(r["pos"][5])
        rx_, ry_ = heading_right(hd)
        fx, fy = heading_forward(hd)
        placed = False
        for side, front in ((1, 1), (-1, 1), (1, -1), (-1, -1), (1, 0), (-1, 0)):
            ox = (x1 + 55.0) if side > 0 else (x0 - 55.0)
            oy = (y1 * 0.4) * front if front >= 0 else y0 * 0.4
            px = r["pos"][0] + rx_ * ox + fx * oy
            py = r["pos"][1] + ry_ * ox + fy * oy
            gz = world.ground_at(px, py, r["pos"][2] + 60.0)
            if gz is None or abs(gz - r["pos"][2]) > 90.0:
                continue
            if world.overlaps_obstacle(px, py, gz + 10.0, gz + 210.0, 26.0, margin=10.0):
                continue
            entries.append(entry(r, px, py, gz, 0.0, 0.0, deg(r["pos"][5]), CLEAN_USA_FLAG, sid, zid,
                                 False, False, False, STAGE_STATUE, "statue"))
            statue_count[sid] = statue_count.get(sid, 0) + 1
            stats["statues"] += 1
            placed = True
            break
        if not placed:
            stats["statue_no_room"] += 1

    # ---- holes in the floors: the workshop's plank square laid over each (top at the floor's
    # top plus a little), so the hole is boarded over the way a player would. The board is the
    # size of the hole (2026-12-06: "your wood is always the same piece: a small hole, small
    # wood"): the opening is measured from the square's own mesh, the plank square scaled to it
    # with a hand's breadth over each side, and laid over the opening's middle.
    hole_shape = {}  # model -> (cx, cy, w, d) of the opening in the square's own space, or None
    meshes = {"fh": None}

    def opening_of(model):
        if model in hole_shape:
            return hole_shape[model]
        hole_shape[model] = None
        try:
            if meshes["fh"] is None:
                from nif_footprint import load_ba2_index, read_ba2_blob, parse_nif_geometry
                meshes["fh"], meshes["index"] = load_ba2_index(os.path.join(data_dir, "Fallout4 - Meshes.ba2"))
                meshes["read"], meshes["parse"] = read_ba2_blob, parse_nif_geometry
            key = ("meshes\\" + model).lower().replace("/", "\\")
            if key not in meshes["index"]:
                return None
            verts, tris = meshes["parse"](meshes["read"](meshes["fh"], meshes["index"][key][1]))
        except Exception:
            return None
        if not verts or not tris:
            return None
        top = max(v[2] for v in verts)
        flat = []
        for t in tris:
            a, b, c = verts[t[0]], verts[t[1]], verts[t[2]]
            if min(a[2], b[2], c[2]) >= top - 10:
                flat.append((a, b, c))
        if not flat:
            return None
        xs = [v[0] for v in verts]
        ys = [v[1] for v in verts]
        x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
        step = 8.0

        def inside(px, py, a, b, c):
            d1 = (px - b[0]) * (a[1] - b[1]) - (a[0] - b[0]) * (py - b[1])
            d2 = (px - c[0]) * (b[1] - c[1]) - (b[0] - c[0]) * (py - c[1])
            d3 = (px - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (py - a[1])
            return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))

        open_cells = []
        y = y0 + step * 1.5
        while y < y1 - step:
            x = x0 + step * 1.5
            while x < x1 - step:
                if not any(inside(x, y, *f) for f in flat):
                    open_cells.append((x, y))
                x += step
            y += step
        if len(open_cells) < 4:
            return None
        ox0, ox1 = min(p[0] for p in open_cells), max(p[0] for p in open_cells)
        oy0, oy1 = min(p[1] for p in open_cells), max(p[1] for p in open_cells)
        hole_shape[model] = ((ox0 + ox1) * 0.5, (oy0 + oy1) * 0.5, ox1 - ox0 + step, oy1 - oy0 + step)
        return hole_shape[model]

    boards = {}
    for r in refs:
        if bases[r["base"]][0] != "hole":
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or boards.get(sid, 0) >= BOARDS_PER_PLACE:
            continue
        top = bases[r["base"]][2][5] * r["scale"]
        x0, y0, _, x1, y1, _ = bases[r["base"]][2]
        hd = math.degrees(r["pos"][5])
        rx_, ry_ = heading_right(hd)
        fx, fy = heading_forward(hd)
        cx, cy = (x0 + x1) * 0.5 * r["scale"], (y0 + y1) * 0.5 * r["scale"]
        px = r["pos"][0] + rx_ * cx + fx * cy
        py = r["pos"][1] + ry_ * cx + fy * cy
        ok, why = real_hole(r, px, py, r["pos"][2] + top)  # judged at the square's middle (turns kept)
        square_at = (round(px, 2), round(py, 2))
        board_scale = 1.0
        shape = opening_of(bases[r["base"]][3]) if ok else None
        if shape:
            ox, oy = shape[0] * r["scale"], shape[1] * r["scale"]
            px = r["pos"][0] + rx_ * ox + fx * oy
            py = r["pos"][1] + ry_ * ox + fy * oy
            span = max(shape[2], shape[3]) * r["scale"]
            board_scale = round(min(1.0, max(0.375, (span + 48.0) / 256.0)), 3)
            stats["holes_measured"] = stats.get("holes_measured", 0) + 1
        if not ok:
            stats["holes_not_open"] = stats.get("holes_not_open", 0) + 1
            stats["holes_" + ("covered" if why.startswith("a floor") else "furnished")] = \
                stats.get("holes_" + ("covered" if why.startswith("a floor") else "furnished"), 0) + 1
            continue
        e = entry(r, px, py, r["pos"][2] + top + BOARD_LIFT, deg(r["pos"][3]), deg(r["pos"][4]), deg(r["pos"][5]),
                  PLANK_FLOOR, sid, zid, False, False, False, STAGE_BOARDS, "boards")
        e["scale"] = board_scale
        e["_at"] = square_at
        entries.append(e)
        boards[sid] = boards.get(sid, 0) + 1
        stats["boards"] += 1

    # ---- gaps in the floors bridged: from a floor's broken edge, over the squares that fell
    # through, to where the floor goes on at the same height; nothing standing in the gap
    def covers(ed, ob, pos, s, px, py, margin):
        h = math.degrees(pos[5])
        qx, qy = heading_right(h)
        fx, fy = heading_forward(h)
        dx, dy = px - pos[0], py - pos[1]
        lx, ly = dx * qx + dy * qy, dx * fx + dy * fy
        return ob[0] * s - margin <= lx <= ob[3] * s + margin and ob[1] * s - margin <= ly <= ob[4] * s + margin

    bridges = {}
    bridged = set()
    for r in refs:
        if bases[r["base"]][0] != "edge" or not r["interior"]:
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or bridges.get(sid, 0) >= BRIDGES_PER_PLACE:
            continue
        top = r["pos"][2] + bases[r["base"]][2][5] * r["scale"]
        here = around.get(r["cell"], [])

        def floor_at(px, py):
            for ed, ob, pos, s in here:
                if not FLOOR_PIECE.search(ed) or EDGE_EDID.search(ed) or "trim" in ed.lower():
                    continue
                if min(ob[3] - ob[0], ob[4] - ob[1]) * s < 192 or abs(pos[2] + ob[5] * s - top) > 10:
                    continue
                if covers(ed, ob, pos, s, px, py, 4.0):
                    return True
            return False

        def blocked(px, py):
            for ed, ob, pos, s in here:
                if FLOOR_PIECE.search(ed) or GAP_LITTER.search(ed):
                    continue
                if pos[2] + ob[5] * s < top - 20 or pos[2] + ob[2] * s > top + 120:
                    continue
                if covers(ed, ob, pos, s, px, py, 0.0):
                    return True
            return False

        # the edge piece stands on the line where the floor ends (the floor on its -x side, the
        # gap from its +x side on): the gap's squares are centred 128, 384, ... out from it
        rx_, ry_ = heading_right(math.degrees(r["pos"][5]))
        if not floor_at(r["pos"][0] - rx_ * 128.0, r["pos"][1] - ry_ * 128.0):
            if floor_at(r["pos"][0] + rx_ * 128.0, r["pos"][1] + ry_ * 128.0):
                rx_, ry_ = -rx_, -ry_  # set the other way round: the floor on its +x side
            else:
                stats["bridge_no_near_side"] = stats.get("bridge_no_near_side", 0) + 1
                continue
        steps = [(r["pos"][0] + rx_ * (256.0 * k - 128.0), r["pos"][1] + ry_ * (256.0 * k - 128.0))
                 for k in range(1, BRIDGE_MAX_SQUARES + 2)]
        if floor_at(*steps[0]):
            continue  # the next square is there: an edge's trim, no gap
        far = next((k for k in range(1, len(steps)) if floor_at(*steps[k])), None)
        if far is None:
            stats["bridge_no_far_side"] = stats.get("bridge_no_far_side", 0) + 1
            continue
        gap = steps[:far]
        if any(blocked(px, py) for px, py in gap):
            stats["bridge_blocked"] = stats.get("bridge_blocked", 0) + 1
            continue
        for px, py in gap:
            key = (r["cell"], round(px / 64.0), round(py / 64.0), round(top / 16.0))
            if key in bridged:
                continue
            bridged.add(key)
            e = entry(r, px, py, top + BOARD_LIFT, 0.0, 0.0, deg(r["pos"][5]), PLANK_FLOOR, sid, zid,
                      False, False, False, STAGE_BOARDS, "boards")
            e["scale"] = 1.0
            e["_late"] = True  # after the boards already counted (their turns kept)
            entries.append(e)
            bridges[sid] = bridges.get(sid, 0) + 1
            stats["bridge_planks"] = stats.get("bridge_planks", 0) + 1

    # ---- debris carried out: the game's own pile hidden while the place is ours (a swap with
    # nothing put in its place); never a precombined one
    debris = {}
    for r in refs:
        if bases[r["base"]][0] != "debris" or r["xcri"] or not reachable(r):
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or debris.get(sid, 0) >= DEBRIS_PER_PLACE:
            continue
        entries.append(entry(r, r["pos"][0], r["pos"][1], r["pos"][2], deg(r["pos"][3]), deg(r["pos"][4]), deg(r["pos"][5]),
                             0, sid, zid, True, False, False, STAGE_DEBRIS, "debris"))
        debris[sid] = debris.get(sid, 0) + 1
        stats["debris"] = stats.get("debris", 0) + 1

    # ---- what mutants and raiders hung round the place taken down (as the debris: the game's own
    # ref hidden while the place is ours, nothing in its place); never a precombined one
    gore = {}
    for r in refs:
        if bases[r["base"]][0] != "gore" or r["xcri"]:
            continue
        if not r["interior"]:
            land = world.land_at(r["pos"][0], r["pos"][1])
            if land is not None and r["pos"][2] - land > GORE_REACH_UP:
                continue
        sid, zid = place_of(r, 2500.0)
        if not sid or gore.get(sid, 0) >= GORE_PER_PLACE:
            continue
        e = entry(r, r["pos"][0], r["pos"][1], r["pos"][2], deg(r["pos"][3]), deg(r["pos"][4]), deg(r["pos"][5]),
                  0, sid, zid, True, False, False, STAGE_DEBRIS, "debris")
        e["_late"] = True
        entries.append(e)
        gore[sid] = gore.get(sid, 0) + 1
        stats["gore"] = stats.get("gore", 0) + 1

    # ---- broken fittings set right: swapped for the game's intact twin where it stands
    broken = {}
    for r in refs:
        if bases[r["base"]][0] != "broken" or r["xcri"] or r["base"] not in twins or not reachable(r):
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or broken.get(sid, 0) >= BROKEN_PER_PLACE:
            continue
        entries.append(entry(r, r["pos"][0], r["pos"][1], r["pos"][2], deg(r["pos"][3]), deg(r["pos"][4]), deg(r["pos"][5]),
                             twins[r["base"]], sid, zid, True, False, False, STAGE_BROKEN, "furniture"))
        broken[sid] = broken.get(sid, 0) + 1
        stats["fittings"] = stats.get("fittings", 0) + 1

    # ---- precombined broken fittings: never touched; the game's intact twin laid over each where
    # it stands, a little bigger so the broken one is hidden inside it (as the precombined
    # paintings get a clean copy in front)
    covered = {}
    for r in refs:
        if bases[r["base"]][0] != "broken" or not r["xcri"] or r["base"] not in twins or not reachable(r):
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or covered.get(sid, 0) >= COVERED_PER_PLACE:
            continue
        e = entry(r, r["pos"][0], r["pos"][1], r["pos"][2], deg(r["pos"][3]), deg(r["pos"][4]), deg(r["pos"][5]),
                  twins[r["base"]], sid, zid, False, True, False, STAGE_BROKEN, "furniture")
        e["scale"] = round(r["scale"] * COVER_GROW, 3)
        entries.append(e)
        covered[sid] = covered.get(sid, 0) + 1
        stats["fittings_covered"] = stats.get("fittings_covered", 0) + 1

    # ---- holes in walls: the game's own patch for the wall's family set at the holed piece's place
    # and turn (as Bethesda does), whether the piece is precombined or not (nothing is touched)
    patched = {}
    for r in refs:
        if bases[r["base"]][0] != "wallhole" or not reachable(r):
            continue
        fam = WALL_HOLE_EDID.match(bases[r["base"]][1]).group(1)
        names = [fam + "SealedConc01", fam + "Sealed01"] if CONC_PATCH.match(fam) else [fam + "Sealed01", fam + "SealedConc01"]
        patch = next((by_edid[n.lower()] for n in names if n.lower() in by_edid), None)
        if patch is None:
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or patched.get(sid, 0) >= WALL_PATCHES_PER_PLACE:
            continue
        entries.append(entry(r, r["pos"][0], r["pos"][1], r["pos"][2], deg(r["pos"][3]), deg(r["pos"][4]), deg(r["pos"][5]),
                             patch, sid, zid, False, r["xcri"], False, STAGE_BOARDS, "boards"))
        patched[sid] = patched.get(sid, 0) + 1
        stats["walls_patched"] = stats.get("walls_patched", 0) + 1

    # ---- damaged outside wall panels with no patch of their own: the game's plywood blockers
    # nailed over the face that looks onto open ground (the other face is inside the building,
    # world.bin's obstacles there), in a grid over the panel, a few panels a place
    boarded = {}
    sheet_box = {f: shapes[f][1] for f in PLYWOOD if f in shapes}
    for r in refs:
        if bases[r["base"]][0] != "walldmg" or r["interior"] or not sheet_box:
            continue
        if min(abs(deg(r["pos"][3])), 360 - abs(deg(r["pos"][3]))) > 3 or min(abs(deg(r["pos"][4])), 360 - abs(deg(r["pos"][4]))) > 3:
            continue  # leaning: nothing laid flat on it
        x0, y0, z0, x1, y1, z1 = (v * r["scale"] for v in bases[r["base"]][2])
        wx, wy, h = x1 - x0, y1 - y0, z1 - z0
        thin_y = wy <= wx
        thick, wide = (wy, wx) if thin_y else (wx, wy)
        if thick > 64 or wide < 96 or h < 120 or not reachable(r, r["pos"][2] + z0):
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid or boarded.get(sid, 0) >= BOARDED_PANELS_PER_PLACE:
            continue
        hd = math.degrees(r["pos"][5])
        rx_, ry_ = heading_right(hd)
        fx, fy = heading_forward(hd)
        cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
        mx, my = r["pos"][0] + rx_ * cx + fx * cy, r["pos"][1] + ry_ * cx + fy * cy
        mz = r["pos"][2] + (z0 + z1) * 0.5
        nx, ny = (fx, fy) if thin_y else (rx_, ry_)  # the panel's face normal
        site = next(s for s in sites if s["id"] == sid)
        sides = []
        for sgn in (1.0, -1.0):
            px, py = mx + nx * sgn * (thick * 0.5 + 90.0), my + ny * sgn * (thick * 0.5 + 90.0)
            if not world.overlaps_obstacle(px, py, mz - 40.0, mz + 40.0, 20.0, margin=5.0):
                toward = math.hypot(site["pos"][0] - px, site["pos"][1] - py)
                sides.append((toward, sgn))
        if not sides:
            stats["panels_shut_in"] = stats.get("panels_shut_in", 0) + 1
            continue
        sgn = min(sides)[1]  # open on both: the face towards the place
        form = PLYWOOD[boarded.get(sid, 0) % len(PLYWOOD)] if PLYWOOD[boarded.get(sid, 0) % len(PLYWOOD)] in sheet_box else next(iter(sheet_box))
        b = sheet_box[form]
        sw, sh, sth = b[3] - b[0], b[5] - b[2], b[4] - b[1]
        cols = max(1, round(wide / sw))
        rows = max(1, round(h / sh))
        while cols * rows > SHEETS_PER_PANEL:
            if cols >= rows:
                cols -= 1
            else:
                rows -= 1
        sc = max(0.7, min(1.4, min(wide / (cols * sw), h / (rows * sh))))
        # the sheets' yaw: their thin axis (local y) along the face normal, facing out
        yaw = math.degrees(math.atan2(nx * sgn, ny * sgn)) % 360.0
        ux, uy = heading_right(yaw)  # along the face
        off = thick * 0.5 + sth * 0.5 * sc + 1.0
        scx, scy, scz = (b[0] + b[3]) * 0.5 * sc, (b[1] + b[4]) * 0.5 * sc, b[2] * sc
        for i in range(cols):
            for j in range(rows):
                along = (i - (cols - 1) * 0.5) * sw * sc
                up = (j - (rows - 1) * 0.5) * sh * sc
                tx = mx + nx * sgn * off + ux * along
                ty = my + ny * sgn * off + uy * along
                tz = mz + up - sh * sc * 0.5
                # the sheet's own middle (its bounds) onto the spot
                fx2, fy2 = heading_forward(yaw)
                ex = tx - (ux * scx + fx2 * scy)
                ey = ty - (uy * scx + fy2 * scy)
                e = entry(r, ex, ey, tz - scz, 0.0, 0.0, yaw, form, sid, zid, False, False, False, STAGE_BOARDS, "boards")
                e["scale"] = round(sc, 3)
                entries.append(e)
                stats["plywood_sheets"] = stats.get("plywood_sheets", 0) + 1
        boarded[sid] = boarded.get(sid, 0) + 1
        stats["panels_boarded"] = stats.get("panels_boarded", 0) + 1

    # ---- precombined debris stains on a room's floor: a worn rug over each patch of them (stains
    # this close together, at least a few), a few rugs a room; piles and rubble get none (nothing
    # lies flat over a heap)
    stains = {}
    for r in refs:
        if (bases[r["base"]][0] != "debris" or not r["xcri"] or not r["interior"]
                or not bases[r["base"]][1].lower().startswith("decaldebris")):
            continue
        stains.setdefault(r["cell"], []).append(r)
    for cell, lst in stains.items():
        patches = []
        for r in lst:
            for pt in patches:
                if math.hypot(pt["x"] - r["pos"][0], pt["y"] - r["pos"][1]) <= RUG_GROUP and abs(pt["z"] - r["pos"][2]) < 40.0:
                    pt["refs"].append(r)
                    n = len(pt["refs"])
                    pt["x"] += (r["pos"][0] - pt["x"]) / n
                    pt["y"] += (r["pos"][1] - pt["y"]) / n
                    pt["z"] = min(pt["z"], r["pos"][2])
                    break
            else:
                patches.append({"x": r["pos"][0], "y": r["pos"][1], "z": r["pos"][2], "refs": [r]})
        patches = [pt for pt in patches if len(pt["refs"]) >= RUG_MIN_STAINS]
        patches.sort(key=lambda pt: -len(pt["refs"]))
        for i, pt in enumerate(patches[:RUGS_PER_ROOM]):
            r = pt["refs"][0]
            sid, zid = place_of(r, 2500.0)
            if not sid:
                continue
            # square to the room (the first stain's turn to the nearest quarter)
            rz = (round(deg(r["pos"][5]) / 90.0) * 90.0) % 360.0
            e = entry(r, pt["x"], pt["y"], pt["z"] + 0.5, 0.0, 0.0, rz, WORN_RUGS[i % len(WORN_RUGS)], sid, zid,
                      False, False, False, STAGE_RUGS, "debris")
            e["scale"] = 1.0
            entries.append(e)
            stats["rugs"] = stats.get("rugs", 0) + 1

    # ---- paintings: clean copies (no material swap of their own)
    painting_bases_used = {}
    for r in refs:
        if bases[r["base"]][0] != "painting":
            continue
        sid, zid = place_of(r, 2500.0)
        if not sid:
            continue
        if r["xmsp"]:
            stats["paintings_own_swap"] += 1
            continue
        rx, ry, rz = (deg(a) for a in r["pos"][3:6])
        hd = math.degrees(r["pos"][5])
        if r["xcri"]:
            fx, fy = heading_forward(hd)
            g = PAINTING_GAP * r["scale"]
            entries.append(entry(r, r["pos"][0] - fx * g, r["pos"][1] - fy * g, r["pos"][2], rx, ry, rz,
                                 r["base"], sid, zid, False, True, True, STAGE_PAINTINGS, "painting"))
            stats["paintings_cover"] += 1
        else:
            def small(a):
                return min(a, 360.0 - a)
            if small(rx) < 20.0 and 0.5 < small(ry) < 30.0:  # hanging crooked: hung straight
                ry = 0.0
                stats["straightened"] += 1
            entries.append(entry(r, r["pos"][0], r["pos"][1], r["pos"][2], rx, ry, rz,
                                 r["base"], sid, zid, True, False, True, STAGE_PAINTINGS, "painting"))
            stats["paintings_swap"] += 1
        painting_bases_used[r["base"]] = painting_bases_used.get(r["base"], 0) + 1

    # ---- the paintings' materials, cleaned
    meshes = read_gnrl(os.path.join(data_dir, "Fallout4 - Meshes.ba2"),
                       {("meshes\\" + bases[b][3]).lower() for b in painting_bases_used})
    mat_count = {}
    for b, n in painting_bases_used.items():
        blob = meshes.get(("meshes\\" + bases[b][3]).lower())
        if blob is None:
            continue
        for m in nif_materials(blob):
            k = material_key(m)
            # the picture itself only (its canvas, mural, portrait), not the frame or furniture
            if re.search(r"painting|canvas|mural|portrait", k, re.I) and not re.search(r"frame", k, re.I):
                mat_count[k] = mat_count.get(k, 0) + n
    chosen = [k for k, _ in sorted(mat_count.items(), key=lambda kv: (-kv[1], kv[0]))][:MAX_REMAPS]
    mats = read_gnrl(os.path.join(data_dir, MATERIALS), {("materials\\" + k).lower() for k in chosen})
    diffuse_of = {}
    for k in chosen:
        blob = mats.get(("materials\\" + k).lower())
        if not blob:
            continue
        mm = re.search(rb"[\w\\/ .\-]+?\.dds", blob, re.I)
        if mm:
            diffuse_of[k] = mm.group(0).decode("ascii").replace("/", "\\")
    wanted = {("textures\\" + d).lower() for d in diffuse_of.values()}
    tex = {}
    for name in TEXTURE_ARCHIVES:
        p = os.path.join(data_dir, name)
        if os.path.isfile(p) and wanted - set(tex):
            tex.update(read_dx10(p, wanted - set(tex)))
    remaps = []
    previews = []
    cleaned_tex = {}
    for k in chosen:
        d = diffuse_of.get(k)
        if not d:
            continue
        src = tex.get(("textures\\" + d).lower())
        if src is None:
            continue
        stem = re.sub(r"[^\w]", "", os.path.splitext(os.path.basename(k))[0])
        tex_rel = "DPLC/Restored/%s_d.dds" % stem
        if d.lower() not in cleaned_tex:
            img = load_rgba(src)
            clean = clean_painting(img)
            write_dds_bc3(clean, os.path.join(assets, "Textures", tex_rel.replace("/", os.sep)))
            cleaned_tex[d.lower()] = tex_rel
            if len(previews) < 30:
                previews.append((stem, img, clean))
        mpath = os.path.join(assets, "Materials", "DPLC", "Restored", stem + ".BGSM")
        os.makedirs(os.path.dirname(mpath), exist_ok=True)
        with open(mpath, "wb") as f:
            f.write(patch_bgsm_diffuse(mats[("materials\\" + k).lower()], cleaned_tex[d.lower()]))
        remaps.append([k, "DPLC\\Restored\\%s.BGSM" % stem])

    # before | after sheet for the artist
    if previews:
        tw = 256
        sheet = Image.new("RGB", (tw * 2 * 3, ((len(previews) + 2) // 3) * tw), (24, 24, 24))
        for i, (stem, a, b) in enumerate(previews):
            col, row = i % 3, i // 3
            for j, im in enumerate((a, b)):
                t = im.convert("RGB").copy()
                t.thumbnail((tw - 6, tw - 6))
                sheet.paste(t, (col * tw * 2 + j * tw + 3, row * tw + 3))
        os.makedirs(os.path.join(assets, "preview"), exist_ok=True)
        sheet.save(os.path.join(assets, "preview", "paintings.png"))

    # what mutants hung up after every other thing of its kind: a thing's turn is its place among
    # its kind at its site, and a save keeps how many of them are done; added in the middle they
    # would shift the turns of the debris and rugs already done
    # (a board laid over its hole's opening keeps the turn of the square it covers: "_at")
    entries.sort(key=lambda e: (e["kind"], e.get("_late", False), e["interior"], e["siteId"]) + tuple(e.get("_at", (e["x"], e["y"]))))
    for e in entries:
        e.pop("_late", None)
        e.pop("_at", None)
    payload = {"cleanBase": f"0x{CLEAN_USA_FLAG:08X}", "flags": entries, "remaps": remaps}
    with open(out_path, "w", encoding="ascii", newline="\n") as fh:
        fh.write(json.dumps(payload, indent=1, ensure_ascii=True) + "\n")
    print(f"restore: {len(entries)} entries ({stats}); {len(remaps)} cleaned materials from "
          f"{len(cleaned_tex)} textures ({len(mat_count)} painting materials in all)")


if __name__ == "__main__":
    main()
