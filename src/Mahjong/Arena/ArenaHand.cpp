#include "ArenaHand.h"

#include <Mahjong/Arena/ArenaNetSearch.h>
#include <Mahjong/Arena/ArenaOracle.h>
#include <Mahjong/Game/ScoreHand.h>

namespace BECore::Mahjong::Arena {

    namespace {

        String Where(uint32_t seed, Seat seat) {
            return Format("seed {} seat {}", seed, static_cast<int>(seat));
        }

        void AddKinds(const ScoreBreakdown& breakdown, Vector<ScoreKind>& kinds) {
            for (const ScoreLine& line : breakdown.lines) {
                if (eastl::find(kinds.begin(), kinds.end(), line.kind) == kinds.end()) {
                    kinds.push_back(line.kind);
                }
            }
        }

        void FillResult(const HandModel& hand, const HandSettlement& settlement, HandRecord& record) {
            record.kind = settlement.kind;
            record.east = settlement.east;
            if (hand.Result().has_value()) {
                record.source = hand.Result()->source;
                record.from = hand.Result()->from;
            }
            record.winner = settlement.winner;
            record.scores = settlement.scores;
            record.deltas = settlement.deltas;
            record.alsoWon = settlement.alsoWon;
            if (IsSeat(settlement.winner)) {
                AddKinds(settlement.breakdowns[settlement.winner], record.winKinds);
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (settlement.alsoWon[seat]) {
                    AddKinds(settlement.breakdowns[seat], record.alsoWonKinds[seat]);
                }
                record.declared[seat] = hand.GetHand(seat).callingDeclared;
            }
        }

        /// Adds the plan `player` follows by its search, if it has chosen one, to what the seat has chosen in the hand. The player's
        /// plan changes only at a thinking decision, so asking after every decision of the seat misses none.
        void NoteSearchedPlan(const ComputerPlayer& player, SearchedPlans& plans) {
            const Optional<int> plan = player.SearchedPlan();
            if (!plan.has_value()) {
                return;
            }
            if (!plans.first.has_value()) {
                plans.first = *plan;
            }
            plans.chosen[static_cast<size_t>(*plan)] = true;
        }

        /// Runs `decide` in the zone of its kind of decision. The zone is around the whole call, so the clock that `decide` reads for
        /// `--time` never counts what the zone costs.
        template <typename TDecide>
        auto InDecisionZone(Phase phase, TDecide&& decide) {
            if (phase == Phase::Discard) {
                BE_PROFILE_SCOPE("Arena::DiscardTurn");
                return decide();
            }
            BE_PROFILE_SCOPE("Arena::ClaimWindow");
            return decide();
        }

    }  // namespace

    HandAction FinishDecision(ComputerPlayer& player, PlayerDecision decision, const WorldLoop* worlds, WorldSource source, IntrusivePtr<const ComputerNet> rolloutNet) {
        if (decision.action.has_value()) {
            return *decision.action;
        }
        if (decision.planRun.has_value()) {
            const HandAction chosen = PlayRun(*decision.planRun, worlds);
            player.Absorb(decision);
            return chosen;
        }
        ASSERT(decision.run.has_value(), "a decision with neither an action nor a run");
        if (source) {
            [[maybe_unused]] const bool taken = decision.run->UseWorldSource(eastl::move(source));
            ASSERT(taken, "a run did not take its source of worlds");
        }
        if (rolloutNet != nullptr) {
            [[maybe_unused]] const bool taken = decision.run->UseRolloutNet(eastl::move(rolloutNet));
            ASSERT(taken, "a run did not take its network of rollouts");
        }
        return PlayRun(*decision.run, worlds);
    }

    ArenaDeal MakeArenaDeal(uint32_t seed, const MahjongSettings& settings) {
        MahjongRng wallRng(seed);
        const Seat east = static_cast<Seat>(seed % kSeatCount);
        return {MakeWall(wallRng, settings, east), east};
    }

