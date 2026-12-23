#include "MahjongPaceComponent.h"

#include <BECore/Control/ControlService.h>
#include <BECore/GameManager/CoreManager.h>
#include <BECore/Time/FrameDemand.h>
#include <Generated/MahjongPaceComponent.gen.hpp>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/Table/AnimationSpeed.h>

namespace BECore::Mahjong {

    namespace {

        /// A claim window: a discard or an upgraded kong waits for the other seats to decide.
        bool IsClaimWindow(Phase phase) noexcept {
            return phase == Phase::Claim || phase == Phase::RobKong;
        }

    }  // namespace

    MahjongPaceComponent* MahjongPaceComponent::s_active = nullptr;

    MahjongPaceComponent::~MahjongPaceComponent() {
        if (s_active == this) {
            s_active = nullptr;
        }
    }

    void MahjongPaceComponent::OnAttached() {
        s_active = this;
    }

    void MahjongPaceComponent::PlayFrame(MahjongGame& game, float deltaTime) {
        BE_PROFILE_SCOPE("MahjongPace::PlayFrame");
        // A hold of another hand is void: it must not keep the loop awake
        if (_handOverHoldLeft > 0.0f && SeenHandOf(game) != _handOverHoldOf) {
            _handOverHoldLeft = 0.0f;
        }
        if (_handOverHoldLeft > 0.0f && !_handOverHoldWaits && TableIsLive(game)) {
            _handOverHoldLeft = eastl::max(0.0f, _handOverHoldLeft - deltaTime);
        }

        TableSession& session = game.GetSession();
        if (&session != _pacedSession) {
            // Another table is shown. The counts of two sessions can agree, so nothing begun on the one before may reach this one
            DropComputerStep();
            _refused.reset();
            _computerClock = 0.0f;
            _pacedSession = &session;
        }
        if (!ComputerActs(game)) {
            DropComputerStep();
            _computerClock = 0.0f;
            return;
        }
        if (IsRefused(session)) {
            return;  // the same table would refuse again, once every frame
        }
        if (_step && (_step->version != session.Version() || _step->starts != session.StartCount())) {
            // A control action, a new match or a person got in between: the answer is for a table that is gone. The pause already spent stays
            _thinking.Drop();
            _step.reset();
            _burst = Burst::None;
        }
        const HandModel& hand = game.GetMatch().Hand();
        const float pause = ScaledSeconds(kComputerStepSeconds, game.GetAnimationSpeed());
        if (_burst == Burst::None && _computerClock < pause) {
            if (!_step && !BeginComputerStep(session, hand)) {
                return;
            }
            _computerClock += deltaTime;
        }
        // Past the pause the answer is applied when it is there; a search that is still running is not waited for (no blocking)
        while (_burst != Burst::None || _computerClock >= pause) {
            if (!_step && !BeginComputerStep(session, hand)) {
                return;
            }
            Optional<ComputerStepJob> job = _thinking.TakeFinished();
            if (!job) {
                return;
            }
            _step.reset();
            const Optional<StepResult> stepped = session.FinishComputerStep(*job);
            if (!stepped) {
                _burst = Burst::None;
                continue;
            }
            if (!stepped->has_value()) {
                LOG_ERROR("MahjongPaceComponent: a computer seat's action was refused");
                _refused = StepInProgress{job->Version(), job->StartCount()};
                DropComputerStep();
                return;
            }
            if (_burst == Burst::None) {
                _computerClock = 0.0f;  // one action a period, whatever the frame took
                if (!_firstInWindow) {
                    return;
                }
                _burst = Burst::Window;
            } else if (_burst == Burst::Discard) {
                _burst = Burst::None;
                HoldScoreTableIfBeaten(game, _burstSerial);
                return;
            }
            // The pause after a discard is one whether or not a window opened (a longer one would tell a person that a computer holds a
            // claim): the computers settle a window within the pause, and a computer that is to discard after it does so in the same pause.
            if (_burst == Burst::Window && !(ComputerActs(game) && IsClaimWindow(hand.GetPhase()))) {
                _burst = Burst::Discard;
            }
            if (_burst == Burst::Discard && !ComputerActs(game)) {
                _burst = Burst::None;
                HoldScoreTableIfBeaten(game, _burstSerial);
                return;
            }
        }
    }

