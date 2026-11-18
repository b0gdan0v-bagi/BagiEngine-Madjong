#include "MahjongOptions.h"

#include <BECore/Control/Json.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <Mahjong/MahjongWireJson.h>

namespace BECore::Mahjong {

    namespace {

        constexpr StringView kKeySeed = "seed";
        constexpr StringView kKeySeats = "seats";
        constexpr StringView kKeyLevel = "level";
        constexpr StringView kKeyLevels = "levels";

        bool Has(const Json& object, StringView key) {
            return FindJsonMember(object, key) != nullptr;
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

    std::expected<uint32_t, ControlError> ReadSeedOption(const Json& object, uint32_t fallback) {
        if (!Has(object, kKeySeed)) {
            return fallback;
        }
        const Optional<int64_t> seed = GetJsonInt(object, kKeySeed);
        if (!seed || *seed < 0 || *seed > static_cast<int64_t>(std::numeric_limits<uint32_t>::max())) {
            return InvalidParams("'seed' has to be an integer from 0 to 4294967295");
        }
        return static_cast<uint32_t>(*seed);
    }

    std::expected<void, ControlError> ReadSeatsOption(const Json& object, SeatSetup& seats) {
        if (!Has(object, kKeySeats)) {
            return {};
        }
        const Optional<String> letters = GetJsonString(object, kKeySeats);
        const Optional<SeatSetup> read = letters ? ReadSeats(*letters) : std::nullopt;
        if (!read) {
            return InvalidParams("'seats' has to be four letters, P for a person and C for a computer, such as \"PCCC\"");
        }
        seats = *read;
        return {};
    }

    std::expected<void, ControlError> ReadLevelOption(const Json& object, ComputerLevel& level) {
        if (!Has(object, kKeyLevel)) {
            return {};
        }
        const Optional<int64_t> number = GetJsonInt(object, kKeyLevel);
        const Optional<ComputerLevel> read = number ? LevelOf(*number) : std::nullopt;
        if (!read) {
            return InvalidParams(Format("'level' has to be {}", LevelRangeText().c_str()));
        }
        level = *read;
        return {};
    }

    std::expected<void, ControlError> ReadLevelOptions(const Json& object, SeatLevels& levels) {
        if (const Json* member = FindJsonMember(object, kKeyLevels)) {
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

    std::expected<void, ControlError> ReadHandsOption(const Json& object, StringView key, StringView path, int& hands) {
        if (!Has(object, key)) {
            return {};
        }
        const Optional<int64_t> number = GetJsonInt(object, key);
        if (!number || (*number != kShortMatchHands && *number != kFullMatchHands)) {
            return InvalidParams(Format("'{}' has to be {} or {}", path, kShortMatchHands, kFullMatchHands));
        }
        hands = static_cast<int>(*number);
        return {};
    }

    std::expected<void, ControlError> ReadFlowersOption(const Json& object, StringView key, StringView path, bool& flowers) {
        if (!Has(object, key)) {
            return {};
        }
        const Optional<bool> flag = GetJsonBool(object, key);
        if (!flag) {
            return InvalidParams(Format("'{}' has to be true or false", path));
        }
        flowers = *flag;
        return {};
    }

}  // namespace BECore::Mahjong
