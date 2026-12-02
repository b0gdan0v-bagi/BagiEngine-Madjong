#pragma once

#include <Mahjong/Arena/ArenaPlanFailuresTables.h>

namespace BECore::Mahjong::Arena {

    /**
     * @brief The text of the plan failures: the header (range, the focus player and its comparator, others, rules other than the
     *        classic, the definitions of a plan hand and of the five ends, the threshold), then the four parts of
     *        `docs/bot-search.md`, "Where the plan hands end": how the plan hands end, the state when the plan turns on, the
     *        course, the ceilings.
     *
     * Every difference is points a hand (or percent), the plan run minus its comparator on the same wall, with the interval clustered
     * by seed; a cell marked `few` is never `significant`. A cell without a hand is blank, never `nan`. Fixed width, fixed precision,
     * no locale: the same result gives the same bytes on every platform.
     */
    [[nodiscard]] String FormatPlanFailuresReport(const PlanFailuresResult& result);

}  // namespace BECore::Mahjong::Arena
