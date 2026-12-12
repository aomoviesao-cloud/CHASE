#pragma once
// Where a 3D checkpoint set stands: on the real asphalt (the road piece nearest to
// the node) and clear of what is already there (buildings, trees, other mods'
// objects). Pure geometry; the plugin feeds it the references near the site.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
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

// The real ground round the road nodes and places (ground.json, tools/esm/pads.py): the
// landscape on a grid, the floors laid on it (road pieces, slabs, yards), and for a node
// a pad, a flat dry clear spot for a post when no road piece is near. Map markers often
// float above the ground, so their height is no ground to build on.
struct GroundGrid {
    std::string id;
    bool node = false;          // a road node's (a place may share its id)
    double x0 = 0.0, y0 = 0.0;  // first point
    double water = 0.0;
    std::vector<float> h;       // n x n landscape heights, rows along +y
    bool hasPad = false;
    Vec2 pad;
    double padZ = 0.0, padHeading = 0.0;
};

struct GroundFloor {
    Footprint shape;  // zMax = its top
};

class WorldMap;

struct GroundMap {
    // The whole map (world.bin): asked first; the grids answer where it has no cell.
    std::shared_ptr<const WorldMap> world;
    double step = 128.0;
    int n = 25;
    double stepUp = 150.0;
    std::vector<GroundGrid> grids;
    std::vector<GroundFloor> floors;
    // The ground at p as something dropped from just above z would find it: the highest
    // surface (landscape or floor) no more than stepUp over z; none below: the lowest.
    // Empty when p is on no grid.
    std::optional<double> at(Vec2 p, double z) const;
    std::optional<double> landAt(Vec2 p) const;
    std::optional<double> waterAt(Vec2 p) const;  // the water level there (the nearest grid's)
    // A known surface (the landscape or a floor) within tolerance of z at p: standing at z
    // there is on the ground (a street laid over the land), not on a roof. Empty off the grids.
    std::optional<bool> onSurface(Vec2 p, double z, double tolerance) const;
    const GroundGrid* nodeGrid(const std::string& id) const;
    bool empty() const;
    // A wreck's floor over the water (features.json, from the navmesh: world.bin knows no
    // deck): asked before the land and the water, as a floor.
    void setDecks(std::vector<Footprint> decks);
    std::optional<double> deckAt(Vec2 p, double z) const;

private:
    std::vector<Footprint> decks_;
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> deckIdx_;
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

// A piece's own footprint: half sizes and centre offset in its local axes, height, and local Z bounds.
struct PieceShape {
    double halfX = 32.0, halfY = 32.0, offX = 0.0, offY = 0.0, height = 64.0;
    double minZ = 0.0, maxZ = 64.0;
};

struct PlannedPiece {
    bool placed = false;
    Vec2 pos;
    double heading = 0.0;
    double z = 0.0;
    // Leaning with the ground (degrees): pitch raises the piece's front (its +y side),
    // roll its right (+x) side. The DLL turns these into the game's angles.
    double pitch = 0.0, roll = 0.0;
    // A banner hung on a wall that stands in the game already (not on a piece of ours): the DLL
    // checks the real wall behind it (fitOnWall) before it is hung.
    bool onWall = false;
};

// What stands behind a banner, felt at nine points over its whole face (left, middle, right by
// low, middle, high: hits[row * 3 + column]): how far in front of it each ray met something, less
// than 0 for nothing. It hangs only on one flat surface behind all nine: a pillar, a door frame,
// steps or a doorway behind part of it are no wall for it.
struct WallFit {
    bool ok = false;
    double depth = 0.0;  // the wall at the banner's middle, from where the rays start
    double turn = 0.0;   // degrees to add to its heading to lie flat on the wall
};
WallFit fitOnWall(const std::array<double, 9>& hits, double halfAcross, double halfUp);

// How a piece sits on the real ground at pos, turned to heading: the ground under its four
// corners and its middle (as a thing dropped from just above zRef finds it), the slope
// through them and how far the ground strays from that slope.
struct GroundFit {
    bool ok = false;
    double z = 0.0;            // the height for the piece's origin
    double pitch = 0.0, roll = 0.0;
    double spread = 0.0;       // highest minus lowest corner
    double bump = 0.0;         // the most a corner strays from the slope (floating or buried)
    bool wet = false;          // a corner under water
    std::string why;           // why not ok
};

// One rule for every piece the mod sets down. maxTilt: how far the piece may lean with the
// ground (0: it stands level, a tent, a bed; then the ground under it must be flat within
// flatTolerance); maxBump: how far the ground may stray from a straight slope under it.
GroundFit fitToGround(const GroundMap& ground, Vec2 pos, double heading, double zRef, const PieceShape& shape,
                      double maxTilt, double maxBump, double flatTolerance = 24.0);

struct SetPlan {
    bool mirrored = false;    // the nest stands on the left shoulder
    bool grounded = false;    // pieces' z and lean are on the real ground (a GroundMap was given)
    double slide = 0.0;       // how far along the road from the spot the set stands
    double passage = 0.0;     // the clear way across the road there (asphalt and open shoulders)
    std::vector<PlannedPiece> pieces;  // one per layout piece, in order
    std::vector<Vec2> guards;          // soldiers' and the Brahmin's spots
    std::vector<PlannedPiece> wallSpares;  // other walls for its banners (CampPlan::wallSpares)
};

// How far a piece of this shape may lean with the ground: a tall thing (a tower) or a
// broad one (a tent, a platform) stands level; barriers and sandbags follow the slope.
double setPieceTilt(const PieceShape& s);
// How uneven the ground under a level piece may be: more under a big one (a tower's
// downhill legs sink a little), at least 28.
double levelTolerance(const PieceShape& s);

// The clear way across the road at a point: the asphalt plus, on each side, the open
// ground out to the first wall or building (up to 1500 each side).
double passageWidth(Vec2 at, double heading, double halfWidth, double z, const std::vector<Footprint>& obstacles);

// Layout x is drawn for a road layoutHalfWidth wide on each side: inside it, x is
// stretched to the real road; beyond it (the shoulders), x keeps its distance from
// the road's edge. Each piece that would touch an obstacle (or a piece already
// planned) is nudged away from the road or along it; if no nudge is clear it is left
// out, and so is a spot walled off from the road (inside or behind a building).
// With the ground (world.bin), each piece also sits on it (fitToGround: leaning with a
// gentle slope, refused on steep, bumpy or wet ground, then nudged like a blocked one).
// Both sides and slides of the whole set along the road (up to 600) are tried; the
// one leaving fewer pieces out wins, then the narrowest way across (a choke: between
// buildings, a bridge), then the one moving pieces and the set less; the right side at
// the node on a tie.
SetPlan planCheckpointSet(const RoadSpot& road, double z, const std::vector<SetPiece>& layout,
                          const std::vector<PieceShape>& shapes, const std::vector<Footprint>& obstacles,
                          const std::vector<Vec2>& guardSpots, double layoutHalfWidth,
                          const GroundMap* ground = nullptr);

}  // namespace dplc
