#include <BECore/Values/Programs/ProgramCompiler.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/Online/OnlineTable.h>
#include <Mahjong/Table/ScoreText.h>
#include <gtest/gtest.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ScoreTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The facts a score table reads, the scopes its formulas are compiled in, what the scorer makes of their answers, and house rules
/// written as a preset file.
namespace BECore::Mahjong::Tests {

    namespace {

        /// A level a formula may name: one that reads it and what that formula answers over `ScopeFacts`.
        struct LevelProbe {
            const char* level;
            const char* formula;
            int32_t expected;
        };

        constexpr LevelProbe kProbes[] = {
            {"rules", "rules.points.win + rules.rounding", 30},
            {"hand", "hand.winning.rank * 100 + hand.visibleWinningCopies", 502},
            {"lines", "lines.points", 24},
            {"set", "set.first.rank + select(set.concealed && set.kind == Kong, 10, 0)", 19},
            {"tile", "select(tile.dragon && tile.notation == 'Rd', 1, 0)", 1},
            {"reading", "count(reading.sets, s, s.first.rank == 9) + reading.pair.rank", 2},
            {"total", "total.raw", 160},
            {"pay", "pay.payeeScore - pay.payerScore + select(pay.payerGaveWin, 1000, 0)", 1040},
            {"call", "select(call.callingDeclared && call.source == RobbedKong, 7, 0)", 7},
            {"scored", "scored.points * 100 + scored.doubles * 10 + scored.score", 590},
            {"claim", "select(claim.fromPrevious, 3, 0)", 3},
        };

        /// Hand-made facts of every level.
        struct ScopeFacts {
            RuleSet rules;
            ScoreHandFacts hand;
            ScoreLinesFacts lines;
            ScoreSetFacts set;
            ScoreTileFacts tile;
            ScoreReadingFacts reading;
            ScoreTotalFacts total;
            ScorePayFacts pay;
            ScoreCallFacts call;
            ScoreScoredFacts scored;
            ScoreClaimFacts claim;

            ScopeFacts() {
                hand.winning = ScoreTileFactsOf(T("5p"));
                hand.visibleWinningCopies = 2;
                lines.points = 24;
                set.kind = MeldKind::Kong;
                set.concealed = true;
                set.first = ScoreTileFactsOf(T("9m"));
                tile = ScoreTileFactsOf(T("Rd"));
                reading.sets.push_back(set);
                reading.pair = ScoreTileFactsOf(T("1s"));
                total.raw = 160;
                pay.payerScore = 30;
                pay.payeeScore = 70;
                pay.payerGaveWin = true;
                call.callingDeclared = true;
                call.source = WinSource::RobbedKong;
                scored.points = 4;
                scored.doubles = 3;
                scored.score = 160;
                claim.fromPrevious = true;
            }

            [[nodiscard]] Context ContextOf(ScoreScope scope) const {
                switch (scope) {
                    case ScoreScope::Hand:
                        return MakeScoreHandContext(rules, hand, lines);
                    case ScoreScope::Set:
                        return MakeScoreSetContext(rules, hand, lines, set);
                    case ScoreScope::Pair:
                        return MakeScorePairContext(rules, hand, tile);
                    case ScoreScope::Bonus:
                        return MakeScoreBonusContext(rules, hand, lines, tile);
                    case ScoreScope::Shape:
                        return MakeScoreShapeContext(rules, hand, lines, reading);
                    case ScoreScope::Limit:
                        return MakeScoreLimitContext(rules, hand, total);
                    case ScoreScope::Totals:
                        break;
                    case ScoreScope::Payment:
                        return MakeScorePaymentContext(rules, pay);
                    case ScoreScope::MayWin:
                        return MakeScoreMayWinContext(rules, call);
                    case ScoreScope::MinimumAsked:
                        return MakeScoreMinimumAskedContext(rules);
                    case ScoreScope::MinimumMet:
                        return MakeScoreMinimumMetContext(rules, scored);
                    case ScoreScope::Claim:
                        return MakeScoreClaimContext(rules, claim);
                }
                return MakeScoreTotalsContext(rules, total);
            }
        };

        struct ScopeLevels {
            ScoreScope scope;
            std::initializer_list<StringView> levels;
        };

        /// The classic rules with the rows of `changes`, a `<table>` element, over their table.
        RuleSet ChangedRules(StringView changes) {
            RuleSet rules;
            rules.table = TableOf(changes, ShippedClassicTable());
            return rules;
        }

