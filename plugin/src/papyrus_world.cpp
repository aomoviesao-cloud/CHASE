// World, 3D checkpoint set, roadside, site, foothold, node, loot, and supply food Papyrus natives.

#include "papyrus.hpp"
#include "papyrus_internal.hpp"
#include "gamecode.hpp"
#include "plan3d.hpp"

#include "dplc/world.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <new>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dplc::plugin {

namespace {

constexpr std::int32_t kSiteBatch = 100;  // a Papyrus array holds at most 128

std::mutex g_checkpointPaymentMutex;
std::int32_t g_checkpointPaymentTicket = 0;
std::int32_t g_nextCheckpointPaymentTicket = 0;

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

// Lazily fills OBND shapes for vignettes once game data is loaded (main thread).
void EnsurePlacementShapes(Runtime& a_rt) {
    if (a_rt.PlacementShapesReady() || !RE::TESDataHandler::GetSingleton()) return;
    populateVignetteShapes(a_rt.Vignettes(), ShapeOfForm);
    a_rt.PlacementShapesReady() = true;
}

// True if any active hostile sector reaches within frontlineGap of a_pos.
bool IsPointFrontline(Runtime& a_rt, Vec2 a_pos) {
    const double gap = a_rt.BalanceData().frontlineGap;
    for (const auto& z : a_rt.Sim().threat().zones()) {
        if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0) continue;
        if (distance(z.center, a_pos) - z.radius <= gap) return true;
    }
    return false;
}

// Resolves the site at a sector or node: direct id match, LCTN match, or nearest within a_maxDist.
const Site* SiteForLocationOrPos(Runtime& a_rt, std::string_view a_id, std::string_view a_location, Vec2 a_pos,
                                 double a_maxDist) {
    if (!a_id.empty()) {
        if (const Site* direct = a_rt.Sim().site(std::string(a_id))) return direct;
    }
    const Site* best = nullptr;
    double bestDist = a_maxDist;
    for (const auto& s : a_rt.Sim().sites()) {
        if (s.skipped) continue;
        if (!a_location.empty() && !s.location.empty() && sameId(s.location, a_location)) return &s;
        const double d = distance(s.pos, a_pos);
        if (d <= bestDist) {
            bestDist = d;
            best = &s;
        }
    }
    return best;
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
        EnsurePlacementShapes(a_rt);
        // Laid out by roles from the tier's own pieces (camp.hpp): the block at the choke, the
        // watch posts at the road's edge, the men's camp off other people's yards.
        PostOrder po;
        po.road = spot;
        po.z = planZ;
        const bool isEnemy = owner && !owner->faction.empty();
        po.enemyHeading = isEnemy ? a_rt.Sim().ourHeadingOf(spot.pos) : a_rt.Sim().frontHeadingOf(spot.pos);
        po.pieces = postItemsOf(b, layout, [](std::uint32_t f) { return ShapeOfForm(f); });
        std::uint64_t seed = 1469598103934665603ull;
        for (char c : node.id) seed = (seed ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        po.seed = seed ^ (static_cast<std::uint64_t>(a_tier) << 8) ^ (a_building ? 1ull : 0ull);
        po.biome = std::string(biomeKey);
        po.faction = isEnemy ? owner->faction : "minutemen";
        po.stage = static_cast<double>(a_tier);
        po.safeRear = !isEnemy && !a_building && !IsPointFrontline(a_rt, node.pos) &&
                      a_rt.Sim().threat().samplePoint(node.pos).value < 0.15;
        if (const auto* anc = a_rt.AnchorOf(node.id)) po.entrance = *anc;
        if (!a_rt.Vignettes().empty()) po.vignettes = &a_rt.Vignettes();
        const auto friendly = a_rt.Sim().yardsNear(spot.pos, 3000.0);
        yards.insert(yards.end(), friendly.begin(), friendly.end());
        PostPlan pp;
        if (b.checkpointSearch && !a_building) {
            // the search on the navmesh's cuts (post_search.hpp): walls and wrecks close a
            // line, trees (their crowns' bounds) and furniture do not; other mods' loaded
            // objects count as walls
            std::vector<Footprint> solid;
            if (world)
                for (const auto* o : world->obstaclesNear(node.pos, 3000.0))
                    if (o->kind == ObstacleKind::Thing && !contains(o->shape, spot.pos) && !contains(o->shape, node.pos))
                        solid.push_back(o->shape);
            for (std::size_t i = std::min(fromEsm, obstacles.size()); i < obstacles.size(); ++i) solid.push_back(obstacles[i]);
            SearchOrder so;
            so.post = po;
            so.chokes = a_rt.Chokes().find(node.id);
            so.style = &a_rt.Style();
            so.features = a_rt.Features().empty() ? nullptr : &a_rt.Features();
            so.shapeOf = [](std::uint32_t f) { return ShapeOfForm(f); };
            so.tiltSignX = b.pieceTiltSignX;
            so.tiltSignY = b.pieceTiltSignY;
            so.lineBudget = b.checkpointLineBudget + b.checkpointLineBudgetPerTier * a_tier;
            SearchReport rep;
            pp = planPostSearch(a_rt.Ground(), solid, roads, so, yards, &rep);
            if (a_log) {
                char buf[200];
                std::snprintf(buf, sizeof buf,
                              "Set search %s: %s, line %.0f closed %.0f%%, %d line pieces (%d wood/junk), %d boards on walls, score %.1f, %d layouts%s",
                              a_node, rep.mode.c_str(), rep.lineLength, rep.closed * 100.0, rep.linePieces, rep.boards, rep.repairs,
                              rep.score, rep.candidates, so.chokes ? "" : " (no chokes for this node)");
                Log(buf);
            }
        }
        if (!pp.ok) pp = planPost(a_rt.Ground(), obstacles, roads, po, yards);
        if (pp.ok && b.checkpointHut && !a_building) {
            // a guard hut of the workshop's shack pieces by the gate (the men sleep in it)
            std::vector<Footprint> hutWalls;
            if (!a_rt.Features().empty()) hutWalls = a_rt.Features().wallShapesNear(pp.gatePos, 1500.0);
            PostOrder ho = po;
            ho.walls = hutWalls.empty() ? nullptr : &hutWalls;
            HutReport hr;
            addGuardHut(pp, a_rt.Ground(), obstacles, roads, ho, hutKitFor(a_tier, !isEnemy),
                        [](std::uint32_t f) { return ShapeOfForm(f); }, &hr);
            if (a_log)
                Log("Set hut " + std::string(a_node) + ": " +
                    (hr.ok ? "at " + std::to_string(static_cast<int>(hr.center.x)) + ", " +
                                 std::to_string(static_cast<int>(hr.center.y)) + " facing " +
                                 std::to_string(static_cast<int>(hr.facing)) +
                                 (hr.backWall ? ", its back a real wall" : "") + ", " +
                                 std::to_string(hr.tentsDropped) + " tents not pitched"
                           : hr.why));
        }
        res.x = pp.gatePos.x;
        res.y = pp.gatePos.y;
        res.z = pp.gateZ;
        res.heading = pp.facing;
        res.plan.grounded = true;
        res.plan.slide = pp.slide;
        res.plan.passage = pp.passage;
        res.plan.pieces = pp.pieces;
        res.plan.guards = pp.guards;
        res.plan.wallSpares = pp.wallSpares;
        if (!pp.pieceForms.empty() && pp.pieceForms.size() == pp.pieces.size()) {
            res.forms = pp.pieceForms;
        }
    } else {
        res.plan = planCheckpointSet(spot, planZ, layout, shapes, obstacles, spots, layoutHalfWidth, nullptr);
    }
    if (res.forms.empty()) {
        res.forms.reserve(layout.size());
        for (const auto& p : layout) res.forms.push_back(p.form);
    }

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

std::int32_t AddCaptives(std::monostate, float a_x, float a_y, float a_count, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const std::string faction = a_faction.c_str() ? a_faction.c_str() : "";
    const int zone = rt.Sim().addCaptives({a_x, a_y}, a_count, faction);
    Log("Captives: " + std::to_string(static_cast<int>(a_count)) + " " + (faction.empty() ? "?" : faction) +
        " to sector " + (zone >= 0 ? rt.Sim().threat().zones()[static_cast<std::size_t>(zone)].id : std::to_string(zone)));
    return zone;
}

float CaptivesIn(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().captivesIn(a_zone)) : 0.0f;
}

// Whose people a sector's captives are ("" none, or none who could have given up): their
// bodies are the ones shown at work.
RE::BSFixedString CaptiveFaction(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().captiveFactionIn(a_zone).c_str() : "";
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

// Console test of a place's 3D view (2026-12-05; the Places plan in 3D, not yet in the window).
// Only mapped engine calls (IDs.h): BSModelDB::Demand for the model, a new NiNode to hold it,
// Interface3D::Renderer (the game's own UI 3D renderer, as Container3D uses) attached to the
// screen. The model: the biggest building standing at the place (features.json walls, its base's
// own .nif). Every step logged. Main thread (bound non-threadsafe).
namespace {
RE::NiPointer<RE::NiNode> g_plan3DRoot;
RE::Interface3D::Renderer* g_plan3DRenderer = nullptr;
}  // namespace

RE::BSFixedString Plan3DTest(std::monostate, RE::BSFixedString a_site, float a_yaw, bool a_show) {
    const RE::BSFixedString rendererName("DPLCPlan3D");
    if (!a_show) {
        if (g_plan3DRenderer) {
            g_plan3DRenderer->Disable();
            g_plan3DRenderer->MainScreen_SetScreenAttached3D(nullptr);
        }
        g_plan3DRoot.reset();
        Log("Plan3D: hidden");
        return "Plan3D: hidden";
    }
    std::string modelPath;
    double reach = 2500.0;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return "Plan3D: not loaded";
        const Site* s = rt.Sim().site(a_site.c_str());
        if (!s) return "Plan3D: no such place";
        // only the place's own ground: half way to the nearest other place at most (Faneuil
        // Hall's 2500 took the USS Constitution, landed 1950 away)
        for (const auto& o : rt.Sim().sites()) {
            if (&o == s) continue;
            reach = std::min(reach, 0.5 * std::hypot(o.pos.x - s->pos.x, o.pos.y - s->pos.y));
        }
        reach = std::max(reach, 600.0);
        double best = 0.0;
        for (const auto* w : rt.Features().wallsNear(s->pos, reach)) {
            const double area = w->shape.halfX * w->shape.halfY;
            if (area <= best || w->base == 0) continue;
            const auto* form = RE::TESForm::GetFormByID(w->base);
            const auto* model = form ? form->As<RE::TESModel>() : nullptr;
            const char* path = model ? model->GetModel() : nullptr;
            if (!path || !*path) continue;
            best = area;
            modelPath = path;
        }
    }
    if (modelPath.empty()) return "Plan3D: no building model found there";
    Log("Plan3D: model " + modelPath);
    RE::BSModelDB::DBTraits::ArgsType args{};
    args.loadLevel = 0;
    args.prepareAfterLoad = 1;
    args.useErrorMarker = 1;
    args.performProcess = 1;
    args.loadTextures = 1;
    RE::NiPointer<RE::NiNode> model;
    const auto err = RE::BSModelDB::Demand(("Meshes\\" + modelPath).c_str(), &model, args);
    if (!model) {
        Log("Plan3D: model not loaded (error " + std::to_string(static_cast<int>(err)) + ")");
        return "Plan3D: model not loaded";
    }
    Log("Plan3D: model loaded");
    if (!g_plan3DRenderer) g_plan3DRenderer = RE::Interface3D::Renderer::GetByName(rendererName);
    if (!g_plan3DRenderer)
        g_plan3DRenderer = RE::Interface3D::Renderer::Create(rendererName, RE::UI_DEPTH_PRIORITY::kStandard3DModel, 60.0f, true);
    if (!g_plan3DRenderer) {
        Log("Plan3D: no renderer");
        return "Plan3D: no renderer";
    }
    Log("Plan3D: renderer ready");
    g_plan3DRoot.reset(new RE::NiNode(1));
    g_plan3DRoot->AttachChild(model.get(), true);
    // in front of the camera, small, turned by the yaw (screen-attached: units are the
    // camera's; to be tuned once it is seen)
    g_plan3DRoot->local.translate = RE::NiPoint3{0.0f, 600.0f, 0.0f};
    g_plan3DRoot->local.scale = 0.05f;
    g_plan3DRoot->local.rotate.FromEulerAnglesXYZ(0.0f, 0.0f, a_yaw * 0.0174533f);
    RE::NiUpdateData update{};
    g_plan3DRoot->Update(update);
    g_plan3DRenderer->MainScreen_SetScreenAttached3D(g_plan3DRoot.get());
    // the first test drew it black: no light reaches a UI renderer's scene unless it is given
    // its own (the game's inspect view lights its item the same way); a key light from the
    // upper left, a fill from the right, through the deferred renderer the game's 3D UI uses
    g_plan3DRenderer->MainScreen_SetUseDeferredRenderer(true);
    g_plan3DRenderer->MainScreen_ClearLights();
    g_plan3DRenderer->MainScreen_AddPointLight(RE::NiPoint3{-400.0f, 200.0f, 500.0f}, RE::NiColor{1.0f, 0.95f, 0.85f}, 3000.0f, 2.0f);
    g_plan3DRenderer->MainScreen_AddPointLight(RE::NiPoint3{500.0f, 300.0f, 100.0f}, RE::NiColor{0.6f, 0.65f, 0.75f}, 3000.0f, 1.0f);
    g_plan3DRenderer->Enable(true);
    Log("Plan3D: shown, reach " + std::to_string(static_cast<int>(reach)) + ", 2 lights, deferred");
    return "Plan3D: shown";
}

// A faction's own things laid round its post (balance.json checkpointFactions "dressing"),
// FormIDs; and whether its "post" is a nest (creatures: no barricades).
std::vector<std::int32_t> CheckpointDressing(std::monostate, RE::BSFixedString a_faction) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* set = a_faction.empty() ? nullptr : Runtime::Get().BalanceData().checkpointFaction(a_faction.c_str());
    std::vector<std::int32_t> out;
    if (set)
        for (const auto f : set->dressing) out.push_back(static_cast<std::int32_t>(f));
    return out;
}

bool CheckpointIsNest(std::monostate, RE::BSFixedString a_faction) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* set = a_faction.empty() ? nullptr : Runtime::Get().BalanceData().checkpointFaction(a_faction.c_str());
    return set && set->nest;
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
    // [5]: 1 when the ground there is under water (seen 2026-11-27 at the USS Riptide:
    // sandbags set on the water's face, a raider put inside the wreck's hull)
    std::vector<float> out{p.x, p.y, p.z, kUnknown, 0.0f, 0.0f};
    const auto* cell = a_ref->GetParentCell();
    if (!cell || !cell->IsExterior() || !cell->worldSpace || cell->worldSpace->GetFormID() != 0x3C) return out;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& ground = rt.Ground();
    const Vec2 at{static_cast<double>(p.x), static_cast<double>(p.y)};
    if (const auto on = ground.onSurface(at, static_cast<double>(p.z), 60.0); on && *on) out[4] = 1.0f;
    const auto g = ground.at(at, static_cast<double>(p.z));
    if (!g) return out;
    if (const auto water = ground.waterAt(at); water && *g < *water + 10.0) {
        out[5] = 1.0f;
        return out;
    }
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
    if (g_lastPlan && g_lastPlan->node == a_node.c_str() && g_lastPlan->tier == a_tier && g_lastPlan->building == a_building) {
        res = g_lastPlan->res;  // the plan just made
    } else {
        res = PlanCheckpointSetImpl(rt, a_node.c_str(), a_tier, a_building, false);
        if (res) {
            g_lastPlan = CachedPlan{a_node.c_str(), a_tier, a_building, *res};
        }
    }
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

namespace {
std::vector<float> PlanZoneCamp(std::int32_t a_zone, float a_x, float a_y, float a_z, std::int32_t a_maxMen,
                                std::int32_t a_men);
}

std::vector<float> PlanHeldCamp(std::monostate, std::int32_t a_zone, float a_x, float a_y, float a_z,
                                std::int32_t a_maxMen) {
    return PlanZoneCamp(a_zone, a_x, a_y, a_z, a_maxMen, -1);
}

// As PlanHeldCamp, for a camp of a_men whoever holds the sector (a console preview of how
// the camp would be laid out there).
std::vector<float> PlanCampPreview(std::monostate, std::int32_t a_zone, float a_x, float a_y, float a_z,
                                   std::int32_t a_men) {
    return PlanZoneCamp(a_zone, a_x, a_y, a_z, std::max(0, a_men), std::max(0, a_men));
}

namespace {
std::vector<float> PlanZoneCamp(std::int32_t a_zone, float a_x, float a_y, float a_z, std::int32_t a_maxMen,
                                std::int32_t a_men) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    g_camp.reset();
    if (!rt.Loaded()) return {};
    const auto& zones = rt.Sim().threat().zones();
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return {};
    const auto& z = zones[static_cast<std::size_t>(a_zone)];
    CampOrder order = rt.Sim().campOrderFor(a_zone, a_maxMen, a_men);
    order.center = {static_cast<double>(a_x), static_cast<double>(a_y)};
    order.z = a_z;
    const Site* site = SiteForLocationOrPos(rt, z.id, z.location, order.center, 2500.0);
    if (site) {
        order.biome = biomeName(site->biome);
        if (site->role != SiteRole::None) order.siteRole = siteRoleName(site->role);
        order.placeName = site->name;  // its lore (camp_mind.hpp)
        order.siteId = site->id;
    } else if (const NodeIndex nn = rt.Graph().nearestNode(order.center); nn != kInvalidNode) {
        order.biome = biomeName(rt.Graph().node(nn).biome);
    } else {
        order.biome = "rural";
    }
    order.faction = "minutemen";
    order.safeRear = order.stage >= 2.0 && !z.underAttack && !rt.Sim().isFrontline(a_zone) &&
                     rt.Sim().threat().samplePoint(order.center).value < 0.15;
    if (const auto* anc = rt.AnchorOf(z.id)) {
        order.entrance = *anc;
    } else if (site) {
        if (const auto* siteAnc = rt.AnchorOf(site->id)) order.entrance = *siteAnc;
    }
    if (!rt.Vignettes().empty()) order.vignettes = &rt.Vignettes();
    return PlanCampFor(rt, order, rt.BalanceData().campKit("minutemen"), z.id, true);
}
}  // namespace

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
    order.biome = biomeName(node.biome);
    const Site* site = SiteForLocationOrPos(rt, node.id, node.location, node.pos, 1500.0);
    if (site && site->role != SiteRole::None) {
        order.siteRole = siteRoleName(site->role);
        order.stage = site->stage;
    }
    order.placeName = site ? site->name : node.name;  // its lore (camp_mind.hpp)
    if (site) order.siteId = site->id;
    order.settlements = static_cast<int>(rt.Sim().ownedSettlements().size());
    std::string faction = "gunners";
    if (a_enemy) {
        double best = 1e18;
        for (const auto& z : rt.Sim().threat().zones())
            if (!z.playerHeld && z.activity > 0.0 && distance(z.center, node.pos) < best) {
                best = distance(z.center, node.pos);
                faction = z.faction;
            }
        order.enemyHeading = rt.Sim().ourHeadingOf(node.pos);
        order.faction = faction;
    } else {
        order.enemyHeading = rt.Sim().frontHeadingOf(node.pos);
        order.faction = "minutemen";
        order.safeRear = order.stage >= 2.0 && !IsPointFrontline(rt, node.pos) &&
                         rt.Sim().threat().samplePoint(node.pos).value < 0.15;
    }
    if (const auto* anc = rt.AnchorOf(node.id)) {
        order.entrance = *anc;
    } else if (site) {
        if (const auto* siteAnc = rt.AnchorOf(site->id)) order.entrance = *siteAnc;
    }
    if (!rt.Vignettes().empty()) order.vignettes = &rt.Vignettes();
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
    EnsurePlacementShapes(rt);
    if (!order.vignettes && !rt.Vignettes().empty()) order.vignettes = &rt.Vignettes();
    if (!order.style) order.style = &rt.CampStyleData();
    if (!order.lore && !order.siteId.empty()) {
        if (const PlaceLore* pl = rt.PlaceLoreData().find(order.siteId)) {
            order.lore = pl;
            order.insideShare = rt.PlaceLoreData().insideShare(*pl);
        }
    }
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
    // the place's own things stand in for the kit's (place_lore.json)
    if (kit) items = campItemsForPlace(*kit, order.lore, [](std::uint32_t f) { return ShapeOfForm(f); });
    // what stands there read the way a soldier would (features.json): the camp's back to a
    // real wall, off the streets, banners on real walls; a wreck's hull is its deck, not a wall
    std::vector<Footprint> siteWalls, siteStreets;
    if (const auto& feat = rt.Features(); !feat.empty()) {
        siteWalls = feat.wallShapesNear(order.center, radius);
        siteStreets = feat.streetsNear(order.center, radius);
        order.walls = &siteWalls;
        order.streets = &siteStreets;
        dropHulls(obstacles, feat.decksNear(order.center, radius));
    }
    CampPlan plan = planCamp(ground, obstacles, roads, items, order, yards);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    Log("Camp plan " + label + ": " +
        (plan.ok ? "core " + std::to_string(static_cast<int>(plan.core.x)) + ", " +
                       std::to_string(static_cast<int>(plan.core.y)) + " z " + std::to_string(static_cast<int>(plan.coreZ)) +
                       " facing " + std::to_string(static_cast<int>(plan.facing)) + ", " +
                       std::to_string(plan.pieces.size()) + " pieces, " + std::to_string(plan.missing) + " of " +
                       std::to_string(plan.wanted) + " left out"
                 : plan.why) +
        "; " + std::to_string(fromEsm) + " + " + std::to_string(obstacles.size() - std::min(obstacles.size(), fromEsm)) + " obstacles (esm + " +
        std::to_string(scanned) + " loaded refs), " + std::to_string(static_cast<int>(ms)) + " ms");
    if (plan.ok && !plan.brief.reasons.empty()) {
        // the sergeant's thinking: what the place is, what stands round it, the war
        std::string line = "Camp brief " + label + " (" + (order.placeName.empty() ? "?" : order.placeName) + "): " +
                           campPostureName(plan.brief.posture) + ", " + bedLayoutName(plan.brief.beds) + ", fire " +
                           fireSpotName(plan.brief.fire) + (plan.brief.barrelFire ? " (barrel)" : "");
        for (const auto& r : plan.brief.reasons) line += "\n  - " + r;
        if (plan.bedsInside > 0) line += "\n  - " + std::to_string(plan.bedsInside) + " men sleep inside";
        Log(line);
    }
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
// Serialize automatic and manual payments while their Papyrus calls touch workbenches.
std::int32_t BeginCheckpointPayment(std::monostate) {
    std::scoped_lock lock(g_checkpointPaymentMutex);
    if (g_checkpointPaymentTicket != 0) return 0;
    if (g_nextCheckpointPaymentTicket == std::numeric_limits<std::int32_t>::max()) g_nextCheckpointPaymentTicket = 0;
    g_checkpointPaymentTicket = ++g_nextCheckpointPaymentTicket;
    return g_checkpointPaymentTicket;
}

