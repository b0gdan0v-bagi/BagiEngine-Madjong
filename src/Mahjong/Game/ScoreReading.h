#pragma once

#include <Mahjong/Game/ScoreTable.h>

namespace BECore::Mahjong {

    /// The tile `indicator` points at: the next of its suit (1 after 9), of the winds (East, South, West, North) or of the
    /// dragons (red, white, green), the first after the last. Invalid for an indicator that is no playable tile.
    [[nodiscard]] Tile DoraOf(Tile indicator) noexcept;

    /**
     * @brief Writes into `hand`, a default one, the facts of `input` that the formulas of `table` read, the readings of the hand
     *        included. Nothing but the input is looked at, so nothing hidden from the seat is.
     *
     * A reading is the hand as sets and a pair. There is always at least one:
     * - The winner: the melds are sets as they are; every `Decompose` of the concealed tiles is a candidate. When the win came from a
     *   discard or a robbed kong the set that holds the winning tile is open, and the tile may sit in several sets or the pair of one
     *   decomposition: each placement is a reading of its own. A self-draw gives one reading per decomposition, all concealed. Four
     *   equal concealed tiles that were never declared a kong decompose as a pung and a single. Under `RuleSet::waitShapes` a
     *   self-draw is read once per place too, every set still concealed, and each reading says the `wait` of its place.
     * - A winner whose hand is not four sets and a pair (seven pairs, thirteen orphans, or a test input that is no win) is read like a
     *   seat that does not win; but under `RuleSet::sevenPairsAnySuits` a winner by seven pairs gets one reading with no sets and no
     *   pair.
     * - A seat that does not win: one reading from what stands, its melds and the kinds held three or four times in the concealed
     *   tiles as concealed pungs; chows are not looked for. Its pair is the one the pair rows of `table` give the most points, the
     *   first by tile on a tie, none where they give none; while they are asked, `hand.readings` is empty.
     */
    void FillScoreHandFacts(const ScoreInput& input, const ScoreRuleTable& table, ScoreHandFacts& hand);

}  // namespace BECore::Mahjong
