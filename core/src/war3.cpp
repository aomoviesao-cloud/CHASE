// Relief armies, feints, quartermaster:
// an enemy sends help to a battle we drag on, organized enemies feint
// at one place and strike another, and a quartermaster runs supplies to the arsenal so
// the General does not have to. Saved as version 19 (saveV19 / loadV19, appended).

#include <algorithm>
#include <cmath>

#include "dplc/battle.hpp"
#include "ground_travel.hpp"

namespace dplc {

namespace {
constexpr int kSettlementKey = 100000;  // same keys as war2.cpp (zone index, or this + node)

// Our attacks an organized enemy sends help to: its sectors, the settlements it holds,
// its posts.
bool reliefKind(BattleKind k) {
    return k == BattleKind::Assault || k == BattleKind::Liberation || k == BattleKind::PostAssault;
}
bool defendingKind(BattleKind k) {
    return k == BattleKind::ZoneDefense || k == BattleKind::SettlementDefense;
}

double pointToSegmentDistance(Vec2 p, Vec2 a, Vec2 b) {
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;
    if (len2 <= 1e-9) return distance(p, a);
    const double t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / len2, 0.0, 1.0);
    return distance(p, {a.x + dx * t, a.y + dy * t});
}

Vec2 hqPosition(const RoadGraph& g, const std::vector<InfluenceZone>& zones, const std::string& faction) {
    if (sameId(faction, "brotherhood")) {
        const NodeIndex airport = g.find("boston_airport");
        if (airport != kInvalidNode) return g.node(airport).pos;
        for (const auto& z : zones)
            if (sameId(z.id, "boston_airport")) return z.center;
        return {46843.0, -4647.0};
    }
    for (const auto& z : zones)
        if (sameId(z.id, "cit_rotunda")) return z.center;
    const NodeIndex citLair = g.find("cit_rotunda_lair");
    if (citLair != kInvalidNode) return g.node(citLair).pos;
    const NodeIndex cit = g.find("cit_rotunda");
    if (cit != kInvalidNode) return g.node(cit).pos;
    return {-16794.0, -2777.0};
}
}  // namespace

void LogisticsSim::resetV19() {
    reliefs_.clear();
    feints_.clear();
    feintBait_.clear();
    quartermaster_ = false;
    nextSupplyRun_ = 0.0;
    feintsOff_ = false;
}

// ---------------------------------------------------------------- relief armies

double LogisticsSim::reliefOnWay(std::uint32_t battle) const {
    double n = 0.0;
    for (const auto& r : reliefs_)
        if (r.battle == battle && !r.arrived) n += r.troops;
    return n;
}

double LogisticsSim::reliefAway(int zone) const {
    if (zone < 0) return 0.0;
    double share = 0.0;
    for (const auto& r : reliefs_)
        if (r.fromZone == zone) share += r.share;
    return std::clamp(share, 0.0, 0.9);
}

std::vector<LogisticsSim::EnemyReliefView> LogisticsSim::activeEnemyReliefs() const {
    std::vector<EnemyReliefView> out;
    for (const auto& r : reliefs_) {
        if (r.arrived) continue;
        EnemyReliefView v;
        v.battle = r.battle;
        v.fromZone = r.fromZone;
        v.targetZone = r.targetZone;
        v.faction = r.faction;
        if (r.fromZone >= 0) v.fromName = zoneName(r.fromZone);
        else if (r.fromZone == -2) v.fromName = "The Prydwen";
        else if (r.fromZone == -3) v.fromName = "The Institute";
        else if (r.fromPost != kInvalidNode && r.fromPost < graph_.nodeCount())
            v.fromName = nodeDisplayName(r.fromPost);
        else v.fromName = "nearby forces";
        v.troops = r.troops;
        v.fromPos = r.fromPos;
        v.toPos = r.toPos;
        const double span = std::max(0.01, r.arrive - r.departedAt);
        const double t = std::clamp((now_ - r.departedAt) / span, 0.0, 1.0);
        if (r.airOrRelay) {
            v.pos = lerp(r.fromPos, r.toPos, t);
        } else {
            const auto route = groundRoadPath(*this, graph_, r.fromPos, r.toPos);
            if (route.empty()) continue;
            v.pos = roadProgress(route, t);
        }
        v.hoursLeft = std::max(0.0, r.arrive - now_);
        v.seen = r.seen;
        v.airOrRelay = r.airOrRelay;
        out.push_back(std::move(v));
    }
    return out;
}

