#include <BECore/File/Path.h>
#include <Common/EngineEnvironment.h>
#include <Common/Printers.h>
#include <Common/TestFiles.h>
#include <Mahjong/Arena/ArenaReport.h>
#include <Mahjong/Arena/ArenaReportJson.h>
#include <gtest/gtest.h>
#include <tests/MahjongJsonTestSupport.h>

/// A few seconds in Debug: a few seeds of Normal, a weaker Normal and random seats against Normal, each played once or twice.
namespace BECore::Mahjong::Arena {

    namespace {

        constexpr uint32_t kFirstSeed = 4000;
        constexpr int kFewSeeds = 4;
        constexpr int kOneSeed = 1;
        constexpr int kThreadSeeds = 3;
        constexpr int kThreadedJobs = 3;
        constexpr double kScale = 1000000.0;
        constexpr StringView kSignificantWord = "significant";
        constexpr StringView kIntervalMark = "+-";
        constexpr size_t kOthersLabelTokens = 3;
        constexpr size_t kNameTokens = 1;
        constexpr size_t kMainCells = 6;
        constexpr size_t kEndsCells = 4;
        constexpr size_t kPairedCells = 2;
        /// Rows per focus player in the main table and in "how the hands end": its own row and its others'.
        constexpr size_t kRowsPerFocus = 2;

        ArenaPlayer Player(StringView spec) {
            const std::expected<ArenaPlayer, String> player = ParseArenaPlayer(spec);
            EXPECT_TRUE(player.has_value()) << ToStd(spec);
            return player.value_or(ArenaPlayer{});
        }

        ArenaConfig ConfigOf(std::initializer_list<StringView> focus, int count) {
            ArenaConfig config;
            config.first = kFirstSeed;
            config.count = count;
            for (const StringView spec : focus) {
                config.focus.push_back(Player(spec));
            }
            config.others = Player("normal");
            return config;
        }

        ArenaResult Play(const ArenaConfig& config) {
            std::expected<ArenaResult, String> result = RunArena(config);
            EXPECT_TRUE(result.has_value()) << (result.has_value() ? "" : result.error().c_str());
            return result.has_value() ? eastl::move(*result) : ArenaResult{};
        }

        using Tests::Member;
        using Tests::ParsedDoc;

        /// The document of `result`, which has to parse.
        ParsedDoc DocumentOf(const ArenaResult& result) {
            return ParsedDoc(FormatArenaReportJson(result));
        }

        String TextOf(JsonView json, StringView key) {
            String text;
            EXPECT_TRUE(Member(json, key).ReadText(text)) << ToStd(key);
            return text;
        }

        double Number(JsonView json, StringView key) {
            const Optional<double> value = Member(json, key).AsDouble();
            EXPECT_TRUE(value.has_value()) << ToStd(key);
            return value.value_or(0.0);
        }

        int64_t Whole(JsonView json, StringView key) {
            const Optional<int64_t> value = Member(json, key).AsInt64();
            EXPECT_TRUE(value.has_value()) << ToStd(key);
            return value.value_or(0);
        }

        bool Flag(JsonView json, StringView key) {
            const Optional<bool> value = Member(json, key).AsBool();
            EXPECT_TRUE(value.has_value()) << ToStd(key);
            return value.value_or(false);
        }

        bool Has(JsonView json, StringView key) {
            return json.Find(key).has_value();
        }

        JsonView At(JsonView array, size_t index) {
            size_t at = 0;
            for (const JsonView item : array.Items()) {
                if (at++ == index) {
                    return item;
                }
            }
            ADD_FAILURE() << "no item " << index << " in an array of " << array.Size();
            return JsonView();
        }

        /// One cell of a text row: the number as printed, its `+- half` and the word `significant` after it.
        struct TextCell {
            String value;
            String half;
            bool hasHalf = false;
            bool significant = false;
        };

        /// The parts of `text` between `separator`s that are not empty (so the runs of spaces of a table are one gap).
        Vector<String> Split(const String& text, char separator) {
            Vector<String> parts;
            String current;
            for (const char letter : text) {
                if (letter == separator) {
                    if (!current.empty()) {
                        parts.push_back(current);
                    }
                    current.clear();
                } else {
                    current.push_back(letter);
                }
            }
            if (!current.empty()) {
                parts.push_back(current);
            }
            return parts;
        }

