#include <Common/TempPath.h>
#include <Mahjong/Arena/ArenaCli.h>
#include <Mahjong/Arena/ArenaPlayer.h>
#include <Mahjong/Arena/ArenaProfileFile.h>
#include <Mahjong/Game/BotFacts.h>
#include <Mahjong/Game/ComputerTurn.h>
#include <gtest/gtest.h>
#include <initializer_list>
#include <tests/ArenaTestSupport.h>

/// The bot profile files of the arena: the shipped template, what the reader refuses and the player `<level>@<file>`.
namespace BECore::Mahjong::Arena {

    using namespace ::BECore::Mahjong::Tests;

    namespace {

        constexpr const char* kNineKeys =
            R"(<botProfile><discard><key expr="1"/><key expr="2"/><key expr="3"/><key expr="4"/><key expr="5"/><key expr="6"/><key expr="7"/><key expr="8"/><key expr="9"/></discard></botProfile>)";

        bool Contains(const String& text, StringView part) {
            return StringView(text).find(part) != StringView::npos;
        }

        /// A level in which no knob has the value Normal gives it.
        LevelProfile NothingAsNormal() {
            LevelProfile profile;
            for (const ProfileKnob& knob : kProfileKnobs) {
                if (knob.percent != nullptr) {
                    profile.*(knob.percent) = kNormalProfile.*(knob.percent) == 0 ? 1 : 0;
                } else {
                    profile.*(knob.flag) = !(kNormalProfile.*(knob.flag));
                }
            }
            return profile;
        }

        LevelProfile WithoutRating(LevelProfile profile) {
            profile.rating = nullptr;
            return profile;
        }

        ArenaArgs ArgsOf(std::initializer_list<String> arguments) {
            Vector<StringView> views;
            for (const String& argument : arguments) {
                views.push_back(argument);
            }
            const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(Span<const StringView>(views.data(), views.size()));
            EXPECT_TRUE(parsed.has_value()) << (parsed.has_value() ? "" : parsed.error().c_str());
            return parsed.value_or(ArenaArgs{});
        }

        String PlayerError(const String& spec) {
            const std::expected<ArenaPlayer, String> player = ParseArenaPlayer(spec);
            EXPECT_FALSE(player.has_value()) << "\"" << ToStd(spec) << "\" should be refused";
            return player.has_value() ? String() : player.error();
        }

    }  // namespace

    TEST(ArenaProfileFileTest, TheShippedFileNamesEveryKnobAtNormalsValue) {
        const std::expected<ArenaProfile, String> file = ReadArenaProfile(ShippedProfilePath(), NothingAsNormal());
        ASSERT_TRUE(file.has_value()) << file.error().c_str();

        EXPECT_TRUE(WithoutRating(file->profile) == kNormalProfile) << "a knob is missing from the file or is not Normal's";
        ASSERT_NE(file->rating, nullptr);
        EXPECT_EQ(file->profile.rating, &file->rating->rating);
        EXPECT_FALSE(file->rating->rating.discard.empty());
        EXPECT_FALSE(file->rating->rating.wait.empty());
    }

    TEST(ArenaProfileFileTest, AFileOfKnobsAloneKeepsTheRestOfTheLevelAndTheOrdersOfTheCode) {
        const std::expected<ArenaProfile, String> file = ParseArenaProfile(R"(<botProfile><knobs skipClaimPercent="7" readDanger="1"/></botProfile>)", kEasyProfile);
        ASSERT_TRUE(file.has_value()) << file.error().c_str();

        LevelProfile expected = kEasyProfile;
        expected.skipClaimPercent = 7;
        expected.readDanger = true;
        EXPECT_TRUE(WithoutRating(file->profile) == expected);
        EXPECT_TRUE(file->rating->rating.discard.empty());
        EXPECT_TRUE(file->rating->rating.wait.empty());
    }

    TEST(ArenaProfileFileTest, AnOrderTakesItsKeysInTheOrderOfTheFileUpToTheBound) {
        const std::expected<ArenaProfile, String> file = ParseArenaProfile(
            R"(<botProfile><wait><key expr="1"/><key expr="2"/><key expr="3"/><key expr="4"/><key expr="5"/><key expr="6"/><key expr="7"/><key expr="8"/></wait></botProfile>)", kNormalProfile);
        ASSERT_TRUE(file.has_value()) << file.error().c_str();

        const BotOrder& wait = file->rating->rating.wait;
        ASSERT_EQ(wait.size(), kBotOrderKeyMax);
        const Context context(GetBotFactsDecl().declaration);
        for (size_t index = 0; index < wait.size(); ++index) {
            EXPECT_EQ(wait[index].Evaluate(context), static_cast<int32_t>(index + 1));
        }
        EXPECT_TRUE(file->rating->rating.discard.empty());
    }

