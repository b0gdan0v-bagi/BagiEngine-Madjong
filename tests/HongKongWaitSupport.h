#pragma once

#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/Rules/RulePresets.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>
#include <tests/OwnDrawsTestSupport.h>

/// The positions of `HongKongWaitTest` and `HongKongHintsTest`: views made by hand (no model) of a seat that waits under the rules of
/// `hong-kong`. An open pung of 5p has no fan of its own and one of white dragons has 1, a self-draw and "no flower" add 1 each, so the
/// 5p hand wins by a self-draw with 2 fan (under the minimum of 3) and the dragon hand with 3.
namespace BECore::Mahjong::Tests {

    inline RuleSet HongKongRules() {
        const RulePreset* preset = FindRulePreset("hong-kong");
        EXPECT_NE(preset, nullptr);
        MahjongSettings settings;
        if (preset != nullptr) {
            ApplyPreset(settings, *preset);
        }
        return settings.rules;
    }

    inline void AddOpenPung(TableView& view, const char* tile) {
        view.own.melds.push_back(ClaimedPungOfText(tile, kSeat1));
        view.visible[T(tile).Id()] += 3;
    }

    /// East's turn: `hand` (the tiles after the pungs, one of them to discard), the open pungs `pungs` laid, the rules `rules`.
    inline TableView TurnView(const char* hand, std::initializer_list<const char*> pungs, const RuleSet& rules) {
        TableView view = MakeView(hand);
        for (const char* pung : pungs) {
            AddOpenPung(view, pung);
        }
        view.rules = rules;
        ListDiscards(view);
        return view;
    }

    /// East's answer to the discard `pending` of South: `hand` is the 3n + 1 tiles it holds, `pungs` its open pungs.
    inline TableView ClaimView(const char* hand, std::initializer_list<const char*> pungs, const char* pending, const RuleSet& rules) {
        TableView view = MakeView(hand);
        view.phase = Phase::Claim;
        view.currentSeat = kSeat1;
        view.pendingTile = T(pending);
        ++view.visible[view.pendingTile.Id()];
        for (const char* pung : pungs) {
            AddOpenPung(view, pung);
        }
        view.rules = rules;
        view.legal = {HandAction::MakePass(), HandAction::MakeClaim(ClaimKind::Pung)};
        return view;
    }

    // The hand of three chows and a tile that waits tanki on 2p; the drawn Nw is the discard. With the pung of 5p the win is 2 fan.
    inline constexpr const char* kTankiTurn = "1s 2s 3s 4m 5m 6m 7s 8s 9s 2p Nw";
    // Two open pungs and a chow, a pair of 5m and a pair of white dragons: it waits on 5m and Wd; only the pair of dragons makes a set
    // that is worth a fan.
    inline constexpr const char* kShanponTurn = "1s 2s 3s 5m 5m Wd Wd Nw";
    // Three chows and a pair of red dragons beside the open pung: it waits on 6s and 9s and may pung the red dragon.
    inline constexpr const char* kPairWindow = "1s 2s 3s 4m 5m 6m 7s 8s Rd Rd";

}  // namespace BECore::Mahjong::Tests
