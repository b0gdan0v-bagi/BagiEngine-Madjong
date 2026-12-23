#include "AnalyzerPosition.h"

#include <BECore/File/TextReader.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerWorld.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/Wall.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>

namespace BECore::Mahjong::Analyzer {

    namespace {

        using Failure = std::unexpected<String>;

        // ---------------------------------------------------------------------------------------------------------------------------
        // Positions from a log
        // ---------------------------------------------------------------------------------------------------------------------------

        String ReplayText(const ReplayError& error) {
            return Format("the log does not replay: event {} ({})", error.index, EnumUtils<ReplayProblem>::ToString(error.problem));
        }

        /// The indexes of the `Action` events of hand number `hand`, in log order. Hand K is what follows K-1 `Settlement` events.
        std::expected<Vector<size_t>, String> ActionEventsOfHand(const Vector<MatchLogEvent>& events, int hand) {
            int settlements = 0;
            for (const MatchLogEvent& event : events) {
                settlements += event.kind == MatchLogKind::Settlement ? 1 : 0;
            }
            if (hand < 1 || hand > settlements + 1) {
                return Failure(Format("hand {} is out of range: the hands of this log are numbered 1..{} (hand K is what follows K-1 settlements)", hand, settlements + 1));
            }
            Vector<size_t> actions;
            int current = 1;
            for (size_t index = 0; index < events.size(); ++index) {
                if (events[index].kind == MatchLogKind::Settlement) {
                    ++current;
                } else if (events[index].kind == MatchLogKind::Action && current == hand) {
                    actions.push_back(index);
                }
            }
            if (actions.empty()) {
                return Failure(Format("hand {} has no action in this log", hand));
            }
            return actions;
        }

        /// A fresh `Match` that has replayed the events before `end`.
        std::expected<Match, String> ReplayedBefore(const Vector<MatchLogEvent>& events, size_t end) {
            Match match;
            if (const ReplayStatus replayed = ReplayMatchLog(Span<const MatchLogEvent>(events.data(), end), match); !replayed) {
                return Failure(ReplayText(replayed.error()));
            }
            return match;
        }

        std::expected<LogPosition, String> MakeLogPosition(const HandModel& model, const MatchLogEvent& event, size_t eventIndex, int hand, int actionIndex) {
            if (!IsSeat(event.seat)) {
                return Failure(Format("event {} names seat {}, which is no seat", eventIndex, event.seat));
            }
            LogPosition position;
            position.view = MakeTableView(model, event.seat);
            if (position.view.legal.empty()) {
                return Failure(Format("seat {} has nothing to decide before event {} (the log does not match the rules here)", event.seat, eventIndex));
            }
            position.seat = event.seat;
            position.by = event.by;
            position.logged = event.action;
            position.hand = hand;
            position.actionIndex = actionIndex;
            position.rulesName = model.GetSettings().rulesName;
            return position;
        }

        // ---------------------------------------------------------------------------------------------------------------------------
        // Positions from the tile notation
        // ---------------------------------------------------------------------------------------------------------------------------

        using Words = Vector<StringView>;
        using Problem = Optional<String>;

        constexpr char kCommentMark = '#';
        constexpr StringView kBlanks = " \t\r";
        constexpr StringView kFromWord = "from";
        constexpr StringView kFirstWord = "first";
        constexpr StringView kNoneWord = "none";
        constexpr StringView kRedWord = "red";
        constexpr int kMeldLimit = kSetsInHand;
        constexpr int kBonusCopies = 1;

        String LineError(int line, const String& text) {
            return Format("line {}: {}", line, text.c_str());
        }

        Optional<Seat> ParseSeat(StringView word) {
            const Optional<int> number = Tools::ParseWhole<int>(word);
            return number.has_value() && IsSeat(*number) ? number : std::nullopt;
        }

        /// What a seat is given in the text.
        struct SeatDraft {
            Vector<Meld> melds;
            Vector<Tile> discards;
            Vector<Tile> bonus;
            bool hasDiscards = false;
            bool hasBonus = false;
            bool calling = false;
            bool callingFirst = false;
            int callingLine = 0;
        };

