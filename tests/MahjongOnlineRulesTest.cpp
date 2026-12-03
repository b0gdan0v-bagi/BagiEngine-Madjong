#include <Common/JsonDoc.h>
#include <Common/JsonEdit.h>
#include <Mahjong/Online/OnlineMirror.h>
#include <Mahjong/Online/OnlineTable.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/MahjongButtonSupport.h>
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

    class MahjongOnlineHostRulesTest : public MahjongOnlineTableTestBase {
    protected:
        /// `Setup` over a match whose settings have @p preset, then the online panel opened by its button.
        void OpenPanelOverRules(const char* preset) {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            const RulePreset* found = FindRulePreset(preset);
            ASSERT_NE(found, nullptr) << preset;
            MahjongSettings settings = _game->GetSettings();
            ApplyPreset(settings, *found);
            _game->SetSettings(settings);
            _game->OpenSetup();
            Draw();
            ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
            Draw();
        }

        /// Whether @p element of the panel reads @p english, and @p russian in Russian; the game is left in English.
        void ExpectWords(const char* element, const char* english, const char* russian) {
            Frame();
            EXPECT_EQ(DisplayText(Element("Online", element)), english) << element;
            ASSERT_TRUE(_game->SetLanguage("ru"_intern));
            Frame();
            EXPECT_EQ(DisplayText(Element("Online", element)), russian) << element;
            ASSERT_TRUE(_game->SetLanguage("en"_intern));
            Frame();
        }
    };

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

    TEST_F(MahjongOnlineHostRulesTest, APickInTheHostFormIsTheRoomsAndLeavesTheLocalChoiceAlone) {
        ASSERT_NO_FATAL_FAILURE(OpenPanelOverRules("no-east-factor"));
        const String chosen(_game->GetChosenRules());
        EmitAction("MahjongOnlineHost");
        Draw();
        EXPECT_EQ(Var("onlineRules"), "no-east-factor");
        EXPECT_EQ(Var("onlineRulesLine"), "East pays and gets as the others");
        EmitAction("MahjongOnlineRules", "no-calling");
        Draw();
        EXPECT_EQ(Var("onlineRules"), "no-calling");
        ExpectWords("OnlineRulesLine", "A win needs no declared ready hand", "Выигрыш без объявленной заявки");

        ASSERT_TRUE(ClickElement("Online", "OnlineCreate"));
        OnlineClient& client = _game->GetOnline();
        ASSERT_TRUE(PumpUntil([&] { return client.Stage() == OnlineStage::Lobby && client.Lobby().canStart; }));
        ExpectWords("OnlineHostLine", "Rules: No calling. Turn: 60 s. Hints and the coach are not allowed in this room", "Правила: Без заявки. Ход: 60 с. В комнате советы и тренер запрещены");
        ASSERT_TRUE(client.Start());
        ASSERT_TRUE(PumpUntil([&] { return _game->IsOnlineTable(); }));

        const RulePreset* picked = FindRulePreset("no-calling");
        ASSERT_NE(picked, nullptr);
        ASSERT_NE(_world.Game(), nullptr);
        EXPECT_EQ(_world.Game()->GetMatch().GetSettings().rules, picked->rules);
        EXPECT_EQ(_game->GetMatch().GetSettings().rulesName, picked->name);
        EXPECT_EQ(_game->GetSettings().rulesName, "no-east-factor"_intern) << "the settings of this machine's game stay";
        EXPECT_EQ(_game->GetChosenRules(), StringView(chosen));
    }

    TEST_F(MahjongOnlineHostRulesTest, AGuestReadsTheRulesOnTheRoomsRowAndInTheLobbyAlsoAsTheHostHeBecomes) {
        ASSERT_NO_FATAL_FAILURE(OpenPanelOverRules("classic"));
        _others.push_back(MakeUnique<HubPlayer>(_world));
        HubPlayer& host = *_others.back();
        ASSERT_TRUE(host.Client().Host(kUrl, "Hanna", OnlineRoomOptions{kShortMatchHands, kMinLevel, false, true, "no-calling"_intern}));
        ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }));

        EmitAction("MahjongOnlineRooms");
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }));
        ExpectWords("OnlineRoomRow0", "Hanna: 3 free, No calling, 8 hands, level 1", "Hanna: своб. 3, Без заявки, 8 раздач, ур. 1");
        ASSERT_TRUE(ClickElement("Online", "OnlineRoomRow0"));
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby && !_game->GetOnline().Lobby().room.empty(); }));
        ExpectWords("OnlineWaiting", "Rules: No calling. Waiting for the host. Hints and the coach are off", "Правила: Без заявки. Ждём хозяина комнаты. Советы и тренер запрещены");

        // The role passes to the guest: he made no room, so what he reads is what the lobby says
        ASSERT_TRUE(host.Client().Leave());
        ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().IsHost(); }));
        ASSERT_EQ(_game->GetOnline().HostedOptions(), nullptr);
        ExpectWords("OnlineHostLine", "Rules: No calling. Hints and the coach are not allowed in this room", "Правила: Без заявки. В комнате советы и тренер запрещены");
    }

}  // namespace BECore::Mahjong::Tests
