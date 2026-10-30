#include "dplc/sim.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace dplc {

namespace {
constexpr double kEps = 1e-9;
}

LogisticsSim::LogisticsSim(const RoadGraph& graph, const Balance& balance, std::uint64_t seed)
    : graph_(graph), balance_(balance), threat_(graph, balance), rng_(seed) {
    threat_.rebuild();
}

// ---------------------------------------------------------------- commands

std::optional<Route> LogisticsSim::planRoute(const std::string& originId, const std::string& destId,
                                             CarrierKind carrier) const {
    const NodeIndex a = graph_.find(originId);
    const NodeIndex b = graph_.find(destId);
    if (a == kInvalidNode || b == kInvalidNode) return std::nullopt;
    const double mult = balance_.carrier(carrier).speedMult;
    auto speed = [&](RoadKind r) { return balance_.speed(r) * mult; };
    auto cost = [&](EdgeIndex e, double hours) {
        return hours * (1.0 + balance_.riskAversion * threat_.edgeThreat(e));
    };
    return graph_.findRoute(a, b, speed, cost);
}

double escortPower(const Balance& b, const EscortSpec& e) {
    const double minutemen = std::max(0.0, e.minutemen);
    const double synths = std::max(0.0, e.synths);
    const double settlers = std::max(0.0, e.settlers);
    const double level = std::max(1, e.playerLevel);
    const double perMinuteman = (b.escortSoldierPower + b.escortPerLevel * level) *
                                (1.0 + std::clamp(e.progressBonus, 0.0, 1.0) * b.escortProgressBonus);
    const double perSynth = b.escortSynthPower + b.escortPerLevel * level;
    const double perSettler = b.escortSettlerPower + b.escortPerLevel * level * 0.5;
    const double settlerGear = std::min(std::max(0.0, e.settlerGear), b.escortGearCap * settlers);
    const double kit = std::min(std::max(0.0, e.gear), b.escortGearCap * (minutemen + synths + settlers));
    return minutemen * perMinuteman + synths * perSynth + settlers * perSettler + settlerGear + kit;
}

double escortMorale(const Balance& b, const EscortSpec& e) {
    const double minutemen = std::max(0.0, e.minutemen);
    const double settlers = std::max(0.0, e.settlers);
    const double people = minutemen + settlers + std::max(0.0, e.synths);
    const double humans = minutemen + settlers;
    if (humans <= 0.0) return 100.0;  // synths alone (or nobody): no fear
    double m = (minutemen * (b.moraleMinutemen + std::clamp(e.progressBonus, 0.0, 1.0) * b.moraleProgressBonus) +
                settlers * b.moraleSettler) / humans;
    if (minutemen > 0.0 && e.synths > 0.0) m -= b.moraleMixedPenalty;
    if (b.escortGearCap > 0.0) {
        const double gearEach = (std::max(0.0, e.gear) + std::max(0.0, e.settlerGear)) / people;
        m += b.moraleGearBonus * std::min(1.0, gearEach / b.escortGearCap);
    }
    return std::clamp(m, 0.0, 100.0);
}

double moraleFactor(double morale) {
    return 0.75 + 0.5 * std::clamp(morale, 0.0, 100.0) / 100.0;
}

// ---------------------------------------------------------------- quest factions

namespace {
bool isQuestFaction(const std::string& f) {
    return sameId(f, "brotherhood") || sameId(f, "railroad") || sameId(f, "institute");
}
}  // namespace

FactionStanding LogisticsSim::standingOf(const std::string& f) const {
    for (const auto& s : factions_)
        if (sameId(s.id, f)) return s.standing;
    return FactionStanding::Absent;
}

const FactionState* LogisticsSim::faction(const std::string& f) const {
    for (const auto& s : factions_)
        if (sameId(s.id, f)) return &s;
    return nullptr;
}

void LogisticsSim::setFactionStanding(const std::string& f, FactionStanding standing) {
    FactionState* state = nullptr;
    for (auto& s : factions_)
        if (sameId(s.id, f)) state = &s;
    if (!state) {
        factions_.push_back({f, FactionStanding::Absent, 0.0});
        state = &factions_.back();
    }
    if (standing == FactionStanding::Destroyed && state->standing != FactionStanding::Destroyed)
        state->remnant = 1.0;  // the troops left outside when it fell
    if (standing != FactionStanding::Destroyed) state->remnant = 0.0;
    state->standing = standing;
    updateZoneActivity();
}

void LogisticsSim::updateZoneActivity() {
    bool changed = false;
    for (auto& z : threat_.zones()) {
        double a = 1.0;
        if (isQuestFaction(z.faction)) {
            const FactionState* s = faction(z.faction);
            const FactionStanding st = s ? s->standing : FactionStanding::Absent;
            a = st == FactionStanding::Hostile ? 1.0 : st == FactionStanding::Destroyed ? s->remnant : 0.0;
        }
        if (std::fabs(a - z.activity) > 0.01 || (a == 0.0) != (z.activity == 0.0)) {
            z.activity = a;
            changed = true;
        }
    }
    if (changed) threat_.rebuild();
}

void LogisticsSim::stepFactions(double dt) {
    bool fading = false;
    for (auto& s : factions_) {
        if (s.standing != FactionStanding::Destroyed || s.remnant <= 0.0) continue;
        s.remnant = std::max(0.0, s.remnant - dt / 24.0 * balance_.remnantDecayPerDay);
        fading = true;
    }
    if (fading) updateZoneActivity();
}

double LogisticsSim::ambushRateFactor(const RoadEdge& edge) const {
    double f = 1.0;
    if (standingOf("railroad") == FactionStanding::Friendly) f *= 1.0 - balance_.railroadIntel;
    if (standingOf("brotherhood") == FactionStanding::Friendly && edge.road == RoadKind::Highway)
        f *= 1.0 - balance_.bosPatrolCover;
    return std::max(0.0, f);
}

