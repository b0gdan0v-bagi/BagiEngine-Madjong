#include "OwnDraws.h"

#include <BECore/Memory/ArenaAllocator.h>
#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/ComputerClaim.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/Score.h>

namespace BECore::Mahjong {

    namespace {

        /// The memo key: the concealed counts, the copies drawn on the line per kind, the draws used.
        using StateKey = Array<uint8_t, 2 * kKindCount + 1>;

        /// A key mixed eight bytes at a time. The tables below are only looked up, never walked, so no answer depends on the hash.
        struct BytesHash {
            template <size_t N>
            size_t operator()(const Array<uint8_t, N>& key) const noexcept {
                constexpr uint64_t kMultiplier = 0x9E3779B97F4A7C15ull;
                constexpr int kHighBits = 32;
                uint64_t hash = N;
                for (size_t at = 0; at < N; at += sizeof(uint64_t)) {
                    uint64_t word = 0;
                    std::memcpy(&word, key.data() + at, eastl::min(sizeof(word), N - at));
                    hash = (hash ^ word) * kMultiplier;
                    hash ^= hash >> kHighBits;
                }
                return static_cast<size_t>(hash);
            }
        };

        /// What the search asks about one concealed hand again and again, made on first use. A hand meets itself on lines that differ
        /// only in what was drawn, so each part is a pure function of the counts and the evaluator's melds.
        ///
        /// The winning tiles and the standing score of one hand come back on many lines, so they are kept; the score of a win
        /// (`WinScore`) depends on the line, so it is not. The shanten is not kept: its lookup costs less than finding the hand here.
        /// `WinningTiles` is not skipped for a hand whose shanten is above 0, because seven pairs and thirteen orphans wait with a
        /// high shanten.
        struct HandFacts {
            /// `NotWinningValue` of the hand as it stands.
            Optional<int64_t> notWinning;
            /// `WinningTiles` of the hand (3n + 1 tiles).
            Optional<ArenaVector<Tile>> winning;
            /// `ImprovingTiles` of the hand (3n + 1 tiles).
            Optional<ArenaVector<Tile>> improving;
            /// For a hand of 3n + 2 tiles: the kinds whose discard leaves the lowest shanten, in the order of the ids.
            Optional<ArenaVector<uint8_t>> lowestDiscards;
        };

        /// The value of a state per unit of the probability of reaching it. All sums, so two values add and a value scales by a chance.
        struct Value {
            /// The chance (over `kOwnDrawsProbBase`) that the seat wins, and the same weighted by the score of the win.
            int64_t winMass = 0;
            int64_t winScoreMass = 0;
            /// Milli-points from the wins, and from every other outcome (another seat wins, the hand is drawn).
            int64_t winPay = 0;
            int64_t rest = 0;

            [[nodiscard]] int64_t Expected() const noexcept {
                return winPay + rest;
            }
        };

        /// `prob` (over `kOwnDrawsProbBase`) of `value`.
        int64_t ProbTimes(int64_t prob, int64_t value) noexcept {
            return RoundedDivSigned(prob * value, kOwnDrawsProbBase);
        }

        Value Scaled(const Value& value, int64_t prob) noexcept {
            return {ProbTimes(prob, value.winMass), ProbTimes(prob, value.winScoreMass), ProbTimes(prob, value.winPay), ProbTimes(prob, value.rest)};
        }

        void Add(Value& total, const Value& part) noexcept {
            total.winMass += part.winMass;
            total.winScoreMass += part.winScoreMass;
            total.winPay += part.winPay;
            total.rest += part.rest;
        }

        /// The copies drawn on the line so far, per kind and together (kept, so no node sums 34 kinds).
        struct Line {
            TileCounts drawn{};
            int drawnTotal = 0;
        };