        /// Everything the text says, before it is checked as a whole.
        struct Draft {
            Seat seat = 0;
            Optional<Seat> east;
            Optional<Wind> round;
            Optional<Phase> phase;
            Vector<Tile> hand;
            int handLine = 0;
            Tile drew;
            bool drewNone = false;
            bool hasDrew = false;
            int drewLine = 0;
            Tile pending;
            Seat pendingFrom = kNoSeat;
            int pendingLine = 0;
            Optional<int> wall;
            int wallLine = 0;
            Vector<Tile> dora;
            int doraLine = 0;
            Array<SeatDraft, kSeatCount> seats;
            /// The copies named so far, per tile id; a kind has four, a bonus tile one.
            Array<int, kTileIdCount> used{};
            /// `RuleSet::redFives` of the position: one of the four fives of a suit is then the red one.
            bool redFives = false;
            /// The red fives named so far, per suit; they count in `used` too.
            Array<int, kSuitCount> usedRed{};
            bool seenSeat = false;
            bool seenEast = false;
        };

        /// The red fives of `tile`'s suit named so far; `tile` is a suit five.
        int& RedUsed(Draft& draft, Tile tile) noexcept {
            return draft.usedRed[static_cast<size_t>(tile.Suit()) - 1];
        }

        /// Notes a copy of `tile` as named; the problem when the set has no such face or no further copy of it.
        Problem Take(Draft& draft, int line, Tile tile) {
            if (tile.IsRed() && !draft.redFives) {
                return LineError(line, Format("the rules have no red five: '{}'", ToString(tile)));
            }
            const bool shared = draft.redFives && tile.IsSuit() && tile.Rank() == Tile::kRedRank;
            const int limit = tile.IsBonus() ? kBonusCopies : tile.IsRed() ? 1 : kCopiesPerTile - (shared ? 1 : 0);
            ++draft.used[tile.Id()];
            const int ofFace = tile.IsRed() ? ++RedUsed(draft, tile) : draft.used[tile.Id()] - (shared ? RedUsed(draft, tile) : 0);
            if (ofFace > limit) {
                return LineError(line, Format("more than {} copies of {}", limit, ToString(tile)));
            }
            return std::nullopt;
        }

        /// Reads `words[from..)` as playable tiles (or bonus tiles) and notes them; the problem names the line.
        Problem TakeTiles(Draft& draft, int line, const Words& words, size_t from, bool bonus, Vector<Tile>& out) {
            for (size_t i = from; i < words.size(); ++i) {
                const Optional<Tile> tile = TryParse(words[i]);
                if (!tile.has_value() || tile->IsBonus() != bonus) {
                    return LineError(line, Format("'{}' is not {} tile in the notation of Tile.h", words[i], bonus ? "a flower or season" : "a playable"));
                }
                if (const Problem problem = Take(draft, line, *tile)) {
                    return problem;
                }
                out.push_back(*tile);
            }
            return std::nullopt;
        }

