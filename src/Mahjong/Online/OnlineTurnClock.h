#pragma once

#include <Rooms/RoomTypes.h>

namespace BECore::Mahjong {

    /// The countdown is shown from this many seconds on.
    inline constexpr int kTurnCountdownSeconds = 10;

    /// How far a deadline of one run may be off, and how close to the end of its time a run has to be over for a computer to have ended it.
    inline constexpr std::chrono::milliseconds kTurnClockSlack{500};

    /**
     * @brief The own seat's turn time in a limited room: the seconds to count down, and whether a computer moved for the player when the
     *        time ran out. The protocol does not say who moved, so that is inferred (`src/Mahjong/Online/CLAUDE.md`, "The turn limit").
     *
     * Pure: every moment is passed in. A run is one stretch of the server's clock for this seat. It is fed by every view, by the
     * player's own action and by the refusal of one; `Advance` brings what is shown up to the moment. Allocates nothing.
     */
    class OnlineTurnClock {
    public:
        /// The deadline of a view (`RoomClient::GetTurnDeadline`): none when this seat has no clock now.
        void OnView(RoomTime now, Optional<RoomTime> deadline);
        /// The player's own action was sent.
        void OnSent();
        /// The server refused the action sent last as stale.
        void OnStale();
        /// @p live false (no table of a connected room) hides the countdown and keeps the run, so what happens meanwhile is still told.
        void Advance(RoomTime now, bool live);
        /// The table is gone, and with it everything that was said of it.
        void Reset();

        /// The seconds to show, rounded up; none outside the last `kTurnCountdownSeconds`. As of the last `Advance`.
        [[nodiscard]] Optional<int> SecondsLeft() const {
            return _seconds;
        }

        /// A computer moved for this seat since the player's last action.
        [[nodiscard]] bool ComputerMoved() const {
            return _computerMoved;
        }

        /// When `SecondsLeft()` changes next, for a loop that runs on demand; none when nothing is counted. As of the last `Advance`.
        [[nodiscard]] Optional<RoomTime> NextChange() const {
            return _nextChange;
        }

        /// Moves when `SecondsLeft()` or `ComputerMoved()` does.
        [[nodiscard]] uint64_t Version() const {
            return _version;
        }

    private:
        void EndRun(RoomTime now);
        void SetComputerMoved(bool moved);
        void SetSeconds(Optional<int> seconds);

        /// The end of the running clock, the earliest any view of the run said.
        Optional<RoomTime> _end;
        /// An action of the player is on its way and may reach the server after the computer's move.
        bool _sent = false;
        /// The run ended at its time with an action on its way: a refusal of it says the computer was first.
        bool _unsure = false;
        bool _computerMoved = false;
        Optional<int> _seconds;
        Optional<RoomTime> _nextChange;
        uint64_t _version = 0;
    };

}  // namespace BECore::Mahjong
