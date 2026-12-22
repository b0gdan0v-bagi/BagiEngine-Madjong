#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/MatchLogJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>

/// The switches and numbers of a rule set that the riichi preset brings: what each does to the hash, the settings and the readers.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kOwnLimit = 8000;
        constexpr int kOtherOwnLimit = 9000;
        constexpr int kSetLimit = 300;

        RulePreset Parsed(const String& text) {
            const auto parsed = ParseRulePreset(text, ShippedRulePresets());
            if (!parsed) {
                ADD_FAILURE() << parsed.error().c_str();
                return {};
            }
            return *parsed;
        }

        RulePreset WithLimit(const char* name, int limit) {
            return Parsed(Format(R"(<rules name="{}" limit="{}"/>)", name, limit));
        }

        const RulePreset& Classic() {
            return *FindRulePreset(kClassicRulesName);
        }

    }  // namespace

    TEST(RiichiSwitchTest, TheLimitOfAPresetIsInTheHashOnlyWhenItBringsOne) {
        RuleSet rules;
        rules.limit = kOwnLimit;
        const uint64_t own = RulesHash(rules);
        EXPECT_NE(own, Classic().hash);
        rules.limit = kOtherOwnLimit;
        EXPECT_NE(RulesHash(rules), own);
        rules.limit = 0;
        EXPECT_EQ(RulesHash(rules), Classic().hash);
    }

    TEST(RiichiSwitchTest, ALimitOutsideItsBoundsIsNotPlayable) {
        RuleSet rules;
        rules.limit = kMaxLimit;
        EXPECT_TRUE(IsPlayable(rules));
        for (const int wrong : {-1, kMaxLimit + 1}) {
            rules.limit = wrong;
            EXPECT_FALSE(IsPlayable(rules)) << wrong;
            const auto parsed = ParseRulePreset(Format(R"(<rules name="x" limit="{}"/>)", wrong), ShippedRulePresets());
            ASSERT_FALSE(parsed.has_value()) << wrong;
            EXPECT_NE(parsed.error().find("'x': limit"), String::npos) << parsed.error().c_str();
        }
    }

    TEST(RiichiSwitchTest, APresetIsCheckedUnderItsOwnLimit) {
        const String above = Format(R"(<rules name="x" limit="{}"><play minimumScore="{}"/></rules>)", kOwnLimit, 2 * kDefaultLimit);
        EXPECT_TRUE(ParseRulePreset(above, ShippedRulePresets()).has_value());
        const String below = Format(R"(<rules name="x" limit="{}"><play minimumScore="{}"/></rules>)", kSetLimit, kDefaultLimit);
        EXPECT_FALSE(ParseRulePreset(below, ShippedRulePresets()).has_value());
    }

    TEST(RiichiSwitchTest, ThePresetsLimitComesWithItAndGoesWithIt) {
        const RulePreset own = WithLimit("own", kOwnLimit);
        MahjongSettings settings;
        ApplyPreset(settings, own);
        EXPECT_EQ(settings.limit, kOwnLimit);
        EXPECT_TRUE(IsPlayable(settings));
        ApplyPreset(settings, WithLimit("other", kOtherOwnLimit));
        EXPECT_EQ(settings.limit, kOtherOwnLimit);
        ApplyPreset(settings, Classic());
        EXPECT_EQ(settings.limit, kDefaultLimit);
    }

    TEST(RiichiSwitchTest, ALimitSetApartFromThePresetStaysWhenTheRulesBringNone) {
        MahjongSettings settings;
        settings.limit = kSetLimit;
        ApplyPreset(settings, Classic());
        EXPECT_EQ(settings.limit, kSetLimit);

        ApplyPreset(settings, WithLimit("own", kOwnLimit));
        settings.limit = kSetLimit;
        ApplyPreset(settings, Classic());
        EXPECT_EQ(settings.limit, kSetLimit);
    }

    TEST(RiichiSwitchTest, AReaderOfAViewScoresWithTheLimitOfTheRules) {
        EXPECT_EQ(AssumedLimit(RuleSet()), kDefaultLimit);
        EXPECT_EQ(AssumedLimit(WithLimit("own", kOwnLimit).rules), kOwnLimit);
        EXPECT_EQ(AssumedLimit(WithLimit("low", kSetLimit).rules), kSetLimit);
    }

    TEST(RiichiSwitchTest, TheLimitOfALogStaysBesideItsRules) {
        MatchLogEvent start;
        start.kind = MatchLogKind::Start;
        ApplyPreset(start.settings, *FindRulePreset("hong-kong"));
        start.settings.limit = kSetLimit;
        const auto read = ParseMatchLog(EventText(start));
        ASSERT_TRUE(read.has_value()) << read.error().c_str();
        ASSERT_EQ(read->size(), 1u);
        EXPECT_EQ(read->front().settings.limit, kSetLimit);
    }

}  // namespace BECore::Mahjong::Tests
