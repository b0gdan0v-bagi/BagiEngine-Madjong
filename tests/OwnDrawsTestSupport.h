#pragma once

#include <Common/Require.h>
#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/OwnDraws.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>

/**
 * What the tests of the own-draws evaluator share: views made by hand, with no model behind them, so that a case knows every tile
 * the seat has seen; the lookup and the comparison of the rated discards; melds written as tile texts. Header only.
 */
namespace BECore::Mahjong::Tests {

    inline constexpr int kDepth = 2;
    inline constexpr int kLongWall = 60;

    /// Replaces the listed actions of `view`: a plain discard of every kind held, and the declaring one where the tiles left wait.
    inline void ListDiscards(TableView& view) {
        view.legal.clear();
        const int meldCount = MeldCountOf(view);
        const TileCounts meldTiles = CountMeldTiles(view.own.melds);
        TileCounts counts = CountTiles(view.own.concealed);
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (counts[id] == 0) {
                continue;
            }
            view.legal.push_back(HandAction::MakeDiscard(Tile{id}));
            --counts[id];
            if (IsWaiting(counts, meldCount, meldTiles)) {
                view.legal.push_back(HandAction::MakeDiscard(Tile{id}, true));
            }
            ++counts[id];
        }
    }

    /// East's view on its turn with the 14 tiles `hand`, the tiles `pile` lying open, `live` tiles in the wall. Nothing else is
    /// visible. The listed actions are those of `ListDiscards`.
    inline TableView MakeView(const char* hand, const char* pile = "", int live = kLongWall) {
        TableView view;
        view.seat = kSeat0;
        view.phase = Phase::Discard;
        view.currentSeat = kSeat0;
        view.seatWind = Wind::East;
        view.roundWind = Wind::East;
        view.own.concealed = BECore::Tests::Require(ParseTiles(hand));
        eastl::sort(view.own.concealed.begin(), view.own.concealed.end());
        for (const Tile tile : view.own.concealed) {
            ++view.visible[tile.Id()];
        }
        const Vector<Tile> open = BECore::Tests::Require(ParseTiles(pile));
        for (const Tile tile : open) {
            ++view.visible[tile.Id()];
        }
        view.liveCount = live;
        ListDiscards(view);
        return view;
    }

    /// The rating of the discard of `tile`, null when `values` has none.
    inline const DiscardValue* Find(const Vector<DiscardValue>& values, Tile tile) {
        const auto found = eastl::find_if(values.begin(), values.end(), [tile](const DiscardValue& value) { return value.tile == tile; });
        return found == values.end() ? nullptr : &*found;
    }

    inline const DiscardValue* Find(const Vector<DiscardValue>& values, const char* tile) {
        return Find(values, T(tile));
    }

    /// The same discards in the same order with every number equal.
    inline void ExpectEqual(const Vector<DiscardValue>& a, const Vector<DiscardValue>& b) {
        ASSERT_EQ(a.size(), b.size());
        for (size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].tile, b[i].tile) << "entry " << i;
            EXPECT_EQ(a[i].winChance, b[i].winChance) << "entry " << i;
            EXPECT_EQ(a[i].meanWinScore, b[i].meanWinScore) << "entry " << i;
            EXPECT_EQ(a[i].valueWhenNotWinning, b[i].valueWhenNotWinning) << "entry " << i;
            EXPECT_EQ(a[i].expected, b[i].expected) << "entry " << i;
        }
    }

    /// A pung of `tile` claimed from the discard of seat `from`.
    inline Meld ClaimedPungOfText(const char* tile, Seat from) {
        Meld meld;
        meld.kind = MeldKind::Pung;
        meld.first = T(tile);
        meld.claimed = T(tile);
        meld.from = from;
        meld.fromDiscard = true;
        return meld;
    }

    /// A kong of `tile` declared from the hand.
    inline Meld ConcealedKongOfText(const char* tile) {
        Meld meld;
        meld.kind = MeldKind::Kong;
        meld.concealed = true;
        meld.first = T(tile);
        return meld;
    }

}  // namespace BECore::Mahjong::Tests
