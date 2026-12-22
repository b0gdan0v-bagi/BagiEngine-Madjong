#include <BECore/Application/ApplicationConfig.h>
#include <BECore/Bindings/BindingData.h>
#include <BECore/Resource/TextureLibrary.h>
#include <BECore/Scene/SceneManager.h>
#include <BECore/Tutorial/TutorialData.h>
#include <BECore/Values/ValueLinkScope.h>
#include <BECore/Widgets/PanelAssets/PanelAsset.h>
#include <Common/ConfigFilesCheck.h>
#include <Common/EngineEnvironment.h>
#include <CoreSDL/SDLWindowConfig.h>
#include <Mahjong/Online/OnlineServerUrl.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Rules/ScoreTableReader.h>
#include <Mahjong/Table/HudFacts.h>
#include <Mahjong/Table/TutorialFacts.h>
#include <Mahjong/Table/TutorialScript.h>
#include <tests/ShippedScene.h>

namespace BECore::Mahjong::Tests {

    class MahjongConfigFilesTest : public ::testing::Test {
    protected:
        static void SetUpTestSuite() {
            BECore::Tests::EngineEnvironment::EnsureCoreServices();
        }
    };

    TEST_F(MahjongConfigFilesTest, TheShippedConfigsAreCleanUnderTheStrictMode) {
        // `config/nodes/` needs no call of its own: the finder expands the references of `SceneConfig`, and
        // `MahjongSceneFilesTest.NoNodeFileIsLeftOut` holds that the folder has exactly the files the scene refers to.
        const Vector<BECore::Tests::ConfigReader> readers{
            {"ApplicationConfig", [](IDeserializer& d) { ApplicationConfig{}.Deserialize(d); }},
            {"SceneConfig", [](IDeserializer& d) { New<SceneManager>()->Deserialize(d); }},
            {"TextureLibrary", [](IDeserializer& d) { TextureLibrary{}.Load(d); }},
            {"MahjongBindings",
             [](IDeserializer& d) {
                 const ValueLinkScope scope(kBindingsConfigName);
                 BindingsDocument{}.Deserialize(d);
             }},
            {"MahjongOnlineConfig", [](IDeserializer& d) { OnlineServerConfig{}.Deserialize(d); }},
            {"MahjongTutorial",
             [](IDeserializer& d) {
                 const ValueLinkScope scope(kTutorialStepsName);
                 TutorialLibrary{}.Deserialize(d);
             }},
            {"MahjongTutorialHand", [](IDeserializer& d) { TutorialHandFile{}.Deserialize(d); }},
        };
        const Vector<BECore::Tests::HandReadConfig> byHand{
            {"TableLayout", "ParseTableLayoutSpec, strict itself; TableLayoutSpecTest.TheShippedFileParsesWithNoError"},
            {"UIStrings", "UIStrings::LoadFromXml, the string table, its keys are the data; StringsTest.TheShippedFileLoadsWithNoProblems"},
            {"UIThemes", "UIThemes::LoadFromXml; MahjongThemesTest.TheShippedFileLoadsWithNoProblem"},
        };
        BECore::Tests::ExpectConfigFilesClean(ShippedConfigDirectory(), readers, byHand);
    }

    TEST_F(MahjongConfigFilesTest, TheSubfolderAndOverlayConfigsAreCleanUnderTheStrictMode) {
        // `config/bots/` needs no call: only the arena reads it, its reader is strict itself and `ArenaProfileFileTest` reads the
        // shipped file.
        const Path root = ShippedConfigDirectory().Parent();

        Vector<BECore::Tests::ConfigReader> presets;
        for (const RulePresetFile& file : ShippedRulePresetFiles()) {
            presets.push_back({file.fileName.substr(0, file.fileName.rfind('.')), [](IDeserializer& d) {
                                   // The keys of a preset that the values are not: the preset reader takes them
                                   d.NoteKnownKey("name");
                                   d.NoteKnownKey("base");
                                   d.NoteKnownKey(kScoreTableElement);
                                   RuleSet{}.Deserialize(d);
                               }});
        }
        BECore::Tests::ExpectConfigFilesClean(ShippedConfigDirectory() / "rules", presets, {});

        const Vector<BECore::Tests::ConfigReader> panels{
            {"MahjongDebugPanel",
             [](IDeserializer& d) {
                 const ValueLinkScope scope("MahjongDebugPanel");
                 d.SetStrictValues(true);
                 New<PanelAsset>()->Deserialize(d);
             }},
        };
        BECore::Tests::ExpectConfigFilesClean(ShippedConfigDirectory() / "panels", panels, {});

        const Vector<BECore::Tests::ConfigReader> page{
            {"ApplicationConfig", [](IDeserializer& d) { ApplicationConfig{}.Deserialize(d); }},
        };
        BECore::Tests::ExpectConfigFilesClean(root / "web" / "config", page, {});

        const Vector<BECore::Tests::ConfigReader> phone{
            {"ApplicationConfig", [](IDeserializer& d) { ApplicationConfig{}.Deserialize(d); }},
            {"SDLWindowConfig",
             [](IDeserializer& d) {
                 if (d.BeginObject("window")) {
                     SDLWindowConfig{}.Deserialize(d);
                     d.EndObject();
                 }
             }},
        };
        BECore::Tests::ExpectConfigFilesClean(root / "mobile" / "config", phone, {});
    }

