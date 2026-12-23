#include <Common/Printers.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Online/ComputerRatings.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/ToolsCommon/MeanInterval.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <cmath>
#include <cstdio>
#include <gtest/gtest.h>
#include <tests/ArenaRatedMatchSupport.h>

/// The rating by points (`Online/PointRating`) measured on whole matches of computers: docs/rating-by-points.md holds what was fixed
/// before each run, the command and the numbers. The computers sit at the rating the room gives them (`ComputerRatingOf`) and the unit
/// of a preset is read from its level 1 (`UnitOfLevelOne`). The measurements are disabled and run by hand in a Release build,
/// `MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter=ArenaPointRatingTest.DISABLED_*`; the same seeds give the same
/// numbers on any number of threads.
namespace BECore::Mahjong::Tests {

    namespace {

        /// The seeds of the matches the numbers of the levels are read from, and of those the accounts are simulated from: two samples,
        /// so that a rating is never compared with the matches that made it
        constexpr uint32_t kNumberFirstSeed = 13000000;
        constexpr int kNumberSeeds = 2000;
        constexpr uint32_t kPoolFirstSeed = 14000000;
        constexpr int kPoolSeeds = 1000;
        /// All the threads of the measuring PC (the owner allowed the whole CPU for the second run); the numbers do not depend on it
        constexpr int kJobs = 24;

        constexpr int kHistories = 2000;
        constexpr int kHistoryMatches = 320;
        /// History `h` draws its matches by `MahjongRng(kFirstHistorySeed + h)`, whatever the table and the tuning
        constexpr uint32_t kFirstHistorySeed = 1;

        constexpr int kCheckpoints[] = {5, 10, 20, 40, 80, 160, 320};
        /// The two windows of a history: the first matches of an account, and the settled ones from `kSettledFrom` on
        constexpr int kFirstWindow = 20;
        constexpr int kSettledFrom = 161;
        constexpr int kSettledWindow = kHistoryMatches - kSettledFrom + 1;
        constexpr double kNear = 100.0;
        constexpr double kClose = 50.0;
        constexpr int kEarly = 40;
        constexpr int kLate = 160;
        constexpr double kMedian = 0.5;
        constexpr double kHigh = 0.95;

        /// The miss of a mixed table is read as a percent only of a difference of numbers of at least one level
        constexpr double kLeastDifference = kRatingPerLevel;
        /// The miss, in percent of that difference, that is named a defect of the formula
        constexpr double kDefectPercent = 20.0;
        /// A settled difference of four accounts is read as a percent only of an expected one of at least half a level
        constexpr double kLeastApart = kRatingPerLevel / 2.0;
        /// The farming figure that "stays above a level" means: a level is `kRatingPerLevel`
        constexpr double kFarmingLimit = kRatingPerLevel;
        /// The slope of the mean step at a fixed point is taken this far to either side
        constexpr int kSlopeSpan = 50;

        constexpr int kBothLengths[] = {kShortMatchHands, kFullMatchHands};
        constexpr int kFullLength[] = {kFullMatchHands};
        constexpr int kClassicCode = 0;
        /// The seeds of the check that a table of equal levels shares out nothing, in the case of the units
        constexpr int kEqualTableSeeds = 50;
        constexpr ComputerLevel kTop = kPointAnchorLevel;
        /// The slot the numbers and a single account are read from
        constexpr size_t kOwn = 0;
        constexpr int kPairsOfSeat = kSeatCount - 1;
        constexpr double kPercentOfOne = 100.0;

        /// The owner's pair with no limit on far computers: what the second run of the pair was measured with, whatever the default of
        /// the room has become since
        PointRatingTuning Pair() {
            PointRatingTuning tuning;
            tuning.farOpponentGap = 0.0;
            return tuning;
        }

        /// The pair with computers `gap` or more below an account left out of its pairs
        PointRatingTuning Limited(double gap) {
            PointRatingTuning tuning = Pair();
            tuning.farOpponentGap = gap;
            return tuning;
        }

        /// Who plays at a measured table, by slot. The slots are played rotated over the four seats, so each sits once on each
        struct Lineup {
            SeatLevels slots;
            /// Slot 0 plays level 8 by its knobs, the shipped network off (`8:classicNet=0`); the three others share a level
            bool knobs = false;
        };

        /// The one who is measured: a level of today, or level 8 by its knobs
        struct Subject {
            ComputerLevel level;
            bool knobs = false;
        };

        Lineup Against(const Subject& own, ComputerLevel others) {
            return {{own.level, others, others, others}, own.knobs};
        }

        String SubjectName(const Subject& subject) {
            return subject.knobs ? Format("{}:classicNet=0", subject.level.number) : Format("{}", subject.level.number);
        }

        String OpponentsName(const Lineup& lineup) {
            return Format("{},{},{}", lineup.slots[1].number, lineup.slots[2].number, lineup.slots[3].number);
        }

        /// Both lengths under the classic rules; under the other presets only the full match (8 hands is left out of the second run)
        Span<const int> LengthsOf(int code) {
            return code == kClassicCode ? Span<const int>(kBothLengths) : Span<const int>(kFullLength);
        }

        /// The points a hand against three level-8 computers that are worth one level, read from the margin of level 1 (`kMinLevel`)
        /// that stands for the whole span of the scale: `number(1) = 2000 - 100 * (8 - 1)`
        double UnitOfLevelOne(double marginOfLevelOne) {
            return -marginOfLevelOne / static_cast<double>(kPointAnchorLevel.number - kMinLevel);
        }

        /// The levels 1..8, and under the classic rules level 8 without the network beside them
        Vector<Subject> SubjectsOf(int code) {
            Vector<Subject> subjects;
            for (const ComputerLevel level : kAllLevels) {
                subjects.push_back({level, false});
            }
            if (code == kClassicCode) {
                subjects.push_back({kTop, true});
            }
            return subjects;
        }

        /// One match as the slots came out of it
        struct Sample {
            SeatScores points{};
            Array<int, kSeatCount> wins{};
            /// Hands dealt, the replayed drawn ones too
            int dealt = 0;
            int drawn = 0;
        };

        /// `kSeatCount` matches a seed, the seeds in order
        using Samples = Vector<Sample>;

        /// The four matches of one seed, slot 0 on each seat in turn, into `samples[0 .. 3]`
        String PlayRotations(const MahjongSettings& settings, const Lineup& lineup, uint32_t seed, Sample* samples) {
            for (Seat first = 0; first < kSeatCount; ++first) {
                SeatLevels levels = lineup.slots;
                for (int slot = 0; slot < kSeatCount; ++slot) {
                    levels[(first + slot) % kSeatCount] = lineup.slots[slot];
                }
                LevelProfile byKnobs = ProfileOf(lineup.slots[kOwn]);
                byKnobs.classicNet = false;
                ComputerTable table = lineup.knobs ? ComputerTable(seed, ProfileOf(lineup.slots[1]), first, byKnobs) : ComputerTable(seed, levels);
                Match match;
                if (String error = PlayRatedMatch(settings, seed, table, match); !error.empty()) {
                    return error;
                }
                Sample& sample = samples[first];
                for (int slot = 0; slot < kSeatCount; ++slot) {
                    sample.points[slot] = match.Scores()[(first + slot) % kSeatCount];
                }
                for (const HandSettlement& hand : match.History()) {
                    ++sample.dealt;
                    if (hand.kind == ResultKind::Drawn) {
                        ++sample.drawn;
                    } else if (IsSeat(hand.winner)) {
                        ++sample.wins[Offset(first, hand.winner)];
                    }
                }
            }
            return {};
        }

