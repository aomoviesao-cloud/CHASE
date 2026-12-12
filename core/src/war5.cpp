// The War Map's living layers: influence (every cell to the side strongest nearby,
// spreading along the roads from settlements, posts, sectors and places), roads by
// safety, march arrows and watch rings; empty places taken again by whoever has
// influence there; encirclement by roads. Saved as version 23.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <queue>

#include "ground_travel.hpp"

namespace dplc {

namespace {
constexpr double kOwnSettlementReach = 2500.0;  // as stepProvinces: a place this close to our settlement is ours

// The point a share t (0..1) of the way along a line of points.
Vec2 pointAlong(const std::vector<Vec2>& way, double t) {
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

std::string niceFaction(const std::string& f) {
    static const std::pair<const char*, const char*> kNames[] = {
        {"supermutants", "Super mutants"},  {"cultists", "The Children of Atom"}, {"craterofatom", "The Children of Atom"}, {"virgil", "Virgil"}, {"forged", "The Forged"},
        {"brotherhood", "The Brotherhood"}, {"railroad", "The Railroad"},         {"institute", "The Institute"},
        {"diamondcity", "Diamond City"},    {"bunkerhill", "Bunker Hill"},        {"atomcats", "The Atom Cats"},
        {"vault81", "Vault 81"},            {"minutemen", "The Minutemen"},
    };
    for (const auto& n : kNames)
        if (sameId(f, n.first)) return n.second;
    std::string s = f;
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

bool isAssaultPushOnEnemy(Vec2 p, const std::vector<InfluenceZone>& zones, const std::vector<Battle>& battles) {
    for (const auto& b : battles) {
        if (b.outcome != BattleOutcome::Ongoing || b.kind != BattleKind::Assault || b.zone < 0 ||
            static_cast<std::size_t>(b.zone) >= zones.size())
            continue;
        const auto& z = zones[static_cast<std::size_t>(b.zone)];
        if (!z.playerHeld && !z.skipped && distance(z.center, p) <= z.radius) return true;
    }
    return false;
}

double factionHazardScale(const LogisticsSim& sim, const std::string& faction) {
    if (const FactionState* fs = sim.faction(faction))
        return fs->standing == FactionStanding::Destroyed ? fs->remnant : 1.0;
    if (sameId(faction, "synths")) {
        if (const FactionState* inst = sim.faction("institute"))
            return inst->standing == FactionStanding::Destroyed ? inst->remnant : 1.0;
    }
    return 1.0;
}
}  // namespace

void LogisticsSim::resetV23() {
    influence_.clear();
    ourRoads_.clear();
    influenceAt_ = -1e18;
    siteHold_.clear();
    encircledSince_.clear();
    brokeOut_.clear();
    nextEncircleCheck_ = 0.0;
    nextRetakeCheck_ = 0.0;
    nextRingOrder_ = 0.0;
    prisoners_.clear();
}

bool LogisticsSim::breakOut(int zone) {
    auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size() || !cutOff(zone)) return false;
    auto& z = zones[static_cast<std::size_t>(zone)];
    if (!z.playerHeld || z.underAttack || zoneInBattle(zone)) return false;
    const double back = std::floor(z.garrison * 0.5);
    z.garrison = 0.0;
    returnTroops(back);
    encircledSince_[static_cast<std::size_t>(zone)] = -1.0;
    SimEvent e;
    e.type = EventType::Encirclement;
    e.time = now_;
    e.zone = zone;
    e.pos = z.center;
    e.faction = z.faction;
    e.flag = true;
    e.note = "Our men at " + zoneName(zone) + " broke out: " + std::to_string(static_cast<int>(back)) + " made it home.";
    emit(std::move(e));
    loseZone(zone, true);
    rebuildThreat();
    return true;
}

double LogisticsSim::prisonersAt(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return 0.0;
    for (const auto& p : prisoners_)
        if (sameId(p.first, zones[static_cast<std::size_t>(zone)].id)) return p.second;
    return 0.0;
}

void LogisticsSim::saveV24(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(prisoners_.size()));
    for (const auto& p : prisoners_) {
        w.str(p.first);
        w.f64(p.second);
    }
}

bool LogisticsSim::loadV24(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 1000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        double men = 0.0;
        if (!r.str(id, 128) || !r.f64(men)) return false;
        if (men > 0.0) prisoners_.emplace_back(id, men);
    }
    return true;
}

int LogisticsSim::ownerCode(const std::string& faction) const {
    if (faction.empty()) return -1;
    if (sameId(faction, "minutemen") || sameId(faction, "us")) return 0;
    for (std::size_t k = 0; k < nativeNames_.size(); ++k)  // a place of theirs: no sector picked by a click
        if (sameId(nativeNames_[k], faction)) return kNativeBase + static_cast<int>(k);
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (sameId(zones[i].faction, faction)) return 1 + static_cast<int>(i);
    return -1;
}

std::vector<Vec2> LogisticsSim::edgePath(EdgeIndex e) const {
    if (e >= graph_.edgeCount()) return {};
    const auto& edge = graph_.edge(e);
    std::vector<Vec2> points;
    for (const auto& p : graph_.remainingPath(e, edge.a, 0.0)) points.push_back(p.pos);
    return points;
}

void LogisticsSim::setNativeGone(const std::string& native, bool gone) {
    const auto it = std::find_if(nativesGone_.begin(), nativesGone_.end(), [&](const std::string& n) { return sameId(n, native); });
    if (gone == (it != nativesGone_.end())) return;
    if (gone)
        nativesGone_.push_back(native);
    else
        nativesGone_.erase(it);
    markProvincesStale();
    rebuildThreat();
}

// A sector whose own place the game says is cleared is empty (seen 2026-11-15: Weston
// was cleared, its place said nobody, its sector still coloured the land round it; then
// it waited for a game hour: now also at once when the game layer sends the cleared flags).
void LogisticsSim::syncClearedSectors() {
    mapProvinceSites();
    const auto& zones = threat_.zones();
    std::vector<int> emptied;
    for (std::size_t s = 0; s < sites_.size() && s < siteZone_.size(); ++s) {
        const int zi = siteZone_[s];
        if (!sites_[s].cleared() || zi < 0 || static_cast<std::size_t>(zi) >= zones.size()) continue;
        const auto& z = zones[static_cast<std::size_t>(zi)];
        if (z.vacant || z.playerHeld || z.activity <= 0.0 || !sitePlaceOfZone(s, zi)) continue;
        if (std::find(emptied.begin(), emptied.end(), zi) == emptied.end()) emptied.push_back(zi);
    }
    if (!emptied.empty()) zonesEmptied(emptied);
}

