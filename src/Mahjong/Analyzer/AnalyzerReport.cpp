#include "AnalyzerReport.h"

#include <EASTL/sort.h>
#include <Mahjong/MahjongWireJson.h>
#include <Mahjong/ToolsCommon/ReportText.h>
#include <Mahjong/ToolsCommon/RulesOption.h>

namespace BECore::Mahjong::Analyzer {

    namespace {

        using Tools::AddLeft;
        using Tools::AddRight;
        using Tools::EndLine;
        using Tools::kColumnGap;

        constexpr int kActionMinWidth = 22;
        /// "-1234.56", "+1234.56".
        constexpr int kNumberWidth = 9;
        constexpr int kHalfWidth = 8;
        constexpr StringView kNoteBest = "best";
        constexpr StringView kNoteNormal = "Normal";
        constexpr StringView kNoteLogged = "logged";
        constexpr StringView kNoteWorseThanBest = "worse than best";
        constexpr StringView kNoteBetterThanNormal = "better than Normal";
        constexpr StringView kNoteWorseThanNormal = "worse than Normal";
        constexpr StringView kNoteSeparator = ", ";
        constexpr StringView kOpponentsKind = "normal";
        constexpr StringView kSeatAfterActionKind = "normal";
        constexpr StringView kHiddenKind = "uniform";
        constexpr StringView kPointsKind = "this hand";

        String Text(StringView view) {
            return String(view.data(), view.size());
        }

        /// A number as it is printed and stored: `kReportPrecision` digits, and never a negative zero.
        double Rounded(double value) {
            constexpr double kScale = 100.0;
            static_assert(kReportPrecision == 2, "Rounded() scales by 10^kReportPrecision");
            const double rounded = std::round(value * kScale) / kScale;
            return rounded == 0.0 ? 0.0 : rounded;
        }

        String TilesText(const Vector<Tile>& tiles) {
            String text;
            for (const Tile tile : tiles) {
                text.append(Format("{}{}", text.empty() ? "" : " ", ToString(tile)));
            }
            return text;
        }

        /// The lowest tile of a chow and the next two of its suit.
        String ChowText(Tile first) {
            if (!first.IsSuit()) {
                return Text(ToString(first));
            }
            constexpr int kChowLength = 3;
            String text;
            for (int step = 0; step < kChowLength; ++step) {
                text.append(Format("{}{}", step == 0 ? "" : "-", ToString(Tile::Suited(first.Suit(), first.Rank() + step))));
            }
            return text;
        }

        String MeldText(const Meld& meld) {
            String text;
            switch (meld.kind) {
                case MeldKind::Chow:
                    text = Format("chow {}", ChowText(meld.first));
                    break;
                case MeldKind::Pung:
                    text = Format("pung {}", ToString(meld.first));
                    break;
                case MeldKind::Kong:
                    text = Format("kong {}", ToString(meld.first));
                    break;
            }
            if (meld.concealed) {
                text.append(" concealed");
            } else if (meld.fromDiscard) {
                text.append(Format(" from seat {}", static_cast<int>(meld.from)));
            }
            if (meld.red) {
                text.append(" red");
            }
            return text;
        }

        String MeldsText(const Vector<Meld>& melds) {
            String text;
            for (const Meld& meld : melds) {
                text.append(Format("{}{}", text.empty() ? "" : "; ", MeldText(meld)));
            }
            return text;
        }

        /// The rows in the order of the report: highest mean first, the earlier row first among equal means.
        Vector<size_t> ReportOrder(const PositionAnalysis& analysis) {
            Vector<size_t> order;
            order.reserve(analysis.rows.size());
            for (size_t index = 0; index < analysis.rows.size(); ++index) {
                order.push_back(index);
            }
            eastl::sort(order.begin(), order.end(), [&analysis](size_t a, size_t b) {
                const double meanA = analysis.rows[a].ev.mean;
                const double meanB = analysis.rows[b].ev.mean;
                return meanA != meanB ? meanA > meanB : a < b;
            });
            return order;
        }

        /// The claim without the word for the copy it lays down.
        String ClaimedSetText(const HandAction& action) {
            switch (action.claim) {
                case ClaimKind::Chow:
                    return Format("claim chow {}", ChowText(action.chowFirst));
                case ClaimKind::Pung:
                    return "claim pung";
                case ClaimKind::Kong:
                    return "claim kong";
                case ClaimKind::Mahjong:
                    return "claim mahjong";
            }
            return "claim pung";
        }

