#include "DiscardDanger.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerTurn.h>

namespace BECore::Mahjong {

    namespace {

        bool IsDeclaredOpponent(const TableView& view, Seat seat) noexcept {
            return seat != view.seat && view.seats[seat].callingDeclared;
        }

        /// Whether `d` can hold the kind with the id `id`: at least one copy is unseen.
        bool HasUnseen(const TableView& view, int id) noexcept {
            return UnseenCopies(view, Tile{static_cast<uint8_t>(id)}) >= 1;
        }

        /// Whether `declared` has discarded the kind of rank `farRank` of the suit of `kind`, under rules with furiten: the tile at the
        /// other end of a two-sided way, so a wait on `kind` by that way would be one on it too. A rank outside 1..9 is no other end.
        bool HasDiscardedFarEnd(const TableView& view, Seat declared, Tile kind, int farRank) noexcept {
            return view.rules.furiten && farRank >= 1 && farRank <= kRanksPerSuit && view.seats[declared].discardedKinds[kind.Id() + farRank - kind.Rank()] > 0;
        }

        /// Whether the partner kinds of rank `lowRank` and `highRank` of the suit of `kind` both have an unseen copy and `declared` has
        /// not given the way up (`farRank`: its other end, 0 for a way that has none); a rank outside 1..9 is no way.
        bool IsSequenceWayLive(const TableView& view, Seat declared, Tile kind, int lowRank, int highRank, int farRank) noexcept {
            if (lowRank < 1 || highRank > kRanksPerSuit || HasDiscardedFarEnd(view, declared, kind, farRank)) {
                return false;
            }
            const int rank = kind.Rank();
            return HasUnseen(view, kind.Id() + lowRank - rank) && HasUnseen(view, kind.Id() + highRank - rank);
        }

        /// The number of live sequence ways of a suit kind against `declared` (0 for an honour).
        int LiveSequenceWays(const TableView& view, Seat declared, Tile kind) noexcept {
            if (!kind.IsSuit()) {
                return 0;
            }
            const int rank = kind.Rank();
            int ways = 0;
            ways += IsSequenceWayLive(view, declared, kind, rank - 2, rank - 1, rank - 3) ? 1 : 0;
            ways += IsSequenceWayLive(view, declared, kind, rank - 1, rank + 1, 0) ? 1 : 0;
            ways += IsSequenceWayLive(view, declared, kind, rank + 1, rank + 2, rank + 3) ? 1 : 0;
            return ways;
        }

        /// Rule 1.
        bool PassedAfterDeclaration(const TableView& view, Seat declared, Tile kind) noexcept {
            return view.seats[declared].passedKinds[kind.Id()] > 0;
        }

        /// Rule 2: not even a pair way (no unseen copy) and no sequence way.
        bool NoLiveWay(const TableView& view, Tile kind, int sequenceWays) noexcept {
            return UnseenCopies(view, kind) < 1 && sequenceWays == 0;
        }

        /// Rule 3.
        Danger GradeBySequenceWays(int sequenceWays) noexcept {
            if (sequenceWays >= kSequenceWaysHigh) {
                return Danger::High;
            }
            return sequenceWays == kSequenceWaysMedium ? Danger::Medium : Danger::Low;
        }

        /// Rules 2 and 3: the grade of `kind` by its live ways against `declared`.
        Danger GradeByWays(const TableView& view, Seat declared, Tile kind) noexcept {
            const int sequenceWays = LiveSequenceWays(view, declared, kind);
            return NoLiveWay(view, kind, sequenceWays) ? Danger::Safe : GradeBySequenceWays(sequenceWays);
        }

        /// Rule 4.
        bool OwnDiscard(const TableView& view, Seat declared, Tile kind) noexcept {
            return view.seats[declared].discardedKinds[kind.Id()] > 0;
        }

        /// The grade of `kind` against the declared opponent `declared`.
        Danger DangerAgainst(const TableView& view, Seat declared, Tile kind) noexcept {
            const bool own = OwnDiscard(view, declared, kind);
            // Under furiten no discard wins on a kind the seat has thrown itself.
            if (PassedAfterDeclaration(view, declared, kind) || (own && view.rules.furiten)) {
                return Danger::Safe;
            }
            const Danger byWays = GradeByWays(view, declared, kind);
            return own && byWays > Danger::Low ? Danger::Low : byWays;
        }

    }  // namespace

    bool HasDeclaredOpponent(const TableView& view) noexcept {
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (IsDeclaredOpponent(view, seat)) {
                return true;
            }
        }
        return false;
    }

    Danger DangerOf(const TableView& view, Tile tile) noexcept {
        if (!tile.IsPlayable()) {
            return Danger::Safe;
        }
        Danger worst = Danger::Safe;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (IsDeclaredOpponent(view, seat)) {
                worst = eastl::max(worst, DangerAgainst(view, seat, tile));
            }
        }
        return worst;
    }

    DangerTable DiscardDangers(const TableView& view) noexcept {
        DangerTable table;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            table[id] = DangerOf(view, Tile{id});
        }
        return table;
    }

}  // namespace BECore::Mahjong
