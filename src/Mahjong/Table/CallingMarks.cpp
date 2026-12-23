#include "CallingMarks.h"

#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/WaitReach.h>

namespace BECore::Mahjong {

    Array<bool, kTileIdCount> KeepsWaitingDiscards(const TableView& view) {
        Array<bool, kTileIdCount> keeps{};
        if (!IsSeat(view.seat) || !view.own.callingDeclared || view.phase != Phase::Discard || view.currentSeat != view.seat || view.legal.empty()) {
            return keeps;
        }
        TileCounts counts = CountTiles(view.own.concealed);
        const int meldCount = static_cast<int>(view.own.melds.size());
        const TileCounts meldTiles = CountMeldTiles(view.own.melds);
        for (int id = 0; id < kKindCount; ++id) {
            // A locked hand discards the tile it has drawn alone, though another would keep the wait too
            if (counts[id] == 0 ||
                (IsHandLocked(view) && eastl::none_of(view.legal.begin(), view.legal.end(), [id](const HandAction& action) { return action.kind == ActionKind::Discard && action.tile.Id() == id; }))) {
                continue;
            }
            --counts[id];
            // Where no minimum is asked the cheap shape test says it all; under one a tile whose win scores too little is no wait.
            keeps[id] = AsksMinimum(view.rules) ? !WinningTilesReaching(view, counts, meldCount, meldTiles).empty() : IsWaiting(counts, meldCount, meldTiles, view.rules.sevenPairsAnySuits);
            ++counts[id];
        }
        return keeps;
    }

}  // namespace BECore::Mahjong
