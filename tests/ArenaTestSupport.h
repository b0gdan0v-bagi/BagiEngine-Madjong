#pragma once

#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Arena/ArenaLogs.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <cstdint>
#include <gtest/gtest.h>
#include <tests/ComputerTestSupport.h>
#include <tests/ShippedScene.h>

namespace BECore::Mahjong::Tests {

    /// The reference of Normal on each seat in turn against three random seats, the seeds `kStrengthFirstSeed` ..: what `ComputerStrengthTest`
    /// plays (through `Arena::PlayArenaHand`) and what the arena's own tests find again (`docs/bot-arena.md`). A change of the player
    /// that moves one of these moves the claim "the old numbers come out", so it is made here, once.
    inline constexpr uint32_t kStrengthFirstSeed = 4000;
    inline constexpr int kStrengthSeeds = 60;
    inline constexpr int kStrengthHands = 240;
    inline constexpr int kStrengthFocusWins = 190;
    inline constexpr int kStrengthRandomWins = 27;
    inline constexpr int kStrengthDrawn = 23;
    inline constexpr int kStrengthFocusPoints = 35270;
    inline constexpr int kStrengthFocusDeclared = 223;

    /// The player of a `--focus` spec; a spec the parser refuses fails the case with its text and gives a default player.
    inline Arena::ArenaPlayer PlayerOfSpec(StringView spec) {
        const std::expected<Arena::ArenaPlayer, String> player = Arena::ParseArenaPlayer(spec);
        EXPECT_TRUE(player.has_value()) << ToStd(spec) << ": " << (player.has_value() ? "" : player.error().c_str());
        return player.value_or(Arena::ArenaPlayer{});
    }

    /// A file of the network's goldens, `tests/golden/net/<file>` (`tools/net/golden.py` writes them).
    inline String GoldenNetPath(StringView file) {
        return String((Path(__FILE__).Parent() / "golden" / "net" / file).View());
    }

    /// The shipped bot profile of Normal (`config/bots/MahjongBotNormal.xml`).
    inline String ShippedProfilePath() {
        return String((ShippedConfigDirectory() / "bots" / "MahjongBotNormal.xml").View());
    }

    inline Arena::ArenaPlayer NormalArenaPlayer() {
        return PlayerOfSpec("normal");
    }

    inline Arena::ArenaPlayers FourNormalPlayers() {
        Arena::ArenaPlayers players;
        players.fill(NormalArenaPlayer());
        return players;
    }

    /// A log source that gives `files` whatever path it is asked for.
    inline Arena::LogSource LogSourceOf(Vector<Arena::LogFile> files) {
        return [files](StringView) -> std::expected<Vector<Arena::LogFile>, String> { return files; };
    }

    /// The window of seat 1 on East's 5p: it holds a pair of 5p and 4p 6p, so it may chow or pung and not kong. With `spent` every
    /// copy of every tile counts as visible.
    inline TableView ChowAndPungWindow(bool spent = false) {
        FixedWallSpec spec = SpecOf("1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ew Gd Rd", "5p Rd Gd Wd");
        spec.hands[kSeat1] = "4p 5p 5p 6p 1s 2s 7s 8s 3m 4m 8m 9m Ww";
        spec.loose = "9m 9s";
        HandModel model = MakeModel(spec);
        EXPECT_TRUE(model.Discard(kSeat0, T("5p")).has_value());
        EXPECT_EQ(model.GetPhase(), Phase::Claim);
        TableView view = MakeTableView(model, kSeat1);
        if (spent) {
            view.visible.fill(kCopiesPerTile);
        }
        return view;
    }

    /// East's own discard turn that the discard charts measure a row on (the valued discard differs from Normal's).
    inline TableView MeasuredTurn() {
        return MakeTableView(MakeModel(SpecOf("1p 2p 4p 5p 8p 8p 9p 1s 4s 4s 5s 7s Ew", "Wd Rd Wd 1p")), kSeat0);
    }

}  // namespace BECore::Mahjong::Tests
