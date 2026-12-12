// War map, orders, and HUD color Papyrus natives for DPLC:Plugin.

#include "papyrus_internal.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dplc::plugin {

namespace {

std::vector<Vec2> SimplifyRoadLine(const std::vector<Vec2>& path) {
    if (path.size() < 3) return path;
    std::vector<Vec2> out{path.front()};
    const double tolerance = 200.0;  // about two pixels of the map at full size
    std::size_t first = 0;
    while (first + 1 < path.size()) {
        std::size_t last = first + 1;
        for (; last + 1 < path.size(); ++last) {
            const Vec2 a = path[first], b = path[last + 1];
            const double dx = b.x - a.x, dy = b.y - a.y;
            const double squared = dx * dx + dy * dy;
            bool fits = squared > 0.0;
            for (std::size_t k = first + 1; fits && k <= last; ++k) {
                const Vec2 p = path[k];
                const double t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / squared, 0.0, 1.0);
                fits = distance(p, lerp(a, b, t)) <= tolerance;
            }
            if (!fits) break;
        }
        out.push_back(path[last]);
        first = last;
    }
    return out;
}

std::string ConvoyRoadLine(const RoadGraph& graph, const Caravan& convoy) {
    std::vector<std::vector<RoadPoint>> legs;
    for (std::size_t i = convoy.stepIndex; i < convoy.route.steps.size(); ++i) {
        const auto& step = convoy.route.steps[i];
        const auto& edge = graph.edge(step.edge);
        if (edge.blocked || edge.path.empty()) return {};
        const double progress = i == convoy.stepIndex ? convoy.progress / edge.length : 0.0;
        legs.push_back(graph.remainingPath(step.edge, step.from, progress));
    }
    // corners cut where a road doubles back from its node, as the men walk it (joinRoadLegs)
    std::vector<Vec2> points;
    for (const auto& point : joinRoadLegs(legs)) {
        if (points.empty() || distance(points.back(), point.pos) > 0.001) points.push_back(point.pos);
    }
    std::string out;
    for (const auto& point : SimplifyRoadLine(points)) {
        if (!out.empty()) out += ',';
        out += Num(point.x) + "," + Num(point.y);
    }
    return out;
}

struct MapItem {
    std::string line;
    std::string info;
    std::string action;
};

struct MapStateStamp {
    double simHour = -1.0;
    std::size_t battleCount = 0;
    std::size_t caravanCount = 0;
    std::size_t checkpointCount = 0;
    std::size_t enemyPostCount = 0;
    std::int32_t occupiedCount = -1;
    double manpower = -1.0;
    std::uint64_t detailHash = 0;
    std::uint64_t knowledgeRevision = 0;

    bool operator==(const MapStateStamp&) const = default;
};

constexpr std::size_t kSitesPerLine = 25;
constexpr std::size_t kLinesPerString = 30;
constexpr std::size_t kMostStrings = 100;

// Cached map layers 0..4 (guarded by Runtime::Get().Mutex()).
std::array<std::vector<MapItem>, 5> g_mapCache;
bool g_mapDirty = true;
// The province grid the window was last given, and the one before it (MapProvincesBefore).
std::vector<std::string> g_provShown;
std::vector<std::string> g_provBefore;
std::array<bool, 5> g_mapLayerValid{};
MapStateStamp g_mapStamp{};

void HashCombine(std::uint64_t& a_seed, std::uint64_t a_value) {
    a_seed ^= a_value + 0x9e3779b97f4a7c15ULL + (a_seed << 6U) + (a_seed >> 2U);
}

void HashDouble(std::uint64_t& a_seed, double a_value) {
    const double normalized = (a_value == 0.0) ? 0.0 : a_value;
    HashCombine(a_seed, std::bit_cast<std::uint64_t>(normalized));
}

void HashString(std::uint64_t& a_seed, const std::string& a_s) {
    HashCombine(a_seed, a_s.size());
    for (unsigned char c : a_s) {
        HashCombine(a_seed, static_cast<std::uint64_t>(c));
    }
}

LogisticsSim::OrderKind OrderKindOf(std::int32_t a_kind) {
    using K = LogisticsSim::OrderKind;
    switch (a_kind) {
        case 1: return K::Raid;
        case 2: return K::Liberation;
        case 3: return K::Post;
        case 4: return K::Diversion;
        default: return K::Assault;
    }
}

const char* OrderKindName(std::uint8_t a_kind) {
    switch (a_kind) {
        case 1: return "Raid";
        case 2: return "Liberation";
        case 3: return "Attack post";
        case 4: return "Feint";
        default: return "Assault";
    }
}

BattlePlan PlanOf(std::int32_t a_plan) {
    return a_plan >= 0 && static_cast<std::size_t>(a_plan) < kBattlePlanCount
               ? static_cast<BattlePlan>(a_plan)
               : BattlePlan::Frontal;
}