        Vector<String> Tokens(const String& line) {
            return Split(line, ' ');
        }

        Vector<TextCell> CellsOf(const String& line, size_t labelTokens) {
            const Vector<String> tokens = Tokens(line);
            Vector<TextCell> cells;
            size_t at = labelTokens;
            while (at < tokens.size()) {
                TextCell cell;
                cell.value = tokens[at++];
                if (at + 1 < tokens.size() && tokens[at] == kIntervalMark) {
                    cell.half = tokens[at + 1];
                    cell.hasHalf = true;
                    at += 2;
                }
                if (at < tokens.size() && tokens[at] == kSignificantWord) {
                    cell.significant = true;
                    ++at;
                }
                cells.push_back(cell);
            }
            return cells;
        }

        /// The report has no empty line that a table needs, so the empty ones are left out.
        Vector<String> LinesOf(const String& text) {
            return Split(text, '\n');
        }

        bool StartsWith(const String& text, StringView prefix) {
            return StringView(text).substr(0, prefix.size()) == prefix;
        }

        /// The `count` lines that follow the line `first`.
        Vector<String> LinesFrom(const Vector<String>& lines, size_t first, size_t count) {
            Vector<String> rows;
            EXPECT_LE(first + count, lines.size());
            for (size_t index = first; index < first + count && index < lines.size(); ++index) {
                rows.push_back(lines[index]);
            }
            return rows;
        }

        /// The rows of the main table: they follow its header, the first line that starts with `player`.
        Vector<String> MainRows(const Vector<String>& lines, size_t count) {
            for (size_t index = 0; index < lines.size(); ++index) {
                if (StartsWith(lines[index], "player")) {
                    return LinesFrom(lines, index + 1, count);
                }
            }
            ADD_FAILURE() << "no main table";
            return {};
        }

        /// The rows of the table whose title is the line `title`: a header line sits between.
        Vector<String> RowsUnder(const Vector<String>& lines, const String& title, size_t count) {
            for (size_t index = 0; index < lines.size(); ++index) {
                if (lines[index] == title) {
                    return LinesFrom(lines, index + 2, count);
                }
            }
            ADD_FAILURE() << "no table titled " << title.c_str();
            return {};
        }

        /// A number written with the text's two decimals; a negative zero is a zero.
        String Written(double value) {
            const String text = Format("{:.2f}", value);
            return text == "-0.00" ? String("0.00") : text;
        }

        String WrittenText(const String& cell) {
            const String unsignedCell = StartsWith(cell, "+") ? String(cell.c_str() + 1) : cell;
            return unsignedCell == "-0.00" ? String("0.00") : unsignedCell;
        }

        void ExpectPlain(const TextCell& cell, JsonView json, StringView key, const String& where) {
            EXPECT_EQ(WrittenText(cell.value), Written(Number(json, key))) << where.c_str() << " " << ToStd(key);
            EXPECT_FALSE(cell.hasHalf) << where.c_str() << " " << ToStd(key);
        }

        void ExpectInterval(const TextCell& cell, JsonView json, StringView key, const String& where, bool paired) {
            const JsonView interval = Member(json, key);
            EXPECT_EQ(WrittenText(cell.value), Written(Number(interval, "mean"))) << where.c_str() << " " << ToStd(key);
            EXPECT_EQ(cell.hasHalf, Flag(interval, "hasInterval")) << where.c_str() << " " << ToStd(key);
            if (cell.hasHalf) {
                EXPECT_EQ(cell.half, Written(Number(interval, "half"))) << where.c_str() << " " << ToStd(key);
            } else {
                EXPECT_EQ(Number(interval, "half"), 0.0) << where.c_str() << " " << ToStd(key);
            }
            EXPECT_EQ(cell.significant, paired && Flag(interval, "significant")) << where.c_str() << " " << ToStd(key);
            EXPECT_EQ(Has(interval, "significant"), paired) << where.c_str() << " " << ToStd(key);
        }

