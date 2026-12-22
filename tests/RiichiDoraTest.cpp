#include <Common/Require.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/ScoreReading.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// The dora indicators of a hand under `RuleSet::doraWall`: when they open, the kongs the wall allows, what a win and a view see.
namespace BECore::Mahjong::Tests {

    namespace {

        MahjongSettings Settings() {
            MahjongSettings settings;
            settings.rules.doraWall = true;
            settings.rules.play.callingRequired = false;
            return settings;
        }

        HandModel Begin(const FixedWallSpec& spec) {
            HandModel model;
            EXPECT_TRUE(model.Begin(Settings(), MakeFixedWall(spec, false, kSeat0, kDoraWallShape), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        Vector<int> Open(const HandModel& model) {
            const DoraIndicators indicators = model.OpenDoraIndicators();
            return TileIds(Vector<Tile>(indicators.begin(), indicators.end()));
        }

        int Pending(const HandModel& model) {
            return model.Capture().pendingIndicators;
        }

        /// The dora the winner of a finished hand holds.
        int DoraOfWinner(const HandModel& model) {
            const ScoreInput input = MakeWinInput(model, BECore::Tests::Require(model.Result()));
            ScoreHandFacts facts;
            FillScoreHandFacts(input, BECore::Tests::Require(ScoreTableOf(input.rules)), facts);
            return facts.dora;
        }

        /// The current seat discards `tile` and every seat of a window passes.
        void Discard(HandModel& model, const char* tile) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile)).has_value()) << tile;
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// East draws a red dragon that South holds three of; West waits on 6p and 9p.
        FixedWallSpec ClaimedKongSpec(const char* replacements, const char* dora) {
            FixedWallSpec spec;
            spec.hands[0] = "1m 4m 7m 1s 4s 7s Ew Sw Ww Nw 9m 9m 1p";
            spec.hands[1] = "Rd Rd Rd 1m 2m 3m 4m 5m 6m 7s 8s 9s 5p";
            spec.hands[2] = "1s 2s 3s 4s 5s 6s 1p 2p 3p 7p 8p 2m 2m";
            spec.hands[3] = "2s 3s 5s 6s 1p 4p 4p 7p Ew Sw Ww Nw 9s";
            spec.live = "Rd";
            spec.loose = replacements;
            spec.dora = dora;
            return spec;
        }

        /// South takes East's 6p for a pung and draws the fourth a round later.
        HandModel UpToTheAddedKong(const char* replacements, const char* dora) {
            FixedWallSpec spec = ClaimedKongSpec(replacements, dora);
            spec.hands[1] = "6p 6p 1m 2m 3m 4m 5m 6m 7s 8s 9s 5p Ww";
            spec.live = "6p Rd Wd Gd 6p";
            HandModel model = Begin(spec);
            EXPECT_TRUE(model.Discard(kSeat0, T("6p")).has_value());
            EXPECT_TRUE(model.Pass(kSeat2).has_value());
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            Discard(model, "Ww");
            Discard(model, "Rd");
            Discard(model, "Wd");
            Discard(model, "Gd");
            EXPECT_TRUE(model.UpgradeKong(kSeat1, T("6p")).has_value());
            return model;
        }

        /// East holds three quads and draws the fourth copy of the first; the replacements complete a fourth quad.
        FixedWallSpec FourKongsSpec() {
            FixedWallSpec spec;
            spec.hands[0] = "1p 1p 1p 2p 2p 2p 3p 3p 3p 4p 4p 4p 9s";
            spec.hands[1] = "5s 5s 5s 6m 6m 6m 1m 2m 3m Ew Sw Ww Nw";
            spec.hands[2] = "1s 4s 7s 1m 4m 7m 6p 5p 9p Ew Sw Ww Nw";
            spec.hands[3] = "1s 4s 7s 1m 4m 7m 5p 9p Rd Wd Gd 8s 2s";
            spec.live = "1p 6m";
            spec.loose = "2p 3p 4p 5s";
            return spec;
        }

