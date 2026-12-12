#pragma once

// Whether an address-library id lands in the game's code. A wrong id in an address table points
// at data (2026-12-12, Old-Gen 1.10.163: TESLocationClearedEvent::GetEventSource resolved to the
// string "difficultyUpdate" and calling it crashed the game while a new game started). Calls that
// are not needed to play (event sinks) are made only when their address is executable.

#include <cstdint>
#include <string>

#include "papyrus_internal.hpp"

namespace dplc::plugin {

// gamecode.cpp (it needs Windows.h, kept out of the other sources)
bool IsGameCode(std::uintptr_t a_address);
bool IsGameData(std::uintptr_t a_address, std::size_t a_size);

// a_id: an RE::ID entry; false (and logged by a_what) when it is not code here
template <class Id>
bool IdIsGameCode(const Id& a_id, const char* a_what) {
    const REL::Relocation<std::uintptr_t> where{ a_id };
    if (IsGameCode(where.address())) return true;
    Log(std::string("Skipped on this game version (its address is not code): ") + a_what);
    return false;
}

}  // namespace dplc::plugin