MapStateStamp ComputeMapStateStamp(const LogisticsSim& a_sim) {
    MapStateStamp stamp;
    stamp.knowledgeRevision = a_sim.knowledgeRevision();
    stamp.simHour = a_sim.now() == 0.0 ? 0.0 : a_sim.now();
    stamp.battleCount = a_sim.battles().size();
    stamp.caravanCount = a_sim.caravans().size();
    stamp.checkpointCount = a_sim.threat().checkpoints().size();
    stamp.enemyPostCount = a_sim.threat().enemyPosts().size();
    stamp.occupiedCount = static_cast<std::int32_t>(a_sim.occupiedCount());
    stamp.manpower = a_sim.manpower() == 0.0 ? 0.0 : a_sim.manpower();

    std::uint64_t h = 0;
    HashDouble(h, a_sim.synths());
    HashCombine(h, a_sim.ownedSettlements().size());
    for (const NodeIndex n : a_sim.ownedSettlements()) {
        HashCombine(h, n);
    }

    const auto& zones = a_sim.threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        const double cutDays = a_sim.encircledDays(zi);
        const std::uint64_t flags = (z.skipped ? 1ULL : 0ULL) | (z.playerHeld ? 2ULL : 0ULL) |
                                    (z.vacant ? 4ULL : 0ULL) | (z.underAttack ? 8ULL : 0ULL) |
                                    (z.sweepPending ? 16ULL : 0ULL) | (cutDays > 0.0 ? 32ULL : 0ULL);
        HashCombine(h, flags);
        HashDouble(h, z.garrison);
        HashDouble(h, z.strength);
        HashDouble(h, z.modifier);
        HashDouble(h, z.activity);
        HashDouble(h, z.suppression);
        HashDouble(h, z.center.x);
        HashDouble(h, z.center.y);
        HashDouble(h, a_sim.prisonersAt(zi));
        HashDouble(h, a_sim.captivesIn(zi));
        if (cutDays > 0.0) {
            HashCombine(h, static_cast<std::uint64_t>(static_cast<int>(cutDays)));
        }
    }

    for (const auto& s : a_sim.settlements()) {
        HashCombine(h, s.node);
        HashCombine(h, (s.occupied ? 1ULL : 0ULL) | (s.underAttack ? 2ULL : 0ULL));
        HashDouble(h, s.garrison);
        HashDouble(h, s.occupiers);
        HashDouble(h, s.defenseRating);
        HashDouble(h, s.settlers);
        HashString(h, s.attacker);
    }

    for (const auto& b : a_sim.battles()) {
        HashCombine(h, b.id);
        HashCombine(h, static_cast<std::uint64_t>(b.outcome));
        HashCombine(h, static_cast<std::uint64_t>(b.plan));
        HashCombine(h, static_cast<std::uint64_t>(b.round));
        HashCombine(h, (b.in3D ? 1ULL : 0ULL) | (b.teleported ? 2ULL : 0ULL));
        HashDouble(h, b.minutemen);
        HashDouble(h, b.synths);
        HashDouble(h, b.enemy);
        HashDouble(h, b.morale);
        HashString(h, b.note);
    }

    for (const auto& c : a_sim.caravans()) {
        HashCombine(h, c.id);
        HashCombine(h, static_cast<std::uint64_t>(c.state));
        HashCombine(h, c.stepIndex);
        HashDouble(h, c.progress);
        HashDouble(h, c.escortTroops);
        HashDouble(h, c.escortSynths);
        HashCombine(h, (c.march ? 1ULL : 0ULL) | (c.build ? 2ULL : 0ULL) | (c.ammoRun ? 4ULL : 0ULL));
        HashDouble(h, c.ammoShells);
        HashString(h, c.attackerFaction);
    }

    for (const auto& cp : a_sim.threat().checkpoints()) {
        HashCombine(h, cp.id);
        HashCombine(h, cp.node);
        HashCombine(h, (cp.mothballed ? 1ULL : 0ULL) | (cp.building ? 2ULL : 0ULL));
        HashDouble(h, cp.troops);
        HashDouble(h, cp.strength);
    }

    for (const auto& cp : a_sim.threat().enemyPosts()) {
        HashCombine(h, cp.id);
        HashCombine(h, cp.node);
        HashCombine(h, (cp.mothballed ? 1ULL : 0ULL) | (cp.building ? 2ULL : 0ULL));
        HashDouble(h, cp.troops);
        HashDouble(h, cp.strength);
        HashString(h, cp.faction);
    }

    std::size_t seenReliefCount = 0;
    for (const auto& r : a_sim.activeEnemyReliefs()) {
        if (!r.seen) continue;
        ++seenReliefCount;
        HashCombine(h, r.battle);
        HashCombine(h, static_cast<std::uint64_t>(r.fromZone));
        HashCombine(h, static_cast<std::uint64_t>(r.targetZone));
        HashString(h, r.faction);
        HashString(h, r.fromName);
        HashDouble(h, r.troops);
        HashDouble(h, r.pos.x);
        HashDouble(h, r.pos.y);
        HashDouble(h, r.toPos.x);
        HashDouble(h, r.toPos.y);
        HashDouble(h, r.hoursLeft);
        HashCombine(h, r.airOrRelay ? 1ULL : 0ULL);
    }
    HashCombine(h, seenReliefCount);

    stamp.detailHash = h;
    return stamp;
}

std::vector<std::pair<std::size_t, PlaceKnowledge>> MapSectors(const LogisticsSim& sim) {
    std::vector<std::pair<std::size_t, PlaceKnowledge>> out;
    const auto& zones = sim.threat().zones();
    for (std::size_t i = 0; i < zones.size() && out.size() < 120; ++i) {
        const auto& z = zones[i];
        if (z.skipped || (z.activity <= 0.0 && !z.playerHeld && !z.vacant)) continue;
        auto known = sim.placeKnowledge(PlaceKind::Sector, i);
        if (known.level >= KnowledgeLevel::Heard) out.emplace_back(i, std::move(known));
    }
    return out;
}

std::string DiscoverySource(const PlaceKnowledge& known) {
    if (known.source.empty() || known.learnedAt < 0.0) return known.source;
    return known.source + " (day " + std::to_string(static_cast<int>(known.learnedAt / 24.0) + 1) + ")";
}

