#include "CliNumbers.h"

#include <Mahjong/ToolsCommon/WorldThreads.h>

namespace BECore::Mahjong::Tools {

    std::expected<int, String> ParseJobs(StringView option, StringView value) {
        const std::expected<int, String> jobs = ParseRanged<int>(option, value, 0, kMaxJobs);
        if (!jobs.has_value() || *jobs != 0) {
            return jobs;
        }
        return std::clamp(static_cast<int>(Thread::HardwareConcurrency()), 1, kMaxJobs);
    }

}  // namespace BECore::Mahjong::Tools
