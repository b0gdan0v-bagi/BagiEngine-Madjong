#pragma once

#include <BECore/Control/JsonTape.h>
#include <BECore/Control/JsonView.h>
#include <BECore/Control/JsonViewOps.h>
#include <BECore/Control/JsonWriter.h>
#include <BECore/File/Path.h>
#include <BECore/Types/Types.h>
#include <Common/JsonDoc.h>
#include <Common/TestFiles.h>
#include <gtest/gtest.h>

/**
 * What the tests of the match record and of the wire share. Header only. The files the game writes are byte contracts (keys in byte
 * order, compact, a line per event), and a test holds them with `ExpectCanonical` on top of the literal it compares.
 */
namespace BECore::Mahjong::Tests {

    /// The bytes of `tests/golden/<file>` as the tool wrote them; an empty file fails.
    [[nodiscard]] inline String GoldenText(const char* file) {
        const Path path = Path(__FILE__).Parent() / "golden" / file;
        String text = BECore::Tests::ReadFile(path);
        EXPECT_FALSE(text.empty()) << path.CStr();
        return text;
    }

    /// The one line of `tests/golden/<file>` without the newline that ends it (a file that has none fails).
    [[nodiscard]] inline String GoldenLine(const char* file) {
        String text = GoldenText(file);
        EXPECT_TRUE(!text.empty() && text.back() == '\n') << file;
        if (!text.empty() && text.back() == '\n') {
            text.pop_back();
        }
        return text;
    }

    /// The value of @p key of an object; a view that is not valid when there is none (a `null` member is valid and `IsNull()`).
    [[nodiscard]] inline JsonView Member(JsonView object, StringView key) {
        return object.Find(key).value_or(JsonView());
    }

    /// A `JsonDoc` that the test expects to be JSON: a mistyped literal fails at once, not as an absent value later. It converts to the `JsonView` a reader takes.
    class ParsedDoc : public BECore::Tests::JsonDoc {
    public:
        explicit ParsedDoc(StringView text) : JsonDoc(text) {
            EXPECT_TRUE(IsParsed()) << "not JSON: " << String(text).c_str();
        }
    };

    /// What @p fn writes through a writer over a local `String`; the text has to be one complete value.
    template <typename TWriteFn>
    [[nodiscard]] String WriteToText(TWriteFn&& fn) {
        String text;
        JsonWriter writer(text);
        fn(writer);
        EXPECT_TRUE(writer.IsComplete()) << "the writer is not complete: " << text.c_str();
        return text;
    }

    /// Every line of @p text is compact JSON whose objects have their keys in byte order, which is how the old writer's dump looked.
    /// A line is judged by writing its parsed value back sorted and comparing the bytes; a failure names the line (from 1) and the first
    /// byte that differs. A blank line is skipped, as a log reader skips it.
    inline void ExpectCanonical(StringView text) {
        JsonTape tape;
        size_t lineNumber = 0;
        while (!text.empty()) {
            const size_t end = text.find('\n');
            const StringView line = text.substr(0, end);
            text = end == StringView::npos ? StringView() : text.substr(end + 1);
            ++lineNumber;
            if (line.empty()) {
                continue;
            }
            const std::expected<void, JsonParseError> parsed = tape.Parse(line);
            if (!parsed) {
                ADD_FAILURE() << "line " << lineNumber << " is not JSON: " << String(parsed.error().message).c_str() << " (at byte " << parsed.error().offset << ")";
                continue;
            }
            String sorted;
            JsonWriter writer(sorted);
            WriteJsonSorted(writer, JsonView(tape, 0));
            if (StringView(sorted.c_str(), sorted.size()) == line) {
                continue;
            }
            size_t at = 0;
            while (at < sorted.size() && at < line.size() && sorted[at] == line[at]) {
                ++at;
            }
            const size_t from = at < 20 ? 0 : at - 20;
            ADD_FAILURE() << "line " << lineNumber << " is not canonical: first difference at byte " << at << "\n  written: ..." << String(line.substr(from, 60)).c_str() << "\n  sorted:  ..."
                          << String(StringView(sorted.c_str(), sorted.size()).substr(from, 60)).c_str();
        }
    }

}  // namespace BECore::Mahjong::Tests
