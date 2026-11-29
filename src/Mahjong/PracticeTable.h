#pragma once

#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/PracticeLogs.h>
#include <Mahjong/Table/PracticeSession.h>

namespace BECore::Mahjong {

    /**
     * @brief A practice and the table it is shown on: the `PracticeSession`, its two sources and a display pair
     *        (`HandModel::ForDisplay`, `TableSession::ShowRemote`) that holds the position on show. Nothing is played through the pair.
     *
     * One object serves every practice of its owner, so `Version()` and `StartCount()` of the pair never repeat from one practice to
     * the next. Each new position is a new table (`StartCount()`), with the seat that discards as the one person and viewer.
     */
    class PracticeTable {
    public:
        /// A new practice over the dealt positions of `seed`, with a score of zero. False, and nothing on show changes, when it gives none.
        bool Open(uint32_t seed);
        void Close() noexcept {
            _open = false;
        }
        [[nodiscard]] bool IsOpen() const noexcept {
            return _open;
        }

        /// `PracticeSession::Answer` with the discard of `tile`; false with no practice open. The table stays as it is.
        bool Answer(Tile tile);
        /// `PracticeSession::Next`, and its position on the table.
        bool Next();

        /// Whether the log folder (`MatchLogDirectory()`) held a log at `Open`.
        [[nodiscard]] bool HasLogs() const noexcept {
            return _hasLogs;
        }
        [[nodiscard]] bool FromLogs() const noexcept {
            return _fromLogs;
        }
        /// Takes the next position from the match logs or from the dealt ones, each sequence going on where it was left; the score stays.
        /// True and nothing new when that source is in use already. False, and nothing changes, when it gives no position and with no
        /// practice open.
        bool SetFromLogs(bool fromLogs);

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
        [[nodiscard]] const PracticeSession& GetPractice() const noexcept {
            return _practice;
        }

    private:
        /// Puts the position of `_practice` on the table.
        void Show();

        Optional<SeedPracticeSource> _seeds;  // the sources outlive their turns: `_practice` refers to the one it took from last
        Optional<LogPracticeSource> _logs;    // made at the first switch to the logs
        PracticeSession _practice;
        Match _match;
        TableSession _session{_match};  // after _match: it keeps a reference
        uint32_t _seed = 0;
        bool _open = false;
        bool _hasLogs = false;
        bool _fromLogs = false;
    };

}  // namespace BECore::Mahjong
