#include "ComputerPlans.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/RuleQuestions.h>

namespace BECore::Mahjong {

    namespace {

        constexpr Array<TileSuit, kSuitCount> kPlanSuits = {TileSuit::Dots, TileSuit::Bamboo, TileSuit::Characters};

        /// Whether the one-suit plan with the target `target` keeps `tile`: an honour or a tile of that suit.
        bool IsOnSuit(Tile tile, TileSuit target) noexcept {
            return !tile.IsSuit() || tile.Suit() == target;
        }

        /// `counts` with the kinds off the one-suit plan out.
        TileCounts OnSuitCounts(const TileCounts& counts, TileSuit target) noexcept {
            TileCounts kept = counts;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                if (!IsOnSuit(Tile{id}, target)) {
                    kept[id] = 0;
                }
            }
            return kept;
        }

        /// The suit of the first suit meld, `TileSuit::None` with no suit meld.
        TileSuit MeldSuit(const Vector<Meld>& melds) noexcept {
            for (const Meld& meld : melds) {
                if (meld.first.IsSuit()) {
                    return meld.first.Suit();
                }
            }
            return TileSuit::None;
        }

        bool HoldsTwoSuits(const Vector<Meld>& melds) noexcept {
            const TileSuit suit = MeldSuit(melds);
            return eastl::any_of(melds.begin(), melds.end(), [suit](const Meld& meld) { return meld.first.IsSuit() && meld.first.Suit() != suit; });
        }

        bool IsReachable(const Vector<Meld>& melds, int plan) noexcept {
            switch (plan) {
                case kHandPlanOneSuit:
                    return !HoldsTwoSuits(melds);
                case kHandPlanPungs:
                    return eastl::none_of(melds.begin(), melds.end(), [](const Meld& meld) { return meld.kind == MeldKind::Chow; });
                case kHandPlanConcealed:
                    return eastl::all_of(melds.begin(), melds.end(), [](const Meld& meld) { return meld.concealed; });
                default:
                    return false;
            }
        }

        /// What a plan aims at: the plan and, for the one-suit plan, its suit (`None` otherwise). One for all the hands that one
        /// decision compares.
        struct PlanAim {
            int plan = kHandPlanSpeed;
            TileSuit suit = TileSuit::None;
        };

        PlanAim AimOf(const TableView& view, int plan) {
            return {plan, plan == kHandPlanOneSuit ? PlanTargetSuit(view) : TileSuit::None};
        }

        /// The plan shanten of a hand: the pungs plan's own count, or the shanten of the tiles the one-suit plan keeps.
        int PlanShanten(const TileCounts& counts, int meldCount, const PlanAim& aim) {
            return aim.plan == kHandPlanPungs ? PungShanten(counts, meldCount) : Shanten(OnSuitCounts(counts, aim.suit), meldCount);
        }

        int PungAcceptance(const TableView& view, const TileCounts& counts, int meldCount) {
            const int current = PungShanten(counts, meldCount);
            TileCounts more = counts;
            int copies = 0;
            for (uint8_t id = 0; id < kKindCount; ++id) {
                // A first copy makes neither a pair nor a set.
                if (counts[id] == 0) {
                    continue;
                }
                ++more[id];
                if (PungShanten(more, meldCount) < current) {
                    copies += UnseenCopies(view, Tile{id});
                }
                --more[id];
            }
            return copies;
        }

        /// How near a hand of `3n + 1` tiles is to what the plan wants.
        struct PlanRating {
            int shanten = 0;
            int acceptance = 0;
        };

        PlanRating RatePlanHand(const TableView& view, const TileCounts& counts, int meldCount, const PlanAim& aim) {
            const int shanten = PlanShanten(counts, meldCount, aim);
            if (aim.plan == kHandPlanPungs) {
                return {shanten, PungAcceptance(view, counts, meldCount)};
            }
            return {shanten, AcceptanceOf(view, OnSuitCounts(counts, aim.suit), meldCount)};
        }

