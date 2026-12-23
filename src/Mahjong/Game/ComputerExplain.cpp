#include "ComputerExplain.h"

#include <EASTL/sort.h>
#include <Mahjong/Game/WaitReach.h>

namespace BECore::Mahjong {

    // The network gives no numbers a choice could be explained by, and the advice is Normal's
    static_assert(!kNormalProfile.classicNet);

    namespace {

        /// The winning tiles `tiles` with their unseen copies.
        Vector<TileCopies> CopiesOf(const TableView& view, const Vector<Tile>& tiles) {
            Vector<TileCopies> copies;
            for (const Tile tile : tiles) {
                copies.push_back({tile, UnseenCopies(view, tile)});
            }
            return copies;
        }

        /// The winning tiles of the 13 that stay when `counts` (the concealed tiles) lose `discard`: those the rules accept with
        /// `waitsReachMinimum` (the profile's knob, as the chooser reads it) under `terms`, else the shape's.
        Vector<TileCopies> WaitsAfterDiscard(const TableView& view, TileCounts counts, Tile discard, bool waitsReachMinimum, const WaitTerms& terms) {
            --counts[discard.Id()];
            const int melds = MeldCountOf(view);
            const TileCounts meldTiles = CountMeldTiles(view.own.melds);
            return CopiesOf(view, waitsReachMinimum ? WinningTilesReaching(view, counts, melds, meldTiles, terms) : WinningTiles(counts, melds, meldTiles, view.rules.sevenPairsAnySuits));
        }

        /// The winning tiles of the held tiles (a claim window), counted as `WaitsAfterDiscard` does.
        Vector<TileCopies> HeldWaits(const TableView& view, const LevelProfile& profile) {
            return CopiesOf(view, profile.waitsReachMinimum ? WinningTilesReaching(view, view.own, {.yaku = PlaysForYaku(view, profile)}) : WinningTiles(view.own, view.rules.sevenPairsAnySuits));
        }

        /// The rated discard of kind `tile`, with the waits of the hand that stays.
        TurnOption MakeTurnOption(const TableView& view, const TileCounts& counts, const Vector<DiscardOption>& rated, const DangerTable& dangers, Tile tile, bool waitsReachMinimum,
                                  const WaitTerms& terms) {
            TurnOption option;
            option.tile = tile;
            option.danger = dangers[tile.Id()];
            for (const DiscardOption& entry : rated) {
                if (SameKind(entry.tile, tile)) {
                    option.shanten = entry.shanten;
                    option.acceptance = entry.acceptance;
                    option.keep = entry.keep;
                    break;
                }
            }
            for (const TileCopies& wait : WaitsAfterDiscard(view, counts, tile, waitsReachMinimum, terms)) {
                ++option.waitKinds;
                option.waitCopies += wait.unseen;
            }
            return option;
        }

        /// The discards that leave a waiting hand, best first as the chooser ranks them: the highest `WaitRank`, then the lowest
        /// danger (with the knob), then the lowest keep value, then the lowest tile id.
        Vector<WaitingDiscard> RankWaitingDiscards(const TableView& view, bool declaring, const LevelProfile& profile) {
            Vector<WaitingDiscard> discards = WaitingDiscards(view, declaring, profile.readDanger, profile.waitsReachMinimum, PlaysForYaku(view, profile));
            eastl::sort(discards.begin(), discards.end(), [](const WaitingDiscard& a, const WaitingDiscard& b) {
                if (WaitRank(a) != WaitRank(b)) {
                    return WaitRank(a) > WaitRank(b);
                }
                if (a.danger != b.danger) {
                    return a.danger < b.danger;
                }
                return a.keep != b.keep ? a.keep < b.keep : a.tile.Id() < b.tile.Id();
            });
            return discards;
        }

