// Core lifecycle, convoy command, escort, mod-gate, telemetry, event, and report Papyrus natives
// for DPLC:Plugin (papyrus/Source/User/DPLC/Plugin.psc), plus shared helpers and registration.

#include "papyrus.hpp"
#include "place_knowledge.hpp"
#include "other_war.hpp"
#include "papyrus_internal.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dplc::plugin {

std::unordered_map<std::int32_t, std::pair<double, double>> g_lost3D;

// "Plugin.ext|0x0001F278" -> {"Plugin.ext", 0x01F278} (or 0xFFF for 0xFE... light forms). False if malformed.
bool ParseFormString(const std::string& s, std::string& file, std::uint32_t& id) {
    const auto bar = s.find('|');
    if (bar == std::string::npos || bar == 0) return false;
    std::string_view hex(s.data() + bar + 1, s.size() - bar - 1);
    if (hex.starts_with("0x") || hex.starts_with("0X")) hex.remove_prefix(2);
    if (hex.empty()) return false;
    const auto res = std::from_chars(hex.data(), hex.data() + hex.size(), id, 16);
    if (res.ec != std::errc{} || res.ptr != hex.data() + hex.size()) return false;
    file.assign(s.data(), bar);
    if ((id >> 24) == 0xFE) {
        id &= 0x00000FFF;
    } else {
        id &= 0x00FFFFFF;
    }
    return true;
}

std::int32_t ExtractFormIdFromString(const std::string& s) {
    std::string file;
    std::uint32_t id = 0;
    if (!ParseFormString(s, file, id)) return 0;
    return static_cast<std::int32_t>(id);
}

RE::TESForm* ResolveFormString(const std::string& s) {
    std::string file;
    std::uint32_t id = 0;
    if (!ParseFormString(s, file, id)) return nullptr;
    auto* handler = RE::TESDataHandler::GetSingleton();
    if (!handler) return nullptr;
    if (const auto* mod = handler->LookupModByName(file); mod && mod->IsLight()) {
        id &= 0x00000FFF;
    }
    auto* form = handler->LookupForm(id, file);
    if (!form) Log("Form not found: " + s);
    return form;
}

CargoCategory CategoryOf(RE::TESForm* form) {
    if (!form) return CargoCategory::Materials;
    if (form->Is(RE::ENUM_FORM_ID::kAMMO)) return CargoCategory::Ammo;
    if (form->Is(RE::ENUM_FORM_ID::kWEAP)) return CargoCategory::Weapons;
    if (form->Is(RE::ENUM_FORM_ID::kARMO)) return CargoCategory::Armor;
    if (form->Is(RE::ENUM_FORM_ID::kALCH)) return CargoCategory::Aid;
    return CargoCategory::Materials;
}

float WeightOf(RE::TESForm* form) {
    if (!form) return 0.0f;
    if (auto* w = form->As<RE::TESWeightForm>()) return w->weight;
    return 0.0f;
}

const SimEvent* EventAt(std::int32_t i) {
    auto& pending = Runtime::Get().Pending();
    if (i < 0 || static_cast<std::size_t>(i) >= pending.size()) return nullptr;
    return &pending[static_cast<std::size_t>(i)];
}

std::string Num(double v) { return std::to_string(static_cast<long long>(std::lround(v))); }

std::string Dec(double v) {
    char b[24];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}

