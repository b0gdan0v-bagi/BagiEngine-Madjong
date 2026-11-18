#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/Wall.h>
#include <gtest/gtest.h>
#include <tests/HandTestSupport.h>

/// One seat is a `ComputerPlayer`, the other three draw like the "seek win" chooser of `HandTestSupport.h`. Every seed is played four
/// times on the same wall, the computer on each seat in turn, so the advantage of East and of a good wall cancels. 60 seeds (240 hands,
/// about 1.5 s in Debug); only `MahjongRng` draws, so the numbers are the same on every run and platform.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kSeedCount = 60;
        constexpr uint32_t kFirstSeed = 4000;
        /// A hand is at most about 4 x 70 actions; far more means a loop.
        constexpr int kStepLimit = 2000;
        constexpr int kRandomSeats = kSeatCount - 1;

        /// The margins are far under what Normal reaches on purpose: they say "clearly better than random", and a change of a weight
        /// should not flip them by a few hands.
        constexpr int kMinWinShareOfHands = 3;
        constexpr int kMinWinFactor = 4;
        constexpr int kMinDeclaredShareOfHands = 2;
        constexpr int kMinDeclaredFactor = 2;
        constexpr int kMinPointsPerHand = 60;
        constexpr int kMinWinShareOnSeat = 4;

        /// Easy: clearly better than random and clearly worse than Normal (under two thirds of its wins and points, checked in the test).
        constexpr int kEasyMinWinShareOfHands = 5;
        constexpr int kEasyMinWinFactor = 3;
        constexpr int kEasyMinPointsPerHand = 30;

        constexpr int kCostHands = 20;
        constexpr uint32_t kCostFirstSeed = 9100;

        struct Tally {
            int hands = 0;
            int wins = 0;
            int declared = 0;
            int points = 0;
        };

        struct Outcome {
            Tally computer;
            /// The three random seats of every hand together.
            Tally random;
            /// Hands the computer played on seat `i` and won.
            Array<int, kSeatCount> winsOnSeat{};
            int drawn = 0;
        };

        /// Who sits on a seat: a computer player of a level, or the random "seek win" chooser.
        struct SeatPlayer {
            bool computer = false;
            ComputerLevel level = kDefaultLevel;

            static SeatPlayer Random() {
                return {};
            }
            static SeatPlayer Computer(ComputerLevel level) {
                return {true, level};
            }
        };

        /// Plays the hand of `seed` (the wall and East from the seed) with `focus` on `computerSeat` (the seat whose results `out.computer`
        /// holds) and `others` on the three other seats, and adds the result to `out`. A computer seat `i` is seeded `SeatSeed(seed, i)`.
        void PlayOne(uint32_t seed, Seat computerSeat, SeatPlayer focus, SeatPlayer others, Outcome& out) {
            const MahjongSettings settings;
            MahjongRng wallRng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel hand;
            ASSERT_TRUE(hand.Begin(settings, MakeWall(wallRng, settings, east), MakeSeatWinds(east), Wind::East).has_value());

            const Array<SeatPlayer, kSeatCount> players = [&] {
                Array<SeatPlayer, kSeatCount> seats;
                seats.fill(others);
                seats[computerSeat] = focus;
                return seats;
            }();
            Vector<ComputerPlayer> computers;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                computers.push_back(ComputerPlayer(SeatSeed(seed, seat), players[seat].level));
            }
            MahjongRng randomRng(seed * 13 + 5);
            int steps = 0;
            while (hand.GetPhase() != Phase::Finished) {
                ASSERT_LT(++steps, kStepLimit) << "seed " << seed << ": the hand does not end";
                const Seat actor = ComputerTable::NextActor(hand);
                ASSERT_TRUE(IsSeat(actor));
                HandAction action;
                if (players[actor].computer) {
                    const Optional<HandAction> chosen = computers[actor].Decide(hand, actor);
                    ASSERT_TRUE(chosen.has_value()) << "seed " << seed << ": the computer seat " << actor << " has no action";
                    action = *chosen;
                } else {
                    action = Choose(hand.LegalActions(actor), Mode::SeekWin, randomRng);
                }
                ASSERT_TRUE(hand.Apply(actor, action).has_value()) << "seed " << seed << " seat " << actor;
            }

            const HandSettlement settlement = SettleHand(hand);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                Tally& tally = seat == computerSeat ? out.computer : out.random;
                ++tally.hands;
                tally.wins += settlement.winner == seat ? 1 : 0;
                tally.declared += hand.GetHand(seat).callingDeclared ? 1 : 0;
                tally.points += settlement.deltas[seat];
            }
            out.winsOnSeat[computerSeat] += settlement.winner == computerSeat ? 1 : 0;
            out.drawn += settlement.kind == ResultKind::Drawn ? 1 : 0;
        }

        /// The 60 seeds with the computer of `focus` on each seat in turn and `others` on the rest.
        Outcome PlayAllSeeds(SeatPlayer focus, SeatPlayer others = SeatPlayer::Random()) {
            Outcome out;
            for (int index = 0; index < kSeedCount; ++index) {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    PlayOne(kFirstSeed + static_cast<uint32_t>(index), seat, focus, others, out);
                    if (::testing::Test::HasFatalFailure()) {
                        return out;
                    }
                }
            }
            return out;
        }

        void ExpectTheComputerSeatBeatsRandomSeats(const Outcome& out) {
            ASSERT_EQ(out.computer.hands, kSeedCount * kSeatCount);
            ASSERT_EQ(out.random.hands, out.computer.hands * kRandomSeats);
            ::testing::Test::RecordProperty("computerWins", out.computer.wins);
            ::testing::Test::RecordProperty("randomWins", out.random.wins);
            ::testing::Test::RecordProperty("computerDeclared", out.computer.declared);
            ::testing::Test::RecordProperty("randomDeclared", out.random.declared);
            ::testing::Test::RecordProperty("computerPoints", out.computer.points);
            ::testing::Test::RecordProperty("randomPoints", out.random.points);
            ::testing::Test::RecordProperty("drawn", out.drawn);

            // The totals of the three random seats are compared against the computer's times three (no integer average).
            // (a) wins: the computer wins clearly more hands than an average random seat.
            EXPECT_GE(out.computer.wins * kMinWinShareOfHands, out.computer.hands) << "computer wins " << out.computer.wins;
            EXPECT_GE(out.computer.wins * kRandomSeats, kMinWinFactor * out.random.wins) << "random seats won " << out.random.wins << " together";

            // (b) the calling hand is declared in more hands than a random seat does.
            EXPECT_GE(out.computer.declared * kMinDeclaredShareOfHands, out.computer.hands) << "computer declared " << out.computer.declared;
            EXPECT_GE(out.computer.declared * kRandomSeats, kMinDeclaredFactor * out.random.declared) << "random seats declared " << out.random.declared << " together";

            // (c) the points of the computer seat over all hands are positive, well above a random seat's.
            EXPECT_GE(out.computer.points, kMinPointsPerHand * out.computer.hands) << "computer points " << out.computer.points;
            EXPECT_GT(out.computer.points * kRandomSeats, out.random.points) << "random seats scored " << out.random.points << " together";

            // The advantage is not a trick of one seat: on every seat the computer wins at least a quarter of its hands.
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                EXPECT_GE(out.winsOnSeat[seat] * kMinWinShareOnSeat, kSeedCount) << "computer on seat " << seat << " won " << out.winsOnSeat[seat];
            }
        }

        void ExpectEasyBeatsRandomSeatsButLosesToNormal(const Outcome& easy, const Outcome& normal) {
            ASSERT_EQ(easy.computer.hands, kSeedCount * kSeatCount);
            ::testing::Test::RecordProperty("easyWins", easy.computer.wins);
            ::testing::Test::RecordProperty("easyRandomWins", easy.random.wins);
            ::testing::Test::RecordProperty("easyDeclared", easy.computer.declared);
            ::testing::Test::RecordProperty("easyPoints", easy.computer.points);
            ::testing::Test::RecordProperty("easyRandomPoints", easy.random.points);
            ::testing::Test::RecordProperty("easyDrawn", easy.drawn);

            // (a) clearly better than random: a fifth of the hands won, and three times the wins of an average random seat.
            EXPECT_GE(easy.computer.wins * kEasyMinWinShareOfHands, easy.computer.hands) << "easy wins " << easy.computer.wins;
            EXPECT_GE(easy.computer.wins * kRandomSeats, kEasyMinWinFactor * easy.random.wins) << "random seats won " << easy.random.wins << " together";
            // (b) its points are positive, well above a random seat's.
            EXPECT_GE(easy.computer.points, kEasyMinPointsPerHand * easy.computer.hands) << "easy points " << easy.computer.points;
            EXPECT_GT(easy.computer.points * kRandomSeats, easy.random.points) << "random seats scored " << easy.random.points << " together";

            // (c) on the same hands Easy wins at most two thirds of Normal's hands and earns at most two thirds of its points.
            EXPECT_LE(easy.computer.wins * 3, normal.computer.wins * 2) << "easy " << easy.computer.wins << ", normal " << normal.computer.wins;
            EXPECT_LE(easy.computer.points * 3, normal.computer.points * 2) << "easy " << easy.computer.points << ", normal " << normal.computer.points;
            // It also passes more hands to a draw: its declarations come late and its claims are passed.
            EXPECT_GT(easy.drawn, normal.drawn);
        }

    }  // namespace

    /// Normal and Easy on the same hands are one case: ctest runs each case in its own process, and the Easy checks compare with Normal's run, so two cases would play it twice.
    TEST(ComputerStrengthTest, NormalAndEasyBeatRandomSeatsOnTheSameHandsAndEasyLosesToNormal) {
        const Outcome normal = PlayAllSeeds(SeatPlayer::Computer(ComputerLevel::Normal));
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        {
            SCOPED_TRACE("TheComputerSeatBeatsRandomSeatsOnTheSameHands");
            ASSERT_NO_FATAL_FAILURE(ExpectTheComputerSeatBeatsRandomSeats(normal));
        }
        const Outcome easy = PlayAllSeeds(SeatPlayer::Computer(ComputerLevel::Easy));
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        {
            SCOPED_TRACE("EasyBeatsRandomSeatsButLosesToNormalOnTheSameHands");
            ASSERT_NO_FATAL_FAILURE(ExpectEasyBeatsRandomSeatsButLosesToNormal(easy, normal));
        }
    }

    TEST(ComputerStrengthTest, TwentyWholeHandsByFourComputerPlayersEndLegally) {
        // The cost case: the player asks `LegalActions` once per decision (for the view). No timing is
        // asserted; the hands must end within the step limit with every action accepted.
        const MahjongSettings settings;
        for (int index = 0; index < kCostHands; ++index) {
            const uint32_t seed = kCostFirstSeed + static_cast<uint32_t>(index);
            MahjongRng wallRng(seed);
            const Seat east = static_cast<Seat>(seed % kSeatCount);
            HandModel hand;
            ASSERT_TRUE(hand.Begin(settings, MakeWall(wallRng, settings, east), MakeSeatWinds(east), Wind::East).has_value());
            ComputerTable table(seed);

            int steps = 0;
            while (hand.GetPhase() != Phase::Finished) {
                ASSERT_LT(++steps, kStepLimit) << "seed " << seed << ": the hand does not end";
                const StepResult step = table.Step(hand);
                ASSERT_TRUE(step.has_value()) << "seed " << seed << ": " << Name(step.error());
            }
            EXPECT_TRUE(hand.Result().has_value()) << "seed " << seed;
        }
    }

}  // namespace BECore::Mahjong::Tests