void EndCheckpointPayment(std::monostate, std::int32_t a_ticket) {
    std::scoped_lock lock(g_checkpointPaymentMutex);
    if (g_checkpointPaymentTicket == a_ticket) g_checkpointPaymentTicket = 0;
}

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

// Check all automatic sites in order, reading each workbench/component pair once
// per pass. SendBuildConvoy still rechecks and debits the actual stock.
std::vector<RE::BSFixedString> AutoCheckpointPayers(std::monostate, std::vector<RE::BSFixedString> a_sites) {
    struct SitePayment {
        std::vector<TierMaterial> materials;
        std::vector<std::string> suppliers;
    };
    std::vector<SitePayment> plans;
    plans.reserve(a_sites.size());
    std::unordered_map<std::string, std::string> benchForms;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return {};
        for (const auto& site : a_sites) {
            SitePayment plan;
            if (const auto* tier = TierAt(rt.Sim().siteTier(site.c_str()))) plan.materials = tier->materials;
            plan.suppliers = rt.Sim().checkpointSuppliers(site.c_str());
            for (const auto& name : plan.suppliers) {
                if (benchForms.contains(name)) continue;
                const auto node = rt.Graph().find(name);
                if (node != kInvalidNode) benchForms.emplace(name, rt.Graph().node(node).form);
            }
            plans.push_back(std::move(plan));
        }
    }

    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return {};
    std::unordered_map<std::string, RE::TESObjectREFR*> benches;
    for (const auto& [name, form] : benchForms) {
        auto* ref = ResolveFormString(form);
        benches.emplace(name, ref ? ref->As<RE::TESObjectREFR>() : nullptr);
    }

    std::unordered_map<std::uint32_t, RE::BGSComponent*> parts;
    std::unordered_map<RE::TESObjectREFR*, std::unordered_map<std::uint32_t, std::uint32_t>> counts;
    std::vector<RE::BSFixedString> out;
    out.reserve(plans.size());
    for (const auto& plan : plans) {
        out.emplace_back("");
        if (plan.suppliers.empty() || !benches[plan.suppliers.front()]) continue;
        bool payable = true;
        for (const auto& material : plan.materials) {
            if (material.count == 0u) continue;
            const auto [part, newPart] = parts.try_emplace(material.component, nullptr);
            if (newPart) part->second = dh->LookupForm<RE::BGSComponent>(material.component, "Fallout4.esm");
            std::uint64_t total = 0;
            if (part->second) {
                for (const auto& supplier : plan.suppliers) {
                    auto* bench = benches[supplier];
                    if (!bench) continue;
                    auto [entry, uncached] = counts[bench].try_emplace(material.component, 0u);
                    if (uncached) bench->GetItemCount(entry->second, part->second, true);
                    total += entry->second;
                    if (total >= material.count) break;
                }
            }
            if (total < material.count) {
                payable = false;
                break;
            }
        }
        if (payable) out.back() = plan.suppliers.front().c_str();
    }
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
        changed |= rt.Sim().setCampActive(static_cast<std::size_t>(a_start) + k, a_active[k] != 0);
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
    for (std::size_t k = 0; k < a_seen.size() && static_cast<std::size_t>(a_start) + k < n; ++k) {
        const std::size_t si = static_cast<std::size_t>(a_start) + k;
        if (a_seen[k] != 0) rt.Sim().revealSite(sites[si].id);
    }
    InvalidateMapCaches();
}

void RevealSite(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    // he is near it, the Pip-Boy does not show it yet: a secret place stays one (learnSite)
    rt.Sim().learnSite(a_id.c_str(), KnowledgeLevel::Found, "Pip-Boy map");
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
    if (rt.Loaded())
        if (const auto* camp = rt.Sim().campById(a_node.c_str()); camp && camp->active)
            return rt.Sim().campLabel(*camp).c_str();
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    return !rt.Loaded() || n == kInvalidNode ? "" : RE::BSFixedString(rt.Sim().nodeDisplayName(n).c_str());
}

// [x, y, z] of a road node (roads.json), empty if unknown.
std::vector<float> NodePosition(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded())
        if (const auto* camp = rt.Sim().campById(a_node.c_str()); camp && camp->active)
            return {static_cast<float>(camp->pos.x), static_cast<float>(camp->pos.y), 0.0f};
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
// Returns FormIDs (never vector<TESForm*>: CommonLibF4 PackVariable crashes on unbound forms).
std::vector<std::int32_t> FilterSupplyFoods(std::monostate, std::vector<RE::TESForm*> a_forms) {
    std::vector<std::int32_t> out;
    out.reserve(a_forms.size());
    for (RE::TESForm* f : a_forms) {
        if (IsSupplyFoodForm(f) && f->GetFormID() != 0) {
            out.push_back(static_cast<std::int32_t>(f->GetFormID()));
        }
    }
    return out;
}

std::vector<std::int32_t> g_lastSupplyCounts;

// Main thread (bound non-threadsafe): reads workbench BGSInventoryList directly under its
// read lock, filters supply foods, and computes take counts in one call.
// Returns FormIDs (resolved via Game.GetForm in Papyrus) to avoid PackVariable<vector<TESForm*>> CTD.
std::vector<std::int32_t> ScanSupplyFoods(std::monostate, RE::TESObjectREFR* a_bench, float a_keep,
                                          std::int32_t a_scanMax, std::int32_t a_kindsMax) {
    std::vector<std::int32_t> out;
    std::vector<std::int32_t> counts;
    if (a_bench && a_bench->inventoryList && a_scanMax > 0 && a_kindsMax > 0) {
        auto* inv = a_bench->inventoryList;
        RE::BSAutoReadLock lock{inv->rwLock};
        std::int32_t scanned = 0;
        const float keep = std::clamp(a_keep, 0.0f, 1.0f);
        for (const auto& elem : inv->data) {
            if (scanned >= a_scanMax || static_cast<std::int32_t>(out.size()) >= a_kindsMax) break;
            RE::TESBoundObject* obj = elem.object;
            if (!IsSupplyFoodForm(obj) || obj->GetFormID() == 0) continue;
            ++scanned;
            std::int64_t have = 0;
            for (const auto* stack = elem.stackData.get(); stack; stack = stack->nextStack.get()) {
                have += static_cast<std::int64_t>(stack->count);
            }
            if (have <= 0) continue;
            const std::int64_t keepCount = static_cast<std::int64_t>(std::ceil(static_cast<double>(have) * keep));
            const std::int64_t take = have - keepCount;
            if (take > 0) {
                out.push_back(static_cast<std::int32_t>(obj->GetFormID()));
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

// Move and turn a new lobby guard in its current interior. The caller keeps the
// engine MoveTo fallback when the guard and player are not in the same room.
bool PlaceInteriorGuard(std::monostate, RE::Actor* a_guard, RE::Actor* a_player,
                        float a_dx, float a_dy, float a_dz, float a_heading) {
    if (!a_guard || a_guard->IsDeleted() || !a_player) return false;
    const auto* cell = a_player->GetParentCell();
    if (!cell || !cell->IsInterior() || a_guard->GetParentCell() != cell) return false;
    const auto& position = a_player->data.location;
    a_guard->SetPosition({position.x + a_dx, position.y + a_dy, position.z + a_dz}, true);
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    a_guard->SetAngleOnReference({0.0f, 0.0f, a_heading * kDegToRad});
    if (a_guard->Get3D()) a_guard->Update3DPosition(true);
    return true;
}

// Main thread (bound non-threadsafe): collects up to 64 precombine-safe vanilla enemy
// clutter FormIDs outdoors around (a_x, a_y) or in the current interior cell. Never
// mutates references inside cell iteration (Papyrus toggles them via DisableNoWait /
// EnableNoWait).
static std::vector<std::int32_t> ClutterNear(bool a_kept, float a_x, float a_y, float a_radius, bool a_wantDisable, bool a_interior) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& safe = a_kept ? rt.KeepClutter() : rt.SafeClutter();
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
        if (a_ref->extraList && (a_ref->extraList->HasType(RE::EXTRA_DATA_TYPE::kAliasInstanceArray) ||
                                 a_ref->extraList->HasType(RE::EXTRA_DATA_TYPE::kEnableStateParent))) {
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

std::vector<std::int32_t> SiteClutterRefs(std::monostate, float a_x, float a_y, float a_radius, bool a_wantDisable,
                                          bool a_interior) {
    return ClutterNear(false, a_x, a_y, a_radius, a_wantDisable, a_interior);
}

// Main thread: the super mutant camp building pieces near here (scrap sheets, beams, brackets
// over roof holes) that an older sweep took away: disabled ones, to be put back (2026-12-06: the
// sky showed through Faneuil Hall's ceiling where the sweep had taken their roof patches).
std::vector<std::int32_t> SiteClutterToPutBack(std::monostate, float a_x, float a_y, float a_radius, bool a_interior) {
    return ClutterNear(true, a_x, a_y, a_radius, false, a_interior);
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

// ------------------------------------------------------------- ballistic FX, environment, flags, navmesh, interior anchors

std::atomic<std::uint64_t> g_fxRngSeq{1};

std::mt19937_64 MakeFxRng(std::uint64_t a_salt) {
    const auto now = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const std::uint64_t seq = g_fxRngSeq.fetch_add(1u, std::memory_order_relaxed);
    return std::mt19937_64(now ^ (seq * 0x9E3779B97F4A7C15ull) ^ (a_salt * 0xBF58476D1CE4E5B9ull));
}

// Computes Fallout 4 SetAngle / PlaceRefTransform Euler angles (degrees) so an XMarkerHeading
// firing along its local +Y axis aims from (a_ox, a_oy, a_oz) directly to (a_tx, a_ty, a_tz).
// Creation Engine rotates local +Y by R_z(-yaw) * R_x(-pitch) -> (sin(yaw)*cos(pitch), cos(yaw)*cos(pitch), -sin(pitch)),
// matching balance.hpp pieceTiltSignX = -1.0 (negative angle.x pitches UP toward +Z).
void ComputeAimEulerDeg(double a_ox, double a_oy, double a_oz, double a_tx, double a_ty, double a_tz,
                        float& a_pitchDeg, float& a_yawDeg) {
    constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;
    const double dx = a_tx - a_ox;
    const double dy = a_ty - a_oy;
    const double dz = a_tz - a_oz;
    const double horiz = std::hypot(dx, dy);
    double yaw = std::atan2(dx, dy) * kRadToDeg;
    if (yaw < 0.0) yaw += 360.0;
    const double pitch = -std::atan2(dz, std::max(1e-6, horiz)) * kRadToDeg;
    a_pitchDeg = static_cast<float>(pitch);
    a_yawDeg = static_cast<float>(yaw);
}

// Returns 9 floats: [ox, oy, oz, pitchDeg, 0.0, yawDeg, tx, ty, tz].
std::vector<float> BattleVolleyVector(std::monostate, float a_bx, float a_by, float a_bz, float a_spread,
                                      float a_minElev, float a_maxElev) {
    constexpr double kTwoPi = 2.0 * 3.14159265358979323846;
    auto rng = MakeFxRng(static_cast<std::uint64_t>(std::llround(a_bx)) ^
                         (static_cast<std::uint64_t>(std::llround(a_by)) << 16));
    const double halfSpan = std::clamp(static_cast<double>(a_spread), 250.0, 1400.0) * 0.5;
    const double phi = std::uniform_real_distribution<double>(0.0, kTwoPi)(rng);
    const double dirX = std::sin(phi);
    const double dirY = std::cos(phi);
    const double perpX = dirY;
    const double perpY = -dirX;
    std::uniform_real_distribution<double> latDist(-halfSpan * 0.25, halfSpan * 0.25);

    const double ox = static_cast<double>(a_bx) - dirX * halfSpan + perpX * latDist(rng);
    const double oy = static_cast<double>(a_by) - dirY * halfSpan + perpY * latDist(rng);
    const double tx = static_cast<double>(a_bx) + dirX * halfSpan + perpX * latDist(rng);
    const double ty = static_cast<double>(a_by) + dirY * halfSpan + perpY * latDist(rng);

    double oGround = static_cast<double>(a_bz);
    double tGround = static_cast<double>(a_bz);
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        oGround = rt.Ground().at({ox, oy}, static_cast<double>(a_bz) + 600.0).value_or(a_bz);
        tGround = rt.Ground().at({tx, ty}, static_cast<double>(a_bz) + 600.0).value_or(a_bz);
    }

    const double minEl = std::max(40.0, static_cast<double>(a_minElev));
    const double maxEl = std::max(minEl + 40.0, static_cast<double>(a_maxElev));
    const double oz = oGround + std::uniform_real_distribution<double>(minEl, maxEl)(rng);
    const double tz = tGround + std::uniform_real_distribution<double>(60.0, 220.0)(rng);

    float pitchDeg = 0.0f;
    float yawDeg = 0.0f;
    ComputeAimEulerDeg(ox, oy, oz, tx, ty, tz, pitchDeg, yawDeg);
    return {static_cast<float>(ox), static_cast<float>(oy), static_cast<float>(oz),
            pitchDeg, 0.0f, yawDeg,
            static_cast<float>(tx), static_cast<float>(ty), static_cast<float>(tz)};
}

// Returns 6 floats: [ox, oy, oz, pitchDeg, 0.0, yawDeg] aiming steeply skyward (74..83 deg up).
std::vector<float> FlareAimVector(std::monostate, float a_x, float a_y, float a_z) {
    double groundZ = static_cast<double>(a_z);
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        groundZ = rt.Ground().at({static_cast<double>(a_x), static_cast<double>(a_y)},
                                 static_cast<double>(a_z) + 500.0).value_or(a_z);
    }
    auto rng = MakeFxRng(static_cast<std::uint64_t>(std::llround(a_x)) ^
                         (static_cast<std::uint64_t>(std::llround(a_y)) << 12));
    const double oz = groundZ + 110.0;
    const float yawDeg = static_cast<float>(std::uniform_real_distribution<double>(0.0, 360.0)(rng));
    // Negative angle.x pitches local +Y UP toward +Z.
    const float pitchDeg = -static_cast<float>(std::uniform_real_distribution<double>(74.0, 83.0)(rng));
    return {a_x, a_y, static_cast<float>(oz), pitchDeg, 0.0f, yawDeg};
}

// Returns 7 floats: [ox, oy, oz, pitchDeg, 0.0, yawDeg, batDist] from sky entry pointing down to target.
std::vector<float> ArtillerySkyArc(std::monostate, std::int32_t a_battle, float a_tx, float a_ty, float a_tz) {
    double tz = static_cast<double>(a_tz);
    bool hasBattery = false;
    Vec2 batPos{};
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        tz = rt.Ground().at({static_cast<double>(a_tx), static_cast<double>(a_ty)},
                            static_cast<double>(a_tz) + 400.0).value_or(a_tz);
        if (rt.Loaded()) {
            std::string batId = rt.Sim().firingBattery({static_cast<double>(a_tx), static_cast<double>(a_ty)});
            if (batId.empty() && a_battle > 0) {
                if (const Battle* b = rt.Sim().battle(static_cast<std::uint32_t>(a_battle))) {
                    batId = rt.Sim().firingBattery(b->pos);
                }
            }
            if (batId.empty()) batId = rt.Sim().balance().artilleryNode;
            if (!batId.empty()) {
                const NodeIndex bn = rt.Graph().find(batId);
                if (bn != kInvalidNode) {
                    batPos = rt.Graph().node(bn).pos;
                    hasBattery = true;
                }
            }
        }
    }

    double ux = 0.7071067811865475;
    double uy = -0.7071067811865475;  // south-east fallback (toward The Castle)
    double batDist = 18000.0;
    if (hasBattery) {
        const double dx = batPos.x - static_cast<double>(a_tx);
        const double dy = batPos.y - static_cast<double>(a_ty);
        const double d = std::hypot(dx, dy);
        if (d >= 1.0) {
            ux = dx / d;
            uy = dy / d;
            batDist = d;
        }
    }

    const double ox = static_cast<double>(a_tx) + ux * 1800.0;
    const double oy = static_cast<double>(a_ty) + uy * 1800.0;
    const double oz = tz + 2400.0;
    float pitchDeg = 0.0f;
    float yawDeg = 0.0f;
    ComputeAimEulerDeg(ox, oy, oz, static_cast<double>(a_tx), static_cast<double>(a_ty), tz, pitchDeg, yawDeg);
    return {static_cast<float>(ox), static_cast<float>(oy), static_cast<float>(oz),
            pitchDeg, 0.0f, yawDeg, static_cast<float>(batDist)};
}

// Main thread (bound non-threadsafe): reads live Sky weather, game hour, and Radio Freedom state,
// pushes them to LogisticsSim, and returns [weatherKind, radioOn, lightsWanted, gameHour].
std::vector<float> SyncEnvironment(std::monostate) {
    float gameHour = 12.0f;
    WeatherKind kind = WeatherKind::Clear;
    if (const auto* sky = RE::Sky::GetSingleton()) {
        gameHour = sky->currentGameHour;
        if (const auto* w = sky->currentWeather) {
            const std::uint32_t fid = w->GetFormID() & 0x00FFFFFFu;
            const auto flags = static_cast<std::uint8_t>(w->weatherData[11]);
            if (fid == 0x001C3D5Eu || fid == 0x00222394u || (flags & 0x18u) == 0x18u ||
                w->weatherSpellData[0].spell != nullptr || w->weatherSpellData[1].spell != nullptr) {
                kind = WeatherKind::Radstorm;
            } else if ((flags & 0xC4u) != 0u) {
                kind = WeatherKind::Rain;
            } else if (fid == 0x001C3473u || fid == 0x001BD481u || fid == 0x001CC186u ||
                       (w->fogData[1] > 1.0f && w->fogData[1] < 12000.0f) ||
                       (w->visibilityMult > 0.0f && w->visibilityMult < 0.7f)) {
                kind = WeatherKind::Fog;
            } else if ((flags & 0x02u) != 0u) {
                kind = WeatherKind::Overcast;
            }
        }
    }

    const bool radioEnabled = RE::RadioManager::QPlayerRadioEnabled();
    const float radioFreq = radioEnabled ? RE::RadioManager::QCurrentPlayerFreq() : 0.0f;
    const bool radioOn = radioEnabled && std::fabs(radioFreq - 105.0f) <= 0.5f;
    const bool lightsWanted = gameHour >= 18.5f || gameHour < 6.5f ||
                              static_cast<int>(kind) >= static_cast<int>(WeatherKind::Rain);

    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (rt.Loaded()) {
            rt.Sim().setWeather(kind);
            rt.Sim().setRadioFreedom(radioOn);
        }
    }
    return {static_cast<float>(static_cast<int>(kind)), radioOn ? 1.0f : 0.0f,
            lightsWanted ? 1.0f : 0.0f, gameHour};
}

bool IsCampLightFormId(std::uint32_t a_formId) {
    const std::uint32_t id = a_formId & 0x00FFFFFFu;
    switch (id) {
        case 0x0008E7C5u:
        case 0x0015A0A7u:
        case 0x0001D2C7u:
        case 0x000211EDu:
        case 0x000B3919u:
        case 0x000C5371u:
            return true;
        default:
            return false;
    }
}

bool IsCampLightForm(std::monostate, std::int32_t a_formId) {
    return IsCampLightFormId(static_cast<std::uint32_t>(a_formId));
}

struct CachedFlagSwap {
    std::int32_t entryKeyId = 0;
    std::uint32_t origRef = 0u;
    std::uint32_t cleanBase = 0u;
    bool isSwap = true;
    bool heldByUs = false;
    bool dress = false;  // our clean material swap goes on what we place
    bool cover = false;  // laid over a precombined flag (nothing of the game's is touched)
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float rx = 0.0f;
    float ry = 0.0f;
    float rz = 0.0f;
    float scale = 1.0f;
};
std::vector<CachedFlagSwap> g_flagSwapCache;

// ---------------------------------------------------------------- restoring places (2026-12-04)

namespace {
// The place being restored where the player is: outdoors the held place with restore entries
// nearest (a_x, a_y) within a_radius; inside, the held place whose entries are in this cell.
std::string RestoreSiteAt(Runtime& rt, float a_x, float a_y, float a_radius, RE::TESFormID a_cell) {
    const auto& sim = rt.Sim();
    std::string best;
    double bestDist = 0.0;
    for (const auto& e : rt.Flags()) {
        if (e.restoreKind < 0 || e.siteId.empty()) continue;
        double d = 0.0;
        if (a_cell != 0) {
            if (!e.interior || e.cellForm != a_cell) continue;
        } else {
            if (e.interior) continue;
            d = distance({e.x, e.y}, {static_cast<double>(a_x), static_cast<double>(a_y)});
            if (d > a_radius) continue;
        }
        if (!best.empty() && d >= bestDist) continue;
        if (!sim.restoreHeld(e.siteId)) continue;
        best = e.siteId;
        bestDist = d;
    }
    return best;
}
}  // namespace

// The held place being restored where the player stands ("" none). a_interior: the cell he
// is in decides (main thread: reads TES).
RE::BSFixedString RestoreHere(std::monostate, float a_x, float a_y, float a_radius, bool a_interior) {
    RE::TESFormID cell = 0u;
    if (a_interior) {
        auto* tes = RE::TES::GetSingleton();
        if (!tes || !tes->interiorCell) return "";
        cell = tes->interiorCell->GetFormID();
    }
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    return RestoreSiteAt(rt, a_x, a_y, a_radius, cell).c_str();
}

// One place's restoration: [held, next kind (-1 all done), waiting for materials, work toward
// the next 0..1, then done/total for flags, boards, lamps, paintings (8), then the stock of
// wood, steel, glass, copper, cloth (5), then materials on the way, then the reserve of each
// material (5), then done/total for debris and furniture (4, v40)]; empty if the place is unknown.
std::vector<float> RestoreStatus(std::monostate, RE::BSFixedString a_site) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& sim = rt.Sim();
    const RestorePlace* p = sim.restorePlace(a_site.c_str());
    if (!p) return {};
    std::vector<float> out;
    out.push_back(sim.restoreHeld(p->site) ? 1.0f : 0.0f);
    out.push_back(static_cast<float>(sim.nextRestoreKind(*p)));
    out.push_back(p->waiting ? 1.0f : 0.0f);
    out.push_back(static_cast<float>(std::clamp(p->work / std::max(0.05, rt.BalanceData().restoreHoursPerItem), 0.0, 1.0)));
    for (int k = 0; k < kRestoreKindsV38; ++k) {
        out.push_back(static_cast<float>(p->done[static_cast<std::size_t>(k)]));
        out.push_back(static_cast<float>(p->total[static_cast<std::size_t>(k)]));
    }
    for (int m = 0; m < MaterialCount; ++m) out.push_back(static_cast<float>(p->stock[static_cast<std::size_t>(m)]));
    out.push_back(static_cast<float>(sim.restoreMaterialsOnTheWay(p->site)));
    for (int m = 0; m < MaterialCount; ++m) out.push_back(static_cast<float>(sim.materialsReserve()[static_cast<std::size_t>(m)]));
    // the kinds added in v40 (debris, furniture) at the end, so the old places keep their numbers
    for (int k = kRestoreKindsV38; k < RestoreKindCount; ++k) {
        out.push_back(static_cast<float>(p->done[static_cast<std::size_t>(k)]));
        out.push_back(static_cast<float>(p->total[static_cast<std::size_t>(k)]));
    }
    return out;
}

// The site's name ("" unknown).
RE::BSFixedString RestoreName(std::monostate, RE::BSFixedString a_site) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const Site* s = rt.Sim().site(a_site.c_str());
    return s ? s->name.c_str() : a_site;
}

