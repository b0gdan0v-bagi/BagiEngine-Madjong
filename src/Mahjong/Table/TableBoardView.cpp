#include "TableBoardView.h"

#include <EASTL/algorithm.h>
#include <EASTL/array.h>
#include <Mahjong/Table/CenterPanel.h>
#include <Mahjong/Table/TileHover.h>

namespace BECore::Mahjong {

    namespace {

        /// The faces of a set: the tile ids, then the red fives by suit
        constexpr uint32_t kFaceCount = kTileIdCount + kSuitCount;
        /// The keys of face-up tiles are 1 .. kFaceUpKeys
        constexpr uint32_t kFaceUpKeys = kFaceCount * kCopiesPerTile;
        constexpr uint32_t kTilesPerMeldPlace = 4;
        /// The keys of what is named by its place, a range of its own for each kind of place
        constexpr uint32_t kHandBackKeys = 1 + kFaceUpKeys;
        constexpr uint32_t kMeldBackKeys = kHandBackKeys + kSeatCount * kMaxConcealedTiles;
        constexpr uint32_t kWallKeys = kMeldBackKeys + kSeatCount * kMaxMelds * kTilesPerMeldPlace;
        constexpr uint32_t kIndicatorKeys = kWallKeys + kWallRingCells;
        constexpr uint32_t kStickKeys = kIndicatorKeys + kIndicatorRows * kIndicatorsPerRow;

        /// The last column and the last row of the wall ring
        constexpr int kWallRight = kWallRingColumns - 1;
        constexpr int kWallBottom = kWallRingRows - 1;

        /// The names of the view states of the item prefabs (`config/nodes/MahjongHandTile.xml`, `config/nodes/MahjongTile.xml`)
        struct States {
            static constexpr auto drawn = "drawn"_intern;
            static constexpr auto chow = "chow"_intern;
            static constexpr auto advised = "advised"_intern;
            static constexpr auto keeps = "keeps"_intern;
            static constexpr auto windSeat = "windSeat"_intern;
            static constexpr auto windRound = "windRound"_intern;
            static constexpr auto windBoth = "windBoth"_intern;
            static constexpr auto veil = "veil"_intern;
            static constexpr auto raised = "raised"_intern;
            static constexpr auto pending = "pending"_intern;
            static constexpr auto lastDiscard = "lastDiscard"_intern;
            static constexpr auto turnedLeft = "turnedLeft"_intern;
            static constexpr auto turnedRight = "turnedRight"_intern;
            static constexpr auto claimTop = "claimTop"_intern;
            static constexpr auto claimRight = "claimRight"_intern;
            static constexpr auto claimBottom = "claimBottom"_intern;
            static constexpr auto claimLeft = "claimLeft"_intern;
        };

        struct Prefabs {
            static constexpr auto tile = "nodes/MahjongTile"_intern;
            static constexpr auto stack = "nodes/MahjongStack"_intern;
            static constexpr auto stick = "nodes/MahjongRiichiStick"_intern;
        };

        /// The names of the zones of the node `TileBoard`, by screen position
        struct Zones {
            static constexpr auto handBottom = "HandBottom"_intern;
            static constexpr auto discardsBottom = "DiscardsBottom"_intern;
            static constexpr auto bonusBottom = "BonusBottom"_intern;
            static constexpr auto meldBottom0 = "MeldBottom0"_intern;
            static constexpr auto meldBottom1 = "MeldBottom1"_intern;
            static constexpr auto meldBottom2 = "MeldBottom2"_intern;
            static constexpr auto meldBottom3 = "MeldBottom3"_intern;
            static constexpr auto handRight = "HandRight"_intern;
            static constexpr auto discardsRight = "DiscardsRight"_intern;
            static constexpr auto bonusRight = "BonusRight"_intern;
            static constexpr auto meldRight0 = "MeldRight0"_intern;
            static constexpr auto meldRight1 = "MeldRight1"_intern;
            static constexpr auto meldRight2 = "MeldRight2"_intern;
            static constexpr auto meldRight3 = "MeldRight3"_intern;
            static constexpr auto handTop = "HandTop"_intern;
            static constexpr auto discardsTop = "DiscardsTop"_intern;
            static constexpr auto bonusTop = "BonusTop"_intern;
            static constexpr auto meldTop0 = "MeldTop0"_intern;
            static constexpr auto meldTop1 = "MeldTop1"_intern;
            static constexpr auto meldTop2 = "MeldTop2"_intern;
            static constexpr auto meldTop3 = "MeldTop3"_intern;
            static constexpr auto handLeft = "HandLeft"_intern;
            static constexpr auto discardsLeft = "DiscardsLeft"_intern;
            static constexpr auto bonusLeft = "BonusLeft"_intern;
            static constexpr auto meldLeft0 = "MeldLeft0"_intern;
            static constexpr auto meldLeft1 = "MeldLeft1"_intern;
            static constexpr auto meldLeft2 = "MeldLeft2"_intern;
            static constexpr auto meldLeft3 = "MeldLeft3"_intern;
            static constexpr auto stickBottom = "StickBottom"_intern;
            static constexpr auto stickRight = "StickRight"_intern;
            static constexpr auto stickTop = "StickTop"_intern;
            static constexpr auto stickLeft = "StickLeft"_intern;
        };

