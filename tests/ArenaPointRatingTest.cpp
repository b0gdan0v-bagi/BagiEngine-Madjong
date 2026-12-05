#include <Common/Printers.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/PointRating.h>
#include <Mahjong/ToolsCommon/MeanInterval.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <cmath>
#include <cstdio>
#include <gtest/gtest.h>
#include <tests/ArenaRatedMatchSupport.h>

/// The rating by points (`Online/PointRating`) measured on whole matches of computers: docs/rating-by-points.md holds what was fixed
/// before the first run, the command and the numbers. The measurements are disabled and run by hand in a Release build,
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
        /// Leaves half the cores of a shared machine free
        constexpr int kJobs = 12;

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
        /// A cap that no pair of a match reaches
        constexpr double kNoCap = 1e6;
        /// The slope of the mean step at a fixed point is taken this far to either side
        constexpr int kSlopeSpan = 50;

        constexpr int kLengths[] = {kShortMatchHands, kFullMatchHands};
        constexpr int kPresets = static_cast<int>(std::size(kRulesByCode));
        constexpr int kClassicCode = 0;
        constexpr ComputerLevel kTop = kPointAnchorLevel;
        /// The slot the numbers and a single account are read from
        constexpr size_t kOwn = 0;
        constexpr int kPairsOfSeat = kSeatCount - 1;
        constexpr double kPercentOfOne = 100.0;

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

        /// The levels of today, and under the classic rules level 8 without the network beside them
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

        /// `kHistoryMatches` matches drawn from the pool one after another, the accounts among `chairs` rated by each
        History PlayHistory(const Samples& pool, RatingSeats chairs, const PointRatingMatch& match, const PointRatingTuning& tuning, uint32_t seed) {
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
                        chairs[slot].matchHalves += MatchHalvesOf(match.hands);
                    }
                    after[slot] = chairs[slot].rating;
                }
                history.ratings.push_back(after);
                history.changes.push_back(std::abs(changes[kOwn].change));
            }
            return history;
        }

        Vector<History> PlayHistories(const Samples& pool, const RatingSeats& chairs, const PointRatingMatch& match, const PointRatingTuning& tuning) {
            Vector<History> histories(kHistories);
            const String error = Tools::PlaySeeds(kHistories, kJobs, [&] {
                return [&](int index) {
                    histories[static_cast<size_t>(index)] = PlayHistory(pool, chairs, match, tuning, kFirstHistorySeed + static_cast<uint32_t>(index));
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

            /// `PointRatingMatch::unit` of a preset: the classic one by definition, elsewhere provisional, the share of it that level 1's
            /// margin over a full match is of its classic margin
            double Unit(int code) {
                if (code == kClassicCode) {
                    return kClassicRatingUnit;
                }
                const double own = Margin(code, kFullMatchHands, {ComputerLevel{1}}).mean;
                const double classic = Margin(kClassicCode, kFullMatchHands, {ComputerLevel{1}}).mean;
                EXPECT_GT(own / classic, 0.0) << "code " << code;
                return kClassicRatingUnit * own / classic;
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

            /// One account in slot 0 against the computers of `lineup`, each rated its number
            RatingSeats AccountAgainst(int code, int hands, const Lineup& lineup) {
                RatingSeats chairs = {AccountChair(), RatingSeat{}, RatingSeat{}, RatingSeat{}};
                for (size_t slot = 1; slot < chairs.size(); ++slot) {
                    chairs[slot] = ComputerChair(Number(code, hands, {lineup.slots[slot]}));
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

        /// What the numbers of the two lengths differ by: whether one table of computers could serve both
        void PrintLengths(Lab& lab) {
            PrintLine("\n| rules | level | margin a hand, 8 hands | 16 hands | number, 8 hands | 16 hands | 8 less 16 | +- |");
            PrintLine("|-------|-------|------------------------|----------|-----------------|----------|-----------|----|");
            for (int code = 0; code < kPresets; ++code) {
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

        void PrintUnits(Lab& lab) {
            PrintLine("\n| rules | level 1, margin a hand, 16 hands | U | U if read from 8 hands |");
            PrintLine("|-------|----------------------------------|---|------------------------|");
            for (int code = 0; code < kPresets; ++code) {
                const double own = lab.Margin(code, kShortMatchHands, {ComputerLevel{1}}).mean;
                const double classic = lab.Margin(kClassicCode, kShortMatchHands, {ComputerLevel{1}}).mean;
                PrintLine("| {} | {:+.2f} | {:.2f} | {:.2f} |", kRulesByCode[code], lab.Margin(code, kFullMatchHands, {ComputerLevel{1}}).mean, lab.Unit(code), kClassicRatingUnit * own / classic);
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
            for (int code = 0; code < kPresets; ++code) {
                for (const int hands : kLengths) {
                    for (const Subject& subject : SubjectsOf(code)) {
                        const Lineup lineup = Against(subject, kTop);
                        const Samples& pool = lab.Pool(code, hands, lineup);
                        const RatingSeats chairs = lab.AccountAgainst(code, hands, lineup);
                        const PointRatingMatch match = lab.MatchOf(code, hands);
                        SettledRow row;
                        row.head = Format("| {} | {} | {} |", kRulesByCode[code], hands, SubjectName(subject));
                        row.number = lab.Number(code, hands, subject);
                        row.fixed = FixedPointOf(pool, chairs, match, {});
                        row.settling = SettlingOf(PlayHistories(pool, chairs, match, {}), row.number);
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

        Miss MissAt(Lab& lab, int code, int hands, const Subject& subject, const Lineup& lineup) {
            Miss result{code, hands, subject, lineup};
            const FixedPoint fixed = FixedPointOf(lab.Pool(code, hands, lineup), lab.AccountAgainst(code, hands, lineup), lab.MatchOf(code, hands), {});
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
        void MeasureGrid(Lab& lab, int hands, Vector<Miss>& misses) {
            PrintLine("\nclassic, {} hands: the fixed point less the account's number, +- (of the difference of the two numbers)", hands);
            String head = "| like \\ three computers of |";
            String rule = "|----|";
            for (const ComputerLevel others : kAllLevels) {
                AppendFormat(head, " {} |", others.number);
                rule += "----|";
            }
            PrintLine("{}", head);
            PrintLine("{}", rule);
            for (const ComputerLevel own : kAllLevels) {
                String row = Format("| {} |", own.number);
                for (const ComputerLevel others : kAllLevels) {
                    const Miss miss = MissAt(lab, kClassicCode, hands, {own}, Against({own}, others));
                    AppendFormat(row, " {:+.0f} +-{:.0f} ({}) |", miss.miss, miss.half, PercentText(miss.percent));
                    misses.push_back(miss);
                }
                PrintLine("{}", row);
                std::fflush(stdout);
            }
        }

        /// For each rules, length and account: the most it gains and loses against its number by the table it chooses
        void PrintFarming(const Vector<Miss>& misses) {
            PrintLine("\n| rules | hands | like | most above its number | at computers | of the difference | most below | at computers | of the difference |");
            PrintLine("|-------|-------|------|-----------------------|--------------|-------------------|------------|--------------|-------------------|");
            for (int code = 0; code < kPresets; ++code) {
                for (const int hands : kLengths) {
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

        /// The tables that are off by more than `kDefectPercent` of the difference, counted per rules and length
        void PrintDefects(const Vector<Miss>& misses) {
            PrintLine("\n| rules | hands | tables with a difference of a level or more | off by more than 20% | lowest miss of those, % | highest |");
            PrintLine("|-------|-------|---------------------------------------------|----------------------|-------------------------|---------|");
            for (int code = 0; code < kPresets; ++code) {
                for (const int hands : kLengths) {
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
            for (const int hands : kLengths) {
                MeasureGrid(lab, hands, misses);
            }
            constexpr ComputerLevel kMixedAccounts[] = {{3}, {6}};
            constexpr Array<ComputerLevel, kPairsOfSeat> kMixedComputers[] = {{{{1}, {5}, {8}}}, {{{3}, {5}, {7}}}, {{{1}, {1}, {8}}}};
            PrintMissHead();
            for (const int hands : kLengths) {
                for (const ComputerLevel own : kMixedAccounts) {
                    for (const Array<ComputerLevel, kPairsOfSeat>& others : kMixedComputers) {
                        const Miss miss = MissAt(lab, kClassicCode, hands, {own}, {{own, others[0], others[1], others[2]}, false});
                        PrintMissRow(miss);
                        misses.push_back(miss);
                    }
                }
            }
            constexpr ComputerLevel kOtherAccounts[] = {{1}, {3}, {5}, {8}};
            constexpr ComputerLevel kOtherComputers[] = {{1}, {5}};
            PrintMissHead();
            for (int code = kClassicCode + 1; code < kPresets; ++code) {
                for (const ComputerLevel own : kOtherAccounts) {
                    for (const ComputerLevel others : kOtherComputers) {
                        const Miss miss = MissAt(lab, code, kFullMatchHands, {own}, Against({own}, others));
                        PrintMissRow(miss);
                        misses.push_back(miss);
                    }
                }
            }
            PrintFarming(misses);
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
            for (const int hands : kLengths) {
                for (const SeatLevels& levels : kTables) {
                    const Samples& pool = lab.Pool(kClassicCode, hands, {levels, false});
                    const RatingSeats chairs = {AccountChair(), AccountChair(), AccountChair(), AccountChair()};
                    const Vector<History> histories = PlayHistories(pool, chairs, lab.MatchOf(kClassicCode, hands), {});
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
                        const double expected = kRatingPerLevel * margin.mean * kPairsOfSeat / kSeatCount / kClassicRatingUnit;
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

        /// One tuning of the sweep: the proposal with one number moved
        struct Variant {
            StringView name;
            PointRatingTuning tuning;
            /// Read for the short match only
            bool shortOnly = false;
        };

        Vector<Variant> Variants() {
            const PointRatingTuning proposal;
            const auto with = [&](auto member, auto value) {
                PointRatingTuning tuning = proposal;
                tuning.*member = value;
                return tuning;
            };
            // A short match counted as a whole one is both `k` doubled, since it weighs half
            PointRatingTuning whole = proposal;
            whole.newAccountK *= 2;
            whole.settledK *= 2;
            return {{"proposed: k 0.10 / 0.03, 20 matches, cap 1000", proposal},
                    {"first k 0.05", with(&PointRatingTuning::newAccountK, 0.05)},
                    {"first k 0.15", with(&PointRatingTuning::newAccountK, 0.15)},
                    {"settled k 0.02", with(&PointRatingTuning::settledK, 0.02)},
                    {"settled k 0.05", with(&PointRatingTuning::settledK, 0.05)},
                    {"first 10 matches", with(&PointRatingTuning::newAccountMatches, 10)},
                    {"first 30 matches", with(&PointRatingTuning::newAccountMatches, 30)},
                    {"cap 600", with(&PointRatingTuning::maxCorrection, 600.0)},
                    {"cap 1500", with(&PointRatingTuning::maxCorrection, 1500.0)},
                    {"no cap", with(&PointRatingTuning::maxCorrection, kNoCap)},
                    {"a short match counted whole", whole, true}};
        }

        void MeasureVariants(Lab& lab) {
            constexpr ComputerLevel kAccounts[] = {{1}, {3}, {5}, {8}};
            PrintLine("\n| numbers | hands | like | fixed point less the number | settled bias | settled sd | mean within 100 from match | within 50 from | within 100 at 40, % | at 160, % | "
                      "at the cap, 1..20, % | 161..320, % | change, 1..20: median / 95% | 161..320 |");
            PrintLine("|---------|-------|------|-----------------------------|--------------|------------|----------------------------|----------------|---------------------|-----------|"
                      "----------------------|-------------|-----------------------------|----------|");
            for (const Variant& variant : Variants()) {
                for (const int hands : kLengths) {
                    if (variant.shortOnly && hands != kShortMatchHands) {
                        continue;
                    }
                    for (const ComputerLevel level : kAccounts) {
                        const Lineup lineup = Against({level}, kTop);
                        const Samples& pool = lab.Pool(kClassicCode, hands, lineup);
                        const RatingSeats chairs = lab.AccountAgainst(kClassicCode, hands, lineup);
                        const PointRatingMatch match = lab.MatchOf(kClassicCode, hands);
                        const double number = lab.Number(kClassicCode, hands, {level});
                        const FixedPoint fixed = FixedPointOf(pool, chairs, match, variant.tuning);
                        const Settling s = SettlingOf(PlayHistories(pool, chairs, match, variant.tuning), number);
                        PrintLine("| {} | {} | {} | {:+.0f} | {:+.0f} | {:.0f} | {} | {} | {:.0f} | {:.0f} | {:.1f} | {:.1f} | {} / {} | {} / {} |", variant.name, hands, level.number,
                                  fixed.rating - number, s.bias, s.sd, MatchText(s.nearFrom), MatchText(s.closeFrom), s.nearEarly, s.nearLate, s.cappedFirst, s.cappedSettled, s.changeFirst,
                                  s.changeFirstHigh, s.changeSettled, s.changeSettledHigh);
                        std::fflush(stdout);
                    }
                }
            }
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
        EXPECT_NEAR(FixedPointOf(pool, chairs, {kFullMatchHands, 8.0}, {}).rating, 1962.5, 1e-6);
        EXPECT_NEAR(FixedPointOf(pool, chairs, {kFullMatchHands, 4.0}, {}).rating, 1925.0, 1e-6);
    }

    TEST_F(ArenaPointRatingTest, OneSeedIsOneHistory) {
        const Samples pool = HandMadePool();
        const RatingSeats chairs = {AccountChair(), ComputerChair(2000.0), ComputerChair(2000.0), ComputerChair(2000.0)};
        const PointRatingMatch match{kFullMatchHands, kClassicRatingUnit};

        const History first = PlayHistory(pool, chairs, match, {}, 7);
        const History again = PlayHistory(pool, chairs, match, {}, 7);
        const History another = PlayHistory(pool, chairs, match, {}, 8);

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
        for (int code = 0; code < kPresets; ++code) {
            for (const int hands : kLengths) {
                for (const Subject& subject : SubjectsOf(code)) {
                    PrintNumberRow(lab, code, hands, subject);
                }
            }
        }
        PrintLengths(lab);
        MeasureConvergence(lab);
    }

    TEST_F(ArenaPointRatingTest, DISABLED_MixedTablesAndFourAccounts) {
        MeasureMixedTables(TheLab());
        MeasureFourAccounts(TheLab());
    }

    TEST_F(ArenaPointRatingTest, DISABLED_TheNumbersOfTheFormulaOneMovedAtATime) {
        MeasureVariants(TheLab());
    }

}  // namespace BECore::Mahjong::Tests
