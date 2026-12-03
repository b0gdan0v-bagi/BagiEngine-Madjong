#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>

namespace BECore::Mahjong {

    /**
     * @file
     * The plan search (`LevelProfile::planSearchWorlds`, `docs/bot-search.md`): at the decisions it thinks at, a seat plays every
     * whole-hand plan it can still reach to the end of the same sampled worlds and follows the one whose points beat those of speed,
     * the fastest win. Unlike the search (`ComputerSearch.h`), which compares actions and forgets, the rollouts of the earlier
     * decisions of a hand are kept as evidence and added up. The choosers (`DecideTurn` / `DecideClaim`) and the advice know nothing
     * of it: the evidence is state of whoever plays the seat.
     */

    /// The paired differences of one plan to speed, the points of the plan less those of speed in the same world. Integers, so the sum
    /// does not depend on the order the worlds were played in.
    struct PlanSample {
        int count = 0;
        int64_t sum = 0;
        int64_t squares = 0;

        void Add(int difference) noexcept;

        bool operator==(const PlanSample&) const = default;
    };

    /// The rollouts of one thinking decision and the weight they count with beside those of the other decisions.
    struct PlanBatch {
        double weight = 1.0;
        /// Indexed by the plan (`kHandPlan...`); speed is the other side of every difference, so its own entry stays empty.
        Array<PlanSample, kHandPlanMax + 1> plans{};

        bool operator==(const PlanBatch&) const = default;
    };

    /// What of a seat changes the table the rollouts are about.
    struct PlanSeatKey {
        int openMelds = 0;
        int concealedKongs = 0;
        bool declared = false;

        bool operator==(const PlanSeatKey&) const = default;
    };

    /// The table as the evidence knows it: while two views give equal keys their rollouts measured the same thing, give or take the
    /// tiles that went by. A meld, a kong, a declaration or another target suit of the one-suit plan changes the key.
    struct PlanTableKey {
        Array<PlanSeatKey, kSeatCount> seats{};
        TileSuit target = TileSuit::None;

        bool operator==(const PlanTableKey&) const = default;
    };

    [[nodiscard]] PlanTableKey PlanTableKeyOf(const TableView& view) noexcept;

    /// What the evidence says of one plan against speed: the weighted mean difference of points, its standard error and the effective
    /// number of rollouts behind them (their count when all weigh the same). The error is 0 where there is no spread to measure (an
    /// effective number of 1 or less).
    struct PlanDifference {
        double mean = 0.0;
        double error = 0.0;
        double effective = 0.0;
    };

    /**
     * @brief The rollouts of a hand that add up: a batch per thinking decision, each with a weight, and the plan chosen last.
     *
     * A value: a run takes a copy and gives back a new one, and nothing changes until the owner takes that. With all weights equal
     * the numbers of a plan are the paired difference of `SearchRun`.
     */
    class PlanEvidence {
    public:
        /// The plan the last `Choose` answered; nullopt for evidence nothing was chosen by.
        [[nodiscard]] Optional<int> ChosenPlan() const noexcept {
            return _chosen;
        }

        /// The batches that still weigh something, the oldest first.
        [[nodiscard]] const Vector<PlanBatch>& Batches() const noexcept {
            return _batches;
        }

        /// Adds the batch of a decision at a table of `key`. First the earlier batches lose weight: when `key` is that of the last
        /// batch they lose `fadePercent` of it, else they keep `keepChangedPercent` of it; a batch left with no weight is removed.
        void Add(const PlanTableKey& key, const PlanBatch& batch, int fadePercent, int keepChangedPercent);

        /// The numbers of `plan` over every batch; all 0 for a plan with no rollout.
        [[nodiscard]] PlanDifference DifferenceOf(int plan) const noexcept;

        /// The choice among `plans`, remembered and returned: the plan other than speed with the highest mean difference, when that mean
        /// is above 0 and above `margin` tenths (`kSearchMarginUnit`) of its standard error (a margin above 0 needs a spread to measure,
        /// so two effective rollouts at least); else speed. Always against speed: the last choice has no say.
        int Choose(const Vector<int>& plans, int margin) noexcept;

