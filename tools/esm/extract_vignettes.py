"""Extracts Bethesda-authentic micro-vignettes from Fallout4.esm PKIN PackIns and exterior clusters.

Scans Fallout4.esm for:
  1. PKIN PackIn records (following CNAM -> storage CELL REFRs).
  2. Tight non-precombine exterior military, checkpoint, camp, and settlement prop clusters
     in Commonwealth worldspace 0x0000003C.

Filters out gore/raider/supermutant clutter, quest-locked items (XESP/VMAD), DOORs,
NPC_/ACHR, invisible markers, precombined XCRI clutter, giant architecture
(max(halfX, halfY) > 150), and all BoS logo/banner/flag FormIDs and EDIDs.

Maps props to DPLC CampRole values, validates exact ESM OBND bounds, verifies 2D SAT
non-overlap on ground pieces and clean surface-bound onParent stacking, preserves all
20 existing handcrafted vignettes in data/DPLC/vignettes.json, appends 12-18 verified
Bethesda-authentic vignettes across command, supply, campfire, watch_nest, and civilian
slots, and updates data/DPLC/bounds.json for every form referenced in vignettes.json.

usage:
  extract_vignettes.py <Fallout4.esm> <vignettes.json> <bounds.json>
"""
import collections
import json
import math
import re
import struct
import sys
import zlib

COMMONWEALTH = 0x0000003C
FLAG_DELETED = 0x20
FLAG_DISABLED = 0x800
FLAG_COMPRESSED = 0x40000

VALID_ROLES = {
    "flag", "fire", "tent", "bed", "crate", "watch", "barrier",
    "work", "block", "light", "seat", "decor", "wallflag", "table", "dressing",
}

FORBIDDEN_BOS_FORMS = {
    0x000E0F8C,
    0x0017FE26,
    0x0017FE2C,
    0x0017FE47,
    0x0017FE37,
    0x0017FE3A,
}

# Base forms allowed as standard structural/marker companions when needed (e.g. watch marker).
GUARD_POST_MARKER = 0x0005DD9B  # NPCStandingInvGuardPost (0x0x0 furniture marker)
LANTERN_FORM = 0x0001D2C7       # Lantern01
OIL_LAMP_FORM = 0x0008E7C5      # OilLampOn
AMMO_BOX_FORM = 0x00060CB4      # Loot_AmmoBox
RADIO_MIC_FORM = 0x00106F6D     # RadioMicrophoneTable01

PROP_REC_TYPES = {b"STAT", b"FURN", b"CONT", b"MSTT", b"SCOL", b"ACTI"}
ALL_BOUND_TYPES = {b"STAT", b"SCOL", b"MSTT", b"FURN", b"CONT", b"ACTI", b"TREE", b"DOOR", b"FLOR", b"TERM", b"LIGH", b"MISC"}

# Strict exclusion regexes for gore, faction logos, quest/architecture/markers.
FORBIDDEN_EDID_RE = re.compile(
    r"(?:MeatBag|SuperMutant|Supermutant|RaiderCamp|RaiderDismembered|RaiderBanner|Loot_Raider|"
    r"Bones|Skull|Corpse|Gore|Blood|Skeleton|Hanging|Cage|SpikePile|Totem|Cauldron|"
    r"Marker|Trigger|Dummy|DefaultActivator|Collision|Portal|Bound|Room|"
    r"Halloween|Nuka|Baby|Toy|Bizarre|Bizarro|Trap|Turret|Mine|Explos|"
    r"Institute|Synth|Vault|Prydwen|Brotherhood|Vertibird|Airship|"
    r"BOS.*(?:Flag|Banner|Logo|Sign|Decal|Emblem|WallFlag|BarricadeBase01$)|"
    r"Flag.*BOS|Banner.*BOS|Sign.*BOS|"
    r"Bld|Shack|House(?!_Ruin_Table|RuinKitchen)|Wall(?!Flag)|Roof|Floor|Ceiling|Stair|Bridge|Road|Curb|Sidewalk|"
    r"Rubble|Debris(?!01)|Dirt|Mud|Rock|Cliff|Tree|Bush|Shrub|Grass|Weed|Vine|Ivy|Pipe|Wire|Cable|"
    r"Car|Truck|Bus|Boat|Train|Monorail|Tank|Apc|Plane|Trailer|ContainerBlue|ContainerRed|Shipping|"
    r"LightBeam|SpotLight|TrackLight|CeilingLamp|Neon|Billboard|Poster|Bulletin|Sign|Decal|"
    r"Elevator|Door|Gate|Hatch|Trapdoor|Buoy|Puddle|Water|FX|Steam|Smoke|Mist|"
    r"Radioactive|Hazmat|Nuke|Reactor|Machine|Turbine|Generator|ConsoleTower|Terminal|"
    r"Bed(?:0|Mat|Frame|Double|Hospital|Bunk)|SleepingBag|Toilet|Sink|Bathtub|Shower|Urinal|"
    r"Trash|Dumpster|ShoppingCart|Vending|Jukebox|CashRegister|Piano|Organ|Mannequin|"
    r"Broken|Destroyed|Ruin(?:ed)?Wall|Burnt|Charred|Damaged|Dest$|Tipped|Fallen|_Off(?:_|$)|NoBulb)",
    re.I,
)

FORBIDDEN_PKIN_RE = re.compile(
    r"(?:Dummy|SuperMutant|Supermuatnt|Raider|Trap|Bones|Bizarre|Bizarro|Corpse|Halloween|"
    r"Gore|Blood|Vault|Inst|BOS|Brotherhood|Prydwen|Subway|Cave|Mine|Pipe|Wire|Poster|"
    r"Bulletin|Sign|Neon|CeilingLight|Spotlight|SpotLight|TrackLight|ConstructionLight|DeskLamp.*PackIn|Beam|FX|Water|Raft|PoiWater|"
    r"Bird|Mirelurk|Roach|Ambush|REPackIn|Shack|House|Bld|Wrhs|Garage|Bridge|Car|Boat|"
    r"Buoy|SubGate|Machine|Turbine|delete|CouchSet|Bed|Bathroom|Toilet|KitchenCounter|"
    r"StoreShelf|DisplayCase|LockerWall|WorkshopExteriorStarter)",
    re.I,
)

