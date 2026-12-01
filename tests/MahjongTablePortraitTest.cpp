#include <tests/TableShapeTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// The portrait windows the table is checked in: the design size, two phones (bars on the top and the bottom), a 3:4 tablet and a
        /// square (bars on the sides).
        const Vector<MatrixWindow>& PortraitWindows() {
            static const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Portrait), MakePhoneWindow(390.0f, 844.0f, 3.0f), MakePhoneWindow(360.0f, 640.0f, 2.0f),
                                                      MakePhoneWindow(768.0f, 1024.0f, 1.0f), MakePhoneWindow(480.0f, 480.0f, 1.0f)};
            return windows;
        }

        /// A window too narrow for the buttons of `Actions` to be touch targets, with a bar under the portrait table for the compact row.
        MatrixWindow NarrowPortraitWindow() {
            return MakePhoneWindow(300.0f, 900.0f, 1.0f);
        }

    }  // namespace

    class MahjongTablePortraitTest : public MahjongTableShapeTestBase {};

    TEST_F(MahjongTablePortraitTest, ATallOutputDrawsThePortraitViewAndALandscapeOneNot) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NE(MahjongScene(), nullptr);
        for (const MatrixWindow& window : PortraitWindows()) {
            SetWindow(*_renderer, window);
            Draw();
            EXPECT_EQ(MahjongScene()->GetViewWidth(), kPortraitViewWidth) << window.label.c_str();
            EXPECT_EQ(MahjongScene()->GetViewHeight(), kPortraitViewHeight) << window.label.c_str();
            EXPECT_EQ(_table->GetLayout().shape, TableShape::Portrait) << window.label.c_str();
            EXPECT_EQ(_table->GetLayout().viewWidth, kPortraitViewWidth) << window.label.c_str();
            EXPECT_EQ(_table->GetLayout().viewHeight, kPortraitViewHeight) << window.label.c_str();
        }
        for (const MatrixWindow& window : {DesignWindowOf(TableShape::Landscape), MakePhoneWindow(1920.0f, 1080.0f, 1.0f)}) {
            SetWindow(*_renderer, window);
            Draw();
            EXPECT_EQ(MahjongScene()->GetViewWidth(), kViewWidth) << window.label.c_str();
            EXPECT_EQ(_table->GetLayout().shape, TableShape::Landscape) << window.label.c_str();
        }
    }

    TEST_F(MahjongTablePortraitTest, TheLayoutIsThePortraitLayoutOfTheWindowAndHasNoPhoneProfile) {
        for (const MatrixWindow& window : PortraitWindows()) {
            ASSERT_NO_FATAL_FAILURE(StartIn(window));
            const TableLayout& layout = _table->GetLayout();
            EXPECT_TRUE(SameSlots(layout, TableLayoutFor(window, InputOf(Hand())))) << window.label.c_str();
            EXPECT_EQ(layout.profile, TableProfile{}) << window.label.c_str() << ": the portrait layout ignores the profile";
            int tiles = 0;
            for (const TileSlot& slot : layout.slots) {
                if (slot.role == SlotRole::HandTile && slot.seat == layout.viewer) {
                    ++tiles;
                    EXPECT_EQ(slot.rect.w, kViewerHandTileW) << window.label.c_str();
                    EXPECT_EQ(slot.rect.h, kViewerHandTileH) << window.label.c_str();
                }
            }
            EXPECT_EQ(tiles, kDealtTiles + 1) << window.label.c_str() << ": one row of 14";
        }
    }

    TEST_F(MahjongTablePortraitTest, EveryTileIsDrawnAtItsSlotAndTheSideSeatsAreTurned) {
        ExpectEveryTileAtItsSlotAndTheSideSeatsTurned({DesignWindowOf(TableShape::Portrait)});
    }

    TEST_F(MahjongTablePortraitTest, TheFeltAndTheRimFillTheViewInEveryPortraitWindow) {
        ExpectFeltAndRimFillTheView(PortraitWindows());
    }

    TEST_F(MahjongTablePortraitTest, AClickOnAHandTileInAFittedWindowDiscardsThatTile) {
        // A window with a hand tile of at least the touch minimum: the regime is the mouse's; the bars are on the sides (3:4) or above and below
        for (const MatrixWindow& window : {MakePhoneWindow(768.0f, 1024.0f, 1.0f), MakePhoneWindow(720.0f, 1280.0f, 1.0f), MakePhoneWindow(1000.0f, 1300.0f, 1.0f)}) {
            for (int index = 0; index < kDealtTiles + 1; ++index) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                ASSERT_EQ(_game->GetSession().Actor(), kSeat0);
                const Tile tile = Hand().GetHand(kSeat0).concealed[static_cast<size_t>(index)];
                const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat0, index);
                ASSERT_NE(slot, nullptr);
                const auto [x, y] = OutCentre(window, slot->rect);
                EXPECT_FALSE(Click(x, y)) << "no canvas takes the click: the table does";
                ASSERT_FALSE(Hand().Discards().empty()) << window.label.c_str() << " tile " << index;
                EXPECT_EQ(Hand().Discards().front().tile, tile) << window.label.c_str() << " tile " << index;
            }
        }
    }

    TEST_F(MahjongTablePortraitTest, ATapOnAHandTileSelectsItAndASecondOneDiscardsItInAPhone) {
        ExpectTapSelectsThenDiscards({MakePhoneWindow(390.0f, 844.0f, 3.0f), MakePhoneWindow(360.0f, 640.0f, 2.0f), MakePhoneWindow(768.0f, 1024.0f, 1.0f)});
    }

    TEST_F(MahjongTablePortraitTest, TheOneRowHandOfAPhoneSelectsByTheRuleAndTheDesktopSizeDoesNot) {
        // 390 pt wide: the tile of 48 units is 26 pt, under the touch minimum, so a click selects; a window that holds the tile at the minimum discards at once
        const MatrixWindow phone = MakePhoneWindow(390.0f, 844.0f, 3.0f);
        ASSERT_NO_FATAL_FAILURE(StartIn(phone));
        const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat0, 3);
        ASSERT_NE(slot, nullptr);
        EXPECT_LT(slot->rect.w * TableFit(phone).scale / phone.pixelDensity, EngineTouchMinimum());
        const auto [x, y] = OutCentre(phone, slot->rect);
        ASSERT_FALSE(Click(x, y));
        Draw();
        EXPECT_EQ(_table->SelectedHandIndex(), 3) << "a mouse click selects where the tile is under the minimum";
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Portrait)));
        const TileSlot* big = SlotOf(SlotRole::HandTile, kSeat0, 3);
        ASSERT_NE(big, nullptr);
        ASSERT_FALSE(Click(big->rect.x + big->rect.w * 0.5f, big->rect.y + big->rect.h * 0.5f));
        EXPECT_FALSE(Hand().Discards().empty()) << "a window with a tile of 48 pt: the click discards";
    }

    TEST_F(MahjongTablePortraitTest, TheSelectedTileRisesOverItsSlotAndKeepsClearOfTheBonusAndMeldRow) {
        ExpectSelectedTileRisesClearOfTheRows({MakePhoneWindow(390.0f, 844.0f, 3.0f)});
    }

    TEST_F(MahjongTablePortraitTest, TheMarksLieOnTheScreenRectanglesOfTheSlotsInEveryPortraitWindow) {
        ExpectMarksOnTheSlots(PortraitWindows());
    }

    TEST_F(MahjongTablePortraitTest, TheChowFrameLiesOnTheTwoTilesTheHoveredChowTakesInEveryPortraitWindow) {
        ExpectChowFrameOnTheTakenTiles(PortraitWindows());
    }

    TEST_F(MahjongTablePortraitTest, TheActionCanvasesFollowTheCompactRuleOfThePortraitView) {
        Vector<MatrixWindow> windows = PortraitWindows();
        windows.push_back(NarrowPortraitWindow());
        size_t compact = 0;
        size_t plain = 0;
        for (const MatrixWindow& window : windows) {
            ASSERT_NO_FATAL_FAILURE(StartWith(window, kPersonAtSeat1, ClaimWindowModel()));
            const bool rule = IsCompactWindow(window);
            EXPECT_EQ(CanvasShown("Actions"), !rule) << window.label.c_str();
            EXPECT_EQ(CanvasShown("HintsButton"), !rule) << window.label.c_str() << ": the button of the hints goes with `Actions`";
            EXPECT_EQ(CanvasShown("ActionsCompact"), rule) << window.label.c_str();
            (rule ? compact : plain)++;
        }
        EXPECT_GT(compact, 0u) << "a narrow portrait window shows the compact row";
        EXPECT_GT(plain, 0u) << "a phone's portrait buttons are touch targets without it";
        // A phone keeps `Actions` (the higher buttons of the portrait table are touch targets at its width), the narrow window does not
        EXPECT_FALSE(IsCompactWindow(MakePhoneWindow(390.0f, 844.0f, 3.0f)));
        EXPECT_TRUE(IsCompactWindow(NarrowPortraitWindow()));
    }

    TEST_F(MahjongTablePortraitTest, ARotationOfTheWindowSwapsTheShapeAndStartsTheTilesWithNoFlight) {
        UseFlights();
        const MatrixWindow landscape = DesignWindowOf(TableShape::Landscape);
        const MatrixWindow portrait = DesignWindowOf(TableShape::Portrait);

        // Control: a discard between two draws in the same window flies
        ASSERT_NO_FATAL_FAILURE(StartIn(landscape));
        const TileSlot* slot = SlotOf(SlotRole::HandTile, kSeat0, 0);
        ASSERT_NE(slot, nullptr);
        EXPECT_FALSE(Click(slot->rect.x + slot->rect.w * 0.5f, slot->rect.y + slot->rect.h * 0.5f));
        Draw();
        EXPECT_GT(_table->FlightCount(), 0u) << "a discard makes a flight";

        ASSERT_NO_FATAL_FAILURE(StartIn(landscape));
        slot = SlotOf(SlotRole::HandTile, kSeat0, 0);
        ASSERT_NE(slot, nullptr);
        EXPECT_FALSE(Click(slot->rect.x + slot->rect.w * 0.5f, slot->rect.y + slot->rect.h * 0.5f));
        SetWindow(*_renderer, portrait);
        Draw();
        EXPECT_EQ(_table->GetLayout().shape, TableShape::Portrait);
        EXPECT_EQ(_table->FlightCount(), 0u) << "another shape: no flight crosses it";
        ExpectEveryTileInsideTheOutput(portrait, "after the turn");

        SetWindow(*_renderer, landscape);
        Draw();
        EXPECT_EQ(_table->GetLayout().shape, TableShape::Landscape);
        EXPECT_EQ(_table->FlightCount(), 0u);
    }

    TEST_F(MahjongTablePortraitTest, TheTilesOfAPortraitTableFlyInsideTheView) {
        FlyComputerSteps(DesignWindowOf(TableShape::Portrait));
    }

    TEST_F(MahjongTablePortraitTest, TheTilesOfAPortraitTableFlyInsideAFittedWindowToo) {
        FlyComputerSteps(MakePhoneWindow(390.0f, 844.0f, 3.0f));
    }

}  // namespace BECore::Mahjong::Tests
