#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Mahjong/Online/OnlineMirror.h>
#include <Mahjong/Online/OnlineTable.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>

/// The rule preset of a room on the client's side: reading it from a view, the display copy, and hosting with it.
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::JsonWith;
        using BECore::Tests::JsonWithout;

        constexpr uint64_t kSeed = 31;
        constexpr const char* kPresets[] = {"classic", "no-one-suit", "no-east-factor", "no-calling", "classic-flowers"};

        StringView Viewed(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        std::expected<void, OnlineViewError> ReadTexts(const String& view, const String& actions, OnlineTable& out) {
            const ParsedDoc viewDoc(Viewed(view));
            const ParsedDoc actionsDoc(Viewed(actions));
            return ReadOnlineView(viewDoc, actionsDoc, out);
        }

        MahjongSeatedGame RoomOf(const char* preset) {
            return StartedGame(kSeed, Viewed(Format(R"({{"hands":8,"level":1,"rules":"{}"}})", preset)));
        }

    }  // namespace

    TEST(MahjongOnlineRulesTest, TheTableAndTheDisplayCopyHoldThePresetOfTheView) {
        for (const char* name : kPresets) {
            const RulePreset* preset = FindRulePreset(name);
            ASSERT_NE(preset, nullptr) << name;
            const MahjongSeatedGame game = RoomOf(name);
            OnlineTable table;
            ASSERT_TRUE(ReadTexts(ViewTextOf(game, 0), ActionsTextOf(game, 0), table).has_value()) << name;
            EXPECT_EQ(table.rules, preset) << name;

            const DisplayState state = MakeDisplayState(table, OnlineLobby{});
            for (const MahjongSettings* settings : {&state.settings, &state.hand.settings}) {
                EXPECT_EQ(settings->rules, preset->rules) << name;
                EXPECT_EQ(settings->flowers, preset->rules.flowers) << name;
                EXPECT_EQ(settings->rulesName, game.GetMatch().GetSettings().rulesName) << name;
                EXPECT_EQ(settings->handsPerMatch, kShortMatchHands) << name;
            }
        }
    }

    TEST(MahjongOnlineRulesTest, AnUnknownPresetOrAnotherHashIsARulesErrorAndKeepsTheLastTable) {
        const MahjongSeatedGame game = RoomOf("no-calling");
        const String good = ViewTextOf(game, 0);
        const String actions = ActionsTextOf(game, 0);
        const Pair<const char*, const char*> changes[] = {{"name", R"("my-house")"}, {"name", R"("")"}, {"hash", R"("0000000000000000")"}, {"hash", R"("")"}};
        for (const auto& [key, value] : changes) {
            OnlineTable table;
            ASSERT_TRUE(ReadTexts(good, actions, table).has_value());
            const std::expected<void, OnlineViewError> read = ReadTexts(JsonWith(Viewed(good), Viewed(Format("/rules/{}", key)), value), actions, table);
            ASSERT_FALSE(read.has_value()) << key << " " << value;
            EXPECT_EQ(read.error().kind, OnlineViewErrorKind::Rules) << key << " " << value;
            EXPECT_EQ(read.error().text.find(Format("rules.{}:", key)), 0u) << read.error().text.c_str();
            EXPECT_EQ(table.rules, FindRulePreset("no-calling"));
        }
    }

    TEST(MahjongOnlineRulesTest, AnUnknownPresetIsReportedByItsNameEvenWithoutAHash) {
        const MahjongSeatedGame game = RoomOf("classic");
        const String good = ViewTextOf(game, 0);
        const String view = JsonWithout(JsonWith(Viewed(good), "/rules/name", R"("my-house")"), "/rules/hash");
        OnlineTable table;
        const std::expected<void, OnlineViewError> read = ReadTexts(view, ActionsTextOf(game, 0), table);
        ASSERT_FALSE(read.has_value());
        EXPECT_EQ(read.error().kind, OnlineViewErrorKind::Rules);
        EXPECT_EQ(read.error().text.find("rules.name:"), 0u) << read.error().text.c_str();
    }

    TEST(MahjongOnlineRulesTest, AViewWithoutItsRulesIsABrokenOne) {
        const MahjongSeatedGame game = RoomOf("classic");
        const String good = ViewTextOf(game, 0);
        const String actions = ActionsTextOf(game, 0);
        const String broken[] = {JsonWithout(Viewed(good), "/rules"),       JsonWithout(Viewed(good), "/rules/name"),         JsonWithout(Viewed(good), "/rules/hash"),
                                 JsonWith(Viewed(good), "/rules", "null"),  JsonWith(Viewed(good), "/rules", R"("classic")"), JsonWith(Viewed(good), "/rules/name", "1"),
                                 JsonWith(Viewed(good), "/rules/hash", "1")};
        for (const String& view : broken) {
            OnlineTable table;
            const std::expected<void, OnlineViewError> read = ReadTexts(view, actions, table);
            ASSERT_FALSE(read.has_value()) << view.c_str();
            EXPECT_EQ(read.error().kind, OnlineViewErrorKind::Malformed) << view.c_str();
            EXPECT_EQ(read.error().text.find("rules"), 0u) << read.error().text.c_str();
        }
    }

    class MahjongOnlineHostRulesTest : public MahjongOnlineTableTestBase {};

    TEST_F(MahjongOnlineHostRulesTest, ARoomHostedFromTheScreensPlaysThePresetOfTheHostsGame) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const RulePreset* preset = FindRulePreset("no-east-factor");
        ASSERT_NE(preset, nullptr);
        MahjongSettings settings = _game->GetSettings();
        ApplyPreset(settings, *preset);
        _game->SetSettings(settings);
        _game->OpenSetup();
        Draw();
        ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
        Draw();
        EmitAction("MahjongOnlineHost");
        Draw();
        ASSERT_TRUE(ClickElement("Online", "OnlineCreate"));
        OnlineClient& client = _game->GetOnline();
        ASSERT_TRUE(PumpUntil([&] { return client.Stage() == OnlineStage::Lobby && client.Lobby().canStart; }));
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }));

        ASSERT_NE(_world.Game(), nullptr);
        EXPECT_EQ(_world.Game()->GetMatch().GetSettings().rules, preset->rules);
        EXPECT_EQ(_game->GetMatch().GetSettings().rules, preset->rules);
        EXPECT_EQ(_game->GetMatch().GetSettings().rulesName, preset->name);
        EXPECT_EQ(_game->GetMatch().Hand().GetSettings().rules, preset->rules);
    }

}  // namespace BECore::Mahjong::Tests
