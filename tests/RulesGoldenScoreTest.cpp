#include <EASTL/sort.h>
#include <tests/RulesGoldenSupport.h>

// The record of the score breakdowns: `golden/rules/score_inputs.txt`, a fixed list of hands, and `golden/rules/scores/`, what each of
// them scores: the whole text under the classic, under every other rule set the lines that differ from the classic's.
namespace BECore::Mahjong::Tests {

    using BECore::Tests::At;

    namespace {

        constexpr const char* kRecord = "score breakdowns";

        struct LimitSet {
            const char* set;
            ScoreKind off;
        };

        constexpr Array<LimitSet, 12> kOneLimitOff = {{
            {"no-concealed-pungs-one-suit", ScoreKind::ConcealedPungsOneSuit},
            {"no-honours-only", ScoreKind::HonoursOnly},
            {"no-terminals-only", ScoreKind::TerminalsOnly},
            {"no-all-green", ScoreKind::AllGreen},
            {"no-seven-pairs-honours", ScoreKind::SevenPairsHonours},
            {"no-seven-pairs-one-suit", ScoreKind::SevenPairsOneSuit},
            {"no-big-three-dragons", ScoreKind::BigThreeDragons},
            {"no-big-four-winds", ScoreKind::BigFourWinds},
            {"no-four-kongs", ScoreKind::FourKongs},
            {"no-thirteen-orphans", ScoreKind::ThirteenOrphans},
            {"no-last-tile-one-dot", ScoreKind::LastTileOneDot},
            {"no-loose-tile-five-dots", ScoreKind::LooseTileFiveDots},
        }};

        /// The rule sets that change the tile set, the procedure of a hand or the payments only: no hand scores otherwise under them.
        constexpr Array<const char*, 12> kScoreAsTheClassic = {"classic", "classic-flowers",   "no-calling", "no-east-factor",    "no-chow", "no-robbing",
                                                               "min-30",  "min-30-no-calling", "min-60",     "min-60-no-calling", "min-300", "min-300-no-calling"};

        [[nodiscard]] bool IsLimitKind(ScoreKind kind) {
            return eastl::any_of(kOneLimitOff.begin(), kOneLimitOff.end(), [kind](const LimitSet& limit) { return limit.off == kind; });
        }

        [[nodiscard]] Vector<GoldenInput> ReadScoreInputs() {
            Vector<GoldenInput> inputs;
            const String text = ReadGoldenRules("score_inputs.txt");
            for (const StringView line : GoldenLinesOf(text)) {
                Optional<GoldenInput> input = ParseGoldenInput(line);
                if (!input) {
                    ADD_FAILURE() << "not a score input: " << String(line).c_str();
                    continue;
                }
                inputs.push_back(eastl::move(*input));
            }
            EXPECT_FALSE(inputs.empty());
            return inputs;
        }

        [[nodiscard]] String ScoresFile(StringView set) {
            return Format("scores/{}.txt", set);
        }

        /// The stored breakdown of every input under `set`, in the order of the inputs: the classic's line unless the set's file has one.
        /// A line of the set's file that equals the classic's, names no input or is out of the inputs' order fails.
        [[nodiscard]] Vector<String> StoredBreakdowns(const Vector<GoldenInput>& inputs, StringView set) {
            const String classicText = ReadGoldenRules(ScoresFile("classic"));
            const Vector<StringView> classic = GoldenLinesOf(classicText);
            EXPECT_EQ(classic.size(), inputs.size()) << "the classic file has a line per input";
            Vector<String> stored;
            for (size_t index = 0; index < inputs.size() && index < classic.size(); ++index) {
                EXPECT_EQ(GoldenCaseOf(classic[index]), StringView(inputs[index].id)) << "classic, line " << index + 1;
                stored.push_back(String(classic[index]));
            }
            if (set == "classic") {
                return stored;
            }
            const String text = ReadGoldenRules(ScoresFile(set));
            size_t at = 0;
            for (const StringView line : GoldenLinesOf(text)) {
                while (at < stored.size() && StringView(inputs[at].id) != GoldenCaseOf(line)) {
                    ++at;
                }
                if (at == stored.size()) {
                    ADD_FAILURE() << String(set).c_str() << ": no input, or out of order: " << String(line).c_str();
                    break;
                }
                EXPECT_NE(line, StringView(stored[at])) << String(set).c_str() << ": the line equals the classic's";
                stored[at] = String(line);
                ++at;
            }
            return stored;
        }

