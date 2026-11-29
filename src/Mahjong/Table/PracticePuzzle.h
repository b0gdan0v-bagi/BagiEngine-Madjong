#pragma once

#include <Mahjong/Game/ComputerExplain.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/MatchLog.h>

namespace BECore::Mahjong {

    /**
     * The positions of the practice mode ("what do you discard?"): one turn of a hand as the seat that discards sees it, with the
     * computer's choice as the answer. A position is asked only when that discard stands clearly apart, so a tie never is. Plain
     * C++, no scene.
     */

    /// The best discard is clear when the next kind leaves the hand at least this many steps farther from a ready hand ...
    inline constexpr int kPracticeShantenMargin = 1;
    /// ... or equally far with at least this many fewer unseen tiles that help: all the copies of one kind.
    inline constexpr int kPracticeAcceptanceMargin = kCopiesPerTile;
    /// A hand with no meld and this many kinds held twice or more is not asked: the computer does not aim at seven pairs.
    inline constexpr int kPracticeNearSevenPairs = 5;

    /// The bounds of the turn a seed's hand is looked at from: the discard decisions of all seats, counted from 0. Earlier ones are
    /// mostly stray honours, and much later hands are over.
    inline constexpr int kPracticeEarliestTurn = 6;
    inline constexpr int kPracticeLatestTurn = 36;
    /// The hands one seed tries before it gives up.
    inline constexpr int kPracticeMaxAttempts = 20;

    /// One position to ask. It holds nothing the seat that discards cannot see.
    struct PracticePuzzle {
        /// The view of that seat (`view.seat`), with every legal action.
        TableView view;
        /// The computer's choice on `view` with its numbers: `explained.Action()` is the answer, a plain discard.
        Explanation explained;
        /// The table to show (`HandModel::ForDisplay`): the other concealed hands, their concealed kongs and the wall are invalid
        /// tiles, and nothing of a claim window or a result is kept.
        HandState table;
        /// What the match says beside the hand.
        int handsPlayed = 0;
        Seat east = 0;
        SeatScores scores{};
        MahjongSettings settings;
    };

    /// Whether the first of `rated` (in the order of `RateDiscards`) beats the second by a margin above. False with fewer than two
    /// kinds: there is nothing to choose.
    [[nodiscard]] bool IsClearBest(Span<const DiscardOption> rated);

    /**
     * @brief The position of `seat` in the hand of `match` as a puzzle, or nothing.
     *
     * All of these have to hold: `seat` is to discard; the advice is a plain discard (no win, declaration or kong) of a hand that is
     * not declared; no opponent has declared (the advice reads no danger); the hand is not near seven pairs
     * (`kPracticeNearSevenPairs`); `IsClearBest`.
     */
    [[nodiscard]] Optional<PracticePuzzle> MakePracticePuzzle(const Match& match, Seat seat);

    /**
     * @brief The puzzles of the decisions the people made in the match log `events`, in its order (`MakePracticePuzzle` before each of
     *        their actions).
     *
     * Only hands that a later `Settlement` of the same match ends: an unsettled hand may be the one being played now, also in an older
     * copy of a resumed match, and in a hot seat showing it would be peeking. A log that does not replay gives nothing.
     */
    [[nodiscard]] Vector<PracticePuzzle> PracticePuzzlesFromLog(Span<const MatchLogEvent> events);

    /// The seed number `index` of the sequence of `seed`: a fixed mixing, so one seed gives one sequence on every platform.
    [[nodiscard]] uint32_t PracticeSeed(uint32_t seed, uint32_t index);

    /**
     * @brief The puzzle of a seed: Normal computers play the first hand of a match with the default settings, and the first
     *        position that qualifies at or after a turn drawn from the seed is it.
     *
     * A hand that ends first is followed by the hand of another seed derived from `seed`; nothing after `kPracticeMaxAttempts`.
     * `position`, when given, takes the match as it stood there, unmasked (a test holds the puzzle against it); left alone with no
     * puzzle.
     */
    [[nodiscard]] Optional<PracticePuzzle> PracticePuzzleFromSeed(uint32_t seed, Match* position = nullptr);

}  // namespace BECore::Mahjong
