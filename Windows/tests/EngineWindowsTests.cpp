#include "../EngineWindows.h"
#include "../EngineExecutor.h"
#include "../EngineMemoryReclaimer.h"
#include <atomic>
#include <cassert>
#include <future>
#include <iostream>
#include <sstream>
#include <thread>
#include <tuple>
using namespace harukoto::engine;
static bool writable(const std::filesystem::path &path) {
    const auto handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    CloseHandle(handle); return true;
}
struct Peer {
    ServerConnection server;
    uint64_t seq = 0, composition = 1;
    explicit Peer(std::shared_ptr<const WindowsDictionary> dictionary) : server(42, std::move(dictionary)) {
        Frame hello{Kind::Hello,{1,0,0,0,++seq},{}};
        assert(server.receive(hello,0,100).response);
        assert(server.receive(frame(Kind::Open),0,100).response);
    }
    Frame frame(Kind kind) { return {kind,{1,42,1,composition,++seq},{}}; }
    ServerConnection::Ticket query(const std::string &input, bool simplified = true) {
        ServerConnection::Ticket result;
        for (size_t i=0; i<input.size(); ++i) {
            auto request = frame(Kind::Key);
            request.payload = encodePayload(KeyMessage{KeyAction::Text,static_cast<uint8_t>(input[i]),simplified});
            auto accepted = server.receive(request,0,100); assert(accepted.work); result = accepted.work;
            // Advance intermediate keys without expensive candidate generation.
            if (i+1<input.size()) assert(server.complete(result,{result->input,false,{}},1).response);
        }
        return result;
    }
};
static bool contains(const CandidatePage &page, const std::string &text) {
    return std::any_of(page.words.begin(),page.words.end(),[&](const auto &c) { return c.text==text; });
}
static CandidatePage query(std::shared_ptr<const WindowsDictionary> dictionary, const std::string &input, bool hans=true) {
    Peer peer(dictionary); auto ticket=peer.query(input,hans);
    auto result=dictionary->query(ticket);
    assert(peer.server.complete(ticket,result,1).response);
    return result;
}
static void choose(std::shared_ptr<const WindowsDictionary> dictionary, const std::string &input, const std::string &text, bool hans=true) {
    Peer peer(dictionary); auto ticket=peer.query(input,hans); auto page=dictionary->query(ticket);
    auto response=peer.server.complete(ticket,page,1); assert(response.response);
    const auto found=std::find_if(page.words.begin(),page.words.end(),[&](const auto &word) { return word.text==text; });
    assert(found!=page.words.end());
    auto request=peer.frame(Kind::Select); request.payload=encodePayload(Selection{ticket->request.id.request,found->id});
    auto selected=peer.server.receive(request,2,100); Commit commit;
    assert(selected.response && decodePayload(selected.response->payload,commit));
    assert(commit.text==text && commit.remaining.empty() && commit.consumed==input.size());
    assert(peer.server.receive(request,3,100).status==ServerConnection::Status::Replay);
}
static void directComparison(std::shared_ptr<const WindowsDictionary> dictionary, const std::string &input, bool hans, bool locked=false) {
    Peer peer(dictionary); const auto ticket=peer.query(input,hans);
    auto ticketCopy=std::make_shared<ServerConnection::Work>(*ticket); ticketCopy->chineseLocked=locked;
    auto session=dictionary->base().session(hans);
    for(char c:input) assert(mpn_key(session.get(),c));
    WordEvidence evidence; evidence.open(dictionary->base().databasePath()); assert(evidence.ready());
    auto lookup=[&](const std::string &reading) { return evidence.dictionary(reading,hans); };
    auto formal=windowsCandidates(session.get(),dictionary->words(),lookup,locked);
    for(int i=0;i<3 && mpn_candidates_can_expand(session.get());++i) {
        mpn_expand_candidates(session.get());
        appendCandidateExpansion(session.get(),formal,windowsCandidates(session.get(),dictionary->words(),lookup,locked));
    }
    std::vector<Candidate> expected;
    for(size_t i=0;i<formal.size();++i) {
        auto text=formal[i].text; size_t consumed=input.size();
        if(formal[i].coreIndex) {
            const auto index=*formal[i].coreIndex;
            text.resize(text.size()-mpn_candidate_literal_tail(session.get(),index));
            consumed=mpn_candidate_consumed(session.get(),index);
        }
        if(!text.empty() && consumed) expected.push_back({i+1,static_cast<uint32_t>(consumed),text,formal[i].annotation});
    }
    for(size_t p=0;p*16<expected.size();++p) {
        auto work=std::make_shared<ServerConnection::Work>(*ticketCopy); work->page=static_cast<uint32_t>(p);
        const auto actual=dictionary->query(work);
        assert(actual.words.size()==std::min(size_t(16),expected.size()-p*16));
        for(size_t i=0;i<actual.words.size();++i) {
            const auto &a=actual.words[i], &b=expected[p*16+i];
            assert(a.id==b.id && a.text==b.text && a.consumed==b.consumed && a.reading==b.reading);
        }
        assert(actual.more==(p*16+actual.words.size()<expected.size()));
    }
    // Exactly past the final page and the protocol's last legal page must not
    // invent more results when earlier pages stopped after a lookahead choice.
    for (const auto p : {static_cast<uint32_t>((expected.size()+15)/16), uint32_t(4095)}) {
        auto work=std::make_shared<ServerConnection::Work>(*ticketCopy); work->page=p;
        const auto actual=dictionary->query(work); assert(actual.words.empty() && !actual.more);
    }
}
static void latePageSelection(std::shared_ptr<const WindowsDictionary> dictionary) {
    Peer peer(dictionary); auto work=peer.query("fanyeceshi");
    auto page=dictionary->query(work); assert(page.more);
    assert(peer.server.complete(work,page,1).response);
    size_t pages=1; std::set<uint64_t> ids;
    for (;;) {
        for (const auto &word : page.words) assert(ids.insert(word.id).second);
        if (!page.more) break;
        auto next=peer.frame(Kind::Key); next.payload=encodePayload(KeyMessage{KeyAction::PageNext,0,true});
        const auto scheduled=peer.server.receive(next,2,100); assert(scheduled.work);
        work=scheduled.work; page=dictionary->query(work);
        assert(peer.server.complete(work,page,3).response); assert(++pages<100);
    }
    assert(pages>=3 && !page.words.empty());
    const auto word=page.words.back();
    auto select=peer.frame(Kind::Select); select.payload=encodePayload(Selection{work->request.id.request,word.id});
    const auto selected=peer.server.receive(select,4,100); Commit commit;
    assert(selected.response && decodePayload(selected.response->payload,commit));
    assert(commit.text==word.text && commit.consumed==word.consumed && commit.remaining==work->input.substr(word.consumed));
    assert(peer.server.receive(select,5,100).status==ServerConnection::Status::Replay);
}
static void backgroundQueries(std::shared_ptr<const WindowsDictionary> dictionary) {
    Executor executor(2,3,[](const auto &work) {
        if (!work->dictionary) throw std::invalid_argument("missing query snapshot");
        return work->dictionary->query(work);
    },[] { return 0; });
    Peer japanese(dictionary), chinese(dictionary), theme(dictionary);
    const auto japan=japanese.query("riben"), supplement=chinese.query("ceshibuci"), ff14=theme.query("tejihuifuyao",false);
    for(const auto &work:{japan,supplement,ff14}) assert(executor.submit(work)==Executor::Admission::Accepted);
    for(int i=0;i<3;++i) {
        auto result=executor.takeUntil(std::chrono::steady_clock::now()+std::chrono::seconds(10));
        assert(result && result->page);
        if(result->work==japan) {
            assert(contains(*result->page,"日本") && contains(*result->page,"にほん"));
            assert(result->deliver(japanese.server,1).response);
        } else if(result->work==supplement) {
            assert(contains(*result->page,"旧补词")); assert(result->deliver(chinese.server,1).response);
        } else {
            assert(result->work==ff14 && contains(*result->page,"特級恢復藥")); assert(result->deliver(theme.server,1).response);
        }
    }
    // Actual adapter precondition failure is returned as a typed terminal error.
    Peer missing({}); const auto invalid=missing.query("a");
    assert(executor.submit(invalid)==Executor::Admission::Accepted);
    auto failed=executor.takeUntil(std::chrono::steady_clock::now()+std::chrono::seconds(10));
    assert(failed && !failed->page && failed->error==ErrorCode::Backend);
    assert(failed->deliver(missing.server,1).status==ServerConnection::Status::Failed && missing.server.closed());
    executor.stop(); executor.join();
}
// PERF-04: test_engine_windows.py owns this temporary directory. Model the
// writing TSF and a separate reader using the engine's normal query path.
static void learningRefresh(std::shared_ptr<const WindowsDictionary> dictionary, const std::filesystem::path &path) {
    selection_memory::Store writer(path);
    const auto mirror=dictionary->memoryMirror();
    const auto settings=[&](bool enabled=true) {
        QuerySettings q;
        q.memory=enabled;
        q.hour=500000;
        q.user=memoryDigest(writer.userWords());
        if(enabled) {
            q.phrases=memoryDigest(writer.model());
            q.words=memoryDigest(writer.words());
        }
        return q;
    };
    const auto page=[&](const QuerySettings &q) {
        Peer peer(dictionary);
        auto request=peer.frame(Kind::Key);
        request.payload=encodePayload(KeyMessage{KeyAction::Set,0,true,true,q,"ceshi"});
        auto job=peer.server.receive(request,1,100);
        assert(job.work);
        return dictionary->query(job.work);
    };
    const auto empty=settings();
    const auto initial=mirror->match(empty,100);
    assert(initial && !initial->personal(false,empty.hour));
    const auto firstTable=initial->personal(true,empty.hour);
    assert(firstTable && firstTable!=initial->personal(true,empty.hour+1));

    writer.record("ceshi","测甲",true);
    assert(writer.flush());
    const auto phrase=settings();
    const auto a=mirror->match(phrase,101);
    assert(a && &a->words==&initial->words && &a->user==&initial->user);
    assert(a->personal(true,phrase.hour)==firstTable);
    assert(initial->phrases.recall("ceshi",true).empty());
    assert(page(phrase).words.at(0).text=="测甲");

    // A second application teaches a word while the first is still listing
    // its remaining segment. Neither the old recall nor its table may drift.
    writer.recordWord("ceshi","测试",true,phrase.hour);
    assert(writer.flush());
    const auto word=settings();
    assert(word.words!=phrase.words);
    const auto b=mirror->match(word,102);
    assert(b && &b->phrases==&a->phrases && &b->user==&a->user);
    const auto learned=b->personal(true,word.hour);
    assert(learned && learned!=firstTable && !b->personal(false,word.hour));
    writer.record("ceshi","测乙",true);
    assert(writer.flush());
    const auto newer=settings();
    const auto c=mirror->match(newer,103);
    assert(c && c->personal(true,newer.hour)==learned);
    assert(page(newer).words.at(0).text=="测乙");
    assert(page(phrase).words.at(0).text=="测甲");
    assert(mirror->match(phrase,104)==a && a->personal(true,phrase.hour)==firstTable);
    auto pending=newer;
    pending.phrases.clear();
    pending.remembered={"测丙"};
    assert(page(pending).words.at(0).text=="测丙");
    assert(mirror->stats().reloads==0 && mirror->stats().behind==0);

    { std::ofstream out(writer.userWordsFile(),std::ios::binary); out<<"ce'shi\t测丁\n"; }
    assert(writer.pollUserWords(105,0));
    const auto off=settings(false);
    const auto d=mirror->match(off,105);
    assert(d && &d->words==&c->words && &d->phrases==&c->phrases);
    assert(d->personal(true,newer.hour)!=learned && d->personal(false,1)==d->personal(false,2));
    assert(contains(page(off),"测丁") && !contains(page(off),"测乙"));

    // Same byte count defeats the append cursor. An exact digest mismatch
    // must force a full read, even when the new journal revision repeats.
    const auto rewrite=[&](const std::string &text) {
        const auto size=std::filesystem::file_size(path);
        { std::ofstream out(path,std::ios::binary);
          out<<selection_memory::Model::row("ceshi","测甲",true)<<selection_memory::Model::row("ceshi",text,true); }
        assert(std::filesystem::file_size(path)==size);
        selection_memory::Store fresh(path);
        fresh.poll();
        auto q=settings();
        q.phrases=memoryDigest(fresh.model());
        return q;
    };
    const auto rewritten=rewrite("测戊");
    assert(mirror->match(rewritten,2000) && mirror->stats().reloads==1);
    assert(page(rewritten).words.at(0).text=="测戊");
    const auto again=rewrite("测己");
    assert(!mirror->match(again,2999) && mirror->stats().behind==1);
    assert(mirror->match(again,3000) && mirror->stats().reloads==2);
    assert(page(again).words.at(0).text=="测己");

    { std::ofstream truncate(path,std::ios::binary); }
    assert(std::filesystem::remove(writer.wordsFile()));
    assert(std::filesystem::remove(writer.userWordsFile()));
    const auto cleared=mirror->match(empty,3001);
    assert(cleared && !cleared->personal(false,1) && mirror->stats().reloads==2);
    assert(!contains(page(empty),"测丁") && !contains(page(empty),"测己"));
    auto unavailable=empty;
    unavailable.words=word.words;
    const auto fallback=page(unavailable);
    assert(fallback.behind && fallback.words.empty());
    assert(!page(empty).behind && a->phrases.recall("ceshi",true).at(0)=="测甲");
}
// A TSF normally supplies recall, not a phrase digest. A later explicit
// request must still see the historical phrase snapshot, even across a
// word-only revision and simultaneous first readers of that snapshot.
static void lazyPhraseDigest(const std::filesystem::path &path) {
    selection_memory::Store writer(path);
    MemoryMirror mirror(path);
    auto recall=[&] {
        QuerySettings q;
        q.memory=true;
        q.user=memoryDigest(writer.userWords());
        q.words=memoryDigest(writer.words());
        q.remembered=writer.recall("ceshi",true);
        return q;
    };
#ifdef HARUKOTO_MEMORY_TIMING
    memoryTimings={};
#endif
    assert(mirror.match(recall(),1));
#ifdef HARUKOTO_MEMORY_TIMING
    assert(memoryTimings.copyCount==3 && memoryTimings.digestCount==2);
    memoryTimings={};
#endif
    writer.record("ceshi","测甲",true);
    writer.recordWord("ceshi","测试",true,500000);
    assert(writer.flush());
    auto first=recall();
    const auto a=mirror.match(first,2);
    assert(a && a->phrases.recall("ceshi",true)==first.remembered);
    first.phrases=memoryDigest(writer.model());
    first.remembered.clear();
#ifdef HARUKOTO_MEMORY_TIMING
    assert(memoryTimings.copyCount==2 && memoryTimings.digestCount==1);
    memoryTimings={};
#endif
    writer.recordWord("ceshi","测试",true,500001);
    assert(writer.flush());
    auto second=recall();
    const auto b=mirror.match(second,3);
    assert(b && b!=a && &a->phrases==&b->phrases && !b->matches(first));
    second.phrases=first.phrases;
    second.remembered.clear();
    writer.record("ceshi","测乙",true);
    writer.recordWord("ceshi","测试",true,500002);
    assert(writer.flush());
    const auto current=mirror.match(recall(),4);
    assert(current && current!=b && !current->matches(second));
#ifdef HARUKOTO_MEMORY_TIMING
    assert(memoryTimings.copyCount==3 && memoryTimings.digestCount==2);
    memoryTimings={};
#endif
    std::promise<void> start;
    auto gate=start.get_future().share();
    std::vector<std::future<uint64_t>> readers;
    for(int i=0;i<4;++i) {
        readers.push_back(std::async(std::launch::async,[&,gate,i]() -> uint64_t {
#ifdef HARUKOTO_MEMORY_TIMING
            memoryTimings={};
#endif
            gate.wait();
            assert(i%2 ? a->matches(first) : b->matches(second));
#ifdef HARUKOTO_MEMORY_TIMING
            return memoryTimings.digestCount;
#else
            return 0;
#endif
        }));
    }
    start.set_value();
    uint64_t hashes=0;
    for(auto &reader:readers) hashes+=reader.get();
    assert(mirror.match(first,5)==a && mirror.match(second,6)==b);
    auto wrong=second;
    wrong.phrases=memoryDigest(writer.model());
    assert(!b->matches(wrong) && !mirror.match(wrong,7));
    assert(mirror.stats().reloads==1 && mirror.stats().behind==1);
#ifdef HARUKOTO_MEMORY_TIMING
    // A full reopen for the unknown state hashes only current words/user.
    assert(hashes==1 && memoryTimings.digestCount==2);
#endif
}
// Keep a finalizer in flight while the caller fills the only remaining
// slot. Events determine ordering; timeouts are deadlock guards only.
static void boundedRetirement() {
    static_assert(MemoryReclaimer::Capacity==2);
    const auto guard=std::chrono::seconds(20);
    const auto caller=std::this_thread::get_id();
    std::promise<void> firstStarted, releaseFirst, secondStarted, releaseSecond, stopping;
    auto firstGate=releaseFirst.get_future(), secondGate=releaseSecond.get_future();
    std::atomic<int> finished{0};
    auto queue=std::make_unique<MemoryReclaimer>();
    using Item=std::shared_ptr<const void>;
    Item first(&firstStarted,[&](const void *) {
        assert(std::this_thread::get_id()!=caller);
        firstStarted.set_value();
        assert(firstGate.wait_for(guard)==std::future_status::ready);
        ++finished;
    });
    Item second(&secondStarted,[&](const void *) {
        secondStarted.set_value();
        assert(secondGate.wait_for(guard)==std::future_status::ready);
        ++finished;
    });
    Item overflow(&finished,[&](const void *) {
        assert(std::this_thread::get_id()==caller);
        ++finished;
    });
    assert(queue->tryRetire(first) && !first);
    assert(firstStarted.get_future().wait_for(guard)==std::future_status::ready);
    assert(queue->tryRetire(second) && !second);
    assert(!queue->tryRetire(overflow) && overflow && overflow.use_count()==1);
    overflow.reset(); // Saturation must permit synchronous release on the caller.
    assert(finished==1);

    auto shutdown=std::async(std::launch::async,[&,owner=std::move(queue)]() mutable {
        stopping.set_value();
        owner.reset();
        return finished.load();
    });
    assert(stopping.get_future().wait_for(guard)==std::future_status::ready);
    releaseFirst.set_value();
    assert(secondStarted.get_future().wait_for(guard)==std::future_status::ready);
    assert(shutdown.wait_for(std::chrono::seconds(0))!=std::future_status::ready);
    releaseSecond.set_value();
    assert(shutdown.wait_for(guard)==std::future_status::ready && shutdown.get()==3);
}

