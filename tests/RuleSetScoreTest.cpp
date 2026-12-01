#include <Common/Require.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/MatchLog.h>
#include <tests/FixedWall.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>

/// Scoring reads every number from the rules of its input, and a match starts only with playable ones.
namespace BECore::Mahjong::Tests {

    using BECore::Tests::At;

    namespace {

        /// A double no classic line has, so a line that shows it read it from the rules.
        constexpr int kChangedDoubles = 7;

        /// One double of the rules, the line it makes and a hand that earns that line under the classic rules.
        struct DoubleCase {
            ScoreKind kind;
            int ScoreDoubles::* value;
            ScoreInput input;
        };

        /// A self-drawn win on the first tile of `concealed`.
        ScoreInput WinOf(const String& concealed, std::initializer_list<Meld> melds = {}) {
            const Vector<Tile> tiles = ParseTiles(concealed).value();
            const String winning(ToString(At(tiles, 0)));
            return MakeWinnerInput(concealed, winning.c_str(), WinSource::SelfDraw, melds);
        }

        Vector<DoubleCase> DoubleCases() {
            // East in the East round: the flower F1 is both its own and the round's.
            const ScoreInput sets = MakeInput("1p 2p 3p", {OpenPung(T("Rd")), OpenPung(T("Ew"))}, "F1");
            const ScoreInput oneSuit = MakeInput("1p 2p 3p 4p 5p 6p");
            const ScoreInput pungs = WinOf("2p 2p 2p 5s 5s", {ConcealedKong(T("9m")), ConcealedKong(T("3s")), ConcealedKong(T("7p"))});
            ScoreInput loose = WinOf("2p 3p 4p 5s 6s 7s 7m 8m 9m 3m 4m 5m Ww Ww");
            loose.result.loose = true;
            ScoreInput last = WinOf("2p 3p 4p 5s 6s 7s 7m 8m 9m 3m 4m 5m Ww Ww");
            last.result.lastLiveTile = true;
            ScoreInput robbed = loose;
            robbed.result.loose = false;
            robbed.result.source = WinSource::RobbedKong;
            ScoreInput obvious = last;
            obvious.result.lastLiveTile = false;
            obvious.visibleWinningTileCopies = kObviouslyLastCopies;
            ScoreInput calling = obvious;
            calling.visibleWinningTileCopies = 0;
            calling.hand.callingDeclared = true;
            ScoreInput noPoints = MakeWinnerInput("5s 6s 7s 7m 8m 9m 3m 4m 5m 2p 3p 4p Ww Ww", "4p", WinSource::Discard);
            return {
                {ScoreKind::DragonSet, &ScoreDoubles::dragonSet, sets},
                {ScoreKind::OwnWindSet, &ScoreDoubles::ownWindSet, sets},
                {ScoreKind::RoundWindSet, &ScoreDoubles::roundWindSet, sets},
                {ScoreKind::OneSuitWithHonours, &ScoreDoubles::oneSuitWithHonours, MakeInput("1p 2p 3p Ww Ww")},
                {ScoreKind::OneSuitNoHonours, &ScoreDoubles::oneSuitNoHonours, oneSuit},
                {ScoreKind::OwnBonus, &ScoreDoubles::ownBonus, sets},
                {ScoreKind::RoundBonus, &ScoreDoubles::roundBonus, sets},
                {ScoreKind::OnlyPungs, &ScoreDoubles::onlyPungs, pungs},
                {ScoreKind::NoPoints, &ScoreDoubles::noPoints, noPoints},
                {ScoreKind::LooseTile, &ScoreDoubles::looseTile, loose},
                {ScoreKind::LastTile, &ScoreDoubles::lastTile, last},
                {ScoreKind::RobbedKong, &ScoreDoubles::robbedKong, robbed},
                {ScoreKind::LittleFourWinds, &ScoreDoubles::littleFourWinds, WinOf("1p 2p 3p Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw")},
                {ScoreKind::LittleThreeDragons, &ScoreDoubles::littleThreeDragons, WinOf("1p 2p 3p 4s 5s 6s Rd Rd Rd Wd Wd Wd Gd Gd")},
                {ScoreKind::TerminalsOrHonoursEverywhere, &ScoreDoubles::terminalsOrHonoursEverywhere, WinOf("1p 2p 3p 7s 8s 9s 1m 1m 1m Ww Ww Ww 9p 9p")},
                {ScoreKind::FullyConcealed, &ScoreDoubles::fullyConcealed, pungs},
                {ScoreKind::SeveralKongs, &ScoreDoubles::severalKongs, WinOf("2p 3p 4p 5s 6s 7s Ww Ww", {ConcealedKong(T("9m")), ConcealedKong(T("3s"))})},
                {ScoreKind::ObviouslyLast, &ScoreDoubles::obviouslyLast, obvious},
                {ScoreKind::CallingFirstHand, &ScoreDoubles::callingFirstHand, calling},
            };
        }

