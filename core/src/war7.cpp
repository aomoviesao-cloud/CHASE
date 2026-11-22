// Armies in the field on the War Map (save v32): an army on the march holds the ground
// round it, its size by its men, and a supply line back along the road it came by, cut
// where the other side's people stand; beaten armies walk home and their ground shrinks
// back with them. Theirs too: an attack we have word of, relief on its way, the beaten
// going home. stepProvinces paints it; the cells left behind creep back.

#include <algorithm>
#include <cmath>

#include "dplc/sim.hpp"

namespace dplc {

namespace {
constexpr std::int16_t kNoArmy = -9999;
constexpr std::int16_t kGap = -9998;

Vec2 alongPath(const std::vector<Vec2>& way, double t) {
    if (way.empty()) return {};
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < way.size(); ++i) total += distance(way[i], way[i + 1]);
    double left = std::clamp(t, 0.0, 1.0) * total;
    for (std::size_t i = 0; i + 1 < way.size(); ++i) {
        const double d = distance(way[i], way[i + 1]);
        if (left <= d && d > 0.0) return lerp(way[i], way[i + 1], left / d);
        left -= d;
    }
    return way.back();
}

// The part of a path from its start to a share t of its length.
std::vector<Vec2> pathUpTo(const std::vector<Vec2>& way, double t) {
    std::vector<Vec2> out;
    if (way.empty()) return out;
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < way.size(); ++i) total += distance(way[i], way[i + 1]);
    double left = std::clamp(t, 0.0, 1.0) * total;
    out.push_back(way[0]);
    for (std::size_t i = 0; i + 1 < way.size(); ++i) {
        const double d = distance(way[i], way[i + 1]);
        if (left <= d) {
            out.push_back(d > 0.0 ? lerp(way[i], way[i + 1], left / d) : way[i]);
            return out;
        }
        left -= d;
        out.push_back(way[i + 1]);
    }
    return out;
}
}  // namespace

double LogisticsSim::armyReach(double men) const {
    return std::clamp(balance_.armyReach * std::sqrt(std::max(0.0, men)), balance_.armyReachMin, balance_.armyReachMax);
}

