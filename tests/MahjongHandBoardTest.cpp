#include <BECore/Scene/Components/QuadRendererComponent.h>
#include <BECore/Scene/Components/SpriteRendererComponent.h>
#include <BECore/Scene/NodeBox.h>
#include <Mahjong/Table/HandBoardView.h>
#include <tests/TableShapeTestSupport.h>

/// The viewer's hand on the item board, behind the switch, on the shipped scene.
namespace BECore::Mahjong::Tests {

    namespace {

        /// What the test reads of one item of the board
        struct ShownItem {
            PoolString zone;
            PoolString face;
            Vector<PoolString> states;
        };

        class MahjongHandBoardTest : public MahjongTableShapeTestBase {
        protected:
            void SetUp() override {
                MahjongTableShapeTestBase::SetUp();
                if (!HasFatalFailure()) {
                    UseBoardHand();
                }
            }

            /// The board takes the hand of the last draw at the update, and the frame is drawn with it
            void Frame() {
                UpdateScene();
                Draw();
            }

            const Vector<Tile>& Concealed() const {
                return Hand().GetHand(_table->GetLayout().viewer).concealed;
            }

            uint32_t KeyAt(int index, bool faceUp = true) const {
                const Vector<Tile>& concealed = Concealed();
                return HandTileKey({concealed.data(), concealed.size()}, index, faceUp);
            }

            /// The rectangle of the root of the item of `key` in the units of the scene; empty, and a failure, when there is none
            Rect ItemRect(uint32_t key) const {
                const SceneNode* node = HandBoard()->FindItemNode(key);
                if (node == nullptr) {
                    ADD_FAILURE() << "no item " << key;
                    return {};
                }
                return ReadNodeBox(*node->FindTransform(), node->FindRect()).rect;
            }

            Optional<ShownItem> ItemOf(uint32_t key) const {
                Optional<ShownItem> found;
                HandBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    if (item.key == key) {
                        found = ShownItem{item.zone, item.face, Vector<PoolString>(item.viewStates.begin(), item.viewStates.end())};
                    }
                });
                return found;
            }

            /// The child `name` of the item of `key`; null when there is none
            SceneNode* ChildOf(uint32_t key, PoolString name) const {
                const SceneNode* node = HandBoard()->FindItemNode(key);
                if (node != nullptr) {
                    for (const auto& child : node->GetChildren()) {
                        if (child->GetName() == name) {
                            return child.Get();
                        }
                    }
                }
                return nullptr;
            }

            bool Shows(int index, const char* mark) const {
                const SceneNode* node = ChildOf(KeyAt(index), PoolString::Intern(mark));
                EXPECT_NE(node, nullptr) << mark;
                return node != nullptr && node->IsVisible();
            }

