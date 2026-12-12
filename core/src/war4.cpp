// Posts anywhere on a road, for us and the enemy; every outdoor place has a role from
// its kind and lore and develops while its ground is held (the War Map's provinces),
// with upkeep, enemy sites of the same kinds, attention from the enemy, and a
// difficulty setting. Saved as version 20 (roadside nodes right after the header,
// site state at the end).

#include <algorithm>
#include <cctype>
#include <cmath>

#include "dplc/battle.hpp"
#include "dplc/sim.hpp"

namespace dplc {

namespace {
const char* const kUs = "us";
constexpr double kOwnSettlementReach = 2500.0;

bool fightingKind(BattleKind k) {
    return k == BattleKind::ZoneDefense || k == BattleKind::CheckpointDefense || k == BattleKind::SettlementDefense ||
           k == BattleKind::Assault || k == BattleKind::Raid || k == BattleKind::Liberation ||
           k == BattleKind::PostAssault || k == BattleKind::Diversion || k == BattleKind::Spoiling;
}

const char* firstStageWords(SiteRole r) {
    switch (r) {
        case SiteRole::Town: return "settlers move in";
        case SiteRole::Base: return "a Minutemen camp goes up";
        case SiteRole::Hospital: return "a field hospital opens";
        case SiteRole::Factory: return "the machines run again";
        case SiteRole::Foundry: return "the furnaces are lit";
        case SiteRole::Depot: return "a supply depot opens";
        case SiteRole::Watch: return "a lookout is manned";
        default: return "it is ours";
    }
}

std::string niceFaction(const std::string& f) {
    static const std::pair<const char*, const char*> kNames[] = {
        {"supermutants", "Super mutants"},  {"cultists", "The Children of Atom"}, {"craterofatom", "The Children of Atom"}, {"virgil", "Virgil"},
        {"forged", "The Forged"},           {"brotherhood", "The Brotherhood"},
        {"railroad", "The Railroad"},       {"institute", "The Institute"},
        {"diamondcity", "Diamond City"},    {"bunkerhill", "Bunker Hill"},
        {"atomcats", "The Atom Cats"},      {"vault81", "Vault 81"},
        {"minutemen", "The Minutemen"},
    };
    for (const auto& n : kNames)
        if (sameId(f, n.first)) return n.second;
    std::string s = f;
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}
}  // namespace

const char* siteRoleName(SiteRole r) {
    static const char* names[] = {"none", "town", "base", "hospital", "factory", "foundry", "depot", "watch"};
    const auto i = static_cast<std::size_t>(r);
    return i < static_cast<std::size_t>(SiteRole::Count) ? names[i] : "none";
}

SiteRole siteRoleFromName(const std::string& s) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(SiteRole::Count); ++i)
        if (sameId(s, siteRoleName(static_cast<SiteRole>(i)))) return static_cast<SiteRole>(i);
    return SiteRole::None;
}

void LogisticsSim::resetV20() {
    graph_.truncate(baseNodes_, baseEdges_);
    for (auto& s : sites_) {
        s.owner.clear();
        s.stage = 0.0;
        s.since = 0.0;
    }
    nextSiteStep_ = 0.0;
    captives_.clear();
}

// ---------------------------------------------------------------- captives & nerve

bool LogisticsSim::canBeCaptive(const std::string& faction) const {
    if (faction.empty()) return false;
    // the Institute's synths fight to the death, its scientists are people and give up (3D:
    // MoraleAndCrowd.CanSurrender); in the sim its armies are synths and give none
    if (sameId(faction, "institute")) return true;
    const Doctrine& d = balance_.doctrine(faction);
    return !d.noSurrender && d.infestation <= 0.0;
}

int LogisticsSim::addCaptives(Vec2 p, double n, const std::string& a_faction) {
    if (n >= 1.0 && canBeCaptive(a_faction)) {  // only those who give up can talk
        for (const auto& b : battles_) {
            if ((b.kind == BattleKind::SettlementDefense || b.kind == BattleKind::CheckpointDefense) &&
                b.zone >= 0 && sameId(b.faction, a_faction) && distance(p, b.pos) <= balance_.knowledgeFollowReach)
                learnSector(b.zone, KnowledgeLevel::Found, "Told by a prisoner");
        }
        learnNearby(p, balance_.knowledgeReportRange, balance_.knowledgeReportCount,
                    KnowledgeLevel::Found, "Told by prisoners", a_faction);
    }
    if (n <= 0.0) return -1;
    // those who fight to the death are never brought in (2026-12-11: a super mutant "captive"
    // walked round the camp at Faneuil Hall; raiders had given up nearby)
    if (!a_faction.empty() && !canBeCaptive(a_faction)) return -1;
    const auto& zones = threat_.zones();
    int best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || z.skipped) continue;
        const double d = std::max(0.0, distance(z.center, p) - z.radius);
        if (d > 15000.0) continue;
        if (best < 0 || d < bestDist) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    // None held near: the sector our assault is taking there (seen 2026-11-21 at Easy City
    // Downs: those who gave up in the 3D fight were counted a moment before the sector
    // was ours, "to sector -1", and went nowhere).
    if (best < 0) best = assaultTaking(p);
    if (best < 0) return -1;
    const std::string& id = zones[static_cast<std::size_t>(best)].id;
    for (auto& c : captives_)
        if (sameId(c.zone, id) && sameId(c.faction, a_faction)) {
            c.count += n;
            return best;
        }
    captives_.push_back({id, a_faction, n});
    return best;
}

