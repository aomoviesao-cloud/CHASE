#include "papyrus.hpp"
#include <format>
#include "papyrus_internal.hpp"
#include "gamecode.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "dplc/battle.hpp"
#include "dplc/report.hpp"

namespace dplc::plugin {

namespace {

std::atomic<bool> g_hasLyingLow{false};
std::atomic<std::int32_t> g_nightRaidTriggeredBattle{0};
std::atomic<std::uint32_t> g_agent3DFormIdAtomic{0u};
std::vector<std::string> g_instantClearNotes;  // guarded by Runtime::Get().Mutex()

// ------------------------------------------------------------- helpers

BattlePlan PlanOf(std::int32_t a_plan) {
    return a_plan >= 0 && static_cast<std::size_t>(a_plan) < kBattlePlanCount
               ? static_cast<BattlePlan>(a_plan)
               : BattlePlan::Frontal;
}

LogisticsSim::OrderKind OrderKindOf(std::int32_t a_kind) {
    using K = LogisticsSim::OrderKind;
    switch (a_kind) {
        case 1: return K::Raid;
        case 2: return K::Liberation;
        case 3: return K::Post;
        case 4: return K::Diversion;
        default: return K::Assault;
    }
}

void FlushEvents(Runtime& rt) {
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
}

// A report for a message box: logged first and cut to a size a message box surely takes.
RE::BSFixedString Shown(const char* a_name, std::string a_text) {
    constexpr std::size_t kMax = 1200;
    Log(std::string("Report shown: ") + a_name + ", " + std::to_string(a_text.size()) + " chars");
    if (a_text.size() > kMax) a_text = a_text.substr(0, kMax) + "\n...";
    return RE::BSFixedString(a_text.c_str());
}

double MarchRemainingHours(Runtime& rt, const Caravan& c) {
    double left = 0.0;
    for (std::size_t i = c.stepIndex; i < c.route.steps.size(); ++i) {
        const auto& e = rt.Graph().edge(c.route.steps[i].edge);
        left += (e.length - (i == c.stepIndex ? c.progress : 0.0)) / rt.Sim().balance().speed(e.road);
    }
    return left;
}

// ------------------------------------------------------------- battles (round 5)

std::int32_t OrderAssault(std::monostate, std::int32_t a_zone, float a_minutemen, float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= rt.Sim().threat().zones().size()) return 0;
    const auto& target = rt.Sim().threat().zones()[a_zone].id;
    if (!rt.Sim().knowsOrderTarget(LogisticsSim::OrderKind::Assault, target) ||
        rt.Sim().orderTargetNode(LogisticsSim::OrderKind::Assault, target) == kInvalidNode) return 0;
    const auto id = rt.Sim().orderAssault(a_zone, a_minutemen, a_synths, PlanOf(a_plan));
    if (id) {
        SyncLyingLowFlag(rt.Sim());
        InvalidateMapCaches();
    }
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

std::int32_t OrderRaid(std::monostate, std::int32_t a_zone, float a_minutemen, float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= rt.Sim().threat().zones().size()) return 0;
    const auto& target = rt.Sim().threat().zones()[a_zone].id;
    if (!rt.Sim().knowsOrderTarget(LogisticsSim::OrderKind::Raid, target) ||
        rt.Sim().orderTargetNode(LogisticsSim::OrderKind::Raid, target) == kInvalidNode) return 0;
    const auto id = rt.Sim().orderRaid(a_zone, a_minutemen, a_synths, PlanOf(a_plan));
    if (id) {
        SyncLyingLowFlag(rt.Sim());
        InvalidateMapCaches();
    }
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

std::int32_t SpoilingAttack(std::monostate, std::int32_t a_zone, float a_minutemen, float a_synths) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().spoilingAttack(a_zone, a_minutemen, a_synths);
    if (id) InvalidateMapCaches();
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

bool SetDefensePlan(std::monostate, std::int32_t a_zone, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().setDefensePlan(a_zone, PlanOf(a_plan));
}

bool OrderPlan(std::monostate, std::int32_t a_battle, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().orderPlan(static_cast<std::uint32_t>(a_battle), PlanOf(a_plan));
    if (ok) InvalidateMapCaches();
    return ok;
}

bool OrderRetreat(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().orderRetreat(static_cast<std::uint32_t>(a_battle));
    if (ok) {
        SyncLyingLowFlag(rt.Sim());
        InvalidateMapCaches();
    }
    return ok;
}

bool SetPlayerPresent(std::monostate, std::int32_t a_battle, bool a_present) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().setPlayerPresent(static_cast<std::uint32_t>(a_battle), a_present);
    if (ok) InvalidateMapCaches();
    return ok;
}

// 0 none, 1 Preston Garvey, 2 Ronnie Shaw.
void SetFieldCommander(std::monostate, std::int32_t a_commander) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded() && a_commander >= 0 && a_commander <= 2)
        rt.Sim().setFieldCommander(static_cast<FieldCommander>(a_commander));
}

// The field commander went down beside the player in a 3D battle (bleeding out).
bool WoundCommander(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().woundCommander()) return false;
    Log("Field commander down in a 3D battle: out for a few days");
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return true;
}

bool CommanderWounded(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().commanderWounded();
}

void SetOwnedSettlements(std::monostate, std::vector<RE::BSFixedString> a_nodes) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    std::vector<std::string> ids;
    ids.reserve(a_nodes.size());
    for (const auto& n : a_nodes) ids.emplace_back(n.c_str());
    rt.Sim().setOwnedSettlements(ids);
    InvalidateMapCaches();
}

RE::BSFixedString BattleReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("battles", battleReport(rt.Sim())) : "Uplink dead. Blame the Pentagon.";
}

// The sector whose centre is nearest (enemy-held only if asked), or -1.
std::int32_t NearestZone(std::monostate, float a_x, float a_y, bool a_enemyOnly) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    std::int32_t best = -1;
    double bestDist = 0.0;
    const auto& zones = rt.Sim().threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (a_enemyOnly && (zones[i].playerHeld || zones[i].activity <= 0.0)) continue;
        const double d = distance(zones[i].center, {a_x, a_y});
        if (best < 0 || d < bestDist) {
            best = static_cast<std::int32_t>(i);
            bestDist = d;
        }
    }
    return best;
}

// Console tests only (DPLC:Debug.Troops): soldiers into the pools without waiting.
void AddTroops(std::monostate, float a_minutemen, float a_synths) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().returnTroops(a_minutemen);
    rt.Sim().returnSynths(a_synths);
    InvalidateMapCaches();
}

// The newest battle still being fought, for "orders to the current battle".
std::int32_t LatestBattle(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    std::int32_t id = 0;
    for (const auto& b : rt.Sim().battles())
        if (b.outcome == BattleOutcome::Ongoing) id = std::max(id, static_cast<std::int32_t>(b.id));
    return id;
}

// ---- holotape orders (0 assault, 1 raid, 2 liberation, 3 enemy post, 4 diversion)

// Any kind of order: the battle id, 0 if refused.
std::int32_t SendOrder(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen, float a_synths,
                       std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().sendOrder(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan));
    if (id) {
        SyncLyingLowFlag(rt.Sim());
        InvalidateMapCaches();
    }
    return id ? static_cast<std::int32_t>(*id) : 0;
}

// The order as an army on the march: its convoy id (> 0); -(battle id) when there was
// no settlement to march from and the battle started at once; 0 refused.
constexpr std::int32_t kOccupiedAtOnce = -999999;  // StartMarch: taken without a march or a battle

std::int32_t StartMarch(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen, float a_synths,
                        std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    std::uint32_t battle = 0;
    rt.Sim().usePickedOfficers();  // the named soldiers picked in the Soldiers tab go with it
    const auto id = rt.Sim().startMarch(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan), &battle);
    rt.Sim().clearPendingOfficers();
    if (!id) {
        const auto dest = rt.Sim().orderTargetNode(OrderKindOf(a_kind), a_target.c_str());
        Log(std::string("March refused: ") + a_target.c_str() +
            (dest == kInvalidNode ? " (no local road approach)" : ""));
        return 0;
    }
    SyncLyingLowFlag(rt.Sim());
    InvalidateMapCaches();
    if (const Caravan* c = *id > 0 ? rt.Sim().caravan(*id) : nullptr) {
        Log("Army #" + std::to_string(*id) + " marching from " + rt.Graph().node(c->origin).id + " to " +
            rt.Graph().node(c->destination).id + " (" + a_target.c_str() + "), " +
            std::to_string(static_cast<int>(c->escortTroops + c->escortSynths)) + " men");
        std::string route = "March route: " + rt.Graph().node(c->origin).id;
        for (const auto& step : c->route.steps) route += " -> " + rt.Graph().node(step.to).id;
        if (!c->route.detourReason.empty()) route += " (" + c->route.detourReason + ")";
        Log(route);
    } else if (battle == 0) {  // no man's land, nowhere to march from: held at once
        Log(std::string("No man's land occupied at once: ") + a_target.c_str());
        return kOccupiedAtOnce;
    } else {
        Log("No settlement to march from: battle #" + std::to_string(battle) + " at once");
    }
    return *id > 0 ? static_cast<std::int32_t>(*id) : -static_cast<std::int32_t>(battle);
}

// Hours an army on the march still needs, -1 if none.
float MarchHoursLeft(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    if (!c) return -1.0f;
    return static_cast<float>(MarchRemainingHours(rt, *c));
}

// Armies on the march, oldest first.
std::vector<std::int32_t> MarchIds(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const auto& c : rt.Sim().caravans())
        if (c.march) out.push_back(static_cast<std::int32_t>(c.id));
    return out;
}

// [x, y, z] of a convoy or army on its road now (z from the nodes it walks between),
// then [x, y] of where it is heading next; empty if gone.
std::vector<float> ConvoyPosition(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    const auto at = rt.Loaded() ? rt.Sim().caravanPosition(static_cast<CaravanId>(a_convoy)) : std::nullopt;
    if (!c || !at) return {};
    NodeIndex from = c->origin, to = c->destination;
    RoadPoint road{*at, rt.Graph().node(to).z};
    bool verified = false;
    double t = 0.0;
    if (c->stepIndex < c->route.steps.size()) {
        const auto& s = c->route.steps[c->stepIndex];
        from = s.from;
        to = s.to;
        const double len = rt.Graph().edge(s.edge).length;
        t = len > 0.0 ? std::clamp(c->progress / len, 0.0, 1.0) : 0.0;
        road = rt.Graph().roadPoint(s.edge, from, t);
        verified = rt.Graph().edge(s.edge).verified && !rt.Graph().edge(s.edge).blocked;
    }
    const auto& b = rt.Graph().node(to);
    return {static_cast<float>(road.pos.x), static_cast<float>(road.pos.y), static_cast<float>(road.z),
            static_cast<float>(b.pos.x), static_cast<float>(b.pos.y), verified ? 1.0f : 0.0f};
}

// Upcoming legs of the current simulated road. Resume at the lead actor while
// that actor is visible, so the presentation tick does not drop turns.
std::vector<float> ConvoyWaypoints(std::monostate, std::int32_t a_id, float x, float y, float z) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_id)) : nullptr;
    if (!c || c->stepIndex >= c->route.steps.size()) return {};
    const auto& step = c->route.steps[c->stepIndex];
    const auto& edge = rt.Graph().edge(step.edge);
    if (edge.blocked) return {};
    // This road and the next as one line, the corner cut where a road doubles back from its
    // node (a map marker off the road): the column turns onto the next road without walking to
    // the marker first.
    std::vector<std::vector<RoadPoint>> legs{rt.Graph().remainingPath(step.edge, step.from, 0.0)};
    for (std::size_t s = c->stepIndex + 1; s < c->route.steps.size() && s <= c->stepIndex + 1; ++s) {
        const auto& next = c->route.steps[s];
        if (rt.Graph().edge(next.edge).blocked) break;
        legs.push_back(rt.Graph().remainingPath(next.edge, next.from, 0.0));
    }
    const auto path = joinRoadLegs(legs);
    if (path.size() < 2) return {};
    std::size_t next = 1;
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 1; i < path.size(); ++i) {
        const auto& a = path[i - 1];
        const auto& b = path[i];
        const double dx = b.pos.x - a.pos.x, dy = b.pos.y - a.pos.y;
        const double len = dx * dx + dy * dy;
        if (len <= 0.001) continue;
        const double t = std::clamp(((x - a.pos.x) * dx + (y - a.pos.y) * dy) / len, 0.0, 1.0);
        const auto p = lerp(a.pos, b.pos, t);
        const double d = distance({x, y}, p) + std::abs(z - (a.z + (b.z - a.z) * t));
        if (d < best) {
            best = d;
            next = i;
        }
    }
    std::vector<float> out;
    auto append = [&](const RoadPoint& p) {
        out.insert(out.end(), {static_cast<float>(p.pos.x), static_cast<float>(p.pos.y), static_cast<float>(p.z)});
    };
    const double maxLeg = 1300.0;
    for (std::size_t i = next; i < path.size() && out.size() < 90; ++i) {
        const auto& a = path[i - 1];
        const auto& b = path[i];
        const double len = distance(a.pos, b.pos);
        const int cuts = std::max(1, static_cast<int>(std::ceil(len / maxLeg)));
        for (int k = 1; k <= cuts && out.size() < 90; ++k) {
            const double t = static_cast<double>(k) / cuts;
            const RoadPoint p{lerp(a.pos, b.pos, t), a.z + (b.z - a.z) * t};
            if (i == next && distance(p.pos, {x, y}) < 65.0 && i + 1 < path.size()) continue;
            append(p);
        }
    }
    return out;
}

// Where a convoy or army is going (node id), "" if gone.
RE::BSFixedString ConvoyDestination(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c && c->destination < rt.Graph().nodeCount() ? rt.Graph().node(c->destination).id.c_str() : "";
}

// An army's order: its target (sector or node id, as the holotape sent it), "" if none.
RE::BSFixedString MarchTarget(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c && c->march ? c->marchTarget.c_str() : "";
}

// An army's order kind (OrderKind: 0 assault, 1 raid, 2 liberation, 3 post, 4 feint), -1 if none.
std::int32_t MarchKind(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c && c->march ? static_cast<std::int32_t>(c->marchKind) : -1;
}

// "Army #n to <target>: <men> men, about <h> h" for the Battles page.
RE::BSFixedString MarchLine(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    if (!c || !c->march) return "";
    const double left = MarchRemainingHours(rt, *c);
    char hours[16];
    std::snprintf(hours, sizeof hours, "%.0f", std::ceil(left));
    const std::string state = c->state == CaravanState::EnRoute ? "marching" : "UNDER ATTACK";
    // The order's target (a sector's name), not the crossroads the army walks to.
    std::string where = rt.Sim().nodeDisplayName(c->destination);
    const int zone = rt.Sim().findZone(c->marchTarget);
    if (zone >= 0) where = rt.Sim().zoneName(zone);
    return ("Army #" + std::to_string(c->id) + " to " + where + ": " +
            std::to_string(static_cast<int>(std::lround(c->escortTroops + c->escortSynths))) + " men, " + state +
            ", about " + hours + " h")
        .c_str();
}

bool EventMarch(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e && e->march;
}

// Soldiers with a convoy (an army on the march: its men), 0 if none.
float ConvoyTroops(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c ? static_cast<float>(c->escortTroops + c->escortSynths) : 0.0f;
}

// A battle in 3D: [x, y, kind, ours, enemy, morale, waitingForDark], empty if it is over.
std::vector<float> BattleState(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) SyncLyingLowFlag(rt.Sim());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b || b->outcome != BattleOutcome::Ongoing) return {};
    return {static_cast<float>(b->pos.x), static_cast<float>(b->pos.y), static_cast<float>(static_cast<int>(b->kind)),
            static_cast<float>(b->ours()), static_cast<float>(b->enemy), static_cast<float>(b->hasPeople() ? b->morale : 100.0),
            rt.Sim().waitingForDark(*b) ? 1.0f : 0.0f,   // [6]: a night raid lying low until dark
            static_cast<float>(std::min(b->enemyInside, b->enemy)), b->camp.empty() ? 0.0f : 1.0f};  // [7]: of [4], inside their place
}

// How a battle stands when the player comes on it: [ourHeading (< 0 unknown), progress 0..1,
// ours dead, theirs dead, rounds fought]; empty if it is over.
std::vector<float> BattleScene(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto s = rt.Sim().battleScene(static_cast<std::uint32_t>(a_battle));
    if (!s) return {};
    return {static_cast<float>(s->ourHeading), static_cast<float>(s->progress), static_cast<float>(s->oursLost),
            static_cast<float>(s->theirsLost), static_cast<float>(s->round)};
}

bool HasLyingLowBattle(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) {
        g_hasLyingLow.store(false, std::memory_order_relaxed);
        return false;
    }
    SyncLyingLowFlag(rt.Sim());
    return g_hasLyingLow.load(std::memory_order_relaxed);
}

// For the 3D battle: [plan, planFactor, backfire 0/1,
// artillery power, enemy familiarity 0..1]. Empty if the battle is gone.
std::vector<float> BattlePlanInfo(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return {};
    const double familiarity = b->backfire ? 1.0 : std::clamp(2.0 * (1.0 - b->planFactor), 0.0, 1.0);
    return {static_cast<float>(static_cast<int>(b->plan)), static_cast<float>(b->planFactor),
            b->backfire ? 1.0f : 0.0f, static_cast<float>(b->artillery), static_cast<float>(familiarity)};
}

// The last round's note for the Battles page, "" if none yet.
RE::BSFixedString BattleNote(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    return b ? b->note.c_str() : "";
}

RE::BSFixedString BattleFactionOf(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    return b ? b->faction.c_str() : "";
}

bool TakeBattle3D(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().takeBattle3D(static_cast<std::uint32_t>(a_battle));
    if (ok) {
        SyncLyingLowFlag(rt.Sim());
        Log("Battle #" + std::to_string(a_battle) + " fought in 3D");
        InvalidateMapCaches();
    }
    return ok;
}

bool ResolveBattle3D(std::monostate, std::int32_t a_battle, float a_oursLost, float a_enemyLost, std::int32_t a_result) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().resolveBattle3D(static_cast<std::uint32_t>(a_battle), a_oursLost, a_enemyLost, a_result);
    std::pair<double, double> before{};
    if (const auto it = g_lost3D.find(a_battle); it != g_lost3D.end()) {
        before = it->second;
        g_lost3D.erase(it);
    }
    Log("Battle #" + std::to_string(a_battle) + " 3D result " + std::to_string(a_result) + ": the whole fight cost us " +
        OneDecimal(before.first + a_oursLost) + ", them " + OneDecimal(before.second + a_enemyLost) + " (at the end " +
        OneDecimal(a_oursLost) + " / " + OneDecimal(a_enemyLost) + ")");
    if (ok) {
        SyncLyingLowFlag(rt.Sim());
        InvalidateMapCaches();
    }
    return ok;
}

// The dead of a 3D fight so far (since the last call): the Battles page shows them.
bool Battle3DLosses(std::monostate, std::int32_t a_battle, float a_oursLost, float a_enemyLost) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().battle3DLosses(static_cast<std::uint32_t>(a_battle), a_oursLost, a_enemyLost);
    if (ok) {
        auto& sum = g_lost3D[a_battle];
        sum.first += a_oursLost;
        sum.second += a_enemyLost;
        InvalidateMapCaches();
    }
    return ok;
}

// A night raid lying low: the player opened fire there, they go in now (frontal).
bool GoInNow(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().goInNow(static_cast<std::uint32_t>(a_battle));
    if (ok) {
        SyncLyingLowFlag(rt.Sim());
        Log("Battle #" + std::to_string(a_battle) + ": the player went in, the night raid follows now");
        InvalidateMapCaches();
    }
    return ok;
}

// Our men killed after a fight (lingering, the held camp) at (x, y).
std::int32_t MenKilled(std::monostate, float a_x, float a_y, float a_men) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const int zone = rt.Sim().menKilled({a_x, a_y}, a_men);
    InvalidateMapCaches();
    Log("Men killed after the fight: " + std::to_string(static_cast<int>(a_men)) +
        (zone >= 0 ? " from the garrison of " + rt.Sim().threat().zones()[static_cast<std::size_t>(zone)].id : " from the pool"));
    return zone;
}

// ---- enemy checkpoints
// "" ours, else the faction holding the post at the node ("" too if none).
RE::BSFixedString CheckpointFaction(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded())
        if (const auto* camp = rt.Sim().campById(a_node.c_str())) return camp->occupier.c_str();
    const Checkpoint* cp = rt.Loaded() ? rt.Sim().postAt(a_node.c_str()) : nullptr;
    return cp ? cp->faction.c_str() : "";
}

bool PostClearedByPlayer(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().postClearedByPlayer(a_node.c_str());
    if (ok) InvalidateMapCaches();
    return ok;
}

bool PostOverrunInGame(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().postOverrunInGame(a_node.c_str());
    if (ok) {
        Log("Enemy post at " + std::string(a_node.c_str()) + " overrun by others in 3D: a wreck");
        InvalidateMapCaches();
    }
    return ok;
}

bool ScuttleCheckpoint(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().scuttleCheckpoint(a_node.c_str());
    if (ok) InvalidateMapCaches();
    return ok;
}

bool AddEnemyPost(std::monostate, RE::BSFixedString a_node, RE::BSFixedString a_faction, std::int32_t a_tier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().addEnemyPost(a_node.c_str(), a_faction.c_str(), a_tier).has_value();
    if (ok) InvalidateMapCaches();
    return ok;
}

// 3D morale: men of a faction broke and got away near (x, y); they regroup in its
// nearest sector. The sector index, -1 if none (creatures never count).
std::int32_t EnemyFled(std::monostate, RE::BSFixedString a_faction, float a_x, float a_y, std::int32_t a_men) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const int z = rt.Loaded() ? rt.Sim().enemyFled(a_faction.c_str(), {a_x, a_y}, a_men) : -1;
    if (z >= 0) InvalidateMapCaches();
    return z;
}

// [x, y] of the faction's nearest sector it still holds, empty if none.
std::vector<float> FactionHome(std::monostate, RE::BSFixedString a_faction, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const InfluenceZone* best = nullptr;
    if (rt.Loaded())
        for (const auto& z : rt.Sim().threat().zones())
            if (!z.playerHeld && !z.skipped && sameId(z.faction, a_faction.c_str()) &&
                (!best || distance(z.center, {a_x, a_y}) < distance(best->center, {a_x, a_y})))
                best = &z;
    return best ? std::vector<float>{static_cast<float>(best->center.x), static_cast<float>(best->center.y)}
                : std::vector<float>{};
}

// A convoy's escort morale (0..100), -1 if unknown.
float ConvoyMorale(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c ? static_cast<float>(c->morale) : -1.0f;
}

// 0 absent, 1 friendly, 2 neutral, 3 hostile, 4 destroyed (as SetFactionStanding).
std::int32_t FactionStandingOf(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const FactionState* f = rt.Loaded() ? rt.Sim().faction(a_faction.c_str()) : nullptr;
    return f ? static_cast<std::int32_t>(f->standing) : 0;
}

bool FactionDestroyed(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().factionDestroyed(a_faction.c_str());
}

std::vector<float> ReliefOriginPos(std::monostate, std::int32_t a_fromZone, RE::BSFixedString a_faction) {
    (void)a_faction;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& zones = rt.Sim().threat().zones();
    if (a_fromZone >= 0 && static_cast<std::size_t>(a_fromZone) < zones.size()) {
        const auto& c = zones[static_cast<std::size_t>(a_fromZone)].center;
        return {static_cast<float>(c.x), static_cast<float>(c.y)};
    }
    if (a_fromZone == -2) {
        const NodeIndex n = rt.Graph().find("boston_airport");
        if (n != kInvalidNode) {
            const auto& p = rt.Graph().node(n).pos;
            return {static_cast<float>(p.x), static_cast<float>(p.y)};
        }
    } else if (a_fromZone == -3) {
        const int z = rt.Sim().findZone("cit_rotunda");
        if (z >= 0 && static_cast<std::size_t>(z) < zones.size()) {
            const auto& c = zones[static_cast<std::size_t>(z)].center;
            return {static_cast<float>(c.x), static_cast<float>(c.y)};
        }
    }
    return {};
}

bool WarTight(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().warTight(a_faction.c_str());
}

// Our checkpoints' node ids, nearest to (x, y) first (the holotape's "blow it up").
std::vector<RE::BSFixedString> OwnCheckpoints(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::pair<double, std::string>> found;
    if (rt.Loaded())
        for (const auto& cp : rt.Sim().threat().checkpoints())
            if (cp.node < rt.Graph().nodeCount())
                found.emplace_back(distance(rt.Graph().node(cp.node).pos, {a_x, a_y}), rt.Graph().node(cp.node).id);
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<RE::BSFixedString> out;
    out.reserve(found.size());
    for (const auto& f : found) out.emplace_back(f.second.c_str());
    return out;
}

// Battles under way and where, for the distant-battle effects: [x, y, kind, faction
// index] each (faction index: 0 ours only, 1 gunners, 2 other).
std::vector<float> BattleSpots(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<float> out;
    if (!rt.Loaded()) return out;
    for (const auto& b : rt.Sim().battles()) {
        if (b.outcome != BattleOutcome::Ongoing || rt.Sim().waitingForDark(b)) continue;  // no gunfire while they lie low
        out.insert(out.end(), {static_cast<float>(b.pos.x), static_cast<float>(b.pos.y),
                               static_cast<float>(static_cast<int>(b.kind)), sameId(b.faction, "gunners") ? 1.0f : 2.0f});
    }
    return out;
}