// Held places with things still to put back (or all back), for the Places page: site ids,
// those still at work first.
std::vector<RE::BSFixedString> RestorePlacesHeld(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    std::vector<std::string> busy, done;
    for (const auto& [id, p] : sim.restorePlaces()) {
        if (!sim.restoreHeld(id)) continue;
        (sim.nextRestoreKind(p) >= 0 ? busy : done).push_back(id);
    }
    for (const auto& id : busy) out.emplace_back(id.c_str());
    for (const auto& id : done) out.emplace_back(id.c_str());
    return out;
}

// Up to a_max work spots [x, y, z, kind] in the current interior or outside.
// The active job leads when it belongs here. Interior coordinates are local to their cell.
std::vector<float> RestoreCrewJobs(std::monostate, RE::BSFixedString a_site, std::int32_t a_max) {
    auto* tes = RE::TES::GetSingleton();
    if (!tes || a_max <= 0) return {};
    const auto* cell = tes->interiorCell;
    const RE::TESFormID cellId = cell ? cell->GetFormID() : 0u;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& sim = rt.Sim();
    const std::string site = a_site.c_str();
    const RestorePlace* p = sim.restorePlace(site);
    if (!p) return {};
    const RestoreItemId next = sim.nextRestoreItem(*p);
    const FlagSwapEntry* first = nullptr;
    std::vector<const FlagSwapEntry*> jobs;
    for (const auto& e : rt.Flags()) {
        if (e.restoreKind < 0 || e.siteId != site || e.interior != (cell != nullptr) ||
            (cell && e.cellForm != cellId) || p->isBack(e.restoreKind, e.restoreOrdinal) ||
            p->isSkipped(e.restoreKind, e.restoreOrdinal)) continue;
        if (e.restoreKind == next.kind && e.restoreOrdinal == next.ordinal) first = &e;
        else jobs.push_back(&e);
    }
    std::stable_sort(jobs.begin(), jobs.end(), [](const FlagSwapEntry* a, const FlagSwapEntry* b) {
        return a->restoreKind != b->restoreKind ? a->restoreKind < b->restoreKind : a->restoreOrdinal < b->restoreOrdinal;
    });
    if (first) jobs.insert(jobs.begin(), first);
    const std::size_t count = std::min(jobs.size(), static_cast<std::size_t>(std::min(a_max, 32)));
    std::vector<float> out;
    out.reserve(count * 4);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& e = *jobs[i];
        out.insert(out.end(), {static_cast<float>(e.x), static_cast<float>(e.y), static_cast<float>(e.z),
                               static_cast<float>(e.restoreKind)});
    }
    return out;
}

// The War Map's marks for places of ours being put back together: "x,y,state;" in world
// coordinates, state 1 the crew at work, 2 waiting for materials, 3 all put back.
RE::BSFixedString MapRestoreMarks(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& sim = rt.Sim();
    std::string out;
    char buf[64];
    for (const auto& [id, p] : sim.restorePlaces()) {
        if (!sim.restoreHeld(id)) continue;
        const int state = sim.nextRestoreKind(p) < 0 ? 3 : (p.waiting ? 2 : 1);
        std::snprintf(buf, sizeof(buf), "%d,%d,%d;", static_cast<int>(p.pos.x), static_cast<int>(p.pos.y), state);
        out += buf;
    }
    return out.c_str();
}

// What one more thing of a kind takes ("Wood 8, Steel 2"), the game's workshop costs.
RE::BSFixedString RestoreCostText(std::monostate, std::int32_t a_kind) {
    const auto cost = LogisticsSim::restoreCost(a_kind);
    std::string s;
    for (int m = 0; m < MaterialCount; ++m) {
        const double c = cost[static_cast<std::size_t>(m)];
        if (c <= 0.0) continue;
        if (!s.empty()) s += ", ";
        s += std::string(materialName(m)) + " " + std::to_string(static_cast<int>(c));
    }
    return s.c_str();
}

// A place's plan seen from above, for the Places page: [walls, streets, items, centre "x,y",
// radius]. Walls and streets "cx,cy,hx,hy,heading;" (features.json), items "x,y,kind,state;"
// (state 0 to do, 1 the crew's current job, 2 back), all relative to the centre (the middle
// of the place's things). A place whose things are indoors has no walls or streets.
namespace {
// The plan's things in the order last sent to the page (its index -> which thing).
std::vector<RestoreItemId> g_planRows;

// A thing's state for the page: 0 to do, 1 the crew's job now, 2 back, 3 left, 4 ordered first.
int ThingState(const LogisticsSim& sim, const RestorePlace& p, int kind, int ordinal) {
    if (p.isBack(kind, ordinal)) return 2;
    const RestoreItemId next = sim.nextRestoreItem(p);
    if (next.kind == kind && next.ordinal == ordinal) return 1;
    if (p.isSkipped(kind, ordinal)) return 3;
    if (std::find(p.first.begin(), p.first.end(), RestoreItemId{kind, ordinal}) != p.first.end()) return 4;
    return 0;
}
}  // namespace

std::vector<RE::BSFixedString> RestorePlan(std::monostate, RE::BSFixedString a_site) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    const std::string site = a_site.c_str();
    const RestorePlace* p = sim.restorePlace(site);
    if (!p) return out;
    plan3d::SetPlanSite(site);
    g_planRows.clear();
    struct Row { double x, y; int kind, ordinal; bool interior; };
    std::vector<Row> rows;
    for (const auto& e : rt.Flags())
        if (e.restoreKind >= 0 && e.siteId == site) rows.push_back({e.x, e.y, e.restoreKind, e.restoreOrdinal, e.interior});
    if (rows.empty()) return out;
    // A place with rooms we can open (interiors.json): the plan is its outside, with its doors;
    // the things inside are seen behind the doors. Else outdoors if any of its things are.
    const SiteInteriors* rooms = rt.Interiors(site);
    const bool withDoors = rooms && !rooms->doors.empty();
    bool outdoors = withDoors;
    for (const auto& r : rows) outdoors |= !r.interior;
    double cx = 0.0, cy = 0.0;
    int n = 0;
    for (const auto& r : rows)
        if (r.interior != outdoors) {
            cx += r.x;
            cy += r.y;
            ++n;
        }
    if (withDoors)
        for (const auto& d : rooms->doors) {
            cx += d.pos.x;
            cy += d.pos.y;
            ++n;
        }
    cx /= std::max(1, n);
    cy /= std::max(1, n);
    double radius = 0.0;
    std::string items;
    char buf[96];
    for (const auto& r : rows) {
        if (r.interior == outdoors) continue;
        const int state = ThingState(sim, *p, r.kind, r.ordinal);
        std::snprintf(buf, sizeof(buf), "%d,%d,%d,%d;", static_cast<int>(r.x - cx), static_cast<int>(r.y - cy), r.kind, state);
        items += buf;
        g_planRows.push_back({r.kind, r.ordinal});
        radius = std::max(radius, distance({r.x, r.y}, {cx, cy}));
    }
    // the doors: "x,y,things to do inside;" (the things of the room it leads to)
    std::string doors;
    if (withDoors)
        for (const auto& d : rooms->doors) {
            int todo = 0;
            for (const auto& e : rt.Flags())
                if (e.restoreKind >= 0 && e.interior && e.siteId == site && e.cellForm == d.cell &&
                    !p->isBack(e.restoreKind, e.restoreOrdinal))
                    ++todo;
            std::snprintf(buf, sizeof(buf), "%d,%d,%d;", static_cast<int>(d.pos.x - cx), static_cast<int>(d.pos.y - cy), todo);
            doors += buf;
            radius = std::max(radius, distance(d.pos, {cx, cy}));
        }
    radius = std::clamp(radius + 1200.0, 1500.0, 6000.0);
    std::string walls, streets;
    if (outdoors) {
        // only the place's own buildings: a wall whose nearest place is another one is that
        // place's (Faneuil Hall's plan drew the USS Constitution, landed 1950 away), and the
        // small boxes (crates, cars, rubble) only cluttered the plan
        auto ownWall = [&](const Footprint& f) {
            if (f.halfX * f.halfY < 64.0 * 64.0) return false;
            const Site* best = nullptr;
            double bestD = 0.0;
            for (const auto& o : sim.sites()) {
                const double d = distance(o.pos, f.center);
                if (!best || d < bestD) {
                    best = &o;
                    bestD = d;
                }
            }
            return !best || best->id == site;
        };
        auto boxes = [&](const std::vector<Footprint>& fs, std::string& to, bool walls) {
            for (const auto& f : fs) {
                if (walls && !ownWall(f)) continue;
                std::snprintf(buf, sizeof(buf), "%d,%d,%d,%d,%d;", static_cast<int>(f.center.x - cx), static_cast<int>(f.center.y - cy),
                              static_cast<int>(f.halfX), static_cast<int>(f.halfY), static_cast<int>(f.heading));
                to += buf;
            }
        };
        boxes(rt.Features().wallShapesNear({cx, cy}, radius), walls, true);
        boxes(rt.Features().streetsNear({cx, cy}, radius), streets, false);
    }
    std::snprintf(buf, sizeof(buf), "%d,%d", static_cast<int>(cx), static_cast<int>(cy));
    out.emplace_back(walls.c_str());
    out.emplace_back(streets.c_str());
    out.emplace_back(items.c_str());
    out.emplace_back(buf);
    out.emplace_back(std::to_string(static_cast<int>(radius)).c_str());
    out.emplace_back(doors.c_str());
    return out;
}

// The player's word about thing `a_index` of the plan last drawn (a_inside false) or of the
// room open in 3D (a_inside true): 0 fix it first, 1 leave it, 2 do it after all. Returns the
// thing's state after it (see ThingState), -1 no such thing.
std::int32_t RestoreOrderThing(std::monostate, bool a_inside, std::int32_t a_index, std::int32_t a_order) {
    RestoreItemId item;
    if (a_inside) {
        const auto t = plan3d::Thing(a_index);
        if (t.size() >= 2) item = {t[0], t[1]};
    } else if (a_index >= 0 && static_cast<std::size_t>(a_index) < g_planRows.size()) {
        item = g_planRows[static_cast<std::size_t>(a_index)];
    }
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !item.valid() || a_order < 0 || a_order > 2) return -1;
    auto& sim = rt.Sim();
    const std::string site = plan3d::PlanSite();
    if (!sim.orderRestore(site, item, static_cast<RestoreOrder>(a_order))) return -1;
    const RestorePlace* p = sim.restorePlace(site);
    const int state = p ? ThingState(sim, *p, item.kind, item.ordinal) : -1;
    Log("Restore order: " + site + " " + restoreKindName(item.kind) + " #" + std::to_string(item.ordinal) +
        (a_order == 0 ? " first" : a_order == 1 ? " left" : " wanted again") + " -> state " + std::to_string(state));
    return state;
}

// Thing `a_index` of the plan (a_inside false) or of the open room: [kind, state], empty if none.
std::vector<std::int32_t> RestoreThing(std::monostate, bool a_inside, std::int32_t a_index) {
    RestoreItemId item;
    if (a_inside) {
        const auto t = plan3d::Thing(a_index);
        if (t.size() >= 2) item = {t[0], t[1]};
    } else if (a_index >= 0 && static_cast<std::size_t>(a_index) < g_planRows.size()) {
        item = g_planRows[static_cast<std::size_t>(a_index)];
    }
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !item.valid()) return {};
    const RestorePlace* p = rt.Sim().restorePlace(plan3d::PlanSite());
    if (!p) return {};
    return {item.kind, ThingState(rt.Sim(), *p, item.kind, item.ordinal)};
}

// The room open in 3D: its caption ("" none open).
RE::BSFixedString Interior3DCaption(std::monostate) { return plan3d::Caption().c_str(); }

// A door clicked on the plan: its room opened in 3D in the plan's box ("" shown, else why not).
RE::BSFixedString Interior3DOpenDoor(std::monostate, std::int32_t a_door) { return plan3d::OpenFromPage(a_door).c_str(); }

// The plan's place's outside in 3D ("" shown, else why not); whether the view open is it.
RE::BSFixedString Interior3DOpenOutside(std::monostate) { return plan3d::OpenOutsideFromPage().c_str(); }
bool Interior3DIsOutside(std::monostate) { return plan3d::IsOutside(); }
RE::BSFixedString Interior3DSite(std::monostate) { return plan3d::ViewSite().c_str(); }
// Console: the 3D view's models shown as copies on / off.
void Plan3DClone(std::monostate) { plan3d::FlipClone(); }
// Console: cgf "DPLC:Plugin.Plan3DOption" "terrain" 1 (deferred, viewport, terrain, lights, copies, probe, meshes).
RE::BSFixedString Plan3DOption(std::monostate, RE::BSFixedString a_name, std::int32_t a_value) {
    return plan3d::Option(a_name.c_str(), a_value).c_str();
}

// The open room: one storey fewer shown each call, then all again; returns its caption.
RE::BSFixedString Interior3DFloors(std::monostate) {
    plan3d::Floors(0);
    return plan3d::Caption().c_str();
}

// Console: the 3D room view's camera turning the wrong way -> flip the rotation's layout.
void Plan3DFlip(std::monostate) { plan3d::FlipTranspose(); }

// A flags.json / restore.json entry within reach of a pass: outdoors within a_rad of (a_x, a_y),
// indoors in the active interior cell.
bool FlagEntryInReach(const FlagSwapEntry& e, float a_x, float a_y, double a_rad, bool a_interior,
                      RE::TESFormID a_interiorCellId) {
    if (a_interior) return e.interior && e.cellForm == a_interiorCellId;
    return !e.interior && distance({e.x, e.y}, {static_cast<double>(a_x), static_cast<double>(a_y)}) <= a_rad;
}

// Whether an entry should be up: its place or sector ours (or a post of ours there); a restored
// thing once the place is ours and its crew has put this one back (2026-12-04: they waited on
// the site's stage, which never grew for most places). Caller holds the runtime lock.
bool FlagEntryHeld(const LogisticsSim& a_sim, const FlagSwapEntry& e) {
    if (e.restoreKind >= 0) {
        return !e.siteId.empty() && e.restoreOrdinal >= 0 && a_sim.restoreHeld(e.siteId) &&
               a_sim.restoredItem(e.siteId, e.restoreKind, e.restoreOrdinal);
    }
    if (!e.siteId.empty()) {
        if (const Site* s = a_sim.site(e.siteId); s && s->owner == "us") return true;
        if (a_sim.ourPostAt(e.siteId) != nullptr) return true;
    }
    if (!e.zoneId.empty()) {
        const auto& zones = a_sim.threat().zones();
        const int zi = a_sim.findZone(e.zoneId);
        if (zi >= 0 && static_cast<std::size_t>(zi) < zones.size() && zones[static_cast<std::size_t>(zi)].playerHeld &&
            !zones[static_cast<std::size_t>(zi)].heldElsewhere)
            return true;
        if (a_sim.ourPostAt(e.zoneId) != nullptr) return true;
    }
    return false;
}

CachedFlagSwap MakeCachedFlag(std::int32_t a_key, const FlagSwapEntry& e, bool a_heldByUs) {
    return {a_key, e.ref, e.cleanForm, e.swap, a_heldByUs, e.dress, e.cover,
            static_cast<float>(e.x), static_cast<float>(e.y), static_cast<float>(e.z),
            static_cast<float>(e.rx), static_cast<float>(e.ry), static_cast<float>(e.rz), static_cast<float>(e.scale)};
}

// Main thread (bound non-threadsafe): filters loaded flags.json entries near (a_x, a_y) or
// inside the active interior cell and caches them for FlagSwapIds / FlagSwapTransform.
// Only the entries with something to do: held by us and not up yet (a_placedKeys are the
// entry keys the scripts have up), or up and no longer held. The scripts walked every entry
// in reach before, held or not (restore.json put hundreds round downtown Boston): seen
// 2026-11-29, 0.5-0.9 s a pass with nothing to place.
std::int32_t PrepareFlagSwaps(std::monostate, float a_x, float a_y, float a_radius, bool a_interior,
                              std::vector<std::int32_t> a_placedKeys) {
    std::sort(a_placedKeys.begin(), a_placedKeys.end());
    RE::TESFormID interiorCellId = 0u;
    if (a_interior) {
        auto* tes = RE::TES::GetSingleton();
        if (!tes || !tes->interiorCell) {
            std::scoped_lock lock(Runtime::Get().Mutex());
            g_flagSwapCache.clear();
            return 0;
        }
        interiorCellId = tes->interiorCell->GetFormID();
    }

    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    g_flagSwapCache.clear();
    if (!rt.Loaded()) return 0;

    const auto& sim = rt.Sim();
    const auto& flags = rt.Flags();
    const double rad = static_cast<double>(std::max(0.0f, a_radius));

    for (std::size_t i = 0; i < flags.size(); ++i) {
        const auto& e = flags[i];
        if (!FlagEntryInReach(e, a_x, a_y, rad, a_interior, interiorCellId)) continue;
        const bool heldByUs = FlagEntryHeld(sim, e);
        const auto key = static_cast<std::int32_t>(i + 1);
        const bool up = std::binary_search(a_placedKeys.begin(), a_placedKeys.end(), key);
        if (heldByUs == up) continue;  // up and held, or neither: nothing to do
        g_flagSwapCache.push_back(MakeCachedFlag(key, e, heldByUs));
    }
    return static_cast<std::int32_t>(g_flagSwapCache.size());
}

bool HasEnableParent(std::monostate, RE::TESObjectREFR* a_ref) {
    return a_ref && a_ref->extraList && a_ref->extraList->HasType(RE::EXTRA_DATA_TYPE::kEnableStateParent);
}

