// World, 3D checkpoint set, roadside, site, foothold, node, loot, and supply food Papyrus natives.

#include "papyrus_internal.hpp"

#include "dplc/world.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <new>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dplc::plugin {

namespace {

constexpr std::int32_t kSiteBatch = 100;  // a Papyrus array holds at most 128

const CheckpointTier* TierAt(std::int32_t a_tier) {
    const auto& tiers = Runtime::Get().BalanceData().checkpointTiers;
    return a_tier >= 0 && static_cast<std::size_t>(a_tier) < tiers.size()
               ? &tiers[static_cast<std::size_t>(a_tier)]
               : nullptr;
}

const std::vector<SetPiece>* PiecesOf(std::int32_t a_tier, bool a_building) {
    const auto* t = TierAt(a_tier);
    return t ? (a_building ? &t->building : &t->built) : nullptr;
}

const std::vector<SetPiece>* PiecesOfFor(const Balance& a_balance, std::string_view a_biome, std::int32_t a_tier,
                                         bool a_building) {
    if (a_tier < 0) return nullptr;
    const Biome biome = parseBiome(a_biome);
    const auto* t = a_balance.tierForBiome(biomeName(biome), static_cast<std::size_t>(a_tier));
    return t ? (a_building ? &t->building : &t->built) : nullptr;
}

// 0 components, 1 scrap items, 2 counts.
std::vector<std::int32_t> TierColumn(std::int32_t a_tier, int a_column) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* t = TierAt(a_tier)) {
        for (const auto& m : t->materials) {
            out.push_back(static_cast<std::int32_t>(a_column == 0 ? m.component : a_column == 1 ? m.scrap : m.count));
        }
    }
    return out;
}

// Ours or an enemy faction's (CheckpointFaction tells which).
const Checkpoint* CheckpointAtNode(const RE::BSFixedString& a_node) {
    return Runtime::Get().Sim().postAt(a_node.c_str());
}

// A reference's footprint from its base object's bounds (OBND), scale and turn.
std::optional<Footprint> FootprintOf(RE::TESObjectREFR* a_ref) {
    auto* base = a_ref->GetObjectReference();
    if (!base) return std::nullopt;
    const auto& bd = base->boundData;
    const double scale = a_ref->refScale ? static_cast<double>(a_ref->refScale) / 100.0 : 1.0;
    const double heading = static_cast<double>(a_ref->data.angle.z) * 180.0 / 3.14159265358979323846;
    const double offX = static_cast<double>(bd.boundMin.x + bd.boundMax.x) * 0.5 * scale;
    const double offY = static_cast<double>(bd.boundMin.y + bd.boundMax.y) * 0.5 * scale;
    const Vec2 right = headingRight(heading);
    const Vec2 forward = headingForward(heading);
    Footprint f;
    f.center = {static_cast<double>(a_ref->data.location.x) + right.x * offX + forward.x * offY,
                static_cast<double>(a_ref->data.location.y) + right.y * offX + forward.y * offY};
    f.halfX = static_cast<double>(bd.boundMax.x - bd.boundMin.x) * 0.5 * scale;
    f.halfY = static_cast<double>(bd.boundMax.y - bd.boundMin.y) * 0.5 * scale;
    f.heading = heading;
    f.zMin = static_cast<double>(a_ref->data.location.z) + static_cast<double>(bd.boundMin.z) * scale;
    f.zMax = static_cast<double>(a_ref->data.location.z) + static_cast<double>(bd.boundMax.z) * scale;
    return f;
}

// What the game has loaded round a point that Fallout4.esm's data (world.bin,
// site_refs.json) does not: other mods' objects and workshop builds, as obstacles and road
// centre lines. Fallout4.esm's own references are skipped (the data has them, with their
// names, so trees count by the trunk). Main thread. Returns how many references it saw.
int ScanLoaded(Runtime& a_rt, Vec2 a_center, double a_z, float a_radius, std::vector<RoadSegment>& a_roads,
               std::vector<Footprint>& a_obstacles, bool a_skipClutter = false) {
    auto* tes = RE::TES::GetSingleton();
    if (!tes) return 0;
    int scanned = 0;
    const RE::NiPoint3 origin{static_cast<float>(a_center.x), static_cast<float>(a_center.y), static_cast<float>(a_z)};
    tes->ForEachReferenceInRange(origin, a_radius, [&](RE::TESObjectREFR* a_ref) {
        ++scanned;
        if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted() || a_ref->Is(RE::ENUM_FORM_ID::kACHR) ||
            (a_ref->GetFormID() >> 24) == 0 || (a_skipClutter && a_rt.SafeClutter().contains(a_ref->GetFormID()))) {
            return RE::BSContainer::ForEachResult::kContinue;
        }
        auto* base = a_ref->GetObjectReference();
        constexpr RE::ENUM_FORM_ID kSolid[] = {
            RE::ENUM_FORM_ID::kSTAT, RE::ENUM_FORM_ID::kSCOL, RE::ENUM_FORM_ID::kMSTT, RE::ENUM_FORM_ID::kFURN,
            RE::ENUM_FORM_ID::kCONT, RE::ENUM_FORM_ID::kTREE, RE::ENUM_FORM_ID::kDOOR, RE::ENUM_FORM_ID::kFLOR,
            RE::ENUM_FORM_ID::kTERM, RE::ENUM_FORM_ID::kACTI};
        if (!base || base->GetFormID() < 0x800 ||
            std::ranges::none_of(kSolid, [&](RE::ENUM_FORM_ID t) { return base->Is(t); })) {
            return RE::BSContainer::ForEachResult::kContinue;
        }
        auto f = FootprintOf(a_ref);
        if (!f) return RE::BSContainer::ForEachResult::kContinue;
        if (a_rt.IsRoadPiece(base->GetFormID())) {
            // Road kit pieces run along their own x axis through their origin.
            const auto& bd = base->boundData;
            const double scale = a_ref->refScale ? static_cast<double>(a_ref->refScale) / 100.0 : 1.0;
            const Vec2 o{static_cast<double>(a_ref->data.location.x), static_cast<double>(a_ref->data.location.y)};
            const Vec2 right = headingRight(f->heading);
            const double minX = static_cast<double>(bd.boundMin.x) * scale;
            const double maxX = static_cast<double>(bd.boundMax.x) * scale;
            const double halfW =
                std::min({std::abs(static_cast<double>(bd.boundMin.y)), std::abs(static_cast<double>(bd.boundMax.y)),
                          600.0}) *
                scale;
            a_roads.push_back({{o.x + right.x * minX, o.y + right.y * minX},
                               {o.x + right.x * maxX, o.y + right.y * maxX},
                               halfW, f->zMin, f->zMax});
        } else if (std::max(f->halfX, f->halfY) >= 20.0 && f->zMax - f->zMin >= 40.0) {
            if (base->Is(RE::ENUM_FORM_ID::kTREE)) {
                f->halfX = f->halfY = std::min({f->halfX, f->halfY, 48.0});  // the trunk
            }
            a_obstacles.push_back(*f);  // flat things (decals, curbs) and small clutter are walked over
        }
        return RE::BSContainer::ForEachResult::kContinue;
    });
    return scanned;
}

// A form's own footprint from its bounds (OBND).
PieceShape ShapeOfForm(std::uint32_t a_form) {
    PieceShape shape;
    auto* form = RE::TESForm::GetFormByID(a_form);
    if (auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr) {
        const auto& bd = obj->boundData;
        shape.halfX = std::max(8.0, static_cast<double>(bd.boundMax.x - bd.boundMin.x) * 0.5);
        shape.halfY = std::max(8.0, static_cast<double>(bd.boundMax.y - bd.boundMin.y) * 0.5);
        shape.offX = static_cast<double>(bd.boundMin.x + bd.boundMax.x) * 0.5;
        shape.offY = static_cast<double>(bd.boundMin.y + bd.boundMax.y) * 0.5;
        shape.height = std::max(16.0, static_cast<double>(bd.boundMax.z - bd.boundMin.z));
        shape.minZ = static_cast<double>(bd.boundMin.z);
        shape.maxZ = static_cast<double>(bd.boundMax.z);
    }
    return shape;
}

struct PlannedCheckpointResult {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double heading = 0.0;
    SetPlan plan;
    std::vector<std::uint32_t> forms;
};

