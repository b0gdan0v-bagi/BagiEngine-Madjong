#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/Score.h>
#include <gtest/gtest.h>
#include <tests/RiichiTestSupport.h>

/// The yakuman of the draft preset `riichi`: which hands are one, how they add up and what they are paid.
namespace BECore::Mahjong::Tests {

    namespace {

        /// The base points of one yakuman, written out so a wrong number of the file fails a test.
        constexpr int kYakuman = 8000;

        ScoreInput Hand(const char* concealed, const char* winningTile, WinSource source = WinSource::Discard, const Vector<Meld>& melds = {}, Wind seatWind = Wind::South) {
            ScoreInput input = MakeWinnerInput(concealed, winningTile, source, {}, seatWind);
            for (const Meld& meld : melds) {
                input.hand.melds.push_back(meld);
            }
            return UnderRiichi(input);
        }

        ScoreBreakdown Scored(const char* concealed, const char* winningTile, WinSource source = WinSource::Discard, const Vector<Meld>& melds = {}) {
            return ScoreSeat(Hand(concealed, winningTile, source, melds));
        }

        /// The hand is the yakuman of `kind` and no other.
        void ExpectOne(const ScoreBreakdown& score, ScoreKind kind) {
            ASSERT_EQ(score.lines.size(), 1u) << Name(kind);
            EXPECT_EQ(Name(score.lines[0].kind), Name(kind));
            EXPECT_TRUE(score.limitHand == kind) << Name(kind);
            EXPECT_EQ(score.score, kYakuman) << Name(kind);
        }

        void ExpectNone(const ScoreBreakdown& score) {
            EXPECT_FALSE(score.limitHand.has_value()) << Name(*score.limitHand);
        }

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

    TEST(RiichiYakumanTest, ThirteenOrphans) {
        ExpectOne(Scored("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd", "Gd"), ScoreKind::ThirteenOrphans);
        ExpectNone(Scored("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Wd Wd", "Wd"));
    }

    TEST(RiichiYakumanTest, FourConcealedPungsAreOpenWhereADiscardFinishesOne) {
        constexpr const char* kPungs = "2p 2p 2p 5s 5s 5s 8m 8m 8m 3p 3p 3p 9s 9s";
        ExpectOne(Scored(kPungs, "8m", WinSource::SelfDraw), ScoreKind::FourConcealedPungs);
        ExpectOne(Scored(kPungs, "9s"), ScoreKind::FourConcealedPungs);
        const ScoreBreakdown open = Scored(kPungs, "8m");
        ExpectNone(open);
        EXPECT_EQ(LineDoubles(open, ScoreKind::ThreeConcealedPungs), 2);
        EXPECT_EQ(LineDoubles(open, ScoreKind::OnlyPungs), 2);
    }

    TEST(RiichiYakumanTest, ThreeDragonPungsWithAnySuitBesideThem) {
        ExpectOne(Scored("Rd Rd Rd Wd Wd Wd Gd Gd Gd 1p 2p 3p 5s 5s", "2p"), ScoreKind::BigThreeDragons);
        ExpectNone(Scored("Rd Rd Rd Wd Wd Wd Gd Gd 1p 2p 3p 5s 6s 7s", "2p"));
    }

    TEST(RiichiYakumanTest, TheFourWinds) {
        ExpectOne(Scored("Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw 1p 2p 3p", "2p"), ScoreKind::LittleFourWinds);
        ExpectOne(Scored("Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw Nw 5s 5s", "Nw"), ScoreKind::BigFourWinds);
        ExpectNone(Scored("Ew Ew Ew Sw Sw Sw Ww Ww Ww 5s 5s 1p 2p 3p", "2p"));
    }