// Main thread (bound non-threadsafe): one flags pass in one call. PrepareFlagSwaps then
// FlagSwapIds / FlagSwapTransform for every row it found cost a script call each, and every
// row held but not placed came back each pass (seen 2026-12-05/06 near restored places:
// flags up to 1.98 s a pass). This returns only the rows to act on now, 6 ints each:
// [entryKey, origRefId, cleanFormId, isSwap 0/1, heldByUs 0/1, dress 0/1]: first what is up
// and no longer held (at most a_maxDrop), then what is held and not up, nearest first (at most
// a_maxAdd, and never more than a_maxUp up in all). A swap whose game ref is not loaded (or is
// deleted) is left out and costs nothing. The rows are kept for SpawnFlagRows, in this order.
std::vector<std::int32_t> FlagPassRows(std::monostate, float a_x, float a_y, float a_radius, bool a_interior,
                                       std::vector<std::int32_t> a_placedKeys, std::int32_t a_maxAdd,
                                       std::int32_t a_maxUp, std::int32_t a_maxDrop) {
    // 6 ints a row stay within a Papyrus array (128): 21 rows at most
    constexpr std::size_t kMaxRows = 21u;
    const std::size_t maxDrop = std::min<std::size_t>(static_cast<std::size_t>(std::max(0, a_maxDrop)), 10u);
    std::sort(a_placedKeys.begin(), a_placedKeys.end());
    RE::TESFormID interiorCellId = 0u;
    if (a_interior) {
        auto* tes = RE::TES::GetSingleton();
        if (!tes || !tes->interiorCell) {
            std::scoped_lock lock(Runtime::Get().Mutex());
            g_flagSwapCache.clear();
            return {};
        }
        interiorCellId = tes->interiorCell->GetFormID();
    }

    std::vector<CachedFlagSwap> drops;
    std::vector<std::pair<double, CachedFlagSwap>> adds;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        g_flagSwapCache.clear();
        if (!rt.Loaded()) return {};
        const auto& sim = rt.Sim();
        const auto& flags = rt.Flags();
        const double rad = static_cast<double>(std::max(0.0f, a_radius));
        static std::vector<bool> s_refLooked;  // each restore thing's game ref looked at once a run
        if (s_refLooked.size() != flags.size()) s_refLooked.assign(flags.size(), false);
        for (std::size_t i = 0; i < flags.size(); ++i) {
            const auto& e = flags[i];
            if (!FlagEntryInReach(e, a_x, a_y, rad, a_interior, interiorCellId)) continue;
            // a thing whose game ref has an enable parent cannot be taken away or swapped (the
            // engine refuses: "cannot disable an object with an enable state parent", seen
            // 2026-12-06 at Faneuil Hall): left for good, and not counted back
            if (e.swap && e.restoreKind >= 0 && e.restoreOrdinal >= 0 && !e.siteId.empty() && !s_refLooked[i]) {
                auto* form = RE::TESForm::GetFormByID(e.ref);
                if (auto* ref = form ? form->As<RE::TESObjectREFR>() : nullptr) {
                    s_refLooked[i] = true;
                    if (HasEnableParent({}, ref) &&
                        rt.Sim().restoreCannotFix(e.siteId, {e.restoreKind, e.restoreOrdinal})) {
                        char buf[96];
                        std::snprintf(buf, sizeof(buf), "Restore: %s %s #%d is tied to another (enable parent): left",
                                      e.siteId.c_str(), restoreKindName(e.restoreKind), e.restoreOrdinal);
                        Log(buf);
                    }
                }
            }
            const bool heldByUs = FlagEntryHeld(sim, e);
            const auto key = static_cast<std::int32_t>(i + 1);
            const bool up = std::binary_search(a_placedKeys.begin(), a_placedKeys.end(), key);
            if (heldByUs == up) continue;
            if (!heldByUs) {
                if (drops.size() < maxDrop) drops.push_back(MakeCachedFlag(key, e, false));
                continue;
            }
            const double dx = e.x - static_cast<double>(a_x);
            const double dy = e.y - static_cast<double>(a_y);
            adds.emplace_back(dx * dx + dy * dy, MakeCachedFlag(key, e, true));
        }
    }
    std::stable_sort(adds.begin(), adds.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<CachedFlagSwap> rows = std::move(drops);
    const std::size_t up = a_placedKeys.size();
    const std::size_t room = static_cast<std::size_t>(std::max(0, a_maxUp)) > up
                                 ? static_cast<std::size_t>(std::max(0, a_maxUp)) - up
                                 : 0u;
    const std::size_t addCap = std::min({static_cast<std::size_t>(std::max(0, a_maxAdd)), room, kMaxRows - rows.size()});
    std::size_t added = 0u;
    for (const auto& [d2, c] : adds) {
        if (added >= addCap) break;
        if (c.isSwap) {
            // the game's own ref (Fallout4.esm: its local FormID is its FormID) must be here
            auto* form = RE::TESForm::GetFormByID(c.origRef);
            auto* ref = form ? form->As<RE::TESObjectREFR>() : nullptr;
            if (!ref || ref->IsDeleted() || HasEnableParent({}, ref)) continue;
        }
        rows.push_back(c);
        ++added;
    }

    std::vector<std::int32_t> out;
    out.reserve(rows.size() * 6u);
    for (const auto& c : rows) {
        out.push_back(c.entryKeyId);
        out.push_back(static_cast<std::int32_t>(c.origRef));
        out.push_back(static_cast<std::int32_t>(c.cleanBase));
        out.push_back(c.isSwap ? 1 : 0);
        out.push_back(c.heldByUs ? 1 : 0);
        out.push_back(c.dress ? 1 : 0);
    }
    {
        std::scoped_lock lock(Runtime::Get().Mutex());
        g_flagSwapCache = std::move(rows);
    }
    return out;
}

std::vector<std::int32_t> FlagSwapIds(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= g_flagSwapCache.size()) return {};
    const auto& c = g_flagSwapCache[static_cast<std::size_t>(a_index)];
    return {c.entryKeyId, static_cast<std::int32_t>(c.origRef), static_cast<std::int32_t>(c.cleanBase),
            c.isSwap ? 1 : 0, c.heldByUs ? 1 : 0, c.dress ? 1 : 0, c.cover ? 1 : 0};
}

// The clean material swap's remap list is set once a game run (the form keeps it until the
// game quits; loading a save does not reset it). It was set again on every pass that dressed
// a flag: with restore.json's 121 remaps that was ~250 script calls a pass.
std::atomic<bool> g_cleanSwapSetUp{false};

bool CleanSwapIsSetUp(std::monostate) { return g_cleanSwapSetUp.load(); }

void MarkCleanSwapSetUp(std::monostate) { g_cleanSwapSetUp.store(true); }

// restore.json's material remaps (the game's painting material -> our cleaned one), added by
// the scripts to the clean material swap's list.
std::int32_t RestoreRemapCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<std::int32_t>(rt.RestoreRemaps().size());
}

RE::BSFixedString RestoreRemapSource(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& m = rt.RestoreRemaps();
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= m.size()) return "";
    return m[static_cast<std::size_t>(a_index)].first.c_str();
}

RE::BSFixedString RestoreRemapTarget(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& m = rt.RestoreRemaps();
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= m.size()) return "";
    return m[static_cast<std::size_t>(a_index)].second.c_str();
}

// DPLC.esp's material swap for the clean flags (balance cleanFlagSwap, local FormID; 0: none).
std::int32_t CleanFlagSwapId(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    return static_cast<std::int32_t>(rt.Sim().balance().cleanFlagSwap);
}

// DPLC.esp's restoration crew NPC for a job (balance crewCarpenter / crewLabourer / crewForeman,
// local FormIDs): 0 carpenter, 1 labourer, 2 foreman. 0: none (the plain Minutemen soldier).
std::int32_t CrewBaseId(std::monostate, std::int32_t a_job) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto& b = rt.Sim().balance();
    const std::uint32_t id = a_job == 1 ? b.crewLabourer : a_job == 2 ? b.crewForeman : b.crewCarpenter;
    return static_cast<std::int32_t>(id);
}

std::vector<float> FlagSwapTransform(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= g_flagSwapCache.size()) return {};
    const auto& c = g_flagSwapCache[static_cast<std::size_t>(a_index)];
    return {c.x, c.y, c.z, c.rx, c.ry, c.rz, c.scale};
}

// Read-only collection of loaded RE::NavMesh forms matching the current cell and exterior AABB.
void GatherLoadedNavMeshes(RE::TES* a_tes, float a_minX, float a_maxX, float a_minY, float a_maxY,
                           std::vector<const RE::NavMesh*>& a_out) {
    a_out.clear();
    if (!a_tes) return;
    const RE::TESObjectCELL* wantInterior = a_tes->interiorCell;

    auto consider = [&](RE::NavMesh* a_nm) {
        if (!a_nm || a_nm->IsDeleted() || !a_nm->Is(RE::ENUM_FORM_ID::kNAVM) || a_nm->vertices.empty()) return;
        const RE::TESObjectCELL* cell = a_nm->GetSaveParentCell();
        if (wantInterior) {
            if (cell != wantInterior) return;
        } else {
            if (cell && cell->IsInterior()) return;
            if (cell && !cell->IsAttached()) return;
            const auto& bmin = a_nm->meshGrid.gridBoundsMin;
            const auto& bmax = a_nm->meshGrid.gridBoundsMax;
            if (bmax.x <= bmin.x || bmax.y <= bmin.y) return;
            if (bmax.x < a_minX || bmin.x > a_maxX || bmax.y < a_minY || bmin.y > a_maxY) return;
        }
        a_out.push_back(a_nm);
    };

    bool usedFormArray = false;
    if (auto* dh = RE::TESDataHandler::GetSingleton()) {
        auto& arr = dh->GetFormArray<RE::NavMesh>();
        if (!arr.empty()) {
            usedFormArray = true;
            for (RE::NavMesh* nm : arr) consider(nm);
        }
    }
    if (!usedFormArray && a_tes->navMeshInfoMap) {
        auto* imap = a_tes->navMeshInfoMap;
        RE::BSAutoReadLock rlock{imap->mapLock};
        for (const auto& [navId, info] : imap->infoMap) {
            (void)info;
            if (auto* nm = RE::TESForm::GetFormByID<RE::NavMesh>(navId)) {
                consider(nm);
            }
        }
    }
}

// Main thread (bound non-threadsafe): read-only BSNavmesh::coverArray tactical cover query.
// Returns flat [x0, y0, z0, ...] standing spots offset behind cover edges facing a_enemyHeading (deg).
std::vector<float> TacticalCoverSpots(std::monostate, float a_x, float a_y, float a_z, float a_enemyHeading,
                                      std::int32_t a_count, float a_radius) {
    const std::size_t want = static_cast<std::size_t>(std::clamp(a_count, 1, 24));
    const float radius = std::clamp(a_radius, 180.0f, 4000.0f);
    const Vec2 enemyDir = headingForward(static_cast<double>(a_enemyHeading));

    struct CoverCandidate {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        double score = 0.0;
    };
    std::vector<CoverCandidate> candidates;

    auto* tes = RE::TES::GetSingleton();
    const bool outdoors = !tes || !tes->interiorCell;
    if (tes) {
        std::vector<const RE::NavMesh*> meshes;
        GatherLoadedNavMeshes(tes, a_x - radius, a_x + radius, a_y - radius, a_y + radius, meshes);
        for (const RE::NavMesh* nm : meshes) {
            const std::size_t nVerts = nm->vertices.size();
            for (const auto& edge : nm->coverArray) {
                if ((edge.data & 0x00000003u) != 0u) continue;  // skip interpolated/sub-edge entries
                const std::uint16_t iL = edge.vertexArray[0];
                const std::uint16_t iR = edge.vertexArray[1];
                if (iL >= nVerts || iR >= nVerts) continue;
                const std::uint32_t h5 = (edge.data >> 3) & 0x1Fu;
                if (h5 < 6u) continue;  // rejects h5 == 2 (LEDGE/DROPOFF) and non-cover

                const RE::NiPoint3& vL = nm->vertices[iL].location;
                const RE::NiPoint3& vR = nm->vertices[iR].location;
                const double edx = static_cast<double>(vR.x) - static_cast<double>(vL.x);
                const double edy = static_cast<double>(vR.y) - static_cast<double>(vL.y);
                const double len = std::hypot(edx, edy);
                if (len < 48.0) continue;

                const double mx = 0.5 * (static_cast<double>(vL.x) + static_cast<double>(vR.x));
                const double my = 0.5 * (static_cast<double>(vL.y) + static_cast<double>(vR.y));
                const double mz = 0.5 * (static_cast<double>(vL.z) + static_cast<double>(vR.z));
                if (std::fabs(mz - static_cast<double>(a_z)) > 450.0) continue;

                const double dist = std::hypot(mx - static_cast<double>(a_x), my - static_cast<double>(a_y));
                if (dist > static_cast<double>(radius)) continue;

                const double perpX = -edy / len;
                const double perpY = edx / len;
                const double align = std::fabs(perpX * enemyDir.x + perpY * enemyDir.y);
                if (align < 0.45) continue;

                double score = (h5 >= 16u) ? 4.5 : 3.0;
                score += 3.0 * align;
                const double prefDist = static_cast<double>(radius) * 0.45;
                score += 1.0 - std::min(1.0, std::fabs(dist - prefDist) / std::max(1.0, static_cast<double>(radius)));

                const float sx = static_cast<float>(mx - enemyDir.x * 32.0);
                const float sy = static_cast<float>(my - enemyDir.y * 32.0);
                candidates.push_back({sx, sy, static_cast<float>(mz), score});
            }
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const CoverCandidate& a, const CoverCandidate& b) { return a.score > b.score; });

    struct Spot3 {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };
    std::vector<Spot3> picked;
    picked.reserve(want);
    auto spacedEnough = [&](float px, float py) {
        for (const auto& s : picked) {
            const float dx = px - s.x;
            const float dy = py - s.y;
            if (dx * dx + dy * dy < 140.0f * 140.0f) return false;
        }
        return true;
    };

    for (const auto& c : candidates) {
        if (picked.size() >= want) break;
        if (!spacedEnough(c.x, c.y)) continue;
        picked.push_back({c.x, c.y, c.z});
    }

    // Outdoor fallback: fill remaining slots using GroundMap clear-spot sampling.
    if (outdoors && picked.size() < want) {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        const auto& ground = rt.Ground();
        if (ground.world && !ground.world->empty()) {
            auto rng = MakeFxRng(static_cast<std::uint64_t>(std::llround(a_x)) ^
                                 (static_cast<std::uint64_t>(std::llround(a_y)) << 20));
            std::uniform_real_distribution<double> angDist(0.0, 360.0);
            std::uniform_real_distribution<double> radDist(180.0, std::max(180.0, static_cast<double>(radius)));
            const std::size_t need = want - picked.size();
            for (std::size_t k = 0; k < need; ++k) {
                bool found = false;
                Spot3 fallbackDry{};
                bool hasDry = false;
                for (int tries = 0; tries < 24; ++tries) {
                    const Vec2 dir = headingForward(angDist(rng));
                    const double d = radDist(rng);
                    const Vec2 cand{static_cast<double>(a_x) + dir.x * d, static_cast<double>(a_y) + dir.y * d};
                    if (!spacedEnough(static_cast<float>(cand.x), static_cast<float>(cand.y))) continue;
                    if (const auto clearZ = ground.world->clearSpot(cand, static_cast<double>(a_z))) {
                        picked.push_back({static_cast<float>(cand.x), static_cast<float>(cand.y),
                                          static_cast<float>(*clearZ)});
                        found = true;
                        break;
                    }
                    if (!hasDry) {
                        if (const auto g = ground.world->groundAt(cand, static_cast<double>(a_z))) {
                            const auto w = ground.world->waterAt(cand);
                            if (!w || *g >= *w + 10.0) {
                                hasDry = true;
                                fallbackDry = {static_cast<float>(cand.x), static_cast<float>(cand.y),
                                               static_cast<float>(*g)};
                            }
                        }
                    }
                }
                if (!found && hasDry) {
                    picked.push_back(fallbackDry);
                }
            }
        }
    }

    std::vector<float> out;
    out.reserve(picked.size() * 3);
    for (const auto& s : picked) {
        out.push_back(s.x);
        out.push_back(s.y);
        out.push_back(s.z);
    }
    return out;
}

// Main thread (bound non-threadsafe): read-only exterior BSNavmesh preferred-pathing road waypoints
// along From -> To, with WorldMap::roadsNear fallback. Returns flat [x0, y0, z0, ...].
std::vector<float> RoadNavWaypoints(std::monostate, float a_fromX, float a_fromY, float a_toX, float a_toY,
                                    std::int32_t a_maxPoints) {
    const int maxPts = std::clamp(a_maxPoints, 1, 6);
    const double sdx = static_cast<double>(a_toX) - static_cast<double>(a_fromX);
    const double sdy = static_cast<double>(a_toY) - static_cast<double>(a_fromY);
    const double segLen = std::hypot(sdx, sdy);
    if (segLen < 300.0) return {};

    const double ux = sdx / segLen;
    const double uy = sdy / segLen;
    constexpr double kTMin = 0.08;
    constexpr double kTMax = 0.94;

    struct BinBest {
        bool has = false;
        double latDist = 1e18;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };
    std::vector<BinBest> bins(static_cast<std::size_t>(maxPts));

    auto offer = [&](double a_cx, double a_cy, double a_cz) {
        const double vx = a_cx - static_cast<double>(a_fromX);
        const double vy = a_cy - static_cast<double>(a_fromY);
        const double t = (vx * ux + vy * uy) / segLen;
        if (t < kTMin || t > kTMax) return;
        const double lat = std::fabs(vx * (-uy) + vy * ux);
        if (lat > 900.0) return;
        int bi = static_cast<int>(((t - kTMin) / (kTMax - kTMin)) * static_cast<double>(maxPts));
        bi = std::clamp(bi, 0, maxPts - 1);
        auto& slot = bins[static_cast<std::size_t>(bi)];
        if (!slot.has || lat < slot.latDist) {
            slot.has = true;
            slot.latDist = lat;
            slot.x = static_cast<float>(a_cx);
            slot.y = static_cast<float>(a_cy);
            slot.z = static_cast<float>(a_cz);
        }
    };

    auto* tes = RE::TES::GetSingleton();
    if (tes && !tes->interiorCell) {
        const float minX = std::min(a_fromX, a_toX) - 800.0f;
        const float maxX = std::max(a_fromX, a_toX) + 800.0f;
        const float minY = std::min(a_fromY, a_toY) - 800.0f;
        const float maxY = std::max(a_fromY, a_toY) + 800.0f;
        std::vector<const RE::NavMesh*> meshes;
        GatherLoadedNavMeshes(tes, minX, maxX, minY, maxY, meshes);
        for (const RE::NavMesh* nm : meshes) {
            const std::size_t nVerts = nm->vertices.size();
            for (const auto& tri : nm->triangles) {
                if ((tri.triangleFlags & 0x00000002u) == 0u) continue;  // PREFERRED_PATHING
                if ((tri.triangleFlags & 0x00000004u) != 0u) continue;  // WATER
                if ((tri.triangleFlags & 0x00040000u) != 0u) continue;  // DOOR_TRIANGLE
                if (tri.vertices[0] >= nVerts || tri.vertices[1] >= nVerts || tri.vertices[2] >= nVerts) continue;
                const auto& v0 = nm->vertices[tri.vertices[0]].location;
                const auto& v1 = nm->vertices[tri.vertices[1]].location;
                const auto& v2 = nm->vertices[tri.vertices[2]].location;
                const double cx = (static_cast<double>(v0.x) + static_cast<double>(v1.x) + static_cast<double>(v2.x)) / 3.0;
                const double cy = (static_cast<double>(v0.y) + static_cast<double>(v1.y) + static_cast<double>(v2.y)) / 3.0;
                const double cz = (static_cast<double>(v0.z) + static_cast<double>(v1.z) + static_cast<double>(v2.z)) / 3.0;
                offer(cx, cy, cz);
            }
        }
    }

    bool anyFound = false;
    for (const auto& b : bins) {
        if (b.has) {
            anyFound = true;
            break;
        }
    }

    if (!anyFound) {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (rt.Ground().world) {
            const Vec2 mid{0.5 * (static_cast<double>(a_fromX) + static_cast<double>(a_toX)),
                           0.5 * (static_cast<double>(a_fromY) + static_cast<double>(a_toY))};
            const auto segs = rt.Ground().world->roadsNear(mid, segLen * 0.5 + 600.0);
            for (const auto& seg : segs) {
                const Vec2 mp{0.5 * (seg.a.x + seg.b.x), 0.5 * (seg.a.y + seg.b.y)};
                const double mz = rt.Ground().at(mp, seg.zMax + 100.0).value_or(seg.zMax);
                offer(mp.x, mp.y, mz);
            }
        }
    }

    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(maxPts) * 3);
    for (const auto& b : bins) {
        if (!b.has) continue;
        out.push_back(b.x);
        out.push_back(b.y);
        out.push_back(b.z);
    }
    return out;
}

// Main thread (bound non-threadsafe): returns [x, y, z, heading, clearRadius] for a player-held
// interior cell matching interior_anchors.json, or empty if none applies.
std::vector<float> InteriorCampAnchorHere(std::monostate) {
    auto* tes = RE::TES::GetSingleton();
    if (!tes || !tes->interiorCell) return {};
    if (InteriorSectorState(std::monostate{}) != 1) return {};

    const RE::TESFormID cellId = tes->interiorCell->GetFormID();
    const RE::BGSLocation* cellLoc = tes->interiorCell->GetLocation();
    if (!cellLoc) {
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            cellLoc = player->GetCurrentLocation();
        }
    }

    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& zones = rt.Sim().threat().zones();
    const auto& anchors = rt.InteriorAnchors();

    auto zoneHeld = [&](const std::string& a_zoneId) -> bool {
        if (a_zoneId.empty()) return true;
        const int zi = rt.Sim().findZone(a_zoneId);
        return zi >= 0 && static_cast<std::size_t>(zi) < zones.size() &&
               zones[static_cast<std::size_t>(zi)].playerHeld && !zones[static_cast<std::size_t>(zi)].heldElsewhere;
    };

    const InteriorCampAnchor* match = nullptr;
    for (const auto& e : anchors) {
        if (e.cellForm == cellId && zoneHeld(e.zoneId)) {
            match = &e;
            break;
        }
    }
    if (!match && cellLoc) {
        for (const auto& e : anchors) {
            if (e.locationForm == 0u || !zoneHeld(e.zoneId)) continue;
            const auto* targetLoc = RE::TESForm::GetFormByID<RE::BGSLocation>(e.locationForm);
            if (targetLoc && Within(cellLoc, targetLoc)) {
                match = &e;
                break;
            }
        }
    }
    if (!match) return {};
    return {static_cast<float>(match->x), static_cast<float>(match->y), static_cast<float>(match->z),
            static_cast<float>(match->heading), static_cast<float>(match->clearRadius)};
}

