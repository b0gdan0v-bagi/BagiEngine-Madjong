#include <Mahjong/Rules/RulePresets.h>
#include <climits>
#include <tests/ScoreTestSupport.h>

// The preset `hong-kong` scored by hand: every pattern of `docs/rules-hong-kong.md`, a hand that has it and a near hand that does not, the
// fan table, and the payments. The numbers are written out here, never read from the preset file.
namespace BECore::Mahjong::Tests {

    namespace {

        /// The points of one payer's share for 0..13 fan, from the page; more fan pay the last.
        constexpr int kTable[] = {0, 1, 2, 8, 16, 24, 32, 48, 64, 96, 128, 192, 256, 384};
        constexpr int kLastFan = static_cast<int>(std::size(kTable)) - 1;
        constexpr int kMinimumFan = 3;

        constexpr int PointsOfFan(int fan) {
            return kTable[fan > kLastFan ? kLastFan : fan];
        }

        const RuleSet& HongKong() {
            static const RuleSet rules = [] {
                const RulePreset* preset = FindRulePreset("hong-kong");
                EXPECT_NE(preset, nullptr);
                return preset != nullptr ? preset->rules : RuleSet{};
            }();
            return rules;
        }

        // A flower of a number that no seat of these tests has (the seat's own is East 1, South 2, West 3, North 4 and the round never
        // scores): it keeps `NoBonus` away without a line of its own.
        constexpr const char* kNeutralBonus = "F4";

        /// A hand that wins: `concealed` holds the winning tile; a discard win unless said.
        ScoreInput Input(const String& concealed, const char* winningTile, WinSource source = WinSource::Discard, std::initializer_list<Meld> melds = {}, const String& bonus = kNeutralBonus,
                         Wind seatWind = Wind::East, Wind roundWind = Wind::East) {
            ScoreInput input = MakeWinnerInput(concealed, winningTile, source, melds, seatWind, roundWind);
            input.hand.bonus = ParseTiles(bonus).value();
            input.rules = HongKong();
            return input;
        }

        ScoreBreakdown Score(const String& concealed, const char* winningTile, WinSource source = WinSource::Discard, std::initializer_list<Meld> melds = {}, const String& bonus = kNeutralBonus,
                             Wind seatWind = Wind::East, Wind roundWind = Wind::East) {
            return ScoreSeat(Input(concealed, winningTile, source, melds, bonus, seatWind, roundWind));
        }

        /// A hand with no line at all by a discard: an open chow, a chow of each other suit, a dots pung and a pair of red dragons.
        constexpr const char* kPlain = "4p 5p 6p 7m 8m 9m 2p 2p 2p Rd Rd";
        ScoreBreakdown Plain(WinSource source = WinSource::Discard) {
            return Score(kPlain, "4p", source, {OpenChow(T("1s"))});
        }

        /// The fan of a hand and the points it is worth by the table, which a hand of fan lines alone has no points of.
        void ExpectFan(const ScoreBreakdown& breakdown, int fan) {
            EXPECT_TRUE(breakdown.won);
            EXPECT_EQ(breakdown.doubles, fan);
            EXPECT_EQ(breakdown.points, 0);
            EXPECT_FALSE(breakdown.limitHand.has_value());
            EXPECT_EQ(breakdown.score, PointsOfFan(fan));
        }

        void ExpectLimit(const ScoreBreakdown& breakdown, ScoreKind kind, int score) {
            ASSERT_TRUE(breakdown.limitHand.has_value());
            EXPECT_EQ(*breakdown.limitHand, kind);
            EXPECT_EQ(breakdown.score, score);
            EXPECT_EQ(breakdown.lines.size(), 1u);
        }

        constexpr const char* kPureOneSuitChows = "4s 5s 6s 2s 2s 2s 9s 9s 9s 5s 5s";

    }  // namespace

    // ----- the circumstances -----

    TEST(HongKongScoreTest, SelfDrawnIsOneFanAndADiscardWinIsNone) {
        const ScoreBreakdown drawn = Plain(WinSource::SelfDraw);
        EXPECT_EQ(LineDoubles(drawn, ScoreKind::WinTileFromWall), 1);
        ExpectFan(drawn, 1);

        const ScoreBreakdown discard = Plain();
        EXPECT_EQ(CountLines(discard, ScoreKind::WinTileFromWall), 0);
        EXPECT_TRUE(discard.lines.empty());
        ExpectFan(discard, 0);
    }

    TEST(HongKongScoreTest, AWinOnTheLooseTileIsOneFanMoreOnTopOfTheSelfDraw) {
        ScoreInput input = Input(kPlain, "4p", WinSource::SelfDraw, {OpenChow(T("1s"))});
        input.result.loose = true;
        const ScoreBreakdown loose = ScoreSeat(input);
        EXPECT_EQ(LineDoubles(loose, ScoreKind::LooseTile), 1);
        ExpectFan(loose, 2);

        EXPECT_EQ(CountLines(Plain(WinSource::SelfDraw), ScoreKind::LooseTile), 0);
    }