bool LogisticsSim::pickReliefSource(const std::string& faction, int excludeZone, Vec2 toPos, double enemySize,
                                    bool airOrRelay, ReliefArmy& out) {
    const auto& zones = threat_.zones();
    const Doctrine& d = balance_.doctrine(faction);
    const double maxRange = balance_.reliefRange * std::max(0.1, d.reliefRangeMult);
    const double share = balance_.reliefShare * d.reliefShareMult;

    // 1. Nearest eligible same-faction sector.
    int bestZone = -1;
    double bestZoneDist = 0.0;
    double bestZoneMen = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (zi == excludeZone || z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0 ||
            !sameId(z.faction, faction))
            continue;
        if (zoneInBattle(zi) || reliefAway(zi) >= 0.5 || (!airOrRelay && cutOff(zi))) continue;
        const double dist = distance(z.center, toPos);
        if (dist > maxRange) continue;
        const double men = enemyTroops(z.strength * z.modifier * z.activity * (1.0 - z.suppression) *
                                       balance_.attackPerStrength * d.attackMult) *
                           share * (1.0 - reliefAway(zi));
        if (men < 1.0) continue;
        if (bestZone < 0 || dist < bestZoneDist) {
            if (!airOrRelay && groundRoadPath(*this, graph_, z.center, toPos).empty()) continue;
            bestZone = zi;
            bestZoneDist = dist;
            bestZoneMen = men;
        }
    }

    // 2. Nearest eligible same-faction enemy checkpoint.
    auto& posts = threat_.enemyPosts();
    int bestPostIdx = -1;
    double bestPostDist = 0.0;
    for (std::size_t i = 0; i < posts.size(); ++i) {
        const auto& cp = posts[i];
        if (!sameId(cp.faction, faction) || cp.troops < 2.0 || cp.node >= graph_.nodeCount()) continue;
        bool busy = false;
        for (const auto& b : battles_)
            if (b.outcome == BattleOutcome::Ongoing && b.node == cp.node) {
                busy = true;
                break;
            }
        if (busy) continue;
        const double dist = distance(graph_.node(cp.node).pos, toPos);
        if (dist > maxRange) continue;
        if (bestPostIdx < 0 || dist < bestPostDist) {
            if (!airOrRelay && groundRoadPath(*this, graph_, graph_.node(cp.node).pos, toPos).empty()) continue;
            bestPostIdx = static_cast<int>(i);
            bestPostDist = dist;
        }
    }

    if (bestPostIdx >= 0 && (bestZone < 0 || bestPostDist < bestZoneDist)) {
        auto& cp = posts[static_cast<std::size_t>(bestPostIdx)];
        const double pulled = std::floor(cp.troops * 0.6);
        if (pulled >= 1.0) {
            cp.troops = std::max(0.0, cp.troops - pulled);
            out.fromZone = -1;
            out.fromPost = cp.node;
            out.fromPos = graph_.node(cp.node).pos;
            out.troops = pulled;
            out.share = 0.0;
            out.airOrRelay = airOrRelay;
            return true;
        }
    }

    if (bestZone >= 0) {
        out.fromZone = bestZone;
        out.fromPost = kInvalidNode;
        out.fromPos = zones[static_cast<std::size_t>(bestZone)].center;
        out.troops = std::floor(bestZoneMen);
        out.share = share;
        out.airOrRelay = airOrRelay;
        return true;
    }

    // 3. Intact Brotherhood HQ Vertibird airlift from the Prydwen / Boston Airport.
    if (sameId(faction, "brotherhood") && standingOf("brotherhood") == FactionStanding::Hostile) {
        out.fromZone = -2;
        out.fromPost = kInvalidNode;
        out.fromPos = hqPosition(graph_, zones, "brotherhood");
        out.troops = std::clamp(std::floor(enemySize * 0.35), 3.0, 8.0);
        out.share = 0.0;
        out.airOrRelay = true;
        return true;
    }

    // 4. Intact Institute Molecular Relay from CIT Rotunda.
    if ((sameId(faction, "institute") || sameId(faction, "synths")) &&
        standingOf("institute") == FactionStanding::Hostile) {
        out.fromZone = -3;
        out.fromPost = kInvalidNode;
        out.fromPos = hqPosition(graph_, zones, "institute");
        out.troops = std::clamp(std::floor(enemySize * 0.35), 3.0, 8.0);
        out.share = 0.0;
        out.airOrRelay = true;
        return true;
    }

    return false;
}

