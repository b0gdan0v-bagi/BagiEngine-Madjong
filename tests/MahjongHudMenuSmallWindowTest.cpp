#include <tests/MahjongTouchTestSupport.h>

/**
 * The three buttons of `HudMenu` in small narrow windows, under the sizes of `NarrowWindows()`: the canvas has the floor on its scale
 * there while the table keeps shrinking, so the buttons have to move out of the way of the table.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kButtons[] = {"Rules", "Options", "NewGame"};

        const Vector<MatrixWindow>& SmallNarrowWindows() {
            constexpr float kDenseScreen = 2.0f;
            static const Vector<MatrixWindow> windows{MakePhoneWindow(477.0f, 358.0f, 1.0f),        MakePhoneWindow(480.0f, 360.0f, 1.0f), MakePhoneWindow(520.0f, 430.0f, 1.0f),
                                                      MakePhoneWindow(540.0f, 360.0f, 1.0f),        MakePhoneWindow(600.0f, 450.0f, 1.0f), MakePhoneWindow(620.0f, 465.0f, 1.0f),
                                                      MakePhoneWindow(477.0f, 358.0f, kDenseScreen)};
            return windows;
        }

    }  // namespace

    class MahjongHudMenuSmallWindowTest : public MahjongTableTestBase {};

    TEST_F(MahjongHudMenuSmallWindowTest, TheButtonsAreTouchTargetsThatCoverNoTileAndNoSeatPlate) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(menu);

        for (const MatrixWindow& window : SmallNarrowWindows()) {
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            const UICanvasResolved resolved = LayOutInWindow(*menu, window);
            const Rect& safe = resolved.contentBounds;
            for (const char* name : kButtons) {
                SCOPED_TRACE(Format("{} {}", window.label, name).c_str());
                const Rect rect = Require(Element("HudMenu", name)).rect;
                ASSERT_FALSE(rect.IsEmpty());
                const Rect onTable = ToView(rect, *menu, window);
                ExpectClearOfTable(onTable, layout, window.label.c_str());
                for (const Rect& plate : layout.zones.seatPlates) {
                    EXPECT_FALSE(Intersects(onTable, plate)) << "a seat plate at (" << plate.x << ", " << plate.y << ")";
                }
                EXPECT_GE(rect.x, safe.x - 0.01f);
                EXPECT_GE(rect.y, safe.y - 0.01f);
                EXPECT_LE(rect.x + rect.w, safe.x + safe.w + 0.01f);
                EXPECT_LE(rect.y + rect.h, safe.y + safe.h + 0.01f);
                EXPECT_GE(std::min(rect.w, rect.h) * resolved.scale / window.pixelDensity, EngineTouchMinimum() - 0.01f);
                for (const char* other : kButtons) {
                    if (StringView(other) != StringView(name)) {
                        EXPECT_FALSE(Intersects(rect, Require(Element("HudMenu", other)).rect)) << "touches " << other;
                    }
                }
            }
        }
    }

    TEST_F(MahjongHudMenuSmallWindowTest, TheRowTurnsIntoAnLOnlyWhereItWouldReachTheHand) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        auto menu = Canvas("HudMenu");
        ASSERT_TRUE(menu);

        LayOutInWindow(*menu, MakePhoneWindow(620.0f, 465.0f, 1.0f));
        const float rowY = Require(Element("HudMenu", "NewGame")).rect.y;
        EXPECT_EQ(Require(Element("HudMenu", "Rules")).rect.y, rowY);
        EXPECT_EQ(Require(Element("HudMenu", "Options")).rect.y, rowY);

        LayOutInWindow(*menu, MakePhoneWindow(477.0f, 358.0f, 1.0f));
        EXPECT_LT(Require(Element("HudMenu", "Rules")).rect.y, Require(Element("HudMenu", "Options")).rect.y);
    }

}  // namespace BECore::Mahjong::Tests
