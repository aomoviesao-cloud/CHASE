#pragma once
// A camp laid out on the spot from what the place is like, the way soldiers would pitch it:
// its middle (the fire) on flat clear ground, with something solid between it and the enemy;
// tents and bedrolls on the far side of the fire from the enemy; watch posts on the high
// ground looking at the enemy, sandbags in front of them; the flag where it is seen. Every
// piece sits on the real ground (fitToGround) and touches nothing (obstacles from
// Fallout4.esm and the loaded references, the other pieces), and keeps off the roads.
// No set layout: the same rules give each place its own camp; the same place and order
// give the same camp each time.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

// One thing a kit offers for a role (balance.json campKits). The shape comes from the
// form's bounds (the DLL reads the game's; dplc_cli reads bounds.json).
struct CampItem {
    CampRole role = CampRole::Crate;
    std::uint32_t form = 0;
    double maxTilt = 0.0;  // 0: stands level (a tent, the fire)
    PieceShape shape;
    double raise = 0.0;    // set this far above the ground (a tower on its legs: its tier's z)
};

// What this camp has (from the sim: men, days held, supplies) and where.
struct CampOrder {
    Vec2 center;                         // the sector's point
    double z = 0.0;                      // a height near the ground there
    double reach = 1500.0;               // how far from center the camp may stand
    std::optional<double> enemyHeading;  // toward the enemy (game degrees), none when no front
    bool flag = true, fire = true;
    int tents = 0, beds = 0, crates = 0, watches = 0, barriers = 0, workers = 0;
    std::uint64_t seed = 0;              // the place (and stage): the same camp each visit
    int tables = 0, seats = 0, lights = 0, dressing = 0;
    double stage = 0.0;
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
    std::string why;              // when not ok
};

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
        if (const auto role = parseCampRole(e.role); role && e.form) out.push_back({*role, e.form, e.maxTilt, shapeOf(e.form)});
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
};

struct PostPlan {
    bool ok = false;
    Vec2 gatePos;
    double gateZ = 0.0, slide = 0.0, passage = 0.0, facing = 0.0;
    Vec2 core;
    std::vector<PlannedPiece> pieces;  // one per order piece, in order
    std::vector<CampPost> watches;
    std::vector<Vec2> guards;          // men's spots: the watch posts, both sides of the gate,
                                       // the fire; then the Brahmin's (by the camp)
    int missing = 0;
    std::string why;
};

PostPlan planPost(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const PostOrder& order, const std::vector<Footprint>& yards = {});

}  // namespace dplc
