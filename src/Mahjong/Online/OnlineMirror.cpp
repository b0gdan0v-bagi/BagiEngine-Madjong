#include "OnlineMirror.h"

#include <Mahjong/Game/TileSet.h>

namespace BECore::Mahjong {

    namespace {

        /// A count of a table made by hand, not read (`ReadOnlineView` refuses these), cannot make a copy bigger than the rules' own.
        int Bounded(int count, int most) {
            return eastl::clamp(count, 0, most);
        }

        /// The view says null for what a concealed kong has not: a discarder and a claimed tile.
        Meld Normalized(Meld meld) {
            if (meld.concealed) {
                meld.from = 0;
                meld.claimed = Tile{};
            }
            return meld;
        }

        bool Finished(const OnlineTable& table) {
            return table.phase != SessionPhase::Playing && table.result.has_value();
        }

        /// After the hand all four seats' melds are public; while it is played another seat's concealed kongs are face down unless the
        /// rules lay them open.
        void MeldsOf(const OnlineTable& table, Seat seat, Vector<Meld>& out) {
            out.clear();
            const size_t index = static_cast<size_t>(seat);
            if (Finished(table)) {
                for (const Meld& meld : table.result->seats[index].melds) {
                    out.push_back(Normalized(meld));
                }
                return;
            }
            const OnlineSeat& shown = table.seats[index];
            for (const Meld& meld : shown.melds) {
                out.push_back(Normalized(meld));
            }
            if (seat == table.seat) {
                return;
            }
            // After the open melds either way, so that a `HandMove::meld` of a kong stays where the tracker says.
            if (!shown.shownKongs.empty()) {
                for (const Meld& meld : shown.shownKongs) {
                    out.push_back(Normalized(meld));
                }
                return;
            }
            for (int kong = 0; kong < Bounded(shown.concealedKongs, kViewMaxMelds); ++kong) {
                out.push_back(MakeHiddenKong());
            }
        }

        /// What `PlayerHand::discardedKinds` holds under furiten, from public data: the pile and the discards that open melds claimed.
        void FillDiscardedKinds(HandState& hand) {
            for (PlayerHand& tiles : hand.hands) {
                tiles.discardedKinds = {};
            }
            if (!hand.settings.rules.furiten) {
                return;
            }
            const auto count = [&hand](Seat seat, Tile tile) {
                if (IsSeat(seat) && tile.IsPlayable()) {
                    ++hand.hands[static_cast<size_t>(seat)].discardedKinds[tile.Id()];
                }
            };
            for (const DiscardEntry& entry : hand.discards) {
                count(entry.seat, entry.tile);
            }
            for (const PlayerHand& tiles : hand.hands) {
                for (const Meld& meld : tiles.melds) {
                    if (meld.fromDiscard) {
                        count(meld.from, meld.claimed);
                    }
                }
            }
        }

        /// How the finished hand of `result` ended, as much of the settlement as the match moves on by.
        void FillOutcome(const OnlineResult& result, HandSettlement& out) {
            out.kind = result.kind;
            out.winner = result.winner;
            out.alsoWon = result.alsoWon;
            out.draw = result.draw;
            out.waiting = result.waiting;
        }

        int TilesOutsideTheWall(const DisplayState& state, const OnlineTable& table) {
            int outside = static_cast<int>(table.discards.size());
            for (const PlayerHand& hand : state.hand.hands) {
                outside += static_cast<int>(hand.concealed.size() + hand.bonus.size());
                for (const Meld& meld : hand.melds) {
                    outside += MeldTileCount(meld.kind);
                }
            }
            return outside;
        }

        Seat WaitedSeat(const OnlineTable& table) {
            if (table.phase != SessionPhase::Playing || !IsSeat(table.turn.current)) {
                return kNoSeat;
            }
            if (table.turn.phase == Phase::Discard) {
                return table.turn.current;
            }
            for (int step = 1; step < kSeatCount; ++step) {
                const Seat seat = (table.turn.current + step) % kSeatCount;
                if (seat != table.seat) {
                    return seat;
                }
            }
            return kNoSeat;
        }

