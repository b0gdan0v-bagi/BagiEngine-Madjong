#include <BECore/GameManager/CoreManager.h>
#include <BECore/Scene/Components/ParticleEmitterComponent.h>
#include <BECore/Scene/Components/QuadRendererComponent.h>
#include <BECore/Scene/Components/SpriteRendererComponent.h>
#include <BECore/Scene/NodeBox.h>
#include <BECore/Time/FrameDemand.h>
#include <Common/LogRecorder.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/TableBursts.h>
#include <Mahjong/Table/TileFlights.h>
#include <cmath>
#include <numbers>
#include <tests/TableShapeTestSupport.h>

/// The table's tiles on the item board, on the shipped scene.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kSeat1HoldsAChowGap = "4p 6p 8p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";
        constexpr const char* kSeat1HoldsThree5p = "5p 5p 5p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd";
        constexpr const char* kThree1pHand = "1p 1p 1p 4s 7s 1m 4m 7m 4p 7p Sw Ew Gd";
        /// Holds a pair of 4p, which no seat can claim
        constexpr const char* kPairHand = "4p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd";
        constexpr const char* kSeat1HoldsRedPair = "3p 4p 6p 7p 3s 4s 6s 7s 1m 9m Nw Rd Rd";
        /// Waits on the 5p between its 4p and 6p
        constexpr const char* kWaitsOn5p = "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s Rd Rd";

        /// One tile the board is to fly: from a slot of the table it shows to a slot of the next one
        struct Flight {
            SlotKey from;
            SlotKey to;
        };

        SlotKey HandKey(Seat seat, int index) {
            return {SlotRole::HandTile, seat, index, 0};
        }

        SlotKey PileKey(Seat seat, int entry) {
            return {SlotRole::DiscardTile, seat, entry, 0};
        }

        SlotKey MeldKey(Seat seat, int meld, int part) {
            return {SlotRole::MeldTile, seat, meld, part};
        }

        /// Puts @p count tiles of the live wall on the pile as discards of @p seat
        void DiscardFromTheLiveWall(HandState& state, Seat seat, int count) {
            for (int i = 0; i < count; ++i) {
                state.discards.push_back({state.live.back(), seat});
                state.live.pop_back();
            }
        }

        /// What the test reads of one item of the board
        struct ShownItem {
            PoolString zone;
            PoolString face;
            Vector<PoolString> states;
        };

        /// The stack of the wall a tile is drawn from
        const TileSlot* LastWallStack(const TableLayout& layout) {
            const TileSlot* last = nullptr;
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::WallStack && (last == nullptr || slot.index > last->index)) {
                    last = &slot;
                }
            }
            return last;
        }

        const TileSlot* SlotAt(const TableLayout& layout, const SlotKey& key) {
            for (const TileSlot& slot : layout.slots) {
                if (key.Matches(slot)) {
                    return &slot;
                }
            }
            return nullptr;
        }

        /// The source of a draw
        SlotKey WallKey(const TableLayout& layout) {
            return SlotKey::Of(Require(LastWallStack(layout)));
        }

        /// The source of a tile that leaves a hand of backs
        SlotKey MiddleKey(const TableLayout& layout, Seat seat) {
            int count = 0;
            for (const TileSlot& slot : layout.slots) {
                count += slot.role == SlotRole::HandTile && slot.seat == seat ? 1 : 0;
            }
            return HandKey(seat, count / 2);
        }

        /// The flights of the first set of @p seat: its claimed tile from @p claimed, the others from @p others
        Vector<Flight> ClaimFlights(const TableLayout& after, Seat seat, const SlotKey& claimed, const SlotKey& others) {
            Vector<Flight> flights;
            for (const TileSlot& slot : after.slots) {
                if (slot.role == SlotRole::MeldTile && slot.seat == seat && slot.index == 0) {
                    flights.push_back({slot.claimEdge != Edge::None ? claimed : others, SlotKey::Of(slot)});
                }
            }
            return flights;
        }

        Vec2 CentreOf(const Rect& rect) {
            return {rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f};
        }

        class MahjongTableBoardTest : public MahjongTableShapeTestBase {
        protected:
            /// Every slot of the layout has one draw of a tile and nothing else does: the board draws them all and the table none
            void ExpectEachTileDrawnOnce(const char* what) const {
                EXPECT_EQ(TileCalls().size(), _table->GetLayout().slots.size()) << what;
            }

            const Vector<Tile>& Concealed() const {
                return Hand().GetHand(_table->GetLayout().viewer).concealed;
            }

            /// The key of the item at `index` of `zone` as the board has it now; 0 when there is none
            uint32_t KeyIn(PoolString zone, int index) const {
                uint32_t key = 0;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    if (item.zone == zone && item.index == index) {
                        key = item.key;
                    }
                });
                return key;
            }

            /// The key of the item on the viewer's hand slot `index`; 0, and a failure, when there is none
            uint32_t KeyAt(int index) const {
                const uint32_t key = KeyIn(TableBoardZones::Side(0).hand, index);
                EXPECT_NE(key, 0u) << "no item at hand slot " << index;
                return key;
            }

            size_t HandItems() const {
                size_t count = 0;
                for (int position = 0; position < kSeatCount; ++position) {
                    count += ItemsIn(TableBoardZones::Side(position).hand);
                }
                return count;
            }

            /// Each hand slot of the last drawn layout has the item of the slot's index in its seat's zone, turned as the slot and as large,
            /// on it: a face for the viewer's and, where `faceUp`, for the others', a back else
            void ExpectHandsOnTheSlots(const char* what, bool faceUp) const {
                const TableLayout& layout = _table->GetLayout();
                size_t slots = 0;
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role != SlotRole::HandTile) {
                        continue;
                    }
                    ++slots;
                    const uint32_t key = KeyIn(TableBoardZones::Side(SeatPosition(layout.viewer, slot.seat)).hand, slot.index);
                    ASSERT_NE(key, 0u) << what << ": seat " << slot.seat << " tile " << slot.index;
                    const SceneNode* node = TileBoard()->FindItemNode(key);
                    ASSERT_NE(node, nullptr);
                    EXPECT_TRUE(SameRect(ItemRect(key), UprightRect(slot.rect, slot.rotation), kPixel)) << what << ": seat " << slot.seat << " tile " << slot.index;
                    EXPECT_NEAR(std::remainder(node->FindTransform()->GetRotationDegrees() - slot.rotation, 360.0f), 0.0f, kPixel) << what << ": seat " << slot.seat;
                    const Tile tile = Hand().GetHand(slot.seat).concealed[static_cast<size_t>(slot.index)];
                    const Optional<ShownItem> item = ItemOf(key);
                    ASSERT_TRUE(item.has_value());
                    EXPECT_EQ(item->face, faceUp || slot.seat == layout.viewer ? FaceOf(tile) : "Back"_intern) << what << ": seat " << slot.seat << " tile " << slot.index;
                }
                EXPECT_EQ(HandItems(), slots) << what;
            }

            /// Each tile of another seat's hand has its item, in the air or at rest. Returns how many are in the air
            size_t ExpectEveryHiddenHandTileOnTheBoard(const char* what) const {
                const TableLayout& layout = _table->GetLayout();
                size_t flying = 0;
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role != SlotRole::HandTile || slot.seat == layout.viewer) {
                        continue;
                    }
                    const uint32_t key = KeyIn(TableBoardZones::Side(SeatPosition(layout.viewer, slot.seat)).hand, slot.index);
                    EXPECT_NE(key, 0u) << what << ": seat " << slot.seat << " tile " << slot.index;
                    flying += TileBoard()->IsMoving(key) ? 1 : 0;
                }
                return flying;
            }

            /// Each item of the board as `board_state` names it: its key, place, face and states
            Vector<String> ShownLines() const {
                Vector<String> lines;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    String line = Format("{} {} {} {}", item.key, item.zone.CStr(), item.index, item.face.CStr());
                    for (const PoolString& state : item.viewStates) {
                        line += Format(" {}", state.CStr());
                    }
                    lines.push_back(eastl::move(line));
                });
                return lines;
            }

            bool AnyItemMoves() const {
                bool moving = false;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) { moving = moving || TileBoard()->IsMoving(item.key); });
                return moving;
            }

            /// The rectangle of the root of the item of `key` in the units of the scene; empty, and a failure, when there is none
            Rect ItemRect(uint32_t key) const {
                const SceneNode* node = TileBoard()->FindItemNode(key);
                if (node == nullptr) {
                    ADD_FAILURE() << "no item " << key;
                    return {};
                }
                return ReadNodeBox(*node->FindTransform(), node->FindRect()).rect;
            }

            Optional<ShownItem> ItemOf(uint32_t key) const {
                Optional<ShownItem> found;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    if (item.key == key) {
                        found = ShownItem{item.zone, item.face, Vector<PoolString>(item.viewStates.begin(), item.viewStates.end())};
                    }
                });
                return found;
            }

            /// What the test reads of one slot of a pile: the slot of the last drawn layout and the item the board has for it, if any
            struct PileSlot {
                TileSlot slot;
                uint32_t key = 0;
            };

            /// Every discard slot of the last drawn layout, with the key of the item on its cell of its pile; 0 where the board has none
            Vector<PileSlot> PileSlots() const {
                const TableLayout& layout = _table->GetLayout();
                Array<int, kSeatCount> cells{};
                Vector<PileSlot> slots;
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role != SlotRole::DiscardTile) {
                        continue;
                    }
                    const PoolString zone = TableBoardZones::Side(SeatPosition(layout.viewer, slot.seat)).discards;
                    const int cell = cells[slot.seat]++;
                    PileSlot found{.slot = slot};
                    TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                        if (item.zone == zone && item.index == cell) {
                            found.key = item.key;
                        }
                    });
                    slots.push_back(found);
                }
                return slots;
            }

            size_t PileItems() const {
                size_t count = 0;
                for (int position = 0; position < kSeatCount; ++position) {
                    count += ItemsIn(TableBoardZones::Side(position).discards);
                }
                return count;
            }

            /// Each pile tile has its item, in the air or at rest, and there is no other. Returns how many are in the air
            size_t ExpectEveryDiscardOnTheBoard(const char* what) const {
                size_t flying = 0;
                const Vector<PileSlot> slots = PileSlots();
                for (const PileSlot& pile : slots) {
                    EXPECT_NE(pile.key, 0u) << what << ": entry " << pile.slot.index;
                    flying += TileBoard()->IsMoving(pile.key) ? 1 : 0;
                }
                EXPECT_EQ(PileItems(), slots.size()) << what;
                return flying;
            }

            /// The items of the four sides of the wall ring
            size_t WallItems() const {
                return ItemsIn(TableBoardZones::wallTop) + ItemsIn(TableBoardZones::wallRight) + ItemsIn(TableBoardZones::wallBottom) + ItemsIn(TableBoardZones::wallLeft);
            }

            /// Each stack of the layout has one item of the wall on its cell, with the face `face`, and there is no other
            void ExpectStacksOnTheSlots(const char* what, PoolString face) const {
                Vector<Pair<PoolString, uint32_t>> items;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    if (item.zone == TableBoardZones::wallTop || item.zone == TableBoardZones::wallRight || item.zone == TableBoardZones::wallBottom || item.zone == TableBoardZones::wallLeft) {
                        items.emplace_back(item.face, item.key);
                    }
                });
                size_t stacks = 0;
                for (const TileSlot& slot : _table->GetLayout().slots) {
                    if (slot.role != SlotRole::WallStack) {
                        continue;
                    }
                    ++stacks;
                    size_t on = 0;
                    for (const auto& [shown, key] : items) {
                        on += SameRect(ItemRect(key), slot.rect, kPixel) ? 1 : 0;
                    }
                    EXPECT_EQ(on, 1u) << what << ": stack " << slot.index;
                }
                EXPECT_EQ(items.size(), stacks) << what;
                for (const auto& [shown, key] : items) {
                    EXPECT_EQ(shown, face) << what;
                }
            }

            /// A hand whose wall has `tiles` tiles left
            HandModel ModelWithWall(int tiles) const {
                HandState state = MakeModel(SpecOf(kPlainHand, "5p")).Capture();
                state.live.assign(static_cast<size_t>(tiles), T("1s"));
                state.loose.clear();
                state.dead.clear();
                return HandModel::ForDisplay(state);
            }

            /// Each pile tile of the layout has an item turned as its slot and as large, on it
            void ExpectPilesOnTheSlots(const char* what) const {
                const Vector<PileSlot> slots = PileSlots();
                EXPECT_EQ(PileItems(), slots.size()) << what;
                for (const PileSlot& pile : slots) {
                    ASSERT_NE(pile.key, 0u) << what << ": entry " << pile.slot.index;
                    const SceneNode* node = TileBoard()->FindItemNode(pile.key);
                    ASSERT_NE(node, nullptr);
                    EXPECT_TRUE(SameRect(ItemRect(pile.key), UprightRect(pile.slot.rect, pile.slot.rotation), kPixel)) << what << ": entry " << pile.slot.index;
                    EXPECT_NEAR(std::remainder(node->FindTransform()->GetRotationDegrees() - pile.slot.rotation, 360.0f), 0.0f, kPixel) << what << ": entry " << pile.slot.index;
                }
            }

            /// One tile of a meld or a bonus row as the layout has it, and where the board keeps it
            struct StripSlot {
                TileSlot slot;
                PoolString zone;
                int index = 0;
                uint32_t key = 0;
            };

            /// Every meld and bonus slot of the last drawn layout, with the key of its item; 0 where the board has none
            Vector<StripSlot> StripSlots() const {
                const TableLayout& layout = _table->GetLayout();
                Vector<StripSlot> slots;
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role != SlotRole::MeldTile && slot.role != SlotRole::BonusTile) {
                        continue;
                    }
                    const TableBoardSideZones& side = TableBoardZones::Side(SeatPosition(layout.viewer, slot.seat));
                    const bool meld = slot.role == SlotRole::MeldTile;
                    StripSlot found{.slot = slot, .zone = meld ? side.melds[static_cast<size_t>(slot.index)] : side.bonus, .index = meld ? slot.part : slot.index};
                    TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                        if (item.zone == found.zone && item.index == found.index) {
                            found.key = item.key;
                        }
                    });
                    slots.push_back(found);
                }
                return slots;
            }

            /// Each meld and bonus tile of the layout has an item turned as its slot and as large, on it
            void ExpectStripsOnTheSlots(const char* what) const {
                const Vector<StripSlot> slots = StripSlots();
                size_t items = 0;
                for (int position = 0; position < kSeatCount; ++position) {
                    const TableBoardSideZones& side = TableBoardZones::Side(position);
                    items += ItemsIn(side.bonus);
                    for (const PoolString& meld : side.melds) {
                        items += ItemsIn(meld);
                    }
                }
                EXPECT_EQ(items, slots.size()) << what;
                for (const StripSlot& strip : slots) {
                    ASSERT_NE(strip.key, 0u) << what << ": " << strip.zone.CStr() << " " << strip.index;
                    const SceneNode* node = TileBoard()->FindItemNode(strip.key);
                    ASSERT_NE(node, nullptr);
                    EXPECT_TRUE(SameRect(ItemRect(strip.key), UprightRect(strip.slot.rect, strip.slot.rotation), kPixel)) << what << ": " << strip.zone.CStr() << " " << strip.index;
                    EXPECT_NEAR(std::remainder(node->FindTransform()->GetRotationDegrees() - strip.slot.rotation, 360.0f), 0.0f, kPixel) << what << ": " << strip.zone.CStr();
                }
            }

            /// The kind of the meld `index` of `seat` where every seat has `perSeat` sets: no kind is in two, as a set holds four tiles of each
            static Tile KindOfSet(Seat seat, int index, int perSeat) {
                return Tile(static_cast<uint8_t>(seat * perSeat + index));
            }

            /// The name of the face of @p tile
            static PoolString FaceOf(Tile tile) {
                return PoolString::Intern(SpriteName(tile).substr(StringView(kSpritePrefix).size()));
            }

            /// Every seat with four kongs, the first of them concealed, and `bonus` bonus tiles by seat
            HandModel ModelWithSets(const Array<int, kSeatCount>& bonus) const {
                HandState state = MakeModel(SpecOf(kPlainHand, "5p")).Capture();
                state.drawnTile = Tile{};
                const char* const flowers[] = {"F1", "F2", "F3", "F4", "T1", "T2", "T3", "T4"};
                int next = 0;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    PlayerHand& held = state.hands[seat];
                    held.concealed = {T("9s")};
                    held.melds.clear();
                    for (int i = 0; i < kMaxMelds; ++i) {
                        const auto from = static_cast<Seat>((seat + 1 + i % 3) % kSeatCount);
                        const Tile kind = KindOfSet(seat, i, kMaxMelds);
                        held.melds.push_back({.kind = MeldKind::Kong, .concealed = i == 0, .first = kind, .from = i == 0 ? seat : from, .fromDiscard = i != 0, .claimed = kind});
                    }
                    held.bonus.clear();
                    for (int i = 0; i < bonus[seat]; ++i) {
                        held.bonus.push_back(T(flowers[next++ % 8]));
                    }
                }
                return HandModel::ForDisplay(state);
            }

            /// Every seat with a pung claimed from each of the three others
            HandModel ModelWithEveryClaim() const {
                HandState state = MakeModel(SpecOf(kPlainHand, "5p")).Capture();
                state.drawnTile = Tile{};
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    PlayerHand& held = state.hands[seat];
                    held.concealed = {T("9s")};
                    held.melds.clear();
                    for (int offset = 1; offset < kSeatCount; ++offset) {
                        const Tile kind = KindOfSet(seat, offset - 1, kSeatCount - 1);
                        held.melds.push_back({.kind = MeldKind::Pung, .first = kind, .from = static_cast<Seat>((seat + offset) % kSeatCount), .fromDiscard = true, .claimed = kind});
                    }
                }
                return HandModel::ForDisplay(state);
            }

            /// A hand with `perSeat` discards of each seat, and `more` of seats 0 and 1 on top, so their rows are squeezed. The faces take
            /// turns over the kinds, as a set holds four of each
            HandModel ModelWithPiles(int perSeat, int more) const {
                HandState state = MakeModel(SpecOf(kPlainHand, "5p")).Capture();
                const int even = perSeat * kSeatCount;
                for (int entry = 0; entry < even + more; ++entry) {
                    const auto seat = static_cast<Seat>(entry < even ? entry % kSeatCount : entry % 2);
                    state.discards.push_back({Tile(static_cast<uint8_t>(entry % kKindCount)), seat});
                }
                return HandModel::ForDisplay(state);
            }

            /// Flights on and the viewer about to draw the 8s: seat 3 holds its drawn Wd; the board shows the hand already
            void StartBeforeTheDraw() {
                UseFlights();
                HandModel model = MakeModel(SpecOf(kPlainHand, "9p Gd Rd Wd 8s"));
                ASSERT_TRUE(Lap(model, "9p Gd Rd"));
                ASSERT_NO_FATAL_FAILURE(StartWith(DesignWindowOf(TableShape::Landscape), kDefaultSeatSetup, model));
                Draw();
            }

            /// Changes the hand as a move of the game does and lets the table publish it, before any draw sees it
            void Play(FunctionRef<void(HandModel&)> move) {
                move(_game->GetMatch().Hand());
                _game->GetSession().MarkChanged();
                UpdateScene();
            }

            void DiscardOfSeat3MakesTheViewerDraw() {
                Play([](HandModel& hand) { ASSERT_TRUE(hand.Discard(kSeat3, T("Wd")).has_value()); });
            }

            /// The item of `key` stands and is turned as `place` says
            void ExpectPlaced(uint32_t key, const TilePose& place, const char* what) const {
                const SceneNode* node = TileBoard()->FindItemNode(key);
                ASSERT_NE(node, nullptr) << what;
                const Rect rect = ItemRect(key);
                EXPECT_TRUE(SameRect(rect, place.upright, kPixel)) << what << ": " << rect.x << "," << rect.y << " " << rect.w << "x" << rect.h << ", not " << place.upright.x << "," << place.upright.y
                                                                   << " " << place.upright.w << "x" << place.upright.h;
                EXPECT_NEAR(std::remainder(node->FindTransform()->GetRotationDegrees() - place.rotation, 360.0f), 0.0f, kPixel) << what;
            }

            /// One batch as the board plays it. `move` changes the hand and the table publishes it before a draw (`drawFirst`: after one). The
            /// item of each flight's slot shows what that slot shows, starts on its source slot, is half way at half the time and lands
            /// (`PoseBetween`); besides them only a hand that closes up moves
            void ExpectFlights(const char* what, FunctionRef<void(HandModel&)> move, FunctionRef<Vector<Flight>(const TableLayout&, const TableLayout&)> flightsOf, bool drawFirst = false) {
                const TableLayout before = _table->GetLayout();
                if (drawFirst) {
                    move(_game->GetMatch().Hand());
                    _game->GetSession().MarkChanged();
                    DrawOnly();
                    EXPECT_FALSE(AnyItemMoves()) << what << ": the board waits for its update";
                    UpdateScene();
                    DrawOnly();
                } else {
                    Play(move);
                    Draw();
                }
                const TableLayout after = _table->GetLayout();
                const Vector<Flight> flights = flightsOf(before, after);
                ASSERT_FALSE(flights.empty()) << what;

                struct Flying {
                    uint32_t key = 0;
                    FlightOrigin from;
                    TileSlot to;
                };
                const TableSession& session = _game->GetSession();
                const bool allFaces = session.GetPhase() != SessionPhase::Playing || session.PersonCount() == 0;
                const Seat faceSeat = session.HandoffPending() ? kNoSeat : session.Viewer();
                Vector<Flying> flying;
                for (const Flight& flight : flights) {
                    const TileSlot* from = SlotAt(before, flight.from);
                    const TileSlot* to = SlotAt(after, flight.to);
                    const Optional<TableBoardSlot> at = TableBoardSlotOf(after, flight.to);
                    ASSERT_NE(from, nullptr) << what;
                    ASSERT_NE(to, nullptr) << what;
                    ASSERT_TRUE(at.has_value()) << what;
                    const uint32_t key = KeyIn(at->zone, at->index);
                    ASSERT_NE(key, 0u) << what << ": " << at->zone.CStr() << " " << at->index;
                    const Optional<ShownItem> item = ItemOf(key);
                    ASSERT_TRUE(item.has_value()) << what;
                    const Optional<Tile> shown = Expected(*to, allFaces, faceSeat);
                    EXPECT_EQ(item->face, shown ? FaceOf(*shown) : "Back"_intern) << what << ": " << at->zone.CStr() << " " << at->index;
                    flying.push_back({key, FlightOrigin{from->rect, from->rotation}, *to});
                }
                const auto expectAll = [&](float eased) {
                    for (const Flying& tile : flying) {
                        ExpectPlaced(tile.key, PoseBetween(tile.from, tile.to, eased), what);
                    }
                };
                for (const Flying& tile : flying) {
                    EXPECT_TRUE(TileBoard()->IsMoving(tile.key)) << what;
                }
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    if (!item.moving || eastl::any_of(flying.begin(), flying.end(), [&](const Flying& tile) { return tile.key == item.key; })) {
                        return;
                    }
                    bool inHand = false;
                    for (int position = 0; position < kSeatCount; ++position) {
                        inHand = inHand || item.zone == TableBoardZones::Side(position).hand;
                    }
                    EXPECT_TRUE(inHand) << what << ": " << item.zone.CStr() << " " << item.index << " moves";
                });
                expectAll(0.0f);
                ExpectEachTileDrawnOnce(what);

                AdvanceTime(kHalfFlight);
                Draw();
                expectAll(Ease(kTileFlightEase, 0.5f));
                ExpectEachTileDrawnOnce(what);

                AdvanceTime(kHalfFlight);
                Draw();
                for (const Flying& tile : flying) {
                    EXPECT_FALSE(TileBoard()->IsMoving(tile.key)) << what;
                }
                expectAll(1.0f);
                ExpectEachTileDrawnOnce(what);
            }

            /// Flights on and `model` on the table, which the board shows
            void StartShown(const HandModel& model, const SeatSetup& seats = kDefaultSeatSetup) {
                UseFlights();
                ASSERT_NO_FATAL_FAILURE(StartWith(DesignWindowOf(TableShape::Landscape), seats, model));
                Draw();
            }

            void ExpectCentre(uint32_t key, const Vec2& expected) const {
                const Vec2 centre = CentreOf(ItemRect(key));
                EXPECT_NEAR(centre.x, expected.x, kPixel);
                EXPECT_NEAR(centre.y, expected.y, kPixel);
            }

            /// The particles of a won hand's burst alive on the node `Bursts`
            size_t WinParticles() const {
                const IntrusivePtr<SceneNode> bursts = BurstsNodeOf(TableScene());
                const SceneNode* emitter = FindChild(bursts.Get(), "BurstWin"_intern);
                if (emitter == nullptr) {
                    ADD_FAILURE() << "the scene has no emitter of the win";
                    return 0;
                }
                return emitter->GetComponent<ParticleEmitterComponent>()->GetLiveCount();
            }

            /// Changes the hand and has the table see it: the update first, or the draw first
            void Show(FunctionRef<void(HandModel&)> move, bool drawFirst) {
                if (drawFirst) {
                    move(_game->GetMatch().Hand());
                    _game->GetSession().MarkChanged();
                    DrawOnly();
                    UpdateScene();
                } else {
                    Play(move);
                    Draw();
                }
            }

            /// Seat 1, which waits on the 5p, is to claim the one seat 2 has just discarded
            HandModel ModelToWinOnADiscard() const {
                FixedWallSpec spec = SpecOf(kPlainHand, "9p Gd 5p");
                spec.hands[kSeat1] = kWaitsOn5p;
                HandModel model = MakeModel(spec);
                EXPECT_TRUE(Lap(model, "9p Gd", {kSeat1}));
                EXPECT_TRUE(model.Discard(kSeat2, T("5p")).has_value());
                return model;
            }

            static SceneNode* FindChild(const SceneNode* node, PoolString name) {
                if (node != nullptr) {
                    for (const auto& child : node->GetChildren()) {
                        if (child->GetName() == name) {
                            return child.Get();
                        }
                    }
                }
                return nullptr;
            }

            /// The child `name` of the tile of the item of `key`, below the node the state `raised` lifts; null when there is none
            SceneNode* ChildOf(uint32_t key, PoolString name) const {
                return FindChild(FindChild(TileBoard()->FindItemNode(key), "Body"_intern), name);
            }

            /// Where the tile of the item of `key` is seen, a selected one above its slot; empty, and a failure, when there is none
            Rect TileRect(uint32_t key) const {
                const SceneNode* face = ChildOf(key, "Face"_intern);
                if (face == nullptr) {
                    ADD_FAILURE() << "no face of item " << key;
                    return {};
                }
                return ReadNodeBox(*face->FindTransform(), face->FindRect()).rect;
            }

            bool Shows(int index, const char* mark) const {
                const SceneNode* node = ChildOf(KeyAt(index), PoolString::Intern(mark));
                EXPECT_NE(node, nullptr) << mark;
                return node != nullptr && node->IsVisible();
            }

            size_t ItemsIn(PoolString zone) const {
                size_t count = 0;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) { count += item.zone == zone ? 1 : 0; });
                return count;
            }

            /// Every hand slot of the viewer holds the item of its tile, and shows the tile there (`raised`: of that index, above it)
            void ExpectItemsOnTheSlots(const char* what, Optional<int> raised = std::nullopt) const {
                const int count = static_cast<int>(Concealed().size());
                EXPECT_EQ(ItemsIn(TableBoardZones::Side(0).hand), static_cast<size_t>(count)) << what;
                for (int i = 0; i < count; ++i) {
                    const TileSlot* slot = HandSlot(i);
                    ASSERT_NE(slot, nullptr) << what << " " << i;
                    const Rect expected = raised == i ? RaisedRect(slot->rect) : slot->rect;
                    EXPECT_TRUE(SameRect(ItemRect(KeyAt(i)), slot->rect, kPixel)) << what << " item " << i;
                    EXPECT_TRUE(SameRect(TileRect(KeyAt(i)), expected, kPixel)) << what << " tile " << i;
                }
            }
        };

    }  // namespace

    TEST_F(MahjongTableBoardTest, TheItemsStandOnTheHandSlotsOfEveryShapeAndOfThePhoneProfile) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        bool phone = false;
        for (const MatrixWindow& window : windows) {
            ASSERT_NO_FATAL_FAILURE(StartIn(window));
            Draw();
            phone = phone || _table->GetLayout().profile.phone;
            ExpectItemsOnTheSlots(window.label.c_str());
        }
        EXPECT_TRUE(phone) << "no window of the list took the phone profile";
    }

    TEST_F(MahjongTableBoardTest, TheBoardShowsTheFacesAndEachTileIsDrawnOnce) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();

        const int count = static_cast<int>(Concealed().size());
        for (int i = 0; i < count; ++i) {
            const SceneNode* face = ChildOf(KeyAt(i), "Face"_intern);
            ASSERT_NE(face, nullptr);
            EXPECT_EQ(Require(face->GetComponent<SpriteRendererComponent>())._spriteId, PoolString::Intern(SpriteName(Concealed()[static_cast<size_t>(i)])));
        }
        ExpectEachTileDrawnOnce("the dealt hand");
    }

    TEST_F(MahjongTableBoardTest, TheFourHandsStandOnTheirSlotsInEveryShapeAsBacksWhileHiddenAndAsFacesWithNoPersonToHideThemFrom) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        constexpr SeatSetup kWatched{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer};
        for (const bool watched : {false, true}) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window, watched ? kWatched : kDefaultSeatSetup));
                Draw();

                const String what = Format("{}, watched {}", window.label, watched);
                ASSERT_NO_FATAL_FAILURE(ExpectHandsOnTheSlots(what.c_str(), watched));
                ExpectEachTileDrawnOnce(what.c_str());
            }
        }
    }

    TEST_F(MahjongTableBoardTest, SwappingHiddenTilesChangesNothingOfWhatTheBoardShows) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();
        const Vector<String> shown = ShownLines();
        ASSERT_FALSE(shown.empty());

        HandState state = Hand().Capture();
        eastl::swap(state.hands[kSeat1].concealed, state.hands[kSeat3].concealed);
        eastl::reverse(state.hands[kSeat2].concealed.begin(), state.hands[kSeat2].concealed.end());
        eastl::reverse(state.live.begin(), state.live.end());
        Lay(HandModel::ForDisplay(state));
        Draw();

        EXPECT_EQ(ShownLines(), shown);
    }

    TEST_F(MahjongTableBoardTest, TheHotSeatCoverAndAChangeOfViewerRebuildTheHandsWithoutAMove) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(SpecOf(kPlainHand, "5p"), kSeat0));
        _game->GetSession().Reveal();
        Draw();
        ASSERT_EQ(_table->GetLayout().viewer, kSeat0);
        ASSERT_NO_FATAL_FAILURE(ExpectHandsOnTheSlots("the first person", false));

        Lay(MakeModel(SpecOf(kPlainHand, "5p"), kSeat1));
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        Draw();
        EXPECT_FALSE(AnyItemMoves()) << "under the cover";
        TileBoard()->VisitShownItems([&](const BoardItemShown& item) { EXPECT_TRUE(item.face == "Back"_intern || item.face == "Stack"_intern) << item.zone.CStr() << " " << item.index; });

        _game->GetSession().Reveal();
        DrawOnly();
        EXPECT_FALSE(AnyItemMoves()) << "published before the draw with the new viewer";
        UpdateScene();
        EXPECT_FALSE(AnyItemMoves()) << "the new viewer's table";
        Draw();

        ASSERT_EQ(_table->GetLayout().viewer, kSeat1);
        ExpectHandsOnTheSlots("the second person", false);
    }

    TEST_F(MahjongTableBoardTest, ASelectedTileRisesAsOnTheTable) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        for (const MatrixWindow& window : windows) {
            ASSERT_NO_FATAL_FAILURE(StartIn(window));
            Draw();
            const Pair<float, float> point = HandTilePoint(window, 3);
            Tap(point.first, point.second);
            Draw();
            ASSERT_EQ(_table->SelectedHandIndex(), 3) << window.label.c_str();
            ExpectItemsOnTheSlots(window.label.c_str(), 3);
        }
    }

    TEST_F(MahjongTableBoardTest, TheDrawnTileAndTheWindTilesAreMarked) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();

        const Seat viewer = _table->GetLayout().viewer;
        const int drawn = IndexOf(viewer, T("9p"));
        const int wind = IndexOf(viewer, T("Ew"));  // the seat wind and the round wind
        for (int i = 0; i < static_cast<int>(Concealed().size()); ++i) {
            EXPECT_EQ(Shows(i, "Drawn"), i == drawn) << i;
            EXPECT_EQ(Shows(i, "WindBoth"), i == wind) << i;
            EXPECT_FALSE(Shows(i, "Veil")) << i;
            EXPECT_FALSE(Shows(i, "Chow")) << i;
        }
    }

    TEST_F(MahjongTableBoardTest, TheTilesAnOfferedChowTakesAreFramed) {
        ASSERT_NO_FATAL_FAILURE(Start(kPersonAtSeat1));
        Lay(ClaimWindowModel("4p 6p 2s 5s 8s 2m 5m 8m Ww Nw Ew Gd Rd"));
        Draw();
        Draw();  // the buttons are made by the first draw, the board reads them at the next update

        const Seat viewer = _table->GetLayout().viewer;
        ASSERT_EQ(viewer, kSeat1);
        const int four = IndexOf(viewer, T("4p"));
        const int six = IndexOf(viewer, T("6p"));
        for (int i = 0; i < static_cast<int>(Concealed().size()); ++i) {
            EXPECT_EQ(Shows(i, "Chow"), i == four || i == six) << i;
        }
    }

    TEST_F(MahjongTableBoardTest, WhileDeclaringTheTilesThatCannotAreVeiledAndOfADeclaredHandTheKeepingOnesHaveABar) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Lay(MakeModel(SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p"), kSeat0));
        Draw();
        EmitAction("MahjongDeclare", "on");
        Draw();
        Draw();  // as above
        const Seat viewer = _table->GetLayout().viewer;
        for (int i = 0; i < static_cast<int>(Concealed().size()); ++i) {
            const Tile tile = Concealed()[static_cast<size_t>(i)];
            EXPECT_EQ(Shows(i, "Veil"), tile != T("9p") && tile != T("Rd")) << i;
        }

        FixedWallSpec spec;
        spec.hands[kSeat0] = "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s Sw Sw";
        spec.hands[kSeat1] = "4p 6p 1m 2m 3m 4s 5s 6s 7m 8m 9m Nw Nw";
        spec.hands[kSeat2] = kSeat2Waits;
        spec.hands[kSeat3] = kSeat3Waits;
        spec.live = "Gd Rd Wd Gd 9s";
        HandModel declared = MakeModel(spec);
        ASSERT_TRUE(Lap(declared, "Gd Rd Wd Gd", {kSeat0, kSeat1, kSeat2, kSeat3}));
        Lay(declared);
        Draw();
        Draw();  // as above: the draw drops the declare switch
        const int drawn = IndexOf(viewer, T("9s"));
        EXPECT_TRUE(Shows(drawn, "Keeps"));
        EXPECT_FALSE(Shows(drawn, "Veil"));
    }

    TEST_F(MahjongTableBoardTest, UnderTheCoverEveryTileOfTheBoardIsABackOfTheTheme) {
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(SpecOf(kPlainHand, "5p")));
        Draw();
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        Draw();

        const int count = static_cast<int>(Concealed().size());
        ASSERT_GT(count, 0);
        EXPECT_EQ(TileBoard()->GetItemCount(), _table->GetLayout().slots.size());
        TileBoard()->VisitShownItems([&](const BoardItemShown& item) { EXPECT_TRUE(item.face == "Back_navy"_intern || item.face == "Stack_navy"_intern) << item.zone.CStr() << " " << item.index; });
        for (int i = 0; i < count; ++i) {
            const Optional<ShownItem> item = ItemOf(KeyAt(i));
            ASSERT_TRUE(item.has_value()) << i;
            EXPECT_TRUE(item->states.empty()) << "a mark would say something about the tile";
        }
        EXPECT_TRUE(_game->SetTheme("classic"_intern));
    }

    TEST_F(MahjongTableBoardTest, ThePrefabPaintsItsMarksAndShadowAsTheTableDoes) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();
        const uint32_t key = KeyAt(0);

        const auto colorOf = [&](const char* node, const char* part = nullptr) {
            const SceneNode* found = ChildOf(key, PoolString::Intern(node));
            if (part != nullptr) {
                found = FindChild(found, PoolString::Intern(part));
            }
            if (found == nullptr) {
                ADD_FAILURE() << "no node " << node << " " << (part != nullptr ? part : "");
                return Color{};
            }
            return Require(found->GetComponent<QuadRendererComponent>())._color;
        };
        const auto same = [](const Color& a, const Color& b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; };

        EXPECT_TRUE(same(colorOf("ShadowSoft"), kTileShadowSoft));
        EXPECT_TRUE(same(colorOf("Shadow"), kTileShadow));
        EXPECT_TRUE(same(colorOf("Drawn"), kDrawnTileMark));
        EXPECT_TRUE(same(colorOf("Chow", "Top"), kPendingFrame));
        EXPECT_TRUE(same(colorOf("Keeps"), kKeepsWaitingMark));
        EXPECT_TRUE(same(colorOf("WindSeat"), kSeatWindMark));
        EXPECT_TRUE(same(colorOf("WindRound"), kRoundWindMark));
        EXPECT_TRUE(same(colorOf("WindBoth", "SeatHalf"), kSeatWindMark));
        EXPECT_TRUE(same(colorOf("WindBoth", "RoundHalf"), kRoundWindMark));
        EXPECT_TRUE(same(colorOf("Advised", "Left"), kAdvisedFrame));
        EXPECT_TRUE(same(colorOf("Veil"), kVeil));
    }

    TEST_F(MahjongTableBoardTest, TheDiscardsStandOnTheSlotsOfTheirPilesInEveryShapeSqueezedOnesToo) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        // One row and a part of a second, then piles longer than any block holds
        for (const auto& [perSeat, more] : {Pair<int, int>{2, 1}, Pair<int, int>{8, 58}}) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                Lay(ModelWithPiles(perSeat, more));
                Draw();

                ExpectPilesOnTheSlots(window.label.c_str());
                ExpectEachTileDrawnOnce(window.label.c_str());
            }
        }
    }

    TEST_F(MahjongTableBoardTest, ThePendingDiscardHasItsFrameAndTheLastOneItsMarkAndATurnedTileItsShadowDownAndRight) {
        ASSERT_NO_FATAL_FAILURE(Start(kPersonAtSeat1));
        Lay(ClaimWindowModel("4p 6p 2s 5s 8s 2m 5m 8m Ww Nw Ew Gd Rd"));
        Draw();

        const Vector<PileSlot> slots = PileSlots();
        ASSERT_FALSE(slots.empty());
        const int last = static_cast<int>(Hand().Discards().size()) - 1;
        bool turned = false;
        for (const PileSlot& pile : slots) {
            const SceneNode* node = TileBoard()->FindItemNode(pile.key);
            ASSERT_NE(node, nullptr);
            const SceneNode* pending = FindChild(node, "Pending"_intern);
            const SceneNode* mark = FindChild(node, "LastDiscard"_intern);
            ASSERT_NE(pending, nullptr);
            ASSERT_NE(mark, nullptr);
            EXPECT_EQ(pending->IsVisible(), pile.slot.index == last) << pile.slot.index;
            EXPECT_EQ(mark->IsVisible(), pile.slot.index == last) << pile.slot.index;

            // The shadow's offset from the face, turned with the item as the screen sees it
            const SceneNode* face = FindChild(node, "Face"_intern);
            const SceneNode* shadow = FindChild(node, "Shadow"_intern);
            ASSERT_NE(face, nullptr);
            ASSERT_NE(shadow, nullptr);
            const Vec2 from = face->FindTransform()->GetPosition2D();
            const Vec2 to = shadow->FindTransform()->GetPosition2D();
            const float radians = node->FindTransform()->GetRotationDegrees() * std::numbers::pi_v<float> / 180.0f;
            const float x = (to.x - from.x) * std::cos(radians) - (to.y - from.y) * std::sin(radians);
            const float y = (to.x - from.x) * std::sin(radians) + (to.y - from.y) * std::cos(radians);
            EXPECT_NEAR(x, kTileShadowOffset, kPixel) << pile.slot.index;
            EXPECT_NEAR(y, kTileShadowOffset, kPixel) << pile.slot.index;
            turned = turned || pile.slot.rotation != 0.0f;
        }
        EXPECT_TRUE(turned) << "no pile of a side seat on the table";
    }

    TEST_F(MahjongTableBoardTest, TheStacksStandOnTheCellsOfTheRingInEveryShapeEachDrawnOnce) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        // A full ring, one that ends on the bottom side, one that ends on the left side and none
        for (const int tiles : {2 * kWallRingCells, 91, 130, 0}) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                Lay(ModelWithWall(tiles));
                Draw();

                const String what = Format("{}, {} tiles", window.label, tiles);
                ASSERT_EQ(WallItems(), static_cast<size_t>(WallStackCount(tiles))) << what.c_str();
                ExpectStacksOnTheSlots(what.c_str(), "Stack"_intern);
                ExpectEachTileDrawnOnce(what.c_str());
            }
        }
    }

    TEST_F(MahjongTableBoardTest, TheStacksFollowTheThemeOfTheBacks) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();
        ASSERT_NO_FATAL_FAILURE(ExpectStacksOnTheSlots("classic", "Stack"_intern));

        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        Draw();
        ExpectStacksOnTheSlots("navy", "Stack_navy"_intern);
        EXPECT_TRUE(_game->SetTheme("classic"_intern));
    }

    TEST_F(MahjongTableBoardTest, TheMeldsAndBonusTilesStandOnTheirSlotsInEveryShapeSqueezedStripsToo) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        // Four kongs a seat; then bonus rows longer than the rules make, which the layout squeezes
        constexpr int kLong = kMaxBonusTiles + 3;
        for (const Array<int, kSeatCount>& bonus :
             {Array<int, kSeatCount>{1, 1, 1, 1}, Array<int, kSeatCount>{8, 8, 8, 8}, Array<int, kSeatCount>{kLong, kLong, 0, 0}, Array<int, kSeatCount>{0, 0, kLong, kLong}}) {
            for (const MatrixWindow& window : windows) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                Lay(ModelWithSets(bonus));
                Draw();

                const String what = Format("{}, bonus tiles {} {} {} {}", window.label, bonus[0], bonus[1], bonus[2], bonus[3]);
                ASSERT_NO_FATAL_FAILURE(ExpectStripsOnTheSlots(what.c_str()));
                const Vector<StripSlot> strips = StripSlots();
                for (size_t i = 1; i < strips.size(); ++i) {
                    const TileSlot& slot = strips[i].slot;
                    if (slot.role == SlotRole::BonusTile && slot.index > 0 && bonus[slot.seat] == kLong) {
                        const Rect before = strips[i - 1].slot.rect;
                        EXPECT_TRUE(std::abs(slot.rect.x - before.x) < before.w - kPixel && std::abs(slot.rect.y - before.y) < before.h - kPixel)
                            << what.c_str() << ": the row is not squeezed at " << slot.index;
                    }
                }
                ExpectEachTileDrawnOnce(what.c_str());
            }
        }
    }

    TEST_F(MahjongTableBoardTest, ARaisedTileIsDrawnOverTheBonusRow) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Narrow)));
        Lay(ModelWithSets({2, 2, 2, 2}));
        Draw();

        const SceneNode* hand = TileBoard()->FindItemNode(KeyAt(0));
        ASSERT_NE(hand, nullptr);
        for (const StripSlot& strip : StripSlots()) {
            const SceneNode* node = TileBoard()->FindItemNode(strip.key);
            ASSERT_NE(node, nullptr);
            EXPECT_LT(node->GetDrawKey(), hand->GetDrawKey()) << strip.zone.CStr();
        }
    }

    TEST_F(MahjongTableBoardTest, TheBarOfAClaimedTileIsOnTheSideTheTileCameFrom) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Lay(ModelWithEveryClaim());
        Draw();

        size_t claimed = 0;
        for (const StripSlot& strip : StripSlots()) {
            const SceneNode* node = TileBoard()->FindItemNode(strip.key);
            ASSERT_NE(node, nullptr);
            const SceneNode* bar = FindChild(node, "Claim"_intern);
            const SceneNode* face = FindChild(node, "Face"_intern);
            ASSERT_NE(bar, nullptr);
            ASSERT_NE(face, nullptr);
            ASSERT_EQ(bar->IsVisible(), strip.slot.claimEdge != Edge::None) << strip.zone.CStr() << " " << strip.index;
            if (!bar->IsVisible()) {
                continue;
            }
            ++claimed;
            // In the item's own frame, the offset from the face's centre; then turned with the item as the screen sees it
            const auto centreOf = [](const SceneNode& part) {
                const Vec2 position = part.FindTransform()->GetPosition2D();
                const Vec2 size = part.FindRect()->GetSize();
                return Vec2{position.x + size.x * 0.5f, position.y + size.y * 0.5f};
            };
            const Vec2 off{centreOf(*bar).x - centreOf(*face).x, centreOf(*bar).y - centreOf(*face).y};
            const float radians = node->FindTransform()->GetRotationDegrees() * std::numbers::pi_v<float> / 180.0f;
            const float x = off.x * std::cos(radians) - off.y * std::sin(radians);
            const float y = off.x * std::sin(radians) + off.y * std::cos(radians);
            const bool across = std::abs(x) > std::abs(y);
            const Edge side = across ? (x < 0.0f ? Edge::Left : Edge::Right) : (y < 0.0f ? Edge::Top : Edge::Bottom);
            EXPECT_EQ(side, strip.slot.claimEdge) << strip.zone.CStr() << " " << strip.index;
        }
        EXPECT_EQ(claimed, static_cast<size_t>(kSeatCount) * (kSeatCount - 1));
    }

    TEST_F(MahjongTableBoardTest, AConcealedKongOfAHiddenHandIsBacksThatNameNoTile) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Lay(ModelWithSets({}));
        Draw();

        const Seat viewer = _table->GetLayout().viewer;
        for (const StripSlot& strip : StripSlots()) {
            const Optional<ShownItem> item = ItemOf(strip.key);
            ASSERT_TRUE(item.has_value());
            const bool hidden = strip.slot.seat != viewer && strip.slot.index == 0;
            EXPECT_EQ(item->face, hidden ? "Back"_intern : FaceOf(KindOfSet(strip.slot.seat, strip.slot.index, kMaxMelds))) << strip.zone.CStr() << " " << strip.index;
            EXPECT_EQ(strip.key > static_cast<uint32_t>(kTileIdCount) * kCopiesPerTile, hidden) << strip.zone.CStr() << " " << strip.index;
        }
    }

    TEST_F(MahjongTableBoardTest, TheDiscardsAndDrawsOfAGameFlyOnTheBoardFromTheFirstFrame) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();
        ASSERT_EQ(PileItems(), 0u);

        ClickHandTile(IndexOf(kSeat0, T("4s")));
        ASSERT_EQ(Hand().Discards().size(), 1u);
        UpdateScene();
        EXPECT_EQ(PileItems(), 1u) << "published before the draw with the tile on its way";
        Draw();
        EXPECT_GT(ExpectEveryDiscardOnTheBoard("in the air"), 0u);

        // The computers go on: their discards fly too, one after another
        size_t piled = 0;
        size_t drawsInTheAir = 0;
        for (int frame = 0; frame < 200; ++frame) {
            AdvanceTime(kTileFlightSeconds * 0.25f);
            Draw();
            ExpectEveryDiscardOnTheBoard("while the computers play");
            drawsInTheAir += ExpectEveryHiddenHandTileOnTheBoard("while the computers play");
            ExpectEachTileDrawnOnce("while the computers play");
            ASSERT_FALSE(HasNonfatalFailure()) << "frame " << frame;
            piled = eastl::max(piled, PileItems());
        }
        EXPECT_GE(piled, 3u) << "the discards of the computers never came to the board";
        EXPECT_GT(drawsInTheAir, 0u) << "no computer's draw flew into its hand";
    }

    TEST_F(MahjongTableBoardTest, TheViewersDiscardAndTheNextSeatsDrawFlyFromTheirSlots) {
        ASSERT_NO_FATAL_FAILURE(StartShown(MakeModel(SpecOf(kPlainHand, "9p"), kSeat0)));
        const int four = IndexOf(kSeat0, T("4s"));
        ExpectFlights(
            "the viewer's discard", [](HandModel& hand) { ASSERT_TRUE(hand.Discard(kSeat0, T("4s")).has_value()); },
            [&](const TableLayout& before, const TableLayout&) {
                const int drawn = static_cast<int>(Hand().GetHand(kSeat1).concealed.size()) - 1;
                return Vector<Flight>{{HandKey(kSeat0, four), PileKey(kSeat0, 0)}, {WallKey(before), HandKey(kSeat1, drawn)}};
            });
    }

    TEST_F(MahjongTableBoardTest, AnOpponentsDiscardAndTheViewersDrawFlyFromTheirSlotsWhicheverOfUpdateAndDrawComesFirst) {
        for (const bool drawFirst : {false, true}) {
            ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
            ExpectFlights(
                drawFirst ? "the draw first" : "the update first", [](HandModel& hand) { ASSERT_TRUE(hand.Discard(kSeat3, T("Wd")).has_value()); },
                [&](const TableLayout& before, const TableLayout&) {
                    return Vector<Flight>{{MiddleKey(before, kSeat3), PileKey(kSeat3, 3)}, {WallKey(before), HandKey(kSeat0, IndexOf(kSeat0, T("8s")))}};
                },
                drawFirst);
        }
    }

    TEST_F(MahjongTableBoardTest, AClaimedSetFliesItsTileFromThePileAndTheOthersFromTheClaimersHand) {
        struct Claimed {
            const char* what;
            const char* seat1;
            ClaimKind kind;
            const char* chowFirst;
        };
        for (const Claimed& claim : {Claimed{"pung", kPairOfFivesHand, ClaimKind::Pung, nullptr}, Claimed{"chow", kSeat1HoldsAChowGap, ClaimKind::Chow, "4p"},
                                     Claimed{"kong", kSeat1HoldsThree5p, ClaimKind::Kong, nullptr}}) {
            ASSERT_NO_FATAL_FAILURE(StartShown(ClaimWindowModel(claim.seat1)));
            const bool kong = claim.kind == ClaimKind::Kong;
            ExpectFlights(
                claim.what, [&](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, claim.kind, claim.chowFirst != nullptr ? T(claim.chowFirst) : Tile{}).has_value()); },
                [&](const TableLayout& before, const TableLayout& after) {
                    Vector<Flight> flights = ClaimFlights(after, kSeat1, PileKey(kSeat0, 0), MiddleKey(before, kSeat1));
                    if (kong) {
                        // The loose tile drawn after it goes to an index that held a tile
                        const int drawn = static_cast<int>(Hand().GetHand(kSeat1).concealed.size()) - 1;
                        EXPECT_NE(SlotAt(before, HandKey(kSeat1, drawn)), nullptr);
                        flights.push_back({WallKey(before), HandKey(kSeat1, drawn)});
                    }
                    EXPECT_EQ(flights.size(), kong ? 5u : 3u);
                    return flights;
                });
        }
    }

    TEST_F(MahjongTableBoardTest, ADiscardClaimedBeforeTheTableSawItFliesFromTheDiscardersHandIntoTheSet) {
        struct Claimed {
            const char* what;
            const char* seat1;
            ClaimKind kind;
            const char* chowFirst;
        };
        for (const Claimed& claim : {Claimed{"pung", kPairOfFivesHand, ClaimKind::Pung, nullptr}, Claimed{"chow", kSeat1HoldsAChowGap, ClaimKind::Chow, "4p"},
                                     Claimed{"kong", kSeat1HoldsThree5p, ClaimKind::Kong, nullptr}}) {
            FixedWallSpec spec = SpecOf(kPlainHand, "5p");
            spec.hands[kSeat1] = claim.seat1;
            ASSERT_NO_FATAL_FAILURE(StartShown(MakeModel(spec)));
            const int five = IndexOf(kSeat0, T("5p"));
            const bool kong = claim.kind == ClaimKind::Kong;
            ExpectFlights(
                claim.what,
                [&](HandModel& hand) {
                    ASSERT_TRUE(hand.Discard(kSeat0, T("5p")).has_value());
                    ASSERT_TRUE(hand.Claim(kSeat1, claim.kind, claim.chowFirst != nullptr ? T(claim.chowFirst) : Tile{}).has_value());
                },
                [&](const TableLayout& before, const TableLayout& after) {
                    Vector<Flight> flights = ClaimFlights(after, kSeat1, HandKey(kSeat0, five), MiddleKey(before, kSeat1));
                    if (kong) {
                        flights.push_back({WallKey(before), HandKey(kSeat1, static_cast<int>(Hand().GetHand(kSeat1).concealed.size()) - 1)});
                    }
                    return flights;
                });
        }
    }

    TEST_F(MahjongTableBoardTest, APersonsClaimFliesItsTileFromThePileAndTheOthersFromTheirOwnSlots) {
        const auto claims = [&](const char* what, const HandModel& model, const SeatSetup& seats, Seat claimer, const SlotKey& pile, ClaimKind kind, const char* chowFirst = nullptr) {
            ASSERT_NO_FATAL_FAILURE(StartShown(model, seats));
            const Vector<Tile> held = Hand().GetHand(claimer).concealed;
            ExpectFlights(
                what, [&](HandModel& hand) { ASSERT_TRUE(hand.Claim(claimer, kind, chowFirst != nullptr ? T(chowFirst) : Tile{}).has_value()); },
                [&](const TableLayout& before, const TableLayout& after) {
                    Vector<Flight> flights;
                    Vector<bool> left(held.size(), false);
                    for (const TileSlot& slot : after.slots) {
                        if (slot.role != SlotRole::MeldTile || slot.seat != claimer) {
                            continue;
                        }
                        SlotKey from = pile;
                        if (slot.claimEdge == Edge::None) {
                            const Tile tile = LaidTile(Hand().GetHand(claimer).melds[0], slot.part);
                            size_t index = 0;
                            while (index < held.size() && (left[index] || held[index] != tile)) {
                                ++index;
                            }
                            EXPECT_LT(index, held.size()) << what << ": part " << slot.part << " was not in the hand";
                            if (index < held.size()) {
                                left[index] = true;
                            }
                            from = HandKey(claimer, static_cast<int>(index));
                        }
                        flights.push_back({from, SlotKey::Of(slot)});
                    }
                    if (kind == ClaimKind::Kong) {
                        flights.push_back({WallKey(before), HandKey(claimer, IndexOf(claimer, Hand().DrawnTile(claimer)))});
                    }
                    EXPECT_EQ(flights.size(), kind == ClaimKind::Kong ? 5u : 3u) << what;
                    return flights;
                });
        };
        claims("a pung", ClaimWindowModel(), kPersonAtSeat1, kSeat1, PileKey(kSeat0, 0), ClaimKind::Pung);
        claims("a chow", ClaimWindowModel(kSeat1HoldsAChowGap), kPersonAtSeat1, kSeat1, PileKey(kSeat0, 0), ClaimKind::Chow, "4p");
        claims("a kong", ClaimWindowModel(kSeat1HoldsThree5p), kPersonAtSeat1, kSeat1, PileKey(kSeat0, 0), ClaimKind::Kong);

        // From the pile of the seat on the left, whose tiles lie turned, into the viewer's set
        HandModel fromTheLeft = MakeModel(SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Gd", "9m 9p 9s Rd"));
        ASSERT_TRUE(Lap(fromTheLeft, "9m 9p 9s"));
        ASSERT_TRUE(fromTheLeft.Discard(kSeat3, T("Gd")).has_value());
        claims("a turned tile", fromTheLeft, kDefaultSeatSetup, kSeat0, PileKey(kSeat3, 3), ClaimKind::Pung);
    }

    TEST_F(MahjongTableBoardTest, AComputersClaimAndItsDiscardInOneBatchFlyTogether) {
        FixedWallSpec spec = SpecOf(kPlainHand, "Rd");
        spec.hands[kSeat1] = kSeat1HoldsRedPair;
        ASSERT_NO_FATAL_FAILURE(StartShown(MakeModel(spec)));
        const int red = IndexOf(kSeat0, T("Rd"));
        ASSERT_GE(red, 0);
        ExpectFlights(
            "the claim and the claimer's discard",
            [](HandModel& hand) {
                ASSERT_TRUE(hand.Discard(kSeat0, T("Rd")).has_value());
                ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Pung).has_value());
                ASSERT_TRUE(hand.Discard(kSeat1, T("Nw")).has_value());
            },
            [&](const TableLayout& before, const TableLayout& after) {
                Vector<Flight> flights = ClaimFlights(after, kSeat1, HandKey(kSeat0, red), MiddleKey(before, kSeat1));
                flights.push_back({MiddleKey(before, kSeat1), PileKey(kSeat1, 0)});
                flights.push_back({WallKey(before), HandKey(kSeat2, static_cast<int>(Hand().GetHand(kSeat2).concealed.size()) - 1)});
                return flights;
            });
    }

    TEST_F(MahjongTableBoardTest, ForASpectatorADiscardLeavesItsSlotInTheOpenHandAndTheDrawComesAsAFace) {
        HandModel model = MakeModel(SpecOf(kPlainHand, "9p Gd Rd Wd 8s"));
        ASSERT_TRUE(Lap(model, "9p"));  // seat 1 has drawn a Gd and is to discard
        ASSERT_NO_FATAL_FAILURE(StartShown(model, kAllComputers));
        const int index = IndexOf(kSeat1, T("Gd"));
        ASSERT_GE(index, 0);
        ExpectFlights(
            "an open hand", [](HandModel& hand) { ASSERT_TRUE(hand.Discard(kSeat1, T("Gd")).has_value()); },
            [&](const TableLayout& before, const TableLayout&) { return Vector<Flight>{{HandKey(kSeat1, index), PileKey(kSeat1, 1)}, {WallKey(before), HandKey(kSeat2, IndexOf(kSeat2, T("Rd")))}}; });
    }

    TEST_F(MahjongTableBoardTest, APassThatMakesTheNextSeatDrawFliesFromTheWallAlone) {
        ASSERT_NO_FATAL_FAILURE(StartShown(ClaimWindowModel(), kPersonAtSeat1));
        const size_t moves = Hand().Moves().size();
        ExpectFlights(
            "a pass and the draw", [](HandModel& hand) { ASSERT_TRUE(hand.Apply(kSeat1, HandAction::MakePass()).has_value()); },
            [&](const TableLayout& before, const TableLayout&) { return Vector<Flight>{{WallKey(before), HandKey(kSeat1, IndexOf(kSeat1, Hand().DrawnTile(kSeat1)))}}; });
        EXPECT_EQ(Hand().Moves().size(), moves) << "a pass and a draw are no move";
    }

    TEST_F(MahjongTableBoardTest, ConcealedAndAddedKongsFlyFromTheOwnersHandAndTheLooseTileFromTheWall) {
        const auto looseTo = [this](const TableLayout& before, Seat seat) { return Flight{WallKey(before), HandKey(seat, static_cast<int>(Hand().GetHand(seat).concealed.size()) - 1)}; };

        FixedWallSpec own = SpecOf(kThree1pHand, "1p");
        own.loose = "9m";
        ASSERT_NO_FATAL_FAILURE(StartShown(MakeModel(own)));
        ExpectFlights(
            "the viewer's concealed kong", [](HandModel& hand) { ASSERT_TRUE(hand.DeclareConcealedKong(kSeat0, T("1p")).has_value()); },
            [&](const TableLayout& before, const TableLayout&) {
                Vector<Flight> flights{{WallKey(before), HandKey(kSeat0, IndexOf(kSeat0, T("9m")))}};
                for (int part = 0; part < 4; ++part) {
                    flights.push_back({HandKey(kSeat0, part), MeldKey(kSeat0, 0, part)});  // the four 1p are the first of the hand
                }
                return flights;
            });

        FixedWallSpec hidden = SpecOf(kPlainHand, "9p 5p");
        hidden.hands[kSeat1] = kSeat1HoldsThree5p;
        hidden.loose = "9m";
        HandModel model = MakeModel(hidden);
        ASSERT_TRUE(Lap(model, "9p"));
        ASSERT_NO_FATAL_FAILURE(StartShown(model));
        ExpectFlights(
            "an opponent's concealed kong", [](HandModel& hand) { ASSERT_TRUE(hand.DeclareConcealedKong(kSeat1, T("5p")).has_value()); },
            [&](const TableLayout& before, const TableLayout&) {
                Vector<Flight> flights{looseTo(before, kSeat1)};
                for (int part = 0; part < 4; ++part) {
                    flights.push_back({MiddleKey(before, kSeat1), MeldKey(kSeat1, 0, part)});
                }
                return flights;
            });

        ASSERT_NO_FATAL_FAILURE(StartShown(UpgradeModel()));
        ExpectFlights(
            "an added kong", [](HandModel& hand) { ASSERT_TRUE(hand.UpgradeKong(kSeat1, T("5p")).has_value()); },
            [&](const TableLayout& before, const TableLayout&) { return Vector<Flight>{{MiddleKey(before, kSeat1), MeldKey(kSeat1, 0, 3)}, looseTo(before, kSeat1)}; });
    }

    TEST_F(MahjongTableBoardTest, AWinningDiscardFliesFromThePileToTheWinnersHand) {
        FixedWallSpec viewer = QuietSpec();
        viewer.hands[kSeat0] = kWaitsOn5p;
        viewer.live = "Gd 5p";
        HandModel model = MakeModel(viewer);
        ASSERT_TRUE(Lap(model, "Gd", {kSeat0}));
        ASSERT_TRUE(model.Discard(kSeat1, T("5p")).has_value());
        ASSERT_NO_FATAL_FAILURE(StartShown(model));
        ExpectFlights(
            "the viewer wins", [](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat0, ClaimKind::Mahjong).has_value()); },
            [&](const TableLayout& before, const TableLayout&) {
                int entry = 0;
                for (const TileSlot& slot : before.slots) {
                    if (slot.role == SlotRole::DiscardTile && slot.seat == kSeat1) {
                        entry = slot.index;
                    }
                }
                return Vector<Flight>{{PileKey(kSeat1, entry), HandKey(kSeat0, IndexOf(kSeat0, T("5p")))}};
            });

        FixedWallSpec opponent = SpecOf(kPlainHand, "9p Gd 5p");
        opponent.hands[kSeat1] = kWaitsOn5p;
        HandModel other = MakeModel(opponent);
        ASSERT_TRUE(Lap(other, "9p Gd", {kSeat1}));
        ASSERT_TRUE(other.Discard(kSeat2, T("5p")).has_value());
        ASSERT_NO_FATAL_FAILURE(StartShown(other));
        ExpectFlights(
            "an opponent wins", [](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Mahjong).has_value()); },
            [&](const TableLayout&, const TableLayout&) { return Vector<Flight>{{PileKey(kSeat2, 2), HandKey(kSeat1, IndexOf(kSeat1, T("5p")))}}; });
    }

    TEST_F(MahjongTableBoardTest, ATileHeldTwiceFliesFromOneOfItsTwoSlots) {
        ASSERT_NO_FATAL_FAILURE(StartShown(MakeModel(SpecOf(kPairHand, "9p Gd"))));
        const int first = IndexOf(kSeat0, T("4p"));
        ASSERT_GE(first, 0);
        ASSERT_EQ(Concealed()[static_cast<size_t>(first) + 1], T("4p"));
        const Rect one = Require(HandSlot(first)).rect;
        const Rect other = Require(HandSlot(first + 1)).rect;

        ClickHandTile(first + 1);
        ASSERT_EQ(Hand().Discards().size(), 1u);
        UpdateScene();

        const Rect start = ItemRect(KeyIn(TableBoardZones::Side(0).discards, 0));
        EXPECT_TRUE(SameRect(start, one, kPixel) || SameRect(start, other, kPixel)) << start.x << "," << start.y;
        Draw();
        ExpectEachTileDrawnOnce("a tile of a pair in the air");
    }

    TEST_F(MahjongTableBoardTest, ASecondBatchAndANewMarkLeaveTheRunningMovesGoing) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        const TileSlot middle = Require(SlotAt(_table->GetLayout(), MiddleKey(_table->GetLayout(), kSeat3)));
        DiscardOfSeat3MakesTheViewerDraw();
        Draw();
        const PoolString pile = TableBoardZones::Side(3).discards;
        const uint32_t key = KeyIn(pile, 0);
        const TileSlot to = Require(SlotAt(_table->GetLayout(), PileKey(kSeat3, 3)));
        const auto at = [&](float progress) { return PoseBetween({middle.rect, middle.rotation}, to, Ease(kTileFlightEase, progress)); };
        AdvanceTime(kHalfFlight);

        TapHandTile(0);
        Draw();
        UpdateScene();
        ASSERT_EQ(_table->SelectedHandIndex(), 0);
        EXPECT_TRUE(TileBoard()->IsMoving(key)) << "a mark";
        ExpectPlaced(key, at(0.5f), "after a mark");

        Play([](HandModel& hand) { ASSERT_TRUE(hand.Discard(kSeat0, T("8s")).has_value()); });
        Draw();
        EXPECT_TRUE(TileBoard()->IsMoving(key)) << "a second batch";
        ExpectPlaced(key, at(0.5f), "after a second batch");

        AdvanceTime(kHalfFlight);
        EXPECT_FALSE(TileBoard()->IsMoving(key)) << "the first batch keeps its time";
        ExpectPlaced(key, at(1.0f), "landed");
        EXPECT_TRUE(TileBoard()->IsMoving(KeyIn(TableBoardZones::Side(0).discards, 1))) << "the second batch has its own";
    }

    TEST_F(MahjongTableBoardTest, AMoveThatStartsUnderAPauseStandsAtItsSourceUntilThePauseEnds) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        const TileSlot middle = Require(SlotAt(_table->GetLayout(), MiddleKey(_table->GetLayout(), kSeat3)));
        _game->OpenOptions();
        ASSERT_TRUE(_game->IsTablePaused());

        DiscardOfSeat3MakesTheViewerDraw();
        Draw();
        const uint32_t key = KeyIn(TableBoardZones::Side(3).discards, 0);
        ASSERT_NE(key, 0u);
        AdvanceTime(kTileFlightSeconds * 2.0f);
        Draw();
        EXPECT_TRUE(TileBoard()->IsMoving(key));
        ExpectPlaced(key, PoseOf(middle.rect, middle.rotation), "held");

        _game->CloseOptions();
        UpdateScene();
        AdvanceTime(kTileFlightSeconds);
        EXPECT_FALSE(TileBoard()->IsMoving(key));
    }

    TEST_F(MahjongTableBoardTest, TheSetBlinksOnceTheBoardHasLandedItsTilesWhicheverOfUpdateAndDrawComesFirst) {
        for (const bool drawFirst : {false, true}) {
            const char* const what = drawFirst ? "the draw first" : "the update first";
            ASSERT_NO_FATAL_FAILURE(StartShown(ClaimWindowModel()));
            Show([](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Pung).has_value()); }, drawFirst);
            EXPECT_TRUE(_table->FliesTo(SlotRole::MeldTile, kSeat1, 0)) << what;
            EXPECT_EQ(_table->FlightCount(), 3u) << what;
            EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << what;

            AdvanceTime(kHalfFlight);
            Draw();
            EXPECT_TRUE(_table->FliesTo(SlotRole::MeldTile, kSeat1, 0)) << what;
            EXPECT_TRUE(RectsOf(kClaimHighlight).empty()) << what << ": half way";

            AdvanceTime(kHalfFlight);
            Draw();
            EXPECT_FALSE(_table->FliesTo(SlotRole::MeldTile, kSeat1, 0)) << what;
            EXPECT_EQ(_table->FlightCount(), 0u) << what;
            EXPECT_EQ(RectsOf(kClaimHighlight).size(), 1u) << what << ": on at the landing";
        }
    }

    TEST_F(MahjongTableBoardTest, AWinOnADiscardBurstsAndHoldsTheScoreTableFromTheLandingOfItsTile) {
        for (const bool drawFirst : {false, true}) {
            const char* const what = drawFirst ? "the draw first" : "the update first";
            _table->SetWinHoldSeconds(kWinHoldSeconds);
            ASSERT_NO_FATAL_FAILURE(StartShown(ModelToWinOnADiscard()));
            Show([](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Mahjong).has_value()); }, drawFirst);
            EXPECT_TRUE(_table->FliesTo(SlotRole::HandTile, kSeat1, WinningTileIndex(Hand()))) << what;
            EXPECT_TRUE(_table->HandOverHeld()) << what;
            EXPECT_EQ(WinParticles(), 0u) << what << ": the tile is in the air";

            AdvanceTime(kHalfFlight);
            Draw();
            EXPECT_EQ(WinParticles(), 0u) << what << ": half way";

            AdvanceTime(kHalfFlight);
            Draw();
            EXPECT_GT(WinParticles(), 0u) << what << ": landed";

            AdvanceTime(kWinHoldSeconds - kHalfFlight);
            Draw();
            EXPECT_TRUE(_table->HandOverHeld()) << what << ": the time in the air is not the hold's";
            AdvanceTime(kTileFlightSeconds);
            Draw();
            EXPECT_FALSE(_table->HandOverHeld()) << what;
            _game->Reset();
            Draw();
        }
    }

    TEST_F(MahjongTableBoardTest, APauseHoldsTheBlinkTheBurstAndTheHoldWithTheTilesInTheAir) {
        _table->SetWinHoldSeconds(kWinHoldSeconds);
        ASSERT_NO_FATAL_FAILURE(StartShown(ModelToWinOnADiscard()));
        Show([](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Mahjong).has_value()); }, false);
        _game->OpenOptions();
        AdvanceTime(kWinHoldSeconds + kTileFlightSeconds * 2.0f);
        Draw();
        EXPECT_TRUE(_table->FliesTo(SlotRole::HandTile, kSeat1, WinningTileIndex(Hand())));
        EXPECT_TRUE(_table->HandOverHeld());
        EXPECT_EQ(WinParticles(), 0u);

        _game->CloseOptions();
        UpdateScene();
        AdvanceTime(kTileFlightSeconds);
        Draw();
        EXPECT_GT(WinParticles(), 0u);
        EXPECT_TRUE(_table->HandOverHeld());

        ASSERT_NO_FATAL_FAILURE(StartShown(ClaimWindowModel()));
        _game->OpenOptions();
        Show([](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Pung).has_value()); }, false);
        AdvanceTime(kTileFlightSeconds * 2.0f);
        Draw();
        EXPECT_TRUE(_table->FliesTo(SlotRole::MeldTile, kSeat1, 0));
        EXPECT_TRUE(RectsOf(kClaimHighlight).empty());
        _game->CloseOptions();
        UpdateScene();
        AdvanceTime(kTileFlightSeconds);
        Draw();
        EXPECT_EQ(RectsOf(kClaimHighlight).size(), 1u);
    }

    TEST_F(MahjongTableBoardTest, OnDemandTheLoopRunsUntilTheTileHasLandedAndTheHoldHasRun) {
        FrameDemand& demand = CoreManager::GetFrameDemand();
        _table->SetWinHoldSeconds(kWinHoldSeconds);
        ASSERT_NO_FATAL_FAILURE(StartShown(ModelToWinOnADiscard()));
        demand.Reset();
        demand.Configure({.mode = FramePacingMode::OnDemand});
        const FrameDemand::Clock::time_point now{};
        Show([](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Mahjong).has_value()); }, true);
        int frames = 0;
        size_t particles = 0;
        while (_table->HandOverHeld()) {
            ASSERT_LT(frames, 1000);
            ASSERT_EQ(demand.Plan(now, {}).kind, FramePlanKind::Frame) << "the loop sleeps on a held score table after " << frames << " frames";
            demand.BeginFrame(now);
            AdvanceTime(1.0f / 32.0f);
            DrawOnly();  // the update of this frame ran with its time
            demand.EndFrame();
            ++frames;
            particles = eastl::max(particles, WinParticles());
        }
        EXPECT_GT(particles, 0u);
    }

    TEST_F(MahjongTableBoardTest, TheNameOnHoverSkipsATileInTheAir) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        DiscardOfSeat3MakesTheViewerDraw();
        Draw();
        const TileSlot discard = Require(SlotAt(_table->GetLayout(), PileKey(kSeat3, 3)));
        HoverAt(discard.rect.x + discard.rect.w * 0.5f, discard.rect.y + discard.rect.h * 0.5f);
        Draw();
        EXPECT_EQ(Var("tileHoverText"), "");

        AdvanceTime(kTileFlightSeconds);
        HoverAt(discard.rect.x + discard.rect.w * 0.5f, discard.rect.y + discard.rect.h * 0.5f);  // the board marks a tile at a motion
        Draw();
        EXPECT_EQ(Var("tileHoverText"), TileName(CoreManager::GetUIStrings(), T("Wd")));
    }

    TEST_F(MahjongTableBoardTest, APileThatTakesAnotherRowLeavesItsRestingTilesAlone) {
        HandState state = MakeModel(SpecOf(kPlainHand, "5p")).Capture();
        DiscardFromTheLiveWall(state, kSeat0, 2 * kDiscardsPerRow);
        auto model = HandModel::Restore(eastl::move(state));
        ASSERT_TRUE(model.has_value()) << model.error().c_str();
        ASSERT_NO_FATAL_FAILURE(StartShown(*model));
        const int four = IndexOf(kSeat0, T("4s"));
        ExpectFlights(
            "a third row", [](HandModel& hand) { ASSERT_TRUE(hand.Discard(kSeat0, T("4s")).has_value()); },
            [&](const TableLayout& before, const TableLayout& after) {
                const Seat next = Hand().CurrentSeat();
                const int entry = static_cast<int>(Hand().Discards().size()) - 1;
                EXPECT_NE(SlotAt(after, PileKey(kSeat0, entry)), nullptr);
                return Vector<Flight>{{HandKey(kSeat0, four), PileKey(kSeat0, entry)}, {WallKey(before), HandKey(next, static_cast<int>(Hand().GetHand(next).concealed.size()) - 1)}};
            });
    }

    TEST_F(MahjongTableBoardTest, ATileClaimedFromThePilesSecondRowFliesFromWhereItLay) {
        HandState state = ClaimWindowModel().Capture();
        const DiscardEntry claimed = state.discards.back();
        state.discards.clear();
        DiscardFromTheLiveWall(state, kSeat0, kDiscardsPerRow);
        state.discards.push_back(claimed);
        auto model = HandModel::Restore(eastl::move(state));
        ASSERT_TRUE(model.has_value()) << model.error().c_str();
        ASSERT_NO_FATAL_FAILURE(StartShown(*model));
        ExpectFlights(
            "the second row", [](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat1, ClaimKind::Pung).has_value()); },
            [&](const TableLayout& before, const TableLayout& after) { return ClaimFlights(after, kSeat1, PileKey(kSeat0, kDiscardsPerRow), MiddleKey(before, kSeat1)); });
    }

    TEST_F(MahjongTableBoardTest, ThePrefabOfATilePaintsItsMarksAndShadowAsTheTableDoes) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Lay(ModelWithPiles(1, 0));
        Draw();
        const Vector<PileSlot> slots = PileSlots();
        ASSERT_FALSE(slots.empty());
        const SceneNode* item = TileBoard()->FindItemNode(slots.front().key);
        ASSERT_NE(item, nullptr);

        const auto colorOf = [&](const char* name) {
            const SceneNode* found = FindChild(item, PoolString::Intern(name));
            if (found == nullptr) {
                ADD_FAILURE() << "no node " << name;
                return Color{};
            }
            return Require(found->GetComponent<QuadRendererComponent>())._color;
        };
        const auto same = [](const Color& a, const Color& b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; };

        EXPECT_TRUE(same(colorOf("ShadowSoft"), kTileShadowSoft));
        EXPECT_TRUE(same(colorOf("Shadow"), kTileShadow));
        EXPECT_TRUE(same(colorOf("Pending"), kPendingFrame));
        EXPECT_TRUE(same(colorOf("LastDiscard"), kLastDiscardMark));
        EXPECT_TRUE(same(colorOf("Claim"), kClaimedEdge));
        const SceneNode* bar = FindChild(item, "Claim"_intern);
        ASSERT_NE(bar, nullptr);
        // Twice the table's: a meld's tile is about half the prefab's size
        EXPECT_EQ(bar->FindRect()->GetSize().x, 2.0f * kClaimedEdgeWidth);
        const SceneNode* frame = FindChild(item, "Pending"_intern);
        const SceneNode* face = FindChild(item, "Face"_intern);
        ASSERT_NE(frame, nullptr);
        ASSERT_NE(face, nullptr);
        EXPECT_EQ(frame->FindTransform()->GetPosition2D().x, -2.0f * kPendingMargin);
        EXPECT_EQ(frame->FindTransform()->GetPosition2D().y, -2.0f * kPendingMargin);
        EXPECT_EQ(frame->FindRect()->GetSize().x, face->FindRect()->GetSize().x + 4.0f * kPendingMargin);
        EXPECT_EQ(frame->FindRect()->GetSize().y, face->FindRect()->GetSize().y + 4.0f * kPendingMargin);
    }

    TEST_F(MahjongTableBoardTest, ADrawnTileFliesByTheBoardFromTheLastStackOfTheWallAndTheTableFliesNone) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        const Rect stack = Require(LastWallStack(_table->GetLayout())).rect;

        DiscardOfSeat3MakesTheViewerDraw();

        const int index = IndexOf(kSeat0, T("8s"));
        const uint32_t key = KeyAt(index);
        ASSERT_TRUE(TileBoard()->IsMoving(key));
        const Rect start = ItemRect(key);
        EXPECT_TRUE(SameRect(start, stack, kPixel)) << start.x << "," << start.y << " " << start.w << "x" << start.h;

        Draw();
        EXPECT_EQ(_table->FlightCount(), 2u) << "the discard of seat 3 and the draw";
        EXPECT_TRUE(_table->FliesTo(SlotRole::HandTile, kSeat0, index));
        ExpectEachTileDrawnOnce("a discard and a draw in the air");
        const Rect slot = Require(HandSlot(index)).rect;

        AdvanceTime(kTileFlightSeconds * 0.5f);
        const float eased = Ease(kTileFlightEase, 0.5f);
        const Vec2 from = CentreOf(stack);
        const Vec2 to = CentreOf(slot);
        ExpectCentre(key, {from.x + (to.x - from.x) * eased, from.y + (to.y - from.y) * eased});
        EXPECT_TRUE(TileBoard()->IsMoving(key));

        AdvanceTime(kTileFlightSeconds * 0.5f);
        Draw();
        EXPECT_FALSE(TileBoard()->IsMoving(key));
        EXPECT_FALSE(_table->FliesTo(SlotRole::HandTile, kSeat0, index));
        ExpectItemsOnTheSlots("landed");
    }

    TEST_F(MahjongTableBoardTest, TheBoardsFlightTakesTheTimeOfTheAnimationSpeed) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        _game->SetAnimationSpeed(AnimationSpeed::Fast);
        const float fast = ScaledSeconds(kTileFlightSeconds, AnimationSpeed::Fast);

        DiscardOfSeat3MakesTheViewerDraw();
        const uint32_t key = KeyAt(IndexOf(kSeat0, T("8s")));

        AdvanceTime(fast * 0.9f);
        EXPECT_TRUE(TileBoard()->IsMoving(key));
        AdvanceTime(fast * 0.2f);
        EXPECT_FALSE(TileBoard()->IsMoving(key));
    }

    TEST_F(MahjongTableBoardTest, UnderAPauseTheBoardsMovesStandAndGoOnAfterIt) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        DiscardOfSeat3MakesTheViewerDraw();
        const uint32_t key = KeyAt(IndexOf(kSeat0, T("8s")));
        ASSERT_TRUE(TileBoard()->IsMoving(key));
        AdvanceTime(kTileFlightSeconds * 0.5f);

        _game->OpenOptions();
        ASSERT_TRUE(_game->IsTablePaused());
        UpdateScene();
        const Rect held = ItemRect(key);
        for (int frame = 0; frame < 4; ++frame) {
            AdvanceTime(kTileFlightSeconds);
            Draw();
        }
        EXPECT_TRUE(TileBoard()->IsMoving(key));
        EXPECT_TRUE(SameRect(ItemRect(key), held, kPixel));

        _game->CloseOptions();
        UpdateScene();
        AdvanceTime(kTileFlightSeconds * 0.4f);
        EXPECT_TRUE(TileBoard()->IsMoving(key)) << "half of the way was left";
        AdvanceTime(kTileFlightSeconds * 0.2f);
        EXPECT_FALSE(TileBoard()->IsMoving(key));
        Draw();
        ExpectItemsOnTheSlots("after the pause");
    }

    TEST_F(MahjongTableBoardTest, AMoveHeldByAPauseLandsWhenTheViewChanges) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        DiscardOfSeat3MakesTheViewerDraw();
        const uint32_t key = KeyAt(IndexOf(kSeat0, T("8s")));
        _game->OpenOptions();
        UpdateScene();
        ASSERT_TRUE(TileBoard()->IsMoving(key));

        SetWindow(*_renderer, DesignWindowOf(TableShape::Portrait));
        Draw();

        ASSERT_EQ(_table->GetLayout().shape, TableShape::Portrait);
        EXPECT_FALSE(TileBoard()->IsMoving(key));
        ExpectItemsOnTheSlots("turned under the pause");
    }

    TEST_F(MahjongTableBoardTest, ADiscardedTileLeavesTheBoardAtOnceAndTheRowClosesUpByAMove) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Draw();
        const int index = IndexOf(kSeat0, T("4s"));
        const uint32_t next = KeyAt(index + 1);
        const Rect was = ItemRect(next);
        const Rect left = ItemRect(KeyAt(index));

        ClickHandTile(index);
        ASSERT_EQ(Concealed().size(), 13u);
        UpdateScene();

        ASSERT_TRUE(TileBoard()->IsMoving(next));
        EXPECT_TRUE(SameRect(ItemRect(next), was, kPixel));
        EXPECT_TRUE(SameRect(ItemRect(KeyIn(TableBoardZones::Side(0).discards, 0)), left, kPixel)) << "the discard leaves the slot it lay on";
        Draw();
        EXPECT_EQ(_table->FlightCount(), 2u) << "the discard to the pile and the draw of seat 1";

        AdvanceTime(kTileFlightSeconds);
        Draw();
        ExpectItemsOnTheSlots("closed up");
    }

    TEST_F(MahjongTableBoardTest, WithTheFlightsOffADrawnTileIsOnItsSlotAtOnce) {
        ASSERT_NO_FATAL_FAILURE(StartBeforeTheDraw());
        _table->SetTileFlightSeconds(0.0f);

        DiscardOfSeat3MakesTheViewerDraw();

        EXPECT_FALSE(TileBoard()->IsMoving(KeyAt(IndexOf(kSeat0, T("8s")))));
        EXPECT_FALSE(AnyItemMoves()) << "neither the discard";
        Draw();
        ExpectItemsOnTheSlots("no flights");
    }

    /// A scene whose node `TileBoard` lacks one of its zones: the table finds no board at any update.
    class MahjongTableNoBoardTest : public MahjongTableTestBase {
    protected:
        void BeforeFirstUpdate() override {
            SceneNode* board = TileBoard()->TryGetNode();
            ASSERT_NE(board, nullptr);
            SceneNode* wall = nullptr;
            for (const auto& child : board->GetChildren()) {
                if (child->GetName() == "WallLeft"_intern) {
                    wall = child.Get();
                }
            }
            ASSERT_NE(wall, nullptr);
            board->RemoveChild(wall);
            _log.emplace();
        }

        Optional<BECore::Tests::LogRecorder> _log;
    };

    TEST_F(MahjongTableNoBoardTest, ATableWithoutAWholeBoardIsLoggedOnceShowsNoTileAndWaitsForNoLanding) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf("4p 7p 1s 4s 7s 1m 4m 7m Sw Ww Ew Gd Rd", "9p"))));
        ASSERT_TRUE(_game->GetSession().PerformPerson(HandAction::MakeDiscard(T("9p"), false)).has_value());

        DrawOnly();  // the draw is the first to see the move
        EXPECT_EQ(_table->FlightCount(), 0u);
        Draw();

        EXPECT_EQ(_table->FlightCount(), 0u);
        EXPECT_TRUE(TileCalls().empty());
        EXPECT_FALSE(_table->GetLayout().slots.empty()) << "the felt and the marks are still laid out";
        LogEvent::Flush();
        EXPECT_EQ(_log->Count(LogLevel::Error, {"MahjongTableComponent", "no item board"}), 1u);
    }

}  // namespace BECore::Mahjong::Tests
