#include "dplc/camp.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace dplc {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxBump = 8.0;    // a piece across a kerb or a step's edge is seen at once
constexpr double kYardGap = 150.0;  // kept from what other people use
constexpr int kMaxCampPieces = 32;  // keep camp footprint lean for high FPS and tight composition

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
    }
    return out;
}

std::uint64_t hashStr(std::string_view s) {
    std::uint64_t h = 14695981039346656037ull;
    for (char c : s) {
        const unsigned char lc = static_cast<unsigned char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        h ^= static_cast<std::uint64_t>(lc);
        h *= 1099511628211ull;
    }
    return h;
}

bool listMatches(const std::vector<std::string>& allowed, std::string_view value, bool allowEmptyValue,
                 bool* exactMatch = nullptr) {
    if (exactMatch) *exactMatch = false;
    if (allowed.empty()) return true;
    const std::string low = toLowerAscii(value);
    bool hasAny = false;
    for (const auto& entry : allowed) {
        const std::string e = toLowerAscii(entry);
        if (e == "any") {
            hasAny = true;
        } else if (!low.empty() && e == low) {
            if (exactMatch) *exactMatch = true;
            return true;
        }
    }
    if (low.empty() && allowEmptyValue) return true;
    return hasAny;
}

bool noAdjDuplicateRole(CampRole r) {
    switch (r) {
        case CampRole::Crate:
        case CampRole::Table:
        case CampRole::Light:
        case CampRole::Dressing:
        case CampRole::Fire:
        case CampRole::Decor: return true;
        default: return false;
    }
}

double wrap(double deg) {
    deg = std::fmod(deg, 360.0);
    return deg < 0.0 ? deg + 360.0 : deg;
}
double turnBetween(double a, double b) {
    const double d = std::abs(wrap(a - b));
    return d > 180.0 ? 360.0 - d : d;
}
double bearing(Vec2 from, Vec2 to) { return wrap(std::atan2(to.x - from.x, to.y - from.y) * 180.0 / kPi); }
Vec2 along(Vec2 from, double heading, double dist) {
    const Vec2 f = headingForward(heading);
    return {from.x + f.x * dist, from.y + f.y * dist};
}
Vec2 offset(Vec2 from, double heading, double right, double ahead) {
    const Vec2 r = headingRight(heading), f = headingForward(heading);
    return {from.x + r.x * right + f.x * ahead, from.y + r.y * right + f.y * ahead};
}
double reachOf(const Footprint& f) { return std::sqrt(f.halfX * f.halfX + f.halfY * f.halfY); }

// A number in [0, 1) from the seed and two more: the same camp each time, not the same
// camp everywhere.
double hash01(std::uint64_t seed, std::uint64_t a, std::uint64_t b) {
    std::uint64_t z = seed ^ (a * 0x9E3779B97F4A7C15ull) ^ (b * 0xC2B2AE3D27D4EB4Full);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return static_cast<double>(z >> 11) / static_cast<double>(1ull << 53);
}

Footprint footAt(Vec2 pos, double heading, double z, const PieceShape& s) {
    Footprint f;
    const Vec2 r = headingRight(heading), u = headingForward(heading);
    f.center = {pos.x + r.x * s.offX + u.x * s.offY, pos.y + r.y * s.offX + u.y * s.offY};
    f.halfX = s.halfX;
    f.halfY = s.halfY;
    f.heading = heading;
    f.zMin = z + 8.0;  // its base: a kerb or a root under it is walked over
    f.zMax = z + std::max(16.0, s.height);
    return f;
}

double roadGap(Vec2 p, const std::vector<RoadSegment>& roads, double z) {
    double best = 1e18;
    for (const auto& r : roads) {
        if (z < r.zMin - 400.0 || z > r.zMax + 400.0) continue;  // an overpass or a road below
        const double len = distance(r.a, r.b);
        double d = distance(r.a, p);
        if (len > 1.0) {
            const Vec2 ax{(r.b.x - r.a.x) / len, (r.b.y - r.a.y) / len};
            const double t = std::clamp((p.x - r.a.x) * ax.x + (p.y - r.a.y) * ax.y, 0.0, len);
            d = distance({r.a.x + ax.x * t, r.a.y + ax.y * t}, p);
        }
        best = std::min(best, d - r.halfWidth);
    }
    return best;
}

// Tall enough to hide behind or to block the view (a wall, a building, a rock).
bool tall(const Footprint& o, double z) {
    return o.zMax - o.zMin >= 150.0 && std::max(o.halfX, o.halfY) >= 100.0 && o.zMin < z + 120.0 && o.zMax > z + 160.0;
}

