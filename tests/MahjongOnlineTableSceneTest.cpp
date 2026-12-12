#include <BECore/File/File.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Lifecycle/AppLifecycle.h>
#include <BECore/Lifecycle/LifecycleEvents.h>
#include <BECore/UI/UIImageComponent.h>
#include <BECore/UI/UIInputClicker.h>
#include <BECore/UI/UIVars.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <CoreSDL/SDLEvents.h>
#include <Games/GameText.h>
#include <Mahjong/Online/OnlineMirror.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Save/MatchSave.h>
#include <Mahjong/Save/MatchSaveStore.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/TileAtlas.h>
#include <Mahjong/Table/TileHover.h>
#include <Rooms/RoomProtocol.h>
#include <memory>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Tests {

    class MahjongOnlineTableSceneTest : public MahjongOnlineTableTestBase {
    protected:
        String Text(const char* node, const char* element) const {
            return DisplayText(Element(node, element));
        }

        /// Whether the button of the score table is disabled (the room's ready check).
        bool NextHandDisabled() const {
            const UIElement* button = Element("HandOverAction", "NextHand");
            const UIInputClicker* clicker = button != nullptr ? button->GetComponent<UIInputClicker>() : nullptr;
            return clicker != nullptr && clicker->disabled;
        }

        /// The room's name of the player at @p seat, as the lobby has it.
        String LobbyName(Seat seat) const {
            const String& name = _game->GetOnline().Lobby().seats[static_cast<size_t>(seat)].name;
            return String(name.c_str(), name.size());
        }

        /// Frames until the hand is over for the game's client: the others and the client itself play on (the first action of each list) and stop short of the first `next_hand`.
        bool PlayToHandOver() {
            return PlayUntil([&] { return _game->GetSession().GetPhase() == SessionPhase::HandOver; });
        }

        /// The tile an atlas cell shows face up; none for the back, the wall stack and anything else.
        static Optional<Tile> FaceOfCell(const Rect& source) {
            const int cell = static_cast<int>(source.y) / kCellHeight * kAtlasColumns + static_cast<int>(source.x) / kCellWidth;
            return cell < kTileIdCount ? Optional<Tile>(Tile(static_cast<uint8_t>(cell))) : std::nullopt;
        }

        /// **No peeking in the scene:** the faces of the hand slots of this frame's draw, by seat, set against what the server told this client and nothing else: while a hand is played
        /// its own tiles face up and no other seat's, once it is over the four hands of `result`.
        void ExpectNoPeeking() {
            const OnlineTable& table = Table();
            const Vector<DrawCall> calls = TileCalls();
            const TableLayout& layout = _table->GetLayout();
            ASSERT_EQ(calls.size(), layout.slots.size());
            Array<Vector<uint8_t>, kSeatCount> faces;
            for (size_t i = 0; i < calls.size(); ++i) {
                const TileSlot& slot = layout.slots[i];
                if (slot.role != SlotRole::HandTile || !calls[i].source.has_value()) {
                    continue;
                }
                if (const Optional<Tile> face = FaceOfCell(*calls[i].source)) {
                    faces[static_cast<size_t>(slot.seat)].push_back(face->Id());
                }
            }
            const auto idsOf = [](const Vector<Tile>& tiles) {
                Vector<uint8_t> ids;
                for (const Tile tile : tiles) {
                    ids.push_back(tile.Id());
                }
                std::sort(ids.begin(), ids.end());
                return ids;
            };
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                Vector<uint8_t>& drawn = faces[static_cast<size_t>(seat)];
                std::sort(drawn.begin(), drawn.end());
                Vector<uint8_t> allowed;
                if (table.phase != SessionPhase::Playing && table.result.has_value()) {
                    allowed = idsOf(table.result->seats[static_cast<size_t>(seat)].concealed);
                } else if (seat == table.seat) {
                    allowed = idsOf(table.hand);
                }
                EXPECT_EQ(drawn, allowed) << "seat " << seat << " phase " << static_cast<int>(table.phase) << " version " << table.version;
                (seat == table.seat ? _ownFacesSeen : _otherFacesSeen) += static_cast<int>(drawn.size());
            }
        }

        /// The game's client acts through the scene: the first action the server lists is clicked on its tile or its button, a `next_hand` on the button of the score table.
        /// Once per view.
        void ViewerActsThroughTheScene() {
            OnlineClient& client = _game->GetOnline();
            if (client.Stage() != OnlineStage::Game || Table().actions.empty() || Table().version == _viewerActed) {
                return;
            }
            _viewerActed = Table().version;
            const ControlAction& first = Table().actions.front();
            if (first.nextHand) {
                ClickElement("HandOverAction", "NextHand");
                return;
            }
            const HandAction& action = first.hand;
            if (action.kind == ActionKind::Discard) {
                const auto& held = Hand().GetHand(Viewer()).concealed;
                const auto found = eastl::find(held.begin(), held.end(), action.tile);
                ASSERT_NE(found, held.end());
                if (action.declareCalling) {
                    EmitAction(SpecOf(ButtonKind::Declare).action, SpecOf(ButtonKind::Declare).value);
                }
                ClickHandTile(static_cast<int>(found - held.begin()));
                return;
            }
            for (const ButtonKind kind : EnumUtils<ButtonKind>::Values()) {
                const ButtonState& button = _table->GetButtons()[kind];
                if (button.shown && button.action == action) {
                    EmitAction(SpecOf(kind).action, SpecOf(kind).value);
                    return;
                }
            }
            ADD_FAILURE() << "no button for the listed action of kind " << static_cast<int>(action.kind);
        }

        /// Frames in which everybody plays by the first action of their list (the game's client through the scene), with the no-peeking check of every frame, until @p done.
        template <typename Done>
        bool PlayThroughTheScene(Done done, int limit = kMatchFrames) {
            for (int count = 0; count < limit; ++count) {
                if (_game->GetOnline().Stage() == OnlineStage::Reconnecting) {
                    _viewerActed = 0;  // an action sent into the cut is lost: the same version is played again, as a person would
                }
                Frame();
                if (_game->IsOnlineTable()) {
                    ExpectNoPeeking();
                    if (::testing::Test::HasFatalFailure()) {
                        return false;
                    }
                }
                if (done()) {
                    return true;
                }
                for (const UniquePtr<HubPlayer>& other : _others) {
                    other->ActFirst();
                }
                ViewerActsThroughTheScene();
                if (::testing::Test::HasFatalFailure()) {
                    return false;
                }
            }
            return false;
        }

        /// The files of the save folder that hold the match, by name.
        Vector<Pair<String, String>> MatchSlot() const {
            Vector<Pair<String, String>> files;
            Vector<String> names;
            [[maybe_unused]] const auto walked = WalkDirectory(_folder, WalkMode::Folder, [&names](StringView entry, FileKind kind) {
                const String name(entry.data(), entry.size());
                if (kind == FileKind::File && name.find(String(kMatchSlot.data(), kMatchSlot.size())) != String::npos) {
                    names.push_back(name);
                }
                return true;
            });
            std::sort(names.begin(), names.end());
            for (const String& name : names) {
                files.emplace_back(name, BECore::Tests::ReadFile(_folder / name));
            }
            return files;
        }

        static constexpr int kMatchFrames = 40000;

        uint64_t _viewerActed = std::numeric_limits<uint64_t>::max();
        int _ownFacesSeen = 0;    // what `ExpectNoPeeking` has looked at: the check is no empty one
        int _otherFacesSeen = 0;  // the faces of other seats drawn once a hand was over
    };

    TEST_F(MahjongOnlineTableSceneTest, TheGameShowsTheDisplayPairWhileTheRoomHasATableAndGivesTheLocalGameBack) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Frame();
        Frame();
        const Vector<Pair<String, String>> savedBefore = MatchSlot();
        ASSERT_FALSE(savedBefore.empty()) << "the local match is saved";
        const bool canContinue = _game->CanContinue();
        const Match* const local = &_game->GetLocalMatch();
        const uint64_t localVersion = _game->GetLocalSession().Version();
        const uint64_t localStarts = _game->GetLocalSession().StartCount();
        const Array<int, kSeatCount> localScores = _game->GetLocalMatch().Scores();
        const size_t localMoves = _game->GetLocalMatch().Hand().Moves().size();
        EXPECT_EQ(&_game->GetMatch(), local);
        EXPECT_FALSE(_game->IsOnlineTable());

        ASSERT_NO_FATAL_FAILURE(StartRoom());

        // The table of the room is shown; the local pair is untouched
        EXPECT_NE(&_game->GetMatch(), local);
        EXPECT_EQ(&_game->GetLocalMatch(), local);
        EXPECT_TRUE(_game->GetSession().IsRemote());
        EXPECT_FALSE(_game->GetLocalSession().IsRemote());
        EXPECT_EQ(_game->GetSession().Viewer(), _game->GetOnline().Seat());
        EXPECT_EQ(_game->GetLocalSession().Version(), localVersion);
        EXPECT_EQ(_game->GetLocalSession().StartCount(), localStarts);
        EXPECT_EQ(_game->GetLocalMatch().Scores(), localScores);
        EXPECT_EQ(_game->GetLocalMatch().Hand().Moves().size(), localMoves);

        // The panels are closed and the table is played (not paused)
        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->IsOnlineOpen());
        EXPECT_FALSE(_game->IsTablePaused());
        EXPECT_EQ(_game->CanContinue(), canContinue) << "the offer of Continue survives the room";

        // The save slot is the local match's, the frames of the room did not touch it; the match log and the upload saw nothing
        for (int i = 0; i < 5; ++i) {
            Frame();
        }
        EXPECT_EQ(MatchSlot(), savedBefore);
        ExpectJudgedClean(_world.Judge());

        // The control API does not see the room
        IControllableGame* control = _game->AsControllable();
        ASSERT_NE(control, nullptr);
        EXPECT_FALSE(StateText(*control).has_value());
        EXPECT_FALSE(ActionsText(*control).has_value());
        EXPECT_FALSE(PerformActionText(*control, "{}").has_value());
        EXPECT_FALSE(ResetText(*control).has_value());
        EXPECT_EQ(_game->GetLocalSession().Version(), localVersion) << "a refused reset started nothing";

        // Leave: the local game is as it was, behind Setup
        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        EXPECT_EQ(&_game->GetMatch(), local);
        EXPECT_FALSE(_game->GetSession().IsRemote());
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_EQ(_game->GetLocalSession().Version(), localVersion);
        EXPECT_EQ(_game->GetLocalMatch().Scores(), localScores);
        EXPECT_EQ(MatchSlot(), savedBefore);
        EXPECT_TRUE(StateText(*control).has_value()) << "the control API plays the local game again";
    }

    TEST_F(MahjongOnlineTableSceneTest, EnteringTheBackgroundInARoomSyncsTheLocalMatch) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Frame();
        TableSession& session = _game->GetLocalSession();
        session.RunComputers();
        const Vector<HandAction> legal = _game->GetLocalMatch().Hand().LegalActions(session.Actor());
        ASSERT_FALSE(legal.empty());
        ASSERT_TRUE(session.PerformPerson(legal.front()).has_value());
        _game->OpenSetup();  // the table is not played behind the panel
        Frame();
        MatchSaveStore store(CoreManager::GetFileSystem());
        ASSERT_TRUE(store.Open(_folder));
        const auto before = store.LoadMatch();
        const auto live = store.LoadLiveMatch();
        ASSERT_TRUE(before.has_value() && live.has_value());
        ASSERT_GT(live->size(), before->size()) << "a move that only the live copy holds";

        ASSERT_NO_FATAL_FAILURE(StartRoom());
        Frame();
        const uint64_t syncs = FileSyncCount();
        LifecycleEvents::EnterBackgroundEvent::Emit();
        EXPECT_GT(FileSyncCount(), syncs);
        const auto after = store.LoadMatch();
        ASSERT_TRUE(after.has_value());
        EXPECT_TRUE(*after == *live);
    }

    TEST_F(MahjongOnlineTableSceneTest, NoReviewIsOfferedInARoomAndTheTableGoingLiveClosesTheOneOfTheLocalGame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        TableSession& local = _game->GetLocalSession();
        for (int step = 0; step < kPumpLimit && local.GetPhase() != SessionPhase::HandOver; ++step) {
            local.RunComputers();
            if (local.GetPhase() == SessionPhase::Playing) {
                const auto legal = _game->GetLocalMatch().Hand().LegalActions(local.Actor());
                ASSERT_FALSE(legal.empty());
                ASSERT_TRUE(local.PerformPerson(legal.front()).has_value());
            }
        }
        ASSERT_EQ(local.GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(_game->CanReview());
        _game->OpenReview();
        ASSERT_TRUE(_game->IsReviewOpen());

        ASSERT_NO_FATAL_FAILURE(StartRoom());

        EXPECT_TRUE(_game->IsOnlineTable());
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_FALSE(_game->CanReview()) << "the local hand is over, but the table shown is the room's";
        _game->OpenReview();
        EXPECT_FALSE(_game->IsReviewOpen());
    }

    TEST_F(MahjongOnlineTableSceneTest, TheTableDrawsTheOwnTilesFaceUpAndEveryoneElsesAsBacks) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Hand().Discards().size() >= 6 && _game->GetSession().GetPhase() == SessionPhase::Playing; }));
        const Seat viewer = Viewer();
        ASSERT_TRUE(IsSeat(viewer));
        ExpectTableDrawn(false, viewer);
        EXPECT_EQ(FaceUpHandTiles(viewer), static_cast<int>(Hand().GetHand(viewer).concealed.size()));
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat == viewer) {
                continue;
            }
            EXPECT_EQ(FaceUpHandTiles(seat), 0) << "seat " << seat;
            for (const TileSlot& slot : _table->GetLayout().slots) {
                if (slot.seat == seat && slot.role == SlotRole::HandTile) {
                    EXPECT_FALSE(TileOfSlot(Hand(), slot, false).has_value());
                }
            }
        }
        ExpectJudgedClean(_world.Judge());
    }

    TEST_F(MahjongOnlineTableSceneTest, AWinOnADiscardWhoseWinnerLacksTheWinningTileIsDrawnWithoutAnAssertion) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayToHandOver());
        // The reader refuses such a result; the table is made by hand to hold that the scene never trusts the tile to be there.
        OnlineTable table = Table();
        ASSERT_TRUE(table.result.has_value());
        OnlineResult& result = *table.result;
        result.kind = ResultKind::Win;
        result.source = WinSource::Discard;
        result.winner = 1;
        result.winningTile = Tile::Suited(TileSuit::Dots, 1);
        result.seats[1].concealed.clear();
        DisplayState state;
        MakeDisplayState(table, _game->GetOnline().Lobby(), state);
        ShowOnlineTable(_game->GetMatch(), _game->GetSession(), state, false);
        Frame();
        Frame();
        EXPECT_EQ(Require(_game->GetMatch().Hand().Result()).winner, 1);
        EXPECT_TRUE(_game->IsOnlineTable());
    }

    TEST_F(MahjongOnlineTableSceneTest, AClickOnAHandTileSendsTheListedDiscardAndTheNextViewMovesThePile) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        const Seat viewer = Viewer();
        const size_t piled = Hand().Discards().size();
        constexpr int kIndex = 3;
        const Tile clicked = Hand().GetHand(viewer).concealed[kIndex];
        const uint64_t version = Table().version;

        ASSERT_FALSE(ClickHandTile(kIndex)) << "no canvas took the click";
        ASSERT_TRUE(PlayUntil([&] { return Table().version != version; }, false));
        ASSERT_EQ(Hand().Discards().size(), piled + 1);
        EXPECT_EQ(Hand().Discards().back().tile, clicked);
        EXPECT_EQ(Hand().Discards().back().seat, viewer);
        EXPECT_EQ(_game->GetOnline().Notice().serial, 0u) << "nothing to say";
    }

    TEST_F(MahjongOnlineTableSceneTest, AClaimWindowShowsTheClaimButtonsAndPassSendsPass) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Pass) && Hand().GetPhase() == Phase::Claim; }));
        Draw();
        EXPECT_TRUE(_table->GetButtons()[ButtonKind::Pass].shown);
        int claims = 0;
        for (const ButtonKind kind : {ButtonKind::ClaimMahjong, ButtonKind::ClaimPung, ButtonKind::ClaimKong, ButtonKind::ClaimChow0, ButtonKind::ClaimChow1, ButtonKind::ClaimChow2}) {
            claims += _table->GetButtons()[kind].shown ? 1 : 0;
        }
        EXPECT_GT(claims, 0) << "a window that lists a pass lists a claim";
        EXPECT_FALSE(_table->GetButtons()[ButtonKind::Declare].shown);
        EXPECT_EQ(Hand().PendingClaimSeats(), Vector<Seat>{Viewer()});

        const uint64_t version = _world.Game()->GetStateVersion();
        EmitAction(SpecOf(ButtonKind::Pass).action, SpecOf(ButtonKind::Pass).value);
        EXPECT_GT(_world.Game()->GetStateVersion(), version) << "the server took the pass";
        ASSERT_TRUE(PlayUntil([&] { return !Lists(ActionKind::Pass) || Hand().GetPhase() != Phase::Claim; }, false));
        EXPECT_FALSE(_table->GetButtons()[ButtonKind::Pass].shown);
    }

    TEST_F(MahjongOnlineTableSceneTest, AClickWhileTheServerListsNoDiscardDoesNothing) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Table().actions.empty() && _game->GetSession().GetPhase() == SessionPhase::Playing; }));
        const uint64_t version = _world.Game()->GetStateVersion();
        const size_t piled = Hand().Discards().size();
        EXPECT_FALSE(_table->GetButtons()[ButtonKind::Pass].shown);
        ClickHandTile(0);
        EmitAction(SpecOf(ButtonKind::Pass).action, SpecOf(ButtonKind::Pass).value);
        for (int i = 0; i < 5; ++i) {
            Frame();
        }
        EXPECT_EQ(_world.Game()->GetStateVersion(), version) << "nothing was sent";
        EXPECT_EQ(Hand().Discards().size(), piled);
    }

    TEST_F(MahjongOnlineTableSceneTest, AnActionThatTheServerRefusedAsStaleSaysNothingAndTheNextViewFixesTheTable) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        // A window in which the game's client and another person may both decide
        const auto otherDecides = [&] {
            return eastl::any_of(_others.begin(), _others.end(), [](const UniquePtr<HubPlayer>& other) { return !other->Table().actions.empty() && other->Client().Stage() == OnlineStage::Game; });
        };
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Pass) && Hand().GetPhase() == Phase::Claim && otherDecides(); }));
        Draw();
        for (const UniquePtr<HubPlayer>& other : _others) {
            other->ActFirst();  // the other decides: the view of the game's client is old before it clicks
        }
        const uint64_t shown = Table().version;
        ASSERT_GT(_world.Game()->GetStateVersion(), shown);
        EmitAction(SpecOf(ButtonKind::Pass).action, SpecOf(ButtonKind::Pass).value);
        EXPECT_EQ(_world.Game()->GetStateVersion(), shown + 1) << "the stale pass changed nothing";
        ASSERT_TRUE(PlayUntil([&] { return Table().version == _world.Game()->GetStateVersion(); }, false));
        EXPECT_EQ(_game->GetOnline().Notice().serial, 0u) << "a stale action is silent";
        EXPECT_TRUE(CoreManager::GetUIVars().Get("onlineNotice"_intern).empty());
        EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(Hand().Discards().size(), Table().discards.size()) << "the table is the view's";
    }

    TEST_F(MahjongOnlineTableSceneTest, NoHintIsShownInARoomWhateverTheSwitchSays) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(_game->HintsOn()) << "the default switch";
        ASSERT_TRUE(PlayUntil([&] { return Lists(ActionKind::Discard) && Hand().GetPhase() == Phase::Discard && _game->GetSession().Actor() == Viewer(); }));
        Frame();
        const auto hintsCanvas = Canvas("HintsButton");
        EXPECT_FALSE(hintsCanvas && hintsCanvas->TakesInput() && OnScreen("HintsButton", "HintButton"));
        const auto compactCanvas = Canvas("ActionsCompact");
        EXPECT_FALSE(compactCanvas && compactCanvas->TakesInput() && OnScreen("ActionsCompact", "HintButton"));
        EXPECT_FALSE(OnScreen("Hints", "WaitPanel"));
        EXPECT_FALSE(OnScreen("Hints", "AdviceText"));
    }

    // ----- the HUD speaks the room -----

    TEST_F(MahjongOnlineTableSceneTest, ThePlatesNameThePlayersAndOnlyTheOwnSeatIsYou) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        Frame();
        const Seat viewer = Viewer();
        ASSERT_TRUE(IsSeat(viewer));
        for (int position = 0; position < kSeatCount; ++position) {
            const Seat seat = SeatAtPosition(viewer, position);
            const String expected = Format("{}{}", LobbyName(seat), seat == viewer ? " You" : "");
            EXPECT_EQ(Var(Format("plateName{}", position).c_str()), expected) << "position " << position;
            EXPECT_EQ(Text("SeatPlates", Format("PlateName{}", position).c_str()), expected);
        }
        EXPECT_EQ(Var("plateName0"), Format("{} You", kHostName)) << "the host sits at seat 0 and at the bottom";
        EXPECT_EQ(Var("panelRound"), "East 1") << "the centre panel follows the display match";
        EXPECT_EQ(Var("panelWall"), Format("Wall {}", Hand().GetWall().LiveCount()));

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Var("plateName0"), Format("{} Вы", kHostName));
        EXPECT_EQ(Var("panelRound"), "Восток 1");
    }

    TEST_F(MahjongOnlineTableSceneTest, TheMenuButtonLeavesTheRoomAndTheEndOfTheTableOpensSetupWithoutAWord) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        Frame();
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "Leave room");
        EXPECT_TRUE(OnScreen("HudMenu", "Options")) << "the options stay";
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        Frame();
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "Выйти из комнаты");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
        Frame();
        Frame();

        ASSERT_TRUE(ClickElement("HudMenu", "NewGame"));
        ASSERT_TRUE(ClickElement("HudMenu", "NewGame")) << "a second press before the server answered";
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Idle);
        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_FALSE(_game->IsOnlineOpen()) << "the player asked to leave: no word";
        EXPECT_EQ(_game->GetOnline().Notice().serial, 0u);
        Frame();
        Frame();
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "New game") << "the local game's button again";
        EXPECT_FALSE(_game->GetSession().IsRemote());
        EXPECT_EQ(Var("plateName0"), "Seat 1 You") << "the plates are the local game's again";
    }

    TEST_F(MahjongOnlineTableSceneTest, BackStillQuitsOnTheFirstHomeThatComesBackAfterARoom) {
        _game->Start();
        Frame();
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(_game->GetOnline().Leave());
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        Frame();
        Frame();
        ASSERT_TRUE(HomeShown());
        const QuitCounter counter;

        EXPECT_FALSE(CoreManager::GetLifecycle().HandleBack());
        EXPECT_EQ(counter.quits, 1);
    }

    TEST_F(MahjongOnlineTableSceneTest, TheConnectionLostShowsAStatusLineOverTheFrozenTableAndTheTableGoesOnWhenItIsBack) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Hand().Discards().size() >= 4 && _game->GetSession().GetPhase() == SessionPhase::Playing; }));
        Frame();
        const uint64_t starts = _game->GetSession().StartCount();
        const size_t piled = Hand().Discards().size();

        _world.SetRefusing(true);
        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Reconnecting; }));
        Frame();
        EXPECT_TRUE(_game->IsOnlineTable()) << "the last view stays";
        const String status = String(OnlineNoticeText(CoreManager::GetUIStrings(), kOnlineReconnectingKey).c_str());
        EXPECT_EQ(Var("lastMove"), status);
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
        EXPECT_EQ(Text("Hud", "MoveText"), status);
        EXPECT_EQ(Hand().Discards().size(), piled);
        ExpectTableDrawn(false, Viewer());
        EXPECT_EQ(ShownTooltip(Element("HudMenu", "NewGame")), "Leave room") << "a room can be left while the link is down";

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Frame();
        EXPECT_EQ(Var("lastMove"), String(OnlineNoticeText(CoreManager::GetUIStrings(), kOnlineReconnectingKey).c_str()));
        ASSERT_TRUE(_game->SetLanguage("en"_intern));

        _world.SetRefusing(false);
        ASSERT_TRUE(PlayUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Game && Var("lastMove") != status; }));
        EXPECT_EQ(_game->GetSession().StartCount(), starts) << "the same table";
    }

    TEST_F(MahjongOnlineTableSceneTest, AWordOfTheClientWhileTheTableIsUpIsTheLineUnderTheDiscardsUntilTheTableMoves) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayUntil([&] { return Hand().Discards().size() >= 3 && _game->GetSession().GetPhase() == SessionPhase::Playing; }));
        Frame();
        const uint32_t before = _game->GetOnline().Notice().serial;
        EXPECT_FALSE(_game->GetOnline().Host(kUrl, kHostName));  // not possible in a room: a word, and the table stays
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Notice().serial != before; }));
        Frame();
        const String word = String(OnlineNoticeText(CoreManager::GetUIStrings(), _game->GetOnline().Notice().key, _game->GetOnline().Notice().arg).c_str());
        ASSERT_FALSE(word.empty());
        EXPECT_TRUE(_game->IsOnlineTable());
        EXPECT_EQ(Var("lastMove"), word);
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));

        // The next view moves the table: the line is the move again
        const uint64_t version = Table().version;
        ASSERT_TRUE(PlayUntil([&] { return Table().version != version; }));
        Frame();
        EXPECT_NE(Var("lastMove"), word);
    }

    TEST_F(MahjongOnlineTableSceneTest, AWordOfTheClientShowsTheMoveLineBeforeTheHandHasAMove) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        Frame();
        ASSERT_TRUE(Hand().Moves().empty());
        EXPECT_FALSE(OnScreen("Hud", "MoveLine"));
        const uint32_t before = _game->GetOnline().Notice().serial;
        EXPECT_FALSE(_game->GetOnline().Host(kUrl, kHostName));  // not possible in a room: a word, and the table stays
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Notice().serial != before; }));
        Frame();
        ASSERT_TRUE(Hand().Moves().empty());
        const String word = String(OnlineNoticeText(CoreManager::GetUIStrings(), _game->GetOnline().Notice().key, _game->GetOnline().Notice().arg).c_str());
        ASSERT_FALSE(word.empty());
        EXPECT_EQ(Var("lastMove"), word);
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
    }

    /// A client that gives up on a lost connection after a third of a second.
    class MahjongOnlineTableGaveUpTest : public MahjongOnlineTableSceneTest {
    protected:
        RoomClientSettings ClientSettings() override {
            RoomClientSettings settings = MahjongOnlineTableSceneTest::ClientSettings();
            settings.reconnectGiveUp = std::chrono::milliseconds(300);
            return settings;
        }
    };

    TEST_F(MahjongOnlineTableGaveUpTest, ARoomTheClientGaveUpOnBringsThePlayerBackToTheOnlinePanelWithTheWord) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        Frame();
        _world.SetRefusing(true);
        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        Frame();
        const String word = String(OnlineNoticeText(CoreManager::GetUIStrings(), OnlineErrorKey(RoomClientCloseReasons::kGaveUp)).c_str());
        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_TRUE(_game->IsOnlineOpen()) << "the panel is the place to say why";
        EXPECT_EQ(Var("onlineNotice"), word);
        EXPECT_TRUE(OnScreen("Online", "OnlineNotice"));
        EXPECT_FALSE(_game->TakeRoomEndNotice()) << "the panel took it";
        EXPECT_FALSE(_game->GetSession().IsRemote());

        _game->CloseOnline();
        Frame();
        EXPECT_TRUE(HomeShown()) << "closing the panel gives Home back";
    }

    TEST_F(MahjongOnlineTableGaveUpTest, ARoomThatEndsWithAWordWhileTheRulesAreOpenClosesThemAndShowsThePanel) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        Frame();
        _game->OpenRules();
        Frame();
        ASSERT_TRUE(CanvasShown("Rules"));
        _world.SetRefusing(true);
        _world.Sever(_links.Last());
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        Frame();
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_FALSE(CanvasShown("Rules"));
        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_TRUE(OnScreen("Online", "OnlineNotice"));
    }

    TEST_F(MahjongOnlineTableSceneTest, ARoomOffersNoReviewOfTheHand) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayToHandOver());
        Frame();
        ASSERT_TRUE(Require(Canvas("HandOverAction")).TakesInput());
        EXPECT_FALSE(_game->CanReview()) << "a display session logs nothing";
        EXPECT_FALSE(OnScreen("HandOverAction", "ReviewHand"));
        EmitAction("MahjongReview");
        Frame();
        EXPECT_FALSE(_game->IsReviewOpen());
        EXPECT_TRUE(Require(Canvas("HandOver")).TakesInput());
    }

    TEST_F(MahjongOnlineTableSceneTest, TheReadyCheckDisablesTheButtonCountsTheReadersAndTheNextHandOpensItAgain) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayToHandOver());
        Frame();
        const Seat viewer = Viewer();
        ASSERT_TRUE(Require(Canvas("HandOver")).TakesInput());
        ASSERT_TRUE(OnScreen("HandOverAction", "NextHand"));
        EXPECT_FALSE(NextHandDisabled());
        EXPECT_FALSE(OnScreen("HandOver", "HandCoachRow")) << "nobody has read the plate yet";
        EXPECT_EQ(Text("HandOverAction", "NextHand"), _game->GetMatch().HandsPlayed() + 1 >= _game->GetMatch().HandsTotal() ? "Finish match" : "Next hand");
        const String headline = Text("HandOver", "Headline");
        bool namesAPlayer = headline.find("Drawn") != String::npos;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            namesAPlayer = namesAPlayer || headline.find(LobbyName(seat)) != String::npos;
        }
        EXPECT_TRUE(namesAPlayer) << "the headline names a player of the room: " << headline;

        ASSERT_TRUE(ClickElement("HandOverAction", "NextHand"));
        ASSERT_TRUE(PumpUntil([&] { return Table().ready[static_cast<size_t>(viewer)]; }));
        Frame();
        EXPECT_TRUE(NextHandDisabled());
        EXPECT_EQ(Text("HandOver", "HandCoachRow"), "Ready for the next hand: 1 of 4");
        const uint64_t version = _world.Game()->GetStateVersion();
        ClickElement("HandOverAction", "NextHand");
        Frame();
        EXPECT_EQ(_world.Game()->GetStateVersion(), version) << "a disabled button sends nothing";

        // The others read the plate (each acts again when a view with a ready flag more comes): the next hand is dealt and the plate and the count go
        ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() != SessionPhase::HandOver; }, false));
        Frame();
        EXPECT_FALSE(Require(Canvas("HandOver")).TakesInput());
        EXPECT_FALSE(NextHandDisabled()) << "the next hand's plate starts with an enabled button";
        EXPECT_EQ(eastl::count(Table().ready.begin(), Table().ready.end(), true), 0) << "the count went with the hand";
    }

    TEST_F(MahjongOnlineTableSceneTest, BackOnTheScoreTableOfARoomSendsNextHandOnceAndIsTakenAfterwards) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayToHandOver());
        Frame();
        AppLifecycle& lifecycle = CoreManager::GetLifecycle();
        const QuitCounter counter;

        EXPECT_TRUE(lifecycle.HandleBack());
        ASSERT_TRUE(PumpUntil([&] { return Table().ready[static_cast<size_t>(Viewer())]; }));
        Frame();
        EXPECT_TRUE(NextHandDisabled());
        EXPECT_EQ(Text("HandOver", "HandCoachRow"), "Ready for the next hand: 1 of 4");

        const uint64_t version = _world.Game()->GetStateVersion();
        EXPECT_TRUE(lifecycle.HandleBack()) << "taken with nothing to send";
        SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        Frame();
        Frame();
        EXPECT_EQ(_world.Game()->GetStateVersion(), version);
        EXPECT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver) << "the room deals when all have read the plate";
        EXPECT_TRUE(_game->IsOnlineTable());
        EXPECT_EQ(counter.quits, 0);
    }

    TEST_F(MahjongOnlineTableSceneTest, TheScoreTableOfARoomPaysWhatTheServerPaysAndTheStandingsOfAMatchOfTheRoomOfferLeaveRoom) {
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 0));  // computers play the other seats: they win hands, and a hand won counts
        constexpr int kMostHands = 40;                            // a drawn hand is dealt again and counts for nothing
        int hands = 0;
        while (_game->GetSession().GetPhase() != SessionPhase::MatchOver && hands < kMostHands) {
            ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() != SessionPhase::Playing; }, true, kMatchFrames)) << "hand " << hands;
            if (_game->GetSession().GetPhase() == SessionPhase::HandOver) {
                Frame();
                ASSERT_TRUE(Table().result.has_value());
                const OnlineResult& result = *Table().result;
                const Match& match = _game->GetMatch();
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const String total = Format("{}", match.Scores()[seat] + result.deltas[seat]);
                    EXPECT_EQ(Var(Format("handOverCell{}_4", seat).c_str()), total) << "the total cell of seat " << seat << " is the match's points plus the server's change";
                    if (result.winner != kNoSeat) {
                        EXPECT_EQ(Var(Format("handOverCell{}_2", seat).c_str()), BECore::ToString(result.scores[seat])) << "the hand cell is the server's score: seat " << seat;
                        EXPECT_EQ(Var(Format("handOverCell{}_3", seat).c_str()), Format("{:+}", result.deltas[seat]).c_str()) << "the change cell is the server's change: seat " << seat;
                    }
                }
                if (result.winner != kNoSeat) {
                    // the tiles of the plate are the display hand's; the last one is the winning tile of the server's result
                    int shown = 0;
                    for (int i = 0; i < kMaxWinningTiles; ++i) {
                        shown += OnScreen("HandOver", Format("WinTile{}", i).c_str()) ? 1 : 0;
                    }
                    ASSERT_GT(shown, 0) << "the winning hand is on the plate";
                    ASSERT_TRUE(OnScreen("HandOver", Format("WinTileMark{}", shown - 1).c_str()));
                    const UIImageComponent* last = Require(Element("HandOver", Format("WinTile{}", shown - 1).c_str())).GetComponent<UIImageComponent>();
                    ASSERT_NE(last, nullptr);
                    EXPECT_EQ(last->sprite, PoolString::Intern(SpriteName(result.winningTile)));
                } else {
                    EXPECT_FALSE(OnScreen("HandOver", "WinTiles"));
                }
                ++hands;
                // all four read the plate
                _game->GetOnline().Act(0);
                for (const UniquePtr<HubPlayer>& other : _others) {
                    other->ActFirst();
                }
                ASSERT_TRUE(PlayUntil([&] { return _game->GetSession().GetPhase() != SessionPhase::HandOver; }, false, kMatchFrames));
            }
        }
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::MatchOver) << "after " << hands << " hands";
        Frame();
        Frame();
        ASSERT_TRUE(OnScreen("MatchOver", "Headline"));
        const Match& match = _game->GetMatch();
        const StandingsTable table = FormatStandings(CoreManager::GetUIStrings(), match, SeatWho(_game->GetSession()));
        EXPECT_EQ(Text("MatchOver", "Headline"), String(table.headline.c_str()));
        String rows;
        for (int row = 0; row < kSeatCount; ++row) {
            const StandingRow& expected = table.rows[static_cast<size_t>(row)];
            EXPECT_EQ(Text("MatchOver", Format("StandingPlace{}", row).c_str()), String(Format("{}", expected.place).c_str()));
            EXPECT_EQ(Text("MatchOver", Format("StandingName{}", row).c_str()), String(expected.name.c_str()));
            EXPECT_EQ(Text("MatchOver", Format("StandingScore{}", row).c_str()), String(expected.score.c_str()));
            EXPECT_EQ(OnScreen("MatchOver", Format("StandingFirst{}", row).c_str()), expected.first);
            rows += Text("MatchOver", Format("StandingName{}", row).c_str()) + "\n";
        }
        EXPECT_NE(rows.find(Format("{} You", kHostName)), String::npos) << rows;
        EXPECT_NE(rows.find("Seat 2"), String::npos) << "a computer keeps its number: " << rows;
        EXPECT_EQ(Text("MatchOver", "NewGame"), "Leave room");

        const uint32_t notices = _game->GetOnline().Notice().serial;
        EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack()) << "Back leaves the room as the button does";
        EXPECT_TRUE(CoreManager::GetLifecycle().HandleBack()) << "a second press before the server answered";
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        EXPECT_EQ(_game->GetOnline().Notice().serial, notices) << "no second leave was sent and refused";
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_FALSE(_game->IsOnlineOpen());
    }

    TEST_F(MahjongOnlineTableSceneTest, TheScoreTableOfARoomShowsTheServersBreakdownWhereTheDisplayHandWouldScoreOtherwise) {
        // Seat 1 declares with its first discard and draws the winning tile: the server doubles for the calling hand in the first hand,
        // which a display hand (it never knows the discard at which a calling hand was declared) cannot score.
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        FixedWallSpec spec;
        spec.hands[kSeat0] = "1p 4p 7p 1s 4s 7s 1m 4m 7m Ew Wd Gd 5p";
        spec.hands[kSeat1] = "3p 6s 6s 6s 7m 8m 9m Rd Rd Rd Sw Sw Nw";
        spec.hands[kSeat2] = "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 3s 3s Ww";
        spec.hands[kSeat3] = "3p 6p 9p 3m 6m 9m 1s 4s 7s Gd Nw Wd Ew";
        spec.live = "9m 2p 6p 7p 9s 4p";
        HandModel won = MakeModel(spec);
        ASSERT_TRUE(Lap(won, "Ew Nw Ww Gd Wd", {kSeat1}));
        ASSERT_TRUE(won.DeclareWin(kSeat1).has_value());
        const HandSettlement truth = SettleHand(won);
        ASSERT_EQ(CountLines(truth.breakdowns[kSeat1], ScoreKind::CallingFirstHand), 1);

        ASSERT_NE(_world.Game(), nullptr);
        _world.Game()->GetMatch().Hand() = won;
        _world.Game()->AnnounceChange();
        const uint64_t version = _world.Game()->GetStateVersion();
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Game && Table().version == version; }));
        Frame();
        Frame();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(Require(Canvas("HandOver")).TakesInput());
        const Match& match = _game->GetMatch();
        ASSERT_NE(SettleHand(match.Hand()).breakdowns[kSeat1].score, truth.breakdowns[kSeat1].score) << "the display hand scores this hand otherwise: the test needs it";

        SeatScores totals = match.Scores();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            totals[seat] += truth.deltas[seat];
        }
        const ScoreTable expected = FormatScoreTable(CoreManager::GetUIStrings(), truth, *won.Result(), totals, SeatWho(_game->GetSession()), &match.Hand().GetHand(kSeat1));
        EXPECT_EQ(Var("handOverHeadline"), expected.headline);
        EXPECT_EQ(Var("handOverSummary"), expected.summary);
        EXPECT_FALSE(expected.summary.empty());
        ASSERT_FALSE(expected.lines.empty());
        for (int i = 0; i < kMaxScoreLines; ++i) {
            const String line = i < static_cast<int>(expected.lines.size()) ? expected.lines[static_cast<size_t>(i)] : String();
            EXPECT_EQ(Var(Format("scoreLine{}", i).c_str()), line) << "line " << i;
        }
        EXPECT_NE(Var("scoreLine0"), "") << "the lines are shown";
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const ScoreRow& row = expected.rows[static_cast<size_t>(seat)];
            const String cells[] = {row.name, row.wind, row.hand, row.change, row.total};
            for (int column = 0; column < static_cast<int>(std::size(cells)); ++column) {
                EXPECT_EQ(Var(Format("handOverCell{}_{}", seat, column).c_str()), cells[column]) << "seat " << seat << " column " << column;
            }
        }
        EXPECT_EQ(Var("handOverCell1_2"), Format("{}", truth.scores[kSeat1])) << "the winner's hand cell is the server's score";
        EXPECT_TRUE(OnScreen("HandOver", "WinnerRow1"));
    }

    TEST_F(MahjongOnlineTableSceneTest, TheScoreTableOfARoomOfAFanPresetIsInFanFromTheRoomsOwnRules) {
        // West wins on East's 5p with a pung of red dragons: 3 fan, the minimum of the preset. The local game plays the classic, so
        // only the room's settings tell the screen that the numbers are fan.
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3, false, "hong-kong"_intern));
        const MahjongSettings settings = HongKongSettings();
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat2] = "5p 5p Rd Rd Rd 4m 5m 6m 7s 8s 9s 2m 2m";
        spec.live = "5p 9m";
        HandModel won;
        ASSERT_TRUE(won.Begin(settings, MakeFixedWall(spec, settings.flowers), MakeSeatWinds(kSeat0), Wind::East).has_value());
        ASSERT_TRUE(won.Discard(kSeat0, T("5p")).has_value());
        ASSERT_TRUE(won.Claim(kSeat2, ClaimKind::Mahjong).has_value());
        while (!won.PendingClaimSeats().empty()) {
            ASSERT_TRUE(won.Pass(won.PendingClaimSeats()[0]).has_value());
        }
        ASSERT_TRUE(won.Result().has_value());
        const HandSettlement truth = SettleHand(won);
        ASSERT_EQ(truth.winner, kSeat2);
        ASSERT_EQ(truth.breakdowns[kSeat2].doubles, 3);

        ASSERT_NE(_world.Game(), nullptr);
        _world.Game()->GetMatch().Hand() = won;
        _world.Game()->AnnounceChange();
        const uint64_t version = _world.Game()->GetStateVersion();
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Game && Table().version == version; }));
        Frame();
        Frame();
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(_game->GetSettings().rulesName.Empty()) << "the local game plays the classic";
        const Match& match = _game->GetMatch();
        SeatScores totals = match.Scores();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            totals[seat] += truth.deltas[seat];
        }
        const ScoreTable expected = FormatScoreTable(CoreManager::GetUIStrings(), truth, *won.Result(), totals, SeatWho(_game->GetSession()), &match.Hand().GetHand(kSeat2), match.GetSettings());
        EXPECT_EQ(Var("handOverSummary"), expected.summary);
        EXPECT_EQ(Var("handOverSummary"), Format("Winning tile 5 Dots: 3 fan = {} points", truth.scores[kSeat2]));
        EXPECT_EQ(Var("handOverCell2_2"), Format("{}", truth.scores[kSeat2]));
        EXPECT_EQ(Var("handOverCell0_2"), "-");
    }

    TEST_F(MahjongOnlineTableSceneTest, TheScoreTableOfARoomNamesTheRoomsRulesAndNotThoseOfTheLocalGame) {
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 3, false, "no-calling"_intern));
        ASSERT_TRUE(_game->GetSettings().rulesName.Empty()) << "the local game plays the classic";
        ASSERT_TRUE(PlayToHandOver());
        Frame();
        EXPECT_EQ(Text("HandOver", "HandRules"), "Rules: No calling");
    }

    // ----- a room played through the scene -----

    TEST_F(MahjongOnlineTableSceneTest, AnEightHandRoomIsPlayedToItsEndByTheSceneAndAConnectionCutInTheMiddleIsResumed) {
        // The game's client, one other person (who plays the first action of each list) and two computers: a table of four people who play the first action never wins a hand
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 1));
        const uint64_t localStarts = _game->GetLocalSession().StartCount();
        bool severed = false;
        bool resumed = false;
        uint64_t startsBefore = 0;
        uint64_t frozenVersion = 0;
        int handsSeen = 0;
        uint64_t lastStart = _game->GetSession().StartCount();
        const bool ended = PlayThroughTheScene([&] {
            const TableSession& session = _game->GetSession();
            if (session.StartCount() != lastStart) {
                lastStart = session.StartCount();
                ++handsSeen;
            }
            if (!severed && handsSeen >= 2 && session.GetPhase() == SessionPhase::Playing && Hand().Discards().size() >= 3 && _game->GetOnline().Stage() == OnlineStage::Game) {
                severed = true;
                startsBefore = session.StartCount();
                frozenVersion = _game->GetOnline().Table().version;
                _world.Sever(_links.Last());
            }
            if (severed && !resumed && _game->GetOnline().Stage() == OnlineStage::Game && _game->GetOnline().Table().version > frozenVersion) {
                resumed = true;
                EXPECT_EQ(session.StartCount(), startsBefore) << "the table the client came back to is the one it left";
            }
            return session.GetPhase() == SessionPhase::MatchOver;
        });
        ASSERT_TRUE(ended) << "after " << handsSeen << " hands";
        ASSERT_TRUE(severed);
        EXPECT_TRUE(resumed);
        EXPECT_GT(startsBefore, 0u);
        ExpectJudgedClean(_world.Judge());

        Frame();
        Frame();
        EXPECT_TRUE(_game->IsOnlineTable());
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Game) << "the link came back by itself";
        EXPECT_TRUE(Require(Canvas("MatchOver")).TakesInput());
        EXPECT_GT(_ownFacesSeen, 0);
        EXPECT_GT(_otherFacesSeen, 0) << "the hands of the others were drawn face up once a hand was over, and then only";
        EXPECT_EQ(_game->GetLocalSession().StartCount(), localStarts) << "the local match was never touched";
        EXPECT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        EXPECT_EQ(_game->GetMatch().HandsPlayed(), kShortMatchHands);

        ASSERT_TRUE(ClickElement("MatchOver", "NewGame"));
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        EXPECT_TRUE(_game->IsSetupOpen());
    }

    TEST_F(MahjongOnlineTableSceneTest, AViewOfAnotherFormatClosesTheTableAndSetupComesBackWithTheWord) {
        ASSERT_NO_FATAL_FAILURE(StartRoom());
        ASSERT_TRUE(PlayThroughTheScene([&] { return Hand().Discards().size() >= 3; }));
        Frame();
        ASSERT_TRUE(_game->IsOnlineTable());
        const Seat seat = _game->GetOnline().Seat();
        const String view = BECore::Tests::JsonWith(ViewTextOf(*_world.Game(), seat), "/format", Format("{}", kOnlineViewFormat + 1));
        _links.Last().QueueText(MakeViewMessage(_game->GetOnline().Room(), seat, _world.Game()->GetStateVersion() + 1, false, view, ActionsTextOf(*_world.Game(), seat)));
        ASSERT_TRUE(PumpUntil([&] { return !_game->IsOnlineTable(); }));
        Frame();
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_TRUE(_game->IsOnlineOpen());
        EXPECT_EQ(Var("onlineNotice"), String(OnlineNoticeText(CoreManager::GetUIStrings(), kOnlineViewFormatKey).c_str()));
        EXPECT_TRUE(OnScreen("Online", "OnlineNotice"));
        EXPECT_EQ(_game->GetOnline().Stage(), OnlineStage::Idle);
        EXPECT_FALSE(_game->GetSession().IsRemote()) << "the local game is back";
        EXPECT_FALSE(_game->GetOnline().SessionToKeep().IsValid()) << "a room this client cannot read is not offered again";
    }

}  // namespace BECore::Mahjong::Tests