std::string Title(std::string s) {
    if (const auto at = s.find("_remnant"); at != std::string::npos) s.replace(at, 8, " remnant");  // map side of a destroyed faction
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

const char* BattleKindName(BattleKind k) {
    switch (k) {
        case BattleKind::ZoneDefense: return "Sector defence";
        case BattleKind::Assault: return "Assault";
        case BattleKind::Raid: return "Raid";
        case BattleKind::CheckpointDefense: return "Post defence";
        case BattleKind::Spoiling: return "Spoiling attack";
        case BattleKind::SettlementDefense: return "Settlement defence";
        case BattleKind::Liberation: return "Liberation";
        case BattleKind::Uprising: return "Uprising";
        case BattleKind::PostAssault: return "Attack on a post";
        case BattleKind::Diversion: return "Feint";
    }
    return "Battle";
}

std::string OneDecimal(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", v);
    return buf;
}

void ClearPapyrusCaches() {
    g_lost3D.clear();
    InvalidateMapCaches();
    ClearSupplyRunsWaiting();
    ClearFootholdsRead();
    ClearWarTransientCaches();
}

namespace {

// A report for a message box: logged first (if the game dies showing it, DPLC.log
// says which and how long), and cut to a size a message box surely takes.
RE::BSFixedString Shown(const char* a_name, std::string a_text) {
    constexpr std::size_t kMax = 1200;
    Log(std::string("Report shown: ") + a_name + ", " + std::to_string(a_text.size()) + " chars");
    if (a_text.size() > kMax) a_text = a_text.substr(0, kMax) + "\n...";
    return RE::BSFixedString(a_text.c_str());
}

EscortSpec MakeEscort(float a_minutemen, float a_synths, float a_settlers, float a_settlerGear,
                      std::int32_t a_playerLevel, float a_progressBonus, float a_gear) {
    EscortSpec e;
    e.minutemen = a_minutemen;
    e.synths = a_synths;
    e.settlers = a_settlers;
    e.settlerGear = a_settlerGear;
    e.playerLevel = a_playerLevel;
    e.progressBonus = a_progressBonus;
    e.gear = a_gear;
    return e;
}

// ------------------------------------------------------------- lifecycle

bool Initialize(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool loaded = rt.Loaded() || rt.LoadData();
    InvalidateMapCaches();
    return loaded;
}

bool ReloadData(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool loaded = rt.LoadData();
    InvalidateMapCaches();
    return loaded;
}

void Advance(std::monostate, float a_gameDaysPassed) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.AdvanceToGameDays(a_gameDaysPassed);
    if (rt.Loaded()) rt.Sim().notePlayerTick();  // once a script tick: an attack at hand waits so long
    if (rt.Loaded()) SyncLyingLowFlag(rt.Sim());
    InvalidateMapCaches();
}

// ------------------------------------------------------------- commands

// Returns caravan id (> 0) or a negative DispatchError code.
// Main thread (bound non-threadsafe): reads live RE::TESForm* item categories and weights.
std::int32_t Dispatch(std::monostate, RE::BSFixedString a_label, RE::BSFixedString a_origin,
                      RE::BSFixedString a_destination, std::int32_t a_carrier,
                      std::int32_t a_carrierCount, float a_escortPower,
                      std::vector<RE::TESForm*> a_items, std::vector<std::int32_t> a_counts,
                      float a_escortTroops, float a_escortSynths, float a_morale) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -100;

    DispatchOrder order;
    order.escortTroops = a_escortTroops;
    order.escortSynths = a_escortSynths;
    order.morale = a_morale;
    order.label = a_label.c_str();
    order.originId = a_origin.c_str();
    order.destinationId = a_destination.c_str();
    order.carrier = a_carrier == 1 ? CarrierKind::Robot : CarrierKind::Brahmin;
    order.carrierCount = static_cast<std::uint32_t>(std::max(0, a_carrierCount));
    order.escortPower = a_escortPower;
    for (std::size_t i = 0; i < a_items.size() && i < a_counts.size(); ++i) {
        RE::TESForm* form = a_items[i];
        if (!form || a_counts[i] <= 0) continue;
        order.cargo.add({form->GetFormID(), CategoryOf(form), WeightOf(form),
                         static_cast<std::uint32_t>(a_counts[i])});
    }

    const auto result = rt.Sim().dispatch(order);
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    if (!result) return -static_cast<std::int32_t>(result.error);
    InvalidateMapCaches();
    return static_cast<std::int32_t>(result.id);
}

// ------------------------------------------------------------- escorts
// Gear power of items: weapon damage + armor rating, per piece.
// Main thread (bound non-threadsafe): inspects RE::TESObjectWEAP / RE::TESObjectARMO data.
float GearPower(std::monostate, std::vector<RE::TESForm*> a_items, std::vector<std::int32_t> a_counts) {
    double power = 0.0;
    for (std::size_t i = 0; i < a_items.size() && i < a_counts.size(); ++i) {
        RE::TESForm* form = a_items[i];
        if (!form || a_counts[i] <= 0) continue;
        double each = 0.0;
        if (auto* weap = form->As<RE::TESObjectWEAP>()) each = weap->weaponData.attackDamage;
        else if (auto* armo = form->As<RE::TESObjectARMO>()) each = armo->armorData.rating;
        power += each * a_counts[i];
    }
    return static_cast<float>(power);
}

float EscortPower(std::monostate, float a_minutemen, float a_synths, float a_settlers, float a_settlerGear,
                  std::int32_t a_playerLevel, float a_progressBonus, float a_gear) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<float>(escortPower(
        rt.BalanceData(), MakeEscort(a_minutemen, a_synths, a_settlers, a_settlerGear, a_playerLevel, a_progressBonus, a_gear)));
}

float EscortMorale(std::monostate, float a_minutemen, float a_synths, float a_settlers, float a_settlerGear,
                   float a_progressBonus, float a_gear) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<float>(escortMorale(
        rt.BalanceData(), MakeEscort(a_minutemen, a_synths, a_settlers, a_settlerGear, 1, a_progressBonus, a_gear)));
}

void SetSynthProduction(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setSynthProduction(a_on);
}

