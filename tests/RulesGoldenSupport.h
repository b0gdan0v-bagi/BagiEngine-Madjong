#pragma once

#include <Common/Printers.h>
#include <Common/Require.h>
#include <Common/TestFiles.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/WindMarks.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <gtest/gtest.h>

/**
 * What the records of `golden/rules/` share: the files, the rule sets, the line formats of a score input and of a breakdown, and the
 * adapters. The records outlive the C++ that scores, so every call a change of the rules' interface may reshape goes through an
 * adapter here: such a change edits this header and **no golden file**. Header only.
 */
namespace BECore::Mahjong::Tests {

    // ----- the golden files -----

    [[nodiscard]] inline Path GoldenRulesPath(StringView relative) {
        return Path(__FILE__).Parent() / "golden" / "rules" / String(relative).c_str();
    }

    /// The bytes of `golden/rules/<relative>`; a file that cannot be read fails the test.
    [[nodiscard]] inline String ReadGoldenRules(StringView relative) {
        return BECore::Tests::ReadFile(GoldenRulesPath(relative));
    }

    /// Only a `DISABLED_Write...` case calls this: a normal run writes nothing.
    inline void WriteGoldenRules(StringView relative, StringView text) {
        BECore::Tests::WriteFile(GoldenRulesPath(relative), text);
    }

    /// The lines of a golden text without their newlines; a last line that has none fails (a file cut short).
    [[nodiscard]] inline Vector<StringView> GoldenLinesOf(StringView text) {
        Vector<StringView> lines;
        while (!text.empty()) {
            const size_t end = text.find('\n');
            EXPECT_NE(end, StringView::npos) << "the last line has no newline: " << String(text).c_str();
            lines.push_back(text.substr(0, end));
            text.remove_prefix(end == StringView::npos ? text.size() : end + 1);
        }
        return lines;
    }

    /// The first word of a golden line: the case it records.
    [[nodiscard]] inline StringView GoldenCaseOf(StringView line) {
        return line.substr(0, line.find(' '));
    }

    /// What a failing comparison says: the record, the rule set, the case and both texts.
    [[nodiscard]] inline ::testing::AssertionResult SameGoldenLine(StringView record, StringView ruleSet, StringView caseName, StringView stored, StringView actual) {
        if (stored == actual) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure() << "record " << String(record).c_str() << ", rule set " << String(ruleSet).c_str() << ", case " << String(caseName).c_str()
                                             << "\n  stored: " << String(stored).c_str() << "\n  actual: " << String(actual).c_str();
    }

    /// `SameGoldenLine` of the first line at which two texts differ; the case is that line's first word.
    [[nodiscard]] inline ::testing::AssertionResult SameGoldenText(StringView record, StringView ruleSet, StringView stored, StringView actual) {
        if (stored == actual) {
            return ::testing::AssertionSuccess();
        }
        const Vector<StringView> old = GoldenLinesOf(stored);
        const Vector<StringView> now = GoldenLinesOf(actual);
        for (size_t index = 0; index < old.size() || index < now.size(); ++index) {
            const StringView before = index < old.size() ? old[index] : StringView("(no line)");
            const StringView after = index < now.size() ? now[index] : StringView("(no line)");
            if (before != after) {
                return SameGoldenLine(record, ruleSet, Format("line {} ({})", index + 1, GoldenCaseOf(index < old.size() ? before : after)), before, after);
            }
        }
        return SameGoldenLine(record, ruleSet, "the bytes between the lines", stored, actual);
    }

    /// FNV-1a over the bytes, continued from `hash`: one answer on every platform.
    [[nodiscard]] inline uint64_t GoldenHash(StringView text, uint64_t hash = 0xcbf29ce484222325ull) noexcept {
        for (const char character : text) {
            hash ^= static_cast<uint8_t>(character);
            hash *= 0x100000001b3ull;
        }
        return hash;
    }

    // ----- the rule sets -----

    /// Every rule set the records hold: the shipped presets, then the variants of `golden/rules/presets/` (values over the classic).
    /// The classic is first: other records store what differs from it.
    inline constexpr Array<const char*, 32> kGoldenRuleSets = {
        // shipped
        "classic", "classic-flowers", "no-calling", "no-east-factor", "no-one-suit",
        // one limit hand off, then all of them
        "no-concealed-pungs-one-suit", "no-honours-only", "no-terminals-only", "no-all-green", "no-seven-pairs-honours", "no-seven-pairs-one-suit", "no-big-three-dragons", "no-big-four-winds",
        "no-four-kongs", "no-thirteen-orphans", "no-last-tile-one-dot", "no-loose-tile-five-dots", "no-limits",
        // the procedure of a hand
        "no-chow", "no-robbing", "min-30", "min-30-no-calling", "min-60", "min-60-no-calling", "min-300", "min-300-no-calling",
        // one double of a set off alone, so that no reader takes one of the three for another
        "no-dragon-double", "no-own-wind-double", "no-round-wind-double",
        // every number moved off the classic, nothing worth anything, everything at its bound
        "moved", "zeroed", "huge"};

