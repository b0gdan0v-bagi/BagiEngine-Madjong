#pragma once

#include <Common/Printers.h>
#include <Common/Require.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/FixedWall.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Game/PlayerHand.h>
#include <Mahjong/Game/Seats.h>
#include <Mahjong/Game/Tile.h>
#include <Mahjong/Game/TileSet.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest.h>

/**
 * A wall laid out tile by tile for a test, so that it knows what every seat holds and what comes next: `Game/FixedWall.h` (the
 * layout, the padding, the clamping) with the tiles written in the notation of `ParseTiles` ("1p 2p 3p Ew Rd F1 T4"). Header
 * only; the rules tests of the hand (deal, turn, claims, kongs) build their walls with it.
 *
 * Whatever is wrong with a spec (a fifth copy, a bonus tile without `flowers`, a hand that is not 13 tiles, a text that does not
 * read, a `liveAfterDeal` out of range) fails the test (`ADD_FAILURE`) and the wall is built as well as it can be.
 */
namespace BECore::Mahjong::Tests {

    /// What a fixed wall holds, as texts: the members of `FixedDeal` (`hands[seat]`, `live`, `loose`, `dora`, `ura`, `liveAfterDeal`) in
    /// notation.
    struct FixedWallSpec {
        Array<String, kSeatCount> hands;
        String live;
        String loose;
        String dora;
        String ura;
        Optional<int> liveAfterDeal;
    };

    namespace FixedWallDetail {

        /// The tiles of a text; a bad text fails the test and gives no tiles.
        inline Vector<Tile> Parse(const String& text, const char* what) {
            const Optional<Vector<Tile>> tiles = ParseTiles(text);
            if (!tiles.has_value()) {
                ADD_FAILURE() << "FixedWallSpec." << what << ": cannot read the tiles \"" << text << "\"";
                return {};
            }
            return *tiles;
        }

    }  // namespace FixedWallDetail

