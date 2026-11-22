#include <BECore/Clipboard/FakeClipboard.h>
#include <BECore/Profiler/Alloc/AllocTracker.h>
#include <Mahjong/Components/MahjongHintsComponent.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Components/MahjongOnlineComponent.h>
#include <Mahjong/Components/MahjongUploadComponent.h>
#include <Mahjong/Table/Coach.h>
#include <Mahjong/Table/ReviewPage.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/TableLayoutPoll.h>
#include <Mahjong/UploadPrefs.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/ShippedTableLayout.h>

#if BE_PROFILER_ALLOC

namespace BECore::Mahjong::Tests {

    namespace {

        /// Computer steps played before the draws: the pile and the melds have tiles, so their lists are not empty
        constexpr int kStepsIntoTheHand = 24;

        /// Moves the engine clock past `kTableLayoutPollSeconds` (one `Advance` is clamped to a frame's longest time)
        void StepPastThePoll() {
            const int frames = static_cast<int>(kTableLayoutPollSeconds / Time::kMaxFrameTime) + 1;
            for (int frame = 0; frame < frames; ++frame) {
                CoreManager::GetTime().Advance(Time::kMaxFrameTime);
            }
        }

    }  // namespace

    class MahjongTableAllocTest : public MahjongTableTestBase {};

    TEST_F(MahjongTableAllocTest, ATableDrawnAgainUnchangedAllocatesNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        for (int step = 0; step < kStepsIntoTheHand && _game->GetSession().GetPhase() == SessionPhase::Playing; ++step) {
            ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        }
        ASSERT_FALSE(_game->GetMatch().Hand().Discards().empty());
        Draw();
        Draw();  // both snapshots have been filled once: from here on their lists have the capacity they need

        _renderer->ClearCalls();
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        _table->OnDraw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
        EXPECT_FALSE(_renderer->calls.empty());
    }

    /// The look at `config/TableLayout.xml` on the engine clock. The test environment has no game config (`config/` is not mounted), so
    /// the look ends at `HasConfig`: this holds the clock and the due check only; the pieces of a look that finds the file are
    /// `ThePiecesOfALookAtAnUnchangedTableLayoutFileAllocateNothing`.
    TEST_F(MahjongTableAllocTest, AFrameThatIsDueForTheTableLayoutLookAllocatesNothingWithNoGameConfig) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        ASSERT_FALSE(CoreManager::GetConfigManager().HasConfig("TableLayout"_intern));
        Draw();
        Draw();
        StepPastThePoll();
        Draw();  // the look, and its first draw with the new clock

