#include <Common/Require.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/SessionTestSupport.h>

/// Whole matches under the draft preset `riichi`: what the hands leave on the table, and their log.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeeds = 6;
        constexpr int kHands = 8;

        /// A computer declares nothing of its own under riichi, so it is made to whenever it may; a win comes first.
        class DeclareWheneverListed final : public IComputerScript {
        public:
            Optional<HandAction> Action(const HandModel& hand, Seat actor) override {
                const Vector<HandAction> actions = hand.LegalActions(actor);
                if (eastl::find(actions.begin(), actions.end(), HandAction::MakeDeclareWin()) != actions.end()) {
                    return std::nullopt;
                }
                const auto declaring = eastl::find_if(actions.begin(), actions.end(), [](const HandAction& action) { return action.declareCalling; });
                return declaring != actions.end() ? Optional<HandAction>(*declaring) : std::nullopt;
            }
        };

        /// How often the hands of all the seeds did what the check is about.
        struct Seen {
            int paidDraws = 0;
            int sticksLeft = 0;
        };

        /// Reads the line of `event` back and writes it again.
        void ExpectLineRoundTrip(const MatchLogEvent& event) {
            const String line = EventText(event, EventBreakdowns::Omit);
            const BECore::Tests::JsonDoc doc(StringView(line.c_str(), line.size()));
            const std::expected<MatchLogEvent, String> back = EventFromJson(doc);
            ASSERT_TRUE(back.has_value()) << back.error().c_str() << " in " << line.c_str();
            EXPECT_TRUE(*back == event) << line.c_str();
            EXPECT_EQ(EventText(*back, EventBreakdowns::Omit), line);
        }

        void PlayMatch(uint32_t seed, Seen& seen) {
            MahjongSettings settings = RiichiSettings();
            settings.replayDrawnHand = false;
            settings.handsPerMatch = kHands;

            Match match;
            TableSession session(match);
            MatchLog log;
            DeclareWheneverListed script;
            session.SetLogSink(&log);
            session.SetComputerScript(&script);
            ASSERT_TRUE(session.StartMatch(settings, seed, kAllComputers).has_value());
            ASSERT_TRUE(PlayOutMatch(session)) << "seed " << seed;

            Match scratch;
            const ReplayStatus status = ReplayMatchLog(log.Events(), scratch);
            ASSERT_TRUE(status.has_value()) << "seed " << seed << " stops at event " << status.error().index << ": " << static_cast<int>(status.error().problem);
            EXPECT_EQ(scratch.Scores(), match.Scores()) << "seed " << seed;

            for (const MatchLogEvent& event : log.Events()) {
                if (event.kind == MatchLogKind::Settlement || event.kind == MatchLogKind::Action) {
                    ASSERT_NO_FATAL_FAILURE(ExpectLineRoundTrip(event)) << "seed " << seed;
                }
            }

            // Every point a seat has lost and nobody has won lies on the table as a stake.
            const int stake = settings.rules.callingStake;
            int moved = 0;
            for (const HandSettlement& hand : match.History()) {
                for (const int delta : hand.deltas) {
                    moved += delta;
                }
                ASSERT_EQ(moved + hand.stakesLeft * stake, 0) << "seed " << seed;
                const bool paid = eastl::any_of(hand.deltas.begin(), hand.deltas.end(), [](int delta) { return delta > 0; });
                seen.paidDraws += hand.kind == ResultKind::Drawn && paid ? 1 : 0;
                seen.sticksLeft += hand.stakesLeft > 0 ? 1 : 0;
            }
            int total = 0;
            for (const int score : match.Scores()) {
                total += score;
            }
            EXPECT_EQ(total + match.TableStakes() * stake, kSeatCount * settings.startingScore) << "seed " << seed;
        }

    }  // namespace

    TEST(RiichiMatchTest, WholeMatchesKeepThePointsAndReplayFromTheirLog) {
        Seen seen;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            ASSERT_NO_FATAL_FAILURE(PlayMatch(seed, seen));
        }
        EXPECT_GT(seen.paidDraws, 0) << "no drawn hand paid anything";
        EXPECT_GT(seen.sticksLeft, 0) << "no stake was carried";
    }

}  // namespace BECore::Mahjong::Tests