        /// What the coverage reads of a stored line.
        struct StoredScore {
            int raw = 0;
            int score = 0;
            Vector<ScoreKind> kinds;
        };

        [[nodiscard]] StoredScore ReadStored(StringView line) {
            StoredScore read;
            while (!line.empty()) {
                const size_t end = line.find(' ');
                const StringView word = line.substr(0, end);
                line.remove_prefix(end == StringView::npos ? line.size() : end + 1);
                if (word.starts_with("raw=")) {
                    read.raw = Tools::ParseWhole<int>(word.substr(4)).value_or(-1);
                } else if (word.starts_with("score=")) {
                    read.score = Tools::ParseWhole<int>(word.substr(6)).value_or(-1);
                } else if (const size_t slash = word.find('/'); slash != StringView::npos) {
                    const Optional<ScoreKind> kind = EnumUtils<ScoreKind>::Cast(word.substr(0, slash));
                    EXPECT_TRUE(kind.has_value()) << String(word).c_str();
                    if (kind) {
                        read.kinds.push_back(*kind);
                    }
                }
            }
            return read;
        }

        using KindSet = Array<bool, EnumUtils<ScoreKind>::Count()>;

        [[nodiscard]] KindSet KindsOf(const Vector<GoldenInput>& inputs, StringView set) {
            KindSet seen{};
            for (const String& line : StoredBreakdowns(inputs, set)) {
                for (const ScoreKind kind : ReadStored(line).kinds) {
                    seen[static_cast<size_t>(kind)] = true;
                }
            }
            return seen;
        }

        class RulesGoldenScoreRecord : public ::testing::TestWithParam<const char*> {};

    }  // namespace

    TEST(RulesGoldenScoreTest, TheInputsRoundTrip) {
        const String text = ReadGoldenRules("score_inputs.txt");
        Vector<String> ids;
        for (const StringView line : GoldenLinesOf(text)) {
            const Optional<GoldenInput> input = ParseGoldenInput(line);
            ASSERT_TRUE(input.has_value()) << String(line).c_str();
            ASSERT_TRUE(SameGoldenLine("score inputs", "none", input->id, line, GoldenInputText(input->id, input->input)));
            ids.push_back(input->id);
        }
        eastl::sort(ids.begin(), ids.end());
        EXPECT_EQ(eastl::adjacent_find(ids.begin(), ids.end()), ids.end()) << "an id twice";
    }

    TEST_P(RulesGoldenScoreRecord, EveryInputScoresAsStored) {
        const char* const set = GetParam();
        const Vector<GoldenInput> inputs = ReadScoreInputs();
        const Vector<String> stored = StoredBreakdowns(inputs, set);
        ASSERT_EQ(stored.size(), inputs.size());
        const RulePreset& rules = GoldenPreset(set);
        for (size_t index = 0; index < inputs.size(); ++index) {
            const String actual = GoldenBreakdownText(inputs[index].id, GoldenScore(inputs[index].input, rules));
            ASSERT_TRUE(SameGoldenLine(kRecord, set, inputs[index].id, stored[index], actual));
        }
    }

    INSTANTIATE_TEST_SUITE_P(RulesGoldenScoreSets, RulesGoldenScoreRecord, ::testing::ValuesIn(kGoldenRuleSets), [](const ::testing::TestParamInfo<const char*>& info) {
        std::string name(info.param);  //-NoStd: a gtest test name
        eastl::replace(name.begin(), name.end(), '-', '_');
        return name;
    });

