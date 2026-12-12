// Waystations belong to the simulation only while their markers are enabled.
#include "dplc/sim.hpp"

#include <algorithm>
#include <cmath>

namespace dplc {

const Foothold* LogisticsSim::campById(const std::string& id) const {
    if (id.empty()) return nullptr;
    for (const auto& f : footholds_)
        if (sameId(f.id, id)) return &f;
    return nullptr;
}

std::string LogisticsSim::campLabel(const Foothold& camp) const {
    // The data name includes a nearby landmark which may still be unknown.
    return "Minutemen camp " + camp.id.substr(camp.id.find_last_of('_') + 1);
}

const Foothold* LogisticsSim::occupiedCampNear(Vec2 pos, double range) const {
    const Foothold* best = nullptr;
    for (const auto& f : footholds_) {
        if (!f.lost()) continue;
        const double d = distance(f.pos, pos);
        if (d > range) continue;
        best = &f;
        range = d;
    }
    return best;
}

bool LogisticsSim::campBusy(const Foothold& camp) const {
    for (const auto& b : battles_)
        if (b.outcome == BattleOutcome::Ongoing && b.camp == camp.id) return true;
    return false;
}

void LogisticsSim::clearCampOrders(const std::string& id) {
    for (auto& b : battles_) {
        if (b.camp != id || b.outcome != BattleOutcome::Ongoing) continue;
        if (b.kind == BattleKind::PostAssault) returnTroops(b.minutemen);
        returnSynths(b.synths);
        b.outcome = BattleOutcome::Withdrew;
        releaseBattlePostings(b.id);
        battleEndedV19(b);
    }
    std::erase_if(battles_, [&](const Battle& b) { return b.camp == id; });
    std::erase_if(caravans_, [&](const Caravan& column) {
        if (!column.march || column.marchTarget != id) return false;
        returnTroops(column.escortTroops);
        returnSynths(column.escortSynths);
        for (auto& soldier : roster_)
            if (soldier.duty == Duty::March && soldier.dutyRef == std::to_string(column.id)) {
                soldier.duty = Duty::None;
                soldier.dutyRef.clear();
            }
        return true;
    });
}

bool LogisticsSim::setCampActive(std::size_t index, bool active) {
    if (index >= footholds_.size()) return false;
    auto& camp = footholds_[index];
    if (camp.active == active && (active || camp.occupier.empty())) return false;
    camp.active = active;
    if (!active) {
        clearCampOrders(camp.id);
        camp.occupier.clear();
        camp.guards = 0.0;
        camp.cut = false;
        camp.defendedElsewhere = false;
    } else {
        campGrace_ = true;
    }
    campChanged();
    return true;
}

void LogisticsSim::campDefenses(const std::vector<Vec2>& centers, bool unresolved) {
    for (auto& camp : footholds_) camp.defendedElsewhere = unresolved;
    for (const auto pos : centers) {
        Foothold* nearest = nullptr;
        double best = balance_.footholdReach;
        for (auto& camp : footholds_) {
            if (!camp.active || distance(pos, camp.pos) > best) continue;
            best = distance(pos, camp.pos);
            nearest = &camp;
        }
        if (nearest) nearest->defendedElsewhere = true;
        else for (auto& camp : footholds_) camp.defendedElsewhere = true;
    }
}

// Flood from settlements on unsplit roads. A hostile ring blocks intermediate
// nodes. The starting node may itself be under attack.
std::vector<char> LogisticsSim::campRoads(NodeIndex source) const {
    const auto count = graph_.nodeCount();
    std::vector<char> reachable(count), blocked(count);
    std::vector<NodeIndex> queue;
    for (NodeIndex n = 0; n < count; ++n) {
        const auto pos = graph_.node(n).pos;
        blocked[n] = isOccupied(n) || threat_.enemyPostAt(n) || occupiedCampNear(pos, balance_.footholdReach);
        for (const auto& z : threat_.zones())
            if (!z.skipped && !z.playerHeld && !z.vacant && z.activity > 0 && !friendHoldsZone(z) &&
                balance_.doctrine(z.faction).encircles > 0 && distance(pos, z.center) <= z.radius)
                blocked[n] = true;
    }
    auto add = [&](NodeIndex n) {
        if (n < count && !reachable[n]) {
            reachable[n] = true;
            queue.push_back(n);
        }
    };
    if (source < count) add(source);
    else for (NodeIndex n : ownedSettlements_) if (!isOccupied(n)) add(n);
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto n = queue[i];
        for (const auto edge : graph_.edgesAt(n)) {
            const auto& road = graph_.edge(edge);
            if (road.split) continue;
            const auto other = road.other(n);
            if (!blocked[other]) add(other);
        }
    }
    return reachable;
}