        /// One discard as a plan ranks it: whether the tile is off the plan, the plan's rating of the hand left and Normal's.
        struct PlanDiscard {
            Tile tile;
            bool offPlan = false;
            PlanRating plan;
            DiscardOption whole;
        };

        bool IsBetterPlanDiscard(const PlanDiscard& a, const PlanDiscard& b) noexcept {
            if (a.offPlan != b.offPlan) {
                return a.offPlan;
            }
            if (a.plan.shanten != b.plan.shanten) {
                return a.plan.shanten < b.plan.shanten;
            }
            if (a.plan.acceptance != b.plan.acceptance) {
                return a.plan.acceptance > b.plan.acceptance;
            }
            if (a.whole.shanten != b.whole.shanten) {
                return a.whole.shanten < b.whole.shanten;
            }
            if (a.whole.acceptance != b.whole.acceptance) {
                return a.whole.acceptance > b.whole.acceptance;
            }
            return a.whole.keep < b.whole.keep;
        }

        /// The discards of a hand of `3n + 2` tiles that no other beats, in the order of the tile ids (`RateDiscards` lists discards
        /// that are equal in its numbers in that order).
        Vector<PlanDiscard> BestPlanDiscards(const TableView& view, const TileCounts& counts, int meldCount, const PlanAim& aim, const ValueTiles& values) {
            Vector<PlanDiscard> best;
            TileCounts rest = counts;
            for (const DiscardOption& option : RateDiscards(counts, meldCount, view, values)) {
                const uint8_t id = option.tile.Id();
                --rest[id];
                const bool offPlan = aim.plan == kHandPlanOneSuit && !IsOnSuit(option.tile, aim.suit);
                const PlanDiscard candidate{option.tile, offPlan, RatePlanHand(view, rest, meldCount, aim), option};
                ++rest[id];
                if (!best.empty() && IsBetterPlanDiscard(best.front(), candidate)) {
                    continue;
                }
                if (!best.empty() && IsBetterPlanDiscard(candidate, best.front())) {
                    best.clear();
                }
                best.push_back(candidate);
            }
            return best;
        }

        struct PlanClaim {
            HandAction action;
            PlanRating after;
            int rank = 0;
        };

        bool IsBetterPlanClaim(const PlanClaim& a, const PlanClaim& b) noexcept {
            if (a.after.shanten != b.after.shanten) {
                return a.after.shanten < b.after.shanten;
            }
            if (a.after.acceptance != b.after.acceptance) {
                return a.after.acceptance > b.after.acceptance;
            }
            return a.rank > b.rank;
        }

