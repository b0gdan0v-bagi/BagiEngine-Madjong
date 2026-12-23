#include <Mahjong/Table/ScoreText.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// The dora indicators on the table of the game: drawn, named under the pointer, and absent under rules without a dora wall.
namespace BECore::Mahjong::Tests {

    class MahjongTableIndicatorsTest : public MahjongTableTestBase {
    protected:
        /// A riichi hand with the 2m as its indicator, laid on the table of a match with a person.
        void LayRiichiHand() {
            FixedWallSpec spec = SpecOf(kPlainHand, "9p");
            spec.dora = "2m";
            MahjongSettings settings = RiichiSettings();
            settings.rules.redFives = false;
            HandModel model;
            ASSERT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
            ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));
        }

        Vector<TileSlot> IndicatorSlots() const {
            Vector<TileSlot> found;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.role == SlotRole::Indicator) {
                    found.push_back(slot);
                }
            }
            return found;
        }

        String HoveredName(const Rect& rect) {
            HoverAt(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
            Draw();
            return Var("tileHoverText");
        }
    };

    TEST_F(MahjongTableIndicatorsTest, ARiichiTableDrawsOneFaceAndFourBacksAndNamesTheFace) {
        ASSERT_NO_FATAL_FAILURE(LayRiichiHand());
        const Vector<TileSlot> slots = IndicatorSlots();
        ASSERT_EQ(slots.size(), static_cast<size_t>(kIndicatorsPerRow));
        const Vector<DrawCall> calls = TileCalls();
        for (const TileSlot& slot : slots) {
            const auto drawn = eastl::find_if(calls.begin(), calls.end(), [&slot](const DrawCall& call) { return SameBox(call.rect, slot.rect); });
            ASSERT_NE(drawn, calls.end()) << slot.index;
            EXPECT_TRUE(SameSource(*drawn, slot.index == 0 ? SourceRect(T("2m")) : BackRect())) << slot.index;
        }
        const String name = TileName(CoreManager::GetUIStrings(), T("2m"));
        EXPECT_EQ(HoveredName(slots[0].rect), name);
        EXPECT_EQ(HoveredName(slots[1].rect), "") << "a back has no name";
    }

    TEST_F(MahjongTableIndicatorsTest, ADeclaredWinShowsTheUraRowUnderTheDora) {
        // East declares with the Rd it drew and wins on the 4m South draws and lets go
        FixedWallSpec spec = SpecOf("2m 3m 4p 5p 6p 7p 8p 9p 2s 3s 4s 9s 9s", "Rd 4m");
        spec.dora = "2m";
        spec.ura = "7s";
        MahjongSettings settings = RiichiSettings();
        settings.rules.redFives = false;
        HandModel model;
        ASSERT_TRUE(model.Begin(settings, MakeFixedWall(spec, false, kSeat0, WallShapeOf(settings.rules)), MakeSeatWinds(kSeat0), Wind::East).has_value());
        ASSERT_TRUE(model.Discard(kSeat0, T("Rd"), true).has_value());
        ASSERT_TRUE(model.Discard(kSeat1, T("4m")).has_value());
        ASSERT_TRUE(model.Claim(kSeat0, ClaimKind::Mahjong).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Finished);
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, model));

        const Vector<TileSlot> slots = IndicatorSlots();
        ASSERT_EQ(slots.size(), static_cast<size_t>(kIndicatorRows * kIndicatorsPerRow));
        const Vector<DrawCall> calls = TileCalls();
        for (const TileSlot& slot : slots) {
            const auto drawn = eastl::find_if(calls.begin(), calls.end(), [&slot](const DrawCall& call) { return SameBox(call.rect, slot.rect); });
            ASSERT_NE(drawn, calls.end()) << slot.part << " " << slot.index;
            const Rect source = slot.index == 0 ? SourceRect(T(slot.part == 0 ? "2m" : "7s")) : BackRect();
            EXPECT_TRUE(SameSource(*drawn, source)) << slot.part << " " << slot.index;
        }
    }

    TEST_F(MahjongTableIndicatorsTest, ATableWithoutADoraWallHasNoIndicatorSlot) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
        EXPECT_TRUE(IndicatorSlots().empty());
    }

}  // namespace BECore::Mahjong::Tests
