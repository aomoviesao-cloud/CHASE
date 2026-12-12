// Restoring places we hold (save v38): things put back one at a time by a work crew, with
// materials that convoys bring.
//
// The rule: a place we hold (a sector, foothold, post or settlement of ours round it) whose
// restore.json things are not all back gets a crew. Every restoreHoursPerItem the crew puts
// back the next thing (flags by statues first, then boarded floors, lamps, paintings) if the
// materials it takes are on hand there (the game's own workshop costs) and no fight is near.
// C.H.A.S.E. sends what the next few things need from the reserve our settlements gather, on
// a convoy that can be ambushed like any other; the player can bring wood, steel, glass,
// copper or cloth on a convoy of his own. A place lost keeps what was put back (hidden while
// it is theirs) and its materials.

#include <algorithm>
#include <cmath>

#include "dplc/sim.hpp"

namespace dplc {

namespace {
constexpr double kOwnReach = 2500.0;  // as stepProvinces: a place this close to our settlement is ours
constexpr const char* kMaterialNames[MaterialCount] = {"Wood", "Steel", "Glass", "Copper", "Cloth"};
constexpr const char* kKindNames[RestoreKindCount] = {"flags", "boards", "lamps", "paintings", "debris", "fittings"};
constexpr const char* kKindIds[RestoreKindCount] = {"statue", "boards", "lamp", "painting", "debris", "furniture"};
// The crew's own order when the player has said nothing: flags by the statues, then the mess
// cleared, the floors boarded, the furniture set right, the lights, the pictures.
constexpr int kCrewOrder[RestoreKindCount] = {RestoreStatue, RestoreDebris, RestoreBoards, RestoreFurniture, RestoreLamp, RestorePainting};

bool listed(const std::vector<RestoreItemId>& v, int kind, int ordinal) {
    for (const auto& i : v)
        if (i.kind == kind && i.ordinal == ordinal) return true;
    return false;
}

void unlist(std::vector<RestoreItemId>& v, RestoreItemId item) {
    v.erase(std::remove(v.begin(), v.end(), item), v.end());
}
}  // namespace

bool RestorePlace::isBack(int kind, int ordinal) const {
    if (kind < 0 || kind >= RestoreKindCount || ordinal < 0) return false;
    const auto& b = back[static_cast<std::size_t>(kind)];
    return static_cast<std::size_t>(ordinal) < b.size() && b[static_cast<std::size_t>(ordinal)] != 0;
}

bool RestorePlace::isSkipped(int kind, int ordinal) const { return listed(skipped, kind, ordinal); }

void LogisticsSim::syncRestoreItems(RestorePlace& p) {
    for (int k = 0; k < RestoreKindCount; ++k) {
        const auto ki = static_cast<std::size_t>(k);
        auto& b = p.back[ki];
        if (b.size() < static_cast<std::size_t>(p.total[ki])) b.resize(static_cast<std::size_t>(p.total[ki]), 0);
        int have = 0;
        for (const auto v : b) have += v ? 1 : 0;
        // only a count known: the first ones of the kind were the ones put back
        for (std::size_t o = 0; o < b.size() && have < p.done[ki]; ++o)
            if (!b[o]) {
                b[o] = 1;
                ++have;
            }
        p.done[ki] = have;
    }
}

void LogisticsSim::syncRestoreItems() {
    for (auto& [id, p] : restorePlaces_) syncRestoreItems(p);
}

bool LogisticsSim::restoredItem(const std::string& site, int kind, int ordinal) const {
    const RestorePlace* p = restorePlace(site);
    return p && p->isBack(kind, ordinal);
}

RestoreItemId LogisticsSim::nextRestoreItem(const RestorePlace& p) const {
    const auto q = restoreQueue(p, 1);
    return q.empty() ? RestoreItemId{} : q.front();
}

std::vector<RestoreItemId> LogisticsSim::restoreQueue(const RestorePlace& p, int n) const {
    std::vector<RestoreItemId> out;
    if (n <= 0) return out;
    auto todo = [&](int k, int o) {
        return k >= 0 && k < RestoreKindCount && o >= 0 && o < p.total[static_cast<std::size_t>(k)] && !p.isBack(k, o) &&
               !p.isSkipped(k, o) && !listed(out, k, o);
    };
    for (const auto& i : p.first) {
        if (static_cast<int>(out.size()) >= n) return out;
        if (todo(i.kind, i.ordinal)) out.push_back(i);
    }
    for (const int k : kCrewOrder)
        for (int o = 0; o < p.total[static_cast<std::size_t>(k)]; ++o) {
            if (static_cast<int>(out.size()) >= n) return out;
            if (todo(k, o)) out.push_back({k, o});
        }
    return out;
}

bool LogisticsSim::orderRestore(const std::string& site, RestoreItemId item, RestoreOrder order) {
    auto it = restorePlaces_.find(site);
    if (it == restorePlaces_.end() || !item.valid() || item.kind >= RestoreKindCount) return false;
    RestorePlace& p = it->second;
    if (item.ordinal >= p.total[static_cast<std::size_t>(item.kind)]) return false;
    switch (order) {
        case RestoreOrder::First:  // to the front of the list, wanted again if it was left
            unlist(p.skipped, item);
            unlist(p.first, item);
            p.first.insert(p.first.begin(), item);
            break;
        case RestoreOrder::Skip:
            unlist(p.first, item);
            if (!listed(p.skipped, item.kind, item.ordinal)) p.skipped.push_back(item);
            break;
        case RestoreOrder::Unskip:
            unlist(p.skipped, item);
            break;
    }
    p.nextRunAt = std::min(p.nextRunAt, now_);  // what to send is looked at again now
    return true;
}

bool LogisticsSim::restoreCannotFix(const std::string& site, RestoreItemId item) {
    auto it = restorePlaces_.find(site);
    if (it == restorePlaces_.end() || !item.valid() || item.kind >= RestoreKindCount) return false;
    RestorePlace& p = it->second;
    const auto ki = static_cast<std::size_t>(item.kind);
    if (item.ordinal >= p.total[ki]) return false;
    auto& b = p.back[ki];
    const auto o = static_cast<std::size_t>(item.ordinal);
    const bool changed = !listed(p.skipped, item.kind, item.ordinal) || (o < b.size() && b[o]);
    if (o < b.size() && b[o]) {
        b[o] = 0;
        p.done[ki] = std::max(0, p.done[ki] - 1);
    }
    unlist(p.first, item);
    if (!listed(p.skipped, item.kind, item.ordinal)) p.skipped.push_back(item);
    return changed;
}

const char* materialName(int m) { return m >= 0 && m < MaterialCount ? kMaterialNames[m] : ""; }
const char* restoreKindName(int k) { return k >= 0 && k < RestoreKindCount ? kKindNames[k] : ""; }

int restoreKindOf(const std::string& kind) {
    for (int k = 0; k < RestoreKindCount; ++k)
        if (kind == kKindIds[k]) return k;
    return -1;
}

std::array<double, MaterialCount> LogisticsSim::restoreCost(int kind) {
    std::array<double, MaterialCount> c{};
    switch (kind) {
        case RestoreStatue:  // a wall flag: cloth 5
            c[MatCloth] = 5.0;
            break;
        case RestoreBoards:  // a shack floor: wood 8, steel 2
            c[MatWood] = 8.0;
            c[MatSteel] = 2.0;
            break;
        case RestoreLamp:  // a light bulb light: glass 1, copper 1, steel 2
            c[MatGlass] = 1.0;
            c[MatCopper] = 1.0;
            c[MatSteel] = 2.0;
            break;
        case RestorePainting:  // a picture frame: wood 5
            c[MatWood] = 5.0;
            break;
        case RestoreDebris:  // rubble carried out: hands, no materials
            break;
        case RestoreFurniture:  // a broken fitting (terminal, light, pipe) set right: steel 2, copper 1
            c[MatSteel] = 2.0;
            c[MatCopper] = 1.0;
            break;
        default:
            break;
    }
    return c;
}

void LogisticsSim::setRestoreTotals(const std::string& site, int kind, int total) {
    if (site.empty() || kind < 0 || kind >= RestoreKindCount) return;
    auto& p = restorePlaces_[site];
    p.site = site;
    if (const Site* s = this->site(site)) p.pos = s->pos;
    p.total[static_cast<std::size_t>(kind)] = std::max(0, total);
    p.done[static_cast<std::size_t>(kind)] = std::min(p.done[static_cast<std::size_t>(kind)], p.total[static_cast<std::size_t>(kind)]);
    syncRestoreItems(p);
}

const RestorePlace* LogisticsSim::restorePlace(const std::string& site) const {
    const auto it = restorePlaces_.find(site);
    return it == restorePlaces_.end() ? nullptr : &it->second;
}

int LogisticsSim::restoredCount(const std::string& site, int kind) const {
    const RestorePlace* p = restorePlace(site);
    if (!p || kind < 0 || kind >= RestoreKindCount) return 0;
    return p->done[static_cast<std::size_t>(kind)];
}

bool LogisticsSim::restoreHeld(const std::string& site) const {
    const Site* s = this->site(site);
    if (!s || siteLeftToOtherWar(*s)) return false;
    // A settlement with a workbench is where the player (and Sim Settlements) build: our crews
    // stay out of it, whoever holds it (2026-12-04).
    for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
        const RoadNode& node = graph_.node(n);
        if (node.kind != NodeKind::Settlement) continue;
        if (distance(node.pos, s->pos) <= kOwnReach || (!s->location.empty() && sameId(s->location, node.location))) return false;
    }
    // Not the map's colour round it (Site::owner): that is whose ground it stands on, and
    // Commonwealth Bank, Garden Terrace and Weatherby stood on ours with their raiders still
    // outside (2026-12-11). Its own people still there (raiders in East Boston Prep, a town's folk): not ours to put
    // back together, however deep in our ground it stands (2026-12-04: East Boston Prep and
    // Commonwealth Bank were being restored round their raiders).
    if (!s->native.empty() && !s->cleared()) return false;
    // Ours only where our men are: the own place of a sector we hold, or the place a manned post
    // of ours stands at. Standing near our ground is not enough (2026-12-11: Cabot House by a
    // You and What Army 2 camp, Commonwealth Bank inside Faneuil Hall's sector, neither taken).
    const int index = static_cast<int>(s - sites_.data());
    const auto& zones = threat_.zones();
    for (std::size_t z = 0; z < zones.size(); ++z)
        if (!zones[z].skipped && zones[z].playerHeld && !zones[z].heldElsewhere && ownPlaceOfZone(static_cast<int>(z)) == index) return true;
    for (const auto& cp : threat_.checkpoints())
        if (cp.manned() && placeOfNode(cp.node) == index) return true;
    return false;
}