// Extended distant-battle spots: [x, y, kind, factionCode] each.
// factionCode: 1 gunners, 2 raiders/forged, 3 brotherhood, 4 institute/synths, 5 supermutants, 6 other.
std::vector<float> BattleSpotsEx(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<float> out;
    if (!rt.Loaded()) return out;
    for (const auto& b : rt.Sim().battles()) {
        if (b.outcome != BattleOutcome::Ongoing || rt.Sim().waitingForDark(b)) continue;
        float code = 6.0f;
        if (sameId(b.faction, "gunners")) code = 1.0f;
        else if (sameId(b.faction, "raiders") || sameId(b.faction, "forged")) code = 2.0f;
        else if (sameId(b.faction, "brotherhood")) code = 3.0f;
        else if (sameId(b.faction, "institute") || sameId(b.faction, "synths")) code = 4.0f;
        else if (sameId(b.faction, "supermutants")) code = 5.0f;
        out.insert(out.end(), {static_cast<float>(b.pos.x), static_cast<float>(b.pos.y),
                               static_cast<float>(static_cast<int>(b.kind)), code});
    }
    return out;
}

// ---- guns and plans, told to the player
void SetArtilleryShells(std::monostate, std::int32_t a_shells) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().setArtilleryShells(a_shells);
    InvalidateMapCaches();
}

RE::BSFixedString ArtilleryNodeId(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().balance().artilleryNode.c_str() : "";
}

// The guns' state, for an order's target ("" target: in general). "" before Old Guns.
RE::BSFixedString GunsLine(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const std::string target = a_target.c_str();
    std::optional<Vec2> pos;
    if (!target.empty()) {
        if (a_kind == 2 || a_kind == 3) {  // a settlement or an enemy post: a node
            const NodeIndex n = rt.Graph().find(target);
            if (n != kInvalidNode) pos = rt.Graph().node(n).pos;
            else if (const auto* camp = rt.Sim().campById(target)) pos = camp->pos;
        } else {
            for (const auto& z : rt.Sim().threat().zones())
                if (sameId(z.id, target)) pos = z.center;
        }
    }
    return gunsLine(rt.Sim(), pos ? &*pos : nullptr).c_str();
}

// ------------------------------------------------------------- Commonwealth artillery network (v25)

void SetArtilleryBatteries(std::monostate, std::vector<RE::BSFixedString> a_nodes) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    std::vector<std::string> nodes;
    nodes.reserve(a_nodes.size());
    for (const auto& n : a_nodes) nodes.emplace_back(n.c_str());
    rt.Sim().setArtilleryBatteries(nodes);
    InvalidateMapCaches();
}

void SetSettlementArtillery(std::monostate, RE::BSFixedString a_node, bool a_hasGuns) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().setSettlementArtillery(a_node.c_str(), a_hasGuns);
    InvalidateMapCaches();
}

bool DonateCastleShell(std::monostate, std::int32_t a_count) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().donateCastleShell(a_count);
    if (ok) InvalidateMapCaches();
    return ok;
}

std::int32_t TotalArtilleryShells(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().totalArtilleryShells() : 0;
}

std::int32_t ArsenalShells(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(std::floor(rt.Sim().arsenalShells())) : 0;
}

bool EnemyCastleCovers(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().enemyCastleCovers({a_x, a_y});
}

// ------------------------------------------------------------- Institute / synths (v25)

float MaxOrderSynths(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().maxOrderSynths()) : 0.0f;
}

float SynthTeleportCooldown(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().synthTeleportCooldownLeft()) : 0.0f;
}

// ------------------------------------------------------------- nerve, POW & spies (v25)

void RecordCaptiveKilled(std::monostate, RE::BSFixedString a_faction, std::int32_t a_count) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().recordCaptiveKilled(a_faction.c_str(), a_count);
    InvalidateMapCaches();
}

void RecordNerveRoute(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().recordNerveRoute(a_faction.c_str());
    InvalidateMapCaches();
}

float Mercy(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().mercy()) : 1.0f;
}

float FearOf(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().fearOf(a_faction.c_str())) : 0.0f;
}

std::vector<RE::BSFixedString> SpyTargets(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto targets = rt.Sim().spyTargets();
    const auto count = std::min<std::size_t>(targets.size(), 120);
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i) out.emplace_back(targets[i].c_str());
    return out;
}

// ------------------------------------------------------------- battle queries & sector overrides

std::vector<std::int32_t> BattleIds(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (auto id : rt.Sim().battleIds()) out.push_back(static_cast<std::int32_t>(id));
    return out;
}

std::int32_t BattleZone(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    return b ? b->zone : -1;
}

RE::BSFixedString BattlePlace(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().battlePlace(static_cast<std::uint32_t>(a_battle)).c_str() : "";
}

// The sector (id) a battle is fought for, "" none.
RE::BSFixedString BattleZoneId(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b || b->zone < 0 || static_cast<std::size_t>(b->zone) >= rt.Sim().threat().zones().size()) return "";
    return rt.Sim().threat().zones()[static_cast<std::size_t>(b->zone)].id.c_str();
}

// One line on a battle: plan, enemy, round, ours and morale.
RE::BSFixedString BattleLine(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return "";
    char buf[200];
    std::snprintf(buf, sizeof(buf), "#%u %s against %s, hour %d. Ours %.0f, morale %.0f.", b->id,
                  planName(b->plan), b->faction.c_str(), b->round, b->ours(), b->hasPeople() ? b->morale : 100.0);
    return buf;
}

std::vector<float> ZonePosition(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& zones = rt.Sim().threat().zones();
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return {};
    const auto& c = zones[static_cast<std::size_t>(a_zone)].center;
    return {static_cast<float>(c.x), static_cast<float>(c.y), 0.0f};
}

std::vector<float> BattlePosition(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return {};
    return {static_cast<float>(b->pos.x), static_cast<float>(b->pos.y), 0.0f};
}

// Deprecated/unsafe on 1.11.240 (worldLocMarker); kept as safe nullptr stub on the main thread.
RE::TESObjectREFR* LocationMarker(std::monostate, RE::BGSLocation*) {
    return nullptr;
}

bool RemoveCheckpoint(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().removeCheckpoint(static_cast<CheckpointId>(a_id));
    if (ok) InvalidateMapCaches();
    return ok;
}

bool SetZoneModifier(std::monostate, RE::BSFixedString a_zone, float a_modifier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().setZoneModifier(a_zone.c_str(), a_modifier);
    if (ok) InvalidateMapCaches();
    return ok;
}

// ------------------------------------------------------------- war layer

bool LairCleared(std::monostate, RE::BSFixedString a_lair, bool a_decisive) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().lairCleared(a_lair.c_str(), a_decisive)) return false;
    Log(std::string("Lair cleared: ") + a_lair.c_str());
    InvalidateMapCaches();
    return true;
}

bool LairRespawned(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().lairRespawned(a_lair.c_str());
    if (ok) InvalidateMapCaches();
    return ok;
}

// 1 = garrison sweeps it, 2 = retaken by attack (no garrison), 0 = nothing.
std::int32_t LairFoundRespawned(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const int r = rt.Sim().lairFoundRespawned(a_lair.c_str());
    if (r == 1) Log(std::string("Held lair respawned, the garrison sweeps it: ") + a_lair.c_str());
    if (r != 0) InvalidateMapCaches();
    return r;
}

// No man's land (LogisticsSim::lairEmptied, vacantRetaken).
bool LairEmptied(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().lairEmptied(a_lair.c_str())) return false;
    Log(std::string("Lair cleared by the player, no man's land: ") + a_lair.c_str());
    InvalidateMapCaches();
    return true;
}

bool VacantRetaken(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().vacantRetaken(a_lair.c_str())) return false;
    Log(std::string("No man's land respawned, the old owner is back: ") + a_lair.c_str());
    InvalidateMapCaches();
    return true;
}

bool ZoneEmptied(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().zoneEmptied(a_zone)) return false;
    Log("Sector cleared by the player, no man's land: " + rt.Sim().zoneName(a_zone));
    InvalidateMapCaches();
    return true;
}

bool ZoneRetaken(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().zoneRetaken(a_zone)) return false;
    Log("No man's land respawned, the old owner is back: " + rt.Sim().zoneName(a_zone));
    InvalidateMapCaches();
    return true;
}

std::int32_t ZoneClearMethod(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().zoneClearMethod(a_zone) : 0;
}

bool ZoneVacant(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size() &&
           zones[static_cast<std::size_t>(a_zone)].vacant;
}

// An enemy sector the player could clear by area: its index, -1 if none near (x, y).
std::int32_t AreaZoneNear(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const auto& zones = rt.Sim().threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0) continue;
        if (rt.Sim().zoneClearMethod(static_cast<int>(i)) != 2) continue;
        const double reach = std::min(z.radius * 0.5, 3000.0);
        if (distance(z.center, Vec2{a_x, a_y}) <= reach) return static_cast<std::int32_t>(i);
    }
    return -1;
}

std::vector<std::int32_t> VacantZones(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const int z : rt.Sim().vacantZones()) out.push_back(z);
    return out;
}

std::vector<RE::BSFixedString> VacantLairs(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().vacantLairs()) out.emplace_back(id.c_str());
    return out;
}

void SetFactionPeaceful(std::monostate, RE::BSFixedString a_faction, bool a_peaceful) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    static std::unordered_map<std::string, bool> last;  // log changes only
    const std::string f = a_faction.c_str();
    const auto it = last.find(f);
    if (it == last.end() || it->second != a_peaceful) {
        Log("Faction " + f + (a_peaceful ? ": not hostile to the player, its sectors left out" : ": hostile to the player"));
        last[f] = a_peaceful;
    }
    rt.Sim().setFactionPeaceful(f, a_peaceful);
    InvalidateMapCaches();
}

// The once-a-minute look at the game's cleared flags, in one call (seen 2026-11-21: done in
// Papyrus, a Location lookup and IsCleared per lair and sector, it took 0.5-0.6 s a
// minute): lairs and sectors the game calls cleared become no man's land, vacant ones it
// no longer calls cleared go back to their owner. Returns the notes for the player. Reads
// only the Locations' cleared flags (a form lookup under the game's own lock, and a byte
// each) and the simulation: bound true, no wait for a frame.
std::vector<RE::BSFixedString> ClearedScan(std::monostate) {
    std::vector<RE::BSFixedString> notes;
    auto cleared = [](const std::string& a_loc) -> int {  // 1 cleared, 0 not, -1 unknown
        std::string file;
        std::uint32_t id = 0;
        if (!ParseFormString(a_loc, file, id) || _stricmp(file.c_str(), "Fallout4.esm") != 0) return -1;
        const auto* loc = RE::TESForm::GetFormByID<RE::BGSLocation>(id);
        return loc ? (loc->cleared ? 1 : 0) : -1;
    };
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return notes;
    if (!g_instantClearNotes.empty()) {
        for (const auto& note : g_instantClearNotes) {
            notes.emplace_back(note.c_str());
        }
        g_instantClearNotes.clear();
    }
    auto& sim = rt.Sim();
    const auto& g = rt.Graph();
    bool changed = false;
    for (NodeIndex i = 0; i < g.nodeCount(); ++i) {
        const auto& n = g.node(i);
        if (n.kind != NodeKind::Lair) continue;
        const int z = sim.zoneOfLair(i);
        if (z >= 0 && sim.threat().zones()[static_cast<std::size_t>(z)].playerHeld) continue;
        if (cleared(n.location) == 1 && sim.lairEmptied(n.id)) {
            Log("Lair cleared by the player, no man's land: " + n.id);
            notes.emplace_back((n.name + " was cleared: no man's land. Send men to hold it.").c_str());
            changed = true;
        }
    }
    // all the sectors the game calls cleared at once: their survivors never regroup at another
    // of them (2026-12-11: HalluciGen's went to Greenetech, cleared in the same look)
    const auto zoneCount = static_cast<int>(sim.threat().zones().size());
    std::vector<int> clearedZones;
    for (int z = 0; z < zoneCount; ++z) {
        const auto& zone = sim.threat().zones()[static_cast<std::size_t>(z)];
        if (sim.zoneClearMethod(z) != 1 || zone.vacant) continue;
        if (cleared(zone.location) == 1) clearedZones.push_back(z);
    }
    for (const int z : sim.zonesEmptied(clearedZones)) {
        Log("Sector cleared by the player, no man's land: " + sim.zoneName(z));
        notes.emplace_back((sim.zoneName(z) + " was cleared: no man's land. Send men to hold it.").c_str());
        changed = true;
    }
    for (const auto& id : sim.vacantLairs()) {
        const NodeIndex n = g.find(id);
        if (n == kInvalidNode || cleared(g.node(n).location) != 0 || !sim.vacantRetaken(id)) continue;
        Log("No man's land respawned, the old owner is back: " + id);
        notes.emplace_back(("The enemy is back at " + g.node(n).name + ".").c_str());
        changed = true;
    }
    for (const int z : sim.vacantZones()) {
        if (sim.zoneClearMethod(z) != 1 || z < 0 || z >= zoneCount) continue;
        if (cleared(sim.threat().zones()[static_cast<std::size_t>(z)].location) != 0 || !sim.zoneRetaken(z)) continue;
        Log("No man's land respawned, the old owner is back: " + sim.zoneName(z));
        notes.emplace_back(("The enemy is back at " + sim.zoneName(z) + ".").c_str());
        changed = true;
    }
    if (changed) InvalidateMapCaches();
    return notes;
}

bool LairHeld(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const int z = rt.Sim().zoneOfLair(rt.Graph().find(a_lair.c_str()));
    return z >= 0 && rt.Sim().threat().zones()[static_cast<std::size_t>(z)].playerHeld;
}

// The nearest held, garrisoned sector whose lair (else centre) is within a_range, -1 if none.
std::int32_t HeldZoneNear(std::monostate, float a_x, float a_y, float a_range) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const auto& zones = rt.Sim().threat().zones();
    std::int32_t best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        // a sector under attack shows its camp too: its garrison is who defends it (2026-12-06: the
        // player slept inside Faneuil Hall, came out to the attack and found no men and no camp)
        if (!z.playerHeld || z.skipped || z.garrison < 1.0) continue;
        Vec2 at = z.center;
        for (NodeIndex n = 0; n < rt.Graph().nodeCount(); ++n)
            if (rt.Sim().zoneOfLair(n) == static_cast<int>(i)) at = rt.Graph().node(n).pos;
        const double d = distance(at, {a_x, a_y});
        if (d <= a_range && (best < 0 || d < bestDist)) {
            best = static_cast<std::int32_t>(i);
            bestDist = d;
        }
    }
    return best;
}

// ---- war layer 2

RE::BSFixedString DailyReportText(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? dailyReport(rt.Sim()).c_str() : "";
}

RE::BSFixedString RosterReportText(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rosterReport(rt.Sim()).c_str() : "";
}

// [army, reserve, reserve limit, kits, supplies, armed share]
std::vector<float> ArmyNumbers(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& s = rt.Sim();
    return {static_cast<float>(s.armySize()), static_cast<float>(s.manpower()), static_cast<float>(s.manpowerLimit()),
            static_cast<float>(s.weapons()), static_cast<float>(s.supplies()), static_cast<float>(s.armedShare())};
}

// [weapons, supplies, recruits, zone] of the last taken sector.
std::vector<float> LastSalvage(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& v = rt.Sim().lastSalvage();
    return {static_cast<float>(v.weapons), static_cast<float>(v.supplies), static_cast<float>(v.recruits),
            static_cast<float>(v.zone)};
}

// Spies: mission 0 recon, 1 sabotage, 2 agitation, 3 disinformation, 4 assassination,
// 5 counter-intelligence. The agent id, 0 if refused.
// a_agent: the named soldier to send (0: the best free one).
std::int32_t SendSpyBy(std::monostate, std::int32_t a_mission, RE::BSFixedString a_target, std::int32_t a_agent) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_mission < 0 || a_mission >= static_cast<int>(SpyMission::Count)) return 0;
    const auto m = static_cast<SpyMission>(a_mission);
    const std::string target = a_target.c_str();
    const auto id = rt.Sim().sendSpyTo(m, target, static_cast<std::uint32_t>(std::max(0, a_agent)));
    if (id) {
        Log("Spy sent: " + std::string(spyMissionName(m)) + " at '" + target + "', agent " + std::to_string(id));
        InvalidateMapCaches();
    }
    return static_cast<std::int32_t>(id);
}

std::int32_t SendSpy(std::monostate, std::int32_t a_mission, RE::BSFixedString a_target) {
    return SendSpyBy({}, a_mission, a_target, 0);
}

// The chance the best free agent would have (0..1), -1 if none is free.
float SpyChanceNow(std::monostate, std::int32_t a_mission) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_mission < 0 || a_mission >= static_cast<int>(SpyMission::Count)) return -1.0f;
    const Soldier* best = nullptr;
    for (const auto& s : rt.Sim().roster())
        if (soldierFree(s) && (!best || s.role > best->role || (s.role == best->role && s.rank > best->rank)))
            best = &s;
    return best ? static_cast<float>(rt.Sim().spyChance(static_cast<SpyMission>(a_mission), best->id)) : -1.0f;
}

// The chance this named soldier would have on the mission (0..1), -1 if he is not free.
float SpyChanceFor(std::monostate, std::int32_t a_mission, std::int32_t a_soldier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_mission < 0 || a_mission >= static_cast<int>(SpyMission::Count) || a_soldier <= 0) return -1.0f;
    const Soldier* s = rt.Sim().soldier(static_cast<std::uint32_t>(a_soldier));
    if (!s || !soldierFree(*s)) return -1.0f;
    return static_cast<float>(rt.Sim().spyChance(static_cast<SpyMission>(a_mission), s->id));
}

// ------------------------------------------------------------- named soldiers by choice (v31)

namespace {
std::string soldierLabel(const Soldier& s) { return std::string(rankName(s.rank)) + " " + s.name; }

// Active by rank (highest first), then captured, then the last fallen.
std::vector<const Soldier*> soldiersListed(const LogisticsSim& sim) {
    std::vector<const Soldier*> active, caught, fallen;
    for (const auto& s : sim.roster()) (s.status == 0 ? active : s.status == 2 ? caught : fallen).push_back(&s);
    auto byRank = [](const Soldier* a, const Soldier* b) { return a->rank > b->rank; };
    std::stable_sort(active.begin(), active.end(), byRank);
    std::stable_sort(caught.begin(), caught.end(), byRank);
    if (fallen.size() > 10) fallen.erase(fallen.begin(), fallen.end() - 10);
    std::reverse(fallen.begin(), fallen.end());
    std::vector<const Soldier*> out = active;
    out.insert(out.end(), caught.begin(), caught.end());
    out.insert(out.end(), fallen.begin(), fallen.end());
    return out;
}
}  // namespace

std::vector<std::int32_t> SoldierIds(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const Soldier* s : soldiersListed(rt.Sim())) out.push_back(static_cast<std::int32_t>(s->id));
    return out;
}

// A Soldiers page row cut to its column (2026-12-06: "> Cpl. Mei Novak: commands Faneuil Hall" ran
// over the next column): the name stays whole, what he does is cut with "..".
constexpr std::size_t kSoldierColumn = 30;
std::string fitColumn(std::string a_row) {
    if (a_row.size() <= kSoldierColumn) return a_row;
    a_row.resize(kSoldierColumn - 2);
    while (!a_row.empty() && a_row.back() == ' ') a_row.pop_back();
    return a_row + "..";
}

// One line each, as SoldierIds: "Sgt. Walter Nash: front commander", "+" if picked for the next order.
std::vector<RE::BSFixedString> SoldierRows(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& picks = rt.Sim().orderPicks();
    for (const Soldier* s : soldiersListed(rt.Sim())) {
        const bool picked = std::find(picks.begin(), picks.end(), s->id) != picks.end();
        out.emplace_back(fitColumn((picked ? "+ " : "") + soldierLabel(*s) + ": " + soldierDoing(rt.Sim(), *s)).c_str());
    }
    return out;
}

// The soldier's first name is a woman's (names.json "female").
bool SoldierIsFemale(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Soldier* s = rt.Loaded() && a_id > 0 ? rt.Sim().soldier(static_cast<std::uint32_t>(a_id)) : nullptr;
    return s && rt.Sim().balance().nameIsFemale(s->name);
}

RE::BSFixedString SoldierName(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Soldier* s = rt.Loaded() && a_id > 0 ? rt.Sim().soldier(static_cast<std::uint32_t>(a_id)) : nullptr;
    return s ? soldierLabel(*s).c_str() : "";
}

bool SoldierFree(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Soldier* s = rt.Loaded() && a_id > 0 ? rt.Sim().soldier(static_cast<std::uint32_t>(a_id)) : nullptr;
    return s && soldierFree(*s);
}

// The free named soldiers, highest rank first.
std::vector<std::int32_t> FreeSoldierIds(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const Soldier* s : soldiersListed(rt.Sim()))
        if (soldierFree(*s)) out.push_back(static_cast<std::int32_t>(s->id));
    return out;
}

RE::BSFixedString SoldierProfile(std::monostate, std::int32_t a_id, std::int32_t a_skip, std::int32_t a_lines) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_id <= 0) return "";
    return soldierProfile(rt.Sim(), static_cast<std::uint32_t>(a_id), static_cast<std::size_t>(std::max(0, a_skip)),
                          static_cast<std::size_t>(std::max(1, a_lines)))
        .c_str();
}

// The posts a named soldier can be given: "front", "g:<sector id>" (held sectors),
// "p:<node id>" (our posts).
std::vector<RE::BSFixedString> DutyKeys(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    out.emplace_back("front");
    for (const auto& z : rt.Sim().threat().zones())
        if (z.playerHeld && !z.skipped) out.emplace_back(("g:" + z.id).c_str());
    for (const auto& cp : rt.Sim().threat().checkpoints())
        if (cp.node < rt.Graph().nodeCount()) out.emplace_back(("p:" + rt.Graph().node(cp.node).id).c_str());
    return out;
}

namespace {
bool dutyOfKey(const std::string& key, Duty& d, std::string& ref) {
    if (key == "front") {
        d = Duty::Front;
        ref.clear();
        return true;
    }
    if (key.size() > 2 && key[1] == ':' && (key[0] == 'g' || key[0] == 'p')) {
        d = key[0] == 'g' ? Duty::Garrison : Duty::Post;
        ref = key.substr(2);
        return true;
    }
    return false;
}
}  // namespace

// One line per DutyKeys entry: the post and who holds it.
std::vector<RE::BSFixedString> DutyRows(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    auto holder = [&](Duty d, const std::string& ref) {
        const Soldier* s = sim.onDuty(d, ref);
        return s ? soldierLabel(*s) : std::string("nobody");
    };
    out.emplace_back(fitColumn("Front: " + holder(Duty::Front, "")).c_str());
    const auto& zones = sim.threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (zones[i].playerHeld && !zones[i].skipped)
            out.emplace_back(fitColumn(sim.zoneName(static_cast<int>(i)) + ": " + holder(Duty::Garrison, zones[i].id)).c_str());
    for (const auto& cp : sim.threat().checkpoints())
        if (cp.node < rt.Graph().nodeCount())
            out.emplace_back(fitColumn("Post, " + rt.Graph().node(cp.node).name + ": " + holder(Duty::Post, rt.Graph().node(cp.node).id)).c_str());
    return out;
}

// Gives the post (a DutyKeys entry) to the named soldier: "" done, else why not.
RE::BSFixedString AppointTo(std::monostate, std::int32_t a_id, RE::BSFixedString a_key) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_id <= 0) return "Pick a soldier.";
    Duty d = Duty::None;
    std::string ref;
    if (!dutyOfKey(a_key.c_str(), d, ref)) return "Pick a post.";
    const std::string why = rt.Sim().appoint(static_cast<std::uint32_t>(a_id), d, ref);
    if (why.empty()) {
        Log("Appointed soldier " + std::to_string(a_id) + " to " + a_key.c_str());
        InvalidateMapCaches();
    }
    return why.c_str();
}

bool RelieveSoldier(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && a_id > 0 && rt.Sim().relieve(static_cast<std::uint32_t>(a_id));
}

// Picks / unpicks him for the next order: 1 picked, 0 not (refused: busy, or three picked).
std::int32_t ToggleOrderPick(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && a_id > 0 && rt.Sim().toggleOrderPick(static_cast<std::uint32_t>(a_id)) ? 1 : 0;
}

bool IsOrderPick(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_id <= 0) return false;
    const auto& p = rt.Sim().orderPicks();
    return std::find(p.begin(), p.end(), static_cast<std::uint32_t>(a_id)) != p.end();
}

// "Sgt. A, Cpl. B" picked for the next order, "" none.
RE::BSFixedString OrderPickNames(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    std::string out;
    for (const auto id : rt.Sim().orderPicks())
        if (const Soldier* s = rt.Sim().soldier(id)) out += (out.empty() ? "" : ", ") + soldierLabel(*s);
    return out.c_str();
}

// The front commander, "" none.
RE::BSFixedString FrontCommanderName(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Soldier* s = rt.Loaded() ? rt.Sim().frontCommander() : nullptr;
    return s ? soldierLabel(*s).c_str() : "";
}

std::int32_t HistoryLength(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().historyLength() : 0;
}

void SetHistoryLength(std::monostate, std::int32_t a_length) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setHistoryLength(a_length);
}

RE::BSFixedString SpyMissionName(std::monostate, std::int32_t a_mission) {
    return a_mission >= 0 && a_mission < static_cast<int>(SpyMission::Count) ? spyMissionName(static_cast<SpyMission>(a_mission))
                                                                             : "";
}

// Sectors (ids) with one of our agents working there now (for the disguised agent in 3D).
std::vector<RE::BSFixedString> SpyZonesNow(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& zones = rt.Sim().threat().zones();
    for (const auto& j : rt.Sim().spyJobs())  // there now: not still on the road from the Castle
        if (j.zone >= 0 && static_cast<std::size_t>(j.zone) < zones.size() && rt.Sim().agentArrived(j))
            out.emplace_back(zones[static_cast<std::size_t>(j.zone)].id.c_str());
    return out;
}

// Hours an agent would take from the Castle to that sector (0 none).
float SpyTravelHours(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().agentTravelHours(rt.Sim().findZone(a_zone.c_str()))) : 0.0f;
}

// ------------------------------------------------------------- agents (the Agents tab, 2026-11-22)

// Agents work from the Castle (Balance::spyHome): none until we hold it.
bool SpiesReady(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().spiesAvailable();
}

