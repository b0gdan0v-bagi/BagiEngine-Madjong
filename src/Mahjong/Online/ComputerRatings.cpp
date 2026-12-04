#include "ComputerRatings.h"

#include <Mahjong/Online/OnlineWire.h>

namespace BECore::Mahjong {

    namespace {

        /// The levels the rows below hold, from the weakest on
        constexpr int kRatedLevels = 8;
        static_assert(kRatedLevels == kLevelCount, "a new level has to be measured: docs/online-rating.md, \"Computers\"");
        constexpr size_t kLengths = 2;
        constexpr int kAnchor = kAnchorComputerRating;

        /// By preset code (`kRulesByCode`), then length (short, full), then level. The rows the measurement prints, pasted whole
        constexpr int kRatings[][kLengths][kRatedLevels] = {
            // classic
            {{1199, 1323, 1408, 1457, kAnchor, 1511, 1515, 1520}, {1092, 1267, 1368, 1445, kAnchor, 1517, 1527, 1541}},
            // classic-flowers
            {{1283, 1374, 1428, 1472, kAnchor, 1524, 1524, 1526}, {1214, 1328, 1407, 1462, kAnchor, 1531, 1539, 1542}},
            // hong-kong
            {{1465, 1466, 1482, 1490, kAnchor, 1661, 1672, 1672}, {1451, 1455, 1475, 1488, kAnchor, 1749, 1760, 1760}},
            // no-one-suit
            {{1197, 1322, 1408, 1457, kAnchor, 1500, 1510, 1510}, {1087, 1264, 1368, 1445, kAnchor, 1500, 1523, 1523}},
            // no-east-factor
            {{1189, 1322, 1405, 1456, kAnchor, 1506, 1513, 1521}, {1075, 1258, 1365, 1443, kAnchor, 1519, 1525, 1540}},
            // no-calling
            {{1383, 1414, 1445, 1467, kAnchor, 1511, 1513, 1524}, {1341, 1377, 1422, 1461, kAnchor, 1516, 1523, 1543}},
        };
        static_assert(std::size(kRatings) == std::size(kRulesByCode), "a new preset has to be measured: docs/online-rating.md, \"Computers\"");

    }  // namespace

    Optional<int> ComputerRatingOf(ComputerLevel level, int rulesCode, int hands) noexcept {
        const int number = LevelNumber(level);
        if (number < kMinLevel || number > kMaxLevel || rulesCode < 0 || static_cast<size_t>(rulesCode) >= std::size(kRatings)) {
            return std::nullopt;
        }
        if (hands != kShortMatchHands && hands != kFullMatchHands) {
            return std::nullopt;
        }
        const size_t length = hands == kShortMatchHands ? 0 : 1;
        return kRatings[rulesCode][length][number - kMinLevel];
    }

}  // namespace BECore::Mahjong
