#include "ScoreText.h"

#include <EASTL/algorithm.h>
#include <Mahjong/Game/HandShape.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/SeatName.h>

namespace BECore::Mahjong {

    namespace {

        constexpr Array<StringView, kDragonCount> kDragonKeys{"tile.dragon.Red", "tile.dragon.White", "tile.dragon.Green"};

        /// Lines about a set or a pair: "Pung of 5 Dots".
        bool NamesItsTileWithOf(ScoreKind kind) noexcept {
            return kind == ScoreKind::Pung || kind == ScoreKind::Kong || kind == ScoreKind::Pair;
        }

        /// Lines about one tile that read better with the tile in brackets: "Bonus tile (Flower 1)".
        bool NamesItsTileInBrackets(ScoreKind kind) noexcept {
            switch (kind) {
                case ScoreKind::Bonus:
                case ScoreKind::DragonSet:
                case ScoreKind::OwnWindSet:
                case ScoreKind::RoundWindSet:
                case ScoreKind::OwnBonus:
                case ScoreKind::RoundBonus:
                    return true;
                default:
                    return false;
            }
        }

        constexpr StringView kNoCell = "-";

        /// The fu seven pairs have as a whole, which the totals of a table in han do not round.
        constexpr int kSevenPairsFu = 25;

        /// The headline of a tie, by the number of the seats that share the first place, from two on: a whole sentence each.
        constexpr Array<StringView, kSeatCount - 1> kTiedKeys{"matchover.tied2", "matchover.tied3", "matchover.tied4"};

        constexpr Array<StringView, 5> kColumnKeys{"handover.col.seat", "handover.col.wind", "handover.col.hand", "handover.col.change", "handover.col.total"};

        /// 2^doubles, kept inside a 64-bit number; the clamp only matters for made-up input (a real score saturates at INT_MAX first).
        int64_t Multiplier(int doubles) noexcept {
            constexpr int kMostDoubles = 40;
            return int64_t{1} << eastl::clamp(doubles, 0, kMostDoubles);
        }

        String WinHeadline(const UIStrings& strings, const HandSettlement& settlement, const HandResult& result, const SeatWho& who) {
            const SeatWinds winds = MakeSeatWinds(settlement.east);
            const auto label = [&](Seat seat) { return SeatLabel(strings, seat, winds[seat], who); };
            const String winner = label(settlement.winner);
            const bool knowsFrom = IsSeat(result.from);
            const FixedVector<Seat, kSeatCount> winners = WinnersOf(settlement);
            if (winners.size() > 1 && knowsFrom) {
                // Without the winds, which the rows show: two winners and the giver do not fit the plate with them
                String names = SeatLabel(strings, winners.front(), who);
                for (size_t i = 1; i < winners.size(); ++i) {
                    names = Format("{}, {}", names, SeatLabel(strings, winners[i], who));
                }
                const StringView key = result.source == WinSource::RobbedKong ? StringView("handover.win.robbedKongSeveral") : StringView("handover.win.discardSeveral");
                return Tr(strings, key, {{"winners", names}, {"from", SeatLabel(strings, result.from, who)}});
            }
            switch (result.source) {
                case WinSource::SelfDraw:
                    return Tr(strings, "handover.win.selfDraw", {{"winner", winner}});
                case WinSource::Discard:
                    return knowsFrom ? Tr(strings, "handover.win.discard", {{"winner", winner}, {"from", label(result.from)}}) : Tr(strings, "handover.win.discardUnknown", {{"winner", winner}});
                case WinSource::RobbedKong:
                    return knowsFrom ? Tr(strings, "handover.win.robbedKong", {{"winner", winner}, {"from", label(result.from)}}) : Tr(strings, "handover.win.robbedKongUnknown", {{"winner", winner}});
            }
            return winner;
        }

        /// What the hand alone pays a seat that won it: no stake and no honba, and all of it whoever is liable.
        int HandPointsOf(const HandSettlement& settlement, const HandResult& result, Seat winner, const RuleSet& rules) {
            return Settle(settlement.scores, {.winner = winner, .east = settlement.east, .from = result.from, .source = result.source}, rules)[winner];
        }

