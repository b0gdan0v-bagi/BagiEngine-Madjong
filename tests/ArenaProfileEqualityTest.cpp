#include <Common/TempPath.h>
#include <Mahjong/Arena/ArenaHand.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaReportJson.h>
#include <Mahjong/Arena/ArenaRun.h>
#include <Mahjong/Arena/ArenaStats.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <gtest/gtest.h>
#include <tests/ArenaTestSupport.h>
#include <tests/ShippedScene.h>

/// The Normal player written as data (`config/bots/MahjongBotNormal.xml`) is the Normal player of the code, decision by decision. The
/// disabled case is the same proof over the arena's thousand seeds, run in Release (`docs/bot-arena.md`, "A bot profile in data").
namespace BECore::Mahjong::Arena {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr uint32_t kFirstSeed = kStrengthFirstSeed;
        constexpr int kSeeds = 10;
        constexpr int kAllSeeds = 1000;
        constexpr const char* kReadingDanger = "normal:readDanger=1";

        String ShippedProfilePath() {
            return String((ShippedConfigDirectory() / "bots" / "MahjongBotNormal.xml").View());
        }

        /// The shipped file with `from` replaced by `to` at its first place, as a file of `folder`.
        ArenaPlayer PlayerOfChangedFile(const BECore::Tests::TestTempFolder& folder, const char* name, StringView from, StringView to) {
            std::expected<String, String> text = ReadTextFile(ShippedProfilePath());
            EXPECT_TRUE(text.has_value()) << text.error().c_str();
            if (!text.has_value()) {
                return {};
            }
            const size_t place = StringView(*text).find(from);
            EXPECT_NE(place, StringView::npos) << ToStd(from);
            if (place != StringView::npos) {
                text->replace(place, from.size(), to.data(), to.size());
            }
            return PlayerOfSpec(Format("normal@{}", folder.Write(name, *text)));
        }

        ArenaPlayer ShippedPlayer() {
            return PlayerOfSpec(Format("normal@{}", ShippedProfilePath()));
        }

        struct Comparison {
            int64_t turns = 0;
            int64_t windows = 0;
            int64_t differentActions = 0;
            /// The decisions after which the two rngs stand at different places.
            int64_t differentRngs = 0;
        };

        /**
         * Plays the hands of the seeds with `reference` on each seat in turn against `others`, and at every decision of every computer
         * seat asks the profiles of `reference` and of `data`, each with an rng of its own that starts as the seat's does.
         */
        Comparison Compare(int seeds, const ArenaPlayer& reference, const ArenaPlayer& data, const ArenaPlayer& others) {
            Comparison comparison;
            for (uint32_t seed = kFirstSeed; seed < kFirstSeed + static_cast<uint32_t>(seeds); ++seed) {
                for (Seat focus = 0; focus < kSeatCount; ++focus) {
                    ArenaPlayers players;
                    players.fill(others);
                    players[focus] = reference;
                    Array<MahjongRng, kSeatCount> referenceRngs{MahjongRng(SeatSeed(seed, 0)), MahjongRng(SeatSeed(seed, 1)), MahjongRng(SeatSeed(seed, 2)), MahjongRng(SeatSeed(seed, 3))};
                    Array<MahjongRng, kSeatCount> dataRngs = referenceRngs;
                    const HandObserver observer = [&](const HandModel& hand, Seat actor) {
                        if (!IsSeat(actor) || players[actor].random) {
                            return;
                        }
                        const TableView view = MakeTableView(hand, actor);
                        const bool turn = hand.GetPhase() == Phase::Discard;
                        const auto choose = turn ? &ChooseTurnAction : &ChooseClaimAction;
                        const HandAction expected = choose(view, referenceRngs[actor], reference.profile, nullptr);
                        const HandAction actual = choose(view, dataRngs[actor], data.profile, nullptr);
                        (turn ? comparison.turns : comparison.windows) += 1;
                        comparison.differentActions += actual == expected ? 0 : 1;
                        comparison.differentRngs += RngState(dataRngs[actor]) == RngState(referenceRngs[actor]) ? 0 : 1;
                    };
                    const std::expected<HandRecord, String> record = PlayArenaHand(seed, MahjongSettings{}, players, false, nullptr, &observer);
                    EXPECT_TRUE(record.has_value()) << record.error().c_str();
                }
            }
            return comparison;
        }

