#include <BECore/Audio/AudioManager.h>
#include <BECore/Input/PointerId.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SoundCue.h>
#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/TapSelect.h>
#include <Mahjong/Table/TileHover.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>

/// Input through the board's gestures, behind the switch of the item board, on the shipped scene.
namespace BECore::Mahjong::Tests {

    namespace {

        /// Seat 0 waits on Rd; drawing 9p it can discard 9p or Rd and still wait, no other tile.
        constexpr const char* kWaitingHand = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";

        class MahjongTableGestureTest : public MahjongTableTestBase {
        protected:
            void SetUp() override {
                MahjongTableTestBase::SetUp();
                if (!HasFatalFailure()) {
                    UseBoardHand();
                }
            }

            /// The board takes the table of the last draw at the update, and the frame is drawn with it
            void Frame() {
                UpdateScene();
                Draw();
            }

            void StartShown(const SeatSetup& seats, const HandModel& model) {
                StartWith(seats, model);
                Frame();
            }

            /// Seat 0 to discard from `hand` and the 9p it drew
            void StartDrawn(const char* hand = kPlainHand, const SeatSetup& seats = kDefaultSeatSetup) {
                StartShown(seats, MakeModel(SpecOf(hand, "9p")));
            }

            Vec2 MiddleOf(int index) const {
                const TileSlot* slot = HandSlot(index);
                if (slot == nullptr) {
                    ADD_FAILURE() << "no hand tile " << index;
                    return {};
                }
                return {slot->rect.x + slot->rect.w * 0.5f, slot->rect.y + slot->rect.h * 0.5f};
            }

            static void Down(Vec2 at, SDL_MouseID which = 0) {
                CoreManager::GetUIInput().DispatchMouseButtonDown(MouseButton(at.x, at.y, true, which));
            }

            static void Up(Vec2 at, SDL_MouseID which = 0) {
                CoreManager::GetUIInput().DispatchMouseButtonUp(MouseButton(at.x, at.y, false, which));
            }

            /// The held pointer moves
            static void Slide(Vec2 to) {
                SDL_MouseMotionEvent motion{};
                motion.type = SDL_EVENT_MOUSE_MOTION;
                motion.state = SDL_BUTTON_LMASK;
                motion.x = to.x;
                motion.y = to.y;
                CoreManager::GetUIInput().DispatchMouseMotion(motion);
            }

            /// The only discard is `tile`
            void ExpectDiscarded(const char* tile) const {
                ASSERT_EQ(Hand().Discards().size(), 1u);
                EXPECT_EQ(Hand().Discards().front().tile, T(tile));
            }

            /// The mouse (or `which`) moves to the middle of `rect`, and the frame is drawn
            void PointAt(const Rect& rect, SDL_MouseID which = 0) {
                HoverAt(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f, which);
                Draw();
            }

            Rect RectOf(SlotRole role, Seat seat, int index, int part = 0) const {
                const TileSlot* slot = SlotOf(role, seat, index, part);
                if (slot == nullptr) {
                    ADD_FAILURE() << "no slot of role " << static_cast<int>(role) << " seat " << seat << " index " << index;
                    return {};
                }
                return slot->rect;
            }

            /// The name as the player sees it: the variable, which the plate is shown for and only for
            String PlateText() const {
                const String name = Var("tileHoverText");
                EXPECT_EQ(OnScreen("TileHover", "TileHoverPlate"), !name.empty());
                return name;
            }

            static String NameOf(Tile tile) {
                return TileName(CoreManager::GetUIStrings(), tile);
            }

            /// Items that carry the mark of the hover
            size_t MarkedItems() const {
                size_t marked = 0;
                TileBoard()->VisitShownItems([&](const BoardItemShown& item) { marked += eastl::count(item.marks.begin(), item.marks.end(), kHoverState); });
                return marked;
            }

            /// Cues of `cue` asked for since `since` requests
            static size_t PlaysSince(SoundCue cue, uint64_t since) {
                Vector<AudioPlayRecord> recent;
                CoreManager::GetAudio().GetRecentPlays(recent);
                return static_cast<size_t>(eastl::count_if(recent.begin(), recent.end(), [&](const AudioPlayRecord& record) { return record.index > since && record.clip == ClipPath(cue); }));
            }
        };

