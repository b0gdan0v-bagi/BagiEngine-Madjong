#include <BECore/Reflection/XmlDeserializer.h>
#include <Common/Printers.h>
#include <Mahjong/Online/OnlineServerUrl.h>
#include <gtest/gtest.h>
#include <tests/ShippedScene.h>

namespace BECore::Mahjong::Tests {

    namespace {

        /// The config as the game reads it: a root with a `webServer` attribute (`value` null: no attribute).
        OnlineServerConfig ConfigWith(const char* value) {
            const XmlConfig config = XmlConfig::Create();
            const String xml = value != nullptr ? Format("<root webServer=\"{}\"/>", value) : String("<root/>");
            EXPECT_TRUE(config.LoadFromString(xml));
            XmlDeserializer reader;
            EXPECT_TRUE(reader.LoadFromXmlNode(config.GetRoot()));
            return ReadOnlineServerConfig(reader);
        }

        const String kStandardUrl(kDefaultOnlineServerUrl.data(), kDefaultOnlineServerUrl.size());

    }  // namespace

    TEST(MahjongOnlineServerUrlTest, ADesktopTakesTheVariableElseTheDefaultAndIgnoresTheConfig) {
        const OnlineServerConfig hosted = ConfigWith("wss://rooms.example.test");
        EXPECT_EQ(OnlineServerUrl(false, false, nullptr, hosted), kStandardUrl);
        EXPECT_EQ(OnlineServerUrl(false, false, "", hosted), kStandardUrl) << "an empty variable is no variable";
        EXPECT_EQ(OnlineServerUrl(false, false, "ws://example.test:9", hosted), String("ws://example.test:9"));
        EXPECT_EQ(OnlineServerUrl(false, false, nullptr, OnlineServerConfig{}), kStandardUrl);
        EXPECT_EQ(String(kStandardUrl).rfind("ws", 0), 0u);
    }

    TEST(MahjongOnlineServerUrlTest, TheBrowserTakesTheConfigAndNothingElse) {
        EXPECT_EQ(OnlineServerUrl(true, false, nullptr, ConfigWith("wss://rooms.example.test")), String("wss://rooms.example.test"));
        EXPECT_EQ(OnlineServerUrl(true, false, "ws://example.test:9", ConfigWith("wss://rooms.example.test")), String("wss://rooms.example.test")) << "the browser has no environment";
        EXPECT_EQ(OnlineServerUrl(true, false, nullptr, ConfigWith("ws://localhost:8080")), kStandardUrl) << "a plain address is accepted";
        EXPECT_TRUE(OnlineServerUrl(true, false, nullptr, OnlineServerConfig{}).empty()) << "no localhost default in the browser";
        EXPECT_TRUE(OnlineServerUrl(true, false, "ws://example.test:9", OnlineServerConfig{}).empty());
    }

    TEST(MahjongOnlineServerUrlTest, APhoneHasNoAddressWhateverIsSet) {
        const OnlineServerConfig hosted = ConfigWith("wss://rooms.example.test");
        EXPECT_TRUE(OnlineServerUrl(false, true, nullptr, hosted).empty()) << "no localhost default either";
        EXPECT_TRUE(OnlineServerUrl(false, true, "ws://example.test:9", hosted).empty());
        EXPECT_TRUE(OnlineServerUrl(true, true, nullptr, hosted).empty());
    }

    TEST(MahjongOnlineServerUrlTest, OnlyAWebSocketAddressReadsAsSet) {
        EXPECT_EQ(ConfigWith("wss://rooms.example.test").webServer, String("wss://rooms.example.test"));
        EXPECT_EQ(ConfigWith("ws://localhost:8080").webServer, kStandardUrl);
        EXPECT_TRUE(ConfigWith(nullptr).webServer.empty());
        EXPECT_TRUE(ConfigWith("").webServer.empty());
        EXPECT_TRUE(ConfigWith("http://rooms.example.test").webServer.empty());
        EXPECT_TRUE(ConfigWith("https://rooms.example.test").webServer.empty());
        EXPECT_TRUE(ConfigWith("rooms.example.test").webServer.empty());
        XmlDeserializer reader;
        EXPECT_FALSE(reader.LoadFromXmlNode(XmlNode()));
        EXPECT_TRUE(ReadOnlineServerConfig(reader).webServer.empty()) << "an invalid node reads as not set";
    }

    TEST(MahjongOnlineServerUrlTest, TheShippedConfigNamesASecureServer) {
        const XmlConfig config = XmlConfig::Create();
        ASSERT_TRUE(config.LoadFromFile(ShippedConfigDirectory() / Format("{}.xml", kOnlineConfigName).c_str()));
        XmlDeserializer reader;
        ASSERT_TRUE(reader.LoadFromXmlNode(config.GetRoot()));
        const OnlineServerConfig shipped = ReadOnlineServerConfig(reader);
        EXPECT_EQ(String(shipped.webServer).rfind("wss://", 0), 0u) << "a typo in config/MahjongOnlineConfig.xml reads as not set: " << String(shipped.webServer);
        // The browser build offers `Online` exactly when this is not empty (the component hides the button on an empty address) and connects to it
        EXPECT_EQ(OnlineServerUrl(true, false, nullptr, shipped), shipped.webServer);
        EXPECT_FALSE(OnlineServerUrl(true, false, nullptr, shipped).empty());
        EXPECT_TRUE(OnlineServerUrl(false, true, nullptr, shipped).empty()) << "the packed phone game reads the same config";
    }

}  // namespace BECore::Mahjong::Tests
