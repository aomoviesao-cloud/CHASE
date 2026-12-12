// Another mod's war beside ours (Sim Settlements 2): people it moves into a place, land the
// player holds through it, and fights it runs. One war: a place is fought over by one of the
// two systems at a time. The game layer says what is so now; nothing here knows the mod.
#include "dplc/sim.hpp"

#include <algorithm>

namespace dplc {

void LogisticsSim::resetOtherWar() {
    for (auto& s : sites_) {
        if (!s.guests) continue;
        s.native = s.homeNative;
        s.homeNative.clear();
        s.guests = false;
    }
    for (auto& z : threat_.zones()) z.guests = false;
    for (auto& g : guestBases_) g.active = false;
    otherWarLand_.clear();
    otherWarFights_.clear();
    otherWarRaids_ = false;
}

void LogisticsSim::setGuestActive(std::size_t base, bool active) {
    if (base >= guestBases_.size() || guestBases_[base].active == active) return;
    auto& guest = guestBases_[base];
    const auto it = std::find_if(sites_.begin(), sites_.end(), [&](const Site& s) { return sameId(s.id, guest.site); });
    if (it == sites_.end() || it->skipped) return;
    auto& zones = threat_.zones();
    int zone = -1;
    for (std::size_t i = 0; i < zones.size() && zone < 0; ++i) {
        const auto location = placeLocation(PlaceKind::Sector, i);
        if (!location.empty() && sameId(location, it->location)) zone = static_cast<int>(i);
    }
    // A fight of ours for the place is fought out first; the next look settles it.
    if (active && zone >= 0 && zoneInBattle(zone)) return;
    guest.active = active;
    if (active) {
        it->homeNative = it->native;
        it->native = guest.people;
    } else {
        it->native = it->homeNative;
        it->homeNative.clear();
    }
    it->guests = active;
    if (zone >= 0) zones[static_cast<std::size_t>(zone)].guests = active;
    markProvincesStale();
    updateZoneActivity();
    rebuildThreat();
}

void LogisticsSim::setOtherWarLand(const std::vector<std::string>& locations) {
    otherWarLand_.clear();
    for (const auto& l : locations) otherWarLand_.insert(idKey(l));
    auto& zones = threat_.zones();
    bool changed = false;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        auto& z = zones[i];
        const int zi = static_cast<int>(i);
        if (z.skipped) continue;
        const auto location = placeLocation(PlaceKind::Sector, i);
        const bool held = !location.empty() && otherWarLand_.count(idKey(location)) > 0;
        if (held && !z.playerHeld && !z.guests) {
            // a settlement of ours on the same Location already makes the sector harmless
            const bool settlement = std::any_of(ownedSettlements_.begin(), ownedSettlements_.end(), [&](NodeIndex n) {
                return n < graph_.nodeCount() && sameId(graph_.node(n).location, location);
            });
            if (settlement || zoneInBattle(zi)) continue;
            learnSector(zi, KnowledgeLevel::Found, "Held by our people");
            z.vacant = false;
            z.playerHeld = true;
            z.heldElsewhere = true;
            z.underAttack = false;
            z.sweepPending = false;
            z.strayUntil = 0.0;
            lastSalvage_ = {};
            z.modifier = balance_.doctrine(z.faction).residual;
            updateZoneActivity();
            rebuildThreat();
            SimEvent e;  // that mod has told the player already: no notice of ours ("occupied")
            e.type = EventType::ZoneTaken;
            e.time = now_;
            e.zone = zi;
            e.pos = z.center;
            e.faction = z.faction;
            e.note = "occupied";
            emit(std::move(e));
            changed = true;
        } else if (!held && z.heldElsewhere) {
            if (zoneInBattle(zi)) continue;
            z.heldElsewhere = false;
            if (z.playerHeld) {
                manpower_ += z.garrison;
                z.garrison = 0.0;
                loseZone(zi, false);
            }
            changed = true;
        }
    }
    if (changed) markProvincesStale();
}

void LogisticsSim::setOtherWarFights(const std::vector<std::string>& locations) {
    otherWarFights_.clear();
    for (const auto& l : locations) otherWarFights_.insert(idKey(l));
}

bool LogisticsSim::leftToOtherWar(int zone) const {
    const auto& zones = threat_.zones();
    if (zone < 0 || static_cast<std::size_t>(zone) >= zones.size()) return false;
    if (zones[static_cast<std::size_t>(zone)].heldElsewhere) return true;  // also before the first look after a load
    if (otherWarLand_.empty() && otherWarFights_.empty()) return false;
    const auto location = placeLocation(PlaceKind::Sector, static_cast<std::size_t>(zone));
    if (location.empty()) return false;
    const auto key = idKey(location);
    return otherWarLand_.count(key) > 0 || otherWarFights_.count(key) > 0;
}

bool LogisticsSim::siteLeftToOtherWar(const Site& site) const {
    if (!site.location.empty() && otherWarLand_.count(idKey(site.location)) > 0) return true;
    const auto& zones = threat_.zones();
    return std::any_of(zones.begin(), zones.end(), [&](const InfluenceZone& z) {
        return z.heldElsewhere && distance(z.center, site.pos) <= z.radius;
    });
}

bool LogisticsSim::settlementLeftToOtherWar(NodeIndex node) const {
    if (otherWarRaids_) return true;
    if (node >= graph_.nodeCount() || otherWarFights_.empty()) return false;
    const auto& location = graph_.node(node).location;
    return !location.empty() && otherWarFights_.count(idKey(location)) > 0;
}

}  // namespace dplc
