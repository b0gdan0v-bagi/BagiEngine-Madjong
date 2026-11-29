#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Games/GameText.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>

/**
 * The game owns the recorder of the tester upload (`MahjongGame::GetUpload()`, `MatchUpload.h`) in the chain of its session. The game
 * is built directly (no scene).
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 7;
        constexpr uint32_t kOtherSeed = 8;
        constexpr int kEventsKept = 20;
        constexpr const char* kFolderStem = "bagi-mahjong-game-upload";
        constexpr const char* kSaveFolderStem = "bagi-mahjong-game-upload-saves";
        constexpr const char* kMatchFile = "match.save";
        constexpr const char* kLiveMatchFile = "match-live.save";

        bool Is32HexDigits(StringView text) {
            return text.size() == 32 && text.find_first_not_of("0123456789abcdef") == StringView::npos;
        }

        class MahjongGameUploadTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                _logsBefore = MatchLogDirectory();
                _savesBefore = MatchSaveDirectory();
                folder = TestTempPath(kFolderStem);
                saves = TestTempPath(kSaveFolderStem);
                SetMatchLogDirectory(folder);
                game = New<MahjongGame>();
                game->SetSeats(kAllComputers);
                game->SetSettings(ShortMatch());
            }

            void TearDown() override {
                game.Reset();
                SetMatchLogDirectory(_logsBefore);
                SetMatchSaveDirectory(_savesBefore);
                RemoveDirectory(folder);
                RemoveDirectory(saves);
            }

            void Upload() {
                game->GetUpload().SetSink(&sink);
                game->GetUpload().SetConsent(UploadConsent::Granted, false);
            }

            void PlayHand() {
                TableSession& session = game->GetSession();
                session.RunComputers();
                ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
                ASSERT_TRUE(session.NextHand().has_value());
            }

            void PlayMatch() {
                ASSERT_TRUE(PlayOutMatch(game->GetSession()));
            }

            IntrusivePtr<MahjongGame> game;
            FakeUploadSink sink;
            Path folder;
            /// Saving goes here only in a case that points the save folder at it.
            Path saves;

        private:
            Path _logsBefore;
            Path _savesBefore;
        };

    }  // namespace

    TEST_F(MahjongGameUploadTest, WithTheDefaultsTheGameSendsNothingAndItsFileLogIsTheWholeMatch) {
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayMatch());
        game->Stop();
        EXPECT_FALSE(game->GetUpload().IsRecording());
        EXPECT_EQ(game->GetUpload().Consent(), UploadConsent::Unasked);

        // even with a sink set, no consent is nothing
        game->GetUpload().SetSink(&sink);
        ASSERT_TRUE(game->StartMatch(kOtherSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayMatch());
        game->Stop();
        EXPECT_TRUE(sink.pieces.empty());

        const Path file = game->GetMatchLog().FilePath();
        ASSERT_FALSE(file.Empty());
        const auto events = ParseMatchLog(ReadFile(file));
        ASSERT_TRUE(events.has_value());
        ASSERT_FALSE(events->empty());
        EXPECT_EQ(events->back().kind, MatchLogKind::End);
        EXPECT_EQ(events->front().seed, kOtherSeed);
    }

    TEST_F(MahjongGameUploadTest, APlayedMatchReachesTheSinkAsPiecesThatAssembleAndReplay) {
        Upload();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayMatch());

        ASSERT_EQ(sink.pieces.size(), static_cast<size_t>(kShortMatchHands) + 1);
        EXPECT_EQ(sink.pieces.back().end, UploadPieceEnd::Ended);
        for (const UploadPiece& piece : sink.pieces) {
            EXPECT_FALSE(piece.consentRemembered);
        }
        const auto assembled = AssemblePieces(sink.pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        ASSERT_TRUE(ExpectReplays(*assembled));
        EXPECT_EQ(String(assembled->c_str(), assembled->size()), ReadFile(game->GetMatchLog().FilePath())) << "the writer still gets every event";
    }

    TEST_F(MahjongGameUploadTest, StopInTheMiddleOfAMatchSendsAnAbandonedPiece) {
        Upload();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->GetSession().RunComputers();
        game->Stop();

        ASSERT_FALSE(sink.pieces.empty());
        EXPECT_EQ(sink.pieces.back().end, UploadPieceEnd::Abandoned);
        const auto assembled = AssemblePieces(sink.pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        ASSERT_TRUE(ExpectReplays(*assembled));

        const size_t sent = sink.pieces.size();
        game->Stop();
        EXPECT_EQ(sink.pieces.size(), sent) << "a second Stop has nothing to give up";
    }

    TEST_F(MahjongGameUploadTest, TheMatchDealtBehindThePanelIsNotUploaded) {
        Upload();
        game->GetUpload().SetRecording(false);  // what BeginMatch(seed, false) does for the match Start() deals
        ASSERT_TRUE(game->GetSession().StartMatch(ShortMatch(), kSeed, kAllComputers).has_value());
        EXPECT_FALSE(game->GetUpload().IsRecording());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->Stop();
        EXPECT_TRUE(sink.pieces.empty());
    }

    TEST_F(MahjongGameUploadTest, APositionSetByTheControlIsNotUploadedAndItsFileLogReplays) {
        Upload();
        ASSERT_TRUE(SetStateText(*game->AsControllable(), JsonWith("{}", "/deal", FixedDealText(MakeSamplePosition().deal))).has_value());
        EXPECT_FALSE(game->GetUpload().IsRecording());
        ASSERT_NO_FATAL_FAILURE(PlayMatch());
        game->Stop();
        EXPECT_TRUE(sink.pieces.empty());

        const String text = ReadFile(game->GetMatchLog().FilePath());
        const auto events = ParseMatchLog(StringView(text.c_str(), text.size()));
        ASSERT_TRUE(events.has_value()) << events.error().c_str();
        ASSERT_FALSE(events->empty());
        ASSERT_TRUE(events->front().state.has_value());
        EXPECT_EQ(events->front().state->deal, MakeSamplePosition().deal);
        ASSERT_TRUE(ExpectReplays(text));

        // the next match of a person is uploaded again
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        EXPECT_TRUE(game->GetUpload().IsRecording());
    }

    TEST_F(MahjongGameUploadTest, ALogSetByTheControlIsNotUploaded) {
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->Stop();
        const String text = ReadFile(game->GetMatchLog().FilePath());

        Upload();
        const String quoted = WriteToText([&](JsonWriter& writer) { writer.Value(StringView(text.c_str(), text.size())); });
        const String request = JsonWith(Format("{{\"seats\": \"PPPP\", \"until\": {}}}", kEventsKept), "/log", quoted);
        ASSERT_TRUE(SetStateText(*game->AsControllable(), request).has_value());
        EXPECT_FALSE(game->GetUpload().IsRecording());
        game->Stop();
        EXPECT_TRUE(sink.pieces.empty());
    }

    TEST_F(MahjongGameUploadTest, TheMatchIdIs32HexDigitsAndTwoMatchesDiffer) {
        Upload();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());  // the same seed: the id has nothing of it
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->Stop();

        Vector<String> ids;
        for (const UploadPiece& piece : sink.pieces) {
            const String id(piece.matchId.c_str(), piece.matchId.size());
            if (ids.empty() || ids.back() != id) {
                ids.push_back(id);
            }
        }
        ASSERT_EQ(ids.size(), 2u);
        EXPECT_NE(ids[0], ids[1]);
        for (const String& id : ids) {
            EXPECT_TRUE(Is32HexDigits(id)) << id;
        }
    }

    TEST_F(MahjongGameUploadTest, OnlyThirtyTwoLowerCaseHexDigitsAreAMatchId) {
        EXPECT_TRUE(Is32HexDigits("0123456789abcdef0123456789abcdef"));
        for (const StringView other : {
                 "",
                 "0123456789abcdef0123456789abcde",
                 "0123456789abcdef0123456789abcdef0",
                 "0123456789abcdeF0123456789abcdef",
                 "0123456789abcdeg0123456789abcdef",
                 "0123456789abcde-0123456789abcdef",
                 "0123456789abcde 0123456789abcdef",
             }) {
            EXPECT_FALSE(Is32HexDigits(other)) << String(other);
        }
    }

    TEST_F(MahjongGameUploadTest, AContinuedSavedMatchIsNotUploadedButIsStillSavedAndTheNextMatchIs) {
        SetMatchSaveDirectory(saves);

        // A match left behind in the middle of a hand, by a game that uploads nothing
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->GetSession().RunComputers();
        game->FlushSave();
        const String saved = ReadFile(saves / kMatchFile);
        ASSERT_FALSE(saved.empty());
        game.Reset();

        game = New<MahjongGame>();
        Upload();
        game->Start();
        ASSERT_TRUE(game->CanContinue());
        EXPECT_FALSE(game->GetUpload().IsRecording()) << "the replay of the saved events must not record the match again";
        EXPECT_TRUE(sink.pieces.empty());
        ASSERT_TRUE(game->ContinueMatch());
        game->GetSession().RunComputers();
        ASSERT_EQ(game->GetSession().GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(game->GetSession().NextHand().has_value());
        game->GetSession().RunComputers();
        EXPECT_TRUE(sink.pieces.empty()) << "a hand of the continued match is not sent";

        game->FlushSave();
        const String atHandEnd = ReadFile(saves / kMatchFile);
        EXPECT_NE(atHandEnd, saved) << "the continued match goes on being saved";
        ASSERT_TRUE(game->GetSession().NextHand().has_value());
        ASSERT_TRUE(game->GetSession().StepComputer().has_value());
        game->FlushSave();
        EXPECT_EQ(ReadFile(saves / kMatchFile), atHandEnd);
        EXPECT_TRUE(PathExists(saves / kLiveMatchFile)) << "a move goes to the live copy";
        game->Stop();
        EXPECT_NE(ReadFile(saves / kMatchFile), atHandEnd) << "which the match follows when the game stops";
        EXPECT_TRUE(sink.pieces.empty()) << "and giving it up says nothing to the store";

        // The next match the person begins is recorded again
        ASSERT_TRUE(game->StartMatch(kOtherSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayMatch());
        ASSERT_EQ(sink.pieces.size(), static_cast<size_t>(kShortMatchHands) + 1);
        const auto assembled = AssemblePieces(sink.pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        ASSERT_TRUE(ExpectReplays(*assembled));
    }

}  // namespace BECore::Mahjong::Tests
