#pragma once

#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Table/Coach.h>

namespace BECore::Mahjong {

    /**
     * One decision of a person in a hand, as the person had it: the view from before the action (`MakeTableView` at that moment, what
     * `IPersonMoveObserver` gets in a live session), the action taken, the advice with its numbers and, when the move differs from the
     * advice, the coach's note. `note` empty means the move agrees (`JudgeMove`: equal numbers agree, so a tie is never blamed) or there is
     * nothing to judge (`CanJudge(before, taken)` false).
     */
    struct ReviewedDecision {
        Seat seat = kNoSeat;
        /// The index of the `Action` in the events the review was built from.
        size_t eventIndex = 0;
        TableView before;
        HandAction taken;
        Optional<Explanation> explained;
        Optional<CoachNote> note;
    };

    /// The decisions of the people in one hand, in order, and how many of the judged ones agreed with the advice (as `CoachLedger` counts).
    struct HandReview {
        int handOrdinal = 0;
        Vector<ReviewedDecision> decisions;
        CoachTally tally;
    };

    /**
     * @brief The review of one hand of a match log: the `Action`s with `by == Person` of the hand, replayed on a scratch match.
     *
     * The events are replayed from their `Start` (the last one, when there are several) with `ReplayMatchLog`, so every view is made
     * from the match as it was before the action and a page never reads another seat's hand. Hands are counted by the `Settlement`
     * events since that `Start`: ordinal 0 is the first hand. With no ordinal the last hand the events hold is reviewed, finished or
     * not. The `Hand` and `End` events may be missing. A hand with no decision of a person is a valid, empty review; a log that does
     * not replay returns its `ReplayError`.
     */
    [[nodiscard]] std::expected<HandReview, ReplayError> BuildHandReview(const Vector<MatchLogEvent>& events, Optional<int> handOrdinal = std::nullopt);

}  // namespace BECore::Mahjong
