#include "Hints.h"

#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/WaitReach.h>
#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        /// A hand that waits holds sets and one tile over (3n + 1 concealed tiles); with the tile to discard (3n + 2) it does not wait yet.
        constexpr size_t kWaitingRemainder = 1;

        const char* AdviceKey(const HandAction& advice, CallingName calling) noexcept {
            switch (advice.kind) {
                case ActionKind::Discard:
                    if (!advice.declareCalling) {
                        return "hints.advice.discard";
                    }
                    return calling == CallingName::Riichi ? "hints.advice.discardCalling.riichi" : "hints.advice.discardCalling";
                case ActionKind::DeclareWin:
                    return "hints.advice.win";
                case ActionKind::ConcealedKong:
                    return "hints.advice.concealedKong";
                case ActionKind::UpgradeKong:
                    return "hints.advice.upgradeKong";
                case ActionKind::Claim:
                    switch (advice.claim) {
                        case ClaimKind::Chow:
                            return "hints.advice.claimChow";
                        case ClaimKind::Pung:
                            return "hints.advice.claimPung";
                        case ClaimKind::Kong:
                            return "hints.advice.claimKong";
                        case ClaimKind::Mahjong:
                            return "hints.advice.claimMahjong";
                    }
                    break;
                case ActionKind::AbortDraw:
                    return "hints.advice.abortDraw";
                case ActionKind::Pass:
                    break;
            }
            return "hints.advice.pass";
        }

    }  // namespace

    Vector<WaitEntry> WaitingTiles(const TableView& view) {
        Vector<WaitEntry> entries;
        if (view.own.concealed.size() % kTilesPerSet != kWaitingRemainder) {
            return entries;
        }
        for (const Tile tile : WinningTilesReaching(view, view.own, {.yaku = PlaysForYaku(view, kNormalProfile)})) {
            entries.push_back({tile, UnseenCopies(view, tile)});
        }
        return entries;
    }

    Array<bool, kTileIdCount> DeclaringDiscards(const TableView& view) {
        Array<bool, kTileIdCount> declaring{};
        for (const HandAction& action : view.legal) {
            if (action.kind == ActionKind::Discard && action.declareCalling && action.tile.IsValid()) {
                declaring[action.tile.Id()] = true;
            }
        }
        return declaring;
    }

    Optional<HandAction> AdviceFor(const TableView& view) {
        if (view.legal.empty()) {
            return std::nullopt;
        }
        ComputerPlayer player(kAdviceSeed);
        return player.Choose(view);
    }

    int WaitCopies(const ClaimExplanation& claim) noexcept {
        int copies = 0;
        for (const TileCopies& wait : claim.waits) {
            copies += wait.unseen;
        }
        return copies;
    }

    String AdviceText(const UIStrings& strings, Tile pending, const HandAction& advice, CallingName calling) {
        const char* key = AdviceKey(advice, calling);
        switch (advice.kind) {
            case ActionKind::Discard:
            case ActionKind::ConcealedKong:
            case ActionKind::UpgradeKong:
                return Tr(strings, key, {{"tile", TileName(strings, advice.tile)}});
            case ActionKind::Claim:
                if (advice.claim == ClaimKind::Chow) {
                    // An action of the legal list always has a valid `chowFirst`; a made-up one names three invalid tiles.
                    const auto tiles = advice.chowFirst.IsValid() ? ChowTiles(advice.chowFirst) : Array<Tile, kTilesPerSet>{};
                    return Tr(strings, key, {{"first", TileName(strings, tiles[0])}, {"second", TileName(strings, tiles[1])}, {"third", TileName(strings, tiles[2])}});
                }
                if (advice.claim == ClaimKind::Pung || advice.claim == ClaimKind::Kong) {
                    return Tr(strings, key, {{"tile", TileName(strings, pending)}});
                }
                return Tr(strings, key);
            case ActionKind::DeclareWin:
            case ActionKind::Pass:
            case ActionKind::AbortDraw:
                break;
        }
        return Tr(strings, key);
    }

    bool HintsApply(bool hintsOn, bool tablePaused, const TableSession& session) {
        if (!hintsOn || tablePaused || session.GetPhase() != SessionPhase::Playing || session.HandoffPending()) {
            return false;
        }
        const Seat viewer = session.Viewer();
        return IsSeat(viewer) && session.KindOf(viewer) == SeatKind::Person;
    }

}  // namespace BECore::Mahjong
