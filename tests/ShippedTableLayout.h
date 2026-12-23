#pragma once

#include <BECore/File/File.h>
#include <BECore/File/Path.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Table/TableLayout.h>
#include <Mahjong/Table/TableLayoutSpecXml.h>
#include <gtest/gtest.h>

// The game's `config/` is not mounted in the test environment, so the file is read from the source tree, as `ShippedScene.h` does for the scene.
namespace BECore::Mahjong::Tests {

    inline Path ShippedTableLayoutFile() {
        return Path(__FILE__).Parent().Parent() / "config" / "TableLayout.xml";
    }

    /// Loads the shipped file into `document`; false (and a failure of the test) when it cannot be read.
    inline bool LoadShippedTableLayoutDocument(pugi::xml_document& document) {
        const pugi::xml_parse_result result = document.load_file(ShippedTableLayoutFile().CStr());
        if (!result) {
            ADD_FAILURE() << ShippedTableLayoutFile().CStr() << ": " << result.description();
        }
        return static_cast<bool>(result);
    }

    /// The shipped file read by `ParseTableLayoutSpec`, each error a failure of the test that asks.
    inline TableLayoutSpecParse ReadShippedTableLayout() {
        pugi::xml_document document;
        TableLayoutSpecParse parse;
        if (LoadShippedTableLayoutDocument(document)) {
            parse = ParseTableLayoutSpec(document.document_element());
            for (const String& error : parse.errors) {
                ADD_FAILURE() << error.c_str();
            }
        }
        return parse;
    }

    /// The shipped spec, read once for the process.
    inline const TableLayoutSpec& ShippedTableLayoutSpec() {
        static const TableLayoutSpec spec = ReadShippedTableLayout().spec;
        return spec;
    }

    /// The counts of a hand's table as the table component fills them, for seat 0 as the viewer
    [[nodiscard]] inline TableInput InputOfModel(const HandModel& hand) {
        TableInput input;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PlayerHand& held = hand.GetHand(seat);
            input.concealedCount[seat] = static_cast<int>(held.concealed.size());
            input.melds[seat] = held.melds;
            input.bonusCount[seat] = static_cast<int>(held.bonus.size());
        }
        for (const DiscardEntry& entry : hand.Discards()) {
            input.discardSeats.push_back(entry.seat);
        }
        input.wallRemaining = static_cast<int>(hand.GetWall().Remaining());
        return input;
    }

    /// `MakeTableLayout` and `RebuildTableLayout` over the shipped spec, for the tests that do not choose the zones.
    [[nodiscard]] inline TableLayout MakeTableLayout(const TableInput& input, float viewWidth = kViewWidth, float viewHeight = kViewHeight) {
        return Mahjong::MakeTableLayout(input, ShippedTableLayoutSpec(), viewWidth, viewHeight);
    }

    inline void RebuildTableLayout(TableLayout& layout, const TableInput& input, float viewWidth = kViewWidth, float viewHeight = kViewHeight) {
        Mahjong::RebuildTableLayout(layout, input, ShippedTableLayoutSpec(), viewWidth, viewHeight);
    }

    /// The shipped spec with two more free regions in each shape, `test.first` and `test.second`, on ground no tile of the worst-case table
    /// reaches (a spec that passes `CheckTableLayoutSpec`): the pure tests of how regions are fitted and published do not depend on which
    /// regions the shipped file has.
    inline TableLayoutSpec ShippedSpecWithTestRegions() {
        TableLayoutSpec spec = ShippedTableLayoutSpec();
        ShapeSpec& landscape = spec.Shape(TableShape::Landscape);
        landscape.freeRegions.push_back(FreeRegion{"test.first", ZoneRect{0.01f, 0.01f, 0.2f, 0.1f}});
        landscape.freeRegions.push_back(FreeRegion{"test.second", ZoneRect{0.25f, 0.01f, 0.05f, 0.05f}});
        ShapeSpec& portrait = spec.Shape(TableShape::Portrait);
        portrait.freeRegions.push_back(FreeRegion{"test.first", ZoneRect{0.02f, 0.575f, 0.2f, 0.07f}});
        portrait.freeRegions.push_back(FreeRegion{"test.second", ZoneRect{0.7f, 0.5f, 0.2f, 0.1f}});
        ShapeSpec& narrow = spec.Shape(TableShape::Narrow);
        narrow.freeRegions.push_back(FreeRegion{"test.first", ZoneRect{0.01f, 0.01f, 0.1f, 0.08f}});
        narrow.freeRegions.push_back(FreeRegion{"test.second", ZoneRect{0.15f, 0.01f, 0.05f, 0.05f}});
        return spec;
    }

}  // namespace BECore::Mahjong::Tests