void LogisticsSim::dispatchRelief(ReliefArmy r, const Doctrine& d) {
    auto fromName = [&]() -> std::string {
        if (r.fromZone >= 0) return zoneName(r.fromZone);
        if (r.fromZone == -2) return "The Prydwen";
        if (r.fromZone == -3) return "The Institute";
        if (r.fromPost != kInvalidNode && r.fromPost < graph_.nodeCount())
            return nodeDisplayName(r.fromPost);
        return "nearby forces";
    };

    std::vector<Vec2> path;
    double dist = distance(r.fromPos, r.toPos);
    if (!r.airOrRelay) {
        path = groundRoadPath(*this, graph_, r.fromPos, r.toPos);
        if (path.empty()) return;
        dist = 0.0;
        for (std::size_t i = 1; i < path.size(); ++i) dist += distance(path[i - 1], path[i]);
    }
    r.departedAt = now_;
    // The Brotherhood by vertibird (fast), the Institute's synths by relay (at once),
    // the rest on foot.
    r.arrive = d.reliefTeleport
                   ? now_ + 0.1
                   : now_ + std::max(0.25, dist / (balance_.reliefSpeed * std::max(0.1, d.reliefSpeedMult)));

    // Seen on the way: a manned post or foothold of ours near their road out, or recon on them.
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, r.fromPos) <= 10000.0)
            r.seen = true;
    r.seen = r.seen || (r.fromZone >= 0 && intelOn(r.fromZone)) || (r.targetZone >= 0 && intelOn(r.targetZone)) ||
             footholdNear(r.fromPos, 10000.0);
    if (d.reliefTeleport) r.seen = false;  // nobody sees the relay coming

    // Ground checkpoint interception: manned posts along the march corridor delay and weaken ground relief.
    std::string interceptNote;
    if (!r.airOrRelay) {
        const double reach = balance_.checkpointRange * 0.75;
        for (const auto& cp : threat_.checkpoints()) {
            if (!cp.manned() || cp.node >= graph_.nodeCount()) continue;
            const Vec2 cpPos = graph_.node(cp.node).pos;
            bool onRoad = false;
            for (std::size_t i = 1; i < path.size() && !onRoad; ++i) {
                onRoad = pointToSegmentDistance(cpPos, path[i - 1], path[i]) <= reach;
            }
            if (!onRoad) continue;
            const double loss = std::min(r.troops * 0.45, cp.troops * 1.5 + cp.strength * 2.0);
            r.troops -= loss;
            r.arrive += 0.5;
            r.seen = true;
            if (r.troops < 1.0) {
                SimEvent e;
                e.type = EventType::EnemyRelief;
                e.time = now_;
                e.pos = cpPos;
                e.node = cp.node;
                e.zone = r.fromZone;
                e.faction = r.faction;
                e.battle = r.battle;
                e.ours = 0.0;
                e.flag = false;
                e.note = "Our post at " + graph_.node(cp.node).name + " turned back " + r.faction + " relief!";
                emit(std::move(e));
                return;
            }
            if (!interceptNote.empty()) interceptNote += " ";
            interceptNote += "Our post at " + graph_.node(cp.node).name + " intercepted " + r.faction +
                             " relief: delayed and weakened.";
        }
    }

    // Spy sabotage: an arrived agent inside either the target or sending sector jams their radio.
    if (!d.reliefTeleport) {
        bool hasSpy = false;
        for (const auto& j : spyJobs_) {
            if (!agentArrived(j)) continue;
            if ((r.targetZone >= 0 && j.zone == r.targetZone) || (r.fromZone >= 0 && j.zone == r.fromZone)) {
                hasSpy = true;
                break;
            }
        }
        if (hasSpy) {
            r.seen = true;
            r.jammed = true;
            r.arrive = now_ + (r.arrive - now_) * 1.5;
            r.troops = std::max(1.0, std::floor(r.troops * 0.8));
        }
    }

    reliefs_.push_back(r);
    if (r.seen) {
        SimEvent e;
        e.type = EventType::EnemyRelief;
        e.time = now_;
        e.pos = r.fromPos;
        e.zone = r.fromZone;
        e.faction = r.faction;
        e.battle = r.battle;
        e.ours = r.troops;
        e.holdHours = std::max(0.0, r.arrive - now_);
        if (r.airOrRelay && !d.reliefTeleport) {
            e.note = "Scouts: vertibirds from " + fromName() + ", " +
                     std::to_string(static_cast<int>(r.troops)) + " " + r.faction + " coming.";
        } else if (r.battle != 0) {
            e.note = "Scouts: " + std::to_string(static_cast<int>(r.troops)) + " " + r.faction + " leave " +
                     fromName() + " to relieve the battle.";
        } else {
            e.note = "Scouts: " + std::to_string(static_cast<int>(r.troops)) + " " + r.faction + " leave " +
                     fromName() + " to reinforce " + zoneName(r.targetZone) + ".";
        }
        if (!interceptNote.empty()) e.note += " " + interceptNote;
        if (r.jammed) e.note += " (our agent jammed their radio: delayed)";
        emit(std::move(e));
    }
}

