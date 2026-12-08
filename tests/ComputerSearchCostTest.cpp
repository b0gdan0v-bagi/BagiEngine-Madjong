#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Game/ComputerSearch.h>
#include <Mahjong/ToolsCommon/WorldThreads.h>
#include <chrono>
#include <gtest/gtest.h>

/// A fixed amount of search work to time and to profile in a Release build (`docs/bot-search.md`). Disabled: it holds no contract of
/// the rules, and a Debug time says nothing. Equal checksums mean equal values, so two builds that print one checksum did one work.
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr int kWorlds = 128;
        constexpr int kCandidates = 4;
        constexpr uint32_t kBaseSeed = 23;
        constexpr uint32_t kChoiceSeed = 17;
        constexpr Seat kDealer = 0;
        /// The stages of a hand, as the discards already in the pile.
        constexpr int kEarly = 0;
        constexpr int kMiddle = 20;
        constexpr int kLate = 32;

        /// The first decision of `phase` that a search would look at in the hand of `seed`, once `discards` tiles lie in the pile.
        struct Position {
            uint32_t seed = 0;
            Phase phase = Phase::Discard;
            int discards = 0;
        };

        constexpr Position kPositions[] = {
            {7001, Phase::Discard, kEarly},  {7002, Phase::Discard, kEarly},  {7003, Phase::Discard, kEarly}, {7004, Phase::Discard, kMiddle},
            {7005, Phase::Discard, kMiddle}, {7006, Phase::Discard, kMiddle}, {7021, Phase::Discard, kLate},  {7008, Phase::Discard, kLate},
            {7009, Phase::Claim, kEarly},    {7010, Phase::Claim, kEarly},    {7011, Phase::Claim, kMiddle},  {7023, Phase::Claim, kLate},
        };

        /// Normal's choice and the actions a search would play against it; empty for a decision with a win, which is never searched.
        Vector<HandAction> CandidatesOf(const TableView& view) {
            MahjongRng rng(kChoiceSeed);
            if (view.phase == Phase::Discard) {
                if (FindAction(view, ActionKind::DeclareWin) != nullptr) {
                    return {};
                }
                return TurnCandidates(view, ChooseTurnAction(view, rng, kNormalProfile), kCandidates);
            }
            if (FindMahjong(view) != nullptr) {
                return {};
            }
            return ClaimCandidates(view, ChooseClaimAction(view, rng, kNormalProfile), kCandidates);
        }

        /// Four Normal players play the hand of the position up to its decision; nullopt when the hand ends first.
        Optional<SearchRun> RunOf(const Position& position, int worlds) {
            const MahjongSettings settings;
            MahjongRng wallRng(position.seed);
            HandModel hand;
            if (!hand.Begin(settings, MakeWall(wallRng, settings, kDealer), MakeSeatWinds(kDealer), Wind::East).has_value()) {
                return std::nullopt;
            }
            ComputerTable table(position.seed);
            while (hand.GetPhase() != Phase::Finished) {
                if (hand.GetPhase() == position.phase && static_cast<int>(hand.Discards().size()) >= position.discards) {
                    const TableView view = MakeTableView(hand, ComputerTable::NextActor(hand));
                    Vector<HandAction> candidates = CandidatesOf(view);
                    if (static_cast<int>(candidates.size()) >= kSearchMinCandidates) {
                        return BeginSearchOver(view, eastl::move(candidates), kBaseSeed, worlds);
                    }
                }
                if (!table.Step(hand).has_value()) {
                    break;
                }
            }
            return std::nullopt;
        }

        /// Plays every position in `worlds` worlds through `loop` and prints what it cost; only the playing is timed.
        void PlayAndReport(int worlds, int threads, const WorldLoop& loop) {
            Vector<SearchRun> runs;
            for (const Position& position : kPositions) {
                Optional<SearchRun> run = RunOf(position, worlds);
                ASSERT_TRUE(run.has_value()) << "seed " << position.seed;
                runs.push_back(eastl::move(*run));
            }

            const auto began = std::chrono::steady_clock::now();
            for (SearchRun& run : runs) {
                run.RunWorlds(loop);
            }
            const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();

            int rollouts = 0;
            uint64_t checksum = StringUtils::GetEmptyHash();
            for (const SearchRun& run : runs) {
                // A dropped world is rollouts that were not played, so the count below would be wrong.
                ASSERT_EQ(run.DroppedWorlds(), 0);
                rollouts += run.StepsTotal();
                for (const Vector<int>& row : run.Values()) {
                    for (const int value : row) {
                        checksum = (checksum ^ static_cast<uint64_t>(value)) * StringUtils::kHashPrime;
                    }
                }
            }
            PrintLine("search cost: positions {}, worlds {}, threads {}, rollouts {}, seconds {:.3f}, rollouts/s {:.1f}, checksum {:016x}", runs.size(), worlds, threads, rollouts, seconds,
                      rollouts / seconds, checksum);
        }

    }  // namespace

    TEST(ComputerSearchCostTest, DISABLED_OneThread) {
        PlayAndReport(kWorlds, 1, Tools::SerialWorldLoop);
    }

    /// The same setup with twice the work: the difference of two counts of a process is what the extra rollouts cost.
    TEST(ComputerSearchCostTest, DISABLED_OneThreadTwiceTheWorlds) {
        PlayAndReport(2 * kWorlds, 1, Tools::SerialWorldLoop);
    }

    TEST(ComputerSearchCostTest, DISABLED_EveryCore) {
        const int threads = eastl::clamp(static_cast<int>(Thread::HardwareConcurrency()), 1, Tools::kMaxJobs);
        Tools::WorldThreads pool(threads);
        PlayAndReport(kWorlds, threads, pool.AsLoop());
    }

}  // namespace BECore::Mahjong::Tests
