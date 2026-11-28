#include <Mahjong/Table/TapSelect.h>
#include <gtest/gtest.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr Optional<int> kNone = std::nullopt;

        TapOutcome Out(TapAction action, int index = 0) {
            return TapOutcome{action, index};
        }

    }  // namespace

    TEST(TapSelectTest, WithTheRegimeOffAHitDiscardsAtOnceAndNoHitDoesNothing) {
        EXPECT_EQ(StepTap(kNone, 4, false), Out(TapAction::Discard, 4));
        EXPECT_EQ(StepTap(2, 4, false), Out(TapAction::Discard, 4));
        EXPECT_EQ(StepTap(4, 4, false), Out(TapAction::Discard, 4));
        EXPECT_EQ(StepTap(kNone, kNone, false), Out(TapAction::Nothing));
        EXPECT_EQ(StepTap(3, kNone, false), Out(TapAction::Nothing)) << "the one-click regime keeps no selection to clear";
    }

    TEST(TapSelectTest, TheFirstTapSelectsAndTheSecondOnTheSameTileDiscards) {
        EXPECT_EQ(StepTap(kNone, 5, true), Out(TapAction::Select, 5));
        EXPECT_EQ(StepTap(5, 5, true), Out(TapAction::Discard, 5));
        EXPECT_EQ(StepTap(0, 0, true), Out(TapAction::Discard, 0)) << "index 0 is a tile like any other";
    }

    TEST(TapSelectTest, ATapOnAnotherTileMovesTheSelection) {
        EXPECT_EQ(StepTap(5, 6, true), Out(TapAction::Select, 6));
        EXPECT_EQ(StepTap(5, 0, true), Out(TapAction::Select, 0));
    }

    TEST(TapSelectTest, ATapOnNothingClearsTheSelectionWhenThereIsOne) {
        EXPECT_EQ(StepTap(5, kNone, true), Out(TapAction::Clear));
        EXPECT_EQ(StepTap(0, kNone, true), Out(TapAction::Clear));
        EXPECT_EQ(StepTap(kNone, kNone, true), Out(TapAction::Nothing));
    }

    TEST(TapSelectTest, ARaisedTileMovesUpByTheRiseAtTheScaleOfTheLayout) {
        const Rect slot(100.0f, 600.0f, kViewerHandTileW, kViewerHandTileH);
        const Rect raised = RaisedRect(slot);
        EXPECT_FLOAT_EQ(raised.x, slot.x);
        EXPECT_FLOAT_EQ(raised.w, slot.w);
        EXPECT_FLOAT_EQ(raised.h, slot.h);
        EXPECT_FLOAT_EQ(raised.y, slot.y - kSelectedTileRise);
        const Rect doubled(200.0f, 1200.0f, 2.0f * kViewerHandTileW, 2.0f * kViewerHandTileH);
        EXPECT_FLOAT_EQ(RaisedRect(doubled).y, doubled.y - 2.0f * kSelectedTileRise);
        EXPECT_NEAR(kSelectedTileRise, kViewerHandTileH / 4.0f, 0.001f);
    }

}  // namespace BECore::Mahjong::Tests