void LogisticsSim::stepRelief(double dt) {
    auto& zones = threat_.zones();

    // 1. Reactive relief for ongoing battles.
    for (auto& b : battles_) {
        if (b.outcome != BattleOutcome::Ongoing || !reliefKind(b.kind)) continue;
        const Doctrine& d = balance_.doctrine(b.faction);
        if (d.relief <= 0.0 || factionDestroyed(b.faction)) continue;
        const bool attacked = b.kind == BattleKind::Assault || b.kind == BattleKind::Raid ||
                              b.kind == BattleKind::PostAssault;
        const bool pressured = (b.ours() >= std::max(1.0, b.enemy) * 1.4) ||
                               (b.startEnemy > 0.0 && b.enemy <= b.startEnemy * 0.65);
        const int after = (pressured || (attacked && b.enemyPlan == static_cast<std::uint8_t>(DefensePlan::Hold)))
                              ? 0
                              : balance_.reliefAfterRounds;
        if (std::max(b.round, b.hours) < after) continue;
        int sent = 0;
        for (const auto& r : reliefs_) sent += r.battle == b.id ? 1 : 0;
        const bool airOrRelay = d.reliefTeleport || d.reliefSpeedMult > 1.5;
        if (sent >= balance_.reliefMax || (!airOrRelay && cutOff(b.zone))) continue;
        const double rate = d.relief * (pressured ? 2.5 : 1.0) * (b.in3D ? 2.0 : 1.0);
        if (!rng_.chance(Rng::hazard(rate, dt))) continue;

        ReliefArmy r;
        r.battle = b.id;
        r.targetZone = b.kind == BattleKind::Assault ? b.zone : -1;
        r.faction = b.faction;
        r.toPos = b.pos;
        const int excludeZone = b.kind == BattleKind::Assault ? b.zone : -1;
        const double enemySize = std::max(b.enemy, b.startEnemy);
        if (!pickReliefSource(b.faction, excludeZone, b.pos, enemySize, airOrRelay, r)) continue;
        dispatchRelief(std::move(r), d);
    }

    // 2. Pre-emptive relief when enemies detect our marching armies.
    for (const auto& c : caravans_) {
        if (!c.march || c.marchTarget.empty()) continue;
        const auto kind = static_cast<OrderKind>(std::min<std::uint8_t>(c.marchKind, 4));
        if (kind == OrderKind::Liberation || kind == OrderKind::Post) continue;
        const int zi = findZone(c.marchTarget);
        if (zi < 0 || static_cast<std::size_t>(zi) >= zones.size()) continue;
        const auto& z = zones[static_cast<std::size_t>(zi)];
        if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0 || zoneInBattle(zi)) continue;
        const Doctrine& d = balance_.doctrine(z.faction);
        if (d.relief <= 0.0 || factionDestroyed(z.faction)) continue;
        const bool alreadyComing = std::any_of(reliefs_.begin(), reliefs_.end(), [&](const ReliefArmy& r) {
            return !r.arrived && r.battle == 0 && r.targetZone == zi;
        });
        if (alreadyComing) continue;
        const bool detected =
            (d.aerialRecon && rng_.chance(Rng::hazard(effectiveAerialReconChance() * 0.5, dt))) ||
            (d.spies && enemySpies_ > 0.0 &&
             rng_.chance(Rng::hazard(std::min(0.5, enemySpies_) * weatherVisibilityFactor(), dt)));
        if (!detected) continue;
        const bool airOrRelay = d.reliefTeleport || d.reliefSpeedMult > 1.5;
        if (!airOrRelay && cutOff(zi)) continue;

        ReliefArmy r;
        r.battle = 0;
        r.targetZone = zi;
        r.faction = z.faction;
        r.toPos = z.center;
        const double enemySize = enemyTroops(z.strength * z.modifier * z.activity * (1.0 - z.suppression) *
                                             balance_.attackPerStrength * d.attackMult);
        if (!pickReliefSource(z.faction, zi, z.center, enemySize, airOrRelay, r)) continue;
        dispatchRelief(std::move(r), d);
    }

    // 3. Arrivals.
    auto fromNameOf = [&](const ReliefArmy& r) -> std::string {
        if (r.fromZone >= 0) return zoneName(r.fromZone);
        if (r.fromZone == -2) return "The Prydwen";
        if (r.fromZone == -3) return "The Institute";
        if (r.fromPost != kInvalidNode && r.fromPost < graph_.nodeCount())
            return nodeDisplayName(r.fromPost);
        return "nearby forces";
    };

    for (std::size_t ri = 0; ri < reliefs_.size(); ++ri) {
        auto& r = reliefs_[ri];
        if (r.arrived || r.arrive > now_) continue;
        r.arrived = true;
        Battle* activeBattle = nullptr;
        if (r.battle != 0) {
            for (auto& b : battles_) {
                if (b.id == r.battle && b.outcome == BattleOutcome::Ongoing) {
                    activeBattle = &b;
                    break;
                }
            }
        }
        if (activeBattle) {
            Battle& b = *activeBattle;
            b.enemy += r.troops;
            b.startEnemy += r.troops;
            b.enemyMorale = std::min(100.0, b.enemyMorale + 10.0);
            b.note = "Enemy reinforcements join the fight.";
            SimEvent e;
            e.type = EventType::EnemyRelief;
            e.time = now_;
            e.pos = b.pos;
            e.zone = r.fromZone;
            e.faction = b.faction;
            e.battle = b.id;
            e.ours = r.troops;
            e.flag = true;
            e.note = std::to_string(static_cast<int>(r.troops)) + " " + b.faction + " from " + fromNameOf(r) +
                     " reach battle #" + std::to_string(b.id) + ".";
            emit(std::move(e));
        } else {
            r.battle = 0;
            if (r.targetZone >= 0 && static_cast<std::size_t>(r.targetZone) < zones.size()) {
                auto& z = zones[static_cast<std::size_t>(r.targetZone)];
                const std::string fac = r.faction.empty() ? z.faction : r.faction;
                if (z.playerHeld && !z.underAttack && !zoneInBattle(r.targetZone) && !leftToOtherWar(r.targetZone)) {
                    if (r.troops >= std::max(2.0, z.garrison * 0.85)) {
                        Battle cb;
                        cb.kind = BattleKind::ZoneDefense;
                        cb.zone = r.targetZone;
                        cb.faction = fac;
                        cb.pos = z.center;
                        cb.minutemen = z.garrison;
                        z.garrison = 0.0;
                        z.underAttack = true;
                        cb.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
                        cb.supply = supplyAt(z.center);
                        cb.artillery = artilleryAt(z.center);
                        cb.fixedDefense = zoneDefense(r.targetZone);
                        if (z.defensePlan == static_cast<std::uint8_t>(BattlePlan::Barrage))
                            cb.fixedDefense = std::max(0.0, cb.fixedDefense - cb.artillery);
                        cb.enemy = r.troops;
                        cb.plan = static_cast<BattlePlan>(std::min<std::uint8_t>(z.defensePlan, kBattlePlanCount - 1));
                        cb.note = "Enemy relief arrived after the fall and launched a counterattack!";
                        const std::uint32_t bid = startBattle(cb);
                        SimEvent e;
                        e.type = EventType::EnemyRelief;
                        e.time = now_;
                        e.pos = z.center;
                        e.zone = r.fromZone;
                        e.faction = fac;
                        e.battle = bid;
                        e.ours = r.troops;
                        e.flag = false;
                        e.note = std::to_string(static_cast<int>(r.troops)) + " " + fac +
                                 " relief arrived after " + zoneName(r.targetZone) + " fell and counterattacked!";
                        emit(std::move(e));
                    } else {
                        SimEvent e;
                        e.type = EventType::EnemyRelief;
                        e.time = now_;
                        e.pos = z.center;
                        e.zone = r.fromZone;
                        e.faction = fac;
                        e.ours = r.troops;
                        e.flag = false;
                        e.note = std::to_string(static_cast<int>(r.troops)) + " " + fac + " relief saw " +
                                 zoneName(r.targetZone) + " had fallen and pulled back.";
                        emit(std::move(e));
                    }
                }
            }
        }
    }

    // 4. Clean up arrived reliefs whose battles are no longer ongoing.
    reliefs_.erase(std::remove_if(reliefs_.begin(), reliefs_.end(), [&](const ReliefArmy& r) {
                       if (!r.arrived) return false;
                       if (r.battle == 0) return true;
                       const Battle* b = battle(r.battle);
                       return !b || b->outcome != BattleOutcome::Ongoing;
                   }),
                   reliefs_.end());
}

