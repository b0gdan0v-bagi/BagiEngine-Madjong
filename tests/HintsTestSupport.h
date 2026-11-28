#pragma once

#include <Mahjong/Game/Tile.h>
#include <Mahjong/Table/HintCard.h>
#include <gtest/gtest.h>
#include <initializer_list>
#include <tests/ComputerTestSupport.h>

/// What the tests of the hints, the coach and the calling marks share; no scene (the scene's card is `CoachCardTestSupport.h`).
namespace BECore::Mahjong::Tests {

    // 123s 456s 789m 5p 6p and a pair of east winds: waits on 4p and 7p.
    inline constexpr const char* kTwoSidedWait = "1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p Ew Ew";

    /// East has thrown the red dragon that completes seat 1, which has declared the calling hand.
    inline HandModel WonWindowModel() {
        HandModel model = MakeModel(SouthWindowSpec("Rd Rd 1s 2s 3s 4s 5s 6s 7m 8m 9m 4p 4p", "9p Wd Gd Nw Rd"));
        EXPECT_TRUE(Lap(model, "9p Wd Gd Nw", {kSeat1}));
        EXPECT_TRUE(model.Discard(kSeat0, T("Rd")).has_value());
        return model;
    }

    /// East is to act with its first live tile drawn. The two values of `swapped` differ only in what East cannot see: the other hands
    /// change seats and the rest of the live wall changes order.
    inline HandModel SwappedOthersModel(bool swapped) {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "1s 2s 3s 4s 5s 6s 7m 8m 9m 5p 6p 6p Ew";
        spec.hands[kSeat1] = swapped ? kQuiet3 : kQuiet1;
        spec.hands[kSeat2] = swapped ? kQuiet1 : kQuiet2;
        spec.hands[kSeat3] = swapped ? kQuiet2 : kQuiet3;
        spec.live = Format("Ew {}", (swapped ? "Gd Wd Nw" : "Nw Wd Gd"));
        return MakeModel(spec);
    }

    inline Set<int> Ids(std::initializer_list<const char*> tiles) {
        Set<int> ids;
        for (const char* tile : tiles) {
            ids.insert(T(tile).Id());
        }
        return ids;
    }

    /// The ids of the tiles set in `marks` (`DeclaringDiscards`, `KeepsWaitingDiscards`), to compare with `Ids`.
    inline Set<int> MarkedIds(const Array<bool, kTileIdCount>& marks) {
        Set<int> marked;
        for (size_t id = 0; id < marks.size(); ++id) {
            if (marks[id]) {
                marked.insert(static_cast<int>(id));
            }
        }
        return marked;
    }

    /// A row of a card as one string: the cells joined by `|`, the tiles in notation.
    inline String RowText(const CardRow& row) {
        String tiles;
        for (const Tile tile : row.tiles) {
            if (tile.IsValid()) {
                AppendFormat(tiles, "{} ", ToString(tile));
            }
        }
        return Format("{}|{}|{}|{}|{}", row.who, tiles, row.move, row.steps, row.useful);
    }

    /// Everything a card says: the title, the head, a string per row (`RowText`), the lines under them.
    inline Vector<String> TextOf(const HintCard& card) {
        Vector<String> text{card.title, card.now};
        for (const CardRow& row : card.rows) {
            text.push_back(RowText(row));
        }
        for (const String& line : card.footer) {
            text.push_back(line);
        }
        return text;
    }

}  // namespace BECore::Mahjong::Tests
