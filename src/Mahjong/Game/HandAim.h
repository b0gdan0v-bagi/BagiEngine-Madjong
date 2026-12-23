#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Shanten.h>

namespace BECore::Mahjong {

    /// Whether the seat of `view` playing by `profile` plays for a yaku (`docs/bot-riichi.md`): the knob is on and the rules both
    /// lock a declared hand and ask a minimum of a win.
    [[nodiscard]] bool PlaysForYaku(const TableView& view, const LevelProfile& profile) noexcept;

    /**
     * @brief What a computer player measures a hand towards: how far it is, and the kinds that bring it nearer.
     *
     * The default aim is four sets and a pair, `Shanten` and `FixedImprovingTiles` exactly. The aim of a seat that plays for a yaku
     * (`PlaysForYaku`) also looks, in a hand with no meld (a concealed kong is one), at seven pairs and thirteen orphans where the
     * rules let them win: the distance is the least of the shapes, the improving kinds are those of every shape that has the least.
     *
     * A small value made once for a decision from the view. No heap allocation.
     */
    class HandAim {
    public:
        constexpr HandAim() = default;

        /// The aim of the seat of `view` playing by `profile`.
        HandAim(const TableView& view, const LevelProfile& profile) noexcept;

        [[nodiscard]] bool PlaysForYaku() const noexcept {
            return _yaku;
        }

        /// The distance of the concealed tiles `counts` with `meldCount` melds, counted as `Shanten` counts.
        [[nodiscard]] int Distance(const TileCounts& counts, int meldCount) const;

        /// `Distance` of `counts` less one tile of `id`, for a loop over the discards: `held` is the `ShantenHand` of `counts`, which
        /// the default aim asks. `counts` is left as it was.
        [[nodiscard]] int DistanceWithout(const ShantenHand& held, TileCounts& counts, int meldCount, uint8_t id) const;

        /// The kinds whose addition lowers `Distance`, in the order of the tile ids; empty for a complete hand. As with
        /// `FixedImprovingTiles`, the copies the seat cannot get are the caller's to subtract.
        [[nodiscard]] FixedVector<Tile, kKindCount> Improving(const TileCounts& counts, int meldCount) const;

    private:
        bool _yaku = false;
        /// The shapes with no sets that the rules let a hand with no meld win by.
        bool _sevenPairs = false;
        bool _thirteenOrphans = false;
    };

}  // namespace BECore::Mahjong
