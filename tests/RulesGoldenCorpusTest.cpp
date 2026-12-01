#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/MahjongSettings.h>
#include <tests/RulesGoldenSupport.h>

// The record of a wider corpus: hands made from seeds by the generator below, and in `golden/rules/corpus.txt` one hash per batch of the
// inputs it made and of their breakdowns under every rule set. The generator draws from `MahjongRng` only and reads no player, so one
// seed is one corpus on every platform. **A change of the generator changes every hash**: it is written again only while the C++ that
// scored it still stands.
//
// The order in which a call evaluates its arguments is the compiler's choice: every draw stands in a statement of its own.
namespace BECore::Mahjong::Tests {

    using BECore::Tests::At;

    namespace {

        constexpr const char* kRecord = "corpus hashes";
        constexpr const char* kFile = "corpus.txt";
        constexpr int kBatches = 16;
        constexpr int kInputsPerBatch = 500;
        constexpr uint32_t kFirstSeed = 20261201;
        /// A set that cannot be placed is drawn again; a hand that stays stuck keeps what it has.
        constexpr int kMaxSetDraws = 200;

        /// The kinds a hand is drawn from; a kind listed twice comes up twice as often.
        constexpr Array<const char*, 8> kThemes = {
            // anything, with the honours, the 1 and the 5 dots more often
            "1p 2p 3p 4p 5p 6p 7p 8p 9p 1s 2s 3s 4s 5s 6s 7s 8s 9s 1m 2m 3m 4m 5m 6m 7m 8m 9m Ew Sw Ww Nw Rd Wd Gd 1p 5p Ew Rd",
            // one suit
            "1p 2p 3p 4p 5p 6p 7p 8p 9p",
            // one suit and honours
            "1m 2m 3m 4m 5m 6m 7m 8m 9m Ew Sw Ww Nw Rd Wd Gd",
            // honours, now and then a pair of dots
            "Ew Sw Ww Nw Rd Wd Gd Ew Sw Ww Nw Rd Wd Gd Ew Sw Ww Nw Rd Wd Gd 1p 5p",
            // terminals, a few honours
            "1p 9p 1s 9s 1m 9m 1p 9p 1s 9s 1m 9m Ew Rd",
            // green
            "2s 3s 4s 6s 8s Gd 2s 3s 4s 6s 8s Gd 5s",
            // dragons beside one suit
            "Rd Wd Gd Rd Wd Gd Rd Wd Gd Rd Wd Gd 1p 2p 3p 4p 5p 6p 7p 8p 9p Ww",
            // winds beside a few others
            "Ew Sw Ww Nw Ew Sw Ww Nw Ew Sw Ww Nw 1p 5p Rd 7s",
        };

        [[nodiscard]] bool Chance(MahjongRng& rng, int percent) {
            return rng.Below(100) < static_cast<uint32_t>(percent);
        }

        template <typename T, size_t N>
        [[nodiscard]] T Pick(MahjongRng& rng, const Array<T, N>& values) {
            return values[rng.Below(static_cast<uint32_t>(N))];
        }

        [[nodiscard]] Tile Pick(MahjongRng& rng, const Vector<Tile>& pool) {
            return At(pool, rng.Below(static_cast<uint32_t>(pool.size())));
        }

        /// The kinds of the pool that still have `copies` free ones, each once per time the pool lists it.
        [[nodiscard]] Vector<Tile> Free(const Vector<Tile>& pool, const TileCounts& used, int copies) {
            Vector<Tile> free;
            for (const Tile tile : pool) {
                if (used[tile.Id()] + copies <= kCopiesPerTile) {
                    free.push_back(tile);
                }
            }
            return free;
        }

        void Conceal(PlayerHand& hand, TileCounts& used, Tile tile, int copies) {
            for (int copy = 0; copy < copies; ++copy) {
                hand.AddConcealed(tile);
                ++used[tile.Id()];
            }
        }