        /// Every float of the document is finite, already rounded to the document's precision and no negative zero.
        void ExpectCleanNumbers(JsonView json) {
            if (json.IsNumber() && !json.IsInteger()) {
                const double value = json.AsDouble().value_or(0.0);
                EXPECT_TRUE(std::isfinite(value));
                EXPECT_EQ(std::round(value * kScale) / kScale, value);
                EXPECT_FALSE(value == 0.0 && std::signbit(value));
            } else if (json.IsObject()) {
                for (const JsonMember member : json.Members()) {
                    ExpectCleanNumbers(member.value);
                }
            } else if (json.IsArray()) {
                for (const JsonView item : json.Items()) {
                    ExpectCleanNumbers(item);
                }
            }
        }

        void ExpectMainRow(const Vector<TextCell>& cells, JsonView json, const String& where) {
            ASSERT_EQ(cells.size(), kMainCells) << where.c_str();
            EXPECT_EQ(cells[0].value, Format("{}", Whole(json, "hands"))) << where.c_str();
            ExpectInterval(cells[1], json, "winPercent", where, false);
            ExpectInterval(cells[2], json, "pointsPerHand", where, false);
            ExpectPlain(cells[3], json, "drawnPercent", where);
            ExpectPlain(cells[4], json, "declaredPercent", where);
            ExpectPlain(cells[5], json, "avgWinScore", where);
        }

        void ExpectOthersRow(const Vector<TextCell>& cells, JsonView json, const String& where) {
            ASSERT_EQ(cells.size(), kMainCells) << where.c_str();
            EXPECT_EQ(cells[0].value, Format("{}", Whole(json, "hands"))) << where.c_str();
            ExpectPlain(cells[1], json, "winPercent", where);
            ExpectPlain(cells[2], json, "pointsPerHand", where);
            ExpectPlain(cells[3], json, "drawnPercent", where);
            ExpectPlain(cells[4], json, "declaredPercent", where);
            ExpectPlain(cells[5], json, "avgWinScore", where);
        }

        void ExpectEndsRow(const Vector<TextCell>& cells, JsonView json, const String& where) {
            ASSERT_EQ(cells.size(), kEndsCells) << where.c_str();
            ExpectInterval(cells[0], json, "gaveWinPercent", where, false);
            ExpectPlain(cells[1], json, "selfDrawPercentOfWins", where);
            ExpectInterval(cells[2], json, "standingScore", where, false);
            ExpectPlain(cells[3], json, "pointsPerLostHand", where);
        }

        void ExpectEndsOthersRow(const Vector<TextCell>& cells, JsonView json, const String& where) {
            ASSERT_EQ(cells.size(), kEndsCells) << where.c_str();
            ExpectPlain(cells[0], json, "gaveWinPercent", where);
            ExpectPlain(cells[1], json, "selfDrawPercentOfWins", where);
            ExpectPlain(cells[2], json, "standingScore", where);
            ExpectPlain(cells[3], json, "pointsPerLostHand", where);
        }

        /// The two paired tables of the text against the `paired` members of the focus players after the first.
        void ExpectPairedTables(const Vector<String>& lines, JsonView focusList) {
            const size_t rows = focusList.Size() - 1;
            const String baseline = TextOf(At(focusList, 0), "name");
            const String pointsTitle = Format("paired difference against {} (the same seeds)", baseline);
            const String endsTitle = Format("paired difference against {} (the same seeds), how the hands end", baseline);
            const Vector<String> pointsRows = RowsUnder(lines, pointsTitle, rows);
            const Vector<String> endsRows = RowsUnder(lines, endsTitle, rows);
            ASSERT_EQ(pointsRows.size(), rows);
            ASSERT_EQ(endsRows.size(), rows);
            for (size_t index = 0; index < rows; ++index) {
                const JsonView paired = Member(At(focusList, index + 1), "paired");
                const String where = Format("paired {}", index + 1);
                EXPECT_EQ(TextOf(paired, "against"), baseline);
                const Vector<TextCell> points = CellsOf(pointsRows[index], kNameTokens);
                ASSERT_EQ(points.size(), kPairedCells) << where.c_str();
                ExpectInterval(points[0], paired, "pointsPerHand", where, true);
                ExpectInterval(points[1], paired, "winPercent", where, true);
                const Vector<TextCell> ends = CellsOf(endsRows[index], kNameTokens);
                ASSERT_EQ(ends.size(), kPairedCells) << where.c_str();
                ExpectInterval(ends[0], paired, "gaveWinPercent", where, true);
                ExpectInterval(ends[1], paired, "standingScore", where, true);
            }
        }

