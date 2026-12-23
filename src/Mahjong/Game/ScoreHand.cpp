#include "ScoreHand.h"

#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreTable.h>

namespace BECore::Mahjong {

    namespace {

        int CopiesInMeld(const Meld& meld, Tile tile) noexcept {
            if (meld.concealed) {
                return 0;
            }
            switch (meld.kind) {
                case MeldKind::Chow: {
                    const Array<Tile, kTilesPerSet> members = ChowTiles(meld.first);
                    return static_cast<int>(eastl::count_if(members.begin(), members.end(), [tile](Tile member) { return SameKind(member, tile); }));
                }
                case MeldKind::Pung:
                    return SameKind(meld.first, tile) ? kTilesPerSet : 0;
                case MeldKind::Kong:
                    return SameKind(meld.first, tile) ? kCopiesPerTile : 0;
            }
            return 0;
        }

        /// Every claim and kong leaves a meld, so this also holds for a hand rebuilt without its moves.
        bool HasAnyMeld(const HandModel& model) noexcept {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (!model.GetHand(seat).melds.empty()) {
                    return true;
                }
            }
            return false;
        }

        /// The facts of `win` that the play before it says (`ScoreHandFacts`), from the model's public data.
        void SetTimingFacts(const HandModel& model, const HandResult& win, ScoreInput& input) {
            const Vector<HandMove>& moves = model.Moves();
            // A claim or a kong: it ends the first turn of the hand and the turn after a declaration.
            const auto isCall = [](const HandMove& move) { return move.kind != MoveKind::Discard; };
            input.lastDiscard = win.source == WinSource::Discard && model.GetWall().LiveCount() == 0;
            input.firstTurn = win.source == WinSource::SelfDraw && input.hand.discardCount == 0 && !HasAnyMeld(model);

            const Seat winner = win.winner;
            const auto declaring = eastl::find_if(moves.begin(), moves.end(), [winner](const HandMove& move) { return move.seat == winner && move.declaredCalling; });
            if (declaring == moves.end()) {
                return;
            }
            input.doubleCalling = input.hand.callingAtDiscardCount == 0 && eastl::none_of(moves.begin(), declaring, isCall);
            auto last = moves.end();
            // The added kong this win robs is never made, so it ends nothing. A robbed concealed kong has no move, and an added kong
            // before it was completed: its meld is a pung no more.
            if (const HandMove& newest = moves.back(); win.source == WinSource::RobbedKong && newest.kind == MoveKind::UpgradeKong) {
                const Vector<Meld>& melds = model.GetHand(newest.seat).melds;
                if (static_cast<size_t>(newest.meld) < melds.size() && melds[newest.meld].kind == MeldKind::Pung) {
                    --last;
                }
            }
            input.ippatsu = eastl::none_of(declaring + 1, last, [winner, &isCall](const HandMove& move) { return isCall(move) || move.seat == winner; });
        }

        /// The seat whose tile made the set number `sets` of the kind `isKind` among `melds`, in the order made; `kNoSeat` when there
        /// are fewer, or that set is a concealed kong.
        Seat FeederOfSet(const Vector<Meld>& melds, bool (Tile::*isKind)() const noexcept, int sets) noexcept {
            int found = 0;
            for (const Meld& meld : melds) {
                if ((meld.first.*isKind)() && ++found == sets) {
                    return meld.concealed ? kNoSeat : meld.from;
                }
            }
            return kNoSeat;
        }

        bool HasLine(const ScoreBreakdown& breakdown, ScoreKind kind) noexcept {
            return eastl::any_of(breakdown.lines.begin(), breakdown.lines.end(), [kind](const ScoreLine& line) { return line.kind == kind; });
        }