std::vector<MapItem> BuildMapLayer(Runtime& a_rt, int a_kind) {
    std::vector<MapItem> out;
    const auto& sim = a_rt.Sim();
    const auto& g = a_rt.Graph();
    if (a_kind == 0) {
        const auto& zones = sim.threat().zones();
        for (const auto& [i, known] : MapSectors(sim)) {
            const auto& z = zones[i];
            const int zi = static_cast<int>(i);
            const auto name = sim.zoneName(zi);
            const auto pos = sim.reportedPosition(z.center, known.level);
            const auto source = known.source.empty() ? std::string() : DiscoverySource(known) + "\n";
            if (known.level == KnowledgeLevel::Heard) {
                const auto holder = known.reportedHolder.empty() ? "?" : Title(MapSide(sim, known.reportedHolder));
                out.push_back({z.id + "|" + name + "|" + Num(pos.x) + "|" + Num(pos.y) + "|0|unknown|0|0|-1",
                               name + "\nHeard of\nHeld by: " + holder + "\n" + source + "Scout for a precise location.\n", {}});
                continue;
            }
            const bool exactIntel = known.level == KnowledgeLevel::Scouted;
            bool fighting = false;
            for (const auto& b : sim.battles()) {
                fighting |= b.zone == zi && b.outcome == BattleOutcome::Ongoing;
            }
            const bool front = sim.isFrontline(zi);
            const double cut = sim.encircledDays(zi);
            const int flags = (z.playerHeld ? 1 : 0) | (z.vacant ? 2 : 0) | (z.underAttack ? 4 : 0) |
                              (front ? 8 : 0) | (z.suppression > 0.0 ? 16 : 0) | (z.sweepPending ? 32 : 0) |
                              (fighting ? 64 : 0) | (cut > 0.0 ? 128 : 0);
            const double strength = z.strength * z.modifier * z.activity * (1.0 - z.suppression);
            const std::string side = MapSide(sim, z.faction);
            MapItem it;
            it.line = z.id + "|" + name + "|" + Num(z.center.x) + "|" + Num(z.center.y) + "|" + Num(z.radius) + "|" +
                      side + "|" + std::to_string(flags) + "|" + Dec(z.garrison) + "|" + (exactIntel ? Dec(strength) : "-1");
            it.info = name + "\n" + source;
            if (z.heldElsewhere) {
                it.info += "Held by: your settlements\nDefended by them, not by our men.\n";
            } else if (z.playerHeld) {
                it.info += "Held by: Minutemen\nGarrison: " + Num(z.garrison) + " men\nWants it back: " +
                           Title(side) + "\n";
            } else if (z.vacant) {
                it.info += "Held by: nobody\nWas: " + Title(side) + "\nOur men can walk in without a fight.\n";
                it.action = "hold|" + z.id;
            } else {
                it.info += "Held by: " + Title(side) + "\n";
                if (exactIntel) it.info += "Strength: " + Dec(strength) + " of 5\n";
                it.action = "assault|" + z.id;
            }
            if (!z.playerHeld && sim.orderTargetNode(LogisticsSim::OrderKind::Assault, z.id) == kInvalidNode)
                it.info += "March: no verified local approach\n";
            if (front) it.info += "Front: yes\n";
            if (cut > 0.0) {
                it.info += std::string(z.playerHeld ? "Cut off: no road home is ours"
                                                    : "Cut off: no help can reach them") +
                           " (day " + std::to_string(static_cast<int>(cut) + 1) + ")\n";
                if (z.playerHeld && !z.underAttack && !fighting) it.action = "breakout|" + z.id;
            }
            const int powsHere = z.playerHeld ? static_cast<int>(std::lround(sim.captivesIn(zi))) : 0;
            if (powsHere > 0) {
                it.info += "POWs held: " + std::to_string(powsHere) + "\n";
            }
            if (sim.prisonersAt(zi) >= 1.0) {
                it.info += "Our men held here: " + Num(sim.prisonersAt(zi)) + " (take it to free them)\n";
            }
            if (z.underAttack) it.info += "Under attack!\n";
            if (fighting && !z.underAttack) it.info += "Battle: under way\n";
            if (z.suppression > 0.0) it.info += "Raided: weakened for now\n";
            if (z.sweepPending) it.info += "Sweep: when you go there\n";
            out.push_back(std::move(it));
        }
    } else if (a_kind == 1) {
        const auto& owned = sim.ownedSettlements();
        for (NodeIndex n = 0; n < g.nodeCount() && out.size() < 120; ++n) {
            const auto& node = g.node(n);
            if (node.kind != NodeKind::Settlement) continue;
            const bool ours = std::find(owned.begin(), owned.end(), n) != owned.end();
            const auto known = sim.placeKnowledge(PlaceKind::Node, n);
            if (known.level == KnowledgeLevel::Unknown) continue;
            const auto pos = sim.reportedPosition(node.pos, known.level);
            const SettlementState* s = sim.settlement(node.id);
            const bool occupied = s && s->occupied;
            const bool attacked = s && s->underAttack;
            const int flags = (ours ? 1 : 0) | (occupied ? 2 : 0) | (attacked ? 4 : 0);
            const std::string attackerSide =
                (s && !s->attacker.empty()) ? MapSide(sim, s->attacker) : std::string();
            MapItem it;
            it.line = node.id + "|" + node.name + "|" + Num(pos.x) + "|" + Num(pos.y) + "|" +
                      std::to_string(flags) + "|" + Dec(s ? s->garrison : 0.0) + "|" + attackerSide;
            it.info = node.name + "\nSettlement: " + std::string(ours ? "ours" : "not ours") + "\n";
            if (occupied) {
                it.info += "Occupied by: " + Title(attackerSide) + "\nOccupiers: about " + Num(s->occupiers) + "\n";
                it.action = "liberate|" + node.id;
            }
            if (attacked) it.info += "Attack " + sim.attackOrigin(s->attackerZone, node.pos) + "\n";
            if (s && s->garrison >= 1.0) it.info += "Garrison: " + Num(s->garrison) + " men\n";
            if (s && ours) {
                it.info += "Defense: " + Num(s->defenseRating) + "\nSettlers: " + Num(s->settlers) + "\n";
            }
            out.push_back(std::move(it));
        }
    } else if (a_kind == 2) {
        for (const auto& b : sim.battles()) {
            if (b.outcome != BattleOutcome::Ongoing || out.size() >= 60) continue;
            const std::string place = sim.battlePlace(b.id);
            const NodeIndex pn = place.empty() ? kInvalidNode : g.find(place);
            const std::string name = pn != kInvalidNode
                                         ? sim.nodeDisplayName(pn)
                                         : (b.zone >= 0 ? sim.zoneName(b.zone) : std::string("the field"));
            const bool dark = sim.waitingForDark(b);
            const std::string side = MapSide(sim, b.faction);
            MapItem it;
            it.line = std::to_string(b.id) + "|" + Num(b.pos.x) + "|" + Num(b.pos.y) + "|" +
                      std::to_string(static_cast<int>(b.kind)) + "|" + Dec(b.ours()) + "|" + Dec(b.enemy) + "|" +
                      side + "|" + name + "|" + (dark ? "1" : "0");
            it.info = "Battle at " + name + "\nKind: " + BattleKindName(b.kind) + "\nAgainst: " + Title(side) +
                      "\nPlan: " + planName(b.plan) + "\nOurs: " + Num(b.ours()) + " men\n";
            if (b.synths >= 1.0) {
                it.info += "Synths: " + Num(b.synths) + "\n";
            }
            it.info += "Morale: " + Num(b.hasPeople() ? b.morale : 100.0) + "\nHour: " + std::to_string(b.round) + "\n";
            if (b.teleported) it.info += "Teleported: synth strike\n";
            if (dark) it.info += "Waiting for dark.\n";
            if (b.in3D) it.info += "You are there.\n";
            if (!b.note.empty()) it.info += b.note + "\n";
            it.action = "battle|" + std::to_string(b.id);
            out.push_back(std::move(it));
        }
    } else if (a_kind == 3) {
        for (const auto& c : sim.caravans()) {
            if (out.size() >= 60) break;
            const auto at = sim.caravanPosition(c.id);
            if (!at || c.destination >= g.nodeCount()) continue;
            const auto& dest = g.node(c.destination);
            const int targetZone = c.march ? sim.findZone(c.marchTarget) : -1;
            const bool destinationKnown = targetZone >= 0
                ? sim.placeKnowledge(PlaceKind::Sector, targetZone).level >= KnowledgeLevel::Found
                : sim.placeKnowledge(PlaceKind::Node, c.destination).level >= KnowledgeLevel::Found;
            const Vec2 shownEnd = destinationKnown ? dest.pos : *at;
            const std::string originName = sim.nodeDisplayName(c.origin);
            const int type = c.march ? 1 : c.build ? 2 : 0;
            const double totalMen = c.escortTroops + c.escortSynths;
            MapItem it;
            it.line = std::to_string(c.id) + "|" + Num(at->x) + "|" + Num(at->y) + "|" + Num(shownEnd.x) + "|" +
                      Num(shownEnd.y) + "|" + Num(totalMen) + "|" + std::to_string(type);
            if (!c.march && destinationKnown) it.line += "|" + ConvoyRoadLine(g, c);
            double left = 0.0;
            const double speedMult = std::max(0.01, sim.balance().carrier(c.carrier).speedMult);
            for (std::size_t i = c.stepIndex; i < c.route.steps.size(); ++i) {
                if (c.route.steps[i].edge >= g.edgeCount()) continue;
                const auto& e = g.edge(c.route.steps[i].edge);
                const double spd = std::max(1.0, sim.balance().speed(e.road) * speedMult);
                left += std::max(0.0, e.length - (i == c.stepIndex ? c.progress : 0.0)) / spd;
            }
            const std::string kind = c.march   ? "Army #"
                                   : c.build   ? "Construction convoy #"
                                   : c.ammoRun ? "Shell convoy #"
                                               : "Convoy #";
            std::string toName = sim.nodeDisplayName(c.destination);
            if (c.march && !c.marchTarget.empty()) {
                const int zi = sim.findZone(c.marchTarget);
                if (zi >= 0) toName = sim.zoneName(zi);
            }
            it.info = kind + std::to_string(c.id) + "\n";
            if (c.march) {
                it.info += std::string("Order: ") + OrderKindName(c.marchKind) + "\n";
            }
            it.info += "To: " + toName + "\nFrom: " + originName + "\nMen: " + Num(totalMen) + "\n";
            if (c.escortSynths >= 0.5) {
                it.info += "Synths: " + Num(c.escortSynths) + "\n";
            }
            if (c.build) {
                const auto& tiers = sim.balance().checkpointTiers;
                const std::string tierLabel =
                    c.buildTier < tiers.size() ? tiers[c.buildTier].name
                                               : ("Tier " + std::to_string(c.buildTier + 1));
                it.info += "Building: " + tierLabel + (c.buildAutomatic ? " (auto)" : "") + "\n";
            }
            if (c.ammoRun) {
                it.info += "Cargo: " + Num(c.ammoShells) + " artillery shells\n";
            }
            std::string routeNote = c.route.detourReason;
            for (std::size_t i = c.stepIndex; routeNote.empty() && i < c.route.steps.size(); ++i) {
                const auto& s = c.route.steps[i];
                const auto& edge = g.edge(s.edge);
                if (!edge.walkReason.empty())
                    routeNote = edge.walkReason + "\n" + sim.nodeDisplayName(s.from) + " to " + sim.nodeDisplayName(s.to);
            }
            if (!routeNote.empty()) it.info += "Route: " + routeNote + "\n";
            if (c.stepIndex < c.route.steps.size() && g.edge(c.route.steps[c.stepIndex].edge).blocked)
                it.info += "Waiting at a blocked crossing\n";
            else
                it.info += "Arrives in: about " + Num(std::ceil(left)) + " h\n";
            if (c.state == CaravanState::UnderAttack) {
                it.info += "UNDER ATTACK!\n";
                if (!c.attackerFaction.empty()) {
                    it.info += "Attacker: " + Title(MapSide(sim, c.attackerFaction)) + "\n";
                }
            } else if (c.state == CaravanState::Relieved) {
                it.info += "Battle: in progress\n";
            }
            out.push_back(std::move(it));
        }
        for (const auto& r : sim.activeEnemyReliefs()) {
            if (!r.seen || out.size() >= 60) continue;  // seen on the way; its origin is named only when known
            std::string targetName = "the field";
            if (r.targetZone >= 0) {
                targetName = sim.zoneName(r.targetZone);
            } else {
                const std::string place = sim.battlePlace(r.battle);
                const NodeIndex pn = place.empty() ? kInvalidNode : g.find(place);
                if (pn != kInvalidNode) targetName = sim.nodeDisplayName(pn);
            }
            const std::string fmtHours = OneDecimal(std::max(0.0, r.hoursLeft));
            MapItem it;
            it.line = std::to_string(r.battle) + "|" + Num(r.pos.x) + "|" + Num(r.pos.y) + "|" +
                      Num(r.toPos.x) + "|" + Num(r.toPos.y) + "|" + Num(r.troops) + "|1";
            it.info = "Enemy relief (" + r.faction + ")\nFrom: " + r.fromName + "\nTarget: " + targetName +
                      "\nTroops: ~" + std::to_string(static_cast<int>(r.troops)) + "\nArrives in: ~" + fmtHours +
                      " h" + (r.airOrRelay ? " (air/relay)" : " (on foot)");
            if (r.battle > 0) {
                it.action = "battle|" + std::to_string(r.battle);
            }
            out.push_back(std::move(it));
        }
    } else if (a_kind == 4) {
        auto post = [&](const Checkpoint& cp) {
            if (cp.node >= g.nodeCount() || out.size() >= 100) return;
            if (!cp.faction.empty() && sim.placeKnowledge(PlaceKind::Node, cp.node).level < KnowledgeLevel::Found) return;
            const auto& node = g.node(cp.node);
            const int flags = (cp.manned() ? 1 : 0) | (cp.building ? 2 : 0) | (cp.mothballed ? 4 : 0);
            const std::string side = cp.faction.empty() ? std::string() : MapSide(sim, cp.faction);
            MapItem it;
            it.line = node.id + "|" + node.name + "|" + Num(node.pos.x) + "|" + Num(node.pos.y) + "|" + side + "|" +
                      Dec(cp.troops) + "|" + std::to_string(flags);
            it.info = node.name + "\nPost: " + (side.empty() ? std::string("ours") : Title(side)) +
                      "\nMen: " + Num(cp.troops) + "\nState: " +
                      (cp.building ? "being built" : cp.mothballed ? "idle (roads quiet)" : "manned") + "\n";
            if (!cp.faction.empty()) {  // what it does to our convoys now (2026-12-04, by its lore)
                const PostAct act = sim.postActNow(cp);
                const Doctrine& d = sim.balance().doctrine(cp.faction);
                if (act == PostAct::Toll)
                    it.info += "Takes a toll: " + std::to_string(static_cast<int>(std::lround(d.tollShare * 100.0))) +
                               "% of a convoy's cargo; strong escorts pass\n";
                else if (act == PostAct::Rob)
                    it.info += "Stops and robs our convoys\n";
                else if (act == PostAct::Search)
                    it.info += "Searches our convoys, takes weapons\n";
            }
            if (!side.empty()) it.action = "post|" + node.id;
            out.push_back(std::move(it));
        };
        for (const auto& cp : sim.threat().checkpoints()) post(cp);
        for (const auto& cp : sim.threat().enemyPosts()) post(cp);
        for (const auto& camp : sim.footholds()) {
            if (!camp.lost() || out.size() >= 127) continue;
            MapItem it;
            const auto label = sim.campLabel(camp);
            const auto side = MapSide(sim, camp.occupier);
            it.line = camp.id + "|" + label + "|" + Num(camp.pos.x) + "|" + Num(camp.pos.y) + "|" +
                      side + "|" + Dec(camp.guards) + "|1";
            it.info = label + "\nOverrun by " + Title(side) + "\nGuards: " + Num(camp.guards);
            if (!sim.campBusy(camp)) it.action = "post|" + camp.id;
            out.push_back(std::move(it));
        }
    }
    return out;
}

