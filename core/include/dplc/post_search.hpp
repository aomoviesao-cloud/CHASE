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
    // The style of a form's family, else a plain default.
    BarrierStyle forForm(std::uint32_t form) const;
    bool empty() const { return families.empty(); }
};

bool loadChokes(const std::string& jsonText, ChokeLibrary& out, ConfigReport& report);
bool loadStyle(const std::string& jsonText, StyleLibrary& out, ConfigReport& report);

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
    ChokeCut chosen;             // the cut used (mode "cut")
    std::vector<ChokeSpan> lines;  // the lines laid, whatever the mode
    std::vector<SearchTerm> terms;
    std::vector<SearchTerm> ranking;  // the best layouts tried: mode and line, score
};

struct SearchOrder {
    PostOrder post;                    // the tier's pieces, road spot, gate, seed...
    const NodeChokes* chokes = nullptr;
    const StyleLibrary* style = nullptr;
    int lineBudget = 24;               // barrier and block pieces the line may use (repeats of the tier's)
    int variations = 4;                // seeds tried per candidate line
};

// The best of the candidate layouts. pieces[i] is the tier's piece i; the line's repeats of
// its barrier and block forms come after (pieceForms names each).
PostPlan planPostSearch(const GroundMap& ground, const std::vector<Footprint>& obstacles,
                        const std::vector<RoadSegment>& roads, const SearchOrder& order,
                        const std::vector<Footprint>& yards = {}, SearchReport* report = nullptr);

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
