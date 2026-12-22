#include <EASTL/sort.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaRuleEffects.h>
#include <Mahjong/ToolsCommon/RulesOption.h>
#include <cmath>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/RiichiTestSupport.h>

/// What a rule changes (`RunRuleEffects`): the rows, the counters of the score lines and the comparison of two rules.
namespace BECore::Mahjong::Arena {

    namespace {

        constexpr int kSeeds = 12;
        constexpr int kManyJobs = 3;
        constexpr int kLimit = 500;
        constexpr double kClose = 1e-9;

        MahjongSettings SettingsOf(StringView rules) {
            const std::expected<RulePreset, String> preset = Tools::ResolveRulesOption(rules);
            EXPECT_TRUE(preset.has_value()) << (preset.has_value() ? "" : preset.error().c_str());
            MahjongSettings settings;
            if (preset.has_value()) {
                ApplyPreset(settings, *preset);
            }
            return settings;
        }

        RuleEffectsConfig ConfigOf(const MahjongSettings& a, const MahjongSettings& b) {
            RuleEffectsConfig config;
            config.count = kSeeds;
            config.player = Tests::NormalArenaPlayer();
            config.settingsA = a;
            config.settingsB = b;
            return config;
        }

        RuleEffectsResult Played(const RuleEffectsConfig& config) {
            const std::expected<RuleEffectsResult, String> result = RunRuleEffects(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.value_or(RuleEffectsResult{});
        }

        size_t Of(ScoreKind kind) {
            return static_cast<size_t>(kind);
        }

        const RuleComparison& MetricOf(const RuleEffectsResult& result, RuleMetric metric) {
            return result.metrics[static_cast<size_t>(metric)];
        }

        void ExpectSameInterval(const MeanInterval& a, const MeanInterval& b) {
            EXPECT_EQ(a.n, b.n);
            EXPECT_EQ(a.mean, b.mean);
            EXPECT_EQ(a.sd, b.sd);
            EXPECT_EQ(a.half, b.half);
            EXPECT_EQ(a.hasInterval, b.hasInterval);
        }

        void ExpectSameSide(const RuleSideResult& a, const RuleSideResult& b) {
            ASSERT_EQ(a.rows.size(), b.rows.size());
            for (size_t index = 0; index < a.rows.size(); ++index) {
                const RuleHandRow& left = a.rows[index];
                const RuleHandRow& right = b.rows[index];
                EXPECT_EQ(left.seed, right.seed);
                EXPECT_EQ(left.drawn, right.drawn);
                EXPECT_EQ(left.discards, right.discards);
                EXPECT_EQ(left.declared, right.declared);
                EXPECT_TRUE(left.winScore == right.winScore);
                EXPECT_EQ(left.selfDraw, right.selfDraw);
                EXPECT_EQ(left.pointsMoved, right.pointsMoved);
                EXPECT_TRUE(left.deltas == right.deltas);
                EXPECT_TRUE(left.losingScores == right.losingScores);
                EXPECT_TRUE(left.winnerKinds == right.winnerKinds);
            }
            EXPECT_EQ(a.won, b.won);
            EXPECT_EQ(a.selfDraws, b.selfDraws);
            for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
                for (const auto& [left, right] : {Pair{&a.winners[kind], &b.winners[kind]}, Pair{&a.losers[kind], &b.losers[kind]}}) {
                    EXPECT_EQ(left->holdings, right->holdings) << kind;
                    EXPECT_EQ(left->points, right->points) << kind;
                    EXPECT_EQ(left->doubles, right->doubles) << kind;
                    EXPECT_EQ(left->addedScore, right->addedScore) << kind;
                    EXPECT_EQ(left->limitHand, right->limitHand) << kind;
                    EXPECT_EQ(left->limitScore, right->limitScore) << kind;
                }
            }
            EXPECT_EQ(a.spread.winScoreSd, b.spread.winScoreSd);
            EXPECT_EQ(a.spread.winScoreMedian, b.spread.winScoreMedian);
            EXPECT_EQ(a.spread.winScoreP90, b.spread.winScoreP90);
            EXPECT_EQ(a.spread.winScoreMax, b.spread.winScoreMax);
            EXPECT_EQ(a.spread.pointsSd, b.spread.pointsSd);
        }

        /// A breakdown as `ScoreSeat` would leave it, with the totals written by the case.
        ScoreBreakdown BuiltBreakdown(std::initializer_list<ScoreLine> lines, int score) {
            ScoreBreakdown breakdown;
            for (const ScoreLine& line : lines) {
                breakdown.lines.push_back(line);
                breakdown.points += line.points;
                breakdown.doubles += line.doubles;
            }
            breakdown.score = score;
            return breakdown;
        }