// Under Runtime::Get().Mutex(). Rebuilds layer a_kind only when stale.
const std::vector<MapItem>& GetMapLayer(Runtime& a_rt, int a_kind) {
    static const std::vector<MapItem> kEmpty;
    if (a_kind < 0 || a_kind >= static_cast<int>(g_mapCache.size())) {
        return kEmpty;
    }
    const MapStateStamp stamp = ComputeMapStateStamp(a_rt.Sim());
    if (g_mapDirty || stamp != g_mapStamp) {
        g_mapStamp = stamp;
        g_mapDirty = false;
        g_mapLayerValid.fill(false);
    }
    const auto idx = static_cast<std::size_t>(a_kind);
    if (!g_mapLayerValid[idx]) {
        g_mapCache[idx] = BuildMapLayer(a_rt, a_kind);
        g_mapLayerValid[idx] = true;
    }
    return g_mapCache[idx];
}

// ---- war map natives

std::vector<RE::BSFixedString> MapData(std::monostate, std::int32_t a_kind) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& items = GetMapLayer(rt, a_kind);
    out.reserve(items.size());
    for (const auto& it : items) out.emplace_back(it.line.c_str());
    return out;
}

RE::BSFixedString MapInfo(std::monostate, std::int32_t a_kind, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& items = GetMapLayer(rt, a_kind);
    return a_index >= 0 && static_cast<std::size_t>(a_index) < items.size()
               ? RE::BSFixedString(items[static_cast<std::size_t>(a_index)].info.c_str())
               : RE::BSFixedString("");
}

