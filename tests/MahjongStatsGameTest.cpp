#include <BECore/File/File.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Logger/LogEvent.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/LogRecorder.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Table/ScoreText.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/GameFileEnvironments.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/ShippedThemes.h>
#include <tests/StringsTestSupport.h>
#include <tests/TutorialTestSupport.h>

/** What of a game's play goes into its statistics (`MahjongGameStats.cpp`), each hand and match once, across `Continue` too. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        /// A match of this seed has hands the person wins, hands it gives away and hands of the others
        constexpr uint32_t kSeed = 4;
        constexpr const char* kFolderPrefix = "BagiMahjongStatsGameTest";
        constexpr const char* kDate = "2026-12-03";
        constexpr const char* kStatsFile = "stats.save";
        constexpr const char* kMatchFile = "match.save";
        constexpr const char* kLiveMatchFile = "match-live.save";
        constexpr int kPersonActionsIntoTheHand = 2;
        constexpr const char* kTableOfOnePerson = R"({"seed": 5, "seats": "PCCC", "hands": 8})";

        /// How each hand of a match ended as the table showed it, by the hand's number: a hand seen again after `Continue` stays one hand.
        class HandNotes {
        public:
            void Note(const MahjongGame& game) {
                const Match& match = game.GetLocalMatch();
                ASSERT_EQ(match.Hand().GetPhase(), Phase::Finished);
                const size_t index = match.History().size();
                if (_hands.size() <= index) {
                    _hands.resize(index + 1);
                }
                _hands[index] = Hand{*match.Hand().Result(), SettleHand(match.Hand()).scores};
            }

            /// The numbers of the person at `person` that the noted hands come to.
            MahjongRulesStats Of(Seat person) const {
                MahjongRulesStats sums;
                for (const Optional<Hand>& hand : _hands) {
                    EXPECT_TRUE(hand.has_value()) << "a hand was not noted";
                    if (!hand) {
                        continue;
                    }
                    const HandResult& result = hand->result;
                    ++sums.hands;
                    if (result.kind == ResultKind::Drawn) {
                        ++sums.handsDrawn;
                    } else if (result.winner == person) {
                        const int score = hand->scores[person];
                        ++sums.handsWon;
                        sums.wonScoreSum += score;
                        sums.best.score = eastl::max(sums.best.score, score);
                    } else if (result.from == person) {
                        ++sums.handsGivenAway;
                    }
                }
                return sums;
            }

        private:
            struct Hand {
                HandResult result;
                SeatScores scores{};
            };
            Vector<Optional<Hand>> _hands;
        };

        void ExpectHands(const MahjongRulesStats& counted, const MahjongRulesStats& expected) {
            EXPECT_EQ(counted.hands, expected.hands);
            EXPECT_EQ(counted.handsWon, expected.handsWon);
            EXPECT_EQ(counted.handsGivenAway, expected.handsGivenAway);
            EXPECT_EQ(counted.handsDrawn, expected.handsDrawn);
            EXPECT_EQ(counted.wonScoreSum, expected.wonScoreSum);
            EXPECT_EQ(counted.best.score, expected.best.score);
        }

        class MahjongStatsGameTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
                EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
                folder = TestTempDirectory(kFolderPrefix);
                RemoveDirectory(folder);
                SetMatchSaveDirectory(folder);
                game = StartedGame();
            }

            void TearDown() override {
                game.Reset();
                SetMatchSaveDirectory(Path());
                RemoveDirectory(folder);
                CoreManager::GetUIStrings().Clear();
                CoreManager::GetUIThemes().Clear();
            }

            /// A game that starts on the folder as the executable does.
            static IntrusivePtr<MahjongGame> StartedGame() {
                IntrusivePtr<MahjongGame> started = New<MahjongGame>();
                started->SetStatsDate([] { return String(kDate); });
                started->Start();
                return started;
            }

            /// An 8-hand match that is begun as `Setup` begins one.
            void Begin(const SeatSetup& seats = PersonAt(kSeat0), uint32_t seed = kSeed) {
                MahjongSettings settings = game->GetSettings();
                settings.handsPerMatch = kShortMatchHands;
                game->SetSettings(settings);
                game->SetSeats(seats);
                ASSERT_TRUE(game->StartMatch(seed).has_value());
            }

            TableSession& Session() {
                return game->GetLocalSession();
            }

            void PlayHand() {
                ASSERT_NO_FATAL_FAILURE(PlayHandWithStandIn(Session(), game->GetLocalMatch(), standIn));
                ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
            }

            void NextHand() {
                ASSERT_TRUE(Session().NextHand().has_value());
            }

            /// `count` hands of the match are played, each settled.
            void PlayHands(int count) {
                for (int hand = 0; hand < count; ++hand) {
                    ASSERT_NO_FATAL_FAILURE(PlayHand());
                    ASSERT_NO_FATAL_FAILURE(NextHand());
                }
            }

            void PlayToTheEnd() {
                while (Session().GetPhase() != SessionPhase::MatchOver) {
                    ASSERT_NO_FATAL_FAILURE(PlayHands(1));
                }
            }

            /// The person has acted `actions` times in a hand that goes on, and is to act again or a computer is.
            void ActInTheHand(int actions) {
                for (int acted = 0; acted < actions;) {
                    ASSERT_EQ(Session().GetPhase(), SessionPhase::Playing);
                    acted += Session().ActorIsPerson() ? 1 : 0;
                    ASSERT_NO_FATAL_FAILURE(PlayStepWithStandIn(Session(), game->GetLocalMatch(), standIn));
                }
                ASSERT_EQ(Session().GetPhase(), SessionPhase::Playing);
            }

            /// The game is closed, and the next one takes the saved match up.
            void Restart() {
                game->Stop();
                game = StartedGame();
                ASSERT_TRUE(game->CanContinue());
                ASSERT_TRUE(game->ContinueMatch());
            }

            /// The hands counted over all presets.
            int64_t CountedHands() const {
                return TotalsOverAll(game->GetStats(), StatsSource::Device).sums.hands;
            }

            void ExpectNothingCounted() const {
                EXPECT_TRUE(game->GetStats().totals.empty());
                EXPECT_TRUE(game->GetStats().recent.empty());
            }

            /// A hand of the match on the table is played, and nothing comes of it.
            void ExpectAHandUncounted() {
                ASSERT_NO_FATAL_FAILURE(PlayHand());
                ExpectNothingCounted();
            }

            Path Slot(const char* name) const {
                return folder / name;
            }

            MahjongStatsSave StoredStats() const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                EXPECT_TRUE(store.Open(folder));
                auto loaded = store.LoadStats();
                EXPECT_TRUE(loaded.has_value());
                return loaded ? std::move(*loaded) : MahjongStatsSave{};
            }

            /// The id the match slot holds for the statistics.
            String SavedStatsId() const {
                MatchSaveStore store(CoreManager::GetFileSystem());
                EXPECT_TRUE(store.Open(folder));
                String id = "unread";
                EXPECT_TRUE(store.LoadMatch(nullptr, &id).has_value());
                return id;
            }

            /// The events of a match of `seats` a few moves into its first hand, as a save or a log keeps them.
            static Vector<MatchLogEvent> LoggedEvents(const SeatSetup& seats) {
                SessionTable table;
                MatchLog log;
                table.session.SetLogSink(&log);
                table.StartShort(seats);
                ComputerPlayer player(kSessionSeed);
                for (int step = 0; step < 3; ++step) {
                    PlayStepWithStandIn(table.session, table.match, player);
                }
                return log.Events();
            }

            /// The folder holds `events` as the saved match with `statsId` and nothing else; the next game continues it.
            void ContinueSaved(const Vector<MatchLogEvent>& events, StringView statsId) {
                game->Stop();
                game.Reset();
                RemoveDirectory(folder);
                {
                    MatchSaveStore store(CoreManager::GetFileSystem());
                    ASSERT_TRUE(store.Open(folder));
                    ASSERT_TRUE(store.SaveMatch(events, {}, statsId));
                }
                game = StartedGame();
                ASSERT_TRUE(game->ContinueMatch());
            }

            Path folder;
            IntrusivePtr<MahjongGame> game;
            ComputerPlayer standIn{kSeed};
        };

    }  // namespace

    TEST_F(MahjongStatsGameTest, AMatchOfOnePersonIsCountedByItsHandsAndItsEnd) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        ASSERT_NO_FATAL_FAILURE(ActInTheHand(1));
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kStatsFile))) << "nothing to write before a hand ends";

        HandNotes notes;
        Vector<Tile> bestTiles;
        int bestScore = -1;
        while (Session().GetPhase() != SessionPhase::MatchOver) {
            ASSERT_NO_FATAL_FAILURE(PlayHand());
            const HandModel& hand = game->GetLocalMatch().Hand();
            ASSERT_NO_FATAL_FAILURE(notes.Note(*game));
            const HandResult result = *hand.Result();
            if (result.kind == ResultKind::Win && result.winner == kSeat0) {
                if (const int score = SettleHand(hand).scores[kSeat0]; score > bestScore) {
                    bestScore = score;
                    bestTiles = WinningTilesOf(result, &hand.GetHand(kSeat0));
                }
            }
            EXPECT_EQ(CountedHands(), static_cast<int64_t>(game->GetLocalMatch().History().size()) + 1);
            game->FlushSave();
            EXPECT_EQ(StoredStats(), game->GetStats()) << "the slot is written at the end of a hand";
            EXPECT_TRUE(game->GetStats().recent.empty());
            ASSERT_NO_FATAL_FAILURE(NextHand());
        }

        const Match& match = game->GetLocalMatch();
        const MahjongStatsSave& stats = game->GetStats();
        ASSERT_EQ(stats.totals.size(), 1u);
        const MahjongRulesStats& classic = stats.totals[0];
        EXPECT_EQ(classic.rules, "classic");
        const MahjongRulesStats expected = notes.Of(kSeat0);
        ASSERT_GT(expected.handsWon, 0) << "the seed has to give the person a win";
        ASSERT_GT(expected.handsGivenAway, 0) << "and a hand given away";
        EXPECT_EQ(expected.hands, static_cast<int64_t>(match.History().size()));
        ExpectHands(classic, expected);
        ASSERT_FALSE(bestTiles.empty());
        const Optional<Vector<Tile>> stored = ParseTiles(StringView(classic.best.tiles.c_str(), classic.best.tiles.size()));
        ASSERT_TRUE(stored.has_value());
        EXPECT_EQ(*stored, bestTiles);
        EXPECT_EQ(classic.best.date, kDate);

        const int own = match.Scores()[kSeat0];
        int place = 1;
        for (const int score : match.Scores()) {
            place += score > own ? 1 : 0;
        }
        EXPECT_EQ(classic.matches, 1);
        EXPECT_EQ(classic.matchScoreSum, own);
        EXPECT_EQ((Array<int64_t, kSeatCount>{classic.firsts, classic.seconds, classic.thirds, classic.fourths}),
                  (Array<int64_t, kSeatCount>{place == 1 ? 1 : 0, place == 2 ? 1 : 0, place == 3 ? 1 : 0, place == 4 ? 1 : 0}));
        ASSERT_EQ(stats.recent.size(), 1u);
        const MahjongRecentMatch& recent = stats.recent[0];
        EXPECT_EQ(recent.date, kDate);
        EXPECT_EQ(recent.rules, "classic");
        EXPECT_EQ(recent.hands, static_cast<int>(match.History().size()));
        EXPECT_EQ(recent.levels, "3,3,3,3");
        EXPECT_EQ(recent.seat, kSeat0);
        EXPECT_EQ(recent.place, place);
        EXPECT_EQ(recent.scores, Vector<int32_t>(match.Scores().begin(), match.Scores().end()));

        game->FlushSave();
        EXPECT_EQ(StoredStats(), stats);
        EXPECT_FALSE(PathExists(Slot(kMatchFile)));
    }

    TEST_F(MahjongStatsGameTest, ContinueCountsEveryHandOnce) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        HandNotes notes;

        ASSERT_NO_FATAL_FAILURE(ActInTheHand(kPersonActionsIntoTheHand));
        ASSERT_NO_FATAL_FAILURE(Restart());  // mid-hand
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        ASSERT_NO_FATAL_FAILURE(notes.Note(*game));
        ASSERT_NO_FATAL_FAILURE(Restart());  // on a score table
        ASSERT_EQ(Session().GetPhase(), SessionPhase::HandOver);
        EXPECT_EQ(CountedHands(), 1);
        ASSERT_NO_FATAL_FAILURE(NextHand());
        game->FlushSave();
        ASSERT_NO_FATAL_FAILURE(Restart());  // between two hands
        EXPECT_EQ(CountedHands(), 1);

        while (Session().GetPhase() != SessionPhase::MatchOver) {
            ASSERT_NO_FATAL_FAILURE(PlayHand());
            ASSERT_NO_FATAL_FAILURE(notes.Note(*game));
            if (game->GetLocalMatch().History().size() % 2 == 0) {
                ASSERT_NO_FATAL_FAILURE(Restart());
            }
            ASSERT_NO_FATAL_FAILURE(NextHand());
        }

        ASSERT_EQ(game->GetStats().totals.size(), 1u);
        ExpectHands(game->GetStats().totals[0], notes.Of(kSeat0));
        EXPECT_EQ(CountedHands(), static_cast<int64_t>(game->GetLocalMatch().History().size()));
        EXPECT_EQ(game->GetStats().totals[0].matches, 1);
        EXPECT_EQ(game->GetStats().recent.size(), 1u);
    }

    // A power loss may keep the synced statistics and lose the moves of the live match
    TEST_F(MahjongStatsGameTest, AHandPlayedAgainAfterAnOlderCheckpointCountsOnce) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        game->FlushSave();
        const String atTheDeal = ReadFile(Slot(kMatchFile));
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->FlushSave();
        game->Stop();
        game.Reset();
        WriteFile(Slot(kMatchFile), atTheDeal);
        ASSERT_FALSE(PathExists(Slot(kLiveMatchFile)));

        game = StartedGame();
        ASSERT_TRUE(game->ContinueMatch());
        ASSERT_EQ(Session().GetPhase(), SessionPhase::Playing);
        EXPECT_EQ(CountedHands(), 1);
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 2);
    }

    // A kill between the write of the statistics and the removal of the finished match
    TEST_F(MahjongStatsGameTest, AFinishedMatchOfferedAgainIsNotCountedAgain) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        String lastScoreTable;
        while (Session().GetPhase() != SessionPhase::MatchOver) {
            ASSERT_NO_FATAL_FAILURE(PlayHand());
            game->FlushSave();
            lastScoreTable = ReadFile(Slot(kMatchFile));
            ASSERT_NO_FATAL_FAILURE(NextHand());
        }
        game->FlushSave();
        ASSERT_FALSE(PathExists(Slot(kMatchFile)));
        const MahjongStatsSave counted = game->GetStats();
        game->Stop();
        game.Reset();
        WriteFile(Slot(kMatchFile), lastScoreTable);

        game = StartedGame();
        ASSERT_TRUE(game->ContinueMatch());
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_EQ(Session().GetPhase(), SessionPhase::MatchOver);
        EXPECT_EQ(game->GetStats(), counted);
    }

    TEST_F(MahjongStatsGameTest, AResetLeavesTheRunningMatchCounted) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        const uint64_t version = game->StatsVersion();
        game->ResetStats();
        EXPECT_NE(game->StatsVersion(), version);
        ExpectNothingCounted();
        game->FlushSave();
        EXPECT_TRUE(StoredStats().totals.empty());
        ASSERT_NO_FATAL_FAILURE(Restart());
        ExpectNothingCounted();
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
    }

    TEST_F(MahjongStatsGameTest, OnlyAMatchOfExactlyOnePersonCounts) {
        ASSERT_NO_FATAL_FAILURE(Begin(SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer}));
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
        ASSERT_NO_FATAL_FAILURE(Begin(kAllComputers));
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
        game->FlushSave();
        EXPECT_FALSE(PathExists(Slot(kStatsFile)));
        EXPECT_TRUE(SavedStatsId().empty());
        ASSERT_NO_FATAL_FAILURE(Begin(PersonAt(kSeat2)));
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
    }

    TEST_F(MahjongStatsGameTest, AMatchOfTheControlsResetDoesNotCount) {
        ASSERT_TRUE(ResetText(*game->AsControllable(), kTableOfOnePerson).has_value());
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
        game->FlushSave();
        EXPECT_TRUE(SavedStatsId().empty());
    }

    TEST_F(MahjongStatsGameTest, AnActionOfTheControlStopsTheCountingOfItsMatch) {
        IControllableGame& control = *game->AsControllable();
        ASSERT_NO_FATAL_FAILURE(Begin());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_FALSE(PerformActionText(control, ActionText(HandAction::MakePass())).has_value());
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 2) << "a refused action changes nothing";

        ASSERT_TRUE(PerformActionText(control, NextHandText()).has_value());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 2) << "the hands before it stay, nothing after";
        ASSERT_NO_FATAL_FAILURE(Restart());
        ASSERT_NO_FATAL_FAILURE(NextHand());
        ASSERT_NO_FATAL_FAILURE(PlayToTheEnd());
        EXPECT_EQ(CountedHands(), 2);
        EXPECT_EQ(TotalsOverAll(game->GetStats(), StatsSource::Device).sums.matches, 0);
    }

    TEST_F(MahjongStatsGameTest, AMoveOfTheControlStopsTheCountingToo) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        Session().RunComputers();
        ASSERT_TRUE(Session().ActorIsPerson());
        const ControlReply listed = ActionsOf(*game->AsControllable());
        ASSERT_FALSE(IsEmptyList(listed.View()));
        ASSERT_TRUE(PerformActionText(*game->AsControllable(), ItemAt(listed.View(), 0).Raw()).has_value());
        if (Session().GetPhase() == SessionPhase::HandOver) {
            ExpectNothingCounted();
        } else {
            ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
        }
    }

    TEST_F(MahjongStatsGameTest, AMatchOfSetStateDoesNotCount) {
        IControllableGame& control = *game->AsControllable();
        const String deal = JsonWith(R"({"seats": "PCCC"})", "/deal", FixedDealText(MakeFixedDeal(MakeSampleSpec())));
        const auto dealt = SetStateText(control, deal);
        ASSERT_TRUE(dealt.has_value()) << dealt.error().message.c_str();
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());

        const String log = MatchSaveText(LoggedEvents(PersonAt(kSeat0)));
        const String request = JsonWith("{}", "/log", WriteToText([&](JsonWriter& writer) { writer.Value(StringView(log.c_str(), log.size())); }));
        ASSERT_NO_FATAL_FAILURE(Begin());
        const auto replayed = SetStateText(control, request);
        ASSERT_TRUE(replayed.has_value()) << replayed.error().message.c_str();
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
    }

    TEST_F(MahjongStatsGameTest, ThePracticeCountsNothingAndLeavesTheMatchCounted) {
        ASSERT_NO_FATAL_FAILURE(Begin());
        ASSERT_TRUE(game->OpenPractice(kSeed));
        ASSERT_TRUE(game->AnswerPractice(game->GetPractice().Current()->explained.Action().tile));
        ASSERT_TRUE(game->NextPractice());
        ExpectNothingCounted();
        game->ClosePractice();
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
    }

    TEST_F(MahjongStatsGameTest, AResumedMatchCountsByTheIdOfItsSave) {
        constexpr StringView kId = "0123456789abcdef0123456789abcdef";
        const Vector<MatchLogEvent> events = LoggedEvents(PersonAt(kSeat0));
        // A save of a build before the statistics, an id that is not one, and a table of two people
        ASSERT_NO_FATAL_FAILURE(ContinueSaved(events, {}));
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
        ASSERT_NO_FATAL_FAILURE(ContinueSaved(events, "not-an-id"));
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());
        ASSERT_NO_FATAL_FAILURE(ContinueSaved(LoggedEvents(SeatSetup{SeatKind::Person, SeatKind::Person, SeatKind::Computer, SeatKind::Computer}), kId));
        ASSERT_NO_FATAL_FAILURE(ExpectAHandUncounted());

        ASSERT_NO_FATAL_FAILURE(ContinueSaved(events, kId));
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
        EXPECT_EQ(game->GetStats().matchId, String(kId));
    }

    TEST_F(MahjongStatsGameTest, TheMatchDealtBehindSetupCountsWhenItIsPlayed) {
        ASSERT_TRUE(game->IsSetupOpen());
        ASSERT_FALSE(game->CanContinue());
        game->CloseSetup();
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        EXPECT_EQ(CountedHands(), 1);
        game->FlushSave();
        EXPECT_EQ(StoredStats(), game->GetStats());
        EXPECT_FALSE(PathExists(Slot(kMatchFile)));
    }

    TEST_F(MahjongStatsGameTest, TheScreenOpensOverATableThatIsThenPausedAndNotUnderAnotherTable) {
        ASSERT_TRUE(game->IsHomeOpen());
        game->OpenSetup();
        EXPECT_FALSE(game->OpenStats()) << "under the form Setup";
        ASSERT_NO_FATAL_FAILURE(Begin());
        game->OpenOptions();
        game->GetStatsScreen().StepPage(game->GetStats(), 1);

        ASSERT_TRUE(game->OpenStats());

        EXPECT_TRUE(game->IsStatsOpen());
        EXPECT_TRUE(game->IsTablePaused());
        EXPECT_FALSE(game->IsOptionsOpen());
        EXPECT_EQ(game->GetStatsScreen().Page(), 0) << "it opens on its first page";
        EXPECT_FALSE(game->CanPractice());
        EXPECT_FALSE(game->OpenPractice(kSeed));
        game->CloseStats();
        EXPECT_FALSE(game->IsTablePaused());

        game->OpenOnline();
        EXPECT_FALSE(game->OpenStats()) << "under the online panel";
        game->CloseOnline();
        ASSERT_TRUE(game->OpenPractice(kSeed));
        EXPECT_FALSE(game->OpenStats()) << "in the practice";
        game->ClosePractice();
        ASSERT_TRUE(game->OpenTutorial(ShippedTutorialScript()));
        EXPECT_FALSE(game->OpenStats()) << "in the tutorial";
        EXPECT_FALSE(game->IsStatsOpen());
    }

    TEST_F(MahjongStatsGameTest, EveryWayToAnotherTableOrPanelClosesTheScreen) {
        const auto closes = [&](const char* way, FunctionRef<void()> go) {
            game->CloseSetup();
            ASSERT_TRUE(game->OpenStats()) << way;
            go();
            EXPECT_FALSE(game->IsStatsOpen()) << way;
        };
        closes("Setup opens", [&] { game->OpenSetup(); });
        closes("Setup closes", [&] { game->CloseSetup(); });
        closes("a new match", [&] { ASSERT_TRUE(game->StartMatch(kSeed).has_value()); });
        closes("the control's reset", [&] { ASSERT_TRUE(ResetText(*game->AsControllable(), kTableOfOnePerson).has_value()); });
        closes("the tutorial", [&] { ASSERT_TRUE(game->OpenTutorial(ShippedTutorialScript())); });
        game->EndTutorial();
        closes("the game stops", [&] { game->Stop(); });
        game->Start();
        EXPECT_FALSE(game->IsStatsOpen());
    }

    TEST_F(MahjongStatsGameTest, ABrokenSlotIsEmptyAndTheGamePlays) {
        game->Stop();
        game.Reset();
        RemoveDirectory(folder);
        ASSERT_TRUE(CreateDirectories(folder).has_value());
        WriteFile(Slot(kStatsFile), "this is not a save file at all");
        LogRecorder recorder;
        game = StartedGame();
        LogEvent::Flush();
        EXPECT_EQ(recorder.Count(LogLevel::Warning, {"MahjongGame", "statistics"}), 1u);
        ExpectNothingCounted();
        game->FlushSave();
        EXPECT_EQ(ReadFile(Slot(kStatsFile)), "this is not a save file at all") << "a refused file is left until something is counted";
        ASSERT_NO_FATAL_FAILURE(Begin());
        ASSERT_NO_FATAL_FAILURE(PlayHand());
        game->FlushSave();
        EXPECT_EQ(StoredStats().totals.size(), 1u);
    }

    TEST_F(MahjongStatsGameTest, TheUploadHoldsNothingOfTheStatistics) {
        FakeUploadSink sink;
        game->GetUpload().SetSink(&sink);
        game->GetUpload().SetConsent(UploadConsent::Granted, false);
        ASSERT_NO_FATAL_FAILURE(Begin());
        ASSERT_NO_FATAL_FAILURE(PlayHands(1));
        game->FlushSave();
        const String statsId = SavedStatsId();
        ASSERT_FALSE(statsId.empty());
        EXPECT_EQ(statsId, game->GetStats().matchId);
        ASSERT_FALSE(sink.pieces.empty());
        for (const UploadPiece& piece : sink.pieces) {
            EXPECT_NE(piece.matchId, statsId);
            EXPECT_EQ(piece.lines.find(statsId), String::npos);
            EXPECT_EQ(piece.lines.find("stats"), String::npos);
        }
        game->GetUpload().SetSink(nullptr);
    }

}  // namespace BECore::Mahjong::Tests
