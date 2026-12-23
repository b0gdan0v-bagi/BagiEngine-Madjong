#include <BECore/Reflection/XmlSerializer.h>
#include <Common/TempPath.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Game/ScoreTable.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ScoreTableTestSupport.h>
#include <tests/ShippedScene.h>

/// The rule presets: the shipped files, their hashes and score tables and what the reader refuses.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kShippedNames[] = {"classic", "no-one-suit", "no-east-factor", "no-calling", "classic-flowers", "hong-kong", "riichi"};

        const RulePreset* Shipped(const char* name) {
            const RulePreset* preset = FindRulePreset(name);
            EXPECT_NE(preset, nullptr) << name;
            return preset;
        }

        void ExpectContains(const String& text, const char* part) {
            EXPECT_NE(text.find(part), String::npos) << "'" << part << "' in: " << text.c_str();
        }

        /// The preset `name` over the preset `base` of @p known, with `rows` as the content of its `table`.
        RulePreset PresetWithTable(const char* name, const char* base, StringView rows, Span<const RulePreset> known) {
            const auto parsed = ParseRulePreset(Format(R"(<rules name="{}" base="{}"><table>{}</table></rules>)", name, base, rows), known);
            if (!parsed) {
                ADD_FAILURE() << parsed.error().c_str();
                return {};
            }
            return *parsed;
        }

        /// The shipped classic file with the first `from` of its text replaced by `to`.
        String ClassicTextWith(StringView from, StringView to) {
            for (const RulePresetFile& file : ShippedRulePresetFiles()) {
                if (file.fileName != "MahjongRulesClassic.xml") {
                    continue;
                }
                String text(file.text);
                const size_t found = text.find(from.data(), 0, from.size());
                if (found == String::npos) {
                    break;
                }
                text.replace(found, from.size(), to.data(), to.size());
                return text;
            }
            ADD_FAILURE() << "no '" << String(from).c_str() << "' in the classic file";
            return {};
        }

        RuleSet ReadClassicFrom(StringView text) {
            const RulePresetFile file{"classic.xml", text};
            return ReadClassicRules({&file, 1});
        }

        /// The attributes of every element of a document as `element.attribute`.
        void CollectAttributes(const pugi::xml_node& node, const String& path, Vector<String>& names) {
            for (const pugi::xml_attribute attribute : node.attributes()) {
                names.push_back(Format("{}{}", path, attribute.name()));
            }
            for (const pugi::xml_node child : node.children()) {
                if (child.type() == pugi::node_element) {
                    CollectAttributes(child, Format("{}{}.", path, child.name()), names);
                }
            }
        }

    }  // namespace

    TEST(RulePresetsTest, TheShippedFilesAreCompiledInAsTheyAreOnDisk) {
        const Path folder = ShippedConfigDirectory() / "rules";
        const Span<const RulePresetFile> files = ShippedRulePresetFiles();
        size_t onDisk = 0;
        [[maybe_unused]] const auto walked = WalkDirectory(folder, WalkMode::Folder, [&onDisk](StringView, FileKind kind) {
            onDisk += kind == FileKind::File ? 1 : 0;
            return true;
        });
        EXPECT_EQ(files.size(), onDisk) << "a new file needs a configure";
        for (const RulePresetFile& file : files) {
            EXPECT_EQ(String(file.text), BECore::Tests::ReadFile(folder / file.fileName)) << String(file.fileName).c_str();
        }
    }

    TEST(RulePresetsTest, TheShippedFilesLoadWithNoError) {
        const auto loaded = LoadRulePresets(ShippedRulePresetFiles());
        ASSERT_TRUE(loaded.has_value()) << loaded.error().c_str();
        EXPECT_EQ(loaded->size(), std::size(kShippedNames));
        EXPECT_EQ(ShippedRulePresets().size(), std::size(kShippedNames));
        for (const char* name : kShippedNames) {
            const RulePreset* preset = Shipped(name);
            ASSERT_NE(preset, nullptr);
            EXPECT_EQ(preset->name.ToStringView(), StringView(name));
        }
        EXPECT_EQ(FindRulePreset("classics"), nullptr);
        EXPECT_EQ(FindRulePreset(""), nullptr);
    }

    TEST(RulePresetsTest, APresetIsResolvedByItsNameAndHashText) {
        const RulePreset* classic = Shipped("classic");
        ASSERT_NE(classic, nullptr);
        const String hash = RulesHashText(classic->hash);

        const auto found = ResolvePresetIdentity("classic", StringView(hash.data(), hash.size()));
        ASSERT_TRUE(found.has_value());
        EXPECT_EQ(*found, classic);

        const auto wrongHash = ResolvePresetIdentity("classic", "0000000000000000");
        ASSERT_FALSE(wrongHash.has_value());
        EXPECT_EQ(wrongHash.error().kind, PresetIdentityError::Kind::WrongHash);
        EXPECT_EQ(wrongHash.error().preset, classic);
        EXPECT_FALSE(ResolvePresetIdentity("classic", "").has_value()) << "a hash is all 16 digits";

        const auto unknown = ResolvePresetIdentity("classics", StringView(hash.data(), hash.size()));
        ASSERT_FALSE(unknown.has_value());
        EXPECT_EQ(unknown.error().kind, PresetIdentityError::Kind::UnknownName);
        EXPECT_EQ(unknown.error().preset, nullptr);
    }

    TEST(RulePresetsTest, ClassicIsTheDefaultRules) {
        const RulePreset* classic = Shipped("classic");
        ASSERT_NE(classic, nullptr);
        EXPECT_TRUE(classic->rules == RuleSet{});
        EXPECT_TRUE(ClassicRules() == classic->rules);
    }

    TEST(RulePresetsTest, TheClassicRulesFollowTheirFile) {
        const RuleSet read = ReadClassicFrom(ClassicTextWith(R"(win="20")", R"(win="31")"));
        RuleSet expected;
        expected.points.win = 31;
        EXPECT_TRUE(read == expected);
    }

    TEST(RulePresetsTest, AClassicFileThatDoesNotReadGivesTheEmptyRules) {
        const RuleSet empty(kEmptyRules);
        EXPECT_TRUE(ReadClassicRules({}) == empty) << "no file";
        EXPECT_TRUE(ReadClassicFrom(R"(<rules name="other"/>)") == empty) << "no file of the classic";
        const struct {
            const char* what;
            const char* from;
            const char* to;
        } cases[] = {
            {"a bad value", R"(win="20")", R"(win="many")"},
            {"an unknown key", R"(rounding="10")", R"(rounding="10" size="1")"},
            {"a name twice", R"(rounding="10")", R"(rounding="10" rounding="10")"},
            {"no rounding", R"(rounding="10")", ""},
            {"a base", R"(name="classic")", R"(name="classic" base="classic")"},
        };
        for (const auto& wrong : cases) {
            EXPECT_TRUE(ReadClassicFrom(ClassicTextWith(wrong.from, wrong.to)) == empty) << wrong.what;
        }
    }

    TEST(RulePresetsTest, NoMatchStartsWithTheEmptyRules) {
        constexpr int kPoints = 100;
        MahjongSettings settings;
        settings.rules = RuleSet(kEmptyRules);
        EXPECT_FALSE(IsPlayable(settings.rules));
        EXPECT_EQ(TotalsOf(kPoints, 0, settings.limit, settings.rules).score, 0);
        Match match;
        const MatchStatus started = match.Start(settings, 1);
        ASSERT_FALSE(started.has_value());
        EXPECT_EQ(started.error(), MatchError::BadSettings);
    }

    TEST(RulePresetsTest, TheClassicFileListsEveryValueAsTheTemplateOfAPreset) {
        XmlSerializer serializer;
        ASSERT_TRUE(serializer.BeginObject("rules"));
        RuleSet{}.Serialize(serializer);
        serializer.EndObject();
        const BECore::Tests::TestTempFolder folder("MahjongRulePresets");
        const Path written(folder.PathOf("rules.xml"));
        ASSERT_TRUE(serializer.SaveToFile(written));
        pugi::xml_document everything;
        ASSERT_TRUE(everything.load_file(written.CStr()));
        const pugi::xml_node serialized = everything.select_node("//rules").node();
        ASSERT_TRUE(serialized);
        pugi::xml_document classic;
        ASSERT_TRUE(classic.load_file((ShippedConfigDirectory() / "rules" / "MahjongRulesClassic.xml").CStr()));
        // The score table is no field of `RuleSet` (`ScoreTableReaderTest`)
        ASSERT_TRUE(classic.document_element().remove_child("table"));

        Vector<String> fields;
        CollectAttributes(serialized, String(), fields);
        Vector<String> listed;
        CollectAttributes(classic.document_element(), String(), listed);
        for (const String& field : fields) {
            EXPECT_NE(eastl::find(listed.begin(), listed.end(), field), listed.end()) << field.c_str();
        }
        EXPECT_EQ(listed.size(), fields.size() + 1) << "the fields and the name";
    }

    TEST(RulePresetsTest, NoOneSuitDiffersByItsTwoDoublesOnly) {
        const RulePreset* preset = Shipped("no-one-suit");
        ASSERT_NE(preset, nullptr);
        RuleSet expected;
        expected.doubles.oneSuitWithHonours = 0;
        expected.doubles.oneSuitNoHonours = 0;
        EXPECT_TRUE(preset->rules == expected);
    }

    TEST(RulePresetsTest, NoEastFactorDiffersByEastsFactorOnly) {
        const RulePreset* preset = Shipped("no-east-factor");
        ASSERT_NE(preset, nullptr);
        RuleSet expected;
        expected.eastPaymentFactor = 1;
        EXPECT_TRUE(preset->rules == expected);
    }

    TEST(RulePresetsTest, NoCallingDiffersByTheRequiredDeclarationOnly) {
        const RulePreset* preset = Shipped("no-calling");
        ASSERT_NE(preset, nullptr);
        RuleSet expected;
        expected.play.callingRequired = false;
        EXPECT_TRUE(preset->rules == expected);
    }

    TEST(RulePresetsTest, ClassicFlowersDiffersByItsTileSetOnly) {
        const RulePreset* preset = Shipped("classic-flowers");
        ASSERT_NE(preset, nullptr);
        RuleSet expected;
        expected.flowers = true;
        EXPECT_TRUE(preset->rules == expected);
    }

    TEST(RulePresetsTest, HongKongHasAFanTableOfItsOwnAndTheTileSetOfTheFlowers) {
        const RulePreset* preset = Shipped("hong-kong");
        ASSERT_NE(preset, nullptr);
        EXPECT_TRUE(preset->rules.flowers);
        EXPECT_EQ(preset->rules.rounding, 1);
        EXPECT_FALSE(preset->rules.play.callingRequired);
        EXPECT_EQ(preset->rules.play.minimumScore, 8);
        EXPECT_NE(ScoreTableOf(preset->rules), ClassicScoreTable());
        EXPECT_EQ(ScoreUnitOf(preset->rules), ScoreUnit::Fan);
        for (const char* name : {"classic", "no-one-suit", "no-east-factor", "no-calling", "classic-flowers"}) {
            EXPECT_EQ(ScoreUnitOf(Shipped(name)->rules), ScoreUnit::Points) << name;
        }
        EXPECT_NE(preset->hash, Shipped("classic-flowers")->hash);

        MahjongSettings settings;
        ApplyPreset(settings, *preset);
        EXPECT_TRUE(settings.flowers);
        EXPECT_TRUE(IsPlayable(settings));
        EXPECT_EQ(RulesNameOf(settings), StringView("hong-kong"));
    }

    TEST(RulePresetsTest, APresetBasedOnHongKongReadsOverItsTableAndKeepsItsTileSet) {
        const auto loaded = ParseRulePreset(R"(<rules name="hk-minimum-4" base="hong-kong"><play minimumScore="16"/></rules>)", ShippedRulePresets());
        ASSERT_TRUE(loaded.has_value()) << loaded.error().c_str();
        EXPECT_TRUE(loaded->rules.flowers);
        EXPECT_EQ(loaded->rules.play.minimumScore, 16);
        EXPECT_EQ(ScoreTableOf(loaded->rules), ScoreTableOf(Shipped("hong-kong")->rules));
        EXPECT_EQ(ScoreUnitOf(loaded->rules), ScoreUnit::Fan);
        EXPECT_NE(loaded->hash, Shipped("hong-kong")->hash);
    }

    /// Logs and rooms keep these numbers: one that moves here means that logs written before no longer read.
    TEST(RulePresetsTest, TheHashesOfTheShippedPresetsDoNotMove) {
        const uint64_t expected[] = {0xc54865f1b66b5faf, 0x697c832cdc19083b, 0xc544ddf1b66842c0, 0x43d44c2b963a62c8, 0xa976d7f89641ae6c, 0x18c75ac933e7d05e, 0x2cc70b7a84a3ecac};
        static_assert(std::size(expected) == std::size(kShippedNames));
        for (size_t index = 0; index < std::size(kShippedNames); ++index) {
            const RulePreset* preset = Shipped(kShippedNames[index]);
            ASSERT_NE(preset, nullptr);
            EXPECT_EQ(preset->hash, expected[index]) << kShippedNames[index];
            EXPECT_EQ(RulesHash(preset->rules), preset->hash) << kShippedNames[index];
        }
    }

    TEST(RulePresetsTest, AChangedValueOfAnyPartMovesTheHash) {
        const uint64_t classic = RulesHash(RuleSet{});
        Vector<RuleSet> changed(8);
        changed[0].points.bonus += 1;
        changed[1].doubles.callingFirstHand = 0;
        changed[2].limitHands.looseTileFiveDots = false;
        changed[3].play.minimumScore = 1;
        changed[4].rounding = 5;
        changed[5].eastPaymentFactor = 3;
        changed[6].flowers = true;
        changed[7].shownConcealedKong = true;
        Vector<uint64_t> seen{classic};
        for (const RuleSet& rules : changed) {
            const uint64_t hash = RulesHash(rules);
            EXPECT_EQ(eastl::find(seen.begin(), seen.end(), hash), seen.end());
            seen.push_back(hash);
        }
        // The same number in another field is another rule set
        RuleSet pair;
        pair.points.pair = 3;
        RuleSet bonus;
        bonus.points.bonus = 3;
        EXPECT_NE(RulesHash(pair), RulesHash(bonus));
    }

    TEST(RulePresetsTest, TheClassicScoreTableIsTheOneTheShippedHashesMean) {
        const ScoreRuleTable* table = ClassicScoreTable();
        ASSERT_NE(table, nullptr);
        EXPECT_EQ(table, ShippedClassicTable());
        EXPECT_EQ(table->digest, kClassicScoreTableDigest) << "the table of the classic file changed, which changes the identity of every rule set: old logs and saves no longer read. "
                                                              "Move the digest only when the play is the same (`ScoreTable.h`)";
    }

    TEST(RulePresetsTest, TheShippedPresetsAndDefaultRulesHaveTheClassicTable) {
        EXPECT_EQ(ScoreTableOf(RuleSet{}), ClassicScoreTable());
        for (const char* name : kShippedNames) {
            if (StringView(name) == "hong-kong" || StringView(name) == "riichi") {
                continue;  // the presets with a table of their own
            }
            const RulePreset* preset = Shipped(name);
            ASSERT_NE(preset, nullptr);
            EXPECT_EQ(preset->rules.table, nullptr) << name;
            EXPECT_EQ(ScoreTableOf(preset->rules), ClassicScoreTable()) << name;
        }
    }

    TEST(RulePresetsTest, ATableOfItsOwnIsAnotherRuleSetWithAnotherHash) {
        const uint64_t classic = RulesHash(RuleSet{});
        const RulePreset changed = PresetWithTable("changed", "classic", R"(<winner><line kind="Win" points="rules.points.win + 1"/></winner>)", ShippedRulePresets());
        const RulePreset removed = PresetWithTable("removed", "classic", R"(<winner><line kind="OnlyWinningTile" off="true"/></winner>)", ShippedRulePresets());
        // A row moves by being removed in one preset and added again in the next
        const RulePreset moved = PresetWithTable(
            "moved", "removed", R"(<winner><line kind="OnlyWinningTile" tile="winning" when="hand.onlyWinningTile" points="rules.points.onlyWinningTile" before="Win"/></winner>)", {&removed, 1});
        ASSERT_NE(moved.rules.table, nullptr);
        EXPECT_EQ(moved.rules.table->Rows(ScoreGroup::Winner).front().kind, ScoreKind::OnlyWinningTile);

        const RulePreset paid = PresetWithTable("paid", "classic", R"(<payment amount="pay.payeeScore"/>)", ShippedRulePresets());
        const RulePreset undeclared = PresetWithTable("undeclared", "classic", R"(<win may="true"/>)", ShippedRulePresets());
        const RulePreset claiming = PresetWithTable("claiming", "classic", R"(<claim chow="true"/>)", ShippedRulePresets());

        Vector<RuleSet> seen{RuleSet{}};
        Vector<uint64_t> hashes{classic};
        for (const RulePreset* preset : {&changed, &removed, &moved, &paid, &undeclared, &claiming}) {
            EXPECT_NE(preset->rules.table, nullptr);
            EXPECT_EQ(ScoreTableOf(preset->rules), preset->rules.table);
            EXPECT_EQ(preset->hash, RulesHash(preset->rules));
            EXPECT_EQ(eastl::find(seen.begin(), seen.end(), preset->rules), seen.end()) << preset->name.ToStringView().data();
            EXPECT_EQ(eastl::find(hashes.begin(), hashes.end(), preset->hash), hashes.end()) << preset->name.ToStringView().data();
            seen.push_back(preset->rules);
            hashes.push_back(preset->hash);
        }
        MahjongSettings settings;
        settings.rules = changed.rules;
        EXPECT_TRUE(IsPlayable(settings));

        const RulePreset again = PresetWithTable("changed", "classic", R"xml(<winner><line points="(rules.points.win+1)" kind="Win"/></winner>)xml", ShippedRulePresets());
        EXPECT_EQ(again.rules.table, changed.rules.table) << "equal tables are one object";
        EXPECT_EQ(again.hash, changed.hash);
        const auto inherited = ParseRulePreset(R"(<rules name="inherited" base="changed"><points bonus="8"/></rules>)", {&changed, 1});
        ASSERT_TRUE(inherited.has_value()) << inherited.error().c_str();
        EXPECT_EQ(inherited->rules.table, changed.rules.table) << "a preset keeps the table of its base";
    }

    TEST(RulePresetsTest, ATableThatComesBackToTheClassicTextIsTheClassic) {
        const RulePreset same = PresetWithTable("same", "classic", R"xml(<winner><line kind="Win" points="(rules.points.win)"/></winner>)xml", ShippedRulePresets());
        EXPECT_EQ(same.rules.table, nullptr);
        EXPECT_TRUE(same.rules == RuleSet{});
        EXPECT_EQ(same.hash, RulesHash(RuleSet{}));

        const RulePreset changed = PresetWithTable("changed", "classic", R"(<totals cap="total.limit"/>)", ShippedRulePresets());
        ASSERT_NE(changed.rules.table, nullptr);
        const RulePreset back = PresetWithTable("back", "changed", Format(R"(<totals cap="{}"/>)", ClassicScoreTable()->totals.cap.text), {&changed, 1});
        EXPECT_EQ(back.rules.table, nullptr);
        EXPECT_EQ(back.hash, RulesHash(RuleSet{}));
    }

    TEST(RulePresetsTest, ABaseMayComeInAnyOrderAndAnAbsentValueKeepsItsOwn) {
        const RulePresetFile files[] = {
            {"c.xml", R"(<rules name="c" base="b"><points pair="6"/></rules>)"},
            {"b.xml", R"(<rules name="b" base="a" rounding="5"><points bonus="8"/></rules>)"},
            {"a.xml", R"(<rules name="a"><points win="30"/><play chowAllowed="false"/></rules>)"},
        };
        const auto loaded = LoadRulePresets(files);
        ASSERT_TRUE(loaded.has_value()) << loaded.error().c_str();
        ASSERT_EQ(loaded->size(), 3u);
        const auto found = eastl::find_if(loaded->begin(), loaded->end(), [](const RulePreset& preset) { return preset.name.ToStringView() == "c"; });
        ASSERT_NE(found, loaded->end());
        RuleSet expected;
        expected.points.win = 30;
        expected.points.bonus = 8;
        expected.points.pair = 6;
        expected.play.chowAllowed = false;
        expected.rounding = 5;
        EXPECT_TRUE(found->rules == expected);
        EXPECT_EQ(found->hash, RulesHash(expected));
    }

    TEST(RulePresetsTest, AWrongFileIsRefusedNamingThePresetAndTheKey) {
        struct Case {
            const char* text;
            const char* first;
            const char* second;
        };
        const Case cases[] = {
            {"<rules name=\"x\"", "not an XML document", ""},
            {"", "not an XML document", ""},
            {R"(<preset name="x"/>)", "root element", "preset"},
            {R"(<rules/>)", "name", "missing"},
            {R"(<rules name="No Calling"/>)", "name", "No Calling"},
            {R"(<rules name=""/>)", "name", "not a name"},
            {R"(<rules name="abcdefghijklmnopqrstuvwxyz-0123456"/>)", "name", "at most 32"},
            {R"(<rules name="x" base="nothing"/>)", "'x': base", "'nothing'"},
            {R"(<rules name="x" base=""/>)", "'x': base", "unknown"},
            {R"(<rules name="x" rouding="5"/>)", "'x': rouding", "Unknown attribute"},
            {R"(<rules name="x"><doubles oneSuit="0"/></rules>)", "'x': doubles.oneSuit", "Unknown attribute"},
            {R"(<rules name="x"><bonus/></rules>)", "'x': bonus", "Unknown element"},
            {R"(<rules name="x" table="classic"/>)", "'x': table", "not an attribute"},
            {R"(<rules name="x"><table/><table/></rules>)", "'x': table", "written twice"},
            {R"(<rules name="x"><table><winner><line kind="Wins"/></winner></table></rules>)", "'x': table.winner.line.kind", "unknown kind"},
            {R"(<rules name="x" rounding="ten"/>)", "'x': rounding", "ten"},
            {R"(<rules name="x"><play callingRequired="no"/></rules>)", "'x': play.callingRequired", "no"},
            {R"(<rules name="x"><points win="2.5"/></rules>)", "'x': points.win", "2.5"},
            {R"(<rules name="x" rounding="510"/>)", "'x': rounding", "default limit"},
            {R"(<rules name="x" rounding="0"/>)", "'x': rounding", "playable"},
            {R"(<rules name="x" eastPaymentFactor="9"/>)", "'x': eastPaymentFactor", "playable"},
            {R"(<rules name="x"><points kongFactor="0"/></rules>)", "'x': points", "playable"},
            {R"(<rules name="x"><doubles looseTile="-1"/></rules>)", "'x': doubles", "playable"},
            {R"(<rules name="x"><play minimumScore="501"/></rules>)", "'x': play.minimumScore", "playable"},
            {R"(<rules name="x" rounding="300"><play minimumScore="400"/></rules>)", "'x': play.minimumScore", "playable"},
            {R"(<rules name="x" rounding="5" rounding="10"/>)", "'x': rounding", "written twice"},
            {R"(<rules name="x"><play chowAllowed="false"/><play minimumScore="20"/></rules>)", "'x': play", "written twice"},
            {R"(<rules name="x"><points win="30" win="40"/></rules>)", "'x': points.win", "written twice"},
        };
        for (const Case& wrong : cases) {
            const auto parsed = ParseRulePreset(wrong.text, ShippedRulePresets());
            ASSERT_FALSE(parsed.has_value()) << wrong.text;
            ExpectContains(parsed.error(), wrong.first);
            ExpectContains(parsed.error(), wrong.second);
        }
    }

    TEST(RulePresetsTest, APresetTakesTheTileSetOfItsBaseUnlessItSaysItsOwn) {
        const auto kept = ParseRulePreset(R"(<rules name="x" base="classic-flowers"><points bonus="8"/></rules>)", ShippedRulePresets());
        ASSERT_TRUE(kept.has_value()) << kept.error().c_str();
        EXPECT_TRUE(kept->rules.flowers);
        EXPECT_EQ(kept->rules.points.bonus, 8);
        const auto dropped = ParseRulePreset(R"(<rules name="y" base="classic-flowers" flowers="false"/>)", ShippedRulePresets());
        ASSERT_TRUE(dropped.has_value()) << dropped.error().c_str();
        EXPECT_TRUE(dropped->rules == RuleSet{});
    }

    TEST(RulePresetsTest, ANameMeansOneRuleSet) {
        const auto same = ParseRulePreset(R"(<rules name="no-calling" base="classic"><play callingRequired="false"/></rules>)", ShippedRulePresets());
        ASSERT_TRUE(same.has_value()) << same.error().c_str();
        const auto other = ParseRulePreset(R"(<rules name="no-calling" base="classic"/>)", ShippedRulePresets());
        ASSERT_FALSE(other.has_value());
        ExpectContains(other.error(), "'no-calling': name");
        // The table is part of what a name means, in a file with no base too (it reads over the classic)
        const auto otherTable = ParseRulePreset(R"(<rules name="classic"><table><winner><line kind="Win" points="1"/></winner></table></rules>)", ShippedRulePresets());
        ASSERT_FALSE(otherTable.has_value());
        ExpectContains(otherTable.error(), "'classic': name");
    }

    TEST(RulePresetsTest, ASetOfFilesRefusesANameTwiceAnUnknownBaseAndACycle) {
        struct Case {
            Vector<RulePresetFile> files;
            const char* file;
            const char* what;
        };
        const Case cases[] = {
            {{{"a.xml", R"(<rules name="a"/>)"}, {"b.xml", R"(<rules name="a"/>)"}}, "b.xml: ", "already used by a.xml"},
            {{{"a.xml", R"(<rules name="a" base="classic"/>)"}}, "a.xml: ", "unknown preset 'classic'"},
            {{{"a.xml", R"(<rules name="a" base="b"/>)"}, {"b.xml", R"(<rules name="b" base="a"/>)"}}, "a.xml: ", "cycle"},
            {{{"a.xml", R"(<rules name="a" base="a"/>)"}}, "a.xml: ", "cycle"},
            {{{"a.xml", R"(<rules name="a"/>)"}, {"b.xml", R"(<rules name="b" base="a" size="1"/>)"}}, "b.xml: ", "'b': size"},
            {{{"a.xml", "not xml"}}, "a.xml: ", "not an XML document"},
        };
        for (const Case& wrong : cases) {
            const auto loaded = LoadRulePresets(wrong.files);
            ASSERT_FALSE(loaded.has_value()) << wrong.what;
            ExpectContains(loaded.error(), wrong.file);
            ExpectContains(loaded.error(), wrong.what);
        }
    }

    TEST(RulePresetsTest, ApplyingAPresetReplacesTheRulesAndNothingElse) {
        const RulePreset* preset = Shipped("no-calling");
        ASSERT_NE(preset, nullptr);
        MahjongSettings settings;
        settings.handsPerMatch = kShortMatchHands;
        settings.limit = 300;
        settings.rules.points.win = 99;
        ApplyPreset(settings, *preset);
        EXPECT_TRUE(settings.rules == preset->rules);
        EXPECT_EQ(settings.handsPerMatch, kShortMatchHands);
        EXPECT_EQ(settings.limit, 300);
        EXPECT_FALSE(settings.flowers);
    }

    TEST(RulePresetsTest, TheTileSetAPresetBringsGoesWithItAndOneTurnedOnApartStays) {
        const RulePreset* flowers = Shipped("classic-flowers");
        const RulePreset* classic = Shipped("classic");
        const RulePreset* noCalling = Shipped("no-calling");
        ASSERT_TRUE(flowers != nullptr && classic != nullptr && noCalling != nullptr);
        MahjongSettings settings;
        ApplyPreset(settings, *flowers);
        EXPECT_TRUE(settings.flowers);
        EXPECT_TRUE(IsPlayable(settings));
        ApplyPreset(settings, *classic);
        EXPECT_FALSE(settings.flowers);

        settings.flowers = true;
        ApplyPreset(settings, *noCalling);
        EXPECT_TRUE(settings.flowers);
        EXPECT_TRUE(IsPlayable(settings));

        ApplyPreset(settings, *flowers);
        settings.flowers = false;
        EXPECT_FALSE(IsPlayable(settings)) << "the rules have bonus tiles the hand would not";
        Match match;
        const MatchStatus started = match.Start(settings, 1);
        ASSERT_FALSE(started.has_value());
        EXPECT_EQ(started.error(), MatchError::BadSettings);
    }

}  // namespace BECore::Mahjong::Tests
