#pragma once
// A camp laid out on the spot from what the place is like, the way soldiers would pitch it:
// its middle (the fire) on flat clear ground, with something solid between it and the enemy;
// tents and bedrolls on the far side of the fire from the enemy; watch posts on the high
// ground looking at the enemy, sandbags in front of them; the flag where it is seen. Every
// piece sits on the real ground (fitToGround) and touches nothing (obstacles from
// Fallout4.esm and the loaded references, the other pieces), and keeps off the roads.
// No set layout: the same rules give each place its own camp; the same place and order
// give the same camp each time.

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "dplc/camp_mind.hpp"
#include "dplc/placement.hpp"

namespace dplc {

// Barrier: sandbags and walls round a watch post or across a camp's front. Block: across a
// road (a checkpoint's block). Light, Seat (furniture markers), Decor: round the fire.
// WallFlag: a banner hung on a wall (a building's side, a tower), never standing alone.
// Table: command/work surface for stacked props. Dressing: small props (radios, ammo boxes, lanterns).
enum class CampRole : std::uint8_t {
    Flag, Fire, Tent, Bed, Crate, Watch, Barrier, Work, Block, Light, Seat, Decor, WallFlag, Table, Dressing
};
const char* campRoleName(CampRole r);
std::optional<CampRole> parseCampRole(std::string_view s);
// How far a piece of this role may lean with the ground (0: stands level).
double roleTilt(CampRole r);
// A checkpoint tier's piece by its role (Balance::postRoles; else by its shape: a furniture
// marker with no bounds is a seat, anything else decor).
CampRole postRoleOf(const Balance& b, std::uint32_t form, const PieceShape& shape);

// One rule for the flags of every camp and checkpoint, whoever's it is: few, and never two in one
// spot. Any two of a place's flags (its pole, the banners on walls, the guard hut's banner) stand
// at least this far from each other, centre to centre (1200: about 17 m), so a banner marks
// another side of the place than the pole. The pole stays; a banner with no free wall that far
// from the other flags is left out, and is not counted as missing.
inline constexpr double kFlagSpacing = 1200.0;
// How far from the place's middle (a checkpoint's gate too) a banner may hang and still be the
// place's own (1500: about 21 m; that much is needed to reach a wall far enough from the pole).
inline constexpr double kBannerReach = 1500.0;
inline bool isFlagRole(CampRole r) { return r == CampRole::Flag || r == CampRole::WallFlag; }
// The most the DLL moves a banner in or out to lie on the game's own wall: the plan leaves that
// much more room round it, so the spacing still holds once it hangs.
inline constexpr double kBannerShift = 120.0;
// p stands far enough from every one of these flags (and room more).
bool clearOfFlags(Vec2 p, const std::vector<Vec2>& flags, double room = 0.0);

// What the game says of the wall behind a banner: it hangs there, that is no wall for it, or the
// game cannot tell (the walls not loaded).
enum class BannerSpot { Hangs, NoWall, CannotTell };
struct HungBanner {
    BannerSpot spot = BannerSpot::NoWall;  // Hangs: at `at`; else left out
    bool asPlanned = false;                // on the wall it was planned for, not on a spare
    PlannedPiece at;
};
// The last word on a plan's banners once the game's own walls can be asked: each where it was
// planned, then those with no wall there on the first spare that has one, each at least
// kFlagSpacing from the flags that stand for certain (fixed: the poles, the hut's banner) and
// from every banner already hung. fit(i, at) asks the game about banner i at `at` and moves it
// onto the wall; the spacing is checked again after it. tried: how many spares were looked at.
std::vector<HungBanner> hangBanners(const std::vector<PlannedPiece>& planned, const std::vector<PlannedPiece>& spares,
                                    const std::vector<Vec2>& fixed,
                                    const std::function<BannerSpot(std::size_t, PlannedPiece&)>& fit,
                                    std::size_t* tried = nullptr);

// One thing a kit offers for a role (balance.json campKits). The shape comes from the
// form's bounds (the DLL reads the game's; dplc_cli reads bounds.json).
struct CampItem {
    CampRole role = CampRole::Crate;
    std::uint32_t form = 0;
    double maxTilt = 0.0;  // 0: stands level (a tent, the fire)
    PieceShape shape;
    double raise = 0.0;    // set this far above the ground (a tower on its legs: its tier's z)
    // a flavour of its role used only when the camp's brief asks for it ("barrel": a burning
    // barrel for the fire); "" the role's ordinary pieces
    std::string tag;
};

// Primary building entrance extracted from Fallout4.esm exterior load doors (anchors.json).
struct DoorAnchor {
    Vec2 pos;
    double z = 0.0;
    double facing = 0.0;  // outward normal heading (game degrees clockwise from north)
    std::string kind = "door";
};

// The insides of a place (interiors.json, tools/esm/interiors.py): its exterior load doors and
// the interior cells they lead to, each with the box round its references and the .nif files
// Bethesda combined its static rooms into (Meshes\PreCombined\<cell>_*_OC.nif).
struct InteriorDoor {
    Vec2 pos;              // outside, world coordinates
    double z = 0.0;
    double facing = 0.0;
    std::uint32_t cell = 0;
    Vec2 in;               // where one comes out inside (the cell's own coordinates)
    double inZ = 0.0;
};
struct InteriorCell {
    std::uint32_t form = 0;
    std::string edid;
    std::string name;
    double box[6] = {0, 0, 0, 0, 0, 0};  // x0 y0 z0 x1 y1 z1 of its references
    int pieces = 0;                       // its statics in the site's scene file (interiors/<site>.json)
};
struct SiteInteriors {
    std::vector<InteriorDoor> doors;
    std::vector<InteriorCell> cells;
    // its outside: the statics round it (in the scene file) and the game's terrain LOD blocks
    // round it (the land), the box round its own ground
    InteriorCell outside;
    std::vector<std::string> outsideLod;
    const InteriorCell* cell(std::uint32_t form) const {
        for (const auto& c : cells)
            if (c.form == form) return &c;
        return nullptr;
    }
};

// A site's pieces for its 3D view (data/DPLC/interiors/<site>.json, read when the view opens):
// each static as the game places it, its model's own .nif (not the precombined meshes: those hold
// only where the pieces go, the geometry is put together when the game loads the cell).
struct ScenePiece {
    std::uint32_t model = 0;          // index into SiteScene::models
    double x = 0, y = 0, z = 0;
    double rx = 0, ry = 0, rz = 0;    // radians, as the game stores them
    double scale = 1.0;
};
// Damage nothing can be laid over (heaps, rubble, broken walls) in a precombined mesh, in groups:
// marked on the 3D view as such (it cannot be cleared or covered).
struct StuckGroup {
    double x = 0, y = 0, z = 0;
    int pieces = 0;
};
struct SiteScene {
    std::vector<std::string> models;  // relative to Meshes\, as in the base records
    std::vector<ScenePiece> outside;
    std::vector<std::pair<std::uint32_t, std::vector<ScenePiece>>> cells;  // cell form, its pieces
    std::vector<StuckGroup> stuckOutside;
    std::vector<std::pair<std::uint32_t, std::vector<StuckGroup>>> stuckCells;
    const std::vector<StuckGroup>* stuck(std::uint32_t form) const {
        for (const auto& [f, g] : stuckCells)
            if (f == form) return &g;
        return nullptr;
    }
    const std::vector<ScenePiece>* cell(std::uint32_t form) const {
        for (const auto& [f, p] : cells)
            if (f == form) return &p;
        return nullptr;
    }
};

// Vanilla flag swap or hoist entry (flags.json).
struct FlagSwapEntry {
    std::uint32_t ref = 0;          // vanilla non-precombine ref FormID (0 if hoist-only)
    std::uint32_t origBase = 0;     // original tattered flag base FormID
    std::uint32_t cleanForm = 0x000F15C4;  // PrewarFlagpoleUSA01
    double x = 0.0, y = 0.0, z = 0.0;
    double rx = 0.0, ry = 0.0, rz = 0.0;   // degrees
    double scale = 1.0;
    std::string siteId;
    std::string zoneId;
    std::string cellEdid;
    std::uint32_t cellForm = 0;
    bool interior = false;
    bool swap = true;               // true: disable vanilla ref & place cleanForm; false: hoist-only
    // cover: a precombined flag (never touched) with ours laid over it (ref 0, coverOf names
    // the game's ref, for the log only); dress: our clean material swap goes on what we place.
    bool cover = false;
    bool dress = false;
    std::uint32_t coverOf = 0;
    // restore.json (2026-12-04): what kind of thing the crew puts back (RestoreKind in sim.hpp:
    // 0 flag by a statue, 1 boards, 2 lamp, 3 painting; -1 not a restored thing) and its turn
    // among the things of its kind at its site (set when the data is loaded). Shown once the
    // crew has put back more than restoreOrdinal of that kind there. minStage is no longer
    // used (it waited on the site's stage, which never grew for most places).
    int restoreKind = -1;
    int restoreOrdinal = -1;
    double minStage = 0.0;
};

// Interior camp placement anchor (interior_anchors.json).
struct InteriorCampAnchor {
    std::string id;
    std::string zoneId;
    std::string cellEdid;
    std::uint32_t cellForm = 0;
    std::uint32_t locationForm = 0;
    double x = 0.0, y = 0.0, z = 0.0;
    double heading = 0.0;
    double clearRadius = 180.0;
};

// One prop inside a reusable handcrafted micro-vignette (vignettes.json).
// onParent >= 0 stacks this piece cleanly onto pieces[onParent] using placeOnTop geometry.
struct VignettePiece {
    CampRole role = CampRole::Crate;
    std::uint32_t form = 0;
    double dx = 0.0, dy = 0.0, dz = 0.0;
    double yaw = 0.0;
    double jitter = 0.0;  // deterministic max yaw variation in degrees
    int onParent = -1;
    PieceShape shape;
};

struct VignetteDef {
    std::string id;
    std::string slot;  // "command", "supply", "campfire", "watch_nest", "civilian"
    std::vector<std::string> biomes;
    std::vector<std::string> factions;
    std::vector<std::string> siteRoles;
    int minStage = 0;
    bool safeRearOnly = false;
    bool frontlineOnly = false;
    double halfX = 80.0, halfY = 80.0;
    bool wallSnap = false;
    std::vector<VignettePiece> pieces;
};

struct VignetteLibrary {
    std::vector<VignetteDef> vignettes;
    bool empty() const { return vignettes.empty(); }
};

// Populates PieceShape bounds on every vignette piece from a form-bounds lookup.
template <class ShapeOf>
void populateVignetteShapes(VignetteLibrary& lib, ShapeOf&& shapeOf) {
    for (auto& v : lib.vignettes) {
        for (auto& p : v.pieces) {
            if (p.form) p.shape = shapeOf(p.form);
        }
    }
}

// What this camp has (from the sim: men, days held, supplies) and where.
struct CampOrder {
    Vec2 center;                         // the sector's point
    double z = 0.0;                      // a height near the ground there
    double reach = 1500.0;               // how far from center the camp may stand
    std::optional<double> enemyHeading;  // toward the enemy (game degrees), none when no front
    bool flag = true, fire = true;
    int banners = 1;                     // at most so many on walls besides the pole (kFlagSpacing)
    int tents = 0, beds = 0, crates = 0, watches = 0, barriers = 0, workers = 0;
    std::uint64_t seed = 0;              // the place (and stage): the same camp each visit
    int tables = 0, seats = 0, lights = 0, dressing = 0;
    double stage = 0.0;
    std::string biome;                   // "rural", "highway", "urban", "town" (optional)
    std::string siteRole;                // "hospital", "depot", "factory", "town", "watch", "base"
    std::string faction = "minutemen";   // camp owner faction for vignette selection
    bool safeRear = false;               // true: demilitarized civilian-forward rear composition
    std::optional<DoorAnchor> entrance;  // primary exterior load door if known (anchors.json)
    const VignetteLibrary* vignettes = nullptr;
    // Real walls (features.json, not world.bin's rough boxes): the camp sits with its back to
    // one (a corner better), not in the open middle of a street, and banners hang only on
    // them. Streets (features.json): the camp's middle keeps off them. None: as before.
    const std::vector<Footprint>* walls = nullptr;
    const std::vector<Footprint>* streets = nullptr;
    // The place's name (its lore: "Cambridge Police Station") and how Bethesda pitched its own
    // camps (camp_style.json): the camp's brief (camp_mind.hpp) is thought out from them, the
    // place round the camp's middle and the war. No style: the built-in numbers.
    std::string placeName;
    std::string siteId;  // the place's id (sites.json), for its lore (place_lore.json)
    const CampStyle* style = nullptr;
    bool think = true;  // false: no brief, laid out as before (to compare)
    // What the game says of the place (place_lore.json): its tags, where its people slept,
    // their things. insideShare: PlaceLoreLibrary::insideShare. None: read from the name.
    const PlaceLore* lore = nullptr;
    double insideShare = -1.0;
    // the Minutemen's standing (the Castle ours, how many settlements)
    bool castleHeld = false;
    int settlements = 0;
};

struct CampPiece {
    CampRole role = CampRole::Crate;
    std::uint32_t form = 0;
    PlannedPiece at;
    int index = -1;  // a checkpoint's: which piece of its tier
};

// Where a man stands watch, facing out.
struct CampPost {
    Vec2 pos;
    double z = 0.0, heading = 0.0;
};

struct CampPlan {
    bool ok = false;
    Vec2 core;           // the fire's spot, the camp's middle
    double coreZ = 0.0;
    double facing = 0.0; // the camp's front (toward the enemy)
    std::vector<CampPiece> pieces;
    std::vector<CampPost> watches;
    int wanted = 0, missing = 0;  // pieces asked for and left out (no ground for them)
    int flagsSpaced = 0;          // flags left out by kFlagSpacing (rightly: not missing)
    std::string why;              // when not ok
    CampBrief brief;              // how it was thought out (its reasons for the log)
    int bedsInside = 0;           // beds the men take inside (brief.sleepInside), not laid here
    // other places a banner could hang (nearest first), for one whose wall the game shows to be
    // none; each kFlagSpacing from the flags that stand for certain (not from the banner it is for)
    std::vector<PlannedPiece> wallSpares;
};

// The kit for a place: where the place's people left their own things (place_lore.json) for a
// role, those stand in for the kit's (the kit's tagged flavours, e.g. the burning barrel, stay).
// None: the kit as it is.
template <class ShapeOf>
std::vector<CampItem> campItemsForPlace(const Balance::CampKit& kit, const PlaceLore* lore, ShapeOf&& shapeOf) {
    std::vector<CampItem> out = campItemsOf(kit, shapeOf);
    if (!lore) return out;
    static const char* const roles[] = {"table", "crate", "seat", "light", "barrier", "bed"};
    for (const char* role : roles) {
        const auto* forms = lore->kitFor(role);
        const auto parsed = parseCampRole(role);
        if (!forms || !parsed) continue;
        double tilt = 0.0;
        for (const auto& it : out)
            if (it.role == *parsed) tilt = std::max(tilt, it.maxTilt);
        std::vector<CampItem> own;
        for (const std::uint32_t f : *forms) {
            const PieceShape s = shapeOf(f);
            if (s.halfX <= 0.0 || s.halfY <= 0.0) continue;  // no bounds known: not used
            own.push_back({*parsed, f, tilt, s, 0.0, ""});
        }
        if (own.empty()) continue;
        out.erase(std::remove_if(out.begin(), out.end(),
                                 [&](const CampItem& it) { return it.role == *parsed && it.tag.empty(); }),
                  out.end());
        out.insert(out.end(), own.begin(), own.end());
    }
    return out;
}

// A balance.json kit as items, each with its form's shape (the game's bounds in the DLL,
// bounds.json in dplc_cli); unknown roles are left out.
// A post's sleeping by its men, not its tier: a bedroll each (at most 8), a tent over
// every two (at most 3; none without beds), in the tier's own bed and tent forms (else
// bedForm / tentForm). An empty post (men 0) keeps no bed or tent.
std::vector<SetPiece> postLayoutForMen(const Balance& b, const std::vector<SetPiece>& layout, int men,
                                       std::uint32_t bedForm, std::uint32_t tentForm);

// A checkpoint tier's pieces as items with their roles and shapes.
template <class ShapeOf>
std::vector<CampItem> postItemsOf(const Balance& b, const std::vector<SetPiece>& layout, ShapeOf&& shapeOf) {
    std::vector<CampItem> out;
    for (const auto& p : layout) {
        const PieceShape s = shapeOf(p.form);
        const CampRole role = postRoleOf(b, p.form, s);
        out.push_back({role, p.form, roleTilt(role), s, std::max(0.0, p.z)});
    }
    return out;
}

template <class ShapeOf>
std::vector<CampItem> campItemsOf(const Balance::CampKit& kit, ShapeOf&& shapeOf) {
    std::vector<CampItem> out;
    for (const auto& e : kit.items)
        if (const auto role = parseCampRole(e.role); role && e.form)
            out.push_back({*role, e.form, e.maxTilt, shapeOf(e.form), 0.0, e.tag});
    return out;
}

// yards: other people's ground (the furniture and containers they use, round a friendly
// place's people): no camp piece within 150 of it.
CampPlan planCamp(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const std::vector<CampItem>& kit, const CampOrder& order, const std::vector<Footprint>& yards = {});

// A checkpoint laid out on the spot from its tier's own pieces (their look: biome, side),
// each by its role: the block across the road at the narrowest way near the asked point,
// in two staggered lines with a gap for our convoys (one line when few); the watch posts
// at the road's edge on the higher, covered side, looking down the road toward the enemy,
// walls round them; the flag by the gate; the men's camp (fire, tents, bedrolls, crates,
// seats, lights) on clear ground near the road, off other people's yards.
struct PostOrder {
    RoadSpot road;                       // the asphalt at the asked point, with its slides
    double z = 0.0;                      // the road's height there
    std::optional<double> enemyHeading;
    std::vector<CampItem> pieces;        // the tier's pieces in order, each with its role
    double gate = 280.0;                 // the gap left in the block
    std::uint64_t seed = 0;
    std::string biome;                   // "rural", "highway", "urban", "town"
    std::string faction = "minutemen";
    double stage = 0.0;
    bool safeRear = false;
    std::optional<DoorAnchor> entrance;
    const VignetteLibrary* vignettes = nullptr;
    const std::vector<Footprint>* walls = nullptr;    // as CampOrder
    const std::vector<Footprint>* streets = nullptr;
};

struct PostPlan {
    bool ok = false;
    Vec2 gatePos;
    double gateZ = 0.0, slide = 0.0, passage = 0.0, facing = 0.0;
    Vec2 core;
    std::vector<PlannedPiece> pieces;    // order pieces first, plus any extra vignette/hero pieces
    std::vector<std::uint32_t> pieceForms;  // parallel form IDs for pieces (same length as pieces)
    std::vector<CampPost> watches;
    std::vector<Vec2> guards;            // men's spots: the watch posts, both sides of the gate,
                                         // the fire; then the Brahmin's (by the camp)
    std::vector<PlannedPiece> wallSpares;  // as CampPlan
    int missing = 0;
    std::string why;
};

PostPlan planPost(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const PostOrder& order, const std::vector<Footprint>& yards = {});

}  // namespace dplc
