#include <BECore/Bindings/BindingsComponent.h>
#include <BECore/Config/ConfigManager.h>
#include <BECore/FileSystem/FileSystem.h>
#include <BECore/FileSystem/MountPoints.h>
#include <Common/LogRecorder.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Events/ConfigEvents.h>
#include <Mahjong/Table/TableLayout.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/ShippedBindings.h>
#include <tests/ShippedTableLayout.h>

/**
 * What reaches the screen from a config that changes while the game runs. The test environment mounts no game `config/`, so each case
 * gives the components a manager of its own over a temp `config` folder that holds copies of the shipped files.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kMovedHandX = 0.4f;
        /// The conditions of the machine `moveLine`, which come first in the file: two into `shown` and two out of it
        constexpr size_t kMoveLineTransitions = 4;
        /// No zone of the table solves to a tile this wide, so a file that asks for it fails the check
        constexpr int kImpossibleTileW = 500;
        const PoolString kTableLayout = "TableLayout"_intern;
        const PoolString kBindings = "MahjongBindings"_intern;

        class MahjongConfigReloadTest : public MahjongTableTestBase {
        protected:
            bool OnBoard() const override {
                return false;
            }

            void SetUp() override {
                ASSERT_NO_FATAL_FAILURE(MahjongTableTestBase::SetUp());
                BECore::Tests::WriteFile(LayoutFile(), BECore::Tests::ReadFile(ShippedTableLayoutFile()));
                BECore::Tests::WriteFile(BindingsFile(), BECore::Tests::ReadFile(ShippedBindingsFile()));
                ASSERT_TRUE(_fileSystem.Mount(MountPoints::config, Path(_folder.PathOf("config"))));
                _configs.Initialize();
                _table->UseConfigManager(&_configs);
                ASSERT_NE(Bindings(), nullptr);
                Bindings()->UseConfigs(_configs);
            }

            Path LayoutFile() const {
                return Path(_folder.PathOf("config/TableLayout.xml"));
            }

            Path BindingsFile() const {
                return Path(_folder.PathOf("config/MahjongBindings.xml"));
            }

            /// Writes the shipped bindings with `to` in the place of the first @p count occurrences of `from`; the manager is not told.
            void WriteBindingsWith(StringView from, StringView to, size_t count) {
                String text = BECore::Tests::ReadFile(ShippedBindingsFile());
                size_t at = 0;
                for (size_t i = 0; i < count; ++i) {
                    at = text.find(from.data(), at, from.size());
                    ASSERT_NE(at, String::npos) << "occurrence " << i;
                    text.replace(at, from.size(), to.data(), to.size());
                    at += to.size();
                }
                BECore::Tests::WriteFile(BindingsFile(), text);
            }

            /// A table of computers drawn after one move, so that the move line has a text.
            void StartWithAMove() {
                ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
                ASSERT_TRUE(_game->GetSession().StepComputer().has_value());
                Draw();
                ASSERT_TRUE(OnScreen("Hud", "MoveLine"));
            }

            /// The hand row of the seat at the top of the table, as the last draw laid it out.
            Rect TopHand() const {
                const TableLayout& layout = _table->GetLayout();
                return BoundsOf(layout, SlotRole::HandTile, SeatAtPosition(layout.viewer, 2));
            }

            /// The zone of that hand in the landscape shape, in the `TableLayout` element `root`.
            static pugi::xml_node TopHandZone(const pugi::xml_node& root) {
                return root.find_child_by_attribute("Shape", "name", "Landscape").find_child_by_attribute("Seat", "position", "2").child("Hand");
            }

            /// Writes the shipped file with `value` in the attribute `name` of the top hand's zone; the manager is not told.
            void WriteLayoutWith(const char* name, float value) {
                pugi::xml_document document;
                ASSERT_TRUE(LoadShippedTableLayoutDocument(document));
                ASSERT_TRUE(TopHandZone(document.document_element()).attribute(name).set_value(value));
                ASSERT_TRUE(document.save_file(LayoutFile().CStr()));
            }

            BECore::Tests::TestTempFolder _folder{"mahjong_config_reload"};
            FileSystem _fileSystem;
            ConfigManager _configs{_fileSystem};
        };

        TEST_F(MahjongConfigReloadTest, ASpecSetWhileTheTableIsDrawnShowsAtTheNextDrawAndBackAgain) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            Draw();
            const Rect shipped = TopHand();
            ASSERT_GT(shipped.w, 0.0f);

            TableLayoutSpec changed = ShippedTableLayoutSpec();
            changed.Shape(TableShape::Landscape).seats[2].hand.rect.x = kMovedHandX;
            _table->UseLayoutSpec(changed);
            Draw();
            const Rect moved = TopHand();
            EXPECT_GT(moved.x, shipped.x + 1.0f);
            EXPECT_FLOAT_EQ(moved.w, shipped.w);

            _table->UseLayoutSpec(ShippedTableLayoutSpec());
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, shipped.x);
        }

        TEST_F(MahjongConfigReloadTest, AZoneChangedInTheFileMovesTheHandAtTheDrawAfterTheReload) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            Draw();
            const Rect shipped = TopHand();

            ASSERT_NO_FATAL_FAILURE(WriteLayoutWith("x", kMovedHandX));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            EXPECT_GT(TopHand().x, shipped.x + 1.0f);
        }

        TEST_F(MahjongConfigReloadTest, AnEditOfTheCachedDocumentShowsOnlyOnceItIsAnnounced) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            Draw();
            const Rect shipped = TopHand();

            ASSERT_TRUE(TopHandZone(_configs.GetConfig(kTableLayout).GetPugiNode()).attribute("x").set_value(kMovedHandX));
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, shipped.x) << "a draw reads no config";
            _configs.NotifyConfigChanged(kTableLayout);
            Draw();
            EXPECT_GT(TopHand().x, shipped.x + 1.0f);
        }

        TEST_F(MahjongConfigReloadTest, ASpecThatFailsTheCheckIsLoggedAndTheLastGoodLayoutStaysUntilAGoodOne) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            Draw();
            const Rect shipped = TopHand();
            ASSERT_NO_FATAL_FAILURE(WriteLayoutWith("x", kMovedHandX));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            const Rect good = TopHand();
            ASSERT_GT(good.x, shipped.x + 1.0f);

            ASSERT_NO_FATAL_FAILURE(WriteLayoutWith("minTileW", kImpossibleTileW));
            BECore::Tests::LogRecorder recorder;
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout)) << "the file parses";
            LogEvent::Flush();
            EXPECT_GT(recorder.Count(LogLevel::Error, {"MahjongTableComponent", "refused"}), 0u);
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, good.x);

            BECore::Tests::WriteFile(LayoutFile(), BECore::Tests::ReadFile(ShippedTableLayoutFile()));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, shipped.x);
        }

        TEST_F(MahjongConfigReloadTest, ATableWithNoSpecHasNoSlotsUntilAGoodFileAndKeepsItAfterARefusedOne) {
            _table->UseLayoutSpec(std::nullopt);
            BECore::Tests::LogRecorder recorder;
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            ASSERT_NO_FATAL_FAILURE(WriteLayoutWith("minTileW", kImpossibleTileW));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            Draw();
            LogEvent::Flush();
            EXPECT_TRUE(_table->GetLayout().slots.empty());
            EXPECT_EQ(recorder.Count(LogLevel::Error, {"MahjongTableComponent", "no table layout spec"}), 1u);

            BECore::Tests::WriteFile(LayoutFile(), BECore::Tests::ReadFile(ShippedTableLayoutFile()));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            const Rect good = TopHand();
            ASSERT_GT(good.w, 0.0f);

            ASSERT_NO_FATAL_FAILURE(WriteLayoutWith("minTileW", kImpossibleTileW));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, good.x);
            EXPECT_FLOAT_EQ(TopHand().w, good.w);
        }

        TEST_F(MahjongConfigReloadTest, AFileThatDoesNotParseChangesNothing) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            ASSERT_NO_FATAL_FAILURE(WriteLayoutWith("x", kMovedHandX));
            ASSERT_TRUE(_configs.ReloadConfig(kTableLayout));
            Draw();
            const Rect good = TopHand();

            BECore::Tests::WriteFile(LayoutFile(), "<TableLayout><Shape");
            EXPECT_FALSE(_configs.ReloadConfig(kTableLayout));
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, good.x);
        }

        TEST_F(MahjongConfigReloadTest, AChangeOfAnotherConfigReadsNoTableLayout) {
            ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
            Draw();
            const Rect shipped = TopHand();

            ASSERT_TRUE(TopHandZone(_configs.GetConfig(kTableLayout).GetPugiNode()).attribute("x").set_value(kMovedHandX));
            ConfigEvents::ConfigChangedEvent::Emit("SomeOtherConfig"_intern);
            Draw();
            EXPECT_FLOAT_EQ(TopHand().x, shipped.x);
        }

        TEST_F(MahjongConfigReloadTest, AChangedBindingsFileChangesWhenTheMoveLineShowsAtTheNextUpdate) {
            ASSERT_NO_FATAL_FAILURE(StartWithAMove());

            // The line now waits for the end of a match: the running machine, which shows it, leaves that state by its polled transition
            ASSERT_NO_FATAL_FAILURE(WriteBindingsWith("hudFacts.hasLastMove", "hudFacts.matchOver", kMoveLineTransitions));
            ASSERT_TRUE(_configs.ReloadConfig(kBindings));
            Draw();
            EXPECT_TRUE(OnScreen("Hud", "MoveLine")) << "a draw reads no bindings";
            UpdateScene();
            Draw();
            EXPECT_FALSE(OnScreen("Hud", "MoveLine"));

            BECore::Tests::WriteFile(BindingsFile(), BECore::Tests::ReadFile(ShippedBindingsFile()));
            ASSERT_TRUE(_configs.ReloadConfig(kBindings));
            UpdateScene();
            Draw();
            EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
        }

        TEST_F(MahjongConfigReloadTest, ABindingsFileWithABadPathIsLoggedOnceAndTheRunningMachinesGoOn) {
            ASSERT_NO_FATAL_FAILURE(StartWithAMove());

            ASSERT_NO_FATAL_FAILURE(WriteBindingsWith("hudFacts.hasLastMove", "hudFacts.lastMov", 1));
            LogEvent::Flush();  // a line another test logged is not this recorder's
            BECore::Tests::LogRecorder recorder;
            ASSERT_TRUE(_configs.ReloadConfig(kBindings)) << "the file parses";
            UpdateScene();
            UpdateScene();
            LogEvent::Flush();
            EXPECT_EQ(recorder.Count(LogLevel::Error, {"MahjongBindings", "hudFacts.lastMov"}), 1u);

            Draw();
            EXPECT_TRUE(OnScreen("Hud", "MoveLine"));
            _game->GetSession().RunComputers();
            Draw();
            EXPECT_FALSE(OnScreen("Hud", "MoveLine")) << "the machines in use still follow the facts: the hand is over";
        }

        TEST_F(MahjongConfigReloadTest, AChangeOfAnotherConfigReadsNoBindings) {
            ASSERT_NO_FATAL_FAILURE(StartWithAMove());
            const BindingRunner* running = Bindings()->GetRunner();

            ConfigEvents::ConfigChangedEvent::Emit("SomeOtherConfig"_intern);
            UpdateScene();
            EXPECT_EQ(Bindings()->GetRunner(), running);
            _configs.NotifyConfigChanged(kBindings);
            UpdateScene();
            EXPECT_NE(Bindings()->GetRunner(), running) << "a read of the bindings makes a runner of its own";
        }

    }  // namespace

}  // namespace BECore::Mahjong::Tests