        /// The rules of a preset file over the classic: `rows` of its table, `values` further attributes of its root.
        RuleSet HouseRules(StringView rows, StringView values = "") {
            const auto preset = ParseRulePreset(Format(R"(<rules name="house" base="classic" {}><table>{}</table></rules>)", values, rows), ShippedRulePresets());
            if (!preset) {
                ADD_FAILURE() << preset.error().c_str();
                return {};
            }
            return preset->rules;
        }

        ScoreBreakdown ScoreUnder(const RuleSet& rules, ScoreInput input) {
            input.rules = rules;
            return ScoreSeat(input);
        }

        ScoreInput ThirteenOrphansWin() {
            return MakeWinnerInput("1p 9p 1s 9s 1m 9m Ew Sw Ww Nw Rd Wd Gd Gd", "Gd");
        }

        /// A self-drawn win by four pungs.
        ScoreInput OnlyPungsWin() {
            return MakeWinnerInput("2p 2p 2p 5s 5s 5s 7m 7m 7m 4s 4s", "4s", WinSource::SelfDraw, {OpenPung(T("9m"))});
        }

        /// The lines the end screen shows for a hand won by seat 0 with this breakdown.
        Vector<String> ShownLines(const ScoreBreakdown& breakdown) {
            HandSettlement settlement;
            settlement.kind = ResultKind::Win;
            settlement.winner = 0;
            settlement.breakdowns[0] = breakdown;
            HandResult result;
            result.kind = ResultKind::Win;
            result.winner = 0;
            return FormatScoreTable(ShippedWords(), settlement, result, SeatScores{}, kDefaultSeatSetup).lines;
        }

        /// A self-drawn win of two chows, two pungs and a pair under the changed table, with a limit that is no multiple of the rounding.
        ScoreInput ChangedWin(StringView changes) {
            ScoreInput input = MakeWinnerInput("1p 2p 3p 7m 8m 9m Ew Ew", "1p", WinSource::SelfDraw, {OpenPung(T("Rd")), OpenPung(T("5s"))});
            input.limit = kLowerLimit + kScoreRounding / 2;
            input.rules = ChangedRules(changes);
            return input;
        }

    }  // namespace

    TEST(ScoreTableTest, EveryScopeReadsItsOwnLevelsAndRefusesTheOthers) {
        const ScopeLevels scopes[] = {
            {ScoreScope::Hand, {"rules", "hand", "lines"}},
            {ScoreScope::Set, {"rules", "hand", "lines", "set"}},
            {ScoreScope::Pair, {"rules", "hand", "tile"}},
            {ScoreScope::Bonus, {"rules", "hand", "lines", "tile"}},
            {ScoreScope::Shape, {"rules", "hand", "lines", "reading"}},
            {ScoreScope::Limit, {"rules", "hand", "total"}},
            {ScoreScope::Totals, {"rules", "total"}},
            {ScoreScope::Payment, {"rules", "pay"}},
            {ScoreScope::MayWin, {"rules", "call"}},
            {ScoreScope::MinimumAsked, {"rules"}},
            {ScoreScope::MinimumMet, {"rules", "scored"}},
            {ScoreScope::Claim, {"rules", "claim"}},
        };
        ASSERT_EQ(std::size(scopes), EnumUtils<ScoreScope>::Count());
        const ScopeFacts facts;
        for (const ScopeLevels& expected : scopes) {
            const Context context = facts.ContextOf(expected.scope);
            for (const LevelProbe& probe : kProbes) {
                SCOPED_TRACE(Format("{} reads {}", expected.scope, probe.level).c_str());
                const auto compiled = CompileValue<int32_t>(probe.formula, ScoreScopeDecl(expected.scope));
                if (eastl::find(expected.levels.begin(), expected.levels.end(), StringView(probe.level)) == expected.levels.end()) {
                    ASSERT_FALSE(compiled.has_value());
                    EXPECT_NE(compiled.error().message.find("unknown level"), String::npos) << compiled.error().message.c_str();
                } else {
                    ASSERT_TRUE(compiled.has_value()) << compiled.error().message.c_str();
                    EXPECT_EQ(compiled->Evaluate(context), probe.expected);
                }
            }
        }
    }

