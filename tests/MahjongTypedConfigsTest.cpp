#include <BECore/Config/XmlDocument.h>
#include <BECore/Cook/ContentCooker.h>
#include <BECore/Reflection/BinaryDeserializer.h>
#include <BECore/Reflection/BinarySerializer.h>
#include <BECore/Reflection/TypeRegistry.h>
#include <BECore/Reflection/XmlDeserializer.h>
#include <BECore/Reflection/XmlFieldDiff.h>
#include <Common/Printers.h>
#include <Common/TempPath.h>
#include <Mahjong/Online/OnlineServerUrl.h>
#include <gtest/gtest.h>
#include <tests/ShippedScene.h>

// What the release cook and the Config Editor make of the game's configs that are reflected types, over the shipped files
namespace BECore::Mahjong::Tests {

    namespace {

        using BECore::Tests::ReadFile;
        using BECore::Tests::TestTempFolder;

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
        const String untouched = SavedByTheEditor<OnlineServerConfig>(*cooker, shipped, [&address](const OnlineServerConfig& config) { address = config.webServer; });
        const String edited = SavedByTheEditor<OnlineServerConfig>(*cooker, shipped, [](OnlineServerConfig& config) { config.webServer = "wss://edited.example.test"; });

        EXPECT_NE(untouched.find("<!--"), String::npos);
        const String attribute = Format("webServer=\"{}\"", address);
        const size_t at = untouched.find(attribute);
        ASSERT_NE(at, String::npos);
        String expected = untouched;
        expected.replace(at, attribute.size(), "webServer=\"wss://edited.example.test\"");
        EXPECT_EQ(edited, expected);
    }

}  // namespace BECore::Mahjong::Tests
