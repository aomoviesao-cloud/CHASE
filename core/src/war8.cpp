// Camps in 3D (camp.hpp): what a held sector's camp has, from its men and captives, and
// which way it faces (the nearest side at war with us).

#include <algorithm>
#include <cmath>

#include "dplc/sim.hpp"

namespace dplc {

std::optional<double> LogisticsSim::frontHeadingOf(Vec2 from) const {
    std::optional<double> heading;
    double best = 1e18;
    for (const auto& z : threat_.zones()) {
        if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0 || friendHoldsZone(z)) continue;
        const double d = distance(z.center, from);
        if (d < 1.0 || d >= best) continue;
        best = d;
        double h = std::atan2(z.center.x - from.x, z.center.y - from.y) * 180.0 / 3.14159265358979323846;
        heading = h < 0.0 ? h + 360.0 : h;
    }
    return heading;
}

// ---------------------------------------------------------------- posts taken empty

const Checkpoint* LogisticsSim::ourPostAt(const std::string& nodeId) const {
    const NodeIndex n = graph_.find(nodeId);
    for (const auto& c : threat_.checkpoints())
        if (c.node == n) return &c;
    return nullptr;
}

double LogisticsSim::sendMenToPost(const std::string& nodeId) {
    const NodeIndex n = graph_.find(nodeId);
    auto& cps = threat_.checkpoints();
    auto it = std::find_if(cps.begin(), cps.end(), [&](const Checkpoint& c) { return c.node == n; });
    if (n == kInvalidNode || it == cps.end() || !it->unclaimed || it->menAt > 0.0) return -1.0;
    const auto& tiers = balance_.checkpointTiers;
    const double want = tiers.empty() ? 2.0 : tiers[balance_.tierOfStrength(it->strength)].troops;
    const double men = takeTroops(want);
    if (men < 1.0) {
        returnTroops(men);
        return -2.0;
    }
    // from our nearest settlement (the Castle's men when we hold no settlement)
    const Vec2 at = graph_.node(n).pos;
    double dist = 30000.0;
    bool any = false;
    for (NodeIndex s : ownedSettlements()) {
        const double d = distance(graph_.node(s).pos, at);
        if (!any || d < dist) dist = d;
        any = true;
    }
    const double hours = std::max(0.25, dist / std::max(1.0, balance_.retreatSpeed));
    it->menAt = now_ + hours;
    it->menComing = men;
    return hours;
}

void LogisticsSim::stepClaims() {
    auto& cps = threat_.checkpoints();
    for (std::size_t i = 0; i < cps.size();) {
        Checkpoint& c = cps[i];
        if (!c.unclaimed) {
            ++i;
            continue;
        }
        const bool arrived = c.menAt > 0.0 && now_ >= c.menAt;
        const bool late = now_ >= c.retakeAt && (c.menAt <= 0.0 || c.menAt > c.retakeAt);
        if (arrived && !late) {
            c.unclaimed = false;
            c.troops = c.menComing;
            c.menComing = 0.0;
            c.menAt = 0.0;
            rebuildThreat();
            emitPost(EventType::PostManned, c.node, {}, false, c.troops);
            ++i;
            continue;
        }
        if (!late) {
            ++i;
            continue;
        }
        // nobody of ours there in time: the side it was taken from, else the nearest other
        // side at war with us, takes it back
        const Vec2 at = graph_.node(c.node).pos;
        const auto& zones = threat_.zones();
        int who = -1;
        double best = balance_.postRetakeReach;
        for (int pass = 0; pass < 2 && who < 0; ++pass) {
            for (std::size_t z = 0; z < zones.size(); ++z) {
                const auto& zone = zones[z];
                if (zone.playerHeld || zone.vacant || zone.skipped || zone.activity <= 0.0 || friendHoldsZone(zone)) continue;
                if (pass == 0 && !sameId(zone.faction, c.lostTo)) continue;
                if (balance_.doctrine(zone.faction).beasts()) continue;  // beasts hold no posts
                if (!postGroundAllows(c.node, zone.faction, true)) continue;  // not where another side lives
                const double d = distance(zone.center, at);
                if (d <= best) {
                    best = d;
                    who = static_cast<int>(z);
                }
            }
            best = balance_.postRetakeReach;
        }
        if (who < 0) {  // nobody near to take it: it waits another day
            c.retakeAt = now_ + 24.0;
            ++i;
            continue;
        }
        const double turnBack = c.menComing;
        returnTroops(turnBack);
        Checkpoint theirs = c;
        theirs.faction = zones[static_cast<std::size_t>(who)].faction;
        theirs.zone = who;
        theirs.unclaimed = false;
        theirs.lostTo.clear();
        theirs.menAt = 0.0;
        theirs.menComing = 0.0;
        theirs.troops = 0.0;
        const NodeIndex node = c.node;
        cps.erase(cps.begin() + static_cast<std::ptrdiff_t>(i));
        threat_.enemyPosts().push_back(theirs);
        rebuildThreat();
        emitPost(EventType::PostRetaken, node, theirs.faction, false, turnBack);
    }
}

