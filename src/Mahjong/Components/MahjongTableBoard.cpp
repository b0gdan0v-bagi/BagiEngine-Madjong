#include "MahjongTableBoard.h"

#include <BECore/GameManager/CoreManager.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/UiPalette.h>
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
        if (node == nullptr || !FindZone(*node, TableBoardZones::Side(0).hand, _hand) || !FindZone(*node, TableBoardZones::handStrip, _strip)) {
            return false;
        }
        if (!FindZone(*node, TableBoardZones::wallTop, _wallTop) || !FindZone(*node, TableBoardZones::wallBottom, _wallBottom) || !FindZone(*node, TableBoardZones::wallRight, _wallRight) ||
            !FindZone(*node, TableBoardZones::wallLeft, _wallLeft) || !FindZone(*node, TableBoardZones::indicators, _indicators)) {
            return false;
        }
        for (int position = 0; position < kSeatCount; ++position) {
            const TableBoardSideZones& side = TableBoardZones::Side(position);
            if (!FindZone(*node, side.discards, _piles[position]) || !FindZone(*node, side.bonus, _bonus[position]) || !FindZone(*node, side.stick, _sticks[position]) ||
                (position > 0 && !FindZone(*node, side.hand, _otherHands[position - 1]))) {
                return false;
            }
            for (int meld = 0; meld < kMaxMelds; ++meld) {
                if (!FindZone(*node, side.melds[static_cast<size_t>(meld)], _melds[position][meld])) {
                    return false;
                }
            }
        }
        _gestures = node->GetComponent<ItemGesturesComponent>();
        if (_gestures) {
            _board = node->GetComponent<ItemBoardComponent>();
        }
        return _board != nullptr;
    }

    MahjongTableBoard::Published MahjongTableBoard::Describe(const TableLayout& layout) {
        Published published;
        published.view = {layout.viewer, layout.shape, layout.profile, layout.viewWidth, layout.viewHeight};
        Geometry& geometry = published.geometry;
        geometry.wall = layout.zones.wall;
        geometry.strip = HandStripOf(layout);
        const float unit = LayoutScale(layout.viewWidth, layout.viewHeight);
        for (int position = 0; position < kSeatCount; ++position) {
            const Rect stick = PanelRiichiStick(layout.zones.centerPanel, layout.zones.wall, position, kRiichiStickLength * unit, kRiichiStickThickness * unit);
            // A stick of a side runs down the screen: its zone is turned, so that the item lies along it unstretched
            const float rotation = stick.h > stick.w ? kLeftSeatRotation : 0.0f;
            const Rect upright = UprightRect(stick, rotation);
            geometry.sticks[position] = {.first = stick, .rotation = rotation, .pitch = {upright.w, upright.h}, .columns = 1, .rows = 1};
        }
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
                case SlotRole::Indicator:
                    // The grid has both rows from the start, so the ura that come up squeeze none
                    if (slot.index == 0 && slot.part == 0) {
                        geometry.indicators = {.first = slot.rect, .pitch = {slot.rect.w, slot.rect.h}, .columns = kIndicatorsPerRow, .rows = kIndicatorRows};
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

    void MahjongTableBoard::WriteZones(const Geometry& geometry) {
        WriteRow(_hand, geometry.first, geometry.pitch);
        for (int position = 0; position < kSeatCount; ++position) {
            if (position > 0) {
                WriteBlock(_otherHands[position - 1], geometry.others[position - 1]);
            }
            WriteBlock(_piles[position], geometry.piles[position]);
            WriteBlock(_bonus[position], geometry.bonus[position]);
            WriteBlock(_sticks[position], geometry.sticks[position]);
            for (int meld = 0; meld < kMaxMelds; ++meld) {
                WriteBlock(_melds[position][meld], geometry.melds[position][meld]);
            }
        }
        WriteWall(geometry.wall);
        WriteBlock(_indicators, geometry.indicators);
        _strip.transform->SetPosition({geometry.strip.x, geometry.strip.y, 0.0f});
        _strip.rect->SetSize({geometry.strip.w, geometry.strip.h});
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
        // A batch of flights is given once, so it is not left out for a table that looks as before
        if (table.flights.empty() && _published == now && TableBoardViewShows(table, _view)) {
            return;
        }
        const Optional<Published> former = _published;
        _published = now;
        _former = _view;
        WriteTableBoardView(table, _view);
        const size_t shown = _former.items.size();
        // What is let go here is new to the board in the view below: what is gone (the row would else keep it until it had closed up), what
        // changes zone (only a tile with a source moves across) and what comes from a source, under a key the board may show already
        eastl::erase_if(_former.items, [&](const BoardViewItem& item) {
            const BoardViewItem* next = FindItem(_view, item.key);
            return next == nullptr || next->zone != item.zone || !next->from.Empty();
        });
        if (_former.items.size() != shown) {
            _board->Show(_former);
        }
        if (!former || former->geometry != now.geometry) {
            if (!settle) {
                // A grid squeezes the rows past those it declares, which would move the resting tiles of a pile that takes another row
                for (int position = 0; position < kSeatCount; ++position) {
                    Block grown = former->geometry.piles[position];
                    if (grown.rows > 0 && now.geometry.piles[position].rows > grown.rows) {
                        grown.rows = now.geometry.piles[position].rows;
                        WriteBlock(_piles[position], grown);
                    }
                }
                // Before the zones are written, so that each move starts where its tile stands, also in a zone or from one that changes here
                _board->Show(_view);
            }
            WriteZones(now.geometry);
        }
        // Bound for the zones as written
        _board->Show(_view);
        eastl::erase_if(_flying, [&](uint32_t key) { return !_board->IsMoving(key); });
        for (BoardViewItem& item : _view.items) {
            if (!item.from.Empty()) {
                _flying.push_back(item.key);
                item.from = {};  // an item made again later, on a woken board, comes from nowhere
            }
        }
    }

    bool MahjongTableBoard::IsMoving(const TableLayout& layout, const SlotKey& slot) const {
        if (!Found()) {
            return false;
        }
        const Optional<TableBoardSlot> at = TableBoardSlotOf(layout, slot);
        return at && eastl::any_of(_view.items.begin(), _view.items.end(), [&](const BoardViewItem& item) { return item.zone == at->zone && item.index == at->index && _board->IsMoving(item.key); });
    }

    size_t MahjongTableBoard::FlyingCount() const {
        return Found() ? static_cast<size_t>(eastl::count_if(_flying.begin(), _flying.end(), [&](uint32_t key) { return _board->IsMoving(key); })) : 0;
    }

    Optional<TableBoardSlot> MahjongTableBoard::HoveredSlot() const {
        Optional<TableBoardSlot> hovered;
        if (Found()) {
            _board->VisitShownItems([&](const BoardItemShown& item) {
                if (!item.moving && eastl::find(item.marks.begin(), item.marks.end(), kHoverState) != item.marks.end()) {
                    hovered = TableBoardSlot{item.zone, item.index};
                }
            });
        }
        return hovered;
    }

    void MahjongTableBoard::DropHover() {
        if (!Found()) {
            return;
        }
        uint32_t marked = 0;
        _board->VisitShownItems([&](const BoardItemShown& item) {
            if (eastl::find(item.marks.begin(), item.marks.end(), kHoverState) != item.marks.end()) {
                marked = item.key;
            }
        });
        if (marked != 0) {
            _board->SetItemState(marked, kHoverState, false);
        }
    }

    bool MahjongTableBoard::HoldsPress(uint32_t which) const {
        return Found() && CoreManager::GetUIInput().HoldsPress(*_gestures, which);
    }

    void MahjongTableBoard::Clear() {
        if (Found() && _published) {
            _strip.rect->SetSize({});
        }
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
