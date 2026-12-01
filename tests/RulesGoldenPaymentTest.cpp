#include <Mahjong/Game/MahjongSettings.h>
#include <tests/RulesGoldenSupport.h>

// The record of the payments (`golden/rules/payments.txt`) and of what the readers of the rules answer about a tile
// (`golden/rules/readers.txt`): whether its pung is worth a double to a seat, and how the table marks it.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kPaymentsFile = "payments.txt";
        constexpr const char* kReadersFile = "readers.txt";

        /// The scores of the four seats: nothing, equal ones, a winner below a loser, the largest limit.
        constexpr Array<SeatScores, 16> kScores = {{
            {0, 0, 0, 0},
            {10, 10, 10, 10},
            {100, 100, 100, 100},
            {500, 500, 500, 500},
            {10, 20, 30, 40},
            {40, 30, 20, 10},
            {0, 500, 250, 10},
            {20, 0, 0, 0},
            {0, 0, 0, 500},
            {300, 300, 10, 300},
            {7, 13, 0, 1},
            {130, 40, 500, 40},
            {kMaxLimit, 0, 0, 0},
            {0, kMaxLimit, kMaxLimit, kMaxLimit},
            {kMaxLimit, kMaxLimit, kMaxLimit, kMaxLimit},
            {10, kMaxLimit, 0, kMaxLimit - 10},
        }};

        [[nodiscard]] String SeatText(Seat seat) {
            return IsSeat(seat) ? Format("{}", seat) : String("-");
        }

        /// The block of a rule set: a line per score list, winner (the drawn hand first) and East. Rule sets under which East pays the
        /// same multiple share their block, so its lines name the multiple.
        [[nodiscard]] String PaymentLines(const RulePreset& rules) {
            String text;
            for (size_t index = 0; index < kScores.size(); ++index) {
                const SeatScores& scores = kScores[index];
                for (Seat winner = kNoSeat; winner < kSeatCount; ++winner) {
                    for (Seat east = 0; east < kSeatCount; ++east) {
                        const SeatScores change = GoldenSettle(scores, winner, east, rules);
                        AppendFormat(text, "x{}/s{:02}/w{}/e{} scores={},{},{},{} change={},{},{},{}\n", GoldenEastMultiple(rules), index, SeatText(winner), east, scores[0], scores[1], scores[2],
                                     scores[3], change[0], change[1], change[2], change[3]);
                    }
                }
            }
            return text;
        }

        /// A line per pair of winds: the tiles whose pung doubles for such a seat, and the tiles the table marks, each with its mark.
        [[nodiscard]] String ReaderLines(const char* set) {
            const RulePreset& rules = GoldenPreset(set);
            String text;
            for (const Wind seat : EnumUtils<Wind>::Values()) {
                for (const Wind round : EnumUtils<Wind>::Values()) {
                    String values;
                    String marks;
                    for (uint8_t id = 0; id < kTileIdCount; ++id) {
                        const Tile tile{id};
                        if (GoldenIsValueTile(tile, seat, round, rules)) {
                            AppendFormat(values, "{}{}", values.empty() ? "" : ",", ToString(tile));
                        }
                        if (const WindMark mark = GoldenWindMark(tile, seat, round, rules); mark != WindMark::None) {
                            AppendFormat(marks, "{}{}:{}", marks.empty() ? "" : ",", ToString(tile), EnumUtils<WindMark>::ToString(mark));
                        }
                    }
                    AppendFormat(text, "{}/{}/{} value={} marks={}\n", set, EnumUtils<Wind>::ToString(seat), EnumUtils<Wind>::ToString(round), values.empty() ? "-" : values.c_str(),
                                 marks.empty() ? "-" : marks.c_str());
                }
            }
            return text;
        }

        /// The line that holds which multiple East pays under a rule set, and so which block is its own.
        [[nodiscard]] String MultipleLine(const char* set) {
            return Format("set/{} x{}\n", set, GoldenEastMultiple(GoldenPreset(set)));
        }

        /// A line per rule set with its multiple, then a block per multiple.
        [[nodiscard]] String PaymentsText() {
            Vector<int> written;
            String text;
            for (const char* const set : kGoldenRuleSets) {
                text += MultipleLine(set);
            }
            for (const char* const set : kGoldenRuleSets) {
                const RulePreset& rules = GoldenPreset(set);
                if (eastl::find(written.begin(), written.end(), GoldenEastMultiple(rules)) == written.end()) {
                    written.push_back(GoldenEastMultiple(rules));
                    text += PaymentLines(rules);
                }
            }
            return text;
        }

    }  // namespace

    TEST(RulesGoldenPaymentTest, EveryRuleSetPaysAsStored) {
        const String file = ReadGoldenRules(kPaymentsFile);
        for (const char* const set : kGoldenRuleSets) {
            const RulePreset& rules = GoldenPreset(set);
            ASSERT_TRUE(SameGoldenText("payments", set, GoldenLinesBeginning(file, Format("set/{} ", set)), MultipleLine(set)));
            ASSERT_TRUE(SameGoldenText("payments", set, GoldenLinesBeginning(file, Format("x{}/", GoldenEastMultiple(rules))), PaymentLines(rules)));
        }
        EXPECT_TRUE(SameGoldenText("payments", "all", file, PaymentsText())) << "the file holds those lines and blocks and no other line";
    }

    TEST(RulesGoldenPaymentTest, TheReadersAnswerAsStored) {
        const String file = ReadGoldenRules(kReadersFile);
        String whole;
        for (const char* const set : kGoldenRuleSets) {
            const String actual = ReaderLines(set);
            ASSERT_TRUE(SameGoldenText("readers", set, GoldenLinesBeginning(file, Format("{}/", set)), actual));
            whole += actual;
        }
        EXPECT_TRUE(SameGoldenText("readers", "all", file, whole)) << "the file holds the rule sets and no other line";
    }

    TEST(RulesGoldenPaymentTest, DISABLED_WritePayments) {
        WriteGoldenRules(kPaymentsFile, PaymentsText());
    }

    TEST(RulesGoldenPaymentTest, DISABLED_WriteReaders) {
        String text;
        for (const char* const set : kGoldenRuleSets) {
            text += ReaderLines(set);
        }
        WriteGoldenRules(kReadersFile, text);
    }

}  // namespace BECore::Mahjong::Tests