        TEST_F(MahjongTableGestureTest, AClickDiscardsTheTileAtTheReleaseNotAtThePress) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Vec2 at = MiddleOf(IndexOf(kSeat0, T("9p")));
            const uint64_t version = _game->GetSession().Version();

            Down(at);
            EXPECT_EQ(_game->GetSession().Version(), version) << "the press alone does nothing";
            Up(at);

            ExpectDiscarded("9p");
        }

        TEST_F(MahjongTableGestureTest, EveryTileOfTheHandIsClickableAtItsOwnPlace) {
            for (const char* tile : {"1p", "7p", "4s", "Rd", "9p"}) {
                ASSERT_NO_FATAL_FAILURE(StartDrawn());
                EXPECT_FALSE(ClickHandTile(IndexOf(kSeat0, T(tile)))) << "no canvas takes the click";
                ExpectDiscarded(tile);
            }
        }

        TEST_F(MahjongTableGestureTest, ATapSelectsASecondOneDiscardsAndAPressElsewhereClears) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const int first = IndexOf(kSeat0, T("1p"));
            const int second = IndexOf(kSeat0, T("Rd"));

            TapHandTile(first);
            Draw();
            EXPECT_TRUE(_table->TapToSelect()) << "the watcher saw the touch";
            EXPECT_EQ(_table->SelectedHandIndex(), first);
            TapHandTile(second);
            Draw();
            EXPECT_EQ(_table->SelectedHandIndex(), second);

            Tap(5.0f, 5.0f);  // empty felt
            Draw();
            EXPECT_FALSE(_table->SelectedHandIndex().has_value());

