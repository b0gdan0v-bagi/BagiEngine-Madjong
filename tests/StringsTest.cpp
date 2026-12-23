#include <BECore/File/File.h>
#include <Common/Printers.h>
#include <Common/TestFiles.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/Words.h>
#include <gtest/gtest.h>
#include <tests/ShippedScene.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        Path GameRoot() {
            return Path(__FILE__).Parent().Parent();
        }

        /// The shipped scene with its node files expanded (`ShippedScene.h`).
        String SceneText() {
            return ShippedSceneXml();
        }

        /// The text without each stretch from `open` through the first `close` after the whole of `open`, in one pass: an `open` with no `close` stays.
        String WithoutEnclosed(StringView text, StringView open, StringView close) {
            String rest;
            size_t from = 0;
            for (size_t begin = text.find(open); begin != StringView::npos; begin = text.find(open, from)) {
                const size_t end = text.find(close, begin + open.size());
                if (end == StringView::npos) {
                    break;
                }
                rest.append(text.data() + from, text.data() + begin);
                from = end + close.size();
            }
            rest.append(text.data() + from, text.data() + text.size());
            return rest;
        }

        /// The XML without its comments (which quote attributes as examples).
        String WithoutComments(StringView xml) {
            return WithoutEnclosed(xml, "<!--", "-->");
        }

        /// A text without its `{variable}` and `{#key}` parts.
        String WithoutBraces(StringView text) {
            return WithoutEnclosed(text, "{", "}");
        }

        /// The key of every `{#key}` of the text, in order; a key is not empty and ends at the first `}`.
        Vector<String> ReferencesIn(StringView text) {
            constexpr StringView kOpen = "{#";
            Vector<String> keys;
            size_t open = text.find(kOpen);
            while (open != StringView::npos) {
                const size_t begin = open + kOpen.size();
                const size_t end = text.find('}', begin);
                if (end == StringView::npos) {
                    break;
                }
                const bool empty = end == begin;
                if (!empty) {
                    keys.emplace_back(text.substr(begin, end - begin));
                }
                open = text.find(kOpen, empty ? open + 1 : end + 1);
            }
            return keys;
        }

        bool IsLower(char c) {
            return c >= 'a' && c <= 'z';
        }

        bool IsLetterOrDigit(char c) {
            return IsLower(c) || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        }

        /// The first position at or after `at` whose character `accepts` refuses, else the size of the text.
        size_t SkipWhile(StringView text, size_t at, bool (*accepts)(char)) {
            while (at < text.size() && accepts(text[at])) {
                ++at;
            }
            return at;
        }

        /// The inside of every quoted text of the shape of a key, in order: lower case letters, then one or more `.part` of letters and digits. A quote that opens no key may be followed by one
        /// that does.
        Vector<String> KeyLiteralsIn(StringView text) {
            Vector<String> keys;
            size_t quote = text.find('"');
            while (quote != StringView::npos) {
                const size_t begin = quote + 1;
                size_t end = SkipWhile(text, begin, IsLower);
                bool dotted = false;
                while (end > begin && end + 1 < text.size() && text[end] == '.' && IsLetterOrDigit(text[end + 1])) {
                    end = SkipWhile(text, end + 1, IsLetterOrDigit);
                    dotted = true;
                }
                const bool key = dotted && end < text.size() && text[end] == '"';
                if (key) {
                    keys.emplace_back(text.substr(begin, end - begin));
                }
                quote = text.find('"', key ? end + 1 : begin);
            }
            return keys;
        }

        /// The value of every `text="..."` attribute of the XML, in order; whitespace before the name tells it from `subtext`.
        Vector<String> TextValuesIn(StringView xml) {
            constexpr StringView kOpen = "text=\"";
            constexpr StringView kSpaces = " \t\n\r\v\f";
            Vector<String> values;
            size_t open = xml.find(kOpen);
            while (open != StringView::npos) {
                if (open == 0 || kSpaces.find(xml[open - 1]) == StringView::npos) {
                    open = xml.find(kOpen, open + 1);
                    continue;
                }
                const size_t begin = open + kOpen.size();
                const size_t end = xml.find('"', begin);
                if (end == StringView::npos) {
                    break;
                }
                values.emplace_back(xml.substr(begin, end - begin));
                open = xml.find(kOpen, end + 1);
            }
            return values;
        }

        /// Every key the scene asks for with `{#key}`.
        Set<String> KeysOfTheScene() {
            const Vector<String> references = ReferencesIn(SceneText());
            return Set<String>(references.begin(), references.end());
        }

        /// Every string literal of the sources of the game that has the shape of a key (`area.name`, `area.name.more`): the keys code asks for by name.
        Set<String> KeysNamedInCode() {
            Set<String> keys;
            const Path sources = GameRoot() / "src" / "Mahjong";
            const auto walked = WalkDirectory(sources, WalkMode::Tree, [&](StringView entry, FileKind kind) {
                const StringView extension = PathExtension(entry);
                if (kind != FileKind::File || (extension != ".h" && extension != ".cpp")) {
                    return true;
                }
                for (const String& key : KeyLiteralsIn(BECore::Tests::ReadFile(sources / entry))) {
                    keys.insert(key);
                }
                return true;
            });
            EXPECT_TRUE(walked.has_value()) << "src/Mahjong cannot be listed";
            return keys;
        }

        /// The keys the steps of the tutorial ask for (`config/MahjongTutorial.xml`: a step's `text`, the literal word of an argument with
        /// `key`)
        Set<String> KeysOfTheTutorial() {
            const String xml = WithoutComments(BECore::Tests::ReadFile(GameRoot() / "config" / "MahjongTutorial.xml"));
            Set<String> keys;
            for (const String& key : TextValuesIn(xml)) {
                keys.insert(key);
            }
            constexpr StringView kOpen = "<word value=\"";
            for (size_t open = xml.find(kOpen.data()); open != String::npos; open = xml.find(kOpen.data(), open + 1)) {
                const size_t begin = open + kOpen.size();
                keys.insert(xml.substr(begin, xml.find('"', begin) - begin));
            }
            return keys;
        }

        /// The keys code builds from an enum value: the families that are walked, not named (`wind.<Wind>`, `wind.letter.<Wind>`, `suit.<suit>`, `score.kind.<ScoreKind>`, `button.<ButtonKind>`,
        /// `hint.<ButtonKind>`).
        Set<String> KeysBuiltFromEnums() {
            Set<String> keys;
            for (const Wind wind : EnumUtils<Wind>::Values()) {
                keys.insert(Format("wind.{}", EnumUtils<Wind>::ToString(wind)));
                keys.insert(Format("wind.letter.{}", EnumUtils<Wind>::ToString(wind)));
            }
            for (const TileSuit suit : EnumUtils<TileSuit>::Values()) {
                if (suit != TileSuit::None) {
                    keys.insert(Format("suit.{}", EnumUtils<TileSuit>::ToString(suit)));
                }
            }
            for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
                keys.insert(Format("score.kind.{}", EnumUtils<ScoreKind>::ToString(kind)));
            }
            for (const ButtonKind kind : EnumUtils<ButtonKind>::Values()) {
                keys.insert(Format("button.{}", EnumUtils<ButtonKind>::ToString(kind)));
                keys.insert(String(HintKey(kind, RuleSet{}).data(), HintKey(kind, RuleSet{}).size()));
            }
            // The abortive draws; a drawn wall is the key `handover.drawn` itself
            for (const DrawnKind kind : EnumUtils<DrawnKind>::Values()) {
                if (kind != DrawnKind::Exhaustive) {
                    keys.insert(Format("handover.drawn.{}", EnumUtils<DrawnKind>::ToString(kind)));
                }
            }
            return keys;
        }

        /// A literal of key form that is not a key of the file: a region name, a file name. Exact, or a prefix for a family.
        struct NonKey {
            StringView text;
            bool prefix;
            StringView why;

            bool Matches(const String& literal) const {
                return prefix ? StringView(literal).starts_with(text) : StringView(literal) == text;
            }
        };

        constexpr NonKey kNonKeys[] = {
            {"settings.flowers", false, "the name of a member in the error text of set_state (MahjongSetState.cpp)"},
            {"settings.handsPerMatch", false, "the name of a member in the error text of set_state"},
            {"settings.limit", false, "the name of a member in the error text of set_state"},
            {"settings.replayDrawnHand", false, "the name of a member in the error text of set_state"},
            {"settings.rules", false, "the name of a member in the error text of set_state"},
            {"settings.startingScore", false, "the name of a member in the error text of set_state"},
            {"play.minimumScore", false, "a key of a rules preset file in its error (RulePresets.cpp)"},
            {"table.plate.", true, "the four seat plate regions (TableRegions.h)"},
            {"table.centerPanel", false, "a region name (TableRegions.h)"},
            {"table.wall", false, "a region name"},
            {"table.moveLine", false, "a region name"},
            {"table.hint", false, "a region name"},
            {"table.actions", false, "a region name"},
            {"table.waiting", false, "a region name"},
            {"table.hintButton", false, "a region name"},
            {"table.advice", false, "a region name"},
            {"table.counters", false, "a region name"},
            {"table.furiten", false, "a region name"},
            {"upload.txt", false, "the file name of the tester's choice (UploadPrefs.h)"},
            {"ground.", true, "the region names of the marks under the tiles (MahjongTableGroundComponent.cpp)"},
        };

        /// The literals of key form that name no key of the file and are no listed non-key.
        Vector<String> MissingKeys(const Set<String>& named, const Set<String>& inTheFile, Span<const NonKey> nonKeys) {
            Vector<String> missing;
            for (const String& key : named) {
                const bool listed = std::any_of(nonKeys.begin(), nonKeys.end(), [&](const NonKey& nonKey) { return nonKey.Matches(key); });
                if (!listed && !inTheFile.contains(key)) {
                    missing.push_back(key);
                }
            }
            return missing;
        }

        UIStrings MakeTable() {
            UIStrings strings;
            strings.Set("en"_intern, "greeting", "Hello, {name}!");
            strings.Set("en"_intern, "only.en", "English only");
            strings.Set("ru"_intern, "greeting", "Привет, {name}!");
            return strings;
        }

    }  // namespace

    TEST(StringsTest, TheShippedFileLoadsWithNoProblems) {
        UIStrings strings;
        const Vector<String> problems = LoadShippedStrings(strings);

        EXPECT_TRUE(problems.empty()) << (problems.empty() ? "" : problems[0].c_str());
    }

    TEST(StringsTest, EnglishAndRussianAndEnglishIsTheDefault) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());

        ASSERT_EQ(strings.GetLanguages().size(), 2u);
        EXPECT_TRUE(strings.HasLanguage("en"_intern));
        EXPECT_TRUE(strings.HasLanguage("ru"_intern));
        EXPECT_EQ(strings.GetDefaultLanguage(), "en"_intern);
        EXPECT_EQ(strings.GetLanguage(), "en"_intern);
    }

    TEST(StringsTest, EachLanguageIsWrittenInItself) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());

        ForEachLanguage(strings, [&](PoolString) {
            EXPECT_EQ(Tr(strings, "lang.en"), "English");
            EXPECT_EQ(Tr(strings, "lang.ru"), "Русский");
        });
    }

    TEST(StringsTest, BothLanguagesHaveTheSameKeysAndThePlaceholdersOfEachKey) {
        const Vector<LanguageEntries> languages = ReadShippedEntries();
        ASSERT_EQ(languages.size(), 2u);
        const LanguageEntries& base = languages[0];

        for (const LanguageEntries& other : languages) {
            Map<String, String> byKey;
            for (const StringEntry& entry : other.entries) {
                EXPECT_TRUE(byKey.emplace(entry.key, entry.text).second) << other.id << ": the key " << entry.key << " is there twice";
            }
            for (const StringEntry& entry : base.entries) {
                const auto found = byKey.find(entry.key);
                ASSERT_NE(found, byKey.end()) << other.id << " lacks " << entry.key;
                EXPECT_EQ(PlaceholderNames(found->second), PlaceholderNames(entry.text)) << other.id << ": the placeholders of " << entry.key;
            }
            EXPECT_EQ(other.entries.size(), base.entries.size()) << other.id << " has keys " << base.id << " has not";
        }
    }

    TEST(StringsTest, NoKeyIsEmptyAndNoValueIsEmpty) {
        for (const LanguageEntries& language : ReadShippedEntries()) {
            for (const StringEntry& entry : language.entries) {
                EXPECT_FALSE(entry.key.empty()) << language.id;
                EXPECT_FALSE(entry.text.empty()) << language.id << ": " << entry.key;
            }
        }
    }

    TEST(StringsTest, EveryReferenceOfTheSceneIsInBothLanguages) {
        const String text = SceneText();
        ASSERT_FALSE(text.empty()) << ShippedSceneConfig().CStr();
        // Looked up in the entries of each language: `Find` falls back to the default language and would hide a missing translation
        Map<String, Set<String>> keysOf;
        for (const LanguageEntries& language : ReadShippedEntries()) {
            for (const StringEntry& entry : language.entries) {
                keysOf[language.id].insert(entry.key);
            }
        }
        ASSERT_FALSE(keysOf.empty());

        const Vector<String> references = ReferencesIn(text);
        for (const String& key : references) {
            for (const auto& [language, keys] : keysOf) {
                EXPECT_TRUE(keys.contains(key)) << "{#" << key << "} of the scene is missing in " << language;
            }
        }
        EXPECT_FALSE(references.empty());
    }

    TEST(StringsTest, EveryKeyOfTheFileIsUsedByTheSceneOrByCode) {
        const Set<String> scene = KeysOfTheScene();
        const Set<String> named = KeysNamedInCode();
        const Set<String> walked = KeysBuiltFromEnums();
        const Set<String> tutorial = KeysOfTheTutorial();
        ASSERT_FALSE(scene.empty());
        ASSERT_FALSE(named.empty());
        ASSERT_FALSE(walked.empty());
        ASSERT_GT(tutorial.size(), 2u);

        Set<String> inTheFile;
        for (const LanguageEntries& language : ReadShippedEntries()) {
            for (const StringEntry& entry : language.entries) {
                inTheFile.insert(entry.key);
                EXPECT_TRUE(scene.contains(entry.key) || named.contains(entry.key) || walked.contains(entry.key) || tutorial.contains(entry.key))
                    << language.id << ": " << entry.key << " is used by nobody";
            }
        }
        for (const String& key : tutorial) {
            EXPECT_TRUE(inTheFile.contains(key)) << "the tutorial asks for the key " << key << " and the file has no text for it";
        }
        for (const String& key : walked) {
            EXPECT_TRUE(inTheFile.contains(key)) << "code builds the key " << key << " and the file has no text for it";
        }
        for (const String& key : MissingKeys(named, inTheFile, kNonKeys)) {
            ADD_FAILURE() << "code names " << key << ": the file has no such key (if it is not a key, list it in kNonKeys with the reason)";
        }
        for (const NonKey& nonKey : kNonKeys) {
            EXPECT_TRUE(std::any_of(named.begin(), named.end(), [&](const String& key) { return nonKey.Matches(key); }))
                << "kNonKeys lists " << String(nonKey.text) << " and no source names it any more";
        }
    }

    TEST(StringsTest, ALiteralThatIsNoKeyOfTheFileIsReportedUnlessItIsAListedNonKey) {
        const Set<String> inTheFile{"hints.known", "setup.close"};
        const Set<String> named{"hints.known", "hints.noSuchKey", "online.gone", "region.one", "region.two.deep", "file.txt"};
        const NonKey nonKeys[] = {
            {"file.txt", false, "a file name"},
            {"region.", true, "a family"},
        };

        const Vector<String> missing = MissingKeys(named, inTheFile, nonKeys);

        EXPECT_EQ(missing, (Vector<String>{"hints.noSuchKey", "online.gone"})) << "a key of the file and a listed non-key (exact or by prefix) pass";
        EXPECT_TRUE(MissingKeys(named, inTheFile, {}).size() == 5u) << "with no list every literal outside the file is missing";
        EXPECT_TRUE(MissingKeys({}, inTheFile, nonKeys).empty());
    }

    TEST(StringsTest, NoTextOfTheSceneIsAPlainWord) {
        const String scene = WithoutComments(SceneText());
        ASSERT_FALSE(scene.empty());

        // A `text` is empty, a `{variable}`, a `{#key}`, or a mix of those with signs and spaces: no letter outside the braces
        const Vector<String> texts = TextValuesIn(scene);
        for (const String& text : texts) {
            const String outside = WithoutBraces(text);
            const bool word = std::any_of(outside.begin(), outside.end(), [](unsigned char c) { return std::isalpha(c) != 0 || c >= 0x80; });
            EXPECT_FALSE(word) << "text=\"" << text << "\" holds a word that belongs in config/UIStrings.xml";
        }
        EXPECT_GT(texts.size(), 50u);
    }

    TEST(StringsTest, TrFindsTheTextOfTheCurrentLanguageElseTheDefaultElseTheKey) {
        UIStrings strings = MakeTable();

        EXPECT_EQ(Tr(strings, "only.en"), "English only");
        EXPECT_EQ(Tr(strings, "no.such.key"), "no.such.key");

        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        EXPECT_EQ(Tr(strings, "greeting"), "Привет, {name}!");
        EXPECT_EQ(Tr(strings, "only.en"), "English only");
        EXPECT_EQ(Tr(strings, "no.such.key"), "no.such.key");
    }

    TEST(StringsTest, TrSubstitutesThePlaceholdersAndRussianComesOutAsUtf8) {
        UIStrings strings = MakeTable();

        EXPECT_EQ(Tr(strings, "greeting", {{"name", "Anna"}}), "Hello, Anna!");
        ASSERT_TRUE(strings.SetLanguage("ru"_intern));
        EXPECT_EQ(Tr(strings, "greeting", {{"name", "Анна"}}), "Привет, Анна!");
        EXPECT_EQ(Tr(strings, "greeting", {{"name", "x"}}).size(), String("Привет, x!").size());  // bytes, not characters
        EXPECT_EQ(Tr(strings, "no.such.key", {{"name", "x"}}), "no.such.key");
    }

    TEST(StringsTest, SubstReplacesEveryPlaceholderAndLeavesTheRestAsWritten) {
        EXPECT_EQ(Subst("Seat {n} ({wind})", {{"n", "2"}, {"wind", "South"}}), "Seat 2 (South)");
        EXPECT_EQ(Subst("{a}{a}-{b}", {{"a", "1"}, {"b", "2"}}), "11-2");
        EXPECT_EQ(Subst("{unknown} and {n}", {{"n", "2"}}), "{unknown} and 2");
        EXPECT_EQ(Subst("no placeholders", {}), "no placeholders");
        EXPECT_EQ(Subst("", {{"n", "2"}}), "");
        EXPECT_EQ(Subst("open { and {n}", {{"n", "2"}}), "open { and 2");
        EXPECT_EQ(Subst("unclosed {n", {{"n", "2"}}), "unclosed {n");
        EXPECT_EQ(Subst("{}", {{"", "empty"}}), "empty");
        EXPECT_EQ(Subst("{n}", {{"n", "{n}"}}), "{n}");  // a value is not expanded again
    }

    TEST(StringsTest, PlaceholderNamesFindsTheNamesAndSkipsReferences) {
        EXPECT_EQ((PlaceholderNames("Seat {n} ({wind}) {#key} {n}")), (Set<String>{"n", "wind"}));
        EXPECT_TRUE(PlaceholderNames("plain").empty());
    }

    TEST(StringsTest, WithoutCommentsRemovesEachCommentThroughItsFirstEndInOnePass) {
        EXPECT_EQ(WithoutComments("<a b=\"-->\"/>"), "<a b=\"-->\"/>");
        EXPECT_EQ(WithoutComments(""), "");
        EXPECT_EQ(WithoutComments("a<!-- x -->b<!-- y -->c"), "abc");
        EXPECT_EQ(WithoutComments("a<!--\n x\r\n-->b"), "ab");
        EXPECT_EQ(WithoutComments("a<!-- x <!-- y --> z -->b"), "a z -->b") << "comments do not nest";
        EXPECT_EQ(WithoutComments("a<!---->b"), "ab");
        EXPECT_EQ(WithoutComments("a<!-->b"), "a<!-->b") << "the end shares no hyphen with the start";
        EXPECT_EQ(WithoutComments("a<!--->b"), "a<!--->b");
        EXPECT_EQ(WithoutComments("a<!-- x -->b<!-- y"), "ab<!-- y");
        EXPECT_EQ(WithoutComments("<!<!-- x -->-- y -->"), "<!-- y -->") << "what the removal joins stays";
    }

    TEST(StringsTest, ReferencesInYieldsTheKeyOfEveryReference) {
        EXPECT_EQ(ReferencesIn("{#score.kind.Pung}"), (Vector<String>{"score.kind.Pung"}));
        EXPECT_EQ(ReferencesIn("{#a.b}: {n}"), (Vector<String>{"a.b"}));
        EXPECT_EQ(ReferencesIn("{n}: {#a.b}"), (Vector<String>{"a.b"}));
        EXPECT_EQ(ReferencesIn("{#a}{#b}"), (Vector<String>{"a", "b"}));
        EXPECT_TRUE(ReferencesIn("{#}").empty());
        EXPECT_EQ(ReferencesIn("{#} {#a}"), (Vector<String>{"a"}));
        EXPECT_EQ(ReferencesIn("{#a{#b}"), (Vector<String>{"a{#b"}));
        EXPECT_EQ(ReferencesIn("{##\n}"), (Vector<String>{"#\n"}));
        EXPECT_EQ(ReferencesIn("{{#a}}"), (Vector<String>{"a"}));
        EXPECT_TRUE(ReferencesIn("{#a").empty());
        EXPECT_TRUE(ReferencesIn("{a} # } {").empty());
    }

    TEST(StringsTest, KeyLiteralsInYieldsTheQuotedTextsOfTheShapeOfAKey) {
        EXPECT_EQ(KeyLiteralsIn(R"(f("a.b", "wind.letter.East", "a.1");)"), (Vector<String>{"a.b", "wind.letter.East", "a.1"}));
        for (const StringView other :
             {R"("ab")", R"("A.b")", R"("a1.b")", R"("a..b")", R"("a.b.")", R"(".b")", R"("a_b.c")", R"("a.b_c")", R"("a.b c")", R"("a.b)", R"("a.)", R"("say \"a.b\" now")"}) {
            EXPECT_TRUE(KeyLiteralsIn(other).empty()) << String(other);
        }
        EXPECT_EQ(KeyLiteralsIn(R"("a.b"c.d")"), (Vector<String>{"a.b"})) << "the quote that closes a key opens no other";
        EXPECT_EQ(KeyLiteralsIn(R"("x"a.b")"), (Vector<String>{"a.b"}));
    }

    TEST(StringsTest, TextValuesInYieldsTheValuesOfTheTextAttributes) {
        EXPECT_EQ(TextValuesIn("<a text=\"1\"\ttext=\"2\"\ntext=\"{n} 3\"/>"), (Vector<String>{"1", "2", "{n} 3"}));
        EXPECT_EQ(TextValuesIn("\rtext=\"1\"\vtext=\"2\"\ftext=\"3\""), (Vector<String>{"1", "2", "3"}));
        EXPECT_EQ(TextValuesIn("<a text=\"\"/>"), (Vector<String>{""}));
        for (const StringView other : {R"(text="x")", R"(<a subtext="x"/>)", R"(<text="x")", R"(<a text = "x"/>)", R"(<a text='x'/>)", R"(<a text="x)"}) {
            EXPECT_TRUE(TextValuesIn(other).empty()) << String(other);
        }
        EXPECT_EQ(TextValuesIn(R"(<a text=" text=" b="1"/>)"), (Vector<String>{" text="}));
        EXPECT_EQ(TextValuesIn(R"(<a subtext="x" text="y"/>)"), (Vector<String>{"y"}));
    }

    TEST(StringsTest, WithoutBracesRemovesEachBraceThroughTheFirstClosingOne) {
        EXPECT_EQ(WithoutBraces("{#a.b} - {n}"), " - ");
        EXPECT_EQ(WithoutBraces("a{}b"), "ab");
        EXPECT_EQ(WithoutBraces("{a{b}c}"), "c}");
        EXPECT_EQ(WithoutBraces("{n} open {"), " open {");
        EXPECT_EQ(WithoutBraces("close } {n}"), "close } ");
        EXPECT_EQ(WithoutBraces("{a"), "{a");
    }

}  // namespace BECore::Mahjong::Tests
