// A small crash note: when the game dies on an unhandled exception, DPLC.log gets
// the faulting module and offset and the module addresses found on the stack, so a
// crash can be placed (DPLC.dll or the game) without a separate crash logger.
// The previous filter (the game's, another plugin's) still runs afterwards.

#ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#    define NOMINMAX
#endif
#include <Windows.h>

#include <cstdio>
#include <string>

#include "runtime.hpp"

namespace dplc::plugin {
namespace {

LPTOP_LEVEL_EXCEPTION_FILTER g_previous = nullptr;

// "Module.dll+0x1234", or empty if the address is not inside a loaded module.
std::string Where(std::uintptr_t a_addr) {
    HMODULE mod = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(a_addr), &mod) ||
        !mod)
        return {};
    char path[MAX_PATH] = {};
    if (!GetModuleFileNameA(mod, path, MAX_PATH)) return {};
    const char* name = path;
    for (const char* p = path; *p; ++p)
        if (*p == '\\' || *p == '/') name = p + 1;
    char buf[MAX_PATH + 32];
    std::snprintf(buf, sizeof buf, "%s+0x%llX", name,
                  static_cast<unsigned long long>(a_addr - reinterpret_cast<std::uintptr_t>(mod)));
    return buf;
}

// Reads one stack slot; false if the memory cannot be read (no C++ objects here,
// so __try is allowed).
bool ReadSlot(const std::uintptr_t* a_at, std::uintptr_t& a_out) {
    __try {
        a_out = *a_at;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

LONG WINAPI OnCrash(EXCEPTION_POINTERS* a_info) {
    static volatile LONG once = 0;
    if (a_info && a_info->ExceptionRecord && InterlockedExchange(&once, 1) == 0) {
        const auto* rec = a_info->ExceptionRecord;
        char line[128];
        std::snprintf(line, sizeof line, "CRASH: exception 0x%08lX", rec->ExceptionCode);
        std::string msg = line;
        const std::string at = Where(reinterpret_cast<std::uintptr_t>(rec->ExceptionAddress));
        msg += " at " + (at.empty() ? std::string("an unknown address") : at);
        if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
            std::snprintf(line, sizeof line, ", %s 0x%llX", rec->ExceptionInformation[0] ? "writing" : "reading",
                          static_cast<unsigned long long>(rec->ExceptionInformation[1]));
            msg += line;
        }
        Log(msg);
        // Probable call stack: values on the stack that point into a module.
        if (a_info->ContextRecord) {
            const auto* sp = reinterpret_cast<const std::uintptr_t*>(a_info->ContextRecord->Rsp);
            int found = 0;
            for (int i = 0; i < 512 && found < 24; ++i) {
                std::uintptr_t value = 0;
                if (!ReadSlot(sp + i, value)) break;
                if (value < 0x10000) continue;
                const std::string w = Where(value);
                if (w.empty()) continue;
                Log("  stack: " + w);
                ++found;
            }
        }
    }
    return g_previous ? g_previous(a_info) : EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void InstallCrashNote() {
    LPTOP_LEVEL_EXCEPTION_FILTER old = SetUnhandledExceptionFilter(OnCrash);
    if (old != OnCrash) g_previous = old;
}

}  // namespace dplc::plugin
