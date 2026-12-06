#include <Common/TestFiles.h>
#include <Mahjong/Game/ComputerNet.h>
#include <Mahjong/Game/ComputerNetShipped.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/HintsTestSupport.h>

namespace BECore::Mahjong {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr uint32_t kFirstSeed = 4000;
        constexpr int kPlayedSeeds = 12;
        constexpr int kGoldenInputs = 16;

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

        void ExpectTheGoldenOutputs(StringView netFile, StringView outputsFile) {
            const std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Read(GoldenNetPath(netFile));
            ASSERT_TRUE(net.has_value()) << net.error().c_str();
            const Vector<uint8_t> expected = BECore::Tests::ReadFileBytes(GoldenNetPath(outputsFile));
            ASSERT_EQ(expected.size(), kGoldenInputs * sizeof(NetOutput));
            for (int index = 0; index < kGoldenInputs; ++index) {
                const NetOutput output = (*net)->Evaluate(MadeInput(index));
                EXPECT_EQ(std::memcmp(output.data(), expected.data() + static_cast<size_t>(index) * sizeof(NetOutput), sizeof(NetOutput)), 0) << "input " << index;
            }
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

        template <typename T>
        void SetNumberAt(Vector<uint8_t>& bytes, size_t at, T value) {
            ASSERT_LE(at + sizeof(T), bytes.size());
            std::memcpy(bytes.data() + at, &value, sizeof(T));
        }

        /// Rows of weights of one length with the biases behind them, as both forms of a file lay a layer out.
        struct WeightRows {
            size_t rows = 0;
            size_t length = 0;
            size_t biases = 0;
        };

        /// Where the first row begins: the magic, seven numbers and the feature pairs, from the header of `bytes`.
        struct FileShape {
            size_t weights = 0;
            Vector<WeightRows> layers;
        };

        FileShape ShapeOf(const Vector<uint8_t>& bytes) {
            const auto number = [&bytes](size_t index) { return static_cast<size_t>(NumberAt<uint32_t>(bytes, kNetFileMagic.size() + index * sizeof(uint32_t))); };
            const size_t actions = number(2);
            const size_t features = number(3);
            const size_t width = number(4);
            const size_t inner = number(5);
            FileShape shape;
            shape.weights = kNetFileMagic.size() + 7 * sizeof(uint32_t) + features * 2 * sizeof(uint16_t);
            shape.layers.push_back({features, width, width});
            for (size_t block = 0; block < number(6); ++block) {
                shape.layers.push_back({inner, width, inner});
                shape.layers.push_back({width, inner, width});
            }
            shape.layers.push_back({actions, width, actions});
            return shape;
        }

    }  // namespace

    TEST(ComputerNetTest, TheOutputsAreThoseOfThePythonReferenceBitForBit) {
        ExpectTheGoldenOutputs("tiny.bin", "tiny.out");
        ExpectTheGoldenOutputs("tiny.packed.bin", "tiny.packed.out");
    }

