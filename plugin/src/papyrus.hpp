#pragma once

namespace RE::BSScript {
class IVirtualMachine;
}

namespace dplc::plugin {
// Binds every native function of the DPLC:Plugin script.
bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm);
}  // namespace dplc::plugin
