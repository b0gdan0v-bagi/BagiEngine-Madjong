#include "ComputerSearch.h"

#include <EASTL/sort.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/ScoreHand.h>

namespace BECore::Mahjong {

    uint32_t DerivedSeed(uint32_t base, uint32_t index) {
        MahjongRng mixer(base * kSearchSeedMixer + index);
        return mixer.Below(std::numeric_limits<uint32_t>::max());
    }

    namespace {

        /// A discard that could be a candidate: how good the rest is (lower shanten, higher acceptance or waiting copies, lower keep value).
        struct RankedDiscard {
            HandAction action;
            int shanten = 0;
            int score = 0;
            int keep = 0;
        };

        bool IsListedBefore(const RankedDiscard& a, const RankedDiscard& b) noexcept {
            if (a.shanten != b.shanten) {
                return a.shanten < b.shanten;
            }
            if (a.score != b.score) {
                return a.score > b.score;
            }
            if (a.keep != b.keep) {
                return a.keep < b.keep;
            }
            return a.action.tile.Id() < b.action.tile.Id();
        }

        bool Contains(const Vector<HandAction>& actions, const HandAction& action) {
            return eastl::find(actions.begin(), actions.end(), action) != actions.end();
        }

        /// Adds `action` when there is room and it is not there yet.
        void Add(Vector<HandAction>& actions, const HandAction& action, int maxCount) {
            if (static_cast<int>(actions.size()) < maxCount && !Contains(actions, action)) {
                actions.push_back(action);
            }
        }

        void AddRanked(Vector<HandAction>& actions, Vector<RankedDiscard>& ranked, int maxCount) {
            eastl::sort(ranked.begin(), ranked.end(), IsListedBefore);
            for (const RankedDiscard& discard : ranked) {
                Add(actions, discard.action, maxCount);
            }
        }

        /// The listed discards with `declareCalling == declaring` that leave a waiting hand, ranked by the unseen copies they wait on (the
        /// list `ComputerTurn.h` makes for steps 2 and 4 of the turn, so the candidates are ranked as Normal ranks them). The shape's wait
        /// on purpose: a candidate is only tried, and a dead wait loses in the rollouts.
        Vector<RankedDiscard> RankedWaitingDiscards(const TableView& view, bool declaring) {
            Vector<RankedDiscard> ranked;
            for (const WaitingDiscard& discard : WaitingDiscards(view, declaring, false, false)) {
                ranked.push_back({HandAction::MakeDiscard(discard.tile, declaring), 0, discard.copies, discard.keep});
            }
            return ranked;
        }

        /// The listed plain discards within `kSearchShantenSlack` of the best shanten, ranked by the shanten and the acceptance of the rest.
        Vector<RankedDiscard> NearBestDiscards(const TableView& view, const HandAim& aim) {
            TileCounts counts = CountTiles(view.own.concealed);
            const int melds = MeldCountOf(view);
            const ValueTiles values = ValueTilesOf(view);
            const ShantenHand hand(counts, melds);
            Vector<RankedDiscard> ranked;
            int best = std::numeric_limits<int>::max();
            for (const HandAction& action : view.legal) {
                if (action.kind != ActionKind::Discard || action.declareCalling || WastesRedFive(view, action)) {
                    continue;
                }
                const int shanten = aim.DistanceWithout(hand, counts, melds, action.tile.Id());
                --counts[action.tile.Id()];
                ranked.push_back({action, shanten, AcceptanceOf(view, counts, melds, aim), KeepValue(view, action.tile, values, aim.PlaysForYaku())});
                ++counts[action.tile.Id()];
                best = eastl::min(best, shanten);
            }
            ranked.erase(eastl::remove_if(ranked.begin(), ranked.end(), [best](const RankedDiscard& d) { return d.shanten > best + kSearchShantenSlack; }), ranked.end());
            return ranked;
        }

        /// Each world uses two derived seeds: the index of the world's own `MahjongRng` and, one after it, the seed of the rollout table.
        constexpr uint32_t kSeedsPerWorld = 2;
        constexpr uint32_t kRolloutSeedOffset = 1;

        /// World `worldIndex` of a decision: the sampled hand and the seed of its rollout table. Both `Step()` and `PlayWorld()` take
        /// it from here, so the two ways cannot draw differently. nullopt when the view does not fit a sample (or the source answers
        /// nothing). A non-null `source` makes the world instead of `SampleWorld`, from the same rng.
        struct SampledWorld {
            HandModel model;
            uint32_t tableSeed = 0;
        };

