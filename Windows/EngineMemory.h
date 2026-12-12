#pragma once
#include "BaseDictionaryFiles.h"
#include "EngineMessages.h"
#include "EngineMemoryReclaimer.h"
#include "SelectionMemory.h"
#include "../Core/MeowpuutCore.h"
#ifdef HARUKOTO_MEMORY_TIMING
#include <chrono>
#endif
#include <array>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <new>

// WIN-03 step 6b: the per-user learning the engine ranks with
// (docs/ENGINE_TSF.md). The TSF services stay the only writers of
// selection-memory.tsv, -words.tsv and -user.tsv; the engine reads the same
// files with the same journal code and never writes them (no compaction).
//
// Catch-up: each request names the exact models its client ranks with (a
// SHA-256 of their internal state). The engine serves only with models of the
// same state: when its own differ it reads what was appended, then (at most
// once a second) re-reads everything; if they still differ it answers
// "behind" and the client lists that composition in-process. Learning just
// flushed by the client is therefore always seen by its next request.
namespace harukoto::engine {
inline std::string memoryDigest(const selection_memory::Model &model) { return base_dictionary::sha256(model.state()); }
inline std::string memoryDigest(const selection_memory::WordModel &model) { return base_dictionary::sha256(model.state()); }
inline std::string memoryDigest(const selection_memory::UserWordModel &model) { return base_dictionary::sha256(model.state()); }

// PERF-04: only benchmark targets collect per-thread stage totals.
// No timestamps, input or model contents leave the operation.
#ifdef HARUKOTO_MEMORY_TIMING
struct MemoryTimings {
    uint64_t refreshNs = 0, copyNs = 0, digestNs = 0, personalNs = 0, evictNs = 0;
    uint64_t refreshCount = 0, copyCount = 0, digestCount = 0, personalCount = 0, evictCount = 0;
    uint64_t personalDeltaCount = 0; // Local subset of personalCount; not part of the host wire format.
};
inline thread_local MemoryTimings memoryTimings;
class MemoryTimer {
    using Clock = std::chrono::steady_clock;
    uint64_t &ns_;
    Clock::time_point start_ = Clock::now();
public:
    MemoryTimer(uint64_t &ns, uint64_t &count, uint64_t n) : ns_(ns) { count += n; }
    ~MemoryTimer() { ns_ += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start_).count(); }
};
#define HARUKOTO_MEMORY_STAGE(stage, n) MemoryTimer timer(memoryTimings.stage##Ns, memoryTimings.stage##Count, n)
#else
#define HARUKOTO_MEMORY_STAGE(stage, n) ((void)0)
#endif

using PersonalTable = std::shared_ptr<const MPNPersonal>;
// The personal table a TSF service attaches (attachPersonal): user words,
// plus learned word bonuses at hour when memory is on. Null when neither.
inline PersonalTable buildPersonal(const selection_memory::WordModel *words, int64_t hour,
                                   const selection_memory::UserWordModel &user) {
    HARUKOTO_MEMORY_STAGE(personal, 1);
    if (!words && user.empty()) return {};
    std::shared_ptr<MPNPersonal> table(mpn_personal_create(), mpn_personal_destroy);
    if (!table) throw std::runtime_error("personal table allocation failed");
    for (const auto &entry : user.entries())
        mpn_personal_add_word(table.get(), entry.reading.c_str(), entry.text.c_str(), entry.traditional.c_str());
    if (words) words->each(hour, [&](bool script, std::string_view reading, const std::string &text, double bonus) {
        // WordModel visits readings and alternatives in lexical order for
        // each script. The core still checks order and accepts other callers.
        mpn_personal_set_sorted(table.get(), script, std::string(reading).c_str(), text.c_str(), bonus);
    });
    return table;
}

// One immutable state of the three models, shared by concurrent queries.
class MemoryView {
    // A snapshot owns only its model, never the previous view. Reusing one
    // must not pin the entire history. Revisions are local to an open set
    // of journals: a full reload always starts without a previous view.
    template<class M> struct Snapshot {
        M model;
        std::string digest;
    };
    template<class M>
    static std::shared_ptr<const Snapshot<M>> snapshot(const M &model) {
        auto state = std::make_shared<Snapshot<M>>();
        {
            HARUKOTO_MEMORY_STAGE(copy, 1);
            state->model = model;
        }
        {
            HARUKOTO_MEMORY_STAGE(digest, 1);
            state->digest = memoryDigest(state->model);
        }
        return state;
    }
    // TSF normally sends its recall instead of a phrase digest. Only an
    // explicit digest request needs the hash, even for a historical view.
    // Cache it once on the shared phrase snapshot, not on each view.
    struct PhraseSnapshot {
        selection_memory::Model model;
        mutable std::once_flag once;
        mutable std::string digest;
        explicit PhraseSnapshot(const selection_memory::Model &source) {
            HARUKOTO_MEMORY_STAGE(copy, 1);
            model = source;
        }
        const std::string &hash() const {
            std::call_once(once, [this] {
                HARUKOTO_MEMORY_STAGE(digest, 1);
                digest = memoryDigest(model);
            });
            return digest;
        }
    };
    std::shared_ptr<const PhraseSnapshot> phrases_;
    std::shared_ptr<const Snapshot<selection_memory::WordModel>> words_;
    std::shared_ptr<const Snapshot<selection_memory::UserWordModel>> user_;
    // Only the word and user snapshots affect buildPersonal. Share the
    // lock and the same bounded cache across phrase-only changes.
    struct Tables {
        std::mutex mutex;
        std::map<std::pair<bool, int64_t>, PersonalTable> entries;
    };
    std::shared_ptr<Tables> tables_;
    // PERF-04g: borrow, never retain, the preceding word state and its
    // completed tables. No parent view, cache chain, or model stays pinned.
    std::weak_ptr<const Snapshot<selection_memory::WordModel>> priorWords_;
    std::weak_ptr<Tables> priorTables_;

