#pragma once

#include <Mahjong/Online/MahjongSeatedGame.h>
#include <Mahjong/Online/OnlineTable.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>
#include <tests/HandTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongOnlineTestSupport.h>
#include <tests/RiichiTestSupport.h>

/** A room whose match is a written position under `riichi`, played by hand up to the ends the tests of the online table need. */
namespace BECore::Mahjong::Tests::RiichiRooms {

    inline constexpr uint64_t kSeed = 11;
    inline constexpr int kStartScore = 25000;
    inline constexpr int kHonba = 2;
    inline constexpr int kStakes = 1;
    inline constexpr int kWestRound = 8;

    /// East holds four 1m and waits on the 5p once it has made the kong, South waits on the east wind, West waits on the 5p too,
    /// North holds the red five and two plain ones. East draws a 9s, South the plain 5p.
    inline FixedWallSpec KongSpec() {
        FixedWallSpec spec;
        spec.hands[kSeat0] = "1m 1m 1m 1m Rd Rd Rd 4p 6p 1s 2s 3s Nw";
        spec.hands[kSeat1] = "2m 3m 4m 6m 7m 8m 2s 3s 4s 6s 7s 8s Ew";
        spec.hands[kSeat2] = "Wd Wd Wd 4p 6p 2m 3m 4m 4s 5s 6s 9p 9p";
        spec.hands[kSeat3] = "0p 5p 5p 2m 4m 7m 1s 4s 7s Ew Sw Ww Gd";
        spec.live = "9s 5p 6m";
        spec.loose = "Nw";
        spec.dora = "7p 8m";
        spec.ura = "3m 3p";
        return spec;
    }

    /// East, South and West wait, North does not; the live wall ends after the draws of East and South.
    inline FixedWallSpec LastTilesSpec(const char* live) {
        FixedWallSpec spec = KongSpec();
        spec.hands[kSeat0] = "1m 1m 1m Rd Rd Rd 4p 6p 1s 2s 3s Nw Nw";
        spec.live = live;
        spec.liveAfterDeal = 2;
        return spec;
    }

    /// A room whose match is `spec` under riichi, after `handsPlayed` counted hands.
    inline MahjongSeatedGame RiichiRoom(const FixedWallSpec& spec, int handsPlayed = 0, const SeatScores& scores = {kStartScore, kStartScore, kStartScore, kStartScore}) {
        MahjongSeatedGame game = StartedGame(kSeed, kShortMatchOptions);
        FixedStart start = MakeSamplePosition(kSeat0, handsPlayed, spec);
        start.scores = scores;
        start.honba = kHonba;
        start.tableStakes = kStakes;
        const auto started = game.GetMatch().Start(RiichiSettings(), kSeed, start);
        EXPECT_TRUE(started.has_value());
        game.AnnounceChange();
        return game;
    }

    inline void Perform(MahjongSeatedGame& game, int seat, const HandAction& action) {
        const auto done = PerformSeatText(game, seat, ActionText(action));
        ASSERT_TRUE(done.has_value()) << "seat " << seat << ": " << (done ? "" : done.error().message.c_str());
    }

    inline void Discard(MahjongSeatedGame& game, const char* tile, bool declares = false) {
        Perform(game, game.GetMatch().Hand().CurrentSeat(), HandAction::MakeDiscard(T(tile), declares));
    }

    inline void PassRest(MahjongSeatedGame& game) {
        while (game.GetMatch().Hand().GetPhase() == Phase::Claim) {
            Perform(game, game.GetMatch().Hand().PendingClaimSeats().front(), HandAction::MakePass());
        }
    }

    inline std::expected<void, OnlineViewError> Read(StringView view, StringView actions, OnlineTable& table) {
        const ParsedDoc viewDoc(view);
        const ParsedDoc actionsDoc(actions);
        return ReadOnlineView(viewDoc, actionsDoc, table);
    }

    inline OnlineTable TableOf(const MahjongSeatedGame& game, int seat) {
        OnlineTable table;
        const auto read = Read(ViewTextOf(game, seat), ActionsTextOf(game, seat), table);
        EXPECT_TRUE(read.has_value()) << (read ? "" : String(read.error().text.c_str()).c_str());
        return table;
    }

    /// East declares its kong; the discard after it declares when asked. Then South draws the 5p.
    inline void KongThenSouthDraws(MahjongSeatedGame& game, bool declares) {
        Perform(game, kSeat0, HandAction::MakeConcealedKong(T("1m")));
        Discard(game, "9s", declares);
        PassRest(game);
    }

    /// North takes South's 5p with its red one, East and West having passed.
    inline MahjongSeatedGame PlayedHand(int handsPlayed = 0) {
        MahjongSeatedGame game = RiichiRoom(KongSpec(), handsPlayed);
        KongThenSouthDraws(game, false);
        Discard(game, "5p");
        Perform(game, kSeat0, HandAction::MakePass());
        Perform(game, kSeat2, HandAction::MakePass());
        Perform(game, kSeat3, HandAction::MakeClaim(ClaimKind::Pung, Tile{}, true));
        return game;
    }

    /// East and West take the 5p South declares with.
    inline MahjongSeatedGame TwoWinners() {
        MahjongSeatedGame game = RiichiRoom(KongSpec());
        KongThenSouthDraws(game, true);
        Discard(game, "5p", true);
        Perform(game, kSeat0, HandAction::MakeClaim(ClaimKind::Mahjong));
        Perform(game, kSeat2, HandAction::MakeClaim(ClaimKind::Mahjong));
        PassRest(game);
        return game;
    }

    inline MahjongSeatedGame DrawnAtTheWall(const char* live, const char* east, const char* south) {
        MahjongSeatedGame game = RiichiRoom(LastTilesSpec(live));
        Discard(game, east);
        PassRest(game);
        Discard(game, south);
        PassRest(game);
        return game;
    }

    inline MahjongSeatedGame NineTerminals() {
        FixedWallSpec spec = KongSpec();
        spec.hands[kSeat0] = "1p 9p 1s 9s 1m 9m Ew Sw Ww 2p 3p 4p 6p";
        spec.live = "3p";
        MahjongSeatedGame game = RiichiRoom(spec);
        Perform(game, kSeat0, HandAction::MakeAbortDraw());
        return game;
    }

}  // namespace BECore::Mahjong::Tests::RiichiRooms
