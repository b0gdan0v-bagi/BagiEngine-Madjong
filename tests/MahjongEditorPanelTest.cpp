#if BE_WITH_EDITOR

#include <BECore/Config/ConfigManager.h>
#include <BECore/Control/JsonWriter.h>
#include <BECore/FileSystem/FileSystem.h>
#include <BECore/FileSystem/MountPoints.h>
#include <BECore/Input/ImGuiItemIndex.h>
#include <Common/JsonDoc.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Games/GameEditorTools.h>
#include <Mahjong/Editor/MahjongDebugPanel.h>
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameControlFixture.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/ShippedScene.h>

/**
 * The editor's debug panel: the shipped asset drawn by its host in an ImGui context with no backend, found by the labels a control client
 * finds it by, and what a cheat of the editor does to the table of the scene.
 */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr ImVec2 kDisplaySize{1280.0f, 900.0f};
        /// What `GameEditorPanels` begins a window with that the settings do not know
        constexpr ImVec2 kEditorFirstSize{360.0f, 240.0f};
        constexpr float kFrameSeconds = 1.0f / 60.0f;
        constexpr int kSettleFrames = 3;
        constexpr const char* kHostWindow = "Mahjong debug###GamePanel/mahjong/debug";
        constexpr const char* kAssetFile = "MahjongDebugPanel.xml";
        constexpr const char* kPanelChosenHand = "1p 1p 1p 2p 3p 4p 5p 6p 7p 8p 9p 9p 9p";
        /// `{}` slots: the command of the one button and its text
        constexpr const char* kSmallAsset = R"(<PanelAsset id="MahjongDebug" title="Mahjong debug" open="true">
  <sources><item name="match" model="MahjongDebugPanelModel"/></sources>
  <elements>
    <element type="PanelButton" id="go" command="{}" text="{}"/>
  </elements>
