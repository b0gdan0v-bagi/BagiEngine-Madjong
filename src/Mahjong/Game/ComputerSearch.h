#pragma once

#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerNet.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/HandAim.h>
#include <Mahjong/Game/HandModel.h>
#include <Mahjong/Game/MahjongRng.h>

namespace BECore::Mahjong {

    /// A decision with fewer candidates than this is not searched (there is nothing to compare), and draws nothing.
    inline constexpr int kSearchMinCandidates = 2;
    /// A discard is a candidate when it leaves a shanten at most this much above the best discard's.
    inline constexpr int kSearchShantenSlack = 1;
    /// The range of the one number a search decision draws from the player's rng (the base seed of its worlds and rollouts).
    inline constexpr uint32_t kSearchBaseSeedRange = 0x7fffffffU;
    /// The fixed mixing of the base seed and the index of a world: `MahjongRng(base * kSearchSeedMixer + index)` rolled once. Never a
    /// draw from the machine, so one seed is one match.
    inline constexpr uint32_t kSearchSeedMixer = 2654435761U;
    /// What `profile.searchMargin` counts in: tenths of a standard error.
    inline constexpr double kSearchMarginUnit = 0.1;

    /// Seed `index` of a decision with the base seed `base`, a function of the two alone. World `w` seeds its own rng with seed `2 w`
    /// and its rollout table with the seed after it.
    [[nodiscard]] uint32_t DerivedSeed(uint32_t base, uint32_t index);

    /**
     * @brief The candidates of a search on the own turn (`Phase::Discard`): `baseline` (the Normal choice) first, then at most
     *        `maxCount - 1` others, all elements of `view.legal`, no two equal and none added that `WastesRedFive` names.
     *
     * When Normal declares the calling hand the others are the other declaring discards, by the unseen copies they wait on (a
     * declaration is never worse, and a win needs it); when the hand is declared, the other discards that keep it waiting. Otherwise
     * the listed concealed and upgraded kongs, then the discards (not the declaring ones) that leave a shanten at most
     * `kSearchShantenSlack` above the best, best first (the shanten, the acceptance, the lowest `KeepValue`, the lowest id). The
     * shanten and the acceptance are `aim`'s, here and in `ClaimCandidates`.
     */
    [[nodiscard]] Vector<HandAction> TurnCandidates(const TableView& view, const HandAction& baseline, int maxCount, const HandAim& aim = {});

    /**
     * @brief The candidates of a search in a claim window: `baseline` first, then `Pass` and every listed pung, kong and chow, the
     *        claims by `RateClaim` (the lowest shanten, the highest acceptance, `ClaimRank`), at most `maxCount` in all, no two equal;
     *        no claim `WastesRedFive` names.
     */
    [[nodiscard]] Vector<HandAction> ClaimCandidates(const TableView& view, const HandAction& baseline, int maxCount, const HandAim& aim = {});

    /// One world of a search played through: `values[c]` is the points of candidate `c` in it. `played` is false for a world that
    /// cannot be sampled, or whose rollout the model refuses: the worlds `Step()` drops.
    struct SearchWorld {
        bool played = false;
        Vector<int> values;
    };

    /// What a `WorldLoop` runs for each index. The caller of the loop owns the callable, so the loop keeps no view of it once it has
    /// returned.
    using WorldBody = FunctionRef<void(int index)>;

    /// The loop a tool supplies to `SearchRun::RunWorlds`: runs `body(i)` for every `i` in `[0, count)`, in any order and on any
    /// threads, and returns when all are done.
    using WorldLoop = MoveOnlyFunction<void(int count, WorldBody body)>;

    /// Where a tool takes the worlds of a run from instead of `SampleWorld`: the world for `view` drawn with the world's own rng, or
    /// nullopt for a world that cannot be made (the run drops it). It is called once per world, possibly on several threads at once
    /// (`PlayWorld` is const), so it must be pure: no shared state it writes, nothing but `view` and the rng it is given.
    /// **Only the arena's oracle players give one** (they know what a player may not: `ArenaOracle`, `../Arena/CLAUDE.md`); no level
    /// makes a run that has one. The run it is handed to owns it, together with the copies of that run.
    using WorldSource = MoveOnlyFunction<Optional<HandModel>(const TableView& view, MahjongRng& rng)>;

