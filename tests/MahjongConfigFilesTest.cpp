#include <BECore/Application/ApplicationConfig.h>
#include <BECore/Resource/TextureLibrary.h>
#include <BECore/Scene/SceneManager.h>
#include <BECore/Values/ValueLinkScope.h>
#include <Common/ConfigFilesCheck.h>
#include <Common/EngineEnvironment.h>
#include <Mahjong/Table/HudValues.h>
#include <tests/ShippedHudValues.h>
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
            {"MahjongHudValues",
             [](IDeserializer& d) {
                 const ValueLinkScope scope(kShippedHudValuesName);
                 HudValues{}.Deserialize(d);
             }},
        };
        const Vector<BECore::Tests::HandReadConfig> byHand{
            {"TableLayout", "ParseTableLayoutSpec, strict itself; TableLayoutSpecTest.TheShippedFileParsesWithNoError"},
            {"UIStrings", "the string table, its keys are the data; StringsTest.TheShippedFileLoadsWithNoProblems"},
            {"UIThemes", "UIThemes::LoadFromXml; MahjongThemesTest.TheShippedFileLoadsWithNoProblem"},
            {"MahjongOnlineConfig", "ReadOnlineServerConfig; MahjongOnlineServerUrlTest.TheShippedConfigNamesASecureServer"},
        };
        BECore::Tests::ExpectConfigFilesClean(ShippedConfigDirectory(), readers, byHand);
    }

}  // namespace BECore::Mahjong::Tests
