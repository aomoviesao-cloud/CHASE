#include "gamecode.hpp"

#include <Windows.h>

namespace dplc::plugin {

bool IsGameCode(std::uintptr_t a_address) {
    if (a_address == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(a_address), &mbi, sizeof(mbi)) == 0) return false;
    constexpr DWORD kExecutable = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return mbi.State == MEM_COMMIT && (mbi.Protect & kExecutable) != 0;
}

bool IsGameData(std::uintptr_t address, std::size_t bytes) {
    MEMORY_BASIC_INFORMATION info{};
    if (!address || !VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info))) return false;
    const auto base = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
    const auto image = GetModuleHandleW(nullptr);
    constexpr DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY;
    return info.AllocationBase == image && info.State == MEM_COMMIT && !(info.Protect & PAGE_GUARD) &&
           (info.Protect & readable) != 0 && bytes <= info.RegionSize - (address - base);
}

}  // namespace dplc::plugin