        Optional<SampledWorld> SampleWorldOf(const TableView& view, uint32_t base, int worldIndex, const WorldSource* source) {
            const uint32_t index = static_cast<uint32_t>(worldIndex) * kSeedsPerWorld;
            MahjongRng worldRng(DerivedSeed(base, index));
            Optional<HandModel> sampled = source != nullptr ? (*source)(view, worldRng) : SampleWorld(view, worldRng);
            if (!sampled.has_value()) {
                return std::nullopt;
            }
            return SampledWorld{eastl::move(*sampled), DerivedSeed(base, index + kRolloutSeedOffset)};
        }

        /// The most actions a rollout by a network may take before it counts as stuck (the arena's `kArenaStepLimit`).
        constexpr int kRolloutNetStepLimit = 2000;

        /// Plays `model` to its end with `net` choosing for every seat; false when the model refuses an action, a seat has nothing to
        /// choose from or the hand does not end.
        bool PlayHandByNet(HandModel& model, const ComputerNet& net) {
            for (int steps = 0; model.GetPhase() != Phase::Finished; ++steps) {
                const Seat actor = ComputerTable::NextActor(model);
                if (steps >= kRolloutNetStepLimit || !IsSeat(actor)) {
                    return false;
                }
                const TableView view = MakeTableView(model, actor);
                if (view.legal.empty() || !model.Apply(actor, ChooseByNet(view, net)).has_value()) {
                    return false;
                }
            }
            return true;
        }

        /// The points of `seat` when `action` is applied in `world` and the hand is played out, by four Normal players with `tableSeed`
        /// or, with `net`, by the network on every seat; nullopt when the model refuses a step (a defect of the sample, not a result).
        Optional<int> Rollout(const HandModel& world, Seat seat, const HandAction& action, uint32_t tableSeed, const ComputerNet* net) {
            BE_PROFILE_SCOPE("Search::Rollout");
            HandModel model = world;
            if (!model.Apply(seat, action).has_value()) {
                return std::nullopt;
            }
            if (net != nullptr) {
                if (!PlayHandByNet(model, *net)) {
                    return std::nullopt;
                }
            } else {
                ComputerTable table(tableSeed, kNormalProfile);
                if (!table.PlayHand(model).has_value()) {
                    return std::nullopt;
                }
            }
            return SettleHand(model).deltas[seat];
        }

        /// The paired difference of a candidate to the baseline over the worlds: the mean and the standard error of the mean.
        struct PairedDifference {
            double mean = 0.0;
            double error = 0.0;
        };

        PairedDifference Difference(const Vector<int>& candidate, const Vector<int>& baseline) {
            const size_t n = baseline.size();
            PairedDifference result;
            for (size_t i = 0; i < n; ++i) {
                result.mean += static_cast<double>(candidate[i] - baseline[i]);
            }
            result.mean /= static_cast<double>(n);
            if (n > 1) {
                double squares = 0.0;
                for (size_t i = 0; i < n; ++i) {
                    const double d = static_cast<double>(candidate[i] - baseline[i]) - result.mean;
                    squares += d * d;
                }
                result.error = std::sqrt(squares / static_cast<double>(n - 1) / static_cast<double>(n));
            }
            return result;
        }

        /// Whether the advantage is clear enough to leave the Normal choice: above 0, and above the margin in tenths of the error.
        bool BeatsMargin(const PairedDifference& difference, int margin) noexcept {
            if (difference.mean <= 0.0) {
                return false;
            }
            return margin <= 0 || (difference.error > 0.0 && difference.mean > margin * kSearchMarginUnit * difference.error);
        }

        /// The profile of the baseline: the same numbers with the search off.
        LevelProfile WithoutSearch(const LevelProfile& profile) {
            LevelProfile plain = profile;
            plain.searchWorlds = 0;
            return plain;
        }

    }  // namespace

    Vector<HandAction> TurnCandidates(const TableView& view, const HandAction& baseline, int maxCount, const HandAim& aim) {
        Vector<HandAction> candidates;
        Add(candidates, baseline, maxCount);
        if (baseline.kind == ActionKind::Discard && baseline.declareCalling) {
            Vector<RankedDiscard> declaring = RankedWaitingDiscards(view, true);
            AddRanked(candidates, declaring, maxCount);
        } else if (baseline.kind == ActionKind::Discard && view.own.callingDeclared) {
            Vector<RankedDiscard> keeping = RankedWaitingDiscards(view, false);
            AddRanked(candidates, keeping, maxCount);
        } else {
            for (const HandAction& action : view.legal) {
                if (action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong) {
                    Add(candidates, action, maxCount);
                }
            }
            Vector<RankedDiscard> near = NearBestDiscards(view, aim);
            AddRanked(candidates, near, maxCount);
        }
        return candidates;
    }