// Enemy sectors (ids) the mission can go to (Recon, Sabotage only where they keep stores,
// FindLeader).
std::vector<RE::BSFixedString> SpyTargetsFor(std::monostate, std::int32_t a_mission, std::int32_t a_page) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded() || a_mission < 0 || a_mission >= static_cast<int>(SpyMission::Count) || a_page < 0) return out;
    const auto m = static_cast<SpyMission>(a_mission);
    constexpr std::size_t pageSize = 96;
    const auto targets = rt.Sim().spyTargets(m);
    const auto start = static_cast<std::size_t>(a_page) * pageSize;
    for (std::size_t i = start; i < targets.size() && i - start < pageSize; ++i)
        out.emplace_back(targets[i].c_str());
    return out;
}

// One line per agent out and per named soldier free to go.
std::vector<RE::BSFixedString> SpyAgentRows(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    // One row per job, in order (ToggleSpyHidden picks by row).
    for (const auto& j : sim.spyJobs()) {
        const Soldier* s = sim.soldier(j.agent);
        if (!s) {
            out.emplace_back("(no one)");
            continue;
        }
        std::string where = !j.site.empty() ? sim.spyTargetName("site/" + j.site) : j.zone >= 0 ? sim.zoneName(j.zone)
                            : j.node != kInvalidNode ? sim.graph().node(j.node).name
                                                     : std::string("our settlements");
        std::string line = std::string(rankName(s->rank)) + " " + s->name + ": ";
        if (!sim.agentArrived(j)) {
            const int h = static_cast<int>(std::ceil(std::max(0.0, j.arriveAt - sim.now())));
            line += std::string(spyMissionName(j.mission)) + ", on the way to " + where + " (" + std::to_string(h) + " h)";
        } else if (j.staying) {
            line += "with their leader, " + where;
        } else {
            const int hours = static_cast<int>(std::ceil(std::max(0.0, j.due - sim.now())));
            line += std::string(spyMissionName(j.mission)) + ", " + where + " (" + std::to_string(hours) + " h)";
        }
        if (j.zone >= 0) line += j.hidden ? " [stays hidden]" : " [strikes]";
        out.emplace_back(line.c_str());
    }
    int free = 0;
    for (const auto& s : sim.roster()) free += soldierFree(s) ? 1 : 0;
    out.emplace_back((std::to_string(free) + " named soldiers free to go").c_str());
    return out;
}

// The name of our agent working in a sector now ("" none).
RE::BSFixedString SpyAgentNameIn(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const int zone = rt.Sim().findZone(a_zone.c_str());
    for (const auto& j : rt.Sim().spyJobs())
        if (j.zone == zone && zone >= 0 && rt.Sim().agentArrived(j))
            if (const Soldier* s = rt.Sim().soldier(j.agent)) return s->name.c_str();
    return "";
}

// Our agent of that name was killed in a fight the game showed.
bool AgentFell(std::monostate, RE::BSFixedString a_name) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().agentFell(a_name.c_str())) return false;
    Log(std::string("Agent fell: ") + a_name.c_str());
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return true;
}

// Strike / Stay hidden for the agent on that row of SpyAgentRows: 1 now hidden, 0 now
// strikes when we attack his sector, -1 not an agent in an enemy sector.
std::int32_t ToggleSpyHidden(std::monostate, std::int32_t a_row) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_row < 0) return -1;
    auto& sim = rt.Sim();
    const auto i = static_cast<std::size_t>(a_row);
    if (i >= sim.spyJobs().size()) return -1;
    const bool hidden = !sim.spyJobs()[i].hidden;
    if (!sim.setSpyHidden(i, hidden)) return -1;
    Log(std::string("Agent at ") + sim.zoneName(sim.spyJobs()[i].zone) + (hidden ? ": stays hidden" : ": strikes"));
    return hidden ? 1 : 0;
}

// How a battle is fought on defense (2026-11-22): [they attacked us (1/0), our DefensePlan
// (when they attacked), their plan (DefensePlan when we attacked, EnemyPlan when they did),
// the share of their men down at which they break in 3D, the same for ours]; empty if none.
std::vector<float> BattleDefense(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<float> out;
    const Battle* b = rt.Loaded() && a_battle > 0 ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return out;
    const bool defense = b->kind == BattleKind::ZoneDefense || b->kind == BattleKind::CheckpointDefense ||
                         b->kind == BattleKind::SettlementDefense;
    auto breakShare = [](DefensePlan p) {
        return p == DefensePlan::Hold ? 0.75f : p == DefensePlan::Scatter ? 0.3f : p == DefensePlan::Sally ? 0.6f : 0.5f;
    };
    const auto theirs = static_cast<DefensePlan>(std::min<int>(b->enemyPlan, 5));
    const auto ours = static_cast<DefensePlan>(std::min<int>(b->ourDefense, 5));
    out.push_back(defense ? 1.0f : 0.0f);
    out.push_back(static_cast<float>(b->ourDefense));
    out.push_back(static_cast<float>(b->enemyPlan));
    out.push_back(defense ? 0.5f : breakShare(theirs));
    out.push_back(defense ? breakShare(ours) : 0.5f);
    return out;
}

bool SetOurDefense(std::monostate, std::int32_t a_battle, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_battle <= 0 || !rt.Sim().setOurDefense(static_cast<std::uint32_t>(a_battle), a_plan)) return false;
    Log("Battle #" + std::to_string(a_battle) + ": we defend: " + ourDefenseName(static_cast<DefensePlan>(a_plan)));
    return true;
}

// The barrage on a battle (2026-11-22): [the battery's name, "1" if a spotter sees the
// target]; empty if no battery covers it.
std::vector<RE::BSFixedString> BarrageFrom(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    const Battle* b = rt.Loaded() && a_battle > 0 ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return out;
    std::string id = rt.Sim().firingBattery(b->pos);
    if (id.empty()) id = rt.Sim().balance().artilleryNode;  // the shells were counted at the start
    const NodeIndex n = rt.Graph().find(id);
    out.emplace_back(n != kInvalidNode ? rt.Graph().node(n).name.c_str() : "the Castle");
    out.emplace_back(rt.Sim().spotted(b->pos) ? "1" : "0");
    return out;
}

RE::BSFixedString OurDefenseName(std::monostate, std::int32_t a_plan) {
    return a_plan >= 0 && a_plan < static_cast<int>(DefensePlan::Count) ? ourDefenseName(static_cast<DefensePlan>(a_plan)) : "";
}

// The row (SpyAgentRows) of our agent in that sector, -1 none (on the road there counts).
std::int32_t SpyJobRowIn(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const int zone = rt.Sim().findZone(a_zone.c_str());
    const auto& jobs = rt.Sim().spyJobs();
    for (std::size_t i = 0; i < jobs.size(); ++i)
        if (zone >= 0 && jobs[i].zone == zone) return static_cast<std::int32_t>(i);
    return -1;
}

// "Sgt. Rosa Whitfield" for that row of SpyAgentRows ("" none).
RE::BSFixedString SpyJobName(std::monostate, std::int32_t a_row) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_row < 0 || static_cast<std::size_t>(a_row) >= rt.Sim().spyJobs().size()) return "";
    const Soldier* s = rt.Sim().soldier(rt.Sim().spyJobs()[static_cast<std::size_t>(a_row)].agent);
    return s ? (std::string(rankName(s->rank)) + " " + s->name).c_str() : "";
}

// Our agent in that sector stays hidden when we attack it.
bool SpyHiddenIn(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const int zone = rt.Sim().findZone(a_zone.c_str());
    for (const auto& j : rt.Sim().spyJobs())  // on the road there too: the order stands
        if (zone >= 0 && j.zone == zone) return j.hidden;
    return false;
}

// Where our agent waits at a sector: [x, y], out from their place toward the player and
// clear of the ground their people hold outdoors.
std::vector<float> AgentWaitPoint(std::monostate, std::int32_t a_zone, float a_heartX, float a_heartY, float a_fromX,
                                  float a_fromY, float a_minOut, float a_maxOut) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const Vec2 p = rt.Sim().agentWaitPoint(a_zone, {a_heartX, a_heartY}, {a_fromX, a_fromY}, a_minOut, a_maxOut);
    return {static_cast<float>(p.x), static_cast<float>(p.y)};
}

// The game found no leader alive for our agent to stay with: he comes home.
bool RecallAgent(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().recallAgent(a_zone, "no leader there to stay with")) return false;
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return true;
}

// A soldier's name is a woman's (names.json "female"): the disguise is a woman too.
bool NameIsFemale(std::monostate, RE::BSFixedString a_name) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().balance().nameIsFemale(a_name.c_str());
}

// Engine Legendary INNR overwrites ActorBase::SetName; reject Legendary disguises.
bool IsLegendaryName(std::monostate, RE::BSFixedString a_name) {
    std::string s = a_name.c_str() ? a_name.c_str() : "";
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s.find("legendary ") != std::string::npos || s == "legendary";
}

// Idempotent disguised-agent name: "Agent <name> (<disguise>)" without double-wrapping.
RE::BSFixedString FormatAgentName(std::monostate, RE::BSFixedString a_agent, RE::BSFixedString a_disguise) {
    const std::string agent = a_agent.c_str() ? a_agent.c_str() : "";
    const std::string disguise = a_disguise.c_str() ? a_disguise.c_str() : "";
    if (agent.empty()) return "";
    if (disguise.rfind("Agent ", 0) == 0) return disguise.c_str();
    if (disguise.empty()) return ("Agent " + agent).c_str();
    return ("Agent " + agent + " (" + disguise + ")").c_str();
}

// The NPC our agent's body is made from: the faction's own sex-fixed face picked by the
// agent's name (Balance::agentFaces), 0 when the faction has none (its levelled list).
std::int32_t AgentFaceForm(std::monostate, RE::BSFixedString a_agent, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    return static_cast<std::int32_t>(rt.Sim().balance().agentFaceFor(a_faction.c_str() ? a_faction.c_str() : "",
                                                                     a_agent.c_str() ? a_agent.c_str() : ""));
}

// Main thread: the name the crosshair and HUD show for this one actor ("Agent Rosa Delgado
// (Gunner)"), set on the reference, so his base (shared by every Gunner made from it) keeps
// its own name.
bool SetAgentDisplayName(std::monostate, RE::Actor* a_actor, RE::BSFixedString a_name) {
    if (!a_actor || a_actor->IsDeleted() || !a_name.c_str() || !*a_name.c_str()) return false;
    if (!a_actor->extraList) a_actor->extraList = RE::make_smart<RE::ExtraDataList>();
    if (!a_actor->extraList) return false;
    a_actor->extraList->SetOverrideName(a_name.c_str());
    return true;
}

float EnemySpyLevel(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().enemySpies()) : 0.0f;
}

// Fallout4.esm references that may be the sector's leader, nearest its heart first.
std::vector<std::int32_t> ZoneLeaderRefs(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (std::uint32_t id : rt.Sim().zoneLeaders(a_zone)) out.push_back(static_cast<std::int32_t>(id));
    return out;
}

// The leader our agent found is dead (the game saw him die).
bool LeaderKilled(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().leaderKilled(a_zone)) return false;
    Log("Leader of " + rt.Sim().zoneName(a_zone) + " killed: the sector is weaker");
    InvalidateMapCaches();
    return true;
}

// ------------------------------------------------------------- relief we send (2026-11-22)

namespace {
bool settlementFighting(const LogisticsSim& sim, NodeIndex n) {
    for (const auto& b : sim.battles())
        if (b.node == n && b.kind == BattleKind::SettlementDefense && b.outcome == BattleOutcome::Ongoing) return true;
    return false;
}
bool zoneFighting(const LogisticsSim& sim, int zone) {
    for (const auto& b : sim.battles())
        if (b.zone == zone && b.kind == BattleKind::ZoneDefense && b.outcome == BattleOutcome::Ongoing) return true;
    return false;
}
}  // namespace

// What can be helped: kind 0 convoys under ambush (caravan ids), 1 settlements of ours
// under attack (node ids), 2 sectors of ours under attack (zone ids). Only what we know
// of: an attack nobody has seen yet is not listed.
std::vector<RE::BSFixedString> ReliefTargets(std::monostate, std::int32_t a_kind) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    if (a_kind == 0) {
        for (const auto& c : sim.caravans())
            if (c.state == CaravanState::UnderAttack) out.emplace_back(std::to_string(c.id).c_str());
    } else if (a_kind == 1) {
        for (const auto& s : sim.settlements())
            if (!s.occupied && ((s.underAttack && s.warnAt <= 0.0) || settlementFighting(sim, s.node)))
                out.emplace_back(sim.graph().node(s.node).id.c_str());
    } else if (a_kind == 2) {
        const auto& zones = sim.threat().zones();
        for (std::size_t i = 0; i < zones.size(); ++i)
            if (zones[i].playerHeld && ((zones[i].underAttack && zones[i].warnAt <= 0.0) || zoneFighting(sim, static_cast<int>(i))))
                out.emplace_back(zones[i].id.c_str());
    }
    return out;
}

// Their names, in the same order.
std::vector<RE::BSFixedString> ReliefTargetNames(std::monostate, std::int32_t a_kind, std::vector<RE::BSFixedString> a_ids) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    for (const auto& idf : a_ids) {
        const std::string id = idf.c_str();
        std::string name = id;
        if (a_kind == 0) {
            name = "Convoy #" + id;
        } else if (a_kind == 1) {
            const NodeIndex n = sim.graph().find(id);
            if (n != kInvalidNode) name = sim.nodeDisplayName(n);
        } else {
            const int z = sim.findZone(id);
            if (z >= 0) name = sim.zoneName(z);
        }
        // who attacks and how long it holds, so the rows can be told apart at a glance
        const auto a = sim.reliefAdvice(a_kind, id, -1);
        if (a.ok) {
            std::string tail = a.enemy;
            if (a.fighting) {
                tail += tail.empty() ? "fighting" : ", fighting";
            } else if (a.hoursLeft >= 0.0) {
                char h[16];
                std::snprintf(h, sizeof(h), "%.1f h", a.hoursLeft);
                tail += (tail.empty() ? "" : ", ") + std::string(h);
            }
            if (!tail.empty()) name += " (" + tail + ")";
        }
        out.emplace_back(name.c_str());
    }
    return out;
}

// Where help can come from: "" the reserve first, then our sectors with men to spare
// that are not fighting themselves.
std::vector<RE::BSFixedString> ReliefSources(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    out.emplace_back("");
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    const auto& zones = sim.threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i)
        if (zones[i].playerHeld && zones[i].garrison >= 1.0 && !zones[i].underAttack &&
            !zoneFighting(sim, static_cast<int>(i)))
            out.emplace_back(zones[i].id.c_str());
    return out;
}

// Men a source can send (the reserve, or a sector's garrison).
float ReliefMenAt(std::monostate, RE::BSFixedString a_from) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0.0f;
    const std::string from = a_from.c_str();
    if (from.empty()) return static_cast<float>(std::floor(rt.Sim().manpower()));
    const int z = rt.Sim().findZone(from);
    return z >= 0 ? static_cast<float>(std::floor(rt.Sim().threat().zones()[static_cast<std::size_t>(z)].garrison)) : 0.0f;
}

namespace {
bool reliefTargetPos(const LogisticsSim& sim, int kind, const std::string& id, Vec2& to) {
    if (kind == 0) {
        for (const auto& c : sim.caravans())
            if (std::to_string(c.id) == id) {
                to = sim.positionOf(c);
                return true;
            }
    } else if (kind == 1) {
        const NodeIndex n = sim.graph().find(id);
        if (n != kInvalidNode) {
            to = sim.graph().node(n).pos;
            return true;
        }
    } else {
        const int z = sim.findZone(id);
        if (z >= 0) {
            to = sim.threat().zones()[static_cast<std::size_t>(z)].center;
            return true;
        }
    }
    return false;
}
}  // namespace

// Hours for help from a source to reach the target, -1 if unknown.
float ReliefHoursTo(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, RE::BSFixedString a_from) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1.0f;
    Vec2 to;
    if (!reliefTargetPos(rt.Sim(), a_kind, a_target.c_str(), to)) return -1.0f;
    const std::string from = a_from.c_str();
    return static_cast<float>(rt.Sim().reliefHours(from.empty() ? -1 : rt.Sim().findZone(from), to));
}

// What sending help would do: [ok, hoursLeft (-1 fighting now), winAlone, available,
// hoursThere, inTime, advised men, winWith]; ok 0 when there is nothing to help.
std::vector<float> ReliefAdvice(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, RE::BSFixedString a_from,
                                float a_men) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {0.0f};
    const std::string from = a_from.c_str();
    const int fromZone = from.empty() ? -1 : rt.Sim().findZone(from);
    if (!from.empty() && fromZone < 0) return {0.0f};
    const auto a = rt.Sim().reliefAdvice(a_kind, a_target.c_str(), fromZone, static_cast<int>(std::floor(a_men)));
    if (!a.ok) return {0.0f};
    return {1.0f,
            static_cast<float>(a.hoursLeft),
            static_cast<float>(a.winAlone),
            static_cast<float>(a.available),
            static_cast<float>(a.hoursThere),
            a.inTime ? 1.0f : 0.0f,
            static_cast<float>(a.advised),
            static_cast<float>(a.winWith)};
}

// Where the help would go (a_part 0: "Sanctuary -> Red Rocket" for a convoy, its route, else
// the place) or who attacks there (a_part 1); "" when there is nothing to help.
RE::BSFixedString ReliefWhere(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, std::int32_t a_part) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto a = rt.Sim().reliefAdvice(a_kind, a_target.c_str(), -1);
    if (!a.ok) return "";
    return (a_part == 1 ? a.enemy : a.where).c_str();
}

// Sends it: the relief id, 0 if refused.
std::int32_t SendReliefWith(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_men,
                            RE::BSFixedString a_from, std::int32_t a_officer) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const std::string from = a_from.c_str();
    const int fromZone = from.empty() ? -1 : rt.Sim().findZone(from);
    if (!from.empty() && fromZone < 0) return 0;
    const auto id = rt.Sim().sendRelief(a_kind, a_target.c_str(), a_men, fromZone,
                                        static_cast<std::uint32_t>(std::max(0, a_officer)));
    if (id) {
        Log("Relief #" + std::to_string(id) + " sent: kind " + std::to_string(a_kind) + " to '" + a_target.c_str() +
            "', " + std::to_string(static_cast<int>(a_men)) + " men from " + (from.empty() ? "the reserve" : "'" + from + "'"));
        InvalidateMapCaches();
    }
    return static_cast<std::int32_t>(id);
}

std::int32_t SendRelief(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_men, RE::BSFixedString a_from) {
    return SendReliefWith({}, a_kind, a_target, a_men, a_from, 0);
}

// Our relief on its way, one line each.
std::vector<RE::BSFixedString> OurReliefRows(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    for (const auto& r : sim.ourReliefs()) {
        std::string where = r.target;
        if (r.kind == 0) where = "convoy #" + r.target;
        else if (r.kind == 1) {
            const NodeIndex n = sim.graph().find(r.target);
            if (n != kInvalidNode) where = sim.graph().node(n).name;
        } else {
            const int z = sim.findZone(r.target);
            if (z >= 0) where = sim.zoneName(z);
        }
        const int hours = static_cast<int>(std::ceil(std::max(0.0, r.arrive - sim.now()) * 10.0));
        out.emplace_back((std::to_string(static_cast<int>(r.men)) + " men to " + where + ", " +
                          std::to_string(hours / 10) + "." + std::to_string(hours % 10) + " h")
                             .c_str());
    }
    return out;
}

// 0 off, 1 attack, 2 hold, 3 fall back.
void SetFrontStance(std::monostate, std::int32_t a_stance) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setFrontStance(static_cast<FrontStance>(std::clamp(a_stance, 0, 3)));
}

std::int32_t FrontStanceNow(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().frontStance()) : 0;
}

void SetAutoGarrison(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setAutoGarrison(a_on);
}

bool AutoGarrisonOn(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().autoGarrison();
}

// ------------------------------------------------------------- relief, feints, quartermaster

void SetQuartermaster(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setQuartermaster(a_on);
}

bool QuartermasterOn(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().quartermaster();
}

RE::BSFixedString ArsenalNode(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? RE::BSFixedString(rt.BalanceData().artilleryNode.c_str()) : RE::BSFixedString("");
}

// Enemy men on their way to relieve a battle (not yet arrived).
float ReliefOnWay(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().reliefOnWay(static_cast<std::uint32_t>(a_battle))) : 0.0f;
}

// "Sgt. Walter Brennan" lines of the named soldiers in a battle.
std::vector<RE::BSFixedString> SoldiersInBattle(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto id : rt.Sim().soldiersIn(static_cast<std::uint32_t>(a_battle)))
        if (const Soldier* s = rt.Sim().soldier(id)) out.emplace_back((std::string(rankName(s->rank)) + " " + s->name).c_str());
    return out;
}

// Rear camps behind a big front: our camps, "|", enemy camps.
std::vector<RE::BSFixedString> RearCampSites(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    const auto& zones = sim.threat().zones();
    auto campIn = [&](bool ours) {
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& z = zones[i];
            if (z.skipped) continue;
            if (ours && !(z.playerHeld && sim.isFrontline(static_cast<int>(i)))) continue;
            if (!ours && (z.playerHeld || z.activity <= 0.0 || sim.balance().doctrine(z.faction).retreatShare <= 0.0)) continue;
            NodeIndex best = kInvalidNode;
            double bestDist = 0.0;
            for (NodeIndex n = 0; n < rt.Graph().nodeCount(); ++n) {
                const auto& node = rt.Graph().node(n);
                if (node.kind != NodeKind::Junction) continue;
                // not where a post stands (ours or theirs: seen 2026-11-24, a Gunner camp at the
                // post we had just taken at Boston Common, its men back after each fast travel)
                if (sim.postAt(node.id)) continue;
                const double d = distance(node.pos, z.center);
                if (d <= z.radius && (best == kInvalidNode || d < bestDist)) {
                    best = n;
                    bestDist = d;
                }
            }
            if (best != kInvalidNode) out.emplace_back(rt.Graph().node(best).id.c_str());
        }
    };
    campIn(true);
    out.emplace_back("|");
    campIn(false);
    return out;
}

// Fighters per side in a 3D battle (balance.json battle3DMax).
std::int32_t Battle3DMax(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().balance().battle3DMax : 12;
}

// ------------------------------------------------------------- garrisons & zones

float ReinforceBattle(std::monostate, std::int32_t a_battle, float a_minutemen) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0.0f;
    const double sent = rt.Sim().reinforceBattle(static_cast<std::uint32_t>(a_battle), a_minutemen);
    if (sent > 0.0) InvalidateMapCaches();
    return static_cast<float>(sent);
}

std::vector<RE::BSFixedString> GarrisonPlaces(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& z : rt.Sim().threat().zones())
        if (z.playerHeld && !z.skipped && !z.heldElsewhere) out.emplace_back(z.id.c_str());
    for (const NodeIndex n : rt.Sim().ownedSettlements()) {
        if (n >= rt.Graph().nodeCount()) continue;
        const std::string& id = rt.Graph().node(n).id;
        const SettlementState* s = rt.Sim().settlement(id);
        if (!s || !s->occupied) out.emplace_back(id.c_str());
    }
    return out;
}

std::int32_t GarrisonSectorCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    if (rt.Loaded())
        for (const auto& z : rt.Sim().threat().zones()) n += z.playerHeld && !z.skipped && !z.heldElsewhere ? 1 : 0;
    return n;
}

float SettlementGarrison(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const SettlementState* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s ? static_cast<float>(s->garrison) : 0.0f;
}

float ZoneGarrison(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0.0f;
    const auto& zones = rt.Sim().threat().zones();
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return 0.0f;
    const auto& z = zones[static_cast<std::size_t>(a_zone)];
    return z.playerHeld ? static_cast<float>(z.garrison) : 0.0f;
}

float AssignGarrison(std::monostate, std::int32_t a_zone, float a_troops) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0.0f;
    const double moved = rt.Sim().assignGarrison(a_zone, a_troops);
    if (moved != 0.0) InvalidateMapCaches();
    return static_cast<float>(moved);
}

std::int32_t ZoneCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().threat().zones().size()) : 0;
}

RE::BSFixedString ZoneId(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size()
               ? zones[static_cast<std::size_t>(a_zone)].id.c_str()
               : "";
}

RE::BSFixedString ZoneLair(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    for (NodeIndex i = 0; i < rt.Graph().nodeCount(); ++i)
        if (rt.Sim().zoneOfLair(i) == a_zone) return rt.Graph().node(i).id.c_str();
    return "";
}

RE::BSFixedString ZoneName(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size() ? rt.Sim().zoneName(a_zone).c_str() : "";
}

std::int32_t FindZone(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().findZone(a_zone.c_str()) : -1;
}

bool ZoneUnderAttack(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size() &&
           zones[static_cast<std::size_t>(a_zone)].underAttack;
}

bool WithdrawZone(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().withdrawZone(a_zone);
    if (ok) InvalidateMapCaches();
    return ok;
}

bool DefendZone(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().playerDefendsZone(a_zone);
    if (ok) InvalidateMapCaches();
    return ok;
}

// ------------------------------------------------- an attack where the player is (sim.hpp)

// The sector whose attack has reached it and waits for the player there, -1 none.
std::int32_t ZoneAttackAtHand(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().zoneAttackAtHand() : -1;
}

// The attackers' head count for a sector under attack (0 if none).
float ZoneAttackers(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().zoneAttackers(a_zone)) : 0.0f;
}

// The player left his sector's defense having killed a_share of them: the garrison fights
// the rest in rounds.
bool LeaveZoneDefense(std::monostate, std::int32_t a_zone, float a_share) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().playerLeavesZoneDefense(a_zone, a_share);
    if (ok) InvalidateMapCaches();
    return ok;
}

std::mutex g_wakeMutex;
std::string g_wokenFor;             // the place whose attack woke the player, for the scripts
std::atomic<bool> g_sleepWatch{false};
std::atomic<std::uint32_t> g_sleepWatchFrames{0u};

// The place whose attack woke the player from sleep or a wait, once ("" none).
RE::BSFixedString WokenFor(std::monostate) {
    std::string where;
    {
        std::scoped_lock lock(g_wakeMutex);
        where.swap(g_wokenFor);
    }
    return RE::BSFixedString(where.c_str());
}