    void MahjongPaceComponent::FinishFrame(const MahjongGame& game, bool winningTileFlies) {
        // After the countdown of `PlayFrame`: the frame in which the tile lands takes none of the hold's time
        if (_handOverHoldWaits && !winningTileFlies) {
            _handOverHoldWaits = false;
        }
        const bool holdRuns = _handOverHoldLeft > 0.0f && TableIsLive(game);
        if (holdRuns || (ComputerActs(game) && !IsRefused(game.GetSession()))) {
            CoreManager::GetFrameDemand().Need(AnimationFrameClass::FiniteEffect);
        }
    }

    void MahjongPaceComponent::DropComputerStep() {
        _thinking.Drop();
        _step.reset();
        _burst = Burst::None;
        _firstInWindow = false;
    }

    void MahjongPaceComponent::HoldWonHand(const MahjongGame& game) {
        // The tutorial keeps the pace of its script, whose step on the score table points at the plate
        if (_winHoldSeconds <= 0.0f || game.IsTutorialOpen()) {
            return;
        }
        HoldScoreTable(game, _winHoldSeconds);
        // The table tells of a win from its draw: the update that asks for the frames of a running clock is already past
        CoreManager::GetFrameDemand().Request();
    }

    void MahjongPaceComponent::HoldScoreTableIfBeaten(const MahjongGame& game, int serialBefore) {
        const HandModel& hand = game.GetMatch().Hand();
        const Optional<ClaimWindowResult>& window = hand.LastClaimWindow();
        if (!window || window->serial == serialBefore || hand.GetPhase() != Phase::Finished || !hand.Result()) {
            return;
        }
        // The window ended the hand: a mahjong on its discard won it, and a claim of a person lost to it
        if (hand.Result()->source != WinSource::Discard || hand.Result()->winner != window->winner) {
            return;
        }
        const bool personBeaten = eastl::any_of(window->beaten.begin(), window->beaten.end(), [&](const LostClaim& lost) { return game.GetSession().KindOf(lost.seat) == SeatKind::Person; });
        if (personBeaten) {
            HoldScoreTable(game, kClaimLostSeconds);
        }
    }

    bool MahjongPaceComponent::HandOverHeld() const {
        const MahjongGame* game = MahjongGame::GetActive();
        return _handOverHoldLeft > 0.0f && game != nullptr && SeenHandOf(*game) == _handOverHoldOf;
    }

    void MahjongPaceComponent::HoldScoreTable(const MahjongGame& game, float baseSeconds) {
        const SeenHand now = SeenHandOf(game);
        const float left = now == _handOverHoldOf ? _handOverHoldLeft : 0.0f;
        _handOverHoldLeft = eastl::max(left, ScaledSeconds(baseSeconds, game.GetAnimationSpeed()));
        _handOverHoldOf = now;
        // The hold counts from the landing of the winning tile
        _handOverHoldWaits = true;
    }

    bool MahjongPaceComponent::IsRefused(const TableSession& session) const {
        return _refused && _refused->version == session.Version() && _refused->starts == session.StartCount();
    }

    bool MahjongPaceComponent::BeginComputerStep(TableSession& session, const HandModel& hand) {
        BE_PROFILE_SCOPE("MahjongPace::BeginComputerStep");
        Optional<ComputerStepJob> job = session.BeginComputerStep();
        if (!job) {
            return false;
        }
        if (_burst == Burst::None) {
            _firstInWindow = IsClaimWindow(hand.GetPhase());
            _burstSerial = WindowSerial(hand);
        }
        _step = StepInProgress{job->Version(), job->StartCount()};
        if (CoreManager::GetControlService().IsManualClock()) {
            job->Run();  // frames are `step`s of a script there: the answer is computed at once, whatever the clock of the machine says
        }
        _thinking.Start(std::move(*job));
        return true;
    }

}  // namespace BECore::Mahjong