bool LogisticsSim::artilleryCovers(Vec2 p) const {
    if (!artillery_) return false;
    const NodeIndex n = graph_.find(balance_.artilleryNode);
    return n != kInvalidNode && distance(graph_.node(n).pos, p) <= balance_.artilleryRange;
}

void LogisticsSim::returnSynths(double n) {
    synths_ = std::min(balance_.synthCap, synths_ + std::max(0.0, n));
}

DispatchResult LogisticsSim::dispatch(const DispatchOrder& order) {
    DispatchResult result;
    const NodeIndex a = graph_.find(order.originId);
    const NodeIndex b = graph_.find(order.destinationId);
    if (a == kInvalidNode || b == kInvalidNode) {
        result.error = DispatchError::UnknownNode;
        return result;
    }
    if (a == b) {
        result.error = DispatchError::SameNode;
        return result;
    }
    if (order.carrierCount == 0) {
        result.error = DispatchError::NoCarriers;
        return result;
    }
    if (order.cargo.empty()) {
        result.error = DispatchError::EmptyCargo;
        return result;
    }
    const CarrierSpec& spec = balance_.carrier(order.carrier);
    if (order.cargo.totalWeight() > spec.capacity * order.carrierCount + kEps) {
        result.error = DispatchError::OverCapacity;
        return result;
    }
    auto route = planRoute(order.originId, order.destinationId, order.carrier);
    if (!route || route->empty()) {
        result.error = DispatchError::NoRoute;
        return result;
    }

    Caravan c;
    c.id = nextCaravanId_++;
    c.label = order.label;
    c.origin = a;
    c.destination = b;
    c.route = std::move(*route);
    c.carrier = order.carrier;
    c.carrierCount = order.carrierCount;
    c.morale = std::clamp(order.morale, 0.0, 100.0);
    c.escortPower = std::max(0.0, order.escortPower) * moraleFactor(c.morale);
    c.escortTroops = std::clamp(order.escortTroops, 0.0, manpower_);  // soldiers leave the pool
    manpower_ -= c.escortTroops;
    c.escortSynths = std::clamp(order.escortSynths, 0.0, synths_);
    synths_ -= c.escortSynths;
    c.cargo = order.cargo;
    c.cargo.compact();
    c.departedAt = now_;

    for (const auto& step : c.route.steps)
        result.plannedHours +=
            graph_.edge(step.edge).length / (balance_.speed(graph_.edge(step.edge).road) * spec.speedMult);
    result.id = c.id;

    SimEvent e;
    e.type = EventType::Departed;
    e.caravan = c.id;
    e.time = now_;
    e.pos = graph_.node(a).pos;
    e.node = a;
    emit(std::move(e));

    ++stats_.dispatched;
    caravans_.push_back(std::move(c));
    return result;
}

bool LogisticsSim::cancel(CaravanId id) {
    Caravan* c = findCaravan(id);
    if (!c || c->state != CaravanState::EnRoute) return false;
    SimEvent e;
    e.type = EventType::Cancelled;
    e.caravan = id;
    e.time = now_;
    e.pos = caravanPos(*c);
    e.node = c->origin;
    e.cargo = c->cargo;
    emit(std::move(e));
    returnTroops(c->escortTroops);
    returnSynths(c->escortSynths);
    finished_.push_back(id);
    removeFinished();
    return true;
}

bool LogisticsSim::playerEngaged(CaravanId id) {
    Caravan* c = findCaravan(id);
    if (!c || c->state != CaravanState::UnderAttack) return false;
    c->state = CaravanState::Relieved;
    return true;
}

bool LogisticsSim::resolveByPlayer(CaravanId id, bool won, double survival) {
    Caravan* c = findCaravan(id);
    if (!c || (c->state != CaravanState::Relieved && c->state != CaravanState::UnderAttack))
        return false;
    resolveAmbush(*c, won, std::clamp(survival, 0.0, 1.0), now_);
    removeFinished();
    return true;
}

GameHours sosTravelHours(const Balance& b, double distance, double timescale) {
    if (!(distance >= 0.0) || !(timescale > 0.0) || !(b.sosRunSpeed > 0.0))
        return b.sosUnknownTravelHours;
    const double realSeconds = distance * b.sosPathFactor / b.sosRunSpeed;
    return realSeconds * timescale / 3600.0;
}

GameHours sosHoldHours(const Balance& b, GameHours travelHours, double winChance) {
    const double strength = 2.0 * std::clamp(winChance, 0.0, 1.0);
    return std::clamp(std::max(0.0, travelHours) * b.sosHoldMargin * strength, b.minHoldHours,
                      b.maxHoldHours);
}

std::optional<GameHours> LogisticsSim::setSOSDistance(CaravanId id, double distance,
                                                      double timescale) {
    Caravan* c = findCaravan(id);
    if (!c || c->state != CaravanState::UnderAttack) return std::nullopt;
    const GameHours hold = sosHoldHours(balance_, sosTravelHours(balance_, distance, timescale),
                                        c->winChance);
    c->attackDeadline = now_ + hold;
    return hold;
}

std::optional<CheckpointId> LogisticsSim::addCheckpoint(const std::string& nodeId, double strength) {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode) return std::nullopt;
    for (const auto& cp : threat_.checkpoints())
        if (cp.node == n) return std::nullopt;  // one checkpoint per node
    Checkpoint cp;
    cp.id = nextCheckpointId_++;
    cp.node = n;
    cp.strength = std::clamp(strength, 0.0, 1.0);
    threat_.checkpoints().push_back(cp);
    threat_.rebuild();
    return cp.id;
}