// The queue holds retired objects, not additional queryable history. A reader
// can keep an evicted view alive even after the mirror and worker shut down.
static void historyChurn(const std::filesystem::path &path) {
    std::shared_ptr<const MemoryView> pinned;
    std::vector<std::weak_ptr<const MemoryView>> views;
    std::vector<QuerySettings> states;
    {
        selection_memory::Store writer(path);
        MemoryMirror mirror(path);
        for(int i=0;i<10;++i) {
            writer.record("ceshi",i ? "测乙" : "测甲",true);
            writer.recordWord("ceshi","测试",true,500000+i);
            assert(writer.flush());
            QuerySettings q;
            q.memory=true;
            q.phrases=memoryDigest(writer.model());
            q.words=memoryDigest(writer.words());
            q.user=memoryDigest(writer.userWords());
            auto view=mirror.match(q,100+i);
            assert(view);
            if(!i) pinned=view;
            views.push_back(view);
            states.push_back(q);
        }
        const auto counts=mirror.stats();
        assert(counts.queued+counts.synchronous==5 && counts.queued>0);
        for(size_t i=5;i<10;++i) {
            const auto view=mirror.match(states[i],200+i);
            assert(view && view==views[i].lock());
        }
        assert(mirror.stats().reloads==0);
        assert(!mirror.match(states[4],300) && !mirror.match(states[0],301));
        assert(mirror.stats().reloads==1 && mirror.stats().behind==2);
        assert(mirror.match(states.back(),302));
    }
    for(size_t i=1;i<views.size();++i) assert(views[i].expired());
    assert(pinned->matches(states.front()) && pinned->phrases.recall("ceshi",true).at(0)=="测甲");
    assert(pinned->personal(true,500000));
    pinned.reset();
    assert(views.front().expired());
}
// Exercise real journal revisions and compare the incremental table with
// a fresh one built from the same snapshot, including learned and user-word scores.
static void personalUpdates(const WindowsDictionary &dictionary,const std::filesystem::path &path) {
    constexpr int64_t hour=500000;
    selection_memory::Store writer(path);
    auto mirror=std::make_unique<MemoryMirror>(path);
    uint64_t now=1000;
    const auto publish=[&] {
        assert(writer.flush());
        QuerySettings q;
        q.memory=true;
        q.hour=hour;
        q.words=memoryDigest(writer.words());
        q.user=memoryDigest(writer.userWords());
        auto view=mirror->match(q,++now);
        assert(view && mirror->stats().reloads==0);
        return view;
    };
    enum class Build { Full, Delta, Cached };
    const auto verify=[&](const auto &view,int64_t at,Build mode) {
#ifdef HARUKOTO_MEMORY_TIMING
        memoryTimings={};
#else
        (void)mode;
#endif
        const auto actual=view->personal(true,at);
        assert(actual && actual==view->personal(true,at));
#ifdef HARUKOTO_MEMORY_TIMING
        assert(memoryTimings.personalCount==(mode==Build::Cached ? 0u : 1u));
        assert(memoryTimings.personalDeltaCount==(mode==Build::Delta ? 1u : 0u));
#endif
        const auto full=buildPersonal(&view->words,at,view->user);
        assert(mpn_personal_word_count(actual.get())==mpn_personal_word_count(full.get()));
        for(bool script:{false,true}) {
            auto a=dictionary.base().session(script), b=dictionary.base().session(script);
            mpn_set_personal(a.get(),actual.get());
            mpn_set_personal(b.get(),full.get());
            for(const auto *reading:{"gongsi","gs","shi","shijian"}) {
                assert(mpn_set_input(a.get(),reading) && mpn_set_input(b.get(),reading));
                const auto count=mpn_candidate_count(a.get());
                assert(count && count==mpn_candidate_count(b.get()));
                for(size_t i=0;i<count;++i) {
                    MPNCandidateInfo x{},y{};
                    assert(mpn_candidate_info(a.get(),i,&x,sizeof(x)) && mpn_candidate_info(b.get(),i,&y,sizeof(y)));
                    assert(std::string(mpn_candidate(a.get(),i))==mpn_candidate(b.get(),i));
                    assert(x.kind==y.kind && x.score_kind==y.score_kind && x.score==y.score);
                    assert(x.consumed_bytes==y.consumed_bytes && x.remaining_offset_bytes==y.remaining_offset_bytes);
                    assert(mpn_candidate_personal(a.get(),i)==mpn_candidate_personal(b.get(),i));
                }
            }
        }
    };
    writer.recordWord("gongsi","公司",true,hour);
    writer.recordWord("gongsi","公司",false,hour);
    const auto original=publish();
    verify(original,hour,Build::Full);
    writer.recordWord("gongsi","公私",true,hour);
    writer.recordWord("shi","时",true,hour);
    const auto learned=publish();
    verify(learned,hour,Build::Delta);
    verify(learned,hour+2000,Build::Full); // A new hour must not inherit expired weights.
    assert(writer.forgetWord("gongsi","公私",true,hour));
    assert(writer.forgetWord("gongsi","公司",true,hour));
    const auto removed=publish();
    verify(removed,hour,Build::Delta);
    { std::ofstream user(writer.userWordsFile(),std::ios::binary); user<<"shi'jian\t试键\t試鍵\n"; }
    assert(writer.pollUserWords(++now,0));
    writer.recordWord("shi","是",true,hour);
    const auto edited=publish();
    verify(edited,hour,Build::Full);
    // A warmed user index must survive a delta at the group limit.
    // Exceed each limit independently: 33 groups, then 130 entries.
    const auto append=[&](char prefix,int groups,int texts) {
        for(int i=0;i<groups;++i) {
            std::string reading(1,prefix);
            reading+=static_cast<char>('a'+i/26);
            reading+=static_cast<char>('a'+i%26);
            for(int j=0;j<texts;++j) writer.recordWord(reading,"甲"+std::to_string(j),true,hour);
        }
    };
    writer.recordWord("gongsi","公司",true,hour);
    append('q',31,1);
    verify(publish(),hour,Build::Delta);
    append('r',33,1);
    verify(publish(),hour,Build::Full);
    append('t',26,5);
    auto large=publish();
    verify(large,hour,Build::Full);
    // Neither the prior view nor its cache is owned by its successor.
    writer.recordWord("shi","时",true,hour);
    const auto orphan=publish();
    std::weak_ptr<const MemoryView> prior=large;
    large.reset();
    mirror.reset();
    assert(prior.expired());
    verify(orphan,hour,Build::Full);
    verify(original,hour,Build::Cached);
    verify(learned,hour,Build::Cached);
}