        String PlaySamples(const MahjongSettings& settings, const Lineup& lineup, uint32_t firstSeed, int seeds, Samples& samples) {
            samples.assign(static_cast<size_t>(seeds) * kSeatCount, Sample{});
            return Tools::PlaySeeds(seeds, kJobs, [&] {
                return [&](int index) { return PlayRotations(settings, lineup, firstSeed + static_cast<uint32_t>(index), samples.data() + static_cast<size_t>(index) * kSeatCount); };
            });
        }

        /// What `slot` stands above the mean of its table, in points a hand of the `hands` of the match
        double MarginOf(const Sample& sample, size_t slot, int hands) {
            int64_t total = 0;
            for (const int points : sample.points) {
                total += points;
            }
            return static_cast<double>(int64_t{kSeatCount} * sample.points[slot] - total) / (kSeatCount * hands);
        }

        /// The mean of `value` over the matches, the seed being the unit of the interval
        template <typename TValue>
        Tools::MeanInterval OverSeeds(const Samples& samples, const TValue& value) {
            Vector<double> seeds;
            seeds.reserve(samples.size() / kSeatCount);
            for (size_t first = 0; first + kSeatCount <= samples.size(); first += kSeatCount) {
                double sum = 0.0;
                for (size_t match = first; match < first + kSeatCount; ++match) {
                    sum += value(samples[match]);
                }
                seeds.push_back(sum / kSeatCount);
            }
            return Tools::MeanCi(seeds);
        }

        Tools::MeanInterval MarginOverSeeds(const Samples& samples, size_t slot, int hands) {
            return OverSeeds(samples, [&](const Sample& sample) { return MarginOf(sample, slot, hands); });
        }

        RatingSeat AccountChair() {
            return {true, true, kStartRating, 0, {}};
        }

        RatingSeat ComputerChair(double number) {
            return {true, false, static_cast<int>(std::lround(number)), 0, {}};
        }

        /// The seats of one match: who sits in each slot, with the points the slot took
        RatingSeats Seated(RatingSeats chairs, const Sample& sample) {
            for (size_t slot = 0; slot < chairs.size(); ++slot) {
                chairs[slot].standing.points = sample.points[slot];
            }
            return chairs;
        }

        /// The unrounded step of a settled account in slot 0 rated `rating`, the mean over the matches of the pool
        Tools::MeanInterval StepAt(const Samples& pool, RatingSeats chairs, int rating, const PointRatingMatch& match, const PointRatingTuning& tuning) {
            chairs[kOwn].rating = rating;
            chairs[kOwn].matchHalves = tuning.newAccountMatches * kHalvesPerFullMatch;
            return OverSeeds(pool, [&](const Sample& sample) { return RateMatchByPoints(Seated(chairs, sample), match, tuning)[kOwn].step; });
        }

        struct FixedPoint {
            double rating = 0.0;
            /// The half of its 95 percent interval from the sampling of the pool
            double half = 0.0;
        };

        /// The rating at which the account of slot 0 would on average stay where it is on the matches of the pool: where the mean step,
        /// which only falls as the rating rises, passes 0, taken as a straight line between the two whole ratings around that place
        FixedPoint FixedPointOf(const Samples& pool, const RatingSeats& chairs, const PointRatingMatch& match, const PointRatingTuning& tuning) {
            int below = kMinRating;
            int above = kMaxRating;
            while (above - below > 1) {
                const int middle = (below + above) / 2;
                if (StepAt(pool, chairs, middle, match, tuning).mean > 0.0) {
                    below = middle;
                } else {
                    above = middle;
                }
            }
            const double high = StepAt(pool, chairs, below, match, tuning).mean;
            const double low = StepAt(pool, chairs, above, match, tuning).mean;
            FixedPoint point;
            point.rating = high > low ? below + high / (high - low) : above;
            const int nearest = static_cast<int>(std::lround(point.rating));
            const double slope = (StepAt(pool, chairs, nearest - kSlopeSpan, match, tuning).mean - StepAt(pool, chairs, nearest + kSlopeSpan, match, tuning).mean) / (2 * kSlopeSpan);
            point.half = slope > 0.0 ? StepAt(pool, chairs, nearest, match, tuning).half / slope : 0.0;
            return point;
        }

        /// What one history came to
        struct History {
            /// The rating of each slot after each match
            Vector<Array<int, kSeatCount>> ratings;
            /// The size of the change of slot 0 by each match
            Vector<int> changes;
            /// The pairs of slot 0 whose correction was at the cap, in the first matches and in the settled ones
            int cappedFirst = 0;
            int cappedSettled = 0;
        };

        /// `kHistoryMatches` matches drawn from the pool one after another, the accounts among `chairs` rated by each. `countedWhole`: a
        /// match counts as a full one towards the first `tuning.newAccountMatches` (the rule counts a short one as half)
        History PlayHistory(const Samples& pool, RatingSeats chairs, const PointRatingMatch& match, const PointRatingTuning& tuning, uint32_t seed, bool countedWhole = false) {
            MahjongRng rng(seed);
            History history;
            history.ratings.reserve(kHistoryMatches);
            history.changes.reserve(kHistoryMatches);
            for (int number = 1; number <= kHistoryMatches; ++number) {
                const RatingSeats seats = Seated(chairs, pool[rng.Below(static_cast<uint32_t>(pool.size()))]);
                int capped = 0;
                for (size_t other = 0; other < seats.size(); ++other) {
                    if (other != kOwn && std::abs(PairCorrection(seats[kOwn], seats[other], match, tuning)) >= tuning.maxCorrection) {
                        ++capped;
                    }
                }
                if (number <= kFirstWindow) {
                    history.cappedFirst += capped;
                } else if (number >= kSettledFrom) {
                    history.cappedSettled += capped;
                }
                const RatingChanges changes = RateMatchByPoints(seats, match, tuning);
                Array<int, kSeatCount> after{};
                for (size_t slot = 0; slot < chairs.size(); ++slot) {
                    if (changes[slot].rated) {
                        chairs[slot].rating = changes[slot].rating;
                        chairs[slot].matchHalves += countedWhole ? kHalvesPerFullMatch : MatchHalvesOf(match.hands);
                    }
                    after[slot] = chairs[slot].rating;
                }
                history.ratings.push_back(after);
                history.changes.push_back(std::abs(changes[kOwn].change));
            }
            return history;
        }

        Vector<History> PlayHistories(const Samples& pool, const RatingSeats& chairs, const PointRatingMatch& match, const PointRatingTuning& tuning, bool countedWhole = false) {
            Vector<History> histories(kHistories);
            const String error = Tools::PlaySeeds(kHistories, kJobs, [&] {
                return [&](int index) {
                    histories[static_cast<size_t>(index)] = PlayHistory(pool, chairs, match, tuning, kFirstHistorySeed + static_cast<uint32_t>(index), countedWhole);
                    return String();
                };
            });
            EXPECT_TRUE(error.empty()) << error;
            return histories;
        }

