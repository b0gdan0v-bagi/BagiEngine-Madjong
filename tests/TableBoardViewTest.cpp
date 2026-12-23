#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/TileHover.h>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <tests/HandTestSupport.h>
#include <tests/ShippedTableLayout.h>

/// The view the item board is given of the table: its keys, its zones, its faces and its states, with no scene.
namespace BECore::Mahjong::Tests {

    namespace {

        /// A table with every kind of slot: seat 1 has a concealed kong and a pung claimed from the viewer, seats 0 and 2 have discarded
        HandState TableState() {
            HandState state;
            state.hands[kSeat0].concealed = {T("1p"), T("5p"), T("5p"), T("9s")};
            state.hands[kSeat0].bonus = {T("F1")};
            state.hands[kSeat1].concealed = {T("2m"), T("3m"), T("4m")};
            state.hands[kSeat1].melds = {Meld{.kind = MeldKind::Kong, .concealed = true, .first = T("Rd"), .from = kSeat1},
                                         Meld{.kind = MeldKind::Pung, .first = T("7p"), .from = kSeat0, .fromDiscard = true, .claimed = T("7p")}};
            state.hands[kSeat2].concealed = {T("6s"), T("7s")};
            state.discards = {{T("Ew"), kSeat0}, {T("9m"), kSeat2}, {T("Nw"), kSeat0}};
            state.live = {T("1s"), T("2s"), T("3s"), T("4s")};
            return state;
        }

        /// The view written over `view` for the viewer of seat 0, who alone sees its concealed tiles unless `allUp`
        struct Writer {
            BoardView view;
            Vector<HandTileMarks> marks;
            bool allUp = false;
            const TileBackSet* backs = &kTileBackSets[0];
            Span<const TileFlight> flights;
            const TableLayout* sources = nullptr;
            int pendingDiscard = -1;
            int lastDiscard = -1;

            static TableLayout LayoutOf(const HandModel& hand) {
                TableInput input = InputOfModel(hand);
                input.indicatorRows = IndicatorRowsOf(hand);
                return MakeTableLayout(input);
            }

            bool Write(const HandState& state) {
                const HandModel hand = HandModel::ForDisplay(state);
                const TableLayout layout = LayoutOf(hand);
                return WriteTableBoardView(InputOf(layout, hand), view);
            }

            bool Shows(const HandState& state) const {
                const HandModel hand = HandModel::ForDisplay(state);
                const TableLayout layout = LayoutOf(hand);
                return TableBoardViewShows(InputOf(layout, hand), view);
            }

            TableBoardInput InputOf(const TableLayout& layout, const HandModel& hand) const {
                return {.layout = layout,
                        .hand = hand,
                        .faceUp = {true, allUp, allUp, allUp},
                        .marks = {marks.data(), marks.size()},
                        .backs = backs,
                        .flights = flights,
                        .sources = sources,
                        .pendingDiscard = pendingDiscard,
                        .lastDiscard = lastDiscard};
            }

            const BoardViewItem* At(PoolString zone, int index) const {
                for (const BoardViewItem& item : view.items) {
                    if (item.zone == zone && item.index == index) {
                        return &item;
                    }
                }
                ADD_FAILURE() << "no item at " << zone.CStr() << " " << index;
                return nullptr;
            }

            uint32_t KeyAt(PoolString zone, int index) const {
                const BoardViewItem* item = At(zone, index);
                return item != nullptr ? item->key : 0;
            }
        };

        PoolString Hand(int position) {
            return TableBoardZones::Side(position).hand;
        }

        PoolString Discards(int position) {
            return TableBoardZones::Side(position).discards;
        }

        PoolString MeldZone(int position, int meld) {
            return TableBoardZones::Side(position).melds[static_cast<size_t>(meld)];
        }

        Set<uint32_t> KeysWithFace(const BoardView& view, PoolString face) {
            Set<uint32_t> keys;
            for (const BoardViewItem& item : view.items) {
                if (item.face == face) {
                    keys.insert(item.key);
                }
            }
            return keys;
        }

