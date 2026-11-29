#include "PracticePuzzle.h"

#include <Mahjong/Game/ComputerPlayer.h>
#include <Mahjong/Table/Hints.h>

namespace BECore::Mahjong {

    namespace {

        /// The golden-ratio step: neighbouring indices of one seed start the mixer far apart.
        constexpr uint32_t kSeedStride = 0x9E3779B9u;

        bool IsNearSevenPairs(const TableView& view) {
            if (!view.own.melds.empty()) {
                return false;
            }
            int pairs = 0;
            for (const uint8_t count : CountTiles(view.own.concealed)) {
                pairs += count >= kTilesInPair ? 1 : 0;
            }
            return pairs >= kPracticeNearSevenPairs;
        }

        void Hide(Vector<Tile>& tiles) {
            eastl::fill(tiles.begin(), tiles.end(), Tile{});
        }

        /// A concealed kong lies face down: the others see only that it is one.
        Meld HiddenKong() {
            Meld meld;
            meld.kind = MeldKind::Kong;
            meld.concealed = true;
            return meld;
        }

        /// Takes out of `state` everything `seat` cannot see. A meld stays in its place, so the indices of `moves` still hold.
        void HideFrom(Seat seat, HandState& state) {
            for (Seat other = 0; other < kSeatCount; ++other) {
                if (other == seat) {
                    continue;
                }
                PlayerHand& hand = state.hands[other];
                Hide(hand.concealed);
                for (Meld& meld : hand.melds) {
                    if (meld.concealed) {
                        meld = HiddenKong();
                    }
                }
            }
            Hide(state.loose);
            Hide(state.live);
            Hide(state.dead);
            state.claimStatus = {};
            state.claims = {};
            state.pendingTile = Tile{};
            state.result.reset();
            state.lastWindow.reset();
            state.windowSerial = 0;
        }

        /// For each event, whether a `Settlement` follows it before the next match starts: its hand is over.
        Vector<bool> SettledEvents(Span<const MatchLogEvent> events) {
            Vector<bool> settled(events.size(), false);
            bool over = false;
            for (size_t index = events.size(); index > 0; --index) {
                const MatchLogKind kind = events[index - 1].kind;
                settled[index - 1] = over;
                over = kind != MatchLogKind::Start && (over || kind == MatchLogKind::Settlement);
            }
            return settled;
        }

        /// The puzzles of the people's decisions in the settled hands, taken while a replay passes them.
        class PuzzleCollector final : public IReplayWatcher {
        public:
            PuzzleCollector(const Vector<bool>& settled, Vector<PracticePuzzle>& puzzles) : _settled(settled), _puzzles(puzzles) {}

            void BeforeAction(size_t index, const MatchLogEvent& event, const Match& match) override {
                if (event.by != SeatKind::Person || !_settled[index]) {
                    return;
                }
                if (Optional<PracticePuzzle> puzzle = MakePracticePuzzle(match, event.seat)) {
                    _puzzles.push_back(eastl::move(*puzzle));
                }
            }

        private:
            const Vector<bool>& _settled;
            Vector<PracticePuzzle>& _puzzles;
        };

        /// The hand of `match` played on by computers seeded `seed`: the first puzzle at turn `target` or later.
        Optional<PracticePuzzle> FirstPuzzleFrom(Match& match, uint32_t seed, int target) {
            ComputerTable computers(seed);
            HandModel& hand = match.Hand();
            int turn = 0;
            while (hand.GetPhase() != Phase::Finished) {
                if (hand.GetPhase() == Phase::Discard) {
                    if (turn >= target) {
                        if (Optional<PracticePuzzle> puzzle = MakePracticePuzzle(match, hand.CurrentSeat())) {
                            return puzzle;
                        }
                    }
                    ++turn;
                }
                if (!computers.Step(hand)) {
                    break;
                }
            }
            return std::nullopt;
        }

    }  // namespace

    bool IsClearBest(Span<const DiscardOption> rated) {
        if (rated.size() < 2) {
            return false;
        }
        const DiscardOption& best = rated[0];
        const DiscardOption& next = rated[1];
        if (next.shanten - best.shanten >= kPracticeShantenMargin) {
            return true;
        }
        return next.shanten == best.shanten && best.acceptance - next.acceptance >= kPracticeAcceptanceMargin;
    }

    Optional<PracticePuzzle> MakePracticePuzzle(const Match& match, Seat seat) {
        const HandModel& hand = match.Hand();
        if (hand.GetPhase() != Phase::Discard || hand.CurrentSeat() != seat) {
            return std::nullopt;
        }
        TableView view = MakeTableView(hand, seat);
        if (view.own.callingDeclared || HasDeclaredOpponent(view) || IsNearSevenPairs(view)) {
            return std::nullopt;
        }
        Optional<Explanation> explained = ExplainAdviceFor(view);
        if (!explained.has_value() || !explained->turn.has_value() || explained->turn->step != TurnStep::Discard) {
            return std::nullopt;
        }
        if (!IsClearBest(RateDiscards(CountTiles(view.own.concealed), MeldCountOf(view), view))) {
            return std::nullopt;
        }
        PracticePuzzle puzzle;
        puzzle.view = eastl::move(view);
        puzzle.explained = eastl::move(*explained);
        puzzle.table = hand.Capture();
        HideFrom(seat, puzzle.table);
        puzzle.handsPlayed = match.HandsPlayed();
        puzzle.east = match.East();
        puzzle.scores = match.Scores();
        puzzle.settings = match.GetSettings();
        return puzzle;
    }

    Vector<PracticePuzzle> PracticePuzzlesFromLog(Span<const MatchLogEvent> events) {
        const Vector<bool> settled = SettledEvents(events);
        Vector<PracticePuzzle> puzzles;
        PuzzleCollector collector(settled, puzzles);
        Match scratch;
        if (!ReplayMatchLog(events, scratch, nullptr, &collector)) {
            puzzles.clear();
        }
        return puzzles;
    }

    uint32_t PracticeSeed(uint32_t seed, uint32_t index) {
        MahjongRng mixer(seed ^ ((index + 1) * kSeedStride));
        return mixer.Below(std::numeric_limits<uint32_t>::max());
    }

    Optional<PracticePuzzle> PracticePuzzleFromSeed(uint32_t seed, Match* position) {
        for (int attempt = 0; attempt < kPracticeMaxAttempts; ++attempt) {
            const uint32_t handSeed = attempt == 0 ? seed : PracticeSeed(seed, static_cast<uint32_t>(attempt));
            Match match;
            if (!match.Start(MahjongSettings{}, handSeed)) {
                break;
            }
            MahjongRng rng(handSeed);
            const int target = kPracticeEarliestTurn + static_cast<int>(rng.Below(kPracticeLatestTurn - kPracticeEarliestTurn + 1));
            if (Optional<PracticePuzzle> puzzle = FirstPuzzleFrom(match, handSeed, target)) {
                if (position != nullptr) {
                    *position = eastl::move(match);
                }
                return puzzle;
            }
        }
        return std::nullopt;
    }

}  // namespace BECore::Mahjong
