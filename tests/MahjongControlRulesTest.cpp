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

        constexpr const char* kPresets[] = {"no-one-suit", "no-east-factor", "no-calling", "classic"};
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
