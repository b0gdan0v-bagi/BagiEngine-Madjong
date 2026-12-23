#include <BECore/Text/Utf8.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/ScoreTestSupport.h>
#include <tests/StringsTestSupport.h>

// The words of the preset `hong-kong` whose table counts fan: the five pages of the rules that stand where the classic's points and doubles
// are, built from the table's own rows. The fan and the points are written out here, never read from the preset file.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kFirstFanPage = 7;
        constexpr int kTablePage = 7;
        constexpr int kRowsPage = 8;
        constexpr int kShapePage = 9;
        constexpr int kMorePage = 10;
        constexpr int kPaymentsPage = 11;
        constexpr int kHandEndPage = 6;

        UIStrings& OwnWords() {
            static UIStrings strings;
            static UIStrings& loaded = LoadShippedWords(strings);
            return loaded;
        }

        struct ListedRow {
            ScoreKind kind;
            int fan;
            bool limit;
        };

        // The list of docs/rules-hong-kong.md as the table holds it: the net values of the rows, the limit rows by their score.
        constexpr ListedRow kList[] = {
            {ScoreKind::WinTileFromWall, 1, false}, {ScoreKind::DragonSet, 1, false},          {ScoreKind::OwnWindSet, 1, false},
            {ScoreKind::RoundWindSet, 1, false},    {ScoreKind::OneSuitWithHonours, 3, false}, {ScoreKind::OneSuitNoHonours, 7, false},
            {ScoreKind::OwnBonus, 1, false},        {ScoreKind::FullyConcealed, 1, false},     {ScoreKind::CommonHand, 1, false},
            {ScoreKind::OnlyPungs, 3, false},       {ScoreKind::LittleThreeDragons, 3, false}, {ScoreKind::LittleFourWinds, 3, false},
            {ScoreKind::BigThreeDragons, 5, false}, {ScoreKind::BigFourWinds, 13, false},      {ScoreKind::MixedOrphans, 1, false},
            {ScoreKind::HonoursOnly, 7, false},     {ScoreKind::TerminalsOnly, 7, false},      {ScoreKind::FourConcealedPungs, 6, false},
            {ScoreKind::FourKongs, 13, false},      {ScoreKind::NineGates, 2, false},          {ScoreKind::LooseTile, 1, false},
            {ScoreKind::LastTile, 1, false},        {ScoreKind::RobbedKong, 1, false},         {ScoreKind::FlowerSet, 1, false},
            {ScoreKind::NoBonus, 1, false},         {ScoreKind::SevenPairsHonours, 10, true},  {ScoreKind::SevenPairsOneSuit, 11, true},
            {ScoreKind::ThirteenOrphans, 13, true},
        };

        /// The row of `kList` for `kind`; a kind the list lacks fails the case.
        ListedRow ListedOf(ScoreKind kind) {
            const auto found = eastl::find_if(std::begin(kList), std::end(kList), [kind](const ListedRow& row) { return row.kind == kind; });
            EXPECT_NE(found, std::end(kList)) << EnumUtils<ScoreKind>::ToString(kind).data();
            return found == std::end(kList) ? ListedRow{kind, 0, false} : *found;
        }

        /// The item a page shows for `row`: a limit row is marked.
        String FanItemOf(const UIStrings& strings, const ListedRow& row) {
            const String item = ScoreLineText(strings, ScoreLine{row.kind, Tile{}, 0, row.fan}, false, ScoreUnit::Fan);
            return row.limit ? Format("{} *", item) : item;
        }

        /// How many items of the pages 8 to 10 are `text`.
        int ListedOnTheRowPages(const UIStrings& strings, const MahjongSettings& settings, const String& text) {
            int count = 0;
            for (const int page : {kRowsPage, kShapePage, kMorePage}) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                count += static_cast<int>(eastl::count(content.items.begin(), content.items.end(), text));
            }
            return count;
        }

    }  // namespace

    TEST(HongKongWordsTest, TheFanTableIsThePageOfItsOwnFromTheMinimumToTheCap) {
        const MahjongSettings settings = HongKongSettings();
        const RulesPage english = FormatRulesPage(ShippedWords(), settings, kTablePage);
        EXPECT_STREQ(english.title.c_str(), "Fan");
        const Vector<String> expected{"3 fan: 8 points",  "4 fan: 16 points",   "5 fan: 24 points",   "6 fan: 32 points",   "7 fan: 48 points",          "8 fan: 64 points",
                                      "9 fan: 96 points", "10 fan: 128 points", "11 fan: 192 points", "12 fan: 256 points", "13 fan or more: 384 points"};
        EXPECT_EQ(english.items, expected);
        const RulesPage russian = FormatRulesPage(ShippedWords("ru"_intern), settings, kTablePage);
        ASSERT_EQ(russian.items.size(), expected.size());
        EXPECT_STREQ(russian.items.front().c_str(), "3 фан: 8 очк.");
        EXPECT_STREQ(russian.items.back().c_str(), "13 фан и больше: 384 очк.");
    }

    TEST(HongKongWordsTest, TheQuestionsAboutTheTableAnswerThePresetsNumbers) {
        const RuleSet& rules = HongKongSettings().rules;
        EXPECT_EQ(ScoreUnitOf(rules), ScoreUnit::Fan);
        EXPECT_EQ(MinimumFanOf(rules), 3);
        EXPECT_EQ(CapFanOf(rules), 13);
        const Optional<PaymentMultiples> multiples = PaymentMultiplesOf(rules);
        ASSERT_TRUE(multiples.has_value());
        EXPECT_EQ(multiples->selfDraw, 1);
        EXPECT_EQ(multiples->discarder, 2);
        EXPECT_EQ(multiples->discardOthers, 0);
        EXPECT_FALSE(PaymentMultiplesOf(MahjongSettings{}.rules).has_value()) << "the classic's table is no table in fan";
    }

    TEST(HongKongWordsTest, TheRowsOfTheTableAreTheListOfTheDocsAndNothingElse) {
        const Vector<FanRow> rows = FanRowsOf(HongKongSettings().rules);
        EXPECT_EQ(rows.size(), std::size(kList));
        for (const ListedRow& listed : kList) {
            const auto found = eastl::find_if(rows.begin(), rows.end(), [&](const FanRow& row) { return row.kind == listed.kind; });
            ASSERT_NE(found, rows.end()) << EnumUtils<ScoreKind>::ToString(listed.kind).data();
            EXPECT_EQ(found->fan, listed.fan) << EnumUtils<ScoreKind>::ToString(listed.kind).data();
            EXPECT_EQ(found->limit, listed.limit) << EnumUtils<ScoreKind>::ToString(listed.kind).data();
        }
    }

    TEST(HongKongWordsTest, EveryRowOfTheTableIsListedOnceOnThePagesOfRowsInBothLanguages) {
        const MahjongSettings settings = HongKongSettings();
        for (const char* language : {"en", "ru"}) {
            const UIStrings& strings = ShippedWords(PoolString::Intern(language));
            SCOPED_TRACE(language);
            for (const ListedRow& listed : kList) {
                const String text = FanItemOf(strings, listed);
                EXPECT_EQ(ListedOnTheRowPages(strings, settings, text), 1) << text.c_str();
            }
            size_t items = 0;
            for (const int page : {kRowsPage, kShapePage, kMorePage}) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                items += content.items.size();
                for (const String& item : content.items) {
                    EXPECT_EQ(item.find(": x"), String::npos) << "no multiplier of the classic: " << item.c_str();
                }
            }
            EXPECT_EQ(items, std::size(kList));
        }
    }

    TEST(HongKongWordsTest, ThePatternsAreInOrderOfFanAcrossTheTwoPages) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings settings = HongKongSettings();
        Vector<String> shown = FormatRulesPage(strings, settings, kShapePage).items;
        const RulesPage more = FormatRulesPage(strings, settings, kMorePage);
        shown.insert(shown.end(), more.items.begin(), more.items.end());
        ASSERT_EQ(shown.size(), 16u) << "the shape rows and the three limit rows";
        EXPECT_STREQ(shown.front().c_str(), "Fully concealed: 1 fan") << "the first of the 1 fan rows in the table's order";
        // Within 13 fan the table's order: the shape rows, then the limit rows
        EXPECT_EQ(shown[shown.size() - 3], FanItemOf(strings, ListedOf(ScoreKind::BigFourWinds)));
        EXPECT_EQ(shown[shown.size() - 2], FanItemOf(strings, ListedOf(ScoreKind::FourKongs)));
        EXPECT_EQ(shown.back(), FanItemOf(strings, ListedOf(ScoreKind::ThirteenOrphans)));
        EXPECT_STREQ(shown[shown.size() - 2].c_str(), "Four kongs: 13 fan");
        EXPECT_STREQ(shown.back().c_str(), "Thirteen orphans: 13 fan *");
    }

    TEST(HongKongWordsTest, TheScoreOfAHandListsEachOfItsLinesOnThePages) {
        const MahjongSettings settings = HongKongSettings();
        ScoreInput input = MakeWinnerInput("2p 2p 2p 3p 3p 3p Rd Rd Rd 5p 5p 5p 9p 9p", "9p", WinSource::Discard);
        input.hand.bonus = ParseTiles("F4").value();
        input.rules = settings.rules;
        const ScoreBreakdown breakdown = ScoreSeat(input);
        ASSERT_FALSE(breakdown.lines.empty());
        for (const char* language : {"en", "ru"}) {
            const UIStrings& strings = ShippedWords(PoolString::Intern(language));
            for (const ScoreLine& line : breakdown.lines) {
                const String text = FanItemOf(strings, ListedRow{line.kind, line.doubles, ListedOf(line.kind).limit});
                EXPECT_EQ(ListedOnTheRowPages(strings, settings, text), 1) << language << ": " << text.c_str();
            }
        }
    }

    TEST(HongKongWordsTest, ThePaymentsPageSaysTheMultiplesTheFormulaGives) {
        const MahjongSettings settings = HongKongSettings();
        const RulesPage english = FormatRulesPage(ShippedWords(), settings, kPaymentsPage);
        ASSERT_GE(english.lines.size(), 3u);
        EXPECT_STREQ(english.lines[0].c_str(), "A self-draw: each of the other three seats pays the winner the points of the table times 1.");
        EXPECT_STREQ(english.lines[1].c_str(), "A win on a discard or on a robbed kong: the seat that gave the tile pays the points of the table times 2; the other two pay nothing.");
        EXPECT_STREQ(english.lines[2].c_str(), "East pays and receives like every other seat.");
    }

    TEST(HongKongWordsTest, TheHandEndPageAsksTheMinimumInFan) {
        const MahjongSettings settings = HongKongSettings();
        const RulesPage english = FormatRulesPage(ShippedWords(), settings, kHandEndPage);
        EXPECT_NE(eastl::find(english.lines.begin(), english.lines.end(), String("A winning hand has to score at least 3 fan; one that scores less cannot win.")), english.lines.end());
        const RulesPage russian = FormatRulesPage(ShippedWords("ru"_intern), settings, kHandEndPage);
        EXPECT_NE(eastl::find(russian.lines.begin(), russian.lines.end(), String("Выигрышная рука должна набрать не меньше 3 фан; с меньшим счётом выиграть нельзя.")), russian.lines.end());
    }

    TEST(HongKongWordsTest, NoPageOfTheRulesCallsFanDoublesInEitherLanguage) {
        const MahjongSettings settings = HongKongSettings();
        for (const char* language : {"en", "ru"}) {
            const UIStrings& strings = ShippedWords(PoolString::Intern(language));
            for (int page = 0; page < RulesPageCount(settings); ++page) {
                const RulesPage content = FormatRulesPage(strings, settings, page);
                String text = content.title;
                for (const String& line : content.lines) {
                    AppendFormat(text, "\n{}", line);
                }
                for (const String& item : content.items) {
                    AppendFormat(text, "\n{}", item);
                }
                EXPECT_EQ(text.find("double"), String::npos) << language << ", page " << page + 1 << ": " << text.c_str();
                EXPECT_EQ(text.find("удвоен"), String::npos) << language << ", page " << page + 1 << ": " << text.c_str();
            }
        }
    }

    TEST(HongKongWordsTest, EveryPageFitsThePlateWithNoMissingWordInBothLanguagesAndAtAnyLimit) {
        UIStrings& strings = OwnWords();
        MahjongSettings lower = HongKongSettings();
        lower.limit = 100;
        MahjongSettings noMinimum = HongKongSettings();
        noMinimum.rules.play.minimumScore = 0;
        for (const MahjongSettings& settings : {HongKongSettings(), lower, noMinimum}) {
            ForEachLanguage(strings, [&](PoolString language) {
                for (int page = kFirstFanPage; page < kFirstFanPage + 5; ++page) {
                    const RulesPage content = FormatRulesPage(strings, settings, page);
                    const String where = Format("{}, page {}, limit {}", language.ToStringView().data(), page + 1, settings.limit);
                    EXPECT_FALSE(content.lines.empty()) << where.c_str();
                    EXPECT_LE(content.lines.size(), static_cast<size_t>(kRulesMaxLines)) << where.c_str();
                    EXPECT_LE(content.items.size(), static_cast<size_t>(kRulesMaxItems)) << where.c_str();
                    EXPECT_LE(PageHeight(content), kRulesInnerHeight) << where.c_str();
                    String text = content.title;
                    for (const String& line : content.lines) {
                        EXPECT_LE(Utf8::CountCodePoints(line), kRulesMaxLineLength) << where.c_str() << ": " << line.c_str();
                        AppendFormat(text, "\n{}", line);
                    }
                    for (const String& item : content.items) {
                        AppendFormat(text, "\n{}", item);
                    }
                    EXPECT_EQ(text.find('{'), String::npos) << where.c_str() << ": " << text.c_str();
                    EXPECT_FALSE(StringView(content.title).starts_with("rules.")) << where.c_str();
                    for (const String& line : content.lines) {
                        EXPECT_FALSE(StringView(line).starts_with("rules.")) << where.c_str() << ": a key is missing, " << line.c_str();
                    }
                }
            });
        }
    }

}  // namespace BECore::Mahjong::Tests