        HeldLine Held(const Vector<HeldLine>& lines, ScoreKind kind) {
            for (const HeldLine& line : lines) {
                if (line.kind == kind) {
                    return line;
                }
            }
            ADD_FAILURE() << "no holding of the kind " << static_cast<int>(kind);
            return {};
        }

    }  // namespace

    /// 20 + 4 + 8 points and one double are 64, a score of 70.
    TEST(ArenaRuleEffectsTest, ALineAddsWhatTheScoreLosesWithoutIt) {
        const ScoreBreakdown breakdown = BuiltBreakdown({{ScoreKind::Win, Tile{}, 20, 0}, {ScoreKind::Pung, Tile{}, 4, 0}, {ScoreKind::Pung, Tile{}, 8, 0}, {ScoreKind::DragonSet, Tile{}, 0, 1}}, 70);
        const Vector<HeldLine> lines = HeldLines(breakdown, kLimit, RuleSet{});
        ASSERT_EQ(lines.size(), 3u) << "the two pungs are one holding";
        EXPECT_EQ(Held(lines, ScoreKind::Pung).points, 12);
        EXPECT_EQ(Held(lines, ScoreKind::Pung).addedScore, 70 - 40) << "20 doubled";
        EXPECT_EQ(Held(lines, ScoreKind::DragonSet).doubles, 1);
        EXPECT_EQ(Held(lines, ScoreKind::DragonSet).addedScore, 70 - 40) << "32 rounded up";
        EXPECT_EQ(Held(lines, ScoreKind::Win).addedScore, 70 - 30) << "12 doubled, rounded up";
        EXPECT_FALSE(Held(lines, ScoreKind::Win).limitHand);

        ScoreLineCounts counts{};
        for (int twice = 0; twice < 2; ++twice) {
            for (const HeldLine& line : lines) {
                AddHeldLine(counts, line);
            }
        }
        EXPECT_EQ(counts[Of(ScoreKind::Pung)].holdings, 2);
        EXPECT_EQ(counts[Of(ScoreKind::Pung)].points, 24);
        EXPECT_EQ(counts[Of(ScoreKind::Pung)].addedScore, 60);
        EXPECT_EQ(counts[Of(ScoreKind::DragonSet)].doubles, 2);
        EXPECT_EQ(counts[Of(ScoreKind::Kong)].holdings, 0);
    }

    /// 20 points and six doubles are far past the limit: one double less changes nothing.
    TEST(ArenaRuleEffectsTest, ALineOfACappedHandCanAddNothing) {
        const ScoreBreakdown breakdown = BuiltBreakdown({{ScoreKind::Win, Tile{}, 20, 0}, {ScoreKind::OneSuitNoHonours, Tile{}, 0, 3}, {ScoreKind::OnlyPungs, Tile{}, 0, 3}}, kLimit);
        const Vector<HeldLine> lines = HeldLines(breakdown, kLimit, RuleSet{});
        EXPECT_EQ(Held(lines, ScoreKind::OnlyPungs).addedScore, kLimit - 160);
        EXPECT_EQ(Held(lines, ScoreKind::Win).addedScore, kLimit);

        const ScoreBreakdown deeper = BuiltBreakdown({{ScoreKind::Win, Tile{}, 20, 0}, {ScoreKind::OneSuitNoHonours, Tile{}, 0, 5}, {ScoreKind::OnlyPungs, Tile{}, 0, 1}}, kLimit);
        EXPECT_EQ(Held(HeldLines(deeper, kLimit, RuleSet{}), ScoreKind::OnlyPungs).addedScore, 0);
    }

    /// Dora is no yaku: without the only one the hand scores nothing, and a dora line adds only what its doubles are worth.
    TEST(ArenaRuleEffectsTest, TheOnlyYakuBesideDoraAddsTheWholeScore) {
        const RuleSet rules = Tests::RiichiPreset().rules;
        const int limit = rules.limit;
        const ScoreBreakdown breakdown = BuiltBreakdown(
            {{ScoreKind::Win, Tile{}, 20, 0}, {ScoreKind::ClosedRon, Tile{}, 10, 0}, {ScoreKind::AllSimples, Tile{}, 0, 1}, {ScoreKind::Dora, Tile{}, 0, 2}}, TotalsOf(30, 3, limit, rules, 2).score);
        ASSERT_GT(breakdown.score, 0);
        const Vector<HeldLine> lines = HeldLines(breakdown, limit, rules);
        EXPECT_EQ(Held(lines, ScoreKind::AllSimples).addedScore, breakdown.score);
        EXPECT_EQ(Held(lines, ScoreKind::Dora).addedScore, breakdown.score - TotalsOf(30, 1, limit, rules).score);
    }

