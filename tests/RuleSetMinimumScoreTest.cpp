#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// A win below the minimum score of the rules is neither listed nor taken, and the score it is held to is the one it is settled with.
namespace BECore::Mahjong::Tests {

    namespace {

        /// A position one action away from a win of `winner`, reached by play under `play`.
        struct WinCase {
            HandModel (*position)(const PlayRules& play);
            Seat winner = kNoSeat;
            HandAction action;
            /// Whether the position needs the declaration required to be reached.
            bool callingRequired = false;
        };

        PlayRules Minimum(int minimum, bool callingRequired = false) {
            PlayRules play = ClassicRules().play;
            play.callingRequired = callingRequired;
            play.minimumScore = minimum;
            return play;
        }

        HandModel Begin(const FixedWallSpec& spec, const PlayRules& play) {
            MahjongSettings settings;
            settings.rules.play = play;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        void PassAll(HandModel& model) {
            while (!model.PendingClaimSeats().empty()) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats()[0]).has_value());
            }
        }

        // East waits on the red dragon and draws it first.
        FixedWallSpec FirstDrawSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
            spec.live = "Rd 9s";
            return spec;
        }

        HandModel SelfDraw(const PlayRules& play) {
            return Begin(FirstDrawSpec(), play);
        }

        /// The tile East draws is the last of the live wall.
        HandModel SelfDrawOfTheLastTile(const PlayRules& play) {
            FixedWallSpec spec = FirstDrawSpec();
            spec.live = "Rd";
            spec.liveAfterDeal = 1;
            return Begin(spec, play);
        }

        /// East draws a fourth east wind, declares the kong and draws the red dragon from the loose reserve.
        HandModel SelfDrawOfALooseTile(const PlayRules& play) {
            FixedWallSpec spec = FirstDrawSpec();
            spec.hands[kSeat1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Wd";
            spec.live = "Ew 9s";
            spec.loose = "Rd Sw";
            HandModel model = Begin(spec, play);
            EXPECT_TRUE(model.DeclareConcealedKong(kSeat0, T("Ew")).has_value());
            return model;
        }

        /// East throws the 5p that seat 2 waits on in the middle of a chow.
        HandModel Discarded(const PlayRules& play) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat2] = kSeat2Waits;
            spec.live = "5p 9m";
            HandModel model = Begin(spec, play);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            return model;
        }

        /// East throws the 5p; seat 2 waits on two pairs, so it may pung the tile whether or not it may win on it.
        HandModel DiscardedToAPungOrAWin(const PlayRules& play) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat2] = "1s 2s 3s 4m 5m 6m 7s 8s 9s 5p 5p Ew Ew";
            spec.live = "5p 9m";
            HandModel model = Begin(spec, play);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            return model;
        }

        /// Seat 3 throws the third 5p of the pile at seat 2: two copies lie open besides the pending one.
        HandModel DiscardedWithTwoCopiesOpen(const PlayRules& play) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat1] = "1p 4p 7p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew";
            spec.hands[kSeat2] = kSeat2Waits;
            spec.live = "5p 5p Gd 5p 9m";
            HandModel model = Begin(spec, play);
            for (const char* tile : {"5p", "5p", "Gd", "5p"}) {
                PassAll(model);
                EXPECT_TRUE(model.Discard(model.CurrentSeat(), T(tile)).has_value()) << tile;
            }
            return model;
        }

        /// Seat 1 has punged a 5p and throws the fourth at seat 2: three copies lie open besides the pending one.
        HandModel DiscardedWithThreeCopiesOpen(const PlayRules& play) {
            HandModel model = Begin(OpenPungSpec(kSeat1Hand, kSeat2Waits), play);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            PassAll(model);
            EXPECT_TRUE(Lap(model, "Wd Rd Gd Wd"));
            EXPECT_TRUE(model.Discard(kSeat1, T("5p")).has_value());
            return model;
        }

        /// Seat 1 has upgraded its pung of 5p, which the declared seat 2 may rob.
        HandModel Upgraded(const PlayRules& play) {
            HandModel model = Begin(OpenPungSpec(kSeat1Hand, kSeat2Waits), play);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            EXPECT_TRUE(Lap(model, "Wd Rd Gd Wd", {kSeat2}));
            EXPECT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
            return model;
        }

        const WinCase kSelfDraw{&SelfDraw, kSeat0, HandAction::MakeDeclareWin()};
        const WinCase kDiscard{&Discarded, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)};
        // With no declaration required, seat 2 could win on the first 5p and the pung would wait for it.
        const WinCase kRobbery{&Upgraded, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong), true};

        PlayRules RulesOf(const WinCase& testCase, int minimum) {
            return Minimum(minimum, testCase.callingRequired);
        }

        /// The finished hand of a case won with no minimum.
        HandModel Won(const WinCase& testCase) {
            HandModel model = testCase.position(RulesOf(testCase, 0));
            EXPECT_TRUE(model.Apply(testCase.winner, testCase.action).has_value());
            EXPECT_TRUE(model.Result().has_value() && model.Result()->winner == testCase.winner);
            return model;
        }

        int ScoreOf(const WinCase& testCase) {
            return SettleHand(Won(testCase)).scores[testCase.winner];
        }

        void ExpectWinsUpToItsScore(const WinCase& testCase) {
            const int score = ScoreOf(testCase);
            ASSERT_GT(score, kScoreRounding);
            for (const int minimum : {score - kScoreRounding, score}) {
                HandModel model = testCase.position(RulesOf(testCase, minimum));
                EXPECT_TRUE(Has(model.LegalActions(testCase.winner), testCase.action)) << "minimum " << minimum << " score " << score;
                ExpectAcceptedExactlyWhenListed(model);
                ASSERT_TRUE(model.Apply(testCase.winner, testCase.action).has_value()) << "minimum " << minimum;
                EXPECT_EQ(SettleHand(model).scores[testCase.winner], score);
            }
            HandModel above = testCase.position(RulesOf(testCase, score + 1));
            EXPECT_FALSE(Has(above.LegalActions(testCase.winner), testCase.action)) << "score " << score;
            ExpectAcceptedExactlyWhenListed(above);
            const String before = Snapshot(above);
            EXPECT_FALSE(above.Apply(testCase.winner, testCase.action).has_value());
            EXPECT_EQ(Snapshot(above), before);
        }

        /// The win of `testCase` passes a minimum that the same hand misses once `without` takes its circumstance out of the input.
        void ExpectPassesByTheCircumstance(const WinCase& testCase, void (*without)(ScoreInput& input)) {
            const HandModel won = Won(testCase);
            ScoreInput input = MakeWinInput(won, *won.Result());
            without(input);
            EXPECT_LT(ScoreSeat(input).score, ScoreOf(testCase));
            ExpectWinsUpToItsScore(testCase);
        }

        /// Every win a seat is offered in `model` scores at least the minimum once taken. Returns how many were tried.
        int ExpectOfferedWinsReachTheMinimum(const HandModel& model) {
            int tried = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                for (const HandAction& action : model.LegalActions(seat)) {
                    if (!WinsTheHand(action)) {
                        continue;
                    }
                    HandModel copy = model;
                    EXPECT_TRUE(copy.Apply(seat, action).has_value());
                    PassAll(copy);
                    if (copy.Result().has_value() && copy.Result()->winner == seat) {
                        ++tried;
                        EXPECT_GE(SettleHand(copy).scores[seat], model.GetSettings().rules.play.minimumScore);
                    }
                }
            }
            return tried;
        }

    }  // namespace

    TEST(RuleSetMinimumScoreTest, ASelfDrawIsAWinUpToItsScore) {
        ExpectWinsUpToItsScore(kSelfDraw);
        HandModel above = SelfDraw(Minimum(ScoreOf(kSelfDraw) + 1));
        EXPECT_EQ(Error(above.DeclareWin(kSeat0)), HandError::CannotWin);
    }

    TEST(RuleSetMinimumScoreTest, ADiscardIsAWinUpToItsScore) {
        ExpectWinsUpToItsScore(kDiscard);
        // Nothing else to claim: no window opens at all.
        const HandModel above = Discarded(Minimum(ScoreOf(kDiscard) + 1));
        EXPECT_EQ(above.GetPhase(), Phase::Discard);
        EXPECT_EQ(above.CurrentSeat(), kSeat1);
    }

    TEST(RuleSetMinimumScoreTest, ARobbedKongIsAWinUpToItsScore) {
        ExpectWinsUpToItsScore(kRobbery);
        const HandModel above = Upgraded(RulesOf(kRobbery, ScoreOf(kRobbery) + 1));
        EXPECT_EQ(above.GetPhase(), Phase::Discard);
        ASSERT_EQ(above.GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(above.GetHand(kSeat1).melds[0].kind, MeldKind::Kong);
    }

    TEST(RuleSetMinimumScoreTest, ASeatInTheWindowIsRefusedAMahjongBelowTheMinimum) {
        const WinCase testCase{&DiscardedToAPungOrAWin, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)};
        ExpectWinsUpToItsScore(testCase);

        HandModel above = DiscardedToAPungOrAWin(Minimum(ScoreOf(testCase) + 1));
        ASSERT_TRUE(above.AwaitsClaim(kSeat2));
        EXPECT_EQ(Error(above.Claim(kSeat2, ClaimKind::Mahjong)), HandError::CannotWin);
        EXPECT_TRUE(above.Claim(kSeat2, ClaimKind::Pung).has_value());
    }

    TEST(RuleSetMinimumScoreTest, TheLastTileCounts) {
        ExpectPassesByTheCircumstance({&SelfDrawOfTheLastTile, kSeat0, HandAction::MakeDeclareWin()}, [](ScoreInput& input) { input.result.lastLiveTile = false; });
    }

    TEST(RuleSetMinimumScoreTest, TheLooseTileCounts) {
        ExpectPassesByTheCircumstance({&SelfDrawOfALooseTile, kSeat0, HandAction::MakeDeclareWin()}, [](ScoreInput& input) { input.result.loose = false; });
    }

    TEST(RuleSetMinimumScoreTest, TheObviouslyLastTileCounts) {
        ExpectPassesByTheCircumstance({&DiscardedWithThreeCopiesOpen, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)}, [](ScoreInput& input) { input.visibleWinningTileCopies = 0; });
    }

    TEST(RuleSetMinimumScoreTest, ThePendingDiscardIsNotOneOfTheOpenCopies) {
        const WinCase testCase{&DiscardedWithTwoCopiesOpen, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)};
        const HandModel won = Won(testCase);
        ScoreInput input = MakeWinInput(won, *won.Result());
        EXPECT_EQ(input.visibleWinningTileCopies, 2);
        input.visibleWinningTileCopies = kObviouslyLastCopies;
        const int obvious = ScoreSeat(input).score;
        ASSERT_GT(obvious, ScoreOf(testCase));

        EXPECT_FALSE(DiscardedWithTwoCopiesOpen(Minimum(obvious)).AwaitsClaim(kSeat2));
    }

    TEST(RuleSetMinimumScoreTest, RestoreAgreesWithPlayAboutAWindowTheMinimumNarrows) {
        const int score = ScoreOf({&DiscardedToAPungOrAWin, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong)});
        const HandModel narrowed = DiscardedToAPungOrAWin(Minimum(score + 1));
        const std::expected<HandModel, String> restored = HandModel::Restore(narrowed.Capture());
        ASSERT_TRUE(restored.has_value()) << restored.error().c_str();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(restored->LegalActions(seat), narrowed.LegalActions(seat)) << seat;
        }

        // A seat that is in the window for a mahjong only is in no window once the minimum is above its score.
        for (const WinCase& testCase : {kDiscard, kRobbery}) {
            HandState state = testCase.position(RulesOf(testCase, 0)).Capture();
            ASSERT_TRUE(HandModel::Restore(state).has_value());
            state.settings.rules.play.minimumScore = ScoreOf(testCase) + 1;
            EXPECT_FALSE(HandModel::Restore(state).has_value());
        }
    }

    TEST(RuleSetMinimumScoreTest, EveryWinOfferedInPlayReachesTheMinimum) {
        constexpr uint32_t kSeedsPerMinimum = 4;
        int tried = 0;
        for (const int minimum : {50, 80}) {
            for (uint32_t seed = 0; seed < kSeedsPerMinimum; ++seed) {
                SCOPED_TRACE(::testing::Message() << "minimum " << minimum << " seed " << seed);
                MahjongSettings settings;
                settings.rules.play = Minimum(minimum, seed % 2 == 0);
                MahjongRng rng(seed);
                HandModel model;
                ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
                ComputerTable table(seed);
                for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                    ASSERT_LT(step, kHandStepLimit);
                    tried += ExpectOfferedWinsReachTheMinimum(model);
                    ASSERT_TRUE(table.Step(model).has_value()) << "step " << step;
                }
            }
        }
        EXPECT_GT(tried, 0);
    }

    TEST(RuleSetMinimumScoreTest, AMatchTakesNoMinimumThatNoHandCanScore) {
        MahjongSettings settings;
        settings.limit = 505;
        settings.rules.play.minimumScore = LimitCap(settings.limit, settings.rules.rounding);
        Match match;
        EXPECT_TRUE(match.Start(settings, 1).has_value());

        settings.rules.play.minimumScore += 1;
        EXPECT_EQ(match.Start(settings, 1).error(), MatchError::BadSettings);
    }

}  // namespace BECore::Mahjong::Tests
