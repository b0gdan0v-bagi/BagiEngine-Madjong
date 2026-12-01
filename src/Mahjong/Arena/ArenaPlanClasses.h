#pragma once

#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/RuleSet.h>

namespace BECore::Mahjong::Arena {

    /*
     * The hand classes of the study of the whole-hand plans (`docs/bot-search.md`, "Whole-hand plans: the study"). The features,
     * the bins and their names were fixed before any run: a change of one after a run makes it a different study.
     */

    /// What the classes read of one seat's hand. The tile counts are those of the concealed tiles and the melds together; bonus
    /// tiles are not read.
    struct PlanHandFeatures {
        /// The tiles of the suit the hand holds most of.
        int longestSuit = 0;
        /// The honour tiles.
        int honours = 0;
        /// The concealed kinds held twice or more, plus the pung and kong melds.
        int pairs = 0;
        /// The concealed kinds held three times or more, plus the pung and kong melds.
        int triplets = 0;
        /// Whether a kind counted in `pairs` is a value tile of the seat (`IsValueTile`).
        bool valuePair = false;
        /// `Shanten` of the concealed tiles with the melds.
        int shanten = 0;

        bool operator==(const PlanHandFeatures&) const = default;
    };

    [[nodiscard]] PlanHandFeatures ClassifyPlanHand(const PlayerHand& hand, Wind seatWind, Wind roundWind, const RuleSet& rules);

    /// One way of cutting the hands into classes: every hand is in exactly one class of it.
    struct PlanClassTable {
        StringView name;
        /// The names of the classes, in the order they are printed.
        Span<const StringView> classes;
        /// The class of a hand, an index into `classes`.
        size_t (*classOf)(const PlanHandFeatures& features) noexcept = nullptr;
    };

    /// Every table of the study, in the order they are printed.
    [[nodiscard]] Span<const PlanClassTable> PlanClassTables() noexcept;

}  // namespace BECore::Mahjong::Arena