// Site s is sector zi's own place: the same Location as the sector, or as its lair.
bool LogisticsSim::sitePlaceOfZone(std::size_t s, int zi) const {
    const auto& zones = threat_.zones();
    if (s >= sites_.size() || zi < 0 || static_cast<std::size_t>(zi) >= zones.size() || sites_[s].location.empty())
        return false;
    if (sameId(sites_[s].location, zones[static_cast<std::size_t>(zi)].location)) return true;
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n)
        if (zoneOfLair(n) == zi && !graph_.node(n).location.empty() && sameId(graph_.node(n).location, sites_[s].location))
            return true;
    return false;
}

// The game layer looked at where place s's people stood outdoors (the player near): how
// many of them are alive there. One rule both ways: a place the game calls cleared whose
// people stand there again is theirs again; a place the game does not call cleared whose
// people are all gone (killed, or taken away by a quest) is cleared, after two looks in a
// row, not while a battle for its sector goes on; its sector empties with it.
bool LogisticsSim::notePeopleSeen(std::size_t s, int alive) {
    if (s >= sites_.size()) return false;
    Site& site = sites_[s];
    if (site.skipped || site.off() || site.people.empty()) return false;
    mapProvinceSites();
    const int zi = s < siteZone_.size() ? siteZone_[s] : -1;
    const bool own = sitePlaceOfZone(s, zi);
    if (site.clearedInGame) {
        site.goneLooks = 0;
        const bool back = alive > 0;
        if (back == site.peopleBack) return false;
        site.peopleBack = back;
        if (own) {
            if (back) {
                if (!zoneRetaken(zi)) peopleBackInHeldZone(zi);  // ours: our men deal with them
            } else {
                syncClearedSectors();
            }
        }
    } else if (alive > 0) {
        site.goneLooks = 0;
        if (!site.peopleGone) return false;
        site.peopleGone = false;
        if (own && !zoneRetaken(zi)) peopleBackInHeldZone(zi);
    } else {
        if (site.peopleGone) return false;
        for (const auto& b : battles_)
            if (b.outcome == BattleOutcome::Ongoing && zi >= 0 && b.zone == zi) return false;
        if (++site.goneLooks < 2) return false;
        site.peopleGone = true;
        if (own) syncClearedSectors();
    }
    markProvincesStale();
    rebuildThreat();
    return true;
}

void LogisticsSim::rebuildThreat() {
    for (auto& p : threat_.enemyPosts()) {
        const PostAct act = postActNow(p);
        p.tolling = act == PostAct::Toll || act == PostAct::Search;
    }
    auto& hazards = threat_.hazards();
    hazards.clear();
    if (!sites_.empty()) mapProvinceSites();
    const auto& zones = threat_.zones();
    auto siteHeldByUs = [&](std::size_t s) {
        const Site& site = sites_[s];
        if (site.owner == "us") return true;
        for (const NodeIndex n : ownedSettlements_)
            if (n < graph_.nodeCount() && !isOccupied(n) &&
                (distance(graph_.node(n).pos, site.pos) <= kOwnSettlementReach ||
                 (!site.location.empty() && sameId(site.location, graph_.node(n).location))))
                return true;
        for (const auto& z : zones)
            if (z.playerHeld && !z.skipped && distance(z.center, site.pos) <= z.radius) return true;
        if (footholdNear(site.pos, balance_.footholdReach)) return true;
        for (const auto& cp : threat_.checkpoints())
            if (cp.manned() && cp.node < graph_.nodeCount() &&
                distance(graph_.node(cp.node).pos, site.pos) <= balance_.postReach)
                return true;
        if (provinceSide_ > 0 && !provincesFresh_) {
            const int cell = provinceAt(site.pos);
            if (cell >= 0 && static_cast<std::size_t>(cell) < provinces_.size() &&
                provinces_[static_cast<std::size_t>(cell)] == 0 &&
                !isAssaultPushOnEnemy(site.pos, zones, battles_))
                return true;
        }
        return false;
    };
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        const Site& site = sites_[s];
        if (site.skipped || site.off() || site.cleared() || site.people.empty() || sameId(site.native, "")) continue;
        if (isFriendlyNative(site.native) || siteEmpty(s) || siteHeldByUs(s)) continue;
        if (nativeGone(site.native)) continue;
        if (std::any_of(peaceful_.begin(), peaceful_.end(),
                        [&](const std::string& n) { return sameId(n, site.native); }))
            continue;
        const double str = (balance_.doctrine(site.native).unitPower >= 2.0 ? 3.0 : 2.0) *
                           factionHazardScale(*this, site.native);
        if (str <= 0.0) continue;
        for (const Vec2& q : site.people) hazards.push_back({q, str, balance_.peopleReach, site.native, static_cast<int>(s)});
    }
    auto& covers = threat_.coverSources();
    covers.clear();
    for (const auto& f : footholds_) {
        if (f.lost())
            hazards.push_back({f.pos, balance_.enemyPostThreat, balance_.footholdReach, f.occupier, -2});
        if (f.ours()) covers.push_back({f.pos, f.reach(balance_.footholdReach), balance_.footholdCover});
    }
    threat_.rebuild();
}

