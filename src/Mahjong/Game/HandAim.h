#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Shanten.h>

namespace BECore::Mahjong {

    /// The distance of an open hand that no route leads to a yaku from: above the distance of any hand.
    inline constexpr int kNoRouteDistance = kWinningHandTiles;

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
     * A hand with an open meld cannot declare, so it is measured by the **routes to a yaku** its melds leave: a set of a value tile,
     * simples alone, one suit with honours (`docs/bot-riichi.md`). The distance is the least of the routes (`kNoRouteDistance` with
     * none), the improving kinds are those of every route that has the least.
     *
     * A small value made once for a decision from the view (its melds and the copies it cannot see). No heap allocation.
     */
    class HandAim {
    public:
        constexpr HandAim() = default;

        /// The aim of the seat of `view` playing by `profile`.
        HandAim(const TableView& view, const LevelProfile& profile) noexcept;

        [[nodiscard]] bool PlaysForYaku() const noexcept {
            return _yaku;
        }

        /// The aim once the seat has laid `meld` too: a claim, or a concealed kong. The hands it is then asked about are those left,
        /// with a meld more.
        [[nodiscard]] HandAim With(const Meld& meld) const noexcept;

        /// The distance of the concealed tiles `counts` with `meldCount` melds, counted as `Shanten` counts.
        [[nodiscard]] int Distance(const TileCounts& counts, int meldCount) const;

        /// `Distance` of `counts` less one tile of `id`, for a loop over the discards: `held` is the `ShantenHand` of `counts`, which
        /// the default aim asks. `counts` is left as it was.
        [[nodiscard]] int DistanceWithout(const ShantenHand& held, TileCounts& counts, int meldCount, uint8_t id) const;

        /// The kinds whose addition lowers `Distance`, in the order of the tile ids; empty for a complete hand. As with
        /// `FixedImprovingTiles`, the copies the seat cannot get are the caller's to subtract.
        [[nodiscard]] FixedVector<Tile, kKindCount> Improving(const TileCounts& counts, int meldCount) const;

    private:
        /// Takes `meld` into what the melds leave of the routes.
        void Lay(const Meld& meld) noexcept;

        /// Calls `visit` with each route the melds of an open hand leave the concealed tiles `counts`.
        template <typename TVisit>
        void VisitRoutes(const TileCounts& counts, int meldCount, TVisit&& visit) const;

        bool _yaku = false;
        /// The shapes with no sets that the rules let a hand with no meld win by.
        bool _sevenPairs = false;
        bool _thirteenOrphans = false;
        /// Whether some meld was claimed; the members below are what the melds, open and concealed, leave of the routes.
        bool _open = false;
        bool _valueMeld = false;
        bool _simpleMelds = true;
        /// One bit per suit that a meld is of (`TileSuit` less one).
        uint8_t _meldSuits = 0;
        /// The value tiles of the seat, and those of them with a copy it cannot see.
        ValueTiles _values;
        ValueTiles _unseenValues;
    };

}  // namespace BECore::Mahjong