std::vector<RE::BSFixedString> MapAction(std::monostate, std::int32_t a_kind, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {"", ""};
    const auto& items = GetMapLayer(rt, a_kind);
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= items.size()) return {"", ""};
    const std::string& a = items[static_cast<std::size_t>(a_index)].action;
    const auto bar = a.find('|');
    if (bar == std::string::npos) return {"", ""};
    return {a.substr(0, bar).c_str(), a.substr(bar + 1).c_str()};
}

std::vector<RE::BSFixedString> MapProvinces(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    const std::vector<std::int16_t> infl = rt.Sim().influence();
    const auto& sim = rt.Sim();
    const auto& roads = sim.ourRoadCells();
    const auto& cells = sim.provinces();
    const int side = sim.provinceSide();
    if (side <= 0 || cells.size() != static_cast<std::size_t>(side * side)) return out;
    const auto& zones = sim.threat().zones();
    std::vector<int> item(zones.size(), -1);
    int listed = 0;
    std::vector<bool> foundZone(zones.size(), false);
    for (const auto& [i, known] : MapSectors(sim)) {
        item[i] = listed++;
        foundZone[i] = known.level >= KnowledgeLevel::Found;
    }
    std::vector<std::string> factions{"minutemen"};
    auto factionIndex = [&](const std::string& name) {
        const std::string f = MapSide(sim, name);
        for (std::size_t k = 0; k < factions.size(); ++k) {
            if (factions[k] == f) return static_cast<int>(k);
        }
        factions.push_back(f);
        return static_cast<int>(factions.size() - 1);
    };
    const auto& sites = sim.sites();
    std::vector<int> siteItem(sites.size(), -1);
    std::vector<bool> foundSite(sites.size(), false);
    int listedSites = 0;
    for (std::size_t s = 0; s < sites.size(); ++s) {
        const auto level = sim.placeKnowledge(PlaceKind::Site, s).level;
        if (level >= KnowledgeLevel::Heard) siteItem[s] = listedSites++;
        foundSite[s] = level >= KnowledgeLevel::Found;
    }
    const auto& cellSites = sim.provinceSites();
    const auto& from = sim.provinceFrom();
    std::vector<std::string> rows;
    rows.reserve(static_cast<std::size_t>(side));
    for (int y = 0; y < side; ++y) {
        std::string row;
        for (int x = 0; x < side; ++x) {
            const auto cell = static_cast<std::size_t>(y * side + x);
            int owner = cells[cell];
            if (x > 0) row += ' ';
            const int sourceSite = cell < from.size() ? from[cell] : -1;
            const bool hiddenSector = owner > 0 && owner < LogisticsSim::kNativeBase &&
                                      static_cast<std::size_t>(owner - 1) < foundZone.size() && !foundZone[owner - 1];
            const bool hiddenSite = owner != 0 && sourceSite >= 0 &&
                                    static_cast<std::size_t>(sourceSite) < foundSite.size() && !foundSite[sourceSite];
            if (hiddenSector || hiddenSite) {
                row += std::to_string(factionIndex("unknown")) + ".-1.-1";
                continue;
            }
            const bool rabble = owner > 0 && owner < LogisticsSim::kNativeBase &&
                                static_cast<std::size_t>(owner - 1) < zones.size() &&
                                sim.balance().doctrine(zones[static_cast<std::size_t>(owner - 1)].faction).encircles <=
                                    0.0;
            // our quiet roads show through nobody's ground and a rabble's, not through a
            // friendly town's (seen 2026-11-22: they cut Diamond City's ground to pieces)
            const bool friendTown = owner >= LogisticsSim::kNativeBase && sim.isFriendlyNative(sim.provinceOwnerName(owner));
            if (cell < roads.size() && roads[cell] && !friendTown && (owner < 0 || owner >= LogisticsSim::kNativeBase || rabble)) {
                owner = -1;
            }
            // a place in disguise (Thicket before Pull the Plug) shows what it pretends: its
            // people's ground is nobody's on the map until it is revealed (seen 2026-11-20:
            // only its card said so, its ground stayed raider red)
            if (owner >= 0 && cell < from.size() && from[cell] >= 0 && sim.isSiteDisguised(static_cast<std::size_t>(from[cell]))) {
                const std::string cover = sim.siteDisplayFaction(static_cast<std::size_t>(from[cell]));
                const int code = cover.empty() ? -1 : sim.ownerCode(cover);
                owner = code >= 0 ? code : -1;
            }
            int site = -1;
            if (cell < cellSites.size() && cellSites[cell] >= 0 &&
                static_cast<std::size_t>(cellSites[cell]) < siteItem.size() && foundSite[cellSites[cell]]) {
                site = siteItem[static_cast<std::size_t>(cellSites[cell])];
            }
            if (owner < 0) {
                if (!sim.noMansLand(static_cast<int>(cell))) site = -1;
                const int in = cell < infl.size() ? infl[cell] : -1;
                const bool visible = in > 0 && in < LogisticsSim::kNativeBase &&
                                     static_cast<std::size_t>(in - 1) < foundZone.size() && foundZone[in - 1];
                const std::string who = visible ? sim.provinceOwnerName(in) : std::string();
                const int inf = in == 0 ? 0 : who.empty() ? -1 : factionIndex(who);
                if (site < 0 && inf < 0) {
                    row += "-";
                } else {
                    row += "-1.-1." + std::to_string(site) +
                           (inf >= 0 ? "." + std::to_string(inf) : std::string());
                }
                continue;
            }
            int f = 0;
            int it = -1;
            if (owner >= LogisticsSim::kNativeBase) {
                f = factionIndex(sim.provinceOwnerName(owner));
            } else if (owner > 0 && static_cast<std::size_t>(owner - 1) < zones.size()) {
                const auto zi = static_cast<std::size_t>(owner - 1);
                f = factionIndex(zones[zi].faction);
                it = item[zi];
            }
            row += std::to_string(f) + "." + std::to_string(it) + "." + std::to_string(site);
        }
        rows.push_back(std::move(row));
    }
    const Vec2 lo = sim.provinceMin();
    const Vec2 hi = sim.provinceMax();
    out.emplace_back(
        (std::to_string(side) + "|" + Num(lo.x) + "|" + Num(lo.y) + "|" + Num(hi.x) + "|" + Num(hi.y)).c_str());
    std::string names;
    for (std::size_t k = 0; k < factions.size(); ++k) names += (k ? "," : "") + factions[k];
    out.emplace_back(names.c_str());
    for (const auto& r : rows) out.emplace_back(r.c_str());
    // What the player saw last time, for the window to play back the change (it is made
    // anew on every open and remembers nothing itself).
    std::vector<std::string> now;
    now.reserve(out.size());
    for (const auto& s : out) now.emplace_back(s.c_str());
    if (now != g_provShown) {
        g_provBefore = std::move(g_provShown);
        g_provShown = std::move(now);
    }
    return out;
}

