#include <BECore/GameManager/CoreManager.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/UI/UIStrings.h>
#include <BECore/UI/UIVars.h>
#include <Common/Printers.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/StringsTestSupport.h>

/// The turn limit on the shipped scene beside a hub world: what the move line and the score table of a room say of the own turn time.
namespace BECore::Mahjong::Tests {

    namespace {

        using std::chrono::milliseconds;

        constexpr int kTurnSeconds = 30;
        constexpr int kHandFrames = 20000;
        constexpr const char* kTenSeconds = "Your time: 10 s";
        constexpr const char* kMoved = "Time ran out: the computer moved for you";

        class MahjongOnlineTurnSceneTest : public MahjongOnlineTableTestBase {
        protected:
            const OnlineTurnClock& Clock() const {
                return _game->GetOnline().TurnClock();
            }

            String Text(const char* node, const char* element) const {
                return DisplayText(Element(node, element));
            }

            /// A room with the limit, the seats the @p others leave over played by computers.
            void StartLimitedRoom(int others) {
                StartRoom(kShortMatchHands, others, false, {}, kTurnSeconds);
            }

            bool Playing() const {
                return _game->GetSession().GetPhase() == SessionPhase::Playing;
            }

            /// Frames until the game's client has a move in the hand, which it does not make.
            bool WaitForTheOwnMove() {
                return PlayUntil([&] { return Playing() && !Table().actions.empty(); }, false);
            }

            /// The world's clock goes to the first second that is counted, and a frame reads it.
            void JumpToTheCountdown() {
                const Optional<RoomTime> first = Clock().NextChange();
                ASSERT_TRUE(first.has_value());
                _world.Advance(std::chrono::duration_cast<milliseconds>(*first - _world.Now()));
                Frame();
                ASSERT_EQ(Clock().SecondsLeft(), kTurnCountdownSeconds);
            }

            /// The world's clock goes to the end of the own turn time, where the server moves one seat, and the scene alone runs a frame:
            /// a `Frame` would tick the server again, which moves the next seat that is out of time.
            void JumpToTheEndOfTheTime() {
                const Optional<RoomTime> end = _game->GetOnline().Client().GetTurnDeadline();
                ASSERT_TRUE(end.has_value());
                _world.Advance(std::chrono::ceil<milliseconds>(*end - _world.Now()));
                AdvanceTime(kFrameSeconds);
                Draw();
            }

            /// Everybody moves at once and nobody reads the end screen, up to the end of the hand.
            bool PlayToAnUnreadScoreTable() {
                constexpr uint64_t kNever = std::numeric_limits<uint64_t>::max();
                uint64_t acted = kNever;
                for (int count = 0; count < kHandFrames; ++count) {
                    Frame();
                    if (!Playing()) {
                        return true;
                    }
                    for (const UniquePtr<HubPlayer>& other : _others) {
                        other->ActFirst(false);
                    }
                    if (!Table().actions.empty() && Table().version != acted) {
                        acted = Table().version;
                        _game->GetOnline().Act(0);
                    }
                }
                return false;
            }

            int Ready() const {
                return static_cast<int>(eastl::count(Table().ready.begin(), Table().ready.end(), true));
            }
        };

    }  // namespace

