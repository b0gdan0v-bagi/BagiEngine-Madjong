#pragma once

#include <Common/JsonDoc.h>
#include <Games/ISeatedGame.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongJsonTestSupport.h>
#include <utility>

/**
 * What the tests of `MahjongSeatedGame` and of its clients share: the one place that calls the seated game's API for them (`Start`,
 * `GetSeatView`, `GetSeatActions`, `ChooseComputerAction`, `PerformSeatAction`; a client's test reads the texts it makes), computer play
 * over it and two positions with something to claim or declare. Header only.
 *
 * Written against the `ISeatedGame` of the engine (`Games/CLAUDE.md`, "Seats": `Start(seed, JsonView)`, answers that write themselves through
 * `WriteJson`, `ChooseComputerAction(seat, JsonWriter&)`, `PerformSeatAction(seat, JsonView)`), which `MahjongSeatedGame` implements.
 */
namespace BECore::Mahjong::Tests {

    /// The room options of a short match against the weakest computers.
    inline constexpr const char* kShortMatchOptions = R"({"hands":8,"level":1})";

    /// A bound over the computer steps `PlayToHandOver` makes: a hand that does not end within it is stuck.
    inline constexpr int kSeatedStepLimit = 20000;

    /// A game started with @p seed and the room options @p optionsText (a JSON object).
    [[nodiscard]] inline MahjongSeatedGame StartedGame(uint64_t seed, StringView optionsText) {
        MahjongSeatedGame game;
        const BECore::Tests::JsonDoc options(optionsText);
        EXPECT_TRUE(options.IsParsed()) << "options are not JSON: " << String(optionsText).c_str();
        const std::expected<void, ControlError> started = game.Start(seed, options);
        EXPECT_TRUE(started.has_value()) << (started ? "" : started.error().message.c_str());
        return game;
    }

    /// The text a room sends @p seat as its view: the answer written through its own `WriteJson`, as the room writes it.
    [[nodiscard]] inline String ViewTextOf(const ISeatedGame& game, int seat) {
        const std::expected<UniquePtr<SeatedView>, ControlError> view = game.GetSeatView(seat);
        EXPECT_TRUE(view.has_value() && *view != nullptr);
        if (!view || *view == nullptr) {
            return String();
        }
        return WriteToText([&](JsonWriter& writer) { (*view)->WriteJson(writer); });
    }

    /// The text a room sends @p seat as its actions: one array.
    [[nodiscard]] inline String ActionsTextOf(const ISeatedGame& game, int seat) {
        const std::expected<UniquePtr<SeatedActions>, ControlError> actions = game.GetSeatActions(seat);
        EXPECT_TRUE(actions.has_value() && *actions != nullptr);
        if (!actions || *actions == nullptr) {
            return String("[]");
        }
        return WriteToText([&](JsonWriter& writer) { (*actions)->WriteJson(writer); });
    }

    /// What the computer of @p seat plays now, or nothing when the seat cannot act.
    [[nodiscard]] inline Optional<String> ComputerActionText(const ISeatedGame& game, int seat) {
        String text;
        JsonWriter writer(text);
        if (!game.ChooseComputerAction(seat, writer) || !writer.IsComplete()) {
            return std::nullopt;
        }
        return text;
    }

    /// @p action (the text of one action) performed for @p seat; the answer keeps the game's own error.
    [[nodiscard]] inline std::expected<UniquePtr<SeatedOutcome>, ControlError> PerformSeatText(ISeatedGame& game, int seat, StringView action) {
        const BECore::Tests::JsonDoc document(action);
        EXPECT_TRUE(document.IsParsed()) << "the action is not JSON: " << String(action).c_str();
        return game.PerformSeatAction(seat, document);
    }

