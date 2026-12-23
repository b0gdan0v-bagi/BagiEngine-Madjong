#include "ComputerTurn.h"

#include <EASTL/sort.h>
#include <Mahjong/Game/BotRating.h>
#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerWeights.h>
#include <Mahjong/Game/DiscardDanger.h>
#include <Mahjong/Game/OwnDraws.h>
#include <Mahjong/Game/ScoreReading.h>
#include <Mahjong/Game/WaitReach.h>

namespace BECore::Mahjong {

    namespace {

        /// Below every acceptance (an acceptance is a count of tiles), so the first discard examined is always better.
        constexpr int kNoAcceptance = -1;
        /// Above every distance a hand can have, that of an open hand with no route to a yaku included.
        constexpr int kAboveWorstShanten = kNoRouteDistance + 1;
        /// The tiles a concealed kong takes out of the hand: all four copies (an upgraded kong takes the one fourth tile: the drawn one,
        /// or under `heldTileKongs` any held one).
        constexpr int kConcealedKongTiles = kCopiesPerTile;

        /// The unseen copies of `winning`; nullopt when it is empty.
        Optional<int> UnseenCopiesOf(const TableView& view, const Vector<Tile>& winning) {
            if (winning.empty()) {
                return std::nullopt;
            }
            int copies = 0;
            for (const Tile tile : winning) {
                copies += UnseenCopies(view, tile);
            }
            return copies;
        }

        /// `UnseenWinningCopies` of the tiles whose win the rules accept only (`WinningTilesReaching`).
        Optional<int> UnseenReachingCopies(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles, const WaitTerms& terms) {
            return UnseenCopiesOf(view, WinningTilesReaching(view, counts, meldCount, meldTiles, terms));
        }

        /// The danger number (`Danger`) of every kind, all 0 unless `readDanger` and some opponent has declared: one table per decision,
        /// and the one place the knob is looked at, so with no knob or no declared opponent every danger compares equal.
        using DangerRanks = Array<int, kKindCount>;

        DangerRanks DangerRanksOf(const TableView& view, bool readDanger) {
            DangerRanks ranks{};
            if (readDanger && HasDeclaredOpponent(view)) {
                const DangerTable dangers = DiscardDangers(view);
                for (uint8_t id = 0; id < kKindCount; ++id) {
                    ranks[id] = static_cast<int>(dangers[id]);
                }
            }
            return ranks;
        }

        /// A discard to pick from: the tile, how good it is (higher is better), its danger (lower is better) and `KeepValue` (lower is
        /// discarded first).
        struct Candidate {
            Tile tile;
            int score = 0;
            int keep = 0;
            int danger = 0;
        };

        /// Whether `a` is a better discard than `b`: the higher score, then the lower danger, then the lower keep value. The one order
        /// of every chooser below (and so of the explanation built from `RateDiscards`).
        bool IsBetter(const Candidate& a, const Candidate& b) noexcept {
            if (a.score != b.score) {
                return a.score > b.score;
            }
            return a.danger != b.danger ? a.danger < b.danger : a.keep < b.keep;
        }

        /// The best of non-empty `candidates` by `IsBetter`; equal ones go to `rng`.
        Tile PickBest(const Vector<Candidate>& candidates, MahjongRng& rng) {
            size_t best = 0;
            for (size_t i = 1; i < candidates.size(); ++i) {
                best = IsBetter(candidates[i], candidates[best]) ? i : best;
            }
            Vector<Tile> ties;
            for (const Candidate& candidate : candidates) {
                if (!IsBetter(candidates[best], candidate)) {
                    ties.push_back(candidate.tile);
                }
            }
            return PickOne(ties, rng);
        }

        /// The order of the profile's rating that replaces a C++ one; null where the C++ order decides.
        const BotOrder* DataOrderOf(const LevelProfile& profile, BotOrder BotRating::* order) noexcept {
            return profile.rating != nullptr && !(profile.rating->*order).empty() ? &(profile.rating->*order) : nullptr;
        }

