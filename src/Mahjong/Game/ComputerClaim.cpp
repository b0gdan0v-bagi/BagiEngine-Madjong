#include "ComputerClaim.h"

#include <Mahjong/Game/ComputerPlans.h>
#include <Mahjong/Game/ComputerWeights.h>
#include <Mahjong/Game/OwnDraws.h>
#include <Mahjong/Game/WaitReach.h>

namespace BECore::Mahjong {

    namespace {

        /// The meld `claim` lays of `view.pendingTile` (a claim that is not mahjong).
        Meld ClaimedMeld(const TableView& view, const HandAction& claim) noexcept {
            Meld meld;
            meld.kind = claim.claim == ClaimKind::Kong ? MeldKind::Kong : (claim.claim == ClaimKind::Chow ? MeldKind::Chow : MeldKind::Pung);
            meld.concealed = false;
            meld.first = claim.claim == ClaimKind::Chow ? claim.chowFirst : view.pendingTile.Plain();
            meld.from = view.currentSeat;
            meld.fromDiscard = true;
            meld.claimed = view.pendingTile;
            meld.red = view.pendingTile.IsRed() || claim.takesRed;
            return meld;
        }

        bool IsPungOrKong(ClaimKind kind) noexcept {
            return kind == ClaimKind::Pung || kind == ClaimKind::Kong;
        }

        bool IsAcceptable(const TableView& view, const HandAction& action, const DiscardRating& after, int shantenBefore, const LevelProfile& profile, const ValueTiles& values) noexcept {
            if (after.shanten != shantenBefore) {
                return after.shanten < shantenBefore;
            }
            return profile.takeValueClaimsAtEqualShanten && IsValueClaim(view, action.claim, values);
        }

        /// Whether the hand has a tile whose win the rules accept (`WinningTilesReaching`). Where no minimum is asked the shanten has said
        /// all there is to say, so nothing is scored and the answer is yes.
        bool HoldsLiveWait(const TableView& view, bool playsForYaku) {
            return !AsksMinimum(view.rules) || !WinningTilesReaching(view, view.own, {.yaku = playsForYaku}).empty();
        }

        /// The acceptable claims no other acceptable claim beats (several when they are equal in every respect).
        Vector<HandAction> BestClaims(const TableView& view, int shantenBefore, const LevelProfile& profile) {
            Vector<RatedClaim> best;
            for (const RatedClaim& candidate : RateClaims(view, shantenBefore, profile)) {
                if (!candidate.acceptable) {
                    continue;
                }
                if (!best.empty() && IsBetterClaim(best.front(), candidate)) {
                    continue;
                }
                if (!best.empty() && IsBetterClaim(candidate, best.front())) {
                    best.clear();
                }
                best.push_back(candidate);
            }
            Vector<HandAction> actions;
            for (const RatedClaim& candidate : best) {
                actions.push_back(candidate.action);
            }
            return actions;
        }

    }  // namespace

    bool IsValueClaim(const TableView& view, ClaimKind kind) noexcept {
        return IsPungOrKong(kind) && IsValueTile(view.pendingTile, view.seatWind, view.roundWind, view.rules);
    }

    bool IsValueClaim(const TableView& view, ClaimKind kind, const ValueTiles& values) noexcept {
        return IsPungOrKong(kind) && values.Contains(view.pendingTile);
    }

    int ClaimRank(ClaimKind kind) noexcept {
        switch (kind) {
            case ClaimKind::Kong:
                return kClaimRankKong;
            case ClaimKind::Pung:
                return kClaimRankPung;
            case ClaimKind::Chow:
                return kClaimRankChow;
            case ClaimKind::Mahjong:
                break;
        }
        return kClaimRankMahjong;
    }

