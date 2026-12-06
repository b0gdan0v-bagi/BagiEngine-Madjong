#include "ArenaPlanFailures.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Shanten.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>

namespace BECore::Mahjong::Arena {

    namespace {

        bool IsChowPungOrKong(const HandAction& action) noexcept {
            return action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong;
        }

        /// Whether the points or the end of the hand differ between the plan run and the comparator.
        bool Differs(const PlanHandTrace& trace) noexcept {
            return trace.points != trace.comparatorPoints || !(trace.end == trace.comparatorEnd);
        }

        /// Plays the seed `first + index` for the focus player on each seat, with the plan (traced) and as the comparator.
        String PlayFailuresSeed(const PlanFailuresConfig& config, int index, Vector<PlanHandTrace>& traces, Vector<int>& different) {
            BE_PROFILE_SCOPE("Arena::PlanFailuresSeed");
            const ArenaConfig& arena = config.arena;
            const uint32_t seed = arena.first + static_cast<uint32_t>(index);
            const ArenaPlayer& focus = arena.focus.front();
            const ArenaPlayer comparator = ComparatorOf(focus);
            ArenaPlayers players;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                PlanHandTrace& trace = traces[static_cast<size_t>(index) * kSeatCount + static_cast<size_t>(seat)];
                trace.seed = seed;
                trace.seat = seat;

                players.fill(arena.others);
                players[seat] = focus;
                PlanTraceObserver traceObserver(seat, focus.profile, trace);
                const HandObserver observer = [&traceObserver](const HandModel& hand, Seat actor) { traceObserver(hand, actor); };
                const std::expected<HandRecord, String> played = PlayArenaHand(seed, arena.settings, players, false, nullptr, &observer);
                if (!played.has_value()) {
                    return Format("{}: {}", focus.name.c_str(), played.error().c_str());
                }
                trace.points = played->deltas[seat];
                trace.end = EndOfRecord(*played);

                players[seat] = comparator;
                const std::expected<HandRecord, String> compared = PlayArenaHand(seed, arena.settings, players);
                if (!compared.has_value()) {
                    return Format("{}: {}", comparator.name.c_str(), compared.error().c_str());
                }
                trace.comparatorPoints = compared->deltas[seat];
                trace.comparatorEnd = EndOfRecord(*compared);

                if (!trace.active && Differs(trace)) {
                    ++different[static_cast<size_t>(index)];
                }
            }
            return {};
        }

    }  // namespace

    PlanHandEnd EndOfRecord(const HandRecord& record) {
        PlanHandEnd end;
        end.winner = record.winner;
        end.from = record.from;
        end.oneSuit = eastl::find(record.winKinds.begin(), record.winKinds.end(), ScoreKind::OneSuitWithHonours) != record.winKinds.end() ||
                      eastl::find(record.winKinds.begin(), record.winKinds.end(), ScoreKind::OneSuitNoHonours) != record.winKinds.end();
        return end;
    }

    ArenaPlayer ComparatorOf(const ArenaPlayer& focus) {
        ArenaPlayer comparator = focus;
        comparator.profile.handPlan = kHandPlanSpeed;
        comparator.profile.planFromDiscard = 0;
        comparator.profile.planByHand = false;
        comparator.profile.planMemory = false;
        comparator.profile.planLeaveFrom = 0;
        comparator.profile.planLeaveAbove = 0;
        comparator.profile.planDecideGap = 0;
        comparator.profile.planDecideFrom = 0;
        comparator.profile.planDecideUnlessLifted = false;
        comparator.profile.planWorthMin = 0;
        comparator.name = Format("{} without its plan", focus.name.c_str());
        return comparator;
    }

    void PlanTraceObserver::operator()(const HandModel& hand, Seat actor) {
        if (actor != _seat) {
            return;
        }
        const TableView view = MakeTableView(hand, _seat);
        const bool paid = _profile.planWorthMin == 0 || _worth.Pays(view.rules, _profile.planWorthMin);
        const bool active = paid && ActiveHandPlan(view, _profile) != kHandPlanSpeed;
        const bool ownTurn = view.phase == Phase::Discard;

        if (_seenDecision && active != _wasActive) {
            if (active) {
                ++_trace.onSwitches;
                _trace.reactivations += _hasOff ? 1 : 0;
            } else {
                ++_trace.offSwitches;
                _hasOff = true;
            }
        }
        _seenDecision = true;
        _wasActive = active;

        if (active && !_trace.active) {
            const SuitHonourCount count = CountSuitsAndHonours(view.own.concealed, view.own.melds);
            _trace.active = true;
            _trace.first = {view.own.discardCount, PlanShantenOfView(view), Shanten(CountTiles(view.own.concealed), MeldCountOf(view)), count.honours, count.longestSuit + count.honours, ownTurn};
        }

        if (ownTurn) {
            // The first view of a discard number: a kong leaves a second turn at the same number.
            const size_t point = static_cast<size_t>(eastl::clamp(view.own.discardCount, 0, static_cast<int>(kPlanTurnPoints) - 1));
            if (!_trace.turns[point].seen) {
                _trace.turns[point] = {true, active, static_cast<int8_t>(PlanShantenOfView(view))};
            }
        } else if (active && view.phase == Phase::Claim && eastl::any_of(view.legal.begin(), view.legal.end(), IsChowPungOrKong) && !PlanAllowsClaim(view, _profile.handPlan)) {
            ++_trace.refusedClaims;
        }
    }

    String ValidatePlanFailuresConfig(const PlanFailuresConfig& config) {
        const ArenaConfig& arena = config.arena;
        if (String problem = ValidateArenaConfig(arena); !problem.empty()) {
            return problem;
        }
        if (arena.focus.size() != 1) {
            return Format("the plan failures follow one focus player, not {}", arena.focus.size());
        }
        const ArenaPlayer& focus = arena.focus.front();
        if (focus.random || focus.net || focus.netSearch.has_value() || focus.oracle != OracleKind::None) {
            return Format("the plan failures follow a computer player, not {}", focus.name.c_str());
        }
        if (focus.profile.classicNet) {
            return Format("the plan failures follow a computer player of knobs, and {} is the network under the classic rules (classicNet): set classicNet=0", focus.name.c_str());
        }
        if (focus.profile.planSearchWorlds > 0) {
            return Format("{} chooses its plan by rollouts (planSearchWorlds), which the view alone does not tell: the plan hands would be missed", focus.name.c_str());
        }
        if (focus.profile.handPlan != kHandPlanOneSuit) {
            return Format("{} does not play the one-suit plan (its handPlan is {}, not {}), so it has no plan hands to follow", focus.name.c_str(), focus.profile.handPlan, kHandPlanOneSuit);
        }
        if (focus.profile.planMemory) {
            return Format("{} plays its plan from a memory of the deal, which the view alone does not tell: the plan hands would be missed", focus.name.c_str());
        }
        if (focus.profile.planDecideGap != 0 || focus.profile.planDecideFrom != 0) {
            return Format(
                "{} decides once whether to play its plan (planDecideGap, planDecideFrom), which the view alone does not tell: a refused hand would be counted as a plan hand with no difference",
                focus.name.c_str());
        }
        return {};
    }

    std::expected<PlanFailuresResult, String> RunPlanFailures(const PlanFailuresConfig& config) {
        if (String problem = ValidatePlanFailuresConfig(config); !problem.empty()) {
            return std::unexpected(eastl::move(problem));
        }
        const size_t seedCount = static_cast<size_t>(config.arena.count);
        PlanFailuresResult result;
        result.config = config;
        result.traces.resize(seedCount * kSeatCount);
        Vector<int> different(seedCount, 0);
        const String error = Tools::PlaySeeds(config.arena.count, config.arena.jobs, [&] { return [&](int index) { return PlayFailuresSeed(config, index, result.traces, different); }; });
        if (!error.empty()) {
            return std::unexpected(error);
        }
        for (const int count : different) {
            result.neverActiveDifferent += count;
        }
        return result;
    }

}  // namespace BECore::Mahjong::Arena