    /**
     * @brief A search decision as a resumable object: `Step()` plays one rollout, `Result()` is the answer when `Done()`.
     *
     * Made only by `BeginTurnSearch` / `BeginClaimSearch`, which draw the one number from the player's rng, or by `BeginSearchOver`
     * (a tool's own list of actions and base seed, no rng); after that the run holds copies only and touches no rng, session, model
     * or scene, so it can be stepped on another thread and dropped with nothing changed. A step is candidate `i` of world `w`; the
     * world is sampled when `i` is 0. A world that cannot be sampled, or one whose rollout the model refuses, is skipped whole.
     * `SearchTurnAction` is "begin, step to the end", so the answer in the background is the one computed at once.
     *
     * The worlds are independent, so a tool may play them in any order on any threads (`PlayWorld`) and hand them back in order
     * (`Finish`), or give a `WorldLoop` to `RunWorlds`. `Game/` starts no thread; the loop is the tool's. Every number is a function
     * of the base seed and the index of the world, and the sums run in world order, so the answer is the stepped run's whatever the
     * order and the thread count.
     */
    class SearchRun {
    public:
        [[nodiscard]] bool Done() const noexcept;

        /// Plays one rollout; a no-op when `Done()`.
        void Step();

        /// Makes the run take its worlds from `source` (world `i` is `source(view, MahjongRng(DerivedSeed(base, 2 i)))`, the seed of its
        /// rollout table unchanged) instead of `SampleWorld`. A no-op returning false (the contract of `Finish`) on a run that was
        /// stepped, finished or handed an empty function; true when taken. Must be called before the first step, `PlayWorld` or
        /// `RunWorlds`; a copy of the run keeps the source. The source must be pure and thread-safe (`WorldSource`).
        bool UseWorldSource(WorldSource source);

        /// Whether the run takes its worlds from a `WorldSource`. False for every run a level's player makes.
        [[nodiscard]] bool HasWorldSource() const noexcept;

        /// Makes every rollout of the run (each candidate, each world) a hand played out by `ChooseByNet(net)` on all four seats
        /// instead of by four Normal players; a network draws nothing, so the rollouts' seeds go unused. A no-op returning false on a
        /// run that was stepped or finished or given a null network; true when taken. Must be called before the first step,
        /// `PlayWorld` or `RunWorlds`; a copy of the run keeps the network. **Only the arena's `netsearch` player sets it**
        /// (`../Arena/CLAUDE.md`); no level, `ComputerPlayer` or `TableSession` makes a run that has one.
        bool UseRolloutNet(IntrusivePtr<const ComputerNet> net);

        /// Whether the rollouts are played by a network. False for every run a level's player makes.
        [[nodiscard]] bool HasRolloutNet() const noexcept;

        /// The number of worlds the run plays (`searchWorlds`).
        [[nodiscard]] int WorldCount() const noexcept;

        /// World `index` played through, the same one `Step()` would play: pure, repeatable, changes nothing of the run, so several
        /// threads may call it at once for different (or equal) indexes. An index outside `[0, WorldCount())` is a world not played.
        [[nodiscard]] SearchWorld PlayWorld(int index) const;

        /// Takes the worlds `PlayWorld` gave, one slot per index in order, and makes the run `Done()`. A no-op (the contract) on a run
        /// that was stepped or finished already, when the count is not `WorldCount()`, or a played world has not one value per candidate.
        void Finish(Span<const SearchWorld> worlds);

        /// `PlayWorld` for every index through `loop` (slot `i` is written by `body(i)` only), then `Finish`. A no-op on a run that was
        /// stepped or finished already.
        void RunWorlds(const WorldLoop& loop);

        /// The answer: the best candidate when its advantage clears the margin, else the baseline (also when no world could be sampled).
        /// Valid when `Done()`. It takes the front candidate for the baseline: a run made by `BeginSearchOver` has none of its own, so
        /// its reader reads `Values()`, or lists its baseline first and gives a margin.
        [[nodiscard]] HandAction Result() const;

        /// The candidates in the order the values are listed in (the order `BeginSearchOver` was given).
        [[nodiscard]] const Vector<HandAction>& Candidates() const noexcept;

        /// `Values()[c]` is the points of candidate `c` in every world that was played, the same worlds in the same order for every
        /// candidate (so the rows have one length and pair by index). Complete when `Done()`.
        [[nodiscard]] const Vector<Vector<int>>& Values() const noexcept;

        /// The worlds that could not be played (`WorldCount()` minus the length of one row of `Values()`). Valid when `Done()`.
        [[nodiscard]] int DroppedWorlds() const noexcept;

        /// The rollouts played and the most there can be (a skipped world counts all its rollouts as played).
        [[nodiscard]] int StepsDone() const noexcept;
        [[nodiscard]] int StepsTotal() const noexcept;

    private:
        /// `WorldSource` only moves and a run is copied (`ComputerStepJob`), so the copies share one source. A source is pure and
        /// thread-safe, so sharing it is the same as each copy holding its own.
        struct SharedSource : RefCountedAtomic {
            explicit SharedSource(WorldSource worlds) : source(eastl::move(worlds)) {}
            const WorldSource source;
        };