        void ExpectNoDifference(const Comparison& comparison, const String& what) {
            EXPECT_GT(comparison.turns, 0) << what.c_str();
            EXPECT_GT(comparison.windows, 0) << what.c_str();
            EXPECT_EQ(comparison.differentActions, 0) << what.c_str();
            EXPECT_EQ(comparison.differentRngs, 0) << what.c_str();
        }

        /// The shipped file against `normal`, and a copy of it that reads the danger against `normal:readDanger=1`, among four computers
        /// and against three random seats.
        void ExpectTheFilesDecideAsTheCode(int seeds) {
            const BECore::Tests::TestTempFolder folder("ArenaProfileEquality");
            const ArenaPlayer normal = NormalArenaPlayer();
            const ArenaPlayer data = ShippedPlayer();
            const ArenaPlayer reading = PlayerOfSpec(kReadingDanger);
            const ArenaPlayer readingData = PlayerOfChangedFile(folder, "reading.xml", R"(readDanger="0")", R"(readDanger="1")");
            ASSERT_NE(data.profile.rating, nullptr);
            ASSERT_TRUE(readingData.profile.readDanger);
            for (const ArenaPlayer& others : {normal, PlayerOfSpec("random")}) {
                const Comparison plain = Compare(seeds, normal, data, others);
                ExpectNoDifference(plain, Format("normal against {}", others.name));
                const Comparison danger = Compare(seeds, reading, readingData, others);
                ExpectNoDifference(danger, Format("{} against {}", reading.name, others.name));
                PrintLine("seeds {}, others {}: normal {} turns and {} windows, readDanger {} turns and {} windows; differences: {} actions, {} rng positions", seeds, others.name, plain.turns,
                          plain.windows, danger.turns, danger.windows, plain.differentActions + danger.differentActions, plain.differentRngs + danger.differentRngs);
            }
        }

    }  // namespace

    TEST(ArenaProfileEqualityTest, NormalAsDataDecidesAndDrawsAsNormalInEveryPosition) {
        ExpectTheFilesDecideAsTheCode(kSeeds);
    }

    TEST(ArenaProfileEqualityTest, DISABLED_NormalAsDataDecidesAndDrawsAsNormalOverAThousandSeeds) {
        ExpectTheFilesDecideAsTheCode(kAllSeeds);
    }

    // Without this the proof above would also pass if the comparison looked at nothing the orders decide.
    TEST(ArenaProfileEqualityTest, TheComparisonSeesAChangedKeyAndTheDangerRead) {
        const BECore::Tests::TestTempFolder folder("ArenaProfileEquality");
        const ArenaPlayer reversed = PlayerOfChangedFile(folder, "reversed.xml", R"(<key expr="-candidate.keep" />)", R"(<key expr="candidate.keep" />)");

        EXPECT_GT(Compare(kSeeds, NormalArenaPlayer(), reversed, NormalArenaPlayer()).differentActions, 0);
        EXPECT_GT(Compare(kSeeds, PlayerOfSpec(kReadingDanger), ShippedPlayer(), NormalArenaPlayer()).differentActions, 0);
    }

    TEST(ArenaProfileEqualityTest, TheReportOfTheFileUnderNormalsNameIsNormalsByteForByte) {
        ArenaPlayer named = ShippedPlayer();
        named.name = NormalArenaPlayer().name;
        for (const char* others : {"normal", "random"}) {
            ArenaConfig config;
            config.count = kSeeds;
            config.others = PlayerOfSpec(others);
            config.focus = {NormalArenaPlayer()};
            const std::expected<ArenaResult, String> code = RunArena(config);
            config.focus = {named};
            const std::expected<ArenaResult, String> data = RunArena(config);
            ASSERT_TRUE(code.has_value() && data.has_value()) << others;

            EXPECT_EQ(FormatArenaReport(*data), FormatArenaReport(*code)) << others;
            EXPECT_EQ(FormatArenaReportJson(*data), FormatArenaReportJson(*code)) << others;

            config.focus = {NormalArenaPlayer(), ShippedPlayer()};
            const std::expected<ArenaResult, String> both = RunArena(config);
            ASSERT_TRUE(both.has_value()) << others;
            for (const SeedMetric metric : {SeedMetric::PointsPerHand, SeedMetric::WinPercent, SeedMetric::GaveWinPercent}) {
                const MeanInterval difference = PairedDifference(both->focus[1], both->focus[0], metric);
                EXPECT_EQ(difference.n, static_cast<size_t>(kSeeds)) << others;
                EXPECT_EQ(difference.mean, 0.0) << others;
                EXPECT_EQ(difference.half, 0.0) << others;
            }
        }
    }

}  // namespace BECore::Mahjong::Arena
