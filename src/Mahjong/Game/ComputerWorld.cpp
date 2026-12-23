#include "ComputerWorld.h"

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Deal.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    namespace {

        /// The other seats' unseen copies, per kind, as signed numbers (the pile arithmetic goes below 0 on a view no hand makes).
        using KindNumbers = Array<int, kKindCount>;

        /// What is drawn for one seat that is not the viewer: its hidden tiles and its melds (the open ones, then the concealed kongs).
        struct SeatSample {
            Vector<Meld> melds;
            /// How many concealed tiles the seat has to be given from the pool.
            int hiddenCount = 0;
            Vector<Tile> hidden;
            /// `PlayerHand::passedWin` of the sampled hand.
            bool passedWin = false;
        };

        /// The seat that holds East when `view.seat` has `view.seatWind`.
        Seat EastSeatOf(const TableView& view) noexcept {
            return (view.seat - static_cast<int>(view.seatWind) + kSeatCount) % kSeatCount;
        }

        /// The tiles a hand of this phase holds, melds counted three each (as `HandModel` counts): 13, one more for the seat that acts.
        int HeldTiles(const TableView& view, Seat seat) noexcept {
            const bool acts = (view.phase == Phase::Discard || view.phase == Phase::RobKong) && seat == view.currentSeat;
            return acts ? kDealtTiles + 1 : kDealtTiles;
        }

        /// Whether `melds` holds an open pung of `tile` (what an upgraded kong grows from).
        bool HasOpenPung(const Vector<Meld>& melds, Tile tile) noexcept {
            for (const Meld& meld : melds) {
                if (meld.kind == MeldKind::Pung && !meld.concealed && SameKind(meld.first, tile)) {
                    return true;
                }
            }
            return false;
        }

        /// Where the sample has to put the red fives the view does not place itself.
        struct RedFives {
            /// The red five of the suit is one of the unseen copies of its five.
            Array<bool, kSuitCount> unseen{};
            /// It has been seen and lies in none of the places the view names, so it lies in the pile.
            Array<bool, kSuitCount> inPile{};
        };

        /// How often each red five stands in a place the view names: the seat's own tiles and melds, the open melds, the indicators
        /// and the pending tile of a window.
        Array<int, kSuitCount> PlacedRedFives(const TableView& view) noexcept {
            Array<int, kSuitCount> placed{};
            const auto place = [&placed](Tile tile) {
                if (tile.IsRed()) {
                    ++placed[SuitIndex(tile.Suit())];
                }
            };
            const auto placeMelds = [&placed](const Vector<Meld>& melds) {
                for (const Meld& meld : melds) {
                    if (meld.red && meld.first.IsSuit()) {
                        ++placed[SuitIndex(meld.first.Suit())];
                    }
                }
            };
            for (const Tile tile : view.own.concealed) {
                place(tile);
            }
            placeMelds(view.own.melds);
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (seat != view.seat) {
                    placeMelds(view.seats[seat].openMelds);
                    placeMelds(view.seats[seat].shownKongs);
                }
            }
            for (const Tile indicator : view.doraIndicators) {
                place(indicator);
            }
            if (view.phase == Phase::Claim || view.phase == Phase::RobKong) {
                place(view.pendingTile);
            }
            return placed;
        }

        /// nullopt when the view contradicts itself: a red five in two places, or in one though the view does not see it.
        Optional<RedFives> FindRedFives(const TableView& view) noexcept {
            RedFives reds;
            if (!view.rules.redFives) {
                return reds;
            }
            const Array<int, kSuitCount> placed = PlacedRedFives(view);
            for (size_t suit = 0; suit < kSuitCount; ++suit) {
                if (placed[suit] > (view.redVisible[suit] ? 1 : 0)) {
                    return std::nullopt;
                }
                reds.unseen[suit] = !view.redVisible[suit];
                reds.inPile[suit] = view.redVisible[suit] && placed[suit] == 0;
            }
            return reds;
        }

        /// Whether `kind` is a five whose red face `reds` marks; the mark is taken, so one copy gets it.
        bool TakeRed(Array<bool, kSuitCount>& reds, Tile kind) noexcept {
            if (!kind.IsSuit() || kind.Rank() != Tile::kRedRank) {
                return false;
            }
            return eastl::exchange(reds[SuitIndex(kind.Suit())], false);
        }

        /// The face of one more copy of the kind `id`: the red five the first time where `reds` marks it.
        Tile FaceOf(Array<bool, kSuitCount>& reds, uint8_t id) noexcept {
            const Tile kind{id};
            return TakeRed(reds, kind) ? Tile::RedFive(kind.Suit()) : kind;
        }

        /// Takes `count` random tiles out of `pool[begin..)` and puts them at `pool[begin..begin + count)` (a partial Fisher-Yates; the
        /// pool stays a bag of the same tiles, so a rejected draw needs no undoing). `count` must not exceed what is left.
        void DrawToFront(Vector<Tile>& pool, size_t begin, size_t count, MahjongRng& rng) {
            for (size_t i = 0; i < count; ++i) {
                const size_t left = pool.size() - begin - i;
                const size_t pick = begin + i + rng.Below(static_cast<uint32_t>(left));
                eastl::swap(pool[begin + i], pool[pick]);
            }
        }

        /// The hidden tiles `pool[begin..begin + count)`, counted.
        TileCounts CountDrawn(const Vector<Tile>& pool, size_t begin, size_t count) noexcept {
            TileCounts counts{};
            for (size_t i = 0; i < count; ++i) {
                ++counts[pool[begin + i].Id()];
            }
            return counts;
        }

        /// The kinds that have gone by the declared `seat` since it declared, the pending discard not among them: it has not gone by yet.
        TileCounts PassedBy(const TableView& view, Seat seat) noexcept {
            TileCounts passed = view.seats[seat].passedKinds;
            if (view.phase == Phase::Claim && seat != view.currentSeat && passed[view.pendingTile.Id()] > 0) {
                --passed[view.pendingTile.Id()];
            }
            return passed;
        }

        /// The kongs the view shows made, of every seat: one still in the robbing window is none.
        int KongsOf(const TableView& view) noexcept {
            int kongs = 0;
            for (const PublicSeat& info : view.seats) {
                kongs += info.concealedKongs;
                for (const Meld& meld : info.openMelds) {
                    kongs += meld.kind == MeldKind::Kong ? 1 : 0;
                }
            }
            return kongs;
        }

        /// The tiles a self-draw win can have been made with: those whose removal leaves a hand that waits for exactly them.
        Vector<Tile> WinningDraws(const TableView& view) {
            TileCounts counts = CountTiles(view.own.concealed);
            const TileCounts meldTiles = CountMeldTiles(view.own.melds);
            const int meldCount = static_cast<int>(view.own.melds.size());
            Vector<Tile> candidates;
            for (const Tile tile : view.own.concealed) {
                if (!candidates.empty() && candidates.back() == tile) {
                    continue;
                }
                --counts[tile.Id()];
                for (const Tile wait : WinningTiles(counts, meldCount, meldTiles, view.rules.sevenPairsAnySuits)) {
                    if (SameKind(wait, tile)) {
                        candidates.push_back(tile);
                        break;
                    }
                }
                ++counts[tile.Id()];
            }
            return candidates;
        }

        /// The tile a self-draw win was made with: random among `WinningDraws`.
        Tile PickWinningDraw(const TableView& view, MahjongRng& rng) {
            const Vector<Tile> candidates = WinningDraws(view);
            if (candidates.empty()) {
                return view.own.concealed.back();
            }
            return candidates[rng.Below(static_cast<uint32_t>(candidates.size()))];
        }

        /// Under a minimum score the drawn tile and whether it came from the loose reserve decide whether the win is listed: sets a
        /// pair of `candidates` under which the hand lists what the view lists, a live draw when one does. Leaves `state` as it was
        /// when no pair does.
        void SetDrawThatListsTheSame(HandState& state, const TableView& view, const Vector<Tile>& candidates, MahjongRng& rng) {
            for (const bool loose : {false, true}) {
                Vector<Tile> fitting;
                for (const Tile tile : candidates) {
                    HandState trial = state;
                    trial.drawnTile = tile;
                    trial.drawnLoose = loose;
                    const std::expected<HandModel, String> model = HandModel::Restore(eastl::move(trial));
                    if (model && model->LegalActions(view.seat) == view.legal) {
                        fitting.push_back(tile);
                    }
                }
                if (!fitting.empty()) {
                    state.drawnTile = PickOne(fitting, rng);
                    state.drawnLoose = loose;
                    return;
                }
            }
        }

    }  // namespace

    Optional<HandModel> SampleWorld(const TableView& view, MahjongRng& rng) {
        BE_PROFILE_SCOPE("Search::SampleWorld");
        const bool window = view.phase == Phase::Claim || view.phase == Phase::RobKong;
        if (!IsSeat(view.seat) || view.legal.empty() || view.phase == Phase::Finished || view.own.concealed.empty()) {
            return std::nullopt;
        }
        if (window ? (!IsSeat(view.currentSeat) || view.currentSeat == view.seat || !view.pendingTile.IsPlayable()) : view.currentSeat != view.seat) {
            return std::nullopt;
        }
        // A robbing window with no open pung of the tile is about a concealed kong: its owner holds the four tiles.
        const bool concealedRobbed = view.phase == Phase::RobKong && !HasOpenPung(view.seats[view.currentSeat].openMelds, view.pendingTile);
        if (concealedRobbed && !view.rules.orphansRobConcealedKong) {
            return std::nullopt;
        }
        const int robbedCopies = view.phase != Phase::RobKong ? 0 : concealedRobbed ? kCopiesPerTile : 1;
        const Seat east = EastSeatOf(view);
        Optional<RedFives> reds = FindRedFives(view);
        if (!reds) {
            return std::nullopt;
        }
        // The pool: the copies nobody here can see.
        KindNumbers unseen{};
        for (uint8_t id = 0; id < kKindCount; ++id) {
            unseen[id] = UnseenCopies(view, Tile{id});
        }
        if (concealedRobbed) {
            // The pending tile is seen, the three others are the owner's and nobody else may be given one.
            if (unseen[view.pendingTile.Id()] != kCopiesPerTile - 1) {
                return std::nullopt;
            }
            unseen[view.pendingTile.Id()] = 0;
        }

        // The other seats: the melds (a concealed kong the view does not name is a kind of the pool with all four copies) and the number
        // of hidden tiles.
        Array<SeatSample, kSeatCount> samples;
        int hiddenTotal = 0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat == view.seat) {
                continue;
            }
            SeatSample& sample = samples[seat];
            const PublicSeat& info = view.seats[seat];
            sample.melds = info.openMelds;
            sample.melds.insert(sample.melds.end(), info.shownKongs.begin(), info.shownKongs.end());
            for (int kong = static_cast<int>(info.shownKongs.size()); kong < info.concealedKongs; ++kong) {
                Vector<Tile> kinds;
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    if (unseen[id] == kCopiesPerTile) {
                        kinds.push_back(Tile{id});
                    }
                }
                if (kinds.empty()) {
                    return std::nullopt;
                }
                const Tile kind = kinds[rng.Below(static_cast<uint32_t>(kinds.size()))];
                unseen[kind.Id()] = 0;
                Meld meld;
                meld.kind = MeldKind::Kong;
                meld.concealed = true;
                meld.first = kind;
                meld.red = TakeRed(reds->unseen, kind);
                sample.melds.push_back(meld);
            }
            // The owner of the kong that is being robbed holds its tiles besides; they are not drawn.
            const int kongTiles = seat == view.currentSeat ? robbedCopies : 0;
            sample.hiddenCount = HeldTiles(view, seat) - kTilesPerSet * static_cast<int>(sample.melds.size()) - kongTiles;
            if (sample.hiddenCount < 0) {
                return std::nullopt;
            }
            hiddenTotal += sample.hiddenCount;
        }

        Vector<Tile> pool;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            for (int copy = 0; copy < unseen[id]; ++copy) {
                pool.push_back(FaceOf(reds->unseen, id));
            }
        }
        // A red five nobody was given above: the view leaves no unseen copy for it.
        if (eastl::find(reds->unseen.begin(), reds->unseen.end(), true) != reds->unseen.end()) {
            return std::nullopt;
        }
        if (pool.size() < static_cast<size_t>(hiddenTotal)) {
            return std::nullopt;
        }

        // The bonus tiles: whether the set has them, and the ones nobody has laid open.
        Array<bool, kTileIdCount> bonusOpen{};
        int bonusOpenCount = 0;
        for (const PublicSeat& info : view.seats) {
            for (const Tile tile : info.bonus) {
                if (!tile.IsBonus() || bonusOpen[tile.Id()]) {
                    return std::nullopt;
                }
                bonusOpen[tile.Id()] = true;
                ++bonusOpenCount;
            }
        }
        const WallShape shape = WallShapeOf(view.rules);
        const bool doraWall = view.rules.doraWall;
        if (doraWall && bonusOpenCount > 0) {
            return std::nullopt;
        }
        const int wallPlayable = static_cast<int>(pool.size()) - hiddenTotal;
        // The open indicators are visible, so the pool holds the rest of the dead wall only.
        const int hiddenDead = static_cast<int>(shape.dead) - static_cast<int>(view.doraIndicators.size());
        const int wallWithoutBonus = wallPlayable - view.liveCount - hiddenDead;
        const auto fitsReserve = [&shape](int loose) { return loose >= 0 && loose <= static_cast<int>(shape.reserve); };
        const bool flowers = !doraWall && (view.rules.flowers || bonusOpenCount > 0 || !fitsReserve(wallWithoutBonus));
        const int unseenBonus = flowers ? static_cast<int>(kBonusCount) - bonusOpenCount : 0;
        const int looseCount = wallWithoutBonus + unseenBonus;
        if (!fitsReserve(looseCount)) {
            return std::nullopt;
        }

        // The hidden hands, seat by seat; a declared seat draws again until its 13 tiles wait.
        size_t begin = 0;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat == view.seat) {
                continue;
            }
            SeatSample& sample = samples[seat];
            const size_t count = static_cast<size_t>(sample.hiddenCount);
            TileCounts meldTiles = CountMeldTiles(sample.melds);
            int meldCount = static_cast<int>(sample.melds.size());
            if (concealedRobbed && seat == view.currentSeat) {
                // The hand waits as if the kong were made.
                meldTiles[view.pendingTile.Id()] = kCopiesPerTile;
                ++meldCount;
            }
            DrawToFront(pool, begin, count, rng);
            if (view.seats[seat].callingDeclared) {
                for (int attempt = 1; attempt < kWorldDeclaredTries && !IsWaiting(CountDrawn(pool, begin, count), meldCount, meldTiles, view.rules.sevenPairsAnySuits); ++attempt) {
                    DrawToFront(pool, begin, count, rng);
                }
                sample.passedWin = view.rules.furiten && WaitsOnAny(CountDrawn(pool, begin, count), meldCount, meldTiles, PassedBy(view, seat), view.rules.sevenPairsAnySuits);
            }
            sample.hidden.assign(pool.begin() + begin, pool.begin() + begin + count);
            begin += count;
        }

        // The wall: what is left of the pool and the unseen bonus tiles, in random order.
        Vector<Tile> wall(pool.begin() + begin, pool.end());
        for (uint8_t id = kFirstFlowerId; id < kTileIdCount; ++id) {
            if (flowers && !bonusOpen[id]) {
                wall.push_back(Tile{id});
            }
        }
        rng.Shuffle(wall);

        // The pile: the kinds are what is visible and neither held by the seat nor in an open meld; the number of tiles per seat is its
        // discards less the ones claimed from it.
        KindNumbers pileCounts{};
        const TileCounts ownTiles = CountTiles(view.own.concealed);
        const TileCounts ownMeldTiles = CountMeldTiles(view.own.melds);
        Array<TileCounts, kSeatCount> openMeldTiles{};
        Array<TileCounts, kSeatCount> shownKongTiles{};
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            openMeldTiles[seat] = CountMeldTiles(view.seats[seat].openMelds);
            shownKongTiles[seat] = CountMeldTiles(view.seats[seat].shownKongs);
        }
        Array<int, kSeatCount> quota{};
        int pileSize = 0;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            int count = view.visible[id] - ownTiles[id] - ownMeldTiles[id];
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                count -= seat == view.seat ? 0 : openMeldTiles[seat][id] + shownKongTiles[seat][id];
            }
            for (const Tile indicator : view.doraIndicators) {
                count -= indicator.Id() == id ? 1 : 0;
            }
            if (view.phase == Phase::RobKong && view.pendingTile.Id() == id) {
                --count;
            }
            if (count < 0) {
                return std::nullopt;
            }
            pileCounts[id] = count;
            pileSize += count;
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            quota[seat] += view.seats[seat].discardCount;
            for (const Meld& meld : view.seats[seat].openMelds) {
                if (meld.fromDiscard && IsSeat(meld.from)) {
                    --quota[meld.from];
                }
            }
        }
        int quotaTotal = 0;
        for (const int share : quota) {
            if (share < 0) {
                return std::nullopt;
            }
            quotaTotal += share;
        }
        if (quotaTotal != pileSize) {
            return std::nullopt;
        }
        if (view.phase == Phase::Claim) {
            // The pending discard is the last one of the pile, by the discarder; it is placed after the others.
            if (pileCounts[view.pendingTile.Id()] == 0 || quota[view.currentSeat] == 0) {
                return std::nullopt;
            }
            --pileCounts[view.pendingTile.Id()];
            --quota[view.currentSeat];
        }
        Vector<Tile> pileTiles;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            for (int copy = 0; copy < pileCounts[id]; ++copy) {
                pileTiles.push_back(FaceOf(reds->inPile, id));
            }
        }
        if (eastl::find(reds->inPile.begin(), reds->inPile.end(), true) != reds->inPile.end()) {
            return std::nullopt;
        }
        rng.Shuffle(pileTiles);

        HandState state;
        state.settings.flowers = flowers;
        state.settings.rules = view.rules;
        state.settings.limit = AssumedLimit(view.rules);
        state.seatWinds = MakeSeatWinds(east);
        state.roundWind = view.roundWind;
        state.east = east;
        state.shortOfStake = view.shortOfStake;
        state.honba = view.honba;
        state.tableStakes = view.tableStakes;
        state.barredDiscards = view.barredDiscards;
        const size_t liveCount = static_cast<size_t>(view.liveCount);
        state.loose.assign(wall.begin(), wall.begin() + looseCount);
        state.live.assign(wall.begin() + looseCount, wall.begin() + looseCount + liveCount);
        state.dead.assign(view.doraIndicators.begin(), view.doraIndicators.end());
        state.dead.insert(state.dead.end(), wall.begin() + looseCount + liveCount, wall.end());
        if (doraWall) {
            state.openIndicators = static_cast<int>(view.doraIndicators.size());
            state.pendingIndicators = 1 + KongsOf(view) - state.openIndicators;
        }

        size_t nextPile = 0;
        for (bool placed = true; placed;) {
            placed = false;
            for (int step = 0; step < kSeatCount; ++step) {
                const Seat seat = (east + step) % kSeatCount;
                if (quota[seat] > 0) {
                    --quota[seat];
                    state.discards.push_back({pileTiles[nextPile++], seat});
                    placed = true;
                }
            }
        }
        if (view.phase == Phase::Claim) {
            state.discards.push_back({view.pendingTile, view.currentSeat});
        }

        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            PlayerHand& hand = state.hands[seat];
            if (seat == view.seat) {
                hand = view.own;
                continue;
            }
            const PublicSeat& info = view.seats[seat];
            hand.concealed = samples[seat].hidden;
            if (seat == view.currentSeat && robbedCopies > 0) {
                hand.concealed.push_back(view.pendingTile);
                for (int copy = 1; copy < robbedCopies; ++copy) {
                    hand.concealed.push_back(view.pendingTile.Plain());
                }
            }
            eastl::sort(hand.concealed.begin(), hand.concealed.end());
            hand.melds = samples[seat].melds;
            hand.bonus = info.bonus;
            hand.callingDeclared = info.callingDeclared;
            hand.callingAtDiscardCount = info.callingDeclared && info.discardCount >= 2 ? kWorldLateDeclarationDiscards : 0;
            hand.discardCount = info.discardCount;
            if (view.rules.furiten) {
                hand.discardedKinds = info.discardedKinds;
                hand.passedWin = samples[seat].passedWin;
            }
        }

        state.phase = view.phase;
        state.current = view.currentSeat;
        state.pendingTile = window ? view.pendingTile : Tile{};
        if (view.phase == Phase::RobKong) {
            state.drawnTile = view.pendingTile;
        } else if (view.phase == Phase::Discard && view.drawnTile.IsValid()) {
            state.drawnTile = view.drawnTile;
            if (AsksMinimum(view.rules)) {
                SetDrawThatListsTheSame(state, view, Vector<Tile>{view.drawnTile}, rng);
            }
        } else if (view.phase == Phase::Discard) {
            // The view does not say which tile was drawn; what the legal actions need of it is all that is set. An added kong names it,
            // unless the rules let any held tile be added (`heldTileKongs`): then any kong asks only that something was drawn.
            const bool heldKongs = view.rules.heldTileKongs;
            const HandAction* upgrade = heldKongs ? nullptr : FindAction(view, ActionKind::UpgradeKong);
            const bool wins = FindAction(view, ActionKind::DeclareWin) != nullptr;
            const bool anyDraw = heldKongs && (FindAction(view, ActionKind::UpgradeKong) != nullptr || FindAction(view, ActionKind::ConcealedKong) != nullptr);
            if (AsksMinimum(view.rules) && (upgrade != nullptr || wins || anyDraw)) {
                SetDrawThatListsTheSame(state, view, upgrade != nullptr ? Vector<Tile>{upgrade->tile} : wins ? WinningDraws(view) : view.own.concealed, rng);
            } else if (upgrade != nullptr) {
                state.drawnTile = upgrade->tile;
            } else if (wins) {
                state.drawnTile = PickWinningDraw(view, rng);
            } else if (anyDraw) {
                state.drawnTile = PickOne(view.own.concealed, rng);
            }
        }

        if (!window) {
            std::expected<HandModel, String> model = HandModel::Restore(eastl::move(state));
            if (!model || model->LegalActions(view.seat) != view.legal) {
                return std::nullopt;
            }
            return eastl::move(*model);
        }

        // The window: the seat of the view is in it and decides first; which of the others could claim is fixed by their hands, and
        // `Restore` refuses a wrong guess, so the guesses are tried from "nobody else" up.
        Vector<Seat> others;
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if (seat != view.seat && seat != view.currentSeat) {
                others.push_back(seat);
            }
        }
        const unsigned guesses = 1U << others.size();
        for (unsigned mask = 0; mask < guesses; ++mask) {
            HandState trial = state;
            trial.claimStatus[view.seat] = ClaimStatus::Waiting;
            for (size_t i = 0; i < others.size(); ++i) {
                trial.claimStatus[others[i]] = (mask >> i) & 1U ? ClaimStatus::Waiting : ClaimStatus::NotInWindow;
            }
            std::expected<HandModel, String> model = HandModel::Restore(eastl::move(trial));
            if (model) {
                if (model->LegalActions(view.seat) != view.legal) {
                    return std::nullopt;
                }
                return eastl::move(*model);
            }
        }
        return std::nullopt;
    }

}  // namespace BECore::Mahjong
