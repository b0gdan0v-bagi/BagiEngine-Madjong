#include "RulesTextHan.h"

#include <BECore/Text/Utf8.h>
#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/RuleQuestions.h>
#include <Mahjong/Table/RulesText.h>
#include <Mahjong/Table/ScoreText.h>

namespace BECore::Mahjong {

    namespace {

        /// The yaku and yakuman that only a closed hand has. Their rows say it in `when` or by the shape, which is not read without
        /// a hand; `RulesTextRiichiTest` scores a hand with a claimed set for each.
        bool IsClosedOnly(ScoreKind kind) noexcept {
            switch (kind) {
                case ScoreKind::Riichi:
                case ScoreKind::DoubleRiichi:
                case ScoreKind::Ippatsu:
                case ScoreKind::ConcealedSelfDraw:
                case ScoreKind::Pinfu:
                case ScoreKind::TwinChows:
                case ScoreKind::DoubleTwinChows:
                case ScoreKind::SevenPairs:
                case ScoreKind::ThirteenOrphans:
                case ScoreKind::FourConcealedPungs:
                case ScoreKind::NineGates:
                    return true;
                default:
                    return false;
            }
        }

        /// Appends to `lines` the sentence of `key` naming every one of `names`, on as many lines as their length takes. `args` are
        /// the key's other placeholders.
        void AppendNamed(Vector<String>& lines, const UIStrings& strings, StringView key, const Vector<String>& names, Span<const WordArg> args) {
            const auto lineOf = [&](const String& joined) {
                Vector<WordArg> all(args.begin(), args.end());
                all.push_back({"names", joined});
                return Tr(strings, key, Span<const WordArg>(all.data(), all.size()));
            };
            String joined;
            for (const String& name : names) {
                String longer = joined.empty() ? name : Format("{}, {}", joined, name);
                if (!joined.empty() && Utf8::CountCodePoints(lineOf(longer)) > kRulesMaxLineLength) {
                    lines.push_back(lineOf(joined));
                    longer = name;
                }
                joined = eastl::move(longer);
            }
            if (!joined.empty()) {
                lines.push_back(lineOf(joined));
            }
        }

        /// What the seats pay for a hand of the base points of a limit.
        struct LimitPayments {
            /// What the giver of the tile pays a winner who is not East, and East
            int ron = 0;
            int eastRon = 0;
            /// After a self-draw of another seat than East: what each other such seat pays, and East
            int other = 0;
            int eastPays = 0;
            /// What each seat pays East after its self-draw
            int eastEach = 0;
        };

        LimitPayments PaymentsOf(const RuleSet& rules, int base) {
            constexpr Seat kEast = 0;
            constexpr Seat kWinner = 1;
            constexpr Seat kOther = 2;
            const auto settle = [&rules, base](Seat winner, Seat from) {
                SeatScores scores{};
                scores[winner] = base;
                const WinSource source = from == winner ? WinSource::SelfDraw : WinSource::Discard;
                return Settle(scores, {.winner = winner, .east = kEast, .from = from, .source = source}, rules);
            };
            const SeatScores selfDraw = settle(kWinner, kWinner);
            return {
                .ron = settle(kWinner, kOther)[kWinner],
                .eastRon = settle(kEast, kOther)[kEast],
                .other = -selfDraw[kOther],
                .eastPays = -selfDraw[kEast],
                .eastEach = -settle(kEast, kEast)[kOther],
            };
        }

    }  // namespace

    Vector<String> HanYakuLinesOf(const UIStrings& strings, const MahjongSettings& settings, int firstHan, int lastHan) {
        // What a yaku counts, closed and open; a closed one only has no open count
        const auto countsOf = [](const YakuRow& row) { return MakePair(row.closed, IsClosedOnly(row.kind) ? 0 : row.open); };
        Vector<YakuRow> listed = YakuOf(settings.rules);
        listed.erase(eastl::remove_if(listed.begin(), listed.end(), [&](const YakuRow& row) { return row.closed < firstHan || row.closed > lastHan; }), listed.end());
        Vector<Pair<int, int>> groups;
        for (const YakuRow& row : listed) {
            if (eastl::find(groups.begin(), groups.end(), countsOf(row)) == groups.end()) {
                groups.push_back(countsOf(row));
            }
        }
        eastl::sort(groups.begin(), groups.end());

        Vector<String> lines;
        for (const auto& [closed, open] : groups) {
            Vector<String> names;
            for (const YakuRow& row : listed) {
                if (countsOf(row) == MakePair(closed, open)) {
                    names.push_back(ScoreKindName(strings, row.kind));
                }
            }
            const char* key = open == 0 ? "rules.han.yaku.closedOnly" : (open == closed ? "rules.han.yaku.same" : "rules.han.yaku.openLess");
            const String han = Format("{}", closed);
            const String claimed = Format("{}", open);
            const WordArg args[] = {{"han", han}, {"open", claimed}};
            AppendNamed(lines, strings, key, names, args);
        }
        return lines;
    }