    TEST(ArenaProfileFileTest, EveryDefectOfAFileIsAnErrorThatNamesWhereItIs) {
        struct Case {
            const char* text;
            const char* words;
        };
        constexpr Case kCases[] = {
            {"", "not an XML document"},
            {"<botProfile><discard></botProfile>", "not an XML document"},
            {"<botProfile/><botProfile/>", "more than one root element"},
            {"<rules/>", "the root element is <rules>, not <botProfile>"},
            {R"(<botProfile name="a"/>)", "<botProfile>: unknown attribute \"name\""},
            {"<botProfile>words</botProfile>", "<botProfile>: text is not expected here"},
            {"<botProfile><claim/></botProfile>", "<botProfile>: unknown element <claim>"},
            {"<botProfile><knobs/><knobs/></botProfile>", "<knobs> is written twice"},
            {R"(<botProfile><discard><key expr="1"/></discard><discard><key expr="1"/></discard></botProfile>)", "<discard> is written twice"},
            {"<botProfile><knobs><wKeep/></knobs></botProfile>", "<knobs>: a knob is an attribute"},
            {R"(<botProfile><knobs wKeeps="1"/></botProfile>)", "<knobs>: unknown knob \"wKeeps\""},
            {R"(<botProfile><knobs skipClaimPercent="101"/></botProfile>)", "<knobs>: the value 101 of \"skipClaimPercent\" is outside 0..100"},
            {R"(<botProfile><knobs readDanger="yes"/></botProfile>)", "<knobs>: the value \"yes\" of \"readDanger\" is no whole number"},
            {R"(<botProfile><knobs wKeep="1" wKeep="2"/></botProfile>)", "<knobs>: knob \"wKeep\" is set twice"},
            {"<botProfile><discard/></botProfile>", "<discard>: an order needs a <key>"},
            {R"(<botProfile><wait first="1"><key expr="1"/></wait></botProfile>)", "<wait>: unknown attribute \"first\""},
            {"<botProfile><wait>words</wait></botProfile>", "<wait>: text is not expected here"},
            {R"(<botProfile><wait><rank expr="1"/></wait></botProfile>)", "<wait>: unknown element <rank>"},
            {"<botProfile><wait><key/></wait></botProfile>", "<wait> key 1: no \"expr\""},
            {R"(<botProfile><wait><key expr="1" weight="2"/></wait></botProfile>)", "<wait> key 1: unknown attribute \"weight\""},
            {R"(<botProfile><wait><key expr="1" expr="2"/></wait></botProfile>)", "<wait> key 1: \"expr\" is written twice"},
            {R"(<botProfile><wait><key expr="1"><key expr="2"/></key></wait></botProfile>)", "<wait> key 1: a key holds nothing"},
            {kNineKeys, "<discard>: more than 8 keys"},
            {R"(<botProfile><discard><key expr="1"/><key expr="candidate.rank + candidate.colour"/></discard></botProfile>)", "<discard> key 2: "},
            {R"(<botProfile><discard><key expr="candidate.rank + candidate.colour"/></discard></botProfile>)", "(column 18)"},
            {R"(<botProfile><discard><key expr="candidate.suited"/></discard></botProfile>)", "<discard> key 1: "},
            {R"(<botProfile><discard><key expr="view.liveCount"/></discard></botProfile>)", "<discard> key 1: "},
        };
        for (const Case& test : kCases) {
            const std::expected<ArenaProfile, String> file = ParseArenaProfile(test.text, kNormalProfile);
            ASSERT_FALSE(file.has_value()) << test.text;
            EXPECT_TRUE(Contains(file.error(), test.words)) << test.text << "\n" << file.error().c_str();
        }
        const String huge(ReaderLimits::kMaxXmlDocumentBytes + 1, ' ');
        const std::expected<ArenaProfile, String> file = ParseArenaProfile(huge, kNormalProfile);
        ASSERT_FALSE(file.has_value());
        EXPECT_TRUE(Contains(file.error(), "larger than the limit")) << file.error().c_str();
    }

    TEST(ArenaProfileFileTest, APlayerOfAFilePlaysTheLevelWithTheFileOverIt) {
        const String spec = Format("easy@{}", ShippedProfilePath());
        const ArenaPlayer player = PlayerOfSpec(spec);

        EXPECT_EQ(player.name, spec);
        EXPECT_FALSE(player.random);
        EXPECT_EQ(player.oracle, OracleKind::None);
        EXPECT_TRUE(WithoutRating(player.profile) == kNormalProfile);
        ASSERT_NE(player.rating, nullptr);
        EXPECT_EQ(player.profile.rating, &player.rating->rating);
    }

    TEST(ArenaProfileFileTest, APathMayHoldTheMarkersOfTheGrammar) {
        const BECore::Tests::TestTempFolder folder("ArenaProfile");
        const String path = folder.Write("a@b=c.xml", "<botProfile/>");

        const ArenaArgs parsed = ArgsOf({Format("--focus=easy:skipClaimPercent=20,5@{}", path)});

        ASSERT_EQ(parsed.config.focus.size(), size_t{2});
        EXPECT_EQ(parsed.config.focus[0].name, "easy:skipClaimPercent=20");
        EXPECT_EQ(parsed.config.focus[1].name, Format("5@{}", path));
    }

