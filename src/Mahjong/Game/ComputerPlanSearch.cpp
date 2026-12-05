#include "ComputerPlanSearch.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/ScoreHand.h>

namespace BECore::Mahjong {

    namespace {

        /// The seeds of a world are those of the search (`ComputerSearch.cpp`): world `w` is sampled with seed `2 w` of the decision
        /// and played at a table of the seed after it.
        constexpr uint32_t kPlanSeedsPerWorld = 2;
        constexpr uint32_t kPlanTableSeedOffset = 1;

        /// Below this effective number of rollouts a margin has no spread to be measured in.
        constexpr double kPlanMarginRollouts = 2.0;

        struct PlanWorld {
            HandModel model;
            uint32_t tableSeed = 0;
        };

        Optional<PlanWorld> SamplePlanWorld(const TableView& view, uint32_t base, int worldIndex) {
            const uint32_t index = static_cast<uint32_t>(worldIndex) * kPlanSeedsPerWorld;
            MahjongRng worldRng(DerivedSeed(base, index));
            Optional<HandModel> sampled = SampleWorld(view, worldRng);
            if (!sampled.has_value()) {
                return std::nullopt;
            }
            return PlanWorld{eastl::move(*sampled), DerivedSeed(base, index + kPlanTableSeedOffset)};
        }

        /// The points of `seat` when it plays `world` out by Normal with `plan` against three Normal players; nullopt when the model
        /// refuses a step (a defect of the sample, not a result).
        Optional<int> PlanRollout(const HandModel& world, Seat seat, int plan, uint32_t tableSeed) {
            BE_PROFILE_SCOPE("PlanSearch::Rollout");
            HandModel model = world;
            LevelProfile own = kNormalProfile;
            own.handPlan = plan;
            ComputerTable table(tableSeed, kNormalProfile, seat, own);
            if (!table.PlayHand(model).has_value()) {
                return std::nullopt;
            }
            return SettleHand(model).deltas[seat];
        }

        bool IsPlanReachableBySearch(const TableView& view, const LevelProfile& profile, int plan) noexcept {
            return ActiveHandPlan(view, PlanChooser(profile, plan)) == plan;
        }

        bool BeatsSpeed(const PlanDifference& difference, int margin) noexcept {
            if (difference.mean <= 0.0) {
                return false;
            }
            return margin <= 0 || (difference.effective >= kPlanMarginRollouts && difference.error > 0.0 && difference.mean > margin * kSearchMarginUnit * difference.error);
        }

    }  // namespace

    void PlanSample::Add(int difference) noexcept {
        ++count;
        sum += difference;
        squares += static_cast<int64_t>(difference) * difference;
    }

