#include <Common/TempPath.h>
#include <Mahjong/PracticeLogs.h>
#include <gtest/gtest.h>
#include <tests/ArenaLogTestSupport.h>

/** The positions of match logs (`PracticePuzzlesFromLog`, `PracticeLogs.h`) over logs of computer play, files in a temp folder. */
namespace BECore::Mahjong::Tests {

    using BECore::Tests::TestTempFolder;

    namespace {

        constexpr uint32_t kFirstSeed = 41;
        constexpr uint32_t kSecondSeed = 52;
        constexpr uint32_t kOrderSeed = 5;

        const Vector<MatchLogEvent>& FirstLog() {
            static const Vector<MatchLogEvent> events = PlayLog({.seed = kFirstSeed, .seats = kLogPersonFirst});
            return events;
        }

        const Vector<MatchLogEvent>& SecondLog() {
            static const Vector<MatchLogEvent> events = PlayLog({.seed = kSecondSeed, .seats = kLogPersonFirst});
            return events;
        }

        /// The index of the first event after the settlement number `count` (counted from 1).
        size_t AfterSettlement(const Vector<MatchLogEvent>& events, int count) {
            for (size_t index = 0; index < events.size(); ++index) {
                if (events[index].kind == MatchLogKind::Settlement && --count == 0) {
                    return index + 1;
                }
            }
            ADD_FAILURE() << "the log has fewer settlements";
            return events.size();
        }

        /// The first `count` events.
        Vector<MatchLogEvent> Head(const Vector<MatchLogEvent>& events, size_t count) {
            return Vector<MatchLogEvent>(events.begin(), events.begin() + static_cast<ptrdiff_t>(count));
        }

        /// A number of settled hands of `events` that give positions while the hand after them gives more.
        int HandsBeforeACut(const Vector<MatchLogEvent>& events) {
            for (int hands = 1; hands < CountEvents(events, MatchLogKind::Settlement); ++hands) {
                const size_t here = PracticePuzzlesFromLog(Head(events, AfterSettlement(events, hands))).size();
                if (here > 0 && PracticePuzzlesFromLog(Head(events, AfterSettlement(events, hands + 1))).size() > here) {
                    return hands;
                }
            }
            ADD_FAILURE() << "no hand of the log has positions after an earlier one has";
            return 1;
        }

        /// What a log should give, found by a replay of the test's own: the puzzle before each action of a person.
        class PersonDecisions final : public IReplayWatcher {
        public:
            Vector<TableView> views;

            void BeforeAction(size_t, const MatchLogEvent& event, const Match& match) override {
                if (event.by == SeatKind::Person) {
                    if (const Optional<PracticePuzzle> puzzle = MakePracticePuzzle(match, event.seat)) {
                        views.push_back(MakeTableView(match.Hand(), event.seat));
                    }
                }
            }
        };

        Vector<TableView> ViewsOf(const Vector<PracticePuzzle>& puzzles) {
            Vector<TableView> views;
            for (const PracticePuzzle& puzzle : puzzles) {
                views.push_back(puzzle.view);
            }
            return views;
        }

        Vector<TableView> Take(IPracticeSource& source, size_t count) {
            Vector<TableView> views;
            for (size_t index = 0; index < count; ++index) {
                const Optional<PracticePuzzle> puzzle = source.Next();
                if (!puzzle.has_value()) {
                    ADD_FAILURE() << "the source gave nothing at " << index;
                    break;
                }
                views.push_back(puzzle->view);
            }
            return views;
        }

        /// The same positions, in any order.
        ::testing::AssertionResult SamePositions(Vector<TableView> got, const Vector<TableView>& want) {
            if (got.size() != want.size()) {
                return ::testing::AssertionFailure() << got.size() << " positions against " << want.size();
            }
            for (const TableView& view : want) {
                const auto found = eastl::find(got.begin(), got.end(), view);
                if (found == got.end()) {
                    return ::testing::AssertionFailure() << "a position is missing";
                }
                got.erase(found);
            }
            return ::testing::AssertionSuccess();
        }

        TEST(PracticeLogs, ALogGivesTheDecisionsOfItsPeopleAsTheyWereSeen) {
            PersonDecisions decisions;
            Match scratch;
            ASSERT_TRUE(ReplayMatchLog(FirstLog(), scratch, nullptr, &decisions).has_value());
            const Vector<PracticePuzzle> puzzles = PracticePuzzlesFromLog(FirstLog());
            ASSERT_FALSE(puzzles.empty());
            EXPECT_TRUE(ViewsOf(puzzles) == decisions.views);
            for (const PracticePuzzle& puzzle : puzzles) {
                EXPECT_EQ(puzzle.view.seat, 0) << "the person's seat, never a computer's";
            }
            EXPECT_TRUE(PracticePuzzlesFromLog(PlayLog({.seed = kFirstSeed, .seats = kAllComputers})).empty());
        }

