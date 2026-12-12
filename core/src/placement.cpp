#include "dplc/placement.hpp"

#include <algorithm>

#include "dplc/world.hpp"
#include <cmath>

namespace dplc {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kBuildingGap = 150.0;

double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
Vec2 add(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
Vec2 scale(Vec2 a, double s) { return {a.x * s, a.y * s}; }

double wrap(double deg) {
    deg = std::fmod(deg, 360.0);
    return deg < 0.0 ? deg + 360.0 : deg;
}

double halfExtentOn(const Footprint& f, Vec2 axis) {
    return f.halfX * std::abs(dot(headingRight(f.heading), axis)) +
           f.halfY * std::abs(dot(headingForward(f.heading), axis));
}

// World point of a layout offset (x across, y along) from the road spot.
Vec2 at(const RoadSpot& road, double x, double y) {
    return add(road.pos, add(scale(headingRight(road.heading), x), scale(headingForward(road.heading), y)));
}

double stretchX(double x, double halfWidth, double layoutHalfWidth) {
    const double ax = std::abs(x);
    const double out = ax <= layoutHalfWidth ? ax * halfWidth / layoutHalfWidth : halfWidth + (ax - layoutHalfWidth);
    return x < 0.0 ? -out : out;
}

Footprint pieceFootprint(Vec2 pos, double heading, double z, const PieceShape& s) {
    Footprint f;
    f.center = add(pos, add(scale(headingRight(heading), s.offX), scale(headingForward(heading), s.offY)));
    f.halfX = s.halfX;
    f.halfY = s.halfY;
    f.heading = heading;
    f.zMin = z;
    f.zMax = z + s.height;
    return f;
}

// The segment a-b passes through the footprint (seen from above).
bool crosses(Vec2 a, Vec2 b, const Footprint& f) {
    const Vec2 r = headingRight(f.heading), u = headingForward(f.heading);
    const Vec2 da{a.x - f.center.x, a.y - f.center.y}, db{b.x - f.center.x, b.y - f.center.y};
    const double p0[2] = {dot(da, r), dot(da, u)}, p1[2] = {dot(db, r), dot(db, u)};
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

// A wall (anything taller than a man can step over) between the road's edge and the
// spot: the spot is inside a building or behind it.
bool walledOff(Vec2 edge, Vec2 spot, double z, const std::vector<Footprint>& obstacles) {
    for (const auto& o : obstacles)
        if (o.zMax - o.zMin >= 100.0 && o.zMax > z + 50.0 && o.zMin < z + 150.0 && crosses(edge, spot, o)) return true;
    return false;
}

bool blocked(const Footprint& f, const std::vector<Footprint>& obstacles, const std::vector<Footprint>& planned,
             bool keepWalkway = false) {
    // Off the asphalt, buildings (anything 200+ tall) keep a walkway clear in front
    // of them, so no door or opening is walled up; everything else only must not be
    // touched.
    for (const auto& o : obstacles)
        if (overlaps(f, o, keepWalkway && o.zMax - o.zMin >= 200.0 ? kBuildingGap : 16.0)) return true;
    for (const auto& o : planned)
        if (overlaps(f, o, 0.0)) return true;
    return false;
}

struct SideResult {
    SetPlan plan;
    double missing = 0.0;  // pieces left out, weighted by size
    double moved = 0.0;
};

SideResult planSide(const RoadSpot& road, double z, const std::vector<SetPiece>& layout,
                    const std::vector<PieceShape>& shapes, const std::vector<Footprint>& obstacles,
                    const std::vector<Vec2>& guardSpots, double layoutHalfWidth, bool mirrored,
                    const GroundMap* ground) {
    SideResult r;
    r.plan.mirrored = mirrored;
    r.plan.grounded = ground != nullptr;
    std::vector<Footprint> planned;
    const double sign = mirrored ? -1.0 : 1.0;
    // Nudges: along the road for pieces on it; on the shoulders also away from the
    // road, or back onto the asphalt's edge when the verge is taken (a guard rail).
    static const double kAlong[] = {0.0, 128.0, -128.0, 256.0, -256.0};
    static const double kOut[] = {0.0, 64.0, 128.0, 192.0, -96.0, -192.0, -288.0};
    // The barricades on the road first, then the biggest pieces (a guard tower), so
    // the sandbags fill in around them rather than taking their ground.
    std::vector<std::size_t> order(layout.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    auto area = [&](std::size_t i) { return i < shapes.size() ? shapes[i].halfX * shapes[i].halfY : 0.0; };
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        const bool roadA = std::abs(layout[a].x) <= layoutHalfWidth, roadB = std::abs(layout[b].x) <= layoutHalfWidth;
        return roadA != roadB ? roadA : area(a) > area(b);
    });
    r.plan.pieces.resize(layout.size());
    std::vector<Footprint> pieceFoot(layout.size());
    for (std::size_t i : order) {
        const SetPiece& p = layout[i];
        PieceShape shape = i < shapes.size() ? shapes[i] : PieceShape{};
        shape.height += std::max(0.0, p.z);  // a raised piece (a tower on its legs) still stands from the ground
        const double x = sign * stretchX(p.x, road.halfWidth, layoutHalfWidth);
        const double heading = wrap(road.heading + sign * p.rot);
        const bool onRoad = std::abs(p.x) <= layoutHalfWidth;
        PlannedPiece best;
        best.z = p.z;
        double bestMove = 0.0;
        const PieceShape own = i < shapes.size() ? shapes[i] : PieceShape{};  // without the raise
        for (double out : kOut) {
            if (onRoad && out != 0.0) break;
            for (double along : kAlong) {
                const double nx = x + (x < 0.0 ? -out : out);
                const Vec2 pos = at(road, nx, p.y + along);
                double baseZ = z, pitch = 0.0, roll = 0.0;
                if (ground) {
                    // from the road's height or just above the land (a deck is found from the
                    // road on it; a hillside above the road from its own land)
                    const double zRef = std::max(z, ground->landAt(pos).value_or(z) + 100.0);
                    const GroundFit fit =
                        fitToGround(*ground, pos, heading, zRef, own, setPieceTilt(own), 20.0, levelTolerance(own));
                    if (fit.ok) {
                        baseZ = fit.z;
                        pitch = fit.pitch;
                        roll = fit.roll;
                    } else if (!onRoad) {
                        continue;
                    }
                    // on the asphalt where the data cannot tell (a bridge deck over water, a
                    // sloped road piece): the road's own height, level
                }
                const Footprint f = pieceFootprint(pos, heading, baseZ + std::min(0.0, p.z), shape);
                if (blocked(f, obstacles, planned, !onRoad)) continue;  // the nest keeps doors clear
                if (!onRoad && walledOff(at(road, x < 0.0 ? -road.halfWidth : road.halfWidth, p.y + along), pos, z, obstacles))
                    continue;
                best = {true, pos, heading, ground ? baseZ + p.z : p.z, pitch, roll};
                bestMove = std::abs(out) + std::abs(along);
                planned.push_back(f);
                break;
            }
            if (best.placed) break;
        }
        if (best.placed)
            r.moved += bestMove;
        else
            r.missing += 1.0 + area(i) / 20000.0;  // a missing tower weighs more than a sandbag
        if (best.placed) pieceFoot[i] = planned.back();
        r.plan.pieces[i] = best;
    }
    // A panel of a fence or wall line whose neighbours in the line were all left out
    // stands alone, guarding nothing (seen 2026-11-21 at Drumlin Diner: 4 of 16 pieces cut,
    // lone fence panels left standing): it is left out too.
    auto thin = [&](std::size_t i) {
        if (i >= shapes.size()) return false;
        const double lo = std::min(shapes[i].halfX, shapes[i].halfY), hi = std::max(shapes[i].halfX, shapes[i].halfY);
        return hi >= 2.5 * lo && hi >= 48.0;
    };
    auto linked = [&](std::size_t i, std::size_t j) {
        double turn = std::fmod(std::abs(layout[i].rot - layout[j].rot), 180.0);
        if (std::min(turn, 180.0 - turn) > 5.0) return false;
        const auto& si = shapes[i];
        const auto& sj = shapes[j];
        // the line runs along each panel's long axis, in layout space
        const Vec2 axis = si.halfX >= si.halfY ? headingRight(layout[i].rot) : headingForward(layout[i].rot);
        const Vec2 d{layout[j].x - layout[i].x, layout[j].y - layout[i].y};
        const double len = std::sqrt(dot(d, d));
        const double reach = std::max(si.halfX, si.halfY) + std::max(sj.halfX, sj.halfY) + 40.0;
        return len > 1.0 && len <= reach && std::abs(dot(d, axis)) >= 0.8 * len;
    };
    std::vector<std::size_t> lone;
    for (std::size_t i = 0; i < layout.size(); ++i) {
        if (!r.plan.pieces[i].placed || !thin(i)) continue;
        bool inLine = false, neighbour = false;
        for (std::size_t j = 0; j < layout.size() && !neighbour; ++j) {
            if (j == i || !thin(j) || !linked(i, j)) continue;
            inLine = true;
            neighbour = r.plan.pieces[j].placed;
        }
        if (inLine && !neighbour) lone.push_back(i);
    }
    for (std::size_t i : lone) {
        r.plan.pieces[i].placed = false;
        r.missing += 1.0 + area(i) / 20000.0;
    }
    if (!lone.empty()) {
        planned.clear();  // the guards' spots may use their ground
        for (std::size_t i = 0; i < layout.size(); ++i)
            if (r.plan.pieces[i].placed) planned.push_back(pieceFoot[i]);
    }
    const PieceShape body{40.0, 40.0, 0.0, 0.0, 120.0};
    for (const Vec2& g : guardSpots) {
        const double x = sign * stretchX(g.x, road.halfWidth, layoutHalfWidth);
        Vec2 spot = at(road, std::clamp(x, -road.halfWidth, road.halfWidth), g.y);  // nowhere clear: the road's edge
        for (double along : kAlong) {
            const Vec2 pos = at(road, x, g.y + along);
            const Vec2 edge = at(road, std::clamp(x, -road.halfWidth, road.halfWidth), g.y + along);
            if (!blocked(pieceFootprint(pos, road.heading, z, body), obstacles, planned) &&
                !walledOff(edge, pos, z, obstacles)) {
                spot = pos;
                break;
            }
        }
        r.plan.guards.push_back(spot);
    }
    return r;
}

}  // namespace

Vec2 headingRight(double heading) {
    const double h = heading * kPi / 180.0;
    return {std::cos(h), -std::sin(h)};
}

Vec2 headingForward(double heading) {
    const double h = heading * kPi / 180.0;
    return {std::sin(h), std::cos(h)};
}

bool overlaps(const Footprint& a, const Footprint& b, double margin) {
    if (a.zMax < b.zMin || b.zMax < a.zMin) return false;
    const Vec2 d{b.center.x - a.center.x, b.center.y - a.center.y};
    const Vec2 axes[] = {headingRight(a.heading), headingForward(a.heading), headingRight(b.heading),
                         headingForward(b.heading)};
    for (Vec2 axis : axes)
        if (std::abs(dot(d, axis)) >= halfExtentOn(a, axis) + halfExtentOn(b, axis) + margin) return false;
    return true;
}

bool contains(const Footprint& f, Vec2 p) {
    const Vec2 d{p.x - f.center.x, p.y - f.center.y};
    return std::abs(dot(d, headingRight(f.heading))) <= f.halfX &&
           std::abs(dot(d, headingForward(f.heading))) <= f.halfY;
}

bool GroundMap::empty() const { return grids.empty() && (!world || world->empty()); }

std::optional<double> GroundMap::landAt(Vec2 p) const {
    if (world)
        if (auto v = world->landAt(p)) return v;
    const double span = step * (n - 1);
    const GroundGrid* best = nullptr;
    double bestD = 0.0;
    for (const auto& g : grids) {
        if (p.x < g.x0 || p.y < g.y0 || p.x > g.x0 + span || p.y > g.y0 + span) continue;
        if (g.h.size() != static_cast<std::size_t>(n) * static_cast<std::size_t>(n)) continue;
        const double d = std::abs(p.x - (g.x0 + span / 2)) + std::abs(p.y - (g.y0 + span / 2));
        if (!best || d < bestD) {
            best = &g;
            bestD = d;
        }
    }
    if (!best) return std::nullopt;
    const double u = (p.x - best->x0) / step, v = (p.y - best->y0) / step;
    const int i = std::clamp(static_cast<int>(u), 0, n - 2), j = std::clamp(static_cast<int>(v), 0, n - 2);
    const double fu = std::clamp(u - i, 0.0, 1.0), fv = std::clamp(v - j, 0.0, 1.0);
    auto h = [&](int a, int b) { return static_cast<double>(best->h[static_cast<std::size_t>(b * n + a)]); };
    return h(i, j) * (1 - fu) * (1 - fv) + h(i + 1, j) * fu * (1 - fv) + h(i, j + 1) * (1 - fu) * fv +
           h(i + 1, j + 1) * fu * fv;
}

void GroundMap::setDecks(std::vector<Footprint> decks) {
    decks_ = std::move(decks);
    deckIdx_.clear();
    for (std::uint32_t i = 0; i < decks_.size(); ++i) {
        const auto& d = decks_[i];
        const double r = d.halfX + d.halfY;
        for (double x = d.center.x - r; x <= d.center.x + r + 512.0; x += 512.0)
            for (double y = d.center.y - r; y <= d.center.y + r + 512.0; y += 512.0) {
                const auto k = (static_cast<std::int64_t>(std::floor(x / 512.0)) << 32) ^
                               (static_cast<std::int64_t>(std::floor(y / 512.0)) & 0xffffffff);
                auto& v = deckIdx_[k];
                if (v.empty() || v.back() != i) v.push_back(i);
            }
    }
}

std::optional<double> GroundMap::deckAt(Vec2 p, double z) const {
    if (decks_.empty()) return std::nullopt;
    const auto k = (static_cast<std::int64_t>(std::floor(p.x / 512.0)) << 32) ^
                   (static_cast<std::int64_t>(std::floor(p.y / 512.0)) & 0xffffffff);
    const auto it = deckIdx_.find(k);
    if (it == deckIdx_.end()) return std::nullopt;
    // the highest deck no more than a step above z; none: the lowest (asked from the water or
    // the river bed below, a wreck's deck is still where one would stand)
    std::optional<double> under, lowest;
    for (std::uint32_t i : it->second) {
        const auto& d = decks_[i];
        if (!contains(d, p)) continue;
        if (!lowest || d.zMax < *lowest) lowest = d.zMax;
        if (d.zMax <= z + stepUp && (!under || d.zMax > *under)) under = d.zMax;
    }
    return under ? under : lowest;
}

std::optional<double> GroundMap::at(Vec2 p, double z) const {
    const auto deck = deckAt(p, z);
    if (world)
        if (auto v = world->groundAt(p, z, stepUp)) return deck && *deck > *v ? deck : v;
    if (deck) return deck;
    const auto land = landAt(p);
    if (!land) return std::nullopt;
    double under = *land <= z + stepUp ? *land : -1e18;
    double lowest = *land;
    for (const auto& f : floors) {
        const auto& s = f.shape;
        if (std::abs(p.x - s.center.x) > s.halfX + s.halfY || std::abs(p.y - s.center.y) > s.halfX + s.halfY) continue;
        if (s.zMax < *land - 50.0 || !contains(s, p)) continue;
        lowest = std::min(lowest, s.zMax);
        if (s.zMax <= z + stepUp) under = std::max(under, s.zMax);
    }
    return under > -1e17 ? under : lowest;
}

std::optional<bool> GroundMap::onSurface(Vec2 p, double z, double tolerance) const {
    if (const auto d = deckAt(p, z + tolerance); d && std::abs(*d - z) <= tolerance) return true;
    if (world)
        if (auto v = world->onSurface(p, z, tolerance)) return v;
    const auto land = landAt(p);
    if (!land) return std::nullopt;
    if (std::abs(*land - z) <= tolerance) return true;
    for (const auto& f : floors) {
        const auto& s = f.shape;
        if (std::abs(p.x - s.center.x) > s.halfX + s.halfY || std::abs(p.y - s.center.y) > s.halfX + s.halfY) continue;
        if (std::abs(s.zMax - z) <= tolerance && contains(s, p)) return true;
    }
    return false;
}

std::optional<double> GroundMap::waterAt(Vec2 p) const {
    // world.bin knows this cell: its word wins, water or none (a cell with no water must not
    // fall back to ground.json's grid level)
    if (world && world->landAt(p)) return world->waterAt(p);
    const double span = step * (n - 1);
    for (const auto& g : grids)
        if (p.x >= g.x0 && p.y >= g.y0 && p.x <= g.x0 + span && p.y <= g.y0 + span)
            return g.water < -1.0e8 ? std::nullopt : std::optional<double>(g.water);
    return std::nullopt;
}

const GroundGrid* GroundMap::nodeGrid(const std::string& id) const {
    for (const auto& g : grids)
        if (g.node && g.id == id) return &g;
    return nullptr;
}

GroundFit fitToGround(const GroundMap& ground, Vec2 pos, double heading, double zRef, const PieceShape& shape,
                      double maxTilt, double maxBump, double flatTolerance) {
    GroundFit fit;
    const Vec2 r = headingRight(heading), u = headingForward(heading);
    auto world = [&](double lx, double ly) { return add(pos, add(scale(r, lx), scale(u, ly))); };
    // corners: back left, back right, front left, front right; then the middle
    const double lx[5] = {shape.offX - shape.halfX, shape.offX + shape.halfX, shape.offX - shape.halfX,
                          shape.offX + shape.halfX, shape.offX};
    const double ly[5] = {shape.offY - shape.halfY, shape.offY - shape.halfY, shape.offY + shape.halfY,
                          shape.offY + shape.halfY, shape.offY};
    double h[5] = {};
    for (int i = 0; i < 5; ++i) {
        const Vec2 p = world(lx[i], ly[i]);
        const auto g = ground.at(p, zRef);
        if (!g) {
            fit.why = "off the known ground";
            return fit;
        }
        h[i] = *g;
        if (const auto w = ground.waterAt(p); w && h[i] < *w + 10.0) fit.wet = true;
    }
    const double lo = *std::min_element(h, h + 4), hi = *std::max_element(h, h + 4);
    fit.spread = hi - lo;
    const double slopeF = ((h[2] + h[3]) - (h[0] + h[1])) / (4.0 * std::max(1.0, shape.halfY));
    const double slopeR = ((h[1] + h[3]) - (h[0] + h[2])) / (4.0 * std::max(1.0, shape.halfX));
    const double mean = (h[0] + h[1] + h[2] + h[3]) / 4.0;
    if (fit.wet) {
        fit.why = "water";
        return fit;
    }
    if (maxTilt <= 0.0) {
        // it stands level: the ground under it flat enough, half the difference buried
        fit.bump = fit.spread / 2.0;
        fit.z = (hi + lo) / 2.0 - 2.0;
        if (fit.spread > flatTolerance) {
            fit.why = "not flat";
            return fit;
        }
        fit.ok = true;
        return fit;
    }
    fit.pitch = std::atan(slopeF) * 180.0 / kPi;
    fit.roll = std::atan(slopeR) * 180.0 / kPi;
    auto plane = [&](double x, double y) { return mean + slopeR * (x - shape.offX) + slopeF * (y - shape.offY); };
    for (int i = 0; i < 5; ++i) fit.bump = std::max(fit.bump, std::abs(h[i] - plane(lx[i], ly[i])));
    fit.z = plane(0.0, 0.0) - 2.0;  // sunk a little: no light under its edge
    // bumps first: a kerb under one corner also reads as a steep slope
    if (fit.bump > maxBump) {
        fit.why = "bumpy";
        return fit;
    }
    if (std::abs(fit.pitch) > maxTilt || std::abs(fit.roll) > maxTilt) {
        fit.why = "too steep";
        return fit;
    }
    fit.ok = true;
    return fit;
}

RoadSpot roadSpotNear(Vec2 p, double z, const std::vector<RoadSegment>& roads, double hintHeading,
                      double maxDistance) {
    RoadSpot best;
    double bestDistance = maxDistance;
    for (const auto& r : roads) {
        if (z < r.zMin - 400.0 || z > r.zMax + 400.0) continue;  // an overpass or a road below
        const double length = distance(r.a, r.b);
        if (length < 1.0) continue;
        const Vec2 axis{(r.b.x - r.a.x) / length, (r.b.y - r.a.y) / length};
        const double t = std::clamp(dot({p.x - r.a.x, p.y - r.a.y}, axis), 0.0, length);
        const Vec2 q = add(r.a, scale(axis, t));
        const double dist = distance(p, q);
        if (dist > bestDistance) continue;
        bestDistance = dist;
        best.found = true;
        best.pos = q;
        best.heading = wrap(std::atan2(axis.x, axis.y) * 180.0 / kPi);
        best.halfWidth = r.halfWidth;
    }
    if (best.found) {
        double gap = std::abs(wrap(best.heading - hintHeading));
        if (gap > 180.0) gap = 360.0 - gap;
        if (gap > 90.0) best.heading = wrap(best.heading + 180.0);
        best.halfWidth = std::clamp(best.halfWidth, 150.0, 900.0);
        // Slides that stay on a centre line running the same way (not past the end of
        // the road, not onto a crossing road).
        best.slides.clear();
        for (double slide : {0.0, 200.0, -200.0, 400.0, -400.0, 600.0, -600.0}) {
            const Vec2 q = at(best, 0.0, slide);
            const bool on = std::ranges::any_of(roads, [&](const RoadSegment& r) {
                const double length = distance(r.a, r.b);
                if (length < 1.0 || z < r.zMin - 400.0 || z > r.zMax + 400.0) return false;
                const Vec2 axis{(r.b.x - r.a.x) / length, (r.b.y - r.a.y) / length};
                if (std::abs(dot(axis, headingForward(best.heading))) < 0.9) return false;  // over 25 degrees off
                const double t = std::clamp(dot({q.x - r.a.x, q.y - r.a.y}, axis), 0.0, length);
                return distance(q, add(r.a, scale(axis, t))) <= 60.0;
            });
            if (on || slide == 0.0) best.slides.push_back(slide);
        }
    }
    return best;
}

double setPieceTilt(const PieceShape& s) {
    if (s.height >= 200.0 || s.halfX * s.halfY >= 120.0 * 120.0) return 0.0;
    return 10.0;
}

double levelTolerance(const PieceShape& s) { return std::max(28.0, 0.2 * std::max(s.halfX, s.halfY)); }

double passageWidth(Vec2 spot, double heading, double halfWidth, double z, const std::vector<Footprint>& obstacles) {
    const Vec2 r = headingRight(heading);
    double width = 2.0 * halfWidth;
    for (double side : {1.0, -1.0}) {
        double open = 1500.0;
        for (double d = 0.0; d <= 1500.0; d += 50.0) {
            const Vec2 p = add(spot, scale(r, side * (halfWidth + d)));
            const bool wall = std::ranges::any_of(obstacles, [&](const Footprint& o) {
                return o.zMax - o.zMin >= 150.0 && o.zMin < z + 150.0 && o.zMax > z + 150.0 && contains(o, p);
            });
            if (wall) {
                open = d;
                break;
            }
        }
        width += open;
    }
    return width;
}

SetPlan planCheckpointSet(const RoadSpot& road, double z, const std::vector<SetPiece>& layout,
                          const std::vector<PieceShape>& shapes, const std::vector<Footprint>& obstacles,
                          const std::vector<Vec2>& guardSpots, double layoutHalfWidth, const GroundMap* ground) {
    if (layoutHalfWidth <= 0.0) layoutHalfWidth = 300.0;
    // The whole set may slide along the road to where it fits best: fewest pieces left
    // out, then a choke (the narrowest clear way across), then the least moving.
    SideResult best;
    double bestCost = 0.0;
    bool have = false;
    for (double slide : road.slides.empty() ? std::vector<double>{0.0} : road.slides) {
        RoadSpot moved = road;
        moved.pos = at(road, 0.0, slide);
        const double passage = passageWidth(moved.pos, road.heading, road.halfWidth, z, obstacles);
        for (bool mirrored : {false, true}) {
            SideResult r = planSide(moved, z, layout, shapes, obstacles, guardSpots, layoutHalfWidth, mirrored, ground);
            r.plan.slide = slide;
            r.plan.passage = passage;
            const double cost = r.missing * 3.0 + passage / 500.0 + r.moved * 0.002 + std::abs(slide) / 400.0;
            if (!have || cost < bestCost - 1e-9) {
                best = std::move(r);
                bestCost = cost;
                have = true;
            }
        }
    }
    return best.plan;
}

WallFit fitOnWall(const std::array<double, 9>& hits, double halfAcross, double halfUp) {
    constexpr double kFlat = 3.0;      // how far any point may stray from the one plane
    constexpr double kMaxTurn = 0.18;  // the wall at most some 10 degrees off the planned heading
    constexpr double kMaxLean = 0.06;  // and upright
    WallFit out;
    if (halfAcross <= 0.0 || halfUp <= 0.0) return out;
    double sum = 0.0, across = 0.0, up = 0.0;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) {
            const double d = hits[static_cast<std::size_t>(row * 3 + col)];
            if (!(d >= 0.0)) return out;
            sum += d;
            across += d * (col - 1);
            up += d * (row - 1);
        }
    const double mean = sum / 9.0;
    const double slope = across / (6.0 * halfAcross), lean = up / (6.0 * halfUp);
    if (std::abs(slope) > kMaxTurn || std::abs(lean) > kMaxLean) return out;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) {
            const double plane = mean + slope * halfAcross * (col - 1) + lean * halfUp * (row - 1);
            if (std::abs(hits[static_cast<std::size_t>(row * 3 + col)] - plane) > kFlat) return out;
        }
    out.ok = true;
    out.depth = mean;
    out.turn = -std::atan(slope) * 180.0 / 3.14159265358979323846;
    return out;
}

}  // namespace dplc