// The segment a-b passes through the footprint (seen from above).
bool crosses(Vec2 a, Vec2 b, const Footprint& f) {
    const Vec2 r = headingRight(f.heading), u = headingForward(f.heading);
    const Vec2 da{a.x - f.center.x, a.y - f.center.y}, db{b.x - f.center.x, b.y - f.center.y};
    const double p0[2] = {da.x * r.x + da.y * r.y, da.x * u.x + da.y * u.y};
    const double p1[2] = {db.x * r.x + db.y * r.y, db.x * u.x + db.y * u.y};
    const double half[2] = {f.halfX, f.halfY};
    double t0 = 0.0, t1 = 1.0;
    for (int k = 0; k < 2; ++k) {
        const double d = p1[k] - p0[k];
        if (std::abs(d) < 1e-9) {
            if (std::abs(p0[k]) > half[k]) return false;
            continue;
        }
        double ta = (-half[k] - p0[k]) / d, tb = (half[k] - p0[k]) / d;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    return true;
}

// Extra sink applied on top of fitToGround's -2.0 so heavy props seat firmly into slopes.
// Wall flags and stacked tabletop props do not use ground placement and receive no ground sink.
double roleSink(CampRole r) {
    switch (r) {
        case CampRole::Barrier: return 3.0;
        case CampRole::Block: return 2.0;
        case CampRole::Crate:
        case CampRole::Fire:
        case CampRole::Table: return 1.0;
        default: return 0.0;
    }
}

struct Candidate {
    Vec2 pos;
    double heading = 0.0;
    double score = 0.0;
};

void byScore(std::vector<Candidate>& spots) {
    std::stable_sort(spots.begin(), spots.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
}

class Planner {
public:
    // post: the kit is a checkpoint's own pieces, each placed once (by role, in order).
    Planner(const GroundMap& g, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
            const std::vector<CampItem>& kit, const CampOrder& o, const std::vector<Footprint>& yards, bool post)
        : g_(g), roads_(roads), kit_(kit), o_(o), post_(post), used_(kit.size(), false), suppressed_(kit.size(), false) {
        // only what stands near the camp's ground
        const double reach = o.reach * 1.8 + 1600.0;
        for (const auto& f : obstacles)
            if (distance(f.center, o.center) <= reach + reachOf(f)) obstacles_.push_back(f);
        for (const auto& f : yards)
            if (distance(f.center, o.center) <= reach + reachOf(f)) yards_.push_back(f);
    }

    CampPlan runCamp() {
        if (o_.heroLayout != nullptr && !o_.heroLayout->pieces.empty()) {
            CampPlan heroPlan = runHeroCamp(*o_.heroLayout);
            if (heroPlan.ok) return heroPlan;
            plan_ = CampPlan{};
            planned_.clear();
            plannedGroup_.clear();
        }
        if (!pickCore()) return plan_;
        thinkOut();
        int beds = o_.beds, tents = o_.tents, workers = o_.workers, lights = o_.lights, dressing = o_.dressing;
        if (thought_) {
            // the men sleep inside where the place's people slept: outside only the watch's bedroll
            if (brief_.sleepInside) {
                plan_.bedsInside = std::max(0, beds - 1);
                beds = std::min(beds, 1);
                tents = 0;
            }
            workers += brief_.clearing;  // clearing what the last people left
            if (brief_.standing >= 1 && lights > 0) ++lights;
            if (brief_.standing >= 2) ++dressing;
        }
        watchDressing_ = (o_.watches > 0 && dressing >= 2 && hasKitRole(CampRole::Dressing)) ? 1 : 0;
        layCamp(o_.fire ? 1 : 0, tents, beds, o_.crates, workers, o_.seats, lights, 0, o_.tables,
                std::max(0, dressing - watchDressing_));
        if (o_.flag) placeFlag(plan_.core, plan_.facing);
        if (hasKitRole(CampRole::WallFlag) && !campBudgetFull()) placeWallFlags(plan_.core, plan_.core, 2);
        for (int i = 0; i < o_.watches; ++i) placeWatchOut(i);
        // Any reserved watch dressing not used behind sandbags is placed back in camp.
        while (watchDressing_ > 0 && hasKitRole(CampRole::Dressing) && !campBudgetFull()) {
            if (!placeRemainingDressing()) break;
            --watchDressing_;
        }
        if (!o_.safeRear) frontLine();
        plan_.ok = true;
        return plan_;
    }

    PostPlan runPost(const PostOrder& po) {
        PostPlan out;
        out.pieces.resize(kit_.size());
        out.pieceForms.resize(kit_.size(), 0);
        for (std::size_t i = 0; i < kit_.size(); ++i) out.pieceForms[i] = kit_[i].form;
        const RoadSpot& road = po.road;
        // 1. the gate: the narrowest clear way across near the asked point
        double bestCost = 1e18;
        for (double slide : road.slides.empty() ? std::vector<double>{0.0} : road.slides) {
            const Vec2 at = along(road.pos, road.heading, slide);
            const double passage = passageWidth(at, road.heading, road.halfWidth, po.z, obstacles_);
            const auto land = g_.landAt(at);
            const auto water = g_.waterAt(at);
            const bool wet = land && water && *land < *water && !g_.onSurface(at, po.z, 60.0).value_or(false);
            const double cost = passage / 500.0 + std::abs(slide) / 400.0 + (wet ? 0.5 : 0.0);
            if (cost < bestCost - 1e-9) {
                bestCost = cost;
                out.gatePos = at;
                out.slide = slide;
                out.passage = passage;
            }
        }
        const Vec2 gate = out.gatePos;
        gateZ_ = po.z;
        if (const auto gz = g_.at(gate, std::max(po.z, g_.landAt(gate).value_or(po.z) + 100.0))) gateZ_ = *gz;
        out.gateZ = gateZ_;
        // 2. it faces down the road toward the enemy
        double dir = road.heading;
        if (po.enemyHeading && turnBetween(road.heading, *po.enemyHeading) > 90.0) dir = wrap(road.heading + 180.0);
        out.facing = dir;
        plan_.facing = dir;
        plan_.coreZ = gateZ_;
        const double half = road.halfWidth;
        const double openR = openSide(gate, dir, half, 1.0), openL = openSide(gate, dir, half, -1.0);
        const double wR = half + std::min(openR, 60.0), wL = half + std::min(openL, 60.0);

        // Tier 3: hybrid handcrafted hero site override for this checkpoint.
        if (po.heroLayout != nullptr && !po.heroLayout->pieces.empty()) {
            const HeroLayout& hero = *po.heroLayout;
            const std::string mode = toLowerAscii(hero.anchorMode);
            Vec2 origin = gate;
            double baseHeading = dir;
            double baseZ = gateZ_;
            if (mode == "door" && o_.entrance) {
                origin = o_.entrance->pos;
                baseHeading = o_.entrance->facing;
                baseZ = o_.entrance->z;
            } else if (mode == "world") {
                origin = o_.center;
                baseHeading = dir;
                baseZ = gateZ_;
            }
            applyHeroLayout(hero, origin, baseHeading, baseZ);
            out.pieces.clear();
            out.pieceForms.clear();
            out.pieces.reserve(plan_.pieces.size());
            out.pieceForms.reserve(plan_.pieces.size());
            out.core = offset(gate, dir, wR + 250.0, -350.0);
            for (const auto& p : plan_.pieces) {
                out.pieces.push_back(p.at);
                out.pieceForms.push_back(p.form);
                if (p.role == CampRole::Fire && p.at.placed) out.core = p.at.pos;
            }
            out.watches = plan_.watches;
            for (const auto& w : out.watches) out.guards.push_back(w.pos);
            for (const auto& gs : hero.guards) {
                const Vec2 wp = (mode == "world") ? gs : offset(origin, baseHeading, gs.x, gs.y);
                out.guards.push_back(wp);
            }
            out.guards.push_back(offset(gate, dir, wR + 90.0, -60.0));
            out.guards.push_back(offset(gate, dir, -(wL + 90.0), -60.0));
            if (hero.guards.empty()) out.guards.push_back(along(out.core, wrap(dir + 90.0), 220.0));
            out.guards.push_back(along(out.core, wrap(dir + 180.0), 420.0));
            out.missing = plan_.missing;
            out.ok = true;
            return out;
        }

        // 3. the block across the road
        const double gateGap = o_.safeRear ? std::max(po.gate, 360.0) : po.gate;
        if (o_.safeRear) {
            const int totalBlocks = count(CampRole::Block);
            const int keepBlocks = totalBlocks / 2;
            layBlock(gate, dir, half, wL, wR, gateGap, keepBlocks);
            suppressKitRole(CampRole::Block, count(CampRole::Block));
        } else {
            layBlock(gate, dir, half, wL, wR, gateGap);
        }
        // 4. the watch posts at the road's edge, curved sandbag bunkers round them
        const int watches = count(CampRole::Watch);
        const int walls = o_.safeRear ? (count(CampRole::Barrier) / 2) : count(CampRole::Barrier);
        const int wallsEach = watches > 0 ? std::min(4, (walls + watches - 1) / watches) : 0;
        const bool postHasSurfaces = count(CampRole::Table) > 0 || count(CampRole::Crate) > 0;
        int side = 0;
        for (int i = 0; i < watches; ++i) {
            CampPiece post;
            if (!placeWatchByRoad(gate, dir, half, side, post)) continue;
            out.watches.push_back({post.at.pos, post.at.z, post.at.heading});
            const Vec2 rr = headingRight(dir);
            side = (post.at.pos.x - gate.x) * rr.x + (post.at.pos.y - gate.y) * rr.y >= 0.0 ? 1 : -1;
            const bool allowBunkerDressing = count(CampRole::Dressing) > (postHasSurfaces ? 1 : 0);
            wallsRound(post, wallsEach, allowBunkerDressing);
        }
        // 5. the men's camp on clear ground near the road, off other people's yards: looked
        // for round a point behind the gate (our side), off the road on the watch posts' side
        if (!pickCoreNear(offset(gate, dir, (side >= 0 ? 1.0 : -1.0) * (half + 400.0), -500.0))) {
            // nowhere clear: by the road on the watch posts' side
            plan_.core = offset(gate, dir, (side >= 0 ? 1.0 : -1.0) * (half + 350.0), -250.0);
            plan_.coreZ = gateZ_;
        }
        out.core = plan_.core;
        // 6. the flag by the gate on the watch posts' side, else by the camp
        {
            std::vector<Candidate> spots;
            for (double s : {side >= 0 ? 1.0 : -1.0, side >= 0 ? -1.0 : 1.0})
                for (double extra : {80.0, 140.0, 200.0, 280.0})
                    for (double ahead : {-60.0, 60.0, -160.0, 160.0, -300.0, -420.0})
                        spots.push_back({offset(gate, dir, s * ((s > 0 ? wR : wL) + extra), ahead), dir, 0.0});
            for (const auto& c : ringAround(plan_.core, {180.0, 260.0, 340.0}, 12, dir, 180.0, false))
                spots.push_back({c.pos, dir, 0.0});
            place(CampRole::Flag, spots);
        }
        thinkOut();
        layCamp(count(CampRole::Fire), count(CampRole::Tent), count(CampRole::Bed), count(CampRole::Crate),
                count(CampRole::Work), count(CampRole::Seat), count(CampRole::Light), count(CampRole::Decor),
                count(CampRole::Table), count(CampRole::Dressing));
        for (int i = count(CampRole::Flag); i > 0; --i) placeFlag(plan_.core, dir);  // a second pole
        placeWallFlags(gate, plan_.core, count(CampRole::WallFlag));
        if (o_.safeRear) {
            suppressKitRole(CampRole::Barrier, count(CampRole::Barrier));
        } else {
            wings(gate, dir, wL, wR);
            frontLine();
            // still walls left: round the men's camp, facing out
            for (int k = 0; k < 16 && count(CampRole::Barrier) > 0; ++k)
                place(CampRole::Barrier, ringAround(plan_.core, {520.0, 600.0, 680.0, 760.0}, 16, dir, 180.0, false));
            // what is left of the block: a line further out toward the enemy, a gap in the middle
            if (count(CampRole::Block) > 0) layBlock(along(gate, dir, 420.0), dir, half, wL, wR, gateGap);
            wings(gate, dir, wL, wR, CampRole::Block);
        }
        // 7. men: the watch posts, both sides of the gate, the fire; the Brahmin by the camp
        for (const auto& w : out.watches) out.guards.push_back(w.pos);
        out.guards.push_back(offset(gate, dir, wR + 90.0, -60.0));
        out.guards.push_back(offset(gate, dir, -(wL + 90.0), -60.0));
        out.guards.push_back(along(plan_.core, wrap(dir + 90.0), 220.0));
        out.guards.push_back(along(plan_.core, wrap(dir + 180.0), 420.0));
        for (const auto& p : plan_.pieces) {
            if (p.index >= 0) {
                const std::size_t idx = static_cast<std::size_t>(p.index);
                out.pieces[idx] = p.at;
                out.pieceForms[idx] = p.form;
            } else if (p.at.placed) {
                out.pieces.push_back(p.at);
                out.pieceForms.push_back(p.form);
            }
        }
        int missing = 0;
        for (std::size_t i = 0; i < kit_.size(); ++i) {
            if (!out.pieces[i].placed && !suppressed_[i]) ++missing;
        }
        out.missing = missing;
        out.ok = true;
        return out;
    }

private:
    struct RoleDeck {
        std::vector<std::size_t> indices;
        std::size_t cursor = 0;
        std::uint64_t round = 0;
    };

    struct VignetteOutcome {
        bool ok = false;
        int placed = 0;
        CampPiece rootPiece;
        bool hasRoot = false;
        std::array<int, 16> roleCounts{};
        std::vector<CampPost> watches;
    };

    int effectiveBarriers() const { return o_.safeRear ? (o_.barriers / 2) : o_.barriers; }

    bool campBudgetFull(int reserve = 0) const {
        return !post_ && static_cast<int>(plan_.pieces.size()) + reserve >= kMaxCampPieces;
    }

    bool hasVignettes() const { return o_.vignettes != nullptr && !o_.vignettes->empty(); }

    void suppressKitRole(CampRole role, int n) {
        if (!post_ || n <= 0) return;
        for (std::size_t i = 0; i < kit_.size() && n > 0; ++i) {
            if (!used_[i] && kit_[i].role == role) {
                used_[i] = true;
                suppressed_[i] = true;
                --n;
            }
        }
    }

    int count(CampRole role) const {
        int n = 0;
        for (std::size_t i = 0; i < kit_.size(); ++i) n += (!used_[i] && kit_[i].role == role) ? 1 : 0;
        return n;
    }

    bool hasKitRole(CampRole role) const {
        if (post_) return count(role) > 0;
        for (const auto& k : kit_)
            if (k.role == role && k.form != 0) return true;
        return false;
    }

    PieceShape peekShape(CampRole role) const {
        const std::string& want = wantTag_[static_cast<std::size_t>(role) % wantTag_.size()];
        for (std::size_t i = 0; i < kit_.size(); ++i)
            if ((!post_ || !used_[i]) && kit_[i].role == role && kit_[i].form != 0 && kit_[i].tag == want)
                return kit_[i].shape;
        for (std::size_t i = 0; i < kit_.size(); ++i)
            if ((!post_ || !used_[i]) && kit_[i].role == role && kit_[i].form != 0) return kit_[i].shape;
        return {};
    }

    // ---- the camp's brief (camp_mind.hpp): the place read before a piece is laid

    // Solid things (a wall, a building's side, a rock) at the camp's level round p.
    bool solidAtCamp(const Footprint& o) const {
        return o.zMax - o.zMin >= 140.0 && 2.0 * std::max(o.halfX, o.halfY) >= 110.0 && o.zMin < plan_.coreZ + 120.0 &&
               o.zMax > plan_.coreZ + 140.0;
    }

    void thinkOut() {
        if (thought_ || !o_.think) return;
        thought_ = true;
        CampFacts f;
        f.placeName = o_.placeName;
        f.siteRole = o_.siteRole;
        f.biome = o_.biome;
        f.faction = o_.faction;
        f.beds = o_.beds;
        f.men = o_.beds + o_.watches;
        f.stage = o_.stage;
        f.front = o_.enemyHeading.has_value();
        f.safeRear = o_.safeRear;
        f.seed = o_.seed;
        double nearest = 1e18;
        auto look = [&](const Footprint& o) {
            if (!solidAtCamp(o)) return;
            const double d = std::max(0.0, distance(o.center, plan_.core) - reachOf(o) * 0.7);
            if (d <= 600.0) ++f.wallsNear;
            nearest = std::min(nearest, d);
        };
        for (const auto& o : obstacles_) look(o);
        if (o_.walls)
            for (const auto& w : *o_.walls) look(w);
        f.openAround = nearest > 350.0;
        f.deck = g_.deckAt(plan_.core, plan_.coreZ + 60.0).has_value();
        f.entrance = o_.entrance && distance(o_.entrance->pos, plan_.core) < 1200.0;
        f.lore = o_.lore;
        f.insideShare = o_.insideShare;
        f.castleHeld = o_.castleHeld;
        f.settlements = o_.settlements;
        const CampStyle style = o_.style ? *o_.style : CampStyle{};
        brief_ = thinkCamp(f, style);
        plan_.brief = brief_;
        wantTag_[static_cast<std::size_t>(CampRole::Fire)] = brief_.barrelFire ? "barrel" : "";
    }

    // Places for beds in rows along the solid things round the camp's middle (Bethesda's own
    // camps sleep against something solid): each face's slots in order from the point nearest
    // the camp outward, the best face first, so the beds make one row, then the next.
    std::vector<Candidate> rowSpots(const PieceShape& bed, bool headToWall, double spacing, bool lee, int want) const {
        struct Face {
            double score;
            std::vector<Candidate> slots;
        };
        // a face that holds the whole row beats a car's side (one bed here, one there); a
        // real wall (features.json) beats world.bin's rough box
        auto capacity = [&](std::size_t slots, bool real) {
            return 0.18 * static_cast<double>(std::min<std::size_t>(slots, static_cast<std::size_t>(std::max(1, want)))) +
                   (real ? 0.35 : 0.0);
        };
        std::vector<Face> faces;
        const double back = wrap(plan_.facing + 180.0);
        const double gap = std::max(10.0, o_.style ? o_.style->wallGap : 10.0) + 8.0;
        auto addFaces = [&](const Footprint& o, bool real) {
            if (!solidAtCamp(o) || distance(o.center, plan_.core) - reachOf(o) > 900.0) return;
            const Vec2 r = headingRight(o.heading), u = headingForward(o.heading);
            const struct {
                Vec2 n, t;
                double depth, length;
            } sides[] = {
                {u, r, o.halfY, o.halfX},
                {{-u.x, -u.y}, {-r.x, -r.y}, o.halfY, o.halfX},
                {r, {-u.x, -u.y}, o.halfX, o.halfY},
                {{-r.x, -r.y}, u, o.halfX, o.halfY},
            };
            for (const auto& s : sides) {
                const double faceHeading = bearing({0, 0}, s.n);
                // the bed's long axis is its local Y: head to the wall faces out, along it turns 90
                const double heading = headToWall ? faceHeading : wrap(faceHeading + 90.0);
                const double across = headToWall ? (bed.halfY - bed.offY) : (bed.halfX + bed.offX);
                const double wide = headToWall ? bed.halfX : bed.halfY;
                if (s.length < wide + 10.0) continue;
                const double out = s.depth + gap + across;
                const double maxSlide = std::max(0.0, s.length - wide - 6.0);
                const Vec2 dc{plan_.core.x - o.center.x, plan_.core.y - o.center.y};
                const double proj = std::clamp(dc.x * s.t.x + dc.y * s.t.y, -maxSlide, maxSlide);
                Face face;
                face.score = -1e18;
                for (int k = 0; k < 12; ++k) {
                    const double slide = proj + ((k % 2 == 0) ? 1.0 : -1.0) * ((k + 1) / 2) * spacing;
                    if (std::abs(slide) > maxSlide) continue;
                    const Vec2 p{o.center.x + s.n.x * out + s.t.x * slide, o.center.y + s.n.y * out + s.t.y * slide};
                    const double d = distance(p, plan_.core);
                    if (d > 950.0) continue;
                    // only faces that open toward the camp, not the far side of a building
                    if (d > 40.0 && turnBetween(faceHeading, bearing(p, plan_.core)) > 105.0) continue;
                    double sc = -d / 950.0;
                    if (lee && o_.enemyHeading) sc += 0.6 * (1.0 - turnBetween(bearing(plan_.core, p), back) / 180.0);
                    face.score = std::max(face.score, sc);
                    face.slots.push_back({p, heading, sc});
                }
                if (!face.slots.empty()) {
                    face.score += capacity(face.slots.size(), real);
                    faces.push_back(std::move(face));
                }
            }
        };
        for (const auto& o : obstacles_) addFaces(o, false);
        if (o_.walls)
            for (const auto& w : *o_.walls) addFaces(w, true);
        std::stable_sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.score > b.score; });
        std::vector<Candidate> out;
        for (const auto& f : faces) out.insert(out.end(), f.slots.begin(), f.slots.end());
        return out;
    }

    // Ground under a roof near the middle (a porch, an overpass, a bus stop: something solid
    // overhead, as Bethesda's people slept outdoors), nearest first.
    std::vector<Candidate> coveredSpots() const {
        std::vector<Candidate> out;
        for (const auto& o : obstacles_) {
            if (o.zMin < plan_.coreZ + 110.0 || o.zMin > plan_.coreZ + 700.0) continue;
            if (distance(o.center, plan_.core) > 900.0 || std::min(o.halfX, o.halfY) < 60.0) continue;
            const Vec2 r = headingRight(o.heading), u = headingForward(o.heading);
            for (double a : {0.0, -0.5, 0.5})
                for (double c : {0.0, -0.5, 0.5}) {
                    const Vec2 p{o.center.x + r.x * a * o.halfX + u.x * c * o.halfY,
                                 o.center.y + r.y * a * o.halfX + u.y * c * o.halfY};
                    out.push_back({p, o.heading, -distance(p, plan_.core)});
                }
        }
        std::stable_sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
        return out;
    }

    // Beds round the fire as Bethesda's small camps lie: at its measured distance, side on.
    std::vector<Candidate> ringBedSpots(Vec2 fire) {
        std::vector<Candidate> spots;
        const double back = wrap(plan_.facing + 180.0);
        const double r0 = brief_.ringRadius;
        const double lo = o_.style ? o_.style->ringLow : r0 - 60.0, hi = o_.style ? o_.style->ringHigh : r0 + 20.0;
        int k = 0;
        for (const auto& c : ringAround(fire, {r0, lo, hi, hi + 70.0}, 10, back, 180.0, true)) {
            const double side = (k++ % 2 == 0) ? 1.0 : -1.0;
            spots.push_back({c.pos, wrap(bearing(c.pos, fire) + side * brief_.ringAngle), 0.0});
        }
        return spots;
    }

    // Tents in a line behind the fire, side by side, open toward it. A company street (an army's
    // settled base): two rows facing each other over a lane running back from the fire.
    std::vector<Candidate> tentLineSpots(const PieceShape& tent) const {
        std::vector<Candidate> spots;
        const double back = wrap(plan_.facing + 180.0);
        const double step = 2.0 * tent.halfX + 70.0;
        const double d0 = o_.style ? o_.style->fireToBeds : 393.0;
        if (brief_.companyStreet) {
            const double lane = 170.0 + tent.halfY;  // half the lane plus the tent's depth
            const double pitch = 2.0 * tent.halfX + 50.0;
            for (int k = 0; k < 6; ++k) {
                const Vec2 mid = along(hub_, back, d0 * 0.6 + k * pitch);
                for (double side : {1.0, -1.0}) {
                    const double outward = wrap(back + 90.0 * side);
                    // the tent's open side (its local +Y) toward the lane
                    spots.push_back({along(mid, outward, lane), wrap(outward + 180.0), 0.0});
                }
            }
        }
        for (double d : {d0, d0 + 120.0, d0 + 260.0, d0 - 100.0}) {
            const Vec2 mid = along(hub_, back, d);
            for (int k = 0; k < 7; ++k) {
                const double s = ((k % 2 == 0) ? 1.0 : -1.0) * ((k + 1) / 2) * step;
                spots.push_back({along(mid, wrap(back + 90.0), s), plan_.facing, 0.0});
            }
        }
        return spots;
    }

    void shuffleDeck(RoleDeck& deck, CampRole role, std::uint32_t avoidFirstForm) {
        if (deck.indices.size() <= 1) return;
        const std::uint64_t roleKey = static_cast<std::uint64_t>(role) * 1009ull + deck.round * 65537ull + 77ull;
        for (std::size_t i = deck.indices.size() - 1; i > 0; --i) {
            const std::size_t j =
                static_cast<std::size_t>(hash01(o_.seed, roleKey, static_cast<std::uint64_t>(i)) *
                                         static_cast<double>(i + 1)) % (i + 1);
            std::swap(deck.indices[i], deck.indices[j]);
        }
        if (avoidFirstForm != 0 && kit_[deck.indices[0]].form == avoidFirstForm) {
            for (std::size_t k = 1; k < deck.indices.size(); ++k) {
                if (kit_[deck.indices[k]].form != avoidFirstForm) {
                    std::swap(deck.indices[0], deck.indices[k]);
                    break;
                }
            }
        }
    }

    // A camp: Shuffle-Bag draw per role (every distinct kit variant before repeating); a post:
    // its next unused piece of that role, used up whether it finds ground or not.
    const CampItem* item(CampRole role, std::uint64_t n, int* index) {
        (void)n;
        *index = -1;
        if (post_) {
            for (std::size_t i = 0; i < kit_.size(); ++i)
                if (!used_[i] && kit_[i].role == role) {
                    used_[i] = true;
                    *index = static_cast<int>(i);
                    return &kit_[i];
                }
            return nullptr;
        }
        auto& deck = decks_[role];
        // a tagged flavour (a burning barrel) only when the brief asks for it; else the role's
        // ordinary pieces (and the flavour when the kit has nothing else)
        const std::string& want = wantTag_[static_cast<std::size_t>(role) % wantTag_.size()];
        if (deckTag_[static_cast<std::size_t>(role) % deckTag_.size()] != want) {
            deck = RoleDeck{};
            deckTag_[static_cast<std::size_t>(role) % deckTag_.size()] = want;
        }
        if (deck.indices.empty()) {
            for (std::size_t i = 0; i < kit_.size(); ++i)
                if (kit_[i].role == role && kit_[i].form != 0 && kit_[i].tag == want) deck.indices.push_back(i);
            if (deck.indices.empty())
                for (std::size_t i = 0; i < kit_.size(); ++i)
                    if (kit_[i].role == role && kit_[i].form != 0) deck.indices.push_back(i);
            if (deck.indices.empty()) return nullptr;
            shuffleDeck(deck, role, 0);
        } else if (deck.cursor >= deck.indices.size()) {
            const std::uint32_t lastForm = kit_[deck.indices.back()].form;
            deck.cursor = 0;
            ++deck.round;
            shuffleDeck(deck, role, lastForm);
        }
        return &kit_[deck.indices[deck.cursor++]];
    }

    bool hasSameFormNear(std::uint32_t form, Vec2 pos, double radius) const {
        if (form == 0) return false;
        for (const auto& p : plan_.pieces) {
            if (p.form == form && p.at.placed && distance(p.at.pos, pos) < radius) return true;
        }
        return false;
    }

    // Clean 130-unit doorway exclusion zone directly in front of a building's exterior load door
    // (radius 125 around offset(pos, facing, 0, +75)) so no camp piece ever blocks entry.
    bool inDoorExclusion(const Footprint& f) const {
        if (!o_.entrance) return false;
        if (f.zMax < o_.entrance->z - 120.0 || f.zMin > o_.entrance->z + 240.0) return false;
        const Vec2 zoneCenter = offset(o_.entrance->pos, o_.entrance->facing, 0.0, 75.0);
        if (distance(f.center, zoneCenter) < 130.0) return true;
        const Vec2 r = headingRight(f.heading), u = headingForward(f.heading);
        const Vec2 d{zoneCenter.x - f.center.x, zoneCenter.y - f.center.y};
        const double lx = std::clamp(d.x * r.x + d.y * r.y, -f.halfX, f.halfX);
        const double ly = std::clamp(d.x * u.x + d.y * u.y, -f.halfY, f.halfY);
        const Vec2 closest{f.center.x + r.x * lx + u.x * ly, f.center.y + r.y * lx + u.y * ly};
        return distance(closest, zoneCenter) < 125.0;
    }

    bool pointInDoorExclusion(Vec2 p, double z) const {
        if (!o_.entrance) return false;
        if (z < o_.entrance->z - 120.0 || z > o_.entrance->z + 240.0) return false;
        const Vec2 zoneCenter = offset(o_.entrance->pos, o_.entrance->facing, 0.0, 75.0);
        return distance(p, zoneCenter) < 130.0;
    }

    bool blockedByTallObstacle(const Footprint& f, bool wallFlag = false) const {
        const double margin = wallFlag ? 0.0 : 4.0;
        for (const auto& o : obstacles_) {
            if (!tall(o, f.zMin)) continue;
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 16.0) continue;
            if (overlaps(f, o, margin)) return true;
        }
        return false;
    }

    CampPlan runHeroCamp(const HeroLayout& hero) {
        if (o_.enemyHeading) {
            plan_.facing = *o_.enemyHeading;
        } else if (o_.entrance) {
            plan_.facing = o_.entrance->facing;
        } else {
            plan_.facing = wrap(hash01(o_.seed, 1, 2) * 360.0);
        }
        const std::string mode = toLowerAscii(hero.anchorMode);
        Vec2 origin = o_.center;
        double baseHeading = plan_.facing;
        double baseZ = o_.z;
        if (mode == "door" && o_.entrance) {
            origin = o_.entrance->pos;
            baseHeading = o_.entrance->facing;
            baseZ = o_.entrance->z;
        } else {
            if (const auto gz = g_.at(origin, zRefAt(origin, baseZ + 100.0))) baseZ = *gz;
        }
        plan_.core = origin;
        plan_.coreZ = baseZ;
        applyHeroLayout(hero, origin, baseHeading, baseZ);
        for (const auto& p : plan_.pieces) {
            if (p.role == CampRole::Fire && p.at.placed) {
                plan_.core = p.at.pos;
                plan_.coreZ = p.at.z;
                break;
            }
        }
        plan_.ok = !plan_.pieces.empty();
        if (!plan_.ok) plan_.why = "hero layout had no clear ground";
        return plan_;
    }

    void applyHeroLayout(const HeroLayout& hero, Vec2 origin, double baseHeading, double baseZ) {
        struct StagedPiece {
            bool ok = false;
            CampPiece piece;
            PieceShape shape;
        };
        std::vector<StagedPiece> staged(hero.pieces.size());
        const int heroGroup = ++nextGroup_;
        for (std::size_t i = 0; i < hero.pieces.size(); ++i) {
            const HeroPiece& hp = hero.pieces[i];
            if (hp.form == 0) continue;
            ++plan_.wanted;
            if (hp.onParent >= 0) {
                if (hp.onParent >= static_cast<int>(i) || !staged[static_cast<std::size_t>(hp.onParent)].ok) {
                    ++plan_.missing;
                    continue;
                }
                const auto& par = staged[static_cast<std::size_t>(hp.onParent)];
                constexpr double kSurfaceRecess = 2.0;
                constexpr double kDegToRad = kPi / 180.0;
                const double baseMinZ = std::max(0.0, hp.shape.minZ);
                const double dzTilt = (par.shape.offX + hp.dx) * std::tan(par.piece.at.roll * kDegToRad) +
                                      (par.shape.offY + hp.dy) * std::tan(par.piece.at.pitch * kDegToRad);
                const double z = par.piece.at.z + par.shape.maxZ - kSurfaceRecess + dzTilt - baseMinZ + hp.dz;
                const Vec2 pos =
                    offset(par.piece.at.pos, par.piece.at.heading, par.shape.offX + hp.dx, par.shape.offY + hp.dy);
                const double heading = wrap(par.piece.at.heading + hp.yaw);
                Footprint f;
                const Vec2 r = headingRight(heading), u = headingForward(heading);
                f.center = {pos.x + r.x * hp.shape.offX + u.x * hp.shape.offY,
                            pos.y + r.y * hp.shape.offX + u.y * hp.shape.offY};
                f.halfX = hp.shape.halfX;
                f.halfY = hp.shape.halfY;
                f.heading = heading;
                f.zMin = z + baseMinZ + 1.0;
                f.zMax = z + baseMinZ + std::max(8.0, hp.shape.height);
                if (blockedByTallObstacle(f, hp.role == CampRole::WallFlag)) {
                    ++plan_.missing;
                    continue;
                }
                CampPiece piece{hp.role, hp.form, {true, pos, heading, z, par.piece.at.pitch, par.piece.at.roll}, -1};
                staged[i] = {true, piece, hp.shape};
                plan_.pieces.push_back(piece);
                planned_.push_back(f);
                plannedGroup_.push_back(heroGroup);
                if (hp.role == CampRole::Watch) plan_.watches.push_back({pos, z, heading});
                continue;
            }
            const Vec2 pos = hp.worldCoords ? Vec2{hp.dx, hp.dy} : offset(origin, baseHeading, hp.dx, hp.dy);
            const double heading = hp.worldCoords ? wrap(hp.yaw) : wrap(baseHeading + hp.yaw);
            double z = hp.worldCoords ? hp.dz : (baseZ + hp.dz);
            double pitch = 0.0, roll = 0.0;
            if (hp.fitGround) {
                const double zRef = hp.worldCoords ? zRefAt(pos, hp.dz + 100.0) : zRefAt(pos, baseZ + 100.0);
                const double bump = std::max(kMaxBump, 0.04 * std::max(hp.shape.halfX, hp.shape.halfY) * 2.0);
                const double tilt = roleTilt(hp.role);
                GroundFit fit = fitToGround(g_, pos, heading, zRef, hp.shape, tilt, bump, levelTolerance(hp.shape));
                if (!fit.ok && post_ && gateZ_ > -1e8 && !fit.wet) {
                    fit = GroundFit{};
                    fit.ok = true;
                    fit.z = gateZ_;
                }
                if (!fit.ok) {
                    ++plan_.missing;
                    continue;
                }
                z = fit.z - roleSink(hp.role) + hp.dz;
                pitch = fit.pitch;
                roll = fit.roll;
            }
            const Footprint f = footAt(pos, heading, z, hp.shape);
            if (blockedByTallObstacle(f, hp.role == CampRole::WallFlag)) {
                ++plan_.missing;
                continue;
            }
            CampPiece piece{hp.role, hp.form, {true, pos, heading, z, pitch, roll}, -1};
            staged[i] = {true, piece, hp.shape};
            plan_.pieces.push_back(piece);
            planned_.push_back(f);
            plannedGroup_.push_back(heroGroup);
            if (hp.role == CampRole::Watch) plan_.watches.push_back({pos, z, heading});
        }
    }

    std::vector<const VignetteDef*> candidateVignettes(std::string_view slot,
                                                       const std::unordered_set<std::string>& usedIds) const {
        std::vector<const VignetteDef*> exactUnused;
        std::vector<const VignetteDef*> genericUnused;
        if (!o_.vignettes || o_.vignettes->empty()) return {};
        const std::string slotLow = toLowerAscii(slot);
        const int stageInt = static_cast<int>(o_.stage + 0.01);
        for (const auto& v : o_.vignettes->vignettes) {
            if (v.pieces.empty()) continue;
            if (toLowerAscii(v.slot) != slotLow) continue;
            if (v.minStage > stageInt) continue;
            if (v.safeRearOnly && !o_.safeRear) continue;
            if (v.frontlineOnly && o_.safeRear) continue;
            if (!listMatches(v.biomes, o_.biome, true)) continue;
            if (!listMatches(v.factions, o_.faction, false)) continue;
            bool exactSiteRole = false;
            if (!listMatches(v.siteRoles, o_.siteRole, false, &exactSiteRole)) continue;
            if (usedIds.find(v.id) != usedIds.end()) continue;
            if (exactSiteRole) {
                exactUnused.push_back(&v);
            } else {
                genericUnused.push_back(&v);
            }
        }
        const std::uint64_t slotKey = hashStr(slotLow) ^ (static_cast<std::uint64_t>(usedIds.size()) * 1315423911ull);
        auto shuffleVec = [&](std::vector<const VignetteDef*>& vec, std::uint64_t tierSalt) {
            if (vec.size() <= 1) return;
            for (std::size_t i = vec.size() - 1; i > 0; --i) {
                const std::size_t j =
                    static_cast<std::size_t>(hash01(o_.seed, slotKey ^ tierSalt, static_cast<std::uint64_t>(i)) *
                                             static_cast<double>(i + 1)) % (i + 1);
                std::swap(vec[i], vec[j]);
            }
        };
        shuffleVec(exactUnused, 0xA5A5A5A5ull);
        shuffleVec(genericUnused, 0x5A5A5A5Aull);
        exactUnused.insert(exactUnused.end(), genericUnused.begin(), genericUnused.end());
        return exactUnused;
    }

    const VignetteDef* pickVignette(std::string_view slot, const std::unordered_set<std::string>& usedIds) const {
        const auto list = candidateVignettes(slot, usedIds);
        return list.empty() ? nullptr : list.front();
    }

    bool placeVignette(const VignetteDef& def, const std::vector<Candidate>& spots, int& placedOut,
                       VignetteOutcome* detail = nullptr) {
        placedOut = 0;
        if (detail) *detail = VignetteOutcome{};
        if (def.pieces.empty()) return false;
        if (campBudgetFull()) return false;

        const PieceShape vigShape{def.halfX, def.halfY, 0.0, 0.0, 120.0, 0.0, 120.0};
        const double vigBump = std::max(kMaxBump, 0.04 * std::max(def.halfX, def.halfY) * 2.0);
        const std::uint64_t idHash = hashStr(def.id);

        struct LocalPiece {
            bool ok = false;
            CampPiece piece;
            PieceShape shape;
            Footprint foot;
        };

        for (const auto& spot : spots) {
            const double anchorZRef = zRefAt(spot.pos, plan_.coreZ + 100.0);
            const GroundFit anchorFit =
                fitToGround(g_, spot.pos, spot.heading, anchorZRef, vigShape, 5.0, vigBump, levelTolerance(vigShape));
            if (!anchorFit.ok) continue;
            const Footprint vigFoot = footAt(spot.pos, spot.heading, anchorFit.z, vigShape);
            if (!clear(vigFoot, false, false, 6.0)) continue;

            std::vector<LocalPiece> local(def.pieces.size());
            int localPlaced = 0;
            for (std::size_t pi = 0; pi < def.pieces.size(); ++pi) {
                if (!post_ && static_cast<int>(plan_.pieces.size()) + localPlaced >= kMaxCampPieces) {
                    if (pi == 0) break;
                    continue;
                }
                const VignettePiece& vp = def.pieces[pi];
                if (vp.form == 0) {
                    if (pi == 0) break;
                    continue;
                }
                const double yawJit =
                    vp.jitter > 0.0
                        ? (hash01(o_.seed, idHash ^ 0x517CC1B727220A95ull,
                                  static_cast<std::uint64_t>(pi) * 31ull + static_cast<std::uint64_t>(plan_.pieces.size())) *
                               2.0 -
                           1.0) *
                              vp.jitter
                        : 0.0;

                if (vp.onParent >= 0) {
                    if (vp.onParent >= static_cast<int>(pi) || !local[static_cast<std::size_t>(vp.onParent)].ok) continue;
                    const auto& par = local[static_cast<std::size_t>(vp.onParent)];
                    constexpr double kSurfaceRecess = 2.0;
                    constexpr double kDegToRad = kPi / 180.0;
                    const double baseMinZ = std::max(0.0, vp.shape.minZ);
                    const double dzTilt = (par.shape.offX + vp.dx) * std::tan(par.piece.at.roll * kDegToRad) +
                                          (par.shape.offY + vp.dy) * std::tan(par.piece.at.pitch * kDegToRad);
                    const double z = par.piece.at.z + par.shape.maxZ - kSurfaceRecess + dzTilt - baseMinZ + vp.dz;
                    const Vec2 pos =
                        offset(par.piece.at.pos, par.piece.at.heading, par.shape.offX + vp.dx, par.shape.offY + vp.dy);
                    const double heading = wrap(par.piece.at.heading + vp.yaw + yawJit);
                    Footprint f;
                    const Vec2 r = headingRight(heading), u = headingForward(heading);
                    f.center = {pos.x + r.x * vp.shape.offX + u.x * vp.shape.offY,
                                pos.y + r.y * vp.shape.offX + u.y * vp.shape.offY};
                    f.halfX = vp.shape.halfX;
                    f.halfY = vp.shape.halfY;
                    f.heading = heading;
                    f.zMin = z + baseMinZ + 1.0;
                    f.zMax = z + baseMinZ + std::max(8.0, vp.shape.height);
                    bool ok = true;
                    for (const auto& o : obstacles_) {
                        if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 8.0) continue;
                        if (overlaps(f, o, 2.0)) {
                            ok = false;
                            break;
                        }
                    }
                    for (std::size_t j = 0; ok && j < planned_.size(); ++j)
                        if (overlaps(f, planned_[j], 2.0)) ok = false;
                    for (std::size_t j = 0; ok && j < pi; ++j) {
                        if (!local[j].ok || static_cast<int>(j) == vp.onParent) continue;
                        if (overlaps(f, local[j].foot, 1.0)) ok = false;
                    }
                    if (!ok) continue;
                    local[pi] = {true, CampPiece{vp.role, vp.form, {true, pos, heading, z, par.piece.at.pitch, par.piece.at.roll}, -1},
                                 vp.shape, f};
                    ++localPlaced;
                    continue;
                }

                const Vec2 pos = offset(spot.pos, spot.heading, vp.dx, vp.dy);
                const double heading = wrap(spot.heading + vp.yaw + yawJit);
                const double pZRef = zRefAt(pos, anchorFit.z + 100.0);
                const double pBump = std::max(kMaxBump, 0.04 * std::max(vp.shape.halfX, vp.shape.halfY) * 2.0);
                const double pTilt = roleTilt(vp.role);
                GroundFit fit = fitToGround(g_, pos, heading, pZRef, vp.shape, pTilt, pBump, levelTolerance(vp.shape));
                if (!fit.ok) {
                    constexpr double kDegToRad = kPi / 180.0;
                    const double dzAnchor = vp.dx * std::tan(anchorFit.roll * kDegToRad) +
                                            vp.dy * std::tan(anchorFit.pitch * kDegToRad);
                    const auto land = g_.landAt(pos);
                    const auto water = g_.waterAt(pos);
                    const bool wet =
                        land && water && *land < *water && !g_.onSurface(pos, anchorFit.z + dzAnchor, 60.0).value_or(false);
                    if (!wet) {
                        fit.ok = true;
                        fit.z = anchorFit.z + dzAnchor;
                        fit.pitch = std::clamp(anchorFit.pitch, -pTilt, pTilt);
                        fit.roll = std::clamp(anchorFit.roll, -pTilt, pTilt);
                    }
                }
                if (!fit.ok) {
                    if (pi == 0) break;
                    continue;
                }
                const double zFinal = fit.z - roleSink(vp.role) + vp.dz;
                const Footprint f = footAt(pos, heading, zFinal, vp.shape);
                if (!clear(f, false, false, 4.0)) {
                    if (pi == 0) break;
                    continue;
                }
                bool sibOk = true;
                for (std::size_t j = 0; j < pi; ++j) {
                    if (!local[j].ok) continue;
                    const double sibMargin =
                        (vp.role == CampRole::Barrier && local[j].piece.role == CampRole::Barrier) ? -10.0 : -2.0;
                    if (overlaps(f, local[j].foot, sibMargin)) {
                        sibOk = false;
                        break;
                    }
                }
                if (!sibOk) {
                    if (pi == 0) break;
                    continue;
                }
                local[pi] = {true, CampPiece{vp.role, vp.form, {true, pos, heading, zFinal, fit.pitch, fit.roll}, -1},
                             vp.shape, f};
                ++localPlaced;
            }

            if (!local[0].ok) continue;

            const int vigGroup = ++nextGroup_;
            VignetteOutcome outcome;
            outcome.ok = true;
            outcome.hasRoot = true;
            outcome.rootPiece = local[0].piece;
            for (const auto& lp : local) {
                if (!lp.ok) continue;
                ++plan_.wanted;
                plan_.pieces.push_back(lp.piece);
                planned_.push_back(lp.foot);
                plannedGroup_.push_back(vigGroup);
                ++placedOut;
                ++outcome.placed;
                const std::size_t rIdx = static_cast<std::size_t>(lp.piece.role);
                if (rIdx < outcome.roleCounts.size()) ++outcome.roleCounts[rIdx];
                if (lp.piece.role == CampRole::Watch) {
                    const CampPost wp{lp.piece.at.pos, lp.piece.at.z, lp.piece.at.heading};
                    plan_.watches.push_back(wp);
                    outcome.watches.push_back(wp);
                }
            }
            if (detail) *detail = outcome;
            return true;
        }
        return false;
    }

    bool clear(const Footprint& f, bool roadOk, bool yardOk, double pieceMargin = 6.0, int siblingGroup = 0,
               double siblingMargin = 6.0) const {
        if (inDoorExclusion(f)) return false;
        const double margin = roadOk ? 4.0 : 12.0;  // a block may stand close by a kerb or a hydrant
        for (const auto& o : obstacles_) {
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 16.0) continue;
            if (overlaps(f, o, margin)) return false;
        }
        for (std::size_t i = 0; i < planned_.size(); ++i) {
            if (static_cast<int>(i) == ignore_) continue;
            const double m = (siblingGroup > 0 && plannedGroup_[i] == siblingGroup) ? siblingMargin : pieceMargin;
            if (overlaps(f, planned_[i], m)) return false;
        }
        if (!yardOk)
            for (const auto& y : yards_) {
                Footprint flat = f;
                flat.zMin = -1e9;
                flat.zMax = 1e9;
                if (distance(y.center, f.center) <= reachOf(y) + reachOf(f) + kYardGap && overlaps(flat, y, kYardGap))
                    return false;
            }
        if (!roadOk && !onRoads_ && roadGap(f.center, roads_, f.zMin) < reachOf(f) + 30.0) return false;
        return true;
    }

    // Spots tucked flush against nearby tall walls, facing outward perpendicular to the wall.
    std::vector<Candidate> wallBackedSpots(Vec2 near, double maxDist, const PieceShape& shape, double preferFacing) const {
        std::vector<Candidate> spots;
        for (const auto& o : obstacles_) {
            if (o.zMax - o.zMin < 140.0 || 2.0 * std::max(o.halfX, o.halfY) < 110.0) continue;
            if (o.zMin >= plan_.coreZ + 120.0 || o.zMax <= plan_.coreZ + 140.0) continue;
            if (distance(o.center, near) - reachOf(o) > maxDist) continue;
            const Vec2 r = headingRight(o.heading), u = headingForward(o.heading);
            const struct {
                Vec2 n;
                Vec2 t;
                double depth, length;
            } sides[] = {
                {u, r, o.halfY, o.halfX},
                {{-u.x, -u.y}, {-r.x, -r.y}, o.halfY, o.halfX},
                {r, {-u.x, -u.y}, o.halfX, o.halfY},
                {{-r.x, -r.y}, u, o.halfX, o.halfY},
            };
            for (const auto& s : sides) {
                if (s.length < shape.halfX + 12.0) continue;
                const double faceHeading = bearing({0, 0}, s.n);
                const double out = s.depth + shape.halfY - shape.offY + 18.0;
                const double maxSlide = std::max(0.0, s.length - shape.halfX - 12.0);
                const Vec2 dNear{near.x - o.center.x, near.y - o.center.y};
                const double proj = std::clamp(dNear.x * s.t.x + dNear.y * s.t.y, -maxSlide, maxSlide);
                std::vector<double> slides{proj};
                if (std::abs(proj) > 24.0) slides.push_back(0.0);
                const double step = std::max(90.0, shape.halfX * 2.0 + 36.0);
                if (proj + step <= maxSlide) slides.push_back(proj + step);
                if (proj - step >= -maxSlide) slides.push_back(proj - step);
                for (double slide : slides) {
                    const Vec2 p{o.center.x + s.n.x * out + s.t.x * slide, o.center.y + s.n.y * out + s.t.y * slide};
                    const double d = distance(p, near);
                    if (d > maxDist) continue;
                    // Keep wall faces that open toward the camp courtyard rather than the far side of a building.
                    if (d > 40.0 && turnBetween(faceHeading, bearing(p, near)) > 105.0) continue;
                    const double score = -d / std::max(1.0, maxDist) +
                                         0.6 * (1.0 - turnBetween(faceHeading, preferFacing) / 180.0);
                    spots.push_back({p, faceHeading, score});
                }
            }
        }
        byScore(spots);
        return spots;
    }

    // Place a small prop directly on top of a placed Table or Crate without fitToGround or ground sink.
    bool placeOnTop(const CampPiece& parent, const PieceShape& parentShape, int parentPlannedIdx, CampRole childRole,
                    double localX, double localY, double yawOffset) {
        if (!hasKitRole(childRole)) return false;
        ++plan_.wanted;
        int index = -1;
        const CampItem* it = item(childRole, static_cast<std::uint64_t>(plan_.wanted), &index);
        if (!it) {
            --plan_.wanted;
            return false;
        }
        const double maxX = std::max(0.0, parentShape.halfX - 4.0);
        const double maxY = std::max(0.0, parentShape.halfY - 4.0);
        const double lx = std::clamp(localX, -maxX, maxX);
        const double ly = std::clamp(localY, -maxY, maxY);
        const Vec2 pos = offset(parent.at.pos, parent.at.heading, parentShape.offX + lx, parentShape.offY + ly);
        const double heading = wrap(parent.at.heading + yawOffset);
        // Tabletop props have their origin at the base; negative OBND minZ (e.g., light glow
        // radii on OilLampOn) extends below the base and must not lift the prop off the surface.
        // Vanilla tables/crates (MetalTable01, WoodCrate01/02, FootLocker01) have outer rims/cleats
        // ~2 units above the actual flat tabletop/lid, and sloped parents change height across (lx, ly).
        constexpr double kSurfaceRecess = 2.0;
        constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
        const double baseMinZ = std::max(0.0, it->shape.minZ);
        const double dzTilt = (parentShape.offX + lx) * std::tan(parent.at.roll * kDegToRad) +
                              (parentShape.offY + ly) * std::tan(parent.at.pitch * kDegToRad);
        const double z = parent.at.z + parentShape.maxZ - kSurfaceRecess + dzTilt - baseMinZ;
        Footprint f;
        const Vec2 r = headingRight(heading), u = headingForward(heading);
        f.center = {pos.x + r.x * it->shape.offX + u.x * it->shape.offY,
                    pos.y + r.y * it->shape.offX + u.y * it->shape.offY};
        f.halfX = it->shape.halfX;
        f.halfY = it->shape.halfY;
        f.heading = heading;
        f.zMin = z + baseMinZ + 1.0;
        f.zMax = z + baseMinZ + std::max(8.0, it->shape.height);
        bool ok = true;
        for (const auto& o : obstacles_) {
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 8.0) continue;
            if (overlaps(f, o, 2.0)) {
                ok = false;
                break;
            }
        }
        for (std::size_t i = 0; ok && i < planned_.size(); ++i) {
            if (static_cast<int>(i) == parentPlannedIdx) continue;
            if (overlaps(f, planned_[i], 2.0)) ok = false;
        }
        if (!ok) {
            --plan_.wanted;
            if (post_ && index >= 0) used_[static_cast<std::size_t>(index)] = false;
            return false;
        }
        CampPiece piece{childRole, it->form, {true, pos, heading, z, parent.at.pitch, parent.at.roll}, index};
        plan_.pieces.push_back(piece);
        planned_.push_back(f);
        plannedGroup_.push_back(0);
        return true;
    }

    // Spots round c: at each distance, count angles spread over the arc of width span
    // (degrees each side of mid); facing: each piece faces c (or away when !toward).
    std::vector<Candidate> ringAround(Vec2 c, std::vector<double> dists, int count, double mid, double span, bool toward) {
        std::vector<Candidate> out;
        const std::uint64_t salt = static_cast<std::uint64_t>(plan_.pieces.size()) * 131 + planned_.size();
        const double jitter = hash01(o_.seed, salt, 9) * (span * 2.0 / std::max(1, count));
        for (double d : dists) {
            if (d <= 0.0) {
                out.push_back({c, plan_.facing, 0.0});
                continue;
            }
            for (int k = 0; k < count; ++k) {
                // from the middle of the arc outward, alternating sides
                const double step = (span * 2.0) / std::max(1, count);
                const int side = (k % 2 == 0) ? 1 : -1;
                const double a = wrap(mid + side * (((k + 1) / 2) * step) + jitter * (span >= 180.0 ? 1.0 : 0.0));
                const Vec2 p = along(c, a, d);
                const double h = toward ? bearing(p, c) : bearing(c, p);
                out.push_back({p, h, 0.0});
            }
        }
        return out;
    }

    void commitPlaced(CampRole role, const CampItem& it, int index, const Candidate& c, const GroundFit& fit,
                      double zFinal, const Footprint& f, int siblingGroup, CampPiece* placed, PieceShape* placedShape,
                      int* placedIdx) {
        CampPiece piece{role, it.form, {true, c.pos, c.heading, zFinal, fit.pitch, fit.roll}, index};
        plan_.pieces.push_back(piece);
        planned_.push_back(f);
        plannedGroup_.push_back(siblingGroup);
        const int pid = static_cast<int>(planned_.size() - 1);
        if (role == CampRole::Tent) tents_.push_back({planned_.size() - 1, c.pos, c.heading, it.shape, 0});
        if (placed) *placed = piece;
        if (placedShape) *placedShape = it.shape;
        if (placedIdx) *placedIdx = pid;
    }

    bool place(CampRole role, const std::vector<Candidate>& spots, bool roadOk = false, CampPiece* placed = nullptr,
               bool yardOk = false, double pieceMargin = 6.0, int siblingGroup = 0, double siblingMargin = 6.0,
               PieceShape* placedShape = nullptr, int* placedIdx = nullptr) {
        ++plan_.wanted;
        int index = -1;
        const CampItem* it = item(role, static_cast<std::uint64_t>(plan_.wanted), &index);
        if (!it) {
            --plan_.wanted;
            return false;
        }
        const double sink = roleSink(role);
        const bool avoidAdjDup = noAdjDuplicateRole(role);
        struct DeferredHit {
            bool valid = false;
            Candidate c;
            GroundFit fit;
            double zFinal = 0.0;
            Footprint foot;
        } deferred;

        for (const auto& c : spots) {
            const double zRef = roadOk ? std::max(gateZ_, zRefAt(c.pos, gateZ_ + 100.0)) : zRefAt(c.pos, plan_.coreZ + 100.0);
            // a big piece (a tower on its legs, a tent) spans more uneven ground than a sandbag
            const double bump = std::max(kMaxBump, 0.04 * std::max(it->shape.halfX, it->shape.halfY) * 2.0);
            GroundFit fit = fitToGround(g_, c.pos, c.heading, zRef, it->shape, it->maxTilt, bump, levelTolerance(it->shape));
            if (!fit.ok && roadOk && (role == CampRole::Block || role == CampRole::Watch) && gateZ_ > -1e8) {
                // on the asphalt where the data cannot tell (a bridge deck, a sloped road
                // piece): the road's own height, level
                fit = GroundFit{};
                fit.ok = true;
                fit.z = gateZ_;
            }
            if (!fit.ok) continue;
            const double zFinal = fit.z + it->raise - sink;
            const Footprint f = footAt(c.pos, c.heading, zFinal, it->shape);
            if (!clear(f, roadOk, yardOk, pieceMargin, siblingGroup, siblingMargin)) continue;
            if (avoidAdjDup && hasSameFormNear(it->form, c.pos, 140.0)) {
                if (!deferred.valid) deferred = {true, c, fit, zFinal, f};
                continue;
            }
            commitPlaced(role, *it, index, c, fit, zFinal, f, siblingGroup, placed, placedShape, placedIdx);
            return true;
        }
        if (deferred.valid) {
            commitPlaced(role, *it, index, deferred.c, deferred.fit, deferred.zFinal, deferred.foot, siblingGroup, placed,
                         placedShape, placedIdx);
            return true;
        }
        ++plan_.missing;
        // a post's piece that found no ground here is tried again by the next rule (a wall not
        // round the watch post goes by the road or round the camp)
        if (post_ && index >= 0) used_[static_cast<std::size_t>(index)] = false;
        return false;
    }

    // Where to look for the ground at p: from just above the land there (a street or a lot
    // laid on it is found; a deck or a roof well above it is not).
    double zRefAt(Vec2 p, double fallback) const {
        if (const auto land = g_.landAt(p)) return *land + 100.0;
        return fallback;
    }

    // How far the open ground runs from the road's edge on one side (+1 right) before a
    // wall or a building (up to 600).
    double openSide(Vec2 at, double heading, double half, double side) const {
        for (double d = 0.0; d <= 600.0; d += 20.0) {
            const Vec2 p = offset(at, heading, side * (half + d), 0.0);
            for (const auto& o : obstacles_)
                if (o.zMax - o.zMin >= 150.0 && o.zMin < gateZ_ + 150.0 && o.zMax > gateZ_ + 150.0 && contains(o, p))
                    return std::max(0.0, d - 30.0);
        }
        return 600.0;
    }

    // Pieces side by side from u0 to u1 across the road (u: to the right of dir), at ahead,
    // with slight deterministic micro-jitter and tight sibling seams for a solid chicane.
    int lineAcross(Vec2 at, double dir, double u0, double u1, double ahead, int maxCount = -1, bool fromRight = false) {
        const int lineGroup = ++nextGroup_;
        double u = fromRight ? u1 : u0;
        int slot = 0;
        int placedHere = 0;
        while ((fromRight ? (u > u0 + 20.0) : (u < u1 - 20.0)) && (maxCount < 0 || placedHere < maxCount)) {
            int next = -1;
            for (std::size_t i = 0; i < kit_.size(); ++i)
                if (!used_[i] && kit_[i].role == CampRole::Block) {
                    next = static_cast<int>(i);
                    break;
                }
            if (next < 0) return placedHere;
            const double w = std::max(40.0, 2.0 * kit_[static_cast<std::size_t>(next)].shape.halfX);
            if (fromRight) {
                if (u - w < u0 - 40.0) return placedHere;
            } else {
                if (u + w > u1 + 40.0) return placedHere;  // the gap stays open
            }
            const double mid = fromRight ? (u - w / 2.0) : (u + w / 2.0);
            const std::uint64_t salt = static_cast<std::uint64_t>(next) * 37 + static_cast<std::uint64_t>(slot) * 13 +
                                       static_cast<std::uint64_t>(lineGroup) * 97;
            const double yawJitter = (hash01(o_.seed, 811, salt) * 2.0 - 1.0) * 4.5;
            const double foreJitter = (hash01(o_.seed, 823, salt) * 2.0 - 1.0) * 6.0;
            const double h = wrap(dir + yawJitter);
            // round a hydrant or a barrel on the asphalt: along the road first, then a little across
            std::vector<Candidate> spots;
            for (double across : {0.0, 24.0, -24.0})
                for (double nudge : {0.0, 40.0, -40.0, 80.0, -80.0, 120.0, -120.0, 180.0, -180.0})
                    spots.push_back({offset(at, dir, mid + across, ahead + foreJitter + nudge), h, 0.0});
            if (place(CampRole::Block, spots, true, nullptr, true, 6.0, lineGroup, -8.0)) ++placedHere;
            u += (fromRight ? -1.0 : 1.0) * std::max(32.0, w - 4.0);
            ++slot;
        }
        return placedHere;
    }

    // Two staggered lines with the gap at opposite ends (S-curve chicane) whenever n >= 3,
    // alternating left-vs-right entry deterministically by seed; single open-shoulder check
    // for safe rear checkpoints; single centered gap when fewer than 3 blocks remain.
    void layBlock(Vec2 at, double dir, double half, double wL, double wR, double gap, int maxBlocks = -1) {
        const int avail = count(CampRole::Block);
        const int n = (maxBlocks >= 0) ? std::min(avail, maxBlocks) : avail;
        if (n <= 0) return;
        const bool flipSide = hash01(o_.seed, 853, 19) < 0.5;
        if (o_.safeRear) {
            if (flipSide) {
                lineAcross(at, dir, -half + gap, wR, 0.0, n, false);
            } else {
                lineAcross(at, dir, -wL, half - gap, 0.0, n, false);
            }
            return;
        }
        if (n < 3) {
            int rem = n;
            rem -= lineAcross(at, dir, -wL, -gap / 2.0, 0.0, rem, false);
            if (rem > 0) lineAcross(at, dir, gap / 2.0, wR, 0.0, rem, false);
            return;
        }
        const int firstCap = (n <= 5) ? ((n + 1) / 2) : n;
        const bool anchorGap = (n < 4);
        if (flipSide) {
            const int placed1 = lineAcross(at, dir, -half + gap, wR, 130.0, firstCap, false);
            const int rem = std::max(0, n - placed1);
            if (rem > 0) lineAcross(at, dir, -wL, half - gap, -130.0, rem, anchorGap);
        } else {
            const int placed1 = lineAcross(at, dir, -wL, half - gap, 130.0, firstCap, anchorGap);
            const int rem = std::max(0, n - placed1);
            if (rem > 0) lineAcross(at, dir, -half + gap, wR, -130.0, rem, false);
        }
    }

    // A watch post at the road's edge: both sides tried, the higher and covered side first
    // (and not the side of the post before), behind the block or level with it, looking
    // down the road toward the enemy.
    bool placeWatchByRoad(Vec2 gate, double dir, double half, int notSide, CampPiece& post) {
        int index = -1;
        const CampItem* peek = nullptr;
        for (std::size_t i = 0; i < kit_.size(); ++i)
            if (!used_[i] && kit_[i].role == CampRole::Watch) {
                peek = &kit_[i];
                index = static_cast<int>(i);
                break;
            }
        if (!peek) return false;
        std::vector<Candidate> spots;
        for (double s : {1.0, -1.0}) {
            const auto h = g_.at(offset(gate, dir, s * (half + 300.0), 0.0), zRefAt(offset(gate, dir, s * (half + 300.0), 0.0), gateZ_ + 100.0));
            double cover = 0.0;
            for (const auto& o : obstacles_)
                if (tall(o, gateZ_) && distance(o.center, offset(gate, dir, s * (half + 300.0), 0.0)) < 500.0 + reachOf(o)) cover = 0.5;
            const double sideScore = (h ? (*h - gateZ_) * 0.01 : -1.0) + cover - (notSide != 0 && s == notSide ? 0.6 : 0.0) +
                                     0.1 * hash01(o_.seed, static_cast<std::uint64_t>(index), s > 0 ? 1 : 2);
            for (int k = 0; k <= 9; ++k)
                for (double ahead : {-150.0, 0.0, -300.0, 120.0, -450.0, -600.0, 250.0, -750.0}) {
                    const double lateral = half + peek->shape.halfX + 60.0 + k * 60.0;
                    spots.push_back({offset(gate, dir, s * lateral, ahead), dir, sideScore - k * 0.08 - std::abs(ahead + 150.0) / 1500.0});
                }
        }
        byScore(spots);
        if (place(CampRole::Watch, spots, false, &post)) return true;
        // no room on the verge (a bank, a kerb, a yard): on the asphalt's edge behind the block
        std::vector<Candidate> edge;
        for (double s : {1.0, -1.0})
            for (double ahead : {-320.0, -420.0, -520.0, -640.0})
                edge.push_back({offset(gate, dir, s * std::max(0.0, half - peek->shape.halfX - 10.0), ahead), dir, 0.0});
        if (place(CampRole::Watch, edge, true, &post)) return true;
        // nor there: out from the gate, on whatever ground there is
        std::vector<Candidate> out;
        for (double d : {400.0, 600.0, 800.0})
            for (const auto& c : ringAround(gate, {d}, 16, dir, 180.0, false)) out.push_back({c.pos, dir, 0.0});
        return place(CampRole::Watch, out, false, &post);
    }

    // Flags made to hang on a wall: on the face of a building or a wall near the gate or the
    // camp (or of our own tower or barricade wall), at a man's height, facing out; with no
    // wall near, left out (a banner standing alone in the grass is wrong).
    void placeWallFlags(Vec2 nearA, Vec2 nearB, int maxFlags) {
        for (int placedCount = 0; placedCount < maxFlags; ++placedCount) {
            if (post_ && count(CampRole::WallFlag) <= 0) return;
            int index = -1;
            const CampItem* it = item(CampRole::WallFlag, static_cast<std::uint64_t>(placedCount), &index);
            if (!it) return;
            struct Spot {
                double dist;
                Vec2 pos;
                double heading;
                const Footprint* host;
            };
            std::vector<Spot> spots;
            auto faces = [&](const Footprint& h) {
                if (h.zMax - h.zMin < 150.0) return;
                const double dA = std::min(distance(h.center, nearA), distance(h.center, nearB)) - reachOf(h);
                if (dA > 900.0) return;
                const Vec2 r = headingRight(h.heading), u = headingForward(h.heading);
                const struct {
                    Vec2 n;
                    double depth, length;
                } sides[] = {{u, h.halfY, h.halfX}, {{-u.x, -u.y}, h.halfY, h.halfX}, {r, h.halfX, h.halfY}, {{-r.x, -r.y}, h.halfX, h.halfY}};
                for (const auto& s : sides) {
                    if (s.length < it->shape.halfX + 10.0) continue;
                    // Wall banners (FlagWallMinutemen01, FlagWallBOS, FlagWallInstitute) face -Y locally,
                    // so +Y points into the host wall; backLocalY is how far the mesh extends toward the wall.
                    const double backLocalY = std::max(0.0, it->shape.offY + it->shape.halfY);
                    const double out = s.depth + backLocalY + 1.5;
                    const Vec2 p{h.center.x + s.n.x * out, h.center.y + s.n.y * out};
                    spots.push_back({std::min(distance(p, nearA), distance(p, nearB)), p, wrap(bearing({0, 0}, s.n) + 180.0), &h});
                }
            };
            // a banner hangs on a building's wall: with the real walls known only on those (a
            // lamp post's or a tree's rough box, or our own tent, is no wall: seen 2026-11-28,
            // banners standing in the middle of a street)
            if (o_.walls && !o_.walls->empty()) {
                for (const auto& w : *o_.walls) faces(w);
            } else {
                for (const auto& o : obstacles_) faces(o);
                for (const auto& p : planned_) faces(p);
            }
            std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.dist < b.dist; });
            bool done = false;
            for (const auto& s : spots) {
                const auto ground = g_.at(s.pos, zRefAt(s.pos, plan_.coreZ + 100.0));
                if (!ground) continue;
                const double z = *ground + 60.0;  // hung, its foot off the ground (no ground sink)
                const Footprint f = footAt(s.pos, s.heading, z, it->shape);
                if (inDoorExclusion(f)) continue;
                bool ok = true;
                const bool realWall = o_.walls && !o_.walls->empty();
                for (const auto& o : obstacles_)
                    if (&o != s.host && distance(o.center, f.center) <= reachOf(o) + reachOf(f) + 8.0 && overlaps(f, o, 4.0) &&
                        !(realWall && overlaps(o, *s.host, 0.0))) {  // world.bin's box of that same building
                        ok = false;
                        break;
                    }
                for (const auto& p : planned_)
                    if (ok && &p != s.host && overlaps(f, p, 4.0)) ok = false;
                if (!ok) continue;
                plan_.pieces.push_back({CampRole::WallFlag, it->form, {true, s.pos, s.heading, z, 0.0, 0.0}, index});
                planned_.push_back(f);
                plannedGroup_.push_back(0);
                done = true;
                break;
            }
            if (!done) return;  // no wall for it, nor for the rest: left out
        }
    }

    // The walls left: along both road edges from the block back toward our side (a funnel
    // to the gate), turned to run with the road, alternating sides.
    // (role Block: the blocks no line took, on the edges out toward the enemy instead)
    void wings(Vec2 gate, double dir, double wL, double wR, CampRole role = CampRole::Barrier) {
        int k = 0;
        const bool block = role == CampRole::Block;
        while (count(role) > 0 && k < 16) {
            const double side = (k % 2 == 0) ? 1.0 : -1.0;
            const double back = block ? 600.0 + (k / 2) * 170.0 : -260.0 - (k / 2) * 160.0;
            ++k;
            std::vector<Candidate> spots;
            for (double out : {50.0, 110.0, 170.0, 240.0, 320.0})
                for (double nudge : {0.0, 50.0, -50.0})
                    spots.push_back({offset(gate, dir, side * ((side > 0 ? wR : wL) + out), back + nudge), wrap(dir + 90.0), 0.0});
            place(role, spots, true, nullptr, block);
        }
    }

    // Curved horseshoe sandbag bunker round a watch post: 3 barriers angled -22, 0, +22 deg
    // (or 2 angled -16, +16 deg when only 2 remain), allowing slight sibling overlap (-10.0)
    // so corners meet seamlessly; optional ammo box tucked behind the sandbags.
    void placeBunkerArc(const CampPiece& post, int wantBarriers, bool allowDressing) {
        if (wantBarriers <= 0 || !hasKitRole(CampRole::Barrier)) return;
        const auto it = std::find_if(kit_.begin(), kit_.end(), [&](const CampItem& k) { return k.form == post.form; });
        const bool compactPost = (post.form == 0x0005DD9Bu);
        const double hx = it != kit_.end() ? it->shape.halfX : (compactPost ? 32.0 : 120.0);
        const double hy = it != kit_.end() ? it->shape.halfY : (compactPost ? 28.0 : 80.0);
        const PieceShape bShape = peekShape(CampRole::Barrier);
        const double bhx = std::max(36.0, bShape.halfX);
        const double bhy = std::max(16.0, bShape.halfY);
        const double h = post.at.heading;
        const double frontDist = hy + bhy + 36.0;
        std::vector<Candidate> slots;
        if (wantBarriers >= 3) {
            const double rad22 = 22.0 * kPi / 180.0;
            const double xWing = bhx * (1.0 + std::cos(rad22)) + bhy * std::sin(rad22) - 4.0;
            const double yWing = bhx * std::sin(rad22);
            slots.push_back({offset(post.at.pos, h, 0.0, frontDist), h, 0.0});
            slots.push_back({offset(post.at.pos, h, -xWing, frontDist - yWing), wrap(h - 22.0), 0.0});
            slots.push_back({offset(post.at.pos, h, xWing, frontDist - yWing), wrap(h + 22.0), 0.0});
        } else if (wantBarriers == 2) {
            const double rad16 = 16.0 * kPi / 180.0;
            const double x2 = bhx * std::cos(rad16) + bhy * std::sin(rad16) - 2.0;
            const double y2 = bhx * std::sin(rad16) * 0.5;
            slots.push_back({offset(post.at.pos, h, -x2, frontDist - y2), wrap(h - 16.0), 0.0});
            slots.push_back({offset(post.at.pos, h, x2, frontDist - y2), wrap(h + 16.0), 0.0});
        } else {
            slots.push_back({offset(post.at.pos, h, 0.0, frontDist), h, 0.0});
        }
        // Flank slots serve as the 4th+ horseshoe pieces or fallbacks when a wall sits just ahead.
        slots.push_back({offset(post.at.pos, h, -(hx + bhy + 36.0), 0.0), wrap(h - 82.0), 0.0});
        slots.push_back({offset(post.at.pos, h, hx + bhy + 36.0, 0.0), wrap(h + 82.0), 0.0});
        const int bunkerGroup = ++nextGroup_;
        int placedBarriers = 0;
        for (const auto& s : slots) {
            if (placedBarriers >= wantBarriers) break;
            if (campBudgetFull()) break;
            if (post_ ? count(CampRole::Barrier) <= 0 : barriersUsed_ >= effectiveBarriers()) break;
            std::vector<Candidate> tries;
            for (double nudge : {0.0, -24.0, 24.0, -48.0, 48.0})
                tries.push_back({along(s.pos, s.heading, nudge), s.heading, 0.0});
            const int wanted = plan_.wanted, missing = plan_.missing;
            if (place(CampRole::Barrier, tries, false, nullptr, false, 6.0, bunkerGroup, -10.0)) {
                ++placedBarriers;
                if (!post_) ++barriersUsed_;
            } else {
                // Only charge wanted/missing if a slot fails and we cannot fill wantBarriers from fallbacks.
                plan_.wanted = wanted;
                plan_.missing = missing;
            }
        }
        if (placedBarriers > 0 && allowDressing && hasKitRole(CampRole::Dressing)) {
            const double side = hash01(o_.seed, 733, static_cast<std::uint64_t>(bunkerGroup)) < 0.5 ? 1.0 : -1.0;
            const double yaw = wrap(h + (hash01(o_.seed, 739, static_cast<std::uint64_t>(bunkerGroup)) * 2.0 - 1.0) * 25.0);
            std::vector<Candidate> boxSpots{
                {offset(post.at.pos, h, side * 38.0, hy + 24.0), yaw, 0.0},
                {offset(post.at.pos, h, -side * 38.0, hy + 24.0), yaw, 0.0},
                {offset(post.at.pos, h, side * (hx * 0.55), hy + 18.0), yaw, 0.0},
            };
            const int wanted = plan_.wanted, missing = plan_.missing;
            if (place(CampRole::Dressing, boxSpots, false, nullptr, false, 2.0)) {
                if (!post_ && watchDressing_ > 0) --watchDressing_;
            } else {
                plan_.wanted = wanted;
                plan_.missing = missing;
            }
        }
    }

    // Walls round a watch post (checkpoint): curved sandbag horseshoe bunker.
    void wallsRound(const CampPiece& post, int n, bool allowDressing) {
        const int want = std::min(n, count(CampRole::Barrier));
        placeBunkerArc(post, want, allowDressing);
    }

    // The camp's middle: flat clear ground off the roads near the sector's point, with
    // something solid toward the enemy and shelter round it. In dense urban areas where no
    // off-road clearing exists within reach, allow nearby streets/plazas before drifting far away.
    bool pickCore() {
        if (pickCoreWithin(o_.center, o_.reach, 9.0, 48.0, 150.0)) return true;
        // Dense city blocks (Boston, Concord): pitch on a nearby street or plaza rather than 2 blocks away.
        onRoads_ = true;
        if (pickCoreWithin(o_.center, o_.reach * 0.85, 9.0, 48.0, 120.0)) return true;
        if (pickCoreWithin(o_.center, o_.reach, 12.0, 64.0, 120.0)) return true;
        onRoads_ = false;
        // Still nothing close: look farther out off-road (rougher hillside / broken lot), then roads.
        for (auto [reach, tilt, bump] : {std::tuple{o_.reach * 1.8, 9.0, 48.0},
                                         std::tuple{o_.reach * 1.8, 15.0, 90.0}})
            if (pickCoreWithin(o_.center, reach, tilt, bump, 150.0)) return true;
        onRoads_ = true;
        return pickCoreWithin(o_.center, o_.reach * 1.8, 12.0, 64.0, 120.0);
    }

    // A post's camp: near the gate, a smaller middle.
    bool pickCoreNear(Vec2 at) {
        const double facing = plan_.facing;
        for (double reach : {900.0, 1500.0})
            if (pickCoreWithin(at, reach, 9.0, 48.0, 120.0)) {
                plan_.facing = facing;  // the post's own front
                return true;
            }
        return false;
    }

    // Only something big keeps the camp's middle away (a car, a crate or a fallen sign
    // does not: each piece still keeps clear of it); nor in other people's yards.
    bool clearOfBig(const Footprint& f) const {
        for (const auto& o : obstacles_) {
            if (std::max(o.halfX, o.halfY) < 100.0 && o.zMax - o.zMin < 150.0) continue;
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 16.0) continue;
            if (overlaps(f, o, 12.0)) return false;
        }
        for (const auto& y : yards_) {
            Footprint flat = f;
            flat.zMin = -1e9;
            flat.zMax = 1e9;
            if (distance(y.center, f.center) <= reachOf(y) + reachOf(f) + kYardGap && overlaps(flat, y, kYardGap)) return false;
        }
        return true;
    }

    bool pickCoreWithin(Vec2 center, double reach, double maxTilt, double maxBump, double coreHalf) {
        const PieceShape core{coreHalf, coreHalf, 0.0, 0.0, 200.0};
        Candidate best;
        bool found = false;
        int n = 0, steep = 0, wet = 0, unknown = 0, blocked = 0, onRoad = 0;
        const double step = 160.0;
        const int k = static_cast<int>(reach / step);
        for (int i = -k; i <= k; ++i) {
            for (int j = -k; j <= k; ++j) {
                const Vec2 p{center.x + i * step, center.y + j * step};
                const double d = distance(p, center);
                if (d > reach) continue;
                ++n;
                const GroundFit fit = fitToGround(g_, p, 0.0, zRefAt(p, o_.z + 100.0), core, maxTilt, maxBump);
                if (!fit.ok) {
                    ++(fit.why == "water" ? wet : fit.why == "off the known ground" ? unknown : steep);
                    continue;
                }
                const Footprint f = footAt(p, 0.0, fit.z, core);
                if (!clearOfBig(f) || pointInDoorExclusion(p, fit.z)) {
                    ++blocked;
                    continue;
                }
                if (!onRoads_ && roadGap(p, roads_, fit.z) < coreHalf * 2.0) {
                    ++onRoad;
                    continue;
                }
                double front = 0.0, shelter = 0.0;
                for (const auto& o : obstacles_) {
                    if (!tall(o, fit.z)) continue;
                    const double gap = distance(o.center, p) - reachOf(o);
                    if (gap > 900.0) continue;
                    shelter = std::max(shelter, gap < 600.0 ? 1.0 - std::max(0.0, gap) / 600.0 : 0.0);
                    if (o_.enemyHeading && turnBetween(bearing(p, o.center), *o_.enemyHeading) <= 60.0)
                        front = std::max(front, 1.0 - std::max(0.0, gap) / 900.0);
                }
                // Common sense with real walls known: the back to a wall (a corner better), not
                // the open middle of a street; not on a street piece.
                double wallBack = 0.0;
                if (o_.walls && !o_.walls->empty()) {
                    double nearest = 1e18;
                    std::vector<double> sides;  // bearings of walls within 420
                    for (const auto& w : *o_.walls) {
                        if (w.zMax < fit.z + 120.0 || w.zMin > fit.z + 150.0) continue;
                        if (distance(w.center, p) > reachOf(w) + 700.0) continue;
                        const Vec2 r = headingRight(w.heading), u = headingForward(w.heading);
                        const Vec2 dv{p.x - w.center.x, p.y - w.center.y};
                        const double lx = std::clamp(dv.x * r.x + dv.y * r.y, -w.halfX, w.halfX);
                        const double ly = std::clamp(dv.x * u.x + dv.y * u.y, -w.halfY, w.halfY);
                        const Vec2 q{w.center.x + r.x * lx + u.x * ly, w.center.y + r.y * lx + u.y * ly};
                        const double gap = distance(q, p);
                        nearest = std::min(nearest, gap);
                        if (gap <= 420.0) sides.push_back(bearing(p, q));
                    }
                    if (nearest <= 320.0) wallBack += 1.2 * (1.0 - std::max(0.0, nearest - coreHalf) / 320.0);
                    else if (nearest > 480.0) wallBack -= 0.9;  // the open middle
                    bool corner = false;
                    for (std::size_t a = 0; a < sides.size() && !corner; ++a)
                        for (std::size_t b = a + 1; b < sides.size() && !corner; ++b) {
                            const double t = turnBetween(sides[a], sides[b]);
                            corner = t >= 60.0 && t <= 135.0;
                        }
                    if (corner) wallBack += 0.6;
                }
                if (o_.streets)
                    for (const auto& s : *o_.streets)
                        if (distance(s.center, p) <= reachOf(s) + coreHalf && contains(s, p)) {
                            wallBack -= 1.5;
                            break;
                        }
                double doorBonus = 0.0;
                if (o_.entrance) {
                    const double dd = distance(o_.entrance->pos, p);
                    const double dt = turnBetween(bearing(o_.entrance->pos, p), o_.entrance->facing);
                    if (dd >= 180.0 && dd <= 650.0 && dt <= 75.0) {
                        const double distFactor = 1.0 - std::abs(dd - 360.0) / 400.0;
                        const double angFactor = 1.0 - dt / 100.0;
                        doorBonus = 1.1 + 0.9 * std::clamp(distFactor, 0.0, 1.0) * std::clamp(angFactor, 0.0, 1.0);
                    } else if (dd > 650.0 && dd <= 900.0 && dt <= 75.0) {
                        doorBonus = 0.5 * (1.0 - (dd - 650.0) / 250.0) * (1.0 - dt / 100.0);
                    }
                }
                const double score = -1.4 * d / reach - 0.04 * std::max(std::abs(fit.pitch), std::abs(fit.roll)) +
                                     0.8 * front + 0.3 * shelter + doorBonus + wallBack +
                                     0.15 * hash01(o_.seed, static_cast<std::uint64_t>(i + 1000),
                                                   static_cast<std::uint64_t>(j + 1000));
                if (!found || score > best.score) {
                    best = {p, 0.0, score};
                    plan_.coreZ = fit.z;
                    found = true;
                }
            }
        }
        if (!found) {
            plan_.why = "no flat clear ground within " + std::to_string(static_cast<int>(reach)) + " (" +
                        std::to_string(n) + " spots: " + std::to_string(steep) + " steep or bumpy, " +
                        std::to_string(wet) + " wet, " + std::to_string(unknown) + " unknown, " +
                        std::to_string(blocked) + " blocked, " + std::to_string(onRoad) + " by a road)";
            return false;
        }
        plan_.core = best.pos;
        if (o_.enemyHeading) {
            plan_.facing = *o_.enemyHeading;
        } else {
            plan_.facing = o_.entrance ? o_.entrance->facing : wrap(hash01(o_.seed, 1, 2) * 360.0);
            // with no front, the camp looks down the nearest road
            double gap = 1e18;
            for (const auto& r : roads_) {
                const double dd = std::min(distance(r.a, best.pos), distance(r.b, best.pos));
                if (dd < gap && dd < 2500.0) {
                    gap = dd;
                    plan_.facing = bearing(best.pos, distance(r.a, best.pos) < distance(r.b, best.pos) ? r.a : r.b);
                }
            }
        }
        return true;
    }

    // Place a single dressing prop on any open surface first, else tucked beside crates/fire.
    bool placeRemainingDressing() {
        for (auto& tbl : tables_) {
            if (tbl.itemsOnTop >= 2) continue;
            const double lx = tbl.itemsOnTop == 0 ? -18.0 : 18.0;
            const double yaw = (hash01(o_.seed, 563, static_cast<std::uint64_t>(plan_.pieces.size())) * 2.0 - 1.0) * 20.0;
            if (placeOnTop(tbl.piece, tbl.shape, tbl.planned, CampRole::Dressing, lx, 0.0, yaw)) {
                ++tbl.itemsOnTop;
                return true;
            }
        }
        for (auto& cr : crates_) {
            if (cr.itemsOnTop >= 1) continue;
            const double yaw = (hash01(o_.seed, 569, static_cast<std::uint64_t>(plan_.pieces.size())) * 2.0 - 1.0) * 20.0;
            if (placeOnTop(cr.piece, cr.shape, cr.planned, CampRole::Dressing, 0.0, 0.0, yaw)) {
                ++cr.itemsOnTop;
                return true;
            }
        }
        return place(CampRole::Dressing, ringAround(hub_, {130.0, 175.0, 220.0}, 12, plan_.facing, 180.0, true), false,
                     nullptr, false, 2.0);
    }

    // Modular camp vignettes: Campfire Hub, Tent Quarter, Field Command Table, Supply Crate Clusters.
    void layCamp(int fires, int tents, int beds, int crates, int workers, int seats, int lights, int decor, int tables,
                 int dressing) {
        const double back = wrap(plan_.facing + 180.0);
        const bool useVigs = hasVignettes();
        const int perimeterReserve = post_ ? 0 : ((o_.flag ? 1 : 0) + o_.watches * 2);
        int remFires = fires;
        int remTables = tables;
        int remSeats = seats;
        int remCrates = crates;
        int remLights = lights;
        int remDressing = dressing;
        int lightsPlaced = 0;

        auto deductVignette = [&](const VignetteOutcome& vo, bool deductFire, bool deductTable, int minCrates) {
            const auto rc = [&](CampRole r) { return vo.roleCounts[static_cast<std::size_t>(r)]; };
            if (deductFire) {
                const int fUsed = std::max(1, rc(CampRole::Fire));
                remFires = std::max(0, remFires - fUsed);
                suppressKitRole(CampRole::Fire, fUsed);
            }
            if (deductTable) {
                const int tUsed = std::max(1, rc(CampRole::Table));
                remTables = std::max(0, remTables - tUsed);
                suppressKitRole(CampRole::Table, tUsed);
            } else if (rc(CampRole::Table) > 0) {
                remTables = std::max(0, remTables - rc(CampRole::Table));
                suppressKitRole(CampRole::Table, rc(CampRole::Table));
            }
            if (rc(CampRole::Seat) > 0) {
                remSeats = std::max(0, remSeats - rc(CampRole::Seat));
                suppressKitRole(CampRole::Seat, rc(CampRole::Seat));
            }
            const int cUsed = std::max(minCrates, rc(CampRole::Crate));
            if (cUsed > 0) {
                remCrates = std::max(0, remCrates - cUsed);
                suppressKitRole(CampRole::Crate, cUsed);
            }
            if (rc(CampRole::Light) > 0) {
                remLights = std::max(0, remLights - rc(CampRole::Light));
                lightsPlaced += rc(CampRole::Light);
                suppressKitRole(CampRole::Light, rc(CampRole::Light));
            }
            if (rc(CampRole::Dressing) > 0) {
                remDressing = std::max(0, remDressing - rc(CampRole::Dressing));
                suppressKitRole(CampRole::Dressing, rc(CampRole::Dressing));
            }
        };

        auto vignetteSpotsFor = [&](const VignetteDef& def, Vec2 anchor, std::vector<double> dists,
                                    double ringMid) -> std::vector<Candidate> {
            std::vector<Candidate> spots;
            const PieceShape vShape{def.halfX, def.halfY, 0.0, 0.0, 120.0, 0.0, 120.0};
            if (def.wallSnap) {
                spots = wallBackedSpots(anchor, 700.0, vShape, plan_.facing);
            }
            for (const auto& c : ringAround(anchor, std::move(dists), 14, ringMid, 180.0, true)) spots.push_back(c);
            if (!def.wallSnap) {
                for (const auto& c : wallBackedSpots(anchor, 700.0, vShape, plan_.facing)) spots.push_back(c);
            }
            return spots;
        };

        // 1. Campfire Hub: fire at core (micro-vignette first when loaded) + cozy arc of seats.
        CampPiece firePiece;
        bool hasFire = false;
        if (remFires > 0 && useVigs) {
            const auto vigs = candidateVignettes("campfire", usedVignettes_);
            const auto fireSpots = ringAround(plan_.core, {0.0, 60.0, 120.0, 180.0, 260.0}, 8, 0.0, 360.0, true);
            for (const VignetteDef* v : vigs) {
                int placedCnt = 0;
                VignetteOutcome vo;
                if (placeVignette(*v, fireSpots, placedCnt, &vo)) {
                    usedVignettes_.insert(v->id);
                    firePiece = vo.rootPiece;
                    hasFire = vo.hasRoot;
                    deductVignette(vo, true, false, 0);
                    break;
                }
            }
        }
        for (int i = 0; i < remFires; ++i) {
            CampPiece p;
            std::vector<Candidate> fireSpots;
            if (thought_ && brief_.fire != FireSpot::Middle) {
                // against a wall near the middle (Bethesda's fires mostly are); away from the
                // enemy when dug in
                for (const auto& c : wallBackedSpots(plan_.core, 520.0, peekShape(CampRole::Fire), plan_.facing)) {
                    if (brief_.fire == FireSpot::Lee && o_.enemyHeading && turnBetween(bearing(plan_.core, c.pos), back) > 100.0)
                        continue;
                    fireSpots.push_back(c);
                }
            }
            for (const auto& c : ringAround(plan_.core, {0.0, 60.0, 120.0, 180.0, 260.0}, 8, 0.0, 360.0, true))
                fireSpots.push_back(c);
            if (place(CampRole::Fire, fireSpots, false, &p) && !hasFire) {
                firePiece = p;
                hasFire = true;
            }
        }
        hub_ = hasFire ? firePiece.at.pos : plan_.core;

        if (remSeats > 0 && hasKitRole(CampRole::Seat)) {
            for (int i = 0; i < remSeats; ++i) {
                if (useVigs && campBudgetFull(perimeterReserve)) break;
                auto spots = ringAround(hub_, {115.0, 130.0, 145.0, 105.0, 170.0, 210.0}, 12, back, 140.0, true);
                for (const auto& c : ringAround(hub_, {125.0, 150.0, 195.0}, 14, plan_.facing, 180.0, true)) spots.push_back(c);
                for (std::size_t k = 0; k < spots.size(); ++k) {
                    const double jitter = (hash01(o_.seed, 311, static_cast<std::uint64_t>(i) * 31 + k) * 2.0 - 1.0) * 12.0;
                    spots[k].heading = wrap(spots[k].heading + jitter);
                }
                place(CampRole::Seat, spots, false, nullptr, false, 4.0);
            }
        }

        // 2. Tent Quarter: wall-snapped first (rear/flank hemisphere when front exists), then rear arc, then full ring.
        int wantTents = beds >= 1 ? std::min(tents, (beds + 1) / 2) : 0;
        if (thought_ && !post_) wantTents = static_cast<int>(std::ceil(wantTents * brief_.tentShare - 1e-9));
        const PieceShape tentShape = peekShape(CampRole::Tent);
        for (int i = 0; i < wantTents; ++i) {
            std::vector<Candidate> spots;
            if (thought_ && brief_.beds == BedLayout::TentLine)
                for (const auto& c : tentLineSpots(tentShape)) spots.push_back(c);
            for (const auto& c : wallBackedSpots(plan_.core, 750.0, tentShape, plan_.facing)) {
                if (o_.enemyHeading && turnBetween(bearing(plan_.core, c.pos), back) > 110.0) continue;
                spots.push_back(c);
            }
            for (const auto& c : ringAround(plan_.core, {420.0, 520.0, 620.0, 720.0}, 14, back, 110.0, true)) spots.push_back(c);
            for (const auto& c : ringAround(plan_.core, {500.0, 650.0, 800.0, 950.0}, 20, back, 180.0, true)) spots.push_back(c);
            const int wanted = plan_.wanted, missing = plan_.missing;
            if (!place(CampRole::Tent, spots) && post_) {
                plan_.wanted = wanted;  // no room for it: the tent is not pitched
                plan_.missing = missing;
            }
        }

        // Tuck up to 2 bedrolls neatly inside each tent; remaining bedrolls in the rear arc.
        for (int i = 0; i < beds; ++i) {
            bool under = false;
            for (auto& t : tents_) {
                if (t.beds >= 2) continue;
                std::vector<Candidate> spots;
                for (double side : {-0.45, 0.45, 0.0})
                    spots.push_back({offset(t.pos, t.heading, t.shape.offX + side * t.shape.halfX, t.shape.offY), t.heading, 0.0});
                ignore_ = static_cast<int>(t.planned);  // under its own tent
                const int wanted = plan_.wanted, missing = plan_.missing;
                under = place(CampRole::Bed, spots);
                if (!under) {  // only a try: the bed is counted where it finally goes
                    plan_.wanted = wanted;
                    plan_.missing = missing;
                }
                ignore_ = -1;
                if (under) {
                    ++t.beds;
                    break;
                }
            }
            if (under) continue;
            std::vector<Candidate> spots;
            if (thought_ && brief_.underCover) spots = coveredSpots();
            if (thought_) {
                const PieceShape bedShape = peekShape(CampRole::Bed);
                switch (brief_.beds) {
                    case BedLayout::Ring:
                        for (const auto& c : ringBedSpots(hub_)) spots.push_back(c);
                        break;
                    case BedLayout::WallRow:
                    case BedLayout::Ward:
                    case BedLayout::Barracks:
                        for (const auto& c : rowSpots(bedShape, brief_.headToWall, brief_.bedSpacing,
                                                      brief_.posture == CampPosture::DugIn, beds))
                            spots.push_back(c);
                        break;
                    case BedLayout::TentLine:
                        break;
                }
                // no wall to lie by after all: round the fire, side on (as Bethesda's open camps)
                for (const auto& c : ringBedSpots(hub_)) spots.push_back(c);
            }
            for (const auto& c : ringAround(plan_.core, {200.0, 260.0, 320.0, 380.0}, 16, back, 150.0, true))
                spots.push_back(c);
            place(CampRole::Bed, spots);
        }

        // 3. Handcrafted micro-vignettes when loaded: Command Desk, Safe Rear Civilian, and Supply Pallets.
        if (useVigs) {
            // 3a. Command Desk vignette.
            while (remTables > 0 && !campBudgetFull(perimeterReserve)) {
                const auto vigs = candidateVignettes("command", usedVignettes_);
                if (vigs.empty()) break;
                bool placedAny = false;
                for (const VignetteDef* v : vigs) {
                    const auto spots = vignetteSpotsFor(*v, hub_, {210.0, 260.0, 320.0, 380.0}, wrap(plan_.facing + 90.0));
                    int placedCnt = 0;
                    VignetteOutcome vo;
                    if (placeVignette(*v, spots, placedCnt, &vo)) {
                        usedVignettes_.insert(v->id);
                        deductVignette(vo, false, true, 0);
                        placedAny = true;
                        break;
                    }
                }
                if (!placedAny) break;
            }

            // 3b. Safe Rear Civilian vignettes (1-2 distinct prefabs matching siteRole when available).
            if (o_.safeRear) {
                for (int cv = 0; cv < 2 && !campBudgetFull(perimeterReserve); ++cv) {
                    const auto vigs = candidateVignettes("civilian", usedVignettes_);
                    if (vigs.empty()) break;
                    bool placedAny = false;
                    for (const VignetteDef* v : vigs) {
                        const auto spots =
                            vignetteSpotsFor(*v, hub_, {220.0, 290.0, 360.0, 440.0}, wrap(plan_.facing + (cv == 0 ? 90.0 : 270.0)));
                        int placedCnt = 0;
                        VignetteOutcome vo;
                        if (placeVignette(*v, spots, placedCnt, &vo)) {
                            usedVignettes_.insert(v->id);
                            deductVignette(vo, false, false, 0);
                            placedAny = true;
                            break;
                        }
                    }
                    if (!placedAny) break;
                }
            }

            // 3c. Supply Pallet vignettes (1-2 distinct prefabs when remCrates >= 2).
            for (int sv = 0; sv < 2 && remCrates >= 2 && !campBudgetFull(perimeterReserve); ++sv) {
                const auto vigs = candidateVignettes("supply", usedVignettes_);
                if (vigs.empty()) break;
                bool placedAny = false;
                for (const VignetteDef* v : vigs) {
                    std::vector<Candidate> spots;
                    const PieceShape vShape{v->halfX, v->halfY, 0.0, 0.0, 120.0, 0.0, 120.0};
                    if (v->wallSnap) {
                        spots = wallBackedSpots(hub_, 700.0, vShape, plan_.facing);
                    }
                    for (const auto& t : tents_) {
                        for (double side : {1.0, -1.0}) {
                            spots.push_back({offset(t.pos, t.heading, t.shape.offX + side * (t.shape.halfX + v->halfX + 36.0),
                                                    t.shape.offY + t.shape.halfY * 0.25),
                                             t.heading, 0.0});
                        }
                    }
                    for (const auto& c : ringAround(hub_, {200.0, 265.0, 330.0, 400.0}, 14,
                                                    wrap(plan_.facing + (sv == 0 ? 270.0 : 90.0)), 180.0, true))
                        spots.push_back(c);
                    if (!v->wallSnap) {
                        for (const auto& c : wallBackedSpots(hub_, 700.0, vShape, plan_.facing)) spots.push_back(c);
                    }
                    int placedCnt = 0;
                    VignetteOutcome vo;
                    if (placeVignette(*v, spots, placedCnt, &vo)) {
                        usedVignettes_.insert(v->id);
                        deductVignette(vo, false, false, 2);
                        placedAny = true;
                        break;
                    }
                }
                if (!placedAny) break;
            }
        }

        // Entrance crate/footlocker tucked tight beside each tent entrance + Light or Dressing on top.
        if (remCrates > 0 && hasKitRole(CampRole::Crate)) {
            for (std::size_t ti = 0; ti < tents_.size() && remCrates > 0; ++ti) {
                if (useVigs && campBudgetFull(perimeterReserve)) break;
                const auto& t = tents_[ti];
                const double s0 = hash01(o_.seed, 401, ti) < 0.5 ? 1.0 : -1.0;
                const double jitter = (hash01(o_.seed, 409, ti) * 2.0 - 1.0) * 8.0;
                std::vector<Candidate> spots;
                for (double side : {s0, -s0})
                    for (double extraY : {38.0, 56.0, 26.0})
                        spots.push_back({offset(t.pos, t.heading, t.shape.offX + side * t.shape.halfX * 0.65,
                                                t.shape.offY + t.shape.halfY + extraY),
                                         wrap(t.heading + jitter), 0.0});
                CampPiece cr;
                PieceShape crShape;
                int crIdx = -1;
                const int wanted = plan_.wanted, missing = plan_.missing;
                if (place(CampRole::Crate, spots, false, &cr, false, 2.0, 0, 6.0, &crShape, &crIdx)) {
                    --remCrates;
                    crates_.push_back({crIdx, cr, crShape, 0});
                    clusters_.push_back({cr.at.pos, cr.at.heading, 1, false});
                    const double topYaw = (hash01(o_.seed, 419, ti) * 2.0 - 1.0) * 18.0;
                    if (remLights > 0 && hasKitRole(CampRole::Light) &&
                        placeOnTop(cr, crShape, crIdx, CampRole::Light, 0.0, 0.0, topYaw)) {
                        --remLights;
                        ++lightsPlaced;
                        ++crates_.back().itemsOnTop;
                        clusters_.back().dressed = true;
                    } else if (remDressing > 0 && hasKitRole(CampRole::Dressing) &&
                               placeOnTop(cr, crShape, crIdx, CampRole::Dressing, 0.0, 0.0, topYaw)) {
                        --remDressing;
                        ++crates_.back().itemsOnTop;
                        clusters_.back().dressed = true;
                    }
                } else {
                    plan_.wanted = wanted;
                    plan_.missing = missing;
                }
            }
        }

        // 4. Field Command Table fallback: wall-snapped first, else 190..340 from hub; stack 1..2 surface items on top.
        if (remTables > 0 && hasKitRole(CampRole::Table)) {
            const PieceShape tableShape = peekShape(CampRole::Table);
            for (int i = 0; i < remTables; ++i) {
                if (useVigs && campBudgetFull(perimeterReserve)) break;
                auto spots = wallBackedSpots(hub_, 650.0, tableShape, plan_.facing);
                for (const auto& c : ringAround(hub_, {210.0, 250.0, 290.0, 340.0, 190.0}, 14, wrap(plan_.facing + 90.0), 180.0, true))
                    spots.push_back(c);
                CampPiece tbl;
                PieceShape tblShape;
                int tblIdx = -1;
                if (place(CampRole::Table, spots, false, &tbl, false, 4.0, 0, 6.0, &tblShape, &tblIdx)) {
                    tables_.push_back({tblIdx, tbl, tblShape, 0});
                    if (remDressing > 0 && hasKitRole(CampRole::Dressing)) {
                        const double yawD = (hash01(o_.seed, 503, static_cast<std::uint64_t>(i)) * 2.0 - 1.0) * 16.0;
                        if (placeOnTop(tbl, tblShape, tblIdx, CampRole::Dressing, -18.0, 2.0, yawD)) {
                            --remDressing;
                            ++tables_.back().itemsOnTop;
                        }
                    }
                    if (remLights > 0 && hasKitRole(CampRole::Light)) {
                        const double yawL = (hash01(o_.seed, 509, static_cast<std::uint64_t>(i)) * 2.0 - 1.0) * 20.0;
                        if (placeOnTop(tbl, tblShape, tblIdx, CampRole::Light, 20.0, -2.0, yawL)) {
                            --remLights;
                            ++lightsPlaced;
                            ++tables_.back().itemsOnTop;
                        }
                    } else if (remDressing > 0 && hasKitRole(CampRole::Dressing)) {
                        const double yawD2 = (hash01(o_.seed, 521, static_cast<std::uint64_t>(i)) * 2.0 - 1.0) * 22.0;
                        if (placeOnTop(tbl, tblShape, tblIdx, CampRole::Dressing, 18.0, -4.0, yawD2)) {
                            --remDressing;
                            ++tables_.back().itemsOnTop;
                        }
                    }
                }
            }
        }

        // Campfire side crate (135..175 units from fire) with a Light on top if none placed yet.
        if (remCrates > 0 && lightsPlaced == 0 && remLights > 0 && hasKitRole(CampRole::Crate) && hasKitRole(CampRole::Light) &&
            !(useVigs && campBudgetFull(perimeterReserve))) {
            auto spots = ringAround(hub_, {145.0, 160.0, 175.0, 135.0}, 12, wrap(plan_.facing + 90.0), 150.0, true);
            CampPiece cr;
            PieceShape crShape;
            int crIdx = -1;
            const int wanted = plan_.wanted, missing = plan_.missing;
            if (place(CampRole::Crate, spots, false, &cr, false, 2.0, 0, 6.0, &crShape, &crIdx)) {
                --remCrates;
                crates_.push_back({crIdx, cr, crShape, 0});
                clusters_.push_back({cr.at.pos, cr.at.heading, 1, false});
                const double topYaw = (hash01(o_.seed, 431, 0) * 2.0 - 1.0) * 18.0;
                if (placeOnTop(cr, crShape, crIdx, CampRole::Light, 0.0, 0.0, topYaw)) {
                    --remLights;
                    ++lightsPlaced;
                    ++crates_.back().itemsOnTop;
                    clusters_.back().dressed = true;
                }
            } else {
                plan_.wanted = wanted;
                plan_.missing = missing;
            }
        }

        // 5. Supply Crate Clusters: pack remaining crates tightly (45..95 units apart, 12..26 deg yaw, margin 2.0).
        int crateSeq = 0;
        while (remCrates > 0 && hasKitRole(CampRole::Crate)) {
            if (useVigs && campBudgetFull(perimeterReserve)) break;
            placeCrateInCluster(crateSeq++, remLights, remDressing, lightsPlaced);
            --remCrates;
        }

        // 6. Remaining Lights (prefer open surfaces first, else around the fire).
        while (remLights > 0 && hasKitRole(CampRole::Light)) {
            if (useVigs && campBudgetFull(perimeterReserve)) break;
            bool stacked = false;
            for (auto& tbl : tables_) {
                if (tbl.itemsOnTop >= 2) continue;
                const double lx = tbl.itemsOnTop == 0 ? 18.0 : -18.0;
                const double yaw = (hash01(o_.seed, 541, static_cast<std::uint64_t>(lightsPlaced)) * 2.0 - 1.0) * 18.0;
                if (placeOnTop(tbl.piece, tbl.shape, tbl.planned, CampRole::Light, lx, 0.0, yaw)) {
                    ++tbl.itemsOnTop;
                    ++lightsPlaced;
                    stacked = true;
                    break;
                }
            }
            if (!stacked) {
                for (auto& cr : crates_) {
                    if (cr.itemsOnTop >= 1) continue;
                    const double yaw = (hash01(o_.seed, 547, static_cast<std::uint64_t>(lightsPlaced)) * 2.0 - 1.0) * 18.0;
                    if (placeOnTop(cr.piece, cr.shape, cr.planned, CampRole::Light, 0.0, 0.0, yaw)) {
                        ++cr.itemsOnTop;
                        ++lightsPlaced;
                        stacked = true;
                        break;
                    }
                }
            }
            if (!stacked) {
                place(CampRole::Light,
                      ringAround(hub_, {145.0, 195.0, 250.0}, 10, wrap(plan_.facing + 90.0 * (lightsPlaced % 2 == 0 ? 1 : -1)),
                                 120.0, false));
                ++lightsPlaced;
            }
            --remLights;
        }

        // 7. Remaining Dressing props.
        while (remDressing > 0 && hasKitRole(CampRole::Dressing)) {
            if (useVigs && campBudgetFull(perimeterReserve)) break;
            placeRemainingDressing();
            --remDressing;
        }

        for (int i = 0; i < decor; ++i) {
            if (useVigs && campBudgetFull(perimeterReserve)) break;
            place(CampRole::Decor, ringAround(plan_.core, {450.0, 550.0, 650.0}, 12, back, 180.0, false));
        }
        for (int i = 0; i < workers; ++i) {
            if (useVigs && campBudgetFull(perimeterReserve)) break;
            const double side = (i % 2 == 0) ? 90.0 : 270.0;
            place(CampRole::Work, ringAround(plan_.core, {320.0, 400.0, 480.0, 560.0}, 8, wrap(plan_.facing + side), 60.0, true));
        }
    }

    // Where it is seen: the higher ground near c, on the front side.
    void placeFlag(Vec2 c, double facing) {
        auto spots = ringAround(c, {180.0, 260.0, 340.0, 440.0}, 12, facing, 180.0, false);
        for (auto& s : spots) {
            const auto h = g_.at(s.pos, zRefAt(s.pos, plan_.coreZ + 100.0));
            s.score = (h ? *h - plan_.coreZ : -1000.0) * 0.02 - turnBetween(bearing(c, s.pos), facing) / 180.0;
            s.heading = facing;
        }
        byScore(spots);
        place(CampRole::Flag, spots);
    }

    // Compact standing guard post fallback (NPCStandingInvGuardPost, 0x0005DD9B) for tight
    // urban sidewalks/courtyards where the full WorkshopGuardPostFurniture (306x147) cannot fit.
    bool placeCompactWatch(const std::vector<Candidate>& spots, bool roadOk, CampPiece& placed) {
        constexpr std::uint32_t kCompactWatchForm = 0x0005DD9Bu;
        const PieceShape compact{24.0, 24.0, 0.0, 0.0, 72.0, 0.0, 72.0};
        for (const auto& c : spots) {
            const double zRef = zRefAt(c.pos, plan_.coreZ + 100.0);
            const GroundFit fit = fitToGround(g_, c.pos, c.heading, zRef, compact, 5.0, kMaxBump, levelTolerance(compact));
            if (!fit.ok) continue;
            const Footprint f = footAt(c.pos, c.heading, fit.z, compact);
            if (!clear(f, roadOk, false, 6.0)) continue;
            placed = CampPiece{CampRole::Watch, kCompactWatchForm, {true, c.pos, c.heading, fit.z, fit.pitch, fit.roll}, -1};
            plan_.pieces.push_back(placed);
            planned_.push_back(f);
            plannedGroup_.push_back(0);
            return true;
        }
        return false;
    }

    // A camp's watch post: high ground out toward the enemy (or spread round the camp with
    // no front), a clear view ahead, apart from the other posts; curved horseshoe sandbags in front.
    void placeWatchOut(int index) {
        const bool tryNestVig = !o_.safeRear && hasVignettes();
        const auto nestVigs = tryNestVig ? candidateVignettes("watch_nest", usedVignettes_) : std::vector<const VignetteDef*>{};
        if (!hasKitRole(CampRole::Watch) && nestVigs.empty()) return;
        std::vector<Candidate> spots;
        const int totalWatches = std::max(1, o_.watches);
        const double mid = o_.enemyHeading ? plan_.facing : wrap(plan_.facing + index * 360.0 / totalWatches);
        const double span = o_.enemyHeading ? 75.0 : 180.0 / totalWatches;
        for (double d : {320.0, 440.0, 550.0, 750.0, 950.0, 1150.0, 1350.0}) {
            for (int k = -4; k <= 4; ++k) {
                const double a = wrap(mid + k * span / 4.0);
                const Vec2 p = along(plan_.core, a, d);
                const auto h = g_.at(p, zRefAt(p, plan_.coreZ + 100.0));
                if (!h) continue;
                bool apart = true;
                for (const auto& w : plan_.watches) apart = apart && distance(w.pos, p) >= 450.0;
                if (!apart) continue;
                const Vec2 ahead = along(p, a, 600.0);
                bool view = true;
                for (const auto& o : obstacles_)
                    if (tall(o, *h) && crosses(p, ahead, o)) {
                        view = false;
                        break;
                    }
                const double score = (*h - plan_.coreZ) * 0.01 + (view ? 1.0 : 0.0) - d / 1400.0 * 0.5 -
                                     std::abs(k) * 0.05 + 0.1 * hash01(o_.seed, static_cast<std::uint64_t>(index), static_cast<std::uint64_t>(d + k));
                spots.push_back({p, a, score});
            }
        }
        byScore(spots);
        if (!nestVigs.empty()) {
            for (const VignetteDef* v : nestVigs) {
                int placedCnt = 0;
                VignetteOutcome vo;
                if (placeVignette(*v, spots, placedCnt, &vo)) {
                    usedVignettes_.insert(v->id);
                    if (vo.watches.empty() && vo.hasRoot) {
                        plan_.watches.push_back({vo.rootPiece.at.pos, vo.rootPiece.at.z, vo.rootPiece.at.heading});
                    }
                    barriersUsed_ += vo.roleCounts[static_cast<std::size_t>(CampRole::Barrier)];
                    if (watchDressing_ > 0 && vo.roleCounts[static_cast<std::size_t>(CampRole::Dressing)] > 0) {
                        watchDressing_ = std::max(0, watchDressing_ - vo.roleCounts[static_cast<std::size_t>(CampRole::Dressing)]);
                    }
                    return;
                }
            }
        }
        if (!hasKitRole(CampRole::Watch)) return;
        CampPiece post;
        bool ok = place(CampRole::Watch, spots, false, &post);
        if (!ok) {
            if (placeCompactWatch(spots, false, post) || placeCompactWatch(spots, true, post)) {
                if (plan_.missing > 0) --plan_.missing;
                ok = true;
            }
        }
        if (!ok) return;
        plan_.watches.push_back({post.at.pos, post.at.z, post.at.heading});
        const int remBarriers = std::max(0, effectiveBarriers() - barriersUsed_);
        const int remWatches = std::max(1, o_.watches - index);
        const int want = remBarriers >= remWatches * 2 ? std::min(3, remBarriers / remWatches) : std::min(3, remBarriers);
        placeBunkerArc(post, want, watchDressing_ > 0);
    }

    // The sandbags left over: a short line between the fire and the enemy, unless a wall or
    // a building already stands there.
    void frontLine() {
        const Vec2 ahead = along(plan_.core, plan_.facing, 600.0);
        if (!post_)  // a post's walls are its own: they go up all the same
            for (const auto& o : obstacles_)
                if (tall(o, plan_.coreZ) && crosses(plan_.core, ahead, o)) return;
        const Vec2 r = headingRight(plan_.facing);
        int k = 0;
        while ((post_ ? count(CampRole::Barrier) > 0 : barriersUsed_ < effectiveBarriers()) && k < 12) {
            if (campBudgetFull()) break;
            const double side = ((k % 2 == 0) ? 1.0 : -1.0) * ((k + 1) / 2) * 150.0;
            ++k;
            ++barriersUsed_;
            std::vector<Candidate> spots;
            for (double d : {300.0, 360.0, 420.0, 240.0}) {
                const Vec2 c = along(plan_.core, plan_.facing, d);
                spots.push_back({{c.x + r.x * side, c.y + r.y * side}, plan_.facing, 0.0});
            }
            place(CampRole::Barrier, spots);
        }
    }

    // Tight 2-3 piece supply crate clusters adjacent to tables, tents, or existing crate clusters.
    void placeCrateInCluster(int seq, int& remLights, int& remDressing, int& lightsPlaced) {
        const double sign = hash01(o_.seed, 601, static_cast<std::uint64_t>(seq)) < 0.5 ? 1.0 : -1.0;
        const double yawVar = sign * (12.0 + hash01(o_.seed, 607, static_cast<std::uint64_t>(seq)) * 14.0);
        std::vector<Candidate> spots;
        int targetCluster = -1;

        // 1. Add tightly (45..95 units) to an existing crate cluster with fewer than 3 crates.
        for (std::size_t ci = 0; ci < clusters_.size(); ++ci) {
            if (clusters_[ci].count >= 3) continue;
            targetCluster = static_cast<int>(ci);
            const auto& cl = clusters_[ci];
            for (double dist : {55.0, 70.0, 85.0, 48.0, 95.0}) {
                for (int k = 0; k < 8; ++k) {
                    const double ang = wrap(cl.heading + (k * 45.0) + sign * 20.0);
                    spots.push_back({along(cl.anchor, ang, dist), wrap(cl.heading + yawVar), 0.0});
                }
            }
            break;
        }

        // 2. Start a tight cluster beside a placed command table.
        if (spots.empty() && !tables_.empty()) {
            const auto& tbl = tables_[static_cast<std::size_t>(seq) % tables_.size()];
            for (double side : {sign, -sign})
                for (double gap : {42.0, 62.0, 82.0})
                    for (double ahead : {0.0, -24.0, 24.0})
                        spots.push_back({offset(tbl.piece.at.pos, tbl.piece.at.heading,
                                                tbl.shape.offX + side * (tbl.shape.halfX + gap), tbl.shape.offY + ahead),
                                         wrap(tbl.piece.at.heading + yawVar), 0.0});
        }

        // 3. Or beside a placed tent's flank/entrance.
        if (spots.empty() && !tents_.empty()) {
            const auto& t = tents_[static_cast<std::size_t>(seq) % tents_.size()];
            for (double side : {sign, -sign})
                for (double gap : {44.0, 68.0, 92.0})
                    spots.push_back({offset(t.pos, t.heading, t.shape.offX + side * (t.shape.halfX + gap),
                                            t.shape.offY + t.shape.halfY * 0.35),
                                     wrap(t.heading + yawVar), 0.0});
        }

        // 4. Fallback near the hub (still tight, not 260+ isolated).
        for (const auto& c : ringAround(hub_, {175.0, 215.0, 260.0, 320.0}, 12, wrap(plan_.facing + 180.0), 180.0, true))
            spots.push_back({c.pos, wrap(c.heading + yawVar), 0.0});

        CampPiece cr;
        PieceShape crShape;
        int crIdx = -1;
        if (!place(CampRole::Crate, spots, false, &cr, false, 2.0, 0, 6.0, &crShape, &crIdx)) return;
        crates_.push_back({crIdx, cr, crShape, 0});
        if (targetCluster >= 0 && distance(cr.at.pos, clusters_[static_cast<std::size_t>(targetCluster)].anchor) <= 130.0) {
            ++clusters_[static_cast<std::size_t>(targetCluster)].count;
        } else {
            clusters_.push_back({cr.at.pos, cr.at.heading, 1, false});
            targetCluster = static_cast<int>(clusters_.size() - 1);
        }
        auto& cl = clusters_[static_cast<std::size_t>(targetCluster)];
        if (!cl.dressed) {
            const double topYaw = (hash01(o_.seed, 619, static_cast<std::uint64_t>(seq)) * 2.0 - 1.0) * 18.0;
            if (remDressing > 0 && hasKitRole(CampRole::Dressing) &&
                placeOnTop(cr, crShape, crIdx, CampRole::Dressing, 0.0, 0.0, topYaw)) {
                --remDressing;
                ++crates_.back().itemsOnTop;
                cl.dressed = true;
            } else if (remLights > 0 && hasKitRole(CampRole::Light) &&
                       placeOnTop(cr, crShape, crIdx, CampRole::Light, 0.0, 0.0, topYaw)) {
                --remLights;
                ++lightsPlaced;
                ++crates_.back().itemsOnTop;
                cl.dressed = true;
            }
        }
    }

    const GroundMap& g_;
    const std::vector<RoadSegment>& roads_;
    const std::vector<CampItem>& kit_;
    const CampOrder& o_;
    bool post_ = false;
    std::vector<bool> used_;
    std::vector<bool> suppressed_;
    std::unordered_map<CampRole, RoleDeck> decks_;
    std::array<std::string, 16> wantTag_{};  // per role: the flavour the brief asks for
    std::array<std::string, 16> deckTag_{};  // per role: the flavour its deck was dealt for
    CampBrief brief_;
    bool thought_ = false;
    std::unordered_set<std::string> usedVignettes_;
    std::vector<Footprint> obstacles_;
    std::vector<Footprint> yards_;
    std::vector<Footprint> planned_;
    std::vector<int> plannedGroup_;
    int nextGroup_ = 0;
    int barriersUsed_ = 0;
    int watchDressing_ = 0;
    Vec2 hub_;
    struct TentSpot {
        std::size_t planned = 0;  // its footprint in planned_
        Vec2 pos;
        double heading = 0.0;
        PieceShape shape;
        int beds = 0;
    };
    struct SurfaceSpot {
        int planned = -1;
        CampPiece piece;
        PieceShape shape;
        int itemsOnTop = 0;
    };
    struct CrateCluster {
        Vec2 anchor;
        double heading = 0.0;
        int count = 0;
        bool dressed = false;
    };
    std::vector<TentSpot> tents_;
    std::vector<SurfaceSpot> tables_;
    std::vector<SurfaceSpot> crates_;
    std::vector<CrateCluster> clusters_;
    int ignore_ = -1;       // a planned footprint a piece may overlap (a bed under its tent)
    bool onRoads_ = false;  // the camp stands in the street
    double gateZ_ = -1e9;   // a post's road height at its gate
    CampPlan plan_;
};

}  // namespace