namespace {
RunawayGuard g_sleepRunaway;

// Each frame while the sleep / wait menu is open (F4SE task, main thread): the war moves on
// with the game clock, and an attack reaching the place where the player is closes the menu.
// The next frame's task goes by way of the UI queue (NextFrameMain): put straight back on the
// main queue it ran again at once, 200,000 times in one go, and never watched past one frame.
void SleepWatchFrame() {
    if (!g_sleepWatch.load()) return;
    if (++g_sleepWatchFrames > 200000u) {  // a stuck menu event: stop asking
        g_sleepWatch = false;
        return;
    }
    std::string where;
    bool wake = false;
    if (auto* cal = RE::Calendar::GetSingleton(); cal && cal->gameDaysPassed) {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (rt.Loaded() && rt.BalanceData().wakeFromSleep) {
            rt.AdvanceToGameDays(cal->gameDaysPassed->GetValue());
            wake = rt.Sim().attackAtHand(&where);
        }
    }
    if (wake) {
        g_sleepWatch = false;
        if (where.empty()) where = "our place";
        {
            std::scoped_lock lock(g_wakeMutex);
            g_wokenFor = where;
        }
        Log("Woken: they are at " + where + ", where the player is; the sleep / wait menu closed");
        if (auto* queue = RE::UIMessageQueue::GetSingleton())
            queue->AddMessage(RE::BSFixedString("SleepWaitMenu"), RE::UI_MESSAGE_TYPE::kHide);
        return;
    }
    if (g_sleepRunaway.Runaway()) {  // not once a frame: stop rather than freeze the game
        Log("Sleep watch: ran without the game's frames, stopped");
        g_sleepWatch = false;
        return;
    }
    if (!NextFrameMain([]() { SleepWatchFrame(); })) g_sleepWatch = false;
}
}  // namespace

void StartSleepWatch(bool a_opening) {
    if (!a_opening) {
        g_sleepWatch = false;
        return;
    }
    if (g_sleepWatch.exchange(true)) return;
    g_sleepWatchFrames = 0u;
    if (const auto* tasks = F4SE::GetTaskInterface())
        tasks->AddTask([]() { SleepWatchFrame(); });
    else
        g_sleepWatch = false;
}

bool ResolveZoneBattle(std::monostate, std::int32_t a_zone, bool a_won, float a_garrisonLost) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().resolveZoneBattle(a_zone, a_won, a_garrisonLost);
    if (ok) InvalidateMapCaches();
    return ok;
}

// ------------------------------------------------------------- settlements

bool SettlementOccupied(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().isOccupied(rt.Graph().find(a_node.c_str()));
}

bool SettlementUnderAttack(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s && s->underAttack;
}

std::int32_t SettlementBattle(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return 0;
    for (const auto& b : rt.Sim().battles())
        if (b.node == n && b.kind == BattleKind::SettlementDefense && b.outcome == BattleOutcome::Ongoing)
            return static_cast<std::int32_t>(b.id);
    return 0;
}

std::int32_t OccupiedCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().occupiedCount() : 0;
}

RE::BSFixedString SettlementEnemy(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s ? s->attacker.c_str() : "";
}

float Occupiers(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s && s->occupied ? static_cast<float>(s->occupiers) : 0.0f;
}

void SetSettlementDefense(std::monostate, RE::BSFixedString a_node, float a_rating, float a_settlers) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded() && rt.Sim().setSettlementDefense(a_node.c_str(), a_rating, a_settlers)) InvalidateMapCaches();
}

void SetSettlementHappiness(std::monostate, RE::BSFixedString a_node, float a_happiness) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setSettlementHappiness(a_node.c_str(), a_happiness);
}

bool SettlementUprisingUnderWay(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().uprisingUnderWay(a_node.c_str());
}

bool SettlementUprising(std::monostate, RE::BSFixedString a_node) {  // console tests
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().settlementUprising(a_node.c_str())) return false;
    InvalidateMapCaches();
    FlushEvents(rt);
    return true;
}

float AssignSettlementGarrison(std::monostate, RE::BSFixedString a_node, float a_troops) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0.0f;
    const double moved = rt.Sim().assignSettlementGarrison(a_node.c_str(), a_troops);
    if (moved != 0.0) InvalidateMapCaches();
    return static_cast<float>(moved);
}

bool AttackSettlement(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().attackSettlement(a_node.c_str())) return false;
    InvalidateMapCaches();
    FlushEvents(rt);
    return true;
}

bool WithdrawSettlement(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().withdrawSettlement(a_node.c_str())) return false;
    InvalidateMapCaches();
    FlushEvents(rt);
    return true;
}

std::int32_t OrderLiberation(std::monostate, RE::BSFixedString a_node, float a_minutemen, float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().orderLiberation(a_node.c_str(), a_minutemen, a_synths, PlanOf(a_plan));
    if (id) {
        SyncLyingLowFlag(rt.Sim());
        InvalidateMapCaches();
    }
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

bool DamageOccupiers(std::monostate, RE::BSFixedString a_node, float a_share) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().damageOccupiers(a_node.c_str(), a_share)) return false;
    InvalidateMapCaches();
    FlushEvents(rt);
    return true;
}

bool PlayerDefendsSettlement(std::monostate, RE::BSFixedString a_node, bool a_present) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().playerDefendsSettlement(a_node.c_str(), a_present);
    if (ok) InvalidateMapCaches();
    return ok;
}

bool ResolveSettlementBattle(std::monostate, RE::BSFixedString a_node, bool a_won) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().resolveSettlementBattle(a_node.c_str(), a_won)) return false;
    InvalidateMapCaches();
    FlushEvents(rt);
    return true;
}

bool DamageAttackers(std::monostate, RE::BSFixedString a_node, float a_share) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().damageAttackers(a_node.c_str(), a_share);
    if (ok) InvalidateMapCaches();
    return ok;
}

float SettlementAttackers(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().settlementAttackers(a_node.c_str())) : 0.0f;
}

constexpr std::string_view kOccupiedSuffix = " - OCCUPIED";

bool SetOccupiedName(RE::BGSLocalizedString& a_name, bool a_occupied) {
    const std::string current(a_name.c_str() ? a_name.c_str() : "");
    if (current.empty()) return false;
    const bool marked = current.ends_with(kOccupiedSuffix);
    if (a_occupied && !marked) {
        a_name = current + std::string(kOccupiedSuffix);
    } else if (!a_occupied && marked) {
        a_name = current.substr(0, current.size() - kOccupiedSuffix.size());
    } else {
        return false;
    }
    return true;
}

void UpdatePipboyMarkerName(const RE::MapMarkerData* a_data, const std::string& a_name) {
    auto* mgr = RE::PipboyDataManager::GetSingleton();
    if (!mgr || !a_data) return;
    const auto& markers = mgr->mapData.travelLocationsMarkers;
    const auto it = markers.find(a_data);
    if (it == markers.end() || !it->second) {
        Log("Pip-Boy: marker not in the map data (not discovered yet?)");
        return;
    }
    auto* obj = it->second;
    const auto vtableOf = [](const void* a_p) { return *static_cast<const std::uintptr_t*>(a_p); };
    if (vtableOf(obj) != RE::VTABLE::PipboyObject[0].address()) {
        Log("Pip-Boy: unexpected marker object, name not changed");
        return;
    }
    const auto member = obj->memberMap.find(RE::BSFixedString("Name"));
    if (member == obj->memberMap.end() || !member->second) {
        std::string keys;
        for (const auto& [key, value] : obj->memberMap) keys += std::string(key.c_str()) + " ";
        Log("Pip-Boy: no Name member; members: " + keys);
        return;
    }
    auto* value = member->second;
    auto* text = reinterpret_cast<std::byte*>(value) + sizeof(RE::PipboyValue);
    const auto vt = vtableOf(value);
    if (vt == RE::VTABLE::PipboyPrimitiveValue_BSFixedString_[0].address()) {
        *reinterpret_cast<RE::BSFixedString*>(text) = a_name;
    } else if (vt == RE::VTABLE::PipboyPrimitiveValue_BSFixedStringCS_[0].address()) {
        *reinterpret_cast<RE::BSFixedStringCS*>(text) = a_name;
    } else if (vt == RE::VTABLE::PipboyPrimitiveValue_BGSLocalizedString_[0].address()) {
        *reinterpret_cast<RE::BGSLocalizedString*>(text) = std::string_view(a_name);
    } else {
        Log("Pip-Boy: Name is not a known string type, not changed");
        return;
    }
    for (auto* v = value; v; v = v->m_parent) {
        v->m_isDirtyGame = true;
        v->m_isDirtyToCompanion = true;
    }
    Log("Pip-Boy: marker name set to '" + a_name + "'");
}

// Runs on the main thread (bound false).
bool MarkOccupied(std::monostate, RE::BGSLocation* a_loc, RE::TESObjectREFR* a_marker, bool a_occupied) {
    if (!a_loc) return false;
    auto& locName = static_cast<RE::TESFullName*>(a_loc)->fullName;
    const bool locChanged = SetOccupiedName(locName, a_occupied);
    bool markerFound = false, markerChanged = false;
    RE::NiPointer<RE::TESObjectREFR> fallback;
    if (!a_marker) {
        fallback = a_loc->worldLocMarker.get();
        a_marker = fallback.get();
    }
    if (a_marker && a_marker->extraList) {
        if (auto* extra = a_marker->extraList->GetByType<RE::ExtraMapMarker>(); extra && extra->mapMarkerData) {
            markerFound = true;
            markerChanged = SetOccupiedName(extra->mapMarkerData->fullName, a_occupied);
            if (markerChanged) {
                const char* shown = extra->mapMarkerData->fullName.c_str();
                UpdatePipboyMarkerName(extra->mapMarkerData, shown ? shown : "");
            }
        }
    }
    if (locChanged || markerChanged || (a_occupied && !markerFound))
        Log(std::string("MarkOccupied ") + (a_occupied ? "on" : "off") + ": location '" +
            (locName.c_str() ? locName.c_str() : "") + "', marker " +
            (markerFound ? (markerChanged ? "renamed" : "has no own name") : "not found"));
    return locChanged || markerChanged;
}

// ------------------------------------------------------------- lair sweep & 3D crowd checks

bool LairNeedsSweep(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().lairNeedsSweep(a_lair.c_str());
}

bool LairSwept(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().lairSwept(a_lair.c_str());
    Log(std::string("Sweep closed: ") + a_lair.c_str() + (ok ? "" : " (was not waiting)"));
    if (ok) InvalidateMapCaches();
    return ok;
}

bool RequestSweep(std::monostate, RE::BSFixedString a_lair) {  // console tests
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().requestSweep(a_lair.c_str());
    Log(std::string("Sweep armed: ") + a_lair.c_str() + (ok ? "" : " (refused: not a lair we hold)"));
    if (ok) InvalidateMapCaches();
    return ok;
}

std::int32_t SweepPendingCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    std::int32_t n = 0;
    std::string ids;
    for (const auto& z : rt.Sim().threat().zones()) {
        if (!z.sweepPending) continue;
        ++n;
        ids += " " + z.id;
    }
    static std::int32_t last = -1;
    if (n != last) {
        Log("Sweep check (Controller tick): " + std::to_string(n) + " waiting" + ids);
        last = n;
    }
    return n;
}

std::vector<std::int32_t> SweepZones(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    const auto& zones = rt.Sim().threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (!zones[i].sweepPending) continue;
        bool lair = false;
        for (NodeIndex n = 0; n < rt.Graph().nodeCount() && !lair; ++n) lair = rt.Sim().zoneOfLair(n) == static_cast<int>(i);
        if (!lair) out.push_back(static_cast<std::int32_t>(i));
    }
    return out;
}

bool ZoneSwept(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().zoneSwept(a_zone);
    Log("Sweep closed: zone " + std::to_string(a_zone) + (ok ? "" : " (was not waiting)"));
    if (ok) InvalidateMapCaches();
    return ok;
}

std::vector<float> ZoneArea(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& zones = rt.Sim().threat().zones();
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return {};
    const auto& z = zones[static_cast<std::size_t>(a_zone)];
    return {static_cast<float>(z.center.x), static_cast<float>(z.center.y), static_cast<float>(z.radius)};
}

// Our sectors under attack, a line each for the Battles page (an attack on a held sector is not a
// battle of ours until it is fought, so the page said "No battle under way" while the super
// mutants walked on Faneuil Hall, 2026-12-06).
std::vector<RE::BSFixedString> ZoneAttackLines(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    const auto& zones = sim.threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || !z.underAttack) continue;
        const int zi = static_cast<int>(i);
        const int heads = static_cast<int>(std::ceil(sim.zoneAttackers(zi)));
        std::string when;
        if (z.playerDefending)
            when = "fighting now, you are there";
        else if (sim.now() >= z.attackDeadline)
            when = "at the gates";
        else {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "in %.1f h", z.attackDeadline - sim.now());
            when = buf;
        }
        std::string who = z.faction.empty() ? std::string("Enemy") : z.faction;
        out.emplace_back(("Attack on " + sim.zoneName(zi) + ": " + who + ", about " + std::to_string(std::max(1, heads)) + ", " + when).c_str());
    }
    return out;
}

RE::BSFixedString ZoneFaction(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& zones = rt.Sim().threat().zones();
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return "";
    return zones[static_cast<std::size_t>(a_zone)].faction.c_str();
}

bool Within(const RE::BGSLocation* a_loc, const RE::BGSLocation* a_parent) {
    int depth = 0;
    for (auto* l = a_loc; l && depth < 32; l = l->parentLoc, ++depth)
        if (l == a_parent) return true;
    return false;
}

// Runs on the main thread (bound false).
bool LocationWithin(std::monostate, RE::BGSLocation* a_loc, RE::BGSLocation* a_parent) {
    return a_loc && a_parent && Within(a_loc, a_parent);
}

// The Locations of the places we know (zones, sites, road nodes), with where each stands.
struct KnownPlaceLoc {
    const RE::BGSLocation* loc = nullptr;
    double x = 0.0, y = 0.0;
};

const RE::BGSLocation* LocationOfString(const std::string& a_spec) {
    std::string file;
    std::uint32_t id = 0;
    if (a_spec.empty() || !ParseFormString(a_spec, file, id)) return nullptr;
    if (_stricmp(file.c_str(), "Fallout4.esm") == 0) return RE::TESForm::GetFormByID<RE::BGSLocation>(id);
    auto* dh = RE::TESDataHandler::GetSingleton();
    return dh ? dh->LookupForm<RE::BGSLocation>(id, file) : nullptr;
}

const std::vector<KnownPlaceLoc>& KnownPlaceLocs() {
    static std::vector<KnownPlaceLoc> s_locs;
    static bool s_built = false;
    if (s_built) return s_locs;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return s_locs;
    auto add = [&](const std::string& spec, double x, double y) {
        const auto* loc = LocationOfString(spec);
        if (!loc) return;
        for (const auto& k : s_locs)
            if (k.loc == loc) return;
        s_locs.push_back({loc, x, y});
    };
    for (const auto& z : rt.Sim().threat().zones()) add(z.location, z.center.x, z.center.y);
    for (const auto& s : rt.Sim().sites()) add(s.location, s.pos.x, s.pos.y);
    const auto& g = rt.Graph();
    for (NodeIndex n = 0; n < g.nodeCount(); ++n) add(g.node(n).location, g.node(n).pos.x, g.node(n).pos.y);
    s_built = true;
    Log("Known place locations: " + std::to_string(s_locs.size()));
    return s_locs;
}

// One rule for every sweep (2026-11-28: the Back Street sweep killed the USS Riptide's raiders
// standing within its circle and the game called the Riptide cleared): someone whose current
// Location lies inside another place we know is that place's, never swept here. Ours is
// a_own when the sweep names it, else the known place standing nearest the sweep's centre;
// a place inside ours or holding ours (a parent Location) is not "another".
bool OtherPlacesPerson(RE::Actor* a_actor, const RE::BGSLocation* a_own, float a_x, float a_y) {
    const auto* here = a_actor ? a_actor->GetCurrentLocation() : nullptr;
    if (!here) return false;
    const auto& known = KnownPlaceLocs();
    const RE::BGSLocation* own = a_own;
    if (!own) {
        double best = 1e30;
        for (const auto& k : known) {
            const double d = (k.x - a_x) * (k.x - a_x) + (k.y - a_y) * (k.y - a_y);
            if (d < best) {
                best = d;
                own = k.loc;
            }
        }
    }
    for (const auto& k : known) {
        if (k.loc == own || !Within(here, k.loc)) continue;
        if (own && (Within(own, k.loc) || Within(k.loc, own))) continue;
        return true;
    }
    return false;
}

template <class F>
void ForLoadedActors(F&& a_fn) {
    auto* lists = RE::ProcessLists::GetSingleton();
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!lists || !player) return;
    const RE::TESObjectCELL* here = player->GetParentCell();
    if (!here) return;
    for (const auto* arr : {&lists->highActorHandles, &lists->middleHighActorHandles, &lists->middleLowActorHandles}) {
        for (const auto& handle : *arr) {
            const auto ptr = handle.get();
            RE::Actor* a = ptr.get();
            if (!a || a == player || a->IsDead(false)) continue;
            const RE::TESObjectCELL* cell = a->GetParentCell();
            if (!cell) continue;
            const bool same = here->IsExterior() ? (cell->IsExterior() && cell->worldSpace == here->worldSpace) : cell == here;
            if (same) a_fn(a);
        }
    }
}

bool OfFaction(RE::Actor* a_actor, const RE::TESFaction* a_faction) {
    if (!a_faction) return false;
    auto hasFac = [&](const RE::TESFaction* f) {
        if (!f) return false;
        if (a_actor->IsInFaction(f)) return true;
        auto* npc = a_actor->GetNPC();
        return npc && npc->IsInFaction(f);
    };
    if (hasFac(a_faction)) return true;
    // Faction companion creatures belong to their own creature factions rather than the main
    // humanoid faction (e.g. Mutant Hounds at Super Mutant sites, attack dogs at Raider camps).
    const RE::TESFormID fid = a_faction->GetFormID();
    if (fid == 0x00058305) {  // SuperMutantFaction -> MutantHoundFaction
        return hasFac(RE::TESForm::GetFormByID<RE::TESFaction>(0x000948B4));
    }
    if (fid == 0x0001CBED) {  // RaiderFaction -> ViciousDogFaction
        return hasFac(RE::TESForm::GetFormByID<RE::TESFaction>(0x0001D15B));
    }
    return false;
}

// Player allies, companions, Minutemen, and revealed undercover agents: never sweep or treat as hostile foes.
bool IsOurAlly(RE::Actor* a_actor) {
    if (!a_actor) return false;
    if (a_actor->boolFlags.any(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) return true;
    constexpr RE::TESFormID kAllyFactions[] = {
        0x00068043,  // MinutemenFaction
        0x00106C30,  // PlayerAllyFaction
        0x0001C21C,  // PlayerFaction
        0x00023C01,  // CurrentCompanionFaction
    };
    for (const RE::TESFormID id : kAllyFactions) {
        if (const auto* f = RE::TESForm::GetFormByID<RE::TESFaction>(id); f && a_actor->IsInFaction(f)) return true;
    }
    return false;
}

bool IsTurret(RE::Actor* a_actor) {
    constexpr RE::TESFormID kActorTypeTurret = 0x000B2BF3;
    const auto* npc = a_actor->GetNPC();
    if (npc && npc->HasKeywordID(kActorTypeTurret)) return true;
    return a_actor->race && a_actor->race->HasKeywordID(kActorTypeTurret);
}

// Surrendered captives and camp workers have both Aggression == 0 and Confidence == 0 and are
// not in combat. Vanilla Aggro-radius enemies (247 Lvl*Aggro* templates, e.g. rooftop Super
// Mutants) also have Aggression == 0 until approached, but keep Confidence >= 2 (Average..Foolhardy).
bool Calmed(RE::Actor* a_actor) {
    if (a_actor->IsInCombat()) return false;
    auto* av = RE::ActorValue::GetSingleton();
    if (!av || !av->aggression || !av->confidence) return false;
    return a_actor->GetActorValue(*av->aggression) <= 0.0f && a_actor->GetActorValue(*av->confidence) <= 0.0f;
}

bool Gone(RE::Actor* a_actor) {
    return a_actor->IsDisabled() || a_actor->IsDeleted();
}

bool InQuest(RE::Actor* a_actor) {
    return a_actor->extraList && a_actor->extraList->HasType(RE::EXTRA_DATA_TYPE::kAliasInstanceArray);
}

// One rule for every sweep and every count built on one: a place's people are those placed
// in a plugin file. A reference made while the game runs (0xFF...) is not one of them: our
// own battle attackers, squads, camp men and occupiers, or another mod's spawns. Seen
// 2026-11-29: the USS Riptide's zone sweep killed 6 of the 8 raiders spawned to attack Back
// Street Apparel in 3D and the defense counted as won.
bool MadeInPlay(const RE::Actor* a_actor) {
    return (a_actor->GetFormID() >> 24) == 0xFF;
}

std::vector<std::int32_t> IdsOf(const std::vector<RE::Actor*>& a_actors) {
    std::vector<std::int32_t> out;
    out.reserve(a_actors.size());
    for (auto* a : a_actors) out.push_back(static_cast<std::int32_t>(a->GetFormID()));
    return out;
}

// Runs on the main thread (bound false). Returns the occupied settlement node near (a_x, a_y)
// or matching the player's current Location, or "" if none.
RE::BSFixedString OccupiedNodeNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    const RE::BGSLocation* here = player ? player->GetCurrentLocation() : nullptr;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || rt.Sim().occupiedCount() <= 0) return "";
    const auto& sim = rt.Sim();
    const auto& g = rt.Graph();
    const double r = static_cast<double>(a_radius);
    for (NodeIndex n = 0; n < g.nodeCount(); ++n) {
        const auto& node = g.node(n);
        if (node.kind != NodeKind::Settlement) continue;
        const auto* s = sim.settlement(node.id);
        if (!s || !s->occupied) continue;
        if (distance(node.pos, {static_cast<double>(a_x), static_cast<double>(a_y)}) <= r) {
            return node.id.c_str();
        }
        if (here && !node.location.empty()) {
            std::string file;
            std::uint32_t id = 0;
            if (ParseFormString(node.location, file, id)) {
                const auto* loc = _stricmp(file.c_str(), "Fallout4.esm") == 0
                                      ? RE::TESForm::GetFormByID<RE::BGSLocation>(id)
                                      : (RE::TESDataHandler::GetSingleton()
                                             ? RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSLocation>(id, file)
                                             : nullptr);
                if (loc && Within(here, loc)) return node.id.c_str();
            }
        }
    }
    return "";
}

// Runs on the main thread (bound false).
std::vector<std::int32_t> SweepTargets(std::monostate, RE::BGSLocation* a_lair, RE::TESFaction* a_faction) {
    std::vector<RE::Actor*> out;
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!a_lair || !player) return {};
    int inside = 0, named = 0, quest = 0, friendly = 0, made = 0;
    ForLoadedActors([&](RE::Actor* a) {
        if (!Within(a->GetCurrentLocation(), a_lair)) return;
        if (MadeInPlay(a)) {
            ++made;
            return;
        }
        ++inside;
        if (IsOurAlly(a)) {
            ++friendly;
            return;
        }
        const auto* npc = a->GetNPC();
        if (!npc || npc->IsUnique() || npc->IsEssential() || npc->IsProtected()) {
            ++named;
            return;
        }
        // One of its faction lying in wait (disabled until a trigger wakes it: seen
        // 2026-11-21 at Revere Beach Station, 18 ferals "not hostile", up later) is one of
        // them; taken off for good (deleted) or calmed (a captive) is not.
        const bool mine = OfFaction(a, a_faction);
        if (a->IsDeleted() || (a->IsDisabled() && !mine) || Calmed(a) ||
            (!a->GetHostileToActor(player) && !mine && !IsTurret(a))) {
            ++friendly;
            return;
        }
        // Generic enabled enemy faction members attached to encounter/radiant quest aliases
        // count even before entering aggro radius; disabled quest actors and non-faction
        // non-hostile quest NPCs are left alone.
        if (InQuest(a)) {
            if (a->IsDisabled() || (!mine && !a->GetHostileToActor(player))) {
                ++friendly;
                return;
            }
            ++quest;
        }
        out.push_back(a);
    });
    if (inside > 0 || made > 0) {
        const std::string line = "Sweep " + std::string(RE::TESFullName::GetFullName(*a_lair)) + ": " +
                                 std::to_string(inside) + " alive inside, " + std::to_string(out.size()) +
                                 " to kill (" + std::to_string(quest) + " of them in quests), skipped " +
                                 std::to_string(named) + " named/essential, " + std::to_string(friendly) + " not hostile" +
                                 (made > 0 ? ", " + std::to_string(made) + " made in play" : "");
        static std::string last;
        if (line != last) Log(line);
        last = line;
    }
    return IdsOf(out);
}

// Runs on the main thread (bound false).
std::vector<std::int32_t> SweepTargetsNear(std::monostate, float a_x, float a_y, float a_radius, RE::TESFaction* a_faction) {
    std::vector<RE::Actor*> out;
    if (!a_faction) return {};
    const RE::NiPoint3 c{a_x, a_y, 0.0f};
    auto* player = RE::PlayerCharacter::GetSingleton();
    int inside = 0, others = 0, made = 0;
    ForLoadedActors([&](RE::Actor* a) {
        const float dx = a->data.location.x - c.x, dy = a->data.location.y - c.y;
        if (dx * dx + dy * dy > a_radius * a_radius) return;
        if (IsOurAlly(a)) return;
        if (MadeInPlay(a)) {
            ++made;
            return;
        }
        auto* npc = a->GetNPC();
        const bool mine = OfFaction(a, a_faction);
        if (!npc || !(mine || (IsTurret(a) && player && a->GetHostileToActor(player)))) return;
        if (OtherPlacesPerson(a, nullptr, a_x, a_y)) {
            ++others;
            return;
        }
        ++inside;
        if (npc->IsUnique() || npc->IsEssential() || npc->IsProtected()) return;
        // lying in wait (disabled) counts; deleted or calmed (a captive) does not
        if (a->IsDeleted() || Calmed(a)) return;
        // Generic enabled enemy faction members in encounter/radiant aliases count even before
        // aggro; disabled quest actors and non-faction non-hostiles are left alone.
        if (InQuest(a) && (a->IsDisabled() || (!mine && !(player && a->GetHostileToActor(player))))) return;
        out.push_back(a);
    });
    if (inside > 0 || others > 0 || made > 0) {
        const std::string line = "Sweep around " + std::to_string(static_cast<int>(a_x)) + ", " +
                                 std::to_string(static_cast<int>(a_y)) + ": " + std::to_string(inside) +
                                 " of the faction there, " + std::to_string(out.size()) + " to kill" +
                                 (others > 0 ? ", " + std::to_string(others) + " left to other places" : "") +
                                 (made > 0 ? ", " + std::to_string(made) + " made in play" : "");
        static std::string last;
        if (line != last) Log(line);
        last = line;
    }
    return IdsOf(out);
}

