#include "ScoreReading.h"

#include <Mahjong/Game/HandShape.h>

namespace BECore::Mahjong {

    namespace {

        ScoreSetFacts MakeSetFacts(MeldKind kind, Tile first, bool concealed) {
            ScoreSetFacts set;
            set.kind = kind;
            set.concealed = concealed;
            set.first = ScoreTileFactsOf(first);
            return set;
        }

        void AddReading(ScoreReadingFacts reading, ScoreHandFacts& hand) {
            reading.complete = reading.sets.size() == static_cast<size_t>(kSetsInHand) && reading.pair.valid;
            hand.readings.push_back(eastl::move(reading));
        }

        ScoreReadingFacts ReadMelds(const PlayerHand& hand) {
            ScoreReadingFacts reading;
            for (const Meld& meld : hand.melds) {
                reading.sets.push_back(MakeSetFacts(meld.kind, meld.first, meld.concealed));
            }
            return reading;
        }

        bool HoldsTile(const ScoreSetFacts& set, Tile tile) noexcept {
            if (set.kind != MeldKind::Chow) {
                return SameKind(set.first.tile, tile);
            }
            for (const Tile member : ChowTiles(set.first.tile)) {
                if (SameKind(member, tile)) {
                    return true;
                }
            }
            return false;
        }

        /// The wait a chow or a pung says when the winning tile completed it.
        WaitShape WaitOfSet(const ScoreSetFacts& set, Tile winning) noexcept {
            if (set.kind != MeldKind::Chow) {
                return WaitShape::Shanpon;
            }
            const int first = set.first.tile.Rank();
            const int rank = winning.Rank();
            if (rank == first + 1) {
                return WaitShape::Kanchan;
            }
            // The 3 of 123 and the 7 of 789 are the one end their two other tiles take
            const bool edge = (first == 1 && rank == first + kTilesPerSet - 1) || (first == kLastChowStartRank && rank == first);
            return edge ? WaitShape::Penchan : WaitShape::Ryanmen;
        }

        /// The readings of a decomposition of the winner's concealed tiles: one per place the winning tile may sit when a claim made the
        /// win (that set is open) or the rules ask for the wait, else one. A winning tile found nowhere (it is not in the hand) gives
        /// the plain reading.
        void AddDecompositionReadings(const ScoreInput& input, const ScoreReadingFacts& melds, const Decomposition& found, ScoreHandFacts& hand) {
            ScoreReadingFacts base = melds;
            for (const ShapeSet& set : found.sets) {
                base.sets.push_back(MakeSetFacts(set.kind, set.first, true));
            }
            base.pair = ScoreTileFactsOf(found.pair);

            const Tile winning = input.result.winningTile;
            const bool claimed = input.result.source != WinSource::SelfDraw;
            const bool waits = input.rules.waitShapes;
            const size_t firstConcealedSet = melds.sets.size();
            bool placed = false;
            if ((claimed || waits) && winning.IsValid()) {
                for (size_t index = firstConcealedSet; index < base.sets.size(); ++index) {
                    if (HoldsTile(base.sets[index], winning)) {
                        ScoreReadingFacts reading = base;
                        reading.sets[index].concealed = !claimed;
                        if (waits) {
                            reading.wait = WaitOfSet(reading.sets[index], winning);
                        }
                        AddReading(eastl::move(reading), hand);
                        placed = true;
                    }
                }
                // The winning tile as the pair completes no set: every set stays concealed.
                if (SameKind(found.pair, winning)) {
                    ScoreReadingFacts reading = base;
                    if (waits) {
                        reading.wait = WaitShape::Tanki;
                    }
                    AddReading(eastl::move(reading), hand);
                    placed = true;
                }
            }
            if (!placed) {
                AddReading(eastl::move(base), hand);
            }
        }