    Vector<HandAction> ClaimCandidates(const TableView& view, const HandAction& baseline, int maxCount, const HandAim& aim) {
        struct RankedClaim {
            HandAction action;
            DiscardRating after;
            int rank = 0;
            size_t order = 0;
        };
        Vector<HandAction> candidates;
        Add(candidates, baseline, maxCount);
        Add(candidates, HandAction::MakePass(), maxCount);
        const ValueTiles values = ValueTilesOf(view);
        Vector<RankedClaim> claims;
        for (const HandAction& action : view.legal) {
            if (action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong && !WastesRedFive(view, action)) {
                claims.push_back({action, RateClaim(view, action, values, aim), ClaimRank(action.claim), claims.size()});
            }
        }
        eastl::sort(claims.begin(), claims.end(), [](const RankedClaim& a, const RankedClaim& b) {
            if (a.after.shanten != b.after.shanten) {
                return a.after.shanten < b.after.shanten;
            }
            if (a.after.acceptance != b.after.acceptance) {
                return a.after.acceptance > b.after.acceptance;
            }
            return a.rank != b.rank ? a.rank > b.rank : a.order < b.order;
        });
        for (const RankedClaim& claim : claims) {
            Add(candidates, claim.action, maxCount);
        }
        return candidates;
    }

    SearchRun::SearchRun(const TableView& view, Vector<HandAction> candidates, uint32_t base, const LevelProfile& profile)
        : _view(view), _candidates(eastl::move(candidates)), _base(base), _worlds(profile.searchWorlds), _margin(profile.searchMargin), _values(_candidates.size()) {}

    bool SearchRun::Done() const noexcept {
        return _worldIndex >= _worlds;
    }

    int SearchRun::StepsDone() const noexcept {
        return eastl::min(_worldIndex * StepsPerWorld() + _candidateIndex, StepsTotal());
    }

    int SearchRun::StepsTotal() const noexcept {
        return _worlds * StepsPerWorld();
    }

    int SearchRun::StepsPerWorld() const noexcept {
        return static_cast<int>(_candidates.size());
    }

    void SearchRun::NextWorld() {
        ++_worldIndex;
        _candidateIndex = 0;
        _sampled.reset();
        _row.clear();
    }

    void SearchRun::Step() {
        BE_PROFILE_SCOPE("SearchRun::Step");
        if (Done()) {
            return;
        }
        if (_candidateIndex == 0) {
            Optional<SampledWorld> sampled = SampleWorldOf(_view, _base, _worldIndex, Source());
            if (!sampled.has_value()) {
                NextWorld();
                return;
            }
            _sampled = eastl::move(sampled->model);
            _tableSeed = sampled->tableSeed;
            _row.clear();
        }
        const Optional<int> value = Rollout(*_sampled, _view.seat, _candidates[static_cast<size_t>(_candidateIndex)], _tableSeed, _rolloutNet.Get());
        if (!value.has_value()) {
            // A defect of the sample: the world is dropped with its partial row, as a whole.
            NextWorld();
            return;
        }
        _row.push_back(*value);
        if (++_candidateIndex == StepsPerWorld()) {
            for (size_t i = 0; i < _row.size(); ++i) {
                _values[i].push_back(_row[i]);
            }
            NextWorld();
        }
    }

    int SearchRun::WorldCount() const noexcept {
        return _worlds;
    }

    bool SearchRun::Untouched() const noexcept {
        return _worldIndex == 0 && _candidateIndex == 0;
    }

    bool SearchRun::UseWorldSource(WorldSource source) {
        if (!source || !Untouched() || Done()) {
            return false;
        }
        _source = New<SharedSource>(eastl::move(source));
        return true;
    }

    bool SearchRun::HasWorldSource() const noexcept {
        return _source != nullptr;
    }

    bool SearchRun::UseRolloutNet(IntrusivePtr<const ComputerNet> net) {
        if (net == nullptr || !Untouched() || Done()) {
            return false;
        }
        _rolloutNet = eastl::move(net);
        return true;
    }

    bool SearchRun::HasRolloutNet() const noexcept {
        return _rolloutNet != nullptr;
    }

    const WorldSource* SearchRun::Source() const noexcept {
        return _source != nullptr ? &_source->source : nullptr;
    }

    SearchWorld SearchRun::PlayWorld(int index) const {
        BE_PROFILE_SCOPE("SearchRun::PlayWorld");
        SearchWorld world;
        if (index < 0 || index >= _worlds) {
            return world;
        }
        const Optional<SampledWorld> sampled = SampleWorldOf(_view, _base, index, Source());
        if (!sampled.has_value()) {
            return world;
        }
        world.values.reserve(_candidates.size());
        for (const HandAction& candidate : _candidates) {
            const Optional<int> value = Rollout(sampled->model, _view.seat, candidate, sampled->tableSeed, _rolloutNet.Get());
            if (!value.has_value()) {
                // A defect of the sample: the world is dropped with its partial row, as `Step()` drops it.
                world.values.clear();
                return world;
            }
            world.values.push_back(*value);
        }
        world.played = true;
        return world;
    }

