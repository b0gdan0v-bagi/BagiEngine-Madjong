#include "MahjongGameControl.h"

#include <BECore/Control/Json.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongSetState.h>
#include <Mahjong/MahjongStateJson.h>

namespace BECore::Mahjong {

    namespace {

        std::unexpected<ControlError> InvalidParams(String message) {
            return std::unexpected(MakeControlError(ControlErrors::kInvalidParams, std::move(message)));
        }

        std::unexpected<ControlError> NoMatchStarted() {
            return std::unexpected(MakeControlError(GameControlErrors::kNoActiveModel, "no match has been started"));
        }

        std::unexpected<ControlError> InARoom() {
            return std::unexpected(MakeControlError(GameControlErrors::kNoActiveModel, "the game is playing in an online room"));
        }

        std::unexpected<ControlError> IllegalAction(String message) {
            return std::unexpected(MakeControlError(GameControlErrors::kIllegalAction, std::move(message)));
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

    Optional<SeatLevels> ReadResetLevels(const Json& list) {
        if (!list.is_array() || list.size() != kSeatCount) {
            return std::nullopt;
        }
        SeatLevels levels = UniformLevels(kDefaultLevel);
        size_t index = 0;
        for (const Json& item : list) {
            const Optional<int64_t> number = ReadJsonIntItem(item);
            const Optional<ComputerLevel> level = number ? LevelOf(*number) : std::nullopt;
            if (!level) {
                return std::nullopt;
            }
            levels[index++] = *level;
        }
        return levels;
    }

    std::expected<Json, ControlError> MahjongGameControl::GetState() const {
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
        Json state = TableStateToJson(context, view);
        state["theme"] = MakeJsonString(_game.GetTheme().ToStringView());  // this machine's choice: not in the online view that `TableStateToJson` shares
        return state;
    }

    std::expected<Json, ControlError> MahjongGameControl::GetActions() const {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        const Match& match = _game.GetLocalMatch();
        if (match.GetPhase() == MatchPhase::NotStarted) {
            return NoMatchStarted();
        }
        const TableSession& session = _game.GetLocalSession();
        Json actions = Json::array();
        switch (session.GetPhase()) {
            case SessionPhase::Playing:
                if (session.ActorIsPerson()) {
                    for (const HandAction& action : match.Hand().LegalActions(session.Actor())) {
                        actions.push_back(ActionToJson(action));
                    }
                }
                break;
            case SessionPhase::HandOver:
                actions.push_back(NextHandActionToJson());
                break;
            case SessionPhase::MatchOver:
                break;
        }
        return actions;
    }

    std::expected<Json, ControlError> MahjongGameControl::PerformAction(const Json& action) {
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
        Json outcome = Json::object();
        if (parsed->nextHand) {
            if (session.GetPhase() != SessionPhase::HandOver) {
                return IllegalAction("next_hand is possible only when the hand is over");
            }
            const std::expected<HandSettlement, MatchError> settled = session.NextHand();
            if (!settled) {
                return IllegalAction(Format("the hand cannot be settled: {}", EnumUtils<MatchError>::ToString(settled.error())));
            }
            outcome["applied"] = NextHandActionToJson();
            outcome["settlement"] = SettlementToJson(*settled);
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
            if (const HandStatus done = session.PerformPerson(parsed->hand); !done) {
                return IllegalAction(Format("the action was refused: {}", EnumUtils<HandError>::ToString(done.error())));
            }
            outcome["applied"] = ActionToJson(parsed->hand);
        }

        session.RunComputers();
        _game.CloseSetup();  // a controller that plays is in the game, not in its seat choice
        _game.CloseRules();  // nor in the pages of the rules
        outcome["phase"] = MakeJsonString(PhaseName(session.GetPhase()));
        outcome["version"] = session.Version();
        return outcome;
    }

    std::expected<void, ControlError> MahjongGameControl::Reset(const Json& options) {
        if (_game.IsOnlineTable()) {
            return InARoom();
        }
        uint32_t seed = _lastSeed;
        if (FindJsonMember(options, "seed") != nullptr) {
            const auto requested = GetJsonInt(options, "seed");
            if (!requested || *requested < 0 || *requested > static_cast<int64_t>(std::numeric_limits<uint32_t>::max())) {
                return InvalidParams("'seed' has to be an integer from 0 to 4294967295");
            }
            seed = static_cast<uint32_t>(*requested);
        }

        SeatSetup seats = _game.GetSeats();
        if (FindJsonMember(options, "seats") != nullptr) {
            const auto letters = GetJsonString(options, "seats");
            const Optional<SeatSetup> read = letters ? ReadSeats(*letters) : std::nullopt;
            if (!read) {
                return InvalidParams("'seats' has to be four letters, P for a person and C for a computer, such as \"PCCC\"");
            }
            seats = *read;
        }

        SeatLevels levels = _game.GetLevels();
        const Json* levelsMember = FindJsonMember(options, "levels");
        if (levelsMember != nullptr) {
            if (FindJsonMember(options, "level") != nullptr) {
                return InvalidParams("'level' and 'levels' cannot be given together");
            }
            const Optional<SeatLevels> read = ReadResetLevels(*levelsMember);
            if (!read) {
                return InvalidParams(Format("'levels' has to be an array of {} integers, each {}", kSeatCount, LevelRangeText().c_str()));
            }
            levels = *read;
        } else if (FindJsonMember(options, "level") != nullptr) {
            const auto number = GetJsonInt(options, "level");
            const Optional<ComputerLevel> read = number ? LevelOf(*number) : std::nullopt;
            if (!read) {
                return InvalidParams(Format("'level' has to be {}", LevelRangeText().c_str()));
            }
            levels = UniformLevels(*read);
        }

        MahjongSettings settings = _game.GetSettings();
        if (FindJsonMember(options, "hands") != nullptr) {
            const auto hands = GetJsonInt(options, "hands");
            if (!hands || (*hands != kShortMatchHands && *hands != kFullMatchHands)) {
                return InvalidParams(Format("'hands' has to be {} or {}", kShortMatchHands, kFullMatchHands));
            }
            settings.handsPerMatch = static_cast<int>(*hands);
        }
        if (FindJsonMember(options, "flowers") != nullptr) {
            const auto flowers = GetJsonBool(options, "flowers");
            if (!flowers) {
                return InvalidParams("'flowers' has to be true or false");
            }
            settings.flowers = *flowers;
        }
        if (!IsPlayable(settings)) {
            return InvalidParams("the settings of the game cannot be played");
        }

        // Every option is read and checked: from here on the match starts and nothing is refused.
        _game.SetSettings(settings);
        _game.SetSeats(seats);
        _game.SetLevels(levels);
        if (const MatchStatus started = _game.StartMatch(seed); !started) {
            return InvalidParams(Format("the match did not start: {}", EnumUtils<MatchError>::ToString(started.error())));
        }
        _lastSeed = seed;
        _game.GetLocalSession().RunComputers();  // StartMatch closed the seat choice: a reset is a controller entering the game
        return {};
    }

    std::expected<void, ControlError> MahjongGameControl::SetState(const Json& state) {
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
