#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/SeatPlates.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/UiPalette.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The expectations are worked out here from the rules (a hand counts, a round is a quarter of the match), not taken from the function under test.
namespace BECore::Mahjong::Tests {

    namespace {

        const char* const kRoundWords[2][4] = {{"East", "South", "West", "North"}, {"Восток", "Юг", "Запад", "Север"}};
        const char* const kLetters[2][4] = {{"E", "S", "W", "N"}, {"В", "Ю", "З", "С"}};

        /// The cases switch its language, so this table is the file's own.
        UIStrings& OwnWords() {
            static UIStrings strings;
            static UIStrings& loaded = LoadShippedWords(strings);
            return loaded;
        }

        int LanguageIndex() {
            return OwnWords().GetLanguage() == "ru"_intern ? 1 : 0;
        }

        String RoundText(int roundIndex, int number) {
            return Format("{} {}", String(kRoundWords[LanguageIndex()][roundIndex]), number);
        }

        String WallText(size_t liveTiles) {
            const String count = Format("{}", liveTiles);
            return Tr(OwnWords(), "panel.wall", {{"wall", count}});
        }

        void ExpectPanel(const SessionTable& table, Seat bottom) {
            const CenterPanelText panel = MakeCenterPanel(OwnWords(), table.session, table.match);
            const HandModel& hand = table.match.Hand();
            const auto facts = MakeSeatPlateFacts(table.session, hand);
            EXPECT_EQ(panel.wallText, WallText(hand.GetWall().LiveCount()));
            EXPECT_EQ(panel.wallText.find('{'), String::npos);
            EXPECT_EQ(panel.round.find('{'), String::npos);
            const Seat turn = table.session.GetPhase() == SessionPhase::Playing ? hand.CurrentSeat() : kNoSeat;
            int dealers = 0;
            int turns = 0;
            for (int position = 0; position < kSeatCount; ++position) {
                const CenterPanelSeat& side = panel.seats[static_cast<size_t>(position)];
                const Seat seat = SeatAtPosition(bottom, position);
                const SeatPlateFacts& fact = facts[static_cast<size_t>(seat)];
                EXPECT_EQ(side.wind, kLetters[LanguageIndex()][static_cast<int>(hand.SeatWind(seat))]) << "position " << position;
                EXPECT_EQ(side.score, table.match.Scores()[static_cast<size_t>(seat)]) << "position " << position;
                EXPECT_EQ(fact.dealer, hand.SeatWind(seat) == Wind::East) << "position " << position;
                EXPECT_EQ(fact.turn, seat == turn) << "position " << position;
                dealers += fact.dealer ? 1 : 0;
                turns += fact.turn ? 1 : 0;
            }
            EXPECT_EQ(dealers, 1);
            EXPECT_EQ(turns, turn == kNoSeat ? 0 : 1);
        }

        template <class Check>
        void InEachLanguage(Check&& check) {
            ForEachLanguage(OwnWords(), check);
        }

    }  // namespace