    void SearchRun::Finish(Span<const SearchWorld> worlds) {
        if (!Untouched() || Done() || static_cast<int>(worlds.size()) != _worlds) {
            return;
        }
        for (const SearchWorld& world : worlds) {
            if (world.played && world.values.size() != _candidates.size()) {
                return;
            }
        }
        for (const SearchWorld& world : worlds) {
            if (!world.played) {
                continue;
            }
            for (size_t i = 0; i < world.values.size(); ++i) {
                _values[i].push_back(world.values[i]);
            }
        }
        _worldIndex = _worlds;
    }

    void SearchRun::RunWorlds(const WorldLoop& loop) {
        if (!Untouched() || Done()) {
            return;
        }
        Vector<SearchWorld> worlds(static_cast<size_t>(_worlds));
        loop(_worlds, [this, &worlds](int index) { worlds[static_cast<size_t>(index)] = PlayWorld(index); });
        Finish(worlds);
    }

    const Vector<HandAction>& SearchRun::Candidates() const noexcept {
        return _candidates;
    }

    const Vector<Vector<int>>& SearchRun::Values() const noexcept {
        return _values;
    }

    int SearchRun::DroppedWorlds() const noexcept {
        return _values.empty() ? _worlds : _worlds - static_cast<int>(_values.front().size());
    }

    HandAction SearchRun::Result() const {
        if (_values.front().empty()) {
            // No world could be made (the view does not fit the rules of a sample): Normal's choice, after the one draw.
            return _candidates.front();
        }
        size_t best = 0;
        PairedDifference bestDifference;
        for (size_t i = 1; i < _candidates.size(); ++i) {
            const PairedDifference difference = Difference(_values[i], _values.front());
            if (difference.mean > bestDifference.mean) {
                best = i;
                bestDifference = difference;
            }
        }
        return BeatsMargin(bestDifference, _margin) ? _candidates[best] : _candidates.front();
    }

    Optional<SearchRun> BeginTurnSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        if (profile.searchWorlds <= 0 || profile.searchCandidates < kSearchMinCandidates || view.phase != Phase::Discard || view.legal.empty() || FindAction(view, ActionKind::DeclareWin) != nullptr) {
            return std::nullopt;
        }
        MahjongRng baselineRng = rng;
        const HandAction baseline = ChooseTurnAction(view, baselineRng, WithoutSearch(profile));
        Vector<HandAction> candidates = TurnCandidates(view, baseline, profile.searchCandidates, HandAim(view, profile));
        if (static_cast<int>(candidates.size()) < kSearchMinCandidates) {
            return std::nullopt;
        }
        return SearchRun(view, eastl::move(candidates), rng.Below(kSearchBaseSeedRange), profile);
    }

    Optional<SearchRun> BeginClaimSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        if (profile.searchWorlds <= 0 || profile.searchCandidates < kSearchMinCandidates || view.legal.empty() || (view.phase != Phase::Claim && view.phase != Phase::RobKong) ||
            FindMahjong(view) != nullptr) {
            return std::nullopt;
        }
        MahjongRng baselineRng = rng;
        const HandAction baseline = ChooseClaimAction(view, baselineRng, WithoutSearch(profile));
        Vector<HandAction> candidates = ClaimCandidates(view, baseline, profile.searchCandidates, HandAim(view, profile));
        if (static_cast<int>(candidates.size()) < kSearchMinCandidates) {
            return std::nullopt;
        }
        return SearchRun(view, eastl::move(candidates), rng.Below(kSearchBaseSeedRange), profile);
    }

    Optional<SearchRun> BeginSearchOver(const TableView& view, Vector<HandAction> actions, uint32_t baseSeed, int worlds, int margin) {
        if (view.legal.empty() || actions.empty() || worlds < 1) {
            return std::nullopt;
        }
        LevelProfile profile = kNormalProfile;
        profile.searchWorlds = worlds;
        profile.searchMargin = margin;
        return SearchRun(view, eastl::move(actions), baseSeed, profile);
    }

    namespace {

        Optional<HandAction> RunToEnd(Optional<SearchRun> run) {
            if (!run.has_value()) {
                return std::nullopt;
            }
            while (!run->Done()) {
                run->Step();
            }
            return run->Result();
        }

    }  // namespace

    Optional<HandAction> SearchTurnAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        return RunToEnd(BeginTurnSearch(view, rng, profile));
    }

    Optional<HandAction> SearchClaimAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
        return RunToEnd(BeginClaimSearch(view, rng, profile));
    }

}  // namespace BECore::Mahjong