// Reproduce the pre-PERF-05b concatenate + stable sort and byte framing
// independently of the optimized reader, merge and incremental hash.
static void checkTheme(const WindowsDictionary &dictionary,const std::string &generation,
                       const std::string &personal,const std::string &theme) {
    auto expected=dictionary.base().words();
    const auto append=[&](const std::string &data,bool themed) {
        std::istringstream rows(data);
        for(auto &word:readJapaneseWords(rows)) {
            word.theme=themed;
            expected.push_back(std::move(word));
        }
    };
    append(personal,false); append(theme,true);
    std::stable_sort(expected.begin(),expected.end(),[](const auto &a,const auto &b){ return a.weight>b.weight; });
    assert(dictionary.words().size()==expected.size());
    const auto fields=[](const JapaneseWord &w) {
        return std::tie(w.reading,w.text,w.weight,w.kana,w.source,w.chinese,w.theme);
    };
    const auto hash=personal.empty() ? std::string{} : base_dictionary::sha256(personal);
    assert(dictionary.identity()==dataIdentity(dictionary.base().generation(),generation,hash));
    std::string framed;
    const auto field=[&](const std::string &s){ framed+=std::to_string(s.size())+":"+s; };
    field(dictionary.base().generation()); field(generation); field(hash);
    for(size_t i=0;i<expected.size();++i) {
        const auto &w=expected[i];
        assert(fields(dictionary.words()[i])==fields(w));
        field(w.reading); field(w.text); field(std::to_string(w.weight));
        field(w.kana); field(w.source); field(w.chinese); field(w.theme ? "1" : "0");
    }
    assert(dictionary.generation()==base_dictionary::sha256(framed));
}

