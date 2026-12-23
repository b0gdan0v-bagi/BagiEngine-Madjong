#include <BECore/UI/UIVars.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/TileHover.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/UiStyleTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// Computer steps played before the draws, so that the piles and the melds of every seat hold tiles.
        constexpr int kStepsIntoTheHand = 40;

        Rect ViewRect() {
            return Rect(0.0f, 0.0f, kViewWidth, kViewHeight);
        }

        /// The last named slot of the layout that holds the point, which lies over the others there; null when none does.
        const TileSlot* TopSlotAt(const TableLayout& layout, float x, float y) {
            for (auto it = layout.slots.rbegin(); it != layout.slots.rend(); ++it) {
                if (it->role != SlotRole::WallStack && x >= it->rect.x && x < it->rect.x + it->rect.w && y >= it->rect.y && y < it->rect.y + it->rect.h) {
                    return &*it;
                }
            }
            return nullptr;
        }

    }  // namespace

    class MahjongTableHoverTest : public MahjongTableTestBase {
    protected:
        /// A match of computers played `kStepsIntoTheHand` steps in: nobody is the person, so every hand is face down.
        void StartSpectating() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            for (int step = 0; step < kStepsIntoTheHand && _game->GetSession().GetPhase() == SessionPhase::Playing; ++step) {
                ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
            }
            Draw();
        }

        /// The slot as the last layout has it (a copy: the next draw replaces the layout); a failure and an empty slot when there is none.
        TileSlot SlotWhere(SlotRole role, Seat seat, int index, int part = 0) const {
            if (const TileSlot* slot = SlotOf(role, seat, index, part)) {
                return *slot;
            }
            ADD_FAILURE() << "no slot of role " << static_cast<int>(role) << " seat " << seat << " index " << index << " part " << part;
            return TileSlot{};
        }

        /// The pointer moves to the middle of a rectangle through the engine's input path, and the table is drawn.
        void PointAt(const Rect& rect) {
            HoverAt(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f);
            Draw();
        }

        /// The name as the player sees it: the text of the label of the plate when the plate is on screen, else empty. The variable has to agree.
        String PlateText() const {
            const bool shown = OnScreen("TileHover", "TileHoverPlate");
            const String variable = Var("tileHoverText");
            EXPECT_EQ(shown, !variable.empty()) << "the plate is shown exactly while there is a name";
            const UIElement* element = Element("TileHover", "TileHoverLabel");
            const auto* label = element != nullptr ? element->GetComponent<UITextComponent>() : nullptr;
            EXPECT_NE(label, nullptr);
            if (!shown || label == nullptr) {
                return {};
            }
            EXPECT_EQ(String(label->GetDisplayText().data(), label->GetDisplayText().size()), variable);
            return variable;
        }

        /// The name of a tile in the current language, as the plate words it.
        static String NameOf(Tile tile) {
            const String name = TileName(CoreManager::GetUIStrings(), tile);
            return String(name.data(), name.size());
        }

        static String NameOf(const char* tile) {
            return NameOf(T(tile));
        }

        /// The plate as the last draw laid it out, in view units.
        Rect PlateRect() const {
            const UIElement* plate = Element("TileHover", "TileHoverPlate");
            return plate != nullptr ? plate->rect : Rect{};
        }

        /// Moves the person's hand to the end: the hand is over, the score table (a modal canvas) is up, and the plate of the table would be hidden by it.
        void PlayTheHandOut() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->GetSession().RunComputers();
            ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
            Draw();
        }
    };

    // ----- which tile -----

    // ----- no name over a back, off the tiles -----

    TEST_F(MahjongTableHoverTest, ASetWithARedFiveDrawsItsFaceAndNamesIt) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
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
        Lay(model);
        Draw();

        const TileSlot slot = SlotWhere(SlotRole::MeldTile, kSeat2, 0, 2);
        const Vector<DrawCall> calls = TileCalls();
        const auto drawn = eastl::find_if(calls.begin(), calls.end(), [&slot](const DrawCall& call) { return SameBox(call.rect, slot.rect); });
        ASSERT_NE(drawn, calls.end());
        EXPECT_TRUE(SameSource(*drawn, SourceRect(T("0p"))));
        PointAt(slot.rect);
        EXPECT_EQ(PlateText(), NameOf("0p"));
    }

    TEST_F(MahjongTableHoverTest, AnOpponentsConcealedTileShowsNothing) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
        for (Seat seat = kSeat1; seat < kSeatCount; ++seat) {
            for (const TileSlot& slot : Vector<TileSlot>(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end())) {
                if (slot.role != SlotRole::HandTile || slot.seat != seat) {
                    continue;
                }
                PointAt(slot.rect);
                EXPECT_EQ(PlateText(), "") << "seat " << seat << " tile " << slot.index;
            }
        }
    }

    TEST_F(MahjongTableHoverTest, AtTheEndOfTheHandAllFourHandsShowTheirNamesOnceTheScoreTableIsOutOfTheWay) {
        ASSERT_NO_FATAL_FAILURE(PlayTheHandOut());
        const int seat1Tile = 0;
        ASSERT_FALSE(Hand().GetHand(kSeat1).concealed.empty());
        const TileSlot slot = SlotWhere(SlotRole::HandTile, kSeat1, seat1Tile);

        // The score table is a modal canvas: it takes every motion, so over the tiles nothing reaches the table (the hold that
        // keeps it back for a moment after a lost claim is the one time the names are seen)
        PointAt(slot.rect);
        EXPECT_EQ(PlateText(), "");

        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        UICanvasComponent::SetVisibleByName(*scene, "HandOver"_intern, false);
        UICanvasComponent::SetVisibleByName(*scene, "HandOverAction"_intern, false);
        for (Seat seat = kSeat0; seat < kSeatCount; ++seat) {
            const TileSlot tile = SlotWhere(SlotRole::HandTile, seat, seat1Tile);
            PointAt(tile.rect);
            EXPECT_EQ(PlateText(), NameOf(Hand().GetHand(seat).concealed[seat1Tile])) << "seat " << seat;
        }
    }

    // ----- what else takes the pointer -----

    TEST_F(MahjongTableHoverTest, ThePointerThatMovesOntoAButtonOfTheActionsCanvasTakesTheNameAway) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kPersonAtSeat1, ClaimWindowModel()));
        ASSERT_EQ(_game->GetSession().Actor(), kSeat1);
        const TileSlot tile = SlotWhere(SlotRole::HandTile, kSeat1, 0);
        PointAt(tile.rect);
        ASSERT_EQ(PlateText(), NameOf(Hand().GetHand(kSeat1).concealed[0]));

        const UIElement* pass = Element("Actions", "Pass");
        ASSERT_NE(pass, nullptr);
        ASSERT_TRUE(OnScreen("Actions", "Pass"));
        PointAt(pass->rect);
        EXPECT_EQ(PlateText(), "");

        PointAt(tile.rect);
        EXPECT_EQ(PlateText(), NameOf(Hand().GetHand(kSeat1).concealed[0])) << "back on the tile";
    }

    // ----- the plate -----

    TEST_F(MahjongTableHoverTest, ThePlateLiesInsideTheViewAndDoesNotCoverTheTileItNames) {
        ASSERT_NO_FATAL_FAILURE(StartSpectating());
        int checked = 0;
        const Vector<TileSlot> slots(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end());
        for (const TileSlot& slot : slots) {
            if (slot.role == SlotRole::HandTile || slot.role == SlotRole::WallStack) {
                continue;
            }
            const float x = slot.rect.x + slot.rect.w * 0.5f;
            const float y = slot.rect.y + slot.rect.h * 0.5f;
            const TileSlot* top = TopSlotAt(_table->GetLayout(), x, y);
            ASSERT_NE(top, nullptr);
            if (top->role == SlotRole::HandTile) {
                continue;  // covered by a back
            }
            const TileSlot named = *top;
            PointAt(slot.rect);
            ASSERT_NE(PlateText(), "") << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
            const Rect plate = PlateRect();
            EXPECT_GE(plate.x, 0.0f);
            EXPECT_GE(plate.y, 0.0f);
            EXPECT_LE(plate.x + plate.w, kViewWidth);
            EXPECT_LE(plate.y + plate.h, kViewHeight);
            EXPECT_TRUE(Apart(plate, named.rect)) << "role " << static_cast<int>(slot.role) << " seat " << slot.seat << " index " << slot.index;
            ++checked;
        }
        EXPECT_GT(checked, 0);
    }

    TEST_F(MahjongTableHoverTest, ThePlateOfTheFirstAndTheLastTileOfTheViewersHandStaysInsideTheView) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
        const int last = static_cast<int>(Hand().GetHand(kSeat0).concealed.size()) - 1;
        for (const int index : {0, last}) {
            const TileSlot tile = SlotWhere(SlotRole::HandTile, kSeat0, index);
            PointAt(tile.rect);
            ASSERT_NE(PlateText(), "") << index;
            const Rect plate = PlateRect();
            EXPECT_TRUE(Apart(plate, tile.rect)) << index;
            EXPECT_GE(plate.x, 0.0f) << index;
            EXPECT_LE(plate.x + plate.w, kViewWidth) << index;
            EXPECT_LE(plate.y + plate.h, kViewHeight) << index;
            EXPECT_LT(plate.y, tile.rect.y) << "the hand lies at the foot of the view: the plate goes above it";
        }
    }

    TEST_F(MahjongTableHoverTest, TheLongestNameOfEachLanguageFitsThePlate) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Vector<String> candidates;
            for (uint8_t id = 0; id < kTileIdCount; ++id) {
                candidates.push_back(TileName(CoreManager::GetUIStrings(), Tile{id}));
            }
            for (const Tile red : {Tile::RedFive(TileSuit::Dots), Tile::RedFive(TileSuit::Bamboo), Tile::RedFive(TileSuit::Characters)}) {
                candidates.push_back(TileName(CoreManager::GetUIStrings(), red));
            }
            const String longest = LongestText(candidates);
            ASSERT_FALSE(longest.empty());
            CoreManager::GetUIVars().Set("tileHoverText"_intern, StringView(longest));
            UICanvasComponent::SetElementVisibleByName(*scene, "TileHoverPlate"_intern, true);

            ExpectWordsFit("TileHover", kViewWidth, kViewHeight, 0.0f);
            ExpectWordsFit("TileHover", kViewWidth / 2.0f, kViewHeight / 2.0f, 0.0f);
            const UIElement* element = Element("TileHover", "TileHoverLabel");
            ASSERT_NE(element, nullptr);
            const auto* label = element->GetComponent<UITextComponent>();
            ASSERT_NE(label, nullptr);
            EXPECT_EQ(String(label->GetDisplayText().data(), label->GetDisplayText().size()), String(longest.data(), longest.size()));
            UICanvasComponent::SetElementVisibleByName(*scene, "TileHoverPlate"_intern, false);
        });
    }

    // ----- hover changes nothing -----

    TEST_F(MahjongTableHoverTest, AFrameWithThePointerAtRestOrOffTheTableSetsNoVariable) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
        PointAt(SlotWhere(SlotRole::HandTile, kSeat0, 0).rect);
        ASSERT_NE(PlateText(), "");

        uint64_t version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << "a pointer at rest on a tile";

        PointAt(Rect(5.0f, 5.0f, 2.0f, 2.0f));
        version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << "a pointer off the tiles";
    }

    TEST_F(MahjongTableHoverTest, HoveringChangesNothingInTheGame) {
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"))));
        IControllableApp* control = _game->AsControllable();
        ASSERT_NE(control, nullptr);
        const uint64_t version = _game->GetSession().Version();
        const String snapshot = Snapshot(Hand());
        const ControlReply before = StateOf(*control);
        ASSERT_TRUE(before.View().IsObject());

        const Vector<TileSlot> slots(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end());
        for (const TileSlot& slot : slots) {
            PointAt(slot.rect);
        }
        Draw();

        EXPECT_EQ(_game->GetSession().Version(), version);
        EXPECT_EQ(Snapshot(Hand()), snapshot);
        const ControlReply after = StateOf(*control);
        ASSERT_TRUE(after.View().IsObject());
        EXPECT_EQ(before.Text(), after.Text());
    }

}  // namespace BECore::Mahjong::Tests