int LogisticsSim::placeDangerAt(Vec2 p, std::span<const std::uint8_t> visibleSites) const {
    int level = 0;
    const auto& zones = threat_.zones();
    for (std::size_t s = 0; s < sites_.size() && level < 3; ++s) {
        if (!visibleSites.empty() && !visibleSites[s]) continue;
        const Site& site = sites_[s];
        if (site.skipped || site.off() || site.cleared() || site.people.empty() || sameId(site.native, "")) continue;
        // the cheap test first (the danger grid asks per cell): its people stand within 9000
        if (distance(site.pos, p) > 9000.0 + balance_.peopleReach + 1500.0) continue;
        if (isSiteDisguised(s)) continue;  // shows what it pretends until revealed
        double d = 1e18;
        for (const Vec2& q : site.people) d = std::min(d, distance(q, p));
        if (d > balance_.peopleReach + 1500.0) continue;
        if (isFriendlyNative(site.native) || siteEmpty(s)) continue;
        if (nativeGone(site.native)) continue;
        if (std::any_of(peaceful_.begin(), peaceful_.end(), [&](const std::string& n) { return sameId(n, site.native); })) continue;
        if (factionHazardScale(*this, site.native) <= 0.0) continue;
        // ours now (a camp, post, held sector or settlement there): not theirs to make dangerous
        if (site.owner == "us" || footholdNear(site.pos, balance_.footholdReach)) continue;
        bool postHeld = false;
        for (const auto& cp : threat_.checkpoints())
            if (cp.manned() && cp.node < graph_.nodeCount() &&
                distance(graph_.node(cp.node).pos, site.pos) <= balance_.postReach) {
                postHeld = true;
                break;
            }
        if (postHeld) continue;
        if (provinceSide_ > 0 && !provincesFresh_) {
            const int cell = provinceAt(site.pos);
            if (cell >= 0 && static_cast<std::size_t>(cell) < provinces_.size() &&
                provinces_[static_cast<std::size_t>(cell)] == 0 &&
                !isAssaultPushOnEnemy(site.pos, zones, battles_))
                continue;
        }
        const int here = d > balance_.peopleReach ? 1 : balance_.doctrine(site.native).unitPower >= 2.0 ? 3 : 2;
        level = std::max(level, here);
    }
    return level;
}

bool LogisticsSim::footholdNear(Vec2 p, double reach) const {
    for (const auto& f : footholds_)
        if (f.ours() && distance(f.pos, p) <= f.reach(reach)) return true;
    return false;
}

double LogisticsSim::siteOwnReach(std::size_t s) const {
    if (s < sites_.size() && sites_[s].reach > 0.0) return std::min(sites_[s].reach, balance_.nativeReach);
    return balance_.nativeReach;
}

bool LogisticsSim::noMansLand(int cell) const {
    if (cell < 0 || static_cast<std::size_t>(cell) >= provinceSites_.size() || provinceSide_ <= 0) return false;
    const int s = provinceSites_[static_cast<std::size_t>(cell)];
    if (s < 0) return false;
    // the cheap test first: most cells lie beyond its own reach of their place
    const double cw = (provinceMax_.x - provinceMin_.x) / provinceSide_, ch = (provinceMax_.y - provinceMin_.y) / provinceSide_;
    const Vec2 c{provinceMin_.x + (cell % provinceSide_ + 0.5) * cw, provinceMin_.y + (cell / provinceSide_ + 0.5) * ch};
    if (distance(c, sites_[static_cast<std::size_t>(s)].pos) > siteOwnReach(static_cast<std::size_t>(s))) return false;
    return siteEmpty(static_cast<std::size_t>(s)) && siteTakenBy(static_cast<std::size_t>(s)).empty();
}

std::string LogisticsSim::siteTakenBy(std::size_t s) const {
    if (s >= sites_.size() || sites_[s].skipped || sites_[s].off()) return std::string();
    const Site& site = sites_[s];
    for (const NodeIndex n : ownedSettlements_)
        if (n < graph_.nodeCount() && !isOccupied(n) &&
            (distance(graph_.node(n).pos, site.pos) <= kOwnSettlementReach ||
             (!site.location.empty() && sameId(site.location, graph_.node(n).location))))
            return "minutemen";
    for (const auto& z : threat_.zones())
        if (z.playerHeld && !z.skipped && distance(z.center, site.pos) <= z.radius) return "minutemen";
    if (const auto* camp = occupiedCampNear(site.pos, balance_.footholdReach)) return camp->occupier;
    if (footholdNear(site.pos, balance_.footholdReach)) return "minutemen";
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() &&
            distance(graph_.node(cp.node).pos, site.pos) <= balance_.postReach)
            return "minutemen";
    for (const auto& ep : threat_.enemyPosts())
        if (ep.node < graph_.nodeCount() && distance(graph_.node(ep.node).pos, site.pos) <= balance_.postReach)
            return ep.faction;
    return std::string();
}

bool LogisticsSim::siteEmpty(std::size_t s) const {
    if (s >= sites_.size() || sites_[s].skipped || sites_[s].off()) return false;
    const Site& site = sites_[s];
    for (const NodeIndex n : ownedSettlements_)
        if (n < graph_.nodeCount() && !isOccupied(n) &&
            (distance(graph_.node(n).pos, site.pos) <= kOwnSettlementReach ||
             (!site.location.empty() && sameId(site.location, graph_.node(n).location))))
            return false;
    const auto& zones = threat_.zones();
    for (const auto& z : zones)
        if (z.playerHeld && !z.skipped && distance(z.center, site.pos) <= z.radius) return false;
    if (occupiedCampNear(site.pos, balance_.footholdReach)) return false;
    if (footholdNear(site.pos, balance_.footholdReach)) return false;  // a camp of ours stands there
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount() &&
            distance(graph_.node(cp.node).pos, site.pos) <= balance_.postReach)
            return false;
    if (site.cleared()) return true;
    const int zi = s < siteZone_.size() ? siteZone_[s] : -1;
    if (zi < 0 || static_cast<std::size_t>(zi) >= zones.size()) return false;
    const auto& z = zones[static_cast<std::size_t>(zi)];
    return !z.playerHeld && (z.vacant || z.activity <= 0.0) && !friendHoldsZone(z);
}

// ---------------------------------------------------------------- influence

const std::vector<std::int16_t>& LogisticsSim::influence() {
    if (provinceSide_ <= 0 || provinces_.size() != static_cast<std::size_t>(provinceSide_ * provinceSide_)) ensureProvinces();
    if (influence_.size() != provinces_.size() || now_ - influenceAt_ >= 1.0 || now_ < influenceAt_) computeInfluence();
    return influence_;
}

