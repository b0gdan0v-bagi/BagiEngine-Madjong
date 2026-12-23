#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/RuleSet.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>

namespace BECore::Mahjong {

    /// What everybody sees of a seat. A concealed kong lies face down, so it is only counted, not named, unless the rules show it
    /// (`RuleSet::shownConcealedKong`).
    struct PublicSeat {
        /// The melds with `!concealed`: chows, pungs, open and upgraded kongs.
        Vector<Meld> openMelds;
        int concealedKongs = 0;
        /// The concealed kongs by their tiles under `RuleSet::shownConcealedKong`, else empty; `concealedKongs` counts them either way.
        Vector<Meld> shownKongs;
        /// The flowers and seasons laid open; `bonusCount` is their number.
        Vector<Tile> bonus;
        int bonusCount = 0;
        int discardCount = 0;
        bool callingDeclared = false;
        /// Per kind, the copies this seat discarded in this hand, the claimed ones too (public: the pile shows them, a claim leaves
        /// the pile but stays in `HandModel::Moves()`). From the moves, so a view of a sampled world leaves it zero; under
        /// `RuleSet::furiten` from the hand (`PlayerHand::discardedKinds`), so such a view has it too.
        TileCounts discardedKinds{};
        /// Per kind, the copies discarded by the other seats after this seat's declaring discard (the declaring discard itself is
        /// not one): the tiles this seat could have won on and did not. All zero while `callingDeclared` is false and in a view of a
        /// sampled world.
        TileCounts passedKinds{};

        bool operator==(const PublicSeat&) const = default;
    };

    /**
     * @brief Everything a seat may know about the hand: its own tiles and the public table. Nothing else.
     *
     * The computer player (and the control API) never get the `HandModel`: a view is made by `MakeTableView` from the own hand of one
     * seat and from what lies open, so "no peeking at the others' tiles" holds by construction. The view holds neither the live wall
     * nor any other concealed hand (nor, unless the rules show them, the tiles of its concealed kongs); two models that differ only
     * there give equal views.
     *
     * `visible` counts, per kind, the copies the seat can see: its own concealed tiles and melds (the four of a concealed kong
     * too), the open melds and the shown concealed kongs of the others, the pile (`Discards()`, the pending discard included), the
     * open dora indicators and, in `Phase::RobKong`, the tile of the kong that is being robbed (the owner holds it in hand, everybody
     * else sees it). Bonus tiles are not counted. What is not
     * visible is unseen: `UnseenCopies` (`ComputerTurn.h`). `redVisible` says, per suit, that the red five is among those copies.
     *
     * `PublicSeat::discardedKinds` and `passedKinds` come from `HandModel::Moves()` (public data); a view of a sampled world
     * (`ComputerWorld.h`) has no moves, so it leaves them empty (but see `discardedKinds`). Whether another seat has let a winning
     * tile go by (`PlayerHand::passedWin`) is in no view. In `Phase::Claim` the pending discard already counts as passed for a
     * declared seat, so the reading of `DiscardDanger.h` is meant for `Phase::Discard`.
     *
     * A default view is the view of no seat (`MakeTableView` for a number that is no seat): nothing in it, no actions.
     */
    struct TableView {
        Seat seat = kNoSeat;
        Phase phase = Phase::Finished;
        /// As in `HandModel`: the seat to act in `Phase::Discard`, the discarder in `Phase::Claim`, the kong's owner in `Phase::RobKong`.
        Seat currentSeat = kNoSeat;
        /// The tile a window is about (`HandModel::PendingTile`); invalid outside a window.
        Tile pendingTile;
        Wind seatWind = Wind::East;
        Wind roundWind = Wind::East;
        /// The whole hand of `seat`.
        PlayerHand own;
        /// `HandModel::DrawnTile(seat)` under `RuleSet::lockedCalling`, where it decides what a declared seat may do; invalid under
        /// other rules, whose views and sampled worlds then stay as they were.
        Tile drawnTile;
        Array<PublicSeat, kSeatCount> seats;
        TileCounts visible{};
        /// Indexed by `TileSuit` less one; all false under rules with no red five.
        Array<bool, kSuitCount> redVisible{};
        /// The tiles a regular draw can still take (`Wall::LiveCount`).
        int liveCount = 0;
        /// The open dora indicators (`HandModel::OpenDoraIndicators`), in the order opened.
        DoraIndicators doraIndicators;
        /// `HandModel::LegalActions(seat)`: the list the player chooses from.
        Vector<HandAction> legal;
        /// The rules the hand is played under (public: one set for the table).
        RuleSet rules;
        /// `HandModel::ShortOfStake`: the seats that cannot pay the stake of a declaration (public: the scores are).
        Array<bool, kSeatCount> shortOfStake{};
        /// `HandModel::Honba` and `HandModel::TableStakes`: what lies on the table.
        int honba = 0;
        int tableStakes = 0;
        /// `HandModel::BarredDiscards` when the seat is the one to act: what it may not discard right after its chow or pung.
        BarredTiles barredDiscards;

        /// Compares every member: the tests hold "no peeking" against it, so a new field is compared without touching them.
        bool operator==(const TableView&) const = default;
    };

    /// Whether the seat of `view` has a declared hand that the rules lock (`RuleSet::lockedCalling`).
    [[nodiscard]] inline bool IsHandLocked(const TableView& view) noexcept {
        return view.rules.lockedCalling && view.own.callingDeclared;
    }

    /// The view of `seat` on `model`; empty (`TableView{}`) for a number that is no seat.
    [[nodiscard]] TableView MakeTableView(const HandModel& model, Seat seat);

    /// The limit a reader of a view scores with, since the view holds none: the one `rules` bring; else the default one, or, for a
    /// minimum score the default does not allow, the least limit a match of `rules` can have.
    [[nodiscard]] int AssumedLimit(const RuleSet& rules) noexcept;

}  // namespace BECore::Mahjong