        void ExpectTextAndDocumentAgree(const ArenaResult& result) {
            const ParsedDoc doc = DocumentOf(result);
            const JsonView focusList = Member(doc, "focus");
            ASSERT_EQ(focusList.Size(), result.focus.size());
            const Vector<String> lines = LinesOf(FormatArenaReport(result));
            const size_t rowCount = focusList.Size() * kRowsPerFocus;
            const Vector<String> main = MainRows(lines, rowCount);
            const Vector<String> ends = RowsUnder(lines, "how the hands end", rowCount);
            ASSERT_EQ(main.size(), rowCount);
            ASSERT_EQ(ends.size(), rowCount);
            for (size_t index = 0; index < focusList.Size(); ++index) {
                const JsonView focus = At(focusList, index);
                const String where = Format("focus {}", index);
                const Vector<String> tokens = Tokens(main[index * kRowsPerFocus]);
                ASSERT_FALSE(tokens.empty());
                EXPECT_EQ(tokens[0], TextOf(focus, "name"));
                ExpectMainRow(CellsOf(main[index * kRowsPerFocus], kNameTokens), focus, where);
                ExpectOthersRow(CellsOf(main[index * kRowsPerFocus + 1], kOthersLabelTokens), Member(focus, "others"), where);
                ExpectEndsRow(CellsOf(ends[index * kRowsPerFocus], kNameTokens), Member(focus, "ends"), where);
                ExpectEndsOthersRow(CellsOf(ends[index * kRowsPerFocus + 1], kOthersLabelTokens), Member(Member(focus, "ends"), "others"), where);
            }
            ExpectCleanNumbers(doc);
        }

        /// A golden file is one line and the newline the tool printed after it.
        String GoldenLine(const char* file) {
            const Path path = Path(__FILE__).Parent() / "golden" / file;
            String text = BECore::Tests::ReadFile(path);
            EXPECT_FALSE(text.empty()) << path.CStr();
            EXPECT_TRUE(!text.empty() && text.back() == '\n') << file;
            if (!text.empty() && text.back() == '\n') {
                text.pop_back();
            }
            return text;
        }

        class ArenaReportJsonTest : public ::testing::Test {
        protected:
            static void SetUpTestSuite() {
                BECore::Tests::EngineEnvironment::EnsureCoreServices();
            }
        };

    }  // namespace

    TEST_F(ArenaReportJsonTest, EveryCellOfTheTextReportIsInTheDocument) {
        const ArenaResult result = Play(ConfigOf({"normal", "normal:skipClaimPercent=20", "random"}, kFewSeeds));
        ExpectTextAndDocumentAgree(result);
        const ParsedDoc doc = DocumentOf(result);
        EXPECT_EQ(TextOf(doc, "format"), "bagi-arena-report");
        EXPECT_EQ(Whole(doc, "version"), kArenaReportJsonVersion);
        EXPECT_EQ(Whole(doc, "first"), static_cast<int64_t>(kFirstSeed));
        EXPECT_EQ(Whole(doc, "seeds"), kFewSeeds);
        EXPECT_EQ(Whole(doc, "handsPerFocus"), kFewSeeds * static_cast<int>(kSeatCount));
        EXPECT_EQ(TextOf(doc, "others"), "normal");
        const JsonView focusList = Member(doc, "focus");
        ASSERT_EQ(focusList.Size(), size_t{3});
        EXPECT_EQ(TextOf(At(focusList, 1), "name"), "normal:skipClaimPercent=20");
        EXPECT_EQ(TextOf(At(focusList, 2), "name"), "random");
        EXPECT_TRUE(Member(At(focusList, 0), "paired").IsNull());
        ExpectPairedTables(LinesOf(FormatArenaReport(result)), focusList);
    }