int LogisticsSim::nextRestoreKind(const RestorePlace& p) const { return nextRestoreItem(p).kind; }

void LogisticsSim::addRestoreMaterials(const std::string& site, int material, double amount) {
    if (material < 0 || material >= MaterialCount || amount <= 0.0) return;
    auto it = restorePlaces_.find(site);
    if (it == restorePlaces_.end()) return;
    it->second.stock[static_cast<std::size_t>(material)] += amount;
}

double LogisticsSim::restoreMaterialsOnTheWay(const std::string& site) const {
    double n = 0.0;
    for (const auto& c : caravans_)
        if (c.materialsRun && c.restoreSite == site)
            for (const double m : c.materials) n += m;
    return n;
}

void LogisticsSim::stepRestore(double dt) {
    if (dt <= 0.0) return;
    // Our settlements gather materials.
    int settlements = 0;
    for (const NodeIndex n : ownedSettlements_)
        if (n < graph_.nodeCount() && !isOccupied(n)) ++settlements;
    for (int m = 0; m < MaterialCount; ++m) {
        auto& r = materialsReserve_[static_cast<std::size_t>(m)];
        r = std::min(balance_.restoreReserveCap, r + balance_.materialsPerSettlementDay[static_cast<std::size_t>(m)] * settlements * dt / 24.0);
    }
    for (auto& [id, p] : restorePlaces_) {
        const int next = nextRestoreKind(p);
        p.waiting = false;
        if (next < 0 || !restoreHeld(id)) {
            p.work = 0.0;
            continue;
        }
        bool fighting = false;
        for (const auto& b : battles_)
            fighting |= b.outcome == BattleOutcome::Ongoing && distance(b.pos, p.pos) <= balance_.restoreSafeRange;
        if (fighting) continue;  // the crew keeps its head down
        // The crew works.
        p.work += dt;
        const double per = std::max(0.05, balance_.restoreHoursPerItem);
        while (p.work >= per) {
            const RestoreItemId item = nextRestoreItem(p);
            const int k = item.kind;
            if (k < 0) {
                p.work = 0.0;
                break;
            }
            const auto cost = restoreCost(k);
            bool have = true;
            for (int m = 0; m < MaterialCount; ++m) have &= p.stock[static_cast<std::size_t>(m)] + 1e-9 >= cost[static_cast<std::size_t>(m)];
            if (!have) {
                p.waiting = true;
                p.work = per;  // ready to start the moment the materials come
                break;
            }
            for (int m = 0; m < MaterialCount; ++m) p.stock[static_cast<std::size_t>(m)] -= cost[static_cast<std::size_t>(m)];
            auto& marks = p.back[static_cast<std::size_t>(k)];
            if (static_cast<std::size_t>(item.ordinal) >= marks.size()) marks.resize(static_cast<std::size_t>(item.ordinal) + 1, 0);
            marks[static_cast<std::size_t>(item.ordinal)] = 1;
            unlist(p.first, item);
            auto& done = p.done[static_cast<std::size_t>(k)];
            ++done;
            p.work -= per;
            SimEvent e;
            e.type = EventType::Restored;
            e.time = now_;
            e.pos = p.pos;
            e.note = id;
            e.round = k;
            e.ours = done;
            e.holdHours = p.total[static_cast<std::size_t>(k)];
            emit(std::move(e));
        }
        // C.H.A.S.E. sends what the next few things need, when nothing is on the way already.
        if (now_ < p.nextRunAt || restoreMaterialsOnTheWay(id) > 0.0) continue;
        std::array<double, MaterialCount> need{};
        for (const auto& item : restoreQueue(p, std::max(1, balance_.restoreRunItems))) {
            const auto cost = restoreCost(item.kind);
            for (int m = 0; m < MaterialCount; ++m) need[static_cast<std::size_t>(m)] += cost[static_cast<std::size_t>(m)];
        }
        std::array<double, MaterialCount> send{};
        double total = 0.0;
        bool shortOfNext = false;
        for (int m = 0; m < MaterialCount; ++m) {
            const auto mi = static_cast<std::size_t>(m);
            const double want = std::max(0.0, need[mi] - p.stock[mi]);
            send[mi] = std::floor(std::min(want, materialsReserve_[mi]));
            total += send[mi];
            shortOfNext |= want > 0.0;
        }
        if (!shortOfNext || total < 1.0) {
            p.nextRunAt = now_ + 1.0;  // enough there, or nothing to send: looked at again in an hour
            continue;
        }
        // From our nearest settlement to the road node nearest the place.
        NodeIndex dest = kInvalidNode;
        double bestDest = 0.0;
        for (NodeIndex n = 0; n < graph_.nodeCount(); ++n) {
            if (isOccupied(n)) continue;
            const double d = distance(graph_.node(n).pos, p.pos);
            if (dest == kInvalidNode || d < bestDest) {
                dest = n;
                bestDest = d;
            }
        }
        NodeIndex origin = kInvalidNode;
        double bestOrigin = 0.0;
        for (const NodeIndex n : ownedSettlements_) {
            if (n >= graph_.nodeCount() || isOccupied(n) || n == dest || settlementInBattle(n)) continue;
            const double d = distance(graph_.node(n).pos, p.pos);
            if (origin == kInvalidNode || d < bestOrigin) {
                origin = n;
                bestOrigin = d;
            }
        }
        if (dest == kInvalidNode || origin == kInvalidNode) {
            // our settlement is right there: the crew fetches it itself
            if (dest != kInvalidNode && std::find(ownedSettlements_.begin(), ownedSettlements_.end(), dest) != ownedSettlements_.end()) {
                for (int m = 0; m < MaterialCount; ++m) {
                    const auto mi = static_cast<std::size_t>(m);
                    materialsReserve_[mi] -= send[mi];
                    p.stock[mi] += send[mi];
                }
            }
            p.nextRunAt = now_ + balance_.restoreRunHours;
            continue;
        }
        auto route = planRoute(graph_.node(origin).id, graph_.node(dest).id, CarrierKind::Brahmin);
        if (!route || route->empty()) {
            p.nextRunAt = now_ + 1.0;
            continue;
        }
        const int escortNeed = autoConvoyEscort(*route);
        const double men = static_cast<double>(std::max(0, escortNeed));
        if (escortNeed < 0 || men > autoConvoySpareMen()) {
            p.nextRunAt = now_ + balance_.autoConvoyRetryHours;  // no escort to spare yet
            continue;
        }
        Caravan c;
        c.id = nextCaravanId_++;
        c.label = "building materials";
        c.origin = origin;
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
        c.materialsRun = true;
        c.restoreSite = id;
        for (int m = 0; m < MaterialCount; ++m) {
            const auto mi = static_cast<std::size_t>(m);
            materialsReserve_[mi] -= send[mi];
            c.materials[mi] = send[mi];
        }
        SimEvent e;
        e.type = EventType::Departed;
        e.caravan = c.id;
        e.time = now_;
        e.pos = graph_.node(origin).pos;
        e.node = origin;
        e.note = "building materials for " + id;
        emit(std::move(e));
        ++stats_.dispatched;
        caravans_.push_back(std::move(c));
        p.nextRunAt = now_ + balance_.restoreRunHours;
    }
}