        bool HasWindowAction(const OnlineTable& table) {
            for (const ControlAction& action : table.actions) {
                if (!action.nextHand && (action.hand.kind == ActionKind::Pass || action.hand.kind == ActionKind::Claim)) {
                    return true;
                }
            }
            return false;
        }

    }  // namespace

    void DisplayMelds(const OnlineTable& table, Seat seat, Vector<Meld>& out) {
        out.clear();
        if (IsSeat(seat)) {
            MeldsOf(table, seat, out);
        }
    }

    void MakeDisplayState(const OnlineTable& table, const OnlineLobby& lobby, DisplayState& out) {
        const bool over = Finished(table);
        HandState& hand = out.hand;

        hand.settings = MahjongSettings{};
        if (table.rules != nullptr) {
            ApplyPreset(hand.settings, *table.rules);
        }
        hand.settings.handsPerMatch = table.handsTotal;
        hand.seatWinds = MakeSeatWinds(table.east);
        hand.roundWind = table.roundWind;
        hand.east = table.east;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const size_t index = static_cast<size_t>(seat);
            const OnlineSeat& shown = table.seats[index];
            PlayerHand& tiles = hand.hands[index];
            tiles.concealed.clear();
            tiles.bonus.clear();
            if (over) {
                const OnlineResultSeat& result = table.result->seats[index];
                tiles.concealed.assign(result.concealed.begin(), result.concealed.end());
                tiles.bonus.assign(result.bonus.begin(), result.bonus.end());
            } else {
                if (seat == table.seat) {
                    tiles.concealed.assign(table.hand.begin(), table.hand.end());
                } else {
                    tiles.concealed.assign(static_cast<size_t>(Bounded(shown.concealedCount, kViewMaxConcealed)), Tile{});
                }
                tiles.bonus.assign(shown.bonus.begin(), shown.bonus.end());
            }
            MeldsOf(table, seat, tiles.melds);
            tiles.callingDeclared = shown.calling;
            tiles.discardCount = Bounded(shown.discardCount, kViewMaxPile);
            // A void declaration reads as one made with the last discard (`IsStakeVoided`), so it has no stick.
            const bool voided = over && table.result->voidedStake == seat;
            tiles.callingAtDiscardCount = voided ? eastl::max(0, tiles.discardCount - 1) : tiles.discardCount;
            // All the viewer is told of furiten; with it `IsFuriten` says what the server does, also without the drawn tile.
            tiles.passedWin = seat == table.seat && table.furiten;
            const int stake = hand.settings.rules.callingStake;
            hand.shortOfStake[index] = stake > 0 && shown.score < stake;
        }
        hand.honba = table.honba;
        hand.tableStakes = table.tableStakes;