// Where the people of a place we hold slept in this interior (place_lore.json: Bethesda's own
// beds), so our men take them: [x, y, z, heading] each; empty when the place is not ours or
// none is known here.
std::vector<float> InteriorBedsHere(std::monostate) {
    auto* tes = RE::TES::GetSingleton();
    if (!tes || !tes->interiorCell) return {};
    if (InteriorSectorState(std::monostate{}) != 1) return {};
    const RE::TESFormID cellId = tes->interiorCell->GetFormID();
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    std::vector<float> out;
    for (const auto& [id, place] : rt.PlaceLoreData().places)
        for (const auto& b : place.interiorBeds)
            if (b.cell == cellId && out.size() < 4 * 24) {
                out.push_back(static_cast<float>(b.x));
                out.push_back(static_cast<float>(b.y));
                out.push_back(static_cast<float>(b.z));
                out.push_back(static_cast<float>(b.heading));
            }
    return out;
}

// ------------------------------------------------------------- batch spawning & native workshops

std::uint32_t SpawnRefNative(RE::TESBoundObject* a_obj, float a_x, float a_y, float a_z,
                             float a_rxDeg, float a_ryDeg, float a_rzDeg, bool a_initiallyDisabled) {
    if (!a_obj) return 0u;
    auto* dh = RE::TESDataHandler::GetSingleton();
    auto* tes = RE::TES::GetSingleton();
    if (!dh || !tes) return 0u;

    RE::TESObjectCELL* interior = tes->interiorCell;
    RE::TESWorldSpace* world = nullptr;
    if (!interior) {
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (auto* cell = player->GetParentCell(); cell && cell->IsExterior() && cell->worldSpace) {
                world = cell->worldSpace;
            }
        }
        if (!world && tes->worldSpace) {
            world = tes->worldSpace;
        }
        if (!world) {
            world = RE::TESForm::GetFormByID<RE::TESWorldSpace>(0x0000003Cu);
        }
        if (!world) return 0u;
    }

    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    RE::NEW_REFR_DATA data;
    data.location = RE::NiPoint3{a_x, a_y, a_z};
    data.direction = RE::NiPoint3{a_rxDeg * kDegToRad, a_ryDeg * kDegToRad, a_rzDeg * kDegToRad};
    data.object = a_obj;
    data.interior = interior;
    data.world = interior ? nullptr : world;
    data.forcePersist = false;
    data.clearStillLoadingFlag = false;
    data.initializeScripts = true;
    data.initiallyDisabled = a_initiallyDisabled;

    auto handle = dh->CreateReferenceAtLocation(data);
    auto ref = handle.get();
    return ref ? ref->GetFormID() : 0u;
}

struct BatchSpawnPiece {
    std::uint32_t formId = 0u;
    bool placed = true;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float rxDeg = 0.0f;
    float ryDeg = 0.0f;
    float rzDeg = 0.0f;
    bool banner = false;  // hung on a wall of the game's (PlannedPiece::onWall): checked first
    PieceShape shape{};   // a banner's
    bool flag = false;    // a pole or a banner, ours or theirs: they keep kFlagSpacing (camp.hpp)
};

RE::BGSProjectile* LookupRaycastProjectile();

// A physics ray from a to b: the distance to the first hit along it; -1 nothing hit; -2 the
// physics cannot answer here (nothing loaded round the player).
float RayHitDistance(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    auto* proj = LookupRaycastProjectile();
    if (!player || player->IsDeleted() || !player->GetParentCell() || !player->Get3D() || !proj) return -2.0f;
    RE::bhkPickData pick;
    pick.SetStartEnd(a_from, a_to);
    RE::CombatUtilities::CalculateProjectileLOS(player, proj, pick);
    if (pick.pickFailed) return -2.0f;
    if (!pick.HasHit()) return -1.0f;
    const float frac = pick.GetHitFraction();
    if (!std::isfinite(frac) || frac < 0.0f || frac > 1.0f) return -1.0f;
    const float dx = a_to.x - a_from.x, dy = a_to.y - a_from.y, dz = a_to.z - a_from.z;
    return frac * std::sqrt(dx * dx + dy * dy + dz * dz);
}

// One rule for every banner of ours on a wall of the game's, at any camp or checkpoint: it hangs
// only where one flat surface stands behind the whole of it. Nine rays over its face (its own
// width and height, fitOnWall) say so; it is then moved and turned flat onto that wall. A pillar, a
// door frame, steps or an alcove behind a part of it, or nothing, and the spot is no wall for it.
// (Two rays above its top, as before, met the lintel over Faneuil Hall's boarded door and left
// the banner standing edge-on beside the door.)
BannerSpot FitWallBanner(BatchSpawnPiece& a_pc) {
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
    constexpr double kFront = 40.0, kReach = 160.0;
    const PieceShape& s = a_pc.shape;
    const float h = a_pc.rzDeg * kDegToRad;
    const double ux = std::sin(h), uy = std::cos(h);   // its +Y: into the wall
    const double rx = std::cos(h), ry = -std::sin(h);  // its +X: along it
    const double halfAcross = std::max(10.0, s.halfX * 0.92);
    const double low = s.minZ + 6.0, high = s.maxZ - 4.0;
    const double halfUp = std::max(10.0, (high - low) / 2.0), midUp = (high + low) / 2.0;
    std::array<double, 9> hits{};
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) {
            const double side = s.offX + halfAcross * (col - 1), up = midUp + halfUp * (row - 1);
            const double x = a_pc.x + rx * side, y = a_pc.y + ry * side, z = a_pc.z + up;
            const RE::NiPoint3 from{static_cast<float>(x - ux * kFront), static_cast<float>(y - uy * kFront), static_cast<float>(z)};
            const RE::NiPoint3 to{static_cast<float>(x + ux * kReach), static_cast<float>(y + uy * kReach), static_cast<float>(z)};
            const float d = RayHitDistance(from, to);
            if (d == -2.0f) return BannerSpot::CannotTell;
            if (d < 0.0f) return BannerSpot::NoWall;
            hits[static_cast<std::size_t>(row * 3 + col)] = d;
        }
    const WallFit fit = fitOnWall(hits, halfAcross, halfUp);
    if (!fit.ok) return BannerSpot::NoWall;
    const double back = std::max(0.0, s.offY + s.halfY) + 1.5;  // its back this far behind its origin
    const double shift = fit.depth - kFront - back;             // + the wall is further, - it is in the banner
    if (std::abs(shift) > kBannerShift) return BannerSpot::NoWall;
    a_pc.x += static_cast<float>(ux * shift);
    a_pc.y += static_cast<float>(uy * shift);
    a_pc.rzDeg += static_cast<float>(fit.turn);
    return BannerSpot::Hangs;
}

// The banners among the pieces hung by that rule (hangBanners): each where it was planned, else at
// the first spare spot with a real wall behind it, else left out (form 0); never within kFlagSpacing
// of a pole, of the guard hut's banner or of a banner already hung here. Logged with where each went.
void HangBanners(std::vector<BatchSpawnPiece>& a_work, const std::vector<PlannedPiece>& a_spares, const char* a_what) {
    std::vector<std::size_t> banners;
    std::vector<PlannedPiece> planned;
    std::vector<Vec2> fixed;  // the flags that stand whatever the walls are
    for (std::size_t i = 0; i < a_work.size(); ++i) {
        const auto& pc = a_work[i];
        if (!pc.placed || pc.formId == 0u) continue;
        const Vec2 pos{static_cast<double>(pc.x), static_cast<double>(pc.y)};
        if (pc.banner) {
            PlannedPiece at;
            at.placed = at.onWall = true;
            at.pos = pos;
            at.z = static_cast<double>(pc.z);
            at.heading = static_cast<double>(pc.rzDeg);
            banners.push_back(i);
            planned.push_back(at);
        } else if (pc.flag) {
            fixed.push_back(pos);
        }
    }
    if (banners.empty()) return;

    auto toSpot = [](BatchSpawnPiece& a_pc, const PlannedPiece& a_at) {
        a_pc.x = static_cast<float>(a_at.pos.x);
        a_pc.y = static_cast<float>(a_at.pos.y);
        a_pc.z = static_cast<float>(a_at.z);
        a_pc.rxDeg = 0.0f;
        a_pc.ryDeg = 0.0f;
        a_pc.rzDeg = static_cast<float>(a_at.heading);
    };
    std::size_t tried = 0;
    const auto hung = hangBanners(
        planned, a_spares, fixed,
        [&](std::size_t a_i, PlannedPiece& a_at) {
            BatchSpawnPiece at = a_work[banners[a_i]];
            toSpot(at, a_at);
            const BannerSpot spot = FitWallBanner(at);
            a_at.pos = {static_cast<double>(at.x), static_cast<double>(at.y)};
            a_at.heading = static_cast<double>(at.rzDeg);
            return spot;
        },
        &tried);

    int asPlanned = 0, elsewhere = 0, dropped = 0, unsure = 0;
    std::string where;
    for (std::size_t k = 0; k < banners.size(); ++k) {
        auto& pc = a_work[banners[k]];
        if (hung[k].spot == BannerSpot::Hangs) {
            ++(hung[k].asPlanned ? asPlanned : elsewhere);
            toSpot(pc, hung[k].at);
            char buf[96];
            std::snprintf(buf, sizeof buf, "; at (%.0f, %.0f, %.0f) facing %.0f", pc.x, pc.y, pc.z, pc.rzDeg);
            where += buf;
        } else {
            // never hung on trust: the physics not there to ask counts as no wall
            ++(hung[k].spot == BannerSpot::CannotTell ? unsure : dropped);
            pc.placed = false;
            pc.formId = 0u;
        }
    }
    Log(std::string(a_what) + " banners: " + std::to_string(banners.size()) + " planned, " + std::to_string(asPlanned) +
        " hung there, " + std::to_string(elsewhere) + " on another wall (" + std::to_string(tried) + " of " +
        std::to_string(a_spares.size()) + " tried), " + std::to_string(dropped) +
        " left out (no flat wall clear of the other flags), " + std::to_string(unsure) + " left out (walls not loaded)" + where);
}
// Main thread (bound non-threadsafe): spawns all pieces from the last PlanHeldCamp / PlanRearCamp
// in one native call. Returns spawned reference FormIDs in piece order (0 on failure).
std::vector<std::int32_t> SpawnHeldCampBatch(std::monostate, bool a_lightsOn) {
    std::vector<BatchSpawnPiece> work;
    std::vector<PlannedPiece> spares;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!g_camp || g_camp->pieces.empty()) return {};
        spares = g_camp->wallSpares;
        const auto& b = rt.BalanceData();
        const std::size_t count = std::min<std::size_t>(g_camp->pieces.size(), 128u);
        work.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& p = g_camp->pieces[i];
            work.push_back({p.form,
                            true,
                            static_cast<float>(p.at.pos.x),
                            static_cast<float>(p.at.pos.y),
                            static_cast<float>(p.at.z),
                            static_cast<float>(b.pieceTiltSignX * p.at.pitch),
                            static_cast<float>(b.pieceTiltSignY * p.at.roll),
                            static_cast<float>(p.at.heading)});
            work.back().flag = isFlagRole(p.role);
            if (p.at.onWall) {
                work.back().banner = true;
                work.back().shape = ShapeOfForm(p.form);
            }
        }
    }

    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return {};
    std::vector<std::int32_t> out;
    out.reserve(work.size());
    HangBanners(work, spares, "Camp");
    for (auto& pc : work) {
        if (pc.formId == 0u) {
            out.push_back(0);
            continue;
        }
        auto* form = dh->LookupForm(pc.formId, "Fallout4.esm");
        auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
        const bool disabled = IsCampLightFormId(pc.formId) && !a_lightsOn;
        const std::uint32_t refId =
            SpawnRefNative(obj, pc.x, pc.y, pc.z, pc.rxDeg, pc.ryDeg, pc.rzDeg, disabled);
        out.push_back(static_cast<std::int32_t>(refId));
    }
    return out;
}

// Main thread (bound non-threadsafe): spawns all placed pieces from the last PlanCheckpointSet
// in one native call. Returns spawned reference FormIDs in piece order (0 if omitted or failed).
std::vector<std::int32_t> SpawnCheckpointBatch(std::monostate, bool a_lightsOn) {
    std::vector<BatchSpawnPiece> work;
    std::vector<PlannedPiece> spares;
    std::vector<bool> cutsNavmesh;  // balance checkpointDynamicNavmesh: the block and barrier pieces
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!g_lastPlan) return {};
        const auto& res = g_lastPlan->res;
        const std::size_t count =
            std::min({res.plan.pieces.size(), res.forms.size(), std::size_t{128}});
        if (count == 0u) return {};
        const auto& b = rt.BalanceData();
        work.reserve(count);
        spares = res.plan.wallSpares;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& p = res.plan.pieces[i];
            work.push_back({res.forms[i],
                            p.placed,
                            static_cast<float>(p.pos.x),
                            static_cast<float>(p.pos.y),
                            static_cast<float>(p.z),
                            static_cast<float>(b.pieceTiltSignX * p.pitch),
                            static_cast<float>(b.pieceTiltSignY * p.roll),
                            static_cast<float>(p.heading)});
            if (p.onWall) {
                work.back().banner = true;
                work.back().shape = ShapeOfForm(res.forms[i]);
            }
            const CampRole role = postRoleOf(b, res.forms[i], PieceShape{});
            work.back().flag = isFlagRole(role);
            cutsNavmesh.push_back(b.checkpointDynamicNavmesh && (role == CampRole::Block || role == CampRole::Barrier));
        }
    }

    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return {};
    HangBanners(work, spares, "Checkpoint");
    std::vector<std::int32_t> out;
    out.reserve(work.size());
    for (std::size_t i = 0; i < work.size(); ++i) {
        const auto& pc = work[i];
        if (!pc.placed || pc.formId == 0u) {
            out.push_back(0);
            continue;
        }
        auto* form = dh->LookupForm(pc.formId, "Fallout4.esm");
        auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
        const bool disabled = IsCampLightFormId(pc.formId) && !a_lightsOn;
        const std::uint32_t refId =
            SpawnRefNative(obj, pc.x, pc.y, pc.z, pc.rxDeg, pc.ryDeg, pc.rzDeg, disabled);
        // the game cuts its navmesh round the barrier (TESObjectREFR::UpdateDynamicNavmesh,
        // IDs.h 2201206, as the workshop does for placed items), read-only for us
        if (refId != 0u && i < cutsNavmesh.size() && cutsNavmesh[i])
            if (auto* ref = RE::TESForm::GetFormByID<RE::TESObjectREFR>(refId)) ref->UpdateDynamicNavmesh(true);
        out.push_back(static_cast<std::int32_t>(refId));
    }
    return out;
}

// Main thread (bound non-threadsafe): general batch spawner for Fallout4.esm forms with
// flattened [x, y, z, rxDeg, ryDeg, rzDeg] transforms (capped at 120 refs).
std::vector<std::int32_t> SpawnRefsBatch(std::monostate, std::vector<std::int32_t> a_forms,
                                         std::vector<float> a_transforms, bool a_lightsOn) {
    const std::size_t count = std::min({a_forms.size(), a_transforms.size() / 6u, std::size_t{120}});
    if (count == 0u) return {};
    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return {};

    std::vector<std::int32_t> out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t formId = static_cast<std::uint32_t>(a_forms[i]);
        if (formId == 0u) {
            out.push_back(0);
            continue;
        }
        auto* form = dh->LookupForm(formId, "Fallout4.esm");
        auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
        const std::size_t base = i * 6u;
        const bool disabled = IsCampLightFormId(formId) && !a_lightsOn;
        const std::uint32_t refId = SpawnRefNative(obj, a_transforms[base], a_transforms[base + 1u],
                                                   a_transforms[base + 2u], a_transforms[base + 3u],
                                                   a_transforms[base + 4u], a_transforms[base + 5u],
                                                   disabled);
        out.push_back(static_cast<std::int32_t>(refId));
    }
    return out;
}

// Main thread (bound non-threadsafe): the state of each flag the scripts have up, in one call
// (asking each ref IsDeleted / GetPositionX / GetPositionY / Is3DLoaded from Papyrus waits a
// frame per call). Per ref: -1 gone (None or deleted), 0 out of reach (outdoors farther than
// a_radius from (a_x, a_y), or in an interior other than the one the player is in), 1 up
// without 3D, 2 up with its 3D loaded. An outdoor flag stays up while he is inside (its
// distance is checked again once he is out). The scripts take out-of-reach ones away a few a
// pass; every flag went at once on each cell change before (hundreds of script calls in one
// pass, and all placed again on the way out).
std::vector<std::int32_t> FlagRefStates(std::monostate, std::vector<RE::TESObjectREFR*> a_refs, float a_x, float a_y,
                                        float a_radius, bool a_interior) {
    const auto started = std::chrono::steady_clock::now();
    std::vector<std::int32_t> out;
    out.reserve(a_refs.size());
    const float r2 = a_radius * a_radius;
    const RE::TESObjectCELL* here = nullptr;
    if (auto* tes = RE::TES::GetSingleton()) here = tes->interiorCell;
    for (auto* ref : a_refs) {
        if (!ref || ref->IsDeleted()) {
            out.push_back(-1);
            continue;
        }
        const RE::TESObjectCELL* cell = ref->GetParentCell();
        if (cell && cell->IsInterior()) {
            if (!a_interior || (here && cell != here)) {
                out.push_back(0);
                continue;
            }
        } else if (!a_interior) {
            const float dx = ref->GetPositionX() - a_x;
            const float dy = ref->GetPositionY() - a_y;
            if (dx * dx + dy * dy > r2) {
                out.push_back(0);
                continue;
            }
        }
        out.push_back(ref->Get3D() ? 2 : 1);
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    if (elapsed >= 50) Log("FlagRefStates: " + std::to_string(a_refs.size()) + " refs in " + std::to_string(elapsed) + " ms");
    return out;
}

// Preflight recovery and load cleanup in one call. Papyrus keeps the original order of
// enabling each original, clearing its replacement's material, and deleting the replacement.
std::vector<std::int32_t> FlagRestoreStates(std::monostate, std::vector<RE::TESObjectREFR*> a_originals,
                                             std::vector<RE::TESObjectREFR*> a_cleans, std::vector<bool> a_swaps) {
    std::vector<std::int32_t> out(std::max(a_originals.size(), a_cleans.size()), 0);
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (i < a_originals.size() && i < a_swaps.size() && a_swaps[i] && a_originals[i] &&
            !HasEnableParent({}, a_originals[i])) out[i] |= 1;
        if (i < a_cleans.size() && a_cleans[i] && !a_cleans[i]->IsDeleted()) out[i] |= 2;
    }
    return out;
}

// Main thread (bound non-threadsafe): our clean flags (covers and restored things, not the
// swaps of the game's own refs) for the given rows of the last PrepareFlagSwaps, each at its
// place and turned, left disabled so the scripts set the material swap before it is shown.
// One call for all of them instead of PlaceAtMe + PlaceRefTransform each (about five frames a
// flag). Returns a FormID per row (0: a swap row, a bad row, or it failed); the scale is
// left to the scripts.
std::vector<std::int32_t> SpawnFlagRefs(std::monostate, std::vector<std::int32_t> a_rows) {
    std::vector<CachedFlagSwap> work;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        work.reserve(a_rows.size());
        for (const auto row : a_rows) {
            if (row < 0 || static_cast<std::size_t>(row) >= g_flagSwapCache.size()) {
                work.push_back({});
                continue;
            }
            work.push_back(g_flagSwapCache[static_cast<std::size_t>(row)]);
        }
    }
    auto* dh = RE::TESDataHandler::GetSingleton();
    std::vector<std::int32_t> out(work.size(), 0);
    if (!dh) return out;
    for (std::size_t i = 0; i < work.size() && i < 64u; ++i) {
        const auto& c = work[i];
        if (c.entryKeyId == 0 || c.isSwap || c.cleanBase == 0u) continue;
        auto* form = dh->LookupForm(c.cleanBase, "Fallout4.esm");
        auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
        out[i] = static_cast<std::int32_t>(SpawnRefNative(obj, c.x, c.y, c.z, c.rx, c.ry, c.rz, true));
    }
    return out;
}

// Main thread (bound non-threadsafe): what the given rows of the last FlagPassRows put up, in
// one call: our covers and restored things, and the clean stand-ins of swaps (the scripts
// placed those with PlaceAtMe + PlaceRefTransform + SetScale, several frames each), each at its
// place, turned and scaled. One to be dressed is left disabled so the scripts set the material
// swap before it is shown (the engine's own order); the rest are shown at once. Hiding the
// game's own ref of a swap stays with the scripts (DisableNoWait). Returns a FormID per row
// (0: debris to clear, a bad row, or it failed).
std::vector<std::int32_t> SpawnFlagRows(std::monostate, std::vector<std::int32_t> a_rows) {
    std::vector<CachedFlagSwap> work;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        work.reserve(a_rows.size());
        for (const auto row : a_rows) {
            if (row < 0 || static_cast<std::size_t>(row) >= g_flagSwapCache.size()) {
                work.push_back({});
                continue;
            }
            work.push_back(g_flagSwapCache[static_cast<std::size_t>(row)]);
        }
    }
    std::vector<std::int32_t> out(work.size(), 0);
    for (std::size_t i = 0; i < work.size() && i < 32u; ++i) {
        const auto& c = work[i];
        if (c.entryKeyId == 0 || !c.heldByUs || c.cleanBase == 0u) continue;
        // Fallout4.esm forms: the local FormID is the FormID
        auto* form = RE::TESForm::GetFormByID(c.cleanBase);
        auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
        const auto id = SpawnRefNative(obj, c.x, c.y, c.z, c.rx, c.ry, c.rz, c.dress);
        if (id == 0u) continue;
        if (c.scale > 0.05f && std::abs(c.scale - 1.0f) > 0.001f) {
            if (auto* ref = RE::TESForm::GetFormByID<RE::TESObjectREFR>(id)) ref->SetScale(c.scale);
        }
        out[i] = static_cast<std::int32_t>(id);
    }
    return out;
}

