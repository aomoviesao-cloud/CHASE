#pragma once
// Where a 3D checkpoint set stands: on the real asphalt (the road piece nearest to
// the node) and clear of what is already there (buildings, trees, other mods'
// objects). Pure geometry; the plugin feeds it the references near the site.

#include <vector>

#include "dplc/balance.hpp"
#include "dplc/types.hpp"

namespace dplc {

// An object seen from above: centre, half sizes along its own right (x) and forward
// (y) axes, turned by heading (game degrees, clockwise from north), and its height.
struct Footprint {
    Vec2 center;
    double halfX = 0.0, halfY = 0.0, heading = 0.0;
    double zMin = 0.0, zMax = 0.0;
};

// Unit vectors of a heading: right (local +x) and forward (local +y).
Vec2 headingRight(double heading);
Vec2 headingForward(double heading);

// Footprints overlap from above (with a margin) and in height.
bool overlaps(const Footprint& a, const Footprint& b, double margin);
bool contains(const Footprint& f, Vec2 p);

// A stretch of a road piece's centre line (road kit pieces run along their own x
// axis; tools/esm/site_refs.py writes these from Fallout4.esm).
struct RoadSegment {
    Vec2 a, b;
    double halfWidth = 376.0;
    double zMin = 0.0, zMax = 0.0;
};

// What stands around one road node in Fallout4.esm (site_refs.json).
struct SiteRefs {
    std::vector<RoadSegment> roads;
    std::vector<Footprint> obstacles;
};

struct RoadSpot {
    bool found = false;
    Vec2 pos;                 // on the road's centre line, nearest to the node
    double heading = 0.0;     // along the road
    double halfWidth = 0.0;   // half the asphalt's width
    // How far the set may slide along the road (still on the same road, running the
    // same way); {0} when nothing is known.
    std::vector<double> slides{0.0};
};

// The nearest centre line within maxDistance of p (skipping roads far above or below
// z, like an overpass): the point on it and its direction, turned to within 90
// degrees of hintHeading.
RoadSpot roadSpotNear(Vec2 p, double z, const std::vector<RoadSegment>& roads, double hintHeading,
                      double maxDistance);

// A piece's own footprint: half sizes and centre offset in its local axes, height.
struct PieceShape {
    double halfX = 32.0, halfY = 32.0, offX = 0.0, offY = 0.0, height = 64.0;
};

struct PlannedPiece {
    bool placed = false;
    Vec2 pos;
    double heading = 0.0;
    double z = 0.0;
};

struct SetPlan {
    bool mirrored = false;    // the nest stands on the left shoulder
    std::vector<PlannedPiece> pieces;  // one per layout piece, in order
    std::vector<Vec2> guards;          // soldiers' and the Brahmin's spots
};

// Layout x is drawn for a road layoutHalfWidth wide on each side: inside it, x is
// stretched to the real road; beyond it (the shoulders), x keeps its distance from
// the road's edge. Each piece that would touch an obstacle (or a piece already
// planned) is nudged away from the road or along it; if no nudge is clear it is left
// out, and so is a spot walled off from the road (inside or behind a building).
// Both sides and slides of the whole set along the road (up to 600) are tried; the
// one leaving fewer pieces out (then moving them and the set less) wins, the right
// side at the node on a tie.
SetPlan planCheckpointSet(const RoadSpot& road, double z, const std::vector<SetPiece>& layout,
                          const std::vector<PieceShape>& shapes, const std::vector<Footprint>& obstacles,
                          const std::vector<Vec2>& guardSpots, double layoutHalfWidth);

}  // namespace dplc