    TEST(RulesGoldenScoreTest, EveryKindOccursUnderTheClassic) {
        const KindSet seen = KindsOf(ReadScoreInputs(), "classic");
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            EXPECT_TRUE(seen[static_cast<size_t>(kind)]) << Format("{}", EnumUtils<ScoreKind>::ToString(kind)).c_str();
        }
    }

    TEST(RulesGoldenScoreTest, ALimitHandThatIsOffNeverScoresAndEveryOtherKindDoes) {
        const Vector<GoldenInput> inputs = ReadScoreInputs();
        for (const LimitSet& limit : kOneLimitOff) {
            const KindSet seen = KindsOf(inputs, limit.set);
            for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
                EXPECT_EQ(seen[static_cast<size_t>(kind)], kind != limit.off) << limit.set << ": " << Format("{}", EnumUtils<ScoreKind>::ToString(kind)).c_str();
            }
        }
    }

    TEST(RulesGoldenScoreTest, WithEveryLimitHandOffNoneScores) {
        const KindSet seen = KindsOf(ReadScoreInputs(), "no-limits");
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            EXPECT_EQ(seen[static_cast<size_t>(kind)], !IsLimitKind(kind)) << Format("{}", EnumUtils<ScoreKind>::ToString(kind)).c_str();
        }
    }

    TEST(RulesGoldenScoreTest, WhereNothingIsWorthAnythingOnlyLimitHandsAreWritten) {
        const KindSet seen = KindsOf(ReadScoreInputs(), "zeroed");
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            EXPECT_EQ(seen[static_cast<size_t>(kind)], IsLimitKind(kind)) << Format("{}", EnumUtils<ScoreKind>::ToString(kind)).c_str();
        }
    }

    // `no-chow`, `no-robbing`, `no-calling`, `no-east-factor`, `classic-flowers` and the minimum sets change what may be played or paid,
    // never what a hand scores, so they differ in no input; every other set has to show somewhere.
    TEST(RulesGoldenScoreTest, EverySetThatChangesAScoreDiffersFromTheClassic) {
        const Vector<GoldenInput> inputs = ReadScoreInputs();
        const Vector<String> classic = StoredBreakdowns(inputs, "classic");
        for (const char* const set : kGoldenRuleSets) {
            const bool same = eastl::any_of(kScoreAsTheClassic.begin(), kScoreAsTheClassic.end(), [set](const char* other) { return StringView(set) == other; });
            EXPECT_EQ(StoredBreakdowns(inputs, set) == classic, same) << set;
        }
    }

    TEST(RulesGoldenScoreTest, TheMovedAndTheHugeRulesSaturateAndCap) {
        const Vector<GoldenInput> inputs = ReadScoreInputs();
        for (const char* const set : {"moved", "huge"}) {
            const Vector<String> stored = StoredBreakdowns(inputs, set);
            int saturated = 0;
            int capped = 0;
            int below = 0;
            for (const String& line : stored) {
                const StoredScore read = ReadStored(line);
                saturated += read.raw == std::numeric_limits<int>::max() ? 1 : 0;
                capped += read.score < read.raw ? 1 : 0;
                below += read.raw > 0 && read.score >= read.raw ? 1 : 0;
            }
            EXPECT_GT(saturated, 0) << set;
            EXPECT_GT(capped, 0) << set;
            EXPECT_GT(below, 0) << set;
        }
    }

    TEST(RulesGoldenScoreTest, DISABLED_WriteScoreBreakdowns) {
        const Vector<GoldenInput> inputs = ReadScoreInputs();
        Vector<String> classic;
        for (const char* const set : kGoldenRuleSets) {
            const RulePreset& rules = GoldenPreset(set);
            const bool whole = classic.empty();
            String text;
            for (size_t index = 0; index < inputs.size(); ++index) {
                const String line = GoldenBreakdownText(inputs[index].id, GoldenScore(inputs[index].input, rules));
                if (whole || line != At(classic, index)) {
                    text += line;
                    text += '\n';
                }
                if (whole) {
                    classic.push_back(line);
                }
            }
            WriteGoldenRules(ScoresFile(set), text);
        }
    }

}  // namespace BECore::Mahjong::Tests
