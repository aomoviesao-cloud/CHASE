// Relief armies, feints, quartermaster:
// an enemy sends help to a battle we drag on, organized enemies feint
// at one place and strike another, and a quartermaster runs supplies to the arsenal so
// the General does not have to. Saved as version 19 (saveV19 / loadV19, appended).

#include <algorithm>
#include <cmath>

#include "dplc/battle.hpp"
#include "dplc/sim.hpp"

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
    double share = 0.0;
    for (const auto& r : reliefs_)
        if (r.fromZone == zone) share += r.share;
    return std::clamp(share, 0.0, 0.9);
}

void LogisticsSim::stepRelief(double dt) {
    auto& zones = threat_.zones();
    for (auto& b : battles_) {
        // By the hours it has gone on, 3D hours too (seen 2026-11-22: a fight the player
        // was in never got relief, its rounds wait meanwhile); dug in, they call at once.
        const bool attacked = b.kind == BattleKind::Assault || b.kind == BattleKind::Raid || b.kind == BattleKind::PostAssault;
        const int after = attacked && b.enemyPlan == static_cast<std::uint8_t>(DefensePlan::Hold) ? 1 : balance_.reliefAfterRounds;
        if (b.outcome != BattleOutcome::Ongoing || !reliefKind(b.kind) || std::max(b.round, b.hours) < after) continue;
        const Doctrine& d = balance_.doctrine(b.faction);
        if (d.relief <= 0.0) continue;
        int sent = 0;
        for (const auto& r : reliefs_) sent += r.battle == b.id ? 1 : 0;
        if (sent >= balance_.reliefMax || cutOff(b.zone) || !rng_.chance(Rng::hazard(d.relief, dt))) continue;  // war5.cpp: no way in
        // The nearest other sector of theirs in reach that can still spare men.
        int from = -1;
        double fromDist = 0.0;
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& z = zones[i];
            const int zi = static_cast<int>(i);
            if (zi == b.zone || z.playerHeld || z.skipped || z.activity <= 0.0 || !sameId(z.faction, b.faction)) continue;
            if (zoneInBattle(zi) || reliefAway(zi) >= 0.5 || cutOff(zi)) continue;
            const double dist = distance(z.center, b.pos);
            if (dist > balance_.reliefRange * std::max(0.1, d.reliefRangeMult)) continue;  // radio, vertibirds, the relay
            if (from < 0 || dist < fromDist) {
                from = zi;
                fromDist = dist;
            }
        }
        if (from < 0) continue;
        const auto& z = zones[static_cast<std::size_t>(from)];
        const double share = balance_.reliefShare * d.reliefShareMult;
        const double men = enemyTroops(z.strength * z.modifier * z.activity * (1.0 - z.suppression) *
                                       balance_.attackPerStrength * d.attackMult) *
                           share * (1.0 - reliefAway(from));
        if (men < 1.0) continue;
        ReliefArmy r;
        r.battle = b.id;
        r.fromZone = from;
        r.troops = std::floor(men);
        r.share = share;
        // The Brotherhood by vertibird (fast), the Institute's synths by relay (at once),
        // the rest on foot.
        r.arrive = d.reliefTeleport
                       ? now_ + 0.1
                       : now_ + std::max(0.25, fromDist / (balance_.reliefSpeed * std::max(0.1, d.reliefSpeedMult)));
        // Seen on the way: a manned post or foothold of ours near their road out, or recon on them.
        for (const auto& cp : threat_.checkpoints())
            if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, z.center) <= 10000.0)
                r.seen = true;
        r.seen = r.seen || intelOn(from) || footholdNear(z.center, 10000.0);
        if (d.reliefTeleport) r.seen = false;  // nobody sees the relay coming
        reliefs_.push_back(r);
        if (r.seen) {
            SimEvent e;
            e.type = EventType::EnemyRelief;
            e.time = now_;
            e.pos = z.center;
            e.zone = from;
            e.faction = b.faction;
            e.battle = b.id;
            e.ours = r.troops;
            e.holdHours = r.arrive - now_;
            e.note = d.reliefSpeedMult > 1.5
                         ? "Scouts: vertibirds over " + zoneName(from) + ", " +
                               std::to_string(static_cast<int>(r.troops)) + " " + b.faction + " coming."
                         : "Scouts: " + std::to_string(static_cast<int>(r.troops)) + " " + b.faction + " leave " +
                               zoneName(from) + " to relieve the battle.";
            emit(std::move(e));
        }
    }
    // Arrivals.
    for (auto& r : reliefs_) {
        if (r.arrived || r.arrive > now_) continue;
        r.arrived = true;
        for (auto& b : battles_) {
            if (b.id != r.battle || b.outcome != BattleOutcome::Ongoing) continue;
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
            e.note = std::to_string(static_cast<int>(r.troops)) + " " + b.faction + " from " + zoneName(r.fromZone) +
                     " reach battle #" + std::to_string(b.id) + ".";
            emit(std::move(e));
        }
    }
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
    if (feintsOff_) return 1.0;  // the real strike itself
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
        (d.aerialRecon && rng_.chance(balance_.aerialReconChance)))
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
            if (!z.playerHeld || z.skipped || z.underAttack || zoneInBattle(realKey)) continue;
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
            if (!s || s->occupied || s->underAttack || settlementInBattle(node)) continue;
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
    if (!defendingKind(b.kind)) return;
    const int key = b.kind == BattleKind::SettlementDefense ? kSettlementKey + static_cast<int>(b.node) : b.zone;
    if (feintAt(key) == 0) return;
    // A feint: a few men who shoot for a while and fall back.
    b.enemyMorale = std::min(b.enemyMorale, 20.0);
}

void LogisticsSim::battleEndedV19(const Battle& b) {
    reliefs_.erase(std::remove_if(reliefs_.begin(), reliefs_.end(),
                                  [&](const ReliefArmy& r) { return r.battle == b.id; }),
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
    if (now_ < due) return out;
    struct Option { NodeIndex node; double cost; };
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
        options.push_back({n, route->cost});
    }
    if (options.empty()) return out;  // avoid burning cooldown when no connected safe settlement exists
    std::sort(options.begin(), options.end(), [](const Option& a, const Option& b) { return a.cost < b.cost; });
    for (const auto& o : options)
        out.push_back(graph_.node(o.node).id);
    nextSupplyRun_ = now_ + balance_.supplyRunHours;
    return out;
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
