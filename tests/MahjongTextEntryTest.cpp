#include <Common/Printers.h>
#include <Mahjong/Online/TextEntry.h>
#include <Rooms/RoomLimits.h>
#include <gtest/gtest.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        void TypeAll(TextEntry& entry, std::initializer_list<const char*> characters) {
            for (const char* character : characters) {
                entry.Append(character);
            }
        }

        constexpr const char* kYa = "\xD0\xAF";       // Я, 2 bytes
        constexpr const char* kA = "\xD0\x90";        // А
        constexpr const char* kYoLower = "\xD1\x91";  // ё

    }  // namespace

    TEST(MahjongTextEntry, ACodeAcceptsOnlyItsAlphabetFoldsCaseAndStopsAtFive) {
        TextEntry code(TextEntry::Kind::Code);
        EXPECT_FALSE(code.Append("I"));
        EXPECT_FALSE(code.Append("O"));
        EXPECT_FALSE(code.Append("0"));
        EXPECT_FALSE(code.Append("1"));
        EXPECT_FALSE(code.Append("-"));
        EXPECT_FALSE(code.Append(" "));
        EXPECT_FALSE(code.Append(""));
        EXPECT_FALSE(code.Append("AB"));
        EXPECT_FALSE(code.Append(kYa));
        EXPECT_TRUE(code.Text().empty());

        TypeAll(code, {"a", "B", "c", "2", "k"});
        EXPECT_EQ(String(code.Text()), "ABC2K");
        EXPECT_TRUE(code.IsComplete());
        EXPECT_FALSE(code.Append("D"));
        EXPECT_EQ(String(code.Text()), "ABC2K");
    }

    TEST(MahjongTextEntry, ANameStopsAt24BytesAndNeverCutsACharacter) {
        TextEntry name(TextEntry::Kind::Name);
        for (int i = 0; i < 12; ++i) {
            EXPECT_TRUE(name.Append(kYa));
        }
        EXPECT_EQ(name.Text().size(), RoomLimits::kMaxNameBytes);
        EXPECT_FALSE(name.Append(kYa));
        EXPECT_FALSE(name.Append("a"));
        EXPECT_EQ(name.Text().size(), RoomLimits::kMaxNameBytes);

        // 23 bytes: a one-byte character fits, a two-byte one does not
        name.Clear();
        for (int i = 0; i < 11; ++i) {
            name.Append(kYa);
        }
        name.Append("x");
        EXPECT_EQ(name.Text().size(), 23u);
        EXPECT_FALSE(name.Append(kYa));
        EXPECT_EQ(name.Text().size(), 23u);
        EXPECT_TRUE(name.Append("y"));
        EXPECT_EQ(name.Text().size(), RoomLimits::kMaxNameBytes);
    }

    TEST(MahjongTextEntry, ANameKeepsTheCaseTakesBothAlphabetsAndRefusesTheRest) {
        TextEntry name(TextEntry::Kind::Name);
        TypeAll(name, {"a", "B", " ", "7", kYa, kYoLower});
        EXPECT_EQ(String(name.Text()), Format("aB 7{}{}", kYa, kYoLower));
        const String before = String(name.Text());
        for (const char* refused : {"!", "-", "\n", "\xC3\xA9" /* é */, "\xE2\x82\xAC" /* euro */, "ab", "\xFF"}) {
            EXPECT_FALSE(name.Append(refused)) << refused;
        }
        EXPECT_EQ(String(name.Text()), before);
    }

    TEST(MahjongTextEntry, IsCompleteFollowsTheLimitsOfTheServer) {
        TextEntry name(TextEntry::Kind::Name);
        EXPECT_FALSE(name.IsComplete());
        name.Append(" ");
        EXPECT_FALSE(name.IsComplete()) << "only a space is no name";
        name.Append("a");
        EXPECT_TRUE(name.IsComplete());

        TextEntry code(TextEntry::Kind::Code);
        TypeAll(code, {"A", "B", "C", "D"});
        EXPECT_FALSE(code.IsComplete());
        code.Append("E");
        EXPECT_TRUE(code.IsComplete());
        code.Clear();
        EXPECT_FALSE(code.IsComplete());
    }

    TEST(MahjongTextEntry, ReplaceTakesAWholeTextOrNothing) {
        TextEntry name(TextEntry::Kind::Name);
        name.Append("a");
        EXPECT_TRUE(name.Replace(String("Bob ").append(kYa).c_str()));
        EXPECT_EQ(String(name.Text()), Format("Bob {}", kYa));
        EXPECT_FALSE(name.Replace("Bob!"));
        EXPECT_FALSE(name.Replace("a very long name that passes the limit"));
        EXPECT_EQ(String(name.Text()), Format("Bob {}", kYa));
        EXPECT_TRUE(name.Replace(""));
        EXPECT_TRUE(name.Text().empty());

        TextEntry code(TextEntry::Kind::Code);
        EXPECT_TRUE(code.Replace("abcde"));
        EXPECT_EQ(String(code.Text()), "ABCDE");
        EXPECT_FALSE(code.Replace("ABCDEF"));
        EXPECT_EQ(String(code.Text()), "ABCDE");
    }

    namespace {

        /// "refused" for nothing
        String Cleaned(StringView text) {
            const Optional<String> code = TextEntry::CleanRoomCode(text);
            return code ? String(*code) : String("<refused>");
        }

    }  // namespace

    TEST(MahjongTextEntry, APastedTextThatIsACodeGivesItInUpperCaseCutToTheLength) {
        struct Case {
            const char* text;
            const char* code;
        };
        const Case cases[] = {
            {"AB3K9", "AB3K9"},       {"  ab3k9 ", "AB3K9"}, {"ab3k9\n", "AB3K9"}, {"\tab3k9\r\n", "AB3K9"}, {"ab3-k9", "AB3K9"}, {"AB3 K9", "AB3K9"}, {"ab3k9xyz", "AB3K9"},  // a long token is cut
            {"ab3k9 hands", "AB3K9"},  // all of it is made of the code's letters
            {"2345678", "23456"},
        };
        for (const Case& test : cases) {
            EXPECT_EQ(Cleaned(test.text), test.code) << test.text;
        }
    }

    TEST(MahjongTextEntry, APastedInviteLineGivesTheOneWordThatCanBeACode) {
        EXPECT_EQ(Cleaned("Join my mahjong room ab3k9, please"), "AB3K9");
        EXPECT_EQ(Cleaned("room: AB3K9"), "AB3K9");
        EXPECT_EQ(Cleaned("example.test/play?room=ab3k9&x=1"), "AB3K9");
        EXPECT_EQ(Cleaned("https://example.test/play?room=ab3k9"), "<refused>") << "\"https\" is a candidate too";
        // "hands" is made of the code's letters too: two candidates are never guessed
        EXPECT_EQ(Cleaned("Join my mahjong room ab3k9, I deal hands"), "<refused>");
        EXPECT_EQ(Cleaned("Join the room, please"), "<refused>") << "no candidate";
        // words of another length, and a word with a letter the alphabet lacks (I, O, 0, 1)
        EXPECT_EQ(Cleaned("room ab3k90, ok"), "<refused>");
        EXPECT_EQ(Cleaned("room ab3o9, ok"), "<refused>");
    }

    TEST(MahjongTextEntry, APastedTextThatIsNoCodeIsRefused) {
        for (const char* text : {"", " ", "ab3", "ab3 k", "---", "!!!", "ab3k", "\xD0\x90\xD0\x91\xD0\x92\xD0\x93\xD0\x94", "room \xD0\x90\xD0\x91\xD0\x92\xD0\x93\xD0\x94"}) {
            EXPECT_EQ(Cleaned(text), "<refused>") << text;
        }
        // the code letters I, O, 0 and 1 do not exist, with or without company
        EXPECT_EQ(Cleaned("io01x"), "<refused>");
    }

    TEST(MahjongTextEntry, APastedTextOverTheLimitIsNotScanned) {
        const String limit(TextEntry::kMaxPasteBytes, 'a');
        EXPECT_EQ(Cleaned(limit), "AAAAA") << "the limit itself is read";
        const String over(TextEntry::kMaxPasteBytes + 1, 'a');
        EXPECT_EQ(Cleaned(over), "<refused>");
        const String spaces(TextEntry::kMaxPasteBytes + 1, ' ');
        EXPECT_EQ(Cleaned((spaces + "ab3k9").c_str()), "<refused>");
    }

    TEST(MahjongTextEntry, ACleanedCodeIsOneTheFieldTakes) {
        TextEntry field(TextEntry::Kind::Code);
        const Optional<String> code = TextEntry::CleanRoomCode("ab3-k9");
        ASSERT_TRUE(code.has_value());
        EXPECT_TRUE(field.Replace(*code));
        EXPECT_TRUE(field.IsComplete());
    }

    TEST(MahjongTextEntry, TheDefaultNameIsAWordOfTheLanguageThatAServerAccepts) {
        UIStrings strings;
        ASSERT_TRUE(LoadShippedStrings(strings).empty());
        ForEachLanguage(strings, [&](PoolString language) {
            TextEntry name(TextEntry::Kind::Name);
            EXPECT_TRUE(name.Replace(TextEntry::DefaultName(strings))) << language.ToStringView().data();
            EXPECT_TRUE(name.IsComplete()) << language.ToStringView().data();
        });
        ASSERT_TRUE(strings.SetLanguage("en"_intern));
        EXPECT_NE(TextEntry::DefaultName(strings), "online.name.default");
    }

}  // namespace BECore::Mahjong::Tests
