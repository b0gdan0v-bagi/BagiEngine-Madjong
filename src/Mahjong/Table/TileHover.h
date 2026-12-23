#pragma once

#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Table/TableLayout.h>

namespace BECore::Mahjong {

    /**
     * The name of a tile under the mouse pointer: which slot lies under a point, which tile it shows, where the plate goes. The table
     * component runs them each frame on the layout it has just built, so the answer never indexes a hand that changed after it.
     */

    /// The topmost slot whose screen `rect` contains the point (x, y); null when none. Slots are drawn in layout order, so the last match
    /// is on top (squeezed rows overlap). A wall stack is never returned: it has no name. A selected tile's region stays the unraised
    /// slot, as in `HitHandTile`.
    [[nodiscard]] const TileSlot* SlotAt(const TableLayout& layout, float x, float y) noexcept;

    /// The face that part `part` of `meld` shows in a hand that is face up (`seatFaceUp`) or down, none for a back. An open meld is
    /// face up. A concealed kong is as hidden as the hand it was made from, save that under `RuleSet::shownConcealedKong`
    /// (`shownConcealedKong`) its two inner tiles show, the red five of a `Meld::red` one being one of them.
    [[nodiscard]] Optional<Tile> MeldFaceShown(const Meld& meld, int part, bool seatFaceUp, bool shownConcealedKong) noexcept;

    /// The tile `slot` shows face up, none for a back, a wall stack and an index outside the model. It is the draw's own rule
    /// (`drawSlot` of `MahjongTableComponent`; `seatFaceUp` is `Faces::Shows(seat)`), so the hover reads what the draw puts face up and
    /// nothing else: it cannot peek.
    [[nodiscard]] Optional<Tile> TileOfSlot(const HandModel& hand, const TileSlot& slot, bool seatFaceUp) noexcept;

    /// The rows of indicator slots the table of `hand` has (`TableInput::indicatorRows`): none without `RuleSet::doraWall`, the ura row
    /// while `RevealedUraIndicators` names some.
    [[nodiscard]] int IndicatorRowsOf(const HandModel& hand) noexcept;

    /// The height of the plate `TileHoverPlate` (`config/nodes/MahjongTileHover.xml`) with the name alone, and with the line of the danger bar
    /// under it. The table sets one of the two.
    inline constexpr float kHoverPlateHeight = 48.0f;
    inline constexpr float kHoverPlateTallHeight = 92.0f;

    /// Where the name plate of a tile goes: the engine's rule for the tooltip of a button (`UITooltip::Place`), applied to a tile.
    [[nodiscard]] Rect HoverPlateRect(const Rect& tile, float plateWidth, float plateHeight, float viewWidth, float viewHeight) noexcept;

}  // namespace BECore::Mahjong