bool LogisticsSim::removeCheckpoint(CheckpointId id) {
    auto& cps = threat_.checkpoints();
    auto it = std::find_if(cps.begin(), cps.end(), [&](const Checkpoint& c) { return c.id == id; });
    if (it == cps.end()) return false;
    cps.erase(it);
    threat_.rebuild();
    return true;
}

bool LogisticsSim::setZoneModifier(const std::string& zoneId, double modifier) {
    for (auto& z : threat_.zones()) {
        if (sameId(z.id, zoneId)) {
            z.modifier = std::max(0.0, modifier);  // stays until changed again
            threat_.rebuild();
            return true;
        }
    }
    return false;
}

int LogisticsSim::zoneOfLair(NodeIndex lair) const {
    if (lair == kInvalidNode || lair >= graph_.nodeCount()) return -1;
    const RoadNode& node = graph_.node(lair);
    if (node.kind != NodeKind::Lair) return -1;
    const auto& zones = threat_.zones();
    if (!node.zone.empty()) {
        for (std::size_t i = 0; i < zones.size(); ++i)
            if (sameId(zones[i].id, node.zone)) return static_cast<int>(i);
        return -1;
    }
    // No "zone" in roads.json: the nearest zone of the lair's faction that covers it.
    int best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const double d = distance(zones[i].center, node.pos);
        if (!sameId(zones[i].faction, node.faction) || d > zones[i].radius) continue;
        if (best < 0 || d < bestDist) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    return best;
}

int LogisticsSim::findZone(const std::string& zoneId) const {
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (sameId(zones[i].id, zoneId)) return static_cast<int>(i);
    return -1;
}

// ---------------------------------------------------------------- war layer

bool LogisticsSim::lairCleared(const std::string& lairId, bool decisive) {
    const int zi = zoneOfLair(graph_.find(lairId));
    if (zi < 0) return false;
    auto& zones = threat_.zones();
    auto& z = zones[static_cast<std::size_t>(zi)];
    if (z.playerHeld) return false;
    const Doctrine& d = balance_.doctrine(z.faction);
    const bool routed = decisive && d.retreatShare > 0.0;  // only armies can rout

    if (!routed && d.retreatShare > 0.0) {
        // Orderly retreat: part of the strength regroups in the faction's nearest sector.
        int best = -1;
        double bestDist = 0.0;
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& o = zones[i];
            if (static_cast<int>(i) == zi || o.playerHeld || !sameId(o.faction, z.faction)) continue;
            const double dist = distance(o.center, z.center);
            if (best < 0 || dist < bestDist) {
                best = static_cast<int>(i);
                bestDist = dist;
            }
        }
        if (best >= 0) {
            auto& o = zones[static_cast<std::size_t>(best)];
            const double moved = d.retreatShare * z.strength * z.modifier;
            if (o.strength > 0.0)
                o.modifier = std::min(balance_.maxZoneModifier, o.modifier + moved / o.strength);
        }
    }

    z.playerHeld = true;
    z.underAttack = false;
    z.playerDefending = false;
    z.modifier = routed ? d.routResidual : d.residual;
    z.strayUntil = routed ? now_ + balance_.strayDays * 24.0 : 0.0;
    threat_.rebuild();
    emitZone(EventType::ZoneTaken, zi, routed);
    return true;
}

bool LogisticsSim::lairRespawned(const std::string& lairId) {
    const int zi = zoneOfLair(graph_.find(lairId));
    if (zi < 0) return false;
    const auto& z = threat_.zones()[static_cast<std::size_t>(zi)];
    if (!z.playerHeld || z.underAttack) return false;
    startZoneAttack(zi, 1.0);
    return true;
}

bool LogisticsSim::isFrontline(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.playerHeld) return false;
    for (const auto& o : zones) {
        if (o.playerHeld) continue;
        if (distance(o.center, z.center) - o.radius - z.radius <= balance_.frontlineGap) return true;
    }
    return false;
}

double LogisticsSim::zoneDefense(int zone) const {
    const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    double defense = z.garrison * balance_.troopPower +
                     (artilleryCovers(z.center) ? balance_.artilleryPower : 0.0);
    for (const auto& cp : threat_.checkpoints())
        if (cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, z.center) <= z.radius)
            defense += cp.strength * balance_.checkpointDefense;
    return defense;
}

void LogisticsSim::emitZone(EventType type, int zone, bool flag) {
    const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    SimEvent e;
    e.type = type;
    e.time = now_;
    e.pos = z.center;
    e.zone = zone;
    e.faction = z.faction;
    e.flag = flag;
    if (type == EventType::ZoneAttacked) {
        e.holdHours = z.attackDeadline - now_;
        const double defense = zoneDefense(zone);
        e.winChance = defense + z.attackPower > 0.0 ? defense / (defense + z.attackPower) : 0.0;
    }
    emit(std::move(e));
}

void LogisticsSim::startZoneAttack(int zone, double rateFactor) {
    auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    const Doctrine& d = balance_.doctrine(z.faction);
    z.underAttack = true;
    z.playerDefending = false;
    z.attackDeadline = now_ + balance_.zoneHoldHours;
    z.attackPower = z.strength * balance_.attackPerStrength * d.attackMult * rateFactor;
    emitZone(EventType::ZoneAttacked, zone);
}

void LogisticsSim::loseZone(int zone, bool withdrawn) {
    auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    // Checkpoints inside the sector are overrun.
    auto& cps = threat_.checkpoints();
    for (auto it = cps.begin(); it != cps.end();) {
        if (it->node < graph_.nodeCount() && distance(graph_.node(it->node).pos, z.center) <= z.radius) {
            SimEvent e;
            e.type = EventType::CheckpointLost;
            e.time = now_;
            e.node = it->node;
            e.pos = graph_.node(it->node).pos;
            e.zone = zone;
            e.faction = z.faction;
            emit(std::move(e));
            it = cps.erase(it);
        } else {
            ++it;
        }
    }
    z.garrison = 0.0;
    z.playerHeld = false;
    z.underAttack = false;
    z.playerDefending = false;
    z.strayUntil = 0.0;
    z.modifier = 1.0;
    threat_.rebuild();
    emitZone(EventType::ZoneLost, zone, withdrawn);
}

