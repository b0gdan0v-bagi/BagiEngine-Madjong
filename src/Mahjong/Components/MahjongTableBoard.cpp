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
            const TableBoardSideZones& side = TableBoardZones::Side(position);
            if (!FindZone(*node, side.discards, _piles[position]) || !FindZone(*node, side.bonus, _bonus[position]) || (position > 0 && !FindZone(*node, side.hand, _otherHands[position - 1]))) {
                return false;
            }
            for (int meld = 0; meld < kMaxMelds; ++meld) {
                if (!FindZone(*node, side.melds[static_cast<size_t>(meld)], _melds[position][meld])) {
                    return false;
                }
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
            const int position = SeatPosition(layout.viewer, slot.seat);
            switch (slot.role) {
                case SlotRole::DiscardTile:
                    AddToPile(geometry.piles[position], slot, discards[position]++);
                    break;
                case SlotRole::MeldTile:
                    AddToStrip(geometry.melds[position][slot.index], slot, slot.part, MeldTileCount(MeldKind::Kong));
                    break;
                case SlotRole::BonusTile:
                    AddToStrip(geometry.bonus[position], slot, slot.index, kMaxBonusTiles);
                    break;
                case SlotRole::HandTile:
                    if (position > 0) {
                        AddToStrip(geometry.others[position - 1], slot, slot.index, kMaxConcealedTiles);
                        break;
                    }
                    if (slot.index == 0) {
                        geometry.first = slot.rect;
                    }
                    if (slot.index >= lastIndex) {
                        last = slot.rect;
                        lastIndex = slot.index;
                    }
                    break;
                case SlotRole::WallStack:
                    break;
            }
        }
        geometry.pitch = lastIndex > 0 ? (last.x - geometry.first.x) / static_cast<float>(lastIndex) : 0.0f;
        return published;
    }

    void MahjongTableBoard::AddToPile(Block& pile, const TileSlot& slot, int cell) {
        if (cell == 0) {
            const Rect upright = UprightRect(slot.rect, slot.rotation);
            // The layout lays the rows of a turned pile from the outer side of its block, which is the bottom of the grid's own frame
            pile = {.first = slot.rect, .rotation = slot.rotation, .pitch = {upright.w, upright.h}, .columns = kDiscardsPerRow, .flipY = slot.rotation != 0.0f};
        } else if (cell == kDiscardsPerRow) {
            // A row runs along one axis of the screen and the next row lies off along the other
            pile.pitch.y = std::abs(slot.rotation != 0.0f ? slot.rect.x - pile.first.x : slot.rect.y - pile.first.y);
        }
        // As many rows as the pile has, so the grid squeezes none: the pitch is the layout's squeeze already
        pile.rows = cell / kDiscardsPerRow + 1;
    }

    void MahjongTableBoard::AddToStrip(Block& strip, const TileSlot& slot, int index, int capacity) {
        if (index == 0) {
            const Rect upright = UprightRect(slot.rect, slot.rotation);
            // A side strip runs down the screen for both seats, which is backwards along the row of the right one as it is turned
            strip = {.first = slot.rect, .rotation = slot.rotation, .pitch = {upright.w, upright.h}, .columns = capacity, .rows = 1, .flipX = slot.rotation == kRightSeatRotation};
        } else if (index == 1) {
            strip.pitch.x = std::abs(slot.rotation != 0.0f ? slot.rect.y - strip.first.y : slot.rect.x - strip.first.x);
        }
        // Past what the rules allow the layout squeezes the strip, and the grid must not wrap it
        strip.columns = eastl::max(strip.columns, index + 1);
    }

    void MahjongTableBoard::WriteRow(const Zone<RowZoneComponent>& zone, const Rect& slot, float pitch) {
        zone.transform->SetPosition({slot.x, slot.y, 0.0f});
        // No width: the row starts at the node and never squeezes, the pitch of the layout being the squeeze already
        zone.rect->SetSize({0.0f, slot.h});
        zone.layout->SetSlotSize({slot.w, slot.h});
        zone.layout->SetGap({pitch - slot.w, 0.0f});
    }

    void MahjongTableBoard::WriteBlock(const Zone<GridZoneComponent>& zone, const Block& block) {
        if (block.rows == 0) {
            return;
        }
        const Rect slot = UprightRect(block.first, block.rotation);
        const Vec2 span{static_cast<float>(block.columns - 1) * block.pitch.x, static_cast<float>(block.rows - 1) * block.pitch.y};
        const Vec2 box{span.x + slot.w, span.y + slot.h};
        // From the centre of the cell of index 0 to that of the grid, in the zone's frame, then turned as the zone is
        Vec2 toCentre{(block.flipX ? -span.x : span.x) * 0.5f, (block.flipY ? -span.y : span.y) * 0.5f};
        if (block.rotation == kLeftSeatRotation) {
            toCentre = {-toCentre.y, toCentre.x};
        } else if (block.rotation == kRightSeatRotation) {
            toCentre = {toCentre.y, -toCentre.x};
        }
        zone.transform->SetPosition({RectCentreX(block.first) + toCentre.x - box.x * 0.5f, RectCentreY(block.first) + toCentre.y - box.y * 0.5f, 0.0f});
        zone.transform->SetRotationDegrees(block.rotation);
        zone.rect->SetSize(box);
        zone.layout->SetSlotSize({slot.w, slot.h});
        zone.layout->SetGap({block.pitch.x - slot.w, block.pitch.y - slot.h});
        zone.layout->SetGrid(block.columns, block.rows);
        zone.layout->SetFlip(block.flipX, block.flipY);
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
                if (position > 0) {
                    WriteBlock(_otherHands[position - 1], now.geometry.others[position - 1]);
                }
                WriteBlock(_piles[position], now.geometry.piles[position]);
                WriteBlock(_bonus[position], now.geometry.bonus[position]);
                for (int meld = 0; meld < kMaxMelds; ++meld) {
                    WriteBlock(_melds[position][meld], now.geometry.melds[position][meld]);
                }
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