// The grid as the player saw it before the last change, once (then empty): the window
// plays the change back.
std::vector<RE::BSFixedString> MapProvincesBefore(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    for (const auto& s : g_provBefore) out.emplace_back(s.c_str());
    g_provBefore.clear();
    return out;
}

std::vector<RE::BSFixedString> MapSites(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    const auto& sim = rt.Sim();
    const auto& cells = sim.provinces();
    std::string line;
    std::size_t inLine = 0;
    const auto& all = sim.sites();
    for (std::size_t si = 0; si < all.size(); ++si) {
        const auto& s = all[si];
        const auto known = sim.placeKnowledge(PlaceKind::Site, si);
        if (known.level == KnowledgeLevel::Unknown) continue;
        if (inLine > 0) line += ';';
        const auto pos = sim.reportedPosition(s.pos, known.level);
        const bool heard = known.level == KnowledgeLevel::Heard;
        std::string holder = known.reportedHolder.empty() ? "?" : MapSide(sim, known.reportedHolder);
        if (!heard) {
            const int cell = sim.provinceAt(s.pos);
            if (cell >= 0 && static_cast<std::size_t>(cell) < cells.size()) {
                holder = sim.provinceOwnerName(cells[static_cast<std::size_t>(cell)]);
            }
            holder = sim.isSiteDisguised(si) ? MapSide(sim, sim.siteDisplayFaction(si)) : MapSide(sim, holder);
        }
        std::string name = sim.siteDisplayName(si);
        std::string source = DiscoverySource(known);
        for (auto* field : {&name, &source}) {
            std::replace(field->begin(), field->end(), '|', '/');
            std::replace(field->begin(), field->end(), ';', ',');
        }
        line += name + "|" + Num(pos.x) + "|" + Num(pos.y) + "|" + std::to_string(heard ? -1 : s.kind) + "|" + holder +
                "|" + (heard ? "" : siteRoleName(s.role)) + "|" + std::to_string(heard ? 0 : static_cast<int>(std::floor(s.stage))) +
                "|" + source + "|" + std::to_string(static_cast<int>(known.level));
        if (++inLine == kSitesPerLine) {
            out.emplace_back(line.c_str());
            line.clear();
            inLine = 0;
        }
    }
    for (const auto& c : sim.footholds()) {
        if (!c.ours()) continue;
        std::string cname = sim.campLabel(c) + (c.cut ? " (cut off)" : "");
        std::replace(cname.begin(), cname.end(), '|', '/');
        std::replace(cname.begin(), cname.end(), ';', ',');
        if (inLine > 0) line += ';';
        line += cname + "|" + Num(c.pos.x) + "|" + Num(c.pos.y) + "|57|minutemen|camp|0";
        if (++inLine == kSitesPerLine) {
            out.emplace_back(line.c_str());
            line.clear();
            inLine = 0;
        }
    }
    if (inLine > 0) out.emplace_back(line.c_str());
    return out;
}