        HandModel AfterFourKongs() {
            HandModel model = Begin(FourKongsSpec());
            for (const char* tile : {"1p", "2p", "3p", "4p"}) {
                EXPECT_TRUE(model.DeclareConcealedKong(kSeat0, T(tile)).has_value()) << tile;
            }
            return model;
        }

        bool Lists(const HandModel& model, Seat seat, ActionKind kind) {
            const Vector<HandAction> actions = model.LegalActions(seat);
            return eastl::any_of(actions.begin(), actions.end(), [kind](const HandAction& action) { return action.kind == kind; });
        }

        bool ListsKongClaim(const HandModel& model, Seat seat) {
            const Vector<ClaimOption> claims = model.LegalClaims(seat);
            return eastl::find(claims.begin(), claims.end(), ClaimOption{ClaimKind::Kong, Tile{}}) != claims.end();
        }

        void ExpectRefused(const HandState& state, StringView what) {
            const std::expected<HandModel, String> restored = HandModel::Restore(state);
            ASSERT_FALSE(restored.has_value()) << ToStd(String(what));
            EXPECT_NE(restored.error().find(String(what)), String::npos) << restored.error().c_str();
        }

    }  // namespace

    TEST(RiichiDoraTest, TheDealOpensOneIndicator) {
        FixedWallSpec spec = ClaimedKongSpec("", "Nw");
        spec.ura = "Ww";
        const HandModel model = Begin(spec);
        EXPECT_EQ(Open(model), TileIds("Nw"));
        const DoraIndicators ura = model.UraIndicators();
        ASSERT_EQ(ura.size(), 1u);
        EXPECT_EQ(ura[0], T("Ww"));

        const HandModel classic = MakeModel(MakeSampleSpec());
        EXPECT_TRUE(classic.OpenDoraIndicators().empty());
        EXPECT_TRUE(classic.UraIndicators().empty());
    }

