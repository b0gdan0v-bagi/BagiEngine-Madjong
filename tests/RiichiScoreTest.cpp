#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>
#include <gtest/gtest.h>
#include <tests/RiichiTestSupport.h>

/// The draft preset `riichi`: yaku, fu, the limit tiers and the payments.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Four chows of two terminals and two simples, a pair of 9s: the winning tile alone decides whether it has a yaku.
        constexpr const char* kFourChows = "1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m 9s 9s";

        ScoreInput Hand(const char* concealed, const char* winningTile, WinSource source = WinSource::Discard, const Vector<Meld>& melds = {}) {
            ScoreInput input = MakeWinnerInput(concealed, winningTile, source);
            for (const Meld& meld : melds) {
                input.hand.melds.push_back(meld);
            }
            return UnderRiichi(input);
        }

        ScoreBreakdown Scored(const char* concealed, const char* winningTile, WinSource source = WinSource::Discard, const Vector<Meld>& melds = {}) {
            return ScoreSeat(Hand(concealed, winningTile, source, melds));
        }

        ScoreBreakdown Declared(ScoreInput input) {
            input.hand.callingDeclared = true;
            return ScoreSeat(input);
        }

        /// A hand, the yaku it is about and the han its line has to give; 0: the hand has no such line.
        struct Case {
            const char* concealed;
            const char* winningTile;
            Vector<Meld> melds;
            ScoreKind kind;
            int han;
        };

        void Expect(const Vector<Case>& cases) {
            for (const Case& one : cases) {
                const ScoreBreakdown score = Scored(one.concealed, one.winningTile, WinSource::Discard, one.melds);
                EXPECT_EQ(LineDoubles(score, one.kind), one.han) << one.concealed << " on " << one.winningTile << ": " << Name(one.kind);
            }
        }

        int Base(int fu, int han, int dora = 0) {
            return TotalsOf(fu, han, RiichiPreset().rules.limit, RiichiPreset().rules, dora).score;
        }

        /// What each seat gets after a hand whose winner scores `base`; East is seat 0.
        SeatScores Paid(int base, Seat winner, Seat from) {
            SeatScores scores{};
            scores[winner] = base;
            const WinSource source = from == winner ? WinSource::SelfDraw : WinSource::Discard;
            return Settle(scores, {.winner = winner, .east = kSeat0, .from = from, .source = source}, RiichiPreset().rules);
        }

        void ExpectPaid(const SeatScores& paid, const SeatScores& expected) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(paid[seat], expected[seat]) << "seat " << seat;
            }
        }

    }  // namespace

    TEST(RiichiScoreTest, ThePresetReadsAndItsSettingsArePlayable) {
        EXPECT_EQ(RiichiPreset().name.ToStringView(), StringView("riichi"));
        EXPECT_TRUE(IsPlayable(RiichiSettings()));
        EXPECT_EQ(RiichiSettings().limit, RiichiPreset().rules.limit);
        EXPECT_EQ(ScoreUnitOf(RiichiPreset().rules), ScoreUnit::Han);
    }

    // ----- yaku -----

    TEST(RiichiScoreTest, AHandWithNoYakuScoresNothing) {
        const ScoreBreakdown score = Scored(kFourChows, "6p");
        EXPECT_EQ(score.doubles, 0);
        EXPECT_EQ(score.score, 0);
        EXPECT_FALSE(ReachesMinimum(RiichiPreset().rules, score));
    }

    TEST(RiichiScoreTest, DoraAloneIsNoYakuButAddsToOne) {
        ScoreInput input = Hand(kFourChows, "6p");
        input.doraIndicators = {T("8s")};
        const ScoreBreakdown alone = ScoreSeat(input);
        EXPECT_EQ(LineDoubles(alone, ScoreKind::Dora), 2);
        EXPECT_EQ(alone.score, 0);
        EXPECT_FALSE(ReachesMinimum(input.rules, alone));

        input.uraIndicators = {T("8s")};
        const ScoreBreakdown undeclared = ScoreSeat(input);
        EXPECT_EQ(CountLines(undeclared, ScoreKind::UraDora), 0);
        const ScoreBreakdown declared = Declared(input);
        EXPECT_EQ(LineDoubles(declared, ScoreKind::UraDora), 2);
        EXPECT_EQ(declared.doubles, 5);
        EXPECT_GT(declared.score, 0);
    }

    TEST(RiichiScoreTest, ARedFiveIsADora) {
        ScoreInput input = Hand("1p 2p 3p 0p 6p 7p 2s 3s 4s 7m 8m 9m 9s 9s", "6p");
        const ScoreBreakdown alone = ScoreSeat(input);
        EXPECT_EQ(LineDoubles(alone, ScoreKind::RedDora), 1);
        EXPECT_EQ(alone.score, 0);
        EXPECT_FALSE(ReachesMinimum(input.rules, alone));

        const ScoreBreakdown riichi = Declared(input);
        EXPECT_EQ(riichi.doubles, 2);
        EXPECT_EQ(riichi.score, Base(riichi.points, 2, 1));

        // The indicator's dora on the same tile is a line of its own.
        input.doraIndicators = {T("4p")};
        const ScoreBreakdown both = Declared(input);
        EXPECT_EQ(LineDoubles(both, ScoreKind::Dora), 1);
        EXPECT_EQ(LineDoubles(both, ScoreKind::RedDora), 1);
        EXPECT_EQ(both.doubles, 3);

        const ScoreBreakdown yakuman = Scored("Rd Rd Rd Wd Wd Wd Gd Gd Gd 0p 6p 7p 9s 9s", "9s");
        EXPECT_TRUE(yakuman.limitHand == ScoreKind::BigThreeDragons);
        EXPECT_EQ(CountLines(yakuman, ScoreKind::RedDora), 0);
    }

    TEST(RiichiScoreTest, TheDeclarationAndItsBonuses) {
        ScoreInput input = Hand(kFourChows, "6p");
        const ScoreBreakdown riichi = Declared(input);
        EXPECT_EQ(LineDoubles(riichi, ScoreKind::Riichi), 1);
        EXPECT_EQ(CountLines(riichi, ScoreKind::DoubleRiichi), 0);
        EXPECT_EQ(CountLines(riichi, ScoreKind::Ippatsu), 0);
        EXPECT_EQ(riichi.doubles, 1);

        input.ippatsu = true;
        input.doubleCalling = true;
        const ScoreBreakdown twice = Declared(input);
        EXPECT_EQ(LineDoubles(twice, ScoreKind::DoubleRiichi), 2);
        EXPECT_EQ(CountLines(twice, ScoreKind::Riichi), 0);
        EXPECT_EQ(LineDoubles(twice, ScoreKind::Ippatsu), 1);
        EXPECT_EQ(ScoreSeat(input).doubles, 0) << "undeclared";

        ScoreInput open = Hand("1p 2p 3p 5p 6p 7p 2s 3s 4s 9s 9s", "6p", WinSource::Discard, {OpenChow(T("7m"))});
        open.ippatsu = true;
        EXPECT_EQ(Declared(open).doubles, 0);
    }

    TEST(RiichiScoreTest, ASelfDrawOfAClosedHandAndTheWaysToWin) {
        EXPECT_EQ(LineDoubles(Scored(kFourChows, "6p", WinSource::SelfDraw), ScoreKind::ConcealedSelfDraw), 1);
        EXPECT_EQ(CountLines(Scored(kFourChows, "6p"), ScoreKind::ConcealedSelfDraw), 0);
        EXPECT_EQ(CountLines(Scored("1p 2p 3p 5p 6p 7p 2s 3s 4s 9s 9s", "6p", WinSource::SelfDraw, {OpenChow(T("7m"))}), ScoreKind::ConcealedSelfDraw), 0);
        EXPECT_EQ(LineDoubles(Scored(kFourChows, "6p", WinSource::RobbedKong), ScoreKind::RobbedKong), 1);

        ScoreInput lastDraw = Hand(kFourChows, "6p", WinSource::SelfDraw);
        lastDraw.result.lastLiveTile = true;
        EXPECT_EQ(LineDoubles(ScoreSeat(lastDraw), ScoreKind::LastTile), 1);
        ScoreInput loose = Hand(kFourChows, "6p", WinSource::SelfDraw);
        loose.result.loose = true;
        EXPECT_EQ(LineDoubles(ScoreSeat(loose), ScoreKind::LooseTile), 1);
        ScoreInput lastDiscard = Hand(kFourChows, "6p");
        lastDiscard.lastDiscard = true;
        EXPECT_EQ(LineDoubles(ScoreSeat(lastDiscard), ScoreKind::LastDiscard), 1);
        EXPECT_EQ(CountLines(Scored(kFourChows, "6p"), ScoreKind::LastDiscard), 0);
        const ScoreBreakdown plain = Scored(kFourChows, "6p", WinSource::SelfDraw);
        EXPECT_EQ(CountLines(plain, ScoreKind::LastTile) + CountLines(plain, ScoreKind::LooseTile) + CountLines(plain, ScoreKind::RobbedKong), 0);
    }

    TEST(RiichiScoreTest, PinfuAsksFourChowsATwoSidedWaitAndAPairOfNoValue) {
        Expect({{kFourChows, "5p", {}, ScoreKind::Pinfu, 1},
                {kFourChows, "6p", {}, ScoreKind::Pinfu, 0},
                {kFourChows, "3p", {}, ScoreKind::Pinfu, 0},
                {"1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m Rd Rd", "5p", {}, ScoreKind::Pinfu, 0},
                {"1p 2p 3p 5p 6p 7p 2s 3s 4s 9s 9s", "5p", {OpenChow(T("7m"))}, ScoreKind::Pinfu, 0},
                {"1p 2p 3p 5p 6p 7p 4s 4s 4s 7m 8m 9m 9s 9s", "5p", {}, ScoreKind::Pinfu, 0}});
    }

    TEST(RiichiScoreTest, SimplesAndTerminalsAndHonoursOnly) {
        Expect({{"2p 3p 4p 5p 6p 7p 3s 4s 5s 6m 7m 8m 2s 2s", "3s", {}, ScoreKind::AllSimples, 1},
                {"5p 6p 7p 3s 4s 5s 6m 7m 8m 2s 2s", "3s", {OpenChow(T("2p"))}, ScoreKind::AllSimples, 1},
                {"5p 6p 7p 3s 4s 5s 6m 7m 8m 2s 2s", "3s", {OpenChow(T("1p"))}, ScoreKind::AllSimples, 0},
                {"2p 2p 3p 3p 5s 5s 7s 7s 4m 4m 6m 6m 8m 8m", "2p", {}, ScoreKind::AllSimples, 1},
                {"1p 1p 1p 9s 9s 9s Ww Ww Ww 1m 1m", "1m", {OpenPung(T("9p"))}, ScoreKind::MixedOrphans, 2},
                {"1p 1p 9p 9p 1s 1s 9s 9s 1m 1m 9m 9m Ww Ww", "Ww", {}, ScoreKind::MixedOrphans, 2},
                {"1p 1p 1p 9s 9s 9s Ww Ww Ww 2m 2m", "2m", {OpenPung(T("9p"))}, ScoreKind::MixedOrphans, 0}});
    }

    TEST(RiichiScoreTest, TwinChowsAreOfAClosedHandAndTwoPairsOfThemReplaceOne) {
        constexpr const char* kTwoPairs = "1p 2p 3p 1p 2p 3p 5s 6s 7s 5s 6s 7s 9m 9m";
        Expect({{"1p 2p 3p 1p 2p 3p 5s 6s 7s 7m 8m 9m 9s 9s", "6s", {}, ScoreKind::TwinChows, 1},
                {"1p 2p 3p 1p 2p 3p 5s 6s 7s 9s 9s", "6s", {OpenChow(T("7m"))}, ScoreKind::TwinChows, 0},
                {"1p 2p 3p 1s 2s 3s 5s 6s 7s 7m 8m 9m 9s 9s", "6s", {}, ScoreKind::TwinChows, 0},
                {kTwoPairs, "6s", {}, ScoreKind::DoubleTwinChows, 3},
                {"1p 2p 3p 1p 2p 3p 5s 6s 7s 7m 8m 9m 9s 9s", "6s", {}, ScoreKind::DoubleTwinChows, 0},
                {kTwoPairs, "6s", {}, ScoreKind::TwinChows, 0},
                // Read as four chows, not as the seven pairs it also is.
                {kTwoPairs, "6s", {}, ScoreKind::SevenPairs, 0}});
    }

    TEST(RiichiScoreTest, DragonsAndWindsOfValueAreAHanEach) {
        Expect({{"1p 2p 3p 5p 6p 7p 9s 9s", "6p", {OpenPung(T("Rd")), OpenChow(T("7m"))}, ScoreKind::DragonSet, 1},
                {"1p 2p 3p 5p 6p 7p 7m 8m 9m 9s 9s Ew Ew Ew", "6p", {}, ScoreKind::OwnWindSet, 1},
                {"1p 2p 3p 5p 6p 7p 7m 8m 9m 9s 9s Ew Ew Ew", "6p", {}, ScoreKind::RoundWindSet, 1},
                {"1p 2p 3p 5p 6p 7p 7m 8m 9m 9s 9s Ww Ww Ww", "6p", {}, ScoreKind::OwnWindSet, 0}});
    }

    TEST(RiichiScoreTest, TheSameSetInThreeSuitsAndTheStraight) {
        Expect({{"2p 3p 4p 2s 3s 4s 2m 3m 4m 7p 8p 9p 5s 5s", "3m", {}, ScoreKind::ThreeSuitChows, 2},
                {"2s 3s 4s 2m 3m 4m 7p 8p 9p 5s 5s", "3m", {OpenChow(T("2p"))}, ScoreKind::ThreeSuitChows, 1},
                {"2p 3p 4p 2s 3s 4s 3m 4m 5m 7p 8p 9p 5s 5s", "4m", {}, ScoreKind::ThreeSuitChows, 0},
                {"2p 2p 2p 2s 2s 2s 7p 8p 9p 5s 5s", "8p", {OpenPung(T("2m"))}, ScoreKind::ThreeSuitPungs, 2},
                {"2p 2p 2p 2s 2s 2s 7p 8p 9p 5s 5s", "8p", {OpenPung(T("3m"))}, ScoreKind::ThreeSuitPungs, 0},
                {"2p 2p 2p 2s 2s 2s 2m 2m 2m 7p 8p 9p 5s 5s", "8p", {}, ScoreKind::ThreeSuitPungs, 2},
                {"1p 2p 3p 4p 5p 6p 7p 8p 9p 2s 3s 4s 5m 5m", "5p", {}, ScoreKind::FullStraight, 2},
                {"4p 5p 6p 7p 8p 9p 2s 3s 4s 5m 5m", "5p", {OpenChow(T("1p"))}, ScoreKind::FullStraight, 1},
                {"1p 2p 3p 4p 5p 6p 7s 8s 9s 2s 3s 4s 5m 5m", "5p", {}, ScoreKind::FullStraight, 0}});
    }

    TEST(RiichiScoreTest, ATerminalOrAnHonourInEverySet) {
        constexpr const char* kOutside = "1p 2p 3p 7s 8s 9s 1m 2m 3m Ww Ww Ww 9p 9p";
        constexpr const char* kTerminal = "1p 2p 3p 7s 8s 9s 1m 2m 3m 7m 8m 9m 9p 9p";
        Expect({{kOutside, "2p", {}, ScoreKind::OutsideHand, 2},
                {kOutside, "2p", {}, ScoreKind::TerminalOutsideHand, 0},
                {"1p 2p 3p 7s 8s 9s Ww Ww Ww 9p 9p", "2p", {OpenChow(T("1m"))}, ScoreKind::OutsideHand, 1},
                {kTerminal, "2p", {}, ScoreKind::TerminalOutsideHand, 3},
                {kTerminal, "2p", {}, ScoreKind::OutsideHand, 0},
                {"1p 2p 3p 7s 8s 9s 7m 8m 9m 9p 9p", "2p", {OpenChow(T("1m"))}, ScoreKind::TerminalOutsideHand, 2},
                {"1p 2p 3p 7s 8s 9s 4m 5m 6m Ww Ww Ww 9p 9p", "2p", {}, ScoreKind::OutsideHand, 0},
                // With no chow it is all terminals and honours, not an outside hand.
                {"1p 1p 1p 9s 9s 9s Ww Ww Ww 1m 1m", "1m", {OpenPung(T("9p"))}, ScoreKind::OutsideHand, 0}});
    }

    TEST(RiichiScoreTest, PungsAndKongs) {
        constexpr const char* kThreePungs = "2p 2p 2p 5s 5s 5s 8m 8m 8m 3p 4p 5p 9s 9s";
        Expect({{"2p 2p 2p 5s 5s 5s 9s 9s", "9s", {OpenPung(T("8m")), OpenPung(T("4p"))}, ScoreKind::OnlyPungs, 2},
                {"2p 2p 2p 5s 5s 5s 9s 9s", "9s", {OpenChow(T("6m")), OpenPung(T("4p"))}, ScoreKind::OnlyPungs, 0},
                {kThreePungs, "3p", {}, ScoreKind::ThreeConcealedPungs, 2},
                // The discard completes a pung, which is open then.
                {kThreePungs, "8m", {}, ScoreKind::ThreeConcealedPungs, 0},
                {"3p 4p 5p 9s 9s", "3p", {OpenKong(T("2p")), ConcealedKong(T("5s")), OpenKong(T("8m"))}, ScoreKind::ThreeKongs, 2},
                {"3p 4p 5p 9s 9s", "3p", {OpenKong(T("2p")), ConcealedKong(T("5s")), OpenPung(T("8m"))}, ScoreKind::ThreeKongs, 0}});
        const ScoreBreakdown drawn = Scored(kThreePungs, "8m", WinSource::SelfDraw);
        EXPECT_EQ(LineDoubles(drawn, ScoreKind::ThreeConcealedPungs), 2);
    }

    TEST(RiichiScoreTest, LittleThreeDragonsAddToTheTwoPungs) {
        const ScoreBreakdown score = Scored("Rd Rd Rd Wd Wd Wd Gd Gd 1p 2p 3p 5s 6s 7s", "6s");
        EXPECT_EQ(LineDoubles(score, ScoreKind::LittleThreeDragons), 2);
        EXPECT_EQ(LineDoubles(score, ScoreKind::DragonSet), 2);
        EXPECT_EQ(score.doubles, 4);
        EXPECT_EQ(CountLines(Scored("Rd Rd Rd Wd Wd Wd 9m 9m 1p 2p 3p 5s 6s 7s", "6s"), ScoreKind::LittleThreeDragons), 0);
    }

    TEST(RiichiScoreTest, OneSuitIsOneHanLessWhenOpen) {
        constexpr const char* kMixed = "1p 2p 3p 4p 5p 6p 7p 8p 9p Ww Ww Ww 2p 2p";
        constexpr const char* kPure = "1p 2p 3p 4p 5p 6p 7p 8p 9p 3p 4p 5p 2p 2p";
        Expect({{kMixed, "5p", {}, ScoreKind::OneSuitWithHonours, 3},
                {"4p 5p 6p 7p 8p 9p Ww Ww Ww 2p 2p", "5p", {OpenChow(T("1p"))}, ScoreKind::OneSuitWithHonours, 2},
                {kPure, "4p", {}, ScoreKind::OneSuitNoHonours, 6},
                {"4p 5p 6p 7p 8p 9p 3p 4p 5p 2p 2p", "4p", {OpenChow(T("1p"))}, ScoreKind::OneSuitNoHonours, 5},
                {"1p 2p 3p 4p 5p 6p 7p 8p 9p 3s 4s 5s 2p 2p", "4s", {}, ScoreKind::OneSuitNoHonours, 0}});
    }

    // ----- fu -----

    TEST(RiichiScoreTest, AClosedDiscardAndASelfDrawHaveTheirFu) {
        EXPECT_EQ(Scored(kFourChows, "5p").points, 30);
        // Pinfu by a self-draw: nothing but the 20.
        const ScoreBreakdown pinfu = Scored(kFourChows, "5p", WinSource::SelfDraw);
        EXPECT_EQ(pinfu.points, 20);
        EXPECT_EQ(pinfu.score, Base(20, 2));
        // Winning 20, self-draw 2, closed wait 2.
        EXPECT_EQ(Scored(kFourChows, "6p", WinSource::SelfDraw).points, 24);
        // Winning 20, closed discard 10, closed wait 2.
        EXPECT_EQ(Scored(kFourChows, "6p").points, 32);
        ScoreInput loose = Hand(kFourChows, "6p", WinSource::SelfDraw);
        loose.result.loose = true;
        EXPECT_EQ(LinePoints(ScoreSeat(loose), ScoreKind::WinTileFromWall), 2);
    }

    TEST(RiichiScoreTest, TheFuOfTheWaitAreThoseOfOnePlaceForTheTile) {
        const Pair<const char*, int> waits[] = {{"5p", 0}, {"6p", 2}, {"3p", 2}, {"9s", 2}, {"1p", 0}, {"7m", 2}};
        for (const auto& [tile, fu] : waits) {
            EXPECT_EQ(LinePoints(Scored(kFourChows, tile), ScoreKind::WaitFu), fu) << tile;
        }
        EXPECT_EQ(LinePoints(Scored("1p 2p 3p 5p 6p 7p 4s 4s 4s 7m 8m 9m 9s 9s", "4s"), ScoreKind::WaitFu), 0) << "one of two pairs";
    }

    TEST(RiichiScoreTest, TheFuOfSetsAndPairs) {
        const auto setFu = [](const Meld& meld) {
            const ScoreBreakdown score = Scored("1p 2p 3p 5p 6p 7p 7m 8m 9m 9s 9s", "6p", WinSource::Discard, {meld});
            return LinePoints(score, ScoreKind::Pung) + LinePoints(score, ScoreKind::Kong);
        };
        EXPECT_EQ(setFu(OpenPung(T("4s"))), 2);
        EXPECT_EQ(setFu(OpenPung(T("1s"))), 4);
        EXPECT_EQ(setFu(OpenPung(T("Ww"))), 4);
        EXPECT_EQ(setFu(OpenKong(T("4s"))), 8);
        EXPECT_EQ(setFu(OpenKong(T("1s"))), 16);
        EXPECT_EQ(setFu(ConcealedKong(T("4s"))), 16);
        EXPECT_EQ(setFu(ConcealedKong(T("Ww"))), 32);
        EXPECT_EQ(LinePoints(Scored("1p 2p 3p 4s 4s 4s 7m 8m 9m 5p 6p 7p 9s 9s", "6p"), ScoreKind::Pung), 4);
        EXPECT_EQ(LinePoints(Scored("1p 2p 3p 1s 1s 1s 7m 8m 9m 5p 6p 7p 9s 9s", "6p"), ScoreKind::Pung), 8);

        const auto pairFu = [](const char* concealed) { return LinePoints(Scored(concealed, "6p"), ScoreKind::Pair); };
        EXPECT_EQ(pairFu("1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m Rd Rd"), 2);
        EXPECT_EQ(pairFu("1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m Ew Ew"), 4) << "the own wind and the round wind";
        EXPECT_EQ(pairFu("1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m Sw Sw"), 0);
    }

    TEST(RiichiScoreTest, AnOpenHandWithNoFuCountsThirty) {
        const Vector<Meld> open{OpenChow(T("2p"))};
        const ScoreBreakdown discarded = Scored("5p 6p 7p 3s 4s 5s 6m 7m 8m 2s 2s", "3s", WinSource::Discard, open);
        EXPECT_EQ(LinePoints(discarded, ScoreKind::OpenNoFu), 10);
        EXPECT_EQ(discarded.points, 30);
        EXPECT_EQ(discarded.score, Base(30, 1));
        // A self-draw brings its own 2.
        const ScoreBreakdown drawn = Scored("5p 6p 7p 3s 4s 5s 6m 7m 8m 2s 2s", "3s", WinSource::SelfDraw, open);
        EXPECT_EQ(CountLines(drawn, ScoreKind::OpenNoFu), 0);
        EXPECT_EQ(drawn.points, 22);
        EXPECT_EQ(drawn.score, Base(30, 1));
    }

    TEST(RiichiScoreTest, SevenPairsAre25FuByAnyWay) {
        constexpr const char* kPairs = "2p 2p 3p 3p 5s 5s 7s 7s 4m 4m Rd Rd 8m 8m";
        for (const WinSource source : {WinSource::Discard, WinSource::SelfDraw}) {
            const ScoreBreakdown score = Scored(kPairs, "Rd", source);
            EXPECT_EQ(score.points, 25);
            EXPECT_EQ(LineDoubles(score, ScoreKind::SevenPairs), 2);
            EXPECT_EQ(score.score, Base(25, source == WinSource::SelfDraw ? 3 : 2));
        }
    }

    // ----- the totals and the payments -----

    TEST(RiichiScoreTest, BasePointsFollowTheFuAndTheHanUpToTheFirstTier) {
        EXPECT_EQ(Base(30, 1), 240);
        EXPECT_EQ(Base(32, 1), 320) << "fu round up to 10";
        EXPECT_EQ(Base(25, 2), 400);
        EXPECT_EQ(Base(20, 2), 320);
        EXPECT_EQ(Base(30, 4), 1920) << "no rounding up to the first tier";
        EXPECT_EQ(Base(60, 3), 1920);
        EXPECT_EQ(Base(40, 4), 2000);
        EXPECT_EQ(Base(70, 3), 2000);
        EXPECT_EQ(Base(30, 0), 0);
    }

    TEST(RiichiScoreTest, FromFiveHanTheHanAlonePickTheTier) {
        const Pair<int, int> tiers[] = {{5, 2000}, {6, 3000}, {7, 3000}, {8, 4000}, {10, 4000}, {11, 6000}, {12, 6000}, {13, 8000}, {31, 8000}};
        for (const auto& [han, base] : tiers) {
            EXPECT_EQ(Base(20, han), base) << han;
            EXPECT_EQ(Base(110, han), base) << han;
        }
        EXPECT_EQ(Base(30, 3, 3), 0) << "dora alone";
        EXPECT_EQ(Base(30, 3, 2), Base(30, 3));
    }

    TEST(RiichiScoreTest, TheWinnerAloneIsPaidAndEachPaymentRoundsUp) {
        // 30 fu 1 han.
        ExpectPaid(Paid(240, kSeat1, kSeat2), {0, 1000, -1000, 0});
        ExpectPaid(Paid(240, kSeat1, kSeat1), {-500, 1100, -300, -300});
        ExpectPaid(Paid(240, kSeat0, kSeat2), {1500, 0, -1500, 0});
        ExpectPaid(Paid(240, kSeat0, kSeat0), {1500, -500, -500, -500});
        // The first tier.
        ExpectPaid(Paid(2000, kSeat1, kSeat2), {0, 8000, -8000, 0});
        ExpectPaid(Paid(2000, kSeat1, kSeat1), {-4000, 8000, -2000, -2000});
        ExpectPaid(Paid(2000, kSeat0, kSeat3), {12000, 0, 0, -12000});
        ExpectPaid(Paid(2000, kSeat0, kSeat0), {12000, -4000, -4000, -4000});
    }

}  // namespace BECore::Mahjong::Tests
