#include <Common/EngineEnvironment.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/OwnDraws.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ComputerSearchTestSupport.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/OwnDrawsTestSupport.h>
#include <tests/ScoreTestSupport.h>
#include <tests/SessionTestSupport.h>

/// The computer player under rules that are not the classic ones: it reads them from its view.
namespace BECore::Mahjong::Tests {

    namespace {

        // 14 tiles of East: with the green dragon gone it waits on the red dragon and on 5p, and the dragon makes the dearer win.
        constexpr const char* kPairWait = "1s 2s 3s 4s 5s 6s 7m 8m 9m Rd Rd 5p 5p Gd";

        HandModel BeginUnder(const FixedWallSpec& spec, const RuleSet& rules, int limit = kDefaultLimit) {
            MahjongSettings settings;
            settings.rules = rules;
            settings.limit = limit;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// East's view on its first turn, waiting once it throws the green dragon it has drawn.
        TableView FirstTurnWaiting(bool callingRequired) {
            RuleSet rules;
            rules.play.callingRequired = callingRequired;
            return MakeTableView(BeginUnder(SpecOf(kTwoSidedWait, "Gd 9s"), rules), kSeat0);
        }

        TurnDecision Decide(const TableView& view, const LevelProfile& profile = kNormalProfile) {
            MahjongRng rng(kRngSeed);
            return DecideTurn(view, rng, profile);
        }

        /// East waits on the red dragon, draws a fourth east wind, declares the kong and draws the dragon from the loose reserve.
        HandModel LooseTileWin(int minimum) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
            spec.hands[kSeat1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Wd";
            spec.live = "Ew 9s";
            spec.loose = "Rd Sw";
            RuleSet rules;
            rules.play.callingRequired = false;
            rules.play.minimumScore = minimum;
            HandModel model = BeginUnder(spec, rules);
            EXPECT_TRUE(model.DeclareConcealedKong(kSeat0, T("Ew")).has_value());
            return model;
        }

        /// The world drawn from `view` is a hand of the same rules that shows the seat what the view shows and takes every action listed.
        ::testing::AssertionResult GivesAWorld(const TableView& view, MahjongRng& rng) {
            const Optional<HandModel> world = SampleWorld(view, rng);
            if (!world.has_value()) {
                return ::testing::AssertionFailure() << "no world";
            }
            if (world->GetSettings().rules != view.rules) {
                return ::testing::AssertionFailure() << "the world is played under other rules";
            }
            for (const HandAction& action : view.legal) {
                HandModel copy = *world;
                if (!copy.Apply(view.seat, action).has_value()) {
                    return ::testing::AssertionFailure() << "the world refuses a listed action of kind " << static_cast<int>(action.kind);
                }
            }
            // A sampled world has no moves.
            return SameTableView(view, MakeTableView(*world, view.seat), {.moves = true});
        }

        struct Variant {
            const char* name;
            void (*change)(RuleSet& rules);
        };

        /// A score that many a classic win does not reach.
        constexpr int kSomeMinimum = 40;

        /// The three house variants planned as presets, then each other switch and a minimum score.
        constexpr Variant kVariants[] = {
            {"NoOneSuitDoubles",
             [](RuleSet& rules) {
                 rules.doubles.oneSuitWithHonours = 0;
                 rules.doubles.oneSuitNoHonours = 0;
             }},
            {"EastPaysAsTheOthers", [](RuleSet& rules) { rules.eastPaymentFactor = 1; }},
            {"CallingNotRequired", [](RuleSet& rules) { rules.play.callingRequired = false; }},
            {"NoChow", [](RuleSet& rules) { rules.play.chowAllowed = false; }},
            {"NoRobbingTheKong", [](RuleSet& rules) { rules.play.robbingKongAllowed = false; }},
            {"MinimumScore", [](RuleSet& rules) { rules.play.minimumScore = kSomeMinimum; }},
            {"MinimumScoreWithoutCalling",
             [](RuleSet& rules) {
                 rules.play.minimumScore = kSomeMinimum;
                 rules.play.callingRequired = false;
             }},
            {"Flowers", [](RuleSet& rules) { rules.flowers = true; }},
        };

        constexpr int kHandsOfAShortMatch = kSeatCount;
        constexpr uint32_t kMatchSeed = 4100;
        constexpr uint32_t kWorldSeeds = 4;
        /// The decisions between two that the searching player takes, and its budget: a rollout is a whole hand, slow in Debug.
        constexpr int kSearchEvery = 12;
        constexpr int kSearchWorlds = 1;
        constexpr int kSearchCandidates = 2;

        class RuleSetVariantTest : public ::testing::TestWithParam<Variant> {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }

            static MahjongSettings Settings() {
                MahjongSettings settings;
                settings.handsPerMatch = kHandsOfAShortMatch;
                settings.replayDrawnHand = false;
                GetParam().change(settings.rules);
                settings.flowers = settings.rules.flowers;
                return settings;
            }

            /// The finished `match` kept the points of the table and replays from its log to the same scores.
            static void ExpectKeptAndReplayed(const Match& match, const Vector<MatchLogEvent>& events) {
                int total = 0;
                for (const int score : match.Scores()) {
                    total += score;
                }
                EXPECT_EQ(total, kSeatCount * match.GetSettings().startingScore);

                Match replayed;
                const ReplayStatus status = ReplayMatchLog(events, replayed);
                ASSERT_TRUE(status.has_value()) << "the replay stops at event " << status.error().index;
                EXPECT_EQ(replayed.GetPhase(), MatchPhase::Finished);
                EXPECT_EQ(replayed.Scores(), match.Scores());
                EXPECT_EQ(replayed.GetSettings().rules, match.GetSettings().rules);
            }
        };

    }  // namespace

