#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Arena/ArenaNetCli.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Arena {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr uint32_t kFirstSeed = 4000;
        constexpr int kFewSeeds = 3;
        constexpr int kFewJobs = 3;

        String TinyNetSpec() {
            return Format("{}{}", kNetPlayerPrefix, GoldenNetPath("tiny.bin"));
        }

        NetRowsConfig TinyRows() {
            NetRowsConfig config;
            config.first = kFirstSeed;
            config.count = kFewSeeds;
            config.player = PlayerOfSpec(TinyNetSpec());
            config.others = PlayerOfSpec("easy");
            config.teacher = PlayerOfSpec("8:classicNet=0");
            config.sample = true;
            return config;
        }

        Vector<uint8_t> RowsOf(const NetRowsConfig& config) {
            Vector<uint8_t> all;
            const std::expected<NetRowsResult, String> result = WriteNetRows(config, [&](Span<const uint8_t> bytes) {
                all.insert(all.end(), bytes.begin(), bytes.end());
                return String();
            });
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            EXPECT_EQ(all.size(), kNetRowsHeaderSize + static_cast<size_t>(result.has_value() ? result->rows : 0) * kNetRowSize);
            return all;
        }

        template <typename T>
        T NumberAt(const Vector<uint8_t>& bytes, size_t at) {
            T value{};
            if (at + sizeof(T) <= bytes.size()) {
                std::memcpy(&value, bytes.data() + at, sizeof(T));
            } else {
                ADD_FAILURE() << "no number at " << at;
            }
            return value;
        }

    }  // namespace

    TEST(ArenaNetTest, ANetworkPlaysWholeHandsThatTheRulesAccept) {
        ArenaConfig config;
        config.first = kFirstSeed;
        config.count = kFewSeeds;
        config.focus.push_back(PlayerOfSpec(TinyNetSpec()));
        config.others = PlayerOfSpec(TinyNetSpec());
        const std::expected<ArenaResult, String> result = RunArena(config);
        ASSERT_TRUE(result.has_value()) << result.error().c_str();
        ASSERT_EQ(result->focus.size(), 1U);
        EXPECT_EQ(result->focus.front().focus.hands, kFewSeeds * kSeatCount);
        config.settings = HongKongSettings();
        EXPECT_TRUE(RunArena(config).has_value()) << "under other rules too, though it never learned them";
    }

    TEST(ArenaNetTest, TheRowsAreTheSameBytesWithAnyThreads) {
        NetRowsConfig config = TinyRows();
        const Vector<uint8_t> one = RowsOf(config);
        config.jobs = kFewJobs;
        EXPECT_EQ(one, RowsOf(config));
        ASSERT_GT(one.size(), kNetRowsHeaderSize);
        EXPECT_EQ(std::memcmp(one.data(), kNetRowsMagic.data(), kNetRowsMagic.size()), 0);
        EXPECT_EQ(NumberAt<uint32_t>(one, kNetRowsHeaderSize - sizeof(uint32_t)), kNetRowSize);
    }

    TEST(ArenaNetTest, ARowHoldsListedActionsAndThePointsOfItsHand) {
        const Vector<uint8_t> bytes = RowsOf(TinyRows());
        Map<Pair<uint32_t, uint8_t>, int32_t> points;
        for (size_t row = kNetRowsHeaderSize; row + kNetRowSize <= bytes.size(); row += kNetRowSize) {
            const size_t mask = row + kNetPlaneCount * kKindCount + kNetScalarCount;
            const auto listed = [&](uint8_t action) { return action < kNetActionCount && (bytes[mask + action / 8] >> (action % 8) & 1) != 0; };
            EXPECT_TRUE(listed(bytes[mask + kNetMaskSize])) << "the teacher's";
            EXPECT_TRUE(listed(bytes[mask + kNetMaskSize + 1])) << "the played one";
            const uint8_t seat = bytes[mask + kNetMaskSize + 2];
            EXPECT_LT(seat, kSeatCount);
            EXPECT_LE(NumberAt<float>(bytes, row + kNetRowNumbers), 0.0F) << "the logarithm of a chance";
            const int32_t won = NumberAt<int32_t>(bytes, row + kNetRowNumbers + sizeof(float));
            const uint32_t seed = NumberAt<uint32_t>(bytes, row + kNetRowNumbers + sizeof(float) + sizeof(int32_t));
            EXPECT_GE(seed, kFirstSeed);
            EXPECT_LT(seed, kFirstSeed + kFewSeeds);
            EXPECT_EQ(points.try_emplace({seed, seat}, won).first->second, won) << "one hand, one result";
        }
        EXPECT_EQ(points.size(), static_cast<size_t>(kFewSeeds * kSeatCount));
    }

    TEST(ArenaNetTest, TheProgramRefusesWhatItCannotDo) {
        const auto refused = [](std::initializer_list<StringView> args) {
            const Vector<StringView> list(args.begin(), args.end());
            return !ParseNetArgs(list).has_value();
        };
        EXPECT_FALSE(refused({"--out=x"}));
        EXPECT_TRUE(refused({})) << "no file to write";
        EXPECT_TRUE(refused({"--out=x", "--player=random"}));
        EXPECT_TRUE(refused({"--out=x", "--teacher=oracle-defence"}));
        EXPECT_TRUE(refused({"--out=x", "--sample"})) << "a level has no chances";
        EXPECT_TRUE(refused({"--out=x", "--evaluate=y"})) << "no network to ask";
        EXPECT_TRUE(refused({"--out=x", "--pack"})) << "no network to pack";
        const String netOption = Format("--player={}", TinyNetSpec());
        EXPECT_FALSE(refused({"--out=x", netOption, "--pack"}));
        EXPECT_TRUE(refused({"--out=x", netOption, "--pack", "--evaluate=y"})) << "two runs at once";
        EXPECT_TRUE(refused({"--out=x", "--seeds=0"}));
        EXPECT_FALSE(ParseArenaPlayer("net:no/such/file.bin").has_value());
    }

    TEST(ArenaNetTest, TheProgramWritesThePackedNetwork) {
        const BECore::Tests::TestTempFolder folder("ArenaNetPack");
        // A folder that is not there yet
        const String path = folder.PathOf("packed/tiny.bin");
        const String outOption = Format("--out={}", path);
        const String netOption = Format("--player={}", TinyNetSpec());
        const Vector<StringView> pack{StringView(outOption), StringView(netOption), "--pack"};
        ArenaCliOutput output;
        ASSERT_EQ(RunNetCli(pack, output), kExitOk) << output.err.c_str();
        EXPECT_EQ(BECore::Tests::ReadFileBytes(path), BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.packed.bin")));
    }

    TEST(ArenaNetTest, TheProgramGivesTheOutputsOfTheRowsItWrote) {
        const BECore::Tests::TestTempFolder folder("ArenaNet");
        const String rowsPath = folder.PathOf("some.rows");
        const String outPath = folder.PathOf("some.out");
        ArenaCliOutput output;
        const String rowsOption = Format("--out={}", rowsPath);
        const Vector<StringView> write{StringView(rowsOption), "--player=easy", "--all-seats", "--seeds=1"};
        ASSERT_EQ(RunNetCli(write, output), kExitOk) << output.err.c_str();
        const String outOption = Format("--out={}", outPath);
        const String netOption = Format("--player={}", TinyNetSpec());
        const String evaluateOption = Format("--evaluate={}", rowsPath);
        const Vector<StringView> evaluate{StringView(outOption), StringView(netOption), StringView(evaluateOption)};
        ASSERT_EQ(RunNetCli(evaluate, output), kExitOk) << output.err.c_str();
        const size_t rows = (BECore::Tests::ReadFileBytes(rowsPath).size() - kNetRowsHeaderSize) / kNetRowSize;
        EXPECT_GT(rows, 0U);
        EXPECT_EQ(BECore::Tests::ReadFileBytes(outPath).size(), rows * sizeof(NetOutput));
    }

}  // namespace BECore::Mahjong::Arena