void LogisticsSim::checkCampRoads() {
    if (std::none_of(footholds_.begin(), footholds_.end(), [](const auto& f) { return f.ours(); })) return;
    const auto roads = campRoads(kInvalidNode);
    for (auto& f : footholds_) {
        if (!f.ours()) continue;
        const auto node = graph_.nearestNode(f.pos);
        const bool cut = node >= roads.size() || !roads[node];
        if (f.cut == cut) continue;
        f.cut = cut;
        markProvincesStale();
        influence_.clear();
        rebuildThreat();
    }
}

void LogisticsSim::campChanged() {
    markProvincesStale();
    influence_.clear();
    checkCampRoads();
    for (auto& site : sites_) {
        if (site.owner != "us" || !occupiedCampNear(site.pos, balance_.footholdReach)) continue;
        if (isCombatSiteRole(site.role)) returnTroops(std::floor(site.stage));
        site.owner.clear();
        site.stage = 0;
        site.since = now_;
    }
    rebuildThreat();
}

bool LogisticsSim::campWaits(const Battle& b) const {
    return !b.camp.empty() && b.kind == BattleKind::CheckpointDefense && !b.in3D &&
           b.outcome == BattleOutcome::Ongoing && b.campWait < balance_.awaitPlayerTicks &&
           playerOutdoors_ && distance(playerSpot_, b.pos) <= balance_.awaitPlayerReach;
}

void LogisticsSim::raidCamps(double dt) {
    if (campGrace_ || raidStarted_ || now_ < nextCampRaid_ || balance_.checkpointRaidPerDay <= 0) return;
    for (const auto& f : footholds_) {
        if (!f.ours() || f.defendedElsewhere || campBusy(f)) continue;
        const InfluenceZone* attacker = nullptr;
        bool protectedGround = false;
        for (const auto& z : threat_.zones()) {
            const auto d = distance(z.center, f.pos);
            if (z.skipped || d > z.radius + balance_.frontlineGap) continue;
            if (z.playerHeld && d <= z.radius) protectedGround = true;
            if (z.playerHeld || z.vacant || z.activity <= 0 || friendHoldsZone(z) ||
                balance_.doctrine(z.faction).beasts() || factionDestroyed(z.faction)) continue;
            if (!attacker || z.strength > attacker->strength) attacker = &z;
        }
        if (protectedGround || !attacker) continue;
        if (!rng_.chance(Rng::hazard(balance_.checkpointRaidPerDay * attacker->activity / 24.0, dt))) continue;
        Battle b;
        b.kind = BattleKind::CheckpointDefense;
        b.camp = f.id;
        b.faction = attacker->faction;
        b.pos = f.pos;
        b.minutemen = f.cut ? 2.0 : 3.0;
        b.morale = balance_.moraleMinutemen;
        b.fixedDefense = 0.0;  // an open camp, no checkpoint walls
        b.enemy = enemyTroops(attacker->strength * attacker->activity * balance_.attackPerStrength *
                              balance_.doctrine(b.faction).attackMult) / 2.0;
        raidStarted_ = true;
        nextCampRaid_ = now_ + 6.0;
        startBattle(b);
        break;
    }
}

void LogisticsSim::finishCampBattle(const Battle& b, bool won) {
    const bool assault = b.kind == BattleKind::PostAssault;
    if (assault) returnTroops(b.minutemen);
    returnSynths(b.synths);
    for (auto& camp : footholds_) {
        if (camp.id != b.camp || !camp.active) continue;
        if (!won) {
            camp.occupier = b.faction;
            camp.guards = std::clamp(std::ceil(b.enemy), 1.0, 6.0);
            camp.cut = false;
        } else if (assault) {
            camp.occupier.clear();
            camp.guards = 0;
        }
        campChanged();
        return;
    }
}

bool LogisticsSim::retakeCamp(const std::string& id) {
    for (auto& camp : footholds_) {
        if (camp.id != id || !camp.lost() || campBusy(camp)) continue;
        camp.occupier.clear();
        camp.guards = 0;
        clearCampOrders(id);
        campChanged();
        return true;
    }
    return false;
}

void LogisticsSim::saveCamps(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(std::count_if(footholds_.begin(), footholds_.end(),
                                                 [](const auto& f) { return f.active; })));
    for (const auto& f : footholds_) {
        if (!f.active) continue;
        w.str(f.id);
        w.str(f.occupier);
        w.f64(f.guards);
    }
    w.f64(nextCampRaid_);
}

bool LogisticsSim::loadCamps(ByteReader& r) {
    std::uint32_t count = 0;
    if (!r.count(count, 10000)) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::string id, side;
        double guards = 0;
        if (!r.str(id, 128) || !r.str(side, 128) || !r.f64(guards)) return false;
        for (auto& camp : footholds_) {
            if (camp.id != id) continue;
            camp.active = true;
            camp.occupier = side;
            camp.guards = std::clamp(guards, 0.0, 6.0);
        }
    }
    return r.f64(nextCampRaid_);
}

}  // namespace dplc
