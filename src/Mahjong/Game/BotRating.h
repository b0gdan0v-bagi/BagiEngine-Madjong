#pragma once

#include <BECore/Values/Value.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/MahjongRng.h>

namespace BECore::Mahjong {

    /// The most keys of an order.
    inline constexpr size_t kBotOrderKeyMax = 8;

    /// An order of discards as data: the keys are compared in turn and the higher value is the better discard. Every key is compiled
    /// against `GetBotFactsDecl().declaration` (`BotFacts.h`): a key of another declaration would read the wrong objects.
    using BotOrder = FixedVector<Value<int32_t>, kBotOrderKeyMax>;

    /// The orders a `LevelProfile` may play by instead of the C++ ones. An order with no key leaves the C++ one.
    struct BotRating {
        /// Step 5 of the own turn, over every kind held.
        BotOrder discard;
        /// Steps 2 and 4 of the own turn, over the listed discards that leave a waiting hand.
        BotOrder wait;
    };

    /// A discard `PickByOrder` chooses among: a kind the seat holds.
    struct BotCandidate {
        Tile tile;
        /// What a key reads as `candidate.danger`.
        int danger = 0;
        /// What a key reads as `wait.copies`, where the caller has counted it already; else it is counted when a key asks.
        Optional<int> waitCopies;
    };

    /// At most one discard per kind.
    using BotCandidates = FixedVector<BotCandidate, kKindCount>;

    /**
     * @brief The tile of the best candidate by `order`; an invalid tile, with nothing drawn, for no candidate.
     *
     * The keys are applied one after the other, each to the candidates the ones before left equal, until one candidate is left or the
     * keys end. The facts behind `accept` and `wait` are computed only for a candidate that a key reading them gets to. Candidates
     * equal in every key go to `rng` in the order given; a number is drawn exactly when more than one is left. Allocates nothing
     * but what the rules' own functions do.
     */
    [[nodiscard]] Tile PickByOrder(const BotOrder& order, const TableView& view, const BotCandidates& candidates, MahjongRng& rng);

}  // namespace BECore::Mahjong