bool LogisticsSim::withdrawZone(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.playerHeld) return false;
    manpower_ += z.garrison;  // the garrison marches out intact
    z.garrison = 0.0;
    loseZone(zone, true);
    return true;
}

bool LogisticsSim::playerDefendsZone(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.underAttack) return false;
    z.playerDefending = true;
    return true;
}

bool LogisticsSim::resolveZoneBattle(int zone, bool won, double garrisonLost) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.underAttack) return false;
    z.garrison = std::max(0.0, z.garrison - std::max(0.0, garrisonLost));
    if (won) {
        z.underAttack = false;
        z.playerDefending = false;
        emitZone(EventType::ZoneHeld, zone);
    } else {
        manpower_ += z.garrison * balance_.garrisonSurviveOnLoss;
        loseZone(zone, false);
    }
    return true;
}

void LogisticsSim::setRecruitment(int settlements, double bonus) {
    recruitSettlements_ = std::max(0, settlements);
    recruitBonus_ = std::max(0.0, bonus);
}

double LogisticsSim::assignGarrison(int zone, double troops) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.playerHeld) return 0.0;
    const double moved = troops >= 0.0 ? std::min(troops, manpower_) : -std::min(-troops, z.garrison);
    manpower_ -= moved;
    z.garrison += moved;
    return moved;
}

double LogisticsSim::takeTroops(double troops) {
    const double taken = std::clamp(troops, 0.0, manpower_);
    manpower_ -= taken;
    return taken;
}

void LogisticsSim::returnTroops(double troops) {
    manpower_ = std::min(balance_.manpowerCap, manpower_ + std::max(0.0, troops));
}

void LogisticsSim::stepWar(double dt) {
    manpower_ = std::min(balance_.manpowerCap,
                         manpower_ + dt / 24.0 * balance_.manpowerPerSettlementDay *
                                         recruitSettlements_ * (1.0 + recruitBonus_));
    if (synthProduction_) returnSynths(dt / 24.0 * balance_.synthPerDay);
    auto& zones = threat_.zones();
    bool changed = false;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (!z.playerHeld) continue;
        const Doctrine& d = balance_.doctrine(z.faction);
        if (z.strayUntil > 0.0 && z.strayUntil <= now_) {  // the stragglers are gone
            z.strayUntil = 0.0;
            z.modifier = d.residual;
            changed = true;
        }
        if (z.underAttack) {
            if (z.playerDefending || now_ < z.attackDeadline) continue;
            // Nobody came: the garrison and checkpoints fight it out.
            const double defense = zoneDefense(zi);
            const double total = defense + z.attackPower;
            const bool won = total > 0.0 && rng_.chance(defense / total);
            const double pressure = total > 0.0 ? z.attackPower / total : 1.0;
            resolveZoneBattle(zi, won, won ? z.garrison * balance_.garrisonLossOnWin * 2.0 * pressure : 0.0);
            continue;
        }
        // Counterattacks: often on the frontline, rarely in the rear, less while routed.
        double factor = isFrontline(zi) ? 1.0 : balance_.rearAttackFactor;
        if (z.strayUntil > now_) factor *= 0.3;
        if (rng_.chance(Rng::hazard(d.attackPerDay * factor / 24.0, dt))) startZoneAttack(zi, factor);
    }
    if (changed) threat_.rebuild();
}

// ---------------------------------------------------------------- simulation

void LogisticsSim::advance(GameHours delta) {
    if (!(delta > 0.0)) return;  // also rejects NaN
    // Guard against absurd jumps (e.g. a broken clock) taking forever to simulate.
    delta = std::min(delta, 24.0 * 365.0);

    const double maxStep = balance_.maxStepHours > 0.0 ? balance_.maxStepHours : 0.25;
    while (delta > kEps) {
        const double dt = std::min(maxStep, delta);
        for (auto& c : caravans_) stepCaravan(c, dt);
        now_ += dt;
        delta -= dt;
        removeFinished();

        // Expire loot the lairs have held too long.
        for (auto it = loot_.begin(); it != loot_.end();) {
            if (it->expires <= now_) {
                SimEvent e;
                e.type = EventType::LootExpired;
                e.time = now_;
                e.pos = it->pos;
                e.node = it->lair;
                e.faction = it->faction;
                e.cargo = it->cargo;
                emit(std::move(e));
                it = loot_.erase(it);
            } else {
                ++it;
            }
        }

        stepWar(dt);
        stepFactions(dt);
    }
}

GameHours LogisticsSim::advanceTo(GameHours gameTime) {
    if (!(gameTime > 0.0)) return 0.0;  // also rejects NaN
    if (now_ <= 0.0) {
        now_ = gameTime;
        return 0.0;
    }
    const GameHours delta = gameTime - now_;
    if (!(delta > 0.0)) return 0.0;
    advance(delta);
    return delta;
}