        /// The name of the limit a hand of `base` points reaches in a table in han; none below the first.
        Optional<String> LimitNameOf(const UIStrings& strings, int base, const MahjongSettings& settings) {
            const Vector<LimitTier> tiers = LimitTiersOf(settings.rules, settings.limit);
            const auto above = eastl::find_if(tiers.begin(), tiers.end(), [base](const LimitTier& tier) { return tier.base > base; });
            if (above == tiers.begin()) {
                return std::nullopt;
            }
            // Only yakuman add up past the last limit
            if (above == tiers.end() && base >= 2 * tiers.back().base) {
                return Tr(strings, "score.tier.multipleYakuman", {{"n", Format("{}", base / tiers.back().base)}});
            }
            return LimitTierName(strings, static_cast<size_t>(above - tiers.begin()) - 1);
        }

        String HanSummary(const UIStrings& strings, const ScoreBreakdown& breakdown, StringView tile, int won, const MahjongSettings& settings) {
            const String points = Format("{}", won);
            const Optional<String> limit = LimitNameOf(strings, breakdown.score, settings);
            if (breakdown.limitHand) {
                return Tr(strings, "handover.summary.yakuman", {{"tile", tile}, {"limit", limit.value_or(String())}, {"points", points}});
            }
            const String han = Format("{}", breakdown.doubles);
            if (limit) {
                return Tr(strings, "handover.summary.hanLimit", {{"tile", tile}, {"han", han}, {"limit", *limit}, {"points", points}});
            }
            const int fu = breakdown.points == kSevenPairsFu ? breakdown.points : (breakdown.points + kFuStep - 1) / kFuStep * kFuStep;
            return Tr(strings, "handover.summary.han", {{"tile", tile}, {"han", han}, {"fu", Format("{}", fu)}, {"points", points}});
        }

        /// The winner's sum and the winning tile; `won`: what the hand alone pays it, read by a table in han only.
        String WinSummary(const UIStrings& strings, const ScoreBreakdown& breakdown, const HandResult& result, int won, const MahjongSettings& settings) {
            const String tile = TileName(strings, result.winningTile);
            const String score = Format("{}", breakdown.score);
            if (ScoreUnitOf(settings.rules) == ScoreUnit::Han) {
                return HanSummary(strings, breakdown, tile, won, settings);
            }
            if (ScoreUnitOf(settings.rules) == ScoreUnit::Fan) {
                if (breakdown.limitHand) {
                    return Tr(strings, "handover.summary.fanLimit", {{"tile", tile}, {"fan", Format("{}", FanOfScore(settings.rules, settings.limit, breakdown.score))}, {"score", score}});
                }
                const int cap = CapFanOf(settings.rules, settings.limit);
                if (breakdown.doubles > cap) {
                    return Tr(strings, "handover.summary.fanCap", {{"tile", tile}, {"fan", Format("{}", breakdown.doubles)}, {"cap", Format("{}", cap)}, {"score", score}});
                }
                return Tr(strings, "handover.summary.fan", {{"tile", tile}, {"fan", Format("{}", breakdown.doubles)}, {"score", score}});
            }
            if (breakdown.limitHand) {
                return Tr(strings, "handover.summary.limit", {{"tile", tile}, {"score", score}});
            }
            const String points = Format("{}", breakdown.points);
            if (breakdown.doubles > 0) {
                const String multiplier = Format("{}", Multiplier(breakdown.doubles));
                const String raw = Format("{}", breakdown.raw);
                return Tr(strings, "handover.summary.doubles", {{"tile", tile}, {"points", points}, {"multiplier", multiplier}, {"raw", raw}, {"score", score}});
            }
            return Tr(strings, "handover.summary.plain", {{"tile", tile}, {"points", points}, {"score", score}});
        }