int LogisticsSim::assaultTaking(Vec2 p) const {
    const auto& zones = threat_.zones();
    for (const auto& b : battles_) {
        if (b.outcome != BattleOutcome::Ongoing || b.kind != BattleKind::Assault || b.zone < 0 ||
            static_cast<std::size_t>(b.zone) >= zones.size())
            continue;
        const auto& z = zones[static_cast<std::size_t>(b.zone)];
        if (distance(z.center, p) <= z.radius + 3000.0) return b.zone;
    }
    return -1;
}

double LogisticsSim::captivesIn(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    double n = 0.0;
    for (const auto& c : captives_)
        if (sameId(c.zone, zones[static_cast<std::size_t>(zone)].id)) n += c.count;
    return n;
}

std::string LogisticsSim::captiveFactionIn(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return {};
    const auto& z = zones[static_cast<std::size_t>(zone)];
    const CaptiveGroup* most = nullptr;
    for (const auto& c : captives_) {
        if (!sameId(c.zone, z.id) || c.count < 0.5) continue;
        if (!most || c.count > most->count) most = &c;
    }
    if (!most) return {};
    // an older save's captives: the sector's old owners, if those could have given up at all
    const std::string& who = most->faction.empty() ? z.faction : most->faction;
    return canBeCaptive(who) ? who : std::string{};
}

double LogisticsSim::fearOf(const std::string& faction) const {
    if (faction.empty()) return 0.0;
    const std::string key = idKey(faction);
    if (const auto it = fearOfUs_.find(key); it != fearOfUs_.end()) return std::clamp(it->second, 0.0, 1.0);
    for (const auto& [f, v] : fearOfUs_)
        if (sameId(f, faction)) return std::clamp(v, 0.0, 1.0);
    return 0.0;
}

void LogisticsSim::recordCaptiveKilled(const std::string& faction, int count) {
    (void)faction;
    if (count <= 0) return;
    mercy_ = std::clamp(mercy_ - balance_.mercyDropOnKill * static_cast<double>(count), 0.0, 1.0);
}

void LogisticsSim::recordNerveRoute(const std::string& faction) {
    if (faction.empty()) return;
    const Doctrine& d = balance_.doctrine(faction);
    if (d.noRout || d.infestation > 0.0) return;
    double* existing = nullptr;
    for (auto& [k, v] : fearOfUs_)
        if (sameId(k, faction)) {
            existing = &v;
            break;
        }
    double& slot = existing ? *existing : fearOfUs_[idKey(faction)];
    slot = std::clamp(slot + balance_.fearGainPerWin, 0.0, 1.0);
}

void LogisticsSim::saveV21(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(captives_.size()));
    for (const auto& c : captives_) {
        w.str(c.zone);
        w.f64(c.count);
    }
}

bool LogisticsSim::loadV21(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 1000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        double count = 0.0;
        if (!r.str(id, 128) || !r.f64(count)) return false;
        if (count > 0.0) captives_.push_back({id, {}, count});
    }
    return true;
}

// The same groups again with who they were; replaces what loadV21 read.
void LogisticsSim::saveV44(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(captives_.size()));
    for (const auto& c : captives_) {
        w.str(c.zone);
        w.str(c.faction);
        w.f64(c.count);
    }
}

bool LogisticsSim::loadV44(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 1000)) return false;
    std::vector<CaptiveGroup> groups;
    for (std::uint32_t i = 0; i < n; ++i) {
        CaptiveGroup c;
        if (!r.str(c.zone, 128) || !r.str(c.faction, 64) || !r.f64(c.count)) return false;
        if (c.count > 0.0) groups.push_back(std::move(c));
    }
    captives_ = std::move(groups);
    return true;
}

// ---------------------------------------------------------------- no man's land

bool LogisticsSim::lairEmptied(const std::string& lairId) {
    return zoneEmptied(zoneOfLair(graph_.find(lairId)));
}

int LogisticsSim::zoneClearMethod(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (z.clearNever || balance_.doctrine(z.faction).roaming > 0.0) return 0;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
        if (zoneOfLair(n) == zone) return 3;
    if (z.clearByArea) return 2;
    return z.location.empty() ? 0 : 1;
}

std::vector<int> LogisticsSim::vacantZones() const {
    std::vector<int> out;
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (zones[i].vacant) out.push_back(static_cast<int>(i));
    return out;
}

bool LogisticsSim::zoneRetaken(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.vacant) return false;
    // Scattered pockets wait until swept or past their scatter cooldown before CheckVacantLairs can revive them.
    if (z.sweepPending || z.strayUntil > now_) return false;
    z.vacant = false;
    z.strayUntil = 0.0;
    z.modifier = std::max(z.modifier, 1.0);  // the game brought them all back
    updateZoneActivity();
    rebuildThreat();
    return true;
}

