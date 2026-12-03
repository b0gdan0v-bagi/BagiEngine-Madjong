#include "OnlineTurnClock.h"

namespace BECore::Mahjong {

    void OnlineTurnClock::OnView(RoomTime now, Optional<RoomTime> deadline) {
        if (_end) {
            // Time left cannot grow, so a clearly later end with time on it is a new clock; a run that is out and sent again is not
            const bool restarted = deadline && *deadline - now > kTurnClockSlack && *deadline - *_end > kTurnClockSlack;
            if (deadline && !restarted) {
                _end = std::min(*_end, *deadline);
                // With time still on the clock an action sent before this view is not late: it was applied and restarted the clock too
                // soon to tell the runs apart, or another seat was first and the refusal is on its way
                if (*_end - now > kTurnClockSlack) {
                    _sent = false;
                }
                return;
            }
            EndRun(now);
        }
        _end = deadline;
        _sent = false;
    }

    void OnlineTurnClock::EndRun(RoomTime now) {
        // Over well before its time: others settled what this seat was asked about
        if (now >= *_end - kTurnClockSlack) {
            if (_sent) {
                // The server sends the view of a computer's move before it refuses the action that came too late, and it accepts one
                // that is first, so only the refusal tells the two apart
                _unsure = true;
            } else {
                SetComputerMoved(true);
            }
        }
        _end.reset();
    }

    void OnlineTurnClock::OnSent() {
        _sent = true;
        _unsure = false;
        SetComputerMoved(false);
    }

    void OnlineTurnClock::OnStale() {
        if (_unsure) {
            _unsure = false;
            SetComputerMoved(true);
        }
        _sent = false;
    }

    void OnlineTurnClock::Advance(RoomTime now, bool live) {
        Optional<int> seconds;
        _nextChange.reset();
        if (live && _end) {
            const int64_t whole = std::max<int64_t>(0, std::chrono::ceil<std::chrono::seconds>(*_end - now).count());
            if (whole > kTurnCountdownSeconds) {
                _nextChange = *_end - std::chrono::seconds(kTurnCountdownSeconds);
            } else {
                seconds = static_cast<int>(whole);
                if (whole > 0) {
                    _nextChange = *_end - std::chrono::seconds(whole - 1);
                }
            }
        }
        SetSeconds(seconds);
    }

    void OnlineTurnClock::Reset() {
        _end.reset();
        _sent = false;
        _unsure = false;
        _nextChange.reset();
        SetComputerMoved(false);
        SetSeconds(std::nullopt);
    }

    void OnlineTurnClock::SetComputerMoved(bool moved) {
        if (_computerMoved != moved) {
            _computerMoved = moved;
            ++_version;
        }
    }

    void OnlineTurnClock::SetSeconds(Optional<int> seconds) {
        if (_seconds != seconds) {
            _seconds = seconds;
            ++_version;
        }
    }

}  // namespace BECore::Mahjong
