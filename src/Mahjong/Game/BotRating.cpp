#include "BotRating.h"

#include <Mahjong/Game/BotFacts.h>
#include <Mahjong/Game/ComputerTurn.h>

namespace BECore::Mahjong {

    namespace {

        /// A candidate that no key has beaten yet, with the facts computed for it so far.
        struct Contender {
            Tile tile;
            BotCandidateFacts candidate;
            Optional<BotAcceptanceFacts> accept;
            Optional<BotWaitFacts> wait;
        };

        using Contenders = FixedVector<Contender, kKindCount>;

        /// Leaves in `left` the contenders of the highest value of `key`, in their order.
        void KeepHighest(const Value<int32_t>& key, const TableView& view, const BotFactsDecl& facts, Context& context, Contenders& left) {
            const LevelMask reads = key.Reads();
            int32_t highest = 0;
            size_t kept = 0;
            for (size_t i = 0; i < left.size(); ++i) {
                Contender& contender = left[i];
                context.Set(facts.candidate, contender.candidate);
                // A level the key does not read may keep the object of another contender: nothing looks at it.
                if ((reads & LevelBit(facts.accept)) != 0) {
                    if (!contender.accept.has_value()) {
                        contender.accept = MakeBotAcceptanceFacts(view, contender.tile);
                    }
                    context.Set(facts.accept, *contender.accept);
                }
                if ((reads & LevelBit(facts.wait)) != 0) {
                    if (!contender.wait.has_value()) {
                        contender.wait = MakeBotWaitFacts(view, contender.tile);
                    }
                    context.Set(facts.wait, *contender.wait);
                }
                const int32_t value = key.Evaluate(context);
                if (i == 0 || value > highest) {
                    highest = value;
                    kept = 0;
                }
                if (value == highest) {
                    if (kept != i) {
                        left[kept] = contender;
                    }
                    ++kept;
                }
            }
            left.erase(left.begin() + kept, left.end());
        }

    }  // namespace

    Tile PickByOrder(const BotOrder& order, const TableView& view, const BotCandidates& candidates, MahjongRng& rng) {
        if (candidates.empty()) {
            return {};
        }
        const BotFactsDecl& facts = GetBotFactsDecl();
        const BotTableFacts table = MakeBotTableFacts(view);
        Context context(facts.declaration);
        context.Set(facts.table, table);
        context.Set(facts.rules, view.rules);

        const ShantenHand hand(CountTiles(view.own.concealed), MeldCountOf(view));
        const ValueTiles values = ValueTilesOf(view);
        Contenders left;
        for (const BotCandidate& candidate : candidates) {
            Contender& contender = left.push_back();
            contender.tile = candidate.tile;
            contender.candidate = MakeBotCandidateFacts(view, candidate.tile, hand.ShantenWithout(candidate.tile.Id()), candidate.danger, values);
            if (candidate.waitCopies.has_value()) {
                contender.wait.emplace().copies = *candidate.waitCopies;
            }
        }
        for (const Value<int32_t>& key : order) {
            if (left.size() == 1) {
                break;
            }
            KeepHighest(key, view, facts, context, left);
        }
        return PickOne(left, rng).tile;
    }

}  // namespace BECore::Mahjong