const char* campRoleName(CampRole r) {
    switch (r) {
        case CampRole::Flag: return "flag";
        case CampRole::Fire: return "fire";
        case CampRole::Tent: return "tent";
        case CampRole::Bed: return "bed";
        case CampRole::Crate: return "crate";
        case CampRole::Watch: return "watch";
        case CampRole::Barrier: return "barrier";
        case CampRole::Work: return "work";
        case CampRole::Block: return "block";
        case CampRole::Light: return "light";
        case CampRole::Seat: return "seat";
        case CampRole::Decor: return "decor";
        case CampRole::WallFlag: return "wallflag";
        case CampRole::Table: return "table";
        case CampRole::Dressing: return "dressing";
    }
    return "decor";
}

std::optional<CampRole> parseCampRole(std::string_view s) {
    for (auto r : {CampRole::Flag, CampRole::Fire, CampRole::Tent, CampRole::Bed, CampRole::Crate, CampRole::Watch,
                   CampRole::Barrier, CampRole::Work, CampRole::Block, CampRole::Light, CampRole::Seat, CampRole::Decor,
                   CampRole::WallFlag, CampRole::Table, CampRole::Dressing})
        if (s == campRoleName(r)) return r;
    return std::nullopt;
}

double roleTilt(CampRole r) {
    switch (r) {
        case CampRole::Flag:
        case CampRole::Fire:
        case CampRole::WallFlag:
        case CampRole::Tent: return 0.0;
        case CampRole::Table:
        case CampRole::Light:
        case CampRole::Dressing: return 3.0;
        case CampRole::Watch: return 5.0;
        case CampRole::Bed: return 8.0;
        case CampRole::Block: return 10.0;
        case CampRole::Barrier: return 12.0;
        case CampRole::Decor: return 10.0;
        default: return 5.0;
    }
}

