#pragma once

#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/WebUploadSink.h>
#include <gtest/gtest.h>
#include <utility>

/// What the tests of a match log, its save and its upload share; no scene.
namespace BECore::Mahjong::Tests {

    /// Far more hands than a match with its replayed draws takes; a loop that reaches it is stuck.
    inline constexpr int kHandLimitPerMatch = 200;
    inline constexpr int kStatusOk = 200;

    /// The computers play `session` until the match is over. The actions they take are added to `steps`. It fails at a seat
    /// of a person, whose turn nobody here takes.
    inline ::testing::AssertionResult PlayOutMatch(TableSession& session, int* steps = nullptr) {
        for (int hands = 0; session.GetPhase() != SessionPhase::MatchOver && hands < kHandLimitPerMatch; ++hands) {
            const int taken = session.RunComputers();
            if (steps != nullptr) {
                *steps += taken;
            }
            if (session.GetPhase() == SessionPhase::HandOver && !session.NextHand().has_value()) {
                return ::testing::AssertionFailure() << "NextHand was refused";
            }
        }
        if (session.GetPhase() != SessionPhase::MatchOver) {
            return ::testing::AssertionFailure() << "the match does not end";
        }
        return ::testing::AssertionSuccess();
    }

    /// Whether `text` reads as a match log that replays. `events` gets what was read, also when the replay then stops.
    inline ::testing::AssertionResult ExpectReplays(StringView text, Vector<MatchLogEvent>* events = nullptr) {
        auto parsed = ParseMatchLog(text);
        if (!parsed.has_value()) {
            return ::testing::AssertionFailure() << "the log does not read: " << parsed.error().c_str();
        }
        Match replayed;
        const ReplayStatus status = ReplayMatchLog(*parsed, replayed);
        if (events != nullptr) {
            *events = std::move(*parsed);
        }
        if (!status.has_value()) {
            return ::testing::AssertionFailure() << "the replay stops at event " << status.error().index;
        }
        return ::testing::AssertionSuccess();
    }

    /// Keeps the pieces it is sent.
    class FakeUploadSink final : public IMatchUploadSink {
    public:
        void Send(const UploadPiece& piece) override {
            pieces.push_back(piece);
        }

        Vector<UploadPiece> pieces;
    };

    /// The post call of the page: it keeps every post. A post is pending until the test answers it, unless `statusAtOnce` is set.
    /// Only the last post may be polled.
    class FakeUploadPoster final : public IWebPoster {
    public:
        struct Post {
            String path;
            String body;
        };

        [[nodiscard]] bool Available() const override {
            return available;
        }

        std::expected<WebPostId, String> Start(StringView path, StringView body) override {
            if (refuseStart) {
                return std::unexpected(String("refused"));
            }
            posts.push_back({String(path.data(), path.size()), String(body.data(), body.size())});
            _pending = static_cast<WebPostId>(posts.size());
            _answer = statusAtOnce ? WebPostResult{WebPostStatus::Done, *statusAtOnce} : WebPostResult{WebPostStatus::Pending, 0};
            return _pending;
        }

        WebPostResult Poll(WebPostId id) override {
            ++polls;
            EXPECT_EQ(id, _pending) << "only the last post is waited for";
            return _answer;
        }

        /// The server answers the post in flight with `status`
        void Answer(int status) {
            _answer = {WebPostStatus::Done, status};
        }

        void AnswerFailed() {
            _answer = {WebPostStatus::Failed, 0};
        }

        /// The bodies in the order they were posted, put together
        [[nodiscard]] String Assembled() const {
            String all;
            for (const Post& post : posts) {
                all.append(post.body.data(), post.body.size());
            }
            return all;
        }

        bool available = true;
        bool refuseStart = false;
        /// With a value, every post is answered with that status from its start
        Optional<int> statusAtOnce;
        Vector<Post> posts;
        int polls = 0;

    private:
        WebPostId _pending = 0;
        WebPostResult _answer{WebPostStatus::Pending, 0};
    };