        /// The value below which `share` of `values` lie; sorts them
        int Quantile(Vector<int>& values, double share) {
            eastl::sort(values.begin(), values.end());
            return values[static_cast<size_t>(share * static_cast<double>(values.size() - 1))];
        }

        /// How a single account of slot 0 came to its number, over all histories
        struct Settling {
            Array<Tools::MeanInterval, std::size(kCheckpoints)> at;
            /// The mean rating over the settled matches less the number, and the standard deviation of those ratings
            double bias = 0.0;
            double sd = 0.0;
            /// The first match after which the mean rating is within `kNear` / `kClose` of the number; 0 for never
            int nearFrom = 0;
            int closeFrom = 0;
            /// The histories within `kNear` of the number after `kEarly` and `kLate` matches, percent
            double nearEarly = 0.0;
            double nearLate = 0.0;
            /// The pair corrections at the cap, percent
            double cappedFirst = 0.0;
            double cappedSettled = 0.0;
            /// The median and the high quantile of the size of a match's change
            int changeFirst = 0;
            int changeFirstHigh = 0;
            int changeSettled = 0;
            int changeSettledHigh = 0;
        };

        Settling SettlingOf(const Vector<History>& histories, double number) {
            Settling settling;
            Vector<double> now(histories.size());
            Vector<double> settled;
            Vector<int> first;
            Vector<int> late;
            settled.reserve(histories.size() * kSettledWindow);
            first.reserve(histories.size() * kFirstWindow);
            late.reserve(histories.size() * kSettledWindow);
            size_t checkpoint = 0;
            for (int match = 1; match <= kHistoryMatches; ++match) {
                int within = 0;
                for (size_t history = 0; history < histories.size(); ++history) {
                    const int rating = histories[history].ratings[match - 1][kOwn];
                    now[history] = rating;
                    within += std::abs(rating - number) <= kNear ? 1 : 0;
                    if (match <= kFirstWindow) {
                        first.push_back(histories[history].changes[match - 1]);
                    } else if (match >= kSettledFrom) {
                        settled.push_back(rating);
                        late.push_back(histories[history].changes[match - 1]);
                    }
                }
                const Tools::MeanInterval mean = Tools::MeanCi(now);
                if (settling.nearFrom == 0 && std::abs(mean.mean - number) <= kNear) {
                    settling.nearFrom = match;
                }
                if (settling.closeFrom == 0 && std::abs(mean.mean - number) <= kClose) {
                    settling.closeFrom = match;
                }
                if (checkpoint < std::size(kCheckpoints) && match == kCheckpoints[checkpoint]) {
                    settling.at[checkpoint++] = mean;
                }
                const double share = kPercentOfOne * within / static_cast<double>(histories.size());
                if (match == kEarly) {
                    settling.nearEarly = share;
                } else if (match == kLate) {
                    settling.nearLate = share;
                }
            }
            const Tools::MeanInterval all = Tools::MeanCi(settled);
            settling.bias = all.mean - number;
            settling.sd = all.sd;
            int cappedFirst = 0;
            int cappedSettled = 0;
            for (const History& history : histories) {
                cappedFirst += history.cappedFirst;
                cappedSettled += history.cappedSettled;
            }
            const double count = static_cast<double>(histories.size()) * kPairsOfSeat;
            settling.cappedFirst = kPercentOfOne * cappedFirst / (count * kFirstWindow);
            settling.cappedSettled = kPercentOfOne * cappedSettled / (count * kSettledWindow);
            settling.changeFirst = Quantile(first, kMedian);
            settling.changeFirstHigh = Quantile(first, kHigh);
            settling.changeSettled = Quantile(late, kMedian);
            settling.changeSettledHigh = Quantile(late, kHigh);
            return settling;
        }

        String MatchText(int match) {
            return match == 0 ? String("never") : Format("{}", match);
        }

        /// The codes of the presets a match is rated under, in the order of the codes: one with no unit is played in no room and measured
        /// nowhere
        Vector<int> RatedCodes() {
            Vector<int> codes;
            for (int code = 0; code < static_cast<int>(std::size(kRulesByCode)); ++code) {
                if (RatingUnitOf(code)) {
                    codes.push_back(code);
                }
            }
            return codes;
        }

        /// The matches of the measurement, each table played once a process whichever case asks for it first, and the numbers read from them
        class Lab {
        public:
            /// The matches the numbers are read from
            const Samples& Numbers(int code, int hands, const Lineup& lineup) {
                return Played(code, hands, lineup, kNumberFirstSeed, kNumberSeeds);
            }

            /// The matches the accounts are simulated from
            const Samples& Pool(int code, int hands, const Lineup& lineup) {
                return Played(code, hands, lineup, kPoolFirstSeed, kPoolSeeds);
            }

            /// The margin a hand of the subject against three of the top level
            Tools::MeanInterval Margin(int code, int hands, const Subject& subject) {
                return MarginOverSeeds(Numbers(code, hands, Against(subject, kTop)), kOwn, hands);
            }

            /// `PointRatingMatch::unit` of a preset, read from level 1 over a full match, the classic's too
            double Unit(int code) {
                const double unit = UnitOfLevelOne(Margin(code, kFullMatchHands, {ComputerLevel{kMinLevel}}).mean);
                EXPECT_GT(unit, 0.0) << "code " << code;
                return unit;
            }

            PointRatingMatch MatchOf(int code, int hands) {
                return {hands, Unit(code)};
            }

            /// The rating the margin of a computer stands for; the anchor's by definition
            double Number(int code, int hands, const Subject& subject) {
                if (subject.level == kTop && !subject.knobs) {
                    return kPointAnchorRating;
                }
                return kPointAnchorRating + kRatingPerLevel * Margin(code, hands, subject).mean / Unit(code);
            }

            double NumberHalf(int code, int hands, const Subject& subject) {
                if (subject.level == kTop && !subject.knobs) {
                    return 0.0;
                }
                return kRatingPerLevel * Margin(code, hands, subject).half / Unit(code);
            }

            /// One account in slot 0 against the computers of `lineup`, each rated what a room rates it (not its measured number)
            static RatingSeats AccountAgainst(const Lineup& lineup) {
                RatingSeats chairs = {AccountChair(), RatingSeat{}, RatingSeat{}, RatingSeat{}};
                for (size_t slot = 1; slot < chairs.size(); ++slot) {
                    chairs[slot] = ComputerChair(*ComputerRatingOf(lineup.slots[slot]));
                }
                return chairs;
            }

        private:
            const Samples& Played(int code, int hands, const Lineup& lineup, uint32_t firstSeed, int seeds) {
                const String key =
                    Format("{} {} {} {} {} {} {} {} {}", code, hands, lineup.slots[0].number, lineup.slots[1].number, lineup.slots[2].number, lineup.slots[3].number, lineup.knobs, firstSeed, seeds);
                if (const auto found = _played.find(key); found != _played.end()) {
                    return found->second;
                }
                Samples& samples = _played[key];
                const RulePreset* preset = FindRulePreset(kRulesByCode[code]);
                const String error = preset == nullptr ? String("no preset") : PlaySamples(RoomSettings(*preset, hands), lineup, firstSeed, seeds, samples);
                EXPECT_TRUE(error.empty()) << error;
                return samples;
            }