bool LogisticsSim::zoneEmptied(int zi) {
    if (zi < 0 || static_cast<std::size_t>(zi) >= threat_.zones().size() || zoneClearMethod(zi) == 0) return false;
    auto& z = threat_.zones()[static_cast<std::size_t>(zi)];
    if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0) return false;
    // Our assault took the yard and the place is cleared inside now: the assault is won
    // and the sector is ours (not no man's land).
    for (auto& b : battles_) {
        if (b.zone != zi || b.outcome != BattleOutcome::Ongoing || b.kind != BattleKind::Assault || !b.fightingInside())
            continue;
        b.enemy = 0.0;
        b.enemyInside = 0.0;
        b.in3D = false;
        b.note = "The place is cleared inside.";
        b.outcome = BattleOutcome::Won;
        finishBattle(b);
        return false;
    }
    for (const auto& b : battles_)
        if (b.zone == zi && b.outcome == BattleOutcome::Ongoing && !waitingForDark(b)) return false;
    // Our night raid lying low there and the player cleared it first: an assault's men
    // walk in and hold it, a raid or feint goes home. No round is fought.
    double walkIn = 0.0;
    bool assault = false;
    for (auto& b : battles_) {
        if (b.zone != zi || b.outcome != BattleOutcome::Ongoing || !waitingForDark(b)) continue;
        if (b.kind == BattleKind::Assault) {
            assault = true;
            walkIn += b.minutemen;
            manpower_ += b.minutemen;
        } else {
            returnTroops(b.minutemen);
        }
        returnSynths(b.synths);
        b.outcome = BattleOutcome::Withdrew;  // dropped at the next step, never finished
        releaseBattlePostings(b.id);
        battleEndedV19(b);
    }
    // An army's men who got away from the player gather in its nearest sector to plan
    // (seen 2026-11-22: Gunners Plaza taken in a quest = the Plaza fell; its survivors go to
    // Quincy for a while).
    {
        const Doctrine& d = balance_.doctrine(z.faction);
        if (d.retreatShare > 0.0) regroupFrom(zi, d.retreatShare * balance_.regroupEscaped * z.strength * z.modifier);
    }
    learnSector(zi, KnowledgeLevel::Found, "Cleared in person");
    z.vacant = true;
    z.underAttack = false;
    z.playerDefending = false;
    z.strayUntil = 0.0;
    markTight(z.faction);
    updateZoneActivity();
    rebuildThreat();
    freeCapturedSpiesIn(zi);
    if (assault) occupyVacant(zi, walkIn);
    manpower_ = std::min(manpower_, manpowerLimit());
    return true;
}

bool LogisticsSim::goInNow(std::uint32_t id) {
    for (auto& b : battles_) {
        if (b.id != id || !waitingForDark(b)) continue;
        usePlan(b, BattlePlan::Frontal);  // they know we are here now
        b.nextRound = now_ + 1.0;
        b.note = "The General went in. We follow!";
        return true;
    }
    return false;
}

bool LogisticsSim::occupyVacant(int zone, double minutemen) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.vacant || z.playerHeld || z.guests) return false;
    const double men = std::clamp(minutemen, 0.0, manpower_);
    manpower_ -= men;
    z.vacant = false;
    z.playerHeld = true;
    learnSector(zone, KnowledgeLevel::Found, "Taken by our troops");
    learnNearby(z.center, balance_.knowledgeReportRange, balance_.knowledgeReportCount,
                KnowledgeLevel::Found, "Captured papers", z.faction);
    z.garrison += men;
    z.modifier = balance_.doctrine(z.faction).residual;  // stragglers, as after a fight
    z.strayUntil = 0.0;
    updateZoneActivity();
    rebuildThreat();
    paySalvage(zone);
    SimEvent e;
    e.type = EventType::ZoneTaken;
    e.time = now_;
    e.zone = zone;
    e.pos = z.center;
    e.faction = z.faction;
    e.note = "occupied";  // no fight: the game layer says so instead of "routed"
    emit(std::move(e));
    return true;
}

bool LogisticsSim::vacantRetaken(const std::string& lairId) {
    return zoneRetaken(zoneOfLair(graph_.find(lairId)));
}

std::vector<std::string> LogisticsSim::vacantLairs() const {
    std::vector<std::string> out;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        const int zi = zoneOfLair(n);
        if (zi >= 0 && threat_.zones()[static_cast<std::size_t>(zi)].vacant) out.push_back(graph_.node(n).id);
    }
    return out;
}

void LogisticsSim::setFactionPeaceful(const std::string& faction, bool peaceful) {
    const auto it = std::find_if(peaceful_.begin(), peaceful_.end(), [&](const std::string& f) { return sameId(f, faction); });
    if (peaceful == (it != peaceful_.end())) return;
    if (peaceful)
        peaceful_.push_back(faction);
    else
        peaceful_.erase(it);
    updateZoneActivity();
    rebuildThreat();
}

