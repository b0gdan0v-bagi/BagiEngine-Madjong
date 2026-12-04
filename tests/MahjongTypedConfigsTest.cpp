#include <BECore/Bindings/BindingData.h>
#include <BECore/Bindings/BindingsLibrary.h>
#include <BECore/Config/XmlDocument.h>
#include <BECore/Cook/ContentCooker.h>
#include <BECore/Reflection/BinaryDeserializer.h>
#include <BECore/Reflection/BinarySerializer.h>
#include <BECore/Reflection/TypeRegistry.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Reflection/XmlFieldDiff.h>
#include <BECore/Tutorial/TutorialLibrary.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Mahjong/Online/OnlineServerUrl.h>
#include <Mahjong/Table/HudValues.h>
#include <Mahjong/Table/TutorialFacts.h>
#include <Mahjong/Table/TutorialScript.h>
#include <gtest/gtest.h>
#include <tests/ShippedBindings.h>
#include <tests/ShippedScene.h>

// What the release cook and the Config Editor make of the game's configs that are reflected types, over the shipped files
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::ReadFile;
        using BECore::Tests::TestTempFolder;

        constexpr StringView kEditedAddress = "wss://edited.example.test";
        constexpr LevelIndex kViewLevel = 0;

        Path ShippedFileOf(StringView stem) {
            return ShippedConfigDirectory() / Format("{}.xml", stem).c_str();
        }

        /// The cooker of @p stem in the program's registry, with the typed object the Config Editor opens the file as; null and a failure
        /// without one
        const ContentCooker* TypedCookerOf(StringView stem) {
            const ContentCooker* cooker = ContentCookRegistry::GetInstance().Find(stem);
            if (cooker == nullptr || cooker->makeRoot == nullptr) {
                ADD_FAILURE() << "no typed cooker for the config " << String(stem).c_str();
                return nullptr;
            }
            return cooker;
        }

        /// Cooks the shipped file into @p cooked with the findings the release cook refuses a file for, and holds the cooked content to
        /// read as the XML does
        void CookShippedFile(const ContentCooker& cooker, BinarySerializer& cooked) {
            XmlDocument document;
            ASSERT_TRUE(document.LoadFromFile(ShippedFileOf(cooker.stem)));
            XmlDeserializer source;
            ASSERT_TRUE(source.LoadFromXmlNode(document.GetRoot()));
            source.SetDiagnostics(DiagnosticsMode::Error);
            source.SetStrictValues(cooker.strictValues);
            Vector<String> findings;
            cooker.cook(cooker, source, cooked, findings);
            ASSERT_TRUE(findings.empty()) << findings.front().c_str();

            XmlDeserializer xml;
            ASSERT_TRUE(xml.LoadFromXmlNode(document.GetRoot()));
            BinaryDeserializer binary;
            ASSERT_TRUE(binary.LoadFromBuffer(cooked.GetData()));
            EXPECT_EQ(cooker.describe(cooker, binary), cooker.describe(cooker, xml));
        }

        /// The text a save of the Config Editor leaves in a file that held @p text: the typed object is read from it as the editor reads
        /// it, @p edit changes the object, and only the fields that differ are patched into the loaded document
        template <typename T, typename TEdit>
        String SavedByTheEditor(const ContentCooker& cooker, const String& text, TEdit edit) {
            const TestTempFolder folder("MahjongTypedConfigs");
            const Path file(folder.Write("saved.xml", text));
            XmlDocument document;
            const TypeInfo* type = TypeRegistry::GetInstance().Find(cooker.rootType);
            if (type == nullptr || !document.LoadFromFile(file)) {
                ADD_FAILURE() << "the editor cannot open the file";
                return {};
            }
            const ValueLinkScope scope(cooker.stem);
            const OwnedObject object = cooker.makeRoot();
            XmlDeserializer reader;
            reader.SetStrictValues(true);
            EXPECT_TRUE(reader.LoadFromXmlNode(document.GetRoot()));
            type->deserialize(object.Get(), reader);
            reader.FinishLoad();
            EXPECT_FALSE(reader.HasErrors());

            XmlSerializer base;
            type->serialize(object.Get(), base);
            edit(*static_cast<T*>(object.Get()));
            XmlSerializer current;
            type->serialize(object.Get(), current);
            XmlFieldDiff::PatchChangedFields(current.GetRootNode(), base.GetRootNode(), document.GetRoot().GetPugiNode());
            EXPECT_TRUE(document.SaveToFile(file));
            return ReadFile(file);
        }

        /// The HUD's data as @p text reads, held to be free of errors
        HudValuesParse ParseHudText(const String& text) {
            pugi::xml_document document;
            EXPECT_TRUE(document.load_string(text.c_str())) << text.c_str();
            HudValuesParse parse = ParseHudValues(document.document_element(), kHudValuesName);
            EXPECT_TRUE(parse.Ok()) << (parse.Ok() ? "" : parse.errors.front().c_str());
            return parse;
        }

        OnlineServerConfig ReadAddress(IDeserializer& reader) {
            OnlineServerConfig config = ReadOnlineServerConfig(reader);
            EXPECT_FALSE(reader.HasErrors());
            return config;
        }

    }  // namespace

    TEST(MahjongTypedConfigs, TheCookedOnlineConfigGivesTheGameTheShippedAddress) {
        const ContentCooker* cooker = TypedCookerOf(kOnlineConfigName);
        ASSERT_NE(cooker, nullptr);
        BinarySerializer cooked;
        ASSERT_NO_FATAL_FAILURE(CookShippedFile(*cooker, cooked));

        XmlDocument document;
        ASSERT_TRUE(document.LoadFromFile(ShippedFileOf(kOnlineConfigName)));
        XmlDeserializer xml;
        ASSERT_TRUE(xml.LoadFromXmlNode(document.GetRoot()));
        BinaryDeserializer binary;
        ASSERT_TRUE(binary.LoadFromBuffer(cooked.GetData()));
        const String shipped = ReadAddress(xml).webServer;
        EXPECT_FALSE(shipped.empty());
        EXPECT_EQ(ReadAddress(binary).webServer, shipped);
    }

    TEST(MahjongTypedConfigs, ASaveOfAnEditedAddressChangesThatAttributeOnly) {
        const ContentCooker* cooker = TypedCookerOf(kOnlineConfigName);
        ASSERT_NE(cooker, nullptr);
        const String shipped = ReadFile(ShippedFileOf(kOnlineConfigName));
        String address;
        const String edited = SavedByTheEditor<OnlineServerConfig>(*cooker, shipped, [&address](OnlineServerConfig& config) {
            address = config.webServer;
            config.webServer.assign(kEditedAddress.data(), kEditedAddress.size());
        });

        const String attribute = Format("webServer=\"{}\"", address);
        const size_t at = shipped.find(attribute);
        ASSERT_NE(at, String::npos);
        String expected = shipped;
        expected.replace(at, attribute.size(), Format("webServer=\"{}\"", kEditedAddress));
        EXPECT_EQ(edited, expected);
    }

    TEST(MahjongTypedConfigs, ASaveOfAnUneditedOnlineConfigChangesNothing) {
        const ContentCooker* cooker = TypedCookerOf(kOnlineConfigName);
        ASSERT_NE(cooker, nullptr);
        const String shipped = ReadFile(ShippedFileOf(kOnlineConfigName));
        EXPECT_EQ(SavedByTheEditor<OnlineServerConfig>(*cooker, shipped, [](const OnlineServerConfig&) {}), shipped);
    }

    TEST(MahjongTypedConfigs, TheCookedBindingsLinkAsTheXmlDoes) {
        const ContentCooker* cooker = TypedCookerOf(kBindingsConfigName);
        ASSERT_NE(cooker, nullptr);
        BinarySerializer cooked;
        ASSERT_NO_FATAL_FAILURE(CookShippedFile(*cooker, cooked));

        BinaryDeserializer binary;
        ASSERT_TRUE(binary.LoadFromBuffer(cooked.GetData()));
        // The game's read of a cooked config passes over its content stamp first
        ASSERT_TRUE(ReadContentStamp(binary).has_value());
        const auto linked = ReadBindings(binary, kBindingsConfigName);
        ASSERT_TRUE(linked.has_value()) << linked.error().front().c_str();
        const IntrusivePtr<const LinkedBindings> source = LoadShippedBindings();
        ASSERT_TRUE(source);
        ASSERT_EQ((*linked)->bindings.size(), source->bindings.size());
        for (size_t i = 0; i < source->bindings.size(); ++i) {
            EXPECT_EQ((*linked)->bindings[i].id, source->bindings[i].id) << i;
        }
        ASSERT_EQ((*linked)->machines.size(), source->machines.size());
        for (size_t i = 0; i < source->machines.size(); ++i) {
            EXPECT_EQ((*linked)->machines[i].id, source->machines[i].id) << i;
        }
    }

    TEST(MahjongTypedConfigs, ASaveOfUneditedBindingsChangesNothing) {
        const ContentCooker* cooker = TypedCookerOf(kBindingsConfigName);
        ASSERT_NE(cooker, nullptr);
        const String shipped = ReadFile(ShippedFileOf(kBindingsConfigName));
        EXPECT_EQ(SavedByTheEditor<BindingsDocument>(*cooker, shipped, [](const BindingsDocument&) {}), shipped);
    }

    TEST(MahjongTypedConfigs, TheCookedHudValuesLinkBothValuesToTheViewLevel) {
        const ContentCooker* cooker = TypedCookerOf(kHudValuesName);
        ASSERT_NE(cooker, nullptr);
        BinarySerializer cooked;
        ASSERT_NO_FATAL_FAILURE(CookShippedFile(*cooker, cooked));

        BinaryDeserializer binary;
        ASSERT_TRUE(binary.LoadFromBuffer(cooked.GetData()));
        const HudValuesParse parse = ParseHudValues(binary, kHudValuesName);
        ASSERT_TRUE(parse.Ok()) << parse.errors.front().c_str();
        ASSERT_EQ(parse.values.context.Size(), 1U);
        for (const Value<bool>* value : {&parse.values.moveLineShown, &parse.values.matchOverShown}) {
            EXPECT_TRUE(value->IsSlot());
            EXPECT_EQ(value->Reads(), LevelBit(kViewLevel));
        }
    }

    TEST(MahjongTypedConfigs, ASaveOfUneditedHudValuesChangesNothing) {
        const ContentCooker* cooker = TypedCookerOf(kHudValuesName);
        ASSERT_NE(cooker, nullptr);
        const String shipped = ReadFile(ShippedFileOf(kHudValuesName));
        EXPECT_EQ(SavedByTheEditor<HudValues>(*cooker, shipped, [](const HudValues&) {}), shipped);
    }

    TEST(MahjongTypedConfigs, AnEditOfALiteralHudValueKeepsTheCommentAndTheReadBesideIt) {
        const ContentCooker* cooker = TypedCookerOf(kHudValuesName);
        ASSERT_NE(cooker, nullptr);
        const String text(R"(<MahjongHudValues>
  <context view="HudFacts" />
  <!-- kept -->
  <moveLineShown value="false" />
  <matchOverShown from="view.matchOver" />
</MahjongHudValues>
)");
        const String saved = SavedByTheEditor<HudValues>(*cooker, text, [](HudValues& values) { values.moveLineShown = true; });

        EXPECT_NE(saved.find("<!-- kept -->"), String::npos) << saved.c_str();
        EXPECT_NE(saved.find(R"(<context view="HudFacts" />)"), String::npos) << saved.c_str();
        EXPECT_NE(saved.find(R"(<matchOverShown from="view.matchOver" />)"), String::npos) << saved.c_str();
        const HudValuesParse parse = ParseHudText(saved);
        EXPECT_EQ(parse.values.moveLineShown, Value<bool>(true)) << saved.c_str();
        EXPECT_TRUE(parse.values.matchOverShown.IsSlot());
    }

    TEST(MahjongTypedConfigs, TheCookedTutorialHandIsTheScriptOfTheXml) {
        const ContentCooker* cooker = TypedCookerOf(kTutorialScriptName);
        ASSERT_NE(cooker, nullptr);
        BinarySerializer cooked;
        ASSERT_NO_FATAL_FAILURE(CookShippedFile(*cooker, cooked));

        BinaryDeserializer binary;
        ASSERT_TRUE(binary.LoadFromBuffer(cooked.GetData()));
        const TutorialScriptParse parse = ParseTutorialScript(binary, kTutorialScriptName);
        ASSERT_TRUE(parse.Ok()) << parse.errors.front().c_str();
        XmlDeserializer xml;
        ASSERT_TRUE(xml.LoadFromFile(ShippedFileOf(kTutorialScriptName)));
        const TutorialScriptParse source = ParseTutorialScript(xml, kTutorialScriptName);
        ASSERT_TRUE(source.Ok()) << source.errors.front().c_str();
        EXPECT_EQ(parse.script.start, source.script.start);
        ASSERT_EQ(parse.script.moves.size(), source.script.moves.size());
        for (size_t i = 0; i < source.script.moves.size(); ++i) {
            EXPECT_EQ(parse.script.moves[i].seat, source.script.moves[i].seat) << i;
            EXPECT_EQ(parse.script.moves[i].action, source.script.moves[i].action) << i;
            EXPECT_EQ(parse.script.moves[i].mark, source.script.moves[i].mark) << i;
        }
    }

    TEST(MahjongTypedConfigs, ASaveOfAnUneditedTutorialHandChangesNothing) {
        const ContentCooker* cooker = TypedCookerOf(kTutorialScriptName);
        ASSERT_NE(cooker, nullptr);
        const String shipped = ReadFile(ShippedFileOf(kTutorialScriptName));
        EXPECT_EQ(SavedByTheEditor<TutorialHandFile>(*cooker, shipped, [](const TutorialHandFile&) {}), shipped);
    }

    TEST(MahjongTypedConfigs, TheCookedTutorialStepsReadAsAWholeLibrary) {
        const ContentCooker* cooker = TypedCookerOf(kTutorialStepsName);
        ASSERT_NE(cooker, nullptr);
        BinarySerializer cooked;
        ASSERT_NO_FATAL_FAILURE(CookShippedFile(*cooker, cooked));

        BinaryDeserializer binary;
        ASSERT_TRUE(binary.LoadFromBuffer(cooked.GetData()));
        const auto library = ReadTutorialLibrary(binary, kTutorialStepsName);
        ASSERT_TRUE(library.has_value()) << library.error().front().c_str();
        EXPECT_EQ(library->tutorials.size(), 2U);
    }

    TEST(MahjongTypedConfigs, ASaveOfUneditedTutorialStepsChangesNothing) {
        const ContentCooker* cooker = TypedCookerOf(kTutorialStepsName);
        ASSERT_NE(cooker, nullptr);
        const String shipped = ReadFile(ShippedFileOf(kTutorialStepsName));
        EXPECT_EQ(SavedByTheEditor<TutorialLibrary>(*cooker, shipped, [](const TutorialLibrary&) {}), shipped);
    }

}  // namespace BECore::Mahjong::Tests
