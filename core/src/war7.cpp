// Armies in the field on the War Map (save v32): an army on the march holds the ground
// round it, its size by its men, and a supply line back along the road it came by, cut
// where the other side's people stand; beaten armies walk home and their ground shrinks
// back with them. Theirs too: an attack we have word of, relief on its way, the beaten
// going home. stepProvinces paints it; the cells left behind creep back.

#include <algorithm>
#include <cmath>

#include "ground_travel.hpp"

namespace dplc {

namespace {
constexpr std::int16_t kNoArmy = -9999;
constexpr std::int16_t kGap = -9998;
}  // namespace

Vec2 roadProgress(const std::vector<Vec2>& way, double t) {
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

std::vector<Vec2> groundRoadPath(const LogisticsSim& sim, const RoadGraph& graph, Vec2 from, Vec2 to) {
    const NodeIndex a = graph.nearestNode(from), b = graph.nearestNode(to);
    if (a == kInvalidNode || b == kInvalidNode) return {};
    if (a == b) return {graph.node(a).pos};
    const auto route = sim.planRoute(graph.node(a).id, graph.node(b).id, CarrierKind::Brahmin);
    if (!route) return {};
    // the roads as one line, corners cut where a road doubles back from its node (joinRoadLegs)
    std::vector<std::vector<RoadPoint>> legs;
    for (const auto& step : route->steps) legs.push_back(graph.remainingPath(step.edge, step.from, 0.0));
    std::vector<Vec2> path;
    for (const auto& p : joinRoadLegs(legs))
        if (path.empty() || distance(path.back(), p.pos) > 0.001) path.push_back(p.pos);
    return path;
}

namespace {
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
    auto lineCut = [&](MapArmy& a) {
        for (const auto& s : lineSamples(a))
            if (s.second) a.cut = true;
    };
    // ours on the march
    for (const auto& c : caravans_) {
        if (!c.march) continue;
        MapArmy a;
        a.owner = 0;
        a.men = c.escortTroops + c.escortSynths;
        a.pos = caravanPos(c);
        a.caravan = c.id;
        auto append = [&](Vec2 p) {
            if (a.trail.empty() || distance(a.trail.back(), p) > 0.001) a.trail.push_back(p);
        };
        for (std::size_t i = 0; i < c.stepIndex && i < c.route.steps.size(); ++i) {
            const auto& step = c.route.steps[i];
            for (const auto& p : graph_.remainingPath(step.edge, step.from, 0.0)) append(p.pos);
        }
        if (c.stepIndex < c.route.steps.size()) {
            const auto& step = c.route.steps[c.stepIndex];
            const auto& edge = graph_.edge(step.edge);
            if (!edge.blocked) {
                const auto walked = graph_.remainingPath(step.edge, step.to, 1.0 - c.progress / edge.length);
                for (auto it = walked.rbegin(); it != walked.rend(); ++it) append(it->pos);
            }
        }
        if (a.trail.empty()) append(a.pos);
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
            if ((from < 0 || distance(o.center, to) < distance(zones[static_cast<std::size_t>(from)].center, to)) &&
                !groundRoadPath(*this, graph_, o.center, to).empty())
                from = static_cast<int>(k);
        }
        return from;
    };
    auto coming = [&](int from, const std::vector<Vec2>& path, GameHours deadline, double hold, double men) {
        if (!zoneOk(from) || hold <= 0.0) return;
        if (path.empty()) return;
        const double t = std::clamp(1.0 - (deadline - now_) / hold, 0.0, 1.0);
        MapArmy a;
        a.owner = 1 + from;
        a.men = men;
        a.pos = roadProgress(path, t);
        a.trail = pathUpTo(path, t);
        lineCut(a);
        out.push_back(std::move(a));
    };
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || !z.underAttack || z.warnAt > 0.0 || zoneInBattle(static_cast<int>(i))) continue;
        const int from = nearestTheirs(z.faction, z.center);
        if (zoneOk(from)) coming(from, groundRoadPath(*this, graph_, zones[from].center, z.center), z.attackDeadline, balance_.zoneHoldHours, enemyTroops(z.attackPower));
    }
    for (const auto& s : settlements_) {
        if (!s.underAttack || s.warnAt > 0.0 || s.node >= nodes || settlementInBattle(s.node)) continue;
        const int from = zoneOk(s.attackerZone) ? s.attackerZone : nearestTheirs(s.attacker, graph_.node(s.node).pos);
        if (zoneOk(from)) coming(from, groundRoadPath(*this, graph_, zones[from].center, graph_.node(s.node).pos), s.attackDeadline, balance_.zoneHoldHours, enemyTroops(s.attackPower));
    }
    for (const auto& r : reliefs_) {
        if (r.arrived || !r.seen || !zoneOk(r.fromZone)) continue;
        if (!battle(r.battle)) continue;
        const auto path = r.airOrRelay ? std::vector<Vec2>{r.fromPos, r.toPos} : groundRoadPath(*this, graph_, r.fromPos, r.toPos);
        coming(r.fromZone, path, r.arrive, std::max(0.25, r.arrive - r.departedAt), r.troops);
    }
    // the beaten going home: no line, the ground goes with them
    for (const auto& r : retreats_) {
        MapArmy a;
        a.owner = r.owner;
        a.men = r.men + r.synths;
        const double span = std::max(1e-6, r.arrive - r.leave);
        const auto path = groundRoadPath(*this, graph_, r.from, r.to);
        a.pos = path.empty() ? r.from : roadProgress(path, (now_ - r.leave) / span);
        a.home = true;
        out.push_back(std::move(a));
    }
    return out;
}