        void ExpectNoKeyTwice(const BoardView& view) {
            Set<uint32_t> keys;
            for (const BoardViewItem& item : view.items) {
                EXPECT_NE(item.key, 0u) << item.zone.CStr() << " " << item.index;
                EXPECT_TRUE(keys.insert(item.key).second) << "a key twice, at " << item.zone.CStr() << " " << item.index;
            }
        }

    }  // namespace

    TEST(TableBoardViewTest, EverySlotIsAnItemOfTheZoneOfItsScreenPosition) {
        Writer table{.allUp = true};
        table.Write(TableState());

        EXPECT_EQ(table.view.items.size(), 4u + 1u + 3u + 4u + 3u + 2u + 3u + 2u) << "the hand, the bonus tile, seat 1, seat 2, the pile and the wall";
        ASSERT_NE(table.At(Hand(0), 3), nullptr);
        EXPECT_EQ(table.At(Hand(1), 2)->face, "4m"_intern);
        EXPECT_EQ(table.At(TableBoardZones::Side(0).bonus, 0)->face, "F1"_intern);
        EXPECT_EQ(table.At(MeldZone(1, 0), 3)->face, "Rd"_intern);
        EXPECT_EQ(table.At(MeldZone(1, 1), 2)->face, "7p"_intern);
        EXPECT_EQ(table.At(Discards(0), 0)->face, "Ew"_intern);
        EXPECT_EQ(table.At(Discards(0), 1)->face, "Nw"_intern) << "the cell is that of the seat's own pile";
        EXPECT_EQ(table.At(Discards(2), 0)->face, "9m"_intern);
        EXPECT_EQ(table.At(TableBoardZones::wallTop, 1)->face, "Stack"_intern);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, EveryTileButTheViewersHandHasAPrefabOfItsOwn) {
        Writer table;
        table.Write(TableState());

        EXPECT_TRUE(table.At(Hand(0), 0)->prefab.Empty()) << "the board's own";
        EXPECT_EQ(table.At(Hand(1), 0)->prefab, "nodes/MahjongTile"_intern);
        EXPECT_EQ(table.At(Hand(2), 0)->prefab, "nodes/MahjongTile"_intern);
        EXPECT_EQ(table.At(Discards(0), 0)->prefab, "nodes/MahjongTile"_intern);
        EXPECT_EQ(table.At(TableBoardZones::wallTop, 0)->prefab, "nodes/MahjongStack"_intern);
    }

    TEST(TableBoardViewTest, AStackIsOnTheSideOfTheRingItsCellLiesOnCountedLeftToRightOrTopToBottom) {
        Writer table;
        HandState state = TableState();
        state.live.assign(2 * kWallRingCells, T("1s"));
        table.Write(state);

        // A side: its zone, its stacks, and the ring stack of its first and of its last index
        struct Side {
            PoolString zone;
            int count;
            int first;
            int last;
        };
        const Side sides[] = {{TableBoardZones::wallTop, kWallRingColumns - 1, 0, 24},
                              {TableBoardZones::wallRight, kWallRingRows - 1, 25, 35},
                              {TableBoardZones::wallBottom, kWallRingColumns - 1, 60, 36},
                              {TableBoardZones::wallLeft, kWallRingRows - 1, 71, 61}};
        // A face-down tile's key is that of its place, so the key of a side's end says which stack of the ring stands there
        const uint32_t firstKey = table.KeyAt(TableBoardZones::wallTop, 0);
        for (const Side& side : sides) {
            EXPECT_EQ(eastl::count_if(table.view.items.begin(), table.view.items.end(), [&](const BoardViewItem& item) { return item.zone == side.zone; }), side.count) << side.zone.CStr();
            EXPECT_EQ(table.KeyAt(side.zone, 0), firstKey + static_cast<uint32_t>(side.first)) << side.zone.CStr();
            EXPECT_EQ(table.KeyAt(side.zone, side.count - 1), firstKey + static_cast<uint32_t>(side.last)) << side.zone.CStr();
        }
    }