// Single-pass union of SweepTargetsNear(a_x, a_y, a_radius, a_faction) and
// SweepTargets(a_lair, a_faction). Indoors, matches purely by interior Location without
// comparing interior cell coordinates to exterior zone coordinates. Runs on the main thread.
std::vector<std::int32_t> SweepTargetsZone(std::monostate, float a_x, float a_y, float a_radius,
                                           RE::BGSLocation* a_lair, RE::TESFaction* a_faction) {
    std::vector<RE::Actor*> out;
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player || (!a_faction && !a_lair)) return {};
    const RE::TESObjectCELL* hereCell = player->GetParentCell();
    const bool outdoors = hereCell && hereCell->IsExterior();
    const bool playerInLoc = a_lair && Within(player->GetCurrentLocation(), a_lair);
    if (!outdoors && !playerInLoc) return {};
    const float r2 = a_radius * a_radius;
    int seen = 0, named = 0, quest = 0, skipped = 0, others = 0, made = 0;
    ForLoadedActors([&](RE::Actor* a) {
        const bool mine = a_faction && OfFaction(a, a_faction);
        const bool inLoc = a_lair && (Within(a->GetCurrentLocation(), a_lair) || (!outdoors && playerInLoc));
        const float dx = a->data.location.x - a_x, dy = a->data.location.y - a_y;
        const bool inArea = outdoors && a_faction && a_radius > 0.0f && (dx * dx + dy * dy <= r2);
        if (!inLoc && !inArea) return;
        if (MadeInPlay(a)) {
            ++made;
            return;
        }
        // within the circle only: one standing in another place we know is that place's
        if (!inLoc && OtherPlacesPerson(a, a_lair, a_x, a_y)) {
            ++others;
            return;
        }
        ++seen;
        if (IsOurAlly(a)) {
            ++skipped;
            return;
        }
        const auto* npc = a->GetNPC();
        if (!npc || npc->IsUnique() || npc->IsEssential() || npc->IsProtected()) {
            ++named;
            return;
        }
        if (a->IsDeleted() || Calmed(a)) {
            ++skipped;
            return;
        }
        const bool hostile = a->GetHostileToActor(player);
        bool match = false;
        if (inLoc) {
            if (!(a->IsDisabled() && !mine) && (hostile || mine || IsTurret(a))) match = true;
        }
        if (!match && inArea) {
            if (mine || (IsTurret(a) && hostile)) match = true;
        }
        if (!match) {
            ++skipped;
            return;
        }
        if (InQuest(a)) {
            if (a->IsDisabled() || (!mine && !hostile)) {
                ++skipped;
                return;
            }
            ++quest;
        }
        out.push_back(a);
    });
    if (seen > 0 || others > 0 || made > 0) {
        const std::string label = a_lair ? std::string(RE::TESFullName::GetFullName(*a_lair))
                                         : (std::to_string(static_cast<int>(a_x)) + ", " +
                                            std::to_string(static_cast<int>(a_y)));
        const std::string line = "Sweep zone " + label + (outdoors ? " (out)" : " (in)") + ": " +
                                 std::to_string(seen) + " alive, " + std::to_string(out.size()) + " to kill (" +
                                 std::to_string(quest) + " in quests), skipped " + std::to_string(named) +
                                 " named, " + std::to_string(skipped) + " calmed/other" +
                                 (others > 0 ? ", " + std::to_string(others) + " left to other places" : "") +
                                 (made > 0 ? ", " + std::to_string(made) + " made in play" : "");
        static std::string last;
        if (line != last) Log(line);
        last = line;
    }
    return IdsOf(out);
}

// Runs on the main thread (bound false). True if any living, enabled, non-ally hostile actor
// stands within a_radius of a_center.
bool HasHostilesNear(std::monostate, RE::TESObjectREFR* a_center, float a_radius) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!a_center || !player || a_radius <= 0.0f) return false;
    const RE::NiPoint3 c = a_center->data.location;
    const float r2 = a_radius * a_radius;
    bool found = false;
    ForLoadedActors([&](RE::Actor* a) {
        if (found) return;
        if (Gone(a) || Calmed(a) || IsOurAlly(a)) return;
        const float dx = a->data.location.x - c.x, dy = a->data.location.y - c.y;
        if (dx * dx + dy * dy > r2) return;
        if (a->GetHostileToActor(player) || a->IsInCombat()) found = true;
    });
    return found;
}

// The player inside the place of an assault whose people hold out inside (an interior
// cell whose Location is the sector's Location or within it): [battle id, the game's own
// people inside (sites.json folk of the places with that Location), that Location's form
// id in Fallout4.esm]. Empty when not. Runs on the main thread (bound false).
std::vector<std::int32_t> InsideBattleHere(std::monostate) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return {};
    const auto* cell = player->GetParentCell();
    const RE::BGSLocation* here = player->GetCurrentLocation();
    if (!cell || cell->IsExterior() || !here) return {};
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& sim = rt.Sim();
    const auto& zones = sim.threat().zones();
    for (const auto& b : sim.battles()) {
        if (b.outcome != dplc::BattleOutcome::Ongoing || b.kind != dplc::BattleKind::Assault || b.enemyInside < 0.5 ||
            b.zone < 0 || static_cast<std::size_t>(b.zone) >= zones.size())
            continue;
        const std::string& where = zones[static_cast<std::size_t>(b.zone)].location;
        std::string file;
        std::uint32_t id = 0;
        if (!ParseFormString(where, file, id) || _stricmp(file.c_str(), "Fallout4.esm") != 0) continue;
        const auto* loc = RE::TESForm::GetFormByID<RE::BGSLocation>(id);
        if (!loc || !Within(here, loc)) continue;
        int heads = 0;
        for (const auto& s : sim.sites())
            if (!s.skipped && s.location == where) heads += s.folkIn;
        return {static_cast<std::int32_t>(b.id), heads, static_cast<std::int32_t>(id)};
    }
    return {};
}

// [ok, share found dead, extras to spawn, heads alive now, squad size].
std::vector<float> EnterInside(std::monostate, std::int32_t a_battle, std::int32_t a_gameHeads, std::int32_t a_extrasAlive) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_battle <= 0) return {};
    const auto in = rt.Sim().enterInside(static_cast<std::uint32_t>(a_battle), a_gameHeads, a_extrasAlive);
    if (!in.ok) return {};
    Log("Battle #" + std::to_string(a_battle) + ": the player goes in (" + std::to_string(a_gameHeads) +
        " of the game's people inside, " + std::to_string(static_cast<int>(std::lround(in.sweep * 100.0))) +
        "% found dead, " + std::to_string(in.extras) + " extras, " + std::to_string(in.heads) + " alive)");
    // BattleState used to supply the remaining men immediately after entry.
    SyncLyingLowFlag(rt.Sim());
    float squad = static_cast<float>(rt.Sim().balance().insideSquadMax);
    const auto* battle = rt.Sim().battle(static_cast<std::uint32_t>(a_battle));
    if (battle && battle->outcome == BattleOutcome::Ongoing) {
        squad = std::min(squad, static_cast<float>(battle->ours()));
    }
    return {1.0f, static_cast<float>(in.sweep), static_cast<float>(in.extras), static_cast<float>(in.heads), squad};
}

// 0 no such battle, 1 it goes on, 2 the place is ours.
std::int32_t InsideReport(std::monostate, std::int32_t a_battle, std::int32_t a_kills, float a_oursLost, bool a_cellEmpty) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_battle <= 0) return 0;
    const int r = rt.Sim().insideReport(static_cast<std::uint32_t>(a_battle), a_kills, a_oursLost, a_cellEmpty);
    if (a_kills > 0 || a_oursLost > 0.0f || r == 2)
        Log("Battle #" + std::to_string(a_battle) + " inside: " + std::to_string(a_kills) + " of theirs killed, " +
            std::to_string(static_cast<int>(a_oursLost)) + " of ours lost" + (r == 2 ? ", the place is ours" : ""));
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return r;
}

bool LeaveInside(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_battle <= 0) return false;
    Log("Battle #" + std::to_string(a_battle) + ": the player came out");
    return rt.Sim().leaveInside(static_cast<std::uint32_t>(a_battle));
}

RE::TESFaction* NativeFaction(const std::string& a_native);

// A post's ground is its owner's: generic ones there hostile to the player and not of the
// owner's faction (a_owner "" = ours: anyone hostile to the player) - the place's
// creatures, another gang - are found dead when its set comes up (seen 2026-11-21 at
// Neponset Park: the place's mirelurks killed the Gunners' new post). Runs on the main
// thread (bound false).
std::vector<std::int32_t> PostGroundFoes(std::monostate, float a_x, float a_y, float a_radius, RE::BSFixedString a_owner) {
    std::vector<RE::Actor*> out;
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return {};
    const auto* owner = std::string_view(a_owner.c_str()).empty() ? nullptr : NativeFaction(a_owner.c_str());
    const auto* ours = RE::TESForm::GetFormByID<RE::TESFaction>(0x00068043);  // MinutemenFaction
    int kept = 0;
    ForLoadedActors([&](RE::Actor* a) {
        const float dx = a->data.location.x - a_x, dy = a->data.location.y - a_y;
        if (dx * dx + dy * dy > a_radius * a_radius) return;
        const auto* npc = a->GetNPC();
        if (!npc || npc->IsUnique() || npc->IsEssential() || npc->IsProtected() || Gone(a) || Calmed(a) || IsOurAlly(a)) return;
        if (!a->GetHostileToActor(player) || (owner && OfFaction(a, owner)) || (ours && OfFaction(a, ours))) return;
        // An enemy's post never takes a place's own people (one rule with the sweeps; 2026-12-04:
        // the Gunners' set at Hyde Park killed two of its raiders). Strays only.
        if (owner && !MadeInPlay(a)) {
            if (const auto* here = a->GetCurrentLocation()) {
                bool placed = false;
                for (const auto& k : KnownPlaceLocs()) placed = placed || Within(here, k.loc);
                if (placed) {
                    ++kept;
                    return;
                }
            }
        }
        out.push_back(a);
    });
    if (!out.empty() || kept > 0)
        Log("Post ground at " + std::to_string(static_cast<int>(a_x)) + ", " + std::to_string(static_cast<int>(a_y)) +
            " (" + std::string(owner ? a_owner.c_str() : "ours") + "): " + std::to_string(out.size()) + " others found dead" +
            (kept > 0 ? ", " + std::to_string(kept) + " of a place there left alone" : ""));
    return IdsOf(out);
}

// Runs on the main thread (bound false).
std::int32_t AlliesNear(std::monostate, RE::TESFaction* a_faction, RE::TESObjectREFR* a_center, float a_radius) {
    auto* lists = RE::ProcessLists::GetSingleton();
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!a_faction || !a_center || !lists || !player) return 0;
    const RE::NiPoint3 center = a_center->data.location;
    std::int32_t n = 0;
    for (const auto& handle : lists->highActorHandles) {
        const auto ptr = handle.get();
        RE::Actor* a = ptr.get();
        if (!a || a == player || a->IsDead(false)) continue;
        auto* npc = a->GetNPC();
        if (!npc || !npc->IsInFaction(a_faction) || a->GetHostileToActor(player)) continue;
        if (a->data.location.GetDistance(center) <= a_radius) ++n;
    }
    static std::int32_t last = -1;
    if (n != last) {
        Log("Allies near (" + std::string(RE::TESFullName::GetFullName(*a_faction)) + "): " + std::to_string(n));
        last = n;
    }
    return n;
}

void SetRecruitment(std::monostate, std::int32_t a_settlements, float a_bonus) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    static std::int32_t lastSettlements = -1;
    static float lastBonus = -1.0f;
    if (a_settlements != lastSettlements || a_bonus != lastBonus) {
        Log("Recruitment: " + std::to_string(a_settlements) + " settlements, bonus " + std::to_string(a_bonus) +
            ", manpower " + std::to_string(rt.Sim().manpower()));
        lastSettlements = a_settlements;
        lastBonus = a_bonus;
    }
    rt.Sim().setRecruitment(a_settlements, a_bonus);
}

// Runs on the main thread (bound false).
std::int32_t GroupDead(std::monostate, std::vector<RE::Actor*> a_group) {
    std::int32_t n = 0;
    for (auto* a : a_group)
        if (a && a->IsDead(false)) ++n;
    return n;
}

// Runs on the main thread (bound false).
std::int32_t GroupAlive(std::monostate, std::vector<RE::Actor*> a_group) {
    std::int32_t n = 0;
    for (auto* a : a_group)
        if (a && !a->IsDead(false) && !a->IsDisabled()) ++n;
    return n;
}

// A 3D group at a glance, in one call (seen 2026-11-21: the battle tick took 0.4-0.55 s,
// as Papyrus asked each fighter IsDead / IsDisabled / GetDistance in turn, each call
// waiting for a frame): [dead, alive (not taken off), alive within a_near of the centre,
// the first one (the leader) dead 0/1]. Runs on the main thread (bound false).
std::vector<float> GroupStatus(std::monostate, std::vector<RE::Actor*> a_group, RE::TESObjectREFR* a_center, float a_near) {
    float dead = 0.0f, alive = 0.0f, near = 0.0f;
    const bool hasCenter = a_center != nullptr;
    const RE::NiPoint3 c = hasCenter ? a_center->data.location : RE::NiPoint3{};
    for (auto* a : a_group) {
        if (!a) continue;
        if (a->IsDead(false)) {
            dead += 1.0f;
            continue;
        }
        if (a->IsDisabled()) continue;
        alive += 1.0f;
        if (!hasCenter || a->data.location.GetDistance(c) < a_near) near += 1.0f;
    }
    const bool leaderDead = !a_group.empty() && a_group[0] && a_group[0]->IsDead(false);
    return {dead, alive, near, leaderDead ? 1.0f : 0.0f};
}

// Read only the actors and marker requested for this phase of the SOS.
std::vector<float> SOSGroupStatus(std::monostate, std::vector<RE::Actor*> a_convoy,
                                    std::vector<RE::Actor*> a_attackers, bool a_march, RE::TESObjectREFR* a_marker) {
    std::int32_t convoyAlive = 0, guards = 0, guardsAlive = 0, guardsDead = 0;
    for (std::size_t i = 0; i < a_convoy.size(); ++i) {
        auto* actor = a_convoy[i];
        if (!actor) continue;
        const bool isGuard = a_march || i > 0;
        if (isGuard) ++guards;
        // A deleted guard still counts in the original group's size.
        if (actor->IsDeleted()) continue;
        if (actor->IsDead(false)) {
            if (isGuard) ++guardsDead;
            continue;
        }
        if (isGuard) ++guardsAlive;
        if (a_march || i == 0) convoyAlive = 1;
    }

    const auto attackers = GroupStatus({}, std::move(a_attackers), nullptr, 0.0f);
    const auto mark = a_marker ? a_marker->data.location : RE::NiPoint3{};
    bool sameWorld = false;
    if (a_marker) {
        const auto* player = RE::PlayerCharacter::GetSingleton();
        const auto* playerCell = player ? player->GetParentCell() : nullptr;
        const auto* markerCell = a_marker->GetParentCell();
        const auto* playerWorld = playerCell && playerCell->IsExterior() ? playerCell->worldSpace : nullptr;
        const auto* markerWorld = markerCell && markerCell->IsExterior() ? markerCell->worldSpace : nullptr;
        sameWorld = player && playerWorld == markerWorld;
    }
    return {static_cast<float>(convoyAlive), static_cast<float>(guards), static_cast<float>(guardsAlive),
            static_cast<float>(guardsDead), attackers[0], attackers[1], attackers[3],
            mark.x, mark.y, mark.z, sameWorld ? 1.0f : 0.0f};
}

// One snapshot for the four groups that decide a 3D battle tick.
std::vector<float> BattleGroupStatus(std::monostate, std::vector<RE::Actor*> a_enemy, std::vector<RE::Actor*> a_ours,
                                     std::vector<RE::Actor*> a_yard, std::vector<RE::Actor*> a_reserve,
                                     RE::TESObjectREFR* a_marker, float a_near) {
    auto out = GroupStatus({}, std::move(a_enemy), a_marker, a_near);
    const auto ours = GroupStatus({}, std::move(a_ours), a_marker, a_near);
    const auto yard = GroupStatus({}, std::move(a_yard), a_marker, a_near);
    out.insert(out.end(), ours.begin(), ours.end());
    out.insert(out.end(), yard.begin(), yard.end());
    out.push_back(static_cast<float>(GroupDead({}, std::move(a_reserve))));
    return out;
}

// Each one's distance from a_from, -1 if gone (None) and -2 if dead, in one call. Runs on
// the main thread (bound false).
std::vector<float> GroupDistances(std::monostate, std::vector<RE::Actor*> a_group, RE::TESObjectREFR* a_from) {
    std::vector<float> out;
    out.reserve(a_group.size());
    for (auto* a : a_group) {
        if (!a) out.push_back(-1.0f);
        else if (a->IsDead(false)) out.push_back(-2.0f);
        else out.push_back(a_from ? a->data.location.GetDistance(a_from->data.location) : 0.0f);
    }
    return out;
}

// Each one's state in one call, two numbers a man: [flags, distance from a_ref]. Flags: 1
// dead, 2 gone (None or deleted), 4 disabled (taken off, or lying in wait), 8 in the same
// cell as a_ref (indoors: the same room), 16 fighting. Runs on the main thread (bound false).
std::vector<float> GroupFlags(std::monostate, std::vector<RE::Actor*> a_group, RE::TESObjectREFR* a_ref) {
    std::vector<float> out;
    out.reserve(a_group.size() * 2);
    const auto* cell = a_ref ? a_ref->GetParentCell() : nullptr;
    for (auto* a : a_group) {
        if (!a || a->IsDeleted()) {
            out.insert(out.end(), {2.0f, 0.0f});
            continue;
        }
        int flags = 0;
        if (a->IsDead(false)) flags |= 1;
        if (a->IsDisabled()) flags |= 4;
        if (cell && a->GetParentCell() == cell) flags |= 8;
        if (a->IsInCombat()) flags |= 16;
        out.insert(out.end(), {static_cast<float>(flags), a_ref ? a->data.location.GetDistance(a_ref->data.location) : 0.0f});
    }
    return out;
}

// Of a group, those alive, not taken off, not fighting and farther than a_far from the
// centre (indices): the ones to walk in. Runs on the main thread (bound false).
std::vector<std::int32_t> GroupIdleFar(std::monostate, std::vector<RE::Actor*> a_group, RE::TESObjectREFR* a_center, float a_far) {
    std::vector<std::int32_t> out;
    if (!a_center) return out;
    const RE::NiPoint3 c = a_center->data.location;
    for (std::size_t i = 0; i < a_group.size(); ++i) {
        auto* a = a_group[i];
        if (!a || a->IsDead(false) || a->IsDisabled() || a->IsInCombat()) continue;
        if (a->data.location.GetDistance(c) > a_far) out.push_back(static_cast<std::int32_t>(i));
    }
    return out;
}

// The game's faction of a place's people (as SettlementWar.FactionFormOf).
RE::TESFaction* NativeFaction(const std::string& a_native) {
    static const std::pair<const char*, RE::TESFormID> kForms[] = {
        {"gunners", 0x00058303},    {"supermutants", 0x00058305}, {"ghouls", 0x00077C6C},
        {"mirelurks", 0x0002689D},  {"deathclaws", 0x0001E722},   {"forged", 0x0013101D},
        {"cultists", 0x0002FB84},   {"synths", 0x00083B31},       {"machines", 0x00058304},
        {"triggermen", 0x00083AD0}, {"brotherhood", 0x0005DE41},  {"railroad", 0x000994F6},
        {"institute", 0x00083B31},  {"critters", 0x00022B31},     {"raiders", 0x0001CBED}};  // the Institute out here: its synths
    for (const auto& [name, id] : kForms)
        if (_stricmp(name, a_native.c_str()) == 0) return RE::TESForm::GetFormByID<RE::TESFaction>(id);
    return nullptr;
}

constexpr float kClearedLookRange = 3000.0f;  // LookAtClearedSites / AnyClearedSiteNear
constexpr float kAllPeopleRange = 6000.0f;    // every spot this near: all their cells loaded

// A place worth a look from (a_x, a_y): a hostile place whose people stood outdoors. One the
// game calls cleared, or whose people were found gone (are they back?), with a spot within
// look range; one the game does not call cleared (are they all gone? seen 2026-11-27: Gunners
// Plaza fallen in a quest kept its sector), only with every spot near, so none is counted
// gone because its cell was not loaded.
bool SiteToLook(const dplc::LogisticsSim& a_sim, const dplc::Site& a_site, double a_x, double a_y) {
    if (a_site.skipped || a_site.off() || a_site.people.empty() || a_site.native.empty() ||
        a_sim.isFriendlyNative(a_site.native))
        return false;
    const double look2 = static_cast<double>(kClearedLookRange) * kClearedLookRange;
    const double all2 = static_cast<double>(kAllPeopleRange) * kAllPeopleRange;
    bool any = false, all = true;
    for (const auto& q : a_site.people) {
        const double dx = q.x - a_x, dy = q.y - a_y, d2 = dx * dx + dy * dy;
        any |= d2 <= look2;
        all &= d2 <= all2;
    }
    if (a_site.clearedInGame || a_site.peopleGone) return any;
    return any && all;
}

// Places the game calls cleared whose people stood outdoors near the player: are they
// back? (Seen 2026-11-21: the game kept the Gwinnett Restaurant's Location cleared while
// super mutants stood in front of it again.) Some of theirs alive where they stand: back;
// none: cleared again. Only within lookRange of the player outdoors, so their cells are
// loaded. Returns how many places changed. Runs on the main thread (bound false).
std::int32_t LookAtClearedSites(std::monostate) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return 0;
    const auto* cell = player->GetParentCell();
    if (!cell || !cell->IsExterior() || !cell->worldSpace || cell->worldSpace->GetFormID() != 0x3C) return 0;
    const auto& me = player->data.location;
    struct Look {
        std::size_t site;
        std::string name, native;
        std::vector<dplc::Vec2> people;
    };
    std::vector<Look> looks;
    float reach = 1800.0f;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return 0;
        const auto& sim = rt.Sim();
        reach = static_cast<float>(sim.balance().peopleReach);
        const auto& sites = sim.sites();
        for (std::size_t s = 0; s < sites.size(); ++s) {
            const auto& site = sites[s];
            if (SiteToLook(sim, site, me.x, me.y)) looks.push_back({s, site.name, site.native, site.people});
        }
    }
    if (looks.empty()) return 0;
    std::vector<int> alive(looks.size(), 0);
    std::vector<RE::TESFaction*> factions(looks.size(), nullptr);
    bool anyFaction = false;
    for (std::size_t i = 0; i < looks.size(); ++i) {
        factions[i] = NativeFaction(looks[i].native);
        if (!factions[i]) {
            alive[i] = -1;  // a side the game has no faction for: leave it as it is
            continue;
        }
        anyFaction = true;
    }
    // One pass over the loaded actors for all the places (was one pass a place).
    if (anyFaction) {
        const float reach2 = reach * reach;
        ForLoadedActors([&](RE::Actor* a) {
            if (Gone(a) || Calmed(a) || IsOurAlly(a)) return;
            for (std::size_t i = 0; i < looks.size(); ++i) {
                if (!factions[i] || !OfFaction(a, factions[i])) continue;
                for (const auto& q : looks[i].people) {
                    const float dx = a->data.location.x - static_cast<float>(q.x), dy = a->data.location.y - static_cast<float>(q.y);
                    if (dx * dx + dy * dy <= reach2) {
                        ++alive[i];
                        break;
                    }
                }
            }
        });
    }
    std::int32_t changed = 0;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    for (std::size_t i = 0; i < looks.size(); ++i) {
        if (alive[i] < 0) continue;
        if (!rt.Sim().notePeopleSeen(looks[i].site, alive[i])) {
            // nothing changed: say why a place the game does not call cleared stays theirs
            // (2026-11-28: Gunners Plaza "cleared" by the player, still theirs, no line at all)
            const auto& site = rt.Sim().sites()[looks[i].site];
            if (!site.cleared()) {
                static std::unordered_map<std::string, int> s_lastAlive;
                const int key = alive[i] > 0 ? alive[i] : -site.goneLooks;
                auto [it, fresh] = s_lastAlive.try_emplace(site.id, key);
                if (fresh || it->second != key) {
                    it->second = key;
                    Log(alive[i] > 0 ? looks[i].name + ": " + std::to_string(alive[i]) + " of its " + looks[i].native +
                                           " still stand outdoors (not cleared)"
                                     : looks[i].name + ": none of its " + looks[i].native + " outdoors, look " +
                                           std::to_string(site.goneLooks) + " of 2");
                }
            }
            continue;
        }
        ++changed;
        Log(alive[i] > 0 ? looks[i].name + ": " + std::to_string(alive[i]) + " of its " + looks[i].native +
                               " stand outdoors again (theirs again, or our men there deal with them)"
                         : looks[i].name + ": none of its " + looks[i].native + " left outdoors: cleared");
    }
    if (changed > 0) {
        for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
        InvalidateMapCaches();
    }
    return changed;
}

