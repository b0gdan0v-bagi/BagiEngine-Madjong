#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Game/ComputerPlanSearch.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/Match.h>

namespace BECore::Mahjong {

    /// What `ComputerPlayer::Begin` hands back: exactly one member is set. `action` is the answer; `run` is a search that is begun and
    /// not yet played (the caller steps it to its end, wherever, and takes `Result()`); `planRun` is the same for a thinking decision
    /// of the plan search, which the player is also given back once its action is applied (`ComputerPlayer::Absorb`).
    struct PlayerDecision {
        Optional<HandAction> action;
        Optional<SearchRun> run;
        Optional<PlanRun> planRun;
    };

    /**
     * @brief One computer seat: looks at its `TableView` and chooses an element of `view.legal`.
     *
     * `Choose` dispatches on the phase: `ChooseTurnAction` on the own turn, `ChooseClaimAction` in a claim window or a robbed-kong
     * window. The player owns a `MahjongRng` that only breaks ties, so one seed gives the same play on every platform. It never sees
     * a `HandModel` except through `Decide`, which makes the view first. It plays by `ProfileOf(level)`; made with no level it plays
     * Normal (`kNormalProfile`, which is no level of the scale: `Game/CLAUDE.md`, "Computer player"), as the constructor that takes a
     * `LevelProfile` plays by those numbers (tests and the arena play profiles that are no level, e.g. a search seat). Those two
     * have no level of their own and report `Level()` as `kDefaultLevel`, which nothing in play reads.
     *
     * With `LevelProfile::classicNet` on the shipped network answers every view of the classic rules, and what follows here is
     * neither read nor changed by such a view.
     *
     * With `LevelProfile::planSearchWorlds` above 0 the plan search chooses its plan (`ComputerPlanSearch.h`) and the player also keeps
     * the evidence of the hand (`PlanSearchState`), forgotten by `StartHand` and changed only by `Absorb`.
     *
     * The player keeps two more things across decisions, both forgotten by `StartHand` and never touched with their knobs off: the memory
     * of the dealt hand (`LevelProfile::planMemory`, `HandPlanMemory`), read at the first decision of a hand, and the one answer per
     * hand to whether to play the plan (`LevelProfile::planDecideGap` / `planDecideFrom`, `PlanDecision`; a player first asked
     * mid-hand has none to give and refuses nothing). So a caller keeps the player for as long as its seat plays and tells it of each
     * hand. It also keeps what the one-suit line is worth under the rules (`PlanWorthGate`, for `LevelProfile::planWorthMin` and
     * `planDecideUnlessLifted`): about the rules, not the hand, so `StartHand` leaves it.
     */
    class ComputerPlayer {
    public:
        /// A Normal player: what the hints, the coach, the analyzer and the tutorial play by.
        explicit ComputerPlayer(uint32_t seed) : ComputerPlayer(seed, kNormalProfile) {}
        ComputerPlayer(uint32_t seed, ComputerLevel level) : _rng(seed), _level(level), _profile(ProfileOf(level)) {}
        ComputerPlayer(uint32_t seed, const LevelProfile& profile) : _rng(seed), _profile(profile) {}

        [[nodiscard]] ComputerLevel Level() const noexcept {
            return _level;
        }

        /// An element of `view.legal`. The caller asks only a seat that can act: a view with no legal action asserts in debug and answers
        /// `Pass` (which the model then refuses).
        [[nodiscard]] HandAction Choose(const TableView& view);

        /// `Choose` in two halves: a decision that is a search comes back as a begun `SearchRun` (the player's rng has made its one draw,
        /// as in `Choose`), every other one comes back as the action `Choose` gives. Finishing the run (`Step()` to `Done()`, then
        /// `Result()`) gives what `Choose` would have given from the same state, and leaves the rng where `Choose` leaves it. The
        /// preconditions of `Choose` hold. A thinking decision of the plan search comes back as a begun `PlanRun` in the same way;
        /// `Choose` also absorbs it.
        [[nodiscard]] PlayerDecision Begin(const TableView& view);

        /// Takes back a decision of `Begin` whose action was applied. Only a thinking decision of the plan search has anything to give,
        /// its evidence, and it changes by this call alone: a decision that was dropped leaves the player as it was, its rng apart. A
        /// run not played to its end gives nothing.
        void Absorb(const PlayerDecision& decision) {
            if (decision.planRun.has_value()) {
                _search.Take(*decision.planRun);
            }
        }

        /// The plan the plan search chose at the last decision of this hand it took; nullopt before the first (and without the search).
        [[nodiscard]] Optional<int> SearchedPlan() const noexcept {
            return _search.Evidence().ChosenPlan();
        }

        /// The evidence of the plan search in this hand.
        [[nodiscard]] const PlanEvidence& SearchEvidence() const noexcept {
            return _search.Evidence();
        }