        /// The most states one tile can be in: one wind of the three
        constexpr size_t kMaxStates = 7;

        /// The name `ItemFaceComponent` makes the sprite `sprite` from, its prefix being `kSpritePrefix`
        PoolString FaceName(StringView sprite) {
            return PoolString::Intern(sprite.substr(StringView(kSpritePrefix).size()));
        }

        /// The place of the face of a valid tile among the `kFaceCount`
        uint32_t FaceIndexOf(Tile tile) {
            return tile.IsRed() ? kTileIdCount + static_cast<uint32_t>(SuitIndex(tile.Suit())) : tile.Id();
        }

        /// The face of a tile; interned once
        PoolString FaceOf(Tile tile) {
            static const Array<PoolString, kFaceCount> faces = [] {
                Array<PoolString, kFaceCount> made;
                for (uint8_t id = 0; id < kTileIdCount; ++id) {
                    made[id] = FaceName(SpriteName(Tile(id)));
                }
                for (uint8_t suit = 0; suit < kSuitCount; ++suit) {
                    const Tile red = Tile::RedFive(static_cast<TileSuit>(suit + 1));
                    made[FaceIndexOf(red)] = FaceName(SpriteName(red));
                }
                return made;
            }();
            return faces[FaceIndexOf(tile)];
        }

        /// The faces of the back and of the wall stack of a set
        struct BackFaces {
            PoolString back;
            PoolString stack;
        };

        const BackFaces& BackFacesOf(const TileBackSet& backs) {
            static const Array<BackFaces, kTileBackSetCount> faces = [] {
                Array<BackFaces, kTileBackSetCount> made;
                for (int i = 0; i < kTileBackSetCount; ++i) {
                    made[i] = {FaceName(BackSpriteName(kTileBackSets[i])), FaceName(StackSpriteName(kTileBackSets[i]))};
                }
                return made;
            }();
            return faces[&backs - kTileBackSets];
        }

        /// What one slot is to show, apart from its key
        struct SlotShown {
            PoolString zone;
            int32_t index = 0;
            PoolString face;
            PoolString prefab;
            Tile tile;              ///< valid: face up and keyed by its face
            uint32_t placeKey = 0;  ///< the key of one named by its place
            bool flown = false;     ///< a flight is bound for the slot
            PoolString from;        ///< the zone of the flight's source, with `fromIndex` of its slot
            int32_t fromIndex = 0;
            Array<PoolString, kMaxStates> states;
            size_t stateCount = 0;

            void Add(bool on, PoolString state) {
                if (on) {
                    states[stateCount++] = state;
                }
            }

            [[nodiscard]] Span<const PoolString> States() const {
                return {states.data(), stateCount};
            }
        };

        void AddMarks(const HandTileMarks& marks, SlotShown& shown) {
            const auto add = [&](bool on, PoolString name) { shown.Add(on, name); };
            add(marks.drawn, States::drawn);
            add(marks.chow, States::chow);
            add(marks.keepsWaiting, States::keeps);
            add(marks.wind == WindMark::Seat, States::windSeat);
            add(marks.wind == WindMark::Round, States::windRound);
            add(marks.wind == WindMark::Both, States::windBoth);
            add(marks.advised, States::advised);
            add(marks.veiled, States::veil);
            add(marks.raised, States::raised);
        }

