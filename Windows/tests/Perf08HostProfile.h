#pragma once
#ifndef HARUKOTO_PERF08_HOST
#error PERF-08 profiles are for synthetic benchmark targets only
#endif
#include "../EngineWindows.h"
#include "../EngineTrace.h"
#include <iomanip>

namespace harukoto::engine::perf08 {
// Exactly one pipe, one worker and one outstanding extended query. No I/O on
// either critical path. Read both sets of records only after Host::shutdown.
class Profile {
    struct Record {
        Identity id{};
        size_t page = 0;
        WindowsDictionary::QueryTimings timing;
        Encodes worker, reply;
    };
    std::array<Record, 64> records_{};
    size_t queries_ = 0, replies_ = 0;
public:
    Profile() { target = &records_[0].reply; }
    ~Profile() { target = nullptr; }
    CandidatePage query(const ServerConnection::Ticket &work) {
        if (!work->key.extended || queries_ >= records_.size() ||
                (work->key.action != KeyAction::Set && work->key.action != KeyAction::PageNext))
            throw std::runtime_error("unexpected PERF-08 request");
        auto &r = records_[queries_++];
        r.id = work->request.id;
        r.page = work->page;
        target = &r.worker;
        return work->dictionary->query(work, &r.timing);
    }
    void replied() noexcept {
        ++replies_;
        target = replies_ < records_.size() ? &records_[replies_].reply : nullptr;
    }
    void write(std::ostream &out, const std::vector<EngineTrace> &traces) const {
        if (traces.empty() || traces.size() != queries_ || traces.size() != replies_)
            throw std::runtime_error("incomplete PERF-08 profile");
        for (size_t i = 0; i < queries_; ++i) {
            const auto &r = records_[i];
            const auto &t = r.timing;
            if (!(r.id == traces[i].id) || r.worker.count != 2 || r.reply.count != 1 ||
                r.page != t.passCount || r.page != i % 4)
                throw std::runtime_error("PERF-08 profile mismatch");
            out << std::setprecision(15) << "{\"type\":\"perf08\",\"request\":" << r.id.request
                << ",\"page\":" << r.page << ",\"setup\":" << t.setup_ms << ",\"replay\":" << t.replay_ms
                << ",\"sqlite\":" << t.sqlite_open_ms << ",\"merge\":" << t.merge_ms
                << ",\"expansion\":" << t.expansion_ms << ",\"conversion\":" << t.conversion_ms
                << ",\"cleanup\":" << t.cleanup_ms << ",\"query\":" << t.total_ms
                << ",\"encode_ns\":[" << r.worker.ns[0] << ',' << r.worker.ns[1] << ',' << r.reply.ns[0]
                << "],\"passes_ns\":[";
            for (size_t j = 0; j < t.passCount; ++j) {
                const auto &p = t.passes[j];
                if (j) out << ',';
                out << '[' << p.core << ',' << p.mixed << ',' << p.append << ',' << p.convert << ']';
            }
            out << ']';
#ifdef HARUKOTO_PERF08_CORE
            out << ",\"core_detail\":[";
            for (size_t j = 0; j < t.passCount; ++j) {
                const auto &d = t.details[j];
                if (!d.complete) throw std::runtime_error("incomplete core expansion");
                if (j) out << ',';
                out << "{\"requested\":" << d.requested << ",\"effective\":" << d.effective
                    << ",\"layers\":" << d.layers << ",\"paths\":" << d.paths << ",\"peak\":" << d.peak
                    << ",\"kept\":" << d.kept << ",\"prior\":" << d.prior << ",\"decoded\":" << d.decoded
                    << ",\"added\":" << d.added << ",\"after\":" << d.after
                    << ",\"ns\":{\"decode\":" << d.decode << ",\"pre\":" << d.pre << ",\"search\":" << d.search
                    << ",\"build\":" << d.build << ",\"sort\":" << d.sort << ",\"take\":" << d.take
                    << ",\"tail\":" << d.tail << ",\"seed\":" << d.seed << ",\"leading\":" << d.leading
                    << ",\"merge\":" << d.merge << ",\"insert\":" << d.insert << "}}";
            }
            out << ']';
#endif
            out << "}\n";
        }
    }
};
} // namespace harukoto::engine::perf08
