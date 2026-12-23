#include <Common/JsonDoc.h>
#include <Common/Require.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Rooms/RoomProtocol.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/MahjongRoomsJudge.h>

/// The rule preset of a room: the host's `rules` option of `Start`.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kSeed = 7;
        constexpr const char* kPresets[] = {"classic", "no-one-suit", "no-east-factor", "no-calling", "classic-flowers"};

        StringView Viewed(const String& text) {
            return StringView(text.c_str(), text.size());
        }

        std::expected<void, ControlError> StartWith(MahjongSeatedGame& game, StringView options) {
            const ParsedDoc document(options);
            return game.Start(kSeed, document);
        }

        MahjongSeatedGame RoomOf(const char* preset) {
            return StartedGame(kSeed, Viewed(Format(R"({{"hands":8,"level":1,"rules":"{}"}})", preset)));
        }

        /// Deals @p spec in the room's match, under the settings the room chose.
        void Deal(MahjongSeatedGame& game, const FixedWallSpec& spec) {
            const MahjongSettings settings = game.GetMatch().GetSettings();
            ASSERT_TRUE(game.GetMatch().Start(settings, kSeed, MakeSamplePosition(kSeat0, 0, spec)).has_value());
            game.AnnounceChange();
        }

        /// East waits on the red dragon once it has discarded its first draw, a green one; South holds a red one.
        FixedWallSpec EastWaitSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = "1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd";
            spec.hands[kSeat1] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Rd";
            spec.hands[kSeat2] = "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ww Nw Wd";
            spec.hands[kSeat3] = "3p 6p 9p 3s 6s 9s 3m 6m Sw Ww Nw Wd Gd";
            spec.live = "Gd 5p";
            return spec;
        }

        /// South waits on the red dragon and has declared nothing; East holds one.
        FixedWallSpec UndeclaredWaitSpec() {
            FixedWallSpec spec = QuietSpec();
            spec.hands[kSeat0] = "1p 4p 7p 1s 4s 7s 1m 4m 7m 2s 8s Sw Rd";
            spec.hands[kSeat1] = "1p 2p 3p 4s 5s 6s 7m 8m 9m 2m 3m 4m Rd";
            spec.live = "Gd 9s";
            return spec;
        }

        /// What East receives for the win on South's red dragon, in a room of @p preset.
        int EastWinningsUnder(const char* preset) {
            MahjongSeatedGame game = RoomOf(preset);
            Deal(game, EastWaitSpec());
            EXPECT_TRUE(PerformSeatText(game, kSeat0, R"({"declareCalling":true,"tile":"Gd","type":"discard"})").has_value()) << preset;
            EXPECT_TRUE(PerformSeatText(game, kSeat1, R"({"declareCalling":false,"tile":"Rd","type":"discard"})").has_value()) << preset;
            EXPECT_TRUE(PerformSeatText(game, kSeat0, R"({"claim":"mahjong","type":"claim"})").has_value()) << preset;
            const ParsedDoc view(Viewed(ViewTextOf(game, kSeat0)));
            return static_cast<int>(BECore::Tests::ItemAt(Member(Member(view, "result"), "deltas"), kSeat0).AsInt64().value_or(0));
        }

    }  // namespace

    TEST(MahjongSeatedRulesTest, EveryViewNamesThePresetTheRoomPlays) {
        for (const char* name : kPresets) {
            const RulePreset* preset = FindRulePreset(name);
            ASSERT_NE(preset, nullptr) << name;
            const MahjongSeatedGame game = RoomOf(name);
            EXPECT_EQ(game.GetMatch().Hand().GetSettings().rules, preset->rules) << name;
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const ParsedDoc view(Viewed(ViewTextOf(game, seat)));
                const JsonView rules = Member(view, "rules");
                EXPECT_TRUE(Member(rules, "name").TextEquals(name)) << name << " " << seat;
                EXPECT_TRUE(Member(rules, "hash").TextEquals(Viewed(RulesHashText(preset->hash)))) << name << " " << seat;
            }
        }
    }

    TEST(MahjongSeatedRulesTest, AStartThatNamesNoPresetPlaysTheClassicAgain) {
        MahjongSeatedGame game = RoomOf("no-calling");
        ASSERT_TRUE(StartWith(game, "{}").has_value());
        EXPECT_EQ(game.GetMatch().GetSettings().rules, RuleSet{});
        const ParsedDoc view(Viewed(ViewTextOf(game, 0)));
        EXPECT_TRUE(Member(Member(view, "rules"), "name").TextEquals("classic"));
    }

    TEST(MahjongSeatedRulesTest, ARefusedPresetNamesTheOptionAndTheKnownNamesAndChangesNothing) {
        MahjongSeatedGame game = RoomOf("no-calling");
        const String before = ViewTextOf(game, 0);
        const uint64_t version = game.GetStateVersion();
        for (const char* options : {R"({"rules":"my-house"})", R"({"rules":""})", R"({"rules":1})", R"({"rules":null})", R"({"rules":["classic"]})", R"({"rules":{"name":"classic"}})"}) {
            const std::expected<void, ControlError> started = StartWith(game, options);
            ASSERT_FALSE(started.has_value()) << options;
            EXPECT_EQ(started.error().code, ControlErrors::kInvalidParams) << options;
            EXPECT_NE(started.error().message.find("'rules'"), String::npos) << started.error().message.c_str();
            for (const char* name : kPresets) {
                EXPECT_NE(started.error().message.find(name), String::npos) << started.error().message.c_str();
            }
            EXPECT_EQ(game.GetStateVersion(), version) << options;
            EXPECT_EQ(ViewTextOf(game, 0), before) << options;
        }
    }

    TEST(MahjongSeatedRulesTest, TheCodesOfThePresetsKeepTheirPlacesAndEveryShippedPresetHasOne) {
        // a code is on the wire: a new preset goes to the end
        constexpr StringView kPinned[] = {"classic", "classic-flowers", "hong-kong", "no-one-suit", "no-east-factor", "no-calling", "riichi"};
        ASSERT_EQ(std::size(kRulesByCode), std::size(kPinned));
        for (int code = 0; code < static_cast<int>(std::size(kPinned)); ++code) {
            EXPECT_EQ(RulesNameOfCode(code), kPinned[code]);
            EXPECT_EQ(RulesCodeOf(kPinned[code]), Optional<int>(code)) << code;
        }
        ASSERT_FALSE(ShippedRulePresets().empty());
        EXPECT_EQ(ShippedRulePresets().size(), std::size(kRulesByCode));
        for (const RulePreset& preset : ShippedRulePresets()) {
            EXPECT_TRUE(RulesCodeOf(preset.name.ToStringView()).has_value()) << preset.name.ToStringView().data();
        }
        EXPECT_FALSE(RulesCodeOf("my-house").has_value());
        EXPECT_FALSE(RulesCodeOf("").has_value());
        EXPECT_TRUE(RulesNameOfCode(-1).empty());
        EXPECT_TRUE(RulesNameOfCode(static_cast<int64_t>(std::size(kRulesByCode))).empty());
    }

    TEST(MahjongSeatedRulesTest, ARiichiRoomPlaysItsOwnLengthsAndTheFullOneUnasked) {
        const Pair<const char*, int> cases[] = {
            {R"({"rules":"riichi"})", 8},
            {R"({"rules":"riichi","rulesCode":6})", 8},
            {R"({"rules":"riichi","hands":8})", 8},
            {R"({"rulesCode":6,"rules":"riichi","hands":4,"level":1})", 4},
        };
        for (const auto& [options, hands] : cases) {
            MahjongSeatedGame game = RoomOf("no-calling");
            ASSERT_TRUE(StartWith(game, options).has_value()) << options;
            EXPECT_EQ(RulesNameOf(game.GetMatch().GetSettings()), StringView("riichi")) << options;
            EXPECT_EQ(game.GetMatch().GetSettings().handsPerMatch, hands) << options;
        }

        MahjongSeatedGame game = RoomOf("no-calling");
        const String before = ViewTextOf(game, 0);
        const uint64_t version = game.GetStateVersion();
        const std::expected<void, ControlError> started = StartWith(game, R"({"rules":"riichi","hands":16})");
        ASSERT_FALSE(started.has_value());
        EXPECT_EQ(started.error().code, ControlErrors::kInvalidParams);
        EXPECT_NE(started.error().message.find("'hands'"), String::npos) << started.error().message.c_str();
        EXPECT_EQ(game.GetStateVersion(), version);
        EXPECT_EQ(ViewTextOf(game, 0), before);
    }

    TEST(MahjongSeatedRulesTest, AStartIsAcceptedWithTheCodeOfThePresetItPlaysAndWithNone) {
        const Pair<const char*, const char*> cases[] = {
            {R"({"rules":"hong-kong","rulesCode":2})", "hong-kong"},
            {R"({"rules":"hong-kong"})", "hong-kong"},
            {R"({"rules":"classic","rulesCode":0})", "classic"},
            {R"({"rulesCode":0})", "classic"},
        };
        for (const auto& [options, name] : cases) {
            MahjongSeatedGame game = RoomOf("no-calling");
            ASSERT_TRUE(StartWith(game, options).has_value()) << options;
            EXPECT_EQ(RulesNameOf(game.GetMatch().GetSettings()), StringView(name)) << options;
        }
    }

    TEST(MahjongSeatedRulesTest, ACodeThatIsNotThatOfThePresetPlayedIsRefusedByNameAndChangesNothing) {
        MahjongSeatedGame game = RoomOf("no-calling");
        const String before = ViewTextOf(game, 0);
        const uint64_t version = game.GetStateVersion();
        for (const char* options :
             {R"({"rules":"hong-kong","rulesCode":0})", R"({"rules":"classic","rulesCode":2})", R"({"rulesCode":2})", R"({"rules":"hong-kong","rulesCode":"2"})",
              R"({"rules":"hong-kong","rulesCode":2.5})", R"({"rules":"hong-kong","rulesCode":true})", R"({"rules":"hong-kong","rulesCode":null})", R"({"rules":"hong-kong","rulesCode":[2]})",
              R"({"rulesCode":-1})", R"({"rulesCode":7})", R"({"rules":"hong-kong","rulesCode":4294967298})", R"({"rulesCode":18446744073709551615})"}) {
            const std::expected<void, ControlError> started = StartWith(game, options);
            ASSERT_FALSE(started.has_value()) << options;
            EXPECT_EQ(started.error().code, ControlErrors::kInvalidParams) << options;
            EXPECT_NE(started.error().message.find("'rulesCode'"), String::npos) << started.error().message.c_str();
            EXPECT_EQ(game.GetStateVersion(), version) << options;
            EXPECT_EQ(ViewTextOf(game, 0), before) << options;
        }
    }

    TEST(MahjongSeatedRulesTest, TheViewsOfAHandWithFlowersPassTheJudge) {
        MahjongSeatedGame game = RoomOf("classic-flowers");
        RoomsJudgeLog judge;
        const auto judgeEverySeat = [&judge](const MahjongSeatedGame& room) {
            for (int seat = 0; seat < kSeatCount; ++seat) {
                const std::expected<UniquePtr<SeatedView>, ControlError> view = room.GetSeatView(seat);
                const std::expected<UniquePtr<SeatedActions>, ControlError> actions = room.GetSeatActions(seat);
                ASSERT_TRUE(view.has_value() && actions.has_value());
                judge.Text(MakeViewMessage("ABCDE", seat, room.GetStateVersion(), room.IsFinished(), **view, **actions), seat);
            }
        };

        ASSERT_TRUE(PlayToHandOver(game, judgeEverySeat));
        judgeEverySeat(game);

        ExpectJudgedClean(judge);
        size_t laid = 0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            laid += game.GetMatch().Hand().GetHand(seat).bonus.size();
        }
        EXPECT_GT(laid, 0u) << "the hand judged shows bonus tiles";
    }

    TEST(MahjongSeatedRulesTest, EastIsPaidByTheFactorOfThePreset) {
        const int classic = EastWinningsUnder("classic");
        const int even = EastWinningsUnder("no-east-factor");
        EXPECT_GT(even, 0);
        EXPECT_EQ(classic, even * RuleSet{}.eastPaymentFactor);
    }

    TEST(MahjongSeatedRulesTest, AnUndeclaredWaitIsOfferedTheDiscardOnlyWhereNoDeclarationIsRequired) {
        for (const char* name : {"classic", "no-calling"}) {
            MahjongSeatedGame game = RoomOf(name);
            Deal(game, UndeclaredWaitSpec());
            ASSERT_TRUE(PerformSeatText(game, kSeat0, R"({"declareCalling":false,"tile":"Rd","type":"discard"})").has_value()) << name;
            const bool offered = ActionsTextOf(game, kSeat1).find(R"("claim":"mahjong")") != String::npos;
            EXPECT_EQ(offered, StringView(name) == "no-calling") << name;
        }
    }

}  // namespace BECore::Mahjong::Tests