    TEST(TableBoardViewTest, ATileInTheAirComesFromTheZoneAndIndexOfItsSourceAndNoOtherItemDoes) {
        const HandState state = TableState();
        const TableLayout before = MakeTableLayout(InputOfModel(HandModel::ForDisplay(state)));
        const int lastStack = WallStackCount(static_cast<int>(state.live.size())) - 1;
        const Vector<TileFlight> flights{
            // Seat 0's second discard out of seat 1's hand, a draw off the wall, a claimed tile off the pile, a set's tile to the pile
            {.key = {SlotRole::DiscardTile, kSeat0, 2, 0}, .source = {SlotRole::HandTile, kSeat1, 1, 0}},
            {.key = {SlotRole::HandTile, kSeat0, 3, 0}, .source = {SlotRole::WallStack, 0, lastStack, 0}},
            {.key = {SlotRole::MeldTile, kSeat1, 1, 0}, .source = {SlotRole::DiscardTile, kSeat0, 2, 0}},
            {.key = {SlotRole::DiscardTile, kSeat2, 1, 0}, .source = {SlotRole::MeldTile, kSeat1, 0, 2}},
        };
        Writer table{.flights = {flights.data(), flights.size()}, .sources = &before};
        table.Write(state);

        const auto expectFrom = [&](PoolString zone, int index, PoolString from, int fromIndex) {
            const BoardViewItem* item = table.At(zone, index);
            ASSERT_NE(item, nullptr);
            EXPECT_EQ(item->from, from) << zone.CStr() << " " << index;
            EXPECT_EQ(item->fromIndex, fromIndex) << zone.CStr() << " " << index;
        };
        expectFrom(Discards(0), 1, Hand(1), 1);
        expectFrom(Hand(0), 3, TableBoardZones::wallTop, lastStack);
        expectFrom(MeldZone(1, 1), 0, Discards(0), 1);
        expectFrom(Discards(2), 0, MeldZone(1, 0), 2);
        EXPECT_EQ(eastl::count_if(table.view.items.begin(), table.view.items.end(), [](const BoardViewItem& item) { return !item.from.Empty(); }), 4);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, SwappingHiddenTilesChangesNeitherWhatFliesNorWhereItComesFrom) {
        const HandState state = TableState();
        const TableLayout before = MakeTableLayout(InputOfModel(HandModel::ForDisplay(state)));
        const Vector<TileFlight> flights{{.key = {SlotRole::HandTile, kSeat1, 2, 0}, .source = {SlotRole::HandTile, kSeat2, 1, 0}}};
        Writer table{.flights = {flights.data(), flights.size()}, .sources = &before};
        table.Write(state);
        ASSERT_EQ(table.At(Hand(1), 2)->from, Hand(2));

        HandState swapped = state;
        swapped.hands[kSeat1].concealed = {T("Ew"), T("Gd"), T("Wd")};
        swapped.hands[kSeat2].concealed = {T("1m"), T("1m")};
        EXPECT_FALSE(table.Write(swapped));
    }

    TEST(TableBoardViewTest, ATileThatComesInFlightDoesNotTakeTheKeyOfTheSameFaceThatShifts) {
        HandState state = TableState();
        state.hands[kSeat0].concealed = {T("5p"), T("9s")};
        const TableLayout before = MakeTableLayout(InputOfModel(HandModel::ForDisplay(state)));
        Writer table;
        table.Write(state);
        const uint32_t five = table.KeyAt(Hand(0), 0);

        // Another 5p flies to the slot of the one the hand holds, which moves on
        state.hands[kSeat0].concealed = {T("5p"), T("5p"), T("9s")};
        const Vector<TileFlight> flights{{.key = {SlotRole::HandTile, kSeat0, 0, 0}, .source = {SlotRole::WallStack, 0, 0, 0}}};
        table.flights = {flights.data(), flights.size()};
        table.sources = &before;
        table.Write(state);

        EXPECT_EQ(table.KeyAt(Hand(0), 1), five);
        EXPECT_NE(table.KeyAt(Hand(0), 0), five);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, ThePileMarksAreViewStatesOfTheirEntries) {
        Writer table;
        table.pendingDiscard = 2;
        table.lastDiscard = 2;
        table.Write(TableState());

        EXPECT_TRUE(table.At(Discards(0), 0)->states.empty());
        ASSERT_EQ(table.At(Discards(0), 1)->states.size(), 2u);
        EXPECT_EQ(table.At(Discards(0), 1)->states[0], "pending"_intern);
        EXPECT_EQ(table.At(Discards(0), 1)->states[1], "lastDiscard"_intern);
    }

