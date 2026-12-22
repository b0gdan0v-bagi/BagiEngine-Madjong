#include <BECore/Audio/AudioManager.h>
#include <BECore/Input/PointerId.h>
#include <Mahjong/Table/SoundCue.h>
#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/TapSelect.h>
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