// Shared checkpoint 3D planner used by both PlanCheckpointSet and PlanCheckpointSetForms (requires Runtime::Mutex).
std::optional<PlannedCheckpointResult> PlanCheckpointSetImpl(Runtime& a_rt, const char* a_node, std::int32_t a_tier,
                                                             bool a_building, bool a_log) {
    if (!a_rt.Loaded() || !a_node || a_tier < 0) return std::nullopt;
    const NodeIndex n = a_rt.Graph().find(a_node);
    if (n == kInvalidNode) return std::nullopt;

    const auto& node = a_rt.Graph().node(n);
    const auto& b = a_rt.BalanceData();
    const std::string_view biomeKey = biomeName(node.biome);
    const auto* kit = b.biomeKit(biomeKey);
    const auto* tierSpec = b.tierForBiome(biomeKey, static_cast<std::size_t>(a_tier));
    auto* tes = RE::TES::GetSingleton();
    if (!tierSpec || !tes) return std::nullopt;

    const auto& pieces = a_building ? tierSpec->building : tierSpec->built;
    const double layoutHalfWidth = (kit && kit->halfWidth > 0.0) ? kit->halfWidth : b.checkpointLayoutHalfWidth;
    const double hint = a_rt.Sim().siteHeading(n);

    // Every exterior cell within the scan must be loaded, or what stands there is
    // unknown: wait for a later check (Papyrus tries again on its next tick).
    if (!tes->interiorCell && tes->gridCells) {
        std::vector<std::pair<double, double>> loaded;
        const auto dim = tes->gridCells->dimension;
        for (std::uint32_t gx = 0; gx < dim; ++gx) {
            for (std::uint32_t gy = 0; gy < dim; ++gy) {
                if (auto* cell = tes->gridCells->GetCell(gx, gy); cell && cell->IsAttached()) {
                    if (auto* c = cell->GetCoordinates()) {
                        loaded.emplace_back(static_cast<double>(c->worldX), static_cast<double>(c->worldY));
                    }
                }
            }
        }
        for (double dx : {-1500.0, 0.0, 1500.0}) {
            for (double dy : {-1500.0, 0.0, 1500.0}) {
                const double px = node.pos.x + dx;
                const double py = node.pos.y + dy;
                const bool in = std::ranges::any_of(loaded, [&](const auto& c) {
                    return px >= c.first && px < c.first + 4096.0 && py >= c.second && py < c.second + 4096.0;
                });
                if (!in) return std::nullopt;
            }
        }
    }

    // Vanilla statics are mostly precombined and never loaded as references: what
    // Fallout4.esm has here comes from site_refs.json; the loaded references add
    // what other mods put there.
    std::vector<RoadSegment> roads;
    std::vector<Footprint> obstacles;
    std::size_t fromEsm = 0;
    std::vector<Footprint> yards;  // what other people use (furniture, containers): kept clear of
    const auto& world = a_rt.Ground().world;
    if (world) {
        // the whole map: posts added in play (roadside nodes) too
        for (const auto* o : world->obstaclesNear(node.pos, 3000.0)) {
            obstacles.push_back(o->shape);
            if (o->kind == ObstacleKind::Furniture || o->kind == ObstacleKind::Container) yards.push_back(o->shape);
        }
        roads = world->roadsNear(node.pos, 3000.0);
        fromEsm = obstacles.size();
    } else if (const auto* site = a_rt.SiteRefsOf(node.id)) {
        roads = site->roads;
        obstacles = site->obstacles;
        fromEsm = obstacles.size();
    }
    const int scanned = ScanLoaded(a_rt, node.pos, node.z, 3000.0f, roads, obstacles);

    RoadSpot spot = roadSpotNear(node.pos, node.z, roads, hint, 1500.0);
    const bool onRoad = spot.found;
    double planZ = node.z;
    if (onRoad) {
        double bestDist = 1500.0;
        for (const auto& seg : roads) {
            if (node.z < seg.zMin - 400.0 || node.z > seg.zMax + 400.0) continue;
            const double length = distance(seg.a, seg.b);
            if (length < 1.0) continue;
            const Vec2 axis{(seg.b.x - seg.a.x) / length, (seg.b.y - seg.a.y) / length};
            const double t =
                std::clamp((node.pos.x - seg.a.x) * axis.x + (node.pos.y - seg.a.y) * axis.y, 0.0, length);
            const Vec2 q{seg.a.x + axis.x * t, seg.a.y + axis.y * t};
            const double dist = distance(node.pos, q);
            if (dist <= bestDist) {
                bestDist = dist;
                planZ = seg.zMax;
            }
        }
    } else if (const auto* grid = a_rt.Ground().nodeGrid(node.id); grid && grid->hasPad) {
        // No road piece near: the flat, dry, clear pad found in Fallout4.esm (seen
        // 2026-11-21 at Neponset Park: the map marker floats 400 up, the set was built on
        // a roof and in the air).
        spot = {true, grid->pad, grid->padHeading, layoutHalfWidth};
        planZ = grid->padZ;
    } else {
        spot = {true, node.pos, hint, layoutHalfWidth};
        // from just above the land (a marker often floats over a roof)
        const auto& g = a_rt.Ground();
        if (const auto ground = g.at(node.pos, g.landAt(node.pos).value_or(node.z - 100.0) + 100.0)) planZ = *ground;
    }

    // Whatever covers the spot itself is ground the road runs on (a bridge deck, a lot).
    std::erase_if(obstacles, [&](const Footprint& f) { return contains(f, spot.pos) || contains(f, node.pos); });

    std::vector<SetPiece> layout = pieces;  // each slot's variant for this site
    for (std::size_t i = 0; i < layout.size(); ++i) {
        layout[i].form = layout[i].formAt(node.id, i);
    }
    // An enemy post: the faction's own look (its barriers, no Minutemen flag).
    const Checkpoint* owner = a_rt.Sim().postAt(node.id);
    if (const auto* set = owner && !owner->faction.empty() ? b.checkpointFaction(owner->faction) : nullptr) {
        for (auto& p : layout) {
            for (const auto& [from, to] : set->swaps) {
                if (p.form == from) p.form = to;
            }
        }
    }
    std::erase_if(layout, [](const SetPiece& p) { return p.form == 0; });
    // Its sleeping follows its men (a bedroll each, a tent over two), not its tier; an
    // empty post (mothballed, or taken and not yet manned) has none.
    if (owner && !a_building) {
        const int men = (owner->unclaimed || owner->mothballed) ? 0 : static_cast<int>(std::lround(owner->troops));
        layout = postLayoutForMen(b, layout, men, 0xD75BC, 0x64130);
    }

    std::vector<PieceShape> shapes;
    shapes.reserve(layout.size());
    for (const auto& p : layout) shapes.push_back(ShapeOfForm(p.form));

    std::vector<Vec2> spots = (kit && !kit->guardSpots.empty()) ? kit->guardSpots : b.checkpointGuardSpots;
    spots.push_back(kit ? kit->brahminSpot : b.checkpointBrahminSpot);

    PlannedCheckpointResult res;
    res.x = spot.pos.x;
    res.y = spot.pos.y;
    res.z = planZ;
    res.heading = spot.heading;
    if (world) {
        // Laid out by roles from the tier's own pieces (camp.hpp): the block at the choke, the
        // watch posts at the road's edge, the men's camp off other people's yards.
        PostOrder po;
        po.road = spot;
        po.z = planZ;
        po.enemyHeading = owner && !owner->faction.empty() ? a_rt.Sim().ourHeadingOf(spot.pos)
                                                           : a_rt.Sim().frontHeadingOf(spot.pos);
        po.pieces = postItemsOf(b, layout, [](std::uint32_t f) { return ShapeOfForm(f); });
        std::uint64_t seed = 1469598103934665603ull;
        for (char c : node.id) seed = (seed ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        po.seed = seed ^ (static_cast<std::uint64_t>(a_tier) << 8) ^ (a_building ? 1ull : 0ull);
        const auto friendly = a_rt.Sim().yardsNear(spot.pos, 3000.0);
        yards.insert(yards.end(), friendly.begin(), friendly.end());
        const PostPlan pp = planPost(a_rt.Ground(), obstacles, roads, po, yards);
        res.x = pp.gatePos.x;
        res.y = pp.gatePos.y;
        res.z = pp.gateZ;
        res.heading = pp.facing;
        res.plan.grounded = true;
        res.plan.slide = pp.slide;
        res.plan.passage = pp.passage;
        res.plan.pieces = pp.pieces;
        res.plan.guards = pp.guards;
    } else {
        res.plan = planCheckpointSet(spot, planZ, layout, shapes, obstacles, spots, layoutHalfWidth, nullptr);
    }
    res.forms.reserve(layout.size());
    for (const auto& p : layout) res.forms.push_back(p.form);

    if (a_log) {
        int left = 0;
        for (const auto& p : res.plan.pieces) {
            left += p.placed ? 0 : 1;
        }
        Log("Set plan " + std::string(a_node) + " (" + std::string(biomeKey) + "): " + std::to_string(scanned) +
            " refs loaded, " + std::to_string(roads.size()) + " road lines, " + std::to_string(fromEsm) + " + " +
            std::to_string(obstacles.size() - std::min(obstacles.size(), fromEsm)) + " obstacles (esm + loaded); " +
            (onRoad ? "road at " + std::to_string(static_cast<int>(spot.pos.x)) + ", " +
                          std::to_string(static_cast<int>(spot.pos.y)) + " z " +
                          std::to_string(static_cast<int>(planZ)) + " heading " +
                          std::to_string(static_cast<int>(spot.heading)) + " half width " +
                          std::to_string(static_cast<int>(spot.halfWidth))
                    : "no road piece within 1500, " +
                          std::string(a_rt.Ground().nodeGrid(node.id) && a_rt.Ground().nodeGrid(node.id)->hasPad
                                          ? "pad"
                                          : "node") +
                          " at " + std::to_string(static_cast<int>(spot.pos.x)) + ", " +
                          std::to_string(static_cast<int>(spot.pos.y)) + " z " + std::to_string(static_cast<int>(planZ)) +
                          " (marker z " + std::to_string(static_cast<int>(node.z)) + ")") +
            "; " + (res.plan.mirrored ? "left" : "right") + " side, slid " +
            std::to_string(static_cast<int>(res.plan.slide)) + ", way across " +
            std::to_string(static_cast<int>(res.plan.passage)) + (res.plan.grounded ? ", on the ground" : "") + ", " +
            std::to_string(left) + " pieces left out");
    }
    return res;
}

std::vector<NodeIndex> Destinations(Runtime& a_rt, const char* a_origin) {
    const auto& g = a_rt.Graph();
    auto list = g.destinationsFrom(g.find(a_origin));
    if (*a_origin && a_rt.Loaded()) {
        const auto& owned = a_rt.Sim().ownedSettlements();
        std::erase_if(list, [&](NodeIndex n) {
            return a_rt.Sim().isOccupied(n) ||
                   (!owned.empty() && std::find(owned.begin(), owned.end(), n) == owned.end());
        });
    }
    return list;
}

// a_loc is a_parent or inside it (walks the parent chain; Papyrus' IsChild is
// ambiguous about its direction).
bool Within(const RE::BGSLocation* a_loc, const RE::BGSLocation* a_parent) {
    if (!a_loc || !a_parent) return false;
    int depth = 0;
    for (const auto* l = a_loc; l && depth < 32; l = l->parentLoc, ++depth) {
        if (l == a_parent) return true;
    }
    return false;
}

bool LocationMatches(const std::string& a_locStr, const RE::BGSLocation* a_loc) {
    if (a_locStr.empty() || !a_loc) return false;
    auto* form = ResolveFormString(a_locStr);
    const auto* target = form ? form->As<RE::BGSLocation>() : nullptr;
    return target && Within(a_loc, target);
}

struct SupplyFoodKeywords {
    std::array<RE::BGSKeyword*, 4> accept{};
    std::array<RE::BGSKeyword*, 5> reject{};
};

SupplyFoodKeywords GetSupplyFoodKeywords() {
    static std::mutex mutex;
    static bool loaded = false;
    static SupplyFoodKeywords cached;
    std::scoped_lock lock(mutex);
    if (!loaded) {
        if (auto* handler = RE::TESDataHandler::GetSingleton();
            handler && handler->LookupModByName("Fallout4.esm") != nullptr) {
            constexpr std::array<RE::TESFormID, 4> kAcceptIds{
                0x00055ECC,  // ObjectTypeFood
                0x000F4AED,  // ObjectTypeWater
                0x000F4AEC,  // ObjectTypeDrink
                0x00249F30,  // ObjectTypeNukaCola
            };
            constexpr std::array<RE::TESFormID, 5> kRejectIds{
                0x00249F52,  // HC_IgnoreAsFood
                0x000F4AE7,  // ObjectTypeChem
                0x000F4AEB,  // ObjectTypeStimpak
                0x0006FA1B,  // ChemTypeRadaway
                0x000842A1,  // ChemTypeStealthBoy
            };
            for (std::size_t i = 0; i < kAcceptIds.size(); ++i) {
                cached.accept[i] = handler->LookupForm<RE::BGSKeyword>(kAcceptIds[i], "Fallout4.esm");
            }
            for (std::size_t i = 0; i < kRejectIds.size(); ++i) {
                cached.reject[i] = handler->LookupForm<RE::BGSKeyword>(kRejectIds[i], "Fallout4.esm");
            }
            loaded = true;
        }
    }
    return cached;
}

bool IsSupplyFoodForm(RE::TESForm* a_form) {
    if (!a_form || !a_form->Is(RE::ENUM_FORM_ID::kALCH)) return false;
    const auto* kwForm = a_form->As<RE::BGSKeywordForm>();
    if (!kwForm) return false;
    const SupplyFoodKeywords kws = GetSupplyFoodKeywords();
    for (const auto* kw : kws.reject) {
        if (kw && kwForm->HasKeyword(kw)) return false;
    }
    for (const auto* kw : kws.accept) {
        if (kw && kwForm->HasKeyword(kw)) return true;
    }
    return false;
}

// ------------------------------------------------------------- checkpoints, roadside, sites

std::int32_t AddCheckpoint(std::monostate, RE::BSFixedString a_node, float a_strength, float a_troops) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().addCheckpoint(a_node.c_str(), a_strength, a_troops);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

std::int32_t SiteTier(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().siteTier(a_node.c_str()) : -1;
}

RE::BSFixedString TierName(std::monostate, std::int32_t a_tier) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* t = TierAt(a_tier);
    return t ? t->name.c_str() : "";
}

