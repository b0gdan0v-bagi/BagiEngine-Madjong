#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/WaitReach.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/OwnDrawsTestSupport.h>

/// A wait counts the tiles whose win the rules accept (`LevelProfile::waitsReachMinimum`): under `hong-kong` a hand that waits only on
/// wins of 2 fan has no wait to keep, and where no minimum is asked nothing of it runs. Every case sets the knob it means.
/// The positions have an open pung of 5p (no fan of its own) or of white dragons (1 fan) beside three chows and a tile or two to wait on:
/// a self-draw adds 1 fan and so does "no flower", so the 5p hand wins with 2 fan by a self-draw and the dragon hand with 3.
namespace BECore::Mahjong::Tests {

    namespace {

        LevelProfile Profile(bool reaches) {
            LevelProfile profile = kNormalProfile;
            profile.waitsReachMinimum = reaches;
            return profile;
        }

        RuleSet HongKongRules() {
            const RulePreset* preset = FindRulePreset("hong-kong");
            EXPECT_NE(preset, nullptr);
            MahjongSettings settings;
            if (preset != nullptr) {
                ApplyPreset(settings, *preset);
            }
            return settings.rules;
        }

        void AddOpenPung(TableView& view, const char* tile) {
            view.own.melds.push_back(ClaimedPungOfText(tile, kSeat1));
            view.visible[T(tile).Id()] += 3;
        }

        /// East's turn: `hand` (the tiles after the pungs, one of them to discard), the open pungs `pungs` laid, the rules `rules`.
        TableView TurnView(const char* hand, std::initializer_list<const char*> pungs, const RuleSet& rules) {
            TableView view = MakeView(hand);
            for (const char* pung : pungs) {
                AddOpenPung(view, pung);
            }
            view.rules = rules;
            ListDiscards(view);
            return view;
        }

        /// East's answer to the discard `pending` of South: `hand` is the 3n + 1 tiles it holds, `pungs` its open pungs.
        TableView ClaimView(const char* hand, std::initializer_list<const char*> pungs, const char* pending, const RuleSet& rules) {
            TableView view = MakeView(hand);
            view.phase = Phase::Claim;
            view.currentSeat = kSeat1;
            view.pendingTile = T(pending);
            ++view.visible[view.pendingTile.Id()];
            for (const char* pung : pungs) {
                AddOpenPung(view, pung);
            }
            view.rules = rules;
            view.legal = {HandAction::MakePass(), HandAction::MakeClaim(ClaimKind::Pung)};
            return view;
        }

        // The hand of three chows and a tile that waits tanki on 2p; the drawn Nw is the discard. With the pung of 5p the win is 2 fan.
        constexpr const char* kTankiTurn = "1s 2s 3s 4m 5m 6m 7s 8s 9s 2p Nw";
        // Two open pungs and a chow, a pair of 5m and a pair of white dragons: it waits on 5m and Wd; only the pair of dragons makes a set
        // that is worth a fan.
        constexpr const char* kShanponTurn = "1s 2s 3s 5m 5m Wd Wd Nw";
        // Three chows and a pair of red dragons beside the open pung: it waits on 6s and 9s and may pung the red dragon.
        constexpr const char* kPairWindow = "1s 2s 3s 4m 5m 6m 7s 8s Rd Rd";

        Vector<Tile> Tiles(std::initializer_list<const char*> texts) {
            Vector<Tile> tiles;
            for (const char* text : texts) {
                tiles.push_back(T(text));
            }
            return tiles;
        }

    }  // namespace

    TEST(HongKongWaitTest, ADeadWaitOfTwoFanIsNoWaitForTheChooser) {
        const TableView dead = TurnView(kTankiTurn, {"5p"}, HongKongRules());
        const TableView live = TurnView(kTankiTurn, {"Wd"}, HongKongRules());

        for (const bool declaring : {false, true}) {
            EXPECT_FALSE(WaitingDiscards(dead, declaring, false, false).empty()) << "the shape alone calls it waiting";
            EXPECT_TRUE(WaitingDiscards(dead, declaring, false, true).empty()) << "declaring " << declaring;
            EXPECT_FALSE(WaitingDiscards(live, declaring, false, true).empty()) << "declaring " << declaring;
        }

        MahjongRng rngOld(1);
        const TurnDecision old = DecideTurn(dead, rngOld, Profile(false));
        EXPECT_EQ(old.step, TurnStep::KeepWaiting);

        MahjongRng rngNew(1);
        const TurnDecision plays = DecideTurn(dead, rngNew, Profile(true));
        EXPECT_NE(plays.step, TurnStep::KeepWaiting);
        EXPECT_NE(plays.step, TurnStep::Declare);

        MahjongRng rngLive(1);
        const TurnDecision keeps = DecideTurn(live, rngLive, Profile(true));
        EXPECT_TRUE(keeps.step == TurnStep::KeepWaiting || keeps.step == TurnStep::Declare) << static_cast<int>(keeps.step);
    }