            TapHandTile(second);
            Draw();
            EXPECT_TRUE(Hand().Discards().empty()) << "after the clear the next tap selects again";
            TapHandTile(second);
            ExpectDiscarded("Rd");
        }

        TEST_F(MahjongTableGestureTest, TheMarginUnderTheHandBelongsToTheNearestTile) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const int count = static_cast<int>(Hand().GetHand(kSeat0).concealed.size());
            for (const int index : {0, 3, count - 1}) {
                const TileSlot* slot = HandSlot(index);
                ASSERT_NE(slot, nullptr);

                Tap(slot->rect.x + slot->rect.w * 0.5f, slot->rect.y + slot->rect.h + 2.0f);
                Draw();

                EXPECT_EQ(_table->SelectedHandIndex(), index);
            }
            EXPECT_TRUE(Hand().Discards().empty());
        }

        TEST_F(MahjongTableGestureTest, AReleaseOffTheStripDoesNothingAndOneOnItTakesThePressedTile) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Vec2 pressed = MiddleOf(IndexOf(kSeat0, T("1p")));
            const Vec2 above{pressed.x, pressed.y - 200.0f};
            const uint64_t version = _game->GetSession().Version();

            Down(pressed);
            Slide(above);
            Up(above);
            EXPECT_EQ(_game->GetSession().Version(), version);

            Down(pressed);
            Slide(MiddleOf(IndexOf(kSeat0, T("Rd"))));
            Up(MiddleOf(IndexOf(kSeat0, T("Rd"))));
            ExpectDiscarded("1p");
        }

        TEST_F(MahjongTableGestureTest, TheRightButtonDoesNothing) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Vec2 at = MiddleOf(0);
            const uint64_t version = _game->GetSession().Version();

            SDL_MouseButtonEvent press = MouseButton(at.x, at.y, true);
            press.button = SDL_BUTTON_RIGHT;
            CoreManager::GetUIInput().DispatchMouseButtonDown(press);
            SDL_MouseButtonEvent release = MouseButton(at.x, at.y, false);
            release.button = SDL_BUTTON_RIGHT;
            CoreManager::GetUIInput().DispatchMouseButtonUp(release);

            EXPECT_EQ(_game->GetSession().Version(), version);
            EXPECT_FALSE(_table->SelectedHandIndex().has_value());
        }

        TEST_F(MahjongTableGestureTest, AModalScreenTakesThePressAndAPauseBetweenPressAndReleaseDropsIt) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Vec2 at = MiddleOf(0);
            const uint64_t version = _game->GetSession().Version();

            _game->OpenOptions();
            Frame();
            SettleTransitions();
            EXPECT_TRUE(Click(at.x, at.y)) << "the screen above takes it";
            EXPECT_EQ(_game->GetSession().Version(), version);

            _game->CloseOptions();
            Frame();
            SettleTransitions();
            Down(at);
            _game->OpenOptions();
            Up(at);
            EXPECT_EQ(_game->GetSession().Version(), version);
        }

        TEST_F(MahjongTableGestureTest, NothingIsTakenWhileAComputerHasToAct) {
            ASSERT_NO_FATAL_FAILURE(StartShown(kDefaultSeatSetup, MakeModel(SpecOf(kPlainHand, "9p"), kSeat1)));
            const uint64_t version = _game->GetSession().Version();

            ClickHandTile(0);

            EXPECT_EQ(_game->GetSession().Version(), version);
        }

        TEST_F(MahjongTableGestureTest, UnderTheHotSeatCoverNothingIsTaken) {
            ASSERT_NO_FATAL_FAILURE(StartShown(kTwoPeople, MakeModel(SpecOf(kPlainHand, "9p"))));
            _game->GetSession().Reveal();
            Frame();
            ClickHandTile(IndexOf(kSeat0, T("9p")));  // the discard hands the table to the next person
            Frame();
            ASSERT_TRUE(_game->GetSession().HandoffPending());
            const uint64_t version = _game->GetSession().Version();

            Click(MiddleOf(0).x, MiddleOf(0).y);
            EmitAction("MahjongTapHand");

            EXPECT_EQ(_game->GetSession().Version(), version);
        }

        TEST_F(MahjongTableGestureTest, WhileDeclaringOnlyATileThatDeclaresIsDiscarded) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn(kWaitingHand));
            EmitAction("MahjongDeclare", "on");
            Frame();
            const uint64_t version = _game->GetSession().Version();

            ClickHandTile(IndexOf(kSeat0, T("Ew")));
            EXPECT_EQ(_game->GetSession().Version(), version);
            EXPECT_TRUE(_table->DeclareNext());

            ClickHandTile(IndexOf(kSeat0, T("Rd")));
            ExpectDiscarded("Rd");
            EXPECT_TRUE(Hand().GetHand(kSeat0).callingDeclared);
        }

        TEST_F(MahjongTableGestureTest, AClaimWindowHasNoTileToDiscardOrRaise) {
            ASSERT_NO_FATAL_FAILURE(StartShown(kPersonAtSeat1, ClaimWindowModel()));
            const uint64_t version = _game->GetSession().Version();

            ClickHandTile(0);
            TapHandTile(0);
            Draw();

            EXPECT_EQ(_game->GetSession().Version(), version);
            EXPECT_FALSE(_table->SelectedHandIndex().has_value());
        }

        TEST_F(MahjongTableGestureTest, TheActionIsAnsweredOnceAndOnlyOnTheTableThePressWasMadeOn) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Vec2 at = MiddleOf(IndexOf(kSeat0, T("9p")));
            const uint64_t version = _game->GetSession().Version();

            EmitAction("MahjongTapHand");
            EXPECT_EQ(_game->GetSession().Version(), version) << "with no press";

            Down(at);
            _game->GetSession().MarkChanged();
            const uint64_t moved = _game->GetSession().Version();
            Up(at);
            EXPECT_EQ(_game->GetSession().Version(), moved) << "the table moved between the press and the release";

            Frame();
            Tap(at.x, at.y);
            Draw();
            ASSERT_TRUE(_table->SelectedHandIndex().has_value());
            EmitAction("MahjongTapHand");
            EXPECT_EQ(_game->GetSession().Version(), moved) << "the press was used: the selected tile stays";
        }

        TEST_F(MahjongTableGestureTest, ASecondFingerWhileOnePressesChangesNothing) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const int first = IndexOf(kSeat0, T("1p"));
            const Vec2 other = MiddleOf(IndexOf(kSeat0, T("Rd")));

            Down(MiddleOf(first), kFingerPointerBase);
            Down(other, kFingerPointerBase + 1);
            Up(other, kFingerPointerBase + 1);
            Draw();
            EXPECT_FALSE(_table->SelectedHandIndex().has_value());
            Up(MiddleOf(first), kFingerPointerBase);
            Draw();

            EXPECT_EQ(_table->SelectedHandIndex(), first);
            EXPECT_TRUE(Hand().Discards().empty());
        }

        TEST_F(MahjongTableGestureTest, ATapOnTheHandIsNoClickOfAButton) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn(kWaitingHand));
            UpdateScene();
            uint64_t since = CoreManager::GetAudio().GetRequestCount();

            ClickHandTile(IndexOf(kSeat0, T("9p")));
            UpdateScene();
            ExpectDiscarded("9p");
            EXPECT_EQ(PlaysSince(SoundCue::Click, since), 0u);

            since = CoreManager::GetAudio().GetRequestCount();
            EmitAction("MahjongDeclare", "on");
            UpdateScene();
            EXPECT_EQ(PlaysSince(SoundCue::Click, since), 1u) << "a button's action clicks";
        }

        TEST_F(MahjongTableGestureTest, WithoutTheSwitchTheBoardTakesNoPress) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            _table->UseBoardHand(false);
            Frame();
            const Vec2 at = MiddleOf(IndexOf(kSeat0, T("9p")));

            Down(at);

            EXPECT_EQ(CoreManager::GetUIInput().LastPressTaker(), static_cast<const IUIInputHandler*>(_table));
            ExpectDiscarded("9p");
            Up(at);
        }

        // ----- the name on hover -----

        TEST_F(MahjongTableGestureTest, ATileOfTheViewersHandIsMarkedAndNamedInEitherLanguage) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Rect tile = RectOf(SlotRole::HandTile, kSeat0, IndexOf(kSeat0, T("9p")));

            PointAt(tile);
            EXPECT_EQ(PlateText(), "9 Dots");
            EXPECT_EQ(MarkedItems(), 1u);

            ASSERT_TRUE(CoreManager::GetUIStrings().SetLanguage("ru"_intern));
            Draw();
            EXPECT_EQ(PlateText(), NameOf(T("9p")));
            EXPECT_NE(PlateText(), "9 Dots");
        }

        TEST_F(MahjongTableGestureTest, ADiscardAnOpenSetAndABonusTileAreNamed) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            ASSERT_TRUE(_game->GetSession().PerformPerson(HandAction::MakeDiscard(T("9p"), false)).has_value());
            Draw();
            Frame();
            PointAt(RectOf(SlotRole::DiscardTile, kSeat0, 0));
            EXPECT_EQ(PlateText(), "9 Dots");

            Lay(UpgradeModel());
            Draw();
            Frame();
            for (int part = 0; part < 3; ++part) {
                PointAt(RectOf(SlotRole::MeldTile, kSeat1, 0, part));
                EXPECT_EQ(PlateText(), "5 Dots") << "part " << part;
            }

            Lay(MakeModel(SpecOf("F1 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd", "9p"), kSeat0, Wind::East, true));
            Draw();
            Frame();
            ASSERT_FALSE(Hand().GetHand(kSeat0).bonus.empty());
            PointAt(RectOf(SlotRole::BonusTile, kSeat0, 0));
            EXPECT_EQ(PlateText(), NameOf(Hand().GetHand(kSeat0).bonus[0]));
        }

        TEST_F(MahjongTableGestureTest, ABackAWallStackAndTheFeltHaveNoName) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Rect own = RectOf(SlotRole::HandTile, kSeat0, 0);
            const Rect stack = RectOf(SlotRole::WallStack, 0, 0);
            for (const Rect& nameless : {RectOf(SlotRole::HandTile, kSeat1, 0), stack, Rect(5.0f, 5.0f, 2.0f, 2.0f), _table->GetLayout().zones.centerPanel}) {
                PointAt(own);
                ASSERT_NE(PlateText(), "");
                PointAt(nameless);
                EXPECT_EQ(PlateText(), "") << "at " << nameless.x << "," << nameless.y;
            }
        }

        TEST_F(MahjongTableGestureTest, ASpectatorReadsTheOpenHands) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            Draw();
            Frame();
            for (Seat seat = kSeat0; seat < kSeatCount; ++seat) {
                PointAt(RectOf(SlotRole::HandTile, seat, 0));
                EXPECT_EQ(PlateText(), NameOf(Hand().GetHand(seat).concealed[0])) << "seat " << seat;
            }
        }

        TEST_F(MahjongTableGestureTest, TheCoverTakesTheNameAndTheMarkAway) {
            ASSERT_NO_FATAL_FAILURE(StartShown(kTwoPeople, MakeModel(SpecOf(kPlainHand, "9p"))));
            _game->GetSession().Reveal();
            Frame();
            const int index = IndexOf(kSeat0, T("9p"));
            PointAt(RectOf(SlotRole::HandTile, kSeat0, index));
            ASSERT_EQ(PlateText(), "9 Dots");

            ClickHandTile(index);
            Draw();
            ASSERT_TRUE(_game->GetSession().HandoffPending());
            EXPECT_EQ(PlateText(), "");
            Frame();
            EXPECT_EQ(MarkedItems(), 0u);
        }

        TEST_F(MahjongTableGestureTest, APauseForgetsThePointerUntilItMovesAgain) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Rect tile = RectOf(SlotRole::HandTile, kSeat0, 0);
            PointAt(tile);
            ASSERT_NE(PlateText(), "");

            _game->OpenSetup();
            Draw();
            EXPECT_EQ(PlateText(), "");
            UpdateScene();
            EXPECT_EQ(MarkedItems(), 0u);

            _game->CloseSetup();
            Frame();
            SettleTransitions();
            EXPECT_EQ(PlateText(), "");

            PointAt(tile);
            EXPECT_NE(PlateText(), "");
        }

        TEST_F(MahjongTableGestureTest, AMotionOverAButtonTakesTheNameAway) {
            ASSERT_NO_FATAL_FAILURE(StartShown(kPersonAtSeat1, ClaimWindowModel()));
            PointAt(RectOf(SlotRole::HandTile, kSeat1, 0));
            ASSERT_NE(PlateText(), "");

            const UIElement* pass = Element("Actions", "Pass");
            ASSERT_NE(pass, nullptr);
            PointAt(pass->rect);

            EXPECT_EQ(PlateText(), "");
            EXPECT_EQ(MarkedItems(), 0u);
        }

        TEST_F(MahjongTableGestureTest, ATouchOrAPenIsNoHover) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            const Rect tile = RectOf(SlotRole::HandTile, kSeat0, 0);
            PointAt(tile, SDL_TOUCH_MOUSEID);
            EXPECT_EQ(PlateText(), "");

            for (const SDL_MouseID other : {SDL_TOUCH_MOUSEID, SDL_PEN_MOUSEID}) {
                PointAt(tile);
                ASSERT_NE(PlateText(), "");
                PointAt(tile, other);
                EXPECT_EQ(PlateText(), "") << other;
                UpdateScene();
                EXPECT_EQ(MarkedItems(), 0u) << other;
            }
        }

        TEST_F(MahjongTableGestureTest, APointerAtRestPublishesNothingNew) {
            ASSERT_NO_FATAL_FAILURE(StartDrawn());
            PointAt(RectOf(SlotRole::HandTile, kSeat0, 0));
            ASSERT_NE(PlateText(), "");
            const uint64_t version = CoreManager::GetUIVars().GetVersion();

            Frame();
            Frame();

            EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
        }

        /// The guided hand of the tutorial played with the board: its scripted tile is tapped through the gestures
        class MahjongTableGestureTutorialTest : public MahjongTutorialSceneBase {
        protected:
            void SetUp() override {
                MahjongTutorialSceneBase::SetUp();
                if (!HasFatalFailure()) {
                    UseBoardHand();
                }
            }
        };

        TEST_F(MahjongTableGestureTutorialTest, TheGuidedHandIsPlayedThrough) {
            ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());

            const Vector<String> seen = Walk();
            Frame(kFewFrames);

            EXPECT_EQ(seen, StepsOfTheGuidedHand());
            EXPECT_EQ(RecordOf("firstHand"), "Completed");
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
