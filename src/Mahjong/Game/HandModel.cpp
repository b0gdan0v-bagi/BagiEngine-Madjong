#include "HandModel.h"

#include <EASTL/sort.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Game/ScoreHand.h>
#include <Mahjong/Game/TileSet.h>

namespace BECore::Mahjong {

    namespace {

        /// Whether the hand of `counts` (its concealed tiles) and `meldCount` / `meldTiles` (its melds) is waiting without one copy of the
        /// concealed `tile`: the counts are changed and put back.
        bool IsWaitingWithout(TileCounts& counts, Tile tile, int meldCount, const TileCounts& meldTiles, bool anySuits) {
            --counts[tile.Id()];
            const bool waiting = IsWaiting(counts, meldCount, meldTiles, anySuits);
            ++counts[tile.Id()];
            return waiting;
        }

        /// The open pung of `tile` in `hand`, nullptr when there is none (a pung is the meld an upgraded kong grows from).
        const Meld* FindPung(const PlayerHand& hand, Tile tile) {
            for (const Meld& meld : hand.melds) {
                if (meld.kind == MeldKind::Pung && !meld.concealed && SameKind(meld.first, tile)) {
                    return &meld;
                }
            }
            return nullptr;
        }

        /// Mutable overload (`CompleteKong` turns the pung it finds into a kong).
        Meld* FindPung(PlayerHand& hand, Tile tile) {
            return const_cast<Meld*>(FindPung(static_cast<const PlayerHand&>(hand), tile));
        }

        /// The move a carried-out claim of `kind` is logged as (a mahjong claim is no move: it ends the hand).
        MoveKind MoveKindOf(ClaimKind kind) {
            ASSERT(kind != ClaimKind::Mahjong, "MoveKindOf: a mahjong claim ends the hand and is not logged");
            switch (kind) {
                case ClaimKind::Chow:
                    return MoveKind::ClaimChow;
                case ClaimKind::Pung:
                    return MoveKind::ClaimPung;
                case ClaimKind::Kong:
                case ClaimKind::Mahjong:
                    break;
            }
            return MoveKind::ClaimKong;
        }

        /// Whether `hand` is a winning hand with `tile` added (whether the seat may win is not asked here).
        bool WinsWith(const PlayerHand& hand, Tile tile, bool anySuits) {
            TileCounts counts = CountTiles(hand.concealed);
            ++counts[tile.Id()];
            return IsWinningShape(counts, static_cast<int>(hand.melds.size()), anySuits);
        }

        /// Whether the concealed tiles of `hand` with its melds form a winning hand (whether the seat may win is not asked here).
        bool IsWinningHand(const PlayerHand& hand, bool anySuits) {
            return IsWinningShape(CountTiles(hand.concealed), static_cast<int>(hand.melds.size()), anySuits);
        }

        /// The result of a win of `winner` on `tile`, as the model stands.
        HandResult MakeWin(const HandModel& model, Seat winner, Tile tile, WinSource source, Seat from, bool loose) {
            return {.kind = ResultKind::Win,
                    .winner = winner,
                    .winningTile = tile,
                    .source = source,
                    .from = from,
                    .loose = loose,
                    .lastLiveTile = source == WinSource::SelfDraw && !loose && model.GetWall().LiveCount() == 0};
        }

        /// Whether `win`, of a winning shape, reaches the minimum of the rules. Nothing is scored unless one is asked.
        bool MeetsMinimum(const HandModel& model, const HandResult& win) {
            const RuleSet& rules = model.GetSettings().rules;
            return !AsksMinimum(rules) || ReachesMinimum(rules, ScoreSeat(MakeWinInput(model, win)));
        }

        /// Whether shape and score let `seat` win with the tile it has drawn (whether the seat may win is not asked here).
        bool CanWinBySelfDraw(const HandModel& model, Seat seat, bool loose) {
            const Tile drawn = model.DrawnTile(seat);
            return drawn.IsValid() && IsWinningHand(model.GetHand(seat), model.GetSettings().rules.sevenPairsAnySuits) &&
                   MeetsMinimum(model, MakeWin(model, seat, drawn, WinSource::SelfDraw, seat, loose));
        }

        using ChowStartList = FixedVector<Tile, kMostChowStarts>;

        /// What a discard turn can list at most: for each tile of the hand the discard, the declaring discard and a kong, the win and
        /// the abort.
        constexpr int kMostTurnActions = 3 * (kDealtTiles + 1) + 2;
        /// Every claim and the pass.
        constexpr int kMostWindowActions = kMostClaimOptions + 1;

        ChowStartList ChowStarts(const PlayerHand& hand, Tile tile) {
            ChowStartList starts;
            if (!tile.IsSuit()) {
                return starts;
            }
            const int firstRank = eastl::max(1, tile.Rank() - (kTilesPerSet - 1));
            const int lastRank = eastl::min(kLastChowStartRank, tile.Rank());
            for (int rank = firstRank; rank <= lastRank; ++rank) {
                const Tile first{static_cast<uint8_t>(tile.Id() - tile.Rank() + rank)};
                bool complete = true;
                for (const Tile member : ChowTiles(first)) {
                    complete = complete && (SameKind(member, tile) || hand.CountKind(member) > 0);
                }
                if (complete) {
                    starts.push_back(first);
                }
            }
            return starts;
        }

        /// The wall with dora has a replacement and an indicator for this many kongs.
        constexpr int kMostKongsOnTable = static_cast<int>(kMostDoraIndicators) - 1;

        int KongsOf(const PlayerHand& hand) noexcept {
            return static_cast<int>(eastl::count_if(hand.melds.begin(), hand.melds.end(), [](const Meld& meld) { return meld.kind == MeldKind::Kong; }));
        }

        int KongsOnTable(const HandModel& model) noexcept {
            int kongs = 0;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                kongs += KongsOf(model.GetHand(seat));
            }
            return kongs;
        }

