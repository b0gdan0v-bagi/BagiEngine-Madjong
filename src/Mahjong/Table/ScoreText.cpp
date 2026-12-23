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

        String WinSummary(const UIStrings& strings, const ScoreBreakdown& breakdown, const HandResult& result, const MahjongSettings& settings) {
            const String tile = TileName(strings, result.winningTile);
            const String score = Format("{}", breakdown.score);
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

    Vector<Tile> WinningTilesOf(const HandResult& result, const PlayerHand* hand) {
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
        bool skipped = !result.winningTile.IsValid();  // the winning tile has its own place at the end: leave one copy out here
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
                                const MahjongSettings& settings) {
        ScoreTable table;
        const ScoreUnit unit = ScoreUnitOf(settings.rules);
        const SeatWinds winds = MakeSeatWinds(settlement.east);
        const bool won = settlement.kind == ResultKind::Win && IsSeat(settlement.winner);
        for (size_t column = 0; column < kColumnKeys.size(); ++column) {
            table.columns[column] = Tr(strings, kColumnKeys[column]);
        }
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            ScoreRow& row = table.rows[seat];
            row.name = SeatLabel(strings, seat, who);
            row.wind = WindLetter(strings, winds[seat]);
            row.total = Format("{}", totalsAfter[seat]);
            if (won) {
                // Under a table in fan only the winner's number is a score: a loser's is its standing sets, which no payment reads
                row.hand = unit == ScoreUnit::Fan && seat != settlement.winner ? String(kNoCell) : Format("{}", settlement.scores[seat]);
                row.change = Format("{:+}", settlement.deltas[seat]);
            } else {
                row.hand = kNoCell;
                row.change = kNoCell;
            }
        }
        if (!won) {
            table.headline = Tr(strings, "handover.drawn");
            table.summary = Tr(strings, "handover.noPayments");
            return table;
        }
        table.winner = settlement.winner;
        table.winningTiles = WinningTilesOf(result, winnerHand);
        table.headline = WinHeadline(strings, settlement, result, who);
        const ScoreBreakdown& breakdown = settlement.breakdowns[settlement.winner];
        table.summary = WinSummary(strings, breakdown, result, settings);
        const int count = static_cast<int>(breakdown.lines.size());
        const int shown = count > kMaxScoreLines ? kMaxScoreLines - 1 : count;
        for (int i = 0; i < shown; ++i) {
            table.lines.push_back(ScoreLineText(strings, breakdown.lines[i], breakdown.limitHand.has_value(), unit));
        }
        if (shown < count) {
            table.lines.push_back(Tr(strings, "handover.more", {{"n", Format("{}", count - shown)}}));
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