// ---------------------------------------------------------------- feints

double LogisticsSim::feintBait(const std::string& faction) const {
    for (const auto& f : feintBait_)
        if (sameId(f.first, faction)) return f.second;
    return 0.5;
}

int LogisticsSim::feintAt(int key) const {
    for (auto it = feints_.rbegin(); it != feints_.rend(); ++it)
        if (it->fakeKey == key) return it->known ? 2 : 1;
    return 0;
}

double LogisticsSim::planFeint(const std::string& faction, int key, int fromZone, Vec2 pos) {
    if (feintsOff_ || factionDestroyed(faction)) return 1.0;  // real strike or remnant
    const Doctrine& d = balance_.doctrine(faction);
    if (d.feint <= 0.0 || fromZone < 0) return 1.0;
    for (const auto& f : feints_)
        if (sameId(f.faction, faction) && now_ < f.realAt) return 1.0;  // one at a time
    if (!rng_.chance(std::clamp(d.feint * (0.5 + feintBait(faction)), 0.0, 0.95))) return 1.0;
    auto& zones = threat_.zones();
    // The real target: another place of ours in reach. Their spies show them the
    // weakest; without them they guess.
    struct Target { int key; double defense; };
    std::vector<Target> targets;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (zi == key || !z.playerHeld || z.skipped || z.underAttack || zoneInBattle(zi) ||
            !sameId(z.faction, faction))
            continue;
        if (distance(z.center, pos) > balance_.feintRange) continue;
        targets.push_back({zi, zoneDefense(zi)});
    }
    const auto& from = zones[static_cast<std::size_t>(fromZone)];
    for (const auto& s : settlements_) {
        const int k = kSettlementKey + static_cast<int>(s.node);
        if (k == key || s.occupied || s.underAttack || settlementInBattle(s.node)) continue;
        if (std::find(ownedSettlements_.begin(), ownedSettlements_.end(), s.node) == ownedSettlements_.end()) continue;
        const Vec2 p = graph_.node(s.node).pos;
        if (distance(p, pos) > balance_.feintRange || distance(p, from.center) > balance_.feintRange + from.radius) continue;
        targets.push_back({k, settlementDefense(s)});
    }
    if (targets.empty()) return 1.0;
    std::size_t pick = static_cast<std::size_t>(rng_.uniform() * targets.size()) % targets.size();
    // Their spies show them our weakest place, or (the Brotherhood) their vertibirds do.
    if ((d.spies && rng_.chance(std::min(0.9, enemySpies_ * 2.0))) ||
        (d.aerialRecon && !factionDestroyed(faction) && rng_.chance(effectiveAerialReconChance())))
        pick = static_cast<std::size_t>(std::min_element(targets.begin(), targets.end(),
                                                         [](const Target& a, const Target& b) {
                                                             return a.defense < b.defense;
                                                         }) -
                                        targets.begin());
    FeintPlan f;
    f.faction = faction;
    f.fakeKey = key;
    f.realKey = targets[pick].key;
    f.fromZone = fromZone;
    f.realAt = now_ + balance_.feintDelayHours;
    // Seen through: a manned post or foothold of ours near the feint, or recon on the sector.
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, pos) <= 8000.0)
            f.known = true;
    f.known = f.known || intelOn(fromZone) || footholdNear(pos, 8000.0);
    // Unless it was seen through, the automatic garrisons take the bait: half the
    // real target's garrison hurries to the feint (never across an encirclement).
    if (autoGarrison_ && !f.known && key >= 0 && f.realKey >= 0 &&
        f.realKey < kSettlementKey && key < kSettlementKey &&
        !cutOff(key) && !cutOff(f.realKey)) {
        auto& real = zones[static_cast<std::size_t>(f.realKey)];
        const double moved = std::floor(real.garrison * 0.5);
        if (moved >= 1.0) {
            real.garrison -= moved;
            zones[static_cast<std::size_t>(key)].garrison += moved;
            f.baited = true;
            for (const int zi : {f.realKey, key}) {
                const auto& z = zones[static_cast<std::size_t>(zi)];
                SimEvent e;
                e.type = EventType::GarrisonMoved;
                e.time = now_;
                e.zone = zi;
                e.pos = z.center;
                e.faction = z.faction;
                e.ours = zi == key ? moved : -moved;
                e.holdHours = z.garrison;
                e.flag = isFrontline(zi);
                e.note = "feint bait: " + zoneName(f.realKey) + " -> " + zoneName(key);
                emit(std::move(e));
            }
        }
    }
    feints_.push_back(f);
    return balance_.feintPower;
}