std::vector<RE::BSFixedString> MapDanger(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    const auto& sim = rt.Sim();
    const int side = sim.provinceSide();
    if (side <= 0) return out;
    const Vec2 lo = sim.provinceMin();
    const Vec2 hi = sim.provinceMax();
    const double cw = (hi.x - lo.x) / side;
    const double ch = (hi.y - lo.y) / side;
    const auto found = [&](PlaceKind kind, std::size_t count) {
        std::vector<std::uint8_t> mask(count);
        for (std::size_t i = 0; i < count; ++i)
            mask[i] = sim.placeKnowledge(kind, i).level >= KnowledgeLevel::Found;
        return mask;
    };
    const auto sectors = found(PlaceKind::Sector, sim.threat().zones().size());
    auto sites = found(PlaceKind::Site, sim.sites().size());
    for (std::size_t i = 0; i < sites.size(); ++i) if (sim.isSiteDisguised(i)) sites[i] = 0;
    const auto nodes = found(PlaceKind::Node, sim.graph().nodeCount());
    for (int y = 0; y < side; ++y) {
        std::string row(static_cast<std::size_t>(side), '0');
        for (int x = 0; x < side; ++x) {
            const Vec2 c{lo.x + (x + 0.5) * cw, lo.y + (y + 0.5) * ch};
            const double v = sim.threat().samplePoint(c, sectors, sites, nodes).value;
            int level = v < 2.0 ? 0 : v < 3.0 ? 1 : v < 4.0 ? 2 : 3;
            const int place = sim.placeDangerAt(c, sites);
            if (place >= 2) level = std::max(level, place - 1);
            row[static_cast<std::size_t>(x)] = static_cast<char>('0' + level);
        }
        out.emplace_back(row.c_str());
    }
    return out;
}

bool BreakOut(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool done = rt.Sim().breakOut(rt.Sim().findZone(a_zone.c_str()));
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    if (done) InvalidateMapCaches();
    return done;
}

std::vector<RE::BSFixedString> MapLines(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    rt.Sim().influence();
    const auto& sim = rt.Sim();
    const auto rings = sim.intelRings();
    // The roads are not sent: the window colours the map's own roads by MapDanger.
    std::vector<std::string> items;
    for (const auto& arrow : sim.mapArrows()) {
        const std::string who =
            arrow.owner == 0 ? std::string("minutemen") : MapSide(sim, sim.provinceOwnerName(arrow.owner));
        // the arrow starts at their sector: drawn only when the player knows where that is
        if (who.empty() || (arrow.owner > 0 && sim.placeKnowledge(PlaceKind::Sector, static_cast<std::size_t>(arrow.owner - 1)).level <
                                                   KnowledgeLevel::Found)) continue;
        std::string pts;
        for (const auto& p : SimplifyRoadLine(arrow.path)) {
            pts += (pts.empty() ? "" : ",") + Num(p.x) + "," + Num(p.y);
        }
        items.push_back("a|" + who + "|" + Num(arrow.men) + "|" + pts);
    }
    for (const auto& [c, r] : rings) {
        items.push_back("c|" + Num(c.x) + "|" + Num(c.y) + "|" + Num(r));
    }

    // Papyrus makes no array longer than 128 (seen 2026-12-12: 227 strings, the window got none):
    // however many there are, they go in at most kMostStrings.
    const std::size_t perString = std::max(kLinesPerString, items.size() / kMostStrings + 1);
    std::string line;
    std::size_t inLine = 0;
    for (const auto& it : items) {
        if (inLine > 0) line += ';';
        line += it;
        if (++inLine == perString) {
            out.emplace_back(line.c_str());
            line.clear();
            inLine = 0;
        }
    }
    if (inLine > 0) out.emplace_back(line.c_str());
    return out;
}

RE::BSFixedString MapSummary(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& sim = rt.Sim();
    int ours = 0;
    int enemy = 0;
    int vacant = 0;
    int attacked = 0;
    for (const auto& [i, known] : MapSectors(sim)) {
        if (known.level < KnowledgeLevel::Found) continue;
        const auto& z = sim.threat().zones()[i];
        if (z.playerHeld) {
            ++ours;
        } else if (z.vacant) {
            ++vacant;
        } else {
            ++enemy;
        }
        if (z.underAttack) ++attacked;
    }
    int armies = 0;
    int convoys = 0;
    for (const auto& c : sim.caravans()) (c.march ? armies : convoys) += 1;
    int occupied = 0;
    for (const auto& s : sim.settlements()) occupied += s.occupied ? 1 : 0;
    const std::string text =
        "The Commonwealth\nOur sectors: " + std::to_string(ours) + "\nEnemy sectors: " + std::to_string(enemy) +
        "\nNo man's land: " + std::to_string(vacant) + "\nUnder attack: " + std::to_string(attacked) +
        "\nBattles: " + std::to_string(sim.battleIds().size()) + "\nArmies marching: " + std::to_string(armies) +
        "\nConvoys: " + std::to_string(convoys) + "\nOccupied settlements: " + std::to_string(occupied) +
        "\nReserve: " + Num(sim.manpower()) + " men\n\nPick ground or a marker to see it.";
    return text.c_str();
}

std::int32_t MenuKey(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().balance().menuKey : 121;
}

std::int32_t HudColor(std::monostate) {
    auto read = [](const char* a_name, std::int32_t a_default) {
        const RE::Setting* s = RE::GetINISetting(a_name);
        if (!s) return a_default;
        if (s->GetType() == RE::Setting::SETTING_TYPE::kInt) return std::clamp(s->GetInt(), 0, 255);
        if (s->GetType() == RE::Setting::SETTING_TYPE::kUInt) {
            return static_cast<std::int32_t>(std::min<std::uint32_t>(s->GetUInt(), 255));
        }
        return a_default;
    };
    return (read("iHUDColorR:Interface", 26) << 16) | (read("iHUDColorG:Interface", 255) << 8) |
           read("iHUDColorB:Interface", 128);
}

// ---- targets, plans, orders, supply runs

std::vector<RE::BSFixedString> TargetNames(std::monostate, std::int32_t a_mode,
                                           std::vector<RE::BSFixedString> a_ids) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    out.reserve(a_ids.size());
    for (const auto& id : a_ids) {
        std::string name;
        if (rt.Loaded() && a_mode == 2) {
            if (const auto* camp = rt.Sim().campById(id.c_str()); camp && camp->lost()) {
                out.emplace_back((rt.Sim().campLabel(*camp) + " (" + MapSide(rt.Sim(), camp->occupier) + ")").c_str());
                continue;
            }
        }
        if (a_mode == 0) {
            if (rt.Loaded()) {
                name = rt.Sim().spyTargetName(id.c_str());
            }
        } else {
            const NodeIndex n = rt.Graph().find(id.c_str());
            if (rt.Loaded()) name = rt.Sim().nodeDisplayName(n);
            if (a_mode == 2) {
                const Checkpoint* cp = rt.Loaded() ? rt.Sim().postAt(id.c_str()) : nullptr;
                const bool known = rt.Loaded() && rt.Sim().placeKnowledge(PlaceKind::Node, n).level >= KnowledgeLevel::Found;
                const std::string side = cp && known ? MapSide(rt.Sim(), cp->faction) : std::string("?");
                name += " (" + side + ")";
            }
        }
        out.emplace_back(name.c_str());
    }
    return out;
}