        /// The best of `waiting` for a discard that declares or not (`declaring`); nullopt when there is none.
        Optional<HandAction> PickWaitingDiscard(const TableView& view, MahjongRng& rng, bool declaring, const LevelProfile& profile, const Vector<WaitingDiscard>& waiting) {
            if (waiting.empty()) {
                return std::nullopt;
            }
            if (const BotOrder* order = DataOrderOf(profile, &BotRating::wait)) {
                BotCandidates candidates;
                for (const WaitingDiscard& discard : waiting) {
                    candidates.push_back({discard.tile, discard.danger, discard.copies});
                }
                return HandAction::MakeDiscard(PickByOrder(*order, view, candidates, rng), declaring);
            }
            Vector<Candidate> candidates;
            for (const WaitingDiscard& discard : waiting) {
                candidates.push_back({discard.tile, WaitRank(discard), discard.keep, discard.danger});
            }
            return HandAction::MakeDiscard(PickBest(candidates, rng), declaring);
        }

        /// Step 2 and 4: the discard that declares the calling hand (`declaring`), or keeps the declared hand waiting.
        Optional<HandAction> ChooseWaitingDiscard(const TableView& view, MahjongRng& rng, bool declaring, const LevelProfile& profile) {
            const Vector<WaitingDiscard> waiting = WaitingDiscards(view, declaring, profile.readDanger, profile.waitsReachMinimum, PlaysForYaku(view, profile));
            return PickWaitingDiscard(view, rng, declaring, profile, waiting);
        }

        /// Step 2 of a seat that plays for a yaku: the declaration is a yaku, so it is made on any wait that has a tile left to come,
        /// while the seat has a draw of its own ahead.
        Optional<HandAction> ChooseRiichi(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
            if (view.liveCount < kSeatCount) {
                return std::nullopt;
            }
            Vector<WaitingDiscard> waiting = WaitingDiscards(view, true, profile.readDanger, profile.waitsReachMinimum, true);
            eastl::erase_if(waiting, [](const WaitingDiscard& discard) { return discard.copies == 0; });
            return PickWaitingDiscard(view, rng, true, profile, waiting);
        }

        /// Step 2 with `ownDrawsPickWait`: the discard that declares the calling hand and has the best expected value (no rng: ties are
        /// `ValueWaits`' order).
        Optional<HandAction> ChooseValuedDeclaration(const TableView& view, const LevelProfile& profile) {
            const Vector<DiscardValue> waits = ValueWaits(view, OwnDrawsModel{.discardWins = profile.ownDrawsDiscardWins, .waitsReachMinimum = profile.waitsReachMinimum});
            if (waits.empty()) {
                return std::nullopt;
            }
            return HandAction::MakeDiscard(waits.front().tile, true);
        }

        /// Whether a waiting hand is kept waiting instead of rebuilt: it is declared, or it may win as it is.
        bool KeepsItsWait(const TableView& view) noexcept {
            return view.own.callingDeclared || MayWinUndeclared(view.rules);
        }

        /// Step 4: the discard that keeps the wait without declaring. A hand that stays undeclared picks as step 2 would have, so
        /// `ownDrawsPickWait` holds for it too.
        Optional<HandAction> ChooseKeptWait(const TableView& view, MahjongRng& rng, const LevelProfile& profile) {
            if (view.own.callingDeclared || !profile.ownDrawsPickWait) {
                return ChooseWaitingDiscard(view, rng, false, profile);
            }
            const Optional<HandAction> valued = ChooseValuedDeclaration(view, profile);
            return valued.has_value() ? Optional<HandAction>(HandAction::MakeDiscard(valued->tile)) : std::nullopt;
        }

        /// Step 2 with `ownDrawsDeclareDepth`, after the declaration is chosen: the best discard that does not declare, when it is worth
        /// strictly more than the best declaration (`ValueLater` against `ValueWaits`); nullopt declares. No rng.
        /// It decides now or later only: the wait declared now stays step 2's own, so without `ownDrawsPickWait` the comparison values
        /// the best wait while another one may be played. That way each knob is measured alone.
        Optional<HandAction> ChooseLaterDiscard(const TableView& view, const LevelProfile& profile) {
            if (view.own.callingDeclared) {
                return std::nullopt;
            }
            const Vector<DiscardValue> now = ValueWaits(view, OwnDrawsModel{.discardWins = profile.ownDrawsDiscardWins, .waitsReachMinimum = profile.waitsReachMinimum});
            const Vector<DiscardValue> later = ValueLater(view, OwnDrawsModel{.depth = profile.ownDrawsDeclareDepth, .discardWins = profile.ownDrawsDiscardWins});
            if (now.empty() || later.empty() || now.front().expected >= later.front().expected) {
                return std::nullopt;
            }
            return HandAction::MakeDiscard(later.front().tile);
        }

