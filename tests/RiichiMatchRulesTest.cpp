#include <Common/JsonEdit.h>
#include <Common/Require.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MahjongSetState.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The rules of a match of the riichi kind: who deals next, the round wind, honba, when the match ends, and what a preset and a
/// position say of it. Made-up settlements over the classic's settings with the switches set one by one.
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 7;
        constexpr int kHonbaPayment = 100;
        constexpr int kStart = 25000;
        constexpr int kTarget = 30000;
        constexpr int kStake = 1000;
        constexpr SeatScores kEven = {kStart, kStart, kStart, kStart};
        /// Seat 0 holds the target.
        constexpr SeatScores kOneAtTarget = {31000, 23000, 23000, 23000};

        MahjongSettings Settings() {
            MahjongSettings settings;
            settings.handsPerMatch = kShortMatchHands;
            settings.rules.dealerRepeats = true;
            settings.rules.honbaPayment = kHonbaPayment;
            return settings;
        }

        HandSettlement WinOf(Seat winner) {
            HandSettlement settlement;
            settlement.kind = ResultKind::Win;
            settlement.winner = winner;
            return settlement;
        }

        HandSettlement DrawnWith(std::initializer_list<Seat> waiting, DrawnKind draw = DrawnKind::Exhaustive) {
            HandSettlement settlement;
            settlement.draw = draw;
            for (const Seat seat : waiting) {
                settlement.waiting[seat] = true;
            }
            return settlement;
        }

        Match StartedMatch(const MahjongSettings& settings) {
            Match match;
            EXPECT_TRUE(match.Start(settings, kSeed).has_value());
            return match;
        }

        void Apply(Match& match, const HandSettlement& settlement) {
            ASSERT_TRUE(match.ApplySettlement(settlement).has_value());
        }

        /// `Settings` with every end of a match switched on.
        MahjongSettings WithEnds() {
            MahjongSettings settings = Settings();
            settings.startingScore = kStart;
            settings.rules.callingStake = kStake;
            settings.rules.targetScore = kTarget;
            settings.rules.bankruptEnds = true;
            settings.rules.dealerFirstEnds = true;
            return settings;
        }

        Match MatchAt(const MahjongSettings& settings, Seat east, int handsPlayed, const SeatScores& scores = kEven) {
            FixedStart start = MakeSamplePosition(east, handsPlayed);
            start.scores = scores;
            Match match;
            EXPECT_TRUE(match.Start(settings, kSeed, start).has_value());
            return match;
        }

        /// Rules that bring a length and a starting score of their own.
        RulePreset Bringing() {
            RulePreset preset{.name = "bringing"_intern};
            preset.rules.startingScore = kStart;
            preset.rules.handsPerMatch = kShortMatchHands;
            return preset;
        }

        /// The sample position with `honba` and `tableStakes` on the table.
        FixedStart PositionWith(int honba, int tableStakes) {
            FixedStart start = MakeSamplePosition(0, 0);
            start.honba = honba;
            start.tableStakes = tableStakes;
            return start;
        }

        /// The first event of the log of a classic match begun from the sample position.
        MatchLogEvent ClassicStartFromAPosition() {
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            EXPECT_TRUE(session.StartMatch(MahjongSettings{}, kSeed, kDefaultSeatSetup, UniformLevels(kDefaultLevel), PositionWith(0, 0)).has_value());
            return At(log.Events(), 0);
        }

        /// `EndsMatch` answers `over` and applying the settlement does as it said.
        void ExpectEnds(Match match, const HandSettlement& settlement, bool over, const char* what) {
            EXPECT_EQ(match.EndsMatch(settlement), over) << what;
            ASSERT_TRUE(match.ApplySettlement(settlement).has_value()) << what;
            EXPECT_EQ(match.GetPhase() == MatchPhase::Finished, over) << what;
        }

    }  // namespace

    TEST(RiichiMatchRulesTest, ATargetAndTheDealersEndAskForRepeats) {
        RuleSet rules = WithEnds().rules;
        EXPECT_TRUE(IsPlayable(rules));
        for (const int target : {-1, kMaxScore + 1}) {
            rules.targetScore = target;
            EXPECT_FALSE(IsPlayable(rules)) << target;
        }

        rules = RuleSet{};
        rules.bankruptEnds = true;
        EXPECT_TRUE(IsPlayable(rules));
        rules.targetScore = kTarget;
        EXPECT_FALSE(IsPlayable(rules));
        rules.targetScore = 0;
        rules.dealerFirstEnds = true;
        EXPECT_FALSE(IsPlayable(rules));
    }

    TEST(RiichiMatchRulesTest, AScoreBelowZeroEndsTheMatchAndZeroDoesNot) {
        HandSettlement toZero = WinOf(0);
        toZero.deltas = {kStart, -kStart, 0, 0};
        HandSettlement below = WinOf(0);
        below.deltas = {kStart + 100, -kStart - 100, 0, 0};

        ExpectEnds(MatchAt(WithEnds(), 2, 0), toZero, false, "a score of 0");
        ExpectEnds(MatchAt(WithEnds(), 2, 0), below, true, "below 0");

        MahjongSettings without = WithEnds();
        without.rules.bankruptEnds = false;
        ExpectEnds(MatchAt(without, 2, 0), below, false, "no switch");

        MahjongSettings classic;
        classic.startingScore = kStart;
        classic.rules.bankruptEnds = true;
        ExpectEnds(MatchAt(classic, 2, 0), below, true, "without repeats");
    }

    TEST(RiichiMatchRulesTest, TheScheduledEndAsksForASeatAtTheTarget) {
        const HandSettlement passes = WinOf(3);
        ExpectEnds(MatchAt(WithEnds(), 2, 7, kOneAtTarget), passes, true, "a seat at the target");

        HandSettlement reaches = WinOf(3);
        reaches.deltas = {0, -5000, 0, 5000};
        ExpectEnds(MatchAt(WithEnds(), 2, 7), reaches, true, "the hand brings a seat to the target");

        Match match = MatchAt(WithEnds(), 2, 7);
        EXPECT_FALSE(match.EndsMatch(passes));
        Apply(match, passes);
        EXPECT_EQ(match.GetPhase(), MatchPhase::InHand);
        EXPECT_EQ(match.HandsPlayed(), 8);
        EXPECT_EQ(match.RoundWind(), Wind::West);
    }

    TEST(RiichiMatchRulesTest, TheExtraWindEndsOnTheFirstSeatAtTheTargetOrAtItsEnd) {
        const HandSettlement passes = WinOf(3);
        ExpectEnds(MatchAt(WithEnds(), 2, 9, kOneAtTarget), passes, true, "the deal passes with a seat at the target");
        ExpectEnds(MatchAt(WithEnds(), 2, 9), passes, false, "the deal passes");
        ExpectEnds(MatchAt(WithEnds(), 2, 9, kOneAtTarget), WinOf(2), true, "East wins with a seat at the target");
        ExpectEnds(MatchAt(WithEnds(), 2, 9, kOneAtTarget), DrawnWith({2}), true, "East waits with a seat at the target");
        ExpectEnds(MatchAt(WithEnds(), 2, 9), WinOf(2), false, "East wins");
        ExpectEnds(MatchAt(WithEnds(), 2, 11), passes, true, "the last deal of the extra wind");
        ExpectEnds(MatchAt(WithEnds(), 2, 11), WinOf(2), false, "East keeps the last deal of the extra wind");

        MahjongSettings eastOnly = WithEnds();
        eastOnly.handsPerMatch = 4;
        Match match = MatchAt(eastOnly, 2, 3);
        Apply(match, passes);
        EXPECT_EQ(match.GetPhase(), MatchPhase::InHand);
        EXPECT_EQ(match.RoundWind(), Wind::South);
    }

    TEST(RiichiMatchRulesTest, TheLeadingDealerEndsTheMatchOnTheLastHand) {
        constexpr Seat kEast = 2;
        constexpr SeatScores kLeads = {23000, 23000, 31000, 23000};
        constexpr SeatScores kSecond = {32000, 18000, 31000, 19000};
        constexpr SeatScores kBelowTarget = {23000, 23000, 29000, 25000};
        // Seat 3 was the first East of this position, so it ranks before East among equal scores.
        constexpr SeatScores kTied = {19000, 19000, 31000, 31000};
        const HandSettlement wins = WinOf(kEast);

        ExpectEnds(MatchAt(WithEnds(), kEast, 7, kLeads), wins, true, "first and at the target");
        ExpectEnds(MatchAt(WithEnds(), kEast, 7, kLeads), DrawnWith({kEast}), true, "a waiting draw");
        ExpectEnds(MatchAt(WithEnds(), kEast, 7, kLeads), DrawnWith({kEast}, DrawnKind::FourWinds), false, "an abortive draw");
        ExpectEnds(MatchAt(WithEnds(), kEast, 7, kSecond), wins, false, "not first");
        ExpectEnds(MatchAt(WithEnds(), kEast, 7, kTied), wins, false, "behind an equal score");
        ExpectEnds(MatchAt(WithEnds(), kEast, 7, kBelowTarget), wins, false, "below the target");
        ExpectEnds(MatchAt(WithEnds(), kEast, 6, kLeads), wins, false, "not the last hand");

        MahjongSettings without = WithEnds();
        without.rules.dealerFirstEnds = false;
        ExpectEnds(MatchAt(without, kEast, 7, kLeads), wins, false, "no switch");
    }

    TEST(RiichiMatchRulesTest, EqualScoresRankByTheStartingOrderUnderRepeats) {
        // One deal has passed and seat 2 is East, so seat 1 was the first.
        Match match = MatchAt(WithEnds(), 2, 1);
        EXPECT_EQ(match.Standings(), (Array<Seat, kSeatCount>{1, 2, 3, 0}));
        Apply(match, WinOf(0));
        EXPECT_EQ(match.Standings(), (Array<Seat, kSeatCount>{1, 2, 3, 0}));

        MahjongSettings without = Settings();
        without.rules.dealerRepeats = false;
        EXPECT_EQ(MatchAt(without, 2, 1).Standings(), (Array<Seat, kSeatCount>{0, 1, 2, 3}));
    }

    TEST(RiichiMatchRulesTest, StakesLeftAtTheEndGoToTheFirstPlace) {
        HandSettlement draw = DrawnWith({});
        draw.deltas = {-kStake, -kStake, 0, 0};
        draw.stakesLeft = 2;
        Match match = MatchAt(WithEnds(), 2, 11, {25000, 25000, 24000, 26000});
        Apply(match, draw);

        ASSERT_EQ(match.GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(match.Scores(), (SeatScores{24000, 24000, 24000, 28000}));
        EXPECT_EQ(match.TableStakes(), 0);
        EXPECT_EQ(match.History().back().stakesLeft, 2);
    }

    TEST(RiichiMatchRulesTest, TheDealsOfAMatchWithRepeatsAreBounded) {
        const HandSettlement aborted = DrawnWith({}, DrawnKind::FourWinds);
        Match match = StartedMatch(WithEnds());
        for (int deal = 1; deal < kMaxDealsPerMatch; ++deal) {
            Apply(match, aborted);
        }
        ASSERT_EQ(match.GetPhase(), MatchPhase::InHand);
        ExpectEnds(eastl::move(match), aborted, true, "the last deal the bound allows");
    }

    TEST(RiichiMatchRulesTest, APositionMayStandInTheExtraWind) {
        EXPECT_EQ(MaxHandsPlayed(WithEnds()), kShortMatchHands + kSeatCount);
        EXPECT_EQ(MaxHandsPlayed(Settings()), kShortMatchHands);

        const auto starts = [](const MahjongSettings& settings, int handsPlayed) {
            Match match;
            return match.Start(settings, kSeed, MakeSamplePosition(0, handsPlayed)).has_value();
        };
        EXPECT_TRUE(starts(WithEnds(), kShortMatchHands + kSeatCount - 1));
        EXPECT_FALSE(starts(WithEnds(), kShortMatchHands + kSeatCount));
        EXPECT_FALSE(starts(Settings(), kShortMatchHands));
    }

    TEST(RiichiMatchRulesTest, APresetBringsTheStartAndTheLengthAndTakesThemBack) {
        const RulePreset& classic = Require(FindRulePreset(kClassicRulesName));
        MahjongSettings settings;
        ApplyPreset(settings, Bringing());
        EXPECT_EQ(settings.startingScore, kStart);
        EXPECT_EQ(settings.handsPerMatch, kShortMatchHands);

        ApplyPreset(settings, classic);
        EXPECT_EQ(settings.startingScore, kStartingScore);
        EXPECT_EQ(settings.handsPerMatch, kFullMatchHands);

        ApplyPreset(settings, Bringing());
        settings.startingScore = kTarget;
        settings.handsPerMatch = kRoundsPerMatch;
        ApplyPreset(settings, classic);
        EXPECT_EQ(settings.startingScore, kTarget) << "no longer the earlier preset's own";
        EXPECT_EQ(settings.handsPerMatch, kFullMatchHands) << "a length of the earlier rules does not stay";

        settings.handsPerMatch = kShortMatchHands;
        ApplyPreset(settings, classic);
        EXPECT_EQ(settings.handsPerMatch, kShortMatchHands) << "rules that brought no length leave the choice";
    }

    TEST(RiichiMatchRulesTest, TheStartAndTheLengthOfRulesAreBounded) {
        RuleSet rules = Bringing().rules;
        EXPECT_TRUE(IsPlayable(rules));
        for (const int hands : {-kRoundsPerMatch, kRoundsPerMatch + 2, kMaxHandsPerMatch + kRoundsPerMatch}) {
            rules.handsPerMatch = hands;
            EXPECT_FALSE(IsPlayable(rules)) << hands;
        }
        rules.handsPerMatch = kRoundsPerMatch;
        EXPECT_TRUE(IsPlayable(rules));
        for (const int score : {-1, kMaxScore + 1}) {
            rules.startingScore = score;
            EXPECT_FALSE(IsPlayable(rules)) << score;
        }
    }

    TEST(RiichiMatchRulesTest, APositionStartsWithWhatLiesOnTheTable) {
        Match match;
        ASSERT_TRUE(match.Start(WithEnds(), kSeed, PositionWith(2, 3)).has_value());
        EXPECT_EQ(match.Honba(), 2);
        EXPECT_EQ(match.Hand().Honba(), 2);
        EXPECT_EQ(match.TableStakes(), 3);
        EXPECT_EQ(match.Hand().TableStakes(), 3);

        for (const FixedStart& bad : {PositionWith(-1, 0), PositionWith(kMaxHonba + 1, 0), PositionWith(0, -1), PositionWith(0, kMaxTableStakes + 1)}) {
            const MatchStatus refused = match.Start(WithEnds(), kSeed, bad);
            ASSERT_FALSE(refused.has_value()) << bad.honba << ", " << bad.tableStakes;
            EXPECT_EQ(refused.error(), MatchError::BadDeal);
        }
        EXPECT_FALSE(match.Start(MahjongSettings{}, kSeed, PositionWith(1, 0)).has_value());
        EXPECT_FALSE(match.Start(MahjongSettings{}, kSeed, PositionWith(0, 1)).has_value());
        EXPECT_EQ(match.Honba(), 2) << "a refusal changes nothing";
    }

    TEST(RiichiMatchRulesTest, ALogKeepsWhatLiesOnTheTableAndAClassicLineKeepsItsBytes) {
        MatchLogEvent start = ClassicStartFromAPosition();
        ASSERT_TRUE(start.state.has_value());
        const String classic = EventText(start);
        EXPECT_EQ(classic.find("honba"), String::npos);
        EXPECT_EQ(classic.find("tableStakes"), String::npos);

        start.state->honba = 2;
        start.state->tableStakes = 3;
        const String line = EventText(start);
        ExpectCanonical(line);
        const ParsedDoc json(StringView(line.c_str(), line.size()));
        const auto back = EventFromJson(json);
        ASSERT_TRUE(back.has_value()) << back.error().c_str();
        EXPECT_EQ(*back, start);
    }

    TEST(RiichiMatchRulesTest, SetStateReadsWhatLiesOnTheTableUnderRulesThatPayIt) {
        const String state = JsonWith("{}", "/deal", FixedDealText(MakeSamplePosition().deal));
        const auto with = [&state](StringView pointer, const char* raw) { return JsonWith(StringView(state.c_str(), state.size()), pointer, raw); };
        const auto parse = [](const String& text, const MahjongSettings& game) {
            SetStateDefaults defaults;
            defaults.settings = game;
            return ParseSetState(ParsedDoc(StringView(text.c_str(), text.size())), defaults);
        };

        for (const char* key : {"/honba", "/tableStakes"}) {
            const auto read = parse(with(key, "2"), RiichiSettings());
            ASSERT_TRUE(read.has_value()) << key << ": " << read.error().message.c_str();
            const FixedStart& start = std::get<SetStateDeal>(*read).start;
            EXPECT_EQ(start.honba + start.tableStakes, 2) << key;
            EXPECT_FALSE(parse(with(key, "-1"), RiichiSettings()).has_value()) << key;
            EXPECT_FALSE(parse(with(key, "2"), MahjongSettings{}).has_value()) << key;
            EXPECT_TRUE(parse(with(key, "0"), MahjongSettings{}).has_value()) << key;
            const String log = JsonWith(R"({"log": ""})", key, "0");
            const auto refused = parse(log, RiichiSettings());
            ASSERT_FALSE(refused.has_value()) << key;
            EXPECT_NE(refused.error().message.find("is a key of 'deal'"), decltype(refused.error().message)::npos) << refused.error().message.c_str();
        }
    }

    TEST(RiichiMatchRulesTest, ACallOfSetStateWinsOverTheRulesItNames) {
        MahjongSettings game;
        ApplyPreset(game, Bringing());
        SetStateDefaults defaults;
        defaults.settings = game;
        const String deal = JsonWith("{}", "/deal", FixedDealText(MakeSamplePosition().deal));
        const String text = JsonWith(StringView(deal.c_str(), deal.size()), "/settings", R"({"rules": "classic", "handsPerMatch": 8})");

        const auto read = ParseSetState(ParsedDoc(StringView(text.c_str(), text.size())), defaults);

        ASSERT_TRUE(read.has_value()) << read.error().message.c_str();
        const SetStateDeal& request = std::get<SetStateDeal>(*read);
        EXPECT_EQ(request.settings.handsPerMatch, kShortMatchHands);
        EXPECT_EQ(request.settings.startingScore, kStartingScore);
    }

    TEST(RiichiMatchRulesTest, TheDealStaysOrPassesByTheOutcome) {
        constexpr Seat kEast = 2;
        constexpr MatchProgress kBefore{5, kEast};
        constexpr MatchProgress kStays = kBefore;
        constexpr MatchProgress kPasses{6, 3};

        HandSettlement eastSecond = WinOf(3);
        eastSecond.alsoWon[kEast] = true;
        HandSettlement nagashiOfAnother = DrawnWith({kEast});
        nagashiOfAnother.nagashi[1] = true;
        HandSettlement nagashiOfEast = DrawnWith({1});
        nagashiOfEast.nagashi[kEast] = true;

        struct Case {
            const char* name;
            HandSettlement settlement;
            MatchProgress after;
        };
        const Case cases[] = {
            {"East wins", WinOf(kEast), kStays},
            {"East is the second of two winners", eastSecond, kStays},
            {"another seat wins", WinOf(3), kPasses},
            {"East waits at a drawn wall", DrawnWith({kEast}), kStays},
            {"East does not wait at a drawn wall", DrawnWith({0, 1, 3}), kPasses},
            {"nobody waits", DrawnWith({}), kPasses},
            {"nagashi with a waiting East", nagashiOfAnother, kStays},
            {"nagashi of an East that does not wait", nagashiOfEast, kPasses},
            {"nine terminals", DrawnWith({}, DrawnKind::NineTerminals), kStays},
            {"four winds", DrawnWith({}, DrawnKind::FourWinds), kStays},
            {"four declarations", DrawnWith({}, DrawnKind::FourDeclarations), kStays},
            {"four kongs", DrawnWith({}, DrawnKind::FourKongs), kStays},
            {"three wins", DrawnWith({}, DrawnKind::ThreeWins), kStays},
        };

        for (const bool replay : {false, true}) {
            MahjongSettings settings = Settings();
            settings.replayDrawnHand = replay;
            for (const Case& test : cases) {
                EXPECT_EQ(NextProgress(kBefore, test.settlement, settings), test.after) << test.name << ", replay " << replay;
            }
        }
        EXPECT_EQ(NextProgress({0, 3}, WinOf(1), Settings()), (MatchProgress{1, 0})) << "the deal wraps";
    }

    TEST(RiichiMatchRulesTest, ARoundWindIsADealPerSeat) {
        EXPECT_EQ(HandsPerRound(Settings()), kSeatCount);
        EXPECT_EQ(RoundWindOf(0, Settings()), Wind::East);
        EXPECT_EQ(RoundWindOf(3, Settings()), Wind::East);
        EXPECT_EQ(RoundWindOf(4, Settings()), Wind::South);
        EXPECT_EQ(RoundWindOf(8, Settings()), Wind::West);

        MahjongSettings without = Settings();
        without.rules.dealerRepeats = false;
        EXPECT_EQ(HandsPerRound(without), kShortMatchHands / kRoundsPerMatch);
    }

    TEST(RiichiMatchRulesTest, HonbaCountTheDrawsAndTheWinsOfEastInARow) {
        Match match = StartedMatch(Settings());
        EXPECT_EQ(match.Honba(), 0);
        const auto expectHonba = [&match](int honba) {
            EXPECT_EQ(match.Honba(), honba);
            EXPECT_EQ(match.Hand().Honba(), honba);
        };

        Apply(match, WinOf(match.East()));
        expectHonba(1);
        Apply(match, DrawnWith({}));
        expectHonba(2);
        HandSettlement both = WinOf(NextSeat(match.East()));
        both.alsoWon[match.East()] = true;
        Apply(match, both);
        expectHonba(3);
        Apply(match, WinOf(NextSeat(match.East())));
        expectHonba(0);

        Apply(match, DrawnWith({}));
        ASSERT_TRUE(match.Start(Settings(), kSeed).has_value());
        expectHonba(0);
    }

    TEST(RiichiMatchRulesTest, HonbaAreCountedWithoutRepeatsUpToTheirBoundAndOnlyWhereTheRulesPayThem) {
        MahjongSettings settings = Settings();
        settings.rules.dealerRepeats = false;
        Match match = StartedMatch(settings);
        for (int hand = 0; hand <= kMaxHonba; ++hand) {
            Apply(match, DrawnWith({}));
        }
        EXPECT_EQ(match.Honba(), kMaxHonba);

        settings.rules.honbaPayment = 0;
        Match unpaid = StartedMatch(settings);
        Apply(unpaid, DrawnWith({}));
        EXPECT_EQ(unpaid.Honba(), 0);
    }

    TEST(RiichiMatchRulesTest, AWaitingEastKeepsTheDealAtADrawnWallWithNoTenpaiPayments) {
        FixedWallSpec spec;
        spec.hands[0] = "1p 2p 3p 2s 3s 4s 5s 6s 7s 8m 9m Ew Ew";
        spec.hands[1] = "4p 5p 6p 6p 7p 8p 3m 4m Nw Nw 1s 2s 3s";
        spec.hands[2] = "1m 4m 7m 1p 4p 7p 2s Sw Ww Nw Rd Wd Gd";
        spec.hands[3] = "1m 4m 5m 8p 9p 1s 9s Sw Ww Nw Rd Wd Gd";
        spec.live = "Gd Wd";
        spec.liveAfterDeal = 2;
        FixedStart start;
        start.deal = MakeFixedDeal(spec);

        for (const bool repeats : {true, false}) {
            MahjongSettings settings = Settings();
            settings.rules.dealerRepeats = repeats;
            Match match;
            ASSERT_TRUE(match.Start(settings, kSeed, start).has_value());
            ASSERT_TRUE(match.Hand().Discard(kSeat0, T("Gd"), false).has_value());
            ASSERT_TRUE(match.Hand().Discard(kSeat1, T("Wd"), false).has_value());
            const auto settled = match.EndHand();
            ASSERT_TRUE(settled.has_value());

            EXPECT_EQ(settled->waiting, (Array<bool, kSeatCount>{repeats, repeats, false, false}));
            EXPECT_EQ(settled->deltas, SeatScores{});
            EXPECT_EQ(match.East(), kSeat0) << "the classic replays the hand, the repeats keep a waiting East";
            EXPECT_EQ(match.HandsPlayed(), 0);
        }
    }

}  // namespace BECore::Mahjong::Tests
