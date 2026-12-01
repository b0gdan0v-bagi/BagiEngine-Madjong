#include "ScoreFacts.h"

#include <Generated/ScoreFacts.gen.hpp>

namespace BECore::Mahjong {

    namespace {

        // The names a formula reads the levels by.
        constexpr StringView kRulesLevel = "rules";
        constexpr StringView kHandLevel = "hand";
        constexpr StringView kLinesLevel = "lines";
        constexpr StringView kSetLevel = "set";
        constexpr StringView kTileLevel = "tile";
        constexpr StringView kReadingLevel = "reading";
        constexpr StringView kTotalLevel = "total";
        constexpr StringView kPayLevel = "pay";
        constexpr StringView kCallLevel = "call";
        constexpr StringView kScoredLevel = "scored";
        constexpr StringView kClaimLevel = "claim";

        template <typename TFacts>
        void AddLevel(ContextDecl& declaration, StringView name) {
            [[maybe_unused]] const auto added = declaration.Add<TFacts>(name);
            ASSERT(added.has_value(), "a level of the score facts is refused");
        }

        void AddHandAndLines(ContextDecl& declaration) {
            AddLevel<ScoreHandFacts>(declaration, kHandLevel);
            AddLevel<ScoreLinesFacts>(declaration, kLinesLevel);
        }

        /// The order of the levels is the order of the objects of the scope's `MakeScore...Context`.
        ContextDecl MakeScopeDecl(ScoreScope scope) {
            ContextDecl declaration;
            AddLevel<RuleSet>(declaration, kRulesLevel);
            switch (scope) {
                case ScoreScope::Hand:
                    AddHandAndLines(declaration);
                    break;
                case ScoreScope::Set:
                    AddHandAndLines(declaration);
                    AddLevel<ScoreSetFacts>(declaration, kSetLevel);
                    break;
                case ScoreScope::Pair:
                    AddLevel<ScoreHandFacts>(declaration, kHandLevel);
                    AddLevel<ScoreTileFacts>(declaration, kTileLevel);
                    break;
                case ScoreScope::Bonus:
                    AddHandAndLines(declaration);
                    AddLevel<ScoreTileFacts>(declaration, kTileLevel);
                    break;
                case ScoreScope::Shape:
                    AddHandAndLines(declaration);
                    AddLevel<ScoreReadingFacts>(declaration, kReadingLevel);
                    break;
                case ScoreScope::Limit:
                    AddLevel<ScoreHandFacts>(declaration, kHandLevel);
                    AddLevel<ScoreTotalFacts>(declaration, kTotalLevel);
                    break;
                case ScoreScope::Totals:
                    AddLevel<ScoreTotalFacts>(declaration, kTotalLevel);
                    break;
                case ScoreScope::Payment:
                    AddLevel<ScorePayFacts>(declaration, kPayLevel);
                    break;
                case ScoreScope::MayWin:
                    AddLevel<ScoreCallFacts>(declaration, kCallLevel);
                    break;
                case ScoreScope::MinimumAsked:
                    break;
                case ScoreScope::MinimumMet:
                    AddLevel<ScoreScoredFacts>(declaration, kScoredLevel);
                    break;
                case ScoreScope::Claim:
                    AddLevel<ScoreClaimFacts>(declaration, kClaimLevel);
                    break;
            }
            return declaration;
        }

        template <typename... TLevels>
        Context MakeContext(ScoreScope scope, const TLevels&... objects) {
            Context context(ScoreScopeDecl(scope));
            LevelIndex level = 0;
            (context.Set(level++, objects), ...);
            return context;
        }

        ScoreTileFacts MakeTileFacts(Tile tile) {
            static_assert(kFlowerCount == kSeasonCount && kFlowerCount == kWindCount, "a bonus tile is numbered like a wind");
            ScoreTileFacts facts;
            facts.valid = true;
            facts.tile = tile;
            facts.notation = PoolString::Intern(ToString(tile));
            facts.suit = tile.Suit();
            facts.rank = tile.Rank();
            facts.suited = tile.IsSuit();
            facts.simple = tile.IsSimple();
            facts.terminal = tile.IsTerminal();
            facts.honour = tile.IsHonour();
            facts.wind = tile.IsWind();
            facts.dragon = tile.IsDragon();
            facts.green = tile.IsGreen();
            if (tile.IsBonus()) {
                facts.bonusNumber = tile.Id() < kFirstSeasonId ? tile.Id() - kFirstFlowerId : tile.Id() - kFirstSeasonId;
            }
            return facts;
        }