        Problem ParseMeld(Draft& draft, int line, const Words& words) {
            constexpr size_t kMinWords = 4;
            constexpr size_t kFromWords = 6;
            const bool saysRed = words.size() > kMinWords && words.back() == kRedWord;
            const size_t count = words.size() - (saysRed ? 1 : 0);
            if (count != kMinWords && count != kFromWords) {
                return LineError(line, Format("meld needs a seat, chow|pung|kong|ckong, a tile and optionally 'from <seat>' and 'red'"));
            }
            const Optional<Seat> owner = ParseSeat(words[1]);
            if (!owner.has_value()) {
                return LineError(line, Format("'{}' is not a seat (0..3)", words[1]));
            }
            Meld meld;
            const StringView kind = words[2];
            if (kind == "chow") {
                meld.kind = MeldKind::Chow;
            } else if (kind == "pung") {
                meld.kind = MeldKind::Pung;
            } else if (kind == "kong" || kind == "ckong") {
                meld.kind = MeldKind::Kong;
                meld.concealed = kind == "ckong";
            } else {
                return LineError(line, Format("'{}' is not a meld kind (chow, pung, kong, ckong)", kind));
            }
            const Optional<Tile> tile = TryParse(words[3]);
            if (!tile.has_value() || !tile->IsPlayable()) {
                return LineError(line, Format("'{}' is not a playable tile", words[3]));
            }
            meld.first = tile->Plain();
            meld.claimed = *tile;
            Optional<Seat> from;
            if (count == kFromWords) {
                from = words[4] == kFromWord ? ParseSeat(words[5]) : std::nullopt;
                if (!from.has_value() || *from == *owner || meld.concealed) {
                    return LineError(line, Format("'{} {}' is not 'from' and another seat (0..3), or the meld is a concealed kong", words[4], words[5]));
                }
                meld.from = *from;
                meld.fromDiscard = true;
            } else {
                meld.from = *owner;
            }
            const bool chow = meld.kind == MeldKind::Chow;
            if (chow) {
                if (!tile->IsSuit() || tile->Rank() > kLastChowStartRank) {
                    return LineError(line, Format("a chow starts at a suit tile of rank 1..{}, not {}", kLastChowStartRank, words[3]));
                }
                if (from.has_value() && NextSeat(*from) != *owner) {
                    return LineError(line, Format("a chow is only claimed from the seat before: seat {} cannot take it from seat {}", *owner, *from));
                }
            }
            const int rank = meld.first.Rank();
            const bool holdsFive = meld.first.IsSuit() && rank <= Tile::kRedRank && Tile::kRedRank < rank + (chow ? kTilesPerSet : 1);
            if (saysRed && !holdsFive) {
                return LineError(line, Format("'red' needs a meld that holds a five"));
            }
            // A kong holds every copy of its tile, the red one with them.
            meld.red = saysRed || tile->IsRed() || (draft.redFives && meld.kind == MeldKind::Kong && holdsFive);
            // The claimed tile of a chow is taken as its lowest: a five there is the only one the chow holds.
            if (meld.red && chow && meld.fromDiscard && rank == Tile::kRedRank) {
                meld.claimed = Tile::RedFive(meld.first.Suit());
            }
            for (const Tile face : MeldFaces(meld)) {
                if (const Problem problem = Take(draft, line, face)) {
                    return problem;
                }
            }
            SeatDraft& seat = draft.seats[*owner];
            if (static_cast<int>(seat.melds.size()) >= kMeldLimit) {
                return LineError(line, Format("seat {} has more than {} melds", *owner, kMeldLimit));
            }
            seat.melds.push_back(meld);
            return std::nullopt;
        }

