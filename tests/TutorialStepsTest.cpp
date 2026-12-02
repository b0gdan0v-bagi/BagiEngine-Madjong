// The steps of the tutorial (config/MahjongTutorial.xml) run by the engine's runner over a host with no scene, on a `TutorialTable`: every
// step is reached, its words are whole in both languages and its numbers are the rules' own.

#include <BECore/Tutorial/TutorialHost.h>
#include <BECore/Tutorial/TutorialProgress.h>
#include <BECore/Tutorial/TutorialRead.h>
#include <BECore/Tutorial/TutorialRunner.h>
#include <Common/Require.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Shanten.h>
#include <Mahjong/Table/Hints.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/HintsTestSupport.h>
#include <tests/StringsTestSupport.h>
#include <tests/TutorialTestSupport.h>

namespace BECore::Mahjong::Tests {

    using BECore::Tests::Require;

    namespace {

        const Array<PoolString, 2> kLanguages{"en"_intern, "ru"_intern};

        /// Far more updates than the guided hand takes: a run that needs them stands still
        constexpr int kMostUpdates = 400;

        /// What the game gives the runner, over a table of the tutorial and no scene
        class HeadlessHost final : public ITutorialHost {
        public:
            HeadlessHost(const TutorialLibrary& library, const UIStrings& strings) : _context(library.context), _strings(strings) {
                if (const auto level = library.context.IndexOf("view")) {
                    _context.Set(*level, _facts);
                } else {
                    ADD_FAILURE() << "the steps declare no level `view`";
                }
            }

            const Context* GetTutorialContext() override {
                if (!table.IsOpen()) {
                    return nullptr;
                }
                const HandModel& hand = table.GetMatch().Hand();
                const TableView view = MakeTableView(hand, kTutorialPerson);
                const HandSettlement settlement = SettleHand(hand);
                const ScoreBreakdown* winner = IsSeat(settlement.winner) ? &settlement.breakdowns[settlement.winner] : nullptr;
                _facts = MakeTutorialFacts({.view = view, .counts = table.Counts(), .next = table.NextPersonMove(), .winner = winner, .declaring = declaring}, _strings);
                return &_context;
            }

            bool HasTutorialSituation(PoolString name) const override {
                return name == TutorialStepNames::deal || name == TutorialStepNames::at;
            }

            bool PrepareTutorialSituation(PoolString name, StringView argument) override {
                if (name == TutorialStepNames::deal) {
                    return table.Open(script);
                }
                return name == TutorialStepNames::at && table.FastForward(argument);
            }

            const TutorialScript script = ShippedTutorialScript();
            TutorialTable table;
            bool declaring = false;

        private:
            TutorialFacts _facts;
            Context _context;
            const UIStrings& _strings;
        };

        /// A runner of the shipped steps with the words of one language
        struct GuidedRun {
            explicit GuidedRun(PoolString language = "en"_intern) {
                LoadShippedWords(strings, language);
            }

            UIStrings strings;
            const TutorialLibrary library = ShippedTutorialSteps();
            HeadlessHost host{library, strings};
            TutorialProgress progress;
            TutorialRunner runner{library, host, progress, strings};
        };

        Vector<PoolString> StepsOf(const TutorialLibrary& library, StringView tutorial) {
            Vector<PoolString> ids;
            if (const TutorialDefinition* definition = library.Find(tutorial)) {
                for (const TutorialStep& step : definition->steps) {
                    ids.push_back(step.id);
                }
            }
            return ids;
        }

        /// Every word of the active step is there to be read: no value the facts cannot give, no key and no placeholder left in the text
        void ExpectWholeText(GuidedRun& run) {
            const TutorialStep& step = *run.runner.GetStep();
            const String text(run.runner.GetText());
            const String id(step.id.ToStringView());
            EXPECT_FALSE(text.empty()) << id.c_str();
            for (const char* left : {"?", "{", "}", "tutorial.", "button.", "options.", "  ", "«»"}) {
                EXPECT_EQ(text.find(left), String::npos) << id.c_str() << ": " << text.c_str();
            }
            const Context* context = run.host.GetTutorialContext();
            for (const TutorialTextArg& arg : step.args) {
                if (arg.word.has_value()) {
                    const Optional<PoolString> word = ReadTutorialValue(*arg.word, context);
                    EXPECT_TRUE(word.has_value() && !word->Empty()) << id.c_str() << ": no word for " << String(arg.name.ToStringView()).c_str() << " in " << text.c_str();
                }
            }
        }