static void themeSwitch(const WindowsDictionary &initial,const std::filesystem::path &root) {
    const auto personal=root/"personal.tsv";
    const auto write=[](const std::filesystem::path &path,const std::string &bytes) {
        std::ofstream file(path,std::ios::binary); file<<bytes; assert(file);
    };
    const auto publish=[&](const std::string &gen,const std::string &rows) {
        std::filesystem::create_directories(root/gen);
        write(root/gen/"enabled.tsv",rows);
        write(root/"CURRENT",gen);
    };
    const auto load=[&](const std::filesystem::path &profile) {
        return WindowsDictionary::load({},root,profile,{},initial.baseSnapshot(),initial.memoryMirror());
    };
    // The test base has two abc rows at 5000. Personal rows arrive unsorted,
    // and theme duplicates must survive even when the display collapses them.
    const std::string a(32,'a'), b(32,'b'), c(32,'c');
    const std::string own="abc|個人甲|5000||english|\nlo|下|1||english|\n"
                          "hi|上|10000||english|\nabc|個人乙|5000||english|\n";
    const std::string ties="abc|主題甲|5000||english|\nabc|主題乙|5000||english|\nabc|主題甲|5000||english|\n";
    const auto first=ties+"testtheme|旧版| +09000|きゅうばん|english|旧主题\n";
    const auto second=ties+"testtheme|新版|9000|しんばん|english|新主题";
    publish(a,first); write(personal,own);
    const auto old=load(personal);
    assert(old->baseSnapshot()==initial.baseSnapshot());
    checkTheme(*old,a,own,first);
    directComparison(old,"abc",true);
    Peer peer(old);
    publish(b,ties+"broken\n");
    bool failed=false;
    try { load(personal); } catch(const std::runtime_error &) { failed=true; }
    assert(failed);
    const auto pending=peer.query("testtheme");
    assert(pending->dictionary==old && contains(old->query(pending),"旧版"));
    publish(b,second);
    const auto next=load(personal);
    checkTheme(*next,b,own,second);
    assert(next->identity()!=old->identity() && next->generation()!=old->generation());
    peer.server.setDictionary(next,next->identity());
    bool refused=false;
    try { next->query(pending); } catch(const std::invalid_argument &) { refused=true; }
    assert(refused);
    const auto pinned=pending->dictionary->query(pending);
    assert(pinned.identity==old->identity() && contains(pinned,"旧版") && !contains(pinned,"新版"));
    assert(peer.server.complete(pending,pinned,1).response);
    const auto staleCursor=[&](KeyAction action,const std::string &identity) {
        auto request=peer.frame(Kind::Key); request.payload=encodePayload(KeyMessage{action,0,true});
        const auto result=peer.server.receive(request,2,100);
        CandidatePage declined;
        assert(result.status==ServerConnection::Status::Reply && !result.work && result.response);
        assert(decodePayload(result.response->payload,declined) && declined.input=="testtheme");
        assert(declined.behind && declined.identity==identity && declined.words.empty() && !declined.more);
        const auto replay=peer.server.receive(request,2,100);
        assert(replay.status==ServerConnection::Status::Replay && replay.response->payload==result.response->payload);
    };
    staleCursor(KeyAction::PageNext,next->identity());
    auto select=peer.frame(Kind::Select);
    select.payload=encodePayload(Selection{pending->request.id.request,pinned.words.front().id});
    assert(peer.server.receive(select,2,100).reason==ServerConnection::Reason::Candidate);
    auto refresh=peer.frame(Kind::Key); refresh.payload=encodePayload(KeyMessage{KeyAction::Refresh,0,true});
    const auto fresh=peer.server.receive(refresh,2,100).work;
    assert(fresh && fresh->dictionary==next);
    const auto page=next->query(fresh);
    assert(page.identity==next->identity() && contains(page,"新版") && !contains(page,"旧版"));
    assert(peer.server.complete(fresh,page,3).response);
    assert(peer.server.complete(pending,pinned,4).reason==ServerConnection::Reason::Stale);
    // A faulty publisher reusing CURRENT cannot hide a change to frozen rows.
    publish(b,first);
    const auto reused=load(personal);
    assert(reused->identity()==next->identity() && reused->generation()!=next->generation());
    peer.server.setDictionary(reused,reused->identity());
    staleCursor(KeyAction::PageNext,reused->identity());
    staleCursor(KeyAction::PagePrevious,reused->identity());
    // An idle client must not keep a retired dictionary alive.
    auto transient = load(personal);
    std::weak_ptr<const WindowsDictionary> retired = transient;
    Peer idle(transient);
    {
        const auto query = idle.query("testtheme");
        assert(idle.server.complete(query, transient->query(query), 1).response);
    }
    transient.reset();
    idle.server.setDictionary(next,next->identity());
    assert(retired.expired());
    checkTheme(*reused,b,own,first);
    publish(c,"");
    checkTheme(*load({}),c,"","");
    checkTheme(*load(personal),c,own,"");
}

