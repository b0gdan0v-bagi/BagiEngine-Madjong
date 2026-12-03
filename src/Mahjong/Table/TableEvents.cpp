#include "TableEvents.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    namespace {

        /// More than one look can bring: every set of the table, a win and the end of the match.
        constexpr size_t kMostEvents = kSeatCount * kMaxMelds + 2;

        bool IsWon(const HandModel& hand) noexcept {
            return hand.GetPhase() == Phase::Finished && hand.Result() && hand.Result()->kind == ResultKind::Win && IsSeat(hand.Result()->winner);
        }

        Tile DragonOf(Tile tile) noexcept {
            return tile.IsDragon() ? tile : Tile{};
        }

    }  // namespace

    TableEventWatch::TableEventWatch() {
        _batch.events.reserve(kMostEvents);
    }

    const TableEventBatch& TableEventWatch::Follow(const Match& match, const TableSession& session) {
        BeginBatch();
        const HandModel& hand = match.Hand();
        const Vector<HandMove>& moves = hand.Moves();
        const HandKey key{&session, session.StartCount(), match.HandsPlayed(), match.History().size()};
        // Asked before the key moves: the settlement of the last hand ends the match and changes the hand key at once
        const bool matchEnded = _key && _key->session == key.session && _key->starts == key.starts && _phase == MatchPhase::InHand && match.GetPhase() == MatchPhase::Finished;
        if (!_key || *_key != key || moves.size() < _movesSeen) {
            _batch.newTable = true;
            _key = key;
            _movesSeen = moves.size();
            _pending.reset();
            _wonSeen = IsWon(hand);
        } else {
            SettlePendingKong(hand);
            for (; _movesSeen < moves.size(); ++_movesSeen) {
                TakeMove(hand, moves[_movesSeen]);
            }
            if (!_wonSeen && IsWon(hand)) {
                _wonSeen = true;
                _batch.events.push_back({.kind = TableEventKind::Win, .seat = hand.Result()->winner});
            }
        }
        if (matchEnded) {
            TakeMatchEnd(match, session);
        }
        _phase = match.GetPhase();
        return _batch;
    }

    void TableEventWatch::Forget() {
        BeginBatch();
        _batch.newTable = true;
        _key.reset();
        _pending.reset();
        _movesSeen = 0;
        _wonSeen = false;
        _phase = MatchPhase::NotStarted;
    }

    void TableEventWatch::BeginBatch() {
        ++_batch.serial;
        _batch.newTable = false;
        _batch.events.clear();
    }

    void TableEventWatch::TakeMove(const HandModel& hand, const HandMove& move) {
        switch (move.kind) {
            case MoveKind::Discard:
                break;
            case MoveKind::ClaimChow:
                _batch.events.push_back({.kind = TableEventKind::Chow, .seat = move.seat, .meld = move.meld});
                break;
            case MoveKind::ClaimPung:
                _batch.events.push_back({.kind = TableEventKind::Pung, .seat = move.seat, .meld = move.meld, .dragon = DragonOf(move.tile)});
                break;
            case MoveKind::ClaimKong:
                _batch.events.push_back({.kind = TableEventKind::Kong, .seat = move.seat, .meld = move.meld, .dragon = DragonOf(move.tile)});
                break;
            case MoveKind::ConcealedKong:
                // Neither the move nor the meld is asked for the tile: it lies face down
                _batch.events.push_back({.kind = TableEventKind::Kong, .seat = move.seat, .meld = move.meld});
                break;
            case MoveKind::UpgradeKong:
                _pending = PendingKong{move.seat, move.meld, move.tile};
                SettlePendingKong(hand);
                break;
        }
    }

    void TableEventWatch::SettlePendingKong(const HandModel& hand) {
        if (!_pending) {
            return;
        }
        const Vector<Meld>& melds = hand.GetHand(_pending->seat).melds;
        if (_pending->meld >= 0 && _pending->meld < static_cast<int>(melds.size()) && melds[static_cast<size_t>(_pending->meld)].kind == MeldKind::Kong) {
            _batch.events.push_back({.kind = TableEventKind::Kong, .seat = _pending->seat, .meld = _pending->meld, .dragon = DragonOf(_pending->tile)});
            _pending.reset();
        } else if (hand.GetPhase() == Phase::Finished) {
            _pending.reset();
        }
    }

    void TableEventWatch::TakeMatchEnd(const Match& match, const TableSession& session) {
        const SeatScores& scores = match.Scores();
        const Array<Seat, kSeatCount> standings = match.Standings();
        const auto cameFirst = [&](Seat seat) { return IsSeat(seat) && scores[seat] == scores[standings.front()] && session.KindOf(seat) == SeatKind::Person; };
        Seat winner = session.Viewer();
        if (!cameFirst(winner)) {
            const auto found = eastl::find_if(standings.begin(), standings.end(), cameFirst);
            if (found == standings.end()) {
                return;
            }
            winner = *found;
        }
        _batch.events.push_back({.kind = TableEventKind::MatchWon, .seat = winner});
    }

}  // namespace BECore::Mahjong
