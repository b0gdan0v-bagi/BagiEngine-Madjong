#include "RuleQuestions.h"

#include <Mahjong/Game/ComputerView.h>
#include <Mahjong/Game/OwnDrawsValue.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/ScoreTable.h>

namespace BECore::Mahjong {

    namespace {

        bool AskClaim(const RuleSet& rules, ScoreFormula<bool> ScoreClaimFormulas::* formula, bool fromPrevious) noexcept {
            const ScoreRuleTable* table = ScoreTableOf(rules);
            if (table == nullptr) {
                return false;
            }
            ScoreClaimFacts claim;
            claim.fromPrevious = fromPrevious;
            return (table->claim.*formula).value.Evaluate(MakeScoreClaimContext(rules, claim));
        }

        /// Calls `report(tile, kind)` for each row of `setDoubles` that doubles an open pung of a tile of the ids `firstId` to
        /// `endId` (excluded).
        template <typename TReport>
        void AskOpenPungs(const RuleSet& rules, Wind seatWind, Wind roundWind, uint8_t firstId, uint8_t endId, const TReport& report) noexcept {
            const ScoreRuleTable* table = ScoreTableOf(rules);
            if (table == nullptr) {
                return;
            }
            ScoreHandFacts hand;
            SetScoreHandWinds(hand, seatWind, roundWind);
            const ScoreLinesFacts lines;
            // The default set is an open pung; its tile is changed under the context.
            ScoreSetFacts pung;
            const Context context = MakeScoreSetContext(rules, hand, lines, pung);
            for (uint8_t id = firstId; id < endId; ++id) {
                pung.first = ScoreTileFactsOf(Tile{id});
                for (const ScoreLineRow& row : table->Rows(ScoreGroup::SetDoubles)) {
                    if (row.when.value.Evaluate(context) && row.doubles.value.Evaluate(context) > 0) {
                        report(Tile{id}, row.kind);
                    }
                }
            }
        }

        /// Whether the row of `CallingFirstHand` doubles a win whose calling hand was declared after `discardCount` discards.
        bool DoublesDeclaration(const RuleSet& rules, const ScoreRuleTable& table, Wind seatWind, Wind roundWind, int discardCount) noexcept {
            ScoreHandFacts hand;
            SetScoreHandWinds(hand, seatWind, roundWind);
            // The group is asked about a winner only.
            hand.won = true;
            hand.callingDeclared = true;
            hand.callingAtDiscardCount = discardCount;
            const ScoreLinesFacts lines;
            const Context context = MakeScoreHandContext(rules, hand, lines);
            for (const ScoreLineRow& row : table.Rows(ScoreGroup::Circumstances)) {
                if (row.kind == ScoreKind::CallingFirstHand && row.when.value.Evaluate(context) && row.doubles.value.Evaluate(context) > 0) {
                    return true;
                }
            }
            return false;
        }

        /// Calls `report(group, row, context)` for each row of the groups in their order, the context made of `hand` and otherwise of
        /// the default facts.
        template <typename TReport>
        void ForEachRow(const RuleSet& rules, const ScoreRuleTable& table, const ScoreHandFacts& hand, const TReport& report) {
            const ScoreLinesFacts lines;
            const ScoreSetFacts set;
            const ScoreReadingFacts reading;
            const ScoreTileFacts& tile = ScoreTileFactsOf(Tile{});
            const auto contextOf = [&](ScoreGroup group) {
                switch (ScoreScopeOf(group)) {
                    case ScoreScope::Set:
                        return MakeScoreSetContext(rules, hand, lines, set);
                    case ScoreScope::Pair:
                        return MakeScorePairContext(rules, hand, tile);
                    case ScoreScope::Bonus:
                        return MakeScoreBonusContext(rules, hand, lines, tile);
                    case ScoreScope::Shape:
                        return MakeScoreShapeContext(rules, hand, lines, reading);
                    default:
                        return MakeScoreHandContext(rules, hand, lines);
                }
            };
            for (const ScoreGroup group : EnumUtils<ScoreGroup>::Values()) {
                const Context context = contextOf(group);
                for (const ScoreLineRow& row : table.Rows(group)) {
                    report(group, row, context);
                }
            }
        }

