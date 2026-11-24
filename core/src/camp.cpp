#include "dplc/camp.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace dplc {

namespace {

constexpr double kPi = 3.14159265358979323846;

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

class Planner {
public:
    Planner(const GroundMap& g, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
            const std::vector<CampItem>& kit, const CampOrder& o)
        : g_(g), roads_(roads), kit_(kit), o_(o) {
        // only what stands near the camp's ground
        for (const auto& f : obstacles)
            if (distance(f.center, o.center) <= o.reach + 1600.0 + reachOf(f)) obstacles_.push_back(f);
    }

    CampPlan run() {
        if (!pickCore()) return plan_;
        if (o_.fire) place(CampRole::Fire, ringAround(plan_.core, {0.0, 60.0, 120.0, 180.0}, 8, 0.0, 360.0, true));
        if (o_.flag) placeFlag();
        for (int i = 0; i < o_.watches; ++i) placeWatch(i);
        frontLine();
        for (int i = 0; i < o_.tents; ++i)
            place(CampRole::Tent, ringAround(plan_.core, {420.0, 520.0, 620.0, 720.0}, 14, wrap(plan_.facing + 180.0), 110.0, true));
        for (int i = 0; i < o_.beds; ++i)
            place(CampRole::Bed, ringAround(plan_.core, {200.0, 260.0, 320.0, 380.0}, 16, wrap(plan_.facing + 180.0), 150.0, true));
        for (int i = 0; i < o_.crates; ++i) placeCrate(i);
        for (int i = 0; i < o_.workers; ++i) {
            const double side = (i % 2 == 0) ? 90.0 : 270.0;
            place(CampRole::Work, ringAround(plan_.core, {320.0, 400.0, 480.0, 560.0}, 8, wrap(plan_.facing + side), 60.0, true));
        }
        plan_.ok = true;
        return plan_;
    }

private:
    const CampItem* item(CampRole role, std::uint64_t n) const {
        std::vector<const CampItem*> all;
        for (const auto& k : kit_)
            if (k.role == role && k.form != 0) all.push_back(&k);
        if (all.empty()) return nullptr;
        return all[static_cast<std::size_t>(hash01(o_.seed, static_cast<std::uint64_t>(role) + 77, n) * all.size()) % all.size()];
    }

    bool clear(const Footprint& f, bool roadOk) const {
        for (const auto& o : obstacles_) {
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 16.0) continue;
            if (overlaps(f, o, 12.0)) return false;
        }
        for (const auto& p : planned_)
            if (overlaps(f, p, 6.0)) return false;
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

    bool place(CampRole role, const std::vector<Candidate>& spots, bool roadOk = false, CampPiece* placed = nullptr) {
        ++plan_.wanted;
        const CampItem* it = item(role, static_cast<std::uint64_t>(plan_.wanted));
        if (!it) {
            --plan_.wanted;
            return false;
        }
        for (const auto& c : spots) {
            const GroundFit fit = fitToGround(g_, c.pos, c.heading, zRefAt(c.pos, plan_.coreZ + 100.0), it->shape,
                                              it->maxTilt, 16.0, it->maxTilt <= 0.0 ? 28.0 : 24.0);
            if (!fit.ok) continue;
            const Footprint f = footAt(c.pos, c.heading, fit.z, it->shape);
            if (!clear(f, roadOk)) continue;
            CampPiece piece{role, it->form, {true, c.pos, c.heading, fit.z, fit.pitch, fit.roll}};
            plan_.pieces.push_back(piece);
            planned_.push_back(f);
            if (placed) *placed = piece;
            return true;
        }
        ++plan_.missing;
        return false;
    }

    // Where to look for the ground at p: from just above the land there (a street or a lot
    // laid on it is found; a deck or a roof well above it is not).
    double zRefAt(Vec2 p, double fallback) const {
        if (const auto land = g_.landAt(p)) return *land + 100.0;
        return fallback;
    }

    // The camp's middle: flat clear ground off the roads, near the sector's point, with
    // something solid toward the enemy and shelter round it. Nothing within reach (a
    // sector's point among big buildings): farther out.
    bool pickCore() {
        // then rougher ground (a hillside, a broken lot) before giving up
        for (auto [reach, tilt, bump] : {std::tuple{o_.reach, 9.0, 48.0}, std::tuple{o_.reach * 1.8, 9.0, 48.0},
                                         std::tuple{o_.reach * 1.8, 15.0, 90.0}})
            if (pickCoreWithin(reach, tilt, bump)) return true;
        // a town whose only open ground is its streets (Concord): the camp stands in the street
        onRoads_ = true;
        return pickCoreWithin(o_.reach * 1.8, 9.0, 48.0);
    }