std::int32_t TierTroops(std::monostate, std::int32_t a_tier) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* t = TierAt(a_tier);
    return t ? t->troops : 0;
}

std::vector<std::int32_t> TierComponents(std::monostate, std::int32_t a_tier) { return TierColumn(a_tier, 0); }
std::vector<std::int32_t> TierScraps(std::monostate, std::int32_t a_tier) { return TierColumn(a_tier, 1); }
std::vector<std::int32_t> TierCounts(std::monostate, std::int32_t a_tier) { return TierColumn(a_tier, 2); }

std::int32_t TierCount(std::monostate) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    return static_cast<std::int32_t>(Runtime::Get().BalanceData().checkpointTiers.size());
}

std::vector<RE::BSFixedString> PreviewRoadsideSite(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {"0", "0", "", "Too far from a road."};
    const auto r = rt.Sim().previewRoadside({a_x, a_y});
    return {r.valid ? "1" : "0", !r.existingNode.empty() ? "1" : "0", r.existingNode.c_str(),
            r.valid ? "" : "Too far from a road."};
}

bool RollbackRoadside(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool ok = rt.Sim().rollbackRoadside(a_node.c_str());
    if (ok) InvalidateMapCaches();
    return ok;
}

RE::BSFixedString RoadsideSite(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const std::size_t prevNodes = rt.Graph().nodeCount();
    const std::string id = rt.Sim().roadsideSite({a_x, a_y});
    const NodeIndex idx = !id.empty() ? rt.Graph().find(id) : kInvalidNode;
    if (idx != kInvalidNode && rt.Graph().node(idx).roadside) {
        Log("Roadside site: " + id);
    }
    if (rt.Graph().nodeCount() > prevNodes) {
        InvalidateMapCaches();
    }
    return id.c_str();
}

RE::BSFixedString SiteBiome(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_id.c_str());
    if (n != kInvalidNode) return biomeName(rt.Graph().node(n).biome);
    if (rt.Loaded()) {
        if (const Site* s = rt.Sim().site(a_id.c_str())) {
            return biomeName(s->biome);
        }
    }
    return "rural";
}

std::vector<RE::BSFixedString> SitesNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().sitesNear({a_x, a_y}, a_radius)) out.emplace_back(id.c_str());
    return out;
}

// [x, y, z, role, stage, owner: 0 nobody, 1 us, 2 an enemy], empty if unknown.
std::vector<float> SiteInfo(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    if (!s) return {};
    const float owner = s->owner.empty() ? 0.0f : s->owner == "us" ? 1.0f : 2.0f;
    return {static_cast<float>(s->pos.x), static_cast<float>(s->pos.y), static_cast<float>(s->z),
            static_cast<float>(static_cast<std::uint8_t>(s->role)), static_cast<float>(s->stage), owner};
}

RE::BSFixedString SiteName(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    return s ? s->name.c_str() : "";
}

RE::BSFixedString SiteOwner(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    return s ? s->owner.c_str() : "";
}

std::int32_t SiteLocationNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto& g = rt.Graph();
    for (const auto& id : rt.Sim().sitesNear({a_x, a_y}, a_radius)) {
        const Site* s = rt.Sim().site(id);
        if (!s || s->location.empty()) continue;
        const NodeIndex n = g.nearestNode(s->pos, NodeKind::Settlement);
        if (n != kInvalidNode && distance(g.node(n).pos, s->pos) <= 2000.0) continue;  // a settlement's own marker
        std::string file;
        std::uint32_t formId = 0;
        if (ParseFormString(s->location, file, formId) && _stricmp(file.c_str(), "Fallout4.esm") == 0) {
            return static_cast<std::int32_t>(formId);
        }
    }
    return 0;
}

std::int32_t AddCaptives(std::monostate, float a_x, float a_y, float a_count) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const int zone = rt.Sim().addCaptives({a_x, a_y}, a_count);
    Log("Captives: " + std::to_string(static_cast<int>(a_count)) + " to sector " + std::to_string(zone));
    return zone;
}

float CaptivesIn(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().captivesIn(a_zone)) : 0.0f;
}

// The hand-made layout for a site: [form, x, y, rot] repeated; empty = automatic.
std::vector<float> SitePieces(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<float> out;
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    if (!s) return out;
    out.reserve(s->pieces.size() * 4);
    for (const auto& p : s->pieces) {
        out.push_back(static_cast<float>(p.form));
        out.push_back(p.x);
        out.push_back(p.y);
        out.push_back(p.rot);
    }
    return out;
}

// Lossless exact FormIDs matching SitePieces(a_id).
std::vector<std::int32_t> SitePieceForms(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    if (!s) return out;
    out.reserve(s->pieces.size());
    for (const auto& p : s->pieces) out.push_back(static_cast<std::int32_t>(p.form));
    return out;
}

float CheckpointBuildHours(std::monostate) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    return static_cast<float>(Runtime::Get().BalanceData().checkpointBuildHours);
}

RE::BSFixedString NearestCheckpoint(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const Checkpoint* cp = rt.Sim().checkpointNear({a_x, a_y}, a_radius);
    return cp ? rt.Graph().node(cp->node).id.c_str() : "";
}

// 0 none, 1 being built, 2 manned, 3 mothballed.
std::int32_t CheckpointStage(std::monostate, RE::BSFixedString a_node) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const Checkpoint* cp = Runtime::Get().Loaded() ? CheckpointAtNode(a_node) : nullptr;
    return !cp ? 0 : cp->building ? 1 : (cp->mothballed || cp->unclaimed) ? 3 : 2;  // taken empty: stands empty
}

// A post we took empty: [1 empty / 0 not, hours until they come back for it, men on the way,
// hours until they arrive (0 none sent), men it needs]; empty when it is not ours.
std::vector<float> PostClaim(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Checkpoint* cp = rt.Loaded() ? rt.Sim().ourPostAt(a_node.c_str()) : nullptr;
    if (!cp) return {};
    const auto& b = rt.BalanceData();
    const double now = rt.Sim().now();
    const double need = b.checkpointTiers.empty() ? 2.0 : b.checkpointTiers[b.tierOfStrength(cp->strength)].troops;
    return {cp->unclaimed ? 1.0f : 0.0f, static_cast<float>(std::max(0.0, cp->retakeAt - now)),
            static_cast<float>(cp->menComing), static_cast<float>(cp->menAt > 0.0 ? std::max(0.0, cp->menAt - now) : 0.0),
            static_cast<float>(need)};
}

RE::BSFixedString PostLostTo(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Checkpoint* cp = rt.Loaded() ? rt.Sim().ourPostAt(a_node.c_str()) : nullptr;
    return cp ? cp->lostTo.c_str() : "";
}

// Sends men to a post we took empty: hours until they arrive; -1 not empty / already sent,
// -2 nobody in the reserve.
float SendMenToPost(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().sendMenToPost(a_node.c_str())) : -1.0f;
}

std::int32_t CheckpointTroopsAt(std::monostate, RE::BSFixedString a_node) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const Checkpoint* cp = Runtime::Get().Loaded() ? CheckpointAtNode(a_node) : nullptr;
    return cp ? static_cast<std::int32_t>(std::lround(cp->troops)) : 0;
}

std::int32_t CheckpointTierAt(std::monostate, RE::BSFixedString a_node) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const Checkpoint* cp = Runtime::Get().Loaded() ? CheckpointAtNode(a_node) : nullptr;
    return cp ? static_cast<std::int32_t>(Runtime::Get().BalanceData().tierOfStrength(cp->strength)) : -1;
}

