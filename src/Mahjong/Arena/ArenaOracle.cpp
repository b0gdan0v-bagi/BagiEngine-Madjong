#include "ArenaOracle.h"

#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/HandShape.h>

namespace BECore::Mahjong::Arena {

    namespace {

        /// The kinds that complete the real concealed tiles of a declared seat other than `seat`.
        TileCounts DeclaredWinningKinds(const HandModel& hand, Seat seat) {
            TileCounts wins{};
            for (Seat other = 0; other < kSeatCount; ++other) {
                const PlayerHand& opponent = hand.GetHand(other);
                if (other == seat || !opponent.callingDeclared) {
                    continue;
                }
                for (const Tile tile : WinningTiles(opponent, hand.GetSettings().rules.sevenPairsAnySuits)) {
                    wins[tile.Id()] = 1;
                }
            }
            return wins;
        }

        /// The defence of `oracle-defence`: `normal` stands unless it discards, or upgrades a kong with, a tile a declared opponent
        /// wins on; then it is the best discard (`RateDiscards`' order: acceptance, then `KeepValue`, then the lowest id) among the listed
        /// discards of the same `declareCalling` that leave the same shanten and win for nobody. The shanten to keep is that of Normal's
        /// own discard, or, for a kong upgrade, the lowest a discard of the hand can leave. No such discard: Normal's action stands.
        HandAction Defend(const HandModel& hand, const TableView& view, const HandAction& normal) {
            if (view.phase != Phase::Discard || (normal.kind != ActionKind::Discard && normal.kind != ActionKind::UpgradeKong)) {
                return normal;
            }
            const TileCounts wins = DeclaredWinningKinds(hand, view.seat);
            if (wins[normal.tile.Id()] == 0) {
                return normal;
            }
            const Vector<DiscardOption> options = RateDiscards(CountTiles(view.own.concealed), MeldCountOf(view), view);
            if (options.empty()) {
                return normal;
            }
            int keepShanten = options.front().shanten;
            if (normal.kind == ActionKind::Discard) {
                for (const DiscardOption& option : options) {
                    if (SameKind(option.tile, normal.tile)) {
                        keepShanten = option.shanten;
                    }
                }
            }
            for (const DiscardOption& option : options) {
                if (option.shanten != keepShanten || wins[option.tile.Id()] != 0) {
                    continue;
                }
                // The listed face of the kind, the plain one first
                const auto safe = eastl::find_if(view.legal.begin(), view.legal.end(), [&option, &normal](const HandAction& action) {
                    return action.kind == ActionKind::Discard && action.declareCalling == normal.declareCalling && SameKind(action.tile, option.tile);
                });
                if (safe != view.legal.end()) {
                    return *safe;
                }
            }
            return normal;
        }

    }  // namespace

    WorldSource MakeTrueWorlds(const HandModel& hand, bool wallOrderKnown) {
        return [real = hand.Capture(), wallOrderKnown](const TableView&, MahjongRng& rng) -> Optional<HandModel> {
            HandState world = real;
            if (!wallOrderKnown) {
                const size_t looseCount = world.loose.size();
                const size_t liveCount = world.live.size();
                // The open dora indicators head the dead wall and everybody sees them: they stay.
                const size_t openCount = static_cast<size_t>(world.openIndicators);
                Vector<Tile> wall = world.loose;
                wall.insert(wall.end(), world.live.begin(), world.live.end());
                wall.insert(wall.end(), world.dead.begin() + openCount, world.dead.end());
                rng.Shuffle(wall);
                world.loose.assign(wall.begin(), wall.begin() + looseCount);
                world.live.assign(wall.begin() + looseCount, wall.begin() + looseCount + liveCount);
                world.dead.resize(openCount);
                world.dead.insert(world.dead.end(), wall.begin() + looseCount + liveCount, wall.end());
            }
            std::expected<HandModel, String> restored = HandModel::Restore(eastl::move(world));
            if (!restored.has_value()) {
                return std::nullopt;
            }
            return eastl::move(*restored);
        };
    }

    TableView TrueAcceptanceView(const HandModel& hand, Seat seat) {
        TableView view = MakeTableView(hand, seat);
        TileCounts drawable{};
        for (const Tile tile : hand.GetWall().LiveTiles()) {
            ++drawable[tile.Id()];
        }
        for (const Tile tile : hand.GetWall().LooseTiles()) {
            ++drawable[tile.Id()];
        }
        for (uint8_t id = 0; id < kKindCount; ++id) {
            view.visible[id] = static_cast<uint8_t>(kCopiesPerTile - drawable[id]);
        }
        return view;
    }

    HandAction ChooseOracle(const HandModel& hand, Seat seat, const ArenaPlayer& player, ComputerPlayer& computer, const WorldLoop* worlds) {
        switch (player.oracle) {
            case OracleKind::Acceptance:
                return FinishDecision(computer, computer.Begin(TrueAcceptanceView(hand, seat)), worlds);
            case OracleKind::Defence: {
                const TableView view = MakeTableView(hand, seat);
                return Defend(hand, view, FinishDecision(computer, computer.Begin(view), worlds));
            }
            case OracleKind::Hands:
            case OracleKind::WholeHand:
                return FinishDecision(computer, computer.Begin(MakeTableView(hand, seat)), worlds, MakeTrueWorlds(hand, player.oracle == OracleKind::WholeHand));
            case OracleKind::None:
                break;
        }
        return FinishDecision(computer, computer.Begin(MakeTableView(hand, seat)), worlds);
    }

}  // namespace BECore::Mahjong::Arena
