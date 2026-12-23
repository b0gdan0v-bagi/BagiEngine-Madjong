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
            case SlotRole::MeldTile: {
                if (!InRange(slot.index, held.melds.size())) {
                    return std::nullopt;
                }
                const Meld& meld = held.melds[slot.index];
                const MeldFaceList faces = MeldFaces(meld);
                return (!meld.concealed || seatFaceUp) && InRange(slot.part, faces.size()) ? Optional<Tile>(faces[static_cast<size_t>(slot.part)]) : std::nullopt;
            }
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
