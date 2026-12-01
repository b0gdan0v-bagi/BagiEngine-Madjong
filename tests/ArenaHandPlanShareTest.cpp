#include <Common/Printers.h>
#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Arena/ArenaPlanStudy.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>

/// How often the plan of the chooser by the hand is active (`docs/bot-search.md`, "The chooser by the hand"). Disabled: it is a
/// measurement of a large range, run by hand in a Release build:
/// `MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter='ArenaHandPlanShareTest.*'`.
namespace BECore::Mahjong::Arena {

    namespace {

        using namespace ::BECore::Mahjong::Tests;

        constexpr uint32_t kFirstSeed = 3000000;
        constexpr int kSeeds = 30000;
        constexpr const char* kFocus = "normal:handPlan=1,planByHand=1";

        /// One seat's hand played by the focus player: its points against Normal's on the same wall, and whether the plan was active
        /// at any decision of the seat.
        struct SeatHand {
            int points = 0;
            int normalPoints = 0;
            bool active = false;
        };

        struct SeedHands {
            Array<SeatHand, kSeatCount> seats;
        };

        /// Whether `seat`'s view at the action of `actor` has a plan other than speed; only the seat's own decisions count.
        bool PlanActiveAt(const HandModel& hand, Seat actor, Seat seat, const LevelProfile& profile) {
            return actor == seat && ActiveHandPlan(MakeTableView(hand, seat), profile) != kHandPlanSpeed;
        }

        String PlaySeed(uint32_t seed, const ArenaPlayer& focus, SeedHands& out) {
            const ArenaPlayers normals = FourNormalPlayers();
            const std::expected<HandRecord, String> base = PlayArenaHand(seed, MahjongSettings{}, normals);
            if (!base.has_value()) {
                return base.error();
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                ArenaPlayers players = normals;
                players[seat] = focus;
                SeatHand& hand = out.seats[seat];
                const HandObserver observer = [&hand, &focus, seat](const HandModel& model, Seat actor) { hand.active = hand.active || PlanActiveAt(model, actor, seat, focus.profile); };
                const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players, false, nullptr, &observer);
                if (!record.has_value()) {
                    return record.error();
                }
                hand.points = record->deltas[seat];
                hand.normalPoints = base->deltas[seat];
            }
            return {};
        }

        void PrintGroup(const char* name, const Vector<SeedShare>& seeds, int64_t hands, int64_t all) {
            const MeanInterval interval = ClusteredMean(seeds);
            PrintLine("{}: {} hands ({:.2f} % of {}), {:+.2f} +- {:.2f} points a hand", name, hands, 100.0 * static_cast<double>(hands) / static_cast<double>(all), all, interval.mean, interval.half);
        }

    }  // namespace

    TEST(ArenaHandPlanShareTest, DISABLED_TheShareOfHandsWherePlanByHandWasActiveAtSomeDecisionAndTheirPoints) {
        const ArenaPlayer focus = PlayerOfSpec(kFocus);
        Vector<SeedHands> hands(static_cast<size_t>(kSeeds));
        const String error =
            Tools::PlaySeeds(kSeeds, Tools::ResolveJobs(0), [&] { return [&](int index) { return PlaySeed(kFirstSeed + static_cast<uint32_t>(index), focus, hands[static_cast<size_t>(index)]); }; });
        ASSERT_TRUE(error.empty()) << error.c_str();

        Vector<SeedShare> active;
        Vector<SeedShare> rest;
        int64_t activeHands = 0;
        int64_t restHands = 0;
        for (const SeedHands& seed : hands) {
            SeedShare on;
            SeedShare off;
            for (const SeatHand& hand : seed.seats) {
                SeedShare& share = hand.active ? on : off;
                ++share.hands;
                share.sum += hand.points - hand.normalPoints;
            }
            activeHands += on.hands;
            restHands += off.hands;
            active.push_back(on);
            rest.push_back(off);
        }
        PrintLine("seeds {}, from {}, focus {}, paired with Normal on the same walls", kSeeds, kFirstSeed, kFocus);
        PrintGroup("plan active at some decision", active, activeHands, activeHands + restHands);
        PrintGroup("never active", rest, restHands, activeHands + restHands);
    }

}  // namespace BECore::Mahjong::Arena
