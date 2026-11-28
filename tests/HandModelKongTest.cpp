#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Tile.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>

/**
 * The two kongs of a seat's own turn (the open kong of a claim has `HandModelClaimTest`) and the robbing window. Pure logic: no
 * engine services.
 *
 * The hands below are built so that a discard opens a window only where a test means it to: no two equal tiles in the hands of
 * different seats that a lap could discard, and the laps discard honours.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr size_t kTilesInHand = static_cast<size_t>(kDealtTiles);
        constexpr size_t kTilesInKong = static_cast<size_t>(kCopiesPerTile);
        constexpr size_t kMeldedByKong = 3;

        // With `kQuiet1`, the quiet hands of the other seats: no pair, and none of the tiles of East's kongs.
        constexpr const char* kKongQuiet2 = "3p 6p 9p 3s 6s 9s 3m 6m 9m Ww Nw Rd Wd";
        constexpr const char* kKongQuiet3 = "3p 6p 9p 3s 6s 9s 3m 6m 9m Ww Nw Rd Gd";

        // East holds three east winds and draws the fourth.
        constexpr const char* kEastKong = "Ew Ew Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Gd";
        constexpr const char* kEast = "Ew";
        constexpr const char* kLoose = "8p";

        // East waits on the red dragon (a pair wait) with three east winds in hand and declares on its first discard.
        constexpr const char* kWaitingEast = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
        constexpr const char* kWaitingTile = "Rd";
        constexpr const char* kFirstDiscard = "9p";

        FixedWallSpec KongQuietSpec() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = kEastKong;
            spec.hands[kSeat1] = kQuiet1;
            spec.hands[kSeat2] = kKongQuiet2;
            spec.hands[kSeat3] = kKongQuiet3;
            return spec;
        }

        /// The tiles of a hand as the model counts them: the concealed ones and three for each meld, so that it is 14 for the seat to
        /// act and 13 for the others whatever the kongs.
        size_t HeldTiles(const PlayerHand& hand) {
            return hand.concealed.size() + kMeldedByKong * hand.melds.size();
        }

        // ----- the concealed kong -----

        // East draws the fourth east wind at once; the loose tile it gets after the kong is `kLoose`.
        FixedWallSpec ConcealedKongSpec() {
            FixedWallSpec spec = KongQuietSpec();
            spec.live = kEast;
            spec.loose = Format("{} 4s", kLoose);
            return spec;
        }

        // ----- the upgraded kong -----

        constexpr const char* kFifth = "5p";
        constexpr const char* kUpgradeLoose = "9m";  // the first loose tile of `OpenPungSpec`

        // A second lap after seat 1 has declined the upgrade: it discards 8p, the others draw and discard Rd Gd Wd (no window opens),
        // and seat 1 draws Nw, which is no fourth 5p. `UpgradeLapsSpec` lays these tiles after the first lap unless it is given none.
        constexpr const char* kSecondLap = "8p Rd Gd Wd";
        constexpr const char* kNextDraw = "Nw";
        constexpr const char* kSecondLapDraws = "Rd Gd Wd Nw";

        /// `OpenPungSpec` with seats 2 and 3 waiting on the 5p, `lastDraw` in place of the fourth 5p and the second lap after it.
        FixedWallSpec UpgradeLapsSpec(const char* lastDraw = kFifth, const char* secondLapDraws = kSecondLapDraws) {
            FixedWallSpec spec = OpenPungSpec(kSeat1Hand, kSeat2Waits, kSeat3Waits);
            spec.live = Format("{} Rd Gd Wd {}", kFifth, lastDraw);
            if (secondLapDraws[0] != '\0') {
                spec.live += Format(" {}", secondLapDraws);
            }
            return spec;
        }

        /// `PlayOpenPung` on `spec`, after which seat 1 has to hold `lastDraw`, the tile `spec` lays for the fourth 5p.
        HandModel UpgradeLapsModelOn(const FixedWallSpec& spec, std::initializer_list<Seat> declaring = {}, const char* lastDraw = kFifth) {
            HandModel model = PlayOpenPung(spec, declaring);
            EXPECT_GE(model.GetHand(kSeat1).CountConcealed(T(lastDraw)), 1);
            return model;
        }

        HandModel UpgradeLapsModel(std::initializer_list<Seat> declaring = {}, const char* lastDraw = kFifth) {
            return UpgradeLapsModelOn(UpgradeLapsSpec(lastDraw), declaring, lastDraw);
        }

        // ----- a win on a loose tile -----

        // East declares on its first discard, the others discard, East draws the fourth east wind, declares the kong and draws the red
        // dragon from the reserve.
        FixedWallSpec LooseWinSpec() {
            FixedWallSpec spec;
            spec.hands[kSeat0] = kWaitingEast;
            spec.hands[kSeat1] = kQuiet1;
            spec.hands[kSeat2] = kKongQuiet2;
            spec.hands[kSeat3] = kKongQuiet3;
            spec.live = Format("{} Wd Gd Nw {}", kFirstDiscard, kEast);
            spec.loose = Format("{} Sw 1m", kWaitingTile);
            return spec;
        }

        HandModel LooseWinModel(Optional<int> liveAfterDeal = std::nullopt) {
            FixedWallSpec spec = LooseWinSpec();
            spec.liveAfterDeal = liveAfterDeal;
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(Lap(model, Format("{} Wd Gd Nw", kFirstDiscard), {kSeat0}));
            EXPECT_TRUE(model.GetHand(kSeat0).callingDeclared);
            EXPECT_EQ(model.CurrentSeat(), kSeat0);
            EXPECT_EQ(model.GetHand(kSeat0).CountConcealed(T(kEast)), kCopiesPerTile);
            return model;
        }

    }  // namespace

    TEST(HandModelKongTest, AConcealedKongIsAConcealedMeldThenALooseTileThenTheSeatDiscards) {
        HandModel model = MakeModel(ConcealedKongSpec());
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(HeldTiles(model.GetHand(kSeat0)), kTilesInHand + 1);
        ASSERT_EQ(model.GetHand(kSeat0).CountConcealed(T(kEast)), kCopiesPerTile);
        const size_t liveBefore = model.GetWall().LiveCount();

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kEast)).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat0);
        const PlayerHand& hand = model.GetHand(kSeat0);
        ASSERT_EQ(hand.melds.size(), 1u);
        EXPECT_EQ(hand.melds[0].kind, MeldKind::Kong);
        EXPECT_TRUE(hand.melds[0].concealed);
        EXPECT_FALSE(hand.melds[0].fromDiscard);
        EXPECT_EQ(hand.melds[0].first, T(kEast));
        EXPECT_EQ(hand.CountConcealed(T(kEast)), 0);
        EXPECT_EQ(hand.concealed.size(), kTilesInHand + 1 - kTilesInKong + 1);  // four tiles left, the loose tile joined
        EXPECT_EQ(hand.CountConcealed(T(kLoose)), 1);
        EXPECT_EQ(HeldTiles(hand), kTilesInHand + 1);            // 14 after the loose draw
        EXPECT_EQ(model.GetWall().LiveCount(), liveBefore - 1);  // the reserve was refilled from the live tail
        EXPECT_EQ(model.GetWall().LooseCount(), kLooseTiles);
        EXPECT_EQ(Error(model.DeclareWin(kSeat0)), HandError::NotCalling);

        ASSERT_TRUE(model.Discard(kSeat0, T(kLoose)).has_value());
        EXPECT_EQ(HeldTiles(model.GetHand(kSeat0)), kTilesInHand);  // 13 after the discard
        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        EXPECT_EQ(HeldTiles(model.GetHand(kSeat1)), kTilesInHand + 1);
    }

    TEST(HandModelKongTest, FourEqualTilesThatAreNotDeclaredStayInTheHandAndMakeNoMeld) {
        HandModel model = MakeModel(ConcealedKongSpec());
        ASSERT_EQ(model.GetHand(kSeat0).CountConcealed(T(kEast)), kCopiesPerTile);

        ASSERT_TRUE(model.Discard(kSeat0, T("Gd")).has_value());

        const PlayerHand& hand = model.GetHand(kSeat0);
        EXPECT_TRUE(hand.melds.empty());
        EXPECT_EQ(hand.CountConcealed(T(kEast)), kCopiesPerTile);
        EXPECT_EQ(hand.concealed.size(), kTilesInHand);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
    }

    TEST(HandModelKongTest, AConcealedKongThatIsNotPossibleIsRefusedAndNothingChanges) {
        HandModel model = MakeModel(ConcealedKongSpec());
        const String before = Snapshot(model);

        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat1, T(kEast))), HandError::NotYourTurn);
        EXPECT_EQ(Error(model.DeclareConcealedKong(-1, T(kEast))), HandError::NotYourTurn);
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, T("1p"))), HandError::IllegalKong);  // one copy
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, T("Rd"))), HandError::IllegalKong);  // none
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, Tile{})), HandError::IllegalKong);
        EXPECT_EQ(Error(model.UpgradeKong(kSeat0, T(kEast))), HandError::IllegalKong);  // four tiles are no pung
        EXPECT_EQ(Snapshot(model), before);
    }

    TEST(HandModelKongTest, ThreeEqualTilesAreNoKongEvenAfterAnotherKongWasDeclared) {
        FixedWallSpec spec = ConcealedKongSpec();
        spec.hands[kSeat0] = "Ew Ew Ew Sw Sw Sw 1p 4p 7p 1s 4s 7s Gd";
        spec.live = "Sw";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("Sw")).has_value());
        const String before = Snapshot(model);

        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, T(kEast))), HandError::IllegalKong);
        EXPECT_EQ(Snapshot(model), before);
    }

    TEST(HandModelKongTest, AKongOutsideTheDiscardPhaseIsRefused) {
        FixedWallSpec spec = KongQuietSpec();
        spec.liveAfterDeal = 0;
        HandModel finished = MakeModel(spec);
        ASSERT_EQ(finished.GetPhase(), Phase::Finished);
        const String before = Snapshot(finished);

        EXPECT_EQ(Error(finished.DeclareConcealedKong(kSeat0, T(kEast))), HandError::WrongPhase);
        EXPECT_EQ(Error(finished.UpgradeKong(kSeat0, T(kEast))), HandError::WrongPhase);
        EXPECT_EQ(Snapshot(finished), before);
    }

    TEST(HandModelKongTest, TwoConcealedKongsInOneTurnShrinkTheLiveWallByTwo) {
        FixedWallSpec spec = ConcealedKongSpec();
        spec.hands[kSeat0] = "Ew Ew Ew Sw Sw Sw Sw 1p 4p 7p 1s 4s 7s";
        spec.loose = "8p 2p 6s 6m";
        HandModel model = MakeModel(spec);
        const size_t liveBefore = model.GetWall().LiveCount();

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kEast)).has_value());
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("Sw")).has_value());

        const PlayerHand& hand = model.GetHand(kSeat0);
        EXPECT_EQ(hand.melds.size(), 2u);
        EXPECT_EQ(hand.concealed.size(), kTilesInHand + 1 - 2 * kTilesInKong + 2);
        EXPECT_EQ(HeldTiles(hand), kTilesInHand + 1);
        EXPECT_EQ(model.GetWall().LiveCount(), liveBefore - 2);
        EXPECT_EQ(model.GetWall().LooseCount(), kLooseTiles);
        EXPECT_EQ(hand.CountConcealed(T("8p")), 1);
        EXPECT_EQ(hand.CountConcealed(T("2p")), 1);
        ASSERT_TRUE(model.Discard(kSeat0, T("8p")).has_value());
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
    }

    TEST(HandModelKongTest, AKongOpensTheWayToAWinOnTheLooseTile) {
        HandModel model = LooseWinModel();

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kEast)).has_value());
        EXPECT_EQ(model.GetHand(kSeat0).CountConcealed(T(kWaitingTile)), 2);  // the pair, completed by the loose tile
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());

        ASSERT_TRUE(model.Result().has_value());
        const HandResult& result = *model.Result();
        EXPECT_EQ(result.kind, ResultKind::Win);
        EXPECT_EQ(result.winner, kSeat0);
        EXPECT_EQ(result.winningTile, T(kWaitingTile));
        EXPECT_EQ(result.source, WinSource::SelfDraw);
        EXPECT_EQ(result.from, kSeat0);
        EXPECT_TRUE(result.loose);
        EXPECT_FALSE(result.lastLiveTile);
    }

    TEST(HandModelKongTest, ALooseRefillThatEmptiesTheLiveWallIsLooseButNotTheLastLiveTile) {
        // Five live tiles are drawn, the sixth is the refill that the loose draw of the kong takes from the live tail.
        constexpr int kLiveWithOneRefill = 6;
        HandModel model = LooseWinModel(kLiveWithOneRefill);
        ASSERT_EQ(model.GetWall().LiveCount(), 1u);

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kEast)).has_value());
        ASSERT_EQ(model.GetWall().LiveCount(), 0u);
        ASSERT_TRUE(model.DeclareWin(kSeat0).has_value());

        ASSERT_TRUE(model.Result().has_value());
        EXPECT_TRUE(model.Result()->loose);
        EXPECT_FALSE(model.Result()->lastLiveTile);
    }

    TEST(HandModelKongTest, ALooseTileThatIsABonusTileIsLaidOpenAndReplacedAgain) {
        FixedWallSpec spec = ConcealedKongSpec();
        spec.loose = "F1 8p 4s 5s";
        HandModel model = MakeModel(spec, kSeat0, Wind::East, true);
        const size_t liveBefore = model.GetWall().LiveCount();

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kEast)).has_value());

        const PlayerHand& hand = model.GetHand(kSeat0);
        ASSERT_EQ(hand.bonus.size(), 1u);
        EXPECT_EQ(hand.bonus[0], T("F1"));
        EXPECT_EQ(hand.CountConcealed(T("8p")), 1);
        EXPECT_EQ(HeldTiles(hand), kTilesInHand + 1);
        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.GetWall().LiveCount(), liveBefore - 2);  // two loose draws, two refills from the live tail
        EXPECT_EQ(model.GetWall().LooseTiles()[0], T("4s"));
    }

    TEST(HandModelKongTest, AKongThatFindsTheReserveEmptyEndsTheHandAsDrawn) {
        FixedWallSpec spec = ConcealedKongSpec();
        spec.loose = "F1 F2";
        spec.liveAfterDeal = 1;  // East draws it: no live tile is left to refill the reserve
        HandModel model = MakeModel(spec, kSeat0, Wind::East, true);
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(model.GetWall().LiveCount(), 0u);

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T(kEast)).has_value());

        // Both loose tiles are bonus tiles and the third replacement is not there.
        EXPECT_EQ(model.GetPhase(), Phase::Finished);
        ASSERT_TRUE(model.Result().has_value());
        EXPECT_EQ(model.Result()->kind, ResultKind::Drawn);
        EXPECT_EQ(model.Result()->winner, kNoSeat);
        EXPECT_EQ(model.GetHand(kSeat0).bonus.size(), 2u);
        EXPECT_EQ(model.GetHand(kSeat0).melds.size(), 1u);
        EXPECT_EQ(Error(model.Discard(kSeat0, T("Gd"))), HandError::WrongPhase);
    }

    TEST(HandModelKongTest, AnUpgradedKongNobodyCanRobIsCompletedAtOnce) {
        // Seats 2 and 3 wait on the 5p but have not declared a calling hand.
        HandModel model = UpgradeLapsModel();
        ASSERT_FALSE(HasFailure());
        const PlayerHand& hand = model.GetHand(kSeat1);
        ASSERT_EQ(hand.melds.size(), 1u);
        ASSERT_EQ(hand.melds[0].kind, MeldKind::Pung);
        const size_t liveBefore = model.GetWall().LiveCount();

        ASSERT_TRUE(model.UpgradeKong(kSeat1, T(kFifth)).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_EQ(hand.melds.size(), 1u);
        EXPECT_EQ(hand.melds[0].kind, MeldKind::Kong);
        EXPECT_FALSE(hand.melds[0].concealed);
        EXPECT_EQ(hand.melds[0].first, T(kFifth));
        EXPECT_EQ(hand.melds[0].from, kSeat0);  // the pung came from East's discard
        EXPECT_TRUE(hand.melds[0].fromDiscard);
        EXPECT_EQ(hand.CountConcealed(T(kFifth)), 0);
        EXPECT_EQ(hand.CountConcealed(T(kUpgradeLoose)), 1);
        EXPECT_EQ(HeldTiles(hand), kTilesInHand + 1);
        EXPECT_EQ(model.GetWall().LiveCount(), liveBefore - 1);

        ASSERT_TRUE(model.Discard(kSeat1, T(kUpgradeLoose)).has_value());
        EXPECT_EQ(model.CurrentSeat(), kSeat2);
        EXPECT_EQ(HeldTiles(model.GetHand(kSeat1)), kTilesInHand);
    }

    TEST(HandModelKongTest, ASeatMayRefuseToUpgradeAPungAndDiscardInstead) {
        HandModel model = UpgradeLapsModel();
        ASSERT_FALSE(HasFailure());

        ASSERT_TRUE(model.Discard(kSeat1, T("8p")).has_value());

        const PlayerHand& hand = model.GetHand(kSeat1);
        ASSERT_EQ(hand.melds.size(), 1u);
        EXPECT_EQ(hand.melds[0].kind, MeldKind::Pung);
        EXPECT_EQ(hand.CountConcealed(T(kFifth)), 1);  // the fourth tile stays in the hand
        EXPECT_EQ(model.CurrentSeat(), kSeat2);
    }

    TEST(HandModelKongTest, AnUpgradeNeedsAnOpenPungOfThatTile) {
        HandModel model = UpgradeLapsModel();
        ASSERT_FALSE(HasFailure());
        const String before = Snapshot(model);

        EXPECT_EQ(Error(model.UpgradeKong(kSeat2, T(kFifth))), HandError::NotYourTurn);
        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T("8p"))), HandError::IllegalKong);  // no pung of 8p
        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, Tile{})), HandError::IllegalKong);
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat1, T(kFifth))), HandError::IllegalKong);  // one copy, not four
        EXPECT_EQ(Snapshot(model), before);
    }

    TEST(HandModelKongTest, AnOpenPungWithNoFourthTileInTheHandCannotBeUpgraded) {
        // Seat 1 lays the pung of 5p and draws an 8p instead of the fourth 5p.
        HandModel model = UpgradeLapsModel({}, "8p");
        ASSERT_FALSE(HasFailure());
        ASSERT_EQ(model.GetHand(kSeat1).melds.size(), 1u);
        ASSERT_EQ(model.GetHand(kSeat1).CountConcealed(T(kFifth)), 0);
        const String before = Snapshot(model);

        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T(kFifth))), HandError::IllegalKong);
        EXPECT_EQ(Snapshot(model), before);
        for (const HandAction& action : model.LegalActions(kSeat1)) {
            EXPECT_NE(action.kind, ActionKind::UpgradeKong);
        }
    }

    TEST(HandModelKongTest, ACopyKeptFromAnEarlierTurnCannotUpgradeThePung) {
        // Seat 1 draws the fourth 5p, declines, and on its next turn still holds it next to a new tile.
        HandModel model = UpgradeLapsModel();
        ASSERT_FALSE(HasFailure());
        ASSERT_TRUE(Lap(model, kSecondLap));
        ASSERT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_EQ(model.GetHand(kSeat1).CountConcealed(T(kFifth)), 1);
        ASSERT_EQ(model.GetHand(kSeat1).CountConcealed(T(kNextDraw)), 2);
        const String before = Snapshot(model);

        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T(kFifth))), HandError::IllegalKong);
        EXPECT_EQ(Error(model.Apply(kSeat1, HandAction::MakeUpgradeKong(T(kFifth)))), HandError::IllegalKong);
        EXPECT_EQ(Snapshot(model), before);
        for (const HandAction& action : model.LegalActions(kSeat1)) {
            EXPECT_NE(action.kind, ActionKind::UpgradeKong);
        }
        ASSERT_TRUE(model.Discard(kSeat1, T(kNextDraw)).has_value());
    }

    TEST(HandModelKongTest, ACopyKeptRightAfterAPungClaimCannotUpgradeItEither) {
        // Seat 1 holds three 5p, claims the fourth as a pung and keeps one in hand; it has drawn nothing this turn.
        FixedWallSpec spec = UpgradeLapsSpec("8p", "");
        spec.hands[kSeat1] = "5p 5p 5p 8p 2s 5s 8s 2m 5m 8m Ww Nw Wd";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(model.Discard(kSeat0, T(kFifth)).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        ASSERT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_EQ(model.GetHand(kSeat1).CountConcealed(T(kFifth)), 1);
        const String before = Snapshot(model);

        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T(kFifth))), HandError::IllegalKong);
        EXPECT_EQ(Snapshot(model), before);
        for (const HandAction& action : model.LegalActions(kSeat1)) {
            EXPECT_NE(action.kind, ActionKind::UpgradeKong);
        }
        ASSERT_TRUE(model.Discard(kSeat1, T(kFifth)).has_value());  // the kept copy can still be discarded
    }

    TEST(HandModelKongTest, ALooseTileDrawnAfterAConcealedKongCanUpgradeThePung) {
        // Seat 1 claims the pung of 5p, draws the fourth 9p, declares the concealed kong and gets the fourth 5p from the reserve.
        FixedWallSpec spec = UpgradeLapsSpec("9p", "");
        spec.hands[kSeat1] = "5p 5p 9p 9p 9p 2s 5s 8s 2m 5m Ww Nw Wd";
        spec.loose = "5p 9s";
        HandModel model = UpgradeLapsModelOn(spec, {}, "9p");
        ASSERT_FALSE(HasFailure());
        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T(kFifth))), HandError::IllegalKong);  // the tile drawn from the wall is a 9p

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat1, T("9p")).has_value());
        const PlayerHand& hand = model.GetHand(kSeat1);
        ASSERT_EQ(hand.CountConcealed(T(kFifth)), 1);  // the loose tile
        EXPECT_TRUE(Has(model.LegalActions(kSeat1), HandAction::MakeUpgradeKong(T(kFifth))));

        ASSERT_TRUE(model.Apply(kSeat1, HandAction::MakeUpgradeKong(T(kFifth))).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        ASSERT_EQ(hand.melds.size(), 2u);
        EXPECT_EQ(hand.melds[0].kind, MeldKind::Kong);  // the claimed pung, now with the fourth tile
        EXPECT_FALSE(hand.melds[0].concealed);
        EXPECT_TRUE(hand.melds[1].concealed);
        EXPECT_EQ(hand.CountConcealed(T(kFifth)), 0);
        EXPECT_EQ(HeldTiles(hand), kTilesInHand + 1);
    }

    TEST(HandModelKongTest, ARobbedKongOnAnEmptyLiveWallIsNotALastLiveTile) {
        // The fourth 5p is the fifth and last live tile; the kong is robbed on it.
        constexpr int kLiveTiles = 5;
        FixedWallSpec spec = UpgradeLapsSpec(kFifth, "");
        spec.liveAfterDeal = kLiveTiles;
        HandModel model = UpgradeLapsModelOn(spec, {kSeat2});
        ASSERT_FALSE(HasFailure());
        ASSERT_EQ(model.GetWall().LiveCount(), 0u);

        ASSERT_TRUE(model.UpgradeKong(kSeat1, T(kFifth)).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());

        ASSERT_TRUE(model.Result().has_value());
        EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
        EXPECT_FALSE(model.Result()->lastLiveTile);
    }

    TEST(HandModelKongTest, AConcealedKongOpensNoRobbingWindowEvenWhenADeclaredSeatWaitsOnThatTile) {
        // East holds three 9p and draws the fourth after seat 1 has declared a hand that waits on 6p and 9p.
        FixedWallSpec spec;
        spec.hands[kSeat0] = "9p 9p 9p 1p 4s 7s 1s 4m 7m 1m 3p Sw Gd";
        spec.hands[kSeat1] = "7p 8p 1s 2s 3s 4m 5m 6m 7s 8s 9s Ew Ew";
        spec.hands[kSeat2] = "3p 6p 4p 3s 6s 9s 3m 6m 9m Ww Nw Rd Wd";
        spec.hands[kSeat3] = "3p 6p 1p 3s 6s 9s 3m 6m 9m Ww Nw Rd Gd";
        spec.live = "Gd Nw Wd Rd 9p";
        spec.loose = kLoose;
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(Lap(model, "Gd Nw Wd Rd", {kSeat1}));
        ASSERT_TRUE(model.GetHand(kSeat1).callingDeclared);
        ASSERT_EQ(model.CurrentSeat(), kSeat0);
        ASSERT_EQ(model.GetHand(kSeat0).CountConcealed(T("9p")), kCopiesPerTile);
        const Vector<Tile> waits = WinningTiles(model.GetHand(kSeat1));
        ASSERT_NE(eastl::find(waits.begin(), waits.end(), T("9p")), waits.end());

        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("9p")).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat0);
        EXPECT_TRUE(model.PendingClaimSeats().empty());
        EXPECT_FALSE(model.PendingTile().IsValid());
        ASSERT_EQ(model.GetHand(kSeat0).melds.size(), 1u);
        EXPECT_TRUE(model.GetHand(kSeat0).melds[0].concealed);
        EXPECT_FALSE(model.Result().has_value());
    }

    TEST(HandModelKongTest, AnUpgradedKongIsRobbedByADeclaredCallingHandThatTheTileCompletes) {
        HandModel model = UpgradeLapsModel({kSeat2});
        ASSERT_FALSE(HasFailure());
        ASSERT_TRUE(model.GetHand(kSeat2).callingDeclared);
        ASSERT_FALSE(model.GetHand(kSeat3).callingDeclared);

        ASSERT_TRUE(model.UpgradeKong(kSeat1, T(kFifth)).has_value());

        // The window: only the declared seat is in it, and it may only claim mahjong.
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        EXPECT_EQ(model.PendingTile(), T(kFifth));
        const Vector<Seat> pending = model.PendingClaimSeats();
        ASSERT_EQ(pending.size(), 1u);
        EXPECT_EQ(pending[0], kSeat2);
        const Vector<ClaimOption> options = model.LegalClaims(kSeat2);
        ASSERT_EQ(options.size(), 1u);
        EXPECT_EQ(options[0].kind, ClaimKind::Mahjong);
        EXPECT_TRUE(model.LegalClaims(kSeat3).empty());
        EXPECT_TRUE(model.LegalClaims(kSeat0).empty());
        EXPECT_TRUE(model.LegalClaims(kSeat1).empty());

        const String before = Snapshot(model);
        EXPECT_EQ(Error(model.Claim(kSeat2, ClaimKind::Pung)), HandError::IllegalClaim);
        EXPECT_EQ(Error(model.Claim(kSeat2, ClaimKind::Kong)), HandError::IllegalClaim);
        EXPECT_EQ(Error(model.Claim(kSeat2, ClaimKind::Chow, T("4p"))), HandError::IllegalClaim);
        EXPECT_EQ(Error(model.Claim(kSeat3, ClaimKind::Mahjong)), HandError::NotYourTurn);  // not in the window, whatever it claims
        EXPECT_EQ(Error(model.Claim(kSeat3, ClaimKind::Pung)), HandError::NotYourTurn);
        EXPECT_EQ(Error(model.Claim(kSeat1, ClaimKind::Mahjong)), HandError::NotYourTurn);  // the owner of the kong
        EXPECT_EQ(Error(model.Pass(kSeat3)), HandError::NotYourTurn);
        EXPECT_EQ(Error(model.Discard(kSeat1, T("8p"))), HandError::WrongPhase);
        EXPECT_EQ(Error(model.DeclareWin(kSeat1)), HandError::WrongPhase);
        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T(kFifth))), HandError::WrongPhase);
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat1, T(kFifth))), HandError::WrongPhase);
        EXPECT_EQ(Snapshot(model), before);

        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Finished);
        ASSERT_TRUE(model.Result().has_value());
        const HandResult& result = *model.Result();
        EXPECT_EQ(result.kind, ResultKind::Win);
        EXPECT_EQ(result.winner, kSeat2);
        EXPECT_EQ(result.winningTile, T(kFifth));
        EXPECT_EQ(result.source, WinSource::RobbedKong);
        EXPECT_EQ(result.from, kSeat1);
        EXPECT_FALSE(result.loose);
        // The tile was taken from the kong: the owner keeps a pung, the winner holds the tile.
        ASSERT_EQ(model.GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(model.GetHand(kSeat1).melds[0].kind, MeldKind::Pung);
        EXPECT_EQ(model.GetHand(kSeat1).CountConcealed(T(kFifth)), 0);
        EXPECT_EQ(model.GetHand(kSeat2).CountConcealed(T(kFifth)), 1);
        EXPECT_EQ(model.GetHand(kSeat2).concealed.size(), kTilesInHand + 1);
    }

    TEST(HandModelKongTest, ARobberThatPassesLetsTheKongStand) {
        HandModel model = UpgradeLapsModel({kSeat2});
        ASSERT_FALSE(HasFailure());
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T(kFifth)).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);

        ASSERT_TRUE(model.Pass(kSeat2).has_value());

        EXPECT_EQ(model.GetPhase(), Phase::Discard);
        EXPECT_EQ(model.CurrentSeat(), kSeat1);
        ASSERT_EQ(model.GetHand(kSeat1).melds.size(), 1u);
        EXPECT_EQ(model.GetHand(kSeat1).melds[0].kind, MeldKind::Kong);
        EXPECT_EQ(model.GetHand(kSeat1).CountConcealed(T(kUpgradeLoose)), 1);
        EXPECT_TRUE(model.PendingClaimSeats().empty());
        EXPECT_EQ(model.GetClaimStatus(kSeat2), ClaimStatus::NotInWindow);
        EXPECT_FALSE(model.Result().has_value());
    }

    TEST(HandModelKongTest, TwoRobbersResolveToTheSeatFartherFromTheOwnerWhateverTheOrder) {
        for (const bool nearFirst : {true, false}) {
            HandModel model = UpgradeLapsModel({kSeat2, kSeat3});
            ASSERT_FALSE(HasFailure());
            ASSERT_TRUE(model.UpgradeKong(kSeat1, T(kFifth)).has_value());
            ASSERT_EQ(model.GetPhase(), Phase::RobKong);
            ASSERT_EQ(model.PendingClaimSeats().size(), 2u);

            if (nearFirst) {
                ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
                EXPECT_EQ(model.GetPhase(), Phase::RobKong) << "the window waits for the farther seat";
                ASSERT_TRUE(model.Claim(kSeat3, ClaimKind::Mahjong).has_value());
            } else {
                ASSERT_TRUE(model.Claim(kSeat3, ClaimKind::Mahjong).has_value());  // the nearer seat cannot beat it: not asked
            }

            ASSERT_EQ(model.GetPhase(), Phase::Finished);
            ASSERT_TRUE(model.Result().has_value());
            EXPECT_EQ(model.Result()->winner, kSeat3) << "nearFirst " << nearFirst;  // seat 3 is two seats from the owner, seat 2 one
            EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
            EXPECT_EQ(model.Result()->from, kSeat1);
        }
    }

    TEST(HandModelKongTest, OneRobberAndOnePassGiveTheKongToTheRobber) {
        HandModel model = UpgradeLapsModel({kSeat2, kSeat3});
        ASSERT_FALSE(HasFailure());
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T(kFifth)).has_value());

        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_TRUE(model.Pass(kSeat3).has_value());

        ASSERT_TRUE(model.Result().has_value());
        EXPECT_EQ(model.Result()->winner, kSeat2);
        EXPECT_EQ(model.Result()->source, WinSource::RobbedKong);
    }

}  // namespace BECore::Mahjong::Tests
