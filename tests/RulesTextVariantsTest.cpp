#include <BECore/Text/Utf8.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/ActionButtons.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>
#include <tests/HandTestSupport.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/StringsTestSupport.h>

namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kTilesPage = 0;
        constexpr int kTurnPage = 2;
        constexpr int kClaimsPage = 3;
        constexpr int kKongsPage = 4;
        constexpr int kCallingPage = 5;
        constexpr int kHandEndPage = 6;
        constexpr int kPointsPage = 7;
        constexpr int kDoublesPage = 8;
        constexpr int kWinnerPage = 9;
        constexpr int kLimitPage = 10;
        constexpr int kPaymentsPage = 11;
        constexpr int kMatchPage = 12;

        /// The cases switch its language, so this table is the file's own.
        UIStrings& OwnWords() {
            static UIStrings strings;
            static UIStrings& loaded = LoadShippedWords(strings);
            return loaded;
        }

        struct Case {
            String name;
            MahjongSettings settings;
        };

        template <typename Change>
        MahjongSettings With(Change&& change) {
            MahjongSettings settings;
            change(settings);
            return settings;
        }

        constexpr bool LimitHandRules::* kLimitSwitches[] = {
            &LimitHandRules::concealedPungsOneSuit, &LimitHandRules::honoursOnly,      &LimitHandRules::terminalsOnly, &LimitHandRules::allGreen,  &LimitHandRules::sevenPairsHonours,
            &LimitHandRules::sevenPairsOneSuit,     &LimitHandRules::bigThreeDragons,  &LimitHandRules::bigFourWinds,  &LimitHandRules::fourKongs, &LimitHandRules::thirteenOrphans,
            &LimitHandRules::lastTileOneDot,        &LimitHandRules::looseTileFiveDots};

        Vector<Case> LimitHandCases() {
            Vector<Case> cases;
            for (size_t off = 0; off < std::size(kLimitSwitches); ++off) {
                cases.push_back({Format("limit hand {} off", off), With([off](MahjongSettings& s) { s.rules.limitHands.*kLimitSwitches[off] = false; })});
            }
            return cases;
        }

        void SwitchOffEveryLimitHand(MahjongSettings& settings) {
            for (const auto limitHand : kLimitSwitches) {
                settings.rules.limitHands.*limitHand = false;
            }
        }

        void SwitchOffEverything(MahjongSettings& settings) {
            settings.rules.play.callingRequired = false;
            settings.rules.play.chowAllowed = false;
            settings.rules.play.robbingKongAllowed = false;
            settings.rules.play.minimumScore = 500;
            settings.rules.doubles.oneSuitWithHonours = 0;
            settings.rules.doubles.oneSuitNoHonours = 0;
            settings.rules.eastPaymentFactor = 1;
            settings.replayDrawnHand = false;
            // The longest name a preset may have.
            settings.rulesName = "abcdefgh-abcdefgh-abcdefgh-abcde"_intern;
        }

        /// Flowers turned on over the classic rules, with nothing to score for them.
        void FlowersWorthNothing(MahjongSettings& settings) {
            settings.flowers = true;
            settings.rules.points.bonus = 0;
            settings.rules.doubles.ownBonus = 0;
            settings.rules.doubles.roundBonus = 0;
        }

        Vector<Case> EveryCase() {
            Vector<Case> cases = LimitHandCases();
            for (const RulePreset& preset : ShippedRulePresets()) {
                cases.push_back({String(preset.name.ToStringView().data(), preset.name.ToStringView().size()), With([&](MahjongSettings& s) { ApplyPreset(s, preset); })});
            }
            cases.push_back({"no chow", With([](MahjongSettings& s) { s.rules.play.chowAllowed = false; })});
            cases.push_back({"no robbing", With([](MahjongSettings& s) { s.rules.play.robbingKongAllowed = false; })});
            cases.push_back({"minimum", With([](MahjongSettings& s) { s.rules.play.minimumScore = 100; })});
            cases.push_back({"no first discard double", With([](MahjongSettings& s) { s.rules.doubles.callingFirstHand = 0; })});
            cases.push_back({"drawn hands count", With([](MahjongSettings& s) { s.replayDrawnHand = false; })});
            cases.push_back({"flowers by the option", With([](MahjongSettings& s) { s.flowers = true; })});
            cases.push_back({"flowers, no own bonus double", With([](MahjongSettings& s) {
                                 s.flowers = true;
                                 s.rules.doubles.ownBonus = 0;
                             })});
            cases.push_back({"flowers, no round bonus double", With([](MahjongSettings& s) {
                                 s.flowers = true;
                                 s.rules.doubles.roundBonus = 0;
                             })});
            cases.push_back({"flowers worth nothing", With(&FlowersWorthNothing)});
            cases.push_back({"flowers, everything off", With([](MahjongSettings& s) {
                                 SwitchOffEverything(s);
                                 s.flowers = true;
                             })});
            cases.push_back({"no limit hand", With(&SwitchOffEveryLimitHand)});
            cases.push_back({"everything off", With(&SwitchOffEverything)});
            cases.push_back({"everything off, no limit hand", With([](MahjongSettings& s) {
                                 SwitchOffEverything(s);
                                 SwitchOffEveryLimitHand(s);
                             })});
            return cases;
        }

        bool SameText(const RulesPage& a, const RulesPage& b) {
            return a.lines == b.lines && a.items == b.items;
        }

        String AllText(const RulesPage& page) {
            String text = page.title;
            for (const String& line : page.lines) {
                AppendFormat(text, "\n{}", line);
            }
            for (const String& item : page.items) {
                AppendFormat(text, "\n{}", item);
            }
            return text;
        }

        bool Lists(const RulesPage& page, const UIStrings& strings, ScoreKind kind, int doubles = 0) {
            return eastl::find(page.items.begin(), page.items.end(), ScoreLineText(strings, ScoreLine{kind, Tile{}, 0, doubles}, false)) != page.items.end();
        }

        bool ListsLimit(const RulesPage& page, const UIStrings& strings, ScoreKind kind) {
            return eastl::find(page.items.begin(), page.items.end(), ScoreLineText(strings, ScoreLine{kind, Tile{}, 0, 0}, true)) != page.items.end();
        }

        /// Whether `page` holds the sentence of `key`, the words of the buttons and the minimum of `settings` put in.
        bool Says(const RulesPage& page, const UIStrings& strings, const MahjongSettings& settings, StringView key) {
            const String mahjong = WordOf(strings, ButtonKind::ClaimMahjong);
            const String pung = WordOf(strings, ButtonKind::ClaimPung);
            const String kong = WordOf(strings, ButtonKind::ClaimKong);
            const String chow = WordOf(strings, ButtonKind::ClaimChow0);
            const String minimum = Format("{}", settings.rules.play.minimumScore);
            const String minimumFan = Format("{}", MinimumFanOf(settings.rules));
            const String line = Tr(strings, key, {{"mahjong", mahjong}, {"pung", pung}, {"kong", kong}, {"chow", chow}, {"minimum", minimum}, {"minimumFan", minimumFan}});
            return eastl::find(page.lines.begin(), page.lines.end(), line) != page.lines.end();
        }

        /// The pages of `settings` choose each sentence about a condition of play as the questions about its rules answer.
        void ExpectThePagesOfTheAnswers(const UIStrings& strings, const MahjongSettings& settings) {
            const RuleSet& rules = settings.rules;
            const auto page = [&](int index) { return FormatRulesPage(strings, settings, index); };
            const bool optional = IsCallingOptional(rules);
            const bool chows = HasChows(rules);
            const bool robbing = HasKongRobbing(rules);

            EXPECT_TRUE(Says(page(kClaimsPage), strings, settings, chows ? "rules.claims.line2" : "rules.claims.line2.noChow"));
            EXPECT_TRUE(Says(page(kClaimsPage), strings, settings, optional ? "rules.claims.line3.noCalling" : "rules.claims.line3"));
            const StringView robbed = !robbing ? "rules.kongs.line5.noRobbing" : (optional ? "rules.kongs.line5.noCalling" : "rules.kongs.line5");
            EXPECT_TRUE(Says(page(kKongsPage), strings, settings, robbed));
            const bool inFan = ScoreUnitOf(rules) == ScoreUnit::Fan;
            EXPECT_EQ(Says(page(kHandEndPage), strings, settings, inFan ? "rules.end.minimum.fan" : "rules.end.minimum"), AsksMinimum(rules));
            if (!inFan) {
                EXPECT_EQ(Lists(page(kWinnerPage), strings, ScoreKind::RobbedKong, rules.doubles.robbedKong), robbing && rules.doubles.robbedKong > 0);
            }
        }

    }  // namespace

    TEST(RulesTextVariantsTest, EveryShippedPresetsPagesSayWhatItsRulesAnswer) {
        const UIStrings& strings = ShippedWords();
        for (const RulePreset& preset : ShippedRulePresets()) {
            SCOPED_TRACE(String(preset.name.ToStringView()).c_str());
            // A table in han plays by another procedure, with a page list of its own (`RulesTextRiichiTest`).
            if (ScoreUnitOf(preset.rules) == ScoreUnit::Han) {
                continue;
            }
            // The sentences and the lists of the pages describe the classic score table; a table in fan has the pages of its own.
            if (ScoreUnitOf(preset.rules) == ScoreUnit::Fan) {
                MahjongSettings own;
                ApplyPreset(own, preset);
                EXPECT_NE(FormatRulesPage(strings, own, kPointsPage).title, FormatRulesPage(strings, MahjongSettings{}, kPointsPage).title) << "a table in fan needs the fan pages";
            } else {
                EXPECT_EQ(ScoreTableOf(preset.rules), ClassicScoreTable()) << "a preset with a table of its own needs words of its own on the rules pages (src/Mahjong/Table/CLAUDE.md)";
            }
            MahjongSettings settings;
            ApplyPreset(settings, preset);
            ExpectThePagesOfTheAnswers(strings, settings);
        }
    }

    TEST(RulesTextVariantsTest, ATableInPointsThatIsNotTheClassicsKeepsTheClassicsPages) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings settings = With([](MahjongSettings& s) {
            s.rules = ClassicWithTable(R"(<winner><line kind="Win" points="rules.points.win + 2" /></winner>)");
            s.rulesName = "test"_intern;
        });
        ASSERT_EQ(ScoreUnitOf(settings.rules), ScoreUnit::Points);
        for (int page = 0; page < RulesPageCount(MahjongSettings{}); ++page) {
            EXPECT_EQ(FormatRulesPage(strings, settings, page).title, FormatRulesPage(strings, MahjongSettings{}, page).title) << page;
        }
        EXPECT_STREQ(FormatRulesPage(strings, settings, kPointsPage).title.c_str(), "Points");
    }

    TEST(RulesTextVariantsTest, TheSentencesAboutPlayFollowAPresetsFormulas) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings settings = With([](MahjongSettings& s) {
            s.rules = ClassicWithTable(R"(<win may="true" minimumAsked="true" /><claim chow="false" robKong="false" />)");
            s.rulesName = "test"_intern;
        });

        ExpectThePagesOfTheAnswers(strings, settings);
        EXPECT_TRUE(Says(FormatRulesPage(strings, settings, kClaimsPage), strings, settings, "rules.claims.line2.noChow"));
        EXPECT_TRUE(Says(FormatRulesPage(strings, settings, kClaimsPage), strings, settings, "rules.claims.line3.noCalling"));
        EXPECT_TRUE(Says(FormatRulesPage(strings, settings, kKongsPage), strings, settings, "rules.kongs.line5.noRobbing"));
        EXPECT_TRUE(Says(FormatRulesPage(strings, settings, kHandEndPage), strings, settings, "rules.end.minimum"));
        EXPECT_FALSE(GiveSameRulesPages(settings, With([](MahjongSettings& s) { s.rulesName = "test"_intern; })));
    }

    TEST(RulesTextVariantsTest, EveryPageUnderEveryPresetAndSwitchFitsThePlateAndLacksNoWord) {
        UIStrings& strings = OwnWords();
        const Vector<Case> cases = EveryCase();
        ForEachLanguage(strings, [&](PoolString language) {
            for (const Case& one : cases) {
                for (int page = 0; page < RulesPageCount(one.settings); ++page) {
                    const RulesPage content = FormatRulesPage(strings, one.settings, page);
                    const String where = Format("{}, {}, page {}", language.ToStringView().data(), one.name, page + 1);
                    EXPECT_FALSE(content.lines.empty()) << where.c_str();
                    EXPECT_LE(content.lines.size(), static_cast<size_t>(kRulesMaxLines)) << where.c_str();
                    if (!content.items.empty()) {
                        EXPECT_LE(content.lines.size(), 4u) << where.c_str();
                    }
                    EXPECT_LE(PageHeight(content), kRulesInnerHeight) << where.c_str();
                    for (const String& line : content.lines) {
                        EXPECT_FALSE(line.empty()) << where.c_str();
                        EXPECT_FALSE(StringView(line.data(), line.size()).starts_with("rules.")) << where.c_str() << ": a key is missing, " << line.c_str();
                        EXPECT_LE(Utf8::CountCodePoints(line), kRulesMaxLineLength) << where.c_str() << ": " << line.c_str();
                    }
                    const String text = AllText(content);
                    EXPECT_EQ(text.find('{'), String::npos) << where.c_str() << ": " << text.c_str();
                }
            }
        });
    }

    TEST(RulesTextVariantsTest, ASettingRewordsThePagesThatSpeakOfItAndNoOther) {
        struct Change {
            const char* name;
            MahjongSettings settings;
            std::initializer_list<int> pages;
        };
        const Change changes[] = {
            {"calling not required", With([](MahjongSettings& s) { s.rules.play.callingRequired = false; }), {kClaimsPage, kKongsPage, kCallingPage, kHandEndPage}},
            {"no chow", With([](MahjongSettings& s) { s.rules.play.chowAllowed = false; }), {kTurnPage, kClaimsPage}},
            {"no robbing", With([](MahjongSettings& s) { s.rules.play.robbingKongAllowed = false; }), {kKongsPage, kHandEndPage, kPointsPage, kWinnerPage}},
            {"minimum score", With([](MahjongSettings& s) { s.rules.play.minimumScore = 100; }), {kHandEndPage}},
            {"no one-suit double", With([](MahjongSettings& s) { s.rules.doubles.oneSuitWithHonours = s.rules.doubles.oneSuitNoHonours = 0; }), {kDoublesPage}},
            {"no first discard double", With([](MahjongSettings& s) { s.rules.doubles.callingFirstHand = 0; }), {kCallingPage, kWinnerPage}},
            {"East factor 1", With([](MahjongSettings& s) { s.rules.eastPaymentFactor = 1; }), {kPaymentsPage}},
            {"a limit hand off", With([](MahjongSettings& s) { s.rules.limitHands.looseTileFiveDots = false; }), {kLimitPage}},
            {"drawn hands count", With([](MahjongSettings& s) { s.replayDrawnHand = false; }), {kHandEndPage, kMatchPage}},
            {"flowers", With([](MahjongSettings& s) { s.flowers = true; }), {kTilesPage, kKongsPage, kPointsPage, kDoublesPage, kWinnerPage}},
            {"a preset's name", With([](MahjongSettings& s) { s.rulesName = "house"_intern; }), {kMatchPage}},
        };
        UIStrings& strings = OwnWords();
        ForEachLanguage(strings, [&](PoolString language) {
            for (const Change& change : changes) {
                for (int page = 0; page < RulesPageCount(MahjongSettings{}); ++page) {
                    const bool reworded = !SameText(FormatRulesPage(strings, change.settings, page), FormatRulesPage(strings, MahjongSettings{}, page));
                    const bool speaks = eastl::find(change.pages.begin(), change.pages.end(), page) != change.pages.end();
                    EXPECT_EQ(reworded, speaks) << language.ToStringView().data() << ", " << change.name << ", page " << page + 1;
                    EXPECT_FALSE(GiveSameRulesPages(change.settings, MahjongSettings{})) << change.name;
                }
            }
        });
    }

    TEST(RulesTextVariantsTest, WithFlowersWhatABonusTileCannotScoreIsNotSaid) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings all = With([](MahjongSettings& s) { s.flowers = true; });
        const MahjongSettings nothing = With(&FlowersWorthNothing);
        const MahjongSettings roundOnly = With([](MahjongSettings& s) {
            s.flowers = true;
            s.rules.doubles.ownBonus = 0;
        });
        const MahjongSettings ownOnly = With([](MahjongSettings& s) {
            s.flowers = true;
            s.rules.doubles.roundBonus = 0;
        });
        const auto page = [&](const MahjongSettings& settings, int index) { return FormatRulesPage(strings, settings, index); };

        // The tiles, the replacement and the loose tile are said whatever a bonus tile is worth
        EXPECT_EQ(page(nothing, kKongsPage).lines, page(all, kKongsPage).lines);
        EXPECT_EQ(page(nothing, kKongsPage).tileRows, page(all, kKongsPage).tileRows);

        EXPECT_EQ(page(nothing, kPointsPage).items, page(MahjongSettings{}, kPointsPage).items);
        EXPECT_EQ(page(nothing, kDoublesPage).items, page(MahjongSettings{}, kDoublesPage).items);
        EXPECT_EQ(page(nothing, kWinnerPage).lines[1], page(MahjongSettings{}, kWinnerPage).lines[1]) << "a bonus tile worth nothing spoils no hand of no points";
        EXPECT_NE(page(all, kWinnerPage).lines[1], page(MahjongSettings{}, kWinnerPage).lines[1]);
        EXPECT_EQ(page(nothing, kTilesPage).lines.size(), page(all, kTilesPage).lines.size() - 1) << "no line about the winds of the bonus tiles";

        EXPECT_FALSE(Lists(page(roundOnly, kDoublesPage), strings, ScoreKind::OwnBonus, 1));
        EXPECT_TRUE(Lists(page(roundOnly, kDoublesPage), strings, ScoreKind::RoundBonus, 1));
        EXPECT_TRUE(Lists(page(ownOnly, kDoublesPage), strings, ScoreKind::OwnBonus, 1));
        EXPECT_FALSE(Lists(page(ownOnly, kDoublesPage), strings, ScoreKind::RoundBonus, 1));
        const String both = page(all, kTilesPage).lines.back();
        const String round = page(roundOnly, kTilesPage).lines.back();
        const String own = page(ownOnly, kTilesPage).lines.back();
        EXPECT_NE(round, both);
        EXPECT_NE(own, both);
        EXPECT_NE(own, round);

        EXPECT_FALSE(GiveSameRulesPages(all, MahjongSettings{}));
    }

    TEST(RulesTextVariantsTest, TheNumbersAreThoseOfTheSettings) {
        const MahjongSettings settings = With([](MahjongSettings& s) {
            ScorePoints& points = s.rules.points;
            points.win = 31;
            points.winTileFromWall = 37;
            points.onlyWinningTile = 41;
            points.openSimplePung = 3;
            points.honourFactor = 5;
            points.concealedFactor = 7;
            points.kongFactor = 11;
            points.pair = 43;
            s.rules.play.minimumScore = 175;
            s.rules.rounding = 25;
            s.rules.severalKongsCount = 3;
            s.rules.obviousCopies = 2;
            s.rules.eastPaymentFactor = 6;
            s.rules.doubles.dragonSet = 9;
            s.limit = 1234;
            s.startingScore = 4321;
        });
        struct Shown {
            int page;
            std::initializer_list<int> numbers;
        };
        constexpr int kLimitCap = 1225;
        const Shown shown[] = {
            {kHandEndPage, {175}},
            {kPointsPage, {31, 37, 41, 3, 5, 7, 11, 43, 3 * 5 * 7 * 11}},
            {kDoublesPage, {kLimitCap, 25}},
            {kWinnerPage, {31, 2, 3}},
            {kLimitPage, {kLimitCap}},
            {kPaymentsPage, {6}},
            {kMatchPage, {4321}},
        };
        const UIStrings& strings = ShippedWords();
        for (const Shown& one : shown) {
            const String text = AllText(FormatRulesPage(strings, settings, one.page));
            for (const int number : one.numbers) {
                EXPECT_NE(text.find(BECore::ToString(number)), String::npos) << "page " << one.page + 1 << " lacks " << number << ": " << text.c_str();
            }
        }
        EXPECT_TRUE(Lists(FormatRulesPage(strings, settings, kDoublesPage), strings, ScoreKind::DragonSet, 9));
    }

    TEST(RulesTextVariantsTest, TheExampleSetsAreWorthWhatThePresetsRowsSay) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings settings = With([](MahjongSettings& s) {
            s.rules = ClassicWithTable(R"x(<setPoints><line kind="Pung" points="select(set.concealed, 70, 30)" /><line kind="Kong" off="true" /></setPoints>)x");
            s.rulesName = "test"_intern;
        });
        const RulesPage page = FormatRulesPage(strings, settings, kPointsPage);
        const auto lists = [&](StringView key, const char* tile, int points) {
            const String line = ScoreLineText(strings, ScoreLine{ScoreKind::Pung, T(tile), points, 0}, false);
            return eastl::find(page.items.begin(), page.items.end(), Tr(strings, key, {{"line", line}})) != page.items.end();
        };

        EXPECT_TRUE(lists("rules.points.open", "5p", 30));
        EXPECT_TRUE(lists("rules.points.open", "9s", 30));
        EXPECT_TRUE(lists("rules.points.concealed", "5p", 70));
        EXPECT_EQ(page.items.size(), FormatRulesPage(strings, MahjongSettings{}, kPointsPage).items.size() - 2) << "no kong scores";
    }

    TEST(RulesTextVariantsTest, WhatCannotScoreIsNotListed) {
        const UIStrings& strings = ShippedWords();
        const MahjongSettings settings = With([](MahjongSettings& s) {
            s.rules.doubles.oneSuitWithHonours = 0;
            s.rules.doubles.onlyPungs = 0;
            s.rules.play.robbingKongAllowed = false;
            s.rules.limitHands.allGreen = false;
            s.rules.points.pair = 0;
        });

        const RulesPage doubles = FormatRulesPage(strings, settings, kDoublesPage);
        EXPECT_FALSE(Lists(doubles, strings, ScoreKind::OneSuitWithHonours));
        EXPECT_EQ(doubles.items.size(), FormatRulesPage(strings, MahjongSettings{}, kDoublesPage).items.size() - 1);

        const RulesPage winner = FormatRulesPage(strings, settings, kWinnerPage);
        EXPECT_EQ(winner.items.size(), FormatRulesPage(strings, MahjongSettings{}, kWinnerPage).items.size() - 2) << "only pungs and the robbed kong";

        const RulesPage limits = FormatRulesPage(strings, settings, kLimitPage);
        EXPECT_FALSE(ListsLimit(limits, strings, ScoreKind::AllGreen));
        EXPECT_TRUE(ListsLimit(limits, strings, ScoreKind::HonoursOnly));
        EXPECT_EQ(limits.items.size(), FormatRulesPage(strings, MahjongSettings{}, kLimitPage).items.size() - 1);

        EXPECT_EQ(FormatRulesPage(strings, settings, kPointsPage).items.size(), FormatRulesPage(strings, MahjongSettings{}, kPointsPage).items.size() - 1);

        const RulesPage none = FormatRulesPage(strings, With(&SwitchOffEveryLimitHand), kLimitPage);
        EXPECT_TRUE(none.items.empty());
        EXPECT_EQ(none.lines.size(), 1u) << "no line describes a hand";
    }

}  // namespace BECore::Mahjong::Tests
