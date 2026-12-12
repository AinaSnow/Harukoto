// PERF-08b: one fixed synthetic reading, one real pipe, one host worker.
// Only request IDs and timings leave the test. Never open a user's dictionary.
#include "../EngineProcess.h"
#include "../EngineTsf.h"
#include "../EngineExecutor.h"
#include <iostream>

using namespace harukoto::engine;
namespace tsf = harukoto::tsf_engine;
namespace {
void require(bool ok) { if (!ok) throw std::runtime_error("PERF-08 invariant"); }
using Reference = std::array<std::vector<uint8_t>, 4>;

struct Wire final : tsf::Transport {
    tsf::PipeTransport pipe;
    uint64_t sent = 0, received = 0;
    Identity id;
    size_t requests = 0;
    explicit Wire(EngineProcess &host) : pipe(host.claim(harukoto::engine::pipe::now())) {}
    Frame exchange(const Frame &frame, uint64_t deadline) override {
        id = frame.id;
        ++requests;
        sent = Executor::traceNow();
        auto response = pipe.exchange(frame, deadline);
        received = Executor::traceNow();
        return response;
    }
};

void waitFor(EngineProcess &host, EngineProcess::State expected) {
    const auto deadline = pipe::now() + 60000;
    while (host.poll(pipe::now()) != expected) {
        const auto handles = host.waitHandles();
        const auto now = pipe::now();
        require(!handles.empty() && now < deadline);
        const auto wait = WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(),
            FALSE, static_cast<DWORD>(deadline - now));
        require(wait < handles.size());
    }
}

void exercise(const EngineProcess::Config &config, int runs, Reference &reference, bool measured) {
    EngineProcess host(config);
    waitFor(host, EngineProcess::State::Ready);
    auto wire = std::make_unique<Wire>(host);
    auto &clock = *wire;
    tsf::Driver client(std::move(wire));
    client.open(pipe::now() + tsf::DeadlineMs);
    require(!client.identity().empty());
    const std::string reading = "wozaiditieshang";
    std::optional<QuerySettings> settings(std::in_place);
    settings->user = memoryDigest(selection_memory::UserWordModel{});
    for (int sample = 0; sample <= runs; ++sample) { // sample zero warms this host
        size_t total = 0;
        for (size_t page = 0; page <= 3; ++page) {
            clock.requests = 0;
            const auto deadline = pipe::now() + tsf::DeadlineMs;
            const auto start = Executor::traceNow();
            auto result = page ? client.fetchMore(reading, true, settings, deadline)
                               : client.fetch(reading, true, settings, deadline);
            const auto end = Executor::traceNow();
            require(clock.requests == 1 && result.complete && !result.behind && result.roundComplete &&
                    result.identity == client.identity() && result.maxRound == page && result.morePages == (page < 3));
            for (size_t r = 0; r < 3; ++r) require(result.extraRounds[r].empty() == (r + 1 != page));
            require(result.words.empty() == (page != 0));
            auto &words = page ? result.extraRounds[page - 1] : result.words;
            require(page || words.size() == 24);
            total += words.size();
            // Compare the full canonical page (including IDs, flags and order)
            // against the first host, outside the timed interval.
            auto bytes = encodePayload(CandidatePage{reading, result.morePages, std::move(words), false, result.identity});
            if (reference[page].empty()) reference[page] = std::move(bytes);
            else require(reference[page] == bytes);
            const auto &id = clock.id;
            std::cout << "{\"profile\":" << (measured ? 1 : 0) << ",\"sample\":" << sample
                << ",\"page\":" << page << ",\"connection\":" << id.connection << ",\"engine\":" << id.engine
                << ",\"session\":" << id.session << ",\"composition\":" << id.composition
                << ",\"request\":" << id.request << ",\"start\":" << start << ",\"sent\":" << clock.sent
                << ",\"received\":" << clock.received << ",\"end\":" << end << "}\n";
        }
        require(total == 180);
    }
    // Keep the pipe open through the orderly stop and trace flush.
    host.requestStop(pipe::now());
    waitFor(host, EngineProcess::State::Exited);
    require(host.status().failure == EngineProcess::Failure::None && host.status().exitCode == 0);
}
} // namespace

int wmain(int argc, wchar_t **argv) {
    try {
        require(argc == 7 || argc == 8);
        const std::wstring mode = argv[6];
        require(mode == L"ab" || mode == L"ba" || mode == L"smoke");
        EngineProcess::Config plain;
        plain.executable = argv[1]; plain.base = argv[3];
        if (std::wstring(argv[4]) != L"-") plain.themes = argv[4];
        plain.connections = plain.threads = 1;
        auto measured = plain;
        measured.executable = argv[2]; measured.trace = argv[5];
        if (argc == 8) plain.trace = argv[7]; // PERF-08d: control also emits a host timing trace.
        Reference reference;
        const int runs = mode == L"smoke" ? 1 : 6;
        const bool reverse = mode == L"ba";
        exercise(reverse ? measured : plain, runs, reference, reverse);
        exercise(reverse ? plain : measured, runs, reference, !reverse);
        return 0;
    } catch (...) {
        std::cerr << "PERF-08 host/client or candidate parity check failed\n";
        return 1;
    }
}
