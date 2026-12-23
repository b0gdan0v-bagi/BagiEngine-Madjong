#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The screen after a hand under a table in han: what a win reads as, a drawn hand and the totals of the last hand. East is seat 0.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Riichi with pinfu and all simples on a two-sided wait at 2p; with no declaration the same tiles are a han short.
        constexpr const char* kPinfu = "2p 3p 4p 5p 6p 7p 3s 4s 5s 6m 7m 8m 4s 4s";
        /// A concealed pung of simples, so a self-draw of it has 30 fu.
        constexpr const char* kSimplePung = "2p 2p 2p 5p 6p 7p 3s 4s 5s 6m 7m 8m 4s 4s";
        constexpr const char* kSevenPairs = "1p 1p 4p 4p 7p 7p 2s 2s 5s 5s 8s 8s 9m 9m";

        ScoreInput Declared(const char* concealed, const char* winningTile, WinSource source, Seat winner) {
            ScoreInput input = MakeWinnerInput(concealed, winningTile, source, {}, static_cast<Wind>(winner));
            input.hand.callingDeclared = true;
            return UnderRiichi(input);
        }

        /// The screen of a win of `winner` with `breakdown`, on a discard of the next seat or by its own draw.
        ScoreTable Screen(const UIStrings& strings, const ScoreBreakdown& breakdown, Tile tile, WinSource source, Seat winner) {
            HandSettlement settlement;
            settlement.kind = ResultKind::Win;
            settlement.winner = winner;
            settlement.breakdowns[winner] = breakdown;
            settlement.scores[winner] = breakdown.score;
            HandResult result{ResultKind::Win, winner, tile};
            result.source = source;
            result.from = source == WinSource::SelfDraw ? winner : NextSeat(winner);
            settlement.deltas = Settle(settlement.scores, {.winner = winner, .east = kSeat0, .from = result.from, .source = source}, RiichiPreset().rules);
            return FormatScoreTable(strings, settlement, result, SeatScores{}, kAllComputers, nullptr, RiichiSettings());
        }

        ScoreTable Scored(const char* concealed, const char* winningTile, WinSource source, Seat winner) {
            return Screen(ShippedWords(), ScoreSeat(Declared(concealed, winningTile, source, winner)), T(winningTile), source, winner);
        }

        /// A win on a discard of a seat that is not East with this many fu and han, scored by the totals of the table.
        String Summary(const UIStrings& strings, int fu, int han) {
            ScoreBreakdown breakdown;
            breakdown.won = true;
            breakdown.points = fu;
            breakdown.doubles = han;
            breakdown.score = TotalsOf(fu, han, RiichiPreset().rules.limit, RiichiPreset().rules).score;
            return Screen(strings, breakdown, T("5p"), WinSource::Discard, kSeat1).summary;
        }

        /// The same for a hand that is `times` yakuman.
        String YakumanSummary(int times) {
            ScoreBreakdown breakdown;
            breakdown.won = true;
            breakdown.limitHand = ScoreKind::ThirteenOrphans;
            breakdown.score = times * LimitTiersOf(RiichiPreset().rules, RiichiPreset().rules.limit).back().base;
            return Screen(ShippedWords(), breakdown, T("5p"), WinSource::Discard, kSeat1).summary;
        }

        HandSettlement Drawn(DrawnKind draw, const Array<bool, kSeatCount>& waiting, const SeatScores& deltas) {
            HandSettlement settlement;
            settlement.kind = ResultKind::Drawn;
            settlement.draw = draw;
            settlement.waiting = waiting;
            settlement.deltas = deltas;
            return settlement;
        }

        ScoreTable DrawnScreen(const HandSettlement& settlement, const UIStrings& strings = ShippedWords()) {
            return FormatScoreTable(strings, settlement, HandResult{}, SeatScores{}, kAllComputers, nullptr, RiichiSettings());
        }

        /// The hand and change cells of the four rows, "hand/change" by seat.
        String Cells(const ScoreTable& table) {
            return Format("{}/{} {}/{} {}/{} {}/{}", table.rows[0].hand, table.rows[0].change, table.rows[1].hand, table.rows[1].change, table.rows[2].hand, table.rows[2].change, table.rows[3].hand,
                          table.rows[3].change);
        }

    }  // namespace

    TEST(ScoreTextRiichiTest, AWinSaysItsHanFuAndThePointsTheHandPays) {
        const ScoreTable ron = Scored(kPinfu, "2p", WinSource::Discard, kSeat1);
        EXPECT_STREQ(ron.summary.c_str(), "Winning tile 2 Dots: 3 han 30 fu, 3900 points");
        EXPECT_STREQ(Cells(ron).c_str(), "-/+0 3900/+3900 -/-3900 -/+0");
        EXPECT_STREQ(Scored(kPinfu, "2p", WinSource::Discard, kSeat0).summary.c_str(), "Winning tile 2 Dots: 3 han 30 fu, 5800 points");

        const ScoreTable selfDraw = Scored(kSimplePung, "8m", WinSource::SelfDraw, kSeat1);
        EXPECT_STREQ(selfDraw.summary.c_str(), "Winning tile 8 Characters: 3 han 30 fu, 4000 points");
        EXPECT_STREQ(Cells(selfDraw).c_str(), "-/-2000 4000/+4000 -/-1000 -/-1000");
        EXPECT_STREQ(Scored(kSimplePung, "8m", WinSource::SelfDraw, kSeat0).summary.c_str(), "Winning tile 8 Characters: 3 han 30 fu, 6000 points");

        EXPECT_STREQ(Scored(kSevenPairs, "9m", WinSource::Discard, kSeat1).summary.c_str(), "Winning tile 9 Characters: 3 han 25 fu, 3200 points") << "seven pairs keep 25 fu";
        EXPECT_STREQ(Summary(ShippedWords(), 26, 1).c_str(), "Winning tile 5 Dots: 1 han 30 fu, 1000 points") << "fu as the totals round them";
    }

    TEST(ScoreTextRiichiTest, SeveralWinnersShareTheHeadlineAndEachHasItsOwnPlate) {
        HandSettlement settlement;
        settlement.kind = ResultKind::Win;
        settlement.winner = kSeat2;
        settlement.alsoWon = {true, false, false, true};
        for (const Seat winner : {kSeat2, kSeat3, kSeat0}) {
            settlement.breakdowns[winner] = ScoreSeat(Declared(kPinfu, "2p", WinSource::Discard, winner));
            settlement.scores[winner] = settlement.breakdowns[winner].score;
        }
        const FixedVector<Seat, kSeatCount> winners = WinnersOf(settlement);
        EXPECT_EQ(Vector<Seat>(winners.begin(), winners.end()), (Vector<Seat>{kSeat2, kSeat3, kSeat0})) << "in turn order after the first";

        HandResult result{ResultKind::Win, kSeat2, T("2p"), WinSource::Discard, kSeat1};
        const auto screen = [&](Seat shown) { return FormatScoreTable(ShippedWords(), settlement, result, SeatScores{}, kAllComputers, nullptr, RiichiSettings(), shown); };
        const ScoreTable first = screen(kNoSeat);
        const auto name = [](Seat seat) { return SeatLabel(ShippedWords(), seat, kAllComputers); };
        EXPECT_EQ(first.headline, Format("{}, {}, {} win on the discard of {}", name(kSeat2), name(kSeat3), name(kSeat0), name(kSeat1)));
        EXPECT_EQ(first.winner, kSeat2);
        EXPECT_STREQ(first.summary.c_str(), "Winning tile 2 Dots: 3 han 30 fu, 3900 points");
        EXPECT_STREQ(first.rows[kSeat0].hand.c_str(), "5800");
        EXPECT_STREQ(first.rows[kSeat1].hand.c_str(), "-");

        const ScoreTable east = screen(kSeat0);
        EXPECT_EQ(east.winner, kSeat0);
        EXPECT_EQ(east.headline, first.headline);
        EXPECT_STREQ(east.summary.c_str(), "Winning tile 2 Dots: 3 han 30 fu, 5800 points");

        result.source = WinSource::RobbedKong;
        EXPECT_NE(screen(kNoSeat).headline.find(" win by robbing the kong of "), String::npos);
    }

    TEST(ScoreTextRiichiTest, FromTheFirstLimitUpItsNameStandsForTheFu) {
        const auto summary = [](int fu, int han) { return Summary(ShippedWords(), fu, han); };
        EXPECT_STREQ(summary(30, 4).c_str(), "Winning tile 5 Dots: 4 han 30 fu, 7700 points");
        EXPECT_STREQ(summary(40, 4).c_str(), "Winning tile 5 Dots: 4 han, Mangan, 8000 points") << "enough fu reach the first limit";
        EXPECT_STREQ(summary(30, 5).c_str(), "Winning tile 5 Dots: 5 han, Mangan, 8000 points");
        EXPECT_STREQ(summary(30, 6).c_str(), "Winning tile 5 Dots: 6 han, Haneman, 12000 points");
        EXPECT_STREQ(summary(30, 8).c_str(), "Winning tile 5 Dots: 8 han, Baiman, 16000 points");
        EXPECT_STREQ(summary(30, 11).c_str(), "Winning tile 5 Dots: 11 han, Sanbaiman, 24000 points");
        EXPECT_STREQ(summary(30, 13).c_str(), "Winning tile 5 Dots: 13 han, Yakuman, 32000 points");
        EXPECT_STREQ(YakumanSummary(1).c_str(), "Winning tile 5 Dots: Yakuman, 32000 points");
        EXPECT_STREQ(YakumanSummary(2).c_str(), "Winning tile 5 Dots: Yakuman x2, 64000 points");
        EXPECT_STREQ(Summary(ShippedWords("ru"_intern), 30, 6).c_str(), "Выигрышная кость Круги 5: 6 хан, Ханеман, 12000 очк.");
    }

    TEST(ScoreTextRiichiTest, ADrawnWallMarksWhoWaitsAndWhatItPaid) {
        const ScoreTable table = DrawnScreen(Drawn(DrawnKind::Exhaustive, {true, false, false, false}, {3000, -1000, -1000, -1000}));
        EXPECT_STREQ(table.headline.c_str(), "Drawn hand");
        EXPECT_STREQ(table.summary.c_str(), "Seats that do not wait pay those that do");
        EXPECT_STREQ(Cells(table).c_str(), "Waits/+3000 -/-1000 -/-1000 -/-1000");
        EXPECT_EQ(table.winner, kNoSeat);

        const ScoreTable all = DrawnScreen(Drawn(DrawnKind::Exhaustive, {true, true, true, true}, {}));
        EXPECT_STREQ(all.summary.c_str(), "No payments");
        EXPECT_STREQ(Cells(all).c_str(), "Waits/+0 Waits/+0 Waits/+0 Waits/+0");

        const ScoreTable nobody = DrawnScreen(Drawn(DrawnKind::Exhaustive, {}, {}));
        EXPECT_STREQ(nobody.summary.c_str(), "No payments");
        EXPECT_STREQ(Cells(nobody).c_str(), "-/- -/- -/- -/-");
    }

    TEST(ScoreTextRiichiTest, AnAbortiveDrawNamesItsKindAndDoesNotDenyABetThatMoved) {
        const Pair<DrawnKind, const char*> kinds[] = {
            {DrawnKind::NineTerminals, "Drawn hand: nine terminals"}, {DrawnKind::FourWinds, "Drawn hand: four winds"},    {DrawnKind::FourDeclarations, "Drawn hand: four riichi"},
            {DrawnKind::FourKongs, "Drawn hand: four kongs"},         {DrawnKind::ThreeWins, "Drawn hand: three winners"},
        };
        for (const auto& [kind, headline] : kinds) {
            const ScoreTable table = DrawnScreen(Drawn(kind, {}, {}));
            EXPECT_STREQ(table.headline.c_str(), headline);
            EXPECT_STREQ(table.summary.c_str(), "No payments") << headline;
            const String russian = DrawnScreen(Drawn(kind, {}, {}), ShippedWords("ru"_intern)).headline;
            EXPECT_EQ(russian.find("handover"), String::npos) << russian.c_str();
            EXPECT_NE(russian, table.headline);
        }
        const ScoreTable bet = DrawnScreen(Drawn(DrawnKind::FourWinds, {}, {0, -1000, 0, 0}));
        EXPECT_STREQ(bet.summary.c_str(), "Riichi bets are paid");
        EXPECT_STREQ(Cells(bet).c_str(), "-/+0 -/-1000 -/+0 -/+0");
    }

    TEST(ScoreTextRiichiTest, NagashiManganIsNamedByItsSeats) {
        HandSettlement settlement = Drawn(DrawnKind::Exhaustive, {false, true, false, false}, {8000, -4000, -2000, -2000});
        settlement.nagashi = {true, false, false, false};
        const ScoreTable one = DrawnScreen(settlement);
        EXPECT_EQ(one.headline, Format("Nagashi mangan: {}", SeatLabel(ShippedWords(), kSeat0, kAllComputers)));
        EXPECT_STREQ(one.summary.c_str(), "Nagashi mangan is paid as a self-draw");
        EXPECT_STREQ(Cells(one).c_str(), "-/+8000 Waits/-4000 -/-2000 -/-2000");

        settlement.nagashi = {true, false, true, false};
        EXPECT_EQ(DrawnScreen(settlement).headline, Format("Nagashi mangan: {}, {}", SeatLabel(ShippedWords(), kSeat0, kAllComputers), SeatLabel(ShippedWords(), kSeat2, kAllComputers)));
    }

    TEST(ScoreTextRiichiTest, TheTotalsOfTheLastHandHoldTheBetsTheMatchGivesToFirstPlace) {
        for (const int handsPlayed : {0, 7}) {
            FixedStart start;
            start.deal = MakeFixedDeal(QuietSpec());
            start.scores = {22000, 31000, 25000, 20000};
            start.handsPlayed = handsPlayed;
            start.tableStakes = 2;
            Match match;
            ASSERT_TRUE(match.Start(RiichiSettings(), 1, start).has_value()) << handsPlayed;
            HandSettlement settlement = Drawn(DrawnKind::Exhaustive, {false, false, true, false}, {-1000, -1000, 3000, -1000});
            settlement.stakesLeft = 2;
            const bool last = handsPlayed == 7;
            const SeatScores totals = match.ScoresOnceSettled(settlement);
            EXPECT_EQ(totals, (SeatScores{21000, last ? 32000 : 30000, 28000, 19000})) << handsPlayed;
            ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
            EXPECT_EQ(match.GetPhase(), last ? MatchPhase::Finished : MatchPhase::InHand) << handsPlayed;
            EXPECT_EQ(match.Scores(), totals) << handsPlayed;
        }
    }

}  // namespace BECore::Mahjong::Tests