// Quest factions: 0 absent, 1 friendly, 2 neutral, 3 hostile, 4 destroyed.
void SetFactionStanding(std::monostate, RE::BSFixedString a_faction, std::int32_t a_standing) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_standing < 0 || a_standing > static_cast<std::int32_t>(FactionStanding::Destroyed)) return;
    const auto standing = static_cast<FactionStanding>(a_standing);
    const FactionState* before = rt.Sim().faction(a_faction.c_str());
    if (!before || before->standing != standing)
        Log(std::string("Faction ") + a_faction.c_str() + " -> " + std::to_string(a_standing));
    rt.Sim().setFactionStanding(a_faction.c_str(), standing);
    InvalidateMapCaches();
}

void SetArtillery(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setArtillery(a_on);
}

float Synths(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().synths()) : 0.0f;
}

float RecruitBonus(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().recruitBonus()) : 0.0f;
}

bool CancelConvoy(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool ok = rt.Sim().cancel(static_cast<CaravanId>(a_id));
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    if (ok) InvalidateMapCaches();
    return ok;
}

bool PlayerEngaged(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().playerEngaged(static_cast<CaravanId>(a_id));
}

bool ResolveByPlayer(std::monostate, std::int32_t a_id, bool a_won, float a_survival, bool a_carrierLost) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool ok = rt.Sim().resolveByPlayer(static_cast<CaravanId>(a_id), a_won, a_survival, a_carrierLost);
    Log("SOS convoy #" + std::to_string(a_id) + " resolved in 3D: " +
        (a_won ? (a_carrierLost ? "attackers beaten, the Brahmin fell: cargo left on the road"
                                : "attackers beaten, cargo kept " + std::to_string(static_cast<int>(a_survival * 100.0f)) + "%")
               : "overrun") +
        (ok ? "" : " (the convoy was no longer under attack)"));
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    if (ok) InvalidateMapCaches();
    return ok;
}

// Called once per fresh SOS with the player's distance to it (< 0 if unknown) and the
// game's timescale. Returns the new hold in game hours, or -1.
float SetSOSDistance(std::monostate, std::int32_t a_id, float a_distance, float a_timescale) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1.0f;
    const auto hold = rt.Sim().setSOSDistance(static_cast<CaravanId>(a_id), a_distance, a_timescale);
    if (!hold) return -1.0f;
    // Keep the queued SOS text ("Holding for about ...") in step with the new hold.
    for (auto& e : rt.Pending())
        if (e.type == EventType::AmbushStarted && e.caravan == static_cast<CaravanId>(a_id))
            e.holdHours = *hold;
    return static_cast<float>(*hold);
}

// ------------------------------------------------------------- tick telemetry

namespace perf {
using Clock = std::chrono::steady_clock;
constexpr int kPerfWindow = 12;      // one minute at the default 5 s tick
constexpr double kSlowTickMs = 250.0;
struct Stat {
    double sum = 0.0;
    double max = 0.0;
};
std::mutex g_mutex;
Clock::time_point g_last{};
Clock::time_point g_pauseAt{};
bool g_active = false;
bool g_paused = false;
bool g_savePaused = false;
bool g_menuPaused = false;
std::vector<std::pair<std::string, double>> g_parts;  // this tick
std::unordered_map<std::string, Stat> g_window;
double g_tickSum = 0.0, g_tickMax = 0.0;
int g_ticks = 0;
std::uint64_t g_lockNs = 0, g_holds = 0;

void UpdatePausedLocked() {
    const bool want = g_savePaused || g_menuPaused;
    if (want == g_paused) return;
    const auto now = Clock::now();
    if (want) {
        g_paused = true;
        g_pauseAt = now;
    } else {
        if (g_active && now > g_pauseAt) g_last += now - g_pauseAt;
        g_paused = false;
    }
}

std::string Ms(double ms) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", ms);
    return buf;
}
}  // namespace perf

void PerfStart(std::monostate) {
    std::scoped_lock lock(perf::g_mutex);
    const auto* ui = RE::UI::GetSingleton();
    perf::g_menuPaused = ui && ui->menuMode > 0;
    perf::g_parts.clear();
    perf::g_last = perf::Clock::now();
    perf::g_active = true;
    perf::g_paused = perf::g_savePaused || perf::g_menuPaused;
    if (perf::g_paused) perf::g_pauseAt = perf::g_last;
}

void PerfMark(std::monostate, RE::BSFixedString a_part) {
    std::scoped_lock lock(perf::g_mutex);
    if (!perf::g_active) return;
    const auto now = perf::Clock::now();
    if (perf::g_paused && now > perf::g_pauseAt) {
        perf::g_last += now - perf::g_pauseAt;
        perf::g_pauseAt = now;
    }
    const double ms = std::max(0.0, std::chrono::duration<double, std::milli>(now - perf::g_last).count());
    perf::g_last = now;
    perf::g_parts.emplace_back(a_part.c_str(), ms);
}