    TEST(ArenaRuleEffectsTest, ALimitHandKeepsItsScoreInsteadOfAnAddedOne) {
        ScoreBreakdown breakdown = BuiltBreakdown({{ScoreKind::AllGreen, Tile{}, 0, 0}}, kLimit);
        breakdown.limitHand = ScoreKind::AllGreen;
        const Vector<HeldLine> lines = HeldLines(breakdown, kLimit, RuleSet{});
        ASSERT_EQ(lines.size(), 1u);
        EXPECT_TRUE(lines[0].limitHand);
        EXPECT_EQ(lines[0].limitScore, kLimit);
        EXPECT_EQ(lines[0].addedScore, 0);

        ScoreLineCounts counts{};
        AddHeldLine(counts, lines[0]);
        EXPECT_TRUE(counts[Of(ScoreKind::AllGreen)].limitHand);
        EXPECT_EQ(counts[Of(ScoreKind::AllGreen)].limitScore, kLimit);
    }

    TEST(ArenaRuleEffectsTest, TheSameRulesTwiceDifferByNothing) {
        const MahjongSettings classic;
        const RuleEffectsResult result = Played(ConfigOf(classic, classic));
        EXPECT_TRUE(result.paired);
        ExpectSameSide(result.a, result.b);
        for (const RuleComparison& comparison : result.metrics) {
            EXPECT_GT(comparison.difference.n, 0u);
            EXPECT_EQ(comparison.difference.mean, 0.0);
            EXPECT_EQ(comparison.difference.half, 0.0);
        }
        for (const RuleComparison& comparison : result.winnersHolding) {
            EXPECT_EQ(comparison.difference.n, static_cast<size_t>(kSeeds));
            EXPECT_EQ(comparison.difference.mean, 0.0);
            EXPECT_EQ(comparison.difference.half, 0.0);
        }
    }

