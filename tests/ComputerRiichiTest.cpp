#include <Common/Require.h>
#include <Mahjong/Game/ComputerExplain.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/HandAim.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/HintCard.h>
#include <Mahjong/Table/Hints.h>
#include <gtest/gtest.h>
#include <initializer_list>
#include <tests/OwnDrawsTestSupport.h>
#include <tests/RiichiTestSupport.h>
#include <tests/ScoreTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The computer player under the draft preset `riichi`: what it measures a hand towards and what it does with it.
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        /// East's turn under riichi with the 14 tiles `hand`.
        TableView RiichiTurn(const char* hand) {
            TableView view = MakeView(hand);
            view.rules = RiichiPreset().rules;
            return view;
        }

        /// The kinds of `kinds` as ids.
        Vector<int> IdsOf(const FixedVector<Tile, kKindCount>& kinds) {
            Vector<int> ids;
            for (const Tile tile : kinds) {
                ids.push_back(tile.Id());
            }
            return ids;
        }

        Vector<int> IdsOf(const char* tiles) {
            Vector<int> ids;
            for (const Tile tile : Require(ParseTiles(tiles))) {
                ids.push_back(tile.Id());
            }
            eastl::sort(ids.begin(), ids.end());
            return ids;
        }

        TileCounts CountsOf(const char* tiles) {
            return CountTiles(Require(ParseTiles(tiles)));
        }

        /// The tiles of `view` less the discard the computer makes, counted.
        TileCounts KeptAfterTheChoice(const TableView& view, const LevelProfile& profile = kNormalProfile) {
            MahjongRng rng(1);
            const TurnDecision decision = DecideTurn(view, rng, profile);
            EXPECT_EQ(decision.action.kind, ActionKind::Discard);
            TileCounts counts = CountTiles(view.own.concealed);
            --counts[decision.action.tile.Id()];
            return counts;
        }

        LevelProfile NoYakuPlay(LevelProfile profile = kNormalProfile) {
            profile.yakuPlay = false;
            return profile;
        }

        /// Lays `meld` on the seat of `view`: its tiles are seen, and the listed discards are those of the hand left.
        void Lay(TableView& view, const Meld& meld) {
            view.own.melds.push_back(meld);
            for (int part = 0; part < MeldTileCount(meld.kind); ++part) {
                ++view.visible[MeldTileAt(meld, part).Id()];
            }
        }

        /// East's turn under riichi with the open or concealed `melds` laid and the tiles `hand`, one of them to discard.
        TableView OpenTurn(const char* hand, std::initializer_list<Meld> melds) {
            TableView view = RiichiTurn(hand);
            for (const Meld& meld : melds) {
                Lay(view, meld);
            }
            ListDiscards(view);
            eastl::erase_if(view.legal, [](const HandAction& action) { return action.declareCalling; });
            return view;
        }

        /// East's answer under riichi to the discard `pending` of North with the closed hand `hand`: a pass or `claim`.
        TableView Window(const char* hand, const char* pending, const HandAction& claim) {
            TableView view = RiichiTurn(hand);
            view.phase = Phase::Claim;
            view.currentSeat = kSeat3;
            view.pendingTile = T(pending);
            ++view.visible[view.pendingTile.Id()];
            view.legal = {HandAction::MakePass(), claim};
            return view;
        }

        HandAction Decided(const TableView& view, const LevelProfile& profile = kNormalProfile) {
            MahjongRng rng(1);
            return view.phase == Phase::Claim ? ChooseClaimAction(view, rng, profile) : ChooseTurnAction(view, rng, profile);
        }

        int DistanceOf(const TableView& view) {
            return HandAim(view, kNormalProfile).Distance(CountTiles(view.own.concealed), MeldCountOf(view));
        }

        Vector<int> ImprovingOf(const TableView& view) {
            return IdsOf(HandAim(view, kNormalProfile).Improving(CountTiles(view.own.concealed), MeldCountOf(view)));
        }

        constexpr const char* kSixPairs = "1p 1p 3p 3p 5s 5s 7s 7s 9m 9m Ew Ew Gd";
        constexpr const char* kFivePairs = "1p 1p 3p 3p 5s 5s 7s 7s 9m 9m Ew Gd Wd";
        constexpr const char* kThirteenKinds = "1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Wd Gd Rd";
        constexpr const char* kTwelveKindsAndAPair = "1p 1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Wd Gd";

    }  // namespace

    TEST(ComputerRiichiTest, TheGateIsOpenUnderALockedDeclarationAndAMinimumOnly) {
        EXPECT_TRUE(PlaysForYaku(RiichiTurn(kThirteenKinds), kNormalProfile));
        EXPECT_FALSE(PlaysForYaku(RiichiTurn(kThirteenKinds), NoYakuPlay()));
        TableView other = MakeView(kThirteenKinds);
        for (const RulePreset& preset : ShippedRulePresets()) {
            other.rules = preset.rules;
            EXPECT_FALSE(PlaysForYaku(other, kNormalProfile)) << preset.name.ToStringView().data();
        }
    }

    TEST(ComputerRiichiTest, AHandWithNoMeldIsMeasuredTowardsSevenPairsAndThirteenOrphansToo) {
        const HandAim aim(RiichiTurn(kSixPairs), kNormalProfile);

        const TileCounts sixPairs = CountsOf(kSixPairs);
        EXPECT_EQ(aim.Distance(sixPairs, 0), 0);
        EXPECT_EQ(IdsOf(aim.Improving(sixPairs, 0)), IdsOf("Gd"));
        const TileCounts fivePairs = CountsOf(kFivePairs);
        EXPECT_EQ(aim.Distance(fivePairs, 0), 1);
        EXPECT_EQ(IdsOf(aim.Improving(fivePairs, 0)), IdsOf("Ew Gd Wd"));

        const TileCounts thirteen = CountsOf(kThirteenKinds);
        EXPECT_EQ(aim.Distance(thirteen, 0), 0);
        EXPECT_EQ(IdsOf(aim.Improving(thirteen, 0)), IdsOf(kThirteenKinds));
        const TileCounts twelve = CountsOf(kTwelveKindsAndAPair);
        EXPECT_EQ(aim.Distance(twelve, 0), 0);
        EXPECT_EQ(IdsOf(aim.Improving(twelve, 0)), IdsOf("Rd"));
    }

    TEST(ComputerRiichiTest, AFourOfAKindIsOnePairAndAMissingKindBringsSevenPairsNearer) {
        const HandAim aim(RiichiTurn(kSixPairs), kNormalProfile);
        const TileCounts counts = CountsOf("1p 1p 1p 1p 3s 3s 5s 5s 7m 7m Ew Ew Gd");

        EXPECT_EQ(aim.Distance(counts, 0), 2);
        const Vector<int> improving = IdsOf(aim.Improving(counts, 0));
        EXPECT_NE(eastl::find(improving.begin(), improving.end(), T("Wd").Id()), improving.end()) << "a seventh kind";
        EXPECT_NE(eastl::find(improving.begin(), improving.end(), T("Gd").Id()), improving.end()) << "a sixth pair";
    }

    TEST(ComputerRiichiTest, AHandWithAMeldAndAHandOutsideTheGateAreMeasuredBySetsAlone) {
        const TileCounts pairs = CountsOf("3p 3p 5s 5s 7s 7s 9m 9m Ew Ew");
        const HandAim aim(RiichiTurn(kSixPairs), kNormalProfile);
        EXPECT_EQ(aim.Distance(pairs, 1), Shanten(pairs, 1));
        EXPECT_EQ(IdsOf(aim.Improving(pairs, 1)), IdsOf(FixedImprovingTiles(pairs, 1)));

        const TileCounts six = CountsOf(kSixPairs);
        for (const HandAim plain : {HandAim(), HandAim(MakeView(kThirteenKinds), kNormalProfile), HandAim(RiichiTurn(kSixPairs), NoYakuPlay())}) {
            EXPECT_EQ(plain.Distance(six, 0), Shanten(six, 0));
            EXPECT_EQ(IdsOf(plain.Improving(six, 0)), IdsOf(FixedImprovingTiles(six, 0)));
        }
    }

    TEST(ComputerRiichiTest, AClosedHandOfFivePairsKeepsItsPairs) {
        const TileCounts kept = KeptAfterTheChoice(RiichiTurn("1p 1p 3p 3p 5s 5s 7s 7s 9m 9m Ew Gd Wd 2m"));

        for (const char* pair : {"1p", "3p", "5s", "7s", "9m"}) {
            EXPECT_EQ(kept[T(pair).Id()], 2) << pair;
        }
    }

    TEST(ComputerRiichiTest, TwelveKindsOfOrphansKeepTheirWayToThirteenOrphans) {
        const TableView view = RiichiTurn("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Wd Gd 4p 5p");

        const TileCounts kept = KeptAfterTheChoice(view);

        EXPECT_EQ(CountOrphanKinds(kept), 12);
        EXPECT_LT(CountOrphanKinds(KeptAfterTheChoice(view, NoYakuPlay())), 12) << "the sets alone keep the two dots";
    }

    TEST(ComputerRiichiTest, NineKindsOfOrphansCallTheAbortAndTenPlayOn) {
        TableView nine = RiichiTurn("1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 5s 6s");
        nine.legal.push_back(HandAction::MakeAbortDraw());
        TableView ten = RiichiTurn("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw 3p 4p 5s 6s");
        ten.legal.push_back(HandAction::MakeAbortDraw());

        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(ComputerPlayer(1, level).Choose(nine), HandAction::MakeAbortDraw()) << LevelNumber(level);
            EXPECT_EQ(ComputerPlayer(1, level).Choose(ten).kind, ActionKind::Discard) << LevelNumber(level);
        }
        EXPECT_EQ(ComputerPlayer(1, NoYakuPlay()).Choose(nine).kind, ActionKind::Discard);
    }

    TEST(ComputerRiichiTest, TheAdviceTheCardAndTheCoachNameTheAbort) {
        TableView view = RiichiTurn("1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 5s 6s");
        view.legal.push_back(HandAction::MakeAbortDraw());

        const Explanation explained = Require(ExplainAdvice(view));
        ASSERT_TRUE(explained.turn.has_value());
        EXPECT_EQ(explained.turn->step, TurnStep::Abort);
        EXPECT_EQ(explained.Action(), HandAction::MakeAbortDraw());
        const UIStrings& strings = ShippedWords();
        const HintCard card = MakeAdviceCard(strings, view, explained, {});
        EXPECT_EQ(card.title, Tr(strings, "hints.advice.abortDraw"));
        ASSERT_EQ(card.footer.size(), 1U);
        EXPECT_EQ(card.footer.front(), Tr(strings, "hints.why.abortDraw"));

        EXPECT_FALSE(JudgeMove(view, HandAction::MakeAbortDraw()).has_value());
        const CoachNote note = Require(JudgeMove(view, HandAction::MakeDiscard(T("5s"))));
        EXPECT_EQ(note.advised, HandAction::MakeAbortDraw());
        const HintCard noted = MakeNoteCard(strings, note, {});
        ASSERT_EQ(noted.rows.size(), 2U);
        EXPECT_EQ(noted.rows.front().move, Tr(strings, "hints.card.abortDraw"));
    }

    TEST(ComputerRiichiTest, UnderEveryShippedPresetTheKnobChangesNoActionOfAMatchsFirstHands) {
        // The level with the most to lose: the plan and the weights of the profiles the gate switches off
        constexpr uint32_t kSeeds = 2;
        constexpr int kHands = 2;
        for (const RulePreset& preset : ShippedRulePresets()) {
            MahjongSettings settings;
            ApplyPreset(settings, preset);
            for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
                Match on;
                Match off;
                ASSERT_TRUE(on.Start(settings, seed).has_value()) << preset.name.ToStringView().data();
                ASSERT_TRUE(off.Start(settings, seed).has_value()) << preset.name.ToStringView().data();
                ComputerTable onTable(seed, kLevel7Profile);
                ComputerTable offTable(seed, NoYakuPlay(kLevel7Profile));
                for (int hand = 0; hand < kHands && on.GetPhase() == MatchPhase::InHand; ++hand) {
                    while (on.Hand().GetPhase() != Phase::Finished) {
                        const StepResult made = onTable.Step(on.Hand());
                        const StepResult before = offTable.Step(off.Hand());
                        ASSERT_TRUE(made.has_value() && before.has_value()) << preset.name.ToStringView().data() << " seed " << seed;
                        ASSERT_EQ(*made, *before) << preset.name.ToStringView().data() << " seed " << seed;
                    }
                    ASSERT_TRUE(on.EndHand() && off.EndHand());
                    onTable.StartHand();
                    offTable.StartHand();
                }
                EXPECT_EQ(on.Scores(), off.Scores()) << preset.name.ToStringView().data() << " seed " << seed;
            }
        }
    }

    TEST(ComputerRiichiTest, AnOpenHandWithAValueSetIsMeasuredBySetsAlone) {
        const char* rest = "1p 2p 3p 5s 6s 9m 9m 4m Ew Sw";
        EXPECT_EQ(DistanceOf(OpenTurn(rest, {OpenPung(T("Rd"))})), Shanten(CountsOf(rest), 1));

        const TableView concealed = OpenTurn("Gd Gd Gd 4m 5m 9s 9s 1s Sw 8p", {OpenChow(T("1p"))});
        EXPECT_EQ(DistanceOf(concealed), Shanten(CountsOf("4m 5m 9s 9s 1s Sw 8p"), 2)) << "the triplet is the set";
    }

    TEST(ComputerRiichiTest, AValuePairIsARouteWhileItsThirdCopyIsUnseen) {
        const char* hand = "Gd Gd 4m 5m 6m 9s 9s 2s 3s 8p";
        TableView view = OpenTurn(hand, {OpenChow(T("1p"))});

        EXPECT_EQ(DistanceOf(view), 1) << "ready but for the third dragon";
        EXPECT_EQ(ImprovingOf(view), IdsOf("1s 4s Gd"));

        view.visible[T("Gd").Id()] = kCopiesPerTile;
        EXPECT_GT(DistanceOf(view), 1);
    }

    TEST(ComputerRiichiTest, SimplesAloneAreARouteCountedOverTheSimplesHeld) {
        // Two sets and a pair of simples: the third set has to come whole, which the tiles left out do not start
        const TableView view = OpenTurn("3s 4s 5s 6m 7m 8m 5p 5p 1s 9m", {OpenChow(T("2p"))});

        EXPECT_EQ(DistanceOf(view), 2);
        const Vector<int> improving = ImprovingOf(view);
        EXPECT_EQ(improving.size(), static_cast<size_t>(kSuitCount * (kRanksPerSuit - 2))) << "every simple";
        for (const int id : improving) {
            EXPECT_TRUE(Tile{static_cast<uint8_t>(id)}.IsSimple()) << id;
        }
    }

    TEST(ComputerRiichiTest, OneSuitWithHonoursIsARouteAndAHandMayHaveNone) {
        const TableView suit = OpenTurn("4p 5p 6p 7p 8p 9p Sw Sw 5s 9m", {OpenChow(T("1p"))});
        EXPECT_EQ(DistanceOf(suit), 2);
        const Vector<int> improving = ImprovingOf(suit);
        EXPECT_NE(eastl::find(improving.begin(), improving.end(), T("1p").Id()), improving.end());
        EXPECT_EQ(eastl::find(improving.begin(), improving.end(), T("5s").Id()), improving.end());

        const TableView none = OpenTurn("4m 5m 6m 9m Sw Sw 7p", {OpenChow(T("1p")), OpenChow(T("1s"))});
        EXPECT_EQ(DistanceOf(none), kNoRouteDistance);
        EXPECT_TRUE(ImprovingOf(none).empty());
    }

    TEST(ComputerRiichiTest, AChowThatLeavesNoYakuIsPassed) {
        const HandAction chow = HandAction::MakeClaim(ClaimKind::Chow, T("1p"));
        const TableView view = Window("1p 2p 4s 5s 6s 7s 3m 4m 9m 9m Sw Nw Wd", "3p", chow);

        EXPECT_EQ(Decided(view), HandAction::MakePass());
        EXPECT_EQ(Decided(view, NoYakuPlay()), chow) << "the chow brings the sets nearer";
    }

    TEST(ComputerRiichiTest, AValuePungIsTakenAtAnEqualDistance) {
        const HandAction pung = HandAction::MakeClaim(ClaimKind::Pung);
        const TableView view = Window("Rd Rd 1p 2p 4s 5s 8s 9s 3m 4m Sw Nw 7p", "Rd", pung);

        ASSERT_EQ(DistanceOf(view), RateClaim(view, pung, ValueTilesOf(view), HandAim(view, kNormalProfile)).shanten);
        EXPECT_EQ(Decided(view), pung);
    }

    TEST(ComputerRiichiTest, AChowThatKeepsTheRouteOfSimplesIsTakenBesideAPairOfTerminals) {
        const HandAction chow = HandAction::MakeClaim(ClaimKind::Chow, T("3p"));
        const TableView view = Window("3p 4p 5m 5m 1s 1s 7s 8s 2m 3m 6p 7p Sw", "5p", chow);

        ASSERT_EQ(Decided(view), chow);
        const TableView after = ViewAfterClaim(view, chow);
        EXPECT_LT(DistanceOf(after), DistanceOf(view));
        const Tile thrown = Decided(after).tile;
        EXPECT_TRUE(thrown == T("1s") || thrown == T("Sw")) << thrown.Id();
    }

    TEST(ComputerRiichiTest, AnOpenHandOfOneSuitThrowsTheSetOutsideIt) {
        const TableView view = OpenTurn("2p 3p 5p 6p 9p 9p Sw 5s 6s 7s Nw", {OpenChow(T("1p"))});

        EXPECT_EQ(Decided(view).tile.Suit(), TileSuit::Bamboo);
        EXPECT_FALSE(Decided(view, NoYakuPlay()).tile.IsSuit()) << "the sets alone keep the three of bamboo";
    }

    TEST(ComputerRiichiTest, AConcealedKongThatBreaksTheOnlyRouteIsNotMade) {
        TableView view = OpenTurn("9m 9m 9m 9m 3s 4s 5s 6m 7m 6p 6p", {OpenChow(T("2p"))});
        view.legal.push_back(HandAction::MakeConcealedKong(T("9m")));

        EXPECT_EQ(Decided(view), HandAction::MakeDiscard(T("9m")));
        EXPECT_EQ(Decided(view, NoYakuPlay()).kind, ActionKind::ConcealedKong);
    }

    TEST(ComputerRiichiTest, EveryClaimOfAComputerLeavesAHandWithARouteToAYaku) {
        constexpr uint32_t kSeeds = 12;
        int claims = 0;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(RiichiSettings(), seed).has_value());
            ComputerTable table(seed);
            while (match.GetPhase() == MatchPhase::InHand) {
                HandModel& hand = match.Hand();
                while (hand.GetPhase() != Phase::Finished) {
                    const Seat actor = ComputerTable::NextActor(hand);
                    const StepResult step = table.Step(hand);
                    ASSERT_TRUE(step.has_value()) << "seed " << seed;
                    // A claim of the window is not taken while another seat may still outbid it, or once one has
                    if (step->kind == ActionKind::Claim && step->claim != ClaimKind::Mahjong && hand.GetPhase() == Phase::Discard && hand.CurrentSeat() == actor) {
                        ++claims;
                        EXPECT_LT(DistanceOf(MakeTableView(hand, actor)), kNoRouteDistance) << "seed " << seed;
                    }
                }
                ASSERT_TRUE(match.EndHand());
                table.StartHand();
            }
        }
        EXPECT_GT(claims, 0);
    }

}  // namespace BECore::Mahjong::Tests