        PlanRating RatePlanClaim(const TableView& view, const HandAction& claim, const PlanAim& aim, const ValueTiles& values) {
            const TileCounts counts = ConcealedAfterClaim(view, claim);
            const int melds = MeldCountOf(view) + 1;
            if (claim.claim == ClaimKind::Kong) {
                return RatePlanHand(view, counts, melds, aim);
            }
            // The discard is chosen with what the claim bars; the view is copied only where something is.
            Optional<TableView> barring;
            if (view.rules.noKuikae) {
                barring = ViewAfterClaim(view, claim);
            }
            const Vector<PlanDiscard> best = BestPlanDiscards(barring.has_value() ? *barring : view, counts, melds, aim, values);
            return best.empty() ? RatePlanHand(view, counts, melds, aim) : best.front().plan;
        }

    }  // namespace

    int ActiveHandPlan(const TableView& view, const LevelProfile& profile) noexcept {
        if (profile.handPlan == kHandPlanSpeed || view.own.discardCount < profile.planFromDiscard) {
            return kHandPlanSpeed;
        }
        if (!IsReachable(view.own.melds, profile.handPlan) || (profile.planByHand && !HandSuitsThePlan(view))) {
            return kHandPlanSpeed;
        }
        if (profile.planLeaveFrom > 0 && view.own.discardCount >= profile.planLeaveFrom && PlanShantenOfView(view) > profile.planLeaveAbove) {
            return kHandPlanSpeed;
        }
        return profile.handPlan;
    }

    SuitHonourCount CountSuitsAndHonours(const Vector<Tile>& concealed, const Vector<Meld>& melds) noexcept {
        const TileCounts counts = CountTiles(concealed);
        const TileCounts melded = CountMeldTiles(melds);
        Array<int, kSuitCount> suits{};
        SuitHonourCount result;
        for (uint8_t id = 0; id < kKindCount; ++id) {
            const Tile tile{id};
            const int held = counts[id] + melded[id];
            if (tile.IsSuit()) {
                suits[static_cast<size_t>(tile.Suit()) - 1] += held;
            } else {
                result.honours += held;
            }
        }
        result.longestSuit = *eastl::max_element(suits.begin(), suits.end());
        return result;
    }

    bool HandSuitsThePlan(const TableView& view) noexcept {
        return CountSuitsThePlan(CountSuitsAndHonours(view.own.concealed, view.own.melds));
    }

    bool DealtHandSuitsThePlan(const TableView& view) noexcept {
        const SuitHonourCount count = CountSuitsAndHonours(view.own.concealed, view.own.melds);
        if (count.honours >= kDealtPlanHonours || count.longestSuit >= kDealtPlanLongestSuit || count.longestSuit + count.honours >= kDealtPlanSuitAndHonours) {
            return true;
        }
        const ValueTiles values = ValueTilesOf(view);
        const TileCounts counts = CountTiles(view.own.concealed);
        for (uint8_t id = 0; id < kKindCount; ++id) {
            if (counts[id] >= 2 && values.Contains(Tile{id})) {
                return true;
            }
        }
        return false;
    }

    bool HandPlanMemory::Observe(const TableView& view) noexcept {
        if (_state == State::Unread) {
            if (view.own.discardCount == 0 && view.own.melds.empty()) {
                _state = DealtHandSuitsThePlan(view) ? State::RememberedYes : State::RememberedNo;
            } else {
                _state = State::Late;
            }
        }
        return _state == State::RememberedYes;
    }

    TileSuit PlanTargetSuit(const TableView& view) noexcept {
        const TileSuit melded = MeldSuit(view.own.melds);
        if (melded != TileSuit::None) {
            return melded;
        }
        const TileCounts counts = CountTiles(view.own.concealed);
        TileSuit best = TileSuit::None;
        int bestTiles = 0;
        int bestShanten = 0;
        for (const TileSuit suit : kPlanSuits) {
            const int tiles = static_cast<int>(eastl::count_if(view.own.concealed.begin(), view.own.concealed.end(), [suit](Tile tile) { return tile.Suit() == suit; }));
            const int shanten = Shanten(OnSuitCounts(counts, suit), MeldCountOf(view));
            if (best == TileSuit::None || tiles > bestTiles || (tiles == bestTiles && shanten < bestShanten)) {
                best = suit;
                bestTiles = tiles;
                bestShanten = shanten;
            }
        }
        return best;
    }

    int PlanShantenOfView(const TableView& view) noexcept {
        return PlanShanten(CountTiles(view.own.concealed), MeldCountOf(view), AimOf(view, kHandPlanOneSuit));
    }

    int PlanLagOfView(const TableView& view) noexcept {
        return PlanShantenOfView(view) - Shanten(CountTiles(view.own.concealed), MeldCountOf(view));
    }

    bool PlanDecision::Observe(const TableView& view, const LevelProfile& profile) noexcept {
        if (!_asked) {
            _asked = true;
            if (view.own.discardCount > 0 || !view.own.melds.empty()) {
                _state = State::Late;
            }
        }
        if (_state == State::Unread && ActiveHandPlan(view, profile) != kHandPlanSpeed) {
            const bool tooFar = profile.planDecideGap > 0 && PlanLagOfView(view) >= profile.planDecideGap;
            const bool tooLate = profile.planDecideFrom > 0 && view.own.discardCount >= profile.planDecideFrom;
            _state = tooFar || tooLate ? State::Refused : State::Plays;
        }
        return _state == State::Refused;
    }

    const OneSuitPayoffs& PlanWorthGate::PayoffsOf(const RuleSet& rules) {
        if (!_rules.has_value() || !(*_rules == rules)) {
            _rules = rules;
            _payoffs = OneSuitPayoffsOf(rules);
        }
        return _payoffs;
    }

    int PungShanten(const TileCounts& counts, int meldCount) noexcept {
        const int needed = kSetsInHand - eastl::clamp(meldCount, 0, kSetsInHand);
        int triplets = 0;
        int pairs = 0;
        for (const uint8_t count : counts) {
            triplets += count >= kTilesPerSet ? 1 : 0;
            pairs += count == kTilesInPair ? 1 : 0;
        }
        const int sets = eastl::min(triplets, needed);
        const int spare = triplets - sets + pairs;
        const int partials = eastl::min(spare, needed - sets);
        const int pair = spare > partials ? 1 : 0;
        return 2 * needed - 2 * sets - partials - pair;
    }

    bool PlanAllowsKong(const TableView& view, int plan, Tile tile) {
        return plan != kHandPlanOneSuit || IsOnSuit(tile, PlanTargetSuit(view));
    }

    bool PlanAllowsClaim(const TableView& view, int plan) {
        if (plan == kHandPlanConcealed) {
            return false;
        }
        return plan != kHandPlanOneSuit || IsOnSuit(view.pendingTile, PlanTargetSuit(view));
    }

    Tile ChoosePlanDiscard(const TableView& view, MahjongRng& rng, const LevelProfile& profile, int plan) {
        const TileCounts counts = CountTiles(view.own.concealed);
        if (plan == kHandPlanConcealed) {
            return BestDiscard(counts, MeldCountOf(view), view, rng, profile.readDanger).tile;
        }
        const Vector<PlanDiscard> best = BestPlanDiscards(view, counts, MeldCountOf(view), AimOf(view, plan), ValueTilesOf(view));
        return best.empty() ? Tile{} : PickOne(best, rng).tile;
    }

    ClaimDecision DecidePlanClaim(const TableView& view, MahjongRng& rng, const LevelProfile& profile, int plan) {
        Vector<PlanClaim> best;
        if (PlanAllowsClaim(view, plan)) {
            const PlanAim aim = AimOf(view, plan);
            const int before = PlanShanten(CountTiles(view.own.concealed), MeldCountOf(view), aim);
            // A claim changes neither the winds nor the rules, so every hand after one is rated by these.
            const ValueTiles values = ValueTilesOf(view);
            for (const HandAction& action : view.legal) {
                if (action.kind != ActionKind::Claim || action.claim == ClaimKind::Mahjong || (plan == kHandPlanPungs && action.claim == ClaimKind::Chow) || WastesRedFive(view, action)) {
                    continue;
                }
                const PlanClaim candidate{action, RatePlanClaim(view, action, aim, values), ClaimRank(action.claim)};
                const bool valueAtEqual = candidate.after.shanten == before && profile.takeValueClaimsAtEqualShanten && IsValueClaim(view, action.claim, values);
                if (candidate.after.shanten >= before && !valueAtEqual) {
                    continue;
                }
                if (!best.empty() && IsBetterPlanClaim(best.front(), candidate)) {
                    continue;
                }
                if (!best.empty() && IsBetterPlanClaim(candidate, best.front())) {
                    best.clear();
                }
                best.push_back(candidate);
            }
        }
        if (best.empty()) {
            return {HandAction::MakePass(), ClaimStep::NoGain};
        }
        return {PickOne(best, rng).action, ClaimStep::Claim};
    }

}  // namespace BECore::Mahjong