            Map<String, Samples> _played;
        };

        void PrintNumberHead() {
            PrintLine("\n| rules | hands | level | margin a hand | +- | a dealt hand | number | +- | hands won, % | hands dealt | drawn and replayed, % | sd of a match, levels |");
            PrintLine("|-------|-------|-------|---------------|----|--------------|--------|----|--------------|-------------|-----------------------|-------------------------|");
        }

        void PrintNumberRow(Lab& lab, int code, int hands, const Subject& subject) {
            const Samples& samples = lab.Numbers(code, hands, Against(subject, kTop));
            const Tools::MeanInterval margin = MarginOverSeeds(samples, kOwn, hands);
            Vector<double> margins;
            margins.reserve(samples.size());
            double taken = 0.0;
            int64_t dealt = 0;
            int64_t drawn = 0;
            int64_t won = 0;
            for (const Sample& sample : samples) {
                margins.push_back(MarginOf(sample, kOwn, hands));
                taken += margins.back() * hands;
                dealt += sample.dealt;
                drawn += sample.drawn;
                won += sample.wins[kOwn];
            }
            PrintLine("| {} | {} | {} | {:+.2f} | {:.2f} | {:+.2f} | {:.0f} | {:.0f} | {:.1f} | {:.2f} | {:.1f} | {:.2f} |", kRulesByCode[code], hands, SubjectName(subject), margin.mean, margin.half,
                      taken / static_cast<double>(dealt), lab.Number(code, hands, subject), lab.NumberHalf(code, hands, subject), Tools::PercentOf(won, dealt),
                      Tools::AverageOf(dealt, static_cast<int64_t>(samples.size())), Tools::PercentOf(drawn, dealt), Tools::MeanCi(margins).sd / lab.Unit(code));
            std::fflush(stdout);
        }

        /// What the numbers of the two lengths differ by under the classic rules: whether one table of computers could serve both
        void PrintLengths(Lab& lab) {
            PrintLine("\n| rules | level | margin a hand, 8 hands | 16 hands | number, 8 hands | 16 hands | 8 less 16 | +- |");
            PrintLine("|-------|-------|------------------------|----------|-----------------|----------|-----------|----|");
            for (const int code : {kClassicCode}) {
                for (const Subject& subject : SubjectsOf(code)) {
                    const double shortNumber = lab.Number(code, kShortMatchHands, subject);
                    const double fullNumber = lab.Number(code, kFullMatchHands, subject);
                    const double shortHalf = lab.NumberHalf(code, kShortMatchHands, subject);
                    const double fullHalf = lab.NumberHalf(code, kFullMatchHands, subject);
                    PrintLine("| {} | {} | {:+.2f} | {:+.2f} | {:.0f} | {:.0f} | {:+.0f} | {:.0f} |", kRulesByCode[code], SubjectName(subject), lab.Margin(code, kShortMatchHands, subject).mean,
                              lab.Margin(code, kFullMatchHands, subject).mean, shortNumber, fullNumber, shortNumber - fullNumber, std::sqrt(shortHalf * shortHalf + fullHalf * fullHalf));
                }
            }
            std::fflush(stdout);
        }

        /// `U` of every preset, and the lines that `RatingUnitOf` takes
        void PrintUnits(Lab& lab) {
            PrintLine("\n| rules | level 1, margin a hand, 16 hands | +- | U | U / classic |");
            PrintLine("|-------|----------------------------------|----|---|-------------|");
            const double classic = lab.Unit(kClassicCode);
            for (const int code : RatedCodes()) {
                const Tools::MeanInterval level = lab.Margin(code, kFullMatchHands, {ComputerLevel{kMinLevel}});
                PrintLine("| {} | {:+.2f} | {:.2f} | {:.3f} | {:.3f} |", kRulesByCode[code], level.mean, level.half, lab.Unit(code), lab.Unit(code) / classic);
            }
            PrintLine("\nfor `kUnits` of ComputerRatings.cpp:");
            for (const int code : RatedCodes()) {
                PrintLine("    {:.2f},  // {}", lab.Unit(code), kRulesByCode[code]);
            }
            std::fflush(stdout);
        }

        /// A row of the convergence of one account, kept to be printed in two tables
        struct SettledRow {
            String head;
            double number = 0.0;
            FixedPoint fixed;
            Settling settling;
        };

        void PrintSettledRows(const Vector<SettledRow>& rows) {
            PrintLine(
                "\n| rules | hands | like | settled bias | settled sd | mean within 100 from match | within 50 from | histories within 100 at 40, % | at 160, % | pairs at the cap, matches 1..20, % | "
                "161..320, % | change, 1..20: median / 95% | 161..320 |");
            PrintLine(
                "|-------|-------|------|--------------|------------|----------------------------|----------------|-------------------------------|-----------|------------------------------------|-"
                "------------|-----------------------------|----------|");
            for (const SettledRow& row : rows) {
                const Settling& s = row.settling;
                PrintLine("{} {:+.0f} | {:.0f} | {} | {} | {:.0f} | {:.0f} | {:.1f} | {:.1f} | {} / {} | {} / {} |", row.head, s.bias, s.sd, MatchText(s.nearFrom), MatchText(s.closeFrom), s.nearEarly,
                          s.nearLate, s.cappedFirst, s.cappedSettled, s.changeFirst, s.changeFirstHigh, s.changeSettled, s.changeSettledHigh);
            }
            std::fflush(stdout);
        }

        void MeasureConvergence(Lab& lab) {
            PrintLine("\n| rules | hands | like | number | fixed point | +- | mean (sd) after 5 | 10 | 20 | 40 | 80 | 160 | 320 |");
            PrintLine("|-------|-------|------|--------|-------------|----|-------------------|----|----|----|----|-----|-----|");
            Vector<SettledRow> rows;
            for (const int code : RatedCodes()) {
                for (const int hands : LengthsOf(code)) {
                    for (const Subject& subject : SubjectsOf(code)) {
                        const Lineup lineup = Against(subject, kTop);
                        const Samples& pool = lab.Pool(code, hands, lineup);
                        const RatingSeats chairs = Lab::AccountAgainst(lineup);
                        const PointRatingMatch match = lab.MatchOf(code, hands);
                        SettledRow row;
                        row.head = Format("| {} | {} | {} |", kRulesByCode[code], hands, SubjectName(subject));
                        row.number = lab.Number(code, hands, subject);
                        row.fixed = FixedPointOf(pool, chairs, match, Pair());
                        row.settling = SettlingOf(PlayHistories(pool, chairs, match, Pair()), row.number);
                        String text = Format("{} {:.0f} | {:.0f} | {:.0f} |", row.head, row.number, row.fixed.rating, row.fixed.half);
                        for (const Tools::MeanInterval& at : row.settling.at) {
                            AppendFormat(text, " {:.0f} ({:.0f}) |", at.mean, at.sd);
                        }
                        PrintLine("{}", text);
                        std::fflush(stdout);
                        rows.push_back(eastl::move(row));
                    }
                }
            }
            PrintSettledRows(rows);
        }

