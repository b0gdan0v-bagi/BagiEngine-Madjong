#include <BECore/UI/UIDropdown.h>
#include <BECore/UI/UIVars.h>
#include <Events/SDLEvents.h>
#include <Mahjong/Components/MahjongOnlineComponent.h>
#include <Mahjong/Game/ComputerLevel.h>
#include <Mahjong/Online/OnlineWire.h>
#include <Mahjong/Online/OnlineWords.h>
#include <Mahjong/Online/Rating.h>
#include <Mahjong/Online/TextEntry.h>
#include <Mahjong/Table/RulePresetWords.h>
#include <Mahjong/Table/Words.h>
#include <Rooms/RoomLimits.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/StringsTestSupport.h>

/**
 * The node files `Online` and `OnlineEntry` of the shipped scene (`config/nodes/MahjongOnline.xml`, `MahjongOnlineEntry.xml`): the
 * actions and values of their controls, their words in the languages, and the size matrix over every page as `MahjongOnlineComponent`
 * shows it in a room of the in-memory hub or on the way to one, with the longest texts in place of the ones it wrote.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr const char* kOnline = "Online";
        constexpr const char* kEntry = "OnlineEntry";
        /// The air kept each side of the caption of a pad key, one character in a key of 25 units in the narrowest canvas: the 8 of a word's button would leave a letter no room.
        constexpr float kKeyAir = 4.0f;
        constexpr size_t kListRows = 3;
        constexpr float kFullOptionHeight = 56.0f;
        /// The longest a name can be, which the value of a field shows whole. The widest letter of the pad of the language repeats up to it.
        constexpr size_t kNameBytes = RoomLimits::kMaxNameBytes;
        /// A person's seat row holds the seat's number, the name and what is said of it (away, unrated, the rating), and in a canvas of 262 units the text has about 220 of them: a name
        /// longer than this many bytes of wide letters is cut at the smallest text size (it is the player's text, not a word of the game).
        constexpr size_t kSeatNameBytes = 10;
        /// As wide as a rating can be.
        constexpr int kWidestRating = kMaxRating;
        /// A host's name on a room row shares two lines with the listing's facts ("3 free, Equal East, 16 hands, level 8, hints") in a canvas of 230 units: wider names lose the end of the facts.
        constexpr size_t kListNameBytes = 6;
        /// As wide as any the `Host` form offers.
        constexpr int kLongestTurnLimitSeconds = kDefaultTurnLimitSeconds;

        /// The lines that take the place under the title, one at a time.
        const char* const kInfoLines[] = {"OnlineNotice", "OnlineStatus", "OnlineWaiting", "OnlineHostLine", "OnlineRulesLine"};

        /// The widest character of @p candidates by the number of code points of a text of it, which is how a line is measured; here the longest text in a language is wanted,
        /// so the first of the pad.
        String RepeatedLetter(const UIStrings& strings, size_t bytes) {
            const Vector<String> pad = TextEntry(TextEntry::Kind::Name).Pad(strings);
            const String& letter = At(pad, 0);
            String name;
            while (!letter.empty() && name.size() + letter.size() <= bytes) {
                name += letter;
            }
            return name;
        }

        /// The offered preset whose name is the longest in the language of @p strings.
        StringView PresetOfTheLongestName(const UIStrings& strings) {
            StringView preset;
            size_t most = 0;
            for (const RulePresetWords& words : OfferedRulePresets()) {
                const size_t length = Utf8::CountCodePoints(RulePresetName(strings, words.preset));
                if (length > most) {
                    most = length;
                    preset = words.preset;
                }
            }
            return preset;
        }

        /// The longest of the lobby lines that say @p keys, each with the rules and a turn time of the room before it.
        template <size_t kCount>
        String LongestLobbyLine(const UIStrings& strings, const StringView (&keys)[kCount]) {
            Vector<String> lines;
            for (const StringView key : keys) {
                lines.push_back(OnlineLobbyLine(strings, PresetOfTheLongestName(strings), kLongestTurnLimitSeconds, Tr(strings, key)));
            }
            return LongestText(lines);
        }

    }  // namespace

    class MahjongHudOnlineTest : public MahjongOnlineTableTestBase {
    protected:
        void Prepare() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->CloseSetup();
            Draw();
        }

        const OnlineScreens& Screens() const {
            return Require(MahjongOnlineComponent::GetActive()).Screens();
        }

        /// Whether the element is shown: the style is asked, as a hidden canvas keeps the rects of its last layout.
        bool ItemShown(const char* node, const char* element) const {
            const UIElement* found = Element(node, element);
            return found != nullptr && found->style.visible;
        }

        /// `Setup` over a started match, then the panel opened by its button, as a player does it.
        void OpenPanel() {
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->OpenSetup();
            Draw();
            ASSERT_TRUE(ClickElement("Setup", "SetupOnline"));
            Frame();
            ASSERT_EQ(Screens().Page(), OnlinePage::Menu);
        }

        /// A click on a control of the panel and the frame in which the component answers it.
        void Press(const char* node, const char* element) {
            ASSERT_TRUE(ClickElement(node, element)) << element;
            Frame();
        }

        void PressEscape() {
            SDLEvents::KeyDownEvent::Emit(SDLK_ESCAPE, SDL_Keymod{SDL_KMOD_NONE}, false);
            Frame();
        }

        /// Another person hosts a room that others can list.
        void HostAnOpenRoom(const char* name) {
            _others.push_back(MakeUnique<HubPlayer>(_world));
            HubPlayer& host = *_others.back();
            ASSERT_TRUE(host.Client().Host(kUrl, name, OnlineRoomOptions{kShortMatchHands, kMinLevel, true, true}));
            ASSERT_TRUE(PumpUntil([&] { return host.Client().Stage() == OnlineStage::Lobby; }));
        }

        void SetCanvasShown(const char* node, bool shown) {
            Scene* scene = TableScene();
            ASSERT_NE(scene, nullptr);
            ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*scene, PoolString::Intern(node), shown));
        }

        /// The longest text each variable of the panel can have in the current language: the notices by code points among every known code, the seat texts among every
        /// occupant, a name of the full length, a room code of the widest letters, the keys of the widest pad.
        void SetWorstVars() const {
            const UIStrings& strings = CoreManager::GetUIStrings();
            UIVars& vars = CoreManager::GetUIVars();
            vars.Set("onlineNotice"_intern, StringView(LongestText(OnlineNoticeTexts(strings))));
            vars.Set("onlineStatus"_intern,
                     StringView(LongestText({Tr(strings, kOnlineConnectingKey), Tr(strings, kOnlineReconnectingKey), Tr(strings, kOnlineBrowsingKey), Tr(strings, kOnlineNoRoomsKey)})));
            // A room row: the widest name that is kept whole elsewhere and every fact the listing can carry
            const StringView preset = PresetOfTheLongestName(strings);
            const String facts = Format("{}, {}, {}, {}, {}, {}", Tr(strings, "online.rooms.free", {{"n", "3"}}), RulePresetName(strings, preset),
                                        Tr(strings, "online.rooms.turnLimit", {{"n", Format("{}", kLongestTurnLimitSeconds)}}), Tr(strings, "online.rooms.hands", {{"n", "16"}}),
                                        Tr(strings, "online.rooms.level", {{"n", "8"}}), Tr(strings, "online.rooms.hints"));
            const String row = Tr(strings, "online.rooms.row", {{"host", StringView(RepeatedLetter(strings, kListNameBytes))}, {"facts", StringView(facts)}});
            for (size_t index = 0; index < kListRows; ++index) {
                vars.Set(PoolString::Intern(Format("onlineListRow{}", index)), StringView(row));
            }
            vars.Set("onlineMore"_intern, StringView(Tr(strings, "online.rooms.page", {{"n", "2"}, {"m", "9"}})));

            const String name = RepeatedLetter(strings, kNameBytes);
            const String seatName = RepeatedLetter(strings, kSeatNameBytes);
            const StringView hostKeys[] = {kOnlineLobbyHintsAllowedKey, kOnlineLobbyHintsOffKey};
            vars.Set("onlineHostLine"_intern, StringView(LongestLobbyLine(strings, hostKeys)));
            const StringView guestKeys[] = {kOnlineWaitHostKey, kOnlineWaitHostHintsAllowedKey, kOnlineWaitHostHintsOffKey};
            vars.Set("onlineWaiting"_intern, StringView(LongestLobbyLine(strings, guestKeys)));
            Vector<String> ruleLines;
            for (const RulePresetWords& words : OfferedRulePresets()) {
                ruleLines.push_back(RulePresetLine(strings, words.preset));
            }
            vars.Set("onlineRulesLine"_intern, StringView(LongestText(ruleLines)));
            Vector<String> levelCaptions;
            for (int level = kMinLevel; level <= kMaxLevel; ++level) {
                levelCaptions.push_back(OnlineLevelRatingText(strings, level));
            }
            vars.Set("onlineLevelRating"_intern, StringView(LongestText(levelCaptions)));
            vars.Set("onlineRules"_intern, preset);
            Vector<String> people;
            for (const bool mine : {false, true}) {
                for (const bool connected : {false, true}) {
                    people.push_back(OnlineSeatText(strings, BECore::SeatKind::Human, seatName, mine, connected, kWidestRating, false));
                }
            }
            people.push_back(OnlineSeatText(strings, BECore::SeatKind::Human, seatName, true, true, std::nullopt, true));
            const Vector<String> others = {OnlineSeatText(strings, BECore::SeatKind::Computer, {}, false, true, std::nullopt, false),
                                           OnlineSeatText(strings, BECore::SeatKind::Empty, {}, false, true, std::nullopt, false)};
            // `Sit here` stands beside a free seat only, so a person's text never shares its row with it
            for (Seat seat = 0; seat < kSeatCount; ++seat) {
                const bool offered = ItemShown(kOnline, Format("OnlineSit{}", seat).c_str());
                vars.Set(PoolString::Intern(Format("onlineSeat{}", seat)), StringView(LongestText(offered ? others : people)));
            }
            vars.Set("onlineCopy"_intern, StringView(LongestText({Tr(strings, kOnlineCopyKey), Tr(strings, kOnlineCopiedKey), Tr(strings, kOnlineCopyFailedKey)})));
            vars.Set("onlineEntryNote"_intern, StringView(LongestText({Tr(strings, kOnlinePasteNotCodeKey), Tr(strings, kOnlinePasteEmptyKey), Tr(strings, kOnlinePasteRefusedKey)})));
            vars.Set("onlineName"_intern, StringView(name));
            vars.Set("onlineEntryValue"_intern, StringView(name));
            vars.Set("onlineCode"_intern, "WWWWW");
            vars.Set("onlineRoom"_intern, "WWWWW");

            const Vector<String> pad = TextEntry(TextEntry::Kind::Name).Pad(strings);
            ASSERT_FALSE(pad.empty());
            for (size_t key = 0; key < TextEntry::kPadMaxKeys; ++key) {
                vars.Set(PoolString::Intern(Format("padKey{}", key)), StringView(pad[key % pad.size()]));
            }
        }

        /// The canvas as it is passes the matrix, every word fits in the outputs and on the whole matrix.
        void ExpectTheCanvasFits(const char* node, float air = kButtonAir) {
            Draw();
            ExpectPassesTheMatrix(node, EngineTouchMinimum());
            for (const ViewSize& output : kWordOutputs) {
                ExpectWordsFit(node, output.width, output.height, air);
            }
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas(node)), air);
            EXPECT_TRUE(cut.empty()) << node << ": " << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
            Draw();  // the checks laid the canvas out for other windows: the next click needs the rects of this one
        }

        /// The page the component shows now passes the matrix in every language with the longest texts, with each line that can stand
        /// under the title and with none. The visibility of the lines is put back: the component writes one only when it changes.
        void ExpectThePageFitsWithTheLongestTexts(const char* page) {
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(Format("{} {}", page, language.ToStringView().data()).c_str());
                Frame();  // the component words the page in this language, so the longest texts go in after it
                SetWorstVars();
                const auto canvas = Canvas(kOnline);
                ASSERT_TRUE(canvas);
                Array<bool, std::size(kInfoLines)> shown{};
                for (size_t i = 0; i < std::size(kInfoLines); ++i) {
                    shown[i] = ItemShown(kOnline, kInfoLines[i]);
                }
                // The index past the last line shows none
                for (size_t line = 0; line <= std::size(kInfoLines); ++line) {
                    SCOPED_TRACE(line < std::size(kInfoLines) ? kInfoLines[line] : "no line");
                    for (size_t i = 0; i < std::size(kInfoLines); ++i) {
                        ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(kInfoLines[i]), i == line)) << kInfoLines[i];
                    }
                    ExpectTheCanvasFits(kOnline);
                }
                for (size_t i = 0; i < std::size(kInfoLines); ++i) {
                    ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(kInfoLines[i]), shown[i])) << kInfoLines[i];
                }
            });
        }

        /// The keys of the pad that are shown are touch targets at the design size; returns how many are shown.
        size_t ExpectTheShownKeysAreTouchTargets() {
            const auto canvas = Canvas(kEntry);
            EXPECT_TRUE(canvas);
            if (!canvas) {
                return 0;
            }
            canvas->UpdateLayout(kViewWidth, kViewHeight);
            size_t shown = 0;
            for (size_t key = 0; key < TextEntry::kPadMaxKeys; ++key) {
                const String name = Format("PadKey{}", key);
                if (ItemShown(kEntry, name.c_str())) {
                    ++shown;
                    EXPECT_GE(Require(Element(kEntry, name.c_str())).rect.h, kMinControlHeight) << name.c_str() << " at the design size";
                }
            }
            return shown;
        }

        String Text(const char* node, const char* element) const {
            return DisplayText(Element(node, element));
        }
    };

    TEST_F(MahjongHudOnlineTest, BothCanvasesAreModalScreenCanvasesWithAFloorAndHiddenAtTheStart) {
        ASSERT_NO_FATAL_FAILURE(Prepare());
        for (const char* node : {kOnline, kEntry}) {
            const auto canvas = Canvas(node);
            ASSERT_TRUE(canvas) << node;
            canvas->UpdateLayout(kViewWidth, kViewHeight);  // the reflected fields of the component reach the layout on its first update
            const UICanvasScaleParams& params = canvas->GetLayout().params;
            EXPECT_EQ(params.space, CanvasSpace::Screen) << node;
            EXPECT_EQ(params.scaleMode, CanvasScaleMode::ScaleWithScreen) << node;
            EXPECT_GE(params.minScale, 0.6f) << node << ": a 56 unit control stays above 32 px";
            EXPECT_FALSE(canvas->TakesInput()) << node << " is hidden until the component shows it";
        }
        ASSERT_NO_FATAL_FAILURE(SetCanvasShown(kOnline, true));
        Draw();
        EXPECT_TRUE(Require(Canvas(kOnline)).TakesInput());
        EXPECT_NE(Element(kOnline, "OnlineDim"), nullptr);
    }

    TEST_F(MahjongHudOnlineTest, EveryControlCarriesItsActionAndItsValue) {
        ASSERT_NO_FATAL_FAILURE(Prepare());
        struct Control {
            const char* node;
            String element;
            const char* action;
            String value;
        };
        Vector<Control> controls = {
            {kOnline, "OnlineClose", "MahjongOnlineClose", ""},
            {kOnline, "OnlineMenuHost", "MahjongOnlineHost", ""},
            {kOnline, "OnlineMenuJoin", "MahjongOnlineJoin", ""},
            {kOnline, "OnlineMenuReturn", "MahjongOnlineResume", ""},
            {kOnline, "OnlineMenuRooms", "MahjongOnlineRooms", ""},
            {kOnline, "OnlineOpenCode", "MahjongOnlineOpen", "code"},
            {kOnline, "OnlineOpenOpen", "MahjongOnlineOpen", "open"},
            {kOnline, "OnlineRefresh", "MahjongOnlineRefresh", ""},
            {kOnline, "OnlineMore", "MahjongOnlineMore", ""},
            {kOnline, "OnlineRoomsHost", "MahjongOnlineRoomsHost", ""},
            {kOnline, "OnlineRoomsBack", "MahjongOnlineBack", ""},
            {kOnline, "OnlineName", "MahjongOnlineField", "name"},
            {kOnline, "OnlineCode", "MahjongOnlineField", "code"},
            {kOnline, "OnlineHands16", "MahjongOnlineHands", "16"},
            {kOnline, "OnlineHands8", "MahjongOnlineHands", "8"},
            {kOnline, "OnlineCreate", "MahjongOnlineCreate", ""},
            {kOnline, "OnlineHintsAllowed", "MahjongOnlineHints", "allowed"},
            {kOnline, "OnlineHintsOff", "MahjongOnlineHints", "off"},
            {kOnline, "OnlineTurn0", "MahjongOnlineTurn", "0"},
            {kOnline, "OnlineTurn30", "MahjongOnlineTurn", "30"},
            {kOnline, "OnlineTurn60", "MahjongOnlineTurn", "60"},
            {kOnline, "OnlineEnter", "MahjongOnlineEnter", ""},
            {kOnline, "OnlineStart", "MahjongOnlineStart", ""},
            {kOnline, "OnlineLeave", "MahjongOnlineLeave", ""},
            {kEntry, "EntryDelete", "MahjongOnlineBackspace", ""},
            {kEntry, "EntryDone", "MahjongOnlineDone", ""},
            {kOnline, "OnlineCopy", "MahjongOnlineCopy", ""},
            {kOnline, "OnlineTitleLobby", "MahjongOnlineCopy", ""},
            {kEntry, "EntryPaste", "MahjongOnlinePaste", ""},
        };
        for (Seat seat = 0; seat < kSeatCount; ++seat) {
            controls.push_back({kOnline, Format("OnlineSit{}", seat).c_str(), "MahjongOnlineSit", Format("{}", seat).c_str()});
        }
        for (size_t row = 0; row < kListRows; ++row) {
            controls.push_back({kOnline, Format("OnlineRoomRow{}", row).c_str(), "MahjongOnlineJoinListed", Format("{}", row).c_str()});
        }
        for (const Control& control : controls) {
            const UIElement* element = Element(control.node, control.element.c_str());
            ASSERT_NE(element, nullptr) << control.element;
            EXPECT_EQ(ButtonAction(element), PoolString::Intern(control.action)) << control.element;
            EXPECT_EQ(ButtonValue(element), PoolString::Intern(control.value.c_str())) << control.element;
        }
        // The pad: key i sends the index i, in rows of eight
        for (size_t key = 0; key < TextEntry::kPadMaxKeys; ++key) {
            const UIElement* element = Element(kEntry, Format("PadKey{}", key).c_str());
            ASSERT_NE(element, nullptr) << key;
            EXPECT_EQ(ButtonAction(element), "MahjongOnlineKey"_intern) << key;
            EXPECT_EQ(ButtonValue(element), PoolString::Intern(Format("{}", key).c_str())) << key;
        }
        const auto* level = Element(kOnline, "OnlineLevel");
        ASSERT_NE(level, nullptr);
        ASSERT_NE(level->Cast<UIDropdown>(), nullptr);
        EXPECT_EQ(level->Cast<UIDropdown>()->action, "MahjongOnlineLevel"_intern);
        for (const ComputerLevel computerLevel : kAllLevels) {
            const int number = LevelNumber(computerLevel);
            const UIElement* option = Element(kOnline, Format("OnlineLevel{}", number).c_str());
            ASSERT_NE(option, nullptr) << number;
            EXPECT_EQ(ButtonValue(option), PoolString::Intern(LevelText(computerLevel))) << number;
        }
        EXPECT_EQ(Element(kOnline, Format("OnlineLevel{}", kMaxLevel + 1).c_str()), nullptr) << "no option beyond the scale";
    }

    TEST_F(MahjongHudOnlineTest, TheRulesOfTheHostFormAreThePresetsOfTheWordTableInItsOrderWithTheirNamesInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(Prepare());
        ASSERT_NO_FATAL_FAILURE(SetCanvasShown(kOnline, true));
        const UIElement* rules = Element(kOnline, "OnlineRules");
        ASSERT_NE(rules, nullptr);
        ASSERT_NE(rules->Cast<UIDropdown>(), nullptr);
        EXPECT_EQ(rules->Cast<UIDropdown>()->action, "MahjongOnlineRules"_intern);
        const Span<const RulePresetWords> offered = OfferedRulePresets();
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ASSERT_TRUE(_game->SetLanguage(language));
            Draw();
            for (size_t index = 0; index < offered.size(); ++index) {
                const UIElement* option = Element(kOnline, Format("OnlineRules{}", index).c_str());
                ASSERT_NE(option, nullptr) << index;
                EXPECT_EQ(ButtonValue(option), PoolString::Intern(offered[index].preset)) << index;
                EXPECT_EQ(DisplayText(option), RulePresetName(CoreManager::GetUIStrings(), offered[index].preset)) << index;
            }
        });
        EXPECT_EQ(Element(kOnline, Format("OnlineRules{}", offered.size()).c_str()), nullptr) << "no option beyond the table";
    }

    TEST_F(MahjongHudOnlineTest, TheOpenListOfTheRulesPassesTheSizeMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineMenuHost"));
        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineRules"));
        UIDropdown& dropdown = Require(Require(Element(kOnline, "OnlineRules")).Cast<UIDropdown>());
        ASSERT_TRUE(dropdown.IsPopupOpen());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            ExpectPassesTheMatrix(kOnline, EngineTouchMinimum());
        });
        Require(Canvas(kOnline)).UpdateLayout(kViewWidth, kViewHeight);
        for (size_t index = 0; index < OfferedRulePresets().size(); ++index) {
            EXPECT_GE(Require(Element(kOnline, Format("OnlineRules{}", index).c_str())).rect.h, kMinControlHeight) << index << " at the design size";
        }
        dropdown.Close();
    }

    TEST_F(MahjongHudOnlineTest, TheOpenListOfTheLevelsPassesTheSizeMatrixInEveryLanguage) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineMenuHost"));
        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineLevel"));
        UIDropdown& dropdown = Require(Require(Element(kOnline, "OnlineLevel")).Cast<UIDropdown>());
        ASSERT_TRUE(dropdown.IsPopupOpen());
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            ExpectPassesTheMatrix(kOnline, EngineTouchMinimum());
            const Vector<String> cut = WordsThatDoNotFitOnTheMatrix(Require(Canvas(kOnline)), kButtonAir);
            EXPECT_TRUE(cut.empty()) << cut.size() << " controls cut their text, the first: " << (cut.empty() ? "" : cut.front());
        });
        Require(Canvas(kOnline)).UpdateLayout(kViewWidth, kViewHeight);
        for (const ComputerLevel level : kAllLevels) {
            EXPECT_NEAR(Require(Element(kOnline, Format("OnlineLevel{}", LevelNumber(level)).c_str())).rect.h, kFullOptionHeight, 0.01f) << LevelNumber(level) << " at the design size";
        }
        dropdown.Close();
    }

    TEST_F(MahjongHudOnlineTest, TheCanvasesAsShippedPassTheMatrixWithNoVariablesSet) {
        ASSERT_NO_FATAL_FAILURE(Prepare());
        for (const char* node : {kOnline, kEntry}) {
            ASSERT_NO_FATAL_FAILURE(SetCanvasShown(node, true));
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                SCOPED_TRACE(language.ToStringView().data());
                Draw();
                ExpectPassesTheMatrix(node, EngineTouchMinimum());
            });
        }
    }

    TEST_F(MahjongHudOnlineTest, EveryPageOfThePanelPassesTheSizeMatrixInEveryLanguageWithTheLongestTexts) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        {
            ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineMenuHost"));
            ASSERT_EQ(Screens().Page(), OnlinePage::Host);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineCreate"));
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("host"));
        }
        {
            ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineCreate"));
            ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Lobby().canStart; }));
            Frame();
            ASSERT_EQ(Screens().Page(), OnlinePage::Lobby);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineStart"));
            ASSERT_TRUE(ItemShown(kOnline, "OnlineCopy"));
            for (const char* sit : {"OnlineSit1", "OnlineSit2", "OnlineSit3"}) {
                ASSERT_TRUE(ItemShown(kOnline, sit)) << sit << ": the seat is free";
            }
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("lobby of the host"));
        }
        {
            _game->GetOnline().Disconnect();  // the session is kept, so the menu offers the way back
            Frame();
            ASSERT_EQ(Screens().Page(), OnlinePage::Menu);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineMenuReturn"));
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("menu"));
        }
        {
            ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineMenuJoin"));
            ASSERT_EQ(Screens().Page(), OnlinePage::Join);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineCodeRow"));
            ASSERT_TRUE(ItemShown(kOnline, "OnlineEnter"));
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("join"));
            PressEscape();
        }
        {
            ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineMenuRooms"));
            ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Rooms().loaded; }));
            Frame();
            ASSERT_EQ(Screens().Page(), OnlinePage::Rooms);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineRoomsHost"));
            ASSERT_FALSE(ItemShown(kOnline, "OnlineRoomRow0"));
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("rooms, an empty list"));
        }
        {
            // One more than a page holds
            for (const char* name : {"Ann", "Bo", "Cy", "Di"}) {
                ASSERT_NO_FATAL_FAILURE(HostAnOpenRoom(name));
            }
            ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineRefresh"));
            ASSERT_TRUE(PumpUntil([&] { return !_game->GetOnline().Rooms().pending; }));
            Frame();
            ASSERT_EQ(Screens().Page(), OnlinePage::Rooms);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineRoomRow2"));
            ASSERT_TRUE(ItemShown(kOnline, "OnlineMore"));
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("rooms, several pages"));
        }
        {
            ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineRoomRow0"));
            ASSERT_TRUE(PumpUntil([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby && !_game->GetOnline().Lobby().room.empty(); }));
            Frame();
            ASSERT_EQ(Screens().Page(), OnlinePage::Lobby);
            ASSERT_TRUE(ItemShown(kOnline, "OnlineWaiting"));
            ASSERT_FALSE(ItemShown(kOnline, "OnlineStart"));
            ASSERT_TRUE(ItemShown(kOnline, "OnlineSeatRow0"));
            ASSERT_TRUE(ItemShown(kOnline, "OnlineSit2"));
            ASSERT_NO_FATAL_FAILURE(ExpectThePageFitsWithTheLongestTexts("lobby of a guest"));
        }
    }

    TEST_F(MahjongHudOnlineTest, TheEntryPageHoldsAllFortyEightKeysInEveryLanguageAndEveryKeyIsATouchTarget) {
        ASSERT_NO_FATAL_FAILURE(OpenPanel());
        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineMenuJoin"));

        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineName"));
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
        ASSERT_EQ(Screens().Focus(), OnlineField::Name);
        ASSERT_TRUE(ItemShown(kEntry, "EntryCaptionName"));
        ASSERT_FALSE(ItemShown(kEntry, "EntryPaste"));
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(Format("name {}", language.ToStringView().data()).c_str());
            Frame();
            SetWorstVars();
            Draw();
            EXPECT_EQ(ExpectTheShownKeysAreTouchTargets(), Screens().Pad().size());
            ExpectTheCanvasFits(kEntry, kKeyAir);

            // A language with more letters fills the node file: every key and row of it, then back to what the component showed
            const auto canvas = Canvas(kEntry);
            ASSERT_TRUE(canvas);
            Vector<Pair<String, bool>> pad;
            for (size_t row = 0; row < TextEntry::kPadRowCount; ++row) {
                const String name = Format("PadRow{}", row);
                pad.push_back({name, ItemShown(kEntry, name.c_str())});
            }
            for (size_t key = 0; key < TextEntry::kPadMaxKeys; ++key) {
                const String name = Format("PadKey{}", key);
                pad.push_back({name, ItemShown(kEntry, name.c_str())});
            }
            for (const auto& [name, shown] : pad) {
                ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(name.c_str()), true)) << name.c_str();
            }
            Draw();
            EXPECT_EQ(ExpectTheShownKeysAreTouchTargets(), TextEntry::kPadMaxKeys);
            ExpectTheCanvasFits(kEntry, kKeyAir);
            for (const auto& [name, shown] : pad) {
                ASSERT_TRUE(canvas->SetElementVisible(PoolString::Intern(name.c_str()), shown)) << name.c_str();
            }
        });

        // Done is back on the form, and the code field opens the pad of the room code (its note: `MahjongOnlineSceneTest`)
        ASSERT_NO_FATAL_FAILURE(Press(kEntry, "EntryDone"));
        ASSERT_EQ(Screens().Page(), OnlinePage::Join);
        ASSERT_NO_FATAL_FAILURE(Press(kOnline, "OnlineCode"));
        ASSERT_EQ(Screens().Page(), OnlinePage::Entry);
        ASSERT_EQ(Screens().Focus(), OnlineField::Code);
        ASSERT_TRUE(ItemShown(kEntry, "EntryCaptionCode"));
        ASSERT_TRUE(ItemShown(kEntry, "EntryPaste"));
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(Format("code {}", language.ToStringView().data()).c_str());
            Frame();
            SetWorstVars();
            Draw();
            EXPECT_EQ(ExpectTheShownKeysAreTouchTargets(), Screens().Pad().size());
            ExpectTheCanvasFits(kEntry, kKeyAir);
        });
    }

    TEST_F(MahjongHudOnlineTest, ThePagesSayTheirWordsInTheLanguageOfTheGame) {
        ASSERT_NO_FATAL_FAILURE(Prepare());
        ASSERT_NO_FATAL_FAILURE(SetCanvasShown(kOnline, true));
        CoreManager::GetUIVars().Set("onlineRoom"_intern, "K7M2Q");
        Draw();
        EXPECT_EQ(Text(kOnline, "OnlineTitleMenu"), "Play online");
        EXPECT_EQ(Text(kOnline, "OnlineMenuReturn"), "Return to room K7M2Q");
        EXPECT_EQ(Text(kOnline, "OnlineTitleLobby"), "Room K7M2Q");
        EXPECT_EQ(Text(kOnline, "OnlineSit2"), "Sit here");
        EXPECT_EQ(Text(kOnline, "OnlineHandsCaption"), "Hands");
        EXPECT_EQ(Text(kOnline, "OnlineHintsCaption"), "Hints");
        EXPECT_EQ(Text(kOnline, "OnlineHintsAllowed"), "Allowed");
        EXPECT_EQ(Text(kOnline, "OnlineHintsOff"), "Not allowed");
        EXPECT_EQ(Text(kOnline, "OnlineSeatCaption3"), "Seat 4");
        EXPECT_EQ(Text(kOnline, "OnlineStart"), "Start");
        EXPECT_EQ(Text(kOnline, "OnlineLeave"), "Leave");
        EXPECT_EQ(Text(kEntry, "EntryPaste"), "Paste");
        EXPECT_EQ(Text(kOnline, "OnlineMenuRooms"), "Open rooms");
        EXPECT_EQ(Text(kOnline, "OnlineTitleRooms"), "Open rooms");
        EXPECT_EQ(Text(kOnline, "OnlineRefresh"), "Refresh");
        EXPECT_EQ(Text(kOnline, "OnlineRoomsHost"), "Host");
        EXPECT_EQ(Text(kOnline, "OnlineRoomsBack"), "Back");
        EXPECT_EQ(Text(kOnline, "OnlineOpenCaption"), "Room");
        EXPECT_EQ(Text(kOnline, "OnlineOpenCode"), "By code");
        EXPECT_EQ(Text(kOnline, "OnlineOpenOpen"), "Open");

        ASSERT_TRUE(_game->SetLanguage("ru"_intern));
        Draw();
        EXPECT_EQ(Text(kOnline, "OnlineMenuHost"), "Создать комнату");
        EXPECT_EQ(Text(kOnline, "OnlineMenuReturn"), "Вернуться в комнату K7M2Q");
        EXPECT_EQ(Text(kOnline, "OnlineTitleLobby"), "Комната K7M2Q");
        EXPECT_EQ(Text(kOnline, "OnlineSit0"), "Сесть здесь");
        EXPECT_EQ(Text(kOnline, "OnlineLevelCaption"), "Уровень");
        EXPECT_EQ(Text(kOnline, "OnlineHintsCaption"), "Помощь");
        EXPECT_EQ(Text(kOnline, "OnlineHintsAllowed"), "Можно");
        EXPECT_EQ(Text(kOnline, "OnlineHintsOff"), "Нельзя");
        EXPECT_EQ(Text(kOnline, "OnlineCreate"), "Создать");
        EXPECT_EQ(Text(kOnline, "OnlineEnter"), "Войти");
        EXPECT_EQ(Text(kEntry, "EntryDone"), "Готово");
        EXPECT_EQ(Text(kEntry, "EntryDelete"), "Стереть");
        EXPECT_EQ(Text(kEntry, "EntryPaste"), "Вставить");
        EXPECT_EQ(Text(kOnline, "OnlineMenuRooms"), "Открытые комнаты");
        EXPECT_EQ(Text(kOnline, "OnlineRefresh"), "Обновить");
        EXPECT_EQ(Text(kOnline, "OnlineOpenCode"), "По коду");
        EXPECT_EQ(Text(kOnline, "OnlineOpenOpen"), "Открытая");
        CoreManager::GetUIVars().Set("onlineRoom"_intern, "");
    }

}  // namespace BECore::Mahjong::Tests