        void ExplainWaitingDiscard(const TableView& view, const TileCounts& counts, const Vector<DiscardOption>& rated, const DangerTable& dangers, const LevelProfile& profile,
                                   TurnExplanation& explanation) {
            const bool declaring = explanation.step == TurnStep::Declare;
            const Tile advised = explanation.action.tile;
            const auto termsOf = [&view, &profile, declaring](Tile tile) { return WaitTerms{.yaku = PlaysForYaku(view, profile), .declaring = declaring, .discarded = tile}; };
            explanation.chosen = MakeTurnOption(view, counts, rated, dangers, advised, profile.waitsReachMinimum, termsOf(advised));
            explanation.waits = WaitsAfterDiscard(view, counts, advised, profile.waitsReachMinimum, termsOf(advised));
            const Vector<WaitingDiscard> ranked = RankWaitingDiscards(view, declaring, profile);
            const auto found = eastl::find_if(ranked.begin(), ranked.end(), [advised](const WaitingDiscard& discard) { return SameKind(discard.tile, advised); });
            const int advisedRank = found != ranked.end() ? WaitRank(*found) : 0;
            for (const WaitingDiscard& discard : ranked) {
                if (SameKind(discard.tile, advised)) {
                    continue;
                }
                explanation.equalChoices += WaitRank(discard) == advisedRank ? 1 : 0;
                if (static_cast<int>(explanation.alternatives.size()) < kExplainAlternatives) {
                    explanation.alternatives.push_back(MakeTurnOption(view, counts, rated, dangers, discard.tile, profile.waitsReachMinimum, termsOf(discard.tile)));
                }
            }
        }

        void ExplainDiscard(const TableView& view, const TileCounts& counts, const Vector<DiscardOption>& rated, const DangerTable& dangers, const LevelProfile& profile,
                            TurnExplanation& explanation) {
            const Tile advised = explanation.action.tile;
            const auto termsOf = [&view, &profile](Tile tile) { return WaitTerms{.yaku = PlaysForYaku(view, profile), .discarded = tile}; };
            explanation.chosen = MakeTurnOption(view, counts, rated, dangers, advised, profile.waitsReachMinimum, termsOf(advised));
            for (const DiscardOption& entry : rated) {
                if (SameKind(entry.tile, advised)) {
                    continue;
                }
                const bool asSafe = explanation.step != TurnStep::Fold || dangers[entry.tile.Id()] == explanation.chosen.danger;
                explanation.equalChoices += asSafe && entry.shanten == explanation.chosen.shanten && entry.acceptance == explanation.chosen.acceptance ? 1 : 0;
                if (static_cast<int>(explanation.alternatives.size()) < kExplainAlternatives) {
                    explanation.alternatives.push_back(MakeTurnOption(view, counts, rated, dangers, entry.tile, profile.waitsReachMinimum, termsOf(entry.tile)));
                }
            }
        }

        TurnExplanation ExplainTurn(const TableView& view, const LevelProfile& profile) {
            MahjongRng rng(kAdviceSeed);
            const TurnDecision decision = DecideTurn(view, rng, profile);
            TurnExplanation explanation;
            explanation.action = decision.action;
            explanation.step = decision.step;
            const TileCounts counts = CountTiles(view.own.concealed);
            const int melds = MeldCountOf(view);
            const DangerTable dangers = DiscardDangers(view);
            const HandAim aim(view, profile);
            explanation.shantenBefore = aim.Distance(counts, melds);
            explanation.readDanger = profile.readDanger;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                explanation.declaredOpponents += seat != view.seat && view.seats[seat].callingDeclared ? 1 : 0;
            }
            switch (decision.step) {
                case TurnStep::DeclareWin:
                case TurnStep::Abort:
                    break;
                case TurnStep::Kong: {
                    const DiscardRating current = BestDiscardRating(counts, melds, view, false, aim);
                    const DiscardRating after = RateKong(view, counts, decision.action, aim);
                    explanation.shantenBefore = current.shanten;
                    explanation.kongAcceptanceBefore = current.acceptance;
                    explanation.kongShantenAfter = after.shanten;
                    explanation.kongAcceptanceAfter = after.acceptance;
                    explanation.chosen.tile = decision.action.tile;
                    break;
                }
                case TurnStep::Declare:
                case TurnStep::KeepWaiting:
                    // The wait of a yaku no route aims at is ready all the same.
                    if (aim.PlaysForYaku()) {
                        explanation.shantenBefore = eastl::min(explanation.shantenBefore, kWaitingShanten);
                    }
                    ExplainWaitingDiscard(view, counts, RateDiscards(counts, melds, view, profile.readDanger, aim), dangers, profile, explanation);
                    break;
                case TurnStep::Discard:
                    ExplainDiscard(view, counts, RateDiscards(counts, melds, view, profile.readDanger, aim), dangers, profile, explanation);
                    break;
                case TurnStep::Fold:
                    ExplainDiscard(view, counts, RateFoldDiscards(view, aim), dangers, profile, explanation);
                    break;
            }
            return explanation;
        }