void LogisticsSim::computeInfluence() {
    ensureProvinces();
    rebuildThreat();
    influenceAt_ = now_;
    const int side = provinceSide_;
    influence_.assign(provinces_.size(), -1);
    const std::size_t nodes = graph_.nodeCount();
    if (side <= 0 || nodes == 0) return;
    mapProvinceSites();
    const double step = std::max(100.0, balance_.influenceStep);
    const double stepOff = step / std::max(0.1, balance_.influenceOffRoad);
    struct Source {
        Vec2 pos;
        double points;
        int owner;
    };
    std::vector<Source> src;
    for (const NodeIndex n : ownedSettlements_)
        if (n < nodes && !isOccupied(n)) src.push_back({graph_.node(n).pos, balance_.influenceSettlement, 0});
    // the occupiers hold it now, with the weight of a settlement, as we did: a post's weight let
    // a settlement of ours nearby wash over it (2026-12-06: Red Rocket, taken by raiders, stayed
    // blue next to Sanctuary)
    for (const auto& s : settlements_)
        if (s.occupied && s.node < nodes) {
            const int o = ownerCode(s.attacker);
            if (o > 0) src.push_back({graph_.node(s.node).pos, balance_.influenceSettlement, o});
        }
    for (const auto& cp : threat_.checkpoints())
        if (cp.node < nodes && !cp.building)
            src.push_back({graph_.node(cp.node).pos, balance_.influencePost * (cp.manned() ? 1.0 : 0.5), 0});
    for (const auto& f : footholds_) {
        if (f.ours() && !f.cut) src.push_back({f.pos, balance_.influencePost, 0});
        else if (f.lost() && ownerCode(f.occupier) > 0)
            src.push_back({f.pos, balance_.influencePost, ownerCode(f.occupier)});
    }
    const auto& zones = threat_.zones();
    for (const auto& cp : threat_.enemyPosts()) {
        if (cp.node >= nodes) continue;
        const int o = cp.zone >= 0 && static_cast<std::size_t>(cp.zone) < zones.size() ? 1 + cp.zone : ownerCode(cp.faction);
        if (o > 0) src.push_back({graph_.node(cp.node).pos, balance_.influencePost * std::clamp(cp.strength, 0.25, 1.0), o});
    }
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (z.skipped) continue;
        if (z.playerHeld) {
            src.push_back({z.center, balance_.influenceSector * std::clamp(0.5 + z.garrison / 10.0, 0.5, 1.5), 0});
        } else if (!z.vacant && z.activity > 0.0) {
            // creatures claim nothing beyond their nest (seen 2026-11-15: their grey-green
            // wash covered half the map)
            const Doctrine& cd = balance_.doctrine(z.faction);
            if (cd.infestation > 0.0 || cd.roaming > 0.0) continue;
            // nor does a rabble (raiders, super mutants): they stay at their camps, their
            // ground is where their people stand (seen 2026-11-15: a pale wash round a
            // brewery whose raiders all stay inside); only armies patrol
            if (cd.encircles <= 0.0) continue;
            const double strength = z.strength * z.modifier * z.activity * (1.0 - z.suppression);
            src.push_back({z.center, balance_.influenceSector * std::clamp(strength / 3.0, 0.3, 1.5), 1 + static_cast<int>(i)});
        }
    }
    // A place's own people stay home (seen in game 2026-11-15): no influence of theirs.
    // Along the roads: the most points left at each node, and whose (one search for all
    // sources, since all lose a point per step).
    std::vector<double> best(nodes, 0.0);
    std::vector<int> owner(nodes, -1);
    using Item = std::pair<double, std::pair<NodeIndex, int>>;
    std::priority_queue<Item> open;
    for (const auto& s : src) {
        const NodeIndex n = graph_.nearestNode(s.pos);
        if (n == kInvalidNode) continue;
        const double v = s.points - distance(graph_.node(n).pos, s.pos) / stepOff;
        if (v > 0.0) open.push({v + (s.owner == 0 ? 1e-6 : 0.0), {n, s.owner}});  // ties go to us
    }
    std::vector<char> done(nodes, 0);
    while (!open.empty()) {
        const auto [v, at] = open.top();
        open.pop();
        const NodeIndex n = at.first;
        if (done[n]) continue;
        done[n] = 1;
        best[n] = v;
        owner[n] = at.second;
        for (const EdgeIndex e : graph_.edgesAt(n)) {
            const RoadEdge& ed = graph_.edge(e);
            if (ed.split) continue;
            const NodeIndex m = ed.other(n);
            const double left = v - ed.length / step;
            if (m < nodes && !done[m] && left > 0.0) open.push({left, {m, at.second}});
        }
    }
    // Points that colour the cells round them: the sources, the nodes, and along each
    // road every step (so a long road is not bare in the middle).
    std::vector<Source> pts = src;
    for (NodeIndex n = 0; n < nodes; ++n)
        if (owner[n] >= 0) pts.push_back({graph_.node(n).pos, best[n], owner[n]});
    for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e) {
        const RoadEdge& ed = graph_.edge(e);
        if (ed.split || ed.a >= nodes || ed.b >= nodes || (owner[ed.a] < 0 && owner[ed.b] < 0)) continue;
        const int parts = static_cast<int>(ed.length / step);
        const auto way = edgePath(e);  // along the road as it runs on the map
        for (int k = 1; k < parts; ++k) {
            const double t = static_cast<double>(k) / parts;
            const double va = owner[ed.a] >= 0 ? best[ed.a] - t * ed.length / step : 0.0;
            const double vb = owner[ed.b] >= 0 ? best[ed.b] - (1.0 - t) * ed.length / step : 0.0;
            const double v = std::max(va, vb);
            if (v <= 0.0) continue;
            pts.push_back({pointAlong(way, t), v, va >= vb ? owner[ed.a] : owner[ed.b]});
        }
    }
    const double cw = (provinceMax_.x - provinceMin_.x) / side, ch = (provinceMax_.y - provinceMin_.y) / side;
    std::vector<double> cellBest(influence_.size(), 0.0);
    for (const auto& p : pts) {
        const double reach = p.points * stepOff;
        const int x0 = std::max(0, static_cast<int>((p.pos.x - reach - provinceMin_.x) / cw));
        const int x1 = std::min(side - 1, static_cast<int>((p.pos.x + reach - provinceMin_.x) / cw));
        const int y0 = std::max(0, static_cast<int>((p.pos.y - reach - provinceMin_.y) / ch));
        const int y1 = std::min(side - 1, static_cast<int>((p.pos.y + reach - provinceMin_.y) / ch));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const Vec2 c{provinceMin_.x + (x + 0.5) * cw, provinceMin_.y + (y + 0.5) * ch};
                const double v = p.points - distance(c, p.pos) / stepOff;
                const auto cell = static_cast<std::size_t>(y * side + x);
                if (v <= 0.0) continue;
                if (v > cellBest[cell] || (v == cellBest[cell] && p.owner == 0)) {
                    cellBest[cell] = v;
                    influence_[cell] = static_cast<std::int16_t>(p.owner);
                }
            }
    }
    // Influence stops short of ground the other side holds (seen 2026-11-15: our pale blue
    // ran right up into raider dens): a cell next to held ground of an opposed side is
    // nobody's influence.
    auto friendlyCode = [&](int o) { return o >= 0 && o != 0 && isFriendlyNative(provinceOwnerName(o)); };
    auto opposed = [&](int a, int b) {
        if (a < 0 || b < 0 || a == b) return false;
        if ((a == 0 && friendlyCode(b)) || (b == 0 && friendlyCode(a))) return false;
        if (friendlyCode(a) && friendlyCode(b)) return false;
        return !sameId(provinceOwnerName(a), provinceOwnerName(b));
    };
    const std::vector<std::int16_t> was = influence_;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            const auto cell = static_cast<std::size_t>(y * side + x);
            const int o = was[cell];
            if (o < 0 || (cell < provinces_.size() && provinces_[cell] >= 0)) continue;
            bool contested = false;
            for (int dy = -1; dy <= 1 && !contested; ++dy)
                for (int dx = -1; dx <= 1 && !contested; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= side || ny >= side) continue;
                    const auto n = static_cast<std::size_t>(ny * side + nx);
                    contested = n < provinces_.size() && opposed(o, provinces_[n]);
                }
            if (contested) influence_[cell] = -1;
        }
    // Our quiet roads are ours on the map, cell by cell (seen in game 2026-11-15: the
    // safe road between two of our settlements showed a raider brewery's colour).
    std::vector<EdgeIndex> quiet;
    for (EdgeIndex e = 0; e < graph_.edgeCount(); ++e)
        if (!graph_.edge(e).split && roadState(e) == 0) quiet.push_back(e);
    ourRoads_.assign(influence_.size(), 0);
    const double along = std::max(1.0, std::min(cw, ch) * 0.5);
    for (const EdgeIndex e : quiet) {
        const auto way = edgePath(e);  // the cells the road really crosses (seen 2026-11-15: a straight line cut corners)
        for (std::size_t i = 0; i + 1 < way.size(); ++i) {
            const Vec2 a = way[i], b = way[i + 1];
            const int parts = std::max(1, static_cast<int>(distance(a, b) / along));
            for (int k = 0; k <= parts; ++k) {
                const int cell = provinceAt(lerp(a, b, static_cast<double>(k) / parts));
                if (cell < 0 || static_cast<std::size_t>(cell) >= influence_.size()) continue;
                influence_[static_cast<std::size_t>(cell)] = 0;
                ourRoads_[static_cast<std::size_t>(cell)] = 1;
            }
        }
    }
}