    TEST(ArenaProfileFileTest, AListOfPlayersTakesFilePlayersAmongTheOthers) {
        const String file = Format("normal@{}", ShippedProfilePath());

        const ArenaArgs parsed = ArgsOf({Format("--focus=normal,{},easy:skipClaimPercent=20,skipDeclarationPercent=5", file), Format("--others={}", file)});

        ASSERT_EQ(parsed.config.focus.size(), size_t{3});
        EXPECT_EQ(parsed.config.focus[0].profile.rating, nullptr);
        EXPECT_EQ(parsed.config.focus[1].name, file);
        EXPECT_NE(parsed.config.focus[1].profile.rating, nullptr);
        EXPECT_EQ(parsed.config.focus[2].profile.skipDeclarationPercent, 5);
        EXPECT_EQ(parsed.config.others.name, file);
        EXPECT_NE(parsed.config.others.profile.rating, nullptr);
    }

    TEST(ArenaProfileFileTest, AFileOverAPlayerThatKeepsTheNetworkIsRefused) {
        const BECore::Tests::TestTempFolder folder("ArenaProfile");
        const String knob = folder.Write("knob.xml", R"(<botProfile><knobs classicNet="1"/></botProfile>)");
        const String order = folder.Write("order.xml", R"(<botProfile><knobs classicNet="1"/><wait><key expr="wait.copies"/></wait></botProfile>)");
        for (const String& spec : {Format("7@{}", knob), Format("8@{}", order)}) {
            const String error = PlayerError(spec);
            EXPECT_TRUE(Contains(error, spec)) << error.c_str();
            EXPECT_TRUE(Contains(error, "classicNet=0")) << error.c_str();
        }
    }

    TEST(ArenaProfileFileTest, OnlyALevelTakesAFileAndThePathEndsThePlayer) {
        const String path = ShippedProfilePath();
        for (const char* head : {"random", "oracle-hands", "hard", "11", "normal:readDanger=1", ""}) {
            const String error = PlayerError(Format("{}@{}", head, path));
            EXPECT_TRUE(Contains(error, "a profile file goes over a level")) << head << ": " << error.c_str();
        }
        for (const String& spec : {String("normal@"), String("normal@profile.txt"), Format("normal@{}:readDanger=1", path), Format("normal@{},readDanger=1", path)}) {
            const String error = PlayerError(spec);
            EXPECT_TRUE(Contains(error, "ends in .xml (knobs are written in the file)")) << spec.c_str() << ": " << error.c_str();
        }
        // A part that only sets a knob goes on the player before it, so it ends up behind the path.
        const String knobAfter = Format("--focus=normal@{},readDanger=1", path);
        const StringView arguments[] = {knobAfter};
        const std::expected<ArenaArgs, String> parsed = ParseArenaArgs(arguments);
        ASSERT_FALSE(parsed.has_value());
        EXPECT_TRUE(Contains(parsed.error(), "knobs are written in the file")) << parsed.error().c_str();
    }

    TEST(ArenaProfileFileTest, AWrongFileEndsTheRunNamingTheFileTheElementAndTheColumn) {
        const BECore::Tests::TestTempFolder folder("ArenaProfile");
        const String path = folder.Write("bad.xml", R"(<botProfile><wait><key expr="wait.copies + 1.5"/></wait></botProfile>)");
        const String missing = folder.PathOf("missing.xml");

        for (const String& file : {path, missing}) {
            const String focus = Format("--focus=normal,normal@{}", file);
            const StringView arguments[] = {focus};
            ArenaCliOutput output;
            EXPECT_EQ(RunArenaCli(arguments, output), kExitBadArguments);
            EXPECT_TRUE(output.out.empty()) << output.out.c_str();
            EXPECT_TRUE(Contains(output.err, Format("--focus: bot profile \"{}\": ", file))) << output.err.c_str();
        }
        const String error = PlayerError(Format("normal@{}", path));
        EXPECT_TRUE(Contains(error, "<wait> key 1: ")) << error.c_str();
        EXPECT_TRUE(Contains(error, "(column ")) << error.c_str();
    }

    TEST(ArenaProfileFileTest, ACopyOfAPlayerKeepsTheRatingAlive) {
        const BECore::Tests::TestTempFolder folder("ArenaProfile");
        const String path = folder.Write("last.xml", R"xml(<botProfile><discard><key expr="candidate.rank * 100 + select(candidate.suit == Characters, 1, 0)"/></discard></botProfile>)xml");
        Optional<ArenaPlayer> original = PlayerOfSpec(Format("normal@{}", path));

        const ArenaPlayer copy = *original;
        original.reset();

        ASSERT_NE(copy.rating, nullptr);
        ASSERT_EQ(copy.profile.rating, &copy.rating->rating);
        const TableView view = MakeTableView(MakeModel(SpecOf("1p 2p 3p 4p 5p 6p 7p 8p 1s 4s 7s 2m 9m", "Ew")), kSeat0);
        MahjongRng rng(1);
        EXPECT_EQ(ChooseTurnAction(view, rng, copy.profile), HandAction::MakeDiscard(T("9m")));
    }

}  // namespace BECore::Mahjong::Arena
