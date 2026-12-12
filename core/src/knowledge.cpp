#include "dplc/sim.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

namespace dplc {

namespace {
constexpr std::size_t noSite = std::numeric_limits<std::size_t>::max();
constexpr auto heard = KnowledgeLevel::Heard;
constexpr auto found = KnowledgeLevel::Found;
constexpr auto scouted = KnowledgeLevel::Scouted;
}

std::string_view LogisticsSim::placeLocation(PlaceKind kind, std::size_t index) const {
    if (kind == PlaceKind::Site) return sites_[index].location;
    if (kind == PlaceKind::Node) return graph_.node(static_cast<NodeIndex>(index)).location;
    const auto& zone = threat_.zones()[index];
    if (!zone.location.empty()) return zone.location;
    // Older sectors often take their Location from the road graph.
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        const auto& node = graph_.node(n);
        if (!node.location.empty() && (sameId(node.zone, zone.id) || sameId(node.id, zone.id))) return node.location;
    }
    return {};
}

bool LogisticsSim::matchesPlace(PlaceKind kind, std::size_t index, std::size_t si, std::string_view location) const {
    const auto& site = sites_[si];
    if (site.skipped) return false;
    if (kind == PlaceKind::Site) return si == index;
    if (!location.empty() && sameId(location, site.location)) return true;
    if (kind == PlaceKind::Node) {
        const auto& node = graph_.node(static_cast<NodeIndex>(index));
        return sameId(node.id, site.id) || distance(node.pos, site.pos) <= 1.0;
    }
    const auto& zone = threat_.zones()[index];
    return distance(zone.center, site.pos) <= 1.0;
}

std::string LogisticsSim::placeKey(PlaceKind kind, std::size_t index) const {
    if (kind == PlaceKind::Site) return idKey(sites_[index].id);
    if (kind == PlaceKind::Sector) return "sector/" + idKey(threat_.zones()[index].id);
    return "node/" + idKey(graph_.node(static_cast<NodeIndex>(index)).id);
}

std::size_t LogisticsSim::mainSite(PlaceKind kind, std::size_t index) const {
    const auto pos = kind == PlaceKind::Sector ? threat_.zones()[index].center : graph_.node(static_cast<NodeIndex>(index)).pos;
    const auto location = placeLocation(kind, index);
    std::size_t best = noSite;
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        const double d = distance(pos, sites_[s].pos);
        if (d < nearest && matchesPlace(kind, index, s, location)) {
            best = s;
            nearest = d;
        }
    }
    return best;
}

PlaceKnowledge LogisticsSim::placeKnowledge(PlaceKind kind, std::size_t index) const {
    const auto& zones = threat_.zones();
    if ((kind == PlaceKind::Site && (index >= sites_.size() || sites_[index].skipped)) ||
        (kind == PlaceKind::Sector && (index >= zones.size() || zones[index].skipped)) ||
        (kind == PlaceKind::Node && index >= graph_.nodeCount())) return {};

    PlaceKnowledge best;
    const auto read = [&](PlaceKind type, std::size_t i) {
        auto it = knownPlaces_.find(placeKey(type, i));
        if (it != knownPlaces_.end()) {
            auto knowledge = it->second;
            if (knowledge.scoutedUntil > now_) knowledge.level = scouted;
            if (knowledge.level > best.level ||
                (knowledge.level == best.level && best.reportedHolder.empty() && !knowledge.reportedHolder.empty()))
                best = std::move(knowledge);
        }
        if (type == PlaceKind::Site && sites_[i].owner == "us" && best.level < found)
            best = {found, "Held by our troops", {}, sites_[i].since};
    };

    read(kind, index);
    if (kind != PlaceKind::Site) {
        const auto location = placeLocation(kind, index);
        for (std::size_t s = 0; s < sites_.size(); ++s)
            if (matchesPlace(kind, index, s, location)) read(PlaceKind::Site, s);
    }
    if (kind == PlaceKind::Sector && zones[index].playerHeld && best.level < found)
        best = {found, "Held by our troops", {}, -1.0};
    if (kind == PlaceKind::Node &&
        std::find(ownedSettlements_.begin(), ownedSettlements_.end(), static_cast<NodeIndex>(index)) != ownedSettlements_.end() &&
        best.level < found)
        best = {found, "Our settlement", {}, -1.0};
    if (kind == PlaceKind::Node && best.level < found &&
        std::any_of(threat_.checkpoints().begin(), threat_.checkpoints().end(),
                    [&](const Checkpoint& cp) { return cp.node == index; }))
        best = {found, "Our checkpoint", {}, -1.0};

    const Vec2 pos = kind == PlaceKind::Site ? sites_[index].pos :
                     kind == PlaceKind::Sector ? zones[index].center : graph_.node(static_cast<NodeIndex>(index)).pos;
    const bool secret = kind == PlaceKind::Site && sites_[index].secret;
    if (!secret && (watchCovers(pos) || footholdNear(pos, balance_.intelRange))) {
        if (best.level == KnowledgeLevel::Unknown) best.source = "Reported by a lookout";
        best.level = scouted;
    }
    return best;
}

