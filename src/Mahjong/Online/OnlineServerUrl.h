#pragma once

#include <BECore/Reflection/TypeTraits.h>

namespace BECore {

    class IDeserializer;

}  // namespace BECore

namespace BECore::Mahjong {

    /// The desktop's address when the environment gives none: the default port of `BagiMahjongServer` on this machine.
    inline constexpr StringView kDefaultOnlineServerUrl = "ws://localhost:8080";

    /// Gives a desktop build another server.
    inline constexpr StringView kOnlineServerVariable = "BAGI_MAHJONG_SERVER";

    /// The config (`config/MahjongOnlineConfig.xml`) that holds the address for the browser build.
    inline constexpr StringView kOnlineConfigName = "MahjongOnlineConfig";

    /// The document of that config. It holds the text as written: a filter in its own read would break the cook, which needs `Serialize`
    /// to be the inverse of the read.
    struct OnlineServerConfig {
        BE_CLASS(OnlineServerConfig)

        /// Empty: not set.
        BE_REFLECT_FIELD String webServer;
    };

    /// Reads the document from @p reader (positioned at its root) and ends the load (`FinishLoad`; the errors stay in the reader). The
    /// address is kept only when it starts with `ws://` or `wss://`, else not set; a reader without a document gives the empty config.
    /// Pure: it asks no service.
    [[nodiscard]] OnlineServerConfig ReadOnlineServerConfig(IDeserializer& reader);

    /// A phone gets an empty address whatever else is set (its build has no sockets). The browser gives `config.webServer` (possibly
    /// empty: not set, the environment is ignored); a desktop gives @p fromEnvironment (`BAGI_MAHJONG_SERVER`, or null) when not empty,
    /// else `kDefaultOnlineServerUrl` (the config is ignored). Pure, so a test can drive every build.
    [[nodiscard]] String OnlineServerUrl(bool browser, bool phone, const char* fromEnvironment, const OnlineServerConfig& config);

    /// For this build, this process's environment and the loaded config. Empty exactly when there is no server to offer (a browser
    /// without an address, or a phone): the `Online` button is then hidden.
    [[nodiscard]] String OnlineServerUrl();

}  // namespace BECore::Mahjong
