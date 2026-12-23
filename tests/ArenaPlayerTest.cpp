#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Wall.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/HandTestSupport.h>

/// About 6 s in Debug: 2 s of it the search seat with and without a loop over its worlds.
namespace BECore::Mahjong::Arena {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr uint32_t kFirstSeed = kStrengthFirstSeed;
        constexpr int kSeedCount = kStrengthSeeds;

        String ErrorOf(StringView spec) {
            const std::expected<ArenaPlayer, String> player = ParseArenaPlayer(spec);
            EXPECT_FALSE(player.has_value()) << "\"" << ToStd(spec) << "\" should be refused";
            return player.has_value() ? String() : String(player.error().c_str());
        }

        ArenaPlayers Table(const ArenaPlayer& focus, Seat focusSeat, const ArenaPlayer& others) {
            ArenaPlayers players;
            players.fill(others);
            players[focusSeat] = focus;
            return players;
        }

        ::testing::AssertionResult Contains(const String& text, const char* part) {
            return text.find(part) != String::npos ? ::testing::AssertionSuccess() : ::testing::AssertionFailure() << "\"" << text << "\" lacks \"" << part << "\"";
        }

    }  // namespace

    TEST(ArenaPlayerTest, TheLevelsAndRandomAreRead) {
        EXPECT_TRUE(PlayerOfSpec("random").random);
        EXPECT_EQ(PlayerOfSpec("random").name, "random");
        for (const char* level : {"easy", "normal", "old1", "old7"}) {
            const ArenaPlayer player = PlayerOfSpec(level);
            EXPECT_FALSE(player.random);
            EXPECT_EQ(player.name, level);
            EXPECT_EQ(PlayerName(player), level);
        }
        EXPECT_EQ(PlayerOfSpec("easy").profile, kEasyProfile);
        EXPECT_EQ(PlayerOfSpec("normal").profile, kNormalProfile);
        EXPECT_FALSE(ParseArenaPlayer("hard").has_value());
        for (const ComputerLevel level : kAllLevels) {
            EXPECT_EQ(PlayerOfSpec(String(LevelText(level)).c_str()).profile, ProfileOf(level)) << "the numbers are the levels of the scale: " << ToStd(LevelText(level));
        }
    }

    TEST(ArenaPlayerTest, TheOldLevelsAreTheirOwnPlayersAndNoNumberReachesThem) {
        EXPECT_EQ(PlayerOfSpec("old1").profile, kEasyProfile);
        EXPECT_EQ(PlayerOfSpec("old5").profile, kNormalProfile);
        EXPECT_EQ(PlayerOfSpec("old6").profile, kLevel6Profile);
        EXPECT_EQ(PlayerOfSpec("old7").profile, kLevel7Profile);
        for (int old = 1; old <= kOldProfileCount; ++old) {
            EXPECT_EQ(PlayerOfSpec(Format("old{}", old).c_str()).profile, *kOldProfiles[old - 1]) << old;
        }
        LevelProfile tuned = kLevel2Profile;
        tuned.skipClaimPercent = 3;
        EXPECT_EQ(PlayerOfSpec("old2:skipClaimPercent=3").profile, tuned) << "knobs go on an old player as on a level";
        for (const char* bad : {"old", "old0", "old8", "old10", "old1x", "Old1", "old:skipClaimPercent=3"}) {
            EXPECT_FALSE(ParseArenaPlayer(bad).has_value()) << bad;
        }
        EXPECT_NE(PlayerOfSpec("1").profile, PlayerOfSpec("old1").profile);
    }

    TEST(ArenaPlayerTest, TwoProfilesThatDifferInOneFieldAreNotEqual) {
        LevelProfile danger = kNormalProfile;
        danger.readDanger = !danger.readDanger;
        EXPECT_FALSE(danger == kNormalProfile);
        LevelProfile depth = kNormalProfile;
        ++depth.ownDrawsDepth;
        EXPECT_FALSE(depth == kNormalProfile);
        LevelProfile weighted = kNormalProfile;
        ++weighted.wKeep;
        EXPECT_FALSE(weighted == kNormalProfile);
        EXPECT_TRUE(LevelProfile(kNormalProfile) == kNormalProfile);
    }

    TEST(ArenaPlayerTest, KnobsAreSetOnTheProfileOfTheLevel) {
        const ArenaPlayer claim = PlayerOfSpec("normal:skipClaimPercent=35");
        EXPECT_EQ(claim.name, "normal:skipClaimPercent=35");
        EXPECT_EQ(claim.profile.skipClaimPercent, 35);
        EXPECT_EQ(claim.profile.skipAcceptancePercent, 0);
        EXPECT_EQ(claim.profile.skipDeclarationPercent, 0);
        EXPECT_TRUE(claim.profile.takeValueClaimsAtEqualShanten);

        // The knobs start from the level: Easy keeps its other numbers.
        const ArenaPlayer easy = PlayerOfSpec("easy:takeValueClaimsAtEqualShanten=1");
        EXPECT_TRUE(easy.profile.takeValueClaimsAtEqualShanten);
        EXPECT_EQ(easy.profile.skipAcceptancePercent, kEasyProfile.skipAcceptancePercent);
        EXPECT_EQ(easy.profile.skipDeclarationPercent, kEasyProfile.skipDeclarationPercent);
        EXPECT_EQ(easy.profile.skipClaimPercent, kEasyProfile.skipClaimPercent);
        EXPECT_FALSE(PlayerOfSpec("easy:takeValueClaimsAtEqualShanten=0").profile.takeValueClaimsAtEqualShanten);

        const ArenaPlayer several = PlayerOfSpec("easy:skipClaimPercent=20,skipAcceptancePercent=100,skipDeclarationPercent=0");
        EXPECT_EQ(several.profile.skipClaimPercent, 20);
        EXPECT_EQ(several.profile.skipAcceptancePercent, 100);
        EXPECT_EQ(several.profile.skipDeclarationPercent, 0);
        EXPECT_FALSE(PlayerOfSpec("normal:skipClaimPercent=0").random);
    }

    TEST(ArenaPlayerTest, TheSearchKnobsAreSetFromTheSpec) {
        const ArenaPlayer search = PlayerOfSpec("normal:searchWorlds=8,searchCandidates=3,searchMargin=5");
        EXPECT_EQ(search.profile.searchWorlds, 8);
        EXPECT_EQ(search.profile.searchCandidates, 3);
        EXPECT_EQ(search.profile.searchMargin, 5);
        EXPECT_EQ(search.profile.skipClaimPercent, kNormalProfile.skipClaimPercent);
        // Only the worlds named: the candidates and the margin stay at the neutral defaults.
        const ArenaPlayer worlds = PlayerOfSpec("normal:searchWorlds=2");
        EXPECT_EQ(worlds.profile.searchWorlds, 2);
        EXPECT_EQ(worlds.profile.searchCandidates, kNormalProfile.searchCandidates);
        EXPECT_EQ(worlds.profile.searchMargin, kNormalProfile.searchMargin);
        EXPECT_TRUE(Contains(ErrorOf("normal:searchWorlds=4097"), "4097"));
        EXPECT_TRUE(Contains(ErrorOf("normal:searchMargin=101"), "101"));
        EXPECT_TRUE(Contains(ErrorOf("normal:searchCandidates=13"), "13"));
    }

    TEST(ArenaPlayerTest, TheMemoryKnobOfOldLevelSevenChangesNothingElse) {
        const ArenaPlayer remembering = PlayerOfSpec("old7:planMemory=1");
        LevelProfile expected = kLevel7Profile;
        expected.planMemory = true;
        EXPECT_EQ(remembering.profile, expected);
        EXPECT_EQ(PlayerOfSpec("old7:planMemory=0").profile, kLevel7Profile);
    }

    TEST(ArenaPlayerTest, TheLeaveKnobsOfOldLevelSevenChangeNothingElseAndKeepTheirRanges) {
        LevelProfile expected = kLevel7Profile;
        expected.planLeaveFrom = 6;
        expected.planLeaveAbove = 2;
        EXPECT_EQ(PlayerOfSpec("old7:planLeaveFrom=6,planLeaveAbove=2").profile, expected);
        EXPECT_TRUE(Contains(ErrorOf("old7:planLeaveFrom=25"), "planLeaveFrom"));
        EXPECT_TRUE(Contains(ErrorOf("old7:planLeaveAbove=7"), "planLeaveAbove"));
    }

    TEST(ArenaPlayerTest, TheDecideKnobsOfOldLevelSevenChangeNothingElseAndKeepTheirRanges) {
        LevelProfile expected = kLevel7Profile;
        expected.planDecideGap = 2;
        expected.planDecideFrom = 3;
        EXPECT_EQ(PlayerOfSpec("old7:planDecideGap=2,planDecideFrom=3").profile, expected);
        EXPECT_EQ(PlayerOfSpec("old7:planDecideGap=0,planDecideFrom=0").profile, kLevel7Profile);
        EXPECT_TRUE(Contains(ErrorOf("old7:planDecideGap=9"), "planDecideGap"));
        EXPECT_TRUE(Contains(ErrorOf("old7:planDecideFrom=25"), "planDecideFrom"));
        LevelProfile always = kLevel8WithoutNet;
        always.planDecideUnlessLifted = false;
        EXPECT_EQ(PlayerOfSpec("8:classicNet=0,planDecideUnlessLifted=0").profile, always);
        EXPECT_TRUE(Contains(ErrorOf("8:planDecideUnlessLifted=2"), "planDecideUnlessLifted"));
    }

    TEST(ArenaPlayerTest, TheWorthKnobOfOldLevelsSixAndSevenSwitchesTheGateOffAndKeepsItsRange) {
        LevelProfile sixWithoutGate = kLevel6Profile;
        sixWithoutGate.planWorthMin = 0;
        EXPECT_EQ(PlayerOfSpec("old6:planWorthMin=0").profile, sixWithoutGate);
        LevelProfile sevenAt = kLevel7Profile;
        sevenAt.planWorthMin = 1500;
        EXPECT_EQ(PlayerOfSpec("old7:planWorthMin=1500").profile, sevenAt);
        EXPECT_EQ(PlayerOfSpec(Format("old7:planWorthMin={}", kPlanWorthMinPermille).c_str()).profile, kLevel7Profile);
        EXPECT_TRUE(Contains(ErrorOf(Format("old7:planWorthMin={}", kPlanWorthMinMax + 1).c_str()), "planWorthMin"));
    }

    TEST(ArenaPlayerTest, APlayerThatKeepsTheNetworkIsLevelEightAsItStandsOrIsRefused) {
        EXPECT_EQ(PlayerOfSpec("8").profile, kLevel8Profile);
        EXPECT_EQ(PlayerOfSpec("8:classicNet=1").profile, kLevel8Profile);
        EXPECT_EQ(PlayerOfSpec("8:classicNet=0").profile, kLevel8WithoutNet);
        for (const char* spec : {"7:classicNet=1", "normal:classicNet=1", "8:planMemory=1", "8:classicNet=1,planDecideFrom=0", "oracle-defence:classicNet=1"}) {
            const String error = ErrorOf(spec);
            EXPECT_TRUE(Contains(error, spec)) << error;
            EXPECT_TRUE(Contains(error, "classicNet=0")) << error;
        }
    }

    TEST(ArenaPlayerTest, TheWeightKnobsAreSetFromTheSpec) {
        const ArenaPlayer weighted = PlayerOfSpec("normal:weighted=1,wShanten=3000");
        EXPECT_TRUE(weighted.profile.weighted);
        EXPECT_EQ(weighted.profile.wShanten, 3000);
        EXPECT_EQ(weighted.profile.wAcceptance, kNormalWeightAcceptance);
        EXPECT_EQ(weighted.profile.wClaimMargin, kNormalWeightClaimMargin);
        EXPECT_EQ(PlayerOfSpec(Format("normal:wClaimWall={}", kWeightMax)).profile.wClaimWall, kWeightMax);
        EXPECT_EQ(weighted.profile.wValueDiscard, kNormalWeightValueDiscard);
        EXPECT_EQ(weighted.profile.wValueClaim, kNormalWeightValueClaim);
        EXPECT_EQ(weighted.profile.weightedValueDepth, kWeightedValueDepth);
        const ArenaPlayer valued = PlayerOfSpec("normal:weighted=1,wValueDiscard=7,wValueClaim=9,weightedValueDepth=2");
        EXPECT_EQ(valued.profile.wValueDiscard, 7);
        EXPECT_EQ(valued.profile.wValueClaim, 9);
        EXPECT_EQ(valued.profile.weightedValueDepth, 2);
        EXPECT_EQ(PlayerOfSpec(Format("normal:wValueDiscard={}", kWeightMax)).profile.wValueDiscard, kWeightMax);
        EXPECT_EQ(PlayerOfSpec(Format("normal:wValueClaim={}", kWeightMax)).profile.wValueClaim, kWeightMax);
        EXPECT_EQ(PlayerOfSpec(Format("normal:weightedValueDepth={}", kOwnDrawsMaxDepth)).profile.weightedValueDepth, kOwnDrawsMaxDepth);
        EXPECT_TRUE(Contains(ErrorOf(Format("normal:wValueDiscard={}", kWeightMax + 1)), "outside 0.."));
        EXPECT_TRUE(Contains(ErrorOf(Format("normal:wValueClaim={}", kWeightMax + 1)), "outside 0.."));
        EXPECT_TRUE(Contains(ErrorOf(Format("normal:weightedValueDepth={}", kOwnDrawsMaxDepth + 1)), "outside 0.."));
        EXPECT_TRUE(Contains(ErrorOf(Format("normal:wKeep={}", kWeightMax + 1)), "outside 0.."));
        EXPECT_TRUE(Contains(ErrorOf("normal:wSafe=-1"), "-1"));
        EXPECT_TRUE(Contains(ErrorOf("normal:weighted=2"), "weighted"));
    }

    TEST(ArenaPlayerTest, LevelsUpToSevenHaveTheNormalWeightsAndAreNotWeightedAndEightAndTheOldSevenPlayTheTunedWeights) {
        for (const ComputerLevel level : kAllLevels) {
            const LevelProfile* profile = &ProfileOf(level);
            if (LevelNumber(level) == kMaxLevel) {
                EXPECT_EQ(profile, &kLevel8Profile);
                EXPECT_TRUE(profile->weighted);
                continue;
            }
            EXPECT_FALSE(profile->weighted);
            EXPECT_EQ(profile->wShanten, kNormalWeightShanten);
            EXPECT_EQ(profile->wAcceptance, kNormalWeightAcceptance);
            EXPECT_EQ(profile->wKeep, kNormalWeightKeep);
            EXPECT_EQ(profile->wSafe, kNormalWeightSafe);
            EXPECT_EQ(profile->wClaimRank, kNormalWeightClaimRank);
            EXPECT_EQ(profile->wClaimValue, kNormalWeightClaimValue);
            EXPECT_EQ(profile->wClaimMargin, kNormalWeightClaimMargin);
            EXPECT_EQ(profile->wClaimWall, kNormalWeightClaimWall);
            EXPECT_EQ(profile->wValueDiscard, kNormalWeightValueDiscard);
            EXPECT_EQ(profile->wValueClaim, kNormalWeightValueClaim);
            EXPECT_EQ(profile->weightedValueDepth, kWeightedValueDepth);
        }
        EXPECT_EQ(PlayerOfSpec("old7").profile, kLevel7Profile);
        EXPECT_TRUE(kLevel7Profile.weighted);
    }

    TEST(ArenaPlayerTest, TheOraclesAreReadOnTheNormalProfile) {
        static_assert(kProfileFieldCount == 45, "an oracle is no LevelProfile field");
        for (const auto& [spec, kind] : {Pair<const char*, OracleKind>{"oracle-acceptance", OracleKind::Acceptance}, {"oracle-defence", OracleKind::Defence}}) {
            const ArenaPlayer player = PlayerOfSpec(spec);
            EXPECT_EQ(player.oracle, kind) << spec;
            EXPECT_FALSE(player.random);
            EXPECT_EQ(player.name, spec);
            EXPECT_EQ(player.profile, kNormalProfile);
        }
        const ArenaPlayer knobs = PlayerOfSpec("oracle-defence:searchWorlds=2,skipClaimPercent=10");
        EXPECT_EQ(knobs.oracle, OracleKind::Defence);
        EXPECT_EQ(knobs.name, "oracle-defence:searchWorlds=2,skipClaimPercent=10");
        EXPECT_EQ(knobs.profile.searchWorlds, 2);
        EXPECT_EQ(knobs.profile.skipClaimPercent, 10);
        // The search oracles start from the shipped budget and the knobs override it.
        for (const auto& [spec, kind] : {Pair<const char*, OracleKind>{"oracle-hands", OracleKind::Hands}, {"oracle-whole", OracleKind::WholeHand}}) {
            const ArenaPlayer player = PlayerOfSpec(spec);
            EXPECT_EQ(player.oracle, kind) << spec;
            EXPECT_EQ(player.name, spec);
            EXPECT_EQ(player.profile.searchWorlds, kSearchWorlds);
            EXPECT_EQ(player.profile.searchCandidates, kSearchCandidates);
            EXPECT_EQ(player.profile.searchMargin, kSearchMargin);
            EXPECT_EQ(player.profile.skipClaimPercent, kNormalProfile.skipClaimPercent);
        }
        const ArenaPlayer wide = PlayerOfSpec("oracle-hands:searchWorlds=8,searchMargin=10");
        EXPECT_EQ(wide.profile.searchWorlds, 8);
        EXPECT_EQ(wide.profile.searchCandidates, kSearchCandidates);
        EXPECT_EQ(wide.profile.searchMargin, 10);
        EXPECT_EQ(wide.name, "oracle-hands:searchWorlds=8,searchMargin=10");
        EXPECT_EQ(PlayerOfSpec("oracle-whole:searchCandidates=2").profile.searchCandidates, kSearchMinCandidates);
        // A search oracle with no worlds or with one candidate would be plain Normal.
        EXPECT_TRUE(Contains(ErrorOf("oracle-hands:searchWorlds=0"), "oracle-hands:searchWorlds=0"));
        EXPECT_TRUE(Contains(ErrorOf("oracle-whole:searchCandidates=1"), "plain Normal"));
        EXPECT_TRUE(Contains(ErrorOf("oracle-whole:searchCandidates=0"), "plain Normal"));
        // An ordinary player is no oracle.
        for (const char* spec : {"normal", "easy:skipClaimPercent=20", "random", "7"}) {
            EXPECT_EQ(PlayerOfSpec(spec).oracle, OracleKind::None) << spec;
        }
        // A bad oracle name names the part and lists the four oracles.
        for (const char* spec : {"oracle-wise", "oracle-", "oracle-acceptance2:searchWorlds=2"}) {
            const String error = ErrorOf(spec);
            EXPECT_TRUE(Contains(error, "oracle")) << error;
            for (const char* name : {"oracle-acceptance", "oracle-hands", "oracle-whole", "oracle-defence"}) {
                EXPECT_TRUE(Contains(error, name)) << error;
            }
        }
        EXPECT_TRUE(Contains(ErrorOf("oracle-wise"), "\"oracle-wise\""));
        EXPECT_TRUE(Contains(ErrorOf("oracle-defence:"), "no knobs"));
        EXPECT_TRUE(Contains(ErrorOf("oracle-defence:searchWorlds=4097"), "4097"));
        // oracle-acceptance plays no search: a search knob is refused by name, the other knobs stay.
        for (const char* spec : {"oracle-acceptance:searchWorlds=2", "oracle-acceptance:skipClaimPercent=5,searchMargin=10", "oracle-acceptance:searchCandidates=4"}) {
            const String error = ErrorOf(spec);
            EXPECT_TRUE(Contains(error, "oracle-acceptance")) << error;
            EXPECT_TRUE(Contains(error, "plays no search")) << error;
        }
        EXPECT_TRUE(Contains(ErrorOf("oracle-acceptance:skipClaimPercent=5,searchMargin=10"), "searchMargin"));
        EXPECT_EQ(PlayerOfSpec("oracle-acceptance:skipClaimPercent=5").profile.skipClaimPercent, 5);
    }

    TEST(ArenaPlayerTest, AnOracleTakesNoKnobOfThePlanSearch) {
        for (const auto& [spec, knob] : {Pair<const char*, const char*>{"oracle-hands:planSearchWorlds=2", "planSearchWorlds"},
                                         {"oracle-whole:searchMargin=10,planSearchPungs=1", "planSearchPungs"},
                                         {"oracle-defence:planSearchFade=5", "planSearchFade"},
                                         {"oracle-acceptance:planSearchKeepChanged=0", "planSearchKeepChanged"},
                                         {"oracle-defence:planSearchDealWorlds=8", "planSearchDealWorlds"}}) {
            const String error = ErrorOf(spec);
            EXPECT_TRUE(Contains(error, "plays no plan search")) << spec << ": " << error;
            EXPECT_TRUE(Contains(error, knob)) << spec << ": " << error;
        }
    }

    TEST(ArenaPlayerTest, ABadSpecIsAnErrorThatNamesThePart) {
        EXPECT_TRUE(Contains(ErrorOf(""), "empty"));
        EXPECT_TRUE(Contains(ErrorOf("Normal"), "\"Normal\""));
        EXPECT_TRUE(Contains(ErrorOf("medium"), "\"medium\""));
        // A number past the scale, alone, with knobs and under a profile file
        for (const char* spec : {"9", "10", "9:skipClaimPercent=5", "10@player.xml"}) {
            EXPECT_TRUE(Contains(ErrorOf(spec), "a level 1..8")) << spec;
        }
        EXPECT_TRUE(Contains(ErrorOf("hard "), "\"hard \""));
        EXPECT_TRUE(Contains(ErrorOf("random:skipClaimPercent=5"), "random"));
        EXPECT_TRUE(Contains(ErrorOf("normal:"), "no knobs"));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent"), "\"skipClaimPercent\""));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent="), "no whole number"));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=ten"), "\"ten\""));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=5x"), "\"5x\""));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=101"), "101"));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=-1"), "-1"));
        EXPECT_TRUE(Contains(ErrorOf("normal:takeValueClaimsAtEqualShanten=2"), "takeValueClaimsAtEqualShanten"));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaim=5"), "\"skipClaim\""));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=5,skipClaimPercent=6"), "twice"));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=5,"), "no knob=value"));
        EXPECT_TRUE(Contains(ErrorOf("normal:skipClaimPercent=5,,skipAcceptancePercent=5"), "no knob=value"));
    }

    TEST(ArenaPlayerTest, TheWaitKnobIsReadAndOffIsThePlayerOfBefore) {
        EXPECT_TRUE(PlayerOfSpec("normal:waitsReachMinimum=1").profile.waitsReachMinimum);
        const ArenaPlayer before = PlayerOfSpec("normal:waitsReachMinimum=0");
        EXPECT_FALSE(before.profile.waitsReachMinimum);
        LevelProfile expected = kNormalProfile;
        expected.waitsReachMinimum = false;
        EXPECT_EQ(before.profile, expected);
    }

    TEST(ArenaPlayerTest, TheKnobsTableCoversEveryFieldOfTheProfile) {
        // Each row sets its own field and no other; between them the rows set every field of `LevelProfile` (a field without a
        // row stops the build in ArenaPlayer.cpp, which names every field).
        Array<bool, kProfileFieldCount> moved{};
        for (const ProfileKnob& knob : kProfileKnobs) {
            ASSERT_NE(knob.percent == nullptr, knob.flag == nullptr) << knob.name.data() << ": exactly one member";
            const String name(knob.name.data(), knob.name.size());
            // Normal has every percent, the worlds, the margin and the depth at 0, the candidates at their default and the take-value flag on (the pick-wait and
            // danger flags off): the other value is the largest value, and for a flag the opposite of Normal's. The row is read alone, since a spec
            // takes `classicNet` over level 8 only.
            const int other = knob.percent != nullptr ? knob.maxValue : (kNormalProfile.*knob.flag ? 0 : 1);
            LevelProfile set = kNormalProfile;
            KnobsSet read{};
            ASSERT_FALSE(SetProfileKnob(knob.name, Format("{}", other), set, read).has_value()) << name;
            const bool changed[kProfileFieldCount] = {set.skipAcceptancePercent != kNormalProfile.skipAcceptancePercent,
                                                      set.skipDeclarationPercent != kNormalProfile.skipDeclarationPercent,
                                                      set.skipClaimPercent != kNormalProfile.skipClaimPercent,
                                                      set.takeValueClaimsAtEqualShanten != kNormalProfile.takeValueClaimsAtEqualShanten,
                                                      set.searchWorlds != kNormalProfile.searchWorlds,
                                                      set.searchCandidates != kNormalProfile.searchCandidates,
                                                      set.searchMargin != kNormalProfile.searchMargin,
                                                      set.planSearchWorlds != kNormalProfile.planSearchWorlds,
                                                      set.planSearchDealWorlds != kNormalProfile.planSearchDealWorlds,
                                                      set.planSearchFade != kNormalProfile.planSearchFade,
                                                      set.planSearchKeepChanged != kNormalProfile.planSearchKeepChanged,
                                                      set.planSearchPungs != kNormalProfile.planSearchPungs,
                                                      set.ownDrawsDepth != kNormalProfile.ownDrawsDepth,
                                                      set.ownDrawsPickWait != kNormalProfile.ownDrawsPickWait,
                                                      set.ownDrawsDiscardWins != kNormalProfile.ownDrawsDiscardWins,
                                                      set.ownDrawsClaimDepth != kNormalProfile.ownDrawsClaimDepth,
                                                      set.ownDrawsDeclareDepth != kNormalProfile.ownDrawsDeclareDepth,
                                                      set.readDanger != kNormalProfile.readDanger,
                                                      set.waitingKongByPoints != kNormalProfile.waitingKongByPoints,
                                                      set.waitsReachMinimum != kNormalProfile.waitsReachMinimum,
                                                      set.yakuPlay != kNormalProfile.yakuPlay,
                                                      set.foldShanten != kNormalProfile.foldShanten,
                                                      set.weighted != kNormalProfile.weighted,
                                                      set.wShanten != kNormalProfile.wShanten,
                                                      set.wAcceptance != kNormalProfile.wAcceptance,
                                                      set.wKeep != kNormalProfile.wKeep,
                                                      set.wSafe != kNormalProfile.wSafe,
                                                      set.wClaimRank != kNormalProfile.wClaimRank,
                                                      set.wClaimValue != kNormalProfile.wClaimValue,
                                                      set.wClaimMargin != kNormalProfile.wClaimMargin,
                                                      set.wClaimWall != kNormalProfile.wClaimWall,
                                                      set.wValueDiscard != kNormalProfile.wValueDiscard,
                                                      set.wValueClaim != kNormalProfile.wValueClaim,
                                                      set.weightedValueDepth != kNormalProfile.weightedValueDepth,
                                                      set.handPlan != kNormalProfile.handPlan,
                                                      set.planFromDiscard != kNormalProfile.planFromDiscard,
                                                      set.planByHand != kNormalProfile.planByHand,
                                                      set.planMemory != kNormalProfile.planMemory,
                                                      set.planLeaveFrom != kNormalProfile.planLeaveFrom,
                                                      set.planLeaveAbove != kNormalProfile.planLeaveAbove,
                                                      set.planDecideGap != kNormalProfile.planDecideGap,
                                                      set.planDecideFrom != kNormalProfile.planDecideFrom,
                                                      set.planDecideUnlessLifted != kNormalProfile.planDecideUnlessLifted,
                                                      set.planWorthMin != kNormalProfile.planWorthMin,
                                                      set.classicNet != kNormalProfile.classicNet};
            EXPECT_EQ(std::count(changed, changed + kProfileFieldCount, true), 1) << name;
            for (size_t index = 0; index < kProfileFieldCount; ++index) {
                moved[index] = moved[index] || changed[index];
            }
            // The largest value is accepted, one above it is refused.
            LevelProfile bound = kNormalProfile;
            KnobsSet above{};
            EXPECT_TRUE(SetProfileKnob(knob.name, Format("{}", knob.maxValue + 1), bound, above).has_value()) << name;
            EXPECT_FALSE(SetProfileKnob(knob.name, Format("{}", knob.maxValue), bound, above).has_value()) << name;
        }
        EXPECT_EQ(static_cast<size_t>(std::count(moved.begin(), moved.end(), true)), kProfileFieldCount);
    }

    TEST(ArenaPlayerTest, TheRandomChooserPicksOnlyListedActionsAndWinsWhenItCan) {
        const HandAction win = HandAction::MakeDeclareWin();
        const HandAction mahjong = HandAction::MakeClaim(ClaimKind::Mahjong);
        const HandAction pung = HandAction::MakeClaim(ClaimKind::Pung);
        const HandAction pass = HandAction::MakePass();
        const HandAction discard = HandAction::MakeDiscard(T("5p"));
        MahjongRng rng(7);
        for (int round = 0; round < 20; ++round) {
            EXPECT_EQ(ChooseSeekWin({discard, win, pass}, rng).kind, ActionKind::DeclareWin);
            EXPECT_EQ(ChooseSeekWin({pass, pung, mahjong}, rng).claim, ClaimKind::Mahjong);
            // A claim is preferred to a plain discard and a pass.
            EXPECT_EQ(ChooseSeekWin({pass, pung}, rng).kind, ActionKind::Claim);
            EXPECT_EQ(ChooseSeekWin({discard}, rng).kind, ActionKind::Discard);
        }
    }

    TEST(ArenaPlayerTest, AHandIsDeterministicAndKeepsItsBooks) {
        const ArenaPlayers players = Table(PlayerOfSpec("normal"), 1, PlayerOfSpec("random"));
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + 8; ++seed) {
            const std::expected<HandRecord, String> first = PlayArenaHand(seed, MahjongSettings{}, players);
            const std::expected<HandRecord, String> second = PlayArenaHand(seed, MahjongSettings{}, players);
            ASSERT_TRUE(first.has_value()) << first.error().c_str();
            ASSERT_TRUE(second.has_value());
            EXPECT_EQ(first->kind, second->kind);
            EXPECT_EQ(first->winner, second->winner);
            EXPECT_EQ(first->scores, second->scores);
            EXPECT_EQ(first->deltas, second->deltas);
            EXPECT_EQ(first->declared, second->declared);
            EXPECT_EQ(first->decisions, second->decisions);
            EXPECT_EQ(first->winKinds, second->winKinds);
            EXPECT_EQ(Sum(first->deltas), 0);
            EXPECT_EQ(first->kind == ResultKind::Win, IsSeat(first->winner));
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_GT(first->decisions[seat], 0) << "seed " << seed << " seat " << seat;
                EXPECT_EQ(first->nanoseconds[seat], 0) << "no timing asked for";
            }
        }
    }

    TEST(ArenaPlayerTest, ASearchSeatPlaysTheSameHandWithAndWithoutALoopOverItsWorlds) {
        // Seat 1 searches (one world, two candidates, no margin: it leaves Normal's choice where the world says so), the others are random.
        const ArenaPlayers players = Table(PlayerOfSpec("normal:searchWorlds=1,searchCandidates=2,searchMargin=0"), 1, PlayerOfSpec("random"));
        constexpr uint32_t kSearchSeeds = 2;
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + kSearchSeeds; ++seed) {
            const std::expected<HandRecord, String> plain = PlayArenaHand(seed, MahjongSettings{}, players);
            ASSERT_TRUE(plain.has_value()) << plain.error().c_str();
            EXPECT_GT(plain->decisions[1], 0);
            for (const int threads : {1, 2, 5}) {
                Tools::WorldThreads pool(threads);
                const WorldLoop loop = pool.AsLoop();
                const std::expected<HandRecord, String> looped = PlayArenaHand(seed, MahjongSettings{}, players, false, &loop);
                ASSERT_TRUE(looped.has_value()) << looped.error().c_str();
                EXPECT_EQ(looped->kind, plain->kind) << "seed " << seed << " threads " << threads;
                EXPECT_EQ(looped->winner, plain->winner) << "seed " << seed << " threads " << threads;
                EXPECT_EQ(looped->scores, plain->scores) << "seed " << seed << " threads " << threads;
                EXPECT_EQ(looped->deltas, plain->deltas) << "seed " << seed << " threads " << threads;
                EXPECT_EQ(looped->declared, plain->declared) << "seed " << seed << " threads " << threads;
                EXPECT_EQ(looped->decisions, plain->decisions) << "seed " << seed << " threads " << threads;
                EXPECT_EQ(looped->winKinds, plain->winKinds) << "seed " << seed << " threads " << threads;
            }
        }
    }

    TEST(ArenaPlayerTest, ALoopChangesNothingForPlayersThatDoNotSearch) {
        const ArenaPlayers players = Table(PlayerOfSpec("normal"), 0, PlayerOfSpec("random"));
        Tools::WorldThreads pool(3);
        const WorldLoop loop = pool.AsLoop();
        const std::expected<HandRecord, String> plain = PlayArenaHand(kFirstSeed, MahjongSettings{}, players);
        const std::expected<HandRecord, String> looped = PlayArenaHand(kFirstSeed, MahjongSettings{}, players, true, &loop);
        ASSERT_TRUE(plain.has_value());
        ASSERT_TRUE(looped.has_value());
        EXPECT_EQ(looped->deltas, plain->deltas);
        EXPECT_EQ(looped->decisions, plain->decisions);
        EXPECT_GT(looped->nanoseconds[0], 0) << "the timing is kept with a loop";
    }

    TEST(ArenaPlayerTest, TimingIsKeptOnlyWhenAskedFor) {
        const ArenaPlayers players = Table(PlayerOfSpec("normal"), 0, PlayerOfSpec("random"));
        const std::expected<HandRecord, String> plain = PlayArenaHand(kFirstSeed, MahjongSettings{}, players, false);
        const std::expected<HandRecord, String> timed = PlayArenaHand(kFirstSeed, MahjongSettings{}, players, true);
        ASSERT_TRUE(plain.has_value());
        ASSERT_TRUE(timed.has_value());
        // The play is the same; only the clock is added.
        EXPECT_EQ(plain->deltas, timed->deltas);
        EXPECT_EQ(plain->decisions, timed->decisions);
        EXPECT_GT(timed->nanoseconds[0], 0);
    }

    TEST(ArenaPlayerTest, WinKindsAreTheKindsOfTheSettlement) {
        // Four Normal players play like `ComputerTable(seed)` (the same seat seeds), so the same hand is finished here and settled.
        const MahjongSettings settings;
        const ArenaPlayers players = Table(PlayerOfSpec("normal"), 0, PlayerOfSpec("normal"));
        int wins = 0;
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + 24; ++seed) {
            MahjongRng wallRng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel hand;
            ASSERT_TRUE(hand.Begin(settings, MakeWall(wallRng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);
            ASSERT_TRUE(table.PlayHand(hand).has_value());
            const HandSettlement settlement = SettleHand(hand);

            const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players);
            ASSERT_TRUE(record.has_value()) << record.error().c_str();
            EXPECT_EQ(record->winner, settlement.winner) << "seed " << seed;
            EXPECT_EQ(record->scores, settlement.scores);
            EXPECT_EQ(record->deltas, settlement.deltas);
            if (!IsSeat(settlement.winner)) {
                EXPECT_TRUE(record->winKinds.empty());
                continue;
            }
            ++wins;
            Vector<ScoreKind> expected;
            for (const ScoreLine& line : settlement.breakdowns[settlement.winner].lines) {
                if (eastl::find(expected.begin(), expected.end(), line.kind) == expected.end()) {
                    expected.push_back(line.kind);
                }
            }
            EXPECT_EQ(record->winKinds, expected) << "seed " << seed;
            EXPECT_FALSE(record->winKinds.empty());
            // Each kind once.
            for (size_t i = 0; i < record->winKinds.size(); ++i) {
                EXPECT_EQ(std::count(record->winKinds.begin(), record->winKinds.end(), record->winKinds[i]), 1);
            }
        }
        EXPECT_GT(wins, 0);
    }

    TEST(ArenaPlayerTest, TheArenaPlaysTheHandsOfComputerStrengthTest) {
        // Normal on each seat in turn against three random seats: the reference of `ArenaTestSupport.h`, which `ComputerStrengthTest` plays too.
        const ArenaPlayer normal = PlayerOfSpec("normal");
        const ArenaPlayer random = PlayerOfSpec("random");
        int hands = 0;
        int focusWins = 0;
        int randomWins = 0;
        int drawn = 0;
        int focusPoints = 0;
        for (int index = 0; index < kSeedCount; ++index) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const std::expected<HandRecord, String> record = PlayArenaHand(kFirstSeed + static_cast<uint32_t>(index), MahjongSettings{}, Table(normal, seat, random));
                ASSERT_TRUE(record.has_value()) << record.error().c_str();
                ++hands;
                focusWins += record->winner == seat ? 1 : 0;
                randomWins += IsSeat(record->winner) && record->winner != seat ? 1 : 0;
                drawn += record->kind == ResultKind::Drawn ? 1 : 0;
                focusPoints += record->deltas[seat];
            }
        }
        EXPECT_EQ(hands, kStrengthHands);
        EXPECT_EQ(focusWins, kStrengthFocusWins);
        EXPECT_EQ(randomWins, kStrengthRandomWins);
        EXPECT_EQ(drawn, kStrengthDrawn);
        EXPECT_EQ(focusPoints, kStrengthFocusPoints);
    }

    TEST(ArenaPlayerTest, AProfilePlayerPlaysLikeTheComputerPlayerOfItsLevel) {
        // The Easy profile through the arena is `ComputerPlayer(seed, Easy)`: four Easy seats play the hand of `ComputerTable(seed, Easy)`.
        const MahjongSettings settings;
        const ArenaPlayers players = Table(PlayerOfSpec("easy"), 0, PlayerOfSpec("easy"));
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + 12; ++seed) {
            MahjongRng wallRng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel hand;
            ASSERT_TRUE(hand.Begin(settings, MakeWall(wallRng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed, kEasyProfile);
            ASSERT_TRUE(table.PlayHand(hand).has_value());
            const HandSettlement settlement = SettleHand(hand);
            const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players);
            ASSERT_TRUE(record.has_value());
            EXPECT_EQ(record->deltas, settlement.deltas) << "seed " << seed;
            EXPECT_EQ(record->winner, settlement.winner) << "seed " << seed;
        }
    }

    TEST(ArenaPlayerTest, FourSearchSeatsPlayTheHandOfTheComputerTableWhateverTheLoop) {
        // The search seats are `ComputerPlayer`s, so the arena's hand is the one `ComputerTable` plays by the same profile: with no loop
        // (the worlds one after the other) and with a pool of threads alike.
        const ArenaPlayer search = PlayerOfSpec("normal:searchWorlds=2,searchCandidates=2");
        ArenaPlayers players;
        players.fill(search);
        Tools::WorldThreads pool(3);
        const WorldLoop loop = pool.AsLoop();
        const MahjongSettings settings;
        constexpr uint32_t kSearchSeeds = 2;
        for (uint32_t seed = kFirstSeed; seed < kFirstSeed + kSearchSeeds; ++seed) {
            MahjongRng wallRng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel hand;
            ASSERT_TRUE(hand.Begin(settings, MakeWall(wallRng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed, search.profile);
            ASSERT_TRUE(table.PlayHand(hand).has_value());
            const HandSettlement settlement = SettleHand(hand);
            for (const WorldLoop* worlds : {static_cast<const WorldLoop*>(nullptr), &loop}) {
                const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players, false, worlds);
                ASSERT_TRUE(record.has_value()) << record.error().c_str();
                EXPECT_EQ(record->deltas, settlement.deltas) << "seed " << seed << (worlds != nullptr ? " pool" : " serial");
                EXPECT_EQ(record->scores, settlement.scores) << "seed " << seed << (worlds != nullptr ? " pool" : " serial");
                EXPECT_EQ(record->winner, settlement.winner) << "seed " << seed << (worlds != nullptr ? " pool" : " serial");
            }
        }
    }

    // ----- netsearch: the search with a network's rollouts -----

    namespace {

        String NetSearchSpec(StringView head) {
            return Format("{}{}:{}", kNetSearchPrefix, head, GoldenNetPath("tiny.bin"));
        }

    }  // namespace

    TEST(ArenaPlayerTest, ANetSearchPlayerReadsItsPartsTheNetworkAndKeepsTheSpecAsItsName) {
        const String spec = NetSearchSpec("net:net:2:3:30");
        const ArenaPlayer player = PlayerOfSpec(spec);
        ASSERT_TRUE(player.netSearch.has_value());
        EXPECT_EQ(player.name, spec);
        EXPECT_EQ(player.netSearch->base, NetSearchBase::Net);
        EXPECT_TRUE(player.netSearch->netRollouts);
        EXPECT_EQ(player.netSearch->worlds, 2);
        EXPECT_EQ(player.netSearch->candidates, 3);
        EXPECT_EQ(player.netSearch->margin, 30);
        EXPECT_NE(player.netSearch->net, nullptr);
        EXPECT_EQ(player.net, nullptr) << "it is no `net:` player";
        EXPECT_FALSE(player.random);
        EXPECT_EQ(player.oracle, OracleKind::None);

        const ArenaPlayer normalRollouts = PlayerOfSpec(NetSearchSpec("net:normal:4:2:0"));
        EXPECT_EQ(normalRollouts.netSearch->base, NetSearchBase::Net);
        EXPECT_FALSE(normalRollouts.netSearch->netRollouts);
        EXPECT_EQ(normalRollouts.netSearch->margin, 0);

        // The search over Normal's choosers keeps its knobs in the profile a `ComputerPlayer` plays by.
        const ArenaPlayer overNormal = PlayerOfSpec(NetSearchSpec("normal:net:5:4:20"));
        EXPECT_EQ(overNormal.netSearch->base, NetSearchBase::Normal);
        EXPECT_TRUE(overNormal.netSearch->netRollouts);
        LevelProfile expected = kNormalProfile;
        expected.searchWorlds = 5;
        expected.searchCandidates = 4;
        expected.searchMargin = 20;
        EXPECT_EQ(overNormal.profile, expected);

        // The largest of each knob is accepted, the path runs to the end (a drive letter has a colon) and is no knob.
        const ArenaPlayer widest = PlayerOfSpec(NetSearchSpec(Format("net:net:{}:{}:{}", kSearchMaxWorlds, kSearchMaxCandidates, kSearchMaxMargin).c_str()));
        EXPECT_EQ(widest.netSearch->worlds, kSearchMaxWorlds);
        EXPECT_EQ(widest.netSearch->candidates, kSearchMaxCandidates);
        EXPECT_EQ(widest.netSearch->margin, kSearchMaxMargin);
        const ArenaPlayer smallest = PlayerOfSpec(NetSearchSpec("net:net:1:2:0"));
        EXPECT_EQ(smallest.netSearch->worlds, 1);
        EXPECT_EQ(smallest.netSearch->candidates, kSearchMinCandidates);
    }

    TEST(ArenaPlayerTest, ANetSearchPlayerRefusesEachBadPartByItsName) {
        const auto refused = [&](StringView head, const char* part) {
            const String error = ErrorOf(NetSearchSpec(head));
            EXPECT_TRUE(Contains(error, part)) << ToStd(head);
            EXPECT_TRUE(Contains(error, Format("{}{}", kNetSearchPrefix, head).c_str())) << "it names the spec: " << error.c_str();
        };
        refused("fast:net:2:3:30", "base");
        refused(":net:2:3:30", "base");
        refused("net:slow:2:3:30", "rollouts");
        refused("net::2:3:30", "rollouts");
        refused("normal:normal:2:3:30", "normal:normal");
        refused("net:net:0:3:30", "worlds");
        refused(Format("net:net:{}:3:30", kSearchMaxWorlds + 1).c_str(), "worlds");
        refused("net:net:two:3:30", "worlds");
        refused("net:net:-1:3:30", "worlds");
        refused("net:net:2:1:30", "candidates");
        refused(Format("net:net:2:{}:30", kSearchMaxCandidates + 1).c_str(), "candidates");
        refused("net:net:2:3:101", "margin");
        refused("net:net:2:3:x", "margin");
        refused("net:net:2:3:-5", "margin");
        // A part is missing: the path is the rest, so the parts before it have to be there.
        EXPECT_TRUE(Contains(ErrorOf(Format("{}net:net:2:3", kNetSearchPrefix).c_str()), "margin"));
        EXPECT_TRUE(Contains(ErrorOf(Format("{}net", kNetSearchPrefix).c_str()), "rollouts"));
        EXPECT_TRUE(Contains(ErrorOf(Format("{}net:net:2:3:30:", kNetSearchPrefix).c_str()), "path"));
        EXPECT_TRUE(Contains(ErrorOf(Format("{}net:net:2:3:30", kNetSearchPrefix).c_str()), "path"));
        const String noFile = ErrorOf(Format("{}net:net:2:3:30:no/such/network.bin", kNetSearchPrefix).c_str());
        EXPECT_TRUE(Contains(noFile, "no/such/network.bin")) << noFile.c_str();
        EXPECT_TRUE(Contains(noFile, "network"));
        // It is no `net:` player, and a spec that only looks like one stays what it is.
        EXPECT_FALSE(ParseArenaPlayer(Format("netsearch{}", GoldenNetPath("tiny.bin")).c_str()).has_value());
        EXPECT_FALSE(ParseArenaPlayer("netsearch").has_value());
    }

}  // namespace BECore::Mahjong::Arena