int LogisticsSim::roadState(EdgeIndex e) const {
    if (e >= graph_.edgeCount()) return -1;
    const int danger = threat_.edgeIndex(e);
    if (danger >= 2) return std::min(3, danger - 1);
    // people of a place who stand outdoors along it (seen 2026-11-15: our "safe" road ran
    // between Gwinnett's super mutants and South Boston High School's raiders)
    int near = 0;
    const auto way = edgePath(e);
    for (int k = 0; k <= 8 && near < 3; ++k) near = std::max(near, placeDangerAt(pointAlong(way, k / 8.0)));
    if (near >= 2) return near - 1;
    const int cell = provinceAt(pointAlong(way, 0.5));
    if (cell < 0) return -1;
    const auto c = static_cast<std::size_t>(cell);
    const bool ours = (c < influence_.size() && influence_[c] == 0) || (c < provinces_.size() && provinces_[c] == 0);
    return ours ? 0 : -1;
}

// ---------------------------------------------------------------- arrows, rings

std::vector<LogisticsSim::MapArrow> LogisticsSim::mapArrows() const {
    std::vector<MapArrow> out;
    const std::size_t nodes = graph_.nodeCount();
    for (const auto& c : caravans_) {
        if (!c.march) continue;
        MapArrow a;
        a.owner = 0;
        a.men = c.escortTroops + c.escortSynths;
        std::vector<std::vector<RoadPoint>> legs;
        for (std::size_t i = c.stepIndex; i < c.route.steps.size(); ++i) {
            const auto& step = c.route.steps[i];
            const auto& edge = graph_.edge(step.edge);
            if (edge.blocked) break;
            const double t = i == c.stepIndex ? c.progress / edge.length : 0.0;
            legs.push_back(graph_.remainingPath(step.edge, step.from, t));
        }
        for (const auto& p : joinRoadLegs(legs))
            if (a.path.empty() || distance(a.path.back(), p.pos) > 0.001) a.path.push_back(p.pos);
        if (a.path.size() >= 2) out.push_back(std::move(a));
    }
    const auto& zones = threat_.zones();
    auto zoneOk = [&](int z) { return z >= 0 && static_cast<std::size_t>(z) < zones.size(); };
    for (const auto& r : reliefs_) {
        if (r.arrived || !r.seen || !zoneOk(r.fromZone)) continue;
        const Battle* b = battle(r.battle);
        if (!b) continue;
        const auto path = r.airOrRelay ? std::vector<Vec2>{r.fromPos, r.toPos} : groundRoadPath(*this, graph_, r.fromPos, r.toPos);
        if (path.size() >= 2) out.push_back({1 + r.fromZone, r.troops, path});
    }
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || !z.underAttack) continue;
        int from = -1;
        for (std::size_t k = 0; k < zones.size(); ++k) {
            const auto& o = zones[k];
            if (o.playerHeld || o.skipped || o.vacant || o.activity <= 0.0 || !sameId(o.faction, z.faction)) continue;
            if ((from < 0 || distance(o.center, z.center) < distance(zones[static_cast<std::size_t>(from)].center, z.center)) &&
                !groundRoadPath(*this, graph_, o.center, z.center).empty())
                from = static_cast<int>(k);
        }
        if (from >= 0 && intelOn(from)) {
            const auto path = groundRoadPath(*this, graph_, zones[static_cast<std::size_t>(from)].center, z.center);
            if (path.size() >= 2) out.push_back({1 + from, enemyTroops(z.attackPower), path});
        }
    }
    for (const auto& s : settlements_) {
        if (!s.underAttack || !zoneOk(s.attackerZone) || s.node >= nodes || !intelOn(s.attackerZone)) continue;
        const auto path = groundRoadPath(*this, graph_, zones[static_cast<std::size_t>(s.attackerZone)].center, graph_.node(s.node).pos);
        if (path.size() >= 2) out.push_back({1 + s.attackerZone, enemyTroops(s.attackPower), path});
    }
    return out;
}