        /// A set from the pool, into a meld or into the concealed tiles; false when the draw does not fit.
        [[nodiscard]] bool AddSet(PlayerHand& hand, TileCounts& used, const Vector<Tile>& pool, MeldKind kind, bool meld, bool concealedKong, MahjongRng& rng) {
            const Tile first = Pick(rng, pool);
            if (kind == MeldKind::Chow) {
                if (!first.IsSuit() || first.Rank() > kLastChowStartRank) {
                    return false;
                }
                const Array<Tile, kTilesPerSet> members = ChowTiles(first);
                if (eastl::any_of(members.begin(), members.end(), [&used](Tile tile) { return used[tile.Id()] >= kCopiesPerTile; })) {
                    return false;
                }
                if (meld) {
                    hand.melds.push_back({MeldKind::Chow, false, first});
                }
                for (const Tile tile : members) {
                    if (meld) {
                        ++used[tile.Id()];
                    } else {
                        Conceal(hand, used, tile, 1);
                    }
                }
                return true;
            }
            const int copies = MeldTileCount(kind);
            if (used[first.Id()] + copies > kCopiesPerTile) {
                return false;
            }
            if (meld || kind == MeldKind::Kong) {
                hand.melds.push_back({kind, kind == MeldKind::Kong && concealedKong, first});
                used[first.Id()] = static_cast<uint8_t>(used[first.Id()] + copies);
            } else {
                Conceal(hand, used, first, copies);
            }
            return true;
        }

        void AddSetsAndPair(PlayerHand& hand, TileCounts& used, const Vector<Tile>& pool, MahjongRng& rng) {
            constexpr Array<int, 4> kMeldPercents = {0, 25, 50, 100};
            constexpr Array<int, 7> kKongPercents = {0, 0, 10, 10, 40, 40, 100};
            constexpr Array<int, 4> kChowPercents = {0, 30, 60, 90};
            const int melded = Pick(rng, kMeldPercents);
            const int kongs = Pick(rng, kKongPercents);
            const int chows = Pick(rng, kChowPercents);
            int sets = 0;
            for (int draw = 0; sets < kSetsInHand && draw < kMaxSetDraws; ++draw) {
                const bool kong = Chance(rng, kongs);
                const bool chow = Chance(rng, chows);
                const bool meld = Chance(rng, melded);
                const bool concealedKong = Chance(rng, 50);
                const MeldKind kind = kong ? MeldKind::Kong : (chow ? MeldKind::Chow : MeldKind::Pung);
                sets += AddSet(hand, used, pool, kind, meld, concealedKong, rng) ? 1 : 0;
            }
            if (const Vector<Tile> free = Free(pool, used, kTilesInPair); !free.empty()) {
                Conceal(hand, used, Pick(rng, free), kTilesInPair);
            }
        }

        /// Seven pairs of one suit or of honours; now and then of any kinds, which is no win.
        void AddSevenPairs(PlayerHand& hand, TileCounts& used, MahjongRng& rng) {
            const uint32_t group = rng.Below(5);
            Vector<Tile> pool;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                const bool of = group < kSuitCount ? id / kRanksPerSuit == group : (group == kSuitCount ? id >= kFirstWindId : true);
                if (of) {
                    pool.push_back(Tile{id});
                }
            }
            rng.Shuffle(pool);
            for (size_t pair = 0; pair < static_cast<size_t>(kPairsInSevenPairs); ++pair) {
                Conceal(hand, used, At(pool, pair), kTilesInPair);
            }
        }

