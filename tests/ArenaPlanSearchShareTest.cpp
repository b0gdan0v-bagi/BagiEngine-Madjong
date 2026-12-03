#include <Common/Printers.h>
#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Arena/ArenaPlanStudy.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <Mahjong/ToolsCommon/PlaySeeds.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>

/// Which plan the plan search chose in each hand and where its points come from (`docs/bot-search.md`, "The plan search by
/// rollouts"). The measurement is disabled: a large range, run by hand in a Release build:
/// `MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter='ArenaPlanSearchShareTest.*'`.
namespace BECore::Mahjong::Arena {

    namespace {

        using namespace ::BECore::Mahjong::Tests;

        constexpr uint32_t kFirstSeed = 80000000;
        constexpr int kSeeds = 30000;
        constexpr const char* kFocus = "normal:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256";
        constexpr const char* kLevelSix = "6";

        /// One seat's hand played by the focus player: what its search chose, whether its dealt tiles suit the one-suit plan, and its
        /// points beside those of Normal and of level 6 on the same seat and wall.
        struct SeatHand {
            SearchedPlans plans;
            bool suits = false;
            int points = 0;
            int normalPoints = 0;
            int levelSixPoints = 0;
        };

        struct SeedHands {
            Array<SeatHand, kSeatCount> seats;
        };

        /// `HandSuitsThePlan` of a hand as it is dealt.
        bool DealtSuits(const PlayerHand& hand) {
            const SuitHonourCount count = CountSuitsAndHonours(hand.concealed, hand.melds);
            return count.honours >= kPlanHandHonours || count.longestSuit + count.honours >= kPlanHandSuitAndHonours;
        }

        String PlaySeed(uint32_t seed, const ArenaPlayer& focus, const ArenaPlayer& levelSix, SeedHands& out) {
            const MahjongSettings settings;
            const ArenaPlayers normals = FourNormalPlayers();
            const std::expected<HandRecord, String> base = PlayArenaHand(seed, settings, normals);
            if (!base.has_value()) {
                return base.error();
            }
            ArenaDeal deal = MakeArenaDeal(seed, settings);
            const Array<PlayerHand, kSeatCount> dealt = DealHands(deal.wall, deal.east, settings.flowers);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                ArenaPlayers players = normals;
                players[seat] = levelSix;
                const std::expected<HandRecord, String> six = PlayArenaHand(seed, settings, players);
                if (!six.has_value()) {
                    return six.error();
                }
                players[seat] = focus;
                const std::expected<HandRecord, String> own = PlayArenaHand(seed, settings, players);
                if (!own.has_value()) {
                    return own.error();
                }
                out.seats[seat] = {own->searchedPlans[seat], DealtSuits(dealt[seat]), own->deltas[seat], base->deltas[seat], six->deltas[seat]};
            }
            return {};
        }

        /// The hands `in` takes: their share of all hands and their points a hand against Normal and against level 6.
        template <typename TIn>
        void PrintGroup(const char* name, const Vector<SeedHands>& hands, const TIn& in) {
            Vector<SeedShare> normal;
            Vector<SeedShare> six;
            int64_t count = 0;
            for (const SeedHands& seed : hands) {
                SeedShare againstNormal;
                SeedShare againstSix;
                for (const SeatHand& hand : seed.seats) {
                    if (in(hand)) {
                        ++againstNormal.hands;
                        ++againstSix.hands;
                        againstNormal.sum += hand.points - hand.normalPoints;
                        againstSix.sum += hand.points - hand.levelSixPoints;
                    }
                }
                count += againstNormal.hands;
                normal.push_back(againstNormal);
                six.push_back(againstSix);
            }
            const int64_t all = static_cast<int64_t>(hands.size()) * kSeatCount;
            const double share = Tools::kPercent * static_cast<double>(count) / static_cast<double>(all);
            if (count == 0) {
                PrintLine("{}: 0 hands", name);
                return;
            }
            const MeanInterval toNormal = ClusteredMean(normal);
            const MeanInterval toSix = ClusteredMean(six);
            PrintLine("{}: {} hands ({:.2f} %), against Normal {:+.2f} +- {:.2f}, against level 6 {:+.2f} +- {:.2f} points a hand", name, count, share, toNormal.mean, toNormal.half, toSix.mean,
                      toSix.half);
        }

        /// The group of `in`, whole and cut by whether the dealt tiles suit the one-suit plan.
        template <typename TIn>
        void PrintCrossed(const char* name, const Vector<SeedHands>& hands, const TIn& in) {
            PrintGroup(name, hands, in);
            PrintGroup("    dealt tiles suit the one-suit plan", hands, [&in](const SeatHand& hand) { return in(hand) && hand.suits; });
            PrintGroup("    dealt tiles do not", hands, [&in](const SeatHand& hand) { return in(hand) && !hand.suits; });
        }

