#pragma once

#include <BECore/Config/XmlConfig.h>
#include <BECore/File/Path.h>
#include <BECore/PoolString/PoolStringMap.h>
#include <BECore/Text/Utf8.h>
#include <BECore/UI/UIStrings.h>
#include <Mahjong/Online/OnlineWords.h>
#include <gtest/gtest.h>

// The shipped string table is read from the source tree: a game's content is not mounted in the test environment.
namespace BECore::Mahjong::Tests {

    inline Path ShippedStringsPath() {
        return Path(__FILE__).Parent().Parent() / "config" / "UIStrings.xml";
    }

    /// Replaces the contents of `strings` by the shipped `config/UIStrings.xml` and returns what `LoadFromXml` complained about (empty when the file is sound).
    inline Vector<String> LoadShippedStrings(UIStrings& strings) {
        strings.Clear();
        auto config = XmlConfig::Create();
        if (!config.LoadFromFile(ShippedStringsPath())) {
            return {String("the file did not load")};
        }
        return strings.LoadFromXml(config.GetRoot());
    }

    /// Loads the shipped table into `strings`, sets `language` and returns the table; a problem is a failure of the case. For a table of
    /// a file's own, one whose language its cases switch.
    inline UIStrings& LoadShippedWords(UIStrings& strings, PoolString language = "en"_intern) {
        EXPECT_TRUE(LoadShippedStrings(strings).empty());
        EXPECT_TRUE(strings.SetLanguage(language));
        return strings;
    }

    /// The shipped table in `language`, one per language for the whole binary: it is shared, so its language is never switched.
    inline const UIStrings& ShippedWords(PoolString language = "en"_intern) {
        static PoolMap<UIStrings> tables;
        const auto [table, added] = tables.try_emplace(language);
        if (added) {
            LoadShippedWords(table->second, language);
        }
        return table->second;
    }

    /// One `<string key text>` of the shipped file.
    struct StringEntry {
        String key;
        String text;
    };

    /// The strings of one `<language>` of the shipped file, in file order.
    struct LanguageEntries {
        String id;
        Vector<StringEntry> entries;
    };

    /// Every language of the shipped `config/UIStrings.xml` with its strings: the table itself cannot list its keys, the parity checks read the file.
    inline Vector<LanguageEntries> ReadShippedEntries() {
        Vector<LanguageEntries> languages;
        auto config = XmlConfig::Create();
        if (!config.LoadFromFile(ShippedStringsPath())) {
            return languages;
        }
        for (const XmlNode language : config.GetRoot().Children()) {
            LanguageEntries one;
            const auto id = language.ParseAttribute<StringView>("id");
            one.id = id ? String(id->data(), id->size()) : String();
            for (const XmlNode string : language.Children()) {
                const auto key = string.ParseAttribute<StringView>("key");
                const auto text = string.ParseAttribute<StringView>("text");
                one.entries.push_back({key ? String(key->data(), key->size()) : String(), text ? String(text->data(), text->size()) : String()});
            }
            languages.push_back(std::move(one));
        }
        return languages;
    }

    /// The names of the `{placeholders}` of a text (a `{#key}` reference is not one).
    inline Set<String> PlaceholderNames(StringView text) {
        Set<String> names;
        size_t at = 0;
        while ((at = text.find('{', at)) != StringView::npos) {
            const size_t close = text.find('}', at);
            if (close == StringView::npos) {
                break;
            }
            const StringView name = text.substr(at + 1, close - at - 1);
            if (!name.empty() && name.find('{') == StringView::npos && name.front() != '#') {
                names.insert(String(name));
            }
            at = close + 1;
        }
        return names;
    }

    /// Sets each language of the table in turn and calls `check(languageId)`; the table gets its language back on every exit. A language
    /// that cannot be set fails the case and is skipped.
    template <typename Check>
    void ForEachLanguage(UIStrings& strings, Check&& check) {
        struct Restore {
            UIStrings& table;
            PoolString language;

            ~Restore() {
                table.SetLanguage(language);
            }
        };
        const Restore restore{strings, strings.GetLanguage()};
        const Vector<PoolString> languages = strings.GetLanguages();
        for (const PoolString language : languages) {
            if (!strings.SetLanguage(language)) {
                ADD_FAILURE() << "the language cannot be set: " << language.ToStringView().data();
                continue;
            }
            check(language);
        }
    }

    /// The longest text of `candidates` by code points (how a line of text is measured in any language, the bytes of Cyrillic are twice as many); the first of equals; empty for none.
    inline String LongestText(const Vector<String>& candidates) {
        String longest;
        size_t most = 0;
        for (const String& candidate : candidates) {
            const size_t length = Utf8::CountCodePoints(candidate);
            if (length > most) {
                most = length;
                longest = candidate;
            }
        }
        return longest;
    }

    /// The text of every notice a client can show in the current language: each known code, an unknown one with a code of its own
    /// and the view that could not be read.
    inline Vector<String> OnlineNoticeTexts(const UIStrings& strings) {
        Vector<String> notices;
        for (const OnlineCodeWord& word : kKnownOnlineCodes) {
            notices.push_back(OnlineNoticeText(strings, word.key));
        }
        notices.push_back(OnlineNoticeText(strings, kOnlineUnknownKey, "too_many_failed_joins"));
        notices.push_back(OnlineNoticeText(strings, kOnlineBadViewKey));
        return notices;
    }

    /// Every line with a newline after it: a list of problems as one failure message.
    inline String JoinedLines(const Vector<String>& lines) {
        String text;
        for (const String& line : lines) {
            text += line + "\n";
        }
        return text;
    }

}  // namespace BECore::Mahjong::Tests
