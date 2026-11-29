#include "PracticeTable.h"

#include <Mahjong/MatchLogWriter.h>

namespace BECore::Mahjong {

    bool PracticeTable::Open(uint32_t seed) {
        _seeds.emplace(seed);
        if (!_practice.Start(*_seeds)) {
            return false;
        }
        _logs.reset();
        _seed = seed;
        _hasLogs = HasPracticeLogs(MatchLogDirectory());
        _fromLogs = false;
        _open = true;
        Show();
        return true;
    }

    bool PracticeTable::Answer(Tile tile) {
        return _open && _practice.Answer(HandAction::MakeDiscard(tile));
    }

    bool PracticeTable::Next() {
        if (!_open || !_practice.Next()) {
            return false;
        }
        Show();
        return true;
    }

    bool PracticeTable::SetFromLogs(bool fromLogs) {
        if (!_open) {
            return false;
        }
        if (fromLogs == _fromLogs) {
            return true;
        }
        if (fromLogs && !_logs.has_value()) {
            _logs.emplace(MatchLogDirectory(), _seed);
        }
        IPracticeSource& source = fromLogs ? static_cast<IPracticeSource&>(*_logs) : *_seeds;
        if (!_practice.SetSource(source)) {
            return false;
        }
        _fromLogs = fromLogs;
        Show();
        return true;
    }

    void PracticeTable::Show() {
        const PracticePuzzle& puzzle = *_practice.Current();
        const Seat seat = puzzle.view.seat;
        SeatSetup seats;
        seats.fill(SeatKind::Computer);
        seats[static_cast<size_t>(seat)] = SeatKind::Person;
        _match.ShowRemote(puzzle.settings, MatchPhase::InHand, puzzle.handsPlayed, puzzle.east, puzzle.scores, HandModel::ForDisplay(puzzle.table));
        _session.ShowRemote(seats, UniformLevels(kDefaultLevel), SeatNames{}, seat, seat, true);
    }

}  // namespace BECore::Mahjong