float NodeHeading(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().siteHeading(rt.Graph().find(a_node.c_str()))) : 0.0f;
}

std::vector<std::int32_t> SetPieceForms(std::monostate, std::int32_t a_tier, bool a_building) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* pieces = PiecesOf(a_tier, a_building)) {
        out.reserve(pieces->size());
        for (const auto& p : *pieces) out.push_back(static_cast<std::int32_t>(p.form));
    }
    return out;
}

// x, y, rot, z for each piece, flattened.
std::vector<float> SetPieceOffsets(std::monostate, std::int32_t a_tier, bool a_building) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<float> out;
    if (const auto* pieces = PiecesOf(a_tier, a_building)) {
        out.reserve(pieces->size() * 4);
        for (const auto& p : *pieces) {
            out.push_back(static_cast<float>(p.x));
            out.push_back(static_cast<float>(p.y));
            out.push_back(static_cast<float>(p.rot));
            out.push_back(static_cast<float>(p.z));
        }
    }
    return out;
}

std::vector<std::int32_t> SetPieceFormsFor(std::monostate, RE::BSFixedString a_biome, std::int32_t a_tier,
                                           bool a_building) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* pieces = PiecesOfFor(Runtime::Get().BalanceData(), a_biome.c_str(), a_tier, a_building)) {
        out.reserve(pieces->size());
        for (const auto& p : *pieces) out.push_back(static_cast<std::int32_t>(p.form));
    }
    return out;
}

std::vector<float> SetPieceOffsetsFor(std::monostate, RE::BSFixedString a_biome, std::int32_t a_tier, bool a_building) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<float> out;
    if (const auto* pieces = PiecesOfFor(Runtime::Get().BalanceData(), a_biome.c_str(), a_tier, a_building)) {
        out.reserve(pieces->size() * 4);
        for (const auto& p : *pieces) {
            out.push_back(static_cast<float>(p.x));
            out.push_back(static_cast<float>(p.y));
            out.push_back(static_cast<float>(p.rot));
            out.push_back(static_cast<float>(p.z));
        }
    }
    return out;
}

// [spawn range, despawn range]
std::vector<float> CheckpointSetRanges(std::monostate) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto& b = Runtime::Get().BalanceData();
    return {static_cast<float>(b.checkpointSpawnRange), static_cast<float>(b.checkpointDespawnRange)};
}

// The soldiers of a post: ours ("") or the faction's (balance.json checkpointFactions).
std::int32_t CheckpointSoldier(std::monostate, RE::BSFixedString a_faction) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto& b = Runtime::Get().BalanceData();
    const auto* set = a_faction.empty() ? nullptr : b.checkpointFaction(a_faction.c_str());
    return static_cast<std::int32_t>(set && set->soldier ? set->soldier : b.checkpointSoldier);
}

// Main thread (bound non-threadsafe): walks loaded cells and refs.
// The last plan, for PlanCheckpointSetForms right after (the plan scans every reference
// within 3000 and was made twice per set: half of a 6 s tick, seen 2026-11-21).
struct CachedPlan {
    std::string node;
    std::int32_t tier = -1;
    bool building = false;
    PlannedCheckpointResult res;
};
std::optional<CachedPlan> g_lastPlan;

std::vector<float> PlanCheckpointSet(std::monostate, RE::BSFixedString a_node, std::int32_t a_tier, bool a_building) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto res = PlanCheckpointSetImpl(rt, a_node.c_str(), a_tier, a_building, true);
    g_lastPlan.reset();
    if (!res) return {};
    g_lastPlan = CachedPlan{a_node.c_str(), a_tier, a_building, *res};

    // [x, y, z, heading, mirrored, pieces, spots, 1 when the pieces' z and lean are on the
    // real ground]; then each guard/Brahmin spot [x, y]. Individual pieces are read via
    // CheckpointSetPiece(i) so this array stays well below the 128-element Papyrus cap.
    const std::size_t pieceCount = std::min(res->plan.pieces.size(), res->forms.size());
    std::vector<float> out{static_cast<float>(res->x),
                           static_cast<float>(res->y),
                           static_cast<float>(res->z),
                           static_cast<float>(res->heading),
                           res->plan.mirrored ? 1.0f : 0.0f,
                           static_cast<float>(pieceCount),
                           static_cast<float>(res->plan.guards.size()),
                           res->plan.grounded ? 1.0f : 0.0f};
    out.reserve(8 + res->plan.guards.size() * 2);
    for (const auto& g : res->plan.guards) {
        out.insert(out.end(), {static_cast<float>(g.x), static_cast<float>(g.y)});
    }
    return out;
}

// One piece of the last checkpoint set (PlanCheckpointSet): [placed, x, y, heading, form,
// z (on the ground, else a raise over the road), game angle X, game angle Y]; empty past
// the end.
std::vector<float> CheckpointSetPiece(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!g_lastPlan || a_index < 0) return {};
    const auto& res = g_lastPlan->res;
    const std::size_t pieceCount = std::min(res.plan.pieces.size(), res.forms.size());
    const auto idx = static_cast<std::size_t>(a_index);
    if (idx >= pieceCount) return {};
    const auto& b = rt.BalanceData();
    const auto& p = res.plan.pieces[idx];
    return {p.placed ? 1.0f : 0.0f,
            static_cast<float>(p.pos.x),
            static_cast<float>(p.pos.y),
            static_cast<float>(p.heading),
            static_cast<float>(res.forms[idx]),
            static_cast<float>(p.z),
            static_cast<float>(b.pieceTiltSignX * p.pitch),
            static_cast<float>(b.pieceTiltSignY * p.roll)};
}

// Where a reference stands and the real ground there (ground.json, from just above it),
// in one call: [x, y, z, ground or -1000000 when unknown: indoors, another worldspace, off
// the grids, under water]. Runs on the main thread (bound false); replaces six Papyrus
// calls per placed thing, each waiting for a frame.
std::vector<float> RefSpot(std::monostate, RE::TESObjectREFR* a_ref) {
    constexpr float kUnknown = -1000000.0f;
    if (!a_ref) return {};
    const auto& p = a_ref->data.location;
    // [4]: 1 when it stands on a known surface now (the land or a floor within 60): a
    // street laid over the land is ground, not a roof (seen 2026-11-21: men set from below
    // the street were put back under it)
    std::vector<float> out{p.x, p.y, p.z, kUnknown, 0.0f};
    const auto* cell = a_ref->GetParentCell();
    if (!cell || !cell->IsExterior() || !cell->worldSpace || cell->worldSpace->GetFormID() != 0x3C) return out;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& ground = rt.Ground();
    const Vec2 at{static_cast<double>(p.x), static_cast<double>(p.y)};
    if (const auto on = ground.onSurface(at, static_cast<double>(p.z), 60.0); on && *on) out[4] = 1.0f;
    const auto g = ground.at(at, static_cast<double>(p.z));
    if (!g) return out;
    if (const auto water = ground.waterAt(at); water && *g < *water + 10.0) return out;
    out[3] = static_cast<float>(*g);
    return out;
}

// Clear outdoor ground offsets [dx0, dy0, dx1, dy1, ...] round a_center for a spawned group:
// keeps fighters out of buildings and water before Ground.Settle snaps them to the navmesh.
// Empty when outside the Commonwealth exterior or world.bin is not loaded.
std::vector<float> SpawnSpots(std::monostate, RE::TESObjectREFR* a_center, std::int32_t a_count, float a_side,
                              float a_min, float a_max) {
    if (!a_center || a_count <= 0) return {};
    const auto* cell = a_center->GetParentCell();
    if (!cell || !cell->IsExterior() || !cell->worldSpace || cell->worldSpace->GetFormID() != 0x3C) return {};
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& ground = rt.Ground();
    if (!ground.world || ground.world->empty()) return {};

    const std::int32_t count = std::min<std::int32_t>(a_count, 64);  // 2 floats each <= 128 Papyrus array cap
    const double cx = static_cast<double>(a_center->data.location.x);
    const double cy = static_cast<double>(a_center->data.location.y);
    const double cz = static_cast<double>(a_center->data.location.z);
    const double minD = std::max(0.0, static_cast<double>(a_min));
    const double maxD = std::max(minD, static_cast<double>(a_max));

    const auto now = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    std::mt19937_64 rng(now ^ (static_cast<std::uint64_t>(a_center->GetFormID()) * 0x9E3779B97F4A7C15ull));
    std::uniform_real_distribution<double> angleDist(a_side < 360.0f ? static_cast<double>(a_side) - 40.0 : 0.0,
                                                     a_side < 360.0f ? static_cast<double>(a_side) + 40.0 : 360.0);
    std::uniform_real_distribution<double> radiusDist(minD, maxD);

    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(count) * 2);
    for (std::int32_t k = 0; k < count; ++k) {
        double bestDx = 0.0, bestDy = 0.0;
        bool hasDry = false;
        double dryDx = 0.0, dryDy = 0.0;
        bool picked = false;
        for (int tries = 0; tries < 24; ++tries) {
            const double ang = angleDist(rng);
            const double dist = radiusDist(rng);
            const Vec2 dir = headingForward(ang);
            const double dx = dir.x * dist;
            const double dy = dir.y * dist;
            const Vec2 cand{cx + dx, cy + dy};
            if (tries == 0) {
                bestDx = dx;
                bestDy = dy;
            }
            if (ground.world->clearSpot(cand, cz).has_value()) {
                bestDx = dx;
                bestDy = dy;
                picked = true;
                break;
            }
            if (!hasDry) {
                if (const auto g = ground.world->groundAt(cand, cz)) {
                    const auto w = ground.world->waterAt(cand);
                    if (!w || *g >= *w + 10.0) {
                        hasDry = true;
                        dryDx = dx;
                        dryDy = dy;
                    }
                }
            }
        }
        if (!picked && hasDry) {
            bestDx = dryDx;
            bestDy = dryDy;
        }
        out.push_back(static_cast<float>(bestDx));
        out.push_back(static_cast<float>(bestDy));
    }
    return out;
}