        /// One line of the text. `words[0]` is the key.
        Problem ApplyLine(Draft& draft, int line, const Words& words) {
            const StringView key = words[0];
            const auto needSeat = [&](size_t index) -> Optional<Seat> { return index < words.size() ? ParseSeat(words[index]) : std::nullopt; };
            const auto once = [&](bool& seen) -> Problem {
                if (seen) {
                    return LineError(line, Format("'{}' is given twice", key));
                }
                seen = true;
                return std::nullopt;
            };

            if (key == "seat" || key == "east") {
                bool& seen = key == "seat" ? draft.seenSeat : draft.seenEast;
                if (const Problem again = once(seen)) {
                    return again;
                }
                const Optional<Seat> seat = words.size() == 2 ? needSeat(1) : std::nullopt;
                if (!seat.has_value()) {
                    return LineError(line, Format("{} needs one seat number 0..3", key));
                }
                if (key == "seat") {
                    draft.seat = *seat;
                } else {
                    draft.east = *seat;
                }
                return std::nullopt;
            }
            if (key == "round") {
                const Optional<Wind> wind = words.size() == 2 ? EnumUtils<Wind>::Cast(words[1]) : std::nullopt;
                if (!wind.has_value() || draft.round.has_value()) {
                    return LineError(line, Format("round needs one wind (East, South, West, North), once"));
                }
                draft.round = wind;
                return std::nullopt;
            }
            if (key == "phase") {
                if (draft.phase.has_value() || words.size() != 2) {
                    return LineError(line, Format("phase needs one word (discard or claim), once"));
                }
                if (words[1] == "discard") {
                    draft.phase = Phase::Discard;
                } else if (words[1] == "claim") {
                    draft.phase = Phase::Claim;
                } else {
                    return LineError(line, Format("phase '{}' cannot be written: use discard or claim (a position in a robbed-kong window comes from a log)", words[1]));
                }
                return std::nullopt;
            }
            if (key == "hand") {
                if (draft.handLine != 0) {
                    return LineError(line, Format("'hand' is given twice"));
                }
                draft.handLine = line;
                if (words.size() < 2) {
                    return LineError(line, Format("hand needs tiles"));
                }
                return TakeTiles(draft, line, words, 1, false, draft.hand);
            }
            if (key == "dora") {
                if (draft.doraLine != 0) {
                    return LineError(line, Format("'dora' is given twice"));
                }
                draft.doraLine = line;
                if (words.size() < 2) {
                    return LineError(line, Format("dora needs tiles"));
                }
                return TakeTiles(draft, line, words, 1, false, draft.dora);
            }
            if (key == "drew") {
                if (draft.hasDrew || words.size() != 2) {
                    return LineError(line, Format("drew needs one tile or 'none', once"));
                }
                draft.hasDrew = true;
                draft.drewLine = line;
                if (words[1] == kNoneWord) {
                    draft.drewNone = true;
                    return std::nullopt;
                }
                const Optional<Tile> tile = TryParse(words[1]);
                if (!tile.has_value() || !tile->IsPlayable()) {
                    return LineError(line, Format("'{}' is not a playable tile", words[1]));
                }
                draft.drew = *tile;
                return std::nullopt;
            }
            if (key == "meld") {
                return ParseMeld(draft, line, words);
            }
            if (key == "discards" || key == "bonus") {
                const Optional<Seat> seat = needSeat(1);
                if (!seat.has_value()) {
                    return LineError(line, Format("{} needs a seat 0..3 first", key));
                }
                SeatDraft& target = draft.seats[*seat];
                const bool bonus = key == "bonus";
                if (bonus && words.size() < 3) {
                    return LineError(line, Format("bonus needs a seat and tiles"));
                }
                bool& seen = bonus ? target.hasBonus : target.hasDiscards;
                if (const Problem again = once(seen)) {
                    return LineError(line, Format("{} of seat {} is given twice", key, *seat));
                }
                return TakeTiles(draft, line, words, 2, bonus, bonus ? target.bonus : target.discards);
            }
            if (key == "pending") {
                const Optional<Tile> tile = words.size() == 4 ? TryParse(words[1]) : std::nullopt;
                const Optional<Seat> from = words.size() == 4 && words[2] == kFromWord ? needSeat(3) : std::nullopt;
                if (draft.pendingLine != 0 || !tile.has_value() || !tile->IsPlayable() || !from.has_value()) {
                    return LineError(line, Format("pending needs 'pending <tile> from <seat>', once"));
                }
                if (const Problem problem = Take(draft, line, *tile)) {
                    return problem;
                }
                draft.pending = *tile;
                draft.pendingFrom = *from;
                draft.pendingLine = line;
                return std::nullopt;
            }
            if (key == "calling") {
                const Optional<Seat> seat = needSeat(1);
                const bool first = words.size() == 3 && words[2] == kFirstWord;
                if (!seat.has_value() || (words.size() != 2 && !first)) {
                    return LineError(line, Format("calling needs a seat and optionally 'first'"));
                }
                SeatDraft& target = draft.seats[*seat];
                if (target.calling) {
                    return LineError(line, Format("calling of seat {} is given twice", *seat));
                }
                target.calling = true;
                target.callingFirst = first;
                target.callingLine = line;
                return std::nullopt;
            }
            if (key == "wall") {
                const Optional<int> count = words.size() == 2 ? Tools::ParseWhole<int>(words[1]) : std::nullopt;
                if (draft.wall.has_value() || !count.has_value() || *count < 0) {
                    return LineError(line, Format("wall needs one number of live tiles, once"));
                }
                draft.wall = count;
                draft.wallLine = line;
                return std::nullopt;
            }
            return LineError(line, Format("unknown key '{}'", key));
        }

        /// The text split into lines of words; empty lines and comments are gone. `numbers` holds the 1-based number of each kept line.
        void SplitLines(StringView text, Vector<Words>& lines, Vector<int>& numbers) {
            TextReader reader(text);
            int number = 0;
            while (const Optional<StringView> read = reader.ReadLine()) {
                StringView line = *read;
                ++number;
                if (const size_t comment = line.find(kCommentMark); comment != StringView::npos) {
                    line = line.substr(0, comment);
                }
                Words words;
                size_t at = line.find_first_not_of(kBlanks);
                while (at != StringView::npos) {
                    const size_t stop = line.find_first_of(kBlanks, at);
                    words.push_back(line.substr(at, stop == StringView::npos ? StringView::npos : stop - at));
                    at = stop == StringView::npos ? stop : line.find_first_not_of(kBlanks, stop);
                }
                if (!words.empty()) {
                    lines.push_back(eastl::move(words));
                    numbers.push_back(number);
                }
            }
        }