    TEST(RuleSetComputerTest, TheViewCarriesTheRulesOfTheHand) {
        RuleSet rules;
        rules.doubles.dragonSet = 0;
        rules.play.chowAllowed = false;
        rules.eastPaymentFactor = 1;

        const HandModel model = BeginUnder(QuietSpec(), rules);

        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(MakeTableView(model, seat).rules, rules) << "seat " << seat;
        }
    }

    TEST(RuleSetComputerTest, AValueTileIsOneWhosePungDoublesUnderTheRules) {
        const auto keep = [](const char* tile, const RuleSet& rules) { return KeepValue(T(tile), ValueTilesOf(rules, Wind::South, Wind::East)); };

        RuleSet noDragons;
        noDragons.doubles.dragonSet = 0;
        EXPECT_FALSE(IsValueTile(T("Rd"), Wind::South, Wind::East, noDragons));
        EXPECT_EQ(keep("Rd", noDragons), kKeepWorthless);
        EXPECT_EQ(keep("Sw", noDragons), kKeepValueTile);

        RuleSet noOwnWind;
        noOwnWind.doubles.ownWindSet = 0;
        EXPECT_EQ(keep("Sw", noOwnWind), kKeepWorthless);
        EXPECT_EQ(keep("Ew", noOwnWind), kKeepValueTile);
        // A wind that is both keeps the double the other rule gives it.
        EXPECT_TRUE(IsValueTile(T("Ew"), Wind::East, Wind::East, noOwnWind));

        RuleSet noRoundWind;
        noRoundWind.doubles.roundWindSet = 0;
        EXPECT_EQ(keep("Ew", noRoundWind), kKeepWorthless);
        EXPECT_EQ(keep("Sw", noRoundWind), kKeepValueTile);
        noRoundWind.doubles.ownWindSet = 0;
        EXPECT_FALSE(IsValueTile(T("Ew"), Wind::East, Wind::East, noRoundWind));
    }

    TEST(RuleSetComputerTest, APungThatNoLongerDoublesIsNotClaimedAtAnEqualShanten) {
        TableView view = MakeTableView(SouthWindowModel(Format("{} Rd Rd", kPartials), "Rd"), kSeat1);
        MahjongRng rng(kRngSeed);
        ASSERT_EQ(ChooseClaimAction(view, rng), HandAction::MakeClaim(ClaimKind::Pung));

        view.rules.doubles.dragonSet = 0;

        EXPECT_EQ(ChooseClaimAction(view, rng), HandAction::MakePass());
    }

    TEST(RuleSetComputerTest, WhereCallingIsNotRequiredTheHandIsDeclaredOnlyForItsDouble) {
        const HandAction declared = HandAction::MakeDiscard(T("Gd"), true);
        const HandAction undeclared = HandAction::MakeDiscard(T("Gd"));
        LevelProfile pickWait = kNormalProfile;
        pickWait.ownDrawsPickWait = true;
        LevelProfile forgetful = kNormalProfile;
        forgetful.skipDeclarationPercent = kPercentBase;

        for (const LevelProfile& profile : {kNormalProfile, pickWait}) {
            TableView view = FirstTurnWaiting(false);
            const TurnDecision first = Decide(view, profile);
            EXPECT_EQ(first.step, TurnStep::Declare);
            EXPECT_EQ(first.action, declared);

            view.own.discardCount = 1;
            const TurnDecision later = Decide(view, profile);
            EXPECT_EQ(later.step, TurnStep::KeepWaiting);
            EXPECT_EQ(later.action, undeclared);
            EXPECT_TRUE(Has(view.legal, later.action));
        }

        TableView noDouble = FirstTurnWaiting(false);
        noDouble.rules.doubles.callingFirstHand = 0;
        // No declaration is made, so a seat that forgets to declare keeps the wait all the same.
        const TurnDecision kept = Decide(noDouble, forgetful);
        EXPECT_EQ(kept.step, TurnStep::KeepWaiting);
        EXPECT_EQ(kept.action, undeclared);

        TableView required = FirstTurnWaiting(true);
        required.own.discardCount = 1;
        required.rules.doubles.callingFirstHand = 0;
        EXPECT_EQ(Decide(required).action, declared);
    }

    TEST(RuleSetComputerTest, WhereCallingIsNotRequiredAWaitingHandTakesItsKongBeforeItKeepsTheWait) {
        // East holds four east winds with the one it draws, and waits on 6m and 9m with the fourth thrown or set aside.
        RuleSet rules;
        rules.play.callingRequired = false;
        TableView view = MakeTableView(BeginUnder(SpecOf("Ew Ew Ew 1p 2p 3p 4s 5s 6s 7m 8m 5p 5p", "Ew"), rules), kSeat0);
        view.own.discardCount = 1;  // a declaration adds no double any more

        const TurnDecision decision = Decide(view);

        EXPECT_EQ(decision.step, TurnStep::Kong);
        EXPECT_EQ(decision.action, HandAction::MakeConcealedKong(T("Ew")));
    }

    TEST(RuleSetComputerTest, ASearchedDiscardThatKeepsAnUndeclaredWaitIsLabelledSo) {
        TableView view = FirstTurnWaiting(false);
        view.own.discardCount = 1;
        // No candidate beats the rules' choice by this margin, so the search answers with it.
        const LevelProfile searching = SearchProfile(kWorlds, kCandidates, kHugeMargin);
        MahjongRng rng(kRngSeed);
        ASSERT_TRUE(Begin(view, rng, searching).has_value()) << "the decision is searched";

        const TurnDecision decision = Decide(view, searching);

        EXPECT_EQ(decision.action, HandAction::MakeDiscard(T("Gd")));
        EXPECT_EQ(decision.step, TurnStep::KeepWaiting);
    }

    TEST(RuleSetComputerTest, WhereCallingIsNotRequiredDeclaringLaterLosesNoRound) {
        TableView view = MakeView(kPairWait);
        const OwnDrawsModel model{.depth = 1};
        const Vector<DiscardValue> laterRequired = ValueLater(view, model);

        view.rules.play.callingRequired = false;
        const Vector<DiscardValue> now = ValueWaits(view);
        const Vector<DiscardValue> later = ValueLater(view, model);

        const DiscardValue* required = Find(laterRequired, "Gd");
        const DiscardValue* declared = Find(now, "Gd");
        const DiscardValue* undeclared = Find(later, "Gd");
        ASSERT_TRUE(required != nullptr && declared != nullptr && undeclared != nullptr);
        EXPECT_LT(required->winChance, declared->winChance);
        EXPECT_EQ(undeclared->winChance, declared->winChance);
        // What is lost is the double of the declaration with the first discard.
        EXPECT_LT(undeclared->meanWinScore, declared->meanWinScore);
    }

    TEST(RuleSetComputerTest, AWinPaysWhatSettleGivesUnderAnotherEastFactor) {
        constexpr int kScore = 130;
        for (const int factor : {1, 3, kMaxEastPaymentFactor}) {
            RuleSet rules;
            rules.eastPaymentFactor = factor;
            for (Seat winner = 0; winner < kSeatCount; ++winner) {
                for (Seat east = 0; east < kSeatCount; ++east) {
                    const SeatScores scores = {kScore, kScore, kScore, kScore};
                    EXPECT_EQ(WinPayoff(kScore, winner == east, WinSource::SelfDraw, rules), ClassicSettle(scores, winner, east, factor)[winner] * kMilliPerPoint)
                        << "factor " << factor << " winner " << winner << " east " << east;
                }
            }
        }
        // With no factor for East, standing next to a winner costs East what it costs anybody.
        RuleSet level;
        level.eastPaymentFactor = 1;
        EXPECT_EQ(NotWinningValue(70, true, level), NotWinningValue(70, false, level));
    }

    TEST(RuleSetComputerTest, TheOwnDrawsValuePaysByTheEastFactorOfTheRules) {
        TableView view = MakeView(kPairWait);
        const Vector<DiscardValue> classic = ValueWaits(view);
        view.rules.eastPaymentFactor = 1;
        const Vector<DiscardValue> level = ValueWaits(view);

        const DiscardValue* doubled = Find(classic, "Gd");
        const DiscardValue* plain = Find(level, "Gd");
        ASSERT_TRUE(doubled != nullptr && plain != nullptr);
        EXPECT_EQ(plain->winChance, doubled->winChance);
        EXPECT_EQ(plain->meanWinScore, doubled->meanWinScore);
        EXPECT_NE(plain->expected, doubled->expected);
    }

    TEST(RuleSetComputerTest, AWinBelowTheMinimumScoreIsNoWinToTheOwnDrawsValue) {
        TableView view = MakeView(kPairWait);
        const Vector<DiscardValue> classic = ValueWaits(view);
        const DiscardValue* any = Find(classic, "Gd");
        ASSERT_NE(any, nullptr);

        // The mean of a cheap and a dear wait as the minimum leaves the dear one.
        view.rules.play.minimumScore = any->meanWinScore;
        const Vector<DiscardValue> dearOnly = ValueWaits(view);
        const DiscardValue* dear = Find(dearOnly, "Gd");
        ASSERT_NE(dear, nullptr);
        EXPECT_GT(dear->winChance, 0);
        EXPECT_LT(dear->winChance, any->winChance);
        EXPECT_GE(dear->meanWinScore, view.rules.play.minimumScore);

        view.rules.play.minimumScore = kDefaultLimit;
        const Vector<DiscardValue> beyond = ValueWaits(view);
        const DiscardValue* none = Find(beyond, "Gd");
        ASSERT_NE(none, nullptr);
        EXPECT_EQ(none->winChance, 0);
        EXPECT_EQ(none->meanWinScore, 0);
    }

    TEST(RuleSetComputerTest, UnderAMinimumScoreADiscardWinsOnlyWithTheKindsADiscardMayWinWith) {
        TableView view = MakeView(kPairWait);
        // Only a win drawn from the wall reaches the limit.
        view.rules.points.winTileFromWall = kMaxRulePoints;
        view.rules.play.minimumScore = kDefaultLimit;

        const Vector<DiscardValue> drawn = ValueWaits(view);
        const Vector<DiscardValue> withDiscards = ValueWaits(view, OwnDrawsModel{.discardWins = true});

        const DiscardValue* alone = Find(drawn, "Gd");
        const DiscardValue* both = Find(withDiscards, "Gd");
        ASSERT_TRUE(alone != nullptr && both != nullptr);
        EXPECT_GT(alone->winChance, 0);
        EXPECT_EQ(both->winChance, alone->winChance);
        EXPECT_EQ(both->expected, alone->expected);
    }

    TEST(RuleSetComputerTest, UnderAMinimumScoreTheWorldDrawsFromTheLooseReserveOnlyWhereThatListsTheWin) {
        HandModel played = LooseTileWin(0);
        ASSERT_TRUE(played.DeclareWin(kSeat0).has_value());
        const int score = SettleHand(played).scores[kSeat0];

        for (const bool needed : {false, true}) {
            const TableView view = MakeTableView(LooseTileWin(needed ? score : 1), kSeat0);
            ASSERT_TRUE(Has(view.legal, HandAction::MakeDeclareWin())) << "score " << score;
            MahjongRng rng(kRngSeed);

            const Optional<HandModel> world = SampleWorld(view, rng);

            ASSERT_TRUE(world.has_value()) << "needed " << needed;
            EXPECT_TRUE(SameTableView(view, MakeTableView(*world, kSeat0), {.moves = true}));
            EXPECT_EQ(world->Capture().drawnLoose, needed);
        }
    }

    TEST(RuleSetComputerTest, AWorldListsAWinOfAMinimumThatOnlyAHigherLimitAllows) {
        FixedWallSpec spec = SpecOf("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd", "1p 9s");
        RuleSet rules;
        rules.play.callingRequired = false;
        rules.play.minimumScore = kDefaultLimit + kScoreRounding;
        const TableView view = MakeTableView(BeginUnder(spec, rules, 2 * kDefaultLimit), kSeat0);
        ASSERT_TRUE(Has(view.legal, HandAction::MakeDeclareWin()));
        MahjongRng rng(kRngSeed);

        EXPECT_TRUE(GivesAWorld(view, rng));
    }

    TEST(RuleSetComputerTest, AWorldOfRulesWithFlowersHoldsThemAllWhileNoneLiesOpen) {
        const RulePreset* preset = FindRulePreset("classic-flowers");
        ASSERT_NE(preset, nullptr);
        MahjongSettings settings;
        ApplyPreset(settings, *preset);
        HandModel model;
        ASSERT_TRUE(model.Begin(settings, MakeFixedWall(QuietSpec(), true), MakeSeatWinds(kSeat0), Wind::East).has_value());
        const TableView view = MakeTableView(model, kSeat0);
        for (const PublicSeat& seat : view.seats) {
            ASSERT_TRUE(seat.bonus.empty());
        }
        MahjongRng rng(kRngSeed);

        const Optional<HandModel> world = SampleWorld(view, rng);

        ASSERT_TRUE(world.has_value());
        EXPECT_TRUE(world->GetSettings().flowers);
        EXPECT_TRUE(SameTableView(view, MakeTableView(*world, kSeat0), {.moves = true}));
        EXPECT_EQ(world->GetWall().Remaining(), model.GetWall().Remaining());
        const Vector<int> ids = WallTileIds(world->GetWall());
        EXPECT_EQ(eastl::count_if(ids.begin(), ids.end(), [](int id) { return Tile{static_cast<uint8_t>(id)}.IsBonus(); }), static_cast<ptrdiff_t>(kBonusCount));
    }

    TEST_P(RuleSetVariantTest, EveryDecisionOfSeededHandsGivesAWorldOfTheRules) {
        int views = 0;
        for (uint32_t seed = 0; seed < kWorldSeeds; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(Settings(), kMatchSeed + seed).has_value());
            HandModel& hand = match.Hand();
            ComputerTable table(seed);
            MahjongRng rng(seed + 1);
            for (int step = 0; hand.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit) << "seed " << seed;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const TableView view = MakeTableView(hand, seat);
                    if (!view.legal.empty()) {
                        ++views;
                        ASSERT_TRUE(GivesAWorld(view, rng)) << "seed " << seed << " step " << step << " seat " << seat;
                    }
                }
                ASSERT_TRUE(table.Step(hand).has_value()) << "seed " << seed << " step " << step;
            }
        }
        EXPECT_GT(views, 0);
    }

    TEST_P(RuleSetVariantTest, NormalPlaysAWholeMatchThatReplays) {
        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        ASSERT_TRUE(session.StartMatch(Settings(), kMatchSeed, kAllComputers).has_value());

        ASSERT_TRUE(PlayOutMatch(session));

        ExpectKeptAndReplayed(match, log.Events());
    }

    TEST_P(RuleSetVariantTest, TheSearchPlayerPlaysAWholeMatchThatReplays) {
        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        ASSERT_TRUE(session.StartMatch(Settings(), kMatchSeed, kAllPeople).has_value());
        ComputerPlayer normal(kRngSeed);
        ComputerPlayer searching(kRngSeed, SearchProfile(kSearchWorlds, kSearchCandidates));
        int decisions = 0;
        int searches = 0;

        for (int step = 0; session.GetPhase() != SessionPhase::MatchOver; ++step) {
            ASSERT_LT(step, kSessionActionLimit);
            if (session.GetPhase() == SessionPhase::HandOver) {
                ASSERT_TRUE(session.NextHand().has_value());
                continue;
            }
            const TableView view = MakeTableView(match.Hand(), session.Actor());
            ComputerPlayer& player = ++decisions % kSearchEvery == 0 ? searching : normal;
            PlayerDecision decision = player.Begin(view);
            if (decision.run.has_value()) {
                while (!decision.run->Done()) {
                    decision.run->Step();
                }
                // A world that cannot be made, or that refuses a step of its rollout, is dropped without a word.
                ASSERT_EQ(decision.run->DroppedWorlds(), 0) << "decision " << decisions;
                ++searches;
                decision.action = decision.run->Result();
            }
            ASSERT_TRUE(decision.action.has_value());
            ASSERT_TRUE(session.PerformPerson(*decision.action).has_value()) << "decision " << decisions;
        }

        EXPECT_GT(searches, 0);
        ExpectKeptAndReplayed(match, log.Events());
    }

    INSTANTIATE_TEST_SUITE_P(Rules, RuleSetVariantTest, ::testing::ValuesIn(kVariants), [](const ::testing::TestParamInfo<Variant>& info) { return info.param.name; });

}  // namespace BECore::Mahjong::Tests