// A form id written as text ("0016997F", "0x0016997F", or decimal with a leading "#"):
// the console hands 0x... numbers to cgf as 0. 0 if unreadable.
std::int32_t ParseFormId(std::monostate, RE::BSFixedString a_text) {
    std::string s = a_text.c_str();
    int base = 16;
    if (!s.empty() && s[0] == '#') {
        s.erase(0, 1);
        base = 10;
    } else if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s.erase(0, 2);
    }
    try {
        std::size_t used = 0;
        const unsigned long v = std::stoul(s, &used, base);
        return used == s.size() ? static_cast<std::int32_t>(v) : 0;
    } catch (...) {
        return 0;
    }
}

// The real ground at x, y in the Commonwealth (ground.json: dropped from just above z), or
// -1000000 when not known: off the data's grids, or under water (there the navmesh
// decides, as before). The caller checks it is outdoors in the Commonwealth. Reads only
// the data (no game objects): bound thread-safe, no wait for a frame.
float GroundAt(std::monostate, float a_x, float a_y, float a_z) {
    constexpr float kUnknown = -1000000.0f;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& ground = rt.Ground();
    const Vec2 p{static_cast<double>(a_x), static_cast<double>(a_y)};
    const auto g = ground.at(p, static_cast<double>(a_z));
    if (!g) return kUnknown;
    if (const auto water = ground.waterAt(p); water && *g < *water + 10.0) return kUnknown;
    return static_cast<float>(*g);
}

// Main thread (bound non-threadsafe): returns lossless 32-bit FormIDs matching PlanCheckpointSet.
std::vector<std::int32_t> PlanCheckpointSetForms(std::monostate, RE::BSFixedString a_node, std::int32_t a_tier,
                                                 bool a_building) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::optional<PlannedCheckpointResult> res;
    if (g_lastPlan && g_lastPlan->node == a_node.c_str() && g_lastPlan->tier == a_tier && g_lastPlan->building == a_building)
        res = g_lastPlan->res;  // the plan just made
    else
        res = PlanCheckpointSetImpl(rt, a_node.c_str(), a_tier, a_building, false);
    if (!res) return {};
    const std::size_t pieceCount = std::min(res->plan.pieces.size(), res->forms.size());
    std::vector<std::int32_t> out;
    out.reserve(pieceCount);
    for (std::size_t i = 0; i < pieceCount; ++i) {
        out.push_back(static_cast<std::int32_t>(res->forms[i]));
    }
    return out;
}

// The last camp planned (PlanHeldCamp), read piece by piece: a Papyrus array holds at most 128.
std::optional<CampPlan> g_camp;

// Main thread (reads loaded references): lays out a held sector's camp on the spot
// (camp.hpp) from world.bin and what is loaded round it, its men and captives from the sim.
// a_x, a_y, a_z: the sector's point on the ground. [1 ok / 0 no ground, core x, y, z,
// facing, pieces, watch posts]; empty when the mod's data is not loaded.
std::vector<float> PlanCampFor(Runtime& rt, CampOrder order, const Balance::CampKit* kit, const std::string& label,
                               bool a_skipClutter = false);

std::vector<float> PlanHeldCamp(std::monostate, std::int32_t a_zone, float a_x, float a_y, float a_z,
                                std::int32_t a_maxMen) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    g_camp.reset();
    const auto& zones = rt.Sim().threat().zones();
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return {};
    CampOrder order = rt.Sim().campOrderFor(a_zone, a_maxMen);
    order.center = {static_cast<double>(a_x), static_cast<double>(a_y)};
    order.z = a_z;
    return PlanCampFor(rt, order, rt.BalanceData().campKit("minutemen"), zones[static_cast<std::size_t>(a_zone)].id,
                       true);
}

// A rear camp behind a front (ours or theirs) at a crossroads: two men, one on watch, the
// other's bedroll under a tent, sandbags, a crate, the fire; our flag only on ours. The
// enemy's in its side's kit (the Gunners' when it has none). Read like PlanHeldCamp.
std::vector<float> PlanRearCamp(std::monostate, RE::BSFixedString a_node, bool a_enemy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    g_camp.reset();
    if (!rt.Loaded()) return {};
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return {};
    const auto& node = rt.Graph().node(n);
    const auto& b = rt.BalanceData();
    CampOrder order;
    order.center = node.pos;
    order.z = rt.Ground().at(node.pos, rt.Ground().landAt(node.pos).value_or(node.z - 100.0) + 100.0).value_or(node.z);
    order.reach = 1200.0;
    order.watches = 1;
    order.beds = 2;
    order.tents = 1;
    order.crates = 1;
    order.barriers = 2;
    order.flag = !a_enemy;
    order.fire = true;
    std::string faction = "gunners";
    if (a_enemy) {
        double best = 1e18;
        for (const auto& z : rt.Sim().threat().zones())
            if (!z.playerHeld && z.activity > 0.0 && distance(z.center, node.pos) < best) {
                best = distance(z.center, node.pos);
                faction = z.faction;
            }
        order.enemyHeading = rt.Sim().ourHeadingOf(node.pos);
    } else {
        order.enemyHeading = rt.Sim().frontHeadingOf(node.pos);
    }
    std::uint64_t seed = 1469598103934665603ull;
    for (char c : node.id) seed = (seed ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    order.seed = seed ^ (a_enemy ? 7ull : 3ull);
    return PlanCampFor(rt, order, a_enemy ? b.enemyCampKit(faction) : b.campKit("minutemen"),
                       std::string("rear camp ") + node.id, !a_enemy);
}

// Plans a camp from the order with world.bin and the loaded references round it (requires
// Runtime::Mutex), keeps it for HeldCampPiece / Forms / Watch; [1 ok / 0, core x, y, z,
// facing, pieces, watch posts].
std::vector<float> PlanCampFor(Runtime& rt, CampOrder order, const Balance::CampKit* kit, const std::string& label,
                               bool a_skipClutter) {
    const auto t0 = std::chrono::steady_clock::now();
    const double radius = order.reach * 1.8 + 1600.0;
    std::vector<RoadSegment> roads;
    std::vector<Footprint> obstacles;
    std::vector<Footprint> yards = rt.Sim().yardsNear(order.center, radius);  // other people's ground
    const auto& ground = rt.Ground();
    if (ground.world) {
        for (const auto* o : ground.world->obstaclesNear(order.center, radius)) {
            obstacles.push_back(o->shape);
            if (o->kind == ObstacleKind::Furniture || o->kind == ObstacleKind::Container) yards.push_back(o->shape);
        }
        roads = ground.world->roadsNear(order.center, radius);
    }
    const std::size_t fromEsm = obstacles.size();
    const int scanned = ScanLoaded(rt, order.center, order.z, static_cast<float>(std::min(radius, 6000.0)), roads,
                                   obstacles, a_skipClutter);
    std::vector<CampItem> items;
    if (kit) items = campItemsOf(*kit, [](std::uint32_t f) { return ShapeOfForm(f); });
    CampPlan plan = planCamp(ground, obstacles, roads, items, order, yards);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    Log("Camp plan " + label + ": " +
        (plan.ok ? "core " + std::to_string(static_cast<int>(plan.core.x)) + ", " +
                       std::to_string(static_cast<int>(plan.core.y)) + " z " + std::to_string(static_cast<int>(plan.coreZ)) +
                       " facing " + std::to_string(static_cast<int>(plan.facing)) + ", " +
                       std::to_string(plan.pieces.size()) + " pieces, " + std::to_string(plan.missing) + " of " +
                       std::to_string(plan.wanted) + " left out"
                 : plan.why) +
        "; " + std::to_string(fromEsm) + " + " + std::to_string(obstacles.size() - fromEsm) + " obstacles (esm + " +
        std::to_string(scanned) + " loaded refs), " + std::to_string(static_cast<int>(ms)) + " ms");
    std::vector<float> out{plan.ok ? 1.0f : 0.0f,
                           static_cast<float>(plan.core.x),
                           static_cast<float>(plan.core.y),
                           static_cast<float>(plan.coreZ),
                           static_cast<float>(plan.facing),
                           static_cast<float>(plan.pieces.size()),
                           static_cast<float>(plan.watches.size())};
    g_camp = std::move(plan);
    return out;
}

// One piece of the last camp: [role (CampRole), x, y, z, heading, game angle X, game angle
// Y] (the lean with the ground); empty past the end.
std::vector<float> HeldCampPiece(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!g_camp || a_index < 0 || static_cast<std::size_t>(a_index) >= g_camp->pieces.size()) return {};
    const auto& b = rt.BalanceData();
    const auto& p = g_camp->pieces[static_cast<std::size_t>(a_index)];
    return {static_cast<float>(p.role),
            static_cast<float>(p.at.pos.x),
            static_cast<float>(p.at.pos.y),
            static_cast<float>(p.at.z),
            static_cast<float>(p.at.heading),
            static_cast<float>(b.pieceTiltSignX * p.at.pitch),
            static_cast<float>(b.pieceTiltSignY * p.at.roll)};
}

// The last camp's pieces' forms (Fallout4.esm ids, lossless), in piece order.
std::vector<std::int32_t> HeldCampForms(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (g_camp)
        for (const auto& p : g_camp->pieces) out.push_back(static_cast<std::int32_t>(p.form));
    return out;
}

// A watch post of the last camp: [x, y, z, heading facing out]; empty past the end.
std::vector<float> HeldCampWatch(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!g_camp || a_index < 0 || static_cast<std::size_t>(a_index) >= g_camp->watches.size()) return {};
    const auto& w = g_camp->watches[static_cast<std::size_t>(a_index)];
    return {static_cast<float>(w.pos.x), static_cast<float>(w.pos.y), static_cast<float>(w.z),
            static_cast<float>(w.heading)};
}

// 0 if a construction convoy from origin to site would go, else the DispatchError.
std::int32_t BuildRefusal(std::monostate, RE::BSFixedString a_origin, RE::BSFixedString a_site) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 100;
    return static_cast<std::int32_t>(rt.Sim().buildRefusal(a_origin.c_str(), a_site.c_str()));
}

