// A checkpoint's guard hut: a room built of the workshop's own shack pieces, which snap on a
// 256-unit grid (a floor square, a wall on its edge, a roof over it), so the pieces meet as a
// player's would. Three walls and a roof, open toward the road; the back is a real wall where
// one stands right there (features.json); a table with a lamp on it at the back, a bedroll
// along a side, our banner on the outside. The post's tents are not pitched when it stands:
// the men sleep in the hut.

#include <algorithm>
#include <cmath>

#include "dplc/post_search.hpp"

namespace dplc {

namespace {

constexpr double kHalf = 128.0;      // half a shack grid square
constexpr double kWallDepth = 14.0;  // a shack wall's thickness, inside the edge

double segDistance(Vec2 p, Vec2 a, Vec2 b) {
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;
    const double t = len2 > 1e-9 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
    return std::hypot(p.x - (a.x + dx * t), p.y - (a.y + dy * t));
}

Vec2 at(Vec2 c, double heading, double right, double fwd) {
    const Vec2 r = headingRight(heading), u = headingForward(heading);
    return {c.x + r.x * right + u.x * fwd, c.y + r.y * right + u.y * fwd};
}

double wrapDeg(double d) {
    d = std::fmod(d, 360.0);
    return d < 0.0 ? d + 360.0 : d;
}

}  // namespace

HutKit hutKitFor(int tier, bool ours) {
    HutKit k;
    if (tier >= 2) {  // sheet metal once the post is built up
        k.wall = 0x000FF1F2u;  // workshop_ShackMetalWallFlat01
        k.roof = 0x000FF1F0u;  // workshop_ShackMetalMidRoof01
    } else {
        k.wall = 0x000E0B94u;  // workshop_ShackWallFlat01 (wood)
        k.roof = 0x000FF1F0u;  // the flat sheet roof over wood walls too (the wood roofs slope off the square)
    }
    k.floor = 0x0010005Cu;     // workshop_ShackMidFloor01Foundation (reaches 224 down: uneven ground)
    k.table = 0x0001820Cu;     // MetalTable01
    k.lamp = 0x0008E7C5u;      // OilLampOn
    k.bed = 0x000D75BCu;       // NpcBedSleepingBagSleep01
    k.banner = ours ? 0x0016BD71u : 0u;  // FlagMinutemenWall01
    return k;
}

bool addGuardHut(PostPlan& plan, const GroundMap& ground, const std::vector<Footprint>& obstacles,
                 const std::vector<RoadSegment>& roads, const PostOrder& order, const HutKit& kit,
                 const std::function<PieceShape(std::uint32_t)>& shapeOf, HutReport* report) {
    if (!plan.ok || !kit.floor || !kit.wall || !kit.roof) return false;
    // the forms of the plan's pieces, so ours can be added after them
    if (plan.pieceForms.size() != plan.pieces.size()) {
        if (plan.pieces.size() < order.pieces.size()) return false;
        plan.pieceForms.assign(plan.pieces.size(), 0u);
        for (std::size_t i = 0; i < order.pieces.size(); ++i) plan.pieceForms[i] = order.pieces[i].form;
        if (plan.pieces.size() > order.pieces.size()) return false;  // forms unknown for the rest
    }
    const Vec2 gate = plan.gatePos;
    struct Pick {
        bool ok = false;
        Vec2 c;
        double facing = 0.0, floorZ = 0.0, score = -1e18;
        bool backWall = false;
    } best;

    auto clearOf = [&](Vec2 c, double facing, double z0, bool allowBackWall) -> bool {
        Footprint hut{c, kHalf + 6.0, kHalf + 6.0, facing, z0 + 10.0, z0 + 280.0};
        if (allowBackWall) {  // the real wall behind may touch the back edge
            hut.halfY = kHalf - 4.0;
            hut.center = at(c, facing, 0.0, 10.0);
        }
        for (const auto& o : obstacles)
            if (overlaps(hut, o, 4.0)) return false;
        for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
            const auto& p = plan.pieces[i];
            if (!p.placed) continue;
            if (distance(p.pos, c) < kHalf * 1.42 + 60.0) return false;
        }
        for (const auto& r : roads)
            if (segDistance(c, r.a, r.b) < r.halfWidth + kHalf * 0.75) return false;  // its front may meet the kerb
        return true;
    };

    auto consider = [&](Vec2 c, double facing, bool backWall) {
        // the ground under its corners and middle: the foundation reaches 224 down
        double lo = 1e18, hi = -1e18;
        for (double sx : {-1.0, 0.0, 1.0})
            for (double sy : {-1.0, 0.0, 1.0}) {
                const auto z = ground.at(at(c, facing, sx * (kHalf - 8.0), sy * (kHalf - 8.0)), plan.gateZ + 150.0);
                if (!z) return;
                lo = std::min(lo, *z);
                hi = std::max(hi, *z);
            }
        if (hi - lo > 150.0 || std::abs(hi - plan.gateZ) > 260.0) return;
        if (!clearOf(c, facing, hi, backWall)) return;
        const double d = distance(c, gate);
        double sc = -std::abs(d - 420.0) / 300.0 - (hi - lo) / 120.0;
        if (backWall) sc += 0.9;
        // behind the line, on our side, not out toward the enemy
        if (order.enemyHeading) {
            const Vec2 e = headingForward(*order.enemyHeading);
            const double ahead = (c.x - gate.x) * e.x + (c.y - gate.y) * e.y;
            if (ahead > 0.0) sc -= 1.0 + ahead / 400.0;
        }
        if (sc > best.score) best = {true, c, facing, hi + 1.0, sc, backWall};
    };