    TEST(ScoreTableTest, EveryTileHasTheFactsOfItsKind) {
        const auto isOneOf = [](Tile tile, const char* notations) {
            const Vector<Tile> tiles = ParseTiles(notations).value();
            return eastl::find(tiles.begin(), tiles.end(), tile) != tiles.end();
        };
        for (uint8_t id = 0; id < kTileIdCount; ++id) {
            const Tile tile{id};
            const ScoreTileFacts& facts = ScoreTileFactsOf(tile);
            const StringView notation = ToString(tile);
            SCOPED_TRACE(String(notation).c_str());
            const bool suited = notation.back() == 'p' || notation.back() == 's' || notation.back() == 'm';
            const bool terminal = isOneOf(tile, "1p 9p 1s 9s 1m 9m");
            const bool wind = notation.back() == 'w';
            const bool dragon = notation.back() == 'd';
            const bool bonus = notation.front() == 'F' || notation.front() == 'T';
            EXPECT_TRUE(facts.valid);
            EXPECT_EQ(facts.notation.ToStringView(), notation);
            EXPECT_EQ(facts.suited, suited);
            EXPECT_EQ(facts.suit, notation.back() == 'p' ? TileSuit::Dots : notation.back() == 's' ? TileSuit::Bamboo : notation.back() == 'm' ? TileSuit::Characters : TileSuit::None);
            EXPECT_EQ(facts.rank, suited ? notation.front() - '0' : 0);
            EXPECT_EQ(facts.terminal, terminal);
            EXPECT_EQ(facts.simple, suited && !terminal);
            EXPECT_EQ(facts.wind, wind);
            EXPECT_EQ(facts.dragon, dragon);
            EXPECT_EQ(facts.honour, wind || dragon);
            EXPECT_EQ(facts.green, isOneOf(tile, "2s 3s 4s 6s 8s Gd"));
            EXPECT_EQ(facts.bonusNumber, bonus ? notation.back() - '1' : -1);
        }
    }

