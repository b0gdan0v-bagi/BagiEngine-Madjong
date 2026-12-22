#include <BECore/Clipboard/FakeClipboard.h>
#include <BECore/Input/UIInput.h>
#include <BECore/Profiler/Alloc/AllocTracker.h>
#include <BECore/Scene/Components/ParticleEmitterComponent.h>
#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Scene/SceneNode.h>
#include <BECore/Scene/Spatial/MeshRendererComponent.h>
#include <BECore/Time/FrameDemand.h>
#include <Common/AllocCheck.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongHintsComponent.h>
#include <Mahjong/Components/MahjongHomeStageComponent.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Components/MahjongOnlineComponent.h>
#include <Mahjong/Components/MahjongUploadComponent.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Save/MatchSave.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/HomeStage.h>
#include <Mahjong/Table/ReviewPage.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/TableBoardView.h>
#include <Mahjong/Table/UiPalette.h>
#include <Mahjong/UploadPrefs.h>
#include <cmath>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongHomeStageTestSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/MahjongTutorialSceneSupport.h>

#if BE_PROFILER_ALLOC

namespace BECore::Mahjong::Tests {

    namespace {

        /// Computer steps played before the draws: the pile and the melds have tiles, so their lists are not empty
        constexpr int kStepsIntoTheHand = 24;

        /// East: a discard of the drawn 9p leaves a hand that waits on the red dragon, so `Declare` is offered
        constexpr const char* kDeclaringEast = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";

        /// The zone x name rows since the last `ResetZoneStats`: where a red window allocated
        String AllocationRows() {
            const ScopedAllocCountersPause pause;  // the report's own blocks are no rows of it
            String rows;
            for (const AllocSiteStats& row : AllocTracker::GetNameStats()) {
                rows += Format("\n  {} x {}: {} allocations, {} bytes", row.ZoneLabel(), row.name != nullptr ? row.name : "", row.count, row.bytes);
            }
            return rows;
        }

        /// Lets a pointer out of the optimizer's sight, so that it keeps the allocation behind it
        void KeepAllocation(const void* pointer) {
            static const void* volatile sink = nullptr;
            sink = pointer;
        }

        /// Draws the recorded calls of a frame into @p renderer again, a turned one with its transform
        void ReplayCalls(TurnRecordingRenderer& renderer, const Vector<DrawCall>& calls, const Vector<TurnedDraw>& turned) {
            size_t nextTurn = 0;
            for (size_t i = 0; i < calls.size(); ++i) {
                const DrawCall& call = calls[i];
                const TurnedDraw* turn = nextTurn < turned.size() && turned[nextTurn].call == i ? &turned[nextTurn++] : nullptr;
                const Rect& rect = turn != nullptr ? turn->upright : call.rect;
                const DrawTransform transform = turn != nullptr ? turn->transform : DrawTransform{};
                switch (call.kind) {
                    case DrawKind::Rect:
                        renderer.DrawTransformedRect(rect.x, rect.y, rect.w, rect.h, call.color, transform);
                        break;
                    case DrawKind::Texture:
                        renderer.DrawTransformedTexture(const_cast<ITexture&>(*call.texture), call.source ? &*call.source : nullptr, rect.x, rect.y, rect.w, rect.h, call.color, transform);
                        break;
                    case DrawKind::Geometry:
                        renderer.DrawGeometry(const_cast<ITexture*>(call.texture), Span<const GeometryVertex>(call.vertices.data(), call.vertices.size()),
                                              Span<const int>(call.indices.data(), call.indices.size()), 0.0f, 0.0f);
                        break;
                    case DrawKind::Batch:
                        ADD_FAILURE() << "the fixture's renderer does not batch";
                        break;
                }
            }
        }

    }  // namespace

    /// The one way this file measures a steady frame: one scene update of a small step, then the draw
    template <typename Base>
    class SteadyFrameChecks : public Base {
    protected:
        static constexpr float kStepSeconds = 1.0f / 60.0f;
        static constexpr int kWarmUpFrames = 4;
        /// Short enough (with the warm-up) to end inside a computer's pause
        static constexpr int kMeasuredFrames = 40;
        static_assert((kWarmUpFrames + kMeasuredFrames) * kStepSeconds < kComputerStepSeconds);

        void SteadyFrame() {
            Elapse(kStepSeconds);
            this->Draw();
        }

        /// Counts the next @p frames frames as they come: no allocation on this thread, no `UIVars` change, something drawn
        void ExpectNoAllocationsInFrames(int frames, const String& label) {
            const uint64_t version = CoreManager::GetUIVars().GetVersion();
            AllocTracker::ResetZoneStats();
            const uint64_t before = AllocTracker::GetThreadCounters().count;
            for (int frame = 0; frame < frames; ++frame) {
                SteadyFrame();
            }
            const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;
            const String rows = allocations == 0 ? String() : AllocationRows();

            EXPECT_EQ(allocations, 0u) << label.c_str() << rows.c_str();
            EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << label.c_str();
            EXPECT_FALSE(this->_renderer->calls.empty()) << label.c_str();
        }

        /// Lets the screens finish their motion and the lists get their capacity, then counts the frames after that
        void ExpectSteadyFrames(const String& label) {
            this->SettleTransitions();
            for (int frame = 0; frame < kWarmUpFrames; ++frame) {
                SteadyFrame();
            }
            ExpectNoAllocationsInFrames(kMeasuredFrames, label);
        }

        /// Calls `check(language)` with each language of the game set in turn; ends on `en`
        template <typename Check>
        void InBothLanguages(Check check) {
            for (const char* language : {"en", "ru"}) {
                ASSERT_TRUE(this->_game->SetLanguage(PoolString::Intern(language)));
                ASSERT_NO_FATAL_FAILURE(check(String(language)));
            }
            ASSERT_TRUE(this->_game->SetLanguage("en"_intern));
        }

        void ExpectSteadyFrameInBothLanguages(const char* state = "") {
            InBothLanguages([&](const String& language) { ExpectSteadyFrames(Format("{} {}", state, language)); });
        }
    };

    // Without the replaced `operator new` every counter stays zero and every case of this file would pass
    TEST(MahjongCounterAllocTest, OneAllocationIsCountedOnce) {
        const AllocCount made = CountAllocations([] {
            const UniquePtr<int> value = MakeUnique<int>();
            KeepAllocation(value.get());
        });

        EXPECT_EQ(made.count, 1u);
    }

    TEST(MahjongCounterAllocTest, AnEmptyWindowCountsNothing) {
        EXPECT_EQ(CountAllocations([] {}).count, 0u);
    }

    namespace {

        TileCounts RuleCountsOf(const char* hand) {
            return CountTiles(BECore::Tests::Require(ParseTiles(hand)));
        }

        /// East has drawn a 5p and discards it, with `seat1` and `seat2` as the hands that may claim it
        HandModel WindowOnFiveDots(const char* seat1, const char* seat2 = kQuiet2) {
            FixedWallSpec spec = SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd", "5p");
            spec.hands[kSeat1] = seat1;
            spec.hands[kSeat2] = seat2;
            HandModel model = MakeModel(spec);
            EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
            EXPECT_EQ(model.GetPhase(), Phase::Claim);
            return model;
        }

        /// Seat 1 may take the 5p for a chow only, seat 2 for a pung
        HandModel WindowOfAChowAndAPung() {
            return WindowOnFiveDots("4p 6p 2s 5s 8s 2m 5m 8m Ww Nw Gd Wd Wd", "5p 5p 3s 6s 9s 3m 6m 9m Sw Ww Nw Wd 9p");
        }

        /// What `LegalActions` of `seat` allocates; @p actions gets the list
        AllocCount CountLegalActions(const HandModel& model, Seat seat, Optional<Vector<HandAction>>& actions) {
            return CountAllocations([&] { actions.emplace(model.LegalActions(seat)); });
        }

    }  // namespace

    TEST(MahjongRulesAllocTest, TheWinningShapeCheckAllocatesNothing) {
        const TileCounts winning = RuleCountsOf("1p 1p 1p 2s 3s 4s 5m 6m 7m 9m 9m 9m Rd Rd");
        const TileCounts losing = RuleCountsOf("1p 1p 1p 2s 3s 4s 5m 6m 7m 9m 9m 9m Rd Gd");
        const TileCounts besideAMeld = RuleCountsOf("2s 3s 4s 5m 6m 7m 9m 9m 9m Rd Rd");
        bool wins = false;
        bool refusesTheLosingOne = false;
        bool winsBesideAMeld = false;

        const AllocCount made = CountAllocations([&] {
            wins = IsWinningShape(winning, 0);
            refusesTheLosingOne = !IsWinningShape(losing, 0);
            winsBesideAMeld = IsWinningShape(besideAMeld, 1);
        });

        EXPECT_EQ(made.count, 0u);
        EXPECT_TRUE(wins);
        EXPECT_TRUE(refusesTheLosingOne);
        EXPECT_TRUE(winsBesideAMeld);
    }

