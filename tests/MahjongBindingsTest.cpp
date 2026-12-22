#include <BECore/Bindings/BindingSources.h>
#include <Common/Printers.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/TutorialTestSupport.h>

/**
 * The scene's bindings (`config/MahjongBindings.xml`, run by the node `BindingsHost`) on the shipped scene: the file itself, the close
 * buttons it answers and the machines over the HUD's facts. What a stale click of such a button leaves alone is held beside each screen's own
 * cases, what the machines show beside the HUD's and the end screens'.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint64_t kPracticeSeed = 11;

        struct CloseAction {
            const char* binding;
            const char* action;
        };
        constexpr CloseAction kOptionsClose{"optionsBack", "MahjongOptionsBack"};
        constexpr CloseAction kRulesClose{"rulesClose", "MahjongRulesClose"};
        constexpr CloseAction kReviewClose{"reviewClose", "MahjongReviewClose"};
        constexpr CloseAction kSetupClose{"setupClose", "MahjongSetupClose"};

    }  // namespace

    class MahjongBindingsTest : public MahjongTableTestBase {
    protected:
        bool OnBoard() const override {
            return false;
        }

        /// How often the binding `id` of what runs called its method; a failure of the test when there is no such binding.
        uint64_t CallsOf(const char* id) const {
            const BindingsComponent* bindings = Bindings();
            const BindingRunner* runner = bindings != nullptr ? bindings->GetRunner() : nullptr;
            if (runner != nullptr) {
                const auto& rules = runner->Bindings().bindings;
                for (size_t i = 0; i < rules.size(); ++i) {
                    if (rules[i].id == PoolString::Intern(id)) {
                        return runner->Counts(i).calls;
                    }
                }
            }
            ADD_FAILURE() << "no running binding " << id;
            return 0;
        }

        /// Emits the action and expects its binding to have made one call.
        void EmitAndExpectTheCall(const CloseAction& close) {
            const uint64_t before = CallsOf(close.binding);
            EmitAction(close.action);
            EXPECT_EQ(CallsOf(close.binding), before + 1) << close.action;
        }
    };

    // `CheckBindingsFolder` passes over a file that is no bindings document, so a walk that missed the shipped one is as clean as a good one
    TEST_F(MahjongBindingsTest, TheShippedFolderIsCleanAndTheDocumentHoldsItsBindingsAndMachines) {
        const Vector<String> problems = CheckBindingsFolder(ShippedConfigDirectory());
        EXPECT_TRUE(problems.empty()) << (problems.empty() ? "" : problems.front().c_str());

        const IntrusivePtr<const LinkedBindings> linked = LoadShippedBindings();
        ASSERT_TRUE(linked);
        Vector<PoolString> ids;
        for (const auto& binding : linked->bindings) {
            ids.push_back(binding.id);
        }
        EXPECT_EQ(ids, (Vector<PoolString>{"optionsBack"_intern, "rulesClose"_intern, "reviewClose"_intern, "setupClose"_intern}));
        Vector<PoolString> machines;
        for (const auto& machine : linked->machines) {
            machines.push_back(machine.id);
        }
        EXPECT_EQ(machines, (Vector<PoolString>{"moveLine"_intern, "standings"_intern}));
    }

    TEST_F(MahjongBindingsTest, EachCloseActionClosesItsScreenThroughItsBinding) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        _game->OpenOptions();
        ASSERT_NO_FATAL_FAILURE(EmitAndExpectTheCall(kOptionsClose));
        EXPECT_FALSE(_game->IsOptionsOpen());

        _game->OpenRules();
        ASSERT_NO_FATAL_FAILURE(EmitAndExpectTheCall(kRulesClose));
        EXPECT_FALSE(_game->IsRulesOpen());

        ComputerPlayer standIn{kSeed};
        ASSERT_NO_FATAL_FAILURE(PlayHandWithStandIn(_game->GetSession(), _game->GetMatch(), standIn));
        ASSERT_EQ(_game->GetSession().GetPhase(), SessionPhase::HandOver);
        _game->OpenReview();
        ASSERT_TRUE(_game->IsReviewOpen());
        ASSERT_NO_FATAL_FAILURE(EmitAndExpectTheCall(kReviewClose));
        EXPECT_FALSE(_game->IsReviewOpen());

        _game->OpenSetup();
        ASSERT_NO_FATAL_FAILURE(EmitAndExpectTheCall(kSetupClose));
        EXPECT_TRUE(_game->IsSetupOpen()) << "the cross of the form goes back to Home";
        EXPECT_TRUE(_game->IsHomeOpen());
    }

    // The root menu closes by Escape or a match, never by a cross: Home has none, and a late click of the form's must not close it
    TEST_F(MahjongBindingsTest, TheCrossOfTheFormCallsNothingWhileHomeIsUp) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        _game->OpenHome();
        EmitAction(kSetupClose.action);
        EXPECT_TRUE(_game->IsHomeOpen());
        EXPECT_EQ(CallsOf(kSetupClose.binding), 0u);
    }

    // `CloseSetup` ends the practice and the tutorial too, so a click that comes late must not reach it
    TEST_F(MahjongBindingsTest, ACloseOfSetupWhileItIsClosedCallsNothingAndEndsNeitherThePracticeNorTheTutorial) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();

        ASSERT_TRUE(_game->OpenPractice(kPracticeSeed));
        EmitAction(kSetupClose.action);
        EXPECT_TRUE(_game->IsPracticeOpen());

        _game->ClosePractice();
        ASSERT_TRUE(_game->OpenTutorial(ShippedTutorialScript()));
        EmitAction(kSetupClose.action);
        EXPECT_TRUE(_game->IsTutorialOpen());

        EXPECT_EQ(CallsOf(kSetupClose.binding), 0u);
    }

    TEST_F(MahjongBindingsTest, AMachineThatMissedTheEventCatchesUpAtTheUpdate) {
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        Draw();
        BindingsComponent* bindings = Bindings();
        ASSERT_NE(bindings, nullptr);

        bindings->SetEnabled(false);
        ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
        Draw();
        ASSERT_FALSE(OnScreen("Hud", "MoveLine"));

        bindings->SetEnabled(true);
        Draw();
        EXPECT_FALSE(OnScreen("Hud", "MoveLine")) << "the facts did not move again, so nothing was announced";
        UpdateScene();
        Draw();
        EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
    }

    TEST_F(MahjongBindingsTest, TheSourceOfTheFactsIsReadOnlyAndGoesWithTheScene) {
        const TypedRef facts = GetBindingSources().Find(kHudFactsSourceName);
        ASSERT_TRUE(facts);
        EXPECT_TRUE(facts.isConst);

        ASSERT_NO_FATAL_FAILURE(MahjongTableTestBase::TearDown());  // the one gtest calls afterwards finds nothing left to take down
        EXPECT_FALSE(GetBindingSources().Contains(kHudFactsSourceName));
    }

}  // namespace BECore::Mahjong::Tests
