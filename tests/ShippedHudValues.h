#pragma once

#include <BECore/File/Path.h>
#include <Mahjong/Table/HudValues.h>
#include <gtest/gtest.h>

// The game's `config/` is not mounted in the test environment, so the file is read from the source tree, as `ShippedTableLayout.h` does.
namespace BECore::Mahjong::Tests {

    inline constexpr StringView kShippedHudValuesName = "MahjongHudValues";

    inline Path ShippedHudValuesFile() {
        return Path(__FILE__).Parent().Parent() / "config" / "MahjongHudValues.xml";
    }

    /// Loads the shipped file into `document`; false (and a failure of the test) when it cannot be read.
    inline bool LoadShippedHudValuesDocument(pugi::xml_document& document) {
        const pugi::xml_parse_result result = document.load_file(ShippedHudValuesFile().CStr());
        if (!result) {
            ADD_FAILURE() << ShippedHudValuesFile().CStr() << ": " << result.description();
        }
        return static_cast<bool>(result);
    }

    /// The shipped file read by `ParseHudValues`; the errors are returned, not failures, so a test of the refusal can use it.
    inline HudValuesParse ReadShippedHudValues() {
        pugi::xml_document document;
        HudValuesParse parse;
        if (LoadShippedHudValuesDocument(document)) {
            parse = ParseHudValues(document.document_element(), kShippedHudValuesName);
        }
        return parse;
    }

}  // namespace BECore::Mahjong::Tests