    /// The deal of `spec`, dealt from `east`.
    inline FixedDeal MakeFixedDeal(const FixedWallSpec& spec, Seat east = 0) {
        FixedDeal deal;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            deal.hands[seat] = FixedWallDetail::Parse(spec.hands[seat], "hands");
        }
        deal.live = FixedWallDetail::Parse(spec.live, "live");
        deal.loose = FixedWallDetail::Parse(spec.loose, "loose");
        deal.dora = FixedWallDetail::Parse(spec.dora, "dora");
        deal.ura = FixedWallDetail::Parse(spec.ura, "ura");
        deal.east = east;
        deal.liveAfterDeal = spec.liveAfterDeal;
        return deal;
    }

    /// The four hands of the sample position with nothing laid in the wall: no bonus tile and at most two copies of a kind.
    inline FixedWallSpec MakeSampleHandsSpec() {
        FixedWallSpec spec;
        spec.hands[0] = "1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s";
        spec.hands[1] = "1m 2m 3m 4m 5m 6m 7m 8m 9m Ew Sw Ww Nw";
        spec.hands[2] = "1p 2p 3p 4p 5p 6p 7p 8p 9p Rd Wd Gd Ew";
        spec.hands[3] = "5s 6s 7s 8s 9s 1m 2m 3m 4m 5m 6m 7m 8m";
        return spec;
    }

    /// `MakeSampleHandsSpec` with the tiles that come next (`Gd Gd 9m`) and the start of the loose reserve (`4s 5s`).
    inline FixedWallSpec MakeSampleSpec() {
        FixedWallSpec spec = MakeSampleHandsSpec();
        spec.live = "Gd Gd 9m";
        spec.loose = "4s 5s";
        return spec;
    }

    /// The uneven scores of the sample position.
    inline constexpr SeatScores kSampleScores = {250, 120, -40, 900};

    /// A position of a match under way (`handsPlayed` hands counted, `kSampleScores`) on the deal of `spec`.
    inline FixedStart MakeSamplePosition(Seat east = 0, int handsPlayed = 0, const FixedWallSpec& spec = MakeSampleSpec()) {
        FixedStart state;
        state.deal = MakeFixedDeal(spec, east);
        state.handsPlayed = handsPlayed;
        state.scores = kSampleScores;
        return state;
    }

    /// The default settings with `flowers` as given.
    inline MahjongSettings SettingsWithFlowers(bool flowers) {
        MahjongSettings settings;
        settings.flowers = flowers;
        return settings;
    }

    /// The ids of the tiles, in their order.
    inline Vector<int> TileIds(const Vector<Tile>& tiles) {
        Vector<int> ids;
        for (const Tile tile : tiles) {
            ids.push_back(tile.Id());
        }
        return ids;
    }

    /// The ids of the tiles of a text; a text that does not read fails the case.
    inline Vector<int> TileIds(const String& text) {
        return TileIds(BECore::Tests::Require(ParseTiles(text)));
    }

    inline Vector<int> SortedTileIds(const Vector<Tile>& tiles) {
        Vector<int> ids = TileIds(tiles);
        eastl::sort(ids.begin(), ids.end());
        return ids;
    }

    inline Vector<int> SortedTileIds(const String& text) {
        return SortedTileIds(BECore::Tests::Require(ParseTiles(text)));
    }

    /// The ids of every tile of the wall: the loose reserve, then the live wall, then the dead wall, each in its order.
    inline Vector<int> WallTileIds(const Wall& wall) {
        Vector<int> ids;
        for (const Tile tile : wall.LooseTiles()) {
            ids.push_back(tile.Id());
        }
        for (const Tile tile : wall.LiveTiles()) {
            ids.push_back(tile.Id());
        }
        for (const Tile tile : wall.DeadWall()) {
            ids.push_back(tile.Id());
        }
        return ids;
    }

    /// The ids of every tile held by the hands (concealed and bonus) and left in the wall, sorted.
    inline Vector<int> EveryTileId(const Array<PlayerHand, kSeatCount>& hands, const Wall& wall) {
        Vector<int> ids = WallTileIds(wall);
        for (const PlayerHand& hand : hands) {
            for (const Tile tile : hand.concealed) {
                ids.push_back(tile.Id());
            }
            for (const Tile tile : hand.bonus) {
                ids.push_back(tile.Id());
            }
        }
        eastl::sort(ids.begin(), ids.end());
        return ids;
    }

    /// The wall of `spec` (`BuildFixedWall`); each problem fails the test.
    inline Wall MakeFixedWall(const FixedWallSpec& spec, bool flowers, Seat east = 0, WallShape shape = {}, bool redFives = false) {
        FixedWallBuild build = BuildFixedWall(MakeFixedDeal(spec, east), flowers, shape, redFives);
        for (const FixedDealProblem& problem : build.problems) {
            if (problem.member.empty()) {
                ADD_FAILURE() << "FixedWallSpec: " << ToStd(problem.what);
            } else {
                ADD_FAILURE() << "FixedWallSpec." << ToStd(problem.member) << " " << ToStd(problem.what);
            }
        }
        return eastl::move(build.wall);
    }

    /**
     * @brief A started hand on the fixed wall of `spec`: the winds follow counter-clockwise from `east` (that seat is the dealer and
     *        takes the first tile), `flowers` is the setting of the hand (it also decides the size of the wall).
     */
    inline HandModel MakeModel(const FixedWallSpec& spec, Seat east = 0, Wind roundWind = Wind::East, bool flowers = false) {
        HandModel model;
        const HandStatus begun = model.Begin(SettingsWithFlowers(flowers), MakeFixedWall(spec, flowers, east), MakeSeatWinds(east), roundWind);
        EXPECT_TRUE(begun.has_value()) << "MakeModel: Begin refused the hand";
        return model;
    }

}  // namespace BECore::Mahjong::Tests
