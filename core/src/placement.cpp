#include "dplc/placement.hpp"

#include <algorithm>
#include <cmath>

namespace dplc {

namespace {

constexpr double kPi = 3.14159265358979323846;

double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
Vec2 add(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
Vec2 scale(Vec2 a, double s) { return {a.x * s, a.y * s}; }

double wrap(double deg) {
    deg = std::fmod(deg, 360.0);
    return deg < 0.0 ? deg + 360.0 : deg;
}

// Angle between two directions, ignoring which way they point (0..90).
double lineGap(double a, double b) {
    const double d = std::fmod(std::abs(wrap(a) - wrap(b)), 180.0);
    return std::min(d, 180.0 - d);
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

bool blocked(const Footprint& f, const std::vector<Footprint>& obstacles, const std::vector<Footprint>& planned) {
    for (const auto& o : obstacles)
        if (overlaps(f, o, 16.0)) return true;
    for (const auto& o : planned)
        if (overlaps(f, o, 0.0)) return true;
    return false;
}

struct SideResult {
    SetPlan plan;
    int missing = 0;
    double moved = 0.0;
};

SideResult planSide(const RoadSpot& road, double z, const std::vector<SetPiece>& layout,
                    const std::vector<PieceShape>& shapes, const std::vector<Footprint>& obstacles,
                    const std::vector<Vec2>& guardSpots, double layoutHalfWidth, bool mirrored) {
    SideResult r;
    r.plan.mirrored = mirrored;
    std::vector<Footprint> planned;
    const double sign = mirrored ? -1.0 : 1.0;
    // Nudges: along the road for pieces on it; away from the road too on the shoulders.
    static const double kAlong[] = {0.0, 128.0, -128.0, 256.0, -256.0};
    static const double kOut[] = {0.0, 64.0, 128.0, 192.0};
    for (std::size_t i = 0; i < layout.size(); ++i) {
        const SetPiece& p = layout[i];
        const PieceShape shape = i < shapes.size() ? shapes[i] : PieceShape{};
        const double x = sign * stretchX(p.x, road.halfWidth, layoutHalfWidth);
        const double heading = wrap(road.heading + sign * p.rot);
        const bool onRoad = std::abs(p.x) <= layoutHalfWidth;
        PlannedPiece best;
        double bestMove = 0.0;
        for (double out : kOut) {
            if (onRoad && out > 0.0) break;
            for (double along : kAlong) {
                const double nx = x + (x < 0.0 ? -out : out);
                const Vec2 pos = at(road, nx, p.y + along);
                const Footprint f = pieceFootprint(pos, heading, z + p.z, shape);
                if (blocked(f, obstacles, planned)) continue;
                best = {true, pos, heading};
                bestMove = out + std::abs(along);
                planned.push_back(f);
                break;
            }
            if (best.placed) break;
        }
        if (best.placed)
            r.moved += bestMove;
        else
            ++r.missing;
        r.plan.pieces.push_back(best);
    }
    const PieceShape body{40.0, 40.0, 0.0, 0.0, 120.0};
    for (const Vec2& g : guardSpots) {
        const double x = sign * stretchX(g.x, road.halfWidth, layoutHalfWidth);
        Vec2 spot = at(road, x, g.y);
        for (double along : kAlong) {
            const Vec2 pos = at(road, x, g.y + along);
            if (!blocked(pieceFootprint(pos, road.heading, z, body), obstacles, planned)) {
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

RoadSpot roadSpotNear(Vec2 p, double z, const std::vector<Footprint>& roads, double hintHeading,
                      double maxDistance) {
    RoadSpot best;
    double bestDistance = maxDistance;
    for (const auto& r : roads) {
        if (z < r.zMin - 400.0 || z > r.zMax + 400.0) continue;  // an overpass or a road below
        // The long side is the road; on a square piece, the side nearer to the hint.
        bool alongY = r.halfY >= r.halfX;
        const double ratio = std::max(r.halfX, r.halfY) / std::max(1.0, std::min(r.halfX, r.halfY));
        if (ratio < 1.3) alongY = lineGap(r.heading, hintHeading) <= lineGap(r.heading + 90.0, hintHeading);
        const Vec2 axis = alongY ? headingForward(r.heading) : headingRight(r.heading);
        const double halfLength = alongY ? r.halfY : r.halfX;
        const Vec2 d{p.x - r.center.x, p.y - r.center.y};
        const double t = std::clamp(dot(d, axis), -halfLength, halfLength);
        const Vec2 q = add(r.center, scale(axis, t));
        const double dist = distance(p, q);
        if (dist > bestDistance) continue;
        bestDistance = dist;
        best.found = true;
        best.pos = q;
        best.heading = wrap(alongY ? r.heading : r.heading + 90.0);
        best.halfWidth = alongY ? r.halfX : r.halfY;
    }
    if (best.found) {
        double gap = std::abs(wrap(best.heading - hintHeading));
        if (gap > 180.0) gap = 360.0 - gap;
        if (gap > 90.0) best.heading = wrap(best.heading + 180.0);
        best.halfWidth = std::clamp(best.halfWidth, 150.0, 900.0);
    }
    return best;
}

SetPlan planCheckpointSet(const RoadSpot& road, double z, const std::vector<SetPiece>& layout,
                          const std::vector<PieceShape>& shapes, const std::vector<Footprint>& obstacles,
                          const std::vector<Vec2>& guardSpots, double layoutHalfWidth) {
    if (layoutHalfWidth <= 0.0) layoutHalfWidth = 300.0;
    const SideResult right = planSide(road, z, layout, shapes, obstacles, guardSpots, layoutHalfWidth, false);
    const SideResult left = planSide(road, z, layout, shapes, obstacles, guardSpots, layoutHalfWidth, true);
    const bool takeLeft = left.missing < right.missing || (left.missing == right.missing && left.moved < right.moved);
    return takeLeft ? left.plan : right.plan;
}

}  // namespace dplc