    inline constexpr size_t kShippedGoldenRuleSets = 5;

    /// The preset of a name of `kGoldenRuleSets`; a variant file that does not read fails the test and gives the classic.
    [[nodiscard]] inline const RulePreset& GoldenPreset(StringView name) {
        static const Vector<RulePreset> presets = [] {
            Vector<RulePreset> read;
            for (size_t index = 0; index < kGoldenRuleSets.size(); ++index) {
                const char* const set = kGoldenRuleSets[index];
                if (index < kShippedGoldenRuleSets) {
                    const RulePreset* shipped = FindRulePreset(set);
                    EXPECT_NE(shipped, nullptr) << set;
                    read.push_back(shipped != nullptr ? *shipped : RulePreset{});
                    continue;
                }
                const std::expected<RulePreset, String> variant = ParseRulePreset(ReadGoldenRules(Format("presets/{}.xml", set)), ShippedRulePresets());
                EXPECT_TRUE(variant.has_value()) << set << ": " << (variant ? "" : variant.error().c_str());
                EXPECT_TRUE(!variant || variant->name.ToStringView() == set) << set << ": the file names another preset";
                read.push_back(variant ? *variant : RulePreset{});
            }
            return read;
        }();
        for (size_t index = 0; index < kGoldenRuleSets.size(); ++index) {
            if (name == kGoldenRuleSets[index]) {
                return presets[index];
            }
        }
        ADD_FAILURE() << "no rule set " << String(name).c_str();
        return presets.front();
    }

    /// The name of a case that is made per rule set: gtest takes no '-'.
    [[nodiscard]] inline auto GoldenSetTestName(const ::testing::TestParamInfo<const char*>& info) {
        std::string name(info.param);  //-NoStd: a gtest test name
        eastl::replace(name.begin(), name.end(), '-', '_');
        return name;
    }

    // ----- the adapters -----

    /// The breakdown of an input (its own rules are not read) under a rule set.
    [[nodiscard]] inline ScoreBreakdown GoldenScore(ScoreInput input, const RulePreset& set) {
        input.rules = set.rules;
        return ScoreSeat(input);
    }

    /// What East pays and receives is this many times larger under the rule set: the one payment number of its rules.
    [[nodiscard]] inline int GoldenEastMultiple(const RulePreset& set) {
        return set.rules.eastPaymentFactor;
    }

    /// The change of every seat's points after a hand of these scores under a rule set; `winner` is `kNoSeat` for a drawn hand.
    [[nodiscard]] inline SeatScores GoldenSettle(const SeatScores& scores, Seat winner, Seat east, const RulePreset& set) {
        return Settle(scores, winner, east, set.rules.eastPaymentFactor);
    }

    [[nodiscard]] inline bool GoldenIsValueTile(Tile tile, Wind seatWind, Wind roundWind, const RulePreset& set) {
        return IsValueTile(tile, seatWind, roundWind, set.rules);
    }

    [[nodiscard]] inline WindMark GoldenWindMark(Tile tile, Wind seatWind, Wind roundWind, const RulePreset& set) {
        return WindMarkOf(tile, seatWind, roundWind, set.rules);
    }

    // ----- a score input as a line -----

    struct GoldenInput {
        String id;
        ScoreInput input;
    };

    /// A tile of a golden line; `-` for none.
    [[nodiscard]] inline StringView GoldenTile(Tile tile) {
        return tile.IsValid() ? ToString(tile) : StringView("-");
    }

    /// Every field `ScoreSeat` reads (the rules apart), in a fixed order, without a newline.
    [[nodiscard]] inline String GoldenInputText(StringView id, const ScoreInput& input) {
        const auto tiles = [](String& text, const Vector<Tile>& list) {
            for (size_t index = 0; index < list.size(); ++index) {
                AppendFormat(text, "{}{}", index == 0 ? "" : ",", GoldenTile(list[index]));
            }
            text += list.empty() ? "-" : "";
        };
        String text(id);
        text += " hand=";
        tiles(text, input.hand.concealed);
        text += " melds=";
        for (size_t index = 0; index < input.hand.melds.size(); ++index) {
            const Meld& meld = input.hand.melds[index];
            AppendFormat(text, "{}{}:{}:{}", index == 0 ? "" : ",", meld.concealed ? "concealed" : "open", EnumUtils<MeldKind>::ToString(meld.kind), GoldenTile(meld.first));
        }
        text += input.hand.melds.empty() ? "-" : "";
        text += " bonus=";
        tiles(text, input.hand.bonus);
        AppendFormat(text, " seat={} round={} limit={} won={}", EnumUtils<Wind>::ToString(input.seatWind), EnumUtils<Wind>::ToString(input.roundWind), input.limit, input.won ? 1 : 0);
        AppendFormat(text, " tile={} from={} loose={} last={}", GoldenTile(input.result.winningTile), EnumUtils<WinSource>::ToString(input.result.source), input.result.loose ? 1 : 0,
                     input.result.lastLiveTile ? 1 : 0);
        AppendFormat(text, " calling={}/{} visible={}", input.hand.callingDeclared ? 1 : 0, input.hand.callingAtDiscardCount, input.visibleWinningTileCopies);
        return text;
    }

