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
#ifdef HARUKOTO_PERF08_CORE
// Worker-local, fixed storage. Record no input, text, scores or candidate IDs.
struct CoreDetail {
    uint64_t requested = 0, effective = 0, layers = 0, paths = 0, peak = 0, kept = 0;
    uint64_t prior = 0, decoded = 0, added = 0, after = 0;
    uint64_t decode = 0, pre = 0, search = 0, build = 0, sort = 0, take = 0, tail = 0;
    uint64_t seed = 0, leading = 0, merge = 0, insert = 0;
    bool complete = false;
    uint64_t started = 0, previous = 0;
    void mark(uint64_t &field) noexcept {
        const auto end = now(); field = end - previous; previous = end;
    }
    void layer(uint64_t start, uint64_t ranked, uint64_t taken, uint64_t n, uint64_t k) noexcept {
        const auto end = now();
        build += ranked - start; sort += taken - ranked; take += end - taken;
        ++layers; paths += n; kept += k;
        if (n > peak) peak = n;
    }
};
inline thread_local CoreDetail *targetCore = nullptr;
struct CoreScope {
    CoreDetail *previous = targetCore;
    explicit CoreScope(CoreDetail *detail) noexcept { targetCore = detail; }
    ~CoreScope() { targetCore = previous; }
};
#endif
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
