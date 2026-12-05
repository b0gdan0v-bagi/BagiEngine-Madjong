#include <Common/Printers.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/Rating.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/MeanInterval.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <cmath>
#include <cstdio>
#include <gtest/gtest.h>

/// The ratings the computer players have as opponents in a rated room (`Online/ComputerRatings`), measured on whole matches:
/// `docs/online-rating.md`, "Computers". The measurements are disabled and run by hand in a Release build,
/// `MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter=<suite>.<case>`: the whole table plays hundreds of thousands of
/// matches, classic level 8 alone a few thousand.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint32_t kFirstSeed = 7000000;
        /// A cell plays this many seeds, and as many again until its interval is narrow enough or it has `kMaxSeeds`
        constexpr int kSeedStep = 1000;
        constexpr int kMaxSeeds = 32000;
        /// The widest half of a cell's 95 percent interval that is accepted, in rating points
        constexpr double kWantedHalfRating = 20.0;

        /// Every level but the anchor, in the order of the scale
        constexpr ComputerLevel kMeasuredLevels[] = {{1}, {2}, {3}, {4}, {6}, {7}, {8}};
        constexpr int kLengths[] = {kShortMatchHands, kFullMatchHands};
        /// The threads of the measurement of level 8 alone, which leaves the other cores of a shared machine free
        constexpr int kLevelEightJobs = 12;

        constexpr int kPairsOfSeat = kSeatCount - 1;

        /// The pairs `seat` has taken of its three by final points, an equal pair counting half
        double PairsWon(const SeatScores& scores, Seat seat) {
            double won = 0.0;
            for (Seat other = 0; other < kSeatCount; ++other) {
                if (other == seat) {
                    continue;
                }
                if (scores[seat] == scores[other]) {
                    won += 0.5;
                } else if (scores[seat] > scores[other]) {
                    won += 1.0;
                }
            }
            return won;
        }

        /// The settings a room of this preset and length starts its match with
        MahjongSettings RoomSettings(const RulePreset& preset, int hands) {
            MahjongSettings settings;
            ApplyPreset(settings, preset);
            settings.handsPerMatch = hands;
            return settings;
        }

        /// A whole match of four computers, the table seeded as the match is
        String PlayRatedMatch(const MahjongSettings& settings, uint32_t seed, const SeatLevels& levels, SeatScores& scores) {
            Match match;
            if (const MatchStatus started = match.Start(settings, seed); !started) {
                return Format("seed {}: the match did not start", seed);
            }
            ComputerTable table(seed, levels);
            if (const HandStatus played = table.PlayMatch(match); !played) {
                return Format("seed {}: a computer's action was refused", seed);
            }
            scores = match.Scores();
            return {};
        }

        /// The pair share of `level` over the four matches of a seed, in which it sits once on each seat against three of the anchor
        String PlaySeedShare(const MahjongSettings& settings, ComputerLevel level, uint32_t seed, double& share) {
            double won = 0.0;
            for (Seat focus = 0; focus < kSeatCount; ++focus) {
                SeatLevels levels = UniformLevels(kAnchorComputerLevel);
                levels[focus] = level;
                SeatScores scores{};
                if (String error = PlayRatedMatch(settings, seed, levels, scores); !error.empty()) {
                    return error;
                }
                won += PairsWon(scores, focus);
            }
            share = won / (kSeatCount * kPairsOfSeat);
            return {};
        }

        struct Cell {
            Tools::MeanInterval share;
            double rating = 0.0;
            double low = 0.0;
            double high = 0.0;
        };

        String MeasureCell(const MahjongSettings& settings, ComputerLevel level, int jobs, Cell& cell) {
            Vector<double> shares;
            for (;;) {
                const size_t from = shares.size();
                shares.resize(from + kSeedStep);
                String error = Tools::PlaySeeds(kSeedStep, jobs, [&] {
                    return [&](int index) {
                        const size_t slot = from + static_cast<size_t>(index);
                        return PlaySeedShare(settings, level, kFirstSeed + static_cast<uint32_t>(slot), shares[slot]);
                    };
                });
                if (!error.empty()) {
                    return error;
                }
                cell.share = Tools::MeanCi(shares);
                cell.rating = RatingOfPairShare(cell.share.mean, kAnchorComputerRating);
                cell.low = RatingOfPairShare(cell.share.mean - cell.share.half, kAnchorComputerRating);
                cell.high = RatingOfPairShare(cell.share.mean + cell.share.half, kAnchorComputerRating);
                if (std::max(cell.rating - cell.low, cell.high - cell.rating) <= kWantedHalfRating || shares.size() >= kMaxSeeds) {
                    return {};
                }
            }
        }

        void PrintTableHead() {
            PrintLine("\n| rules | hands | level | seeds | pair share | +- | rating | 95% interval |");
            PrintLine("|-------|-------|-------|-------|------------|----|--------|--------------|");
        }

        /// A row of that table, printed at once: a run is long
        void PrintCellRow(StringView rules, int hands, ComputerLevel level, const Cell& cell) {
            PrintLine("| {} | {} | {} | {} | {:.4f} | {:.4f} | {:.0f} | {:.0f} .. {:.0f} |", rules, hands, level.number, cell.share.n, cell.share.mean, cell.share.half, cell.rating, cell.low,
                      cell.high);
            std::fflush(stdout);
        }

        /// The cells by preset code, length and measured level
        using Cells = Array<Array<Array<Cell, std::size(kMeasuredLevels)>, std::size(kLengths)>, std::size(kRulesByCode)>;

        /// The rows of the table of `Online/ComputerRatings.cpp`, to be pasted there
        void PrintSourceRows(const Cells& cells) {
            PrintLine("\nrows of Online/ComputerRatings.cpp:");
            for (size_t code = 0; code < cells.size(); ++code) {
                PrintLine("            // {}", kRulesByCode[code]);
                String row = "            {";
                for (size_t length = 0; length < std::size(kLengths); ++length) {
                    row += length == 0 ? "{" : ", {";
                    size_t measured = 0;
                    for (int level = kMinLevel; level <= kMeasuredLevels[std::size(kMeasuredLevels) - 1].number; ++level) {
                        row += level == kMinLevel ? "" : ", ";
                        if (level == kAnchorComputerLevel.number) {
                            row += "kAnchor";
                        } else {
                            AppendFormat(row, "{}", std::lround(cells[code][length][measured++].rating));
                        }
                    }
                    row += "}";
                }
                row += "},";
                PrintLine("{}", row);
            }
        }

        /// How far each preset lies from the mean of all presets, per length and level
        void PrintSpread(const Cells& cells) {
            PrintLine("\n| hands | level | mean of the presets | lowest | highest |");
            PrintLine("|-------|-------|---------------------|--------|---------|");
            for (size_t length = 0; length < std::size(kLengths); ++length) {
                for (size_t measured = 0; measured < std::size(kMeasuredLevels); ++measured) {
                    double sum = 0.0;
                    size_t lowest = 0;
                    size_t highest = 0;
                    for (size_t code = 0; code < cells.size(); ++code) {
                        sum += cells[code][length][measured].rating;
                        if (cells[code][length][measured].rating < cells[lowest][length][measured].rating) {
                            lowest = code;
                        }
                        if (cells[code][length][measured].rating > cells[highest][length][measured].rating) {
                            highest = code;
                        }
                    }
                    const double mean = sum / static_cast<double>(cells.size());
                    PrintLine("| {} | {} | {:.0f} | {:+.0f} ({}) | {:+.0f} ({}) |", kLengths[length], kMeasuredLevels[measured].number, mean, cells[lowest][length][measured].rating - mean,
                              kRulesByCode[lowest], cells[highest][length][measured].rating - mean, kRulesByCode[highest]);
                }
            }
        }

    }  // namespace

    TEST(ArenaMatchRatingsTest, ThePairsOfAWholeMatchAreSharedOutAmongTheSeats) {
        const RulePreset* preset = FindRulePreset(kClassicRulesName);
        ASSERT_NE(preset, nullptr);
        SeatScores scores{};
        const String error = PlayRatedMatch(RoomSettings(*preset, kShortMatchHands), kFirstSeed, {ComputerLevel::Easy, kAnchorComputerLevel, kAnchorComputerLevel, kAnchorComputerLevel}, scores);
        ASSERT_TRUE(error.empty()) << error;

        double won = 0.0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            won += PairsWon(scores, seat);
        }
        // One for each of the six pairs of four seats
        EXPECT_EQ(won, 6.0);
    }

    TEST(ArenaMatchRatingsTest, DISABLED_TheRatingOfEveryLevelAgainstNormalUnderEveryPresetAndLength) {
        Cells cells;
        PrintLine("seeds from {}, four matches a seed, anchor level {} at {}", kFirstSeed, kAnchorComputerLevel.number, kAnchorComputerRating);
        PrintTableHead();
        for (size_t code = 0; code < std::size(kRulesByCode); ++code) {
            const RulePreset* preset = FindRulePreset(kRulesByCode[code]);
            ASSERT_NE(preset, nullptr) << ToStd(kRulesByCode[code]);
            for (size_t length = 0; length < std::size(kLengths); ++length) {
                for (size_t measured = 0; measured < std::size(kMeasuredLevels); ++measured) {
                    Cell& cell = cells[code][length][measured];
                    const String error = MeasureCell(RoomSettings(*preset, kLengths[length]), kMeasuredLevels[measured], Tools::ResolveJobs(0), cell);
                    ASSERT_TRUE(error.empty()) << error;
                    PrintCellRow(kRulesByCode[code], kLengths[length], kMeasuredLevels[measured], cell);
                }
            }
        }
        PrintSpread(cells);
        PrintSourceRows(cells);
    }

    TEST(ArenaMatchRatingsTest, DISABLED_TheRatingOfLevelEightAgainstNormalUnderTheClassicRules) {
        const RulePreset* preset = FindRulePreset(kClassicRulesName);
        ASSERT_NE(preset, nullptr);
        PrintLine("seeds from {}, four matches a seed, anchor level {} at {}", kFirstSeed, kAnchorComputerLevel.number, kAnchorComputerRating);
        PrintTableHead();
        for (const int hands : kLengths) {
            Cell cell;
            const String error = MeasureCell(RoomSettings(*preset, hands), ComputerLevel{kMaxLevel}, kLevelEightJobs, cell);
            ASSERT_TRUE(error.empty()) << error;
            PrintCellRow(kClassicRulesName, hands, ComputerLevel{kMaxLevel}, cell);
        }
    }

}  // namespace BECore::Mahjong::Tests
