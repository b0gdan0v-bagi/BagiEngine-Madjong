#include <BECore/UI/UIChoice.h>
#include <BECore/UI/UIDropdown.h>
#include <BECore/UI/UIVars.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Events/SDLEvents.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/RulesText.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongTableTestSupport.h>

/**
 * The choice of the rule preset on `Setup` (`Components/MahjongHudComponent.h`): what the panel offers and shows, what `Start` makes of it,
 * and the rules screen opened from the panel. The sizes of the panel: `MahjongHudTest.cpp` and `MahjongTouchSizeTest.cpp`.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kSetRules = "MahjongSetRules";
        constexpr const char* kReadRules = "MahjongSetupRules";

        /// The settings the game has with the preset `name` put into them.
        MahjongSettings WithPreset(const MahjongGame& game, StringView name) {
            MahjongSettings settings = game.GetSettings();
            const RulePreset* preset = FindRulePreset(name);
            if (preset == nullptr) {
                ADD_FAILURE() << "no preset " << String(name).c_str();
                return settings;
            }
            ApplyPreset(settings, *preset);
            return settings;
        }

        /// The first line of the page `page` of the rules of `settings`, in the language on screen.
        String FirstRulesLine(const MahjongSettings& settings, int page) {
            const RulesPage text = FormatRulesPage(CoreManager::GetUIStrings(), settings, page);
            return text.lines.empty() ? String() : text.lines.front();
        }

        void PressEscape() {
            SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
        }

    }  // namespace

    class MahjongSetupRulesTest : public MahjongTableTestBase {
    protected:
        void SetUp() override {
            _folder = TestTempDirectory("BagiMahjongSetupRulesTest");
            BECore::Tests::RemoveDirectory(_folder);
            SetMatchSaveDirectory(_folder);
            MahjongTableTestBase::SetUp();
        }

        void TearDown() override {
            MahjongTableTestBase::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        /// A match of computers with the panel open over it, drawn.
        void OpenPanel() {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            _game->OpenSetup();
            Draw();
            ASSERT_TRUE(SetupShown());
        }

        void Pick(const char* preset) {
            EmitAction(kSetRules, preset);
            Draw();
        }

        static MahjongHudComponent& Hud() {
            return Require(MahjongHudComponent::GetActive());
        }

        String PendingRules() const {
            return String(Hud().PendingRules());
        }

        String Shown(const char* element) const {
            return DropdownAwareText(Element("Setup", element));
        }

    private:
        Path _folder;
    };

    TEST_F(MahjongSetupRulesTest, TheOptionsAreThePresetsOfTheWordTableInItsOrderWithTheirNamesInBothLanguages) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        const Span<const RulePresetWords> offered = OfferedRulePresets();
        const UIElement& dropdown = Require(Element("Setup", "SetupRules"));
        ASSERT_EQ(dropdown.children.size(), offered.size());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            for (size_t i = 0; i < offered.size(); ++i) {
                const UIElement& option = *dropdown.children[i];
                EXPECT_EQ(UIChoice::GetValue(option).ToStringView(), offered[i].preset) << i;
                EXPECT_EQ(DropdownAwareText(&option), Tr(CoreManager::GetUIStrings(), offered[i].nameKey)) << i;
            }
        });
    }

    TEST_F(MahjongSetupRulesTest, ThePanelShowsTheGamesRulesAndTheLineOfThePickInTheLanguageOnScreen) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        EXPECT_EQ(Var("setupRules"), String(kClassicRulesName));
        EXPECT_EQ(Shown("SetupRules"), "Classic");
        EXPECT_EQ(Shown("RulesLine"), RulePresetLine(CoreManager::GetUIStrings(), kClassicRulesName));

        ASSERT_NO_FATAL_FAILURE(Pick("hong-kong"));
        EXPECT_EQ(PendingRules(), "hong-kong");
        EXPECT_EQ(Shown("SetupRules"), "Hong Kong");
        const String english = RulePresetLine(CoreManager::GetUIStrings(), "hong-kong");
        EXPECT_EQ(Shown("RulesLine"), english);
        EXPECT_TRUE(_game->GetSettings().rulesName.Empty()) << "nothing is applied before Start";

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Shown("SetupRules"), "Гонконг");
        EXPECT_NE(Shown("RulesLine"), english);
        EXPECT_EQ(Shown("RulesLine"), RulePresetLine(CoreManager::GetUIStrings(), "hong-kong"));
        ASSERT_TRUE(_game->SetLanguage("en"_intern));
    }

    TEST_F(MahjongSetupRulesTest, AnOptionOfTheOpenListIsChosenByAClick) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_TRUE(ClickElement("Setup", "SetupRules"));
        Draw();
        ASSERT_TRUE(Require(Require(Element("Setup", "SetupRules")).Cast<UIDropdown>()).IsPopupOpen());
        ASSERT_TRUE(ClickElement("Setup", "SetupRules2"));
        Draw();
        EXPECT_EQ(PendingRules(), String(OfferedRulePresets()[2].preset));
        EXPECT_EQ(Var("setupRules"), PendingRules());
    }

    TEST_F(MahjongSetupRulesTest, ANameNoPresetHasAndAPickWithThePanelClosedAreIgnored) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Pick("no-calling"));
        for (const char* bad : {"my-house", "", "Hong Kong", "HONG-KONG"}) {
            ASSERT_NO_FATAL_FAILURE(Pick(bad));
            EXPECT_EQ(PendingRules(), "no-calling") << bad;
            EXPECT_EQ(Var("setupRules"), "no-calling") << bad;
        }
        _game->CloseSetup();
        Draw();
        ASSERT_NO_FATAL_FAILURE(Pick("hong-kong"));
        EXPECT_EQ(PendingRules(), String(kClassicRulesName)) << "with no panel it is the game's own";
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(PendingRules(), String(kClassicRulesName));
    }

    TEST_F(MahjongSetupRulesTest, StartPlaysThePickAndItIsTheChoiceAfterARestart) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Pick("hong-kong"));
        ASSERT_TRUE(ClickElement("Setup", "Start"));
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        EXPECT_EQ(RulesNameOf(_game->GetMatch().GetSettings()), "hong-kong");
        EXPECT_TRUE(_game->GetMatch().GetSettings().flowers);
        EXPECT_EQ(_game->GetChosenRules(), "hong-kong");
        _game->FlushSave();

        IntrusivePtr<MahjongGame> second = New<MahjongGame>();
        second->Start();
        EXPECT_EQ(second->GetChosenRules(), "hong-kong");
        EXPECT_EQ(RulesNameOf(second->GetSettings()), "hong-kong");
        second->Stop();
    }

    TEST_F(MahjongSetupRulesTest, ClosingThePanelAppliesNoPick) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Pick("hong-kong"));
        ASSERT_TRUE(ClickElement("Setup", "SetupClose"));
        Draw();
        EXPECT_TRUE(_game->IsHomeOpen()) << "the cross goes back to Home";
        EXPECT_TRUE(_game->GetSettings().rulesName.Empty());
        EXPECT_EQ(_game->GetChosenRules(), kClassicRulesName);
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(PendingRules(), String(kClassicRulesName)) << "the next visit starts from the game's";
    }

    TEST_F(MahjongSetupRulesTest, WhileContinueIsOfferedThePanelShowsTheSavedMatchsRulesAndContinueLeavesTheChoice) {
        {
            IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
            ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8, "rules": "no-calling"})").has_value());
            ASSERT_TRUE(saver->ChooseRules("hong-kong"));
            saver->FlushSave();
        }
        _game->Start();
        Draw();
        ASSERT_NO_FATAL_FAILURE(OpenFormFromHome());
        ASSERT_TRUE(_game->CanContinue());
        EXPECT_EQ(PendingRules(), "no-calling");
        EXPECT_EQ(Shown("SetupRules"), "No calling");

        ASSERT_NO_FATAL_FAILURE(Pick("classic-flowers"));
        ASSERT_TRUE(ClickElement("Setup", "Continue"));
        Draw();
        EXPECT_EQ(RulesNameOf(_game->GetMatch().GetSettings()), "no-calling");
        EXPECT_EQ(_game->GetChosenRules(), "hong-kong");

        _game->OpenSetup();
        Draw();
        EXPECT_EQ(PendingRules(), "hong-kong") << "with no offer the panel shows the rules of the next match";
    }

    TEST_F(MahjongSetupRulesTest, TheRulesOfAControlResetAreWhatThePanelThenShows) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_TRUE(ResetText(*_game->AsControllable(), R"({"seed": 5, "rules": "hong-kong"})").has_value());
        Draw();
        _game->OpenSetup();
        Draw();
        EXPECT_EQ(PendingRules(), "hong-kong");
        EXPECT_EQ(Var("setupRules"), "hong-kong");
        EXPECT_EQ(_game->GetChosenRules(), kClassicRulesName) << "it is no choice until Start";
    }

    TEST_F(MahjongSetupRulesTest, TheRulesScreenOpensOnThePickAndEscapeReturnsToThePanel) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Pick("hong-kong"));
        const MahjongSettings preview = WithPreset(*_game, "hong-kong");
        const MahjongSettings table = _game->GetMatch().GetSettings();
        ASSERT_NE(FirstRulesLine(preview, 0), FirstRulesLine(table, 0)) << "the test needs a page that differs";

        ASSERT_TRUE(ClickElement("Setup", "SetupRulesRead"));
        Draw();
        ASSERT_TRUE(_game->IsRulesOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_EQ(Hud().CurrentRulesPage(), 0);
        EXPECT_EQ(Var("rulesLine0"), FirstRulesLine(preview, 0));
        EmitAction("MahjongRulesNext");
        Draw();
        EXPECT_EQ(Var("rulesLine0"), FirstRulesLine(preview, 1)) << "the pager stays on the pick";

        PressEscape();
        Draw();
        EXPECT_FALSE(_game->IsRulesOpen());
        EXPECT_TRUE(_game->IsSetupOpen());
        EXPECT_EQ(PendingRules(), "hong-kong");
        EXPECT_TRUE(_game->GetSettings().rulesName.Empty()) << "reading applies nothing";

        ASSERT_TRUE(ClickElement("Setup", "SetupRulesRead"));
        Draw();
        EXPECT_EQ(Hud().CurrentRulesPage(), 0) << "each opening begins at the first page";
        ASSERT_TRUE(ClickElement("RulesAction", "RulesClose"));
        Draw();
        EXPECT_TRUE(_game->IsSetupOpen());

        _game->CloseSetup();
        Draw();
        EmitAction("MahjongRules");
        Draw();
        ASSERT_TRUE(_game->IsRulesOpen());
        EXPECT_EQ(Var("rulesLine0"), FirstRulesLine(table, 0)) << "the screen of the table shows the table's rules";
    }

    TEST_F(MahjongSetupRulesTest, UnchangedFramesSetNoVariable) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Pick("hong-kong"));
        uint64_t version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << "the panel";

        EmitAction(kReadRules);
        Draw();
        ASSERT_TRUE(_game->IsRulesOpen());
        version = CoreManager::GetUIVars().GetVersion();
        Draw();
        Draw();
        EXPECT_EQ(CoreManager::GetUIVars().GetVersion(), version) << "the rules over it";
    }

}  // namespace BECore::Mahjong::Tests