    TEST(ComputerNetTest, PackingGivesTheBytesOfThePythonReference) {
        const std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Read(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        const std::expected<Vector<uint8_t>, String> packed = (*net)->Pack();
        ASSERT_TRUE(packed.has_value()) << packed.error().c_str();
        EXPECT_EQ(*packed, BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.packed.bin")));
    }

    TEST(ComputerNetTest, APackedWeightIsWithinAStepOfItsOwnAndTheRestIsKept) {
        const Vector<uint8_t> whole = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.bin"));
        const Vector<uint8_t> packed = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.packed.bin"));
        const FileShape shape = ShapeOf(whole);
        ASSERT_GT(packed.size(), shape.weights);
        EXPECT_EQ(std::memcmp(packed.data(), kNetPackedMagic.data(), kNetPackedMagic.size()), 0);
        EXPECT_EQ(std::memcmp(packed.data() + kNetPackedMagic.size(), whole.data() + kNetFileMagic.size(), shape.weights - kNetFileMagic.size()), 0);
        size_t from = shape.weights;
        size_t to = shape.weights;
        for (const WeightRows& layer : shape.layers) {
            for (size_t row = 0; row < layer.rows; ++row) {
                const int32_t step = NumberAt<uint16_t>(packed, to);
                to += sizeof(uint16_t);
                ASSERT_GT(step, 0);
                for (size_t place = 0; place < layer.length; ++place, from += sizeof(int16_t), ++to) {
                    ASSERT_LT(std::abs(NumberAt<int8_t>(packed, to) * step - NumberAt<int16_t>(whole, from)), step) << "row " << row << " place " << place;
                }
            }
            const size_t biases = layer.biases * sizeof(int32_t);
            ASSERT_LE(from + biases, whole.size());
            ASSERT_LE(to + biases, packed.size());
            EXPECT_EQ(std::memcmp(packed.data() + to, whole.data() + from, biases), 0);
            from += biases;
            to += biases;
        }
        EXPECT_EQ(from, whole.size());
        EXPECT_EQ(to, packed.size());
    }

    TEST(ComputerNetTest, ARowWithTheLargestWeightsPacksAndParses) {
        Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.bin"));
        const FileShape shape = ShapeOf(bytes);
        const WeightRows& first = shape.layers.front();
        const size_t rowBytes = first.length * sizeof(int16_t);
        SetNumberAt(bytes, shape.weights, std::numeric_limits<int16_t>::max());
        SetNumberAt(bytes, shape.weights + rowBytes, std::numeric_limits<int16_t>::min());
        const std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Parse(bytes);
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        const std::expected<Vector<uint8_t>, String> packed = (*net)->Pack();
        ASSERT_TRUE(packed.has_value()) << packed.error().c_str();
        EXPECT_TRUE(ComputerNet::Parse(*packed).has_value());
        const size_t packedRowBytes = sizeof(uint16_t) + first.length;
        for (size_t row = 0; row < 2; ++row) {
            const size_t at = shape.weights + row * packedRowBytes;
            const int32_t step = NumberAt<uint16_t>(*packed, at);
            const int32_t unpacked = NumberAt<int8_t>(*packed, at + sizeof(uint16_t)) * step;
            EXPECT_LT(std::abs(unpacked - NumberAt<int16_t>(bytes, shape.weights + row * rowBytes)), step) << "row " << row;
        }
    }

    TEST(ComputerNetTest, ANetworkWhoseRoundedWeightsCouldOverflowASumIsNotPacked) {
        Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.bin"));
        const WeightRows last = ShapeOf(bytes).layers.back();
        // The file ends with the last layer: its weights output by output, then their biases
        const size_t bias = bytes.size() - sizeof(int32_t);
        const size_t row = bytes.size() - last.biases * sizeof(int32_t) - last.length * sizeof(int16_t);
        for (size_t place = 0; place < last.length; ++place) {
            SetNumberAt(bytes, row + place * sizeof(int16_t), int16_t{0});
        }
        // The step of this row is 3: 255 is kept as it is and 2 goes up to 3
        SetNumberAt(bytes, row, int16_t{255});
        SetNumberAt(bytes, row + sizeof(int16_t), int16_t{2});
        // The bias that, with every input at its largest, fills the half of 32 bits a sum may take
        const int32_t full = std::numeric_limits<int32_t>::max() / 2 - (255 + 2) * kNetNeuronMax;
        SetNumberAt(bytes, bias, full + 1);
        ASSERT_FALSE(ComputerNet::Parse(bytes).has_value()) << "the bound is not met exactly";
        SetNumberAt(bytes, bias, full);
        std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Parse(bytes);
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        EXPECT_FALSE((*net)->Pack().has_value());

        // Room for the one that the rounding adds
        SetNumberAt(bytes, bias, full - kNetNeuronMax);
        net = ComputerNet::Parse(bytes);
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        const std::expected<Vector<uint8_t>, String> packed = (*net)->Pack();
        EXPECT_TRUE(packed.has_value()) << packed.error().c_str();
    }

    TEST(ComputerNetTest, TheShippedNetworkIsTheFileOfTheRepositoryAndIsParsedOnce) {
        const Vector<uint8_t> file = BECore::Tests::ReadFileBytes(Path(__FILE__).Parent().Parent() / "data" / "level8-classic.bin");
        const Span<const uint8_t> compiled = ShippedNetBytes();
        ASSERT_EQ(compiled.size(), file.size());
        EXPECT_EQ(std::memcmp(compiled.data(), file.data(), file.size()), 0);
        ASSERT_GE(compiled.size(), kNetPackedMagic.size());
        EXPECT_EQ(std::memcmp(compiled.data(), kNetPackedMagic.data(), kNetPackedMagic.size()), 0);
        const ComputerNet* net = ShippedNet();
        ASSERT_NE(net, nullptr);
        EXPECT_EQ(ShippedNet(), net);
    }

    TEST(ComputerNetTest, AFileThatIsNoNetworkOfThisGameIsRefused) {
        const Vector<uint8_t> good = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(ComputerNet::Parse(good).has_value());

        EXPECT_FALSE(ComputerNet::Parse({}).has_value());
        Vector<uint8_t> changed = good;
        changed.pop_back();
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a cut file";
        changed = good;
        changed.push_back(0);
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a byte too many";
        changed = good;
        changed[kNetFileMagic.size()] = kNetInputVersion + 1;
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "another input";
        changed = good;
        // The biases end the file: the last one at its largest leaves no room for the sum.
        const int32_t large = std::numeric_limits<int32_t>::max();
        std::memcpy(changed.data() + changed.size() - sizeof(large), &large, sizeof(large));
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a sum that could overflow";
        EXPECT_FALSE(ComputerNet::Read("no/such/file.bin").has_value());
    }

    TEST(ComputerNetTest, APackedFileThatIsNoNetworkIsRefused) {
        const Vector<uint8_t> good = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.packed.bin"));
        ASSERT_TRUE(ComputerNet::Parse(good).has_value());
        const size_t firstRow = ShapeOf(good).weights;

        Vector<uint8_t> changed = good;
        changed.pop_back();
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a cut file";
        changed.resize(firstRow + 1);
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "cut inside the weights";
        changed = good;
        changed.push_back(0);
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a byte too many";
        changed = good;
        SetNumberAt(changed, firstRow, uint16_t{0});
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a step of 0";
        changed = good;
        SetNumberAt(changed, firstRow, std::numeric_limits<uint16_t>::max());
        SetNumberAt(changed, firstRow + sizeof(uint16_t), int8_t{1});
        EXPECT_FALSE(ComputerNet::Parse(changed).has_value()) << "a weight outside 16 bits";
    }

    TEST(ComputerNetTest, TheInputSaysWhatTheViewHolds) {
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

    TEST(ComputerNetTest, TilesNobodyShowsTheSeatDoNotReachTheInput) {
        const HandModel model = SwappedOthersModel(false);
        const HandModel swapped = SwappedOthersModel(true);
        ASSERT_FALSE(model.GetHand(kSeat1) == swapped.GetHand(kSeat1));
        EXPECT_EQ(MakeNetInput(MakeTableView(model, kSeat0)), MakeNetInput(MakeTableView(swapped, kSeat0)));
    }

    TEST(ComputerNetTest, EveryListedActionHasAnOutputOfItsOwn) {
        const Arena::HandObserver observer = [](const HandModel& hand, Seat actor) {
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
        for (int seed = 0; seed < kPlayedSeeds; ++seed) {
            ASSERT_TRUE(Arena::PlayArenaHand(kFirstSeed + static_cast<uint32_t>(seed), MahjongSettings{}, FourNormalPlayers(), false, nullptr, &observer).has_value());
        }
    }

    TEST(ComputerNetTest, RankByNetListsTheActionsBestFirstAndItsFrontIsWhatChooseByNetTakes) {
        const std::expected<IntrusivePtr<const ComputerNet>, String> loaded = ComputerNet::Read(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(loaded.has_value()) << loaded.error().c_str();
        const ComputerNet& net = **loaded;
        int ranked = 0;
        const Arena::HandObserver observer = [&](const HandModel& hand, Seat actor) {
            if (!IsSeat(actor)) {
                return;
            }
            const TableView view = MakeTableView(hand, actor);
            const Vector<HandAction> order = RankByNet(view, net);
            ASSERT_EQ(order.size(), view.legal.size());
            EXPECT_EQ(order.front(), ChooseByNet(view, net));
            if (view.legal.size() < 2) {
                return;
            }
            ++ranked;
            const NetOutput output = net.Evaluate(MakeNetInput(view));
            const auto listedAt = [&](const HandAction& action) { return eastl::find(view.legal.begin(), view.legal.end(), action) - view.legal.begin(); };
            for (size_t i = 1; i < order.size(); ++i) {
                const int32_t before = output[static_cast<size_t>(NetActionIndex(view, order[i - 1]))];
                const int32_t after = output[static_cast<size_t>(NetActionIndex(view, order[i]))];
                EXPECT_GE(before, after);
                if (before == after) {
                    EXPECT_LT(listedAt(order[i - 1]), listedAt(order[i])) << "equal ones keep the listed order";
                }
            }
            for (const HandAction& action : view.legal) {
                EXPECT_EQ(eastl::count(order.begin(), order.end(), action), 1) << "every listed action once";
            }
        };
        for (int seed = 0; seed < kPlayedSeeds; ++seed) {
            ASSERT_TRUE(Arena::PlayArenaHand(kFirstSeed + static_cast<uint32_t>(seed), MahjongSettings{}, FourNormalPlayers(), false, nullptr, &observer).has_value());
        }
        EXPECT_GT(ranked, 0);
    }

    TEST(ComputerNetTest, RankByNetKeepsTheListedOrderOfActionsTheNetworkRatesEqual) {
        // The last layer wiped: every output is 0, so every listed action ties.
        Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.bin"));
        const WeightRows last = ShapeOf(bytes).layers.back();
        const size_t from = bytes.size() - last.biases * sizeof(int32_t) - last.rows * last.length * sizeof(int16_t);
        std::memset(bytes.data() + from, 0, bytes.size() - from);
        const std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Parse(bytes);
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        int ranked = 0;
        const Arena::HandObserver observer = [&](const HandModel& hand, Seat actor) {
            if (!IsSeat(actor)) {
                return;
            }
            const TableView view = MakeTableView(hand, actor);
            EXPECT_EQ(RankByNet(view, **net), view.legal);
            EXPECT_EQ(ChooseByNet(view, **net), view.legal.front());
            ranked += view.legal.size() > 1 ? 1 : 0;
        };
        for (int seed = 0; seed < kPlayedSeeds; ++seed) {
            ASSERT_TRUE(Arena::PlayArenaHand(kFirstSeed + static_cast<uint32_t>(seed), MahjongSettings{}, FourNormalPlayers(), false, nullptr, &observer).has_value());
        }
        EXPECT_GT(ranked, 0);
    }

    TEST(ComputerNetTest, RankByNetOfOneLegalActionIsThatAction) {
        const std::expected<IntrusivePtr<const ComputerNet>, String> loaded = ComputerNet::Read(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(loaded.has_value()) << loaded.error().c_str();
        TableView view = ChowAndPungWindow();
        ASSERT_GT(view.legal.size(), 1U);
        view.legal.resize(1);
        const Vector<HandAction> order = RankByNet(view, **loaded);
        ASSERT_EQ(order.size(), 1U);
        EXPECT_EQ(order.front(), view.legal.front());
    }

}  // namespace BECore::Mahjong