        StepPastThePoll();
        _renderer->ClearCalls();  // the recorder keeps its storage only across ClearCalls: without it the copies of the calls are counted
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        _table->OnDraw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
    }

    /// What a look does once the file is found, piece by piece on the shipped document (the component's own look needs the game config,
    /// which a test has not): the fingerprint, the checks of the poll and the question to the file system on a kept path, the file
    /// there or not.
    TEST(TableLayoutPollAllocTest, ThePiecesOfALookAtAnUnchangedTableLayoutFileAllocateNothing) {
        pugi::xml_document document;
        ASSERT_TRUE(LoadShippedTableLayoutDocument(document));
        const std::filesystem::path present = ShippedTableLayoutFile();
        const std::filesystem::path missing = present.parent_path() / "NoSuchTableLayout.xml";
        std::error_code error;
        const TableLayoutPoll::Stamp stamp = std::filesystem::last_write_time(present, error);
        ASSERT_FALSE(error);

        TableLayoutPoll poll;
        poll.Begin(0.0);
        poll.KeepStamp(stamp);
        poll.KeepPrint(FingerprintOfXml(document.document_element()));

        double now = 0.0;
        bool due = false;
        bool newStamp = true;
        bool moved = true;
        bool presentFailed = false;
        bool missingFailed = false;
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        for (int look = 0; look < 8; ++look) {
            now += static_cast<double>(kTableLayoutPollSeconds);
            due = poll.Due(now, kTableLayoutPollSeconds);
            const TableLayoutPoll::Stamp seen = std::filesystem::last_write_time(present, error);
            presentFailed = static_cast<bool>(error);
            newStamp = poll.StampIsNew(presentFailed ? std::nullopt : Optional<TableLayoutPoll::Stamp>(seen));
            moved = poll.DocumentMoved(FingerprintOfXml(document.document_element()));
            std::filesystem::last_write_time(missing, error);
            missingFailed = static_cast<bool>(error);
        }
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
        EXPECT_TRUE(due);
        EXPECT_FALSE(presentFailed);
        EXPECT_TRUE(missingFailed);
        EXPECT_FALSE(newStamp);
        EXPECT_FALSE(moved);
    }

    /// The seat plates and the centre panel are meshed (`UIBoxMesh`) into the scratch lists of the component at the scale of the window: once the lists have their capacity, a draw allocates
    /// nothing whichever plate has the turn tint and frame (`MahjongTableUiTest` holds that the capacity stays equal in a build without the counter).
    TEST_F(MahjongTableAllocTest, ThePanelsMeshedAtAnotherScaleAllocateNothingOnceTheTurnHasMoved) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        SetWindow(*_renderer, MakePhoneWindow(915.0f, 330.0f, 2.6f));
        Draw();
        Draw();
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        Draw();

        _renderer->ClearCalls();
        const MahjongTableComponent::PanelScratch capacity = _table->PanelScratchCapacity();
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        _table->OnDraw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
        EXPECT_EQ(_table->PanelScratchCapacity(), capacity);
        EXPECT_FALSE(_renderer->calls.empty());
    }

    /// The regions reach every canvas of the table; once they are there, a frame in each shape, the phone profile among them, allocates
    /// nothing (`Set` of an equal rectangle, and the comparison with the published list, keep the heap out).
    TEST_F(MahjongTableAllocTest, TheTablesRegionsOnTheCanvasesAllocateNothingInASteadyFrameInEveryShape) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        const MatrixWindow windows[] = {DesignWindowOf(TableShape::Landscape), DesignWindowOf(TableShape::Portrait), DesignWindowOf(TableShape::Narrow), DesignWindowOf(TableShape::Wide),
                                        MakePhoneWindow(915.0f, 330.0f, 2.6f)};
        for (const MatrixWindow& window : windows) {
            SetWindow(*_renderer, window);
            Draw();
            Draw();
            Draw();
            ASSERT_FALSE(Canvas("Hud")->GetRegions().IsEmpty()) << window.label.c_str();

            const uint64_t before = AllocTracker::GetThreadCounters().count;
            Draw();
            const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;
            EXPECT_EQ(allocations, 0u) << window.label.c_str();
        }
    }

    TEST_F(MahjongTableAllocTest, ThePointerAtRestOnATileAllocatesNothing) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        for (int step = 0; step < kStepsIntoTheHand && _game->GetSession().GetPhase() == SessionPhase::Playing; ++step) {
            ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        }
        Draw();
        const auto discard = std::find_if(_table->GetLayout().slots.begin(), _table->GetLayout().slots.end(), [](const TileSlot& slot) { return slot.role == SlotRole::DiscardTile; });
        ASSERT_NE(discard, _table->GetLayout().slots.end());
        HoverAt(discard->rect.x + discard->rect.w * 0.5f, discard->rect.y + discard->rect.h * 0.5f);
        Draw();
        Draw();  // the name is worded and the plate placed; from here on nothing changes
        ASSERT_TRUE(OnScreen("TileHover", "TileHoverPlate"));

        _renderer->ClearCalls();
        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        _table->OnDraw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
    }

    /// The whole frame (every node of the scene, not only the table) on a person's turn, with the card of the advice up: the buttons
    /// on offer are made again only when the session moved (`LegalActions` allocates)
    TEST_F(MahjongTableAllocTest, APersonsTurnWithTheCardOfTheAdviceUpAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        for (int step = 0; step < kStepsIntoTheHand && _game->GetSession().GetPhase() == SessionPhase::Playing; ++step) {
            if (!_game->GetSession().StepComputer().has_value()) {
                break;  // the person is to act
            }
        }
        ASSERT_EQ(_game->GetSeats()[static_cast<size_t>(_game->GetSession().Actor())], SeatKind::Person);
        _game->SetHintsMode(HintsMode::Coach);  // the switch on in Coach puts the advice on the card
        Draw();
        EmitAction("MahjongHintAdvice");
        Draw();
        Draw();
        ASSERT_TRUE(OnScreen("HintsWhy", "CoachCard"));

        const uint64_t before = AllocTracker::GetThreadCounters().count;
        Draw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
    }

    /// The coach's note up on the person's next turn (the computers moved after the person's differing discard): the words are published
    /// once, and the whole frame of every node after that allocates nothing and moves no variable.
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

        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        Draw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
        EXPECT_TRUE(OnScreen("HintsWhy", "CoachCard"));
    }

    /// The score table with the tally row up: after the words are published, a frame allocates nothing.
    TEST_F(MahjongTableAllocTest, TheScoreTableWithTheTallyRowUpAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Coach);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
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
        ASSERT_GT(_game->GetCoach().MatchTally().moves, 0);
        Draw();
        Draw();
        ASSERT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        ASSERT_FALSE(Var("handOverCoach").empty());

        const uint64_t version = CoreManager::GetUIVars().GetVersion();
        const uint64_t before = AllocTracker::GetThreadCounters().count;
        Draw();
        const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;

        EXPECT_EQ(allocations, 0u);
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version);
        EXPECT_TRUE(OnScreen("HandOver", "HandCoachRow"));
    }

    /// The review of the hand over: after the page is published (the words, the pictures and the card), a frame allocates nothing, on the first
    /// page and on the last, in both languages.
    TEST_F(MahjongTableAllocTest, TheReviewOfAHandAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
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
        _game->OpenReview();
        ASSERT_TRUE(_game->IsReviewOpen());
        const int lastPage = ReviewPageCount(*_game->GetReview()) - 1;
        for (const char* language : {"en", "ru"}) {
            ASSERT_TRUE(_game->SetLanguage(PoolString::Intern(language)));
            for (int page : {0, lastPage}) {
                while (MahjongHudComponent::GetActive()->CurrentReviewPage() < page) {
                    EmitAction("MahjongReviewNext");
                }
                Draw();
                Draw();
                Draw();  // the page is published; from here on nothing changes
                ASSERT_TRUE(OnScreen("Review", "ReviewHand0"));
                const uint64_t version = CoreManager::GetUIVars().GetVersion();
                const uint64_t before = AllocTracker::GetThreadCounters().count;
                Draw();
                const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;
                EXPECT_EQ(allocations, 0u) << language << " page " << page;
                EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << language << " page " << page;
            }
        }
    }

    /// The table of a room: the display pair is made again only when the client's version moved (`SyncOnlineTable`), the buttons and the
    /// keeps-waiting bars only when the display session moved, the words only when the session, the language or the client moved. A
    /// frame is the draw of every node; the update of the scene (the client's own work) is not part of it.
    class MahjongOnlineTableAllocTest : public MahjongOnlineTableTestBase {
    protected:
        /// Settles with three draws, then counts the fourth, in each language: no allocation and no `UIVars` change.
        void ExpectSteadyFrameInBothLanguages() {
            for (const char* language : {"en", "ru"}) {
                ASSERT_TRUE(_game->SetLanguage(PoolString::Intern(language)));
                Draw();
                Draw();
                Draw();  // the words of the language are published; from here on nothing changes
                const uint64_t version = CoreManager::GetUIVars().GetVersion();
                const uint64_t before = AllocTracker::GetThreadCounters().count;
                Draw();
                const uint64_t allocations = AllocTracker::GetThreadCounters().count - before;
                EXPECT_EQ(allocations, 0u) << language;
                EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << language;
            }
            ASSERT_TRUE(_game->SetLanguage("en"_intern));
        }
    };

    TEST_F(MahjongOnlineTableAllocTest, APersonsTurnInARoomAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }, false));
        ASSERT_TRUE(_game->IsOnlineTable());
        ExpectSteadyFrameInBothLanguages();
    }

    // The room that allows hints (the host's choice): the player's mode decides what is up at his turn.
    TEST_F(MahjongOnlineTableAllocTest, APersonsTurnInARoomWithHintsAndTheLineOfTheRoomAllocatesNothingInTheWholeFrame) {
        _game->SetHintsMode(HintsMode::Hints);
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3, true));
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        Draw();
        ASSERT_TRUE(_game->HintsActive());
        ASSERT_TRUE(OnScreen("Hints", "RoomHintsText"));  // the waiting row, the marks and the line
        ExpectSteadyFrameInBothLanguages();

        EmitAction("MahjongHintAdvice");  // the sentence takes the place of the line
        Draw();
        ASSERT_TRUE(OnScreen("Hints", "AdviceText"));
        ExpectSteadyFrameInBothLanguages();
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
    }

    TEST_F(MahjongOnlineTableAllocTest, AClaimWindowInARoomAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Pass) && Hand().GetPhase() == Phase::Claim; }, false));
        Draw();
        ASSERT_TRUE(_table->GetButtons()[ButtonKind::Pass].shown);
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongOnlineTableAllocTest, TheHandOverPlateAndTheReadyCheckOfARoomAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::HandOver; }));
        Frame();
        ASSERT_TRUE(OnScreen("HandOverAction", "NextHand"));
        ExpectSteadyFrameInBothLanguages();

        // The own flag set: the plate says how many have read it
        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        const Seat viewer = Viewer();
        ASSERT_TRUE(PumpUntil([&] { return Table().ready[static_cast<size_t>(viewer)]; }));
        Frame();
        ASSERT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        ExpectSteadyFrameInBothLanguages();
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
    }

    /// The online screens (`Components/MahjongOnlineComponent`: the pages `Menu`, `Host`, `Join`, `Entry` and `Lobby` of the panel over `Setup`): a page drawn again with nothing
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

        /// The panel shows the lobby of the room the game's client is in.
        void ExpectTheLobby(const char* element) {
            Frame();
            Frame();
            ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().Page(), OnlinePage::Lobby);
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
        ASSERT_TRUE(OnScreen("Online", "OnlineMenuHost"));
        ExpectSteadyFrameInBothLanguages();

        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_TRUE(OnScreen("Online", "OnlineCreate"));
        ExpectSteadyFrameInBothLanguages();

        EmitAction("MahjongOnlineClose");
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
        Draw();
        EmitAction("MahjongOnlineJoin");
        Draw();
        ASSERT_TRUE(OnScreen("Online", "OnlineEnter"));
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheNamePadAndTheCodePadAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineJoin");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineName"));
        Draw();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().Page(), OnlinePage::Entry);
        ASSERT_TRUE(OnScreen("OnlineEntry", "PadKey0"));
        ExpectSteadyFrameInBothLanguages();

        EmitAction("MahjongOnlineDone");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCode"));
        Draw();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().Page(), OnlinePage::Entry);
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheWaitingRoomOfTheHostAndOfAGuestAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCreate"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineStart"));
        ExpectSteadyFrameInBothLanguages();

        // A guest: the client leaves and joins the room of another person
        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Idle; }));
        const String code = HostElsewhere();
        ASSERT_TRUE(_game->GetOnline().Join(kUrl, code, "Cy"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }));
        ASSERT_NO_FATAL_FAILURE(ExpectTheLobby("OnlineWaiting"));
        ExpectSteadyFrameInBothLanguages();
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
        ExpectSteadyFrameInBothLanguages();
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
        ExpectSteadyFrameInBothLanguages();

        ASSERT_TRUE(ClickElement("Online", "OnlineCopy"));
        Frame();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().CopyState(), OnlineCopyState::Copied);
        ExpectSteadyFrameInBothLanguages();

        clipboard->SetRefuse(true);
        ASSERT_TRUE(ClickElement("Online", "OnlineCopy"));
        Frame();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().CopyState(), OnlineCopyState::Failed);
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheCodePadWithAPasteNoteUpAllocatesNothingInTheWholeFrame) {
        const IntrusivePtr<FakeClipboard> clipboard = New<FakeClipboard>("no code in here");
        const ScopedClipboardBackend scope(clipboard);
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineJoin");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCode"));
        Draw();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().Page(), OnlinePage::Entry);
        ASSERT_TRUE(OnScreen("OnlineEntry", "EntryPaste"));
        ExpectSteadyFrameInBothLanguages();

        // A text with no code from the paste key: the note stands under the value
        ASSERT_TRUE(ClickElement("OnlineEntry", "EntryPaste"));
        CoreManager::GetClipboard().Update();
        Frame();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().PasteNote(), OnlinePasteNote::NotACode);
        ASSERT_TRUE(OnScreen("OnlineEntry", "EntryNote"));
        ExpectSteadyFrameInBothLanguages();

        // The other two notes
        clipboard->SetContent("");
        ASSERT_TRUE(ClickElement("OnlineEntry", "EntryPaste"));
        CoreManager::GetClipboard().Update();
        Frame();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().PasteNote(), OnlinePasteNote::Empty);
        ExpectSteadyFrameInBothLanguages();
        clipboard->SetRefuse(true);
        ASSERT_TRUE(ClickElement("OnlineEntry", "EntryPaste"));
        CoreManager::GetClipboard().Update();
        Frame();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().PasteNote(), OnlinePasteNote::Refused);
        ExpectSteadyFrameInBothLanguages();
    }

    // ----- the tester upload: the question, the rows of Options and the pad of the nickname -----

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
            std::filesystem::remove_all(_prefsFolder);
            std::filesystem::create_directories(_prefsFolder);
            MahjongOnlineTableAllocTest::SetUp();
            MahjongUploadComponent::Overrides& overrides = MahjongUploadComponent::TestOverrides();
            overrides.poster = &_poster;
            overrides.folder = _prefsFolder;
            overrides.remembered = true;
        }

        void TearDown() override {
            MahjongUploadComponent::TestOverrides() = {};
            MahjongOnlineTableAllocTest::TearDown();
            std::error_code error;
            std::filesystem::remove_all(_prefsFolder, error);
        }

        /// The page `Options` up over the table after the question was answered with Send
        void OpenOptionsAnswered() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->CloseSetup();
            Draw();
            Draw();
            ASSERT_TRUE(MahjongUploadComponent::GetActive()->IsConsentShown());
            MahjongUploadComponent::GetActive()->Choose(UploadConsent::Granted);
            _game->OpenOptions();
            Draw();
            ASSERT_TRUE(OnScreen("Options", "UploadSend"));
        }

        QuietPoster _poster;
        std::filesystem::path _prefsFolder;
    };

    TEST_F(MahjongUploadAllocTest, TheQuestionOfTheConsentAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        Draw();
        ASSERT_TRUE(MahjongUploadComponent::GetActive()->IsConsentShown());
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongUploadAllocTest, TheRowsOfOptionsWithNoNicknameAndWithOneAllocateNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenOptionsAnswered());
        ExpectSteadyFrameInBothLanguages();
        MahjongUploadComponent::GetActive()->SetNickname("Anna");
        Draw();
        ExpectSteadyFrameInBothLanguages();
        MahjongUploadComponent::GetActive()->Choose(UploadConsent::Declined);
        Draw();
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongUploadAllocTest, ThePadOfTheNicknameAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenOptionsAnswered());
        ASSERT_TRUE(ClickElement("Options", "NicknameField"));
        Draw();
        ASSERT_TRUE(OnScreen("OnlineEntry", "PadKey0"));
        ASSERT_TRUE(MahjongOnlineComponent::GetActive()->IsNicknameEntryOpen());
        ExpectSteadyFrameInBothLanguages();
        EmitAction("MahjongOnlineKey", "0");
        Draw();
        ExpectSteadyFrameInBothLanguages();
    }

    TEST_F(MahjongOnlineScreensAllocTest, TheRoomsPageWithAListAndWithNoneAllocatesNothingInTheWholeFrame) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EmitAction("MahjongOnlineRooms");
        Draw();
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }));
        Frame();
        ASSERT_EQ(MahjongOnlineComponent::GetActive()->Screens().Page(), OnlinePage::Rooms);
        ASSERT_TRUE(OnScreen("Online", "OnlineRoomsHost")) << "no room is open";
        ExpectSteadyFrameInBothLanguages();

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
        ASSERT_TRUE(OnScreen("Online", "OnlineRoomRow2"));
        ASSERT_TRUE(OnScreen("Online", "OnlineMore"));
        ExpectSteadyFrameInBothLanguages();
    }

}  // namespace BECore::Mahjong::Tests

#endif
