#include "ComputerPlayer.h"

#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerNetShipped.h>
#include <Mahjong/Game/ComputerTurn.h>

namespace BECore::Mahjong {

    Optional<HandAction> ComputerPlayer::NetAction(const TableView& view) const {
        // The rules first: a player under other rules never parses the network
        if (!_profile.classicNet || view.rules != ClassicRules()) {
            return std::nullopt;
        }
        const ComputerNet* const net = ShippedNet();
        if (net == nullptr) {
            return std::nullopt;
        }
        BE_PROFILE_SCOPE("ComputerNet::Decide");
        return ChooseByNet(view, *net);
    }

    const LevelProfile& ComputerPlayer::ProfileFor(const TableView& view) noexcept {
        // A seat that plays for a yaku has no plan, so it keeps no memory of one (the choosers read `ProfileUnderRules`).
        if (PlaysForYaku(view, _profile)) {
            return _profile;
        }
        // First: where the rules do not pay for the plan it is off, and neither the memory nor decide once is read.
        if (_profile.planWorthMin > 0 && _profile.handPlan != kHandPlanSpeed && !_worth.Pays(view.rules, _profile.planWorthMin)) {
            if (!_unpaid.has_value()) {
                _unpaid = _profile;
                _unpaid->handPlan = kHandPlanSpeed;
            }
            return *_unpaid;
        }
        if (!_profile.planMemory) {
            if (_profile.planDecideGap == 0 && _profile.planDecideFrom == 0) {
                return _profile;
            }
            if (_profile.planDecideUnlessLifted && _worth.Lifts(view.rules)) {
                return _profile;
            }
            const bool wasRefused = _decision.GetState() == PlanDecision::State::Refused;
            if (!_decision.Observe(view, _profile)) {
                return _profile;
            }
            if (!wasRefused) {
                _refused = _profile;
                _refused.handPlan = kHandPlanSpeed;
            }
            return _refused;
        }
        if (!_profile.planByHand || !_memory.Observe(view)) {
            return _profile;
        }
        _remembered = _profile;
        _remembered.planByHand = false;
        return _remembered;
    }

    PlayerDecision ComputerPlayer::BeginWithPlanSearch(const TableView& view) {
        if (_profile.planWorthMin > 0 && !_worth.Pays(view.rules, _profile.planWorthMin)) {
            return {ChooseByPlan(view, _rng, _profile, kHandPlanSpeed), std::nullopt};
        }
        if (Optional<PlanRun> run = BeginPlanSearch(view, _rng, _profile, _search.EvidenceAt(view))) {
            return {std::nullopt, std::nullopt, std::move(run)};
        }
        return {ChooseByPlan(view, _rng, _profile, CurrentSearchPlan(view, _profile, _search.Evidence())), std::nullopt};
    }

    HandAction ComputerPlayer::Choose(const TableView& view) {
        ASSERT(!view.legal.empty());
        if (view.legal.empty()) {
            return HandAction::MakePass();
        }
        if (const Optional<HandAction> action = NetAction(view)) {
            return *action;
        }
        if (_profile.planSearchWorlds > 0 && !PlaysForYaku(view, _profile)) {
            PlayerDecision decision = BeginWithPlanSearch(view);
            if (!decision.planRun) {
                return *decision.action;
            }
            while (!decision.planRun->Done()) {
                decision.planRun->Step();
            }
            Absorb(decision);
            return decision.planRun->Result();
        }
        const LevelProfile& profile = ProfileFor(view);
        switch (view.phase) {
            case Phase::Claim:
            case Phase::RobKong:
                return ChooseClaimAction(view, _rng, profile);
            case Phase::Discard:
                return ChooseTurnAction(view, _rng, profile);
            case Phase::Finished:
                break;
        }
        return HandAction::MakePass();
    }

    PlayerDecision ComputerPlayer::Begin(const TableView& view) {
        ASSERT(!view.legal.empty());
        if (view.legal.empty()) {
            return {HandAction::MakePass(), std::nullopt};
        }
        if (const Optional<HandAction> action = NetAction(view)) {
            return {action, std::nullopt};
        }
        if (_profile.planSearchWorlds > 0 && !PlaysForYaku(view, _profile)) {
            return BeginWithPlanSearch(view);
        }
        SearchHandoff handoff;
        HandAction action = HandAction::MakePass();
        const LevelProfile& profile = ProfileFor(view);
        switch (view.phase) {
            case Phase::Claim:
            case Phase::RobKong:
                action = ChooseClaimAction(view, _rng, profile, &handoff);
                break;
            case Phase::Discard:
                action = ChooseTurnAction(view, _rng, profile, &handoff);
                break;
            case Phase::Finished:
                break;
        }
        if (handoff.run) {
            return {std::nullopt, std::move(handoff.run)};
        }
        return {action, std::nullopt};
    }

    Optional<HandAction> ComputerPlayer::Decide(const HandModel& model, Seat seat) {
        const TableView view = MakeTableView(model, seat);
        if (view.legal.empty()) {
            return std::nullopt;
        }
        return Choose(view);
    }

