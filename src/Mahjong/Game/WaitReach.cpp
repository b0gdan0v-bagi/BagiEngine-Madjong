#include "WaitReach.h"

#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>

namespace BECore::Mahjong {

    namespace {

        /// Whether the made-up win of `held` (3n + 1 tiles, `counts`) with `tile` by `source` is allowed and reaches the minimum.
        /// `open`: the copies of `tile` lying open (not counting the winning tile itself).
        bool WinAccepted(const TableView& view, const PlayerHand& base, const TileCounts& counts, Tile tile, WinSource source, int open) {
            if (!MaySeatWin(view.rules, true, source)) {
                return false;
            }
            PlayerHand hand;
            hand.melds = base.melds;
            hand.bonus = base.bonus;
            hand.discardCount = base.discardCount;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                for (int copy = 0; copy < counts[id]; ++copy) {
                    hand.concealed.push_back(Tile{id});
                }
            }
            hand.AddConcealed(tile);
            hand.callingDeclared = true;
            hand.callingAtDiscardCount = base.callingDeclared ? base.callingAtDiscardCount : base.discardCount;
            ScoreInput input;
            input.hand = eastl::move(hand);
            input.seatWind = view.seatWind;
            input.roundWind = view.roundWind;
            input.rules = view.rules;
            input.limit = AssumedLimit(view.rules);
            input.won = true;
            input.result.kind = ResultKind::Win;
            input.result.winner = view.seat;
            input.result.winningTile = tile;
            input.result.source = source;
            // The score does not depend on whose discard it is; any other seat will do.
            input.result.from = source == WinSource::SelfDraw ? view.seat : NextSeat(view.seat);
            input.visibleWinningTileCopies = open;
            return ReachesMinimum(view.rules, ScoreSeat(input));
        }

        Vector<Tile> Reaching(const TableView& view, const PlayerHand& base, const TileCounts& counts, int meldCount, const TileCounts& meldTiles) {
            Vector<Tile> waits = WinningTiles(counts, meldCount, meldTiles, view.rules.sevenPairsAnySuits);
            if (!AsksMinimum(view.rules)) {
                return waits;
            }
            // `visible` counts the seat's concealed tiles (a concealed kong's four too) and the discard it has just made; what the hand
            // `counts` does not hold of them lies open.
            TileCounts concealedKongs{};
            for (const Meld& meld : base.melds) {
                if (meld.concealed) {
                    concealedKongs[meld.first.Id()] = kCopiesPerTile;
                }
            }
            size_t kept = 0;
            for (const Tile tile : waits) {
                const uint8_t id = tile.Id();
                const int open = view.visible[id] - concealedKongs[id] - counts[id];
                if (WinAccepted(view, base, counts, tile, WinSource::SelfDraw, open) || WinAccepted(view, base, counts, tile, WinSource::Discard, open)) {
                    waits[kept++] = tile;
                }
            }
            waits.resize(kept);
            return waits;
        }

    }  // namespace

    Vector<Tile> WinningTilesReaching(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles) {
        return Reaching(view, view.own, counts, meldCount, meldTiles);
    }

    Vector<Tile> WinningTilesReaching(const TableView& view, const PlayerHand& hand) {
        return Reaching(view, hand, CountTiles(hand.concealed), static_cast<int>(hand.melds.size()), CountMeldTiles(hand.melds));
    }

}  // namespace BECore::Mahjong
