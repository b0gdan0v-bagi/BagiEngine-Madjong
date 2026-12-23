#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineTable.h>
#include <Rooms/RoomProtocol.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/MahjongRoomsJudge.h>
#include <tests/RiichiTestSupport.h>

/** The view of a room under `riichi`: what the server writes, `ReadOnlineView` reads and the judge allows. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint64_t kSeed = 11;
        constexpr int kStartScore = 25000;
        constexpr int kHonba = 2;
        constexpr int kStakes = 1;
        constexpr int kWestRound = 8;

        /// East holds four 1m and waits on the 5p once it has made the kong, South waits on the east wind, West waits on the 5p too,
        /// North holds the red five and two plain ones. East draws a 9s, South the plain 5p.
        FixedWallSpec KongSpec() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "1m 1m 1m 1m Rd Rd Rd 4p 6p 1s 2s 3s Nw";
            spec.hands[kSeat1] = "2m 3m 4m 6m 7m 8m 2s 3s 4s 6s 7s 8s Ew";
            spec.hands[kSeat2] = "Wd Wd Wd 4p 6p 2m 3m 4m 4s 5s 6s 9p 9p";
            spec.hands[kSeat3] = "0p 5p 5p 2m 4m 7m 1s 4s 7s Ew Sw Ww Gd";
            spec.live = "9s 5p 6m";
            spec.loose = "Nw";
            spec.dora = "7p 8m";
            spec.ura = "3m 3p";
            return spec;
        }

        /// East, South and West wait, North does not; the live wall ends after the draws of East and South.
        FixedWallSpec LastTilesSpec(const char* live) {
            FixedWallSpec spec = KongSpec();
            spec.hands[kSeat0] = "1m 1m 1m Rd Rd Rd 4p 6p 1s 2s 3s Nw Nw";
            spec.live = live;
            spec.liveAfterDeal = 2;
            return spec;
        }

        /// A room whose match is `spec` under riichi, after `handsPlayed` counted hands.
        MahjongSeatedGame RiichiRoom(const FixedWallSpec& spec, int handsPlayed = 0) {
            MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
            FixedStart start = MakeSamplePosition(kSeat0, handsPlayed, spec);
            start.scores = {kStartScore, kStartScore, kStartScore, kStartScore};
            start.honba = kHonba;
            start.tableStakes = kStakes;
            const auto started = game.GetMatch().Start(RiichiSettings(), kSeed, start);
            EXPECT_TRUE(started.has_value());
            game.AnnounceChange();
            return game;
        }

        void Perform(MahjongSeatedGame& game, int seat, const HandAction& action) {
            const auto done = PerformSeatText(game, seat, ActionText(action));
            ASSERT_TRUE(done.has_value()) << "seat " << seat << ": " << (done ? "" : done.error().message.c_str());
        }

        void Discard(MahjongSeatedGame& game, const char* tile, bool declares = false) {
            Perform(game, game.GetMatch().Hand().CurrentSeat(), HandAction::MakeDiscard(T(tile), declares));
        }

        void PassRest(MahjongSeatedGame& game) {
            while (game.GetMatch().Hand().GetPhase() == Phase::Claim) {
                Perform(game, game.GetMatch().Hand().PendingClaimSeats().front(), HandAction::MakePass());
            }
        }

        std::expected<void, OnlineViewError> Read(StringView view, StringView actions, OnlineTable& table) {
            const ParsedDoc viewDoc(view);
            const ParsedDoc actionsDoc(actions);
            return ReadOnlineView(viewDoc, actionsDoc, table);
        }

        OnlineTable TableOf(const MahjongSeatedGame& game, int seat) {
            OnlineTable table;
            const auto read = Read(ViewTextOf(game, seat), ActionsTextOf(game, seat), table);
            EXPECT_TRUE(read.has_value()) << (read ? "" : String(read.error().text.c_str()).c_str());
            return table;
        }

        /// The judge finds nothing in what `seat` is sent.
        void ExpectJudged(const MahjongSeatedGame& game, int seat) {
            const std::expected<UniquePtr<SeatedView>, ControlError> view = game.GetSeatView(seat);
            const std::expected<UniquePtr<SeatedActions>, ControlError> actions = game.GetSeatActions(seat);
            ASSERT_TRUE(view.has_value() && actions.has_value());
            const Vector<String> offences = JudgeRoomMessage(MakeViewMessage("ABCDE", seat, game.GetStateVersion(), game.IsFinished(), **view, **actions), seat);
            EXPECT_TRUE(offences.empty()) << (offences.empty() ? "" : offences.front().c_str());
        }

        template <typename TList>
        Vector<Tile> Listed(const TList& tiles) {
            return Vector<Tile>(tiles.begin(), tiles.end());
        }

        void ExpectSameMeld(const Meld& read, const Meld& want, const String& where) {
            EXPECT_EQ(read.kind, want.kind) << where;
            EXPECT_EQ(read.concealed, want.concealed) << where;
            EXPECT_EQ(read.first, want.first) << where;
            EXPECT_EQ(read.red, want.red) << where;
            if (!want.concealed) {
                EXPECT_EQ(read.claimed, want.claimed) << where;
            }
        }

        /// Everything the rules of riichi add to the table of every seat against the model of the server.
        void ExpectReadsTheModel(const MahjongSeatedGame& game) {
            const HandModel& hand = game.GetMatch().Hand();
            const bool playing = PhaseOfMatch(game.GetMatch()) == SessionPhase::Playing;
            for (int seat = 0; seat < kSeatCount; ++seat) {
                SCOPED_TRACE(Format("seat {}", seat).c_str());
                ExpectJudged(game, seat);
                const OnlineTable table = TableOf(game, seat);
                EXPECT_EQ(Listed(table.doraIndicators), Listed(hand.OpenDoraIndicators()));
                EXPECT_EQ(table.honba, hand.Honba());
                EXPECT_EQ(table.tableStakes, hand.TableStakes());
                EXPECT_EQ(table.handsPlayed, game.GetMatch().HandsPlayed());
                EXPECT_EQ(table.roundWind, hand.RoundWind());
                EXPECT_EQ(table.furiten, playing && IsFuriten(hand.GetHand(seat), false, hand.DrawnTile(seat)));
                for (Seat other = 0; other < kSeatCount; ++other) {
                    const OnlineSeat& shown = table.seats[static_cast<size_t>(other)];
                    const Vector<Meld>& melds = hand.GetHand(other).melds;
                    EXPECT_EQ(shown.calling, hand.GetHand(other).callingDeclared);
                    size_t open = 0;
                    size_t kongs = 0;
                    for (const Meld& meld : melds) {
                        if (meld.concealed) {
                            ASSERT_LT(kongs, shown.shownKongs.size());
                            ExpectSameMeld(shown.shownKongs[kongs++], meld, Format("seats[{}].shownKongs", other));
                        }
                        if (!meld.concealed || other == seat) {
                            ASSERT_LT(open, shown.melds.size());
                            ExpectSameMeld(shown.melds[open++], meld, Format("seats[{}].melds", other));
                        }
                    }
                    EXPECT_EQ(shown.melds.size(), open);
                    EXPECT_EQ(shown.shownKongs.size(), kongs);
                }
                ASSERT_EQ(table.result.has_value(), !playing);
                if (playing) {
                    continue;
                }
                const OnlineResult& result = *table.result;
                const HandSettlement settlement = SettleHand(hand);
                EXPECT_EQ(result.kind, settlement.kind);
                EXPECT_EQ(result.winner, settlement.winner);
                EXPECT_EQ(result.alsoWon, settlement.alsoWon);
                EXPECT_EQ(result.draw, settlement.draw);
                EXPECT_EQ(result.waiting, settlement.waiting);
                EXPECT_EQ(result.nagashi, settlement.nagashi);
                EXPECT_EQ(result.stakesLeft, settlement.stakesLeft);
                EXPECT_EQ(result.scores, settlement.scores);
                EXPECT_EQ(result.deltas, settlement.deltas);
                EXPECT_EQ(Listed(result.uraIndicators), Listed(RevealedUraIndicators(hand)));
                for (Seat winner = 0; winner < kSeatCount; ++winner) {
                    const bool wins = winner == settlement.winner || settlement.alsoWon[winner];
                    const ScoreBreakdown& read = result.breakdowns[static_cast<size_t>(winner)];
                    const ScoreBreakdown want = wins ? settlement.breakdowns[static_cast<size_t>(winner)] : ScoreBreakdown{};
                    EXPECT_EQ(read.lines.size(), want.lines.size()) << winner;
                    EXPECT_EQ(read.doubles, want.doubles) << winner;
                    EXPECT_EQ(read.score, want.score) << winner;
                }
            }
        }

        /// East declares its kong; the discard after it declares when asked. Then South draws the 5p.
        void KongThenSouthDraws(MahjongSeatedGame& game, bool declares) {
            Perform(game, kSeat0, HandAction::MakeConcealedKong(T("1m")));
            Discard(game, "9s", declares);
            PassRest(game);
        }

        /// North takes South's 5p with its red one, East and West having passed.
        MahjongSeatedGame PlayedHand(int handsPlayed = 0) {
            MahjongSeatedGame game = RiichiRoom(KongSpec(), handsPlayed);
            KongThenSouthDraws(game, false);
            Discard(game, "5p");
            Perform(game, kSeat0, HandAction::MakePass());
            Perform(game, kSeat2, HandAction::MakePass());
            Perform(game, kSeat3, HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true));
            return game;
        }

        /// East and West take the 5p South declares with.
        MahjongSeatedGame TwoWinners() {
            MahjongSeatedGame game = RiichiRoom(KongSpec());
            KongThenSouthDraws(game, true);
            Discard(game, "5p", true);
            Perform(game, kSeat0, HandAction::MakeClaim(ClaimKind::Mahjong));
            Perform(game, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong));
            PassRest(game);
            return game;
        }

        MahjongSeatedGame DrawnAtTheWall(const char* live, const char* east, const char* south) {
            MahjongSeatedGame game = RiichiRoom(LastTilesSpec(live));
            Discard(game, east);
            PassRest(game);
            Discard(game, south);
            PassRest(game);
            return game;
        }

        MahjongSeatedGame NineTerminals() {
            FixedWallSpec spec = KongSpec();
            spec.hands[kSeat0] = "1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 6p";
            spec.live = "3p";
            MahjongSeatedGame game = RiichiRoom(spec);
            Perform(game, kSeat0, HandAction::MakeAbortDraw());
            return game;
        }

    }  // namespace

    TEST(MahjongOnlineTableRiichiTest, AHandInPlayReadsTheRedFiveTheShownKongAndWhatLiesOnTheTable) {
        MahjongSeatedGame game = RiichiRoom(KongSpec());
        KongThenSouthDraws(game, false);
        Discard(game, "5p");
        const OnlineTable asked = TableOf(game, kSeat3);
        EXPECT_TRUE(eastl::any_of(asked.actions.begin(), asked.actions.end(), [](const ControlAction& action) { return action.hand.takesRed; }));
        ExpectReadsTheModel(game);

        game = PlayedHand();
        const OnlineTable table = TableOf(game, kSeat1);
        ASSERT_EQ(table.seats[kSeat3].melds.size(), 1u);
        const Meld& pung = table.seats[kSeat3].melds.front();
        EXPECT_TRUE(pung.red);
        EXPECT_EQ(pung.first, T("5p"));
        EXPECT_EQ(table.doraIndicators.size(), 2u);
        EXPECT_EQ(table.seats[kSeat0].shownKongs.size(), 1u);
        // East and West let the 5p go by; South, who gave it, waits on another tile.
        EXPECT_TRUE(TableOf(game, kSeat0).furiten);
        EXPECT_TRUE(TableOf(game, kSeat2).furiten);
        EXPECT_FALSE(table.furiten);
        ExpectReadsTheModel(game);
    }

    TEST(MahjongOnlineTableRiichiTest, AChowThatStartsAtTheRedFiveReadsAsThePlainOneAndItsRedMark) {
        MahjongSeatedGame game = RiichiRoom(KongSpec());
        String view = ViewTextOf(game, 1);
        view = JsonWith(view, "/seats/1/melds", R"([{"claimed":"6p","concealed":false,"from":0,"fromDiscard":true,"kind":"chow","tiles":["0p","6p","7p"]}])");
        OnlineTable table;
        ASSERT_TRUE(Read(view, "[]", table).has_value());
        ASSERT_EQ(table.seats[kSeat1].melds.size(), 1u);
        EXPECT_EQ(table.seats[kSeat1].melds.front().first, T("5p"));
        EXPECT_TRUE(table.seats[kSeat1].melds.front().red);
    }

    TEST(MahjongOnlineTableRiichiTest, TwoWinnersReadWithTheirLinesTheUraAndTheStakeThatNeverStood) {
        const MahjongSeatedGame game = TwoWinners();
        ASSERT_EQ(PhaseOfMatch(game.GetMatch()), SessionPhase::HandOver);
        const OnlineTable table = TableOf(game, kSeat3);
        ASSERT_TRUE(table.result.has_value());
        EXPECT_EQ(table.result->winner, kSeat2);
        EXPECT_EQ(table.result->alsoWon, (Array<bool, kSeatCount>{true, false, false, false}));
        EXPECT_EQ(table.result->voidedStake, kSeat1);
        EXPECT_EQ(table.result->uraIndicators.size(), 2u);
        EXPECT_FALSE(table.result->breakdowns[kSeat0].lines.empty());
        EXPECT_FALSE(table.result->breakdowns[kSeat2].lines.empty());
        ExpectReadsTheModel(game);
    }

    TEST(MahjongOnlineTableRiichiTest, TheDrawsReadTheirKindAndWhoWaitsOrHoldsNagashi) {
        const MahjongSeatedGame tenpai = DrawnAtTheWall("3p 6m", "3p", "6m");
        const MahjongSeatedGame nagashi = DrawnAtTheWall("9s 9m", "9s", "9m");
        const MahjongSeatedGame aborted = NineTerminals();
        for (const MahjongSeatedGame* game : {&tenpai, &nagashi, &aborted}) {
            ASSERT_EQ(PhaseOfMatch(game->GetMatch()), SessionPhase::HandOver);
            ExpectReadsTheModel(*game);
        }
        EXPECT_EQ(TableOf(tenpai, 0).result->waiting, (Array<bool, kSeatCount>{true, true, true, false}));
        EXPECT_EQ(TableOf(tenpai, 0).result->stakesLeft, kStakes);
        EXPECT_EQ(TableOf(nagashi, 0).result->nagashi, (Array<bool, kSeatCount>{true, true, false, false}));
        EXPECT_EQ(TableOf(aborted, 0).result->draw, DrawnKind::NineTerminals);
    }

    TEST(MahjongOnlineTableRiichiTest, AWestRoundHandReadsPastTheLengthOfTheMatchAndNoFurther) {
        const MahjongSeatedGame game = PlayedHand(kWestRound);
        ASSERT_EQ(game.GetMatch().Hand().RoundWind(), Wind::West);
        ExpectReadsTheModel(game);

        const String view = ViewTextOf(game, 0);
        const int most = MaxHandsPlayed(game.GetMatch().GetSettings());
        OnlineTable table;
        EXPECT_TRUE(Read(JsonWith(view, "/handsPlayed", Format("{}", most)), "[]", table).has_value());
        EXPECT_FALSE(Read(JsonWith(view, "/handsPlayed", Format("{}", most + 1)), "[]", table).has_value());
        // the lengths of riichi are 8 and 4 hands
        EXPECT_TRUE(Read(JsonWith(JsonWith(view, "/handsTotal", "4"), "/handsPlayed", "1"), "[]", table).has_value());
        EXPECT_FALSE(Read(JsonWith(view, "/handsTotal", "16"), "[]", table).has_value());
    }

    TEST(MahjongOnlineTableRiichiTest, TheViewOfAPlayingHandDoesNotMoveWithWhatTheSeatCannotSee) {
        FixedWallSpec other = KongSpec();
        // West no longer waits, so nothing records that it let the 5p go by; the closed indicator, the ura and the wall differ too.
        other.hands[kSeat2] = "Wd Wd Wd 4p 8p 2m 3m 4m 4s 5s 6s 9p 9p";
        other.live = "9s 5p 3p";
        other.dora = "7p 2p";
        other.ura = "8s 9m";
        MahjongSeatedGame first = RiichiRoom(KongSpec());
        MahjongSeatedGame second = RiichiRoom(other);
        for (MahjongSeatedGame* game : {&first, &second}) {
            Discard(*game, "9s");
            PassRest(*game);
            Discard(*game, "5p");
        }
        for (const int seat : {0, 1, 3}) {
            EXPECT_EQ(ViewTextOf(first, seat), ViewTextOf(second, seat)) << "claim window, seat " << seat;
        }
        PassRest(first);
        PassRest(second);
        EXPECT_TRUE(TableOf(first, 2).furiten);
        EXPECT_FALSE(TableOf(second, 2).furiten);
        // the version counts the passes of the window, and West had one only where it could claim
        for (const int seat : {0, 1, 3}) {
            EXPECT_EQ(JsonWithout(ViewTextOf(first, seat), "/version"), JsonWithout(ViewTextOf(second, seat), "/version")) << "seat " << seat;
        }
    }

    TEST(MahjongOnlineTableRiichiTest, AViewThatLacksAKeyOfItsRulesIsRefusedAndKeepsTheLastTable) {
        const MahjongSeatedGame playing = PlayedHand();
        const MahjongSeatedGame over = TwoWinners();
        const String playingView = ViewTextOf(playing, 0);
        const String overView = ViewTextOf(over, 0);

        const auto refused = [](const String& good, const String& bad, const String& key) {
            SCOPED_TRACE(key.c_str());
            OnlineTable table;
            ASSERT_TRUE(Read(good, "[]", table).has_value());
            const uint64_t version = table.version;
            const auto read = Read(bad, "[]", table);
            ASSERT_FALSE(read.has_value());
            EXPECT_EQ(read.error().kind, OnlineViewErrorKind::Malformed);
            EXPECT_NE(String(read.error().text.c_str()).find(key), String::npos) << read.error().text.c_str();
            EXPECT_EQ(table.version, version);
        };
        for (const char* path : {"doraIndicators", "honba", "tableStakes", "furiten", "seats/0/shownKongs"}) {
            refused(playingView, JsonWithout(playingView, Format("/{}", path)), String(path == StringView("seats/0/shownKongs") ? "seats[0].shownKongs" : path));
        }
        for (const char* key : {"alsoWon", "draw", "waiting", "nagashi", "stakesLeft"}) {
            refused(overView, JsonWithout(overView, Format("/result/{}", key)), Format("result.{}", key));
        }
        refused(overView, JsonWith(overView, "/result/alsoWon", "[2]"), "result.alsoWon");
        refused(overView, JsonWith(overView, "/result/alsoWon", "[0,0]"), "result.alsoWon");
        refused(overView, JsonWith(overView, "/seats/0/shownKongs", "[]"), "shownKongs");
        refused(playingView, JsonWith(playingView, "/doraIndicators", R"(["1p","2p","3p","4p","5p","6p"])"), "doraIndicators");

        // no declared winner brings no ura, no voided declaration no seat
        OnlineTable table;
        EXPECT_TRUE(Read(JsonWithout(JsonWithout(overView, "/result/uraIndicators"), "/result/voidedStake"), "[]", table).has_value());
        EXPECT_EQ(table.result->voidedStake, kNoSeat);
        EXPECT_TRUE(table.result->uraIndicators.empty());
    }

    TEST(MahjongOnlineTableRiichiTest, AClassicViewHasNoneOfTheKeysOfOtherRules) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        const auto expectNone = [](const String& view) {
            for (const char* key : {"\"furiten\"", "\"doraIndicators\"", "\"honba\"", "\"tableStakes\"", "\"shownKongs\"", "\"alsoWon\"", "\"draw\"", "\"waiting\"", "\"nagashi\"", "\"stakesLeft\"",
                                    "\"voidedStake\"", "\"uraIndicators\""}) {
                EXPECT_EQ(view.find(key), String::npos) << key;
            }
        };
        expectNone(ViewTextOf(game, 0));
        ASSERT_TRUE(PlayToHandOver(game));
        expectNone(ViewTextOf(game, 0));
    }

}  // namespace BECore::Mahjong::Tests