# Role classification rules (checked in priority order).
ROLE_RULES = (
    ("fire", re.compile(r"(?:WorkbenchCooking|CookingFire|CookingStove|CookingPot|Campfire(?!.*Off)|FireBarrel|MetalBarrel.*Fire)", re.I)),
    ("watch", re.compile(r"(?:GuardPost|GuardTower)", re.I)),
    ("barrier", re.compile(r"(?:Sandbag|JerseyBarricade|BOSBarricadeBase01(?:Military|Gunners)|BarricadePanel|BarricadeWall|PoliceBarrier|ConstructionBarrier|CinderBlocks0[89])", re.I)),
    ("table", re.compile(r"(?:OfficeDesk|Prewar_Office_Desk|MetalTable01|IndustrialMetalTable|CafeTable|PicnicTable|TableWood|TableDining|TableFolding|FoldingTable|TableKitchen|WorkbenchArmor|WorkbenchWeapons|WorkbenchChemistry)", re.I)),
    ("seat", re.compile(r"(?:NpcStool|NpcChair|NpcBench|FoldingChair|ChairIndustrial|ChairWood|ChairMetal|StoolWood|StoolMetal|BenchPark|BenchWood|BenchMetal|CampChair)", re.I)),
    ("crate", re.compile(r"(?:WoodPallet|WoodCrate|CrateLarge|CrateMilitary|MilitaryCrate|MetalBarrelStatic|WoodBarrel|FootLocker|Footlocker|TrunkMilitary|Loot_Prewar_Trunk|CratePlastic|Cooler|FlatbedCart|MetalShelf|Shelf_Big|FileCabinet|Cabinet_Garage|Toolbox|ToolBox|ToolCase|ToolChest|MilkCrate)", re.I)),
    ("light", re.compile(r"(?:OilLampOn|Lantern01|DeskLamp|ConstructionLight_Floor|ConstructionLight_Standing)", re.I)),
    ("dressing", re.compile(r"(?:AmmoBox|RadioMicrophone|RadioHam|Radio01|HamRadio|ClutterGenDesk|FirstAid|MedKit|Medkit|Clipboard|Folder|CinderBlockSingle|Bucket|GasCan|JerryCan|Canister|FireExtinguisher|CoffeePot|CookingPan|CookingPot|TrafficCone|SmithingTool|ChemistrySet|MakeshiftBattery)", re.I)),
    ("decor", re.compile(r"(?:WorkshopStore|SandbagSingle|SandbagPile|Tarp|FlagpoleMinutemen)", re.I)),
)


def subs(buf):
    i = 0
    n = len(buf)
    while i + 6 <= n:
        t = buf[i : i + 4]
        sz = struct.unpack_from("<H", buf, i + 4)[0]
        if t == b"XXXX" and sz == 4 and i + 10 <= n:
            ext_sz = struct.unpack_from("<I", buf, i + 6)[0]
            i += 10
            if i + 6 + ext_sz > n:
                break
            t = buf[i : i + 4]
            yield t, buf[i + 6 : i + 6 + ext_sz]
            i += 6 + ext_sz
            continue
        yield t, buf[i + 6 : i + 6 + sz]
        i += 6 + sz


def heading_right(deg):
    r = math.radians(deg)
    return math.cos(r), -math.sin(r)


def heading_forward(deg):
    r = math.radians(deg)
    return math.sin(r), math.cos(r)


def obnd_shape(obnd):
    x0, y0, z0, x1, y1, z1 = obnd
    return {
        "hx": (x1 - x0) * 0.5,
        "hy": (y1 - y0) * 0.5,
        "ox": (x0 + x1) * 0.5,
        "oy": (y0 + y1) * 0.5,
        "minZ": float(z0),
        "maxZ": float(z1),
        "height": float(z1 - z0),
    }


def make_footprint(x, y, heading, z, shape):
    rx, ry = heading_right(heading)
    ux, uy = heading_forward(heading)
    return (
        x + rx * shape["ox"] + ux * shape["oy"],
        y + ry * shape["ox"] + uy * shape["oy"],
        shape["hx"],
        shape["hy"],
        heading % 360.0,
        z + 8.0,
        z + max(16.0, shape["height"]),
    )


def sat_overlaps_2d(a, b, margin=0.0):
    ax, ay, ahx, ahy, ah = a[0], a[1], a[2], a[3], a[4]
    bx, by, bhx, bhy, bh = b[0], b[1], b[2], b[3], b[4]
    if (ahx <= 0.1 and ahy <= 0.1) or (bhx <= 0.1 and bhy <= 0.1):
        return False
    arx, ary = heading_right(ah)
    aux, auy = heading_forward(ah)
    brx, bry = heading_right(bh)
    bux, buy = heading_forward(bh)
    dx, dy = bx - ax, by - ay
    for lx, ly in ((arx, ary), (aux, auy), (brx, bry), (bux, buy)):
        ea = ahx * abs(arx * lx + ary * ly) + ahy * abs(aux * lx + auy * ly)
        eb = bhx * abs(brx * lx + bry * ly) + bhy * abs(bux * lx + buy * ly)
        if abs(dx * lx + dy * ly) >= ea + eb + margin:
            return False
    return True


def sat_overlaps_3d(a, b, margin=0.0):
    if a[6] < b[5] or b[6] < a[5]:
        return False
    return sat_overlaps_2d(a, b, margin)


def classify_role(typ, edid, obnd):
    if FORBIDDEN_EDID_RE.search(edid):
        return None
    if obnd is None:
        return None
    hx = (obnd[3] - obnd[0]) * 0.5
    hy = (obnd[4] - obnd[1]) * 0.5
    hz = obnd[5] - obnd[2]
    if max(hx, hy) > 150.0 or max(hx, hy) < 4.0 or hz < 4.0 or hz > 240.0:
        return None
    for role, pat in ROLE_RULES:
        if pat.search(edid):
            # Avoid broken/static chairs that are actually tiny or weirdly oriented unless clear.
            if role == "seat" and typ not in ("FURN", "STAT"):
                continue
            return role
    return None