    PersonalTable tryDelta(int64_t hour) const {
        // A rejected attempt is charged to the subsequent full build.
        HARUKOTO_MEMORY_STAGE(personal, 0);
        PersonalTable source;
        {
            const auto cache = priorTables_.lock();
            if (!cache) return {};
            // Never wait for a historical query or trigger a parent build.
            std::unique_lock<std::mutex> lock(cache->mutex, std::try_to_lock);
            if (!lock) return {};
            const auto found = cache->entries.find({true, hour});
            if (found == cache->entries.end() || !found->second) return {};
            source = found->second;
        }
        const auto prior = priorWords_.lock();
        if (!prior) return {};
        struct Change { bool script; std::string_view reading; };
        std::array<Change, 32> changes;
        size_t count = 0, entries = 0;
        if (!words.eachChangedGroup(prior->model,
                [&](bool script, std::string_view reading, size_t before, size_t after) {
                    entries += before + after;
                    if (count == changes.size() || entries > 128) return false;
                    changes[count++] = {script, reading};
                    return true;
                })) return {};

        std::shared_ptr<MPNPersonal> table(mpn_personal_clone(source.get()), mpn_personal_destroy);
        if (!table) return {};
        for (size_t i = 0; i < count; ++i) {
            const auto &change = changes[i];
            const std::string reading(change.reading);
            // Replace the entire reading: selecting one word also changes
            // its siblings, and a forgotten or expired group can be empty.
            if (!mpn_personal_clear_reading(table.get(), change.script, reading.c_str())) return {};
            bool ok = true;
            words.each(reading, change.script, hour, [&](const std::string &text, double bonus) {
                if (!mpn_personal_set_sorted(table.get(), change.script, reading.c_str(), text.c_str(), bonus))
                    ok = false;
            });
            if (!ok) return {};
        }
#ifdef HARUKOTO_MEMORY_TIMING
        ++memoryTimings.personalCount;
        ++memoryTimings.personalDeltaCount;
#endif
        return table;
    }
public:
    const selection_memory::Model &phrases = phrases_->model;
    const selection_memory::WordModel &words = words_->model;
    const selection_memory::UserWordModel &user = user_->model;
    const std::string &wordsDigest = words_->digest;
    const std::string &userDigest = user_->digest;

    MemoryView(const MemoryView *previous, const uint64_t (&seen)[3], const uint64_t (&now)[3],
               const selection_memory::Model &p, const selection_memory::WordModel &w,
               const selection_memory::UserWordModel &u)
        : phrases_(previous && seen[0] == now[0] ? previous->phrases_ : std::make_shared<const PhraseSnapshot>(p)),
          words_(previous && seen[1] == now[1] ? previous->words_ : snapshot(w)),
          user_(previous && seen[2] == now[2] ? previous->user_ : snapshot(u)),
          tables_(previous && words_ == previous->words_ && user_ == previous->user_
                      ? previous->tables_ : std::make_shared<Tables>()) {
        // A full reopen has no predecessor. Truncation followed by replay
        // advances the journal twice; prefer the ordered full build then.
        if (previous && user_ == previous->user_ && now[1] == seen[1] + 1) {
            priorWords_ = previous->words_;
            priorTables_ = previous->tables_;
        }
    }
    MemoryView(const MemoryView &) = delete;
    MemoryView &operator=(const MemoryView &) = delete;

