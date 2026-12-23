#include "ComputerView.h"

#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/Score.h>

namespace BECore::Mahjong {

    namespace {

        void AddCounts(TileCounts& into, const TileCounts& more) noexcept {
            for (uint8_t id = 0; id < kKindCount; ++id) {
                into[id] = static_cast<uint8_t>(into[id] + more[id]);
            }
        }

        PublicSeat MakePublicSeat(const PlayerHand& hand, bool shownConcealedKong) {
            PublicSeat info;
            for (const Meld& meld : hand.melds) {
                if (meld.concealed) {
                    ++info.concealedKongs;
                    if (shownConcealedKong) {
                        info.shownKongs.push_back(meld);
                    }
                } else {
                    info.openMelds.push_back(meld);
                }
            }
            info.bonus = hand.bonus;
            info.bonusCount = static_cast<int>(info.bonus.size());
            info.discardCount = hand.discardCount;
            info.callingDeclared = hand.callingDeclared;
            return info;
        }

        void SeeRed(Array<bool, kSuitCount>& red, Tile tile) noexcept {
            if (tile.IsRed()) {
                red[SuitIndex(tile.Suit())] = true;
            }
        }

        void SeeRed(Array<bool, kSuitCount>& red, const Vector<Meld>& melds) noexcept {
            for (const Meld& meld : melds) {
                if (meld.red) {
                    red[SuitIndex(meld.first.Suit())] = true;
                }
            }
        }

        /// The copies `seat` sees, and in `red` the red fives among them: see `TableView`.
        TileCounts CountVisible(const HandModel& model, Seat seat, const Array<PublicSeat, kSeatCount>& seats, Array<bool, kSuitCount>& red) {
            const PlayerHand& own = model.GetHand(seat);
            TileCounts visible = CountTiles(own.concealed);
            AddCounts(visible, CountMeldTiles(own.melds));
            for (const Tile tile : own.concealed) {
                SeeRed(red, tile);
            }
            SeeRed(red, own.melds);
            for (Seat other = 0; other < kSeatCount; ++other) {
                if (other != seat) {
                    AddCounts(visible, CountMeldTiles(seats[other].openMelds));
                    SeeRed(red, seats[other].openMelds);
                    AddCounts(visible, CountMeldTiles(seats[other].shownKongs));
                    SeeRed(red, seats[other].shownKongs);
                }
            }
            for (const DiscardEntry& entry : model.Discards()) {
                if (entry.tile.IsPlayable()) {
                    ++visible[entry.tile.Id()];
                    SeeRed(red, entry.tile);
                }
            }
            for (const Tile indicator : model.OpenDoraIndicators()) {
                if (indicator.IsPlayable()) {
                    ++visible[indicator.Id()];
                    SeeRed(red, indicator);
                }
            }
            const Tile pending = model.PendingTile();
            if (model.GetPhase() == Phase::RobKong && model.CurrentSeat() != seat && pending.IsPlayable()) {
                ++visible[pending.Id()];
                SeeRed(red, pending);
            }
            return visible;
        }

        /// `discardedKinds` and `passedKinds` of every seat from the log of the hand: a discard with `declaredCalling` starts the "after"
        /// of its seat (claims and kongs are not discards).
        void FillDiscardHistory(const HandModel& model, Array<PublicSeat, kSeatCount>& seats) {
            Array<bool, kSeatCount> declared{};
            for (const HandMove& move : model.Moves()) {
                if (move.kind != MoveKind::Discard || !move.tile.IsPlayable()) {
                    continue;
                }
                for (Seat other = 0; other < kSeatCount; ++other) {
                    if (other != move.seat && declared[other]) {
                        ++seats[other].passedKinds[move.tile.Id()];
                    }
                }
                ++seats[move.seat].discardedKinds[move.tile.Id()];
                if (move.declaredCalling) {
                    declared[move.seat] = true;
                }
            }
        }

    }  // namespace

    TableView MakeTableView(const HandModel& model, Seat seat) {
        BE_PROFILE_SCOPE("Computer::TableView");
        TableView view;
        if (!IsSeat(seat)) {
            return view;
        }
        view.seat = seat;
        view.phase = model.GetPhase();
        view.currentSeat = model.CurrentSeat();
        view.pendingTile = model.PendingTile();
        view.seatWind = model.SeatWind(seat);
        view.roundWind = model.RoundWind();
        view.own = model.GetHand(seat);
        for (Seat other = 0; other < kSeatCount; ++other) {
            view.seats[other] = MakePublicSeat(model.GetHand(other), model.GetSettings().rules.shownConcealedKong);
        }
        FillDiscardHistory(model, view.seats);
        if (model.GetSettings().rules.furiten) {
            // From the hands, so that a hand with no move log (a sampled world, a written position) has them too.
            for (Seat other = 0; other < kSeatCount; ++other) {
                view.seats[other].discardedKinds = model.GetHand(other).discardedKinds;
            }
        }
        view.visible = CountVisible(model, seat, view.seats, view.redVisible);
        view.liveCount = static_cast<int>(model.GetWall().LiveCount());
        view.doraIndicators = model.OpenDoraIndicators();
        view.legal = model.LegalActions(seat);
        view.rules = model.GetSettings().rules;
        view.shortOfStake = model.ShortOfStake();
        view.honba = model.Honba();
        view.tableStakes = model.TableStakes();
        if (view.currentSeat == seat) {
            view.barredDiscards = model.BarredDiscards();
        }
        if (view.rules.lockedCalling) {
            view.drawnTile = model.DrawnTile(seat);
        }
        return view;
    }

    int AssumedLimit(const RuleSet& rules) noexcept {
        if (rules.limit > 0) {
            return rules.limit;
        }
        const int minimum = rules.play.minimumScore;
        // A match takes a minimum of at most the `LimitCap` of its limit: this is the least limit whose cap is not below it.
        return minimum <= LimitCap(kDefaultLimit, rules.rounding) ? kDefaultLimit : minimum + rules.rounding - 1;
    }

}  // namespace BECore::Mahjong
