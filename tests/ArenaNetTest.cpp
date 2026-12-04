#include <BECore/File/File.h>
#include <Common/TempPath.h>
#include <Mahjong/Arena/ArenaNet.h>
#include <Mahjong/Arena/ArenaNetCli.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/HintsTestSupport.h>
#include <tests/ScoreTestSupport.h>

namespace BECore::Mahjong::Arena {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr uint32_t kFirstSeed = 4000;
        constexpr int kFewSeeds = 3;
        constexpr int kFewJobs = 3;
        constexpr int kGoldenInputs = 16;

        String GoldenNetPath(StringView file) {
            return String((Path(__FILE__).Parent() / "golden" / "net" / file).View());
        }

        Vector<uint8_t> BytesOf(StringView path) {
            std::expected<Vector<uint8_t>, String> bytes = ReadFileBytes(path);
            EXPECT_TRUE(bytes.has_value()) << (bytes.has_value() ? "" : bytes.error().c_str());
            return bytes.value_or(Vector<uint8_t>{});
        }

        String TinyNetSpec() {
            return Format("{}{}", kNetPlayerPrefix, GoldenNetPath("tiny.bin"));
        }

        /// `made_inputs` of `tools/net/golden.py`.
        NetInput MadeInput(int index) {
            NetInput input;
            const auto number = [&](size_t place) {
                const size_t at = static_cast<size_t>(index) * 31 + place * 7;
                return static_cast<uint8_t>(at % 11 * (at % 3));
            };
            for (size_t place = 0; place < input.planes.size(); ++place) {
                input.planes[place] = number(place);
            }
            for (size_t place = 0; place < input.scalars.size(); ++place) {
                input.scalars[place] = number(input.planes.size() + place);
            }
            return input;
        }