    bool matches(const QuerySettings &q) const {
        if (q.user != userDigest) return false;
        if (!q.memory) return true;
        if (q.words != wordsDigest) return false;
        return q.phrases.empty() || q.phrases == phrases_->hash();
    }
    PersonalTable personal(bool memory, int64_t hour) const {
        std::lock_guard<std::mutex> lock(tables_->mutex);
        auto &tables = tables_->entries;
        const auto key = std::make_pair(memory, memory ? hour : 0);
        const auto found = tables.find(key);
        if (found != tables.end()) return found->second;
        if (tables.size() >= 8) tables.clear(); // Hours move on; keep a few.
        PersonalTable table;
        if (memory) {
            try { table = tryDelta(hour); }
            catch (const std::bad_alloc &) {} // Discard the private clone and retry from the model.
        }
        if (!table) table = buildPersonal(memory ? &words : nullptr, hour, user);
        tables.emplace(key, table);
        return table;
    }
};

class MemoryMirror {
    std::filesystem::path path_;
    std::mutex mutex_;
    std::unique_ptr<selection_memory::Journal<selection_memory::Model>> phrases_;
    std::unique_ptr<selection_memory::Journal<selection_memory::WordModel>> words_;
    std::unique_ptr<selection_memory::UserWordTable> user_;
    uint64_t seen_[3] = {};
    std::shared_ptr<const MemoryView> view_;
    // Step 6d: the last few states too. A client lists the rest of a reading
    // after a chosen segment with the state from before that choice, while
    // it has already written what the choice taught.
    std::deque<std::shared_ptr<const MemoryView>> history_;
    uint64_t reloaded_ = 0;
    struct Stats { uint64_t refreshes = 0, reloads = 0, behind = 0, queued = 0, synchronous = 0; } stats_;
    MemoryReclaimer reclaimer_;

    // At most one eviction per match: the second refresh, if any, starts
    // with no current view. A full queue leaves this reference on the
    // producer's stack, not in the queue. Release it after the mirror lock
    // even on early returns or exceptions.
    struct Fallback {
        std::shared_ptr<const void> view;
        ~Fallback() {
            if (view) {
                HARUKOTO_MEMORY_STAGE(evict, 0);
                view.reset();
            }
        }
    };
    static std::filesystem::path sibling(const std::filesystem::path &path, const wchar_t *suffix) {
        auto name = path.stem(); name += suffix; name += path.extension();
        return path.parent_path() / name;
    }
    void open() {
        phrases_ = std::make_unique<selection_memory::Journal<selection_memory::Model>>(path_);
        words_ = std::make_unique<selection_memory::Journal<selection_memory::WordModel>>(sibling(path_, L"-words"));
        user_ = std::make_unique<selection_memory::UserWordTable>(sibling(path_, L"-user"));
        std::fill(std::begin(seen_), std::end(seen_), 0);
    }
    // Reads what changed (read-only) and publishes a new view when needed.
    void refresh(Fallback &fallback) {
        ++stats_.refreshes;
        {
            HARUKOTO_MEMORY_STAGE(refresh, 1);
            phrases_->refresh(); words_->refresh(); user_->refresh();
        }
        const uint64_t now[3] = {phrases_->revision(), words_->revision(), user_->revision()};
        if (view_ && std::equal(std::begin(now), std::end(now), std::begin(seen_))) return;
        auto view = std::make_shared<MemoryView>(view_.get(), seen_, now,
                                                phrases_->model(), words_->model(), user_->model());
        if (view_) {
            history_.push_front(view_);
            if (history_.size() > 4) {
                // Measure query-side work only: pop, submit (including lazy
                // startup), and any synchronous release in ~Fallback.
                HARUKOTO_MEMORY_STAGE(evict, 1);
                fallback.view = std::move(history_.back());
                history_.pop_back();
                if (reclaimer_.tryRetire(fallback.view)) ++stats_.queued;
                else ++stats_.synchronous;
            }
        }
        view_ = std::move(view);
        std::copy(std::begin(now), std::end(now), std::begin(seen_));
    }
public:
    explicit MemoryMirror(std::filesystem::path path) : path_(std::move(path)) {
        if (path_.empty()) throw std::invalid_argument("missing memory path");
        open();
    }
    // The view whose models equal the client's, or null when the engine
    // cannot reach that state now ("behind").
    std::shared_ptr<const MemoryView> match(const QuerySettings &q, uint64_t now) {
        Fallback fallback; // Destruction order matters: unlock before release.
        std::lock_guard<std::mutex> lock(mutex_);
        if (view_ && view_->matches(q)) return view_;
        refresh(fallback);
        if (view_->matches(q)) return view_;
        for (const auto &earlier : history_) if (earlier->matches(q)) return earlier;
        // A rewritten file of unchanged length, or an engine ahead of a client
        // that has not looked yet: re-read everything, at most once a second.
        if (!reloaded_ || now - reloaded_ >= 1000) {
            reloaded_ = now; ++stats_.reloads;
            open(); view_.reset(); refresh(fallback);
            if (view_->matches(q)) return view_;
        }
        ++stats_.behind;
        return {};
    }
    Stats stats() { std::lock_guard<std::mutex> lock(mutex_); return stats_; }
};
#undef HARUKOTO_MEMORY_STAGE
} // namespace harukoto::engine
