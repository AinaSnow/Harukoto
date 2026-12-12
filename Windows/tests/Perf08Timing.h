#pragma once
#ifndef HARUKOTO_PERF08_HOST
#error Only the isolated PERF-08 benchmark host may record page timings
#endif
#include <array>
#include <chrono>
#include <cstdint>

namespace harukoto::engine::perf08 {
inline uint64_t now() noexcept {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
struct Pass {
    uint64_t core = 0, mixed = 0, append = 0, convert = 0;
};
// One worker validates the page twice (query and executor), then the I/O
// thread encodes the reply. Each thread owns a distinct, preallocated slot.
struct Encodes {
    std::array<uint64_t, 2> ns{};
    size_t count = 0;
};
inline thread_local Encodes *target = nullptr;
struct EncodeClock {
    uint64_t start = now();
    ~EncodeClock() {
        if (!target) return;
        const auto index = target->count++;
        if (index < target->ns.size()) target->ns[index] = now() - start;
    }
};
} // namespace harukoto::engine::perf08