        /// Step 3: the first listed kong that the active `plan` allows and that does not hurt the hand.
        Optional<HandAction> ChooseKong(const TableView& view, int plan, const HandAim& aim) {
            const TileCounts counts = CountTiles(view.own.concealed);
            Optional<DiscardRating> current;
            for (const HandAction& action : view.legal) {
                if ((action.kind != ActionKind::ConcealedKong && action.kind != ActionKind::UpgradeKong) || !PlanAllowsKong(view, plan, action.tile)) {
                    continue;
                }
                if (!current.has_value()) {
                    current = RatingBesideKong(view, counts, aim);
                }
                if (KongIsNoWorse(view, counts, action, *current, aim)) {
                    return action;
                }
            }
            return std::nullopt;
        }

        /// Whether the seat's hand, with the kong of `action` laid, waits on a tile still to come whose win the rules accept.
        bool WaitsAfterKong(const TableView& view, const HandAction& action) {
            PlayerHand hand = view.own;
            if (action.kind == ActionKind::ConcealedKong) {
                eastl::erase_if(hand.concealed, [&action](Tile tile) { return SameKind(tile, action.tile); });
                hand.melds.push_back({.kind = MeldKind::Kong, .concealed = true, .first = action.tile.Plain()});
            } else {
                hand.RemoveConcealed(action.tile);
                for (Meld& meld : hand.melds) {
                    if (meld.kind == MeldKind::Pung && SameKind(meld.first, action.tile)) {
                        meld.kind = MeldKind::Kong;
                    }
                }
            }
            const Vector<Tile> waits = WinningTilesReaching(view, hand, {.yaku = true});
            return eastl::any_of(waits.begin(), waits.end(), [&view](Tile tile) { return UnseenCopies(view, tile) > 0; });
        }

        /// Whether a seat that plays for a yaku loses its wait by the kong of `action`: it can discard into a wait that has a tile to
        /// come and whose win the rules accept, and has none with the kong laid. Asked of the rules, since the aim does not know every yaku.
        bool KongBreaksWait(const TableView& view, const HandAction& action) {
            if (WaitsAfterKong(view, action)) {
                return false;
            }
            const Vector<WaitingDiscard> waiting = WaitingDiscards(view, false, false, true, true);
            return eastl::any_of(waiting.begin(), waiting.end(), [](const WaitingDiscard& discard) { return discard.copies > 0; });
        }

        /// The turn of a locked hand with no win listed: a kong that is no worse than discarding the drawn tile, else that discard,
        /// the one listed. Nothing is chosen from the tile counts (a sampled hand of a declared opponent need not wait), and nothing
        /// is drawn from the rng.
        TurnDecision DecideLockedTurn(const TableView& view, const HandAim& aim) {
            const HandAction* discard = FindAction(view, ActionKind::Discard);
            ASSERT(discard != nullptr, "DecideLockedTurn: a locked seat always has its drawn tile to discard");
            const TileCounts counts = CountTiles(view.own.concealed);
            const DiscardRating current = RatingBesideKong(view, counts, aim);
            for (const HandAction& action : view.legal) {
                if (action.kind == ActionKind::ConcealedKong && KongIsNoWorse(view, counts, action, current, aim)) {
                    return {action, TurnStep::Kong};
                }
            }
            return {*discard, TurnStep::KeepWaiting};
        }

        /// The rating of the discard of kind `id`, whose shanten after it is `shanten`: the one place that rates a discard
        /// (`FindBestDiscards` and `RateDiscards` both call it). `counts` is left as it was.
        DiscardOption RateDiscard(TileCounts& counts, int meldCount, const TableView& view, const ValueTiles& values, uint8_t id, int shanten, int danger, const HandAim& aim) {
            --counts[id];
            const int acceptance = AcceptanceOf(view, counts, meldCount, aim);
            ++counts[id];
            const Tile tile = HeldFace(view, Tile{id});
            return {tile, shanten, acceptance, KeepValue(view, tile, values, aim.PlaysForYaku()), danger};
        }

        /// The kinds whose discard leaves the lowest shanten, and that shanten.
        struct LowestShanten {
            int shanten = 0;
            Vector<uint8_t> kinds;
        };

