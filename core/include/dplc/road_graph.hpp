#pragma once
// The physical road network: junctions, bridges, settlements, lairs and the roads
// between them. Caravans only ever move along these edges.

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "dplc/types.hpp"

namespace dplc {

struct RoadNode {
    std::string id;       // stable id used in data files and saves
    std::string name;     // display name for the terminal
    NodeKind kind = NodeKind::Junction;
    Vec2 pos;
    double z = 0.0;       // height, only used by the game layer for markers
    std::string form;     // optional "Plugin.esm|0xFORMID" for the game layer
    std::string faction;  // for lairs: owning hostile faction id
    std::string location; // "Plugin.esm|0xFORMID" of the LCTN: settlement menu names, lair clearing
    std::string zone;     // lairs: zones.json id of the zone they feed (optional)
    double heading = -1.0; // road direction here in game degrees (0 north, 90 east), logged
                           // in game with Debug.Mark; < 0 = take it from the most dangerous road
    bool roadside = false; // added in play on a road (addRoadside), saved with the simulation
    Biome biome = Biome::Rural;  // environment kit ("rural", "highway", "urban")
};

struct RoadPoint {
    Vec2 pos;
    double z = 0.0;
};

struct RoadEdge {
    NodeIndex a = kInvalidNode;
    NodeIndex b = kInvalidNode;
    RoadKind road = RoadKind::Street;
    double length = 0.0;  // world units
    bool split = false;   // replaced by two segments through an addRoadside node
    EdgeIndex splitOf = kInvalidEdge;  // original edge split when this edge was added

    std::vector<RoadPoint> path;
    std::vector<double> offsets;  // fractions of the physical path, independent of simulation time
    std::string walkReason;
    bool verified = false;
    bool blocked = false;

    NodeIndex other(NodeIndex n) const { return n == a ? b : a; }
};

// One hop of a route: which edge, traversed from which node.
struct RouteStep {
    EdgeIndex edge = kInvalidEdge;
    NodeIndex from = kInvalidNode;
    NodeIndex to = kInvalidNode;
};

// A road as it runs on the map (road_paths.json, tools/map/road_paths.py): the points
// from node a to node b, world units. The graph itself keeps the straight line.
struct RoadPath {
    std::string a, b;
    std::vector<Vec2> points;
    std::vector<double> heights;
    std::string reason;
    bool verified = false;
};

// Roads walked one after the other, as one line. Where a road ends at its node and the next
// one doubles back from it (a node is a map marker, often off the road: in front of a building,
// at a bridge's end), the corner is cut: the walk turns from the first road straight onto the
// next where the two come within maxShortcut of each other, within lookAround of the node,
// when that saves more than minSaving of walking.
std::vector<RoadPoint> joinRoadLegs(const std::vector<std::vector<RoadPoint>>& legs, double maxShortcut = 450.0,
                                    double lookAround = 1500.0, double minSaving = 150.0);

struct Route {
    std::vector<RouteStep> steps;
    double totalLength = 0.0;
    double cost = 0.0;
    std::string detourReason;
    bool empty() const { return steps.empty(); }
};

class RoadGraph {
public:
    NodeIndex addNode(RoadNode node);
    // Returns kInvalidEdge if either node id is unknown or the edge is a self-loop.
    // length <= 0 means "use the straight-line distance between the nodes".
    EdgeIndex addEdge(const std::string& aId, const std::string& bId, RoadKind road,
                      double length = 0.0);

    std::size_t nodeCount() const { return nodes_.size(); }
    std::size_t edgeCount() const { return edges_.size(); }
    const RoadNode& node(NodeIndex i) const { return nodes_.at(i); }
    const RoadEdge& edge(EdgeIndex i) const { return edges_.at(i); }
    const std::vector<EdgeIndex>& edgesAt(NodeIndex n) const { return adjacency_.at(n); }

    // Ids match ignoring ASCII case (see sameId).
    NodeIndex find(const std::string& id) const;

    // Position along an edge, t in [0,1] measured from `from`.
    Vec2 pointOnEdge(EdgeIndex e, NodeIndex from, double t) const;
    RoadPoint roadPoint(EdgeIndex e, NodeIndex from, double t) const;
    void setPath(const RoadPath& path);
    std::vector<RoadPoint> remainingPath(EdgeIndex e, NodeIndex from, double t) const;

    // A* search. edgeCost(edge, hoursToTraverse) returns the cost of using that
    // edge; it must be >= hoursToTraverse for the heuristic to stay admissible.
    // `speedForRoad` returns world units per game hour for a road kind.
    using EdgeCostFn = std::function<double(EdgeIndex, double hours)>;
    using SpeedFn = std::function<double(RoadKind)>;
    std::optional<Route> findRoute(NodeIndex start, NodeIndex goal, const SpeedFn& speedForRoad,
                                   const EdgeCostFn& edgeCost, bool allowBlocked = false) const;

    // Nodes whose removal disconnects part of the network (true chokepoints).
    std::vector<NodeIndex> articulationPoints() const;

    // Nearest node of a given kind (and optionally faction) to a point.
    NodeIndex nearestNode(Vec2 p, std::optional<NodeKind> kind = std::nullopt,
                          const std::string& faction = {}) const;

    // Settlements a convoy from `origin` can be sent to, in file order (every
    // settlement but the origin). The crate's destination menu lists these.
    std::vector<NodeIndex> destinationsFrom(NodeIndex origin) const;

    // Posts anywhere on a road. The road nearest to p
    // within maxDist (its edge, and p projected onto it in *at), kInvalidEdge if none.
    EdgeIndex nearestEdge(Vec2 p, double maxDist, Vec2* at = nullptr, double* along = nullptr) const;
    // Adds a node on that road at the projected point, joined to both ends of the
    // edge (the edge itself stays, so indices never shift). kInvalidNode if no road
    // is within maxDist or the id is taken.
    NodeIndex addRoadside(Vec2 p, const std::string& id, const std::string& name, double maxDist);
    // Drops nodes and edges added after the first `nodes` / `edges` (a load starts
    // again from the network in roads.json).
    void truncate(std::size_t nodes, std::size_t edges);

private:
    std::vector<RoadNode> nodes_;
    std::vector<RoadEdge> edges_;
    std::vector<std::vector<EdgeIndex>> adjacency_;
    std::unordered_map<std::string, NodeIndex> byId_;  // keyed by idKey()
};

// Node and zone ids are matched ignoring ASCII case. Papyrus strings are
// case-insensitive, so "sanctuary" from a script can arrive as "Sanctuary".
std::string idKey(std::string_view id);
bool sameId(std::string_view a, std::string_view b);

}  // namespace dplc