    TEST(TableBoardViewTest, TheClaimedTileOfASetNamesTheSideOfItsPrefabThatFacesTheSeatItCameFrom) {
        // The sides of a tile and where each points from its centre, x to the right and y down
        struct Side {
            Edge edge;
            PoolString state;
            float x;
            float y;
        };
        const Side sides[] = {{Edge::Left, "claimLeft"_intern, -1.0f, 0.0f},
                              {Edge::Right, "claimRight"_intern, 1.0f, 0.0f},
                              {Edge::Top, "claimTop"_intern, 0.0f, -1.0f},
                              {Edge::Bottom, "claimBottom"_intern, 0.0f, 1.0f}};
        for (Seat owner = 0; owner < kSeatCount; ++owner) {
            for (int offset = 1; offset < kSeatCount; ++offset) {
                HandState state = TableState();
                const auto from = static_cast<Seat>((owner + offset) % kSeatCount);
                for (PlayerHand& held : state.hands) {
                    held.melds.clear();
                }
                state.hands[owner].melds = {Meld{.kind = MeldKind::Pung, .first = T("3s"), .from = from, .fromDiscard = true, .claimed = T("3s")}};
                Writer table;
                table.Write(state);

                const HandModel hand = HandModel::ForDisplay(state);
                const TableLayout layout = MakeTableLayout(InputOfModel(hand));
                int claimed = 0;
                for (const TileSlot& slot : layout.slots) {
                    if (slot.role != SlotRole::MeldTile) {
                        continue;
                    }
                    const BoardViewItem* item = table.At(MeldZone(SeatPosition(layout.viewer, slot.seat), 0), slot.part);
                    ASSERT_NE(item, nullptr);
                    for (const Side& side : sides) {
                        const bool named = eastl::find(item->states.begin(), item->states.end(), side.state) != item->states.end();
                        if (!named) {
                            continue;
                        }
                        ++claimed;
                        // The side of the prefab, turned as the tile is, points where the slot's edge is
                        const float radians = slot.rotation * std::numbers::pi_v<float> / 180.0f;
                        const float x = side.x * std::cos(radians) - side.y * std::sin(radians);
                        const float y = side.x * std::sin(radians) + side.y * std::cos(radians);
                        const auto wanted = eastl::find_if(eastl::begin(sides), eastl::end(sides), [&](const Side& other) { return other.edge == slot.claimEdge; });
                        ASSERT_NE(wanted, eastl::end(sides)) << "a bar on a tile that was not claimed";
                        EXPECT_NEAR(x, wanted->x, 1e-3f) << "seat " << owner << " from " << from;
                        EXPECT_NEAR(y, wanted->y, 1e-3f) << "seat " << owner << " from " << from;
                    }
                }
                EXPECT_EQ(claimed, 1) << "seat " << owner << " from " << from;
            }
        }
    }

    TEST(TableBoardViewTest, AFaceUpTileKeepsItsKeyWhileItKeepsItsSlotAndFace) {
        Writer table;
        HandState state = TableState();
        table.Write(state);
        const BoardView was = table.view;

        // A copy earlier in the order of the slots must not take the key of the one in the pile
        state.discards.push_back({T("5p"), kSeat2});
        table.Write(state);
        const uint32_t pile = table.KeyAt(Discards(2), 1);
        state.hands[kSeat0].concealed = {T("1p"), T("5p"), T("9s")};
        state.discards.push_back({T("5p"), kSeat0});
        table.Write(state);

        EXPECT_EQ(table.KeyAt(Discards(2), 1), pile);
        EXPECT_EQ(table.KeyAt(Hand(0), 0), was.items[0].key);
        EXPECT_EQ(table.KeyAt(Hand(0), 1), was.items[1].key);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, AFaceThatComesUpInAnotherSlotTakesTheKeyOfTheSameFaceThatLeft) {
        Writer table;
        HandState state = TableState();
        table.Write(state);
        const uint32_t nine = table.KeyAt(Hand(0), 3);

        state.hands[kSeat0].concealed = {T("1p"), T("5p"), T("5p")};
        state.discards.push_back({T("9s"), kSeat0});
        table.Write(state);
        EXPECT_EQ(table.KeyAt(Discards(0), 2), nine) << "from the hand to the pile";

        state.discards.pop_back();
        state.hands[kSeat3].melds = {Meld{.kind = MeldKind::Chow, .first = T("7s"), .from = kSeat2, .fromDiscard = true, .claimed = T("9s")}};
        table.Write(state);
        EXPECT_EQ(table.KeyAt(MeldZone(3, 0), 2), nine) << "from the pile to a set";
    }

