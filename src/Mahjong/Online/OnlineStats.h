#pragma once

#include <Mahjong/Online/OnlineTable.h>
#include <Mahjong/Save/PlayerStats.h>

namespace BECore::Mahjong {

    /*
     * What the finished hand and the finished match of a room's view add to the player's statistics, for the seat of the view. Pure over
     * `OnlineTable`; what counts is `src/Mahjong/CLAUDE.md`, "Statistics".
     */

    /// What a finished hand is known by: 0 for a table with no result, else never 0. A hash of what every view of one hand has in
    /// common, so the answer is the same for the hand seen again, as `match_over` or after a reload. Allocates nothing.
    [[nodiscard]] uint64_t OnlineHandKey(const OnlineTable& table) noexcept;

    /// The name of the room's rule preset, as the numbers are kept under.
    [[nodiscard]] StringView OnlineRulesNameOf(const OnlineTable& table) noexcept;

    /// What the finished hand was to the seat, as `StatsHandOf` says it of a hand of this machine; `Other` with no result or no seat.
    [[nodiscard]] StatsHand OnlineStatsHandOf(const OnlineTable& table);

    /// The match of a `match_over` table. The date is left to the caller, and the levels are not told to a client.
    [[nodiscard]] StatsMatch OnlineStatsMatchOf(const OnlineTable& table);

}  // namespace BECore::Mahjong
