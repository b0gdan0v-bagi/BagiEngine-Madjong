#include "MahjongTableBoard.h"

#include <EASTL/algorithm.h>

namespace BECore::Mahjong {

    namespace {

        constexpr auto kBoardNode = "TileBoard"_intern;

        const SceneNode* FindChild(const SceneNode& node, PoolString name) {
            for (const auto& child : node.GetChildren()) {
                if (child->GetName() == name) {
                    return child.Get();
                }
            }
            return nullptr;
        }

        bool HasKey(const BoardView& view, uint32_t key) {
            return eastl::any_of(view.items.begin(), view.items.end(), [&](const BoardViewItem& item) { return item.key == key; });
        }

    }  // namespace

    bool MahjongTableBoard::FindZone(const SceneNode& board, PoolString name, Zone& zone) {
        const SceneNode* const node = FindChild(board, name);
        if (node == nullptr) {
            return false;
        }
        zone.transform = node->GetComponent<TransformComponent>();
        zone.rect = node->GetComponent<RectComponent>();
        zone.layout = node->GetComponent<RowZoneComponent>();
        return zone.transform && zone.rect && zone.layout;
    }

    bool MahjongTableBoard::Find(const SceneNode& table) {
        _board.Reset();
        _view.items.clear();
        _published.reset();
        const SceneNode* const node = FindChild(table, kBoardNode);
        if (node == nullptr || !FindZone(*node, TableBoardZones::Side(0).hand, _hand) || !FindZone(*node, TableBoardZones::source, _source)) {
            return false;
        }
        _board = node->GetComponent<ItemBoardComponent>();
        return _board != nullptr;
    }

    MahjongTableBoard::Published MahjongTableBoard::Describe(const TableLayout& layout) {
        Published published;
        published.view = {layout.viewer, layout.shape, layout.profile, layout.viewWidth, layout.viewHeight};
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
        }
        geometry.pitch = lastIndex > 0 ? (last.x - geometry.first.x) / static_cast<float>(lastIndex) : 0.0f;
        return published;
    }

    void MahjongTableBoard::WriteZone(const Zone& zone, const Rect& slot, float pitch) {
        zone.transform->SetPosition({slot.x, slot.y, 0.0f});
        // No width: the row starts at the node and never squeezes, the pitch of the layout being the squeeze already
        zone.rect->SetSize({0.0f, slot.h});
        zone.layout->SetSlotSize({slot.w, slot.h});
        zone.layout->SetGap({pitch - slot.w, 0.0f});
    }

    void MahjongTableBoard::WriteSource(const TileSlot& from) {
        const Rect upright = UprightRect(from.rect, from.rotation);
        _source.transform->SetPosition({upright.x, upright.y, 0.0f});
        // The box is the slot's, so that the turn is about its centre
        _source.rect->SetSize({upright.w, upright.h});
        _source.layout->SetSlotSize({upright.w, upright.h});
        _source.transform->SetRotationDegrees(from.rotation);
    }

    void MahjongTableBoard::Publish(const TableBoardInput& table, const TableBoardMotion& motion) {
        if (!Found()) {
            return;
        }
        const Published now = Describe(table.layout);
        const bool settle = motion.settle || !_published || _published->view != now.view;
        _board->SetDurationScale(settle ? 0.0f : motion.durationScale);
        if (settle) {
            _board->FinishMoves();
        }
        if (_published == now && TableBoardViewShows(table, _view)) {
            return;
        }
        const bool moved = !_published || _published->geometry != now.geometry;
        _published = now;
        _former = _view;
        WriteTableBoardView(table, _view);
        const size_t shown = _former.items.size();
        eastl::erase_if(_former.items, [&](const BoardViewItem& item) { return !HasKey(_view, item.key); });
        if (_former.items.size() != shown) {
            _board->Show(_former);
        }
        if (moved) {
            WriteZone(_hand, now.geometry.first, now.geometry.pitch);
        }
        const TileSlot* const from = settle ? nullptr : motion.from;
        if (from != nullptr) {
            WriteSource(*from);
        }

        // One tile flies into the hand. More new keys at once are a hand turned over or dealt, which comes from nowhere
        BoardViewItem* arriving = nullptr;
        size_t added = 0;
        for (BoardViewItem& item : _view.items) {
            if (item.zone == TableBoardZones::Side(0).hand && !HasKey(_former, item.key)) {
                arriving = &item;
                ++added;
            }
        }
        if (from != nullptr && added == 1) {
            arriving->from = TableBoardZones::source;
        }
        // A zone that moved is caught up with by Show(), whatever the order of the updates of this component and the board
        _board->Show(_view);
        if (added == 1) {
            arriving->from = {};  // a later key at this index comes from nowhere
        }
    }

    bool MahjongTableBoard::IsMoving(int index) const {
        if (!Found()) {
            return false;
        }
        const PoolString hand = TableBoardZones::Side(0).hand;
        return eastl::any_of(_view.items.begin(), _view.items.end(), [&](const BoardViewItem& item) { return item.zone == hand && item.index == index && _board->IsMoving(item.key); });
    }

    void MahjongTableBoard::Clear() {
        _published.reset();
        if (Found() && HasTiles()) {
            _view.items.clear();
            _board->Show(_view);
        }
    }

    bool MahjongTableBoard::Shows(const TableBoardInput& table) const {
        return _published == Describe(table.layout) && TableBoardViewShows(table, _view);
    }

}  // namespace BECore::Mahjong
