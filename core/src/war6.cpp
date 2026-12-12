// Named soldiers by choice (save v31): the posts they hold (with an army on the march,
// front commander, commander of a sector's garrison, of a post, of relief on its way),
// the soldiers the player picks for his next order, and each one's service record.

#include <algorithm>
#include <cmath>
#include <string>

#include "dplc/sim.hpp"

namespace dplc {

namespace {
constexpr std::size_t kOrderPicks = 3;
constexpr std::size_t kHistoryCaps[] = {8, 32, 500};  // short, long, full (500: no save grows forever)

std::string dayOf(GameHours t) { return "Day " + std::to_string(static_cast<int>(std::floor(t / 24.0)) + 1); }
}  // namespace

// He or she by the soldier's first name (names.json "female"; seen 2026-11-22: women
// written "he").
const char* LogisticsSim::heOf(const Soldier& s) const { return balance_.nameIsFemale(s.name) ? "she" : "he"; }
const char* LogisticsSim::hisOf(const Soldier& s) const { return balance_.nameIsFemale(s.name) ? "her" : "his"; }

const char* dutyName(Duty d) {
    static const char* names[] = {"", "with an army on the march", "front commander", "garrison commander",
                                  "post commander", "leading relief"};
    const auto i = static_cast<std::size_t>(d);
    return i < static_cast<std::size_t>(Duty::Count) ? names[i] : "";
}

void LogisticsSim::setHistoryLength(int n) {
    historyLength_ = std::clamp(n, 0, 2);
    const std::size_t cap = historyCap();
    for (auto& s : roster_)
        if (s.record.size() > cap) s.record.erase(s.record.begin(), s.record.end() - static_cast<std::ptrdiff_t>(cap));
}

std::size_t LogisticsSim::historyCap() const { return kHistoryCaps[std::clamp(historyLength_, 0, 2)]; }

Soldier* LogisticsSim::soldierMut(std::uint32_t id) {
    for (auto& s : roster_)
        if (s.id == id) return &s;
    return nullptr;
}

void LogisticsSim::noteSoldier(Soldier& s, std::string text) {
    s.record.push_back({now_, dayOf(now_) + ": " + std::move(text)});
    const std::size_t cap = historyCap();
    if (s.record.size() > cap) s.record.erase(s.record.begin(), s.record.end() - static_cast<std::ptrdiff_t>(cap));
}

void LogisticsSim::promote(Soldier& s, std::uint32_t battle) {
    while (s.status == 0 && s.rank < Rank::Captain && s.xp >= balance_.rankXp[static_cast<std::size_t>(s.rank)]) {
        s.rank = static_cast<Rank>(static_cast<int>(s.rank) + 1);
        SimEvent e;
        e.type = EventType::SoldierPromoted;
        e.time = now_;
        e.battle = battle;
        e.round = static_cast<int>(s.rank);
        e.note = std::string(rankName(s.rank)) + " " + s.name;
        emit(std::move(e));
        noteSoldier(s, std::string("promoted to ") + rankName(s.rank));  // "Sgt." has its own full stop
    }
}

std::string LogisticsSim::battlePlace(const Battle& b) const {
    if (const auto* camp = campById(b.camp)) return campLabel(*camp);
    if (b.node != kInvalidNode && b.node < graph_.nodeCount()) return nodeDisplayName(b.node);
    if (b.zone >= 0 && static_cast<std::size_t>(b.zone) < threat_.zones().size()) return zoneName(b.zone);
    return "the field";
}

const Soldier* LogisticsSim::onDuty(Duty d, const std::string& ref) const {
    for (const auto& s : roster_)
        if (s.status == 0 && s.duty == d && (d == Duty::Front || sameId(s.dutyRef, ref))) return &s;
    return nullptr;
}

std::string LogisticsSim::appoint(std::uint32_t id, Duty d, const std::string& ref) {
    Soldier* s = soldierMut(id);
    if (!s || s->status != 0) return "That soldier is not with us.";
    if (s->posting != 0) return s->name + " is in a battle or on a mission.";
    if (s->duty == Duty::March || s->duty == Duty::Relief) return s->name + " is on the march.";
    std::string where;
    if (d == Duty::Front) {
        if (s->rank < Rank::Sergeant) return "The front needs a Sergeant or higher.";
        where = "the front";
    } else if (d == Duty::Garrison) {
        const int zi = findZone(ref);
        if (zi < 0 || !threat_.zones()[static_cast<std::size_t>(zi)].playerHeld) return "That sector is not ours.";
        where = "the garrison at " + zoneName(zi);
    } else if (d == Duty::Post) {
        const NodeIndex n = graph_.find(ref);
        const bool ours = n != kInvalidNode && std::any_of(threat_.checkpoints().begin(), threat_.checkpoints().end(),
                                                           [&](const Checkpoint& cp) { return cp.node == n; });
        if (!ours) return "We hold no post there.";
        where = "the post at " + graph_.node(n).name;
    } else {
        return "Not a post to appoint to.";
    }
    if (s->duty == d && (d == Duty::Front || sameId(s->dutyRef, ref))) return "";  // already there
    for (auto& o : roster_)  // whoever held it before steps down
        if (o.id != s->id && o.status == 0 && o.duty == d && (d == Duty::Front || sameId(o.dutyRef, ref))) {
            o.duty = Duty::None;
            o.dutyRef.clear();
            noteSoldier(o, "relieved: " + s->name + " takes over " + where + ".");
        }
    if (s->duty != Duty::None) noteSoldier(*s, std::string("leaves ") + hisOf(*s) + " post (" + dutyName(s->duty) + ").");
    s->duty = d;
    s->dutyRef = d == Duty::Front ? std::string() : ref;
    s->role = 0;
    std::erase(orderPicks_, s->id);
    noteSoldier(*s, "takes command of " + where + ".");
    return "";
}

bool LogisticsSim::relieve(std::uint32_t id) {
    Soldier* s = soldierMut(id);
    if (!s || s->status != 0 || s->duty == Duty::None || s->duty == Duty::March || s->duty == Duty::Relief) return false;
    noteSoldier(*s, std::string("relieved (") + dutyName(s->duty) + ").");
    s->duty = Duty::None;
    s->dutyRef.clear();
    return true;
}

bool LogisticsSim::toggleOrderPick(std::uint32_t id) {
    if (std::find(orderPicks_.begin(), orderPicks_.end(), id) != orderPicks_.end()) {
        std::erase(orderPicks_, id);
        return false;
    }
    const Soldier* s = soldier(id);
    if (!s || !soldierFree(*s) || orderPicks_.size() >= kOrderPicks) return false;
    orderPicks_.push_back(id);
    return true;
}

void LogisticsSim::usePickedOfficers() {
    pendingOfficers_.clear();
    for (const auto id : orderPicks_)
        if (const Soldier* s = soldier(id); s && soldierFree(*s)) pendingOfficers_.push_back(id);
    orderPicks_.clear();
}

// A post whose reason is gone is given up; picks no longer free are dropped.
void LogisticsSim::stepDuties() {
    const auto& zones = threat_.zones();
    for (auto& s : roster_) {
        if (s.duty == Duty::None) continue;
        if (s.status != 0) {
            s.duty = Duty::None;
            s.dutyRef.clear();
            continue;
        }
        bool done = false;
        std::string why;
        switch (s.duty) {
            case Duty::March: {
                CaravanId id = 0;
                try {
                    id = static_cast<CaravanId>(std::stoul(s.dutyRef));
                } catch (...) {
                }
                const Caravan* c = caravan(id);
                done = !c || !c->march;
                why = "back from the march.";
                break;
            }
            case Duty::Relief: {
                std::uint32_t id = 0;
                try {
                    id = static_cast<std::uint32_t>(std::stoul(s.dutyRef));
                } catch (...) {
                }
                done = std::none_of(ourReliefs_.begin(), ourReliefs_.end(), [&](const OurReliefInfo& r) { return r.id == id; });
                why = std::string("the relief ") + heOf(s) + " led is over.";
                break;
            }
            case Duty::Garrison: {
                const int zi = findZone(s.dutyRef);
                done = zi < 0 || !zones[static_cast<std::size_t>(zi)].playerHeld;
                why = std::string(hisOf(s)) + " sector" + (zi >= 0 ? " at " + zoneName(zi) : std::string()) + " is lost; " +
                      heOf(s) + " came home.";
                break;
            }
            case Duty::Post: {
                const NodeIndex n = graph_.find(s.dutyRef);
                done = n == kInvalidNode || std::none_of(threat_.checkpoints().begin(), threat_.checkpoints().end(),
                                                         [&](const Checkpoint& cp) { return cp.node == n; });
                why = std::string(hisOf(s)) + " post is gone; " + heOf(s) + " came home.";
                break;
            }
            default: break;
        }
        if (!done) continue;
        s.duty = Duty::None;
        s.dutyRef.clear();
        noteSoldier(s, why);
    }
    std::erase_if(orderPicks_, [&](std::uint32_t id) {
        const Soldier* s = soldier(id);
        return !s || !soldierFree(*s);
    });
}

void LogisticsSim::appointDefaultFront() {
    if (frontStance_ == FrontStance::Off || frontCommander()) return;
    Soldier* best = nullptr;
    for (auto& s : roster_)
        if (soldierFree(s) && s.rank >= Rank::Sergeant && (!best || s.rank > best->rank)) best = &s;
    if (best) appoint(best->id, Duty::Front);
}

bool LogisticsSim::recordSoldierKill3D(std::uint32_t soldierId, const std::string& victimName,
                                       const std::string& locationName) {
    Soldier* s = soldierMut(soldierId);
    if (!s || s->status != 0) return false;
    s->xp += 0.35;
    std::string note = "Eliminated " + (victimName.empty() ? std::string("an enemy") : victimName);
    if (!locationName.empty()) note += " at " + locationName;
    note += ".";
    noteSoldier(*s, std::move(note));
    promote(*s, s->role == 0 ? s->posting : 0u);
    return true;
}

bool LogisticsSim::recordSoldierDeath3D(std::uint32_t soldierId, const std::string& killerName,
                                        const std::string& locationName) {
    Soldier* s = soldierMut(soldierId);
    if (!s || s->status != 0) return false;
    s->status = 1;
    s->posting = 0;
    s->duty = Duty::None;
    s->dutyRef.clear();
    std::erase(orderPicks_, soldierId);
    std::erase(pendingOfficers_, soldierId);
    spyJobs_.erase(std::remove_if(spyJobs_.begin(), spyJobs_.end(),
                                  [&](const SpyJob& j) { return j.agent == soldierId; }),
                   spyJobs_.end());
    std::string note = "Fell in action";
    if (!killerName.empty()) note += " against " + killerName;
    if (!locationName.empty()) note += " at " + locationName;
    note += ".";
    noteSoldier(*s, std::move(note));
    SimEvent e;
    e.type = EventType::SoldierFell;
    e.time = now_;
    e.note = std::string(rankName(s->rank)) + " " + s->name;
    emit(std::move(e));
    return true;
}

std::vector<std::uint32_t> LogisticsSim::soldiersForContext(int zone, const std::string& nodeId,
                                                            std::uint32_t battleId, int maxCount) const {
    std::vector<std::uint32_t> out;
    if (maxCount <= 0) return out;
    const std::size_t cap = static_cast<std::size_t>(maxCount);
    out.reserve(cap);
    auto addIfNew = [&](std::uint32_t id) {
        if (out.size() >= cap || id == 0) return;
        if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
    };

    const auto& zones = threat_.zones();
    const bool validZone = zone >= 0 && static_cast<std::size_t>(zone) < zones.size();
    const std::string zoneId = validZone ? zones[static_cast<std::size_t>(zone)].id : std::string();

    // 1. Soldiers actively posted to this battle (highest rank first, then lowest id).
    if (battleId > 0) {
        std::vector<const Soldier*> battleSoldiers;
        for (const auto& s : roster_) {
            if (s.status == 0 && s.role == 0 && s.posting == battleId) battleSoldiers.push_back(&s);
        }
        std::sort(battleSoldiers.begin(), battleSoldiers.end(), [](const Soldier* a, const Soldier* b) {
            if (a->rank != b->rank) return a->rank > b->rank;
            if (a->xp != b->xp) return a->xp > b->xp;
            return a->id < b->id;
        });
        for (const Soldier* s : battleSoldiers) addIfNew(s->id);
    }

    // 2. Garrison commander of the sector.
    if (out.size() < cap && validZone) {
        if (const Soldier* g = onDuty(Duty::Garrison, zoneId)) addIfNew(g->id);
    }

    // 3. Post commander of the checkpoint node.
    if (out.size() < cap && !nodeId.empty()) {
        if (const Soldier* p = onDuty(Duty::Post, nodeId)) addIfNew(p->id);
    }

    // 4. Remaining active line soldiers (prefer matching duty, then free, then others; highest rank, lowest id).
    if (out.size() < cap) {
        std::vector<const Soldier*> rest;
        for (const auto& s : roster_) {
            if (s.status == 0 && s.role == 0) rest.push_back(&s);
        }
        auto priorityOf = [&](const Soldier* s) -> int {
            if ((validZone && s->duty == Duty::Garrison && sameId(s->dutyRef, zoneId)) ||
                (!nodeId.empty() && s->duty == Duty::Post && sameId(s->dutyRef, nodeId)))
                return 0;
            if (soldierFree(*s)) return 1;
            return 2;
        };
        std::sort(rest.begin(), rest.end(), [&](const Soldier* a, const Soldier* b) {
            const int pa = priorityOf(a);
            const int pb = priorityOf(b);
            if (pa != pb) return pa < pb;
            if (a->rank != b->rank) return a->rank > b->rank;
            if (a->xp != b->xp) return a->xp > b->xp;
            return a->id < b->id;
        });
        for (const Soldier* s : rest) {
            addIfNew(s->id);
            if (out.size() >= cap) break;
        }
    }

    return out;
}

std::uint32_t LogisticsSim::soldierFace(std::uint32_t id) {
    Soldier* s = soldierMut(id);
    if (!s) return 0;
    if (s->face != 0) return s->face;
    const bool female = balance_.nameIsFemale(s->name);
    const auto& faces = female ? balance_.soldierFacesFemale : balance_.soldierFacesMale;
    if (faces.empty()) return 0;
    // the face fewest of the living wear; among those, one by his id so two new men differ
    std::vector<int> used(faces.size(), 0);
    for (const auto& o : roster_)
        if (o.status != 1 && o.face != 0)
            for (std::size_t k = 0; k < faces.size(); ++k)
                if (faces[k] == o.face) ++used[k];
    const int least = *std::min_element(used.begin(), used.end());
    const std::size_t start = static_cast<std::size_t>(id) % faces.size();
    for (std::size_t step = 0; step < faces.size(); ++step) {
        const std::size_t k = (start + step) % faces.size();
        if (used[k] == least) {
            s->face = faces[k];
            break;
        }
    }
    return s->face;
}

std::vector<std::uint32_t> LogisticsSim::soldierOutfit(std::uint32_t id) const {
    const Soldier* s = soldier(id);
    return s ? s->outfit : std::vector<std::uint32_t>{};
}

bool LogisticsSim::setSoldierOutfit(std::uint32_t id, const std::vector<std::uint32_t>& forms) {
    Soldier* s = soldierMut(id);
    if (!s) return false;
    std::vector<std::uint32_t> kept;
    for (const std::uint32_t f : forms) {
        if (f == 0 || std::find(kept.begin(), kept.end(), f) != kept.end()) continue;
        kept.push_back(f);
        if (kept.size() >= 32) break;
    }
    s->outfit = std::move(kept);
    return true;
}

// ---------------------------------------------------------------- save v43

void LogisticsSim::saveV43(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& s : roster_) n += s.outfit.empty() ? 0u : 1u;
    w.u32(n);
    for (const auto& s : roster_) {
        if (s.outfit.empty()) continue;
        w.u32(s.id);
        w.u32(static_cast<std::uint32_t>(s.outfit.size()));
        for (const std::uint32_t f : s.outfit) w.u32(f);
    }
}