        /// The state of the position as the text describes it, with the unseen tiles dealt in a fixed order.
        std::expected<HandState, String> BuildState(Draft& draft, const MahjongSettings& settings) {
            if (draft.handLine == 0) {
                return Failure(String("the position has no 'hand' line"));
            }
            const Phase phase = draft.phase.value_or(Phase::Discard);
            const bool claim = phase == Phase::Claim;
            if (claim && draft.pendingLine == 0) {
                return Failure(String("phase claim needs a 'pending <tile> from <seat>' line"));
            }
            if (!claim && draft.pendingLine != 0) {
                return Failure(LineError(draft.pendingLine, String("'pending' belongs to phase claim")));
            }
            if (claim && draft.hasDrew) {
                return Failure(LineError(draft.drewLine, String("'drew' belongs to phase discard")));
            }
            if (claim && draft.pendingFrom == draft.seat) {
                return Failure(LineError(draft.pendingLine, Format("the seat cannot claim its own discard (seat {})", draft.seat)));
            }
            const Seat east = draft.east.value_or(draft.seat);

            // The seat's own hand: its size follows the phase.
            const SeatDraft& own = draft.seats[draft.seat];
            const int ownTiles = static_cast<int>(draft.hand.size()) + kTilesPerSet * static_cast<int>(own.melds.size());
            const int expectedTiles = claim ? kDealtTiles : kDealtTiles + 1;
            if (ownTiles != expectedTiles) {
                return Failure(LineError(draft.handLine, Format("the hand has {} concealed tiles and {} melds, which makes {} tiles; a {} position holds {}", draft.hand.size(), own.melds.size(),
                                                                ownTiles, claim ? "claim" : "discard", expectedTiles)));
            }

            HandState state;
            state.settings = settings;
            state.settings.flowers = settings.rules.flowers;
            for (const SeatDraft& seat : draft.seats) {
                state.settings.flowers = state.settings.flowers || seat.hasBonus;
            }
            state.seatWinds = MakeSeatWinds(east);
            state.roundWind = draft.round.value_or(Wind::East);
            state.east = east;

            // The indicators are the public part of the dead wall: one of them at least, one more per kong on the table at most.
            if (settings.rules.doraWall) {
                if (draft.doraLine == 0) {
                    return Failure(String("the position has no 'dora' line, which the rules need: the open indicators in the order opened"));
                }
                if (state.settings.flowers) {
                    return Failure(String("a 'bonus' line cannot stand: the rules have dora indicators, which never play with flowers"));
                }
                int kongs = 0;
                for (const SeatDraft& seat : draft.seats) {
                    for (const Meld& meld : seat.melds) {
                        kongs += meld.kind == MeldKind::Kong ? 1 : 0;
                    }
                }
                const int indicators = static_cast<int>(draft.dora.size());
                if (indicators > eastl::min(1 + kongs, static_cast<int>(kMostDoraIndicators))) {
                    return Failure(LineError(draft.doraLine, Format("{} indicators are named, {} kongs on the table open at most {}", indicators, kongs, 1 + kongs)));
                }
                state.openIndicators = indicators;
                state.pendingIndicators = 1 + kongs - indicators;
            } else if (draft.doraLine != 0) {
                return Failure(LineError(draft.doraLine, String("'dora' needs rules with dora indicators")));
            }

            state.phase = phase;
            state.current = claim ? draft.pendingFrom : draft.seat;

            // The pile: seat by seat in turn from East, as the table is played; the pending discard is the last.
            Array<size_t, kSeatCount> next{};
            for (bool placed = true; placed;) {
                placed = false;
                for (int step = 0; step < kSeatCount; ++step) {
                    const Seat seat = (east + step) % kSeatCount;
                    if (next[seat] < draft.seats[seat].discards.size()) {
                        state.discards.push_back({draft.seats[seat].discards[next[seat]++], seat});
                        placed = true;
                    }
                }
            }
            if (claim) {
                state.discards.push_back({draft.pending, draft.pendingFrom});
                state.pendingTile = draft.pending;
            }

            // The discards a seat has made: its pile tiles, the pending one, and the ones other seats' melds took from it.
            Array<int, kSeatCount> discardCount{};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                discardCount[seat] += static_cast<int>(draft.seats[seat].discards.size());
                for (const Meld& meld : draft.seats[seat].melds) {
                    if (meld.fromDiscard) {
                        ++discardCount[meld.from];
                    }
                }
            }
            if (claim) {
                ++discardCount[draft.pendingFrom];
            }

