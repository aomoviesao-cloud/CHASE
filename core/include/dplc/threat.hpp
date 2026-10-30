#pragma once
// Threat on each road segment: hostile influence zones minus checkpoint cover.

#include <string>
#include <vector>

#include "dplc/balance.hpp"
#include "dplc/road_graph.hpp"

namespace dplc {

struct InfluenceZone {
    std::string id;
    std::string faction;     // "raiders", "gunners", "supermutants", ...
    Vec2 center;
    double radius = 8192.0;
    double strength = 3.0;   // 0..5 at full influence
    double modifier = 1.0;   // runtime: lowered when lairs are cleared, saved
    GameHours clearedUntil = 0.0;  // runtime, saved: modifier returns to 1.0 then (0 = never)
};

struct Checkpoint {
    CheckpointId id = 0;
    NodeIndex node = kInvalidNode;
    double strength = 1.0;   // 0..1, scales Balance::checkpointCover
};

// Result of sampling a point: how dangerous and who is responsible.
struct ThreatSample {
    double value = 0.0;          // 0..5 after cover
    int zoneIndex = -1;          // dominant zone, -1 if none
};

class ThreatMap {
public:
    ThreatMap(const RoadGraph& graph, const Balance& balance) : graph_(graph), balance_(balance) {}

    std::vector<InfluenceZone>& zones() { return zones_; }
    const std::vector<InfluenceZone>& zones() const { return zones_; }
    std::vector<Checkpoint>& checkpoints() { return checkpoints_; }
    const std::vector<Checkpoint>& checkpoints() const { return checkpoints_; }

    // Call after zones or checkpoints change. Cheap: O(edges * (zones + checkpoints)).
    void rebuild();

    ThreatSample samplePoint(Vec2 p) const;
    double edgeThreat(EdgeIndex e) const { return edgeThreat_.at(e).value; }
    const ThreatSample& edgeSample(EdgeIndex e) const { return edgeThreat_.at(e); }
    // Integer C.H.A.S.E. Threat Index shown to the player.
    int edgeIndex(EdgeIndex e) const;

    // Influence falloff: full strength inside half the radius, linear to zero at the edge.
    static double falloff(double dist, double radius);

private:
    double coverAt(Vec2 p) const;

    const RoadGraph& graph_;
    const Balance& balance_;
    std::vector<InfluenceZone> zones_;
    std::vector<Checkpoint> checkpoints_;
    std::vector<ThreatSample> edgeThreat_;
};

}  // namespace dplc
