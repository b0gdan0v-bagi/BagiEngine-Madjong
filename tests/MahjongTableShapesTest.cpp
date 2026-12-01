#include <Mahjong/Table/TapSelect.h>
#include <tests/TableShapeTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// The windows of a shape the table is checked in: its design window, and the fitted ones (bars on the sides, or above and below).
        Vector<MatrixWindow> WindowsOf(TableShape shape) {
            if (shape == TableShape::Narrow) {
                return {DesignWindowOf(shape),
                        MakePhoneWindow(1024.0f, 768.0f, 1.0f),
                        MakePhoneWindow(1500.0f, 1000.0f, 1.0f),
                        MakePhoneWindow(640.0f, 480.0f, 1.0f),
                        MakePhoneWindow(1024.0f, 768.0f, 2.0f),
                        MakePhoneWindow(kCompactWindowWidth, kCompactWindowHeight, 1.0f)};
            }
            return {DesignWindowOf(shape), MakePhoneWindow(2560.0f, 1080.0f, 1.0f), MakePhoneWindow(3200.0f, 900.0f, 1.0f), MakePhoneWindow(915.0f, 330.0f, 2.6f),
                    MakePhoneWindow(851.0f, 393.0f, 2.6f)};
        }

        constexpr TableShape kNarrowAndWide[] = {TableShape::Narrow, TableShape::Wide};

        const char* NameOf(TableShape shape) {
            return shape == TableShape::Narrow ? "narrow" : "wide";
        }

        /// `WindowsOf` both shapes, the narrow one first.
        Vector<MatrixWindow> NarrowAndWideWindows() {
            Vector<MatrixWindow> windows = WindowsOf(TableShape::Narrow);
            for (const MatrixWindow& window : WindowsOf(TableShape::Wide)) {
                windows.push_back(window);
            }
            return windows;
        }

    }  // namespace

    class MahjongTableShapesTest : public MahjongTableShapeTestBase {};

    TEST_F(MahjongTableShapesTest, TheViewOfAnOutputIsTheDesignOfItsShapeAndTheLayoutHasTheShape) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NE(MahjongScene(), nullptr);
        for (const TableShape shape : kNarrowAndWide) {
            for (const MatrixWindow& window : WindowsOf(shape)) {
                SetWindow(*_renderer, window);
                Draw();
                EXPECT_EQ(ShapeOf(window), shape) << NameOf(shape) << " " << window.label.c_str();
                EXPECT_EQ(MahjongScene()->GetViewWidth(), DesignWidthOf(shape)) << window.label.c_str();
                EXPECT_EQ(MahjongScene()->GetViewHeight(), DesignHeightOf(shape)) << window.label.c_str();
                EXPECT_EQ(_table->GetLayout().shape, shape) << window.label.c_str();
                EXPECT_EQ(_table->GetLayout().viewWidth, DesignWidthOf(shape)) << window.label.c_str();
                EXPECT_EQ(_table->GetLayout().viewHeight, DesignHeightOf(shape)) << window.label.c_str();
            }
        }
        // The landscape view is for what is between: 16:9 and 16:10
        for (const MatrixWindow& window : {DesignWindowOf(TableShape::Landscape), MakePhoneWindow(1920.0f, 1080.0f, 1.0f), MakePhoneWindow(1600.0f, 1000.0f, 1.0f)}) {
            SetWindow(*_renderer, window);
            Draw();
            EXPECT_EQ(_table->GetLayout().shape, TableShape::Landscape) << window.label.c_str();
            EXPECT_EQ(MahjongScene()->GetViewWidth(), kViewWidth) << window.label.c_str();
        }
    }

    TEST_F(MahjongTableShapesTest, TheLayoutIsTheLayoutOfTheWindowAndTheNarrowOneIgnoresTheProfile) {
        for (const TableShape shape : kNarrowAndWide) {
            for (const MatrixWindow& window : WindowsOf(shape)) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                const TableLayout& layout = _table->GetLayout();
                EXPECT_TRUE(SameSlots(layout, TableLayoutFor(window, InputOf(Hand())))) << NameOf(shape) << " " << window.label.c_str();
                if (shape == TableShape::Narrow) {
                    EXPECT_EQ(layout.profile, TableProfile{}) << window.label.c_str() << ": the narrow layout ignores the profile";
                    int tiles = 0;
                    for (const TileSlot& slot : layout.slots) {
                        if (slot.role == SlotRole::HandTile && slot.seat == layout.viewer) {
                            ++tiles;
                            EXPECT_EQ(slot.rect.w, kViewerHandTileW) << window.label.c_str();
                        }
                    }
                    EXPECT_EQ(tiles, kDealtTiles + 1) << window.label.c_str() << ": one row of 14";
                } else {
                    EXPECT_EQ(layout.profile.phone, TableProfileOf(window).phone) << window.label.c_str() << ": the wide table has the profile the rule gives";
                }
            }
        }
        // A landscape phone is a wide window with the large hand
        ASSERT_NO_FATAL_FAILURE(StartIn(MakePhoneWindow(915.0f, 330.0f, 2.6f)));
        EXPECT_TRUE(_table->GetLayout().profile.phone);
    }

    TEST_F(MahjongTableShapesTest, EveryTileIsDrawnAtItsSlotAndTheSideSeatsAreTurned) {
        ExpectEveryTileAtItsSlotAndTheSideSeatsTurned({DesignWindowOf(TableShape::Narrow), DesignWindowOf(TableShape::Wide)});
    }

    TEST_F(MahjongTableShapesTest, TheFeltAndTheRimFillTheViewInEveryWindow) {
        ExpectFeltAndRimFillTheView(NarrowAndWideWindows());
    }

    TEST_F(MahjongTableShapesTest, AClickOnAHandTileInAFittedWindowDiscardsThatTileWhereTheTileIsBigEnough) {
        // Windows with a hand tile of the touch minimum or more: the regime is the mouse's
        const MatrixWindow windows[] = {MakePhoneWindow(1024.0f, 768.0f, 1.0f),  MakePhoneWindow(1500.0f, 1000.0f, 1.0f), MakePhoneWindow(1024.0f, 768.0f, 2.0f),
                                        MakePhoneWindow(2560.0f, 1080.0f, 1.0f), DesignWindowOf(TableShape::Wide),        DesignWindowOf(TableShape::Narrow)};
        for (const MatrixWindow& window : windows) {
            for (int index = 0; index < kDealtTiles + 1; ++index) {
                ASSERT_NO_FATAL_FAILURE(StartIn(window));
                ASSERT_EQ(_game->GetSession().Actor(), kSeat0);
                const Tile tile = Hand().GetHand(kSeat0).concealed[static_cast<size_t>(index)];
                const auto [x, y] = HandTilePoint(window, index);
                EXPECT_FALSE(Click(x, y)) << "no canvas takes the click: the table does";
                ASSERT_FALSE(Hand().Discards().empty()) << window.label.c_str() << " tile " << index;
                EXPECT_EQ(Hand().Discards().front().tile, tile) << window.label.c_str() << " tile " << index;
            }
        }
    }

    TEST_F(MahjongTableShapesTest, ATapOnAHandTileSelectsItAndASecondOneDiscardsIt) {
        // A touch makes the regime the tap's in every window (`_touchSeen`), the bars on the sides or above and below
        ExpectTapSelectsThenDiscards({MakePhoneWindow(640.0f, 480.0f, 1.0f), MakePhoneWindow(1024.0f, 768.0f, 2.0f), MakePhoneWindow(915.0f, 330.0f, 2.6f), MakePhoneWindow(2560.0f, 1080.0f, 1.0f)});
    }

    TEST_F(MahjongTableShapesTest, AMouseClickSelectsWhereTheTileIsUnderTheTouchMinimumAndDiscardsWhereItIsNot) {
        const TileSlot* slot = nullptr;
        // Narrow, 640 x 480 at density 1: the tile of 48 units is 28 pt: a click selects. At 1024 x 768 at density 2 it is 45 pt: a click discards.
        const MatrixWindow small = MakePhoneWindow(640.0f, 480.0f, 1.0f);
        ASSERT_NO_FATAL_FAILURE(StartIn(small));
        slot = SlotOf(SlotRole::HandTile, kSeat0, 3);
        ASSERT_NE(slot, nullptr);
        EXPECT_LT(slot->rect.w * TableFit(small).scale / small.pixelDensity, EngineTouchMinimum());
        EXPECT_TRUE(
            UsesTapToSelect(false, small.outputWidth, small.outputHeight, small.pixelDensity, EngineTouchMinimum(), _table->GetLayout().profile.handTileW, kNarrowViewWidth, kNarrowViewHeight));
        {
            const auto [x, y] = OutCentre(small, slot->rect);
            ASSERT_FALSE(Click(x, y));
            Draw();
            EXPECT_EQ(_table->SelectedHandIndex(), 3) << "a mouse click selects where the tile is under the minimum";
            EXPECT_TRUE(Hand().Discards().empty());
        }
        const MatrixWindow tablet = MakePhoneWindow(1024.0f, 768.0f, 2.0f);
        ASSERT_NO_FATAL_FAILURE(StartIn(tablet));
        slot = SlotOf(SlotRole::HandTile, kSeat0, 3);
        ASSERT_NE(slot, nullptr);
        EXPECT_GE(slot->rect.w * TableFit(tablet).scale / tablet.pixelDensity, EngineTouchMinimum());
        const auto [x, y] = OutCentre(tablet, slot->rect);
        ASSERT_FALSE(Click(x, y));
        EXPECT_FALSE(Hand().Discards().empty()) << "a window with a tile of 45 pt: the click discards";

        // Wide: a landscape phone has the large hand, whose tile is the touch minimum or the most the view holds (the rule's), so a click is the rule's too
        const MatrixWindow phone = MakePhoneWindow(915.0f, 330.0f, 2.6f);
        ASSERT_NO_FATAL_FAILURE(StartIn(phone));
        slot = SlotOf(SlotRole::HandTile, kSeat0, 3);
        ASSERT_NE(slot, nullptr);
        const bool selects =
            UsesTapToSelect(false, phone.outputWidth, phone.outputHeight, phone.pixelDensity, EngineTouchMinimum(), _table->GetLayout().profile.handTileW, kWideViewWidth, kViewHeight);
        const auto [px, py] = OutCentre(phone, slot->rect);
        ASSERT_FALSE(Click(px, py));
        Draw();
        EXPECT_EQ(_table->SelectedHandIndex() == 3, selects) << "the click selects exactly where `UsesTapToSelect` says";
        EXPECT_EQ(Hand().Discards().empty(), selects);
    }

    TEST_F(MahjongTableShapesTest, TheSelectedTileRisesOverItsSlotAndKeepsClearOfTheBonusAndMeldRow) {
        // The narrow table, where the bonus and meld tiles lie in a row right above the hand (the wide one has the phone profile where a tile is
        // selected by tap: `MahjongTablePhoneTest` holds its raised tile)
        ExpectSelectedTileRisesClearOfTheRows({MakePhoneWindow(640.0f, 480.0f, 1.0f), MakePhoneWindow(1024.0f, 768.0f, 1.0f)});
    }

    TEST_F(MahjongTableShapesTest, TheMarksLieOnTheScreenRectanglesOfTheSlotsInEveryWindow) {
        ExpectMarksOnTheSlots(NarrowAndWideWindows());
    }

    TEST_F(MahjongTableShapesTest, TheChowFrameLiesOnTheTwoTilesTheHoveredChowTakesInEveryWindowWhereActionsIsShown) {
        ExpectChowFrameOnTheTakenTiles(NarrowAndWideWindows());
    }

    TEST_F(MahjongTableShapesTest, TheActionCanvasesFollowTheCompactRuleOfTheViewOfTheWindow) {
        size_t compact = 0;
        size_t plain = 0;
        for (const TableShape shape : kNarrowAndWide) {
            for (const MatrixWindow& window : WindowsOf(shape)) {
                ASSERT_NO_FATAL_FAILURE(StartWith(window, kPersonAtSeat1, ClaimWindowModel()));
                const bool rule = IsCompactWindow(window);
                EXPECT_EQ(CanvasShown("Actions"), !rule) << NameOf(shape) << " " << window.label.c_str();
                EXPECT_EQ(CanvasShown("HintsButton"), !rule) << window.label.c_str() << ": the button of the hints goes with `Actions`";
                EXPECT_EQ(CanvasShown("ActionsCompact"), rule) << window.label.c_str();
                (rule ? compact : plain)++;
            }
        }
        EXPECT_EQ(compact, 1u) << "only the nearly square narrow window shows the compact row";
        EXPECT_GT(plain, 0u);
        EXPECT_TRUE(IsCompactWindow(MakePhoneWindow(kCompactWindowWidth, kCompactWindowHeight, 1.0f)));
        EXPECT_FALSE(IsCompactWindow(MakePhoneWindow(640.0f, 480.0f, 1.0f))) << "the narrow table's buttons are 33 px there";
    }

    TEST_F(MahjongTableShapesTest, AResizeAcrossTheShapesStartsTheTilesWithNoFlightAndKeepsThemInsideTheView) {
        UseFlights();
        struct Change {
            MatrixWindow from;
            MatrixWindow to;
        };
        const Change changes[] = {{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Narrow)},
                                  {DesignWindowOf(TableShape::Narrow), DesignWindowOf(TableShape::Landscape)},
                                  {DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Wide)},
                                  {DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Portrait)}};
        for (const Change& change : changes) {
            // Control: a discard between two draws in the same window flies
            ASSERT_NO_FATAL_FAILURE(StartIn(change.from));
            const auto [x, y] = HandTilePoint(change.from, 0);
            EXPECT_FALSE(Click(x, y));
            Draw();
            EXPECT_GT(_table->FlightCount(), 0u) << change.from.label.c_str() << ": a discard makes a flight";

            ASSERT_NO_FATAL_FAILURE(StartIn(change.from));
            const auto [x2, y2] = HandTilePoint(change.from, 0);
            EXPECT_FALSE(Click(x2, y2));
            SetWindow(*_renderer, change.to);
            Draw();
            EXPECT_EQ(_table->GetLayout().shape, ShapeOf(change.to)) << change.to.label.c_str();
            EXPECT_EQ(_table->FlightCount(), 0u) << change.from.label.c_str() << " to " << change.to.label.c_str() << ": another shape: no flight crosses it";
            ExpectEveryTileInsideTheOutput(change.to, "after the change");
        }
    }

    TEST_F(MahjongTableShapesTest, TheTilesOfTheNarrowTableFlyInsideTheView) {
        FlyComputerSteps(DesignWindowOf(TableShape::Narrow));
    }

    TEST_F(MahjongTableShapesTest, TheTilesOfTheNarrowTableFlyInsideAFittedWindowToo) {
        FlyComputerSteps(MakePhoneWindow(1024.0f, 768.0f, 1.0f));
    }

    TEST_F(MahjongTableShapesTest, TheTilesOfTheWideTableFlyInsideTheView) {
        FlyComputerSteps(DesignWindowOf(TableShape::Wide));
    }

    TEST_F(MahjongTableShapesTest, TheTilesOfTheWideTableFlyInsideAFittedWindowToo) {
        FlyComputerSteps(MakePhoneWindow(2560.0f, 1080.0f, 1.0f));
    }

    TEST_F(MahjongTableShapesTest, TheTilesOfTheWideTableFlyInsideALandscapePhone) {
        FlyComputerSteps(MakePhoneWindow(915.0f, 330.0f, 2.6f));
    }

}  // namespace BECore::Mahjong::Tests