        LowestShanten FindLowestShanten(const TileCounts& counts, int meldCount, const BarredTiles& barred, const HandAim& aim) {
            LowestShanten lowest;
            lowest.shanten = kAboveWorstShanten;
            const ShantenHand hand(counts, meldCount);
            TileCounts rest = counts;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (counts[id] == 0 || IsBarred(barred, Tile{id})) {
                    continue;
                }
                const int shanten = aim.DistanceWithout(hand, rest, meldCount, id);
                if (shanten < lowest.shanten) {
                    lowest.shanten = shanten;
                    lowest.kinds.clear();
                }
                if (shanten == lowest.shanten) {
                    lowest.kinds.push_back(id);
                }
            }
            return lowest;
        }

        /// Whether discard `a` is better than `b`: the lower shanten after it, then `IsBetter` (the higher acceptance, the lower danger,
        /// the lower keep).
        bool IsBetterDiscard(const DiscardOption& a, const DiscardOption& b) noexcept {
            if (a.shanten != b.shanten) {
                return a.shanten < b.shanten;
            }
            return IsBetter({a.tile, a.acceptance, a.keep, a.danger}, {b.tile, b.acceptance, b.keep, b.danger});
        }

        /// The discards of the lowest shanten and the highest acceptance, each with its `KeepValue`; `acceptance` is theirs.
        struct BestDiscards {
            int shanten = 0;
            int acceptance = 0;
            Vector<Candidate> candidates;
        };

        BestDiscards FindBestDiscards(const TileCounts& counts, int meldCount, const TableView& view, const ValueTiles& values, bool readDanger, const HandAim& aim) {
            const LowestShanten lowest = FindLowestShanten(counts, meldCount, view.barredDiscards, aim);
            const DangerRanks dangers = DangerRanksOf(view, readDanger);
            BestDiscards best;
            best.shanten = lowest.shanten;
            best.acceptance = kNoAcceptance;
            TileCounts rest = counts;
            for (const uint8_t id : lowest.kinds) {
                const DiscardOption option = RateDiscard(rest, meldCount, view, values, id, lowest.shanten, dangers[id], aim);
                if (option.acceptance > best.acceptance) {
                    best.acceptance = option.acceptance;
                    best.candidates.clear();
                }
                if (option.acceptance == best.acceptance) {
                    best.candidates.push_back({option.tile, option.acceptance, option.keep, option.danger});
                }
            }
            return best;
        }

        /// The discard of an inattentive seat: of the discards that leave the lowest shanten the lowest `KeepValue`, then `rng`; the
        /// acceptance is not looked at.
        Tile DiscardWithoutAcceptance(const TileCounts& counts, const TableView& view, MahjongRng& rng, const HandAim& aim) {
            const ValueTiles values = ValueTilesOf(view);
            Vector<Candidate> candidates;
            for (const uint8_t id : FindLowestShanten(counts, MeldCountOf(view), view.barredDiscards, aim).kinds) {
                const Tile tile = HeldFace(view, Tile{id});
                candidates.push_back({tile, 0, KeepValue(view, tile, values, aim.PlaysForYaku())});
            }
            return candidates.empty() ? Tile{} : PickBest(candidates, rng);
        }

