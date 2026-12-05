#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/HandTestSupport.h>
#include <tests/MatchTestSupport.h>

/// The golden of the Normal player: the final scores of four whole matches; a profile knob at 0 draws nothing from the rng.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kFirstGoldenSeed = 700;
        constexpr int kGoldenMatchCount = 4;
        constexpr int kWholeHands = 6;

        /// The final scores of the 16-hand match (`SettingsOf(0)`, flowers off) of each seed 700..703 played by four computers.
        constexpr SeatScores kGoldenScores[kGoldenMatchCount] = {
            {2780, 2550, 1910, 760},
            {1790, 1370, 2810, 2030},
            {1480, 2560, 2060, 1900},
            {2490, 2250, 1750, 1510},
        };

        /// Every action of `kWholeHands` hands played by a table, in order.
        Vector<HandAction> PlayActions(ComputerTable& table, uint32_t seed) {
            Vector<HandAction> actions;
            Match match;
            EXPECT_TRUE(match.Start(SettingsOf(0), seed).has_value());
            for (int hand = 0; hand < kWholeHands && match.GetPhase() == MatchPhase::InHand; ++hand) {
                while (match.Hand().GetPhase() != Phase::Finished) {
                    const StepResult step = table.Step(match.Hand());
                    EXPECT_TRUE(step.has_value());
                    if (!step) {
                        return actions;
                    }
                    actions.push_back(*step);
                }
                EXPECT_TRUE(match.EndHand().has_value());
                table.StartHand();
            }
            return actions;
        }

        /// Every (actor, action) of `kWholeHands` hands played by a table, in order.
        Vector<Pair<Seat, HandAction>> PlayActed(ComputerTable& table, uint32_t seed) {
            Vector<Pair<Seat, HandAction>> acted;
            Match match;
            EXPECT_TRUE(match.Start(SettingsOf(0), seed).has_value());
            for (int hand = 0; hand < kWholeHands && match.GetPhase() == MatchPhase::InHand; ++hand) {
                while (match.Hand().GetPhase() != Phase::Finished) {
                    const Seat actor = ComputerTable::NextActor(match.Hand());
                    const StepResult step = table.Step(match.Hand());
                    EXPECT_TRUE(step.has_value());
                    if (!step) {
                        return acted;
                    }
                    acted.emplace_back(actor, *step);
                }
                EXPECT_TRUE(match.EndHand().has_value());
                table.StartHand();
            }
            return acted;
        }

        /// The same actions as `PlayActions`, made by four players, seat `i` at `levels[i]`, seeded `SeatSeed(seed, seat)` (what
        /// `ComputerTable` is).
        Vector<HandAction> PlayActionsByPlayers(uint32_t seed, const SeatLevels& levels) {
            Vector<ComputerPlayer> players;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                players.push_back(ComputerPlayer(SeatSeed(seed, seat), levels[static_cast<size_t>(seat)]));
            }
            Vector<HandAction> actions;
            Match match;
            EXPECT_TRUE(match.Start(SettingsOf(0), seed).has_value());
            for (int hand = 0; hand < kWholeHands && match.GetPhase() == MatchPhase::InHand; ++hand) {
                while (match.Hand().GetPhase() != Phase::Finished) {
                    const Seat actor = ComputerTable::NextActor(match.Hand());
                    const Optional<HandAction> action = players[actor].Decide(match.Hand(), actor);
                    EXPECT_TRUE(action.has_value());
                    if (!action || !match.Hand().Apply(actor, *action)) {
                        return actions;
                    }
                    actions.push_back(*action);
                }
                EXPECT_TRUE(match.EndHand().has_value());
                for (ComputerPlayer& player : players) {
                    player.StartHand();
                }
            }
            return actions;
        }

        constexpr uint32_t kRngSeed = 1;
        constexpr uint32_t kRngSeeds = 8;
        constexpr int kRandomHands = 20;
        constexpr uint32_t kRandomFirstSeed = 700;

        /// A profile with one knob at 100 percent and the others as Normal's.
        LevelProfile Always(int LevelProfile::* knob) {
            LevelProfile profile = kNormalProfile;
            profile.*knob = kPercentBase;
            return profile;
        }

        HandAction TurnChoice(const HandModel& model, Seat seat, const LevelProfile& profile, uint32_t rngSeed = kRngSeed) {
            const TableView view = MakeTableView(model, seat);
            MahjongRng rng(rngSeed);
            return ChooseTurnAction(view, rng, profile);
        }

        HandAction ClaimChoice(const HandModel& model, Seat seat, const LevelProfile& profile, uint32_t rngSeed = kRngSeed) {
            const TableView view = MakeTableView(model, seat);
            MahjongRng rng(rngSeed);
            return ChooseClaimAction(view, rng, profile);
        }

        // East waits on 4p and 7p with a pair of east winds once it has discarded: the 6p goes and the wait is declared.
        HandModel DeclarationModel() {
            return MakeModel(SpecOf("1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p 6p Ew", "Ew"));
        }

        // East draws the red dragon into 123s 456s 789m 5p 6p 9p Nw: shanten 1 whichever of 9p, Nw and Rd goes.
        HandModel DiscardModel() {
            return MakeModel(SpecOf("1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p 9p Nw", "Rd"));
        }

    }  // namespace

    TEST(ComputerLevelTest, TheLevelsAreTheNumbersFromOneToTheTopAndTheirTextsRoundTrip) {
        EXPECT_EQ(kLevelCount, 8);  // a new level needs a look at every table of levels
        int expected = kMinLevel;
        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(LevelNumber(level), expected);
            EXPECT_EQ(LevelOf(expected), level);
            const StringView text = LevelText(level);
            EXPECT_EQ(text, StringView(BECore::ToString(expected)));
            EXPECT_EQ(TryParseLevel(text), level) << ToStd(text);
            ++expected;
        }
        EXPECT_EQ(LevelNumber(ComputerLevel::Easy), 1);
        EXPECT_EQ(LevelNumber(ComputerLevel::Normal), 5);
        EXPECT_EQ(ComputerLevel{}, ComputerLevel::Normal);
        EXPECT_FALSE(LevelOf(0).has_value());
        EXPECT_FALSE(LevelOf(kMaxLevel + 1).has_value());
        EXPECT_FALSE(LevelOf(kRetiredMaxLevel).has_value());
        EXPECT_FALSE(LevelOf(-5).has_value());
    }

    TEST(ComputerLevelTest, DataWrittenBeforeReadsARetiredLevelAsTheTopAndNothingElseNew) {
        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(StoredLevelOf(LevelNumber(level)), level);
            EXPECT_EQ(TryParseStoredLevel(LevelText(level)), level) << ToStd(LevelText(level));
        }
        for (const int number : {9, 10}) {
            EXPECT_EQ(StoredLevelOf(number), ComputerLevel{kMaxLevel}) << number;
            EXPECT_EQ(TryParseStoredLevel(StringView(BECore::ToString(number))), ComputerLevel{kMaxLevel}) << number;
        }
        EXPECT_FALSE(StoredLevelOf(0).has_value());
        EXPECT_FALSE(StoredLevelOf(11).has_value());
        for (const char* text : {"0", "11", "09", " 9", "10 ", "easy", ""}) {
            EXPECT_FALSE(TryParseStoredLevel(text).has_value()) << "'" << text << "'";
        }
    }

    TEST(ComputerLevelTest, ParsingTakesTheNumbersOnlyAndTheOldNamesOnlyAsNames) {
        for (const char* text : {"Easy", "easy", "normal", "", "0", "9", "10", "11", "01", "+1", "1 ", " 1", "1.0", "ten", "hard", "5\n"}) {
            EXPECT_FALSE(TryParseLevel(text).has_value()) << "'" << text << "'";
        }
        EXPECT_EQ(TryParseLevelName("easy"), ComputerLevel::Easy);
        EXPECT_EQ(TryParseLevelName("normal"), ComputerLevel::Normal);
        for (const char* text : {"Easy", "EASY", "", "hard", "Hard", "medium", "Normal", "norma", "normall", "1", "5", "easy\n"}) {
            EXPECT_FALSE(TryParseLevelName(text).has_value()) << "'" << text << "'";
        }
    }

    TEST(ComputerLevelTest, TheDefaultIsNormal) {
        EXPECT_EQ(kDefaultLevel, ComputerLevel::Normal);
    }

    TEST(ComputerLevelTest, TheTableReportsItsLevelAndGivesEverySeatTheLevel) {
        for (const ComputerLevel level : kAllLevels) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_EQ(ComputerTable(5, level).LevelOf(seat), level);
            }
            EXPECT_EQ(ComputerPlayer(5, level).Level(), level);
        }
        // The seat seeds do not depend on the level, so a table of a level plays exactly what four players of that level seeded
        // `SeatSeed(seed, seat)` play: every seat has the level of the table (a seat at another level would play other actions). The
        // actions of Easy and Normal differ.
        Vector<Vector<HandAction>> byLevel;
        for (const ComputerLevel level : kAllLevels) {
            ComputerTable table(31, level);
            const Vector<HandAction> played = PlayActions(table, 31);
            ASSERT_FALSE(played.empty());
            EXPECT_EQ(PlayActionsByPlayers(31, UniformLevels(level)), played) << ToStd(LevelText(level));
            byLevel.push_back(played);
        }
        EXPECT_NE(byLevel[LevelNumber(ComputerLevel::Easy) - kMinLevel], byLevel[LevelNumber(ComputerLevel::Normal) - kMinLevel]);
    }

    TEST(ComputerLevelTest, SeatLevelsHoldFourLevelsAndUniformLevelsRepeatsOne) {
        for (const ComputerLevel level : kAllLevels) {
            const SeatLevels uniform = UniformLevels(level);
            ASSERT_EQ(uniform.size(), static_cast<size_t>(kSeatCount));
            for (const ComputerLevel entry : uniform) {
                EXPECT_EQ(entry, level);
            }
        }
        EXPECT_EQ((SeatLevels{ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{5}, ComputerLevel{8}}[3]), ComputerLevel{8});
    }

    TEST(ComputerLevelTest, EverySeatOfATableHasItsOwnLevel) {
        const SeatLevels levels{ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{5}, ComputerLevel{8}};
        const ComputerTable table(7, levels);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(table.LevelOf(seat), levels[static_cast<size_t>(seat)]) << "seat " << seat;
        }
        EXPECT_EQ(table.LevelOf(kNoSeat), kDefaultLevel) << "a number that is no seat";
        EXPECT_EQ(table.LevelOf(kSeatCount), kDefaultLevel);
        // A table made by a profile reports Normal at every seat.
        const ComputerTable byProfile(7, kEasyProfile);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            EXPECT_EQ(byProfile.LevelOf(seat), ComputerLevel::Normal) << "seat " << seat;
        }
    }

    TEST(ComputerLevelTest, ATableOfUniformLevelsPlaysExactlyLikeTheTableOfTheOneLevel) {
        for (const ComputerLevel level : kAllLevels) {
            ComputerTable one(31, level);
            ComputerTable uniform(31, UniformLevels(level));
            const Vector<HandAction> expected = PlayActions(one, 31);
            ASSERT_FALSE(expected.empty()) << ToStd(LevelText(level));
            EXPECT_EQ(PlayActions(uniform, 31), expected) << ToStd(LevelText(level));
        }
    }

    TEST(ComputerLevelTest, AMixedTablePlaysWhatFourPlayersOfTheirOwnLevelsPlay) {
        for (uint32_t seed = 31; seed < 34; ++seed) {
            const SeatLevels levels{ComputerLevel{1}, ComputerLevel{3}, ComputerLevel{5}, ComputerLevel{8}};
            ComputerTable table(seed, levels);
            const Vector<HandAction> played = PlayActions(table, seed);
            ASSERT_FALSE(played.empty()) << "seed " << seed;
            EXPECT_EQ(PlayActionsByPlayers(seed, levels), played) << "seed " << seed;
        }
    }

    // The level of a seat is the level of that seat's player and no other: with one seat at Easy and three at Normal, the table plays
    // as the table of four Normal seats until the first action that differs, and that action is the Easy seat's (up to then the state
    // and every random stream are the same, so another seat's choice cannot differ).
    TEST(ComputerLevelTest, AnEasySeatIsTheFirstToPlayOtherwiseThanANormalTable) {
        constexpr uint32_t kSeed = 31;
        ComputerTable normal(kSeed, ComputerLevel::Normal);
        const Vector<Pair<Seat, HandAction>> expected = PlayActed(normal, kSeed);
        ASSERT_FALSE(expected.empty());
        for (Seat easySeat = 0; easySeat < kSeatCount; ++easySeat) {
            SeatLevels levels = UniformLevels(ComputerLevel::Normal);
            levels[static_cast<size_t>(easySeat)] = ComputerLevel::Easy;
            ComputerTable mixed(kSeed, levels);
            const Vector<Pair<Seat, HandAction>> played = PlayActed(mixed, kSeed);
            size_t first = 0;
            while (first < played.size() && first < expected.size() && played[first] == expected[first]) {
                ++first;
            }
            ASSERT_LT(first, played.size()) << "easy seat " << easySeat << " plays like Normal on six hands";
            ASSERT_LT(first, expected.size());
            EXPECT_EQ(played[first].first, expected[first].first) << "easy seat " << easySeat << ": the same actor up to there";
            EXPECT_EQ(played[first].first, easySeat) << "the first difference is not the Easy seat's";
        }
    }

    TEST(ComputerLevelTest, TheProfilesGoFromEasyToNormalAndTheChooserAboveIt) {
        EXPECT_EQ(kNormalProfile.skipAcceptancePercent, 0);
        EXPECT_EQ(kNormalProfile.skipDeclarationPercent, 0);
        EXPECT_EQ(kNormalProfile.skipClaimPercent, 0);
        EXPECT_TRUE(kNormalProfile.takeValueClaimsAtEqualShanten);
        EXPECT_EQ(&ProfileOf(ComputerLevel::Normal), &kNormalProfile);
        EXPECT_EQ(&ProfileOf(ComputerLevel::Easy), &kEasyProfile);
        EXPECT_GT(kEasyProfile.skipAcceptancePercent, 0);
        EXPECT_GT(kEasyProfile.skipDeclarationPercent, 0);
        EXPECT_GT(kEasyProfile.skipClaimPercent, 0);
        EXPECT_FALSE(kEasyProfile.takeValueClaimsAtEqualShanten);
        const LevelProfile* weaker = nullptr;
        for (const ComputerLevel level : kAllLevels) {
            const LevelProfile& profile = ProfileOf(level);
            for (const int percent : {profile.skipAcceptancePercent, profile.skipDeclarationPercent, profile.skipClaimPercent}) {
                EXPECT_GE(percent, 0) << ToStd(LevelText(level));
                EXPECT_LE(percent, kPercentBase) << ToStd(LevelText(level));
            }
            EXPECT_EQ(profile.searchWorlds, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.ownDrawsDepth, 0) << ToStd(LevelText(level)) << ": the own-draws value is off in every level";
            EXPECT_FALSE(profile.ownDrawsPickWait) << ToStd(LevelText(level));
            EXPECT_FALSE(profile.ownDrawsDiscardWins) << ToStd(LevelText(level));
            EXPECT_EQ(profile.ownDrawsClaimDepth, 0) << ToStd(LevelText(level));
            EXPECT_EQ(profile.ownDrawsDeclareDepth, 0) << ToStd(LevelText(level));
            EXPECT_FALSE(profile.readDanger) << ToStd(LevelText(level)) << ": the danger tie-break is off in every level (until the arena says otherwise)";
            EXPECT_FALSE(profile.planMemory) << ToStd(LevelText(level)) << ": the memory of the deal is off in every level (until the owner chooses one)";
            EXPECT_EQ(profile.classicNet, LevelNumber(level) == 8) << ToStd(LevelText(level)) << ": the network is level 8's alone";
            EXPECT_TRUE(profile.waitsReachMinimum) << ToStd(LevelText(level)) << ": a wait counts the tiles the rules accept in every level (inert where no minimum is asked)";
            if (LevelNumber(level) == LevelNumber(ComputerLevel::Normal)) {
                EXPECT_EQ(&profile, &kNormalProfile);
            } else if (LevelNumber(level) == 6) {
                EXPECT_EQ(&profile, &kLevel6Profile) << "level 6 is the chooser by the hand (docs/bot-search.md, \"Levels\")";
            } else if (LevelNumber(level) == 7) {
                EXPECT_EQ(&profile, &kLevel7Profile) << "level 7 is the chooser with the self-play weights";
            } else if (LevelNumber(level) == 8) {
                EXPECT_EQ(&profile, &kLevel8Profile) << "level 8 is the network under the classic rules, level 7 that decides once under every other";
            } else if (weaker != nullptr) {
                // Every knob of a level below Normal gives way no more than the level under it
                EXPECT_LE(profile.skipAcceptancePercent, weaker->skipAcceptancePercent) << ToStd(LevelText(level));
                EXPECT_LE(profile.skipDeclarationPercent, weaker->skipDeclarationPercent) << ToStd(LevelText(level));
                EXPECT_LE(profile.skipClaimPercent, weaker->skipClaimPercent) << ToStd(LevelText(level));
                EXPECT_GE(profile.takeValueClaimsAtEqualShanten, weaker->takeValueClaimsAtEqualShanten) << ToStd(LevelText(level));
                // ... and a step is a step: the declaration skip (the biggest knob) is strictly lower than the level under it
                EXPECT_LT(profile.skipDeclarationPercent, weaker->skipDeclarationPercent) << ToStd(LevelText(level));
            }
            weaker = &profile;
        }
    }

    TEST(ComputerLevelTest, Level7IsLevel6WithTheWeightsOnly) {
        LevelProfile unweighted = kLevel7Profile;
        unweighted.weighted = false;
        unweighted.wShanten = kNormalWeightShanten;
        unweighted.wAcceptance = kNormalWeightAcceptance;
        unweighted.wKeep = kNormalWeightKeep;
        unweighted.wSafe = kNormalWeightSafe;
        unweighted.wClaimRank = kNormalWeightClaimRank;
        unweighted.wClaimValue = kNormalWeightClaimValue;
        unweighted.wClaimMargin = kNormalWeightClaimMargin;
        unweighted.wClaimWall = kNormalWeightClaimWall;
        unweighted.wValueDiscard = kNormalWeightValueDiscard;
        unweighted.wValueClaim = kNormalWeightValueClaim;
        EXPECT_EQ(unweighted, kLevel6Profile);
    }

    TEST(ComputerLevelTest, Level8IsLevel7WithTheClassicNetworkTheTwoDecideKnobsAndTheQuestionThatHoldsThemBackOnly) {
        LevelProfile undecided = kLevel8Profile;
        undecided.planDecideGap = 0;
        undecided.planDecideFrom = 0;
        undecided.planDecideUnlessLifted = false;
        undecided.classicNet = false;
        EXPECT_EQ(undecided, kLevel7Profile);
        EXPECT_TRUE(kLevel8Profile.classicNet);
        EXPECT_GT(kLevel8Profile.planDecideGap, 0);
        EXPECT_GT(kLevel8Profile.planDecideFrom, 0);
        EXPECT_TRUE(kLevel8Profile.planDecideUnlessLifted);
        for (const ComputerLevel level : kAllLevels) {
            if (LevelNumber(level) < 8) {
                EXPECT_EQ(ProfileOf(level).planDecideGap, 0) << ToStd(LevelText(level));
                EXPECT_EQ(ProfileOf(level).planDecideFrom, 0) << ToStd(LevelText(level));
                EXPECT_FALSE(ProfileOf(level).planDecideUnlessLifted) << ToStd(LevelText(level));
            }
        }
    }

    TEST(ComputerLevelTest, ExplicitNormalPlaysLikeTheDefaultOnSixWholeHands) {
        for (uint32_t seed = 900; seed < 903; ++seed) {
            ComputerTable byDefault(seed);
            ComputerTable explicitNormal(seed, ComputerLevel::Normal);
            const Vector<HandAction> expected = PlayActions(byDefault, seed);
            ASSERT_FALSE(expected.empty()) << "seed " << seed;
            EXPECT_EQ(PlayActions(explicitNormal, seed), expected) << "seed " << seed;
        }
    }

    TEST(ComputerLevelTest, NormalKeepsTheGoldenScoresOfSeeds700To703) {
        for (int index = 0; index < kGoldenMatchCount; ++index) {
            const uint32_t seed = kFirstGoldenSeed + static_cast<uint32_t>(index);
            Match match;
            ASSERT_TRUE(match.Start(SettingsOf(0), seed).has_value());
            ComputerTable table(seed, ComputerLevel::Normal);
            ASSERT_TRUE(table.PlayMatch(match).has_value());
            EXPECT_EQ(match.Scores(), kGoldenScores[index]) << "seed " << seed;
        }
    }

    // ----- the knobs, one at 100 percent -----

    TEST(ComputerLevelTest, ASkippedDeclarationKeepsThePlayerFromDeclaring) {
        const HandModel model = DeclarationModel();
        const TableView view = MakeTableView(model, kSeat0);
        ASSERT_TRUE(Has(view.legal, HandAction::MakeDiscard(T("6p"), true)));
        const LevelProfile skipping = Always(&LevelProfile::skipDeclarationPercent);

        for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
            EXPECT_EQ(TurnChoice(model, kSeat0, kNormalProfile, seed), HandAction::MakeDiscard(T("6p"), true)) << "rng seed " << seed;
            const HandAction skipped = TurnChoice(model, kSeat0, skipping, seed);
            EXPECT_EQ(skipped.kind, ActionKind::Discard) << "rng seed " << seed;
            EXPECT_FALSE(skipped.declareCalling) << "rng seed " << seed;
            EXPECT_TRUE(Has(view.legal, skipped)) << "rng seed " << seed;
        }
    }

    TEST(ComputerLevelTest, ASkippedClaimIsPassedAndTheClaimNormalTakesIsPassed) {
        // 5p 5p 123s 456s 789m Nw Wd: the pung of the 5p lowers the shanten from 1 to 0, Normal takes it.
        const HandModel model = SouthWindowModel("5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Nw Wd", "5p");
        const LevelProfile skipping = Always(&LevelProfile::skipClaimPercent);

        for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
            EXPECT_EQ(ClaimChoice(model, kSeat1, kNormalProfile, seed), HandAction::MakeClaim(ClaimKind::Pung)) << "rng seed " << seed;
            EXPECT_EQ(ClaimChoice(model, kSeat1, skipping, seed), HandAction::MakePass()) << "rng seed " << seed;
        }
    }

    TEST(ComputerLevelTest, AValuePungAtEqualShantenIsTakenByNormalAndPassedWhenTheKnobIsOff) {
        // Four partial sets, a pair of the red dragon and three single tiles: the pung leaves the shanten as it is, and a dragon scores
        // a double.
        const HandModel model = SouthWindowModel(Format("{} Rd Rd", kPartials), "Rd");
        LevelProfile picky = kNormalProfile;
        picky.takeValueClaimsAtEqualShanten = false;

        for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
            EXPECT_EQ(ClaimChoice(model, kSeat1, kNormalProfile, seed), HandAction::MakeClaim(ClaimKind::Pung)) << "rng seed " << seed;
            EXPECT_EQ(ClaimChoice(model, kSeat1, picky, seed), HandAction::MakePass()) << "rng seed " << seed;
        }
        // The same knob does not stop a claim that lowers the shanten.
        const HandModel lowering = SouthWindowModel("5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Nw Wd", "5p");
        EXPECT_EQ(ClaimChoice(lowering, kSeat1, picky), HandAction::MakeClaim(ClaimKind::Pung));
    }

    TEST(ComputerLevelTest, WithoutTheAcceptanceTheDiscardGoesByTheKeepValue) {
        // 123s 456s 789m 5p 6p 9p Nw Rd: shanten 1 whichever of 9p, Nw and Rd is discarded. The red dragon is dead (all four copies
        // visible), so discarding it keeps the most improving copies (the 9p and the Nw can still be paired): Normal discards it. The
        // seat that does not look at the acceptance throws the worthless Nw (the lowest keep value) instead.
        const HandModel model = DiscardModel();
        TableView view = MakeTableView(model, kSeat0);
        view.visible[T("Rd").Id()] = kCopiesPerTile;
        const LevelProfile inattentive = Always(&LevelProfile::skipAcceptancePercent);

        for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
            MahjongRng normal(seed);
            EXPECT_EQ(ChooseTurnAction(view, normal, kNormalProfile), HandAction::MakeDiscard(T("Rd"))) << "rng seed " << seed;
            MahjongRng skipping(seed);
            EXPECT_EQ(ChooseTurnAction(view, skipping, inattentive), HandAction::MakeDiscard(T("Nw"))) << "rng seed " << seed;
        }
    }

    TEST(ComputerLevelTest, ASkippedAcceptanceNeverGivesUpTheShanten) {
        // The hand of the case above: whatever is thrown, the shanten of the rest is the lowest (1); the 5p and the 6p would make it 2.
        const HandModel model = DiscardModel();
        const TableView view = MakeTableView(model, kSeat0);
        const LevelProfile inattentive = Always(&LevelProfile::skipAcceptancePercent);
        for (uint32_t seed = 1; seed <= kRngSeeds * 4; ++seed) {
            MahjongRng rng(seed);
            const HandAction action = ChooseTurnAction(view, rng, inattentive);
            ASSERT_TRUE(Has(view.legal, action));
            TileCounts counts = CountTiles(view.own.concealed);
            --counts[action.tile.Id()];
            EXPECT_EQ(Shanten(counts, 0), 1) << "rng seed " << seed << " discards " << ToStd(ToString(action.tile));
        }
    }

    TEST(ComputerLevelTest, AWinAndAMahjongClaimAreNeverSkipped) {
        const LevelProfile everything = [] {
            LevelProfile profile;
            profile.skipAcceptancePercent = 100;
            profile.skipDeclarationPercent = 100;
            profile.skipClaimPercent = 100;
            profile.takeValueClaimsAtEqualShanten = false;
            return profile;
        }();

        const HandModel winning = RedDragonWinModel();
        ASSERT_TRUE(Has(MakeTableView(winning, kSeat0).legal, HandAction::MakeDeclareWin()));
        // Seat 1 waits on the red dragon and on 4p, has declared, and East throws the red dragon.
        HandModel window = MakeModel(SouthWindowSpec("Rd Rd 1s 2s 3s 4s 5s 6s 7m 8m 9m 4p 4p", "9p Wd Gd Nw Rd"));
        ASSERT_TRUE(Lap(window, "9p Wd Gd Nw", {kSeat1}));
        ASSERT_TRUE(window.Discard(kSeat0, T("Rd")).has_value());
        ASSERT_TRUE(Has(MakeTableView(window, kSeat1).legal, HandAction::MakeClaim(ClaimKind::Mahjong)));

        for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
            EXPECT_EQ(TurnChoice(winning, kSeat0, everything, seed), HandAction::MakeDeclareWin()) << "rng seed " << seed;
            EXPECT_EQ(ClaimChoice(window, kSeat1, everything, seed), HandAction::MakeClaim(ClaimKind::Mahjong)) << "rng seed " << seed;
        }
    }

    // ----- the rng -----

    TEST(ComputerLevelTest, ARollOfZeroPercentDrawsNothingAndOtherRollsDrawOneNumber) {
        MahjongRng drawn(7);
        MahjongRng fresh(7);
        EXPECT_FALSE(Roll(drawn, 0));
        EXPECT_FALSE(Roll(drawn, -5));
        EXPECT_EQ(drawn.Below(1000), fresh.Below(1000));
        EXPECT_TRUE(Roll(drawn, kPercentBase));
        const uint32_t rollOfTheFreshOne = fresh.Below(kPercentBase);  // the one number the roll of 100 percent drew
        EXPECT_LT(rollOfTheFreshOne, static_cast<uint32_t>(kPercentBase));
        EXPECT_EQ(drawn.Below(1000), fresh.Below(1000));
        for (uint32_t seed = 1; seed < 20; ++seed) {
            MahjongRng rng(seed);
            EXPECT_FALSE(Roll(rng, 0)) << seed;
            EXPECT_TRUE(Roll(rng, kPercentBase)) << seed;
        }
    }

    TEST(ComputerLevelTest, TheNormalProfileDrawsNoNumberWhereNothingIsTied) {
        // The declaration, the discard of the dead red dragon and the pung have one best answer: the rng is where it began.
        {
            const TableView view = MakeTableView(DeclarationModel(), kSeat0);
            MahjongRng rng(kRngSeed);
            ASSERT_EQ(ChooseTurnAction(view, rng, kNormalProfile), HandAction::MakeDiscard(T("6p"), true));
            EXPECT_TRUE(IsUntouched(rng, kRngSeed));
        }
        {
            TableView view = MakeTableView(DiscardModel(), kSeat0);
            view.visible[T("Rd").Id()] = kCopiesPerTile;
            MahjongRng rng(kRngSeed);
            ASSERT_EQ(ChooseTurnAction(view, rng, kNormalProfile), HandAction::MakeDiscard(T("Rd")));
            EXPECT_TRUE(IsUntouched(rng, kRngSeed));
        }
        {
            const TableView view = MakeTableView(SouthWindowModel("5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Nw Wd", "5p"), kSeat1);
            MahjongRng rng(kRngSeed);
            ASSERT_EQ(ChooseClaimAction(view, rng, kNormalProfile), HandAction::MakeClaim(ClaimKind::Pung));
            EXPECT_TRUE(IsUntouched(rng, kRngSeed));
        }
        {
            // A profile that has a knob on does draw: the skipped claim moved the stream.
            const TableView view = MakeTableView(SouthWindowModel("5p 5p 1s 2s 3s 4s 5s 6s 7m 8m 9m Nw Wd", "5p"), kSeat1);
            MahjongRng rng(kRngSeed);
            ASSERT_EQ(ChooseClaimAction(view, rng, Always(&LevelProfile::skipClaimPercent)), HandAction::MakePass());
            EXPECT_FALSE(IsUntouched(rng, kRngSeed));
        }
    }

    // ----- every level: listed, repeatable, no peeking -----

    TEST(ComputerLevelTest, EveryChoiceOfEveryLevelIsListedAndRepeatableOnRandomHands) {
        for (const ComputerLevel level : kAllLevels) {
            int turns = 0;
            int windows = 0;
            for (int index = 0; index < kRandomHands; ++index) {
                const uint32_t seed = kRandomFirstSeed + static_cast<uint32_t>(index);
                Match match;
                ASSERT_TRUE(match.Start(SettingsOf(index & 7), seed).has_value());
                HandModel& hand = match.Hand();
                int steps = 0;
                while (hand.GetPhase() != Phase::Finished && ++steps < kHandStepLimit) {
                    const Seat actor = ComputerTable::NextActor(hand);
                    const TableView view = MakeTableView(hand, actor);
                    const uint32_t playerSeed = SeatSeed(seed, actor) + static_cast<uint32_t>(steps);
                    ComputerPlayer first(playerSeed, level);
                    ComputerPlayer second(playerSeed, level);
                    const HandAction chosen = first.Choose(view);
                    EXPECT_TRUE(Has(view.legal, chosen)) << ToStd(LevelText(level)) << " hand " << index << " step " << steps;
                    EXPECT_EQ(chosen, second.Choose(view)) << ToStd(LevelText(level)) << " hand " << index << " step " << steps;
                    (view.phase == Phase::Discard ? turns : windows) += 1;
                    ASSERT_TRUE(hand.Apply(actor, chosen).has_value()) << ToStd(LevelText(level)) << " hand " << index << " step " << steps;
                }
                EXPECT_EQ(hand.GetPhase(), Phase::Finished) << ToStd(LevelText(level)) << " hand " << index;
            }
            EXPECT_GT(turns, kRandomHands) << ToStd(LevelText(level));
            EXPECT_GT(windows, 0) << ToStd(LevelText(level));
        }
    }

    TEST(ComputerLevelTest, NoLevelSeesMoreThanItsViewShows) {
        // Two tables that differ only in the other seats' hands and in the live wall after the first draw give East the same view, and
        // so the same choice at every level and every rng seed.
        const auto build = [](const char* seat1, const char* seat2, const char* seat3, const char* live) {
            FixedWallSpec spec;
            spec.hands[kSeat0] = "1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p 6p Ew";
            spec.hands[kSeat1] = seat1;
            spec.hands[kSeat2] = seat2;
            spec.hands[kSeat3] = seat3;
            spec.live = live;
            return MakeModel(spec);
        };
        const HandModel a = build(kQuiet1, kQuiet2, kQuiet3, "Ew 1p 2p 3p");
        const HandModel b = build("4p 7p 4s 7s 4m 7m 1s 1m 9s 9m Rd Wd Gd", "2p 5p 8p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd", "1p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Rd Wd", "Ew 9p 8p 7p");
        for (const ComputerLevel level : kAllLevels) {
            for (uint32_t seed = 1; seed <= kRngSeeds; ++seed) {
                ComputerPlayer playerA(seed, level);
                ComputerPlayer playerB(seed, level);
                EXPECT_EQ(playerA.Choose(MakeTableView(a, kSeat0)), playerB.Choose(MakeTableView(b, kSeat0))) << ToStd(LevelText(level)) << " seed " << seed;
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