        bool operator==(const PlanEvidence&) const = default;

    private:
        Vector<PlanBatch> _batches;
        /// The key of the last batch.
        PlanTableKey _key;
        Optional<int> _chosen;
    };

    /// The profile a seat of `profile` plays `plan` by: its own with that `handPlan` and every other plan knob, the search and the plan
    /// search off. So for speed it is the profile with no plan at all.
    [[nodiscard]] LevelProfile PlanChooser(const LevelProfile& profile, int plan) noexcept;

    /// The action the chooser of `plan` (`PlanChooser`) answers `view` with, on the own turn or in a window. `view.legal` is not empty.
    [[nodiscard]] HandAction ChooseByPlan(const TableView& view, MahjongRng& rng, const LevelProfile& profile, int plan);

    /// The plans the search of `profile` compares at `view`: speed, then those of one suit and, with `planSearchPungs`, pungs that the
    /// seat's melds still leave reachable (`ActiveHandPlan` of their choosers). No concealed plan.
    [[nodiscard]] Vector<int> PlanSearchPlans(const TableView& view, const LevelProfile& profile);

    /// Whether the plan search thinks at `view`: it is on, there is a plan besides speed to compare, the seat has not declared, and
    /// there is something to decide that no plan changes the answer of: no win is listed, and a window lists more than one action.
    [[nodiscard]] bool IsPlanSearchDecision(const TableView& view, const LevelProfile& profile);

    /// The plan a decision the search does not think at is played by: the one chosen last while the seat can still reach it, else speed
    /// (also before the first choice).
    [[nodiscard]] int CurrentSearchPlan(const TableView& view, const LevelProfile& profile, const PlanEvidence& evidence) noexcept;

    /**
     * @brief A thinking decision of the plan search as a resumable object, in the shape of `SearchRun`: `Step()` plays one rollout.
     *
     * Made only by `BeginPlanSearch`, which draws the one number from the player's rng; after that the run holds copies only and
     * touches no rng, session or model, so it can be stepped on another thread and dropped with nothing changed. A world is sampled
     * from the view (`SampleWorld`, with the seeds of the search: `DerivedSeed`) and every plan plays a copy of it to the end with the
     * same seeds: the seat by Normal with that plan, the others by Normal; the value is the seat's points. A world that cannot be
     * sampled or played is dropped whole. The worlds are independent and every number kept is an integer sum, so the answer is the same
     * stepped, on any threads and in any order. `Game/` starts no thread; the loop is the caller's.
     */
    class PlanRun {
    public:
        [[nodiscard]] bool Done() const noexcept {
            return _worldIndex >= _worlds;
        }

        /// Plays one rollout; a no-op when `Done()`.
        void Step();

        [[nodiscard]] int WorldCount() const noexcept {
            return _worlds;
        }

        /// World `index` played through, the same one `Step()` would play; `values[i]` is the points of `Plans()[i]`. Pure, so several
        /// threads may call it at once. An index outside `[0, WorldCount())` is a world not played.
        [[nodiscard]] SearchWorld PlayWorld(int index) const;

        /// As `SearchRun::Finish`: takes one world per index and makes the run `Done()`. A no-op on a run that was stepped or finished
        /// already, when the count is not `WorldCount()`, or a played world has not one value per plan.
        void Finish(Span<const SearchWorld> worlds);

        /// `PlayWorld` for every index through `loop`, then `Finish`. A no-op on a run that was stepped or finished already.
        void RunWorlds(const WorldLoop& loop);

        /// The answer: what the chooser of the chosen plan says of the view. Valid when `Done()`.
        [[nodiscard]] HandAction Result() const;

        /// The plan the decision chose. Valid when `Done()` (speed before).
        [[nodiscard]] int ChosenPlan() const noexcept;

        /// The plans the run compares, speed first.
        [[nodiscard]] const Vector<int>& Plans() const noexcept {
            return _plans;
        }

