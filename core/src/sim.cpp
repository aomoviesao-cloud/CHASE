#include "dplc/sim.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace dplc {

namespace {
constexpr double kEps = 1e-9;
std::string nodeId(const RoadGraph& g, NodeIndex n);  // below, with the save code

// Case-insensitive lookup in std::map<std::string, double>.
double lookupFactionMap(const std::map<std::string, double>& m, const std::string& faction) {
    for (const auto& [k, v] : m)
        if (sameId(k, faction)) return v;
    return 0.0;
}

double& entryFactionMap(std::map<std::string, double>& m, const std::string& faction) {
    for (auto& [k, v] : m)
        if (sameId(k, faction)) return v;
    return m[idKey(faction)];
}

void clearPendingPlanKey(std::vector<std::pair<int, std::uint8_t>>& plans, int key) {
    plans.erase(std::remove_if(plans.begin(), plans.end(), [&](const auto& p) { return p.first == key; }), plans.end());
}

// The chance shown when an attack on a place of ours is announced: its defense against
// theirs, and none when nobody is there to hold the walls (the battle is lost at once).
double defenseWinChance(double defense, double attack, double men) {
    if (men < 0.5) return 0.0;
    return defense + attack > 0.0 ? defense / (defense + attack) : 0.0;
}
}  // namespace

LogisticsSim::LogisticsSim(RoadGraph& graph, const Balance& balance, std::uint64_t seed)
    : graph_(graph), balance_(balance), threat_(graph, balance), rng_(seed) {
    baseNodes_ = graph_.nodeCount();
    baseEdges_ = graph_.edgeCount();
    weapons_ = balance_.armoryStartWeapons;
    supplies_ = balance_.armoryStartSupplies;
    materialsReserve_ = balance_.materialsReserveStart;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
        if (graph_.node(n).kind == NodeKind::Settlement) settlements_.push_back({n});
    rebuildThreat();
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
        const RoadEdge& edge = graph_.edge(e);
        // A short damaged road still costs time to negotiate safely. A trace with
        // no verified walking corridor is less reliable than an open path.
        const double surface = (edge.road == RoadKind::Rubble ? 0.50 : 0.0) +
                               (!edge.verified && !edge.walkReason.empty() ? 0.65 : 0.0);
        return hours * (1.0 + surface + balance_.riskAversion * threat_.edgeThreat(e));
    };
    auto route = graph_.findRoute(a, b, speed, cost);
    std::string detour;
    if (const auto direct = route ? graph_.findRoute(a, b, speed, cost, true) : std::nullopt; direct) {
        for (const auto& step : direct->steps) {
            const auto& edge = graph_.edge(step.edge);
            if (!edge.blocked) continue;
            detour = "Avoids " + nodeDisplayName(step.from) + " to " + nodeDisplayName(step.to) +
                     ": " + edge.walkReason;
            break;
        }
    }
    // An enemy post or occupied settlement on the way: go round it if that costs at most
    // enemyPostDetour x the weighted route cost, else push through. A post that only takes a
    // toll is paid through unless going round is nearly free (tollDetour; 2026-12-04).
    auto toll = [&](NodeIndex n) {
        const Checkpoint* p = n != a && n != b ? threat_.enemyPostAt(n) : nullptr;
        const PostAct act = p ? postActNow(*p) : PostAct::None;
        return act == PostAct::Toll || act == PostAct::Search;  // they let it pass, at a price
    };
    auto danger = [&](NodeIndex n) {
        return n != a && n != b && ((threat_.enemyPostAt(n) != nullptr && !toll(n)) || isOccupied(n));
    };
    auto through = [&](const Route& r, auto&& held) {
        return std::any_of(r.steps.begin(), r.steps.end(), [&](const RouteStep& s) { return held(s.to); });
    };
    if (!route) return route;
    const double inf = std::numeric_limits<double>::infinity();
    auto avoiding = [&](auto&& held) {
        return graph_.findRoute(a, b, speed, [&](EdgeIndex e, double h) {
            const RoadEdge& edge = graph_.edge(e);
            return held(edge.a) || held(edge.b) ? inf : cost(e, h);
        });
    };
    if (through(*route, danger)) {
        auto avoid = avoiding(danger);
        if (avoid && !through(*avoid, danger) && avoid->cost <= route->cost * balance_.enemyPostDetour + kEps) {
            route = avoid;
            if (detour.empty()) detour = "Avoids a hostile checkpoint or occupation";
        }
    }
    if (through(*route, toll)) {
        auto either = [&](NodeIndex n) { return danger(n) || toll(n); };
        auto avoid = avoiding(either);
        if (avoid && !through(*avoid, either) && avoid->cost <= route->cost * balance_.tollDetour + kEps) {
            route = avoid;
            if (detour.empty()) detour = "Avoids a toll or a search";
        }
    }
    route->detourReason = std::move(detour);
    return route;
}

PostAct LogisticsSim::postActNow(const Checkpoint& post) const {
    if (post.troops <= 0.0 || post.building || isFriendlyNative(post.faction)) return PostAct::None;
    const Doctrine& d = balance_.doctrine(post.faction);
    return warTight(post.faction) ? d.postTight : d.postCalm;
}

double LogisticsSim::postDefense(const Checkpoint& post) const {
    const double perMan = (balance_.escortSoldierPower + balance_.escortPerLevel) * balance_.doctrine(post.faction).unitPower;
    return std::max(0.0, post.troops) * (1.0 + balance_.enemyPostFort * post.strength) * perMan;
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
    // Pool settler gear and escort kit together before applying per-person cap once.
    const double people = minutemen + synths + settlers;
    const double totalGear = std::min(std::max(0.0, e.settlerGear) + std::max(0.0, e.gear),
                                      b.escortGearCap * people);
    return minutemen * perMinuteman + synths * perSynth + settlers * perSettler + totalGear;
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

bool LogisticsSim::factionDestroyed(const std::string& f) const {
    if (sameId(f, "synths")) return standingOf("institute") == FactionStanding::Destroyed;
    return standingOf(f) == FactionStanding::Destroyed;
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
    if (standing == FactionStanding::Friendly && state->standing != FactionStanding::Friendly) {
        for (std::size_t z = 0; z < threat_.zones().size(); ++z)
            if (sameId(threat_.zones()[z].faction, f)) learnSector(static_cast<int>(z), KnowledgeLevel::Found, "Allied briefing");
    }
    state->standing = standing;
    updateZoneActivity();
}

void LogisticsSim::setModPresent(const std::string& gate, bool present) {
    if (present)
        modsPresent_.insert(gate);
    else
        modsPresent_.erase(gate);
    updateZoneActivity();
    setSiteModPresent(gate, present);  // war4.cpp: sites with the same gate
}

void LogisticsSim::updateZoneActivity() {
    bool changed = false;
    for (auto& z : threat_.zones()) {
        double a = 1.0;
        const bool skip = !z.skipWith.empty() && modsPresent_.count(z.skipWith) > 0;
        if (skip != z.skipped) {
            z.skipped = skip;
            changed = true;
        }
        const bool peaceful = std::any_of(peaceful_.begin(), peaceful_.end(),
                                          [&](const std::string& f) { return sameId(f, z.faction); });
        // Seen 2026-11-13: Croup Manor (ghouls) and Spectacle Island (mirelurks) stayed
        // enemy sectors after the player cleared them and took the workshop. A sector on
        // the Location of a settlement we own is gone while we own it.
        const bool ourSettlement =
            !z.location.empty() && std::any_of(ownedSettlements_.begin(), ownedSettlements_.end(), [&](NodeIndex n) {
                return n < graph_.nodeCount() && sameId(graph_.node(n).location, z.location);
            });
        if (skip || z.vacant || peaceful || ourSettlement || (z.guests && !z.playerHeld)) {
            a = 0.0;
        } else if (sameId(z.faction, "synths")) {
            // The Institute's synths in the field: hostile until the player sides with
            // the Institute; once it is destroyed they fade like its remnant.
            const FactionState* s = faction("institute");
            const FactionStanding st = s ? s->standing : FactionStanding::Absent;
            a = st == FactionStanding::Friendly ? 0.0 : st == FactionStanding::Destroyed ? s->remnant : 1.0;
        } else if (isQuestFaction(z.faction)) {
            const FactionState* s = faction(z.faction);
            const FactionStanding st = s ? s->standing : FactionStanding::Absent;
            // its own seat falls with it; only troops in the field linger as a remnant
            // (seen 2026-11-20: CIT stayed the Institute's after the Institute was destroyed)
            a = st == FactionStanding::Hostile ? 1.0 : st == FactionStanding::Destroyed ? (z.home ? 0.0 : s->remnant) : 0.0;
        }
        if (std::fabs(a - z.activity) > 0.01 || (a == 0.0) != (z.activity == 0.0)) {
            z.activity = a;
            changed = true;
        }
    }
    if (changed) rebuildThreat();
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
    if (graph_.edgeCount() > 0) {  // a well-known road
        const auto e = static_cast<std::size_t>(&edge - &graph_.edge(0));
        if (e < routeMemory_.size()) f *= 1.0 + routeMemory_[e];
    }
    if (standingOf("railroad") == FactionStanding::Friendly) f *= 1.0 - balance_.railroadIntel;
    if (standingOf("brotherhood") == FactionStanding::Friendly && edge.road == RoadKind::Highway)
        f *= 1.0 - balance_.bosPatrolCover;
    return std::max(0.0, f);
}

void LogisticsSim::setArtilleryBatteries(const std::vector<std::string>& settlementNodes) {
    std::vector<ArtilleryBattery> updated;
    for (const auto& id : settlementNodes) {
        const NodeIndex n = graph_.find(id);
        if (n == kInvalidNode) continue;
        const std::string& canonId = graph_.node(n).id;
        if (sameId(canonId, balance_.artilleryNode)) continue;
        if (std::any_of(updated.begin(), updated.end(),
                        [&](const ArtilleryBattery& b) { return sameId(b.node, canonId); }))
            continue;
        ArtilleryBattery bat;
        bat.node = canonId;
        bat.built = true;
        for (const auto& prev : batteries_) {
            if (sameId(prev.node, canonId)) {
                bat.shells = prev.shells;
                bat.nextReadyAt = prev.nextReadyAt;
                break;
            }
        }
        updated.push_back(std::move(bat));
    }
    batteries_ = std::move(updated);
}

void LogisticsSim::setSettlementArtillery(const std::string& settlementNode, bool hasGuns) {
    const NodeIndex n = graph_.find(settlementNode);
    if (n == kInvalidNode) return;
    const std::string& canonId = graph_.node(n).id;
    if (sameId(canonId, balance_.artilleryNode)) return;
    const auto it = std::find_if(batteries_.begin(), batteries_.end(),
                                 [&](const ArtilleryBattery& b) { return sameId(b.node, canonId); });
    if (hasGuns) {
        if (it != batteries_.end()) {
            it->built = true;
            return;
        }
        ArtilleryBattery bat;
        bat.node = canonId;
        bat.built = true;
        batteries_.push_back(std::move(bat));
    } else if (it != batteries_.end()) {
        batteries_.erase(it);
    }
}

bool LogisticsSim::donateCastleShell(int shells) {
    if (!artillery_ || shells <= 0) return false;
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode == kInvalidNode || isOccupied(castleNode)) return false;
    if (arsenalShells_ >= balance_.arsenalCap - kEps) return false;
    arsenalShells_ = std::min(balance_.arsenalCap, arsenalShells_ + static_cast<double>(shells));
    return true;
}

int LogisticsSim::totalArtilleryShells() const {
    if (!artillery_) return 0;
    int total = 0;
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode != kInvalidNode && !isOccupied(castleNode))
        total += std::max(0, artilleryShells_) + static_cast<int>(std::floor(arsenalShells_));
    for (const auto& bat : batteries_) {
        if (!bat.built || sameId(bat.node, balance_.artilleryNode)) continue;
        const NodeIndex n = graph_.find(bat.node);
        if (n != kInvalidNode && !isOccupied(n)) total += static_cast<int>(std::floor(bat.shells));
    }
    return total;
}

bool LogisticsSim::enemyCastleCovers(Vec2 p) const {
    if (!artillery_) return false;
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode == kInvalidNode) return false;
    const SettlementState* castle = settlement(balance_.artilleryNode);
    if (!castle || !castle->occupied) return false;
    if (!sameId(castle->attacker, "gunners") && !sameId(castle->attacker, "brotherhood")) return false;
    const double d = distance(graph_.node(castleNode).pos, p);
    return d >= balance_.artilleryMinRange && d <= balance_.artilleryRange;
}

bool LogisticsSim::artilleryCovers(Vec2 p) const {
    if (!artillery_) return false;
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode != kInvalidNode && !isOccupied(castleNode)) {
        const double d = distance(graph_.node(castleNode).pos, p);
        if (d >= balance_.artilleryMinRange && d <= balance_.artilleryRange) return true;
    }
    for (const auto& bat : batteries_) {
        if (!bat.built || sameId(bat.node, balance_.artilleryNode)) continue;
        const NodeIndex n = graph_.find(bat.node);
        if (n == kInvalidNode || isOccupied(n)) continue;
        const double d = distance(graph_.node(n).pos, p);
        if (d >= balance_.artilleryMinRange && d <= balance_.artilleryRange) return true;
    }
    return false;
}

LogisticsSim::GunStatus LogisticsSim::gunStatus() const {
    if (!artillery_) return GunStatus::None;
    bool anyGun = false;
    bool anyShells = false;
    bool anyReady = false;
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode != kInvalidNode && !isOccupied(castleNode)) {
        anyGun = true;
        const bool has = artilleryShells_ >= 1 || arsenalShells_ >= 1.0;
        if (has) {
            anyShells = true;
            if (now_ >= artilleryReadyAt_) anyReady = true;
        }
    }
    for (const auto& bat : batteries_) {
        if (!bat.built || sameId(bat.node, balance_.artilleryNode)) continue;
        const NodeIndex n = graph_.find(bat.node);
        if (n == kInvalidNode || isOccupied(n)) continue;
        anyGun = true;
        if (bat.shells >= 1.0) {
            anyShells = true;
            if (now_ >= bat.nextReadyAt) anyReady = true;
        }
    }
    if (!anyGun) return GunStatus::None;
    if (anyReady) return GunStatus::Ready;
    if (anyShells) return GunStatus::Reloading;
    return GunStatus::NoShells;
}

std::string LogisticsSim::firingBattery(Vec2 target) const {
    if (!artillery_) return std::string();
    std::string best;
    double bestD = 0.0;
    auto consider = [&](const std::string& id, bool ready) {
        const NodeIndex n = graph_.find(id);
        if (!ready || n == kInvalidNode || isOccupied(n)) return;
        const double d = distance(graph_.node(n).pos, target);
        if (d < balance_.artilleryMinRange || d > balance_.artilleryRange) return;
        if (best.empty() || d < bestD) {
            best = id;
            bestD = d;
        }
    };
    consider(balance_.artilleryNode, (artilleryShells_ >= 1 || arsenalShells_ >= 1.0) && now_ >= artilleryReadyAt_);
    for (const auto& bat : batteries_)
        if (bat.built && !sameId(bat.node, balance_.artilleryNode)) consider(bat.node, bat.shells >= 1.0 && now_ >= bat.nextReadyAt);
    return best;
}

LogisticsSim::GunStatus LogisticsSim::gunStatus(Vec2 target) const {
    if (gunStatus() == GunStatus::None) return GunStatus::None;
    bool anyCovering = false;
    bool anyShells = false;
    bool anyReady = false;
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode != kInvalidNode && !isOccupied(castleNode)) {
        const double d = distance(graph_.node(castleNode).pos, target);
        if (d >= balance_.artilleryMinRange && d <= balance_.artilleryRange) {
            anyCovering = true;
            if (artilleryShells_ >= 1 || arsenalShells_ >= 1.0) {
                anyShells = true;
                if (now_ >= artilleryReadyAt_) anyReady = true;
            }
        }
    }
    for (const auto& bat : batteries_) {
        if (!bat.built || sameId(bat.node, balance_.artilleryNode)) continue;
        const NodeIndex n = graph_.find(bat.node);
        if (n == kInvalidNode || isOccupied(n)) continue;
        const double d = distance(graph_.node(n).pos, target);
        if (d >= balance_.artilleryMinRange && d <= balance_.artilleryRange) {
            anyCovering = true;
            if (bat.shells >= 1.0) {
                anyShells = true;
                if (now_ >= bat.nextReadyAt) anyReady = true;
            }
        }
    }
    if (!anyCovering) return GunStatus::OutOfRange;
    if (anyReady) return GunStatus::Ready;
    if (anyShells) return GunStatus::Reloading;
    return GunStatus::NoShells;
}

int LogisticsSim::selectArtilleryBattery(Vec2 target) const {
    if (!artillery_) return -1;
    int best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < batteries_.size(); ++i) {
        const auto& bat = batteries_[i];
        if (!bat.built || sameId(bat.node, balance_.artilleryNode)) continue;
        if (bat.shells < 1.0 || now_ < bat.nextReadyAt) continue;
        const NodeIndex n = graph_.find(bat.node);
        if (n == kInvalidNode || isOccupied(n)) continue;
        const double d = distance(graph_.node(n).pos, target);
        if (d < balance_.artilleryMinRange || d > balance_.artilleryRange) continue;
        if (best < 0 || d < bestDist) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
    if (castleNode != kInvalidNode && !isOccupied(castleNode) &&
        (artilleryShells_ >= 1 || arsenalShells_ >= 1.0) && now_ >= artilleryReadyAt_) {
        const double dCastle = distance(graph_.node(castleNode).pos, target);
        if (dCastle >= balance_.artilleryMinRange && dCastle <= balance_.artilleryRange &&
            (best < 0 || dCastle <= bestDist))
            return -1;  // Castle itself is closer or sole gun ready
    }
    return best;
}

bool LogisticsSim::batteryReservedForBarrage(Vec2 pos) const {
    if (gunStatus(pos) != GunStatus::Ready) return false;
    const int batIdx = selectArtilleryBattery(pos);
    for (const auto& m : caravans_) {
        if (!m.march) continue;
        if (static_cast<BattlePlan>(m.marchPlan) != BattlePlan::Barrage) continue;
        const auto kind = static_cast<OrderKind>(std::min<std::uint8_t>(m.marchKind, 4));
        Vec2 targetPos{};
        bool hasTarget = false;
        if (kind == OrderKind::Liberation || kind == OrderKind::Post) {
            const NodeIndex n = graph_.find(m.marchTarget);
            if (n != kInvalidNode) {
                targetPos = graph_.node(n).pos;
                hasTarget = true;
            }
        } else {
            const int z = findZone(m.marchTarget);
            if (z >= 0) {
                targetPos = threat_.zones()[static_cast<std::size_t>(z)].center;
                hasTarget = true;
            }
        }
        if (hasTarget && gunStatus(targetPos) == GunStatus::Ready &&
            selectArtilleryBattery(targetPos) == batIdx)
            return true;
    }
    return false;
}

bool LogisticsSim::spotted(Vec2 target) const {
    if (standingOf("railroad") == FactionStanding::Friendly) return true;
    if (footholdNear(target, balance_.homeRange)) return true;
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, target) <= balance_.homeRange)
            return true;
    return false;
}

double LogisticsSim::useArtilleryAt(Vec2 pos, NodeIndex node, int zone) {
    if (gunStatus(pos) != GunStatus::Ready) return 0.0;
    const double power = artilleryAt(pos);
    if (power <= 0.0) return 0.0;
    const int batIdx = selectArtilleryBattery(pos);
    if (batIdx >= 0 && static_cast<std::size_t>(batIdx) < batteries_.size()) {
        auto& bat = batteries_[static_cast<std::size_t>(batIdx)];
        bat.shells = std::max(0.0, bat.shells - 1.0);
        bat.nextReadyAt = now_ + balance_.artilleryReloadHours;
    } else {
        if (artilleryShells_ > 0) --artilleryShells_;
        else arsenalShells_ = std::max(0.0, arsenalShells_ - 1.0);
        artilleryReadyAt_ = now_ + balance_.artilleryReloadHours;
    }
    SimEvent e;
    e.type = EventType::ArtilleryFired;
    e.time = now_;
    e.pos = pos;
    e.node = node;
    e.zone = zone;
    e.ours = totalArtilleryShells();
    emit(std::move(e));
    return power;
}

// One shot: delegates to the nearest ready battery / Castle arsenal.
void LogisticsSim::fireArtillery(Vec2 pos, NodeIndex node, int zone) {
    (void)useArtilleryAt(pos, node, zone);
}

double LogisticsSim::recruitmentMultiplier() const {
    double mult = 1.0;
    if (synthProduction_ && standingOf("institute") != FactionStanding::Destroyed)
        mult -= balance_.directorRecruitPenalty;
    mult -= synthFear_;
    const SettlementState* castle = settlement(balance_.artilleryNode);
    if (castle && castle->occupied)
        mult -= balance_.castleLostRecruitPenalty;
    return std::max(0.0, mult);
}

int LogisticsSim::maxOrderSynths() const {
    const bool canTeleport = synthProduction_ && standingOf("institute") != FactionStanding::Destroyed &&
                             standingOf("institute") != FactionStanding::Hostile && now_ >= nextSynthTeleportAt_;
    const double avail = std::max(0.0, synths_);
    return static_cast<int>(std::floor(canTeleport ? std::min(avail, balance_.synthTeleportCap) : avail));
}

double LogisticsSim::synthCounter(const std::string& faction) const {
    return lookupFactionMap(synthCounter_, faction);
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
    if (isOccupied(a) || isOccupied(b)) {
        result.error = DispatchError::Occupied;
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
    c.build = order.build;
    c.buildAutomatic = order.build && order.buildAutomatic;
    c.buildTier = order.buildTier;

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

bool LogisticsSim::resolveByPlayer(CaravanId id, bool won, double survival, bool carrierLost) {
    Caravan* c = findCaravan(id);
    if (!c || (c->state != CaravanState::Relieved && c->state != CaravanState::UnderAttack))
        return false;
    c->state = CaravanState::Relieved;  // mark 3D resolution so resolveAmbush uses actual survival
    resolveAmbush(*c, won, std::clamp(survival, 0.0, 1.0), now_);
    // Seen 2026-11-21: the player killed every attacker, the Brahmin fell in the fight and
    // the convoy counted as raided. Its cargo now stays on the road for the player.
    if (won && carrierLost && !c->march && !c->ammoRun &&
        std::find(finished_.begin(), finished_.end(), c->id) == finished_.end()) {
        if (!c->cargo.empty()) {
            LootEntry entry;
            entry.lair = kInvalidNode;  // where it stood
            entry.pos = caravanPos(*c);
            entry.cargo = c->cargo;
            entry.created = now_;
            entry.expires = now_ + balance_.lootExpiryDays * 24.0;
            loot_.push_back(std::move(entry));
            c->cargo = Cargo{};
        }
        returnTroops(c->escortTroops);
        returnSynths(c->escortSynths);
        finished_.push_back(c->id);
        for (auto& e : events_)
            if (e.type == EventType::AmbushRepelled && e.caravan == c->id) e.flag = true;  // left on the road
    }
    removeFinished();
    return true;
}

GameHours sosTravelHours(const Balance& b, double distance, double timescale) {
    if (!(distance >= 0.0) || !(timescale > 0.0) || !(b.sosRunSpeed > 0.0))
        return b.sosUnknownTravelHours;
    // Running there by road, or fast travel: the game passes time for it as if the
    // player walked the straight line (the slower of the two counts).
    double realSeconds = distance * b.sosPathFactor / b.sosRunSpeed;
    if (b.sosWalkSpeed > 0.0) realSeconds = std::max(realSeconds, distance / b.sosWalkSpeed);
    return realSeconds * timescale / 3600.0;
}

GameHours sosHoldHours(const Balance& b, GameHours travelHours, double winChance) {
    // Never less than the way there (fast travel included); a strong escort holds up to
    // twice that.
    const double strength = 1.0 + std::clamp(winChance, 0.0, 1.0);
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

std::optional<CheckpointId> LogisticsSim::addCheckpoint(const std::string& nodeId, double strength,
                                                         double troops, bool automatic) {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode) return std::nullopt;
    const NodeKind kind = graph_.node(n).kind;
    if (kind == NodeKind::Settlement || kind == NodeKind::Lair) return std::nullopt;
    for (const auto& cp : threat_.checkpoints())
        if (cp.node == n) return std::nullopt;  // one checkpoint per node
    if (threat_.enemyPostAt(n)) return std::nullopt;  // theirs: take it first
    Checkpoint cp;
    cp.id = nextCheckpointId_++;
    cp.node = n;
    cp.strength = std::clamp(strength, 0.0, 2.0);
    cp.troops = std::clamp(troops, 0.0, manpower_);  // posted from the pool
    cp.automatic = automatic;
    manpower_ -= cp.troops;
    if (automatic) autoCheckpointTried_ = now_;
    threat_.checkpoints().push_back(cp);
    rebuildThreat();
    return cp.id;
}

std::vector<std::string> LogisticsSim::checkpointSites() const {
    struct Row {
        NodeIndex node;
        int level;
        double memory;
    };
    std::vector<Row> rows;
    for (NodeIndex n : graph_.articulationPoints()) {
        const NodeKind kind = graph_.node(n).kind;  // settlements have walls, lairs are theirs
        if (kind == NodeKind::Settlement || kind == NodeKind::Lair || siteTaken(n) || isOccupied(n)) continue;
        Row r{n, 0, 0.0};
        for (EdgeIndex e : graph_.edgesAt(n)) {
            r.level = std::max(r.level, threat_.edgeIndex(e));
            r.memory += routeMemory(e);
        }
        if (r.level > 0) rows.push_back(r);  // a post on quiet roads guards nothing
    }
    std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
        if (a.level != b.level) return a.level > b.level;
        if (a.memory != b.memory) return a.memory > b.memory;
        return (graph_.node(a.node).kind == NodeKind::Bridge) > (graph_.node(b.node).kind == NodeKind::Bridge);
    });
    std::vector<std::string> out;
    for (const auto& r : rows) out.push_back(graph_.node(r.node).id);
    return out;
}

bool LogisticsSim::siteTaken(NodeIndex n) const {
    for (const auto& cp : threat_.checkpoints())
        if (cp.node == n) return true;
    if (threat_.enemyPostAt(n)) return true;
    for (const auto& c : caravans_)
        if (c.build && c.destination == n) return true;
    return false;
}

const Checkpoint* LogisticsSim::checkpointNear(Vec2 p, double radius) const {
    const Checkpoint* best = nullptr;
    double bestDistance = radius;
    for (const auto* list : {&threat_.checkpoints(), &threat_.enemyPosts()})
        for (const auto& cp : *list) {
            if (cp.node >= graph_.nodeCount()) continue;
            const double d = distance(graph_.node(cp.node).pos, p);
            if (d <= bestDistance) {
                bestDistance = d;
                best = &cp;
            }
        }
    return best;
}

const Checkpoint* LogisticsSim::postAt(const std::string& nodeId) const {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode) return nullptr;
    for (const auto& cp : threat_.checkpoints())
        if (cp.node == n) return &cp;
    return threat_.enemyPostAt(n);
}

// ---------------------------------------------------------------- enemy checkpoints

void LogisticsSim::markTight(const std::string& faction) {
    if (faction.empty()) return;
    const GameHours until = now_ + balance_.warTightDays * 24.0;
    for (auto& t : tightUntil_)
        if (sameId(t.first, faction)) {
            t.second = std::max(t.second, until);
            return;
        }
    tightUntil_.emplace_back(faction, until);
}

bool LogisticsSim::warTight(const std::string& faction) const {
    for (const auto& t : tightUntil_)
        if (sameId(t.first, faction)) return t.second > now_;
    return false;
}

void LogisticsSim::emitPost(EventType type, NodeIndex node, const std::string& faction, bool flag, double ours) {
    SimEvent e;
    e.type = type;
    e.time = now_;
    e.node = node;
    e.pos = node < graph_.nodeCount() ? graph_.node(node).pos : Vec2{};
    e.faction = faction;
    e.flag = flag;
    e.ours = ours;
    emit(std::move(e));
    // A post gone or taken: what it took from our convoys (tolls, robbed cargo) is left lying
    // there for whoever comes (road loot: the player picks it up).
    if ((type == EventType::EnemyPostGone || type == EventType::CheckpointCaptured) && node < graph_.nodeCount() &&
        graph_.node(node).kind != NodeKind::Lair)
        for (auto& l : loot_)
            if (l.lair == node) l.lair = kInvalidNode;
}

// A faction may have a post only where it can stand (2026-12-04: the Gunners set one up at Hyde
// Park round the raiders still living there, and their set killed two to make room): on ground
// that is its own or nobody's on the War Map, and never within postReach of a place whose own
// people of another side still live there. abWon: it won this post from us in a fight, or
// walks back into one of its own we left empty: our ground does not stop it then.
bool LogisticsSim::postGroundAllows(NodeIndex n, const std::string& faction, bool abWon) {
    if (n == kInvalidNode || n >= graph_.nodeCount() || faction.empty()) return false;
    const Vec2 p = graph_.node(n).pos;
    ensureProvinces();
    const std::string holder = provinceOwnerName(provinceAt(p));
    if (!holder.empty() && !sameId(holder, faction) && !(abWon && sameId(holder, "minutemen"))) return false;
    for (const auto& s : sites_) {
        if (s.skipped || s.off() || s.native.empty() || sameId(s.native, faction) || s.cleared()) continue;
        if (distance(s.pos, p) <= balance_.postReach) return false;
    }
    return true;
}