        friend Optional<SearchRun> BeginTurnSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile);
        friend Optional<SearchRun> BeginClaimSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile);
        friend Optional<SearchRun> BeginSearchOver(const TableView& view, Vector<HandAction> actions, uint32_t baseSeed, int worlds, int margin);

        SearchRun(const TableView& view, Vector<HandAction> candidates, uint32_t base, const LevelProfile& profile);

        [[nodiscard]] int StepsPerWorld() const noexcept;
        [[nodiscard]] bool Untouched() const noexcept;
        /// Null for a run that samples its worlds itself.
        [[nodiscard]] const WorldSource* Source() const noexcept;
        void NextWorld();

        TableView _view;
        Vector<HandAction> _candidates;
        uint32_t _base = 0;
        int _worlds = 0;
        int _margin = 0;
        /// `_values[c]`: the points of candidate `c` in every world that was played through (the same worlds for every candidate).
        Vector<Vector<int>> _values;
        int _worldIndex = 0;
        int _candidateIndex = 0;
        IntrusivePtr<const SharedSource> _source;
        /// Shared by the copies of the run, which only read it (`ComputerNet::Evaluate` writes nothing).
        IntrusivePtr<const ComputerNet> _rolloutNet;
        Optional<HandModel> _sampled;
        uint32_t _tableSeed = 0;
        Vector<int> _row;
    };

    /**
     * @brief The search on the own turn (`ChooseTurnAction` calls it after `DeclareWin`): the Normal choice is played against the
     *        other candidates in `profile.searchWorlds` sampled worlds, and replaced only by a candidate that is clearly better.
     *
     * Each world is `SampleWorld(view, ...)`; the candidate is applied in it and four Normal players play the hand to its end; the
     * value is the seat's points (`deltas` of `SettleHand`). Every candidate is played on the same worlds with the same rollout seeds
     * and is compared by the paired difference to the Normal choice: the best candidate wins when its mean advantage is above 0 and
     * above `profile.searchMargin` tenths of the standard error of the difference (a margin above 0 needs a spread to measure, so two
     * worlds at least). The baseline is the Normal choice by the profile with the search off, made on a copy of `rng`.
     *
     * Draws exactly one number from `rng` when it searches (two candidates at least) and nothing otherwise; when no world can be
     * sampled the answer is the Normal choice, after that one draw. `nullopt` means "answer as Normal does" with nothing drawn: the
     * search is off or there is nothing to compare; the caller then runs the Normal chooser, which on the state `rng` had gives the
     * baseline again. The run is the same decision, not yet played.
     */
    [[nodiscard]] Optional<SearchRun> BeginTurnSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile);

    /// `BeginTurnSearch` for a claim window (`ChooseClaimAction` calls it after the mahjong claim and the pass of a waiting hand).
    /// Not searched: a window whose only action is `Pass`.
    [[nodiscard]] Optional<SearchRun> BeginClaimSearch(const TableView& view, MahjongRng& rng, const LevelProfile& profile);

    /**
     * @brief A run over a list of actions the caller chose (the EV analyzer's way in): every action is played in `worlds` sampled worlds
     *        with the rollouts of the search, the base seed given instead of drawn.
     *
     * The worlds, their rollout seeds and the rollouts are those of `BeginTurnSearch` for the same base seed, so a value here is the
     * value that search would have computed. Draws from no rng; asks for no Normal baseline and no second candidate, and does not check
     * that the actions are listed (an action the model refuses drops its world, as in any run). `nullopt` for a view with no legal
     * action, an empty list or fewer than one world. The analyzer reads `Values()` after `RunWorlds` (or the steps); a caller that
     * wants `Result()` gives a `margin` (tenths of a standard error, as `searchMargin`; 0 by default) and lists its baseline first.
     */
    [[nodiscard]] Optional<SearchRun> BeginSearchOver(const TableView& view, Vector<HandAction> actions, uint32_t baseSeed, int worlds, int margin = 0);

    /// Where a chooser puts a search it did not run (`ChooseTurnAction` / `ChooseClaimAction` with a non-null handoff): the run that
    /// `SearchTurnAction` / `SearchClaimAction` would have stepped to its end. Empty when the decision is not a search; the chooser's
    /// return value is then the answer, and when it is set the return value is a placeholder the caller discards.
    struct SearchHandoff {
        Optional<SearchRun> run;
    };

    /// `BeginTurnSearch`, then every step at once: what a caller that does not wait gets. Same draws, same answer.
    [[nodiscard]] Optional<HandAction> SearchTurnAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile);

    /// `BeginClaimSearch`, then every step at once.
    [[nodiscard]] Optional<HandAction> SearchClaimAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile);

}  // namespace BECore::Mahjong