void PerfEnd(std::monostate) {
    std::uint64_t ns = 0, holds = 0;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock simLock(rt.Mutex());
        rt.Mutex().takeStats(ns, holds);
    }
    std::scoped_lock lock(perf::g_mutex);
    if (!perf::g_active) return;
    perf::g_active = false;
    perf::g_paused = perf::g_savePaused || perf::g_menuPaused;
    double total = 0.0;
    for (const auto& p : perf::g_parts) total += p.second;
    perf::g_lockNs += ns;
    perf::g_holds += holds;
    if (total >= perf::kSlowTickMs) {
        auto parts = perf::g_parts;
        std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::string line = "Perf: slow tick " + perf::Ms(total) + " ms:";
        for (std::size_t i = 0; i < parts.size() && i < 4; ++i) line += " " + parts[i].first + " " + perf::Ms(parts[i].second);
        Log(line);
    }
    for (const auto& p : perf::g_parts) {
        auto& s = perf::g_window[p.first];
        s.sum += p.second;
        s.max = std::max(s.max, p.second);
    }
    perf::g_tickSum += total;
    perf::g_tickMax = std::max(perf::g_tickMax, total);
    if (++perf::g_ticks < perf::kPerfWindow) return;
    std::vector<std::pair<std::string, perf::Stat>> parts(perf::g_window.begin(), perf::g_window.end());
    std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.second.sum > b.second.sum; });
    std::string line = "Perf (" + std::to_string(perf::g_ticks) + " ticks): tick avg " +
                       perf::Ms(perf::g_tickSum / perf::g_ticks) + " ms, max " + perf::Ms(perf::g_tickMax) +
                       " ms; DLL held the simulation " + perf::Ms(static_cast<double>(perf::g_lockNs) / 1e6) +
                       " ms in " + std::to_string(perf::g_holds) + " calls; slowest:";
    for (std::size_t i = 0; i < parts.size() && i < 4; ++i)
        line += " " + parts[i].first + " " + perf::Ms(parts[i].second.sum / perf::g_ticks) + "/" +
                perf::Ms(parts[i].second.max);
    Log(line);
    perf::g_window.clear();
    perf::g_tickSum = perf::g_tickMax = 0.0;
    perf::g_ticks = 0;
    perf::g_lockNs = perf::g_holds = 0;
}

// ------------------------------------------------------------- war / mod gates

float Manpower(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().manpower()) : 0.0f;
}

RE::BSFixedString WarReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("sectors", warReport(rt.Sim())) : "Uplink dead. Blame the Pentagon.";
}

std::int32_t LairCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    for (NodeIndex i = 0; i < rt.Graph().nodeCount(); ++i) n += rt.Graph().node(i).kind == NodeKind::Lair;
    return n;
}

RE::BSFixedString LairAt(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    for (NodeIndex i = 0; i < rt.Graph().nodeCount(); ++i) {
        if (rt.Graph().node(i).kind != NodeKind::Lair) continue;
        if (n++ == a_index) return rt.Graph().node(i).id.c_str();
    }
    return "";
}

void NoteMod(std::monostate, RE::BSFixedString a_name) {
    Log(std::string("Compatibility: found ") + a_name.c_str());
}

std::vector<std::string> ModGates(const LogisticsSim& sim) {
    std::vector<std::string> out;
    for (const auto& z : sim.threat().zones())
        if (!z.skipWith.empty() && std::find(out.begin(), out.end(), z.skipWith) == out.end()) out.push_back(z.skipWith);
    for (const auto& s : sim.sites()) {
        if (!s.skipWith.empty() && std::find(out.begin(), out.end(), s.skipWith) == out.end()) out.push_back(s.skipWith);
        if (!s.needs.empty() && std::find(out.begin(), out.end(), s.needs) == out.end()) out.push_back(s.needs);
    }
    return out;
}

std::int32_t ModGateCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto n = rt.Loaded() ? static_cast<std::int32_t>(ModGates(rt.Sim()).size()) : 0;
    Log("Mod gates: " + std::to_string(n) + " (zones " +
        std::to_string(rt.Loaded() ? rt.Sim().threat().zones().size() : 0) + ")");
    return n;
}

RE::BSFixedString ModGateFile(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto gates = ModGates(rt.Sim());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= gates.size()) return "";
    std::string file;
    std::uint32_t id = 0;
    if (!ParseFormString(gates[static_cast<std::size_t>(a_index)], file, id)) {
        const auto& g = gates[static_cast<std::size_t>(a_index)];
        return g.substr(0, g.find('|')).c_str();
    }
    return file.c_str();
}

std::int32_t ModGateID(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto gates = ModGates(rt.Sim());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= gates.size()) return 0;
    return ExtractFormIdFromString(gates[static_cast<std::size_t>(a_index)]);
}