std::vector<std::pair<Vec2, double>> LogisticsSim::intelRings() const {
    std::vector<std::pair<Vec2, double>> out;
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < graph_.nodeCount()) out.emplace_back(graph_.node(cp.node).pos, balance_.intelRange);
    return out;
}

// ---------------------------------------------------------------- encirclement

double LogisticsSim::encircledDays(int zone) const {
    if (zone < 0 || static_cast<std::size_t>(zone) >= encircledSince_.size()) return 0.0;
    const GameHours since = encircledSince_[static_cast<std::size_t>(zone)];
    return since < 0.0 ? 0.0 : std::max(1e-6, (now_ - since) / 24.0);
}

void LogisticsSim::checkEncirclement() {
    auto& zones = threat_.zones();
    const std::size_t nodes = graph_.nodeCount();
    encircledSince_.resize(zones.size(), -1.0);
    if (nodes == 0) return;
    // Ground each side holds: our held sectors and manned posts block them; their
    // sectors (hostile, active) and posts block us.
    std::vector<char> ours(nodes, 0), theirs(nodes, 0);
    for (NodeIndex n = 0; n < nodes; ++n) {
        const Vec2 p = graph_.node(n).pos;
        for (const auto& z : zones) {
            if (z.skipped || distance(z.center, p) > z.radius) continue;
            if (z.playerHeld)
                ours[n] = 1;
            else if (!z.vacant && z.activity > 0.0 && balance_.doctrine(z.faction).encircles > 0.0)
                theirs[n] = 1;  // only an army holds a ring (raiders, mutants: dangerous roads, no ring)
        }
    }
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && cp.node < nodes) ours[cp.node] = 1;
    for (const auto& f : footholds_) {
        if (!f.active) continue;
        for (NodeIndex n = 0; n < nodes; ++n) {
            if (distance(graph_.node(n).pos, f.pos) > f.reach(balance_.footholdReach)) continue;
            if (f.ours()) ours[n] = 1;
            else if (balance_.doctrine(f.occupier).encircles > 0.0) theirs[n] = 1;
        }
    }
    for (const auto& cp : threat_.enemyPosts())
        if (cp.node < nodes && balance_.doctrine(cp.faction).encircles > 0.0) theirs[cp.node] = 1;
    auto reaches = [&](NodeIndex start, const std::vector<char>& target, const std::vector<char>* blocked) {
        std::vector<char> seen(nodes, 0);
        std::vector<NodeIndex> todo{start};
        seen[start] = 1;
        while (!todo.empty()) {
            const NodeIndex n = todo.back();
            todo.pop_back();
            if (target[n] && n != start) return true;
            for (const EdgeIndex e : graph_.edgesAt(n)) {
                const RoadEdge& ed = graph_.edge(e);
                if (ed.split) continue;
                const NodeIndex m = ed.other(n);
                if (m >= nodes || seen[m]) continue;
                seen[m] = 1;
                if (blocked && (*blocked)[m] && !target[m]) continue;
                todo.push_back(m);
            }
        }
        return false;
    };
    std::vector<char> homes(nodes, 0);
    for (const NodeIndex n : ownedSettlements_)
        if (n < nodes && !isOccupied(n)) homes[n] = 1;
    std::vector<NodeIndex> startOf(zones.size(), kInvalidNode);  // where each sector meets the roads
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& zone = zones[i];
        if (zone.skipped || (!zone.playerHeld && (zone.vacant || zone.activity <= 0.0))) continue;
        for (NodeIndex n = 0; n < nodes; ++n)
            if (zoneOfLair(n) == static_cast<int>(i)) {
                startOf[i] = n;
                break;
            }
        if (startOf[i] != kInvalidNode) continue;
        // Encirclement models strategic access to the network. An assault
        // requires its own physical approach and resolves that separately.
        double best = std::numeric_limits<double>::infinity();
        for (NodeIndex n = 0; n < nodes; ++n) {
            const auto& road = graph_.node(n);
            if (road.kind == NodeKind::Settlement ||
                (road.kind == NodeKind::Junction && !road.zone.empty())) continue;
            const double d = distance(road.pos, zone.center);
            if (d < best) {
                best = d;
                startOf[i] = n;
            }
        }
    }
    for (std::size_t i = 0; i < zones.size(); ++i) {
        auto& z = zones[i];
        const int zi = static_cast<int>(i);
        bool cut = false;
        const bool enemy = !z.playerHeld && !z.vacant && z.activity > 0.0;
        if (!z.skipped && !z.heldElsewhere && (z.playerHeld || enemy) && balance_.doctrine(z.faction).roaming <= 0.0) {
            const NodeIndex start = startOf[i];
            if (start < nodes) {
                std::vector<char> target(nodes, 0);
                bool any = false;
                if (z.playerHeld) {
                    target = homes;
                    any = std::find(target.begin(), target.end(), 1) != target.end();
                } else {
                    for (std::size_t k = 0; k < zones.size(); ++k) {
                        const auto& o = zones[k];
                        if (k == i || o.skipped || o.playerHeld || o.vacant || o.activity <= 0.0 || !sameId(o.faction, z.faction))
                            continue;
                        const NodeIndex t = startOf[k];
                        if (t < nodes && t != start) {
                            target[t] = 1;
                            any = true;
                        }
                    }
                }
                // cut off only by the other side: a place no road leads from is not
                cut = any && reaches(start, target, nullptr) && !reaches(start, target, z.playerHeld ? &theirs : &ours);
            }
        }
        GameHours& since = encircledSince_[i];
        if (cut == (since >= 0.0)) continue;
        since = cut ? now_ : -1.0;
        if (!cut && i < brokeOut_.size()) brokeOut_[i] = 0;
        SimEvent e;
        e.type = EventType::Encirclement;
        e.time = now_;
        e.zone = zi;
        e.pos = z.center;
        e.faction = z.faction;
        e.flag = z.playerHeld;
        const std::string name = zoneName(zi);
        if (z.playerHeld)
            e.note = cut ? "Our men at " + name + " are cut off: no road home is ours." : "The road to our men at " + name + " is open again.";
        else
            e.note = cut ? niceFaction(z.faction) + " at " + name + " are cut off: no help can reach them."
                         : niceFaction(z.faction) + " at " + name + " are no longer cut off.";
        emit(std::move(e));
    }
}