        /// One limit hand, its switch and a hand that is it under the classic rules and no other limit hand.
        struct LimitCase {
            ScoreKind kind;
            bool LimitHandRules::* on;
            ScoreInput input;
        };

        Vector<LimitCase> LimitCases() {
            ScoreInput last = MakeWinnerInput("1p 2p 3p 7m 8m 9m 5s 6s 7s Ww Ww Ww 4m 4m", "1p");
            last.result.lastLiveTile = true;
            ScoreInput loose = MakeWinnerInput("3p 4p 5p 7m 8m 9m 5s 6s 7s Ww Ww Ww 4m 4m", "5p");
            loose.result.loose = true;
            return {
                {ScoreKind::ConcealedPungsOneSuit, &LimitHandRules::concealedPungsOneSuit, WinOf("1p 1p 1p 3p 3p 3p 5p 5p 5p 8p 8p 8p 9p 9p")},
                {ScoreKind::HonoursOnly, &LimitHandRules::honoursOnly, WinOf("Ew Ew Ew Sw Sw Sw Rd Rd Rd Wd Wd Wd Gd Gd")},
                {ScoreKind::TerminalsOnly, &LimitHandRules::terminalsOnly, WinOf("1p 1p 1p 9p 9p 9p 1s 1s 1s 9m 9m 9m 9s 9s")},
                {ScoreKind::AllGreen, &LimitHandRules::allGreen, WinOf("2s 2s 2s 4s 4s 4s 6s 6s 6s 8s 8s 8s Gd Gd")},
                {ScoreKind::SevenPairsHonours, &LimitHandRules::sevenPairsHonours, WinOf("Ew Ew Sw Sw Ww Ww Nw Nw Rd Rd Wd Wd Gd Gd")},
                {ScoreKind::SevenPairsOneSuit, &LimitHandRules::sevenPairsOneSuit, WinOf("1p 1p 2p 2p 3p 3p 4p 4p 5p 5p 6p 6p 7p 7p")},
                {ScoreKind::BigThreeDragons, &LimitHandRules::bigThreeDragons, WinOf("Rd Rd Rd Wd Wd Wd Gd Gd Gd 5p 5p 5p 8p 8p")},
                {ScoreKind::BigFourWinds, &LimitHandRules::bigFourWinds, WinOf("Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw Nw 5p 5p")},
                {ScoreKind::FourKongs, &LimitHandRules::fourKongs, WinOf("8s 8s", {OpenKong(T("2p")), OpenKong(T("3s")), ConcealedKong(T("4m")), ConcealedKong(T("6p"))})},
                {ScoreKind::ThirteenOrphans, &LimitHandRules::thirteenOrphans, WinOf("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd")},
                {ScoreKind::LastTileOneDot, &LimitHandRules::lastTileOneDot, last},
                {ScoreKind::LooseTileFiveDots, &LimitHandRules::looseTileFiveDots, loose},
            };
        }

        ScoreBreakdown ScoreUnder(ScoreInput input, const RuleSet& rules) {
            input.rules = rules;
            return ScoreSeat(input);
        }

        MahjongSettings SettingsUnder(const RuleSet& rules) {
            MahjongSettings settings;
            settings.rules = rules;
            return settings;
        }

        using RulesChange = void (*)(RuleSet&);

    }  // namespace