void LogisticsSim::deliverMaterials(Caravan& c, GameHours when) {
    double units = 0.0;
    for (const double m : c.materials) units += m;
    auto it = restorePlaces_.find(c.restoreSite);
    const bool ours = it != restorePlaces_.end() && restoreHeld(c.restoreSite);
    if (ours) {
        for (int m = 0; m < MaterialCount; ++m) it->second.stock[static_cast<std::size_t>(m)] += c.materials[static_cast<std::size_t>(m)];
        ++stats_.delivered;
        // No Delivered event: the game layer would hand its (empty) cargo to a workbench and
        // say "cargo lost" where there is none (2026-12-04: 66 such notices in one play).
        SimEvent e;
        e.type = EventType::MaterialsArrived;
        e.caravan = c.id;
        e.time = when;
        e.pos = it->second.pos;
        e.note = c.restoreSite;
        e.ours = units;
        e.flag = true;
        emit(std::move(e));
    } else {  // the place is not ours any more: the materials go back to the reserve
        for (int m = 0; m < MaterialCount; ++m) {
            auto& r = materialsReserve_[static_cast<std::size_t>(m)];
            r = std::min(balance_.restoreReserveCap, r + c.materials[static_cast<std::size_t>(m)]);
        }
        (void)when;
    }
    returnTroops(c.escortTroops);
    returnSynths(c.escortSynths);
    finished_.push_back(c.id);
}