void LogisticsSim::rememberPlace(const std::string& key, KnowledgeLevel level, std::string_view source,
                                 std::string_view holder, GameHours until, bool legacy) {
    if (key.empty() || level == KnowledgeLevel::Unknown) return;
    auto [it, inserted] = knownPlaces_.try_emplace(key);
    auto& place = it->second;
    const bool newHolder = !holder.empty() && place.reportedHolder != holder && level >= place.level;
    if (!inserted && level <= place.level && until <= place.scoutedUntil && !newHolder) return;
    if (inserted) {
        place.source = source;
        place.learnedAt = legacy ? -1.0 : now_;
    }
    place.level = std::max(place.level, std::min(level, found));
    place.scoutedUntil = std::max(place.scoutedUntil, until);
    if (newHolder) place.reportedHolder = holder;
    ++knowledgeRevision_;
}

void LogisticsSim::learnSite(std::string_view id, KnowledgeLevel level, std::string_view source, std::string_view holder) {
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (!sites_[s].skipped && sameId(sites_[s].id, id)) {
            if (sites_[s].secret) return;
            const GameHours until = level == scouted ? now_ + balance_.intelDays * 24.0 : 0.0;
            rememberPlace(placeKey(PlaceKind::Site, s), level, source, holder, until);
            return;
        }
    }
}

void LogisticsSim::learnSector(int zone, KnowledgeLevel level, std::string_view source) {
    if (zone < 0 || static_cast<std::size_t>(zone) >= threat_.zones().size() || threat_.zones()[zone].skipped) return;
    const auto site = mainSite(PlaceKind::Sector, static_cast<std::size_t>(zone));
    const auto key = site == noSite ? placeKey(PlaceKind::Sector, zone) : placeKey(PlaceKind::Site, site);
    const GameHours until = level == scouted ? now_ + balance_.intelDays * 24.0 : 0.0;
    rememberPlace(key, level, source, {}, until);
}

void LogisticsSim::scoutSector(int zone, std::string_view source) { learnSector(zone, scouted, source); }

void LogisticsSim::revealSite(const std::string& id) {
    for (std::size_t s = 0; s < sites_.size(); ++s) {
        if (!sites_[s].skipped && sameId(sites_[s].id, id)) {
            rememberPlace(placeKey(PlaceKind::Site, s), found, "Pip-Boy map");
            return;
        }
    }
}

bool LogisticsSim::isSiteKnown(std::size_t site) const { return placeKnowledge(PlaceKind::Site, site).level >= heard; }

bool LogisticsSim::isSiteKnown(const std::string& id) const {
    for (std::size_t s = 0; s < sites_.size(); ++s)
        if (sameId(sites_[s].id, id)) return isSiteKnown(s);
    return false;
}

