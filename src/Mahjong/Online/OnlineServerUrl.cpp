#include "OnlineServerUrl.h"

#include <BECore/Config/ConfigManager.h>
#include <BECore/Cook/ContentCooker.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Reflection/IDeserializer.h>
#include <BECore/Reflection/OpenDeserializer.h>
#include <Generated/OnlineServerUrl.gen.hpp>
#include <Mahjong/Platform.h>
#include <cstdlib>

namespace BECore::Mahjong {

    namespace {

        // Makes the file cookable, and a typed object in the Config Editor
        const CookableConfig<OnlineServerConfig> kOnlineServerCookable{kOnlineConfigName};

        constexpr StringView kPlainScheme = "ws://";
        constexpr StringView kSecureScheme = "wss://";

        bool HasServerScheme(StringView address) {
            return address.starts_with(kPlainScheme) || address.starts_with(kSecureScheme);
        }

    }  // namespace

    OnlineServerConfig ReadOnlineServerConfig(IDeserializer& reader) {
        OnlineServerConfig config;
        config.Deserialize(reader);
        reader.FinishLoad();
        if (!HasServerScheme(config.webServer)) {
            config.webServer.clear();
        }
        return config;
    }

    String OnlineServerUrl(bool browser, bool phone, const char* fromEnvironment, const OnlineServerConfig& config) {
        if (phone) {
            return String();
        }
        if (browser) {
            return config.webServer;
        }
        if (fromEnvironment != nullptr && fromEnvironment[0] != '\0') {
            return String(fromEnvironment);
        }
        return String(kDefaultOnlineServerUrl.data(), kDefaultOnlineServerUrl.size());
    }

    String OnlineServerUrl() {
        if (kPhoneBuild) {
            return String();
        }
        OnlineServerConfig config;
        if (kBrowserBuild) {
            // XML or a cooked file: the reader is the manager's choice
            if (const auto reader = CoreManager::GetConfigManager().CreateDeserializer(kOnlineConfigName)) {
                config = ReadOnlineServerConfig(*reader);
                LogDeserializeErrors(kOnlineConfigName, *reader);
            }
        }
        return OnlineServerUrl(kBrowserBuild, kPhoneBuild, std::getenv(kOnlineServerVariable.data()), config);
    }

}  // namespace BECore::Mahjong
