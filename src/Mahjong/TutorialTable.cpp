#include "TutorialTable.h"

#include <EASTL/algorithm.h>

namespace BECore::Mahjong {

    TutorialTable::TutorialTable() {
        _session.SetLogSink(this);
        _session.SetComputerScript(this);
    }

    bool TutorialTable::Open(const TutorialScript& script) {
        if (!_session.StartMatch(TutorialSettings(), kTutorialSeed, kDefaultSeatSetup, UniformLevels(kDefaultLevel), script.start)) {
            return false;
        }
        static_assert(kDefaultSeatSetup[kTutorialPerson] == SeatKind::Person);
        _script = script;
        _counts = {};
        _done = 0;
        _held = false;
        _open = true;
        return true;
    }

    const TutorialMove* TutorialTable::DuePersonMove() const {
        if (!_open || _session.Actor() != kTutorialPerson) {
            return nullptr;
        }
        return _script.DueMove(_done, _match.Hand(), kTutorialPerson);
    }

    void TutorialTable::Offered(Vector<HandAction>& legal) const {
        const TutorialMove* due = _held ? nullptr : DuePersonMove();
        legal.erase(eastl::remove_if(legal.begin(), legal.end(), [due](const HandAction& action) { return due == nullptr || action != due->action; }), legal.end());
    }

    HandStatus TutorialTable::Perform(const HandAction& action) {
        const TutorialMove* due = _held ? nullptr : DuePersonMove();
        if (due == nullptr || due->action != action) {
            return std::unexpected(HandError::NotYourTurn);
        }
        const HandStatus done = _session.PerformPerson(action);
        _held = done.has_value() || _held;
        return done;
    }

    bool TutorialTable::FastForward(StringView mark) {
        const Optional<TutorialMark> named = EnumUtils<TutorialMark>::Cast(mark);
        const Optional<size_t> target = _open && named ? _script.MovesBefore(*named) : std::nullopt;
        if (!target) {
            return false;
        }
        while (_done <= *target && _session.GetPhase() == SessionPhase::Playing) {
            const Seat actor = _session.Actor();
            const TutorialMove* due = _script.DueMove(_done, _match.Hand(), actor);
            // At the mark only the passes ahead of its move are left to play
            if (_done == *target && (actor == kTutorialPerson || due != nullptr)) {
                break;
            }
            if (actor != kTutorialPerson) {
                if (!_session.StepComputer()) {
                    return false;
                }
            } else if (due == nullptr || !_session.PerformPerson(due->action)) {
                return false;
            }
        }
        return true;
    }

    Optional<HandAction> TutorialTable::NextPersonMove() const {
        for (size_t i = _done; i < _script.moves.size(); ++i) {
            if (_script.moves[i].seat == kTutorialPerson) {
                return _script.moves[i].action;
            }
        }
        return std::nullopt;
    }

    void TutorialTable::OnEvent(const MatchLogEvent& event) {
        if (event.kind != MatchLogKind::Action || _done >= _script.moves.size()) {
            return;
        }
        const TutorialMove& next = _script.moves[_done];
        // A computer's pass that the script does not write moves nothing
        if (next.seat != event.seat || next.action != event.action) {
            return;
        }
        ++_done;
        if (event.seat == kTutorialPerson) {
            _counts.Add(event.action);
        }
    }

    Optional<HandAction> TutorialTable::Action(const HandModel& hand, Seat actor) {
        return _script.ComputerAction(_done, hand, actor);
    }

}  // namespace BECore::Mahjong
