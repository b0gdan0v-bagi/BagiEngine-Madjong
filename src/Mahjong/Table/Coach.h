#pragma once

#include <Mahjong/Table/Hints.h>

namespace BECore::Mahjong {

    /**
     * The coach: after an accepted action of a person that is not what the computer player would have done, a note says what it would
     * have done and what the two cost. Plain C++ over the `TableView` the person had **before** the action (`MakeTableView`), so the
     * judge knows nothing the person did not see; no scene, no game. The ledger (`CoachLedger`) holds the note and the tally
     * (`MahjongGame` owns one, the components read it); `MakeNoteCard` (`HintCard.h`) words a note.
     */

    /// Nothing, the hints (the waiting row, the marks), or the hints and the coach's notes. Kept on the game and in the saved
    /// preferences, never a rule of the match and unknown to the control API.
    CORE_ENUM(HintsMode, uint8_t, Off, Hints, Coach)

    inline constexpr HintsMode kDefaultHintsMode = HintsMode::Hints;

    /// The id of a mode in the saved preferences, the variable `hintsChoice` and the values of the buttons of the page.
    [[nodiscard]] constexpr StringView HintsModeText(HintsMode mode) noexcept {
        switch (mode) {
            case HintsMode::Off:
                return "off";
            case HintsMode::Coach:
                return "coach";
            case HintsMode::Hints:
                break;
        }
        return "hints";
    }

    /// The mode of an id, or nothing for any other text (client text, a damaged save).
    [[nodiscard]] constexpr Optional<HintsMode> TryParseHintsMode(StringView text) noexcept {
        for (const HintsMode mode : EnumUtils<HintsMode>::Values()) {
            if (HintsModeText(mode) == text) {
                return mode;
            }
        }
        return std::nullopt;
    }

    /// What the numbers of one side of a note are: none (a pass, a complete hand), the steps after the move with the unseen copies that
    /// help (`Rated`), or the unseen copies of the tiles a ready hand waits on (`Waiting`).
    CORE_ENUM(CoachNumbers, uint8_t, None, Rated, Waiting)

    /// `steps` and `copies` (the shanten and the acceptance of the hand after the move) for `Rated`, `copies` for `Waiting`.
    struct CoachSide {
        CoachNumbers numbers = CoachNumbers::None;
        int steps = 0;
        int copies = 0;

        bool operator==(const CoachSide&) const = default;
    };

    /**
     * @brief A move that differs from the computer's choice: plain data, no text (`MakeNoteCard` words it).
     *
     * `pending` is the discard of a claim window (invalid in a turn). `stepsBefore` is the shanten of the hand before the move (of the 14
     * tiles in a turn). `handWaits`: the advice is to pass a claim because the hand waits (not for lack of gain). `byPoints`: the advice
     * of a waiting hand offered a kong that keeps its wait was decided by points (`RateWaitingKong`). The pass of a waiting hand has the
     * numbers of the wait (`Waiting`), so it compares with a claim's row. `declaredForNothing`: the person declared where the advice
     * keeps the wait undeclared (the rules need no declaration and it would add no double; never for a seat that plays for a
     * yaku). `defends`: the computer would give the hand up to a declaration (`TurnStep::Fold`, `ClaimStep::Fold`).
     */
    struct CoachNote {
        Seat seat = kNoSeat;
        HandAction advised;
        HandAction taken;
        Tile pending;
        int stepsBefore = 0;
        bool handWaits = false;
        bool byPoints = false;
        bool declaredForNothing = false;
        bool defends = false;
        /// Of the table's rules (`CallingNameOf`), for the words of the note's card.
        CallingName calling = CallingName::ReadyHand;
        CoachSide advisedSide;
        CoachSide takenSide;

        bool operator==(const CoachNote&) const = default;
    };

    /// Whether `before.legal` lists `taken`.
    [[nodiscard]] bool CanJudge(const TableView& before, const HandAction& taken);