    TEST(RiichiYakumanTest, OnlyHonoursTerminalsOrGreenTiles) {
        ExpectOne(Scored("Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd Gd Gd", "Gd"), ScoreKind::HonoursOnly);
        ExpectNone(Scored("Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd 1p 1p", "1p"));

        ExpectOne(Scored("1p 1p 1p 9p 9p 9p 1s 1s 1s 1m 1m", "1m", WinSource::Discard, {OpenPung(T("9s"))}), ScoreKind::TerminalsOnly);
        ExpectNone(Scored("1p 1p 1p 9p 9p 9p 1s 1s 1s Ew Ew", "Ew", WinSource::Discard, {OpenPung(T("9s"))}));

        ExpectOne(Scored("2s 3s 4s 2s 3s 4s 6s 6s 6s 8s 8s 8s Gd Gd", "3s"), ScoreKind::AllGreen);
        ExpectNone(Scored("2s 3s 4s 3s 4s 5s 6s 6s 6s 8s 8s 8s Gd Gd", "3s"));
    }

    TEST(RiichiYakumanTest, NineGatesAndFourKongs) {
        ExpectOne(Scored("1p 1p 1p 2p 3p 4p 5p 5p 6p 7p 8p 9p 9p 9p", "5p"), ScoreKind::NineGates);
        ExpectNone(Scored("1p 1p 2p 3p 4p 4p 5p 6p 7p 8p 9p 9p 9p 9p", "4p"));
        ExpectNone(Scored("1p 1p 1p 2p 3p 4p 5p 5p 9p 9p 9p", "5p", WinSource::Discard, {OpenChow(T("6p"))}));

        ExpectOne(Scored("5s 5s", "5s", WinSource::Discard, {OpenKong(T("2p")), ConcealedKong(T("7s")), OpenKong(T("8m")), OpenKong(T("Ww"))}), ScoreKind::FourKongs);
        ExpectNone(Scored("5s 5s", "5s", WinSource::Discard, {OpenKong(T("2p")), ConcealedKong(T("7s")), OpenKong(T("8m")), OpenPung(T("Ww"))}));
    }

    TEST(RiichiYakumanTest, AWinOfTheFirstTurnIsHeavenlyForEastAndEarthlyForAnother) {
        constexpr const char* kPlain = "1p 2p 3p 5p 6p 7p 2s 3s 4s 7m 8m 9m 9s 9s";
        ScoreInput input = Hand(kPlain, "6p", WinSource::SelfDraw, {}, Wind::East);
        input.firstTurn = true;
        ExpectOne(ScoreSeat(input), ScoreKind::HeavenlyHand);
        input.seatWind = Wind::North;
        ExpectOne(ScoreSeat(input), ScoreKind::EarthlyHand);
        input.firstTurn = false;
        ExpectNone(ScoreSeat(input));
    }

    TEST(RiichiYakumanTest, DifferentYakumanAddUpAndDoraAddsNothing) {
        constexpr const char* kDragons = "Rd Rd Rd Wd Wd Wd Gd Gd Gd Ew Ew Ew Sw Sw";
        ScoreInput two = Hand(kDragons, "Ew");
        two.doraIndicators = {T("Nw")};
        const ScoreBreakdown doubled = ScoreSeat(two);
        EXPECT_EQ(doubled.lines.size(), 2u);
        EXPECT_EQ(CountLines(doubled, ScoreKind::HonoursOnly), 1);
        EXPECT_EQ(CountLines(doubled, ScoreKind::BigThreeDragons), 1);
        EXPECT_EQ(doubled.score, 2 * kYakuman);

        const ScoreBreakdown tripled = Scored(kDragons, "Ew", WinSource::SelfDraw);
        EXPECT_EQ(tripled.lines.size(), 3u);
        EXPECT_EQ(CountLines(tripled, ScoreKind::FourConcealedPungs), 1);
        EXPECT_EQ(tripled.score, 3 * kYakuman);
    }

    TEST(RiichiYakumanTest, AYakumanIsPaidAsTheHanOfAYakumanAre) {
        ExpectPaid(Paid(kYakuman, kSeat1, kSeat2), {0, 32000, -32000, 0});
        ExpectPaid(Paid(kYakuman, kSeat1, kSeat1), {-16000, 32000, -8000, -8000});
        ExpectPaid(Paid(kYakuman, kSeat0, kSeat2), {48000, 0, -48000, 0});
        ExpectPaid(Paid(kYakuman, kSeat0, kSeat0), {48000, -16000, -16000, -16000});
        ExpectPaid(Paid(2 * kYakuman, kSeat1, kSeat2), {0, 64000, -64000, 0});
    }

}  // namespace BECore::Mahjong::Tests