    // against a real wall near the gate: its back to the wall, open away from it
    if (order.walls) {
        for (const auto& w : *order.walls) {
            if (w.zMax - w.zMin < 180.0 || distance(w.center, gate) > 900.0 + std::max(w.halfX, w.halfY)) continue;
            const Vec2 r = headingRight(w.heading), u = headingForward(w.heading);
            const struct {
                Vec2 n, t;
                double depth, length;
            } sides[] = {{u, r, w.halfY, w.halfX}, {{-u.x, -u.y}, {-r.x, -r.y}, w.halfY, w.halfX},
                         {r, {-u.x, -u.y}, w.halfX, w.halfY}, {{-r.x, -r.y}, u, w.halfX, w.halfY}};
            for (const auto& s : sides) {
                if (s.length < kHalf) continue;
                const double facing = wrapDeg(std::atan2(s.n.x, s.n.y) * 180.0 / 3.14159265358979323846);
                for (double slide = -s.length + kHalf; slide <= s.length - kHalf + 1e-6; slide += 96.0) {
                    const Vec2 c{w.center.x + s.n.x * (s.depth + kHalf + 2.0) + s.t.x * slide,
                                 w.center.y + s.n.y * (s.depth + kHalf + 2.0) + s.t.y * slide};
                    if (distance(c, gate) > 900.0) continue;
                    consider(c, facing, true);
                }
            }
        }
    }
    // else on open ground by the gate, open toward it
    for (double d : {340.0, 440.0, 560.0, 700.0})
        for (int k = 0; k < 16; ++k) {
            const double a = k * 22.5;
            const Vec2 c = at(gate, a, 0.0, d);
            const double facing = wrapDeg(std::atan2(gate.x - c.x, gate.y - c.y) * 180.0 / 3.14159265358979323846);
            consider(c, facing, false);
        }
    if (!best.ok) {
        if (report) report->why = "no level clear ground off the road near the gate";
        return false;
    }

    const double f = best.facing;
    const double z = best.floorZ;
    auto add = [&](std::uint32_t form, Vec2 p, double heading, double pz) {
        if (!form) return;
        PlannedPiece pc;
        pc.placed = true;
        pc.pos = p;
        pc.heading = wrapDeg(heading);
        pc.z = pz;
        plan.pieces.push_back(pc);
        plan.pieceForms.push_back(form);
    };
    // the grid square: its floor, three walls (each on its own edge: a wall covers the edge its
    // local -Y faces), the roof
    add(kit.floor, best.c, f, z);
    if (!best.backWall) add(kit.wall, best.c, f, z);
    add(kit.wall, best.c, f - 90.0, z);  // right side
    add(kit.wall, best.c, f + 90.0, z);  // left side
    add(kit.roof, best.c, f, z);
    // a table at the back with a lamp on it, a bedroll along the right wall, our banner outside
    const PieceShape table = shapeOf(kit.table);
    const double inside = kHalf - kWallDepth - 6.0;
    const Vec2 tp = at(best.c, f, -20.0, -(inside - table.halfY));
    add(kit.table, tp, f, z);
    add(kit.lamp, at(tp, f, table.halfX * 0.5, 0.0), f, z + std::max(40.0, table.maxZ));
    const PieceShape bed = shapeOf(kit.bed);
    add(kit.bed, at(best.c, f, inside - bed.halfX, 10.0), f, z);
    if (kit.banner) {
        // one of the post's flags (kFlagSpacing): none near its pole. It hangs for certain, on our
        // own hut: a wall banner too near it goes to another wall, else it is left out.
        const Vec2 bp = at(best.c, f, -(kHalf + 4.0), 0.0);
        std::vector<Vec2> certain;           // the other flags that stand whatever the walls are
        std::vector<std::size_t> onWalls;    // the plan's banners on the game's walls
        for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
            const bool flag = plan.pieces[i].placed && std::any_of(order.pieces.begin(), order.pieces.end(), [&](const CampItem& k) {
                return isFlagRole(k.role) && k.form == plan.pieceForms[i];
            });
            if (!flag) continue;
            if (plan.pieces[i].onWall) onWalls.push_back(i);
            else certain.push_back(plan.pieces[i].pos);
        }
        if (clearOfFlags(bp, certain)) {
            add(kit.banner, bp, f + 90.0, z + 140.0);
            std::erase_if(plan.wallSpares, [&](const PlannedPiece& s) { return !clearOfFlags(s.pos, {bp}); });
            std::vector<PlannedPiece> banners;
            for (const std::size_t i : onWalls) banners.push_back(plan.pieces[i]);
            certain.push_back(bp);
            std::size_t tried = 0;
            const auto hung = hangBanners(banners, plan.wallSpares, certain,
                                          [](std::size_t, PlannedPiece&) { return BannerSpot::Hangs; }, &tried);
            for (std::size_t k = 0; k < onWalls.size(); ++k) {
                plan.pieces[onWalls[k]] = hung[k].at;
                plan.pieces[onWalls[k]].placed = hung[k].spot == BannerSpot::Hangs;
            }
            plan.wallSpares.erase(plan.wallSpares.begin(), plan.wallSpares.begin() + static_cast<std::ptrdiff_t>(tried));
        }
    }
    // the men sleep in the hut: the post's tents are not pitched
    int tentsDropped = 0;
    for (std::size_t i = 0; i < order.pieces.size() && i < plan.pieces.size(); ++i)
        if (order.pieces[i].role == CampRole::Tent && plan.pieces[i].placed) {
            plan.pieces[i].placed = false;
            ++tentsDropped;
        }
    if (report) {
        report->ok = true;
        report->center = best.c;
        report->facing = f;
        report->backWall = best.backWall;
        report->tentsDropped = tentsDropped;
    }
    return true;
}

}  // namespace dplc