// Main thread (bound non-threadsafe): one actor of a_base per [x, y, z, heading degrees]
// quad, at most 30, in one call (each PlaceActorAtMe + MoveTo + Ground.Settle in Papyrus
// waits about five frames: a battle of 25 men took 4 s of script time). With a_onGround the
// actor stands on the real ground where ground.json knows it (outdoors in the Commonwealth,
// not under water, within 600 of the asked height). Returns [FormID or 0, 1 if on known
// ground else 0] per actor; the caller settles the unknown ones on the navmesh itself.
std::vector<std::int32_t> SpawnActorsBatch(std::monostate, RE::TESForm* a_base, std::vector<float> a_xyzh,
                                           bool a_onGround) {
    auto* npc = a_base ? a_base->As<RE::TESNPC>() : nullptr;
    const std::size_t count = std::min<std::size_t>(a_xyzh.size() / 4u, 30u);
    if (!npc || count == 0u) return {};

    struct Spot {
        float x, y, z, heading;
        bool known;
    };
    std::vector<Spot> spots;
    spots.reserve(count);
    bool commonwealth = false;
    if (auto* tes = RE::TES::GetSingleton(); tes && !tes->interiorCell) {
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            const auto* cell = player->GetParentCell();
            commonwealth = cell && cell->IsExterior() && cell->worldSpace && cell->worldSpace->GetFormID() == 0x3C;
        }
    }
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.BalanceData().nativeActorSpawn) return {};  // balance.json switch: the caller falls back
        const auto& ground = rt.Ground();
        for (std::size_t i = 0; i < count; ++i) {
            Spot s{a_xyzh[i * 4u], a_xyzh[i * 4u + 1u], a_xyzh[i * 4u + 2u], a_xyzh[i * 4u + 3u], false};
            if (a_onGround && commonwealth) {
                const Vec2 p{static_cast<double>(s.x), static_cast<double>(s.y)};
                const auto g = ground.at(p, static_cast<double>(s.z));
                const auto water = ground.waterAt(p);
                if (g && !(water && *g < *water + 10.0) && std::abs(*g - static_cast<double>(s.z)) <= 600.0) {
                    s.z = static_cast<float>(*g);
                    s.known = true;
                }
            }
            spots.push_back(s);
        }
    }
    std::vector<std::int32_t> out;
    out.reserve(count * 2u);
    for (const auto& s : spots) {
        const std::uint32_t id = SpawnRefNative(npc, s.x, s.y, s.z, 0.0f, 0.0f, s.heading, false);
        out.push_back(static_cast<std::int32_t>(id));
        out.push_back(id != 0u && s.known ? 1 : 0);
    }
    return out;
}

struct WorkshopAVs {
    RE::ActorValueInfo* owned = nullptr;
    RE::ActorValueInfo* safety = nullptr;
    RE::ActorValueInfo* happiness = nullptr;
    RE::ActorValueInfo* population = nullptr;
    RE::ActorValueInfo* artillery = nullptr;
    RE::ActorValueInfo* damageArtillery = nullptr;
};

WorkshopAVs ResolveWorkshopAVs() {
    WorkshopAVs out;
    auto* av = RE::ActorValue::GetSingleton();
    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!av) return out;
    out.owned = av->workshopPlayerOwned;
    out.safety = av->resourceSafety
                     ? av->resourceSafety
                     : (dh ? dh->LookupForm<RE::ActorValueInfo>(0x00000333u, "Fallout4.esm") : nullptr);
    out.happiness = av->resourceHappiness
                        ? av->resourceHappiness
                        : (dh ? dh->LookupForm<RE::ActorValueInfo>(0x00129157u, "Fallout4.esm") : nullptr);
    out.population = dh ? dh->LookupForm<RE::ActorValueInfo>(0x0012723Eu, "Fallout4.esm") : nullptr;
    out.artillery = av->resourceArtillery;
    out.damageArtillery = dh ? dh->LookupForm<RE::ActorValueInfo>(0x0012722Eu, "Fallout4.esm") : nullptr;
    return out;
}

std::mutex g_workshopMapMutex;
std::unordered_map<std::uint32_t, std::string> g_workshopNodeMap;
std::atomic<bool> g_gunsUnlocked{false};
std::atomic<bool> g_arsenalBenchResolved{false};
std::atomic<std::uint32_t> g_arsenalBenchFormId{0u};

std::string LookupWorkshopNodeId(std::uint32_t a_wsFormId) {
    if (a_wsFormId == 0u) return {};
    {
        std::scoped_lock lock(g_workshopMapMutex);
        if (!g_workshopNodeMap.empty()) {
            const auto it = g_workshopNodeMap.find(a_wsFormId);
            return it != g_workshopNodeMap.end() ? it->second : std::string{};
        }
    }
    std::vector<std::pair<std::string, std::string>> nodes;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return {};
        const auto& g = rt.Graph();
        for (NodeIndex i = 0; i < g.nodeCount(); ++i) {
            const auto& node = g.node(i);
            if (node.kind == NodeKind::Settlement) {
                nodes.emplace_back(node.id, node.form);
            }
        }
    }
    std::unordered_map<std::uint32_t, std::string> built;
    for (const auto& [id, formStr] : nodes) {
        if (auto* form = ResolveFormString(formStr)) {
            if (auto* ref = form->As<RE::TESObjectREFR>()) {
                built.emplace(ref->GetFormID(), id);
            }
        }
    }
    std::scoped_lock lock(g_workshopMapMutex);
    if (g_workshopNodeMap.empty()) {
        g_workshopNodeMap = std::move(built);
    }
    const auto it = g_workshopNodeMap.find(a_wsFormId);
    return it != g_workshopNodeMap.end() ? it->second : std::string{};
}

void RefreshSingleWorkshop(RE::TESObjectREFR* a_ws) {
    if (!a_ws || a_ws->IsDeleted()) return;
    const std::string nodeId = LookupWorkshopNodeId(a_ws->GetFormID());
    if (nodeId.empty()) return;

    const WorkshopAVs avs = ResolveWorkshopAVs();
    if (!avs.owned) return;
    if (a_ws->GetActorValue(*avs.owned) <= 0.5f) return;

    const float safety = avs.safety ? a_ws->GetActorValue(*avs.safety) : 0.0f;
    const float pop = avs.population ? a_ws->GetActorValue(*avs.population) : 0.0f;
    const float happy = avs.happiness ? a_ws->GetActorValue(*avs.happiness) : 50.0f;
    const float artVal = avs.artillery ? a_ws->GetActorValue(*avs.artillery) : 0.0f;
    const float dmgArtVal = avs.damageArtillery ? a_ws->GetActorValue(*avs.damageArtillery) : 0.0f;
    const bool hasGuns = avs.artillery && (artVal - dmgArtVal > 0.0f);

    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    auto& sim = rt.Sim();
    bool hadBattery = false;
    for (const auto& bat : sim.artilleryBatteries()) {
        if (sameId(bat.node, nodeId) && bat.built) {
            hadBattery = true;
            break;
        }
    }
    sim.setSettlementDefense(nodeId, safety, pop);
    sim.setSettlementHappiness(nodeId, happy);
    const bool gunsActive = g_gunsUnlocked.load(std::memory_order_relaxed) ||
                            sim.gunStatus() != LogisticsSim::GunStatus::None;
    if (gunsActive && avs.artillery) {
        sim.setSettlementArtillery(nodeId, hasGuns);
        if (!sameId(nodeId, sim.balance().artilleryNode) && hasGuns != hadBattery) {
            Log("Workshop sink: artillery battery " + std::string(hasGuns ? "online" : "offline") +
                " at " + nodeId);
        }
    }
    InvalidateMapCaches();
}

// Main thread (bound non-threadsafe): reads all settlement workshop ActorValues directly
// instead of polling WorkshopParentScript from Papyrus. Returns owned count, or -1 to fall back.
std::int32_t SyncWorkshopsNative(std::monostate, bool a_gunsUnlocked) {
    g_gunsUnlocked.store(a_gunsUnlocked, std::memory_order_relaxed);
    const WorkshopAVs avs = ResolveWorkshopAVs();
    if (!avs.owned) return -1;

    struct SettlementNodeForm {
        std::string id;
        std::string form;
    };
    std::vector<SettlementNodeForm> nodes;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return -1;
        const auto& g = rt.Graph();
        for (NodeIndex i = 0; i < g.nodeCount(); ++i) {
            const auto& node = g.node(i);
            if (node.kind == NodeKind::Settlement) {
                nodes.push_back({node.id, node.form});
            }
        }
    }

    struct OwnedSettlementUpdate {
        std::string id;
        float safety = 0.0f;
        float pop = 0.0f;
        float happy = 50.0f;
        bool hasGuns = false;
    };
    std::vector<std::string> ownedIds;
    std::vector<OwnedSettlementUpdate> updates;
    std::unordered_map<std::uint32_t, std::string> wsMap;
    ownedIds.reserve(nodes.size());
    updates.reserve(nodes.size());
    wsMap.reserve(nodes.size());

    for (const auto& n : nodes) {
        auto* form = ResolveFormString(n.form);
        auto* ws = form ? form->As<RE::TESObjectREFR>() : nullptr;
        if (!ws || ws->IsDeleted()) continue;
        wsMap.emplace(ws->GetFormID(), n.id);
        if (ws->GetActorValue(*avs.owned) <= 0.5f) continue;

        const float safety = avs.safety ? ws->GetActorValue(*avs.safety) : 0.0f;
        const float pop = avs.population ? ws->GetActorValue(*avs.population) : 0.0f;
        const float happy = avs.happiness ? ws->GetActorValue(*avs.happiness) : 50.0f;
        const bool hasGuns =
            a_gunsUnlocked && avs.artillery
                ? ((ws->GetActorValue(*avs.artillery) -
                    (avs.damageArtillery ? ws->GetActorValue(*avs.damageArtillery) : 0.0f)) > 0.0f)
                : false;
        ownedIds.push_back(n.id);
        updates.push_back({n.id, safety, pop, happy, hasGuns});
    }

    {
        std::scoped_lock mapLock(g_workshopMapMutex);
        g_workshopNodeMap = std::move(wsMap);
    }

    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    auto& sim = rt.Sim();
    sim.setOwnedSettlements(ownedIds);
    for (const auto& u : updates) {
        sim.setSettlementDefense(u.id, u.safety, u.pop);
        sim.setSettlementHappiness(u.id, u.happy);
        if (a_gunsUnlocked) {
            sim.setSettlementArtillery(u.id, u.hasGuns);
        }
    }
    InvalidateMapCaches();
    return static_cast<std::int32_t>(ownedIds.size());
}

// ------------------------------------------------------------- Tier A/B: raycast, audio, linked ref, rooftops, visual wires

RE::BGSProjectile* LookupRaycastProjectile() {
    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return nullptr;
    if (auto* proj = dh->LookupForm<RE::BGSProjectile>(0x00126030u, "Fallout4.esm")) {
        return proj;
    }
    return dh->LookupForm<RE::BGSProjectile>(0x0012602Cu, "Fallout4.esm");
}

// Main thread (bound non-threadsafe): live Havok vertical raycast via CombatUtilities::CalculateProjectileLOS
// overload 2 (bhkPickData). Returns hit Z in [a_z - down, a_z + up], or -1000000.0f on miss/unready.
float RaycastGround(std::monostate, float a_x, float a_y, float a_z, float a_up, float a_down) {
    constexpr float kNoGround = -1000000.0f;
    if (!std::isfinite(a_x) || !std::isfinite(a_y) || !std::isfinite(a_z) ||
        !std::isfinite(a_up) || !std::isfinite(a_down)) {
        return kNoGround;
    }
    const float up = std::clamp(a_up, 16.0f, 1500.0f);
    const float down = std::clamp(a_down, 32.0f, 2500.0f);

    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || player->IsDeleted() || !player->GetParentCell() || !player->Get3D()) {
        return kNoGround;
    }
    auto* proj = LookupRaycastProjectile();
    if (!proj) return kNoGround;

    RE::bhkPickData pickData;
    pickData.SetStartEnd(RE::NiPoint3{a_x, a_y, a_z + up}, RE::NiPoint3{a_x, a_y, a_z - down});
    RE::CombatUtilities::CalculateProjectileLOS(player, proj, pickData);
    if (pickData.pickFailed || !pickData.HasHit()) {
        return kNoGround;
    }
    const float frac = pickData.GetHitFraction();
    if (!std::isfinite(frac) || frac <= 0.0f || frac > 1.0f) {
        return kNoGround;
    }
    const float hitZ = (a_z + up) - (up + down) * frac;
    return std::clamp(hitZ, a_z - down, a_z + up);
}

// Main thread (bound non-threadsafe): Fallout4.esm forms set on the ground in one call, one
// [x, y, z, heading] each (at most 40): the known ground below z (ground.json), else a physics
// ray down from just above z (floors inside), else z. Nothing is set where the ground is under
// water. Shown at once. A FormID per piece, 0 where it was left out. (2026-12-04: a work crew
// placed piece by piece from the scripts took 1-3 s: five calls, a frame each, per piece.)
std::vector<std::int32_t> SpawnGroundedBatch(std::monostate, std::vector<std::int32_t> a_forms, std::vector<float> a_xyzh) {
    constexpr float kUnknown = -1000000.0f;
    const std::size_t count = std::min({a_forms.size(), a_xyzh.size() / 4u, std::size_t{40}});
    std::vector<std::int32_t> out;
    out.reserve(count);
    auto* dh = RE::TESDataHandler::GetSingleton();
    const auto* tes = RE::TES::GetSingleton();
    if (!dh || !tes) return out;
    const bool interior = tes->interiorCell != nullptr;
    for (std::size_t i = 0; i < count; ++i) {
        const float x = a_xyzh[i * 4u], y = a_xyzh[i * 4u + 1u], z = a_xyzh[i * 4u + 2u], h = a_xyzh[i * 4u + 3u];
        auto* form = a_forms[i] != 0 ? dh->LookupForm(static_cast<std::uint32_t>(a_forms[i]), "Fallout4.esm") : nullptr;
        auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
        if (!obj || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
            out.push_back(0);
            continue;
        }
        float gz = kUnknown;
        bool wet = false;
        if (!interior) {
            auto& rt = Runtime::Get();
            std::scoped_lock lock(rt.Mutex());
            const Vec2 p{static_cast<double>(x), static_cast<double>(y)};
            const auto& ground = rt.Ground();
            if (const auto g = ground.at(p, static_cast<double>(z) + 50.0)) {
                const auto water = ground.waterAt(p);
                wet = water && *g < *water + 10.0;
                gz = static_cast<float>(*g);
            }
        }
        if (wet) {
            out.push_back(0);
            continue;
        }
        if (gz <= kUnknown + 1.0f) gz = RaycastGround({}, x, y, z, 150.0f, 1500.0f);
        if (gz <= kUnknown + 1.0f) gz = z;
        out.push_back(static_cast<std::int32_t>(SpawnRefNative(obj, x, y, gz, 0.0f, 0.0f, h, false)));
    }
    return out;
}

// Main thread (bound non-threadsafe): live Havok 3D line-of-sight check between two points.
bool HasLineOfSight3D(std::monostate, float a_x1, float a_y1, float a_z1, float a_x2, float a_y2, float a_z2) {
    if (!std::isfinite(a_x1) || !std::isfinite(a_y1) || !std::isfinite(a_z1) ||
        !std::isfinite(a_x2) || !std::isfinite(a_y2) || !std::isfinite(a_z2)) {
        return false;
    }
    const float dx = a_x2 - a_x1;
    const float dy = a_y2 - a_y1;
    const float dz = a_z2 - a_z1;
    const float distSq = dx * dx + dy * dy + dz * dz;
    if (!std::isfinite(distSq)) return false;
    if (distSq < 16.0f) return true;
    if (distSq > 144000000.0f) return false;

    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || player->IsDeleted() || !player->GetParentCell() || !player->Get3D()) {
        return true;
    }
    auto* proj = LookupRaycastProjectile();
    if (!proj) return true;

    RE::bhkPickData pickData;
    pickData.SetStartEnd(RE::NiPoint3{a_x1, a_y1, a_z1}, RE::NiPoint3{a_x2, a_y2, a_z2});
    RE::CombatUtilities::CalculateProjectileLOS(player, proj, pickData);
    if (pickData.pickFailed || !pickData.HasHit()) {
        return true;
    }
    const float frac = pickData.GetHitFraction();
    return !std::isfinite(frac) || frac >= 0.96f;
}

// Main thread (bound non-threadsafe): plays a 3D positional Fallout4.esm sound descriptor at (x, y, z)
// with optional delay (ms) and static attenuation.
bool PlaySound3DAt(std::monostate, std::int32_t a_soundFormId, float a_x, float a_y, float a_z,
                   std::int32_t a_delayMs, std::int32_t a_attenuation) {
    if (a_soundFormId == 0 || !std::isfinite(a_x) || !std::isfinite(a_y) || !std::isfinite(a_z)) {
        return false;
    }
    auto* dh = RE::TESDataHandler::GetSingleton();
    auto* audio = RE::BSAudioManager::GetSingleton();
    if (!dh || !audio) return false;

    auto* sound = dh->LookupForm<RE::BGSSoundDescriptorForm>(static_cast<std::uint32_t>(a_soundFormId), "Fallout4.esm");
    if (!sound) return false;

    float dist = 0.0f;
    if (auto* player = RE::PlayerCharacter::GetSingleton(); player && !player->IsDeleted()) {
        const float dx = a_x - player->data.location.x;
        const float dy = a_y - player->data.location.y;
        const float dz = a_z - player->data.location.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (std::isfinite(d)) dist = d;
    }

    RE::BSSoundHandle handle;
    if (!audio->GetSoundHandle(handle, sound, dist, 0x1Au)) {
        return false;
    }
    handle.SetPosition(RE::NiPoint3{a_x, a_y, a_z});
    if (a_attenuation > 0) {
        handle.SetStaticAttenuation(static_cast<std::uint16_t>(std::min(a_attenuation, 10000)));
    }
    if (a_delayMs > 0) {
        return handle.PlayAfter(static_cast<std::uint32_t>(std::min(a_delayMs, 10000)));
    }
    return handle.Play();
}

// Main thread (bound non-threadsafe): plays distant artillery explosion delayed by speed of sound.
bool PlayDelayedArtilleryBoom(std::monostate, float a_x, float a_y, float a_z, float a_originDist) {
    if (!std::isfinite(a_x) || !std::isfinite(a_y) || !std::isfinite(a_z)) return false;
    const float originDist = std::isfinite(a_originDist) ? a_originDist : 0.0f;
    const int delayMs = static_cast<int>(std::clamp(originDist / 14.0f, 120.0f, 2200.0f));
    return PlaySound3DAt({}, static_cast<std::int32_t>(0x000628F6u), a_x, a_y, a_z, delayMs, 0);
}

// Main thread (bound non-threadsafe): plays a short 2D radio static + beacon cue chain.
bool PlayRadioCueChain(std::monostate, bool a_urgent) {
    auto* dh = RE::TESDataHandler::GetSingleton();
    auto* audio = RE::BSAudioManager::GetSingleton();
    if (!dh || !audio) return false;

    auto* radioStatic = dh->LookupForm<RE::BGSSoundDescriptorForm>(0x002408BDu, "Fallout4.esm");
    auto* beaconHeader = dh->LookupForm<RE::BGSSoundDescriptorForm>(0x001B5B2Fu, "Fallout4.esm");

    auto play2D = [&](RE::BGSSoundDescriptorForm* a_sound, std::uint32_t a_delayMs) -> bool {
        if (!a_sound) return false;
        RE::BSSoundHandle handle;
        if (!audio->GetSoundHandle(handle, a_sound, 0.0f, 0u)) return false;
        return a_delayMs > 0u ? handle.PlayAfter(a_delayMs) : handle.Play();
    };

    const bool firstOk = play2D(radioStatic, 0u);
    if (a_urgent) {
        (void)play2D(beaconHeader, 180u);
        (void)play2D(radioStatic, 480u);
    } else {
        (void)play2D(beaconHeader, 160u);
    }
    return firstOk;
}

// Main thread (bound non-threadsafe): assigns or clears a reference's default linked reference natively.
bool SetLinkedRefNative(std::monostate, RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_target) {
    if (!a_ref || a_ref->IsDeleted()) return false;
    if (a_target && a_target->IsDeleted()) a_target = nullptr;
    a_ref->SetLinkedRef(a_target, nullptr);
    return true;
}