// What the war thinks of one place, and why (cgf "DPLC:Debug.Place" "<site id>"): who holds
// it, what the game says (Location cleared), the outdoor look (peopleGone, how near the player
// is to its people), its sector, and its leaders (the game clears a Location when they die;
// a leader is known alive or dead only while loaded).
RE::BSFixedString PlaceReport(std::monostate, RE::BSFixedString a_site) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "DPLC not loaded";
    const auto& sim = rt.Sim();
    const Site* s = sim.site(a_site.c_str());
    if (!s) return "No such place";
    std::string out = s->name + " (" + s->id + ")\nowner '" + s->owner + "', native '" + s->native + "'";
    out += "\ngame: cleared " + std::string(s->clearedInGame ? "yes" : "no") + ", people back " +
           (s->peopleBack ? "yes" : "no");
    out += "\nlook: people gone " + std::string(s->peopleGone ? "yes" : "no") + " (looks " +
           std::to_string(s->goneLooks) + "/2), cleared() " + (s->cleared() ? "yes" : "no") +
           (s->off() ? ", marker off / leader away" : "");
    if (auto* player = RE::PlayerCharacter::GetSingleton(); player && !s->people.empty()) {
        double nearest = 1e30, farthest = 0.0;
        for (const auto& q : s->people) {
            const double d = std::hypot(q.x - player->data.location.x, q.y - player->data.location.y);
            nearest = std::min(nearest, d);
            farthest = std::max(farthest, d);
        }
        out += "\noutdoor spots " + std::to_string(s->people.size()) + ": nearest " +
               std::to_string(static_cast<int>(nearest)) + ", farthest " + std::to_string(static_cast<int>(farthest)) +
               " (a look needs one within " + std::to_string(static_cast<int>(kClearedLookRange)) + " and all within " +
               std::to_string(static_cast<int>(kAllPeopleRange)) + ")";
    } else if (s->people.empty()) {
        out += "\nnobody stands outdoors: only the game's cleared flag counts";
    }
    out += "\nfolk outdoors " + std::to_string(s->folkOut) + ", inside " + std::to_string(s->folkIn);
    for (const auto& z : sim.threat().zones()) {
        if (z.location.empty() || s->location.empty() || !sameId(z.location, s->location)) {
            if (z.id != s->id) continue;
        }
        out += "\nsector " + z.id + ": " + z.faction + (z.playerHeld ? ", ours" : "") + (z.vacant ? ", no man's land" : "");
    }
    int alive = 0, dead = 0, unknown = 0;
    for (const auto id : s->boss) {
        auto* a = RE::TESForm::GetFormByID<RE::Actor>(id);
        if (!a || !a->Get3D())
            ++unknown;
        else if (a->IsDead(false))
            ++dead;
        else
            ++alive;
    }
    if (!s->boss.empty())
        out += "\nleaders " + std::to_string(s->boss.size()) + ": " + std::to_string(alive) + " alive, " +
               std::to_string(dead) + " dead, " + std::to_string(unknown) + " not loaded";
    Log("Place report:\n" + out);
    return out.c_str();
}

// ---- tick cost cuts

// Whether LookAtClearedSites has anything to look at from (a_x, a_y): a cleared place of a
// hostile side whose people stood outdoors within its look range (the same filter). Reads
// only the simulation: bound true, no wait for a frame, so the main-thread look (one frame
// wait each minute) runs only when there is something to look at.
bool AnyClearedSiteNear(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const auto& sim = rt.Sim();
    for (const auto& site : sim.sites())
        if (SiteToLook(sim, site, a_x, a_y)) return true;
    return false;
}

// A small memory for scripts, by key: a number, or the real time a check last ran. Cleared
// on every load and new game (ClearWarTransientCaches), so the first call after a load does
// the full work again. Bound true: no wait for a frame.
std::mutex g_memoMutex;
std::unordered_map<std::string, std::int32_t> g_memoInts;
std::unordered_map<std::string, std::chrono::steady_clock::time_point> g_memoStamps;

// True when a_seconds of real time have passed since it last said true for a_key (or it
// never did), and then stamps the key with now.
bool MemoDue(std::monostate, RE::BSFixedString a_key, float a_seconds) {
    const auto now = std::chrono::steady_clock::now();
    const std::string key = a_key.c_str();
    std::scoped_lock lock(g_memoMutex);
    const auto it = g_memoStamps.find(key);
    if (it != g_memoStamps.end() && a_seconds > 0.0f &&
        std::chrono::duration<float>(now - it->second).count() < a_seconds)
        return false;
    g_memoStamps[key] = now;
    return true;
}

std::int32_t MemoInt(std::monostate, RE::BSFixedString a_key, std::int32_t a_default) {
    const std::string key = a_key.c_str();
    std::scoped_lock lock(g_memoMutex);
    const auto it = g_memoInts.find(key);
    return it != g_memoInts.end() ? it->second : a_default;
}

void SetMemoInt(std::monostate, RE::BSFixedString a_key, std::int32_t a_value) {
    const std::string key = a_key.c_str();
    std::scoped_lock lock(g_memoMutex);
    g_memoInts[key] = a_value;
}

void ClearMemo() {
    std::scoped_lock lock(g_memoMutex);
    g_memoInts.clear();
    g_memoStamps.clear();
}

// A HUD notification, as Debug.Notification shows it, queued for the main thread's next
// frame through F4SE's task interface: the script does not wait for a frame (each
// Debug.Notification does; seen 2026-11-27: five raids and an occupation in one tick took
// a second). Bound true. False when the task interface is missing: the caller falls back
// to Debug.Notification.
bool NotifyQueued(std::monostate, RE::BSFixedString a_text) {
    const auto* tasks = F4SE::GetTaskInterface();
    if (!tasks) return false;
    std::string text = a_text.c_str();
    if (text.empty()) return true;
    tasks->AddTask([text = std::move(text)]() { RE::SendHUDMessage::ShowHUDMessage(text.c_str(), nullptr, true, false); });
    return true;
}

RE::TESFormID g_lastPlayerLocId = 0;
std::uint32_t g_playerLocSeq = 0;

// [x, y, z, outdoors (1: in the Commonwealth worldspace), locSeq (0..65535)] of the player;
// runs on the main thread (bound false).
// Where the player is on the Commonwealth map. Outdoors: where he stands. Inside: the place he
// is in (its Location, or the nearest parent Location a known place has), else the sector whose
// place it is, else where he last stood outdoors. (2026-12-04: inside East Boston Prep the War
// Map put him near Greenetech: an interior cell's own coordinates were drawn as the map's.)
namespace {
Vec2 g_lastOutdoorSpot{};
bool g_haveOutdoorSpot = false;

std::optional<Vec2> PlaceOfLocation(Runtime& a_rt, const RE::BGSLocation* a_loc) {
    static std::unordered_map<RE::TESFormID, Vec2> s_byLocation;
    static bool s_built = false;
    if (!s_built) {
        for (const auto& s : a_rt.Sim().sites()) {
            if (s.location.empty()) continue;
            if (const auto* f = ResolveFormString(s.location)) s_byLocation.try_emplace(f->GetFormID(), s.pos);
        }
        s_built = true;
    }
    for (int depth = 0; a_loc && depth < 8; ++depth, a_loc = a_loc->parentLoc) {
        if (auto it = s_byLocation.find(a_loc->GetFormID()); it != s_byLocation.end()) return it->second;
    }
    return std::nullopt;
}
}  // namespace

std::vector<float> PlayerSpot(std::monostate) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    const auto* cell = player->GetParentCell();
    const bool outdoors = cell && cell->IsExterior() && cell->worldSpace && cell->worldSpace->GetFormID() == 0x3C;
    const auto& p = player->data.location;
    const RE::BGSLocation* loc = player->GetCurrentLocation();
    const RE::TESFormID locId = loc ? loc->GetFormID() : 0;
    const bool changedLocation = locId != g_lastPlayerLocId;
    if (changedLocation) {
        g_lastPlayerLocId = locId;
        ++g_playerLocSeq;
    }
    Vec2 map{p.x, p.y};
    if (outdoors) {
        g_lastOutdoorSpot = map;
        g_haveOutdoorSpot = true;
    }
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (rt.Loaded()) {
            rt.Sim().setPlayerSpot({p.x, p.y}, outdoors);
            if (changedLocation) {
                auto* visited = loc;
                for (int depth = 0; visited && depth < 8; ++depth, visited = visited->parentLoc)
                    if (visited->GetFormID() < 0x01000000)
                        rt.Sim().discoverLocation(std::format("Fallout4.esm|0x{:08X}", visited->GetFormID()));
            }
            // inside a sector's own place (its interior): he is there for an attack on it
            const bool interior = cell && !cell->IsExterior();
            const int insideZone = interior ? ZoneOfLocation(rt.Sim(), rt.Graph(), loc) : -1;
            rt.Sim().setPlayerInsideZone(insideZone);
            if (!outdoors) {
                if (const auto at = PlaceOfLocation(rt, loc))
                    map = *at;
                else if (insideZone >= 0)
                    map = rt.Sim().threat().zones()[static_cast<std::size_t>(insideZone)].center;
                else if (g_haveOutdoorSpot)
                    map = g_lastOutdoorSpot;
            }
        } else if (!outdoors && g_haveOutdoorSpot) {
            map = g_lastOutdoorSpot;
        }
    }
    // [0..2] where he stands (in his own cell), [3] outdoors, [4] location changes, [5..6] on the map
    return {p.x, p.y, p.z, outdoors ? 1.0f : 0.0f, static_cast<float>(g_playerLocSeq & 0xFFFFu),
            static_cast<float>(map.x), static_cast<float>(map.y)};
}

std::mutex g_namedSoldiersMutex;
std::unordered_map<std::uint32_t, std::uint32_t> g_namedSoldiers3D;
// the name last put over each named soldier's head (actor form id -> "Cpl. Mei Novak"), so a
// promotion shows at once (2026-12-06: "Pvt." over her head while the page said "Cpl.")
std::unordered_map<std::uint32_t, std::string> g_soldierLabels3D;
// The body each entry above was given to (the reference and its base). The game hands a deleted
// actor's form id to the next one it places (2026-12-11: FF017D18 was Myrtle Patel, then Florence
// Duarte), so an entry counts only while the same body still holds the id; otherwise a stranger
// would wear the old name, and his death would kill the soldier on the roster.
std::unordered_map<std::uint32_t, std::pair<const void*, std::uint32_t>> g_namedBodies3D;
// Named bodies that wear their soldier's own WATM clothes (those clothes' form ids), and how many
// times each was put right after he was placed (DressDueBodies).
std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> g_ownClothes3D;
std::unordered_map<std::uint32_t, int> g_dressTries3D;

std::uint32_t BaseIdOf(const RE::TESObjectREFR* a_ref) {
    const auto* base = a_ref ? a_ref->GetObjectReference() : nullptr;
    return base ? base->GetFormID() : 0u;
}

// Under g_namedSoldiersMutex: the entry for this id belongs to a_ref; a stale one is dropped.
bool SameNamedBody(std::uint32_t a_id, const RE::TESObjectREFR* a_ref) {
    const auto it = g_namedBodies3D.find(a_id);
    if (a_ref && it != g_namedBodies3D.end() && it->second.first == a_ref && it->second.second == BaseIdOf(a_ref))
        return true;
    g_namedSoldiers3D.erase(a_id);
    g_soldierLabels3D.erase(a_id);
    g_namedBodies3D.erase(a_id);
    g_ownClothes3D.erase(a_id);
    g_dressTries3D.erase(a_id);
    return false;
}

std::uint32_t g_agent3DFormId = 0u;
std::string g_agent3DName;
std::string g_agent3DZone;
std::chrono::steady_clock::time_point g_lastAgentWarn{};

bool IsFriendlyFireSource(RE::TESObjectREFR* a_ref) {
    if (!a_ref) return false;
    if (a_ref->GetFormID() == 0x00000014u) return true;
    auto* actor = a_ref->As<RE::Actor>();
    if (!actor) return false;
    if (actor == RE::PlayerCharacter::GetSingleton()) return true;
    return IsOurAlly(actor);
}

std::string SafeRefDisplayName(RE::TESObjectREFR* a_ref, const char* a_fallback) {
    if (a_ref) {
        if (const char* name = a_ref->GetDisplayFullName(); name && *name) {
            return std::string(name);
        }
        if (const auto* base = a_ref->GetObjectReference()) {
            const auto full = RE::TESFullName::GetFullName(*base);
            if (!full.empty()) return std::string(full);
        }
    }
    return std::string(a_fallback);
}

std::string SafeRefLocationName(RE::TESObjectREFR* a_ref) {
    if (a_ref) {
        if (const auto* loc = a_ref->GetCurrentLocation()) {
            if (const char* name = loc->GetFullName(); name && *name) {
                return std::string(name);
            }
        }
    }
    return {};
}

// A place in disguise (Thicket, East Boston Prep) is found out once the player kills one of its
// people there: one rule for every disguised place (2026-12-04: he shot his way through East
// Boston Prep and the window still called it settlers'; only a quest stage revealed it).
void RevealDisguisedOnKill(RE::TESObjectREFR* a_dying) {
    auto* actor = a_dying ? a_dying->As<RE::Actor>() : nullptr;
    if (!actor) return;
    const RE::BGSLocation* loc = actor->GetCurrentLocation();
    if (!loc) return;
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    auto& sim = rt.Sim();
    const auto& sites = sim.sites();
    for (std::size_t i = 0; i < sites.size(); ++i) {
        if (!sites[i].disguised || !sim.isSiteDisguised(i) || sites[i].location.empty()) continue;
        const auto* form = ResolveFormString(sites[i].location);
        const auto* target = form ? form->As<RE::BGSLocation>() : nullptr;
        if (!target || !Within(loc, target)) continue;
        sim.revealDisguisedSite(sites[i].id);
        Log("Disguise found out: " + sites[i].name + " (the player killed one of its people there)");
        InvalidateMapCaches();
    }
}

class NamedSoldierDeathSink final : public RE::BSTEventSink<RE::TESDeathEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent& a_event,
                                          RE::BSTEventSource<RE::TESDeathEvent>*) override {
        if (!a_event.dead) return RE::BSEventNotifyControl::kContinue;

        RE::TESObjectREFR* dyingRef = a_event.actorDying.get();
        RE::TESObjectREFR* killerRef = a_event.actorKiller.get();
        const std::uint32_t dyingId = dyingRef ? dyingRef->GetFormID() : 0u;
        const std::uint32_t killerId = killerRef ? killerRef->GetFormID() : 0u;
        if (killerId == 0x00000014u) RevealDisguisedOnKill(dyingRef);

        std::uint32_t dyingSoldierId = 0u;
        std::uint32_t killerSoldierId = 0u;
        bool agentDied = false;
        std::string agentName;
        std::string agentZone;
        {
            std::scoped_lock slock(g_namedSoldiersMutex);
            if (dyingId != 0u) {
                if (const auto it = g_namedSoldiers3D.find(dyingId); it != g_namedSoldiers3D.end()) {
                    const std::uint32_t soldier = it->second;
                    if (SameNamedBody(dyingId, dyingRef)) dyingSoldierId = soldier;
                    g_namedSoldiers3D.erase(dyingId);
                    g_namedBodies3D.erase(dyingId);
                    g_ownClothes3D.erase(dyingId);
                    g_dressTries3D.erase(dyingId);
                }
                if (dyingId == g_agent3DFormId) {
                    agentDied = true;
                    agentName = g_agent3DName;
                    agentZone = g_agent3DZone;
                    g_agent3DFormId = 0u;
                    g_agent3DName.clear();
                    g_agent3DZone.clear();
                    g_agent3DFormIdAtomic.store(0u, std::memory_order_relaxed);
                }
            }
            if (killerId != 0u) {
                if (const auto it = g_namedSoldiers3D.find(killerId); it != g_namedSoldiers3D.end()) {
                    const std::uint32_t soldier = it->second;
                    if (SameNamedBody(killerId, killerRef)) killerSoldierId = soldier;
                }
            }
        }
        if (dyingSoldierId == 0u && killerSoldierId == 0u && !agentDied) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const bool friendlyKill = agentDied && killerId != dyingId && IsFriendlyFireSource(killerRef);
        const std::string victimName = SafeRefDisplayName(dyingRef, "enemy");
        const std::string killerName = SafeRefDisplayName(killerRef, "hostile");
        std::string locName = SafeRefLocationName(dyingRef);
        if (locName.empty()) locName = SafeRefLocationName(killerRef);

        bool hasExtPos = false;
        Vec2 refPos{};
        if (dyingRef) {
            if (const auto* cell = dyingRef->GetParentCell(); cell && cell->IsExterior()) {
                refPos = {static_cast<double>(dyingRef->data.location.x),
                          static_cast<double>(dyingRef->data.location.y)};
                hasExtPos = true;
            }
        }

        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return RE::BSEventNotifyControl::kContinue;

        if (locName.empty() && hasExtPos) {
            const auto& zones = rt.Sim().threat().zones();
            double bestDist = 4000.0;
            for (std::size_t i = 0; i < zones.size(); ++i) {
                const double d = distance(zones[i].center, refPos);
                if (d <= zones[i].radius && d < bestDist) {
                    bestDist = d;
                    locName = rt.Sim().zoneName(static_cast<int>(i));
                }
            }
            if (locName.empty()) {
                const NodeIndex n = rt.Graph().nearestNode(refPos);
                if (n != kInvalidNode && distance(rt.Graph().node(n).pos, refPos) <= 4000.0) {
                    locName = rt.Sim().nodeDisplayName(n);
                }
            }
        }

        bool changed = false;
        if (killerSoldierId != 0u && dyingRef && dyingId != killerId) {
            changed |= rt.Sim().recordSoldierKill3D(killerSoldierId, victimName, locName);
        }
        if (dyingSoldierId != 0u) {
            changed |= rt.Sim().recordSoldierDeath3D(dyingSoldierId, killerName, locName);
        }
        if (agentDied && !agentName.empty()) {
            if (friendlyKill) {
                std::uint32_t battleId = 0u;
                const int zoneIdx = agentZone.empty() ? -1 : rt.Sim().findZone(agentZone);
                for (const auto& b : rt.Sim().battles()) {
                    if (b.outcome != BattleOutcome::Ongoing) continue;
                    if (b.in3D) {
                        battleId = b.id;
                        if (zoneIdx >= 0 && b.zone == zoneIdx) break;
                    } else if (battleId == 0u && zoneIdx >= 0 && b.zone == zoneIdx) {
                        battleId = b.id;
                    }
                }
                if (rt.Sim().agentFellByFriendlyFire(agentName, battleId)) {
                    Log("Agent fell by friendly fire: " + agentName +
                        (battleId != 0u ? " (battle #" + std::to_string(battleId) + ")" : ""));
                    changed = true;
                }
            } else if (rt.Sim().agentFell(agentName)) {
                Log("Agent fell in 3D: " + agentName);
                changed = true;
            }
        }
        if (changed) {
            FlushEvents(rt);
            InvalidateMapCaches();
        }
        return RE::BSEventNotifyControl::kContinue;
    }
};

class LocationClearedSink final : public RE::BSTEventSink<RE::TESLocationClearedEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(
        const RE::TESLocationClearedEvent& a_event,
        RE::BSTEventSource<RE::TESLocationClearedEvent>*) override {
        const RE::BGSLocation* clearedLoc = a_event.location;
        if (!clearedLoc) return RE::BSEventNotifyControl::kContinue;
        // The game sends this event in bursts while cells load (fast travel, doors), for
        // well over a hundred locations at once, most of them not cleared at all. Only a
        // location the game itself holds cleared right now counts, and a burst is ignored
        // as a whole: a real clear comes one place at a time. The periodic cleared scan
        // (LocationCleared) still picks up anything this skips.
        if (!clearedLoc->cleared) return RE::BSEventNotifyControl::kContinue;
        {
            using clock = std::chrono::steady_clock;
            static clock::time_point windowStart{};
            static int inWindow = 0;
            static bool burstLogged = false;
            const auto now = clock::now();
            if (now - windowStart > std::chrono::seconds(3)) {
                windowStart = now;
                inWindow = 0;
                burstLogged = false;
            }
            if (++inWindow > 3) {
                if (!burstLogged) {
                    Log("LocationClearedSink: a burst of cleared events while cells load, ignored");
                    burstLogged = true;
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        }
        const std::uint32_t clearedId = clearedLoc->GetFormID();

        auto matchesCleared = [&](const std::string& a_locStr) -> bool {
            if (a_locStr.empty()) return false;
            std::string file;
            std::uint32_t id = 0u;
            if (!ParseFormString(a_locStr, file, id)) return false;
            if (_stricmp(file.c_str(), "Fallout4.esm") == 0) {
                return clearedId == id;
            }
            auto* dh = RE::TESDataHandler::GetSingleton();
            return dh && dh->LookupForm<RE::BGSLocation>(id, file) == clearedLoc;
        };

        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return RE::BSEventNotifyControl::kContinue;
        auto& sim = rt.Sim();
        const auto& g = rt.Graph();
        bool changed = false;

        for (NodeIndex i = 0; i < g.nodeCount(); ++i) {
            const auto& n = g.node(i);
            if (n.kind != NodeKind::Lair) continue;
            const int z = sim.zoneOfLair(i);
            if (z >= 0 && sim.threat().zones()[static_cast<std::size_t>(z)].playerHeld) continue;
            if (matchesCleared(n.location) && sim.lairEmptied(n.id)) {
                Log("LocationClearedSink: lair cleared, no man's land: " + n.id);
                g_instantClearNotes.push_back(n.name + " was cleared: no man's land. Send men to hold it.");
                changed = true;
            }
        }

        const auto zoneCount = static_cast<int>(sim.threat().zones().size());
        for (int z = 0; z < zoneCount; ++z) {
            const auto& zone = sim.threat().zones()[static_cast<std::size_t>(z)];
            if (sim.zoneClearMethod(z) != 1 || zone.vacant) continue;
            if (matchesCleared(zone.location) && sim.zoneEmptied(z)) {
                Log("LocationClearedSink: sector cleared, no man's land: " + sim.zoneName(z));
                g_instantClearNotes.push_back(sim.zoneName(z) + " was cleared: no man's land. Send men to hold it.");
                changed = true;
            }
        }

        bool siteChanged = false;
        for (auto& s : sim.sites()) {
            if (s.clearedInGame || !matchesCleared(s.location)) continue;
            s.clearedInGame = true;
            siteChanged = true;
            changed = true;
            if (!s.skipped && !s.native.empty()) {
                Log("LocationClearedSink: site cleared: " + s.name);
            }
        }
        if (siteChanged) {
            sim.markProvincesStale();
            sim.syncClearedSectors();
        }
        if (changed) {
            FlushEvents(rt);
            InvalidateMapCaches();
        }
        return RE::BSEventNotifyControl::kContinue;
    }
};

class CombatHitSink final : public RE::BSTEventSink<RE::TESHitEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(
        const RE::TESHitEvent& a_event,
        RE::BSTEventSource<RE::TESHitEvent>*) override {
        RE::TESObjectREFR* targetRef = a_event.target.get();
        RE::TESObjectREFR* causeRef = a_event.cause.get();
        const std::uint32_t targetId = targetRef ? targetRef->GetFormID() : 0u;
        const std::uint32_t causeId = causeRef ? causeRef->GetFormID() : 0u;

        const std::uint32_t agentId = g_agent3DFormIdAtomic.load(std::memory_order_relaxed);
        const bool hitAgent = targetId != 0u && targetId == agentId;
        const bool playerShotLyingLow =
            causeId == 0x00000014u && g_hasLyingLow.load(std::memory_order_relaxed);
        if (!hitAgent && !playerShotLyingLow) {
            return RE::BSEventNotifyControl::kContinue;
        }

        if (hitAgent && causeId != targetId && IsFriendlyFireSource(causeRef)) {
            if (auto* agentActor = targetRef->As<RE::Actor>();
                agentActor && !agentActor->IsDead(false)) {
                agentActor->boolFlags.reset(RE::Actor::BOOL_FLAGS::kAngryWithPlayer);
                if (agentActor->IsInCombat()) {
                    bool targetingAlly = false;
                    if (auto ct = agentActor->currentCombatTarget.get()) {
                        targetingAlly = IsFriendlyFireSource(ct.get());
                    }
                    if (targetingAlly || !agentActor->currentCombatTarget) {
                        agentActor->StopCombat();
                    }
                }
                bool showWarn = false;
                {
                    std::scoped_lock slock(g_namedSoldiersMutex);
                    const auto now = std::chrono::steady_clock::now();
                    if (g_lastAgentWarn.time_since_epoch().count() == 0 ||
                        std::chrono::duration_cast<std::chrono::seconds>(now - g_lastAgentWarn).count() >= 8) {
                        g_lastAgentWarn = now;
                        showWarn = true;
                    }
                }
                if (showWarn) {
                    RE::SendHUDMessage::ShowHUDMessage("Watch your fire! That's our agent!", nullptr, true, false);
                }
            }
        }

        if (playerShotLyingLow && targetRef && targetId != 0x00000014u) {
            auto* targetActor = targetRef->As<RE::Actor>();
            if (targetActor && !targetActor->IsDead(false) && !targetActor->IsDisabled() &&
                !IsOurAlly(targetActor)) {
                const auto* cell = targetActor->GetParentCell();
                if (cell && cell->IsExterior()) {
                    const Vec2 hitPos{static_cast<double>(targetActor->data.location.x),
                                      static_cast<double>(targetActor->data.location.y)};
                    auto& rt = Runtime::Get();
                    std::scoped_lock lock(rt.Mutex());
                    if (rt.Loaded()) {
                        const auto& sim = rt.Sim();
                        bool anyLyingLow = false;
                        for (const auto& b : sim.battles()) {
                            if (b.outcome != BattleOutcome::Ongoing || !sim.waitingForDark(b)) continue;
                            anyLyingLow = true;
                            if (distance(hitPos, b.pos) <= 2500.0) {
                                g_nightRaidTriggeredBattle.store(static_cast<std::int32_t>(b.id),
                                                                 std::memory_order_release);
                                Log("CombatHitSink: player shot sprung night raid battle #" +
                                    std::to_string(b.id));
                                break;
                            }
                        }
                        if (!anyLyingLow) {
                            g_hasLyingLow.store(false, std::memory_order_relaxed);
                        }
                    }
                }
            }
        }

        return RE::BSEventNotifyControl::kContinue;
    }
};

