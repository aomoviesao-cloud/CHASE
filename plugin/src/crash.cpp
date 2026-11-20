// A small crash note: when the game dies on an unhandled exception, DPLC.log gets
// the faulting module and offset, RIP/RSP, and module addresses found on the stack,
// using only pre-cached module bounds and raw Win32 file I/O (no heap allocations,
// no C++ locks, no OS loader lock). The previous filter still runs afterwards.

#ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#    define NOMINMAX
#endif
#include <Windows.h>
#include <TlHelp32.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "runtime.hpp"

namespace dplc::plugin {
namespace {

constexpr int kMaxCrashModules = 512;

struct ModEntry {
    std::uintptr_t base;
    std::uintptr_t end;
    char name[64];
};

LPTOP_LEVEL_EXCEPTION_FILTER g_previous = nullptr;

// Pre-resolved during InstallCrashNote() so OnCrash() never calls SHGetKnownFolderPath or allocates.
wchar_t g_logPath[MAX_PATH] = {};

// Double-buffered module table so RefreshCrashModules() stays wait-free w.r.t. OnCrash().
ModEntry g_mods[2][kMaxCrashModules]{};
int g_modCount[2]{0, 0};
std::atomic<int> g_activeBank{0};
std::mutex g_refreshMutex;

const ModEntry* FindModule(std::uintptr_t a_addr, const ModEntry* a_mods, int a_count) noexcept {
    int lo = 0;
    int hi = a_count - 1;
    while (lo <= hi) {
        const int mid = lo + (hi - lo) / 2;
        if (a_addr < a_mods[mid].base) {
            hi = mid - 1;
        } else if (a_addr >= a_mods[mid].end) {
            lo = mid + 1;
        } else {
            return &a_mods[mid];
        }
    }
    return nullptr;
}

int ClampSnprintf(int a_len, int a_cap) noexcept {
    if (a_len <= 0) return 0;
    return a_len >= a_cap ? (a_cap - 1) : a_len;
}

void FormatAddr(char* a_buf, int a_cap, std::uintptr_t a_addr, const ModEntry* a_mods, int a_count) noexcept {
    if (a_cap <= 0) return;
    a_buf[0] = '\0';
    if (const ModEntry* m = FindModule(a_addr, a_mods, a_count)) {
        const int n = std::snprintf(a_buf, static_cast<std::size_t>(a_cap), "%s+0x%llX", m->name,
                                    static_cast<unsigned long long>(a_addr - m->base));
        if (n < 0) a_buf[0] = '\0';
    } else {
        const int n = std::snprintf(a_buf, static_cast<std::size_t>(a_cap), "0x%llX (unknown)",
                                    static_cast<unsigned long long>(a_addr));
        if (n < 0) a_buf[0] = '\0';
    }
}

bool WriteAll(HANDLE a_file, const char* a_data, int a_len) noexcept {
    int offset = 0;
    while (offset < a_len) {
        DWORD written = 0;
        if (!WriteFile(a_file, a_data + offset, static_cast<DWORD>(a_len - offset), &written, nullptr) ||
            written == 0) {
            return false;
        }
        offset += static_cast<int>(written);
    }
    return true;
}

struct CrashBuf {
    HANDLE file;
    char data[2048];
    int pos;

    void flush() noexcept {
        if (pos > 0 && file != INVALID_HANDLE_VALUE) {
            WriteAll(file, data, pos);
        }
        pos = 0;
    }