// Main thread (bound non-threadsafe): inspects live RE::TESForm* elements.
std::int32_t DispatchBuild(std::monostate, RE::BSFixedString a_origin, RE::BSFixedString a_site, float a_escortPower,
                           float a_morale, std::vector<RE::TESForm*> a_items, std::vector<std::int32_t> a_counts,
                           bool a_automatic, std::int32_t a_tier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -100;
    DispatchOrder order;
    order.label = a_automatic ? "Checkpoint (C.H.A.S.E.)" : "Checkpoint";
    order.originId = a_origin.c_str();
    order.carrier = CarrierKind::Brahmin;
    order.carrierCount = 1;
    order.escortPower = a_escortPower;
    order.morale = a_morale;
    for (std::size_t i = 0; i < a_items.size() && i < a_counts.size(); ++i) {
        RE::TESForm* form = a_items[i];
        if (!form || a_counts[i] <= 0) continue;
        order.cargo.add({form->GetFormID(), CategoryOf(form), WeightOf(form), static_cast<std::uint32_t>(a_counts[i])});
    }
    const auto result = rt.Sim().dispatchBuild(order, a_site.c_str(), a_automatic, a_tier);
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    Log("Build convoy " + std::string(a_origin.c_str()) + " -> " + a_site.c_str() + ", tier " +
        std::to_string(a_tier) +
        (result ? ": convoy #" + std::to_string(result.id) + ", " +
                      std::to_string(static_cast<int>(result.plannedHours)) + " h"
                : ": refused (" + std::to_string(static_cast<int>(result.error)) + ")"));
    if (!result) return -static_cast<std::int32_t>(result.error);
    return static_cast<std::int32_t>(result.id);
}

std::vector<RE::BSFixedString> CheckpointSites(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().checkpointSites()) out.emplace_back(id.c_str());
    return out;
}

std::int32_t SiteDanger(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().siteDanger(a_node.c_str()) : -1;
}

std::vector<RE::BSFixedString> CheckpointSuppliers(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().checkpointSuppliers(a_node.c_str())) out.emplace_back(id.c_str());
    return out;
}

void SetAutoCheckpoints(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setAutoCheckpoints(a_on);
}

bool AutoCheckpoints(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().autoCheckpoints();
}

std::int32_t AutoCheckpointCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().autoCheckpointCount() : 0;
}

std::vector<RE::BSFixedString> NextAutoCheckpoints(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().nextAutoCheckpoints()) out.emplace_back(id.c_str());
    return out;
}

// ------------------------------------------------------------- sites, footholds, fog of war

std::int32_t SiteCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().sites().size()) : 0;
}

std::vector<std::int32_t> SiteMarkerIds(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& sites = rt.Sim().sites();
    for (std::size_t i = static_cast<std::size_t>(a_start);
         i < sites.size() && out.size() < static_cast<std::size_t>(kSiteBatch); ++i) {
        std::int32_t id = 0;
        std::string file;
        std::uint32_t parsed = 0;
        if (ParseFormString(sites[i].marker, file, parsed)) id = static_cast<std::int32_t>(parsed);  // any plugin (SiteMarkerFiles)
        out.push_back(id);
    }
    return out;
}

// The plugin of each site's map marker, matching SiteMarkerIds (a DLC's place: seen
// 2026-11-21, the Nuka-World Transit Center was named on the map before it was found).
std::vector<RE::BSFixedString> SiteMarkerFiles(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& sites = rt.Sim().sites();
    for (std::size_t i = static_cast<std::size_t>(a_start);
         i < sites.size() && out.size() < static_cast<std::size_t>(kSiteBatch); ++i) {
        std::string file;
        std::uint32_t parsed = 0;
        out.emplace_back(ParseFormString(sites[i].marker, file, parsed) ? file.c_str() : "Fallout4.esm");
    }
    return out;
}

std::vector<std::int32_t> SiteLocationIds(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& sites = rt.Sim().sites();
    for (std::size_t i = static_cast<std::size_t>(a_start);
         i < sites.size() && out.size() < static_cast<std::size_t>(kSiteBatch); ++i) {
        std::int32_t id = 0;
        std::string file;
        std::uint32_t parsed = 0;
        if (ParseFormString(sites[i].location, file, parsed) && _stricmp(file.c_str(), "Fallout4.esm") == 0) {
            id = static_cast<std::int32_t>(parsed);
        }
        out.push_back(id);
    }
    return out;
}

void SetSitesCleared(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_cleared) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    auto& sites = rt.Sim().sites();
    bool changed = false;
    std::string nowCleared, notCleared;  // logged: which places the game calls cleared
    for (std::size_t k = 0; k < a_cleared.size() && static_cast<std::size_t>(a_start) + k < sites.size(); ++k) {
        const bool c = a_cleared[k] != 0;
        auto& s = sites[static_cast<std::size_t>(a_start) + k];
        if (s.clearedInGame == c) continue;
        changed = true;
        s.clearedInGame = c;
        if (!c) s.peopleBack = false;  // the game brought them back itself
        if (s.skipped || s.native.empty()) continue;
        std::string& list = c ? nowCleared : notCleared;
        list += (list.empty() ? "" : ", ") + s.name + (c && s.peopleBack ? " (its people seen back)" : "");
    }
    if (!nowCleared.empty()) Log("Places the game calls cleared: " + nowCleared);
    if (!notCleared.empty()) Log("Places no longer cleared in the game: " + notCleared);
    if (changed) {
        rt.Sim().markProvincesStale();
        rt.Sim().syncClearedSectors();  // their sectors empty at once, not after a game hour
        for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
        InvalidateMapCaches();
    }
}

std::int32_t FootholdCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().footholds().size()) : 0;
}

std::vector<std::int32_t> FootholdEnableIds(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& camps = rt.Sim().footholds();
    for (std::size_t i = static_cast<std::size_t>(a_start);
         i < camps.size() && out.size() < static_cast<std::size_t>(kSiteBatch); ++i) {
        out.push_back(static_cast<std::int32_t>(camps[i].enable));
    }
    return out;
}

RE::BSFixedString FootholdPlugin(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_index < 0 || static_cast<std::size_t>(a_index) >= rt.Sim().footholds().size()) return "";
    return rt.Sim().footholds()[static_cast<std::size_t>(a_index)].plugin.c_str();
}

bool FootholdOpposite(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_index < 0 || static_cast<std::size_t>(a_index) >= rt.Sim().footholds().size()) return false;
    return rt.Sim().footholds()[static_cast<std::size_t>(a_index)].opposite;
}

// Whether the game has told us which camps are up since this load (the map reads them
// itself only before that: seen 2026-11-20, reading them on every open cost ~500 ms).
bool g_footholdsRead = false;

bool FootholdsRead(std::monostate) { return g_footholdsRead; }

void SetFootholdsActive(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_active) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    g_footholdsRead = true;
    auto& camps = rt.Sim().footholds();
    bool changed = false;
    int on = 0;
    for (std::size_t k = 0; k < a_active.size() && static_cast<std::size_t>(a_start) + k < camps.size(); ++k) {
        auto& c = camps[static_cast<std::size_t>(a_start) + k];
        const bool now = a_active[k] != 0;
        changed |= c.active != now;
        c.active = now;
    }
    for (const auto& c : camps) on += c.active ? 1 : 0;
    if (changed) {
        rt.Sim().markProvincesStale();
        InvalidateMapCaches();
        Log("Footholds: " + std::to_string(on) + " of " + std::to_string(camps.size()) + " Minutemen camps are up");
    }
}

void SetSitesGone(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_gone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    auto& sites = rt.Sim().sites();
    bool changed = false;
    for (std::size_t k = 0; k < a_gone.size() && static_cast<std::size_t>(a_start) + k < sites.size(); ++k) {
        auto& s = sites[static_cast<std::size_t>(a_start) + k];
        // A marker off means the place moved on (e.g. USS Constitution) only where no
        // people of its own stand outdoors/indoors.
        const bool g = a_gone[k] != 0 && s.folkOut + s.folkIn == 0 && s.people.empty();
        changed |= s.gone != g;
        s.gone = g;
    }
    if (changed) {
        rt.Sim().markProvincesStale();
        InvalidateMapCaches();
    }
}

// Leaders (Fallout4.esm Boss references) of more than one place: where each is decides
// which of his places holds ground (the USS Constitution before and after its voyage).
std::vector<std::int32_t> SharedBosses(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const auto id : rt.Sim().sharedBosses()) out.push_back(static_cast<std::int32_t>(id));
    return out;
}

void SetBossAt(std::monostate, std::int32_t a_boss, float a_x, float a_y, bool a_known) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    if (a_known) rt.Sim().setBossAt(static_cast<std::uint32_t>(a_boss), {a_x, a_y});
    else rt.Sim().clearBossAt(static_cast<std::uint32_t>(a_boss));
    InvalidateMapCaches();
}

void SetNativeGone(std::monostate, RE::BSFixedString a_native, bool a_gone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().setNativeGone(a_native.c_str(), a_gone);
    InvalidateMapCaches();
}

void SetSitesSeen(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_seen) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    const auto& sites = rt.Sim().sites();
    const std::size_t n = sites.size();
    if (g_siteSeen.size() != n) g_siteSeen.assign(n, -1);
    for (std::size_t k = 0; k < a_seen.size() && static_cast<std::size_t>(a_start) + k < n; ++k) {
        const std::size_t si = static_cast<std::size_t>(a_start) + k;
        g_siteSeen[si] = a_seen[k] != 0 ? 1 : 0;
        if (a_seen[k] != 0) rt.Sim().revealSite(sites[si].id);
    }
    InvalidateMapCaches();
}

void RevealSite(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().revealSite(a_id.c_str());
    InvalidateMapCaches();
}

void RevealDisguisedSite(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().revealDisguisedSite(a_id.c_str());
    InvalidateMapCaches();
}

// ------------------------------------------------------------- nodes, aliases, loot, food

// Main thread (bound non-threadsafe): invokes TESDataHandler::LookupForm.
RE::TESForm* NodeForm(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return nullptr;
    return ResolveFormString(rt.Graph().node(n).form);
}

RE::BSFixedString NodeFormFile(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).form, file, id)) return "";
    return file.c_str();
}

