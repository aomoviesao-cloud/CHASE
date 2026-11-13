// Posts anywhere on a road, for us and the enemy; every outdoor place has a role from
// its kind and lore and develops while its ground is held (the War Map's provinces),
// with upkeep, enemy sites of the same kinds, attention from the enemy, and a
// difficulty setting. Saved as version 20 (roadside nodes right after the header,
// site state at the end).

#include <algorithm>
#include <cmath>

#include "dplc/battle.hpp"
#include "dplc/sim.hpp"

namespace dplc {

namespace {
const char* const kUs = "us";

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

// ---------------------------------------------------------------- captives

int LogisticsSim::addCaptives(Vec2 p, double n) {
    if (n <= 0.0) return -1;
    const auto& zones = threat_.zones();
    int best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld) continue;
        const double d = std::max(0.0, distance(z.center, p) - z.radius);
        if (d > 15000.0) continue;
        if (best < 0 || d < bestDist) {
            best = static_cast<int>(i);
            bestDist = d;
        }
    }
    if (best < 0) return -1;
    const std::string& id = zones[static_cast<std::size_t>(best)].id;
    for (auto& c : captives_)
        if (c.first == id) {
            c.second += n;
            return best;
        }
    captives_.emplace_back(id, n);
    return best;
}

double LogisticsSim::captivesIn(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    for (const auto& c : captives_)
        if (c.first == zones[static_cast<std::size_t>(zone)].id) return c.second;
    return 0.0;
}

void LogisticsSim::saveV21(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(captives_.size()));
    for (const auto& c : captives_) {
        w.str(c.first);
        w.f64(c.second);
    }
}

bool LogisticsSim::loadV21(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 1000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        double count = 0.0;
        if (!r.str(id, 128) || !r.f64(count)) return false;
        if (count > 0.0) captives_.emplace_back(id, count);
    }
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
    z.vacant = false;
    z.modifier = std::max(z.modifier, 1.0);  // the game brought them all back
    updateZoneActivity();
    threat_.rebuild();
    return true;
}

bool LogisticsSim::zoneEmptied(int zi) {
    if (zi < 0 || static_cast<std::size_t>(zi) >= threat_.zones().size() || zoneClearMethod(zi) == 0) return false;
    auto& z = threat_.zones()[static_cast<std::size_t>(zi)];
    if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0) return false;
    // Our night raid lying low there and the player cleared it first: an assault's men
    // walk in and hold it, a raid or feint goes home. No round is fought.
    double walkIn = 0.0;
    bool assault = false;
    for (auto& b : battles_) {
        if (b.zone != zi || !waitingForDark(b)) continue;
        manpower_ += b.minutemen;
        synths_ += b.synths;
        if (b.kind == BattleKind::Assault) {
            assault = true;
            walkIn += b.minutemen;
        }
        b.outcome = BattleOutcome::Withdrew;  // dropped at the next step, never finished
    }
    if (zoneInBattle(zi)) return false;  // a real fight there (not one lying low)
    z.vacant = true;
    z.underAttack = false;
    z.playerDefending = false;
    markTight(z.faction);
    updateZoneActivity();
    threat_.rebuild();
    if (assault) occupyVacant(zi, walkIn);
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
    if (!z.vacant || z.playerHeld) return false;
    const double men = std::clamp(minutemen, 0.0, manpower_);
    manpower_ -= men;
    z.vacant = false;
    z.playerHeld = true;
    z.garrison += men;
    z.modifier = balance_.doctrine(z.faction).residual;  // stragglers, as after a fight
    z.strayUntil = 0.0;
    updateZoneActivity();
    threat_.rebuild();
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

