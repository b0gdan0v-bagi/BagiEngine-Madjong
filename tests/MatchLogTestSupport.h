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

}  // namespace BECore::Mahjong::Tests