        hand.discards.assign(table.discards.begin(), table.discards.end());
        FillDiscardedKinds(hand);
        hand.phase = over || table.phase != SessionPhase::Playing ? Phase::Finished : table.turn.phase;
        hand.current = hand.phase == Phase::Finished ? table.east : table.turn.current;
        hand.drawnTile = Tile{};
        hand.drawnLoose = false;
        hand.claimStatus = {};
        hand.claims = {};
        hand.pendingTile = Tile{};
        if (hand.phase == Phase::Claim || hand.phase == Phase::RobKong) {
            hand.pendingTile = table.turn.pendingTile;
            const bool windowAction = HasWindowAction(table);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat != hand.current) {
                    hand.claimStatus[static_cast<size_t>(seat)] = seat == table.seat && windowAction ? ClaimStatus::Waiting : ClaimStatus::Passed;
                }
            }
        }
        hand.result.reset();
        if (over) {
            hand.result = HandResultOf(*table.result);
        } else if (hand.phase == Phase::Finished) {
            hand.result = HandResult{};
        }
        hand.lastWindow.reset();
        hand.windowSerial = 0;

        const WallShape shape = WallShapeOf(hand.settings.rules);
        const int live = Bounded(table.wall, kViewMaxPile);
        const int setSize = static_cast<int>(hand.settings.flowers ? kTileSetSizeWithBonus : kTileSetSize);
        const int reserve = eastl::clamp(setSize - TilesOutsideTheWall(out, table) - live - static_cast<int>(shape.dead), 0, static_cast<int>(shape.reserve));
        hand.live.assign(static_cast<size_t>(live), Tile{});
        hand.loose.assign(static_cast<size_t>(reserve), Tile{});
        hand.dead.assign(shape.dead, Tile{});
        // The dead wall of the rules with indicators holds them first and the ura under them (`kDoraWallShape`).
        hand.openIndicators = static_cast<int>(table.doraIndicators.size());
        hand.pendingIndicators = 0;
        const auto lay = [&hand](const DoraIndicators& indicators, size_t first) {
            for (size_t i = 0; i < indicators.size() && first + i < hand.dead.size(); ++i) {
                hand.dead[first + i] = indicators[i];
            }
        };
        lay(table.doraIndicators, 0);
        if (over) {
            lay(table.result->uraIndicators, kMostDoraIndicators);
        }

        out.settings = hand.settings;
        out.matchOver = table.phase == SessionPhase::MatchOver;
        out.handsPlayed = table.handsPlayed;
        // After the last hand `Match::East()` is the dealer of the hand that would come next, the view's `east` the last hand's.
        out.east = table.east;
        if (out.matchOver && over) {
            HandSettlement last;
            FillOutcome(*table.result, last);
            out.east = NextProgress(MatchProgress{table.handsPlayed, table.east}, last, hand.settings).east;
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const size_t index = static_cast<size_t>(seat);
            const OnlineLobbySeat& lobbySeat = lobby.seats[index];
            out.scores[index] = table.seats[index].score;
            out.seats[index] = lobbySeat.kind == BECore::SeatKind::Human ? SeatKind::Person : SeatKind::Computer;
            out.names[index].assign(lobbySeat.name);
        }
        out.levels = UniformLevels(kDefaultLevel);
        out.viewer = table.seat;
        out.actor = table.actions.empty() ? WaitedSeat(table) : table.seat;
    }

    DisplayState MakeDisplayState(const OnlineTable& table, const OnlineLobby& lobby) {
        DisplayState state;
        MakeDisplayState(table, lobby, state);
        return state;
    }

    void SettlementOf(const OnlineTable& table, HandSettlement& out) {
        out.kind = ResultKind::Drawn;
        out.winner = kNoSeat;
        out.alsoWon = {};
        out.draw = DrawnKind::Exhaustive;
        out.waiting = {};
        out.nagashi = {};
        out.stakesLeft = 0;
        out.east = table.east;
        out.roundWind = table.roundWind;
        out.scores = {};
        out.deltas = {};
        for (ScoreBreakdown& breakdown : out.breakdowns) {
            breakdown.ClearKeepingCapacity();
        }
        if (!table.result) {
            return;
        }
        const OnlineResult& result = *table.result;
        FillOutcome(result, out);
        out.nagashi = result.nagashi;
        out.stakesLeft = result.stakesLeft;
        out.scores = result.scores;
        out.deltas = result.deltas;
        // The reader leaves the other seats' empty.
        out.breakdowns = result.breakdowns;
    }

    HandSettlement SettlementOf(const OnlineTable& table) {
        HandSettlement settlement;
        SettlementOf(table, settlement);
        return settlement;
    }

    void ShowOnlineTable(Match& match, TableSession& session, const DisplayState& state, bool newTable) {
        match.ShowRemote(state.settings, state.matchOver ? MatchPhase::Finished : MatchPhase::InHand, state.handsPlayed, state.east, state.scores, HandModel::ForDisplay(state.hand));
        session.ShowRemote(state.seats, state.levels, state.names, state.viewer, state.actor, newTable);
    }

    TableKey KeyOf(const OnlineTable& table) {
        return TableKey{true, table.handsPlayed, table.east, table.seat, table.version, table.phase, table.wall, table.honba};
    }

    bool IsAnotherTable(const TableKey& before, const TableKey& now) {
        if (!before.valid) {
            return true;
        }
        // The settlement of the last hand counts it (`handsPlayed` moves) and leaves the same hand on show.
        const bool matchEnded = before.phase == SessionPhase::HandOver && now.phase == SessionPhase::MatchOver && before.handsPlayed + 1 == now.handsPlayed;
        // A dealer that repeats keeps the count and the seat of East; under honba its next hand has one more, or none again.
        if ((before.handsPlayed != now.handsPlayed && !matchEnded) || before.east != now.east || before.honba != now.honba || before.seat != now.seat || now.version < before.version ||
            now.wall > before.wall) {
            return true;
        }
        return before.phase != SessionPhase::Playing && now.phase == SessionPhase::Playing;
    }

    void MoveTracker::Reset() {
        _moves.clear();
        _key = TableKey{};
    }

    void MoveTracker::Take(const OnlineTable& table, Snapshot& into) {
        into.pile.assign(table.discards.begin(), table.discards.end());
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const size_t index = static_cast<size_t>(seat);
            into.open[index].clear();
            into.concealedKongs[index] = 0;
            MeldsOf(table, seat, _melds);
            for (const Meld& meld : _melds) {
                if (meld.concealed) {
                    ++into.concealedKongs[index];
                } else {
                    into.open[index].push_back(meld);
                }
            }
            into.calling[index] = table.seats[index].calling;
        }
    }

    const Vector<HandMove>& MoveTracker::Follow(const OnlineTable& table) {
        const TableKey now = KeyOf(table);
        if (IsAnotherTable(_key, now)) {
            _moves.clear();
            Take(table, _before);
        } else if (now.version != _key.version) {
            if (Explain(table)) {
                _moves.insert(_moves.end(), _step.begin(), _step.end());
            }
            _before = _now;
        }
        _key = now;
        return _moves;
    }

    bool MoveTracker::Explain(const OnlineTable& table) {
        _step.clear();
        Take(table, _now);
        const Snapshot& before = _before;
        const Snapshot& now = _now;

        // The pile: a common prefix stayed, at most the claimed discard left, the rest is new.
        size_t kept = 0;
        while (kept < before.pile.size() && kept < now.pile.size() && before.pile[kept].tile == now.pile[kept].tile && before.pile[kept].seat == now.pile[kept].seat) {
            ++kept;
        }
        const size_t gone = before.pile.size() - kept;
        if (gone > 1) {
            return false;
        }

        // The melds: new ones are appended, a pung may have become a kong, none vanishes.
        struct SeatChange {
            Vector<size_t> upgraded;
            size_t firstNewOpen = 0;
            int newConcealed = 0;
        };
        Array<SeatChange, kSeatCount> changes;
        int claims = 0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const size_t index = static_cast<size_t>(seat);
            const Vector<Meld>& was = before.open[index];
            const Vector<Meld>& is = now.open[index];
            if (is.size() < was.size() || now.concealedKongs[index] < before.concealedKongs[index]) {
                return false;
            }
            for (size_t meld = 0; meld < was.size(); ++meld) {
                if (is[meld].kind == MeldKind::Kong && was[meld].kind == MeldKind::Pung) {
                    changes[index].upgraded.push_back(meld);
                } else if (is[meld].kind != was[meld].kind || is[meld].first != was[meld].first) {
                    return false;
                }
            }
            changes[index].firstNewOpen = was.size();
            changes[index].newConcealed = now.concealedKongs[index] - before.concealedKongs[index];
            for (size_t meld = was.size(); meld < is.size(); ++meld) {
                ++claims;
            }
        }

        // The claim that took the last discard.
        Optional<HandMove> claim;
        if (gone == 1) {
            const DiscardEntry& taken = before.pile.back();
            for (Seat seat = 0; seat < kSeatCount && !claim; ++seat) {
                const size_t index = static_cast<size_t>(seat);
                for (size_t meld = changes[index].firstNewOpen; meld < now.open[index].size(); ++meld) {
                    const Meld& laid = now.open[index][meld];
                    if (laid.fromDiscard && laid.claimed == taken.tile && laid.from == taken.seat) {
                        HandMove move;
                        move.kind = laid.kind == MeldKind::Chow ? MoveKind::ClaimChow : (laid.kind == MeldKind::Pung ? MoveKind::ClaimPung : MoveKind::ClaimKong);
                        move.seat = seat;
                        move.tile = laid.claimed;
                        move.from = laid.from;
                        move.meld = static_cast<int>(meld);
                        claim = move;
                        --claims;
                        changes[index].firstNewOpen = meld + 1;
                        break;
                    }
                }
            }
            const bool wonOnIt = table.result.has_value() && table.result->kind == ResultKind::Win && table.result->source == WinSource::Discard;
            if (!claim && !wonOnIt) {
                return false;
            }
        }
        if (claims != 0) {
            return false;
        }

        // The order of the moves: the claim, then for each new discard the kongs of its seat before it, then the kongs that are left.
        Array<Vector<int>, kSeatCount> openAt;
        Array<Vector<int>, kSeatCount> concealedAt;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            MeldsOf(table, seat, _melds);
            for (size_t position = 0; position < _melds.size(); ++position) {
                (_melds[position].concealed ? concealedAt : openAt)[static_cast<size_t>(seat)].push_back(static_cast<int>(position));
            }
        }
        const auto indexOf = [](const Vector<int>& positions, size_t number) { return number < positions.size() ? positions[number] : kNoMeld; };
        const auto emitKongs = [&](Seat seat) {
            const size_t index = static_cast<size_t>(seat);
            SeatChange& change = changes[index];
            for (const size_t meld : change.upgraded) {
                const Meld& grown = now.open[index][meld];
                HandMove move;
                move.kind = MoveKind::UpgradeKong;
                move.seat = seat;
                move.tile = grown.red && !before.open[index][meld].red ? Tile::RedFive(grown.first.Suit()) : grown.first;
                move.meld = indexOf(openAt[index], meld);
                _step.push_back(move);
            }
            change.upgraded.clear();
            const size_t firstConcealed = concealedAt[index].size() - static_cast<size_t>(change.newConcealed);
            for (int kong = 0; kong < change.newConcealed; ++kong) {
                HandMove move;
                move.kind = MoveKind::ConcealedKong;
                move.seat = seat;
                move.meld = indexOf(concealedAt[index], firstConcealed + static_cast<size_t>(kong));
                _step.push_back(move);
            }
            change.newConcealed = 0;
        };
        // The claim's meld was found among the open ones; its place in the display list differs when an own concealed kong lies before it.
        if (claim) {
            claim->meld = indexOf(openAt[static_cast<size_t>(claim->seat)], static_cast<size_t>(claim->meld));
            _step.push_back(*claim);
        }
        // A declaration turned on in this step belongs to the one discard of its seat; with two it cannot be told which, so none is marked.
        Array<int, kSeatCount> discardsHere{};
        for (size_t entry = kept; entry < now.pile.size(); ++entry) {
            if (IsSeat(now.pile[entry].seat)) {
                ++discardsHere[static_cast<size_t>(now.pile[entry].seat)];
            }
        }
        // A kong comes before the discard that ends its turn. The seat whose turn is still on (or that won with the kong) has made no
        // discard after it: it can have none in the step; any other seat has exactly one. With more, the kong may lie before any of
        // them (the step is several turns of the seat) and nothing is said.
        const Seat midTurn = table.result.has_value() ? table.result->winner : (table.turn.phase == Phase::Discard ? table.turn.current : kNoSeat);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const size_t index = static_cast<size_t>(seat);
            if (!changes[index].upgraded.empty() || changes[index].newConcealed > 0) {
                if (discardsHere[index] != (seat == midTurn ? 0 : 1)) {
                    return false;
                }
            }
        }
        for (size_t entry = kept; entry < now.pile.size(); ++entry) {
            const Seat seat = now.pile[entry].seat;
            if (!IsSeat(seat)) {
                return false;
            }
            const size_t index = static_cast<size_t>(seat);
            emitKongs(seat);
            HandMove move;
            move.kind = MoveKind::Discard;
            move.seat = seat;
            move.tile = now.pile[entry].tile;
            move.declaredCalling = now.calling[index] && !before.calling[index] && discardsHere[index] == 1;
            _step.push_back(move);
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            emitKongs(seat);
        }
        return true;
    }

}  // namespace BECore::Mahjong