    TEST(MahjongRulesAllocTest, TheWaitingCheckAllocatesNothing) {
        const TileCounts waiting = RuleCountsOf("1p 1p 1p 2s 3s 4s 5m 6m 7m 9m 9m 9m Rd");
        const TileCounts notWaiting = RuleCountsOf("1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd");
        bool waits = false;
        bool doesNotWait = false;

        const AllocCount made = CountAllocations([&] {
            waits = IsWaiting(waiting, 0, TileCounts{});
            doesNotWait = !IsWaiting(notWaiting, 0, TileCounts{});
        });

        EXPECT_EQ(made.count, 0u);
        EXPECT_TRUE(waits);
        EXPECT_TRUE(doesNotWait);
    }

    TEST(MahjongRulesAllocTest, TheAcceptanceOfAHandAllocatesNothing) {
        const TableView view = MakeTableView(MakeModel(SpecOf(kDeclaringEast, "9p")), kSeat0);
        const TileCounts counts = RuleCountsOf(kDeclaringEast);
        int acceptance = 0;

        const AllocCount made = CountAllocations([&] { acceptance = AcceptanceOf(view, counts, 0); });

        EXPECT_EQ(made.count, 0u);
        EXPECT_GT(acceptance, 0);
    }

    TEST(MahjongRulesAllocTest, TheNextActorOfAClaimWindowAllocatesNothing) {
        const HandModel model = WindowOfAChowAndAPung();
        Seat actor = kNoSeat;

        const AllocCount made = CountAllocations([&] { actor = ComputerTable::NextActor(model); });

        EXPECT_EQ(made.count, 0u);
        EXPECT_EQ(actor, kSeat1);
    }

    TEST(MahjongRulesAllocTest, TheLegalActionsOfADiscardTurnAllocateTheirListOnly) {
        const HandModel model = MakeModel(SpecOf(kDeclaringEast, "9p"));
        Optional<Vector<HandAction>> actions;

        const AllocCount made = CountLegalActions(model, kSeat0, actions);

        EXPECT_EQ(made.count, 1u);
        ASSERT_TRUE(actions.has_value());
        EXPECT_TRUE(Has(*actions, HandAction::MakeDiscard(T("9p"), true)));
    }

    TEST(MahjongRulesAllocTest, TheLegalActionsOfAClaimWindowAllocateTheirListOnly) {
        const HandModel model = WindowOnFiveDots("5p 5p 5p 4p 6p 2s 5s 8s 2m 5m 8m Ww Nw");
        Optional<Vector<HandAction>> actions;

        const AllocCount made = CountLegalActions(model, kSeat1, actions);

        EXPECT_EQ(made.count, 1u);
        ASSERT_TRUE(actions.has_value());
        EXPECT_TRUE(Has(*actions, HandAction::MakeClaim(ClaimKind::Pung)));
        EXPECT_TRUE(Has(*actions, HandAction::MakeClaim(ClaimKind::Kong)));
        EXPECT_TRUE(Has(*actions, HandAction::MakeClaim(ClaimKind::Chow, T("4p"))));
    }

    TEST(MahjongRulesAllocTest, TheLegalActionsOfASeatWithNothingToDoAllocateNothing) {
        const HandModel model = MakeModel(SpecOf(kDeclaringEast, "9p"));
        Optional<Vector<HandAction>> actions;

        const AllocCount made = CountLegalActions(model, kSeat1, actions);

        EXPECT_EQ(made.count, 0u);
        ASSERT_TRUE(actions.has_value());
        EXPECT_TRUE(actions->empty());
    }

    TEST(MahjongRulesAllocTest, APassThatLeavesTheWindowOpenAllocatesNothing) {
        HandModel model = WindowOfAChowAndAPung();
        bool passed = false;

        const AllocCount made = CountAllocations([&] { passed = model.Pass(kSeat1).has_value(); });

        EXPECT_EQ(made.count, 0u);
        EXPECT_TRUE(passed);
        EXPECT_TRUE(model.AwaitsClaim(kSeat2));
    }

    /// The window asks what the seat still to decide could claim
    TEST(MahjongRulesAllocTest, AClaimThatLeavesTheWindowOpenAllocatesNothing) {
        HandModel model = WindowOfAChowAndAPung();
        bool claimed = false;

        const AllocCount made = CountAllocations([&] { claimed = model.Claim(kSeat1, ClaimKind::Chow, T("4p")).has_value(); });

        EXPECT_EQ(made.count, 0u);
        EXPECT_TRUE(claimed);
        EXPECT_TRUE(model.AwaitsClaim(kSeat2));
    }

    class MahjongTableAllocTest : public SteadyFrameChecks<MahjongTableTestBase> {
    protected:
        /// The frames of one pause of the computers, and a frame budget in which the pause of any phase comes up
        static constexpr int kFramesOfAPause = static_cast<int>(kComputerStepSeconds / kStepSeconds) + 2;
        static constexpr int kPauseFrameLimit = 40 * kFramesOfAPause;

        /// The discard turn of the person at seat 0 late in a hand, with tiles in every zone of the board: two pungs and two bonus tiles a
        /// seat and piles of twelve, no face more often than a set holds it
        static HandModel LateHandModel() {
            constexpr int kSetsPerSeat = 2;
            constexpr int kPilePerSeat = 12;
            constexpr uint8_t kFirstPileKind = kSetsPerSeat * kSeatCount;
            constexpr uint8_t kFirstHandKind = kFirstPileKind + kPilePerSeat;
            const char* const flowers[] = {"F1", "F2", "F3", "F4", "T1", "T2", "T3", "T4"};
            HandState state = MakeModel(SpecOf(kDeclaringEast, "9p")).Capture();
            state.drawnTile = Tile{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                PlayerHand& held = state.hands[seat];
                held.concealed.resize(kMaxConcealedTiles - 3 * kSetsPerSeat);
                for (int i = 0; i < kSetsPerSeat; ++i) {
                    const Tile kind(static_cast<uint8_t>(seat * kSetsPerSeat + i));
                    held.melds.push_back({.kind = MeldKind::Pung, .first = kind, .from = static_cast<Seat>((seat + 1 + i) % kSeatCount), .fromDiscard = true, .claimed = kind});
                    held.bonus.push_back(T(flowers[seat * kSetsPerSeat + i]));
                }
            }
            for (size_t i = 0; i < state.hands[kSeat0].concealed.size(); ++i) {
                state.hands[kSeat0].concealed[i] = Tile(static_cast<uint8_t>(kFirstHandKind + i));
            }
            for (int entry = 0; entry < kPilePerSeat * kSeatCount; ++entry) {
                state.discards.push_back({Tile(static_cast<uint8_t>(kFirstPileKind + entry / kSeatCount)), static_cast<Seat>(entry % kSeatCount)});
            }
            return HandModel::ForDisplay(state);
        }

        /// The discard turn of the person at seat 0 with `Declare` on offer
        void StartDeclaringTurn() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            Lay(MakeModel(SpecOf(kDeclaringEast, "9p")));
            Draw();
            ASSERT_TRUE(_game->GetSession().ActorIsPerson());
            ASSERT_TRUE(_table->GetButtons()[ButtonKind::Declare].shown);
        }

        /// The cover of a hot seat over East's turn: the second person looked last
        void CoverEastsTurn() {
            ASSERT_NO_FATAL_FAILURE(Start(kTwoPeople));
            Lay(OpenPungModel(kSeat1Hand));  // the discard turn of the second person
            _game->GetSession().Reveal();
            Lay(MakeModel(SpecOf(kDeclaringEast, "9p")));
            SettleTransitions();
            ASSERT_EQ(_game->GetSession().Viewer(), kSeat1);
            ASSERT_TRUE(_game->GetSession().HandoffPending());
            ASSERT_TRUE(CoverShown());
        }

        /// The gold bars of the hints under the tiles whose discard declares, in the last frame
        [[nodiscard]] size_t DeclareBars() const {
            return static_cast<size_t>(
                eastl::count_if(_renderer->calls.begin(), _renderer->calls.end(), [](const DrawCall& call) { return call.kind == DrawKind::Rect && SameColor(call.color, kDeclareMark); }));
        }

        /// The tiles veiled while `Declare` is on, in the last frame
        [[nodiscard]] size_t VeiledTiles() const {
            return static_cast<size_t>(
                eastl::count_if(_renderer->calls.begin(), _renderer->calls.end(), [](const DrawCall& call) { return call.kind == DrawKind::Rect && SameColor(call.color, kVeil); }));
        }

        /// Steps the computers into the hand, up to the turn of a person
        void StepIntoTheHand() {
            for (int step = 0; step < kStepsIntoTheHand && _game->GetSession().GetPhase() == SessionPhase::Playing; ++step) {
                if (!_game->GetSession().StepComputer().has_value()) {
                    break;
                }
            }
        }

