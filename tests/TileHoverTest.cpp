#include <Mahjong/Table/TileHover.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/RectTestSupport.h>
#include <tests/ShippedTableLayout.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr bool kFaceUp = true;
        constexpr bool kFaceDown = false;
        constexpr float kPlateW = 200.0f;
        constexpr float kPlateH = 48.0f;

        TableInput InputOfModel(const HandModel& hand) {
            TableInput input;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& held = hand.GetHand(seat);
                input.concealedCount[seat] = static_cast<int>(held.concealed.size());
                input.melds[seat] = held.melds;
                input.bonusCount[seat] = static_cast<int>(held.bonus.size());
            }
            for (const DiscardEntry& entry : hand.Discards()) {
                input.discardSeats.push_back(entry.seat);
            }
            input.wallRemaining = static_cast<int>(hand.GetWall().Remaining());
            return input;
        }

        const TileSlot* Find(const TableLayout& layout, SlotRole role, Seat seat, int index, int part = 0) {
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == role && slot.seat == seat && slot.index == index && slot.part == part) {
                    return &slot;
                }
            }
            return nullptr;
        }

        /// East holds three 7p (no quiet hand holds one) and draws a fourth: a concealed kong is one declaration away.
        HandModel KongModel() {
            return MakeModel(SpecOf("7p 7p 7p 1s 4s 7s 1m 4m 7m 1p 4p Ew Rd", "7p Rd"));
        }

    }  // namespace

    TEST(TileHoverTest, SlotAtFindsTheTileUnderThePointForTheViewerAndForATurnedSideSeat) {
        const HandModel model = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s", "5s"));
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        const TileSlot* viewerTile = Find(layout, SlotRole::HandTile, kSeat0, 3);
        const TileSlot* sideTile = Find(layout, SlotRole::HandTile, kSeat1, 2);
        ASSERT_NE(viewerTile, nullptr);
        ASSERT_NE(sideTile, nullptr);
        ASSERT_NE(sideTile->rotation, 0.0f) << "the right seat's tiles are turned";
        const TileSlot* hitViewer = SlotAt(layout, RectCentreX(viewerTile->rect), RectCentreY(viewerTile->rect));
        ASSERT_NE(hitViewer, nullptr);
        EXPECT_EQ(hitViewer->role, SlotRole::HandTile);
        EXPECT_EQ(hitViewer->seat, kSeat0);
        EXPECT_EQ(hitViewer->index, 3);
        const TileSlot* hitSide = SlotAt(layout, RectCentreX(sideTile->rect), RectCentreY(sideTile->rect));
        ASSERT_NE(hitSide, nullptr);
        EXPECT_EQ(hitSide->seat, kSeat1);
        EXPECT_EQ(hitSide->index, 2) << "the screen rectangle of a turned tile is what the point is tested against";
    }

    TEST(TileHoverTest, SlotAtTakesTheLaterSlotWhereTwoOverlap) {
        const HandModel model = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s", "5s"));
        TableLayout layout = MakeTableLayout(InputOfModel(model));
        ASSERT_GE(layout.slots.size(), 2u);
        // Two hand tiles of the layout made to overlap exactly: whatever lies later in the layout is drawn over the other
        const TileSlot* first = Find(layout, SlotRole::HandTile, kSeat0, 0);
        const TileSlot* second = Find(layout, SlotRole::HandTile, kSeat0, 1);
        ASSERT_NE(first, nullptr);
        ASSERT_NE(second, nullptr);
        ASSERT_LT(first, second);
        layout.slots[static_cast<size_t>(second - layout.slots.data())].rect = first->rect;
        const TileSlot* hit = SlotAt(layout, RectCentreX(first->rect), RectCentreY(first->rect));
        ASSERT_NE(hit, nullptr);
        EXPECT_EQ(hit->index, 1);
    }

    TEST(TileHoverTest, SlotAtFindsNothingOffTheTilesAndNothingOverAWallStack) {
        const HandModel model = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s", "5s"));
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        EXPECT_EQ(SlotAt(layout, -10.0f, -10.0f), nullptr);
        EXPECT_EQ(SlotAt(layout, layout.viewWidth + 10.0f, layout.viewHeight + 10.0f), nullptr);
        const TileSlot* stack = nullptr;
        for (const TileSlot& slot : layout.slots) {
            if (slot.role == SlotRole::WallStack) {
                stack = &slot;
                break;
            }
        }
        ASSERT_NE(stack, nullptr);
        const TileSlot* hit = SlotAt(layout, RectCentreX(stack->rect), RectCentreY(stack->rect));
        EXPECT_TRUE(hit == nullptr || hit->role != SlotRole::WallStack);
    }

    TEST(TileHoverTest, TileOfSlotNamesTheViewersHandTileAndNoOpponentsWhileTheyAreFaceDown) {
        const HandModel model = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s", "5s"));
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        const TileSlot* mine = Find(layout, SlotRole::HandTile, kSeat0, 4);
        const TileSlot* theirs = Find(layout, SlotRole::HandTile, kSeat2, 4);
        ASSERT_NE(mine, nullptr);
        ASSERT_NE(theirs, nullptr);
        const Optional<Tile> shown = TileOfSlot(model, *mine, kFaceUp);
        ASSERT_TRUE(shown.has_value());
        EXPECT_EQ(*shown, model.GetHand(kSeat0).concealed[4]);
        EXPECT_FALSE(TileOfSlot(model, *mine, kFaceDown).has_value()) << "the viewer's hand under the cover";
        EXPECT_FALSE(TileOfSlot(model, *theirs, kFaceDown).has_value());
        const Optional<Tile> atTheEnd = TileOfSlot(model, *theirs, kFaceUp);
        ASSERT_TRUE(atTheEnd.has_value()) << "at the end of a hand every hand is face up";
        EXPECT_EQ(*atTheEnd, model.GetHand(kSeat2).concealed[4]);
    }

    TEST(TileHoverTest, TileOfSlotNamesAnOpenSetAndADiscardWhateverTheFaces) {
        const HandModel model = OpenPungModel(kSeat1Hand, kSeat2Waits, kSeat3Waits);
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        ASSERT_FALSE(model.GetHand(kSeat1).melds.empty());
        ASSERT_FALSE(model.Discards().empty());
        const TileSlot* meld = Find(layout, SlotRole::MeldTile, kSeat1, 0, 1);
        ASSERT_NE(meld, nullptr);
        EXPECT_EQ(TileOfSlot(model, *meld, kFaceDown), Optional<Tile>(T("5p")));
        const int last = static_cast<int>(model.Discards().size()) - 1;
        const TileSlot* pile = Find(layout, SlotRole::DiscardTile, model.Discards()[last].seat, last);
        ASSERT_NE(pile, nullptr);
        EXPECT_EQ(TileOfSlot(model, *pile, kFaceDown), Optional<Tile>(model.Discards()[last].tile));
    }

    TEST(TileHoverTest, TileOfSlotNamesTheRedFiveOfASetInItsPlace) {
        FixedWallSpec spec = SpecOf("5p 1p 2p 9p 9m 9s Rd 3m 3m 6m 3s 6s 8s", "2s");
        spec.hands[kSeat1] = "1m 4m 7m 1s 4s 7s 8m Ew Sw Ww Nw Gd Wd";
        spec.hands[kSeat2] = "5p 5p 0p 1m 4m 7m 1s 4s Ew Sw Ww Nw Gd";
        spec.hands[kSeat3] = "1m 4m 7m 1s 4s 7s 8m Ew Sw Ww Nw Gd Wd";
        MahjongSettings settings;
        settings.rules.redFives = true;
        HandModel model;
        ASSERT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules), true), MakeSeatWinds(kSeat0), Wind::East).has_value());
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(model.Claim(kSeat2, ClaimKind::Pung, Tile{}, true).has_value());
        while (model.GetPhase() == Phase::Claim) {
            ASSERT_TRUE(model.Pass(model.PendingClaimSeats().front()).has_value());
        }
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        const TileSlot* plain = Find(layout, SlotRole::MeldTile, kSeat2, 0, 0);
        const TileSlot* red = Find(layout, SlotRole::MeldTile, kSeat2, 0, 2);
        ASSERT_NE(plain, nullptr);
        ASSERT_NE(red, nullptr);
        EXPECT_EQ(TileOfSlot(model, *plain, kFaceDown), Optional<Tile>(T("5p")));
        EXPECT_EQ(TileOfSlot(model, *red, kFaceDown), Optional<Tile>(T("0p")));
    }

    TEST(TileHoverTest, TileOfSlotNamesABonusTile) {
        FixedWallSpec spec = SpecOf("F1 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s", "5s");
        spec.loose = "9m 9s";
        const HandModel model = MakeModel(spec, kSeat0, Wind::East, /*flowers=*/true);
        ASSERT_FALSE(model.GetHand(kSeat0).bonus.empty());
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        const TileSlot* bonus = Find(layout, SlotRole::BonusTile, kSeat0, 0);
        ASSERT_NE(bonus, nullptr);
        EXPECT_EQ(TileOfSlot(model, *bonus, kFaceDown), Optional<Tile>(model.GetHand(kSeat0).bonus[0]));
    }

    TEST(TileHoverTest, AConcealedKongShowsOnlyWhileItsHandIsFaceUp) {
        HandModel model = KongModel();
        ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("7p")).has_value());
        ASSERT_EQ(model.GetHand(kSeat0).melds.size(), 1u);
        ASSERT_TRUE(model.GetHand(kSeat0).melds[0].concealed);
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        const TileSlot* tile = Find(layout, SlotRole::MeldTile, kSeat0, 0, 2);
        ASSERT_NE(tile, nullptr);
        EXPECT_FALSE(TileOfSlot(model, *tile, kFaceDown).has_value());
        EXPECT_EQ(TileOfSlot(model, *tile, kFaceUp), Optional<Tile>(T("7p")));
    }

    TEST(TileHoverTest, AConcealedKongThatLiesOpenShowsItsInnerTilesTheRedFiveAmongThem) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "5p 5p 0p 1s 4s 7s 1m 4m 7m 1p 4p Ew Rd";
        spec.hands[kSeat1] = "2m 5m 8m 2p 8p 2s 5s Sw Ww Nw Gd Wd Rd";
        spec.hands[kSeat2] = "2m 5m 8m 2p 8p 2s 8s Sw Ww Nw Gd Wd Rd";
        spec.hands[kSeat3] = "3m 6m 9m 3p 9p 3s 9s Ew Ew Sw Gd Wd Nw";
        spec.live = "5p";
        for (const bool open : {false, true}) {
            SCOPED_TRACE(open);
            MahjongSettings settings;
            settings.rules.redFives = true;
            settings.rules.shownConcealedKong = open;
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules), true), MakeSeatWinds(kSeat0), Wind::East).has_value());
            ASSERT_TRUE(model.DeclareConcealedKong(kSeat0, T("5p")).has_value());
            const TableLayout layout = MakeTableLayout(InputOfModel(model));
            const Optional<Tile> down[kTilesPerKong] = {std::nullopt, open ? Optional<Tile>(T("5p")) : std::nullopt, open ? Optional<Tile>(T("0p")) : std::nullopt, std::nullopt};
            const Tile up[kTilesPerKong] = {T("5p"), T("5p"), T("5p"), T("0p")};
            for (int part = 0; part < kTilesPerKong; ++part) {
                const TileSlot* tile = Find(layout, SlotRole::MeldTile, kSeat0, 0, part);
                ASSERT_NE(tile, nullptr) << part;
                EXPECT_EQ(TileOfSlot(model, *tile, kFaceDown), down[part]) << part;
                EXPECT_EQ(TileOfSlot(model, *tile, kFaceUp), Optional<Tile>(up[part])) << part;
            }
        }
    }

    TEST(TileHoverTest, AConcealedKongWithNoTileStaysFaceDown) {
        const Meld hidden = MakeHiddenKong();
        for (int part = 0; part < kTilesPerKong; ++part) {
            EXPECT_FALSE(MeldFaceShown(hidden, part, kFaceDown, true).has_value()) << part;
        }
    }

    TEST(TileHoverTest, AnOpenKongShowsWhetherOrNotTheHandIsFaceUp) {
        HandModel model = UpgradeModel();
        ASSERT_TRUE(model.UpgradeKong(kSeat1, T("5p")).has_value());
        ASSERT_EQ(model.GetHand(kSeat1).melds.size(), 1u);
        ASSERT_FALSE(model.GetHand(kSeat1).melds[0].concealed);
        const TableLayout layout = MakeTableLayout(InputOfModel(model));
        const TileSlot* tile = Find(layout, SlotRole::MeldTile, kSeat1, 0, 3);
        ASSERT_NE(tile, nullptr);
        EXPECT_EQ(TileOfSlot(model, *tile, kFaceDown), Optional<Tile>(T("5p")));
    }

    TEST(TileHoverTest, TileOfSlotGivesNoneForAnIndexOutsideTheModelAndForAWallStack) {
        const HandModel model = MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s", "5s"));
        const int hand = static_cast<int>(model.GetHand(kSeat0).concealed.size());
        for (const SlotRole role : {SlotRole::HandTile, SlotRole::MeldTile, SlotRole::BonusTile, SlotRole::DiscardTile}) {
            for (const int index : {hand + 5, -1}) {
                TileSlot slot;
                slot.role = role;
                slot.seat = kSeat0;
                slot.index = index;
                EXPECT_FALSE(TileOfSlot(model, slot, kFaceUp).has_value()) << "role " << static_cast<int>(role) << " index " << index;
            }
        }
        TileSlot stack;
        stack.role = SlotRole::WallStack;
        EXPECT_FALSE(TileOfSlot(model, stack, kFaceUp).has_value());
        TileSlot noSeat;
        noSeat.role = SlotRole::HandTile;
        noSeat.seat = kNoSeat;
        EXPECT_FALSE(TileOfSlot(model, noSeat, kFaceUp).has_value());
    }

    TEST(TileHoverTest, ThePlateLiesBelowATileWithRoomAndNeverOverlapsIt) {
        const Rect tile(600.0f, 200.0f, 48.0f, 64.0f);
        const Rect plate = HoverPlateRect(tile, kPlateW, kPlateH, kViewWidth, kViewHeight);
        EXPECT_FLOAT_EQ(plate.w, kPlateW);
        EXPECT_FLOAT_EQ(plate.h, kPlateH);
        EXPECT_GE(plate.y, tile.y + tile.h) << "below the tile";
        EXPECT_TRUE(Apart(plate, tile));
        EXPECT_NEAR(RectCentreX(plate), RectCentreX(tile), kLayoutTolerance);
    }

    TEST(TileHoverTest, ThePlateGoesAboveATileAtTheBottomAndStaysInsideTheViewAtAllFourCorners) {
        const Rect bottom(600.0f, kViewHeight - 70.0f, 48.0f, 64.0f);
        const Rect above = HoverPlateRect(bottom, kPlateW, kPlateH, kViewWidth, kViewHeight);
        EXPECT_LE(above.y + above.h, bottom.y) << "above the tile: it does not fit below";
        EXPECT_TRUE(Apart(above, bottom));
        const float right = kViewWidth - 48.0f;
        const float low = kViewHeight - 64.0f;
        for (const Rect tile : {Rect(0.0f, 0.0f, 48.0f, 64.0f), Rect(right, 0.0f, 48.0f, 64.0f), Rect(0.0f, low, 48.0f, 64.0f), Rect(right, low, 48.0f, 64.0f)}) {
            const Rect plate = HoverPlateRect(tile, kPlateW, kPlateH, kViewWidth, kViewHeight);
            EXPECT_TRUE(InView(plate, kViewWidth, kViewHeight, kLayoutTolerance)) << "tile at " << tile.x << ", " << tile.y;
            EXPECT_TRUE(Apart(plate, tile)) << "tile at " << tile.x << ", " << tile.y;
        }
    }

}  // namespace BECore::Mahjong::Tests