void LogisticsSim::materialsFromCargo(const Caravan& c, GameHours when) {
    std::array<double, MaterialCount> got{};
    double units = 0.0;
    for (const auto& s : c.cargo.stacks())
        for (int m = 0; m < MaterialCount; ++m)
            if (s.item != 0 && s.item == balance_.materialItems[static_cast<std::size_t>(m)]) {
                got[static_cast<std::size_t>(m)] += s.count;
                units += s.count;
            }
    if (units <= 0.0) return;
    // the held place still short of things nearest where the convoy unloads
    const Vec2 at = graph_.node(c.destination).pos;
    RestorePlace* best = nullptr;
    double bestDist = 0.0;
    for (auto& [id, p] : restorePlaces_) {
        if (nextRestoreKind(p) < 0 || !restoreHeld(id)) continue;
        const double d = distance(p.pos, at);
        if (d <= balance_.restoreDropReach && (!best || d < bestDist)) {
            best = &p;
            bestDist = d;
        }
    }
    if (!best) return;  // nothing being restored near there: it stays with the cargo, as before
    for (int m = 0; m < MaterialCount; ++m) best->stock[static_cast<std::size_t>(m)] += got[static_cast<std::size_t>(m)];
    SimEvent e;
    e.type = EventType::MaterialsArrived;
    e.caravan = c.id;
    e.time = when;
    e.pos = best->pos;
    e.note = best->site;
    e.ours = units;
    e.flag = false;
    emit(std::move(e));
}