        /// A new hand begins: the next view is read afresh by the memory of the deal and by the decision about the plan. The caller makes
        /// the call (a view cannot tell one hand from the next). A player made mid-hand sees that from its first view: for that hand it
        /// plays the stateless rule in place of the memory, and refuses no plan.
        void StartHand() noexcept {
            _memory.StartHand();
            _decision.StartHand();
            _search.StartHand();
        }

        /// Makes the rng again, as that of a player made with `seed`; what the player remembers stays. For an owner that keeps its
        /// player and still wants one answer to one state (`MahjongSeatedGame`).
        void Reseed(uint32_t seed) {
            _rng.Seed(seed);
        }

        /// What the player remembers of the deal of this hand (`Unread` for a player whose `planMemory` is off, which never reads).
        [[nodiscard]] HandPlanMemory::State PlanMemoryState() const noexcept {
            return _memory.GetState();
        }

        /// What the player decided of its plan this hand (`LevelProfile::planDecideGap`, `planDecideFrom`; `Late` when first asked
        /// mid-hand; `Unread` for a player with both off or with `planMemory`, which never reads, and while it has only seen rules
        /// under which `planDecideUnlessLifted` holds the knobs back).
        [[nodiscard]] PlanDecision::State PlanDecisionState() const noexcept {
            return _decision.GetState();
        }

        /// `Choose` on `MakeTableView(model, seat)`; nullopt when `model.LegalActions(seat)` is empty (nothing to do, or not a seat).
        [[nodiscard]] Optional<HandAction> Decide(const HandModel& model, Seat seat);

    private:
        /// The shipped network's answer where `LevelProfile::classicNet` gives the decision to it, else nothing.
        [[nodiscard]] Optional<HandAction> NetAction(const TableView& view) const;

        /// The profile the decision at `view` is made by: the player's own; where the rules do not pay for the plan (`planWorthMin`,
        /// `PlanWorthGate`, asked first) a copy with `handPlan = kHandPlanSpeed`; while the memory of the deal says the plan is on, a copy
        /// of it with `planByHand` off (the plan whenever it is reachable); once the seat refused its plan (`PlanDecision`, only
        /// without `planMemory` and not under rules where `planDecideUnlessLifted` holds the decide knobs back), a copy with
        /// `handPlan = kHandPlanSpeed`. Reads the view into the memory or the decision when the knobs ask.
        [[nodiscard]] const LevelProfile& ProfileFor(const TableView& view) noexcept;

        /// `Begin` of a player with the plan search, in place of `ProfileFor` and the choosers: a thinking decision is a `planRun`,
        /// any other the action of the chooser of the current plan. Where the rules do not pay for a plan (`planWorthMin`) the action
        /// is that of the chooser with no plan, and nothing is drawn for the search.
        [[nodiscard]] PlayerDecision BeginWithPlanSearch(const TableView& view);

        MahjongRng _rng;
        ComputerLevel _level = kDefaultLevel;
        LevelProfile _profile;
        LevelProfile _remembered;
        LevelProfile _refused;
        /// Made at the first decision the rules do not pay for the plan at, never changed after (the profile does not change).
        Optional<LevelProfile> _unpaid;
        PlanWorthGate _worth;
        HandPlanMemory _memory;
        PlanDecision _decision;
        PlanSearchState _search;
    };

    /// The rng seed of seat `seat` at a table seeded `tableSeed`: a fixed mixing (never a draw from the machine), so the four seats
    /// play differently and one table seed is one table. A number that is no seat is mixed like any other.
    [[nodiscard]] uint32_t SeatSeed(uint32_t tableSeed, Seat seat);

    /// What `ComputerTable::Step` did: the action it applied (an element of the actor's `LegalActions`), or why the model refused it.
    using StepResult = std::expected<HandAction, HandError>;

    /// The profile each seat plays by, indexed by seat (never null): what a table of seats that play no level of the scale is made by
    /// (the seam of the tests and of the tutorial).
    using SeatProfiles = Array<const LevelProfile*, kSeatCount>;