        /// Every tile by its id, then "no tile".
        using TileFactsTable = Array<ScoreTileFacts, kTileIdCount + 1>;

        TileFactsTable MakeTileFactsTable() {
            TileFactsTable table;
            for (uint8_t id = 0; id < kTileIdCount; ++id) {
                table[id] = MakeTileFacts(Tile{id});
            }
            return table;
        }

    }  // namespace

    const ContextDecl& ScoreScopeDecl(ScoreScope scope) {
        static const auto declarations = [] {
            Array<ContextDecl, EnumUtils<ScoreScope>::Count()> made;
            for (const ScoreScope each : EnumUtils<ScoreScope>::Values()) {
                made[static_cast<size_t>(each)] = MakeScopeDecl(each);
            }
            return made;
        }();
        return declarations[static_cast<size_t>(scope)];
    }

    Context MakeScoreHandContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines) {
        return MakeContext(ScoreScope::Hand, rules, hand, lines);
    }

    Context MakeScoreSetContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines, const ScoreSetFacts& set) {
        return MakeContext(ScoreScope::Set, rules, hand, lines, set);
    }

    Context MakeScorePairContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreTileFacts& tile) {
        return MakeContext(ScoreScope::Pair, rules, hand, tile);
    }

    Context MakeScoreBonusContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines, const ScoreTileFacts& tile) {
        return MakeContext(ScoreScope::Bonus, rules, hand, lines, tile);
    }

    Context MakeScoreShapeContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreLinesFacts& lines, const ScoreReadingFacts& reading) {
        return MakeContext(ScoreScope::Shape, rules, hand, lines, reading);
    }

    Context MakeScoreLimitContext(const RuleSet& rules, const ScoreHandFacts& hand, const ScoreTotalFacts& total) {
        return MakeContext(ScoreScope::Limit, rules, hand, total);
    }

    Context MakeScoreTotalsContext(const RuleSet& rules, const ScoreTotalFacts& total) {
        return MakeContext(ScoreScope::Totals, rules, total);
    }

    Context MakeScorePaymentContext(const RuleSet& rules, const ScorePayFacts& pay) {
        return MakeContext(ScoreScope::Payment, rules, pay);
    }

    Context MakeScoreMayWinContext(const RuleSet& rules, const ScoreCallFacts& call) {
        return MakeContext(ScoreScope::MayWin, rules, call);
    }

    Context MakeScoreMinimumAskedContext(const RuleSet& rules) {
        return MakeContext(ScoreScope::MinimumAsked, rules);
    }

    Context MakeScoreMinimumMetContext(const RuleSet& rules, const ScoreScoredFacts& scored) {
        return MakeContext(ScoreScope::MinimumMet, rules, scored);
    }

    Context MakeScoreClaimContext(const RuleSet& rules, const ScoreClaimFacts& claim) {
        return MakeContext(ScoreScope::Claim, rules, claim);
    }

    const ScoreTileFacts& ScoreTileFactsOf(Tile tile) {
        static const TileFactsTable table = MakeTileFactsTable();
        return table[tile.IsValid() ? tile.Id() : kTileIdCount];
    }

    void SetScoreHandWinds(ScoreHandFacts& hand, Wind seatWind, Wind roundWind) {
        hand.seatWindNumber = static_cast<int32_t>(seatWind);
        hand.roundWindNumber = static_cast<int32_t>(roundWind);
        hand.seatWindTile = ScoreTileFactsOf(Tile::FromWind(hand.seatWindNumber)).notation;
        hand.roundWindTile = ScoreTileFactsOf(Tile::FromWind(hand.roundWindNumber)).notation;
    }

}  // namespace BECore::Mahjong
