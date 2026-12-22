#pragma once

#include <EASTL/array.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/Game/TableSession.h>

namespace BECore::Mahjong {

    CORE_ENUM(MatchLogKind, uint8_t, Start, Hand, Action, Settlement, End)

    /**
     * @brief One thing that happened in a match, as plain data. `kind` says which members are meant; the others keep their defaults.
     *
     * - `Start`: the first event of a match; `levels` has one per seat, also the seats a person plays. `state` is set when the match
     *   began from a position (`Match::Start` with a `FixedStart`): the first hand is then its deal, not the seed's.
     * - `Hand`: the dealt tiles of every seat (`concealed`, East's 14 included, and the `bonus` tiles already laid open). Nothing is
     *   hidden: the log is the owner's.
     * - `Action`: only accepted actions are logged.
     * - `Settlement`: the same `HandSettlement` `Match::History()` keeps.
     * - `End`: the final `scores` and the `standings` (seats best first).
     *
     * `operator==` compares the members of the kind; for a `Settlement` the kind, the winners, the way of a draw, east, round wind,
     * scores, deltas and the stakes left (the breakdowns are for the reader of the log and are not part of what replays).
     */
    struct MatchLogEvent {
        MatchLogKind kind = MatchLogKind::Start;

        // Start
        uint32_t seed = 0;
        MahjongSettings settings;
        SeatSetup seats = kDefaultSeatSetup;
        SeatLevels levels = UniformLevels(kDefaultLevel);
        MatchLogOrigin origin;
        Optional<FixedStart> state;

        // Hand
        int number = 0;
        Seat east = 0;
        Wind roundWind = Wind::East;
        SeatWinds winds{};
        Array<Vector<Tile>, kSeatCount> concealed;
        Array<Vector<Tile>, kSeatCount> bonus;

        // Action
        Seat seat = kNoSeat;
        SeatKind by = SeatKind::Computer;
        HandAction action;

        // Settlement
        HandSettlement settlement;

        // End
        SeatScores scores{};
        Array<Seat, kSeatCount> standings{};

        bool operator==(const MatchLogEvent& other) const;
    };

    /// The `Hand` event of the hand `match` has just dealt: what the session logs, and what a replay compares the log's with.
    [[nodiscard]] MatchLogEvent MakeHandEvent(const Match& match);

    /// The `End` event of a match whose last hand was just settled: the final scores and standings.
    [[nodiscard]] MatchLogEvent MakeEndEvent(const Match& match);

    /// Receives the events of a session in order. The session calls it on the thread that drives the table.
    class IMatchLogSink {
    public:
        virtual ~IMatchLogSink() = default;
        virtual void OnEvent(const MatchLogEvent& event) = 0;
    };

    /// A sink that keeps the events, for tests and for a replay.
    class MatchLog final : public IMatchLogSink {
    public:
        void OnEvent(const MatchLogEvent& event) override {
            _events.push_back(event);
        }

        [[nodiscard]] const Vector<MatchLogEvent>& Events() const noexcept {
            return _events;
        }
        void Clear() noexcept {
            _events.clear();
        }

    private:
        Vector<MatchLogEvent> _events;
    };

    /// Why a replay stopped.
    CORE_ENUM(ReplayProblem, uint8_t,
              NoStart,             // the log does not begin with a `Start`, or an event comes when the match cannot take it
              BadSettings,         // the `Start` settings are not playable
              HandMismatch,        // a `Hand` event differs from the hand the match dealt
              ActionRefused,       // `Apply` refused an `Action` event
              SettlementMismatch,  // the hand ended differently (what `MatchLogEvent::operator==` compares of a settlement)
              SettlementRefused,   // a `Settlement` event while the hand is not finished (or the match is over)
              EndMismatch,         // the final scores or standings, or the match is not over at `End`
              BadState             // the `Start`'s `state` (a position) is refused: the deal, the hands counted or the first hand
    )

    struct ReplayError {
        size_t index = 0;
        ReplayProblem problem = ReplayProblem::NoStart;
    };

    using ReplayStatus = std::expected<void, ReplayError>;

    /// True for a `Claim` or `Pass` while `match` has no claim window open. A window settles as soon as no seat still to decide could
    /// beat the best claim, but an older log holds the decisions of the seats asked after it: a reader of a log skips them
    /// (`ReplayMatchLog` does, right after the decision that settled the window).
    [[nodiscard]] bool IsDecisionOfASettledWindow(const Match& match, const HandAction& action);

    /// Told before each `Action` of a replay is applied.
    class IReplayWatcher {
    public:
        virtual ~IReplayWatcher() = default;

        /// `event` is `events[index]`; `match` is as it is before the action (the same view a live session gives its person).
        virtual void BeforeAction(size_t index, const MatchLogEvent& event, const Match& match) = 0;
    };

    /**
     * @brief Plays `events` on `match` (`Start`, `Apply` for every `Action`, `EndHand` for every `Settlement`). No computer players are
     *        needed: the actions are in the log, so the `levels` of a `Start` are read by nobody here.
     *
     * The `Hand`, `Settlement` and `End` events are checked against what the match makes of the actions before them, so a log that
     * was changed, or made by other rules, stops at the first event that disagrees. A second `Start` begins a new match on `match`
     * (from its `state` when it has one; a position the match refuses is `BadState`). An
     * empty log is `NoStart` at index 0. A log may lack its `Hand` and `End` events: what is missing is not checked.
     *
     * With an `echo` every event that was applied is passed on in order, exactly as `TableSession` emits them live. The `Hand` and
     * `End` events of the log itself are checked but not echoed (the match makes them again), so a log with and a log without them
     * echo the same events. Events reach the echo before a later event is found wrong: validate on a scratch match first when a
     * failure must leave no trace.
     *
     * A `watcher` is called for every `Action` about to be applied: after the skip of a decision of a settled window (never reported)
     * and before `Apply`, so an action that `Apply` then refuses was reported too. The watcher must not change `match`.
     */
    [[nodiscard]] ReplayStatus ReplayMatchLog(Span<const MatchLogEvent> events, Match& match, IMatchLogSink* echo = nullptr, IReplayWatcher* watcher = nullptr);

}  // namespace BECore::Mahjong