        int DoublesOfRow(const ScoreLineRow& row, const Context& context) noexcept {
            return eastl::clamp(row.doubles.value.Evaluate(context), 0, kMaxRuleDoubles);
        }

        bool IsOneSuitLine(const ScoreLine& line) noexcept {
            return line.kind == ScoreKind::OneSuitWithHonours || line.kind == ScoreKind::OneSuitNoHonours;
        }

        /// The typical hand of `OneSuitPayoffsOf`, won by a discard.
        ScoreInput TypicalOneSuitHand(const RuleSet& rules) {
            ScoreInput input;
            input.seatWind = Wind::South;
            input.roundWind = Wind::East;
            input.limit = AssumedLimit(rules);
            input.rules = rules;

            const Tile north = Tile::FromWind(static_cast<int>(Wind::North));
            Meld pung;
            pung.kind = MeldKind::Pung;
            pung.first = north;
            pung.fromDiscard = true;
            pung.claimed = north;
            input.hand.melds.push_back(pung);

            for (int rank = 1; rank <= kRanksPerSuit; ++rank) {
                input.hand.AddConcealed(Tile::Suited(TileSuit::Bamboo, rank));
            }
            input.hand.AddConcealed(Tile::Suited(TileSuit::Bamboo, 5));
            input.hand.AddConcealed(Tile::Suited(TileSuit::Bamboo, 5));

            input.won = true;
            input.result.kind = ResultKind::Win;
            input.result.source = WinSource::Discard;
            input.result.winningTile = Tile::Suited(TileSuit::Bamboo, 6);
            return input;
        }

    }  // namespace

    ValueTiles ValueTilesOf(const RuleSet& rules, Wind seatWind, Wind roundWind) noexcept {
        ValueTiles values;
        AskOpenPungs(rules, seatWind, roundWind, 0, kKindCount, [&values](Tile tile, ScoreKind) { values.Add(tile); });
        return values;
    }

    bool IsValueTile(Tile tile, Wind seatWind, Wind roundWind, const RuleSet& rules) noexcept {
        bool doubled = false;
        if (tile.IsPlayable()) {
            AskOpenPungs(rules, seatWind, roundWind, tile.Id(), static_cast<uint8_t>(tile.Id() + 1), [&doubled](Tile, ScoreKind) { doubled = true; });
        }
        return doubled;
    }

    WindDoubles WindDoublesOf(const RuleSet& rules, Wind seatWind, Wind roundWind) noexcept {
        WindDoubles winds;
        AskOpenPungs(rules, seatWind, roundWind, kFirstWindId, kFirstDragonId, [&winds](Tile tile, ScoreKind kind) {
            if (kind == ScoreKind::OwnWindSet) {
                winds.seat.Add(tile);
            } else if (kind == ScoreKind::RoundWindSet) {
                winds.round.Add(tile);
            }
        });
        return winds;
    }