        uint32_t PlaceKey(const TileSlot& slot) {
            const uint32_t seat = slot.seat;
            const auto index = static_cast<uint32_t>(slot.index);
            switch (slot.role) {
                case SlotRole::HandTile:
                    return kHandBackKeys + seat * kMaxConcealedTiles + index;
                case SlotRole::MeldTile:
                    return kMeldBackKeys + (seat * kMaxMelds + index) * kTilesPerMeldPlace + static_cast<uint32_t>(slot.part);
                case SlotRole::Indicator:
                    return kIndicatorKeys + static_cast<uint32_t>(slot.part) * kIndicatorsPerRow + index;
                default:
                    return kWallKeys + index;
            }
        }

        /// The state of the claimed tile's bar: the side of the unturned prefab that a turn of `rotation` brings to the screen side @p edge
        PoolString ClaimState(Edge edge, float rotation) {
            // Both lists go clockwise from the top, so a quarter turn of the tile takes each side to the next
            constexpr Edge kSides[] = {Edge::Top, Edge::Right, Edge::Bottom, Edge::Left};
            static const PoolString kStates[] = {States::claimTop, States::claimRight, States::claimBottom, States::claimLeft};
            constexpr size_t kCount = eastl::size(kSides);
            const auto quarters = static_cast<size_t>(std::lround(rotation / 90.0f));
            const auto side = static_cast<size_t>(eastl::find(eastl::begin(kSides), eastl::end(kSides), edge) - eastl::begin(kSides));
            return kStates[(side + kCount - quarters % kCount) % kCount];
        }

        /// The zone of the side of the ring a wall stack lies on, and its cell there
        TableBoardSlot StackSlot(int stack) {
            const WallCell cell = WallCellOf(stack);
            if (cell.row == 0 && cell.column < kWallRight) {
                return {TableBoardZones::wallTop, cell.column};
            }
            if (cell.column == kWallRight && cell.row < kWallBottom) {
                return {TableBoardZones::wallRight, cell.row};
            }
            if (cell.row == kWallBottom && cell.column > 0) {
                return {TableBoardZones::wallBottom, cell.column - 1};
            }
            return {TableBoardZones::wallLeft, cell.row - 1};
        }

        /// Where the item of @p slot lies for the viewer at @p viewer; @p cell is that of a discard in its seat's own pile
        TableBoardSlot BoardSlotAt(Seat viewer, const TileSlot& slot, int32_t cell) {
            if (slot.role == SlotRole::WallStack) {
                return StackSlot(slot.index);
            }
            if (slot.role == SlotRole::Indicator) {
                return {TableBoardZones::indicators, slot.part * kIndicatorsPerRow + slot.index};
            }
            const TableBoardSideZones& side = TableBoardZones::Side(SeatPosition(viewer, slot.seat));
            switch (slot.role) {
                case SlotRole::HandTile:
                    return {side.hand, slot.index};
                case SlotRole::MeldTile:
                    return {side.melds[static_cast<size_t>(slot.index)], slot.part};
                case SlotRole::BonusTile:
                    return {side.bonus, slot.index};
                case SlotRole::DiscardTile:
                    return {side.discards, cell};
                case SlotRole::WallStack:
                case SlotRole::Indicator:
                    break;
            }
            return {};
        }

        /// Calls @p visit with each slot of @p layout, in the order of the slots, and where its item lies for the layout's viewer, until
        /// it answers true; returns the slot it answered so for, null when for none
        const TileSlot* VisitBoardSlots(const TableLayout& layout, auto&& visit) {
            Array<int32_t, kSeatCount> piles{};
            for (const TileSlot& slot : layout.slots) {
                // The index of a discard in its zone is its cell in the seat's own pile
                const int32_t cell = slot.role == SlotRole::DiscardTile ? piles[slot.seat]++ : 0;
                if (visit(slot, BoardSlotAt(layout.viewer, slot, cell))) {
                    return &slot;
                }
            }
            return nullptr;
        }