void SetModGate(std::monostate, std::int32_t a_index, bool a_present) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    const auto gates = ModGates(rt.Sim());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= gates.size()) return;
    const auto& gate = gates[static_cast<std::size_t>(a_index)];
    rt.Sim().setModPresent(gate, a_present);
    InvalidateMapCaches();
    std::string left;
    for (const auto& z : rt.Sim().threat().zones())
        if (z.skipWith == gate) left += " " + z.id;
    Log("Mod gate " + gate + (a_present ? ": found, left out:" : ": not found, kept:") + (left.empty() ? " none" : left));
}

// ------------------------------------------------------------- events

std::int32_t EventCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<std::int32_t>(rt.Pending().size());
}

namespace {
std::string Num(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

const char* KindWord(BattleKind k) {
    static const char* w[] = {"sector defense", "assault", "raid", "post defense", "spoiling attack",
                              "settlement defense", "liberation", "uprising", "post assault", "feint"};
    const auto i = static_cast<std::size_t>(k);
    return i < std::size(w) ? w[i] : "?";
}

const char* OutcomeWord(BattleOutcome o) {
    static const char* w[] = {"ongoing", "won", "lost", "routed", "withdrew"};
    const auto i = static_cast<std::size_t>(o);
    return i < std::size(w) ? w[i] : "?";
}

// One line in DPLC.log for each war event the faction doctrines drive (2026-11-22), so a
// play test shows whether they work: who attacked, with what plan, seen or not, who
// gave up or fell back, relief, feints, encirclement, agents. Convoy deliveries, the
// round-by-round reports and the like are left out.
void LogWarEvent(const LogisticsSim& sim, const SimEvent& e) {
    const auto zoneName = [&](int z) { return z >= 0 ? sim.zoneName(z) : std::string("-"); };
    const auto nodeName = [&](NodeIndex n) {
        return n != kInvalidNode && n < sim.graph().nodeCount() ? sim.graph().node(n).name : std::string("-");
    };
    const std::string note = e.note.empty() ? std::string() : " | " + e.note;
    std::string line;
    switch (e.type) {
        case EventType::AmbushStarted: {
            line = "Ambush: convoy #" + std::to_string(e.caravan) + " by " + e.faction + ", holds " + Num(e.holdHours) +
                   " h, win " + std::to_string(static_cast<int>(e.winChance * 100.0)) + "%" + (e.march ? " (army)" : "");
            // who guards it (seen 2026-11-22: six raided at 2-4%: no escort?)
            if (const Caravan* c = sim.caravan(e.caravan))
                line += ", escort " + std::to_string(static_cast<int>(c->escortTroops)) + " men" +
                        (c->escortSynths >= 1.0 ? " + " + std::to_string(static_cast<int>(c->escortSynths)) + " synths" : "") +
                        ", " + std::to_string(c->carrierCount) + " carriers, power " + Num(c->escortPower) + " vs " +
                        Num(c->attackPower);
            break;
        }
        case EventType::AmbushRepelled:
            line = "Ambush beaten off: convoy #" + std::to_string(e.caravan);
            break;
        case EventType::Raided:
            line = "Convoy #" + std::to_string(e.caravan) + " raided by " + e.faction + (e.flag ? " (escort routed)" : "");
            break;
        case EventType::ZoneTaken:
            line = "Sector taken: " + zoneName(e.zone) + " from " + e.faction + (e.flag ? ", routed" : ", they fall back");
            break;
        case EventType::ZoneAttacked:
            line = "Counterattack: " + e.faction + " on " + zoneName(e.zone) + " in " + Num(e.holdHours) + " h, win " +
                   std::to_string(static_cast<int>(e.winChance * 100.0)) + "%" + (e.flag ? ", seen late" : ", seen") + note;
            break;
        case EventType::ZoneHeld:
            line = "Sector held: " + zoneName(e.zone) + " against " + e.faction;
            break;
        case EventType::ZoneLost:
            line = "Sector lost: " + zoneName(e.zone) + " to " + e.faction + (e.flag ? " (withdrawn)" : "");
            break;
        case EventType::SettlementAttacked:
            line = "Settlement attack: " + e.faction + " on " + nodeName(e.node) + " in " + Num(e.holdHours) + " h, win " +
                   std::to_string(static_cast<int>(e.winChance * 100.0)) + "%" + (e.flag ? ", seen late" : ", seen") + note;
            break;
        case EventType::SettlementHeld:
            line = "Settlement held: " + nodeName(e.node) + " against " + e.faction;
            break;
        case EventType::SettlementOccupied:
            line = "Settlement occupied: " + nodeName(e.node) + " by " + e.faction + (e.flag ? " (withdrawn)" : "");
            break;
        case EventType::SettlementLiberated:
            line = "Settlement liberated: " + nodeName(e.node);
            break;
        case EventType::SettlementUprising:
        case EventType::UprisingCrushed:
            line = std::string(e.type == EventType::SettlementUprising ? "Uprising: " : "Uprising crushed: ") +
                   nodeName(e.node) + " against " + e.faction;
            break;
        case EventType::BattleStarted:
            if (const Battle* b = sim.battle(e.battle)) {
                line = "Battle #" + std::to_string(b->id) + " " + KindWord(b->kind) + " vs " + b->faction + " at " +
                       (b->node != kInvalidNode ? nodeName(b->node) : zoneName(b->zone)) + ": " + Num(b->minutemen) +
                       " ours, " + Num(b->enemy) + " theirs, our plan " + planName(b->plan) +
                       (b->kind == BattleKind::ZoneDefense || b->kind == BattleKind::CheckpointDefense ||
                                b->kind == BattleKind::SettlementDefense
                            ? std::string(", we defend: ") + ourDefenseName(static_cast<DefensePlan>(std::min<int>(b->ourDefense, 5))) +
                                  ", their plan " + enemyPlanName(static_cast<EnemyPlan>(std::min<int>(b->enemyPlan, 4)))
                            : std::string(", they mean ") + defensePlanName(static_cast<DefensePlan>(std::min<int>(b->enemyPlan, 5)))) +
                       (b->enemyKnown ? " (known)" : "") + ", plan x" + Num(b->planFactor) +
                       (b->note.empty() ? std::string() : " | " + b->note);
            }
            break;
        case EventType::BattleEnded:
            line = "Battle #" + std::to_string(e.battle) + " " + KindWord(e.battleKind) + " vs " + e.faction + ": " +
                   OutcomeWord(e.outcome) + ", " + Num(e.ours) + " of ours left" + note;
            break;
        case EventType::EnemyPostBuilt:
            line = "Enemy post: " + e.faction + " at " + nodeName(e.node) + (e.flag ? " (forward, war tight)" : "");
            break;
        case EventType::EnemyPostGone:
            line = "Enemy post gone: " + nodeName(e.node) + (e.flag ? " (blown up)" : " (abandoned)");
            break;
        case EventType::CheckpointCaptured:
            line = "Post captured: " + nodeName(e.node) + " from " + e.faction;
            break;
        case EventType::CheckpointLost:
            line = "Post lost: " + nodeName(e.node) + (e.flag ? " taken by " + e.faction : " overrun");
            break;
        case EventType::DiversionDrawn:
            line = "Feint drew " + e.faction + " to " + zoneName(e.zone) + " for " + Num(e.holdHours) + " h";
            break;
        case EventType::EnemyRelief: {
            const auto fromLabel = [&]() -> std::string {
                if (e.zone >= 0) return sim.zoneName(e.zone);
                if (e.zone == -2) return "The Prydwen";
                if (e.zone == -3) return "The Institute";
                if (e.node != kInvalidNode) return nodeName(e.node);
                return "nearby forces";
            };
            if (e.battle == 0) {
                if (e.holdHours > 0.0) {
                    line = "Enemy relief seen: " + Num(e.ours) + " " + e.faction + " from " + fromLabel() +
                           " in " + Num(e.holdHours) + " h" + note;
                } else if (!e.note.empty()) {
                    line = "Enemy relief: " + e.note;
                } else {
                    line = "Enemy relief: " + Num(e.ours) + " " + e.faction + " from " + fromLabel();
                }
            } else if (e.flag) {
                line = "Enemy relief arrived: " + Num(e.ours) + " " + e.faction + " from " + fromLabel() +
                       " to battle #" + std::to_string(e.battle) + note;
            } else if (e.holdHours > 0.0) {
                line = "Enemy relief seen: " + Num(e.ours) + " " + e.faction + " from " + fromLabel() +
                       " to battle #" + std::to_string(e.battle) + " in " + Num(e.holdHours) + " h" + note;
            } else if (!e.note.empty()) {
                line = "Enemy relief (battle #" + std::to_string(e.battle) + "): " + e.note;
            } else {
                line = "Enemy relief: " + Num(e.ours) + " " + e.faction + " from " + fromLabel() +
                       " to battle #" + std::to_string(e.battle);
            }
            break;
        }
        case EventType::FeintRevealed:
            line = "Enemy feint revealed" + note;
            break;
        case EventType::Encirclement:
            line = "Encirclement: " + zoneName(e.zone) + note;
            break;
        case EventType::SiteTaken:
            line = "Place taken" + note;
            break;
        case EventType::SpyReport:
            line = std::string("Agent report (") + (e.flag ? "done" : "failed") + ")" + note;
            break;
        case EventType::SpyCaught:
            line = "Agent caught: " + e.note + " at " + zoneName(e.zone);
            break;
        case EventType::EnemySpyCaught:
            line = "Enemy spy caught" + note;
            break;
        case EventType::FrontOrder:
            line = "Front commander sends an army" + note;
            break;
        case EventType::LeaderFound:
            line = "Leader found: " + zoneName(e.zone) + " (" + e.faction + ")";
            break;
        case EventType::OurRelief:
            line = std::string("Our relief ") + (e.flag ? "arrived" : "failed or came back") + ": " + Num(e.ours) + " men" +
                   note;
            break;
        case EventType::EnemyRegroup:
            line = "Regroup: " + e.faction + note;
            break;
        case EventType::PostManned:
            line = "Post manned: " + nodeName(e.node) + ", " + std::to_string(static_cast<int>(std::lround(e.ours))) + " men";
            break;
        case EventType::PostRetaken:
            line = "Post retaken: " + nodeName(e.node) + " by " + e.faction +
                   (e.ours > 0.0 ? ", our " + std::to_string(static_cast<int>(std::lround(e.ours))) + " men turn back" : "");
            break;
        case EventType::Restored: {
            const Site* s = sim.site(e.note);
            line = std::string("Restored: ") + restoreKindName(e.round) + " " + Num(e.ours) + "/" + Num(e.holdHours) + " at " +
                   (s ? s->name : e.note);
            break;
        }
        case EventType::MaterialsArrived: {
            const Site* s = sim.site(e.note);
            line = "Materials arrived: " + Num(e.ours) + " at " + (s ? s->name : e.note) +
                   (e.flag ? " (sent by C.H.A.S.E.)" : " (a convoy of his)");
            break;
        }
        case EventType::GarrisonMoved:
            line = "Garrison: " + Num(std::fabs(e.ours)) + " men " + (e.ours > 0.0 ? "into " : "out of ") +
                   zoneName(e.zone) + ", now " + Num(e.holdHours) + " (" + e.note + ")";
            break;
        case EventType::TollPaid: {
            const std::string who = e.faction.empty() ? std::string("They") : std::string(1, static_cast<char>(std::toupper(
                                                                                     static_cast<unsigned char>(e.faction[0])))) + e.faction.substr(1);
            const bool search = e.note == "search";
            line = std::string(search ? "Search: " : "Toll: ") + "convoy #" + std::to_string(e.caravan) + " at " +
                   nodeName(e.node) + ", " + e.faction +
                   (e.flag ? " let it through (escort too strong)" : " took " + Num(e.ours) + " lbs");
            if (e.round == 1) {  // a convoy the player sent: he is told, once per post
                std::string told = e.flag   ? who + " at " + nodeName(e.node) + " let convoy #" + std::to_string(e.caravan) +
                                                " through: its escort was too strong."
                                   : search ? who + " at " + nodeName(e.node) + " searched convoy #" +
                                                std::to_string(e.caravan) + " and took weapons."
                                            : who + " at " + nodeName(e.node) + " took a toll from convoy #" +
                                                std::to_string(e.caravan) + ".";
                if (const auto* tasks = F4SE::GetTaskInterface())
                    tasks->AddTask([told = std::move(told)]() { RE::SendHUDMessage::ShowHUDMessage(told.c_str(), nullptr, true, false); });
            }
            break;
        }
        default:
            return;
    }
    if (!line.empty()) Log("War: " + line);
}
}  // namespace

void ClearEvents(std::monostate, std::int32_t a_count) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    auto& pending = rt.Pending();
    const auto n = std::min<std::size_t>(pending.size(), static_cast<std::size_t>(std::max(0, a_count)));
    if (rt.Loaded())
        for (std::size_t i = 0; i < n; ++i) LogWarEvent(rt.Sim(), pending[i]);
    pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(n));
}