        /// How far from its number an account comes to rest at one table of computers
        struct Miss {
            int code = 0;
            int hands = 0;
            Subject subject;
            Lineup lineup;
            double number = 0.0;
            double opponents = 0.0;
            double fixed = 0.0;
            double miss = 0.0;
            double half = 0.0;
            /// The miss as a percent of the difference of the numbers; none where they differ by under a level
            Optional<double> percent;
        };

        Miss MissAt(Lab& lab, int code, int hands, const Subject& subject, const Lineup& lineup, const PointRatingTuning& tuning = Pair()) {
            Miss result{code, hands, subject, lineup};
            const FixedPoint fixed = FixedPointOf(lab.Pool(code, hands, lineup), Lab::AccountAgainst(lineup), lab.MatchOf(code, hands), tuning);
            double opponentsHalf = 0.0;
            bool itself = true;
            for (size_t slot = 1; slot < lineup.slots.size(); ++slot) {
                result.opponents += lab.Number(code, hands, {lineup.slots[slot]}) / kPairsOfSeat;
                opponentsHalf += lab.NumberHalf(code, hands, {lineup.slots[slot]}) / kPairsOfSeat;
                itself = itself && lineup.slots[slot] == subject.level && !subject.knobs;
            }
            result.number = lab.Number(code, hands, subject);
            result.fixed = fixed.rating;
            result.miss = fixed.rating - result.number;
            // At a table of its own level the error of the number moves both sides alike
            const double numberHalf = lab.NumberHalf(code, hands, subject);
            result.half = itself ? fixed.half : std::sqrt(fixed.half * fixed.half + numberHalf * numberHalf + opponentsHalf * opponentsHalf);
            if (const double difference = result.number - result.opponents; std::abs(difference) >= kLeastDifference) {
                result.percent = kPercentOfOne * result.miss / difference;
            }
            return result;
        }

        String PercentText(const Optional<double>& percent) {
            return percent ? Format("{:+.0f}%", *percent) : String("-");
        }

        void PrintMissHead() {
            PrintLine("\n| rules | hands | like | computers | number | their mean number | fixed point | miss | +- | of the difference |");
            PrintLine("|-------|-------|------|-----------|--------|-------------------|-------------|------|----|-------------------|");
        }

        void PrintMissRow(const Miss& miss) {
            PrintLine("| {} | {} | {} | {} | {:.0f} | {:.0f} | {:.0f} | {:+.0f} | {:.0f} | {} |", kRulesByCode[miss.code], miss.hands, SubjectName(miss.subject), OpponentsName(miss.lineup),
                      miss.number, miss.opponents, miss.fixed, miss.miss, miss.half, PercentText(miss.percent));
            std::fflush(stdout);
        }

        /// The classic grid of one length: every level as the account, against three computers of every level
        void MeasureGrid(Lab& lab, int hands, const PointRatingTuning& tuning, bool print, Vector<Miss>& misses) {
            if (print) {
                PrintLine("\nclassic, {} hands: the fixed point less the account's number, +- (of the difference of the two numbers)", hands);
                String head = "| like \\ three computers of |";
                String rule = "|----|";
                for (const ComputerLevel others : kAllLevels) {
                    AppendFormat(head, " {} |", others.number);
                    rule += "----|";
                }
                PrintLine("{}", head);
                PrintLine("{}", rule);
            }
            for (const ComputerLevel own : kAllLevels) {
                String row = Format("| {} |", own.number);
                for (const ComputerLevel others : kAllLevels) {
                    const Miss miss = MissAt(lab, kClassicCode, hands, {own}, Against({own}, others), tuning);
                    AppendFormat(row, " {:+.0f} +-{:.0f} ({}) |", miss.miss, miss.half, PercentText(miss.percent));
                    misses.push_back(miss);
                }
                if (print) {
                    PrintLine("{}", row);
                    std::fflush(stdout);
                }
            }
        }

        /// The mixed tables of accounts 3 and 6 after the grid
        void MeasureMixedAccounts(Lab& lab, const PointRatingTuning& tuning, bool print, Vector<Miss>& misses) {
            constexpr ComputerLevel kMixedAccounts[] = {{3}, {6}};
            constexpr Array<ComputerLevel, kPairsOfSeat> kMixedComputers[] = {{{{1}, {5}, {8}}}, {{{3}, {5}, {7}}}, {{{1}, {1}, {8}}}};
            if (print) {
                PrintMissHead();
            }
            for (const int hands : kBothLengths) {
                for (const ComputerLevel own : kMixedAccounts) {
                    for (const Array<ComputerLevel, kPairsOfSeat>& others : kMixedComputers) {
                        const Miss miss = MissAt(lab, kClassicCode, hands, {own}, {{own, others[0], others[1], others[2]}, false}, tuning);
                        if (print) {
                            PrintMissRow(miss);
                        }
                        misses.push_back(miss);
                    }
                }
            }
        }

        /// For each rules, length and account: the most it gains and loses against its number by the table it chooses
        void PrintFarming(const Vector<Miss>& misses) {
            PrintLine("\n| rules | hands | like | most above its number | at computers | of the difference | most below | at computers | of the difference |");
            PrintLine("|-------|-------|------|-----------------------|--------------|-------------------|------------|--------------|-------------------|");
            for (const int code : RatedCodes()) {
                for (const int hands : LengthsOf(code)) {
                    for (const ComputerLevel own : kAllLevels) {
                        const Miss* most = nullptr;
                        const Miss* least = nullptr;
                        for (const Miss& miss : misses) {
                            if (miss.code != code || miss.hands != hands || miss.subject.level != own) {
                                continue;
                            }
                            most = most == nullptr || miss.miss > most->miss ? &miss : most;
                            least = least == nullptr || miss.miss < least->miss ? &miss : least;
                        }
                        if (most != nullptr) {
                            PrintLine("| {} | {} | {} | {:+.0f} | {} | {} | {:+.0f} | {} | {} |", kRulesByCode[code], hands, own.number, most->miss, OpponentsName(most->lineup),
                                      PercentText(most->percent), least->miss, OpponentsName(least->lineup), PercentText(least->percent));
                        }
                    }
                }
            }
            std::fflush(stdout);
        }

        /// The reading for the farming figure: the most any account of the classic gains over its number by the table it chooses, per length
        void PrintClassicFarming(const Vector<Miss>& misses) {
            PrintLine("");
            for (const int hands : kBothLengths) {
                const Miss* most = nullptr;
                for (const Miss& miss : misses) {
                    if (miss.code == kClassicCode && miss.hands == hands && (most == nullptr || miss.miss > most->miss)) {
                        most = &miss;
                    }
                }
                if (most != nullptr) {
                    PrintLine("classic farming, {} hands: the most any account gains over its number is {:+.0f} (level {} at computers {}): {} {:.0f}", hands, most->miss, SubjectName(most->subject),
                              OpponentsName(most->lineup), most->miss > kFarmingLimit ? "above" : "not above", kFarmingLimit);
                }
            }
            std::fflush(stdout);
        }

