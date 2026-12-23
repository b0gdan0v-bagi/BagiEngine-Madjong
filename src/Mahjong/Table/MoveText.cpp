#include "MoveText.h"

#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Table/ScoreText.h>
#include <Mahjong/Table/SeatName.h>

namespace BECore::Mahjong {

    namespace {

        /// Whether the sentence of a concealed kong names the tile: it lies open and the caller knows it (`ShownKongTile`).
        bool NamesKongTile(const HandMove& move, const RuleSet& rules) noexcept {
            return rules.shownConcealedKong && move.tile.IsPlayable();
        }

        /// The key of the sentence of a kind of move.
        StringView KeyOf(const HandMove& move, const RuleSet& rules) noexcept {
            switch (move.kind) {
                case MoveKind::Discard:
                    if (!move.declaredCalling) {
                        return "move.discard";
                    }
                    return CallingNameOf(rules) == CallingName::Riichi ? "move.discardCalling.riichi" : "move.discardCalling";
                case MoveKind::ClaimChow:
                    return "move.chow";
                case MoveKind::ClaimPung:
                    return "move.pung";
                case MoveKind::ClaimKong:
                    return "move.kong";
                case MoveKind::ConcealedKong:
                    return NamesKongTile(move, rules) ? "move.concealedKong.shown" : "move.concealedKong";
                case MoveKind::UpgradeKong:
                    return "move.upgradeKong";
            }
            return "move.discard";
        }

    }  // namespace

    String MoveText(const UIStrings& strings, const HandMove& move, Wind seatWind, const RuleSet& rules) {
        if (!IsSeat(move.seat)) {
            return {};
        }
        const String seat = SeatName(strings, move.seat, seatWind);
        if (move.kind == MoveKind::ConcealedKong && !NamesKongTile(move, rules)) {
            return Tr(strings, KeyOf(move, rules), {{"seat", seat}});  // the tiles of a concealed kong that lies face down are not public
        }
        return Tr(strings, KeyOf(move, rules), {{"seat", seat}, {"tile", TileName(strings, move.tile)}});
    }

}  // namespace BECore::Mahjong