    /**
     * @brief Four computer players at one table: they play a hand, or a whole match, with no person.
     *
     * Seat `i` is a `ComputerPlayer` seeded `SeatSeed(tableSeed, i)`. `Step` asks the next actor for an action and applies it through
     * `HandModel::Apply`; it never falls back to another action, so an action the model refuses is a defect and comes back as the
     * error. The table knows no seat setup (which seats are people); it drives whatever model it is given. Each seat has a level of
     * its own (`SeatLevels`, `LevelOf`); the seat seeds do not depend on any level, so one table seed gives the same tie-breaks at
     * every level.
     */
    class ComputerTable {
    public:
        /// Every seat plays Normal (`ComputerPlayer(seed)`).
        explicit ComputerTable(uint32_t seed) : ComputerTable(seed, kNormalProfile) {}
        /// Every seat plays at `level`.
        ComputerTable(uint32_t seed, ComputerLevel level);
        /// Seat `i` plays at `levels[i]`.
        ComputerTable(uint32_t seed, const SeatLevels& levels);
        /// Every seat plays by `profile` (and `LevelOf` answers `kDefaultLevel` for each); the seat seeds are those of the level constructors.
        ComputerTable(uint32_t seed, const LevelProfile& profile);
        /// Seat `i` plays by `*profiles[i]` (`LevelOf` answers `kDefaultLevel` for each); the seat seeds are those of the level constructors.
        ComputerTable(uint32_t seed, const SeatProfiles& profiles);
        /// Seat `seat` plays by `own` and every other seat by `others` (all four by `others` for a number that is no seat); the seat
        /// seeds are those of the level constructors.
        ComputerTable(uint32_t seed, const LevelProfile& others, Seat seat, const LevelProfile& own);

        /// The level of the player of `seat`; the default level for a number that is no seat.
        [[nodiscard]] ComputerLevel LevelOf(Seat seat) const noexcept {
            return IsSeat(seat) ? _players[static_cast<size_t>(seat)].Level() : kDefaultLevel;
        }

        /// `PlanMemoryState` of the player of `seat`; `Unread` for a number that is no seat.
        [[nodiscard]] HandPlanMemory::State PlanMemoryOf(Seat seat) const noexcept {
            return IsSeat(seat) ? _players[static_cast<size_t>(seat)].PlanMemoryState() : HandPlanMemory::State::Unread;
        }

        /// `PlanDecisionState` of the player of `seat`; `Unread` for a number that is no seat.
        [[nodiscard]] PlanDecision::State PlanDecisionOf(Seat seat) const noexcept {
            return IsSeat(seat) ? _players[static_cast<size_t>(seat)].PlanDecisionState() : PlanDecision::State::Unread;
        }

        /// `SearchEvidence` of the player of `seat`; empty for a number that is no seat.
        [[nodiscard]] PlanEvidence SearchEvidenceOf(Seat seat) const {
            return IsSeat(seat) ? _players[static_cast<size_t>(seat)].SearchEvidence() : PlanEvidence{};
        }

        /// The seat to ask next: `CurrentSeat()` in `Phase::Discard`, the first of `PendingClaimSeats()` in a window, `kNoSeat` when
        /// the hand is `Finished`.
        [[nodiscard]] static Seat NextActor(const HandModel& model);

        /// One action of the next actor, applied. `WrongPhase` on a finished hand, `NotYourTurn` when the next actor has no legal action
        /// (cannot happen on a model that is not finished), otherwise the error of `Apply`. `BeginStep`, the run stepped to its end,
        /// `FinishStep`, and `Absorb` when the action was accepted.
        StepResult Step(HandModel& model);

        /// What `BeginStep` found: the seat that acts and its decision (`PlayerDecision`: an action, or a run to play).
        struct BegunStep {
            Seat actor = kNoSeat;
            PlayerDecision decision;
        };

        /// The first half of `Step`: the next actor asks its player to `Begin` on `MakeTableView(model, actor)`. `WrongPhase` on a
        /// finished hand, `NotYourTurn` when the actor has no legal action. The model is not changed; the actor's rng has drawn what
        /// `Choose` draws (for a search, the one number of its run).
        [[nodiscard]] std::expected<BegunStep, HandError> BeginStep(const HandModel& model);

        /// The second half: `action` of `actor` applied through `HandModel::Apply`; the refusal comes back as `Step` returns it.
        static StepResult FinishStep(HandModel& model, Seat actor, const HandAction& action);

        /// `ComputerPlayer::Absorb` of the player of `seat`, for the one who applied the decision's action by `FinishStep`.
        void Absorb(Seat seat, const PlayerDecision& decision) {
            if (IsSeat(seat)) {
                _players[static_cast<size_t>(seat)].Absorb(decision);
            }
        }

        /// A new hand begins at this table: every seat reads its deal again (`ComputerPlayer::StartHand`). `PlayMatch` and
        /// `TableSession::NextHand` call it after each `EndHand`.
        void StartHand() noexcept;

        /// `Step` until the hand is finished; the first refusal ends it and is returned.
        HandStatus PlayHand(HandModel& model);

        /// Hands of `match` are played and ended (`Match::EndHand`) until the match is `Finished`; the first refusal of a hand ends it. A
        /// finished hand that `EndHand` refuses is a defect (asserts in debug) and is answered `WrongPhase`.
        HandStatus PlayMatch(Match& match);

    private:
        Array<ComputerPlayer, kSeatCount> _players;
    };

}  // namespace BECore::Mahjong