    uint32_t SeatSeed(uint32_t tableSeed, Seat seat) {
        MahjongRng mixer(tableSeed * static_cast<uint32_t>(kSeatCount) + static_cast<uint32_t>(seat));
        return mixer.Below(std::numeric_limits<uint32_t>::max());
    }

    ComputerTable::ComputerTable(uint32_t seed, ComputerLevel level) : ComputerTable(seed, UniformLevels(level)) {}

    ComputerTable::ComputerTable(uint32_t seed, const SeatLevels& levels)
        : _players{ComputerPlayer(SeatSeed(seed, 0), levels[0]), ComputerPlayer(SeatSeed(seed, 1), levels[1]), ComputerPlayer(SeatSeed(seed, 2), levels[2]),
                   ComputerPlayer(SeatSeed(seed, 3), levels[3])} {}

    ComputerTable::ComputerTable(uint32_t seed, const LevelProfile& profile)
        : _players{ComputerPlayer(SeatSeed(seed, 0), profile), ComputerPlayer(SeatSeed(seed, 1), profile), ComputerPlayer(SeatSeed(seed, 2), profile), ComputerPlayer(SeatSeed(seed, 3), profile)} {}

    ComputerTable::ComputerTable(uint32_t seed, const SeatProfiles& profiles)
        : _players{ComputerPlayer(SeatSeed(seed, 0), *profiles[0]), ComputerPlayer(SeatSeed(seed, 1), *profiles[1]), ComputerPlayer(SeatSeed(seed, 2), *profiles[2]),
                   ComputerPlayer(SeatSeed(seed, 3), *profiles[3])} {}

    ComputerTable::ComputerTable(uint32_t seed, const LevelProfile& others, Seat seat, const LevelProfile& own)
        : _players{ComputerPlayer(SeatSeed(seed, 0), seat == 0 ? own : others), ComputerPlayer(SeatSeed(seed, 1), seat == 1 ? own : others),
                   ComputerPlayer(SeatSeed(seed, 2), seat == 2 ? own : others), ComputerPlayer(SeatSeed(seed, 3), seat == 3 ? own : others)} {}

    Seat ComputerTable::NextActor(const HandModel& model) {
        switch (model.GetPhase()) {
            case Phase::Discard:
                return model.CurrentSeat();
            case Phase::Claim:
            case Phase::RobKong:
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (model.AwaitsClaim(seat)) {
                        return seat;
                    }
                }
                break;
            case Phase::Finished:
                break;
        }
        return kNoSeat;
    }

    std::expected<ComputerTable::BegunStep, HandError> ComputerTable::BeginStep(const HandModel& model) {
        const Seat actor = NextActor(model);
        if (actor == kNoSeat) {
            return std::unexpected(HandError::WrongPhase);
        }
        const TableView view = MakeTableView(model, actor);
        if (view.legal.empty()) {
            return std::unexpected(HandError::NotYourTurn);
        }
        return BegunStep{actor, _players[actor].Begin(view)};
    }

    StepResult ComputerTable::FinishStep(HandModel& model, Seat actor, const HandAction& action) {
        if (const HandStatus applied = model.Apply(actor, action); !applied) {
            return std::unexpected(applied.error());
        }
        return action;
    }

    StepResult ComputerTable::Step(HandModel& model) {
        std::expected<BegunStep, HandError> begun = BeginStep(model);
        if (!begun) {
            return std::unexpected(begun.error());
        }
        PlayerDecision& decision = begun->decision;
        if (decision.planRun) {
            while (!decision.planRun->Done()) {
                decision.planRun->Step();
            }
            const StepResult step = FinishStep(model, begun->actor, decision.planRun->Result());
            if (step) {
                Absorb(begun->actor, decision);
            }
            return step;
        }
        if (decision.run) {
            while (!decision.run->Done()) {
                decision.run->Step();
            }
            return FinishStep(model, begun->actor, decision.run->Result());
        }
        return FinishStep(model, begun->actor, *decision.action);
    }

    void ComputerTable::StartHand() noexcept {
        for (ComputerPlayer& player : _players) {
            player.StartHand();
        }
    }

    HandStatus ComputerTable::PlayHand(HandModel& model) {
        while (model.GetPhase() != Phase::Finished) {
            if (const StepResult step = Step(model); !step) {
                return std::unexpected(step.error());
            }
        }
        return {};
    }

    HandStatus ComputerTable::PlayMatch(Match& match) {
        while (match.GetPhase() == MatchPhase::InHand) {
            if (const HandStatus played = PlayHand(match.Hand()); !played) {
                return played;
            }
            if (!match.EndHand()) {
                // The hand is finished and the match is in a hand, so `EndHand` cannot refuse; if it does the match is broken.
                ASSERT(false, "EndHand refused a finished hand of a match that is in a hand");
                return std::unexpected(HandError::WrongPhase);
            }
            StartHand();
        }
        return {};
    }

}  // namespace BECore::Mahjong
