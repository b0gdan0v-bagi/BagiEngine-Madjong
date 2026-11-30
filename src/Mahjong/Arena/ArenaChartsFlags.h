#pragma once

#include <BECore/Reflection/ReflectionMarkers.h>
#include <Mahjong/Arena/ArenaChartsCli.h>

namespace BECore::Mahjong::Arena {

    /**
     * @brief The options of `BagiMahjongCharts` as typed, read by `Tools::ReadFlags`: a field is the flag of its name.
     *
     * The order of the fields is that of `ChartsUsage` and picks the error that is shown. A range here only refuses what no run can take;
     * the upper bounds of the seeds and the worlds are `ValidateChartsConfig`'s.
     */
    struct ArenaChartsFlags {
        BE_CLASS(ArenaChartsFlags)

        BE_REFLECT_FIELD String _kind{ChartKindName(ChartKind::Claims)};
        /// Given with an empty value too: it is refused, not the classic.
        BE_REFLECT_FIELD Optional<String> _rules;
        BE_REFLECT_FIELD uint32_t _first = kDefaultFirstSeed;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(1, 2147483647)) int _seeds = kDefaultChartSeeds;
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(1, 2147483647)) int _worlds = kDefaultChartWorlds;
        /// The literals are 0 and `kMaxJobs` (an attribute takes numbers only).
        BE_REFLECT_FIELD BE_FIELD_ATTRS(range(0, 256)) int _jobs = kDefaultJobs;
        BE_REFLECT_FIELD bool _markdown = false;
        BE_REFLECT_FIELD bool _help = false;
    };

}  // namespace BECore::Mahjong::Arena
