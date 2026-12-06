#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/SessionTestSupport.h>

/// Level 8 where the answer of its one decision per hand is lost (a match resumed in the middle of a hand), and where it is not yet
/// given (a seat first asked before its first discard), where the network of the classic rules is not used.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr ComputerLevel kEight{8};
        /// Rules under which level 8 decides once and the network of the classic rules is not used.
        constexpr StringView kDecidingRules = "no-east-factor";

        MahjongSettings DecidingSettings() {
            MahjongSettings settings;
            ApplyPreset(settings, PresetNamed(kDecidingRules));
            return settings;
        }

        /// A table of level 8 and a table of level 7 of this seed play the first hand alike up to `kCutActions`, where every seat has
        /// discarded, and otherwise later in it; their resumed hand differs again in the one after.
        constexpr uint32_t kResumeSeed = 3;
        constexpr int kCutActions = 8;

        /// South's tiles that suit the one-suit plan, with a plan hand as near to a win as the whole hand, and two steps or more behind it.
        constexpr const char* kPlanNear = "1p 2p 3p 4p 5p 6p 7p 8p Ew Ew Sw Sw Wd";
        constexpr const char* kPlanFar = "1p 2p 3p 4p 5p 6p 7p 8p Ew Sw 1s 2s 3s";

        using Acted = Vector<Pair<Seat, HandAction>>;

        /// Computers take actions until `count` are in `acted` or the hand is over; false when a step is refused.
        bool Play(SessionTable& table, Acted& acted, int count = kHandStepLimit) {
            while (table.session.GetPhase() == SessionPhase::Playing && static_cast<int>(acted.size()) < count) {
                const Seat actor = table.session.Actor();
                const StepResult step = table.session.StepComputer();
                if (!step) {
                    return false;
                }
                acted.emplace_back(actor, *step);
            }
            return true;
        }

    }  // namespace

    TEST(ComputerLevelEightTest, AMatchResumedInTheMiddleOfAHandPlaysItAsTheWeightedProfileAndDecidesAgainInTheNext) {
        SessionTable eight;
        SessionTable seven;
        MatchLog log;
        eight.session.SetLogSink(&log);
        ASSERT_TRUE(eight.session.StartMatch(DecidingSettings(), kResumeSeed, kAllComputers, kEight).has_value());
        ASSERT_TRUE(seven.session.StartMatch(DecidingSettings(), kResumeSeed, kAllComputers, kLevel7Profile).has_value());

        Acted played;
        Acted playedBySeven;
        ASSERT_TRUE(Play(eight, played, kCutActions));
        ASSERT_TRUE(Play(seven, playedBySeven, kCutActions));
        ASSERT_EQ(played, playedBySeven);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            ASSERT_GT(eight.match.Hand().GetHand(seat).discardCount, 0) << "seat " << seat;
        }
        const Vector<MatchLogEvent> cut = log.Events();
        ASSERT_TRUE(Play(eight, played));
        ASSERT_TRUE(Play(seven, playedBySeven));
        ASSERT_NE(played, playedBySeven) << "level 8 refuses a plan after the cut, so the equality below says something";

        SessionTable resumed;
        SessionTable resumedBySeven;
        ASSERT_TRUE(resumed.session.ResumeMatch(cut, kAllComputers, kEight).has_value());
        ASSERT_TRUE(resumedBySeven.session.ResumeMatch(cut, kAllComputers, UniformLevels(kEight), kLevel7Profile).has_value());
        Acted rest;
        Acted restBySeven;
        ASSERT_TRUE(Play(resumed, rest));
        ASSERT_TRUE(Play(resumedBySeven, restBySeven));
        ASSERT_FALSE(rest.empty());
        EXPECT_EQ(rest, restBySeven);

        ASSERT_TRUE(resumed.session.NextHand().has_value());
        ASSERT_TRUE(resumedBySeven.session.NextHand().has_value());
        Acted next;
        Acted nextBySeven;
        ASSERT_TRUE(Play(resumed, next));
        ASSERT_TRUE(Play(resumedBySeven, nextBySeven));
        EXPECT_NE(next, nextBySeven) << "the next hand is decided again";
    }

    TEST(ComputerLevelEightTest, APlayerFirstAskedBeforeItsFirstDiscardDecidesAsOneAskedFromTheStart) {
        for (const bool far : {false, true}) {
            // East has discarded and South, which has not, answers.
            TableView view = MakeTableView(SouthWindowModel(far ? kPlanFar : kPlanNear, "5p"), kSeat1);
            ASSERT_EQ(view.own.discardCount, 0);
            view.rules = PresetNamed(kDecidingRules).rules;
            ASSERT_EQ(ActiveHandPlan(view, ProfileOf(kEight)), kHandPlanOneSuit);
            ASSERT_EQ(PlanLagOfView(view) >= kLevel8PlanDecideGap, far);
            ComputerPlayer player(kSessionSeed, kEight);
            (void)player.Choose(view);
            EXPECT_EQ(player.PlanDecisionState(), far ? PlanDecision::State::Refused : PlanDecision::State::Plays);

            view.own.discardCount = 1;
            ComputerPlayer late(kSessionSeed, kEight);
            (void)late.Choose(view);
            EXPECT_EQ(late.PlanDecisionState(), PlanDecision::State::Late);
        }
    }

}  // namespace BECore::Mahjong::Tests
