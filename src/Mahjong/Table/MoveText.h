#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Table/Words.h>

namespace BECore::Mahjong {

    /**
     * @brief The last move of a hand in words, for the line of the HUD: "Seat 2 (South) discarded 5 Dots", "Seat 3 (West) claimed 4 Bamboo
     *        for a pung", "Seat 1 (East) declared a concealed kong".
     *
     * `move` is an entry of `HandModel::Moves()`, `seatWind` the wind of `move.seat` in that hand and `rules` those of the hand. One
     * key `move.*` per sentence, with the placeholders `{seat}` and `{tile}`. Public data only: a concealed kong names its tile only
     * where it lies open (`RuleSet::shownConcealedKong`) and `move.tile` holds it (`ShownKongTile`; the log itself never does). Empty
     * for a move of no seat.
     */
    [[nodiscard]] String MoveText(const UIStrings& strings, const HandMove& move, Wind seatWind, const RuleSet& rules);

}  // namespace BECore::Mahjong
