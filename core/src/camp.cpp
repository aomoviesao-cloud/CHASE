#include "dplc/camp.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace dplc {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxBump = 8.0;    // a piece across a kerb or a step's edge is seen at once
constexpr double kYardGap = 150.0;  // kept from what other people use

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
        : g_(g), roads_(roads), kit_(kit), o_(o), post_(post), used_(kit.size(), false) {
        // only what stands near the camp's ground
        const double reach = o.reach * 1.8 + 1600.0;
        for (const auto& f : obstacles)
            if (distance(f.center, o.center) <= reach + reachOf(f)) obstacles_.push_back(f);
        for (const auto& f : yards)
            if (distance(f.center, o.center) <= reach + reachOf(f)) yards_.push_back(f);
    }

    CampPlan runCamp() {
        if (!pickCore()) return plan_;
        watchDressing_ = (o_.watches > 0 && o_.dressing >= 2 && hasKitRole(CampRole::Dressing)) ? 1 : 0;
        layCamp(o_.fire ? 1 : 0, o_.tents, o_.beds, o_.crates, o_.workers, o_.seats, o_.lights, 0, o_.tables,
                std::max(0, o_.dressing - watchDressing_));
        if (o_.flag) placeFlag(plan_.core, plan_.facing);
        if (hasKitRole(CampRole::WallFlag)) placeWallFlags(plan_.core, plan_.core, 2);
        for (int i = 0; i < o_.watches; ++i) placeWatchOut(i);
        // Any reserved watch dressing not used behind sandbags is placed back in camp.
        while (watchDressing_ > 0 && hasKitRole(CampRole::Dressing)) {
            if (!placeRemainingDressing()) break;
            --watchDressing_;
        }
        frontLine();
        plan_.ok = true;
        return plan_;
    }

    PostPlan runPost(const PostOrder& po) {
        PostPlan out;
        out.pieces.resize(kit_.size());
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
        // 3. the block across the road
        layBlock(gate, dir, half, wL, wR, po.gate);
        // 4. the watch posts at the road's edge, curved sandbag bunkers round them
        const int watches = count(CampRole::Watch);
        const int walls = count(CampRole::Barrier);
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
        layCamp(count(CampRole::Fire), count(CampRole::Tent), count(CampRole::Bed), count(CampRole::Crate),
                count(CampRole::Work), count(CampRole::Seat), count(CampRole::Light), count(CampRole::Decor),
                count(CampRole::Table), count(CampRole::Dressing));
        for (int i = count(CampRole::Flag); i > 0; --i) placeFlag(plan_.core, dir);  // a second pole
        placeWallFlags(gate, plan_.core, count(CampRole::WallFlag));
        wings(gate, dir, wL, wR);
        frontLine();
        // still walls left: round the men's camp, facing out
        for (int k = 0; k < 16 && count(CampRole::Barrier) > 0; ++k)
            place(CampRole::Barrier, ringAround(plan_.core, {520.0, 600.0, 680.0, 760.0}, 16, dir, 180.0, false));
        // what is left of the block: a line further out toward the enemy, a gap in the middle
        if (count(CampRole::Block) > 0) layBlock(along(gate, dir, 420.0), dir, half, wL, wR, po.gate);
        wings(gate, dir, wL, wR, CampRole::Block);
        // 7. men: the watch posts, both sides of the gate, the fire; the Brahmin by the camp
        for (const auto& w : out.watches) out.guards.push_back(w.pos);
        out.guards.push_back(offset(gate, dir, wR + 90.0, -60.0));
        out.guards.push_back(offset(gate, dir, -(wL + 90.0), -60.0));
        out.guards.push_back(along(plan_.core, wrap(dir + 90.0), 220.0));
        out.guards.push_back(along(plan_.core, wrap(dir + 180.0), 420.0));
        for (const auto& p : plan_.pieces)
            if (p.index >= 0) out.pieces[static_cast<std::size_t>(p.index)] = p.at;
        out.missing = static_cast<int>(std::count_if(out.pieces.begin(), out.pieces.end(), [](const PlannedPiece& p) { return !p.placed; }));
        out.ok = true;
        return out;
    }