    TEST(RuleSetScoreTest, ThePointsAndTheFactorsAreThoseOfTheRules) {
        ScoreInput input = MakeWinnerInput("4s 5s 6s 2p 3p 4p Rd Rd", "4p", WinSource::SelfDraw, {OpenPung(T("Ww")), ConcealedKong(T("5p"))});
        input.hand.bonus = ParseTiles("F3").value();
        RuleSet rules;
        rules.points.win = 30;
        rules.points.winTileFromWall = 5;
        rules.points.openSimplePung = 3;
        rules.points.honourFactor = 5;
        rules.points.concealedFactor = 7;
        rules.points.kongFactor = 3;
        rules.points.pair = 11;
        rules.points.bonus = 13;

        const ScoreBreakdown breakdown = ScoreUnder(input, rules);

        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Win), 30);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::WinTileFromWall), 5);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Pung), 3 * 5);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Kong), 3 * 7 * 3);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Pair), 11);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Bonus), 13);

        ScoreInput onlyTile = MakeWinnerInput("1p 2p 3p 4s 5s 6s 7m 8m 9m 2m 3m 4m Ww Ww", "Ww");
        rules.points.onlyWinningTile = 17;
        EXPECT_EQ(LinePoints(ScoreUnder(onlyTile, rules), ScoreKind::OnlyWinningTile), 17);
    }

    TEST(RuleSetScoreTest, EveryDoubleIsThatOfTheRulesAndNoLineAtZero) {
        const Vector<DoubleCase> cases = DoubleCases();
        EXPECT_EQ(cases.size(), ScoreDoubles::GetStaticFieldCount()) << "a double of the rules has no case here";
        for (const DoubleCase& testCase : cases) {
            RuleSet rules;
            rules.doubles.*testCase.value = kChangedDoubles;
            const ScoreBreakdown changed = ScoreUnder(testCase.input, rules);
            EXPECT_EQ(LineDoubles(changed, testCase.kind), kChangedDoubles) << Name(testCase.kind);

            rules.doubles.*testCase.value = 0;
            const ScoreBreakdown off = ScoreUnder(testCase.input, rules);
            EXPECT_EQ(CountLines(off, testCase.kind), 0) << Name(testCase.kind);
            EXPECT_EQ(off.doubles, changed.doubles - kChangedDoubles) << Name(testCase.kind);
        }
    }

    TEST(RuleSetScoreTest, WithoutTheOneSuitDoublesAOneSuitHandScoresItsPoints) {
        RuleSet rules;
        rules.doubles.oneSuitWithHonours = 0;
        rules.doubles.oneSuitNoHonours = 0;
        for (const char* hand : {"2p 2p 2p 4p 5p 6p", "2p 2p 2p 4p 5p 6p Ww Ww"}) {
            const ScoreBreakdown breakdown = ScoreUnder(MakeInput(hand), rules);
            EXPECT_EQ(breakdown.doubles, 0) << hand;
            EXPECT_EQ(breakdown.raw, breakdown.points) << hand;
            EXPECT_EQ(breakdown.lines.size(), 1U) << hand;
        }
    }

    TEST(RuleSetScoreTest, ALineWorthNothingIsNotWrittenButTheLineOfALimitHandIs) {
        RuleSet rules;
        rules.points.pair = 0;
        rules.points.bonus = 0;
        const ScoreBreakdown standing = ScoreUnder(MakeInput("Rd Rd 1p 2p 3p 7s 8s 9s", {}, "F3"), rules);
        EXPECT_TRUE(standing.lines.empty());

        const ScoreBreakdown limit = ScoreUnder(WinOf("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd"), rules);
        ASSERT_EQ(limit.limitHand, ScoreKind::ThirteenOrphans);
        ASSERT_EQ(limit.lines.size(), 1U);
        EXPECT_EQ(At(limit.lines, 0).kind, ScoreKind::ThirteenOrphans);
    }

    TEST(RuleSetScoreTest, NoPointsMeansNothingButTheWinPointsOfTheRules) {
        const ScoreInput input = MakeWinnerInput("5s 6s 7s 7m 8m 9m 3m 4m 5m 2p 3p 4p Ww Ww", "4p", WinSource::Discard);
        RuleSet rules;
        rules.points.win = 30;

        EXPECT_EQ(CountLines(ScoreUnder(input, rules), ScoreKind::NoPoints), 1);
    }

    TEST(RuleSetScoreTest, TheScoreAndTheLimitAreRoundedByTheRules) {
        const ScoreInput input = WinOf("2p 3p 4p 5s 6s 7s 7m 8m 9m 3m 4m 5m Ww Ww");
        RuleSet rules;
        rules.rounding = 1;
        const ScoreBreakdown exact = ScoreUnder(input, rules);
        EXPECT_EQ(exact.score, exact.raw);
        ASSERT_NE(exact.raw % 50, 0);
        rules.rounding = 50;
        EXPECT_EQ(ScoreUnder(input, rules).score, (exact.raw / 50 + 1) * 50);

        ScoreInput limited = WinOf("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd");
        limited.limit = 480;
        rules.rounding = 100;
        EXPECT_EQ(ScoreUnder(limited, rules).score, 400);
        ScoreInput capped = input;
        capped.limit = 40;
        rules.rounding = 30;
        ASSERT_GT(exact.raw, 30);
        EXPECT_EQ(ScoreUnder(capped, rules).score, 30);
    }

    TEST(RuleSetScoreTest, TheKongsAndTheVisibleCopiesThatDoubleAreThoseOfTheRules) {
        const ScoreInput twoKongs = WinOf("2p 3p 4p 5s 6s 7s Ww Ww", {ConcealedKong(T("9m")), ConcealedKong(T("3s"))});
        RuleSet rules;
        rules.severalKongsCount = 3;
        EXPECT_EQ(CountLines(ScoreUnder(twoKongs, rules), ScoreKind::SeveralKongs), 0);

        ScoreInput twoSeen = twoKongs;
        twoSeen.visibleWinningTileCopies = 2;
        rules.obviousCopies = 2;
        EXPECT_EQ(CountLines(ScoreUnder(twoSeen, rules), ScoreKind::ObviouslyLast), 1);
    }

    TEST(RuleSetScoreTest, AHandIsScoredByTheRulesOfItsSettings) {
        RuleSet rules;
        rules.points.pair = 12;
        FixedWallSpec spec = MakeSampleSpec();
        spec.hands[kSeat2] = "1p 2p 3p 4p 5p 6p 7p 8p 9p Rd Rd Gd Ew";
        HandModel model;
        ASSERT_TRUE(model.Begin(SettingsUnder(rules), MakeFixedWall(spec, false), MakeSeatWinds(kSeat0), Wind::East).has_value());

        // The standing hands of a hand that is not finished are scored too.
        EXPECT_EQ(LinePoints(SettleHand(model).breakdowns[kSeat2], ScoreKind::Pair), 12);
    }

    TEST(RuleSetScoreTest, ALimitHandThatIsOffIsScoredByItsLines) {
        const Vector<LimitCase> cases = LimitCases();
        EXPECT_EQ(cases.size(), LimitHandRules::GetStaticFieldCount()) << "a limit hand of the rules has no case here";
        for (const LimitCase& testCase : cases) {
            EXPECT_EQ(ScoreUnder(testCase.input, RuleSet{}).limitHand, testCase.kind) << Name(testCase.kind);
            RuleSet rules;
            rules.limitHands.*testCase.on = false;

            const ScoreBreakdown off = ScoreUnder(testCase.input, rules);

            EXPECT_FALSE(off.limitHand.has_value()) << Name(testCase.kind);
            EXPECT_EQ(CountLines(off, ScoreKind::Win), 1) << Name(testCase.kind);
            EXPECT_EQ(off.score, RoundedUp(eastl::min(off.raw, kLimit))) << Name(testCase.kind);
        }
    }

    TEST(RuleSetScoreTest, TheLimitHandsAfterOneThatIsOffAreStillFound) {
        const ScoreInput windsOfHonours = WinOf("Ew Ew Ew Sw Sw Sw Ww Ww Ww Nw Nw Nw Rd Rd");
        RuleSet rules;
        ASSERT_EQ(ScoreUnder(windsOfHonours, rules).limitHand, ScoreKind::HonoursOnly);
        rules.limitHands.honoursOnly = false;

        EXPECT_EQ(ScoreUnder(windsOfHonours, rules).limitHand, ScoreKind::BigFourWinds);
    }

    TEST(RuleSetScoreTest, AHandIsPaidByEastsFactorOfItsSettings) {
        constexpr int kFactor = 5;
        HandModel played = ContestedWindow();
        ASSERT_TRUE(played.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(played.GetPhase(), Phase::Finished);
        HandState state = played.Capture();
        state.settings.rules.eastPaymentFactor = kFactor;
        const auto restored = HandModel::Restore(state);
        ASSERT_TRUE(restored.has_value()) << restored.error().c_str();

        const HandSettlement settlement = SettleHand(*restored);

        EXPECT_EQ(settlement.deltas, ClassicSettle(settlement.scores, kSeat2, kSeat0, kFactor));
        EXPECT_NE(settlement.deltas, ClassicSettle(settlement.scores, kSeat2, kSeat0));
    }

    TEST(RuleSetScoreTest, AHandIsPaidByThePaymentOfItsPresetWhichLearnsWhoGaveTheTile) {
        HandModel played = ContestedWindow();
        ASSERT_TRUE(played.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(played.GetPhase(), Phase::Finished);
        HandState state = played.Capture();
        state.settings.rules = ClassicWithTable(R"x(<payment amount="select(pay.payeeWins &amp;&amp; pay.payerGaveWin, pay.payeeScore, 0)" />)x");
        const auto restored = HandModel::Restore(state);
        ASSERT_TRUE(restored.has_value()) << restored.error().c_str();

        const HandSettlement settlement = SettleHand(*restored);

        const int score = settlement.scores[kSeat2];
        ASSERT_GT(score, 0);
        EXPECT_EQ(settlement.deltas, (SeatScores{0, 0, score, -score}));
    }

    TEST(RuleSetScoreTest, EveryNumberHasItsBounds) {
        EXPECT_TRUE(IsPlayable(RuleSet{}));
        const RulesChange outside[] = {
            [](RuleSet& r) { r.points.win = -1; },
            [](RuleSet& r) { r.points.winTileFromWall = kMaxRulePoints + 1; },
            [](RuleSet& r) { r.points.onlyWinningTile = -1; },
            [](RuleSet& r) { r.points.openSimplePung = kMaxRulePoints + 1; },
            [](RuleSet& r) { r.points.pair = -1; },
            [](RuleSet& r) { r.points.bonus = kMaxRulePoints + 1; },
            [](RuleSet& r) { r.points.honourFactor = 0; },
            [](RuleSet& r) { r.points.concealedFactor = kMaxRuleFactor + 1; },
            [](RuleSet& r) { r.points.kongFactor = 0; },
            [](RuleSet& r) { r.doubles.dragonSet = -1; },
            [](RuleSet& r) { r.doubles.callingFirstHand = kMaxRuleDoubles + 1; },
            [](RuleSet& r) { r.play.minimumScore = -1; },
            [](RuleSet& r) { r.play.minimumScore = kMaxLimit + 1; },
            [](RuleSet& r) { r.rounding = 0; },
            [](RuleSet& r) { r.rounding = kMaxScoreRounding + 1; },
            [](RuleSet& r) { r.severalKongsCount = 0; },
            [](RuleSet& r) { r.severalKongsCount = 5; },
            [](RuleSet& r) { r.obviousCopies = 0; },
            [](RuleSet& r) { r.obviousCopies = kCopiesPerTile + 1; },
            [](RuleSet& r) { r.eastPaymentFactor = 0; },
            [](RuleSet& r) { r.eastPaymentFactor = kMaxEastPaymentFactor + 1; },
        };
        for (size_t index = 0; index < std::size(outside); ++index) {
            RuleSet rules;
            outside[index](rules);
            EXPECT_FALSE(IsPlayable(rules)) << "change " << index;
            Match match;
            const MatchStatus started = match.Start(SettingsUnder(rules), 1);
            ASSERT_FALSE(started.has_value()) << "change " << index;
            EXPECT_EQ(started.error(), MatchError::BadSettings) << "change " << index;
        }
    }

    TEST(RuleSetScoreTest, TheLargestRulesScoreInsideAnInt) {
        RuleSet rules;
        rules.points.win = rules.points.winTileFromWall = rules.points.onlyWinningTile = kMaxRulePoints;
        rules.points.openSimplePung = rules.points.pair = rules.points.bonus = kMaxRulePoints;
        rules.points.honourFactor = rules.points.concealedFactor = rules.points.kongFactor = kMaxRuleFactor;
        rules.doubles.fullyConcealed = kMaxRuleDoubles;
        rules.rounding = kMaxScoreRounding;
        ASSERT_TRUE(IsPlayable(rules));

        // Three concealed kongs of honours: not all four, which would be a limit hand.
        ScoreInput input = WinOf("2p 3p 4p 5s 5s", {ConcealedKong(T("Rd")), ConcealedKong(T("Wd")), ConcealedKong(T("Ew"))});
        input.limit = kMaxLimit;
        const ScoreBreakdown breakdown = ScoreUnder(input, rules);

        constexpr int kLargestKong = kMaxRulePoints * kMaxRuleFactor * kMaxRuleFactor * kMaxRuleFactor;
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Kong), 3 * kLargestKong);
        EXPECT_EQ(breakdown.raw, std::numeric_limits<int>::max());
        EXPECT_EQ(breakdown.score, LimitCap(kMaxLimit, kMaxScoreRounding));
    }

    TEST(RuleSetScoreTest, ALogStartWithOtherRulesIsAnotherStart) {
        MatchLogEvent classic;
        MatchLogEvent changed = classic;
        EXPECT_EQ(classic, changed);
        changed.settings.rules.doubles.noPoints = 0;
        EXPECT_FALSE(classic == changed);
    }

}  // namespace BECore::Mahjong::Tests