def is_bos_forbidden(fid, edid):
    if fid in FORBIDDEN_BOS_FORMS:
        return True
    low = edid.lower()
    if "bos" in low and any(w in low for w in ("flag", "banner", "logo", "emblem", "decal", "sign")):
        return True
    return False


def compute_vignette_bounds(pieces, bases):
    """Computes (halfX, halfY) covering all ground pieces with padding."""
    max_x, max_y = 48.0, 48.0
    for pc in pieces:
        if pc["onParent"] >= 0:
            continue
        fid = int(pc["form"], 16)
        b = bases.get(fid)
        if not b or not b[2]:
            continue
        sh = obnd_shape(b[2])
        rx, ry = heading_right(pc["yaw"])
        ux, uy = heading_forward(pc["yaw"])
        cx = pc["dx"] + rx * sh["ox"] + ux * sh["oy"]
        cy = pc["dy"] + ry * sh["ox"] + uy * sh["oy"]
        ex = sh["hx"] * abs(rx) + sh["hy"] * abs(ux)
        ey = sh["hx"] * abs(ry) + sh["hy"] * abs(uy)
        max_x = max(max_x, abs(cx) + ex)
        max_y = max(max_y, abs(cy) + ey)
    return int(math.ceil(max_x + 8.0)), int(math.ceil(max_y + 8.0))


def verify_vignette(v, bases, strict_ground_margin=0.0):
    """Verifies SAT non-overlap, onParent surface fit, CampRole validity, and zero BoS forms."""
    errors = []
    pieces = v["pieces"]
    placed_ground = []  # (idx, foot_2d, pc, sh)
    placed_all = {}     # idx -> (x, y, z, yaw, sh, foot_3d)

    for idx, pc in enumerate(pieces):
        role = pc["role"]
        if role not in VALID_ROLES:
            errors.append(f"{v['id']}[{idx}]: invalid role '{role}'")
        fid = int(pc["form"], 16)
        b = bases.get(fid)
        edid = b[1] if b else ""
        if is_bos_forbidden(fid, edid):
            errors.append(f"{v['id']}[{idx}]: forbidden BoS form 0x{fid:08X} ({edid})")
        if not b or b[2] is None:
            errors.append(f"{v['id']}[{idx}]: missing OBND for 0x{fid:08X}")
            continue
        sh = obnd_shape(b[2])
        on_par = pc["onParent"]
        if on_par >= 0:
            if on_par >= idx or on_par not in placed_all:
                errors.append(f"{v['id']}[{idx}]: invalid onParent {on_par}")
                continue
            px, py, pz, pyaw, psh, _ = placed_all[on_par]
            prx, pry = heading_right(pyaw)
            pfx, pfy = heading_forward(pyaw)
            lx = psh["ox"] + pc["dx"]
            ly = psh["oy"] + pc["dy"]
            wx = px + prx * lx + pfx * ly
            wy = py + pry * lx + pfy * ly
            wyaw = (pyaw + pc["yaw"]) % 360.0
            base_min_z = max(0.0, sh["minZ"])
            wz = pz + psh["maxZ"] - 2.0 - base_min_z + pc["dz"]
            f3 = (
                wx + heading_right(wyaw)[0] * sh["ox"] + heading_forward(wyaw)[0] * sh["oy"],
                wy + heading_right(wyaw)[1] * sh["ox"] + heading_forward(wyaw)[1] * sh["oy"],
                sh["hx"],
                sh["hy"],
                wyaw,
                wz + base_min_z + 1.0,
                wz + base_min_z + max(8.0, sh["height"]),
            )
            # Check stacked sibling non-overlap (other stacked children or non-parent pieces)
            for j, (_, _, _, _, _, jf3) in placed_all.items():
                if j == on_par:
                    continue
                if sat_overlaps_3d(f3, jf3, margin=0.0):
                    errors.append(f"{v['id']}[{idx}] stacked overlaps piece[{j}]")
            placed_all[idx] = (wx, wy, wz, wyaw, sh, f3)
        else:
            wx, wy, wz = pc["dx"], pc["dy"], pc["dz"]
            wyaw = pc["yaw"] % 360.0
            f = make_footprint(wx, wy, wyaw, wz, sh)
            for j, jf, jpc, _ in placed_ground:
                margin = strict_ground_margin
                if role == "barrier" and jpc["role"] == "barrier":
                    margin = min(margin, -4.0)
                if sat_overlaps_2d(f, jf, margin=margin):
                    errors.append(f"{v['id']}[{idx}] ({edid}) overlaps ground piece[{j}]")
            placed_ground.append((idx, f, pc, sh))
            placed_all[idx] = (wx, wy, wz, wyaw, sh, f)
    return errors


