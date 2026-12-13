// CN-10: fixed synthetic inputs, two independent logical clients, no user profile.
#include "../EngineWindows.h"
#include <psapi.h>
#include <iostream>
#include <sstream>

using namespace harukoto::engine;
using Dictionary = std::shared_ptr<const WindowsDictionary>;
static void check(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

// Positive control: the synthetic table contains only one strong join. A and B
// share the same lexicon, not a composition or a learned-word store.
static void synthetic() {
    const std::string data = "MEOWPUUT-PINYIN-2\n"
        "bing\tbing4\t病\t病\t9900\t9900\n"
        "bing\tbing1\t兵\t兵\t9000\t9000\n"
        "lao\tlao3\t老\t老\t9800\t9800\n"
        "# context\n老兵\t10000\t10000\n";
    base_dictionary::Lexicon lex(mpn_lexicon_create(data.data(), data.size()), mpn_lexicon_destroy);
    check(bool(lex), "synthetic lexicon");
    base_dictionary::Session a(mpn_session_create(lex.get()), mpn_session_destroy);
    base_dictionary::Session b(mpn_session_create(lex.get()), mpn_session_destroy);
    check(a && b, "synthetic session");
    mpn_set_segment_context(a.get(), "老");
    check(mpn_set_input(a.get(), "bing") && mpn_set_input(b.get(), "bing"), "synthetic reading");
    const auto first = [](MPNSession *s) {
        check(mpn_candidate_count(s) >= 2 && mpn_candidate_consumed(s, 0) == 4, "homophones");
        return std::string(mpn_candidate(s, 0));
    };
    check(first(a.get()) == "兵" && first(b.get()) == "病", "synthetic promotion or isolation");
    mpn_cancel_composition(a.get());
    check(!*mpn_segment_context(a.get()) && mpn_set_input(a.get(), "bing") && first(a.get()) == "病", "cancel");
}

// Distinct connections deliberately reuse numeric session IDs on one dictionary.
struct Client {
    ServerConnection server;
    uint64_t connection, sequence = 0, composition = 1;
    Frame frame(Kind kind) { return {kind, {connection, 42, 1, composition, ++sequence}, {}}; }
    Client(const Dictionary &dictionary, uint64_t id) : server(42, dictionary), connection(id) {
        check(bool(server.receive({Kind::Hello, {connection, 0, 0, 0, ++sequence}, {}}, 0, 100).response), "hello");
        check(bool(server.receive(frame(Kind::Open), 0, 100).response), "open");
    }
    ServerConnection::Ticket start(const KeyMessage &key) {
        auto request = frame(Kind::Key);
        request.payload = encodePayload(key);
        auto ticket = server.receive(request, 0, 100).work;
        check(bool(ticket), "query admission");
        return ticket;
    }
    CandidatePage finish(const ServerConnection::Ticket &ticket) {
        auto page = ticket->dictionary->query(ticket);
        check(!page.behind && server.complete(ticket, page, 1).response.has_value(), "query completion");
        return page;
    }
    Commit select(const Candidate &word) {
        const auto source = sequence;
        auto request = frame(Kind::Select);
        request.payload = encodePayload(Selection{source, word.id});
        auto result = server.receive(request, 2, 100);
        Commit commit;
        check(result.response && decodePayload(result.response->payload, commit), "selection");
        return commit;
    }
    void cancel() {
        ++composition;
        check(bool(server.receive(frame(Kind::Cancel), 3, 100).response), "cancel");
    }
};
static KeyMessage set(const char *input) {
    KeyMessage key;
    key.action = KeyAction::Set;
    key.input = input;
    return key;
}
static std::string digest(CandidatePage page) {
    // Compare every field (including consumed lengths, ids, flags and order)
    // except the dictionary identity, which necessarily changes with FF14.
    page.identity.clear();
    const auto bytes = encodePayload(page);
    return base_dictionary::sha256(std::string(bytes.begin(), bytes.end()));
}
static void isolation(const Dictionary &dictionary) {
    Client a(dictionary, 1), b(dictionary, 2);
    const auto control = digest(b.finish(b.start(set("bing"))));
    for (bool cancel : {false, true}) {
        auto initial = a.start(set("laob"));
        check(initial->context.empty() && !initial->chineseLocked, "previous composition leaked");
        auto choices = a.finish(initial);
        auto prefix = std::find_if(choices.words.begin(), choices.words.end(), [](const Candidate &word) {
            return word.text == "老" && word.consumed == 3 && word.core;
        });
        check(prefix != choices.words.end() && a.select(*prefix).remaining == "b", "partial selection");
        auto first = a.start(set("bing"));
        auto second = b.start(set("bing"));
        check(first->context == "老" && first->chineseLocked, "lost prefix");
        check(second->context.empty() && !second->chineseLocked, "cross-client context leak");
        check(digest(b.finish(second)) == control, "cross-client candidate drift");
        const auto continued = a.finish(first);
        check(!continued.words.empty(), "empty continuation");
        if (cancel) a.cancel();
        else check(a.select(continued.words.front()).remaining.empty(), "full selection");
    }
    const auto fresh = a.start(set("bing"));
    check(fresh->context.empty() && !fresh->chineseLocked && digest(a.finish(fresh)) == control, "reset");
}

struct Scenario { const char *name, *reading, *prefix, *target, *other, *theme; };
static const Scenario cases[] = {
    {"teacher", "shi", "老", "师", "是", ""},
    {"exam", "shi", "考", "试", "是", ""},
    {"soldier", "bing", "老", "兵", "病", "氷"},
    {"knight", "qishi", "圣", "骑士", "其实", "ナイト"},
    {"warrior", "zhanshi", "老", "战士", "展示", "戦士"},
    {"potion", "tejihuifuyao", "使用", "特级恢复药", "", "エクスポーション"}
};

static void run(const Dictionary &dictionary, bool context, int runs) {
    Client client(dictionary, 3);
    std::string user = memoryDigest(selection_memory::UserWordModel{});
    std::cout << "{\"cases\":[";
    bool comma = false;
    for (bool locked : {true, false}) for (const auto &scenario : cases) {
        auto key = set(scenario.reading);
        key.extended = true;
        key.settings.user = user;
        key.settings.locked = locked;
        if (locked && context) key.settings.context = scenario.prefix;
        const auto page = client.finish(client.start(key)); // warm up
        check(!page.words.empty() && page.identity == dictionary->identity(), "empty or stale page");
        auto rank = [&](const std::string &text, bool direct = false) {
            for (size_t i = 0; i < page.words.size(); ++i) {
                const auto &word = page.words[i];
                if (word.text == text && word.consumed == page.input.size() &&
                    bool(word.flags & candidate_flag::Direct) == direct) return i+1;
            }
            return size_t(0);
        };
        const auto hash = digest(page);
        if (comma) std::cout << ',';
        comma = true;
        std::cout << "{\"id\":\"" << scenario.name << "\",\"locked\":" << (locked ? "true" : "false")
                  << ",\"rank\":" << rank(scenario.target) << ",\"other_rank\":" << rank(scenario.other)
                  << ",\"theme_rank\":" << rank(scenario.theme, true)
                  << ",\"sha256\":\"" << hash << "\",\"us\":[";
        for (int i = 0; i < runs; ++i) {
            const auto ticket = client.start(key);
            const auto begin = std::chrono::steady_clock::now();
            auto result = dictionary->query(ticket);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
            check(client.server.complete(ticket, result, 1).response && digest(result) == hash, "repeat drift");
            std::cout << (i ? "," : "") << us;
        }
        std::cout << "]}";
    }
    PROCESS_MEMORY_COUNTERS_EX memory{};
    check(GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory),
                               sizeof(memory)) != 0, "process memory");
    std::cout << "],\"private_bytes\":" << memory.PrivateUsage << ",\"working_set_bytes\":" << memory.WorkingSetSize
              << ",\"peak_working_set_bytes\":" << memory.PeakWorkingSetSize << "}\n";
}