std::optional<CheckpointId> LogisticsSim::addEnemyPost(const std::string& nodeId, const std::string& faction, int tier) {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode || faction.empty() || siteTaken(n) || isOccupied(n)) return std::nullopt;
    if (!postGroundAllows(n, faction, false)) return std::nullopt;
    const NodeKind kind = graph_.node(n).kind;
    if (kind == NodeKind::Settlement || kind == NodeKind::Lair) return std::nullopt;
    // Fed by the faction's nearest sector it still holds.
    int zone = -1;
    double best = 0.0;
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (z.playerHeld || !sameId(z.faction, faction)) continue;
        const double d = distance(z.center, graph_.node(n).pos);
        if (zone < 0 || d < best) {
            zone = static_cast<int>(i);
            best = d;
        }
    }
    const auto& tiers = balance_.checkpointTiers;
    if (tiers.empty()) return std::nullopt;
    if (tier < 0) {
        const double s = zone >= 0 ? zones[static_cast<std::size_t>(zone)].strength : 1.0;
        tier = s >= 4.0 ? 2 : s >= 2.5 ? 1 : 0;
    }
    const auto& t = tiers[std::min<std::size_t>(static_cast<std::size_t>(tier), tiers.size() - 1)];
    Checkpoint cp;
    cp.id = nextCheckpointId_++;
    cp.node = n;
    cp.faction = faction;
    cp.zone = zone;
    cp.strength = t.strength;
    cp.troops = t.troops;
    threat_.enemyPosts().push_back(cp);
    rebuildThreat();
    return cp.id;
}

// Where a faction puts its next post. Calm: a crossroads inside one of its sectors,
// nearest the sector's heart. Tight: forward too (within frontlineGap of its
// sectors), on the roads our convoys were hit on and nearest our settlements.
bool LogisticsSim::buildEnemyPost(const std::string& faction, bool tight) {
    // They too put posts on a road, not only at crossroads (war4.cpp).
    if (rng_.chance(balance_.enemyRoadside) && buildRoadsidePost(faction, tight)) return true;
    const auto& zones = threat_.zones();
    NodeIndex best = kInvalidNode;
    double bestScore = 0.0;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        const RoadNode& node = graph_.node(n);
        if (node.kind == NodeKind::Settlement || node.kind == NodeKind::Lair || siteTaken(n) || isOccupied(n)) continue;
        if (!postGroundAllows(n, faction, false)) continue;
        double reach = -1.0;  // how deep in its land (1 = at a sector's centre)
        for (const auto& z : zones) {
            if (z.playerHeld || z.activity <= 0.0 || !sameId(z.faction, faction)) continue;
            const double d = distance(z.center, node.pos);
            const double limit = z.radius + (tight ? balance_.frontlineGap : 0.0);
            if (d <= limit) reach = std::max(reach, 1.0 - d / std::max(1.0, limit));
        }
        if (reach < 0.0) continue;
        double score = reach;
        if (tight) {
            double memory = 0.0;
            for (EdgeIndex e : graph_.edgesAt(n)) memory += routeMemory(e);
            double home = 0.0;  // close to our settlements: on our convoys' way
            for (NodeIndex s : ownedSettlements_)
                home = std::max(home, 1.0 - distance(graph_.node(s).pos, node.pos) / (2.0 * balance_.homeRange));
            score = memory * 2.0 + std::max(0.0, home) + 0.25 * reach;
        }
        if (best == kInvalidNode || score > bestScore) {
            best = n;
            bestScore = score;
        }
    }
    if (best == kInvalidNode) return false;
    if (!addEnemyPost(graph_.node(best).id, faction)) return false;
    emitPost(EventType::EnemyPostBuilt, best, faction, tight);
    return true;
}

void LogisticsSim::stepEnemyPosts(double dt) {
    auto& posts = threat_.enemyPosts();
    const auto& zones = threat_.zones();
    bool changed = false;
    // Posts whose sector fell (or went quiet) are cut off: they weaken, then go.
    for (auto it = posts.begin(); it != posts.end();) {
        if (balance_.doctrine(it->faction).beasts()) {  // beasts hold no posts (one from an older save)
            emitPost(EventType::EnemyPostGone, it->node, it->faction, false);
            it = posts.erase(it);
            changed = true;
            continue;
        }
        const bool fed = it->zone >= 0 && static_cast<std::size_t>(it->zone) < zones.size() &&
                         !zones[it->zone].playerHeld && zones[it->zone].activity > 0.0;
        bool busy = false;
        for (const auto& b : battles_) busy |= b.node == it->node && b.outcome == BattleOutcome::Ongoing;
        // Another side's place by it has its people back (raiders come home to Hyde Park round
        // a Gunner post): the post is left, nobody sits in another gang's yard (2026-12-04).
        if (!busy && it->node < graph_.nodeCount()) {
            const Vec2 at = graph_.node(it->node).pos;
            bool crowded = false;
            for (const auto& s : sites_)  // seen back (saved), not merely not yet known cleared after a load
                crowded |= !s.skipped && !s.off() && !s.native.empty() && !sameId(s.native, it->faction) && s.peopleBack &&
                           !s.peopleGone && distance(s.pos, at) <= balance_.postReach;
            if (crowded) {
                emitPost(EventType::EnemyPostGone, it->node, it->faction, false);
                it = posts.erase(it);
                changed = true;
                continue;
            }
        }
        if (!fed && !busy) {
            it->strength -= balance_.enemyPostDecayPerDay * std::max(0.0, balance_.doctrine(it->faction).postRot) * dt / 24.0;
            changed = true;
            if (it->strength < 0.25) {
                emitPost(EventType::EnemyPostGone, it->node, it->faction, false);
                it = posts.erase(it);
                continue;
            }
        }
        ++it;
    }
    // Factions under their cap set up new ones now and then.
    if (balance_.enemyPostPerDay > 0.0) {
        std::vector<std::string> factions;
        for (const auto& z : zones)
            if (!z.playerHeld && z.activity > 0.0 &&
                std::none_of(factions.begin(), factions.end(), [&](const std::string& f) { return sameId(f, z.faction); }))
                factions.push_back(z.faction);
        for (const auto& f : factions) {
            if (factionDestroyed(f) || isFriendlyNative(f)) continue;  // only those at war with us
            const Doctrine& d = balance_.doctrine(f);
            if (d.beasts()) continue;
            const bool tight = warTight(f);
            const double cap = tight ? d.postsTight : d.postsCalm;
            if (cap <= 0.0) continue;
            const auto count = std::count_if(posts.begin(), posts.end(), [&](const Checkpoint& p) { return sameId(p.faction, f); });
            if (static_cast<double>(count) >= cap) continue;
            if (rng_.chance(Rng::hazard(balance_.enemyPostPerDay / 24.0, dt))) changed |= buildEnemyPost(f, tight);
        }
    }
    if (changed) rebuildThreat();
}

void LogisticsSim::losePost(std::size_t index, const std::string& faction, int zone, double holders) {
    auto& cps = threat_.checkpoints();
    if (index >= cps.size()) return;
    Checkpoint cp = cps[index];
    cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(index));
    const Doctrine& d = balance_.doctrine(faction);
    // armies keep posts, where they can stand (else it is wrecked)
    const bool takeOver = !factionDestroyed(faction) && !d.beasts() && (d.postsCalm > 0.0 || d.postsTight > 0.0) &&
                          postGroundAllows(cp.node, faction, true);
    SimEvent e;
    e.type = EventType::CheckpointLost;
    e.time = now_;
    e.node = cp.node;
    e.pos = cp.node < graph_.nodeCount() ? graph_.node(cp.node).pos : Vec2{};
    e.zone = zone;
    e.faction = faction;
    e.flag = takeOver;
    emit(std::move(e));
    if (takeOver) {
        cp.id = nextCheckpointId_++;
        cp.faction = faction;
        cp.zone = zone;
        cp.troops = std::max(1.0, holders);
        cp.automatic = false;
        cp.mothballed = false;
        cp.building = false;
        cp.quietSince = -1.0;
        threat_.enemyPosts().push_back(cp);
    }
    rebuildThreat();
}

bool LogisticsSim::scuttleCheckpoint(const std::string& nodeId) {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode) return false;
    auto& cps = threat_.checkpoints();
    auto it = std::find_if(cps.begin(), cps.end(), [&](const Checkpoint& c) { return c.node == n; });
    if (it == cps.end()) return false;
    double back = it->troops;
    for (auto& b : battles_) {  // a raid on it: the defenders fall back in order without death rolls
        if (b.node != n || b.kind != BattleKind::CheckpointDefense || b.outcome != BattleOutcome::Ongoing) continue;
        back += b.minutemen;
        b.minutemen = 0.0;
        b.outcome = BattleOutcome::Withdrew;
        releaseBattlePostings(b.id);
        battleEndedV19(b);
        clearPendingPlanKey(pendingEnemyPlans_, 200000 + static_cast<int>(n));
        markTight(b.faction);
        emitBattle(EventType::BattleEnded, b);
    }
    returnTroops(back);
    cps.erase(it);
    rebuildThreat();
    emitPost(EventType::CheckpointScuttled, n, {}, false, back);
    return true;
}

bool LogisticsSim::postClearedByPlayer(const std::string& nodeId) {
    const NodeIndex n = graph_.find(nodeId);
    auto& posts = threat_.enemyPosts();
    auto it = std::find_if(posts.begin(), posts.end(), [&](const Checkpoint& p) { return p.node == n; });
    if (n == kInvalidNode || it == posts.end()) return false;
    Checkpoint cp = *it;
    posts.erase(it);
    markTight(cp.faction);
    // Taken by the player himself: ours, but empty until our men walk in (sendMenToPost);
    // they come back for it if nobody of ours is there in time (stepClaims).
    cp.id = nextCheckpointId_++;
    const std::string faction = cp.faction;
    cp.faction.clear();
    cp.zone = -1;
    cp.troops = 0.0;
    cp.unclaimed = true;
    cp.lostTo = faction;
    cp.retakeAt = now_ + balance_.postRetakeHours;
    cp.menAt = 0.0;
    cp.menComing = 0.0;
    cp.mothballed = false;
    cp.building = false;
    threat_.checkpoints().push_back(cp);
    rebuildThreat();
    emitPost(EventType::CheckpointCaptured, n, faction, false, 0.0);
    return true;
}

bool LogisticsSim::postOverrunInGame(const std::string& nodeId) {
    const NodeIndex n = graph_.find(nodeId);
    auto& posts = threat_.enemyPosts();
    auto it = std::find_if(posts.begin(), posts.end(), [&](const Checkpoint& p) { return p.node == n; });
    if (n == kInvalidNode || it == posts.end()) return false;
    const std::string faction = it->faction;
    posts.erase(it);
    markTight(faction);
    rebuildThreat();
    emitPost(EventType::EnemyPostGone, n, faction, true);
    return true;
}

// ---------------------------------------------------------------- creatures

bool LogisticsSim::isNight(GameHours t) const {
    const double hour = std::fmod(std::max(0.0, t), 24.0);
    const double from = balance_.nightFrom, to = balance_.nightTo;
    return from > to ? (hour >= from || hour < to) : (hour >= from && hour < to);
}

// Infestations creep back into sectors we took (a post of ours stops them), nests
// grow where nobody burns them out, roamers (deathclaws) move from road to road.
void LogisticsSim::stepCreatures(double dt) {
    auto& zones = threat_.zones();
    bool changed = false;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        auto& z = zones[i];
        const Doctrine& d = balance_.doctrine(z.faction);
        if (d.roaming > 0.0) {
            if (now_ < z.roamAt) continue;
            std::vector<NodeIndex> near, any;
            for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
                if (graph_.node(n).kind == NodeKind::Settlement) continue;
                any.push_back(n);
                if (distance(graph_.node(n).pos, z.center) <= balance_.roamRange) near.push_back(n);
            }
            const auto& pick = near.size() > 1 ? near : any;
            if (!pick.empty())
                z.center = graph_.node(pick[std::min(pick.size() - 1, static_cast<std::size_t>(rng_.uniform() * pick.size()))]).pos;
            z.modifier = rng_.chance(balance_.roamPresence) ? 1.0 : 0.0;  // mostly elsewhere
            z.playerHeld = false;
            z.assaultGarrisonUntil = 0.0;
            z.roamAt = now_ + balance_.roamHours;
            changed = true;
            continue;
        }
        if (z.heldElsewhere) continue;  // the player keeps it clear there (other_wars.cpp)
        if (z.playerHeld && d.infestation > 0.0 && d.driftPerDay > 0.0) {
            bool guarded = footholdNear(z.center, z.radius + balance_.footholdReach);
            for (const auto& cp : threat_.checkpoints())
                guarded |= cp.manned() && cp.node < graph_.nodeCount() &&
                            distance(graph_.node(cp.node).pos, z.center) <= z.radius;
            if (guarded) continue;
            const double before = z.modifier;
            z.modifier += d.driftPerDay * dt / 24.0;
            growthSinceRebuild_ += z.modifier - before;
            if (z.modifier >= balance_.reinfestAt) {  // theirs again
                returnTroops(z.garrison);
                z.garrison = 0.0;
                z.playerHeld = false;
                z.assaultGarrisonUntil = 0.0;
                z.underAttack = false;
                z.playerDefending = false;
                z.sweepPending = false;
                z.strayUntil = 0.0;
                clearPendingPlanKey(pendingEnemyPlans_, static_cast<int>(i));
                rebuildThreat();
                emitZone(EventType::ZoneReinfested, static_cast<int>(i));
            }
        } else if (!z.playerHeld && d.growthPerDay > 0.0 && z.activity > 0.0) {
            const double before = z.modifier;
            z.modifier = std::min(balance_.maxZoneModifier, z.modifier + d.growthPerDay * dt / 24.0);
            growthSinceRebuild_ += z.modifier - before;
        }
    }
    if (growthSinceRebuild_ >= 0.05) {
        growthSinceRebuild_ = 0.0;
        changed = true;
    }
    if (changed) rebuildThreat();
}

std::optional<Vec2> LogisticsSim::roadLootNear(Vec2 p, double radius) const {
    std::optional<Vec2> best;
    double bestDist = radius;
    for (const auto& l : loot_)
        if (l.lair == kInvalidNode && distance(l.pos, p) <= bestDist) {
            bestDist = distance(l.pos, p);
            best = l.pos;
        }
    return best;
}

Cargo LogisticsSim::takeRoadLoot(Vec2 p, double radius, Vec2* where) {
    auto best = loot_.end();
    double bestDist = radius;
    for (auto it = loot_.begin(); it != loot_.end(); ++it)
        if (it->lair == kInvalidNode && distance(it->pos, p) <= bestDist) {
            bestDist = distance(it->pos, p);
            best = it;
        }
    if (best == loot_.end()) return {};
    Cargo out = best->cargo;
    if (where) *where = best->pos;
    loot_.erase(best);
    return out;
}

int LogisticsSim::enemyFled(const std::string& faction, Vec2 p, int men) {
    const Doctrine& d = balance_.doctrine(faction);
    if (men <= 0 || d.infestation > 0.0) return -1;
    const double share = d.retreatShare > 0.0 ? 1.0 : 0.5;  // an army regroups, a rabble mostly scatters
    auto& zones = threat_.zones();
    int best = -1;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (zones[i].playerHeld || zones[i].skipped || zones[i].vacant || !sameId(zones[i].faction, faction)) continue;
        if (cutOff(static_cast<int>(i))) continue;  // no way in (war5.cpp)
        if (best < 0 || distance(zones[i].center, p) < distance(zones[best].center, p)) best = static_cast<int>(i);
    }
    if (best < 0) return -1;
    auto& z = zones[static_cast<std::size_t>(best)];
    z.modifier = std::min(balance_.maxZoneModifier, z.modifier + balance_.fledStrength * men * share);
    rebuildThreat();
    return best;
}

double LogisticsSim::diversionAgainst(const std::string& faction, int zone) const {
    double share = 0.0;
    for (const auto& d : diversions_)
        if (d.until > now_ && d.zone != zone && sameId(d.faction, faction)) share = std::max(share, d.share);
    return std::clamp(share, 0.0, 0.9);
}

double LogisticsSim::siteHeading(NodeIndex n) const {
    if (n >= graph_.nodeCount()) return 0.0;
    if (graph_.node(n).heading >= 0.0) return graph_.node(n).heading;  // marked in game
    EdgeIndex pick = kInvalidEdge;
    for (EdgeIndex e : graph_.edgesAt(n))
        if (pick == kInvalidEdge || threat_.rawEdgeIndex(e) > threat_.rawEdgeIndex(pick)) pick = e;
    if (pick == kInvalidEdge) return 0.0;
    const Vec2 a = graph_.node(n).pos;
    const Vec2 b = graph_.node(graph_.edge(pick).other(n)).pos;
    double deg = std::atan2(b.x - a.x, b.y - a.y) * 180.0 / 3.14159265358979323846;
    return deg < 0.0 ? deg + 360.0 : deg;
}

int LogisticsSim::siteTier(const std::string& nodeId) const {
    const int danger = siteDanger(nodeId);
    return danger < 0 ? -1 : static_cast<int>(balance_.checkpointTier(danger));
}

DispatchError LogisticsSim::buildRefusal(const std::string& originId, const std::string& siteId) const {
    const NodeIndex origin = graph_.find(originId);
    const NodeIndex site = graph_.find(siteId);
    if (origin == kInvalidNode || site == kInvalidNode || siteTier(siteId) < 0) return DispatchError::UnknownNode;
    if (origin == site) return DispatchError::SameNode;
    const NodeKind kind = graph_.node(site).kind;
    if (kind == NodeKind::Settlement || kind == NodeKind::Lair) return DispatchError::NoRoute;
    if (siteTaken(site) || isOccupied(origin) || isOccupied(site)) return DispatchError::Occupied;
    const auto route = planRoute(originId, siteId, CarrierKind::Brahmin);
    if (!route || route->empty()) return DispatchError::NoRoute;
    return DispatchError::None;
}

DispatchResult LogisticsSim::dispatchBuild(DispatchOrder order, const std::string& siteId, bool automatic, int chosen) {
    const NodeIndex site = graph_.find(siteId);
    DispatchResult refused;
    refused.error = buildRefusal(order.originId, siteId);
    if (refused.error != DispatchError::None) return refused;
    const int tier = chosen >= 0 ? std::min(chosen, static_cast<int>(balance_.checkpointTiers.size()) - 1)
                                 : siteTier(siteId);
    order.destinationId = graph_.node(site).id;
    order.build = true;
    order.buildAutomatic = automatic;
    order.buildTier = static_cast<std::uint32_t>(tier);
    order.escortTroops = balance_.checkpointTiers[static_cast<std::size_t>(tier)].troops;
    if (automatic) {  // C.H.A.S.E. sends it by itself: the rule for such convoys
        const auto route = planRoute(order.originId, order.destinationId, CarrierKind::Brahmin);
        const int need = route ? autoConvoyEscort(*route, CarrierKind::Brahmin,
                                                  std::max<std::uint32_t>(1, order.carrierCount))
                               : 0;
        if (need < 0 || need > autoConvoySpareMen()) {
            refused.error = DispatchError::NoEscort;
            // tried again after autoConvoyRetryHours (nextAutoCheckpoints' cooldown)
            autoCheckpointTried_ = now_ - std::max(0.0, balance_.autoCheckpointCooldownHours - balance_.autoConvoyRetryHours);
            return refused;
        }
        // The post's crew walks with it and counts as escort; the road may need more men
        // (they come back once the post is built, arrive()).
        const double crew = std::clamp(order.escortTroops, 0.0, manpower_);
        const double extra = std::max(0.0, static_cast<double>(need) - crew);
        if (extra > 0.0) {
            EscortSpec spec;
            spec.minutemen = extra;
            spec.progressBonus = recruitBonus_;
            order.escortPower += escortPower(balance_, spec);
            order.escortTroops = crew + extra;
        }
    }
    const DispatchResult res = dispatch(order);
    if (res && automatic) autoCheckpointTried_ = now_;
    return res;
}

double LogisticsSim::routeWinChance(const Route& route, double defense) const {
    defense = std::max(0.0, defense);
    double worst = 0.0;  // the strongest attack on the way (startAmbush's, without guns or Glowing Ones)
    for (std::size_t i = 0; i < route.steps.size(); ++i) {
        const auto& step = route.steps[i];
        // a post on the way that robs our convoys stops this one too (not at its end)
        if (i + 1 < route.steps.size())
            if (const Checkpoint* p = threat_.enemyPostAt(step.to); p && postActNow(*p) == PostAct::Rob)
                worst = std::max(worst, std::max(0.1, postDefense(*p)));
        const double threat = threat_.edgeThreat(step.edge);
        if (rateAt(balance_.ambushPerHour, threat) <= 0.0) continue;  // nobody ambushes there
        worst = std::max(worst, std::max(0.1, threat_.edgeSample(step.edge).value * balance_.attackPerStrength));
    }
    if (worst <= 0.0) return 1.0;
    return defense / (defense + worst);
}

int LogisticsSim::autoConvoyEscort(const Route& route, CarrierKind carrier, std::uint32_t carriers) const {
    const double armor = balance_.carrier(carrier).armor * static_cast<double>(std::max<std::uint32_t>(1, carriers));
    const int cap = static_cast<int>(std::floor(std::max(0.0, balance_.autoConvoyMaxEscort)));
    for (int men = 0; men <= cap; ++men) {
        double power = 0.0;
        if (men > 0) {  // as the shell run sends them: escortPower x morale, player level 1
            EscortSpec spec;
            spec.minutemen = men;
            spec.progressBonus = recruitBonus_;
            power = escortPower(balance_, spec) * moraleFactor(escortMorale(balance_, spec));
        }
        if (routeWinChance(route, armor + power) >= balance_.autoConvoyMinWin) return men;
    }
    return -1;
}

double LogisticsSim::autoConvoySpareMen() const {
    return std::max(0.0, std::floor(manpower_) - std::max(0.0, balance_.autoConvoyKeepMen));
}

bool LogisticsSim::autoConvoyMayGo(const Route& route, double escortMen, CarrierKind carrier,
                                   std::uint32_t carriers) const {
    const int need = autoConvoyEscort(route, carrier, carriers);
    return need >= 0 && escortMen + 1e-9 >= static_cast<double>(need);
}

int LogisticsSim::siteDanger(const std::string& nodeId) const {
    const NodeIndex n = graph_.find(nodeId);
    if (n == kInvalidNode) return -1;
    int level = 0;
    for (EdgeIndex e : graph_.edgesAt(n)) level = std::max(level, threat_.edgeIndex(e));
    return level;
}

std::vector<std::string> LogisticsSim::checkpointSuppliers(const std::string& nodeId, std::size_t max) const {
    const NodeIndex site = graph_.find(nodeId);
    if (site == kInvalidNode) return {};
    std::vector<NodeIndex> owned;
    for (NodeIndex n : ownedSettlements_)
        if (!isOccupied(n) && n != site) owned.push_back(n);
    const Vec2 p = graph_.node(site).pos;
    std::stable_sort(owned.begin(), owned.end(), [&](NodeIndex a, NodeIndex b) {
        return distance(graph_.node(a).pos, p) < distance(graph_.node(b).pos, p);
    });
    std::vector<std::string> out;
    for (std::size_t i = 0; i < owned.size() && i < max; ++i) out.push_back(graph_.node(owned[i]).id);
    return out;
}

int LogisticsSim::autoCheckpointCount() const {
    int count = 0;
    for (const auto& cp : threat_.checkpoints()) count += cp.automatic && !cp.mothballed ? 1 : 0;
    for (const auto& c : caravans_) count += c.buildAutomatic ? 1 : 0;  // on their way
    return count;
}

std::vector<std::string> LogisticsSim::nextAutoCheckpoints() {
    std::vector<std::string> out;
    if (!autoCheckpoints_ || autoCheckpointCount() >= balance_.autoCheckpointMax) return out;
    if (now_ - autoCheckpointTried_ < balance_.autoCheckpointCooldownHours) return out;
    for (const auto& id : checkpointSites()) {
        if (siteDanger(id) < balance_.autoCheckpointMinThreat) break;  // sorted: none further
        if (checkpointSuppliers(id).empty()) continue;  // nobody could pay
        const int troops = balance_.checkpointTiers[static_cast<std::size_t>(siteTier(id))].troops;
        if (manpower_ - troops < balance_.autoCheckpointReserve) continue;  // a smaller post may fit
        out.push_back(id);
    }
    if (!out.empty()) {
        // A shorter wait (autoCheckpointRetryHours) if no payer affords it; a build starts the full cooldown.
        const double retryWait = std::clamp(balance_.autoCheckpointRetryHours, 0.0, std::max(0.0, balance_.autoCheckpointCooldownHours));
        autoCheckpointTried_ = now_ - std::max(0.0, balance_.autoCheckpointCooldownHours - retryWait);
    }
    return out;
}

// Automatic checkpoints whose roads have had no threat (before their own cover) for
// Balance::autoCheckpointQuietDays are mothballed: the post
// stands, the soldiers come home and it no longer counts toward the cap. When danger
// comes back it is manned again at once, with no new materials, if the pool has the
// soldiers and the cap allows.
void LogisticsSim::stepCheckpoints() {
    bool changed = false;
    for (auto& cp : threat_.checkpoints()) {
        if (cp.building && now_ + kEps >= cp.readyAt && cp.node < graph_.nodeCount()) {
            cp.building = false;
            if (cp.troops < 0.5) cp.mothballed = true;
            SimEvent done;
            done.type = EventType::CheckpointBuilt;
            done.time = now_;
            done.node = cp.node;
            done.pos = graph_.node(cp.node).pos;
            done.ours = cp.troops;
            emit(std::move(done));
            changed = true;
        }
        if (!cp.automatic || cp.building || cp.node >= graph_.nodeCount()) continue;
        bool busy = false;
        for (const auto& b : battles_)
            busy |= b.node == cp.node && b.kind == BattleKind::CheckpointDefense && b.outcome == BattleOutcome::Ongoing;
        if (busy) continue;
        int raw = 0;
        for (EdgeIndex e : graph_.edgesAt(cp.node)) raw = std::max(raw, threat_.rawEdgeIndex(e));
        SimEvent e;
        e.time = now_;
        e.node = cp.node;
        e.pos = graph_.node(cp.node).pos;
        if (cp.mothballed) {
            const auto& tiers = balance_.checkpointTiers;
            const double troops = tiers.empty()
                                      ? static_cast<double>(balance_.checkpointTroops)
                                      : static_cast<double>(tiers[balance_.tierOfStrength(cp.strength)].troops);
            if (raw == 0 || manpower_ - troops < balance_.autoCheckpointReserve ||
                autoCheckpointCount() >= balance_.autoCheckpointMax)
                continue;
            cp.mothballed = false;
            cp.quietSince = -1.0;
            cp.troops = troops;
            manpower_ -= troops;
            e.type = EventType::CheckpointRemanned;
            e.ours = troops;
        } else if (raw > 0) {
            cp.quietSince = -1.0;
            continue;
        } else if (cp.quietSince < 0.0) {
            cp.quietSince = now_;
            continue;
        } else if (now_ - cp.quietSince >= balance_.autoCheckpointQuietDays * 24.0) {
            cp.mothballed = true;
            e.type = EventType::CheckpointMothballed;
            e.ours = cp.troops;
            returnTroops(cp.troops);
            cp.troops = 0.0;
        } else {
            continue;
        }
        emit(std::move(e));
        changed = true;
    }
    if (changed) rebuildThreat();
}

bool LogisticsSim::removeCheckpoint(CheckpointId id) {
    auto& cps = threat_.checkpoints();
    auto it = std::find_if(cps.begin(), cps.end(), [&](const Checkpoint& c) { return c.id == id; });
    if (it == cps.end()) return false;
    returnTroops(it->troops);
    cps.erase(it);
    rebuildThreat();
    return true;
}

