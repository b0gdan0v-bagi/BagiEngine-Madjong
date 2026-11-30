#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Common/LogRecorder.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/GameFileEnvironments.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>
#include <tests/ShippedThemes.h>
#include <tests/StringsTestSupport.h>

/// The preset a match was played with, in its log and its save.
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr uint32_t kSeed = 11;
        constexpr const char* kUnknownName = "my-house";
        constexpr const char* kClassicMember = R"("rules":{"hash":"c54865f1b66b5faf","name":"classic"})";

        MahjongSettings SettingsOf(const char* preset) {
            MahjongSettings settings;
            settings.handsPerMatch = kRoundsPerMatch;
            const RulePreset* found = FindRulePreset(preset);
            EXPECT_NE(found, nullptr) << preset;
            if (found != nullptr) {
                ApplyPreset(settings, *found);
            }
            return settings;
        }

        /// The `start` line of a match of those settings.
        String StartLine(const MahjongSettings& settings) {
            MatchLogEvent start;
            start.settings = settings;
            return EventText(start);
        }

        StringView View(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        void ExpectRefused(const String& line, std::initializer_list<const char*> parts) {
            const auto parsed = ParseMatchLog(View(line));
            ASSERT_FALSE(parsed.has_value()) << line.c_str();
            for (const char* part : parts) {
                EXPECT_NE(parsed.error().find(part), String::npos) << "'" << part << "' in: " << parsed.error().c_str();
            }
        }

        /// The settings read back from a line that has to read.
        MahjongSettings SettingsRead(const String& line) {
            const auto parsed = ParseMatchLog(View(line));
            if (!parsed.has_value() || parsed->empty()) {
                ADD_FAILURE() << line.c_str() << ": " << (parsed ? "no event" : parsed.error().c_str());
                return MahjongSettings();
            }
            return parsed->front().settings;
        }

        class RulePresetMatchTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }
        };

        class RulePresetSaveTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                EngineEnvironment::EnsureCoreServices();
            }

            void SetUp() override {
                EXPECT_TRUE(LoadShippedStrings(CoreManager::GetUIStrings()).empty());
                EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
                folder = TestTempDirectory("BagiMahjongRulePresetSaveTest");
                RemoveDirectory(folder);
                SetMatchSaveDirectory(folder);
            }

            void TearDown() override {
                SetMatchSaveDirectory(Path());
                RemoveDirectory(folder);
                CoreManager::GetUIStrings().Clear();
                CoreManager::GetUIThemes().Clear();
            }

            Path folder;
        };

    }  // namespace

    TEST_F(RulePresetMatchTest, AWholeMatchOfEachShippedPresetReplaysFromItsLines) {
        ASSERT_FALSE(ShippedRulePresets().empty());
        for (const RulePreset& preset : ShippedRulePresets()) {
            const MahjongSettings settings = SettingsOf(preset.name.CStr());
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            ASSERT_TRUE(session.StartMatch(settings, kSeed, SeatSetup{SeatKind::Computer, SeatKind::Computer, SeatKind::Computer, SeatKind::Computer}).has_value()) << preset.name.CStr();
            ASSERT_TRUE(PlayOutMatch(session)) << preset.name.CStr();

            String text;
            for (const MatchLogEvent& event : log.Events()) {
                AppendEventLine(text, event);
            }
            const auto parsed = ParseMatchLog(View(text));
            ASSERT_TRUE(parsed.has_value()) << preset.name.CStr() << ": " << parsed.error().c_str();
            ASSERT_FALSE(parsed->empty());
            const MahjongSettings& read = parsed->front().settings;
            EXPECT_TRUE(read.rules == preset.rules) << preset.name.CStr();
            EXPECT_EQ(read.flowers, preset.rules.flowers) << preset.name.CStr();

            // Right after a deal every tile of the set is in the wall or at a seat
            Match dealt;
            ASSERT_TRUE(dealt.Start(read, kSeed).has_value()) << preset.name.CStr();
            size_t tiles = dealt.Hand().GetWall().Remaining();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                tiles += dealt.Hand().GetHand(seat).concealed.size() + dealt.Hand().GetHand(seat).bonus.size();
            }
            EXPECT_EQ(tiles, preset.rules.flowers ? kTileSetSizeWithBonus : kTileSetSize) << preset.name.CStr();
            const bool bonusDealt = eastl::any_of(parsed->begin(), parsed->end(), [](const MatchLogEvent& event) {
                return eastl::any_of(event.bonus.begin(), event.bonus.end(), [](const Vector<Tile>& laid) { return !laid.empty(); });
            });
            EXPECT_EQ(bonusDealt, preset.rules.flowers) << preset.name.CStr();
            EXPECT_EQ(RulesNameOf(read), preset.name.ToStringView());
            EXPECT_EQ(read.rulesName, settings.rulesName) << preset.name.CStr();

            Match replayed;
            MatchLog echo;
            const ReplayStatus status = ReplayMatchLog(*parsed, replayed, &echo);
            ASSERT_TRUE(status.has_value()) << preset.name.CStr() << " stops at event " << status.error().index;
            EXPECT_TRUE(echo.Events() == log.Events()) << preset.name.CStr();
            EXPECT_EQ(replayed.Scores(), match.Scores()) << preset.name.CStr();
        }
    }

    TEST_F(RulePresetMatchTest, TheClassicIsNamedInItsLineAndStoredAsNoName) {
        const MahjongSettings settings = SettingsOf("classic");
        EXPECT_TRUE(settings.rulesName.Empty());
        const String line = StartLine(settings);
        EXPECT_NE(line.find(kClassicMember), String::npos) << line.c_str();
        EXPECT_EQ(line, StartLine(SettingsOf("classic")));
        const MahjongSettings read = SettingsRead(line);
        EXPECT_TRUE(read.rulesName.Empty());
        EXPECT_TRUE(read.rules == RuleSet{});
    }

    TEST_F(RulePresetMatchTest, AnUnknownPresetIsRefusedWithTheLineAndTheName) {
        const String line = JsonWith(View(StartLine(SettingsOf("no-calling"))), "/settings/rules/name", Format("\"{}\"", kUnknownName));
        ExpectRefused(line, {"line 1", "settings: rules.name", kUnknownName});
    }

    TEST_F(RulePresetMatchTest, AnotherHashIsRefusedWithThePresetAndBothHashes) {
        const String line = JsonWith(View(StartLine(SettingsOf("no-calling"))), "/settings/rules/hash", "\"0123456789abcdef\"");
        ExpectRefused(line, {"line 1", "settings: rules.hash", "no-calling", "43d44c2b963a62c8", "0123456789abcdef"});
    }

    TEST_F(RulePresetMatchTest, RulesThatAreNotThoseOfTheirNameAreRefusedOnReading) {
        MahjongSettings variant = SettingsOf("no-calling");
        variant.rules.points.bonus += 1;
        ExpectRefused(StartLine(variant), {"settings: rules.hash", "no-calling"});
        MahjongSettings classic;
        classic.rules.eastPaymentFactor = 1;
        ExpectRefused(StartLine(classic), {"settings: rules.hash", "classic"});
    }

    TEST_F(RulePresetMatchTest, AMalformedRulesMemberIsRefusedAndNamed) {
        const String line = StartLine(MahjongSettings{});
        ExpectRefused(JsonWith(View(line), "/settings/rules", "\"classic\""), {"settings: rules: has to be an object"});
        ExpectRefused(JsonWithout(View(line), "/settings/rules/name"), {"settings: rules.name"});
        ExpectRefused(JsonWithout(View(line), "/settings/rules/hash"), {"settings: rules.hash"});
        ExpectRefused(JsonWith(View(line), "/settings/rules/hash", "5"), {"settings: rules.hash"});
    }

    TEST_F(RulePresetMatchTest, ALogThatTurnsOffTheTileSetOfItsPresetIsRefused) {
        const String line = JsonWith(View(StartLine(SettingsOf("classic-flowers"))), "/settings/flowers", "false");
        ExpectRefused(line, {"line 1", "settings: flowers", "classic-flowers"});
        // Rules without bonus tiles may be played with them
        const MahjongSettings apart = SettingsRead(JsonWith(View(StartLine(SettingsOf("no-calling"))), "/settings/flowers", "true"));
        EXPECT_TRUE(apart.flowers);
        EXPECT_FALSE(apart.rules.flowers);
    }

    TEST_F(RulePresetMatchTest, AStartWithNoRulesOrOfAnOlderVersionIsTheClassic) {
        const String variant = StartLine(SettingsOf("no-east-factor"));
        const MahjongSettings without = SettingsRead(JsonWithout(View(variant), "/settings/rules"));
        EXPECT_TRUE(without.rulesName.Empty());
        EXPECT_TRUE(without.rules == RuleSet{});

        const String older = JsonWith(View(variant), "/version", Format("{}", kMatchLogRulesVersion - 1));
        for (const String& line : {older, JsonWith(View(older), "/settings/rules", "\"garbage\"")}) {
            const MahjongSettings read = SettingsRead(line);
            EXPECT_TRUE(read.rulesName.Empty()) << line.c_str();
            EXPECT_TRUE(read.rules == RuleSet{}) << line.c_str();
        }
    }

    TEST_F(RulePresetSaveTest, ASavedMatchOfAVariantResumesWithItsRules) {
        const MahjongSettings settings = SettingsOf("no-calling");
        IntrusivePtr<MahjongGame> game = New<MahjongGame>();
        game->SetSettings(settings);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = New<MahjongGame>();
        second->Start();
        ASSERT_TRUE(second->CanContinue());
        const MahjongSettings& resumed = second->GetMatch().GetSettings();
        EXPECT_TRUE(resumed.rules == settings.rules);
        EXPECT_EQ(RulesNameOf(resumed), "no-calling");
        // The preset is no saved choice of Setup: the next match of this run of the game is the classic
        EXPECT_TRUE(second->GetSettings().rulesName.Empty());
    }

    TEST_F(RulePresetSaveTest, ASavedMatchWithFlowersResumesWithThemAndTheGameKeepsItsOwnTiles) {
        const MahjongSettings settings = SettingsOf("classic-flowers");
        IntrusivePtr<MahjongGame> game = New<MahjongGame>();
        game->SetSettings(settings);
        ASSERT_TRUE(game->StartMatch(kSeed).has_value());
        const size_t wall = game->GetMatch().Hand().GetWall().Remaining();
        game->FlushSave();

        IntrusivePtr<MahjongGame> second = New<MahjongGame>();
        second->Start();
        ASSERT_TRUE(second->CanContinue());
        const MahjongSettings& resumed = second->GetMatch().GetSettings();
        EXPECT_TRUE(resumed.rules == settings.rules);
        EXPECT_TRUE(resumed.flowers);
        EXPECT_EQ(RulesNameOf(resumed), "classic-flowers");
        EXPECT_EQ(second->GetMatch().Hand().GetWall().Remaining(), wall);
        EXPECT_TRUE(second->GetSettings().rulesName.Empty());
        EXPECT_FALSE(second->GetSettings().flowers);
    }

    TEST_F(RulePresetSaveTest, ASaveOfAnUnknownPresetIsOneWarningAndIsNotOffered) {
        MatchLogEvent start;
        start.seed = kSeed;
        start.settings = SettingsOf("no-calling");
        MahjongMatchSave state;
        state.log = JsonWith(View(StartLine(start.settings)), "/settings/rules/name", Format("\"{}\"", kUnknownName));
        state.log += "\n";
        SaveGameService service(CoreManager::GetFileSystem());
        ASSERT_TRUE(service.Initialize(folder));
        ASSERT_TRUE(service.Save(kMatchSlot, kMahjongSaveSchema, state).has_value());

        LogRecorder recorder;
        IntrusivePtr<MahjongGame> game = New<MahjongGame>();
        game->Start();
        LogEvent::Flush();
        EXPECT_FALSE(game->CanContinue());
        EXPECT_EQ(recorder.Count(LogLevel::Warning, {"saved match"}), 1u);
        EXPECT_EQ(recorder.Count(LogLevel::Warning, {"saved match", kUnknownName}), 1u);
    }

}  // namespace BECore::Mahjong::Tests