        /// The tables that are off by more than `kDefectPercent` of the difference, counted per rules and length
        void PrintDefects(const Vector<Miss>& misses) {
            PrintLine("\n| rules | hands | tables with a difference of a level or more | off by more than 20% | lowest miss of those, % | highest |");
            PrintLine("|-------|-------|---------------------------------------------|----------------------|-------------------------|---------|");
            for (const int code : RatedCodes()) {
                for (const int hands : LengthsOf(code)) {
                    Vector<double> percents;
                    int off = 0;
                    for (const Miss& miss : misses) {
                        if (miss.code == code && miss.hands == hands && miss.percent) {
                            percents.push_back(*miss.percent);
                            off += std::abs(*miss.percent) > kDefectPercent ? 1 : 0;
                        }
                    }
                    if (!percents.empty()) {
                        eastl::sort(percents.begin(), percents.end());
                        PrintLine("| {} | {} | {} | {} | {:+.0f} | {:+.0f} |", kRulesByCode[code], hands, percents.size(), off, percents.front(), percents.back());
                    }
                }
            }
            std::fflush(stdout);
        }

        void MeasureMixedTables(Lab& lab) {
            Vector<Miss> misses;
            for (const int hands : kBothLengths) {
                MeasureGrid(lab, hands, Pair(), true, misses);
            }
            MeasureMixedAccounts(lab, Pair(), true, misses);
            constexpr ComputerLevel kOtherAccounts[] = {{1}, {3}, {5}, {8}};
            constexpr ComputerLevel kOtherComputers[] = {{1}, {5}};
            PrintMissHead();
            for (const int code : RatedCodes()) {
                if (code == kClassicCode) {
                    continue;
                }
                for (const ComputerLevel own : kOtherAccounts) {
                    for (const ComputerLevel others : kOtherComputers) {
                        const Miss miss = MissAt(lab, code, kFullMatchHands, {own}, Against({own}, others));
                        PrintMissRow(miss);
                        misses.push_back(miss);
                    }
                }
            }
            PrintFarming(misses);
            PrintClassicFarming(misses);
            PrintDefects(misses);
        }

        /// `part` as a percent of `whole`, a dash for a whole under `least`
        String ShareText(double part, double whole, double least) {
            return std::abs(whole) >= least ? Format("{:.0f}%", kPercentOfOne * part / whole) : String("-");
        }

        void MeasureFourAccounts(Lab& lab) {
            constexpr SeatLevels kTables[] = {{{{1}, {3}, {5}, {8}}}, {{{5}, {6}, {7}, {8}}}, {{{1}, {1}, {8}, {8}}}};
            PrintLine("\n| hands | table | like | number less the table's mean number | margin at this table | +- | 75 margin / U | settled rating less the table's mean | sd | of 75 margin / U | of "
                      "the numbers |");
            PrintLine("|-------|-------|------|-------------------------------------|----------------------|----|---------------|--------------------------------------|----|------------------|-------"
                      "---------|");
            Vector<String> means;
            for (const int hands : kBothLengths) {
                for (const SeatLevels& levels : kTables) {
                    const Samples& pool = lab.Pool(kClassicCode, hands, {levels, false});
                    const RatingSeats chairs = {AccountChair(), AccountChair(), AccountChair(), AccountChair()};
                    const Vector<History> histories = PlayHistories(pool, chairs, lab.MatchOf(kClassicCode, hands), Pair());
                    const String name = Format("{},{},{},{}", levels[0].number, levels[1].number, levels[2].number, levels[3].number);
                    double meanNumber = 0.0;
                    for (const ComputerLevel level : levels) {
                        meanNumber += lab.Number(kClassicCode, hands, {level}) / kSeatCount;
                    }
                    Vector<double> tableMeans;
                    for (size_t slot = 0; slot < levels.size(); ++slot) {
                        Vector<double> apart;
                        apart.reserve(histories.size() * kSettledWindow);
                        for (const History& history : histories) {
                            for (int match = kSettledFrom; match <= kHistoryMatches; ++match) {
                                const Array<int, kSeatCount>& ratings = history.ratings[match - 1];
                                double mean = 0.0;
                                for (const int rating : ratings) {
                                    mean += static_cast<double>(rating) / kSeatCount;
                                }
                                apart.push_back(ratings[slot] - mean);
                                if (slot == kOwn) {
                                    tableMeans.push_back(mean);
                                }
                            }
                        }
                        const Tools::MeanInterval settled = Tools::MeanCi(apart);
                        const Tools::MeanInterval margin = MarginOverSeeds(pool, slot, hands);
                        const double expected = kRatingPerLevel * margin.mean * kPairsOfSeat / kSeatCount / lab.Unit(kClassicCode);
                        const double numbered = lab.Number(kClassicCode, hands, {levels[slot]}) - meanNumber;
                        PrintLine("| {} | {} | {} | {:+.0f} | {:+.2f} | {:.2f} | {:+.0f} | {:+.0f} | {:.0f} | {} | {} |", hands, name, levels[slot].number, numbered, margin.mean, margin.half,
                                  expected, settled.mean, settled.sd, ShareText(settled.mean, expected, kLeastApart), ShareText(settled.mean, numbered, kLeastDifference));
                        std::fflush(stdout);
                    }
                    means.push_back(Format("{} hands, {}: the mean rating of the table over matches 161..320 is {:.0f}", hands, name, Tools::MeanCi(tableMeans).mean));
                }
            }
            PrintLine("");
            for (const String& line : means) {
                PrintLine("{}", line);
            }
            std::fflush(stdout);
        }

        /// One tuning of the sweep, the pair of the room beside the others of the settled `k` and the cap
        struct Variant {
            StringView name;
            PointRatingTuning tuning;
            /// A short match counts as a full one towards the first matches; read for the short match only
            bool countedWhole = false;
        };

        Vector<Variant> Variants() {
            const PointRatingTuning pair = Pair();
            const auto with = [&](double settledK, double cap) {
                PointRatingTuning tuning = pair;
                tuning.settledK = settledK;
                tuning.maxCorrection = cap;
                return tuning;
            };
            return {{"the pair: k 0.02, cap 1500", pair},
                    {"k 0.03, cap 1500", with(0.03, 1500.0)},
                    {"k 0.02, cap 1000", with(0.02, 1000.0)},
                    {"k 0.03, cap 1000 (slice 1)", with(0.03, 1000.0)},
                    {"the pair, a short match counted whole in the first 20", pair, true}};
        }