void LogisticsSim::stepCaravan(Caravan& c, double dt) {
    if (c.state == CaravanState::Relieved) return;  // the 3D layer owns it

    if (c.state == CaravanState::UnderAttack) {
        if (now_ + dt >= c.attackDeadline) {
            const bool won = rng_.chance(c.winChance);
            resolveAmbush(c, won, 1.0 - balance_.cargoLossOnWin, c.attackDeadline);
        }
        return;
    }

    const CarrierSpec& spec = balance_.carrier(c.carrier);
    double budget = dt;
    while (budget > kEps && c.state == CaravanState::EnRoute && !c.arrived()) {
        const RouteStep& step = c.route.steps[c.stepIndex];
        const RoadEdge& edge = graph_.edge(step.edge);
        const double speed = balance_.speed(edge.road) * spec.speedMult;
        if (speed <= 0.0) break;

        const double remaining = std::max(0.0, edge.length - c.progress);
        const double slice = std::min(budget, remaining / speed);
        const double threat = threat_.edgeThreat(step.edge);
        const GameHours sliceStart = now_ + (dt - budget);

        // Ambush roll for this slice of exposure; a hostile Institute can strike
        // anywhere, threat or not.
        const double ambushRate = rateAt(balance_.ambushPerHour, threat) * ambushRateFactor(edge);
        const bool synthRaid = standingOf("institute") == FactionStanding::Hostile &&
                               rng_.chance(Rng::hazard(balance_.synthRaidPerDay / 24.0, slice));
        if (synthRaid || rng_.chance(Rng::hazard(ambushRate, slice))) {
            const double frac = rng_.uniform();
            applyAttrition(c, rateAt(balance_.attritionPerHour, threat), slice * frac);
            c.progress += speed * slice * frac;
            if (synthRaid) startAmbush(c, sliceStart + slice * frac, "institute", balance_.synthRaidPower);
            else startAmbush(c, sliceStart + slice * frac);
            return;
        }

        applyAttrition(c, rateAt(balance_.attritionPerHour, threat), slice);
        c.progress += speed * slice;
        budget -= slice;

        if (c.progress >= edge.length - 1e-6) {
            c.progress = 0.0;
            ++c.stepIndex;
        }
    }

    if (c.state == CaravanState::EnRoute && c.arrived()) deliver(c, now_ + (dt - budget));
}

void LogisticsSim::applyAttrition(Caravan& c, double rate, double dt) {
    if (rate <= 0.0 || dt <= 0.0) return;
    const double fraction = 1.0 - std::pow(1.0 - std::min(rate, 1.0), dt);
    for (auto& s : c.cargo.stacks()) {
        const std::uint32_t lost = std::min(s.count, rng_.stochasticRound(s.count * fraction));
        s.count -= lost;
        const double w = static_cast<double>(lost) * s.unitWeight;
        c.lostToAttrition += w;
        stats_.weightLostAttrition += w;
    }
    c.cargo.compact();
}

void LogisticsSim::startAmbush(Caravan& c, GameHours when, const std::string& faction, double attackOverride) {
    const RouteStep& step = c.route.steps[c.stepIndex];
    const ThreatSample& sample = threat_.edgeSample(step.edge);
    const CarrierSpec& spec = balance_.carrier(c.carrier);

    const double defense = c.escortPower + spec.armor * c.carrierCount +
                           (artilleryCovers(caravanPos(c)) ? balance_.artilleryPower : 0.0);
    const double attack = attackOverride > 0.0 ? attackOverride
                                               : std::max(0.1, sample.value * balance_.attackPerStrength);

    c.state = CaravanState::UnderAttack;
    c.attackerZone = attackOverride > 0.0 ? -1 : sample.zoneIndex;
    c.attackerFaction = !faction.empty() ? faction
                        : sample.zoneIndex >= 0 ? threat_.zones()[sample.zoneIndex].faction : std::string();
    c.attackPower = attack;
    c.winChance = defense / (defense + attack);
    const double hold = std::clamp(balance_.baseHoldHours * (defense + kEps) / attack,
                                   balance_.minHoldHours, balance_.maxHoldHours);
    c.attackDeadline = when + hold;
    ++stats_.ambushes;

    SimEvent e;
    e.type = EventType::AmbushStarted;
    e.caravan = c.id;
    e.time = when;
    e.pos = caravanPos(c);
    e.node = step.to;
    e.faction = c.attackerFaction;
    e.holdHours = hold;
    e.winChance = c.winChance;
    emit(std::move(e));
}

void LogisticsSim::resolveAmbush(Caravan& c, bool won, double survival, GameHours when) {
    if (!won) {
        raid(c, when);
        return;
    }
    double lostWeight = 0.0;
    for (auto& s : c.cargo.stacks()) {
        const std::uint32_t keep = std::min(s.count, rng_.stochasticRound(s.count * survival));
        lostWeight += static_cast<double>(s.count - keep) * s.unitWeight;
        s.count = keep;
    }
    c.cargo.compact();
    stats_.weightLostRaids += lostWeight;

    c.state = CaravanState::EnRoute;
    c.attackerZone = -1;
    c.attackerFaction.clear();
    // The escort pays for the win; the survivors march on with less power.
    if (c.escortTroops + c.escortSynths > 0.0) {
        const double kept = std::clamp(1.0 - balance_.garrisonLossOnWin * (1.0 - c.winChance) * 2.0, 0.0, 1.0);
        c.escortPower *= kept;
        c.escortTroops *= kept;
        c.escortSynths *= kept;
    }

    SimEvent e;
    e.type = EventType::AmbushRepelled;
    e.caravan = c.id;
    e.time = when;
    e.pos = caravanPos(c);
    emit(std::move(e));

    if (c.cargo.empty()) {  // won the fight but nothing left to deliver
        returnTroops(c.escortTroops);
        returnSynths(c.escortSynths);
        finished_.push_back(c.id);
    }
}