bool LogisticsSim::setZoneModifier(const std::string& zoneId, double modifier) {
    for (auto& z : threat_.zones()) {
        if (sameId(z.id, zoneId)) {
            z.modifier = std::max(0.0, modifier);  // stays until changed again
            rebuildThreat();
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

std::string LogisticsSim::zoneName(int zone) const {
    return zone >= 0 && placeKnowledge(PlaceKind::Sector, static_cast<std::size_t>(zone)).level >= KnowledgeLevel::Heard
               ? rawZoneName(zone) : "an unknown place";
}

std::string LogisticsSim::rawZoneName(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return "?";
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
        if (zoneOfLair(n) == zone) return graph_.node(n).name;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    return z.name.empty() ? z.id : z.name;
}

// ---------------------------------------------------------------- war layer

bool LogisticsSim::takesCaptivesFrom(const std::string& faction, std::optional<BattlePlan> plan) const {
    // lore: the Gunners do not give up, unless surrounded and trusting our mercy (the same
    // rule as MoraleAndCrowd.CanSurrender in 3D)
    if (sameId(faction, "gunners")) return plan && *plan == BattlePlan::Encircle && mercy_ >= 0.7;
    const Doctrine& d = balance_.doctrine(faction);
    return !d.noSurrender && !d.noRout && d.infestation <= 0.0;
}

bool LogisticsSim::lairCleared(const std::string& lairId, bool decisive, std::optional<BattlePlan> plan) {
    const int zi = zoneOfLair(graph_.find(lairId));
    if (zi < 0) return false;
    auto& zones = threat_.zones();
    auto& z = zones[static_cast<std::size_t>(zi)];
    if (z.playerHeld || z.skipped) return false;
    learnSector(zi, KnowledgeLevel::Found, "Taken by our troops");
    learnNearby(z.center, balance_.knowledgeReportRange, balance_.knowledgeReportCount,
                KnowledgeLevel::Found, "Captured papers", z.faction);
    const Doctrine& d = balance_.doctrine(z.faction);
    const bool routed = decisive && d.retreatShare > 0.0;  // only armies can rout

    if (!routed && d.retreatShare > 0.0) {
        // Orderly retreat: part of the strength gathers in the faction's nearest sector to
        // plan a counterattack (war7.cpp: for a while, then it strikes or drifts away).
        regroupFrom(zi, d.retreatShare * z.strength * z.modifier);
    }

    z.playerHeld = true;
    z.vacant = false;
    z.underAttack = false;
    z.playerDefending = false;
    clearPendingPlanKey(pendingEnemyPlans_, zi);
    z.modifier = routed ? d.routResidual : d.residual;
    z.strayUntil = routed ? now_ + balance_.strayDays * 24.0 : 0.0;
    markTight(z.faction);
    double& fear = entryFactionMap(fearOfUs_, z.faction);
    fear = std::clamp(fear + balance_.fearGainPerTake, 0.0, 1.0);
    rebuildThreat();
    paySalvage(zi, plan);
    freeCapturedSpiesIn(zi);
    emitZone(EventType::ZoneTaken, zi, routed);
    return true;
}

void LogisticsSim::paySalvage(int zone, std::optional<BattlePlan> plan) {
    const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    const Doctrine& d = balance_.doctrine(z.faction);
    // The stronger the sector, the more it held. Captives only from those who give up.
    const double size = std::max(0.5, z.strength / 3.0);
    const double captives = takesCaptivesFrom(z.faction, plan) ? std::floor(d.captives * size) : 0.0;
    lastSalvage_ = {d.salvageWeapons * size, d.salvageSupplies * size, captives, zone};
    addToArsenal(lastSalvage_.weapons, lastSalvage_.supplies);
    manpower_ = std::min(manpowerLimit(), manpower_ + lastSalvage_.recruits);
}

// A won raid (a player asked 2026-11-13 what a raid gives: it was only a flat 30%
// for 3 days). Our men carry home part of the supply train (salvage x raidLootShare),
// and the share of the train they killed sets how weak and for how long the sector
// stays: x0.5 (none killed) to x1.5 (all of it).
void LogisticsSim::raidDone(Battle& b) {
    auto& z = threat_.zones()[static_cast<std::size_t>(b.zone)];
    const double share = b.startEnemy > 0.0 ? std::clamp((b.startEnemy - b.enemy) / b.startEnemy, 0.0, 1.0) : 0.0;
    const double hit = 0.5 + share;
    z.suppression = std::max(z.suppression, std::min(0.9, balance_.raidSuppression * hit));
    z.suppressedUntil = std::max(z.suppressedUntil, now_ + balance_.raidDays * 24.0 * hit);
    entryFactionMap(raidCooldownUntil_, z.id) = now_ + balance_.raidCooldownHours;
    rebuildThreat();
    const Doctrine& d = balance_.doctrine(z.faction);
    const double size = std::max(0.5, z.strength / 3.0) * std::max(0.0, balance_.raidLootShare) * hit;
    lastSalvage_ = {d.salvageWeapons * size, d.salvageSupplies * size, 0.0, b.zone};
    addToArsenal(lastSalvage_.weapons, lastSalvage_.supplies);
    const int days = std::max(1, static_cast<int>(std::lround(balance_.raidDays * hit)));
    b.note = "Raid done. They need about " + std::to_string(days) + " days to recover.";
}

bool LogisticsSim::lairRespawned(const std::string& lairId) {
    const int zi = zoneOfLair(graph_.find(lairId));
    if (zi < 0) return false;
    const auto& z = threat_.zones()[static_cast<std::size_t>(zi)];
    // Taken by an assault the player has not seen yet: the game never cleared it.
    if (!z.playerHeld || z.underAttack || z.sweepPending || leftToOtherWar(zi)) return false;
    startZoneAttack(zi, 1.0);
    return true;
}

int LogisticsSim::lairFoundRespawned(const std::string& lairId) {
    return peopleBackInHeldZone(zoneOfLair(graph_.find(lairId)));
}

// The game brought a place's people back in a sector we hold (respawned, or never cleared):
// one rule for lairs and places (2026-12-04: Northern Star's raiders came back round our camp
// and nothing happened). A garrison there deals with them (they are found dead when the
// player comes: a sweep); with nobody there it is an attack on the sector.
int LogisticsSim::peopleBackInHeldZone(int zi) {
    if (zi < 0 || static_cast<std::size_t>(zi) >= threat_.zones().size()) return 0;
    auto& z = threat_.zones()[static_cast<std::size_t>(zi)];
    if (!z.playerHeld || z.underAttack || z.sweepPending || leftToOtherWar(zi)) return 0;
    if (z.garrison >= 1.0) {
        z.sweepPending = true;
        return 1;
    }
    startZoneAttack(zi, 1.0);
    return 2;
}

bool LogisticsSim::isFrontline(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.playerHeld || z.skipped || z.activity <= 0.0) return false;
    for (const auto& o : zones) {
        if (o.playerHeld || o.vacant || o.skipped || o.activity <= 0.0) continue;
        if (distance(o.center, z.center) - o.radius - z.radius <= balance_.frontlineGap) return true;
    }
    return false;
}

double LogisticsSim::zoneDefense(int zone) const {
    const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    double defense = z.garrison * balance_.troopPower +
                     siteBonusNear(SiteRole::Base, z.center, balance_.siteBaseRange) * balance_.siteBaseDefense *
                         balance_.troopPower;  // our bases nearby (war4.cpp)
    if (z.defensePlan == static_cast<std::uint8_t>(BattlePlan::Barrage)) defense += artilleryAt(z.center);
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, z.center) <= z.radius)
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
        e.winChance = defenseWinChance(zoneDefense(zone), z.attackPower, z.garrison);
        rollEnemyPlan(z.faction, zone, z.center, e.note);  // war2.cpp
        if (feintAt(zone) == 2) e.note = "Scouts: only a few of them. It may be a feint.";  // war3.cpp
        if (flag) e.note = "Nobody saw them coming: they are almost here.";  // late word (flag)
        int source = -1;
        double nearest = std::numeric_limits<double>::infinity();
        const auto& zones = threat_.zones();
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& candidate = zones[i];
            if (candidate.skipped || candidate.playerHeld || candidate.vacant || candidate.activity <= 0.0 ||
                !sameId(candidate.faction, z.faction)) continue;
            const auto d = distance(candidate.center, z.center);
            if (d < nearest) {
                source = static_cast<int>(i);
                nearest = d;
            }
        }
        if (source < 0 || placeKnowledge(PlaceKind::Sector, source).level == KnowledgeLevel::Unknown)
            e.note = "Attack " + attackOrigin(source, z.center) + "." + (e.note.empty() ? "" : " " + e.note);
    }
    emit(std::move(e));
}

void LogisticsSim::startZoneAttack(int zone, double rateFactor) {
    if (leftToOtherWar(zone)) return;  // that war fights there (other_wars.cpp)
    auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    const Doctrine& d = balance_.doctrine(z.faction);
    z.underAttack = true;
    z.playerDefending = false;
    z.attackDeadline = now_ + balance_.zoneHoldHours;
    for (const auto& cp : threat_.checkpoints())  // a checkpoint sees them coming
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, z.center) <= z.radius) {
            z.attackDeadline += balance_.checkpointWarningHours;
            break;
        }
    z.attackPower = z.strength * z.activity * balance_.attackPerStrength * d.attackMult * rateFactor *
                    factionSiteBonus(z.faction);  // their developed sites (war4.cpp)
    // Where they set out: their nearest sector.
    int from = -1;
    {
        const auto& zones = threat_.zones();
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& o = zones[i];
            if (o.playerHeld || o.skipped || o.vacant || o.activity <= 0.0 || !sameId(o.faction, z.faction)) continue;
            if (from < 0 || distance(o.center, z.center) < distance(zones[static_cast<std::size_t>(from)].center, z.center))
                from = static_cast<int>(i);
        }
    }
    if (feintsOff_) {  // the real strike after a feint: less time to answer it (war3.cpp)
        z.attackDeadline = now_ + (z.attackDeadline - now_) * balance_.feintWarning;
    } else {           // or this one is the feint
        z.attackPower *= planFeint(z.faction, zone, from, z.center);
    }
    // The word comes now only if someone of ours sees them set out (war2.cpp).
    z.warnAt = 0.0;
    if (!attackSeen(from, z.center, z.radius)) {
        z.warnAt = std::max(now_, z.attackDeadline - balance_.unseenWarningHours);
        if (z.warnAt > now_) return;  // stepUnseenWarnings gives it then
        z.warnAt = 0.0;
    }
    emitZone(EventType::ZoneAttacked, zone);
}

void LogisticsSim::loseZone(int zone, bool withdrawn) {
    auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    // Checkpoints inside the sector are overrun (an army keeps them as its own); skip posts still building.
    auto& cps = threat_.checkpoints();
    const auto& tiers = balance_.checkpointTiers;
    for (std::size_t i = cps.size(); i-- > 0;) {
        if (!cps[i].building && cps[i].node < graph_.nodeCount() &&
            distance(graph_.node(cps[i].node).pos, z.center) <= z.radius) {
            const double holders = tiers.empty()
                                       ? static_cast<double>(balance_.checkpointTroops)
                                       : static_cast<double>(tiers[balance_.tierOfStrength(cps[i].strength)].troops);
            losePost(i, z.faction, zone, holders);
        }
    }
    z.garrison = 0.0;
    z.playerHeld = false;
    z.heldElsewhere = false;
    z.assaultGarrisonUntil = 0.0;
    z.underAttack = false;
    z.playerDefending = false;
    z.sweepPending = false;
    z.strayUntil = 0.0;
    z.modifier = 1.0;
    clearPendingPlanKey(pendingEnemyPlans_, zone);
    rebuildThreat();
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

bool LogisticsSim::playerAtZone(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    if (playerInsideZone_ == zone) return true;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    return playerOutdoors_ && distance(playerSpot_, z.center) <= z.radius;
}

bool LogisticsSim::playerAtSettlement(NodeIndex node) const {
    if (node == kInvalidNode || node >= graph_.nodeCount()) return false;
    return playerOutdoors_ && distance(playerSpot_, graph_.node(node).pos) <= balance_.awaitPlayerReach;
}

bool LogisticsSim::zoneAwaitsPlayer(int zone) const {
    if (!playerAtZone(zone)) return false;
    const auto it = zoneAwaited_.find(zone);
    return it == zoneAwaited_.end() || it->second < balance_.awaitPlayerTicks;
}

bool LogisticsSim::settlementAwaitsPlayer(const SettlementState& s) const {
    if (!playerAtSettlement(s.node)) return false;
    const auto it = nodeAwaited_.find(s.node);
    return it == nodeAwaited_.end() || it->second < balance_.awaitPlayerTicks;
}

void LogisticsSim::notePlayerTick() {
    for (auto& b : battles_) if (campWaits(b)) ++b.campWait;
    auto& zones = threat_.zones();
    for (auto it = zoneAwaited_.begin(); it != zoneAwaited_.end();) {
        const bool attacked = it->first >= 0 && static_cast<std::size_t>(it->first) < zones.size() &&
                              zones[static_cast<std::size_t>(it->first)].underAttack;
        it = attacked ? std::next(it) : zoneAwaited_.erase(it);
    }
    for (auto it = nodeAwaited_.begin(); it != nodeAwaited_.end();) {
        const SettlementState* s = nullptr;
        for (const auto& st : settlements_)
            if (st.node == it->first) s = &st;
        it = s && s->underAttack ? std::next(it) : nodeAwaited_.erase(it);
    }
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (z.playerHeld && z.underAttack && !z.playerDefending && now_ >= z.attackDeadline && playerAtZone(zi))
            ++zoneAwaited_[zi];
    }
    for (const auto& s : settlements_)
        if (s.underAttack && !s.playerDefending && now_ >= s.attackDeadline && playerAtSettlement(s.node))
            ++nodeAwaited_[s.node];
}

int LogisticsSim::zoneAttackAtHand() const {
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (z.playerHeld && z.underAttack && !z.playerDefending && now_ >= z.attackDeadline && !zoneInBattle(zi) &&
            zoneAwaitsPlayer(zi))
            return zi;
    }
    return -1;
}

bool LogisticsSim::attackAtHand(std::string* a_where) const {
    for (const auto& b : battles_)
        if (campWaits(b)) {
            if (a_where) *a_where = "Minutemen camp";
            return true;
        }
    if (const int zi = zoneAttackAtHand(); zi >= 0) {
        if (a_where) *a_where = zoneName(zi);
        return true;
    }
    for (const auto& s : settlements_) {
        if (!s.underAttack || s.occupied || s.playerDefending || now_ < s.attackDeadline || settlementInBattle(s.node) ||
            !settlementAwaitsPlayer(s))
            continue;
        if (a_where) *a_where = s.node < graph_.nodeCount() ? graph_.node(s.node).name : std::string();
        return true;
    }
    return false;
}

bool LogisticsSim::playerLeavesZoneDefense(int zone, double share) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.underAttack) return false;
    if (share < 0.0) {  // the game was loaded mid-fight: nothing settled, they wait for him again
        z.playerDefending = false;
        zoneAwaited_.erase(zone);
        return true;
    }
    z.attackPower *= 1.0 - std::clamp(share, 0.0, 1.0);
    z.playerDefending = false;
    zoneAwaited_[zone] = balance_.awaitPlayerTicks;  // he went: the garrison fights the rest now
    return true;
}

double LogisticsSim::zoneAttackers(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    return z.underAttack ? enemyTroops(z.attackPower) : 0.0;
}

bool LogisticsSim::playerDefendsZone(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.underAttack) return false;
    z.playerDefending = true;
    tookBait(zone);  // war3.cpp: if it was a feint, he fell for it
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
        clearPendingPlanKey(pendingEnemyPlans_, zone);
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

double LogisticsSim::manpowerLimit() const {
    const int recruiting = std::max(0, recruitSettlements_ - occupiedCount());
    return std::max(balance_.manpowerCap, recruiting * balance_.manpowerPerSettlementCap);
}

double LogisticsSim::armySize() const {
    double n = manpower_;
    for (const auto& z : threat_.zones()) n += z.playerHeld ? z.garrison : 0.0;
    for (const auto& s : settlements_) n += s.garrison;
    for (const auto& cp : threat_.checkpoints()) n += cp.troops;
    for (const auto& b : battles_)
        if (b.outcome == BattleOutcome::Ongoing && (b.camp.empty() || b.kind != BattleKind::CheckpointDefense)) n += b.minutemen;
    for (const auto& c : caravans_) n += c.escortTroops;
    return n + combatSiteStaff();  // war4.cpp: combat site roles only
}

double LogisticsSim::enemyScale() const {
    if (balance_.manpowerCap <= 0.0) return 1.0;
    const double above = std::max(0.0, armySize() - balance_.manpowerCap);
    return std::min(balance_.enemyGrowthMax, 1.0 + balance_.enemyGrowth * above / balance_.manpowerCap);
}

void LogisticsSim::addToArsenal(double weapons, double supplies) {
    weapons_ = std::max(0.0, weapons_ + weapons);
    supplies_ = std::max(0.0, supplies_ + supplies);
}

double LogisticsSim::armedShare() const {
    const double army = armySize();
    return army <= 0.0 ? 1.0 : std::clamp(weapons_ / army, 0.0, 1.0);
}

double LogisticsSim::armedPower() const {
    const double a = armedShare();
    return a + (1.0 - a) * balance_.unarmedPower;
}

void LogisticsSim::returnTroops(double troops) {
    manpower_ = std::min(manpowerLimit(), manpower_ + std::max(0.0, troops));
}

void LogisticsSim::stepWar(double dt) {
    // Occupied settlements are still owned in the game, but give no recruits.
    const int recruiting = std::max(0, recruitSettlements_ - occupiedCount());
    manpower_ = std::min(manpowerLimit(),
                         manpower_ + dt / 24.0 * balance_.manpowerPerSettlementDay *
                                         recruiting * (1.0 + recruitBonus_) * recruitmentMultiplier());
    if (synthProduction_ && standingOf("institute") != FactionStanding::Destroyed)
        returnSynths(dt / 24.0 * balance_.synthPerDay);
    auto& zones = threat_.zones();
    bool changed = false;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (!z.playerHeld || z.skipped) continue;
        const Doctrine& d = balance_.doctrine(z.faction);
        if (z.strayUntil > 0.0 && z.strayUntil <= now_) {  // the stragglers are gone
            z.strayUntil = 0.0;
            z.modifier = d.residual;
            changed = true;
        }
        if (z.underAttack) {
            if (z.warnAt > 0.0 && now_ >= z.warnAt) {  // nobody saw them: the garrison sees them at the edge
                z.warnAt = 0.0;
                emitZone(EventType::ZoneAttacked, zi, true);
            }
            if (z.playerDefending || now_ < z.attackDeadline || zoneInBattle(zi)) continue;
            if (zoneAwaitsPlayer(zi)) continue;  // at the gate, where the player is: they wait for him
            // The attack arrives: the garrison and checkpoints fight it in rounds.
            Battle b;
            b.kind = BattleKind::ZoneDefense;
            b.zone = zi;
            b.faction = z.faction;
            b.pos = z.center;
            b.minutemen = z.garrison;
            z.garrison = 0.0;  // in the fight; survivors come back on a win
            b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
            b.artillery = artilleryAt(z.center);
            b.fixedDefense = zoneDefense(zi);  // checkpoints (garrison now 0)
            if (z.defensePlan == static_cast<std::uint8_t>(BattlePlan::Barrage))
                b.fixedDefense = std::max(0.0, b.fixedDefense - b.artillery);  // counted as a barrage instead
            b.supply = supplyAt(z.center);
            b.enemy = enemyTroops(z.attackPower);
            b.plan = static_cast<BattlePlan>(std::min<std::uint8_t>(z.defensePlan, kBattlePlanCount - 1));
            startBattle(b);
            continue;
        }
        if (z.activity <= 0.0 || leftToOtherWar(zi)) continue;  // (that war defends it: other_wars.cpp)
        // Destroyed Institute remnants strictly guard their existing sites on last standing orders.
        if ((sameId(z.faction, "institute") || sameId(z.faction, "synths")) && factionDestroyed("institute")) continue;
        const bool factionAlive = std::any_of(zones.begin(), zones.end(), [&](const InfluenceZone& o) {
            return !o.playerHeld && !o.vacant && !o.skipped && o.activity > 0.0 && sameId(o.faction, z.faction);
        });
        if (!factionAlive) continue;
        // Counterattacks: often on the frontline, rarely in the rear, less while routed
        // or while our raids keep the enemy next door short of supplies.
        double factor = isFrontline(zi) ? 1.0 : balance_.rearAttackFactor;
        if (z.strayUntil > now_) factor *= 0.3;
        double suppressed = 0.0;
        for (const auto& o : zones)
            if (!o.playerHeld && !o.vacant && !o.skipped && o.activity > 0.0 &&
                distance(o.center, z.center) - o.radius - z.radius <= balance_.frontlineGap)
                suppressed = std::max(suppressed, o.suppression);
        factor *= 1.0 - suppressed;
        factor *= 1.0 - diversionAgainst(z.faction, zi);  // drawn away by our feint
        double powerFactor = factor;                      // siteAttention scales attack rate only, not army size
        factor *= 1.0 + siteAttention(z.center);          // our developed sites draw them (war4.cpp)
        factor *= regroupAttackFactor(zi);                // survivors gathered to take it back (war7.cpp)
        if (rng_.chance(Rng::hazard(d.attackPerDay * factor / 24.0, dt))) {
            powerFactor *= useRegroup(zi);                // the gathered men go in
            startZoneAttack(zi, powerFactor);
        }
    }

    // Raids on checkpoints standing in enemy land (inside a held sector they are
    // covered by the sector's own defense).
    for (std::size_t i = 0; i < threat_.checkpoints().size(); ++i) {
        const auto& cp = threat_.checkpoints()[i];
        if (!cp.manned() || cp.node >= graph_.nodeCount()) continue;  // nobody there to raid yet
        const Vec2 p = graph_.node(cp.node).pos;
        bool covered = false, busy = false;
        int enemy = -1;
        for (std::size_t k = 0; k < zones.size(); ++k) {
            const auto& o = zones[k];
            if (o.skipped || distance(o.center, p) > o.radius) continue;
            if (o.playerHeld) covered = true;
            else if (!o.vacant && o.activity > 0.0 &&
                     !((sameId(o.faction, "institute") || sameId(o.faction, "synths")) && factionDestroyed("institute")) &&
                     (enemy < 0 || o.strength > zones[enemy].strength))
                enemy = static_cast<int>(k);
        }
        for (const auto& b : battles_)
            busy |= b.node == cp.node && b.outcome == BattleOutcome::Ongoing;
        if (covered || busy || enemy < 0) continue;
        if (rng_.chance(Rng::hazard(balance_.checkpointRaidPerDay * zones[enemy].activity / 24.0, dt))) {
            startCheckpointRaid(i, enemy);
            raidStarted_ = true;
            break;  // the list may change; others next step
        }
    }
    if (changed) rebuildThreat();
    raidCamps(dt);
    stepSettlements(dt);
}

// ---------------------------------------------------------------- settlements

const SettlementState* LogisticsSim::settlement(const std::string& nodeId) const {
    const NodeIndex n = graph_.find(nodeId);
    for (const auto& s : settlements_)
        if (s.node == n) return &s;
    return nullptr;
}

SettlementState* LogisticsSim::findSettlement(const std::string& nodeId) {
    return const_cast<SettlementState*>(std::as_const(*this).settlement(nodeId));
}

bool LogisticsSim::isOccupied(NodeIndex n) const {
    for (const auto& s : settlements_)
        if (s.node == n) return s.occupied;
    return false;
}

int LogisticsSim::occupiedCount() const {
    int n = 0;
    for (const auto& s : settlements_) n += s.occupied ? 1 : 0;
    return n;
}

bool LogisticsSim::setSettlementDefense(const std::string& nodeId, double rating, double settlers) {
    SettlementState* s = findSettlement(nodeId);
    if (!s) return false;
    s->defenseRating = std::max(0.0, rating);
    s->settlers = std::max(0.0, settlers);
    return true;
}

bool LogisticsSim::setSettlementHappiness(const std::string& nodeId, double happiness) {
    SettlementState* s = findSettlement(nodeId);
    if (!s) return false;
    s->happiness = std::clamp(happiness, 0.0, 100.0);
    return true;
}

double LogisticsSim::assignSettlementGarrison(const std::string& nodeId, double troops) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || s->occupied) return 0.0;
    const double moved = troops >= 0.0 ? std::min(troops, manpower_) : -std::min(-troops, s->garrison);
    manpower_ -= moved;
    s->garrison += moved;
    return moved;
}

// The strongest active enemy sector whose edge is within frontlineGap, or -1 (rear).
int LogisticsSim::settlementFront(NodeIndex n) const {
    const Vec2 p = graph_.node(n).pos;
    const auto& zones = threat_.zones();
    int best = -1;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (z.playerHeld || z.activity <= 0.0 || distance(z.center, p) - z.radius > balance_.frontlineGap) continue;
        // Seen in game 2026-11-11: deathclaws occupied Abernathy Farm. Creatures never
        // attack or hold a settlement (and must not hide the army next to them).
        if (balance_.doctrine(z.faction).infestation > 0.0) continue;
        if ((sameId(z.faction, "institute") || sameId(z.faction, "synths")) && factionDestroyed("institute")) continue;
        if (best < 0 || z.strength * z.modifier > zones[best].strength * zones[best].modifier)
            best = static_cast<int>(i);
    }
    return best;
}

// Walls and turrets, the settlers manning them, the garrison and checkpoints nearby.
double LogisticsSim::settlementDefense(const SettlementState& s) const {
    const Vec2 p = graph_.node(s.node).pos;
    double defense = s.defenseRating * balance_.defensePerRating +
                     (s.garrison + s.settlers * balance_.settlerMilitia) * balance_.troopPower +
                     artilleryAt(p);
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, p) <= balance_.homeRange)
            defense += cp.strength * balance_.checkpointDefense;
    return defense;
}

bool LogisticsSim::settlementInBattle(NodeIndex n) const {
    for (const auto& b : battles_)
        if (b.node == n && b.outcome == BattleOutcome::Ongoing &&
            (b.kind == BattleKind::SettlementDefense || b.kind == BattleKind::Liberation ||
             b.kind == BattleKind::Uprising))
            return true;
    return false;
}

Battle* LogisticsSim::uprisingAt(NodeIndex n) {
    for (auto& b : battles_)
        if (b.node == n && b.kind == BattleKind::Uprising && b.outcome == BattleOutcome::Ongoing) return &b;
    return nullptr;
}

bool LogisticsSim::uprisingUnderWay(const std::string& nodeId) const {
    const SettlementState* s = settlement(nodeId);
    if (!s) return false;
    for (const auto& b : battles_)
        if (b.node == s->node && b.kind == BattleKind::Uprising && b.outcome == BattleOutcome::Ongoing) return true;
    return false;
}

void LogisticsSim::emitSettlement(EventType type, const SettlementState& s, bool flag) {
    SimEvent e;
    e.type = type;
    e.time = now_;
    e.node = s.node;
    e.pos = graph_.node(s.node).pos;
    e.zone = s.attackerZone;
    e.faction = s.attacker;
    e.flag = flag;
    if (type == EventType::SettlementAttacked) {
        e.holdHours = s.attackDeadline - now_;
        e.winChance = defenseWinChance(settlementDefense(s), s.attackPower, s.garrison + s.settlers * balance_.settlerMilitia);
        rollEnemyPlan(s.attacker, 100000 + static_cast<int>(s.node), e.pos, e.note);  // war2.cpp
        if (feintAt(100000 + static_cast<int>(s.node)) == 2)  // war3.cpp
            e.note = "Scouts: only a few of them. It may be a feint.";
        if (flag) e.note = "Nobody saw them coming: they are almost here.";  // late word (flag)
        if (s.attackerZone < 0 || placeKnowledge(PlaceKind::Sector, s.attackerZone).level == KnowledgeLevel::Unknown)
            e.note = "Attack " + attackOrigin(s.attackerZone, e.pos) + "." + (e.note.empty() ? "" : " " + e.note);
    }
    emit(std::move(e));
}

void LogisticsSim::startSettlementAttack(SettlementState& s, int zone) {
    rememberPlace(placeKey(PlaceKind::Node, s.node), KnowledgeLevel::Found, "Settlement report");
    const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    s.underAttack = true;
    s.playerDefending = false;
    s.attackerZone = zone;
    s.attacker = z.faction;
    s.attackDeadline = now_ + balance_.zoneHoldHours;
    const Vec2 p = graph_.node(s.node).pos;
    for (const auto& cp : threat_.checkpoints())  // a checkpoint sees them coming
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, p) <= balance_.homeRange) {
            s.attackDeadline += balance_.checkpointWarningHours;
            break;
        }
    s.attackPower = z.strength * z.modifier * z.activity * (1.0 - z.suppression) * balance_.attackPerStrength *
                    balance_.doctrine(z.faction).attackMult * balance_.settlementAttackPower *
                    factionSiteBonus(z.faction);  // war4.cpp
    if (feintsOff_)  // the real strike after a feint (war3.cpp)
        s.attackDeadline = now_ + (s.attackDeadline - now_) * balance_.feintWarning;
    else
        s.attackPower *= planFeint(z.faction, 100000 + static_cast<int>(s.node), zone, p);
    // The word comes now only if someone of ours sees them set out (war2.cpp).
    s.warnAt = 0.0;
    if (!attackSeen(zone, p, balance_.homeRange)) {
        s.warnAt = std::max(now_, s.attackDeadline - balance_.unseenWarningHours);
        if (s.warnAt > now_) return;  // stepUnseenWarnings gives it then
        s.warnAt = 0.0;
    }
    emitSettlement(EventType::SettlementAttacked, s);
}

