#include <Common/EngineEnvironment.h>
#include <Mahjong/Game/TableSession.h>
#include <Mahjong/MatchLogJson.h>
#include <gtest/gtest.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/SessionTestSupport.h>

/**
 * The classic rules, byte for byte: whole matches of computers, as their log writes them. A change that moves a value here changes how
 * the classic plays or scores, and the match logs that players have stop replaying: fix the change, not the value.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
        constexpr uint64_t kFnvPrime = 1099511628211ULL;

        struct GoldenMatch {
            uint32_t seed;
            /// The players of the match: Normal and the Easy of before the scale of even steps, which the hashes were made with.
            SeatProfiles profiles;
            bool flowers;
            /// Not part of the proof, which is the hash: it says at a glance whether the play itself moved.
            SeatScores scores;
            uint64_t hash;
        };

        constexpr const LevelProfile* kEasy = &kEasyProfile;
        constexpr const LevelProfile* kNormal = &kNormalProfile;

        constexpr GoldenMatch kMatches[] = {
            {2101, {kNormal, kNormal, kNormal, kNormal}, false, {2270, 1870, 2000, 1860}, 15732622403817755058ULL},
            {2102, {kEasy, kEasy, kEasy, kEasy}, false, {2000, 1310, 1820, 2870}, 7844219453988369239ULL},
            {2103, {kNormal, kEasy, kNormal, kEasy}, true, {1920, 1310, 4400, 370}, 6031260522662102898ULL},
        };

        /// FNV-1a, 64 bit, over the lines of every event but `Start`, whose format version is not a matter of the rules.
        uint64_t HashOfPlay(const Vector<MatchLogEvent>& events) {
            String lines;
            for (const MatchLogEvent& event : events) {
                if (event.kind != MatchLogKind::Start) {
                    AppendEventLine(lines, event, EventBreakdowns::Keep);
                }
            }
            uint64_t hash = kFnvOffset;
            for (const char c : lines) {
                hash ^= static_cast<uint8_t>(c);
                hash *= kFnvPrime;
            }
            return hash;
        }

        class RuleSetClassicGoldenTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }
        };

    }  // namespace

    TEST_F(RuleSetClassicGoldenTest, WholeMatchesKeepEveryLineOfTheirLog) {
        for (const GoldenMatch& golden : kMatches) {
            MahjongSettings settings;
            settings.flowers = golden.flowers;
            Match match;
            TableSession session(match);
            MatchLog log;
            session.SetLogSink(&log);
            ASSERT_TRUE(session.StartMatch(settings, golden.seed, kAllComputers, UniformLevels(kDefaultLevel), golden.profiles).has_value()) << "seed " << golden.seed;
            ASSERT_TRUE(PlayOutMatch(session)) << "seed " << golden.seed;

            EXPECT_EQ(match.Scores(), golden.scores) << "seed " << golden.seed << ": " << match.Scores()[0] << ", " << match.Scores()[1] << ", " << match.Scores()[2] << ", " << match.Scores()[3];
            EXPECT_EQ(HashOfPlay(log.Events()), golden.hash) << "seed " << golden.seed << ", " << log.Events().size() << " events";
        }
    }

}  // namespace BECore::Mahjong::Tests