std::int32_t EventType_(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->type) : -1;
}

std::int32_t EventCaravan(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->caravan) : 0;
}

std::int32_t EventZone(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->zone : -1;
}

bool EventFlag(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e && e->flag;
}

float EventHoldHours(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<float>(e->holdHours) : 0.0f;
}

std::int32_t EventBattle(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->battle) : 0;
}

float EventOurs(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<float>(e->ours) : 0.0f;
}

std::int32_t EventBattleKind(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->battleKind) : 0;
}

std::int32_t EventOutcome(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->outcome) : 0;
}

std::int32_t EventRound(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->round : 0;
}

RE::BSFixedString EventNote(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->note.c_str() : "";
}

std::vector<float> EventBattleNumbers(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    if (!e) return {};
    return {static_cast<float>(e->ours), static_cast<float>(e->enemyEstimate), static_cast<float>(e->morale)};
}

float EventWinChance(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<float>(e->winChance) : 0.0f;
}

std::vector<float> EventPosition(std::monostate, std::int32_t i) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* e = EventAt(i);
    if (!e) return {};
    double z = 0.0;
    if (e->node != kInvalidNode && e->node < rt.Graph().nodeCount()) z = rt.Graph().node(e->node).z;
    return {static_cast<float>(e->pos.x), static_cast<float>(e->pos.y),
            static_cast<float>(e->roadHeight.value_or(z)), e->roadHeight ? 1.0f : 0.0f};
}