    TEST(CenterPanelTest, TheHandNumberCountsInsideTheRoundForAMatchOf16Hands) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        for (int played = 0; played < kFullMatchHands; ++played) {
            ASSERT_EQ(table.match.HandsPlayed(), played);
            EXPECT_EQ(HandNumberInRound(table.match), played % 4 + 1) << "hand " << played;
            InEachLanguage([&](PoolString) { EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(played / 4, played % 4 + 1)) << "hand " << played; });
            ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Win, NextSeat(table.match.East())));
        }
        ASSERT_EQ(table.match.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(HandNumberInRound(table.match), 4);
        InEachLanguage([&](PoolString) { EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(3, 4)); });
    }

    TEST(CenterPanelTest, TheHandNumberCountsInsideTheRoundForAMatchOf8Hands) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers, kSessionSeed, kShortMatchHands));
        for (int played = 0; played < kShortMatchHands; ++played) {
            EXPECT_EQ(HandNumberInRound(table.match), played % 2 + 1) << "hand " << played;
            InEachLanguage([&](PoolString) { EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(played / 2, played % 2 + 1)) << "hand " << played; });
            ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Win, NextSeat(table.match.East())));
        }
        EXPECT_EQ(HandNumberInRound(table.match), 2);
        InEachLanguage([&](PoolString) { EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(3, 2)); });
    }

    TEST(CenterPanelTest, ARoundOfRiichiHasFourHandsAndTheNumberCountsOnInTheExtraWind) {
        for (const int length : {4, 8}) {
            SessionTable table;
            MahjongSettings settings = RiichiSettings();
            settings.handsPerMatch = length;
            ASSERT_TRUE(table.session.StartMatch(settings, kSessionSeed, kAllComputers).has_value());
            // Nobody gets the target, so the match goes a wind further
            for (int played = 0; played < length + 4; ++played) {
                ASSERT_EQ(table.match.HandsPlayed(), played);
                InEachLanguage(
                    [&](PoolString) { EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(played / 4, played % 4 + 1)) << length << " hands, hand " << played; });
                ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Win, NextSeat(table.match.East())));
            }
            ASSERT_EQ(table.match.GetPhase(), MatchPhase::Finished);
            const int last = length + 3;
            EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(last / 4, last % 4 + 1)) << length << " hands";
        }
    }

    TEST(CenterPanelTest, AMatchThatEndsOnAHandEastKeptShowsThatHand) {
        SessionTable table;
        ASSERT_TRUE(table.session.StartMatch(RiichiSettings(), kSessionSeed, kAllComputers).has_value());
        ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Win, NextSeat(table.match.East())));
        const Seat east = table.match.East();
        HandSettlement bankrupting;
        bankrupting.kind = ResultKind::Win;
        bankrupting.winner = east;
        bankrupting.east = east;
        bankrupting.roundWind = table.match.RoundWind();
        const int all = table.match.Scores()[static_cast<size_t>(NextSeat(east))] + 100;
        bankrupting.deltas[static_cast<size_t>(east)] = all;
        bankrupting.deltas[static_cast<size_t>(NextSeat(east))] = -all;
        ASSERT_TRUE(table.match.ApplySettlement(bankrupting).has_value());
        ASSERT_EQ(table.match.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(0, 2));
    }

    TEST(CenterPanelTest, ADrawnHandThatIsReplayedKeepsTheNumberAndAnEastWinMovesIt) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Drawn, kNoSeat));
        EXPECT_EQ(table.match.HandsPlayed(), 0);
        EXPECT_EQ(HandNumberInRound(table.match), 1);
        ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Win, table.match.East()));
        EXPECT_EQ(HandNumberInRound(table.match), 2) << "an East repeat counts as a hand";
        ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Drawn, kNoSeat));
        EXPECT_EQ(HandNumberInRound(table.match), 2);
        EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).round, RoundText(0, 2));

        SessionTable counted;
        ASSERT_NO_FATAL_FAILURE(counted.Start(kAllComputers, kSessionSeed, kFullMatchHands, false));
        ASSERT_NO_FATAL_FAILURE(counted.Settle(ResultKind::Drawn, kNoSeat));
        EXPECT_EQ(HandNumberInRound(counted.match), 2) << "a drawn hand that is not replayed counts";
    }

    TEST(CenterPanelTest, EachSideShowsTheSeatThatSitsThereForEveryBottomSeatAndEveryLanguage) {
        for (Seat person = 0; person < kSeatCount; ++person) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.Start(PersonAt(person)));
            ASSERT_EQ(BottomSeat(table.session), person);
            for (int hand = 0; hand < 3; ++hand) {
                InEachLanguage([&](PoolString) { ExpectPanel(table, person); });
                SeatScores deltas{};
                deltas[static_cast<size_t>(hand)] = 30;
                deltas[static_cast<size_t>((hand + 1) % kSeatCount)] = -30;
                HandSettlement settlement;
                settlement.kind = ResultKind::Win;
                settlement.winner = NextSeat(table.match.East());
                settlement.east = table.match.East();
                settlement.roundWind = table.match.RoundWind();
                settlement.deltas = deltas;
                ASSERT_TRUE(table.match.ApplySettlement(settlement).has_value());
            }
            InEachLanguage([&](PoolString) { ExpectPanel(table, person); });
        }
    }

    TEST(CenterPanelTest, TheTurnFollowsTheSeatAndStaysOnTheDiscarderInAClaimWindowAndIsNoneAtHandOver) {
        int claimWindows = 0;
        for (uint32_t seed = 1; seed <= 4; ++seed) {
            SessionTable table;
            ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers, seed, kShortMatchHands));
            for (int actions = 0; actions < kSessionActionLimit && table.session.GetPhase() == SessionPhase::Playing; ++actions) {
                ASSERT_NO_FATAL_FAILURE(ExpectPanel(table, 0));
                claimWindows += table.match.Hand().GetPhase() == Phase::Claim ? 1 : 0;
                ASSERT_TRUE(table.session.StepComputer().has_value());
            }
            ASSERT_EQ(table.session.GetPhase(), SessionPhase::HandOver);
            ASSERT_NO_FATAL_FAILURE(ExpectPanel(table, 0));
            for (const SeatPlateFacts& facts : MakeSeatPlateFacts(table.session, table.match.Hand())) {
                EXPECT_FALSE(facts.turn);
            }
        }
        EXPECT_GT(claimWindows, 0);
    }

    TEST(CenterPanelTest, TheWallCountIsTheLiveWallAndFallsWithTheDraws) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        size_t last = table.match.Hand().GetWall().LiveCount();
        EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).wallText, WallText(last));
        for (int actions = 0; actions < kSessionActionLimit && table.session.GetPhase() == SessionPhase::Playing; ++actions) {
            ASSERT_TRUE(table.session.StepComputer().has_value());
            const size_t now = table.match.Hand().GetWall().LiveCount();
            EXPECT_EQ(MakeCenterPanel(OwnWords(), table.session, table.match).wallText, WallText(now));
            EXPECT_LE(now, last);
            last = now;
        }
        // A hand without flowers: its wall holds fewer tiles than the whole set.
        EXPECT_LT(last, static_cast<size_t>(kTileSetSize));
    }

    TEST(CenterPanelTest, HiddenTilesDoNotChangeThePanel) {
        // Two matches with the same East differ in every wall and hand, and not in anything the table shows
        SessionTable first;
        ASSERT_NO_FATAL_FAILURE(first.Start(kAllComputers, kSessionSeed));
        SessionTable other;
        bool found = false;
        for (uint32_t seed = kSessionSeed + 1; seed < kSessionSeed + 200 && !found; ++seed) {
            ASSERT_NO_FATAL_FAILURE(other.Start(kAllComputers, seed));
            found = other.match.East() == first.match.East();
        }
        ASSERT_TRUE(found);
        ASSERT_NE(Snapshot(first.match.Hand()), Snapshot(other.match.Hand()));
        const auto firstFacts = MakeSeatPlateFacts(first.session, first.match.Hand());
        const auto otherFacts = MakeSeatPlateFacts(other.session, other.match.Hand());
        for (size_t seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(firstFacts[seat].dealer, otherFacts[seat].dealer);
            EXPECT_EQ(firstFacts[seat].turn, otherFacts[seat].turn);
        }
        EXPECT_EQ(BottomSeat(first.session), BottomSeat(other.session));
        InEachLanguage([&](PoolString) {
            const CenterPanelText a = MakeCenterPanel(OwnWords(), first.session, first.match);
            const CenterPanelText b = MakeCenterPanel(OwnWords(), other.session, other.match);
            EXPECT_EQ(a.round, b.round);
            EXPECT_EQ(a.wallText, b.wallText);
            for (size_t position = 0; position < kSeatCount; ++position) {
                EXPECT_EQ(a.seats[position].wind, b.seats[position].wind);
                EXPECT_EQ(a.seats[position].score, b.seats[position].score);
            }
        });
    }

    TEST(CenterPanelTest, TheDealerIsReadFromTheWindsOfTheHandShownAfterTheLastHand) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers, kSessionSeed, kShortMatchHands));
        for (int played = 0; played < kShortMatchHands; ++played) {
            ASSERT_NO_FATAL_FAILURE(table.Settle(ResultKind::Win, NextSeat(table.match.East())));
        }
        ASSERT_EQ(table.match.GetPhase(), MatchPhase::Finished);
        ASSERT_NO_FATAL_FAILURE(ExpectPanel(table, 0));
    }

    TEST(CenterPanelTest, TheWordsOfThePanelAreInBothLanguages) {
        SessionTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kAllComputers));
        const CenterPanelText english = MakeCenterPanel(OwnWords(), table.session, table.match);
        ASSERT_TRUE(OwnWords().SetLanguage("ru"_intern));
        const CenterPanelText russian = MakeCenterPanel(OwnWords(), table.session, table.match);
        ASSERT_TRUE(OwnWords().SetLanguage("en"_intern));
        EXPECT_NE(english.round, russian.round);
        EXPECT_NE(english.wallText, russian.wallText);
        EXPECT_NE(english.seats[0].wind, russian.seats[0].wind);
        for (const CenterPanelSeat& side : english.seats) {
            EXPECT_EQ(side.wind.size(), 1u);
        }
    }

    TEST(CenterPanelTest, TheLightRunsAlongTheEdgeOfItsSideAndTheDealerMarkLiesOnTheInnerBoundaryOfItsCellForAnyPanelSize) {
        constexpr float kTolerance = 0.001f;
        for (const Rect& panel : {Rect(15.0f, 25.0f, 300.0f, 200.0f), Rect(0.0f, 0.0f, 168.0f, 70.0f), Rect(40.0f, 7.0f, 600.0f, 90.0f)}) {
            SCOPED_TRACE(panel.w);
            const float width = kPanelTurnLightWidth;
            const Rect bottom = PanelTurnLight(panel, 0, width);
            const Rect right = PanelTurnLight(panel, 1, width);
            const Rect top = PanelTurnLight(panel, 2, width);
            const Rect left = PanelTurnLight(panel, 3, width);
            EXPECT_NEAR(bottom.y + bottom.h, panel.y + panel.h, kTolerance);
            EXPECT_NEAR(bottom.w, panel.w, kTolerance);
            EXPECT_NEAR(top.y, panel.y, kTolerance);
            EXPECT_NEAR(top.w, panel.w, kTolerance);
            EXPECT_NEAR(left.x, panel.x, kTolerance);
            EXPECT_NEAR(left.h, panel.h, kTolerance);
            EXPECT_NEAR(right.x + right.w, panel.x + panel.w, kTolerance);
            EXPECT_NEAR(right.h, panel.h, kTolerance);
            for (const Rect& rect : {bottom, right, top, left}) {
                EXPECT_NEAR(eastl::min(rect.w, rect.h), width, kTolerance);
            }

            const float row = kPanelRowShare * panel.h;
            const float side = kPanelSideShare * panel.w;
            const float thickness = kDealerMarkHeight;
            const Rect lower = PanelDealerMark(panel, 0, thickness);
            const Rect rightMark = PanelDealerMark(panel, 1, thickness);
            const Rect upper = PanelDealerMark(panel, 2, thickness);
            const Rect leftMark = PanelDealerMark(panel, 3, thickness);
            EXPECT_NEAR(upper.y, panel.y + row, kTolerance);
            EXPECT_NEAR(lower.y + lower.h, panel.y + panel.h - row, kTolerance);
            EXPECT_NEAR(upper.w, panel.w, kTolerance);
            EXPECT_NEAR(lower.w, panel.w, kTolerance);
            EXPECT_NEAR(leftMark.x, panel.x + side, kTolerance);
            EXPECT_NEAR(rightMark.x + rightMark.w, panel.x + panel.w - side, kTolerance);
            EXPECT_NEAR(leftMark.h, panel.h - 2.0f * row, kTolerance);
            EXPECT_NEAR(rightMark.h, panel.h - 2.0f * row, kTolerance);
            for (const Rect& rect : {lower, rightMark, upper, leftMark}) {
                EXPECT_NEAR(eastl::min(rect.w, rect.h), thickness, kTolerance);
                EXPECT_GE(rect.x, panel.x - kTolerance);
                EXPECT_GE(rect.y, panel.y - kTolerance);
                EXPECT_LE(rect.x + rect.w, panel.x + panel.w + kTolerance);
                EXPECT_LE(rect.y + rect.h, panel.y + panel.h + kTolerance);
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