    /// The input of a line of `GoldenInputText`; nullopt for a line it would not write.
    [[nodiscard]] inline Optional<GoldenInput> ParseGoldenInput(StringView line) {
        bool good = true;
        const auto cut = [](StringView& rest, char separator) {
            const size_t end = rest.find(separator);
            const StringView part = rest.substr(0, end);
            rest.remove_prefix(end == StringView::npos ? rest.size() : end + 1);
            return part;
        };
        StringView rest = line;
        const auto value = [&](StringView key) {
            StringView word = cut(rest, ' ');
            good = good && cut(word, '=') == key;
            return word;
        };
        const auto number = [&](StringView text) {
            const Optional<int> read = Tools::ParseWhole<int>(text);
            good = good && read.has_value();
            return read.value_or(0);
        };
        const auto flag = [&](StringView text) {
            good = good && (text == "0" || text == "1");
            return text == "1";
        };
        const auto tile = [&](StringView text) {
            const Optional<Tile> read = TryParse(text);
            good = good && (read.has_value() || text == "-");
            return read.value_or(Tile{});
        };
        const auto named = [&]<typename E>(StringView text, E fallback) {
            const Optional<E> read = EnumUtils<E>::Cast(text);
            good = good && read.has_value();
            return read.value_or(fallback);
        };
        const auto tiles = [&](StringView list, Vector<Tile>& out) {
            if (list == "-") {
                return;
            }
            while (!list.empty()) {
                out.push_back(tile(cut(list, ',')));
            }
        };

        GoldenInput golden;
        golden.id = cut(rest, ' ');
        ScoreInput& input = golden.input;
        tiles(value("hand"), input.hand.concealed);
        if (StringView melds = value("melds"); melds != "-") {
            while (!melds.empty()) {
                StringView text = cut(melds, ',');
                const StringView lies = cut(text, ':');
                good = good && (lies == "open" || lies == "concealed");
                Meld meld;
                meld.concealed = lies == "concealed";
                meld.kind = named(cut(text, ':'), MeldKind::Pung);
                meld.first = tile(text);
                input.hand.melds.push_back(meld);
            }
        }
        tiles(value("bonus"), input.hand.bonus);
        input.seatWind = named(value("seat"), Wind::East);
        input.roundWind = named(value("round"), Wind::East);
        input.limit = number(value("limit"));
        input.won = flag(value("won"));
        input.result.kind = input.won ? ResultKind::Win : ResultKind::Drawn;
        input.result.winningTile = tile(value("tile"));
        input.result.source = named(value("from"), WinSource::SelfDraw);
        input.result.loose = flag(value("loose"));
        input.result.lastLiveTile = flag(value("last"));
        StringView calling = value("calling");
        input.hand.callingDeclared = flag(cut(calling, '/'));
        input.hand.callingAtDiscardCount = number(calling);
        input.visibleWinningTileCopies = number(value("visible"));
        if (!good || !rest.empty() || golden.id.empty()) {
            return std::nullopt;
        }
        return golden;
    }

    /// A breakdown as a line: the totals, then every line as `kind/tile/points/doubles` in its order. Without a newline.
    [[nodiscard]] inline String GoldenBreakdownText(StringView id, const ScoreBreakdown& breakdown) {
        String text(id);
        AppendFormat(text, " won={} points={} doubles={} raw={} score={} limit={}", breakdown.won ? 1 : 0, breakdown.points, breakdown.doubles, breakdown.raw, breakdown.score,
                     breakdown.limitHand ? EnumUtils<ScoreKind>::ToString(*breakdown.limitHand) : StringView("-"));
        for (const ScoreLine& line : breakdown.lines) {
            AppendFormat(text, " {}/{}/{}/{}", EnumUtils<ScoreKind>::ToString(line.kind), GoldenTile(line.tile), line.points, line.doubles);
        }
        return text;
    }

}  // namespace BECore::Mahjong::Tests