        /// Frames until a computer's action leaves the hand in @p phase: the pause before the next one starts there, so the measured
        /// frames fit inside it
        void BeginComputerPause(Phase phase = Phase::Discard) {
            const TableSession& session = _game->GetSession();
            const uint64_t version = session.Version();
            for (int frame = 0; frame < kPauseFrameLimit && (session.Version() == version || Hand().GetPhase() != phase); ++frame) {
                SteadyFrame();
            }
            ASSERT_NE(session.Version(), version);
            ASSERT_EQ(session.GetPhase(), SessionPhase::Playing);
            ASSERT_EQ(Hand().GetPhase(), phase);
        }

        /// Plays the hand to its end, the person taking the first action on offer
        void PlayTheHandAsThePerson() {
            TableSession& session = _game->GetSession();
            for (int guard = 0; guard < kActionLimit && session.GetPhase() == SessionPhase::Playing; ++guard) {
                session.RunComputers();
                if (session.GetPhase() != SessionPhase::Playing) {
                    break;
                }
                const TableView view = MakeTableView(Hand(), session.Actor());
                ASSERT_FALSE(view.legal.empty());
                ASSERT_TRUE(session.PerformPerson(view.legal.front()).has_value());
            }
            ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
        }

        /// A modal screen over a match, in both languages: up and taking the input before and after, and nothing played behind it
        void ExpectSteadyScreen(const char* node, const char* element) {
            const uint64_t version = _game->GetSession().Version();
            const auto expectTheScreen = [&] {
                EXPECT_TRUE(Require(Canvas(node)).TakesInput()) << node;
                EXPECT_TRUE(OnScreen(node, element)) << node << " " << element;
                EXPECT_EQ(_game->GetSession().Version(), version) << node;
            };
            SettleTransitions();
            expectTheScreen();
            ExpectSteadyFrameInBothLanguages(node);
            expectTheScreen();
        }