RE::BSFixedString EventNodeId(std::monostate, std::int32_t i) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* e = EventAt(i);
    if (!e || e->node == kInvalidNode || e->node >= rt.Graph().nodeCount()) return "";
    return rt.Graph().node(e->node).id.c_str();
}

RE::BSFixedString EventFaction(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->faction.c_str() : "";
}

RE::BSFixedString EventMessage(std::monostate, std::int32_t i) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* e = EventAt(i);
    if (!e) return "";
    if (e->type == EventType::AmbushStarted) return sosMessage(*e, rt.Graph(), &rt.Sim()).c_str();
    return "";
}

std::vector<std::int32_t> EventItemIDs(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* e = EventAt(i))
        for (const auto& s : e->cargo.stacks()) out.push_back(static_cast<std::int32_t>(s.item));
    return out;
}

std::vector<std::int32_t> EventCounts(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* e = EventAt(i))
        for (const auto& s : e->cargo.stacks()) out.push_back(static_cast<std::int32_t>(s.count));
    return out;
}

// ------------------------------------------------------------- terminal

RE::BSFixedString ThreatReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("threat", threatReport(rt.Sim(), rt.Graph(), 6)) : "Uplink dead. Blame the Pentagon.";
}

RE::BSFixedString ConvoyReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("convoys", convoyReport(rt.Sim(), rt.Graph())) : "Uplink dead. Blame the Pentagon.";
}