        /// The guided hand played from its first step to its last: the person's move is the one the table offers, a step that is read is
        /// confirmed. @p shown is called once for each step as it becomes active.
        template <typename TShown>
        void PlayGuidedHand(GuidedRun& run, TShown shown) {
            ASSERT_TRUE(run.runner.Start(TutorialStepNames::firstHand).has_value());
            Vector<PoolString> visited;
            for (int update = 0; run.runner.GetPhase() != TutorialPhase::Idle; ++update) {
                ASSERT_LT(update, kMostUpdates) << "the run stands at " << String(run.runner.GetStep()->id.ToStringView()).c_str();
                run.runner.Update();
                if (run.runner.GetPhase() != TutorialPhase::Active) {
                    continue;
                }
                const TutorialStep& step = *run.runner.GetStep();
                const bool personPresses = step.target.rect == TutorialStepNames::move || step.target.rect == TutorialStepNames::declare;
                if (visited.empty() || visited.back() != step.id) {
                    visited.push_back(step.id);
                    ExpectWholeText(run);
                    // A step that points at a move is there on the person's turn, one that waits for the others is not
                    if (personPresses || (step.done.has_value() && !step.confirm)) {
                        EXPECT_EQ(run.host.table.GetSession().ActorIsPerson(), personPresses) << String(step.id.ToStringView()).c_str();
                    }
                    shown(step);
                }
                if (step.confirm) {
                    ASSERT_TRUE(run.runner.Confirm());
                    continue;
                }
                if (Require(ReadTutorialValue(Require(step.done), run.host.GetTutorialContext()))) {
                    continue;
                }
                if (step.target.rect == TutorialStepNames::declare) {
                    run.host.declaring = true;
                    continue;
                }
                ASSERT_TRUE(PlayTutorialAction(run.host.table)) << String(step.id.ToStringView()).c_str();
            }
            EXPECT_EQ(visited, StepsOf(run.library, TutorialStepNames::firstHand));
            EXPECT_EQ(Require(run.progress.Find(TutorialStepNames::firstHand)).state, TutorialRecordState::Completed);
        }

    }  // namespace

    TEST(TutorialSteps, TheScriptedHandReachesEveryStepInOrderToItsEndInBothLanguages) {
        for (const PoolString language : kLanguages) {
            SCOPED_TRACE(String(language.ToStringView()).c_str());
            GuidedRun run(language);
            PlayGuidedHand(run, [](const TutorialStep&) {});
            EXPECT_EQ(run.host.table.MovesDone(), run.host.script.moves.size());
            EXPECT_TRUE(run.strings.GetMissing().empty()) << run.strings.GetMissing().front().key.c_str();
        }
    }

    TEST(TutorialSteps, TheNumbersAndTilesOfTheTextsAreTheOnesOfTheRules) {
        GuidedRun run;
        int compared = 0;
        PlayGuidedHand(run, [&run, &compared](const TutorialStep& step) {
            const HandModel& hand = run.host.table.GetMatch().Hand();
            const TableView view = MakeTableView(hand, kTutorialPerson);
            const String shownText(run.runner.GetText());
            if (step.id == "goal"_intern) {
                const int needed = Shanten(CountTiles(view.own.concealed), static_cast<int>(view.own.melds.size())) + 1;
                EXPECT_GT(needed, 0);
                const String number = Format("{}", needed);
                EXPECT_EQ(shownText, Tr(run.strings, "tutorial.goal", {{"needed", number}}));
                ++compared;
            } else if (step.id == "waits"_intern) {
                String names;
                int copies = 0;
                for (const WaitEntry& wait : WaitingTiles(view)) {
                    AppendFormat(names, "{}{}", names.empty() ? "" : ", ", TileName(run.strings, wait.tile));
                    copies += wait.unseen;
                }
                EXPECT_EQ(names, Format("{}, {}", TileName(run.strings, T("5m")), TileName(run.strings, T("8m"))));
                const String number = Format("{}", copies);
                EXPECT_EQ(shownText, Tr(run.strings, "tutorial.waits", {{"waits", names}, {"copies", number}}));
                ++compared;
            } else if (step.id == "score"_intern) {
                const HandSettlement settlement = SettleHand(hand);
                ASSERT_EQ(settlement.winner, kTutorialPerson);
                const ScoreBreakdown& winner = settlement.breakdowns[kTutorialPerson];
                const String points = Format("{}", winner.points);
                const String doubles = Format("{}", winner.doubles);
                const String score = Format("{}", winner.score);
                EXPECT_EQ(shownText, Tr(run.strings, "tutorial.score", {{"points", points}, {"doubles", doubles}, {"score", score}}));
                ++compared;
            }
        });
        EXPECT_EQ(compared, 3);
    }

