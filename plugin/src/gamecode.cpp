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

}  // namespace dplc::plugin