// The soldiers who stand somewhere in the world now (placed, alive, not taken away). A soldier is
// placed at one spot at a time (2026-12-06: Mei Novak stood in the camp and inside at once, with
// two faces). Main thread: reads the actors.
std::vector<std::uint32_t> SoldiersStandingNow() {
    std::vector<std::uint32_t> out;
    std::scoped_lock slock(g_namedSoldiersMutex);
    for (auto it = g_namedSoldiers3D.begin(); it != g_namedSoldiers3D.end();) {
        auto* form = RE::TESForm::GetFormByID(it->first);
        auto* a = form ? form->As<RE::Actor>() : nullptr;
        const auto bodyIt = g_namedBodies3D.find(it->first);
        const bool same = a && bodyIt != g_namedBodies3D.end() && bodyIt->second.first == a &&
                          bodyIt->second.second == BaseIdOf(a);
        if (!a || a->IsDeleted() || !same) {
            g_soldierLabels3D.erase(it->first);
            g_namedBodies3D.erase(it->first);
            it = g_namedSoldiers3D.erase(it);
            continue;
        }
        if (!a->IsDead(false) && !a->IsDisabled()) out.push_back(it->second);
        ++it;
    }
    return out;
}

std::vector<std::int32_t> SoldiersForContext(std::monostate, std::int32_t a_zone, RE::BSFixedString a_node,
                                             std::int32_t a_battle, std::int32_t a_max) {
    std::vector<std::int32_t> out;
    if (a_max <= 0) return out;
    const auto standing = SoldiersStandingNow();
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return out;
    // asked for more, those already standing elsewhere left out
    const int ask = a_max + static_cast<int>(standing.size());
    const auto ids = rt.Sim().soldiersForContext(a_zone, a_node.c_str() ? a_node.c_str() : "",
                                                 static_cast<std::uint32_t>(std::max(0, a_battle)), ask);
    for (const std::uint32_t id : ids) {
        if (static_cast<int>(out.size()) >= a_max) break;
        if (std::find(standing.begin(), standing.end(), id) != standing.end()) continue;
        out.push_back(static_cast<std::int32_t>(id));
    }
    return out;
}

// The game's face NPC (Fallout4.esm local id) a named soldier is placed as: the same face each
// time; 0 none.
std::int32_t SoldierFace(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_id <= 0) return 0;
    return static_cast<std::int32_t>(rt.Sim().soldierFace(static_cast<std::uint32_t>(a_id)));
}

namespace {
void DressDueBodies();
}

// Main thread: the name over each placed soldier's head follows his rank (a promotion, a new
// post), and his clothes stay his own; one call a tick, only what changed is set.
void RefreshSoldierNames(std::monostate) {
    std::vector<std::pair<std::uint32_t, std::uint32_t>> placed;
    {
        std::scoped_lock slock(g_namedSoldiersMutex);
        placed.assign(g_namedSoldiers3D.begin(), g_namedSoldiers3D.end());
    }
    if (placed.empty()) return;
    std::vector<std::pair<std::uint32_t, std::string>> labels;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return;
        for (const auto& [actorId, soldierId] : placed) {
            const Soldier* s = rt.Sim().soldier(soldierId);
            if (s && s->status == 0) labels.emplace_back(actorId, soldierLabel(*s));
        }
    }
    for (auto& [actorId, label] : labels) {
        auto* form = RE::TESForm::GetFormByID(actorId);
        auto* a = form ? form->As<RE::Actor>() : nullptr;
        {
            std::scoped_lock slock(g_namedSoldiersMutex);
            if (!SameNamedBody(actorId, a)) continue;  // the id is someone else's now
            auto it = g_soldierLabels3D.find(actorId);
            if (it != g_soldierLabels3D.end() && it->second == label) continue;
            g_soldierLabels3D[actorId] = label;
        }
        if (!a || a->IsDeleted() || a->IsDead(false)) continue;
        if (!a->extraList) a->extraList = RE::make_smart<RE::ExtraDataList>();
        if (a->extraList) a->extraList->SetOverrideName(label.c_str());
    }
    DressDueBodies();
}

// Main thread: a restoration crewman's own name over his head ("Foreman Ada Kerr"): never a
// soldier's (2026-12-06: Pvt. Henry Whitfield worked in the crew while the page had him ready).
// The name is drawn from names.json by his sex, never one of the roster's, the same for the
// same man.
bool NameCrewMan(std::monostate, RE::Actor* a_actor, std::int32_t a_job) {
    if (!a_actor || a_actor->IsDeleted()) return false;
    static const char* const kJobs[] = {"Carpenter", "Labourer", "Foreman"};
    const char* job = kJobs[std::clamp(a_job, 0, 2)];
    const bool female = a_actor->GetSex() == RE::SEX::kFemale;
    std::string name;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return false;
        const auto& bal = rt.Sim().balance();
        std::vector<const std::string*> firsts;
        for (const auto& f : bal.firstNames) {
            const bool isFemale = std::find(bal.femaleNames.begin(), bal.femaleNames.end(), f) != bal.femaleNames.end();
            if (isFemale == female) firsts.push_back(&f);
        }
        if (firsts.empty() || bal.lastNames.empty()) {
            name = job;
        } else {
            std::uint32_t h = a_actor->GetFormID() * 2654435761u;
            for (int tries = 0; tries < 12; ++tries, h = h * 1664525u + 1013904223u) {
                const std::string full = *firsts[(h >> 8) % firsts.size()] + " " + bal.lastNames[(h >> 16) % bal.lastNames.size()];
                bool taken = false;
                for (const auto& s : rt.Sim().roster())
                    if (s.name == full) {
                        taken = true;
                        break;
                    }
                name = std::string(job) + " " + full;
                if (!taken) break;
            }
        }
    }
    if (!a_actor->extraList) a_actor->extraList = RE::make_smart<RE::ExtraDataList>();
    if (a_actor->extraList) a_actor->extraList->SetOverrideName(name.c_str());
    return true;
}

namespace {
int RosterLevel();
}

bool IsModLoaded(RE::TESDataHandler* a_dh, std::string_view a_modName) {
    if (!a_dh) return false;
    if (a_dh->LookupLoadedModByName(a_modName) != nullptr ||
        a_dh->LookupLoadedLightModByName(a_modName) != nullptr) {
        return true;
    }
    const auto* mod = a_dh->LookupModByName(a_modName);
    return mod != nullptr && mod->compileIndex != 0xFF;
}

bool IsWATMInstalled(RE::TESDataHandler* a_dh) {
    return IsModLoaded(a_dh, "WeAreTheMinutemen.esp") || IsModLoaded(a_dh, "W.A.T.Minutemen.esp");
}

namespace {
// DPLC.esp: the roster bodies start at 0xE000, in the same order as tools/esm/watm_faces.py, and
// each one's own outfit record is kRosterOutfitOffset after it.
constexpr std::uint32_t kRosterFaceBase = 0xE000;
constexpr std::uint32_t kRosterOutfitOffset = 0x20;
constexpr std::uint32_t kRosterFaces[] = {
    0x1BF0AE, 0x1BF0AB, 0x1BF0AF, 0x1BF0B0, 0x1BF0B1, 0x1BF0B2, 0x1BF0B3,
    0x24A032, 0x24A033, 0x24A034, 0x24A035, 0x24A036, 0x24A037,
    0x1BF0AC, 0x1BF0AD, 0x24A02F, 0x24A030, 0x24A031,
};
std::vector<RE::TESBoundObject*> SetRosterOutfit(RE::TESNPC* a_base, std::uint32_t a_soldierId);
std::string DressNamedBody(RE::Actor* a_actor, const std::vector<std::uint32_t>& a_own);
}  // namespace

// [sex, face] per roster entry. Positive forms are local to Fallout4.esm.
// Negative forms are local to DPLC.esp. Zero keeps the existing actor. Main thread: each roster
// body's outfit is set to its soldier's own clothes here, before he is placed.
std::vector<std::int32_t> SoldierAppearanceRows(std::monostate, std::vector<std::int32_t> a_ids, bool a_keepClothes) {
    auto* dh = RE::TESDataHandler::GetSingleton();
    const bool watm = dh && IsWATMInstalled(dh);
    std::vector<std::pair<RE::TESNPC*, std::uint32_t>> bodies;
    std::vector<std::int32_t> out;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return {};
        auto& sim = rt.Sim();
        const std::size_t count = std::min<std::size_t>(a_ids.size(), 64);
        out.reserve(count * 2);
        for (std::size_t i = 0; i < count; ++i) {
            const auto id = static_cast<std::uint32_t>(a_ids[i]);
            const Soldier* soldier = a_ids[i] > 0 ? sim.soldier(id) : nullptr;
            out.push_back(soldier ? static_cast<int>(sim.balance().nameIsFemale(soldier->name)) : -1);
            std::int32_t form = 0;
            if (soldier && !a_keepClothes && dh) {
                const auto face = sim.soldierFace(id);
                if (!watm) {
                    form = static_cast<std::int32_t>(face);
                } else {
                    const auto entry = std::find(std::begin(kRosterFaces), std::end(kRosterFaces), face);
                    if (entry != std::end(kRosterFaces)) {
                        const auto local = kRosterFaceBase + static_cast<std::uint32_t>(entry - std::begin(kRosterFaces));
                        if (auto* body = dh->LookupForm<RE::TESNPC>(local, "DPLC.esp")) {
                            form = -static_cast<std::int32_t>(local);
                            bodies.emplace_back(body, id);
                        }
                    }
                }
            }
            out.push_back(form);
        }
    }
    // two soldiers with one face: the later one's clothes are in the record now; the first is put
    // right before he is shown (ApplyIdentity)
    for (const auto& [body, id] : bodies) SetRosterOutfit(body, id);
    return out;
}

// Main thread: who a placed man is and where his face comes from, for the log and the console
// ("actor FF001234, base 0700E00D, face from 001BF0AC, female; soldier 12 Pvt. ..."): the face
// is the root of his base's face template chain (TESNPC::GetRootFaceNPC), the NPC whose face
// the game draws.
RE::BSFixedString DescribeBody(std::monostate, RE::Actor* a_actor) {
    if (!a_actor) return "no actor";
    char buf[256];
    const RE::TESNPC* base = a_actor->GetNPC();
    const RE::TESNPC* root = base ? base->GetRootFaceNPC() : nullptr;
    std::snprintf(buf, sizeof(buf), "actor %08X, base %08X, face from %08X, level %d, %s%s", a_actor->GetFormID(),
                  base ? base->GetFormID() : 0u, root ? root->GetFormID() : 0u, static_cast<int>(a_actor->GetLevel()),
                  a_actor->GetSex() == RE::SEX::kFemale ? "female" : "male",
                  a_actor->IsDead(false) ? ", dead" : "");
    std::string out = buf;
    std::uint32_t soldierId = 0;
    {
        std::scoped_lock slock(g_namedSoldiersMutex);
        if (const auto it = g_namedSoldiers3D.find(a_actor->GetFormID()); it != g_namedSoldiers3D.end()) {
            const std::uint32_t soldier = it->second;
            if (SameNamedBody(a_actor->GetFormID(), a_actor)) soldierId = soldier;
        }
    }
    if (soldierId != 0) {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        const Soldier* s = rt.Loaded() ? rt.Sim().soldier(soldierId) : nullptr;
        std::snprintf(buf, sizeof(buf), "; soldier %u %s, his face %06X", soldierId, s ? soldierLabel(*s).c_str() : "?",
                      s ? s->face : 0u);
        out += buf;
    } else {
        out += "; no named soldier";
    }
    return out.c_str();
}

// What a named soldier wears (armour and clothes, full form ids), empty when not known yet.
std::vector<std::int32_t> SoldierOutfit(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_id <= 0) return out;
    for (const std::uint32_t f : rt.Sim().soldierOutfit(static_cast<std::uint32_t>(a_id)))
        out.push_back(static_cast<std::int32_t>(f));
    return out;
}

// Keeps what a named soldier wears, to put on him again when he is placed next time; an empty
// list forgets it.
bool SetSoldierOutfit(std::monostate, std::int32_t a_id, std::vector<std::int32_t> a_forms) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_id <= 0) return false;
    std::vector<std::uint32_t> forms;
    for (const auto f : a_forms) forms.push_back(static_cast<std::uint32_t>(f));
    return rt.Sim().setSoldierOutfit(static_cast<std::uint32_t>(a_id), forms);
}

// Main thread (bound non-threadsafe): overrides crosshair/HUD name, applies rank/XP
// health, stat, and perk scaling, equips vanilla rank kit ONLY when WATM is not active
// (so WATM custom uniforms/weapons stay intact), and registers TESDeathEvent tracking.
// a_keepGear: the name and the rank's scaling only, never the rank's kit (the restoration crew
// in its work outfit, 2026-12-06).
bool ApplyIdentity(RE::Actor* a_actor, std::int32_t a_soldierId, bool a_keepGear);

// a_standIn: the generic man this body takes the place of: it turns and is linked as he was.
bool ApplySoldierIdentity(std::monostate, RE::Actor* a_actor, std::int32_t a_soldierId, RE::Actor* a_standIn) {
    if (a_actor && a_standIn && a_standIn != a_actor && !a_actor->IsDeleted()) {
        a_actor->SetAngleOnReference(RE::NiPoint3{0.0f, 0.0f, a_standIn->data.angle.z});
        if (auto* link = a_standIn->GetLinkedRef(nullptr)) a_actor->SetLinkedRef(link, nullptr);
    }
    const bool named = ApplyIdentity(a_actor, a_soldierId, false);
    // every named body with where its face comes from: the same soldier must show the same face
    // source in every scene (a different one: the face changed here)
    Log("Named body: roster " + std::to_string(a_soldierId) + (named ? ": " : ", NOT named: ") +
        DescribeBody({}, a_actor).c_str());
    return named;
}

// Main thread (bound non-threadsafe): as ApplySoldierIdentity, but the man keeps what he wears.
bool ApplySoldierName(std::monostate, RE::Actor* a_actor, std::int32_t a_soldierId) {
    return ApplyIdentity(a_actor, a_soldierId, true);
}

bool ApplyIdentity(RE::Actor* a_actor, std::int32_t a_soldierId, bool a_keepGear) {
    if (!a_actor || a_actor->IsDeleted() || a_actor->IsDead(false) || a_soldierId <= 0) return false;

    std::string displayName;
    Rank rank = Rank::Private;
    double xp = 0.0;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return false;
        const Soldier* s = rt.Sim().soldier(static_cast<std::uint32_t>(a_soldierId));
        if (!s || s->status != 0) return false;
        // a woman's name only on a woman, a man's on a man (2026-12-06: "Cpl. Lena Alvarez" on a
        // man); the caller pairs names and bodies by sex
        const bool femaleName = rt.Sim().balance().nameIsFemale(s->name);
        if (femaleName != (a_actor->GetSex() == RE::SEX::kFemale)) return false;
        displayName = soldierLabel(*s);
        rank = s->rank;
        xp = s->xp;
    }

    if (!a_actor->extraList) {
        a_actor->extraList = RE::make_smart<RE::ExtraDataList>();
    }
    if (a_actor->extraList) {
        a_actor->extraList->SetOverrideName(displayName.c_str());
    }

    const std::uint32_t actorId = a_actor->GetFormID();
    bool alreadyApplied = false;
    {
        std::scoped_lock slock(g_namedSoldiersMutex);
        // an entry left by an earlier body under this id is not this man's: his scaling is still due
        if (g_namedSoldiers3D.contains(actorId)) alreadyApplied = SameNamedBody(actorId, a_actor);
        g_namedSoldiers3D[actorId] = static_cast<std::uint32_t>(a_soldierId);
        g_namedBodies3D[actorId] = {a_actor, BaseIdOf(a_actor)};
        g_soldierLabels3D[actorId] = displayName;
    }

    auto* dh = RE::TESDataHandler::GetSingleton();
    const int r = static_cast<int>(rank);

    // Apply rank/veterancy health, stat, and perk scaling once per spawned actor.
    // Works both with WATM (preserving custom outfits/weapons) and vanilla load orders.
    if (!alreadyApplied) {
        if (auto* av = RE::ActorValue::GetSingleton()) {
            const float hpBonus = 20.0f * static_cast<float>(std::max(0, r)) +
                                  std::min(40.0f, static_cast<float>(std::max(0.0, xp)) * 4.0f);
            if (av->health && hpBonus > 0.5f) {
                a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *av->health, hpBonus);
                a_actor->RestoreActorValue(*av->health, hpBonus);
            }
            const float resBonus = 8.0f * static_cast<float>(std::max(0, r));
            if (resBonus > 0.5f) {
                if (av->damageResistance) {
                    a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *av->damageResistance, resBonus);
                }
                if (av->energyResistance) {
                    a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *av->energyResistance, resBonus);
                }
            }
            const float dmgBonus = 0.08f * static_cast<float>(std::max(0, r));
            if (av->attackDamageMult && dmgBonus > 0.01f) {
                a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *av->attackDamageMult, dmgBonus);
            }
            if (r >= 2 && av->confidence && a_actor->GetActorValue(*av->confidence) < 3.0f) {
                a_actor->SetBaseActorValue(*av->confidence, 3.0f);
            }
        }

        if (dh) {
            auto grantPerk = [&](RE::TESFormID a_perkId) {
                auto* perk = dh->LookupForm<RE::BGSPerk>(a_perkId, "Fallout4.esm");
                if (perk && a_actor->GetPerkRank(perk) == 0u) {
                    a_actor->AddPerk(perk, 0u);
                }
            };
            if (r >= 1) grantPerk(0x0004A0ABu);  // Toughness01
            if (r >= 2) {
                grantPerk(0x0004A0B6u);          // Rifleman01
                grantPerk(0x0004A0C5u);          // Commando01
            }
            if (r >= 3) grantPerk(0x0004A0AEu);  // Toughness02
        }
    }

    // WATM compatibility: if We Are The Minutemen is active, NEVER overwrite its
    // custom Minutemen uniform, armor, or weapon with vanilla gear.
    if (a_keepGear) return true;
    const bool watmActive = IsWATMInstalled(dh);
    if (watmActive) {
        static bool s_loggedWatm = false;
        if (!s_loggedWatm) {
            s_loggedWatm = true;
            Log("Compatibility: WATM active; named soldiers wear WATM's own clothes, the same each time (weapons untouched)");
        }
        // only a roster body has an outfit of its own to keep him in his clothes; a generic body
        // keeps the game's roll
        std::vector<std::uint32_t> own;
        for (const auto* piece : SetRosterOutfit(a_actor->GetNPC(), static_cast<std::uint32_t>(a_soldierId)))
            own.push_back(piece->GetFormID());
        std::string note;
        if (!own.empty()) {
            note = DressNamedBody(a_actor, own);
            Log("Named clothes: " + displayName + ", " + std::to_string(own.size()) + " pieces of his own (drawn at level " +
                std::to_string(RosterLevel()) + "): " + (note.empty() ? "dressed by the game" : note));
        }
        std::scoped_lock slock(g_namedSoldiersMutex);
        g_dressTries3D.erase(actorId);
        if (own.empty())
            g_ownClothes3D.erase(actorId);
        else
            g_ownClothes3D[actorId] = std::move(own);
        return true;
    }

    auto* eqMgr = RE::ActorEquipManager::GetSingleton();
    if (dh) {
        auto giveAndEquip = [&](RE::TESFormID a_formId) {
            auto* form = dh->LookupForm(a_formId, "Fallout4.esm");
            auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
            if (!obj) return;
            const std::uint32_t have = a_actor->inventoryList ? a_actor->GetInventoryObjectCount(obj) : 0u;
            if (have == 0u) {
                a_actor->AddObjectToContainer(obj, nullptr, 1, nullptr, RE::ITEM_REMOVE_REASON::kNone);
            }
            if (eqMgr) {
                const RE::BGSObjectInstance inst(obj, nullptr);
                eqMgr->EquipObject(a_actor, inst, 0u, 1u, nullptr, true, true, false, false, false);
            }
        };
        auto giveAmmo = [&](RE::TESFormID a_formId, std::uint32_t a_targetCount) {
            auto* form = dh->LookupForm(a_formId, "Fallout4.esm");
            auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr;
            if (!obj) return;
            const std::uint32_t have = a_actor->inventoryList ? a_actor->GetInventoryObjectCount(obj) : 0u;
            if (have < a_targetCount) {
                a_actor->AddObjectToContainer(obj, nullptr, static_cast<std::int32_t>(a_targetCount - have), nullptr,
                                              RE::ITEM_REMOVE_REASON::kNone);
            }
        };

        if (r <= 0) {
            // Private: Minutemen outfit, hat, laser musket, fusion cells
            giveAndEquip(0x000E517Bu);
            giveAndEquip(0x000E517Du);
            giveAndEquip(0x0001DACFu);
            giveAmmo(0x000C1897u, 30u);
        } else if (r == 1) {
            // Corporal: Minutemen outfit, leather chest, hat, laser musket, fusion cells
            giveAndEquip(0x000E517Bu);
            giveAndEquip(0x0007B9C6u);
            giveAndEquip(0x000E517Du);
            giveAndEquip(0x0001DACFu);
            giveAmmo(0x000C1897u, 40u);
        } else if (r == 2) {
            // Sergeant: Military fatigues, combat chest, army helmet, combat rifle, .45 ammo
            giveAndEquip(0x0016892Cu);
            giveAndEquip(0x0011D3C3u);
            giveAndEquip(0x00023432u);
            giveAndEquip(0x000DF42Eu);
            giveAmmo(0x0001F66Au, 60u);
        } else {
            // Officer (Lt./Capt.): Military fatigues, combat chest/arms/helmet, laser rifle, fusion cells
            giveAndEquip(0x0016892Cu);
            giveAndEquip(0x0011D3C3u);
            giveAndEquip(0x0011D3C7u);
            giveAndEquip(0x0011D3C6u);
            giveAndEquip(0x0011E2C8u);
            giveAndEquip(0x0009983Bu);
            giveAmmo(0x000C1897u, 60u);
        }
    }

    return true;
}

// Main thread (bound non-threadsafe): removes an actor from native TESDeathEvent tracking.
void UnregisterSoldier3D(std::monostate, RE::Actor* a_actor) {
    if (!a_actor) return;
    std::scoped_lock slock(g_namedSoldiersMutex);
    g_namedSoldiers3D.erase(a_actor->GetFormID());
    g_soldierLabels3D.erase(a_actor->GetFormID());
    g_namedBodies3D.erase(a_actor->GetFormID());
    g_ownClothes3D.erase(a_actor->GetFormID());
    g_dressTries3D.erase(a_actor->GetFormID());
}

// ---------------------------------------------------------------- named soldiers' own clothes

namespace {
std::uint64_t MixSeed(std::uint64_t a_x) {
    a_x += 0x9E3779B97F4A7C15ull;
    a_x = (a_x ^ (a_x >> 30)) * 0xBF58476D1CE4E5B9ull;
    a_x = (a_x ^ (a_x >> 27)) * 0x94D049BB133111EBull;
    return a_x ^ (a_x >> 31);
}

// One leveled pick as the game makes it (entries at or below the level; only the highest such
// level unless the list calculates from all levels; chance none; use all), but from the
// soldier's own seed instead of the game's dice, so the same man draws the same each time.
void ResolveClothes(RE::TESForm* a_form, int a_level, std::uint64_t& a_rng, std::vector<RE::TESBoundObject*>& a_out,
                    int a_depth) {
    if (!a_form || a_depth > 8) return;
    auto roll = [&](int a_mod) {
        a_rng = MixSeed(a_rng);
        return static_cast<int>(a_rng % static_cast<std::uint64_t>(std::max(1, a_mod)));
    };
    if (a_form->Is(RE::ENUM_FORM_ID::kARMO)) {
        if (auto* armor = a_form->As<RE::TESBoundObject>()) a_out.push_back(armor);
        return;
    }
    if (!a_form->Is(RE::ENUM_FORM_ID::kLVLI)) return;
    auto* list = a_form->As<RE::TESLeveledList>();
    if (!list || !list->leveledLists) return;
    const int chance = list->chanceGlobal ? static_cast<int>(list->chanceGlobal->GetValue()) : list->chanceNone;
    if (chance > 0 && roll(100) < chance) return;
    const int count = static_cast<std::uint8_t>(list->baseListCount);
    // the raw byte: a plain int8 in one CommonLibF4, a flag set in the other (same bits)
    std::uint8_t flags = 0;
    std::memcpy(&flags, &list->llFlags, 1);
    const bool fromAll = (flags & 0x01) != 0;  // calculate from all levels <= his
    const bool useAll = (flags & 0x04) != 0;
    std::vector<const RE::LEVELED_OBJECT*> eligible;
    int top = -1;
    for (int i = 0; i < count; ++i) {
        const auto& e = list->leveledLists[i];
        if (!e.form || e.level > a_level) continue;
        eligible.push_back(&e);
        top = std::max(top, static_cast<int>(e.level));
    }
    if (eligible.empty()) return;
    if (useAll) {
        for (const auto* e : eligible) {
            if (e->chanceNone > 0 && roll(100) < e->chanceNone) continue;
            ResolveClothes(e->form, a_level, a_rng, a_out, a_depth + 1);
        }
        return;
    }
    if (!fromAll)
        eligible.erase(std::remove_if(eligible.begin(), eligible.end(), [&](const auto* e) { return e->level != top; }),
                       eligible.end());
    const auto* pick = eligible[static_cast<std::size_t>(roll(static_cast<int>(eligible.size())))];
    if (pick->chanceNone > 0 && roll(100) < pick->chanceNone) return;
    ResolveClothes(pick->form, a_level, a_rng, a_out, a_depth + 1);
}

// The body slots an armour covers (bit n = slot 30 + n), from its own biped data.
std::uint32_t ArmorSlots(const RE::TESBoundObject* a_obj) {
    const auto* armor = a_obj ? a_obj->As<RE::TESObjectARMO>() : nullptr;
    return armor ? armor->bipedModelData.bipedObjectSlots : 0u;
}

// The clothes a named soldier wears at this level: WATM's Minutemen outfit (the template the
// roster bodies take their gear from), drawn with his own seed; one piece a body slot.
std::vector<RE::TESBoundObject*> SoldierClothes(std::uint32_t a_soldierId, int a_level) {
    std::vector<RE::TESBoundObject*> out;
    auto* tpl = RE::TESForm::GetFormByID<RE::TESNPC>(0x001BF0B7u);  // EncMinutemen01Template
    const RE::BGSOutfit* outfit = tpl ? tpl->defOutfit : nullptr;
    if (!outfit) return out;
    std::uint64_t rng = MixSeed(0xD91Cull * 0x100000001ull + a_soldierId);
    std::vector<RE::TESBoundObject*> drawn;
    for (auto* item : outfit->outfitItems) ResolveClothes(item, a_level, rng, drawn, 0);
    // clothes for the body first (slot 33 / under-armour 36), then what fits beside them: a
    // full-body coat that also covers the armour slots wins over armour pieces drawn before it
    constexpr std::uint32_t kBody = (1u << 3) | (1u << 6);
    std::uint32_t taken = 0;
    for (const bool body : {true, false}) {
        for (auto* armor : drawn) {
            const std::uint32_t slots = ArmorSlots(armor);
            if (((slots & kBody) != 0) != body || (slots & taken) != 0) continue;
            taken |= slots;
            out.push_back(armor);
        }
    }
    return out;
}

// The level a roster body gets: its stats come from the Minutemen template (with WATM a share of the
// player's level, within the template's limits). Drawn before the man is placed, so from the template.
int RosterLevel() {
    const auto* tpl = RE::TESForm::GetFormByID<RE::TESNPC>(0x001BF0B7u);  // EncMinutemen01Template
    if (!tpl) return 1;
    const auto& d = tpl->actorData;
    int level = d.level;
    if (tpl->HasPCLevelMult()) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        level = player ? static_cast<int>(player->GetLevel()) * static_cast<int>(d.level) / 1000 : 1;
        level = std::max(level, static_cast<int>(d.calcLevelMin));
        if (d.calcLevelMax > 0) level = std::min(level, static_cast<int>(d.calcLevelMax));
    }
    return std::max(1, level);
}