    /**
     * @brief Whether an accepted action of a person agrees with the computer's choice on the same view; the note when it does not.
     *
     * The advice is `AdviceFor(before)` with the numbers of `ExplainAdvice`. A move agrees when it is the advice or has the same
     * numbers, rated by the chooser's own pieces (no second rule): a discard with the shanten and the acceptance of the advised kind;
     * for a declaring or keeping-waiting turn the waiting copies, and a declaring advice with the same tile not declared differs; a
     * claim with the shanten and acceptance after the advised claim; a pass when the advice is a pass; where the advice gives the hand
     * up, a discard that does not declare and is of the danger grade of the advised one; a kong when the advice is a kong
     * and the hand without it is no worse (`KongIsNoWorse`). The advice of a complete hand (`DeclareWin`, a mahjong claim) differs from
     * anything else. nullopt when it agrees and when there is nothing to judge (`CanJudge` false).
     */
    [[nodiscard]] Optional<CoachNote> JudgeMove(const TableView& before, const HandAction& taken);

    /// The moves that agreed with the computer's choice and all the moves judged.
    struct CoachTally {
        int agreed = 0;
        int moves = 0;

        bool operator==(const CoachTally&) const = default;
    };

    /// One hand of one match, as `SeenHand` (`Components/MahjongTableState.h`) tells it: a replayed drawn hand is a hand of its own.
    struct CoachHandKey {
        uint64_t starts = 0;
        int handsPlayed = 0;
        size_t settled = 0;

        bool operator==(const CoachHandKey&) const = default;
    };

    [[nodiscard]] constexpr CoachHandKey HandKeyOf(const MoveContext& context) noexcept {
        return {context.startCount, context.handsPlayed, context.historySize};
    }

    [[nodiscard]] inline CoachHandKey HandKeyOf(const TableSession& session) {
        return HandKeyOf(session.Context());
    }

    /**
     * @brief The note and the tally of the coach, fed by the session (`TableSession::SetMoveObserver`).
     *
     * Records only while enabled and with exactly one person at the table (two would see each other's hand in a note). Every recorded
     * move drops the note before it and judges itself (`JudgeMove`): an agreeing one counts, a differing one counts and keeps its note.
     * A new hand starts the hand tally over, a new match both. `SetEnabled` with a changed value drops the note and the tallies; while
     * disabled nothing is held. `Version()` grows whenever the note changes, so a front end publishes only when it moved.
     */
    class CoachLedger final : public IPersonMoveObserver {
    public:
        void SetEnabled(bool enabled);
        [[nodiscard]] bool Enabled() const noexcept {
            return _enabled;
        }

        void OnPersonMove(const TableView& before, const HandAction& action, const MoveContext& context) override;

        /// The note of the last recorded move, empty when it agreed, when it was dropped or while disabled.
        [[nodiscard]] const Optional<CoachNote>& Note() const noexcept {
            return _note;
        }
        void ClearNote();
        /// Grows with every change of `Note()`.
        [[nodiscard]] uint64_t Version() const noexcept {
            return _version;
        }

        /// The tally of the last hand a move was recorded in and of its match; nothing before the first one.
        [[nodiscard]] CoachTally HandTally() const noexcept {
            return _hand;
        }
        [[nodiscard]] CoachTally MatchTally() const noexcept {
            return _match;
        }
        /// The same, but nothing unless that hand (that match, by `TableSession::StartCount()`) is the one recorded in: a hand a person made
        /// no move in has no tally, not the last one's.
        [[nodiscard]] CoachTally HandTallyOf(const CoachHandKey& key) const noexcept {
            return _keyed && key == _key ? _hand : CoachTally{};
        }
        [[nodiscard]] CoachTally MatchTallyOf(uint64_t startCount) const noexcept {
            return _keyed && startCount == _key.starts ? _match : CoachTally{};
        }

    private:
        bool _enabled = false;
        Optional<CoachNote> _note;
        uint64_t _version = 0;
        bool _keyed = false;
        CoachHandKey _key;
        CoachTally _hand;
        CoachTally _match;
    };

}  // namespace BECore::Mahjong
