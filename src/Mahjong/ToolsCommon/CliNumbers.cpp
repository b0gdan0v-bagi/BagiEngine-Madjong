#include "CliNumbers.h"

#include <Mahjong/ToolsCommon/WorldThreads.h>

namespace BECore::Mahjong::Tools {

    int ResolveJobs(int jobs) {
        if (jobs != 0) {
            return jobs;
        }
        return std::clamp(static_cast<int>(Thread::HardwareConcurrency()), 1, kMaxJobs);
    }

}  // namespace BECore::Mahjong::Tools