// ---------------------------------------------------------------- save v38

void LogisticsSim::saveV38(ByteWriter& w) const {
    for (const double r : materialsReserve_) w.f64(r);
    std::uint32_t n = 0;
    for (const auto& [id, p] : restorePlaces_) {
        bool any = p.work > 0.0 || p.nextRunAt > 0.0;
        for (int k = 0; k < kRestoreKindsV38; ++k) any |= p.done[static_cast<std::size_t>(k)] > 0;
        for (int m = 0; m < MaterialCount; ++m) any |= p.stock[static_cast<std::size_t>(m)] > 0.0;
        n += any ? 1u : 0u;
    }
    w.u32(n);
    for (const auto& [id, p] : restorePlaces_) {
        bool any = p.work > 0.0 || p.nextRunAt > 0.0;
        for (int k = 0; k < kRestoreKindsV38; ++k) any |= p.done[static_cast<std::size_t>(k)] > 0;
        for (int m = 0; m < MaterialCount; ++m) any |= p.stock[static_cast<std::size_t>(m)] > 0.0;
        if (!any) continue;
        w.str(id);
        // v38 counted the first four kinds; v40 has every thing by itself
        for (int k = 0; k < kRestoreKindsV38; ++k) w.u32(static_cast<std::uint32_t>(p.done[static_cast<std::size_t>(k)]));
        for (int m = 0; m < MaterialCount; ++m) w.f64(p.stock[static_cast<std::size_t>(m)]);
        w.f64(p.work);
        w.f64(p.nextRunAt);
    }
    n = 0;
    for (const auto& c : caravans_) n += c.materialsRun ? 1u : 0u;
    w.u32(n);
    for (const auto& c : caravans_) {
        if (!c.materialsRun) continue;
        w.u32(c.id);
        w.str(c.restoreSite);
        for (const double m : c.materials) w.f64(m);
    }
}