    TEST(HongKongWaitTest, ADeadWaitPassesNoClaimUnderTheOldKnobAndPlaysOnUnderTheNew) {
        const TableView dead = ClaimView(kPairWindow, {"5p"}, "Rd", HongKongRules());
        const TableView live = ClaimView(kPairWindow, {"Wd"}, "Rd", HongKongRules());

        MahjongRng rngOld(1);
        const ClaimDecision old = DecideClaim(dead, rngOld, Profile(false));
        EXPECT_EQ(old.step, ClaimStep::WaitingHand);
        EXPECT_EQ(old.action, HandAction::MakePass());

        // A pung of a dragon is worth a fan and the hand is no nearer to a win either way, which is a claim a hand that plays on takes.
        MahjongRng rngNew(1);
        const ClaimDecision plays = DecideClaim(dead, rngNew, Profile(true));
        EXPECT_EQ(plays.step, ClaimStep::Claim);
        EXPECT_EQ(plays.action, HandAction::MakeClaim(ClaimKind::Pung));

        for (const bool reaches : {false, true}) {
            MahjongRng rng(1);
            const ClaimDecision keeps = DecideClaim(live, rng, Profile(reaches));
            EXPECT_EQ(keeps.step, ClaimStep::WaitingHand) << reaches;
            EXPECT_EQ(keeps.action, HandAction::MakePass()) << reaches;
        }
    }

    TEST(HongKongWaitTest, OnlyTheKindsThatReachTheMinimumAreCountedAndTheirCopies) {
        const TableView view = TurnView(kShanponTurn, {"5p", "6p"}, HongKongRules());
        TileCounts counts = CountTiles(view.own.concealed);
        --counts[T("Nw").Id()];
        const TileCounts meldTiles = CountMeldTiles(view.own.melds);

        const Vector<Tile> shape = WinningTiles(counts, MeldCountOf(view), meldTiles);
        ASSERT_EQ(shape.size(), 2u);
        // 5m is 2 fan, Wd 3 (its own set): the dragon only.
        EXPECT_EQ(WinningTilesReaching(view, counts, MeldCountOf(view), meldTiles), Tiles({"Wd"}));

        const auto find = [](const Vector<WaitingDiscard>& discards, Tile tile) -> const WaitingDiscard* {
            for (const WaitingDiscard& discard : discards) {
                if (discard.tile == tile) {
                    return &discard;
                }
            }
            return nullptr;
        };
        const Vector<WaitingDiscard> shapeDiscards = WaitingDiscards(view, false, false, false);
        const Vector<WaitingDiscard> reachingDiscards = WaitingDiscards(view, false, false, true);
        const WaitingDiscard* all = find(shapeDiscards, T("Nw"));
        const WaitingDiscard* reaching = find(reachingDiscards, T("Nw"));
        ASSERT_TRUE(all != nullptr && reaching != nullptr);
        EXPECT_EQ(all->copies, UnseenCopies(view, T("5m")) + UnseenCopies(view, T("Wd")));
        EXPECT_EQ(reaching->copies, UnseenCopies(view, T("Wd")));
        EXPECT_GT(reaching->copies, 0);
    }

    TEST(HongKongWaitTest, AKindCountsWhenOnlyASelfDrawReachesTheMinimum) {
        // The dragon pung of this hand is a win of 2 fan on a discard (no flower 1, the dragon 1: the self-draw is the third) and of 3 on
        // a self-draw. A kind that reaches on a discard only does not exist in this table: a self-draw always adds its fan.
        const TableView view = TurnView(kTankiTurn, {"Wd"}, HongKongRules());
        TileCounts counts = CountTiles(view.own.concealed);
        --counts[T("Nw").Id()];
        EXPECT_EQ(WinningTilesReaching(view, counts, MeldCountOf(view), CountMeldTiles(view.own.melds)), Tiles({"2p"}));
    }

    TEST(HongKongWaitTest, TheHandOverloadAsksTheTilesOfTheHandItIsGiven) {
        TableView view = ClaimView(kPairWindow, {"Wd"}, "Rd", HongKongRules());
        EXPECT_EQ(WinningTilesReaching(view, view.own), (Vector<Tile>{T("6s"), T("9s")}));
        TableView dead = ClaimView(kPairWindow, {"5p"}, "Rd", HongKongRules());
        EXPECT_FALSE(WinningTiles(dead.own).empty());
        EXPECT_TRUE(WinningTilesReaching(dead, dead.own).empty());
    }

