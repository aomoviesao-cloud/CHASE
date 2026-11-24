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

enum class CampRole : std::uint8_t { Flag, Fire, Tent, Bed, Crate, Watch, Barrier, Work };
const char* campRoleName(CampRole r);
std::optional<CampRole> parseCampRole(std::string_view s);

// One thing a kit offers for a role (balance.json campKits). The shape comes from the
// form's bounds (the DLL reads the game's; dplc_cli reads bounds.json).
struct CampItem {
    CampRole role = CampRole::Crate;
    std::uint32_t form = 0;
    double maxTilt = 0.0;  // 0: stands level (a tent, the fire)
    PieceShape shape;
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
};

struct CampPiece {
    CampRole role = CampRole::Crate;
    std::uint32_t form = 0;
    PlannedPiece at;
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
template <class ShapeOf>
std::vector<CampItem> campItemsOf(const Balance::CampKit& kit, ShapeOf&& shapeOf) {
    std::vector<CampItem> out;
    for (const auto& e : kit.items)
        if (const auto role = parseCampRole(e.role); role && e.form) out.push_back({*role, e.form, e.maxTilt, shapeOf(e.form)});
    return out;
}

CampPlan planCamp(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const std::vector<CampItem>& kit, const CampOrder& order);

}  // namespace dplc