        /// What the pair rows give for a pair of `tile`.
        int PairWorth(const ScoreInput& input, const ScoreRuleTable& table, const ScoreHandFacts& hand, const ScoreTileFacts& tile) {
            const Context context = MakeScorePairContext(input.rules, hand, tile);
            int points = 0;
            for (const ScoreLineRow& row : table.Rows(ScoreGroup::Pair)) {
                if (row.when.value.Evaluate(context)) {
                    points += eastl::clamp(row.points.value.Evaluate(context), 0, kMaxLinePoints);
                }
            }
            return points;
        }

        /// The reading of a hand as it stands (see `FillScoreHandFacts`).
        ScoreReadingFacts ReadStandingHand(const ScoreInput& input, const ScoreRuleTable& table, const ScoreHandFacts& hand) {
            ScoreReadingFacts reading = ReadMelds(input.hand);
            const TileCounts counts = CountTiles(input.hand.concealed);
            int bestPairPoints = 0;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                const Tile tile{id};
                if (counts[id] >= kTilesPerSet) {
                    reading.sets.push_back(MakeSetFacts(MeldKind::Pung, tile, true));
                } else if (counts[id] == kTilesInPair) {
                    const ScoreTileFacts& facts = ScoreTileFactsOf(tile);
                    const int points = PairWorth(input, table, hand, facts);
                    if (points > bestPairPoints) {
                        bestPairPoints = points;
                        reading.pair = facts;
                    }
                }
            }
            return reading;
        }

        void AddReadings(const ScoreInput& input, const ScoreRuleTable& table, ScoreHandFacts& hand) {
            if (input.won) {
                const ScoreReadingFacts melds = ReadMelds(input.hand);
                const int setsNeeded = kSetsInHand - static_cast<int>(input.hand.melds.size());
                for (const Decomposition& found : Decompose(CountTiles(input.hand.concealed), setsNeeded)) {
                    AddDecompositionReadings(input, melds, found, hand);
                }
            }
            if (hand.readings.empty()) {
                // Where seven pairs of any suits win, such a winner is read as no sets and no pair, so no pair row adds to it.
                const bool winsByPairs = input.won && input.rules.sevenPairsAnySuits && hand.sevenPairs;
                AddReading(winsByPairs ? ScoreReadingFacts{} : ReadStandingHand(input, table, hand), hand);
            }
        }

        /// Whether the hand before the winning tile waits on exactly one kind, and that kind is the winning tile. A kind the seat cannot
        /// win on (all four copies in its hand and melds) is not a wait (`WinningTiles`). False for a winning tile that is not in the
        /// concealed tiles.
        bool WaitsOnlyForTheWinningTile(const ScoreInput& input) {
            const Tile winning = input.result.winningTile;
            if (!winning.IsPlayable()) {
                return false;
            }
            TileCounts before = CountTiles(input.hand.concealed);
            if (before[winning.Id()] == 0) {
                return false;
            }
            --before[winning.Id()];
            const Vector<Tile> waits = WinningTiles(before, static_cast<int>(input.hand.melds.size()), CountMeldTiles(input.hand.melds), input.rules.sevenPairsAnySuits);
            return waits.size() == 1 && SameKind(waits[0], winning);
        }

        /// The suits and honours of the tiles the seat holds; a chow lies in one suit, so the first tile of a meld tells.
        void AddSuits(const PlayerHand& hand, ScoreHandFacts& facts) noexcept {
            uint32_t suits = 0;
            const auto look = [&suits, &facts](Tile tile) {
                if (tile.IsHonour()) {
                    facts.honours = true;
                } else if (tile.IsSuit()) {
                    suits |= 1u << static_cast<uint32_t>(tile.Suit());
                }
            };
            for (const Tile tile : hand.concealed) {
                look(tile);
            }
            for (const Meld& meld : hand.melds) {
                look(meld.first);
            }
            facts.suits = std::popcount(suits);
        }

