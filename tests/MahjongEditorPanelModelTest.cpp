#if BE_WITH_EDITOR

#include <Mahjong/Editor/MahjongDebugPanelModel.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameControlFixture.h>

/** The model of the editor's debug panel over the game of `MahjongGameControlTest`, with no ImGui context. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr const char* kPanelHand = "1p 1p 1p 2p 3p 4p 5p 6p 7p 8p 9p 9p 9p";

        class MahjongEditorPanelModelTest : public MahjongGameControlTest {
        protected:
            void SetUp() override {
                MahjongGameControlTest::SetUp();
                model = New<MahjongDebugPanelModel>();
                model->SetGame(game.Get());
            }

            /// A button of the panel that the model has to take.
            void Click(StringView command, StringView argument = {}) {
                EXPECT_TRUE(model->RunCommand(command, argument)) << String(command).c_str();
            }

            /// The click went through.
            void ClickDone(StringView command, StringView argument = {}) {
                Click(command, argument);
                EXPECT_FALSE(View().failed) << String(command).c_str() << ": " << View().status.c_str();
                EXPECT_FALSE(View().status.empty());
                ExpectShowsTheMatch();
            }

            /// The click was refused with a text, and the match is as it was.
            void ClickRefused(StringView command, StringView argument = {}) {
                const uint64_t version = Session().Version();
                View().status.clear();
                Click(command, argument);
                EXPECT_TRUE(View().failed) << String(command).c_str();
                EXPECT_FALSE(View().status.empty()) << String(command).c_str();
                EXPECT_EQ(Session().Version(), version) << String(command).c_str();
            }

            MahjongDebugPanelView& View() {
                return model->GetView();
            }

            TableSession& Session() {
                return game->GetLocalSession();
            }

            /// The view says what the local match and session say.
            void ExpectShowsTheMatch() {
                const Match& match = game->GetLocalMatch();
                ASSERT_TRUE(View().available);
                EXPECT_EQ(View().version, Session().Version());
                EXPECT_EQ(View().seed, Session().Seed());
                EXPECT_EQ(View().hand, Format("{} of {}", match.HandsBeforeTableHand() + 1, match.HandsTotal()));
                ASSERT_EQ(View().seats.size(), static_cast<size_t>(kSeatCount));
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    const MahjongDebugSeatRow& row = View().seats[static_cast<size_t>(seat)];
                    EXPECT_EQ(row.seat, static_cast<uint32_t>(seat));
                    EXPECT_EQ(row.wind == "East", seat == match.East()) << seat;
                    EXPECT_EQ(row.kind, Session().KindOf(seat) == SeatKind::Person ? "person" : "computer") << seat;
                    EXPECT_EQ(row.score, match.Scores()[static_cast<size_t>(seat)]) << seat;
                }
            }

            IntrusivePtr<MahjongDebugPanelModel> model;
        };

    }  // namespace

    TEST_F(MahjongEditorPanelModelTest, TheViewShowsAStartedMatch) {
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PCCC"));
        model->Update();

        ExpectShowsTheMatch();
        EXPECT_EQ(View().phase, "playing");
        EXPECT_EQ(View().actor, "seat 0 (person)");
        EXPECT_TRUE(View().status.empty());
    }

    TEST_F(MahjongEditorPanelModelTest, WithNoGameOrNoMatchNothingIsAvailable) {
        EXPECT_FALSE(View().available);
        EXPECT_TRUE(View().seats.empty());
        ClickRefused(MahjongDebugCommands::kFinishHand);
        ClickRefused(MahjongDebugCommands::kToggleSeat, "1");

        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        model->Update();
        ASSERT_TRUE(View().available);
        model->SetGame(nullptr);
        EXPECT_FALSE(View().available);
        EXPECT_TRUE(View().seats.empty());
        EXPECT_TRUE(View().phase.empty());
        const uint64_t version = Session().Version();
        Click(MahjongDebugCommands::kFinishHand);
        Click(MahjongDebugCommands::kToggleSeat, "1");
        EXPECT_EQ(Session().Version(), version);
    }

    TEST_F(MahjongEditorPanelModelTest, TheViewIsMadeAgainOnlyWhenTheMatchMoved) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        model->Update();
        const uint32_t made = model->RebuildCount();
        model->Update();
        model->Update();
        EXPECT_EQ(model->RebuildCount(), made);

        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 8})"));
        model->Update();
        EXPECT_EQ(model->RebuildCount(), made + 1);
        EXPECT_EQ(View().seed, 8u);
    }

    TEST_F(MahjongEditorPanelModelTest, TheButtonsRunTheCheats) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC", "hands": 8})"));

        ClickDone(MahjongDebugCommands::kFinishHand);
        EXPECT_EQ(View().phase, "hand_over");
        EXPECT_EQ(View().actor, "nobody");
        ClickDone(MahjongDebugCommands::kNextHand);
        EXPECT_EQ(View().phase, "playing");
        ClickDone(MahjongDebugCommands::kToggleSeat, "2");
        EXPECT_EQ(View().seats[2].kind, "person");
        ClickDone(MahjongDebugCommands::kToggleSeat, "2");
        EXPECT_EQ(View().seats[2].kind, "computer");
        ClickDone(MahjongDebugCommands::kFinishMatch);
        EXPECT_EQ(View().phase, "match_over");
        EXPECT_EQ(View().hand, "8 of 8");
    }

    TEST_F(MahjongEditorPanelModelTest, TheTypedValuesReachTheCheats) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP"})"));
        View().tiles = kPanelHand;
        View().draws = "Ew 2s";
        View().dealSeat = kSeat2;
        View().wallSeed = "9";
        ClickDone(MahjongDebugCommands::kDeal);

        EXPECT_EQ(game->GetLocalMatch().East(), kSeat2);
        EXPECT_EQ(Session().Seed(), 9u);
        EXPECT_EQ(game->GetLocalMatch().Hand().Capture().drawnTile, T("Ew"));
        EXPECT_EQ(game->GetLocalMatch().Hand().Capture().live.front(), T("2s"));

        View().handNumber = 3;
        View().wallSeed = "10";
        ClickDone(MahjongDebugCommands::kHand);
        EXPECT_EQ(game->GetLocalMatch().HandsPlayed(), 2);
        EXPECT_EQ(Session().Seed(), 10u);

        // No seat and no seed named: the first person, the seed of the match
        View().draws.clear();
        View().dealSeat = kNoSeat;
        View().wallSeed.clear();
        ClickDone(MahjongDebugCommands::kDeal);
        EXPECT_EQ(game->GetLocalMatch().East(), kSeat0);
        EXPECT_EQ(Session().Seed(), 10u);
    }

    TEST_F(MahjongEditorPanelModelTest, AHandOfTheExtraWindIsCountedPastTheTotal) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP", "rules": "riichi"})"));
        View().handNumber = 11;
        ClickDone(MahjongDebugCommands::kHand);

        EXPECT_EQ(View().hand, "11 of 8");
    }

    TEST_F(MahjongEditorPanelModelTest, ARefusalIsToldAndChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "hands": 8})"));
        ClickRefused(MahjongDebugCommands::kNextHand);
        ClickRefused(MahjongDebugCommands::kDeal);

        View().tiles = "1p  2p";
        ClickRefused(MahjongDebugCommands::kDeal);
        View().tiles = kPanelHand;
        View().draws = "xx";
        ClickRefused(MahjongDebugCommands::kDeal);
        View().draws.clear();
        View().dealSeat = 4;
        ClickRefused(MahjongDebugCommands::kDeal);
        View().dealSeat = kNoSeat;
        for (const char* seed : {"abc", "-1", "4294967296", "1 "}) {
            View().wallSeed = seed;
            ClickRefused(MahjongDebugCommands::kDeal);
            ClickRefused(MahjongDebugCommands::kHand);
        }
        View().wallSeed.clear();
        View().handNumber = 9;
        ClickRefused(MahjongDebugCommands::kHand);

        ClickDone(MahjongDebugCommands::kDeal);
    }

    TEST_F(MahjongEditorPanelModelTest, AnArgumentThatIsNoSeatDoesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        const uint64_t version = Session().Version();
        for (const char* argument : {"", "4", "-1", "1x", "seat"}) {
            Click(MahjongDebugCommands::kToggleSeat, argument);
            EXPECT_EQ(Session().Version(), version) << argument;
            EXPECT_TRUE(View().status.empty()) << argument;
        }
    }

    TEST_F(MahjongEditorPanelModelTest, OnlyThePanelsOwnCommandsAreTaken) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        const uint64_t version = Session().Version();
        for (const char* command : {"", "mahjong.finish_hand", "mahjongDebug.finish", "gamePanel.reset"}) {
            EXPECT_FALSE(IsMahjongDebugCommand(command)) << command;
            EXPECT_FALSE(model->RunCommand(command, {})) << command;
        }
        EXPECT_EQ(Session().Version(), version);
    }

}  // namespace BECore::Mahjong::Tests

#endif  // BE_WITH_EDITOR