private:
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
        for (std::size_t i = 0; i < kit_.size(); ++i)
            if ((!post_ || !used_[i]) && kit_[i].role == role && kit_[i].form != 0) return kit_[i].shape;
        return {};
    }

    // A camp: the next item of the role (any of the kit's, the same each time); a post: its
    // next unused piece of that role, used up whether it finds ground or not.
    const CampItem* item(CampRole role, std::uint64_t n, int* index) {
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
        std::vector<const CampItem*> all;
        for (const auto& k : kit_)
            if (k.role == role && k.form != 0) all.push_back(&k);
        if (all.empty()) return nullptr;
        return all[static_cast<std::size_t>(hash01(o_.seed, static_cast<std::uint64_t>(role) + 77, n) * all.size()) % all.size()];
    }

    bool clear(const Footprint& f, bool roadOk, bool yardOk, double pieceMargin = 6.0, int siblingGroup = 0,
               double siblingMargin = 6.0) const {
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
        const double baseMinZ = std::max(0.0, it->shape.minZ);
        const double z = parent.at.z + parentShape.maxZ - baseMinZ;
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
            CampPiece piece{role, it->form, {true, c.pos, c.heading, zFinal, fit.pitch, fit.roll}, index};
            plan_.pieces.push_back(piece);
            planned_.push_back(f);
            plannedGroup_.push_back(siblingGroup);
            const int pid = static_cast<int>(planned_.size() - 1);
            if (role == CampRole::Tent) tents_.push_back({planned_.size() - 1, c.pos, c.heading, it->shape, 0});
            if (placed) *placed = piece;
            if (placedShape) *placedShape = it->shape;
            if (placedIdx) *placedIdx = pid;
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
    void lineAcross(Vec2 at, double dir, double u0, double u1, double ahead) {
        const int lineGroup = ++nextGroup_;
        double u = u0;
        int slot = 0;
        while (u < u1 - 20.0) {
            int next = -1;
            for (std::size_t i = 0; i < kit_.size(); ++i)
                if (!used_[i] && kit_[i].role == CampRole::Block) {
                    next = static_cast<int>(i);
                    break;
                }
            if (next < 0) return;
            const double w = std::max(40.0, 2.0 * kit_[static_cast<std::size_t>(next)].shape.halfX);
            if (u + w > u1 + 40.0) return;  // the gap stays open
            const double mid = u + w / 2.0;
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
            place(CampRole::Block, spots, true, nullptr, true, 6.0, lineGroup, -8.0);
            u += std::max(32.0, w - 4.0);
            ++slot;
        }
    }

    // Two staggered lines with the gap at opposite ends (a chicane): the lane is gap wide on
    // the asphalt (half: the road's half width; wL, wR: out to the walls on each side); a
    // single line with the gap in the middle when there are few pieces.
    void layBlock(Vec2 at, double dir, double half, double wL, double wR, double gap) {
        const int n = count(CampRole::Block);
        if (n == 0) return;
        if (n < 4) {
            lineAcross(at, dir, -wL, -gap / 2.0, 0.0);
            lineAcross(at, dir, gap / 2.0, wR, 0.0);
            return;
        }
        lineAcross(at, dir, -wL, half - gap, 140.0);   // toward the enemy, open at the right
        lineAcross(at, dir, -half + gap, wR, -140.0);  // behind it, open at the left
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
                    const double out = s.depth + it->shape.halfY + 3.0;
                    const Vec2 p{h.center.x + s.n.x * out, h.center.y + s.n.y * out};
                    // Wall banners (FlagWallMinutemen01, FlagWallBOS, FlagWallInstitute) face -Y locally.
                    spots.push_back({std::min(distance(p, nearA), distance(p, nearB)), p, wrap(bearing({0, 0}, s.n) + 180.0), &h});
                }
            };
            for (const auto& o : obstacles_) faces(o);
            for (const auto& p : planned_) faces(p);
            std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.dist < b.dist; });
            bool done = false;
            for (const auto& s : spots) {
                const auto ground = g_.at(s.pos, zRefAt(s.pos, plan_.coreZ + 100.0));
                if (!ground) continue;
                const double z = *ground + 60.0;  // hung, its foot off the ground (no ground sink)
                const Footprint f = footAt(s.pos, s.heading, z, it->shape);
                bool ok = true;
                for (const auto& o : obstacles_)
                    if (&o != s.host && distance(o.center, f.center) <= reachOf(o) + reachOf(f) + 8.0 && overlaps(f, o, 4.0)) {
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
            if (post_ ? count(CampRole::Barrier) <= 0 : barriersUsed_ >= o_.barriers) break;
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
                if (!clearOfBig(f)) {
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
                const double score = -1.4 * d / reach - 0.04 * std::max(std::abs(fit.pitch), std::abs(fit.roll)) +
                                     0.8 * front + 0.3 * shelter + 0.15 * hash01(o_.seed, static_cast<std::uint64_t>(i + 1000),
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
            plan_.facing = wrap(hash01(o_.seed, 1, 2) * 360.0);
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
        int remCrates = crates;
        int remLights = lights;
        int remDressing = dressing;
        int lightsPlaced = 0;

        // 1. Campfire Hub: fire at core + cozy arc of seats (105..150 units away, +-12 deg jitter).
        CampPiece firePiece;
        bool hasFire = false;
        for (int i = 0; i < fires; ++i) {
            CampPiece p;
            if (place(CampRole::Fire, ringAround(plan_.core, {0.0, 60.0, 120.0, 180.0, 260.0}, 8, 0.0, 360.0, true), false, &p) &&
                !hasFire) {
                firePiece = p;
                hasFire = true;
            }
        }
        hub_ = hasFire ? firePiece.at.pos : plan_.core;

        if (seats > 0 && hasKitRole(CampRole::Seat)) {
            for (int i = 0; i < seats; ++i) {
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
        const int wantTents = beds >= 1 ? std::min(tents, (beds + 1) / 2) : 0;
        const PieceShape tentShape = peekShape(CampRole::Tent);
        for (int i = 0; i < wantTents; ++i) {
            std::vector<Candidate> spots;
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
            if (!under) place(CampRole::Bed, ringAround(plan_.core, {200.0, 260.0, 320.0, 380.0}, 16, back, 150.0, true));
        }

        // Entrance crate/footlocker tucked tight beside each tent entrance + Light or Dressing on top.
        if (remCrates > 0 && hasKitRole(CampRole::Crate)) {
            for (std::size_t ti = 0; ti < tents_.size() && remCrates > 0; ++ti) {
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

        // 3. Field Command Table: wall-snapped first, else 190..340 from hub; stack 1..2 surface items on top.
        if (tables > 0 && hasKitRole(CampRole::Table)) {
            const PieceShape tableShape = peekShape(CampRole::Table);
            for (int i = 0; i < tables; ++i) {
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
        if (remCrates > 0 && lightsPlaced == 0 && remLights > 0 && hasKitRole(CampRole::Crate) && hasKitRole(CampRole::Light)) {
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

        // 4. Supply Crate Clusters: pack remaining crates tightly (45..95 units apart, 12..26 deg yaw, margin 2.0).
        int crateSeq = 0;
        while (remCrates > 0 && hasKitRole(CampRole::Crate)) {
            placeCrateInCluster(crateSeq++, remLights, remDressing, lightsPlaced);
            --remCrates;
        }

        // 5. Remaining Lights (prefer open surfaces first, else around the fire).
        while (remLights > 0 && hasKitRole(CampRole::Light)) {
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

        // 6. Remaining Dressing props.
        while (remDressing > 0 && hasKitRole(CampRole::Dressing)) {
            placeRemainingDressing();
            --remDressing;
        }

        for (int i = 0; i < decor; ++i)
            place(CampRole::Decor, ringAround(plan_.core, {450.0, 550.0, 650.0}, 12, back, 180.0, false));
        for (int i = 0; i < workers; ++i) {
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
        if (!hasKitRole(CampRole::Watch)) return;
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
        const int remBarriers = std::max(0, o_.barriers - barriersUsed_);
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
        while ((post_ ? count(CampRole::Barrier) > 0 : barriersUsed_ < o_.barriers) && k < 12) {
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
    return Planner(ground, obstacles, roads, order.pieces, camp, yards, true).runPost(order);
}

}  // namespace dplc