std::vector<LogisticsSim::MapArmy> LogisticsSim::mapArmies() const {
    std::vector<MapArmy> out;
    const auto& zones = threat_.zones();
    const std::size_t nodes = graph_.nodeCount();
    auto zoneOk = [&](int z) { return z >= 0 && static_cast<std::size_t>(z) < zones.size(); };
    auto roadPath = [&](Vec2 from, Vec2 to) {
        std::vector<Vec2> path{from};
        const NodeIndex a = graph_.nearestNode(from), b = graph_.nearestNode(to);
        if (a != kInvalidNode && b != kInvalidNode && a != b) {
            const auto r = planRoute(graph_.node(a).id, graph_.node(b).id, CarrierKind::Brahmin);
            if (r && !r->empty()) {
                path.push_back(graph_.node(a).pos);
                for (const auto& s : r->steps) path.push_back(graph_.node(s.to).pos);
            }
        }
        path.push_back(to);
        return path;
    };
    auto cutAt = [&](int owner, Vec2 p) { return lineCutAt(owner, p); };
    auto lineCut = [&](MapArmy& a) {
        const double reach = armyReach(a.men);
        const double step = 600.0;
        for (std::size_t i = 0; i + 1 < a.trail.size() && !a.cut; ++i) {
            const double d = distance(a.trail[i], a.trail[i + 1]);
            const int parts = std::max(1, static_cast<int>(d / step));
            for (int k = 0; k <= parts && !a.cut; ++k) {
                const Vec2 p = lerp(a.trail[i], a.trail[i + 1], static_cast<double>(k) / parts);
                if (distance(p, a.pos) <= reach || distance(p, a.trail.front()) <= balance_.corridorReach * 2.0) continue;
                a.cut = cutAt(a.owner, p);
            }
        }
    };
    // ours on the march
    for (const auto& c : caravans_) {
        if (!c.march) continue;
        MapArmy a;
        a.owner = 0;
        a.men = c.escortTroops + c.escortSynths;
        a.pos = caravanPos(c);
        a.caravan = c.id;
        if (c.origin < nodes) a.trail.push_back(graph_.node(c.origin).pos);
        for (std::size_t i = 0; i < c.stepIndex && i < c.route.steps.size(); ++i)
            if (c.route.steps[i].to < nodes) a.trail.push_back(graph_.node(c.route.steps[i].to).pos);
        a.trail.push_back(a.pos);
        lineCut(a);
        out.push_back(std::move(a));
    }
    // theirs: an attack on a sector or settlement of ours we have word of, coming along
    // the road from their nearest sector; relief on its way to a battle (seen)
    auto nearestTheirs = [&](const std::string& faction, Vec2 to) {
        int from = -1;
        for (std::size_t k = 0; k < zones.size(); ++k) {
            const auto& o = zones[k];
            if (o.playerHeld || o.skipped || o.vacant || o.activity <= 0.0 || !sameId(o.faction, faction)) continue;
            if (from < 0 || distance(o.center, to) < distance(zones[static_cast<std::size_t>(from)].center, to))
                from = static_cast<int>(k);
        }
        return from;
    };
    auto coming = [&](int from, Vec2 to, GameHours deadline, double hold, double men) {
        if (!zoneOk(from) || hold <= 0.0) return;
        const auto path = roadPath(zones[static_cast<std::size_t>(from)].center, to);
        const double t = std::clamp(1.0 - (deadline - now_) / hold, 0.0, 1.0);
        MapArmy a;
        a.owner = 1 + from;
        a.men = men;
        a.pos = alongPath(path, t);
        a.trail = pathUpTo(path, t);
        lineCut(a);
        out.push_back(std::move(a));
    };
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || !z.underAttack || z.warnAt > 0.0 || zoneInBattle(static_cast<int>(i))) continue;
        coming(nearestTheirs(z.faction, z.center), z.center, z.attackDeadline, balance_.zoneHoldHours, enemyTroops(z.attackPower));
    }
    for (const auto& s : settlements_) {
        if (!s.underAttack || s.warnAt > 0.0 || s.node >= nodes || settlementInBattle(s.node)) continue;
        const int from = zoneOk(s.attackerZone) ? s.attackerZone : nearestTheirs(s.attacker, graph_.node(s.node).pos);
        coming(from, graph_.node(s.node).pos, s.attackDeadline, balance_.zoneHoldHours, enemyTroops(s.attackPower));
    }
    for (const auto& r : reliefs_) {
        if (r.arrived || !r.seen || !zoneOk(r.fromZone)) continue;
        const Battle* b = battle(r.battle);
        if (!b) continue;
        const Vec2 home = zones[static_cast<std::size_t>(r.fromZone)].center;
        const double hours = distance(home, b->pos) / std::max(1.0, balance_.reliefSpeed);
        coming(r.fromZone, b->pos, r.arrive, std::max(0.25, hours), r.troops);
    }
    // the beaten going home: no line, the ground goes with them
    for (const auto& r : retreats_) {
        MapArmy a;
        a.owner = r.owner;
        a.men = r.men + r.synths;
        const double span = std::max(1e-6, r.arrive - r.leave);
        a.pos = lerp(r.from, r.to, std::clamp((now_ - r.leave) / span, 0.0, 1.0));
        a.home = true;
        out.push_back(std::move(a));
    }
    return out;
}

bool LogisticsSim::lineCutAt(int owner, Vec2 p) const {
    if (owner == 0) return placeDangerAt(p) >= 2;
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() && distance(graph_.node(cp.node).pos, p) <= balance_.postReach)
            return true;
    for (const auto& z : threat_.zones())
        if (z.playerHeld && !z.skipped && z.garrison >= balance_.corridorCut * 2.0 && distance(z.center, p) <= z.radius * 0.6)
            return true;
    return false;
}

bool LogisticsSim::marchCut(CaravanId id) const {
    for (const auto& a : mapArmies())
        if (a.caravan == id) return a.cut;
    return false;
}

