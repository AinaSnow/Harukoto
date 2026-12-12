#pragma once
// Test-host-only timestamps, read after the first successful query. Only the
// first visit counts (subsequent keys and dictionary reloads must not replace it).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "Perf03Stages.h"
#include <stdexcept>
#include <string>

namespace perf03 {
struct Clock {
    HANDLE mapping = nullptr;
    LONG64 *ticks = nullptr;
    explicit Clock(DWORD pid, bool create) {
        const auto name = L"Local\\HarukotoPerf03-" + std::to_wstring(pid);
        if (create) {
            mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(LONG64)*count, name.c_str());
            if (mapping && GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(mapping); mapping = nullptr; }
        } else mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, name.c_str());
        if (!mapping) throw std::runtime_error("PERF-03 clock unavailable");
        ticks = static_cast<LONG64 *>(MapViewOfFile(mapping, create ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, sizeof(LONG64)*count));
        if (!ticks) { CloseHandle(mapping); throw std::runtime_error("PERF-03 map failed"); }
    }
    Clock(const Clock &) = delete;
    ~Clock() { UnmapViewOfFile(ticks); CloseHandle(mapping); }
};
#ifdef HARUKOTO_PERF03
void mark(Stage stage) {
    static Clock clock(GetCurrentProcessId(), true);
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    InterlockedCompareExchange64(&clock.ticks[stage], now.QuadPart, 0);
}
#endif
} // namespace perf03