bool LogisticsSim::attackSettlement(const std::string& nodeId) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || s->occupied || s->underAttack || settlementInBattle(s->node)) return false;
    int zone = settlementFront(s->node);
    if (zone < 0) {  // console tests: the nearest active enemy sector, however far
        const auto& zones = threat_.zones();
        double bestDist = 0.0;
        for (std::size_t i = 0; i < zones.size(); ++i) {
            if (zones[i].playerHeld || zones[i].activity <= 0.0) continue;
            if (balance_.doctrine(zones[i].faction).infestation > 0.0) continue;  // creatures hold no settlements
            if ((sameId(zones[i].faction, "institute") || sameId(zones[i].faction, "synths")) &&
                factionDestroyed("institute"))
                continue;
            const double d = distance(zones[i].center, graph_.node(s->node).pos);
            if (zone < 0 || d < bestDist) {
                zone = static_cast<int>(i);
                bestDist = d;
            }
        }
    }
    if (zone < 0) return false;
    startSettlementAttack(*s, zone);
    return true;
}

// The attack arrives: garrison and settlers fight from behind the walls, in rounds.
void LogisticsSim::defendSettlement(SettlementState& s) {
    Battle b;
    b.kind = BattleKind::SettlementDefense;
    b.zone = s.attackerZone;
    b.node = s.node;
    b.faction = s.attacker;
    b.pos = graph_.node(s.node).pos;
    const double militia = s.settlers * balance_.settlerMilitia;
    b.minutemen = s.garrison + militia;
    b.morale = b.minutemen > 0.0
                   ? (s.garrison * (balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus) +
                      militia * balance_.moraleSettler) / b.minutemen
                   : balance_.moraleSettler;
    b.artillery = artilleryAt(b.pos);
    b.fixedDefense = std::max(0.0, settlementDefense(s) - b.minutemen * balance_.troopPower - b.artillery);
    b.supply = 1.0;  // at home
    b.enemy = enemyTroops(s.attackPower);
    b.plan = b.artillery > 0.0 ? BattlePlan::Barrage : BattlePlan::Frontal;
    s.underAttack = false;
    startBattle(b);
}

void LogisticsSim::occupy(SettlementState& s, const std::string& faction, double occupiers, bool withdrawn) {
    s.occupied = true;
    s.occupiedSince = now_;
    s.underAttack = false;
    s.playerDefending = false;
    s.attacker = faction;
    s.occupiers = std::max(1.0, occupiers);
    clearPendingPlanKey(pendingEnemyPlans_, 100000 + static_cast<int>(s.node));
    if (s.node < graph_.nodeCount() && sameId(graph_.node(s.node).id, balance_.artilleryNode)) {
        const double captured = arsenalShells_ + static_cast<double>(std::max(0, artilleryShells_));
        if (artillery_) enemyCastleShells_ += captured;
        arsenalShells_ = 0.0;
        arsenalProgress_ = 0.0;
        artilleryShells_ = 0;
    }
    // Convoys on the way there turn back; ones leaving it carry on.
    std::vector<CaravanId> turning;
    for (const auto& c : caravans_)
        if (c.destination == s.node && c.state == CaravanState::EnRoute) turning.push_back(c.id);
    for (CaravanId id : turning) cancel(id);  // cancel() removes it from caravans_
    emitSettlement(EventType::SettlementOccupied, s, withdrawn);
}

void LogisticsSim::liberate(SettlementState& s) {
    s.occupied = false;
    s.occupiers = 0.0;
    s.underAttack = false;
    s.playerDefending = false;
    if (s.node < graph_.nodeCount() && sameId(graph_.node(s.node).id, balance_.artilleryNode)) {
        arsenalShells_ = 0.0;
        arsenalProgress_ = 0.0;
        enemyCastleShells_ = 0.0;
        enemyCastleProgress_ = 0.0;
    }
    emitSettlement(EventType::SettlementLiberated, s);
    s.attacker.clear();
    s.attackerZone = -1;
}

// The settlers rise against the occupiers: a battle in rounds over a few hours, which
// the player may join in 3D (it waits while he is there). Won = liberated; anything
// else = crushed (UprisingCrushed; the game layer punishes the settlers).
void LogisticsSim::rise(SettlementState& s) {
    const double happiness = std::clamp(s.happiness, 0.0, 100.0);
    emitSettlement(EventType::SettlementUprising, s);
    Battle b;
    b.kind = BattleKind::Uprising;
    b.zone = s.attackerZone;
    b.node = s.node;
    b.faction = s.attacker;
    b.pos = graph_.node(s.node).pos;
    b.minutemen = s.settlers * balance_.settlerMilitia * (0.5 + happiness / 100.0);
    b.morale = balance_.moraleSettler;
    b.supply = 1.0;  // at home
    b.enemy = s.occupiers;
    b.plan = BattlePlan::Frontal;
    startBattle(b);
}

bool LogisticsSim::settlementUprising(const std::string& nodeId) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || !s->occupied || settlementInBattle(s->node)) return false;
    rise(*s);
    return true;
}

bool LogisticsSim::withdrawSettlement(const std::string& nodeId) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || !s->underAttack) return false;
    returnTroops(s->garrison);  // the garrison marches out intact
    s->garrison = 0.0;
    occupy(*s, s->attacker, enemyTroops(s->attackPower), true);
    return true;
}

std::optional<std::uint32_t> LogisticsSim::orderLiberation(const std::string& nodeId, double minutemen,
                                                           double synths, BattlePlan plan) {
    auto b = liberationBattle(nodeId, minutemen, synths, plan);
    if (!b) return std::nullopt;
    manpower_ -= b->minutemen;
    synths_ -= b->synths;
    return startBattle(*b);
}

std::optional<Battle> LogisticsSim::liberationBattle(const std::string& nodeId, double minutemen, double synths,
                                                     BattlePlan plan) const {
    const SettlementState* s = settlement(nodeId);
    if (!s || !s->occupied || plan >= BattlePlan::Count || settlementInBattle(s->node)) return std::nullopt;
    minutemen = std::clamp(minutemen, 0.0, manpower_);
    synths = std::clamp(synths, 0.0, synths_);
    if (minutemen + synths < 1.0) return std::nullopt;
    Battle b;
    b.kind = BattleKind::Liberation;
    b.zone = s->attackerZone;
    b.node = s->node;
    b.faction = s->attacker;
    b.pos = graph_.node(s->node).pos;
    b.minutemen = minutemen;
    b.synths = synths;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.supply = supplyAt(b.pos);
    b.artillery = artilleryAt(b.pos);
    b.enemy = s->occupiers;
    b.plan = plan;
    return b;
}

bool LogisticsSim::damageOccupiers(const std::string& nodeId, double share) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || !s->occupied) return false;
    share = std::clamp(share, 0.0, 1.0);
    if (Battle* b = uprisingAt(s->node)) {  // the player fought alongside the rebels
        b->enemy *= 1.0 - share;
        s->occupiers = b->enemy;
        if (b->enemy < 0.5) {
            b->outcome = BattleOutcome::Won;
            b->playerPresent = true;
            finishBattle(*b);  // liberated; removed at the next step
        }
        return true;
    }
    // Seen in game 2026-11-13 (Jamaica Plain): our army's liberation battle was under
    // way, so the player's win there in 3D counted for nothing; the place stayed
    // occupied and the fight started again with new occupiers. His kills now go into
    // that battle, as they do into an uprising.
    for (auto& b : battles_) {
        if (b.node != s->node || b.kind != BattleKind::Liberation || b.outcome != BattleOutcome::Ongoing) continue;
        b.enemy *= 1.0 - share;
        s->occupiers *= 1.0 - share;
        if (b.enemy < 0.5) {
            b.outcome = BattleOutcome::Won;
            b.playerPresent = true;
            finishBattle(b);  // liberated; removed at the next step
        }
        return true;
    }
    if (settlementInBattle(s->node)) return false;
    s->occupiers *= 1.0 - share;
    if (s->occupiers < 0.5) liberate(*s);
    return true;
}

bool LogisticsSim::playerDefendsSettlement(const std::string& nodeId, bool present) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || !(s->underAttack || s->occupied)) return false;
    s->playerDefending = present;
    if (present && s->underAttack) tookBait(100000 + static_cast<int>(s->node));  // war3.cpp
    return true;
}

bool LogisticsSim::resolveSettlementBattle(const std::string& nodeId, bool won) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || !s->underAttack) return false;
    s->playerDefending = false;
    if (won) {
        s->underAttack = false;
        clearPendingPlanKey(pendingEnemyPlans_, 100000 + static_cast<int>(s->node));
        emitSettlement(EventType::SettlementHeld, *s);
    } else {
        returnTroops(s->garrison * balance_.garrisonSurviveOnLoss);
        s->garrison = 0.0;
        occupy(*s, s->attacker, enemyTroops(s->attackPower), false);
    }
    return true;
}

bool LogisticsSim::damageAttackers(const std::string& nodeId, double share) {
    SettlementState* s = findSettlement(nodeId);
    if (!s || !s->underAttack) return false;
    s->attackPower *= 1.0 - std::clamp(share, 0.0, 1.0);
    return true;
}

double LogisticsSim::settlementAttackers(const std::string& nodeId) const {
    const SettlementState* s = settlement(nodeId);
    return s && s->underAttack ? enemyTroops(s->attackPower) : 0.0;
}

void LogisticsSim::stepSettlements(double dt) {
    for (auto& s : settlements_) {
        if (settlementInBattle(s.node)) continue;
        if (s.occupied) {
            // Uprisings, never while the player fights there in 3D.
            if (s.playerDefending || s.settlers < 1.0) continue;
            const double days = (now_ - s.occupiedSince) / 24.0;
            const double ramp = balance_.uprisingRampDays > 0.0 ? std::clamp(days / balance_.uprisingRampDays, 0.0, 1.0) : 1.0;
            double perDay = balance_.uprisingPerDay * std::clamp(s.happiness, 0.0, 100.0) / 50.0 * ramp;
            for (const auto& a : agitated_)  // our agents stir them up (war2.cpp)
                if (a.first == s.node && a.second > now_) perDay *= 3.0;
            if (perDay > 0.0 && rng_.chance(Rng::hazard(perDay / 24.0, dt))) rise(s);
            continue;
        }
        if (s.underAttack) {
            if (s.warnAt > 0.0 && now_ >= s.warnAt) {  // nobody saw them: the settlers see them now
                s.warnAt = 0.0;
                emitSettlement(EventType::SettlementAttacked, s, true);
            }
            if (!s.playerDefending && now_ >= s.attackDeadline && !settlementAwaitsPlayer(s)) defendSettlement(s);
            continue;
        }
        // Only settlements the player owns, and only on the frontline.
        if (std::find(ownedSettlements_.begin(), ownedSettlements_.end(), s.node) == ownedSettlements_.end())
            continue;
        if (settlementLeftToOtherWar(s.node)) continue;  // its raids come there (other_wars.cpp)
        const int zone = settlementFront(s.node);
        if (zone < 0) continue;
        const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
        const double perDay = balance_.doctrine(z.faction).attackPerDay * balance_.settlementAttackRate *
                              z.activity * (1.0 - z.suppression) * (1.0 - diversionAgainst(z.faction, zone)) *
                              (1.0 + siteAttention(graph_.node(s.node).pos));  // war4.cpp
        if (perDay > 0.0 && rng_.chance(Rng::hazard(perDay / 24.0, dt))) startSettlementAttack(s, zone);
    }
}

bool LogisticsSim::lairNeedsSweep(const std::string& lairId) const {
    const int zi = zoneOfLair(graph_.find(lairId));
    return zi >= 0 && threat_.zones()[static_cast<std::size_t>(zi)].sweepPending;
}

bool LogisticsSim::requestSweep(const std::string& lairId) {
    const int zi = zoneOfLair(graph_.find(lairId));
    if (zi < 0 || !threat_.zones()[static_cast<std::size_t>(zi)].playerHeld || leftToOtherWar(zi)) return false;
    threat_.zones()[static_cast<std::size_t>(zi)].sweepPending = true;
    return true;
}

bool LogisticsSim::zoneSwept(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size() || !zones[zone].sweepPending) return false;
    zones[zone].sweepPending = false;
    return true;
}

bool LogisticsSim::lairSwept(const std::string& lairId) {
    const int zi = zoneOfLair(graph_.find(lairId));
    if (zi < 0 || !threat_.zones()[static_cast<std::size_t>(zi)].sweepPending) return false;
    threat_.zones()[static_cast<std::size_t>(zi)].sweepPending = false;
    return true;
}

// ---------------------------------------------------------------- simulation

void LogisticsSim::advance(GameHours delta) {
    if (!(delta > 0.0)) return;  // also rejects NaN
    // Guard against absurd jumps (e.g. a broken clock) taking forever to simulate.
    delta = std::min(delta, 24.0 * 365.0);

    raidStarted_ = false;
    checkCampRoads();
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
        stepMemory(dt);
        stepCheckpoints();
        stepEnemyPosts(dt);
        stepCreatures(dt);
        stepBattles();
        stepV18(dt);  // roster, spies, fronts, provinces, daily report (war2.cpp)
        stepV19(dt);  // relief armies, feints (war3.cpp)
        stepSites(dt);  // sites develop (war4.cpp)
        stepV23(dt);    // empty places taken, encirclement (war5.cpp)
        stepV25(dt);    // mercy/fear decay, POW exchange, artillery arsenal/batteries, synth fear
        stepRestore(dt);  // places we hold put back together (restore.cpp)
    }
    campGrace_ = false;
    updateLookoutKnowledge();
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
        if (edge.blocked) {
            // A saved convoy can already be on a path newly identified as water.
            // Return it to the dry entry before searching for another route.
            c.progress = 0.0;
            auto alternate = planRoute(graph_.node(step.from).id, graph_.node(c.destination).id, c.carrier);
            if (!alternate || alternate->empty()) break;
            c.route.steps.resize(c.stepIndex);
            c.route.steps.insert(c.route.steps.end(), alternate->steps.begin(), alternate->steps.end());
            c.route.totalLength = 0.0;
            for (const auto& leg : c.route.steps) c.route.totalLength += graph_.edge(leg.edge).length;
            c.route.detourReason = std::move(alternate->detourReason);
            continue;
        }
        const double speed = balance_.speed(edge.road) * spec.speedMult;
        if (speed <= 0.0) break;

        const double remaining = std::max(0.0, edge.length - c.progress);
        const double slice = std::min(budget, remaining / speed);
        const double threat = threat_.edgeThreat(step.edge);
        const GameHours sliceStart = now_ + (dt - budget);

        // Ambush roll for this slice of exposure; a hostile Institute can strike
        // anywhere, threat or not.
        double ambushRate = rateAt(balance_.ambushPerHour, threat) * ambushRateFactor(edge);
        if (isNight(sliceStart)) {
            const ThreatSample& edgeS = threat_.edgeSample(step.edge);
            const std::string& nightFaction =
                !edgeS.faction.empty()
                    ? edgeS.faction
                    : (edgeS.zoneIndex >= 0 ? threat_.zones()[edgeS.zoneIndex].faction : std::string());
            if (!nightFaction.empty()) ambushRate *= balance_.doctrine(nightFaction).nightMult;  // ghouls hunt at night
        }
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
            // Enemies watch the roads: every convoy that passes makes this one
            // better known.
            if (routeMemory_.size() < graph_.edgeCount()) routeMemory_.resize(graph_.edgeCount(), 0.0);
            routeMemory_[step.edge] = std::min(1.0, routeMemory_[step.edge] + balance_.routeMemoryPerUse);
            const NodeIndex reached = step.to;
            ++c.stepIndex;
            if (!c.arrived() && passPost(c, reached, sliceStart + slice)) return;  // stopped at a post
        }
    }

    if (c.state == CaravanState::EnRoute && c.arrived()) deliver(c, now_ + (dt - budget));
}

// A convoy of ours comes to an enemy post on its way (2026-12-04, posts by faction lore): by the
// faction's doctrine it pays a toll (a share of each cargo stack, kept at the post; an escort
// strong enough is let through unpaid) or is stopped and robbed (an ambush at the post, its
// cargo kept there if lost). Once per post per trip; armies on the march are fights, not
// customers. True when it was stopped.
bool LogisticsSim::passPost(Caravan& c, NodeIndex n, GameHours when) {
    if (c.march || n == kInvalidNode) return false;
    const Checkpoint* post = threat_.enemyPostAt(n);
    if (!post) return false;
    if (std::find(c.postsPassed.begin(), c.postsPassed.end(), post->id) != c.postsPassed.end()) return false;
    const PostAct act = postActNow(*post);
    if (act == PostAct::None) return false;
    c.postsPassed.push_back(post->id);
    const Doctrine& d = balance_.doctrine(post->faction);
    const bool byPlayer = !c.materialsRun && !c.ammoRun && !c.build && c.label != "Supply run";
    if (act == PostAct::Rob) {
        c.stoppedAt = n;
        startAmbush(c, when, post->faction, std::max(0.1, postDefense(*post)));
        return true;
    }
    // a toll, or a search for weapons
    const bool search = act == PostAct::Search;
    const double escort = c.escortPower + balance_.carrier(c.carrier).armor * c.carrierCount;
    SimEvent e;
    e.type = EventType::TollPaid;
    e.caravan = c.id;
    e.time = when;
    e.node = n;
    e.pos = graph_.node(n).pos;
    e.faction = post->faction;
    e.round = byPlayer ? 1 : 0;
    if (search) e.note = "search";
    if (escort >= postDefense(*post) * d.backDownAt) {
        e.flag = true;  // hired guns pick no fight they would lose over a toll
        emit(std::move(e));
        return false;
    }
    Cargo taken;
    double weight = 0.0;
    for (auto& s : c.cargo.stacks()) {
        if (search && s.category != CargoCategory::Weapons) continue;
        const std::uint32_t cut = std::min(s.count, rng_.stochasticRound(s.count * d.tollShare));
        if (cut == 0) continue;
        CargoStack t = s;
        t.count = cut;
        taken.add(t);
        s.count -= cut;
        weight += static_cast<double>(cut) * s.unitWeight;
    }
    c.cargo.compact();
    if (c.materialsRun && !search)
        for (auto& m : c.materials) {
            weight += m * d.tollShare;
            m *= 1.0 - d.tollShare;
        }
    if (!taken.empty()) {  // kept at the post: ours again when the post is taken or gone
        LootEntry entry;
        entry.faction = post->faction;
        entry.lair = n;
        entry.pos = graph_.node(n).pos;
        entry.cargo = std::move(taken);
        entry.created = when;
        entry.expires = when + balance_.lootExpiryDays * 24.0;
        loot_.push_back(std::move(entry));
    }
    e.ours = weight;
    emit(std::move(e));
    return false;
}

void LogisticsSim::applyAttrition(Caravan& c, double rate, double dt) {
    if (rate <= 0.0 || dt <= 0.0) return;
    const double fraction = 1.0 - std::pow(1.0 - std::min(rate, 1.0), dt);
    if (c.march && c.escortTroops > 0.0) {  // men lost on the way are gone for good
        const double share = 1.0 - std::pow(1.0 - std::min(rate * balance_.marchAttrition, 1.0), dt);
        c.escortTroops *= 1.0 - share;
    }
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
    const Vec2 pos = caravanPos(c);

    c.attackerFaction = !faction.empty()       ? faction
                        : !sample.faction.empty() ? sample.faction
                        : sample.zoneIndex >= 0 ? threat_.zones()[sample.zoneIndex].faction
                                                : std::string();
    if (c.attackerFaction.empty()) c.attackerFaction = "raiders";
    double attack = attackOverride > 0.0 ? attackOverride
                                         : std::max(0.1, sample.value * balance_.attackPerStrength);
    if (enemyCastleCovers(pos) && enemyCastleShells_ >= 1.0 && now_ >= enemyCastleReadyAt_) {
        enemyCastleShells_ = std::max(0.0, enemyCastleShells_ - 1.0);
        enemyCastleReadyAt_ = now_ + balance_.artilleryReloadHours;
        bool ourPostNear = false;
        for (const auto& cp : threat_.checkpoints())
            if (cp.manned() && cp.node < graph_.nodeCount() &&
                distance(graph_.node(cp.node).pos, pos) <= balance_.homeRange) {
                ourPostNear = true;
                break;
            }
        attack += balance_.artilleryPower * (ourPostNear ? balance_.artilleryNoSpotter : 1.0);
    }
    // A Glowing One among them: harder, and it shakes human escorts (synths feel no fear).
    const double glowing = balance_.doctrine(c.attackerFaction).glowingChance;
    const bool glows = attackOverride <= 0.0 && glowing > 0.0 && rng_.chance(glowing);
    if (glows) {
        attack *= balance_.glowingAttack;
        const bool hasPeople = c.escortTroops > 0.0 || c.morale < 100.0 - kEps;
        if (hasPeople) {
            const double before = moraleFactor(c.morale);
            c.morale = std::max(0.0, c.morale - balance_.glowingMorale);
            c.escortPower *= moraleFactor(c.morale) / before;
        }
    }
    // Only fire covering artillery automatically on substantial escorts or armies on the march
    // when they actually need help and the covering battery is not reserved for a Barrage march.
    const double baseDefense = c.escortPower + spec.armor * c.carrierCount;
    const bool needsGuns = baseDefense < attack * 2.0;
    const double guns = ((c.escortTroops >= 3.0 || c.march) && needsGuns && !batteryReservedForBarrage(pos))
                            ? useArtilleryAt(pos, kInvalidNode, sample.zoneIndex)
                            : 0.0;
    const double defense = baseDefense + guns;

    c.state = CaravanState::UnderAttack;
    c.attackerZone = attackOverride > 0.0 ? -1 : sample.zoneIndex;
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
    e.pos = pos;
    e.node = step.to;
    const auto& edge = graph_.edge(step.edge);
    if (edge.verified && !edge.blocked)
        e.roadHeight = graph_.roadPoint(step.edge, step.from, c.progress / edge.length).z;
    e.faction = c.attackerFaction;
    e.holdHours = hold;
    e.winChance = c.winChance;
    e.flag = glows;  // a Glowing One is with them
    e.march = c.march;
    emit(std::move(e));
}