void LogisticsSim::raid(Caravan& c, GameHours when) {
    const Vec2 pos = caravanPos(c);
    std::string faction = c.attackerFaction;
    if (faction.empty() && c.attackerZone >= 0 && static_cast<std::size_t>(c.attackerZone) < threat_.zones().size())
        faction = threat_.zones()[c.attackerZone].faction;  // saves from before v6

    LootEntry entry;
    entry.faction = faction;
    entry.lair = graph_.nearestNode(pos, NodeKind::Lair, faction);
    entry.pos = entry.lair != kInvalidNode ? graph_.node(entry.lair).pos : pos;
    entry.cargo = c.cargo;
    entry.created = when;
    entry.expires = when + balance_.lootExpiryDays * 24.0;

    ++stats_.raided;
    stats_.weightLostRaids += c.cargo.totalWeight();

    SimEvent e;
    e.type = EventType::Raided;
    e.caravan = c.id;
    e.time = when;
    e.pos = pos;
    e.node = entry.lair;
    e.faction = faction;
    e.cargo = c.cargo;
    // People with low morale rout instead of falling back: fewer get home. Synths
    // never retreat, so none come back.
    const bool hasPeople = c.escortTroops > 0.0 || c.morale < 100.0;
    e.flag = hasPeople && c.morale < balance_.routMorale;
    emit(std::move(e));

    if (!entry.cargo.empty()) loot_.push_back(std::move(entry));
    returnTroops(c.escortTroops * balance_.garrisonSurviveOnLoss * (e.flag ? 0.5 : 1.0));  // a few escape
    finished_.push_back(c.id);
}

void LogisticsSim::deliver(Caravan& c, GameHours when) {
    ++stats_.delivered;
    stats_.weightDelivered += c.cargo.totalWeight();
    SimEvent e;
    e.type = EventType::Delivered;
    e.caravan = c.id;
    e.time = when;
    e.pos = graph_.node(c.destination).pos;
    e.node = c.destination;
    e.cargo = c.cargo;
    emit(std::move(e));
    returnTroops(c.escortTroops);
    returnSynths(c.escortSynths);
    finished_.push_back(c.id);
}

std::vector<SimEvent> LogisticsSim::drainEvents() {
    std::vector<SimEvent> out;
    out.swap(events_);
    return out;
}

Cargo LogisticsSim::takeLoot(NodeIndex lair) {
    Cargo out;
    for (auto it = loot_.begin(); it != loot_.end();) {
        if (it->lair == lair) {
            out.add(it->cargo);
            it = loot_.erase(it);
        } else {
            ++it;
        }
    }
    return out;
}

// ---------------------------------------------------------------- helpers

double LogisticsSim::rateAt(const std::array<double, kThreatLevels>& table, double threat) const {
    // Linear interpolation between integer threat levels for smooth behaviour.
    threat = std::clamp(threat, 0.0, static_cast<double>(kMaxThreat));
    const int lo = static_cast<int>(std::floor(threat));
    const int hi = std::min(lo + 1, kMaxThreat);
    const double t = threat - lo;
    return table[lo] * (1.0 - t) + table[hi] * t;
}

Vec2 LogisticsSim::caravanPos(const Caravan& c) const {
    if (c.arrived()) return graph_.node(c.destination).pos;
    const RouteStep& step = c.route.steps[c.stepIndex];
    const double len = graph_.edge(step.edge).length;
    return graph_.pointOnEdge(step.edge, step.from, len > 0.0 ? c.progress / len : 1.0);
}

Caravan* LogisticsSim::findCaravan(CaravanId id) {
    for (auto& c : caravans_)
        if (c.id == id) return &c;
    return nullptr;
}

const Caravan* LogisticsSim::caravan(CaravanId id) const {
    for (const auto& c : caravans_)
        if (c.id == id) return &c;
    return nullptr;
}

void LogisticsSim::removeFinished() {
    if (finished_.empty()) return;
    caravans_.erase(std::remove_if(caravans_.begin(), caravans_.end(),
                                   [&](const Caravan& c) {
                                       return std::find(finished_.begin(), finished_.end(), c.id) !=
                                              finished_.end();
                                   }),
                    caravans_.end());
    finished_.clear();
}

void LogisticsSim::reset() {
    now_ = 0.0;
    nextCaravanId_ = 1;
    nextCheckpointId_ = 1;
    caravans_.clear();
    finished_.clear();
    loot_.clear();
    events_.clear();
    stats_ = {};
    threat_.checkpoints().clear();
    for (auto& z : threat_.zones()) {
        const InfluenceZone fresh{z.id, z.faction, z.center, z.radius, z.strength};
        z = fresh;
    }
    manpower_ = 0.0;
    recruitSettlements_ = 0;
    recruitBonus_ = 0.0;
    synths_ = 0.0;
    synthProduction_ = false;
    artillery_ = false;
    factions_.clear();
    updateZoneActivity();
    threat_.rebuild();
}

// ---------------------------------------------------------------- persistence
//
// Nodes are saved by their string id, not their index, so editing roads.json in a
// mod update does not scramble existing saves. A caravan whose route no longer
// exists is cancelled on load and its cargo returned (Cancelled event).

namespace {

void writeCargo(ByteWriter& w, const Cargo& cargo) {
    w.u32(static_cast<std::uint32_t>(cargo.stacks().size()));
    for (const auto& s : cargo.stacks()) {
        w.u32(s.item);
        w.u8(static_cast<std::uint8_t>(s.category));
        w.f32(s.unitWeight);
        w.u32(s.count);
    }
}

bool readCargo(ByteReader& r, Cargo& cargo) {
    std::uint32_t n = 0;
    if (!r.count(n)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        CargoStack s;
        std::uint8_t cat = 0;
        if (!r.u32(s.item) || !r.u8(cat) || !r.f32(s.unitWeight) || !r.u32(s.count)) return false;
        if (cat >= kCargoCategoryCount) return false;
        s.category = static_cast<CargoCategory>(cat);
        cargo.add(s);
    }
    return true;
}

std::string nodeId(const RoadGraph& g, NodeIndex n) {
    return n == kInvalidNode || n >= g.nodeCount() ? std::string{} : g.node(n).id;
}

}  // namespace