    TEST_F(MahjongConfigFilesTest, ThePageAndThePhoneKeepTheGamesClearColourAndPacing) {
        const Path root = ShippedConfigDirectory().Parent();
        XmlConfig themes = XmlConfig::Create();
        ASSERT_TRUE(themes.LoadFromFile(root / "config" / "UIThemes.xml"));
        String rim;
        for (const XmlNode& color : themes.GetRoot().GetChild("theme").Children()) {  // the first theme is the default one
            if (color.GetAttribute("name").value_or("") == "feltRim") {
                rim = color.GetAttribute("value").value_or("");
            }
        }
        ASSERT_FALSE(rim.empty());
        for (const char* folder : {"config", "web/config", "mobile/config"}) {
            XmlConfig config = XmlConfig::Create();
            ASSERT_TRUE(config.LoadFromFile(root / folder / "ApplicationConfig.xml")) << folder;
            const XmlNode clear = config.GetRoot().GetChild("clearColor");
            const auto channel = [&clear](StringView name) { return clear.GetAttribute(name).value_or("missing"); };
            EXPECT_EQ(Format("{},{},{},{}", channel("r"), channel("g"), channel("b"), channel("a")), rim) << folder;
            EXPECT_EQ(config.GetRoot().GetChild("framePacing").GetAttribute("mode").value_or(""), "OnDemand") << folder;
        }
    }

    TEST_F(MahjongConfigFilesTest, ThePhoneWindowIsFullScreenAndLetsTheDeviceTurnIt) {
        XmlConfig config = XmlConfig::Create();
        ASSERT_TRUE(config.LoadFromFile(ShippedConfigDirectory().Parent() / "mobile" / "config" / "SDLWindowConfig.xml"));
        const Optional<StringView> flags = config.GetRoot().GetChild("window").GetAttribute("windowFlags");
        ASSERT_TRUE(flags.has_value());
        const String listed = Format("|{}|", *flags);
        // The file replaces the engine's as a whole, so it repeats what the engine's asks for
        for (const char* wanted : {"|SDL_WINDOW_FULLSCREEN|", "|SDL_WINDOW_OPENGL|", "|SDL_WINDOW_HIGH_PIXEL_DENSITY|", "|SDL_WINDOW_RESIZABLE|"}) {
            EXPECT_NE(listed.find(wanted), String::npos) << wanted << " in " << listed;
        }
        EXPECT_EQ(listed.find("|SDL_WINDOW_VULKAN|"), String::npos) << "a phone build has no Vulkan backend";
    }

    TEST_F(MahjongConfigFilesTest, ThePhoneDrawsWithGlesAndFallsBackToTheSdlRenderer) {
        const Path root = ShippedConfigDirectory().Parent();
        XmlConfig phone = XmlConfig::Create();
        XmlConfig desktop = XmlConfig::Create();
        ASSERT_TRUE(phone.LoadFromFile(root / "mobile" / "config" / "ApplicationConfig.xml"));
        ASSERT_TRUE(desktop.LoadFromFile(root / "config" / "ApplicationConfig.xml"));
        EXPECT_EQ(phone.GetRoot().GetAttribute("renderer").value_or(""), "WebGlRendererBackend");
        EXPECT_EQ(phone.GetRoot().GetAttribute("fallbackRenderer").value_or(""), "SDLRendererBackend");
        // Home's table turns by itself on both, so the phone repeats the desktop's rate of that loop
        const XmlNode phonePacing = phone.GetRoot().GetChild("framePacing");
        const XmlNode desktopPacing = desktop.GetRoot().GetChild("framePacing");
        EXPECT_EQ(phonePacing.GetAttribute("decorativeFps").value_or("missing"), desktopPacing.GetAttribute("decorativeFps").value_or("missing"));
        EXPECT_EQ(phone.GetRoot().GetChild("assets").GetAttribute("budgetMB").value_or(""), "256");
    }

}  // namespace BECore::Mahjong::Tests