    TEST_F(MahjongOnlineTurnSceneTest, TheMoveLineCountsTheLastSecondsThenSaysTheComputerMovedUntilThePlayersNextAction) {
        ASSERT_NO_FATAL_FAILURE(StartLimitedRoom(0));
        ASSERT_TRUE(WaitForTheOwnMove());
        Frame();
        EXPECT_EQ(Var("lastMove").find("Your time"), String::npos) << Var("lastMove");

        ASSERT_NO_FATAL_FAILURE(JumpToTheCountdown());
        EXPECT_EQ(Var("lastMove"), kTenSeconds);
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
        EXPECT_EQ(Text("Hud", "MoveText"), kTenSeconds);

        Frame();
        const uint64_t vars = CoreManager::GetUIVars().GetVersion();
        const uint64_t version = _game->GetSession().Version();
        for (int frame = 0; frame < 20; ++frame) {
            Frame();
        }
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), vars) << "within one shown second nothing is published";

        ASSERT_TRUE(PumpUntil([&] { return Clock().SecondsLeft() == 9; }));
        EXPECT_EQ(Var("lastMove"), "Your time: 9 s");
        EXPECT_EQ(_game->GetSession().Version(), version) << "a second that passes makes no table";

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Var("lastMove"), "Ваше время: 9 с");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));

        // the client's seconds reach zero a frame at a time; the server then moves, and the hand goes on up to the next own move
        ASSERT_TRUE(PumpUntil([&] { return Clock().ComputerMoved(); }));
        ASSERT_TRUE(WaitForTheOwnMove());
        Frame();
        EXPECT_FALSE(Clock().SecondsLeft().has_value());
        EXPECT_EQ(Var("lastMove"), kMoved);
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Var("lastMove"), "Время вышло: за вас сходил компьютер");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));

        ASSERT_TRUE(_game->GetOnline().Act(0));
        Draw();
        EXPECT_NE(Var("lastMove"), kMoved) << "the player's own action ends the line";
    }

    TEST_F(MahjongOnlineTurnSceneTest, ALoopThatRunsOnDemandIsAskedForTheNextShownSecond) {
        ASSERT_NO_FATAL_FAILURE(StartLimitedRoom(0));
        ASSERT_TRUE(WaitForTheOwnMove());
        ASSERT_NO_FATAL_FAILURE(JumpToTheCountdown());
        ASSERT_TRUE(PumpUntil([&] { return Clock().NextChange().has_value() && *Clock().NextChange() - _world.Now() < milliseconds(500); }));

        FrameDemand& demand = CoreManager::GetFrameDemand();
        demand.Reset();
        demand.Configure({.mode = FramePacingMode::OnDemand});
        for (int owed = 0; owed < FrameDemand::kSettleFrames; ++owed) {
            demand.BeginFrame(_world.Now());
            demand.EndFrame();
        }
        demand.BeginFrame(_world.Now());
        Frame();
        demand.EndFrame();
        const FramePlan plan = demand.Plan(_world.Now(), {});
        const Optional<RoomTime> next = Clock().NextChange();
        demand.Reset();

        ASSERT_TRUE(next.has_value());
        EXPECT_EQ(plan.kind, FramePlanKind::Sleep);
        EXPECT_EQ(plan.wait, *next - _world.Now());
    }

    TEST_F(MahjongOnlineTurnSceneTest, TheScoreTableSaysTheCountdownBesideTheReadyCountAndThatTheComputerRead) {
        ASSERT_NO_FATAL_FAILURE(StartLimitedRoom(3));
        ASSERT_TRUE(PlayToAnUnreadScoreTable());
        Frame();
        ASSERT_EQ(Ready(), 0);
        EXPECT_FALSE(OnScreen("HandOver", "HandCoachRow")) << "nobody has read the plate and nothing is counted yet";

        ASSERT_NO_FATAL_FAILURE(JumpToTheCountdown());
        EXPECT_EQ(Var("handOverCoach"), kTenSeconds) << "with nobody ready the text stands alone";
        EXPECT_TRUE(OnScreen("HandOver", "HandCoachRow"));
        EXPECT_EQ(Var("lastMove").find("Your time"), String::npos) << "the score table has its own row";

        ASSERT_TRUE(_others[0]->ActFirst());
        ASSERT_TRUE(PumpUntil([&] { return Ready() == 1; }));
        ASSERT_TRUE(_others[1]->ActFirst());
        ASSERT_TRUE(PumpUntil([&] { return Ready() == 2; }));
        Frame();
        ASSERT_TRUE(Clock().SecondsLeft().has_value());
        const int left = *Clock().SecondsLeft();
        EXPECT_EQ(Var("handOverCoach"), String(Format("Ready for the next hand: 2 of 4. Your time: {} s", left).c_str()));
        EXPECT_EQ(Text("HandOver", "HandCoachRow"), Var("handOverCoach"));
        const uint64_t vars = CoreManager::GetUIVars().GetVersion();
        Frame();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), vars) << "within one shown second nothing is published";

        // the host's seat is moved first: its ready flag is the computer's, the last person's seat is not yet moved
        ASSERT_NO_FATAL_FAILURE(JumpToTheEndOfTheTime());
        ASSERT_TRUE(Clock().ComputerMoved());
        ASSERT_TRUE(Table().ready[static_cast<size_t>(Viewer())]);
        ASSERT_EQ(Ready(), 3);
        const String row = String(Format("Ready for the next hand: 3 of 4. {}", kMoved).c_str());
        EXPECT_EQ(Var("handOverCoach"), row);
        EXPECT_EQ(Text("HandOver", "HandCoachRow"), row);
        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Var("handOverCoach"), "Готовы к следующей раздаче: 3 из 4. Время вышло: за вас сходил компьютер");
        ASSERT_TRUE(_game->SetLanguage("en"_intern));

        // the last seat is moved too, the next hand is dealt, and the word is on the move line until the player acts
        ASSERT_TRUE(PumpUntil([&] { return Playing(); }));
        Frame();
        EXPECT_EQ(Var("lastMove"), kMoved);
    }

    TEST_F(MahjongOnlineTurnSceneTest, ARoomWithoutALimitSaysNothingOfTime) {
        ASSERT_NO_FATAL_FAILURE(StartRoom(kShortMatchHands, 0));
        ASSERT_TRUE(WaitForTheOwnMove());
        const uint64_t version = Table().version;
        _world.Advance(std::chrono::minutes(2));
        Frame();
        Frame();
        EXPECT_EQ(Table().version, version) << "nobody moves for the player";
        EXPECT_FALSE(Clock().SecondsLeft().has_value());
        EXPECT_FALSE(Clock().NextChange().has_value());
        EXPECT_FALSE(Clock().ComputerMoved());
        EXPECT_EQ(Var("lastMove").find("Your time"), String::npos) << Var("lastMove");
        EXPECT_EQ(Var("lastMove").find("ran out"), String::npos) << Var("lastMove");
    }

    TEST_F(MahjongOnlineTurnSceneTest, TheWordsOfTheTurnTimeFitTheMoveLineAndTheTallyRowOnTheMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(StartLimitedRoom(0));
        ASSERT_TRUE(WaitForTheOwnMove());
        Draw();
        UICanvasComponent& hud = Require(Canvas("Hud"));
        UICanvasComponent& plate = Require(Canvas("HandOver"));
        ASSERT_TRUE(hud.SetElementVisible("MoveLine"_intern, true));
        // the fullest plate: every score line and the winning tiles beside the row
        ASSERT_TRUE(plate.SetElementVisible("HandCoachRow"_intern, true));
        ASSERT_TRUE(plate.SetElementVisible("WinTiles"_intern, true));
        for (int i = 0; i < kMaxScoreLines; ++i) {
            ASSERT_TRUE(plate.SetElementVisible(PoolString::Intern(Format("ScoreLine{}", i)), true));
        }

        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            const UIStrings& strings = CoreManager::GetUIStrings();
            const String timeLeft = Tr(strings, kOnlineTimeLeftKey, {{"n", Format("{}", kTurnCountdownSeconds)}});
            const String moved = Tr(strings, kOnlineComputerMovedKey);
            // the widest count: one seat still has to read
            const String ready = Tr(strings, "online.table.ready", {{"n", Format("{}", kSeatCount - 1)}, {"total", Format("{}", kSeatCount)}});
            UIVars& vars = CoreManager::GetUIVars();
            for (const String& text : {timeLeft, moved}) {
                SCOPED_TRACE(text.c_str());
                vars.Set("lastMove"_intern, StringView(text));
                vars.Set("handOverCoach"_intern, StringView(Tr(strings, kOnlineReadyAndKey, {{"ready", ready}, {"text", text}})));
                for (const ViewSize& output : kWordOutputs) {
                    ExpectWordsFit("Hud", output.width, output.height, kButtonAir);
                    ExpectWordsFit("HandOver", output.width, output.height, kButtonAir);
                }
                for (UICanvasComponent* canvas : {&hud, &plate}) {
                    const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(*canvas, kButtonAir);
                    EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
                }
            }
        });
    }

}  // namespace BECore::Mahjong::Tests