void LogisticsSim::saveV22(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& z : threat_.zones()) n += z.vacant ? 1u : 0u;
    w.u32(n);
    for (const auto& z : threat_.zones())
        if (z.vacant) w.str(z.id);
}

bool LogisticsSim::loadV22(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 1000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        if (!r.str(id, 128)) return false;
        const int zi = findZone(id);
        if (zi >= 0 && !threat_.zones()[static_cast<std::size_t>(zi)].playerHeld)
            threat_.zones()[static_cast<std::size_t>(zi)].vacant = true;
    }
    return true;
}

// ---------------------------------------------------------------- roadside posts

LogisticsSim::RoadsidePreview LogisticsSim::previewRoadside(Vec2 p) const {
    RoadsidePreview out;
    NodeIndex bestNode = kInvalidNode;
    double bestNodeDist = balance_.roadsideGap;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        const RoadNode& node = graph_.node(n);
        if (node.kind == NodeKind::Settlement || node.kind == NodeKind::Lair || siteTaken(n)) continue;
        const double d = distance(node.pos, p);
        if (d <= bestNodeDist) {
            bestNodeDist = d;
            bestNode = n;
        }
    }
    if (bestNode != kInvalidNode) {
        out.existingNode = graph_.node(bestNode).id;
        out.pos = graph_.node(bestNode).pos;
        out.heading = siteHeading(bestNode);
        out.valid = true;
        return out;
    }

    EdgeIndex bestEdge = kInvalidEdge;
    double bestEdgeDist = balance_.roadsideReach;
    Vec2 bestAt;
    for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e) {
        const RoadEdge& ed = graph_.edge(e);
        if (ed.split) continue;
        if (ed.a >= graph_.nodeCount() || ed.b >= graph_.nodeCount()) continue;
        const Vec2 a = graph_.node(ed.a).pos;
        const Vec2 b = graph_.node(ed.b).pos;
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double len2 = dx * dx + dy * dy;
        const double t = len2 > 0.0 ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
        const Vec2 q{a.x + dx * t, a.y + dy * t};
        const double d = distance(p, q);
        if (d <= bestEdgeDist) {
            bestEdgeDist = d;
            bestEdge = e;
            bestAt = q;
        }
    }
    if (bestEdge != kInvalidEdge) {
        const RoadEdge& ed = graph_.edge(bestEdge);
        const Vec2 a = graph_.node(ed.a).pos;
        const Vec2 b = graph_.node(ed.b).pos;
        double heading = std::atan2(b.x - a.x, b.y - a.y) * 180.0 / 3.14159265358979323846;
        if (heading < 0.0) heading += 360.0;
        // where the player stands (2026-11-24): the map's road is a straight line between
        // its nodes, the real one bends; the 3D set finds the asphalt from here
        out.pos = p;
        out.heading = heading;
        out.valid = true;
    }
    return out;
}

bool LogisticsSim::rollbackRoadside(const std::string& nodeId) {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode || n < baseNodes_ || !graph_.node(n).roadside) return false;
    if (n + 1 != graph_.nodeCount()) return false;
    if (siteTaken(n)) return false;
    for (const auto& s : settlements_)
        if (s.node == n) return false;
    for (const auto& b : battles_)
        if (b.node == n) return false;
    for (const auto& c : caravans_) {
        if (c.origin == n || c.destination == n) return false;
        for (const auto& step : c.route.steps)
            if (step.from == n || step.to == n) return false;
    }
    std::size_t keepEdges = graph_.edgeCount();
    while (keepEdges > baseEdges_) {
        const RoadEdge& ed = graph_.edge(static_cast<EdgeIndex>(keepEdges - 1));
        if (ed.a == n || ed.b == n)
            --keepEdges;
        else
            break;
    }
    for (EdgeIndex e = 0; e < keepEdges; ++e) {
        const RoadEdge& ed = graph_.edge(e);
        if (ed.a == n || ed.b == n) return false;
    }
    graph_.truncate(n, keepEdges);
    if (routeMemory_.size() > keepEdges) routeMemory_.resize(keepEdges);
    if (lastDelivery_.size() > n) lastDelivery_.resize(n);
    rebuildThreat();
    return true;
}

std::string LogisticsSim::roadsideSite(Vec2 p) {
    const RoadsidePreview preview = previewRoadside(p);
    if (!preview.valid) return std::string();
    if (!preview.existingNode.empty()) return preview.existingNode;
    NodeIndex named = kInvalidNode;
    double best = 0.0;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        if (graph_.node(n).roadside) continue;
        const double d = distance(graph_.node(n).pos, p);
        // named after the nearest place the player has heard of
        if ((named == kInvalidNode || d < best) &&
            placeKnowledge(PlaceKind::Node, n).level >= KnowledgeLevel::Heard) {
            named = n;
            best = d;
        }
    }
    const std::string name = "Road near " + (named != kInvalidNode ? graph_.node(named).name : std::string("the wastes"));
    std::string id;
    for (int k = 1;; ++k) {
        id = "road_" + std::to_string(k);
        if (graph_.find(id) == kInvalidNode) break;
    }
    if (graph_.addRoadside(preview.pos, id, name, balance_.roadsideReach) == kInvalidNode) return std::string();
    rebuildThreat();
    return id;
}