        /// `Actions()[i]` is what the chooser of `Plans()[i]` answers the view with.
        [[nodiscard]] const Vector<HandAction>& Actions() const noexcept {
            return _actions;
        }

        /// The view the decision is made at.
        [[nodiscard]] const TableView& View() const noexcept {
            return _view;
        }

        /// The evidence the run was begun with.
        [[nodiscard]] const PlanEvidence& Before() const noexcept {
            return _before;
        }

        /// `Before()` with the batch of this decision added and its choice remembered. Valid when `Done()` (`Before()` until then).
        [[nodiscard]] const PlanEvidence& Evidence() const noexcept {
            return _after;
        }

        /// The rollouts played and the most there can be (a dropped world counts all its rollouts as played).
        [[nodiscard]] int StepsDone() const noexcept;
        [[nodiscard]] int StepsTotal() const noexcept;

    private:
        friend Optional<PlanRun> BeginPlanSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile, const PlanEvidence& evidence);

        PlanRun(const TableView& view, Vector<int> plans, Vector<HandAction> actions, uint32_t base, const LevelProfile& profile, const PlanEvidence& evidence);

        [[nodiscard]] bool Untouched() const noexcept {
            return _worldIndex == 0 && _planIndex == 0;
        }

        /// Adds a world's values to the batch of this decision.
        void Count(const Vector<int>& values) noexcept;
        void NextWorld();
        /// Makes `_after` once the last world is played.
        void Conclude();

        TableView _view;
        Vector<int> _plans;
        Vector<HandAction> _actions;
        uint32_t _base = 0;
        int _worlds = 0;
        int _margin = 0;
        int _fadePercent = 0;
        int _keepChangedPercent = 0;
        PlanBatch _batch;
        PlanEvidence _before;
        PlanEvidence _after;
        int _worldIndex = 0;
        int _planIndex = 0;
        Optional<HandModel> _sampled;
        uint32_t _tableSeed = 0;
        Vector<int> _row;
    };

    /**
     * @brief What a seat keeps of the plan search through a hand: its evidence, which changes only when a decision is taken, and the
     *        view of the last one taken with the evidence from before it, so that the same view asked again is answered from the same
     *        evidence (with the rng made again, the same answer and the same evidence after it).
     */
    class PlanSearchState {
    public:
        /// A new hand: nothing of the last one is evidence.
        void StartHand() noexcept {
            _evidence = {};
            _before = {};
            _taken.reset();
        }

        [[nodiscard]] const PlanEvidence& Evidence() const noexcept {
            return _evidence;
        }

        /// The evidence a decision at `view` starts from: `Evidence()`, but that from before the last decision taken when `view` is
        /// equal to the one it was made at.
        [[nodiscard]] const PlanEvidence& EvidenceAt(const TableView& view) const noexcept {
            return _taken.has_value() && *_taken == view ? _before : _evidence;
        }

        /// Takes the evidence of a decision whose action was applied. A run not played to its end changes nothing.
        void Take(const PlanRun& run) {
            if (!run.Done()) {
                return;
            }
            _taken = run.View();
            _before = run.Before();
            _evidence = run.Evidence();
        }

    private:
        PlanEvidence _evidence;
        PlanEvidence _before;
        Optional<TableView> _taken;
    };

    /**
     * @brief The thinking decision of the plan search at `view` over the evidence of the hand so far, not yet played.
     *
     * Every plan's chooser answers the view on a copy of `rng`; then exactly one number is drawn from `rng`, the base seed of the
     * worlds. The run plays `planSearchWorlds` worlds, and `planSearchDealWorlds` (above 0) when `evidence` has chosen nothing yet.
     * `nullopt` with nothing drawn when the view is no thinking decision (`IsPlanSearchDecision`): the caller then plays
     * `CurrentSearchPlan`.
     */
    [[nodiscard]] Optional<PlanRun> BeginPlanSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile, const PlanEvidence& evidence);

}  // namespace BECore::Mahjong