        /// `ExpectSteadyFrames` of a table of computers: the frames are those of one pause, nothing is played in them
        void ExpectSteadyPause(const String& label) {
            const uint64_t version = _game->GetSession().Version();
            ExpectSteadyFrames(label);
            EXPECT_EQ(_game->GetSession().Version(), version) << label.c_str() << ": the pause of the computers is over";
        }
    };

    /// The recorder is part of every measured frame: the calls of a real one, drawn into it again after `ClearCalls`, cost nothing, and
    /// an allocation beside them still shows
    TEST_F(MahjongTableAllocTest, TheRecorderAddsNoAllocationToARepeatedFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        const Vector<DrawCall> frame = _renderer->calls;
        const Vector<TurnedDraw> turned = _renderer->turned;
        for (const DrawKind kind : {DrawKind::Rect, DrawKind::Texture, DrawKind::Geometry}) {
            ASSERT_TRUE(eastl::any_of(frame.begin(), frame.end(), [kind](const DrawCall& call) { return call.kind == kind; })) << static_cast<int>(kind);
        }
        ASSERT_FALSE(turned.empty());
        const auto replay = [&] {
            _renderer->ClearCalls();
            ReplayCalls(*_renderer, frame, turned);
        };
        replay();
        ASSERT_EQ(_renderer->calls.size(), frame.size());

        const AllocCount repeated = CountAllocations([&] {
            replay();
            replay();
        });
        const AllocCount withOneMore = CountAllocations([&] {
            replay();
            const UniquePtr<int> extra = MakeUnique<int>();
            KeepAllocation(extra.get());
        });

        EXPECT_EQ(repeated.count, 0u);
        EXPECT_GE(withOneMore.count, 1u);
        EXPECT_EQ(_renderer->turned.size(), turned.size());
    }

    /// The update runs `PlayComputers`, which holds the step it has begun until the pause is over
    TEST_F(MahjongTableAllocTest, AComputersPauseAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        StepIntoTheHand();
        ASSERT_FALSE(_game->GetMatch().Hand().Discards().empty());

        InBothLanguages([&](const String& language) {
            ASSERT_NO_FATAL_FAILURE(BeginComputerPause());
            ExpectSteadyPause(language);
            const uint64_t version = _game->GetSession().Version();
            for (int frame = 0; frame < kFramesOfAPause && _game->GetSession().Version() == version; ++frame) {
                SteadyFrame();
            }
            EXPECT_NE(_game->GetSession().Version(), version) << language.c_str() << ": the measured frames were no pause of a computer";
        });
    }

    TEST_F(MahjongTableAllocTest, AComputersPauseInAClaimWindowAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));

        InBothLanguages([&](const String& language) {
            ASSERT_NO_FATAL_FAILURE(BeginComputerPause(Phase::Claim));
            ExpectSteadyPause(language);
            EXPECT_EQ(Hand().GetPhase(), Phase::Claim) << language.c_str();
        });
    }

    /// The seat plates and the centre panel are meshed (`UIBoxMesh`) into the scratch lists of the component at the scale of the window: once the lists have their capacity, a frame allocates
    /// nothing whichever plate has the turn tint and frame (`MahjongTableUiTest` holds that the capacity stays equal in a build without the counter).
    TEST_F(MahjongTableAllocTest, ThePanelsMeshedAtAnotherScaleAllocateNothingOnceTheTurnHasMoved) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        SetWindow(*_renderer, MakePhoneWindow(915.0f, 330.0f, 2.6f));
        Draw();
        Draw();

        InBothLanguages([&](const String& language) {
            ASSERT_NO_FATAL_FAILURE(BeginComputerPause());
            const MahjongTableComponent::PanelScratch capacity = _table->PanelScratchCapacity();
            ExpectSteadyPause(language);
            EXPECT_EQ(_table->PanelScratchCapacity(), capacity) << language.c_str();
        });
    }

    /// The regions reach every canvas of the table; once they are there, a frame in each shape, the phone profile among them, allocates
    /// nothing (`Set` of an equal rectangle, and the comparison with the published list, keep the heap out).
    TEST_F(MahjongTableAllocTest, TheTablesRegionsOnTheCanvasesAllocateNothingInASteadyFrameInEveryShape) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        const MatrixWindow windows[] = {DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Narrow), DesignWindowOf(TableShape::Wide),
                                        MakePhoneWindow(915.0f, 330.0f, 2.6f)};
        for (const MatrixWindow& window : windows) {
            SetWindow(*_renderer, window);
            InBothLanguages([&](const String& language) {
                ASSERT_NO_FATAL_FAILURE(BeginComputerPause());
                ExpectSteadyPause(Format("{} {}", window.label, language));
                ASSERT_FALSE(Require(Canvas("Hud")).GetRegions().IsEmpty()) << window.label.c_str();
            });
        }
    }

    TEST_F(MahjongTableAllocTest, ThePointerAtRestOnATileAllocatesNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        StepIntoTheHand();

        InBothLanguages([&](const String& language) {
            ASSERT_NO_FATAL_FAILURE(BeginComputerPause());
            const auto discard = std::find_if(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end(), [](const TileSlot& slot) { return slot.role == SlotRole::DiscardTile; });
            ASSERT_NE(discard, _table->GetLayout().slots.end());
            HoverAt(discard->rect.x + discard->rect.w * 0.5f, discard->rect.y + discard->rect.h * 0.5f);
            ExpectSteadyPause(language);
            EXPECT_TRUE(OnScreen("TileHover", "TileHoverPlate")) << language.c_str();
        });
    }

    TEST_F(MahjongTableAllocTest, APersonsTurnWithTheHintsOfADeclaringHandAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Hints);
        ASSERT_NO_FATAL_FAILURE(StartDeclaringTurn());
        ASSERT_EQ(DeclareBars(), 2u);
        ExpectSteadyFrameInBothLanguages("the bars");
        EXPECT_EQ(DeclareBars(), 2u);

        EmitAction("MahjongHintAdvice");
        Draw();
        ASSERT_TRUE(OnScreen("Hints", "AdviceText"));
        ExpectSteadyFrameInBothLanguages("the advice");
        EXPECT_TRUE(OnScreen("Hints", "AdviceText"));
        EXPECT_EQ(DeclareBars(), 2u);
    }

    TEST_F(MahjongTableAllocTest, AClaimWindowThePersonIsAskedInAllocatesNothingInTheWholeFrame) {
        constexpr SeatSetup kPersonSecond{SeatKind::Computer, SeatKind::Person, SeatKind::Computer, SeatKind::Computer};
        ASSERT_NO_FATAL_FAILURE(Start(kPersonSecond));
        HandModel model = MakeModel(OpenPungSpec(kSeat1Hand));
        ASSERT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        Lay(model);
        Draw();
        ASSERT_EQ(Hand().GetPhase(), Phase::Claim);
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Pass].shown);

        ExpectSteadyFrameInBothLanguages();

        EXPECT_EQ(Hand().GetPhase(), Phase::Claim);
        EXPECT_TRUE(_table->GetButtons()[ButtonKind::Pass].shown);
    }

    TEST_F(MahjongTableAllocTest, ATileSelectedByATapAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartDeclaringTurn());
        TapHandTile(0);
        Draw();
        ASSERT_TRUE(_table->SelectedHandIndex().has_value());
        ASSERT_TRUE(OnScreen("Hud", "SelectedTile"));

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(_table->SelectedHandIndex().has_value());
        EXPECT_TRUE(OnScreen("Hud", "SelectedTile"));
    }

    TEST_F(MahjongTableAllocTest, APersonsTurnAllocatesNothingInTheWholeFrameInEveryShapeAndWithTheCompactButtons) {
        ASSERT_NO_FATAL_FAILURE(StartDeclaringTurn());
        const Pair<MatrixWindow, const char*> windows[] = {{DesignWindowOf(TableShape::Portrait), "Actions"},
                                                           {DesignWindowOf(TableShape::Narrow), "Actions"},
                                                           {DesignWindowOf(TableShape::Wide), "Actions"},
                                                           {MakePhoneWindow(915.0f, 330.0f, 2.6f), "Actions"},
                                                           {CompactWindows().front(), "ActionsCompact"}};
        for (const auto& [window, buttons] : windows) {
            SetWindow(*_renderer, window);
            const auto expectTheTurn = [&] {
                EXPECT_EQ(_table->GetLayout().shape, ShapeOf(window)) << window.label.c_str();
                EXPECT_TRUE(Require(Canvas(buttons)).TakesInput()) << window.label.c_str();
                EXPECT_TRUE(OnScreen(buttons, "Declare")) << window.label.c_str();
                EXPECT_TRUE(_game->GetSession().ActorIsPerson()) << window.label.c_str();
            };
            SettleTransitions();
            expectTheTurn();

            ExpectSteadyFrameInBothLanguages(window.label.c_str());

            expectTheTurn();
        }
    }

    TEST_F(MahjongTableAllocTest, TheHotSeatCoverAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(CoverEastsTurn());

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(_game->GetSession().HandoffPending());
        EXPECT_TRUE(CoverShown());
    }

    TEST_F(MahjongTableAllocTest, DeclareSwitchedOnAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartDeclaringTurn());
        ASSERT_TRUE(ClickElement("Actions", "Declare"));
        Draw();
        ASSERT_TRUE(_table->DeclareNext());
        // All of the 14 tiles but the two whose discard declares
        ASSERT_EQ(VeiledTiles(), 12u);

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(_table->DeclareNext());
        EXPECT_EQ(VeiledTiles(), 12u);
    }

    TEST_F(MahjongTableAllocTest, SetupOverAMatchAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();

        ExpectSteadyScreen("Setup", "SetupClose");
    }

    TEST_F(MahjongTableAllocTest, ThePageOptionsAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenOptions();

        ExpectSteadyScreen("Options", "Back");
    }

    TEST_F(MahjongTableAllocTest, EveryPageOfTheRulesAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenRules();
        const MahjongHudComponent& hud = Require(MahjongHudComponent::GetActive());
        for (int page = 0; page < RulesPageCount(); ++page) {
            SCOPED_TRACE(page);
            Draw();  // the screen takes the actions of its pager once it is published
            ASSERT_EQ(hud.CurrentRulesPage(), page);
            ExpectSteadyScreen("Rules", "Title");
            EXPECT_EQ(hud.CurrentRulesPage(), page);
            EmitAction("MahjongRulesNext");
        }
    }

    TEST_F(MahjongTableAllocTest, TheRulesOpenedFromSetupAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->OpenSetup();
        Draw();
        EmitAction("MahjongSetRules", "hong-kong");
        EmitAction("MahjongSetupRules");

        ExpectSteadyScreen("Rules", "Title");
        EXPECT_TRUE(_game->IsRulesOpen());
    }

    TEST_F(MahjongTableAllocTest, TheStandingsOfAFinishedMatchAllocateNothingInTheWholeFrame) {
        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kRoundsPerMatch;
        _game->SetSettings(settings);
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        for (int hand = 0; hand < kActionLimit && _game->GetMatch().GetPhase() != MatchPhase::Finished; ++hand) {
            _game->GetSession().RunComputers();
            ASSERT_TRUE(_game->GetSession().NextHand().has_value());
        }
        ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        Draw();

        ExpectSteadyScreen("MatchOver", "StandingName0");
    }

    /// A person's turn with the card of the advice up: the buttons on offer are made again only when the session moved (`LegalActions`
    /// allocates)
    TEST_F(MahjongTableAllocTest, APersonsTurnWithTheCardOfTheAdviceUpAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        StepIntoTheHand();
        ASSERT_EQ(_game->GetSeats()[static_cast<size_t>(_game->GetSession().Actor())], SeatKind::Person);
        _game->SetHintsMode(HintsMode::Coach);  // the switch on in Coach puts the advice on the card
        Draw();
        EmitAction("MahjongHintAdvice");
        Draw();
        Draw();
        ASSERT_TRUE(OnScreen("HintsWhy", "CoachCard"));

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(OnScreen("HintsWhy", "CoachCard"));
    }

    /// The coach's note up on the person's next turn (the computers moved after the person's differing discard): the words are published
    /// once, and the frames after that allocate nothing and move no variable.
    TEST_F(MahjongTableAllocTest, APersonsTurnWithTheCoachsNoteUpAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        // 123s 456s 789m 5p 5p Rd Ew with a drawn north wind: a discard of 5p leaves a worse hand than the computer's choice
        Lay(MakeModel(SpecOf("1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 5p Rd Ew", "Nw")));
        Draw();
        ASSERT_TRUE(_game->GetSession().PerformPerson(HandAction::MakeDiscard(T("5p"), false)).has_value());
        ASSERT_TRUE(StepUntil([&] { return _game->GetSession().ActorIsPerson(); }));
        Draw();
        Draw();
        ASSERT_TRUE(_game->GetCoach().Note().has_value());
        ASSERT_TRUE(OnScreen("HintsWhy", "CoachCard"));

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(_game->GetCoach().Note().has_value());
        EXPECT_TRUE(OnScreen("HintsWhy", "CoachCard"));
    }

    /// The score table with the tally row up: after the words are published, a frame allocates nothing.
    TEST_F(MahjongTableAllocTest, TheScoreTableWithTheTallyRowUpAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(PlayTheHandAsThePerson());
        ASSERT_GT(_game->GetCoach().MatchTally().moves, 0);
        Draw();
        Draw();
        ASSERT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        ASSERT_FALSE(Var("handOverCoach").empty());

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        EXPECT_FALSE(Var("handOverCoach").empty());
    }

    /// The review of the hand over: after the page is published (the words, the pictures and the card), a frame allocates nothing, on the first
    /// page and on the last.
    TEST_F(MahjongTableAllocTest, TheReviewOfAHandAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_NO_FATAL_FAILURE(PlayTheHandAsThePerson());
        _game->OpenReview();
        ASSERT_TRUE(_game->IsReviewOpen());
        const int lastPage = ReviewPageCount(*_game->GetReview()) - 1;
        const MahjongHudComponent& hud = Require(MahjongHudComponent::GetActive());
        for (const int page : {0, lastPage}) {
            Draw();  // the screen takes the actions of its pager once it is published
            while (hud.CurrentReviewPage() < page) {
                EmitAction("MahjongReviewNext");
            }
            ExpectSteadyFrameInBothLanguages(page == 0 ? "first page" : "last page");
            EXPECT_EQ(hud.CurrentReviewPage(), page);
            EXPECT_TRUE(OnScreen("Review", "ReviewHand0")) << "page " << page;
        }
    }

    /// A practice position on the table, asked and then answered: its words, card and buttons are published once
    TEST_F(MahjongTableAllocTest, APracticePositionAskedAndAnsweredAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_TRUE(_game->OpenPractice(kSeed));
        Draw();
        Draw();
        ASSERT_TRUE(OnScreen("Practice", "PracticePanel"));
        ASSERT_TRUE(OnScreen("Actions", "PracticeClose"));
        ExpectSteadyFrameInBothLanguages("asked");

        ASSERT_TRUE(_game->AnswerPractice(_game->GetPractice().Current()->explained.Action().tile));
        Draw();
        Draw();
        ASSERT_TRUE(OnScreen("Practice", "PracticeCoachCard"));
        ExpectSteadyFrameInBothLanguages("answered");

        EXPECT_TRUE(OnScreen("Practice", "PracticeCoachCard"));
        EXPECT_TRUE(OnScreen("Actions", "PracticeNext"));
    }

    /// The tiles on the item board are published by every update: an unchanged one writes nothing
    TEST_F(MahjongTableAllocTest, TableBoardAPersonsTurnAllocatesNothingInTheWholeFrame) {
        UseBoardHand();
        ASSERT_NO_FATAL_FAILURE(StartDeclaringTurn());

        ExpectSteadyFrameInBothLanguages();

        EXPECT_GT(TileBoard()->GetItemCount(), 0u);
    }

    TEST_F(MahjongTableAllocTest, TableBoardAFullTableAllocatesNothingInTheWholeFrame) {
        UseBoardHand();
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup, kSeed, /*flowers=*/true));
        Lay(LateHandModel());
        Draw();

        ExpectSteadyFrameInBothLanguages();

        EXPECT_EQ(TileBoard()->GetItemCount(), _table->GetLayout().slots.size());
    }

    /// A drawn tile on its way by the board's moves
    TEST_F(MahjongTableAllocTest, TableBoardTheFramesOfARunningMoveAllocateNothing) {
        UseBoardHand();
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(Start(kPersonAtSeat1));
        Lay(ClaimWindowModel());
        Draw();
        AdvanceTime(kTileFlightSeconds);
        SettleTransitions();
        EmitAction("MahjongPass");
        for (int frame = 0; frame < kWarmUpFrames; ++frame) {
            SteadyFrame();
        }
        uint32_t drawn = 0;
        const int last = static_cast<int>(Hand().GetHand(kSeat1).concealed.size()) - 1;
        TileBoard()->VisitShownItems([&](const BoardItemShown& item) {
            if (item.zone == TableBoardZones::Side(0).hand && item.index == last) {
                drawn = item.key;
            }
        });
        ASSERT_TRUE(TileBoard()->IsMoving(drawn));

        constexpr int kFramesOfTheMove = static_cast<int>(kTileFlightSeconds / kStepSeconds) - kWarmUpFrames - 1;
        ExpectNoAllocationsInFrames(kFramesOfTheMove, "a running move");

        EXPECT_TRUE(TileBoard()->IsMoving(drawn));
    }

    /// A claimed set on its way: the blink of the set and its burst ask the board every frame whether it has landed
    TEST_F(MahjongTableAllocTest, TableBoardTheFramesOfAClaimedSetInFlightAllocateNothing) {
        UseBoardHand();
        UseFlights();
        ASSERT_NO_FATAL_FAILURE(Start(kPersonAtSeat1));
        Lay(ClaimWindowModel());
        Draw();
        AdvanceTime(kTileFlightSeconds);
        SettleTransitions();
        ASSERT_TRUE(_game->GetSession().PerformPerson(HandAction::MakeClaim(ClaimKind::Pung)).has_value());
        for (int frame = 0; frame < kWarmUpFrames; ++frame) {
            SteadyFrame();
        }
        ASSERT_TRUE(_table->FliesTo(SlotRole::MeldTile, kSeat1, 0));

        constexpr int kFramesOfTheMove = static_cast<int>(kTileFlightSeconds / kStepSeconds) - kWarmUpFrames - 1;
        ExpectNoAllocationsInFrames(kFramesOfTheMove, "a set in flight");

        EXPECT_TRUE(_table->FliesTo(SlotRole::MeldTile, kSeat1, 0));
    }

    TEST_F(MahjongTableAllocTest, TableBoardATileSelectedByATapAllocatesNothingInTheWholeFrame) {
        UseBoardHand();
        ASSERT_NO_FATAL_FAILURE(StartDeclaringTurn());
        UpdateScene();  // the board takes the hand strip
        TapHandTile(0);
        Draw();
        ASSERT_TRUE(_table->SelectedHandIndex().has_value());

        ExpectSteadyFrameInBothLanguages();

        EXPECT_TRUE(_table->SelectedHandIndex().has_value());
        EXPECT_TRUE(OnScreen("Hud", "SelectedTile"));
    }

    TEST_F(MahjongTableAllocTest, TableBoardThePointerAtRestOnATileAllocatesNothing) {
        UseBoardHand();
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        StepIntoTheHand();

        InBothLanguages([&](const String& language) {
            ASSERT_NO_FATAL_FAILURE(BeginComputerPause());
            const auto discard = std::find_if(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end(), [](const TileSlot& slot) { return slot.role == SlotRole::DiscardTile; });
            ASSERT_NE(discard, _table->GetLayout().slots.end());
            SteadyFrame();  // the board has the piles of the last action
            HoverAt(discard->rect.x + discard->rect.w * 0.5f, discard->rect.y + discard->rect.h * 0.5f);
            ExpectSteadyPause(language);
            EXPECT_TRUE(OnScreen("TileHover", "TileHoverPlate")) << language.c_str();
        });
    }

    /// The table of a room: the display pair is made again only when the client's version moved (`SyncOnlineTable`), the buttons and the
    /// keeps-waiting bars only when the display session moved, the words only when the session, the language or the client moved. The
    /// clock of the world stands still in the measured frames, so nothing comes from the server in them.
    class MahjongOnlineTableAllocTest : public SteadyFrameChecks<MahjongOnlineTableTestBase> {};

    TEST_F(MahjongOnlineTableAllocTest, APersonsTurnInARoomAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        ASSERT_TRUE(_game->IsOnlineTable());
        ExpectSteadyFrameInBothLanguages();
        EXPECT_TRUE(Lists(ActionKind::Discard));
    }

    // The room that allows hints (the host's choice): the player's mode decides what is up at his turn.
    TEST_F(MahjongOnlineTableAllocTest, APersonsTurnInARoomWithHintsAndTheLineOfTheRoomAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Hints);
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3, true));
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        Draw();
        ASSERT_TRUE(_game->HintsActive());
        ASSERT_TRUE(OnScreen("Hints", "RoomHintsText"));  // the waiting row, the marks and the line
        ExpectSteadyFrameInBothLanguages("the line");
        EXPECT_TRUE(OnScreen("Hints", "RoomHintsText"));

        EmitAction("MahjongHintAdvice");  // the sentence takes the place of the line
        Draw();
        ASSERT_TRUE(OnScreen("Hints", "AdviceText"));
        ExpectSteadyFrameInBothLanguages("the advice");
        EXPECT_TRUE(OnScreen("Hints", "AdviceText"));
    }

    TEST_F(MahjongOnlineTableAllocTest, TheCoachsAdviceCardInARoomAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3, true));
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        ASSERT_TRUE(_game->CoachActive());
        EmitAction("MahjongHintAdvice");
        Draw();
        ASSERT_TRUE(OnScreen("HintsWhy", "CoachCard"));
        ExpectSteadyFrameInBothLanguages();
        EXPECT_TRUE(OnScreen("HintsWhy", "CoachCard"));
    }

    TEST_F(MahjongOnlineTableAllocTest, TheCoachsNoteCardInARoomAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3, true));
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        ASSERT_TRUE(_game->CoachActive());
        // A move that differs from the computer's choice, judged as the table component judges the player's own
        CoachLedger& coach = _game->GetCoach();
        const TableView view = _game->ViewerTableView(Viewer());
        for (const HandAction& action : view.legal) {
            coach.OnPersonMove(view, action, _game->CoachContext());
            if (coach.Note().has_value()) {
                break;
            }
        }
        ASSERT_TRUE(coach.Note().has_value());
        Draw();
        ASSERT_TRUE(OnScreen("HintsWhy", "CoachCard"));
        ExpectSteadyFrameInBothLanguages();
        EXPECT_TRUE(coach.Note().has_value());
        EXPECT_TRUE(OnScreen("HintsWhy", "CoachCard"));
    }

    TEST_F(MahjongOnlineTableAllocTest, AClaimWindowInARoomAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Pass) && Hand().GetPhase() == Phase::Claim; }, false));
        Draw();
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Pass].shown);
        ExpectSteadyFrameInBothLanguages();
        EXPECT_TRUE(_table->GetButtons()[ButtonKind::Pass].shown);
    }

    TEST_F(MahjongOnlineTableAllocTest, TheHandOverPlateAndTheReadyCheckOfARoomAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::HandOver; }));
        Frame();
        ASSERT_TRUE(OnScreen("HandOverAction", "NextHand"));
        ExpectSteadyFrameInBothLanguages("the plate");
        EXPECT_TRUE(OnScreen("HandOverAction", "NextHand"));

        // The own flag set: the plate says how many have read it
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        const Seat viewer = Viewer();
        ASSERT_TRUE(PumpUntil([&] { return Table().ready[static_cast<size_t>(viewer)]; }));
        Frame();
        ASSERT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        ExpectSteadyFrameInBothLanguages("the ready check");
        EXPECT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        EXPECT_TRUE(Table().ready[static_cast<size_t>(viewer)]);
    }

    TEST_F(MahjongOnlineTableAllocTest, TheFrozenTableWhileTheConnectionIsDownAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Hand().Discards().size() >= 4 && _game->GetSession().GetPhase() == SessionPhase::Playing; }));
        _world.SetRefusing(true);
        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Reconnecting; }));
        Frame();
        ASSERT_TRUE(_game->IsOnlineTable());
        ASSERT_TRUE(OnScreen("Hud", "MoveLine"));
        ExpectSteadyFrameInBothLanguages();
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Reconnecting);
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
    }

    /// The countdown of a limited room: within one shown second the move line, the loop's wake and the clock allocate nothing.
    TEST_F(MahjongOnlineTableAllocTest, TheCountdownOfALimitedRoomAllocatesNothingInTheWholeFrame) {
        constexpr int kTurnSeconds = 30;
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 0, false, {}, kTurnSeconds));
        ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::Playing && !Table().actions.empty(); }, false));
        const OnlineTurnClock& clock = _game->GetOnline().TurnClock();
        const Optional<RoomTime> countdown = clock.NextChange();
        ASSERT_TRUE(countdown.has_value());
        _world.Advance(std::chrono::duration_cast<std::chrono::milliseconds>(*countdown - _world.Now()));
        Frame();
        ASSERT_TRUE(clock.SecondsLeft().has_value());
        ASSERT_TRUE(OnScreen("Hud", "MoveLine"));
        ExpectSteadyFrameInBothLanguages();
        EXPECT_TRUE(clock.SecondsLeft().has_value());
    }

    /// The online screens (`Components/MahjongOnlineComponent`: the pages `Menu`, `Host`, `Join` and `Lobby` of the panel over `Setup`): a page drawn again with nothing
    /// changed makes no string and no list, in either language. The pages are reached as a player reaches them; the lobbies are those of a room on the in-memory hub.
    class MahjongOnlineScreensAllocTest : public MahjongOnlineTableAllocTest {
    protected:
        /// `Setup` over a match, then the panel opened by its button.
        void OpenPanel() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->OpenSetup();
            Draw();
            ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
            Draw();
            ASSERT_TRUE(_game->IsOnlineOpen());
        }

        OnlinePage Page() const {
            return Require(MahjongOnlineComponent::GetActive()).Screens().Page();
        }

        /// The frames of the page that is up now, in both languages: the same page with @p element on it afterwards
        void ExpectSteadyPage(OnlinePage page, const char* node, const char* element) {
            ASSERT_EQ(Page(), page);
            ASSERT_TRUE(OnScreen(node, element)) << element;
            ExpectSteadyFrameInBothLanguages(element);
            EXPECT_EQ(Page(), page) << element;
            EXPECT_TRUE(OnScreen(node, element)) << element;
        }

        /// The panel shows the lobby of the room the game's client is in.
        void ExpectTheLobby(const char* element) {
            Frame();
            Frame();
            ASSERT_EQ(Require(MahjongOnlineComponent::GetActive()).Screens().Page(), OnlinePage::Lobby);
            ASSERT_TRUE(OnScreen("Online", element)) << element;
        }

        /// Another person hosts a room on the hub; the code of it.
        String HostElsewhere() {
            _others.push_back(MakeUnique<HubPlayer>(_world));
            HubPlayer& host = *_others.back();
            EXPECT_TRUE(host.Client().Host(kUrl, "Hanna", OnlineRoomOptions{kShortMatchHands, kMinLevel}));
            EXPECT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }));
            return host.Client().Room();
        }
    };

    TEST_F(MahjongOnlineScreensAllocTest, TheMenuTheHostFormAndTheJoinFormAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Menu, "Online", "OnlineMenuHost"));

        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Host, "Online", "OnlineCreate"));

        EmitAction("MahjongOnlineClose");
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
        Draw();
        EmitAction("MahjongOnlineJoin");
        Draw();
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Join, "Online", "OnlineEnter"));
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheNameFieldAndTheCodeFieldBeingTypedIntoAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineJoin");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineName"));
        Draw();
        ASSERT_NE(Require(Canvas("Online")).GetTextFocus(), nullptr);
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Join, "Online", "OnlineName"));
        EXPECT_NE(Require(Canvas("Online")).GetTextFocus(), nullptr);

        ASSERT_TRUE(ClickElement("Online", "OnlineCode"));
        Draw();
        ASSERT_TRUE(CoreManager::GetUIInput().GetTextInput().DispatchText("k7m"));
        Draw();
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Join, "Online", "OnlineCode"));
        EXPECT_NE(Require(Canvas("Online")).GetTextFocus(), nullptr);
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheWaitingRoomOfTheHostAndOfAGuestAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineStart"));
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Lobby, "Online", "OnlineStart"));

        // A guest: the client leaves and joins the room of another person
        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Idle; }));
        const String code = HostElsewhere();
        ASSERT_TRUE(_game->GetOnline().Join(kUrl, code, "Cy"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineWaiting"));
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Lobby, "Online", "OnlineWaiting"));
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheListOfOpenRoomsWithTheirRulesAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        _others.push_back(MakeUnique<HubPlayer>(_world));
        HubPlayer& host = *_others.back();
        ASSERT_TRUE(host.Client().Host(kUrl, "Hanna", OnlineRoomOptions{kShortMatchHands, kMinLevel, false, true, "no-calling"_intern}));
        ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }));
        EmitAction("MahjongOnlineRooms");
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }));
        Frame();
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Rooms, "Online", "OnlineRoomRow0"));
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheLobbyWhileTheConnectionIsDownAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineStart"));
        _world.SetRefusing(true);
        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Reconnecting; }));
        Frame();
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineLeave"));
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Lobby, "Online", "OnlineLeave"));
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Reconnecting);
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheLobbyWithTheCopyButtonSayingCopiedAllocatesNothingInTheWholeFrame) {
        const IntrusivePtr<FakeClipboard> clipboard = New<FakeClipboard>();
        const ScopedClipboardBackend scope(clipboard);
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineCopy"));
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Lobby, "Online", "OnlineCopy"));
        const auto copyState = [] { return Require(MahjongOnlineComponent::GetActive()).Screens().CopyState(); };

        ASSERT_TRUE(ClickElement("Online", "OnlineCopy"));
        Frame();
        ASSERT_EQ(copyState(), OnlineCopyState::Copied);
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Lobby, "Online", "OnlineCopy"));
        EXPECT_EQ(copyState(), OnlineCopyState::Copied);

        clipboard->SetRefuse(true);
        ASSERT_TRUE(ClickElement("Online", "OnlineCopy"));
        Frame();
        ASSERT_EQ(copyState(), OnlineCopyState::Failed);
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Lobby, "Online", "OnlineCopy"));
        EXPECT_EQ(copyState(), OnlineCopyState::Failed);
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheJoinFormWithAPasteNoticeUpAllocatesNothingInTheWholeFrame) {
        const IntrusivePtr<FakeClipboard> clipboard = New<FakeClipboard>("no code in here");
        const ScopedClipboardBackend scope(clipboard);
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineJoin");
        Draw();
        // A text with no code, no text and a refused read: each leaves its notice under the title
        const auto expectNotice = [&](StringView key) {
            ASSERT_TRUE(ClickElement("Online", "OnlinePaste"));
            CoreManager::GetClipboard().Update();
            Frame();
            ASSERT_EQ(Require(MahjongOnlineComponent::GetActive()).Screens().NoticeKey(), key);
            ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Join, "Online", "OnlineNotice"));
            EXPECT_EQ(Require(MahjongOnlineComponent::GetActive()).Screens().NoticeKey(), key);
        };

        ASSERT_NO_FATAL_FAILURE(expectNotice(kOnlinePasteNotCodeKey));
        clipboard->SetContent("");
        ASSERT_NO_FATAL_FAILURE(expectNotice(kOnlinePasteEmptyKey));
        clipboard->SetRefuse(true);
        ASSERT_NO_FATAL_FAILURE(expectNotice(kOnlinePasteRefusedKey));
    }

    // ----- the tester upload: the question, the rows of Options and the nickname field -----

    namespace {

        /// A page that can post and has nothing to say: the component runs, no match is posted
        class QuietPoster final : public IWebPoster {
        public:
            [[nodiscard]] bool Available() const override {
                return true;
            }
            std::expected<WebPostId, String> Start(StringView /*path*/, StringView /*body*/) override {
                return WebPostId{1};
            }
            WebPostResult Poll(WebPostId /*id*/) override {
                return {WebPostStatus::Done, 200};
            }
        };

    }  // namespace

    class MahjongUploadAllocTest : public MahjongOnlineTableAllocTest {
    protected:
        void SetUp() override {
            _prefsFolder = BECore::Tests::TestTempDirectory("bagi-mahjong-upload-alloc-prefs");
            BECore::Tests::MakeEmptyDirectory(_prefsFolder);
            MahjongOnlineTableAllocTest::SetUp();
            MahjongUploadComponent::Overrides& overrides = MahjongUploadComponent::TestOverrides();
            overrides.poster = &_poster;
            overrides.folder = _prefsFolder;
            overrides.remembered = true;
        }

        void TearDown() override {
            MahjongUploadComponent::TestOverrides() = {};
            MahjongOnlineTableAllocTest::TearDown();
            BECore::Tests::RemoveDirectory(_prefsFolder);
        }

        /// The page `Options` up over the table after the question was answered with Send
        void OpenOptionsAnswered() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->CloseSetup();
            Draw();
            Draw();
            ASSERT_TRUE(Require(MahjongUploadComponent::GetActive()).IsConsentShown());
            Require(MahjongUploadComponent::GetActive()).Choose(UploadConsent::Granted);
            _game->OpenOptions();
            Draw();
            ASSERT_TRUE(OnScreen("Options", "UploadSend"));
        }

        QuietPoster _poster;
        Path _prefsFolder;
    };

    TEST_F(MahjongUploadAllocTest, TheQuestionOfTheConsentAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        ASSERT_TRUE(StepUntil([&] { return _game->GetSession().ActorIsPerson(); }));  // the question does not stop the computers
        Draw();
        Draw();
        const MahjongUploadComponent& upload = Require(MahjongUploadComponent::GetActive());
        ASSERT_TRUE(upload.IsConsentShown());
        ExpectSteadyFrameInBothLanguages();
        EXPECT_TRUE(upload.IsConsentShown());
        EXPECT_TRUE(_game->GetSession().ActorIsPerson());
    }

    TEST_F(MahjongUploadAllocTest, TheRowsOfOptionsWithNoNicknameAndWithOneAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenOptionsAnswered());
        ExpectSteadyFrameInBothLanguages("no nickname");
        EXPECT_TRUE(OnScreen("Options", "UploadSend"));
        Require(MahjongUploadComponent::GetActive()).SetNickname("Anna");
        Draw();
        ExpectSteadyFrameInBothLanguages("a nickname");
        EXPECT_TRUE(OnScreen("Options", "UploadSend"));
        Require(MahjongUploadComponent::GetActive()).Choose(UploadConsent::Declined);
        Draw();
        ExpectSteadyFrameInBothLanguages("declined");
        EXPECT_TRUE(OnScreen("Options", "UploadSend"));
    }

    TEST_F(MahjongUploadAllocTest, TheNicknameFieldBeingTypedIntoAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenOptionsAnswered());
        ASSERT_TRUE(ClickElement("Options", "NicknameField"));
        Draw();
        ASSERT_NE(Require(Canvas("Options")).GetTextFocus(), nullptr);
        ExpectSteadyFrameInBothLanguages("empty");
        EXPECT_NE(Require(Canvas("Options")).GetTextFocus(), nullptr);
        ASSERT_TRUE(CoreManager::GetUIInput().GetTextInput().DispatchText("Anna"));
        Draw();
        ExpectSteadyFrameInBothLanguages("typed, not kept yet");
        EXPECT_NE(Require(Canvas("Options")).GetTextFocus(), nullptr);
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheRoomsPageWithAListAndWithNoneAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineRooms");
        Draw();
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }));
        Frame();
        ASSERT_TRUE(OnScreen("Online", "OnlineRoomsHost")) << "no room is open";
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Rooms, "Online", "OnlineRoomsHost"));

        // Four open rooms: three rows and the page button
        for (const char* name : {"Hanna", "Ivo", "Jan", "Kai"}) {
            _others.push_back(MakeUnique<HubPlayer>(_world));
            HubPlayer& host = *_others.back();
            OnlineRoomOptions options{kShortMatchHands, kMinLevel};
            options.isPublic = true;
            ASSERT_TRUE(host.Client().Host(kUrl, name, options));
            ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }));
        }
        ASSERT_TRUE(ClickElement("Online", "OnlineRefresh"));
        ASSERT_TRUE(PumpUntil([&] { return !_game->GetOnline().Rooms().pending; }));
        Frame();
        Frame();
        ASSERT_TRUE(OnScreen("Online", "OnlineMore"));
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyPage(OnlinePage::Rooms, "Online", "OnlineRoomRow2"));
        EXPECT_TRUE(OnScreen("Online", "OnlineMore"));
    }

    /// The tutorial over the table: its facts are made again only when their key moved, so a step that is read, one that asks for a
    /// move and one that watches the computers cost nothing in a steady frame
    class MahjongTutorialAllocTest : public SteadyFrameChecks<MahjongTutorialSceneBase> {
    protected:
        void ExpectSteadyStep(const char* id) {
            ExpectSteadyFrameInBothLanguages(id);
            EXPECT_EQ(State().step, id);
            EXPECT_EQ(State().phase, "active") << id;
        }
    };

    TEST_F(MahjongTutorialAllocTest, TheOfferAStepThatIsReadAndOneThatAsksForAMoveAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(ShowTheOffer());
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyStep("offer"));
        ASSERT_TRUE(ClickPlateButton("TutorialNext"));
        ASSERT_NO_FATAL_FAILURE(FramesUntilActive("welcome"));
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyStep("welcome"));
        Walk("draw");
        ASSERT_NO_FATAL_FAILURE(ExpectSteadyStep("draw"));
    }

    /// The measured frames are those of one pause of the computers, begun by an action of theirs inside the step
    TEST_F(MahjongTutorialAllocTest, AStepThatWatchesTheComputersAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(BeginByTheOffer());
        Walk("others");
        const TableSession& session = _game->GetSession();
        const uint64_t entered = session.Version();
        for (int frame = 0; frame < kMostFrames && session.Version() == entered; ++frame) {
            SteadyFrame();
        }
        const uint64_t version = session.Version();
        ASSERT_NE(version, entered);

        ExpectSteadyFrames("others");

        EXPECT_EQ(session.Version(), version) << "the pause of the computers is over";
        EXPECT_EQ(State().step, "others");
    }

    // ----- the screen Statistics, over the numbers of a saved slot -----

    class MahjongStatsAllocTest : public MahjongTableAllocTest {
    protected:
        void SetUp() override {
            _folder = BECore::Tests::TestTempDirectory("bagi-mahjong-stats-alloc");
            BECore::Tests::MakeEmptyDirectory(_folder);
            BECore::Tests::WriteFile(_folder / "stats.save", BECore::Tests::ReadFile(Path(__FILE__).Parent() / "golden" / "stats" / "stats.save"));
            SetMatchSaveDirectory(_folder);
            MahjongTableAllocTest::SetUp();
        }

        void TearDown() override {
            MahjongTableAllocTest::TearDown();
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        Path _folder;
    };

    TEST_F(MahjongStatsAllocTest, EveryPageOfTheStatisticsAndTheQuestionAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        _game->CloseSetup();
        ASSERT_TRUE(_game->OpenStats());
        _game->GetStatsScreen().ToggleSource(_game->GetStats());  // the online list has a page of every section
        for (const StatsSection section : EnumUtils<StatsSection>::Values()) {
            SCOPED_TRACE(EnumUtils<StatsSection>::ToString(section).data());
            Draw();
            ExpectSteadyScreen("Stats", "Title");
            _game->GetStatsScreen().StepPage(_game->GetStats(), 1);
        }
        _game->GetStatsScreen().AskReset(_game->GetStats());
        Draw();
        ExpectSteadyScreen("Stats", "StatsErase");
    }

    // ----- the home screen, the root of the menus, over the same save folder -----

    class MahjongHomeAllocTest : public MahjongStatsAllocTest {
    protected:
        void OpenHome() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->OpenHome();
            Draw();
            ASSERT_TRUE(_game->IsHomeOpen());
        }

        void Press(const char* node, const char* element) {
            SettleTransitions();
            ASSERT_TRUE(ClickElement(node, element)) << node << " " << element;
            Draw();
        }
    };

    TEST_F(MahjongHomeAllocTest, HomeOverAMatchAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenHome());
        EXPECT_FALSE(_game->CanContinue());

        ExpectSteadyScreen("Home", "HomePlay");
    }

    TEST_F(MahjongHomeAllocTest, HomeWithAMatchToContinueAllocatesNothingInTheWholeFrame) {
        {
            IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
            ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
            saver->FlushSave();
        }
        _game->Start();
        Draw();
        ASSERT_TRUE(_game->CanContinue());

        ExpectSteadyScreen("Home", "HomeContinue");
    }

    TEST_F(MahjongHomeAllocTest, TheFormOpenedFromHomeAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenHome());
        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeSetup"));

        ExpectSteadyScreen("Setup", "SetupClose");
    }

    TEST_F(MahjongHomeAllocTest, OptionsAndStatisticsOpenedFromHomeAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenHome());
        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeOptions"));
        ExpectSteadyScreen("Options", "Back");
        _game->CloseOptions();
        Draw();
        ASSERT_TRUE(_game->IsHomeOpen());

        ASSERT_NO_FATAL_FAILURE(Press("Home", "HomeStats"));
        ASSERT_TRUE(_game->IsStatsOpen());
        ExpectSteadyScreen("Stats", "Title");
    }

    /// Home over the 3D table that turns: the stage is forced on (the renderer of the tests has no GPU device) with the 3D components asleep, as
    /// `MahjongHomeStageTest` keeps them, since the engine logs an error at each 3D draw without a device
    class MahjongHomeStageAllocTest : public MahjongHomeAllocTest {
    protected:
        void TearDown() override {
            CoreManager::GetFrameDemand().SetLowPower(false);
            CoreManager::GetFrameDemand().Reset();
            SetHomeStageForced(std::nullopt);
            MahjongHomeAllocTest::TearDown();
        }

        IntrusivePtr<SceneNode> StageNode(const char* name) const {
            Scene* scene = TableScene();
            return scene != nullptr ? FindNodeBelow(scene->GetRootNode(), PoolString::Intern(name)) : IntrusivePtr<SceneNode>();
        }

        void OpenHomeOverTheStage() {
            Scene* scene = TableScene();
            ASSERT_NE(scene, nullptr);
            KeepTheStage3DAsleep(*scene);
            // The decorative loop is held only on demand; the tests' default pacing (always) never holds it
            CoreManager::GetFrameDemand().Reset();
            CoreManager::GetFrameDemand().Configure({.mode = FramePacingMode::OnDemand});
            SetHomeStageForced(true);
            ASSERT_NO_FATAL_FAILURE(OpenHome());
            SteadyFrame();  // the update that follows the draw switches the stage on
            SteadyFrame();
            const IntrusivePtr<SceneNode> root = StageNode("HomeStage3D");
            ASSERT_TRUE(root && root->IsVisible()) << "the stage is on";
        }

        /// The yaw of `TableTurn` in degrees, as the node holds it
        float YawNow() const {
            return YawDegreesOf(TransformOf("TableTurn").GetRotation());
        }

        /// The scale of `TablePitch`: the entrance's
        float ScaleNow() const {
            return TransformOf("TablePitch").GetScale().x;
        }

        TransformComponent& TransformOf(const char* name) const {
            const IntrusivePtr<SceneNode> node = StageNode(name);
            EXPECT_TRUE(node) << name;
            return Require(node ? node->GetComponent<TransformComponent>().Get() : nullptr);
        }

        void RunFrames(float seconds) {
            for (int frames = static_cast<int>(seconds / kStepSeconds); frames > 0; --frames) {
                SteadyFrame();
            }
        }
    };

    TEST_F(MahjongHomeStageAllocTest, HomeWithTheTurningTableAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOverTheStage());
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        ASSERT_NE(stage, nullptr);

        // At rest first: with the decorative loop held (low power, or the idle limit) the table stands, and a steady frame costs what a still Home's does
        CoreManager::GetFrameDemand().SetLowPower(true);
        RunFrames(kAutoTurnPauseSeconds + 1.0f);
        const float restYaw = YawNow();
        ExpectSteadyScreen("Home", "HomePlay");
        EXPECT_EQ(YawNow(), restYaw) << "a held loop turns nothing";
        CoreManager::GetFrameDemand().SetLowPower(false);

        // By itself: past the pause after the last touch the table turns in every measured frame
        RunFrames(kAutoTurnPauseSeconds + 1.0f);
        const float turningYaw = YawNow();
        ExpectSteadyScreen("Home", "HomePlay");
        EXPECT_GT(std::abs(YawNow() - turningYaw), 1.0f) << "a case that turns nothing proves nothing";

        // A drag held: each frame moves the yaw and writes the pose
        stage->BeginDrag();
        for (int frame = 0; frame < kWarmUpFrames; ++frame) {
            stage->DragBy(1.0f, 0.0f);
            SteadyFrame();
        }
        const float draggedYaw = YawNow();
        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        AllocTracker::ResetZoneStats();
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        for (int frame = 0; frame < kMeasuredFrames; ++frame) {
            stage->DragBy(1.0f, 0.0f);
            SteadyFrame();
        }
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;
        const String rows = allocations == 0 ? String() : AllocationRows();
        EXPECT_EQ(allocations, 0u) << "a drag" << rows.c_str();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << "a drag";
        EXPECT_FALSE(_renderer->calls.empty()) << "a drag";
        EXPECT_GT(std::abs(YawNow() - draggedYaw), 1.0f) << "the drag turned the table";
        stage->EndDrag();
    }

    /// The entrance runs 0.7 s; the frames before the measured ones (the two that switch the stage on, Home's own show, the warm-up) and the measured ones end inside it, so
    /// every measured frame moves the table's scale
    TEST_F(MahjongHomeStageAllocTest, HomeWhileTheTableEntersAllocatesNothingInTheWholeFrame) {
        constexpr int kShowFrames = 12;
        constexpr int kEnteringFrames = 24;
        static_assert((2 + kShowFrames + kEnteringFrames) * kStepSeconds < kEntranceSeconds);
        ASSERT_NO_FATAL_FAILURE(OpenHomeOverTheStage());
        ASSERT_LT(ScaleNow(), 1.0f) << "the entrance began with the stage";
        for (int frame = 0; frame < kShowFrames; ++frame) {
            SteadyFrame();  // Home's own show and the lists getting their capacity
        }
        const float scale = ScaleNow();
        ExpectNoAllocationsInFrames(kEnteringFrames, "the entrance");
        EXPECT_GT(ScaleNow(), scale) << "a case that moves nothing proves nothing";
        EXPECT_LT(ScaleNow(), 1.0f) << "the entrance was still running in the last measured frame";
    }

    /// A theme switched while Home is up: the backdrop's tint is written once at the next update, the frames after it allocate nothing
    TEST_F(MahjongHomeStageAllocTest, HomeAfterASwitchOfTheThemeAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenHomeOverTheStage());
        RunFrames(kEntranceSeconds + 0.2f);
        const IntrusivePtr<SceneNode> backdrop = StageNode("HomeBackdrop3D");
        ASSERT_TRUE(backdrop);
        const Color before = Require(backdrop->GetComponent<MeshRendererComponent>().Get())._material.tint;
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        for (int frame = 0; frame < kWarmUpFrames; ++frame) {
            SteadyFrame();  // the update that follows the switch writes the tint, the draw after it shows it
        }
        const Color after = Require(backdrop->GetComponent<MeshRendererComponent>().Get())._material.tint;
        EXPECT_FALSE(SameColor(after, before)) << "the tint followed the theme: a case that writes nothing proves nothing";
        EXPECT_TRUE(SameColor(after, MakeTablePalette(CoreManager::GetUIThemes()).stageBackdrop));
        ExpectSteadyScreen("Home", "HomePlay");
    }

    /// A burst of the table: an emitter fills its lists at the burst, so the frames after the first one of a burst cost nothing while it
    /// lives, and neither do the emitters it leaves idle
    class MahjongBurstsAllocTest : public SteadyFrameChecks<MahjongTableTestBase> {
    protected:
        /// Frames after the first one of the burst, in which the screens finish the motion the action began
        static constexpr int kFramesIntoTheBurst = 15;
        /// With the frames before them they end while particles of the burst still live
        static constexpr int kFramesOfTheBurst = 20;
        /// Longer than any particle of the table lives
        static constexpr int kFramesToDie = static_cast<int>(2.0f / kStepSeconds);

        [[nodiscard]] size_t LiveParticles() const {
            size_t live = 0;
            if (const auto bursts = BurstsNodeOf(TableScene())) {
                for (const auto& child : bursts->GetChildren()) {
                    if (const auto emitter = child->GetComponent<ParticleEmitterComponent>()) {
                        live += emitter->GetLiveCount();
                    }
                }
            }
            return live;
        }
    };

    TEST_F(MahjongBurstsAllocTest, ABurstAliveAndTheEmittersItLeavesIdleAllocateNothingInTheWholeFrame) {
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat0] = "Rd Rd Rd 1p 2p 3p 4s 5s 6s 7m 8m 9m Ew";
        spec.live = "Rd";
        ASSERT_NO_FATAL_FAILURE(StartWith(kDefaultSeatSetup, MakeModel(spec)));
        SettleTransitions();
        ASSERT_TRUE(_game->GetMatch().Hand().Apply(kSeat0, HandAction::MakeConcealedKong(T("Rd"))).has_value());
        MarkChangedAndDraw();
        ASSERT_GT(LiveParticles(), 0u);

        for (int frame = 0; frame < kFramesIntoTheBurst; ++frame) {
            SteadyFrame();
        }
        ExpectNoAllocationsInFrames(kFramesOfTheBurst, "a burst alive");
        ASSERT_GT(LiveParticles(), 0u) << "the burst died before the measured frames ended";

        // The frame in which the last particle dies is not measured: the recorder moves its lists between the draws when one is gone
        for (int frame = 0; frame < kFramesToDie && LiveParticles() > 0; ++frame) {
            SteadyFrame();
        }
        ASSERT_EQ(LiveParticles(), 0u);
        ExpectSteadyFrames("after the burst");
    }

}  // namespace BECore::Mahjong::Tests

#endif