        String ClaimText(const HandAction& action) {
            return Format("{}{}", ClaimedSetText(action).c_str(), action.takesRed ? " red" : "");
        }

        bool IsLogged(const ActionRow& row, const PositionLabel& label) {
            return label.hasLogged && row.action == label.logged;
        }

        /// The notes of a row, in a fixed order.
        String NoteText(const ActionRow& row, const PositionLabel& label) {
            Vector<StringView> notes;
            if (row.isBest) {
                notes.push_back(kNoteBest);
            }
            if (row.isNormal) {
                notes.push_back(kNoteNormal);
            }
            if (IsLogged(row, label)) {
                notes.push_back(kNoteLogged);
            }
            if (row.vsBest.significant) {
                notes.push_back(kNoteWorseThanBest);
            }
            if (row.vsNormal.significant) {
                notes.push_back(row.vsNormal.interval.mean > 0.0 ? kNoteBetterThanNormal : kNoteWorseThanNormal);
            }
            String text;
            for (const StringView note : notes) {
                text.append(Format("{}{}", text.empty() ? "" : Text(kNoteSeparator), Text(note)));
            }
            return text;
        }

        // ----- text -----

        String PlainCell(const Tools::MeanInterval& interval) {
            return interval.n > 0 ? Format("{:.{}f}", Rounded(interval.mean), kReportPrecision) : String();
        }

        String SignedCell(const Tools::MeanInterval& interval) {
            return interval.n > 0 ? Format("{:+.{}f}", Rounded(interval.mean), kReportPrecision) : String();
        }

        String HalfCell(const Tools::MeanInterval& interval) {
            return interval.n > 0 && interval.hasInterval ? Format("{:.{}f}", Rounded(interval.half), kReportPrecision) : String();
        }

        String LabelLine(const PositionLabel& label) {
            if (label.hand > 0) {
                return Format("position: {}, hand {}, action {}\n", label.source.empty() ? String("(log)") : label.source, label.hand, label.actionIndex);
            }
            return label.source.empty() ? String() : Format("position: {}\n", label.source);
        }

        void AddHeader(String& text, const PositionAnalysis& analysis) {
            text.append("EV of every legal action, in points at the end of the hand\n");
            text.append("The opponents are Normal players and the seat itself plays Normal after the chosen action.\n");
            text.append("Hidden tiles are sampled uniformly from the tiles the seat cannot see (the approximations of ComputerWorld.h).\n");
            text.append("The points are those of this hand only (a drawn hand pays 0), against Normal bots: like a poker chart against a known pool, not an equilibrium.\n");
            text.append(Format("worlds: asked {}, played {}, dropped {}; seed {}; Normal's choice seed {}\n", analysis.worldsAsked, analysis.worldsPlayed, analysis.worldsDropped, analysis.config.seed,
                               analysis.config.normalSeed));
            text.append(Format("+- is {} standard errors over the worlds (a 95 percent interval); a world is one sample of the hidden tiles with its rollout seed.\n", Tools::kIntervalZ));
            text.append("vs best and vs Normal are paired by world (the same worlds and rollout seeds), so their intervals are tighter than those of two means;\n");
            text.append("vs best has a small bias: the best row was picked by the same worlds.\n");
        }

        /// What the points of a table in fan are and what a win needs; empty where the table counts points or asks no minimum. The
        /// JSON has no such member: its `points` stays "this hand".
        String FanTableLine(const RuleSet& rules) {
            if (ScoreUnitOf(rules) != ScoreUnit::Fan) {
                return String();
            }
            const int minimumFan = MinimumFanOf(rules);
            return minimumFan > 0 ? Format("fan table: a win needs at least {} fan; the points are those of the table\n", minimumFan) : String();
        }