void LogisticsSim::discoverGround(Vec2 pos) {
    if (lastDiscoverySpot_ && distance(*lastDiscoverySpot_, pos) < balance_.knowledgeWalkStep) return;
    lastDiscoverySpot_ = pos;
    const auto cell = std::make_pair(static_cast<int>(std::floor(pos.x / 4096.0)), static_cast<int>(std::floor(pos.y / 4096.0)));
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        const auto& s = sites_[i];
        if (s.skipped || s.off() || s.secret) continue;
        const bool inGrounds = std::find(s.grounds.begin(), s.grounds.end(), cell) != s.grounds.end();
        const bool nearMarker = s.grounds.empty() && distance(pos, s.pos) <= (s.reach > 0.0 ? s.reach : balance_.nativeReach);
        if (inGrounds || nearMarker) rememberPlace(placeKey(PlaceKind::Site, i), found, "Visited");
    }
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        if (distance(pos, graph_.node(n).pos) <= balance_.nativeReach)
            rememberPlace(placeKey(PlaceKind::Node, n), found, "Visited");
    }
}

void LogisticsSim::discoverLocation(std::string_view location) {
    if (location.empty()) return;
    for (std::size_t i = 0; i < sites_.size(); ++i)
        if (!sites_[i].skipped && sameId(location, sites_[i].location))
            rememberPlace(placeKey(PlaceKind::Site, i), found, "Visited");
}

Vec2 LogisticsSim::reportedPosition(Vec2 pos, KnowledgeLevel level) const {
    const double grid = balance_.knowledgeGrid;
    if (level != heard || grid <= 0.0) return pos;
    return {(std::floor(pos.x / grid) + 0.5) * grid, (std::floor(pos.y / grid) + 0.5) * grid};
}

std::string LogisticsSim::nodeDisplayName(NodeIndex node) const {
    if (placeKnowledge(PlaceKind::Node, node).level >= heard) return graph_.node(node).name;
    return "an unknown place";
}

std::string LogisticsSim::attackOrigin(int zone, Vec2 destination) const {
    if (zone < 0 || static_cast<std::size_t>(zone) >= threat_.zones().size()) return "from an unknown place";
    if (placeKnowledge(PlaceKind::Sector, zone).level >= heard) return "from " + zoneName(zone);
    constexpr std::array directions{"east", "north-east", "north", "north-west", "west", "south-west", "south", "south-east"};
    const auto source = threat_.zones()[zone].center;
    const auto octant = static_cast<int>(std::lround(std::atan2(source.y - destination.y, source.x - destination.x) * 4.0 /
                                                     3.141592653589793));
    return std::string("from the ") + directions[(octant + 8) % 8];
}

bool LogisticsSim::knowsOrderTarget(OrderKind kind, const std::string& target) const {
    if (kind == OrderKind::Post)
        if (const auto* camp = campById(target)) return camp->lost();
    if (kind == OrderKind::Liberation || kind == OrderKind::Post)
        return placeKnowledge(PlaceKind::Node, graph_.find(target)).level >= found;
    const int zone = findZone(target);
    return zone >= 0 && placeKnowledge(PlaceKind::Sector, zone).level >= found;
}

