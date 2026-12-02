#pragma once

#include <Common/Printers.h>
#include <Common/Require.h>
#include <Common/TestFiles.h>
#include <EASTL/algorithm.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <Mahjong/Game/MahjongRng.h>
#include <Mahjong/Game/Payments.h>
#include <Mahjong/Game/Score.h>
#include <Mahjong/Rules/RulePresets.h>
#include <Mahjong/Table/WindMarks.h>
#include <Mahjong/ToolsCommon/CliNumbers.h>
#include <gtest/gtest.h>
#include <tests/FixedWall.h>

/**
 * What the records of `golden/rules/` share: the files, the rule sets, the line formats of a score input and of a breakdown, the
 * scripts of hands laid out by hand, the draws of the tests' own, and the adapters. The records are of the former C++ rules and are
 * not written again (the arena reports, which follow the computer player, apart), so every call a change of the rules' interface may
 * reshape goes through an adapter here: such a change edits this header and **no golden file**. Header only.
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

    /// The lines of `file` that begin with `prefix`, each with its newline.
    [[nodiscard]] inline String GoldenLinesBeginning(StringView file, StringView prefix) {
        String found;
        for (const StringView line : GoldenLinesOf(file)) {
            if (line.starts_with(prefix)) {
                AppendFormat(found, "{}\n", line);
            }
        }
        return found;
    }

    /// The stored line of the case `actual` begins with; empty when the file has none.
    [[nodiscard]] inline String GoldenLineOfCase(StringView file, StringView actual) {
        for (const StringView line : GoldenLinesOf(file)) {
            if (GoldenCaseOf(line) == GoldenCaseOf(actual)) {
                return String(line);
            }
        }
        return String();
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
    inline constexpr Array<const char*, 32> kGoldenRuleSets = {// shipped
                                                               "classic", "classic-flowers", "no-calling", "no-east-factor", "no-one-suit",
                                                               // one limit hand off, then all of them
                                                               "no-concealed-pungs-one-suit", "no-honours-only", "no-terminals-only", "no-all-green", "no-seven-pairs-honours",
                                                               "no-seven-pairs-one-suit", "no-big-three-dragons", "no-big-four-winds", "no-four-kongs", "no-thirteen-orphans", "no-last-tile-one-dot",
                                                               "no-loose-tile-five-dots", "no-limits",
                                                               // the procedure of a hand
                                                               "no-chow", "no-robbing", "min-30", "min-30-no-calling", "min-60", "min-60-no-calling", "min-300", "min-300-no-calling",
                                                               // one double of a set off alone, so that no reader takes one of the three for another
                                                               "no-dragon-double", "no-own-wind-double", "no-round-wind-double",
                                                               // every number moved off the classic, nothing worth anything, everything at its bound
                                                               "moved", "zeroed", "huge"};

    inline constexpr size_t kShippedGoldenRuleSets = 5;

    struct GoldenLimitSet {
        const char* set;
        ScoreKind off;
    };

    /// The limit hands, each with the rule set that switches it alone off. A kind is a limit hand when it is listed here, wherever it
    /// stands among the kinds.
    inline constexpr Array<GoldenLimitSet, 12> kGoldenOneLimitOff = {{
        {"no-concealed-pungs-one-suit", ScoreKind::ConcealedPungsOneSuit},
        {"no-honours-only", ScoreKind::HonoursOnly},
        {"no-terminals-only", ScoreKind::TerminalsOnly},
        {"no-all-green", ScoreKind::AllGreen},
        {"no-seven-pairs-honours", ScoreKind::SevenPairsHonours},
        {"no-seven-pairs-one-suit", ScoreKind::SevenPairsOneSuit},
        {"no-big-three-dragons", ScoreKind::BigThreeDragons},
        {"no-big-four-winds", ScoreKind::BigFourWinds},
        {"no-four-kongs", ScoreKind::FourKongs},
        {"no-thirteen-orphans", ScoreKind::ThirteenOrphans},
        {"no-last-tile-one-dot", ScoreKind::LastTileOneDot},
        {"no-loose-tile-five-dots", ScoreKind::LooseTileFiveDots},
    }};

    /// The kinds the classic table has rows for: the record knows no later one (the kinds appended after `LooseTileFiveDots` belong to
    /// presets with a table of their own).
    [[nodiscard]] inline bool IsClassicKind(ScoreKind kind) {
        return kind <= ScoreKind::LooseTileFiveDots;
    }

    [[nodiscard]] inline bool IsGoldenLimitKind(ScoreKind kind) {
        return eastl::any_of(kGoldenOneLimitOff.begin(), kGoldenOneLimitOff.end(), [kind](const GoldenLimitSet& limit) { return limit.off == kind; });
    }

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

    /// The default settings of a match under a rule set, its tile set with them.
    [[nodiscard]] inline MahjongSettings GoldenSettings(const RulePreset& set) {
        MahjongSettings settings;
        ApplyPreset(settings, set);
        return settings;
    }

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
        // The record holds one change per winner and East: the hand is asked as a self-draw.
        return Settle(scores, {.winner = winner, .east = east, .from = winner, .source = WinSource::SelfDraw}, set.rules);
    }

    [[nodiscard]] inline bool GoldenIsValueTile(Tile tile, Wind seatWind, Wind roundWind, const RulePreset& set) {
        return IsValueTile(tile, seatWind, roundWind, set.rules);
    }

    [[nodiscard]] inline WindMark GoldenWindMark(Tile tile, Wind seatWind, Wind roundWind, const RulePreset& set) {
        return WindMarkOf(tile, seatWind, roundWind, set.rules);
    }

    /// What the rules of a match ask of a win and which claims they allow.
    struct GoldenPlayRules {
        bool callingRequired = false;
        int minimumScore = 0;
        bool chowAllowed = false;
        bool robbingKongAllowed = false;
    };

    [[nodiscard]] inline GoldenPlayRules GoldenPlay(const MahjongSettings& settings) {
        const PlayRules& play = settings.rules.play;
        return {play.callingRequired, play.minimumScore, play.chowAllowed, play.robbingKongAllowed};
    }

    // ----- the draws of the tests' own -----

    /// True `percent` times of a hundred. The records made from seeds follow what it draws.
    [[nodiscard]] inline bool GoldenChance(MahjongRng& rng, int percent) {
        return rng.Below(100) < static_cast<uint32_t>(percent);
    }

    // ----- a scripted hand -----

    /// One step of a script; the seat `kNoSeat` makes every seat still asked pass.
    struct GoldenStep {
        Seat seat = kNoSeat;
        HandAction action;
    };

    /// A deal laid out and what the seats do on it. East is seat 0.
    struct GoldenScript {
        FixedWallSpec spec;
        Vector<GoldenStep> steps;
    };

    // Seats beside a winner at seat 2, with no pair and no two tiles of a suit near each other; they hold suits only, so the winner
    // may hold any honour.
    inline constexpr const char* kGoldenSuits0 = "1p 4p 7p 1s 4s 7s 1m 4m 7m 3p 6p 9m 9s";
    inline constexpr const char* kGoldenSuits1 = "2p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9s 6m 3m";
    inline constexpr const char* kGoldenSuits3 = "3p 6p 9p 3s 6s 8p 3m 6m 9m 1s 4s 7s 2m";

    [[nodiscard]] inline FixedWallSpec GoldenSeats(const char* winner, const char* live) {
        FixedWallSpec spec;
        spec.hands[0] = kGoldenSuits0;
        spec.hands[1] = kGoldenSuits1;
        spec.hands[2] = winner;
        spec.hands[3] = kGoldenSuits3;
        spec.live = live;
        return spec;
    }

    /// The tile of a notation text; a bad one fails the test.
    [[nodiscard]] inline Tile GoldenTileOf(const char* text) {
        const Optional<Tile> tile = TryParse(text);
        EXPECT_TRUE(tile.has_value()) << text;
        return tile.value_or(Tile{});
    }

    /// Each seat from East on discards the next tile of `tiles`, which it has just drawn, and nobody claims it; the discard number
    /// `declareAt` declares the calling hand.
    [[nodiscard]] inline Vector<GoldenStep> GoldenDiscards(const char* tiles, int declareAt) {
        const Vector<Tile> parsed = ParseTiles(tiles).value_or(Vector<Tile>{});
        EXPECT_FALSE(parsed.empty()) << tiles;
        Vector<GoldenStep> steps;
        for (size_t index = 0; index < parsed.size(); ++index) {
            steps.push_back({static_cast<Seat>(index % kSeatCount), HandAction::MakeDiscard(parsed[index], static_cast<int>(index) == declareAt)});
            steps.push_back({});
        }
        return steps;
    }

    /// `declareAt` of `GoldenDiscards`: nobody declares, or seat 2 does with its first or its second discard.
    inline constexpr int kNoDeclaration = -1;
    inline constexpr int kFirstDiscard = 2;
    inline constexpr int kSecondDiscard = 6;

    /// `GoldenDiscards` of `live`, whose last tile seat 3 draws and discards, and the claim of seat 2 for the win on it.
    [[nodiscard]] inline Vector<GoldenStep> GoldenClaimedWin(const char* live, int declareAt) {
        Vector<GoldenStep> steps = GoldenDiscards(live, declareAt);
        // The last discard stays in its window.
        steps.pop_back();
        steps.push_back({2, HandAction::MakeClaim(ClaimKind::Mahjong)});
        return steps;
    }

    /// East draws the 5 dots and discards it, seat 1 punges it; seat 2, which waits on it, discards a drawn tile (declaring when
    /// `declare`), and seat 1 draws the fourth 5 dots and adds it to the pung. The answer of seat 2 to that is the caller's.
    [[nodiscard]] inline GoldenScript GoldenUpgradedKong(bool declare) {
        GoldenScript script;
        script.spec = GoldenSeats("4p 6p 1s 2s 3s 4s 5s 6s 7m 8m 9m Ew Ew", "5p Wd Rd Gd 5p Gd");
        script.spec.hands[1] = "5p 5p 1m 4m 7m 2s 5s 8s 1p 7p Sw Ww Nw";
        const auto discard = [](Seat seat, const char* tile, bool declaring = false) { return GoldenStep{seat, HandAction::MakeDiscard(GoldenTileOf(tile), declaring)}; };
        script.steps = {discard(0, "5p"),
                        {1, HandAction::MakeClaim(ClaimKind::Pung)},
                        {},
                        discard(1, "Sw"),
                        {},
                        discard(2, "Wd", declare),
                        {},
                        discard(3, "Rd"),
                        {},
                        discard(0, "Gd"),
                        {},
                        {1, HandAction::MakeUpgradeKong(GoldenTileOf("5p"))}};
        return script;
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
