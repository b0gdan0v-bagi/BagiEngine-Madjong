#include "HintCard.h"

#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/HandAim.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        String Num(int value) {
            return Format("{}", value);
        }

        String StepsText(const UIStrings& strings, int steps) {
            // An open hand that no route leads to a yaku from has no number of steps.
            if (steps >= kNoRouteDistance) {
                return Tr(strings, "hints.card.noYaku");
            }
            return steps <= 0 ? Tr(strings, "hints.card.ready") : Num(steps);
        }

        CardTrend TrendOf(int now, int after) noexcept {
            if (after < now) {
                return CardTrend::Closer;
            }
            return after == now ? CardTrend::Same : CardTrend::Farther;
        }

        /// Nothing is compared with a win.
        bool EndsTheHand(const HandAction& action) noexcept {
            return action.kind == ActionKind::DeclareWin || (action.kind == ActionKind::Claim && action.claim == ClaimKind::Mahjong);
        }

        /// The pictures of `action`: its own tile, the pending tile for a pung or kong claim, the three tiles of a chow.
        Array<Tile, kMaxCardTiles> TilesOf(const HandAction& action, Tile pending) noexcept {
            Array<Tile, kMaxCardTiles> tiles{};
            switch (action.kind) {
                case ActionKind::Discard:
                case ActionKind::ConcealedKong:
                case ActionKind::UpgradeKong:
                    tiles[0] = action.tile;
                    break;
                case ActionKind::Claim:
                    if (action.claim == ClaimKind::Chow) {
                        if (action.chowFirst.IsValid()) {
                            const auto chow = ChowTiles(action.chowFirst);
                            eastl::copy(chow.begin(), chow.end(), tiles.begin());
                        }
                    } else if (action.claim != ClaimKind::Mahjong) {
                        tiles[0] = pending;
                    }
                    break;
                case ActionKind::DeclareWin:
                case ActionKind::Pass:
                case ActionKind::AbortDraw:
                    break;
            }
            return tiles;
        }

        /// The sentence of the advice, but a chow only by its kind: its three tiles are the pictures of the row and would not fit.
        String TitleOf(const UIStrings& strings, Tile pending, const HandAction& action, CallingName calling) {
            if (action.kind == ActionKind::Claim && action.claim == ClaimKind::Chow) {
                return Tr(strings, "hints.card.title.chow");
            }
            return AdviceText(strings, pending, action, calling);
        }

        /// The word of the kind of `action`; a plain discard needs none (its picture says it), a declaring one says so.
        String MoveWord(const UIStrings& strings, const HandAction& action, CallingName calling) {
            switch (action.kind) {
                case ActionKind::Discard:
                    if (!action.declareCalling) {
                        return {};
                    }
                    return Tr(strings, calling == CallingName::Riichi ? "hints.card.declare.riichi" : "hints.card.declare");
                case ActionKind::ConcealedKong:
                case ActionKind::UpgradeKong:
                    return Tr(strings, "hints.card.kong");
                case ActionKind::Claim:
                    switch (action.claim) {
                        case ClaimKind::Chow:
                            return Tr(strings, "hints.card.chow");
                        case ClaimKind::Pung:
                            return Tr(strings, "hints.card.pung");
                        case ClaimKind::Kong:
                            return Tr(strings, "hints.card.kong");
                        case ClaimKind::Mahjong:
                            break;
                    }
                    return Tr(strings, "hints.card.mahjong");
                case ActionKind::DeclareWin:
                    return Tr(strings, "hints.card.mahjong");
                case ActionKind::AbortDraw:
                    return Tr(strings, "hints.card.abortDraw");
                case ActionKind::Pass:
                    break;
            }
            return Tr(strings, "hints.card.pass");
        }

        String WhoWord(const UIStrings& strings, CardRowKind kind) {
            switch (kind) {
                case CardRowKind::Best:
                    return Tr(strings, "hints.card.best");
                case CardRowKind::Yours:
                    return Tr(strings, "hints.card.yours");
                case CardRowKind::Other:
                    break;
            }
            return {};
        }

        CardRow RowOf(const UIStrings& strings, CardRowKind kind, const HandAction& action, Tile pending, CallingName calling) {
            CardRow row;
            row.kind = kind;
            row.tiles = TilesOf(action, pending);
            row.who = WhoWord(strings, kind);
            row.move = MoveWord(strings, action, calling);
            return row;
        }

        void Rate(const UIStrings& strings, CardRow& row, int now, int steps, int useful) {
            row.steps = StepsText(strings, steps);
            row.trend = TrendOf(now, steps);
            row.useful = Num(useful);
        }

        void AddRow(HintCard& card, CardRow row) {
            if (card.rows.size() < kMaxCardRows) {
                card.rows.push_back(eastl::move(row));
            }
        }

        /// The lines under the rows: the reasons first as far as they fit, the tally always last.
        struct Footer {
            HintCard& card;
            size_t room;

            Footer(HintCard& target, StringView tally) : card(target), room(kMaxCardFooter - (tally.empty() ? 0 : 1)) {}

            void Add(String line) {
                if (!line.empty() && card.footer.size() < room) {
                    card.footer.push_back(eastl::move(line));
                }
            }

            /// How many more lines fit.
            [[nodiscard]] size_t Free() const noexcept {
                return room - card.footer.size();
            }
        };

        void EndFooter(HintCard& card, StringView tally) {
            if (!tally.empty()) {
                card.footer.emplace_back(tally);
            }
        }

        const char* KeepKey(int keep) noexcept {
            if (keep <= kKeepWorthless) {
                return "hints.why.keep.worthless";
            }
            if (keep == kKeepTerminal) {
                return "hints.why.keep.terminal";
            }
            return keep == kKeepSimple ? "hints.why.keep.simple" : "hints.why.keep.value";
        }

        /// Only with a declared opponent, for a step that discards.
        String DangerLine(const UIStrings& strings, Danger danger, CallingName calling) {
            const bool riichi = calling == CallingName::Riichi;
            switch (danger) {
                case Danger::Safe:
                    return Tr(strings, riichi ? "hints.why.danger.safe.riichi" : "hints.why.danger.safe");
                case Danger::Low:
                    return Tr(strings, riichi ? "hints.why.danger.low.riichi" : "hints.why.danger.low");
                case Danger::Medium:
                    return Tr(strings, riichi ? "hints.why.danger.medium.riichi" : "hints.why.danger.medium");
                case Danger::High:
                    break;
            }
            return Tr(strings, riichi ? "hints.why.danger.high.riichi" : "hints.why.danger.high");
        }

        /// How the tie of equal choices was settled. The first alternative is the best of the others, so it is the equal one that comes
        /// first by danger, then by keep value: a differing danger (read only with the advice player's knob, against a declared opponent)
        /// decided; an equal keep value leaves the choice to chance.
        String TieLine(const UIStrings& strings, const TurnExplanation& turn) {
            if (turn.equalChoices == 0) {
                return Tr(strings, "hints.why.tie.none");
            }
            const bool dangerDecided = turn.readDanger && turn.declaredOpponents > 0 && !turn.alternatives.empty() && turn.alternatives.front().danger != turn.chosen.danger;
            if (dangerDecided) {
                return Tr(strings, "hints.why.tie.danger", {{"n", Num(turn.equalChoices)}});
            }
            const bool alike = !turn.alternatives.empty() && turn.alternatives.front().keep == turn.chosen.keep;
            if (alike) {
                return Tr(strings, "hints.why.tie.chance", {{"n", Num(turn.equalChoices)}});
            }
            return Tr(strings, "hints.why.tie.keep", {{"n", Num(turn.equalChoices)}, {"keep", Tr(strings, KeepKey(turn.chosen.keep))}});
        }

        /// The line "a win needs at least N fan" (in han: a yaku) for an advice that counts a wait, under a table that asks a minimum;
        /// empty otherwise (the classic and every table in points).
        String MinimumLine(const UIStrings& strings, const RuleSet& rules) {
            if (!AsksMinimum(rules)) {
                return {};
            }
            switch (ScoreUnitOf(rules)) {
                case ScoreUnit::Han:
                    return Tr(strings, "hints.why.minimum.han");
                case ScoreUnit::Fan:
                    return Tr(strings, "hints.why.minimum", {{"minimumFan", Num(MinimumFanOf(rules))}});
                case ScoreUnit::Points:
                    break;
            }
            return {};
        }

        /// The steps and the unseen tiles that help of a discard option: a waiting hand is ready and counts its winning copies.
        void RateOption(const UIStrings& strings, CardRow& row, int now, const TurnOption& option, bool waiting) {
            if (waiting) {
                Rate(strings, row, now, 0, option.waitCopies);
            } else {
                Rate(strings, row, now, option.shanten, option.acceptance);
            }
        }

        void TurnCard(const UIStrings& strings, const RuleSet& rules, const TurnExplanation& turn, HintCard& card, Footer& footer) {
            const int now = turn.shantenBefore;
            const CallingName calling = CallingNameOf(rules);
            switch (turn.step) {
                case TurnStep::DeclareWin:
                    footer.Add(Tr(strings, "hints.why.win"));
                    return;
                case TurnStep::Abort:
                    footer.Add(Tr(strings, "hints.why.abortDraw"));
                    return;
                case TurnStep::Kong: {
                    CardRow kong = RowOf(strings, CardRowKind::Best, turn.action, Tile{}, calling);
                    Rate(strings, kong, now, turn.kongShantenAfter, turn.kongAcceptanceAfter);
                    AddRow(card, eastl::move(kong));
                    CardRow without;
                    without.move = Tr(strings, "hints.card.noKong");
                    Rate(strings, without, now, now, turn.kongAcceptanceBefore);
                    AddRow(card, eastl::move(without));
                    footer.Add(Tr(strings, "hints.why.kong.noWorse"));
                    return;
                }
                case TurnStep::Declare:
                case TurnStep::KeepWaiting:
                case TurnStep::Discard:
                case TurnStep::Fold:
                    break;
            }
            const bool waiting = turn.step == TurnStep::Declare || turn.step == TurnStep::KeepWaiting;
            CardRow best = RowOf(strings, CardRowKind::Best, turn.action, Tile{}, calling);
            RateOption(strings, best, now, turn.chosen, waiting);
            AddRow(card, eastl::move(best));
            for (const TurnOption& option : turn.alternatives) {
                CardRow other = RowOf(strings, CardRowKind::Other, HandAction::MakeDiscard(option.tile), Tile{}, calling);
                RateOption(strings, other, now, option, option.waitKinds > 0);
                AddRow(card, eastl::move(other));
            }
            const String danger = turn.declaredOpponents > 0 ? DangerLine(strings, turn.chosen.danger, calling) : String();
            const String tie = TieLine(strings, turn);
            if (turn.step == TurnStep::Fold) {
                footer.Add(Tr(strings, calling == CallingName::Riichi ? "hints.why.fold.riichi" : "hints.why.fold"));
                footer.Add(danger);
                footer.Add(tie);
                return;
            }
            // Before the tie line, but the first to go when the lines do not all fit.
            String minimum = waiting ? MinimumLine(strings, rules) : String();
            if (static_cast<size_t>(!danger.empty()) + static_cast<size_t>(!tie.empty()) + static_cast<size_t>(!minimum.empty()) > footer.Free()) {
                minimum.clear();
            }
            footer.Add(danger);
            footer.Add(minimum);
            footer.Add(tie);
        }

        void ClaimCard(const UIStrings& strings, const TableView& view, const ClaimExplanation& claim, HintCard& card, Footer& footer) {
            const int now = claim.shantenBefore;
            const CallingName calling = CallingNameOf(view.rules);
            switch (claim.step) {
                case ClaimStep::Mahjong:
                    footer.Add(Tr(strings, "hints.why.claim.mahjong"));
                    return;
                case ClaimStep::WaitingHand:
                case ClaimStep::WaitingPass: {
                    CardRow pass = RowOf(strings, CardRowKind::Best, claim.action, view.pendingTile, calling);
                    Rate(strings, pass, now, 0, WaitCopies(claim));
                    AddRow(card, eastl::move(pass));
                    footer.Add(Tr(strings, claim.step == ClaimStep::WaitingPass ? "hints.why.pass.points" : "hints.why.pass.waiting"));
                    footer.Add(MinimumLine(strings, view.rules));
                    break;
                }
                case ClaimStep::WaitingKong:
                    if (claim.chosen.has_value()) {
                        CardRow best = RowOf(strings, CardRowKind::Best, claim.chosen->action, view.pendingTile, calling);
                        Rate(strings, best, now, claim.chosen->after.shanten, claim.chosen->after.acceptance);
                        AddRow(card, eastl::move(best));
                    }
                    {
                        // The pass keeps the hand as it waits now: the rows compare directly
                        CardRow pass = RowOf(strings, CardRowKind::Other, HandAction::MakePass(), view.pendingTile, calling);
                        Rate(strings, pass, now, 0, WaitCopies(claim));
                        AddRow(card, eastl::move(pass));
                    }
                    footer.Add(Tr(strings, "hints.why.kong.points"));
                    footer.Add(MinimumLine(strings, view.rules));
                    break;
                case ClaimStep::Claim:
                    if (claim.chosen.has_value()) {
                        CardRow best = RowOf(strings, CardRowKind::Best, claim.chosen->action, view.pendingTile, calling);
                        Rate(strings, best, now, claim.chosen->after.shanten, claim.chosen->after.acceptance);
                        AddRow(card, eastl::move(best));
                        if (claim.chosen->after.shanten >= now) {
                            // A value tile's set is a yaku in han, a double otherwise
                            footer.Add(Tr(strings, ScoreUnitOf(view.rules) == ScoreUnit::Han ? "hints.why.claim.value.han" : "hints.why.claim.value"));
                        }
                    }
                    break;
                case ClaimStep::NoGain:
                case ClaimStep::Fold: {
                    // A pass keeps the hand as it is: its steps are the steps now, and nothing counts the tiles that help it
                    CardRow pass = RowOf(strings, CardRowKind::Best, claim.action, view.pendingTile, calling);
                    pass.steps = StepsText(strings, now);
                    pass.trend = CardTrend::Same;
                    AddRow(card, eastl::move(pass));
                    const char* fold = calling == CallingName::Riichi ? "hints.why.pass.fold.riichi" : "hints.why.pass.fold";
                    footer.Add(Tr(strings, claim.step == ClaimStep::Fold ? fold : "hints.why.pass.noGain"));
                    break;
                }
            }
            for (const RatedClaim& option : claim.alternatives) {
                CardRow other = RowOf(strings, CardRowKind::Other, option.action, view.pendingTile, calling);
                Rate(strings, other, now, option.after.shanten, option.after.acceptance);
                AddRow(card, eastl::move(other));
            }
        }

        /// One side of a note as a row: the numbers of `side`; a pass with none keeps the steps it had (ready when the hand waits).
        CardRow NoteRow(const UIStrings& strings, const CoachNote& note, CardRowKind kind, const HandAction& action, const CoachSide& side) {
            CardRow row = RowOf(strings, kind, action, note.pending, note.calling);
            switch (side.numbers) {
                case CoachNumbers::Rated:
                    Rate(strings, row, note.stepsBefore, side.steps, side.copies);
                    break;
                case CoachNumbers::Waiting:
                    Rate(strings, row, note.stepsBefore, 0, side.copies);
                    break;
                case CoachNumbers::None:
                    if (action.kind == ActionKind::Pass) {
                        const int steps = note.handWaits ? 0 : note.stepsBefore;
                        row.steps = StepsText(strings, steps);
                        row.trend = TrendOf(note.stepsBefore, steps);
                    }
                    break;
            }
            return row;
        }

    }  // namespace

    HintCard MakeAdviceCard(const UIStrings& strings, const TableView& view, const Explanation& explained, StringView tally) {
        HintCard card;
        card.title = TitleOf(strings, view.pendingTile, explained.Action(), CallingNameOf(view.rules));
        Footer footer(card, tally);
        int now = 0;
        if (explained.turn.has_value()) {
            TurnCard(strings, view.rules, *explained.turn, card, footer);
            now = explained.turn->shantenBefore;
        } else if (explained.claim.has_value()) {
            ClaimCard(strings, view, *explained.claim, card, footer);
            now = explained.claim->shantenBefore;
        }
        if (!card.rows.empty()) {
            card.now = Tr(strings, "hints.card.now", {{"now", StepsText(strings, now)}});
        }
        EndFooter(card, tally);
        return card;
    }

    HintCard MakeNoteCard(const UIStrings& strings, const CoachNote& note, StringView tally) {
        HintCard card;
        card.title = Tr(strings, "coach.would", {{"advice", TitleOf(strings, note.pending, note.advised, note.calling)}});
        Footer footer(card, tally);
        AddRow(card, NoteRow(strings, note, CardRowKind::Best, note.advised, note.advisedSide));
        AddRow(card, NoteRow(strings, note, CardRowKind::Yours, note.taken, note.takenSide));
        card.now = Tr(strings, "hints.card.now", {{"now", StepsText(strings, note.stepsBefore)}});
        if (EndsTheHand(note.advised)) {
            footer.Add(Tr(strings, "coach.complete"));
        } else if (note.defends) {
            footer.Add(Tr(strings, "coach.fold"));
        } else if (note.advised.kind == ActionKind::Pass) {
            footer.Add(Tr(strings, note.byPoints ? "hints.why.pass.points" : (note.handWaits ? "hints.why.pass.waiting" : "hints.why.pass.noGain")));
        } else if (note.byPoints) {
            footer.Add(Tr(strings, "hints.why.kong.points"));
        } else if (note.advised.kind == ActionKind::AbortDraw) {
            footer.Add(Tr(strings, "hints.why.abortDraw"));
        } else if (note.advised.declareCalling && note.taken.kind == ActionKind::Discard && !note.taken.declareCalling) {
            footer.Add(Tr(strings, note.calling == CallingName::Riichi ? "coach.undeclared.riichi" : "coach.undeclared"));
        } else if (note.declaredForNothing) {
            footer.Add(Tr(strings, note.calling == CallingName::Riichi ? "coach.declaredForNothing.riichi" : "coach.declaredForNothing"));
        }
        EndFooter(card, tally);
        return card;
    }

    String CardTallyText(const UIStrings& strings, const CoachTally& hand, const CoachTally& match) {
        return CoachTallyText(strings, hand, match, "coach.card.tally.hand", "coach.card.tally.match");
    }

}  // namespace BECore::Mahjong