    TEST(RiichiDoraTest, AConcealedKongOpensAtOnceAndItsReplacementWinCountsIt) {
        FixedWallSpec spec = ClaimedKongSpec("5s", "Nw 4s");
        spec.hands[0] = "1p 1p 1p 2p 3p 4p 5m 6m 7m 7s 8s 9s 5s";
        spec.hands[2] = "1s 2s 3s 4s 6p 6s 2p 3p 7p 8p 2m 2m 9p";
        spec.hands[3] = "2s 3s 5s 6s 3m 4p 4p 7p Ew Sw Ww Nw 9s";
        spec.live = "1p";
        HandModel model = Begin(spec);
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("1p")).has_value());
        EXPECT_EQ(Open(model), TileIds("Nw 4s"));
        EXPECT_EQ(Pending(model), 0);
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());
        EXPECT_EQ(DoraOfWinner(model), 2);
        EXPECT_TRUE(MakeWinInput(model, *model.Result()).uraIndicators.empty()) << "the winner declared nothing";
    }

    TEST(RiichiDoraTest, AClaimedKongOpensAfterTheDiscard) {
        HandModel drawn = Begin(ClaimedKongSpec("5p", "Nw 4p"));
        ASSERT_TRUE(drawn.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(drawn.Claim(kSeat1, ClaimKind::Kong).has_value());
        EXPECT_EQ(Open(drawn), TileIds("Nw"));
        EXPECT_EQ(Pending(drawn), 1);
        ASSERT_TRUE(drawn.DeclareWin(kSeat1).has_value());
        EXPECT_EQ(DoraOfWinner(drawn), 0) << "a win on the replacement does not count the waiting indicator";

        HandModel discarded = Begin(ClaimedKongSpec("9p", "Nw 8p"));
        ASSERT_TRUE(discarded.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(discarded.Claim(kSeat1, ClaimKind::Kong).has_value());
        ASSERT_TRUE(discarded.Discard(kSeat1, T("9p")).has_value());
        ASSERT_EQ(discarded.GetPhase(), Phase::Claim);
        EXPECT_EQ(Open(discarded), TileIds("Nw 8p"));
        EXPECT_EQ(Pending(discarded), 0);
        ASSERT_TRUE(discarded.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(DoraOfWinner(discarded), 1);
    }

    TEST(RiichiDoraTest, AnAddedKongOpensAfterTheDiscard) {
        HandModel model = UpToTheAddedKong("9p", "Nw 8p");
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        EXPECT_EQ(Open(model), TileIds("Nw"));
        EXPECT_EQ(Pending(model), 0) << "the kong is not made yet";
        ASSERT_TRUE(model.Pass(kSeat2).has_value());
        EXPECT_EQ(Open(model), TileIds("Nw"));
        EXPECT_EQ(Pending(model), 1);
        ASSERT_TRUE(model.Discard(kSeat1, T("9p")).has_value());
        EXPECT_EQ(Open(model), TileIds("Nw 8p"));
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(DoraOfWinner(model), 1);
    }

    TEST(RiichiDoraTest, ARobbedKongOpensNothing) {
        HandModel model = UpToTheAddedKong("9p", "Nw 8p");
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Open(model), TileIds("Nw"));
        EXPECT_EQ(Pending(model), 0);
        EXPECT_TRUE(HandModel::Restore(model.Capture()).has_value());
    }

    TEST(RiichiDoraTest, ASecondKongOpensTheWaitingIndicatorBeforeItsReplacement) {
        FixedWallSpec spec = ClaimedKongSpec("Gd 5p", "Nw 4p 6s");
        spec.hands[1] = "Rd Rd Rd Gd Gd Gd 1m 2m 3m 7s 8s 9s 5p";
        HandModel model = Begin(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Kong).has_value());
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat1, T("Gd")).has_value());
        EXPECT_EQ(Open(model), TileIds("Nw 4p 6s"));
        EXPECT_EQ(Pending(model), 0);
        ASSERT_TRUE(model.DeclareWin(kSeat1).has_value());
        EXPECT_EQ(DoraOfWinner(model), 3) << "both 5p by the first kong's indicator, 7s by the second's";
    }

    TEST(RiichiDoraTest, NoKongIsOfferedAfterTheFourth) {
        HandModel model = AfterFourKongs();
        EXPECT_EQ(model.OpenDoraIndicators().size(), kMostDoraIndicators);
        ASSERT_TRUE(model.Discard(kSeat0, T("5s")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        EXPECT_FALSE(model.LegalClaims(kSeat1).empty());
        EXPECT_FALSE(ListsKongClaim(model, kSeat1));
        EXPECT_EQ(Error(model.Claim(kSeat1, ClaimKind::Kong)), HandError::IllegalClaim);
        ASSERT_TRUE(model.Pass(kSeat1).has_value());
        ASSERT_EQ(model.CurrentSeat(), kSeat1);
        EXPECT_FALSE(Lists(model, kSeat1, ActionKind::ConcealedKong));
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat1, T("6m"))), HandError::IllegalKong);
    }

    TEST(RiichiDoraTest, NoKongIsOfferedAfterTheLastLiveTile) {
        FixedWallSpec spec = FourKongsSpec();
        spec.hands[0] = "1p 1p 1p 2p 3p 4p 5m 6m 7m 7s 8s 9s 5s";
        spec.hands[1] = "5s 5s 5s 6m 6m 6m 1m 2m 3m Ew Sw Ww Nw";
        spec.live = "1p";
        spec.loose = "";
        spec.liveAfterDeal = 1;
        HandModel model = Begin(spec);
        ASSERT_EQ(model.GetWall().LiveCount(), 0u);
        EXPECT_FALSE(Lists(model, kSeat0, ActionKind::ConcealedKong));
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, T("1p"))), HandError::IllegalKong);
        ASSERT_TRUE(model.Discard(kSeat0, T("5s")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        EXPECT_FALSE(model.LegalClaims(kSeat1).empty());
        EXPECT_FALSE(ListsKongClaim(model, kSeat1));
    }

    TEST(RiichiDoraTest, OnlyADeclaredWinnerSeesTheUraIndicators) {
        FixedWallSpec spec = ClaimedKongSpec("", "Nw");
        spec.hands[0] = "1p 2p 3p 4p 5p 6p 7p 8p 9p 2s 3s 5m 5m";
        spec.hands[1] = "4s 4s 1m 4m 7m 1s 7s Ew Sw Ww Nw Rd Wd";
        spec.live = "Gd";
        spec.ura = "Ww";
        for (const bool declare : {false, true}) {
            HandModel model = Begin(spec);
            ASSERT_TRUE(model.Discard(kSeat0, T("Gd"), declare).has_value());
            ASSERT_TRUE(model.Discard(kSeat1, T("1s")).has_value());
            ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
            const ScoreInput input = MakeWinInput(model, BECore::Tests::Require(model.Result()));
            EXPECT_EQ(input.doraIndicators.size(), 1u);
            EXPECT_EQ(input.uraIndicators.size(), declare ? 1u : 0u);
        }
    }

    TEST(RiichiDoraTest, AHandWithAWaitingIndicatorIsRestored) {
        HandModel model = Begin(ClaimedKongSpec("9p", "Nw 8p"));
        ASSERT_TRUE(model.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Kong).has_value());
        const HandState waiting = model.Capture();
        HandModel restored = BECore::Tests::Require(HandModel::Restore(waiting));
        EXPECT_EQ(Open(restored), Open(model));
        EXPECT_EQ(Pending(restored), 1);
        for (HandModel* copy : {&model, &restored}) {
            ASSERT_TRUE(copy->Discard(kSeat1, T("9p")).has_value());
            EXPECT_EQ(Open(*copy), TileIds("Nw 8p"));
        }

        HandState state = waiting;
        state.openIndicators = 0;
        state.pendingIndicators = 2;
        ExpectRefused(state, "0 indicators are open and 2 wait");
        state = waiting;
        state.pendingIndicators = 0;
        ExpectRefused(state, "1 indicators are open and 0 wait");
        state = waiting;
        state.settings.rules.doraWall = false;
        ExpectRefused(state, "the loose reserve holds");

        state = model.Capture();
        ASSERT_EQ(state.phase, Phase::Claim);
        state.openIndicators = 1;
        state.pendingIndicators = 1;
        ExpectRefused(state, "an indicator waits in a claim window");

        state = MakeModel(MakeSampleSpec()).Capture();
        state.openIndicators = 1;
        ExpectRefused(state, "the rules have no indicators");
    }

    TEST(RiichiDoraTest, AFifthKongIsNotRestored) {
        HandState state = AfterFourKongs().Capture();
        ASSERT_TRUE(HandModel::Restore(state).has_value());
        PlayerHand& south = state.hands[kSeat1];
        for (int copy = 0; copy < kCopiesPerTile - 1; ++copy) {
            ASSERT_TRUE(south.RemoveConcealed(T("6m")));
        }
        south.melds.push_back(ConcealedKong(T("6m")));
        const auto fourth = eastl::find(state.live.begin(), state.live.end(), T("6m"));
        ASSERT_NE(fourth, state.live.end());
        state.live.erase(fourth);
        ExpectRefused(state, "5 kongs are on the table");
    }

    TEST(RiichiDoraTest, ClosedIndicatorsAreInNoView) {
        const HandModel one = Begin(ClaimedKongSpec("", "Nw 4p 6s"));
        FixedWallSpec spec = ClaimedKongSpec("", "Nw 8s 8s 9p 9p");
        spec.ura = "Wd Wd";
        const HandModel other = Begin(spec);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const TableView view = MakeTableView(one, seat);
            EXPECT_EQ(view, MakeTableView(other, seat)) << "seat " << seat;
            ASSERT_EQ(view.doraIndicators.size(), 1u);
            EXPECT_EQ(view.doraIndicators[0], T("Nw"));
        }
        // The open one is one more copy every seat sees: East holds one Nw, West none.
        EXPECT_EQ(MakeTableView(one, kSeat0).visible[T("Nw").Id()], 2);
        EXPECT_EQ(MakeTableView(one, kSeat2).visible[T("Nw").Id()], 1);
    }

}  // namespace BECore::Mahjong::Tests