            /// Every hand slot of the viewer holds the item of its tile, where the layout has the slot (`raised`: of that index, above it)
            void ExpectItemsOnTheSlots(const char* what, Optional<int> raised = std::nullopt) const {
                const int count = static_cast<int>(Concealed().size());
                EXPECT_EQ(HandBoard()->GetItemCount(), static_cast<size_t>(count)) << what;
                for (int i = 0; i < count; ++i) {
                    const TileSlot* slot = HandSlot(i);
                    ASSERT_NE(slot, nullptr) << what << " " << i;
                    const Rect expected = raised == i ? RaisedRect(slot->rect) : slot->rect;
                    EXPECT_TRUE(SameRect(ItemRect(KeyAt(i)), expected, kPixel)) << what << " tile " << i;
                }
            }
        };

    }  // namespace

    TEST_F(MahjongHandBoardTest, TheItemsStandOnTheHandSlotsOfEveryShapeAndOfThePhoneProfile) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        bool phone = false;
        for (const MatrixWindow& window : windows) {
            ASSERT_NO_FATAL_FAILURE(StartIn(window));
            Frame();
            phone = phone || _table->GetLayout().profile.phone;
            ExpectItemsOnTheSlots(window.label.c_str());
        }
        EXPECT_TRUE(phone) << "no window of the list took the phone profile";
    }

    TEST_F(MahjongHandBoardTest, TheBoardShowsTheFacesAndTheTableDrawsNoneOfTheHand) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();

        const int count = static_cast<int>(Concealed().size());
        for (int i = 0; i < count; ++i) {
            const SceneNode* face = ChildOf(KeyAt(i), "Face"_intern);
            ASSERT_NE(face, nullptr);
            EXPECT_EQ(Require(face->GetComponent<SpriteRendererComponent>())._spriteId, PoolString::Intern(SpriteName(Concealed()[static_cast<size_t>(i)])));
        }
        const Seat viewer = _table->GetLayout().viewer;
        size_t ofTheHand = 0;
        for (const TileSlot& slot : _table->GetLayout().slots) {
            ofTheHand += slot.role == SlotRole::HandTile && slot.seat == viewer ? 1 : 0;
        }
        const Vector<DrawCall> calls = TileCalls();
        EXPECT_EQ(calls.size(), _table->GetLayout().slots.size() - ofTheHand);
        for (const DrawCall& call : calls) {
            for (int i = 0; i < count; ++i) {
                EXPECT_FALSE(SameRect(call.rect, HandSlot(i)->rect)) << "the table drew hand tile " << i;
            }
        }
    }

    TEST_F(MahjongHandBoardTest, ASelectedTileRisesAsOnTheTable) {
        for (const MatrixWindow& window : {DesignWindowOf(TableShape::Landscape), PhoneWindows().front()}) {
            ASSERT_NO_FATAL_FAILURE(StartIn(window));
            Frame();
            const Pair<float, float> point = HandTilePoint(window, 3);
            Tap(point.first, point.second);
            Draw();
            Frame();
            ASSERT_EQ(_table->SelectedHandIndex(), 3) << window.label.c_str();
            ExpectItemsOnTheSlots(window.label.c_str(), 3);
        }
    }

    TEST_F(MahjongHandBoardTest, TheDrawnTileAndTheWindTilesAreMarked) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();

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

    TEST_F(MahjongHandBoardTest, TheTilesAnOfferedChowTakesAreFramed) {
        ASSERT_NO_FATAL_FAILURE(Start(kPersonAtSeat1));
        Lay(ClaimWindowModel("4p 6p 2s 5s 8s 2m 5m 8m Ww Nw Ew Gd Rd"));
        Draw();
        Frame();  // the buttons are made by the first draw, the board reads them at the next update

        const Seat viewer = _table->GetLayout().viewer;
        ASSERT_EQ(viewer, kSeat1);
        const int four = IndexOf(viewer, T("4p"));
        const int six = IndexOf(viewer, T("6p"));
        for (int i = 0; i < static_cast<int>(Concealed().size()); ++i) {
            EXPECT_EQ(Shows(i, "Chow"), i == four || i == six) << i;
        }
    }

    TEST_F(MahjongHandBoardTest, WhileDeclaringTheTilesThatCannotAreVeiledAndOfADeclaredHandTheKeepingOnesHaveABar) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Lay(MakeModel(SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p"), kSeat0));
        Draw();
        EmitAction("MahjongDeclare", "on");
        Draw();
        Frame();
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
        Frame();
        const int drawn = IndexOf(viewer, T("9s"));
        EXPECT_TRUE(Shows(drawn, "Keeps"));
        EXPECT_FALSE(Shows(drawn, "Veil"));
    }

    TEST_F(MahjongHandBoardTest, UnderTheCoverEveryTileOfTheBoardIsABackOfTheTheme) {
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(SpecOf(kPlainHand, "5p")));
        Draw();
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        Frame();

        const int count = static_cast<int>(Concealed().size());
        ASSERT_GT(count, 0);
        EXPECT_EQ(HandBoard()->GetItemCount(), static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) {
            const Optional<ShownItem> item = ItemOf(KeyAt(i, false));
            ASSERT_TRUE(item.has_value()) << i;
            EXPECT_EQ(item->face, "Back_navy"_intern);
            EXPECT_TRUE(item->states.empty()) << "a mark would say something about the tile";
        }
        EXPECT_TRUE(_game->SetTheme("classic"_intern));
    }

    TEST_F(MahjongHandBoardTest, SwitchedOffTheBoardIsEmptiedAndTheTableDrawsTheHandAgain) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();
        ASSERT_GT(HandBoard()->GetItemCount(), 0u);

        _table->UseBoardHand(false);
        Frame();

        EXPECT_EQ(HandBoard()->GetItemCount(), 0u);
        ExpectTableDrawn(false, _table->GetLayout().viewer);
    }

    TEST_F(MahjongHandBoardTest, ThePrefabPaintsItsMarksAndShadowAsTheTableDoes) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();
        const uint32_t key = KeyAt(0);

        const auto colorOf = [&](const char* node, const char* part = nullptr) {
            const SceneNode* found = ChildOf(key, PoolString::Intern(node));
            if (found != nullptr && part != nullptr) {
                const SceneNode* below = nullptr;
                for (const auto& child : found->GetChildren()) {
                    if (child->GetName() == PoolString::Intern(part)) {
                        below = child.Get();
                    }
                }
                found = below;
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

}  // namespace BECore::Mahjong::Tests
