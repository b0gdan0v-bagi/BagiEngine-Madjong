#include <Mahjong/Game/TileSet.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/MahjongGameControlFixture.h>
#include <tests/MahjongTableTestSupport.h>

/// The rule preset of a match started over the control API.
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        constexpr const char* kPresets[] = {"no-one-suit", "no-east-factor", "no-calling", "classic-flowers", "hong-kong", "classic"};
        constexpr const char* kNotAName[] = {R"("my-house")", R"("")", "1", "null", "true", R"(["classic"])", R"({"name":"classic"})"};

        StringView Viewed(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        /// A `set_state` of the sample position with @p options (an object).
        String DealRequest(StringView options = "{}") {
            return JsonWith(options, "/deal", FixedDealText(MakeFixedDeal(MakeSampleSpec())));
        }

        /// A `set_state` of a log of a match of @p preset that has just started.
        String LogRequest(const char* preset) {
            MatchLogEvent start;
            start.seed = 3;
            const RulePreset* found = FindRulePreset(preset);
            EXPECT_NE(found, nullptr) << preset;
            if (found != nullptr) {
                ApplyPreset(start.settings, *found);
            }
            const String line = EventText(start);
            const String quoted = WriteToText([&](JsonWriter& writer) { writer.Value(Viewed(line)); });
            return JsonWith("{}", "/log", Viewed(quoted));
        }

    }  // namespace

    class MahjongControlRulesTest : public MahjongGameControlTest {
    protected:
        /// The state names @p preset and the match is played under its values.
        void ExpectPlays(const char* preset) {
            const RulePreset* found = FindRulePreset(preset);
            ASSERT_NE(found, nullptr) << preset;
            const ControlReply state = State();
            const JsonView rules = Required(state.View(), "rules");
            EXPECT_EQ(Str(Required(rules, "name")), preset);
            EXPECT_EQ(Str(Required(rules, "hash")), RulesHashText(found->hash)) << preset;
            EXPECT_EQ(game->GetMatch().GetSettings().rules, found->rules) << preset;
            EXPECT_EQ(game->GetMatch().Hand().GetSettings().rules, found->rules) << preset;
        }

        /// The hand on the table has the 144-tile set exactly when @p flowers.
        void ExpectTileSet(bool flowers) {
            EXPECT_EQ(game->GetMatch().GetSettings().flowers, flowers);
            const HandModel& hand = game->GetMatch().Hand();
            size_t tiles = hand.GetWall().Remaining() + hand.Discards().size();
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& held = hand.GetHand(seat);
                tiles += held.concealed.size() + held.bonus.size();
                EXPECT_TRUE(held.melds.empty()) << "a count of a hand with no claim yet";
            }
            EXPECT_EQ(tiles, flowers ? kTileSetSizeWithBonus : kTileSetSize);
        }

        void Set(StringView request) {
            const auto set = SetStateText(*control, request);
            ASSERT_TRUE(set.has_value()) << set.error().message.c_str() << " for " << String(request).c_str();
        }
    };

    TEST_F(MahjongControlRulesTest, ResetStartsAMatchOfTheNamedPreset) {
        for (const char* preset : kPresets) {
            ASSERT_NO_FATAL_FAILURE(Reset(Format(R"({{"seed": 7, "rules": "{}"}})", preset)));
            ASSERT_NO_FATAL_FAILURE(ExpectPlays(preset));
        }
    }

    TEST_F(MahjongControlRulesTest, AResetOrASetStateWithAWrongPresetChangesNothing) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "rules": "no-calling"})"));
        const String state = String(State().Text());
        const uint64_t version = control->GetStateVersion();
        const MahjongSettings settings = game->GetSettings();
        const auto expectRefused = [&](const std::expected<void, ControlError>& result, const char* path, const char* value) {
            ASSERT_FALSE(result.has_value()) << path << " " << value;
            EXPECT_EQ(ErrorCodeOf(result.error()), "invalid_params") << path << " " << value;
            EXPECT_NE(result.error().message.find(path), String::npos) << result.error().message.c_str();
            EXPECT_EQ(control->GetStateVersion(), version) << path << " " << value;
            EXPECT_EQ(String(State().Text()), state) << path << " " << value;
            EXPECT_EQ(game->GetSettings().rules, settings.rules) << path << " " << value;
            EXPECT_EQ(game->GetSettings().rulesName, settings.rulesName) << path << " " << value;
        };
        for (const char* value : kNotAName) {
            expectRefused(ResetText(*control, Format(R"({{"hands": 8, "rules": {}}})", value)), "'rules'", value);
            expectRefused(SetStateText(*control, DealRequest(Viewed(Format(R"({{"settings": {{"rules": {}}}}})", value)))), "'settings.rules'", value);
        }
    }

    TEST_F(MahjongControlRulesTest, ThePresetIsKeptForTheMatchesThatFollow) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "rules": "no-calling"})"));
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-calling"));
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(R"({"settings": {"limit": 300}})")));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-calling"));
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"rules": "classic"})"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("classic"));
        EXPECT_TRUE(game->GetSettings().rulesName.Empty()) << "the classic is stored as no name";
    }

    // Every seat a person: no computer moves after the deal, so the tiles can be counted
    TEST_F(MahjongControlRulesTest, TheTileSetOfAPresetComesAndGoesWithIt) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP", "rules": "classic-flowers"})"));
        ExpectTileSet(true);
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        ExpectTileSet(true);
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"rules": "classic"})"));
        ExpectTileSet(false);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(R"({"settings": {"rules": "classic-flowers", "flowers": true}})")));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("classic-flowers"));
        ExpectTileSet(true);
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(R"({"settings": {"rules": "classic", "flowers": false}})")));
        ExpectTileSet(false);
    }

    TEST_F(MahjongControlRulesTest, FlowersTurnedOnByTheOptionStayAcrossPresetsWithoutThem) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP", "flowers": true})"));
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"rules": "no-calling"})"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-calling"));
        ExpectTileSet(true);
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"flowers": false})"));
        ExpectTileSet(false);
    }

    TEST_F(MahjongControlRulesTest, FlowersCannotBeTurnedOffUnderAPresetThatPlaysThem) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        const auto expectRefused = [&](const std::expected<void, ControlError>& result, const char* what, const String& state, uint64_t version) {
            ASSERT_FALSE(result.has_value()) << what;
            EXPECT_EQ(ErrorCodeOf(result.error()), "invalid_params") << what;
            for (const char* part : {"flowers", "classic-flowers"}) {
                EXPECT_NE(result.error().message.find(part), String::npos) << what << ": " << result.error().message.c_str();
            }
            EXPECT_EQ(control->GetStateVersion(), version) << what;
            EXPECT_EQ(String(State().Text()), state) << what;
        };
        // The preset given by the call itself, then the one the game keeps
        for (const char* preset : {"classic", "classic-flowers"}) {
            ASSERT_NO_FATAL_FAILURE(Reset(Format(R"({{"rules": "{}"}})", preset)));
            const String state = String(State().Text());
            const uint64_t version = control->GetStateVersion();
            const MahjongSettings settings = game->GetSettings();
            expectRefused(ResetText(*control, R"({"rules": "classic-flowers", "flowers": false})"), "reset", state, version);
            expectRefused(SetStateText(*control, DealRequest(R"({"settings": {"rules": "classic-flowers", "flowers": false}})")), "set_state", state, version);
            if (settings.rules.flowers) {
                expectRefused(ResetText(*control, R"({"flowers": false})"), "reset, kept preset", state, version);
                expectRefused(SetStateText(*control, DealRequest(R"({"settings": {"flowers": false}})")), "set_state, kept preset", state, version);
            }
            EXPECT_EQ(game->GetSettings().rules, settings.rules) << preset;
            EXPECT_EQ(game->GetSettings().flowers, settings.flowers) << preset;
        }
        // Leaving the preset in the same call is no contradiction
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"flowers": false, "rules": "classic"})"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("classic"));
    }

    TEST_F(MahjongControlRulesTest, TheStateOfAWonHandOfAFanPresetCarriesTheLinesFanAsDoublesAndThePointsOfTheTableAsTheScore) {
        // East draws the 5m that completes four chows and a plain pair: self-draw 1, concealed 1, common hand 1 and no flower 1.
        ASSERT_NO_FATAL_FAILURE(ResetWithEastAtSeat0("PCCC", R"(, "rules": "hong-kong")"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("hong-kong"));
        const MahjongSettings settings = game->GetMatch().GetSettings();
        FixedWallSpec spec = QuietSpec();
        spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m 2p 3p 4p 5m";
        spec.live = "5m 9m";
        HandModel won;
        ASSERT_TRUE(won.Begin(settings, MakeFixedWall(spec, settings.flowers, kSeat0), MakeSeatWinds(kSeat0), Wind::East).has_value());
        ASSERT_NO_FATAL_FAILURE(Lay(won));

        const String win = ActionText(HandAction::MakeDeclareWin());
        ASSERT_TRUE(IsListed(Actions().View(), win));
        EXPECT_EQ(Str(Required(Perform(win).View(), "phase")), "hand_over");

        const HandSettlement truth = SettleHand(game->GetMatch().Hand());
        const ScoreBreakdown& scored = truth.breakdowns[kSeat0];
        ASSERT_EQ(scored.doubles, 4) << "the position is worth 4 fan";
        ASSERT_EQ(scored.score, 16) << "and the table gives 16 points for 4 fan";

        const ControlReply stateReply = State();
        const JsonView state = stateReply.View();
        EXPECT_EQ(Str(Required(Required(state, "rules"), "name")), "hong-kong") << "the state names no unit: the preset's name tells which table counts fan";
        const JsonView seat = ItemAt(Required(Required(state, "result"), "seats"), static_cast<size_t>(kSeat0));
        const JsonView breakdown = Required(seat, "breakdown");
        EXPECT_EQ(IntMember(breakdown, "doubles"), scored.doubles);
        EXPECT_EQ(IntMember(breakdown, "points"), 0) << "no line of the preset is worth points";
        EXPECT_EQ(IntMember(breakdown, "score"), scored.score);
        const JsonView lines = Required(breakdown, "lines");
        ASSERT_EQ(lines.Size(), scored.lines.size());
        int fan = 0;
        for (size_t i = 0; i < lines.Size(); ++i) {
            const JsonView line = ItemAt(lines, i);
            EXPECT_EQ(IntMember(line, "doubles"), scored.lines[i].doubles) << i;
            EXPECT_EQ(IntMember(line, "points"), 0) << i;
            fan += static_cast<int>(IntMember(line, "doubles"));
        }
        EXPECT_EQ(fan, 4);
        EXPECT_EQ(ItemAt(Required(Required(state, "result"), "deltas"), static_cast<size_t>(kSeat0)).AsInt64().value_or(0), 3 * 16) << "each of the other three pays the table's points";
    }

    TEST_F(MahjongControlRulesTest, ADealTakesThePresetOfItsSettingsAndKeepsIt) {
        ASSERT_NO_FATAL_FAILURE(Set(DealRequest(R"({"settings": {"rules": "no-east-factor"}})")));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-east-factor"));
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-east-factor"));
    }

    TEST_F(MahjongControlRulesTest, ALogPlaysItsOwnRulesAndLeavesTheGamesChoice) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "rules": "no-one-suit"})"));
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest("no-calling")));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-calling"));
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("no-one-suit"));
    }

    TEST_F(MahjongControlRulesTest, ALogOfTheFlowersPresetBringsItsTileSetForItsMatchOnly) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7, "seats": "PPPP"})"));
        ASSERT_NO_FATAL_FAILURE(Set(LogRequest("classic-flowers")));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("classic-flowers"));
        ExpectTileSet(true);
        ASSERT_NO_FATAL_FAILURE(Reset("{}"));
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("classic"));
        ExpectTileSet(false);
    }

    TEST_F(MahjongControlRulesTest, ALogOfAnUnknownPresetIsRefusedByName) {
        ASSERT_NO_FATAL_FAILURE(Reset(R"({"seed": 7})"));
        const uint64_t version = control->GetStateVersion();
        String request = LogRequest("no-calling");
        const size_t name = request.find("no-calling");
        ASSERT_NE(name, String::npos);
        request.replace(name, StringView("no-calling").size(), "my-house");

        const auto set = SetStateText(*control, request);
        ASSERT_FALSE(set.has_value());
        EXPECT_EQ(ErrorCodeOf(set.error()), "invalid_params");
        EXPECT_NE(set.error().message.find("my-house"), String::npos) << set.error().message.c_str();
        EXPECT_EQ(control->GetStateVersion(), version);
        ASSERT_NO_FATAL_FAILURE(ExpectPlays("classic"));
    }

    class MahjongControlRulesSetupTest : public MahjongTableTestBase {};

    TEST_F(MahjongControlRulesSetupTest, StartOfSetupPlaysThePresetOfTheLastReset) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        const auto reset = ResetText(*_game->AsControllable(), R"({"rules": "no-calling"})");
        ASSERT_TRUE(reset.has_value()) << reset.error().message.c_str();
        _game->OpenSetup();
        Draw();
        const uint32_t starts = _game->GetSession().StartCount();
        EmitAction("MahjongStart");
        Draw();

        EXPECT_GT(_game->GetSession().StartCount(), starts);
        const RulePreset* preset = FindRulePreset("no-calling");
        ASSERT_NE(preset, nullptr);
        EXPECT_EQ(_game->GetMatch().GetSettings().rules, preset->rules);
        EXPECT_EQ(_game->GetMatch().GetSettings().rulesName, preset->name);
    }

}  // namespace BECore::Mahjong::Tests