void LogisticsSim::resolveAmbush(Caravan& c, bool won, double survival, GameHours when) {
    if (!won) {
        raid(c, when);
        return;
    }
    const bool byPlayer = c.state == CaravanState::Relieved;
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
    c.stoppedAt = kInvalidNode;
    // The escort pays for the win (unless 3D resolution already reported survival); survivors march on.
    if (c.escortPower > 0.0 || c.escortTroops + c.escortSynths > 0.0) {
        const double kept = byPlayer
                                ? std::clamp(survival, 0.0, 1.0)
                                : std::clamp(1.0 - balance_.garrisonLossOnWin * (1.0 - c.winChance) * 2.0, 0.0, 1.0);
        c.escortPower *= kept;
        c.escortTroops *= kept;
        c.escortSynths *= kept;
    }

    SimEvent e;
    e.type = EventType::AmbushRepelled;
    e.caravan = c.id;
    e.march = c.march;
    e.time = when;
    e.pos = caravanPos(c);
    emit(std::move(e));

    if (c.cargo.empty() && !c.march && !c.ammoRun) {  // won the fight but nothing left to deliver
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

    const Doctrine& d = balance_.doctrine(faction);
    if (d.burnShare > 0.0) {  // fire weapons: part of it burns
        for (auto& s : c.cargo.stacks()) {
            const std::uint32_t burnt = std::min(s.count, rng_.stochasticRound(s.count * std::clamp(d.burnShare, 0.0, 1.0)));
            s.count -= burnt;
            stats_.weightLostRaids += static_cast<double>(burnt) * s.unitWeight;
        }
        c.cargo.compact();
    }
    LootEntry entry;
    entry.faction = faction;
    // Creatures carry nothing off: the cargo stays where the convoy fell.
    entry.lair = d.infestation > 0.0 ? kInvalidNode : graph_.nearestNode(pos, NodeKind::Lair, faction);
    if (c.stoppedAt != kInvalidNode && d.infestation <= 0.0 && threat_.enemyPostAt(c.stoppedAt) != nullptr) {
        entry.lair = c.stoppedAt;  // robbed at a post: kept there (ours again when it is taken)
    } else if (entry.lair != kInvalidNode) {
        const int lzi = zoneOfLair(entry.lair);
        if (lzi >= 0 && static_cast<std::size_t>(lzi) < threat_.zones().size()) {
            const auto& lz = threat_.zones()[static_cast<std::size_t>(lzi)];
            if (lz.playerHeld || lz.vacant || lz.skipped) entry.lair = kInvalidNode;
        }
    }
    entry.pos = entry.lair != kInvalidNode ? graph_.node(entry.lair).pos : pos;
    entry.cargo = c.cargo;
    entry.created = when;
    entry.expires = when + balance_.lootExpiryDays * 24.0;

    ++stats_.raided;
    stats_.weightLostRaids += c.cargo.totalWeight();

    SimEvent e;
    e.type = EventType::Raided;
    e.caravan = c.id;
    e.march = c.march;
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
    const double escaped = c.escortTroops * balance_.garrisonSurviveOnLoss * (e.flag ? 0.5 : 1.0);  // a few escape
    if (c.march) retreatOurs(pos, escaped, 0.0);  // a beaten army walks home (war7.cpp)
    else returnTroops(escaped);
    finished_.push_back(c.id);
}

void LogisticsSim::deliver(Caravan& c, GameHours when) {
    if (c.march) {  // the army is there: the battle starts with whoever made it
        manpower_ += c.escortTroops;  // sendOrder takes them again
        synths_ += c.escortSynths;
        const auto kind = static_cast<OrderKind>(std::min<std::uint8_t>(c.marchKind, 4));
        const auto plan = static_cast<BattlePlan>(std::min<std::uint8_t>(c.marchPlan, kBattlePlanCount - 1));
        // No man's land: the men walk in and stay as its garrison.
        const int vacantZone = kind == OrderKind::Assault ? findZone(c.marchTarget) : -1;
        const bool occupied = vacantZone >= 0 && threat_.zones()[static_cast<std::size_t>(vacantZone)].vacant &&
                              occupyVacant(vacantZone, c.escortTroops);
        // Its supply line cut on the way (war7.cpp): it fights short of supply.
        const bool cut = marchCut(c.id);
        // The named soldiers who marched with it lead its battle (war6.cpp).
        pendingOfficers_.clear();
        for (auto& s : roster_)
            if (s.status == 0 && s.duty == Duty::March && s.dutyRef == std::to_string(c.id)) {
                s.duty = Duty::None;
                s.dutyRef.clear();
                pendingOfficers_.push_back(s.id);
            }
        const auto id = occupied ? std::optional<std::uint32_t>{} : sendOrder(kind, c.marchTarget, c.escortTroops, c.escortSynths, plan, OrderIssuer::Simulation);
        pendingOfficers_.clear();
        if (id && cut) {
            for (auto& bt : battles_)
                if (bt.id == *id) {
                    bt.supply *= std::clamp(balance_.cutSupply, 0.0, 1.0);
                    bt.note = "Our supply line was cut on the way.";
                }
        }
        SimEvent e;
        e.flag = occupied;
        e.type = EventType::MarchArrived;
        e.caravan = c.id;
        e.time = when;
        e.pos = graph_.node(c.destination).pos;
        e.node = c.destination;
        e.battle = id ? *id : 0;  // 0: nothing to fight any more (the men go home)
        e.march = true;
        emit(std::move(e));
        finished_.push_back(c.id);
        return;
    }
    if (c.materialsRun) {
        deliverMaterials(c, when);  // restore.cpp
        return;
    }
    if (c.ammoRun) {
        if (isOccupied(c.destination)) {
            const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
            if (castleNode != kInvalidNode && !isOccupied(castleNode))
                arsenalShells_ = std::min(balance_.arsenalCap, arsenalShells_ + c.ammoShells);
            SimEvent e;
            e.type = EventType::Cancelled;
            e.caravan = c.id;
            e.time = when;
            e.pos = graph_.node(c.destination).pos;
            e.node = c.origin;
            emit(std::move(e));
        } else {
            const std::string& destId = graph_.node(c.destination).id;
            for (auto& bat : batteries_) {
                if (sameId(bat.node, destId)) {
                    bat.shells = std::min(balance_.batteryCap, bat.shells + c.ammoShells);
                    break;
                }
            }
            ++stats_.delivered;
            SimEvent e;
            e.type = EventType::Delivered;
            e.caravan = c.id;
            e.time = when;
            e.pos = graph_.node(c.destination).pos;
            e.node = c.destination;
            emit(std::move(e));
            if (lastDelivery_.size() < graph_.nodeCount()) lastDelivery_.resize(graph_.nodeCount(), -1.0);
            lastDelivery_[c.destination] = when;
        }
        returnTroops(c.escortTroops);
        returnSynths(c.escortSynths);
        finished_.push_back(c.id);
        return;
    }
    bool taken = false;  // a construction convoy finding a post already there turns back
    if (c.build)
        for (const auto& cp : threat_.checkpoints()) taken |= cp.node == c.destination;
    if (c.build && !taken) {  // the soldiers stay and build; the materials are used up
        ++stats_.delivered;
        const auto& tiers = balance_.checkpointTiers;
        Checkpoint cp;
        cp.id = nextCheckpointId_++;
        cp.node = c.destination;
        cp.strength = c.buildTier < tiers.size() ? tiers[c.buildTier].strength : 1.0;
        // the tier's crew stays; men sent along only for a dangerous road go back (dispatchBuild)
        const double crew = c.buildTier < tiers.size() ? std::min(c.escortTroops, std::max(0.0, static_cast<double>(tiers[c.buildTier].troops)))
                                                       : c.escortTroops;
        returnTroops(c.escortTroops - crew);
        c.escortTroops = crew;
        cp.troops = c.escortTroops;
        cp.automatic = c.buildAutomatic;
        cp.mothballed = c.escortTroops < 0.5;
        cp.building = true;
        cp.readyAt = when + balance_.checkpointBuildHours;
        threat_.checkpoints().push_back(cp);
        SimEvent e;
        e.type = EventType::CheckpointBuilding;
        e.caravan = c.id;
        e.time = when;
        e.pos = graph_.node(c.destination).pos;
        e.node = c.destination;
        e.holdHours = balance_.checkpointBuildHours;
        e.ours = c.escortTroops;
        emit(std::move(e));
        returnSynths(c.escortSynths);
        finished_.push_back(c.id);
        return;
    }
    if (isOccupied(c.destination) || taken) {  // taken while it was on the way: it turns back
        SimEvent e;
        e.type = EventType::Cancelled;
        e.caravan = c.id;
        e.time = when;
        e.pos = graph_.node(c.destination).pos;
        e.node = c.origin;
        e.cargo = c.cargo;
        emit(std::move(e));
        returnTroops(c.escortTroops);
        returnSynths(c.escortSynths);
        finished_.push_back(c.id);
        return;
    }
    ++stats_.delivered;
    stats_.weightDelivered += c.cargo.totalWeight();
    if (graph_.node(c.destination).id == balance_.artilleryNode) {  // the arsenal is fed
        addToArsenal(c.cargo.countOf(CargoCategory::Weapons),
                     c.cargo.countOf(CargoCategory::Ammo) / balance_.ammoPerSupply +
                         c.cargo.countOf(CargoCategory::Aid) * balance_.aidSupply);
    }
    materialsFromCargo(c, when);  // wood, steel ... for a place being restored near there
    learnFromJourney(c);
    SimEvent e;
    e.type = EventType::Delivered;
    e.caravan = c.id;
    e.time = when;
    e.pos = graph_.node(c.destination).pos;
    e.node = c.destination;
    e.cargo = c.cargo;
    emit(std::move(e));
    if (lastDelivery_.size() < graph_.nodeCount()) lastDelivery_.resize(graph_.nodeCount(), -1.0);
    lastDelivery_[c.destination] = when;  // a depot for a few days (supplyAt)
    returnTroops(c.escortTroops);
    returnSynths(c.escortSynths);
    finished_.push_back(c.id);
}

// ---------------------------------------------------------------- battles (round 5)

const Battle* LogisticsSim::battle(std::uint32_t id) const {
    for (const auto& b : battles_)
        if (b.id == id) return &b;
    return nullptr;
}

std::optional<LogisticsSim::BattleScene> LogisticsSim::battleScene(std::uint32_t id) const {
    const Battle* b = battle(id);
    if (!b || b->outcome != BattleOutcome::Ongoing) return std::nullopt;
    BattleScene s;
    s.ourHeading = ourSideOf(b->pos);
    s.round = b->round;
    s.oursLost = std::max(0.0, b->startMinutemen + b->startSynths - b->ours());
    s.theirsLost = std::max(0.0, b->startEnemy - b->enemy);
    // How far it has gone: by rounds fought (six rounds is a long fight) or by the share of
    // theirs already down, whichever is further.
    const double byRounds = static_cast<double>(b->round) / 6.0;
    const double byLosses = b->startEnemy > 0.0 ? s.theirsLost / b->startEnemy : 0.0;
    s.progress = std::clamp(std::max(byRounds, byLosses), 0.0, 1.0);
    return s;
}

bool LogisticsSim::zoneInBattle(int zone) const {
    for (const auto& b : battles_)
        if (b.zone == zone && b.outcome == BattleOutcome::Ongoing &&
            (b.kind == BattleKind::ZoneDefense || b.kind == BattleKind::Assault))
            return true;
    return false;
}

double LogisticsSim::enemyTroops(double attackPower) const {
    const double per = balance_.troopPower * balance_.enemyTroopPower;
    return per > 0.0 ? std::max(0.0, attackPower) / per * enemyScale() * balance_.difficulty : 0.0;
}

double LogisticsSim::artilleryAt(Vec2 p) const {
    if (gunStatus(p) != GunStatus::Ready) return 0.0;  // no Old Guns, out of range, no shells, reloading
    const bool ronnie = commander_ == FieldCommander::Ronnie && !commanderWounded();
    return balance_.artilleryPower * (ronnie ? balance_.ronnieArtillery : 1.0) *
           (spotted(p) ? 1.0 : balance_.artilleryNoSpotter);
}

void LogisticsSim::setOwnedSettlements(const std::vector<std::string>& nodeIds) {
    ownedSettlements_.clear();
    for (const auto& id : nodeIds) {
        const NodeIndex n = graph_.find(id);
        if (n != kInvalidNode) ownedSettlements_.push_back(n);
    }
    batteries_.erase(std::remove_if(batteries_.begin(), batteries_.end(), [&](const ArtilleryBattery& b) {
                         const NodeIndex n = graph_.find(b.node);
                         return n == kInvalidNode ||
                                std::find(ownedSettlements_.begin(), ownedSettlements_.end(), n) ==
                                    ownedSettlements_.end();
                     }),
                     batteries_.end());
    updateZoneActivity();  // sectors on our settlements' ground
    checkCampRoads();
    // A settlement tells what it knows once, when it joins (the list is set again on every load).
    for (const auto node : ownedSettlements_) {
        if (isOccupied(node) || !toldSettlements_.insert(idKey(graph_.node(node).id)).second) continue;
        if (!settlementsToldBefore_) settlementKnowledge(node);
    }
    if (!ownedSettlements_.empty()) settlementsToldBefore_ = false;
}

double LogisticsSim::supplyAt(Vec2 p) const {
    for (NodeIndex n : ownedSettlements_)
        if (n < graph_.nodeCount() && !isOccupied(n) && distance(graph_.node(n).pos, p) <= balance_.homeRange)
            return 1.0;

    // An encircled player-held sector cannot draw supply from outside the ring.
    const auto& zones = threat_.zones();
    int encircledZone = -1;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (z.playerHeld && !z.skipped && distance(z.center, p) <= z.radius && cutOff(static_cast<int>(i))) {
            encircledZone = static_cast<int>(i);
            break;
        }
    }

    const std::size_t nodes = graph_.nodeCount();
    std::vector<char> blocked(nodes, 0);
    auto heldAt = [&](NodeIndex n) {
        if (n >= nodes) return false;
        for (NodeIndex s : ownedSettlements_)
            if (s == n && !isOccupied(s)) return true;
        for (const auto& cp : threat_.checkpoints())
            if (cp.manned() && cp.node == n) return true;
        if (footholdNear(graph_.node(n).pos, balance_.footholdReach)) return true;
        return false;
    };
    for (NodeIndex n = 0; n < nodes; ++n) {
        if (isOccupied(n) || threat_.enemyPostAt(n) != nullptr) {
            blocked[n] = 1;
            continue;
        }
        if (heldAt(n)) continue;
        const Vec2 np = graph_.node(n).pos;
        for (const auto& z : zones) {
            if (!z.playerHeld && !z.vacant && !z.skipped && z.activity > 0.0 &&
                distance(z.center, np) <= z.radius) {
                blocked[n] = 1;
                break;
            }
        }
    }

    auto roadConnected = [&](NodeIndex a, NodeIndex b) {
        if (a >= nodes || b >= nodes || blocked[a] || blocked[b]) return false;
        if (a == b) return true;
        std::vector<char> seen(nodes, 0);
        std::vector<NodeIndex> todo{a};
        seen[a] = 1;
        while (!todo.empty()) {
            const NodeIndex cur = todo.back();
            todo.pop_back();
            for (const EdgeIndex e : graph_.edgesAt(cur)) {
                const NodeIndex nxt = graph_.edge(e).other(cur);
                if (nxt >= nodes || seen[nxt] || blocked[nxt]) continue;
                if (nxt == b) return true;
                seen[nxt] = 1;
                todo.push_back(nxt);
            }
        }
        return false;
    };

    auto reachesAnyOwned = [&](NodeIndex start) {
        if (ownedSettlements_.empty()) return true;
        if (start >= nodes || blocked[start]) return false;
        for (NodeIndex s : ownedSettlements_)
            if (s == start && !isOccupied(s)) return true;
        std::vector<char> seen(nodes, 0);
        std::vector<NodeIndex> todo{start};
        seen[start] = 1;
        while (!todo.empty()) {
            const NodeIndex cur = todo.back();
            todo.pop_back();
            for (const EdgeIndex e : graph_.edgesAt(cur)) {
                const NodeIndex nxt = graph_.edge(e).other(cur);
                if (nxt >= nodes || seen[nxt] || blocked[nxt]) continue;
                for (NodeIndex s : ownedSettlements_)
                    if (s == nxt && !isOccupied(s)) return true;
                seen[nxt] = 1;
                todo.push_back(nxt);
            }
        }
        return false;
    };

    const NodeIndex pNode = graph_.nearestNode(p);
    auto sourceSupplies = [&](Vec2 srcPos, NodeIndex srcNode, double reach) {
        if (distance(srcPos, p) > reach) return false;
        if (encircledZone >= 0) {
            const auto& ez = zones[static_cast<std::size_t>(encircledZone)];
            if (distance(srcPos, ez.center) > ez.radius) return false;
        }
        if (nodes == 0) return true;
        if (srcNode == kInvalidNode) srcNode = graph_.nearestNode(srcPos);
        if (!roadConnected(pNode, srcNode)) return false;
        return reachesAnyOwned(srcNode);
    };

    for (const auto& cp : threat_.checkpoints())  // relays
        if (cp.manned() && cp.node < nodes &&
            sourceSupplies(graph_.node(cp.node).pos, cp.node, balance_.homeRange))
            return 1.0;

    for (const auto& f : footholds_)  // active YAWA2 camps
        if (f.ours() && !f.cut && sourceSupplies(f.pos, kInvalidNode, balance_.homeRange)) return 1.0;

    for (NodeIndex n = 0; n < lastDelivery_.size() && n < nodes; ++n)  // depots
        if (lastDelivery_[n] >= 0.0 && now_ - lastDelivery_[n] <= balance_.depotDays * 24.0 && !isOccupied(n) &&
            sourceSupplies(graph_.node(n).pos, n, 2.0 * balance_.homeRange))
            return 1.0;

    for (const auto& s : sites_)  // our depots (war4.cpp)
        if (!s.skipped && s.owner == "us" && s.role == SiteRole::Depot && s.stage >= 1.0 &&
            sourceSupplies(s.pos, kInvalidNode, 2.0 * balance_.homeRange))
            return 1.0;

    return balance_.outOfSupply;
}

double LogisticsSim::planFamiliarity(const std::string& faction, BattlePlan plan) const {
    for (const auto& m : planMemory_)
        if (sameId(m.faction, faction)) return m.familiarity[static_cast<std::size_t>(plan)];
    return 0.0;
}

double LogisticsSim::routeMemory(EdgeIndex e) const {
    return e < routeMemory_.size() ? routeMemory_[e] : 0.0;
}

double LogisticsSim::weatherVisibilityFactor() const {
    switch (weather_) {
        case WeatherKind::Clear: return 1.0;
        case WeatherKind::Overcast: return 0.90;
        case WeatherKind::Rain: return 0.72;
        case WeatherKind::Fog: return 0.50;
        case WeatherKind::Radstorm: return 0.40;
    }
    return 1.0;
}

double LogisticsSim::effectiveAerialReconChance() const {
    return std::clamp(balance_.aerialReconChance * weatherVisibilityFactor(), 0.0, 1.0);
}

double LogisticsSim::weatherStealthPlanBonus(BattlePlan plan) const {
    if (plan != BattlePlan::NightRaid && plan != BattlePlan::Ambush) return 0.0;
    switch (weather_) {
        case WeatherKind::Clear: return 0.0;
        case WeatherKind::Overcast: return 0.03;
        case WeatherKind::Rain: return 0.08;
        case WeatherKind::Fog: return 0.14;
        case WeatherKind::Radstorm: return 0.18;
    }
    return 0.0;
}

double LogisticsSim::weatherSpyBonus(SpyMission mission) const {
    switch (mission) {
        case SpyMission::Recon:
        case SpyMission::Sabotage:
        case SpyMission::Agitate:
        case SpyMission::FindLeader:
            break;
        default:
            return 0.0;
    }
    switch (weather_) {
        case WeatherKind::Clear: return 0.0;
        case WeatherKind::Overcast: return 0.02;
        case WeatherKind::Rain: return 0.05;
        case WeatherKind::Fog: return 0.09;
        case WeatherKind::Radstorm: return 0.12;
    }
    return 0.0;
}

double LogisticsSim::effectiveCommandDelayHours() const {
    return radioFreedom_ ? balance_.commandDelayHours * 0.5 : balance_.commandDelayHours;
}

// A plan starts: how well it works against what the enemy knows, then the enemy
// learns it a little more. Switching ON Barrage before Round 1 fires one shell.
void LogisticsSim::usePlan(Battle& b, BattlePlan plan) {
    if (b.plan == BattlePlan::Barrage && plan != BattlePlan::Barrage)
        b.artillery = 0.0;  // cancelled barrage cannot be re-triggered later
    if (plan == BattlePlan::Barrage) {
        if (b.plan != BattlePlan::Barrage) {
            if (b.round == 0 && b.artillery > 0.0) {
                const double fired = useArtilleryAt(b.pos, b.node, b.zone);
                b.artillery = fired;
                if (fired <= 0.0) {
                    plan = BattlePlan::Frontal;
                    if (b.note.empty()) b.note = "No guns ready for a barrage; we go in on foot.";
                }
            } else {
                plan = BattlePlan::Frontal;
                if (b.note.empty()) b.note = "No guns ready for a barrage; we go in on foot.";
            }
        } else if (b.artillery <= 0.0) {
            plan = BattlePlan::Frontal;
        }
    }
    b.plan = plan;
    b.planFactor = planEffect(plan, planFamiliarity(b.faction, plan), b.backfire);
    b.planFactor *= (1.0 + weatherStealthPlanBonus(plan));
    PlanMemory* mem = nullptr;
    for (auto& m : planMemory_)
        if (sameId(m.faction, b.faction)) mem = &m;
    if (!mem) {
        planMemory_.push_back({b.faction, {}});
        mem = &planMemory_.back();
    }
    double& f = mem->familiarity[static_cast<std::size_t>(plan)];
    const double fast = plan == BattlePlan::Flank ? balance_.flankLearning : 1.0;  // everyone guards a flank after a few
    f = std::min(1.0, f + balance_.planMemoryPerUse * balance_.doctrine(b.faction).learning * fast);
}

// Fog of war: how far off our estimate of the enemy can be, reduced by checkpoints,
// Railroad intel, footholds, watchtowers, and spy recon.
double LogisticsSim::fogOfWarAt(Vec2 p) const {
    double err = balance_.fogOfWar;
    if (standingOf("railroad") == FactionStanding::Friendly) err = std::min(err, balance_.fogOfWar * 0.25);
    if (footholdNear(p, balance_.footholdReach)) err = std::min(err, balance_.fogOfWar * 0.25);
    const double checkRange = std::max(balance_.homeRange, balance_.intelRange);
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, p) <= checkRange)
            err = std::min(err, balance_.fogOfWar * 0.25);
    if (watchCovers(p)) return 0.0;
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.skipped && distance(z.center, p) <= z.radius && intelOn(static_cast<int>(i))) return 0.0;
    }
    return err;
}

// Heading (degrees, 0 north) from p to our nearest settlement: where our men come
// from. -1 if we own none.
double LogisticsSim::ourSideOf(Vec2 p) const {
    double best = -1.0, bestDist = 0.0;
    for (const NodeIndex n : ownedSettlements_) {
        if (n >= graph_.nodeCount()) continue;
        const Vec2 q = graph_.node(n).pos;
        const double d = distance(p, q);
        if (best < 0.0 || d < bestDist) {
            bestDist = d;
            best = std::atan2(q.x - p.x, q.y - p.y) * 180.0 / 3.14159265358979323846;
            if (best < 0.0) best += 360.0;
        }
    }
    return best;
}

void LogisticsSim::emitBattle(EventType type, const Battle& b) {
    SimEvent e;
    e.note = b.note;
    e.type = type;
    e.time = now_;
    e.pos = b.pos;
    e.zone = b.zone;
    e.node = b.node;
    e.faction = b.faction;
    e.battle = b.id;
    e.battleKind = b.kind;
    e.outcome = b.outcome;
    e.round = b.round;
    e.ours = b.ours();
    e.morale = b.hasPeople() ? b.morale : 100.0;
    const double err = fogOfWarAt(b.pos);
    e.enemyEstimate = std::max(0.0, b.enemy * (1.0 + err * (2.0 * rng_.uniform() - 1.0)));
    emit(std::move(e));
}

double LogisticsSim::zoneInsideShare(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    double in = 0.0, out = 0.0;
    for (std::size_t s = 0; s < sites_.size() && s < siteZone_.size(); ++s) {
        if (siteZone_[s] != zone || sites_[s].skipped || sites_[s].off()) continue;
        in += sites_[s].folkIn;
        out += sites_[s].folkOut;
    }
    return in + out > 0.0 ? in / (in + out) : 0.0;
}

bool LogisticsSim::fightBattleRound(Battle& b) const {
    if (b.enemyInside < 0.5) {
        b.enemyInside = 0.0;
        fightRound(b, balance_);
        return false;
    }
    const double inside = std::min(b.enemyInside, b.enemy);
    const double outside = b.enemy - inside;
    if (outside >= 0.5) {  // the yard
        b.enemy = outside;
        fightRound(b, balance_);
        const double left = b.enemy;
        if (b.outcome != BattleOutcome::Won) {
            b.enemy = left + inside;
            return false;
        }
        // The yard is ours; whoever ran went inside, and they hold it now.
        b.outcome = BattleOutcome::Ongoing;
        b.enemyRouted = false;
        b.enemyInside = inside + left;
        b.enemy = b.enemyInside;
        b.startEnemy = b.enemy;
        b.round = 0;
        b.enemyMorale = std::max(b.enemyMorale, balance_.enemyMorale * 0.75);
        return true;
    }
    // Inside: no guns, and they know every room.
    const double guns = b.artillery, factor = b.planFactor;
    b.artillery = 0.0;
    b.planFactor = factor / (1.0 + std::max(0.0, balance_.insideDefenseEdge));
    b.enemy = inside;
    fightRound(b, balance_);
    b.artillery = guns;
    b.planFactor = factor;
    b.enemyInside = b.outcome == BattleOutcome::Won ? 0.0 : b.enemy;
    return false;
}

static void takeLosses(Battle& b, double oursLost, double enemyLost);

LogisticsSim::InsideEntry LogisticsSim::enterInside(std::uint32_t id, int gameHeads, int extrasAlive) {
    InsideEntry out;
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing || b.enemyInside < 0.5) continue;
        b.playerInsideUntil = now_ + balance_.insideHoldHours;
        const double e = std::min(b.enemyInside, b.enemy);
        if (b.insideHeads < 0.0 || b.insideWeight <= 0.0) {
            if (gameHeads <= 0) {
                // No generic game-placed defenders inside (e.g. only unique/essential NPCs or
                // already cleared): spawn extras directly so the interior holdout is fought
                // and finishes cleanly when those extras fall.
                out.extras = std::clamp(static_cast<int>(std::lround(e)), 1, std::max(1, balance_.insideExtrasMax));
                const double heads = static_cast<double>(out.extras);
                b.insideHeads = heads;
                b.insideStartHeads = heads;
                b.insideWeight = e / heads;
            } else {
                // First time in: the game's own people inside stand for those inside when the
                // battle began. Fewer now (the war's rounds fought inside): that share is
                // found dead; more (those who ran in from the yard): extras, up to a cap. No
                // fight inside yet: all of them there (seen 2026-11-21 at Faneuil Hall: 3 super
                // mutants found dead though nobody had fought inside, as a war unit is not a head).
                const double people = static_cast<double>(gameHeads);
                const double weight = std::max(b.insideOriginal >= 0.5 ? b.insideOriginal : e, 1e-6) / people;
                double heads = e / weight;
                if (heads < people - 1e-9) {
                    out.sweep = 1.0 - heads / people;
                } else {
                    out.extras = std::min(std::max(0, balance_.insideExtrasMax), static_cast<int>(std::lround(heads - people)));
                    heads = people + out.extras;
                }
                heads = std::max(1.0, heads);
                b.insideHeads = heads;
                b.insideStartHeads = heads;
                b.insideWeight = e / heads;
            }
        } else {
            // Back in: our men's rounds while the player was out killed some (everywhere
            // inside alike); the extras deleted at the way out come back, as many as live.
            const double now = e / b.insideWeight;
            const double before = std::max(b.insideHeads, 1e-9);
            out.sweep = std::clamp(1.0 - now / before, 0.0, 1.0);
            out.extras = std::max(0, static_cast<int>(std::lround(extrasAlive * (1.0 - out.sweep))));
            b.insideHeads = std::max(0.0, now);
        }
        out.heads = static_cast<int>(std::lround(b.insideHeads));
        out.ok = true;
        return out;
    }
    return out;
}

int LogisticsSim::insideReport(std::uint32_t id, int kills, double oursLost, bool cellEmpty) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        b.playerInsideUntil = now_ + balance_.insideHoldHours;
        if (oursLost > 0.0) takeLosses(b, oursLost, 0.0);
        if (kills > 0 && b.insideHeads > 0.0) {
            const int n = std::min(kills, static_cast<int>(std::ceil(b.insideHeads)));
            const double lost = std::min(b.enemyInside, n * b.insideWeight);
            b.insideHeads = std::max(0.0, b.insideHeads - n);
            b.enemyInside = std::max(0.0, b.enemyInside - lost);
            b.enemy = std::max(0.0, b.enemy - lost);
            if (b.startEnemy > 0.0) b.enemyMorale = std::max(0.0, b.enemyMorale - 50.0 * lost / b.startEnemy);
        }
        if (b.insideHeads >= 0.0 && b.insideHeads < 0.5) {  // every one of them inside is dead
            b.enemy = std::max(0.0, b.enemy - b.enemyInside);
            b.enemyInside = 0.0;
        }
        if (b.ours() < 0.5) {
            b.outcome = BattleOutcome::Lost;
            finishBattle(b);
            return 1;
        }
        if (b.enemyOutside() >= 0.5) return 1;  // the yard is not won yet: the battle goes on there
        const bool allDead = b.enemyInside < 0.5;
        // the last few give up, unless their kind never does (super mutants, synths,
        // ferals, zealots, machines, creatures: all of them must die)
        const bool canGiveUp = takesCaptivesFrom(b.faction, b.plan);
        const bool giveUp = canGiveUp && cellEmpty && b.insideStartHeads > 0.0 &&
                            b.insideHeads <= std::max(1.0, b.insideStartHeads * balance_.insideGiveUpShare);
        if (!allDead && !giveUp) return 1;
        b.enemyRouted = false;  // the last few gave up: taken, not gone elsewhere
        b.enemy = 0.0;
        b.enemyInside = 0.0;
        b.outcome = BattleOutcome::Won;
        b.note = allDead ? "The place is cleared." : "The last of them inside give up.";
        finishBattle(b);
        return 2;
    }
    return 0;
}

bool LogisticsSim::leaveInside(std::uint32_t id) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        b.playerInsideUntil = -1.0;
        b.nextRound = std::max(b.nextRound, now_ + 1.0);
        return true;
    }
    return false;
}

std::uint32_t LogisticsSim::startBattle(Battle b) {
    if (b.zone >= 0 && (b.kind == BattleKind::Assault || b.kind == BattleKind::Raid ||
                        b.kind == BattleKind::Diversion || b.kind == BattleKind::ZoneDefense))
        learnSector(b.zone, KnowledgeLevel::Found, "Battle report");
    b.id = nextBattleId_++;
    // An assault on a place whose people stay partly inside: those inside wait there
    // (the 3D fight puts only the rest in the yard).
    if (b.kind == BattleKind::Assault && b.zone >= 0) mapProvinceSites();
    b.enemyInside = b.kind == BattleKind::Assault && b.zone >= 0 ? b.enemy * zoneInsideShare(b.zone) : 0.0;
    b.insideOriginal = b.enemyInside;
    b.enemyMorale = balance_.enemyMorale;
    b.enemyNoRout = balance_.doctrine(b.faction).noRout;
    b.startMinutemen = b.minutemen;
    b.startSynths = b.synths;
    b.startEnemy = b.enemy;
    if (b.hasPeople()) {
        if (b.playerPresent) b.morale += balance_.generalMorale;
        else if (commander_ == FieldCommander::Preston && !commanderWounded()) b.morale += balance_.prestonMorale;
        b.morale = std::clamp(b.morale + b.moraleBonus, 0.0, 100.0);
    } else {
        b.morale = 100.0;
    }
    b.nextRound = now_ + 1.0;
    if (b.ours() < 0.5 && b.fixedDefense <= 0.0) b.artillery = 0.0;
    const BattlePlan initialPlan = b.plan;
    b.plan = BattlePlan::Frontal;  // sentinel so usePlan triggers Barrage shell consumption once
    usePlan(b, initialPlan);
    if (b.startSynths >= 1.0) {
        const double synthShare = b.startSynths / std::max(1.0, b.startMinutemen + b.startSynths);
        const double counter = synthCounter(b.faction);
        if (counter > 0.0) b.planFactor *= std::max(0.1, 1.0 - counter * synthShare);
        bool nearSettlement = b.kind == BattleKind::SettlementDefense || b.kind == BattleKind::Liberation;
        if (!nearSettlement) {
            for (NodeIndex n : ownedSettlements_) {
                if (n < graph_.nodeCount() && !isOccupied(n) &&
                    distance(graph_.node(n).pos, b.pos) <= 2.0 * balance_.homeRange) {
                    nearSettlement = true;
                    break;
                }
            }
        }
        if (nearSettlement) synthFear_ = std::clamp(synthFear_ + balance_.synthFearPerBattle, 0.0, 1.0);
    }
    battleStartedV18(b);  // named soldiers, the enemy's plan, leaks (war2.cpp)
    battleStartedV19(b);  // a feint's attackers break quickly (war3.cpp)
    battleStartedV20(b);  // a base nearby (war4.cpp)
    battles_.push_back(b);
    Battle& stored = battles_.back();
    if (waitingForDark(stored)) stored.note = "Our men lie low until dark.";
    emitBattle(EventType::BattleStarted, stored);
    if (stored.ours() < 0.5 && stored.fixedDefense <= 0.0) {  // nobody there: over at once
        fightRound(stored, balance_);
        finishBattle(stored);
    }
    return stored.id;
}

// ---------------------------------------------------------------- marches, 3D battles

NodeIndex LogisticsSim::orderTargetNode(OrderKind kind, const std::string& target) const {
    if (kind == OrderKind::Post)
        if (const auto* camp = campById(target); camp && camp->lost()) return graph_.nearestNode(camp->pos);
    if (kind == OrderKind::Liberation || kind == OrderKind::Post) return graph_.find(target);
    const int zone = findZone(target);
    if (zone < 0) return kInvalidNode;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
        if (zoneOfLair(n) == zone) return n;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
        if (sameId(graph_.node(n).zone, target)) return n;
    return kInvalidNode;
}