    TEST(TableBoardViewTest, ATileThatShiftsInTheHandIsTheSameItem) {
        Writer table;
        HandState state = TableState();
        table.Write(state);
        const uint32_t nine = table.KeyAt(Hand(0), 3);
        const Set<uint32_t> fives = KeysWithFace(table.view, "5p"_intern);

        state.hands[kSeat0].concealed = {T("1p"), T("5p"), T("9s")};
        table.Write(state);

        EXPECT_EQ(table.KeyAt(Hand(0), 2), nine);
        EXPECT_TRUE(fives.contains(table.KeyAt(Hand(0), 1)));
    }

    TEST(TableBoardViewTest, AHiddenTileIsNamedByItsPlaceSoSwappingHiddenTilesChangesNothing) {
        Writer table;
        HandState state = TableState();
        table.Write(state);

        HandState swapped = state;
        swapped.hands[kSeat1].concealed = {T("Ew"), T("Gd"), T("Wd")};
        swapped.hands[kSeat1].melds[0].first = T("Gd");
        swapped.hands[kSeat2].concealed = {T("1m"), T("1m")};
        swapped.live = {T("9p"), T("9p"), T("9p"), T("9p")};
        EXPECT_TRUE(table.Shows(swapped));
        EXPECT_FALSE(table.Write(swapped));

        Set<uint32_t> faceUp;
        Set<uint32_t> hidden;
        for (const BoardViewItem& item : table.view.items) {
            const bool back = item.face == "Back"_intern || item.face == "Stack"_intern;
            (back ? hidden : faceUp).insert(item.key);
        }
        ASSERT_EQ(hidden.size(), 3u + 4u + 2u + 2u) << "the hands of seats 1 and 2, the kong and the wall: a key each";
        // The faces are the tile ids and the red fives
        constexpr uint32_t kLastFaceKey = static_cast<uint32_t>(kTileIdCount + kSuitCount) * kCopiesPerTile;
        EXPECT_GT(*hidden.begin(), kLastFaceKey) << "no hidden key is that of a face";
        EXPECT_FALSE(faceUp.empty());
        EXPECT_LE(*faceUp.rbegin(), kLastFaceKey);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, FourCopiesOfAFaceHaveKeysOfTheirOwnInEveryPlace) {
        Writer table{.allUp = true};
        HandState state = TableState();
        state.hands[kSeat0].concealed = {T("8m"), T("8m")};
        state.hands[kSeat2].concealed = {T("8m")};
        state.discards = {{T("8m"), kSeat3}};
        table.Write(state);

        EXPECT_EQ(KeysWithFace(table.view, "8m"_intern).size(), 4u);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, ARedFiveHasItsOwnFaceAndTakesItsKeyAlong) {
        Writer table;
        HandState state = TableState();
        state.hands[kSeat0].concealed = {T("5p"), T("0p"), T("0s"), T("0m")};
        table.Write(state);
        EXPECT_EQ(table.At(Hand(0), 0)->face, "5p"_intern);
        EXPECT_EQ(table.At(Hand(0), 1)->face, "0p"_intern);
        EXPECT_EQ(table.At(Hand(0), 2)->face, "0s"_intern);
        EXPECT_EQ(table.At(Hand(0), 3)->face, "0m"_intern);
        const uint32_t red = table.KeyAt(Hand(0), 1);

        // The plain five leaves: the red one moves to its slot and stays the same item
        state.hands[kSeat0].concealed = {T("0p"), T("0s"), T("0m")};
        state.discards.push_back({T("5p"), kSeat0});
        table.Write(state);
        EXPECT_EQ(table.KeyAt(Hand(0), 0), red);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, AnIndicatorIsAnItemOfItsPlaceThatTurnsWhereItLies) {
        Writer table;
        HandState state = TableState();
        state.settings.rules.doraWall = true;
        state.dead = {T("2m"), T("3m"), T("4m"), T("6m"), T("7m")};
        state.openIndicators = 1;
        table.Write(state);
        ExpectNoKeyTwice(table.view);
        EXPECT_EQ(table.At(TableBoardZones::indicators, 0)->face, "2m"_intern);
        EXPECT_EQ(table.At(TableBoardZones::indicators, 0)->prefab, "nodes/MahjongTile"_intern);
        for (int place = 1; place < kIndicatorsPerRow; ++place) {
            EXPECT_EQ(table.At(TableBoardZones::indicators, place)->face, "Back"_intern) << place;
        }
        const uint32_t second = table.KeyAt(TableBoardZones::indicators, 1);

        state.openIndicators = 2;
        EXPECT_FALSE(table.Shows(state));
        EXPECT_TRUE(table.Write(state));
        EXPECT_EQ(table.At(TableBoardZones::indicators, 1)->face, "3m"_intern);
        EXPECT_EQ(table.KeyAt(TableBoardZones::indicators, 1), second);
        ExpectNoKeyTwice(table.view);
    }

