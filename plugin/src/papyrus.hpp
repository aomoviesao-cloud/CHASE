#pragma once

namespace RE::BSScript {
class IVirtualMachine;
}

namespace dplc::plugin {
// Binds every native function of the DPLC:Plugin script.
bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm);

void ResetCheckpointPayment();

// Registers the native TESDeathEvent, TESLocationClearedEvent, and TESHitEvent sinks.
void RegisterDeathEventSink();

// Registers native Workshop item and Castle arsenal container sinks.
void RegisterWorldEventSinks();

// Tick telemetry pause/reset around game save/load freezes and pause menus so wall-clock stops
// do not inflate the phase that happened to be running when the VM froze.
void PerfPause();
void PerfResume();
void PerfSetMenuPaused(bool a_paused);
void PerfReset();

// The game's sleep / wait menu opened or closed (main.cpp's menu sink): while it is open the
// war is moved on with the clock each frame, and an attack that reaches the place where the
// player is wakes him (the menu is closed). papyrus_war.cpp.
void OnSleepWaitMenu(bool a_opening);
}  // namespace dplc::plugin
