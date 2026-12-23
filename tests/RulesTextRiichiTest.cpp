#include <BECore/Text/Utf8.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/RulesText.h>
#include <tests/RiichiTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// The cases switch its language, so this table is the file's own.
        UIStrings& OwnWords() {
            static UIStrings strings;
            static UIStrings& loaded = LoadShippedWords(strings);
            return loaded;
        }

        /// The title, the lines and the items of every page of `settings`, a line each.
        String AllPages(const UIStrings& strings, const MahjongSettings& settings) {
            String text;
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                AppendFormat(text, "{}\n", content.title);
                for (const String& line : content.lines) {
                    AppendFormat(text, "{}\n", line);
                }
                for (const String& item : content.items) {
                    AppendFormat(text, "{}\n", item);
                }
            }
            return text;
        }

        bool Says(const String& text, StringView words) {
            return text.find(words.data(), 0, words.size()) != String::npos;
        }

    }  // namespace

    TEST(RulesTextRiichiTest, EveryPageFitsThePlateInBothLanguagesAndLacksNoWord) {
        UIStrings& strings = OwnWords();
        const MahjongSettings settings = RiichiSettings();
        ForEachLanguage(strings, [&](PoolString language) {
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                const String where = Format("{}, page {}", language.ToStringView().data(), page + 1);
                EXPECT_FALSE(content.lines.empty()) << where.c_str();
                EXPECT_LE(content.lines.size(), static_cast<size_t>(kRulesMaxLines)) << where.c_str();
                EXPECT_LE(content.items.size(), static_cast<size_t>(kRulesMaxItems)) << where.c_str();
                EXPECT_LE(PageHeight(content), kRulesInnerHeight) << where.c_str();
                for (const String& line : content.lines) {
                    EXPECT_FALSE(StringView(line.data(), line.size()).starts_with("rules.")) << where.c_str() << ": a key is missing, " << line.c_str();
                    EXPECT_EQ(line.find('{'), String::npos) << where.c_str() << ": " << line.c_str();
                    EXPECT_LE(Utf8::CountCodePoints(line), kRulesMaxLineLength) << where.c_str() << ": " << line.c_str();
                }
            }
        });
    }

    TEST(RulesTextRiichiTest, TheNumbersAreThoseOfTheRulesAndTheButtonsAreNamedAsTheTableShowsThem) {
        const UIStrings& strings = ShippedWords();
        MahjongSettings settings = RiichiSettings();
        settings.rules.callingStake = 1111;
        settings.rules.honbaPayment = 222;
        settings.rules.drawPool = 3333;
        settings.rules.targetScore = 44444;
        settings.rules.handsPerMatch = 12;
        settings.startingScore = 55555;

        const String text = AllPages(strings, settings);

        for (const char* number : {"1111", "222", "666", "3333", "44444", "12 hands", "6 hands", "55555"}) {
            EXPECT_TRUE(Says(text, number)) << number;
        }
        const String declare = WordOf(strings, ButtonKind::Declare);
        const String mahjong = WordOf(strings, ButtonKind::ClaimMahjong);
        EXPECT_TRUE(Says(text, declare)) << declare.c_str();
        EXPECT_TRUE(Says(text, mahjong)) << mahjong.c_str();
    }

    TEST(RulesTextRiichiTest, ATableInHanHasPagesOfItsOwnAndNoRedFiveWithoutThem) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings riichi = RiichiSettings();
        MahjongSettings plain = riichi;
        plain.rules.redFives = false;

        EXPECT_NE(RulesPageCount(riichi), RulesPageCount(MahjongSettings{}));
        EXPECT_NE(RulesPagerText(strings, riichi, 0), RulesPagerText(strings, MahjongSettings{}, 0));
        EXPECT_EQ(FormatRulesPage(strings, plain, 0).lines.size() + 1, FormatRulesPage(strings, riichi, 0).lines.size());
        EXPECT_FALSE(GiveSameRulesPages(riichi, plain));
    }

}  // namespace BECore::Mahjong::Tests