bool LogisticsSim::buildRoadsidePost(const std::string& faction, bool tight) {
    const auto& zones = threat_.zones();
    EdgeIndex best = kInvalidEdge;
    double bestScore = 0.0;
    Vec2 bestAt;
    for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e) {
        const RoadEdge& ed = graph_.edge(e);
        if (ed.split) continue;
        const Vec2 m = lerp(graph_.node(ed.a).pos, graph_.node(ed.b).pos, 0.5);
        // a road, not a crossroads: nothing else within the gap
        const NodeIndex near = graph_.nearestNode(m);
        if (near != kInvalidNode && distance(graph_.node(near).pos, m) <= balance_.roadsideGap) continue;
        double reach = -1.0;
        for (const auto& z : zones) {
            if (z.playerHeld || z.activity <= 0.0 || !sameId(z.faction, faction)) continue;
            const double limit = z.radius + (tight ? balance_.frontlineGap : 0.0);
            const double d = distance(z.center, m);
            if (d <= limit) reach = std::max(reach, 1.0 - d / std::max(1.0, limit));
        }
        if (reach < 0.0) continue;
        const double score = reach + (tight ? 2.0 * routeMemory(e) : 0.0);
        if (best == kInvalidEdge || score > bestScore) {
            best = e;
            bestScore = score;
            bestAt = m;
        }
    }
    if (best == kInvalidEdge) return false;
    const std::string id = roadsideSite(bestAt);
    if (id.empty()) return false;
    if (!addEnemyPost(id, faction)) {
        rollbackRoadside(id);
        return false;
    }
    emitPost(EventType::EnemyPostBuilt, graph_.find(id), faction, tight);
    return true;
}

void LogisticsSim::saveRoadside(ByteWriter& w) const {
    const std::size_t n = graph_.nodeCount() > baseNodes_ ? graph_.nodeCount() - baseNodes_ : 0;
    w.u32(static_cast<std::uint32_t>(n));
    for (NodeIndex i = static_cast<NodeIndex>(baseNodes_); i < graph_.nodeCount(); ++i) {
        const RoadNode& node = graph_.node(i);
        w.str(node.id);
        w.str(node.name);
        w.f64(node.pos.x);
        w.f64(node.pos.y);
        w.f64(node.z);
        w.f64(node.heading);
        std::vector<EdgeIndex> own;  // the edges added with it (they start at it)
        for (EdgeIndex e : graph_.edgesAt(i))
            if (e >= baseEdges_ && graph_.edge(e).a == i) own.push_back(e);
        w.u32(static_cast<std::uint32_t>(own.size()));
        for (EdgeIndex e : own) {
            w.str(graph_.node(graph_.edge(e).b).id);
            w.u8(static_cast<std::uint8_t>(graph_.edge(e).road));
            w.f64(graph_.edge(e).length);
        }
    }
}

bool LogisticsSim::loadRoadside(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 5000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        RoadNode node;
        if (!r.str(node.id, 64) || !r.str(node.name, 256) || !r.f64(node.pos.x) || !r.f64(node.pos.y) ||
            !r.f64(node.z) || !r.f64(node.heading))
            return false;
        node.kind = NodeKind::Junction;
        node.roadside = true;
        const std::string id = node.id;
        if (graph_.addNode(std::move(node)) == kInvalidNode) return false;
        std::uint32_t edges = 0;
        if (!r.count(edges, 8)) return false;
        for (std::uint32_t k = 0; k < edges; ++k) {
            std::string other;
            std::uint8_t road = 0;
            double length = 0.0;
            if (!r.str(other, 64) || !r.u8(road) || !r.f64(length)) return false;
            graph_.addEdge(id, other, static_cast<RoadKind>(std::min<std::uint8_t>(road, 3)), length);
        }
    }
    rebuildThreat();
    return true;
}

// ---------------------------------------------------------------- sites

const Site* LogisticsSim::site(const std::string& id) const {
    for (const auto& s : sites_)
        if (sameId(s.id, id)) return &s;
    return nullptr;
}

