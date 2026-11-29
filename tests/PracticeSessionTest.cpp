#include <Common/Require.h>
#include <Mahjong/Table/PracticeSession.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/HintsTestSupport.h>
#include <tests/StringsTestSupport.h>

/** The practice session and the words of its page (`Table/PracticeSession.h`) over dealt positions. Pure logic: the shipped words, no services. */
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::Require;

        constexpr uint32_t kSeed = 11;
        constexpr int kSequenceLength = 3;

        /// A source of the positions it was given, in order, and of nothing after the last.
        class ListSource final : public IPracticeSource {
        public:
            explicit ListSource(Vector<PracticePuzzle> puzzles = {}) : _puzzles(eastl::move(puzzles)) {}

            Optional<PracticePuzzle> Next() override {
                if (_next >= _puzzles.size()) {
                    return std::nullopt;
                }
                return _puzzles[_next++];
            }

        private:
            Vector<PracticePuzzle> _puzzles;
            size_t _next = 0;
        };

        PracticePuzzle Dealt(uint32_t seed) {
            return Require(PracticePuzzleFromSeed(seed));
        }

        /// A listed plain discard of another tile than the answer.
        HandAction WrongDiscard(const PracticePuzzle& puzzle) {
            const HandAction answer = puzzle.explained.Action();
            for (const HandAction& action : puzzle.view.legal) {
                if (action.kind == ActionKind::Discard && !action.declareCalling && action.tile != answer.tile) {
                    return action;
                }
            }
            ADD_FAILURE() << "the position has no other discard";
            return answer;
        }

        TEST(PracticeSession, AnAnswerCountsOnceAndNextWaitsForIt) {
            ListSource source({Dealt(1), Dealt(2), Dealt(3)});
            PracticeSession session;
            ASSERT_TRUE(session.Start(source));
            const HandAction answer = session.Current()->explained.Action();
            uint64_t version = session.Version();
            EXPECT_FALSE(session.Next()) << "not before an answer";
            EXPECT_EQ(session.Version(), version);

            ASSERT_TRUE(session.Answer(answer));
            EXPECT_TRUE(session.Answered());
            EXPECT_FALSE(session.Note().has_value());
            EXPECT_EQ(session.Score(), (PracticeScore{1, 1}));
            EXPECT_GT(session.Version(), version);
            version = session.Version();
            EXPECT_FALSE(session.Answer(WrongDiscard(*session.Current()))) << "no second try";
            EXPECT_EQ(session.Score(), (PracticeScore{1, 1}));
            EXPECT_EQ(session.Version(), version);

            ASSERT_TRUE(session.Next());
            EXPECT_FALSE(session.Answered());
            EXPECT_GT(session.Version(), version);
            const HandAction wrong = WrongDiscard(*session.Current());
            ASSERT_TRUE(session.Answer(wrong));
            ASSERT_TRUE(session.Note().has_value());
            EXPECT_TRUE(session.Note()->taken == wrong);
            EXPECT_TRUE(session.Note()->advised == session.Current()->explained.Action());
            EXPECT_EQ(session.Score(), (PracticeScore{2, 1}));
        }

        TEST(PracticeSession, OnlyAPlainDiscardOfTheViewIsAnAnswer) {
            PracticePuzzle puzzle = Dealt(1);
            const Tile answer = puzzle.explained.Action().tile;
            // Listed, yet no plain discard
            puzzle.view.legal.push_back(HandAction::MakeConcealedKong(answer));
            puzzle.view.legal.push_back(HandAction::MakeDiscard(answer, true));
            Tile notHeld;
            for (uint8_t id = 0; id < kKindCount && !notHeld.IsValid(); ++id) {
                notHeld = eastl::find(puzzle.view.own.concealed.begin(), puzzle.view.own.concealed.end(), Tile{id}) == puzzle.view.own.concealed.end() ? Tile{id} : Tile{};
            }
            ListSource source({puzzle});
            PracticeSession session;
            EXPECT_FALSE(session.Answer(HandAction::MakeDiscard(answer))) << "no position yet";
            ASSERT_TRUE(session.Start(source));
            const uint64_t version = session.Version();
            for (const HandAction& refused :
                 {HandAction::MakeConcealedKong(answer), HandAction::MakeDiscard(answer, true), HandAction::MakeDiscard(notHeld), HandAction::MakePass(), HandAction::MakeDeclareWin()}) {
                EXPECT_FALSE(session.Answer(refused)) << static_cast<int>(refused.kind);
            }
            EXPECT_FALSE(session.Answered());
            EXPECT_EQ(session.Score(), PracticeScore{});
            EXPECT_EQ(session.Version(), version);
        }

        TEST(PracticeSession, TheScoreStaysAcrossSourcesAndStartsAnewWithAPractice) {
            ListSource first({Dealt(1), Dealt(2)});
            ListSource second({Dealt(3)});
            ListSource none;
            PracticeSession session;
            EXPECT_FALSE(session.Start(none));
            EXPECT_FALSE(session.Current().has_value());
            EXPECT_EQ(session.Version(), 0u);
            ASSERT_TRUE(session.Start(first));
            ASSERT_TRUE(session.Answer(session.Current()->explained.Action()));

            const TableView shown = session.Current()->view;
            const uint64_t version = session.Version();
            EXPECT_FALSE(session.SetSource(none));
            EXPECT_TRUE(session.Current()->view == shown);
            EXPECT_TRUE(session.Answered());
            EXPECT_EQ(session.Version(), version);
            ASSERT_TRUE(session.Next()) << "the earlier source is still in use";
            EXPECT_TRUE(session.Current()->view == Dealt(2).view);

            ASSERT_TRUE(session.SetSource(second));
            EXPECT_TRUE(session.Current()->view == Dealt(3).view);
            EXPECT_FALSE(session.Answered());
            EXPECT_EQ(session.Score(), (PracticeScore{1, 1}));
            ASSERT_TRUE(session.Answer(session.Current()->explained.Action()));
            EXPECT_FALSE(session.Next()) << "the source has no more";
            EXPECT_TRUE(session.Answered());

            ListSource again({Dealt(1)});
            ASSERT_TRUE(session.Start(again));
            EXPECT_EQ(session.Score(), PracticeScore{});
        }

        TEST(PracticeSession, OneSeedGivesOneSequence) {
            SeedPracticeSource source(kSeed);
            SeedPracticeSource same(kSeed);
            SeedPracticeSource other(kSeed + 1);
            Vector<TableView> seen;
            for (int index = 0; index < kSequenceLength; ++index) {
                const PracticePuzzle puzzle = Require(source.Next());
                EXPECT_TRUE(puzzle.view == Require(same.Next()).view) << index;
                EXPECT_TRUE(puzzle.view == Dealt(PracticeSeed(kSeed, static_cast<uint32_t>(index))).view) << index;
                EXPECT_FALSE(puzzle.view == Require(other.Next()).view) << index;
                for (const TableView& earlier : seen) {
                    EXPECT_FALSE(puzzle.view == earlier) << index;
                }
                seen.push_back(puzzle.view);
            }
        }

        TEST(PracticeSession, ThePageAsksThenGivesTheVerdictWithTheCoachsCard) {
            UIStrings table;
            LoadShippedWords(table);
            ForEachLanguage(table, [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                ListSource source({Dealt(1), Dealt(2)});
                PracticeSession session;
                EXPECT_TRUE(FormatPractice(table, session).prompt.empty());
                ASSERT_TRUE(session.Start(source));
                const PracticePage asked = FormatPractice(table, session);
                EXPECT_EQ(asked.prompt, Tr(table, "practice.question"));
                EXPECT_EQ(asked.score, Tr(table, "practice.score", {{"right", "0"}, {"total", "0"}}));
                EXPECT_FALSE(asked.card.has_value()) << "nothing of the answer before it";

                const PracticePuzzle first = *session.Current();
                ASSERT_TRUE(session.Answer(first.explained.Action()));
                const PracticePage right = FormatPractice(table, session);
                EXPECT_EQ(right.prompt, Tr(table, "practice.right"));
                EXPECT_EQ(right.score, Tr(table, "practice.score", {{"right", "1"}, {"total", "1"}}));
                ASSERT_TRUE(right.card.has_value());
                EXPECT_EQ(TextOf(*right.card), TextOf(MakeAdviceCard(table, first.view, first.explained, {})));

                ASSERT_TRUE(session.Next());
                const PracticePuzzle second = *session.Current();
                const HandAction wrong = WrongDiscard(second);
                ASSERT_TRUE(session.Answer(wrong));
                const PracticePage differs = FormatPractice(table, session);
                EXPECT_EQ(differs.prompt, Tr(table, "practice.differs"));
                EXPECT_EQ(differs.score, Tr(table, "practice.score", {{"right", "1"}, {"total", "2"}}));
                ASSERT_TRUE(differs.card.has_value());
                EXPECT_EQ(TextOf(*differs.card), TextOf(MakeNoteCard(table, Require(JudgeMove(second.view, wrong)), {})));

                for (const String& text : {asked.prompt, asked.score, right.prompt, differs.prompt, differs.score}) {
                    EXPECT_EQ(text.find('{'), String::npos) << text.c_str();
                    EXPECT_EQ(text.find("practice."), String::npos) << "a key is missing: " << text.c_str();
                }
            });
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
