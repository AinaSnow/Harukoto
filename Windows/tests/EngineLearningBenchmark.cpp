// PERF-04: time only the host's first match + personal lookup after a flush.
// No TSF, IPC, candidate generation, installed dictionaries or user files.
#define NOMINMAX
#define HARUKOTO_MEMORY_TIMING 1
#include "../EngineMemory.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace harukoto::engine;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
constexpr int Entries = 5000, Users = 1000, Warmup = 5, Samples = 50;
constexpr int64_t Hour = 490000;

void require(bool ok) {
    if (!ok) throw std::runtime_error("benchmark invariant");
}

struct Fixture {
    fs::path dir = fs::temp_directory_path() /
        ("harukoto-perf04-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    Fixture() { require(fs::create_directory(dir)); }
    ~Fixture() { std::error_code ec; fs::remove_all(dir, ec); }
};

// Same three Chinese journals as benchmark-cn02.py, with a fixed hour.
std::string key(int n) {
    std::string result(3, 'a');
    for (auto it = result.rbegin(); it != result.rend(); ++it, n /= 26)
        *it = static_cast<char>('a' + n % 26);
    return result;
}

void seed(const fs::path &dir) {
    std::ofstream phrases(dir / "selection-memory.tsv", std::ios::binary);
    std::ofstream words(dir / "selection-memory-words.tsv", std::ios::binary);
    std::ofstream user(dir / "selection-memory-user.tsv", std::ios::binary);
    for (int i = 0; i < Entries; ++i) {
        phrases << "2\ts\tmemk" << key(i) << "\t记忆短语" << i << '\n';
        words << "=250\ts\twdk" << key(i) << "\t词频词" << i << '\t' << Hour << '\n';
    }
    for (int i = 0; i < Users; ++i)
        user << "usrk" << key(i) << "\t自建词" << i << "\t自建詞" << i << '\n';
    phrases.close(); words.close(); user.close();
    require(phrases && words && user);
}

void run(std::ostream &out, bool phrase, bool word, bool sendPhraseDigest) {
    Fixture fixture;
    seed(fixture.dir);
    const auto path = fixture.dir / "selection-memory.tsv";
    selection_memory::Store client(path);
    client.poll();
    client.pollUserWords();
    require(client.model().size() == Entries && client.words().size() == Entries && client.userWords().size() == Users);
    MemoryMirror mirror(path);
    QuerySettings q;
    q.memory = true;
    q.hour = Hour;
    q.user = memoryDigest(client.userWords());
    q.words = memoryDigest(client.words());
    if (sendPhraseDigest) q.phrases = memoryDigest(client.model());
    {
        const auto view = mirror.match(q, GetTickCount64());
        require(view && view->personal(true, Hour));
    }
    // Warm the four-entry history, then replace one different existing key
    // per sample. Real TSF requests send recall instead of a phrase digest.
    out << '[';
    for (int i = 0; i < Warmup + Samples; ++i) {
        if (phrase) client.record("memk" + key(i), "记忆短语" + std::to_string(i), true);
        if (word) client.recordWord("wdk" + key(i), "词频词" + std::to_string(i), true, Hour);
        require(client.flush());
        if (sendPhraseDigest) q.phrases = memoryDigest(client.model());
        if (word) q.words = memoryDigest(client.words());

        memoryTimings = {};
        const auto start = Clock::now();
        const auto view = mirror.match(q, GetTickCount64());
        require(view && view->personal(true, Hour));
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        const auto &t = memoryTimings;
        require(t.refreshCount == (word || sendPhraseDigest ? 1u : 0u));
        if (i < Warmup) continue;
        out << (i == Warmup ? "[" : ",[") << ns << ',' << t.refreshNs << ',' << t.copyNs << ','
            << t.digestNs << ',' << t.personalNs << ',' << t.refreshCount << ',' << t.copyCount << ','
            << t.digestCount << ',' << t.personalCount << ']';
    }
    require(!mirror.stats().reloads && !mirror.stats().behind);
    out << ']';
}
} // namespace

int main() try {
    std::ostringstream out;
    out << "{\"entries\":" << Entries << ",\"user_words\":" << Users << ",\"warmup\":" << Warmup
        << ",\"samples\":" << Samples
        << ",\"columns\":[\"total_ns\",\"refresh_ns\",\"copy_ns\",\"digest_ns\",\"personal_ns\","
           "\"refresh_count\",\"copy_count\",\"digest_count\",\"personal_count\"],\"phrase_digest\":";
    run(out, true, false, true);
    out << ",\"phrase_recall\":";
    run(out, true, false, false);
    out << ",\"word\":";
    run(out, false, true, false);
    out << ",\"phrase_and_word\":";
    run(out, true, true, false);
    std::cout << out.str() << "}\n";
    return std::cout ? 0 : 1;
} catch (...) {
    std::cerr << "PERF-04 benchmark failed\n";
    return 1;
}
