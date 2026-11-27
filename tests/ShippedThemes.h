#pragma once

#include <BECore/Config/XmlConfig.h>
#include <BECore/File/Path.h>
#include <BECore/UI/UIThemes.h>

// The shipped theme table is read from the source tree: a game's content is not mounted in the test environment.
namespace BECore::Mahjong::Tests {

    /// The themes the game ships: a theme taken out of the file, or one added without its parts (a row of `kTileBackSets`, a segment of `Options`), fails by name.
    inline constexpr Array<const char*, 2> kShippedThemeIds{{"classic", "navy"}};

    inline Path ShippedThemesPath() {
        return Path(__FILE__).Parent().Parent() / "config" / "UIThemes.xml";
    }

    /// Replaces the contents of `themes` by the shipped `config/UIThemes.xml` and returns what `LoadFromXml` complained about (empty when the file is sound).
    inline Vector<String> LoadShippedThemes(UIThemes& themes) {
        themes.Clear();
        auto config = XmlConfig::Create();
        if (!config.LoadFromFile(ShippedThemesPath())) {
            return {String("the file did not load")};
        }
        return themes.LoadFromXml(config.GetRoot());
    }

}  // namespace BECore::Mahjong::Tests
