#include "MahjongOptions.h"

#include <BECore/Control/ControlParams.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/Rules/RulePresets.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kKeySeed = "seed";
        constexpr StringView kKeySeats = "seats";
        constexpr StringView kKeyLevel = "level";
        constexpr StringView kKeyLevels = "levels";

        bool Has(JsonView object, StringView key) {
            return FindParam(object, key).has_value();
        }

        /// The member `level` through @p levelOf, which says what numbers are levels.
        std::expected<void, ControlError> ReadLevelMember(JsonView object, FunctionRef<Optional<ComputerLevel>(int64_t)> levelOf, ComputerLevel& level) {
            if (!Has(object, kKeyLevel)) {
                return {};
            }
            const Optional<int64_t> number = GetParamInt(object, kKeyLevel);
            const Optional<ComputerLevel> read = number ? levelOf(*number) : std::nullopt;
            if (!read) {
                return InvalidParams(Format("'level' has to be {}", LevelRangeText().c_str()));
            }
            level = *read;
            return {};
        }

    }  // namespace

    Optional<SeatLevels> ReadResetLevels(JsonView list) {
        if (!list.IsArray() || list.Size() != kSeatCount) {
            return std::nullopt;
        }
        SeatLevels levels = UniformLevels(kDefaultLevel);
        size_t index = 0;
        for (const JsonView item : list.Items()) {
            const Optional<int64_t> number = item.AsInt64();
            const Optional<ComputerLevel> level = number ? LevelOf(*number) : std::nullopt;
            if (!level) {
                return std::nullopt;
            }
            levels[index++] = *level;
        }
        return levels;
    }

    std::expected<uint32_t, ControlError> ReadSeedOption(JsonView object, uint32_t fallback) {
        if (!Has(object, kKeySeed)) {
            return fallback;
        }
        const Optional<int64_t> seed = GetParamInt(object, kKeySeed);
        if (!seed || *seed < 0 || *seed > static_cast<int64_t>(std::numeric_limits<uint32_t>::max())) {
            return InvalidParams("'seed' has to be an integer from 0 to 4294967295");
        }
        return static_cast<uint32_t>(*seed);
    }

    std::expected<void, ControlError> ReadSeatsOption(JsonView object, SeatSetup& seats) {
        if (!Has(object, kKeySeats)) {
            return {};
        }
        const Optional<String> letters = GetParamString(object, kKeySeats);
        const Optional<SeatSetup> read = letters ? ReadSeats(*letters) : std::nullopt;
        if (!read) {
            return InvalidParams("'seats' has to be four letters, P for a person and C for a computer, such as \"PCCC\"");
        }
        seats = *read;
        return {};
    }

    std::expected<void, ControlError> ReadLevelOption(JsonView object, ComputerLevel& level) {
        return ReadLevelMember(object, LevelOf, level);
    }

    std::expected<void, ControlError> ReadRoomLevelOption(JsonView object, ComputerLevel& level) {
        return ReadLevelMember(object, StoredLevelOf, level);
    }

    std::expected<void, ControlError> ReadLevelOptions(JsonView object, SeatLevels& levels) {
        if (const Optional<JsonView> member = FindParam(object, kKeyLevels)) {
            if (Has(object, kKeyLevel)) {
                return InvalidParams("'level' and 'levels' cannot be given together");
            }
            const Optional<SeatLevels> read = ReadResetLevels(*member);
            if (!read) {
                return InvalidParams(Format("'levels' has to be an array of {} integers, each {}", kSeatCount, LevelRangeText().c_str()));
            }
            levels = *read;
            return {};
        }
        if (!Has(object, kKeyLevel)) {
            return {};
        }
        ComputerLevel level = kDefaultLevel;
        if (std::expected<void, ControlError> read = ReadLevelOption(object, level); !read) {
            return read;
        }
        levels = UniformLevels(level);
        return {};
    }

    std::expected<void, ControlError> ReadHandsOption(JsonView object, StringView key, StringView path, int& hands) {
        if (!Has(object, key)) {
            return {};
        }
        const Optional<int64_t> number = GetParamInt(object, key);
        if (!number || (*number != kShortMatchHands && *number != kFullMatchHands)) {
            return InvalidParams(Format("'{}' has to be {} or {}", path, kShortMatchHands, kFullMatchHands));
        }
        hands = static_cast<int>(*number);
        return {};
    }

    std::expected<void, ControlError> ReadBoolOption(JsonView object, StringView key, StringView path, bool& value) {
        if (!Has(object, key)) {
            return {};
        }
        const Optional<bool> flag = GetParamBool(object, key);
        if (!flag) {
            return InvalidParams(Format("'{}' has to be true or false", path));
        }
        value = *flag;
        return {};
    }

    std::expected<void, ControlError> ReadRulesOption(JsonView object, StringView key, StringView path, MahjongSettings& settings) {
        if (!Has(object, key)) {
            return {};
        }
        const Optional<String> name = GetParamString(object, key);
        const RulePreset* preset = name ? FindRulePreset(StringView(name->data(), name->size())) : nullptr;
        if (preset == nullptr) {
            return InvalidParams(Format("'{}' has to be the name of a rule preset: {}", path, ShippedRulePresetNames()));
        }
        ApplyPreset(settings, *preset);
        return {};
    }

    std::expected<void, ControlError> ReadFlowersOption(JsonView object, StringView key, StringView path, MahjongSettings& settings) {
        if (std::expected<void, ControlError> read = ReadBoolOption(object, key, path, settings.flowers); !read) {
            return read;
        }
        if (!settings.flowers && settings.rules.flowers) {
            return InvalidParams(Format("'{}' cannot be false: the rules preset '{}' plays with the flower and season tiles", path, RulesNameOf(settings)));
        }
        return {};
    }

}  // namespace BECore::Mahjong