std::vector<std::string> LogisticsSim::sitesNear(Vec2 p, double radius) const {
    std::vector<std::pair<double, std::string>> found;
    for (const auto& s : sites_) {
        if (s.skipped) continue;
        const double d = distance(s.pos, p);
        if (d <= radius) found.emplace_back(d, s.id);
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

void LogisticsSim::setSiteModPresent(const std::string& gate, bool present) {
    bool changed = false;
    for (auto& s : sites_) {
        if (!s.skipWith.empty() && sameId(s.skipWith, gate) && s.skipped != present) {
            s.skipped = present;
            changed = true;
        }
        if (!s.needs.empty() && sameId(s.needs, gate) && s.skipped == present) {  // a DLC's place
            s.skipped = !present;
            changed = true;
        }
    }
    if (changed) rebuildThreat();
}

void LogisticsSim::revealDisguisedSite(const std::string& siteId) {
    if (!siteId.empty()) revealedDisguised_.insert(idKey(siteId));
}

bool LogisticsSim::isSiteDisguised(std::size_t siteIndex) const {
    if (siteIndex >= sites_.size()) return false;
    const Site& s = sites_[siteIndex];
    if (!s.disguised) return false;
    if (revealedDisguised_.count(idKey(s.id)) > 0) return false;
    for (const auto& id : revealedDisguised_)
        if (sameId(id, s.id)) return false;
    return true;
}

bool LogisticsSim::isSiteDisguised(const std::string& siteId) const {
    for (std::size_t i = 0; i < sites_.size(); ++i)
        if (sameId(sites_[i].id, siteId)) return isSiteDisguised(i);
    return false;
}

std::string LogisticsSim::siteDisplayName(std::size_t siteIndex) const {
    if (siteIndex >= sites_.size()) return std::string();
    const Site& s = sites_[siteIndex];
    if (!isSiteKnown(siteIndex)) return "an unknown place";
    if (isSiteDisguised(siteIndex) && !s.coverName.empty()) return s.coverName;
    return s.name;
}

std::string LogisticsSim::siteDisplayFaction(std::size_t siteIndex) const {
    if (siteIndex >= sites_.size()) return std::string();
    const Site& s = sites_[siteIndex];
    if (isSiteDisguised(siteIndex)) return s.coverFaction;
    if (!s.owner.empty()) return s.owner;
    if (s.cleared() || s.off()) return std::string();
    if (nativeGone(s.native))
        return std::string();
    return s.native;
}

std::string LogisticsSim::siteOwnerAt(Vec2 p) const {
    if (const auto* camp = occupiedCampNear(p, balance_.footholdReach)) return camp->occupier;
    const auto& zones = threat_.zones();
    for (const auto& z : zones)
        if (!z.skipped && z.playerHeld && distance(z.center, p) <= z.radius) return kUs;
    if (footholdNear(p, balance_.footholdReach)) return kUs;
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, p) <= balance_.postReach)
            return kUs;
    for (const NodeIndex n : ownedSettlements_)
        if (n < graph_.nodeCount() && !isOccupied(n) && distance(graph_.node(n).pos, p) <= kOwnSettlementReach)
            return kUs;
    const int cell = provinceAt(p);
    if (cell < 0 || static_cast<std::size_t>(cell) >= provinces_.size()) return std::string();
    const int o = provinces_[static_cast<std::size_t>(cell)];
    if (o == 0) {
        // Ignore transient Assault battle-push visual codes inside an uncaptured enemy sector.
        for (const auto& b : battles_) {
            if (b.outcome == BattleOutcome::Ongoing && b.kind == BattleKind::Assault && b.zone >= 0 &&
                static_cast<std::size_t>(b.zone) < zones.size()) {
                const auto& z = zones[static_cast<std::size_t>(b.zone)];
                if (!z.playerHeld && !z.skipped && distance(z.center, p) <= z.radius) {
                    if (isFriendlyNative(z.faction) || balance_.doctrine(z.faction).infestation > 0.0)
                        return std::string();
                    return z.faction;
                }
            }
        }
        return kUs;
    }
    if (o >= 1 && o < kNativeBase) {
        const auto zi = static_cast<std::size_t>(o - 1);
        if (zi < zones.size() && zones[zi].playerHeld) return kUs;
    }
    const std::string faction = provinceOwnerName(o);
    if (faction.empty() || isFriendlyNative(faction)) return std::string();  // friends build for no one against us
    if (balance_.doctrine(faction).infestation > 0.0) return std::string();  // creatures build nothing
    return faction;
}

double LogisticsSim::siteStaff() const {
    double n = 0.0;
    for (const auto& s : sites_)
        if (!s.skipped && s.owner == kUs) n += std::floor(s.stage);
    return n;
}

double LogisticsSim::combatSiteStaff() const {
    double n = 0.0;
    for (const auto& s : sites_)
        if (!s.skipped && s.owner == kUs && isCombatSiteRole(s.role)) n += std::floor(s.stage);
    return n;
}

double LogisticsSim::siteBonusNear(SiteRole role, Vec2 p, double range) const {
    double sum = 0.0;
    for (const auto& s : sites_)
        if (!s.skipped && s.owner == kUs && s.role == role && s.stage >= 1.0 && distance(s.pos, p) <= range)
            sum += std::floor(s.stage);
    return sum;
}

double LogisticsSim::siteAttention(Vec2 p) const {
    return balance_.siteAttention * siteBonusNear(SiteRole::Town, p, balance_.siteAttentionRange) +
           balance_.siteAttention * siteBonusNear(SiteRole::Factory, p, balance_.siteAttentionRange) +
           balance_.siteAttention * siteBonusNear(SiteRole::Foundry, p, balance_.siteAttentionRange) +
           balance_.siteAttention * siteBonusNear(SiteRole::Depot, p, balance_.siteAttentionRange) +
           balance_.siteAttention * siteBonusNear(SiteRole::Base, p, balance_.siteAttentionRange) +
           balance_.siteAttention * siteBonusNear(SiteRole::Hospital, p, balance_.siteAttentionRange) +
           balance_.siteAttention * siteBonusNear(SiteRole::Watch, p, balance_.siteAttentionRange);
}