    TEST(ScoreTableTest, ThePointsAndDoublesOfALineAreHeldToTheirBounds) {
        const ScoreBreakdown breakdown = ScoreSeat(ChangedWin(R"(<table><winner>
            <line kind="Win" points="2147483647" doubles="-2147483647" />
            <line kind="WinTileFromWall" points="-5" doubles="2147483647" />
            <line kind="OnlyWinningTile" when="true" points="-1" doubles="-1" />
        </winner></table>)"));
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::Win), kMaxLinePoints);
        EXPECT_EQ(LineDoubles(breakdown, ScoreKind::Win), 0);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::WinTileFromWall), 0);
        EXPECT_EQ(LineDoubles(breakdown, ScoreKind::WinTileFromWall), kMaxRuleDoubles);
        EXPECT_EQ(CountLines(breakdown, ScoreKind::OnlyWinningTile), 0) << "worth nothing once held to the bounds";
        EXPECT_EQ(breakdown.raw, std::numeric_limits<int>::max());
        EXPECT_EQ(breakdown.score, kLowerLimit);
    }

    TEST(ScoreTableTest, TheTotalsAreHeldToWhatAScoreMayBe) {
        struct TotalsCase {
            const char* totals;
            int score;
        };
        constexpr TotalsCase kCases[] = {
            {R"x(raw="-5" score="select(total.raw == 0, 20, 40)")x", 20},
            {R"(cap="2147483647" score="total.cap - 100")", kLowerLimit - 100},
            {R"(cap="57" score="total.cap")", 50},
            {R"x(cap="-7" score="select(total.cap == 0, 20, 40)")x", 20},
            {R"(score="2147483647")", kLowerLimit},
            {R"(score="37")", 30},
            {R"(score="-100")", 0},
        };
        for (const TotalsCase& testCase : kCases) {
            SCOPED_TRACE(testCase.totals);
            const ScoreInput input = ChangedWin(Format("<table><totals {} /></table>", testCase.totals));
            const ScoreBreakdown breakdown = ScoreSeat(input);
            EXPECT_GE(breakdown.raw, 0);
            EXPECT_EQ(breakdown.score, testCase.score);
            EXPECT_EQ(TotalsOf(breakdown.points, breakdown.doubles, input.limit, input.rules).score, testCase.score);
        }
    }

    TEST(ScoreTableTest, TheNumberOfALimitRowIsHeldToWhatAScoreMayBe) {
        struct LimitCase {
            const char* score;
            const char* cap;
            int expected;
        };
        constexpr LimitCase kCases[] = {
            {"2147483647", "total.limit", kLowerLimit}, {"47", "total.limit", 40}, {"-1", "total.limit", 0}, {"total.cap", "87", 80}, {"total.cap", "2147483647", kLowerLimit},
        };
        for (const LimitCase& testCase : kCases) {
            SCOPED_TRACE(Format("score {}, cap {}", testCase.score, testCase.cap).c_str());
            const ScoreBreakdown breakdown = ScoreSeat(
                ChangedWin(Format(R"(<table><limits><limit kind="Win" when="true" score="{}" before="SevenPairsHonours" /></limits><totals cap="{}" /></table>)", testCase.score, testCase.cap)));
            ASSERT_EQ(breakdown.lines.size(), 1u) << "a limit hand's line is written whatever it scores";
            EXPECT_EQ(breakdown.limitHand, ScoreKind::Win);
            EXPECT_EQ(breakdown.raw, testCase.expected);
            EXPECT_EQ(breakdown.score, testCase.expected);
        }
    }

    TEST(ScoreTableTest, AScoreHoldsNoMoreLinesThanTheRoomsViewTakes) {
        String rows;
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            AppendFormat(rows, R"(<line kind="{}" when="true" doubles="1" />)", EnumUtils<ScoreKind>::ToString(kind));
        }
        const ScoreBreakdown breakdown = ScoreSeat(ChangedWin(Format("<table><setDoubles>{}</setDoubles></table>", rows)));
        ASSERT_EQ(breakdown.lines.size(), static_cast<size_t>(kViewMaxScoreLines));
        int points = 0;
        int doubles = 0;
        for (const ScoreLine& line : breakdown.lines) {
            points += line.points;
            doubles += line.doubles;
        }
        EXPECT_EQ(breakdown.points, points) << "a line that is not written is not counted";
        EXPECT_EQ(breakdown.doubles, doubles);
    }

    TEST(ScoreTableTest, ARowReadsThePointsOfTheLinesBeforeIt) {
        const ScoreBreakdown breakdown = ScoreSeat(ChangedWin(R"(<table><suits>
            <line kind="FourKongs" points="lines.points" />
            <line kind="AllGreen" points="lines.points" />
        </suits></table>)"));
        const int before = LinePoints(breakdown, ScoreKind::FourKongs);
        EXPECT_GT(before, 0);
        EXPECT_EQ(LinePoints(breakdown, ScoreKind::AllGreen), 2 * before);
        EXPECT_EQ(breakdown.points, 4 * before);
    }

    TEST(ScoreTableTest, ThePairOfAStandingHandIsTheOneThePairRowsGiveTheMost) {
        struct PairCase {
            const char* rows;
            const char* pair;
            int points;
        };
        constexpr PairCase kCases[] = {
            {R"(<line kind="Pair" points="tile.rank" />)", "9s", 9},
            {R"(<line kind="Pair" points="1" />)", "1p", 1},
            {R"(<line kind="Pair" points="0" doubles="3" />)", nullptr, 0},
            {R"(<line kind="Pair" when="tile.suit == Bamboo" points="1" />)", "9s", 1},
            // 5 against 4 and 2: the rows are added up
            {R"x(<line kind="Pair" points="select(tile.notation == '1p', 5, 4)" /><line kind="AllGreen" tile="tile" when="tile.green || tile.notation == '9s'" points="2" />)x", "9s", 6},
        };
        for (const PairCase& testCase : kCases) {
            SCOPED_TRACE(testCase.rows);
            ScoreInput input = MakeInput("1p 1p 9s 9s 1m 2m 3m");
            input.rules = ChangedRules(Format("<table><pair>{}</pair></table>", testCase.rows));
            const ScoreBreakdown breakdown = ScoreSeat(input);
            EXPECT_EQ(breakdown.points, testCase.points);
            for (const ScoreLine& line : breakdown.lines) {
                EXPECT_EQ(line.tile, testCase.pair != nullptr ? T(testCase.pair) : Tile{});
            }
            EXPECT_EQ(breakdown.lines.empty(), testCase.pair == nullptr);
        }
    }

    TEST(ScoreTableTest, AHouseLimitHandScoresItsOwnNumberUnderTheLimit) {
        const RuleSet rules = HouseRules(R"x(<limits><limit kind="ThirteenOrphans" score="min(300, total.cap)" /></limits>)x");
        for (const auto& [limit, score] : {Pair<int, int>{kLimit, 300}, Pair<int, int>{200, 200}}) {
            ScoreInput input = ThirteenOrphansWin();
            input.limit = limit;
            const ScoreBreakdown breakdown = ScoreUnder(rules, input);
            EXPECT_EQ(breakdown.limitHand, ScoreKind::ThirteenOrphans) << limit;
            EXPECT_EQ(breakdown.score, score) << limit;
            EXPECT_EQ(ShownLines(breakdown), Vector<String>{String("Limit: Thirteen orphans")}) << limit;
        }
    }

    TEST(ScoreTableTest, AHouseRuleCountsASpecialHandAsDoublesAndItsLineReadsSo) {
        const RuleSet rules = HouseRules(R"(<limits><limit kind="ThirteenOrphans" off="true" /></limits>
            <circumstances><line kind="ThirteenOrphans" when="hand.thirteenOrphans" doubles="3" /></circumstances>)");
        const ScoreBreakdown breakdown = ScoreUnder(rules, ThirteenOrphansWin());
        EXPECT_FALSE(breakdown.limitHand.has_value());
        EXPECT_EQ(LineDoubles(breakdown, ScoreKind::ThirteenOrphans), 3);
        EXPECT_EQ(breakdown.score, RoundedUp(breakdown.points << breakdown.doubles));
        const Vector<String> lines = ShownLines(breakdown);
        EXPECT_EQ(eastl::count(lines.begin(), lines.end(), String("Thirteen orphans: x8")), 1);
    }

    TEST(ScoreTableTest, AHouseRuleRemovesAPattern) {
        const ScoreBreakdown classic = ScoreSeat(OnlyPungsWin());
        const ScoreBreakdown house = ScoreUnder(HouseRules(R"(<shape><line kind="OnlyPungs" off="true" /></shape>)"), OnlyPungsWin());
        ASSERT_EQ(CountLines(classic, ScoreKind::OnlyPungs), 1);
        EXPECT_EQ(CountLines(house, ScoreKind::OnlyPungs), 0);
        EXPECT_EQ(house.lines.size(), classic.lines.size() - 1);
        EXPECT_EQ(house.doubles, classic.doubles - LineDoubles(classic, ScoreKind::OnlyPungs));
    }

    TEST(ScoreTableTest, AHouseRowStandsBeforeTheRowItNames) {
        const ScoreBreakdown breakdown = ScoreUnder(HouseRules(R"(<winner><line kind="AllGreen" points="6" before="WinTileFromWall" /></winner>)"), OnlyPungsWin());
        ASSERT_GE(breakdown.lines.size(), 3u);
        EXPECT_EQ(breakdown.lines[0].kind, ScoreKind::Win);
        EXPECT_EQ(breakdown.lines[1].kind, ScoreKind::AllGreen);
        EXPECT_EQ(breakdown.lines[1].points, 6);
        EXPECT_EQ(breakdown.lines[2].kind, ScoreKind::WinTileFromWall);
    }

    TEST(ScoreTableTest, AHouseRuleChangesTheFinalFormula) {
        // Every double adds a number of points instead of doubling them.
        const RuleSet rules = HouseRules(R"x(<totals raw="total.points + total.doubles * 7" score="min(total.raw, total.cap)" />)x");
        const ScoreBreakdown breakdown = ScoreUnder(rules, OnlyPungsWin());
        ASSERT_GT(breakdown.doubles, 0);
        EXPECT_EQ(breakdown.raw, breakdown.points + breakdown.doubles * 7);
        EXPECT_EQ(breakdown.score, RoundDownTo(std::min(breakdown.raw, kLimit), kScoreRounding)) << "a score is held to the rounding whatever the formula answers";
    }

    TEST(ScoreTableTest, ARowOfAHouseRuleReadsAValueOfItsPreset) {
        constexpr const char* kRow = R"(<winner><line kind="AllGreen" when="rules.obviousCopies == 2" points="rules.points.bonus" /></winner>)";
        const ScoreBreakdown asked = ScoreUnder(HouseRules(kRow, R"(obviousCopies="2")"), OnlyPungsWin());
        EXPECT_EQ(LinePoints(asked, ScoreKind::AllGreen), kBonusTile);
        EXPECT_EQ(CountLines(ScoreUnder(HouseRules(kRow), OnlyPungsWin()), ScoreKind::AllGreen), 0);
    }

    TEST(ScoreTableTest, NoTileHasNoNotationAndNoFlag) {
        const ScoreTileFacts& none = ScoreTileFactsOf(Tile{});
        EXPECT_FALSE(none.valid);
        EXPECT_TRUE(none.notation.Empty());
        EXPECT_EQ(none.suit, TileSuit::None);
        EXPECT_EQ(none.rank, 0);
        EXPECT_FALSE(none.suited || none.simple || none.terminal || none.honour || none.wind || none.dragon || none.green);
        EXPECT_EQ(none.bonusNumber, -1);
    }

}  // namespace BECore::Mahjong::Tests