// FF14-03: read exact (key, Chinese, Japanese) triples from a fixed offline
// fixture. Never expose a user's candidates. Ranks refer to the first engine
// response, not rendered pages. Select each full match in its own test session.
static void preview(const Dictionary &dictionary) {
    const auto user = memoryDigest(selection_memory::UserWordModel{});
    for (std::string line; std::getline(std::cin, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream row(line);
        std::string input, chinese, japanese;
        check(std::getline(row, input, '\t') && std::getline(row, chinese, '\t') && std::getline(row, japanese)
              && !input.empty() && input.find_first_not_of("abcdefghijklmnopqrstuvwxyz") == std::string::npos
              && !chinese.empty() && !japanese.empty() && japanese.find('\t') == std::string::npos, "preview fixture");
        auto key = set(input.c_str());
        key.extended = true;
        key.settings.user = user;
        const auto query = [&](Client &client) {
            auto page = client.finish(client.start(key));
            check(page.input == input && page.identity == dictionary->identity(), "stale preview");
            return page;
        };
        std::string fresh;
        const auto rank = [&](const std::string &target, bool direct) {
            Client client(dictionary, 4);
            const auto page = query(client);
            if (fresh.empty()) fresh = digest(page);
            else check(digest(page) == fresh, "preview repeat drift");
            for (size_t i = 0; i < page.words.size(); ++i) {
                const auto &word = page.words[i];
                if (word.text != target || word.consumed != input.size() ||
                    bool(word.flags & candidate_flag::Japanese) != direct ||
                    bool(word.flags & candidate_flag::Direct) != direct) continue;
                const auto commit = client.select(word);
                check(commit.text == target && commit.remaining.empty() && commit.consumed == input.size(), "preview selection");
                return i + 1;
            }
            return size_t(0);
        };
        const auto zh = rank(chinese, false), ja = rank(japanese, true);
        Client control(dictionary, 5);
        key.settings.locked = true;
        key.settings.context = "使用";
        const auto locked = digest(query(control));
        std::cout << input << '\t' << zh << '\t' << ja << '\t' << fresh << '\t' << locked << '\n';
    }
}

int wmain(int argc, wchar_t **argv) {
    try {
        if (argc == 4 && std::wstring(argv[3]) == L"--ff14-preview") {
            preview(WindowsDictionary::load(argv[1], std::wstring(argv[2]) == L"-" ? L"" : argv[2]));
            return 0;
        }
        check(argc == 5, "usage: probe BASE THEMES_OR_DASH 0_OR_1 RUNS");
        const int context = std::stoi(argv[3]), runs = std::stoi(argv[4]);
        check((context == 0 || context == 1) && runs >= 1 && runs <= 1000, "arguments");
        synthetic();
        auto dictionary = WindowsDictionary::load(argv[1], std::wstring(argv[2]) == L"-" ? L"" : argv[2]);
        isolation(dictionary);
        run(dictionary, context != 0, runs);
        return 0;
    } catch (const std::exception &error) { std::cerr << "CN-10: " << error.what() << '\n'; return 1; }
}