void LogisticsSim::save(ByteWriter& w) const {
    w.u32(kSaveMagic);
    w.u32(kSaveVersion);
    w.u64(rng_.state());
    w.f64(now_);
    w.u32(nextCaravanId_);
    w.u32(nextCheckpointId_);

    // stats
    w.u32(stats_.dispatched);
    w.u32(stats_.delivered);
    w.u32(stats_.raided);
    w.u32(stats_.ambushes);
    w.f64(stats_.weightDelivered);
    w.f64(stats_.weightLostAttrition);
    w.f64(stats_.weightLostRaids);

    // forces (v3)
    w.f64(manpower_);
    w.u32(static_cast<std::uint32_t>(recruitSettlements_));
    w.f64(recruitBonus_);
    w.f64(synths_);  // v5
    w.u8(synthProduction_ ? 1 : 0);
    w.u8(artillery_ ? 1 : 0);  // v6
    w.u32(static_cast<std::uint32_t>(factions_.size()));
    for (const auto& f : factions_) {
        w.str(f.id);
        w.u8(static_cast<std::uint8_t>(f.standing));
        w.f64(f.remnant);
    }

    // zones: modifier and war state
    w.u32(static_cast<std::uint32_t>(threat_.zones().size()));
    for (const auto& z : threat_.zones()) {
        w.str(z.id);
        w.f64(z.modifier);
        w.u8(z.playerHeld ? 1 : 0);
        w.f64(z.garrison);
        w.f64(z.strayUntil);
        w.u8(z.underAttack ? 1 : 0);
        w.u8(z.playerDefending ? 1 : 0);
        w.f64(z.attackDeadline);
        w.f64(z.attackPower);
    }

    // checkpoints
    w.u32(static_cast<std::uint32_t>(threat_.checkpoints().size()));
    for (const auto& cp : threat_.checkpoints()) {
        w.u32(cp.id);
        w.str(nodeId(graph_, cp.node));
        w.f64(cp.strength);
    }

    // caravans
    w.u32(static_cast<std::uint32_t>(caravans_.size()));
    for (const auto& c : caravans_) {
        w.u32(c.id);
        w.str(c.label);
        w.str(nodeId(graph_, c.origin));
        w.str(nodeId(graph_, c.destination));
        // route as the node sequence
        w.u32(static_cast<std::uint32_t>(c.route.steps.size() + 1));
        w.str(nodeId(graph_, c.route.steps.empty() ? c.origin : c.route.steps.front().from));
        for (const auto& s : c.route.steps) w.str(nodeId(graph_, s.to));
        w.u32(static_cast<std::uint32_t>(c.stepIndex));
        w.f64(c.progress);
        w.u8(static_cast<std::uint8_t>(c.carrier));
        w.u32(c.carrierCount);
        w.f64(c.escortPower);
        writeCargo(w, c.cargo);
        w.u8(static_cast<std::uint8_t>(c.state));
        w.f64(c.departedAt);
        w.f64(c.attackDeadline);
        w.u32(static_cast<std::uint32_t>(c.attackerZone));
        w.f64(c.attackPower);
        w.f64(c.winChance);
        w.f64(c.lostToAttrition);
        w.f64(c.escortTroops);  // v4
        w.f64(c.escortSynths);  // v5
        w.f64(c.morale);
        w.str(c.attackerFaction);  // v6
    }

    // loot ledger
    w.u32(static_cast<std::uint32_t>(loot_.size()));
    for (const auto& l : loot_) {
        w.str(nodeId(graph_, l.lair));
        w.str(l.faction);
        w.f64(l.pos.x);
        w.f64(l.pos.y);
        writeCargo(w, l.cargo);
        w.f64(l.created);
        w.f64(l.expires);
    }
}