std::optional<CaravanId> LogisticsSim::startMarch(OrderKind kind, const std::string& target, double minutemen,
                                                  double synths, BattlePlan plan, std::uint32_t* battle,
                                                  OrderIssuer issuer) {
    if (battle) *battle = 0;
    if (issuer == OrderIssuer::Player && !knowsOrderTarget(kind, target)) return std::nullopt;
    // Director + intact Institute: synths-only orders teleport straight to battle (24h cooldown, <= 10 synths).
    const bool synthOnly = minutemen < 0.5 && synths >= 1.0 && synths_ >= 1.0;
    const bool canTeleport = synthOnly && synthProduction_ &&
                             standingOf("institute") != FactionStanding::Destroyed &&
                             standingOf("institute") != FactionStanding::Hostile &&
                             now_ >= nextSynthTeleportAt_;
    if (canTeleport) {
        if (issuer == OrderIssuer::Player && orderTargetNode(kind, target) == kInvalidNode) return std::nullopt;
        const auto id = sendOrder(kind, target, 0.0, std::min(synths, balance_.synthTeleportCap), plan, issuer);
        if (!id) return std::nullopt;
        if (battle) *battle = *id;
        return CaravanId{0};
    }

    double marchMinutemen = 0.0, marchSynths = 0.0;
    const int vacantZone = kind == OrderKind::Assault ? findZone(target) : -1;
    const bool isVacantAssault = vacantZone >= 0 && threat_.zones()[static_cast<std::size_t>(vacantZone)].vacant;
    if (isVacantAssault) {
        const auto& vz = threat_.zones()[static_cast<std::size_t>(vacantZone)];
        if (vz.playerHeld || vz.skipped || plan >= BattlePlan::Count) return std::nullopt;
        marchMinutemen = std::clamp(minutemen, 0.0, manpower_);
        marchSynths = std::clamp(synths, 0.0, synths_);
        if (marchMinutemen + marchSynths < 1.0) return std::nullopt;
    } else {
        const auto b = orderBattle(kind, target, minutemen, synths, plan);  // refused now = refused
        if (!b) return std::nullopt;
        marchMinutemen = b->minutemen;
        marchSynths = b->synths;
    }
    const NodeIndex dest = orderTargetNode(kind, target);
    if (dest == kInvalidNode) return std::nullopt;
    // From the nearest owned settlement with a road there.
    NodeIndex origin = kInvalidNode;
    std::optional<Route> route;
    double best = 0.0;
    for (NodeIndex s : ownedSettlements_) {
        if (isOccupied(s) || s == dest) continue;
        auto r = planRoute(graph_.node(s).id, graph_.node(dest).id, CarrierKind::Brahmin);
        if (!r || r->empty()) continue;
        if (origin == kInvalidNode || r->totalLength < best) {
            origin = s;
            best = r->totalLength;
            route = std::move(r);
        }
    }
    if (origin == kInvalidNode) {
        // Keep the immediate order only when there are no settlements to dispatch from.
        // An unreachable approach must never turn a road march into an instant assault.
        if (!ownedSettlements_.empty() && std::find(ownedSettlements_.begin(), ownedSettlements_.end(), dest) == ownedSettlements_.end()) return std::nullopt;
        const auto id = sendOrder(kind, target, minutemen, synths, plan, issuer);
        if (!id) return std::nullopt;
        if (battle) *battle = *id;
        return CaravanId{0};
    }
    Caravan c;
    c.id = nextCaravanId_++;
    c.label = "army";
    c.origin = origin;
    c.destination = dest;
    c.route = std::move(*route);
    c.carrierCount = 0;
    c.escortTroops = marchMinutemen;
    c.escortSynths = marchSynths;
    manpower_ -= c.escortTroops;
    synths_ -= c.escortSynths;
    EscortSpec spec;
    spec.minutemen = c.escortTroops;
    spec.synths = c.escortSynths;
    spec.progressBonus = recruitBonus_;
    c.morale = escortMorale(balance_, spec);
    c.escortPower = escortPower(balance_, spec) * moraleFactor(c.morale);
    c.departedAt = now_;
    c.march = true;
    c.marchKind = static_cast<std::uint8_t>(kind);
    c.marchTarget = target;
    c.marchPlan = static_cast<std::uint8_t>(plan);
    SimEvent e;
    e.type = EventType::Departed;
    e.caravan = c.id;
    e.time = now_;
    e.pos = graph_.node(origin).pos;
    e.node = origin;
    e.march = true;
    emit(std::move(e));
    ++stats_.dispatched;
    const CaravanId id = c.id;
    caravans_.push_back(std::move(c));
    // The named soldiers the player picked march with it (war6.cpp); they join its battle.
    for (const auto sid : pendingOfficers_) {
        Soldier* s = soldierMut(sid);
        if (!s || !soldierFree(*s)) continue;
        s->duty = Duty::March;
        s->dutyRef = std::to_string(id);
        s->role = 0;
        noteSoldier(*s, "marches on " + (campById(target) ? campLabel(*campById(target)) :
                       findZone(target) >= 0 ? zoneName(findZone(target)) : nodeDisplayName(dest)) + ".");
    }
    pendingOfficers_.clear();
    return id;
}

std::optional<Vec2> LogisticsSim::caravanPosition(CaravanId id) const {
    const Caravan* c = caravan(id);
    if (!c) return std::nullopt;
    return caravanPos(*c);
}

bool LogisticsSim::takeBattle3D(std::uint32_t id) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        if (!b.playerPresent && b.hasPeople()) b.morale = std::min(100.0, b.morale + balance_.generalMorale);
        b.playerPresent = true;
        b.in3D = true;
        return true;
    }
    return false;
}

// Losses distributed proportionally between Minutemen and synths, with morale drop.
static void takeLosses(Battle& b, double oursLost, double enemyLost) {
    const double ourTotal = b.ours();
    const double lost = std::min(ourTotal, std::max(0.0, oursLost));
    if (ourTotal > 0.0 && lost > 0.0) {
        const double synthShare = b.synths / ourTotal;
        b.synths = std::max(0.0, b.synths - lost * synthShare);
        b.minutemen = std::max(0.0, b.minutemen - lost * (1.0 - synthShare));
    }
    // fought in the yard: those inside are not hit (unless the fight is inside already)
    const double canLose = b.enemyInside >= 0.5 && !b.fightingInside() ? b.enemyOutside() : b.enemy;
    const double eLost = std::min(canLose, std::max(0.0, enemyLost));
    b.enemy = std::max(0.0, b.enemy - eLost);
    const double startOurs = b.startMinutemen + b.startSynths;
    if (b.hasPeople() && startOurs > 0.0 && lost > 0.0)
        b.morale = std::max(0.0, b.morale - 50.0 * lost / startOurs);
    if (b.startEnemy > 0.0 && eLost > 0.0)
        b.enemyMorale = std::max(0.0, b.enemyMorale - 50.0 * eLost / b.startEnemy);
}

bool LogisticsSim::battle3DLosses(std::uint32_t id, double oursLost, double enemyLost) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing || !b.in3D) continue;
        takeLosses(b, oursLost, enemyLost);
        return true;
    }
    return false;
}

bool LogisticsSim::waitingForDark(const Battle& b) const {
    const bool ourAttack = b.kind == BattleKind::Assault || b.kind == BattleKind::Raid ||
                           b.kind == BattleKind::Liberation || b.kind == BattleKind::PostAssault ||
                           b.kind == BattleKind::Diversion;
    return ourAttack && b.plan == BattlePlan::NightRaid && b.round == 0 && b.outcome == BattleOutcome::Ongoing &&
           !isNight(now_);
}

int LogisticsSim::menKilled(Vec2 p, double men) {
    if (men <= 0.0) return -1;
    auto& zones = threat_.zones();
    int best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || z.garrison <= 0.0) continue;
        const double d = distance(p, z.center);
        if (d <= z.radius + 2000.0 && (best < 0 || d < bestDist)) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    if (best >= 0) {
        auto& z = zones[static_cast<std::size_t>(best)];
        z.garrison = std::max(0.0, z.garrison - men);
    } else {
        manpower_ = std::max(0.0, manpower_ - men);
    }
    return best;
}

bool LogisticsSim::resolveBattle3D(std::uint32_t id, double oursLost, double enemyLost, int result) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        takeLosses(b, oursLost, enemyLost);
        b.in3D = false;
        if (result == 0) {  // he left: remove General presence bonus and resume rounds
            if (b.playerPresent && b.hasPeople())
                b.morale = std::max(0.0, b.morale - balance_.generalMorale);
            b.playerPresent = false;
            b.nextRound = now_ + 1.0;
            if (b.enemy < 0.5) b.outcome = BattleOutcome::Won;
            else if (b.ours() < 0.5) b.outcome = BattleOutcome::Lost;
            else return true;
        } else if (result == 1 && b.enemyInside >= 0.5) {
            // The yard is won; the rest hold out inside (and those who ran went in): the
            // battle goes on there until the place is cleared.
            b.enemyInside = b.enemy;
            b.startEnemy = b.enemy;
            b.round = 0;
            b.enemyMorale = std::max(b.enemyMorale, balance_.enemyMorale * 0.75);
            b.nextRound = now_ + 1.0;
            b.note = "The yard is ours. They hold out inside.";
            emitBattle(EventType::BattleReport, b);
            return true;
        } else {
            b.outcome = result == 1 ? BattleOutcome::Won : result == 3 ? BattleOutcome::Routed : BattleOutcome::Lost;
            if (result == 1) b.enemyRouted = b.enemy >= 0.5;  // the rest ran
        }
        finishBattle(b);
        return true;
    }
    return false;
}

bool LogisticsSim::orderPlan(std::uint32_t id, BattlePlan plan) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        if (b.in3D) {  // the player is there, fighting: no radio, the men change now
            usePlan(b, plan);
            b.pendingAt = -1.0;
            return true;
        }
        b.pendingPlan = plan;
        b.pendingAt = now_ + (b.playerPresent ? 0.0 : effectiveCommandDelayHours());
        return true;
    }
    return false;
}

double LogisticsSim::reinforceBattle(std::uint32_t id, double minutemen) {
    if (minutemen <= 0.0) return 0.0;
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing || b.teleported) continue;
        // Only battles whose survivors go back to the pool, the garrison or the post (a
        // settlement's defenders stay as its garrison, a post's as its troops). Fought in
        // 3D, the new men are placed there too (the Controller).
        const bool ours = b.kind == BattleKind::Assault || b.kind == BattleKind::Raid ||
                          b.kind == BattleKind::Liberation || b.kind == BattleKind::PostAssault ||
                          b.kind == BattleKind::Diversion || b.kind == BattleKind::Spoiling ||
                          b.kind == BattleKind::ZoneDefense || b.kind == BattleKind::SettlementDefense ||
                          b.kind == BattleKind::CheckpointDefense;
        if (!ours || (!b.camp.empty() && b.kind == BattleKind::CheckpointDefense)) return 0.0;
        const double n = std::min(minutemen, std::floor(manpower_));
        if (n <= 0.0) return 0.0;
        manpower_ -= n;
        b.minutemen += n;
        b.startMinutemen += n;
        b.morale = std::min(100.0, b.morale + balance_.reinforceMorale);
        if (b.kind == BattleKind::ZoneDefense) tookBait(b.zone);  // war3.cpp
        return n;
    }
    return 0.0;
}

bool LogisticsSim::orderRetreat(std::uint32_t id) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        b.retreatAt = now_ + (b.playerPresent || b.in3D ? 0.0 : effectiveCommandDelayHours());
        return true;
    }
    return false;
}

bool LogisticsSim::setPlayerPresent(std::uint32_t id, bool present) {
    for (auto& b : battles_) {
        if (b.id != id || b.outcome != BattleOutcome::Ongoing) continue;
        if (present != b.playerPresent) {
            if (b.hasPeople()) {
                if (present) b.morale = std::min(100.0, b.morale + balance_.generalMorale);
                else b.morale = std::max(0.0, b.morale - balance_.generalMorale);
            }
            b.playerPresent = present;
        }
        return true;
    }
    return false;
}

bool LogisticsSim::setDefensePlan(int zone, BattlePlan plan) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size() || plan >= BattlePlan::Count) return false;
    if (!zones[static_cast<std::size_t>(zone)].playerHeld) return false;
    zones[static_cast<std::size_t>(zone)].defensePlan = static_cast<std::uint8_t>(plan);
    return true;
}

namespace {
bool pickTroops(double& minutemen, double& synths, double poolMinutemen, double poolSynths) {
    minutemen = std::clamp(minutemen, 0.0, poolMinutemen);
    synths = std::clamp(synths, 0.0, poolSynths);
    return minutemen + synths >= 1.0;
}
}  // namespace

std::optional<Battle> LogisticsSim::assaultBattle(int zone, double minutemen, double synths, BattlePlan plan) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size() || plan >= BattlePlan::Count) return std::nullopt;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0 || zoneInBattle(zone) ||
        balance_.doctrine(z.faction).roaming > 0.0 || !pickTroops(minutemen, synths, manpower_, synths_))
        return std::nullopt;
    Battle b;
    b.kind = BattleKind::Assault;
    b.zone = zone;
    b.faction = z.faction;
    b.pos = z.center;
    b.minutemen = minutemen;
    b.synths = synths;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.supply = supplyAt(z.center);
    b.artillery = artilleryAt(z.center);
    b.enemy = enemyTroops(z.strength * z.modifier * z.activity * (1.0 - z.suppression) *
                          balance_.attackPerStrength * balance_.doctrine(z.faction).attackMult) *
              (1.0 - diversionAgainst(z.faction, zone)) * (1.0 - reliefAway(zone)) *  // men away helping (war3.cpp)
              factionSiteBonus(z.faction);  // their developed sites (war4.cpp)
    b.plan = plan;
    return b;
}

std::optional<Battle> LogisticsSim::postBattle(const std::string& nodeId, double minutemen, double synths,
                                               BattlePlan plan) const {
    const NodeIndex n = graph_.find(nodeId);
    if (const auto* camp = campById(nodeId)) {
        if (!camp->lost() || campBusy(*camp) || plan >= BattlePlan::Count ||
            !pickTroops(minutemen, synths, manpower_, synths_)) return std::nullopt;
        Battle fight;
        fight.kind = BattleKind::PostAssault;
        fight.camp = camp->id;
        fight.pos = camp->pos;
        fight.faction = camp->occupier;
        fight.enemy = camp->guards;
        fight.minutemen = minutemen;
        fight.synths = synths;
        fight.morale = balance_.moraleMinutemen;
        fight.supply = supplyAt(fight.pos);
        fight.artillery = artilleryAt(fight.pos);
        fight.plan = plan;
        return fight;
    }
    const Checkpoint* post = n == kInvalidNode ? nullptr : threat_.enemyPostAt(n);
    if (!post || plan >= BattlePlan::Count || !pickTroops(minutemen, synths, manpower_, synths_)) return std::nullopt;
    for (const auto& o : battles_)
        if (o.node == n && o.outcome == BattleOutcome::Ongoing) return std::nullopt;  // already under way
    Battle b;
    b.kind = BattleKind::PostAssault;
    b.zone = post->zone;
    b.node = n;
    b.faction = post->faction;
    b.pos = graph_.node(n).pos;
    b.minutemen = minutemen;
    b.synths = synths;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.supply = supplyAt(b.pos);
    b.artillery = artilleryAt(b.pos);
    // Behind sandbags they count for more.
    b.enemy = post->troops * (1.0 + balance_.enemyPostFort * post->strength) *
              (1.0 - diversionAgainst(post->faction, post->zone));
    b.plan = plan;
    return b;
}

std::optional<Battle> LogisticsSim::diversionBattle(int zone, double minutemen, double synths, BattlePlan plan) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size() || plan >= BattlePlan::Count) return std::nullopt;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0 ||
        balance_.doctrine(z.faction).roaming > 0.0 || !pickTroops(minutemen, synths, manpower_, synths_))
        return std::nullopt;
    for (const auto& o : battles_)
        if (o.zone == zone && o.kind == BattleKind::Diversion && o.outcome == BattleOutcome::Ongoing) return std::nullopt;
    Battle b;
    b.kind = BattleKind::Diversion;
    b.zone = zone;
    b.faction = z.faction;
    b.pos = z.center;
    b.minutemen = minutemen;
    b.synths = synths;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.supply = supplyAt(z.center);
    // Only the outposts meet a feint: a quarter of the sector.
    b.enemy = enemyTroops(z.strength * z.modifier * z.activity * balance_.attackPerStrength) / 4.0;
    b.plan = plan;
    return b;
}

std::optional<std::uint32_t> LogisticsSim::sendOrder(OrderKind kind, const std::string& target, double minutemen,
                                                     double synths, BattlePlan plan, OrderIssuer issuer) {
    if (issuer == OrderIssuer::Player && (!knowsOrderTarget(kind, target) || orderTargetNode(kind, target) == kInvalidNode))
        return std::nullopt;
    if (kind == OrderKind::Assault) {  // no man's land: taken at once, no battle (id 0)
        const int zone = findZone(target);
        if (zone >= 0 && threat_.zones()[static_cast<std::size_t>(zone)].vacant)
            return occupyVacant(zone, std::min(minutemen, manpower_)) ? std::optional<std::uint32_t>{0u} : std::nullopt;
    }
    const bool synthOnly = minutemen < 0.5 && synths >= 1.0 && synths_ >= 1.0;
    const bool canTeleport = synthOnly && synthProduction_ &&
                             standingOf("institute") != FactionStanding::Destroyed &&
                             standingOf("institute") != FactionStanding::Hostile &&
                             now_ >= nextSynthTeleportAt_;
    if (canTeleport) synths = std::min(synths, balance_.synthTeleportCap);
    auto b = orderBattle(kind, target, minutemen, synths, plan);
    if (!b) return std::nullopt;
    if (canTeleport) {
        b->teleported = true;
        b->supply = 1.0;  // teleport strike needs no road supply line
        nextSynthTeleportAt_ = now_ + balance_.synthTeleportCooldownHours;
    }
    manpower_ -= b->minutemen;
    synths_ -= b->synths;
    return startBattle(*b);
}

std::optional<Battle> LogisticsSim::raidBattle(int zone, double minutemen, double synths, BattlePlan plan) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size() || plan >= BattlePlan::Count) return std::nullopt;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (z.playerHeld || z.skipped || z.vacant || z.activity <= 0.0 ||
        balance_.doctrine(z.faction).roaming > 0.0 || !pickTroops(minutemen, synths, manpower_, synths_))
        return std::nullopt;
    if (lookupFactionMap(raidCooldownUntil_, z.id) > now_) return std::nullopt;
    for (const auto& o : battles_)
        if (o.zone == zone && o.kind == BattleKind::Raid && o.outcome == BattleOutcome::Ongoing) return std::nullopt;
    Battle b;
    b.kind = BattleKind::Raid;
    b.zone = zone;
    b.faction = z.faction;
    b.pos = z.center;
    b.minutemen = minutemen;
    b.synths = synths;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.supply = supplyAt(z.center);
    // Only the supply train and its guards: a third of the sector's suppressed strength.
    b.enemy = enemyTroops(z.strength * z.modifier * z.activity * (1.0 - z.suppression) * balance_.attackPerStrength) /
              3.0 * (1.0 - diversionAgainst(z.faction, zone)) * (1.0 - reliefAway(zone));
    b.plan = plan;
    return b;
}

std::optional<std::uint32_t> LogisticsSim::orderAssault(int zone, double minutemen, double synths, BattlePlan plan) {
    auto b = assaultBattle(zone, minutemen, synths, plan);
    if (!b) return std::nullopt;
    manpower_ -= b->minutemen;
    synths_ -= b->synths;
    return startBattle(*b);
}

std::optional<std::uint32_t> LogisticsSim::orderRaid(int zone, double minutemen, double synths, BattlePlan plan) {
    auto b = raidBattle(zone, minutemen, synths, plan);
    if (!b) return std::nullopt;
    manpower_ -= b->minutemen;
    synths_ -= b->synths;
    return startBattle(*b);
}

std::vector<std::string> LogisticsSim::orderTargets(OrderKind kind, Vec2 from) const {
    std::vector<std::pair<double, std::string>> found;
    if (kind == OrderKind::Liberation) {
        for (const auto& s : settlements_)
            if (s.occupied && knowsOrderTarget(kind, nodeId(graph_, s.node)))
                found.emplace_back(distance(graph_.node(s.node).pos, from), nodeId(graph_, s.node));
    } else if (kind == OrderKind::Post) {
        for (const auto& f : footholds_)
            if (f.lost() && !campBusy(f)) found.emplace_back(distance(f.pos, from), f.id);
        for (const auto& p : threat_.enemyPosts())
            if (p.node < graph_.nodeCount() && knowsOrderTarget(kind, nodeId(graph_, p.node)))
                found.emplace_back(distance(graph_.node(p.node).pos, from), nodeId(graph_, p.node));
    } else {
        for (const auto& z : threat_.zones()) {  // roamers have no ground to take
            const bool vacantToTake = z.vacant && !z.guests && kind == OrderKind::Assault;  // no man's land: walk in
            if (z.playerHeld || z.skipped || (z.activity <= 0.0 && !vacantToTake) || balance_.doctrine(z.faction).roaming > 0.0) continue;
            // Seen in play 2026-11-12 (hit and run at Wildwood): creatures have no supply
            // train to raid and no army to draw away. Raids and feints are for armies.
            if ((kind == OrderKind::Raid || kind == OrderKind::Diversion) &&
                balance_.doctrine(z.faction).infestation > 0.0)
                continue;
            if (knowsOrderTarget(kind, z.id)) found.emplace_back(distance(z.center, from), z.id);
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::string> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

std::optional<Battle> LogisticsSim::orderBattle(OrderKind kind, const std::string& target, double minutemen,
                                                double synths, BattlePlan plan) const {
    if (kind == OrderKind::Liberation) return liberationBattle(target, minutemen, synths, plan);
    if (kind == OrderKind::Post) return postBattle(target, minutemen, synths, plan);
    int zone = -1;
    for (std::size_t i = 0; i < threat_.zones().size(); ++i)
        if (sameId(threat_.zones()[i].id, target)) zone = static_cast<int>(i);
    if (kind == OrderKind::Diversion) return diversionBattle(zone, minutemen, synths, plan);
    return kind == OrderKind::Assault ? assaultBattle(zone, minutemen, synths, plan)
                                      : raidBattle(zone, minutemen, synths, plan);
}

std::vector<BattlePlan> LogisticsSim::orderPlans(OrderKind kind) const {
    using P = BattlePlan;
    switch (kind) {
        case OrderKind::Raid: return {P::HitAndRun, P::Ambush, P::NightRaid};
        case OrderKind::Liberation: return {P::Frontal, P::Flank, P::NightRaid, P::Siege, P::Barrage};
        case OrderKind::Post: return {P::Frontal, P::Flank, P::Encircle, P::NightRaid, P::Barrage};
        case OrderKind::Diversion: return {P::HitAndRun, P::FeignedRetreat, P::NightRaid};
        default: return {P::Frontal, P::Flank, P::Encircle, P::NightRaid, P::Siege, P::Barrage, P::FeignedRetreat};
    }
}

std::string LogisticsSim::orderProblem(OrderKind kind, const std::string& target, double minutemen, double synths,
                                       BattlePlan plan) const {
    const auto plans = orderPlans(kind);
    if (std::find(plans.begin(), plans.end(), plan) == plans.end())
        return std::string(planName(plan)) + " does not suit this order.";
    if (plan == BattlePlan::Flank &&
        (kind == OrderKind::Assault || kind == OrderKind::Raid || kind == OrderKind::Diversion)) {
        const int zi = findZone(target);
        if (zi >= 0 && threat_.zones()[static_cast<std::size_t>(zi)].noFlank)
            return "No room to go round them there.";
    }
    if (plan == BattlePlan::Encircle) {
        const auto b = orderBattle(kind, target, minutemen, synths, plan);
        const double need = std::ceil(balance_.encircleRatio * (b ? b->enemy : 0.0));
        if (b && b->ours() < need)
            return "Encircle needs about " + std::to_string(static_cast<int>(need)) + " men.";
    }
    return {};
}

double LogisticsSim::forecastOrder(OrderKind kind, const std::string& target, double minutemen, double synths,
                                   BattlePlan plan) const {
    if (kind == OrderKind::Assault) {
        const int zi = findZone(target);
        if (zi >= 0 && threat_.zones()[static_cast<std::size_t>(zi)].vacant) {
            const auto& z = threat_.zones()[static_cast<std::size_t>(zi)];
            double mm = minutemen, sy = synths;
            if (!z.playerHeld && !z.skipped && plan < BattlePlan::Count && pickTroops(mm, sy, manpower_, synths_))
                return 1.0;
            return -1.0;
        }
    }
    const std::optional<Battle> b = orderBattle(kind, target, minutemen, synths, plan);
    if (!b) return -1.0;
    // As startBattle would set it up, without touching the plan memory.
    Battle base = *b;
    if (base.plan == BattlePlan::Barrage && base.artillery <= 0.0) base.plan = BattlePlan::Frontal;
    base.enemyMorale = balance_.enemyMorale;
    base.enemyNoRout = balance_.doctrine(base.faction).noRout;
    base.startMinutemen = base.minutemen;
    base.startSynths = base.synths;
    if (base.hasPeople()) {
        if (commander_ == FieldCommander::Preston && !commanderWounded()) base.morale += balance_.prestonMorale;
        base.morale = std::clamp(base.morale + base.moraleBonus, 0.0, 100.0);
    } else {
        base.morale = 100.0;
    }
    base.planFactor = planEffect(base.plan, planFamiliarity(base.faction, base.plan), base.backfire);
    base.planFactor *= (1.0 + weatherStealthPlanBonus(base.plan));
    if (base.startSynths >= 1.0) {
        const double synthShare = base.startSynths / std::max(1.0, base.startMinutemen + base.startSynths);
        const double counter = synthCounter(base.faction);
        if (counter > 0.0) base.planFactor *= std::max(0.1, 1.0 - counter * synthShare);
    }
    // What we think they have: their real numbers somewhere within the fog.
    const double err = fogOfWarAt(base.pos);
    constexpr int kSamples = 9;
    int won = 0;
    for (int k = 0; k < kSamples; ++k) {
        Battle t = base;
        t.enemy = base.enemy * (1.0 - err + 2.0 * err * k / (kSamples - 1));
        t.startEnemy = t.enemy;
        t.enemyInside = t.kind == BattleKind::Assault && t.zone >= 0 ? t.enemy * zoneInsideShare(t.zone) : 0.0;
        for (int r = 0; r < 400 && t.outcome == BattleOutcome::Ongoing; ++r) fightBattleRound(t);
        won += t.outcome == BattleOutcome::Won ? 1 : 0;
    }
    return static_cast<double>(won) / kSamples;
}

BattlePlan LogisticsSim::effectiveOrderPlan(OrderKind kind, const std::string& target, BattlePlan plan) const {
    if (plan != BattlePlan::Barrage) return plan;
    Vec2 p;
    bool found = false;
    if (kind == OrderKind::Liberation) {
        if (const SettlementState* s = settlement(target)) {
            p = graph_.node(s->node).pos;
            found = true;
        }
    } else if (kind == OrderKind::Post) {
        const NodeIndex n = graph_.find(target);
        if (const auto* f = campById(target)) {
            p = f->pos;
            found = true;
        }
        if (n != kInvalidNode) {
            p = graph_.node(n).pos;
            found = true;
        }
    } else {
        for (const auto& z : threat_.zones())
            if (sameId(z.id, target)) {
                p = z.center;
                found = true;
            }
    }
    return found && artilleryAt(p) > 0.0 ? plan : BattlePlan::Frontal;
}

std::vector<std::uint32_t> LogisticsSim::battleIds() const {
    std::vector<std::uint32_t> out;
    for (const auto& b : battles_)
        if (b.outcome == BattleOutcome::Ongoing) out.push_back(b.id);
    return out;
}

std::string LogisticsSim::battlePlace(std::uint32_t id) const {
    const Battle* b = battle(id);
    if (!b) return {};
    if (!b->camp.empty()) return b->camp;
    if (b->node != kInvalidNode && b->node < graph_.nodeCount()) return nodeId(graph_, b->node);
    if (b->zone >= 0)
        for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
            if (zoneOfLair(n) == b->zone) return nodeId(graph_, n);
    return {};
}

std::optional<std::uint32_t> LogisticsSim::spoilingAttack(int zone, double minutemen, double synths) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return std::nullopt;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.playerHeld || !z.underAttack || zoneInBattle(zone) ||
        !pickTroops(minutemen, synths, manpower_, synths_))
        return std::nullopt;
    manpower_ -= minutemen;
    synths_ -= synths;
    Battle b;
    b.kind = BattleKind::Spoiling;
    b.zone = zone;
    b.faction = z.faction;
    b.pos = z.center;
    b.minutemen = minutemen;
    b.synths = synths;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.supply = supplyAt(z.center);
    b.enemy = enemyTroops(z.attackPower) / 2.0;  // caught while gathering
    b.plan = BattlePlan::HitAndRun;
    return startBattle(b);
}

void LogisticsSim::startCheckpointRaid(std::size_t index, int zone) {
    const auto& cp = threat_.checkpoints()[index];
    const auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    Battle b;
    b.kind = BattleKind::CheckpointDefense;
    b.zone = zone;
    b.node = cp.node;
    b.faction = z.faction;
    b.pos = graph_.node(cp.node).pos;
    b.minutemen = cp.troops;
    b.morale = balance_.moraleMinutemen + recruitBonus_ * balance_.moraleProgressBonus;
    b.fixedDefense = cp.strength * balance_.checkpointDefense;
    b.artillery = artilleryAt(b.pos);
    b.enemy = enemyTroops(z.strength * z.activity * balance_.attackPerStrength *
                          balance_.doctrine(z.faction).attackMult) / 2.0;
    b.plan = b.artillery > 0.0 ? BattlePlan::Barrage : BattlePlan::Frontal;
    for (auto& c : threat_.checkpoints())
        if (c.id == cp.id) c.troops = 0.0;  // they are in the fight now
    startBattle(b);
}

void LogisticsSim::takeZone(int zone, bool decisive, std::optional<BattlePlan> plan) {
    // Same as clearing its lair (lairCleared), minus the lair lookup.
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        if (zoneOfLair(n) == zone) {
            lairCleared(graph_.node(n).id, decisive, plan);
            return;
        }
    }
    auto& z = threat_.zones()[static_cast<std::size_t>(zone)];
    if (z.playerHeld || z.skipped) return;
    learnSector(zone, KnowledgeLevel::Found, "Taken by our troops");
    learnNearby(z.center, balance_.knowledgeReportRange, balance_.knowledgeReportCount,
                KnowledgeLevel::Found, "Captured papers", z.faction);
    const Doctrine& d = balance_.doctrine(z.faction);
    z.playerHeld = true;
    z.vacant = false;
    z.underAttack = false;
    z.playerDefending = false;
    clearPendingPlanKey(pendingEnemyPlans_, zone);
    z.modifier = decisive ? d.routResidual : d.residual;
    z.strayUntil = decisive ? now_ + balance_.strayDays * 24.0 : 0.0;
    markTight(z.faction);
    double& fear = entryFactionMap(fearOfUs_, z.faction);
    fear = std::clamp(fear + balance_.fearGainPerTake, 0.0, 1.0);
    rebuildThreat();
    paySalvage(zone, plan);
    freeCapturedSpiesIn(zone);
    emitZone(EventType::ZoneTaken, zone, decisive);
}