        /// The claims of `options` with `acceptable` as given, apart from `chosen`, best first by `IsBetterClaim` (equal ones keep the
        /// order of the window).
        Vector<RatedClaim> RankedClaims(const Vector<RatedClaim>& options, bool acceptable, const Optional<RatedClaim>& chosen) {
            Vector<RatedClaim> ranked;
            for (const RatedClaim& option : options) {
                if (option.acceptable != acceptable || (chosen.has_value() && option.action == chosen->action)) {
                    continue;
                }
                size_t at = ranked.size();
                while (at > 0 && IsBetterClaim(option, ranked[at - 1])) {
                    --at;
                }
                ranked.insert(ranked.begin() + static_cast<ptrdiff_t>(at), option);
            }
            return ranked;
        }

        ClaimExplanation ExplainClaim(const TableView& view, const LevelProfile& profile) {
            MahjongRng rng(kAdviceSeed);
            const ClaimDecision decision = DecideClaim(view, rng, profile);
            ClaimExplanation explanation;
            explanation.action = decision.action;
            explanation.step = decision.step;
            explanation.shantenBefore = HandAim(view, profile).Distance(CountTiles(view.own.concealed), MeldCountOf(view));
            switch (decision.step) {
                case ClaimStep::Mahjong:
                    break;
                case ClaimStep::WaitingHand:
                    explanation.shantenBefore = eastl::min(explanation.shantenBefore, kWaitingShanten);
                    explanation.waits = HeldWaits(view, profile);
                    break;
                case ClaimStep::WaitingKong:
                case ClaimStep::WaitingPass: {
                    explanation.waits = HeldWaits(view, profile);
                    explanation.waitingKong = RateWaitingKong(view);
                    if (explanation.waitingKong.has_value()) {
                        const HandAction& kong = explanation.waitingKong->kong;
                        const RatedClaim rated{kong, RateClaim(view, kong), ClaimRank(kong.claim), true};
                        if (decision.step == ClaimStep::WaitingKong) {
                            explanation.chosen = rated;
                        } else {
                            explanation.alternatives.push_back(rated);
                        }
                    }
                    break;
                }
                case ClaimStep::Claim:
                case ClaimStep::NoGain:
                case ClaimStep::Fold: {
                    const Vector<RatedClaim> options = RateClaims(view, explanation.shantenBefore, profile);
                    if (decision.step == ClaimStep::Claim) {
                        for (const RatedClaim& option : options) {
                            if (option.action == decision.action) {
                                explanation.chosen = option;
                            }
                        }
                    }
                    for (const bool acceptable : {true, false}) {
                        for (const RatedClaim& option : RankedClaims(options, acceptable, explanation.chosen)) {
                            if (static_cast<int>(explanation.alternatives.size()) < kExplainAlternatives) {
                                explanation.alternatives.push_back(option);
                            }
                        }
                    }
                    break;
                }
            }
            return explanation;
        }

    }  // namespace

    Optional<Explanation> ExplainAdvice(const TableView& view, const LevelProfile& profile) {
        if (view.legal.empty()) {
            return std::nullopt;
        }
        Explanation explanation;
        switch (view.phase) {
            case Phase::Claim:
            case Phase::RobKong:
                explanation.claim = ExplainClaim(view, profile);
                return explanation;
            case Phase::Discard:
                explanation.turn = ExplainTurn(view, profile);
                return explanation;
            case Phase::Finished:
                break;
        }
        return std::nullopt;
    }

}  // namespace BECore::Mahjong
