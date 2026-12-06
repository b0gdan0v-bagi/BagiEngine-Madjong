#include "TableSession.h"

#include <Mahjong/Game/MatchLog.h>

namespace BECore::Mahjong {

    namespace {

        constexpr size_t kSeatLetterCount = kSeatCount;
        constexpr char kPersonLetter = 'P';
        constexpr char kComputerLetter = 'C';

        /// The one person of a setup, kNoSeat unless there is exactly one.
        Seat OnlyPerson(const SeatSetup& seats) noexcept {
            Seat found = kNoSeat;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seats[static_cast<size_t>(seat)] == SeatKind::Person) {
                    if (found != kNoSeat) {
                        return kNoSeat;
                    }
                    found = seat;
                }
            }
            return found;
        }

    }  // namespace

    MatchStatus TableSession::StartMatch(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, ComputerLevel level) {
        return StartMatch(settings, seed, seats, UniformLevels(level));
    }

    MatchStatus TableSession::StartMatch(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, const LevelProfile& profile) {
        return StartWith(settings, seed, seats, UniformLevels(kDefaultLevel), &profile, nullptr, nullptr);
    }

    MatchStatus TableSession::StartMatch(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, const LevelProfile& profile, const FixedStart& state) {
        return StartWith(settings, seed, seats, UniformLevels(kDefaultLevel), &profile, nullptr, &state);
    }

    MatchStatus TableSession::StartMatch(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, const SeatLevels& levels, const SeatProfiles& profiles) {
        return StartWith(settings, seed, seats, levels, nullptr, &profiles, nullptr);
    }

    MatchStatus TableSession::StartMatch(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, const SeatLevels& levels) {
        return StartWith(settings, seed, seats, levels, nullptr, nullptr, nullptr);
    }

    MatchStatus TableSession::StartMatch(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, const SeatLevels& levels, const FixedStart& state) {
        return StartWith(settings, seed, seats, levels, nullptr, nullptr, &state);
    }

    MatchStatus TableSession::StartWith(const MahjongSettings& settings, uint32_t seed, const SeatSetup& seats, const SeatLevels& levels, const LevelProfile* profile, const SeatProfiles* profiles,
                                        const FixedStart* state) {
        BE_PROFILE_SCOPE("TableSession::StartMatch");
        const MatchStatus started = state != nullptr ? _match.Start(settings, seed, *state) : _match.Start(settings, seed);
        if (!started) {
            return started;
        }
        if (profiles != nullptr) {
            _table.emplace(seed, *profiles);
        } else if (profile != nullptr) {
            _table.emplace(seed, *profile);
        } else {
            _table.emplace(seed, levels);
        }
        _seed = seed;
        _seats = seats;
        _levels = levels;
        LeaveRemote();
        _viewer = PersonCount() == 1 ? OnlyPerson(_seats) : kNoSeat;
        ++_version;
        ++_starts;
        if (_sink != nullptr) {
            MatchLogEvent start;
            start.kind = MatchLogKind::Start;
            start.seed = seed;
            start.settings = settings;
            start.seats = seats;
            start.levels = levels;
            start.origin = _origin;
            if (state != nullptr) {
                start.state = *state;
            }
            _sink->OnEvent(start);
            _sink->OnEvent(MakeHandEvent(_match));
        }
        return {};
    }

    ReplayStatus TableSession::ResumeMatch(const Vector<MatchLogEvent>& events, const SeatSetup& seats, ComputerLevel level) {
        return ResumeMatch(events, seats, UniformLevels(level));
    }

    ReplayStatus TableSession::ResumeMatch(const Vector<MatchLogEvent>& events, const SeatSetup& seats, const SeatLevels& levels) {
        return ResumeWith(events, seats, levels, nullptr);
    }

    ReplayStatus TableSession::ResumeMatch(const Vector<MatchLogEvent>& events, const SeatSetup& seats, const SeatLevels& levels, const LevelProfile& profile) {
        return ResumeWith(events, seats, levels, &profile);
    }

    ReplayStatus TableSession::ResumeWith(const Vector<MatchLogEvent>& events, const SeatSetup& seats, const SeatLevels& levels, const LevelProfile* profile) {
        BE_PROFILE_SCOPE("TableSession::ResumeMatch");
        Match scratch;
        if (ReplayStatus checked = ReplayMatchLog(events, scratch); !checked) {
            return checked;
        }
        uint32_t seed = 0;
        for (const MatchLogEvent& event : events) {
            seed = event.kind == MatchLogKind::Start ? event.seed : seed;
        }
        const ReplayStatus replayed = ReplayMatchLog(events, _match, _sink);
        ASSERT(replayed.has_value(), "ResumeMatch: a log that replayed on a scratch match does not replay");
        if (!replayed) {
            return replayed;
        }
        if (profile != nullptr) {
            _table.emplace(seed, *profile);
        } else {
            _table.emplace(seed, levels);
        }
        _seed = seed;
        _seats = seats;
        _levels = levels;
        LeaveRemote();
        _viewer = PersonCount() == 1 ? OnlyPerson(_seats) : kNoSeat;
        ++_version;
        ++_starts;
        return {};
    }

    void TableSession::ShowRemote(const SeatSetup& seats, const SeatLevels& levels, const SeatNames& names, Seat viewer, Seat actor, bool newTable) {
        _remote = true;
        _seats = seats;
        _levels = levels;
        _names = names;
        _viewer = viewer;
        _remoteActor = actor;
        ++_version;
        if (newTable) {
            ++_starts;
        }
    }

    const String& TableSession::NameOf(Seat seat) const noexcept {
        static const String kNoName;
        return IsSeat(seat) ? _names[static_cast<size_t>(seat)] : kNoName;
    }

    void TableSession::LeaveRemote() {
        _remote = false;
        _names = {};
        _remoteActor = kNoSeat;
    }

    Optional<SeatSetup> ReadSeats(const String& letters) {
        if (letters.size() != kSeatLetterCount) {
            return std::nullopt;
        }
        SeatSetup seats = kDefaultSeatSetup;
        for (size_t seat = 0; seat < kSeatLetterCount; ++seat) {
            if (letters[seat] != kPersonLetter && letters[seat] != kComputerLetter) {
                return std::nullopt;
            }
            seats[seat] = letters[seat] == kPersonLetter ? SeatKind::Person : SeatKind::Computer;
        }
        return seats;
    }

    String SeatsToLetters(const SeatSetup& seats) {
        String letters;
        for (const SeatKind kind : seats) {
            letters.push_back(kind == SeatKind::Person ? kPersonLetter : kComputerLetter);
        }
        return letters;
    }

    SessionPhase TableSession::GetPhase() const noexcept {
        return PhaseOfMatch(_match);
    }

    SeatKind TableSession::KindOf(Seat seat) const noexcept {
        return IsSeat(seat) ? _seats[static_cast<size_t>(seat)] : SeatKind::Computer;
    }

    int TableSession::PersonCount() const noexcept {
        int count = 0;
        for (const SeatKind kind : _seats) {
            count += kind == SeatKind::Person ? 1 : 0;
        }
        return count;
    }

    Seat TableSession::Actor() const {
        if (_remote) {
            return GetPhase() == SessionPhase::Playing ? _remoteActor : kNoSeat;
        }
        return GetPhase() == SessionPhase::Playing ? ComputerTable::NextActor(_match.Hand()) : kNoSeat;
    }

    bool TableSession::ActorIsPerson() const {
        const Seat actor = Actor();
        return IsSeat(actor) && KindOf(actor) == SeatKind::Person;
    }

    std::expected<ComputerStepJob, HandError> TableSession::MakeComputerJob() {
        BE_PROFILE_SCOPE("TableSession::MakeComputerJob");
        if (_remote || GetPhase() != SessionPhase::Playing || !_table) {
            return std::unexpected(HandError::WrongPhase);
        }
        if (ActorIsPerson()) {
            return std::unexpected(HandError::NotYourTurn);
        }
        ComputerStepJob job;
        job._version = _version;
        job._starts = _starts;
        if (_script != nullptr) {
            job._actor = Actor();
            job._decision.action = _script->Action(_match.Hand(), job._actor);
            if (job.Ready()) {
                return job;
            }
        }
        std::expected<ComputerTable::BegunStep, HandError> begun = _table->BeginStep(_match.Hand());
        if (!begun) {
            return std::unexpected(begun.error());
        }
        job._actor = begun->actor;
        job._decision = std::move(begun->decision);
        return job;
    }

    StepResult TableSession::ApplyComputerJob(const ComputerStepJob& job) {
        BE_PROFILE_SCOPE("TableSession::ApplyComputerJob");
        const HandAction action = job.Action();
        const StepResult step = ComputerTable::FinishStep(_match.Hand(), job.Actor(), action);
        if (step) {
            // Only an applied decision is absorbed: a job that was dropped, stale or refused leaves the player's evidence.
            if (_table) {
                _table->Absorb(job.Actor(), job._decision);
            }
            LogAction(job.Actor(), *step);
            CoverForNextPerson();
            ++_version;
        }
        return step;
    }

    Optional<ComputerStepJob> TableSession::BeginComputerStep() {
        std::expected<ComputerStepJob, HandError> job = MakeComputerJob();
        return job ? Optional<ComputerStepJob>(std::move(*job)) : std::nullopt;
    }

    Optional<StepResult> TableSession::FinishComputerStep(const ComputerStepJob& job) {
        if (_remote || job.Version() != _version || job.StartCount() != _starts) {
            return std::nullopt;
        }
        ASSERT(job.Done(), "FinishComputerStep: the job is not done");
        if (!job.Done()) {
            return std::unexpected(HandError::WrongPhase);
        }
        return ApplyComputerJob(job);
    }

    StepResult TableSession::StepComputer() {
        std::expected<ComputerStepJob, HandError> job = MakeComputerJob();
        if (!job) {
            return std::unexpected(job.error());
        }
        job->Run();
        return ApplyComputerJob(*job);
    }

    int TableSession::RunComputers() {
        int steps = 0;
        while (!_remote && GetPhase() == SessionPhase::Playing && !ActorIsPerson()) {
            if (steps >= kMaxComputerSteps) {
                ASSERT(false, "RunComputers: the hand does not end");
                break;
            }
            if (const StepResult step = StepComputer(); !step) {
                ASSERT(false, "RunComputers: a computer player's action was refused");
                break;
            }
            ++steps;
        }
        return steps;
    }

    HandStatus TableSession::PerformPerson(const HandAction& action) {
        BE_PROFILE_SCOPE("TableSession::PerformPerson");
        if (GetPhase() != SessionPhase::Playing) {
            return std::unexpected(HandError::WrongPhase);
        }
        if (_remote) {
            return std::unexpected(HandError::NotYourTurn);
        }
        const Seat actor = Actor();
        if (KindOf(actor) != SeatKind::Person) {
            return std::unexpected(HandError::NotYourTurn);
        }
        Optional<TableView> before;
        if (_observer != nullptr) {
            before = MakeTableView(_match.Hand(), actor);
        }
        if (const HandStatus applied = _match.Hand().Apply(actor, action); !applied) {
            return applied;
        }
        if (PersonCount() >= 2) {
            _viewer = actor;
        }
        LogAction(actor, action);
        CoverForNextPerson();
        ++_version;
        if (_observer != nullptr) {
            _observer->OnPersonMove(*before, action, Context());
        }
        return {};
    }

    std::expected<HandSettlement, MatchError> TableSession::NextHand() {
        BE_PROFILE_SCOPE("TableSession::NextHand");
        if (_remote) {
            return std::unexpected(MatchError::NotInHand);
        }
        std::expected<HandSettlement, MatchError> settled = _match.EndHand();
        if (settled) {
            if (_table) {
                _table->StartHand();
            }
            if (_sink != nullptr) {
                MatchLogEvent event;
                event.kind = MatchLogKind::Settlement;
                event.settlement = *settled;
                _sink->OnEvent(event);
                LogAfterSettlement();
            }
            CoverForNextPerson();
            ++_version;
        }
        return settled;
    }

    bool TableSession::HandoffPending() const {
        return !_remote && PersonCount() >= 2 && ActorIsPerson() && Actor() != _viewer;
    }

    void TableSession::Reveal() {
        if (_remote || !ActorIsPerson()) {
            return;
        }
        const Seat actor = Actor();
        if (PersonCount() >= 2 && _viewer != actor) {
            _viewer = actor;
            ++_version;
        }
    }

    void TableSession::LogAction(Seat seat, const HandAction& action) {
        if (_sink == nullptr) {
            return;
        }
        MatchLogEvent event;
        event.kind = MatchLogKind::Action;
        event.seat = seat;
        event.by = KindOf(seat);
        event.action = action;
        _sink->OnEvent(event);
    }

    void TableSession::LogAfterSettlement() {
        if (_sink == nullptr) {
            return;
        }
        if (_match.GetPhase() == MatchPhase::InHand) {
            _sink->OnEvent(MakeHandEvent(_match));
            return;
        }
        _sink->OnEvent(MakeEndEvent(_match));
    }

    void TableSession::CoverForNextPerson() {
        if (HandoffPending()) {
            _viewer = kNoSeat;
        }
    }

}  // namespace BECore::Mahjong