    void append(const char* a_str, int a_len) noexcept {
        if (a_len <= 0) return;
        if (pos + a_len > static_cast<int>(sizeof(data))) {
            flush();
            if (a_len > static_cast<int>(sizeof(data))) {
                if (file != INVALID_HANDLE_VALUE) WriteAll(file, a_str, a_len);
                return;
            }
        }
        std::memcpy(data + pos, a_str, static_cast<std::size_t>(a_len));
        pos += a_len;
    }
};

void CopyModuleName(const wchar_t* a_src, char* a_dst, std::size_t a_cap) {
    if (a_cap == 0) return;
    a_dst[0] = '\0';
    if (!a_src || a_src[0] == L'\0') return;
    const int written =
        WideCharToMultiByte(CP_UTF8, 0, a_src, -1, a_dst, static_cast<int>(a_cap), nullptr, nullptr);
    if (written <= 0) {
        std::size_t i = 0;
        for (; i + 1 < a_cap && a_src[i] != L'\0'; ++i) {
            const wchar_t wc = a_src[i];
            a_dst[i] = (wc >= 0x20 && wc < 0x7F) ? static_cast<char>(wc) : '?';
        }
        a_dst[i] = '\0';
    }
}

// Reads one stack slot; false if the memory cannot be read (no C++ objects here,
// so __try is allowed).
bool ReadSlot(const std::uintptr_t* a_at, std::uintptr_t& a_out) noexcept {
    __try {
        a_out = *a_at;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

LONG WINAPI OnCrash(EXCEPTION_POINTERS* a_info) {
    static volatile LONG g_ownerThread = 0;
    static volatile LONG g_done = 0;

    if (a_info && a_info->ExceptionRecord) {
        const DWORD rawTid = GetCurrentThreadId();
        const LONG tid = rawTid != 0 ? static_cast<LONG>(rawTid) : 1;
        const LONG prevOwner = InterlockedCompareExchange(&g_ownerThread, tid, 0);

        if (prevOwner == 0) {
            if (g_logPath[0] != L'\0') {
                const HANDLE file = CreateFileW(
                    g_logPath,
                    FILE_APPEND_DATA,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr,
                    OPEN_ALWAYS,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                if (file != INVALID_HANDLE_VALUE) {
                    const int bank = g_activeBank.load(std::memory_order_acquire);
                    const ModEntry* mods = g_mods[bank];
                    const int modCount = g_modCount[bank];

                    CrashBuf out{file, {}, 0};
                    const auto* rec = a_info->ExceptionRecord;

                    char addrBuf[128];
                    FormatAddr(addrBuf, static_cast<int>(sizeof(addrBuf)),
                               reinterpret_cast<std::uintptr_t>(rec->ExceptionAddress), mods, modCount);

                    char line[256];
                    int n = std::snprintf(line, sizeof(line), "CRASH: exception 0x%08lX at %s",
                                          rec->ExceptionCode, addrBuf);
                    out.append(line, ClampSnprintf(n, static_cast<int>(sizeof(line))));

                    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
                        const char* op = rec->ExceptionInformation[0] == 1 ? "writing"
                                       : rec->ExceptionInformation[0] == 8 ? "executing"
                                                                           : "reading";
                        n = std::snprintf(line, sizeof(line), ", %s 0x%llX", op,
                                          static_cast<unsigned long long>(rec->ExceptionInformation[1]));
                        out.append(line, ClampSnprintf(n, static_cast<int>(sizeof(line))));
                    }
                    out.append("\r\n", 2);

                    // Probable call stack: only read Rip/Rsp when CONTEXT_CONTROL is valid.
                    if (a_info->ContextRecord &&
                        (a_info->ContextRecord->ContextFlags & CONTEXT_CONTROL) != 0) {
                        const auto* ctx = a_info->ContextRecord;
                        FormatAddr(addrBuf, static_cast<int>(sizeof(addrBuf)),
                                   static_cast<std::uintptr_t>(ctx->Rip), mods, modCount);
                        n = std::snprintf(line, sizeof(line), "  rip: %s, rsp: 0x%llX\r\n",
                                          addrBuf, static_cast<unsigned long long>(ctx->Rsp));
                        out.append(line, ClampSnprintf(n, static_cast<int>(sizeof(line))));

                        const auto* sp = reinterpret_cast<const std::uintptr_t*>(ctx->Rsp);
                        int found = 0;
                        for (int i = 0; i < 512 && found < 24; ++i) {
                            std::uintptr_t value = 0;
                            if (!ReadSlot(sp + i, value)) break;
                            if (value < 0x10000) continue;
                            const ModEntry* m = FindModule(value, mods, modCount);
                            if (!m) continue;
                            n = std::snprintf(line, sizeof(line), "  stack: %s+0x%llX\r\n", m->name,
                                              static_cast<unsigned long long>(value - m->base));
                            out.append(line, ClampSnprintf(n, static_cast<int>(sizeof(line))));
                            ++found;
                        }
                    }

                    out.flush();
                    CloseHandle(file);
                }
            }
            InterlockedExchange(&g_done, 1);
        } else if (prevOwner != tid) {
            // Another thread is finishing writing the crash note; wait briefly before delegating.
            for (int w = 0; w < 200 && InterlockedCompareExchange(&g_done, 0, 0) == 0; ++w) {
                Sleep(1);
            }
        }
    }
    return g_previous ? g_previous(a_info) : EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void RefreshCrashModules() {
    std::scoped_lock lock(g_refreshMutex);
    const int nextBank = 1 - g_activeBank.load(std::memory_order_relaxed);
    ModEntry* dest = g_mods[nextBank];
    int count = 0;

    HANDLE snap = INVALID_HANDLE_VALUE;
    const DWORD pid = GetCurrentProcessId();
    for (int attempt = 0; attempt < 8; ++attempt) {
        snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_BAD_LENGTH) break;
    }

    if (snap != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W me{};
        me.dwSize = sizeof(me);
        if (Module32FirstW(snap, &me)) {
            do {
                if (count >= kMaxCrashModules) break;
                const auto base = reinterpret_cast<std::uintptr_t>(me.modBaseAddr);
                const auto size = static_cast<std::uintptr_t>(me.modBaseSize);
                if (base == 0 || size == 0) continue;
                ModEntry& entry = dest[count++];
                entry.base = base;
                entry.end = base + size;
                CopyModuleName(me.szModule, entry.name, sizeof(entry.name));
            } while (Module32NextW(snap, &me));
        }
        CloseHandle(snap);
    }

    std::sort(dest, dest + count, [](const ModEntry& a, const ModEntry& b) {
        return a.base < b.base;
    });
    g_modCount[nextBank] = count;
    g_activeBank.store(nextBank, std::memory_order_release);
}

void InstallCrashNote() {
    {
        std::scoped_lock lock(g_refreshMutex);
        if (g_logPath[0] == L'\0') {
            if (auto dir = LogDirectory()) {
                const auto logFile = *dir / L"DPLC.log";
                const auto& native = logFile.native();
                if (!native.empty() && native.size() < MAX_PATH) {
                    std::memcpy(g_logPath, native.data(), native.size() * sizeof(wchar_t));
                    g_logPath[native.size()] = L'\0';
                }
            }
        }
    }
    RefreshCrashModules();
    LPTOP_LEVEL_EXCEPTION_FILTER old = SetUnhandledExceptionFilter(OnCrash);
    if (old != OnCrash) g_previous = old;
}

}  // namespace dplc::plugin
