#pragma once
#include "../EngineTsf.h"
#include <chrono>
#include <memory>
#include <mutex>

// PERF-04b: benchmark-only, one isolated Service per worker. Keep only numeric
// timings and protocol counters, never the query, reply, payload or digest.
namespace perf04_client {
using Clock = std::chrono::steady_clock;
struct Sample {
    double settings_ms = 0, user_digest_ms = 0, word_digest_ms = 0;
    double send_reply_ms = 0, merge_ms = 0;
    uint64_t sends = 0, replies = 0, exchanges = 0;
    uint64_t connection = 0, engine = 0, session = 0, composition = 0, request = 0;
};
inline thread_local Sample sample;
inline thread_local Clock::time_point sent;

struct Timer {
    double &total;
    Clock::time_point start = Clock::now();
    ~Timer() { total += std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
};

// The Link worker, not the TSF thread, sees the actual protocol identities.
// Capture the first Key, not a later PageNext. The transport can outlive the
// Service, so share this small mailbox rather than reference TSF thread locals.
struct Wire {
    std::mutex mutex;
    harukoto::engine::Identity first;
    uint64_t count = 0;
};
inline thread_local auto wire = std::make_shared<Wire>();

class Probe final : public harukoto::tsf_engine::Transport {
    std::unique_ptr<harukoto::tsf_engine::Transport> inner_;
    std::shared_ptr<Wire> wire_;
public:
    Probe(std::unique_ptr<harukoto::tsf_engine::Transport> inner, std::shared_ptr<Wire> target)
        : inner_(std::move(inner)), wire_(std::move(target)) {}
    uint64_t sequence() const override { return inner_->sequence(); }
    HANDLE revokeEvent() const override { return inner_->revokeEvent(); }
    harukoto::engine::Frame exchange(const harukoto::engine::Frame &request, uint64_t deadline) override {
        if (request.kind == harukoto::engine::Kind::Key) {
            std::lock_guard<std::mutex> lock(wire_->mutex);
            if (!wire_->count++) wire_->first = request.id;
        }
        return inner_->exchange(request, deadline);
    }
};

inline harukoto::tsf_engine::Link::Connect wrap(harukoto::tsf_engine::Link::Connect connect) {
    return [connect = std::move(connect), target = wire](uint64_t deadline)
            -> std::unique_ptr<harukoto::tsf_engine::Transport> {
        auto inner = connect(deadline);
        if (!inner) return {};
        return std::make_unique<Probe>(std::move(inner), target);
    };
}

// The benchmark resets at an idle boundary before its timed key.
inline void reset() {
    sample = {};
    std::lock_guard<std::mutex> lock(wire->mutex);
    wire->first = {};
    wire->count = 0;
}
inline void sending() {
    ++sample.sends;
    sent = Clock::now();
}
inline void collected() {
    if (!sample.sends) return;
    sample.send_reply_ms += std::chrono::duration<double, std::milli>(Clock::now() - sent).count();
    ++sample.replies;
    std::lock_guard<std::mutex> lock(wire->mutex);
    sample.exchanges = wire->count;
    sample.connection = wire->first.connection;
    sample.engine = wire->first.engine;
    sample.session = wire->first.session;
    sample.composition = wire->first.composition;
    sample.request = wire->first.request;
}
} // namespace perf04_client