// Main thread (bound non-threadsafe): each crew man against his work furniture in one call (the
// scripts asked IsDead, GetFurnitureReference and Is3DLoaded twice for every man on every crew
// pass; with men whose 3D never came, seen 2026-12-06, that was some 270 ms each pass). Per man:
// 0 gone or dead, 1 near enough to use the spot, 2 waiting for 3D, 3 at work, 4 needs to walk.
// A man still not at work on the second and the sixth pass in a row is logged with what he does
// instead: how far off he is, the package he follows, the furniture he is in, his weapon.
std::vector<std::int32_t> CrewSnapStates(std::monostate, std::vector<RE::Actor*> a_men, std::vector<RE::TESObjectREFR*> a_spots) {
    static std::unordered_map<std::uint32_t, int> s_idlePasses;  // main thread only
    std::unordered_map<std::uint32_t, int> idle;
    std::vector<std::int32_t> out;
    out.reserve(a_men.size());
    for (std::size_t i = 0; i < a_men.size(); ++i) {
        auto* man = a_men[i];
        auto* spot = i < a_spots.size() ? a_spots[i] : nullptr;
        if (!man || !spot || man->IsDeleted() || spot->IsDeleted() || man->IsDead(false)) {
            out.push_back(0);
            continue;
        }
        if (auto* proc = man->currentProcess) {
            const auto in = proc->GetOccupiedFurniture().get();
            if (in && in.get() == spot) {
                out.push_back(3);
                continue;
            }
        }
        if (!man->Get3D() || !spot->Get3D()) {
            out.push_back(2);
            continue;
        }
        const auto& from = man->data.location;
        const auto& to = spot->data.location;
        const auto* tes = RE::TES::GetSingleton();
        const bool roomMatches = !tes || !tes->interiorCell || man->GetParentCell() == spot->GetParentCell();
        const bool nearby = std::hypot(from.x - to.x, from.y - to.y) <= 84.0f && std::fabs(from.z - to.z) <= 32.0f;
        out.push_back(roomMatches && nearby ? 1 : 4);
        const auto id = man->GetFormID();
        const auto before = s_idlePasses.find(id);
        const int passes = before == s_idlePasses.end() ? 1 : before->second + 1;
        idle[id] = passes;
        if (passes == 2 || passes == 6) {
            std::uint32_t package = 0u, furniture = 0u;
            if (auto* proc = man->currentProcess) {
                if (proc->currentPackage.package) package = proc->currentPackage.package->GetFormID();
                if (const auto in = proc->GetOccupiedFurniture().get()) furniture = in->GetFormID();
            }
            char buf[256];
            std::snprintf(buf, sizeof buf,
                          "Crew man %08X not at work on pass %d: %.0f from his spot (%.0f up), package %08X, in furniture %08X, "
                          "weapon %s%s%s",
                          id, passes, std::hypot(from.x - to.x, from.y - to.y), to.z - from.z, package, furniture,
                          man->GetWeaponMagicDrawn() ? "drawn" : "down", man->IsInCombat() ? ", fighting" : "",
                          roomMatches ? "" : ", in another room");
            Log(buf);
        }
    }
    s_idlePasses = std::move(idle);
    return out;
}

// Main thread (bound non-threadsafe): each [x, y, z, heading] spot put on the loaded navmesh (read
// only), in one call: [x, y, z, 1] on it, or [x, y, z, 0] as asked when no navmesh is near (the
// caller then settles that one itself). A man placed one by one cost about five waits
// (PlaceActorAtMe, SetPosition, MoveToNearestNavmeshLocation, RefSpot, SetPosition again): with
// his spot known on the navmesh first it is two (seen 2026-12-06: a camp's ten men 1.6-1.9 s).
// A spot inside a walkable triangle (not water) within 300 up or down takes the triangle's height
// there; else the middle of the nearest such triangle within 250 across and 200 up or down.
std::vector<float> NavmeshSpots(std::monostate, std::vector<float> a_xyzh) {
    const std::size_t n = std::min<std::size_t>(a_xyzh.size() / 4u, 64u);
    std::vector<float> out;
    out.reserve(n * 4u);
    if (n == 0u) return out;
    struct Best {
        float x = 0, y = 0, z = 0;
        float score = 1e30f;  // inside: |dz|; nearest middle: 10000 + distance
        bool ok = false;
    };
    std::vector<Best> best(n);
    float minX = 1e30f, maxX = -1e30f, minY = 1e30f, maxY = -1e30f;
    for (std::size_t i = 0; i < n; ++i) {
        minX = std::min(minX, a_xyzh[i * 4u]);
        maxX = std::max(maxX, a_xyzh[i * 4u]);
        minY = std::min(minY, a_xyzh[i * 4u + 1u]);
        maxY = std::max(maxY, a_xyzh[i * 4u + 1u]);
    }
    if (auto* tes = RE::TES::GetSingleton()) {
        std::vector<const RE::NavMesh*> meshes;
        GatherLoadedNavMeshes(tes, minX - 300.0f, maxX + 300.0f, minY - 300.0f, maxY + 300.0f, meshes);
        for (const RE::NavMesh* nm : meshes) {
            const std::size_t nVerts = nm->vertices.size();
            for (const auto& tri : nm->triangles) {
                if ((tri.triangleFlags & 0x00000004u) != 0u) continue;  // WATER
                if (tri.vertices[0] >= nVerts || tri.vertices[1] >= nVerts || tri.vertices[2] >= nVerts) continue;
                const auto& a = nm->vertices[tri.vertices[0]].location;
                const auto& b = nm->vertices[tri.vertices[1]].location;
                const auto& c = nm->vertices[tri.vertices[2]].location;
                const float tminX = std::min({a.x, b.x, c.x}), tmaxX = std::max({a.x, b.x, c.x});
                const float tminY = std::min({a.y, b.y, c.y}), tmaxY = std::max({a.y, b.y, c.y});
                if (tmaxX < minX - 250.0f || tminX > maxX + 250.0f || tmaxY < minY - 250.0f || tminY > maxY + 250.0f) continue;
                const float det = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
                const float mx = (a.x + b.x + c.x) / 3.0f, my = (a.y + b.y + c.y) / 3.0f, mz = (a.z + b.z + c.z) / 3.0f;
                for (std::size_t i = 0; i < n; ++i) {
                    const float px = a_xyzh[i * 4u], py = a_xyzh[i * 4u + 1u], pz = a_xyzh[i * 4u + 2u];
                    if (px < tminX - 250.0f || px > tmaxX + 250.0f || py < tminY - 250.0f || py > tmaxY + 250.0f) continue;
                    auto& bs = best[i];
                    if (std::fabs(det) > 1e-3f && px >= tminX && px <= tmaxX && py >= tminY && py <= tmaxY) {
                        const float l1 = ((b.y - c.y) * (px - c.x) + (c.x - b.x) * (py - c.y)) / det;
                        const float l2 = ((c.y - a.y) * (px - c.x) + (a.x - c.x) * (py - c.y)) / det;
                        const float l3 = 1.0f - l1 - l2;
                        if (l1 >= -0.001f && l2 >= -0.001f && l3 >= -0.001f) {
                            const float z = l1 * a.z + l2 * b.z + l3 * c.z;
                            const float dz = std::fabs(z - pz);
                            if (dz <= 300.0f && dz < bs.score) bs = {px, py, z, dz, true};
                            continue;
                        }
                    }
                    const float d = std::hypot(mx - px, my - py);
                    if (d <= 250.0f && std::fabs(mz - pz) <= 200.0f && 10000.0f + d < bs.score) bs = {mx, my, mz, 10000.0f + d, true};
                }
            }
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const auto& bs = best[i];
        if (bs.ok) {
            out.insert(out.end(), {bs.x, bs.y, bs.z, 1.0f});
        } else {
            out.insert(out.end(), {a_xyzh[i * 4u], a_xyzh[i * 4u + 1u], a_xyzh[i * 4u + 2u], 0.0f});
        }
    }
    return out;
}

// Put invisible spawn anchors on confirmed navmesh spots in the camp anchor's grid
// square. Papyrus still creates each actor with PlaceActorAtMe in the same area.
std::vector<std::int32_t> HeldManMarkers(std::monostate, RE::TESObjectREFR* a_anchor,
                                         std::vector<float> a_nav, std::int32_t a_limit) {
    if (!a_anchor || a_limit <= 0) return {};
    const auto* cell = a_anchor->GetParentCell();
    auto* marker = a_anchor->GetObjectReference();
    if (!cell || !cell->IsExterior() || !marker) return {};
    const auto& origin = a_anchor->data.location;
    const auto& angle = a_anchor->data.angle;
    constexpr float kCellSize = 4096.0f;
    constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;
    const auto gridX = std::floor(origin.x / kCellSize);
    const auto gridY = std::floor(origin.y / kCellSize);
    const auto count = std::min(a_nav.size() / 4u, static_cast<std::size_t>(a_limit));
    std::vector<std::int32_t> out(count, 0);
    for (std::size_t i = 0; i < count; ++i) {
        const auto k = i * 4u;
        if (a_nav[k + 3u] <= 0.5f || std::floor(a_nav[k] / kCellSize) != gridX ||
            std::floor(a_nav[k + 1u] / kCellSize) != gridY) continue;
        out[i] = static_cast<std::int32_t>(SpawnRefNative(marker, a_nav[k], a_nav[k + 1u], a_nav[k + 2u],
            angle.x * kRadToDeg, angle.y * kRadToDeg, angle.z * kRadToDeg, false));
    }
    return out;
}

// A furniture origin alone can be on a balcony edge even when the actor's animation
// extends past it. Use loaded navigation and check the actual floor around it.
std::vector<std::int32_t> SpawnCrewBatch(std::monostate, std::vector<std::int32_t> a_forms,
                                       std::vector<float> a_xyzh, std::vector<bool> a_workSpots) {
    const std::size_t count = std::min({a_forms.size(), a_xyzh.size() / 4u, a_workSpots.size(), std::size_t{40}});
    std::vector<std::int32_t> out(count, 0);
    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return out;

    constexpr float kNoFloor = -999998.0f;
    constexpr std::array<std::array<float, 2>, 9> kOffsets{{
        {{0, 0}}, {{-120, 0}}, {{120, 0}}, {{0, -120}}, {{0, 120}},
        {{-160, -160}}, {{160, -160}}, {{-160, 160}}, {{160, 160}}
    }};
    // The spots come from the things to put back, at their own height: a street light's lamp,
    // a board high on a wall. The crew works from the floor under them (2026-12-11: every
    // piece of the crew refused at Faneuil Hall and Cabot House, the floor 500 below the lamps).
    {
        std::vector<float> lowered;
        std::vector<std::size_t> missed;
        for (std::size_t i = 0; i < count; ++i) {
            const auto row = i * 4u;
            const float floor = RaycastGround({}, a_xyzh[row], a_xyzh[row + 1], a_xyzh[row + 2], 48.0f, 1200.0f);
            if (floor > kNoFloor) {
                if (floor < a_xyzh[row + 2] - 56.0f) a_xyzh[row + 2] = floor;
            } else {
                missed.push_back(i);
                lowered.insert(lowered.end(), {a_xyzh[row], a_xyzh[row + 1], a_xyzh[row + 2] - 300.0f, 0.0f});
            }
        }
        // no answer from the ray (some interiors): the walkable floor up to 600 below
        if (!missed.empty()) {
            const auto floors = NavmeshSpots({}, lowered);
            for (std::size_t m = 0; m < missed.size() && m * 4u + 3u < floors.size(); ++m) {
                const auto row = missed[m] * 4u;
                if (floors[m * 4u + 3u] != 0.0f && floors[m * 4u + 2u] < a_xyzh[row + 2] - 56.0f &&
                    std::hypot(floors[m * 4u] - a_xyzh[row], floors[m * 4u + 1u] - a_xyzh[row + 1]) <= 64.0f)
                    a_xyzh[row + 2] = floors[m * 4u + 2u];
            }
        }
    }
    // Outside, a thing on a roof or high on a front (a lamp, a flag) with nowhere to walk beside it is
    // worked on from the street under it: the nearest walkable ground up to 900 below.
    if (const auto* tes = RE::TES::GetSingleton(); tes && !tes->interiorCell) {
        for (std::size_t i = 0; i < count; ++i) {
            const auto row = i * 4u;
            const float x = a_xyzh[row], y = a_xyzh[row + 1], z = a_xyzh[row + 2];
            const auto here = NavmeshSpots({}, {x, y, z, 0.0f});
            if (here.size() >= 4u && here[3] != 0.0f && here[2] <= z + 56.0f) continue;
            for (const float down : {300.0f, 600.0f, 900.0f}) {
                const auto under = NavmeshSpots({}, {x, y, z - down, 0.0f});
                if (under.size() < 4u || under[3] == 0.0f || under[2] > z) continue;
                a_xyzh[row] = under[0];
                a_xyzh[row + 1] = under[1];
                a_xyzh[row + 2] = under[2];
                break;
            }
        }
    }
    std::vector<float> candidates;
    std::vector<std::pair<std::size_t, std::size_t>> ranges(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto row = i * 4u;
        const std::size_t first = candidates.size();
        for (const auto& offset : kOffsets) {
            if (candidates.size() >= 64u * 4u) break;  // NavmeshSpots' batch limit
            candidates.insert(candidates.end(), {a_xyzh[row] + offset[0], a_xyzh[row + 1] + offset[1], a_xyzh[row + 2], 0.0f});
            if (!a_workSpots[i]) break;
        }
        ranges[i] = {first, candidates.size()};
    }
    const auto snapped = NavmeshSpots({}, candidates);
    std::vector<std::optional<RE::NiPoint3>> locations(count);
    // How far a refused piece got, for the log: -1 no floor / no navmesh near, 1 navmesh too high,
    // too low or too far, 2 a floor ray at another height, 3 not enough floor round it,
    // 4 another man's spot; 5 on water, 6 no such form, 7 the game would not place it.
    std::vector<int> stage(count, -1);
    for (std::size_t i = 0; i < count; ++i) {
        const auto row = i * 4u;
        const float x = a_xyzh[row], y = a_xyzh[row + 1], z = a_xyzh[row + 2];
        const auto [first, last] = ranges[i];
        if (!a_workSpots[i]) {
            const float ground = RaycastGround({}, x, y, z, 64.0f, 144.0f);
            if (ground > kNoFloor) {
                locations[i] = RE::NiPoint3{x, y, ground};
            } else if (first < last && snapped[first + 3] != 0.0f &&
                       snapped[first + 2] >= z - 144.0f && snapped[first + 2] <= z + 56.0f &&
                       std::hypot(snapped[first] - x, snapped[first + 1] - y) <= 64.0f) {
                locations[i] = RE::NiPoint3{snapped[first], snapped[first + 1], snapped[first + 2]};
            }
            continue;
        }
        for (std::size_t k = first; k < last; k += 4) {
            const float px = snapped[k], py = snapped[k + 1], pz = snapped[k + 2];
            if (snapped[k + 3] == 0.0f) continue;
            if (pz < z - 144.0f || pz > z + 56.0f || std::hypot(px - candidates[k], py - candidates[k + 1]) > 90.0f) {
                stage[i] = std::max(stage[i], 1);
                continue;
            }
            const float hit = RaycastGround({}, px, py, pz, 48.0f, 54.0f);
            if (hit > kNoFloor && std::fabs(hit - pz) > 24.0f) {
                stage[i] = std::max(stage[i], 2);
                continue;
            }
            const float ground = hit > kNoFloor ? hit : pz;
            const float radius = a_forms[i] == 0x00183AD4 ? 68.0f : 48.0f;
            // Some loaded interiors don't answer projectile floor raycasts. The
            // whole footprint must still lie on the same walkable layer there.
            const std::vector<float> feet{px + radius, py, pz, 0.0f, px - radius, py, pz, 0.0f,
                                          px, py + radius, pz, 0.0f, px, py - radius, pz, 0.0f};
            std::vector<float> missing;
            bool clear = true;
            for (std::size_t j = 0; j < feet.size() && clear; j += 4) {
                const float foot = RaycastGround({}, feet[j], feet[j + 1], ground, 32.0f, 56.0f);
                if (foot < kNoFloor) {
                    missing.insert(missing.end(), {feet[j], feet[j + 1], feet[j + 2], 0.0f});
                } else if (std::fabs(foot - ground) > 24.0f) {
                    clear = false;
                }
            }
            if (!clear) {
                stage[i] = std::max(stage[i], 3);
                continue;
            }
            const auto footing = NavmeshSpots({}, missing);
            for (std::size_t j = 0; j < footing.size() && clear; j += 4) {
                clear = footing[j + 3] != 0.0f && std::fabs(footing[j + 2] - pz) <= 28.0f &&
                        std::hypot(footing[j] - missing[j], footing[j + 1] - missing[j + 1]) <= 12.0f;
            }
            if (!clear) {
                stage[i] = std::max(stage[i], 3);
                continue;
            }
            bool occupied = false;
            for (std::size_t j = 0; j < i && !occupied; ++j) {
                if (!a_workSpots[j] || !locations[j]) continue;
                const auto& other = *locations[j];
                occupied = std::fabs(ground - other.z) <= 32.0f && std::hypot(px - other.x, py - other.y) < 84.0f;
            }
            if (occupied) {
                stage[i] = std::max(stage[i], 4);
                continue;
            }
            locations[i] = RE::NiPoint3{px, py, ground};
            break;
        }
    }
    // Probe the whole scene first so a ray cannot land on something we just placed.
    const auto* tes = RE::TES::GetSingleton();
    if (tes && !tes->interiorCell) {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        for (auto& location : locations) {
            if (!location) continue;
            const auto water = rt.Ground().waterAt({location->x, location->y});
            if (water && location->z < *water + 10.0f) {
                location.reset();
                stage[static_cast<std::size_t>(&location - locations.data())] = 5;
            }
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (!locations[i]) continue;
        // Untyped lookup, then As<>: the typed LookupForm<T> compares T::FORM_ID, and TESBoundObject
        // is a base class with none of its own, so it refused every piece.
        auto* any = dh->LookupForm(static_cast<std::uint32_t>(a_forms[i]), "Fallout4.esm");
        auto* form = any ? any->As<RE::TESBoundObject>() : nullptr;
        if (!form) {
            stage[i] = 6;
            continue;
        }
        const auto& pos = *locations[i];
        out[i] = static_cast<std::int32_t>(SpawnRefNative(form, pos.x, pos.y, pos.z, 0.0f, 0.0f, a_xyzh[i * 4u + 3u], false));
        if (out[i] == 0) stage[i] = 7;
    }
    // Every refused piece once in the log, with why (2026-12-11: "0 men, 0 pieces" at Faneuil
    // Hall and Garden Terrace after the floor fix, cause unknown).
    std::string refused;
    int placed = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (out[i] != 0) {
            ++placed;
            continue;
        }
        static constexpr const char* kWhy[] = {"navmesh too high, low or far", "floor ray at another height",
                                               "not enough floor round it", "another man's spot", "on water",
                                               "no such form", "not placed by the game"};
        const char* why = stage[i] >= 1 && stage[i] <= 7 ? kWhy[stage[i] - 1]
                          : a_workSpots[i]                ? "no navmesh near"
                                                          : "no floor under it";
        char row[160];
        std::snprintf(row, sizeof(row), "; %08X at (%.0f, %.0f, %.0f): %s", static_cast<std::uint32_t>(a_forms[i]),
                      a_xyzh[i * 4u], a_xyzh[i * 4u + 1u], a_xyzh[i * 4u + 2u], why);
        refused += row;
    }
    if (!refused.empty()) {
        std::string where;
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            char at[96];
            std::snprintf(at, sizeof(at), " (player at %.0f, %.0f, %.0f, %s)", player->data.location.x, player->data.location.y,
                          player->data.location.z, tes && tes->interiorCell ? "inside" : "outdoors");
            where = at;
        }
        Log("Crew pieces: " + std::to_string(placed) + " of " + std::to_string(count) + " placed" + where + refused);
    }
    return out;
}

// Main thread (bound non-threadsafe): who of a group can be set on the enemy, in one call (the
// scripts asked IsDead, two actor values and the foe's IsDead for every man when a battle
// began). Per man a sum: 0 gone or dead; else 1, +2 his aggression under 1 (back from a fall-back:
// set it again), +4 his confidence under 1 too, +8 his foe (a_against[i % count]) alive.
std::vector<std::int32_t> FightersState(std::monostate, std::vector<RE::Actor*> a_who, std::vector<RE::Actor*> a_against) {
    std::vector<std::int32_t> out;
    out.reserve(a_who.size());
    auto* av = RE::ActorValue::GetSingleton();
    for (std::size_t i = 0; i < a_who.size(); ++i) {
        auto* a = a_who[i];
        if (!a || a->IsDeleted() || a->IsDead(false)) {
            out.push_back(0);
            continue;
        }
        int s = 1;
        if (av && av->aggression && a->GetActorValue(*av->aggression) < 1.0f) {
            s += 2;
            if (av->confidence && a->GetActorValue(*av->confidence) < 1.0f) s += 4;
        }
        if (!a_against.empty()) {
            auto* foe = a_against[i % a_against.size()];
            if (foe && !foe->IsDeleted() && !foe->IsDead(false)) s += 8;
        }
        out.push_back(s);
    }
    return out;
}

// Main thread (bound non-threadsafe): each one's sex in one call: 0 man, 1 woman, -1 none or dead
// (the scripts asked IsDead, GetLeveledActorBase and GetSex for every man before a name was
// given: ~700 ms for a camp of ten, seen 2026-12-06 as HeldNames).
std::vector<std::int32_t> GroupSexes(std::monostate, std::vector<RE::Actor*> a_group) {
    std::vector<std::int32_t> out;
    out.reserve(a_group.size());
    for (auto* a : a_group) {
        if (!a || a->IsDeleted() || a->IsDead(false)) {
            out.push_back(-1);
            continue;
        }
        out.push_back(a->GetSex() == RE::SEX::kFemale ? 1 : 0);
    }
    return out;
}

// Main thread (bound non-threadsafe): a package's preferred speed, set in memory (the record in
// the plugin file is not touched; set again on every game load): 0 walk, 1 jog, 2 run, 3 fast
// walk. The Creation Kit shows no speed for the Travel template, and every package of ours came
// out at 2 (run): the march package is set to a walk this way (2026-12-06). Returns the speed
// it had, -1 for no package.
std::int32_t SetPackageSpeed(std::monostate, RE::TESPackage* a_package, std::int32_t a_speed) {
    if (!a_package || a_speed < 0 || a_speed > 3) return -1;
    const std::int32_t was = a_package->data.maxSpeed;
    a_package->data.maxSpeed = static_cast<std::int8_t>(a_speed);
    return was;
}