void LogisticsSim::finishBattle(Battle& b) {
    battleEndedV18(b);  // xp, promotions, the fallen (war2.cpp)
    battleEndedV19(b);  // relief armies go home (war3.cpp)
    battleEndedV20(b);  // a field hospital nearby (war4.cpp)
    const bool won = b.outcome == BattleOutcome::Won;
    auto& zones = threat_.zones();
    if (b.kind != BattleKind::Uprising && b.kind != BattleKind::Diversion) markTight(b.faction);  // a feint is no real fight
    const bool zoneOk = b.zone >= 0 && static_cast<std::size_t>(b.zone) < zones.size();
    if (b.startSynths >= 1.0 && !b.faction.empty()) {
        const double synthShare = b.startSynths / std::max(1.0, b.startMinutemen + b.startSynths);
        const double mult = sameId(b.faction, "brotherhood") ? 1.5 : 1.0;
        double& sc = entryFactionMap(synthCounter_, b.faction);
        sc = std::clamp(sc + balance_.synthCounterGain * synthShare * mult, 0.0, balance_.synthCounterMax);
    }
    if (won && !b.faction.empty() && b.kind != BattleKind::Uprising) {
        double& fear = entryFactionMap(fearOfUs_, b.faction);
        fear = std::clamp(fear + balance_.fearGainPerWin, 0.0, 1.0);
    }
    // The survivors of our attack walk home, theirs too when we beat them (war7.cpp: their
    // ground on the War Map goes with them).
    auto ourMenHome = [&]() { retreatOurs(b.pos, b.minutemen, b.synths); };
    auto theirMenHome = [&]() {
        int from = -1;
        for (std::size_t k = 0; k < zones.size(); ++k) {
            const auto& o = zones[k];
            if (o.playerHeld || o.skipped || o.vacant || o.activity <= 0.0 || !sameId(o.faction, b.faction)) continue;
            if (from < 0 || distance(o.center, b.pos) < distance(zones[static_cast<std::size_t>(from)].center, b.pos))
                from = static_cast<int>(k);
        }
        if (from >= 0) retreatTheirs(1 + from, b.pos, b.enemy, zones[static_cast<std::size_t>(from)].center);
    };
    switch (b.kind) {
        case BattleKind::ZoneDefense:
            if (!zoneOk) break;
            if (won) {
                zones[b.zone].garrison += b.minutemen;
                returnSynths(b.synths);
                zones[b.zone].underAttack = false;
                emitZone(EventType::ZoneHeld, b.zone);
                theirMenHome();
            } else {
                returnTroops(b.minutemen);  // whoever got away
                returnSynths(b.synths);
                loseZone(b.zone, b.outcome == BattleOutcome::Withdrew);
            }
            break;
        case BattleKind::Assault:
            if (won && zoneOk) {
                const bool alreadyHeld = zones[b.zone].playerHeld;
                takeZone(b.zone, b.enemyRouted || b.plan == BattlePlan::Encircle, b.plan);
                auto& z = zones[b.zone];
                z.garrison += b.minutemen;  // the victors hold it
                if (!alreadyHeld && z.playerHeld) z.assaultGarrisonUntil = now_ + 24.0;
                // The game never saw this lair cleared: when the player walks in, its
                // generic enemies are found dead (game layer, lairNeedsSweep).
                zones[b.zone].sweepPending = true;
                returnSynths(b.synths);
            } else {
                ourMenHome();
            }
            break;
        case BattleKind::Raid:
            if (won && zoneOk) raidDone(b);
            else if (zoneOk && b.round > 0)
                entryFactionMap(raidCooldownUntil_, zones[b.zone].id) = now_ + balance_.raidCooldownHours;
            ourMenHome();  // a raid goes home whatever came of it
            break;
        case BattleKind::Spoiling:
            if (won && zoneOk && zones[b.zone].underAttack) {
                zones[b.zone].underAttack = false;  // the attack never comes
                clearPendingPlanKey(pendingEnemyPlans_, b.zone);
                emitZone(EventType::ZoneHeld, b.zone, true);
            }
            returnTroops(b.minutemen);
            returnSynths(b.synths);
            break;
        case BattleKind::CheckpointDefense: {
            if (!b.camp.empty()) {
                finishCampBattle(b, won);
                break;
            }
            auto& cps = threat_.checkpoints();
            returnSynths(b.synths);
            for (std::size_t i = 0; i < cps.size(); ++i) {
                if (cps[i].node != b.node) continue;
                if (won) {
                    if (b.minutemen < 0.5) {
                        returnTroops(b.minutemen);
                        cps[i].troops = 0.0;
                        cps[i].mothballed = true;
                    } else {
                        cps[i].mothballed = false;
                        cps[i].quietSince = -1.0;
                        cps[i].troops = b.minutemen;
                    }
                    rebuildThreat();
                } else {
                    returnTroops(b.minutemen);
                    losePost(i, b.faction, b.zone, b.enemy);  // an army keeps it, unless we blew it up first
                }
                break;
            }
            break;
        }
        case BattleKind::PostAssault: {
            if (!b.camp.empty()) {
                finishCampBattle(b, won);
                break;
            }
            auto& posts = threat_.enemyPosts();
            auto it = std::find_if(posts.begin(), posts.end(), [&](const Checkpoint& p) { return p.node == b.node; });
            if (it == posts.end()) {  // gone meanwhile
                returnTroops(b.minutemen);
                returnSynths(b.synths);
                break;
            }
            if (!won) {
                it->troops = std::max(1.0, b.enemy / (1.0 + balance_.enemyPostFort * it->strength));
                ourMenHome();
                break;
            }
            Checkpoint cp = *it;
            posts.erase(it);
            returnSynths(b.synths);
            if (rng_.chance(balance_.doctrine(cp.faction).postScuttle)) {  // they blow it up as they go
                returnTroops(b.minutemen);
                emitPost(EventType::EnemyPostGone, cp.node, cp.faction, true);
            } else {
                const auto& tiers = balance_.checkpointTiers;
                const double want = tiers.empty() ? 2.0 : tiers[balance_.tierOfStrength(cp.strength)].troops;
                const double stay = std::min(want, b.minutemen);
                if (stay < 0.5) {
                    returnTroops(b.minutemen);
                    emitPost(EventType::EnemyPostGone, cp.node, cp.faction, true);
                } else {
                    returnTroops(b.minutemen - stay);
                    cp.id = nextCheckpointId_++;
                    cp.faction.clear();
                    cp.zone = -1;
                    cp.mothballed = false;
                    cp.troops = stay;
                    threat_.checkpoints().push_back(cp);
                    emitPost(EventType::CheckpointCaptured, cp.node, b.faction, false, stay);
                }
            }
            rebuildThreat();
            break;
        }
        case BattleKind::Diversion: {
            ourMenHome();  // the feint falls back home
            if (!zoneOk) break;
            // Our agent inside makes it look real: more of them drawn, the trick learnt slower.
            const bool agentThere = agentIn(b.zone) != nullptr;
            if (b.outcome == BattleOutcome::Routed) {  // a feint that ran is seen for what it is
                if (agentThere) agentInFeint(b, true, 0.0, 0.0);
                break;
            }
            double& known = [&]() -> double& {
                for (auto& m : diversionMemory_)
                    if (sameId(m.first, b.faction)) return m.second;
                diversionMemory_.emplace_back(b.faction, 0.0);
                return diversionMemory_.back().second;
            }();
            DiversionState d;
            d.faction = b.faction;
            d.zone = b.zone;
            d.until = now_ + balance_.diversionHours;
            d.share = std::clamp(balance_.diversionShare, 0.0, 0.9) * (1.0 - 0.5 * known);
            if (agentThere) d.share = std::min(0.9, d.share * std::max(1.0, balance_.agentFeintShare));
            known = std::min(1.0, known + balance_.planMemoryPerUse * balance_.doctrine(b.faction).learning *
                                              (agentThere ? std::clamp(balance_.agentFeintLearning, 0.0, 1.0) : 1.0));
            diversions_.push_back(d);
            SimEvent e;
            e.type = EventType::DiversionDrawn;
            e.time = now_;
            e.pos = b.pos;
            e.zone = b.zone;
            e.faction = b.faction;
            e.holdHours = balance_.diversionHours;
            e.winChance = d.share;
            emit(std::move(e));
            if (agentThere) agentInFeint(b, false, d.share, known);
            break;
        }
        case BattleKind::SettlementDefense:
        case BattleKind::Liberation: {
            SettlementState* s = nullptr;
            for (auto& st : settlements_)
                if (st.node == b.node) s = &st;
            if (!s) {
                returnTroops(b.minutemen);
                returnSynths(b.synths);
                break;
            }
            if (b.kind == BattleKind::SettlementDefense) {
                // Survivors: soldiers by their share of the defenders (settlers stay home).
                const double militia = s->settlers * balance_.settlerMilitia;
                const double soldiers = b.startMinutemen > 0.0
                                            ? b.minutemen * std::clamp(1.0 - militia / b.startMinutemen, 0.0, 1.0)
                                            : 0.0;
                s->garrison = 0.0;
                returnSynths(b.synths);
                if (won) {
                    s->garrison = soldiers;
                    emitSettlement(EventType::SettlementHeld, *s);
                    theirMenHome();
                } else {
                    returnTroops(soldiers);
                    occupy(*s, b.faction, b.enemy, b.outcome == BattleOutcome::Withdrew);
                }
            } else if (won) {
                liberate(*s);
                s->garrison += b.minutemen;  // the victors stay
                returnSynths(b.synths);
            } else {
                s->occupiers = std::max(1.0, b.enemy);
                ourMenHome();
            }
            break;
        }
        case BattleKind::Uprising: {  // the rebels are settlers: nobody joins the pool
            SettlementState* s = nullptr;
            for (auto& st : settlements_)
                if (st.node == b.node) s = &st;
            if (!s || !s->occupied) break;
            if (won) {
                liberate(*s);
            } else {
                s->occupiers = std::max(1.0, b.enemy);
                emitSettlement(EventType::UprisingCrushed, *s);
            }
            break;
        }
    }
    if (!won && !b.playerPresent && b.kind != BattleKind::Uprising && commander_ != FieldCommander::None &&
        !commanderWounded() &&
        (b.outcome == BattleOutcome::Lost || b.outcome == BattleOutcome::Routed)) {
        commanderWoundedUntil_ = now_ + balance_.commanderWoundDays * 24.0;  // hurt, never killed
        emitBattle(EventType::CommanderWounded, b);
    }
    emitBattle(EventType::BattleEnded, b);
}

bool LogisticsSim::woundCommander() {
    if (commander_ == FieldCommander::None || commanderWounded()) return false;
    commanderWoundedUntil_ = now_ + balance_.commanderWoundDays * 24.0;  // hurt, never killed
    SimEvent e;
    e.type = EventType::CommanderWounded;
    e.time = now_;
    emit(std::move(e));
    return true;
}

void LogisticsSim::stepBattles() {
    for (std::size_t i = 0; i < battles_.size(); ++i) {
        while (battles_[i].outcome == BattleOutcome::Ongoing && battles_[i].nextRound <= now_ + kEps) {
            Battle& b = battles_[i];
            if (campWaits(b)) break;
            SettlementState* rebels = nullptr;
            if (b.kind == BattleKind::Uprising)
                for (auto& st : settlements_)
                    if (st.node == b.node) rebels = &st;
            // the 3D fight decides meanwhile (in the yard, or the player inside the place)
            if ((rebels && rebels->playerDefending) || b.in3D || (b.fightingInside() && b.playerInsideUntil > now_)) {
                b.nextRound = now_ + 1.0;
                ++b.hours;  // the fight goes on in 3D: their relief still comes (war3.cpp)
                break;
            }
            if (waitingForDark(b)) {  // the men lie low until dark
                const double hour = std::fmod(std::max(0.0, now_), 24.0);
                double wait = balance_.nightFrom - hour;
                if (wait <= 0.0) wait += 24.0;
                b.nextRound = now_ + std::max(wait, 0.05);
                b.note = "Our men lie low until dark.";
                break;
            }
            if (b.pendingAt >= 0.0 && b.pendingAt <= b.nextRound) {
                usePlan(b, b.pendingPlan);
                b.pendingAt = -1.0;
                if (b.hasPeople()) b.morale = std::max(0.0, b.morale - 3.0);  // new orders: a moment of confusion
            }
            if (b.retreatAt >= 0.0 && b.retreatAt <= b.nextRound) b.retreatOrdered = true;
            // Enemy-held Castle artillery shells battles in range on Round 1.
            if (b.round == 0 && enemyCastleCovers(b.pos) && enemyCastleShells_ >= 1.0 && now_ >= enemyCastleReadyAt_ &&
                b.ours() >= 0.5) {
                enemyCastleShells_ = std::max(0.0, enemyCastleShells_ - 1.0);
                enemyCastleReadyAt_ = now_ + balance_.artilleryReloadHours;
                bool ourPostNear = false;
                for (const auto& cp : threat_.checkpoints())
                    if (cp.manned() && cp.node < graph_.nodeCount() &&
                        distance(graph_.node(cp.node).pos, b.pos) <= balance_.homeRange) {
                        ourPostNear = true;
                        break;
                    }
                const double gunPower = balance_.artilleryPower * (ourPostNear ? balance_.artilleryNoSpotter : 1.0);
                takeLosses(b, gunPower * balance_.battleLethality, 0.0);
            }
            const Battle before = b;
            // The arsenal: soldiers without kits fight weaker; the round eats supplies,
            // and with none left the battle fights at outOfSupply.
            const double baseSupply = b.supply;
            const double need = b.minutemen * balance_.supplyPerSoldierHour;
            const bool fed = supplies_ >= need;
            supplies_ = std::max(0.0, supplies_ - need);
            b.supply = baseSupply * armedPower() * (fed ? 1.0 : balance_.outOfSupply);
            const bool yardTaken = fightBattleRound(b);
            b.supply = baseSupply;
            weapons_ = std::max(0.0, weapons_ - std::max(0.0, before.minutemen - b.minutemen) * balance_.kitLoss);
            b.note = yardTaken ? "The yard is ours. They hold out inside." : battleNote(before, b, ourSideOf(b.pos));
            if (!fed && b.note.find("bleeding") == std::string::npos && b.outcome == BattleOutcome::Ongoing)
                b.note = "Our men run short of ammo and food.";
            b.nextRound += 1.0;
            if (rebels) rebels->occupiers = std::max(0.0, b.enemy);  // the 3D fight spawns what is left
            emitBattle(EventType::BattleReport, b);
            if (b.outcome != BattleOutcome::Ongoing) finishBattle(battles_[i]);
        }
    }
    for (const auto& b : battles_) {
        if (b.outcome != BattleOutcome::Ongoing) {
            releaseBattlePostings(b.id);
            battleEndedV19(b);
        }
    }
    battles_.erase(std::remove_if(battles_.begin(), battles_.end(),
                                  [](const Battle& b) { return b.outcome != BattleOutcome::Ongoing; }),
                   battles_.end());
}

void LogisticsSim::stepMemory(double dt) {
    const double planKeep = std::exp(-balance_.planForgetPerDay * dt / 24.0);
    for (auto& m : planMemory_)
        for (auto& f : m.familiarity) f *= planKeep;
    const double routeKeep = std::exp(-balance_.routeForgetPerDay * dt / 24.0);
    for (auto& r : routeMemory_) r *= routeKeep;
    for (auto& m : diversionMemory_) m.second *= planKeep;
    std::erase_if(diversions_, [&](const DiversionState& d) { return d.until <= now_; });
    std::erase_if(tightUntil_, [&](const auto& t) { return t.second <= now_; });
    bool changed = false;
    for (auto& z : threat_.zones()) {
        if (z.suppression > 0.0 && z.suppressedUntil <= now_) {
            z.suppression = 0.0;
            changed = true;
        }
    }
    if (changed) rebuildThreat();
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
    resetV20();  // first: back to the network in roads.json (roadside nodes go)
    now_ = 0.0;
    nextCaravanId_ = 1;
    nextCheckpointId_ = 1;
    caravans_.clear();
    finished_.clear();
    loot_.clear();
    events_.clear();
    stats_ = {};
    threat_.checkpoints().clear();
    threat_.enemyPosts().clear();
    tightUntil_.clear();
    diversions_.clear();
    diversionMemory_.clear();
    for (auto& z : threat_.zones()) {
        // Config fields survive, runtime ones are reset. (Seen 2026-11-10: skipWith was
        // left out here, so after any load Gunners Plaza ignored SS2 Chapter 2.)
        InfluenceZone fresh{z.id, z.faction, z.center, z.radius, z.strength, z.location, z.name};
        fresh.skipWith = z.skipWith;
        fresh.clearByArea = z.clearByArea;
        fresh.clearNever = z.clearNever;
        fresh.noFlank = z.noFlank;
        fresh.home = z.home;
        z = fresh;
    }
    manpower_ = 0.0;
    weapons_ = balance_.armoryStartWeapons;
    supplies_ = balance_.armoryStartSupplies;
    materialsReserve_ = balance_.materialsReserveStart;
    for (auto& [id, p] : restorePlaces_) {  // the data's totals stay; nothing is back yet
        p.done.fill(0);
        p.stock.fill(0.0);
        p.work = 0.0;
        p.nextRunAt = 0.0;
        p.waiting = false;
    }
    lastSalvage_ = {};
    resetV18();
    resetV19();
    resetV23();
    resetV25();
    ourReliefs_.clear();
    nextReliefId_ = 1;
    recruitSettlements_ = 0;
    recruitBonus_ = 0.0;
    synths_ = 0.0;
    synthProduction_ = false;
    artillery_ = false;
    artilleryReadyAt_ = 0.0;
    autoCheckpoints_ = false;
    autoCheckpointTried_ = -1e9;
    factions_.clear();
    battles_.clear();
    nextBattleId_ = 1;
    planMemory_.clear();
    routeMemory_.assign(graph_.edgeCount(), 0.0);
    lastDelivery_.assign(graph_.nodeCount(), -1.0);
    commander_ = FieldCommander::None;
    commanderWoundedUntil_ = 0.0;
    weather_ = WeatherKind::Clear;
    radioFreedom_ = false;
    for (auto& s : settlements_) s = SettlementState{s.node};
    updateZoneActivity();
    rebuildThreat();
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
    saveRoadside(w);  // v20: nodes added in play, before anything names them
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
    w.f64(artilleryReadyAt_);  // v10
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
        w.f64(z.assaultGarrisonUntil);  // v42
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

    // v7: battles, memories, supply depots, commander, zone/checkpoint extras.
    w.u32(nextBattleId_);
    w.u8(static_cast<std::uint8_t>(commander_));
    w.f64(commanderWoundedUntil_);
    w.u32(static_cast<std::uint32_t>(threat_.zones().size()));
    for (const auto& z : threat_.zones()) {
        w.str(z.id);
        w.u8(z.defensePlan);
        w.f64(z.suppression);
        w.f64(z.suppressedUntil);
    }
    w.u32(static_cast<std::uint32_t>(threat_.checkpoints().size()));
    for (const auto& cp : threat_.checkpoints()) {
        w.u32(cp.id);
        w.f64(cp.troops);
    }
    w.u32(static_cast<std::uint32_t>(planMemory_.size()));
    for (const auto& m : planMemory_) {
        w.str(m.faction);
        for (double f : m.familiarity) w.f64(f);
    }
    std::uint32_t remembered = 0;
    for (double r : routeMemory_) remembered += r > 1e-4 ? 1u : 0u;
    w.u32(remembered);
    for (EdgeIndex e = 0; e < routeMemory_.size() && e < graph_.edgeCount(); ++e) {
        if (routeMemory_[e] <= 1e-4) continue;
        w.str(nodeId(graph_, graph_.edge(e).a));  // by node ids: survives roads.json edits
        w.str(nodeId(graph_, graph_.edge(e).b));
        w.f64(routeMemory_[e]);
    }
    std::uint32_t depots = 0;
    for (double t : lastDelivery_) depots += t >= 0.0 ? 1u : 0u;
    w.u32(depots);
    for (NodeIndex n = 0; n < lastDelivery_.size() && n < graph_.nodeCount(); ++n) {
        if (lastDelivery_[n] < 0.0) continue;
        w.str(nodeId(graph_, n));
        w.f64(lastDelivery_[n]);
    }
    w.u32(static_cast<std::uint32_t>(battles_.size()));
    for (const auto& b : battles_) {
        w.u32(b.id);
        w.u8(static_cast<std::uint8_t>(b.kind));
        w.str(b.zone >= 0 && static_cast<std::size_t>(b.zone) < threat_.zones().size() ? threat_.zones()[b.zone].id : std::string());
        w.str(b.camp.empty() ? nodeId(graph_, b.node) : "camp/" + b.camp);
        w.str(b.faction);
        w.f64(b.pos.x);
        w.f64(b.pos.y);
        for (double v : {b.minutemen, b.synths, b.morale, b.fixedDefense, b.artillery, b.supply, b.enemy,
                         b.enemyMorale, b.pendingAt, b.retreatAt, b.planFactor, b.nextRound, b.startMinutemen,
                         b.startSynths, b.startEnemy})
            w.f64(v);
        w.u8(static_cast<std::uint8_t>(b.plan));
        w.u8(static_cast<std::uint8_t>(b.pendingPlan));
        w.u8(static_cast<std::uint8_t>((b.playerPresent ? 1 : 0) | (b.retreatOrdered ? 2 : 0) |
                                       (b.backfire ? 4 : 0) | (b.enemyRouted ? 8 : 0) |
                                       (b.outcome != BattleOutcome::Ongoing ? 16 : 0)));
        w.u32(static_cast<std::uint32_t>(b.round));
    }

    // v8: lairs taken by assault the player has not walked into, settlements.
    std::uint32_t sweeps = 0;
    for (const auto& z : threat_.zones()) sweeps += z.sweepPending ? 1u : 0u;
    w.u32(sweeps);
    for (const auto& z : threat_.zones())
        if (z.sweepPending) w.str(z.id);
    w.u32(static_cast<std::uint32_t>(settlements_.size()));
    for (const auto& s : settlements_) {
        w.str(nodeId(graph_, s.node));
        for (double v : {s.defenseRating, s.settlers, s.garrison, s.attackDeadline, s.attackPower, s.occupiers})
            w.f64(v);
        w.u8(static_cast<std::uint8_t>((s.underAttack ? 1 : 0) | (s.occupied ? 2 : 0) | (s.playerDefending ? 4 : 0)));
        w.str(s.attackerZone >= 0 && static_cast<std::size_t>(s.attackerZone) < threat_.zones().size()
                  ? threat_.zones()[s.attackerZone].id : std::string());
        w.str(s.attacker);
        w.f64(s.happiness);  // v9
        w.f64(s.occupiedSince);
    }

    // v11: automatic checkpoints.
    w.u8(autoCheckpoints_ ? 1 : 0);
    w.f64(autoCheckpointTried_);
    w.u32(static_cast<std::uint32_t>(threat_.checkpoints().size()));
    for (const auto& cp : threat_.checkpoints()) {
        w.u32(cp.id);
        w.u8(cp.automatic ? 1 : 0);
        w.f64(cp.quietSince);
    }
    // v12: mothballed checkpoints.
    std::uint32_t idle = 0;
    for (const auto& cp : threat_.checkpoints()) idle += cp.mothballed ? 1u : 0u;
    w.u32(idle);
    for (const auto& cp : threat_.checkpoints())
        if (cp.mothballed) w.u32(cp.id);

    // v13: construction convoys and posts being built.
    std::uint32_t builders = 0;
    for (const auto& c : caravans_) builders += c.build ? 1u : 0u;
    w.u32(builders);
    for (const auto& c : caravans_) {
        if (!c.build) continue;
        w.u32(c.id);
        w.u8(c.buildAutomatic ? 1 : 0);
        w.u32(c.buildTier);
    }
    std::uint32_t building = 0;
    for (const auto& cp : threat_.checkpoints()) building += cp.building ? 1u : 0u;
    w.u32(building);
    for (const auto& cp : threat_.checkpoints()) {
        if (!cp.building) continue;
        w.u32(cp.id);
        w.f64(cp.readyAt);
    }

    // v14: enemy posts, when the war is tight, feints.
    const auto zoneId = [&](int z) {
        return z >= 0 && static_cast<std::size_t>(z) < threat_.zones().size() ? threat_.zones()[z].id : std::string();
    };
    w.u32(static_cast<std::uint32_t>(threat_.enemyPosts().size()));
    for (const auto& p : threat_.enemyPosts()) {
        w.u32(p.id);
        w.str(nodeId(graph_, p.node));
        w.str(p.faction);
        w.str(zoneId(p.zone));
        w.f64(p.strength);
        w.f64(p.troops);
    }
    w.u32(static_cast<std::uint32_t>(tightUntil_.size()));
    for (const auto& t : tightUntil_) {
        w.str(t.first);
        w.f64(t.second);
    }
    w.u32(static_cast<std::uint32_t>(diversions_.size()));
    for (const auto& d : diversions_) {
        w.str(d.faction);
        w.str(zoneId(d.zone));
        w.f64(d.until);
        w.f64(d.share);
    }
    w.u32(static_cast<std::uint32_t>(diversionMemory_.size()));
    for (const auto& m : diversionMemory_) {
        w.str(m.first);
        w.f64(m.second);
    }

    // v15: roaming sectors (deathclaws): where they are now and when they move.
    std::uint32_t roamers = 0;
    for (const auto& z : threat_.zones()) roamers += balance_.doctrine(z.faction).roaming > 0.0 ? 1u : 0u;
    w.u32(roamers);
    for (const auto& z : threat_.zones()) {
        if (balance_.doctrine(z.faction).roaming <= 0.0) continue;
        w.str(z.id);
        w.f64(z.center.x);
        w.f64(z.center.y);
        w.f64(z.roamAt);
    }

    // v16: armies on the march (a 3D battle is not saved: it ends with the load).
    std::uint32_t marches = 0;
    for (const auto& c : caravans_) marches += c.march ? 1u : 0u;
    w.u32(marches);
    for (const auto& c : caravans_) {
        if (!c.march) continue;
        w.u32(c.id);
        w.u8(c.marchKind);
        w.str(c.marchTarget);
        w.u8(c.marchPlan);
    }
    // v17: the arsenal.
    w.f64(weapons_);
    w.f64(supplies_);
    saveV18(w);
    saveV19(w);
    saveV20(w);
    saveV21(w);
    saveV22(w);
    saveV23(w);
    saveV24(w);
    saveV25(w);
    saveV26(w);
    saveV27(w);
    saveV28(w);
    saveV29(w);
    saveV30(w);
    saveV31(w);
    saveV32(w);
    saveV33(w);
    saveV34(w);
    saveV35(w);
    saveV36(w);
    saveV37(w);
    saveV38(w);
    saveV39(w);
    saveV40(w);
    saveV41(w);
    saveV43(w);
    saveV44(w);
    saveV45(w);
    saveV46(w);
    saveCamps(w);
}

void LogisticsSim::saveV39(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& c : caravans_) n += (!c.postsPassed.empty() || c.stoppedAt != kInvalidNode) ? 1u : 0u;
    w.u32(n);
    for (const auto& c : caravans_) {
        if (c.postsPassed.empty() && c.stoppedAt == kInvalidNode) continue;
        w.u32(c.id);
        w.str(c.stoppedAt != kInvalidNode && c.stoppedAt < graph_.nodeCount() ? graph_.node(c.stoppedAt).id : std::string());
        w.u32(static_cast<std::uint32_t>(c.postsPassed.size()));
        for (const auto id : c.postsPassed) w.u32(id);
    }
}