void LogisticsSim::tookBait(int key) {
    for (auto& f : feints_)
        if (f.fakeKey == key && now_ < f.realAt + 1.0) f.baited = true;
}

void LogisticsSim::stepFeints() {
    auto& zones = threat_.zones();
    for (auto& f : feints_) {
        if (f.realAt > now_ || f.realKey < 0) continue;
        const int realKey = f.realKey;
        f.realKey = -1;  // fired (the record stays a while for feintAt)
        if (factionDestroyed(f.faction)) continue;
        // The enemy learns: a bait taken makes the next feint likelier.
        bool found = false;
        for (auto& b : feintBait_)
            if (sameId(b.first, f.faction)) {
                b.second = std::clamp(b.second + (f.baited ? 0.15 : -0.1), 0.0, 1.0);
                found = true;
            }
        if (!found) feintBait_.emplace_back(f.faction, std::clamp(0.5 + (f.baited ? 0.15 : -0.1), 0.0, 1.0));
        if (f.fromZone < 0 || static_cast<std::size_t>(f.fromZone) >= zones.size()) continue;
        const auto& from = zones[static_cast<std::size_t>(f.fromZone)];
        if (from.playerHeld || from.skipped || from.vacant || from.activity <= 0.0) continue;
        SimEvent e;
        e.type = EventType::FeintRevealed;
        e.time = now_;
        e.faction = f.faction;
        e.flag = f.known;
        if (realKey < kSettlementKey) {
            if (static_cast<std::size_t>(realKey) >= zones.size()) continue;
            auto& z = zones[static_cast<std::size_t>(realKey)];
            if (!z.playerHeld || z.skipped || z.underAttack || zoneInBattle(realKey) || leftToOtherWar(realKey)) continue;
            e.zone = realKey;
            e.pos = z.center;
            e.note = "It was a feint! The " + f.faction + " strike " + zoneName(realKey) + ".";
            emit(std::move(e));
            feintsOff_ = true;
            startZoneAttack(realKey, 1.0);
            feintsOff_ = false;
        } else {
            const auto node = static_cast<NodeIndex>(realKey - kSettlementKey);
            SettlementState* s = nullptr;
            for (auto& st : settlements_)
                if (st.node == node) s = &st;
            if (!s || s->occupied || s->underAttack || settlementInBattle(node) || settlementLeftToOtherWar(node)) continue;
            e.node = node;
            e.zone = f.fromZone;
            e.pos = graph_.node(node).pos;
            e.note = "It was a feint! The " + f.faction + " strike " + graph_.node(node).name + ".";
            emit(std::move(e));
            feintsOff_ = true;
            startSettlementAttack(*s, f.fromZone);
            feintsOff_ = false;
        }
    }
    feints_.erase(std::remove_if(feints_.begin(), feints_.end(),
                                 [&](const FeintPlan& f) { return f.realKey < 0 && now_ > f.realAt + 24.0; }),
                  feints_.end());
}