        /// Calls @p visit with what each slot of the layout is to show, in the order of the slots
        void ForEachShown(const TableBoardInput& table, auto&& visit) {
            const Seat viewer = table.layout.viewer;
            VisitBoardSlots(table.layout, [&](const TileSlot& slot, const TableBoardSlot& at) {
                const auto flight = eastl::find_if(table.flights.begin(), table.flights.end(), [&](const TileFlight& candidate) { return candidate.key.Matches(slot); });
                const bool flown = table.sources != nullptr && flight != table.flights.end();
                SlotShown shown;
                shown.zone = at.zone;
                shown.index = at.index;
                if (flown) {
                    shown.flown = true;
                    if (const Optional<TableBoardSlot> source = TableBoardSlotOf(*table.sources, flight->source)) {
                        shown.from = source->zone;
                        shown.fromIndex = source->index;
                    }
                }
                const Optional<Tile> tile = TileOfSlot(table.hand, slot, table.faceUp[slot.seat]);
                if (tile && tile->IsValid()) {
                    shown.face = FaceOf(*tile);
                } else {
                    const BackFaces& backs = BackFacesOf(*table.backs);
                    shown.face = slot.role == SlotRole::WallStack ? backs.stack : backs.back;
                }
                if (tile && tile->IsValid() && slot.role != SlotRole::Indicator) {
                    shown.tile = *tile;
                } else {
                    shown.placeKey = PlaceKey(slot);
                }
                // A turned tile's shadow has to fall down and to the right all the same
                shown.Add(slot.rotation == kLeftSeatRotation, States::turnedLeft);
                shown.Add(slot.rotation == kRightSeatRotation, States::turnedRight);
                if (slot.claimEdge != Edge::None) {
                    shown.Add(true, ClaimState(slot.claimEdge, slot.rotation));
                }
                if (slot.role == SlotRole::HandTile && slot.seat == viewer) {
                    if (static_cast<size_t>(slot.index) < table.marks.size()) {
                        AddMarks(table.marks[static_cast<size_t>(slot.index)], shown);
                    }
                } else {
                    shown.prefab = slot.role == SlotRole::WallStack ? PoolString(Prefabs::stack) : PoolString(Prefabs::tile);
                }
                if (slot.role == SlotRole::DiscardTile) {
                    shown.Add(slot.index == table.pendingDiscard, States::pending);
                    shown.Add(slot.index == table.lastDiscard, States::lastDiscard);
                }
                visit(shown);
                return false;
            });
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (!HasRiichiStick(table.hand, seat)) {
                    continue;
                }
                SlotShown shown;
                shown.zone = TableBoardZones::Side(SeatPosition(viewer, seat)).stick;
                shown.prefab = Prefabs::stick;
                shown.placeKey = kStickKeys + seat;
                visit(shown);
            }
        }

        /// The keys of the face-up tiles while a view is written over the former one
        class FaceUpKeys {
        public:
            explicit FaceUpKeys(const BoardView& former) {
                for (const BoardViewItem& item : former.items) {
                    if (item.key >= 1 && item.key <= kFaceUpKeys) {
                        _former[item.key - 1] = {item.zone, item.index, true, false};
                    }
                }
            }

            /// The key @p tile had in this slot, now taken; 0 when another face or none was there
            uint32_t Stay(Tile tile, PoolString zone, int32_t index) {
                for (uint32_t key = FirstOf(tile); key < FirstOf(tile) + kCopiesPerTile; ++key) {
                    Copy& copy = _former[key - 1];
                    if (copy.shown && copy.zone == zone && copy.index == index) {
                        copy.taken = true;
                        return key;
                    }
                }
                return 0;
            }

            /// For a tile that came to its slot: the key of the same face that left its own, else a free one. 0, which the board refuses,
            /// for more copies than a set holds
            uint32_t Take(Tile tile) {
                for (const bool shown : {true, false}) {
                    for (uint32_t key = FirstOf(tile); key < FirstOf(tile) + kCopiesPerTile; ++key) {
                        Copy& copy = _former[key - 1];
                        if (copy.shown == shown && !copy.taken) {
                            copy.taken = true;
                            return key;
                        }
                    }
                }
                return 0;
            }

        private:
            struct Copy {
                PoolString zone;
                int32_t index = 0;
                bool shown = false;
                bool taken = false;
            };

            [[nodiscard]] static uint32_t FirstOf(Tile tile) {
                return 1 + FaceIndexOf(tile) * kCopiesPerTile;
            }

            Array<Copy, kFaceUpKeys> _former{};
        };

        template <typename T>
        bool Assign(T& target, const T& value) {
            if (target == value) {
                return false;
            }
            target = value;
            return true;
        }