        void AddPosition(String& text, const TableView& view, const PositionLabel& label) {
            text.push_back('\n');
            text.append(LabelLine(label));
            if (const MahjongSettings rules = ReportedRules(view, label.rulesName); Tools::ReportsRules(rules)) {
                text.append(Format("{}\n", Tools::RulesReportLine(rules)));
            }
            text.append(FanTableLine(view.rules));
            text.append(Format("seat {} ({} wind), round {}, phase {}, live tiles {}\n", static_cast<int>(view.seat), Text(EnumUtils<Wind>::ToString(view.seatWind)),
                               Text(EnumUtils<Wind>::ToString(view.roundWind)), Text(EnumUtils<Phase>::ToString(view.phase)), view.liveCount));
            text.append(Format("hand: {}\n", TilesText(view.own.concealed)));
            if (!view.own.melds.empty()) {
                text.append(Format("melds: {}\n", MeldsText(view.own.melds)));
            }
            if (!view.own.bonus.empty()) {
                text.append(Format("bonus: {}\n", TilesText(view.own.bonus)));
            }
            if (view.pendingTile.IsValid()) {
                text.append(Format("pending: {} from seat {}\n", ToString(view.pendingTile), static_cast<int>(view.currentSeat)));
            }
            for (size_t seat = 0; seat < kSeatCount; ++seat) {
                if (static_cast<Seat>(seat) == view.seat) {
                    continue;
                }
                const PublicSeat& other = view.seats[seat];
                text.append(Format("seat {}: discards {}", seat, other.discardCount));
                if (!other.openMelds.empty()) {
                    text.append(Format(", melds {}", MeldsText(other.openMelds)));
                }
                if (!other.shownKongs.empty()) {
                    text.append(Format(", {}", MeldsText(other.shownKongs)));
                } else if (other.concealedKongs > 0) {
                    text.append(Format(", concealed kongs {}", other.concealedKongs));
                }
                if (!other.bonus.empty()) {
                    text.append(Format(", bonus {}", TilesText(other.bonus)));
                }
                if (other.callingDeclared) {
                    text.append(", calling");
                }
                text.push_back('\n');
            }
        }

        void AddTable(String& text, const PositionAnalysis& analysis, const PositionLabel& label) {
            int actionWidth = kActionMinWidth;
            for (const ActionRow& row : analysis.rows) {
                actionWidth = eastl::max(actionWidth, static_cast<int>(ActionNotation(row.action).size()));
            }
            text.push_back('\n');
            size_t start = text.size();
            AddLeft(text, "action", actionWidth);
            AddRight(text, "EV", kNumberWidth);
            AddRight(text, "+-", kHalfWidth);
            AddRight(text, "vs best", kNumberWidth);
            AddRight(text, "+-", kHalfWidth);
            AddRight(text, "vs Normal", kNumberWidth);
            AddRight(text, "+-", kHalfWidth);
            text.append(Format("{}note", kColumnGap));
            EndLine(text, start);
            for (const size_t index : ReportOrder(analysis)) {
                const ActionRow& row = analysis.rows[index];
                start = text.size();
                AddLeft(text, ActionNotation(row.action), actionWidth);
                AddRight(text, PlainCell(row.ev), kNumberWidth);
                AddRight(text, HalfCell(row.ev), kHalfWidth);
                AddRight(text, SignedCell(row.vsBest.interval), kNumberWidth);
                AddRight(text, HalfCell(row.vsBest.interval), kHalfWidth);
                AddRight(text, SignedCell(row.vsNormal.interval), kNumberWidth);
                AddRight(text, HalfCell(row.vsNormal.interval), kHalfWidth);
                text.append(Format("{}{}", kColumnGap, NoteText(row, label)));
                EndLine(text, start);
            }
        }

        // ----- JSON -----

        void WriteNumberOrNull(JsonWriter& writer, StringView key, double value, bool present) {
            writer.Key(key);
            if (present) {
                writer.Value(Rounded(value));
            } else {
                writer.Null();
            }
        }

        void WriteDifference(JsonWriter& writer, StringView key, const ActionDifference& difference) {
            writer.Key(key);
            if (difference.interval.n == 0) {
                writer.Null();
                return;
            }
            writer.BeginObject();
            WriteNumberOrNull(writer, "half", difference.interval.half, difference.interval.hasInterval);
            writer.Member("mean", Rounded(difference.interval.mean));
            writer.Member("significant", difference.significant);
            writer.EndObject();
        }

        void WriteRow(JsonWriter& writer, const ActionRow& row, const PositionLabel& label) {
            writer.BeginObject();
            writer.Key("action");
            WriteAction(writer, row.action);
            writer.Member("best", row.isBest);
            WriteNumberOrNull(writer, "ev", row.ev.mean, row.ev.n > 0);
            WriteNumberOrNull(writer, "half", row.ev.half, row.ev.n > 0 && row.ev.hasInterval);
            writer.Member("logged", IsLogged(row, label));
            writer.Member("normal", row.isNormal);
            writer.Member("text", ActionNotation(row.action).c_str());
            WriteDifference(writer, "vsBest", row.vsBest);
            WriteDifference(writer, "vsNormal", row.vsNormal);
            writer.EndObject();
        }

    }  // namespace