    // Only something big keeps the camp's middle away (a car, a crate or a fallen sign
    // does not: each piece still keeps clear of it).
    bool clearOfBig(const Footprint& f) const {
        for (const auto& o : obstacles_) {
            if (std::max(o.halfX, o.halfY) < 100.0 && o.zMax - o.zMin < 150.0) continue;
            if (distance(o.center, f.center) > reachOf(o) + reachOf(f) + 16.0) continue;
            if (overlaps(f, o, 12.0)) return false;
        }
        return true;
    }

    bool pickCoreWithin(double reach, double maxTilt, double maxBump) {
        const PieceShape core{150.0, 150.0, 0.0, 0.0, 200.0};
        Candidate best;
        bool found = false;
        int n = 0, steep = 0, wet = 0, unknown = 0, blocked = 0, onRoad = 0;
        const double step = 160.0;
        const int k = static_cast<int>(reach / step);
        for (int i = -k; i <= k; ++i) {
            for (int j = -k; j <= k; ++j) {
                const Vec2 p{o_.center.x + i * step, o_.center.y + j * step};
                const double d = distance(p, o_.center);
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
                if (!onRoads_ && roadGap(p, roads_, fit.z) < 300.0) {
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
                const double d = std::min(distance(r.a, best.pos), distance(r.b, best.pos));
                if (d < gap && d < 2500.0) {
                    gap = d;
                    plan_.facing = bearing(best.pos, distance(r.a, best.pos) < distance(r.b, best.pos) ? r.a : r.b);
                }
            }
        }
        return true;
    }

    // Where it is seen: the higher ground near the fire, on the front side.
    void placeFlag() {
        auto spots = ringAround(plan_.core, {180.0, 260.0, 340.0, 440.0}, 12, plan_.facing, 180.0, false);
        for (auto& c : spots) {
            const auto h = g_.at(c.pos, zRefAt(c.pos, plan_.coreZ + 100.0));
            c.score = (h ? *h - plan_.coreZ : -1000.0) * 0.02 - turnBetween(bearing(plan_.core, c.pos), plan_.facing) / 180.0;
            c.heading = plan_.facing;
        }
        std::stable_sort(spots.begin(), spots.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
        place(CampRole::Flag, spots);
    }

    // A watch post: high ground out toward the enemy (or spread round the camp with no
    // front), a clear view ahead, apart from the other posts; sandbags in front of it.
    void placeWatch(int index) {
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
        std::stable_sort(spots.begin(), spots.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
        CampPiece post;
        if (!place(CampRole::Watch, spots, false, &post)) return;
        plan_.watches.push_back({post.at.pos, post.at.z, post.at.heading});
        // two sandbag walls side by side in front, long side across the view
        const Vec2 front = along(post.at.pos, post.at.heading, 150.0);
        const Vec2 r = headingRight(post.at.heading);
        for (double side : {-80.0, 80.0}) {
            if (used_ >= o_.barriers) return;
            ++used_;
            const Vec2 p{front.x + r.x * side, front.y + r.y * side};
            place(CampRole::Barrier, {{p, post.at.heading, 0.0}, {along(p, post.at.heading, 40.0), post.at.heading, 0.0},
                                      {along(p, post.at.heading, -40.0), post.at.heading, 0.0}});
        }
    }

    // The sandbags left over: a short line between the fire and the enemy, unless a wall or
    // a building already stands there.
    void frontLine() {
        const Vec2 ahead = along(plan_.core, plan_.facing, 600.0);
        for (const auto& o : obstacles_)
            if (tall(o, plan_.coreZ) && crosses(plan_.core, ahead, o)) return;
        const Vec2 r = headingRight(plan_.facing);
        int k = 0;
        while (used_ < o_.barriers && k < 12) {
            const double side = ((k % 2 == 0) ? 1.0 : -1.0) * ((k + 1) / 2) * 150.0;
            ++k;
            ++used_;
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
        place(CampRole::Crate, ringAround(home, {260.0, 320.0, 380.0}, 10, bearing(home, plan_.core), 180.0, true));
    }

    const GroundMap& g_;
    const std::vector<RoadSegment>& roads_;
    const std::vector<CampItem>& kit_;
    const CampOrder& o_;
    std::vector<Footprint> obstacles_;
    std::vector<Footprint> planned_;
    int used_ = 0;  // barriers placed so far
    bool onRoads_ = false;  // the camp stands in the street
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
    }
    return "crate";
}

std::optional<CampRole> parseCampRole(std::string_view s) {
    for (auto r : {CampRole::Flag, CampRole::Fire, CampRole::Tent, CampRole::Bed, CampRole::Crate, CampRole::Watch,
                   CampRole::Barrier, CampRole::Work})
        if (s == campRoleName(r)) return r;
    return std::nullopt;
}

CampPlan planCamp(const GroundMap& ground, const std::vector<Footprint>& obstacles, const std::vector<RoadSegment>& roads,
                  const std::vector<CampItem>& kit, const CampOrder& order) {
    return Planner(ground, obstacles, roads, kit, order).run();
}

}  // namespace dplc