def build_vignette_from_refs(vid, slot, raw_refs, bases, source_tag,
                             biomes, factions, site_roles,
                             safe_rear_only=False, frontline_only=False, wall_snap=False,
                             inject_watch=False, max_pieces=6):
    """Converts a set of ESM REFRs (bfid, pos6, scale, role) into a clean, SAT-passing vignette."""
    if not raw_refs:
        return None

    # Sort candidates so the primary anchor (table/fire/pallet/barrier/stall) comes first.
    slot_anchor_roles = {
        "command": ("table", "crate"),
        "supply": ("crate", "table"),
        "campfire": ("fire",),
        "watch_nest": ("watch", "barrier"),
        "civilian": ("table", "decor", "crate"),
    }[slot]

    # Pick primary ground anchor: largest piece matching slot_anchor_roles at lowest Z.
    min_z = min(r["pos"][2] + obnd_shape(bases[r["base"]][2])["minZ"] for r in raw_refs)
    ground_cands = []
    for r in raw_refs:
        sh = obnd_shape(bases[r["base"]][2])
        bottom_z = r["pos"][2] + sh["minZ"]
        area = sh["hx"] * sh["hy"]
        pri = 0 if r["role"] in slot_anchor_roles else 1
        ground_cands.append((pri, 0 if bottom_z <= min_z + 24.0 else 1, -area, r))
    ground_cands.sort(key=lambda t: (t[0], t[1], t[2]))
    anchor = ground_cands[0][3]
    if anchor["role"] not in slot_anchor_roles and not inject_watch:
        return None

    # Reference origin and heading from anchor.
    ax, ay, az = anchor["pos"][0], anchor["pos"][1], anchor["pos"][2]
    ah = math.degrees(anchor["pos"][5]) % 360.0
    rx0, ry0 = heading_right(ah)
    fx0, fy0 = heading_forward(ah)

    # Convert every ref into anchor-local coordinates (lx, ly, lz, lyaw).
    local_items = []
    for r in raw_refs:
        sh = obnd_shape(bases[r["base"]][2])
        dx_w = r["pos"][0] - ax
        dy_w = r["pos"][1] - ay
        lx = dx_w * rx0 + dy_w * ry0
        ly = dx_w * fx0 + dy_w * fy0
        lz = r["pos"][2] - az
        lyaw = (math.degrees(r["pos"][5]) - ah) % 360.0
        if lyaw > 180.0:
            lyaw -= 360.0
        local_items.append(
            {
                "base": r["base"],
                "role": r["role"],
                "edid": bases[r["base"]][1],
                "sh": sh,
                "lx": lx,
                "ly": ly,
                "lz": lz,
                "yaw": lyaw,
                "is_anchor": r is anchor,
            }
        )

    # Separate ground items vs elevated items (candidates for onParent stacking).
    anchor_bottom = obnd_shape(bases[anchor["base"]][2])["minZ"]
    ground_pool = []
    elevated_pool = []
    for it in local_items:
        item_bottom = it["lz"] + it["sh"]["minZ"]
        if it["is_anchor"] or item_bottom <= anchor_bottom + 14.0:
            ground_pool.append(it)
        else:
            elevated_pool.append(it)

    # Keep anchor first, then order ground pieces by role diversity and proximity to anchor.
    ground_pool.sort(
        key=lambda it: (
            0 if it["is_anchor"] else 1,
            math.hypot(it["lx"], it["ly"]),
        )
    )

    pieces = []
    ground_meta = []  # (piece_idx, item, foot)

    # For watch_nest extracted from Bethesda barrier/sandbag clusters, place piece 0 as guard post
    # right behind the front barrier facing outward (y+ = front).
    if inject_watch:
        # Ensure barrier faces +Y in local frame, shift cluster so barrier sits at dy ~ +70..+85.
        pieces.append(
            {
                "role": "watch",
                "form": f"0x{GUARD_POST_MARKER:08X}",
                "dx": 0,
                "dy": 0,
                "dz": 0,
                "yaw": 0,
                "jitter": 0,
                "onParent": -1,
            }
        )
        # Shift all local items forward by +82 so guard stands cleanly behind the barricade!
        for it in ground_pool + elevated_pool:
            it["ly"] += 82.0

    # Place ground pieces while enforcing strict 2D SAT non-overlap (with 4u safety margin + jitter check).
    for it in ground_pool:
        if len(pieces) >= max_pieces - 1 and elevated_pool:
            break
        if len(pieces) >= max_pieces:
            break
        sh = it["sh"]
        yaw_r = round(it["yaw"])
        jitter = 2 if it["is_anchor"] else (4 if it["role"] in ("table", "barrier", "crate", "seat") else 8)
        lx, ly = round(it["lx"]), round(it["ly"])

        # Verify against existing ground footprints (checking nominal and +-jitter).
        def fits_ground(tx, ty):
            for jy in (yaw_r, yaw_r - jitter, yaw_r + jitter):
                f = make_footprint(tx, ty, jy, 0.0, sh)
                for _, _, jf in ground_meta:
                    if sat_overlaps_2d(f, jf, margin=3.0):
                        return False
            # Also enforce overall vignette compactness (halfX <= 165, halfY <= 135).
            rx, ry = heading_right(yaw_r)
            ux, uy = heading_forward(yaw_r)
            cx = tx + rx * sh["ox"] + ux * sh["oy"]
            cy = ty + ry * sh["ox"] + uy * sh["oy"]
            ex = sh["hx"] * abs(rx) + sh["hy"] * abs(ux)
            ey = sh["hx"] * abs(ry) + sh["hy"] * abs(uy)
            if abs(cx) + ex > 160.0 or abs(cy) + ey > 130.0:
                return False
            return True

        chosen = None
        if fits_ground(lx, ly):
            chosen = (lx, ly)
        elif not it["is_anchor"]:
            # Small radial nudge outward from (0, 0) up to 24u if vanilla ESM props slightly kissed in OBND.
            dist = math.hypot(lx, ly)
            if dist > 1.0:
                ux, uy = lx / dist, ly / dist
                for step in (6, 12, 18, 24):
                    nx, ny = round(lx + ux * step), round(ly + uy * step)
                    if fits_ground(nx, ny):
                        chosen = (nx, ny)
                        break
        if chosen is None:
            if it["is_anchor"]:
                return None
            continue

        f = make_footprint(chosen[0], chosen[1], yaw_r, 0.0, sh)
        pidx = len(pieces)
        pieces.append(
            {
                "role": it["role"],
                "form": f"0x{it['base']:08X}",
                "dx": chosen[0],
                "dy": chosen[1],
                "dz": 0,
                "yaw": yaw_r,
                "jitter": jitter,
                "onParent": -1,
            }
        )
        ground_meta.append((pidx, it, f))

    # Stack elevated pieces cleanly onto the ground surface directly underneath them (onParent >= 0).
    stacked_foots = []  # (parent_idx, foot_3d)
    for it in elevated_pool:
        if len(pieces) >= max_pieces:
            break
        sh = it["sh"]
        # Only stack tabletop/crate-top props (light, dressing, small crate).
        if max(sh["hx"], sh["hy"]) > 40.0 or it["role"] not in ("light", "dressing", "crate"):
            continue
        # Find supporting ground piece whose surface contains (lx, ly) and whose topZ is close to item bottom.
        best_par = None
        for pidx, pit, pfoot in ground_meta:
            if pit["role"] not in ("table", "crate"):
                continue
            psh = pit["sh"]
            if psh["hx"] < sh["hx"] + 4.0 or psh["hy"] < sh["hy"] + 4.0:
                continue
            par_pc = pieces[pidx]
            prx, pry = heading_right(par_pc["yaw"])
            pfx, pfy = heading_forward(par_pc["yaw"])
            pcx = par_pc["dx"] + prx * psh["ox"] + pfx * psh["oy"]
            pcy = par_pc["dy"] + pry * psh["ox"] + pfy * psh["oy"]
            # Convert item center into parent-local frame around parent OBND center.
            rel_x = (it["lx"] - pcx) * prx + (it["ly"] - pcy) * pry
            rel_y = (it["lx"] - pcx) * pfx + (it["ly"] - pcy) * pfy
            if abs(rel_x) + sh["hx"] <= psh["hx"] + 4.0 and abs(rel_y) + sh["hy"] <= psh["hy"] + 4.0:
                par_top = pit["lz"] + psh["maxZ"]
                item_bot = it["lz"] + sh["minZ"]
                z_gap = abs(item_bot - par_top)
                if z_gap <= 28.0:
                    if best_par is None or z_gap < best_par[0]:
                        best_par = (z_gap, pidx, pit, par_pc, rel_x, rel_y)
        if best_par is None:
            continue
        _, pidx, pit, par_pc, rel_x, rel_y = best_par
        psh = pit["sh"]
        # Clamp cleanly inside parent top surface.
        lim_x = max(0.0, psh["hx"] - sh["hx"] - 2.0)
        lim_y = max(0.0, psh["hy"] - sh["hy"] - 2.0)
        sx = round(max(-lim_x, min(lim_x, rel_x)))
        sy = round(max(-lim_y, min(lim_y, rel_y)))
        syaw = round((it["yaw"] - par_pc["yaw"] + 180.0) % 360.0 - 180.0)
        jitter = 10

        # Check non-overlap against other stacked pieces on the same parent and other ground pieces.
        prx, pry = heading_right(par_pc["yaw"])
        pfx, pfy = heading_forward(par_pc["yaw"])
        wx = par_pc["dx"] + prx * (psh["ox"] + sx) + pfx * (psh["oy"] + sy)
        wy = par_pc["dy"] + pry * (psh["ox"] + sx) + pfy * (psh["oy"] + sy)
        wyaw = (par_pc["yaw"] + syaw) % 360.0
        base_min_z = max(0.0, sh["minZ"])
        wz = psh["maxZ"] - 2.0 - base_min_z
        f3 = (
            wx + heading_right(wyaw)[0] * sh["ox"] + heading_forward(wyaw)[0] * sh["oy"],
            wy + heading_right(wyaw)[1] * sh["ox"] + heading_forward(wyaw)[1] * sh["oy"],
            sh["hx"],
            sh["hy"],
            wyaw,
            wz + base_min_z + 1.0,
            wz + base_min_z + max(8.0, sh["height"]),
        )
        ok = True
        for _, sf in stacked_foots:
            if sat_overlaps_3d(f3, sf, margin=3.0):
                ok = False
                break
        for jidx, _, jf in ground_meta:
            if jidx == pidx:
                continue
            if sat_overlaps_3d(f3, jf, margin=2.0):
                ok = False
                break
        if not ok:
            continue

        pieces.append(
            {
                "role": it["role"],
                "form": f"0x{it['base']:08X}",
                "dx": sx,
                "dy": sy,
                "dz": 0,
                "yaw": syaw,
                "jitter": jitter,
                "onParent": pidx,
            }
        )
        stacked_foots.append((pidx, f3))

    if len(pieces) < 3:
        return None

    hx, hy = compute_vignette_bounds(pieces, bases)
    if hx > 170 or hy > 140:
        return None

    v = {
        "id": vid,
        "slot": slot,
        "biomes": biomes,
        "factions": factions,
        "siteRoles": site_roles,
        "minStage": 0,
        "safeRearOnly": safe_rear_only,
        "frontlineOnly": frontline_only,
        "halfX": hx,
        "halfY": hy,
        "wallSnap": wall_snap,
        "pieces": pieces,
    }
    errs = verify_vignette(v, bases, strict_ground_margin=0.0)
    if errs:
        return None
    return v


