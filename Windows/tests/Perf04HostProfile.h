#pragma once
#if !defined(HARUKOTO_PERF04_HOST) && !defined(HARUKOTO_PERF04_CLIENT)
#error The PERF-04 mapping is for synthetic benchmark targets only
#endif
#ifdef HARUKOTO_PERF04_HOST
#include "../EngineTrace.h"
#endif
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <string>

namespace harukoto::engine::perf04 {
// One synthetic request at a time. The numeric IDs are ephemeral correlation
// fields, checked by the worker against its outgoing frame, never logged.
struct HostSample {
    uint64_t connection, engine, session, composition, request;
    uint64_t queueNs, executeNs, replyNs, queryNs, matchNs;
    uint64_t refreshNs, copyNs, digestNs, personalNs, evictNs;
    uint64_t refreshCount, copyCount, digestCount, personalCount, evictCount;
};

class HostProfile {
    enum : LONG { Idle, Armed, Running, AwaitingTrace, Ready, Failed };
    struct Slot { volatile LONG state; HostSample sample; };
    HANDLE mapping_ = nullptr;
    Slot *slot_ = nullptr;

    static std::wstring name(const std::filesystem::path &memory) {
        const auto root = memory.parent_path();
        const auto dir = root.filename().wstring();
        const std::wstring prefix = L"harukoto-cn02-";
        if (memory.filename() != L"large-engine-memory.tsv" || dir.compare(0, prefix.size(), prefix) ||
            root != std::filesystem::temp_directory_path() / dir) return {};
        const auto dash = dir.find(L'-', prefix.size());
        if (dash == std::wstring::npos || dash == prefix.size() || dash + 1 == dir.size() ||
            dir.find_first_not_of(L"0123456789", prefix.size()) != dash ||
            dir.find_first_not_of(L"0123456789", dash + 1) != std::wstring::npos) return {};
        for (const auto &path : {root, memory, root / L"large-engine-memory-words.tsv", root / L"large-engine-memory-user.tsv"})
            if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return {}; // Also rejects missing files.
        return L"Local\\Harukoto.Perf04.v2." + dir;
    }
    bool map() {
        if (!mapping_) return false;
        slot_ = static_cast<Slot *>(MapViewOfFile(mapping_, FILE_MAP_WRITE, 0, 0, sizeof(Slot)));
        return slot_ != nullptr;
    }
    LONG state() const noexcept { return InterlockedCompareExchange(&slot_->state, Idle, Idle); }
public:
    HostProfile() = default;
    HostProfile(const HostProfile &) = delete;
    HostProfile &operator=(const HostProfile &) = delete;
    ~HostProfile() {
        if (slot_) UnmapViewOfFile(slot_);
        if (mapping_) CloseHandle(mapping_);
    }
#ifdef HARUKOTO_PERF04_HOST
    bool create(const std::filesystem::path &memory) {
        const auto key = name(memory);
        if (key.empty() || mapping_) return false;
        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Slot), key.c_str());
        return mapping_ && GetLastError() != ERROR_ALREADY_EXISTS && map(); // Fresh pagefile mapping starts Idle.
    }
    bool begin() noexcept {
        const LONG prior = InterlockedCompareExchange(&slot_->state, Running, Armed);
        if (prior != Idle && prior != Armed) InterlockedExchange(&slot_->state, Failed);
        return prior == Armed;
    }
    void finish(const HostSample &sample) noexcept {
        slot_->sample = sample;
        InterlockedCompareExchange(&slot_->state, AwaitingTrace, Running);
    }
    void observe(const EngineTrace &row) noexcept {
        if (state() != AwaitingTrace) return;
        auto &s = slot_->sample;
        const auto &t = row.timings;
        if (!(row.id == Identity{s.connection, s.engine, s.session, s.composition, s.request}) ||
            t.started < t.submitted || t.finished < t.started || row.enqueued < t.finished) {
            InterlockedExchange(&slot_->state, Failed);
            return;
        }
        s.queueNs = t.started - t.submitted;
        s.executeNs = t.finished - t.started;
        s.replyNs = row.enqueued - t.finished;
        InterlockedCompareExchange(&slot_->state, Ready, AwaitingTrace);
    }
#else
    bool open(const std::filesystem::path &memory) {
        const auto key = name(memory);
        if (key.empty() || mapping_) return false;
        mapping_ = OpenFileMappingW(FILE_MAP_WRITE, FALSE, key.c_str());
        return map() && state() == Idle;
    }
    bool arm() noexcept {
        return slot_ && InterlockedCompareExchange(&slot_->state, Armed, Idle) == Idle;
    }
    bool read(HostSample &out) noexcept {
        if (!slot_) return false;
        // Outside the timed key: the pipe may complete just before the
        // nonblocking host observer publishes the corresponding trace.
        const auto deadline = GetTickCount64() + 1000;
        while (state() == AwaitingTrace && GetTickCount64() < deadline) SwitchToThread();
        if (state() != Ready) return false;
        out = slot_->sample;
        return InterlockedCompareExchange(&slot_->state, Idle, Ready) == Ready;
    }
#endif
};
} // namespace harukoto::engine::perf04