// ---------------------------------------------------------------- the step

void LogisticsSim::stepV23(double dt) {
    auto& zones = threat_.zones();
    if (encircledSince_.size() != zones.size()) encircledSince_.resize(zones.size(), -1.0);
    if (brokeOut_.size() != zones.size()) brokeOut_.resize(zones.size(), 0);
    const bool checked = now_ >= nextEncircleCheck_;  // once a game hour
    if (checked) {
        nextEncircleCheck_ = now_ + 1.0;
        checkEncirclement();
    }
    const double perHour = dt / 24.0;
    bool weakened = false;
    auto note = [&](int zi, bool ours, const std::string& text) {
        SimEvent e;
        e.type = EventType::Encirclement;
        e.time = now_;
        e.zone = zi;
        e.pos = zones[static_cast<std::size_t>(zi)].center;
        e.faction = zones[static_cast<std::size_t>(zi)].faction;
        e.flag = ours;
        e.note = text;
        emit(std::move(e));
    };
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (encircledSince_[i] < 0.0) continue;
        auto& z = zones[i];
        const int zi = static_cast<int>(i);
        const Doctrine& d = balance_.doctrine(z.faction);
        const double days = (now_ - encircledSince_[i]) / 24.0;
        const bool free = !z.underAttack && !zoneInBattle(zi) && days >= balance_.encircleSurrenderDays;
        const std::string name = zoneName(zi);
        if (z.playerHeld) {
            // Only an army rings us (Gunners, the Brotherhood, the Institute): giving up
            // means prisoners, not death. Breaking out is the General's order (or the
            // front commander's, by his stance).
            const bool general = playerOutdoors_ && distance(playerSpot_, z.center) <= z.radius;
            double loss = general ? 0.0 : balance_.encircleLossPerDay;  // the General is here: they hold
            bool local = false;  // a town, depot or hospital of ours there feeds and tends them
            for (const auto& s : sites_)
                local |= s.owner == "us" && s.stage >= 1.0 && distance(s.pos, z.center) <= z.radius &&
                         (s.role == SiteRole::Town || s.role == SiteRole::Depot || s.role == SiteRole::Hospital);
            if (local) loss *= 0.5;
            z.garrison = std::max(0.0, z.garrison * (1.0 - loss * perHour));
            int ring = -1;  // the nearest army sector holding the ring
            for (std::size_t k = 0; k < zones.size(); ++k) {
                const auto& o = zones[k];
                if (o.playerHeld || o.skipped || o.vacant || o.activity <= 0.0 || balance_.doctrine(o.faction).encircles <= 0.0) continue;
                if (ring < 0 || distance(o.center, z.center) < distance(zones[static_cast<std::size_t>(ring)].center, z.center))
                    ring = static_cast<int>(k);
            }
            if (activeFront() == FrontStance::FallBack && days >= 1.0) {
                breakOut(zi);
                continue;
            }
            if (activeFront() == FrontStance::Attack && ring >= 0 && now_ >= nextRingOrder_) {
                const bool busy = std::any_of(caravans_.begin(), caravans_.end(), [](const Caravan& c) { return c.march; }) ||
                                  std::any_of(battles_.begin(), battles_.end(), [](const Battle& b) {
                                      return b.outcome == BattleOutcome::Ongoing && b.kind == BattleKind::Assault;
                                  });
                const double men = std::floor(manpower_ * balance_.frontShare);
                if (!busy && men >= 4.0) {
                    const std::string& targetId = zones[static_cast<std::size_t>(ring)].id;
                    const double win = forecastOrder(OrderKind::Assault, targetId, men, 0.0, BattlePlan::Frontal);
                    if (win >= 0.55 && startMarch(OrderKind::Assault, targetId, men, 0.0, BattlePlan::Frontal, nullptr, OrderIssuer::Simulation)) {
                        nextRingOrder_ = now_ + balance_.frontOrderHours;
                        note(zi, true, "The front commander sends " + std::to_string(static_cast<int>(men)) +
                                           " men against " + zoneName(ring) + " to open the road to " + name + ".");
                    }
                }
            }
            if (!free || general || !rng_.chance(balance_.encircleSurrenderPerDay * perHour)) continue;
            const double held = std::floor(z.garrison);
            const std::string by = ring >= 0 ? zones[static_cast<std::size_t>(ring)].id : std::string();
            z.garrison = 0.0;  // they go with their captors, not home
            if (!by.empty() && held > 0.0) {
                bool added = false;
                for (auto& p : prisoners_)
                    if (sameId(p.first, by)) {
                        p.second += held;
                        added = true;
                    }
                if (!added) prisoners_.emplace_back(by, held);
            }
            note(zi, true, "Our men at " + name + " gave up: cut off too long." +
                               (ring >= 0 && held > 0.0 ? " " + std::to_string(static_cast<int>(held)) + " are prisoners at " + zoneName(ring) + "." : std::string()));
            encircledSince_[i] = -1.0;
            loseZone(zi, false);
            continue;
        }
        if (d.infestation > 0.0) continue;  // creatures do not starve, nor give up
        z.modifier = std::max(0.0, z.modifier * (1.0 - balance_.encircleLossPerDay * d.cutLoss * perHour));
        weakened = true;
        if (!free) continue;
        if (d.cutBreakout == 1 && rng_.chance(balance_.encircleSurrenderPerDay * perHour)) {
            // raiders: one by one they slip away, then the camp scatters
            note(zi, false, niceFaction(z.faction) + " at " + name + " scattered: the camp is empty.");
            encircledSince_[i] = -1.0;
            z.vacant = true;
            z.sweepPending = true;
            z.underAttack = false;
            z.playerDefending = false;
            z.modifier = 0.0;
            z.strayUntil = now_ + balance_.strayDays * 24.0;
            markTight(z.faction);
            updateZoneActivity();
            rebuildThreat();
        } else if (d.cutSurrender > 0.0 && rng_.chance(balance_.encircleSurrenderPerDay * d.cutSurrender * perHour)) {
            note(zi, false, niceFaction(z.faction) + " at " + name + " gave up: cut off too long.");
            encircledSince_[i] = -1.0;
            z.modifier = 0.0;  // nobody walks away to another sector
            takeZone(zi, false);
            z.sweepPending = true;
            rebuildThreat();
        } else if (d.cutBreakout == 2 && !brokeOut_[i] && rng_.chance(balance_.encircleBreakoutPerDay * perHour)) {
            // they never give up: they hit the nearest of our posts holding the ring
            brokeOut_[i] = 1;
            const auto& cps = threat_.checkpoints();
            std::size_t pick = cps.size();
            for (std::size_t k = 0; k < cps.size(); ++k) {
                if (!cps[k].manned() || cps[k].node >= graph_.nodeCount() || cps[k].troops <= 0.0) continue;
                if (pick == cps.size() || distance(graph_.node(cps[k].node).pos, z.center) < distance(graph_.node(cps[pick].node).pos, z.center))
                    pick = k;
            }
            if (pick < cps.size() && distance(graph_.node(cps[pick].node).pos, z.center) <= balance_.reliefRange) {
                note(zi, false, niceFaction(z.faction) + " at " + name + " are breaking out: they attack our post at " +
                                    graph_.node(cps[pick].node).name + ".");
                startCheckpointRaid(pick, zi);
            }
        } else if (d.cutBreakout == 0 && !brokeOut_[i] && rng_.chance(balance_.encircleBreakoutPerDay * perHour)) {
            int best = -1;
            for (std::size_t k = 0; k < zones.size(); ++k) {
                const auto& o = zones[k];
                if (k == i || o.skipped || o.playerHeld || o.vacant || !sameId(o.faction, z.faction) || cutOff(static_cast<int>(k))) continue;
                if (best < 0 || distance(o.center, z.center) < distance(zones[static_cast<std::size_t>(best)].center, z.center))
                    best = static_cast<int>(k);
            }
            brokeOut_[i] = 1;
            const double moved = 0.5 * z.strength * z.modifier;
            z.modifier *= 0.5;
            if (best >= 0) {
                auto& o = zones[static_cast<std::size_t>(best)];
                if (o.strength > 0.0) o.modifier = std::min(balance_.maxZoneModifier, o.modifier + moved / o.strength);
                note(zi, false, niceFaction(z.faction) + " at " + name + " broke out: about half got through to " + zoneName(best) + ".");
            } else {
                note(zi, false, niceFaction(z.faction) + " at " + name + " broke out: about half got away.");
            }
        }
    }
    if (weakened && checked) rebuildThreat();
    // Our prisoners come home when we take the sector holding them, or it is left empty.
    for (std::size_t p = prisoners_.size(); p-- > 0;) {
        const int zi = findZone(prisoners_[p].first);
        if (zi >= 0 && !zones[static_cast<std::size_t>(zi)].playerHeld && !zones[static_cast<std::size_t>(zi)].vacant) continue;
        const double men = prisoners_[p].second;
        returnTroops(men);
        if (zi >= 0)
            note(zi, true, std::to_string(static_cast<int>(men)) + " of our men held at " + zoneName(zi) + " are free and back with us.");
        prisoners_.erase(prisoners_.begin() + static_cast<std::ptrdiff_t>(p));
    }
    // NCR claim-without-hold removed: influence never auto-captures empty places without physical troops.
    if (now_ < nextRetakeCheck_ || sites_.empty()) return;
    nextRetakeCheck_ = now_ + 1.0;
    mapProvinceSites();
    siteHold_.clear();
    syncClearedSectors();
}