    TEST_F(ArenaReportJsonTest, OneFocusPlayerHasNoPairedRows) {
        const ArenaResult result = Play(ConfigOf({"normal"}, kFewSeeds));
        const ParsedDoc doc = DocumentOf(result);
        ASSERT_EQ(Member(doc, "focus").Size(), size_t{1});
        const JsonView paired = Member(At(Member(doc, "focus"), 0), "paired");
        EXPECT_TRUE(paired.IsValid() && paired.IsNull());
        ExpectTextAndDocumentAgree(result);
    }

    TEST_F(ArenaReportJsonTest, OneSeedHasNoIntervalAndNoNanOrInf) {
        const ArenaResult result = Play(ConfigOf({"normal", "random"}, kOneSeed));
        const String text = FormatArenaReportJson(result);
        for (const StringView word : {"nan", "inf", "NaN", "Infinity"}) {
            EXPECT_EQ(StringView(text).find(word), StringView::npos) << ToStd(word);
        }
        const ParsedDoc doc = DocumentOf(result);
        const JsonView first = At(Member(doc, "focus"), 0);
        EXPECT_FALSE(Flag(Member(first, "winPercent"), "hasInterval"));
        EXPECT_EQ(Number(Member(first, "winPercent"), "half"), 0.0);
        const JsonView paired = Member(At(Member(doc, "focus"), 1), "paired");
        for (const StringView key : {"pointsPerHand", "winPercent", "gaveWinPercent", "standingScore"}) {
            EXPECT_FALSE(Flag(Member(paired, key), "hasInterval")) << ToStd(key);
            EXPECT_EQ(Number(Member(paired, key), "half"), 0.0) << ToStd(key);
            EXPECT_FALSE(Flag(Member(paired, key), "significant")) << ToStd(key);
        }
        ExpectTextAndDocumentAgree(result);
    }

    TEST_F(ArenaReportJsonTest, TheBytesDoNotDependOnTheCallOrTheThreads) {
        ArenaConfig config = ConfigOf({"normal", "easy"}, kThreadSeeds);
        config.jobs = 1;
        const ArenaResult single = Play(config);
        EXPECT_EQ(FormatArenaReportJson(single), FormatArenaReportJson(single));
        EXPECT_FALSE(FormatArenaReportJson(single).empty());
        config.jobs = kThreadedJobs;
        const ArenaResult threaded = Play(config);
        EXPECT_EQ(FormatArenaReportJson(threaded), FormatArenaReportJson(single));
    }

    TEST_F(ArenaReportJsonTest, TimingIsNotInTheDocument) {
        ArenaConfig config = ConfigOf({"normal"}, kOneSeed);
        const String plain = FormatArenaReportJson(Play(config));
        config.timing = true;
        EXPECT_EQ(FormatArenaReportJson(Play(config)), plain);
    }

    // The files of `tests/golden/arena_*.json` are what `BagiMahjongArena --json` printed before the writer left the DOM (keys sorted by byte,
    // `null` members present, `0.0` kept): a key out of order, a member left out or a number printed another way changes the whole text.

    TEST_F(ArenaReportJsonTest, OneFocusPlayerIsTheBytesTheOldToolWrote) {
        const String text = FormatArenaReportJson(Play(ConfigOf({"normal"}, kFewSeeds)));
        EXPECT_EQ(text, GoldenLine("arena_single.json"));
        Tests::ExpectCanonical(text);
    }

    TEST_F(ArenaReportJsonTest, PairedFocusPlayersAreTheBytesTheOldToolWrote) {
        ArenaConfig config = ConfigOf({"normal", "normal:skipClaimPercent=20", "random"}, kFewSeeds);
        config.jobs = kThreadedJobs;
        const String text = FormatArenaReportJson(Play(config));
        EXPECT_EQ(text, GoldenLine("arena_paired.json"));
        Tests::ExpectCanonical(text);
    }

    TEST_F(ArenaReportJsonTest, ARunOfOneSeedIsTheBytesTheOldToolWrote) {
        const String text = FormatArenaReportJson(Play(ConfigOf({"normal", "random"}, kOneSeed)));
        EXPECT_EQ(text, GoldenLine("arena_one_seed.json"));
        Tests::ExpectCanonical(text);
    }

}  // namespace BECore::Mahjong::Arena