void LogisticsSim::battleStartedV19(Battle& b) {
    if (reliefKind(b.kind) && b.zone >= 0) {
        for (auto& r : reliefs_) {
            if (!r.arrived && r.battle == 0 && r.targetZone == b.zone && sameId(r.faction, b.faction)) {
                r.battle = b.id;
                r.toPos = b.pos;
            }
        }
    }
    if (!defendingKind(b.kind)) return;
    const int key = b.kind == BattleKind::SettlementDefense ? kSettlementKey + static_cast<int>(b.node) : b.zone;
    if (feintAt(key) == 0) return;
    // A feint: a few men who shoot for a while and fall back.
    b.enemyMorale = std::min(b.enemyMorale, 20.0);
}

void LogisticsSim::battleEndedV19(const Battle& b) {
    for (auto& r : reliefs_) {
        if (r.battle == b.id && !r.arrived) {
            r.battle = 0;
            if (b.kind == BattleKind::Assault && b.zone >= 0) r.targetZone = b.zone;
        }
    }
    reliefs_.erase(std::remove_if(reliefs_.begin(), reliefs_.end(),
                                  [&](const ReliefArmy& r) { return r.battle == b.id && r.arrived; }),
                   reliefs_.end());
}

// ---------------------------------------------------------------- quartermaster

std::vector<std::string> LogisticsSim::nextSupplyRuns() {
    std::vector<std::string> out;
    if (!quartermaster_) return out;
    const NodeIndex arsenal = graph_.find(balance_.artilleryNode);
    if (arsenal == kInvalidNode || isOccupied(arsenal) ||
        std::find(ownedSettlements_.begin(), ownedSettlements_.end(), arsenal) == ownedSettlements_.end())
        return out;
    // Due every supplyRunHours; a low arsenal calls the next run in early.
    const bool low = supplies_ < balance_.supplyRunLow;
    const GameHours due = low ? nextSupplyRun_ - balance_.supplyRunHours * 0.75 : nextSupplyRun_;
    if (now_ < due || now_ < supplyRetryAt_) return out;
    struct Option { NodeIndex node; double cost; int men; };
    std::vector<Option> options;
    for (const NodeIndex n : ownedSettlements_) {
        if (n == arsenal || n >= graph_.nodeCount() || isOccupied(n) || settlementInBattle(n)) continue;
        bool attacked = false;
        for (const auto& s : settlements_)
            attacked |= s.node == n && s.underAttack;
        if (attacked) continue;
        bool dup = false;
        for (const auto& o : options) dup |= o.node == n;
        if (dup) continue;
        const auto route = planRoute(graph_.node(n).id, balance_.artilleryNode, CarrierKind::Brahmin);
        if (!route || route->empty()) continue;
        options.push_back({n, route->cost, autoConvoyEscort(*route)});
    }
    // No settlement can reach the arsenal: the run stays due (no cooldown burnt), but the
    // routes are planned again only after a game hour, not on every tick (seen 2026-11-27:
    // a route from each of 24 settlements every tick, ~100 ms a tick).
    if (options.empty()) {
        supplyRetryAt_ = now_ + 1.0;
        return out;
    }
    std::sort(options.begin(), options.end(), [](const Option& a, const Option& b) { return a.cost < b.cost; });
    // Each run takes the men its worst road needs (autoConvoyEscort), one run after another
    // out of what the reserve can spare: a run it cannot man waits. The game layer sends
    // each with supplyRunEscortFor its origin.
    double reserve = autoConvoySpareMen();
    supplyRunMen_.clear();
    for (const auto& o : options) {
        if (o.men < 0 || o.men > reserve) continue;
        reserve -= o.men;
        out.push_back(graph_.node(o.node).id);
        supplyRunMen_.emplace_back(out.back(), static_cast<double>(o.men));
    }
    if (out.empty()) {  // every run held for want of an escort: tried again later
        supplyRetryAt_ = now_ + balance_.autoConvoyRetryHours;
        return out;
    }
    nextSupplyRun_ = now_ + balance_.supplyRunHours;
    return out;
}