        /// The search of one call. Holds the view and the memo, in the scratch memory of the thread; nothing outlives the call. Two of
        /// them end in the reverse order they were made, as locals do.
        class Evaluator {
        public:
            Evaluator(const TableView& view, int depth, bool discardWins, int extraDraws = 0)
                : _view(view), _depth(depth), _discardWins(discardWins), _meldCount(MeldCountOf(view)), _meldTiles(CountMeldTiles(view.own.melds)), _root(CountTiles(view.own.concealed)),
                  _east(view.seatWind == Wind::East), _extraDraws(extraDraws), _draws(view.liveCount / kSeatCount + extraDraws) {
                int declared = 0;
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    declared += (seat != view.seat && view.seats[seat].callingDeclared) ? 1 : 0;
                }
                // `_alive[i]` for 0..draws + 1, so a closed form never calls `Alive` (which walks i steps).
                for (int i = 0; i <= _draws + 1; ++i) {
                    _alive.push_back(Alive(i, declared));
                }
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    _unseen[id] = UnseenCopies(view, Tile{id});
                    _unseenTotal += _unseen[id];
                    _openCopies[id] = view.visible[id] - _root[id];
                }
                for (const Meld& meld : view.own.melds) {
                    if (meld.concealed) {
                        _openCopies[meld.first.Id()] -= kCopiesPerTile;
                    }
                }
                _input.hand = view.own;
                _input.seatWind = view.seatWind;
                _input.roundWind = view.roundWind;
                _input.rules = view.rules;
                _input.limit = AssumedLimit(view.rules);
            }

            /// The value of the hand `counts` (3n + 1 tiles, after a discard) with nothing drawn yet, as declared when it waits.
            Value Start(const TileCounts& counts) {
                return Evaluate(counts, Line{}, 0);
            }