    PlanTableKey PlanTableKeyOf(const TableView& view) noexcept {
        PlanTableKey key;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PublicSeat& shown = view.seats[seat];
            key.seats[seat] = {static_cast<int>(shown.openMelds.size()), shown.concealedKongs, shown.callingDeclared};
        }
        key.target = PlanTargetSuit(view);
        return key;
    }

    void PlanEvidence::Add(const PlanTableKey& key, const PlanBatch& batch, int fadePercent, int keepChangedPercent) {
        const double kept = static_cast<double>(key == _key ? kPercentBase - fadePercent : keepChangedPercent) / kPercentBase;
        for (PlanBatch& earlier : _batches) {
            earlier.weight *= kept;
        }
        _batches.erase(eastl::remove_if(_batches.begin(), _batches.end(), [](const PlanBatch& earlier) { return earlier.weight <= 0.0; }), _batches.end());
        _batches.push_back(batch);
        _key = key;
    }

    PlanDifference PlanEvidence::DifferenceOf(int plan) const noexcept {
        PlanDifference result;
        if (plan < 0 || plan > kHandPlanMax) {
            return result;
        }
        const size_t index = static_cast<size_t>(plan);
        double weights = 0.0;
        double squaredWeights = 0.0;
        double sum = 0.0;
        for (const PlanBatch& batch : _batches) {
            const PlanSample& sample = batch.plans[index];
            weights += batch.weight * sample.count;
            squaredWeights += batch.weight * batch.weight * sample.count;
            sum += batch.weight * static_cast<double>(sample.sum);
        }
        if (weights <= 0.0 || squaredWeights <= 0.0) {
            return result;
        }
        result.mean = sum / weights;
        result.effective = weights * weights / squaredWeights;
        if (result.effective <= 1.0) {
            return result;
        }
        double spread = 0.0;
        for (const PlanBatch& batch : _batches) {
            const PlanSample& sample = batch.plans[index];
            spread += batch.weight * (static_cast<double>(sample.squares) - 2.0 * result.mean * static_cast<double>(sample.sum) + sample.count * result.mean * result.mean);
        }
        // Rounding can leave a spread of equal differences a hair below 0.
        const double variance = eastl::max(spread / weights, 0.0) * result.effective / (result.effective - 1.0);
        result.error = std::sqrt(variance / result.effective);
        return result;
    }

    int PlanEvidence::Choose(const Vector<int>& plans, int margin) noexcept {
        int best = kHandPlanSpeed;
        PlanDifference bestDifference;
        for (const int plan : plans) {
            if (plan == kHandPlanSpeed) {
                continue;
            }
            const PlanDifference difference = DifferenceOf(plan);
            if (difference.mean > bestDifference.mean) {
                best = plan;
                bestDifference = difference;
            }
        }
        const int chosen = BeatsSpeed(bestDifference, margin) ? best : kHandPlanSpeed;
        _chosen = chosen;
        return chosen;
    }

    LevelProfile PlanChooser(const LevelProfile& profile, int plan) noexcept {
        LevelProfile chooser = profile;
        chooser.handPlan = plan;
        chooser.planFromDiscard = 0;
        chooser.planByHand = false;
        chooser.planMemory = false;
        chooser.planLeaveFrom = 0;
        chooser.planLeaveAbove = 0;
        chooser.planDecideGap = 0;
        chooser.planDecideFrom = 0;
        chooser.planDecideUnlessLifted = false;
        chooser.planWorthMin = 0;
        chooser.searchWorlds = 0;
        chooser.searchCandidates = kSearchDefaultCandidates;
        chooser.searchMargin = 0;
        chooser.planSearchWorlds = 0;
        chooser.planSearchDealWorlds = 0;
        chooser.planSearchFade = 0;
        chooser.planSearchKeepChanged = 0;
        chooser.planSearchPungs = false;
        chooser.classicNet = false;
        return chooser;
    }

    HandAction ChooseByPlan(const TableView& view, MahjongRng& rng, const LevelProfile& profile, int plan) {
        const LevelProfile chooser = PlanChooser(profile, plan);
        return view.phase == Phase::Discard ? ChooseTurnAction(view, rng, chooser) : ChooseClaimAction(view, rng, chooser);
    }

    Vector<int> PlanSearchPlans(const TableView& view, const LevelProfile& profile) {
        Vector<int> plans;
        plans.push_back(kHandPlanSpeed);
        if (IsPlanReachableBySearch(view, profile, kHandPlanOneSuit)) {
            plans.push_back(kHandPlanOneSuit);
        }
        if (profile.planSearchPungs && IsPlanReachableBySearch(view, profile, kHandPlanPungs)) {
            plans.push_back(kHandPlanPungs);
        }
        return plans;
    }

    bool IsPlanSearchDecision(const TableView& view, const LevelProfile& profile) {
        if (profile.planSearchWorlds <= 0 || view.legal.empty() || view.own.callingDeclared) {
            return false;
        }
        switch (view.phase) {
            case Phase::Discard:
                if (FindAction(view, ActionKind::DeclareWin) != nullptr) {
                    return false;
                }
                break;
            case Phase::Claim:
            case Phase::RobKong:
                if (view.legal.size() < 2 || FindMahjong(view) != nullptr) {
                    return false;
                }
                break;
            case Phase::Finished:
                return false;
        }
        return PlanSearchPlans(view, profile).size() > 1;
    }

    int CurrentSearchPlan(const TableView& view, const LevelProfile& profile, const PlanEvidence& evidence) noexcept {
        const int chosen = evidence.ChosenPlan().value_or(kHandPlanSpeed);
        return IsPlanReachableBySearch(view, profile, chosen) ? chosen : kHandPlanSpeed;
    }

    PlanRun::PlanRun(const TableView& view, Vector<int> plans, Vector<HandAction> actions, uint32_t base, const LevelProfile& profile, const PlanEvidence& evidence)
        : _view(view), _plans(eastl::move(plans)), _actions(eastl::move(actions)), _base(base),
          _worlds(!evidence.ChosenPlan().has_value() && profile.planSearchDealWorlds > 0 ? profile.planSearchDealWorlds : profile.planSearchWorlds), _margin(profile.searchMargin),
          _fadePercent(profile.planSearchFade), _keepChangedPercent(profile.planSearchKeepChanged), _before(evidence), _after(evidence) {}

    void PlanRun::Count(const Vector<int>& values) noexcept {
        for (size_t i = 1; i < _plans.size(); ++i) {
            _batch.plans[static_cast<size_t>(_plans[i])].Add(values[i] - values.front());
        }
    }

    void PlanRun::Conclude() {
        _after.Add(PlanTableKeyOf(_view), _batch, _fadePercent, _keepChangedPercent);
        _after.Choose(_plans, _margin);
    }

    void PlanRun::NextWorld() {
        ++_worldIndex;
        _planIndex = 0;
        _sampled.reset();
        _row.clear();
        if (Done()) {
            Conclude();
        }
    }

    void PlanRun::Step() {
        BE_PROFILE_SCOPE("PlanRun::Step");
        if (Done()) {
            return;
        }
        if (_planIndex == 0) {
            Optional<PlanWorld> sampled = SamplePlanWorld(_view, _base, _worldIndex);
            if (!sampled.has_value()) {
                NextWorld();
                return;
            }
            _sampled = eastl::move(sampled->model);
            _tableSeed = sampled->tableSeed;
        }
        const Optional<int> value = PlanRollout(*_sampled, _view.seat, _plans[static_cast<size_t>(_planIndex)], _tableSeed);
        if (!value.has_value()) {
            // The world is dropped with its partial row, as a whole.
            NextWorld();
            return;
        }
        _row.push_back(*value);
        if (++_planIndex == static_cast<int>(_plans.size())) {
            Count(_row);
            NextWorld();
        }
    }

    SearchWorld PlanRun::PlayWorld(int index) const {
        BE_PROFILE_SCOPE("PlanRun::PlayWorld");
        SearchWorld world;
        if (index < 0 || index >= _worlds) {
            return world;
        }
        const Optional<PlanWorld> sampled = SamplePlanWorld(_view, _base, index);
        if (!sampled.has_value()) {
            return world;
        }
        world.values.reserve(_plans.size());
        for (const int plan : _plans) {
            const Optional<int> value = PlanRollout(sampled->model, _view.seat, plan, sampled->tableSeed);
            if (!value.has_value()) {
                world.values.clear();
                return world;
            }
            world.values.push_back(*value);
        }
        world.played = true;
        return world;
    }

    void PlanRun::Finish(Span<const SearchWorld> worlds) {
        if (!Untouched() || Done() || static_cast<int>(worlds.size()) != _worlds) {
            return;
        }
        for (const SearchWorld& world : worlds) {
            if (world.played && world.values.size() != _plans.size()) {
                return;
            }
        }
        for (const SearchWorld& world : worlds) {
            if (world.played) {
                Count(world.values);
            }
        }
        _worldIndex = _worlds;
        Conclude();
    }

    void PlanRun::RunWorlds(const WorldLoop& loop) {
        if (!Untouched() || Done()) {
            return;
        }
        Vector<SearchWorld> worlds(static_cast<size_t>(_worlds));
        loop(_worlds, [this, &worlds](int index) { worlds[static_cast<size_t>(index)] = PlayWorld(index); });
        Finish(worlds);
    }

    int PlanRun::ChosenPlan() const noexcept {
        return Done() ? _after.ChosenPlan().value_or(kHandPlanSpeed) : kHandPlanSpeed;
    }

    HandAction PlanRun::Result() const {
        const int chosen = ChosenPlan();
        for (size_t i = 0; i < _plans.size(); ++i) {
            if (_plans[i] == chosen) {
                return _actions[i];
            }
        }
        return _actions.front();
    }

    int PlanRun::StepsDone() const noexcept {
        return eastl::min(_worldIndex * static_cast<int>(_plans.size()) + _planIndex, StepsTotal());
    }

    int PlanRun::StepsTotal() const noexcept {
        return _worlds * static_cast<int>(_plans.size());
    }

    Optional<PlanRun> BeginPlanSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile, const PlanEvidence& evidence) {
        if (!IsPlanSearchDecision(view, profile)) {
            return std::nullopt;
        }
        Vector<int> plans = PlanSearchPlans(view, profile);
        Vector<HandAction> actions;
        actions.reserve(plans.size());
        for (const int plan : plans) {
            MahjongRng planRng = rng;
            actions.push_back(ChooseByPlan(view, planRng, profile, plan));
        }
        const uint32_t base = rng.Below(kSearchBaseSeedRange);
        return PlanRun(view, eastl::move(plans), eastl::move(actions), base, profile, evidence);
    }

}  // namespace BECore::Mahjong
