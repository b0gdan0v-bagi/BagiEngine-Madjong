#pragma once

#include <Common/JsonDoc.h>
#include <Games/ISeatedGame.h>
#include <Mahjong/Online/MahjongSeatedGame.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>

/**
 * The one place where the online client tests touch the seated game's API (`Start`, `GetSeatView`, `GetSeatActions`, `ChooseComputerAction`,
 * `PerformSeatAction`); a test reads the texts it makes. Header only.
 *
 * Written against the `ISeatedGame` of the engine (`Games/CLAUDE.md`, "Seats": `Start(seed, JsonView)`, answers that write themselves through
 * `WriteJson`, `ChooseComputerAction(seat, JsonWriter&)`, `PerformSeatAction(seat, JsonView)`). `MahjongSeatedGame` has that shape only after
 * the stage that moves it onto the engine's JSON, so until then nothing here compiles: the bodies are confirmed against the real class then.
 */
namespace BECore::Mahjong::Tests {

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

}  // namespace BECore::Mahjong::Tests