        auto FirstWas(int plan) {
            return [plan](const SeatHand& hand) { return hand.plans.first == plan; };
        }

        auto WasChosen(int plan, bool chosen) {
            return [plan, chosen](const SeatHand& hand) { return hand.plans.chosen[static_cast<size_t>(plan)] == chosen; };
        }

    }  // namespace

    TEST(ArenaPlanSearchShareTest, TheRecordHoldsThePlansOfAPlanSearchSeatAndNoneOfALevel) {
        // A margin above 0 needs two worlds to measure a spread: the search thinks and only ever answers speed.
        ArenaPlayers players = FourNormalPlayers();
        players[kSeat0] = PlayerOfSpec("normal:planSearchWorlds=1,searchMargin=100");
        players[kSeat1] = PlayerOfSpec(kLevelSix);
        const std::expected<HandRecord, String> speed = PlayArenaHand(kStrengthFirstSeed, MahjongSettings{}, players);
        ASSERT_TRUE(speed.has_value()) << speed.error().c_str();
        EXPECT_EQ(speed->searchedPlans[kSeat0].first, kHandPlanSpeed);
        EXPECT_TRUE(speed->searchedPlans[kSeat0].chosen[kHandPlanSpeed]);
        EXPECT_FALSE(speed->searchedPlans[kSeat0].chosen[kHandPlanOneSuit]);
        for (Seat seat = kSeat1; seat < kSeatCount; ++seat) {
            EXPECT_FALSE(speed->searchedPlans[seat].first.has_value()) << static_cast<int>(seat);
            for (const bool chosen : speed->searchedPlans[seat].chosen) {
                EXPECT_FALSE(chosen) << static_cast<int>(seat);
            }
        }

        // With no margin one world decides, so over a few hands some choice is the one-suit plan; it joins the set.
        players[kSeat0] = PlayerOfSpec("normal:planSearchWorlds=1");
        bool oneSuit = false;
        for (uint32_t seed = kStrengthFirstSeed; seed < kStrengthFirstSeed + 4; ++seed) {
            const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players);
            ASSERT_TRUE(record.has_value()) << record.error().c_str();
            const SearchedPlans& plans = record->searchedPlans[kSeat0];
            ASSERT_TRUE(plans.first.has_value()) << seed;
            EXPECT_TRUE(plans.chosen[static_cast<size_t>(*plans.first)]) << seed;
            oneSuit = oneSuit || plans.chosen[kHandPlanOneSuit];
        }
        EXPECT_TRUE(oneSuit);
    }

    TEST(ArenaPlanSearchShareTest, DISABLED_TheShareOfHandsOfEachPlanAndTheirPoints) {
        const ArenaPlayer focus = PlayerOfSpec(kFocus);
        const ArenaPlayer levelSix = PlayerOfSpec(kLevelSix);
        Vector<SeedHands> hands(static_cast<size_t>(kSeeds));
        const String error = Tools::PlaySeeds(kSeeds, Tools::ResolveJobs(0),
                                              [&] { return [&](int index) { return PlaySeed(kFirstSeed + static_cast<uint32_t>(index), focus, levelSix, hands[static_cast<size_t>(index)]); }; });
        ASSERT_TRUE(error.empty()) << error.c_str();

        PrintLine("seeds {}, from {}, focus {}, every seat in turn against three Normal players", kSeeds, kFirstSeed, kFocus);
        PrintCrossed("all hands", hands, [](const SeatHand&) { return true; });
        PrintCrossed("one suit at the first thinking", hands, FirstWas(kHandPlanOneSuit));
        if (focus.profile.planSearchPungs) {
            PrintCrossed("pungs at the first thinking", hands, FirstWas(kHandPlanPungs));
        }
        PrintCrossed("speed at the first thinking", hands, FirstWas(kHandPlanSpeed));
        PrintCrossed("never thought", hands, [](const SeatHand& hand) { return !hand.plans.first.has_value(); });
        PrintCrossed("one suit chosen at some decision", hands, WasChosen(kHandPlanOneSuit, true));
        PrintCrossed("one suit never chosen", hands, WasChosen(kHandPlanOneSuit, false));
        if (focus.profile.planSearchPungs) {
            PrintCrossed("pungs chosen at some decision", hands, WasChosen(kHandPlanPungs, true));
            PrintCrossed("pungs never chosen", hands, WasChosen(kHandPlanPungs, false));
        }
    }

}  // namespace BECore::Mahjong::Arena