std::int32_t NodeFormID(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).form, file, id)) return 0;
    return static_cast<std::int32_t>(id);
}

RE::BSFixedString NearestNodeId(std::monostate, float a_x, float a_y, float a_maxDistance) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().nearestNode({a_x, a_y});
    if (n == kInvalidNode || distance(rt.Graph().node(n).pos, {a_x, a_y}) > static_cast<double>(a_maxDistance)) {
        return "";
    }
    return rt.Graph().node(n).id.c_str();
}

RE::BSFixedString NearestSettlementId(std::monostate, float a_x, float a_y, float a_maxDistance) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().nearestNode({a_x, a_y}, NodeKind::Settlement);
    if (n == kInvalidNode || distance(rt.Graph().node(n).pos, {a_x, a_y}) > static_cast<double>(a_maxDistance)) {
        return "";
    }
    return rt.Graph().node(n).id.c_str();
}

std::int32_t DestinationCount(std::monostate, RE::BSFixedString a_origin) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<std::int32_t>(Destinations(rt, a_origin.c_str()).size());
}

RE::BSFixedString DestinationAt(std::monostate, RE::BSFixedString a_origin, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& g = rt.Graph();
    const auto list = Destinations(rt, a_origin.c_str());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) return "";
    return g.node(list[static_cast<std::size_t>(a_index)]).id.c_str();
}

RE::BSFixedString NodeLocationFile(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).location, file, id)) return "";
    return file.c_str();
}

std::int32_t NodeLocationID(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).location, file, id)) return 0;
    return static_cast<std::int32_t>(id);
}

RE::BSFixedString ZoneLocationFile(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& zones = rt.Sim().threat().zones();
    std::string file;
    std::uint32_t id = 0;
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size() ||
        !ParseFormString(zones[static_cast<std::size_t>(a_zone)].location, file, id)) {
        return "";
    }
    return file.c_str();
}

std::int32_t ZoneLocationID(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto& zones = rt.Sim().threat().zones();
    std::string file;
    std::uint32_t id = 0;
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size() ||
        !ParseFormString(zones[static_cast<std::size_t>(a_zone)].location, file, id)) {
        return 0;
    }
    return static_cast<std::int32_t>(id);
}

// Main thread (bound non-threadsafe): mutates TESQuest aliases and instanceData.
bool SetAliasText(std::monostate, RE::TESQuest* a_quest, std::int32_t a_aliasID, RE::TESForm* a_form) {
    if (!a_quest || a_aliasID < 0) return false;
    const auto aliasID = static_cast<std::uint32_t>(a_aliasID);
    bool known = false;
    for (auto* alias : a_quest->aliases) {
        if (alias && alias->aliasID == aliasID) {
            alias->flags.set(RE::BGSBaseAlias::FLAGS::kStoreName);
            known = true;
        }
    }
    if (!known) return false;

    RE::BGSQuestInstanceText* text = nullptr;
    for (auto* t : a_quest->instanceData) {
        if (t && t->id == a_quest->currentInstanceID) text = t;
    }
    if (!text) {
        void* mem = RE::calloc(1, sizeof(RE::BGSQuestInstanceText));
        if (!mem) return false;
        text = new (mem) RE::BGSQuestInstanceText();
        text->id = a_quest->currentInstanceID;
        a_quest->instanceData.push_back(text);
        Log("Created quest instance text " + std::to_string(text->id));
    }

    const std::uint32_t formID = a_form ? a_form->GetFormID() : 0;
    for (auto& s : text->stringData) {
        if (s.aliasID == aliasID) {
            s.fullNameFormID = formID;
            return true;
        }
    }
    text->stringData.push_back({aliasID, formID});
    return true;
}

RE::BSFixedString NodeName(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    return n == kInvalidNode ? "" : rt.Graph().node(n).name.c_str();
}

// [x, y, z] of a road node (roads.json), empty if unknown.
std::vector<float> NodePosition(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return {};
    const auto& node = rt.Graph().node(n);
    return {static_cast<float>(node.pos.x), static_cast<float>(node.pos.y), static_cast<float>(node.z)};
}

// Lair (with stolen cargo) closest to a point, within radius. "" if none.
RE::BSFixedString LairWithLootNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const LootEntry* best = nullptr;
    double bestDist = static_cast<double>(a_radius);
    for (const auto& l : rt.Sim().loot()) {
        if (l.lair == kInvalidNode || l.lair >= rt.Graph().nodeCount()) continue;
        const double d = distance(l.pos, {a_x, a_y});
        if (d <= bestDist) {
            bestDist = d;
            best = &l;
        }
    }
    return best ? rt.Graph().node(best->lair).id.c_str() : "";
}

// Main thread (bound non-threadsafe): resolves pending stolen-cargo lair matching an interior/parent BGSLocation.
RE::BSFixedString LairWithLootInLocation(std::monostate, RE::BGSLocation* a_loc) {
    if (!a_loc) return "";
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& g = rt.Graph();
    const auto& zones = rt.Sim().threat().zones();
    for (const auto& l : rt.Sim().loot()) {
        if (l.lair == kInvalidNode || l.lair >= g.nodeCount()) continue;
        const auto& node = g.node(l.lair);
        if (LocationMatches(node.location, a_loc)) return node.id.c_str();
        const int zi = rt.Sim().zoneOfLair(l.lair);
        if (zi >= 0 && static_cast<std::size_t>(zi) < zones.size() &&
            LocationMatches(zones[static_cast<std::size_t>(zi)].location, a_loc)) {
            return node.id.c_str();
        }
    }
    return "";
}

// Cargo creatures left on the road: where the nearest heap lies within radius ([x, y]), empty if none.
std::vector<float> RoadLootNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto at = rt.Sim().roadLootNear({a_x, a_y}, a_radius);
    return at ? std::vector<float>{static_cast<float>(at->x), static_cast<float>(at->y)} : std::vector<float>{};
}

std::vector<std::int32_t> TakeRoadLootIDs(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.LastLoot().clear();
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    rt.LastLoot() = rt.Sim().takeRoadLoot({a_x, a_y}, a_radius);
    for (const auto& s : rt.LastLoot().stacks()) out.push_back(static_cast<std::int32_t>(s.item));
    return out;
}

std::vector<std::int32_t> TakeLootItemIDs(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.LastLoot().clear();
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    const NodeIndex n = rt.Graph().find(a_lair.c_str());
    if (n == kInvalidNode) return out;
    rt.LastLoot() = rt.Sim().takeLoot(n);
    for (const auto& s : rt.LastLoot().stacks()) out.push_back(static_cast<std::int32_t>(s.item));
    return out;
}

std::vector<std::int32_t> LastLootCounts(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    for (const auto& s : rt.LastLoot().stacks()) out.push_back(static_cast<std::int32_t>(s.count));
    return out;
}

// Main thread (bound non-threadsafe): inspects live RE::TESForm* and BGSKeywordForm.
bool IsSupplyFood(std::monostate, RE::TESForm* a_form) { return IsSupplyFoodForm(a_form); }

// Main thread (bound non-threadsafe): filters live RE::TESForm* array through IsSupplyFoodForm.
std::vector<RE::TESForm*> FilterSupplyFoods(std::monostate, std::vector<RE::TESForm*> a_forms) {
    std::vector<RE::TESForm*> out;
    out.reserve(a_forms.size());
    for (RE::TESForm* f : a_forms) {
        if (IsSupplyFoodForm(f)) out.push_back(f);
    }
    return out;
}

std::vector<std::int32_t> g_lastSupplyCounts;

// Main thread (bound non-threadsafe): reads workbench BGSInventoryList directly under its
// read lock, filters supply foods, and computes take counts in one call.
std::vector<RE::TESForm*> ScanSupplyFoods(std::monostate, RE::TESObjectREFR* a_bench, float a_keep,
                                          std::int32_t a_scanMax, std::int32_t a_kindsMax) {
    std::vector<RE::TESForm*> out;
    std::vector<std::int32_t> counts;
    if (a_bench && a_bench->inventoryList && a_scanMax > 0 && a_kindsMax > 0) {
        auto* inv = a_bench->inventoryList;
        RE::BSAutoReadLock lock{inv->rwLock};
        std::int32_t scanned = 0;
        const float keep = std::clamp(a_keep, 0.0f, 1.0f);
        for (const auto& elem : inv->data) {
            if (scanned >= a_scanMax || static_cast<std::int32_t>(out.size()) >= a_kindsMax) break;
            RE::TESBoundObject* obj = elem.object;
            if (!IsSupplyFoodForm(obj)) continue;
            ++scanned;
            std::int64_t have = 0;
            for (const auto* stack = elem.stackData.get(); stack; stack = stack->nextStack.get()) {
                have += static_cast<std::int64_t>(stack->count);
            }
            if (have <= 0) continue;
            const std::int64_t keepCount = static_cast<std::int64_t>(std::ceil(static_cast<double>(have) * keep));
            const std::int64_t take = have - keepCount;
            if (take > 0) {
                out.push_back(obj);
                counts.push_back(static_cast<std::int32_t>(std::min<std::int64_t>(take, 0x7FFFFFFF)));
            }
        }
    }
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    g_lastSupplyCounts = std::move(counts);
    return out;
}

std::vector<std::int32_t> LastSupplyCounts(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return g_lastSupplyCounts;
}

// Main thread (bound non-threadsafe): moves and rotates a placed piece in one call before
// EnableNoWait() loads its 3D. Angles are in degrees (matching Papyrus SetAngle).
void PlaceRefTransform(std::monostate, RE::TESObjectREFR* a_ref, float a_x, float a_y, float a_z,
                       float a_ax, float a_ay, float a_az) {
    if (!a_ref || a_ref->IsDeleted()) return;
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    const RE::NiPoint3 pos{a_x, a_y, a_z};
    const RE::NiPoint3 ang{a_ax * kDegToRad, a_ay * kDegToRad, a_az * kDegToRad};
    a_ref->SetLocationOnReference(pos);
    a_ref->SetAngleOnReference(ang);
    if (a_ref->Get3D()) a_ref->Update3DPosition(true);
}