    /// Whether the game lists an action for @p seat now.
    [[nodiscard]] inline bool HasActions(const ISeatedGame& game, int seat) {
        const std::expected<UniquePtr<SeatedActions>, ControlError> actions = game.GetSeatActions(seat);
        EXPECT_TRUE(actions.has_value() && *actions != nullptr);
        return actions && *actions != nullptr && (*actions)->Count() > 0;
    }

    /// Plays the action of the first seat whose computer has one, as a room does for computers; the state version must grow. False when
    /// no seat has one or it was refused.
    inline bool StepOnce(MahjongSeatedGame& game) {
        for (int seat = 0; seat < kSeatCount; ++seat) {
            if (const Optional<String> action = ComputerActionText(game, seat)) {
                const uint64_t before = game.GetStateVersion();
                const auto done = PerformSeatText(game, seat, *action);
                EXPECT_TRUE(done.has_value()) << "seat " << seat << ": " << (done ? "" : done.error().message.c_str());
                EXPECT_GT(game.GetStateVersion(), before);
                return done.has_value();
            }
        }
        return false;
    }

    /// Plays computer steps until the hand in progress is over; @p look sees the game before each step. A failure when the game gets stuck
    /// or does not end up at the end of a hand.
    template <typename TLook>
    [[nodiscard]] ::testing::AssertionResult PlayToHandOver(MahjongSeatedGame& game, TLook&& look) {
        for (int step = 0; step < kSeatedStepLimit && PhaseOfMatch(game.GetMatch()) == SessionPhase::Playing; ++step) {
            look(std::as_const(game));
            if (!StepOnce(game)) {
                return ::testing::AssertionFailure() << "no computer move was made at step " << step;
            }
        }
        if (PhaseOfMatch(game.GetMatch()) != SessionPhase::HandOver) {
            return ::testing::AssertionFailure() << "the play does not stand at the end of a hand";
        }
        return ::testing::AssertionSuccess();
    }

    [[nodiscard]] inline ::testing::AssertionResult PlayToHandOver(MahjongSeatedGame& game) {
        return PlayToHandOver(game, [](const MahjongSeatedGame&) {});
    }

    /// Whether @p game stands at the score table after its last hand: only the ready check is left before the match is over.
    [[nodiscard]] inline bool IsLastScoreTable(const MahjongSeatedGame& game) {
        if (PhaseOfMatch(game.GetMatch()) != SessionPhase::HandOver) {
            return false;
        }
        Match settled = game.GetMatch();
        return settled.EndHand().has_value() && settled.GetPhase() == MatchPhase::Finished;
    }

    /// Seat 3 discarded 4p: seat 0 can chow it, seat 1 pung it and seat 2, which declared a calling hand, waits on it. Seat 3 has no action
    /// in the window.
    [[nodiscard]] inline HandModel PriorityWindow() {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "3p 5p 1s 4s 7s 1m 4m 7m 2s 8s Sw Ww Gd";
        spec.hands[kSeat1] = "4p 4p 7p 1s 4s 7s 2m 5m 8m Sw Ww Rd 9p";
        spec.hands[kSeat2] = "3p 5p 4s 5s 6s 7m 8m 9m Ew Ew Ew 1m 1m";
        spec.hands[kSeat3] = "2p 5p 8p 2s 5s 8s 2m 5m 8m Rd Wd Nw 9s";
        spec.live = "Wd Gd Nw 4p";
        HandModel model = MakeModel(spec);
        EXPECT_TRUE(Lap(model, "Wd Gd Nw", {kSeat2}));
        EXPECT_EQ(model.CurrentSeat(), kSeat3);
        EXPECT_TRUE(model.Discard(kSeat3, T("4p")).has_value());
        return model;
    }

    /// East holds three east winds, draws the fourth and may declare a concealed kong of them; the others hold quiet hands.
    [[nodiscard]] inline HandModel EastKongModel() {
        return MakeModel(SpecOf("Ew Ew Ew 1p 4p 7p 1s 4s 7s 1m 4m 7m Gd", "Ew"));
    }

}  // namespace BECore::Mahjong::Tests
