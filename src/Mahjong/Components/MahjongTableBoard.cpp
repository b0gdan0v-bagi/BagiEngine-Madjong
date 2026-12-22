#include "MahjongTableBoard.h"

#include <EASTL/algorithm.h>
#include <cmath>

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

        const BoardViewItem* FindItem(const BoardView& view, uint32_t key) {
            const auto found = eastl::find_if(view.items.begin(), view.items.end(), [&](const BoardViewItem& item) { return item.key == key; });
            return found != view.items.end() ? found : nullptr;
        }

    }  // namespace

    template <typename Layout>
    bool MahjongTableBoard::FindZone(const SceneNode& board, PoolString name, Zone<Layout>& zone) {
        const SceneNode* const node = FindChild(board, name);
        if (node == nullptr) {
            return false;
        }
        zone.transform = node->GetComponent<TransformComponent>();
        zone.rect = node->GetComponent<RectComponent>();
        zone.layout = node->GetComponent<Layout>();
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
        if (!FindZone(*node, TableBoardZones::wallTop, _wallTop) || !FindZone(*node, TableBoardZones::wallBottom, _wallBottom) || !FindZone(*node, TableBoardZones::wallRight, _wallRight) ||
            !FindZone(*node, TableBoardZones::wallLeft, _wallLeft)) {
            return false;
        }
        for (int position = 0; position < kSeatCount; ++position) {
            if (!FindZone(*node, TableBoardZones::Side(position).discards, _piles[position])) {
                return false;
            }
        }
        _board = node->GetComponent<ItemBoardComponent>();
        return _board != nullptr;
    }

    MahjongTableBoard::Published MahjongTableBoard::Describe(const TableLayout& layout) {
        Published published;
        published.view = {layout.viewer, layout.shape, layout.profile, layout.viewWidth, layout.viewHeight};
        Geometry& geometry = published.geometry;
        geometry.wall = layout.zones.wall;
        Rect last;
        int lastIndex = 0;
        Array<int, kSeatCount> discards{};
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == SlotRole::DiscardTile) {
                const int position = SeatPosition(layout.viewer, slot.seat);
                Pile& pile = geometry.piles[position];
                const int cell = discards[position]++;
                if (cell == 0) {
                    pile.first = slot.rect;
                    pile.rotation = slot.rotation;
                    pile.rowPitch = UprightRect(slot.rect, slot.rotation).h;
                } else if (cell == kDiscardsPerRow) {
                    // A row runs along one axis of the screen and the next row lies off along the other
                    const bool turned = pile.rotation != 0.0f;
                    pile.rowPitch = std::abs(turned ? slot.rect.x - pile.first.x : slot.rect.y - pile.first.y);
                }
                pile.rows = cell / kDiscardsPerRow + 1;
                continue;
            }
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

    void MahjongTableBoard::WriteRow(const Zone<RowZoneComponent>& zone, const Rect& slot, float pitch) {
        zone.transform->SetPosition({slot.x, slot.y, 0.0f});
        // No width: the row starts at the node and never squeezes, the pitch of the layout being the squeeze already
        zone.rect->SetSize({0.0f, slot.h});
        zone.layout->SetSlotSize({slot.w, slot.h});
        zone.layout->SetGap({pitch - slot.w, 0.0f});
    }

    void MahjongTableBoard::WritePile(const Zone<GridZoneComponent>& zone, const Pile& pile) {
        if (pile.rows == 0) {
            return;
        }
        const Rect slot = UprightRect(pile.first, pile.rotation);
        const float rowsSpan = static_cast<float>(pile.rows - 1) * pile.rowPitch;
        const Vec2 box{static_cast<float>(kDiscardsPerRow) * slot.w, rowsSpan + slot.h};
        // The layout lays the rows of a turned pile from the outer side of its block, which is the bottom of the grid's own frame
        const bool turned = pile.rotation != 0.0f;
        // From the centre of the first cell to that of the grid, in the zone's frame, then turned as the zone is
        Vec2 toCentre{(box.x - slot.w) * 0.5f, (turned ? -rowsSpan : rowsSpan) * 0.5f};
        if (pile.rotation == kLeftSeatRotation) {
            toCentre = {-toCentre.y, toCentre.x};
        } else if (pile.rotation == kRightSeatRotation) {
            toCentre = {toCentre.y, -toCentre.x};
        }
        zone.transform->SetPosition({RectCentreX(pile.first) + toCentre.x - box.x * 0.5f, RectCentreY(pile.first) + toCentre.y - box.y * 0.5f, 0.0f});
        zone.transform->SetRotationDegrees(pile.rotation);
        zone.rect->SetSize(box);
        zone.layout->SetSlotSize({slot.w, slot.h});
        zone.layout->SetGap({0.0f, pile.rowPitch - slot.h});
        // As many rows as the pile has, so the grid squeezes none: the pitch is the layout's squeeze already
        zone.layout->SetGrid(kDiscardsPerRow, pile.rows);
        zone.layout->SetFlip(false, turned);
    }

    void MahjongTableBoard::WriteWall(const Rect& ring) {
        const float stack = ring.w / static_cast<float>(kWallRingColumns);
        const float right = ring.x + static_cast<float>(kWallRingColumns - 1) * stack;
        const float bottom = ring.y + static_cast<float>(kWallRingRows - 1) * stack;
        WriteRow(_wallTop, {ring.x, ring.y, stack, stack}, stack);
        WriteRow(_wallBottom, {ring.x + stack, bottom, stack, stack}, stack);
        // One column each, which the node file says
        _wallRight.transform->SetPosition({right, ring.y, 0.0f});
        _wallRight.layout->SetSlotSize({stack, stack});
        _wallLeft.transform->SetPosition({ring.x, ring.y + stack, 0.0f});
        _wallLeft.layout->SetSlotSize({stack, stack});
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
        // A key that changes zone is let go too: the board has no move between two zones, and a new tile of the hand flies from `Source`
        eastl::erase_if(_former.items, [&](const BoardViewItem& item) {
            const BoardViewItem* now = FindItem(_view, item.key);
            return now == nullptr || now->zone != item.zone;
        });
        if (_former.items.size() != shown) {
            _board->Show(_former);
        }
        if (moved) {
            WriteRow(_hand, now.geometry.first, now.geometry.pitch);
            for (int position = 0; position < kSeatCount; ++position) {
                WritePile(_piles[position], now.geometry.piles[position]);
            }
            WriteWall(now.geometry.wall);
        }
        const TileSlot* const from = settle ? nullptr : motion.from;
        if (from != nullptr) {
            WriteSource(*from);
        }

        // One tile flies into the hand. More new keys at once are a hand turned over or dealt, which comes from nowhere
        BoardViewItem* arriving = nullptr;
        size_t added = 0;
        for (BoardViewItem& item : _view.items) {
            if (item.zone == TableBoardZones::Side(0).hand && FindItem(_former, item.key) == nullptr) {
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
