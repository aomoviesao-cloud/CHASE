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
        layCamp(o_.fire ? 1 : 0, o_.tents, o_.beds, o_.crates, o_.workers, 0, 0, 0);
        if (o_.flag) placeFlag(plan_.core, plan_.facing);
        for (int i = 0; i < o_.watches; ++i) placeWatchOut(i);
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
        // 4. the watch posts at the road's edge, walls round them
        const int watches = count(CampRole::Watch);
        const int walls = count(CampRole::Barrier);
        const int wallsEach = watches > 0 ? std::min(4, (walls + watches - 1) / watches) : 0;
        int side = 0;
        for (int i = 0; i < watches; ++i) {
            CampPiece post;
            if (!placeWatchByRoad(gate, dir, half, side, post)) continue;
            out.watches.push_back({post.at.pos, post.at.z, post.at.heading});
            const Vec2 rr = headingRight(dir);
            side = (post.at.pos.x - gate.x) * rr.x + (post.at.pos.y - gate.y) * rr.y >= 0.0 ? 1 : -1;
            wallsRound(post, wallsEach);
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
                count(CampRole::Work), count(CampRole::Seat), count(CampRole::Light), count(CampRole::Decor));
        for (int i = count(CampRole::Flag); i > 0; --i) placeFlag(plan_.core, dir);  // a second pole
        placeWallFlags(gate, plan_.core);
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

    bool clear(const Footprint& f, bool roadOk, bool yardOk) const {
        const double margin = roadOk ? 4.0 : 12.0;  // a block may stand close by a kerb or a hydrant
        for (const auto& o : obstacles_) {
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 16.0) continue;
            if (overlaps(f, o, margin)) return false;
        }
        for (std::size_t i = 0; i < planned_.size(); ++i)
            if (static_cast<int>(i) != ignore_ && overlaps(f, planned_[i], 6.0)) return false;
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
               bool yardOk = false) {
        ++plan_.wanted;
        int index = -1;
        const CampItem* it = item(role, static_cast<std::uint64_t>(plan_.wanted), &index);
        if (!it) {
            --plan_.wanted;
            return false;
        }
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
            const Footprint f = footAt(c.pos, c.heading, fit.z, it->shape);
            if (!clear(f, roadOk, yardOk)) continue;
            CampPiece piece{role, it->form, {true, c.pos, c.heading, fit.z + it->raise, fit.pitch, fit.roll}, index};
            plan_.pieces.push_back(piece);
            planned_.push_back(f);
            if (role == CampRole::Tent) tents_.push_back({planned_.size() - 1, c.pos, c.heading, it->shape, 0});
            if (placed) *placed = piece;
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

    // Pieces side by side from u0 to u1 across the road (u: to the right of dir), at ahead.
    void lineAcross(Vec2 at, double dir, double u0, double u1, double ahead) {
        double u = u0;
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
            // round a hydrant or a barrel on the asphalt: along the road first, then a little across
            std::vector<Candidate> spots;
            for (double across : {0.0, 24.0, -24.0})
                for (double nudge : {0.0, 40.0, -40.0, 80.0, -80.0, 120.0, -120.0, 180.0, -180.0})
                    spots.push_back({offset(at, dir, mid + across, ahead + nudge), dir, 0.0});
            place(CampRole::Block, spots, true, nullptr, true);
            u += w + 6.0;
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
    void placeWallFlags(Vec2 nearA, Vec2 nearB) {
        while (count(CampRole::WallFlag) > 0) {
            int index = -1;
            const CampItem* it = item(CampRole::WallFlag, 0, &index);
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
                    spots.push_back({std::min(distance(p, nearA), distance(p, nearB)), p, bearing({0, 0}, s.n), &h});
                }
            };
            for (const auto& o : obstacles_) faces(o);
            for (const auto& p : planned_) faces(p);
            std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.dist < b.dist; });
            bool done = false;
            for (const auto& s : spots) {
                const auto ground = g_.at(s.pos, zRefAt(s.pos, plan_.coreZ + 100.0));
                if (!ground) continue;
                const double z = *ground + 60.0;  // hung, its foot off the ground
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
                done = true;
                break;
            }
            if (!done) return;  // no wall for it, nor for the rest: left out (used up)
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

    // Walls round a watch post: in front first, then its sides, turned to face out.
    void wallsRound(const CampPiece& post, int n) {
        const auto it = std::find_if(kit_.begin(), kit_.end(), [&](const CampItem& k) { return k.form == post.form; });
        const double hx = it != kit_.end() ? it->shape.halfX : 120.0, hy = it != kit_.end() ? it->shape.halfY : 80.0;
        const double h = post.at.heading;
        const Candidate slots[] = {{offset(post.at.pos, h, -60.0, hy + 70.0), h, 0.0},
                                   {offset(post.at.pos, h, 60.0, hy + 70.0), h, 0.0},
                                   {offset(post.at.pos, h, hx + 60.0, 0.0), wrap(h + 90.0), 0.0},
                                   {offset(post.at.pos, h, -(hx + 60.0), 0.0), wrap(h - 90.0), 0.0}};
        // each wall tries the slots in turn (a slot already taken or blocked is passed over)
        std::vector<Candidate> spots;
        for (const auto& s : slots)
            for (double nudge : {0.0, 40.0, -40.0}) spots.push_back({along(s.pos, s.heading, nudge), s.heading, 0.0});
        for (int i = 0; i < n && count(CampRole::Barrier) > 0; ++i) place(CampRole::Barrier, spots);
    }

    // The camp's middle: flat clear ground off the roads, near the sector's point, with
    // something solid toward the enemy and shelter round it. Nothing within reach (a
    // sector's point among big buildings): farther out.
    bool pickCore() {
        // then rougher ground (a hillside, a broken lot) before giving up
        for (auto [reach, tilt, bump] : {std::tuple{o_.reach, 9.0, 48.0}, std::tuple{o_.reach * 1.8, 9.0, 48.0},
                                         std::tuple{o_.reach * 1.8, 15.0, 90.0}})
            if (pickCoreWithin(o_.center, reach, tilt, bump, 150.0)) return true;
        // a town whose only open ground is its streets (Concord): the camp stands in the street
        onRoads_ = true;
        return pickCoreWithin(o_.center, o_.reach * 1.8, 9.0, 48.0, 150.0);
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
                const double score = -d / reach - 0.04 * std::max(std::abs(fit.pitch), std::abs(fit.roll)) +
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

    // Round the fire: tents and bedrolls behind it (away from the front) facing it, crates
    // by the tents, seats and lights close round it, decor further out, work at the sides.
    void layCamp(int fires, int tents, int beds, int crates, int workers, int seats, int lights, int decor) {
        const double back = wrap(plan_.facing + 180.0);
        for (int i = 0; i < fires; ++i)
            place(CampRole::Fire, ringAround(plan_.core, {0.0, 60.0, 120.0, 180.0, 260.0}, 8, 0.0, 360.0, true));
        // a tent shelters bedrolls: none without them, two under each
        const int wantTents = beds >= 1 ? std::min(tents, (beds + 1) / 2) : 0;
        for (int i = 0; i < wantTents; ++i) {
            // behind the fire first, then anywhere round it, further out
            auto spots = ringAround(plan_.core, {420.0, 520.0, 620.0, 720.0}, 14, back, 110.0, true);
            for (const auto& c : ringAround(plan_.core, {500.0, 650.0, 800.0, 950.0}, 20, back, 180.0, true)) spots.push_back(c);
            const int wanted = plan_.wanted, missing = plan_.missing;
            if (!place(CampRole::Tent, spots) && post_) {
                plan_.wanted = wanted;  // no room for it: the tent is not pitched
                plan_.missing = missing;
            }
        }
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
        for (int i = 0; i < crates; ++i) placeCrate(i);
        for (int i = 0; i < seats; ++i)
            place(CampRole::Seat, ringAround(plan_.core, {150.0, 200.0, 250.0}, 12, plan_.facing, 180.0, true));
        for (int i = 0; i < lights; ++i)
            place(CampRole::Light, ringAround(plan_.core, {180.0, 240.0, 300.0}, 10, wrap(plan_.facing + 90.0 * (i % 2 == 0 ? 1 : -1)), 120.0, false));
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

    // A camp's watch post: high ground out toward the enemy (or spread round the camp with
    // no front), a clear view ahead, apart from the other posts; sandbags in front of it.
    void placeWatchOut(int index) {
        std::vector<Candidate> spots;
        const int count = std::max(1, o_.watches);
        const double mid = o_.enemyHeading ? plan_.facing : wrap(plan_.facing + index * 360.0 / count);
        const double span = o_.enemyHeading ? 75.0 : 180.0 / count;
        for (double d : {550.0, 750.0, 950.0, 1150.0, 1350.0}) {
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
        if (!place(CampRole::Watch, spots, false, &post)) return;
        plan_.watches.push_back({post.at.pos, post.at.z, post.at.heading});
        // two sandbag walls side by side in front, long side across the view
        const Vec2 front = along(post.at.pos, post.at.heading, 150.0);
        const Vec2 r = headingRight(post.at.heading);
        for (double side : {-80.0, 80.0}) {
            if (barriersUsed_ >= o_.barriers) return;
            ++barriersUsed_;
            const Vec2 p{front.x + r.x * side, front.y + r.y * side};
            place(CampRole::Barrier, {{p, post.at.heading, 0.0}, {along(p, post.at.heading, 40.0), post.at.heading, 0.0},
                                      {along(p, post.at.heading, -40.0), post.at.heading, 0.0}});
        }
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

    // Supplies by the tents (or by the fire where there are none).
    void placeCrate(int index) {
        std::vector<Vec2> homes;
        for (const auto& p : plan_.pieces)
            if (p.role == CampRole::Tent) homes.push_back(p.at.pos);
        if (homes.empty()) homes.push_back(plan_.core);
        const Vec2 home = homes[static_cast<std::size_t>(index) % homes.size()];
        place(CampRole::Crate, ringAround(home, {260.0, 320.0, 380.0, 200.0}, 10, bearing(home, plan_.core), 180.0, true));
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
    int barriersUsed_ = 0;
    struct TentSpot {
        std::size_t planned = 0;  // its footprint in planned_
        Vec2 pos;
        double heading = 0.0;
        PieceShape shape;
        int beds = 0;
    };
    std::vector<TentSpot> tents_;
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
    }
    return "decor";
}

std::optional<CampRole> parseCampRole(std::string_view s) {
    for (auto r : {CampRole::Flag, CampRole::Fire, CampRole::Tent, CampRole::Bed, CampRole::Crate, CampRole::Watch,
                   CampRole::Barrier, CampRole::Work, CampRole::Block, CampRole::Light, CampRole::Seat, CampRole::Decor,
                   CampRole::WallFlag})
        if (s == campRoleName(r)) return r;
    return std::nullopt;
}

double roleTilt(CampRole r) {
    switch (r) {
        case CampRole::Flag:
        case CampRole::Fire:
        case CampRole::WallFlag:
        case CampRole::Tent: return 0.0;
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
