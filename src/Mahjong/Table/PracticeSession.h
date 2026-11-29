#pragma once

#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/HintCard.h>
#include <Mahjong/Table/PracticePuzzle.h>

namespace BECore::Mahjong {

    /// Where the positions of a practice come from, one after the other.
    class IPracticeSource {
    public:
        virtual ~IPracticeSource() = default;
        /// The next position; nothing when the source has none to give.
        [[nodiscard]] virtual Optional<PracticePuzzle> Next() = 0;
    };

    /// Dealt positions: number `n` is `PracticePuzzleFromSeed(PracticeSeed(seed, n))`, so one seed gives one sequence.
    class SeedPracticeSource final : public IPracticeSource {
    public:
        explicit SeedPracticeSource(uint32_t seed) noexcept : _seed(seed) {}

        [[nodiscard]] Optional<PracticePuzzle> Next() override;

    private:
        uint32_t _seed = 0;
        uint32_t _taken = 0;
    };

    /// The positions answered and those answered with the computer's tile.
    struct PracticeScore {
        int answered = 0;
        int right = 0;

        bool operator==(const PracticeScore&) const = default;
    };

    /**
     * @brief One practice: the position on show, the one answer it takes and the score.
     *
     * The session does not own its source: the caller keeps the one given last alive as long as the session is used.
     */
    class PracticeSession {
    public:
        /// A new practice over `source`: its first position and a score of zero. False, and nothing changes, when it gives none.
        bool Start(IPracticeSource& source);

        /**
         * @brief The answer to the position on show: a discard without a declaration that its view lists.
         *
         * False, and nothing changes, for any other action, for a position answered already and with no position. There is no second
         * try. Right means no note (`JudgeMove`): the computer's tile, since no other discard of a puzzle has its numbers.
         */
        bool Answer(const HandAction& action);

        /// The next position of the source, only after an answer. False, and nothing changes, when it gives none.
        bool Next();

        /// Goes on with `source` from its next position, answered or not; the score stays. False, and nothing changes (the earlier
        /// source stays in use), when it gives none.
        bool SetSource(IPracticeSource& source);

        /// The position on show; nothing before a successful `Start`.
        [[nodiscard]] const Optional<PracticePuzzle>& Current() const noexcept {
            return _current;
        }
        [[nodiscard]] bool Answered() const noexcept {
            return _answered;
        }
        /// What the coach says of the answer: nothing before it and when it was right.
        [[nodiscard]] const Optional<CoachNote>& Note() const noexcept {
            return _note;
        }
        [[nodiscard]] PracticeScore Score() const noexcept {
            return _score;
        }
        /// Grows with every change.
        [[nodiscard]] uint64_t Version() const noexcept {
            return _version;
        }

    private:
        bool Take(IPracticeSource& source);

        IPracticeSource* _source = nullptr;
        Optional<PracticePuzzle> _current;
        Optional<CoachNote> _note;
        bool _answered = false;
        PracticeScore _score;
        uint64_t _version = 0;
    };

    /// What the practice screen says, in one language.
    struct PracticePage {
        /// The question, after the answer the verdict.
        String prompt;
        String score;
        /// The coach's card of the answer (its note, or the advice when the answer was right); nothing before the answer.
        Optional<HintCard> card;
    };

    /// The page of `session`; empty with no position.
    [[nodiscard]] PracticePage FormatPractice(const UIStrings& strings, const PracticeSession& session);

}  // namespace BECore::Mahjong