        NetRowsConfig TinyRows() {
            NetRowsConfig config;
            config.first = kFirstSeed;
            config.count = kFewSeeds;
            config.player = PlayerOfSpec(TinyNetSpec());
            config.others = PlayerOfSpec("easy");
            config.teacher = PlayerOfSpec("8");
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

    TEST(ArenaNetTest, TheOutputsAreThoseOfThePythonReferenceBitForBit) {
        const std::expected<IntrusivePtr<const ArenaNet>, String> net = ArenaNet::Read(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        const Vector<uint8_t> expected = BytesOf(GoldenNetPath("tiny.out"));
        ASSERT_EQ(expected.size(), kGoldenInputs * sizeof(NetOutput));
        for (int index = 0; index < kGoldenInputs; ++index) {
            const NetOutput output = (*net)->Evaluate(MadeInput(index));
            EXPECT_EQ(std::memcmp(output.data(), expected.data() + static_cast<size_t>(index) * sizeof(NetOutput), sizeof(NetOutput)), 0) << "input " << index;
        }
    }

    TEST(ArenaNetTest, AFileThatIsNoNetworkOfThisGameIsRefused) {
        const Vector<uint8_t> good = BytesOf(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(ArenaNet::Parse(good).has_value());

        EXPECT_FALSE(ArenaNet::Parse({}).has_value());
        Vector<uint8_t> changed = good;
        changed.pop_back();
        EXPECT_FALSE(ArenaNet::Parse(changed).has_value()) << "a cut file";
        changed = good;
        changed.push_back(0);
        EXPECT_FALSE(ArenaNet::Parse(changed).has_value()) << "a byte too many";
        changed = good;
        changed[kNetFileMagic.size()] = kNetInputVersion + 1;
        EXPECT_FALSE(ArenaNet::Parse(changed).has_value()) << "another input";
        changed = good;
        // The biases end the file: the last one at its largest leaves no room for the sum.
        const int32_t large = std::numeric_limits<int32_t>::max();
        std::memcpy(changed.data() + changed.size() - sizeof(large), &large, sizeof(large));
        EXPECT_FALSE(ArenaNet::Parse(changed).has_value()) << "a sum that could overflow";
        EXPECT_FALSE(ParseArenaPlayer("net:no/such/file.bin").has_value());
    }

    TEST(ArenaNetTest, TheInputSaysWhatTheViewHolds) {
        const TableView view = ChowAndPungWindow();
        const NetInput input = MakeNetInput(view);
        EXPECT_EQ(input.At(NetPlane::OwnConcealed, T("5p")), 2);
        EXPECT_EQ(input.At(NetPlane::OwnConcealed, T("4p")), 1);
        EXPECT_EQ(input.At(NetPlane::Pending, T("5p")), 1);
        EXPECT_EQ(input.At(NetPlane::Unseen, T("5p")), 1);
        EXPECT_EQ(input.At(NetPlane::Unseen, T("Ew")), kCopiesPerTile);
        // East, three seats after South, has thrown the 5p.
        EXPECT_EQ(input.At(NetPlane::Other3Discards, T("5p")), 1);
        EXPECT_EQ(input.At(NetScalar::From), 3);
        EXPECT_EQ(input.At(NetScalar::Phase), static_cast<uint8_t>(Phase::Claim));
        EXPECT_EQ(input.At(NetScalar::Live), view.liveCount);
        EXPECT_GT(input.At(NetScalar::PungShanten), 0);
        EXPECT_GT(input.At(NetScalar::ChowMiddleShanten), 0) << "4p 6p around the 5p";
        EXPECT_EQ(input.At(NetScalar::KongShanten), 0) << "not listed";

        const TableView turn = MeasuredTurn();
        const NetInput own = MakeNetInput(turn);
        EXPECT_EQ(own.At(NetScalar::From), 0);
        bool best = false;
        for (uint8_t kind = 0; kind < kKindCount; ++kind) {
            EXPECT_EQ(own.At(NetPlane::DiscardShanten, Tile{kind}) > 0, own.At(NetPlane::OwnConcealed, Tile{kind}) > 0) << static_cast<int>(kind);
            best = best || own.At(NetPlane::DiscardShanten, Tile{kind}) == 1;
        }
        EXPECT_TRUE(best);
    }

    TEST(ArenaNetTest, TilesNobodyShowsTheSeatDoNotReachTheInput) {
        const HandModel model = SwappedOthersModel(false);
        const HandModel swapped = SwappedOthersModel(true);
        ASSERT_FALSE(model.GetHand(kSeat1) == swapped.GetHand(kSeat1));
        EXPECT_EQ(MakeNetInput(MakeTableView(model, kSeat0)), MakeNetInput(MakeTableView(swapped, kSeat0)));
    }

    TEST(ArenaNetTest, EveryListedActionHasAnOutputOfItsOwn) {
        const HandObserver observer = [](const HandModel& hand, Seat actor) {
            if (!IsSeat(actor)) {
                return;
            }
            const TableView view = MakeTableView(hand, actor);
            Set<int> seen;
            for (const HandAction& action : view.legal) {
                const int index = NetActionIndex(view, action);
                EXPECT_GE(index, 0);
                EXPECT_LT(index, kNetActionCount);
                EXPECT_TRUE(seen.insert(index).second) << index;
            }
        };
        for (int seed = 0; seed < kFewSeeds * 4; ++seed) {
            ASSERT_TRUE(PlayArenaHand(kFirstSeed + static_cast<uint32_t>(seed), MahjongSettings{}, FourNormalPlayers(), false, nullptr, &observer).has_value());
        }
    }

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
        EXPECT_TRUE(refused({"--out=x", "--seeds=0"}));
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
        const size_t rows = (BytesOf(rowsPath).size() - kNetRowsHeaderSize) / kNetRowSize;
        EXPECT_GT(rows, 0U);
        EXPECT_EQ(BytesOf(outPath).size(), rows * sizeof(NetOutput));
    }

}  // namespace BECore::Mahjong::Arena
