#pragma once

namespace BECore::Mahjong {

    /// True in the browser build, where the working directory is gone on reload: saves go to the engine's persistent folder, and the
    /// match log, which has no such folder, stays off.
#ifdef PLATFORM_WEB
    inline constexpr bool kBrowserBuild = true;
#else
    inline constexpr bool kBrowserBuild = false;
#endif

    /// True in a phone build (Android only for now): SDL gives the screen's density as the display scale there (`TouchDensity`), and the
    /// build has no sockets, so no room server is offered.
#ifdef PLATFORM_ANDROID
    inline constexpr bool kPhoneBuild = true;
#else
    inline constexpr bool kPhoneBuild = false;
#endif

}  // namespace BECore::Mahjong