std::vector<std::int16_t> LogisticsSim::armyGround() const {
    const int side = provinceSide_;
    std::vector<std::int16_t> out;
    if (side <= 0) return out;
    out.assign(static_cast<std::size_t>(side * side), kNoArmy);
    const double cw = (provinceMax_.x - provinceMin_.x) / side, ch = (provinceMax_.y - provinceMin_.y) / side;
    if (cw <= 0.0 || ch <= 0.0) return out;
    auto paint = [&](Vec2 p, double r, std::int16_t who, bool overArmy = true) {
        const int x0 = std::max(0, static_cast<int>((p.x - r - provinceMin_.x) / cw));
        const int x1 = std::min(side - 1, static_cast<int>((p.x + r - provinceMin_.x) / cw));
        const int y0 = std::max(0, static_cast<int>((p.y - r - provinceMin_.y) / ch));
        const int y1 = std::min(side - 1, static_cast<int>((p.y + r - provinceMin_.y) / ch));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const Vec2 c{provinceMin_.x + (x + 0.5) * cw, provinceMin_.y + (y + 0.5) * ch};
                auto& cell = out[static_cast<std::size_t>(y * side + x)];
                if (distance(c, p) <= r && (overArmy || cell == kNoArmy)) cell = who;
            }
    };
    const auto armies = mapArmies();
    // theirs first, ours over them: where both stand the player sees his own men
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& a : armies) {
            if ((a.owner == 0) != (pass == 1)) continue;
            const auto who = static_cast<std::int16_t>(a.owner);
            // the supply line, with gaps where it is cut (the people there hold it)
            const double step = std::max(1.0, std::min(cw, ch) * 0.5);
            const double reach = armyReach(a.men);
            std::vector<Vec2> gaps;
            for (std::size_t i = 0; i + 1 < a.trail.size(); ++i) {
                const double d = distance(a.trail[i], a.trail[i + 1]);
                const int parts = std::max(1, static_cast<int>(d / step));
                for (int k = 0; k <= parts; ++k) {
                    const Vec2 p = lerp(a.trail[i], a.trail[i + 1], static_cast<double>(k) / parts);
                    if (distance(p, a.pos) > reach && lineCutAt(a.owner, p)) gaps.push_back(p);
                    else paint(p, balance_.corridorReach, who);
                }
            }
            paint(a.pos, reach, who);
            for (const Vec2& p : gaps) paint(p, balance_.corridorReach * 1.5, kGap, false);
        }
    return out;
}

// ---------------------------------------------------------------- going home

void LogisticsSim::retreatOurs(Vec2 at, double men, double synths) {
    men = std::max(0.0, men);
    synths = std::max(0.0, synths);
    if (men + synths <= 0.0) return;
    // home: the nearest settlement of ours not occupied, else a sector we hold
    Vec2 home = at;
    double best = -1.0;
    for (const NodeIndex n : ownedSettlements_)
        if (n < graph_.nodeCount() && !isOccupied(n) && (best < 0.0 || distance(graph_.node(n).pos, at) < best)) {
            best = distance(graph_.node(n).pos, at);
            home = graph_.node(n).pos;
        }
    for (const auto& z : threat_.zones())
        if (z.playerHeld && !z.skipped && (best < 0.0 || distance(z.center, at) < best)) {
            best = distance(z.center, at);
            home = z.center;
        }
    const double hours = best < 0.0 ? 0.0 : best / std::max(100.0, balance_.retreatSpeed);
    if (hours < 0.25) {  // home at once
        returnTroops(men);
        returnSynths(synths);
        return;
    }
    retreats_.push_back({0, men, synths, at, home, now_, now_ + hours});
}

void LogisticsSim::retreatTheirs(int owner, Vec2 at, double men, Vec2 home) {
    if (owner <= 0 || men < 1.0) return;
    const double hours = distance(at, home) / std::max(100.0, balance_.retreatSpeed);
    if (hours < 0.25) return;
    retreats_.push_back({owner, men, 0.0, at, home, now_, now_ + hours});
}

void LogisticsSim::stepRetreats() {
    for (std::size_t i = 0; i < retreats_.size();) {
        if (retreats_[i].arrive > now_) {
            ++i;
            continue;
        }
        if (retreats_[i].owner == 0) {
            returnTroops(retreats_[i].men);
            returnSynths(retreats_[i].synths);
        }
        retreats_.erase(retreats_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

// ---------------------------------------------------------------- save v32

void LogisticsSim::saveV32(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(retreats_.size()));
    for (const auto& r : retreats_) {
        w.u32(static_cast<std::uint32_t>(r.owner));
        w.f64(r.men);
        w.f64(r.synths);
        w.f64(r.from.x);
        w.f64(r.from.y);
        w.f64(r.to.x);
        w.f64(r.to.y);
        w.f64(r.leave);
        w.f64(r.arrive);
    }
}

bool LogisticsSim::loadV32(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    retreats_.clear();
    for (std::uint32_t i = 0; i < n; ++i) {
        Retreat t;
        std::uint32_t owner = 0;
        if (!r.u32(owner) || !r.f64(t.men) || !r.f64(t.synths) || !r.f64(t.from.x) || !r.f64(t.from.y) ||
            !r.f64(t.to.x) || !r.f64(t.to.y) || !r.f64(t.leave) || !r.f64(t.arrive))
            return false;
        t.owner = static_cast<int>(std::min<std::uint32_t>(owner, 30000));
        retreats_.push_back(t);
    }
    return true;
}

}  // namespace dplc