    int SetPointsOf(const RuleSet& rules, MeldKind kind, bool concealed, Tile tile) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return 0;
        }
        const ScoreHandFacts hand;
        const ScoreLinesFacts lines;
        ScoreSetFacts set;
        set.kind = kind;
        set.concealed = concealed;
        set.first = ScoreTileFactsOf(tile);
        const Context context = MakeScoreSetContext(rules, hand, lines, set);
        int points = 0;
        for (const ScoreLineRow& row : table->Rows(ScoreGroup::SetPoints)) {
            if (row.when.value.Evaluate(context)) {
                points = AddSaturating(points, ClampLinePoints(row.points.value.Evaluate(context)));
            }
        }
        return points;
    }

    bool IsLimitHandOn(const LimitHandRules& on, ScoreKind kind) noexcept {
        switch (kind) {
            case ScoreKind::ConcealedPungsOneSuit:
                return on.concealedPungsOneSuit;
            case ScoreKind::HonoursOnly:
                return on.honoursOnly;
            case ScoreKind::TerminalsOnly:
                return on.terminalsOnly;
            case ScoreKind::AllGreen:
                return on.allGreen;
            case ScoreKind::SevenPairsHonours:
                return on.sevenPairsHonours;
            case ScoreKind::SevenPairsOneSuit:
                return on.sevenPairsOneSuit;
            case ScoreKind::BigThreeDragons:
                return on.bigThreeDragons;
            case ScoreKind::BigFourWinds:
                return on.bigFourWinds;
            case ScoreKind::FourKongs:
                return on.fourKongs;
            case ScoreKind::ThirteenOrphans:
                return on.thirteenOrphans;
            case ScoreKind::LastTileOneDot:
                return on.lastTileOneDot;
            case ScoreKind::LooseTileFiveDots:
                return on.looseTileFiveDots;
            default:
                return false;
        }
    }

    Vector<FanRow> FanRowsOf(const RuleSet& rules, int limit) {
        Vector<FanRow> rows;
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return rows;
        }
        const ScoreHandFacts hand;
        ForEachRow(rules, *table, hand, [&rows](ScoreGroup group, const ScoreLineRow& row, const Context& context) {
            if (const int fan = DoublesOfRow(row, context); fan > 0) {
                rows.push_back({group, row.kind, false, fan});
            }
        });
        const ScoreLinesFacts lines;
        // The limit rows read the cap of the totals the way `ScoreSeat` does.
        ScoreTotalFacts total;
        total.limit = limit;
        const int cap = RoundDownTo(eastl::clamp(table->totals.cap.value.Evaluate(MakeScoreTotalsContext(rules, total)), 0, LimitCap(limit, rules.rounding)), rules.rounding);
        total.cap = cap;
        const Context limits = MakeScoreLimitContext(rules, hand, total);
        for (const ScoreLimitRow& row : table->limits) {
            const int score = RoundDownTo(eastl::clamp(row.score.value.Evaluate(limits), 0, cap), rules.rounding);
            if (score > 0 && IsLimitHandOn(rules.limitHands, row.kind)) {
                rows.push_back({ScoreGroup::Shape, row.kind, true, FanOfScore(rules, limit, score)});
            }
        }
        return rows;
    }

    Vector<YakuRow> YakuOf(const RuleSet& rules) {
        Vector<YakuRow> yaku;
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return yaku;
        }
        const ScoreHandFacts closed;
        ForEachRow(rules, *table, closed, [&yaku](ScoreGroup, const ScoreLineRow& row, const Context& context) { yaku.push_back({row.kind, DoublesOfRow(row, context), 0}); });
        ScoreHandFacts open;
        open.openMelds = 1;
        size_t next = 0;
        ForEachRow(rules, *table, open, [&yaku, &next](ScoreGroup, const ScoreLineRow& row, const Context& context) { yaku[next++].open = DoublesOfRow(row, context); });
        yaku.erase(eastl::remove_if(yaku.begin(), yaku.end(), [](const YakuRow& row) { return row.closed == 0; }), yaku.end());
        return yaku;
    }

    Vector<ScoreKind> LimitRowsOf(const RuleSet& rules) {
        Vector<ScoreKind> kinds;
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return kinds;
        }
        for (const ScoreLimitRow& row : table->limits) {
            const bool switched = row.kind >= ScoreKind::ConcealedPungsOneSuit && row.kind <= ScoreKind::LooseTileFiveDots;
            if (!switched || IsLimitHandOn(rules.limitHands, row.kind)) {
                kinds.push_back(row.kind);
            }
        }
        return kinds;
    }

    bool CountsUraDora(const RuleSet& rules) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return false;
        }
        ScoreHandFacts hand;
        hand.won = true;
        hand.callingDeclared = true;
        hand.uraDora = 1;
        bool counts = false;
        ForEachRow(rules, *table, hand,
                   [&counts](ScoreGroup, const ScoreLineRow& row, const Context& context) { counts = counts || (row.kind == ScoreKind::UraDora && DoublesOfRow(row, context) > 0); });
        return counts;
    }

    DoraIndicators RevealedUraIndicators(const HandModel& hand) noexcept {
        const Optional<HandResult>& result = hand.Result();
        if (hand.GetPhase() != Phase::Finished || !result || result->kind != ResultKind::Win) {
            return {};
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            if ((result->winner == seat || result->alsoWon[seat]) && hand.GetHand(seat).callingDeclared) {
                return CountsUraDora(hand.GetSettings().rules) ? hand.UraIndicators() : DoraIndicators{};
            }
        }
        return {};
    }

    Tile ShownKongTile(const HandModel& hand, const HandMove& move) noexcept {
        if (move.kind != MoveKind::ConcealedKong || !hand.GetSettings().rules.shownConcealedKong || !IsSeat(move.seat)) {
            return {};
        }
        const Vector<Meld>& melds = hand.GetHand(move.seat).melds;
        return move.meld >= 0 && move.meld < static_cast<int>(melds.size()) ? melds[static_cast<size_t>(move.meld)].first : Tile{};
    }

    int LinePointsOf(const RuleSet& rules, ScoreKind kind) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return 0;
        }
        int points = 0;
        const ScoreHandFacts hand;
        ForEachRow(rules, *table, hand, [kind, &points](ScoreGroup, const ScoreLineRow& row, const Context& context) {
            if (row.kind == kind && points == 0) {
                points = ClampLinePoints(row.points.value.Evaluate(context));
            }
        });
        return points;
    }

    Vector<LimitTier> LimitTiersOf(const RuleSet& rules, int limit) {
        Vector<LimitTier> tiers;
        // More fu than any hand has: the limits start where this many and the fewest come to the same
        constexpr int kManyFu = kMaxRulePoints;
        for (int han = 1; han <= kMostFan; ++han) {
            const int base = TotalsOf(rules.points.win, han, limit, rules).score;
            if (tiers.empty() && (base == 0 || base != TotalsOf(kManyFu, han, limit, rules).score)) {
                continue;
            }
            if (tiers.empty() || base != tiers.back().base) {
                tiers.push_back({han, base});
            }
        }
        return tiers;
    }

    int MinimumFanOf(const RuleSet& rules, int limit) noexcept {
        return AsksMinimum(rules) ? FanOfScore(rules, limit, rules.play.minimumScore) : 0;
    }

    Optional<PaymentMultiples> PaymentMultiplesOf(const RuleSet& rules, int limit) {
        if (ScoreUnitOf(rules) != ScoreUnit::Fan) {
            return std::nullopt;
        }
        // A winner whose share is a known number of points; East's factor is taken out so that no seat's payment is scaled
        constexpr Seat kWinner = 1;
        constexpr Seat kDiscarder = 2;
        RuleSet plain = rules;
        plain.eastPaymentFactor = 1;
        const int value = TotalsOf(0, eastl::max(MinimumFanOf(rules, limit), 1), limit, rules).score;
        if (value <= 0) {
            return std::nullopt;
        }
        SeatScores scores{};
        scores[kWinner] = value;
        HandEnding end;
        end.winner = kWinner;
        end.east = 0;
        end.from = kWinner;
        end.source = WinSource::SelfDraw;
        const SeatScores selfDraw = Settle(scores, end, plain);
        end.from = kDiscarder;
        end.source = WinSource::Discard;
        const SeatScores discard = Settle(scores, end, plain);
        PaymentMultiples multiples;
        const auto whole = [value](int paid, int& out) {
            out = -paid / value;
            return -paid % value == 0;
        };
        // East is seat 0, so seat 0 is one of the other seats and seat 2 the discarder
        if (!whole(selfDraw[0], multiples.selfDraw) || !whole(discard[kDiscarder], multiples.discarder) || !whole(discard[0], multiples.discardOthers)) {
            return std::nullopt;
        }
        return multiples;
    }

    int CapFanOf(const RuleSet& rules, int limit) noexcept {
        const int most = TotalsOf(0, kMostFan, limit, rules).score;
        for (int fan = 0; fan < kMostFan; ++fan) {
            if (TotalsOf(0, fan, limit, rules).score == most) {
                return fan;
            }
        }
        return kMostFan;
    }

    int FanOfScore(const RuleSet& rules, int limit, int score) noexcept {
        for (int fan = 0; fan < kMostFan; ++fan) {
            if (TotalsOf(0, fan, limit, rules).score >= score) {
                return fan;
            }
        }
        return CapFanOf(rules, limit);
    }

    CallingName CallingNameOf(const RuleSet& rules) noexcept {
        return rules.callingStake > 0 ? CallingName::Riichi : CallingName::ReadyHand;
    }

    bool IsCallingOptional(const RuleSet& rules) noexcept {
        for (const WinSource source : EnumUtils<WinSource>::Values()) {
            if (!MaySeatWin(rules, false, source)) {
                return false;
            }
        }
        return true;
    }

    bool MayWinUndeclared(const RuleSet& rules) noexcept {
        for (const WinSource source : EnumUtils<WinSource>::Values()) {
            if (MaySeatWin(rules, false, source)) {
                return true;
            }
        }
        return false;
    }

    bool DeclarationPays(const RuleSet& rules, Wind seatWind, Wind roundWind, int discardCount) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        return table != nullptr && (!IsCallingOptional(rules) || DoublesDeclaration(rules, *table, seatWind, roundWind, discardCount));
    }

    bool MaySeatWin(const RuleSet& rules, bool callingDeclared, WinSource source) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return false;
        }
        ScoreCallFacts call;
        call.callingDeclared = callingDeclared;
        call.source = source;
        return table->win.may.value.Evaluate(MakeScoreMayWinContext(rules, call));
    }

    bool AsksMinimum(const RuleSet& rules) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        return table != nullptr && table->win.minimumAsked.value.Evaluate(MakeScoreMinimumAskedContext(rules));
    }

    bool ReachesMinimum(const RuleSet& rules, const ScoreBreakdown& win) noexcept {
        const ScoreRuleTable* table = ScoreTableOf(rules);
        if (table == nullptr) {
            return false;
        }
        if (!AsksMinimum(rules)) {
            return true;
        }
        ScoreScoredFacts scored;
        scored.points = win.points;
        scored.doubles = win.doubles;
        scored.score = win.score;
        return table->win.minimumMet.value.Evaluate(MakeScoreMinimumMetContext(rules, scored));
    }

    OneSuitPayoffs OneSuitPayoffsOf(const RuleSet& rules) {
        OneSuitPayoffs payoffs;
        const ScoreInput input = TypicalOneSuitHand(rules);
        const ScoreBreakdown with = ScoreSeat(input);
        // The twin: the same hand scored as it is, less what the one-suit lines gave.
        ScoreBreakdown without = with;
        for (const ScoreLine& line : with.lines) {
            if (IsOneSuitLine(line)) {
                without.points -= line.points;
                without.doubles -= line.doubles;
            }
        }
        const ScoreTotals totals = TotalsOf(without.points, without.doubles, input.limit, rules);
        without.raw = totals.raw;
        without.score = totals.score;

        payoffs.withLineWins = with.won && ReachesMinimum(rules, with);
        payoffs.withoutLineWins = with.won && ReachesMinimum(rules, without);
        payoffs.withLine = WinPayoff(with.score, false, WinSource::Discard, rules);
        payoffs.withoutLine = WinPayoff(without.score, false, WinSource::Discard, rules);
        return payoffs;
    }

    bool OneSuitPayoffs::PaysAtLeast(int minPermille) const noexcept {
        if (!withLineWins || withLine <= withoutLine) {
            return false;
        }
        return !withoutLineWins || withLine * kPermilleBase >= static_cast<int64_t>(minPermille) * withoutLine;
    }

    bool OneSuitPaysAtLeast(const RuleSet& rules, int minPermille) {
        return OneSuitPayoffsOf(rules).PaysAtLeast(minPermille);
    }

    bool MayChow(const RuleSet& rules, bool fromPrevious) noexcept {
        return AskClaim(rules, &ScoreClaimFormulas::chow, fromPrevious);
    }

    bool MayRobKong(const RuleSet& rules, bool fromPrevious) noexcept {
        return AskClaim(rules, &ScoreClaimFormulas::robKong, fromPrevious);
    }

    bool HasChows(const RuleSet& rules) noexcept {
        return MayChow(rules, true) || MayChow(rules, false);
    }

    bool HasKongRobbing(const RuleSet& rules) noexcept {
        return MayRobKong(rules, true) || MayRobKong(rules, false);
    }

}  // namespace BECore::Mahjong