bool LogisticsSim::watchCovers(Vec2 p) const {
    return siteBonusNear(SiteRole::Watch, p, balance_.siteWatchRange) >= 1.0;
}

double LogisticsSim::factionSiteBonus(const std::string& faction) const {
    if (faction.empty()) return 1.0;
    double stages = 0.0;
    for (const auto& s : sites_)
        if (!s.skipped && !s.owner.empty() && s.owner != kUs && sameId(s.owner, faction)) stages += std::floor(s.stage);
    return std::min(balance_.siteEnemyBonusMax, 1.0 + balance_.siteEnemyBonus * stages);
}

void LogisticsSim::stepSites(double dt) {
    if (dt <= 0.0) return;
    const double days = dt / 24.0;
    // Humane Minutemen internment: POWs are paroled smoothly; non-fanatic/non-Gunner volunteers may join.
    for (auto& c : captives_) {
        const int zi = findZone(c.zone);
        if (zi < 0 || !threat_.zones()[static_cast<std::size_t>(zi)].playerHeld) {
            // still being taken: they wait for it; lost (or gone): they are let go
            const bool taking = zi >= 0 && std::any_of(battles_.begin(), battles_.end(), [&](const Battle& b) {
                return b.outcome == BattleOutcome::Ongoing && b.kind == BattleKind::Assault && b.zone == zi;
            });
            if (!taking) c.count = 0.0;
            continue;
        }
        // an older save's group: the sector's old owners; none at all if those never give up
        // (they were someone else's men, nobody knows whose now)
        if (c.faction.empty()) c.faction = threat_.zones()[static_cast<std::size_t>(zi)].faction;
        if (!canBeCaptive(c.faction)) {
            c.count = 0.0;
            continue;
        }
        const double paroled = std::min(c.count, std::max(0.0, c.count * balance_.captiveLossPerDay * days));
        c.count = std::max(0.0, c.count - paroled);
        const std::string& fac = c.faction;
        const Doctrine& d = balance_.doctrine(fac);
        const bool volunteerOk =
            !d.noSurrender && !d.noRout && !d.noPrisoners && d.infestation <= 0.0 && !sameId(fac, "gunners");
        if (volunteerOk && paroled > 0.0 && balance_.captiveJoinShare > 0.0)
            returnTroops(paroled * balance_.captiveJoinShare);
    }
    captives_.erase(std::remove_if(captives_.begin(), captives_.end(), [](const auto& c) { return c.count < 0.5; }),
                    captives_.end());
    if (sites_.empty() || provinceSide_ <= 0) return;
    const double top = balance_.siteMaxStage;
    std::vector<char> canProduce(sites_.size(), 0);

    // Pass 1: ownership transitions, upkeep, growth/decay, and milestone events BEFORE production
    // so starved sites actually decay when global supplies are depleted.
    for (std::size_t si = 0; si < sites_.size(); ++si) {
        auto& s = sites_[si];
        if (s.skipped || s.role == SiteRole::None) continue;
        const std::string owner = siteOwnerAt(s.pos);
        if ((owner == kUs || s.owner == kUs) && siteLeftToOtherWar(s)) {
            // the player builds there himself: our men go home, no word of a loss
            if (s.owner == kUs && isCombatSiteRole(s.role)) returnTroops(std::floor(s.stage));
            s.owner.clear();
            s.stage = 0.0;
            s.since = now_;
            continue;
        }
        if (owner != s.owner) {
            if (s.owner.empty() || s.stage <= 0.0) {
                s.owner = owner;
                s.stage = 0.0;
                s.since = now_;
                continue;
            }
            // Decay gradually on ownership mismatch instead of wiping Stage-3 sites in a single tick.
            const double before = s.stage;
            const double decayRate = owner.empty() ? balance_.siteDecayPerDay : 2.0 * balance_.siteDecayPerDay;
            s.stage = std::max(0.0, s.stage - decayRate * days);
            if (s.owner == kUs && isCombatSiteRole(s.role) && std::floor(s.stage) < std::floor(before)) {
                const double lost = std::floor(before) - std::floor(s.stage);
                returnTroops(owner.empty() ? lost : lost * balance_.siteStaffBack);
            }
            if (before >= 1.0 && s.stage < 1.0 && (s.owner == kUs || isSiteKnown(si))) {  // (no name he has not heard)
                SimEvent e;
                e.type = EventType::SiteLost;
                e.time = now_;
                e.pos = s.pos;
                e.flag = s.owner == kUs;
                e.faction = s.owner == kUs ? owner : s.owner;
                e.note = s.owner == kUs ? s.name + " is lost." : siteDisplayName(si) + ": " + niceFaction(s.owner) + " lose it.";
                emit(std::move(e));
            }
            if (s.stage <= 0.0) {
                s.owner = owner;
                s.stage = 0.0;
                s.since = now_;
            }
            continue;
        }
        if (owner.empty()) continue;
        bool fighting = false;  // a battle next door stops the work
        for (const auto& b : battles_)
            fighting |= b.outcome == BattleOutcome::Ongoing && distance(b.pos, s.pos) <= 6000.0;
        const double before = s.stage;
        if (owner == kUs) {
            const double stBefore = std::floor(s.stage);
            const double upkeep = stBefore * balance_.siteSupplyPerStage * balance_.difficulty * days;
            if (upkeep > 0.0 && supplies_ < upkeep) {
                s.stage = std::max(0.0, s.stage - balance_.siteDecayPerDay * days);  // no supplies: it runs down
            } else {
                supplies_ = std::max(0.0, supplies_ - upkeep);
                const double safety = fighting ? 0.0 : std::clamp(1.0 - threat_.samplePoint(s.pos).value / 3.0, 0.0, 1.0);
                double next = std::min(top, s.stage + balance_.siteGrowthPerDay * safety * supplyAt(s.pos) * days);
                if (isCombatSiteRole(s.role) && std::floor(next) > stBefore) {
                    if (manpower_ >= 1.0)
                        manpower_ -= 1.0;
                    else
                        next = stBefore + 0.999;
                }
                s.stage = next;
                if (std::floor(s.stage) >= 1.0) canProduce[si] = 1;
            }
            if (isCombatSiteRole(s.role) && std::floor(s.stage) < stBefore)
                returnTroops(stBefore - std::floor(s.stage));  // peaceful supply decay returns 100%, no casualties
        } else {
            s.stage = std::min(top, s.stage + (fighting ? 0.0 : balance_.siteEnemyGrowth * days));
        }
        if (std::floor(s.stage) > std::floor(before)) {
            SimEvent e;
            e.type = EventType::SiteGrew;
            e.time = now_;
            e.pos = s.pos;
            e.flag = owner == kUs;
            e.faction = owner;
            e.round = static_cast<int>(s.stage);
            if (owner == kUs)
                e.note = s.stage < 2.0 ? s.name + ": " + firstStageWords(s.role) + "."
                                       : s.name + " grows (" + siteRoleName(s.role) + ", stage " +
                                             std::to_string(static_cast<int>(s.stage)) + ").";
            else
                e.note = niceFaction(owner) + " dig in at " + s.name + ".";
            emit(std::move(e));
        }
    }

    // Pass 2: production across supplied active working our sites, order-independent.
    for (std::size_t si = 0; si < sites_.size(); ++si) {
        if (!canProduce[si]) continue;
        const auto& s = sites_[si];
        const double st = std::floor(s.stage);
        if (st < 1.0) continue;
        switch (s.role) {
            case SiteRole::Town:
                manpower_ = std::min(manpowerLimit(), manpower_ + st * balance_.siteTownRecruits * days);
                supplies_ += st * balance_.siteTownSupplies * days;
                break;
            case SiteRole::Factory: weapons_ += st * balance_.siteFactoryWeapons * days; break;
            case SiteRole::Foundry:
                weapons_ += 2.0 * st * balance_.siteFactoryWeapons * days;
                supplies_ += st * balance_.siteTownSupplies * days;
                break;
            case SiteRole::Depot: supplies_ += st * balance_.siteDepotSupplies * days; break;
            default: break;
        }
    }
}

