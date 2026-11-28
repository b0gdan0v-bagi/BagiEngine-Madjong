#include <BECore/File/TextReader.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonDoc.h>
#include <Common/Require.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/BuildInfo.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/MatchLogWriter.h>
#include <Mahjong/Platform.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>

/** The file of a match log (`MatchLogWriter.h`), and the global environment that keeps every test of the binary from leaving a `logs/` folder behind. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 41;
        constexpr int kSeedsToSearch = 200;
        constexpr int kStartsInARow = 3;
        constexpr int kControlStepLimit = 400;
        constexpr const char* kFolderStem = "bagi-mahjong-match-logs";
        /// A stamp and a name of the shape the writer makes, for the length of their parts only.
        constexpr StringView kExampleStamp = "2026-11-09T14-03-55";
        constexpr StringView kExampleStem = "2026-11-09T14-03-55_seed41";

        /// The folder under the temporary directory that every test of the process writes its logs into (and that goes at the end).
        Path& SessionFolder() {
            static Path folder;
            return folder;
        }

        /// Points the writer at a fresh temporary folder for the whole run of the test binary, so that the many tests that start a
        /// `MahjongGame` (and so write a log) leave nothing in the build folder or the repository, and removes it at the end.
        class MatchLogFolderEnvironment final : public ::testing::Environment {
        public:
            void SetUp() override {
                _before = MatchLogDirectory();
                SessionFolder() = TestTempPath(kFolderStem);
                SetMatchLogDirectory(SessionFolder() / "default");
            }

            void TearDown() override {
                RemoveDirectory(SessionFolder());
                SetMatchLogDirectory(_before);
            }

        private:
            Path _before;
        };

        [[maybe_unused]] ::testing::Environment* const kMatchLogFolderEnvironment = ::testing::AddGlobalTestEnvironment(new MatchLogFolderEnvironment);

        /// The files of `folder`, by name.
        Vector<Path> FilesIn(const Path& folder) {
            Vector<Path> files;
            [[maybe_unused]] const auto walked = WalkDirectory(folder, WalkMode::Folder, [&](StringView name, FileKind) {
                files.push_back(folder / name);
                return true;
            });
            std::sort(files.begin(), files.end());
            return files;
        }

        String NameOf(const Path& file) {
            return String(file.Filename().View());
        }

        bool IsDigit(char c) {
            return c >= '0' && c <= '9';
        }

        /// `2026-11-09T14-03-55_seed41.jsonl`, with `-2` ... before the extension for a second file of the same second.
        bool IsLogFileName(StringView name) {
            constexpr StringView kStemShape = "####-##-##T##-##-##_seed41";  // `#` is any digit
            constexpr StringView kExtension = ".jsonl";
            if (name.size() < kStemShape.size() + kExtension.size() || !name.ends_with(kExtension)) {
                return false;
            }
            const bool shaped = std::equal(kStemShape.begin(), kStemShape.end(), name.begin(), [](char shape, char c) { return shape == '#' ? IsDigit(c) : c == shape; });
            const StringView suffix = name.substr(kStemShape.size(), name.size() - kStemShape.size() - kExtension.size());
            const bool numbered = suffix.size() > 1 && suffix.front() == '-' && std::all_of(suffix.begin() + 1, suffix.end(), IsDigit);
            return shaped && (suffix.empty() || numbered);
        }

        String StemOf(const Path& file) {
            return String(file.Stem().View());
        }

        Vector<String> LinesOf(const String& text) {
            Vector<String> lines;
            TextReader reader(text);
            while (const Optional<StringView> line = reader.ReadLine()) {
                lines.emplace_back(*line);
            }
            return lines;
        }

        /// Sends the events to two sinks: the writer under test and an in-memory log to compare it with.
        class Tee final : public IMatchLogSink {
        public:
            explicit Tee(IMatchLogSink& writer) : _writer(writer) {}

            void OnEvent(const MatchLogEvent& event) override {
                _log.OnEvent(event);
                _writer.OnEvent(event);
            }

            const MatchLog& Log() const {
                return _log;
            }

        private:
            IMatchLogSink& _writer;
            MatchLog _log;
        };

        /// A match, its session, the writer and the in-memory copy of what the writer was told.
        struct WrittenTable {
            Match match;
            TableSession session{match};
            MatchLogWriter writer;
            Tee tee{writer};

            WrittenTable() {
                session.SetLogSink(&tee);
            }

            void Start(uint32_t seed = kSeed) {
                ASSERT_TRUE(session.StartMatch(ShortMatch(), seed, kAllComputers).has_value());
            }

            /// The computers play every hand to the end.
            void PlayMatch() {
                EXPECT_TRUE(PlayOutMatch(session));
            }
        };

        void ExpectSameMatch(const Match& expected, const Match& actual) {
            ASSERT_EQ(expected.History().size(), actual.History().size());
            for (size_t hand = 0; hand < expected.History().size(); ++hand) {
                const HandSettlement& want = expected.History()[hand];
                const HandSettlement& got = actual.History()[hand];
                EXPECT_EQ(want.kind, got.kind) << "hand " << hand;
                EXPECT_EQ(want.winner, got.winner) << "hand " << hand;
                EXPECT_EQ(want.east, got.east) << "hand " << hand;
                EXPECT_EQ(want.scores, got.scores) << "hand " << hand;
                EXPECT_EQ(want.deltas, got.deltas) << "hand " << hand;
            }
            EXPECT_EQ(expected.Scores(), actual.Scores());
        }

        class MatchLogFileTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                _before = MatchLogDirectory();
                const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
                folder = SessionFolder() / info->name();
                SetMatchLogDirectory(folder);
            }

            void TearDown() override {
                SetMatchLogDirectory(_before);
                RemoveDirectory(folder);  // a case that runs again in the same process counts the files of its own run only
            }

            Path folder;

        private:
            Path _before;
        };

        /// The `event` member of a log line, or a text that says what it is not.
        String EventOf(const String& line) {
            const JsonDoc doc(StringView(line.c_str(), line.size()));
            if (!doc.IsParsed() || !doc.Root().IsObject()) {
                return "<not an object>";
            }
            const Optional<JsonView> event = doc.Root().Find("event");
            const Optional<StringView> text = event ? event->Text() : Optional<StringView>();
            return text ? String(*text) : String("<not a string>");
        }

    }  // namespace

    TEST_F(MatchLogFileTest, TheEnvironmentPointsTheLogsAtATemporaryFolder) {
        EXPECT_FALSE(SessionFolder().Empty());
        EXPECT_TRUE(folder.IsUnder(SessionFolder()));
    }

    TEST_F(MatchLogFileTest, ALogFileNameIsTheStampAndTheSeedWithAnOptionalNumber) {
        for (const StringView name : {"2026-11-09T14-03-55_seed41.jsonl", "2026-11-09T14-03-55_seed41-2.jsonl", "2026-11-09T14-03-55_seed41-100000.jsonl"}) {
            EXPECT_TRUE(IsLogFileName(name)) << String(name);
        }
        for (const StringView name : {
                 "2026-11-09T14-03-55_seed4.jsonl",
                 "2026-11-09T14-03-55_seed411.jsonl",
                 "2026-11-09T14-03-55_seed41-.jsonl",
                 "2026-11-09T14-03-55_seed41-2a.jsonl",
                 "2026-11-09T14-03-55_seed41-2-3.jsonl",
                 "2026-11-09T14-03-55_seed41.json",
                 "2026-11-09T14-03-55_seed41.jsonlx",
                 "2026-11-09T14-03-55_seed41xjsonl",
                 "x2026-11-09T14-03-55_seed41.jsonl",
                 "2026-11-09 14-03-55_seed41.jsonl",
                 "2026-1-09T14-03-55_seed41.jsonl",
                 "2026-11-09T14-0a-55_seed41.jsonl",
                 "2026-11-09T14-03-55_seed41",
                 "",
             }) {
            EXPECT_FALSE(IsLogFileName(name)) << String(name);
        }
    }

    TEST_F(MatchLogFileTest, AMatchIsOneFileOfJsonLinesOneForEveryEvent) {
        WrittenTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        table.PlayMatch();

        const Vector<Path> files = FilesIn(folder);
        ASSERT_EQ(files.size(), 1u);
        EXPECT_TRUE(IsLogFileName(NameOf(files[0]))) << NameOf(files[0]).c_str();
        EXPECT_EQ(files[0], table.writer.FilePath());
        EXPECT_FALSE(table.writer.IsOpen()) << "the file is closed at End";

        const String written = ReadFile(files[0]);
        const Vector<String> lines = LinesOf(written);
        ASSERT_EQ(lines.size(), table.tee.Log().Events().size());
        for (size_t index = 0; index < lines.size(); ++index) {
            const JsonDoc doc(StringView(lines[index].c_str(), lines[index].size()));
            ASSERT_TRUE(doc.IsParsed()) << "line " << index + 1;
            EXPECT_TRUE(doc.Root().IsObject()) << "line " << index + 1;
            EXPECT_TRUE(doc.Root().Find("event").has_value()) << "line " << index + 1;
        }
        ExpectCanonical(StringView(written.c_str(), written.size()));
        EXPECT_EQ(EventOf(At(lines, 0)), "start");
        EXPECT_EQ(EventOf(Back(lines)), "end");
    }

    TEST_F(MatchLogFileTest, TheFileReadBackAndReplayedGivesTheMatch) {
        WrittenTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        table.PlayMatch();
        ASSERT_EQ(table.match.History().size(), static_cast<size_t>(kShortMatchHands));

        const Vector<Path> files = FilesIn(folder);
        ASSERT_EQ(files.size(), 1u);
        const auto events = ParseMatchLog(ReadFile(files[0]).c_str());
        ASSERT_TRUE(events.has_value()) << events.error().c_str();
        EXPECT_EQ(events->size(), table.tee.Log().Events().size());

        Match replayed;
        const ReplayStatus status = ReplayMatchLog(*events, replayed);
        ASSERT_TRUE(status.has_value()) << "event " << status.error().index << ": " << EnumUtils<ReplayProblem>::ToString(status.error().problem).data();
        ExpectSameMatch(table.match, replayed);
    }

    TEST_F(MatchLogFileTest, TheSameSeedInTheSameSecondGetsAFileOfItsOwn) {
        WrittenTable table;
        Vector<Path> paths;
        for (int start = 0; start < kStartsInARow; ++start) {
            ASSERT_NO_FATAL_FAILURE(table.Start());
            paths.push_back(table.writer.FilePath());
        }
        const Vector<Path> files = FilesIn(folder);
        EXPECT_EQ(files.size(), static_cast<size_t>(kStartsInARow));
        std::sort(paths.begin(), paths.end());
        EXPECT_EQ(std::unique(paths.begin(), paths.end()), paths.end()) << "two matches share a file";
        for (const Path& file : files) {
            EXPECT_TRUE(IsLogFileName(NameOf(file))) << NameOf(file).c_str();
        }
        // the suffix exists exactly for the files that share their second with an earlier one
        Vector<String> stamps;
        for (const Path& file : files) {
            stamps.push_back(NameOf(file).substr(0, kExampleStamp.size()));
        }
        std::sort(stamps.begin(), stamps.end());
        const auto distinctStamps = static_cast<size_t>(std::unique(stamps.begin(), stamps.end()) - stamps.begin());
        const auto suffixed = static_cast<size_t>(std::count_if(files.begin(), files.end(), [](const Path& file) { return StemOf(file).find("-", kExampleStem.size()) != String::npos; }));
        EXPECT_EQ(suffixed, files.size() - distinctStamps);
    }

    TEST_F(MatchLogFileTest, AnEmptyFolderSettingWritesNothingAndTheMatchGoesOn) {
        SetMatchLogDirectory({});
        WrittenTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        table.PlayMatch();
        EXPECT_TRUE(table.writer.FilePath().Empty());
        EXPECT_FALSE(table.writer.IsOpen());
        EXPECT_FALSE(PathExists(folder));
        EXPECT_EQ(table.match.History().size(), static_cast<size_t>(kShortMatchHands));
    }

    TEST_F(MatchLogFileTest, AFolderThatCannotBeMadeDoesNotStopTheMatch) {
        MakeDirectory(folder);
        const Path blocker = folder / "not-a-folder";
        WriteFile(blocker, "a regular file where the folder should be");
        SetMatchLogDirectory(blocker / "matches");

        WrittenTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        table.PlayMatch();
        EXPECT_TRUE(table.writer.FilePath().Empty());
        EXPECT_FALSE(table.writer.IsOpen());
        EXPECT_EQ(table.match.History().size(), static_cast<size_t>(kShortMatchHands));
        EXPECT_EQ(FilesIn(folder).size(), 1u) << "only the blocker";

        SetMatchLogDirectory(folder / "good");
        ASSERT_NO_FATAL_FAILURE(table.Start());
        EXPECT_TRUE(table.writer.IsOpen());
    }

    TEST_F(MatchLogFileTest, TheFileIsCompleteWhileTheMatchIsStillInProgress) {
        WrittenTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start());
        table.session.RunComputers();
        ASSERT_EQ(table.session.GetPhase(), SessionPhase::HandOver);
        ASSERT_TRUE(table.writer.IsOpen());

        const auto events = ParseMatchLog(ReadFile(table.writer.FilePath()).c_str());
        ASSERT_TRUE(events.has_value()) << events.error().c_str();
        EXPECT_EQ(events->size(), table.tee.Log().Events().size()) << "every line is flushed when it is written";
        ASSERT_FALSE(events->empty());
        EXPECT_EQ(events->front().kind, MatchLogKind::Start);
        for (const MatchLogEvent& event : *events) {
            EXPECT_NE(event.kind, MatchLogKind::End);
        }
    }

    TEST_F(MatchLogFileTest, ANewMatchClosesTheFileOfTheOldOne) {
        WrittenTable table;
        ASSERT_NO_FATAL_FAILURE(table.Start(kSeed));
        const Path first = table.writer.FilePath();
        table.session.RunComputers();
        ASSERT_NO_FATAL_FAILURE(table.Start(kSeed + 1));
        EXPECT_NE(table.writer.FilePath(), first);
        EXPECT_EQ(FilesIn(folder).size(), 2u);
        const auto events = ParseMatchLog(ReadFile(first).c_str());
        ASSERT_TRUE(events.has_value());
        ASSERT_FALSE(events->empty());
        EXPECT_EQ(events->front().seed, kSeed);
        EXPECT_NE(events->back().kind, MatchLogKind::End);
    }

    namespace {

        class MahjongGameLogTest : public MatchLogFileTest {
        protected:
            /// A started match in which seat 0 holds East, so that the person at seat 0 acts first; returns its seed.
            uint32_t StartWithEastAtSeat0(MahjongGame& game) {
                game.SetSeats({SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
                for (uint32_t seed = 1; seed <= kSeedsToSearch; ++seed) {
                    EXPECT_TRUE(game.StartMatch(seed).has_value());
                    if (game.GetMatch().East() == kSeat0) {
                        return seed;
                    }
                }
                ADD_FAILURE() << "no seed gives East to seat 0";
                return 1;
            }
        };

    }  // namespace

    TEST_F(MahjongGameLogTest, EveryStartOfTheGameWritesAFileAndThePersonsActionIsInIt) {
        auto game = New<MahjongGame>();
        const uint32_t seed = StartWithEastAtSeat0(*game);
        ASSERT_TRUE(game->GetMatchLog().IsOpen());
        EXPECT_EQ(game->GetMatchLog().FilePath().Parent(), folder);
        EXPECT_NE(NameOf(game->GetMatchLog().FilePath()).find(Format("_seed{}", seed).c_str()), String::npos);

        const Path first = game->GetMatchLog().FilePath();
        ASSERT_TRUE(ResetText(*game->AsControllable(), R"({"seed": 5, "seats": "PCCC"})").has_value());
        EXPECT_NE(game->GetMatchLog().FilePath(), first);

        const uint32_t again = StartWithEastAtSeat0(*game);
        const ControlReply actions = ActionsOf(*game->AsControllable());
        ASSERT_FALSE(IsEmptyList(actions.View()));
        const String listed(ItemAt(actions.View(), 0).Raw());
        ASSERT_TRUE(PerformActionText(*game->AsControllable(), listed).has_value());

        const auto events = ParseMatchLog(ReadFile(game->GetMatchLog().FilePath()).c_str());
        ASSERT_TRUE(events.has_value()) << events.error().c_str();
        ASSERT_FALSE(events->empty());
        EXPECT_EQ(events->front().kind, MatchLogKind::Start);
        EXPECT_EQ(events->front().seed, again);
        const auto person = std::find_if(events->begin(), events->end(), [](const MatchLogEvent& event) { return event.kind == MatchLogKind::Action && event.by == SeatKind::Person; });
        ASSERT_NE(person, events->end()) << "the person's action is not in the log";
        EXPECT_EQ(person->seat, kSeat0);
        EXPECT_EQ(ActionText(person->action), listed);
        EXPECT_TRUE(std::any_of(person, events->end(), [](const MatchLogEvent& event) { return event.kind == MatchLogKind::Action && event.by == SeatKind::Computer; }));
    }

    TEST_F(MahjongGameLogTest, TheStartLineOfAFileTheGameWroteSaysWhereAndByWhichBuildItWasPlayed) {
        auto game = New<MahjongGame>();
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        const auto events = ParseMatchLog(ReadFile(game->GetMatchLog().FilePath()).c_str());
        ASSERT_TRUE(events.has_value()) << events.error().c_str();
        ASSERT_FALSE(events->empty());
        const MatchLogOrigin& origin = events->front().origin;
        EXPECT_EQ(origin.platform, MatchPlatform::Desktop) << "a desktop build of the tests";
        EXPECT_EQ(StringView(origin.gameVersion.c_str(), origin.gameVersion.size()), kGameVersion);
        EXPECT_FALSE(origin.build.empty());
        EXPECT_EQ(origin, MakeMatchOrigin(kBrowserBuild));

        ASSERT_TRUE(ResetText(*game->AsControllable(), R"({"seed": 5, "seats": "PCCC"})").has_value());
        const auto again = ParseMatchLog(ReadFile(game->GetMatchLog().FilePath()).c_str());
        ASSERT_TRUE(again.has_value()) << again.error().c_str();
        ASSERT_FALSE(again->empty());
        EXPECT_EQ(again->front().origin, origin);
    }

    TEST_F(MahjongGameLogTest, TheControlStateIsTheSameWithTheLogOnAndOff) {
        const uint32_t seed = StartWithEastAtSeat0(*New<MahjongGame>());  // the search starts matches, so the games below start only once
        auto logged = New<MahjongGame>();
        logged->SetSeats({SeatKind::Person, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer});
        ASSERT_TRUE(logged->StartMatch(seed).has_value());
        ASSERT_TRUE(logged->GetMatchLog().IsOpen());

        SetMatchLogDirectory({});
        auto silent = New<MahjongGame>();
        silent->SetSeats(logged->GetSeats());
        ASSERT_TRUE(silent->StartMatch(seed).has_value());
        EXPECT_FALSE(silent->GetMatchLog().IsOpen());

        for (int step = 0; step < kControlStepLimit; ++step) {
            const ControlReply state = StateOf(*logged->AsControllable());
            ASSERT_EQ(String(state.Text()), String(StateOf(*silent->AsControllable()).Text())) << "step " << step;
            if (Str(Required(state.View(), "phase")) != "playing") {
                break;
            }
            const ControlReply actions = ActionsOf(*logged->AsControllable());
            ASSERT_EQ(String(actions.Text()), String(ActionsOf(*silent->AsControllable()).Text()));
            if (IsEmptyList(actions.View())) {
                break;
            }
            const String first(ItemAt(actions.View(), 0).Raw());
            const auto a = PerformActionText(*logged->AsControllable(), first);
            const auto b = PerformActionText(*silent->AsControllable(), first);
            ASSERT_TRUE(a.has_value());
            ASSERT_TRUE(b.has_value());
            EXPECT_EQ(*a, *b);
        }
        EXPECT_NE(Str(Required(StateOf(*logged->AsControllable()).View(), "phase")), "playing") << "the hand was played to its end";
    }

    TEST(MatchLogDirectoryTest, TheEnvironmentNamesTheFolderOfADesktopBuildOnly) {
        EXPECT_EQ(DefaultMatchLogDirectory(false, nullptr), Path("logs/matches"));
        EXPECT_EQ(DefaultMatchLogDirectory(false, "elsewhere"), Path("elsewhere"));
        EXPECT_TRUE(DefaultMatchLogDirectory(false, "").Empty()) << "an empty value switches logging off";

        EXPECT_TRUE(DefaultMatchLogDirectory(true, nullptr).Empty());
        EXPECT_TRUE(DefaultMatchLogDirectory(true, "elsewhere").Empty()) << "the browser has no environment, whatever it says";
        EXPECT_TRUE(DefaultMatchLogDirectory(true, "").Empty());
    }

}  // namespace BECore::Mahjong::Tests
