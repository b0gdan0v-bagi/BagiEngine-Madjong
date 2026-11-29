#include "PracticeSession.h"

namespace BECore::Mahjong {

    Optional<PracticePuzzle> SeedPracticeSource::Next() {
        return PracticePuzzleFromSeed(PracticeSeed(_seed, _taken++));
    }

    bool PracticeSession::Take(IPracticeSource& source) {
        Optional<PracticePuzzle> puzzle = source.Next();
        if (!puzzle.has_value()) {
            return false;
        }
        _source = &source;
        _current = eastl::move(puzzle);
        _note.reset();
        _answered = false;
        ++_version;
        return true;
    }

    bool PracticeSession::Start(IPracticeSource& source) {
        if (!Take(source)) {
            return false;
        }
        _score = {};
        return true;
    }

    bool PracticeSession::Answer(const HandAction& action) {
        if (!_current.has_value() || _answered || action.kind != ActionKind::Discard || action.declareCalling || !CanJudge(_current->view, action)) {
            return false;
        }
        _note = JudgeMove(_current->view, action);
        _answered = true;
        ++_score.answered;
        _score.right += _note.has_value() ? 0 : 1;
        ++_version;
        return true;
    }

    bool PracticeSession::Next() {
        return _answered && Take(*_source);
    }

    bool PracticeSession::SetSource(IPracticeSource& source) {
        return Take(source);
    }

    PracticePage FormatPractice(const UIStrings& strings, const PracticeSession& session) {
        PracticePage page;
        const Optional<PracticePuzzle>& puzzle = session.Current();
        if (!puzzle.has_value()) {
            return page;
        }
        const PracticeScore score = session.Score();
        page.score = Tr(strings, "practice.score", {{"right", Format("{}", score.right)}, {"total", Format("{}", score.answered)}});
        if (!session.Answered()) {
            page.prompt = Tr(strings, "practice.question");
            return page;
        }
        page.prompt = Tr(strings, session.Note().has_value() ? "practice.differs" : "practice.right");
        page.card = session.Note().has_value() ? MakeNoteCard(strings, *session.Note(), {}) : MakeAdviceCard(strings, puzzle->view, puzzle->explained, {});
        return page;
    }

}  // namespace BECore::Mahjong
