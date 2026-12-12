// Natives of DPLC:OtherWar: what another mod's war says, read by DPLC:SS2Link and told to the
// simulation (core other_wars.cpp). A script of its own: DPLC:Plugin is near the most functions
// one script may have.
#include "other_war.hpp"

#include "papyrus_internal.hpp"
#include "runtime.hpp"

#include <algorithm>
#include <format>

namespace dplc::plugin {
namespace {

constexpr const char* kOtherWarScript = "DPLC:OtherWar";

std::size_t lastLand = static_cast<std::size_t>(-1);
std::size_t lastFights = static_cast<std::size_t>(-1);
bool lastRaids = false;

// Runtime form ids of Locations -> "Plugin.esm|0x000317EA", as the data files write them.
std::vector<std::string> LocationKeys(const std::vector<std::int32_t>& ids) {
    std::vector<std::string> out;
    for (const auto id : ids) {
        auto* form = id != 0 ? RE::TESForm::GetFormByID(static_cast<RE::TESFormID>(id)) : nullptr;
        if (!form || !form->As<RE::BGSLocation>()) continue;
        const auto* file = form->GetFile(0);
        if (!file) continue;
        out.push_back(std::format("{}|0x{:08X}", file->filename, form->GetLocalFormID()));
    }
    return out;
}

std::int32_t GuestCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().guestBases().size()) : 0;
}

void SetCampDefenses(std::monostate, std::vector<float> positions, bool unresolved) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    std::vector<Vec2> centers;
    for (std::size_t i = 1; i < positions.size(); i += 2) centers.push_back({positions[i - 1], positions[i]});
    rt.Sim().campDefenses(centers, unresolved);
}

RE::BSFixedString OverrunCamp(std::monostate, float x, float y, float radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto* camp = rt.Sim().occupiedCampNear({x, y}, radius);
    return camp && !rt.Sim().campBusy(*camp) ? camp->id.c_str() : "";
}

std::int32_t CampGuards(std::monostate, RE::BSFixedString id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* camp = rt.Loaded() ? rt.Sim().campById(id.c_str()) : nullptr;
    return camp && camp->lost() ? static_cast<std::int32_t>(camp->guards) : 0;
}

bool RetakeCamp(std::monostate, RE::BSFixedString id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().retakeCamp(id.c_str())) return false;
    InvalidateMapCaches();
    Log("Waystation recovered: " + std::string(id.c_str()));
    return true;
}

bool HasWord(std::monostate, RE::BSFixedString list, RE::BSFixedString word) {
    const std::string key = std::string("|") + word.c_str() + "|";
    return std::string(list.c_str()).find(key) != std::string::npos;
}

std::vector<std::int32_t> GuestMarkers(std::monostate, std::int32_t base) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || base < 0 || static_cast<std::size_t>(base) >= rt.Sim().guestBases().size()) return {};
    const auto& ids = rt.Sim().guestBases()[static_cast<std::size_t>(base)].enable;
    return {ids.begin(), ids.end()};
}

RE::BSFixedString GuestPlugin(std::monostate, std::int32_t base) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || base < 0 || static_cast<std::size_t>(base) >= rt.Sim().guestBases().size()) return "";
    return rt.Sim().guestBases()[static_cast<std::size_t>(base)].plugin.c_str();
}

void SetGuest(std::monostate, std::int32_t base, bool there) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || base < 0 || static_cast<std::size_t>(base) >= rt.Sim().guestBases().size()) return;
    const auto& guest = rt.Sim().guestBases()[static_cast<std::size_t>(base)];
    const bool before = guest.active;
    rt.Sim().setGuestActive(static_cast<std::size_t>(base), there);
    if (guest.active == before) return;
    InvalidateMapCaches();
    Log("Other war: " + guest.people + (guest.active ? " live at " : " left ") + guest.site);
}

void SetLand(std::monostate, std::vector<std::int32_t> locations) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    const auto keys = LocationKeys(locations);
    const auto held = [&] {
        const auto& zones = rt.Sim().threat().zones();
        return std::count_if(zones.begin(), zones.end(), [](const auto& z) { return z.heldElsewhere; });
    };
    const auto before = held();
    rt.Sim().setOtherWarLand(keys);
    const auto after = held();
    if (before != after) InvalidateMapCaches();
    if (before != after || lastLand != keys.size())
        Log("Other war: " + std::to_string(keys.size()) + " places held there, " + std::to_string(after) + " of our sectors");
    lastLand = keys.size();
}

void SetFights(std::monostate, std::vector<std::int32_t> locations, bool raids) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    const auto keys = LocationKeys(locations);
    rt.Sim().setOtherWarFights(keys);
    rt.Sim().setOtherWarRaids(raids);
    if (lastFights != keys.size() || lastRaids != raids)
        Log("Other war: fights at " + std::to_string(keys.size()) + " places, its raids " + (raids ? "run" : "do not run"));
    lastFights = keys.size();
    lastRaids = raids;
}

}  // namespace

bool BindOtherWar(RE::BSScript::IVirtualMachine& vm) {
#define BIND(name) vm.BindNativeMethod(kOtherWarScript, #name, name, true)
    BIND(SetCampDefenses);
    BIND(OverrunCamp);
    BIND(CampGuards);
    BIND(RetakeCamp);
    BIND(HasWord);
    BIND(GuestCount);
    BIND(GuestMarkers);
    BIND(GuestPlugin);
    BIND(SetGuest);
    BIND(SetLand);
    BIND(SetFights);
#undef BIND
    return true;
}

}  // namespace dplc::plugin