// ---------------------------------------------------------------- save

void LogisticsSim::saveV23(ByteWriter& w) const {
    w.u32(0u);  // keep v23 stream layout intact with empty siteHold_
    const auto& zones = threat_.zones();
    std::uint32_t n = 0;
    for (std::size_t i = 0; i < encircledSince_.size() && i < zones.size(); ++i) n += encircledSince_[i] >= 0.0 ? 1u : 0u;
    w.u32(n);
    for (std::size_t i = 0; i < encircledSince_.size() && i < zones.size(); ++i) {
        if (encircledSince_[i] < 0.0) continue;
        w.str(zones[i].id);
        w.f64(encircledSince_[i]);
    }
}

bool LogisticsSim::loadV23(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 5000)) return false;
    siteHold_.assign(sites_.size(), SiteHold{});
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id, by;
        double since = -1.0;
        if (!r.str(id, 128) || !r.f64(since) || !r.str(by, 64)) return false;
        for (std::size_t s = 0; s < sites_.size(); ++s)
            if (sameId(sites_[s].id, id)) {
                siteHold_[s].emptySince = since;
                // Legacy influence-only takenBy is intentionally cleared; only physical troops hold sites.
                break;
            }
    }
    if (!r.count(n, 1000)) return false;
    encircledSince_.assign(threat_.zones().size(), -1.0);
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        double since = -1.0;
        if (!r.str(id, 128) || !r.f64(since)) return false;
        const int zi = findZone(id);
        if (zi >= 0) encircledSince_[static_cast<std::size_t>(zi)] = since;
    }
    return true;
}

}  // namespace dplc