bool LogisticsSim::loadV43(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 100000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0, count = 0;
        if (!r.u32(id) || !r.count(count, 32)) return false;
        std::vector<std::uint32_t> forms(count, 0);
        for (auto& f : forms)
            if (!r.u32(f)) return false;
        if (Soldier* s = soldierMut(id)) s->outfit = std::move(forms);
    }
    return true;
}

// ---------------------------------------------------------------- save v41

void LogisticsSim::saveV41(ByteWriter& w) const {
    std::uint32_t n = 0;
    for (const auto& s : roster_) n += s.face != 0 ? 1u : 0u;
    w.u32(n);
    for (const auto& s : roster_)
        if (s.face != 0) {
            w.u32(s.id);
            w.u32(s.face);
        }
}

bool LogisticsSim::loadV41(ByteReader& r) {
    std::uint32_t n = 0;
    if (!r.count(n, 100000)) return false;
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0, face = 0;
        if (!r.u32(id) || !r.u32(face)) return false;
        if (Soldier* s = soldierMut(id)) s->face = face & 0x00FFFFFFu;
    }
    return true;
}

// ---------------------------------------------------------------- save v31

void LogisticsSim::saveV31(ByteWriter& w) const {
    w.u8(static_cast<std::uint8_t>(historyLength_));
    w.u32(static_cast<std::uint32_t>(roster_.size()));
    for (const auto& s : roster_) {
        w.u32(s.id);
        w.u8(static_cast<std::uint8_t>(s.duty));
        w.str(s.dutyRef);
        w.f64(s.enlistedAt);
        for (const std::uint16_t v : {s.battles, s.wins, s.missions, s.missionsOk, s.captured}) w.u32(v);
        w.u32(static_cast<std::uint32_t>(s.record.size()));
        for (const auto& n : s.record) {
            w.f64(n.time);
            w.str(n.text);
        }
    }
    w.u32(static_cast<std::uint32_t>(orderPicks_.size()));
    for (const auto id : orderPicks_) w.u32(id);
}