double LogisticsSim::supplyRunEscortFor(const std::string& originId) const {
    for (const auto& [origin, men] : supplyRunMen_)
        if (sameId(origin, originId)) return men;
    return 0.0;
}

// ---------------------------------------------------------------- the step

void LogisticsSim::stepV19(double dt) {
    stepRelief(dt);
    stepFeints();
    stepOurReliefs();  // war2.cpp
}

// ---------------------------------------------------------------- save v19

void LogisticsSim::saveV19(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(reliefs_.size()));
    for (const auto& r : reliefs_) {
        w.u32(r.battle);
        w.u32(static_cast<std::uint32_t>(r.fromZone + 1));
        w.f64(r.troops);
        w.f64(r.share);
        w.f64(r.arrive);
        w.u8(static_cast<std::uint8_t>((r.arrived ? 1 : 0) | (r.seen ? 2 : 0)));
    }
    w.u32(static_cast<std::uint32_t>(feints_.size()));
    for (const auto& f : feints_) {
        w.str(f.faction);
        w.u32(static_cast<std::uint32_t>(f.fakeKey + 1));
        w.u32(static_cast<std::uint32_t>(f.realKey + 1));
        w.u32(static_cast<std::uint32_t>(f.fromZone + 1));
        w.f64(f.realAt);
        w.u8(static_cast<std::uint8_t>((f.known ? 1 : 0) | (f.baited ? 2 : 0)));
    }
    w.u32(static_cast<std::uint32_t>(feintBait_.size()));
    for (const auto& b : feintBait_) {
        w.str(b.first);
        w.f64(b.second);
    }
    w.u8(quartermaster_ ? 1 : 0);
    w.f64(nextSupplyRun_);
}

bool LogisticsSim::loadV19(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    const auto& zones = threat_.zones();
    for (std::uint32_t i = 0; i < n; ++i) {
        ReliefArmy a;
        std::uint32_t from = 0;
        std::uint8_t flags = 0;
        if (!r.u32(a.battle) || !r.u32(from) || !r.f64(a.troops) || !r.f64(a.share) || !r.f64(a.arrive) || !r.u8(flags))
            return false;
        a.fromZone = static_cast<int>(from) - 1;
        a.arrived = (flags & 1) != 0;
        a.seen = (flags & 2) != 0;
        a.share = std::clamp(a.share, 0.0, 0.9);
        a.departedAt = std::max(0.0, a.arrive - 1.0);
        if (const Battle* b = battle(a.battle)) {
            a.targetZone = b->kind == BattleKind::Assault ? b->zone : -1;
            a.faction = b->faction;
            a.toPos = b->pos;
            const Doctrine& d = balance_.doctrine(a.faction);
            a.airOrRelay = d.reliefTeleport || d.reliefSpeedMult > 1.5;
        }
        if (a.fromZone >= 0 && static_cast<std::size_t>(a.fromZone) < zones.size()) {
            a.fromPos = zones[static_cast<std::size_t>(a.fromZone)].center;
            if (a.faction.empty()) a.faction = zones[static_cast<std::size_t>(a.fromZone)].faction;
        } else if (a.fromZone == -2) {
            a.fromPos = hqPosition(graph_, zones, "brotherhood");
            a.airOrRelay = true;
            if (a.faction.empty()) a.faction = "brotherhood";
        } else if (a.fromZone == -3) {
            a.fromPos = hqPosition(graph_, zones, "institute");
            a.airOrRelay = true;
            if (a.faction.empty()) a.faction = "institute";
        }
        reliefs_.push_back(a);
    }
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        FeintPlan f;
        std::uint32_t fake = 0, real = 0, from = 0;
        std::uint8_t flags = 0;
        if (!r.str(f.faction, 64) || !r.u32(fake) || !r.u32(real) || !r.u32(from) || !r.f64(f.realAt) || !r.u8(flags))
            return false;
        f.fakeKey = static_cast<int>(fake) - 1;
        f.realKey = static_cast<int>(real) - 1;
        f.fromZone = static_cast<int>(from) - 1;
        f.known = (flags & 1) != 0;
        f.baited = (flags & 2) != 0;
        feints_.push_back(f);
    }
    if (!r.count(n, 1000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string faction;
        double bait = 0.5;
        if (!r.str(faction, 64) || !r.f64(bait)) return false;
        feintBait_.emplace_back(faction, std::clamp(bait, 0.0, 1.0));
    }
    std::uint8_t qm = 0;
    if (!r.u8(qm) || !r.f64(nextSupplyRun_)) return false;
    quartermaster_ = qm != 0;
    return true;
}

}  // namespace dplc
