#include <BECore/UI/UIImageComponent.h>
#include <Mahjong/Components/MahjongHudComponent.h>
#include <tests/MahjongButtonSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/StringsTestSupport.h>

/**
 * The three round icon buttons of the HUD (`config/nodes/MahjongHudMenu.xml`). Where they lie, their touch size and that they cover no
 * tile are held on the size matrix by `MahjongTouchSizeTest` and `MahjongHudTest`. The matrix never has a top and a side inset in one
 * window, as a phone does, so the phones with insets are here: their insets move the buttons down and in, towards the move line.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kButtonSide = 56.0f;
        constexpr float kButtonRadius = kButtonSide * 0.5f;

        struct MenuButton {
            const char* name;
            const char* action;
            const char* sprite;
            const char* key;  ///< the string key of the tooltip (`NewGame` reads the variable `newGameWord`, which is `hud.newGame` outside a room)
        };

        constexpr MenuButton kMenuButtons[] = {
            {"Rules", "MahjongRules", "Icon_Rules", "hud.rules"},
            {"Options", "MahjongOptions", "Icon_Options", "hud.options"},
            {"NewGame", "MahjongNewGame", "Icon_NewGame", "hud.newGame"},
        };

        /// A phone's window in output pixels with the insets of its cut-out, status bar and gesture areas.
        MatrixWindow MakeInsetPhoneWindow(float width, float height, float left, float top, float right, float bottom) {
            constexpr float kDensity = 2.625f;
            MatrixWindow window;
            window.label = Format("phone {}x{}, insets {} {} {} {}", width, height, left, top, right, bottom);
            window.outputWidth = width;
            window.outputHeight = height;
            window.safeArea = Rect(left, top, width - left - right, height - top - bottom);
            window.simulation = SafeAreaSimulation::SideInsets;  // any value but None: the layout reads the area itself
            window.pixelDensity = kDensity;
            return window;
        }

        /// Estimated from pictures of an Android emulator: in landscape the cut-out on the left or on the right, gesture areas on other edges.
        const Vector<MatrixWindow>& InsetPhoneWindows() {
            static const Vector<MatrixWindow> windows{MakeInsetPhoneWindow(2400.0f, 1080.0f, 136.0f, 74.0f, 79.0f, 84.0f), MakeInsetPhoneWindow(2400.0f, 1080.0f, 79.0f, 74.0f, 136.0f, 84.0f),
                                                      MakeInsetPhoneWindow(2160.0f, 1080.0f, 136.0f, 74.0f, 79.0f, 84.0f), MakeInsetPhoneWindow(2160.0f, 1080.0f, 79.0f, 74.0f, 136.0f, 84.0f),
                                                      MakeInsetPhoneWindow(1920.0f, 1080.0f, 79.0f, 74.0f, 79.0f, 84.0f),  MakeInsetPhoneWindow(1080.0f, 2400.0f, 79.0f, 136.0f, 79.0f, 84.0f)};
            return windows;
        }

    }  // namespace

    class MahjongHudMenuTest : public MahjongTableTestBase {};

    TEST_F(MahjongHudMenuTest, TheThreeButtonsAreRoundIconButtonsWithAnActionAndNoWord) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        for (const MenuButton& wanted : kMenuButtons) {
            SCOPED_TRACE(wanted.name);
            const UIElement* button = Element("HudMenu", wanted.name);
            ASSERT_NE(button, nullptr);
            EXPECT_EQ(button->rect.w, kButtonSide);
            EXPECT_EQ(button->rect.h, kButtonSide);
            EXPECT_EQ(button->box.cornerRadius.topLeft, kButtonRadius) << "round: half the side";
            EXPECT_EQ(button->box.cornerRadius.bottomRight, kButtonRadius);
            EXPECT_EQ(ButtonAction(button), PoolString::Intern(wanted.action));
            EXPECT_EQ(TextOf(button), nullptr) << "an icon button has no word that a size could cut";

            ASSERT_EQ(button->children.size(), 1u);
            const UIImageComponent* icon = button->children[0]->GetComponent<UIImageComponent>();
            ASSERT_NE(icon, nullptr);
            EXPECT_EQ(icon->sprite, PoolString::Intern(wanted.sprite));
            EXPECT_FALSE(button->children[0]->IsInteractive()) << "a click on the picture is a click on the button";
        }
    }

    TEST_F(MahjongHudMenuTest, TheTooltipOfEachButtonSaysItsWordInBothLanguages) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Vector<String> words;
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            SCOPED_TRACE(language.ToStringView().data());
            Draw();
            for (const MenuButton& wanted : kMenuButtons) {
                const String tip = ShownTooltip(Element("HudMenu", wanted.name));
                const String expected = Tr(CoreManager::GetUIStrings(), wanted.key);
                EXPECT_EQ(tip, String(expected.c_str(), expected.size())) << wanted.name;
                EXPECT_NE(tip, wanted.key) << wanted.name << ": the key is in the table";
                words.push_back(tip);
            }
        });
        const Set<String> distinct(words.begin(), words.end());
        EXPECT_EQ(distinct.size(), words.size()) << "six different words: three buttons, two languages";
    }

    TEST_F(MahjongHudMenuTest, OnAPhoneWithInsetsTheButtonsAreTouchTargetsClearOfTheMoveLineTheSeatPlatesAndTheTiles) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        const auto menu = Canvas("HudMenu");
        const auto hud = Canvas("Hud");
        ASSERT_TRUE(menu && hud);
        hud->SetElementVisible("MoveLine"_intern, true);  // hidden until a move is made

        for (const MatrixWindow& window : InsetPhoneWindows()) {
            SCOPED_TRACE(window.label.c_str());
            const TableLayout layout = MakeWorstCaseTableLayout(0, window);
            const UICanvasResolved resolved = LayOutInWindow(*menu, window);
            LayOutInWindow(*hud, window);
            const Rect line = Require(Element("Hud", "MoveLine")).rect;
            ASSERT_FALSE(line.IsEmpty());
            const Rect lineInView = ToView(line, *hud, window);

            for (const MenuButton& wanted : kMenuButtons) {
                SCOPED_TRACE(wanted.name);
                const Rect own = Require(Element("HudMenu", wanted.name)).rect;
                const Rect button = ToView(own, *menu, window);
                EXPECT_TRUE(Apart(Grown(button, kGridUnit), lineInView)) << "less than one grid unit from MoveLine: the button ends at y " << button.y + button.h << " and starts at x " << button.x
                                                                         << ", the plate is at x " << lineInView.x << " to " << lineInView.x + lineInView.w << " from y " << lineInView.y;
                for (size_t seat = 0; seat < layout.zones.seatPlates.size(); ++seat) {
                    EXPECT_TRUE(Apart(button, layout.zones.seatPlates[seat])) << "covers the plate of seat " << seat;
                }
                ExpectClearOfTable(button, layout, wanted.name);
                EXPECT_TRUE(Holds(resolved.contentBounds, own, 0.01f)) << "outside the safe area";
                EXPECT_GE(std::min(own.w, own.h) * resolved.scale / window.pixelDensity, EngineTouchMinimum());
            }
        }
    }

    TEST_F(MahjongHudMenuTest, TheRulesButtonOpensThePagesFromTheTableAndNotUnderThePanelsOrTwice) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->CloseSetup();
        Draw();
        ASSERT_TRUE(ClickElement("HudMenu", "Rules"));
        EXPECT_TRUE(_game->IsRulesOpen());
        EXPECT_FALSE(_game->IsOptionsOpen());
        EXPECT_EQ(MahjongHudComponent::GetActive()->CurrentRulesPage(), 0);

        _game->CloseRules();
        _game->OpenSetup();
        EmitAction("MahjongRules");
        EXPECT_FALSE(_game->IsRulesOpen()) << "under the dim of Setup the button cannot be pressed";
        _game->CloseSetup();

        _game->OpenOnline();
        EmitAction("MahjongRules");
        EXPECT_FALSE(_game->IsRulesOpen()) << "nor under the online panel";
        _game->CloseOnline();

        _game->OpenOptions();
        EmitAction("MahjongRules");
        EXPECT_TRUE(_game->IsRulesOpen()) << "the page Options keeps its own button";
        EXPECT_FALSE(_game->IsOptionsOpen());
    }

}  // namespace BECore::Mahjong::Tests
