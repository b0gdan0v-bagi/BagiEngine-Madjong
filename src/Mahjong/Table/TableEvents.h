#pragma once

#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    /// What of the table is news worth an effect: a set laid beside a hand, a won hand, a match that a person came first in. `Kong` is
    /// every kong, a concealed one too.
    CORE_ENUM(TableEventKind, uint8_t, Chow, Pung, Kong, Win, MatchWon)

    /// One thing that happened.
    struct TableEvent {
        TableEventKind kind = TableEventKind::Chow;
        Seat seat = kNoSeat;
        /// The set in `GetHand(seat).melds`; `kNoMeld` for `Win` and `MatchWon`.
        int meld = kNoMeld;
        /// The tile of an **open** pung or kong of dragons, invalid otherwise: a concealed kong is not public.
        Tile dragon;

        bool operator==(const TableEvent&) const = default;
    };

    /// Every set of the table, a win and the end of the match: more than one look can bring, and what can wait without a list growing.
    inline constexpr size_t kMostTableEvents = kSeatCount * kMaxMelds + 2;

    /// What one look at the table brought.
    struct TableEventBatch {
        /// Another one at every look, so that a consumer never takes a batch twice.
        uint64_t serial = 0;
        /// Another table is on show, or none: what a consumer still holds of the one before is void. `events` may still hold the
        /// `MatchWon` of a change that is a new table too.
        bool newTable = false;
        /// In the order of play: the sets, then the win, then the match.
        Vector<TableEvent> events;
    };

    /**
     * @brief Tells, once each, what became news on the table shown: the **one** place that detects it, so that every effect (a burst,
     *        a sound) reacts to the same things. Plain C++ over the public data of the model: `Moves()`, the open melds, the result
     *        and the scores.
     *
     * A hand is one of a session, its `StartCount()`, `HandsPlayed()` and the number of settled hands; the viewer and the layout are
     * not part of it. What lies on a table first seen is not news: no set and no win. An upgraded kong is news only once its meld is a
     * kong, so one that is robbed never is. `MatchWon` needs the change from `InHand` to `Finished` seen for one session and start,
     * and a person among the seats of the top score: the viewer if it is one, else the first of `Standings()`.
     */
    class TableEventWatch {
    public:
        TableEventWatch();

        /// Looks at the table of `session`, which plays `match`. The batch is valid until the next call; a call that finds nothing
        /// allocates nothing.
        const TableEventBatch& Follow(const Match& match, const TableSession& session);
        /// No table is on show: a `newTable` batch with no events, and the next `Follow` sees a table just opened.
        void Forget();
        /// The batch of the last call.
        [[nodiscard]] const TableEventBatch& Batch() const noexcept {
            return _batch;
        }

    private:
        struct HandKey {
            const TableSession* session = nullptr;
            uint64_t starts = 0;
            int handsPlayed = 0;
            size_t settled = 0;

            bool operator==(const HandKey&) const = default;
        };
        /// An added kong whose meld is still the pung: the robbing window is open.
        struct PendingKong {
            Seat seat = kNoSeat;
            int meld = kNoMeld;
            Tile tile;
        };

        void BeginBatch();
        void TakeMove(const HandModel& hand, const HandMove& move);
        /// Reports the pending kong once its meld is one; a hand that ended without that drops it.
        void SettlePendingKong(const HandModel& hand);
        void TakeMatchEnd(const Match& match, const TableSession& session);

        TableEventBatch _batch;
        Optional<HandKey> _key;  // none: the next look is the first one at a table
        size_t _movesSeen = 0;
        Optional<PendingKong> _pending;
        bool _wonSeen = false;  // the hand of `_key` had a winner at the last look
        MatchPhase _phase = MatchPhase::NotStarted;
    };

}  // namespace BECore::Mahjong
