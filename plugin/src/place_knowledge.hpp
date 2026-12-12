#pragma once

#include <string>

namespace RE::BSScript { class IVirtualMachine; }

namespace dplc::plugin {

void LoadPlaceMentions(const std::string& text);
void StartPlaceProbe();
bool BindPlaceKnowledge(RE::BSScript::IVirtualMachine& vm);

}  // namespace dplc::plugin