    MahjongSettings ReportedRules(const TableView& view, PoolString rulesName) noexcept {
        MahjongSettings settings;
        settings.rules = view.rules;
        settings.rulesName = rulesName;
        return settings;
    }

    PositionLabel LabelOfLogPosition(StringView file, const LogPosition& position) {
        PositionLabel label;
        label.source = Text(file);
        label.hand = position.hand;
        label.actionIndex = position.actionIndex;
        label.hasLogged = true;
        label.logged = position.logged;
        label.rulesName = position.rulesName;
        return label;
    }

    String ActionNotation(const HandAction& action) {
        switch (action.kind) {
            case ActionKind::Discard:
                return Format("discard {}{}", ToString(action.tile), action.declareCalling ? " declare" : "");
            case ActionKind::DeclareWin:
                return "win";
            case ActionKind::ConcealedKong:
                return Format("kong {} concealed", ToString(action.tile));
            case ActionKind::UpgradeKong:
                return Format("upgrade {}", ToString(action.tile));
            case ActionKind::Claim:
                return ClaimText(action);
            case ActionKind::Pass:
                return "pass";
            case ActionKind::AbortDraw:
                return "abort draw";
        }
        return "pass";
    }

    String FormatAnalysisReport(const TableView& view, const PositionAnalysis& analysis, const PositionLabel& label) {
        String text;
        AddHeader(text, analysis);
        AddPosition(text, view, label);
        AddTable(text, analysis, label);
        return text;
    }

    void WriteAnalysis(JsonWriter& writer, const TableView& view, const PositionAnalysis& analysis, const PositionLabel& label) {
        writer.BeginObject();
        writer.Key("actionIndex");
        if (label.hand > 0) {
            writer.Value(label.actionIndex);
        } else {
            writer.Null();
        }
        writer.Key("actions");
        writer.BeginArray();
        for (const size_t index : ReportOrder(analysis)) {
            WriteRow(writer, analysis.rows[index], label);
        }
        writer.EndArray();
        writer.Key("hand");
        if (label.hand > 0) {
            writer.Value(label.hand);
        } else {
            writer.Null();
        }
        writer.Member("hiddenTiles", kHiddenKind);
        writer.Member("intervalZ", Rounded(Tools::kIntervalZ));
        writer.Member("liveTiles", view.liveCount);
        writer.Key("logged");
        if (label.hasLogged) {
            WriteAction(writer, label.logged);
        } else {
            writer.Null();
        }
        writer.Member("normalSeed", analysis.config.normalSeed);
        writer.Member("opponents", kOpponentsKind);
        writer.Member("own", TilesText(view.own.concealed).c_str());
        writer.Key("pending");
        WriteTile(writer, view.pendingTile);
        writer.Member("phase", EnumUtils<Phase>::ToString(view.phase));
        writer.Member("points", kPointsKind);
        writer.Member("roundWind", EnumUtils<Wind>::ToString(view.roundWind));
        if (const MahjongSettings rules = ReportedRules(view, label.rulesName); Tools::ReportsRules(rules)) {
            writer.Key("rules");
            WriteRules(writer, rules);
        }
        writer.Key("seat");
        WriteSeatOrNull(writer, view.seat);
        writer.Member("seatAfterAction", kSeatAfterActionKind);
        writer.Member("seatWind", EnumUtils<Wind>::ToString(view.seatWind));
        writer.Member("seed", analysis.config.seed);
        writer.Key("source");
        if (label.source.empty()) {
            writer.Null();
        } else {
            writer.Value(label.source.c_str());
        }
        writer.Member("version", kAnalysisJsonVersion);
        writer.Member("worldsAsked", analysis.worldsAsked);
        writer.Member("worldsDropped", analysis.worldsDropped);
        writer.Member("worldsPlayed", analysis.worldsPlayed);
        writer.EndObject();
    }

    String FormatAnalysisJson(const TableView& view, const PositionAnalysis& analysis, const PositionLabel& label) {
        String text;
        JsonWriter writer(text);
        WriteAnalysis(writer, view, analysis, label);
        return text;
    }

}  // namespace BECore::Mahjong::Analyzer
