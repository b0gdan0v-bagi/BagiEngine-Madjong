#include "CliNumbers.h"

#include <Mahjong/ToolsCommon/WorldThreads.h>

namespace BECore::Mahjong::Tools {

    int ResolveJobs(int jobs) {
        if (jobs != 0) {
            return jobs;
        }
        return std::clamp(static_cast<int>(Thread::HardwareConcurrency()), 1, kMaxJobs);
    }

    std::expected<int, String> ParseJobs(StringView option, StringView value) {
        const std::expected<int, String> jobs = ParseRanged<int>(option, value, 0, kMaxJobs);
        if (!jobs.has_value()) {
            return jobs;
        }
        return ResolveJobs(*jobs);
    }

}  // namespace BECore::Mahjong::Tools