    TEST(TableBoardViewTest, ADeclaredSeatUnderAStakeHasAStickInTheZoneOfItsScreenPosition) {
        const auto sticks = [](const BoardView& view) {
            return eastl::count_if(view.items.begin(), view.items.end(), [](const BoardViewItem& item) { return item.prefab == "nodes/MahjongRiichiStick"_intern; });
        };
        Writer table;
        HandState state = TableState();
        state.hands[kSeat2].callingDeclared = true;
        table.Write(state);
        EXPECT_EQ(sticks(table.view), 0) << "no stake, no stick";

        state.settings.rules.callingStake = 1000;
        EXPECT_FALSE(table.Shows(state));
        table.Write(state);
        ASSERT_EQ(sticks(table.view), 1);
        const BoardViewItem* stick = table.At(TableBoardZones::Side(2).stick, 0);
        ASSERT_NE(stick, nullptr);
        EXPECT_TRUE(stick->face.Empty());
        ExpectNoKeyTwice(table.view);
        EXPECT_TRUE(table.Shows(state));
    }

    TEST(TableBoardViewTest, TheFaceOfAHiddenTileIsThatOfTheBackSet) {
        Writer table;
        table.backs = &kTileBackSets[1];
        table.Write(TableState());

        EXPECT_EQ(table.At(Hand(1), 0)->face, "Back_navy"_intern);
        EXPECT_EQ(table.At(TableBoardZones::wallTop, 0)->face, "Stack_navy"_intern);
    }

    TEST(TableBoardViewTest, TheMarksAndTheRaisedTileAreViewStatesOfATileInItsOwnSlot) {
        Writer table;
        table.marks.resize(3);
        table.marks[0].drawn = true;
        table.marks[0].wind = WindMark::Both;
        table.marks[2].raised = true;
        table.Write(TableState());

        const BoardViewItem* first = table.At(Hand(0), 0);
        ASSERT_NE(first, nullptr);
        ASSERT_EQ(first->states.size(), 2u);
        EXPECT_EQ(first->states[0], "drawn"_intern);
        EXPECT_EQ(first->states[1], "windBoth"_intern);
        EXPECT_TRUE(table.At(Hand(0), 1)->states.empty());
        ASSERT_EQ(table.At(Hand(0), 2)->states.size(), 1u);
        EXPECT_EQ(table.At(Hand(0), 2)->states[0], "raised"_intern);
        ASSERT_EQ(table.At(Hand(1), 0)->states.size(), 1u) << "the marks are the viewer's; a side seat's tile is turned";
        EXPECT_EQ(table.At(Hand(1), 0)->states[0], "turnedRight"_intern);
    }

    TEST(TableBoardViewTest, AnUnchangedTableIsNotWrittenAgain) {
        Writer table;
        HandState state = TableState();
        EXPECT_FALSE(table.Shows(state));
        EXPECT_TRUE(table.Write(state));
        EXPECT_TRUE(table.Shows(state));
        EXPECT_FALSE(table.Write(state));

        state.discards.pop_back();
        EXPECT_FALSE(table.Shows(state));
        EXPECT_TRUE(table.Write(state));
    }

}  // namespace BECore::Mahjong::Tests