    TEST(HongKongWaitTest, WithTheKnobOffTheAnswersAreThoseOfBefore) {
        const TableView shape = TurnView(kShanponTurn, {"5p", "6p"}, HongKongRules());
        const TableView window = ClaimView(kPairWindow, {"5p"}, "Rd", HongKongRules());
        for (const uint32_t seed : {1u, 2u, 3u}) {
            MahjongRng a(seed);
            MahjongRng b(seed);
            LevelProfile old = kNormalProfile;
            old.waitsReachMinimum = false;
            EXPECT_EQ(DecideTurn(shape, a, old).step, DecideTurn(shape, b, old).step);
        }
        EXPECT_EQ(WaitingDiscards(shape, false, false, false).size(), WaitingDiscards(shape, false).size());
        MahjongRng rng(1);
        EXPECT_EQ(DecideClaim(window, rng, Profile(false)).step, ClaimStep::WaitingHand);
    }

    namespace {

        /// What the knob on and off answer on a view, and whether they leave the rng in the same place.
        void ExpectTheKnobMovesNothing(const TableView& view, uint32_t seed) {
            if (view.phase == Phase::Discard && view.currentSeat == view.seat && !view.legal.empty()) {
                MahjongRng on(seed);
                MahjongRng off(seed);
                const TurnDecision a = DecideTurn(view, on, Profile(true));
                const TurnDecision b = DecideTurn(view, off, Profile(false));
                EXPECT_EQ(a.action, b.action);
                EXPECT_EQ(a.step, b.step);
                EXPECT_EQ(RngState(on), RngState(off));
                for (const bool declaring : {false, true}) {
                    const Vector<WaitingDiscard> shape = WaitingDiscards(view, declaring, false, false);
                    const Vector<WaitingDiscard> reaching = WaitingDiscards(view, declaring, false, true);
                    ASSERT_EQ(shape.size(), reaching.size());
                    for (size_t i = 0; i < shape.size(); ++i) {
                        EXPECT_EQ(shape[i].tile, reaching[i].tile);
                        EXPECT_EQ(shape[i].copies, reaching[i].copies);
                    }
                }
            } else if ((view.phase == Phase::Claim || view.phase == Phase::RobKong) && view.seat != view.currentSeat && !view.legal.empty()) {
                MahjongRng on(seed);
                MahjongRng off(seed);
                const ClaimDecision a = DecideClaim(view, on, Profile(true));
                const ClaimDecision b = DecideClaim(view, off, Profile(false));
                EXPECT_EQ(a.action, b.action);
                EXPECT_EQ(a.step, b.step);
                EXPECT_EQ(RngState(on), RngState(off));
            }
            if (view.own.concealed.size() % 3 == 1) {
                EXPECT_EQ(WinningTilesReaching(view, view.own), WinningTiles(view.own));
            }
        }

    }  // namespace

    TEST(HongKongWaitTest, TheClassicIsNotTouchedByTheKnob) {
        constexpr uint32_t kSeeds = 6;
        int sampled = 0;
        for (uint32_t seed = 0; seed < kSeeds; ++seed) {
            SCOPED_TRACE(::testing::Message() << "seed " << seed);
            const MahjongSettings settings;
            ASSERT_FALSE(AsksMinimum(settings.rules));
            MahjongRng rng(seed);
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeWall(rng, settings, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
            ComputerTable table(seed);
            for (int step = 0; model.GetPhase() != Phase::Finished; ++step) {
                ASSERT_LT(step, kHandStepLimit);
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    ExpectTheKnobMovesNothing(MakeTableView(model, seat), seed);
                    ++sampled;
                }
                ASSERT_TRUE(table.Step(model).has_value()) << "step " << step;
            }
        }
        EXPECT_GT(sampled, 0);
    }

    TEST(HongKongWaitTest, ARulesetOverTheClassicThatAsksAMinimumIsReadByItsNumbersNotItsName) {
        RuleSet rules;
        rules.play.minimumScore = kMaxLimit;
        ASSERT_TRUE(AsksMinimum(rules));
        // Nothing of this hand scores up to the limit, so its wait is dead; with a minimum every win meets, it is the shape's.
        const TableView dead = TurnView(kTankiTurn, {"5p"}, rules);
        EXPECT_TRUE(WaitingDiscards(dead, false, false, true).empty());
        EXPECT_FALSE(WaitingDiscards(dead, false, false, false).empty());
        MahjongRng rng(1);
        EXPECT_NE(DecideTurn(dead, rng, Profile(true)).step, TurnStep::KeepWaiting);

        rules.play.minimumScore = 1;
        const TableView live = TurnView(kTankiTurn, {"5p"}, rules);
        EXPECT_EQ(WaitingDiscards(live, false, false, true).size(), WaitingDiscards(live, false, false, false).size());
        EXPECT_EQ(WaitingDiscards(live, true, false, true).size(), WaitingDiscards(live, true, false, false).size());
    }

}  // namespace BECore::Mahjong::Tests