</PanelAsset>)";

        class MahjongEditorPanelTest : public MahjongGameControlTest {
        protected:
            void SetUp() override {
                MahjongGameControlTest::SetUp();
                directory = TestTempDirectory("mahjong_debug_panel");
                MakeEmptyDirectory(directory);
                WriteFile(directory / kAssetFile, ReadFile(ShippedConfigDirectory() / "panels" / kAssetFile));
                ASSERT_TRUE(files.Mount(MountPoints::config, directory));
                configs.Initialize();

                ImGui::CreateContext();
                ImGuiIO& io = ImGui::GetIO();
                io.DisplaySize = kDisplaySize;
                io.IniFilename = nullptr;
                io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
                index.Arm(*ImGui::GetCurrentContext());
                panel = MakeUnique<MahjongDebugPanel>(*game, configs);
            }

            void TearDown() override {
                panel.reset();
                index.Disarm();
                ImGui::DestroyContext();
                RemoveDirectory(directory);
                MahjongGameControlTest::TearDown();
            }

            /// The frame of the editor: its window, begun at the editor's small first size, around the content the panel draws
            void Frame() {
                ImGui::GetIO().DeltaTime = kFrameSeconds;
                ImGui::NewFrame();
                ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
                ImGui::SetNextWindowSize(kEditorFirstSize, ImGuiCond_FirstUseEver);
                if (ImGui::Begin(kHostWindow)) {
                    const int windows = ImGui::GetCurrentContext()->CurrentWindowStack.Size;
                    const int ids = ImGui::GetCurrentWindow()->IDStack.Size;
                    panel->Draw();
                    EXPECT_EQ(ImGui::GetCurrentContext()->CurrentWindowStack.Size, windows);
                    EXPECT_EQ(ImGui::GetCurrentWindow()->IDStack.Size, ids);
                }
                ImGui::End();
                ImGui::Render();
            }

            void Settle() {
                for (int i = 0; i < kSettleFrames; ++i) {
                    Frame();
                }
            }

            /// The first visible item whose label holds `part`
            const ImGuiItemRecord* Find(StringView part) {
                for (const ImGuiItemRecord& item : index.Items()) {
                    if (item.visible && StringView(item.label).find(part) != StringView::npos) {
                        return &item;
                    }
                }
                return nullptr;
            }

            void Click(StringView part) {
                const ImGuiItemRecord* item = Find(part);
                ASSERT_NE(item, nullptr) << String(part).c_str();
                const ImVec2 point(item->CenterX(), item->CenterY());
                ImGuiIO& io = ImGui::GetIO();
                io.AddMousePosEvent(point.x, point.y);
                Frame();
                io.AddMouseButtonEvent(0, true);
                Frame();
                io.AddMouseButtonEvent(0, false);
                Frame();
                Settle();
            }

            void ExpectEveryControl() {
                for (const char* label : {"##tiles", "##draws", "##wallSeed", "First person", "Deal", "Go to hand", "Finish hand", "Next hand", "Finish match"}) {
                    EXPECT_NE(Find(label), nullptr) << label;
                }
            }

            Path directory;
            FileSystem files;
            ConfigManager configs{files};
            ImGuiItemIndex index;
            UniquePtr<MahjongDebugPanel> panel;
        };

    }  // namespace

    TEST_F(MahjongEditorPanelTest, TheShippedAssetLoadsWithNoIssueAndANewWindowShowsEveryControl) {
        Settle();

        const PanelAssetHolder& asset = panel->GetAsset();
        for (const PanelIssue& issue : asset.Issues()) {
            ADD_FAILURE() << issue.where.c_str() << ": " << issue.message.c_str();
        }
        ASSERT_TRUE(asset.Current());
        ExpectEveryControl();
        EXPECT_EQ(Find("##toggle"), nullptr);
    }

    TEST_F(MahjongEditorPanelTest, AMatchIsListedAndAClickRunsItsCheat) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PCCC"})"));
        Settle();
        ExpectEveryControl();
        EXPECT_NE(Find("##toggle"), nullptr);
        ASSERT_EQ(game->GetLocalSession().GetPhase(), SessionPhase::Playing);

        ASSERT_NO_FATAL_FAILURE(Click("Finish hand"));

        EXPECT_EQ(game->GetLocalSession().GetPhase(), SessionPhase::HandOver);
    }

    TEST_F(MahjongEditorPanelTest, AChangedFileIsDrawnAndABadOneKeepsTheLastGoodAsset) {
        const PoolString name = PoolString::Intern(kMahjongDebugPanelAsset);
        Settle();
        ASSERT_EQ(Find("Play it out"), nullptr);

        WriteFile(directory / kAssetFile, Format(kSmallAsset, MahjongDebugCommands::kFinishHand, "Play it out"));
        ASSERT_TRUE(configs.ReloadConfig(name));
        Settle();
        EXPECT_NE(Find("Play it out"), nullptr);
        EXPECT_EQ(Find("Finish match"), nullptr);

        // A command that is not the panel's is an issue
        WriteFile(directory / kAssetFile, Format(kSmallAsset, "mahjong.finish_hand", "Other"));
        ASSERT_TRUE(configs.ReloadConfig(name));
        Settle();
        EXPECT_FALSE(panel->GetAsset().Issues().empty());
        EXPECT_NE(Find("Play it out"), nullptr);
        EXPECT_EQ(Find("Other"), nullptr);

        ConfigEvents::ConfigReloadFailedEvent::Emit(name, String("unreadable"));
        Settle();
        EXPECT_EQ(panel->GetAsset().Failure(), "unreadable");
        EXPECT_NE(Find("Play it out"), nullptr);
    }

    TEST_F(MahjongEditorPanelTest, TheGameRegistersOnePanel) {
        ControlService service;
        GameEditorTools tools;
        tools.Activate(*game, service);

        ASSERT_EQ(tools.GetPanels().size(), 1u);
        const GameToolPanelEntry& entry = *tools.GetPanels().front();
        EXPECT_EQ(entry.panel.id, "debug");
        EXPECT_EQ(entry.panel.title, "Mahjong debug");
        tools.Clear();
    }

    class MahjongEditorTableTest : public MahjongTableTestBase {
    protected:
        void Cheat(StringView method, StringView arguments) {
            const JsonDoc document(arguments);
            String answer;
            JsonWriter writer(answer);
            const auto done = GameManager::GetInstance().GetEditorTools().Invoke(method, document.Root(), writer);
            ASSERT_TRUE(done.has_value()) << done.error().code.c_str() << ": " << done.error().message.c_str();
        }
    };

    TEST_F(MahjongEditorTableTest, TheTableShowsTheDealtHandAndThenTheScoreOfTheFinishedOne) {
        ASSERT_TRUE(_game->IsSetupOpen());

        ASSERT_NO_FATAL_FAILURE(Cheat("mahjong.deal", Format("{{\"hand\": \"{}\", \"draws\": \"Ew\"}}", kPanelChosenHand)));
        Draw();

        EXPECT_FALSE(_game->IsSetupOpen());
        const Seat viewer = _table->GetLayout().viewer;
        ASSERT_EQ(viewer, kSeat0);
        EXPECT_EQ(SortedTileIds(Hand().GetHand(viewer).concealed), SortedTileIds(Format("{} Ew", kPanelChosenHand)));
        ASSERT_NE(HandSlot(kDealtTiles), nullptr);
        EXPECT_EQ(FaceUpHandTiles(viewer), kDealtTiles + 1);
        // Each slot of the hand is drawn with the face of the tile the model holds there
        ExpectTableDrawn(false, viewer);
        EXPECT_FALSE(CanvasShown("HandOver"));

        ASSERT_NO_FATAL_FAILURE(Cheat("mahjong.finish_hand", "{}"));
        Draw();

        EXPECT_TRUE(CanvasShown("HandOver"));
    }

}  // namespace BECore::Mahjong::Tests

#endif  // BE_WITH_EDITOR
