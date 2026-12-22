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
        if (node == nullptr || !FindZone(*node, HandBoardZones::hand, _hand) || !FindZone(*node, HandBoardZones::raised, _raised) || !FindZone(*node, HandBoardZones::source, _source)) {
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
        published.view = {layout.viewer, layout.shape, layout.profile, layout.viewWidth, layout.viewHeight};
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

    void MahjongHandBoard::WriteSource(const TileSlot& from) {
        const Rect upright = UprightRect(from.rect, from.rotation);
        _source.transform->SetPosition({upright.x, upright.y, 0.0f});
        // The box is the slot's, so that the turn is about its centre
        _source.rect->SetSize({upright.w, upright.h});
        _source.layout->SetSlotSize({upright.w, upright.h});
        _source.transform->SetRotationDegrees(from.rotation);
    }

    bool MahjongHandBoard::EraseGone(const HandBoardInput& hand, size_t count) {
        const Span<const Tile> concealed = hand.concealed.first(count);
        const size_t shown = _view.items.size();
        eastl::erase_if(_view.items, [&](const BoardViewItem& item) {
            for (size_t i = 0; i < concealed.size(); ++i) {
                if (HandTileKey(concealed, static_cast<int>(i), hand.faceUp) == item.key) {
                    return false;
                }
            }
            return true;
        });
        return _view.items.size() != shown;
    }

    void MahjongHandBoard::Publish(const TableLayout& layout, const HandBoardInput& hand, const HandBoardMotion& motion) {
        if (!Found()) {
            return;
        }
        const Published now = Describe(layout, hand);
        const bool settle = motion.settle || !_published || _published->view != now.view;
        _board->SetDurationScale(settle ? 0.0f : motion.durationScale);
        if (settle) {
            _board->FinishMoves();
        }
        if (_published == now) {
            return;
        }
        const bool moved = !_published || _published->geometry != now.geometry;
        _published = now;
        const bool erased = EraseGone(hand, now.count);
        if (erased) {
            _board->Show(_view);
        }
        if (moved) {
            WriteZone(_hand, now.geometry.first, now.geometry.pitch);
            if (!now.geometry.raised.IsEmpty()) {
                WriteZone(_raised, now.geometry.raised, 0.0f);
            }
        }
        const TileSlot* const from = settle ? nullptr : motion.from;
        if (from != nullptr) {
            WriteSource(*from);
        }

        Array<uint32_t, kMaxConcealedTiles> former{};
        const size_t formerCount = eastl::min(_view.items.size(), former.size());
        for (size_t i = 0; i < formerCount; ++i) {
            former[i] = _view.items[i].key;
        }
        const bool changed = WriteHandBoardView({.concealed = hand.concealed.first(now.count), .marks = hand.marks, .faceUp = hand.faceUp, .backs = hand.backs}, _view);
        if (!changed && !moved && !erased) {
            return;
        }
        // One tile flies in. More new keys at once are a hand turned over or dealt, which comes from nowhere
        BoardViewItem* arriving = nullptr;
        size_t added = 0;
        for (BoardViewItem& item : _view.items) {
            if (eastl::find(former.begin(), former.begin() + formerCount, item.key) == former.begin() + formerCount) {
                arriving = &item;
                ++added;
            }
        }
        if (from != nullptr && added == 1) {
            arriving->from = HandBoardZones::source;
        }
        // A zone that moved is caught up with by Show(), whatever the order of the updates of this component and the board
        _board->Show(_view);
        if (added == 1) {
            arriving->from = {};  // a later key at this index comes from nowhere
        }
    }

    bool MahjongHandBoard::IsMoving(int index) const {
        return Found() && index >= 0 && static_cast<size_t>(index) < _view.items.size() && _board->IsMoving(_view.items[static_cast<size_t>(index)].key);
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
