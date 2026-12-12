// Included only by the CN-02 driver. Exercise its real thin client and popup
// formatter, but never send a synthetic update to an installed renderer.
void EngineTsfTest::tracePopup(const std::filesystem::path &base, engine::EngineRegistration::Endpoint &endpoint,
                               HWND receiver, DWORD pid, const std::filesystem::path &output) {
    auto ready = makeEvent(false);
    auto s = makeThin(base, {}, true);
    attachDirectFactory(*s, endpoint.name, endpoint.process.get(), ready.get());
    waitConnected(*s, ready.get());
    ep::Handle drawn(OpenEventW(SYNCHRONIZE, FALSE, (L"Local\\HarukotoPerf02-" + std::to_wstring(pid)).c_str()));
    require(bool(drawn), "open renderer event");
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    auto tick = [] { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; };
    std::ofstream out(output);
    require(bool(out), "trace file");
    out << frequency.QuadPart << '\n';
    LONGLONG collected = 0, sent = 0, sequence = 0;
    LONGLONG fetchStart = 0, fetchTicks = 0;
    size_t fetchCalls = 0;
    s->probeFetch = [&](bool start) {
        if (start) { ++fetchCalls; fetchStart = tick(); }
        else fetchTicks += tick() - fetchStart;
    };
    s->probeCollected = [&] { collected = tick(); };
    s->probePopup = [&](const std::wstring &text) {
        DWORD owner = 0;
        GetWindowThreadProcessId(receiver, &owner);
        require(owner && owner == pid && text.size() < 4096, "isolated receiver");
        COPYDATASTRUCT packet{0x4D50, DWORD((text.size() + 1) * sizeof(wchar_t)), const_cast<wchar_t *>(text.c_str())};
        DWORD_PTR accepted = 0;
        sent = tick();
        require(SendMessageTimeoutW(receiver, WM_COPYDATA, WPARAM(++sequence), LPARAM(&packet),
                                    SMTO_ABORTIFHUNG | SMTO_BLOCK, 5000, &accepted) && accepted == 1, "renderer IPC");
    };
    auto measure = [&](const char *kind, int key, bool paced = true) {
        collected = sent = fetchTicks = 0;
        fetchCalls = 0;
        const auto start = tick();
        if (key) {
            require(mpn_key(s->session, key) != 0, "edit");
            s->refreshCandidates(true);
            const auto deadline = GetTickCount64() + 10000;
            while (s->engineClient.pending() || s->engineDeferred) {
                require(GetTickCount64() < deadline, "query timeout");
                if (s->engineDeferred) s->onEngineReply();
                else s->deliverEngine();
                if (s->engineClient.pending() || s->engineDeferred) WaitForSingleObject(ready.get(), 100);
            }
            require(collected != 0, "missing engine result");
        } else {
            if ((s->page + 1) * pageSize >= s->candidateCount()) {
                s->expandCandidates();
                kind = s->engineExpansionRound == 1 ? "expand1" :
                    s->engineExpansionRound == 2 ? "expand2" : "expand3";
            }
            if ((s->page + 1) * pageSize >= s->candidateCount()) return false;
            ++s->page;
        }
        const auto readyAt = tick();
        s->updatePopup();
        const auto returned = tick();
        require(sent != 0, "missing popup");
        out << sequence << ',' << kind << ',' << start << ',' << collected << ',' << readyAt << ',' << sent
            << ',' << returned << ',' << fetchTicks << ',' << fetchCalls << '\n';
        if (paced) require(WaitForSingleObject(drawn.get(), 5000) == WAIT_OBJECT_0, "draw timeout");
        return true;
    };
    auto reset = [&] { mpn_clear(s->session); s->resetCandidates(); };
    measure("warmup", 'n');
    for (int i = 0; i < 12; ++i) {
        reset();
        for (char c : std::string("wozaiditieshang")) measure(*mpn_input(s->session) ? "edit" : "first", c);
        measure("backspace", 0xff08);
        measure("edit", 'g');
        while ((s->page + 1) * pageSize < s->candidateCount() || s->canExpandCandidates())
            if (!measure("page", 0)) break;
    }
    // No drawing barrier for this last group. The script drains the receiver
    // before consuming its counters. Engine replies are still serialized.
    for (int i = 0; i < 12; ++i) {
        reset();
        for (char c : std::string("nihaoshijie")) measure("burst", c, false);
    }
    require(!s->localLexiconLoaded && !s->engineClient.stats.fallbacks && !s->engineClient.stats.memoryBehind,
            "unexpected engine fallback");
    s->engineClient.close();
}