        void MeasureVariants(Lab& lab) {
            constexpr ComputerLevel kAccounts[] = {{1}, {3}, {5}, {8}};
            PrintLine("\n| numbers | hands | like | fixed point less the number | settled bias | settled sd | mean within 100 from match | within 50 from | within 100 at 40, % | at 160, % | "
                      "at the cap, 1..20, % | 161..320, % | change, 1..20: median / 95% | 161..320 |");
            PrintLine("|---------|-------|------|-----------------------------|--------------|------------|----------------------------|----------------|---------------------|-----------|"
                      "----------------------|-------------|-----------------------------|----------|");
            for (const Variant& variant : Variants()) {
                for (const int hands : kBothLengths) {
                    if (variant.countedWhole && hands != kShortMatchHands) {
                        continue;
                    }
                    for (const ComputerLevel level : kAccounts) {
                        const Lineup lineup = Against({level}, kTop);
                        const Samples& pool = lab.Pool(kClassicCode, hands, lineup);
                        const RatingSeats chairs = Lab::AccountAgainst(lineup);
                        const PointRatingMatch match = lab.MatchOf(kClassicCode, hands);
                        const double number = lab.Number(kClassicCode, hands, {level});
                        const FixedPoint fixed = FixedPointOf(pool, chairs, match, variant.tuning);
                        const Settling s = SettlingOf(PlayHistories(pool, chairs, match, variant.tuning, variant.countedWhole), number);
                        PrintLine("| {} | {} | {} | {:+.0f} | {:+.0f} | {:.0f} | {} | {} | {:.0f} | {:.0f} | {:.1f} | {:.1f} | {} / {} | {} / {} |", variant.name, hands, level.number,
                                  fixed.rating - number, s.bias, s.sd, MatchText(s.nearFrom), MatchText(s.closeFrom), s.nearEarly, s.nearLate, s.cappedFirst, s.cappedSettled, s.changeFirst,
                                  s.changeFirstHigh, s.changeSettled, s.changeSettledHigh);
                        std::fflush(stdout);
                    }
                }
            }
        }

        /// How much the unmixed tables may move under a limit, the reading of "Computers far below an account count for less"
        constexpr double kUnmixedBiasMove = 25.0;

        /// What a value of the limit came to, to be read against the unlimited one
        struct LimitOutcome {
            double gap = 0.0;
            /// The farming figure at each length of `kBothLengths`
            Array<double, std::size(kBothLengths)> farming{};
            /// The settled bias of the accounts 1, 3, 5, 8 at each length against three level-8 computers
            Array<double, 2 * 4> bias{};
        };

        /// The limit on computers far below an account: for each value, the classic farming figure, the defect tables and the settled
        /// bias at the unmixed tables, from the same matches as the run of the pair
        void MeasureLimit(Lab& lab) {
            constexpr double kGaps[] = {0.0, 300.0, 400.0, 500.0, 600.0};
            constexpr ComputerLevel kAccounts[] = {{1}, {3}, {5}, {8}};
            Vector<LimitOutcome> outcomes;
            PrintLine("\n| limit G | hands | farming figure | at account | at computers | tables of a level or more | off by more than 20% | lowest, % | highest |");
            PrintLine("|---------|-------|----------------|------------|--------------|---------------------------|----------------------|-----------|---------|");
            Vector<String> perLevel;
            Vector<String> unmixed;
            for (const double gap : kGaps) {
                const PointRatingTuning tuning = Limited(gap);
                Vector<Miss> misses;
                for (const int hands : kBothLengths) {
                    MeasureGrid(lab, hands, tuning, false, misses);
                }
                MeasureMixedAccounts(lab, tuning, false, misses);
                LimitOutcome outcome;
                outcome.gap = gap;
                for (size_t length = 0; length < std::size(kBothLengths); ++length) {
                    const int hands = kBothLengths[length];
                    const Miss* most = nullptr;
                    Vector<double> percents;
                    int off = 0;
                    String levels = Format("| {:.0f} | {} |", gap, hands);
                    for (const ComputerLevel own : kAllLevels) {
                        double above = -1e9;
                        for (const Miss& miss : misses) {
                            if (miss.hands == hands && miss.subject.level == own) {
                                above = std::max(above, miss.miss);
                            }
                        }
                        AppendFormat(levels, " {:+.0f} |", above);
                    }
                    perLevel.push_back(levels);
                    for (const Miss& miss : misses) {
                        if (miss.hands != hands) {
                            continue;
                        }
                        most = most == nullptr || miss.miss > most->miss ? &miss : most;
                        if (miss.percent) {
                            percents.push_back(*miss.percent);
                            off += std::abs(*miss.percent) > kDefectPercent ? 1 : 0;
                        }
                    }
                    outcome.farming[length] = most->miss;
                    eastl::sort(percents.begin(), percents.end());
                    PrintLine("| {:.0f} | {} | {:+.0f} | {} | {} | {} | {} | {:+.0f} | {:+.0f} |", gap, hands, most->miss, SubjectName(most->subject), OpponentsName(most->lineup), percents.size(),
                              off, percents.front(), percents.back());
                    std::fflush(stdout);
                    for (size_t account = 0; account < std::size(kAccounts); ++account) {
                        const Lineup lineup = Against({kAccounts[account]}, kTop);
                        const Samples& pool = lab.Pool(kClassicCode, hands, lineup);
                        const RatingSeats chairs = Lab::AccountAgainst(lineup);
                        const PointRatingMatch match = lab.MatchOf(kClassicCode, hands);
                        const double number = lab.Number(kClassicCode, hands, {kAccounts[account]});
                        const Settling s = SettlingOf(PlayHistories(pool, chairs, match, tuning), number);
                        outcome.bias[length * std::size(kAccounts) + account] = s.bias;
                        unmixed.push_back(Format("| {:.0f} | {} | {} | {:+.0f} | {:.0f} | {} | {:.0f} |", gap, hands, kAccounts[account].number, s.bias, s.sd, MatchText(s.nearFrom), s.nearEarly));
                    }
                }
                outcomes.push_back(outcome);
            }
            PrintLine("\nthe most an account of each level gains over its number, over the tables of the grid and the mixed ones");
            PrintLine("| limit G | hands | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |");
            PrintLine("|---------|-------|---|---|---|---|---|---|---|---|");
            for (const String& row : perLevel) {
                PrintLine("{}", row);
            }
            PrintLine("\nat three level-8 computers: the settled bias, its sd, the first match after which the mean is within 100 of the number, % of histories within 100 at match 40");
            PrintLine("| limit G | hands | like | settled bias | sd | within 100 from match | at 40, % |");
            PrintLine("|---------|-------|------|--------------|----|-----------------------|----------|");
            for (const String& row : unmixed) {
                PrintLine("{}", row);
            }
            PrintLine("\n| limit G | farming at 8 hands | at 16 hands | the largest move of a settled bias | verdict |");
            PrintLine("|---------|--------------------|-------------|------------------------------------|---------|");
            Optional<double> chosen;
            for (const LimitOutcome& outcome : outcomes) {
                double move = 0.0;
                for (size_t cell = 0; cell < outcome.bias.size(); ++cell) {
                    move = std::max(move, std::abs(outcome.bias[cell] - outcomes.front().bias[cell]));
                }
                const bool good = outcome.gap > 0.0 && outcome.farming[0] <= kFarmingLimit && outcome.farming[1] <= kFarmingLimit && move <= kUnmixedBiasMove;
                if (good && !chosen) {
                    chosen = outcome.gap;
                }
                PrintLine("| {:.0f} | {:+.0f} | {:+.0f} | {:.0f} | {} |", outcome.gap, outcome.farming[0], outcome.farming[1], move,
                          outcome.gap == 0.0 ? "the run of the pair"
                          : good             ? "good"
                                             : "not good");
            }
            if (chosen) {
                PrintLine("\nthe smallest good value: {:.0f}", *chosen);
            } else {
                PrintLine("\nno value is good");
            }
            std::fflush(stdout);
        }