        /// The kind of a drawn hand; nagashi mangan by the seats it pays.
        String DrawnHeadline(const UIStrings& strings, const HandSettlement& settlement, const SeatWho& who) {
            String nagashi;
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                if (settlement.nagashi[seat]) {
                    const String name = SeatLabel(strings, seat, who);
                    nagashi = nagashi.empty() ? name : Format("{}, {}", nagashi, name);
                }
            }
            if (!nagashi.empty()) {
                return Tr(strings, "handover.drawn.nagashi", {{"names", nagashi}});
            }
            if (settlement.draw == DrawnKind::Exhaustive) {
                return Tr(strings, "handover.drawn");
            }
            return Tr(strings, Format("handover.drawn.{}", EnumUtils<DrawnKind>::ToString(settlement.draw)).c_str());
        }

        /// What a drawn hand moved points for.
        String DrawnSummary(const UIStrings& strings, const HandSettlement& settlement, const RuleSet& rules) {
            if (eastl::all_of(settlement.deltas.begin(), settlement.deltas.end(), [](int delta) { return delta == 0; })) {
                return Tr(strings, "handover.noPayments");
            }
            if (eastl::find(settlement.nagashi.begin(), settlement.nagashi.end(), true) != settlement.nagashi.end()) {
                return Tr(strings, "handover.payments.nagashi");
            }
            const auto waiting = eastl::count(settlement.waiting.begin(), settlement.waiting.end(), true);
            if (rules.drawPool > 0 && waiting > 0 && waiting < kSeatCount) {
                return Tr(strings, "handover.payments.tenpai");
            }
            return Tr(strings, "handover.payments.bets");
        }

    }  // namespace

    String TileName(const UIStrings& strings, Tile tile) {
        if (!tile.IsValid()) {
            return Tr(strings, "tile.none");
        }
        if (tile.IsSuit()) {
            const String rank = Format("{}", tile.Rank());
            const String suit = Tr(strings, Format("suit.{}", EnumUtils<TileSuit>::ToString(tile.Suit())).c_str());
            return Tr(strings, "tile.suit", {{"rank", rank}, {"suit", suit}});
        }
        if (tile.IsWind()) {
            return Tr(strings, "tile.wind", {{"wind", WindName(strings, static_cast<Wind>(tile.Id() - kFirstWindId))}});
        }
        if (tile.IsDragon()) {
            return Tr(strings, kDragonKeys[tile.Id() - kFirstDragonId]);
        }
        if (tile.Id() < kFirstSeasonId) {
            const String number = Format("{}", tile.Id() - kFirstFlowerId + 1);
            return Tr(strings, "tile.flower", {{"n", number}});
        }
        const String number = Format("{}", tile.Id() - kFirstSeasonId + 1);
        return Tr(strings, "tile.season", {{"n", number}});
    }

    String LimitTierName(const UIStrings& strings, size_t tier) {
        static constexpr const char* kKeys[] = {"score.tier.mangan", "score.tier.haneman", "score.tier.baiman", "score.tier.sanbaiman", "score.tier.yakuman"};
        return Tr(strings, kKeys[eastl::min(tier, std::size(kKeys) - 1)]);
    }

    String ScoreKindName(const UIStrings& strings, ScoreKind kind) {
        return Tr(strings, Format("score.kind.{}", EnumUtils<ScoreKind>::ToString(kind)).c_str());
    }

    String ScoreLineText(const UIStrings& strings, const ScoreLine& line, bool isLimit, ScoreUnit unit) {
        const String name = ScoreKindName(strings, line.kind);
        if (isLimit) {
            return Tr(strings, "score.limit", {{"name", name}});
        }
        String text = name;
        if (line.tile.IsValid() && NamesItsTileWithOf(line.kind)) {
            text = Tr(strings, "score.of", {{"name", name}, {"tile", TileName(strings, line.tile)}});
        } else if (line.tile.IsValid() && NamesItsTileInBrackets(line.kind)) {
            text = Tr(strings, "score.bracket", {{"name", name}, {"tile", TileName(strings, line.tile)}});
        }
        if (unit == ScoreUnit::Fan && line.doubles > 0) {
            return Tr(strings, "score.fan", {{"name", text}, {"fan", Format("{}", line.doubles)}});
        }
        if (unit == ScoreUnit::Han && line.doubles > 0) {
            return Tr(strings, "score.han", {{"name", text}, {"han", Format("{}", line.doubles)}});
        }
        if (line.doubles > 0) {
            const String multiplier = Format("{}", Multiplier(line.doubles));
            return Tr(strings, "score.doubles", {{"name", text}, {"multiplier", multiplier}});
        }
        const String points = Format("{}", line.points);
        return Tr(strings, "score.points", {{"name", text}, {"points", points}});
    }

    FixedVector<Seat, kSeatCount> WinnersOf(const HandSettlement& settlement) {
        FixedVector<Seat, kSeatCount> winners;
        if (settlement.kind != ResultKind::Win || !IsSeat(settlement.winner)) {
            return winners;
        }
        winners.push_back(settlement.winner);
        for (Seat seat = NextSeat(settlement.winner); seat != settlement.winner; seat = NextSeat(seat)) {
            if (settlement.alsoWon[seat]) {
                winners.push_back(seat);
            }
        }
        return winners;
    }

    Vector<Tile> WinningTilesOf(const HandResult& result, const PlayerHand* hand, bool holdsWinningTile) {
        Vector<Tile> tiles;
        if (hand == nullptr) {
            if (result.winningTile.IsValid()) {
                tiles.push_back(result.winningTile);
            }
            return tiles;
        }
        tiles.reserve(kMaxWinningTiles);
        for (const Meld& meld : hand->melds) {
            const int count = MeldTileCount(meld.kind);
            for (int part = 0; part < count; ++part) {
                if (const Tile tile = MeldTileAt(meld, part); tile.IsValid()) {
                    tiles.push_back(tile);
                }
            }
        }
        // The winning tile has its own place at the end: a hand that holds it leaves one copy out here
        bool skipped = !holdsWinningTile || !result.winningTile.IsValid();
        for (const Tile tile : hand->concealed) {
            if (!tile.IsValid()) {
                continue;
            }
            if (!skipped && tile == result.winningTile) {
                skipped = true;
                continue;
            }
            tiles.push_back(tile);
        }
        if (result.winningTile.IsValid()) {
            tiles.push_back(result.winningTile);
        }
        if (tiles.size() > static_cast<size_t>(kMaxWinningTiles)) {
            tiles.resize(kMaxWinningTiles);
        }
        return tiles;
    }

    ScoreTable FormatScoreTable(const UIStrings& strings, const HandSettlement& settlement, const HandResult& result, const SeatScores& totalsAfter, const SeatWho& who, const PlayerHand* winnerHand,
                                const MahjongSettings& settings, Seat shown) {
        ScoreTable table;
        const ScoreUnit unit = ScoreUnitOf(settings.rules);
        const SeatWinds winds = MakeSeatWinds(settlement.east);
        const bool won = settlement.kind == ResultKind::Win && IsSeat(settlement.winner);
        for (size_t column = 0; column < kColumnKeys.size(); ++column) {
            table.columns[column] = Tr(strings, kColumnKeys[column]);
        }
        const bool drawnChanged = eastl::find(settlement.waiting.begin(), settlement.waiting.end(), true) != settlement.waiting.end() ||
                                  eastl::any_of(settlement.deltas.begin(), settlement.deltas.end(), [](int delta) { return delta != 0; });
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            ScoreRow& row = table.rows[seat];
            row.name = SeatLabel(strings, seat, who);
            row.wind = WindLetter(strings, winds[seat]);
            row.total = Format("{}", totalsAfter[seat]);
            if (!won) {
                row.hand = settlement.waiting[seat] ? Tr(strings, "handover.waits") : String(kNoCell);
                row.change = drawnChanged ? Format("{:+}", settlement.deltas[seat]) : String(kNoCell);
                continue;
            }
            row.change = Format("{:+}", settlement.deltas[seat]);
            // Only a table in points settles by every seat's number: elsewhere a loser's is its standing sets, which no payment reads
            if (unit != ScoreUnit::Points && seat != settlement.winner && !settlement.alsoWon[seat]) {
                row.hand = kNoCell;
            } else if (unit == ScoreUnit::Han) {
                row.hand = Format("{}", HandPointsOf(settlement, result, seat, settings.rules));
            } else {
                row.hand = Format("{}", settlement.scores[seat]);
            }
        }
        if (!won) {
            table.headline = DrawnHeadline(strings, settlement, who);
            table.summary = DrawnSummary(strings, settlement, settings.rules);
            return table;
        }
        table.winner = IsSeat(shown) ? shown : settlement.winner;
        table.winningTiles = WinningTilesOf(result, winnerHand, table.winner == settlement.winner);
        table.headline = WinHeadline(strings, settlement, result, who);
        const ScoreBreakdown& breakdown = settlement.breakdowns[table.winner];
        const int points = unit == ScoreUnit::Han ? HandPointsOf(settlement, result, table.winner, settings.rules) : 0;
        table.summary = WinSummary(strings, breakdown, result, points, settings);
        const int count = static_cast<int>(breakdown.lines.size());
        const int listed = count > kMaxScoreLines ? kMaxScoreLines - 1 : count;
        for (int i = 0; i < listed; ++i) {
            table.lines.push_back(ScoreLineText(strings, breakdown.lines[i], breakdown.limitHand.has_value(), unit));
        }
        if (listed < count) {
            table.lines.push_back(Tr(strings, "handover.more", {{"n", Format("{}", count - listed)}}));
        }
        return table;
    }

    StandingsTable FormatStandings(const UIStrings& strings, const Match& match, const SeatWho& who) {
        StandingsTable table;
        const Array<Seat, kSeatCount> order = match.Standings();
        const SeatScores& scores = match.Scores();
        // No wind in the name: the match is over and the wind would name the next deal
        int place = 1;
        int tied = 0;
        for (int i = 0; i < kSeatCount; ++i) {
            if (i > 0 && scores[order[i]] != scores[order[i - 1]]) {
                place = i + 1;
            }
            StandingRow& row = table.rows[i];
            row.place = place;
            row.name = SeatLabel(strings, order[i], who);
            row.score = Format("{}", scores[order[i]]);
            row.first = scores[order[i]] == scores[order[0]];
            tied += row.first ? 1 : 0;
        }
        if (tied == 1) {
            table.headline = Tr(strings, "matchover.wins", {{"winner", SeatLabel(strings, order[0], who)}});
        } else {
            static_assert(kSeatCount == 4, "a placeholder per seat");
            const WordArg names[] = {{"first", table.rows[0].name}, {"second", table.rows[1].name}, {"third", table.rows[2].name}, {"fourth", table.rows[3].name}};
            table.headline = Tr(strings, kTiedKeys[tied - 2], Span<const WordArg>(names, static_cast<size_t>(tied)));
        }
        return table;
    }

    String FormatRulesInForce(const UIStrings& strings, const MahjongSettings& settings) {
        return Tr(strings, "endscreen.rules", {{"preset", RulePresetName(strings, RulesNameOf(settings))}});
    }

    String FormatCoachTally(const UIStrings& strings, const CoachTally& hand, const CoachTally& match) {
        return CoachTallyText(strings, hand, match, "coach.tally.hand", "coach.tally.match");
    }

    String CoachTallyText(const UIStrings& strings, const CoachTally& hand, const CoachTally& match, StringView handKey, StringView matchKey) {
        if (match.moves <= 0) {
            return {};
        }
        if (hand.moves <= 0) {
            return Tr(strings, matchKey, {{"agreed", Format("{}", match.agreed)}, {"moves", Format("{}", match.moves)}});
        }
        return Tr(strings, handKey,
                  {{"agreed", Format("{}", hand.agreed)}, {"moves", Format("{}", hand.moves)}, {"matchAgreed", Format("{}", match.agreed)}, {"matchMoves", Format("{}", match.moves)}});
    }

}  // namespace BECore::Mahjong
