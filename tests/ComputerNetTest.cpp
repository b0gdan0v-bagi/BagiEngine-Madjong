#include <Common/TestFiles.h>
#include <Mahjong/Game/ComputerNet.h>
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

    }  // namespace

    TEST(ComputerNetTest, TheOutputsAreThoseOfThePythonReferenceBitForBit) {
        const std::expected<IntrusivePtr<const ComputerNet>, String> net = ComputerNet::Read(GoldenNetPath("tiny.bin"));
        ASSERT_TRUE(net.has_value()) << net.error().c_str();
        const Vector<uint8_t> expected = BECore::Tests::ReadFileBytes(GoldenNetPath("tiny.out"));
        ASSERT_EQ(expected.size(), kGoldenInputs * sizeof(NetOutput));
        for (int index = 0; index < kGoldenInputs; ++index) {
            const NetOutput output = (*net)->Evaluate(MadeInput(index));
            EXPECT_EQ(std::memcmp(output.data(), expected.data() + static_cast<size_t>(index) * sizeof(NetOutput), sizeof(NetOutput)), 0) << "input " << index;
        }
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

}  // namespace BECore::Mahjong
