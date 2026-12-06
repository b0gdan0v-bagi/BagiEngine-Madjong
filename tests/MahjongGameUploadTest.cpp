#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Games/GameText.h>
#include <Mahjong/BuildInfo.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Platform.h>
#include <Mahjong/Save/MatchSaveStore.h>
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
        constexpr int kPumpSteps = 400;
        constexpr double kPumpStepSeconds = 5.0;  // past the first back-off in a dozen steps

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

            /// The visit's uploader posts to the fake store through @p target, the way the scene's component arms it.
            void UploadTo(WebUploadSink& target, UploadConsent consent = UploadConsent::Granted) {
                target.SetPoster(&server);
                game->GetUpload().SetSink(&target);
                game->GetUpload().SetConsent(consent, true);
            }

            /// The sink posts what it holds, answers and back-offs included, until its queue is empty.
            void Drain(WebUploadSink& target) {
                for (int step = 0; step < kPumpSteps && (target.QueuedPieces() > 0 || target.IsPosting()); ++step) {
                    _now += kPumpStepSeconds;
                    target.Pump(_now);
                }
                ASSERT_EQ(target.QueuedPieces(), 0U);
            }

            /// A visit that ends with no `Stop()`: the saves are in `saves`, @p settled hands are played and one move of the next, then
            /// the save is written (twice with @p liveCopy, so the live slot holds the last move). The match id is the uploader's.
            String FirstVisit(WebUploadSink& target, int settled, bool liveCopy = false) {
                SetMatchSaveDirectory(saves);
                UploadTo(target);
                EXPECT_TRUE(game->StartMatch(kSeed).has_value());
                for (int hand = 0; hand < settled; ++hand) {
                    PlayHand();
                }
                game->FlushSave();
                if (liveCopy) {
                    EXPECT_TRUE(game->GetSession().StepComputer().has_value());
                    game->FlushSave();
                }
                return game->GetUpload().MatchId();
            }

            /// The page is loaded again: a new game over the same saves, its uploader armed before `Start()` (the game tries the take-over).
            void SecondVisit(WebUploadSink& target, UploadConsent consent = UploadConsent::Granted) {
                game = New<MahjongGame>();
                UploadTo(target, consent);
                game->Start();
            }

            /// The continued match played out and posted: one complete log in the store under @p id, none refused.
            void ExpectOneCompleteLog(StringView id, WebUploadSink& target) {
                ASSERT_TRUE(game->ContinueMatch());
                ASSERT_NO_FATAL_FAILURE(PlayMatch());
                ASSERT_NO_FATAL_FAILURE(Drain(target));
                EXPECT_EQ(server.MatchCount(), 1U) << "one id";
                EXPECT_EQ(server.Conflicts(), 0U);
                EXPECT_EQ(target.Counters().droppedMatches, 0U);
                Vector<MatchLogEvent> events;
                ASSERT_TRUE(ExpectReplays(server.Assembled(id), &events));
                int settlements = 0;
                for (const MatchLogEvent& event : events) {
                    settlements += event.kind == MatchLogKind::Settlement ? 1 : 0;
                }
                EXPECT_EQ(settlements, kShortMatchHands) << "every hand played";
                EXPECT_EQ(events.back().kind, MatchLogKind::End);
            }

            /// A second visit with @p consent (not a yes) sends nothing, and after it the slots hold no id, so a third visit with a yes does not
            /// send that match either.
            void ExpectAVisitThatSaidNoForgetsTheMatch(UploadConsent consent) {
                WebUploadSink third;
                const String id = FirstVisit(web, 1);
                ASSERT_NE(ReadFile(saves / kMatchFile).find(id.c_str()), String::npos);
                game.Reset();

                SecondVisit(webAfterReload, consent);
                ASSERT_TRUE(game->CanContinue());
                EXPECT_FALSE(game->GetUpload().IsRecording());
                game->FlushSave();
                EXPECT_EQ(ReadFile(saves / kMatchFile).find(id.c_str()), String::npos) << "the slot holds no id after a visit that said no";
                ASSERT_TRUE(game->ContinueMatch());
                ASSERT_TRUE(game->GetSession().StepComputer().has_value());
                game->FlushSave();
                ASSERT_NO_FATAL_FAILURE(Drain(webAfterReload));
                EXPECT_TRUE(server.posts.empty());
                if (PathExists(saves / kLiveMatchFile)) {
                    EXPECT_EQ(ReadFile(saves / kLiveMatchFile).find(id.c_str()), String::npos);
                }
                game.Reset();

                SecondVisit(third);
                ASSERT_TRUE(game->CanContinue());
                EXPECT_FALSE(game->GetUpload().IsRecording());
                ASSERT_TRUE(game->ContinueMatch());
                ASSERT_NO_FATAL_FAILURE(PlayMatch());
                ASSERT_NO_FATAL_FAILURE(Drain(third));
                EXPECT_TRUE(server.posts.empty());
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
            FakeMatchServer server;
            WebUploadSink web;
            WebUploadSink webAfterReload;
            double _now = 0.0;  // the clock of the sinks' pumps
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

    TEST_F(MahjongGameUploadTest, AContinuedSavedMatchWithNoIdIsNotUploadedButIsStillSavedAndTheNextMatchIs) {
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
        ASSERT_EQ(sink.pieces.size(), game->GetMatch().History().size() + 1) << "a piece for each settled hand and one for the end";
        const auto assembled = AssemblePieces(sink.pieces);
        ASSERT_TRUE(assembled.has_value()) << assembled.error().c_str();
        ASSERT_TRUE(ExpectReplays(*assembled));
    }

    TEST_F(MahjongGameUploadTest, AMatchContinuedAfterAReloadGoesOnUnderItsIdAndTheStoreHoldsOneCompleteLog) {
        const String id = FirstVisit(web, 1);
        ASSERT_TRUE(IsValidMatchId(id));
        ASSERT_NO_FATAL_FAILURE(Drain(web));
        const size_t sentBefore = server.posts.size();
        ASSERT_GE(sentBefore, 1U);
        EXPECT_NE(ReadFile(saves / kMatchFile).find(id.c_str()), String::npos) << "the save holds the id the pieces carry";
        game.Reset();

        ASSERT_NO_FATAL_FAILURE(SecondVisit(webAfterReload));
        ASSERT_TRUE(game->CanContinue());
        EXPECT_TRUE(game->GetUpload().IsRecording());
        EXPECT_EQ(game->GetUpload().MatchId(), id);
        ASSERT_NO_FATAL_FAILURE(Drain(webAfterReload));
        ASSERT_GT(server.posts.size(), sentBefore) << "the pieces already sent go out again";
        for (size_t post = 0; post < sentBefore; ++post) {
            EXPECT_EQ(server.posts[sentBefore + post].path, server.posts[post].path);
            EXPECT_EQ(server.posts[sentBefore + post].body, server.posts[post].body) << "the same bytes";
        }
        ASSERT_NO_FATAL_FAILURE(ExpectOneCompleteLog(id, webAfterReload));
    }

    TEST_F(MahjongGameUploadTest, AMatchContinuedFromTheLiveCopyGoesOnUnderItsId) {
        const String id = FirstVisit(web, 1, true);
        ASSERT_TRUE(PathExists(saves / kLiveMatchFile));
        EXPECT_NE(ReadFile(saves / kLiveMatchFile).find(id.c_str()), String::npos);
        game.Reset();

        ASSERT_NO_FATAL_FAILURE(SecondVisit(webAfterReload));
        ASSERT_TRUE(game->CanContinue());
        EXPECT_EQ(game->GetUpload().MatchId(), id);
        ASSERT_NO_FATAL_FAILURE(ExpectOneCompleteLog(id, webAfterReload));
    }

    TEST_F(MahjongGameUploadTest, ALostAnswerIsNoLossTheStoreHasThePieceAndTheRepostIsAccepted) {
        server.LoseAnswerOf(1);
        const String id = FirstVisit(web, 2);
        for (int step = 0; step < kPumpSteps && web.Counters().retried == 0; ++step) {
            _now += 1.0;
            web.Pump(_now);
        }
        ASSERT_EQ(web.Counters().retried, 1U) << "the answer of piece 1 did not come";
        ASSERT_EQ(server.PieceCount(id), 2U) << "the store has it";
        game.Reset();

        ASSERT_NO_FATAL_FAILURE(SecondVisit(webAfterReload));
        ASSERT_NO_FATAL_FAILURE(ExpectOneCompleteLog(id, webAfterReload));
    }

    TEST_F(MahjongGameUploadTest, PiecesCutButNeverPostedBeforeTheReloadReachTheStoreInOrderAfterIt) {
        const String id = FirstVisit(web, 2);  // `web` is never pumped
        ASSERT_TRUE(server.posts.empty());
        game.Reset();

        ASSERT_NO_FATAL_FAILURE(SecondVisit(webAfterReload));
        ASSERT_NO_FATAL_FAILURE(ExpectOneCompleteLog(id, webAfterReload));
        ASSERT_GE(server.posts.size(), 3U);
        EXPECT_EQ(server.posts[0].path, "/matches/" + id + "/0");
        EXPECT_EQ(server.posts[1].path, "/matches/" + id + "/1");
    }

    TEST_F(MahjongGameUploadTest, ADeclinedVisitSendsAndRecordsNothingAndTheSlotForgetsTheId) {
        ASSERT_NO_FATAL_FAILURE(ExpectAVisitThatSaidNoForgetsTheMatch(UploadConsent::Declined));
    }

    TEST_F(MahjongGameUploadTest, AnUnaskedVisitSendsAndRecordsNothingAndTheSlotForgetsTheId) {
        ASSERT_NO_FATAL_FAILURE(ExpectAVisitThatSaidNoForgetsTheMatch(UploadConsent::Unasked));
    }

    TEST_F(MahjongGameUploadTest, ANicknameTypedInTheSecondVisitDoesNotChangeTheRepostedFirstPiece) {
        game->GetLocalSession().SetLogOrigin(MakeMatchOrigin(kBrowserBuild, "Anna"));
        const String id = FirstVisit(web, 1);
        ASSERT_NO_FATAL_FAILURE(Drain(web));
        const String first = server.posts.front().body;
        ASSERT_NE(first.find("Anna"), String::npos);
        game.Reset();

        // The scene's order: the game starts, then the component applies the choice and takes the saved match on
        game = New<MahjongGame>();
        game->Start();
        EXPECT_FALSE(game->GetUpload().IsRecording()) << "nothing takes it on before the component arms the uploader";
        game->GetLocalSession().SetLogOrigin(MakeMatchOrigin(kBrowserBuild, "Bo"));
        UploadTo(webAfterReload);
        EXPECT_TRUE(game->ResumeUpload());
        ASSERT_NO_FATAL_FAILURE(Drain(webAfterReload));
        EXPECT_EQ(server.Conflicts(), 0U);
        EXPECT_EQ(server.Assembled(id).substr(0, first.size()), first);
        EXPECT_EQ(server.Assembled(id).find("\"Bo\""), String::npos);
        EXPECT_FALSE(game->ResumeUpload()) << "the id is spent by the first try";
    }

    TEST_F(MahjongGameUploadTest, AFlushBeforeTheComponentArmsTheUploaderKeepsTheIdOfTheSavedMatch) {
        const String id = FirstVisit(web, 1);
        game.Reset();

        game = New<MahjongGame>();
        game->Start();
        game->FlushSave();
        ASSERT_TRUE(game->ContinueMatch());
        ASSERT_TRUE(game->GetSession().StepComputer().has_value());
        game->FlushSave();
        EXPECT_NE(ReadFile(saves / kMatchFile).find(id.c_str()), String::npos);
        if (PathExists(saves / kLiveMatchFile)) {
            EXPECT_NE(ReadFile(saves / kLiveMatchFile).find(id.c_str()), String::npos);
        }
        game->Stop();
        EXPECT_NE(ReadFile(saves / kMatchFile).find(id.c_str()), String::npos);
    }

    TEST_F(MahjongGameUploadTest, ASaveWithAnInvalidIdOpensAsBeforeAndIsNotUploaded) {
        const String id = FirstVisit(web, 1);
        game.Reset();
        {
            MatchSaveStore store(CoreManager::GetFileSystem());
            ASSERT_TRUE(store.Open(saves));
            const auto events = store.LoadMatch();
            ASSERT_TRUE(events.has_value());
            ASSERT_TRUE(store.SaveMatch(*events, "0123456789ABCDEF0123456789ABCDEF"));
        }

        ASSERT_NO_FATAL_FAILURE(SecondVisit(webAfterReload));
        ASSERT_TRUE(game->CanContinue());
        EXPECT_FALSE(game->GetUpload().IsRecording());
        ASSERT_TRUE(game->ContinueMatch());
        ASSERT_NO_FATAL_FAILURE(PlayMatch());
        ASSERT_NO_FATAL_FAILURE(Drain(webAfterReload));
        EXPECT_TRUE(server.posts.empty());
    }

    TEST_F(MahjongGameUploadTest, ANewMatchAfterTheReloadGivesTheOldIdItsAbandonedPieceAndSavesTheNewId) {
        const String id = FirstVisit(web, 1);
        game.Reset();

        ASSERT_NO_FATAL_FAILURE(SecondVisit(webAfterReload));
        ASSERT_EQ(game->GetUpload().MatchId(), id);
        ASSERT_NO_FATAL_FAILURE(Drain(webAfterReload));
        const size_t settledPieces = server.PieceCount(id);
        ASSERT_TRUE(game->StartMatch(kOtherSeed).has_value());
        const String other = game->GetUpload().MatchId();
        EXPECT_TRUE(IsValidMatchId(other));
        EXPECT_NE(other, id);
        game->FlushSave();
        ASSERT_NO_FATAL_FAILURE(Drain(webAfterReload));

        EXPECT_EQ(server.MatchCount(), 1U) << "the new match has no piece yet";
        const Vector<FakeMatchServer::Post>& posts = server.posts;
        const FakeMatchServer::Post& last = posts.back();
        EXPECT_EQ(last.path.rfind("/matches/" + id + "/", 0), 0U);
        EXPECT_EQ(last.path, "/matches/" + id + "/" + BECore::ToString(settledPieces)) << "the rest of the match as the next piece, once";
        EXPECT_EQ(server.PieceCount(id), settledPieces + 1);
        EXPECT_TRUE(ExpectReplays(server.Assembled(id)));
        const String saved = ReadFile(saves / kMatchFile);
        EXPECT_NE(saved.find(other.c_str()), String::npos);
        EXPECT_EQ(saved.find(id.c_str()), String::npos);
        EXPECT_EQ(server.Conflicts(), 0U);
    }

    TEST_F(MahjongGameUploadTest, StopLeavesAMatchThatTheSaveHoldsOpenAndStillGivesUpOneThatNoSaveHolds) {
        SetMatchSaveDirectory(saves);
        Upload();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->FlushSave();
        const String id = game->GetUpload().MatchId();
        game->GetSession().RunComputers();
        game->Stop();
        ASSERT_FALSE(sink.pieces.empty());
        for (const UploadPiece& piece : sink.pieces) {
            EXPECT_NE(piece.end, UploadPieceEnd::Abandoned);
            EXPECT_EQ(piece.matchId, id);
        }
        EXPECT_NE(ReadFile(saves / kMatchFile).find(id.c_str()), String::npos);

        // A match that no save holds (saving is off) is given up as before
        SetMatchSaveDirectory(Path());
        game = New<MahjongGame>();
        FakeUploadSink unsaved;
        game->GetUpload().SetSink(&unsaved);
        game->GetUpload().SetConsent(UploadConsent::Granted, false);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        game->GetSession().RunComputers();
        game->Stop();
        ASSERT_FALSE(unsaved.pieces.empty());
        EXPECT_EQ(unsaved.pieces.back().end, UploadPieceEnd::Abandoned);
    }

}  // namespace BECore::Mahjong::Tests
