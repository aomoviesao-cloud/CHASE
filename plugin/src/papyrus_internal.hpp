#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "F4SE/F4SE.h"
#include "RE/Fallout.h"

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

// Implemented in papyrus.cpp; registered as Runtime::SetCacheClearCallback(&ClearPapyrusCaches)
void ClearPapyrusCaches();

// Module native registration functions called by RegisterPapyrus
void RegisterPapyrusWorld(RE::BSScript::IVirtualMachine* a_vm);
void RegisterPapyrusMap(RE::BSScript::IVirtualMachine* a_vm);
void RegisterPapyrusWar(RE::BSScript::IVirtualMachine* a_vm);

}  // namespace dplc::plugin
