#pragma once
// A checkpoint laid where the way really has to be closed, chosen from many candidate layouts.
//
// The lines to close come from the game's own navmesh (chokes.json, tools/esm/chokes.py): the
// narrowest cuts between the enemy side of a node and ours. Walls, wrecks and buildings are
// already holes in the navmesh, so a cut is only the open gaps; the post fills those and uses
// what stands there. Barriers are laid in runs the way the game's own are (style.json,
// tools/esm/style.py): their spacing, sideways stagger, small turns and run lengths, and short
// runs overlapping where a line breaks, so the line stays closed but does not look ruled.
// The gate stays open on the road; the watch posts stand behind the line where they see the
// approach; the men's camp behind them. Every candidate (each cut near the post, a line across
// the road, a ring round the post in the open, each with a few variations) is laid out and
// scored; the best wins. The same node and seed give the same post.

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "dplc/camp.hpp"
#include "dplc/placement.hpp"

namespace dplc {

struct ConfigReport;

// One straightened run of navmesh openings: the line between its ends (each touching a hole:
// a wall, a wreck, the water) and the open width it closes.
struct ChokeSpan {
    Vec2 a, b;
    double za = 0.0, zb = 0.0;
    double width = 0.0;
};

// A cut across a node's ground: the enemy side toward axis (game degrees; the same cut serves
// axis + 180), found within a disc of radius r. width < 0: open ground with no cut. A road's
// cut (road: the node at its other end) closes that road only, the enemy coming in along it:
// its axis is the way the road leaves, one way.
struct ChokeCut {
    double axis = 0.0, r = 0.0, width = 0.0;
    std::string road;
    std::vector<ChokeSpan> spans;
};

struct NodeChokes {
    Vec2 pos;
    double z = 0.0;
    int triangles = 0;
    std::vector<ChokeCut> cuts;
};

struct ChokeLibrary {
    std::unordered_map<std::string, NodeChokes> nodes;
    const NodeChokes* find(std::string_view id) const;
    bool empty() const { return nodes.empty(); }
};

// How the game lays one family of barriers (style.json).
struct BarrierStyle {
    std::string family;
    double pitch = 1.0, pitchLo = 0.9, pitchHi = 1.1;  // centre spacing / piece length
    double stagger = 0.15, staggerHi = 0.6;             // sideways step / piece width
    double jitter = 6.0, jitterHi = 20.0;               // degrees between neighbours
    int runMedian = 2, runP90 = 4, runMax = 6;          // pieces per run
    double gapMedian = 140.0;
};

struct StyleLibrary {
    std::unordered_map<std::string, BarrierStyle> families;
    std::unordered_map<std::uint32_t, std::string> familyOf;  // form -> family
    std::unordered_map<std::string, std::vector<std::uint32_t>> formsOf;  // family -> forms, most used first
    // Each faction's own look (style.json "factions", 2026-12-04): the share of each family
    // among the barriers Bethesda stood round that faction's people.
    std::unordered_map<std::string, std::unordered_map<std::string, double>> factions;
    // A faction's share of a family; -1 when the faction has no measured look (then any).
    double share(const std::string& faction, const std::string& family) const;
    // The style of a form's family, else a plain default.
    BarrierStyle forForm(std::uint32_t form) const;
    bool empty() const { return families.empty(); }
};

bool loadChokes(const std::string& jsonText, ChokeLibrary& out, ConfigReport& report);
bool loadStyle(const std::string& jsonText, StyleLibrary& out, ConfigReport& report);

// What stands round posts and held sectors, read the way a soldier would (features.json,
// tools/esm/site_features.py).
enum class WallMaterial : std::uint8_t { Other = 0, Wood, Brick, Concrete, Metal, Junk };

struct SiteWall {
    Footprint shape;           // seen from above, with its height
    Vec2 origin;               // the reference's own position and turn (a template's frame)
    double z = 0.0, rot = 0.0;
    std::uint32_t base = 0;
    WallMaterial material = WallMaterial::Other;
    bool ruined = false;
};

// A board or sheet Bethesda nailed on a wall model, in that wall's own frame.
struct RepairPiece {
    std::uint32_t form = 0;
    double dx = 0.0, dy = 0.0, dz = 0.0, yaw = 0.0, scale = 1.0;
    double angleX = 0.0, angleY = 0.0;  // the game's own X and Y angles (a board stood up, leaning)
};

struct SiteFeatures {
    std::vector<SiteWall> walls;
    std::vector<Footprint> streets;
    std::vector<Footprint> decks;  // a wreck's floor over the water (zMax: its top)
    std::unordered_map<std::uint32_t, std::vector<std::vector<RepairPiece>>> templates;  // wall base -> examples
    std::unordered_map<std::uint32_t, PieceShape> shapes;   // every form named here
    std::vector<std::uint32_t> palette, paletteBroken;      // the boards a wood line is built of
    bool empty() const { return walls.empty() && streets.empty() && decks.empty(); }
    std::vector<const SiteWall*> wallsNear(Vec2 p, double r) const;
    std::vector<Footprint> wallShapesNear(Vec2 p, double r) const;
    std::vector<Footprint> streetsNear(Vec2 p, double r) const;
    std::vector<Footprint> decksNear(Vec2 p, double r) const;
    PieceShape shapeOf(std::uint32_t form) const;
    void index();

private:
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> wallIdx_;
};

bool loadFeatures(const std::string& jsonText, SiteFeatures& out, ConfigReport& report);

// A wreck's hull: an obstacle covering three or more of the decks' patches is the floor men
// stand on, not a wall (world.bin knows the wreck only as a box).
void dropHulls(std::vector<Footprint>& obstacles, const std::vector<Footprint>& decks);

struct SearchTerm {
    std::string name;
    double value = 0.0;
};

// What the search tried and why the winner won (for pictures and the log).
struct SearchReport {
    int candidates = 0;
    std::string mode;            // "cut", "road line", "ring"
    double score = 0.0;
    double lineLength = 0.0;     // the line laid (gate left out)
    double closed = 0.0;         // share of it filled by pieces or standing walls
    int linePieces = 0;
    int boards = 0;              // line pieces built of boards (between wood or junk walls)
    int repairs = 0;             // boards nailed on ruined walls
    ChokeCut chosen;             // the cut used (mode "cut")
    std::vector<ChokeSpan> lines;  // the lines laid, whatever the mode
    std::vector<SearchTerm> terms;
    std::vector<SearchTerm> ranking;  // the best layouts tried: mode and line, score
};

struct SearchOrder {
    PostOrder post;                    // the tier's pieces, road spot, gate, seed...
    const NodeChokes* chokes = nullptr;
    const StyleLibrary* style = nullptr;
    // The walls round the post (their material: a line between wood or junk walls is built of
    // boards, not sandbags; ruined ones are patched as Bethesda patched that model) and the
    // streets; none: as before.
    const SiteFeatures* features = nullptr;
    int repairBudget = 8;              // boards nailed on ruined walls near the post
    // The bounds of forms not in the tier (the wood and junk walls a line may be built of).
    std::function<PieceShape(std::uint32_t)> shapeOf;
    // Balance::pieceTiltSignX/Y: a board's own angles go to the game unchanged.
    double tiltSignX = 1.0, tiltSignY = 1.0;
    int lineBudget = 24;               // barrier and block pieces the line may use (repeats of the tier's)
    int variations = 4;                // seeds tried per candidate line
};

// The best of the candidate layouts. pieces[i] is the tier's piece i; the line's repeats of
// its barrier and block forms come after (pieceForms names each).
PostPlan planPostSearch(const GroundMap& ground, const std::vector<Footprint>& obstacles,
                        const std::vector<RoadSegment>& roads, const SearchOrder& order,
                        const std::vector<Footprint>& yards = {}, SearchReport* report = nullptr);

// A checkpoint's guard hut (guard_hut.cpp): the workshop's shack pieces on their 256 grid,
// three walls and a roof open toward the road (the back a real wall where one stands there),
// a table with a lamp, a bedroll, our banner outside.
struct HutKit {
    std::uint32_t floor = 0, wall = 0, roof = 0, table = 0, lamp = 0, bed = 0, banner = 0;
};
HutKit hutKitFor(int tier, bool ours);
struct HutReport {
    bool ok = false;
    Vec2 center;
    double facing = 0.0;
    bool backWall = false;
    int tentsDropped = 0;
    std::string why;
};
// Adds the hut's pieces after the plan's (pieceForms names them) on level clear ground off the
// road near the gate, behind the line; the post's tents are then left out (the men sleep in
// it). False: no room (the plan unchanged).
bool addGuardHut(PostPlan& plan, const GroundMap& ground, const std::vector<Footprint>& obstacles,
                 const std::vector<RoadSegment>& roads, const PostOrder& order, const HutKit& kit,
                 const std::function<PieceShape(std::uint32_t)>& shapeOf, HutReport* report = nullptr);

// Lay barrier runs along a line from a to b (exposed for tests): pieces turned along the line,
// spaced by the style, runs broken by a sideways step with an overlap so no gap opens; a piece
// that would stand in a tall obstacle is left out (the obstacle closes that bit). Returns the
// pieces placed and the length of line they (and the obstacles) close.
struct LaidPiece {
    std::uint32_t form = 0;
    CampRole role = CampRole::Barrier;
    PlannedPiece at;
    PieceShape shape;
};
double layRuns(const GroundMap* ground, Vec2 a, Vec2 b, double za, double zb, double enemyHeading,
               const CampItem& item, const BarrierStyle& style, std::uint64_t seed,
               const std::vector<Footprint>& obstacles, int maxPieces, std::vector<LaidPiece>& out);

}  // namespace dplc