    Vector<String> HanYakumanLines(const UIStrings& strings, const MahjongSettings& settings) {
        Vector<String> any;
        Vector<String> closed;
        for (const ScoreKind kind : LimitRowsOf(settings.rules)) {
            (IsClosedOnly(kind) ? closed : any).push_back(ScoreKindName(strings, kind));
        }
        Vector<String> lines;
        AppendNamed(lines, strings, "rules.han.yakuman.any", any, {});
        AppendNamed(lines, strings, "rules.han.yakuman.closed", closed, {});
        return lines;
    }

    Vector<String> HanFuItems(const UIStrings& strings, const MahjongSettings& settings) {
        const RuleSet& rules = settings.rules;
        Vector<String> items;
        for (const ScoreKind kind : {ScoreKind::Win, ScoreKind::ClosedRon, ScoreKind::WinTileFromWall, ScoreKind::WaitFu, ScoreKind::Pair, ScoreKind::OpenNoFu, ScoreKind::SevenPairs}) {
            // The pair row multiplies by what the pair is, which is nothing without one
            const int fu = kind == ScoreKind::Pair ? rules.points.pair : LinePointsOf(rules, kind);
            if (fu > 0) {
                items.push_back(ScoreLineText(strings, ScoreLine{kind, Tile{}, fu, 0}, false));
            }
        }
        return items;
    }

    Vector<String> HanSetFuItems(const UIStrings& strings, const MahjongSettings& settings) {
        Vector<String> items;
        for (const MeldKind kind : {MeldKind::Pung, MeldKind::Kong}) {
            for (const bool concealed : {false, true}) {
                for (const Tile tile : {Tile::Suited(TileSuit::Dots, 5), Tile::Suited(TileSuit::Bamboo, kRanksPerSuit)}) {
                    if (const int fu = SetPointsOf(settings.rules, kind, concealed, tile); fu > 0) {
                        const String line = ScoreLineText(strings, ScoreLine{kind == MeldKind::Kong ? ScoreKind::Kong : ScoreKind::Pung, tile, fu, 0}, false);
                        items.push_back(Tr(strings, concealed ? "rules.points.concealed" : "rules.points.open", {{"line", line}}));
                    }
                }
            }
        }
        return items;
    }

    Vector<String> HanLimitLines(const UIStrings& strings, const MahjongSettings& settings) {
        const Vector<LimitTier> tiers = LimitTiersOf(settings.rules, settings.limit);
        const String east = WindName(strings, Wind::East);
        Vector<String> lines;
        for (size_t i = 0; i < tiers.size(); ++i) {
            String han = Format("{}", tiers[i].han);
            if (i + 1 == tiers.size()) {
                han += '+';
            } else if (tiers[i + 1].han > tiers[i].han + 1) {
                AppendFormat(han, "-{}", tiers[i + 1].han - 1);
            }
            const LimitPayments paid = PaymentsOf(settings.rules, tiers[i].base);
            lines.push_back(Tr(strings, "rules.han.limits.tier",
                               {{"name", LimitTierName(strings, i)},
                                {"han", han},
                                {"ron", Format("{}", paid.ron)},
                                {"other", Format("{}", paid.other)},
                                {"eastPays", Format("{}", paid.eastPays)},
                                {"east", east},
                                {"eastRon", Format("{}", paid.eastRon)},
                                {"eastEach", Format("{}", paid.eastEach)}}));
        }
        return lines;
    }

}  // namespace BECore::Mahjong