RE::BSFixedString StatsReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("stats", statsReport(rt.Sim())) : "Uplink dead. Blame the Pentagon.";
}

RE::BSFixedString ChokepointReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("checkpoints", chokepointReport(rt.Sim(), rt.Graph())) : "Uplink dead. Blame the Pentagon.";
}

}  // namespace

void PerfPause() {
    std::scoped_lock lock(perf::g_mutex);
    perf::g_savePaused = true;
    perf::UpdatePausedLocked();
}

void PerfResume() {
    std::scoped_lock lock(perf::g_mutex);
    perf::g_savePaused = false;
    perf::UpdatePausedLocked();
}

void PerfSetMenuPaused(bool a_paused) {
    std::scoped_lock lock(perf::g_mutex);
    perf::g_menuPaused = a_paused;
    perf::UpdatePausedLocked();
}

void PerfReset() {
    std::scoped_lock lock(perf::g_mutex);
    perf::g_parts.clear();
    perf::g_active = false;
    perf::g_paused = false;
    perf::g_savePaused = false;
    const auto* ui = RE::UI::GetSingleton();
    perf::g_menuPaused = ui && ui->menuMode > 0;
}

bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm) {
    if (!a_vm) return false;
    BindPlaceKnowledge(*a_vm);
    BindOtherWar(*a_vm);
    Runtime::Get().SetCacheClearCallback(&ClearPapyrusCaches);

#define BIND(name) a_vm->BindNativeMethod(kScript, #name, name, true)
#define BIND_MAIN(name) a_vm->BindNativeMethod(kScript, #name, name, false)
    BIND(Initialize);
    BIND(ReloadData);
    BIND(Advance);
    BIND_MAIN(Dispatch);
    BIND_MAIN(GearPower);
    BIND(EscortPower);
    BIND(EscortMorale);
    BIND(RecruitBonus);
    BIND(SetSynthProduction);
    BIND(SetFactionStanding);
    BIND(SetArtillery);
    BIND(Synths);
    BIND(CancelConvoy);
    BIND(PlayerEngaged);
    BIND(ResolveByPlayer);
    BIND(SetSOSDistance);
    BIND(PerfStart);
    BIND(PerfMark);
    BIND(PerfEnd);
    BIND(Manpower);
    BIND(WarReport);
    BIND(LairCount);
    BIND(LairAt);
    BIND(NoteMod);
    BIND(ModGateCount);
    BIND(ModGateFile);
    BIND(ModGateID);
    BIND(SetModGate);
    BIND(EventCount);
    BIND(ClearEvents);
    a_vm->BindNativeMethod(kScript, "EventType", EventType_, true);
    BIND(EventCaravan);
    BIND(EventZone);
    BIND(EventFlag);
    BIND(EventHoldHours);
    BIND(EventBattle);
    BIND(EventOurs);
    BIND(EventBattleKind);
    BIND(EventOutcome);
    BIND(EventRound);
    BIND(EventNote);
    BIND(EventBattleNumbers);
    BIND(EventWinChance);
    BIND(EventPosition);
    BIND(EventNodeId);
    BIND(EventFaction);
    BIND(EventMessage);
    BIND(EventItemIDs);
    BIND(EventCounts);
    BIND(ThreatReport);
    BIND(ConvoyReport);
    BIND(StatsReport);
    BIND(ChokepointReport);
#undef BIND_MAIN
#undef BIND

    RegisterPapyrusWorld(a_vm);
    RegisterPapyrusMap(a_vm);
    RegisterPapyrusWar(a_vm);
    return true;
}

}  // namespace dplc::plugin