// Main thread (bound non-threadsafe): a whole group linked to a_target in one call (a column's
// leg cost five script calls a man: IsDead, IsInCombat, Find, SetLinkedRef, EvaluatePackage;
// seen 2026-12-06, 0.8-2.7 s a tick while a column was near). Per man: 0 gone or dead
// (untouched), 1 linked, 2 fighting: linked too when a_linkFighters, else its link cleared.
std::vector<std::int32_t> LinkGroupTo(std::monostate, std::vector<RE::Actor*> a_group, RE::TESObjectREFR* a_target,
                                      bool a_linkFighters) {
    std::vector<std::int32_t> out;
    out.reserve(a_group.size());
    if (a_target && a_target->IsDeleted()) a_target = nullptr;
    for (auto* a : a_group) {
        if (!a || a->IsDeleted() || a->IsDead(false)) {
            out.push_back(0);
            continue;
        }
        const bool fighting = a->IsInCombat();
        a->SetLinkedRef(fighting && !a_linkFighters ? nullptr : a_target, nullptr);
        out.push_back(fighting ? 2 : 1);
    }
    return out;
}

// Task thread (bound threadsafe): selects elevated rooftop watch perches near (x, y, z) facing enemyHeading.
// Returns flat [x, y, z, heading, ...] (4 floats per spot).
std::vector<float> RooftopWatchSpots(std::monostate, float a_x, float a_y, float a_z, float a_enemyHeading,
                                     std::int32_t a_count, float a_radius) {
    if (!std::isfinite(a_x) || !std::isfinite(a_y) || !std::isfinite(a_z) ||
        !std::isfinite(a_enemyHeading) || !std::isfinite(a_radius)) {
        return {};
    }

    const std::size_t want = static_cast<std::size_t>(std::clamp(a_count, 1, 16));
    const double radius = static_cast<double>(std::clamp(a_radius, 128.0f, 4000.0f));
    const double baseX = static_cast<double>(a_x);
    const double baseY = static_cast<double>(a_y);
    const double baseZ = static_cast<double>(a_z);
    const Vec2 enemyDir = headingForward(static_cast<double>(a_enemyHeading));
    double spotHeading = std::fmod(static_cast<double>(a_enemyHeading), 360.0);
    if (spotHeading < 0.0) spotHeading += 360.0;

    struct RoofCandidate {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        double heading = 0.0;
        double score = 0.0;
    };
    std::vector<RoofCandidate> candidates;

    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        const auto& world = rt.Ground().world;
        if (!world || world->rooftopCount() == 0u) return {};

        const auto slabs = world->rooftopsNear({baseX, baseY}, radius);
        candidates.reserve(slabs.size());
        for (const Footprint* f : slabs) {
            if (!f) continue;
            if (f->halfX < 64.0 || f->halfY < 64.0) continue;
            if (f->zMin < baseZ + 120.0 || f->zMin > baseZ + 1800.0) continue;

            const Vec2 slabRight = headingRight(f->heading);
            const Vec2 slabFwd = headingForward(f->heading);
            const double lx = enemyDir.x * slabRight.x + enemyDir.y * slabRight.y;
            const double ly = enemyDir.x * slabFwd.x + enemyDir.y * slabFwd.y;
            const double safeX = std::max(0.0, f->halfX - 48.0);
            const double safeY = std::max(0.0, f->halfY - 48.0);

            double px = 0.0;
            double py = 0.0;
            if (std::abs(lx) > 1e-6 || std::abs(ly) > 1e-6) {
                const double tx = std::abs(lx) > 1e-6 ? safeX / std::abs(lx) : 1e18;
                const double ty = std::abs(ly) > 1e-6 ? safeY / std::abs(ly) : 1e18;
                const double t = std::min(tx, ty);
                px = std::clamp(lx * t, -safeX, safeX);
                py = std::clamp(ly * t, -safeY, safeY);
            }

            const double wx = f->center.x + slabRight.x * px + slabFwd.x * py;
            const double wy = f->center.y + slabRight.y * px + slabFwd.y * py;
            const double dx = wx - baseX;
            const double dy = wy - baseY;
            const double dist = std::hypot(dx, dy);
            if (dist > radius) continue;

            const double wz = std::max(f->zMin, f->zMax);
            const double elevAdv = std::min(wz - baseZ, 900.0) / 300.0;
            const double areaScore = std::min(std::sqrt(4.0 * f->halfX * f->halfY), 800.0) / 400.0;
            const double sectorAlign = dist > 1.0 ? ((dx * enemyDir.x + dy * enemyDir.y) / dist) : 0.0;
            const double sectorScore = 1.5 * (sectorAlign + 1.0) * 0.5;
            const double prefDist = radius * 0.45;
            const double distScore = 1.0 - std::min(1.0, std::abs(dist - prefDist) / std::max(1.0, radius));
            const double score = elevAdv + areaScore + sectorScore + distScore;

            candidates.push_back({wx, wy, wz, spotHeading, score});
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const RoofCandidate& a, const RoofCandidate& b) { return a.score > b.score; });

    std::vector<RoofCandidate> picked;
    picked.reserve(want);
    for (const auto& c : candidates) {
        if (picked.size() >= want) break;
        bool tooClose = false;
        for (const auto& p : picked) {
            const double dx = c.x - p.x;
            const double dy = c.y - p.y;
            if (dx * dx + dy * dy < 350.0 * 350.0) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) continue;
        picked.push_back(c);
    }

    std::vector<float> out;
    out.reserve(picked.size() * 4u);
    for (const auto& p : picked) {
        out.push_back(static_cast<float>(p.x));
        out.push_back(static_cast<float>(p.y));
        out.push_back(static_cast<float>(p.z));
        out.push_back(static_cast<float>(p.heading));
    }
    return out;
}

// Main thread (bound non-threadsafe): spawns a pure visual BNDS bendable wire between two points
// without touching Workshop::ExtraData::PowerGrid or SplineUtils::ConnectSpline.
std::int32_t SpawnPowerWire(std::monostate, float a_x1, float a_y1, float a_z1,
                            float a_x2, float a_y2, float a_z2, float a_slack) {
    if (!std::isfinite(a_x1) || !std::isfinite(a_y1) || !std::isfinite(a_z1) ||
        !std::isfinite(a_x2) || !std::isfinite(a_y2) || !std::isfinite(a_z2)) {
        return 0;
    }
    const float dx = a_x2 - a_x1;
    const float dy = a_y2 - a_y1;
    const float dz = a_z2 - a_z1;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(len) || len < 32.0f || len > 2000.0f) {
        return 0;
    }

    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return 0;
    RE::TESForm* form = dh->LookupForm(0x00240C24u, "Fallout4.esm");  // BlackWireSpline01_Wind
    if (!form) {
        form = dh->LookupForm(0x0001D971u, "Fallout4.esm");           // BlackWireSpline01
    }
    auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
    if (!obj) return 0;

    const float mx = 0.5f * (a_x1 + a_x2);
    const float my = 0.5f * (a_y1 + a_y2);
    const float mz = 0.5f * (a_z1 + a_z2);
    const std::uint32_t refId = SpawnRefNative(obj, mx, my, mz, 0.0f, 0.0f, 0.0f, false);
    if (refId == 0u) return 0;

    auto* ref = RE::TESForm::GetFormByID<RE::TESObjectREFR>(refId);
    if (!ref) return 0;
    if (!ref->extraList) {
        ref->extraList = RE::make_smart<RE::ExtraDataList>();
    }
    if (ref->extraList) {
        float thickness = 1.5f;
        float slack = std::clamp(std::isfinite(a_slack) ? a_slack : 24.0f, 4.0f, 96.0f);
        RE::NiPoint3 halfExt{dx * 0.5f, dy * 0.5f, dz * 0.5f};
        bool detached = false;
        ref->extraList->SetBendableSplineInfo(&thickness, &slack, &halfExt, &detached);
        ref->RebuildBendableSpline(false, nullptr);
    }
    return static_cast<std::int32_t>(refId);
}

// Main thread (bound non-threadsafe): a camp's wires in one call: each of its lights (at most 4)
// to the nearest hub (generator, pylon...) 80-950 away, as StringCampPowerWires did with three
// script calls per camp piece (2026-12-04: 0.5-0.9 s of each camp placing). FormIDs of the
// wires spawned.
std::vector<std::int32_t> StringCampWires(std::monostate, std::vector<RE::TESObjectREFR*> a_refs) {
    struct End { RE::NiPoint3 at; float zOff; };
    std::vector<End> lights, hubs;
    for (auto* r : a_refs) {
        if (!r || r->IsDeleted()) continue;
        const auto* base = r->GetObjectReference();
        if (!base) continue;
        const RE::TESFormID fid = base->GetFormID();
        const RE::NiPoint3 p = r->data.location;
        switch (fid) {
            case 0x000B3918: case 0x000B3919: lights.push_back({p, 130.0f}); break;
            case 0x0008E7C5: case 0x0015A0A7: lights.push_back({p, 42.0f}); break;
            case 0x00030386: hubs.push_back({p, 105.0f}); break;
            case 0x00058837: hubs.push_back({p, 135.0f}); break;
            case 0x000192E0: hubs.push_back({p, 230.0f}); break;
            case 0x00064130: hubs.push_back({p, 175.0f}); break;
            case 0x001A90C4: hubs.push_back({p, 140.0f}); break;
            default: break;
        }
    }
    std::vector<std::int32_t> out;
    if (lights.empty() || hubs.empty()) return out;
    for (const auto& lt : lights) {
        if (out.size() >= 4u || a_refs.size() + out.size() >= 128u) break;
        const End* best = nullptr;
        float bestDist = 950.1f;
        for (const auto& hb : hubs) {
            const float dx = hb.at.x - lt.at.x, dy = hb.at.y - lt.at.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d >= 80.0f && d <= 950.0f && d < bestDist) {
                bestDist = d;
                best = &hb;
            }
        }
        if (!best) continue;
        const float slack = std::clamp(bestDist * 0.08f, 12.0f, 38.0f);
        const auto id = SpawnPowerWire({}, best->at.x, best->at.y, best->at.z + best->zOff, lt.at.x, lt.at.y,
                                       lt.at.z + lt.zOff, slack);
        if (id != 0) out.push_back(id);
    }
    return out;
}

std::uint32_t GetArsenalBenchFormId() {
    if (g_arsenalBenchResolved.load(std::memory_order_acquire)) {
        return g_arsenalBenchFormId.load(std::memory_order_relaxed);
    }
    std::string formStr;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return 0u;
        const NodeIndex n = rt.Graph().find(rt.Sim().balance().artilleryNode);
        if (n != kInvalidNode) {
            formStr = rt.Graph().node(n).form;
        }
    }
    std::uint32_t fid = 0u;
    if (!formStr.empty()) {
        if (auto* form = ResolveFormString(formStr)) {
            fid = form->GetFormID();
        }
    }
    if (fid == 0u) {
        fid = 0x00066EB6u;  // The Castle workbench fallback
    }
    g_arsenalBenchFormId.store(fid, std::memory_order_relaxed);
    g_arsenalBenchResolved.store(true, std::memory_order_release);
    return fid;
}

class WorkshopItemSink final :
    public RE::BSTEventSink<RE::Workshop::ItemPlacedEvent>,
    public RE::BSTEventSink<RE::Workshop::ItemDestroyedEvent>,
    public RE::BSTEventSink<RE::Workshop::ItemMovedEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(
        const RE::Workshop::ItemPlacedEvent& a_event,
        RE::BSTEventSource<RE::Workshop::ItemPlacedEvent>*) override {
        RefreshSingleWorkshop(a_event.workshop.get());
        return RE::BSEventNotifyControl::kContinue;
    }

    RE::BSEventNotifyControl ProcessEvent(
        const RE::Workshop::ItemDestroyedEvent& a_event,
        RE::BSTEventSource<RE::Workshop::ItemDestroyedEvent>*) override {
        RefreshSingleWorkshop(a_event.workshop.get());
        return RE::BSEventNotifyControl::kContinue;
    }

    RE::BSEventNotifyControl ProcessEvent(
        const RE::Workshop::ItemMovedEvent& a_event,
        RE::BSTEventSource<RE::Workshop::ItemMovedEvent>*) override {
        RefreshSingleWorkshop(a_event.workshop.get());
        return RE::BSEventNotifyControl::kContinue;
    }
};

class ArsenalContainerSink final : public RE::BSTEventSink<RE::TESContainerChangedEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(
        const RE::TESContainerChangedEvent& a_event,
        RE::BSTEventSource<RE::TESContainerChangedEvent>*) override {
        if (a_event.itemCount <= 0 || a_event.oldContainerFormID != 0x00000014u ||
            a_event.newContainerFormID == 0u) {
            return RE::BSEventNotifyControl::kContinue;
        }
        const std::uint32_t benchId = GetArsenalBenchFormId();
        if (benchId == 0u || a_event.newContainerFormID != benchId) {
            return RE::BSEventNotifyControl::kContinue;
        }
        RE::TESForm* base = RE::TESForm::GetFormByID(a_event.baseObjectFormID);
        if (!base) return RE::BSEventNotifyControl::kContinue;
        const CargoCategory cat = CategoryOf(base);
        if (cat != CargoCategory::Weapons && cat != CargoCategory::Ammo && cat != CargoCategory::Aid) {
            return RE::BSEventNotifyControl::kContinue;
        }
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return RE::BSEventNotifyControl::kContinue;
        if (rt.Sim().recordArsenalDeposit(cat, static_cast<std::uint32_t>(a_event.itemCount))) {
            InvalidateMapCaches();
            const char* catName = cat == CargoCategory::Weapons ? "weapons"
                                : cat == CargoCategory::Ammo    ? "ammo"
                                                                : "aid";
            Log("Arsenal deposit: " + std::to_string(a_event.itemCount) + " " + catName +
                " (kits " + Dec(rt.Sim().weapons()) + ", supplies " + Dec(rt.Sim().supplies()) + ")");
        }
        return RE::BSEventNotifyControl::kContinue;
    }
};

}  // namespace
int ZoneOfLocation(const LogisticsSim& a_sim, const RoadGraph& a_graph, const RE::BGSLocation* a_here) {
    if (!a_here) return -1;
    const auto& zones = a_sim.threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (!zones[i].skipped && LocationMatches(zones[i].location, a_here)) return static_cast<int>(i);
    for (NodeIndex n = 0; n < a_graph.nodeCount(); ++n) {
        const auto& node = a_graph.node(n);
        if (node.kind != NodeKind::Lair || node.location.empty() || !LocationMatches(node.location, a_here)) continue;
        const int zi = a_sim.zoneOfLair(n);
        if (zi >= 0 && static_cast<std::size_t>(zi) < zones.size() && !zones[static_cast<std::size_t>(zi)].skipped) return zi;
    }
    return -1;
}

void ResetCheckpointPayment() {
    std::scoped_lock lock(g_checkpointPaymentMutex);
    g_checkpointPaymentTicket = 0;
}

void RegisterWorldEventSinks() {
    static bool s_workshopRegistered = false;
    static WorkshopItemSink s_workshopSink;
    if (!s_workshopRegistered && IdIsGameCode(RE::ID::Workshop::RegisterForItemPlaced, "Workshop item sinks") &&
        IdIsGameCode(RE::ID::Workshop::RegisterForItemDestroyed, "Workshop item sinks") &&
        IdIsGameCode(RE::ID::Workshop::RegisterForItemMoved, "Workshop item sinks")) {
        RE::Workshop::RegisterForItemPlaced(&s_workshopSink);
        RE::Workshop::RegisterForItemDestroyed(&s_workshopSink);
        RE::Workshop::RegisterForItemMoved(&s_workshopSink);
        s_workshopRegistered = true;
        Log("Registered Workshop item placed/destroyed/moved sinks");
    }

    static bool s_arsenalRegistered = false;
    static ArsenalContainerSink s_arsenalSink;
    if (!s_arsenalRegistered) {
        if (auto* src = IdIsGameCode(RE::ID::TESContainerChangedEvent::GetEventSource, "TESContainerChangedEvent sink (Castle arsenal)") ? RE::TESContainerChangedEvent::GetEventSource() : nullptr) {
            src->RegisterSink(&s_arsenalSink);
            s_arsenalRegistered = true;
            Log("Registered TESContainerChangedEvent sink for Castle arsenal deposits");
        }
    }
}

void ClearFootholdsRead() {
    g_footholdsRead = false;
    g_lastSupplyCounts.clear();
    g_flagSwapCache.clear();
    g_lastPlan.reset();
    g_camp.reset();
    g_gunsUnlocked.store(false, std::memory_order_relaxed);
    g_arsenalBenchResolved.store(false, std::memory_order_release);
    g_arsenalBenchFormId.store(0u, std::memory_order_release);
    std::scoped_lock lock(g_workshopMapMutex);
    g_workshopNodeMap.clear();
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
    BIND_TASK(CaptiveFaction);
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
    BIND_TASK(CheckpointDressing);
    BIND_MAIN(Plan3DTest);
    BIND_MAIN(Plan3DFlip);
    BIND_MAIN(RestoreOrderThing);
    BIND_MAIN(RestoreThing);
    BIND_MAIN(Interior3DCaption);
    BIND_MAIN(Interior3DFloors);
    BIND_MAIN(Interior3DOpenDoor);
    BIND_MAIN(Interior3DOpenOutside);
    BIND_MAIN(Interior3DIsOutside);
    BIND_MAIN(Interior3DSite);
    BIND_MAIN(Plan3DClone);
    BIND_MAIN(Plan3DOption);
    BIND_TASK(CheckpointIsNest);
    BIND_MAIN(PlanCheckpointSet);
    BIND_TASK(CheckpointSetPiece);
    BIND_MAIN(PlanCheckpointSetForms);
    BIND_MAIN(PlanHeldCamp);
    BIND_MAIN(PlanCampPreview);
    BIND_MAIN(PlanRearCamp);
    BIND_TASK(HeldCampPiece);
    BIND_TASK(HeldCampForms);
    BIND_TASK(HeldCampWatch);
    BIND_MAIN(SiteClutterRefs);
    BIND_MAIN(SiteClutterToPutBack);
    BIND_MAIN(InteriorSectorState);
    BIND_TASK(GroundAt);
    BIND_TASK(ParseFormId);
    BIND_MAIN(RefSpot);
    BIND_MAIN(SpawnSpots);
    BIND_TASK(BuildRefusal);
    BIND_TASK(BeginCheckpointPayment);
    BIND_TASK(EndCheckpointPayment);
    BIND_MAIN(DispatchBuild);
    BIND_TASK(CheckpointSites);
    BIND_TASK(SiteDanger);
    BIND_TASK(CheckpointSuppliers);
    BIND_TASK(SetAutoCheckpoints);
    BIND_TASK(AutoCheckpoints);
    BIND_TASK(AutoCheckpointCount);
    BIND_TASK(NextAutoCheckpoints);
    BIND_MAIN(AutoCheckpointPayers);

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
    BIND_MAIN(PlaceInteriorGuard);
    BIND_TASK(NoteDiagnostic);
    BIND_TASK(BattleVolleyVector);
    BIND_TASK(FlareAimVector);
    BIND_TASK(ArtillerySkyArc);
    BIND_MAIN(SyncEnvironment);
    BIND_TASK(IsCampLightForm);
    BIND_MAIN(RestoreHere);  // reads the interior cell
    BIND_TASK(RestoreStatus);
    BIND_TASK(RestoreName);
    BIND_TASK(RestorePlacesHeld);
    BIND_MAIN(RestoreCrewJobs);
    BIND_TASK(RestorePlan);
    BIND_TASK(RestoreCostText);
    BIND_TASK(MapRestoreMarks);
    BIND_TASK(CleanFlagSwapId);
    BIND_TASK(CrewBaseId);
    BIND_MAIN(TacticalCoverSpots);
    BIND_MAIN(RoadNavWaypoints);
    BIND_MAIN(InteriorCampAnchorHere);
    BIND_MAIN(InteriorBedsHere);
    BIND_TASK(RestoreRemapCount);  // read our data only: no frame wait (121 asked a pass)
    BIND_TASK(RestoreRemapSource);
    BIND_TASK(RestoreRemapTarget);
    BIND_TASK(CleanSwapIsSetUp);
    BIND_TASK(MarkCleanSwapSetUp);
    BIND_MAIN(FlagRefStates);
    BIND_MAIN(FlagRestoreStates);
    BIND_MAIN(HasEnableParent);
    BIND_MAIN(FlagPassRows);
    BIND_MAIN(SpawnFlagRows);
    BIND_MAIN(SpawnHeldCampBatch);
    BIND_MAIN(SpawnCheckpointBatch);
    BIND_MAIN(SpawnRefsBatch);
    BIND_MAIN(SpawnActorsBatch);
    BIND_MAIN(SyncWorkshopsNative);
    BIND_MAIN(RaycastGround);
    BIND_MAIN(SpawnGroundedBatch);
    BIND_MAIN(SpawnCrewBatch);
    BIND_MAIN(HasLineOfSight3D);
    BIND_MAIN(PlaySound3DAt);
    BIND_MAIN(PlayDelayedArtilleryBoom);
    BIND_MAIN(PlayRadioCueChain);
    BIND_MAIN(SetLinkedRefNative);
    BIND_MAIN(LinkGroupTo);
    BIND_MAIN(SetPackageSpeed);
    BIND_MAIN(CrewSnapStates);
    BIND_MAIN(GroupSexes);
    BIND_MAIN(FightersState);
    BIND_MAIN(NavmeshSpots);
    BIND_MAIN(HeldManMarkers);
    BIND_TASK(RooftopWatchSpots);
    BIND_MAIN(SpawnPowerWire);
    BIND_MAIN(StringCampWires);
#undef BIND_MAIN
#undef BIND_TASK
}

}  // namespace dplc::plugin