    TileCounts ConcealedAfterClaim(const TableView& view, const HandAction& claim) {
        TileCounts counts = CountTiles(view.own.concealed);
        if (claim.claim == ClaimKind::Chow) {
            for (const Tile member : ChowTiles(claim.chowFirst)) {
                if (!SameKind(member, view.pendingTile)) {
                    --counts[member.Id()];
                }
            }
            return counts;
        }
        const int fromHand = claim.claim == ClaimKind::Kong ? kKongTilesFromHand : kPungTilesFromHand;
        counts[view.pendingTile.Id()] = static_cast<uint8_t>(counts[view.pendingTile.Id()] - fromHand);
        return counts;
    }

    TableView ViewAfterClaim(const TableView& view, const HandAction& claim) {
        TableView after = view;
        const TileCounts counts = ConcealedAfterClaim(view, claim);
        for (const Tile face : ClaimTilesFromHand(claim.claim, claim.chowFirst, claim.takesRed, view.pendingTile)) {
            after.own.RemoveConcealed(face);
        }
        const Meld meld = ClaimedMeld(view, claim);
        after.own.melds.push_back(meld);
        if (claim.claim != ClaimKind::Kong) {
            if (view.rules.noKuikae) {
                after.barredDiscards = BarredAfter(meld);
            }
            after.phase = Phase::Discard;
            after.currentSeat = view.seat;
            after.pendingTile = Tile{};
            after.legal.clear();
            // The hand is sorted by face, so the copies of one face lie together; each face is one discard, as the model lists them.
            for (const Tile tile : after.own.concealed) {
                const HandAction discard = HandAction::MakeDiscard(tile);
                if (!IsBarred(after.barredDiscards, tile) && (after.legal.empty() || after.legal.back() != discard)) {
                    after.legal.push_back(discard);
                }
            }
        }
        return after;
    }

    DiscardRating RateClaim(const TableView& view, const HandAction& claim) {
        return RateClaim(view, claim, ValueTilesOf(view));
    }

    DiscardRating RateClaim(const TableView& view, const HandAction& claim, const ValueTiles& values, const HandAim& aim) {
        const TileCounts counts = ConcealedAfterClaim(view, claim);
        const int melds = MeldCountOf(view) + 1;
        const HandAim laid = aim.With(ClaimedMeld(view, claim));
        if (claim.claim == ClaimKind::Kong) {
            return {Tile{}, laid.Distance(counts, melds), AcceptanceOf(view, counts, melds, laid)};
        }
        // The discard is chosen with what the claim bars; the view is copied only where something is.
        if (view.rules.noKuikae) {
            return BestDiscardRating(counts, melds, ViewAfterClaim(view, claim), values, false, laid);
        }
        return BestDiscardRating(counts, melds, view, values, false, laid);
    }

    bool IsBetterClaim(const RatedClaim& a, const RatedClaim& b) noexcept {
        if (a.after.shanten != b.after.shanten) {
            return a.after.shanten < b.after.shanten;
        }
        if (a.after.acceptance != b.after.acceptance) {
            return a.after.acceptance > b.after.acceptance;
        }
        return a.rank > b.rank;
    }

    Vector<RatedClaim> RateClaims(const TableView& view, int shantenBefore, const LevelProfile& profile) {
        const ValueTiles values = ValueTilesOf(view);
        const HandAim aim(view, profile);
        Vector<RatedClaim> options;
        for (const HandAction& action : view.legal) {
            if (action.kind != ActionKind::Claim || action.claim == ClaimKind::Mahjong || WastesRedFive(view, action)) {
                continue;
            }
            const DiscardRating after = RateClaim(view, action, values, aim);
            options.push_back({action, after, ClaimRank(action.claim), IsAcceptable(view, action, after, shantenBefore, profile, values)});
        }
        return options;
    }

    Optional<WaitingKong> RateWaitingKong(const TableView& view) {
        for (const HandAction& action : view.legal) {
            if (action.kind != ActionKind::Claim || action.claim != ClaimKind::Kong) {
                continue;
            }
            if (RateClaim(view, action).shanten > kWaitingShanten) {
                return std::nullopt;
            }
            WaitingKong rated;
            rated.kong = action;
            rated.passValue = ValueOfHeldHand(view);
            rated.kongValue = ValueOfHeldHand(ViewAfterClaim(view, action), kKongLooseDraws);
            return rated;
        }
        return std::nullopt;
    }