        /// The seat liable for the hand of `winner`, scored as `breakdown` (`RuleSet::liability`): read from its melds alone.
        Seat LiableSeat(const HandModel& model, Seat winner, const ScoreBreakdown& breakdown) noexcept {
            constexpr int kDragonSets = 3;
            constexpr int kWindSets = 4;
            const Vector<Meld>& melds = model.GetHand(winner).melds;
            if (!model.GetSettings().rules.liability) {
                return kNoSeat;
            }
            if (HasLine(breakdown, ScoreKind::BigThreeDragons)) {
                return FeederOfSet(melds, &Tile::IsDragon, kDragonSets);
            }
            return HasLine(breakdown, ScoreKind::BigFourWinds) ? FeederOfSet(melds, &Tile::IsWind, kWindSets) : kNoSeat;
        }

        /// Who owes a stake and what lies on the table.
        TableMoney MakeTableMoney(const HandModel& model, Seat liable) {
            TableMoney money;
            money.liable = liable;
            money.tableStakes = model.TableStakes();
            money.honba = model.Honba();
            const Optional<HandResult>& result = model.Result();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                // A hand that is not finished moves nothing.
                money.paysStake[seat] = result.has_value() && model.GetHand(seat).callingDeclared && !IsStakeVoided(model, seat);
            }
            return money;
        }

        /// Whether `seat` has discarded terminals and honours only and all of them still lie in the pile: none was claimed.
        bool IsNagashi(const HandModel& model, Seat seat) noexcept {
            const int discarded = model.GetHand(seat).discardCount;
            const auto untaken = eastl::count_if(model.Discards().begin(), model.Discards().end(),
                                                 [seat](const DiscardEntry& entry) { return entry.seat == seat && (entry.tile.IsTerminal() || entry.tile.IsHonour()); });
            return discarded > 0 && untaken == discarded;
        }

        /// Whether the hand of `seat`, as it stands, waits for a tile.
        bool IsSeatWaiting(const HandModel& model, Seat seat) {
            const PlayerHand& hand = model.GetHand(seat);
            return IsWaiting(CountTiles(hand.concealed), static_cast<int>(hand.melds.size()), CountMeldTiles(hand.melds), model.GetSettings().rules.sevenPairsAnySuits);
        }

        /// What a drawn wall moves: nagashi mangan when a seat holds it, else the tenpai payments.
        void SettleDrawnWall(const HandModel& model, HandSettlement& settlement) {
            const RuleSet& rules = model.GetSettings().rules;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                settlement.waiting[seat] = (rules.drawPool > 0 || rules.dealerRepeats) && IsSeatWaiting(model, seat);
                settlement.nagashi[seat] = rules.nagashiScore > 0 && IsNagashi(model, seat);
            }
            if (eastl::any_of(settlement.nagashi.begin(), settlement.nagashi.end(), [](bool paid) { return paid; })) {
                SettleNagashi(settlement.nagashi, settlement.east, rules, settlement.deltas);
            } else {
                SettleDrawPool(settlement.waiting, rules, settlement.deltas);
            }
        }

        /// What the score of `seat` reads from the hand and the table, win or no win.
        ScoreInput MakeSeatInput(const HandModel& model, Seat seat) {
            ScoreInput input;
            input.hand = model.GetHand(seat);
            input.seatWind = model.SeatWind(seat);
            input.roundWind = model.RoundWind();
            input.limit = model.GetSettings().limit;
            input.rules = model.GetSettings().rules;
            return input;
        }

    }  // namespace

    int CountVisibleCopies(const HandModel& model, Tile winningTile) noexcept {
        int copies = static_cast<int>(eastl::count_if(model.Discards().begin(), model.Discards().end(), [winningTile](const DiscardEntry& entry) { return SameKind(entry.tile, winningTile); }));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            for (const Meld& meld : model.GetHand(seat).melds) {
                copies += CopiesInMeld(meld, winningTile);
            }
        }
        return copies;
    }

    bool IsStakeVoided(const HandModel& model, Seat seat) noexcept {
        const Optional<HandResult>& result = model.Result();
        const bool onDiscard = result.has_value() && (result->kind == ResultKind::Win || result->draw == DrawnKind::ThreeWins) && result->source == WinSource::Discard;
        const PlayerHand& hand = model.GetHand(seat);
        return onDiscard && result->from == seat && hand.discardCount == hand.callingAtDiscardCount + 1;
    }

    ScoreInput MakeWinInput(const HandModel& model, const HandResult& win) {
        ScoreInput input = MakeSeatInput(model, win.winner);
        input.won = true;
        input.result = win;
        input.visibleWinningTileCopies = CountVisibleCopies(model, win.winningTile);
        input.doraIndicators = model.OpenDoraIndicators();
        if (input.hand.callingDeclared) {
            input.uraIndicators = model.UraIndicators();
        }
        SetTimingFacts(model, win, input);
        // With the tiles of a waiting hand only, the winner has not taken the tile: a claim that is asked about, whose discard is
        // still in the pile.
        if (static_cast<int>(input.hand.concealed.size()) + kTilesPerSet * static_cast<int>(input.hand.melds.size()) == kDealtTiles) {
            input.hand.AddConcealed(win.winningTile);
            // A further winner of a finished hand: the tile has left the pile with the first one.
            if (win.source == WinSource::Discard && model.GetPhase() != Phase::Finished) {
                --input.visibleWinningTileCopies;
            }
        }
        return input;
    }

    int HandScoreOf(const SeatScores& scores, Seat east, const HandResult& result, Seat winner, const RuleSet& rules) {
        if (ScoreUnitOf(rules) != ScoreUnit::Han) {
            return scores[winner];
        }
        return Settle(scores, {.winner = winner, .east = east, .from = result.from, .source = result.source}, rules)[winner];
    }

    HandSettlement SettleHand(const HandModel& finished) {
        const Optional<HandResult>& result = finished.Result();
        HandSettlement settlement;
        settlement.kind = result.has_value() ? result->kind : ResultKind::Drawn;
        settlement.winner = settlement.kind == ResultKind::Win ? result->winner : kNoSeat;
        settlement.east = finished.East();
        settlement.roundWind = finished.RoundWind();
        if (result.has_value()) {
            settlement.alsoWon = result->alsoWon;
            settlement.draw = result->draw;
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (settlement.winner == seat || settlement.alsoWon[seat]) {
                HandResult win = *result;
                win.winner = seat;
                settlement.breakdowns[seat] = ScoreSeat(MakeWinInput(finished, win));
            } else {
                settlement.breakdowns[seat] = ScoreSeat(MakeSeatInput(finished, seat));
            }
            settlement.scores[seat] = settlement.breakdowns[seat].score;
        }
        HandEnding ending{.winner = settlement.winner, .east = settlement.east};
        if (result.has_value()) {
            ending.from = result->from;
            ending.source = result->source;
        }
        const RuleSet& rules = finished.GetSettings().rules;
        settlement.deltas = Settle(settlement.scores, ending, rules);
        if (result.has_value() && result->kind == ResultKind::Drawn && result->draw == DrawnKind::Exhaustive) {
            SettleDrawnWall(finished, settlement);
        }
        const Seat liable = IsSeat(settlement.winner) ? LiableSeat(finished, settlement.winner, settlement.breakdowns[settlement.winner]) : kNoSeat;
        SettleLiability(liable, ending, settlement.deltas);
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (!settlement.alsoWon[seat]) {
                continue;
            }
            HandEnding further = ending;
            further.winner = seat;
            SeatScores paid = Settle(settlement.scores, further, rules);
            SettleLiability(LiableSeat(finished, seat, settlement.breakdowns[seat]), further, paid);
            for (Seat other = 0; other < kSeatCount; ++other) {
                settlement.deltas[other] += paid[other];
            }
        }
        settlement.stakesLeft = SettleTableMoney(MakeTableMoney(finished, liable), ending, rules, settlement.deltas);
        return settlement;
    }

}  // namespace BECore::Mahjong
