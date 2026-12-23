#pragma once

#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>

namespace BECore::Mahjong {

    /// How often a declared opponent's hidden tiles are drawn again when they do not wait (`SampleWorld`). A random hand of 13 tiles
    /// almost never waits, so the number is large; with few melds it still often fails, and then the last draw is kept.
    inline constexpr int kWorldDeclaredTries = 400;

    /// The discards a declared opponent with two or more had made when `SampleWorld` has it declare (never on its first discard).
    inline constexpr int kWorldLateDeclarationDiscards = 1;

    /**
     * @brief Builds a whole hand that is consistent with what one seat sees: a determinisation for the search player.
     *
     * Reads nothing but `view` and draws only from `rng` (no `HandModel` of the table, no live wall, no other hand), so two tables that
     * a seat cannot tell apart give the same world and leave `rng` in the same state. The world is a real `HandModel`
     * (`HandModel::Restore`): `MakeTableView(world, view.seat)` equals `view` in every field, every kind has all its copies over the
     * whole world, and a rollout can play it on.
     *
     * How it is made:
     * - The pool is the unseen copies of every kind (`UnseenCopies`). Every other seat gets its concealed kongs first: those the view
     *   names (`PublicSeat::shownKongs`), and for each further one it counts a kind with all four copies unseen, picked at random.
     *   Then `13 - 3 * (open melds + concealed kongs)` concealed tiles drawn at random from the pool (the seat to act holds one more,
     *   and so does the owner of a kong that is being robbed: it holds the pending tile besides, and for a concealed kong, one with no
     *   open pung, its three other copies too). A declared opponent's tiles are drawn again, up to `kWorldDeclaredTries` times, until
     *   its 13 tiles wait (`IsWaiting`); after the last try it keeps the last draw.
     * - What is left of the pool goes to the wall with the unseen bonus tiles, shuffled: `view.liveCount` live tiles, the dead wall
     *   and the rest as the loose reserve, their sizes those of `WallShapeOf(view.rules)`. The set has the bonus tiles when
     *   `view.rules` play with them or anyone has one laid open. The view does not say whether they were turned on beside rules
     *   without them: with none laid open, the number of tiles that are left has to fit a wall without them, or else a wall with all
     *   eight (never under `doraWall`, which has none). A bonus tile is never in a hidden hand (a drawn one is laid open and replaced
     *   at once), only in the wall.
     * - Under `redFives` the red five of a suit the view does not see is one of the unseen copies of its five (no further draw of
     *   `rng`: the draws and shuffles mix it with the rest), and a concealed kong of fives drawn here holds it. One the view sees in
     *   none of its places is one tile of the pile.
     * - Under `doraWall` the dead wall starts with the open indicators of the view, the rest of it is drawn with the wall; the
     *   indicators that still wait are one per kong on the table and the first, less the open ones.
     * - The world is played under `view.rules`. The view holds no other setting: the limit is `AssumedLimit`, the starting score the
     *   default.
     * - The pile is rebuilt from `visible`: what is visible and neither held by the seat nor in an open meld or a shown kong is in
     *   the pile (the kind counts are exact); how many tiles each seat put in it follows from its `discardCount` less the claimed
     *   tiles taken from it; which kind belongs to which seat and in which order is drawn at random (the pending discard of a claim
     *   window is the last).
     * - Under `furiten` every other seat has the discarded kinds of the view. A declared one has let a win go by (`passedWin`) when a
     *   kind of its `passedKinds` (the pending discard of a claim window left out) completes the sampled hand; an undeclared one never
     *   has: the view does not tell what passed it since its last discard.
     * - The drawn tile of the seat to act: `view.drawnTile` when the view names it (`lockedCalling`); else the tile of a listed
     *   `UpgradeKong`, else, for a listed `DeclareWin`, a tile that completes the hand, else none (after a claim the tile is not a
     *   draw, and nothing tells the two apart). Under `heldTileKongs` an added kong names no tile: a listed kong or win asks for
     *   some drawn tile (a winning one for a win). Under a minimum score the tile and whether it came from the loose reserve are
     *   taken so that the world lists the win exactly when the view does (a live draw when one does that). The robbed kong's tile
     *   is the owner's drawn tile.
     * - A claim window is reopened with every seat that could claim undecided (`PendingClaimSeats()` is in seat order; the search lets
     *   the seat of the view decide first): what earlier seats passed before is not in the view, so they decide again.
     *
     * Known approximations, because the view cannot tell: the order and the discarders of the pile (a red five of it may land among
     * the discards of another seat than the one that gave it); the tiles a declared opponent
     * really holds (its hand need not wait after the declaration, and the sample of a declared hand with fewer than three melds often
     * does not wait); a declared opponent with two or more discards declared on its second discard, never its first
     * (`callingAtDiscardCount` `kWorldLateDeclarationDiscards`, 0 when it has made one), so the double for a declaration on the first
     * discard is never given to it; the move log is empty; the drawn tile is not from the loose reserve unless a minimum score
     * needs it to be.
     *
     * `nullopt` when the view has no legal action (it is not the seat's turn, or the hand is over), is the view of no seat, or the pool
     * does not fit the places (no wall length is possible, a hand too short, a kong with no kind to be, a pile that disagrees with
     * the discard counts, a red five in two places, a robbed kong with no pung where the rules rob no concealed one, or `legal` that the sample cannot
     * reproduce).
     */
    [[nodiscard]] Optional<HandModel> SampleWorld(const TableView& view, MahjongRng& rng);

}  // namespace BECore::Mahjong