    TEST(TutorialSteps, AToolThatAdvancesEveryStepFindsTheTableAtTheStepsMark) {
        GuidedRun run;
        ASSERT_TRUE(run.runner.Start(TutorialStepNames::firstHand).has_value());
        for (int update = 0; run.runner.GetPhase() != TutorialPhase::Idle; ++update) {
            ASSERT_LT(update, kMostUpdates);
            run.runner.Update();
            if (run.runner.GetPhase() != TutorialPhase::Active) {
                continue;
            }
            const TutorialStep& step = *run.runner.GetStep();
            if (step.situation.name == TutorialStepNames::at) {
                const auto mark = EnumUtils<TutorialMark>::Cast(step.situation.argument);
                ASSERT_TRUE(mark.has_value()) << step.situation.argument.c_str();
                EXPECT_EQ(run.host.table.MovesDone(), Require(run.host.script.MovesBefore(*mark))) << String(step.id.ToStringView()).c_str();
            }
            // The switch of the declaration is the player's, which a tool that advances never presses
            ExpectWholeText(run);
            ASSERT_TRUE(run.runner.Advance());
        }
        EXPECT_EQ(Require(run.progress.Find(TutorialStepNames::firstHand)).state, TutorialRecordState::Completed);
        EXPECT_EQ(run.host.table.MovesDone(), run.host.script.moves.size());
    }

    TEST(TutorialSteps, TheOfferIsOneStepThatIsConfirmedOrSkipped) {
        for (const PoolString language : kLanguages) {
            SCOPED_TRACE(String(language.ToStringView()).c_str());
            GuidedRun run(language);
            const StringView offer = TutorialStepNames::offer;
            ASSERT_TRUE(run.runner.Start(offer).has_value());
            run.runner.Update();
            ASSERT_EQ(run.runner.GetPhase(), TutorialPhase::Active);
            ExpectWholeText(run);
            EXPECT_TRUE(run.runner.Confirm());
            EXPECT_EQ(run.runner.GetPhase(), TutorialPhase::Idle);
            EXPECT_EQ(Require(run.progress.Find(offer)).state, TutorialRecordState::Completed);

            ASSERT_TRUE(run.runner.Replay(offer).has_value());
            EXPECT_TRUE(run.runner.Skip());
            EXPECT_EQ(Require(run.progress.Find(offer)).state, TutorialRecordState::Skipped);
        }
    }

    TEST(TutorialSteps, TheFactsTellNothingTheViewerCannotSee) {
        const UIStrings& strings = ShippedWords();
        const HandModel first = SwappedOthersModel(false);
        const HandModel second = SwappedOthersModel(true);
        const TableView firstView = MakeTableView(first, kSeat0);
        const TableView secondView = MakeTableView(second, kSeat0);
        const TutorialFacts facts = MakeTutorialFacts({.view = firstView}, strings);
        EXPECT_EQ(facts, MakeTutorialFacts({.view = secondView}, strings));
        // Before the hand is over a score handed in is not read
        const ScoreBreakdown score = {.points = 40, .doubles = 1, .score = 80};
        EXPECT_EQ(facts, MakeTutorialFacts({.view = firstView, .winner = &score}, strings));
        EXPECT_FALSE(facts.handOver);
    }

    TEST(TutorialSteps, ATapThatOnlySelectsIsAskedForTwice) {
        const UIStrings& strings = ShippedWords();
        const TableView view;
        const TutorialFacts click = MakeTutorialFacts({.view = view}, strings);
        const TutorialFacts taps = MakeTutorialFacts({.view = view, .tapToSelect = true}, strings);
        EXPECT_NE(click.press, taps.press);
        for (const PoolString press : {click.press, taps.press}) {
            EXPECT_TRUE(strings.Find(press.ToStringView()).has_value()) << String(press.ToStringView()).c_str();
        }
        EXPECT_FALSE(click.handOver) << "the view of no seat is of no finished hand";
    }

}  // namespace BECore::Mahjong::Tests