        /// Step 5 by a data order: every kind held, in the order of the tile ids, which is the order the C++ ties reach the rng in.
        Tile ChooseDiscardByOrder(const BotOrder& order, const TableView& view, const TileCounts& counts, MahjongRng& rng, bool readDanger) {
            const DangerRanks dangers = DangerRanksOf(view, readDanger);
            BotCandidates candidates;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (counts[id] != 0 && !IsBarred(view.barredDiscards, Tile{id})) {
                    candidates.push_back({HeldFace(view, Tile{id}), dangers[id], std::nullopt});
                }
            }
            return PickByOrder(order, view, candidates, rng);
        }

        /// Step 5: the discard of the best rating that is not a declaration.
        HandAction ChooseDiscard(const TableView& view, MahjongRng& rng, const LevelProfile& profile, const HandAim& aim) {
            const TileCounts counts = CountTiles(view.own.concealed);
            if (Roll(rng, profile.skipAcceptancePercent)) {
                return HandAction::MakeDiscard(DiscardWithoutAcceptance(counts, view, rng, aim));
            }
            if (profile.ownDrawsDepth > 0) {
                const Vector<DiscardValue> values = ValueDiscards(view, OwnDrawsModel{.depth = profile.ownDrawsDepth, .discardWins = profile.ownDrawsDiscardWins});
                if (!values.empty()) {
                    return HandAction::MakeDiscard(values.front().tile);
                }
            }
            if (profile.weighted) {
                return HandAction::MakeDiscard(ChooseWeightedDiscard(view, rng, profile));
            }
            if (const BotOrder* order = DataOrderOf(profile, &BotRating::discard)) {
                return HandAction::MakeDiscard(ChooseDiscardByOrder(*order, view, counts, rng, profile.readDanger));
            }
            const DiscardRating best = BestDiscard(counts, MeldCountOf(view), view, rng, profile.readDanger, aim);
            return HandAction::MakeDiscard(best.tile);
        }

        /// Whether discard `a` comes before `b` for a seat that gives the hand up, the tile id left out.
        bool IsSaferDiscard(const DiscardOption& a, const DiscardOption& b) noexcept {
            return a.danger != b.danger ? a.danger < b.danger : IsBetterDiscard(a, b);
        }

        /// The discard of a seat that gives the hand up.
        Tile ChooseFoldDiscard(const TableView& view, MahjongRng& rng, const HandAim& aim) {
            const Vector<DiscardOption> options = RateFoldDiscards(view, aim);
            Vector<Tile> ties;
            for (const DiscardOption& option : options) {
                if (IsSaferDiscard(options.front(), option)) {
                    break;
                }
                ties.push_back(option.tile);
            }
            return PickOne(ties, rng);
        }

        /// Whether `tile` is a listed discard that leaves the hand waiting, undeclared.
        bool LeavesWaiting(const TableView& view, Tile tile, const LevelProfile& profile) {
            const Vector<WaitingDiscard> waiting = WaitingDiscards(view, false, false, profile.waitsReachMinimum, PlaysForYaku(view, profile));
            return eastl::any_of(waiting.begin(), waiting.end(), [tile](const WaitingDiscard& discard) { return SameKind(discard.tile, tile); });
        }

        /// The step a searched choice stands for: the rule whose kind of action it is (the advice never searches, so this only has to
        /// be defined).
        TurnStep StepOfSearched(const TableView& view, const HandAction& action, const LevelProfile& profile) {
            if (action.kind == ActionKind::ConcealedKong || action.kind == ActionKind::UpgradeKong) {
                return TurnStep::Kong;
            }
            if (action.kind != ActionKind::Discard) {
                return TurnStep::Discard;
            }
            if (action.declareCalling) {
                return TurnStep::Declare;
            }
            const bool keeps = view.own.callingDeclared || (KeepsItsWait(view) && LeavesWaiting(view, action.tile, profile));
            return keeps ? TurnStep::KeepWaiting : TurnStep::Discard;
        }

    }  // namespace

    LevelProfile ProfileUnderRules(const TableView& view, const LevelProfile& profile) noexcept {
        LevelProfile read = profile;
        if (PlaysForYaku(view, profile)) {
            read.handPlan = kHandPlanSpeed;
            read.planSearchWorlds = 0;
            read.weighted = false;
            read.ownDrawsDepth = 0;
            read.ownDrawsPickWait = false;
            read.ownDrawsClaimDepth = 0;
            read.ownDrawsDeclareDepth = 0;
            read.waitingKongByPoints = false;
            read.rating = nullptr;
        }
        return read;
    }

    bool GivesUpTheHand(const TableView& view, const LevelProfile& profile, const HandAim& aim, int distance) noexcept {
        return aim.PlaysForYaku() && profile.foldShanten > 0 && distance >= profile.foldShanten && !view.own.callingDeclared && HasDeclaredOpponent(view);
    }

    Vector<DiscardOption> RateFoldDiscards(const TableView& view, const HandAim& aim) {
        Vector<DiscardOption> options = RateDiscards(CountTiles(view.own.concealed), MeldCountOf(view), view, false, aim);
        const DangerTable dangers = DiscardDangers(view);
        for (DiscardOption& option : options) {
            option.danger = static_cast<int>(dangers[option.tile.Id()]);
        }
        eastl::sort(options.begin(), options.end(), [](const DiscardOption& a, const DiscardOption& b) { return IsSaferDiscard(a, b) || (!IsSaferDiscard(b, a) && a.tile.Id() < b.tile.Id()); });
        return options;
    }

    int UnseenCopies(const TableView& view, Tile tile) noexcept {
        if (!tile.IsPlayable()) {
            return 0;
        }
        const int unseen = kCopiesPerTile - view.visible[tile.Id()];
        return unseen > 0 ? unseen : 0;
    }

    int MeldCountOf(const TableView& view) noexcept {
        return static_cast<int>(view.own.melds.size());
    }

    const HandAction* FindAction(const TableView& view, ActionKind kind) noexcept {
        for (const HandAction& action : view.legal) {
            if (action.kind == kind) {
                return &action;
            }
        }
        return nullptr;
    }

    const HandAction* FindMahjong(const TableView& view) noexcept {
        for (const HandAction& action : view.legal) {
            if (action.kind == ActionKind::Claim && action.claim == ClaimKind::Mahjong) {
                return &action;
            }
        }
        return nullptr;
    }

    Tile HeldFace(const TableView& view, Tile kind) noexcept {
        const Tile plain = kind.Plain();
        if (!view.rules.redFives || plain.Rank() != Tile::kRedRank || view.own.CountConcealed(plain) > 0) {
            return plain;
        }
        const Tile red = Tile::RedFive(plain.Suit());
        return view.own.CountConcealed(red) > 0 ? red : plain;
    }

    bool WastesRedFive(const TableView& view, const HandAction& action) noexcept {
        if (!view.rules.redFives) {
            return false;
        }
        HandAction better = action;
        if (action.kind == ActionKind::Discard && action.tile.IsRed()) {
            better.tile = action.tile.Plain();
        } else if (action.kind == ActionKind::Claim && action.claim != ClaimKind::Mahjong && !action.takesRed) {
            better.takesRed = true;
        } else {
            return false;
        }
        return eastl::find(view.legal.begin(), view.legal.end(), better) != view.legal.end();
    }

    ValueTiles ValueTilesOf(const TableView& view) noexcept {
        return ValueTilesOf(view.rules, view.seatWind, view.roundWind);
    }

    int KeepValue(Tile tile, const ValueTiles& values) noexcept {
        if (values.Contains(tile)) {
            return kKeepValueTile;
        }
        if (tile.IsSimple()) {
            return kKeepSimple;
        }
        return tile.IsTerminal() ? kKeepTerminal : kKeepWorthless;
    }

    int KeepValue(const TableView& view, Tile tile, const ValueTiles& values, bool playsForYaku) noexcept {
        if (playsForYaku) {
            const auto pointsAt = [tile](Tile indicator) { return SameKind(DoraOf(indicator), tile); };
            if (tile.IsRed() || eastl::any_of(view.doraIndicators.begin(), view.doraIndicators.end(), pointsAt)) {
                return kKeepValueTile;
            }
        }
        return KeepValue(tile, values);
    }

    int AcceptanceOf(const TableView& view, const TileCounts& counts, int meldCount, const HandAim& aim) {
        int copies = 0;
        for (const Tile tile : aim.Improving(counts, meldCount)) {
            copies += UnseenCopies(view, tile);
        }
        return copies;
    }

    Optional<int> UnseenWinningCopies(const TableView& view, const TileCounts& counts, int meldCount, const TileCounts& meldTiles) {
        return UnseenCopiesOf(view, WinningTiles(counts, meldCount, meldTiles, view.rules.sevenPairsAnySuits));
    }

    Vector<WaitingDiscard> WaitingDiscards(const TableView& view, bool declaring, bool readDanger, bool waitsReachMinimum, bool playsForYaku) {
        const DangerRanks dangers = DangerRanksOf(view, readDanger);
        TileCounts counts = CountTiles(view.own.concealed);
        const TileCounts meldTiles = CountMeldTiles(view.own.melds);
        Vector<WaitingDiscard> discards;
        // Asked at the first waiting discard: most turns list none.
        Optional<ValueTiles> values;
        for (const HandAction& action : view.legal) {
            if (action.kind != ActionKind::Discard || action.declareCalling != declaring || WastesRedFive(view, action)) {
                continue;
            }
            const WaitTerms terms{.yaku = playsForYaku, .declaring = declaring, .discarded = action.tile};
            --counts[action.tile.Id()];
            const Optional<int> copies = waitsReachMinimum ? UnseenReachingCopies(view, counts, MeldCountOf(view), meldTiles, terms) : UnseenWinningCopies(view, counts, MeldCountOf(view), meldTiles);
            const bool furiten = copies.has_value() && IsWaitInFuriten(view, counts, MeldCountOf(view), meldTiles, terms);
            ++counts[action.tile.Id()];
            if (copies.has_value()) {
                if (!values.has_value()) {
                    values = ValueTilesOf(view);
                }
                discards.push_back({action.tile, *copies, KeepValue(view, action.tile, *values, playsForYaku), dangers[action.tile.Id()], furiten});
            }
        }
        return discards;
    }

    Vector<DiscardOption> RateDiscards(const TileCounts& counts, int meldCount, const TableView& view, bool readDanger, const HandAim& aim) {
        return RateDiscards(counts, meldCount, view, ValueTilesOf(view), readDanger, aim);
    }

    Vector<DiscardOption> RateDiscards(const TileCounts& counts, int meldCount, const TableView& view, const ValueTiles& values, bool readDanger, const HandAim& aim) {
        const DangerRanks dangers = DangerRanksOf(view, readDanger);
        Vector<DiscardOption> options;
        const ShantenHand hand(counts, meldCount);
        TileCounts rest = counts;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (counts[id] != 0 && !IsBarred(view.barredDiscards, Tile{id})) {
                const int distance = aim.DistanceWithout(hand, rest, meldCount, id);
                options.push_back(RateDiscard(rest, meldCount, view, values, id, distance, dangers[id], aim));
            }
        }
        // The chooser's order, then the lowest tile id: the first entry is what `BestDiscardRating` reports.
        eastl::sort(options.begin(), options.end(), [](const DiscardOption& a, const DiscardOption& b) { return IsBetterDiscard(a, b) || (!IsBetterDiscard(b, a) && a.tile.Id() < b.tile.Id()); });
        return options;
    }

    DiscardRating RateKong(const TableView& view, const TileCounts& counts, const HandAction& action, const HandAim& aim) {
        TileCounts rest = counts;
        int melds = MeldCountOf(view);
        if (action.kind == ActionKind::ConcealedKong) {
            rest[action.tile.Id()] = static_cast<uint8_t>(rest[action.tile.Id()] - kConcealedKongTiles);
            ++melds;
        } else {
            --rest[action.tile.Id()];
        }
        // An upgrade adds to a pung the hand has laid already.
        const HandAim laid = action.kind == ActionKind::ConcealedKong ? aim.With({.kind = MeldKind::Kong, .concealed = true, .first = action.tile.Plain()}) : aim;
        return {Tile{}, laid.Distance(rest, melds), AcceptanceOf(view, rest, melds, laid)};
    }

    DiscardRating RatingBesideKong(const TableView& view, const TileCounts& counts, const HandAim& aim) {
        const HandAction* drawn = IsHandLocked(view) ? FindAction(view, ActionKind::Discard) : nullptr;
        if (drawn == nullptr) {
            return BestDiscardRating(counts, MeldCountOf(view), view, false, aim);
        }
        TileCounts held = counts;
        --held[drawn->tile.Id()];
        return {drawn->tile, aim.Distance(held, MeldCountOf(view)), AcceptanceOf(view, held, MeldCountOf(view), aim)};
    }

    bool KongIsNoWorse(const TableView& view, const TileCounts& counts, const HandAction& action, const DiscardRating& current, const HandAim& aim) {
        if (aim.PlaysForYaku() && KongBreaksWait(view, action)) {
            return false;
        }
        const DiscardRating after = RateKong(view, counts, action, aim);
        if (after.shanten != current.shanten) {
            return after.shanten < current.shanten;
        }
        return after.shanten != 0 || after.acceptance >= current.acceptance;
    }

    DiscardRating BestDiscard(const TileCounts& counts, int meldCount, const TableView& view, MahjongRng& rng, bool readDanger, const HandAim& aim) {
        const BestDiscards best = FindBestDiscards(counts, meldCount, view, ValueTilesOf(view), readDanger, aim);
        if (best.candidates.empty()) {
            return {};
        }
        // The score of a candidate is its acceptance, equal for all of them: the danger decides, then the keep value, then the rng.
        return {PickBest(best.candidates, rng), best.shanten, best.acceptance};
    }

    DiscardRating BestDiscardRating(const TileCounts& counts, int meldCount, const TableView& view, bool readDanger, const HandAim& aim) {
        return BestDiscardRating(counts, meldCount, view, ValueTilesOf(view), readDanger, aim);
    }

    DiscardRating BestDiscardRating(const TileCounts& counts, int meldCount, const TableView& view, const ValueTiles& values, bool readDanger, const HandAim& aim) {
        const BestDiscards best = FindBestDiscards(counts, meldCount, view, values, readDanger, aim);
        const Candidate* first = nullptr;
        for (const Candidate& candidate : best.candidates) {
            // All have the best acceptance, so `IsBetter` compares danger, then keep; the first of an equal pair stays (the lowest id).
            if (first == nullptr || IsBetter(candidate, *first)) {
                first = &candidate;
            }
        }
        return {first != nullptr ? first->tile : Tile{}, best.shanten, best.acceptance};
    }

    TurnDecision DecideTurn(const TableView& view, MahjongRng& rng, const LevelProfile& given, SearchHandoff* handoff) {
        if (const HandAction* win = FindAction(view, ActionKind::DeclareWin)) {
            return {*win, TurnStep::DeclareWin};
        }
        const LevelProfile profile = ProfileUnderRules(view, given);
        const HandAim aim(view, profile);
        if (aim.PlaysForYaku()) {
            if (const HandAction* abort = FindAction(view, ActionKind::AbortDraw); abort != nullptr && CountOrphanKinds(CountTiles(view.own.concealed)) <= kMaxAbortedOrphanKinds) {
                return {*abort, TurnStep::Abort};
            }
        }
        if (IsHandLocked(view)) {
            return DecideLockedTurn(view, aim);
        }
        // A wait on a yaku the routes do not aim at keeps the distance up, so it is looked for before the hand is given up.
        if (aim.PlaysForYaku() && GivesUpTheHand(view, profile, aim, aim.Distance(CountTiles(view.own.concealed), MeldCountOf(view))) &&
            WaitingDiscards(view, false, false, profile.waitsReachMinimum, true).empty()) {
            return {HandAction::MakeDiscard(ChooseFoldDiscard(view, rng, aim)), TurnStep::Fold};
        }
        const int plan = ActiveHandPlan(view, profile);
        if (profile.searchWorlds > 0 && plan == kHandPlanSpeed) {
            if (handoff != nullptr) {
                if ((handoff->run = BeginTurnSearch(view, rng, profile))) {
                    return {HandAction::MakePass(), TurnStep::Discard};
                }
            } else if (const Optional<HandAction> searched = SearchTurnAction(view, rng, profile)) {
                return {*searched, StepOfSearched(view, *searched, profile)};
            }
        }
        if (aim.PlaysForYaku() || DeclarationPays(view.rules, view.seatWind, view.roundWind, view.own.discardCount)) {
            const Optional<HandAction> declaration = aim.PlaysForYaku()         ? ChooseRiichi(view, rng, profile)
                                                     : profile.ownDrawsPickWait ? ChooseValuedDeclaration(view, profile)
                                                                                : ChooseWaitingDiscard(view, rng, true, profile);
            if (declaration.has_value() && !Roll(rng, profile.skipDeclarationPercent)) {
                if (profile.ownDrawsDeclareDepth > 0) {
                    if (const Optional<HandAction> later = ChooseLaterDiscard(view, profile)) {
                        return {*later, TurnStep::Discard};
                    }
                }
                return {*declaration, TurnStep::Declare};
            }
        }
        if (const Optional<HandAction> kong = ChooseKong(view, plan, aim)) {
            return {*kong, TurnStep::Kong};
        }
        if (KeepsItsWait(view)) {
            if (const Optional<HandAction> keeping = ChooseKeptWait(view, rng, profile)) {
                return {*keeping, TurnStep::KeepWaiting};
            }
        }
        if (plan != kHandPlanSpeed) {
            return {HandAction::MakeDiscard(ChoosePlanDiscard(view, rng, profile, plan)), TurnStep::Discard};
        }
        return {ChooseDiscard(view, rng, profile, aim), TurnStep::Discard};
    }

    HandAction ChooseTurnAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile, SearchHandoff* handoff) {
        return DecideTurn(view, rng, profile, handoff).action;
    }

}  // namespace BECore::Mahjong