void LogisticsSim::learnNearby(Vec2 origin, double range, int count, KnowledgeLevel level,
                              std::string_view source, std::string_view faction) {
    std::vector<std::pair<double, std::size_t>> candidates;
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        const auto& s = sites_[i];
        const double d = distance(s.pos, origin);
        if (!s.skipped && !s.off() && !s.secret && d <= range &&
            (faction.empty() || sameId(s.native, faction)) && placeKnowledge(PlaceKind::Site, i).level < level)
            candidates.emplace_back(d, i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (int i = 0; i < count && static_cast<std::size_t>(i) < candidates.size(); ++i)
        rememberPlace(placeKey(PlaceKind::Site, candidates[i].second), level, source);
}

void LogisticsSim::settlementKnowledge(NodeIndex node) {
    if (isOccupied(node)) return;
    const auto& home = graph_.node(node);
    const auto source = "Told by " + home.name;
    const auto si = mainSite(PlaceKind::Node, node);
    rememberPlace(si == noSite ? placeKey(PlaceKind::Node, node) : placeKey(PlaceKind::Site, si), found, "Our settlement");
    learnNearby(home.pos, balance_.knowledgeReportRange, balance_.knowledgeReportCount, heard, source);
    if (briefedAtFirstSettlement_) return;
    std::vector<std::tuple<bool, double, int>> candidates;
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const double d = distance(home.pos, z.center);
        if (!z.skipped && !z.playerHeld && !z.vacant && z.activity > 0.0 && d <= balance_.knowledgeStarterRange &&
            balance_.doctrine(z.faction).roaming <= 0.0 && mainSite(PlaceKind::Sector, i) != noSite) {
            const auto dest = orderTargetNode(OrderKind::Assault, z.id);
            if (dest != kInvalidNode && dest != node) {
                const bool reachable = planRoute(home.id, graph_.node(dest).id, CarrierKind::Brahmin).has_value();
                candidates.emplace_back(!reachable, d, static_cast<int>(i));
            }
        }
    }
    std::sort(candidates.begin(), candidates.end());
    for (int i = 0; i < balance_.knowledgeStarterCount && static_cast<std::size_t>(i) < candidates.size(); ++i)
        learnSector(std::get<2>(candidates[i]), found, source);
    briefedAtFirstSettlement_ = static_cast<int>(candidates.size()) >= balance_.knowledgeStarterCount;
}

void LogisticsSim::learnFromJourney(const Caravan& caravan) {
    if (caravan.march || caravan.route.steps.empty()) return;
    std::vector<std::pair<double, std::size_t>> reports;
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        const auto& s = sites_[i];
        if (s.skipped || s.off() || s.secret || isSiteKnown(i)) continue;
        double nearest = balance_.intelRange;
        for (const auto& step : caravan.route.steps) {
            const Vec2 a = graph_.node(step.from).pos, b = graph_.node(step.to).pos;
            const double dx = b.x - a.x, dy = b.y - a.y;
            const double length2 = dx * dx + dy * dy;
            const double t = length2 > 0.0 ? std::clamp(((s.pos.x - a.x) * dx + (s.pos.y - a.y) * dy) / length2, 0.0, 1.0) : 0.0;
            nearest = std::min(nearest, distance(s.pos, {a.x + t * dx, a.y + t * dy}));
        }
        if (nearest < balance_.intelRange) reports.emplace_back(nearest, i);
    }
    std::sort(reports.begin(), reports.end());
    for (int i = 0; i < balance_.knowledgeReportCount && static_cast<std::size_t>(i) < reports.size(); ++i)
        rememberPlace(placeKey(PlaceKind::Site, reports[i].second), heard, "Heard from convoy traders");
}

void LogisticsSim::updateLookoutKnowledge() {
    if (now_ < nextLookoutReport_) return;
    nextLookoutReport_ = now_ + balance_.knowledgeLookoutHours;
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        const auto& s = sites_[i];
        if (s.skipped || s.off() || s.secret) continue;
        if (s.owner == "us") rememberPlace(placeKey(PlaceKind::Site, i), found, "Held by our troops");
        else if (watchCovers(s.pos) || footholdNear(s.pos, balance_.intelRange) ||
                 std::any_of(threat_.checkpoints().begin(), threat_.checkpoints().end(), [&](const Checkpoint& cp) {
                     return cp.manned() && cp.node < graph_.nodeCount() &&
                            distance(graph_.node(cp.node).pos, s.pos) <= balance_.intelRange;
                 })) rememberPlace(placeKey(PlaceKind::Site, i), found, "Reported by a lookout");
    }
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.skipped && (watchCovers(z.center) || footholdNear(z.center, balance_.intelRange)))
            learnSector(static_cast<int>(i), found, "Reported by a lookout");
    }
}