            /// As `Start`, but a root that waits is **not** declared with this discard: it cannot win in the first round (a self-draw
            /// and a mahjong claim need the declaration), so the round is lost and the hand is declared by a later discard. The root is
            /// expanded over every draw that has an unseen copy (the wait can change, not only improve), each followed by the best
            /// discard that declares; below it nothing differs from `Start`. What the lost round costs comes out of the scoring: the
            /// later declaration is one more own discard in `callingAtDiscardCount` (`WinScore`) and the horizon is one round shorter.
            Value StartUndeclared(const TileCounts& counts) {
                const Line root;
                if (_draws < 1 || UnseenTotal(root) <= 0 || WinningOf(counts, _facts[counts]).empty()) {
                    return Start(counts);
                }
                const int64_t total = UnseenTotal(root);
                Value value;
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    const int unseen = Unseen(root, id);
                    if (unseen > 0) {
                        Add(value, Scaled(AfterDrawThenDeclare(counts, root, 0, id), RoundedDiv(unseen * kOwnDrawsProbBase, total)));
                    }
                }
                return value;
            }

        private:
            /// The copies of kind `id` still unseen once the draws of the line are taken out.
            [[nodiscard]] int Unseen(const Line& line, uint8_t id) const {
                const int unseen = _unseen[id] - line.drawn[id];
                return unseen > 0 ? unseen : 0;
            }

            [[nodiscard]] int UnseenTotal(const Line& line) const noexcept {
                return _unseenTotal - line.drawnTotal;
            }

            /// What a hand standing at `score` is worth when another seat wins. A few scores come back all the time, and the value is a
            /// whole table settled three times.
            [[nodiscard]] int64_t NotWinningAt(int score) {
                return KeptPay(_notWinningPays, score, [&] { return NotWinningValue(score, _east, _view.rules); });
            }

            /// What a win of `score` pays, kept as in `NotWinningAt`.
            [[nodiscard]] int64_t WinPayAt(int score, WinSource source) {
                return KeptPay(source == WinSource::SelfDraw ? _drawPays : _discardPays, score, [&] { return WinPayoff(score, _east, source, _view.rules); });
            }

            // `facts` is the entry of `counts` in `_facts`.

            [[nodiscard]] int64_t NotWinningOf(const TileCounts& counts, HandFacts& facts) {
                if (!facts.notWinning.has_value()) {
                    facts.notWinning = NotWinningAt(StandingScore(counts));
                }
                return *facts.notWinning;
            }

            [[nodiscard]] const ArenaVector<Tile>& WinningOf(const TileCounts& counts, HandFacts& facts) {
                if (!facts.winning.has_value()) {
                    const Vector<Tile> winning = WinningTiles(counts, _meldCount, _meldTiles, _view.rules.sevenPairsAnySuits);
                    facts.winning.emplace(winning.begin(), winning.end());
                }
                return *facts.winning;
            }

            [[nodiscard]] const ArenaVector<Tile>& ImprovingOf(const TileCounts& counts, HandFacts& facts) {
                if (!facts.improving.has_value()) {
                    const FixedVector<Tile, kKindCount> improving = FixedImprovingTiles(counts, _meldCount);
                    facts.improving.emplace(improving.begin(), improving.end());
                }
                return *facts.improving;
            }

            /// The kinds whose discard from `hand` (3n + 2 tiles) leaves the lowest shanten.
            [[nodiscard]] const ArenaVector<uint8_t>& LowestDiscardsOf(const TileCounts& hand) {
                Optional<ArenaVector<uint8_t>>& slot = _facts[hand].lowestDiscards;
                if (slot.has_value()) {
                    return *slot;
                }
                const ShantenHand held(hand, _meldCount);
                FixedVector<uint8_t, kWinningHandTiles> lowest;
                int lowestShanten = 0;
                for (uint8_t discard = 0; discard < kKindCount; ++discard) {
                    if (hand[discard] == 0) {
                        continue;
                    }
                    const int shanten = held.ShantenWithout(discard);
                    if (lowest.empty() || shanten < lowestShanten) {
                        lowestShanten = shanten;
                        lowest.clear();
                    }
                    if (shanten == lowestShanten) {
                        lowest.push_back(discard);
                    }
                }
                slot.emplace(lowest.begin(), lowest.end());
                return *slot;
            }

            /// Makes `counts` the concealed tiles of `_input`, sorted.
            void HoldInInput(const TileCounts& counts) {
                Vector<Tile>& concealed = _input.hand.concealed;
                concealed.clear();
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    for (int copy = 0; copy < counts[id]; ++copy) {
                        concealed.push_back(Tile{id});
                    }
                }
            }

            /// The score of the hand `counts` as it stands (it does not win).
            [[nodiscard]] int StandingScore(const TileCounts& counts) {
                BE_PROFILE_SCOPE("OwnDraws::StandingScore");
                HoldInInput(counts);
                _input.hand.callingDeclared = _view.own.callingDeclared;
                _input.hand.callingAtDiscardCount = _view.own.callingAtDiscardCount;
                _input.won = false;
                // Nothing of the win scored before: a formula of the rules may read the facts of a win in any hand.
                _input.result = HandResult{};
                _input.visibleWinningTileCopies = 0;
                return ScoreSeat(_input).score;
            }

            /// The breakdown of the hand `counts` that wins with `tile` (a self-draw, or the discard of another seat), declared with the
            /// discard number `used` of the line.
            [[nodiscard]] ScoreBreakdown WinScore(const TileCounts& counts, const TileCounts& drawn, int used, Tile tile, WinSource source) {
                BE_PROFILE_SCOPE("OwnDraws::WinScore");
                const uint8_t id = tile.Id();
                HoldInInput(counts);
                _input.hand.AddConcealed(tile);
                _input.hand.callingDeclared = true;
                _input.hand.callingAtDiscardCount = _view.own.callingDeclared ? _view.own.callingAtDiscardCount : _view.own.discardCount + used;
                _input.won = true;
                _input.result.kind = ResultKind::Win;
                _input.result.winner = _view.seat;
                _input.result.winningTile = tile;
                _input.result.source = source;
                // The score does not depend on whose discard it is; any other seat will do.
                _input.result.from = source == WinSource::SelfDraw ? _view.seat : NextSeat(_view.seat);
                // The copies lying open: the pile and the open melds as the view shows them, and what the line has discarded (the root
                // hand and the draws of the line, less the hand now).
                _input.visibleWinningTileCopies = _openCopies[id] + _root[id] + drawn[id] - counts[id];
                return ScoreSeat(_input);
            }

            /// The unseen winning copies of a hand that waits and the mean score and payoff of a win with one of them, by what the win is
            /// (a self-draw or a discard of another seat), weighted by the copies. A kind whose win does not reach the minimum of the
            /// rules is no winning one, and none is where the declared hand may not win that way.
            struct WinKinds {
                int64_t copies = 0;
                int64_t meanScore = 0;
                int64_t meanPay = 0;
            };

            [[nodiscard]] WinKinds MeanWin(const TileCounts& counts, const Line& line, int used, const ArenaVector<Tile>& winning, WinSource source) {
                int64_t scoreSum = 0;
                int64_t paySum = 0;
                WinKinds kinds;
                if (!MaySeatWin(_view.rules, true, source)) {
                    return kinds;
                }
                for (const Tile tile : winning) {
                    const int unseen = Unseen(line, tile.Id());
                    if (unseen > 0) {
                        const ScoreBreakdown win = WinScore(counts, line.drawn, used, tile, source);
                        if (!ReachesMinimum(_view.rules, win)) {
                            continue;
                        }
                        kinds.copies += unseen;
                        scoreSum += unseen * static_cast<int64_t>(win.score);
                        paySum += unseen * WinPayAt(win.score, source);
                    }
                }
                kinds.meanScore = kinds.copies > 0 ? RoundedDiv(scoreSum, kinds.copies) : 0;
                kinds.meanPay = kinds.copies > 0 ? RoundedDiv(paySum, kinds.copies) : 0;
                return kinds;
            }

            /// The closed form of a hand that waits, after `used` draws, over the draws the wall leaves: a draw wins with the chance `p`
            /// of the unseen winning copies, the hand does not change, and what is left of the chance is another seat's win (the standing
            /// hand, worth `notWinning`) or a drawn hand. With `discardWins` each round also starts with the three discards of the
            /// others, which win with `DiscardRoundChance(p)` (scored as a win on a discard) before the seat draws; the first
            /// `_extraDraws` draws (a kong's loose tile) come with no discard before them.
            [[nodiscard]] Value Waiting(const TileCounts& counts, const Line& line, int used, const ArenaVector<Tile>& winning, int64_t notWinning) {
                const WinKinds drawKinds = MeanWin(counts, line, used, winning, WinSource::SelfDraw);
                const int64_t total = UnseenTotal(line);
                const auto shareOf = [total](int64_t copies) -> int64_t { return (copies > 0 && total > 0) ? RoundedDiv(copies * kOwnDrawsProbBase, total) : 0; };
                const int64_t chance = shareOf(drawKinds.copies);
                WinKinds discardKinds;
                int64_t discardChance = 0;
                if (_discardWins) {
                    // The rules may leave other kinds to a discard than to a draw.
                    discardKinds = MeanWin(counts, line, used, winning, WinSource::Discard);
                    discardChance = DiscardRoundChance(shareOf(discardKinds.copies));
                }

                int64_t drawMass = 0;
                int64_t discardMass = 0;
                int64_t stay = kOwnDrawsProbBase;  // the chance that the hand has not won after the rounds so far
                for (int draw = used + 1; draw <= _draws; ++draw) {
                    if (_discardWins && draw > _extraDraws) {
                        discardMass += ProbTimes(ProbTimes(_alive[draw - 1], stay), discardChance);
                        stay = ProbTimes(stay, kOwnDrawsProbBase - discardChance);
                    }
                    drawMass += ProbTimes(ProbTimes(_alive[draw - 1], stay), chance);
                    stay = ProbTimes(stay, kOwnDrawsProbBase - chance);
                }
                const int64_t winMass = drawMass + discardMass;
                const int64_t reachedEnd = ProbTimes(_alive[_draws], stay);
                const int64_t others = eastl::max<int64_t>(0, _alive[used] - winMass - reachedEnd);

                Value value;
                value.winMass = winMass;
                value.winScoreMass = drawMass * drawKinds.meanScore + discardMass * discardKinds.meanScore;
                value.winPay = ProbTimes(drawMass, drawKinds.meanPay) + ProbTimes(discardMass, discardKinds.meanPay);
                value.rest = ProbTimes(others, notWinning);
                return value;
            }

            /// The value after the draw of `id`: the best discard among those that leave the lowest shanten.
            [[nodiscard]] Value AfterDraw(const TileCounts& counts, const Line& line, int used, uint8_t id) {
                TileCounts hand = counts;
                ++hand[id];
                Line nowDrawn = line;
                ++nowDrawn.drawn[id];
                ++nowDrawn.drawnTotal;
                Value best;
                bool any = false;
                for (const uint8_t discard : LowestDiscardsOf(hand)) {
                    --hand[discard];
                    const Value value = Evaluate(hand, nowDrawn, used + 1);
                    ++hand[discard];
                    if (!any || value.Expected() > best.Expected()) {
                        best = value;
                        any = true;
                    }
                }
                return best;
            }

            /// The value after the draw of `id` of a waiting hand that is not declared yet: the best of the discards that leave a waiting
            /// hand (the discard that declares). Throwing the drawn tile is one of them, so there is always one; `AfterDraw` is only the
            /// guard of a caller that gives a hand that does not wait.
            [[nodiscard]] Value AfterDrawThenDeclare(const TileCounts& counts, const Line& line, int used, uint8_t id) {
                TileCounts hand = counts;
                ++hand[id];
                Line nowDrawn = line;
                ++nowDrawn.drawn[id];
                ++nowDrawn.drawnTotal;
                Value best;
                bool any = false;
                for (uint8_t discard = 0; discard < kKindCount; ++discard) {
                    if (hand[discard] == 0) {
                        continue;
                    }
                    --hand[discard];
                    if (!WinningOf(hand, _facts[hand]).empty()) {
                        const Value value = Evaluate(hand, nowDrawn, used + 1);
                        if (!any || value.Expected() > best.Expected()) {
                            best = value;
                            any = true;
                        }
                    }
                    ++hand[discard];
                }
                return any ? best : AfterDraw(counts, line, used, id);
            }

            /// The value of the hand `counts` (after a discard) once `used` draws have been made, per unit of the chance of getting here.
            Value Evaluate(const TileCounts& counts, const Line& line, int used) {
                StateKey key{};
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    key[id] = counts[id];
                    key[kKindCount + id] = line.drawn[id];
                }
                key[2 * kKindCount] = static_cast<uint8_t>(used);
                const auto found = _memo.find(key);
                if (found != _memo.end()) {
                    return found->second;
                }

                HandFacts& facts = _facts[counts];
                const int64_t notWinning = NotWinningOf(counts, facts);
                Value value;
                // Another seat won between the last draw and this one: the standing hand pays.
                value.rest = used > 0 ? ProbTimes(_alive[used - 1] - _alive[used], notWinning) : 0;
                if (used < _draws) {
                    const ArenaVector<Tile>& winning = WinningOf(counts, facts);
                    if (!winning.empty()) {
                        Add(value, Waiting(counts, line, used, winning, notWinning));
                    } else if (used < _depth && UnseenTotal(line) > 0) {
                        Add(value, Expand(counts, line, used, ImprovingOf(counts, facts)));
                    } else {
                        // The search stops here: no win from now on, another seat wins or the hand is drawn.
                        value.rest += ProbTimes(_alive[used] - _alive[_draws], notWinning);
                    }
                }
                _memo[key] = value;
                return value;
            }

            /// The draw after `used` draws of a hand that does not wait: the improving kinds branch, the rest leaves the hand as it is.
            [[nodiscard]] Value Expand(const TileCounts& counts, const Line& line, int used, const ArenaVector<Tile>& improving) {
                const int64_t total = UnseenTotal(line);
                Value value;
                int64_t branched = 0;
                for (const Tile tile : improving) {
                    const int unseen = Unseen(line, tile.Id());
                    if (unseen > 0) {
                        const int64_t chance = RoundedDiv(unseen * kOwnDrawsProbBase, total);
                        Add(value, Scaled(AfterDraw(counts, line, used, tile.Id()), chance));
                        branched += chance;
                    }
                }
                const int64_t unchanged = eastl::max<int64_t>(0, kOwnDrawsProbBase - branched);
                Add(value, Scaled(Evaluate(counts, line, used + 1), unchanged));
                return value;
            }

            /// A payment by the score it is of.
            struct ScorePay {
                int score = 0;
                int64_t pay = 0;
            };

            /// The payment of `score` in `kept`, made by `make` the first time.
            template <class Make>
            static int64_t KeptPay(Vector<ScorePay>& kept, int score, Make&& make) {
                for (const ScorePay& entry : kept) {
                    if (entry.score == score) {
                        return entry.pay;
                    }
                }
                kept.push_back({score, make()});
                return kept.back().pay;
            }

            const TableView& _view;
            int _depth = 0;
            bool _discardWins = false;
            int _meldCount = 0;
            TileCounts _meldTiles{};
            TileCounts _root{};
            bool _east = false;
            /// The draws that follow no discard of the others: the loose tile of a kong.
            int _extraDraws = 0;
            /// The draws the seat has left at the start: the wall's hard limit.
            int _draws = 0;
            Vector<int64_t> _alive;
            Array<int, kKindCount> _unseen{};
            int _unseenTotal = 0;
            Array<int, kKindCount> _openCopies{};
            /// The hand being scored: the melds, the winds and the rules stay, each score writes the rest.
            ScoreInput _input;
            Vector<ScorePay> _notWinningPays;
            Vector<ScorePay> _drawPays;
            Vector<ScorePay> _discardPays;
            /// Before the tables below: what they hold is given back at once when the search ends.
            ScratchScope _scratch;
            ArenaHashMap<StateKey, Value, BytesHash> _memo;
            /// A node table: the lists of a hand stay where they are while the search below adds hands.
            ArenaHashMap<TileCounts, HandFacts, BytesHash> _facts;
        };

        DiscardValue MakeDiscardValue(Tile tile, const Value& value) {
            DiscardValue result;
            result.tile = tile;
            result.winChance = static_cast<int>(eastl::clamp<int64_t>(value.winMass, 0, kOwnDrawsProbBase));
            result.meanWinScore = value.winMass > 0 ? static_cast<int>(RoundedDiv(value.winScoreMass, value.winMass)) : 0;
            const int64_t notWinning = kOwnDrawsProbBase - result.winChance;
            result.valueWhenNotWinning = notWinning > 0 ? RoundedDivSigned(value.rest * kOwnDrawsProbBase, notWinning) : 0;
            result.expected = value.Expected();
            return result;
        }

        bool IsOwnDiscardTurn(const TableView& view) noexcept {
            return view.phase == Phase::Discard && IsSeat(view.seat) && view.currentSeat == view.seat;
        }

        /// A rated discard with what breaks the ties of its expected value.
        struct Ranked {
            DiscardValue value;
            int order = 0;  // the position in the order the ties are kept in: lower first
        };

        Vector<DiscardValue> BestFirst(Vector<Ranked> ranked) {
            eastl::sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) { return a.value.expected != b.value.expected ? a.value.expected > b.value.expected : a.order < b.order; });
            Vector<DiscardValue> values;
            for (const Ranked& entry : ranked) {
                values.push_back(entry.value);
            }
            return values;
        }

        /// The candidates of `ValueDiscards` rated; `values` are `ValueTilesOf(view)`. With `undeclaredRoot` a discard that leaves a
        /// waiting hand does not declare it (`Evaluator::StartUndeclared`).
        Vector<DiscardValue> RateListedDiscards(const TableView& view, const OwnDrawsModel& model, const ValueTiles& values, bool undeclaredRoot) {
            if (model.depth < 1 || !IsOwnDiscardTurn(view)) {
                return {};
            }
            BE_PROFILE_SCOPE("OwnDraws::Discards");
            Array<bool, kKindCount> listed{};
            for (const HandAction& action : view.legal) {
                if (action.kind == ActionKind::Discard && !action.declareCalling && action.tile.IsPlayable()) {
                    listed[action.tile.Id()] = true;
                }
            }
            TileCounts counts = CountTiles(view.own.concealed);
            // The chooser's order; the best shanten and the slack are those of the listed discards.
            Vector<DiscardOption> options;
            for (const DiscardOption& option : RateDiscards(counts, MeldCountOf(view), view, values)) {
                if (listed[option.tile.Id()]) {
                    options.push_back(option);
                }
            }
            if (options.empty()) {
                return {};
            }
            const int bestShanten = options.front().shanten;
            Evaluator evaluator(view, eastl::min(model.depth, kOwnDrawsMaxDepth), model.discardWins);
            Vector<Ranked> ranked;
            for (const DiscardOption& option : options) {
                if (option.shanten > bestShanten + kSearchShantenSlack || static_cast<int>(ranked.size()) >= kOwnDrawsMaxCandidates) {
                    continue;
                }
                --counts[option.tile.Id()];
                ranked.push_back({MakeDiscardValue(option.tile, undeclaredRoot ? evaluator.StartUndeclared(counts) : evaluator.Start(counts)), static_cast<int>(ranked.size())});
                ++counts[option.tile.Id()];
            }
            return BestFirst(eastl::move(ranked));
        }

    }  // namespace

    Vector<DiscardValue> ValueDiscards(const TableView& view, int depth) {
        return ValueDiscards(view, OwnDrawsModel{.depth = depth});
    }

    Vector<DiscardValue> ValueDiscards(const TableView& view, const OwnDrawsModel& model) {
        return RateListedDiscards(view, model, ValueTilesOf(view), false);
    }

    Vector<DiscardValue> ValueLater(const TableView& view, const OwnDrawsModel& model) {
        const bool declares = eastl::any_of(view.legal.begin(), view.legal.end(), [](const HandAction& action) { return action.kind == ActionKind::Discard && action.declareCalling; });
        if (!declares) {
            return {};
        }
        if (!MayWinUndeclared(view.rules)) {
            return RateListedDiscards(view, model, ValueTilesOf(view), true);
        }
        // Not declaring now loses no round here, only the double of a declaration with the first discard.
        TableView undeclared = view;
        undeclared.rules.doubles.callingFirstHand = 0;
        return RateListedDiscards(undeclared, model, ValueTilesOf(undeclared), false);
    }

    Vector<DiscardValue> ValueWaits(const TableView& view, const OwnDrawsModel& model) {
        if (!IsOwnDiscardTurn(view)) {
            return {};
        }
        // The order of the ties: the most unseen winning copies, the lowest `KeepValue`, the lowest tile id.
        Vector<WaitingDiscard> waiting = WaitingDiscards(view, true, false, model.waitsReachMinimum);
        eastl::sort(waiting.begin(), waiting.end(), [](const WaitingDiscard& a, const WaitingDiscard& b) {
            if (a.copies != b.copies) {
                return a.copies > b.copies;
            }
            return a.keep != b.keep ? a.keep < b.keep : a.tile.Id() < b.tile.Id();
        });
        TileCounts counts = CountTiles(view.own.concealed);
        Evaluator evaluator(view, 0, model.discardWins);
        Vector<Ranked> ranked;
        for (const WaitingDiscard& discard : waiting) {
            --counts[discard.tile.Id()];
            ranked.push_back({MakeDiscardValue(discard.tile, evaluator.Start(counts)), static_cast<int>(ranked.size())});
            ++counts[discard.tile.Id()];
        }
        return BestFirst(eastl::move(ranked));
    }

    int64_t ValueOfHeldHand(const TableView& view, int extraDraws, const OwnDrawsModel& model) {
        if (!IsSeat(view.seat)) {
            return 0;
        }
        Evaluator evaluator(view, eastl::clamp(model.depth, 0, kOwnDrawsMaxDepth), model.discardWins, eastl::max(0, extraDraws));
        return evaluator.Start(CountTiles(view.own.concealed)).Expected();
    }

    Vector<ClaimValue> ValueClaims(const TableView& view, const OwnDrawsModel& model) {
        if (model.depth < 1 || view.phase != Phase::Claim || !IsSeat(view.seat) || view.seat == view.currentSeat) {
            return {};
        }
        const bool anyClaim = eastl::any_of(view.legal.begin(), view.legal.end(), [](const HandAction& action) { return action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong; });
        if (!anyClaim) {
            return {};
        }
        BE_PROFILE_SCOPE("OwnDraws::Claims");
        struct Ranked {
            ClaimValue claim;
            int order = 0;
        };
        Vector<Ranked> ranked;
        // A claim changes neither the winds nor the rules, so every hand after one is rated by these.
        const ValueTiles valueTiles = ValueTilesOf(view);
        // The pass first: it holds a tie, so a claim in front of it is worth strictly more.
        const OwnDrawsModel held{.depth = eastl::min(model.depth, kOwnDrawsMaxDepth), .discardWins = model.discardWins};
        {
            Evaluator evaluator(view, held.depth, held.discardWins);
            ranked.push_back({{HandAction::MakePass(), MakeDiscardValue(Tile{}, evaluator.Start(CountTiles(view.own.concealed)))}, 0});
        }
        for (const HandAction& action : view.legal) {
            if (action.kind != ActionKind::Claim || action.claim == ClaimKind::Mahjong || WastesRedFive(view, action)) {
                continue;
            }
            const TableView after = ViewAfterClaim(view, action);
            if (action.claim == ClaimKind::Kong) {
                // The loose tile is the first of the draws, of the searched ones too (`ValueClaims` in the header; the convention of
                // `RateWaitingKong`), the best discard follows it.
                Evaluator evaluator(after, held.depth, held.discardWins, kKongLooseDraws);
                ranked.push_back({{action, MakeDiscardValue(Tile{}, evaluator.Start(CountTiles(after.own.concealed)))}, static_cast<int>(ranked.size())});
                continue;
            }
            const Vector<DiscardValue> discards = RateListedDiscards(after, held, valueTiles, false);
            if (!discards.empty()) {
                ranked.push_back({{action, discards.front()}, static_cast<int>(ranked.size())});
            }
        }
        eastl::sort(ranked.begin(), ranked.end(),
                    [](const Ranked& a, const Ranked& b) { return a.claim.value.expected != b.claim.value.expected ? a.claim.value.expected > b.claim.value.expected : a.order < b.order; });
        Vector<ClaimValue> values;
        for (const Ranked& entry : ranked) {
            values.push_back(entry.claim);
        }
        return values;
    }

}  // namespace BECore::Mahjong