    TEST(HongKongScoreTest, AWinOnTheLastTileIsOneFan) {
        ScoreInput input = Input(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))});
        input.result.lastLiveTile = true;
        const ScoreBreakdown last = ScoreSeat(input);
        EXPECT_EQ(LineDoubles(last, ScoreKind::LastTile), 1);
        ExpectFan(last, 1);

        EXPECT_EQ(CountLines(Plain(), ScoreKind::LastTile), 0);
    }

    TEST(HongKongScoreTest, RobbingAKongIsOneFanAndNoSelfDraw) {
        const ScoreBreakdown robbed = Plain(WinSource::RobbedKong);
        EXPECT_EQ(LineDoubles(robbed, ScoreKind::RobbedKong), 1);
        EXPECT_EQ(CountLines(robbed, ScoreKind::WinTileFromWall), 0);
        ExpectFan(robbed, 1);
    }

    // ----- the sets -----

    TEST(HongKongScoreTest, ADragonPungOrKongIsOneFanPerSet) {
        const String chows = "1s 2s 3s 4p 5p 6p 7m 8m 9m 2p 2p";
        ExpectFan(Score(chows, "4p", WinSource::Discard, {OpenPung(T("Rd"))}), 1);
        ExpectFan(Score(chows, "4p", WinSource::Discard, {OpenKong(T("Rd"))}), 1);
        const ScoreBreakdown two = Score("4p 5p 6p 7m 8m 9m 2p 2p", "4p", WinSource::Discard, {OpenPung(T("Rd")), OpenPung(T("Wd"))});
        EXPECT_EQ(CountLines(two, ScoreKind::DragonSet), 2);
        ExpectFan(two, 2);
        // A pung of simples is worth nothing, and so is a pair of dragons.
        ExpectFan(Score(chows, "4p", WinSource::Discard, {OpenPung(T("5s"))}), 0);
        ExpectFan(Plain(), 0);
    }

    TEST(HongKongScoreTest, TheOwnAndTheRoundWindAreOneFanEachAndATileThatIsBothTwo) {
        const String chows = "1s 2s 3s 4p 5p 6p 7m 8m 9m 2p 2p";
        const ScoreBreakdown own = Score(chows, "4p", WinSource::Discard, {OpenPung(T("Sw"))}, kNeutralBonus, Wind::South, Wind::East);
        EXPECT_EQ(LineDoubles(own, ScoreKind::OwnWindSet), 1);
        ExpectFan(own, 1);
        const ScoreBreakdown round = Score(chows, "4p", WinSource::Discard, {OpenPung(T("Ew"))}, kNeutralBonus, Wind::South, Wind::East);
        EXPECT_EQ(LineDoubles(round, ScoreKind::RoundWindSet), 1);
        ExpectFan(round, 1);
        ExpectFan(Score(chows, "4p", WinSource::Discard, {OpenPung(T("Ww"))}, kNeutralBonus, Wind::South, Wind::East), 0);

        const ScoreBreakdown both = Score(chows, "4p", WinSource::Discard, {OpenPung(T("Ew"))});
        EXPECT_EQ(LineDoubles(both, ScoreKind::OwnWindSet), 1);
        EXPECT_EQ(LineDoubles(both, ScoreKind::RoundWindSet), 1);
        ExpectFan(both, 2);
    }

    // ----- the shape of the hand -----

    TEST(HongKongScoreTest, ACommonHandIsFourChowsAndAPairThatScoresNothing) {
        const String chows = "4p 5p 6p 7m 8m 9m 2s 3s 4s ";
        const auto common = [&](const char* pair, Wind seat = Wind::East) {
            const String text = chows + pair;
            return Score(text, "4p", WinSource::Discard, {OpenChow(T("1s"))}, kNeutralBonus, seat, Wind::East);
        };
        const ScoreBreakdown plain = common("8p 8p");
        EXPECT_EQ(LineDoubles(plain, ScoreKind::CommonHand), 1);
        ExpectFan(plain, 1);

        ExpectFan(common("Rd Rd"), 0);
        ExpectFan(common("Sw Sw", Wind::South), 0);
        ExpectFan(common("Ew Ew", Wind::South), 0);
        // A wind that is neither the seat's nor the round's is a pair of nothing.
        ExpectFan(common("Ww Ww", Wind::South), 1);
        // A pung in the hand is no common hand.
        EXPECT_EQ(CountLines(Plain(), ScoreKind::CommonHand), 0);
        // Together with the self-draw
        ExpectFan(Score(String(chows) + "8p 8p", "4p", WinSource::SelfDraw, {OpenChow(T("1s"))}), 2);
    }

    TEST(HongKongScoreTest, AllPungsAreThreeFan) {
        const ScoreBreakdown pungs = Score("7m 7m 7m 3p 3p 3p 8s 8s", "7m", WinSource::Discard, {OpenPung(T("2s")), OpenPung(T("5p"))});
        EXPECT_EQ(LineDoubles(pungs, ScoreKind::OnlyPungs), 3);
        ExpectFan(pungs, 3);
        ExpectFan(Score("7m 7m 7m 3p 4p 5p 8s 8s", "7m", WinSource::Discard, {OpenPung(T("2s")), OpenPung(T("5p"))}), 0);
    }

    TEST(HongKongScoreTest, OneSuitWithHonoursIsThreeFanAndWithoutThemSeven) {
        const ScoreBreakdown mixed = Score("7s 8s 9s 2s 3s 4s Rd Rd", "7s", WinSource::Discard, {OpenChow(T("1s")), OpenChow(T("4s"))});
        EXPECT_EQ(LineDoubles(mixed, ScoreKind::OneSuitWithHonours), 3);
        ExpectFan(mixed, 3);
        const ScoreBreakdown twoSuits = Score("7m 8m 9m 2s 3s 4s Rd Rd", "7m", WinSource::Discard, {OpenChow(T("1s")), OpenChow(T("4s"))});
        EXPECT_EQ(CountLines(twoSuits, ScoreKind::OneSuitWithHonours), 0);
        ExpectFan(twoSuits, 0);

        const ScoreBreakdown pure = Score(kPureOneSuitChows, "4s", WinSource::Discard, {OpenChow(T("1s"))});
        EXPECT_EQ(LineDoubles(pure, ScoreKind::OneSuitNoHonours), 7);
        ExpectFan(pure, 7);
    }

    TEST(HongKongScoreTest, LittleThreeDragonsAreFiveWithTheirTwoPungsAndGreatOnesEight) {
        const ScoreBreakdown little = Score("Gd Gd 4p 5p 6p 7m 8m 9m", "4p", WinSource::Discard, {OpenPung(T("Rd")), OpenPung(T("Wd"))});
        EXPECT_EQ(LineDoubles(little, ScoreKind::LittleThreeDragons), 3);
        EXPECT_EQ(CountLines(little, ScoreKind::DragonSet), 2);
        ExpectFan(little, 5);
        ExpectFan(Score("5p 5p 4p 5p 6p 7m 8m 9m", "4p", WinSource::Discard, {OpenPung(T("Rd")), OpenPung(T("Wd"))}), 2);

        const ScoreBreakdown great = Score("4p 5p 6p 8m 8m", "4p", WinSource::Discard, {OpenPung(T("Rd")), OpenPung(T("Wd")), OpenPung(T("Gd"))});
        EXPECT_EQ(LineDoubles(great, ScoreKind::BigThreeDragons), 5);
        EXPECT_EQ(CountLines(great, ScoreKind::LittleThreeDragons), 0);
        EXPECT_EQ(CountLines(great, ScoreKind::DragonSet), 3);
        ExpectFan(great, 8);
    }

    TEST(HongKongScoreTest, LittleFourWindsAreSixFanWithTheMixedSuitOfTheirHandAndTheOwnAndRoundWindPungsAdd) {
        const auto little = [](Wind seat, Wind round, const char* pair = "Ww Ww") {
            const String concealed = String(pair) + " 4p 5p 6p";
            return Score(concealed, "4p", WinSource::Discard, {OpenPung(T("Ew")), OpenPung(T("Sw")), OpenPung(T("Nw"))}, kNeutralBonus, seat, round);
        };
        // The page's 6 holds the mixed suit, which the row of the suits adds on its own: the pattern is 3 net of it.
        constexpr int kMixedSuit = 3;
        const ScoreBreakdown plain = little(Wind::West, Wind::West);
        EXPECT_EQ(LineDoubles(plain, ScoreKind::LittleFourWinds), 3);
        EXPECT_EQ(LineDoubles(plain, ScoreKind::OneSuitWithHonours), kMixedSuit);
        ExpectFan(plain, 6);
        ExpectFan(little(Wind::East, Wind::East), 6 + 2);
        ExpectFan(little(Wind::East, Wind::South), 6 + 2);
        // All pungs: a pung of dots for the chow.
        ExpectFan(Score("Ww Ww 5p 5p 5p", "5p", WinSource::Discard, {OpenPung(T("Ew")), OpenPung(T("Sw")), OpenPung(T("Nw"))}, kNeutralBonus, Wind::West, Wind::West), 6 + 3);
        // No fourth wind: three winds alone are no pattern.
        const ScoreBreakdown three = little(Wind::West, Wind::West, "5p 5p");
        EXPECT_EQ(CountLines(three, ScoreKind::LittleFourWinds), 0);
        ExpectFan(three, kMixedSuit);
    }

    TEST(HongKongScoreTest, GreatFourWindsAreTheLimit) {
        const ScoreBreakdown great = Score("5p 5p", "5p", WinSource::Discard, {OpenPung(T("Ew")), OpenPung(T("Sw")), OpenPung(T("Ww")), OpenPung(T("Nw"))});
        EXPECT_EQ(LineDoubles(great, ScoreKind::BigFourWinds), 13);
        EXPECT_EQ(CountLines(great, ScoreKind::LittleFourWinds), 0);
        EXPECT_GE(great.doubles, 13);
        EXPECT_EQ(great.score, 384);
    }

    TEST(HongKongScoreTest, MixedOrphansAreOneFanNetOfTheAllPungsThatAlwaysComeWithThem) {
        const ScoreBreakdown mixed = Score("Ww Ww Ww Nw Nw Nw 9p 9p", "Ww", WinSource::Discard, {OpenPung(T("1s")), OpenPung(T("9m"))}, kNeutralBonus, Wind::South, Wind::East);
        EXPECT_EQ(LineDoubles(mixed, ScoreKind::MixedOrphans), 1);
        EXPECT_EQ(LineDoubles(mixed, ScoreKind::OnlyPungs), 3);
        // The page's 4: stacked with all pungs.
        ExpectFan(mixed, 4);

        // A chow, a simple, only honours or only terminals is no mixed orphans.
        const auto without = [](const char* concealed, std::initializer_list<Meld> melds) { return Score(concealed, "Ww", WinSource::Discard, melds, kNeutralBonus, Wind::South, Wind::East); };
        EXPECT_EQ(CountLines(without("Ww Ww Ww Nw Nw Nw 9p 9p", {OpenPung(T("1s")), OpenChow(T("7m"))}), ScoreKind::MixedOrphans), 0);
        EXPECT_EQ(CountLines(without("Ww Ww Ww Nw Nw Nw 9p 9p", {OpenPung(T("5s")), OpenPung(T("9m"))}), ScoreKind::MixedOrphans), 0);
        const ScoreBreakdown honours = without("Rd Rd Rd Gd Gd Gd Wd Wd", {OpenPung(T("Ww")), OpenPung(T("Nw"))});
        EXPECT_EQ(CountLines(honours, ScoreKind::MixedOrphans), 0);
        EXPECT_EQ(LineDoubles(honours, ScoreKind::HonoursOnly), 7);
        const ScoreBreakdown terminals = without("1p 1p 1p 9p 9p 9p 1m 1m", {OpenPung(T("1s")), OpenPung(T("9s"))});
        EXPECT_EQ(CountLines(terminals, ScoreKind::MixedOrphans), 0);
        EXPECT_EQ(LineDoubles(terminals, ScoreKind::TerminalsOnly), 7);
    }

    TEST(HongKongScoreTest, AllHonoursAreSevenFanAndTenWithAllPungs) {
        // Seat and round South: the winds of the sets are no own or round wind, only the pung of dragons scores beside the pattern.
        const auto honours = [](const char* pair) {
            return Score(String(pair) + " Rd Rd Rd", "Rd", WinSource::Discard, {OpenPung(T("Ew")), OpenPung(T("Ww")), OpenPung(T("Nw"))}, kNeutralBonus, Wind::South, Wind::South);
        };
        const ScoreBreakdown all = honours("Gd Gd");
        EXPECT_EQ(LineDoubles(all, ScoreKind::HonoursOnly), 7);
        EXPECT_EQ(LineDoubles(all, ScoreKind::OnlyPungs), 3);
        EXPECT_EQ(LineDoubles(all, ScoreKind::DragonSet), 1);
        ExpectFan(all, 11);

        // The same sets with a pair of terminals are mixed orphans.
        const ScoreBreakdown mixed = honours("9p 9p");
        EXPECT_EQ(CountLines(mixed, ScoreKind::HonoursOnly), 0);
        EXPECT_EQ(LineDoubles(mixed, ScoreKind::MixedOrphans), 1);
        // The pair of dots with the honours is a mixed suit as well; the pung of dragons is a fan; the three pungs of winds are none.
        EXPECT_EQ(LineDoubles(mixed, ScoreKind::OneSuitWithHonours), 3);
        ExpectFan(mixed, 1 + 3 + 3 + 1);
    }

    TEST(HongKongScoreTest, AllTerminalsAreSevenFanAndTenWithAllPungs) {
        const ScoreBreakdown all = Score("1p 1p 1p 9p 9p 9p 1m 1m", "1p", WinSource::Discard, {OpenPung(T("1s")), OpenPung(T("9s"))});
        EXPECT_EQ(LineDoubles(all, ScoreKind::TerminalsOnly), 7);
        EXPECT_EQ(LineDoubles(all, ScoreKind::OnlyPungs), 3);
        ExpectFan(all, 10);

        const ScoreBreakdown simple = Score("1p 1p 1p 5p 5p 5p 1m 1m", "1p", WinSource::Discard, {OpenPung(T("1s")), OpenPung(T("9s"))});
        EXPECT_EQ(CountLines(simple, ScoreKind::TerminalsOnly), 0);
        ExpectFan(simple, 3);
    }

    TEST(HongKongScoreTest, FourConcealedPungsAreTenFanAndAPungOfAClaimIsOpen) {
        // No dragon, so only the pattern (6), all pungs (3) and the concealed hand (1) score.
        constexpr const char* kPungs = "2s 2s 2s 5p 5p 5p 8m 8m 8m 6p 6p 6p 4s 4s";
        const ScoreBreakdown byPairDiscard = Score(kPungs, "4s");
        EXPECT_EQ(LineDoubles(byPairDiscard, ScoreKind::FourConcealedPungs), 6);
        ExpectFan(byPairDiscard, 10);
        // The self-draw adds its own fan, as the page's winning condition.
        ExpectFan(Score(kPungs, "4s", WinSource::SelfDraw), 11);
        // The winning discard completes a pung of the hand: that pung is open, and the hand is only all pungs and concealed.
        const ScoreBreakdown open = Score(kPungs, "2s");
        EXPECT_EQ(CountLines(open, ScoreKind::FourConcealedPungs), 0);
        ExpectFan(open, 4);
        // A concealed kong is a concealed set.
        const ScoreBreakdown kong = Score("2s 2s 2s 5p 5p 5p 8m 8m 8m 4s 4s", "4s", WinSource::Discard, {ConcealedKong(T("6p"))});
        EXPECT_EQ(LineDoubles(kong, ScoreKind::FourConcealedPungs), 6);
        ExpectFan(kong, 10);
        // One claimed meld spoils it.
        EXPECT_EQ(CountLines(Score("5p 5p 5p 8m 8m 8m 6p 6p 6p 4s 4s", "4s", WinSource::SelfDraw, {OpenPung(T("2s"))}), ScoreKind::FourConcealedPungs), 0);
    }

    TEST(HongKongScoreTest, FourKongsAreTheLimit) {
        const ScoreBreakdown kongs = Score("4s 4s", "4s", WinSource::Discard, {OpenKong(T("2s")), OpenKong(T("5p")), ConcealedKong(T("8m")), OpenKong(T("Rd"))});
        EXPECT_EQ(LineDoubles(kongs, ScoreKind::FourKongs), 13);
        EXPECT_EQ(kongs.score, 384);
        const ScoreBreakdown three = Score("4s 4s", "4s", WinSource::Discard, {OpenKong(T("2s")), OpenKong(T("5p")), ConcealedKong(T("8m")), OpenPung(T("Rd"))});
        EXPECT_EQ(CountLines(three, ScoreKind::FourKongs), 0);
    }

    TEST(HongKongScoreTest, NineGatesAreTenFanWithAnyOfTheNineRanksAndNeverAlsoACommonHand) {
        // Net of the pure suit 7 and the concealed hand 1. No ninth tile lets the thirteen read as four chows and a pair: the ones and the
        // nines are three each, and a pair and a chow cannot both be made of the three of either end with one 2 and one 8.
        for (int rank = 1; rank <= 9; ++rank) {
            SCOPED_TRACE(rank);
            const String tile = Format("{}s", rank);
            const String concealed = Format("1s 1s 1s 2s 3s 4s 5s 6s 7s 8s 9s 9s 9s {}", tile);
            const ScoreBreakdown gates = Score(concealed, tile.c_str());
            EXPECT_EQ(LineDoubles(gates, ScoreKind::NineGates), 2);
            EXPECT_EQ(LineDoubles(gates, ScoreKind::OneSuitNoHonours), 7);
            EXPECT_EQ(CountLines(gates, ScoreKind::CommonHand), 0);
            ExpectFan(gates, 10);
            // The self-draw adds its own fan.
            ExpectFan(Score(concealed, tile.c_str(), WinSource::SelfDraw), 11);
        }
        // A claimed meld: the hand is no longer 1112345678999 and a tile.
        const ScoreBreakdown claimed = Score("1s 1s 1s 2s 3s 4s 5s 6s 7s 8s 9s", "5s", WinSource::SelfDraw, {OpenPung(T("9s"))});
        EXPECT_EQ(CountLines(claimed, ScoreKind::NineGates), 0);
        // One suit and no honours, but the ones are two.
        const ScoreBreakdown other = Score("1s 1s 2s 2s 2s 3s 4s 5s 6s 7s 8s 9s 9s 9s", "2s", WinSource::SelfDraw);
        EXPECT_EQ(CountLines(other, ScoreKind::NineGates), 0);
    }

    // ----- the limit rows -----

    TEST(HongKongScoreTest, ThirteenOrphansAndSevenPairsHaveTheScoreOfTheirFan) {
        ExpectLimit(Score("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd", "Gd", WinSource::SelfDraw), ScoreKind::ThirteenOrphans, 384);
        // The page's all honours, 10 fan; the seven pairs of 4 with the mixed orphans and a mixed suit is less, and the highest limit applies.
        ExpectLimit(Score("Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd Gd Gd", "Gd", WinSource::SelfDraw), ScoreKind::SevenPairsHonours, 128);
        ExpectLimit(Score("1p 1p 2p 2p 3p 3p 4p 4p 5p 5p 6p 6p 7p 7p", "7p", WinSource::SelfDraw), ScoreKind::SevenPairsOneSuit, 192);

        // Not these: an orphan of the thirteen missing, seven pairs of two suits.
        EXPECT_FALSE(Score("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd 5p Gd Gd", "Gd", WinSource::SelfDraw).limitHand.has_value());
        EXPECT_FALSE(Score("1p 1p 2p 2p 3p 3p 4p 4p 5s 5s 6s 6s 7s 7s", "7s", WinSource::SelfDraw).limitHand.has_value());
    }

    TEST(HongKongScoreTest, ALowerLimitOfTheSettingCapsALimitRowAndTheTable) {
        const auto thirteenOrphans = [](int limit) {
            ScoreInput input = Input("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd", "Gd", WinSource::SelfDraw);
            input.limit = limit;
            return ScoreSeat(input);
        };
        EXPECT_EQ(thirteenOrphans(kLimit).score, 384);
        EXPECT_EQ(thirteenOrphans(300).score, 300);
        EXPECT_EQ(thirteenOrphans(100).score, 100);

        // 10 fan is 128 points; a limit of 100 holds it, one of 500 does not. A rounding of 1 cuts at the limit itself.
        const RuleSet& rules = HongKong();
        EXPECT_EQ(TotalsOf(0, 10, 100, rules).score, 100);
        EXPECT_EQ(TotalsOf(0, 9, 100, rules).score, 96);
        EXPECT_EQ(TotalsOf(0, 13, 100, rules).score, 100);
        EXPECT_EQ(TotalsOf(0, 10, kLimit, rules).score, 128);
    }

    // ----- the bonus tiles -----

    TEST(HongKongScoreTest, AFlowerOrSeasonOfTheSeatsNumberIsOneFanEach) {
        // East's own are F1 and T1.
        const ScoreBreakdown own = Score(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))}, "F1 T1 F4");
        EXPECT_EQ(CountLines(own, ScoreKind::OwnBonus), 2);
        ExpectFan(own, 2);
        ExpectFan(Score(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))}, "F2 T3 F4"), 0);
        // South's are F2 and T2, and the round's number is worth nothing.
        ExpectFan(Score(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))}, "F2 T2 F1", Wind::South, Wind::East), 2);
        ExpectFan(Score(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))}, "F2", Wind::East, Wind::South), 0);
    }

    TEST(HongKongScoreTest, AFullSetOfFlowersOrSeasonsIsTwoInAllWithTheOwnFlowerAndFourWithBothSets) {
        const auto bonus = [](const char* tiles, Wind seat = Wind::East) { return Score(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))}, tiles, seat, Wind::East); };
        // The set is net of the own flower it always holds: 1 + 1, not 1 + 2.
        const ScoreBreakdown flowers = bonus("F1 F2 F3 F4");
        EXPECT_EQ(LineDoubles(flowers, ScoreKind::FlowerSet), 1);
        EXPECT_EQ(CountLines(flowers, ScoreKind::OwnBonus), 1);
        ExpectFan(flowers, 2);
        ExpectFan(bonus("T1 T2 T3 T4"), 2);
        ExpectFan(bonus("F1 F2 F3 F4", Wind::North), 2);
        const ScoreBreakdown both = bonus("F1 F2 F3 F4 T1 T2 T3 T4");
        EXPECT_EQ(LineDoubles(both, ScoreKind::FlowerSet), 2);
        EXPECT_EQ(CountLines(both, ScoreKind::OwnBonus), 2);
        ExpectFan(both, 4);
        // Three of each is no set; they are no other fan either (the numbers 2..4 are no seat East's).
        const ScoreBreakdown three = bonus("F2 F3 F4 T2 T3 T4");
        EXPECT_EQ(CountLines(three, ScoreKind::FlowerSet), 0);
        ExpectFan(three, 0);
    }

    TEST(HongKongScoreTest, NoFlowerOrSeasonAtAllIsOneFan) {
        const ScoreBreakdown none = Score(kPlain, "4p", WinSource::Discard, {OpenChow(T("1s"))}, "");
        EXPECT_EQ(LineDoubles(none, ScoreKind::NoBonus), 1);
        ExpectFan(none, 1);
        EXPECT_EQ(CountLines(Plain(), ScoreKind::NoBonus), 0);
    }

    // ----- concealed hands -----

    TEST(HongKongScoreTest, AConcealedHandIsOneFanOnEverySourceAndTheSelfDrawAddsItsOwn) {
        constexpr const char* kConcealed = "1s 2s 3s 4p 5p 6p 7m 8m 9m 2p 2p 2p Rd Rd";
        const ScoreBreakdown discard = Score(kConcealed, "4p");
        EXPECT_EQ(LineDoubles(discard, ScoreKind::FullyConcealed), 1);
        ExpectFan(discard, 1);
        const ScoreBreakdown drawn = Score(kConcealed, "4p", WinSource::SelfDraw);
        EXPECT_EQ(LineDoubles(drawn, ScoreKind::FullyConcealed), 1);
        ExpectFan(drawn, 2);
        // A claimed meld is not concealed.
        EXPECT_EQ(CountLines(Plain(WinSource::SelfDraw), ScoreKind::FullyConcealed), 0);
    }

    TEST(HongKongScoreTest, AConcealedKongLeavesTheHandConcealed) {
        constexpr const char* kWithKong = "1s 2s 3s 4p 5p 6p 7m 8m 9m Rd Rd";
        ExpectFan(Score(kWithKong, "4p", WinSource::Discard, {ConcealedKong(T("2p"))}), 1);
        ExpectFan(Score(kWithKong, "4p", WinSource::SelfDraw, {ConcealedKong(T("2p"))}), 2);
        // An open kong is a claimed meld.
        EXPECT_EQ(CountLines(Score(kWithKong, "4p", WinSource::Discard, {OpenKong(T("2p"))}), ScoreKind::FullyConcealed), 0);
    }

    // ----- the readings -----

    TEST(HongKongScoreTest, TheReadingWithTheMoreFanWins) {
        // 111 222 333 of one suit is three pungs or three chows: with a pung beside them the pungs are all pungs, with a chow the chows
        // are a common hand.
        const ScoreBreakdown pungs = Score("1s 1s 1s 2s 2s 2s 3s 3s 3s 7p 7p 7p 8m 8m", "8m");
        EXPECT_EQ(LineDoubles(pungs, ScoreKind::OnlyPungs), 3);
        EXPECT_EQ(CountLines(pungs, ScoreKind::CommonHand), 0);
        const ScoreBreakdown chows = Score("1s 1s 1s 2s 2s 2s 3s 3s 3s 4p 5p 6p 8m 8m", "8m");
        EXPECT_EQ(LineDoubles(chows, ScoreKind::CommonHand), 1);
        EXPECT_EQ(CountLines(chows, ScoreKind::OnlyPungs), 0);
    }

    // ----- the table -----

    TEST(HongKongScoreTest, TheTableIsTheOneOfThePageAndHoldsFromTheLastFanOn) {
        const RuleSet& rules = HongKong();
        for (int fan = 0; fan <= kLastFan; ++fan) {
            SCOPED_TRACE(fan);
            EXPECT_EQ(TotalsOf(0, fan, kLimit, rules).raw, kTable[fan]);
            EXPECT_EQ(TotalsOf(0, fan, kLimit, rules).score, kTable[fan]);
        }
        for (const int fan : {14, 17, 31, 1000, INT_MAX}) {
            SCOPED_TRACE(fan);
            EXPECT_EQ(TotalsOf(0, fan, kLimit, rules).score, kTable[kLastFan]);
        }
    }

    TEST(HongKongScoreTest, TheMinimumIsThreeFanAndTheTableIncreasesFromThere) {
        const RuleSet& rules = HongKong();
        for (int fan = 0; fan <= 40; ++fan) {
            SCOPED_TRACE(fan);
            EXPECT_EQ(TotalsOf(0, fan, kLimit, rules).score >= rules.play.minimumScore, fan >= kMinimumFan);
        }
        for (int fan = kMinimumFan; fan < kLastFan; ++fan) {
            SCOPED_TRACE(fan);
            EXPECT_LT(TotalsOf(0, fan, kLimit, rules).score, TotalsOf(0, fan + 1, kLimit, rules).score);
        }
        EXPECT_EQ(rules.play.minimumScore, kTable[kMinimumFan]);
    }

    TEST(HongKongScoreTest, TheLiteralsOfTheLimitRowsAreTheTablesValues) {
        const RuleSet& rules = HongKong();
        EXPECT_EQ(Score("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd", "Gd", WinSource::SelfDraw).score, TotalsOf(0, 13, kLimit, rules).score);
        EXPECT_EQ(Score("Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd Gd Gd", "Gd", WinSource::SelfDraw).score, TotalsOf(0, 10, kLimit, rules).score);
        EXPECT_EQ(Score("1p 1p 2p 2p 3p 3p 4p 4p 5p 5p 6p 6p 7p 7p", "7p", WinSource::SelfDraw).score, TotalsOf(0, 11, kLimit, rules).score);
    }

    TEST(HongKongScoreTest, TheWorstHandFitsTheLinesOfAScore) {
        // Eight bonus tiles, four kongs of winds and every circumstance that can hold with them.
        ScoreInput input = Input("Rd Rd", "Rd", WinSource::SelfDraw, {OpenKong(T("Ew")), OpenKong(T("Sw")), OpenKong(T("Ww")), OpenKong(T("Nw"))}, "F1 F2 F3 F4 T1 T2 T3 T4");
        input.result.loose = true;
        input.result.lastLiveTile = true;
        const ScoreBreakdown worst = ScoreSeat(input);
        EXPECT_GT(worst.lines.size(), 10u);
        EXPECT_LT(worst.lines.size(), static_cast<size_t>(kMaxHandScoreLines));
        EXPECT_EQ(worst.score, 384);
    }

    // ----- the payments -----

    namespace {

        /// What a settlement of a hand of `fan` pays: the winner holds the table's points, the others hold what a hand of theirs would.
        SeatScores Pay(Seat winner, Seat east, Seat from, WinSource source, int fan) {
            SeatScores scores{2, 1, 0, 1};
            scores[winner] = PointsOfFan(fan);
            return Settle(scores, {.winner = winner, .east = east, .from = from, .source = source}, HongKong());
        }

    }  // namespace

    TEST(HongKongScoreTest, ASelfDrawIsPaidByTheThreeOthersEachTheTableValue) {
        const SeatScores deltas = Pay(1, 0, 1, WinSource::SelfDraw, 3);
        EXPECT_EQ(deltas[1], 24);
        EXPECT_EQ(deltas[0], -8);
        EXPECT_EQ(deltas[2], -8);
        EXPECT_EQ(deltas[3], -8);
        EXPECT_EQ(Sum(deltas), 0);
    }

    TEST(HongKongScoreTest, ADiscardIsPaidByTheDiscarderAloneTwiceTheTableValue) {
        const SeatScores deltas = Pay(1, 0, 2, WinSource::Discard, 3);
        EXPECT_EQ(deltas[1], 16);
        EXPECT_EQ(deltas[2], -16);
        EXPECT_EQ(deltas[0], 0);
        EXPECT_EQ(deltas[3], 0);
        EXPECT_EQ(Sum(deltas), 0);
    }

    TEST(HongKongScoreTest, ARobbedKongIsPaidByTheSeatItWasRobbedFrom) {
        const SeatScores deltas = Pay(3, 0, 1, WinSource::RobbedKong, 4);
        EXPECT_EQ(deltas[3], 32);
        EXPECT_EQ(deltas[1], -32);
        EXPECT_EQ(deltas[0], 0);
        EXPECT_EQ(deltas[2], 0);
        EXPECT_EQ(Sum(deltas), 0);
    }

    TEST(HongKongScoreTest, EastPaysAndIsPaidAsAnySeat) {
        // East wins by a self-draw: 3 x 8 and nobody pays more.
        const SeatScores eastWins = Pay(0, 0, 0, WinSource::SelfDraw, 3);
        EXPECT_EQ(eastWins[0], 24);
        for (Seat seat = 1; seat < kSeatCount; ++seat) {
            EXPECT_EQ(eastWins[seat], -8) << seat;
        }
        // East discards, another seat wins: 2 x 8, not doubled for East.
        const SeatScores eastDiscards = Pay(2, 0, 0, WinSource::Discard, 3);
        EXPECT_EQ(eastDiscards[0], -16);
        EXPECT_EQ(eastDiscards[2], 16);
        // East is no more paid by a self-draw of another seat than the others.
        const SeatScores eastPays = Pay(2, 0, 2, WinSource::SelfDraw, 3);
        EXPECT_EQ(eastPays[0], -8);
        EXPECT_EQ(eastPays[1], -8);
        EXPECT_EQ(eastPays[3], -8);
    }

    TEST(HongKongScoreTest, ADrawnHandPaysNothing) {
        const SeatScores deltas = Settle({2, 1, 0, 1}, {.winner = kNoSeat, .east = 0, .from = kNoSeat, .source = WinSource::SelfDraw}, HongKong());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(deltas[seat], 0) << seat;
        }
    }

    TEST(HongKongScoreTest, ThirteenFanPayTheLimitOfTheTableAndStayInsideTheMaximumPayment) {
        const SeatScores drawn = Pay(2, 0, 2, WinSource::SelfDraw, 13);
        EXPECT_EQ(drawn[2], 1152);
        EXPECT_EQ(drawn[0], -384);
        EXPECT_EQ(Sum(drawn), 0);
        const SeatScores discarded = Pay(2, 0, 3, WinSource::Discard, 13);
        EXPECT_EQ(discarded[2], 768);
        EXPECT_EQ(discarded[3], -768);
        EXPECT_LE(768, kMaxPayment);
        EXPECT_LE(2 * PointsOfFan(100), kMaxPayment);
    }

}  // namespace BECore::Mahjong::Tests
