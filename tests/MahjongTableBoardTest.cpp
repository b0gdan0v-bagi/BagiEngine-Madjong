#include <BECore/Scene/Components/QuadRendererComponent.h>
#include <BECore/Scene/Components/SpriteRendererComponent.h>
#include <BECore/Scene/NodeBox.h>
#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/TileFlights.h>
#include <cmath>
#include <tests/TableShapeTestSupport.h>

/// The table's tiles on the item board, behind the switch, on the shipped scene.
namespace BECore::Mahjong::Tests {

    namespace {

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

        Vec2 CentreOf(const Rect& rect) {
            return {rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f};
        }

        class MahjongTableBoardTest : public MahjongTableShapeTestBase {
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

            /// The key of the item on the viewer's hand slot `index` as the board has it now; 0, and a failure, when there is none
            uint32_t KeyAt(int index) const {
                uint32_t key = 0;
                const PoolString hand = TableBoardZones::Side(0).hand;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
                    if (item.zone == hand && item.index == index) {
                        key = item.key;
                    }
                });
                EXPECT_NE(key, 0u) << "no item at hand slot " << index;
                return key;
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

            /// Flights on and the viewer about to draw the 8s: seat 3 holds its drawn Wd; the board shows the hand already
            void StartBeforeTheDraw() {
                UseFlights();
                HandModel model = MakeModel(SpecOf(kPlainHand, "9p Gd Rd Wd 8s"));
                ASSERT_TRUE(Lap(model, "9p Gd Rd"));
                ASSERT_NO_FATAL_FAILURE(StartWith(DesignWindowOf(TableShape::Landscape), kDefaultSeatSetup, model));
                Frame();
                Frame();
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

            void ExpectCentre(uint32_t key, const Vec2& expected) const {
                const Vec2 centre = CentreOf(ItemRect(key));
                EXPECT_NEAR(centre.x, expected.x, kPixel);
                EXPECT_NEAR(centre.y, expected.y, kPixel);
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

            /// Every hand slot of the viewer holds the item of its tile, and shows the tile there (`raised`: of that index, above it)
            void ExpectItemsOnTheSlots(const char* what, Optional<int> raised = std::nullopt) const {
                const int count = static_cast<int>(Concealed().size());
                EXPECT_EQ(TileBoard()->GetItemCount(), static_cast<size_t>(count)) << what;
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
            Frame();
            phone = phone || _table->GetLayout().profile.phone;
            ExpectItemsOnTheSlots(window.label.c_str());
        }
        EXPECT_TRUE(phone) << "no window of the list took the phone profile";
    }

    TEST_F(MahjongTableBoardTest, TheBoardShowsTheFacesAndTheTableDrawsNoneOfTheHand) {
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

    TEST_F(MahjongTableBoardTest, ASelectedTileRisesAsOnTheTable) {
        const Vector<MatrixWindow> windows{DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Wide), DesignWindowOf(TableShape::Narrow),
                                           PhoneWindows().front()};
        for (const MatrixWindow& window : windows) {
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

    TEST_F(MahjongTableBoardTest, TheDrawnTileAndTheWindTilesAreMarked) {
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

    TEST_F(MahjongTableBoardTest, TheTilesAnOfferedChowTakesAreFramed) {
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

    TEST_F(MahjongTableBoardTest, WhileDeclaringTheTilesThatCannotAreVeiledAndOfADeclaredHandTheKeepingOnesHaveABar) {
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

    TEST_F(MahjongTableBoardTest, UnderTheCoverEveryTileOfTheBoardIsABackOfTheTheme) {
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
        Lay(MakeModel(SpecOf(kPlainHand, "5p")));
        Draw();
        ASSERT_TRUE(_game->GetSession().HandoffPending());
        Frame();

        const int count = static_cast<int>(Concealed().size());
        ASSERT_GT(count, 0);
        EXPECT_EQ(TileBoard()->GetItemCount(), static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) {
            const Optional<ShownItem> item = ItemOf(KeyAt(i));
            ASSERT_TRUE(item.has_value()) << i;
            EXPECT_EQ(item->face, "Back_navy"_intern);
            EXPECT_TRUE(item->states.empty()) << "a mark would say something about the tile";
        }
        EXPECT_TRUE(_game->SetTheme("classic"_intern));
    }

    TEST_F(MahjongTableBoardTest, SwitchedOffTheBoardIsEmptiedAndTheTableDrawsTheHandAgain) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();
        ASSERT_GT(TileBoard()->GetItemCount(), 0u);

        _table->UseBoardHand(false);
        Frame();

        EXPECT_EQ(TileBoard()->GetItemCount(), 0u);
        ExpectTableDrawn(false, _table->GetLayout().viewer);
    }

    TEST_F(MahjongTableBoardTest, ThePrefabPaintsItsMarksAndShadowAsTheTableDoes) {
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();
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
        EXPECT_EQ(_table->FlightCount(), 1u) << "the discard of seat 3 alone";
        EXPECT_TRUE(_table->FliesTo(SlotRole::HandTile, kSeat0, index));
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

    TEST_F(MahjongTableBoardTest, AWinningDiscardFliesByTheBoardFromThePile) {
        UseFlights();
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat0] = "4p 6p 1s 2s 3s 4m 5m 6m 7s 8s 9s Rd Rd";
        spec.live = "Gd 5p";
        HandModel model = MakeModel(spec);
        ASSERT_TRUE(Lap(model, "Gd", {kSeat0}));
        ASSERT_TRUE(model.Discard(kSeat1, T("5p")).has_value());
        ASSERT_EQ(model.GetPhase(), Phase::Claim);
        ASSERT_NO_FATAL_FAILURE(StartWith(DesignWindowOf(TableShape::Landscape), kDefaultSeatSetup, model));
        Frame();
        Frame();
        const TileSlot* pile = nullptr;
        for (const TileSlot& slot : _table->GetLayout().slots) {
            if (slot.role == SlotRole::DiscardTile && slot.seat == kSeat1) {
                pile = &slot;
            }
        }
        ASSERT_NE(pile, nullptr);
        const TileSlot left = *pile;
        ASSERT_NE(left.rotation, 0.0f) << "the pile of a side seat is turned";

        Play([](HandModel& hand) { ASSERT_TRUE(hand.Claim(kSeat0, ClaimKind::Mahjong).has_value()); });

        ASSERT_EQ(Hand().GetPhase(), Phase::Finished);
        const uint32_t key = KeyAt(IndexOf(kSeat0, T("5p")));
        ASSERT_TRUE(TileBoard()->IsMoving(key));
        ExpectCentre(key, CentreOf(left.rect));
        const SceneNode* node = TileBoard()->FindItemNode(key);
        ASSERT_NE(node, nullptr);
        EXPECT_NEAR(std::remainder(node->FindTransform()->GetRotationDegrees() - left.rotation, 360.0f), 0.0f, kPixel);
        Draw();
        EXPECT_EQ(_table->FlightCount(), 0u);

        AdvanceTime(kTileFlightSeconds);
        EXPECT_FALSE(TileBoard()->IsMoving(key));
        EXPECT_NEAR(node->FindTransform()->GetRotationDegrees(), 0.0f, kPixel);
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
        Frame();

        ASSERT_EQ(_table->GetLayout().shape, TableShape::Portrait);
        EXPECT_FALSE(TileBoard()->IsMoving(key));
        ExpectItemsOnTheSlots("turned under the pause");
    }

    TEST_F(MahjongTableBoardTest, ADiscardedTileLeavesTheBoardAtOnceAndTheRowClosesUpByAMove) {
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(StartIn(DesignWindowOf(TableShape::Landscape)));
        Frame();
        Frame();
        const int index = IndexOf(kSeat0, T("4s"));
        const uint32_t gone = KeyAt(index);
        const uint32_t next = KeyAt(index + 1);
        const Rect was = ItemRect(next);

        ClickHandTile(index);
        ASSERT_EQ(Concealed().size(), 13u);
        UpdateScene();

        EXPECT_EQ(TileBoard()->FindItemNode(gone), nullptr) << "the table flies this tile to the pile: the board shows none";
        ASSERT_TRUE(TileBoard()->IsMoving(next));
        EXPECT_TRUE(SameRect(ItemRect(next), was, kPixel));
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
        Draw();
        ExpectItemsOnTheSlots("no flights");
    }

}  // namespace BECore::Mahjong::Tests