        [[nodiscard]] bool SameStates(const BoardViewItem& item, Span<const PoolString> states) {
            return item.states.size() == states.size() && eastl::equal(item.states.begin(), item.states.end(), states.begin());
        }

    }  // namespace

    const TableBoardSideZones& TableBoardZones::Side(int position) {
        static const Array<TableBoardSideZones, kSeatCount> sides{{
            {Zones::handBottom, Zones::discardsBottom, Zones::bonusBottom, Zones::stickBottom, {Zones::meldBottom0, Zones::meldBottom1, Zones::meldBottom2, Zones::meldBottom3}},
            {Zones::handRight, Zones::discardsRight, Zones::bonusRight, Zones::stickRight, {Zones::meldRight0, Zones::meldRight1, Zones::meldRight2, Zones::meldRight3}},
            {Zones::handTop, Zones::discardsTop, Zones::bonusTop, Zones::stickTop, {Zones::meldTop0, Zones::meldTop1, Zones::meldTop2, Zones::meldTop3}},
            {Zones::handLeft, Zones::discardsLeft, Zones::bonusLeft, Zones::stickLeft, {Zones::meldLeft0, Zones::meldLeft1, Zones::meldLeft2, Zones::meldLeft3}},
        }};
        return sides[static_cast<size_t>(position)];
    }

    Optional<TableBoardSlot> TableBoardSlotOf(const TableLayout& layout, const SlotKey& key) {
        Optional<TableBoardSlot> found;
        VisitBoardSlots(layout, [&](const TileSlot& slot, const TableBoardSlot& at) {
            if (!key.Matches(slot)) {
                return false;
            }
            found = at;
            return true;
        });
        return found;
    }

    const TileSlot* TableSlotAt(const TableLayout& layout, PoolString zone, int32_t index) {
        return VisitBoardSlots(layout, [&](const TileSlot& /*slot*/, const TableBoardSlot& at) { return at.zone == zone && at.index == index; });
    }

    bool WriteTableBoardView(const TableBoardInput& table, BoardView& view) {
        FaceUpKeys keys(view);
        // The tiles that stay take their keys first, so that none goes to a tile that came
        ForEachShown(table, [&](const SlotShown& shown) {
            if (shown.tile.IsValid() && !shown.flown) {
                keys.Stay(shown.tile, shown.zone, shown.index);
            }
        });

        bool changed = false;
        size_t count = 0;
        ForEachShown(table, [&](const SlotShown& shown) {
            if (count == view.items.size()) {
                view.items.emplace_back();
                changed = true;
            }
            BoardViewItem& item = view.items[count++];
            // A flown face takes its key below, once every other tile has its own
            if (!shown.flown || !shown.tile.IsValid()) {
                uint32_t key = shown.placeKey;
                if (shown.tile.IsValid()) {
                    const uint32_t stayed = keys.Stay(shown.tile, shown.zone, shown.index);
                    key = stayed != 0 ? stayed : keys.Take(shown.tile);
                }
                changed |= Assign(item.key, key);
            }
            changed |= Assign(item.zone, shown.zone);
            changed |= Assign(item.index, shown.index);
            changed |= Assign(item.face, shown.face);
            changed |= Assign(item.prefab, shown.prefab);
            changed |= Assign(item.from, shown.from);
            changed |= Assign(item.fromIndex, shown.fromIndex);
            if (!SameStates(item, shown.States())) {
                item.states.assign(shown.States().begin(), shown.States().end());
                changed = true;
            }
        });
        changed |= count != view.items.size();
        view.items.resize(count);
        if (!table.flights.empty()) {
            size_t at = 0;
            ForEachShown(table, [&](const SlotShown& shown) {
                BoardViewItem& item = view.items[at++];
                if (shown.flown && shown.tile.IsValid()) {
                    changed |= Assign(item.key, keys.Take(shown.tile));
                }
            });
        }
        return changed;
    }

    bool TableBoardViewShows(const TableBoardInput& table, const BoardView& view) {
        bool shows = true;
        size_t count = 0;
        // The keys follow: a face-up tile in its slot keeps its own, a face-down one has that of its place
        ForEachShown(table, [&](const SlotShown& shown) {
            if (count >= view.items.size()) {
                shows = false;
                return;
            }
            const BoardViewItem& item = view.items[count++];
            shows = shows && item.zone == shown.zone && item.index == shown.index && item.face == shown.face && SameStates(item, shown.States());
        });
        return shows && count == view.items.size();
    }

}  // namespace BECore::Mahjong
