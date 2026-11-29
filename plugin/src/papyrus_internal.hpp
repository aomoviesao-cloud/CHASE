#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "F4SE/F4SE.h"
#include "RE/Fallout.h"

// CommonLibF4's BSScript::UnpackVariable<detail::array> dereferences get<Array>(a_var)->elements
// without checking for null. In Fallout 4 Papyrus, an uninitialized or None array (such as an
// empty container's GetInventoryItems()) has type kArray with a null Array pointer, causing an
// access violation at offset 0x18. Guard all vector parameter types used by DPLC natives here.
namespace RE::BSScript {

template <class Elem>
inline std::vector<Elem> SafeUnpackVector(const Variable& a_var) {
    std::vector<Elem> out;
    if (!a_var.is<Array>()) return out;
    const auto in = get<Array>(a_var);
    if (!in) return out;
    out.reserve(in->elements.size());
    for (const auto& var : in->elements) {
        out.push_back(detail::UnpackVariable<Elem>(var));
    }
    return out;
}

template <>
inline std::vector<RE::TESForm*> UnpackVariable<std::vector<RE::TESForm*>>(const Variable& a_var) {
    return SafeUnpackVector<RE::TESForm*>(a_var);
}
template <>
inline std::vector<RE::Actor*> UnpackVariable<std::vector<RE::Actor*>>(const Variable& a_var) {
    return SafeUnpackVector<RE::Actor*>(a_var);
}
template <>
inline std::vector<RE::TESObjectREFR*> UnpackVariable<std::vector<RE::TESObjectREFR*>>(const Variable& a_var) {
    return SafeUnpackVector<RE::TESObjectREFR*>(a_var);
}
template <>
inline std::vector<std::int32_t> UnpackVariable<std::vector<std::int32_t>>(const Variable& a_var) {
    return SafeUnpackVector<std::int32_t>(a_var);
}
template <>
inline std::vector<float> UnpackVariable<std::vector<float>>(const Variable& a_var) {
    return SafeUnpackVector<float>(a_var);
}
template <>
inline std::vector<RE::BSFixedString> UnpackVariable<std::vector<RE::BSFixedString>>(const Variable& a_var) {
    return SafeUnpackVector<RE::BSFixedString>(a_var);
}

}  // namespace RE::BSScript

#include "dplc/placement.hpp"
#include "dplc/report.hpp"
#include "dplc/sim.hpp"
#include "runtime.hpp"

namespace dplc::plugin {

inline constexpr std::string_view kScript = "DPLC:Plugin";

// Shared helpers defined in papyrus.cpp
bool ParseFormString(const std::string& s, std::string& file, std::uint32_t& id);
RE::TESForm* ResolveFormString(const std::string& s);
std::int32_t ExtractFormIdFromString(const std::string& s);
CargoCategory CategoryOf(RE::TESForm* form);
float WeightOf(RE::TESForm* form);
const SimEvent* EventAt(std::int32_t i);
std::string Num(double v);
std::string Dec(double v);
std::string Title(std::string s);
const char* BattleKindName(BattleKind k);
std::string OneDecimal(double v);

// Shared transient caches (guarded by Runtime::Get().Mutex(), cleared on Load/Revert/LoadData)
extern std::unordered_map<std::int32_t, std::pair<double, double>> g_lost3D;
extern std::vector<std::int8_t> g_siteSeen;

// Implemented in papyrus_map.cpp; clears/invalidates map caches and exposes faction-masking helper
std::string MapSide(const LogisticsSim& sim, const std::string& faction);
void InvalidateMapCaches();
void ClearSupplyRunsWaiting();  // on a load / new game
void ClearFootholdsRead();      // on a load / new game
void ClearWarTransientCaches(); // on a load / new game
void SyncLyingLowFlag(const LogisticsSim& a_sim);

// Implemented in papyrus_world.cpp: the sector whose own Location (or its lair's) a_here is,
// -1 none; under Runtime::Get().Mutex().
int ZoneOfLocation(const LogisticsSim& a_sim, const RoadGraph& a_graph, const RE::BGSLocation* a_here);

// Implemented in papyrus.cpp; registered as Runtime::SetCacheClearCallback(&ClearPapyrusCaches)
void ClearPapyrusCaches();

// Module native registration functions called by RegisterPapyrus
void RegisterPapyrusWorld(RE::BSScript::IVirtualMachine* a_vm);
void RegisterPapyrusMap(RE::BSScript::IVirtualMachine* a_vm);
void RegisterPapyrusWar(RE::BSScript::IVirtualMachine* a_vm);

}  // namespace dplc::plugin