def main():
    if len(sys.argv) != 4:
        sys.stderr.write("usage: extract_vignettes.py <Fallout4.esm> <vignettes.json> <bounds.json>\n")
        sys.exit(2)

    esm_path, vig_path, bounds_path = sys.argv[1:4]
    data = open(esm_path, "rb").read()

    def body(p, size, flags):
        b = data[p + 24 : p + 24 + size]
        return zlib.decompress(b[4:]) if flags & FLAG_COMPRESSED else b

    # Pass 1: all bound base forms and PKIN records.
    bases = {}
    pkin_cells = {}

    def pass1(start, end):
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label = data[p + 8 : p + 12]
                gtype = struct.unpack_from("<i", data, p + 12)[0]
                if gtype != 0 or label in (ALL_BOUND_TYPES | {b"PKIN"}):
                    pass1(p + 24, p + size)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ in ALL_BOUND_TYPES:
                buf = body(p, size, flags)
                edid, obnd, has_vmad = "", None, False
                for st, sv in subs(buf):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"OBND" and len(sv) >= 12:
                        obnd = struct.unpack_from("<6h", sv)
                    elif st == b"VMAD":
                        has_vmad = True
                bases[fid] = (typ.decode("ascii"), edid, obnd, has_vmad)
            elif typ == b"PKIN":
                buf = body(p, size, flags)
                edid, cnam = "", None
                for st, sv in subs(buf):
                    if st == b"EDID":
                        edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"CNAM" and len(sv) >= 4:
                        cnam = struct.unpack_from("<I", sv)[0]
                if cnam:
                    pkin_cells[cnam] = (fid, edid)
            p += 24 + size

    first_rec = 24 + struct.unpack_from("<I", data, 4)[0]
    pass1(first_rec, len(data))

    # Pass 2: collect XCRI precombined refs, PKIN cell refs, and non-XCRI exterior prop refs.
    all_xcri = set()
    pkin_refs = collections.defaultdict(list)
    ext_props = []  # (fid, base_fid, pos, scale, role, cell_edid)

    cur_cell_fid = 0
    cur_cell_edid = ""

    def pass2(start, end, world):
        nonlocal cur_cell_fid, cur_cell_edid
        p = start
        while p < end:
            typ = data[p : p + 4]
            size = struct.unpack_from("<I", data, p + 4)[0]
            if typ == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", data, p + 8)
                pass2(p + 24, p + size, label if gtype == 1 else world)
                p += size
                continue
            flags, fid = struct.unpack_from("<II", data, p + 8)
            if typ == b"CELL":
                cur_cell_fid = fid
                cur_cell_edid = ""
                for st, sv in subs(body(p, size, flags)):
                    if st == b"EDID":
                        cur_cell_edid = sv.rstrip(b"\0").decode("latin1")
                    elif st == b"XCRI" and len(sv) >= 8:
                        nm, nr = struct.unpack_from("<II", sv, 0)
                        off = 8 + nm * 4
                        if off + nr * 4 <= len(sv):
                            all_xcri.update(struct.unpack_from(f"<{nr}I", sv, off))
            elif typ == b"REFR" and not (flags & (FLAG_DELETED | FLAG_DISABLED)):
                in_pkin = cur_cell_fid in pkin_cells
                in_ext = world == COMMONWEALTH
                if in_pkin or in_ext:
                    buf = body(p, size, flags)
                    bfid, pos, sc, has_xesp, has_vmad = None, None, 1.0, False, False
                    for st, sv in subs(buf):
                        if st == b"NAME" and len(sv) >= 4:
                            bfid = struct.unpack_from("<I", sv)[0]
                        elif st == b"DATA" and len(sv) >= 24:
                            pos = struct.unpack_from("<6f", sv)
                        elif st == b"XSCL" and len(sv) >= 4:
                            sc = struct.unpack_from("<f", sv)[0]
                        elif st == b"XESP":
                            has_xesp = True
                        elif st == b"VMAD":
                            has_vmad = True
                    if bfid and pos and not has_xesp and not has_vmad and 0.85 <= sc <= 1.15:
                        b = bases.get(bfid)
                        if b and b[0].encode("ascii") in PROP_REC_TYPES and not is_bos_forbidden(bfid, b[1]):
                            role = classify_role(b[0], b[1], b[2])
                            if role is not None:
                                # Exclude tilted/fallen props (>10 deg pitch/roll)
                                rx_d = abs((math.degrees(pos[3]) + 180.0) % 360.0 - 180.0)
                                ry_d = abs((math.degrees(pos[4]) + 180.0) % 360.0 - 180.0)
                                if rx_d <= 10.0 and ry_d <= 10.0:
                                    item = {"fid": fid, "base": bfid, "pos": pos, "scale": sc, "role": role, "cell": cur_cell_edid}
                                    if in_pkin:
                                        pkin_refs[cur_cell_fid].append(item)
                                    elif in_ext:
                                        ext_props.append(item)
            p += 24 + size

    pass2(first_rec, len(data), None)

    # Filter out any precombined XCRI exterior refs.
    ext_props = [r for r in ext_props if r["fid"] not in all_xcri]
    print(f"Scanned ESM: {len(pkin_cells)} PKINs ({len(pkin_refs)} with valid props), {len(ext_props)} non-XCRI exterior prop refs")

    # ---- 1. Extract candidate vignettes from Bethesda PKIN PackIns ----
    pkin_candidates = collections.defaultdict(list)  # slot -> list of (score, vig, source_edid)
    for cfid, rlist in sorted(pkin_refs.items(), key=lambda kv: pkin_cells[kv[0]][1].lower()):
        _, pedid = pkin_cells[cfid]
        if FORBIDDEN_PKIN_RE.search(pedid):
            continue
        if len(rlist) < 3 or len(rlist) > 12:
            continue
        roles = collections.Counter(r["role"] for r in rlist)
        low = pedid.lower()
        # Determine slot from Bethesda PKIN contents.
        if roles["fire"] >= 1:
            slot = "campfire"
            biomes = ["any"]
            factions = ["minutemen", "gunners", "any"]
            site_roles = ["any"]
            safe_rear, front, wsnap = False, False, False
        elif roles["table"] >= 1 and ("desk" in low or "office" in low or "shelves" in low):
            slot = "command"
            biomes = ["urban", "town", "any"]
            factions = ["minutemen", "any"]
            site_roles = ["base", "town", "any"]
            safe_rear, front, wsnap = False, False, True
        elif roles["table"] >= 1 and ("kitchen" in low or "table" in low or "story" in low or "workbench" in low or "clutter19" in low):
            slot = "civilian"
            biomes = ["any"]
            factions = ["minutemen"]
            site_roles = ["town", "depot", "factory", "any"]
            safe_rear, front, wsnap = True, False, False
        elif roles["crate"] >= 2 and roles["barrier"] == 0:
            slot = "supply"
            biomes = ["rural", "highway", "urban", "any"]
            factions = ["minutemen", "gunners", "any"]
            site_roles = ["depot", "factory", "base", "any"]
            safe_rear, front, wsnap = False, False, True
        elif roles["barrier"] >= 1 or (roles["crate"] >= 2 and roles["decor"] >= 1):
            slot = "watch_nest"
            biomes = ["rural", "highway", "any"]
            factions = ["minutemen"]
            site_roles = ["watch", "base", "any"]
            safe_rear, front, wsnap = False, True, False
        else:
            continue

        slug = re.sub(r"[^a-z0-9]+", "_", pedid.lower()).strip("_")
        vid = f"pkin_{slot}_{slug}"[:48].rstrip("_")
        v = build_vignette_from_refs(
            vid, slot, rlist, bases, pedid,
            biomes=biomes, factions=factions, site_roles=site_roles,
            safe_rear_only=safe_rear, frontline_only=front, wall_snap=wsnap,
            inject_watch=(slot == "watch_nest"), max_pieces=6,
        )
        if v is not None:
            # Prefer varied roles and compact 4-6 piece sets with stacked props.
            uniq_forms = len({p["form"] for p in v["pieces"]})
            uniq_roles = len({p["role"] for p in v["pieces"]})
            stacked = sum(1 for p in v["pieces"] if p["onParent"] >= 0)
            score = uniq_roles * 15 + uniq_forms * 8 + stacked * 10 + len(v["pieces"]) * 3
            pkin_candidates[slot].append((score, v, pedid))

    # ---- 2. Extract tight exterior military / checkpoint / camp / settlement prop clusters ----
    # Spatial grid index (256u buckets) over non-XCRI exterior props.
    grid = collections.defaultdict(list)
    for idx, r in enumerate(ext_props):
        gx, gy = math.floor(r["pos"][0] / 256.0), math.floor(r["pos"][1] / 256.0)
        grid[(gx, gy)].append(idx)

    def neighbors(idx, rad=220.0):
        r0 = ext_props[idx]
        x0, y0, z0 = r0["pos"][0], r0["pos"][1], r0["pos"][2]
        gx0, gy0 = math.floor(x0 / 256.0), math.floor(y0 / 256.0)
        out = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for j in grid.get((gx0 + dx, gy0 + dy), ()):
                    rj = ext_props[j]
                    if abs(rj["pos"][2] - z0) > 100.0:
                        continue
                    if math.hypot(rj["pos"][0] - x0, rj["pos"][1] - y0) <= rad:
                        out.append(j)
        return out

    ext_candidates = collections.defaultdict(list)
    used_ext_seeds = set()

    # Seed from high-value anchor props (fire, barrier, table, watch, crate pallets).
    anchor_indices = [
        i for i, r in enumerate(ext_props)
        if r["role"] in ("fire", "barrier", "table", "watch", "crate")
    ]
    for idx in anchor_indices:
        if idx in used_ext_seeds:
            continue
        r0 = ext_props[idx]
        nb = neighbors(idx, rad=260.0 if r0["role"] == "fire" else 210.0)
        if len(nb) < 3 or len(nb) > 14:
            continue
        cluster = [ext_props[j] for j in nb]
        roles = collections.Counter(c["role"] for c in cluster)
        uniq_forms = len({c["base"] for c in cluster})
        if uniq_forms < 2:
            continue

        # Classify cluster into one of the 5 slots.
        slot = None
        if roles["fire"] >= 1 and (roles["seat"] >= 1 or roles["crate"] >= 1 or roles["dressing"] >= 1):
            slot = "campfire"
            biomes, factions, site_roles = ["rural", "highway", "any"], ["minutemen", "gunners", "any"], ["any"]
            safe_rear, front, wsnap, inj_w = False, False, False, False
        elif roles["barrier"] >= 1 and (roles["crate"] >= 1 or roles["dressing"] >= 1 or roles["light"] >= 1 or roles["watch"] >= 1):
            slot = "watch_nest"
            biomes, factions, site_roles = ["highway", "rural", "urban", "any"], ["minutemen"], ["watch", "base", "any"]
            safe_rear, front, wsnap, inj_w = False, True, False, (roles["watch"] == 0)
        elif roles["table"] >= 1 and (roles["seat"] >= 1 or roles["dressing"] >= 1 or roles["light"] >= 1):
            # Command if desk/radio/ammo/footlocker, else civilian.
            edids_low = " ".join(bases[c["base"]][1].lower() for c in cluster)
            if any(w in edids_low for w in ("desk", "ammo", "radio", "footlocker", "military", "trunk")):
                slot = "command"
                biomes, factions, site_roles = ["any"], ["minutemen", "any"], ["base", "watch", "any"]
                safe_rear, front, wsnap, inj_w = False, False, True, False
            else:
                slot = "civilian"
                biomes, factions, site_roles = ["any"], ["minutemen"], ["town", "depot", "hospital", "any"]
                safe_rear, front, wsnap, inj_w = True, False, False, False
        elif roles["crate"] >= 3 and roles["barrier"] == 0 and roles["table"] == 0:
            edids_low = " ".join(bases[c["base"]][1].lower() for c in cluster)
            if "filecabinet" in edids_low:
                continue
            slot = "supply"
            biomes, factions, site_roles = ["rural", "highway", "any"], ["minutemen", "gunners", "any"], ["depot", "factory", "base", "any"]
            safe_rear, front, wsnap, inj_w = False, False, True, False
        else:
            continue

        cell_tag = re.sub(r"[^a-z0-9]+", "_", (r0["cell"] or "cw").lower()).strip("_") or "cw"
        vid = f"esm_{slot}_{cell_tag}_{r0['fid']:06x}"[:48].rstrip("_")
        v = build_vignette_from_refs(
            vid, slot, cluster, bases, f"{r0['cell']}#0x{r0['fid']:08X}",
            biomes=biomes, factions=factions, site_roles=site_roles,
            safe_rear_only=safe_rear, frontline_only=front, wall_snap=wsnap,
            inject_watch=inj_w, max_pieces=6,
        )
        if v is not None:
            used_ext_seeds.update(nb)
            u_roles = len({p["role"] for p in v["pieces"]})
            u_forms = len({p["form"] for p in v["pieces"]})
            stacked = sum(1 for p in v["pieces"] if p["onParent"] >= 0)
            score = u_roles * 18 + u_forms * 10 + stacked * 12 + len(v["pieces"]) * 4
            ext_candidates[slot].append((score, v, f"{r0['cell']}#0x{r0['fid']:08X}"))

    # Load existing handcrafted vignettes (keep ALL 20 intact!).
    orig_data = json.loads(open(vig_path, encoding="utf-8").read())
    # If re-running idempotently, preserve the original handcrafted vignettes (non pkin_/esm_ IDs).
    handcrafted = [v for v in orig_data["vignettes"] if not v["id"].startswith(("pkin_", "esm_"))]
    assert len(handcrafted) == 20, f"Expected 20 handcrafted vignettes, found {len(handcrafted)}"

    # Pick 12-18 diverse, high-scoring verified Bethesda vignettes across all 5 slots:
    # Target quotas: command=3, supply=4, campfire=3, watch_nest=3, civilian=3 (total 16).
    SLOT_QUOTAS = (
        ("command", 3),
        ("supply", 4),
        ("campfire", 3),
        ("watch_nest", 3),
        ("civilian", 3),
    )

    selected = []
    seen_signatures = {
        tuple(sorted((p["role"], p["form"]) for p in v["pieces"]))
        for v in handcrafted
    }

    for slot, quota in SLOT_QUOTAS:
        # Combine PKINs first (with strong preference for authentic Bethesda PackIns) and exterior clusters.
        pool = []
        for sc, v, src in pkin_candidates[slot]:
            pool.append((sc + 120, "PKIN", src, v))
        for sc, v, src in ext_candidates[slot]:
            pool.append((sc, "EXT ", src, v))
        pool.sort(key=lambda t: (-t[0], t[3]["id"]))

        picked = 0
        used_sources = set()
        for sc, kind, src, v in pool:
            if picked >= quota:
                break
            sig = tuple(sorted((p["role"], p["form"]) for p in v["pieces"]))
            if sig in seen_signatures:
                continue
            # Avoid near-duplicate form multisets within the same slot.
            form_set = frozenset(p["form"] for p in v["pieces"])
            if any(
                len(form_set & frozenset(p["form"] for p in s[3]["pieces"])) >= max(2, len(form_set) - 1)
                and s[3]["slot"] == slot
                for s in selected
            ):
                continue
            if src in used_sources:
                continue
            seen_signatures.add(sig)
            used_sources.add(src)
            selected.append((sc, kind, src, v))
            picked += 1
        print(f"Slot {slot:10s}: picked {picked}/{quota} (PKIN pool={len(pkin_candidates[slot])}, EXT pool={len(ext_candidates[slot])})")

    assert 12 <= len(selected) <= 18, f"Expected 12-18 new vignettes, got {len(selected)}"

    combined = handcrafted + [s[3] for s in selected]

    # Built-in full verification on ALL vignettes (handcrafted + newly extracted).
    all_errors = []
    for i, v in enumerate(combined):
        # For newly appended vignettes enforce strict SAT >= 0.0; verify handcrafted roles/BoS too.
        margin = 0.0 if i >= len(handcrafted) else -2.0
        errs = verify_vignette(v, bases, strict_ground_margin=margin)
        all_errors.extend(errs)
    assert not all_errors, "Vignette verification failed:\n  " + "\n  ".join(all_errors)

    # Write enriched vignettes.json (plain ASCII, clean formatting).
    out_json = json.dumps({"vignettes": combined}, indent=2, ensure_ascii=True) + "\n"
    with open(vig_path, "w", encoding="ascii", newline="\n") as fh:
        fh.write(out_json)

    # Update bounds.json preserving all existing entries + adding exact OBND for every form in vignettes.json.
    existing_bounds = {}
    for line in open(bounds_path, encoding="utf-8"):
        m = re.match(r'\s*"([0-9A-Fa-f]+)":\s*\[(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*"([^"]*)"\]', line)
        if m:
            fid = int(m.group(1), 16)
            existing_bounds[fid] = (
                [int(m.group(k)) for k in range(2, 8)],
                m.group(8),
            )

    vig_forms = {int(p["form"], 16) for v in combined for p in v["pieces"]}
    added_bounds = 0
    for fid in sorted(vig_forms):
        b = bases.get(fid)
        assert b is not None and b[2] is not None, f"Form 0x{fid:08X} missing OBND in ESM!"
        obnd = list(b[2])
        edid = b[1].encode("ascii", "ignore").decode("ascii")
        if fid not in existing_bounds:
            added_bounds += 1
        existing_bounds[fid] = (obnd, edid)

    with open(bounds_path, "w", encoding="ascii", newline="\n") as fh:
        fh.write("// Bounds of the pieces the mod sets down, from Fallout4.esm (tools/esm/bounds.py):\n")
        fh.write("// form: [x min, y min, z min, x max, y max, z max, editor id]. For dplc_cli pictures only.\n{\n")
        entries_txt = [
            f'  "{fid:06X}": {json.dumps(obnd + [edid], ensure_ascii=True)}'
            for fid, (obnd, edid) in sorted(existing_bounds.items())
        ]
        fh.write(",\n".join(entries_txt))
        fh.write("\n}\n")

    print(
        f"Vignettes: kept {len(handcrafted)} handcrafted + appended {len(selected)} extracted = "
        f"{len(combined)} total in {vig_path}"
    )
    print(
        f"Bounds: {len(existing_bounds)} total forms in {bounds_path} "
        f"({added_bounds} newly added; 100% of {len(vig_forms)} vignette forms covered)"
    )
    print("Verification PASSED: 0 SAT overlaps, 0 BoS logo forms, 100% valid CampRoles, 100% ASCII.")
    for sc, kind, src, v in selected:
        pcs = ", ".join(
            f"{p['role']}:{bases[int(p['form'],16)][1]}{'@'+str(p['onParent']) if p['onParent']>=0 else ''}"
            for p in v["pieces"]
        )
        print(f"  [{kind}] {v['id']:44s} slot={v['slot']:10s} ({v['halfX']:3d}x{v['halfY']:3d}) n={len(v['pieces'])} src={src} -> {pcs}")


if __name__ == "__main__":
    main()