void LogisticsSim::saveV36(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& c : threat_.checkpoints()) n += c.unclaimed ? 1 : 0;
    w.u32(n);
    for (const auto& c : threat_.checkpoints()) {
        if (!c.unclaimed) continue;
        w.str(graph_.node(c.node).id);
        w.str(c.lostTo);
        w.f64(c.retakeAt);
        w.f64(c.menAt);
        w.f64(c.menComing);
    }
}

bool LogisticsSim::loadV36(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id, lostTo;
        double retakeAt = 0.0, menAt = 0.0, menComing = 0.0;
        if (!r.str(id, 128) || !r.str(lostTo, 64) || !r.f64(retakeAt) || !r.f64(menAt) || !r.f64(menComing)) return false;
        const NodeIndex node = graph_.find(id);
        for (auto& c : threat_.checkpoints())
            if (c.node == node && node != kInvalidNode) {
                c.unclaimed = true;
                c.lostTo = lostTo;
                c.retakeAt = retakeAt;
                c.menAt = menAt;
                c.menComing = menComing;
            }
    }
    return true;
}

// v37: places whose people are all gone outdoors though the game never called them cleared.
void LogisticsSim::saveV37(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& s : sites_) n += s.peopleGone ? 1u : 0u;
    w.u32(n);
    for (const auto& s : sites_)
        if (s.peopleGone) w.str(s.id);
}

bool LogisticsSim::loadV37(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 10000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        if (!r.str(id, 256)) return false;
        for (auto& s : sites_)
            if (sameId(s.id, id)) s.peopleGone = true;
    }
    return true;
}

std::optional<double> LogisticsSim::ourHeadingOf(Vec2 from) const {
    std::optional<Vec2> best;
    auto consider = [&](Vec2 p) {
        if (distance(p, from) >= 1.0 && (!best || distance(p, from) < distance(*best, from))) best = p;
    };
    for (const auto& z : threat_.zones())
        if (z.playerHeld && !z.skipped) consider(z.center);
    for (NodeIndex n : ownedSettlements()) consider(graph_.node(n).pos);
    if (!best) return std::nullopt;
    const double h = std::atan2(best->x - from.x, best->y - from.y) * 180.0 / 3.14159265358979323846;
    return h < 0.0 ? h + 360.0 : h;
}

std::vector<Footprint> LogisticsSim::yardsNear(Vec2 p, double r) const {
    std::vector<Footprint> out;
    auto square = [&](Vec2 c, double half) {
        Footprint f;
        f.center = c;
        f.halfX = f.halfY = half;
        f.zMin = -1e9;
        f.zMax = 1e9;
        out.push_back(f);
    };
    for (const auto& s : sites_) {
        if (s.skipped || s.native.empty() || s.cleared() || s.off() || !isFriendlyNative(s.native)) continue;
        if (distance(s.pos, p) > r + 4000.0) continue;
        square(s.pos, 350.0);
        for (const Vec2& q : s.people)
            if (distance(q, p) <= r + 300.0) square(q, 220.0);
    }
    return out;
}

// The places are worked out once for every sector and kept while the sectors, places and roads
// stay as they are (restoreHeld asks it for every thing within reach on every pass; worked out
// each time it walked every place, road node and sector for each sector we hold).
void LogisticsSim::refreshPlaceCache() const {
    const auto& zones = threat_.zones();
    double key = static_cast<double>(zones.size()) * 1e9 + static_cast<double>(sites_.size()) * 1e6 +
                 static_cast<double>(graph_.nodeCount()) * 1e3;
    for (const auto& s : sites_) key += s.pos.x * 1e-3 + s.pos.y * 1e-4 + (s.skipped ? 7.0 : 0.0);
    for (const auto& z : zones) key += z.center.x * 1e-5 + z.center.y * 1e-6 + z.radius * 1e-7;
    if (placeCacheReady_ && key == placeCacheKey_) return;
    placeCacheKey_ = key;
    placeCacheReady_ = true;
    // each sector's lairs' Locations (sitePlaceOfZone, one walk of the road nodes)
    std::vector<std::vector<const std::string*>> lairLocations(zones.size());
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        if (graph_.node(n).location.empty()) continue;
        const int zi = zoneOfLair(n);
        if (zi >= 0 && static_cast<std::size_t>(zi) < zones.size())
            lairLocations[static_cast<std::size_t>(zi)].push_back(&graph_.node(n).location);
    }
    ownPlaceCache_.assign(zones.size(), -1);
    for (std::size_t zi = 0; zi < zones.size(); ++zi) {
        const auto& z = zones[zi];
        int own = -1, byLocation = -1;
        double best = 2500.0;
        for (std::size_t s = 0; s < sites_.size() && byLocation < 0; ++s) {
            const Site& site = sites_[s];
            if (site.skipped) continue;
            if (!site.location.empty()) {
                bool same = sameId(site.location, z.location);
                for (const std::string* loc : lairLocations[zi]) same = same || sameId(*loc, site.location);
                if (same) {
                    byLocation = static_cast<int>(s);
                    break;
                }
            }
            const double d = distance(site.pos, z.center);
            if (d < best) {
                best = d;
                own = static_cast<int>(s);
            }
        }
        ownPlaceCache_[zi] = byLocation >= 0 ? byLocation : own;
    }
    nodePlaceCache_.assign(graph_.nodeCount(), -2);  // -2: not worked out yet
}