// Main thread (bound non-threadsafe): collects up to 64 precombine-safe vanilla enemy
// clutter FormIDs outdoors around (a_x, a_y) or in the current interior cell. Never
// mutates references inside cell iteration (Papyrus toggles them via DisableNoWait /
// EnableNoWait).
std::vector<std::int32_t> SiteClutterRefs(std::monostate, float a_x, float a_y, float a_radius, bool a_wantDisable,
                                          bool a_interior) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& safe = rt.SafeClutter();
    if (safe.empty()) return {};
    auto* tes = RE::TES::GetSingleton();
    if (!tes) return {};

    constexpr std::size_t kMaxRefs = 64;
    const float r2 = a_radius * a_radius;
    std::vector<std::int32_t> out;
    out.reserve(kMaxRefs);

    auto collect = [&](RE::TESObjectREFR* a_ref) {
        if (out.size() >= kMaxRefs) return RE::BSContainer::ForEachResult::kStop;
        if (!a_ref || a_ref->IsDeleted() || a_ref->predestroyed) {
            return RE::BSContainer::ForEachResult::kContinue;
        }
        const std::uint32_t fid = a_ref->GetFormID();
        if (!safe.contains(fid)) return RE::BSContainer::ForEachResult::kContinue;
        if (!a_interior) {
            const float dx = a_ref->data.location.x - a_x;
            const float dy = a_ref->data.location.y - a_y;
            if (dx * dx + dy * dy > r2) return RE::BSContainer::ForEachResult::kContinue;
        }
        if (a_ref->extraList && a_ref->extraList->HasType(RE::EXTRA_DATA_TYPE::kAliasInstanceArray)) {
            return RE::BSContainer::ForEachResult::kContinue;
        }
        const bool disabled = a_ref->IsDisabled();
        if (a_wantDisable ? !disabled : disabled) {
            out.push_back(static_cast<std::int32_t>(fid));
            if (out.size() >= kMaxRefs) return RE::BSContainer::ForEachResult::kStop;
        }
        return RE::BSContainer::ForEachResult::kContinue;
    };

    if (a_interior) {
        if (tes->interiorCell) {
            tes->interiorCell->ForEachReference(collect);
        }
    } else if (!tes->interiorCell && a_radius > 0.0f && tes->gridCells) {
        const auto dim = tes->gridCells->dimension;
        const float xMin = a_x - a_radius;
        const float xMax = a_x + a_radius;
        const float yMin = a_y - a_radius;
        const float yMax = a_y + a_radius;
        for (std::uint32_t gx = 0; gx < dim && out.size() < kMaxRefs; ++gx) {
            for (std::uint32_t gy = 0; gy < dim && out.size() < kMaxRefs; ++gy) {
                if (auto* cell = tes->gridCells->GetCell(gx, gy); cell && cell->IsAttached()) {
                    if (const auto* coords = cell->GetCoordinates()) {
                        if (coords->worldX < xMax && (coords->worldX + 4096.0f) > xMin &&
                            coords->worldY < yMax && (coords->worldY + 4096.0f) > yMin) {
                            cell->ForEachReference(collect);
                        }
                    }
                }
            }
        }
    }
    return out;
}

// Main thread (bound non-threadsafe): checks if the player is inside a sector's interior
// Location. Returns 1 if player-held (clean clutter), -1 if enemy-held (restore clutter),
// 0 otherwise.
std::int32_t InteriorSectorState(std::monostate) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return 0;
    const auto* cell = player->GetParentCell();
    const RE::BGSLocation* here = player->GetCurrentLocation();
    if (!cell || cell->IsExterior() || !here) return 0;

    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto& sim = rt.Sim();
    const auto& g = rt.Graph();
    const auto& zones = sim.threat().zones();

    auto zoneResult = [](const InfluenceZone& z) -> std::int32_t {
        if (z.playerHeld) return 1;
        if (!z.vacant && z.activity > 0.0) return -1;
        return 0;
    };

    for (const auto& z : zones) {
        if (z.skipped) continue;
        if (LocationMatches(z.location, here)) return zoneResult(z);
    }
    for (NodeIndex n = 0; n < g.nodeCount(); ++n) {
        const auto& node = g.node(n);
        if (node.kind != NodeKind::Lair || node.location.empty()) continue;
        if (!LocationMatches(node.location, here)) continue;
        const int zi = sim.zoneOfLair(n);
        if (zi >= 0 && static_cast<std::size_t>(zi) < zones.size() && !zones[static_cast<std::size_t>(zi)].skipped) {
            return zoneResult(zones[static_cast<std::size_t>(zi)]);
        }
    }
    return 0;
}

void NoteDiagnostic(std::monostate, RE::BSFixedString a_line) {
    Log(std::string("Diag: ") + a_line.c_str());
}

}  // namespace

void ClearFootholdsRead() {
    g_footholdsRead = false;
    g_lastSupplyCounts.clear();
}

void RegisterPapyrusWorld(RE::BSScript::IVirtualMachine* a_vm) {
    if (!a_vm) return;
#define BIND_TASK(name) a_vm->BindNativeMethod(kScript, #name, name, true)
#define BIND_MAIN(name) a_vm->BindNativeMethod(kScript, #name, name, false)
    BIND_TASK(AddCheckpoint);
    BIND_TASK(SiteTier);
    BIND_TASK(TierName);
    BIND_TASK(TierTroops);
    BIND_TASK(TierComponents);
    BIND_TASK(TierScraps);
    BIND_TASK(TierCounts);
    BIND_TASK(TierCount);
    BIND_TASK(PreviewRoadsideSite);
    BIND_TASK(RollbackRoadside);
    BIND_TASK(RoadsideSite);
    BIND_TASK(SiteBiome);
    BIND_TASK(SitesNear);
    BIND_TASK(SiteInfo);
    BIND_TASK(SiteName);
    BIND_TASK(SiteOwner);
    BIND_TASK(SiteLocationNear);
    BIND_TASK(AddCaptives);
    BIND_TASK(CaptivesIn);
    BIND_TASK(SitePieces);
    BIND_TASK(SitePieceForms);
    BIND_TASK(CheckpointBuildHours);
    BIND_TASK(NearestCheckpoint);
    BIND_TASK(CheckpointStage);
    BIND_TASK(PostClaim);
    BIND_TASK(PostLostTo);
    BIND_TASK(SendMenToPost);
    BIND_TASK(CheckpointTroopsAt);
    BIND_TASK(CheckpointTierAt);
    BIND_TASK(NodeHeading);
    BIND_TASK(SetPieceForms);
    BIND_TASK(SetPieceOffsets);
    BIND_TASK(SetPieceFormsFor);
    BIND_TASK(SetPieceOffsetsFor);
    BIND_TASK(CheckpointSetRanges);
    BIND_TASK(CheckpointSoldier);
    BIND_MAIN(PlanCheckpointSet);
    BIND_TASK(CheckpointSetPiece);
    BIND_MAIN(PlanCheckpointSetForms);
    BIND_MAIN(PlanHeldCamp);
    BIND_MAIN(PlanRearCamp);
    BIND_TASK(HeldCampPiece);
    BIND_TASK(HeldCampForms);
    BIND_TASK(HeldCampWatch);
    BIND_MAIN(SiteClutterRefs);
    BIND_MAIN(InteriorSectorState);
    BIND_TASK(GroundAt);
    BIND_TASK(ParseFormId);
    BIND_MAIN(RefSpot);
    BIND_MAIN(SpawnSpots);
    BIND_TASK(BuildRefusal);
    BIND_MAIN(DispatchBuild);
    BIND_TASK(CheckpointSites);
    BIND_TASK(SiteDanger);
    BIND_TASK(CheckpointSuppliers);
    BIND_TASK(SetAutoCheckpoints);
    BIND_TASK(AutoCheckpoints);
    BIND_TASK(AutoCheckpointCount);
    BIND_TASK(NextAutoCheckpoints);

    BIND_TASK(SiteCount);
    BIND_TASK(SiteMarkerIds);
    BIND_TASK(SiteLocationIds);
    BIND_TASK(SiteMarkerFiles);
    BIND_TASK(SetSitesCleared);
    BIND_TASK(FootholdCount);
    BIND_TASK(FootholdEnableIds);
    BIND_TASK(FootholdPlugin);
    BIND_TASK(FootholdOpposite);
    BIND_TASK(SetFootholdsActive);
    BIND_TASK(FootholdsRead);
    BIND_TASK(SetSitesGone);
    BIND_TASK(SetNativeGone);
    BIND_TASK(SharedBosses);
    BIND_TASK(SetBossAt);
    BIND_TASK(SetSitesSeen);
    BIND_TASK(RevealSite);
    BIND_TASK(RevealDisguisedSite);

    BIND_MAIN(NodeForm);
    BIND_TASK(NodeFormFile);
    BIND_TASK(NodeFormID);
    BIND_TASK(NearestNodeId);
    BIND_TASK(NearestSettlementId);
    BIND_TASK(DestinationCount);
    BIND_TASK(DestinationAt);
    BIND_TASK(NodeLocationFile);
    BIND_TASK(NodeLocationID);
    BIND_TASK(ZoneLocationFile);
    BIND_TASK(ZoneLocationID);
    BIND_MAIN(SetAliasText);
    BIND_TASK(NodeName);
    BIND_TASK(NodePosition);
    // the simulation's data only (under its mutex): off the main thread, no frame wait
    BIND_TASK(LairWithLootNear);
    BIND_MAIN(LairWithLootInLocation);  // reads the Location's parents
    BIND_TASK(RoadLootNear);
    BIND_TASK(TakeRoadLootIDs);
    BIND_TASK(TakeLootItemIDs);
    BIND_TASK(LastLootCounts);
    BIND_MAIN(IsSupplyFood);
    BIND_MAIN(FilterSupplyFoods);
    BIND_MAIN(ScanSupplyFoods);
    BIND_TASK(LastSupplyCounts);
    BIND_MAIN(PlaceRefTransform);
    BIND_TASK(NoteDiagnostic);
#undef BIND_MAIN
#undef BIND_TASK
}

}  // namespace dplc::plugin
