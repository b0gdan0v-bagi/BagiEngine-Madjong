#pragma once

#include <BECore/GameManager/CoreManager.h>
#include <Common/EngineEnvironment.h>
#include <Common/JsonEdit.h>
#include <Mahjong/MahjongGame.h>
#include <gtest/gtest.h>
#include <tests/GameFileEnvironments.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/ShippedThemes.h>

/**
 * The fixture of the cases that drive `MahjongGameControl` of a game with no scene and no `GameManager`
 * (`MahjongGameControlTest.cpp`, `MahjongGameSetStateTest.cpp`), and what both files read of a state.
 */
namespace BECore::Mahjong::Tests {

    inline constexpr int kSeedsToSearch = 200;
    inline constexpr int kActionLimitPerMatch = 20000;

    /// The text of a state or an outcome without its `version`, which counts the changes since the game was built: two runs of the same moves differ in it.
    inline String WithoutVersion(StringView text) {
        return BECore::Tests::JsonWithout(text, "/version");
    }

    /// The `levels` of a state: four numbers.
    inline Array<int, kSeatCount> LevelsOf(JsonView state) {
        const JsonView list = Required(state, "levels");
        Array<int, kSeatCount> levels{};
        EXPECT_TRUE(list.IsArray() && list.Size() == kSeatCount);
        for (size_t seat = 0; seat < kSeatCount && seat < list.Size(); ++seat) {
            levels[seat] = static_cast<int>(BECore::Tests::ItemAt(list, seat).AsInt64().value_or(-1));
        }
        return levels;
    }

    /// The seats whose tiles the client must not see, kinds that seat holds and the viewer does not.
    inline Set<uint8_t> KindsOnlyOthersHold(const HandModel& hand, Seat viewer) {
        Set<uint8_t> mine;
        for (const Tile tile : hand.GetHand(viewer).concealed) {
            mine.insert(tile.Id());
        }
        for (const Meld& meld : hand.GetHand(viewer).melds) {  // the viewer sees its own concealed kongs
            for (int offset = 0; offset < (meld.kind == MeldKind::Chow ? 3 : 1); ++offset) {
                mine.insert(static_cast<uint8_t>(meld.first.Id() + offset));
            }
        }
        Set<uint8_t> hidden;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat == viewer) {
                continue;
            }
            for (const Tile tile : hand.GetHand(seat).concealed) {
                if (mine.count(tile.Id()) == 0) {
                    hidden.insert(tile.Id());
                }
            }
        }
        return hidden;
    }

    class MahjongGameControlTest : public ::testing::Test {
    protected:
        static void SetUpTestSuite() {
            BECore::Tests::EngineEnvironment::EnsureCoreServices();
        }

        void SetUp() override {
            // the games of these cases write nothing, whatever other files the binary holds
            EXPECT_TRUE(MatchSaveDirectory().Empty());
            EXPECT_TRUE(MatchLogDirectory().IsUnder(MatchLogSessionFolder()));
            EXPECT_TRUE(LoadShippedThemes(CoreManager::GetUIThemes()).empty());
            game = New<MahjongGame>();
            control = game->AsControllable();
        }

        void TearDown() override {
            CoreManager::GetUIThemes().Clear();
        }

        /// The state and the actions are owned replies: a view of one is valid while the reply is, so a test keeps the reply in a local.
        ControlReply State() const {
            return StateOf(*control);
        }

        ControlReply Actions() const {
            return ActionsOf(*control);
        }

        /// The `phase` of the state, and the `phase` of its `turn`.
        String Phase() const {
            return Str(Required(State().View(), "phase"));
        }

        String TurnPhase() const {
            return Str(Required(Required(State().View(), "turn"), "phase"));
        }

        /// A started match from options such as {"seed": 7, "seats": "PCCC"}.
        void Reset(StringView options) {
            const auto reset = ResetText(*control, options);
            ASSERT_TRUE(reset.has_value()) << ErrorCodeOf(reset.error()).c_str() << ": " << reset.error().message.c_str();
        }

        /// Starts a match in which seat 0 holds East (the first seed that gives it), so that a person at seat 0 acts first.
        void ResetWithEastAtSeat0(const char* seats = "PCCC", const char* extra = "") {
            for (int seed = 1; seed <= kSeedsToSearch; ++seed) {
                const String options = Format("{{\"seed\": {}, \"seats\": \"{}\"{}}}", seed, seats, extra);
                ASSERT_NO_FATAL_FAILURE(Reset(options));
                if (game->GetMatch().East() == kSeat0) {
                    return;
                }
            }
            FAIL() << "no seed gives East to seat 0";
        }

        /// Performs `action` (its text) and expects it to go through.
        ControlReply Perform(StringView action) {
            return PerformOf(*control, action);
        }

        /// Every person seat that has to decide a claim window passes, until the hand asks for a discard again (or is over).
        void PassTheWindow() {
            for (int guard = 0; guard < kSeatCount; ++guard) {
                if (Phase() != "playing" || TurnPhase() == "discard") {
                    return;
                }
                Perform(ActionText(HandAction::MakePass()));
            }
            FAIL() << "the window does not close";
        }

        /// Lays the hand of `model` in place of the hand in progress; the match and the session go on from there.
        void Lay(const HandModel& model) {
            game->GetMatch().Hand() = model;
        }

        /// The action the "seek win" chooser takes from the listed ones, as the text a client sends; empty when there is none.
        String Choose(MahjongRng& rng) const {
            const ControlReply listed = Actions();
            Vector<HandAction> hands;
            for (const JsonView item : listed.View().Items()) {
                const auto parsed = ActionFromJson(item);
                EXPECT_TRUE(parsed.has_value());
                if (parsed && !parsed->nextHand) {
                    hands.push_back(parsed->hand);
                }
            }
            EXPECT_FALSE(hands.empty());
            return hands.empty() ? String() : ActionText(Tests::Choose(hands, Mode::SeekWin, rng));
        }

        /// The state and the actions name no tile that only another seat holds (unless it lies open in the pile or in a set).
        void ExpectNoTileOfAnotherHand(uint32_t seed, int moves) const {
            const HandModel& hand = game->GetMatch().Hand();
            const ControlReply state = State();
            const ControlReply actions = Actions();
            const Seat viewer = static_cast<Seat>(IntMember(state.View(), "seat"));
            const String text = Format("{}{}", String(state.Text()), String(actions.Text()));
            for (const uint8_t id : KindsOnlyOthersHold(hand, viewer)) {
                const String quoted = Format("\"{}\"", ToString(Tile{id}));
                // The piles and the open sets are public, so a kind that only others hold can be there only when it lies open.
                bool lies_open = false;
                for (const DiscardEntry& entry : hand.Discards()) {
                    lies_open = lies_open || entry.tile.Id() == id;
                }
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    for (const Meld& meld : hand.GetHand(seat).melds) {
                        const bool inSet = meld.kind == MeldKind::Chow ? meld.first.Id() <= id && id <= meld.first.Id() + 2 : meld.first.Id() == id;
                        lies_open = lies_open || (!meld.concealed && inSet);
                    }
                }
                if (!lies_open) {
                    EXPECT_EQ(text.find(quoted), String::npos) << "seed " << seed << ", after " << moves << " moves: " << quoted << " is held only by another seat";
                }
            }
        }

        /// The state without the version, to compare two states.
        String Stable(const ControlReply& state) const {
            return WithoutVersion(state.Text());
        }

        IntrusivePtr<MahjongGame> game;
        IControllableGame* control = nullptr;
    };

}  // namespace BECore::Mahjong::Tests
