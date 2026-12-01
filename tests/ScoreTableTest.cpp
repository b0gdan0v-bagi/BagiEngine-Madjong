#include <BECore/Values/Programs/ProgramCompiler.h>
#include <Mahjong/Game/ScoreTable.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>

/// The facts a score table reads and the scopes its formulas are compiled in.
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
                }
                return MakeScoreTotalsContext(rules, total);
            }
        };

        struct ScopeLevels {
            ScoreScope scope;
            std::initializer_list<StringView> levels;
        };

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
