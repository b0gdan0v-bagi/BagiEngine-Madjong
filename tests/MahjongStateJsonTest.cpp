#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongGameControlFixture.h>
#include <tests/MatchLogTestSupport.h>

/** The keys of the control state that only some rules have, read through `set_state` and `get_state`. */
namespace BECore::Mahjong::Tests {

    using namespace BECore::Tests;

    namespace {

        /// East and West wait on the 5p; East draws a 1p, South draws the 5p.
        FixedWallSpec FivePinSpec(bool indicators) {
            FixedWallSpec spec;
            spec.hands[0] = "Rd Rd Rd 4p 6p 1s 2s 3s 7m 8m 9m Nw Nw";
            spec.hands[1] = "2p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew 9s";
            spec.hands[2] = "Wd Wd Wd 4p 6p 1m 2m 3m 4s 5s 6s 9p 9p";
            spec.hands[3] = "5p 5p 1m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
            spec.live = "1p 5p";
            if (indicators) {
                spec.dora = "7p";
                spec.ura = "3m";
            }
            return spec;
        }

        class MahjongStateJsonTest : public MahjongGameControlTest {
        protected:
            /// `set_state` of `spec` with four people under the rules `rules`, and the members of `extra`.
            void Deal(const FixedWallSpec& spec, const char* rules, StringView extra = "{}") {
                const String options = JsonWith(extra, "/settings", Format("{{\"rules\": \"{}\"}}", rules));
                const String request = JsonWith(JsonWith(options, "/seats", "\"PPPP\""), "/deal", FixedDealText(MakeFixedDeal(spec)));
                const auto set = SetStateText(*control, request);
                ASSERT_TRUE(set.has_value()) << set.error().message.c_str();
            }

            /// South discards the 5p East waits on, East having discarded first.
            void OpenTheWindow(bool declares) {
                Perform(ActionText(HandAction::MakeDiscard(T("1p"), declares)));
                PassTheWindow();
                Perform(ActionText(HandAction::MakeDiscard(T("5p"))));
            }
        };

    }  // namespace

    TEST_F(MahjongStateJsonTest, TheClassicStateHasNoneOfTheKeysOfOtherRules) {
        ASSERT_NO_FATAL_FAILURE(Deal(FivePinSpec(false), "classic"));
        OpenTheWindow(true);
        Perform(ActionText(HandAction::MakeClaim(ClaimKind::Mahjong)));
        PassTheWindow();

        const ControlReply state = State();
        for (const char* key : {"doraIndicators", "furiten", "honba", "tableStakes"}) {
            EXPECT_FALSE(state.View().Find(key).has_value()) << key;
        }
        for (const JsonView seat : Required(state.View(), "seats").Items()) {
            EXPECT_FALSE(seat.Find("shownKongs").has_value());
        }
        for (const char* key : {"alsoWon", "draw", "nagashi", "stakesLeft", "uraIndicators", "voidedStake", "waiting"}) {
            EXPECT_FALSE(Required(state.View(), "result").Find(key).has_value()) << key;
        }
    }

    TEST_F(MahjongStateJsonTest, UnderRiichiTheStateNamesTheOpenIndicatorsAndWhatLiesOnTheTable) {
        ASSERT_NO_FATAL_FAILURE(Deal(FivePinSpec(true), "riichi", R"({"honba": 2, "tableStakes": 1})"));

        const ControlReply state = State();
        EXPECT_EQ(Strings(Required(state.View(), "doraIndicators")), Vector<String>{"7p"});
        EXPECT_EQ(IntMember(state.View(), "honba"), 2);
        EXPECT_EQ(IntMember(state.View(), "tableStakes"), 1);
        for (const JsonView seat : Required(state.View(), "seats").Items()) {
            EXPECT_TRUE(IsEmptyList(Required(seat, "shownKongs")));
        }
    }

    TEST_F(MahjongStateJsonTest, TheResultNamesTheUraOnlyForADeclaredWinner) {
        for (const bool declares : {false, true}) {
            ASSERT_NO_FATAL_FAILURE(Deal(FivePinSpec(true), "riichi"));
            OpenTheWindow(declares);
            Perform(ActionText(HandAction::MakeClaim(ClaimKind::Mahjong)));
            PassTheWindow();

            const ControlReply state = State();
            const JsonView result = Required(state.View(), "result");
            EXPECT_EQ(Str(Required(result, "kind")), "win");
            const Optional<JsonView> ura = result.Find("uraIndicators");
            ASSERT_EQ(ura.has_value(), declares);
            if (declares) {
                EXPECT_EQ(Strings(*ura), Vector<String>{"3m"});
            }
        }
    }

    TEST_F(MahjongStateJsonTest, AConcealedKongUnderRiichiIsShownToTheOtherSeatsAndTurnsAnIndicator) {
        FixedWallSpec spec = FivePinSpec(true);
        spec.hands[0] = "1m 1m 1m 1m 2s 4s 6s 8s 2p 4p 6p Ew Sw";
        spec.hands[1] = "2p 8p 2s 5s 8s 2m 5m 8m Sw Ww Nw Ew 9s";
        spec.hands[2] = "Wd Wd Wd 4p 6p 2m 3m 4m 4s 5s 6s 9p 9p";
        spec.hands[3] = "5p 5p 4m 4m 7m 1s 4s 7s Ew Sw Ww Gd Gd";
        spec.live = "Rd";
        spec.loose = "Nw";
        spec.dora = "7p 8m";
        ASSERT_NO_FATAL_FAILURE(Deal(spec, "riichi"));
        Perform(ActionText(HandAction::MakeConcealedKong(T("1m"))));
        Perform(ActionText(HandAction::MakeDiscard(T("Nw"))));
        PassTheWindow();

        const ControlReply state = State();
        ASSERT_EQ(IntMember(state.View(), "seat"), 1);
        EXPECT_EQ(Strings(Required(state.View(), "doraIndicators")), (Vector<String>{"7p", "8m"}));
        const JsonView kongs = Required(ItemAt(Required(state.View(), "seats"), 0), "shownKongs");
        ASSERT_EQ(kongs.Size(), 1u);
        EXPECT_EQ(Strings(Required(ItemAt(kongs, 0), "tiles")), (Vector<String>{"1m", "1m", "1m", "1m"}));
    }

    TEST_F(MahjongStateJsonTest, TheHandsOfTheOtherSeatsDoNotChangeTheState) {
        FixedWallSpec spec = FivePinSpec(true);
        ASSERT_NO_FATAL_FAILURE(Deal(spec, "riichi"));
        const String state = Stable(State());

        eastl::swap(spec.hands[1], spec.hands[2]);
        ASSERT_NO_FATAL_FAILURE(Deal(spec, "riichi"));

        EXPECT_EQ(Stable(State()), state);
    }

}  // namespace BECore::Mahjong::Tests