    ClaimDecision DecideClaim(const TableView& view, MahjongRng& rng, const LevelProfile& given, SearchHandoff* handoff) {
        BE_PROFILE_SCOPE("Computer::DecideClaim");
        if (const HandAction* mahjong = FindMahjong(view)) {
            return {*mahjong, ClaimStep::Mahjong};
        }
        const LevelProfile profile = ProfileUnderRules(view, given);
        const int plan = ActiveHandPlan(view, profile);
        const HandAim aim(view, profile);
        const int shantenBefore = aim.Distance(CountTiles(view.own.concealed), MeldCountOf(view));
        // A seat that plays for a yaku may wait on one its routes do not aim at, so there the wait itself is asked, not the distance.
        const bool waits =
            aim.PlaysForYaku() && profile.waitsReachMinimum ? HoldsLiveWait(view, true) : shantenBefore <= kWaitingShanten && (!profile.waitsReachMinimum || HoldsLiveWait(view, aim.PlaysForYaku()));
        if (waits) {
            if (profile.waitingKongByPoints && PlanAllowsClaim(view, plan)) {
                if (const Optional<WaitingKong> kong = RateWaitingKong(view)) {
                    return kong->KongIsBetter() ? ClaimDecision{kong->kong, ClaimStep::WaitingKong} : ClaimDecision{HandAction::MakePass(), ClaimStep::WaitingPass};
                }
            }
            return {HandAction::MakePass(), ClaimStep::WaitingHand};
        }
        if (GivesUpTheHand(view, profile, aim, shantenBefore)) {
            return {HandAction::MakePass(), ClaimStep::Fold};
        }
        if (plan != kHandPlanSpeed) {
            return DecidePlanClaim(view, rng, profile, plan);
        }
        if (profile.ownDrawsClaimDepth > 0) {
            const Vector<ClaimValue> values = ValueClaims(view, OwnDrawsModel{.depth = profile.ownDrawsClaimDepth, .discardWins = profile.ownDrawsDiscardWins});
            if (!values.empty()) {
                const HandAction& chosen = values.front().action;
                return {chosen, chosen.kind == ActionKind::Claim ? ClaimStep::Claim : ClaimStep::NoGain};
            }
        }
        if (profile.searchWorlds > 0) {
            if (handoff != nullptr) {
                if ((handoff->run = BeginClaimSearch(view, rng, profile))) {
                    return {HandAction::MakePass(), ClaimStep::Claim};
                }
            } else if (const Optional<HandAction> searched = SearchClaimAction(view, rng, profile)) {
                return {*searched, searched->kind == ActionKind::Claim ? ClaimStep::Claim : ClaimStep::NoGain};
            }
        }
        if (profile.weighted) {
            const Optional<HandAction> chosen = ChooseWeightedClaim(view, rng, profile, shantenBefore);
            if (!chosen.has_value()) {
                return {HandAction::MakePass(), ClaimStep::NoGain};
            }
            return {Roll(rng, profile.skipClaimPercent) ? HandAction::MakePass() : *chosen, ClaimStep::Claim};
        }
        const Vector<HandAction> best = BestClaims(view, shantenBefore, profile);
        if (best.empty()) {
            return {HandAction::MakePass(), ClaimStep::NoGain};
        }
        const HandAction& chosen = PickOne(best, rng);
        return {Roll(rng, profile.skipClaimPercent) ? HandAction::MakePass() : chosen, ClaimStep::Claim};
    }

    HandAction ChooseClaimAction(const TableView& view, MahjongRng& rng, const LevelProfile& profile, SearchHandoff* handoff) {
        return DecideClaim(view, rng, profile, handoff).action;
    }

}  // namespace BECore::Mahjong
