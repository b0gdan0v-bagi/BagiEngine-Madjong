#include <Common/Require.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/ScoreReading.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// The facts of a hand that riichi rules read: the wait of a reading, the dora, and what the order of the moves says of a win.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Three chows that end a suit or lie inside one, a pung and a pair: one decomposition, a place for every wait.
        constexpr const char* kEveryWait = "1p 2p 3p 7p 8p 9p 2m 3m 4m 5s 5s 5s Rd Rd";

        ScoreHandFacts Facts(const ScoreInput& input) {
            ScoreHandFacts facts;
            FillScoreHandFacts(input, BECore::Tests::Require(ScoreTableOf(input.rules)), facts);
            return facts;
        }

        ScoreInput Winner(const char* concealed, const char* winningTile, WinSource source, bool waitShapes) {
            ScoreInput input = MakeWinnerInput(concealed, winningTile, source);
            input.rules.waitShapes = waitShapes;
            return input;
        }

        int OpenSets(const ScoreReadingFacts& reading) {
            return static_cast<int>(eastl::count_if(reading.sets.begin(), reading.sets.end(), [](const ScoreSetFacts& set) { return !set.concealed; }));
        }

        // ----- the positions of the moves -----

        /// Seat 0 waits on 1s and 4s. No seat holds two of an honour, so a drawn honour discarded opens no window.
        FixedWallSpec WaitingSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 2p 3p 4p 5p 6p 7p 8p 9p 2s 3s 5m 5m";
            spec.hands[1] = "4s 4s 1m 4m 7m 1s 7s Ew Sw Ww Nw Rd Wd";
            spec.hands[2] = "1m 4m 7m 1s 7s 9s Ew Sw Ww Nw Rd Wd Gd";
            spec.hands[3] = "2m 8m 1s 6s 9s 1p 4p 7p Ew Sw Ww Nw Gd";
            return spec;
        }

        HandModel Begin(const FixedWallSpec& spec, Seat east = kSeat0) {
            MahjongSettings settings;
            settings.rules.play.callingRequired = false;
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, east), MakeSeatWinds(east), Wind::East).has_value());
            return model;
        }

        /// The current seat discards `tile` and, where that opens a window, every seat in it passes.
        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        ScoreInput SelfDrawOfSeat0(HandModel& model) {
            EXPECT_EQ(model.CurrentSeat(), kSeat0);
            EXPECT_TRUE(model.DeclareWin(kSeat0).has_value());
            return MakeWinInput(model, BECore::Tests::Require(model.Result()));
        }

        ScoreInput ClaimOfSeat0(HandModel& model) {
            EXPECT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
            return MakeWinInput(model, BECore::Tests::Require(model.Result()));
        }

    }  // namespace

    // ----- the wait -----

    TEST(RiichiFactsTest, EachPlaceOfTheWinningTileSaysItsWait) {
        const Pair<const char*, WaitShape> waits[] = {{"1p", WaitShape::Ryanmen}, {"3p", WaitShape::Penchan}, {"7p", WaitShape::Penchan}, {"9p", WaitShape::Ryanmen}, {"2m", WaitShape::Ryanmen},
                                                      {"3m", WaitShape::Kanchan}, {"4m", WaitShape::Ryanmen}, {"5s", WaitShape::Shanpon}, {"Rd", WaitShape::Tanki}};
        for (const auto& [tile, wait] : waits) {
            const ScoreHandFacts drawn = Facts(Winner(kEveryWait, tile, WinSource::SelfDraw, true));
            ASSERT_EQ(drawn.readings.size(), 1u) << tile;
            EXPECT_EQ(drawn.readings[0].wait, wait) << tile;
            EXPECT_EQ(OpenSets(drawn.readings[0]), 0) << tile;

            const ScoreHandFacts claimed = Facts(Winner(kEveryWait, tile, WinSource::Discard, true));
            ASSERT_EQ(claimed.readings.size(), 1u) << tile;
            EXPECT_EQ(claimed.readings[0].wait, wait) << tile;
            EXPECT_EQ(OpenSets(claimed.readings[0]), wait == WaitShape::Tanki ? 0 : 1) << tile;
        }
    }

    TEST(RiichiFactsTest, ASelfDrawIsReadPerPlaceOnlyWithTheSwitch) {
        // The 3m ends the chow 123 or makes the pair.
        constexpr const char* kTwoPlaces = "1m 2m 3m 3m 3m 1p 2p 3p 4p 5p 6p 7s 8s 9s";
        const ScoreHandFacts on = Facts(Winner(kTwoPlaces, "3m", WinSource::SelfDraw, true));
        ASSERT_EQ(on.readings.size(), 2u);
        EXPECT_EQ(on.readings[0].wait, WaitShape::Penchan);
        EXPECT_EQ(on.readings[1].wait, WaitShape::Tanki);

        const ScoreHandFacts off = Facts(Winner(kTwoPlaces, "3m", WinSource::SelfDraw, false));
        ASSERT_EQ(off.readings.size(), 1u);
        EXPECT_EQ(off.readings[0].wait, WaitShape::None);
        const ScoreHandFacts claimed = Facts(Winner(kTwoPlaces, "3m", WinSource::Discard, false));
        ASSERT_EQ(claimed.readings.size(), 2u);
        EXPECT_EQ(claimed.readings[0].wait, WaitShape::None);
        EXPECT_EQ(claimed.readings[1].wait, WaitShape::None);
    }

    // ----- dora -----

    TEST(RiichiFactsTest, EveryIndicatorCountsTheHeldTilesAfterIt) {
        ScoreInput input = MakeInput("1p 1s 2s 3s Ew Rd Wd Gd Gd", {ConcealedKong(T("9p"))});
        // 8p twice: the four of the kong count for each.
        input.doraIndicators = {T("8p"), T("8p")};
        input.uraIndicators = {T("2s")};
        ScoreHandFacts facts = Facts(input);
        EXPECT_EQ(facts.dora, 8);
        EXPECT_EQ(facts.uraDora, 1);

        // Each cycle wraps: 9 to 1, North to East, green to red; red gives white and white green.
        input.doraIndicators = {T("9p"), T("Nw"), T("Gd")};
        input.uraIndicators = {T("Rd"), T("Wd")};
        facts = Facts(input);
        EXPECT_EQ(facts.dora, 3);
        EXPECT_EQ(facts.uraDora, 3);
    }

    TEST(RiichiFactsTest, TheRedFivesHeldAreCountedWhereverTheyLie) {
        Meld chow = OpenChow(T("4s"));
        chow.red = true;
        Meld kong = ConcealedKong(T("5m"));
        kong.red = true;
        ScoreInput input = MakeInput("0p 5p 1s 2s 3s Ew Ew", {chow, kong});
        EXPECT_EQ(Facts(input).redDora, 3);
        EXPECT_EQ(Facts(MakeInput("5p 5p 1s 2s 3s Ew Ew", {OpenChow(T("4s")), ConcealedKong(T("5m"))})).redDora, 0);

        // A red indicator points at the six, and the red five an indicator points at counts both times.
        input.doraIndicators = {T("4p")};
        input.uraIndicators = {T("0s")};
        const ScoreHandFacts facts = Facts(input);
        EXPECT_EQ(facts.dora, 2);
        EXPECT_EQ(facts.uraDora, 1);
        EXPECT_EQ(facts.redDora, 3);
    }

    // ----- what the moves say -----

    TEST(RiichiFactsTest, TheDealersFirstDrawAndASeatsFirstDrawAreTheFirstTurn) {
        FixedWallSpec spec = WaitingSpec();
        spec.live = "1s";
        HandModel dealt = Begin(spec);
        EXPECT_TRUE(SelfDrawOfSeat0(dealt).firstTurn);

        spec.live = "Ew 1s";
        HandModel second = Begin(spec, kSeat3);
        Discard(second, "Ew");
        EXPECT_TRUE(SelfDrawOfSeat0(second).firstTurn);
    }

    TEST(RiichiFactsTest, AnOwnDiscardOrACallEndsTheFirstTurn) {
        FixedWallSpec spec = WaitingSpec();
        spec.live = "Rd Wd Gd Ww 1s";
        HandModel discarded = Begin(spec);
        for (const char* tile : {"Rd", "Wd", "Gd", "Ww"}) {
            Discard(discarded, tile);
        }
        EXPECT_FALSE(SelfDrawOfSeat0(discarded).firstTurn);

        // North discards a 4s that South takes for a pung.
        spec.live = "4s Rd Wd 1s";
        HandModel called = Begin(spec, kSeat3);
        ASSERT_TRUE(called.Discard(kSeat3, T("4s")).has_value());
        ASSERT_TRUE(called.Pass(kSeat0).has_value());
        ASSERT_TRUE(called.Claim(kSeat1, ClaimKind::Pung).has_value());
        Discard(called, "Ew");
        Discard(called, "Rd");
        Discard(called, "Wd");
        // A sampled world and an analyzed position have the melds and no moves.
        HandState state = called.Capture();
        state.moves.clear();
        HandModel rebuilt = BECore::Tests::Require(HandModel::Restore(std::move(state)));
        EXPECT_FALSE(SelfDrawOfSeat0(rebuilt).firstTurn);
        EXPECT_FALSE(SelfDrawOfSeat0(called).firstTurn);
    }

    TEST(RiichiFactsTest, ADeclarationWithTheFirstDiscardIsDoubleAndTheNextWinIsOneShot) {
        FixedWallSpec spec = WaitingSpec();
        spec.live = "Rd Wd Gd Ww 1s";
        HandModel drawn = Begin(spec);
        Discard(drawn, "Rd", true);
        for (const char* tile : {"Wd", "Gd", "Ww"}) {
            Discard(drawn, tile);
        }
        const ScoreInput byDraw = SelfDrawOfSeat0(drawn);
        EXPECT_TRUE(byDraw.doubleCalling);
        EXPECT_TRUE(byDraw.ippatsu);
        EXPECT_FALSE(byDraw.firstTurn);

        spec.live = "Rd 1s";
        HandModel discarded = Begin(spec);
        Discard(discarded, "Rd", true);
        ASSERT_TRUE(discarded.Discard(kSeat1, T("1s")).has_value());
        const ScoreInput byClaim = ClaimOfSeat0(discarded);
        EXPECT_TRUE(byClaim.doubleCalling);
        EXPECT_TRUE(byClaim.ippatsu);
        EXPECT_FALSE(byClaim.lastDiscard);
    }

    TEST(RiichiFactsTest, ALaterDeclarationIsNotDoubleAndAFurtherOwnDiscardEndsTheOneShot) {
        FixedWallSpec spec = WaitingSpec();
        spec.live = "Rd Wd Gd Ww Nw Ew Rd Wd 1s";
        HandModel late = Begin(spec);
        for (const char* tile : {"Rd", "Wd", "Gd", "Ww"}) {
            Discard(late, tile);
        }
        Discard(late, "Nw", true);
        for (const char* tile : {"Ew", "Rd", "Wd"}) {
            Discard(late, tile);
        }
        const ScoreInput input = SelfDrawOfSeat0(late);
        EXPECT_FALSE(input.doubleCalling);
        EXPECT_TRUE(input.ippatsu);

        HandModel kept = Begin(spec);
        Discard(kept, "Rd", true);
        for (const char* tile : {"Wd", "Gd", "Ww", "Nw", "Ew", "Rd", "Wd"}) {
            Discard(kept, tile);
        }
        EXPECT_FALSE(SelfDrawOfSeat0(kept).ippatsu);
    }

    TEST(RiichiFactsTest, AClaimOrAKongEndsTheOneShot) {
        // West discards a 4s that South takes for a pung.
        FixedWallSpec spec = WaitingSpec();
        spec.live = "Rd Wd 4s Ww Gd 1s";
        HandModel claimed = Begin(spec);
        Discard(claimed, "Rd", true);
        Discard(claimed, "Wd");
        ASSERT_TRUE(claimed.Discard(kSeat2, T("4s")).has_value());
        ASSERT_TRUE(claimed.Pass(kSeat0).has_value());
        ASSERT_TRUE(claimed.Claim(kSeat1, ClaimKind::Pung).has_value());
        Discard(claimed, "Ew");
        Discard(claimed, "Ww");
        Discard(claimed, "Gd");
        EXPECT_FALSE(SelfDrawOfSeat0(claimed).ippatsu);

        spec.hands[1] = "Nw Nw Nw 1m 4m 7m 1s 7s Ew Sw Ww Rd Wd";
        spec.hands[2] = "1m 4m 7m 1s 7s 9s Ew Sw Ww 2p Rd Wd Gd";
        spec.hands[3] = "2m 8m 1s 6s 9s 1p 4p 7p Ew Sw Ww 3m Gd";
        spec.live = "Rd Nw Wd Gd 1s";
        spec.loose = "Ew";
        HandModel kong = Begin(spec);
        Discard(kong, "Rd", true);
        ASSERT_TRUE(kong.DeclareConcealedKong(kSeat1, T("Nw")).has_value());
        Discard(kong, "Ew");
        Discard(kong, "Wd");
        Discard(kong, "Gd");
        const ScoreInput input = SelfDrawOfSeat0(kong);
        EXPECT_FALSE(input.ippatsu);
        EXPECT_TRUE(input.doubleCalling) << "a kong after the declaration leaves it double";
    }

    TEST(RiichiFactsTest, TheKongThatIsRobbedDoesNotEndTheOneShot) {
        // East lets its winning 4s go, South takes it for a pung and later draws the fourth.
        FixedWallSpec spec = WaitingSpec();
        spec.live = "4s Rd Wd Gd 4s";
        HandModel model = Begin(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("4s")).has_value());
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
        Discard(model, "Ew");
        Discard(model, "Rd");
        Discard(model, "Wd");
        Discard(model, "Gd", true);
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("4s")).has_value());
        const ScoreInput input = ClaimOfSeat0(model);
        EXPECT_EQ(input.result.source, WinSource::RobbedKong);
        EXPECT_TRUE(input.ippatsu);
        EXPECT_FALSE(input.doubleCalling) << "a claim before the declaration";
    }

    TEST(RiichiFactsTest, TheDiscardAfterTheLastLiveTileIsTheLastDiscard) {
        FixedWallSpec spec = WaitingSpec();
        spec.live = "Rd 1s";
        spec.liveAfterDeal = 2;
        HandModel model = Begin(spec);
        Discard(model, "Rd");
        ASSERT_TRUE(model.Discard(kSeat1, T("1s")).has_value());
        const ScoreInput input = ClaimOfSeat0(model);
        EXPECT_TRUE(input.lastDiscard);
        EXPECT_FALSE(input.ippatsu) << "no declaration";
    }

    // ----- the formulas -----

    TEST(RiichiFactsTest, AFormulaReadsTheNewFacts) {
        ScoreInput input = Winner(kEveryWait, "3m", WinSource::SelfDraw, true);
        input.rules = ClassicWithTable(R"(<winner>
            <line kind="NoBonus" points="hand.dora * 100 + hand.uraDora"/>
            <line kind="CommonHand" when="hand.ippatsu &amp;&amp; hand.doubleCalling &amp;&amp; hand.firstTurn &amp;&amp; hand.lastDiscard" points="1"/>
        </winner><shape><line kind="FlowerSet" when="reading.wait == Kanchan" points="6"/></shape>)");
        input.rules.waitShapes = true;
        input.doraIndicators = {T("4s")};
        input.uraIndicators = {T("Gd")};
        input.ippatsu = input.doubleCalling = input.firstTurn = input.lastDiscard = true;
        const ScoreBreakdown score = ScoreSeat(input);
        EXPECT_EQ(LinePoints(score, ScoreKind::NoBonus), 302);
        EXPECT_EQ(LinePoints(score, ScoreKind::CommonHand), 1);
        EXPECT_EQ(LinePoints(score, ScoreKind::FlowerSet), 6);
    }

}  // namespace BECore::Mahjong::Tests