// Covers the body (slot 33, or the under-armour torso 36).
bool CoversBody(const RE::TESBoundObject* a_obj) { return (ArmorSlots(a_obj) & ((1u << 3) | (1u << 6))) != 0; }

// A named soldier's own clothes written into his roster body's outfit record (DPLC.esp 0xE020 +),
// so the game itself dresses him in them when he is placed and whenever it dresses him again.
// Returns them; empty (and the record holds the Minutemen outfit's own lists: the game's roll) when
// nothing for his body was drawn, or when this is no roster body.
std::vector<RE::TESBoundObject*> SetRosterOutfit(RE::TESNPC* a_base, std::uint32_t a_soldierId) {
    auto* dh = RE::TESDataHandler::GetSingleton();
    const std::uint32_t local = a_base ? a_base->GetFormID() & 0x00FFFFFFu : 0u;
    if (!dh || local < kRosterFaceBase || local >= kRosterFaceBase + std::size(kRosterFaces) ||
        dh->LookupForm<RE::TESNPC>(local, "DPLC.esp") != a_base)
        return {};
    auto clothes = SoldierClothes(a_soldierId, RosterLevel());
    if (std::none_of(clothes.begin(), clothes.end(), CoversBody)) clothes.clear();
    auto* outfit = dh->LookupForm<RE::BGSOutfit>(local + kRosterOutfitOffset, "DPLC.esp");
    if (!outfit || a_base->defOutfit != outfit) {
        static bool s_logged = false;
        if (!s_logged)
            Log("Named clothes: a roster body has no outfit of its own (an older DPLC.esp?); dressed after he is placed");
        s_logged = true;
        return clothes;
    }
    std::vector<RE::TESForm*> items(clothes.begin(), clothes.end());
    if (items.empty()) {
        const auto* tpl = RE::TESForm::GetFormByID<RE::TESNPC>(0x001BF0B7u);
        if (tpl && tpl->defOutfit && tpl->defOutfit != outfit)
            items.assign(tpl->defOutfit->outfitItems.begin(), tpl->defOutfit->outfitItems.end());
    }
    // the record is left alone when it holds them already: a body of his may be loading from it
    const auto& now = outfit->outfitItems;
    if (!items.empty() && !(now.size() == items.size() && std::equal(items.begin(), items.end(), now.begin()))) {
        outfit->outfitItems.clear();
        for (auto* item : items) outfit->outfitItems.push_back(item);
    }
    return clothes;
}

// What a body has of his own clothes and beside them.
struct ClothesState {
    std::vector<RE::TESBoundObject*> extra;    // armour and clothes that are not his
    std::vector<RE::TESBoundObject*> missing;  // his, not on him at all
    std::vector<RE::TESBoundObject*> unworn;   // his, carried but not worn
    bool bodyWorn = false;                     // something of his own covers his body
};

ClothesState ReadClothes(RE::Actor* a_actor, const std::vector<std::uint32_t>& a_own) {
    ClothesState out;
    std::vector<std::uint32_t> worn, carried;
    auto* inv = a_actor->inventoryList;
    {
        RE::BSAutoReadLock lock{inv->rwLock};
        for (const auto& elem : inv->data) {
            auto* obj = elem.object;
            if (!obj || !obj->Is(RE::ENUM_FORM_ID::kARMO)) continue;
            bool have = false, equipped = false;
            for (const auto* stack = elem.stackData.get(); stack; stack = stack->nextStack.get()) {
                have = have || stack->count > 0;
                equipped = equipped || stack->IsEquipped();
            }
            if (!have) continue;
            if (std::find(a_own.begin(), a_own.end(), obj->GetFormID()) == a_own.end()) {
                out.extra.push_back(obj);
            } else {
                carried.push_back(obj->GetFormID());
                if (!equipped) out.unworn.push_back(obj);
                out.bodyWorn = out.bodyWorn || (equipped && CoversBody(obj));
            }
        }
    }
    for (const auto id : a_own)
        if (std::find(carried.begin(), carried.end(), id) == carried.end())
            if (auto* obj = RE::TESForm::GetFormByID<RE::TESObjectARMO>(id)) out.missing.push_back(obj);
    return out;
}

// Puts a named soldier's own clothes right in one go: his on first, the rest off only once
// something of his own covers his body, so he is never bare; what is left is done on a later tick.
// Weapons are not touched. A body without 3D that has his clothes and nothing else is left to
// the game, which puts them on as it loads. Returns what was done, empty for nothing to do.
std::string DressNamedBody(RE::Actor* a_actor, const std::vector<std::uint32_t>& a_own) {
    if (!a_actor || !a_actor->inventoryList || a_own.empty()) return {};
    const auto before = ReadClothes(a_actor, a_own);
    const bool loaded = a_actor->Get3D() != nullptr;
    if (before.extra.empty() && before.missing.empty() && (before.unworn.empty() || !loaded)) return {};
    auto* eqMgr = RE::ActorEquipManager::GetSingleton();
    auto equip = [&](RE::TESBoundObject* a_obj) {
        if (!eqMgr) return;
        const RE::BGSObjectInstance inst(a_obj, nullptr);
        eqMgr->EquipObject(a_actor, inst, 0u, 1u, nullptr, true, true, false, false, false);
    };
    for (auto* obj : before.missing) {
        a_actor->AddObjectToContainer(obj, nullptr, 1, nullptr, RE::ITEM_REMOVE_REASON::kNone);
        equip(obj);
    }
    for (auto* obj : before.unworn) equip(obj);
    const auto mid = ReadClothes(a_actor, a_own);
    std::size_t off = 0;
    if (mid.bodyWorn && !mid.extra.empty()) {
        // before, not after: should the game fail in here, this is the log's last line
        Log("Named clothes: taking " + std::to_string(mid.extra.size()) + " pieces not his off a named soldier");
        for (auto* obj : mid.extra) {
            const auto count = a_actor->GetInventoryObjectCount(obj);
            if (count == 0u) continue;
            RE::TESObjectREFR::RemoveItemData data(obj, static_cast<std::int32_t>(count));
            a_actor->RemoveItem(data);
            if (a_actor->GetInventoryObjectCount(obj) == 0u) ++off;
        }
    }
    char buf[192];
    std::snprintf(buf, sizeof(buf), "%zu added, %zu put on, %zu of %zu not his taken off%s%s", before.missing.size(),
                  before.missing.size() + before.unworn.size(), off, mid.extra.size(),
                  mid.bodyWorn ? "" : ", his own not on yet: the rest kept", loaded ? "" : ", before his 3D");
    return buf;
}

// Main thread, once a tick: named bodies (3D loaded) whose clothes are not their own any more, at
// most four a tick and four times a body (a man whose clothes never settle is left as he is).
void DressDueBodies() {
    struct Due {
        RE::Actor* actor;
        std::uint32_t id;
        std::vector<std::uint32_t> own;
    };
    std::vector<Due> due;
    {
        std::scoped_lock slock(g_namedSoldiersMutex);
        std::vector<std::uint32_t> ids;
        for (const auto& [id, own] : g_ownClothes3D) ids.push_back(id);
        for (const auto id : ids) {
            auto* a = RE::TESForm::GetFormByID<RE::Actor>(id);
            if (!SameNamedBody(id, a)) continue;  // drops a stale entry
            if (g_dressTries3D[id] >= 4 || a->IsDeleted() || a->IsDead(false) || a->IsDisabled() || !a->Get3D()) continue;
            due.push_back({a, id, g_ownClothes3D[id]});
        }
    }
    int done = 0;
    for (const auto& d : due) {
        if (done >= 4) break;
        const auto note = DressNamedBody(d.actor, d.own);
        if (note.empty()) continue;
        ++done;
        int tries = 0;
        {
            std::scoped_lock slock(g_namedSoldiersMutex);
            tries = ++g_dressTries3D[d.id];
        }
        Log("Named clothes: put right (" + std::to_string(tries) + " of 4): " + note + "; " +
            DescribeBody({}, d.actor).c_str());
    }
}
}  // namespace

// Main thread (bound non-threadsafe): registers an active disguised or revealed 3D agent
// for friendly-fire protection and native TESDeathEvent loss tracking.
void RegisterAgent3D(std::monostate, RE::Actor* a_agent, RE::BSFixedString a_name, RE::BSFixedString a_zone) {
    if (!a_agent || a_agent->IsDeleted()) return;
    a_agent->boolFlags.reset(RE::Actor::BOOL_FLAGS::kAngryWithPlayer);
    const std::uint32_t fid = a_agent->GetFormID();
    std::scoped_lock slock(g_namedSoldiersMutex);
    g_agent3DFormId = fid;
    g_agent3DName = a_name.c_str() ? a_name.c_str() : "";
    g_agent3DZone = a_zone.c_str() ? a_zone.c_str() : "";
    g_agent3DFormIdAtomic.store(fid, std::memory_order_relaxed);
}

// Main thread (bound non-threadsafe): unregisters active 3D agent tracking.
void UnregisterAgent3D(std::monostate, RE::Actor* a_agent) {
    std::scoped_lock slock(g_namedSoldiersMutex);
    if (!a_agent || a_agent->GetFormID() == g_agent3DFormId) {
        g_agent3DFormId = 0u;
        g_agent3DName.clear();
        g_agent3DZone.clear();
        g_agent3DFormIdAtomic.store(0u, std::memory_order_relaxed);
    }
}

// Returns battle id sprung by a player shot while a night raid lay low, or 0 if none.
std::int32_t PollInstantNightRaid(std::monostate) {
    return g_nightRaidTriggeredBattle.exchange(0, std::memory_order_acq_rel);
}

// Main thread (bound non-threadsafe): plays Institute relay teleport-in shader and 3D sound on an actor.
bool PlayRelayTeleportFX(std::monostate, RE::Actor* a_actor, float a_duration) {
    if (!a_actor || a_actor->IsDeleted() || a_actor->IsDead(false)) return false;
    auto* dh = RE::TESDataHandler::GetSingleton();
    if (!dh) return false;

    bool anyOk = false;
    const float duration = std::clamp(std::isfinite(a_duration) ? a_duration : 2.0f, 0.5f, 6.0f);
    if (auto* shader = dh->LookupForm<RE::TESEffectShader>(0x000F62AEu, "Fallout4.esm")) {
        if (a_actor->ApplyEffectShader(shader, duration) != nullptr) {
            anyOk = true;
        }
    }

    if (auto* audio = RE::BSAudioManager::GetSingleton()) {
        if (auto* sound = dh->LookupForm<RE::BGSSoundDescriptorForm>(0x00239557u, "Fallout4.esm")) {
            float dist = 0.0f;
            if (auto* player = RE::PlayerCharacter::GetSingleton(); player && !player->IsDeleted()) {
                const float dx = a_actor->data.location.x - player->data.location.x;
                const float dy = a_actor->data.location.y - player->data.location.y;
                const float dz = a_actor->data.location.z - player->data.location.z;
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (std::isfinite(d)) dist = d;
            }
            RE::BSSoundHandle handle;
            if (audio->GetSoundHandle(handle, sound, dist, 0x1Au)) {
                handle.SetPosition(a_actor->data.location);
                if (handle.Play()) {
                    anyOk = true;
                }
            }
        }
    }
    return anyOk;
}

}  // namespace

// main.cpp's menu sink: the sleep / wait menu opened or closed.
void OnSleepWaitMenu(bool a_opening) { StartSleepWatch(a_opening); }

void SyncLyingLowFlag(const LogisticsSim& a_sim) {
    bool any = false;
    for (const auto& b : a_sim.battles()) {
        if (b.outcome == BattleOutcome::Ongoing && a_sim.waitingForDark(b)) {
            any = true;
            break;
        }
    }
    g_hasLyingLow.store(any, std::memory_order_relaxed);
}

void RegisterDeathEventSink() {
    static bool s_deathRegistered = false;
    static NamedSoldierDeathSink s_deathSink;
    if (!s_deathRegistered) {
        if (auto* src = IdIsGameCode(RE::ID::TESDeathEvent::GetEventSource, "TESDeathEvent sink") ? RE::TESDeathEvent::GetEventSource() : nullptr) {
            src->RegisterSink(&s_deathSink);
            s_deathRegistered = true;
            Log("Registered TESDeathEvent sink for named soldiers and agents");
        }
    }

    static bool s_locClearedRegistered = false;
    static LocationClearedSink s_locClearedSink;
    if (!s_locClearedRegistered) {
        if (auto* src = IdIsGameCode(RE::ID::TESLocationClearedEvent::GetEventSource, "TESLocationClearedEvent sink (cleared places are still read every tick)") ? RE::TESLocationClearedEvent::GetEventSource() : nullptr) {
            src->RegisterSink(&s_locClearedSink);
            s_locClearedRegistered = true;
            Log("Registered TESLocationClearedEvent sink");
        }
    }

    static bool s_hitRegistered = false;
    static CombatHitSink s_hitSink;
    if (!s_hitRegistered) {
        if (auto* src = IdIsGameCode(RE::ID::TESHitEvent::GetEventSource, "TESHitEvent sink (agent friendly fire, night raids)") ? RE::TESHitEvent::GetEventSource() : nullptr) {
            src->RegisterSink(&s_hitSink);
            s_hitRegistered = true;
            Log("Registered TESHitEvent sink for agent protection and night raids");
        }
    }
}

void ClearWarTransientCaches() {
    ClearMemo();
    g_lastPlayerLocId = 0;
    g_instantClearNotes.clear();
    g_hasLyingLow.store(false, std::memory_order_relaxed);
    g_nightRaidTriggeredBattle.store(0, std::memory_order_relaxed);
    std::scoped_lock slock(g_namedSoldiersMutex);
    g_namedSoldiers3D.clear();
    g_soldierLabels3D.clear();
    g_namedBodies3D.clear();
    g_ownClothes3D.clear();
    g_dressTries3D.clear();
    g_agent3DFormId = 0u;
    g_agent3DName.clear();
    g_agent3DZone.clear();
    g_lastAgentWarn = {};
    g_agent3DFormIdAtomic.store(0u, std::memory_order_relaxed);
}

void RegisterPapyrusWar(RE::BSScript::IVirtualMachine* a_vm) {
    if (!a_vm) return;
#define BIND(name) a_vm->BindNativeMethod(kScript, #name, name, true)
#define BIND_MAIN(name) a_vm->BindNativeMethod(kScript, #name, name, false)
    BIND(OrderAssault);
    BIND(OrderRaid);
    BIND(SpoilingAttack);
    BIND(SetDefensePlan);
    BIND(OrderPlan);
    BIND(OrderRetreat);
    BIND(SetPlayerPresent);
    BIND(SetFieldCommander);
    BIND(CommanderWounded);
    BIND(WoundCommander);
    BIND(SetOwnedSettlements);
    BIND(BattleReport);
    BIND(NearestZone);
    BIND(AddTroops);
    BIND(LatestBattle);
    BIND(SendOrder);
    BIND(StartMarch);
    BIND(MarchHoursLeft);
    BIND(MarchIds);
    BIND(ConvoyPosition);
    BIND(ConvoyWaypoints);
    BIND(ConvoyDestination);
    BIND(MarchTarget);
    BIND(MarchKind);
    BIND(MarchLine);
    BIND(EventMarch);
    BIND(ConvoyTroops);
    BIND(BattleState);
    BIND(BattleScene);
    BIND(HasLyingLowBattle);
    BIND(BattlePlanInfo);
    BIND(BattleNote);
    BIND(BattleFactionOf);
    BIND(TakeBattle3D);
    BIND(ResolveBattle3D);
    BIND(Battle3DLosses);
    BIND(GoInNow);
    BIND(MenKilled);
    BIND(CheckpointFaction);
    BIND(PostClearedByPlayer);
    BIND(ScuttleCheckpoint);
    BIND(AddEnemyPost);
    BIND(EnemyFled);
    BIND(FactionHome);
    BIND(ConvoyMorale);
    BIND(FactionStandingOf);
    BIND(FactionDestroyed);
    BIND(ReliefOriginPos);
    BIND(WarTight);
    BIND(OwnCheckpoints);
    BIND(BattleSpots);
    BIND(BattleSpotsEx);
    BIND_MAIN(SoldiersForContext);
    BIND_MAIN(RefreshSoldierNames);
    BIND_MAIN(NameCrewMan);
    BIND_MAIN(SoldierAppearanceRows);
    BIND_MAIN(DescribeBody);
    BIND_MAIN(ApplySoldierIdentity);
    BIND_MAIN(ApplySoldierName);
    BIND_MAIN(UnregisterSoldier3D);
    BIND_MAIN(RegisterAgent3D);
    BIND_MAIN(UnregisterAgent3D);
    BIND(PollInstantNightRaid);
    BIND_MAIN(PlayRelayTeleportFX);
    BIND(SetArtilleryShells);
    BIND(ArtilleryNodeId);
    BIND(GunsLine);
    BIND(SetArtilleryBatteries);
    BIND(SetSettlementArtillery);
    BIND(DonateCastleShell);
    BIND(TotalArtilleryShells);
    BIND(ArsenalShells);
    BIND(EnemyCastleCovers);
    BIND(MaxOrderSynths);
    BIND(SynthTeleportCooldown);
    BIND(RecordCaptiveKilled);
    BIND(RecordNerveRoute);
    BIND(Mercy);
    BIND(FearOf);
    BIND(SpyTargets);
    BIND(BattleIds);
    BIND(BattleZone);
    BIND(BattlePlace);
    BIND(BattleLine);
    BIND(ZonePosition);
    BIND(BattlePosition);
    BIND_MAIN(LocationMarker);
    BIND(RemoveCheckpoint);
    BIND(SetZoneModifier);
    BIND(LairCleared);
    BIND(LairRespawned);
    BIND(LairFoundRespawned);
    BIND(LairEmptied);
    BIND(VacantRetaken);
    BIND(ZoneEmptied);
    BIND(ZoneRetaken);
    BIND(ZoneClearMethod);
    BIND(ZoneVacant);
    BIND(AreaZoneNear);
    BIND(VacantZones);
    BIND(VacantLairs);
    BIND(SetFactionPeaceful);
    BIND(LairHeld);
    BIND(HeldZoneNear);
    BIND(DailyReportText);
    BIND(RosterReportText);
    BIND(ArmyNumbers);
    BIND(LastSalvage);
    BIND(SendSpy);
    BIND(SendSpyBy);
    BIND(SpyChanceNow);
    BIND(SpyChanceFor);
    BIND(SoldierIds);
    BIND(SoldierRows);
    BIND(SoldierName);
    BIND(SoldierFree);
    BIND(FreeSoldierIds);
    BIND(SoldierProfile);
    BIND(DutyKeys);
    BIND(DutyRows);
    BIND(AppointTo);
    BIND(RelieveSoldier);
    BIND(ToggleOrderPick);
    BIND(IsOrderPick);
    BIND(OrderPickNames);
    BIND(FrontCommanderName);
    BIND(HistoryLength);
    BIND(SetHistoryLength);
    BIND(SpyMissionName);
    BIND(SpyZonesNow);
    BIND(SpyTravelHours);
    BIND(SpiesReady);
    BIND(SpyTargetsFor);
    BIND(SpyAgentRows);
    BIND(EnemySpyLevel);
    BIND(SpyAgentNameIn);
    BIND(NameIsFemale);
    BIND(IsLegendaryName);
    BIND(FormatAgentName);
    BIND(AgentFaceForm);
    BIND_MAIN(SetAgentDisplayName);
    BIND(AgentFell);
    BIND(ToggleSpyHidden);
    BIND(SpyJobName);
    BIND(SpyJobRowIn);
    BIND(BattleDefense);
    BIND(SetOurDefense);
    BIND(OurDefenseName);
    BIND(BarrageFrom);
    BIND(SpyHiddenIn);
    BIND(RecallAgent);
    BIND(AgentWaitPoint);
    BIND(BattleZoneId);
    BIND(ZoneLeaderRefs);
    BIND(LeaderKilled);
    BIND(ReliefTargets);
    BIND(ReliefTargetNames);
    BIND(ReliefSources);
    BIND(ReliefMenAt);
    BIND(ReliefHoursTo);
    BIND(SendRelief);
    BIND(SendReliefWith);
    BIND(ReliefAdvice);
    BIND(ReliefWhere);
    BIND(OurReliefRows);
    BIND(SetFrontStance);
    BIND(FrontStanceNow);
    BIND(SetAutoGarrison);
    BIND(AutoGarrisonOn);
    BIND(SetQuartermaster);
    BIND(QuartermasterOn);
    BIND(ArsenalNode);
    BIND(ReliefOnWay);
    BIND(SoldiersInBattle);
    BIND(RearCampSites);
    BIND(Battle3DMax);
    BIND(ReinforceBattle);
    BIND(GarrisonPlaces);
    BIND(GarrisonSectorCount);
    BIND(SettlementGarrison);
    BIND(ZoneGarrison);
    BIND(AssignGarrison);
    BIND(ZoneCount);
    BIND(ZoneId);
    BIND(ZoneLair);
    BIND(ZoneName);
    BIND(FindZone);
    BIND(ZoneUnderAttack);
    BIND(WithdrawZone);
    BIND(DefendZone);
    BIND(ZoneAttackAtHand);
    BIND(ZoneAttackers);
    BIND(ZoneAttackLines);
    BIND(LeaveZoneDefense);
    BIND(WokenFor);
    BIND(ResolveZoneBattle);
    BIND(SettlementOccupied);
    BIND(SettlementUnderAttack);
    BIND(SettlementBattle);
    BIND(OccupiedCount);
    BIND_MAIN(OccupiedNodeNear);
    BIND(SettlementEnemy);
    BIND(Occupiers);
    BIND(SetSettlementDefense);
    BIND(SetSettlementHappiness);
    BIND(SettlementUprisingUnderWay);
    BIND(SettlementUprising);
    BIND(AssignSettlementGarrison);
    BIND(AttackSettlement);
    BIND(WithdrawSettlement);
    BIND(OrderLiberation);
    BIND(DamageOccupiers);
    BIND(PlayerDefendsSettlement);
    BIND(ResolveSettlementBattle);
    BIND(DamageAttackers);
    BIND(SettlementAttackers);
    BIND_MAIN(MarkOccupied);
    BIND(LairNeedsSweep);
    BIND(LairSwept);
    BIND(RequestSweep);
    BIND(SweepPendingCount);
    BIND(SweepZones);
    BIND(ZoneSwept);
    BIND(ZoneArea);
    BIND(ZoneFaction);
    BIND_MAIN(LocationWithin);
    BIND_MAIN(SweepTargets);
    BIND_MAIN(SweepTargetsNear);
    BIND_MAIN(SweepTargetsZone);
    BIND_MAIN(HasHostilesNear);
    BIND_MAIN(AlliesNear);
    BIND_MAIN(InsideBattleHere);
    BIND_MAIN(PostGroundFoes);
    BIND(PostOverrunInGame);
    BIND(EnterInside);
    BIND(InsideReport);
    BIND(LeaveInside);
    BIND(SetRecruitment);
    BIND_MAIN(GroupDead);
    BIND_MAIN(GroupAlive);
    BIND_MAIN(SOSGroupStatus);
    BIND_MAIN(BattleGroupStatus);
    BIND_MAIN(GroupIdleFar);
    BIND_MAIN(GroupDistances);
    BIND(ClearedScan);  // the Locations' cleared flags and the simulation only: no frame wait
    BIND_MAIN(GroupFlags);
    BIND_MAIN(PlayerSpot);
    BIND_MAIN(LookAtClearedSites);
    BIND_MAIN(PlaceReport);
    // tick cost cuts
    BIND(AnyClearedSiteNear);
    BIND(MemoDue);
    BIND(MemoInt);
    BIND(SetMemoInt);
    BIND(NotifyQueued);
#undef BIND_MAIN
#undef BIND
}

}  // namespace dplc::plugin
