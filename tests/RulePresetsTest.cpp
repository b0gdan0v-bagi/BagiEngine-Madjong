#include <BECore/Reflection/XmlSerializer.h>
#include <Common/TempPath.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/ShippedScene.h>

/// The rule presets: the shipped files, their hashes and what the reader refuses.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kShippedNames[] = {"classic", "no-one-suit", "no-east-factor", "no-calling", "classic-flowers"};

        const RulePreset* Shipped(const char* name) {
            const RulePreset* preset = FindRulePreset(name);
            EXPECT_NE(preset, nullptr) << name;
            return preset;
        }

        void ExpectContains(const String& text, const char* part) {
            EXPECT_NE(text.find(part), String::npos) << "'" << part << "' in: " << text.c_str();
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

    /// Logs and rooms keep these numbers: one that moves here means that logs written before no longer read.
    TEST(RulePresetsTest, TheHashesOfTheShippedPresetsDoNotMove) {
        const uint64_t expected[] = {0xc54865f1b66b5faf, 0x697c832cdc19083b, 0xc544ddf1b66842c0, 0x43d44c2b963a62c8, 0xa976d7f89641ae6c};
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
        Vector<RuleSet> changed(7);
        changed[0].points.bonus += 1;
        changed[1].doubles.callingFirstHand = 0;
        changed[2].limitHands.looseTileFiveDots = false;
        changed[3].play.minimumScore = 1;
        changed[4].rounding = 5;
        changed[5].eastPaymentFactor = 3;
        changed[6].flowers = true;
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
