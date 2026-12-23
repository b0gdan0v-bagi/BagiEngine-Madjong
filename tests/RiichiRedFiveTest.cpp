#include <Common/JsonDoc.h>
#include <Common/Require.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/ScoreTestSupport.h>
#include <tests/SessionTestSupport.h>

/// The red five (`RuleSet::redFives`) in claims, kongs, a declared hand, a restored hand and the action on the wire.
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        /// The classic with red fives, where a win needs no declaration.
        MahjongSettings Settings() {
            MahjongSettings settings;
            settings.rules.redFives = true;
            settings.rules.play.callingRequired = false;
            return settings;
        }

        /// East holds no pair of what it discards, seat 3 claims nothing in any case.
        constexpr const char* kEast = "5p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s";
        constexpr const char* kQuiet = "1m 4m 7m 1s 4s 7s 8m Ew Sw Ww Nw Gd Wd";
        /// A second hand that claims nothing, with no East wind.
        constexpr const char* kNoEast = "2m 5m 8m 2p 8p 2s 5s Sw Ww Nw Gd Wd Rd";
        /// Waits on the five of dots alone, between the four and the six.
        constexpr const char* kKanchan = "4p 6p 1s 2s 3s 4s 5s 6s 7m 8m 9m Ew Ew";

        FixedWallSpec Spec(const char* east, const char* south, const char* west, const char* live = "2s") {
            FixedWallSpec spec;
            spec.hands[kSeat0] = east;
            spec.hands[kSeat1] = south;
            spec.hands[kSeat2] = west;
            spec.hands[kSeat3] = kQuiet;
            spec.live = live;
            return spec;
        }

        HandModel Begin(const FixedWallSpec& spec, const MahjongSettings& settings = Settings()) {
            HandModel model;
            EXPECT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules), true), MakeSeatWinds(kSeat0), Wind::East).has_value());
            return model;
        }

        /// East has discarded `tile`.
        HandModel Discarded(const char* tile, const FixedWallSpec& spec, const MahjongSettings& settings = Settings()) {
            HandModel model = Begin(spec, settings);
            EXPECT_TRUE(model.Discard(kSeat0, T(tile)).has_value()) << tile;
            EXPECT_EQ(model.GetPhase(), Phase::Claim) << tile;
            return model;
        }

        Vector<Tile> Faces(const Meld& meld) {
            const MeldFaceList faces = MeldFaces(meld);
            return Vector<Tile>(faces.begin(), faces.end());
        }

        Vector<Tile> Tiles(const char* text) {
            return Require(ParseTiles(text));
        }

        /// The fives of dots left in the hand, plain and red.
        Vector<Tile> Fives(const HandModel& model, Seat seat) {
            Vector<Tile> fives;
            for (const Tile tile : model.GetHand(seat).concealed) {
                if (SameKind(tile, T("5p"))) {
                    fives.push_back(tile);
                }
            }
            return fives;
        }

        /// The meld `seat` has after it takes `claim`; every seat still to decide passes.
        Meld Take(HandModel& model, Seat seat, const ClaimOption& claim) {
            EXPECT_TRUE(model.Claim(seat, claim.kind, claim.chowFirst, claim.takesRed).has_value());
            while (model.GetPhase() == Phase::Claim && !model.PendingClaimSeats().empty()) {
                EXPECT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
            return Require(model.GetHand(seat).melds.empty() ? std::nullopt : Optional<Meld>(model.GetHand(seat).melds.back()));
        }

        /// The current seat discards `tile` and every seat of a window passes.
        void Discard(HandModel& model, const char* tile, bool declare = false) {
            ASSERT_TRUE(model.Discard(model.CurrentSeat(), T(tile), declare).has_value()) << tile;
            while (model.GetPhase() == Phase::Claim) {
                ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
        }

        /// The tiles the current seat may discard without a declaration.
        Vector<Tile> ListedDiscards(const HandModel& model) {
            Vector<Tile> tiles;
            for (const HandAction& action : model.LegalActions(model.CurrentSeat())) {
                if (action.kind == ActionKind::Discard && !action.declareCalling) {
                    tiles.push_back(action.tile);
                }
            }
            return tiles;
        }

        int Listed(const HandModel& model, ActionKind kind) {
            const Vector<HandAction> actions = model.LegalActions(model.CurrentSeat());
            return static_cast<int>(eastl::count_if(actions.begin(), actions.end(), [kind](const HandAction& action) { return action.kind == kind; }));
        }

        String Refusal(HandState state) {
            const std::expected<HandModel, String> restored = HandModel::Restore(eastl::move(state));
            return restored.has_value() ? String() : restored.error();
        }

    }  // namespace

    // ----- the claims -----

    TEST(RiichiRedFiveTest, TwoPlainCopiesAndTheRedOneGiveAPungBothWays) {
        const HandModel window = Discarded("5p", Spec(kEast, kQuiet, "5p 5p 0p 1m 4m 7m 1s 4s Ew Sw Ww Nw Gd"));
        EXPECT_EQ(window.LegalClaims(kSeat2), (Vector<ClaimOption>{{ClaimKind::Pung, Tile{}, true}, {ClaimKind::Pung}, {ClaimKind::Kong, Tile{}, true}}));

        HandModel red = window;
        const Meld redPung = Take(red, kSeat2, {ClaimKind::Pung, Tile{}, true});
        EXPECT_TRUE(redPung.red);
        EXPECT_EQ(redPung.first, T("5p"));
        EXPECT_EQ(redPung.claimed, T("5p"));
        EXPECT_EQ(Faces(redPung), Tiles("5p 5p 0p"));
        EXPECT_EQ(Fives(red, kSeat2), Tiles("5p"));

        HandModel plain = window;
        const Meld plainPung = Take(plain, kSeat2, {ClaimKind::Pung});
        EXPECT_FALSE(plainPung.red);
        EXPECT_EQ(Fives(plain, kSeat2), Tiles("0p"));

        HandModel kong = window;
        const Meld made = Take(kong, kSeat2, {ClaimKind::Kong, Tile{}, true});
        EXPECT_EQ(Faces(made), Tiles("5p 5p 5p 0p"));
        EXPECT_EQ(Fives(kong, kSeat2), Vector<Tile>{});
    }

    TEST(RiichiRedFiveTest, ANeededRedFiveIsNoChoiceAndAnUnlistedClaimIsRefused) {
        const HandModel window = Discarded("5p", Spec(kEast, kQuiet, "5p 0p 1m 4m 7m 1s 4s 2m Ew Sw Ww Nw Gd"));
        EXPECT_EQ(window.LegalClaims(kSeat2), (Vector<ClaimOption>{{ClaimKind::Pung, Tile{}, true}}));
        HandModel model = window;
        EXPECT_EQ(Error(model.Claim(kSeat2, ClaimKind::Pung)), HandError::IllegalClaim);
        EXPECT_EQ(Error(model.Claim(kSeat2, ClaimKind::Mahjong, Tile{}, true)), HandError::IllegalClaim);
        EXPECT_EQ(Snapshot(model), Snapshot(window));
    }

    TEST(RiichiRedFiveTest, AChowTakesTheRedFiveOrAPlainOne) {
        const HandModel only = Discarded("3p", Spec("3p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", "4p 0p 1m 4m 7m 1s 4s 7s 2m Ew Sw Ww Nw", kQuiet));
        EXPECT_EQ(only.LegalClaims(kSeat1), (Vector<ClaimOption>{{ClaimKind::Chow, T("3p"), true}}));

        const HandModel both = Discarded("3p", Spec("3p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", "4p 5p 0p 1m 4m 7m 1s 4s 7s Ew Sw Ww Nw", kQuiet));
        EXPECT_EQ(both.LegalClaims(kSeat1), (Vector<ClaimOption>{{ClaimKind::Chow, T("3p"), true}, {ClaimKind::Chow, T("3p")}}));
        HandModel red = both;
        const Meld redChow = Take(red, kSeat1, {ClaimKind::Chow, T("3p"), true});
        EXPECT_EQ(Faces(redChow), Tiles("3p 4p 0p"));
        EXPECT_EQ(Fives(red, kSeat1), Tiles("5p"));
        HandModel plain = both;
        const Meld plainChow = Take(plain, kSeat1, {ClaimKind::Chow, T("3p")});
        EXPECT_EQ(Faces(plainChow), Tiles("3p 4p 5p"));
        EXPECT_EQ(Fives(plain, kSeat1), Tiles("0p"));
    }

    TEST(RiichiRedFiveTest, AClaimedRedFiveLiesInTheMeld) {
        HandModel chow = Discarded("0p", Spec("0p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", "3p 4p 5p 1m 4m 7m 1s 4s 7s Ew Sw Ww Nw", kQuiet));
        EXPECT_EQ(chow.LegalClaims(kSeat1), (Vector<ClaimOption>{{ClaimKind::Chow, T("3p")}}));
        const Meld made = Take(chow, kSeat1, {ClaimKind::Chow, T("3p")});
        EXPECT_EQ(made.claimed, T("0p"));
        EXPECT_EQ(Faces(made), Tiles("3p 4p 0p"));
        EXPECT_EQ(Fives(chow, kSeat1), Tiles("5p"));

        HandModel pung = Discarded("0p", Spec("0p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", kQuiet, "5p 5p 5p 1m 4m 7m 1s 4s Ew Sw Ww Nw Gd"));
        EXPECT_EQ(pung.LegalClaims(kSeat2), (Vector<ClaimOption>{{ClaimKind::Pung}, {ClaimKind::Kong}}));
        const Meld taken = Take(pung, kSeat2, {ClaimKind::Pung});
        EXPECT_TRUE(taken.red);
        EXPECT_EQ(taken.first, T("5p"));
        EXPECT_EQ(Faces(taken), Tiles("5p 5p 0p"));
    }

    // ----- the turn -----

    TEST(RiichiRedFiveTest, TheRedAndThePlainFiveAreTwoDiscards) {
        const HandModel model = Begin(Spec("5p 0p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", kQuiet, kQuiet));
        const Vector<Tile> listed = ListedDiscards(model);
        EXPECT_EQ(eastl::count(listed.begin(), listed.end(), T("5p")), 1);
        EXPECT_EQ(eastl::count(listed.begin(), listed.end(), T("0p")), 1);
    }

    TEST(RiichiRedFiveTest, ALockedHandDiscardsTheDrawnFaceAlone) {
        MahjongSettings settings = Settings();
        settings.rules.lockedCalling = true;
        const auto afterALap = [&settings](const char* east, const char* drawn) {
            const String live = Format("Rd Wd Gd 9p {}", drawn);
            HandModel model = Begin(Spec(east, kQuiet, kQuiet, live.c_str()), settings);
            Discard(model, "Rd", true);
            Discard(model, "Wd");
            Discard(model, "Gd");
            Discard(model, "9p");
            return model;
        };
        // Waits on the East wind alone, with three fives of dots
        const HandModel plain = afterALap("0p 5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Ew", "5p");
        EXPECT_EQ(ListedDiscards(plain), Tiles("5p"));
        EXPECT_EQ(Listed(plain, ActionKind::ConcealedKong), 1);
        const HandModel red = afterALap("5p 5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Ew", "0p");
        EXPECT_EQ(ListedDiscards(red), Tiles("0p"));
        HandModel kong = red;
        ASSERT_TRUE(kong.DeclareConcealedKong(kSeat0, T("5p")).has_value());
        EXPECT_TRUE(kong.GetHand(kSeat0).melds.back().red);
    }

    TEST(RiichiRedFiveTest, AConcealedKongIsNamedByThePlainFive) {
        HandModel model = Begin(Spec("0p 5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Ew", kQuiet, kQuiet, "5p"));
        const Vector<HandAction> actions = model.LegalActions(kSeat0);
        EXPECT_TRUE(Has(actions, HandAction::MakeConcealedKong(T("5p"))));
        EXPECT_EQ(Listed(model, ActionKind::ConcealedKong), 1);
        EXPECT_EQ(Error(model.DeclareConcealedKong(kSeat0, T("0p"))), HandError::IllegalKong);
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("5p")).has_value());
        const Meld meld = model.GetHand(kSeat0).melds.back();
        EXPECT_EQ(Faces(meld), Tiles("5p 5p 5p 0p"));
        EXPECT_EQ(Fives(model, kSeat0), Vector<Tile>{});
    }

    namespace {

        /// South has pungs East's five and, a round later, drawn the red one. West is `west`.
        HandModel AboutToAddTheRedFive(const char* west) {
            HandModel model = Discarded("5p", Spec(kEast, "5p 5p 1m 4m 7m 1s 4s 7s 2m Sw Ww Nw Wd", west, "2s Rd Wd Gd 0p"));
            EXPECT_TRUE(model.Claim(kSeat1, ClaimKind::Pung).has_value());
            while (model.GetPhase() == Phase::Claim) {
                EXPECT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
            }
            Discard(model, "2m");
            Discard(model, "Rd");
            Discard(model, "Wd");
            Discard(model, "Gd");
            EXPECT_EQ(model.DrawnTile(kSeat1), T("0p"));
            return model;
        }

    }  // namespace

    TEST(RiichiRedFiveTest, AnAddedKongCarriesTheRedFiveIntoTheMeld) {
        HandModel model = AboutToAddTheRedFive(kQuiet);
        EXPECT_TRUE(Has(model.LegalActions(kSeat1), HandAction::MakeUpgradeKong(T("0p"))));
        EXPECT_EQ(Error(model.UpgradeKong(kSeat1, T("5p"))), HandError::IllegalKong);
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("0p")).has_value());
        const Meld meld = model.GetHand(kSeat1).melds.back();
        EXPECT_EQ(meld.kind, MeldKind::Kong);
        EXPECT_EQ(Faces(meld), Tiles("5p 5p 5p 0p"));
    }

    TEST(RiichiRedFiveTest, ARobbedRedFiveGoesToTheRobber) {
        HandModel model = AboutToAddTheRedFive(kKanchan);
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("0p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::RobKong);
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        EXPECT_EQ(Require(model.Result()).winningTile, T("0p"));
        EXPECT_EQ(Fives(model, kSeat2), Tiles("0p"));
        const Meld pung = model.GetHand(kSeat1).melds.back();
        EXPECT_EQ(pung.kind, MeldKind::Pung);
        EXPECT_FALSE(pung.red);
        EXPECT_EQ(Fives(model, kSeat1), Vector<Tile>{});
    }

    TEST(RiichiRedFiveTest, KuikaeBarsTheRedFiveAsAFive) {
        MahjongSettings settings = Settings();
        settings.rules.noKuikae = true;
        HandModel model = Discarded("5p", Spec(kEast, kQuiet, "5p 5p 0p 1m 4m 7m 1s 4s Ew Sw Ww Nw Gd"), settings);
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Pung).has_value());
        ASSERT_EQ(model.CurrentSeat(), kSeat2);
        EXPECT_EQ(Error(model.Discard(kSeat2, T("0p"))), HandError::BarredDiscard);
        const Vector<Tile> listed = ListedDiscards(model);
        EXPECT_EQ(eastl::count(listed.begin(), listed.end(), T("0p")), 0);
    }

    TEST(RiichiRedFiveTest, AWinOnARedFiveReadsAsOnAFive) {
        const auto selfDraw = [](const char* drawn) {
            HandModel model = Begin(Spec(kKanchan, kQuiet, kNoEast, drawn));
            EXPECT_TRUE(model.DeclareWin(kSeat0).has_value()) << drawn;
            return ScoreSeat(MakeWinInput(model, Require(model.Result())));
        };
        const auto ron = [](const char* discard) {
            const String east = Format("{} 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", discard);
            HandModel model = Discarded(discard, Spec(east.c_str(), kQuiet, kKanchan));
            EXPECT_TRUE(model.Claim(kSeat2, ClaimKind::Mahjong).has_value()) << discard;
            return ScoreSeat(MakeWinInput(model, Require(model.Result())));
        };
        const auto sameReading = [](const ScoreBreakdown& plain, const ScoreBreakdown& red) {
            EXPECT_EQ(CountLines(plain, ScoreKind::OnlyWinningTile), 1);
            EXPECT_EQ(CountLines(red, ScoreKind::OnlyWinningTile), 1);
            EXPECT_EQ(red.lines.size(), plain.lines.size());
            EXPECT_EQ(red.raw, plain.raw);
            EXPECT_EQ(red.score, plain.score);
        };
        sameReading(selfDraw("5p"), selfDraw("0p"));
        sameReading(ron("5p"), ron("0p"));
    }

    // ----- the restored hand -----

    TEST(RiichiRedFiveTest, ARestoredHandKeepsTheRedFiveAndItsClaim) {
        // West could win on the five, so the window stays open after South's claim
        HandModel window = Discarded("5p", Spec(kEast, "5p 5p 0p 1m 4m 7m 1s 4s 7s Sw Ww Nw Wd", kKanchan));
        ASSERT_TRUE(window.Claim(kSeat1, ClaimKind::Pung, Tile{}, true).has_value());
        ASSERT_EQ(window.GetPhase(), Phase::Claim);
        const std::expected<HandModel, String> waiting = HandModel::Restore(window.Capture());
        ASSERT_TRUE(waiting.has_value()) << ToStd(waiting.error());
        EXPECT_TRUE(waiting->Capture().claims[kSeat1].takesRed);

        ASSERT_TRUE(window.Pass(kSeat2).has_value());
        const std::expected<HandModel, String> taken = HandModel::Restore(window.Capture());
        ASSERT_TRUE(taken.has_value()) << ToStd(taken.error());
        EXPECT_EQ(Snapshot(*taken), Snapshot(window));
        EXPECT_TRUE(taken->GetHand(kSeat1).melds.back().red);
        EXPECT_EQ(taken->LegalActions(kSeat1), window.LegalActions(kSeat1));
    }

    TEST(RiichiRedFiveTest, RestoreRefusesARedFiveThatDoesNotFit) {
        HandModel model = Discarded("0p", Spec("0p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", kQuiet, "5p 5p 5p 1m 4m 7m 1s 4s Ew Sw Ww Nw Gd"));
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Pung).has_value());
        const HandState good = model.Capture();
        ASSERT_EQ(Refusal(good), String());

        const auto refused = [&good](const char* needle, auto&& change) {
            HandState state = good;
            change(state);
            const String error = Refusal(eastl::move(state));
            EXPECT_NE(error.find(needle), String::npos) << needle << ": " << ToStd(error);
        };
        refused("0p is there 1 times, not 0", [](HandState& state) { state.settings.rules.redFives = false; });
        refused("0p is there 0 times, not 1", [](HandState& state) {
            state.hands[kSeat2].melds[0].red = false;
            state.hands[kSeat2].melds[0].claimed = T("5p");
        });
        refused("claimed a red five that its meld does not hold", [](HandState& state) { state.hands[kSeat2].melds[0].red = false; });
        refused("`first` is the plain tile", [](HandState& state) { state.hands[kSeat2].melds[0].first = T("0p"); });
        refused("a meld that holds no five", [](HandState& state) { state.hands[kSeat2].melds[0].first = T("9s"); });
        refused("0p is there 2 times, not 1", [](HandState& state) { *eastl::find(state.hands[kSeat2].concealed.begin(), state.hands[kSeat2].concealed.end(), T("5p")) = T("0p"); });
    }

    TEST(RiichiRedFiveTest, PlayedHandsStayRestorableAndAcceptWhatTheyList) {
        constexpr uint32_t kSeeds = 100;
        MahjongSettings settings = Settings();
        settings.rules.noKuikae = true;
        int redMelds = 0;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            MahjongRng rng(seed);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
            for (int step = 0; step < kHandStepLimit && model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_EQ(Refusal(model.Capture()), String()) << "seed " << seed << " step " << step;
                ExpectEveryLegalActionIsAccepted(model);
                const Seat actor = NextActor(model, rng);
                const Vector<HandAction> actions = model.LegalActions(actor);
                // Every meld there is to make, so that the red fives get into them
                const auto meld = eastl::find_if(actions.begin(), actions.end(), [](const HandAction& action) {
                    return action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong || (action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong);
                });
                ASSERT_TRUE(model.Apply(actor, meld != actions.end() ? *meld : Choose(actions, Mode::NeverWin, rng)).has_value()) << "seed " << seed << " step " << step;
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const Vector<Meld>& melds = model.GetHand(seat).melds;
                redMelds += static_cast<int>(eastl::count_if(melds.begin(), melds.end(), [](const Meld& meld) { return meld.red; }));
            }
        }
        EXPECT_GT(redMelds, 0) << "no red five got into a meld";
    }

    // ----- the wire and the log -----

    TEST(RiichiRedFiveTest, AClaimSaysOnTheWireThatItTakesTheRedFive) {
        const HandAction pung = HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true);
        const HandAction chow = HandAction::MakeClaim(ClaimKind::Chow, T("3p"), true);
        const auto text = [](const HandAction& action) { return WriteToText([&](JsonWriter& writer) { WriteAction(writer, action); }); };
        EXPECT_EQ(text(pung), "{\"claim\":\"pung\",\"red\":true,\"type\":\"claim\"}");
        EXPECT_EQ(text(chow), "{\"claim\":\"chow\",\"first\":\"3p\",\"red\":true,\"type\":\"claim\"}");
        for (const HandAction& action : {pung, chow, HandAction::MakeDiscard(T("0s"))}) {
            const String written = text(action);
            const BECore::Tests::JsonDoc doc(StringView(written.c_str(), written.size()));
            const std::expected<ControlAction, ControlError> read = ActionFromJson(doc);
            ASSERT_TRUE(read.has_value()) << written.c_str();
            EXPECT_EQ(read->hand, action) << written.c_str();
        }
        const std::expected<ControlAction, ControlError> bad = ActionFromJson(BECore::Tests::JsonDoc(R"({"type":"claim","claim":"pung","red":1})"));
        ASSERT_FALSE(bad.has_value());
        EXPECT_EQ(bad.error().code, ControlErrors::kInvalidParams);
    }

    TEST(RiichiRedFiveTest, ALogReplaysAClaimThatTakesTheRedFive) {
        FixedStart start;
        start.deal = MakeFixedDeal(Spec(kEast, kQuiet, "5p 5p 0p 1m 4m 7m 1s 4s Ew Sw Ww Nw Gd"));
        Match match;
        TableSession session(match);
        MatchLog log;
        session.SetLogSink(&log);
        ASSERT_TRUE(session.StartMatch(Settings(), 1, kAllPeople, kNormalProfile, start).has_value());
        ASSERT_TRUE(session.PerformPerson(HandAction::MakeDiscard(T("5p"))).has_value());
        ASSERT_TRUE(session.PerformPerson(HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true)).has_value());

        const MatchLogEvent& claim = log.Events().back();
        const String line = EventText(claim, EventBreakdowns::Omit);
        EXPECT_NE(line.find("\"red\":true"), String::npos) << line.c_str();
        const BECore::Tests::JsonDoc doc(StringView(line.c_str(), line.size()));
        const std::expected<MatchLogEvent, String> back = EventFromJson(doc);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_TRUE(*back == claim) << line.c_str();

        Match replayed;
        ASSERT_TRUE(ReplayMatchLog(log.Events(), replayed).has_value());
        const Seat claimer = match.Hand().CurrentSeat();
        EXPECT_EQ(replayed.Hand().GetHand(claimer), match.Hand().GetHand(claimer));
        EXPECT_TRUE(replayed.Hand().GetHand(claimer).melds.back().red);
    }

}  // namespace BECore::Mahjong::Tests
