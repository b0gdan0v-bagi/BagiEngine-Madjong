#include "MahjongSetState.h"

#include <BECore/Control/ControlParams.h>
#include <Mahjong/Game/Match.h>
#include <Mahjong/MahjongGame.h>
#include <Mahjong/MahjongOptions.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/MatchLogJson.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kKeyDeal = "deal";
        constexpr StringView kKeyLog = "log";
        constexpr StringView kKeyUntil = "until";
        constexpr StringView kKeySeed = "seed";
        constexpr StringView kKeySettings = "settings";
        constexpr StringView kKeyScores = "scores";
        constexpr StringView kKeyHandsPlayed = "handsPlayed";
        constexpr StringView kKeyHonba = "honba";
        constexpr StringView kKeyTableStakes = "tableStakes";

        bool Has(JsonView object, StringView key) {
            return FindParam(object, key).has_value();
        }

        std::unexpected<ControlError> NotAnInteger(StringView path, int64_t low, int64_t high) {
            return InvalidParams(Format("'{}' has to be an integer from {} to {}", path, low, high));
        }

        /// The member `key` of `object` as an integer in `low..high`; `path` names it in the error.
        std::expected<int64_t, ControlError> ReadInt(JsonView object, StringView key, StringView path, int64_t low, int64_t high) {
            const Optional<int64_t> value = GetParamInt(object, key);
            if (!value || *value < low || *value > high) {
                return NotAnInteger(path, low, high);
            }
            return *value;
        }

        std::expected<void, ControlError> ReadSeatsAndLevels(JsonView state, SeatSetup& seats, SeatLevels& levels) {
            if (const std::expected<void, ControlError> read = ReadSeatsOption(state, seats); !read) {
                return read;
            }
            return ReadLevelOptions(state, levels);
        }

        /// `settings` of the call over the game's: every member optional, the ones left out keep the game's.
        std::expected<MahjongSettings, ControlError> ReadSettings(JsonView state, MahjongSettings settings) {
            const Optional<JsonView> member = FindParam(state, kKeySettings);
            if (!member) {
                return settings;
            }
            if (!member->IsObject()) {
                return InvalidParams("'settings' has to be an object");
            }
            // First, since the rules bring values of their own: what the call says wins over them.
            if (const std::expected<void, ControlError> read = ReadRulesOption(*member, "rules", "settings.rules", settings); !read) {
                return std::unexpected(read.error());
            }
            if (const std::expected<void, ControlError> read = ReadHandsOption(*member, "handsPerMatch", "settings.handsPerMatch", settings.rules, settings.handsPerMatch); !read) {
                return std::unexpected(read.error());
            }
            if (const std::expected<void, ControlError> read = ReadBoolOption(*member, "replayDrawnHand", "settings.replayDrawnHand", settings.replayDrawnHand); !read) {
                return std::unexpected(read.error());
            }
            if (const std::expected<void, ControlError> read = ReadFlowersOption(*member, "flowers", "settings.flowers", settings); !read) {
                return std::unexpected(read.error());
            }
            if (Has(*member, "limit")) {
                const auto limit = ReadInt(*member, "limit", "settings.limit", 0, kMaxLimit);
                if (!limit) {
                    return std::unexpected(limit.error());
                }
                settings.limit = static_cast<int>(*limit);
            }
            if (Has(*member, "startingScore")) {
                const auto starting = ReadInt(*member, "startingScore", "settings.startingScore", -kMaxScore, kMaxScore);
                if (!starting) {
                    return std::unexpected(starting.error());
                }
                settings.startingScore = static_cast<int>(*starting);
            }
            if (!IsPlayable(settings)) {
                return InvalidParams("the settings of the game cannot be played");
            }
            return settings;
        }

        /// `scores` (four integers), or `startingScore` for every seat when left out.
        std::expected<SeatScores, ControlError> ReadScores(JsonView state, int startingScore) {
            SeatScores scores{};
            const Optional<JsonView> member = FindParam(state, kKeyScores);
            if (!member) {
                scores.fill(startingScore);
                return scores;
            }
            if (!member->IsArray() || member->Size() != kSeatCount) {
                return InvalidParams(Format("'scores' has to be an array of {} integers", kSeatCount));
            }
            size_t seat = 0;
            for (const JsonView item : member->Items()) {
                const Optional<int64_t> value = item.AsInt64();
                if (!value || *value < -kMaxScore || *value > kMaxScore) {
                    return InvalidParams(Format("'scores' has to hold integers from {} to {}", -kMaxScore, kMaxScore));
                }
                scores[seat++] = static_cast<int>(*value);
            }
            return scores;
        }

        /// The form with `deal` (`state` has it, and no `log`).
        std::expected<SetStateDeal, ControlError> ParseDeal(JsonView state, const SetStateDefaults& defaults) {
            if (Has(state, kKeyUntil)) {
                return InvalidParams("'until' is a key of 'log', not of 'deal'");
            }
            const Optional<JsonView> dealMember = FindParam(state, kKeyDeal);

            SetStateDeal request;
            const auto seed = ReadSeedOption(state, defaults.seed);
            if (!seed) {
                return std::unexpected(seed.error());
            }
            request.seed = *seed;
            request.seats = defaults.seats;
            request.levels = defaults.levels;
            if (const auto read = ReadSeatsAndLevels(state, request.seats, request.levels); !read) {
                return std::unexpected(read.error());
            }
            const auto settings = ReadSettings(state, defaults.settings);
            if (!settings) {
                return std::unexpected(settings.error());
            }
            request.settings = *settings;

            if (Has(state, kKeyHandsPlayed)) {
                const auto played = ReadInt(state, kKeyHandsPlayed, kKeyHandsPlayed, 0, MaxHandsPlayed(request.settings) - 1);
                if (!played) {
                    return std::unexpected(played.error());
                }
                request.start.handsPlayed = static_cast<int>(*played);
            }
            if (Has(state, kKeyHonba)) {
                const auto honba = ReadInt(state, kKeyHonba, kKeyHonba, 0, MaxStartHonba(request.settings.rules));
                if (!honba) {
                    return std::unexpected(honba.error());
                }
                request.start.honba = static_cast<int>(*honba);
            }
            if (Has(state, kKeyTableStakes)) {
                const auto stakes = ReadInt(state, kKeyTableStakes, kKeyTableStakes, 0, MaxStartTableStakes(request.settings.rules));
                if (!stakes) {
                    return std::unexpected(stakes.error());
                }
                request.start.tableStakes = static_cast<int>(*stakes);
            }
            const auto scores = ReadScores(state, request.settings.startingScore);
            if (!scores) {
                return std::unexpected(scores.error());
            }
            request.start.scores = *scores;

            auto deal = FixedDealFromJson(*dealMember);
            if (!deal) {
                return InvalidParams(Format("'deal': {}", deal.error()));
            }
            request.start.deal = std::move(*deal);
            if (const auto wall = TryBuildFixedWall(request.start.deal, request.settings.flowers, WallShapeOf(request.settings.rules), request.settings.rules.redFives); !wall) {
                return InvalidParams(Format("the deal cannot be played: {}", wall.error()));
            }
            return request;
        }

        /// The form with `log` (`state` has it, and no `deal`).
        std::expected<SetStateLog, ControlError> ParseLog(JsonView state, const SetStateDefaults& defaults) {
            for (const StringView key : {kKeySeed, kKeySettings, kKeyScores, kKeyHandsPlayed, kKeyHonba, kKeyTableStakes}) {
                if (Has(state, key)) {
                    return InvalidParams(Format("'{}' is a key of 'deal', not of 'log'", key));
                }
            }
            const Optional<String> text = GetParamString(state, kKeyLog);
            if (!text) {
                return InvalidParams("'log' has to be a string with the text of a match log (JSON lines)");
            }
            std::expected<Vector<MatchLogEvent>, String> parsed = ParseMatchLog(StringView(text->c_str(), text->size()));
            if (!parsed) {
                return InvalidParams(Format("'log': {}", parsed.error()));
            }
            Vector<MatchLogEvent>& events = *parsed;
            if (events.empty()) {
                return InvalidParams("'log' has no events");
            }
            if (Has(state, kKeyUntil)) {
                const auto until = ReadInt(state, kKeyUntil, kKeyUntil, 1, static_cast<int64_t>(events.size()));
                if (!until) {
                    return std::unexpected(until.error());
                }
                events.resize(static_cast<size_t>(*until));
            }
            SeatSetup seats = defaults.seats;
            SeatLevels levels = defaults.levels;
            if (const auto read = ReadSeatsAndLevels(state, seats, levels); !read) {
                return std::unexpected(read.error());
            }
            if (events.front().kind == MatchLogKind::Start) {  // a first event that is none is the replay's refusal
                events.front().seats = seats;
                events.front().levels = levels;
            }
            return SetStateLog{std::move(events)};
        }

        std::expected<void, ControlError> StartDeal(MahjongGame& game, const SetStateDeal& request) {
            Match scratch;
            if (const MatchStatus tried = scratch.Start(request.settings, request.seed, request.start); !tried) {
                return InvalidParams(Format("the position cannot be played: {}", EnumUtils<MatchError>::ToString(tried.error())));
            }
            const MahjongSettings oldSettings = game.GetSettings();
            const SeatSetup oldSeats = game.GetSeats();
            const SeatLevels oldLevels = game.GetLevels();
            game.SetSettings(request.settings);
            game.SetSeats(request.seats);
            game.SetLevels(request.levels);
            if (const MatchStatus started = game.StartFixedMatch(request.seed, request.start); !started) {
                game.SetSettings(oldSettings);  // cannot happen after the scratch match took it, but a refusal must change nothing
                game.SetSeats(oldSeats);
                game.SetLevels(oldLevels);
                return InvalidParams(Format("the match did not start: {}", EnumUtils<MatchError>::ToString(started.error())));
            }
            return {};
        }

        std::expected<void, ControlError> StartLog(MahjongGame& game, const SetStateLog& request) {
            if (const auto started = game.StartFromLog(request.events); !started) {
                return InvalidParams(Format("the log does not replay: event {} ({})", started.error().index, EnumUtils<ReplayProblem>::ToString(started.error().problem)));
            }
            return {};
        }

    }  // namespace

    std::expected<SetStateRequest, ControlError> ParseSetState(JsonView state, const SetStateDefaults& defaults) {
        if (!state.IsObject()) {
            return InvalidParams("set_state takes an object with 'deal' (a position) or 'log' (a match log)");
        }
        const bool hasDeal = Has(state, kKeyDeal);
        const bool hasLog = Has(state, kKeyLog);
        if (hasDeal == hasLog) {
            return InvalidParams(hasDeal ? "'deal' and 'log' cannot be given together" : "set_state needs 'deal' (a position) or 'log' (a match log)");
        }
        if (hasLog) {
            auto log = ParseLog(state, defaults);
            if (!log) {
                return std::unexpected(log.error());
            }
            return SetStateRequest(std::move(*log));
        }
        auto deal = ParseDeal(state, defaults);
        if (!deal) {
            return std::unexpected(deal.error());
        }
        return SetStateRequest(std::move(*deal));
    }

    std::expected<void, ControlError> StartSetState(MahjongGame& game, const SetStateRequest& request) {
        const std::expected<void, ControlError> started =
            std::holds_alternative<SetStateDeal>(request) ? StartDeal(game, std::get<SetStateDeal>(request)) : StartLog(game, std::get<SetStateLog>(request));
        if (!started) {
            return started;
        }
        game.GetLocalSession().RunComputers();
        return {};
    }

}  // namespace BECore::Mahjong
