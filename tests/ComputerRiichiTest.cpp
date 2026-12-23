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

/// The computer player under the preset `riichi`: what it measures a hand towards and what it does with it.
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

        /// A closed hand that may declare on 1m and 4m by discarding the east wind.
        constexpr const char* kRiichiHand = "1p 2p 3p 4p 5p 6p 7s 8s 9s 2m 3m 9m 9m Ew";

        LevelProfile SkipsNothing(ComputerLevel level) {
            LevelProfile profile = ProfileOf(level);
            profile.skipAcceptancePercent = 0;
            profile.skipDeclarationPercent = 0;
            profile.skipClaimPercent = 0;
            return profile;
        }

        /// The waiting discard of `tile` among those of `view`, judged as the computer that plays for a yaku judges them.
        Optional<WaitingDiscard> WaitOf(const TableView& view, const char* tile, bool declaring) {
            for (const WaitingDiscard& discard : WaitingDiscards(view, declaring, false, true, true)) {
                if (discard.tile == T(tile)) {
                    return discard;
                }
            }
            return std::nullopt;
        }

        /// Seat 1 has declared, and it has thrown `safe`, which it therefore cannot win on.
        TableView AgainstADeclaration(TableView view, const char* safe) {
            view.seats[kSeat1].callingDeclared = true;
            view.seats[kSeat1].discardedKinds[T(safe).Id()] = 1;
            ++view.visible[T(safe).Id()];
            return view;
        }

        /// Far from a ready hand whatever it throws.
        constexpr const char* kFarHand = "1p 4p 7p 2s 5s 8s 3m 6m 9m Ew Sw Ww 5p 2m";

        LevelProfile NeverFolds() {
            LevelProfile profile = kNormalProfile;
            profile.foldShanten = 0;
            return profile;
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
            if (preset.name == RiichiPreset().name) {
                continue;  // the one preset the gate is for
            }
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
            if (preset.name == RiichiPreset().name) {
                continue;  // there the knob is what changes the play
            }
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

    TEST(ComputerRiichiTest, AKongThatBreaksAWaitOnAYakuNoRouteAimsAtIsNotMade) {
        // Three coloured chows, waiting on the 9p or the south wind: each kong takes a tile of the chow of characters. Two suits
        // and terminals are laid before it, so the routes call the hand equally far with the kong and without
        TableView concealed = OpenTurn("1m 1m 1m 1m 2m 3m 9p Sw", {OpenChow(T("1p")), OpenChow(T("1s"))});
        concealed.legal.push_back(HandAction::MakeConcealedKong(T("1m")));
        TableView added = OpenTurn("1s 2s 3s 1m 2m 3m 9p Sw", {OpenPung(T("1m")), OpenChow(T("1p"))});
        added.legal.push_back(HandAction::MakeUpgradeKong(T("1m")));

        for (const TableView& view : {concealed, added}) {
            MahjongRng rng(1);
            const TurnDecision decision = DecideTurn(view, rng);
            EXPECT_EQ(decision.step, TurnStep::KeepWaiting);
            EXPECT_TRUE(decision.action == HandAction::MakeDiscard(T("9p")) || decision.action == HandAction::MakeDiscard(T("Sw")));
            EXPECT_EQ(Decided(view, NoYakuPlay()).kind, ActionKind::Discard) << "the sets alone never made it";
            TableView classic = view;
            classic.rules = RuleSet();
            EXPECT_EQ(Decided(classic).kind, ActionKind::Discard);
        }
    }

    TEST(ComputerRiichiTest, AKongThatKeepsALiveWaitIsMade) {
        // Terminals in every set: the hand waits on the south wind with the four nines laid too
        TableView apart = OpenTurn("1s 2s 3s 9m 9m 9m 9m Sw", {OpenPung(T("1m")), OpenChow(T("1p"))});
        apart.legal.push_back(HandAction::MakeConcealedKong(T("9m")));
        EXPECT_EQ(Decided(apart), HandAction::MakeConcealedKong(T("9m")));

        // Without a 9m the hand waits on 7m and 8m, with the kong laid on 8m alone, and three coloured chows win on either
        TableView narrowed = OpenTurn("1m 2m 3m 8m 9m 9m 9m 9m", {OpenChow(T("1p")), OpenChow(T("1s"))});
        narrowed.legal.push_back(HandAction::MakeConcealedKong(T("9m")));
        EXPECT_EQ(Decided(narrowed), HandAction::MakeConcealedKong(T("9m")));

        narrowed.visible[T("8m").Id()] = kCopiesPerTile;
        EXPECT_EQ(Decided(narrowed), HandAction::MakeDiscard(T("9m"))) << "no 8m is left to come";
    }

    TEST(ComputerRiichiTest, AKongThatLeavesAShapeWithNoYakuToWaitIsNotMade) {
        // Terminals in every set wins on 7m; the 8m that waits after the kong would be a pair of simples
        TableView view = OpenTurn("1s 2s 3s 8m 9m 9m 9m 9m", {OpenPung(T("1m")), OpenChow(T("1p"))});
        view.legal.push_back(HandAction::MakeConcealedKong(T("9m")));

        EXPECT_EQ(Decided(view), HandAction::MakeDiscard(T("9m")));
    }

    TEST(ComputerRiichiTest, TheCoachNotesAKongThatBreaksTheWait) {
        TableView view = OpenTurn("1s 2s 3s 1m 2m 3m 9p Sw", {OpenPung(T("1m")), OpenChow(T("1p"))});
        const HandAction kong = HandAction::MakeUpgradeKong(T("1m"));
        view.legal.push_back(kong);
        const HandAction advised = Require(ExplainAdvice(view)).Action();
        ASSERT_EQ(advised.kind, ActionKind::Discard);

        const CoachNote note = Require(JudgeMove(view, kong));

        EXPECT_EQ(note.advised, advised);
        EXPECT_FALSE(JudgeMove(view, advised).has_value());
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

    TEST(ComputerRiichiTest, EveryLevelDeclaresAClosedWaitThatHasATileToCome) {
        const TableView view = RiichiTurn(kRiichiHand);

        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(ComputerPlayer(1, SkipsNothing(level)).Choose(view), HandAction::MakeDiscard(T("Ew"), true)) << LevelNumber(level);
        }
        EXPECT_FALSE(Decided(view, NoYakuPlay()).declareCalling) << "under riichi the declaration does not pay by the rows";
    }

    TEST(ComputerRiichiTest, NoDeclarationOnADeadWaitATooShortWallOrWithoutTheStake) {
        TableView dead = RiichiTurn(kRiichiHand);
        dead.visible[T("1m").Id()] = kCopiesPerTile;
        dead.visible[T("4m").Id()] = kCopiesPerTile;
        EXPECT_FALSE(Decided(dead).declareCalling);

        TableView late = RiichiTurn(kRiichiHand);
        late.liveCount = kSeatCount - 1;
        EXPECT_FALSE(Decided(late).declareCalling);
        late.liveCount = kSeatCount;
        EXPECT_TRUE(Decided(late).declareCalling);

        // The model lists no declaring discard to a seat that cannot pay
        TableView poor = RiichiTurn(kRiichiHand);
        poor.shortOfStake[kSeat0] = true;
        eastl::erase_if(poor.legal, [](const HandAction& action) { return action.declareCalling; });
        EXPECT_EQ(Decided(poor), HandAction::MakeDiscard(T("Ew")));
    }

    TEST(ComputerRiichiTest, ADeclarationTakesTheWaitThatIsNotInFuritenBeforeTheWiderOne) {
        // Without its 3m the hand waits on 1m and 4m (8 copies), without its 2m on 3m and 5m (4 copies)
        TableView view = RiichiTurn("1p 2p 3p 4p 5p 6p 7s 8s 9s 2m 3m 3m 5m 5m");
        ASSERT_EQ(Decided(view), HandAction::MakeDiscard(T("3m"), true));
        ASSERT_FALSE(Require(WaitOf(view, "3m", true)).furiten);

        view.own.discardedKinds[T("4m").Id()] = 1;
        ++view.visible[T("4m").Id()];

        EXPECT_TRUE(Require(WaitOf(view, "3m", true)).furiten);
        EXPECT_FALSE(Require(WaitOf(view, "2m", true)).furiten);
        EXPECT_EQ(Decided(view), HandAction::MakeDiscard(T("2m"), true));
        EXPECT_EQ(Require(WaitOf(view, "3m", true)).copies, 7) << "a wait in furiten still wins by a self-draw";
    }

    TEST(ComputerRiichiTest, TheDiscardThatLeavesTheWaitAndAMissedWinPutItInFuriten) {
        // A complete hand: without a seven of characters it waits on 4m and 7m
        const TableView complete = RiichiTurn("1p 2p 3p 4p 5p 6p 7s 8s 9s 4m 5m 6m 7m 7m");
        EXPECT_TRUE(Require(WaitOf(complete, "7m", false)).furiten);

        TableView view = RiichiTurn(kRiichiHand);
        view.own.passedWin = true;
        EXPECT_FALSE(Require(WaitOf(view, "Ew", false)).furiten) << "the discard forgets the win an undeclared hand missed";
        view.own.callingDeclared = true;
        EXPECT_TRUE(Require(WaitOf(view, "Ew", false)).furiten);
    }

    TEST(ComputerRiichiTest, AnOpenHandWithNoYakuHasNoWait) {
        const TableView view = OpenTurn("4m 5m 6m 7s 8s 9s 2s 3s 9m 9m Wd", {OpenChow(T("1p"))});

        EXPECT_FALSE(WaitingDiscards(view, false, false, false, true).empty()) << "the shape waits on 1s and 4s";
        EXPECT_TRUE(WaitingDiscards(view, false, false, true, true).empty());
    }

    TEST(ComputerRiichiTest, TheCoachSaysNothingAgainstADeclarationWhereTheComputerWouldNotMakeOne) {
        TableView view = RiichiTurn(kRiichiHand);
        view.liveCount = kSeatCount - 1;

        const CoachNote note = Require(JudgeMove(view, HandAction::MakeDiscard(T("Ew"), true)));

        EXPECT_EQ(note.advised, HandAction::MakeDiscard(T("Ew")));
        EXPECT_FALSE(note.declaredForNothing);
    }

    TEST(ComputerRiichiTest, ADoraIsTheLastOfEqualDiscards) {
        TableView view = RiichiTurn("1p 2p 3p 4p 5p 6p 7s 8s 9s 2m 3m 8p Sw Nw");
        // The indicator before the south wind
        view.doraIndicators.push_back(T("Ew"));
        ++view.visible[T("Ew").Id()];

        for (uint32_t seed = 1; seed <= 8; ++seed) {
            MahjongRng rng(seed);
            EXPECT_EQ(ChooseTurnAction(view, rng), HandAction::MakeDiscard(T("Nw"))) << seed;
        }
        const ValueTiles values = ValueTilesOf(view);
        EXPECT_EQ(KeepValue(view, Tile::RedFive(TileSuit::Dots), values, true), kKeepValueTile);
        EXPECT_EQ(KeepValue(view, Tile::RedFive(TileSuit::Dots), values, false), kKeepSimple);
        EXPECT_EQ(KeepValue(view, T("Sw"), values, false), kKeepWorthless);
    }

    TEST(ComputerRiichiTest, TheClaimRatingDoesNotCountADiscardTheClaimBars) {
        // The chow 2p 3p 4p leaves a ready hand by discarding 5p, which the claim of the 2p bars
        const HandAction chow = HandAction::MakeClaim(ClaimKind::Chow, T("2p"));
        TableView view = Window("3p 4p 5p 5s 6s 7s 3m 4m 5m 8m 8m 2s 2s", "2p", chow);

        const DiscardRating barred = RateClaim(view, chow);
        view.rules.noKuikae = false;
        const DiscardRating free = RateClaim(view, chow);

        EXPECT_EQ(free.tile, T("5p"));
        EXPECT_EQ(free.shanten, 0);
        EXPECT_NE(barred.tile, T("5p"));
        EXPECT_GT(barred.shanten, free.shanten);
    }

    TEST(ComputerRiichiTest, MatchesUnderRiichiHoldDeclaredWins) {
        constexpr uint32_t kSeeds = 6;
        int declaredWins = 0;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            Match match;
            ASSERT_TRUE(match.Start(RiichiSettings(), seed).has_value());
            ComputerTable table(seed);
            while (match.GetPhase() == MatchPhase::InHand) {
                HandModel& hand = match.Hand();
                while (hand.GetPhase() != Phase::Finished) {
                    ASSERT_TRUE(table.Step(hand).has_value()) << "seed " << seed;
                }
                const HandResult result = Require(hand.Result());
                declaredWins += result.kind == ResultKind::Win && hand.GetHand(result.winner).callingDeclared ? 1 : 0;
                ASSERT_TRUE(match.EndHand());
                table.StartHand();
            }
        }
        EXPECT_GT(declaredWins, static_cast<int>(kSeeds));
    }

    TEST(ComputerRiichiTest, AFarHandGivesWayToADeclarationWithTheSafestTile) {
        const TableView view = AgainstADeclaration(RiichiTurn(kFarHand), "3m");

        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(ComputerPlayer(1, level).Choose(view), HandAction::MakeDiscard(T("3m"))) << LevelNumber(level);
        }
        MahjongRng rng(1);
        EXPECT_EQ(DecideTurn(view, rng).step, TurnStep::Fold);
        EXPECT_NE(DecideTurn(view, rng, NeverFolds()).step, TurnStep::Fold);
        EXPECT_NE(Decided(view, NeverFolds()), HandAction::MakeDiscard(T("3m"))) << "efficiency keeps the three of characters";
        EXPECT_NE(Decided(view, NoYakuPlay()), HandAction::MakeDiscard(T("3m")));
    }

    TEST(ComputerRiichiTest, AFarHandClaimsNothingAgainstADeclaration) {
        const HandAction pung = HandAction::MakeClaim(ClaimKind::Pung);
        const TableView quiet = Window("Rd Rd 1p 2p 4s 5s 8s 9s 3m 4m Sw Nw 7p", "Rd", pung);
        const TableView view = AgainstADeclaration(quiet, "5s");
        ASSERT_EQ(Decided(quiet), pung);

        MahjongRng rng(1);
        const ClaimDecision decision = DecideClaim(view, rng);

        EXPECT_EQ(decision.action, HandAction::MakePass());
        EXPECT_EQ(decision.step, ClaimStep::Fold);
        EXPECT_EQ(Decided(view, NeverFolds()), pung);
        const UIStrings& strings = ShippedWords();
        const HintCard card = MakeAdviceCard(strings, view, Require(ExplainAdvice(view)), {});
        ASSERT_FALSE(card.footer.empty());
        EXPECT_EQ(card.footer.front(), Tr(strings, "hints.why.pass.fold.riichi"));
        const CoachNote note = Require(JudgeMove(view, pung));
        EXPECT_TRUE(note.defends);
        EXPECT_EQ(MakeNoteCard(strings, note, {}).footer.front(), Tr(strings, "coach.fold"));
    }

    TEST(ComputerRiichiTest, AReadyHandPushesAgainstADeclaration) {
        const TableView view = AgainstADeclaration(RiichiTurn(kRiichiHand), "9m");

        EXPECT_EQ(Decided(view), HandAction::MakeDiscard(T("Ew"), true));
    }

    TEST(ComputerRiichiTest, TheCoachAgreesWithAnyDiscardAsSafeAndNotesAPush) {
        TableView view = AgainstADeclaration(AgainstADeclaration(RiichiTurn(kFarHand), "5s"), "8s");
        const Explanation explained = Require(ExplainAdvice(view));
        ASSERT_TRUE(explained.turn.has_value());
        ASSERT_EQ(explained.turn->step, TurnStep::Fold);
        const HandAction advised = explained.Action();
        ASSERT_TRUE(advised == HandAction::MakeDiscard(T("5s")) || advised == HandAction::MakeDiscard(T("8s")));
        const HandAction other = HandAction::MakeDiscard(advised.tile == T("5s") ? T("8s") : T("5s"));

        EXPECT_FALSE(JudgeMove(view, other).has_value());
        const CoachNote note = Require(JudgeMove(view, HandAction::MakeDiscard(T("5p"))));
        EXPECT_TRUE(note.defends);

        const UIStrings& strings = ShippedWords();
        const HintCard card = MakeAdviceCard(strings, view, explained, {});
        ASSERT_EQ(card.footer.size(), kMaxCardFooter);
        EXPECT_EQ(card.footer.front(), Tr(strings, "hints.why.fold.riichi"));
        EXPECT_EQ(MakeNoteCard(strings, note, {}).footer.front(), Tr(strings, "coach.fold"));
    }

    TEST(ComputerRiichiTest, AWaitOnAYakuNoRouteAimsAtIsNeitherBrokenNorGivenUp) {
        // All pungs, ready on the 2s and the south wind: no value set, a terminal pung and three suits
        TableView turn = AgainstADeclaration(OpenTurn("9s 9s 9s 5m 5m 5m 2s 2s Sw Sw 7p", {OpenPung(T("1p"))}), "5s");
        ASSERT_GE(DistanceOf(turn), kFoldShanten) << "the routes call the hand far";

        MahjongRng rng(1);
        const TurnDecision kept = DecideTurn(turn, rng);
        EXPECT_EQ(kept.step, TurnStep::KeepWaiting);
        EXPECT_EQ(kept.action, HandAction::MakeDiscard(T("7p")));

        TableView window = OpenTurn("9s 9s 9s 5m 5m 5m 2s 2s Sw Sw", {OpenPung(T("1p"))});
        window.phase = Phase::Claim;
        window.currentSeat = kSeat3;
        window.pendingTile = T("2s");
        window.legal = {HandAction::MakePass(), HandAction::MakeClaim(ClaimKind::Pung)};
        EXPECT_EQ(DecideClaim(window, rng).step, ClaimStep::WaitingHand);
    }

}  // namespace BECore::Mahjong::Tests