        bool HasAnyMeld(const HandModel& model) noexcept {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (!model.GetHand(seat).melds.empty()) {
                    return true;
                }
            }
            return false;
        }

        /// The terminals and honours, by kind, that let a seat abort its first turn.
        constexpr int kTerminalKindsOfAnAbort = 9;
        /// The kongs of more than one seat that abort the hand.
        constexpr int kKongsOfAnAbort = 4;

        /// Whether `seat`, on its turn, may abort the hand (`DrawnKind::NineTerminals`). Read from what its view holds, so a sampled
        /// world answers the same.
        bool MayAbort(const HandModel& model, Seat seat) noexcept {
            const PlayerHand& hand = model.GetHand(seat);
            return model.GetSettings().rules.abortiveDraws && hand.discardCount == 0 && !HasAnyMeld(model) && CountOrphanKinds(CountTiles(hand.concealed)) >= kTerminalKindsOfAnAbort;
        }

        /// The abortive draw the last discard brings unless it is won on. Read from the state alone, so a restored and a sampled hand
        /// answer the same.
        Optional<DrawnKind> AbortOfDiscard(const HandModel& model) noexcept {
            if (!model.GetSettings().rules.abortiveDraws) {
                return std::nullopt;
            }
            int declared = 0;
            int kongs = 0;
            int mostKongs = 0;
            bool oneDiscardEach = true;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const PlayerHand& hand = model.GetHand(seat);
                declared += hand.callingDeclared ? 1 : 0;
                kongs += KongsOf(hand);
                mostKongs = eastl::max(mostKongs, KongsOf(hand));
                oneDiscardEach = oneDiscardEach && hand.discardCount == 1;
            }
            const Vector<DiscardEntry>& pile = model.Discards();
            // With one discard of each and no meld, the pile holds those four.
            if (oneDiscardEach && !HasAnyMeld(model) &&
                eastl::all_of(pile.begin(), pile.end(), [&pile](const DiscardEntry& entry) { return entry.tile.IsWind() && SameKind(entry.tile, pile.front().tile); })) {
                return DrawnKind::FourWinds;
            }
            if (declared == kSeatCount) {
                return DrawnKind::FourDeclarations;
            }
            if (kongs >= kKongsOfAnAbort && mostKongs < kongs) {
                return DrawnKind::FourKongs;
            }
            return std::nullopt;
        }

        /// Whether the rules let nothing but a win follow: the switch `quietLastTile` with the live wall empty.
        bool IsQuiet(const HandModel& model) noexcept {
            return model.GetSettings().rules.quietLastTile && model.GetWall().LiveCount() == 0;
        }

        /// Whether another kong may still be made, a declared or a claimed one: the wall with dora has to have what it takes.
        bool HasKongLeft(const HandModel& model) noexcept {
            return !IsQuiet(model) && (!model.GetSettings().rules.doraWall || (KongsOnTable(model) < kMostKongsOnTable && model.GetWall().LiveCount() > 0));
        }

        /// Whether the current seat may declare a kong of its own on this turn, whatever the tile.
        bool MayDeclareKong(const HandModel& model) noexcept {
            return HasKongLeft(model) && (!model.GetSettings().rules.heldTileKongs || model.DrawnTile(model.CurrentSeat()).IsValid());
        }

        /// Whether the hand of `seat` stays as it was declared (`RuleSet::lockedCalling`).
        bool IsLocked(const HandModel& model, Seat seat) noexcept {
            return model.GetSettings().rules.lockedCalling && model.GetHand(seat).callingDeclared;
        }

        /// Whether a lock on the current seat's hand, if there is one, lets it make a concealed kong of its four `tile`s.
        bool LockAllowsKong(const HandModel& model, Tile tile) {
            const Seat seat = model.CurrentSeat();
            if (!IsLocked(model, seat)) {
                return true;
            }
            if (!SameKind(model.DrawnTile(seat), tile)) {
                return false;
            }
            const PlayerHand& hand = model.GetHand(seat);
            TileCounts held = CountTiles(hand.concealed);
            --held[tile.Id()];
            return KongKeepsWait(held, tile, static_cast<int>(hand.melds.size()), CountMeldTiles(hand.melds), model.GetSettings().rules.sevenPairsAnySuits);
        }

        /// Whether the current seat may add its `tile` to an open pung of it (`MayDeclareKong` and the pung apart): a held one, and
        /// without `heldTileKongs` only the tile drawn this turn.
        bool UpgradesWith(const HandModel& model, Tile tile) noexcept {
            const Seat seat = model.CurrentSeat();
            return model.GetSettings().rules.heldTileKongs ? model.GetHand(seat).CountConcealed(tile) > 0 : model.DrawnTile(seat) == tile;
        }

        /// Whether `tile` completes thirteen orphans with the concealed tiles of `hand`.
        bool CompletesOrphans(const PlayerHand& hand, Tile tile) {
            TileCounts counts = CountTiles(hand.concealed);
            ++counts[tile.Id()];
            return IsThirteenOrphans(counts);
        }

        bool HasOpenMeld(const PlayerHand& hand) noexcept {
            return eastl::any_of(hand.melds.begin(), hand.melds.end(), [](const Meld& meld) { return !meld.concealed; });
        }

        /// Whether the rules let `seat` declare its calling hand on this turn, whatever the discard: the wait and an earlier
        /// declaration are asked apart.
        bool MayDeclareCalling(const HandModel& model, Seat seat) noexcept {
            const RuleSet& rules = model.GetSettings().rules;
            return !model.ShortOfStake()[seat] && (!rules.closedCalling || (model.GetWall().LiveCount() > 0 && !HasOpenMeld(model.GetHand(seat))));
        }

        /// Whether `hand` still has a tile it may discard after it takes `claimed` for a meld of `kind` from `first` (`noKuikae`).
        bool LeavesADiscard(const RuleSet& rules, const PlayerHand& hand, MeldKind kind, Tile first, Tile claimed) noexcept {
            if (!rules.noKuikae) {
                return true;
            }
            const BarredTiles barred = BarredAfter({.kind = kind, .first = first, .fromDiscard = true, .claimed = claimed});
            const auto free = eastl::count_if(hand.concealed.begin(), hand.concealed.end(), [&barred](Tile tile) { return !IsBarred(barred, tile); });
            // A chow takes two of the free tiles with it, a pung only copies of the barred one.
            return free > (kind == MeldKind::Chow ? kTilesPerSet - 1 : 0);
        }

        /// Whether `hand` holds the red five of `kind`, a suit five.
        bool HoldsRedOf(const PlayerHand& hand, Tile kind) noexcept {
            return kind.Rank() == Tile::kRedRank && hand.CountConcealed(Tile::RedFive(kind.Suit())) > 0;
        }

        /// Every claim `seat` could make on `tile` in a window of the phase `window`: a discard of `from`, or the tile `from` adds to a
        /// kong (it can be robbed only to win).
        ClaimOptionList ClaimOptionsFor(const HandModel& model, Seat seat, Seat from, Tile tile, Phase window) {
            const PlayerHand& hand = model.GetHand(seat);
            const RuleSet& rules = model.GetSettings().rules;
            const bool robbing = window == Phase::RobKong;
            ClaimOptionList options;
            if (seat == from || !tile.IsPlayable()) {
                return options;
            }
            const bool fromPrevious = seat == NextSeat(from);
            const WinSource source = robbing ? WinSource::RobbedKong : WinSource::Discard;
            // A robbing window with no pung of the tile is about a concealed kong, which only thirteen orphans rob.
            const bool concealedKong = robbing && FindPung(model.GetHand(from), tile) == nullptr;
            if (MaySeatWin(rules, hand.callingDeclared, source) && (!robbing || MayRobKong(rules, fromPrevious)) &&
                (concealedKong ? CompletesOrphans(hand, tile) : WinsWith(hand, tile, rules.sevenPairsAnySuits)) && !(rules.furiten && IsFuriten(hand, rules.sevenPairsAnySuits)) &&
                MeetsMinimum(model, MakeWin(model, seat, tile, source, from, false))) {
                options.push_back({ClaimKind::Mahjong, Tile{}});
            }
            if (robbing || IsQuiet(model) || IsLocked(model, seat) || AbortOfDiscard(model).has_value()) {
                return options;
            }
            const int copies = hand.CountKind(tile);
            const bool holdsRed = HoldsRedOf(hand, tile);
            if (copies >= kPungTilesFromHand && LeavesADiscard(rules, hand, MeldKind::Pung, tile, tile)) {
                if (holdsRed) {
                    options.push_back({ClaimKind::Pung, Tile{}, true});
                }
                if (copies - (holdsRed ? 1 : 0) >= kPungTilesFromHand) {
                    options.push_back({ClaimKind::Pung, Tile{}});
                }
            }
            if (copies >= kKongTilesFromHand && HasKongLeft(model)) {
                options.push_back({ClaimKind::Kong, Tile{}, holdsRed});
            }
            if (MayChow(rules, fromPrevious)) {
                for (const Tile first : ChowStarts(hand, tile)) {
                    if (!LeavesADiscard(rules, hand, MeldKind::Chow, first, tile)) {
                        continue;
                    }
                    // The five the hand gives to the chow, invalid where it gives none
                    Tile five;
                    for (const Tile member : ChowTiles(first)) {
                        if (member.Rank() == Tile::kRedRank && !SameKind(member, tile)) {
                            five = member;
                        }
                    }
                    const bool redFive = five.IsValid() && HoldsRedOf(hand, five);
                    if (redFive) {
                        options.push_back({ClaimKind::Chow, first, true});
                    }
                    if (!redFive || hand.CountConcealed(five) > 0) {
                        options.push_back({ClaimKind::Chow, first});
                    }
                }
            }
            return options;
        }

        /// What beats what in the claim window: mahjong, then pung or kong, then chow.
        constexpr int kChowPriority = 1;
        constexpr int kPungPriority = 2;
        constexpr int kMahjongPriority = 3;

        int ClaimPriority(ClaimKind kind) noexcept {
            switch (kind) {
                case ClaimKind::Mahjong:
                    return kMahjongPriority;
                case ClaimKind::Pung:
                case ClaimKind::Kong:
                    return kPungPriority;
                case ClaimKind::Chow:
                    return kChowPriority;
            }
            return kChowPriority;
        }

        /// Whether `seat` holds a tile more than a waiting hand in a hand ended as `result`: the winner, and the seat whose extra tile
        /// an abortive draw left where it was.
        bool HoldsExtraTile(const HandResult& result, Seat seat) noexcept {
            if (result.kind == ResultKind::Win) {
                return result.winner == seat;
            }
            return result.from == seat && (result.draw == DrawnKind::NineTerminals || (result.draw == DrawnKind::ThreeWins && result.source == WinSource::RobbedKong));
        }

        /// Whether `result` of an abortive draw fits `rules`: its kind, its seat and its source.
        bool FitsAbortiveDraw(const HandResult& result, const RuleSet& rules) noexcept {
            if (!rules.abortiveDraws || result.kind != ResultKind::Drawn) {
                return false;
            }
            switch (result.draw) {
                case DrawnKind::NineTerminals:
                    return IsSeat(result.from) && result.source == WinSource::SelfDraw;
                case DrawnKind::ThreeWins:
                    return rules.allRonWin && IsSeat(result.from) && result.source != WinSource::SelfDraw;
                case DrawnKind::Exhaustive:
                case DrawnKind::FourWinds:
                case DrawnKind::FourDeclarations:
                case DrawnKind::FourKongs:
                    break;
            }
            return result.from == kNoSeat;
        }

        /// How many tiles a seat holds in a hand of this phase, the way the model counts a hand (a meld is three tiles, a kong too):
        /// 13, and one more for the seat that acts and for a winner.
        int HeldTilesExpected(const HandState& state, Seat seat) {
            switch (state.phase) {
                case Phase::Discard:
                case Phase::RobKong:
                    return seat == state.current ? kDealtTiles + 1 : kDealtTiles;
                case Phase::Claim:
                    return kDealtTiles;
                case Phase::Finished:
                    return state.result.has_value() && HoldsExtraTile(*state.result, seat) ? kDealtTiles + 1 : kDealtTiles;
            }
            return kDealtTiles;
        }

    }  // namespace

    HandStatus HandModel::Begin(const MahjongSettings& settings, Wall wall, const SeatWinds& seatWinds, Wind roundWind, const Array<bool, kSeatCount>& shortOfStake, int honba, int tableStakes) {
        if (_displayOnly) {
            return std::unexpected(HandError::WrongPhase);
        }
        const Seat east = EastOf(seatWinds);
        if (east == kNoSeat) {
            return std::unexpected(HandError::BadSeatWinds);
        }

        *this = HandModel{};
        _result.reset();
        _settings = settings;
        _seatWinds = seatWinds;
        _roundWind = roundWind;
        _east = east;
        _wall = eastl::move(wall);
        _openIndicators = _settings.rules.doraWall ? 1 : 0;
        if (_settings.rules.callingStake > 0) {
            _shortOfStake = shortOfStake;
            _tableStakes = eastl::clamp(tableStakes, 0, kMaxTableStakes);
        }
        if (_settings.rules.honbaPayment > 0) {
            _honba = eastl::clamp(honba, 0, kMaxHonba);
        }
        _hands = DealHands(_wall, _east, _settings.flowers);
        StartTurn(_east);
        return {};
    }

    HandState HandModel::Capture() const {
        HandState state;
        state.settings = _settings;
        state.seatWinds = _seatWinds;
        state.roundWind = _roundWind;
        state.east = _east;
        state.loose = _wall.LooseTiles();
        state.live = _wall.LiveTiles();
        state.dead = _wall.DeadWall();
        state.hands = _hands;
        state.discards = _discards;
        state.moves = _moves;
        state.phase = _phase;
        state.current = _current;
        state.drawnTile = _drawnTile;
        state.drawnLoose = _drawnLoose;
        state.claimStatus = _claimStatus;
        state.claims = _claims;
        state.pendingTile = _pendingTile;
        state.result = _result;
        state.lastWindow = _lastWindow;
        state.windowSerial = _windowSerial;
        state.openIndicators = _openIndicators;
        state.pendingIndicators = _pendingIndicators;
        state.shortOfStake = _shortOfStake;
        state.honba = _honba;
        state.tableStakes = _tableStakes;
        state.barredDiscards = _barredDiscards;
        return state;
    }

    std::expected<HandModel, String> HandModel::Restore(HandState state) {
        if (EastOf(state.seatWinds) == kNoSeat) {
            return std::unexpected(Format("the seat winds do not hold East exactly once"));
        }
        if (state.east != EastOf(state.seatWinds)) {
            return std::unexpected(Format("east is seat {} but the seat winds make seat {} East", state.east, EastOf(state.seatWinds)));
        }
        if (!IsSeat(state.current)) {
            return std::unexpected(Format("the current seat {} is no seat", state.current));
        }

        Array<int, kTileIdCount> counts{};
        Array<int, kSuitCount> reds{};
        const auto addRed = [&reds](TileSuit suit) { ++reds[static_cast<size_t>(suit) - 1]; };
        const auto add = [&counts, &addRed](Tile tile, int copies = 1) {
            if (!tile.IsValid()) {
                return false;
            }
            counts[tile.Id()] += copies;
            if (tile.IsRed()) {
                addRed(tile.Suit());
            }
            return true;
        };
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            PlayerHand& hand = state.hands[seat];
            eastl::sort(hand.concealed.begin(), hand.concealed.end());
            for (const Tile tile : hand.concealed) {
                if (!tile.IsPlayable() || !add(tile)) {
                    return std::unexpected(Format("seat {} holds a concealed tile that is not a playable tile (id {})", seat, tile.Id()));
                }
            }
            for (const Tile tile : hand.bonus) {
                if (!tile.IsBonus() || !add(tile)) {
                    return std::unexpected(Format("seat {} has a bonus tile that is not a flower or a season (id {})", seat, tile.Id()));
                }
            }
            for (const Meld& meld : hand.melds) {
                if (meld.concealed && meld.kind != MeldKind::Kong) {
                    return std::unexpected(Format("seat {} has a concealed meld that is no kong", seat));
                }
                if (meld.first.IsRed()) {
                    return std::unexpected(Format("seat {} has a meld named by a red five, `first` is the plain tile", seat));
                }
                if (meld.claimed.IsRed() && !meld.red) {
                    return std::unexpected(Format("seat {} claimed a red five that its meld does not hold", seat));
                }
                if (meld.kind == MeldKind::Chow) {
                    if (!HasChows(state.settings.rules)) {
                        return std::unexpected(Format("seat {} has a chow, which the rules do not allow", seat));
                    }
                    if (!meld.first.IsSuit() || meld.first.Rank() > kLastChowStartRank) {
                        return std::unexpected(Format("seat {} has a chow that cannot exist (first tile id {})", seat, meld.first.Id()));
                    }
                    for (const Tile member : ChowTiles(meld.first)) {
                        add(member);
                    }
                } else {
                    if (!meld.first.IsPlayable()) {
                        return std::unexpected(Format("seat {} has a pung or kong of a tile that is not playable (id {})", seat, meld.first.Id()));
                    }
                    add(meld.first, MeldTileCount(meld.kind));
                }
                if (meld.red) {
                    const int rank = meld.first.Rank();
                    const bool holdsFive = meld.first.IsSuit() && rank <= Tile::kRedRank && Tile::kRedRank < rank + (meld.kind == MeldKind::Chow ? kTilesPerSet : 1);
                    if (!holdsFive) {
                        return std::unexpected(Format("seat {} has a red five in a meld that holds no five", seat));
                    }
                    addRed(meld.first.Suit());
                }
            }
            if (hand.melds.size() > static_cast<size_t>(kSetsInHand)) {
                return std::unexpected(Format("seat {} has {} melds, at most four fit", seat, hand.melds.size()));
            }
        }
        for (const DiscardEntry& entry : state.discards) {
            if (!entry.tile.IsPlayable() || !IsSeat(entry.seat)) {
                return std::unexpected(Format("the pile holds a discard that is not a playable tile of a seat (tile id {}, seat {})", entry.tile.Id(), entry.seat));
            }
            add(entry.tile);
        }
        for (const Vector<Tile>* part : {&state.loose, &state.live, &state.dead}) {
            for (const Tile tile : *part) {
                if (!add(tile)) {
                    return std::unexpected(Format("the wall holds a tile that is not a tile (id {})", tile.Id()));
                }
            }
        }
        for (uint8_t id = 0; id < kTileIdCount; ++id) {
            const Tile tile{id};
            const int expected = tile.IsBonus() ? (state.settings.flowers ? 1 : 0) : kCopiesPerTile;
            if (counts[id] > expected) {
                return std::unexpected(Format("{} is there {} times, only {} exist", ToString(tile), counts[id], expected));
            }
            if (counts[id] < expected) {
                return std::unexpected(Format("{} is missing: there are {} of {} copies", ToString(tile), counts[id], expected));
            }
        }
        for (const TileSuit suit : {TileSuit::Dots, TileSuit::Bamboo, TileSuit::Characters}) {
            const int held = reds[static_cast<size_t>(suit) - 1];
            const int expected = state.settings.rules.redFives ? 1 : 0;
            if (held != expected) {
                return std::unexpected(Format("the red five {} is there {} times, not {}", ToString(Tile::RedFive(suit)), held, expected));
            }
        }
        const WallShape shape = WallShapeOf(state.settings.rules);
        if (state.loose.size() > shape.reserve) {
            return std::unexpected(Format("the loose reserve holds {} tiles, at most {}", state.loose.size(), shape.reserve));
        }
        if (state.dead.size() != shape.dead) {
            return std::unexpected(Format("the dead wall holds {} tiles, not {}", state.dead.size(), shape.dead));
        }
        if (state.settings.rules.doraWall) {
            int kongs = 0;
            for (const PlayerHand& hand : state.hands) {
                kongs += KongsOf(hand);
            }
            if (kongs > kMostKongsOnTable) {
                return std::unexpected(Format("{} kongs are on the table, at most {}", kongs, kMostKongsOnTable));
            }
            if (state.openIndicators < 1 || state.pendingIndicators < 0 || state.openIndicators + state.pendingIndicators != 1 + kongs) {
                return std::unexpected(Format("{} indicators are open and {} wait, {} kongs make one open at least and {} in all", state.openIndicators, state.pendingIndicators, kongs, 1 + kongs));
            }
            if (state.pendingIndicators != 0 && state.phase == Phase::Claim) {
                return std::unexpected(Format("an indicator waits in a claim window, a discard turns it up"));
            }
        } else if (state.openIndicators != 0 || state.pendingIndicators != 0) {
            return std::unexpected(Format("the rules have no indicators, but {} are open and {} wait", state.openIndicators, state.pendingIndicators));
        }

        if (state.result.has_value() != (state.phase == Phase::Finished)) {
            return std::unexpected(Format("a result exists exactly when the hand is finished"));
        }
        if (state.result.has_value()) {
            const HandResult& result = *state.result;
            if (result.kind == ResultKind::Win ? (!IsSeat(result.winner) || !IsSeat(result.from) || !result.winningTile.IsPlayable()) : result.winner != kNoSeat) {
                return std::unexpected(Format("the result does not fit its kind (a win needs a winner, an origin and a tile; a drawn hand has no winner)"));
            }
            if (result.alsoWon != Array<bool, kSeatCount>{} &&
                (!state.settings.rules.allRonWin || result.kind != ResultKind::Win || result.source == WinSource::SelfDraw || result.alsoWon[result.winner] || result.alsoWon[result.from])) {
                return std::unexpected(Format("further winners need the rule, another seat's tile and seats besides the winner and the giver"));
            }
            if (result.draw != DrawnKind::Exhaustive && !FitsAbortiveDraw(result, state.settings.rules)) {
                return std::unexpected(Format("the abortive draw does not fit the rules, the kind of the result or its origin"));
            }
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PlayerHand& hand = state.hands[seat];
            const int held = static_cast<int>(hand.concealed.size()) + kTilesPerSet * static_cast<int>(hand.melds.size());
            const int expected = HeldTilesExpected(state, seat);
            if (held != expected) {
                return std::unexpected(Format("seat {} holds {} tiles, a hand in this phase holds {}", seat, held, expected));
            }
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            const PlayerHand& hand = state.hands[seat];
            if (!state.settings.rules.furiten && (hand.passedWin || hand.discardedKinds != TileCounts{})) {
                return std::unexpected(Format("seat {} has a record of furiten, which the rules do not keep", seat));
            }
            if (eastl::any_of(hand.discardedKinds.begin(), hand.discardedKinds.end(), [](uint8_t copies) { return copies > kCopiesPerTile; })) {
                return std::unexpected(Format("seat {} has discarded more copies of a kind than exist", seat));
            }
            if (state.shortOfStake[seat] && state.settings.rules.callingStake <= 0) {
                return std::unexpected(Format("seat {} is short of a stake the rules do not ask", seat));
            }
            if (state.shortOfStake[seat] && state.hands[seat].callingDeclared) {
                return std::unexpected(Format("seat {} declared its calling hand but is short of the stake", seat));
            }
            // Without the lock a declared seat may still claim, so only both switches rule the meld out.
            if (state.settings.rules.closedCalling && state.settings.rules.lockedCalling && state.hands[seat].callingDeclared && HasOpenMeld(state.hands[seat])) {
                return std::unexpected(Format("seat {} declared its calling hand with an open meld, which the rules do not allow", seat));
            }
        }
        if (state.honba < 0 || state.honba > (state.settings.rules.honbaPayment > 0 ? kMaxHonba : 0)) {
            return std::unexpected(Format("{} honba are on the table, which the rules or their bound do not allow", state.honba));
        }
        if (state.tableStakes < 0 || state.tableStakes > (state.settings.rules.callingStake > 0 ? kMaxTableStakes : 0)) {
            return std::unexpected(Format("{} stakes are on the table, which the rules or their bound do not allow", state.tableStakes));
        }
        for (const HandMove& move : state.moves) {
            if (!IsSeat(move.seat)) {
                return std::unexpected(Format("a move of the log has a seat that is no seat ({})", move.seat));
            }
        }

        if (state.drawnTile.IsValid() && (state.phase == Phase::Discard || state.phase == Phase::RobKong) && state.hands[state.current].CountConcealed(state.drawnTile) == 0) {
            return std::unexpected(Format("the drawn tile is not in the hand of seat {}", state.current));
        }

        if (state.settings.rules.lockedCalling && state.phase == Phase::Discard && state.hands[state.current].callingDeclared && !state.drawnTile.IsValid()) {
            return std::unexpected(Format("seat {} declared its calling hand and has no drawn tile to discard", state.current));
        }

        if (!state.barredDiscards.empty()) {
            const PlayerHand& hand = state.hands[state.current];
            if (!state.settings.rules.noKuikae || state.phase != Phase::Discard || state.drawnTile.IsValid()) {
                return std::unexpected(Format("tiles are barred, which only the rules of kuikae do, for a seat that has just claimed"));
            }
            if (hand.melds.empty() || BarredAfter(hand.melds.back()) != state.barredDiscards) {
                return std::unexpected(Format("the barred tiles are not those of the last claim of seat {}", state.current));
            }
            if (eastl::all_of(hand.concealed.begin(), hand.concealed.end(), [&state](Tile tile) { return IsBarred(state.barredDiscards, tile); })) {
                return std::unexpected(Format("every tile of seat {} is barred", state.current));
            }
        }

        if (state.phase == Phase::RobKong && !HasKongRobbing(state.settings.rules)) {
            return std::unexpected(Format("a kong is open to robbing, which the rules do not allow"));
        }
        const bool window = state.phase == Phase::Claim || state.phase == Phase::RobKong;
        if (!window) {
            if (state.pendingTile.IsValid()) {
                return std::unexpected(Format("a tile is pending but no window is open"));
            }
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (state.claimStatus[seat] != ClaimStatus::NotInWindow || state.claims[seat] != ClaimOption{}) {
                    return std::unexpected(Format("seat {} has a claim status but no window is open", seat));
                }
            }
        } else {
            if (!state.pendingTile.IsPlayable()) {
                return std::unexpected(Format("a window is open but no playable tile is pending"));
            }
            if (state.phase == Phase::Claim) {
                if (state.drawnTile.IsValid()) {
                    return std::unexpected(Format("a drawn tile is kept in a claim window"));
                }
                if (state.discards.empty() || state.discards.back().tile != state.pendingTile || state.discards.back().seat != state.current) {
                    return std::unexpected(Format("the pending tile is not the last discard of seat {}", state.current));
                }
            } else {
                const PlayerHand& owner = state.hands[state.current];
                const int held = owner.CountConcealed(state.pendingTile);
                const bool added = held > 0 && FindPung(owner, state.pendingTile) != nullptr;
                const bool concealed = state.settings.rules.orphansRobConcealedKong && !state.pendingTile.IsRed() && owner.CountKind(state.pendingTile) == kCopiesPerTile;
                if (!added && !concealed) {
                    return std::unexpected(Format("seat {} is adding a tile to a kong but has no open pung of it and the fourth tile", state.current));
                }
            }
        }

        HandModel model;
        model._settings = state.settings;
        model._seatWinds = state.seatWinds;
        model._roundWind = state.roundWind;
        model._east = state.east;
        model._wall = Wall::FromParts(eastl::move(state.loose), eastl::move(state.live), eastl::move(state.dead));
        model._hands = eastl::move(state.hands);
        model._discards = eastl::move(state.discards);
        model._moves = eastl::move(state.moves);
        model._phase = state.phase;
        model._current = state.current;
        model._drawnTile = state.drawnTile;
        model._drawnLoose = state.drawnLoose;
        model._claimStatus = state.claimStatus;
        model._claims = state.claims;
        model._pendingTile = state.pendingTile;
        model._result = state.result;
        model._lastWindow = eastl::move(state.lastWindow);
        model._windowSerial = state.windowSerial;
        model._openIndicators = state.openIndicators;
        model._pendingIndicators = state.pendingIndicators;
        model._shortOfStake = state.shortOfStake;
        model._honba = state.honba;
        model._tableStakes = state.tableStakes;
        model._barredDiscards = state.barredDiscards;

        if (window) {
            bool someoneToDecide = false;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const ClaimStatus status = model._claimStatus[seat];
                if (seat == model._current) {
                    if (status != ClaimStatus::NotInWindow || model._claims[seat] != ClaimOption{}) {
                        return std::unexpected(Format("seat {}, whose tile is pending, has a claim status", seat));
                    }
                    continue;
                }
                // Who is in the window is fixed by the hands when it opens, and no hand changes meanwhile: the seats that could claim.
                const ClaimOptionList options = model.PendingClaimOptions(seat);
                if (status == ClaimStatus::NotInWindow) {
                    if (!options.empty()) {
                        return std::unexpected(Format("seat {} could claim the pending tile but is not in the window", seat));
                    }
                    continue;
                }
                if (options.empty()) {
                    return std::unexpected(Format("seat {} is in the window but has no claim", seat));
                }
                someoneToDecide = someoneToDecide || status == ClaimStatus::Waiting;
                if (status == ClaimStatus::Claimed ? eastl::find(options.begin(), options.end(), model._claims[seat]) == options.end() : model._claims[seat] != ClaimOption{}) {
                    return std::unexpected(Format("seat {} has a claim that does not fit its status or that it cannot make", seat));
                }
            }
            if (!someoneToDecide) {
                return std::unexpected(Format("the window is open but every seat has decided"));
            }
        }
        return model;
    }

    HandModel HandModel::ForDisplay(HandState state) {
        HandModel model;
        model._settings = state.settings;
        model._seatWinds = state.seatWinds;
        model._roundWind = state.roundWind;
        model._east = state.east;
        model._wall = Wall::FromParts(eastl::move(state.loose), eastl::move(state.live), eastl::move(state.dead));
        model._hands = eastl::move(state.hands);
        model._discards = eastl::move(state.discards);
        model._moves = eastl::move(state.moves);
        model._phase = state.phase;
        model._current = state.current;
        model._drawnTile = state.drawnTile;
        model._drawnLoose = state.drawnLoose;
        model._claimStatus = state.claimStatus;
        model._claims = state.claims;
        model._pendingTile = state.pendingTile;
        model._result = state.result;
        model._lastWindow = eastl::move(state.lastWindow);
        model._windowSerial = state.windowSerial;
        model._openIndicators = state.openIndicators;
        model._pendingIndicators = state.pendingIndicators;
        model._shortOfStake = state.shortOfStake;
        model._honba = state.honba;
        model._tableStakes = state.tableStakes;
        model._barredDiscards = state.barredDiscards;
        model._displayOnly = true;
        return model;
    }

    HandStatus HandModel::CheckOwnTurn(Seat seat) const {
        if (_displayOnly || _phase != Phase::Discard) {
            return std::unexpected(HandError::WrongPhase);
        }
        if (seat != _current || !IsSeat(seat)) {
            return std::unexpected(HandError::NotYourTurn);
        }
        return {};
    }

    HandStatus HandModel::Discard(Seat seat, Tile tile, bool declareCalling) {
        if (const HandStatus turn = CheckOwnTurn(seat); !turn) {
            return turn;
        }
        PlayerHand& hand = _hands[seat];
        if (hand.CountConcealed(tile) == 0) {
            return std::unexpected(HandError::TileNotInHand);
        }
        if (IsLocked(*this, seat) && tile != _drawnTile) {
            return std::unexpected(HandError::HandLocked);
        }
        if (IsBarred(_barredDiscards, tile)) {
            return std::unexpected(HandError::BarredDiscard);
        }
        if (declareCalling) {
            if (hand.callingDeclared) {
                return std::unexpected(HandError::AlreadyCalling);
            }
            if (!MayDeclareCalling(*this, seat)) {
                return std::unexpected(HandError::CannotDeclare);
            }
            TileCounts counts = CountTiles(hand.concealed);
            if (!IsWaitingWithout(counts, tile, static_cast<int>(hand.melds.size()), CountMeldTiles(hand.melds), _settings.rules.sevenPairsAnySuits)) {
                return std::unexpected(HandError::NotWaiting);
            }
        }

        hand.RemoveConcealed(tile);
        if (declareCalling) {
            hand.callingDeclared = true;
            hand.callingAtDiscardCount = hand.discardCount;
        }
        if (_settings.rules.furiten) {
            ++hand.discardedKinds[tile.Id()];
            // A declared seat keeps a missed win to the end of the hand; the declaring discard itself still forgets it.
            if (declareCalling || !hand.callingDeclared) {
                hand.passedWin = false;
            }
        }
        ++hand.discardCount;
        _discards.push_back({tile, seat});
        _moves.push_back({.kind = MoveKind::Discard, .seat = seat, .tile = tile, .declaredCalling = declareCalling});
        _drawnTile = Tile{};
        _drawnLoose = false;
        _barredDiscards.clear();
        // Before the window, so that a win on this discard counts them.
        OpenPendingIndicators();
        AfterDiscard(seat, tile);
        return {};
    }

    HandStatus HandModel::DeclareWin(Seat seat) {
        if (const HandStatus turn = CheckOwnTurn(seat); !turn) {
            return turn;
        }
        const PlayerHand& hand = _hands[seat];
        if (!MaySeatWin(_settings.rules, hand.callingDeclared, WinSource::SelfDraw)) {
            return std::unexpected(HandError::NotCalling);
        }
        if (!CanWinBySelfDraw(*this, seat, _drawnLoose)) {
            return std::unexpected(HandError::CannotWin);
        }
        FinishWin(seat, _drawnTile, WinSource::SelfDraw, seat, _drawnLoose);
        return {};
    }

    HandStatus HandModel::DeclareAbortDraw(Seat seat) {
        if (const HandStatus turn = CheckOwnTurn(seat); !turn) {
            return turn;
        }
        if (!MayAbort(*this, seat)) {
            return std::unexpected(HandError::CannotAbort);
        }
        FinishDrawn(DrawnKind::NineTerminals, seat, WinSource::SelfDraw);
        return {};
    }

    HandStatus HandModel::DeclareConcealedKong(Seat seat, Tile tile) {
        if (const HandStatus turn = CheckOwnTurn(seat); !turn) {
            return turn;
        }
        // The kong takes all four copies, so its plain tile names it
        if (tile.IsRed() || _hands[seat].CountKind(tile) < kCopiesPerTile || !MayDeclareKong(*this) || !LockAllowsKong(*this, tile)) {
            return std::unexpected(HandError::IllegalKong);
        }
        _barredDiscards.clear();
        if (!_settings.rules.orphansRobConcealedKong) {
            CompleteKong(seat, tile);
        } else if (!OpenWindow(Phase::RobKong, seat, tile)) {
            MarkPassedWins(seat, tile, true);
            CompleteKong(seat, tile);
        }
        return {};
    }

    HandStatus HandModel::UpgradeKong(Seat seat, Tile tile) {
        if (const HandStatus turn = CheckOwnTurn(seat); !turn) {
            return turn;
        }
        PlayerHand& hand = _hands[seat];
        const Meld* pung = FindPung(hand, tile);
        if (pung == nullptr || IsLocked(*this, seat) || !MayDeclareKong(*this) || !UpgradesWith(*this, tile)) {
            return std::unexpected(HandError::IllegalKong);
        }
        _barredDiscards.clear();
        _moves.push_back({.kind = MoveKind::UpgradeKong, .seat = seat, .tile = tile, .meld = static_cast<int>(pung - hand.melds.data())});
        if (!OpenWindow(Phase::RobKong, seat, tile)) {
            MarkPassedWins(seat, tile, false);
            CompleteKong(seat, tile);
        }
        return {};
    }

    HandStatus HandModel::Claim(Seat seat, ClaimKind kind, Tile chowFirst, bool takesRed) {
        if (_displayOnly || (_phase != Phase::Claim && _phase != Phase::RobKong)) {
            return std::unexpected(HandError::WrongPhase);
        }
        if (!IsSeat(seat) || seat == _current) {
            return std::unexpected(HandError::NotYourTurn);
        }
        // Whether the seat is in the window comes first, so that a seat outside it gets the same answer for every claim.
        if (_claimStatus[seat] == ClaimStatus::NotInWindow) {
            return std::unexpected(HandError::NotYourTurn);
        }
        if (_claimStatus[seat] != ClaimStatus::Waiting) {
            return std::unexpected(HandError::AlreadyDecided);
        }
        const ClaimOption claim{kind, kind == ClaimKind::Chow ? chowFirst : Tile{}, takesRed};
        const ClaimOptionList options = PendingClaimOptions(seat);
        if (eastl::find(options.begin(), options.end(), claim) == options.end()) {
            if (kind != ClaimKind::Mahjong || takesRed) {
                return std::unexpected(HandError::IllegalClaim);
            }
            const WinSource source = _phase == Phase::RobKong ? WinSource::RobbedKong : WinSource::Discard;
            const PlayerHand& hand = _hands[seat];
            if (!MaySeatWin(_settings.rules, hand.callingDeclared, source)) {
                return std::unexpected(HandError::NotCalling);
            }
            const bool anySuits = _settings.rules.sevenPairsAnySuits;
            const bool furiten = _settings.rules.furiten && WinsWith(hand, _pendingTile, anySuits) && IsFuriten(hand, anySuits);
            return std::unexpected(furiten ? HandError::Furiten : HandError::CannotWin);
        }
        _claims[seat] = claim;
        _claimStatus[seat] = ClaimStatus::Claimed;
        ResolveClaims();
        return {};
    }

    HandStatus HandModel::Pass(Seat seat) {
        if (_displayOnly || (_phase != Phase::Claim && _phase != Phase::RobKong)) {
            return std::unexpected(HandError::WrongPhase);
        }
        if (!IsSeat(seat) || _claimStatus[seat] == ClaimStatus::NotInWindow) {
            return std::unexpected(HandError::NotYourTurn);
        }
        if (_claimStatus[seat] != ClaimStatus::Waiting) {
            return std::unexpected(HandError::AlreadyDecided);
        }
        _claimStatus[seat] = ClaimStatus::Passed;
        ResolveClaims();
        return {};
    }

    Vector<Seat> HandModel::PendingClaimSeats() const {
        Vector<Seat> seats;
        if (_phase == Phase::Claim || _phase == Phase::RobKong) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (_claimStatus[seat] == ClaimStatus::Waiting) {
                    seats.push_back(seat);
                }
            }
        }
        return seats;
    }

    bool HandModel::AwaitsClaim(Seat seat) const noexcept {
        return (_phase == Phase::Claim || _phase == Phase::RobKong) && IsSeat(seat) && _claimStatus[seat] == ClaimStatus::Waiting;
    }

    ClaimOptionList HandModel::PendingClaimOptions(Seat seat) const {
        return ClaimOptionsFor(*this, seat, _current, _pendingTile, _phase);
    }

    Vector<ClaimOption> HandModel::LegalClaims(Seat seat) const {
        if (_displayOnly || !AwaitsClaim(seat)) {
            return {};
        }
        const ClaimOptionList options = PendingClaimOptions(seat);
        return Vector<ClaimOption>(options.begin(), options.end());
    }

    Vector<HandAction> HandModel::LegalActions(Seat seat) const {
        Vector<HandAction> actions;
        if (_displayOnly || !IsSeat(seat)) {
            return actions;
        }
        const PlayerHand& hand = _hands[seat];
        if (_phase == Phase::Discard && seat == _current) {
            actions.reserve(kMostTurnActions);
            TileCounts counts = CountTiles(hand.concealed);
            const TileCounts meldTiles = CountMeldTiles(hand.melds);
            const int meldCount = static_cast<int>(hand.melds.size());
            const bool mayKong = MayDeclareKong(*this);
            const bool locked = IsLocked(*this, seat);
            const bool mayDeclare = !hand.callingDeclared && MayDeclareCalling(*this, seat);
            for (size_t i = 0; i < hand.concealed.size(); ++i) {
                const Tile tile = hand.concealed[i];
                if ((i > 0 && hand.concealed[i - 1] == tile) || (locked && tile != _drawnTile) || IsBarred(_barredDiscards, tile)) {
                    continue;
                }
                actions.push_back(HandAction::MakeDiscard(tile));
                if (mayDeclare && IsWaitingWithout(counts, tile, meldCount, meldTiles, _settings.rules.sevenPairsAnySuits)) {
                    actions.push_back(HandAction::MakeDiscard(tile, true));
                }
            }
            if (MaySeatWin(_settings.rules, hand.callingDeclared, WinSource::SelfDraw) && CanWinBySelfDraw(*this, seat, _drawnLoose)) {
                actions.push_back(HandAction::MakeDeclareWin());
            }
            for (size_t i = 0; i < hand.concealed.size(); ++i) {
                const Tile tile = hand.concealed[i];
                if (i > 0 && SameKind(hand.concealed[i - 1], tile)) {
                    continue;
                }
                if (mayKong && hand.CountKind(tile) == kCopiesPerTile && LockAllowsKong(*this, tile)) {
                    actions.push_back(HandAction::MakeConcealedKong(tile.Plain()));
                }
                if (mayKong && !locked && FindPung(hand, tile) != nullptr && UpgradesWith(*this, tile)) {
                    actions.push_back(HandAction::MakeUpgradeKong(tile));
                }
            }
            if (MayAbort(*this, seat)) {
                actions.push_back(HandAction::MakeAbortDraw());
            }
        } else if (AwaitsClaim(seat)) {
            actions.reserve(kMostWindowActions);
            for (const ClaimOption& option : PendingClaimOptions(seat)) {
                actions.push_back(HandAction::MakeClaim(option.kind, option.chowFirst, option.takesRed));
            }
            actions.push_back(HandAction::MakePass());
        }
        return actions;
    }

    HandStatus HandModel::Apply(Seat seat, const HandAction& action) {
        if (_displayOnly) {
            return std::unexpected(HandError::WrongPhase);
        }
        if (!IsSeat(seat)) {
            return std::unexpected(HandError::NotYourTurn);
        }
        switch (action.kind) {
            case ActionKind::Discard:
                return Discard(seat, action.tile, action.declareCalling);
            case ActionKind::DeclareWin:
                return DeclareWin(seat);
            case ActionKind::ConcealedKong:
                return DeclareConcealedKong(seat, action.tile);
            case ActionKind::UpgradeKong:
                return UpgradeKong(seat, action.tile);
            case ActionKind::Claim:
                return Claim(seat, action.claim, action.chowFirst, action.takesRed);
            case ActionKind::Pass:
                return Pass(seat);
            case ActionKind::AbortDraw:
                return DeclareAbortDraw(seat);
        }
        return std::unexpected(HandError::WrongPhase);
    }

    void HandModel::StartTurn(Seat seat) {
        Receive(seat, _wall.Draw(), false);
    }

    void HandModel::Receive(Seat seat, Optional<Tile> first, bool loose) {
        Optional<Tile> tile = first;
        while (tile.has_value() && _settings.flowers && tile->IsBonus()) {
            _hands[seat].bonus.push_back(*tile);
            tile = _wall.DrawLoose();
            loose = true;
        }
        if (!tile.has_value()) {
            FinishDrawn();
            return;
        }
        _hands[seat].AddConcealed(*tile);
        _current = seat;
        _drawnTile = *tile;
        _drawnLoose = loose;
        _phase = Phase::Discard;
    }

    void HandModel::AfterDiscard(Seat seat, Tile tile) {
        if (!OpenWindow(Phase::Claim, seat, tile)) {
            MarkPassedWins(seat, tile, false);
            LeaveDiscard(seat);
        }
    }

    void HandModel::LeaveDiscard(Seat from) {
        if (const Optional<DrawnKind> abort = AbortOfDiscard(*this)) {
            FinishDrawn(*abort);
            return;
        }
        StartTurn(NextSeat(from));
    }

    void HandModel::MarkPassedWins(Seat from, Tile tile, bool concealedKong) noexcept {
        const RuleSet& rules = _settings.rules;
        if (!rules.furiten) {
            return;
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            PlayerHand& hand = _hands[seat];
            if (seat != from && (concealedKong ? CompletesOrphans(hand, tile) : WinsWith(hand, tile, rules.sevenPairsAnySuits))) {
                hand.passedWin = true;
            }
        }
    }

    bool HandModel::OpenWindow(Phase phase, Seat from, Tile tile) {
        bool open = false;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (!ClaimOptionsFor(*this, seat, from, tile, phase).empty()) {
                _claimStatus[seat] = ClaimStatus::Waiting;
                open = true;
            }
        }
        if (open) {
            _phase = phase;
            _current = from;
            _pendingTile = tile;
        }
        return open;
    }

    Seat HandModel::BestClaimant() const {
        // Seats are looked at in counter-clockwise order from `_current`, so on a tie of priority (two mahjong claims) the farther
        // seat is the one that comes last; under `allRonWin` the nearer one, met first, is kept.
        const bool nearerWinsTie = _settings.rules.allRonWin;
        Seat winner = kNoSeat;
        for (int step = 1; step < kSeatCount; ++step) {
            const Seat seat = (_current + step) % kSeatCount;
            if (_claimStatus[seat] != ClaimStatus::Claimed) {
                continue;
            }
            const int priority = ClaimPriority(_claims[seat].kind);
            const int held = winner == kNoSeat ? 0 : ClaimPriority(_claims[winner].kind);
            if (priority > held || (priority == held && !nearerWinsTie)) {
                winner = seat;
            }
        }
        return winner;
    }

    bool HandModel::WindowIsDecided() const {
        const Seat best = BestClaimant();
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (_claimStatus[seat] != ClaimStatus::Waiting) {
                continue;
            }
            if (best == kNoSeat) {
                return false;
            }
            // The waiting seat matters with a higher priority, the same one from farther away, or a mahjong that would win too.
            const int bestPriority = ClaimPriority(_claims[best].kind);
            const bool farther = Offset(_current, seat) > Offset(_current, best);
            for (const ClaimOption& option : PendingClaimOptions(seat)) {
                const int priority = ClaimPriority(option.kind);
                const bool shares = _settings.rules.allRonWin && option.kind == ClaimKind::Mahjong;
                if (shares || priority > bestPriority || (priority == bestPriority && farther)) {
                    return false;
                }
            }
        }
        return true;
    }

    void HandModel::ResolveClaims() {
        if (!WindowIsDecided()) {
            return;
        }
        const Seat from = _current;
        // Three wins on one tile abort the hand: nobody is the winner and every claim is beaten.
        const auto claimsMahjong = [this](Seat seat) { return _claimStatus[seat] == ClaimStatus::Claimed && _claims[seat].kind == ClaimKind::Mahjong; };
        const bool threeWins =
            _settings.rules.abortiveDraws && _settings.rules.allRonWin && claimsMahjong(NextSeat(from)) && claimsMahjong(NextSeat(NextSeat(from))) && claimsMahjong(NextSeat(NextSeat(NextSeat(from))));
        const Seat winner = threeWins ? kNoSeat : BestClaimant();
        const ClaimOption claim = winner == kNoSeat ? ClaimOption{} : _claims[winner];
        const bool robbing = _phase == Phase::RobKong;
        const Tile tile = _pendingTile;
        Array<bool, kSeatCount> alsoWon{};
        if (_settings.rules.allRonWin && winner != kNoSeat && claim.kind == ClaimKind::Mahjong) {
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                alsoWon[seat] = seat != winner && _claimStatus[seat] == ClaimStatus::Claimed && _claims[seat].kind == ClaimKind::Mahjong;
            }
        }
        if (!robbing) {
            ClaimWindowResult record{.serial = ++_windowSerial, .from = from, .tile = tile, .winner = winner, .winningKind = claim.kind};
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (_claimStatus[seat] == ClaimStatus::Claimed && seat != winner && !alsoWon[seat]) {
                    record.beaten.push_back({seat, _claims[seat].kind, _claims[seat].chowFirst});
                }
            }
            _lastWindow = eastl::move(record);
        }
        _claimStatus = {};
        _claims = {};
        _pendingTile = Tile{};
        // Only as the window closes, so that the claims inside it do not move, and before a claim changes a hand.
        if (winner == kNoSeat || claim.kind != ClaimKind::Mahjong) {
            MarkPassedWins(from, tile, robbing && FindPung(_hands[from], tile) == nullptr);
        }
        if (threeWins) {
            // The tile stays where it was.
            FinishDrawn(DrawnKind::ThreeWins, from, robbing ? WinSource::RobbedKong : WinSource::Discard);
            return;
        }
        if (robbing) {
            ResolveRobbery(from, winner, tile, alsoWon);
            return;
        }
        if (winner == kNoSeat) {
            LeaveDiscard(from);
            return;
        }

        _discards.pop_back();  // the pending tile is the last discard
        if (claim.kind == ClaimKind::Mahjong) {
            _hands[winner].AddConcealed(tile);
            FinishWin(winner, tile, WinSource::Discard, from, false);
            _result->alsoWon = alsoWon;
            return;
        }
        ExposeClaim(winner, claim, from, tile);
        _moves.push_back({.kind = MoveKindOf(claim.kind), .seat = winner, .tile = tile, .from = from, .meld = static_cast<int>(_hands[winner].melds.size()) - 1});
        if (claim.kind == ClaimKind::Kong) {
            OpenKongIndicator(false);
            Receive(winner, _wall.DrawLoose(), true);
            return;
        }
        _current = winner;
        _drawnTile = Tile{};
        _drawnLoose = false;
        _phase = Phase::Discard;
        if (_settings.rules.noKuikae) {
            _barredDiscards = BarredAfter(_hands[winner].melds.back());
        }
    }

    void HandModel::ResolveRobbery(Seat owner, Seat robber, Tile tile, const Array<bool, kSeatCount>& alsoWon) {
        if (robber == kNoSeat) {
            CompleteKong(owner, tile);
            return;
        }
        // The tile is taken from the kong: the owner keeps its pung and loses the fourth tile.
        [[maybe_unused]] const bool removed = _hands[owner].RemoveConcealed(tile);
        ASSERT(removed, "ResolveRobbery: the robbed tile is not in the owner's hand");
        _hands[robber].AddConcealed(tile);
        FinishWin(robber, tile, WinSource::RobbedKong, owner, false);
        _result->alsoWon = alsoWon;
    }

    void HandModel::CompleteKong(Seat seat, Tile tile) {
        PlayerHand& hand = _hands[seat];
        // The callers guarantee the tiles: an open pung and the fourth tile, or all four (`Restore` refuses a window with neither).
        Meld* pung = FindPung(hand, tile);
        const bool concealed = pung == nullptr;
        const auto take = [&hand](Tile face) {
            [[maybe_unused]] const bool removed = hand.RemoveConcealed(face);
            ASSERT(removed, "CompleteKong: a tile of the kong is not in the hand");
        };
        if (concealed) {
            Meld meld;
            meld.kind = MeldKind::Kong;
            meld.concealed = true;
            meld.first = tile.Plain();
            meld.red = HoldsRedOf(hand, tile);
            if (meld.red) {
                take(Tile::RedFive(tile.Suit()));
            }
            for (int copy = meld.red ? 1 : 0; copy < kCopiesPerTile; ++copy) {
                take(meld.first);
            }
            hand.melds.push_back(meld);
            _moves.push_back({.kind = MoveKind::ConcealedKong, .seat = seat, .meld = static_cast<int>(hand.melds.size()) - 1});
        } else {
            take(tile);
            pung->kind = MeldKind::Kong;
            pung->red = pung->red || tile.IsRed();
        }
        OpenKongIndicator(concealed);
        Receive(seat, _wall.DrawLoose(), true);
    }

    ClaimTileList ClaimTilesFromHand(ClaimKind kind, Tile chowFirst, bool takesRed, Tile claimed) noexcept {
        ClaimTileList tiles;
        if (kind == ClaimKind::Chow) {
            for (const Tile member : ChowTiles(chowFirst)) {
                if (!SameKind(member, claimed)) {
                    tiles.push_back(takesRed && member.Rank() == Tile::kRedRank ? Tile::RedFive(member.Suit()) : member);
                }
            }
            return tiles;
        }
        if (kind == ClaimKind::Mahjong) {
            return tiles;
        }
        const int fromHand = kind == ClaimKind::Kong ? kKongTilesFromHand : kPungTilesFromHand;
        if (takesRed) {
            tiles.push_back(Tile::RedFive(claimed.Suit()));
        }
        while (static_cast<int>(tiles.size()) < fromHand) {
            tiles.push_back(claimed.Plain());
        }
        return tiles;
    }

    void HandModel::ExposeClaim(Seat claimer, const ClaimOption& claim, Seat from, Tile tile) {
        PlayerHand& hand = _hands[claimer];
        Meld meld;
        meld.concealed = false;
        meld.from = from;
        meld.fromDiscard = true;
        meld.claimed = tile;
        meld.red = tile.IsRed() || claim.takesRed;
        if (claim.kind == ClaimKind::Chow) {
            meld.kind = MeldKind::Chow;
            meld.first = claim.chowFirst;
        } else {
            meld.kind = claim.kind == ClaimKind::Kong ? MeldKind::Kong : MeldKind::Pung;
            meld.first = tile.Plain();
        }
        for (const Tile face : ClaimTilesFromHand(claim.kind, claim.chowFirst, claim.takesRed, tile)) {
            [[maybe_unused]] const bool removed = hand.RemoveConcealed(face);
            ASSERT(removed, "ExposeClaim: a tile of the claim is not in the hand");
        }
        hand.melds.push_back(meld);
    }

    DoraIndicators HandModel::IndicatorsFrom(size_t first) const noexcept {
        DoraIndicators indicators;
        const Vector<Tile>& dead = _wall.DeadWall();
        for (size_t i = 0; i < static_cast<size_t>(_openIndicators) && i < kMostDoraIndicators && first + i < dead.size(); ++i) {
            indicators.push_back(dead[first + i]);
        }
        return indicators;
    }

    void HandModel::OpenPendingIndicators() noexcept {
        _openIndicators += _pendingIndicators;
        _pendingIndicators = 0;
    }

    void HandModel::OpenKongIndicator(bool concealed) noexcept {
        if (!_settings.rules.doraWall) {
            return;
        }
        OpenPendingIndicators();
        ++(concealed ? _openIndicators : _pendingIndicators);
    }

    void HandModel::FinishDrawn(DrawnKind draw, Seat from, WinSource source) {
        _result = HandResult{.source = source, .from = from, .draw = draw};
        _phase = Phase::Finished;
    }

    void HandModel::FinishWin(Seat winner, Tile tile, WinSource source, Seat from, bool loose) {
        _result = MakeWin(*this, winner, tile, source, from, loose);
        _phase = Phase::Finished;
    }

}  // namespace BECore::Mahjong