std::vector<RE::BSFixedString> PlanNames(std::monostate, std::vector<std::int32_t> a_plans) {
    std::vector<RE::BSFixedString> out;
    out.reserve(a_plans.size());
    for (const auto p : a_plans) out.emplace_back(planName(PlanOf(p)));
    return out;
}

RE::BSFixedString PlanName(std::monostate, std::int32_t a_plan) {
    return planName(PlanOf(a_plan));
}

RE::BSFixedString PlanBlurb(std::monostate, std::int32_t a_plan) {
    return planBlurb(PlanOf(a_plan));
}

std::vector<RE::BSFixedString> OrderTargets(std::monostate, std::int32_t a_kind, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().orderTargets(OrderKindOf(a_kind), {a_x, a_y})) out.emplace_back(id.c_str());
    return out;
}

float ForecastOrder(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen,
                    float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().knowsOrderTarget(OrderKindOf(a_kind), a_target.c_str())) return -1.0f;
    return static_cast<float>(
        rt.Sim().forecastOrder(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan)));
}

std::int32_t EffectiveOrderPlan(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target,
                                std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return a_plan;
    return static_cast<std::int32_t>(
        rt.Sim().effectiveOrderPlan(OrderKindOf(a_kind), a_target.c_str(), PlanOf(a_plan)));
}

std::vector<std::int32_t> OrderPlans(std::monostate, std::int32_t a_kind) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (auto p : rt.Sim().orderPlans(OrderKindOf(a_kind))) out.push_back(static_cast<std::int32_t>(p));
    return out;
}

RE::BSFixedString OrderProblem(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen,
                               float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    if (!rt.Sim().knowsOrderTarget(OrderKindOf(a_kind), a_target.c_str())) return "Scout this place first.";
    if (rt.Sim().orderTargetNode(OrderKindOf(a_kind), a_target.c_str()) == kInvalidNode) return "No verified approach.";
    return rt.Sim().orderProblem(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan)).c_str();
}

// One run a call (a tick): each reads a workbench's whole inventory in Papyrus, and seen
// 2026-11-19 several due at once over large settlement inventories held a tick 4-7 s.
// The others wait here for the next ticks (not saved: after a load they come with the
// next due time).
std::vector<std::string> g_supplyRunsWaiting;
std::string g_supplyRunGiven;  // the origin NextSupplyRuns gave last: SupplyRunInfo's escort is its own

std::vector<RE::BSFixedString> NextSupplyRuns(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    if (g_supplyRunsWaiting.empty()) g_supplyRunsWaiting = rt.Sim().nextSupplyRuns();
    if (!g_supplyRunsWaiting.empty()) {
        g_supplyRunGiven = g_supplyRunsWaiting.front();
        out.emplace_back(g_supplyRunGiven.c_str());
        g_supplyRunsWaiting.erase(g_supplyRunsWaiting.begin());
    }
    return out;
}

// [escort men for the run NextSupplyRuns gave last (sized to its road), share kept,
//  hours to the next run, arsenal supplies]
std::vector<float> SupplyRunInfo(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& b = rt.BalanceData();
    const auto& sim = rt.Sim();
    return {static_cast<float>(sim.supplyRunEscortFor(g_supplyRunGiven)), static_cast<float>(b.supplyRunKeep),
            static_cast<float>(std::max(0.0, sim.nextSupplyRunAt() - sim.now())), static_cast<float>(sim.supplies())};
}

}  // namespace

std::string MapSide(const LogisticsSim& sim, const std::string& faction) {
    if (sameId(faction, "us")) return "minutemen";
    const Doctrine& d = sim.balance().doctrine(faction);
    if (d.infestation > 0.0 || d.roaming > 0.0) return "wild";
    // A quest faction destroyed (the Institute, the Brotherhood, the Railroad): what is
    // left of it fades as its remnant, named so on the map.
    if (const FactionState* fs = sim.faction(faction); fs && fs->standing == FactionStanding::Destroyed)
        return faction + "_remnant";
    return faction;
}

void ClearSupplyRunsWaiting() {
    g_supplyRunsWaiting.clear();
    g_supplyRunGiven.clear();
}

void InvalidateMapCaches() {
    g_mapDirty = true;
    g_mapLayerValid.fill(false);
    for (auto& layer : g_mapCache) layer.clear();
}

// A long text as lines of at most a_width characters (split at spaces), for the command
// window's pages: Papyrus has no way to split a string.
std::vector<RE::BSFixedString> TextLines(std::monostate, RE::BSFixedString a_text, std::int32_t a_width) {
    std::vector<RE::BSFixedString> out;
    const std::size_t width = static_cast<std::size_t>(std::clamp(a_width, 10, 400));
    const std::string text = a_text.c_str();
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        while (line.size() > width) {
            std::size_t cut = line.rfind(' ', width);
            if (cut == std::string::npos || cut == 0) cut = width;
            out.emplace_back(line.substr(0, cut).c_str());
            line = line.substr(cut);
            while (!line.empty() && line.front() == ' ') line.erase(0, 1);
        }
        out.emplace_back(line.c_str());
        if (end >= text.size()) break;
        start = end + 1;
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}

void RegisterPapyrusMap(RE::BSScript::IVirtualMachine* a_vm) {
#define BIND(name) a_vm->BindNativeMethod(kScript, #name, name, true)
    BIND(MapData);
    BIND(MapInfo);
    BIND(MapAction);
    BIND(MapSummary);
    BIND(MapProvinces);
    BIND(MapSites);
    BIND(MapLines);
    BIND(MapProvincesBefore);
    BIND(BreakOut);
    BIND(MapDanger);
    BIND(MenuKey);
    BIND(TargetNames);
    BIND(TextLines);
    BIND(PlanNames);
    BIND(OrderTargets);
    BIND(ForecastOrder);
    BIND(EffectiveOrderPlan);
    BIND(OrderPlans);
    BIND(OrderProblem);
    BIND(PlanBlurb);
    BIND(NextSupplyRuns);
    BIND(SupplyRunInfo);
    BIND(PlanName);
    a_vm->BindNativeMethod(kScript, "HudColor", HudColor, false);
#undef BIND
}

}  // namespace dplc::plugin
