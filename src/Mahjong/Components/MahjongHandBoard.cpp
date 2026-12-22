#include "MahjongHandBoard.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Table/TapSelect.h>

namespace BECore::Mahjong {

    namespace {

        constexpr auto kBoardNode = "HandBoard"_intern;

        const SceneNode* FindChild(const SceneNode& node, PoolString name) {
            for (const auto& child : node.GetChildren()) {
                if (child->GetName() == name) {
                    return child.Get();
                }
            }
            return nullptr;
        }

    }  // namespace

    bool MahjongHandBoard::FindZone(const SceneNode& board, PoolString name, Zone& zone) {
        const SceneNode* const node = FindChild(board, name);
        if (node == nullptr) {
            return false;
        }
        zone.transform = node->GetComponent<TransformComponent>();
        zone.rect = node->GetComponent<RectComponent>();
        zone.layout = node->GetComponent<RowZoneComponent>();
        return zone.transform && zone.rect && zone.layout;
    }

    bool MahjongHandBoard::Find(const SceneNode& table) {
        _board.Reset();
        _view.items.clear();
        _published.reset();
        const SceneNode* const node = FindChild(table, kBoardNode);
        if (node == nullptr || !FindZone(*node, HandBoardZones::hand, _hand) || !FindZone(*node, HandBoardZones::raised, _raised)) {
            return false;
        }
        _board = node->GetComponent<ItemBoardComponent>();
        return _board != nullptr;
    }

    MahjongHandBoard::Published MahjongHandBoard::Describe(const TableLayout& layout, const HandBoardInput& hand) {
        Published published;
        published.count = eastl::min(hand.concealed.size(), published.concealed.size());
        published.faceUp = hand.faceUp;
        published.backs = hand.backs;
        for (size_t i = 0; i < published.count; ++i) {
            published.concealed[i] = hand.concealed[i];
            published.marks[i] = i < hand.marks.size() ? hand.marks[i] : HandTileMarks{};
        }
        Geometry& geometry = published.geometry;
        Rect last;
        int lastIndex = 0;
        for (const TileSlot& slot : layout.slots) {
            if (slot.role != SlotRole::HandTile || slot.seat != layout.viewer || slot.index < 0) {
                continue;
            }
            if (slot.index == 0) {
                geometry.first = slot.rect;
            }
            if (slot.index >= lastIndex) {
                last = slot.rect;
                lastIndex = slot.index;
            }
            if (static_cast<size_t>(slot.index) < published.count && published.marks[static_cast<size_t>(slot.index)].raised) {
                geometry.raised = RaisedRect(slot.rect);
            }
        }
        geometry.pitch = lastIndex > 0 ? (last.x - geometry.first.x) / static_cast<float>(lastIndex) : 0.0f;
        return published;
    }

    void MahjongHandBoard::WriteZone(const Zone& zone, const Rect& slot, float pitch) {
        zone.transform->SetPosition({slot.x, slot.y, 0.0f});
        // No width: the row starts at the node and never squeezes, the pitch of the layout being the squeeze already
        zone.rect->SetSize({0.0f, slot.h});
        zone.layout->SetSlotSize({slot.w, slot.h});
        zone.layout->SetGap({pitch - slot.w, 0.0f});
    }

    void MahjongHandBoard::Publish(const TableLayout& layout, const HandBoardInput& hand) {
        if (!Found()) {
            return;
        }
        const Published now = Describe(layout, hand);
        if (_published == now) {
            return;
        }
        const bool moved = !_published || _published->geometry != now.geometry;
        _published = now;
        if (moved) {
            WriteZone(_hand, now.geometry.first, now.geometry.pitch);
            if (!now.geometry.raised.IsEmpty()) {
                WriteZone(_raised, now.geometry.raised, 0.0f);
            }
        }
        // A zone that moved is caught up with by Show(), whatever the order of the updates of this component and the board
        if (WriteHandBoardView({.concealed = hand.concealed.first(now.count), .marks = hand.marks, .faceUp = hand.faceUp, .backs = hand.backs}, _view) || moved) {
            _board->Show(_view);
        }
    }

    void MahjongHandBoard::Clear() {
        _published.reset();
        if (Found() && HasHand()) {
            _view.items.clear();
            _board->Show(_view);
        }
    }

    bool MahjongHandBoard::Shows(const TableLayout& layout, const HandBoardInput& hand) const {
        return _published == Describe(layout, hand);
    }

}  // namespace BECore::Mahjong