    TEST(ArenaRuleEffectsTest, TheRowsAreTheHandsOfTheArena) {
        const RuleEffectsConfig config = ConfigOf(MahjongSettings{}, SettingsOf("no-calling"));
        const RuleEffectsResult result = Played(config);
        EXPECT_EQ(result.player, String("normal"));
        for (const auto& [side, settings] : {Pair{&result.a, &config.settingsA}, Pair{&result.b, &config.settingsB}}) {
            ASSERT_EQ(side->rows.size(), static_cast<size_t>(kSeeds));
            int64_t won = 0;
            for (int index = 0; index < kSeeds; ++index) {
                const RuleHandRow& row = side->rows[static_cast<size_t>(index)];
                const uint32_t seed = config.first + static_cast<uint32_t>(index);
                const std::expected<HandRecord, String> record = PlayArenaHand(seed, *settings, Tests::FourNormalPlayers());
                ASSERT_TRUE(record.has_value()) << record.error().c_str();
                EXPECT_EQ(row.seed, seed);
                EXPECT_EQ(row.drawn, !IsSeat(record->winner));
                EXPECT_TRUE(row.deltas == record->deltas) << seed;
                int declared = 0;
                int moved = 0;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    declared += record->declared[seat] ? 1 : 0;
                    moved += eastl::max(record->deltas[seat], 0);
                }
                EXPECT_EQ(row.declared, declared) << seed;
                EXPECT_EQ(row.pointsMoved, moved) << seed;
                EXPECT_GT(row.discards, 0) << seed;
                size_t kinds = 0;
                for (const bool held : row.winnerKinds) {
                    kinds += held ? 1 : 0;
                }
                EXPECT_EQ(kinds, record->winKinds.size()) << seed;
                for (const ScoreKind kind : record->winKinds) {
                    EXPECT_TRUE(row.winnerKinds[Of(kind)]) << seed;
                }
                if (!IsSeat(record->winner)) {
                    EXPECT_FALSE(row.winScore.has_value()) << seed;
                    continue;
                }
                ++won;
                ASSERT_TRUE(row.winScore.has_value()) << seed;
                EXPECT_EQ(*row.winScore, record->scores[record->winner]) << seed;
                EXPECT_EQ(row.selfDraw, record->source == WinSource::SelfDraw) << seed;
                size_t loser = 0;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    if (seat != record->winner) {
                        EXPECT_EQ(row.losingScores[loser++], record->scores[seat]) << seed;
                    }
                }
            }
            EXPECT_EQ(side->won, won);
            Vector<int> scores;
            for (const RuleHandRow& row : side->rows) {
                if (row.winScore) {
                    scores.push_back(*row.winScore);
                }
            }
            ASSERT_FALSE(scores.empty());
            eastl::sort(scores.begin(), scores.end());
            // The nearest rank: the smallest score with at least that share of the scores at or below it.
            EXPECT_EQ(side->spread.winScoreMedian, scores[(scores.size() + 1) / 2 - 1]);
            EXPECT_EQ(side->spread.winScoreP90, scores[(9 * scores.size() + 9) / 10 - 1]);
            EXPECT_EQ(side->spread.winScoreMax, scores.back());
            EXPECT_EQ(side->winners[Of(ScoreKind::Win)].holdings, won);
            EXPECT_EQ(side->winners[Of(ScoreKind::WinTileFromWall)].holdings, side->selfDraws);
            EXPECT_EQ(side->losers[Of(ScoreKind::Win)].holdings, 0) << "a losing seat has no winner's line";
            for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
                EXPECT_LE(side->losers[kind].holdings, won * static_cast<int64_t>(kOthersSeats)) << kind;
            }
        }

        // A paired difference is over the seeds that have a value under both rules.
        Vector<double> differences;
        for (size_t index = 0; index < result.a.rows.size(); ++index) {
            if (result.a.rows[index].winScore && result.b.rows[index].winScore) {
                differences.push_back(static_cast<double>(*result.b.rows[index].winScore - *result.a.rows[index].winScore));
            }
        }
        const RuleComparison& score = MetricOf(result, RuleMetric::WinScore);
        EXPECT_EQ(score.a.n, static_cast<size_t>(result.a.won));
        EXPECT_EQ(score.b.n, static_cast<size_t>(result.b.won));
        ExpectSameInterval(score.difference, MeanCi(differences));
    }

    /// East's factor changes who pays what, and no decision of Normal.
    TEST(ArenaRuleEffectsTest, EastsFactorMovesThePointsAndNothingElse) {
        const RuleEffectsResult result = Played(ConfigOf(MahjongSettings{}, SettingsOf("no-east-factor")));
        EXPECT_TRUE(result.paired);
        bool moved = false;
        for (size_t index = 0; index < result.a.rows.size(); ++index) {
            const RuleHandRow& classic = result.a.rows[index];
            const RuleHandRow& plain = result.b.rows[index];
            EXPECT_EQ(classic.drawn, plain.drawn) << classic.seed;
            EXPECT_EQ(classic.discards, plain.discards) << classic.seed;
            EXPECT_TRUE(classic.winScore == plain.winScore) << classic.seed;
            moved = moved || classic.pointsMoved != plain.pointsMoved;
        }
        EXPECT_TRUE(moved);
        EXPECT_LT(MetricOf(result, RuleMetric::PointsMoved).difference.mean, 0.0);
        EXPECT_EQ(MetricOf(result, RuleMetric::WinScore).difference.mean, 0.0);
    }

    TEST(ArenaRuleEffectsTest, OtherTilesAreComparedUnpaired) {
        MahjongSettings flowers;
        flowers.flowers = true;
        EXPECT_FALSE(SameTileSet(MahjongSettings{}, flowers));
        const RuleEffectsResult result = Played(ConfigOf(MahjongSettings{}, flowers));
        EXPECT_FALSE(result.paired);
        const RuleComparison& discards = MetricOf(result, RuleMetric::Discards);
        Vector<double> left;
        Vector<double> right;
        for (size_t index = 0; index < result.a.rows.size(); ++index) {
            left.push_back(result.a.rows[index].discards);
            right.push_back(result.b.rows[index].discards);
        }
        const MeanInterval a = MeanCi(left);
        const MeanInterval b = MeanCi(right);
        ExpectSameInterval(discards.a, a);
        ExpectSameInterval(discards.b, b);
        ASSERT_TRUE(discards.difference.hasInterval);
        EXPECT_NEAR(discards.difference.mean, b.mean - a.mean, kClose);
        EXPECT_NEAR(discards.difference.half, std::sqrt(a.half * a.half + b.half * b.half), kClose);
        EXPECT_GT(result.b.winners[Of(ScoreKind::Bonus)].holdings, 0);

        RuleEffectsConfig one = ConfigOf(MahjongSettings{}, flowers);
        one.count = 1;
        const RuleEffectsResult single = Played(one);
        EXPECT_EQ(MetricOf(single, RuleMetric::Discards).difference.n, 1u);
        EXPECT_FALSE(MetricOf(single, RuleMetric::Discards).difference.hasInterval);
    }

    TEST(ArenaRuleEffectsTest, TheWallWithDoraIsCutElsewhereSoItIsComparedUnpaired) {
        MahjongSettings dora;
        dora.rules.doraWall = true;
        EXPECT_FALSE(SameTileSet(MahjongSettings{}, dora));
        EXPECT_TRUE(SameTileSet(dora, dora));
    }

    TEST(ArenaRuleEffectsTest, ThePresetWithFlowersIsComparedUnpairedAndItsBytesDoNotFollowTheThreads) {
        const MahjongSettings flowers = SettingsOf("classic-flowers");
        EXPECT_FALSE(SameTileSet(MahjongSettings{}, flowers));
        const RuleEffectsResult result = Played(ConfigOf(MahjongSettings{}, flowers));
        EXPECT_FALSE(result.paired);
        EXPECT_EQ(result.a.winners[Of(ScoreKind::Bonus)].holdings, 0);
        EXPECT_GT(result.b.winners[Of(ScoreKind::Bonus)].holdings, 0);
        EXPECT_GT(result.b.winners[Of(ScoreKind::OwnBonus)].holdings + result.b.winners[Of(ScoreKind::RoundBonus)].holdings, 0);

        const String seeds = Format("--seeds={}", kSeeds);
        const String jobs = Format("--jobs={}", kManyJobs);
        for (const bool json : {false, true}) {
            const auto report = [&](StringView threads) {
                Vector<StringView> args{"--compare-rules=classic-flowers", seeds, threads};
                if (json) {
                    args.push_back("--json");
                }
                ArenaCliOutput output;
                EXPECT_EQ(RunArenaCli(Span<const StringView>(args.data(), args.size()), output), kExitOk) << output.err.c_str();
                return output.out;
            };
            const String alone = report("--jobs=1");
            EXPECT_EQ(report(jobs), alone) << json;
            if (!json) {
                EXPECT_NE(alone.find("different tile sets: unpaired"), String::npos) << alone.c_str();
            }
        }
    }

    TEST(ArenaRuleEffectsTest, AnyNumberOfThreadsGivesTheSameResult) {
        RuleEffectsConfig config = ConfigOf(MahjongSettings{}, SettingsOf("no-one-suit"));
        const RuleEffectsResult alone = Played(config);
        config.jobs = kManyJobs;
        const RuleEffectsResult together = Played(config);
        ExpectSameSide(alone.a, together.a);
        ExpectSameSide(alone.b, together.b);
        for (size_t metric = 0; metric < kRuleMetricCount; ++metric) {
            ExpectSameInterval(alone.metrics[metric].difference, together.metrics[metric].difference);
        }
        for (size_t kind = 0; kind < kScoreKindCount; ++kind) {
            ExpectSameInterval(alone.winnersHolding[kind].difference, together.winnersHolding[kind].difference);
        }
        const RuleComparison& won = together.winnersHolding[Of(ScoreKind::Win)];
        EXPECT_NEAR(won.a.mean, kPercent * static_cast<double>(together.a.won) / kSeeds, kClose);
        EXPECT_NEAR(won.b.mean, kPercent * static_cast<double>(together.b.won) / kSeeds, kClose);
    }

    TEST(ArenaRuleEffectsTest, ABadConfigIsRefused) {
        const RuleEffectsConfig good = ConfigOf(MahjongSettings{}, MahjongSettings{});
        EXPECT_TRUE(ValidateRuleEffectsConfig(good).empty());
        Vector<RuleEffectsConfig> bad(6, good);
        bad[0].settingsA.rules.rounding = 0;
        bad[1].settingsB.rules.rounding = 0;
        bad[2].count = 0;
        bad[3].count = kMaxSeeds + 1;
        bad[4].jobs = 0;
        bad[5].first = std::numeric_limits<uint32_t>::max();
        for (size_t index = 0; index < bad.size(); ++index) {
            const std::expected<RuleEffectsResult, String> result = RunRuleEffects(bad[index]);
            ASSERT_FALSE(result.has_value()) << index;
            EXPECT_FALSE(result.error().empty()) << index;
            EXPECT_EQ(result.error(), ValidateRuleEffectsConfig(bad[index])) << index;
        }
    }

}  // namespace BECore::Mahjong::Arena
