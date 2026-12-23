#include <Common/Require.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Table/TableEvents.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/SessionTestSupport.h>

// What the table tells as news, once each. Pure logic over a `TableSession`: no scene.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr SeatScores kEvenScores{2000, 2000, 2000, 2000};

        using Events = Vector<TableEvent>;

        TableEvent SetOf(TableEventKind kind, Seat seat, const char* dragon = nullptr) {
            return TableEvent{kind, seat, 0, dragon != nullptr ? T(dragon) : Tile{}};
        }

        TableEvent WinOf(Seat seat) {
            return TableEvent{TableEventKind::Win, seat, kNoMeld, Tile{}};
        }

        TableEvent MatchWonBy(Seat seat) {
            return TableEvent{TableEventKind::MatchWon, seat, kNoMeld, Tile{}};
        }

        /// A table from a fixed deal and a watch on it.
        struct Watched {
            SessionTable table;
            TableEventWatch watch;
            MahjongSettings settings = ShortMatch();

            void Start(const FixedWallSpec& spec, const SeatSetup& seats = kAllPeople, int handsPlayed = 0, const SeatScores& scores = kEvenScores) {
                FixedStart state;
                state.deal = MakeFixedDeal(spec);
                state.handsPlayed = handsPlayed;
                state.scores = scores;
                ASSERT_TRUE(table.session.StartMatch(settings, kSessionSeed, seats, UniformLevels(kDefaultLevel), state).has_value());
            }

            const TableEventBatch& Look() {
                return watch.Follow(table.match, table.session);
            }

            void Do(const HandAction& action) {
                const HandStatus status = table.session.PerformPerson(action);
                ASSERT_TRUE(status.has_value()) << "the action of seat " << table.session.Actor() << " was refused: " << static_cast<int>(status.error());
            }

            void Discard(const char* tile, bool declare = false) {
                Do(HandAction::MakeDiscard(T(tile), declare));
            }
        };

        /// East discards the 5p; seat 1 pungs it, later draws the fourth one and upgrades. Seat 3 waits on it when it declares.
        /// `secondDraw` is what East draws on its second turn.
        FixedWallSpec UpgradeSpec(const char* secondDraw = "Gd") {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "5p 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw";
            spec.hands[kSeat1] = "5p 5p 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Gd";
            spec.hands[kSeat2] = "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww";
            spec.hands[kSeat3] = "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd";
            spec.live = Format("1s 9s Nw {} 5p", secondDraw);
            return spec;
        }

        /// From the deal of `UpgradeSpec` to the moment seat 1 holds the fourth 5p; seat 3 declares its calling hand when `declare`.
        void PlayToTheUpgrade(Watched& watched, bool declare) {
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Pung)));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("9s"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Nw", declare));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd"));
        }

        /// Seat 1 pungs East's green dragon and later upgrades it with nobody to rob.
        FixedWallSpec DragonUpgradeSpec() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "Gd 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw";
            spec.hands[kSeat1] = "Gd Gd 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Rd";
            spec.hands[kSeat2] = "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww";
            spec.hands[kSeat3] = "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd";
            spec.live = "1s 9s Nw 5p Gd";
            return spec;
        }

        void PlayTheSelfDraw(Watched& watched) {
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd", true));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Wd"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("1p"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("9s"));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeDeclareWin()));
        }

        /// East discards the one tile it draws and the wall is empty.
        FixedWallSpec DrawnHandSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.live = "9m";
            spec.liveAfterDeal = 1;
            return spec;
        }

        FixedWallSpec ConcealedKongSpec(const char* tile) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = Format("{0} {0} {0} 1p 2p 3p 4s 5s 6s 7m 8m 9m Ew", tile);
            spec.live = tile;
            return spec;
        }

        TEST(TableEventsTest, AChowIsToldOnce) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(ChowSpec()));
            EXPECT_TRUE(watched.Look().newTable);
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            EXPECT_TRUE(watched.Look().events.empty()) << "a discard is no event";
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Chow, T("4p"))));
            const uint64_t serial = watched.Look().serial;
            EXPECT_EQ(watched.watch.Batch().events, Events{SetOf(TableEventKind::Chow, kSeat1)});
            EXPECT_FALSE(watched.watch.Batch().newTable);
            const TableEventBatch& again = watched.Look();
            EXPECT_TRUE(again.events.empty());
            EXPECT_FALSE(again.newTable);
            EXPECT_GT(again.serial, serial);
        }

        TEST(TableEventsTest, AClaimedPungAndKongCarryTheDragonOnly) {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat2] = "Gd Gd Gd 3s 6s 9s 3m 6m 9m Sw Ww Nw Wd";
            spec.hands[kSeat0] = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ww Nw Gd";
            spec.hands[kSeat3] = "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Rd";
            spec.live = "9m";
            {
                Watched watched;
                ASSERT_NO_FATAL_FAILURE(watched.Start(spec));
                watched.Look();
                ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd"));
                ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Pung)));
                EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Pung, kSeat2, "Gd")});
            }
            {
                Watched watched;
                ASSERT_NO_FATAL_FAILURE(watched.Start(spec));
                watched.Look();
                ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd"));
                ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Kong)));
                EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Kong, kSeat2, "Gd")});
            }
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Pung)));
            EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Pung, kSeat1)});
        }

        TEST(TableEventsTest, AConcealedKongOfDragonsNeverNamesItsTile) {
            const auto eventsOf = [](const char* tile, const char* swapped) {
                Watched watched;
                watched.Start(ConcealedKongSpec(tile));
                watched.Look();
                watched.Do(HandAction::MakeConcealedKong(T(tile)));
                if (swapped != nullptr) {
                    HandState state = watched.table.match.Hand().Capture();
                    state.hands[kSeat0].melds[0].first = T(swapped);
                    watched.table.match.Hand() = HandModel::ForDisplay(state);
                }
                return watched.Look().events;
            };
            const Events expected{SetOf(TableEventKind::Kong, kSeat0)};
            EXPECT_EQ(eventsOf("Rd", nullptr), expected);
            EXPECT_EQ(eventsOf("Rd", "1m"), expected);
        }

        TEST(TableEventsTest, AConcealedKongThatLiesOpenTellsItsDragon) {
            for (const auto& [tile, dragon] : {Pair<const char*, const char*>{"Rd", "Rd"}, {"7p", nullptr}}) {
                Watched watched;
                watched.settings.rules.shownConcealedKong = true;
                ASSERT_NO_FATAL_FAILURE(watched.Start(ConcealedKongSpec(tile)));
                watched.Look();
                ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeConcealedKong(T(tile))));
                EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Kong, kSeat0, dragon)}) << tile;
            }
        }

        TEST(TableEventsTest, AnAddedKongWithNoRobbingWindowIsToldAtOnce) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(DragonUpgradeSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd"));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Pung)));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Wd"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("9s"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("Nw"));
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Pung, kSeat1, "Gd")});
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeUpgradeKong(T("Gd"))));
            ASSERT_EQ(watched.table.match.Hand().GetPhase(), Phase::Discard);
            EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Kong, kSeat1, "Gd")});
            EXPECT_TRUE(watched.Look().events.empty());
        }

        TEST(TableEventsTest, AnAddedKongWaitsOutItsRobbingWindow) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(PlayToTheUpgrade(watched, true));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeUpgradeKong(T("5p"))));
            ASSERT_EQ(watched.table.match.Hand().GetPhase(), Phase::RobKong);
            EXPECT_TRUE(watched.Look().events.empty()) << "the table still shows a pung";
            EXPECT_TRUE(watched.Look().events.empty());
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakePass()));
            EXPECT_EQ(watched.Look().events, Events{SetOf(TableEventKind::Kong, kSeat1)});
            EXPECT_TRUE(watched.Look().events.empty());
        }

        TEST(TableEventsTest, ARobbedKongIsNeverToldButTheWinIs) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(PlayToTheUpgrade(watched, true));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeUpgradeKong(T("5p"))));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Mahjong)));
            ASSERT_EQ(watched.table.match.Hand().Result()->source, WinSource::RobbedKong);
            EXPECT_EQ(watched.Look().events, Events{WinOf(kSeat3)});
            EXPECT_TRUE(watched.Look().events.empty());
        }

        TEST(TableEventsTest, SeveralMovesBetweenTwoLooksComeInOrderWithTheSetsBeforeTheWin) {
            {
                Watched watched;
                ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec()));
                watched.Look();
                ASSERT_NO_FATAL_FAILURE(PlayToTheUpgrade(watched, false));
                ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeUpgradeKong(T("5p"))));
                EXPECT_EQ(watched.Look().events, (Events{SetOf(TableEventKind::Pung, kSeat1), SetOf(TableEventKind::Kong, kSeat1)}));
            }
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(PlayToTheUpgrade(watched, true));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeUpgradeKong(T("5p"))));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Mahjong)));
            EXPECT_EQ(watched.Look().events, (Events{SetOf(TableEventKind::Pung, kSeat1), WinOf(kSeat3)}));
        }

        TEST(TableEventsTest, AWinOnADiscardAndByASelfDrawIsToldOnce) {
            {
                Watched watched;
                ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec("2p")));
                watched.Look();
                ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
                ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Pung)));
                ASSERT_NO_FATAL_FAILURE(watched.Discard("Gd"));
                ASSERT_NO_FATAL_FAILURE(watched.Discard("9s"));
                ASSERT_NO_FATAL_FAILURE(watched.Discard("Nw", true));
                ASSERT_NO_FATAL_FAILURE(watched.Discard("2p"));
                watched.Look();
                ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Mahjong)));
                ASSERT_EQ(watched.table.match.Hand().Result()->source, WinSource::Discard);
                EXPECT_EQ(watched.Look().events, Events{WinOf(kSeat3)});
                EXPECT_TRUE(watched.Look().events.empty());
            }
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(LimitHandSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(PlayTheSelfDraw(watched));
            ASSERT_EQ(watched.table.match.Hand().Result()->source, WinSource::SelfDraw);
            EXPECT_EQ(watched.Look().events, Events{WinOf(kSeat0)});
            EXPECT_TRUE(watched.Look().events.empty());
        }

        TEST(TableEventsTest, ADrawnHandTellsNothing) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(DrawnHandSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(watched.Discard("9m"));
            ASSERT_EQ(watched.table.match.Hand().GetPhase(), Phase::Finished);
            EXPECT_TRUE(watched.Look().events.empty());
            ASSERT_TRUE(watched.table.session.NextHand().has_value());
            const TableEventBatch& next = watched.Look();
            EXPECT_TRUE(next.newTable) << "a new hand is a new table";
            EXPECT_TRUE(next.events.empty());
        }

        TEST(TableEventsTest, WhatLiesOnATableFirstSeenIsNoNews) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(UpgradeSpec()));
            ASSERT_NO_FATAL_FAILURE(PlayToTheUpgrade(watched, true));
            const TableEventBatch& sets = watched.Look();
            EXPECT_TRUE(sets.newTable);
            EXPECT_TRUE(sets.events.empty());

            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeUpgradeKong(T("5p"))));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Mahjong)));
            TableEventWatch late;
            EXPECT_TRUE(late.Follow(watched.table.match, watched.table.session).events.empty()) << "a result already there";
            EXPECT_TRUE(late.Follow(watched.table.match, watched.table.session).events.empty());
        }

        TEST(TableEventsTest, AForgottenTableIsSeenAfresh) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(ChowSpec()));
            const uint64_t serial = watched.Look().serial;
            watched.watch.Forget();
            EXPECT_GT(watched.watch.Batch().serial, serial);
            EXPECT_TRUE(watched.watch.Batch().newTable);
            EXPECT_TRUE(watched.watch.Batch().events.empty());
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Chow, T("4p"))));
            const TableEventBatch& batch = watched.Look();
            EXPECT_TRUE(batch.newTable);
            EXPECT_TRUE(batch.events.empty());
        }

        TEST(TableEventsTest, ANewMatchAResumedOneAnotherSessionAndATakenBackMoveAreNewTables) {
            Watched watched;
            MatchLog log;
            watched.table.session.SetLogSink(&log);
            ASSERT_NO_FATAL_FAILURE(watched.Start(ChowSpec()));
            watched.Look();
            const HandModel dealt = watched.table.match.Hand();
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            ASSERT_NO_FATAL_FAILURE(watched.Do(HandAction::MakeClaim(ClaimKind::Chow, T("4p"))));
            watched.Look();

            watched.table.match.Hand() = dealt;
            EXPECT_TRUE(watched.Look().newTable) << "fewer moves than seen";

            ASSERT_NO_FATAL_FAILURE(watched.Start(ChowSpec()));
            EXPECT_TRUE(watched.Look().newTable) << "a new match";

            const Vector<MatchLogEvent> events = log.Events();
            watched.table.session.SetLogSink(nullptr);
            constexpr size_t kFirstMatchEvents = 4;  // the start, the hand, the discard and the chow
            ASSERT_GE(events.size(), kFirstMatchEvents);
            const Vector<MatchLogEvent> first(events.begin(), events.begin() + kFirstMatchEvents);
            ASSERT_TRUE(watched.table.session.ResumeMatch(first, kAllPeople, kDefaultLevel).has_value());
            ASSERT_EQ(watched.table.match.Hand().Moves().size(), 2u);
            const TableEventBatch& resumed = watched.Look();
            EXPECT_TRUE(resumed.newTable) << "Continue";
            EXPECT_TRUE(resumed.events.empty());

            Watched other;
            ASSERT_NO_FATAL_FAILURE(other.Start(ChowSpec()));
            ASSERT_NO_FATAL_FAILURE(other.Discard("5p"));
            ASSERT_NO_FATAL_FAILURE(other.Do(HandAction::MakeClaim(ClaimKind::Chow, T("4p"))));
            const TableEventBatch& shown = watched.watch.Follow(other.table.match, other.table.session);
            EXPECT_TRUE(shown.newTable) << "another session";
            EXPECT_TRUE(shown.events.empty());
        }

        TEST(TableEventsTest, AnotherViewerIsTheSameTable) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(ChowSpec()));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(watched.Discard("5p"));
            watched.Look();
            const Seat before = watched.table.session.Viewer();
            watched.table.session.Reveal();
            ASSERT_NE(watched.table.session.Viewer(), before);
            const TableEventBatch& batch = watched.Look();
            EXPECT_FALSE(batch.newTable);
            EXPECT_TRUE(batch.events.empty());
        }

        /// The last hand of a match with `scores` is ended with nothing paid; the events of the look after it. With `secondSeatLooks`
        /// East has discarded and seat 1 has revealed itself, so it is the viewer.
        Events EndOfMatchWith(const SeatSetup& seats, const SeatScores& scores, bool secondSeatLooks = false) {
            Watched watched;
            watched.Start(QuietSpec(), seats, kShortMatchHands - 1, scores);
            if (secondSeatLooks) {
                watched.Discard("Gd");
                watched.table.session.Reveal();
                EXPECT_EQ(watched.table.session.Viewer(), kSeat1);
            }
            watched.Look();
            watched.table.Settle(ResultKind::Win, kSeat1);
            EXPECT_EQ(watched.table.match.GetPhase(), MatchPhase::Finished);
            const Events events = watched.Look().events;
            EXPECT_TRUE(watched.Look().events.empty());
            return events;
        }

        TEST(TableEventsTest, AMatchIsWonByAPersonOfTheTopScoreOnly) {
            EXPECT_EQ(EndOfMatchWith(PersonAt(kSeat2), {2000, 1000, 3000, 2000}), Events{MatchWonBy(kSeat2)});
            EXPECT_EQ(EndOfMatchWith(PersonAt(kSeat0), {2000, 3000, 1000, 2000}), Events{}) << "a computer came first";
            EXPECT_EQ(EndOfMatchWith(kAllComputers, {2000, 3000, 1000, 2000}), Events{});
            EXPECT_EQ(EndOfMatchWith(PersonAt(kSeat2), {3000, 1000, 3000, 1000}), Events{MatchWonBy(kSeat2)}) << "a shared first place";
            EXPECT_EQ(EndOfMatchWith(kAllPeople, {1000, 3000, 1000, 3000}), Events{MatchWonBy(kSeat1)}) << "nobody looks: the first of the standings";
            EXPECT_EQ(EndOfMatchWith(kAllPeople, {3000, 3000, 1000, 1000}), Events{MatchWonBy(kSeat0)});
            EXPECT_EQ(EndOfMatchWith(kAllPeople, {3000, 3000, 1000, 1000}, true), Events{MatchWonBy(kSeat1)}) << "the viewer is among the winners";
        }

        TEST(TableEventsTest, TheSettlementOfTheLastHandWinsTheMatch) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(LimitHandSpec(), kAllPeople, kShortMatchHands - 1));
            watched.Look();
            ASSERT_NO_FATAL_FAILURE(PlayTheSelfDraw(watched));
            EXPECT_EQ(watched.Look().events, Events{WinOf(kSeat0)});
            ASSERT_TRUE(watched.table.session.NextHand().has_value());
            ASSERT_EQ(watched.table.match.GetPhase(), MatchPhase::Finished);
            const TableEventBatch& batch = watched.Look();
            EXPECT_TRUE(batch.newTable);
            EXPECT_EQ(batch.events, Events{MatchWonBy(kSeat0)});
        }

        TEST(TableEventsTest, AMatchFirstSeenFinishedIsNoNews) {
            Watched watched;
            ASSERT_NO_FATAL_FAILURE(watched.Start(LimitHandSpec(), kAllPeople, kShortMatchHands - 1));
            ASSERT_NO_FATAL_FAILURE(PlayTheSelfDraw(watched));
            ASSERT_TRUE(watched.table.session.NextHand().has_value());
            EXPECT_TRUE(watched.Look().events.empty());
            EXPECT_TRUE(watched.Look().events.empty());
        }

        TEST(TableEventsTest, ARoomsTableTellsItsWinAndItsWonMatchButNothingOfATableItJoins) {
            Watched local;
            ASSERT_NO_FATAL_FAILURE(local.Start(LimitHandSpec()));
            ASSERT_NO_FATAL_FAILURE(local.Discard("Gd", true));
            ASSERT_NO_FATAL_FAILURE(local.Discard("Wd"));
            ASSERT_NO_FATAL_FAILURE(local.Discard("1p"));
            ASSERT_NO_FATAL_FAILURE(local.Discard("9s"));
            const HandState playing = local.table.match.Hand().Capture();
            ASSERT_NO_FATAL_FAILURE(local.Do(HandAction::MakeDeclareWin()));
            const HandState won = local.table.match.Hand().Capture();

            Watched room;
            const auto show = [&](const HandState& hand, MatchPhase phase, int handsPlayed, bool newTable) {
                room.table.match.ShowRemote(ShortMatch(), phase, handsPlayed, kSeat0, {3000, 1000, 2000, 2000}, HandModel::ForDisplay(hand));
                room.table.session.ShowRemote(PersonAt(kSeat0), UniformLevels(kDefaultLevel), SeatNames{}, kSeat0, kNoSeat, newTable);
            };
            show(playing, MatchPhase::InHand, 0, true);
            EXPECT_TRUE(room.Look().newTable);
            show(won, MatchPhase::InHand, 0, false);
            EXPECT_EQ(room.Look().events, Events{WinOf(kSeat0)});

            show(won, MatchPhase::InHand, 0, true);
            const TableEventBatch& joined = room.Look();
            EXPECT_TRUE(joined.newTable);
            EXPECT_TRUE(joined.events.empty());

            show(won, MatchPhase::Finished, 1, false);
            const TableEventBatch& over = room.Look();
            EXPECT_TRUE(over.newTable);
            EXPECT_EQ(over.events, Events{MatchWonBy(kSeat0)});
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