void LogisticsSim::battleStartedV20(Battle& b) {
    if (!fightingKind(b.kind) || !b.hasPeople()) return;
    const double bases = siteBonusNear(SiteRole::Base, b.pos, balance_.siteBaseRange);
    if (bases > 0.0) b.morale = std::min(100.0, b.morale + bases * balance_.siteBaseMorale);
}

void LogisticsSim::battleEndedV20(const Battle& b) {
    if (!fightingKind(b.kind)) return;
    const double fallen = std::max(0.0, b.startMinutemen - b.minutemen);
    const double share = std::min(balance_.siteHospitalMax,
                                  siteBonusNear(SiteRole::Hospital, b.pos, balance_.siteHospitalRange) *
                                      balance_.siteHospitalSave);
    if (fallen > 0.0 && share > 0.0) returnTroops(std::floor(fallen * share));
}

// ---------------------------------------------------------------- save v20

void LogisticsSim::saveV20(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& s : sites_) n += (!s.owner.empty() || s.stage > 0.0) ? 1u : 0u;
    w.u32(n);
    for (const auto& s : sites_) {
        if (s.owner.empty() && s.stage <= 0.0) continue;
        w.str(s.id);
        w.str(s.owner);
        w.f64(s.stage);
        w.f64(s.since);
    }
}

bool LogisticsSim::loadV20(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id, owner;
        double stage = 0.0, since = 0.0;
        if (!r.str(id, 128) || !r.str(owner, 64) || !r.f64(stage) || !r.f64(since)) return false;
        for (auto& s : sites_)
            if (sameId(s.id, id)) {  // a site gone from sites.json is dropped
                s.owner = owner;
                s.stage = std::clamp(stage, 0.0, balance_.siteMaxStage);
                s.since = since;
            }
    }
    return true;
}

}  // namespace dplc