        void AddThirteenOrphans(PlayerHand& hand, TileCounts& used, MahjongRng& rng) {
            Vector<Tile> orphans;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (Tile{id}.IsTerminal() || Tile{id}.IsHonour()) {
                    orphans.push_back(Tile{id});
                }
            }
            for (const Tile tile : orphans) {
                Conceal(hand, used, tile, 1);
            }
            Conceal(hand, used, Pick(rng, orphans), 1);
        }

        /// A hand that need not be a shape: kinds one to four at a time until the seat holds what a standing seat holds.
        void AddStandingTiles(PlayerHand& hand, TileCounts& used, const Vector<Tile>& pool, MahjongRng& rng) {
            constexpr Array<int, 8> kCopies = {1, 1, 2, 2, 2, 3, 3, 4};
            const int melds = static_cast<int>(rng.Below(kSetsInHand + 1));
            int sets = 0;
            for (int draw = 0; sets < melds && draw < kMaxSetDraws; ++draw) {
                const MeldKind kind = static_cast<MeldKind>(rng.Below(static_cast<uint32_t>(EnumUtils<MeldKind>::Count())));
                const bool concealedKong = Chance(rng, 50);
                sets += AddSet(hand, used, pool, kind, true, concealedKong, rng) ? 1 : 0;
            }
            int wanted = kWinningHandTiles - 1 - kTilesPerSet * sets;
            for (int draw = 0; wanted > 0 && draw < kMaxSetDraws; ++draw) {
                const Tile tile = Pick(rng, pool);
                const int most = eastl::min(wanted, kCopiesPerTile - used[tile.Id()]);
                const int copies = eastl::min(Pick(rng, kCopies), most);
                Conceal(hand, used, tile, copies);
                wanted -= copies;
            }
        }

        /// The winning tile and how it came: the loose tile and the last live tile are drawn by the winner itself.
        void SetWin(ScoreInput& input, const TileCounts& used, MahjongRng& rng) {
            input.won = true;
            input.result.kind = ResultKind::Win;
            Tile winning = Pick(rng, input.hand.concealed);
            // The two tiles that make a limit hand of the circumstances, whenever the hand has one
            for (const char* named : {"1p", "5p"}) {
                const Tile tile = TryParse(named).value_or(Tile{});
                const bool prefer = Chance(rng, 30);
                if (prefer && input.hand.CountConcealed(tile) > 0) {
                    winning = tile;
                }
            }
            input.result.winningTile = winning;
            input.result.source = static_cast<WinSource>(rng.Below(static_cast<uint32_t>(EnumUtils<WinSource>::Count())));
            if (input.result.source == WinSource::SelfDraw) {
                const uint32_t how = rng.Below(4);
                input.result.loose = how == 0;
                input.result.lastLiveTile = how == 1;
            }
            // The winner holds at least one copy, so at most the others lie open.
            input.visibleWinningTileCopies = static_cast<int>(rng.Below(static_cast<uint32_t>(kCopiesPerTile - used[winning.Id()] + 1)));
        }

        [[nodiscard]] ScoreInput MakeCorpusInput(MahjongRng& rng) {
            constexpr Array<int, 14> kLimits = {500, 500, 500, 500, 500, 300, 1000, 305, 37, 7, 0, -5, kMaxLimit, std::numeric_limits<int>::max()};
            ScoreInput input;
            TileCounts used{};
            const Vector<Tile> pool = ParseTiles(Pick(rng, kThemes)).value_or(Vector<Tile>{});
            const bool wins = Chance(rng, 70);
            if (wins) {
                const uint32_t shape = rng.Below(20);
                if (shape == 0) {
                    AddThirteenOrphans(input.hand, used, rng);
                } else if (shape <= 2) {
                    AddSevenPairs(input.hand, used, rng);
                } else {
                    AddSetsAndPair(input.hand, used, pool, rng);
                }
                // Now and then a tile is another one, so that the winner's tiles make no shape.
                if (Chance(rng, 4) && !input.hand.concealed.empty()) {
                    const Tile gone = Pick(rng, input.hand.concealed);
                    const Vector<Tile> free = Free(pool, used, 1);
                    if (!free.empty()) {
                        const Tile other = Pick(rng, free);
                        EXPECT_TRUE(input.hand.RemoveConcealed(gone));
                        --used[gone.Id()];
                        Conceal(input.hand, used, other, 1);
                    }
                }
            } else {
                AddStandingTiles(input.hand, used, pool, rng);
            }
            if (Chance(rng, 30)) {
                Vector<Tile> bonus;
                for (uint8_t id = kFirstFlowerId; id < kTileIdCount; ++id) {
                    bonus.push_back(Tile{id});
                }
                rng.Shuffle(bonus);
                bonus.resize(1 + rng.Below(kBonusCount));
                input.hand.bonus = bonus;
            }
            input.seatWind = static_cast<Wind>(rng.Below(kWindCount));
            input.roundWind = static_cast<Wind>(rng.Below(kWindCount));
            input.hand.callingDeclared = Chance(rng, 30);
            input.hand.callingAtDiscardCount = static_cast<int>(rng.Below(3));
            input.limit = Pick(rng, kLimits);
            if (wins && !input.hand.concealed.empty()) {
                SetWin(input, used, rng);
            }
            return input;
        }

        [[nodiscard]] Vector<ScoreInput> MakeBatch(int batch) {
            MahjongRng rng(kFirstSeed + static_cast<uint32_t>(batch));
            Vector<ScoreInput> inputs;
            inputs.reserve(kInputsPerBatch);
            for (int index = 0; index < kInputsPerBatch; ++index) {
                inputs.push_back(MakeCorpusInput(rng));
            }
            return inputs;
        }

        /// The stored line of a batch: `<what>/<batch> <hash>`.
        [[nodiscard]] String HashLine(StringView what, int batch, uint64_t hash) {
            return Format("{}/{:02} {:016x}", what, batch, hash);
        }

        [[nodiscard]] String InputsLine(int batch, const Vector<ScoreInput>& inputs) {
            uint64_t hash = GoldenHash("");
            for (const ScoreInput& input : inputs) {
                hash = GoldenHash("\n", GoldenHash(GoldenInputText("-", input), hash));
            }
            return HashLine("inputs", batch, hash);
        }

        [[nodiscard]] String ScoresLine(const char* set, int batch, const Vector<ScoreInput>& inputs) {
            const RulePreset& rules = GoldenPreset(set);
            uint64_t hash = GoldenHash("");
            for (const ScoreInput& input : inputs) {
                hash = GoldenHash("\n", GoldenHash(GoldenBreakdownText("-", GoldenScore(input, rules)), hash));
            }
            return HashLine(set, batch, hash);
        }

        /// The stored line of the case `<what>/<batch>`; empty when there is none.
        [[nodiscard]] String StoredLine(const String& file, StringView actual) {
            for (const StringView line : GoldenLinesOf(file)) {
                if (GoldenCaseOf(line) == GoldenCaseOf(actual)) {
                    return String(line);
                }
            }
            return String();
        }

        class RulesGoldenCorpusRecord : public ::testing::TestWithParam<const char*> {};

    }  // namespace

    // A failure here is the generator's or the platform's, not the scoring's.
    TEST(RulesGoldenCorpusTest, TheGeneratorMakesTheRecordedInputs) {
        const String file = ReadGoldenRules(kFile);
        for (int batch = 0; batch < kBatches; ++batch) {
            const String actual = InputsLine(batch, MakeBatch(batch));
            ASSERT_TRUE(SameGoldenLine(kRecord, "none", Format("inputs of batch {}", batch), StoredLine(file, actual), actual));
        }
    }

    TEST_P(RulesGoldenCorpusRecord, EveryBatchHashesAsStored) {
        const char* const set = GetParam();
        const String file = ReadGoldenRules(kFile);
        for (int batch = 0; batch < kBatches; ++batch) {
            const String actual = ScoresLine(set, batch, MakeBatch(batch));
            EXPECT_TRUE(SameGoldenLine(kRecord, set, Format("batch {}", batch), StoredLine(file, actual), actual));
        }
    }

    INSTANTIATE_TEST_SUITE_P(RulesGoldenCorpusSets, RulesGoldenCorpusRecord, ::testing::ValuesIn(kGoldenRuleSets), GoldenSetTestName);

    TEST(RulesGoldenCorpusTest, EveryKindOccursUnderTheClassic) {
        const RulePreset& classic = GoldenPreset("classic");
        Array<int, EnumUtils<ScoreKind>::Count()> seen{};
        for (int batch = 0; batch < kBatches; ++batch) {
            for (const ScoreInput& input : MakeBatch(batch)) {
                for (const ScoreLine& line : GoldenScore(input, classic).lines) {
                    ++seen[static_cast<size_t>(line.kind)];
                }
            }
        }
        for (const ScoreKind kind : EnumUtils<ScoreKind>::Values()) {
            EXPECT_GT(seen[static_cast<size_t>(kind)], 0) << Format("{}", EnumUtils<ScoreKind>::ToString(kind)).c_str();
        }
    }

    TEST(RulesGoldenCorpusTest, DISABLED_WriteCorpusHashes) {
        Vector<Vector<ScoreInput>> batches;
        String text;
        for (int batch = 0; batch < kBatches; ++batch) {
            batches.push_back(MakeBatch(batch));
            text += InputsLine(batch, At(batches, batch)) + "\n";
        }
        for (const char* const set : kGoldenRuleSets) {
            for (int batch = 0; batch < kBatches; ++batch) {
                text += ScoresLine(set, batch, At(batches, batch)) + "\n";
            }
        }
        WriteGoldenRules(kFile, text);
    }

}  // namespace BECore::Mahjong::Tests