        /// A pool made by hand, of two seeds: slot 0 stands 6 points a hand above the mean of its table in half the matches of a full
        /// match and 12 below it in the others, so 3 below on average
        Samples HandMadePool() {
            const Sample above{{2096, 1952, 1952, 2000}};
            const Sample below{{1808, 2064, 2064, 2064}};
            return {above, below, above, below, below, above, below, above};
        }

    }  // namespace

    class ArenaPointRatingTest : public ::testing::Test {
    protected:
        static void TearDownTestSuite() {
            _lab.reset();
        }

        /// The matches the disabled cases share, made at the first case that asks
        static Lab& TheLab() {
            if (!_lab) {
                _lab = MakeUnique<Lab>();
            }
            return *_lab;
        }

    private:
        static inline UniquePtr<Lab> _lab;
    };

    TEST_F(ArenaPointRatingTest, TheRotationsOfATableOfEqualLevelsShareOutNothing) {
        const RulePreset* preset = FindRulePreset(kClassicRulesName);
        ASSERT_NE(preset, nullptr);
        Samples samples;
        const String error = PlaySamples(RoomSettings(*preset, kRoundsPerMatch), Against({ComputerLevel{6}}, ComputerLevel{6}), kNumberFirstSeed, 1, samples);
        ASSERT_TRUE(error.empty()) << error;
        ASSERT_EQ(samples.size(), size_t{kSeatCount});

        // The four are one match seen from each of its seats
        EXPECT_EQ(MarginOverSeeds(samples, kOwn, kRoundsPerMatch).mean, 0.0);
        bool someoneAhead = false;
        for (const Sample& sample : samples) {
            someoneAhead = someoneAhead || MarginOf(sample, kOwn, kRoundsPerMatch) != 0.0;
            // A drawn hand is replayed, so the others are the hands of the match
            EXPECT_EQ(sample.dealt - sample.drawn, kRoundsPerMatch);
        }
        EXPECT_TRUE(someoneAhead);
    }

    TEST_F(ArenaPointRatingTest, TheFixedPointOfAPoolBelowTheCapIsTheRatingOfItsMargin) {
        const Samples pool = HandMadePool();
        EXPECT_EQ(MarginOverSeeds(pool, kOwn, kFullMatchHands).mean, -3.0);
        const RatingSeats chairs = {AccountChair(), ComputerChair(2000.0), ComputerChair(2000.0), ComputerChair(2000.0)};

        // 2000 - 100 * 3 / U
        EXPECT_NEAR(FixedPointOf(pool, chairs, {kFullMatchHands, 8.0}, Pair()).rating, 1962.5, 1e-6);
        EXPECT_NEAR(FixedPointOf(pool, chairs, {kFullMatchHands, 4.0}, Pair()).rating, 1925.0, 1e-6);
    }

    TEST_F(ArenaPointRatingTest, OneSeedIsOneHistory) {
        const Samples pool = HandMadePool();
        const RatingSeats chairs = {AccountChair(), ComputerChair(2000.0), ComputerChair(2000.0), ComputerChair(2000.0)};
        const PointRatingMatch match{kFullMatchHands, kClassicRatingUnit};

        const History first = PlayHistory(pool, chairs, match, Pair(), 7);
        const History again = PlayHistory(pool, chairs, match, Pair(), 7);
        const History another = PlayHistory(pool, chairs, match, Pair(), 8);

        ASSERT_EQ(first.ratings.size(), size_t{kHistoryMatches});
        EXPECT_TRUE(first.ratings == again.ratings);
        EXPECT_FALSE(first.ratings == another.ratings);
    }

    TEST_F(ArenaPointRatingTest, DISABLED_TheNumberOfEveryLevelAndHowAnAccountComesToIt) {
        Lab& lab = TheLab();
        PrintLine("numbers: seeds from {}, {} a cell; matches the accounts are drawn from: seeds from {}, {} a cell; four matches a seed; {} histories of {} matches", kNumberFirstSeed, kNumberSeeds,
                  kPoolFirstSeed, kPoolSeeds, kHistories, kHistoryMatches);
        PrintUnits(lab);
        PrintNumberHead();
        for (const int code : RatedCodes()) {
            for (const int hands : LengthsOf(code)) {
                for (const Subject& subject : SubjectsOf(code)) {
                    PrintNumberRow(lab, code, hands, subject);
                }
            }
        }
        PrintLengths(lab);
        MeasureConvergence(lab);
    }

    TEST_F(ArenaPointRatingTest, DISABLED_TheUnitOfEveryPreset) {
        Lab& lab = TheLab();
        PrintLine("units: level 1 against three of level 8, 16 hands, seeds from {}, {} seeds; four matches a seed", kNumberFirstSeed, kNumberSeeds);
        PrintUnits(lab);
        // Level 8 against level 8 is the anchor: the four rotations of a table of equals share out nothing under every preset
        for (const int code : RatedCodes()) {
            const RulePreset* preset = FindRulePreset(kRulesByCode[code]);
            ASSERT_NE(preset, nullptr);
            Samples samples;
            const String error = PlaySamples(RoomSettings(*preset, kFullMatchHands), Against({kTop}, kTop), kNumberFirstSeed, kEqualTableSeeds, samples);
            ASSERT_TRUE(error.empty()) << error;
            EXPECT_EQ(MarginOverSeeds(samples, kOwn, kFullMatchHands).mean, 0.0) << Format("{}", kRulesByCode[code]);
        }
    }

    TEST_F(ArenaPointRatingTest, TheUnitIsTheMarginOfLevelOneOverTheSpanOfTheScale) {
        // Level 1 stands 7 levels below level 8: 56 points a hand are 700 rating at 8 a hand a level
        EXPECT_NEAR(UnitOfLevelOne(-56.0), 8.0, 1e-9);
        EXPECT_NEAR(UnitOfLevelOne(-7.0), 1.0, 1e-9);
    }

    TEST_F(ArenaPointRatingTest, TheComputersOfAMeasuredTableSitWhereARoomRatesThem) {
        const RatingSeats chairs = Lab::AccountAgainst({{ComputerLevel{3}, ComputerLevel{1}, ComputerLevel{5}, ComputerLevel{8}}, false});
        EXPECT_EQ(chairs[0].rating, kStartRating);
        EXPECT_EQ(chairs[1].rating, 1300);
        EXPECT_EQ(chairs[2].rating, 1700);
        EXPECT_EQ(chairs[3].rating, 2000);
        EXPECT_TRUE(chairs[0].moves);
        EXPECT_FALSE(chairs[1].moves);
    }

    TEST_F(ArenaPointRatingTest, DISABLED_MixedTablesAndFourAccounts) {
        MeasureMixedTables(TheLab());
        MeasureFourAccounts(TheLab());
    }

    TEST_F(ArenaPointRatingTest, DISABLED_TheLimitOnFarComputers) {
        MeasureLimit(TheLab());
    }

    TEST_F(ArenaPointRatingTest, DISABLED_TheNumbersOfTheFormulaOneMovedAtATime) {
        MeasureVariants(TheLab());
    }

}  // namespace BECore::Mahjong::Tests