std::string LogisticsSim::roadsideSite(Vec2 p) {
    const NodeIndex near = graph_.nearestNode(p);
    if (near != kInvalidNode && distance(graph_.node(near).pos, p) <= balance_.roadsideGap) {
        const NodeKind kind = graph_.node(near).kind;
        if (kind != NodeKind::Settlement && kind != NodeKind::Lair) return graph_.node(near).id;
    }
    NodeIndex named = kInvalidNode;
    double best = 0.0;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        if (graph_.node(n).roadside) continue;
        const double d = distance(graph_.node(n).pos, p);
        if (named == kInvalidNode || d < best) {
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
    if (graph_.addRoadside(p, id, name, balance_.roadsideReach) == kInvalidNode) return std::string();
    threat_.rebuild();
    return id;
}

bool LogisticsSim::buildRoadsidePost(const std::string& faction, bool tight) {
    const auto& zones = threat_.zones();
    EdgeIndex best = kInvalidEdge;
    double bestScore = 0.0;
    Vec2 bestAt;
    for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e) {
        const RoadEdge& ed = graph_.edge(e);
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
    if (id.empty() || !addEnemyPost(id, faction)) return false;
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
    threat_.rebuild();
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
    for (auto& s : sites_)
        if (!s.skipWith.empty() && sameId(s.skipWith, gate)) s.skipped = present;
}

std::string LogisticsSim::siteOwnerAt(Vec2 p) const {
    const int cell = provinceAt(p);
    if (cell < 0 || static_cast<std::size_t>(cell) >= provinces_.size()) return std::string();
    const int o = provinces_[static_cast<std::size_t>(cell)];
    if (o == 0) return kUs;
    const auto& zones = threat_.zones();
    if (o < 1 || static_cast<std::size_t>(o - 1) >= zones.size()) return std::string();
    const auto& z = zones[static_cast<std::size_t>(o - 1)];
    if (balance_.doctrine(z.faction).infestation > 0.0) return std::string();  // creatures build nothing
    return z.faction;
}

double LogisticsSim::siteStaff() const {
    double n = 0.0;
    for (const auto& s : sites_)
        if (s.owner == kUs) n += std::floor(s.stage);
    return n;
}

double LogisticsSim::siteBonusNear(SiteRole role, Vec2 p, double range) const {
    double sum = 0.0;
    for (const auto& s : sites_)
        if (s.owner == kUs && s.role == role && s.stage >= 1.0 && distance(s.pos, p) <= range) sum += std::floor(s.stage);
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
        if (!s.owner.empty() && s.owner != kUs && sameId(s.owner, faction)) stages += std::floor(s.stage);
    return std::min(balance_.siteEnemyBonusMax, 1.0 + balance_.siteEnemyBonus * stages);
}

void LogisticsSim::stepSites(double dt) {
    if (dt <= 0.0) return;
    const double days = dt / 24.0;
    // Captives slip away a little each day; a sector we no longer hold frees them.
    for (auto& c : captives_) {
        const int z = findZone(c.first);
        if (z < 0 || !threat_.zones()[static_cast<std::size_t>(z)].playerHeld) c.second = 0.0;
        c.second -= c.second * balance_.captiveLossPerDay * days;
    }
    captives_.erase(std::remove_if(captives_.begin(), captives_.end(), [](const auto& c) { return c.second < 0.5; }),
                    captives_.end());
    if (sites_.empty() || provinceSide_ <= 0) return;
    const double top = balance_.siteMaxStage;
    auto labourAt = [&](Vec2 p) {  // captives of the held sector p lies in
        double n = 0.0;
        const auto& zones = threat_.zones();
        for (std::size_t i = 0; i < zones.size(); ++i)
            if (zones[i].playerHeld && distance(zones[i].center, p) <= zones[i].radius) n += captivesIn(static_cast<int>(i));
        return std::min(2.0, 1.0 + balance_.captiveLabour * n);
    };
    for (auto& s : sites_) {
        if (s.skipped || s.role == SiteRole::None) continue;
        const std::string owner = siteOwnerAt(s.pos);
        if (owner != s.owner) {
            if (s.stage >= 1.0) {
                SimEvent e;
                e.type = EventType::SiteLost;
                e.time = now_;
                e.pos = s.pos;
                e.flag = s.owner == kUs;
                e.faction = s.owner == kUs ? owner : s.owner;
                e.note = s.owner == kUs ? s.name + " is lost." : s.name + ": the " + s.owner + " lose it.";
                emit(std::move(e));
            }
            if (s.owner == kUs) returnTroops(std::floor(s.stage) * balance_.siteStaffBack);
            s.owner = owner;
            s.stage = 0.0;
            s.since = now_;
            continue;
        }
        if (owner.empty()) continue;
        bool fighting = false;  // a battle next door stops the work
        for (const auto& b : battles_)
            fighting |= b.outcome == BattleOutcome::Ongoing && distance(b.pos, s.pos) <= 6000.0;
        const double before = s.stage;
        if (owner == kUs) {
            const double upkeep = std::floor(s.stage) * balance_.siteSupplyPerStage * balance_.difficulty * days;
            if (upkeep > 0.0 && supplies_ < upkeep) {
                s.stage = std::max(0.0, s.stage - balance_.siteDecayPerDay * days);  // no supplies: it runs down
            } else {
                supplies_ = std::max(0.0, supplies_ - upkeep);
                const double safety = fighting ? 0.0 : std::clamp(1.0 - threat_.samplePoint(s.pos).value / 3.0, 0.0, 1.0);
                double next = std::min(top, s.stage + balance_.siteGrowthPerDay * safety * supplyAt(s.pos) *
                                                          labourAt(s.pos) * days);
                if (std::floor(next) > std::floor(s.stage)) {  // each whole stage needs one of ours
                    if (manpower_ >= 1.0)
                        manpower_ -= 1.0;
                    else
                        next = std::floor(s.stage) + 0.999;
                }
                s.stage = next;
            }
            if (std::floor(s.stage) < std::floor(before))
                returnTroops((std::floor(before) - std::floor(s.stage)) * balance_.siteStaffBack);
            const double st = std::floor(s.stage);
            if (st >= 1.0) {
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
                    default: break;  // base, hospital, watch work where they are needed
                }
            }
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
                e.note = "The " + owner + " dig in at " + s.name + ".";
            emit(std::move(e));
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