// Points along an army's supply line, each with whether the line is cut there: only where
// the other side holds a stretch of at least corridorCutRun of it (seen 2026-11-22: one
// raider by the road cut every line through downtown Boston), not round the army itself
// or where it set out.
std::vector<std::pair<Vec2, bool>> LogisticsSim::lineSamples(const MapArmy& a) const {
    std::vector<std::pair<Vec2, bool>> out;
    const double reach = armyReach(a.men);
    const double step = 300.0;
    for (std::size_t i = 0; i + 1 < a.trail.size(); ++i) {
        const double d = distance(a.trail[i], a.trail[i + 1]);
        const int parts = std::max(1, static_cast<int>(d / step));
        for (int k = (i == 0 ? 0 : 1); k <= parts; ++k) {
            const Vec2 p = lerp(a.trail[i], a.trail[i + 1], static_cast<double>(k) / parts);
            const bool free = distance(p, a.pos) <= reach || distance(p, a.trail.front()) <= balance_.corridorReach * 2.0;
            out.emplace_back(p, !free && lineCutAt(a.owner, p));
        }
    }
    // keep only runs long enough
    for (std::size_t i = 0; i < out.size();) {
        if (!out[i].second) {
            ++i;
            continue;
        }
        std::size_t j = i;
        double len = 0.0;
        while (j + 1 < out.size() && out[j + 1].second) {
            len += distance(out[j].first, out[j + 1].first);
            ++j;
        }
        if (len < balance_.corridorCutRun)
            for (std::size_t k = i; k <= j; ++k) out[k].second = false;
        i = j + 1;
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
            const double reach = armyReach(a.men);
            std::vector<Vec2> gaps;
            for (const auto& [p, cut] : lineSamples(a)) {
                if (cut) gaps.push_back(p);
                else paint(p, balance_.corridorReach, who);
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
        } else if (playerOutdoors_ && distance(playerSpot_, retreats_[i].to) <= balance_.knowledgeFollowReach) {
            learnSector(retreats_[i].owner - 1, KnowledgeLevel::Found, "Followed retreating troops");
        }
        retreats_.erase(retreats_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

// ---------------------------------------------------------------- where leaders are (v33)

void LogisticsSim::setBossAt(std::uint32_t boss, Vec2 pos) {
    bool found = false;
    for (auto& b : bossAt_)
        if (b.first == boss) {
            b.second = pos;
            found = true;
        }
    if (!found) bossAt_.emplace_back(boss, pos);
    refreshAway();
}

void LogisticsSim::clearBossAt(std::uint32_t boss) {
    std::erase_if(bossAt_, [&](const auto& b) { return b.first == boss; });
    refreshAway();
}

void LogisticsSim::refreshAway() {
    bool changed = false;
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        const bool away = siteAway(s);
        changed |= sites_[s].away != away;
        sites_[s].away = away;
    }
    if (changed) markProvincesStale();
}

std::vector<std::uint32_t> LogisticsSim::sharedBosses() const {
    std::vector<std::pair<std::uint32_t, int>> count;
    for (const auto& s : sites_) {
        if (s.skipped) continue;
        for (const auto id : s.boss) {
            auto it = std::find_if(count.begin(), count.end(), [&](const auto& c) { return c.first == id; });
            if (it == count.end()) count.emplace_back(id, 1);
            else ++it->second;
        }
    }
    std::vector<std::uint32_t> out;
    for (const auto& c : count)
        if (c.second > 1) out.push_back(c.first);
    return out;
}

bool LogisticsSim::siteAway(std::size_t si) const {
    if (si >= sites_.size()) return false;
    const Site& site = sites_[si];
    for (const auto id : site.boss) {
        const auto at = std::find_if(bossAt_.begin(), bossAt_.end(), [&](const auto& b) { return b.first == id; });
        if (at == bossAt_.end()) continue;
        // another place of the same leader nearer to where he is: he is there, not here
        const double here = distance(site.pos, at->second);
        for (std::size_t o = 0; o < sites_.size(); ++o) {
            if (o == si || sites_[o].skipped) continue;
            if (std::find(sites_[o].boss.begin(), sites_[o].boss.end(), id) == sites_[o].boss.end()) continue;
            if (distance(sites_[o].pos, at->second) + 1.0 < here) return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- save v33

void LogisticsSim::saveV33(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(spyJobs_.size()));
    for (const auto& j : spyJobs_) w.f64(j.arriveAt);
    w.u32(static_cast<std::uint32_t>(bossAt_.size()));
    for (const auto& b : bossAt_) {
        w.u32(b.first);
        w.f64(b.second.x);
        w.f64(b.second.y);
    }
}

bool LogisticsSim::loadV33(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        double at = 0.0;
        if (!r.f64(at)) return false;
        if (i < spyJobs_.size()) spyJobs_[i].arriveAt = at;
    }
    if (!r.count(n, 10000)) return false;
    bossAt_.clear();
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        Vec2 p;
        if (!r.u32(id) || !r.f64(p.x) || !r.f64(p.y)) return false;
        bossAt_.emplace_back(id, p);
    }
    return true;
}

// ---------------------------------------------------------------- regrouping (v35)

std::vector<int> LogisticsSim::zonesEmptied(const std::vector<int>& zones) {
    clearingNow_ = zones;
    std::vector<int> emptied;
    for (const int z : zones)
        if (zoneEmptied(z)) emptied.push_back(z);
    clearingNow_.clear();
    return emptied;
}

void LogisticsSim::regroupFrom(int lostZone, double moved) {
    auto& zones = threat_.zones();
    if (lostZone < 0 || static_cast<std::size_t>(lostZone) >= zones.size() || moved <= 0.0) return;
    const auto& z = zones[static_cast<std::size_t>(lostZone)];
    int best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& o = zones[i];
        if (static_cast<int>(i) == lostZone || o.playerHeld || o.vacant || o.skipped || o.activity <= 0.0 ||
            !sameId(o.faction, z.faction) || cutOff(static_cast<int>(i)) ||
            std::find(clearingNow_.begin(), clearingNow_.end(), static_cast<int>(i)) != clearingNow_.end())
            continue;
        const double d = distance(o.center, z.center);
        if (best < 0 || d < bestDist) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    if (best < 0) return;
    auto& o = zones[static_cast<std::size_t>(best)];
    if (o.strength <= 0.0) return;
    const double before = o.modifier;
    o.modifier = std::min(balance_.maxZoneModifier, o.modifier + moved / o.strength);
    const double extra = o.modifier - before;
    regroups_.push_back({lostZone, best, extra, now_, now_ + balance_.regroupDays * 24.0});
    // they walk there (seen on the War Map as theirs going home)
    retreatTheirs(1 + best, z.center, enemyTroops(moved * balance_.attackPerStrength * balance_.doctrine(z.faction).attackMult),
                  o.center);
    SimEvent e;
    e.type = EventType::EnemyRegroup;
    e.time = now_;
    e.zone = best;
    e.pos = o.center;
    e.faction = z.faction;
    e.note = "Survivors from " + zoneName(lostZone) + " gather at " + zoneName(best) + " to plan a counterattack.";
    emit(std::move(e));
    rebuildThreat();
}

namespace {
// Our held sector nearest a sector that lies empty (where the gathered men strike).
int nearestHeldTo(const std::vector<InfluenceZone>& zones, int lost) {
    int best = -1;
    double bestDist = 30000.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (!zones[i].playerHeld || zones[i].skipped) continue;
        const double d = distance(zones[i].center, zones[static_cast<std::size_t>(lost)].center);
        if (d < bestDist) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    return best;
}
}  // namespace

double LogisticsSim::regroupAttackFactor(int zone) const {
    const auto& zones = threat_.zones();
    for (const auto& r : regroups_) {
        if (r.lost < 0 || static_cast<std::size_t>(r.lost) >= zones.size()) continue;
        const auto& lost = zones[static_cast<std::size_t>(r.lost)];
        const int target = lost.playerHeld ? r.lost : lost.vacant ? nearestHeldTo(zones, r.lost) : -1;
        if (target == zone) return std::max(1.0, balance_.regroupAttackMult);
    }
    return 1.0;
}

double LogisticsSim::useRegroup(int zone) {
    auto& zones = threat_.zones();
    for (std::size_t i = 0; i < regroups_.size(); ++i) {
        const auto r = regroups_[i];
        if (r.lost < 0 || static_cast<std::size_t>(r.lost) >= zones.size() || r.at < 0 ||
            static_cast<std::size_t>(r.at) >= zones.size())
            continue;
        const auto& lost = zones[static_cast<std::size_t>(r.lost)];
        const int target = lost.playerHeld ? r.lost : lost.vacant ? nearestHeldTo(zones, r.lost) : -1;
        if (target != zone) continue;
        auto& at = zones[static_cast<std::size_t>(r.at)];
        at.modifier = std::max(0.1, at.modifier - r.extra);  // they go into the attack
        regroups_.erase(regroups_.begin() + static_cast<std::ptrdiff_t>(i));
        rebuildThreat();
        return 1.0 + r.extra;
    }
    return 1.0;
}

void LogisticsSim::stepRegroups() {
    auto& zones = threat_.zones();
    for (std::size_t i = 0; i < regroups_.size();) {
        const auto r = regroups_[i];
        const bool ok = r.lost >= 0 && static_cast<std::size_t>(r.lost) < zones.size() && r.at >= 0 &&
                        static_cast<std::size_t>(r.at) < zones.size();
        if (!ok) {
            regroups_.erase(regroups_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        auto& at = zones[static_cast<std::size_t>(r.at)];
        const bool stillTheirs = !at.playerHeld && !at.vacant && !at.skipped;
        if (!stillTheirs) {  // where they gathered fell too: they scatter with it
            regroups_.erase(regroups_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (now_ >= r.until) {  // nothing came of it: they drift away
            at.modifier = std::max(0.1, at.modifier - r.extra);
            regroups_.erase(regroups_.begin() + static_cast<std::ptrdiff_t>(i));
            rebuildThreat();
            continue;
        }
        ++i;
    }
}

// ---------------------------------------------------------------- save v35

void LogisticsSim::saveV35(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(regroups_.size()));
    for (const auto& r : regroups_) {
        w.u32(static_cast<std::uint32_t>(r.lost + 1));
        w.u32(static_cast<std::uint32_t>(r.at + 1));
        w.f64(r.extra);
        w.f64(r.since);
        w.f64(r.until);
    }
}

bool LogisticsSim::loadV35(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    regroups_.clear();
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t lost = 0, at = 0;
        Regroup g;
        if (!r.u32(lost) || !r.u32(at) || !r.f64(g.extra) || !r.f64(g.since) || !r.f64(g.until)) return false;
        g.lost = static_cast<int>(lost) - 1;
        g.at = static_cast<int>(at) - 1;
        regroups_.push_back(g);
    }
    return true;
}

// ---------------------------------------------------------------- save v34

// Each battle's hours (relief comes by them) and how we defend it, by battle id.
void LogisticsSim::saveV34(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(battles_.size()));
    for (const auto& b : battles_) {
        w.u32(b.id);
        w.u32(static_cast<std::uint32_t>(std::max(0, b.hours)));
        w.u8(b.ourDefense);
    }
}

bool LogisticsSim::loadV34(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 100000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0, hours = 0;
        std::uint8_t def = 0;
        if (!r.u32(id) || !r.u32(hours) || !r.u8(def)) return false;
        for (auto& b : battles_)
            if (b.id == id) {
                b.hours = static_cast<int>(std::min<std::uint32_t>(hours, 100000));
                b.ourDefense = std::min<std::uint8_t>(def, 5);
            }
    }
    return true;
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
