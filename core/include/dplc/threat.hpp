#pragma once
// Threat on each road segment: hostile influence zones minus checkpoint cover.

#include <string>
#include <span>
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
    std::string location;    // optional "Plugin.esm|0xID" LCTN naming it when it has no lair node
    std::string name;        // optional display name, same case (else the lair's name, else id)
    // Optional "Plugin.esm" or "Plugin.esm|0xID": the sector is left out while that
    // plugin (or record) is loaded: another mod owns the place. Gunners Plaza with
    // Sim Settlements 2 Chapter 2+ (SS2_XPAC_Chapter2.esm).
    std::string skipWith;
    bool skipped = false;    // runtime, derived from skipWith each load: as if absent
    // How the player clearing it is seen (no man's land): by its lair node, else by its
    // Location's cleared flag; "clear": "area" (big places the game never marks cleared)
    // when no hostile of its faction is left around the centre; "none": never.
    bool clearByArea = false;
    bool clearNever = false;
    bool noFlank = false;    // "flank": false: no room to go round (island, wreck, tunnel, alley)
    bool home = false;       // "home": true: the faction's own seat (CIT for the Institute): gone at once when it falls
    double modifier = 1.0;   // runtime: lowered when lairs are cleared, saved
    double activity = 1.0;   // runtime, derived: quest factions are only active while
                             // hostile (1) or a remnant (fading); 0 otherwise

    // War layer (runtime, saved).
    bool playerHeld = false;     // taken by the player; `faction` wants it back
    double garrison = 0.0;       // player soldiers stationed here
    GameHours assaultGarrisonUntil = 0.0;  // automatic withdrawals wait after capture
    GameHours strayUntil = 0.0;  // routed: stragglers raise the threat until then
    bool underAttack = false;
    bool playerDefending = false;  // the player came; the 3D fight decides
    GameHours attackDeadline = 0.0;
    GameHours warnAt = 0.0;         // unseen attack: the word comes then (0: given, v29)
    double attackPower = 0.0;
    std::uint8_t defensePlan = 0;   // BattlePlan the garrison uses (round 5)
    double suppression = 0.0;       // a raid on this enemy sector: strength x (1 - this)
    GameHours suppressedUntil = 0.0;
    bool sweepPending = false;      // taken by an ordered assault, the player not yet there
    // No man's land (v22): the player cleared its lair himself; nobody holds it until
    // our men walk in (no fight) or the game respawns the old owner there.
    bool vacant = false;
    bool guests = false;         // another mod's friendly people live there now (runtime)
    bool heldElsewhere = false;  // ours because the player holds it in another mod's war (v46)
    GameHours roamAt = 0.0;         // roaming factions (deathclaws): next move (v15, with the centre)
};

struct Checkpoint {
    CheckpointId id = 0;
    NodeIndex node = kInvalidNode;
    double strength = 1.0;   // 0..1, scales Balance::checkpointCover
    double troops = 0.0;     // soldiers posted there (round 5)
    bool automatic = false;  // built by C.H.A.S.E. (automatic checkpoints), saved v11
    GameHours quietSince = -1.0;  // automatic: its roads quiet since then, -1 = not quiet
    bool mothballed = false;  // automatic, roads quiet: the post stands, nobody mans it (v12)
    bool building = false;    // the construction convoy arrived; ready at readyAt (v13)
    GameHours readyAt = 0.0;
    // Owner (v14): "" = ours (ThreatMap::checkpoints), else an enemy faction's post
    // (ThreatMap::enemyPosts), fed by its sector `zone` (index into zones, -1 none).
    std::string faction;
    int zone = -1;
    // Taken from them by the player (v36): ours but empty until our men walk in (menAt);
    // lostTo had it; at retakeAt, if nobody of ours is there yet, they (or the nearest other
    // side) take it back.
    bool unclaimed = false;
    std::string lostTo;
    GameHours retakeAt = 0.0;
    GameHours menAt = 0.0;   // our men sent there arrive then (0: none sent)
    double menComing = 0.0;
    // Runtime (set by the sim before each rebuild, not saved): an enemy post that takes a
    // toll now adds no ambush danger to its road; it takes its cut instead (2026-12-04).
    bool tolling = false;
    // Only a finished, manned post covers roads, warns, relays, spots and gets raided.
    bool manned() const { return !mothballed && !building && !unclaimed; }
};

// Dynamic outdoor native hazard point (from active sites.json outdoor people).
struct HazardPoint {
    Vec2 pos;
    double strength = 0.0;
    double radius = 1800.0;
    std::string faction;
    int site = -1;
};

// Active external cover source (e.g. YAWA2 Foothold camps).
struct CoverSource {
    Vec2 pos;
    double reach = 3000.0;
    double cover = 0.5;
};

// Result of sampling a point: how dangerous and who is responsible.
struct ThreatSample {
    double value = 0.0;          // 0..5 after cover
    int zoneIndex = -1;          // dominant zone, -1 if none
    double raw = 0.0;            // 0..5 before checkpoint cover
    std::string faction;         // dominant faction (zone, outdoor hazard, or enemy post)
};

class ThreatMap {
public:
    ThreatMap(const RoadGraph& graph, const Balance& balance) : graph_(graph), balance_(balance) {}

    std::vector<InfluenceZone>& zones() { return zones_; }
    const std::vector<InfluenceZone>& zones() const { return zones_; }
    std::vector<Checkpoint>& checkpoints() { return checkpoints_; }
    const std::vector<Checkpoint>& checkpoints() const { return checkpoints_; }
    std::vector<HazardPoint>& hazards() { return hazards_; }
    const std::vector<HazardPoint>& hazards() const { return hazards_; }
    std::vector<CoverSource>& coverSources() { return coverSources_; }
    const std::vector<CoverSource>& coverSources() const { return coverSources_; }
    // Enemy factions' posts: they add threat to the roads near them (no cover).
    std::vector<Checkpoint>& enemyPosts() { return enemyPosts_; }
    const std::vector<Checkpoint>& enemyPosts() const { return enemyPosts_; }
    // An enemy post at this node, or nullptr.
    const Checkpoint* enemyPostAt(NodeIndex n) const {
        for (const auto& p : enemyPosts_)
            if (p.node == n) return &p;
        return nullptr;
    }

    // Call after zones or checkpoints change. Cheap: O(edges * (zones + checkpoints)).
    void rebuild();

    ThreatSample samplePoint(Vec2 p, std::span<const std::uint8_t> visibleSectors = {},
                             std::span<const std::uint8_t> visibleSites = {},
                             std::span<const std::uint8_t> visibleNodes = {}) const;
    double edgeThreat(EdgeIndex e) const { return edgeThreat_.at(e).value; }
    const ThreatSample& edgeSample(EdgeIndex e) const { return edgeThreat_.at(e); }
    // Integer C.H.A.S.E. Threat Index shown to the player.
    int edgeIndex(EdgeIndex e) const;
    // The same before checkpoint cover: is the road quiet, or only guarded?
    int rawEdgeIndex(EdgeIndex e) const;

    // Influence falloff: full strength inside half the radius, linear to zero at the edge.
    static double falloff(double dist, double radius);

private:
    double coverAt(Vec2 p) const;

    const RoadGraph& graph_;
    const Balance& balance_;
    std::vector<InfluenceZone> zones_;
    std::vector<Checkpoint> checkpoints_;
    std::vector<Checkpoint> enemyPosts_;
    std::vector<HazardPoint> hazards_;
    std::vector<CoverSource> coverSources_;
    std::vector<ThreatSample> edgeThreat_;
};

}  // namespace dplc
