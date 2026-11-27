#pragma once

namespace RE::BSScript {
class IVirtualMachine;
}

namespace dplc::plugin {
// Binds every native function of the DPLC:Plugin script.
bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm);

// Registers the native TESDeathEvent sink that tracks 3D kills and losses for named soldiers.
void RegisterDeathEventSink();

// Tick telemetry pause/reset around game save/load freezes and pause menus so wall-clock stops
// do not inflate the phase that happened to be running when the VM froze.
void PerfPause();
void PerfResume();
void PerfSetMenuPaused(bool a_paused);
void PerfReset();
}  // namespace dplc::plugin