int LogisticsSim::ownPlaceOfZone(int zone) const {
    if (zone < 0 || static_cast<std::size_t>(zone) >= threat_.zones().size()) return -1;
    refreshPlaceCache();
    return ownPlaceCache_[static_cast<std::size_t>(zone)];
}

int LogisticsSim::placeOfNode(NodeIndex n) const {
    if (n >= graph_.nodeCount()) return -1;
    refreshPlaceCache();
    if (nodePlaceCache_[n] == -2) nodePlaceCache_[n] = findPlaceOfNode(n);
    return nodePlaceCache_[n];
}

int LogisticsSim::findPlaceOfNode(NodeIndex n) const {
    const RoadNode& node = graph_.node(n);
    int own = -1;
    double best = 1500.0;
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (sites_[s].skipped) continue;
        if (!node.location.empty() && sameId(sites_[s].location, node.location)) return static_cast<int>(s);
        const double d = distance(sites_[s].pos, node.pos);
        if (d < best) {
            best = d;
            own = static_cast<int>(s);
        }
    }
    return own;
}

CampOrder LogisticsSim::campOrderFor(int zone, int maxMen, int menShown) const {
    CampOrder o;
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return o;
    const auto& z = zones[static_cast<std::size_t>(zone)];
    const auto& b = balance_;
    o.center = z.center;
    o.reach = b.campReach;
    o.enemyHeading = frontHeadingOf(z.center);
    const double garrison = menShown >= 0 ? static_cast<double>(menShown) : z.garrison;
    const int men = std::clamp(static_cast<int>(std::ceil(garrison)), 0, std::max(0, maxMen));
    o.watches = men <= 0 ? 0 : std::clamp(static_cast<int>(std::ceil(men / std::max(1.0, b.campMenPerWatch))), 1, b.campMaxWatches);
    // a bedroll for each man off watch, a tent over every campMenPerTent of them (beds go
    // under the tents first: no tent stands empty)
    const int sleepers = std::max(0, men - o.watches);
    o.beds = std::clamp(sleepers, 0, b.campMaxBeds);
    o.tents = o.beds >= 2 ? std::clamp(static_cast<int>(o.beds / std::max(1.0, b.campMenPerTent)), 0, b.campMaxTents) : 0;
    double maxStage = 0.0;
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (sites_[s].skipped) continue;
        const bool inZone = s < siteZone_.size() ? (siteZone_[s] == zone) : (distance(sites_[s].pos, z.center) <= z.radius);
        if (inZone) maxStage = std::max(maxStage, sites_[s].stage);
    }
    o.stage = maxStage;
    const int stageCrateBoost = maxStage >= 1.5 ? 2 : 0;
    const int stageBarrierBoost = maxStage >= 1.5 ? 2 : 0;
    o.crates = std::clamp(1 + o.tents + stageCrateBoost, 0, b.campMaxCrates + stageCrateBoost);
    o.barriers = o.watches * 2 + (o.enemyHeading ? 3 : 0) + stageBarrierBoost;
    o.workers = std::clamp(static_cast<int>(captivesIn(zone)), 0, 4);
    o.tables = (men >= 3 && maxStage >= 0.5) ? 1 : 0;
    o.seats = men >= 2 ? std::min(3, 1 + men / 3) : 0;
    o.lights = men >= 1 ? (maxStage >= 1.5 ? 2 : 1) : 0;
    o.dressing = men >= 2 ? (maxStage >= 1.0 ? 3 : 1) : 0;
    o.flag = true;
    o.fire = men > 0;
    std::uint64_t seed = 1469598103934665603ull;  // FNV-1a of the sector's id
    for (char c : z.id) seed = (seed ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    o.seed = seed;
    // the sector's own place: its name and role are the camp's lore (camp_mind.hpp)
    const int ownIndex = ownPlaceOfZone(zone);
    const Site* own = ownIndex >= 0 ? &sites_[static_cast<std::size_t>(ownIndex)] : nullptr;
    if (own) {
        o.placeName = own->name;
        if (own->role != SiteRole::None) o.siteRole = siteRoleName(own->role);
        o.biome = biomeName(own->biome);
        o.siteId = own->id;
    }
    // the Minutemen's standing: how many settlements are ours, the Castle among them
    o.settlements = static_cast<int>(ownedSettlements_.size());
    const NodeIndex castle = graph_.find(b.artilleryNode);
    o.castleHeld = castle != kInvalidNode &&
                   std::find(ownedSettlements_.begin(), ownedSettlements_.end(), castle) != ownedSettlements_.end();
    return o;
}

}  // namespace dplc