            // What furiten is judged by: the same tiles, by kind. What went by a seat since its last discard cannot be written.
            Array<TileCounts, kSeatCount> discardedKinds{};
            if (settings.rules.furiten) {
                for (Seat seat = 0; seat < kSeatCount; ++seat) {
                    for (const Tile tile : draft.seats[seat].discards) {
                        ++discardedKinds[seat][tile.Id()];
                    }
                    for (const Meld& meld : draft.seats[seat].melds) {
                        if (meld.fromDiscard) {
                            ++discardedKinds[meld.from][meld.claimed.Id()];
                        }
                    }
                }
                if (claim) {
                    ++discardedKinds[draft.pendingFrom][draft.pending.Id()];
                }
            }

            // The unseen tiles in the order of the set; the other hands take their share first, the wall the rest.
            Vector<Tile> pool;
            for (uint8_t id = 0; id < kTileIdCount; ++id) {
                const Tile tile{id};
                if (tile.IsBonus() && !state.settings.flowers) {
                    continue;
                }
                const int limit = tile.IsBonus() ? kBonusCopies : kCopiesPerTile;
                pool.insert(pool.end(), static_cast<size_t>(limit - draft.used[id]), tile);
                if (draft.redFives && tile.IsSuit() && tile.Rank() == Tile::kRedRank && RedUsed(draft, tile) == 0) {
                    pool.back() = Tile::RedFive(tile.Suit());
                }
            }
            size_t hiddenTotal = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat != draft.seat) {
                    hiddenTotal += static_cast<size_t>(kDealtTiles - kTilesPerSet * static_cast<int>(draft.seats[seat].melds.size()));
                }
            }
            const WallShape shape = WallShapeOf(settings.rules);
            const size_t hiddenDead = shape.dead - draft.dora.size();
            if (pool.size() < hiddenTotal + hiddenDead) {
                return Failure(Format("the tiles named leave {} unseen: the other hands need {} and the dead wall {}", pool.size(), hiddenTotal, hiddenDead));
            }
            const size_t wallTotal = pool.size() - hiddenTotal;
            const size_t liveAndLoose = wallTotal - hiddenDead;
            size_t looseCount = 0;
            size_t liveCount = 0;
            if (draft.wall.has_value()) {
                liveCount = static_cast<size_t>(*draft.wall);
                if (liveCount > liveAndLoose || liveAndLoose - liveCount > shape.reserve) {
                    const size_t lowest = liveAndLoose > shape.reserve ? liveAndLoose - shape.reserve : 0;
                    return Failure(LineError(draft.wallLine, Format("the tiles named leave {} live tiles with a loose reserve of at most {}: the live wall holds {}..{}", liveAndLoose, shape.reserve,
                                                                    lowest, liveAndLoose)));
                }
                looseCount = liveAndLoose - liveCount;
            } else {
                looseCount = eastl::min(shape.reserve, liveAndLoose);
                liveCount = liveAndLoose - looseCount;
            }

            size_t cursor = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                PlayerHand& hand = state.hands[seat];
                const SeatDraft& draftSeat = draft.seats[seat];
                if (seat == draft.seat) {
                    hand.concealed = draft.hand;
                } else {
                    const size_t count = static_cast<size_t>(kDealtTiles - kTilesPerSet * static_cast<int>(draftSeat.melds.size()));
                    hand.concealed.assign(pool.begin() + static_cast<ptrdiff_t>(cursor), pool.begin() + static_cast<ptrdiff_t>(cursor + count));
                    cursor += count;
                }
                hand.melds = draftSeat.melds;
                hand.bonus = draftSeat.bonus;
                hand.discardCount = discardCount[seat];
                hand.discardedKinds = discardedKinds[seat];
                if (draftSeat.calling) {
                    if (draftSeat.callingFirst && hand.discardCount == 0) {
                        return Failure(LineError(draftSeat.callingLine, Format("seat {} declared with its first discard but has no discard", seat)));
                    }
                    hand.callingDeclared = true;
                    hand.callingAtDiscardCount = draftSeat.callingFirst ? 0 : kWorldLateDeclarationDiscards;
                }
            }
            state.loose.assign(pool.begin() + static_cast<ptrdiff_t>(cursor), pool.begin() + static_cast<ptrdiff_t>(cursor + looseCount));
            state.live.assign(pool.begin() + static_cast<ptrdiff_t>(cursor + looseCount), pool.begin() + static_cast<ptrdiff_t>(cursor + looseCount + liveCount));
            state.dead = draft.dora;
            state.dead.insert(state.dead.end(), pool.begin() + static_cast<ptrdiff_t>(cursor + looseCount + liveCount), pool.end());

            // The tile just drawn: by default the last one written.
            if (!claim && !draft.drewNone) {
                const Tile drawn = draft.hasDrew ? draft.drew : draft.hand.back();
                if (eastl::find(draft.hand.begin(), draft.hand.end(), drawn) == draft.hand.end()) {
                    return Failure(LineError(draft.drewLine, Format("the drawn tile {} is not in the hand", ToString(drawn))));
                }
                state.drawnTile = drawn;
            }
            // Nothing drawn: the extra tile comes from the claim of the seat's last `meld` line.
            if (!claim && draft.drewNone && settings.rules.noKuikae && !own.melds.empty()) {
                state.barredDiscards = BarredAfter(own.melds.back());
            }
            return state;
        }

        /// The model of `state`; a claim window needs to know which of the other seats could claim, which the hands decide and `Restore`
        /// checks, so the guesses are tried from "nobody else" up.
        std::expected<HandModel, String> BuildModel(HandState state, Seat viewer) {
            if (state.phase != Phase::Claim) {
                std::expected<HandModel, String> model = HandModel::Restore(eastl::move(state));
                if (!model.has_value()) {
                    return Failure(Format("the position cannot exist: {}", model.error().c_str()));
                }
                return model;
            }
            Vector<Seat> others;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat != viewer && seat != state.current) {
                    others.push_back(seat);
                }
            }
            String firstProblem;
            for (unsigned mask = 0; mask < (1U << others.size()); ++mask) {
                HandState trial = state;
                trial.claimStatus[viewer] = ClaimStatus::Waiting;
                for (size_t i = 0; i < others.size(); ++i) {
                    trial.claimStatus[others[i]] = ((mask >> i) & 1U) != 0 ? ClaimStatus::Waiting : ClaimStatus::NotInWindow;
                }
                std::expected<HandModel, String> model = HandModel::Restore(eastl::move(trial));
                if (model.has_value()) {
                    return model;
                }
                if (mask == 0) {
                    firstProblem = model.error();
                }
            }
            return Failure(Format("the position cannot exist (seat {} must be able to claim the pending tile): {}", viewer, firstProblem.c_str()));
        }

        /// The number of an `Action` event as the command line has it: counted over every `Action`, a skipped decision included.
        struct ActionNumber {
            int hand = 1;
            int actionIndex = 0;
        };

        /// Makes the position of every decision of a person during one replay and stops at the first that cannot be made.
        class PersonPositionCollector final : public IReplayWatcher {
        public:
            explicit PersonPositionCollector(const Vector<ActionNumber>& numbers) : _numbers(numbers) {}

            void BeforeAction(size_t index, const MatchLogEvent& event, const Match& match) override {
                if (failedAt.has_value() || event.by != SeatKind::Person) {
                    return;
                }
                std::expected<LogPosition, String> position = MakeLogPosition(match.Hand(), event, index, _numbers[index].hand, _numbers[index].actionIndex);
                if (position.has_value()) {
                    positions.push_back(eastl::move(*position));
                } else {
                    failedAt = index;
                    failure = eastl::move(position.error());
                }
            }

            Vector<LogPosition> positions;
            Optional<size_t> failedAt;
            String failure;

        private:
            const Vector<ActionNumber>& _numbers;
        };

    }  // namespace

    std::expected<LogPosition, String> PositionFromLog(const Vector<MatchLogEvent>& events, int hand, int actionIndex) {
        const std::expected<Vector<size_t>, String> actions = ActionEventsOfHand(events, hand);
        if (!actions.has_value()) {
            return Failure(actions.error());
        }
        if (actionIndex < 0 || static_cast<size_t>(actionIndex) >= actions->size()) {
            return Failure(Format("action {} is out of range: hand {} has {} actions (numbered from 0)", actionIndex, hand, actions->size()));
        }
        const size_t target = (*actions)[static_cast<size_t>(actionIndex)];
        const std::expected<Match, String> match = ReplayedBefore(events, target);
        if (!match.has_value()) {
            return Failure(match.error());
        }
        return MakeLogPosition(match->Hand(), events[target], target, hand, actionIndex);
    }

    std::expected<Vector<LogPosition>, String> PositionsOfPersons(const Vector<MatchLogEvent>& events) {
        Vector<ActionNumber> numbers(events.size());
        ActionNumber next;
        for (size_t index = 0; index < events.size(); ++index) {
            if (events[index].kind == MatchLogKind::Settlement) {
                ++next.hand;
                next.actionIndex = 0;
            } else if (events[index].kind == MatchLogKind::Action) {
                numbers[index] = next;
                ++next.actionIndex;
            }
        }

        PersonPositionCollector collector(numbers);
        Match match;
        const ReplayStatus replayed = ReplayMatchLog(events, match, nullptr, &collector);
        // The watcher is told before the event is applied, so a position that fails at event N comes before a replay that fails at N.
        if (collector.failedAt.has_value() && (replayed || *collector.failedAt <= replayed.error().index)) {
            return Failure(collector.failure);
        }
        if (!replayed) {
            return Failure(ReplayText(replayed.error()));
        }
        return eastl::move(collector.positions);
    }

    std::expected<Vector<LogPosition>, String> PositionsOfSeat(const Vector<MatchLogEvent>& events, int hand, Seat seat) {
        if (!IsSeat(seat)) {
            return Failure(Format("{} is no seat (0..3)", seat));
        }
        const std::expected<Vector<size_t>, String> actions = ActionEventsOfHand(events, hand);
        if (!actions.has_value()) {
            return Failure(actions.error());
        }
        // The actions of one hand follow each other in the log, so one replay up to the first reaches every decision.
        for (size_t i = 0; i < actions->size(); ++i) {
            if ((*actions)[i] != actions->front() + i) {
                return Failure(Format("the actions of hand {} are not contiguous in the log (event {})", hand, (*actions)[i]));
            }
        }
        std::expected<Match, String> match = ReplayedBefore(events, actions->front());
        if (!match.has_value()) {
            return Failure(match.error());
        }
        Vector<LogPosition> positions;
        for (size_t i = 0; i < actions->size(); ++i) {
            const size_t eventIndex = (*actions)[i];
            const MatchLogEvent& event = events[eventIndex];
            if (IsDecisionOfASettledWindow(*match, event.action)) {
                continue;  // a log from before windows settled early
            }
            if (event.seat == seat) {
                std::expected<LogPosition, String> position = MakeLogPosition(match->Hand(), event, eventIndex, hand, static_cast<int>(i));
                if (!position.has_value()) {
                    return Failure(position.error());
                }
                positions.push_back(eastl::move(*position));
            }
            if (!match->Hand().Apply(event.seat, event.action)) {
                return Failure(ReplayText(ReplayError{eventIndex, ReplayProblem::ActionRefused}));
            }
        }
        if (positions.empty()) {
            return Failure(Format("seat {} has no decision in hand {}", seat, hand));
        }
        return positions;
    }

    std::expected<TableView, String> ParsePosition(StringView text, const MahjongSettings& settings) {
        Vector<Words> lines;
        Vector<int> numbers;
        SplitLines(text, lines, numbers);
        Draft draft;
        draft.redFives = settings.rules.redFives;
        for (size_t i = 0; i < lines.size(); ++i) {
            if (const Problem problem = ApplyLine(draft, numbers[i], lines[i])) {
                return Failure(*problem);
            }
        }
        std::expected<HandState, String> state = BuildState(draft, settings);
        if (!state.has_value()) {
            return Failure(state.error());
        }
        std::expected<HandModel, String> model = BuildModel(eastl::move(*state), draft.seat);
        if (!model.has_value()) {
            return Failure(model.error());
        }
        return MakeTableView(*model, draft.seat);
    }

}  // namespace BECore::Mahjong::Analyzer