bool LogisticsSim::loadV31(ByteReader& r) {
    std::uint8_t len = 0;
    std::uint32_t n = 0;
    if (!r.u8(len) || !r.count(n, 100000)) return false;
    historyLength_ = std::min<int>(len, 2);
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0, m = 0;
        std::uint8_t duty = 0;
        std::string ref;
        double enlisted = 0.0;
        std::uint32_t counts[5] = {};
        if (!r.u32(id) || !r.u8(duty) || !r.str(ref, 256) || !r.f64(enlisted)) return false;
        for (auto& c : counts)
            if (!r.u32(c)) return false;
        if (!r.count(m, 1000)) return false;
        std::vector<SoldierNote> record(m);
        for (auto& note : record)
            if (!r.f64(note.time) || !r.str(note.text, 512)) return false;
        Soldier* s = soldierMut(id);
        if (!s) continue;
        s->duty = static_cast<Duty>(std::min<std::uint8_t>(duty, static_cast<std::uint8_t>(Duty::Count) - 1));
        s->dutyRef = std::move(ref);
        s->enlistedAt = enlisted;
        s->battles = static_cast<std::uint16_t>(std::min<std::uint32_t>(counts[0], 65535));
        s->wins = static_cast<std::uint16_t>(std::min<std::uint32_t>(counts[1], 65535));
        s->missions = static_cast<std::uint16_t>(std::min<std::uint32_t>(counts[2], 65535));
        s->missionsOk = static_cast<std::uint16_t>(std::min<std::uint32_t>(counts[3], 65535));
        s->captured = static_cast<std::uint16_t>(std::min<std::uint32_t>(counts[4], 65535));
        s->record = std::move(record);
    }
    if (!r.count(n, 16)) return false;
    orderPicks_.clear();
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t id = 0;
        if (!r.u32(id)) return false;
        orderPicks_.push_back(id);
    }
    return true;
}

}  // namespace dplc