void LogisticsSim::migratePlaceKnowledge() {
    const auto& zones = threat_.zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        const GameHours until = i < legacyIntelUntil_.size() ? legacyIntelUntil_[i] : 0.0;
        const bool fought = z.vacant || z.suppression > 0.0 || z.strayUntil > 0.0 || z.modifier < 1.0 ||
            std::any_of(battles_.begin(), battles_.end(), [&](const Battle& b) { return b.zone == static_cast<int>(i); });
        if (!z.skipped && (z.playerHeld || fought || until > 0.0)) {
            const auto site = mainSite(PlaceKind::Sector, i);
            const auto key = site == noSite ? placeKey(PlaceKind::Sector, i) : placeKey(PlaceKind::Site, site);
            rememberPlace(key, found, until > 0.0 ? "Earlier reconnaissance" : "Earlier campaign", {}, until, true);
        }
    }
    legacyIntelUntil_.clear();
    for (const auto& c : caravans_) {
        if (!c.march) continue;
        const int zone = findZone(c.marchTarget);
        if (zone >= 0) learnSector(zone, found, "Earlier campaign");
    }
}

void LogisticsSim::saveV45(ByteWriter& w) const {
    w.u8(briefedAtFirstSettlement_ ? 1 : 0);
    w.u32(static_cast<std::uint32_t>(knownPlaces_.size()));
    for (const auto& [key, k] : knownPlaces_) {
        w.str(key);
        w.u8(static_cast<std::uint8_t>(k.level));
        w.str(k.source);
        w.str(k.reportedHolder);
        w.f64(k.learnedAt);
        w.f64(k.scoutedUntil);
    }
    const auto assignments = std::count_if(spyJobs_.begin(), spyJobs_.end(), [](const SpyJob& job) { return !job.site.empty(); });
    w.u32(static_cast<std::uint32_t>(assignments));
    for (const auto& j : spyJobs_) if (!j.site.empty()) {
        w.u32(j.agent);
        w.str(j.site);
    }
}

bool LogisticsSim::loadV45(ByteReader& r) {
    std::uint8_t briefed = 0;
    std::uint32_t count = 0;
    if (!r.u8(briefed) || briefed > 1 || !r.count(count, 10000)) return false;
    briefedAtFirstSettlement_ = briefed != 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::string key;
        PlaceKnowledge k;
        std::uint8_t level = 0;
        if (!r.str(key, 256) || key.empty() || !r.u8(level) || level < 1 || level > 2 ||
            !r.str(k.source, 256) || !r.str(k.reportedHolder, 128) || !r.f64(k.learnedAt) ||
            !r.f64(k.scoutedUntil) || !std::isfinite(k.learnedAt) || !std::isfinite(k.scoutedUntil)) return false;
        k.level = static_cast<KnowledgeLevel>(level);
        const auto prefix = key.find('/');
        if (prefix == std::string::npos) key = idKey(key);
        else key = key.substr(0, prefix + 1) + idKey(std::string_view(key).substr(prefix + 1));
        knownPlaces_.insert_or_assign(std::move(key), std::move(k));
    }
    if (!r.count(count, 10000)) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t agent = 0;
        std::string site;
        if (!r.u32(agent) || !r.str(site, 256)) return false;
        for (auto& j : spyJobs_) if (j.agent == agent && j.mission == SpyMission::Recon) j.site = idKey(site);
    }
    ++knowledgeRevision_;
    return true;
}

void LogisticsSim::saveV46(ByteWriter& w) const {
    w.u32(static_cast<std::uint32_t>(toldSettlements_.size()));
    for (const auto& id : toldSettlements_) w.str(id);
    const auto& zones = threat_.zones();
    w.u32(static_cast<std::uint32_t>(
        std::count_if(zones.begin(), zones.end(), [](const InfluenceZone& z) { return z.heldElsewhere; })));
    for (const auto& z : zones)
        if (z.heldElsewhere) w.str(z.id);
}

bool LogisticsSim::loadV46(ByteReader& r) {
    std::uint32_t count = 0;
    if (!r.count(count, 10000)) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::string id;
        if (!r.str(id, 256)) return false;
        toldSettlements_.insert(idKey(id));
    }
    if (!r.count(count, 10000)) return false;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::string id;
        if (!r.str(id, 256)) return false;
        const int zone = findZone(id);
        if (zone >= 0) threat_.zones()[static_cast<std::size_t>(zone)].heldElsewhere = true;
    }
    return true;
}

}  // namespace dplc