bool LogisticsSim::load(ByteReader& r) {
    reset();
    auto fail = [&] {
        reset();
        return false;
    };

    std::uint32_t magic = 0, version = 0;
    if (!r.u32(magic) || magic != kSaveMagic) return fail();
    if (!r.u32(version) || version == 0 || version > kSaveVersion) return fail();

    std::uint64_t rngState = 0;
    if (!r.u64(rngState) || !r.f64(now_) || !r.u32(nextCaravanId_) || !r.u32(nextCheckpointId_))
        return fail();
    rng_.setState(rngState);

    if (!r.u32(stats_.dispatched) || !r.u32(stats_.delivered) || !r.u32(stats_.raided) ||
        !r.u32(stats_.ambushes) || !r.f64(stats_.weightDelivered) ||
        !r.f64(stats_.weightLostAttrition) || !r.f64(stats_.weightLostRaids))
        return fail();

    if (version >= 3) {
        std::uint32_t settlements = 0;
        if (!r.f64(manpower_) || !r.u32(settlements) || !r.f64(recruitBonus_)) return fail();
        recruitSettlements_ = static_cast<int>(std::min<std::uint32_t>(settlements, 10000));
    }
    if (version >= 5) {
        std::uint8_t production = 0;
        if (!r.f64(synths_) || !r.u8(production)) return fail();
        synthProduction_ = production != 0;
    }
    if (version >= 6) {
        std::uint8_t art = 0;
        std::uint32_t nf = 0;
        if (!r.u8(art) || !r.count(nf)) return fail();
        artillery_ = art != 0;
        for (std::uint32_t i = 0; i < nf; ++i) {
            FactionState f;
            std::uint8_t standing = 0;
            if (!r.str(f.id) || !r.u8(standing) || !r.f64(f.remnant)) return fail();
            if (standing > static_cast<std::uint8_t>(FactionStanding::Destroyed)) return fail();
            f.standing = static_cast<FactionStanding>(standing);
            factions_.push_back(std::move(f));
        }
    }

    std::uint32_t n = 0;
    if (!r.count(n)) return fail();
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        InfluenceZone s;
        if (!r.str(id) || !r.f64(s.modifier)) return fail();
        if (version == 2) {
            double clearedUntil = 0.0;  // Phase 1 lair clearing: now a held sector
            if (!r.f64(clearedUntil)) return fail();
            s.playerHeld = clearedUntil > 0.0;
        } else if (version >= 3) {
            std::uint8_t held = 0, attack = 0, defending = 0;
            if (!r.u8(held) || !r.f64(s.garrison) || !r.f64(s.strayUntil) || !r.u8(attack) ||
                !r.u8(defending) || !r.f64(s.attackDeadline) || !r.f64(s.attackPower))
                return fail();
            s.playerHeld = held != 0;
            s.underAttack = attack != 0;
            s.playerDefending = defending != 0;
        }
        for (auto& z : threat_.zones()) {
            if (z.id != id) continue;  // unknown zones are dropped
            z.modifier = std::max(0.0, s.modifier);
            z.playerHeld = s.playerHeld;
            z.garrison = std::max(0.0, s.garrison);
            z.strayUntil = s.strayUntil;
            z.underAttack = s.underAttack && s.playerHeld;
            z.playerDefending = s.playerDefending && z.underAttack;
            z.attackDeadline = s.attackDeadline;
            z.attackPower = std::max(0.0, s.attackPower);
        }
    }

    if (!r.count(n)) return fail();
    for (std::uint32_t i = 0; i < n; ++i) {
        Checkpoint cp;
        std::string node;
        if (!r.u32(cp.id) || !r.str(node) || !r.f64(cp.strength)) return fail();
        cp.node = graph_.find(node);
        if (cp.node != kInvalidNode) threat_.checkpoints().push_back(cp);
    }
    updateZoneActivity();
    threat_.rebuild();

    if (!r.count(n)) return fail();
    for (std::uint32_t i = 0; i < n; ++i) {
        Caravan c;
        std::string origin, dest;
        if (!r.u32(c.id) || !r.str(c.label) || !r.str(origin) || !r.str(dest)) return fail();
        std::uint32_t pathLen = 0;
        if (!r.count(pathLen)) return fail();
        std::vector<std::string> path(pathLen);
        for (auto& p : path)
            if (!r.str(p)) return fail();
        std::uint32_t stepIndex = 0, zone = 0;
        std::uint8_t carrier = 0, state = 0;
        if (!r.u32(stepIndex) || !r.f64(c.progress) || !r.u8(carrier) || !r.u32(c.carrierCount) ||
            !r.f64(c.escortPower) || !readCargo(r, c.cargo) || !r.u8(state) ||
            !r.f64(c.departedAt) || !r.f64(c.attackDeadline) || !r.u32(zone) ||
            !r.f64(c.attackPower) || !r.f64(c.winChance) || !r.f64(c.lostToAttrition))
            return fail();
        if (version >= 4 && !r.f64(c.escortTroops)) return fail();
        if (version >= 5 && (!r.f64(c.escortSynths) || !r.f64(c.morale))) return fail();
        if (version >= 6 && !r.str(c.attackerFaction)) return fail();
        if (carrier > static_cast<std::uint8_t>(CarrierKind::Robot) ||
            state > static_cast<std::uint8_t>(CaravanState::Relieved))
            return fail();
        c.carrier = static_cast<CarrierKind>(carrier);
        c.state = static_cast<CaravanState>(state);
        c.attackerZone = static_cast<int>(zone);
        c.stepIndex = stepIndex;
        c.origin = graph_.find(origin);
        c.destination = graph_.find(dest);

        // Rebuild the route from node ids.
        bool routeOk = c.origin != kInvalidNode && c.destination != kInvalidNode && pathLen >= 2;
        for (std::size_t k = 0; routeOk && k + 1 < path.size(); ++k) {
            const NodeIndex from = graph_.find(path[k]);
            const NodeIndex to = graph_.find(path[k + 1]);
            if (from == kInvalidNode || to == kInvalidNode) {
                routeOk = false;
                break;
            }
            EdgeIndex best = kInvalidEdge;
            for (EdgeIndex ei : graph_.edgesAt(from)) {
                if (graph_.edge(ei).other(from) == to &&
                    (best == kInvalidEdge || graph_.edge(ei).length < graph_.edge(best).length))
                    best = ei;
            }
            if (best == kInvalidEdge) {
                routeOk = false;
                break;
            }
            c.route.steps.push_back({best, from, to});
            c.route.totalLength += graph_.edge(best).length;
        }
        if (routeOk && c.stepIndex > c.route.steps.size()) routeOk = false;
        if (routeOk && c.attackerZone >= static_cast<int>(threat_.zones().size()))
            c.attackerZone = -1;

        if (!routeOk) {
            // The road network changed under this caravan: return the cargo home.
            SimEvent e;
            e.type = EventType::Cancelled;
            e.caravan = c.id;
            e.time = now_;
            e.node = c.origin;
            if (c.origin != kInvalidNode) e.pos = graph_.node(c.origin).pos;
            e.cargo = c.cargo;
            emit(std::move(e));
            continue;
        }
        if (c.stepIndex < c.route.steps.size())
            c.progress = std::clamp(c.progress, 0.0, graph_.edge(c.route.steps[c.stepIndex].edge).length);
        caravans_.push_back(std::move(c));
    }

    if (!r.count(n)) return fail();
    for (std::uint32_t i = 0; i < n; ++i) {
        LootEntry l;
        std::string lair;
        if (!r.str(lair) || !r.str(l.faction) || !r.f64(l.pos.x) || !r.f64(l.pos.y) ||
            !readCargo(r, l.cargo) || !r.f64(l.created) || !r.f64(l.expires))
            return fail();
        l.lair = lair.empty() ? kInvalidNode : graph_.find(lair);
        loot_.push_back(std::move(l));
    }

    if (!r.ok()) return fail();
    return true;
}

}  // namespace dplc