bool LogisticsSim::loadV39(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t cid = 0, k = 0;
        std::string at;
        if (!r.u32(cid) || !r.str(at) || !r.count(k)) return false;
        std::vector<CheckpointId> passed;
        for (std::uint32_t j = 0; j < k; ++j) {
            std::uint32_t id = 0;
            if (!r.u32(id)) return false;
            passed.push_back(id);
        }
        for (auto& c : caravans_)
            if (c.id == cid) {
                c.postsPassed = std::move(passed);
                c.stoppedAt = at.empty() ? kInvalidNode : graph_.find(at);
                break;
            }
    }
    return true;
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
    if (version >= 20 && !loadRoadside(r)) return fail();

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
        if (!r.u8(art)) return fail();
        if (version >= 10 && !r.f64(artilleryReadyAt_)) return fail();
        if (!r.count(nf)) return fail();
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
            if (version >= 42 && !r.f64(s.assaultGarrisonUntil)) return fail();
            s.playerHeld = held != 0;
            s.underAttack = attack != 0;
            s.playerDefending = defending != 0;
        }
        for (auto& z : threat_.zones()) {
            if (z.id != id) continue;  // unknown zones are dropped
            z.modifier = std::max(0.0, s.modifier);
            z.playerHeld = s.playerHeld;
            z.garrison = std::max(0.0, s.garrison);
            z.assaultGarrisonUntil = s.playerHeld ? std::max(0.0, s.assaultGarrisonUntil) : 0.0;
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

    if (version >= 7) {
        std::uint8_t commander = 0;
        if (!r.u32(nextBattleId_) || !r.u8(commander) || !r.f64(commanderWoundedUntil_)) return fail();
        if (commander > static_cast<std::uint8_t>(FieldCommander::Ronnie)) return fail();
        commander_ = static_cast<FieldCommander>(commander);
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string id;
            std::uint8_t plan = 0;
            double suppression = 0.0, until = 0.0;
            if (!r.str(id) || !r.u8(plan) || !r.f64(suppression) || !r.f64(until)) return fail();
            for (auto& z : threat_.zones()) {
                if (z.id != id) continue;
                z.defensePlan = std::min<std::uint8_t>(plan, kBattlePlanCount - 1);
                z.suppression = std::clamp(suppression, 0.0, 1.0);
                z.suppressedUntil = until;
            }
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t id = 0;
            double troops = 0.0;
            if (!r.u32(id) || !r.f64(troops)) return fail();
            for (auto& cp : threat_.checkpoints())
                if (cp.id == id) cp.troops = std::max(0.0, troops);
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            PlanMemory m;
            if (!r.str(m.faction)) return fail();
            for (auto& f : m.familiarity)
                if (!r.f64(f)) return fail();
            planMemory_.push_back(std::move(m));
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string a, b;
            double mem = 0.0;
            if (!r.str(a) || !r.str(b) || !r.f64(mem)) return fail();
            const NodeIndex na = graph_.find(a), nb = graph_.find(b);
            for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e) {
                const auto& ed = graph_.edge(e);
                if ((ed.a == na && ed.b == nb) || (ed.a == nb && ed.b == na)) routeMemory_[e] = std::clamp(mem, 0.0, 1.0);
            }
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string node;
            double t = 0.0;
            if (!r.str(node) || !r.f64(t)) return fail();
            const NodeIndex nn = graph_.find(node);
            if (nn != kInvalidNode) lastDelivery_[nn] = t;
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            Battle b;
            std::uint8_t kind = 0, plan = 0, pending = 0, flags = 0;
            std::uint32_t round = 0;
            std::string zone, node;
            if (!r.u32(b.id) || !r.u8(kind) || !r.str(zone) || !r.str(node) || !r.str(b.faction) ||
                !r.f64(b.pos.x) || !r.f64(b.pos.y))
                return fail();
            for (double* v : {&b.minutemen, &b.synths, &b.morale, &b.fixedDefense, &b.artillery, &b.supply,
                              &b.enemy, &b.enemyMorale, &b.pendingAt, &b.retreatAt, &b.planFactor, &b.nextRound,
                              &b.startMinutemen, &b.startSynths, &b.startEnemy})
                if (!r.f64(*v)) return fail();
            if (!r.u8(plan) || !r.u8(pending) || !r.u8(flags) || !r.u32(round)) return fail();
            if (kind > static_cast<std::uint8_t>(kLastBattleKind) || plan >= kBattlePlanCount ||
                pending >= kBattlePlanCount)
                return fail();
            b.kind = static_cast<BattleKind>(kind);
            b.plan = static_cast<BattlePlan>(plan);
            b.pendingPlan = static_cast<BattlePlan>(pending);
            b.playerPresent = flags & 1;
            b.retreatOrdered = flags & 2;
            b.backfire = flags & 4;
            b.enemyRouted = flags & 8;
            b.round = static_cast<int>(std::min<std::uint32_t>(round, 10000));
            b.zone = findZone(zone);
            b.node = node.empty() ? kInvalidNode : graph_.find(node);
            if (version >= 47 && node.starts_with("camp/")) b.camp = node.substr(5);
            if (!zone.empty() && b.zone < 0) continue;  // its sector left zones.json: drop it
            if (version >= 47 && (flags & 16)) continue;  // resolved in 3D between ticks
            battles_.push_back(std::move(b));
        }
    }

    if (version >= 8) {
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string id;
            if (!r.str(id)) return fail();
            const int zi = findZone(id);
            if (zi >= 0) threat_.zones()[static_cast<std::size_t>(zi)].sweepPending = true;
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            SettlementState s;
            std::string node, zone;
            std::uint8_t flags = 0;
            if (!r.str(node)) return fail();
            for (double* v : {&s.defenseRating, &s.settlers, &s.garrison, &s.attackDeadline, &s.attackPower, &s.occupiers})
                if (!r.f64(*v)) return fail();
            if (!r.u8(flags) || !r.str(zone) || !r.str(s.attacker)) return fail();
            if (version >= 9 && (!r.f64(s.happiness) || !r.f64(s.occupiedSince))) return fail();
            s.happiness = std::clamp(s.happiness, 0.0, 100.0);
            SettlementState* into = findSettlement(node);
            if (!into) {  // left roads.json: its soldiers come home
                returnTroops(s.garrison);
                continue;
            }
            s.node = into->node;
            s.underAttack = flags & 1;
            s.occupied = flags & 2;
            s.playerDefending = (flags & 4) && (s.underAttack || s.occupied);
            s.attackerZone = findZone(zone);
            if (s.underAttack && s.attackerZone < 0) s.underAttack = false;  // its sector is gone
            s.garrison = std::max(0.0, s.garrison);
            s.occupiers = std::max(0.0, s.occupiers);
            *into = std::move(s);
        }
    }

    if (version >= 11) {
        std::uint8_t on = 0;
        if (!r.u8(on) || !r.f64(autoCheckpointTried_) || !r.count(n)) return fail();
        autoCheckpoints_ = on != 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t id = 0;
            std::uint8_t automatic = 0;
            double quiet = -1.0;
            if (!r.u32(id) || !r.u8(automatic) || !r.f64(quiet)) return fail();
            for (auto& cp : threat_.checkpoints()) {
                if (cp.id != id) continue;
                cp.automatic = automatic != 0;
                cp.quietSince = quiet;
            }
        }
    }
    if (version >= 12) {
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t id = 0;
            if (!r.u32(id)) return fail();
            for (auto& cp : threat_.checkpoints())
                if (cp.id == id && cp.automatic) cp.mothballed = true;
        }
        threat_.rebuild();  // mothballed posts give no cover
    }
    if (version >= 13) {
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t id = 0, tier = 0;
            std::uint8_t automatic = 0;
            if (!r.u32(id) || !r.u8(automatic) || !r.u32(tier)) return fail();
            for (auto& c : caravans_) {
                if (c.id != id) continue;
                c.build = true;
                c.buildAutomatic = automatic != 0;
                c.buildTier = std::min<std::uint32_t>(tier, 16);
            }
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t id = 0;
            double readyAt = 0.0;
            if (!r.u32(id) || !r.f64(readyAt)) return fail();
            for (auto& cp : threat_.checkpoints()) {
                if (cp.id != id) continue;
                cp.building = true;
                cp.readyAt = readyAt;
            }
        }
        threat_.rebuild();  // posts being built give no cover
    }
    if (version >= 14) {
        const auto zoneIndex = [&](const std::string& id) {
            return id.empty() ? -1 : findZone(id);
        };
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            Checkpoint p;
            std::string node, zone;
            if (!r.u32(p.id) || !r.str(node) || !r.str(p.faction) || !r.str(zone) || !r.f64(p.strength) ||
                !r.f64(p.troops))
                return fail();
            p.node = graph_.find(node);
            p.zone = zoneIndex(zone);
            if (p.node != kInvalidNode && !p.faction.empty()) threat_.enemyPosts().push_back(p);
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string f;
            double until = 0.0;
            if (!r.str(f) || !r.f64(until)) return fail();
            tightUntil_.emplace_back(f, until);
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            DiversionState d;
            std::string zone;
            if (!r.str(d.faction) || !r.str(zone) || !r.f64(d.until) || !r.f64(d.share)) return fail();
            d.zone = zoneIndex(zone);
            diversions_.push_back(d);
        }
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string f;
            double known = 0.0;
            if (!r.str(f) || !r.f64(known)) return fail();
            diversionMemory_.emplace_back(f, known);
        }
        threat_.rebuild();  // their posts add threat
    }
    if (version >= 15) {
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::string id;
            Vec2 c;
            double at = 0.0;
            if (!r.str(id) || !r.f64(c.x) || !r.f64(c.y) || !r.f64(at)) return fail();
            for (auto& z : threat_.zones())
                if (z.id == id) {
                    z.center = c;
                    z.roamAt = at;
                }
        }
        threat_.rebuild();
    }
    if (version >= 16) {
        if (!r.count(n)) return fail();
        for (std::uint32_t i = 0; i < n; ++i) {
            std::uint32_t id = 0;
            std::uint8_t kind = 0, plan = 0;
            std::string target;
            if (!r.u32(id) || !r.u8(kind) || !r.str(target) || !r.u8(plan)) return fail();
            for (auto& c : caravans_) {
                if (c.id != id) continue;
                c.march = true;
                c.marchKind = std::min<std::uint8_t>(kind, 4);
                c.marchTarget = target;
                c.marchPlan = std::min<std::uint8_t>(plan, kBattlePlanCount - 1);
            }
        }
    }
    if (version >= 17) {
        if (!r.f64(weapons_) || !r.f64(supplies_)) return fail();
        weapons_ = std::max(0.0, weapons_);
        supplies_ = std::max(0.0, supplies_);
    }
    if (version >= 18 && !loadV18(r)) return fail();
    if (version >= 19 && !loadV19(r)) return fail();
    if (version >= 20 && !loadV20(r)) return fail();
    if (version >= 21 && !loadV21(r)) return fail();
    if (version >= 22 && !loadV22(r)) return fail();
    if (version >= 23 && !loadV23(r)) return fail();
    if (version >= 24 && !loadV24(r)) return fail();
    if (version >= 25 && !loadV25(r)) return fail();
    for (auto& s : sites_) s.peopleBack = false;
    if (version >= 26 && !loadV26(r)) return fail();
    if (version >= 27 && !loadV27(r)) return fail();
    if (version >= 28 && !loadV28(r)) return fail();
    if (version >= 29 && !loadV29(r)) return fail();
    if (version >= 30 && !loadV30(r)) return fail();
    if (version >= 31 && !loadV31(r)) return fail();
    if (version >= 32 && !loadV32(r)) return fail();
    if (version >= 33 && !loadV33(r)) return fail();
    if (version >= 34 && !loadV34(r)) return fail();
    if (version >= 35 && !loadV35(r)) return fail();
    if (version >= 36 && !loadV36(r)) return fail();
    for (auto& s : sites_) {
        s.peopleGone = false;
        s.goneLooks = 0;
    }
    if (version >= 37 && !loadV37(r)) return fail();
    if (version >= 38 && !loadV38(r)) return fail();
    if (version >= 39 && !loadV39(r)) return fail();
    if (version >= 40 && !loadV40(r)) return fail();
    if (version >= 41 && !loadV41(r)) return fail();
    if (version >= 43 && !loadV43(r)) return fail();
    if (version >= 44 && !loadV44(r)) return fail();
    if (version >= 45 && !loadV45(r)) return fail();
    if (version < 45) migratePlaceKnowledge();
    if (version < 46)  // until then anyone could tell of a secret place; the Pip-Boy tells again if it shows it
        for (std::size_t s = 0; s < sites_.size(); ++s)
            if (sites_[s].secret) knownPlaces_.erase(placeKey(PlaceKind::Site, s));
    if (version >= 46 && !loadV46(r)) return fail();
    if (version >= 47 && !loadCamps(r)) return fail();
    settlementsToldBefore_ = version == 45;  // that version did not save who had told
    if (version < 38) {  // a save from before restoring by materials: nothing back yet
        for (auto& [id, p] : restorePlaces_) {
            p.done.fill(0);
            for (auto& b : p.back) b.clear();
            p.first.clear();
            p.skipped.clear();
            p.stock.fill(0.0);
            p.work = 0.0;
            p.nextRunAt = 0.0;
        }
        materialsReserve_ = balance_.materialsReserveStart;
    }
    syncRestoreItems();  // restore.cpp: saves before v40 counted, the first ones are back
    refreshAway();  // war7.cpp: places whose leader is at another of his places
    if (version < 31) appointDefaultFront();  // war6.cpp
    oneInstitute();  // war2.cpp
    updateZoneActivity();  // vacant sectors carry no threat
    rebuildThreat();

    if (!r.ok()) return fail();
    return true;
}

void LogisticsSim::resetV25() {
    mercy_ = 0.5;
    fearOfUs_.clear();
    batteries_.clear();
    arsenalShells_ = 0.0;
    arsenalProgress_ = 0.0;
    enemyCastleShells_ = 0.0;
    enemyCastleProgress_ = 0.0;
    enemyCastleReadyAt_ = 0.0;
    nextSynthTeleportAt_ = 0.0;
    synthFear_ = 0.0;
    synthCounter_.clear();
    raidCooldownUntil_.clear();
    knownPlaces_.clear();
    ++knowledgeRevision_;
    lastDiscoverySpot_.reset();
    nextLookoutReport_ = 0.0;
    briefedAtFirstSettlement_ = false;
    toldSettlements_.clear();
    settlementsToldBefore_ = false;
    resetOtherWar();
    nextCampRaid_ = 0;
    campGrace_ = true;
    for (auto& camp : footholds_) {
        camp.active = camp.cut = camp.defendedElsewhere = false;
        camp.guards = 0;
        camp.occupier.clear();
    }
    revealedDisguised_.clear();
}

void LogisticsSim::stepV25(double dt) {
    if (dt <= 0.0) return;
    const double days = dt / 24.0;

    // Mercy recovers gently over time; fear decays slowly if we stop pressing them.
    mercy_ = std::clamp(mercy_ + balance_.mercyGainPerDay * days, 0.0, 1.0);
    for (auto it = fearOfUs_.begin(); it != fearOfUs_.end();) {
        it->second = std::max(0.0, it->second - balance_.fearDecayPerDay * days);
        if (it->second <= kEps) it = fearOfUs_.erase(it);
        else ++it;
    }

    // POW captive-for-prisoner exchange with non-fanatic factions.
    if (balance_.captiveSwapRate > 0.0 && !captives_.empty() && !prisoners_.empty()) {
        const auto& zones = threat_.zones();
        const double mercyMult = std::clamp(0.5 + 0.5 * mercy_, 0.25, 1.0);
        for (auto& pr : prisoners_) {
            if (pr.second < 0.5) continue;
            const int pzi = findZone(pr.first);
            if (pzi < 0 || static_cast<std::size_t>(pzi) >= zones.size()) continue;
            const std::string& fac = zones[static_cast<std::size_t>(pzi)].faction;
            const Doctrine& d = balance_.doctrine(fac);
            if (d.noPrisoners || d.noSurrender || d.infestation > 0.0 || sameId(fac, "gunners")) continue;
            for (auto& cap : captives_) {
                if (cap.count < 1.0 || pr.second < 0.5) break;
                const int czi = findZone(cap.zone);
                if (czi < 0 || static_cast<std::size_t>(czi) >= zones.size()) continue;
                const std::string& who = cap.faction.empty() ? zones[static_cast<std::size_t>(czi)].faction : cap.faction;
                if (!sameId(who, fac)) continue;
                const double swapped = std::min({pr.second, cap.count, balance_.captiveSwapRate * days * mercyMult});
                if (swapped <= kEps) continue;
                pr.second -= swapped;
                cap.count -= swapped;
                returnTroops(swapped);
            }
        }
        prisoners_.erase(std::remove_if(prisoners_.begin(), prisoners_.end(),
                                        [](const auto& p) { return p.second < 0.5; }),
                         prisoners_.end());
        captives_.erase(std::remove_if(captives_.begin(), captives_.end(),
                                       [](const auto& c) { return c.count < 0.5; }),
                        captives_.end());
    }

    // Settler fear of synth soldiers cools down over days.
    if (synthFear_ > 0.0 && balance_.synthFearDecayDays > 0.0)
        synthFear_ = std::max(0.0, synthFear_ - days / balance_.synthFearDecayDays);

    // Commonwealth MinArtillery network: Castle arsenal & outlying batteries.
    if (artillery_) {
        const NodeIndex castleNode = graph_.find(balance_.artilleryNode);
        const bool castleKnownOwned = ownedSettlements_.empty() ||
            (castleNode != kInvalidNode &&
             std::find(ownedSettlements_.begin(), ownedSettlements_.end(), castleNode) != ownedSettlements_.end());
        if (castleNode != kInvalidNode && !isOccupied(castleNode) && castleKnownOwned) {
            if (balance_.arsenalHoursPerShell > 0.0 && arsenalShells_ < balance_.arsenalCap) {
                arsenalProgress_ += dt;
                while (arsenalProgress_ >= balance_.arsenalHoursPerShell && arsenalShells_ < balance_.arsenalCap) {
                    arsenalProgress_ -= balance_.arsenalHoursPerShell;
                    arsenalShells_ = std::min(balance_.arsenalCap, arsenalShells_ + 1.0);
                }
                if (arsenalShells_ >= balance_.arsenalCap) arsenalProgress_ = 0.0;
            }
            for (auto& bat : batteries_) {
                if (!bat.built || sameId(bat.node, balance_.artilleryNode)) continue;
                const NodeIndex dest = graph_.find(bat.node);
                if (dest == kInvalidNode || isOccupied(dest)) continue;
                if (balance_.batterySelfHoursPerShell > 0.0 && bat.shells < balance_.batteryCap)
                    bat.shells = std::min(balance_.batteryCap, bat.shells + dt / balance_.batterySelfHoursPerShell);
                if (bat.shells <= balance_.batteryLowShells && arsenalShells_ >= 1.0) {
                    const bool inFlight = std::any_of(caravans_.begin(), caravans_.end(), [&](const Caravan& c) {
                        return c.ammoRun && c.destination == dest;
                    });
                    if (!inFlight && now_ >= bat.runRetryAt) {
                        auto route = planRoute(balance_.artilleryNode, graph_.node(dest).id, CarrierKind::Brahmin);
                        // escort men from the reserve, sized to the worst road (seen 2026-11-27: shell
                        // runs went with nobody, were raided and sent again at once, one after another)
                        const int escortNeed = route && !route->empty() ? autoConvoyEscort(*route) : 0;
                        const double men = static_cast<double>(std::max(0, escortNeed));
                        if (!route || route->empty()) {
                            bat.runRetryAt = now_ + 1.0;  // planned again in an hour, not every step
                        } else if (escortNeed < 0 || men > autoConvoySpareMen()) {
                            bat.runRetryAt = now_ + balance_.autoConvoyRetryHours;
                        } else {
                            const double need = std::ceil(balance_.batteryCap - bat.shells);
                            const double sendShells = std::min(std::floor(arsenalShells_), std::max(1.0, need));
                            if (sendShells >= 1.0) {
                                arsenalShells_ = std::max(0.0, arsenalShells_ - sendShells);
                                Caravan c;
                                c.id = nextCaravanId_++;
                                c.label = "artillery shells";
                                c.origin = castleNode;
                                c.destination = dest;
                                c.route = std::move(*route);
                                c.carrier = CarrierKind::Brahmin;
                                c.carrierCount = 1;
                                c.morale = 70.0;
                                if (men >= 1.0) {
                                    EscortSpec spec;
                                    spec.minutemen = men;
                                    spec.progressBonus = recruitBonus_;
                                    c.escortTroops = men;
                                    manpower_ -= men;
                                    c.morale = escortMorale(balance_, spec);
                                    c.escortPower = escortPower(balance_, spec) * moraleFactor(c.morale);
                                }
                                c.departedAt = now_;
                                c.ammoRun = true;
                                c.ammoShells = sendShells;
                                caravans_.push_back(std::move(c));
                            }
                        }
                    }
                }
            }
        } else if (castleNode != kInvalidNode && isOccupied(castleNode)) {
            if (balance_.enemyCastleHoursPerShell > 0.0 && enemyCastleShells_ < balance_.enemyCastleCap) {
                enemyCastleProgress_ += dt;
                while (enemyCastleProgress_ >= balance_.enemyCastleHoursPerShell &&
                       enemyCastleShells_ < balance_.enemyCastleCap) {
                    enemyCastleProgress_ -= balance_.enemyCastleHoursPerShell;
                    enemyCastleShells_ = std::min(balance_.enemyCastleCap, enemyCastleShells_ + 1.0);
                }
                if (enemyCastleShells_ >= balance_.enemyCastleCap) enemyCastleProgress_ = 0.0;
            }
        }
    }
}

void LogisticsSim::saveV25(ByteWriter& w) const {
    w.f64(mercy_);
    w.u32(static_cast<std::uint32_t>(fearOfUs_.size()));
    for (const auto& [f, v] : fearOfUs_) {
        w.str(f);
        w.f64(v);
    }

    w.u32(static_cast<std::uint32_t>(batteries_.size()));
    for (const auto& bat : batteries_) {
        w.str(bat.node);
        w.u8(bat.built ? 1 : 0);
        w.f64(bat.shells);
        w.f64(bat.nextReadyAt);
    }
    w.f64(arsenalShells_);
    w.f64(arsenalProgress_);
    w.f64(enemyCastleShells_);
    w.f64(enemyCastleProgress_);
    w.f64(enemyCastleReadyAt_);

    w.f64(nextSynthTeleportAt_);
    w.f64(synthFear_);
    w.u32(static_cast<std::uint32_t>(synthCounter_.size()));
    for (const auto& [f, v] : synthCounter_) {
        w.str(f);
        w.f64(v);
    }

    w.u32(static_cast<std::uint32_t>(raidCooldownUntil_.size()));
    for (const auto& [z, t] : raidCooldownUntil_) {
        w.str(z);
        w.f64(t);
    }

    w.u32(0);  // v25 known sites, superseded by v45
    w.u32(static_cast<std::uint32_t>(revealedDisguised_.size()));
    for (const auto& s : revealedDisguised_) w.str(s);

    std::uint32_t ammoRuns = 0;
    for (const auto& c : caravans_) ammoRuns += c.ammoRun ? 1u : 0u;
    w.u32(ammoRuns);
    for (const auto& c : caravans_) {
        if (!c.ammoRun) continue;
        w.u32(c.id);
        w.f64(c.ammoShells);
    }

    w.u32(static_cast<std::uint32_t>(battles_.size()));
    for (const auto& b : battles_) {
        w.u32(b.id);
        w.u8(b.enemyNoRout ? 1 : 0);
        w.u8(b.teleported ? 1 : 0);
    }

    std::uint32_t capturedCount = 0;
    for (const auto& s : roster_) capturedCount += !s.capturedIn.empty() ? 1u : 0u;
    w.u32(capturedCount);
    for (const auto& s : roster_) {
        if (s.capturedIn.empty()) continue;
        w.u32(s.id);
        w.str(s.capturedIn);
    }
}

bool LogisticsSim::loadV25(ByteReader& r) {
    if (!r.f64(mercy_)) return false;
    mercy_ = std::clamp(mercy_, 0.0, 1.0);

    std::uint32_t n = 0;
    if (!r.count(n, 256)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string f;
        double v = 0.0;
        if (!r.str(f, 256) || !r.f64(v)) return false;
        if (v > 0.0) entryFactionMap(fearOfUs_, f) = std::clamp(v, 0.0, 1.0);
    }

    if (!r.count(n, 512)) return false;
    batteries_.clear();
    batteries_.reserve(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        ArtilleryBattery bat;
        std::uint8_t built = 0;
        if (!r.str(bat.node, 256) || !r.u8(built) || !r.f64(bat.shells) || !r.f64(bat.nextReadyAt)) return false;
        bat.built = built != 0;
        bat.shells = std::max(0.0, bat.shells);
        batteries_.push_back(std::move(bat));
    }

    if (!r.f64(arsenalShells_) || !r.f64(arsenalProgress_) || !r.f64(enemyCastleShells_) ||
        !r.f64(enemyCastleProgress_) || !r.f64(enemyCastleReadyAt_))
        return false;
    arsenalShells_ = std::max(0.0, arsenalShells_);
    arsenalProgress_ = std::max(0.0, arsenalProgress_);
    enemyCastleShells_ = std::max(0.0, enemyCastleShells_);
    enemyCastleProgress_ = std::max(0.0, enemyCastleProgress_);

    if (!r.f64(nextSynthTeleportAt_) || !r.f64(synthFear_)) return false;
    synthFear_ = std::clamp(synthFear_, 0.0, 1.0);

    if (!r.count(n, 256)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string f;
        double v = 0.0;
        if (!r.str(f, 256) || !r.f64(v)) return false;
        if (v > 0.0) entryFactionMap(synthCounter_, f) = std::clamp(v, 0.0, 1.0);
    }

    if (!r.count(n, 1024)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string z;
        double t = 0.0;
        if (!r.str(z, 256) || !r.f64(t)) return false;
        if (t > now_) entryFactionMap(raidCooldownUntil_, z) = t;
    }

    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string s;
        if (!r.str(s, 256)) return false;
        if (!s.empty()) rememberPlace(idKey(s), KnowledgeLevel::Found, "Pip-Boy map", {}, 0.0, true);
    }

    if (!r.count(n, 2048)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string s;
        if (!r.str(s, 256)) return false;
        revealedDisguised_.insert(std::move(s));
    }

    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        double shells = 0.0;
        if (!r.u32(id) || !r.f64(shells)) return false;
        for (auto& c : caravans_) {
            if (c.id == id) {
                c.ammoRun = true;
                c.ammoShells = std::max(0.0, shells);
                break;
            }
        }
    }

    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        std::uint8_t noRout = 0, tele = 0;
        if (!r.u32(id) || !r.u8(noRout) || !r.u8(tele)) return false;
        for (auto& b : battles_) {
            if (b.id == id) {
                b.enemyNoRout = noRout != 0;
                b.teleported = tele != 0;
                break;
            }
        }
    }

    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        std::string z;
        if (!r.u32(id) || !r.str(z, 256)) return false;
        for (auto& s : roster_) {
            if (s.id == id) {
                s.capturedIn = std::move(z);
                break;
            }
        }
    }

    return true;
}

// v26: places the game calls cleared whose people were seen back outdoors (by id).
void LogisticsSim::saveV26(ByteWriter& w) const {
    std::uint32_t back = 0;
    for (const auto& s : sites_) back += s.peopleBack ? 1u : 0u;
    w.u32(back);
    for (const auto& s : sites_)
        if (s.peopleBack) w.str(s.id);
    // battles: those of the enemy inside their place
    w.u32(static_cast<std::uint32_t>(battles_.size()));
    for (const auto& b : battles_) {
        w.u32(b.id);
        w.f64(b.enemyInside);
    }
}

bool LogisticsSim::loadV26(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        if (!r.str(id, 256)) return false;
        for (auto& s : sites_)
            if (sameId(s.id, id)) s.peopleBack = true;
    }
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        double inside = 0.0;
        if (!r.u32(id) || !r.f64(inside)) return false;
        for (auto& b : battles_)
            if (b.id == id) b.enemyInside = std::clamp(inside, 0.0, b.enemy);
    }
    return true;
}

// v27: the game's people inside a place that the inside of an assault stands for.
void LogisticsSim::saveV27(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(battles_.size()));
    for (const auto& b : battles_) {
        w.u32(b.id);
        w.f64(b.insideHeads);
        w.f64(b.insideWeight);
        w.f64(b.insideStartHeads);
    }
}

// v28: what was inside when each battle began.
void LogisticsSim::saveV28(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(battles_.size()));
    for (const auto& b : battles_) {
        w.u32(b.id);
        w.f64(b.insideOriginal);
    }
}

bool LogisticsSim::loadV28(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        double original = 0.0;
        if (!r.u32(id) || !r.f64(original)) return false;
        for (auto& b : battles_)
            if (b.id == id) b.insideOriginal = std::max(0.0, original);
    }
    return true;
}

bool LogisticsSim::loadV27(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        double heads = -1.0, weight = 0.0, start = 0.0;
        if (!r.u32(id) || !r.f64(heads) || !r.f64(weight) || !r.f64(start)) return false;
        for (auto& b : battles_) {
            if (b.id != id) continue;
            b.insideHeads = heads;
            b.insideWeight = std::max(0.0, weight);
            b.insideStartHeads = std::max(0.0, start);
        }
    }
    return true;
}

}  // namespace dplc
