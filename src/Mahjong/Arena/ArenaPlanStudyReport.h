#pragma once

#include <Mahjong/Arena/ArenaPlanStudy.h>

namespace BECore::Mahjong::Arena {

    /**
     * @brief The text of the study of the whole-hand plans: the header (range, the numbered focus players, others, rules other than
     *        the classic, the classification point and the hands that did not reach it) and, for each player after the first, a
     *        block of its differences against the first one: the row of all hands, then every class of every table.
     *
     * A row says its hands and seeds, the first player's wins and points on them, and the two differences with their intervals, each
     * marked `significant` (the interval excludes 0) or `few` (`PlanStudyRow::IsFew`). A class without a hand is blank, never
     * `nan`. Fixed width, fixed precision, no locale: the same result gives the same bytes on every platform.
     */
    [[nodiscard]] String FormatPlanStudyReport(const PlanStudyResult& result);

}  // namespace BECore::Mahjong::Arena