bool LogisticsSim::loadV38(ByteReader& r) {
    for (auto& v : materialsReserve_)
        if (!r.f64(v)) return false;
    for (auto& [id, p] : restorePlaces_) {
        p.done.fill(0);
        for (auto& b : p.back) b.clear();
        p.first.clear();
        p.skipped.clear();
        p.stock.fill(0.0);
        p.work = 0.0;
        p.nextRunAt = 0.0;
    }
    std::uint32_t n = 0;
    if (!r.count(n, 100000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        if (!r.str(id, 256)) return false;
        if (sameId(id, "libertalia")) id = "libertalia";
        auto& p = restorePlaces_[id];  // kept even before the data names its totals again
        p.site = id;
        if (const Site* s = site(id)) p.pos = s->pos;
        for (int k = 0; k < kRestoreKindsV38; ++k) {
            std::uint32_t d = 0;
            if (!r.u32(d)) return false;
            p.done[static_cast<std::size_t>(k)] = static_cast<int>(d);
        }
        for (int m = 0; m < MaterialCount; ++m)
            if (!r.f64(p.stock[static_cast<std::size_t>(m)])) return false;
        if (!r.f64(p.work) || !r.f64(p.nextRunAt)) return false;
    }
    if (!r.count(n, 100000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t cid = 0;
        std::string siteId;
        std::array<double, MaterialCount> mats{};
        if (!r.u32(cid) || !r.str(siteId, 256)) return false;
        if (sameId(siteId, "libertalia")) siteId = "libertalia";
        for (auto& m : mats)
            if (!r.f64(m)) return false;
        for (auto& c : caravans_)
            if (c.id == cid) {
                c.materialsRun = true;
                c.restoreSite = siteId;
                c.materials = mats;
            }
    }
    return true;
}

// ---------------------------------------------------------------- save v40

void LogisticsSim::saveV40(ByteWriter& w) const {
    auto worth = [](const RestorePlace& p) {
        bool any = !p.first.empty() || !p.skipped.empty();
        for (const auto& b : p.back)
            for (const auto v : b) any |= v != 0;
        return any;
    };
    std::uint32_t n = 0;
    for (const auto& [id, p] : restorePlaces_) n += worth(p) ? 1u : 0u;
    w.u32(n);
    auto items = [&](const std::vector<RestoreItemId>& v) {
        w.u32(static_cast<std::uint32_t>(v.size()));
        for (const auto& i : v) {
            w.u32(static_cast<std::uint32_t>(i.kind));
            w.u32(static_cast<std::uint32_t>(i.ordinal));
        }
    };
    for (const auto& [id, p] : restorePlaces_) {
        if (!worth(p)) continue;
        w.str(id);
        w.u32(RestoreKindCount);
        for (const auto& b : p.back) {  // the numbers of the things back, per kind
            std::uint32_t c = 0;
            for (const auto v : b) c += v ? 1u : 0u;
            w.u32(c);
            for (std::size_t o = 0; o < b.size(); ++o)
                if (b[o]) w.u32(static_cast<std::uint32_t>(o));
        }
        items(p.first);
        items(p.skipped);
    }
}

bool LogisticsSim::loadV40(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 100000)) return false;
    auto items = [&](std::vector<RestoreItemId>& v) {
        std::uint32_t c = 0;
        if (!r.count(c, 100000)) return false;
        v.clear();
        for (std::uint32_t i = 0; i < c; ++i) {
            std::uint32_t k = 0, o = 0;
            if (!r.u32(k) || !r.u32(o)) return false;
            if (k < static_cast<std::uint32_t>(RestoreKindCount)) v.push_back({static_cast<int>(k), static_cast<int>(o)});
        }
        return true;
    };
    for (std::uint32_t i = 0; i < n; ++i) {
        std::string id;
        std::uint32_t kinds = 0;
        if (!r.str(id, 256) || !r.count(kinds, 64)) return false;
        if (sameId(id, "libertalia")) id = "libertalia";
        auto& p = restorePlaces_[id];
        p.site = id;
        if (const Site* s = site(id)) p.pos = s->pos;
        for (std::uint32_t k = 0; k < kinds; ++k) {
            std::uint32_t c = 0;
            if (!r.count(c, 1000000)) return false;
            std::vector<std::uint8_t> marks;
            for (std::uint32_t j = 0; j < c; ++j) {
                std::uint32_t o = 0;
                if (!r.u32(o) || o > 1000000) return false;
                if (marks.size() <= o) marks.resize(o + 1, 0);
                marks[o] = 1;
            }
            if (k < static_cast<std::uint32_t>(RestoreKindCount)) {  // kinds of a newer build are dropped
                p.back[k] = std::move(marks);
                p.done[k] = static_cast<int>(c);
            }
        }
        if (!items(p.first) || !items(p.skipped)) return false;
    }
    return true;
}

}  // namespace dplc