        TEST(PracticeLogs, AHandThatIsNotSettledIsNeverAsked) {
            const int hands = HandsBeforeACut(FirstLog());
            const size_t nextEnd = AfterSettlement(FirstLog(), hands + 1);
            const Vector<TableView> settled = ViewsOf(PracticePuzzlesFromLog(Head(FirstLog(), AfterSettlement(FirstLog(), hands))));
            // The next hand up to the action before its settlement
            const Vector<MatchLogEvent> unfinished = Head(FirstLog(), nextEnd - 1);
            EXPECT_TRUE(ViewsOf(PracticePuzzlesFromLog(unfinished)) == settled);

            // The settlements of a match that starts later end none of its hands
            Vector<MatchLogEvent> two = unfinished;
            two.insert(two.end(), SecondLog().begin(), SecondLog().end());
            Vector<TableView> expected = settled;
            for (const TableView& view : ViewsOf(PracticePuzzlesFromLog(SecondLog()))) {
                expected.push_back(view);
            }
            EXPECT_TRUE(ViewsOf(PracticePuzzlesFromLog(two)) == expected);
        }

        TEST(PracticeLogs, ALogThatDoesNotReplayGivesNothing) {
            Vector<MatchLogEvent> changed = Head(FirstLog(), AfterSettlement(FirstLog(), HandsBeforeACut(FirstLog()) + 1));
            ASSERT_FALSE(PracticePuzzlesFromLog(changed).empty());
            ++changed.back().settlement.scores[0];
            EXPECT_TRUE(PracticePuzzlesFromLog(changed).empty());
            EXPECT_TRUE(PracticePuzzlesFromLog({}).empty());
        }

        TEST(PracticeLogs, ASeedAndAFolderGiveOneOrderOverEveryMatchOnceThenStartOver) {
            const TestTempFolder folder("bagi-mahjong-practice-logs");
            const String first = LogText(FirstLog());
            folder.Write("2026-11-01T10-00-00_seed41.jsonl", first);
            // The same match written again, as a resumed one is
            folder.Write("2026-11-02T10-00-00_seed41.jsonl", first);
            folder.Write("2026-11-03T10-00-00_seed52.jsonl", LogText(SecondLog()));
            const String cut = LogText(PlayLog({.seed = 63, .seats = kLogPersonFirst}));
            folder.Write("2026-11-04T10-00-00_seed63.jsonl", cut.substr(0, cut.size() - 10));
            folder.Write("2026-11-05T10-00-00_seed74.jsonl", "");
            folder.Write("2026-11-06T10-00-00_seed85.jsonl", "not a log\n");
            folder.Write("notes.txt", "foreign");
            Vector<TableView> everything = ViewsOf(PracticePuzzlesFromLog(FirstLog()));
            for (const TableView& view : ViewsOf(PracticePuzzlesFromLog(SecondLog()))) {
                everything.push_back(view);
            }
            ASSERT_GT(everything.size(), 2u);
            const Path directory(folder.PathOf(""));
            EXPECT_TRUE(HasPracticeLogs(directory));

            LogPracticeSource source(directory, kOrderSeed);
            const Vector<TableView> firstRound = Take(source, everything.size());
            EXPECT_TRUE(SamePositions(firstRound, everything));
            const Vector<TableView> secondRound = Take(source, everything.size());
            EXPECT_TRUE(SamePositions(secondRound, everything));

            LogPracticeSource same(directory, kOrderSeed);
            EXPECT_TRUE(Take(same, everything.size()) == firstRound);
            EXPECT_TRUE(Take(same, everything.size()) == secondRound);
            LogPracticeSource other(directory, kOrderSeed + 1);
            EXPECT_FALSE(Take(other, everything.size()) == firstRound);
        }

        TEST(PracticeLogs, OnlyTheNewestFilesByNameAreRead) {
            const TestTempFolder folder("bagi-mahjong-practice-newest");
            folder.Write("2026-10-01T10-00-00_seed41.jsonl", LogText(FirstLog()));
            for (size_t file = 0; file < kPracticeMaxLogFiles; ++file) {
                folder.Write(Format("2026-11-01T10-00-{:02}_seed1.jsonl", file).c_str(), "");
            }
            const Path directory(folder.PathOf(""));
            LogPracticeSource crowded(directory, kOrderSeed);
            EXPECT_FALSE(crowded.Next().has_value());
            ASSERT_TRUE(RemoveFile(directory / "2026-11-01T10-00-00_seed1.jsonl").has_value());
            LogPracticeSource roomy(directory, kOrderSeed);
            EXPECT_TRUE(roomy.Next().has_value());
        }

        TEST(PracticeLogs, NoFileAndNoPositionGiveNothing) {
            const TestTempFolder folder("bagi-mahjong-practice-empty");
            const Path directory(folder.PathOf(""));
            for (const Path& none : {Path(), directory, directory / "missing"}) {
                EXPECT_FALSE(HasPracticeLogs(none)) << none.CStr();
                LogPracticeSource source(none, kOrderSeed);
                EXPECT_FALSE(source.Next().has_value()) << none.CStr();
            }
            folder.Write("2026-11-01T10-00-00_seed1.jsonl", "");
            folder.Write("2026-11-02T10-00-00_seed41.jsonl", LogText(PlayLog({.seed = kFirstSeed, .seats = kAllComputers})));
            EXPECT_TRUE(HasPracticeLogs(directory));
            LogPracticeSource source(directory, kOrderSeed);
            EXPECT_FALSE(source.Next().has_value());
            EXPECT_FALSE(source.Next().has_value());
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