CampRole postRoleOf(const Balance& b, std::uint32_t form, const PieceShape& shape) {
    for (const auto& [id, role] : b.postRoles)
        if (id == form)
            if (const auto r = parseCampRole(role)) return *r;
    if (shape.halfX <= 1.0 && shape.halfY <= 1.0) return CampRole::Seat;  // a furniture marker
    return CampRole::Decor;
}

std::vector<SetPiece> postLayoutForMen(const Balance& b, const std::vector<SetPiece>& layout, int men,
                                       std::uint32_t bedForm, std::uint32_t tentForm) {
    std::vector<SetPiece> out;
    for (const auto& p : layout) {
        const CampRole r = postRoleOf(b, p.form, PieceShape{});
        if (r == CampRole::Bed) {
            bedForm = p.form;
            continue;
        }
        if (r == CampRole::Tent) {
            tentForm = p.form;
            continue;
        }
        out.push_back(p);
    }
    const int beds = std::clamp(men, 0, 8);
    const int tents = beds >= 2 ? std::min(3, beds / 2) : 0;
    SetPiece piece;
    for (int i = 0; i < beds && bedForm; ++i) {
        piece.form = bedForm;
        out.push_back(piece);
    }
    for (int i = 0; i < tents && tentForm; ++i) {
        piece.form = tentForm;
        out.push_back(piece);
    }
    return out;
}

CampPlan planCamp(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const std::vector<CampItem>& kit, const CampOrder& order, const std::vector<Footprint>& yards) {
    return Planner(ground, obstacles, roads, kit, order, yards, false).runCamp();
}

PostPlan planPost(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const PostOrder& order, const std::vector<Footprint>& yards) {
    CampOrder camp;
    camp.center = order.road.pos;
    camp.z = order.z;
    camp.reach = 900.0;
    camp.enemyHeading = order.enemyHeading;
    camp.seed = order.seed;
    camp.biome = order.biome;
    camp.faction = order.faction;
    camp.stage = order.stage;
    camp.safeRear = order.safeRear;
    camp.entrance = order.entrance;
    camp.vignettes = order.vignettes;
    camp.heroLayout = order.heroLayout;
    camp.walls = order.walls;
    camp.streets = order.streets;
    return Planner(ground, obstacles, roads, order.pieces, camp, yards, true).runPost(order);
}

}  // namespace dplc
