#pragma once

#include <Common/ControlTestSupport.h>
#include <Games/GameText.h>
#include <Games/IControllableGame.h>
#include <Mahjong/MahjongWireJson.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>

/**
 * What a test of the control API reads and writes over `JsonView`s: the game's answers as owned text with its own tape (`ControlReply`), a
 * request as text. Header only. A call that must succeed fails the test itself (`EXPECT_TRUE`) and answers nothing, which every reader
 * of a `ControlReply` reads as the empty value; a call whose refusal is the case goes through `GameText.h` and `CodeOf`.
 */
namespace BECore::Mahjong::Tests {

    using BECore::Tests::ControlReply;

    [[nodiscard]] inline String ErrorCodeOf(const ControlError& error) {
        return String(error.code.c_str(), error.code.size());
    }

    /// The code of a failed result, empty for a success.
    template <typename T>
    [[nodiscard]] String CodeOf(const std::expected<T, ControlError>& result) {
        return result ? "" : ErrorCodeOf(result.error());
    }

    /// The text of @p result as an owned reply; a failure is reported and answers nothing.
    [[nodiscard]] inline ControlReply ReplyOf(const std::expected<String, ControlError>& result) {
        EXPECT_TRUE(result.has_value()) << (result ? "" : result.error().code.c_str()) << (result ? "" : ": ") << (result ? "" : result.error().message.c_str());
        return result ? ControlReply(StringView(result->c_str(), result->size())) : ControlReply();
    }

    [[nodiscard]] inline ControlReply StateOf(const IControllableGame& game) {
        return ReplyOf(StateText(game));
    }

    [[nodiscard]] inline ControlReply ActionsOf(const IControllableGame& game) {
        return ReplyOf(ActionsText(game));
    }

    /// The outcome of @p action (the text of one action) that has to go through.
    [[nodiscard]] inline ControlReply PerformOf(IControllableGame& game, StringView action) {
        const std::expected<String, ControlError> outcome = PerformActionText(game, action);
        EXPECT_TRUE(outcome.has_value()) << String(action).c_str() << " -> " << CodeOf(outcome).c_str() << ": " << (outcome ? "" : outcome.error().message.c_str());
        return ReplyOf(outcome);
    }

    /// `WriteAction` of @p action as the text a client sends and `list_actions` lists.
    [[nodiscard]] inline String ActionText(const HandAction& action) {
        return WriteToText([&](JsonWriter& writer) { WriteAction(writer, action); });
    }

    [[nodiscard]] inline String NextHandText() {
        return WriteToText([](JsonWriter& writer) { WriteNextHandAction(writer); });
    }

    /// The decoded string @p view is; "<not a string>" for any other value, so a comparison with a word fails with it in the message.
    [[nodiscard]] inline String Str(JsonView view) {
        String text;
        return view.ReadText(text) ? text : String("<not a string>");
    }

    [[nodiscard]] inline Vector<String> Strings(JsonView list) {
        Vector<String> out;
        for (const JsonView item : list.Items()) {
            out.push_back(Str(item));
        }
        return out;
    }

    /// The member @p key of @p object; a failure, and a view that is not valid, when there is none (`Member` is the quiet read).
    [[nodiscard]] inline JsonView Required(JsonView object, StringView key) {
        const Optional<JsonView> found = object.Find(key);
        EXPECT_TRUE(found.has_value()) << "missing member '" << String(key).c_str() << "'";
        return found.value_or(JsonView());
    }

    /// The integer member @p key; 0, and a failure, when it is not one.
    [[nodiscard]] inline int IntMember(JsonView object, StringView key) {
        const Optional<int64_t> value = Required(object, key).AsInt64();
        EXPECT_TRUE(value.has_value()) << "'" << String(key).c_str() << "' is not an integer";
        return static_cast<int>(value.value_or(0));
    }

    [[nodiscard]] inline uint64_t UIntMember(JsonView object, StringView key) {
        const Optional<uint64_t> value = Required(object, key).AsUint64();
        EXPECT_TRUE(value.has_value()) << "'" << String(key).c_str() << "' is not an unsigned integer";
        return value.value_or(0);
    }

    [[nodiscard]] inline bool BoolMember(JsonView object, StringView key) {
        const Optional<bool> value = Required(object, key).AsBool();
        EXPECT_TRUE(value.has_value()) << "'" << String(key).c_str() << "' is not a boolean";
        return value.value_or(false);
    }

    /// An array with no item: a `null`, an object or a missing value is not one.
    [[nodiscard]] inline bool IsEmptyList(JsonView value) {
        return value.IsArray() && value.Size() == 0;
    }

    /// Whether the array @p actions lists @p action, an element and a text equal byte for byte (both are written by `WriteAction`).
    [[nodiscard]] inline bool IsListed(JsonView actions, StringView action) {
        for (const JsonView item : actions.Items()) {
            if (item.Raw() == action) {
                return true;
            }
        }
        return false;
    }

}  // namespace BECore::Mahjong::Tests