        /// The tile `indicator` points at: the next of its suit (1 after 9), of the winds (East, South, West, North) or of the
        /// dragons (red, white, green), the first after the last. Invalid for an indicator that is no playable tile.
        Tile DoraOf(Tile indicator) noexcept {
            const auto nextOf = [indicator](int first, int count) { return Tile{static_cast<uint8_t>(first + (indicator.Id() - first + 1) % count)}; };
            if (indicator.IsSuit()) {
                return nextOf(indicator.Id() - indicator.Rank() + 1, kRanksPerSuit);
            }
            if (indicator.IsWind()) {
                return nextOf(kFirstWindId, kWindCount);
            }
            return indicator.IsDragon() ? nextOf(kFirstDragonId, kDragonCount) : Tile{};
        }

        int CountDora(const TileCounts& held, const DoraIndicators& indicators) noexcept {
            int count = 0;
            for (const Tile indicator : indicators) {
                if (const Tile dora = DoraOf(indicator); dora.IsValid()) {
                    count += held[dora.Id()];
                }
            }
            return count;
        }

        int CountRedFives(const PlayerHand& hand) noexcept {
            const auto concealed = eastl::count_if(hand.concealed.begin(), hand.concealed.end(), [](Tile tile) { return tile.IsRed(); });
            const auto melded = eastl::count_if(hand.melds.begin(), hand.melds.end(), [](const Meld& meld) { return meld.red; });
            return static_cast<int>(concealed + melded);
        }

        /// The held tiles, a kong's four included, and the dora among them.
        void AddHeldTiles(const ScoreInput& input, ScoreHandFacts& facts) {
            TileCounts held = CountTiles(input.hand.concealed);
            const TileCounts melded = CountMeldTiles(input.hand.melds);
            for (uint8_t id = 0; id < kKindCount; ++id) {
                held[id] = static_cast<uint8_t>(held[id] + melded[id]);
                for (int copy = 0; copy < held[id]; ++copy) {
                    facts.held.push_back(ScoreTileFactsOf(Tile{id}));
                }
            }
            facts.dora = CountDora(held, input.doraIndicators);
            facts.uraDora = CountDora(held, input.uraIndicators);
            facts.redDora = CountRedFives(input.hand);
        }

        void AddMeldAndBonusCounts(const PlayerHand& hand, ScoreHandFacts& facts) noexcept {
            for (const Meld& meld : hand.melds) {
                if (!meld.concealed) {
                    ++facts.openMelds;
                }
            }
            for (const Tile tile : hand.bonus) {
                if (!tile.IsBonus()) {
                    continue;
                }
                if (tile.Id() >= kFirstSeasonId) {
                    ++facts.seasons;
                } else {
                    ++facts.flowers;
                }
            }
        }

    }  // namespace

    void FillScoreHandFacts(const ScoreInput& input, const ScoreRuleTable& table, ScoreHandFacts& hand) {
        hand.won = input.won;
        if (input.won) {
            hand.source = input.result.source;
            hand.loose = input.result.loose;
            hand.lastLiveTile = input.result.lastLiveTile;
            hand.ippatsu = input.ippatsu;
            hand.doubleCalling = input.doubleCalling;
            hand.firstTurn = input.firstTurn;
            hand.lastDiscard = input.lastDiscard;
            hand.winning = ScoreTileFactsOf(input.result.winningTile);
            hand.onlyWinningTile = WaitsOnlyForTheWinningTile(input);
            hand.visibleWinningCopies = input.visibleWinningTileCopies;
        }
        SetScoreHandWinds(hand, input.seatWind, input.roundWind);
        hand.callingDeclared = input.hand.callingDeclared;
        hand.callingAtDiscardCount = input.hand.callingAtDiscardCount;
        AddSuits(input.hand, hand);
        const bool noMeld = input.hand.melds.empty();
        const TileCounts concealed = CountTiles(input.hand.concealed);
        hand.sevenPairs = noMeld && IsSevenPairs(concealed, input.rules.sevenPairsAnySuits);
        hand.thirteenOrphans = noMeld && IsThirteenOrphans(concealed);
        AddHeldTiles(input, hand);
        AddMeldAndBonusCounts(input.hand, hand);
        // Last: the pair rows of a standing hand read the facts above.
        AddReadings(input, table, hand);
    }

}  // namespace BECore::Mahjong
