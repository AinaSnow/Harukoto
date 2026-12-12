#pragma once
#include "EngineMessages.h"
#include <algorithm>
#include <deque>
#include <memory>

namespace harukoto::engine {
class WindowsDictionary;
// One owner-thread object per authenticated transport, NOT per numeric connection
// ID. Workers receive immutable input and return a page; they never mutate sessions.
class ServerConnection {
public:
    static constexpr size_t ReplayLimit = 64;
    static constexpr size_t WorkLimit = 64;
    struct Work {
        Frame request;
        std::string input;
        KeyMessage key;
        uint64_t deadline = 0;
        uint32_t page = 0;
        std::string context;
        bool chineseLocked = false;
        std::shared_ptr<const WindowsDictionary> dictionary;
    };
    using Ticket = std::shared_ptr<const Work>;
    enum class Status { Reply, Replay, Scheduled, Pending, Rejected, Closed, Failed };
    enum class Reason { None, Malformed, Identity, Stale, Conflict, MissingSession,
                        Capacity, Busy, Composition, Candidate, InputLimit, Backend };
    struct Result {
        Status status = Status::Rejected;
        Reason reason = Reason::None;
        std::optional<Frame> response;
        Ticket work;
    };
private:
    struct Session {
        uint64_t composition = 1;
        std::string input;
        uint32_t page = 0;
        std::string context;
        bool chineseLocked = false;
        CandidateSnapshot candidates;
        // A page number only makes sense in the frozen dictionary that
        // supplied its prefix. Keep its owner identity, not the old lexicon.
        std::optional<std::weak_ptr<const WindowsDictionary>> cursor;
        Ticket pending;
    };
    struct Cached { Frame request, response; };
    const uint64_t engine_;
    std::shared_ptr<const WindowsDictionary> dictionary_;
    std::string identity_;
    uint64_t connection_ = 0, lastRequest_ = 0, lastSession_ = 0;
    bool closed_ = false;
    std::unordered_map<uint64_t, Session> sessions_;
    std::deque<Cached> replies_;
    std::vector<std::weak_ptr<const Work>> outstanding_;
    static bool equal(const Frame &a, const Frame &b) {
        return a.kind == b.kind && a.id == b.id && a.payload == b.payload;
    }
    static Result reject(Reason reason) { return {Status::Rejected, reason, {}, {}}; }
    Result respond(const Frame &request, Frame response) {
        // Allocate response/cache before the caller mutates session state.
        Result result{Status::Reply, Reason::None, response, {}};
        replies_.push_back({request, std::move(response)});
        if (replies_.size() > ReplayLimit) replies_.pop_front();
        lastRequest_ = std::max(lastRequest_, request.id.request);
        return result;
    }
    void purge(uint64_t session, uint64_t except) {
        replies_.erase(std::remove_if(replies_.begin(), replies_.end(), [&](const Cached &entry) {
            return entry.request.id.session == session && entry.request.id.request != except;
        }), replies_.end());
    }
    static Frame reply(const Frame &request) { return {Kind::Reply, request.id, {}}; }
public:
    // identity: optional data identity (EngineIdentity.h) returned with every
    // Open reply, so a client can refuse an engine serving other data.
    explicit ServerConnection(uint64_t engine, std::shared_ptr<const WindowsDictionary> dictionary = {}, std::string identity = {})
        : engine_(engine), dictionary_(std::move(dictionary)), identity_(std::move(identity)) {
        if (!engine) throw std::invalid_argument("zero engine generation");
        if (!identity_.empty() && !identityValid(identity_)) throw std::invalid_argument("invalid engine identity");
    }
    ServerConnection(const ServerConnection &) = delete;
    ServerConnection &operator=(const ServerConnection &) = delete;
    bool closed() const { return closed_; }
    // Step 6d: newly adopted data for the following requests. Work already
    // scheduled keeps the dictionary it holds; nothing else changes.
    void setDictionary(std::shared_ptr<const WindowsDictionary> dictionary, std::string identity) {
        if (!identity.empty() && !identityValid(identity)) throw std::invalid_argument("invalid engine identity");
        dictionary_ = std::move(dictionary); identity_ = std::move(identity);
    }
    size_t sessionCount() const { return sessions_.size(); }
    size_t cachedReplies() const { return replies_.size(); }
    // WIN-03 step 7b: true when any session has an in-flight request.
    bool busy() const {
        for (const auto &entry : sessions_) if (entry.second.pending) return true;
        return false;
    }
    void disconnect() { closed_ = true; sessions_.clear(); replies_.clear(); outstanding_.clear(); }
    bool expire(uint64_t now) {
        for (const auto &entry : sessions_) {
            if (entry.second.pending && now >= entry.second.pending->deadline) {
                disconnect(); return true;
            }
        }
        return false;
    }
    // Admission rejections are local statuses; scheduled query failures use fail().
    // The transport must not synthesize a successful empty reply for either.
    Result receive(const Frame &request, uint64_t now, uint64_t deadline) {
        if (closed_ || expire(now)) return {Status::Closed, Reason::None, {}, {}};
        if (!valid(request)) return reject(Reason::Malformed);
        if (connection_ && (request.id.connection != connection_ ||
            (request.kind != Kind::Hello && request.id.engine != engine_))) return reject(Reason::Identity);
        for (const auto &cached : replies_) {
            if (cached.request.id.request == request.id.request) {
                if (!equal(cached.request, request)) return reject(Reason::Conflict);
                return {Status::Replay, Reason::None, cached.response, {}};
            }
        }
        for (const auto &entry : sessions_) {
            if (entry.second.pending && entry.second.pending->request.id.request == request.id.request) {
                if (!equal(entry.second.pending->request, request)) return reject(Reason::Conflict);
                return {Status::Pending, Reason::None, {}, {}}; // never dispatch twice
            }
        }
        if (request.id.request <= lastRequest_) return reject(Reason::Stale);
        if (!connection_) {
            if (request.kind != Kind::Hello || !request.payload.empty()) return reject(Reason::Malformed);
            auto response = request; response.kind = Kind::HelloAck; response.id.engine = engine_;
            auto result = respond(request, std::move(response)); connection_ = request.id.connection;
            return result;
        }
        if (request.kind == Kind::Open) {
            if (!request.payload.empty() || request.id.composition != 1) return reject(Reason::Malformed);
            if (request.id.session <= lastSession_) return reject(Reason::Stale);
            if (sessions_.size() >= MaxSessions) return reject(Reason::Capacity);
            const auto added = sessions_.emplace(request.id.session, Session{});
            try {
                auto opened = reply(request);
                if (!identity_.empty()) opened.payload = encodePayload(Opened{identity_});
                auto result = respond(request, std::move(opened)); lastSession_ = request.id.session; return result;
            } catch (...) { sessions_.erase(added.first); throw; }
        }
        auto found = sessions_.find(request.id.session);
        if (found == sessions_.end()) return reject(Reason::MissingSession);
        auto &session = found->second;
        if (request.kind == Kind::Cancel || request.kind == Kind::Close) {
            if (!request.payload.empty()) return reject(Reason::Malformed);
            if (request.id.composition <= session.composition) return reject(Reason::Composition);
            auto result = respond(request, reply(request));
            purge(request.id.session, request.id.request); // no replay of old candidate/commit after cancel
            if (request.kind == Kind::Close) sessions_.erase(found);
            else {
                session.pending.reset(); session.input.clear(); session.context.clear(); session.page = 0; session.candidates.invalidate();
                session.chineseLocked = false; session.cursor.reset();
                session.composition = request.id.composition;
            }
            return result;
        }
        if (request.id.composition != session.composition) return reject(Reason::Composition);
        if (session.pending) return reject(Reason::Busy);
        if (request.kind == Kind::Key) {
            KeyMessage key;
            if (!decodePayload(request.payload, key) || deadline <= now) return reject(Reason::Malformed);
            outstanding_.erase(std::remove_if(outstanding_.begin(), outstanding_.end(),
                [](const auto &weak) { return weak.expired(); }), outstanding_.end());
            if (outstanding_.size() >= WorkLimit) return reject(Reason::Capacity);
            auto input = session.input;
            auto page = session.page;
            if (key.action == KeyAction::Inspect) {
                input = key.input;
                page = 0;
            } else {
                if (key.action == KeyAction::Text) {
                    if (input.size() == MaxInput) return reject(Reason::InputLimit);
                    input.push_back(static_cast<char>(key.text));
                } else if (key.action == KeyAction::Backspace && !input.empty()) input.pop_back();
                else if (key.action == KeyAction::Set) input = key.input;
                if (key.action == KeyAction::Text || key.action == KeyAction::Backspace || key.action == KeyAction::Set) page = 0;
                if ((key.action == KeyAction::PageNext || key.action == KeyAction::PagePrevious ||
                    (key.action == KeyAction::Refresh && page)) && session.cursor &&
                    (session.cursor->owner_before(dictionary_) || dictionary_.owner_before(*session.cursor))) {
                    // Publication can even reuse a data identity. Never dispatch
                    // an old offset against the new dictionary. A continuation
                    // behind the requested snapshot needs a new first page.
                    auto response = reply(request);
                    response.payload = encodePayload(CandidatePage{input, false, {}, true, identity_});
                    auto result = respond(request, std::move(response));
                    session.candidates.invalidate();
                    return result;
                }
                if (key.action == KeyAction::PageNext) {
                    if (page == 4095) return reject(Reason::InputLimit);
                    ++page;
                }
                if (key.action == KeyAction::PagePrevious && page) --page;
            }
            Ticket work = std::make_shared<const Work>(Work{request, std::move(input), key, deadline, page,
                session.context, session.chineseLocked, dictionary_});
            outstanding_.push_back(work); // Includes canceled work still held by the executor.
            session.pending = work;
            if (key.action != KeyAction::Inspect) session.candidates.invalidate();
            lastRequest_ = request.id.request;
            return {Status::Scheduled, Reason::None, {}, std::move(work)};
        }
        if (request.kind == Kind::Select) {
            const auto expected = session.candidates.preview(request);
            if (!expected) return reject(Reason::Candidate);
            auto remaining = expected->remaining;
            auto context = session.context + expected->text;
            if (remaining.empty() || context.size() > 64) context.clear();
            auto response = reply(request); response.payload = encodePayload(*expected);
            auto result = respond(request, std::move(response));
            session.input.swap(remaining); session.context.swap(context); session.page = 0; session.candidates.invalidate();
            session.cursor.reset();
            session.chineseLocked = !session.input.empty();
            return result;
        }
        return reject(Reason::Malformed);
    }
    // A terminal failure is scoped to the exact current ticket. Check ownership
    // before expiration: late failures cannot tear down a different request.
    Result fail(const Ticket &work, ErrorCode code, uint64_t now) {
        if (closed_) return {Status::Closed, Reason::None, {}, {}};
        if (!work) return reject(Reason::Stale);
        const auto found = sessions_.find(work->request.id.session);
        if (found == sessions_.end() || found->second.pending != work) return reject(Reason::Stale);
        if (!valid(ErrorMessage{code})) return reject(Reason::Malformed);
        if (now >= work->deadline) code = ErrorCode::Deadline;
        Frame response{Kind::Error, work->request.id, encodePayload(ErrorMessage{code})};
        disconnect();
        return {Status::Failed, Reason::Backend, std::move(response), {}};
    }
    Result complete(const Ticket &work, const CandidatePage &page, uint64_t now) {
        if (closed_ || expire(now)) return {Status::Closed, Reason::None, {}, {}};
        if (!work) return reject(Reason::Stale);
        auto found = sessions_.find(work->request.id.session);
        // Pointer identity is a capability scoped to this object. Equal numeric
        // IDs from another connection or a copied Work are insufficient.
        if (found == sessions_.end() || found->second.pending != work) return reject(Reason::Stale);
        auto &session = found->second;
        if (page.input != work->input) return fail(work, ErrorCode::Backend, now);
        const bool isInspect = work->key.action == KeyAction::Inspect;
        if (page.inspect != isInspect) return fail(work, ErrorCode::Backend, now);
        auto response = reply(work->request);
        try { response.payload = encodePayload(page); }
        catch (const std::invalid_argument &) { return fail(work, ErrorCode::Backend, now); }
        if (isInspect) {
            auto result = respond(work->request, std::move(response));
            session.pending.reset();
            return result;
        }
        auto candidates = session.candidates;
        if (!candidates.publish(response)) return fail(work, ErrorCode::Backend, now);
        auto input = work->input;
        auto result = respond(work->request, std::move(response));
        session.input.swap(input);
        session.page = work->page;
        session.cursor = work->dictionary; // A pending ticket may predate setDictionary().
        if (session.input.empty()) { session.context.clear(); session.chineseLocked = false; }
        session.candidates = std::move(candidates); session.pending.reset();
        return result;
    }
};
} // namespace harukoto::engine