int main(int argc,char **argv) {
    try {
        assert(argc==5);
        const auto first=std::filesystem::u8path(argv[1]), second=std::filesystem::u8path(argv[2]);
        const auto theme=std::filesystem::u8path(argv[3]), personal=std::filesystem::u8path(argv[4]);
        lazyPhraseDigest(personal.parent_path()/"perf04-lazy.tsv");
        boundedRetirement();
        historyChurn(personal.parent_path()/"perf04-churn.tsv");
        std::weak_ptr<const WindowsDictionary> weak;
        ServerConnection::Ticket retained;
        {
            auto old=WindowsDictionary::load(first,theme,personal); weak=old;
            themeSwitch(*old,personal.parent_path()/"perf05b-themes");
            personalUpdates(*old,personal.parent_path()/"perf04-personal.tsv");
            const auto memory=personal.parent_path()/"perf04.tsv";
            learningRefresh(WindowsDictionary::load(first,theme,personal,memory,old->baseSnapshot()),memory);
            assert(!writable(first/"language-evidence.sqlite"));
            assert(contains(query(old,"ceshibuci"),"旧补词"));
            auto japan=query(old,"riben");
            assert(contains(japan,"日本") && contains(japan,"にほん"));
            assert(std::any_of(japan.words.begin(),japan.words.end(),[](const auto &c) { return c.text=="日本" && !c.reading.empty(); }));
            assert(contains(query(old,"eat"),"食べる"));
            assert(contains(query(old,"tejihuifuyao"),"特级恢复药"));
            assert(contains(query(old,"tejihuifuyao",false),"特級恢復藥"));
            assert(contains(query(old,"testcoffee"),"珈琲"));
            backgroundQueries(old);
            choose(old,"riben","日本"); choose(old,"riben","にほん");
            choose(old,"ceshibuci","旧补词"); choose(old,"eat","食べる");
            choose(old,"tejihuifuyao","特级恢复药"); choose(old,"tejihuifuyao","特級恢復藥",false);
            for(const auto &input:{"riben","ceshibuci","tejihuifuyao","nihaoz","nihao","fanyeceshi"})
                directComparison(old,input,true);
            directComparison(old,"fanyeceshi",false);
            latePageSelection(old);
            // Controlled source-empty aliases exercise mixed-prefix/suffix/
            // middle indexing, equal-weight first-match order and excluded EN aliases.
            assert(contains(query(old,"ceshibuciabc"),"旧补词世界"));
            assert(contains(query(old,"abcceshibuci"),"世界旧补词"));
            assert(contains(query(old,"ceshibuciabcceshibuci"),"旧补词世界旧补词"));
            for(const auto &input:{"ceshibuciabc","abcceshibuci","ceshibuciabcceshibuci",
                                  "ceshibuciabcd","ceshibuciab","ni'hao","ni3hao3"})
                directComparison(old,input,true);
            directComparison(old,"tejihuifuyao",false);
            directComparison(old,"riben",true,true);
            Peer peer(old); auto pending=peer.query("testcoffee"); retained=pending;
            { std::ofstream file(personal,std::ios::binary); file<<"testcoffee|コーヒー|5000|こーひー|english|咖啡\n"; }
            auto newer=WindowsDictionary::load(second,theme,personal);
            assert(newer->generation()!=old->generation());
            assert(contains(query(newer,"ceshibuci"),"新补词"));
            assert(contains(query(newer,"testcoffee"),"コーヒー"));
            // Pre-step-7: theme/personal reload reuses the pinned base snapshot
            // without reloading the base lexicon or SQLite database.
            auto reused=WindowsDictionary::load(first,theme,personal,{},old->baseSnapshot(),old->memoryMirror());
            assert(reused->baseSnapshot().get()==old->baseSnapshot().get());
            assert(reused->identity()!=old->identity());
            assert(contains(query(reused,"ceshibuci"),"旧补词"));
            assert(contains(query(reused,"testcoffee"),"コーヒー"));
            assert(contains(old->query(pending),"珈琲"));
            bool mismatch=false;
            try { newer->query(pending); } catch(const std::invalid_argument &) { mismatch=true; }
            assert(mismatch);
            auto cancel=peer.frame(Kind::Cancel); cancel.id.composition=++peer.composition;
            assert(peer.server.receive(cancel,2,100).response);
            assert(peer.server.complete(pending,old->query(pending),3).reason==ServerConnection::Reason::Stale);
            // Actual concurrent SQLite connections on separate worker threads.
            std::vector<std::future<void>> workers;
            for(int i=0;i<4;++i) workers.push_back(std::async(std::launch::async,[old,i] {
                for(int round=0;round<3;++round) {
                    auto p=query(old,"zhongguo",i%2==0);
                    assert(p.words.front().text==(i%2==0 ? "中国" : "中國"));
                    assert(contains(query(old,"riben",i%2==0),"にほん"));
                }
            }));
            for(auto &worker:workers) worker.get();
            // Partial selection keeps context and suppresses Japanese bridge choices.
            Peer partial(old); auto job=partial.query("nihaoz");
            auto page=old->query(job); auto completed=partial.server.complete(job,page,1); assert(completed.response);
            auto word=std::find_if(page.words.begin(),page.words.end(),[](const auto &c) { return c.text=="你好" && c.consumed==5; });
            assert(word!=page.words.end());
            auto select=partial.frame(Kind::Select); select.payload=encodePayload(Selection{job->request.id.request,word->id});
            assert(partial.server.receive(select,2,100).response);
            auto key=partial.frame(Kind::Key); key.payload=encodePayload(KeyMessage{KeyAction::Refresh,0,true});
            auto tail=partial.server.receive(key,3,100);
            assert(tail.work && tail.work->chineseLocked && tail.work->context=="你好" && tail.work->input=="z");
            assert(partial.server.complete(tail.work,old->query(tail.work),4).response);
            // Step 7c: Inspect query returns word decomposition & traditionalized context without decoding.
            {
                auto inspFrame=partial.frame(Kind::Key);
                inspFrame.payload=encodePayload(KeyMessage{KeyAction::Inspect,0,true,false,{},"zhongguo","中国","你好"});
                auto inspJob=partial.server.receive(inspFrame,5,100); assert(inspJob.work);
                auto inspPage=old->query(inspJob.work);
                assert(inspPage.inspect && !inspPage.decomposed.empty() && inspPage.nextContext=="你好中國");
                assert(partial.server.complete(inspJob.work,inspPage,5).response);
            }
            // Step 8 (CN-02): extended page 0 returns round-0 only without eager expansion;
            // PageNext delivers rounds 1..3 continuously with no gaps or duplicates.
            {
                Peer ext(old);
                QuerySettings qs;
                qs.user = memoryDigest(selection_memory::UserWordModel{});
                auto setFrame = ext.frame(Kind::Key);
                setFrame.payload = encodePayload(KeyMessage{KeyAction::Set, 0, true, true, qs, "fanyeceshi"});
                auto setJob = ext.server.receive(setFrame, 1, 100); assert(setJob.work);
                auto p0 = old->query(setJob.work);
                assert(!p0.words.empty() && p0.words.size() < QueryPageSize && p0.more);
                for (const auto &w : p0.words) assert(candidateRound(w) == 0);
                assert(ext.server.complete(setJob.work, p0, 2).response);
                auto nextFrame = ext.frame(Kind::Key);
                nextFrame.payload = encodePayload(KeyMessage{KeyAction::PageNext, 0, true, true, qs});
                auto nextJob = ext.server.receive(nextFrame, 3, 100); assert(nextJob.work);
                auto p1 = old->query(nextJob.work);
                assert(!p1.words.empty() && p1.words.front().id == p0.words.back().id + 1);
                for (const auto &w : p1.words) assert(candidateRound(w) >= 1);
                assert(ext.server.complete(nextJob.work, p1, 4).response);
            }
            // Invalid optional input fails preparation without damaging the old snapshot.
            { std::ofstream file(personal); file<<"broken"; }
            bool failed=false; try { WindowsDictionary::load(second,theme,personal); } catch(const std::runtime_error &) { failed=true; }
            assert(failed && contains(query(old,"testcoffee"),"珈琲"));
        }
        assert(!weak.expired() && !writable(first/"language-evidence.sqlite"));
        assert(contains(retained->dictionary->query(retained),"珈琲"));
        {
            std::promise<void> entered,release; auto go=release.get_future().share();
            Executor executor(1,1,[&](const auto &work) {
                entered.set_value(); go.wait();
                auto result=work->dictionary->query(work); assert(contains(result,"珈琲")); return result;
            },[] { return 0; });
            assert(executor.submit(retained)==Executor::Admission::Accepted);
            assert(entered.get_future().wait_for(std::chrono::seconds(5))==std::future_status::ready);
            retained.reset(); executor.stop();
            assert(!weak.expired() && !writable(first/"language-evidence.sqlite"));
            release.set_value(); executor.join();
            {
                auto result=executor.tryTake(); assert(result && !result->page && result->error==ErrorCode::Stopped);
                assert(!weak.expired() && !writable(first/"language-evidence.sqlite"));
            }
            assert(weak.expired() && writable(first/"language-evidence.sqlite"));
        }
        std::cout<<"PASS: Windows merge, SQLite supplements, Japanese pair, FF14, pinned generations and query-thread SQLite\n";
    } catch(const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
