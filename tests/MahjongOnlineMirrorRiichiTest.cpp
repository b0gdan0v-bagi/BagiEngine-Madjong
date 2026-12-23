#include <Common/Printers.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Online/OnlineMirror.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/ScoreText.h>
#include <gtest/gtest.h>
#include <tests/MahjongOnlineRiichiSupport.h>
#include <tests/StringsTestSupport.h>

/** The display copy of a room's riichi table against the hand the server plays. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;
    using namespace RiichiRooms;

    namespace {

        /// One seat's display pair, fed as `MahjongGame::SyncOnlineTable` feeds it.
        struct SeatCopy {
            MoveTracker tracker;
            Match match;
            TableSession session{match};
            TableKey key;
            OnlineTable table;

            void Sync(const MahjongSeatedGame& game, int seat) {
                OnlineLobby lobby;
                lobby.phase = RoomPhase::Playing;
                for (OnlineLobbySeat& entry : lobby.seats) {
                    entry.kind = BECore::SeatKind::Human;
                }
                table = TableOf(game, seat);
                DisplayState state = MakeDisplayState(table, lobby);
                state.hand.moves = tracker.Follow(table);
                const TableKey now = KeyOf(table);
                const bool newTable = IsAnotherTable(key, now);
                key = now;
                ShowOnlineTable(match, session, state, newTable);
            }

            [[nodiscard]] const HandModel& Hand() const {
                return match.Hand();
            }
        };

        using Copies = Array<SeatCopy, kSeatCount>;

        void SyncAll(const MahjongSeatedGame& game, Copies& copies) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                copies[static_cast<size_t>(seat)].Sync(game, seat);
            }
        }

        template <typename TList>
        Vector<Tile> Listed(const TList& tiles) {
            return Vector<Tile>(tiles.begin(), tiles.end());
        }

        void ExpectSameMelds(const Vector<Meld>& shown, const Vector<Meld>& want, const String& where) {
            ASSERT_EQ(shown.size(), want.size()) << where;
            for (size_t index = 0; index < want.size(); ++index) {
                EXPECT_EQ(shown[index].kind, want[index].kind) << where;
                EXPECT_EQ(shown[index].concealed, want[index].concealed) << where;
                EXPECT_EQ(shown[index].first, want[index].first) << where;
                EXPECT_EQ(shown[index].red, want[index].red) << where;
            }
        }

        /// The server keeps a seat's melds as they were made, the copy of another seat has the concealed ones last.
        Vector<Meld> AsShown(const Vector<Meld>& melds, bool own) {
            if (own) {
                return melds;
            }
            Vector<Meld> shown;
            for (const bool concealed : {false, true}) {
                for (const Meld& meld : melds) {
                    if (meld.concealed == concealed) {
                        shown.push_back(meld);
                    }
                }
            }
            return shown;
        }

        /// What the rules of riichi put on the table, and what the viewer's marks and hints read, on every seat's copy.
        void ExpectCopiesTheTable(const MahjongSeatedGame& game, const Copies& copies) {
            const HandModel& want = game.GetMatch().Hand();
            const bool anySuits = want.GetSettings().rules.sevenPairsAnySuits;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                SCOPED_TRACE(Format("seat {}, version {}", seat, game.GetStateVersion()).c_str());
                const SeatCopy& copy = copies[static_cast<size_t>(seat)];
                const HandModel& hand = copy.Hand();
                EXPECT_EQ(hand.GetWall().LiveCount(), want.GetWall().LiveCount());
                EXPECT_EQ(hand.GetWall().LooseCount(), want.GetWall().LooseCount());
                EXPECT_EQ(hand.GetWall().Remaining(), want.GetWall().Remaining());
                EXPECT_EQ(Listed(hand.OpenDoraIndicators()), Listed(want.OpenDoraIndicators()));
                EXPECT_EQ(hand.Honba(), want.Honba());
                EXPECT_EQ(hand.TableStakes(), want.TableStakes());
                EXPECT_EQ(hand.ShortOfStake(), want.ShortOfStake());

                const bool furiten = IsFuriten(want.GetHand(seat), anySuits, want.DrawnTile(seat));
                if (want.GetPhase() != Phase::Finished) {
                    EXPECT_EQ(IsFuriten(hand.GetHand(seat), anySuits, hand.DrawnTile(seat)), furiten);
                    EXPECT_EQ(ShowsFuriten(copy.session, hand), furiten);
                }

                const TableView shownView = MakeTableView(hand, seat);
                const TableView wantView = MakeTableView(want, seat);
                EXPECT_EQ(shownView.visible, wantView.visible);
                EXPECT_EQ(shownView.redVisible, wantView.redVisible);
                for (Seat other = 0; other < kSeatCount; ++other) {
                    const PublicSeat& shownSeat = shownView.seats[static_cast<size_t>(other)];
                    const PublicSeat& wantSeat = wantView.seats[static_cast<size_t>(other)];
                    const String where = Format("seats[{}]", other);
                    EXPECT_EQ(HasRiichiStick(hand, other), HasRiichiStick(want, other)) << where;
                    // The safe tiles and the order of the melds are what a hand in play is read by.
                    if (want.GetPhase() != Phase::Finished) {
                        EXPECT_EQ(shownSeat.discardedKinds, wantSeat.discardedKinds) << where;
                        EXPECT_EQ(shownSeat.passedKinds, wantSeat.passedKinds) << where;
                        ExpectSameMelds(hand.GetHand(other).melds, AsShown(want.GetHand(other).melds, other == seat), where);
                    }
                }
            }
        }

        void ExpectSameScoreTable(const ScoreTable& shown, const ScoreTable& want) {
            EXPECT_EQ(shown.headline, want.headline);
            EXPECT_EQ(shown.summary, want.summary);
            EXPECT_EQ(shown.winner, want.winner);
            EXPECT_EQ(Listed(shown.winningTiles), Listed(want.winningTiles));
            EXPECT_EQ(shown.lines, want.lines);
            for (size_t seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(shown.rows[seat].hand, want.rows[seat].hand) << seat;
                EXPECT_EQ(shown.rows[seat].change, want.rows[seat].change) << seat;
                EXPECT_EQ(shown.rows[seat].total, want.rows[seat].total) << seat;
            }
        }

        /// Every page of the screen after the hand, as the room's HUD makes it and as the server's own table would.
        void ExpectSameEndScreen(const MahjongSeatedGame& game, const SeatCopy& copy) {
            const Match& real = game.GetMatch();
            const HandModel& want = real.Hand();
            const HandModel& hand = copy.Hand();
            ASSERT_TRUE(hand.Result().has_value());
            ASSERT_TRUE(want.Result().has_value());
            EXPECT_EQ(hand.Result()->alsoWon, want.Result()->alsoWon);
            EXPECT_EQ(hand.Result()->draw, want.Result()->draw);
            EXPECT_EQ(Listed(RevealedUraIndicators(hand)), Listed(RevealedUraIndicators(want)));

            const HandSettlement truth = SettleHand(want);
            const HandSettlement shown = SettlementOf(copy.table);
            EXPECT_EQ(copy.match.EndsMatch(shown), real.EndsMatch(truth));
            FixedVector<Seat, kSeatCount> pages = WinnersOf(truth);
            EXPECT_EQ(Listed(WinnersOf(shown)), Listed(pages));
            if (pages.empty()) {
                pages.push_back(kNoSeat);
            }
            for (const Seat page : pages) {
                SCOPED_TRACE(Format("page of seat {}", page).c_str());
                const PlayerHand* shownHand = IsSeat(page) ? &hand.GetHand(page) : nullptr;
                const PlayerHand* wantHand = IsSeat(page) ? &want.GetHand(page) : nullptr;
                const ScoreTable shownTable = FormatScoreTable(ShippedWords(), shown, *hand.Result(), copy.match.ScoresOnceSettled(shown), copy.session, shownHand, copy.match.GetSettings(), page);
                const ScoreTable wantTable = FormatScoreTable(ShippedWords(), truth, *want.Result(), real.ScoresOnceSettled(truth), copy.session, wantHand, real.GetSettings(), page);
                ExpectSameScoreTable(shownTable, wantTable);
            }
        }

    }  // namespace

    TEST(MahjongOnlineMirrorRiichiTest, TheCopyFollowsADeclaredHandWithItsKongFuritenAndSafeTiles) {
        // South cannot pay the stake of a declaration.
        MahjongSeatedGame game = RiichiRoom(KongSpec(), 0, {kStartScore, 500, kStartScore, kStartScore});
        Copies copies;
        const auto step = [&] {
            SyncAll(game, copies);
            ExpectCopiesTheTable(game, copies);
        };
        step();
        Perform(game, kSeat0, HandAction::MakeConcealedKong(T("1m")));
        step();
        const Vector<HandMove>& moves = copies[kSeat1].Hand().Moves();
        ASSERT_FALSE(moves.empty());
        EXPECT_EQ(ShownKongTile(copies[kSeat1].Hand(), moves.back()), T("1m"));
        Discard(game, "9s", true);
        step();
        PassRest(game);
        step();
        Discard(game, "5p");
        step();
        for (const Seat seat : {kSeat0, kSeat2}) {
            Perform(game, seat, HandAction::MakePass());
            step();
        }
        Perform(game, kSeat3, HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true));
        step();
        Discard(game, "2m");
        step();
        PassRest(game);
        step();

        // East declared and let the 5p go by, so it is in furiten on its own turn as well.
        ASSERT_EQ(game.GetMatch().Hand().CurrentSeat(), kSeat0);
        ASSERT_EQ(game.GetMatch().Hand().GetPhase(), Phase::Discard);
        EXPECT_TRUE(ShowsFuriten(copies[kSeat0].session, copies[kSeat0].Hand()));
        EXPECT_FALSE(ShowsFuriten(copies[kSeat1].session, copies[kSeat1].Hand()));
        EXPECT_TRUE(copies[kSeat2].Hand().ShortOfStake()[kSeat1]);
        EXPECT_GT(MakeTableView(copies[kSeat2].Hand(), kSeat2).seats[kSeat0].passedKinds[T("5p").Id()], 0);
    }

    TEST(MahjongOnlineMirrorRiichiTest, TheEndScreensOfARoomReadAsTheServers) {
        const MahjongSeatedGame twoWinners = TwoWinners();
        const MahjongSeatedGame tenpai = DrawnAtTheWall("3p 6m", "3p", "6m");
        const MahjongSeatedGame nagashi = DrawnAtTheWall("9s 9m", "9s", "9m");
        const MahjongSeatedGame aborted = NineTerminals();
        for (const MahjongSeatedGame* game : {&twoWinners, &tenpai, &nagashi, &aborted}) {
            ASSERT_EQ(PhaseOfMatch(game->GetMatch()), SessionPhase::HandOver);
            Copies copies;
            SyncAll(*game, copies);
            ExpectCopiesTheTable(*game, copies);
            for (const SeatCopy& copy : copies) {
                ExpectSameEndScreen(*game, copy);
            }
        }
        // South declared with the tile both winners took, so it keeps its stake.
        Copies copies;
        SyncAll(twoWinners, copies);
        EXPECT_FALSE(HasRiichiStick(copies[kSeat3].Hand(), kSeat1));
        EXPECT_TRUE(copies[kSeat3].Hand().GetHand(kSeat1).callingDeclared);
    }

    TEST(MahjongOnlineMirrorRiichiTest, AMatchThatEndsOnAWaitingDealerKeepsItsEast) {
        constexpr int kLastHand = 7;
        MahjongSeatedGame game = RiichiRoom(LastTilesSpec("3p 6m"), kLastHand, {40000, 20000, 20000, 20000});
        Discard(game, "3p");
        PassRest(game);
        Discard(game, "6m");
        PassRest(game);
        Copies copies;
        SyncAll(game, copies);
        for (int ready = 0; ready < kSeatCount; ++ready) {
            ASSERT_TRUE(StepOnce(game));
        }
        ASSERT_EQ(game.GetMatch().GetPhase(), MatchPhase::Finished);
        SyncAll(game, copies);
        for (const SeatCopy& copy : copies) {
            EXPECT_EQ(copy.match.GetPhase(), MatchPhase::Finished);
            EXPECT_EQ(copy.match.East(), game.GetMatch().East());
            EXPECT_EQ(copy.match.Standings(), game.GetMatch().Standings());
            EXPECT_EQ(copy.session.StartCount(), 1u);
        }
    }

    TEST(MahjongOnlineMirrorRiichiTest, ARepeatedDealersNextHandIsAnotherTableEvenWhenSeenLate) {
        OnlineTable table = TableOf(RiichiRoom(KongSpec()), 0);
        const TableKey before = KeyOf(table);
        // Everything but honba may match: the count and East stand, and a late view has no more tiles in the wall.
        ++table.honba;
        table.version += 40;
        EXPECT_TRUE(IsAnotherTable(before, KeyOf(table)));
    }

}  // namespace BECore::Mahjong::Tests
