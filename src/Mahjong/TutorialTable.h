#pragma once

#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/MatchLog.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Table/TutorialScript.h>

namespace BECore::Mahjong {

    /**
     * @brief The table of the tutorial: a match and a real `TableSession` of its own (PCCC, `TutorialSettings()`) on which a
     *        `TutorialScript` is played, by the computers as it is written and by the person move for move.
     *
     * The session asks it for the computers' actions and tells it of every accepted one, which is how it knows how far the script is.
     * Whoever drives the session plays no computer and takes nothing of the person while `Held()`; the person goes through
     * `Offered` and `Perform`.
     *
     * One object serves every tutorial of its owner, so `Version()` and `StartCount()` of the session never repeat from one to the
     * next.
     */
    class TutorialTable final : private IMatchLogSink, private IComputerScript {
    public:
        TutorialTable();

        TutorialTable(const TutorialTable&) = delete;
        TutorialTable& operator=(const TutorialTable&) = delete;

        /// The hand of `script` (one that was read) from its deal, on a new table that nothing holds. False, and nothing changes,
        /// when the match refuses its position.
        bool Open(const TutorialScript& script);
        void Close() noexcept {
            _open = false;
        }
        [[nodiscard]] bool IsOpen() const noexcept {
            return _open;
        }

        /// Narrows `legal`, the person's legal actions, to the one the script has the person take now; nothing is left while the
        /// table is held or closed, or when the person is not to act.
        void Offered(Vector<HandAction>& legal) const;
        /// The person's `action` when it is the one `Offered` leaves, and the table is held from then on; `NotYourTurn` and nothing
        /// changed otherwise.
        HandStatus Perform(const HandAction& action);

        [[nodiscard]] bool Held() const noexcept {
            return _held;
        }
        /// Not a change of the session: whoever caches by its `Version()` asks `Held()` beside it.
        void SetHeld(bool held) noexcept {
            _held = held;
        }

        /// Plays the script up to the `TutorialMark` named `mark`, holding or not: nothing when the table is past it. False, and
        /// nothing changes, with no tutorial open and for a name that is no place of the script.
        bool FastForward(StringView mark);

        /// The next move the script has the person make, now or after moves of others; nullopt when there is none left.
        [[nodiscard]] Optional<HandAction> NextPersonMove() const;
        /// The moves of the script made so far.
        [[nodiscard]] size_t MovesDone() const noexcept {
            return _done;
        }
        /// The person's accepted actions since `Open`.
        [[nodiscard]] const TutorialCounts& Counts() const noexcept {
            return _counts;
        }

        Match& GetMatch() noexcept {
            return _match;
        }
        const Match& GetMatch() const noexcept {
            return _match;
        }
        TableSession& GetSession() noexcept {
            return _session;
        }
        const TableSession& GetSession() const noexcept {
            return _session;
        }

    private:
        void OnEvent(const MatchLogEvent& event) override;
        [[nodiscard]] Optional<HandAction> Action(const HandModel& hand, Seat actor) override;
        /// The move the person is to make now, held or not; null when it is not the person's turn to act.
        [[nodiscard]] const TutorialMove* DuePersonMove() const;

        TutorialScript _script;
        Match _match;
        TableSession _session{_match};  // after _match: it keeps a reference
        TutorialCounts _counts;
        size_t _done = 0;
        bool _held = false;
        bool _open = false;
    };

}  // namespace BECore::Mahjong