    /**
     * The store behind the page's post call, as `engine/tools/web/CLAUDE.md` ("Match logs") has it: a piece is 200 when it is the next
     * of its match (piece 0 first) or the same bytes again, 409 when another body comes for an index it has or an index leaves a gap. It
     * answers at once, and keeps what it stored so a test reads the file back. A test can lose the answer of one index: the piece is
     * stored and the post fails, once.
     */
    class FakeMatchServer final : public IWebPoster {
    public:
        static constexpr int kConflict = 409;

        [[nodiscard]] bool Available() const override {
            return available;
        }

        std::expected<WebPostId, String> Start(StringView path, StringView body) override {
            posts.push_back({String(path.data(), path.size()), String(body.data(), body.size())});
            _pending = static_cast<WebPostId>(posts.size());
            _answer = Decide(path, body);
            return _pending;
        }

        WebPostResult Poll(WebPostId id) override {
            EXPECT_EQ(id, _pending) << "only the last post is waited for";
            return _answer;
        }

        /// The next post of piece @p index is stored, and its answer is lost (`Failed`), once.
        void LoseAnswerOf(uint32_t index) {
            _lost = index;
        }

        /// The file the store holds for @p matchId: its pieces in order, put together; empty when it has none.
        [[nodiscard]] String Assembled(StringView matchId) const {
            String all;
            if (const Stored* match = Find(matchId)) {
                for (const String& piece : match->pieces) {
                    all.append(piece.data(), piece.size());
                }
            }
            return all;
        }

        [[nodiscard]] size_t PieceCount(StringView matchId) const {
            const Stored* match = Find(matchId);
            return match != nullptr ? match->pieces.size() : 0;
        }

        [[nodiscard]] size_t MatchCount() const {
            return _matches.size();
        }

        /// How many of the posts were refused with 409
        [[nodiscard]] size_t Conflicts() const {
            return _conflicts;
        }

        struct Post {
            String path;
            String body;
        };

        bool available = true;
        Vector<Post> posts;

    private:
        struct Stored {
            String id;
            Vector<String> pieces;
        };

        static constexpr StringView kRoute = "/matches/";

        [[nodiscard]] const Stored* Find(StringView matchId) const {
            for (const Stored& match : _matches) {
                if (StringView(match.id) == matchId) {
                    return &match;
                }
            }
            return nullptr;
        }

        WebPostResult Refuse(int status) {
            if (status == kConflict) {
                ++_conflicts;
            }
            return {WebPostStatus::Done, status};
        }

        WebPostResult Decide(StringView path, StringView body) {
            constexpr int kBadRequest = 400;
            if (path.substr(0, kRoute.size()) != kRoute) {
                return Refuse(kBadRequest);
            }
            const StringView rest = path.substr(kRoute.size());
            const size_t slash = rest.find('/');
            if (slash == StringView::npos || !IsValidMatchId(rest.substr(0, slash)) || slash + 1 >= rest.size()) {
                return Refuse(kBadRequest);
            }
            const StringView id = rest.substr(0, slash);
            size_t index = 0;
            for (const char digit : rest.substr(slash + 1)) {
                if (digit < '0' || digit > '9') {
                    return Refuse(kBadRequest);
                }
                index = index * 10 + static_cast<size_t>(digit - '0');
            }
            Stored* match = nullptr;
            for (Stored& stored : _matches) {
                if (StringView(stored.id) == id) {
                    match = &stored;
                }
            }
            if (match == nullptr) {
                if (index != 0) {
                    return Refuse(kConflict);
                }
                _matches.push_back({String(id.data(), id.size()), {}});
                match = &_matches.back();
            }
            if (index < match->pieces.size()) {
                return StringView(match->pieces[index]) == body ? WebPostResult{WebPostStatus::Done, kStatusOk} : Refuse(kConflict);
            }
            if (index > match->pieces.size()) {
                return Refuse(kConflict);
            }
            match->pieces.push_back(String(body.data(), body.size()));
            if (_lost && *_lost == index) {
                _lost.reset();
                return {WebPostStatus::Failed, 0};
            }
            return {WebPostStatus::Done, kStatusOk};
        }

        Vector<Stored> _matches;
        Optional<uint32_t> _lost;
        size_t _conflicts = 0;
        WebPostId _pending = 0;
        WebPostResult _answer{WebPostStatus::Pending, 0};
    };

}  // namespace BECore::Mahjong::Tests
