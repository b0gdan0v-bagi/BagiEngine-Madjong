#include "MahjongGameControl.h"

#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongOptions.h>
#include <Mahjong/MahjongSetState.h>
#include <Mahjong/MahjongStateJson.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kKeyHands = "hands";
        constexpr StringView kKeyFlowers = "flowers";
        constexpr StringView kKeyRules = "rules";

        std::unexpected<ControlError> NoMatchStarted() {
            return std::unexpected(MakeControlError(AppControlErrors::kNoActiveModel, "no match has been started"));
        }

        std::unexpected<ControlError> InARoom() {
            return std::unexpected(MakeControlError(AppControlErrors::kNoActiveModel, "the game is playing in an online room"));
        }

        std::unexpected<ControlError> IllegalAction(String message) {
            return std::unexpected(MakeControlError(AppControlErrors::kIllegalAction, std::move(message)));
        }

        /// The seat the client sees through: the person who has to act, else the first person, else kNoSeat (a spectator).
        Seat ViewSeat(const TableSession& session) {
            if (session.ActorIsPerson()) {
                return session.Actor();
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (session.KindOf(seat) == SeatKind::Person) {
                    return seat;
                }
            }
            return kNoSeat;
        }

    }  // namespace

    std::expected<void, ControlError> MahjongGameControl::WriteState(JsonWriter& writer) const {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        const Match& match = _game.GetLocalMatch();
        if (match.GetPhase() == MatchPhase::NotStarted) {
            return NoMatchStarted();
        }
        const TableSession& session = _game.GetLocalSession();
        // A spectator (no person seat) sees the public table and no own tiles: the view of seat 0 is made only for the numbers every
        // seat sees (and the hands are in `result` once the hand is over).
        const Seat seat = ViewSeat(session);
        const TableView view = MakeTableView(match.Hand(), seat == kNoSeat ? 0 : seat);

        StateJsonContext context{match};
        context.phase = session.GetPhase();
        context.version = session.Version();
        context.viewSeat = seat;
        context.kinds = &session.Seats();
        context.levels = &session.Levels();
        context.theme = _game.GetTheme().ToStringView();  // this machine's choice: the online view shares the writer and has none
        WriteTableState(writer, context, view);
        return {};
    }

    std::expected<void, ControlError> MahjongGameControl::WriteActions(JsonWriter& writer) const {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        const Match& match = _game.GetLocalMatch();
        if (match.GetPhase() == MatchPhase::NotStarted) {
            return NoMatchStarted();
        }
        const TableSession& session = _game.GetLocalSession();
        writer.BeginArray();
        switch (session.GetPhase()) {
            case SessionPhase::Playing:
                if (session.ActorIsPerson()) {
                    for (const HandAction& action : match.Hand().LegalActions(session.Actor())) {
                        WriteAction(writer, action);
                    }
                }
                break;
            case SessionPhase::HandOver:
                WriteNextHandAction(writer);
                break;
            case SessionPhase::MatchOver:
                break;
        }
        writer.EndArray();
        return {};
    }

    std::expected<void, ControlError> MahjongGameControl::PerformAction(JsonView action, JsonWriter& outcome) {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        if (_game.GetLocalMatch().GetPhase() == MatchPhase::NotStarted) {
            return NoMatchStarted();
        }
        const std::expected<ControlAction, ControlError> parsed = ActionFromJson(action);
        if (!parsed) {
            return std::unexpected(parsed.error());
        }

        TableSession& session = _game.GetLocalSession();
        Optional<HandSettlement> settlement;
        if (parsed->nextHand) {
            if (session.GetPhase() != SessionPhase::HandOver) {
                return IllegalAction("next_hand is possible only when the hand is over");
            }
            _game.ExcludeMatchFromStats();  // a match a tool plays is not the player's
            const std::expected<HandSettlement, MatchError> settled = session.NextHand();
            if (!settled) {
                return IllegalAction(Format("the hand cannot be settled: {}", EnumUtils<MatchError>::ToString(settled.error())));
            }
            settlement = *settled;
        } else {
            if (session.GetPhase() != SessionPhase::Playing) {
                return IllegalAction("the hand is over: next_hand or reset is possible, nothing else");
            }
            if (!session.ActorIsPerson()) {
                return IllegalAction("it is not a person's turn");
            }
            const Vector<HandAction> legal = _game.GetLocalMatch().Hand().LegalActions(session.Actor());
            if (eastl::find(legal.begin(), legal.end(), parsed->hand) == legal.end()) {
                return IllegalAction("the action is not among the legal actions now (see list_actions)");
            }
            _game.ExcludeMatchFromStats();
            if (const HandStatus done = session.PerformPerson(parsed->hand); !done) {
                return IllegalAction(Format("the action was refused: {}", EnumUtils<HandError>::ToString(done.error())));
            }
        }

        session.RunComputers();
        _game.CloseSetup();  // a controller that plays is in the game, not in its seat choice
        _game.CloseRules();  // nor in the pages of the rules
        _game.CloseReview();

        // Past the last refusal: the one object is written whole, its keys in byte order (the answer is read by text).
        outcome.BeginObject();
        outcome.Key("applied");
        if (parsed->nextHand) {
            WriteNextHandAction(outcome);
        } else {
            WriteAction(outcome, parsed->hand);
        }
        outcome.Member("phase", PhaseName(session.GetPhase()));
        if (settlement) {
            outcome.Key("settlement");
            WriteSettlement(outcome, *settlement);
        }
        outcome.Member("version", session.Version());
        outcome.EndObject();
        return {};
    }

    std::expected<void, ControlError> MahjongGameControl::Reset(JsonView options) {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        const std::expected<uint32_t, ControlError> seed = ReadSeedOption(options, _lastSeed);
        if (!seed) {
            return std::unexpected(seed.error());
        }

        SeatSetup seats = _game.GetSeats();
        if (const std::expected<void, ControlError> read = ReadSeatsOption(options, seats); !read) {
            return read;
        }

        SeatLevels levels = _game.GetLevels();
        if (const std::expected<void, ControlError> read = ReadLevelOptions(options, levels); !read) {
            return read;
        }

        MahjongSettings settings = _game.GetSettings();
        // The rules before what they bring a value of: what the call says wins over them.
        if (const std::expected<void, ControlError> read = ReadRulesOption(options, kKeyRules, kKeyRules, settings); !read) {
            return read;
        }
        if (const std::expected<void, ControlError> read = ReadHandsOption(options, kKeyHands, kKeyHands, settings.rules, settings.handsPerMatch); !read) {
            return read;
        }
        if (const std::expected<void, ControlError> read = ReadFlowersOption(options, kKeyFlowers, kKeyFlowers, settings); !read) {
            return read;
        }
        if (!IsPlayable(settings)) {
            return InvalidParams("the settings of the game cannot be played");
        }

        // Every option is read and checked: from here on the match starts and nothing is refused.
        _game.SetSettings(settings);
        _game.SetSeats(seats);
        _game.SetLevels(levels);
        if (const MatchStatus started = _game.StartMatch(*seed); !started) {
            return InvalidParams(Format("the match did not start: {}", EnumUtils<MatchError>::ToString(started.error())));
        }
        _lastSeed = *seed;
        _game.ExcludeMatchFromStats();           // before the computers: they may finish a hand at once
        _game.GetLocalSession().RunComputers();  // StartMatch closed the seat choice: a reset is a controller entering the game
        return {};
    }

    std::expected<void, ControlError> MahjongGameControl::SetState(JsonView state) {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        SetStateDefaults defaults;
        defaults.seats = _game.GetSeats();
        defaults.levels = _game.GetLevels();
        defaults.settings = _game.GetSettings();
        defaults.seed = _lastSeed;
        const std::expected<SetStateRequest, ControlError> request = ParseSetState(state, defaults);
        if (!request) {
            return std::unexpected(request.error());
        }
        if (const std::expected<void, ControlError> started = StartSetState(_game, *request); !started) {
            return started;
        }
        if (const SetStateDeal* deal = std::get_if<SetStateDeal>(&*request)) {
            _lastSeed = deal->seed;
        }
        return {};
    }

    uint64_t MahjongGameControl::GetStateVersion() const {
        return _game.GetLocalSession().Version();
    }

}  // namespace BECore::Mahjong
