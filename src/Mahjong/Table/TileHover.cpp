#include "TileHover.h"

#include <BECore/UI/UITooltip.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    namespace {

        [[nodiscard]] bool Contains(const Rect& rect, float x, float y) noexcept {
            return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
        }

        [[nodiscard]] bool InRange(int index, size_t count) noexcept {
            return index >= 0 && static_cast<size_t>(index) < count;
        }

    }  // namespace

    const TileSlot* SlotAt(const TableLayout& layout, float x, float y) noexcept {
        for (auto it = layout.slots.rbegin(); it != layout.slots.rend(); ++it) {
            if (it->role != SlotRole::WallStack && Contains(it->rect, x, y)) {
                return &*it;
            }
        }
        return nullptr;
    }

    Optional<Tile> MeldFaceShown(const Meld& meld, int part, bool seatFaceUp, bool shownConcealedKong) noexcept {
        const MeldFaceList faces = MeldFaces(meld);
        if (!InRange(part, faces.size())) {
            return std::nullopt;
        }
        if (!meld.concealed || seatFaceUp) {
            return faces[static_cast<size_t>(part)];
        }
        // A display hand holds another seat's kong with no tile
        if (!shownConcealedKong || !meld.first.IsPlayable() || part == 0 || part == kTilesPerKong - 1) {
            return std::nullopt;
        }
        // `MeldFaces` lays the red five last, where this kong has a back
        return part == kTilesPerKong - 2 ? faces.back() : faces[static_cast<size_t>(part)];
    }

    Optional<Tile> TileOfSlot(const HandModel& hand, const TileSlot& slot, bool seatFaceUp) noexcept {
        if (slot.role == SlotRole::DiscardTile) {
            const Vector<DiscardEntry>& pile = hand.Discards();
            return InRange(slot.index, pile.size()) ? Optional<Tile>(pile[slot.index].tile) : std::nullopt;
        }
        if (slot.role == SlotRole::Indicator) {
            const DoraIndicators row = slot.part == 0 ? hand.OpenDoraIndicators() : RevealedUraIndicators(hand);
            return InRange(slot.index, row.size()) ? Optional<Tile>(row[static_cast<size_t>(slot.index)]) : std::nullopt;
        }
        if (slot.role == SlotRole::WallStack || !IsSeat(slot.seat)) {
            return std::nullopt;
        }
        const PlayerHand& held = hand.GetHand(slot.seat);
        switch (slot.role) {
            case SlotRole::HandTile:
                return seatFaceUp && InRange(slot.index, held.concealed.size()) ? Optional<Tile>(held.concealed[slot.index]) : std::nullopt;
            case SlotRole::MeldTile:
                return InRange(slot.index, held.melds.size()) ? MeldFaceShown(held.melds[slot.index], slot.part, seatFaceUp, hand.GetSettings().rules.shownConcealedKong) : std::nullopt;
            case SlotRole::BonusTile:
                return InRange(slot.index, held.bonus.size()) ? Optional<Tile>(held.bonus[slot.index]) : std::nullopt;
            default:
                return std::nullopt;
        }
    }

    int IndicatorRowsOf(const HandModel& hand) noexcept {
        if (!hand.GetSettings().rules.doraWall) {
            return 0;
        }
        return RevealedUraIndicators(hand).empty() ? 1 : kIndicatorRows;
    }

    Rect HoverPlateRect(const Rect& tile, float plateWidth, float plateHeight, float viewWidth, float viewHeight) noexcept {
        return UITooltip::Place(tile, Vec2{plateWidth, plateHeight}, Rect{0.0f, 0.0f, viewWidth, viewHeight});
    }

}  // namespace BECore::Mahjong