    std::expected<HandRecord, String> PlayArenaHand(uint32_t seed, const MahjongSettings& settings, const ArenaPlayers& players, bool timing, const WorldLoop* worlds, const HandObserver* observer) {
        BE_PROFILE_SCOPE("Arena::Hand");
        for (const ArenaPlayer& player : players) {
            if (const Optional<String> refusal = NetSearchRulesRefusal(player, settings)) {
                return std::unexpected(Format("seed {}: {}", seed, *refusal));
            }
        }
        ArenaDeal deal = MakeArenaDeal(seed, settings);
        HandModel hand;
        if (!hand.Begin(settings, eastl::move(deal.wall), MakeSeatWinds(deal.east), kArenaRoundWind).has_value()) {
            return std::unexpected(Format("seed {}: the hand did not begin", seed));
        }

        // A random seat's player is never asked, so it draws nothing.
        Array<ComputerPlayer, kSeatCount> computers{ComputerPlayer(SeatSeed(seed, 0), players[0].profile), ComputerPlayer(SeatSeed(seed, 1), players[1].profile),
                                                    ComputerPlayer(SeatSeed(seed, 2), players[2].profile), ComputerPlayer(SeatSeed(seed, 3), players[3].profile)};
        MahjongRng randomRng(seed * kRandomSeatSeedFactor + kRandomSeatSeedOffset);
        // The base seeds of the seats of `base=net` searches, apart from the seats' computer players, which such a seat never asks.
        Array<MahjongRng, kSeatCount> netSearchRngs{MahjongRng(SeatSeed(seed, 0)), MahjongRng(SeatSeed(seed, 1)), MahjongRng(SeatSeed(seed, 2)), MahjongRng(SeatSeed(seed, 3))};

        HandRecord record;
        int steps = 0;
        while (hand.GetPhase() != Phase::Finished) {
            if (++steps > kArenaStepLimit) {
                return std::unexpected(Format("seed {}: the hand does not end", seed));
            }
            const Seat actor = ComputerTable::NextActor(hand);
            if (!IsSeat(actor)) {
                return std::unexpected(Format("seed {}: nobody is to act", seed));
            }
            if (observer != nullptr) {
                (*observer)(hand, actor);
            }
            const ArenaPlayer& player = players[actor];
            const std::expected<HandAction, String> action = InDecisionZone(hand.GetPhase(), [&]() -> std::expected<HandAction, String> {
                const auto started = timing ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
                HandAction chosen;
                if (player.random) {
                    const Vector<HandAction> legal = hand.LegalActions(actor);
                    if (legal.empty()) {
                        return std::unexpected(Format("{}: the random seat has no legal action", Where(seed, actor)));
                    }
                    chosen = ChooseSeekWin(legal, randomRng);
                } else {
                    const TableView view = MakeTableView(hand, actor);
                    if (view.legal.empty()) {
                        return std::unexpected(Format("{}: the computer seat has no legal action", Where(seed, actor)));
                    }
                    if (player.net) {
                        chosen = ChooseByNet(view, *player.net);
                    } else if (player.netSearch.has_value()) {
                        const NetSearch& search = *player.netSearch;
                        chosen = search.base == NetSearchBase::Net
                                     ? ChooseNetSearch(view, search, netSearchRngs[actor], worlds)
                                     : FinishDecision(computers[actor], computers[actor].Begin(view), worlds, {}, search.netRollouts ? search.net : IntrusivePtr<const ComputerNet>());
                    } else if (player.oracle != OracleKind::None) {
                        chosen = ChooseOracle(hand, actor, player, computers[actor], worlds);
                    } else {
                        chosen = FinishDecision(computers[actor], computers[actor].Begin(view), worlds);
                    }
                }
                if (timing) {
                    const int64_t spent = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started).count();
                    record.nanoseconds[actor] += spent;
                    record.slowestNanoseconds[actor] = eastl::max(record.slowestNanoseconds[actor], spent);
                }
                return chosen;
            });
            if (!action.has_value()) {
                return std::unexpected(action.error());
            }
            NoteSearchedPlan(computers[actor], record.searchedPlans[actor]);
            ++record.decisions[actor];
            const HandStatus applied = hand.Apply(actor, *action);
            if (!applied.has_value()) {
                return std::unexpected(Format("{}: the model refused the action ({})", Where(seed, actor), EnumUtils<HandError>::ToString(applied.error())));
            }
        }

        if (observer != nullptr) {
            (*observer)(hand, kNoSeat);
        }
        FillResult(hand, SettleHand(hand), record);
        return record;
    }

}  // namespace BECore::Mahjong::Arena
