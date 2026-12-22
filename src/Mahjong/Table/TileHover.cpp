#include "TileHover.h"

#include <BECore/UI/UITooltip.h>
#include <Mahjong/Game/HandShape.h>

namespace BECore::Mahjong {

    namespace {

        [[nodiscard]] bool InRange(int index, size_t count) noexcept {
            return index >= 0 && static_cast<size_t>(index) < count;
        }

    }  // namespace

    Optional<Tile> TileOfSlot(const HandModel& hand, const TileSlot& slot, bool seatFaceUp) noexcept {
        if (slot.role == SlotRole::DiscardTile) {
            const Vector<DiscardEntry>& pile = hand.Discards();
            return InRange(slot.index, pile.size()) ? Optional<Tile>(pile[slot.index].tile) : std::nullopt;
        }
        if (slot.role == SlotRole::WallStack || !IsSeat(slot.seat)) {
            return std::nullopt;
        }
        const PlayerHand& held = hand.GetHand(slot.seat);
        switch (slot.role) {
            case SlotRole::HandTile:
                return seatFaceUp && InRange(slot.index, held.concealed.size()) ? Optional<Tile>(held.concealed[slot.index]) : std::nullopt;
            case SlotRole::MeldTile: {
                if (!InRange(slot.index, held.melds.size())) {
                    return std::nullopt;
                }
                const Meld& meld = held.melds[slot.index];
                return !meld.concealed || seatFaceUp ? Optional<Tile>(MeldTileAt(meld, slot.part)) : std::nullopt;
            }
            case SlotRole::BonusTile:
                return InRange(slot.index, held.bonus.size()) ? Optional<Tile>(held.bonus[slot.index]) : std::nullopt;
            default:
                return std::nullopt;
        }
    }

    Rect HoverPlateRect(const Rect& tile, float plateWidth, float plateHeight, float viewWidth, float viewHeight) noexcept {
        return UITooltip::Place(tile, Vec2{plateWidth, plateHeight}, Rect{0.0f, 0.0f, viewWidth, viewHeight});
    }

}  // namespace BECore::Mahjong
