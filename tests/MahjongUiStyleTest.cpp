#include <BECore/UI/UIValueText.h>
#include <Common/Printers.h>
#include <Mahjong/Table/SeatPlates.h>
#include <cmath>
#include <tests/ShippedScene.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The look of the shipped scene file (`config/SceneConfig.xml` with its node files expanded, `ShippedScene.h`) held to the style of `Table/UiPalette.h`: every colour is a theme token of
 * `kUiPaletteNames` (`@role`, the colours themselves are in `config/UIThemes.xml`), the tints of a picture are literal white. Pure logic, parsed with pugixml, no engine services. A
 * deliberately broken copy of the text shows that each check can fail. The node `TableGround` is no screen but the table's paint under the tiles (the marks' constants and the
 * table's tokens, some sizes off the UI grid): it is left to a case of its own.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        CORE_ENUM(Rule, uint8_t, Colour, FontSize, Grid, Action, Scale, Family, Motion)

        struct Violation {
            Rule rule;
            String element;
            String attribute;
            String value;
        };

        constexpr const char* kColourAttributes[] = {"color", "hoverColor", "pressedColor", "disabledColor", "selectedColor", "trackColor", "fillColor", "thumbColor"};
        /// ... and the colour of a text, which sits on its `UITextComponent`.
        constexpr const char* kComponentColourAttributes[] = {"textColor", "caretColor", "focusColor", "placeholderColor", "selectionColor"};
        /// The skin of a box (`Table/UiPalette.h`): the colours of the border, of the end of the gradient and of the top line; the tints of a picture (the icon of a button) are white by design,
        /// the picture's own colours ...
        constexpr const char* kSkinColourAttributes[] = {"borderColor", "gradientColor", "highlight"};
        constexpr const char* kTintAttributes[] = {"tint", "iconTint", "hoverTint", "pressedTint", "disabledTint", "spriteTint"};
        /// ... and the shadow and the glow, `offsetX,offsetY,blur,spread,color`.
        constexpr const char* kEffectAttributes[] = {"shadow", "glow"};
        /// The positions and sizes that are a plain number or a length (a percent is not on the grid; an offset may be one too) ...
        constexpr const char* kLengthAttributes[] = {"x", "y", "width", "height", "minWidth", "maxWidth", "minHeight", "maxHeight"};
        constexpr const char* kNumberAttributes[] = {"spacing"};
        /// ... and the four edges in one attribute.
        constexpr const char* kEdgeAttributes[] = {"padding", "margin"};

        String AttributeOf(const pugi::xml_node& node, const char* name) {
            return node.attribute(name).as_string("");
        }

        bool OnTheGrid(float value) {
            return std::fmod(value, static_cast<float>(kGridUnit)) == 0.0f;
        }

        /// A role of the palette: the token `@name` of a colour text, with `name` in `kUiPaletteNames`.
        bool IsPaletteRole(PoolString token) {
            return std::any_of(kUiPaletteNames.begin(), kUiPaletteNames.end(), [&](const char* name) { return token.ToStringView() == name; });
        }

        /// A colour attribute (or the colour part of a compound one) that names a role of the palette; a literal is none.
        bool IsRoleText(StringView text) {
            const Optional<UIText::ColorRef> ref = UIText::ParseColorRef(text);
            return ref && !ref->token.Empty() && IsPaletteRole(ref->token);
        }

        /// A tint is literal white: the picture's own colours show through it.
        bool IsWhiteTint(StringView text) {
            const Optional<Color> color = UIText::ParseColor(text);
            return color && SameColor(*color, Color{255, 255, 255, 255});
        }

        bool OnTheCornerScale(float radius) {
            return radius == 0.0f || std::any_of(kCornerScale.begin(), kCornerScale.end(), [&](int entry) { return static_cast<float>(entry) == radius; });
        }

        bool IsFontFamily(const String& family) {
            return family == kFontFamilyDisplay || family == kFontFamilyText;
        }

        bool IsFontWeight(const String& weight) {
            const Optional<float> value = UIText::ParseFiniteFloat(weight.c_str());
            return value && (*value == static_cast<float>(kFontWeightRegular) || *value == static_cast<float>(kFontWeightBold));
        }

        bool OnTheFontScale(float size) {
            return std::any_of(kFontScale.begin(), kFontScale.end(), [&](int entry) { return static_cast<float>(entry) == size; });
        }

        /// The tile pictures of the action buttons (`Chow0Tile1`) keep the 3:4 of an atlas cell and are the one exception to the grid.
        bool IsTilePictureName(const String& name) {
            const size_t at = name.rfind("Tile");
            return at != String::npos && at + 4 < name.size() && std::all_of(name.begin() + static_cast<std::ptrdiff_t>(at) + 4, name.end(), [](char c) { return c >= '0' && c <= '9'; });
        }

        bool HasComponent(const pugi::xml_node& element, const char* type) {
            return static_cast<bool>(element.child("components").find_child_by_attribute("component", "type", type));
        }

        /// A picture is an element with a `UIImageComponent`.
        bool IsTilePicture(const pugi::xml_node& element) {
            return HasComponent(element, "UIImageComponent") && IsTilePictureName(AttributeOf(element, "name"));
        }

        /// The font size and the position and size attributes of an `element` or of a `set` of a variant (`name` is the element it speaks of).
        void CheckFontAndGrid(const pugi::xml_node& node, const String& name, bool tilePicture, Vector<Violation>& found) {
            const auto flag = [&](Rule rule, const char* attribute) { found.push_back({rule, name, attribute, AttributeOf(node, attribute)}); };

            if (node.attribute("fontSize")) {
                const Optional<float> size = UIText::ParseFiniteFloat(node.attribute("fontSize").as_string());
                if (!size || !OnTheFontScale(*size)) {
                    flag(Rule::FontSize, "fontSize");
                }
            }

            if (tilePicture) {
                return;
            }
            for (const char* attribute : kLengthAttributes) {
                if (node.attribute(attribute)) {
                    const Optional<UILength> length = UIText::ParseLength(node.attribute(attribute).as_string());
                    if (!length || (length->unit == UIUnit::Pixels && !OnTheGrid(length->value))) {
                        flag(Rule::Grid, attribute);
                    }
                }
            }
            for (const char* attribute : kNumberAttributes) {
                if (node.attribute(attribute)) {
                    const Optional<float> number = UIText::ParseFiniteFloat(node.attribute(attribute).as_string());
                    if (!number || !OnTheGrid(*number)) {
                        flag(Rule::Grid, attribute);
                    }
                }
            }
            for (const char* attribute : kEdgeAttributes) {
                if (node.attribute(attribute)) {
                    const Optional<UIEdges> edges = UIText::ParseEdges(node.attribute(attribute).as_string());
                    if (!edges || !OnTheGrid(edges->left) || !OnTheGrid(edges->top) || !OnTheGrid(edges->right) || !OnTheGrid(edges->bottom)) {
                        flag(Rule::Grid, attribute);
                    }
                }
            }
        }

        /// A round button has a radius of half its side: width and height are one number of pixels and the radius is half of it.
        bool IsRoundBox(const pugi::xml_node& node, float radius) {
            const Optional<UILength> width = UIText::ParseLength(node.attribute("width").as_string());
            const Optional<UILength> height = UIText::ParseLength(node.attribute("height").as_string());
            return width && height && width->unit == UIUnit::Pixels && height->unit == UIUnit::Pixels && width->value == height->value && width->value == 2.0f * radius;
        }

        /// The corner radius and the border width of an `element` or of a `set` of a variant: the radii are on the scale of the skin (or round), the border is one width.
        void CheckSkinScale(const pugi::xml_node& node, const String& name, Vector<Violation>& found) {
            if (node.attribute("cornerRadius")) {
                const Optional<UICorners> corners = UIText::ParseCorners(node.attribute("cornerRadius").as_string());
                const auto fits = [&](float radius) { return OnTheCornerScale(radius) || IsRoundBox(node, radius); };
                if (!corners || !fits(corners->topLeft) || !fits(corners->topRight) || !fits(corners->bottomRight) || !fits(corners->bottomLeft)) {
                    found.push_back({Rule::Scale, name, "cornerRadius", AttributeOf(node, "cornerRadius")});
                }
            }
            if (node.attribute("borderWidth")) {
                const Optional<float> width = UIText::ParseFiniteFloat(node.attribute("borderWidth").as_string());
                if (!width || (*width != 0.0f && *width != static_cast<float>(kBorderWidth))) {
                    found.push_back({Rule::Scale, name, "borderWidth", AttributeOf(node, "borderWidth")});
                }
            }
        }

        /// The colours of the skin of an element and its shadow and glow (the colour a role of the palette, the numbers on the grid).
        void CheckSkinPaint(const pugi::xml_node& element, const String& name, Vector<Violation>& found) {
            for (const char* attribute : kSkinColourAttributes) {
                if (element.attribute(attribute)) {
                    if (!IsRoleText(element.attribute(attribute).as_string())) {
                        found.push_back({Rule::Colour, name, attribute, AttributeOf(element, attribute)});
                    }
                }
            }
            for (const char* attribute : kEffectAttributes) {
                if (!element.attribute(attribute)) {
                    continue;
                }
                PoolString token;
                const Optional<UIShadowSpec> spec = UIText::ParseShadow(element.attribute(attribute).as_string(), &token);
                if (!spec || !IsPaletteRole(token)) {
                    found.push_back({Rule::Colour, name, attribute, AttributeOf(element, attribute)});
                }
                if (!spec || !OnTheGrid(spec->offsetX) || !OnTheGrid(spec->offsetY) || !OnTheGrid(spec->blur) || !OnTheGrid(spec->spread)) {
                    found.push_back({Rule::Grid, name, attribute, AttributeOf(element, attribute)});
                }
            }
        }

        /// What a `UITextComponent` and a `UIImageComponent` bring: the outline and shadow colours of a text, the tints of a picture, the font family and weight.
        void CheckSkinComponent(const pugi::xml_node& component, const String& name, Vector<Violation>& found) {
            const auto flag = [&](Rule rule, const char* attribute) { found.push_back({rule, name, attribute, AttributeOf(component, attribute)}); };
            for (const char* attribute : kTintAttributes) {
                if (component.attribute(attribute) && !IsWhiteTint(component.attribute(attribute).as_string())) {
                    flag(Rule::Colour, attribute);
                }
            }
            if (component.attribute("textOutline")) {
                float width = 0.0f;
                Color color;
                PoolString token;
                if (!UIText::ParseTextOutline(component.attribute("textOutline").as_string(), width, color, &token) || !IsPaletteRole(token)) {
                    flag(Rule::Colour, "textOutline");
                }
            }
            if (component.attribute("textShadow")) {
                float offsetX = 0.0f;
                float offsetY = 0.0f;
                Color color;
                PoolString token;
                if (!UIText::ParseTextShadow(component.attribute("textShadow").as_string(), offsetX, offsetY, color, &token) || !IsPaletteRole(token)) {
                    flag(Rule::Colour, "textShadow");
                }
            }
            if (component.attribute("fontFamily") && !IsFontFamily(AttributeOf(component, "fontFamily"))) {
                flag(Rule::Family, "fontFamily");
            }
            if (component.attribute("fontWeight") && !IsFontWeight(AttributeOf(component, "fontWeight"))) {
                flag(Rule::Family, "fontWeight");
            }
        }

        /// The canvases that show and hide with a motion (`kMotion*` of `Table/UiPalette.h`): the cards fade and rise, the plates of the end screens and the rules bar fade only. Every other canvas
        /// has none.
        constexpr const char* kMotionCards[] = {"Home", "Setup", "Options", "Stats", "Consent", "Handoff", "MatchOver", "Rules", "Review", "Online"};
        constexpr const char* kMotionPlates[] = {"HandOver", "HandOverAction", "RulesAction", "ReviewAction"};
        constexpr const char* kMotionAttributes[] = {"transitionDuration", "transitionHideDuration", "transitionEase", "transitionScaleFrom", "transitionSlideX", "transitionSlideY", "transitionFade"};

        template <size_t N>
        bool IsOneOf(const String& name, const char* const (&names)[N]) {
            return std::any_of(std::begin(names), std::end(names), [&](const char* entry) { return name == entry; });
        }

        bool IsFloat(const pugi::xml_attribute& attribute, float expected) {
            const Optional<float> value = UIText::ParseFiniteFloat(attribute.as_string());
            return value && std::abs(*value - expected) < 1e-6f;
        }

        /// The `transition*` fields of a canvas against the named numbers: a card of `kMotionCards` has the show, hide, ease and the rise, a plate of `kMotionPlates` the same without the rise (the
        /// field stays at 1), no canvas has a slide, and a canvas of neither list has none of the fields. `name` is the node the canvas belongs to.
        void CheckMotion(const pugi::xml_node& canvas, const String& name, Vector<Violation>& found) {
            const auto flag = [&](const char* attribute) { found.push_back({Rule::Motion, name, attribute, AttributeOf(canvas, attribute)}); };
            const bool card = IsOneOf(name, kMotionCards);
            const bool plate = IsOneOf(name, kMotionPlates);
            if (!card && !plate) {
                for (const char* attribute : kMotionAttributes) {
                    if (canvas.attribute(attribute)) {
                        flag(attribute);
                    }
                }
                return;
            }
            if (!IsFloat(canvas.attribute("transitionDuration"), kMotionShowSeconds)) {
                flag("transitionDuration");
            }
            if (!IsFloat(canvas.attribute("transitionHideDuration"), kMotionHideSeconds)) {
                flag("transitionHideDuration");
            }
            if (AttributeOf(canvas, "transitionEase") != kMotionEase) {
                flag("transitionEase");
            }
            if (card ? !IsFloat(canvas.attribute("transitionScaleFrom"), kMotionScaleFrom) : static_cast<bool>(canvas.attribute("transitionScaleFrom"))) {
                flag("transitionScaleFrom");
            }
            for (const char* attribute : {"transitionSlideX", "transitionSlideY", "transitionFade"}) {
                if (canvas.attribute(attribute)) {
                    flag(attribute);
                }
            }
        }

        void CheckElement(const pugi::xml_node& element, Vector<Violation>& found) {
            const String name = AttributeOf(element, "name");
            const auto flag = [&](Rule rule, const char* attribute) { found.push_back({rule, name, attribute, AttributeOf(element, attribute)}); };

            for (const char* attribute : kColourAttributes) {
                if (!element.attribute(attribute)) {
                    continue;
                }
                if (!IsRoleText(element.attribute(attribute).as_string())) {
                    flag(Rule::Colour, attribute);
                }
            }

            for (const pugi::xml_node component : element.child("components").children("component")) {
                for (const char* attribute : kComponentColourAttributes) {
                    if (!component.attribute(attribute)) {
                        continue;
                    }
                    if (!IsRoleText(component.attribute(attribute).as_string())) {
                        found.push_back({Rule::Colour, name, attribute, AttributeOf(component, attribute)});
                    }
                }
                CheckSkinComponent(component, name, found);
            }

            CheckSkinPaint(element, name, found);
            CheckSkinScale(element, name, found);
            CheckFontAndGrid(element, name, IsTilePicture(element), found);

            // A button (an element with a `UIInputClicker`) and a toggle row do something and keep the action on the clicker or on the
            // `UIToggleComponent`; a text field's clicker only lets the field be disabled; a segment of a choice group may leave it to the group, and an option of a dropdown always does (a
            // choice emits the dropdown's action with the option's value)
            const String parentType = AttributeOf(element.parent().parent(), "type");  // element -> children -> element
            const bool groupChild = parentType == "UISegmented" || parentType == "UIDropdown";
            for (const pugi::xml_node component : element.child("components").children("component")) {
                // A toggle row's clicker has no action: its `UIToggleComponent` decides what a click emits and holds the action
                const String componentType = AttributeOf(component, "type");
                const bool toggleRow = HasComponent(element, "UIToggleComponent");
                const bool textField = HasComponent(element, "UITextFieldComponent");
                if (componentType == "UIInputClicker" && AttributeOf(component, "action").empty() && !groupChild && !toggleRow && !textField) {
                    flag(Rule::Action, "action");
                }
                if (componentType == "UIToggleComponent" && AttributeOf(component, "action").empty()) {
                    flag(Rule::Action, "action");
                }
            }
        }

        /// The node of the table's paint under the tiles.
        constexpr const char* kGroundNode = "TableGround";

        /// Every `element` of the document, at any depth (they sit in `elements` and `children`, inside components, inside nodes), but those of `kGroundNode`.
        void Walk(const pugi::xml_node& node, Vector<Violation>& found, int& count) {
            for (const pugi::xml_node child : node.children()) {
                if (StringView(child.name()) == "node" && AttributeOf(child, "name") == kGroundNode) {
                    continue;
                }
                if (StringView(child.name()) == "element") {
                    CheckElement(child, found);
                    ++count;
                } else if (StringView(child.name()) == "set") {
                    // a variant sets font and geometry (no colour) of the element it names; a tile picture is told by the name alone
                    const String name = AttributeOf(child, "element");
                    CheckFontAndGrid(child, name, IsTilePictureName(name), found);
                    CheckSkinScale(child, name, found);
                    ++count;
                } else if (StringView(child.name()) == "component" && AttributeOf(child, "type") == "UICanvasComponent") {
                    CheckMotion(child, AttributeOf(child.parent().parent(), "name"), found);  // component -> components -> node
                }
                Walk(child, found, count);
            }
        }

        struct Report {
            bool parsed = false;
            int elements = 0;
            Vector<Violation> violations;
        };

        Report CheckStyle(const String& xml) {
            Report report;
            pugi::xml_document document;
            report.parsed = document.load_string(xml.c_str());
            Walk(document, report.violations, report.elements);
            return report;
        }

        String ShippedText() {
            return ShippedSceneXml();
        }

        Vector<Violation> Of(const Report& report, Rule rule) {
            Vector<Violation> found;
            std::copy_if(report.violations.begin(), report.violations.end(), std::back_inserter(found), [rule](const Violation& v) { return v.rule == rule; });
            return found;
        }

        String Describe(const Vector<Violation>& violations) {
            String text;
            for (const Violation& v : violations) {
                AppendFormat(text, "\n  {} {}=\"{}\"", v.element, v.attribute, v.value);
            }
            return text;
        }

        /// `text` with the first `from` replaced by `to`; the test fails when there is none (a copy that was not broken proves nothing).
        String Broken(String text, const String& from, const String& to) {
            const size_t at = text.find(from);
            EXPECT_NE(at, String::npos) << from << " is not in the text";
            if (at != String::npos) {
                text.replace(at, from.size(), to);
            }
            return text;
        }

        /// A literal colour of the ground: the mark of `Table/UiPalette.h` the element paints with `attribute`.
        struct GroundMark {
            const char* element;
            const char* attribute;
            Color color;
        };

        /// A size of the ground: the number of `Table/UiPalette.h` behind `attribute` of the element.
        struct GroundSize {
            const char* element;
            const char* attribute;
            String value;
        };

        /// A token of the ground: a role of the palette, of the scene's or of the table's.
        bool IsGroundRole(StringView text) {
            const Optional<UIText::ColorRef> ref = UIText::ParseColorRef(text);
            const auto names = [&](const char* name) { return ref->token.ToStringView() == name; };
            return ref && !ref->token.Empty() && (std::any_of(kUiPaletteNames.begin(), kUiPaletteNames.end(), names) || std::any_of(kTablePaletteNames.begin(), kTablePaletteNames.end(), names));
        }

        /// A scene with one element, for the rules at their edges; `components` are the `component` nodes of the element.
        String OneElement(const String& attributes, const String& components = "") {
            return Format("<SceneManager><scenes><scene><nodes><node><components><component><elements><element {}><components>{}"
                          "</components></element></elements></component></components></node></nodes></scene></scenes></SceneManager>",
                          attributes, components);
        }

        /// A scene with one canvas, `attributes` on its `UICanvasComponent`, in the node `node`.
        String OneCanvas(const char* node, const String& attributes) {
            return Format("<SceneManager><scenes><scene><nodes><node name=\"{}\"><components><component type=\"UICanvasComponent\" {} /></components></node></nodes></scene></scenes></SceneManager>",
                          node, attributes);
        }

        /// One attribute as the text of a scene writes it.
        template <typename TValue>
        String Written(const char* attribute, const TValue& value) {
            return Format("{}=\"{}\"", attribute, value);
        }

        /// The motion of a plate (it fades) and of a card (it rises too), spelled from the named numbers.
        String FadeMotion() {
            return Format("{} {} {}", Written("transitionDuration", kMotionShowSeconds), Written("transitionHideDuration", kMotionHideSeconds), Written("transitionEase", kMotionEase));
        }

        String RiseMotion() {
            return Format("{} {}", FadeMotion(), Written("transitionScaleFrom", kMotionScaleFrom));
        }

        /// The component nodes of a text, a picture and a button (without or with an action).
        constexpr const char* kTextComponent = "<component type=\"UITextComponent\" />";
        constexpr const char* kImageComponent = "<component type=\"UIImageComponent\" />";
        constexpr const char* kSilentClicker = "<component type=\"UIInputClicker\" />";
        constexpr const char* kClicker = "<component type=\"UIInputClicker\" action=\"A\" />";
        /// A button with the whole skin, every number of it on the scale and every colour a role of the palette.
        constexpr const char* kSkinAttributes =
            "type=\"UIElement\" name=\"Skin\" cornerRadius=\"12\" borderWidth=\"2\" borderColor=\"@frameLight\" gradientDirection=\"Vertical\" gradientColor=\"@primaryDeep\" "
            "shadow=\"0,4,8,0,@shadow\" glow=\"0,0,8,0,@glowPrimary\" highlight=\"@highlight\"";
        constexpr const char* kSkinText = "<component type=\"UITextComponent\" fontFamily=\"Russo One\" fontWeight=\"700\" textOutline=\"2,@outline\" textShadow=\"0,2,@shadow\" />"
                                          "<component type=\"UIImageComponent\" tint=\"255,255,255,255\" hoverTint=\"255,255,255,255\" />";

        /// The skin of `kSkinAttributes` with the first `from` of it replaced by `to`, in an element with the text and picture of `kSkinText`.
        Report SkinWith(const String& from, const String& to, const String& components = kSkinText) {
            String attributes = kSkinAttributes;
            const size_t at = attributes.find(from);
            EXPECT_NE(at, String::npos) << from << " is not in the skin";
            if (at != String::npos) {
                attributes.replace(at, from.size(), to);
            }
            return CheckStyle(OneElement(attributes, components));
        }

    }  // namespace

    class MahjongUiStyleTest : public ::testing::Test {
    protected:
        void SetUp() override {
            _text = ShippedText();
            _report = CheckStyle(_text);
        }

        String _text;
        Report _report;
    };

    TEST_F(MahjongUiStyleTest, TheFileIsReadAndHoldsTheElementsOfEveryCanvas) {
        ASSERT_TRUE(_report.parsed);
        EXPECT_GT(_report.elements, 100) << "an empty walk would pass every rule";
    }

    TEST_F(MahjongUiStyleTest, EveryColourOfTheFileIsARoleOfThePalette) {
        EXPECT_TRUE(Of(_report, Rule::Colour).empty()) << Describe(Of(_report, Rule::Colour));
    }

    TEST_F(MahjongUiStyleTest, EveryFontSizeOfTheFileIsOnTheTypeScale) {
        EXPECT_TRUE(Of(_report, Rule::FontSize).empty()) << Describe(Of(_report, Rule::FontSize));
    }

    TEST_F(MahjongUiStyleTest, EveryPositionAndSizeOfTheFileIsAMultipleOfTheGridUnit) {
        // The one exception is the row of HandOverAction in a short window (the reason: MahjongHandOverAction.xml). Held exactly, so another
        // size off the grid fails, and so does this expectation once the variant is gone
        const Vector<Violation> found = Of(_report, Rule::Grid);
        ASSERT_EQ(found.size(), 1u) << Describe(found);
        EXPECT_EQ(found[0].element, "Buttons") << Describe(found);
        EXPECT_EQ(found[0].attribute, "height") << Describe(found);
        EXPECT_EQ(found[0].value, "54") << Describe(found);
    }

    TEST_F(MahjongUiStyleTest, EveryButtonAndToggleOfTheFileHasAnAction) {
        EXPECT_TRUE(Of(_report, Rule::Action).empty()) << Describe(Of(_report, Rule::Action));
    }

    TEST_F(MahjongUiStyleTest, ALiteralColourOrAnUnknownRoleIsCaught) {
        const String sound = OneElement("type=\"UIElement\" name=\"A\" color=\"@primary\" selectedColor=\"@primary\"", "<component type=\"UITextComponent\" textColor=\"@textMuted\" />");
        EXPECT_TRUE(CheckStyle(sound).violations.empty());
        // a literal where a role exists (a colour in numbers or in the other text form, also in a text colour); a role that is no role of the
        // palette, a name that is no token and text that is no colour
        for (const auto& [from, to] : {Pair<const char*, const char*>{"color=\"@primary\"", "color=\"40,110,60,255\""},
                                       {"selectedColor=\"@primary\"", "selectedColor=\"#286E3C\""},
                                       {"textColor=\"@textMuted\"", "textColor=\"190,196,190,255\""},
                                       {"color=\"@primary\"", "color=\"@nope\""},
                                       {"color=\"@primary\"", "color=\"@felt\""},
                                       {"color=\"@primary\"", "color=\"@\""},
                                       {"color=\"@primary\"", "color=\"dark\""}}) {
            const Report report = CheckStyle(Broken(sound, from, to));
            EXPECT_FALSE(Of(report, Rule::Colour).empty()) << to;
            EXPECT_TRUE(Of(report, Rule::FontSize).empty()) << to;
            EXPECT_TRUE(Of(report, Rule::Grid).empty()) << to;
        }
    }

    TEST_F(MahjongUiStyleTest, AFontSizeOffTheScaleIsCaught) {
        const String sound = OneElement("type=\"UIElement\" name=\"A\" fontSize=\"22\"", kTextComponent);
        EXPECT_TRUE(CheckStyle(sound).violations.empty());
        const Report report = CheckStyle(Broken(sound, "fontSize=\"22\"", "fontSize=\"19\""));
        EXPECT_FALSE(Of(report, Rule::FontSize).empty());
        EXPECT_TRUE(Of(report, Rule::Colour).empty());
        EXPECT_TRUE(Of(report, Rule::Grid).empty());
    }

    TEST_F(MahjongUiStyleTest, ASizeOffTheGridIsCaught) {
        const String sound = OneElement("type=\"UIElement\" name=\"A\" y=\"72\" width=\"104\" maxWidth=\"640\" spacing=\"8\" padding=\"16\"", kTextComponent);
        EXPECT_TRUE(CheckStyle(sound).violations.empty());
        for (const auto& [from, to] : {Pair<const char*, const char*>{"width=\"104\"", "width=\"102\""},
                                       {"spacing=\"8\"", "spacing=\"6\""},
                                       {"padding=\"16\"", "padding=\"15\""},
                                       {"y=\"72\"", "y=\"73\""},
                                       {"maxWidth=\"640\"", "maxWidth=\"642\""}}) {
            const Report report = CheckStyle(Broken(sound, from, to));
            EXPECT_FALSE(Of(report, Rule::Grid).empty()) << to;
            EXPECT_TRUE(Of(report, Rule::Colour).empty()) << to;
            EXPECT_TRUE(Of(report, Rule::FontSize).empty()) << to;
        }
    }

    TEST_F(MahjongUiStyleTest, TheSetNodesOfAVariantAreHeldToTheFontAndGridRules) {
        const String variant = "<root><element type=\"UIElement\" name=\"A\"><components><component type=\"UITextComponent\" /></components></element><variant><set element=\"A\" x=\"16\" "
                               "fontSize=\"18\" width=\"50%\" /></variant></root>";
        EXPECT_TRUE(CheckStyle(variant).violations.empty());
        const Report offGrid = CheckStyle(Broken(variant, "x=\"16\"", "x=\"17\""));
        ASSERT_EQ(Of(offGrid, Rule::Grid).size(), 1u);
        EXPECT_EQ(Of(offGrid, Rule::Grid).front().element, "A");
        EXPECT_FALSE(Of(CheckStyle(Broken(variant, "fontSize=\"18\"", "fontSize=\"19\"")), Rule::FontSize).empty());
        EXPECT_FALSE(Of(CheckStyle(Broken(variant, "width=\"50%\"", "width=\"51\"")), Rule::Grid).empty());
    }

    TEST_F(MahjongUiStyleTest, AButtonWithoutAnActionIsCaught) {
        const String sound = OneElement("type=\"UIElement\" name=\"Pass\"", kClicker);
        EXPECT_TRUE(CheckStyle(sound).violations.empty());
        const Report report = CheckStyle(Broken(sound, " action=\"A\"", ""));
        ASSERT_EQ(Of(report, Rule::Action).size(), 1u);
        EXPECT_EQ(Of(report, Rule::Action).front().element, "Pass");
        EXPECT_TRUE(Of(report, Rule::Grid).empty());
    }

    TEST_F(MahjongUiStyleTest, ThePercentTheTilePicturesAndTheSegmentsAreTheExceptions) {
        // A percent is not on the grid; the tile pictures of the buttons are 21 x 28, the 3:4 of an atlas cell
        EXPECT_TRUE(CheckStyle(OneElement("type=\"UIElement\" name=\"A\" width=\"94%\" height=\"96\"", kTextComponent)).violations.empty());
        EXPECT_TRUE(CheckStyle(OneElement("type=\"UIElement\" name=\"Chow0Tile1\" x=\"-23\" y=\"-3\" width=\"21\" height=\"28\"", kImageComponent)).violations.empty());
        EXPECT_FALSE(CheckStyle(OneElement("type=\"UIElement\" name=\"Picture\" width=\"21\" height=\"28\"", kImageComponent)).violations.empty());
        EXPECT_FALSE(CheckStyle(OneElement("type=\"UIElement\" name=\"Chow0Tile1\" width=\"21\"", kTextComponent)).violations.empty()) << "only a picture is exempt";
        // A negative offset is fine on the grid; an edge list is checked in each of its four numbers
        EXPECT_TRUE(CheckStyle(OneElement("type=\"UIElement\" name=\"B\" x=\"-8\" padding=\"8,4,8,4\"", kClicker)).violations.empty());
        EXPECT_FALSE(CheckStyle(OneElement("type=\"UIElement\" name=\"B\" padding=\"8,4,8,5\"", kClicker)).violations.empty());
        // A button of a choice group may take its action from the group; a button anywhere else may not go without
        const Report clicker = CheckStyle(OneElement("type=\"UIElement\" name=\"B\"", kSilentClicker));
        EXPECT_EQ(Of(clicker, Rule::Action).size(), 1u) << "a button without an action";
        const Report toggle = CheckStyle(
            "<root><element type=\"UIElement\" name=\"T\"><components><component type=\"UIInputClicker\" /><component type=\"UIToggleComponent\" action=\"A\" /></components></element></root>");
        EXPECT_TRUE(Of(toggle, Rule::Action).empty()) << "a toggle row keeps its action on the toggle, not on the clicker";
        const Report silentToggle =
            CheckStyle("<root><element type=\"UIElement\" name=\"T\"><components><component type=\"UIInputClicker\" /><component type=\"UIToggleComponent\" /></components></element></root>");
        EXPECT_EQ(Of(silentToggle, Rule::Action).size(), 1u) << "a toggle row without an action";
        const Report segment = CheckStyle("<root><element type=\"UISegmented\" name=\"G\"><children><element type=\"UIElement\" name=\"S\"><components><component type=\"UIInputClicker\" value=\"1\" "
                                          "/></components></element></children></element></root>");
        EXPECT_TRUE(segment.violations.empty());
    }

    TEST_F(MahjongUiStyleTest, EveryCornerBorderAndFontFamilyOfTheFileIsOnTheScaleOfTheSkin) {
        EXPECT_TRUE(Of(_report, Rule::Scale).empty()) << Describe(Of(_report, Rule::Scale));
        EXPECT_TRUE(Of(_report, Rule::Family).empty()) << Describe(Of(_report, Rule::Family));
    }

    TEST_F(MahjongUiStyleTest, TheWholeSkinInRolesOfThePaletteAndOnTheScaleIsNoViolation) {
        EXPECT_TRUE(CheckStyle(OneElement(kSkinAttributes, kSkinText)).violations.empty());
        // four radii (a header band: round on top only), the zero border of a row, a state tint, a hard shadow, the other family
        EXPECT_TRUE(SkinWith("cornerRadius=\"12\"", "cornerRadius=\"16,16,0,0\"").violations.empty());
        EXPECT_TRUE(SkinWith("borderWidth=\"2\"", "borderWidth=\"0\"").violations.empty());
        EXPECT_TRUE(CheckStyle(OneElement(kSkinAttributes, Broken(kSkinText, "Russo One", "PT Sans"))).violations.empty());
        EXPECT_TRUE(SkinWith("shadow=\"0,4,8,0,@shadow\"", "shadow=\"0,4,0,0,@shadow\"").violations.empty());
    }

    TEST_F(MahjongUiStyleTest, ASkinColourThatIsNoRoleOfThePaletteIsCaught) {
        for (const auto& [from, to] : {Pair<const char*, const char*>{"borderColor=\"@frameLight\"", "borderColor=\"140,150,180,255\""},
                                       {"gradientColor=\"@primaryDeep\"", "gradientColor=\"@primaryNope\""},
                                       {"highlight=\"@highlight\"", "highlight=\"255,255,255,60\""},
                                       {"shadow=\"0,4,8,0,@shadow\"", "shadow=\"0,4,8,0,0,0,0,90\""},
                                       {"shadow=\"0,4,8,0,@shadow\"", "shadow=\"0,4,8,0,@nope\""},
                                       {"glow=\"0,0,8,0,@glowPrimary\"", "glow=\"0,0,8,0,90,200,120,160\""},
                                       {"borderColor=\"@frameLight\"", "borderColor=\"grey\""},
                                       {"shadow=\"0,4,8,0,@shadow\"", "shadow=\"soft\""}}) {
            const Report report = SkinWith(from, to);
            EXPECT_FALSE(Of(report, Rule::Colour).empty()) << to;
            EXPECT_TRUE(Of(report, Rule::Scale).empty()) << to;
            EXPECT_TRUE(Of(report, Rule::Family).empty()) << to;
        }
    }

    TEST_F(MahjongUiStyleTest, ATextOutlineShadowOrTintThatIsNotARoleOrWhiteIsCaught) {
        for (const auto& [from, to] : {Pair<const char*, const char*>{"textOutline=\"2,@outline\"", "textOutline=\"2,16,18,26,255\""},
                                       {"textOutline=\"2,@outline\"", "textOutline=\"2,@nope\""},
                                       {"textShadow=\"0,2,@shadow\"", "textShadow=\"0,2,0,0,0,90\""},
                                       {"textShadow=\"0,2,@shadow\"", "textShadow=\"0,2,@nope\""},
                                       {"tint=\"255,255,255,255\" hoverTint", "tint=\"255,255,254,255\" hoverTint"},
                                       {"tint=\"255,255,255,255\" hoverTint", "tint=\"@primary\" hoverTint"},
                                       {"hoverTint=\"255,255,255,255\"", "hoverTint=\"250,250,250,255\""}}) {
            String components = kSkinText;
            const size_t at = components.find(from);
            ASSERT_NE(at, String::npos) << from;
            components.replace(at, String(from).size(), to);
            const Report report = CheckStyle(OneElement(kSkinAttributes, components));
            EXPECT_EQ(Of(report, Rule::Colour).size(), 1u) << to;
            EXPECT_EQ(report.violations.size(), 1u) << to;
        }
    }

    TEST_F(MahjongUiStyleTest, ACornerRadiusOrBorderWidthOffTheScaleIsCaught) {
        for (const auto& [from, to] : {Pair<const char*, const char*>{"cornerRadius=\"12\"", "cornerRadius=\"10\""},
                                       {"cornerRadius=\"12\"", "cornerRadius=\"16,16,16,9\""},
                                       {"cornerRadius=\"12\"", "cornerRadius=\"big\""},
                                       {"borderWidth=\"2\"", "borderWidth=\"3\""}}) {
            const Report report = SkinWith(from, to);
            EXPECT_EQ(Of(report, Rule::Scale).size(), 1u) << to;
            EXPECT_EQ(report.violations.size(), 1u) << to;
        }
        // a round button has half its side, and only when it is a square
        EXPECT_TRUE(CheckStyle(OneElement("type=\"UIElement\" name=\"Round\" width=\"56\" height=\"56\" cornerRadius=\"28\"", kClicker)).violations.empty());
        EXPECT_FALSE(CheckStyle(OneElement("type=\"UIElement\" name=\"Round\" width=\"56\" height=\"48\" cornerRadius=\"28\"", kClicker)).violations.empty());
        EXPECT_FALSE(CheckStyle(OneElement("type=\"UIElement\" name=\"Round\" width=\"56\" height=\"56\" cornerRadius=\"24\"", kClicker)).violations.empty());
        // the `set` of a variant is held to the same scale
        const String variant = "<root><element type=\"UIElement\" name=\"A\"><components><component type=\"UITextComponent\" /></components></element><variant><set element=\"A\" "
                               "cornerRadius=\"12\" /></variant></root>";
        EXPECT_TRUE(CheckStyle(variant).violations.empty());
        EXPECT_FALSE(Of(CheckStyle(Broken(variant, "cornerRadius=\"12\"", "cornerRadius=\"13\"")), Rule::Scale).empty());
    }

    TEST_F(MahjongUiStyleTest, TheNumbersOfAShadowOrGlowOffTheGridAreCaught) {
        for (const auto& [from, to] : {Pair<const char*, const char*>{"shadow=\"0,4,8,0,@shadow\"", "shadow=\"0,3,8,0,@shadow\""},
                                       {"shadow=\"0,4,8,0,@shadow\"", "shadow=\"2,4,8,0,@shadow\""},
                                       {"shadow=\"0,4,8,0,@shadow\"", "shadow=\"0,4,6,0,@shadow\""},
                                       {"shadow=\"0,4,8,0,@shadow\"", "shadow=\"0,4,8,1,@shadow\""},
                                       {"glow=\"0,0,8,0,@glowPrimary\"", "glow=\"0,0,10,0,@glowPrimary\""}}) {
            const Report report = SkinWith(from, to);
            EXPECT_EQ(Of(report, Rule::Grid).size(), 1u) << to;
            EXPECT_EQ(report.violations.size(), 1u) << to;
        }
    }

    TEST_F(MahjongUiStyleTest, AFontFamilyOrWeightOfNoneOfTheGameIsCaught) {
        for (const auto& [from, to] :
             {Pair<const char*, const char*>{"fontFamily=\"Russo One\"", "fontFamily=\"Arial\""}, {"fontWeight=\"700\"", "fontWeight=\"600\""}, {"fontWeight=\"700\"", "fontWeight=\"bold\""}}) {
            String components = kSkinText;
            const size_t at = components.find(from);
            ASSERT_NE(at, String::npos) << from;
            components.replace(at, String(from).size(), to);
            const Report report = CheckStyle(OneElement(kSkinAttributes, components));
            EXPECT_EQ(Of(report, Rule::Family).size(), 1u) << to;
            EXPECT_EQ(report.violations.size(), 1u) << to;
        }
    }

    TEST_F(MahjongUiStyleTest, EveryCanvasMotionOfTheFileIsTheNamedOne) {
        EXPECT_TRUE(Of(_report, Rule::Motion).empty()) << Describe(Of(_report, Rule::Motion));
        // the walk did find the canvases: a card and a plate of the lists carry the fields in the file
        EXPECT_NE(_text.find(Written("transitionScaleFrom", kMotionScaleFrom)), String::npos);
        EXPECT_NE(_text.find(Written("transitionDuration", kMotionShowSeconds)), String::npos);
    }

    TEST_F(MahjongUiStyleTest, ACanvasMotionOffTheNamedNumbersIsCaught) {
        const String sound = OneCanvas("Setup", RiseMotion());
        EXPECT_TRUE(CheckStyle(sound).violations.empty());
        const String scale = Written("transitionScaleFrom", kMotionScaleFrom);
        const Pair<String, String> defects[] = {{Written("transitionDuration", kMotionShowSeconds), Written("transitionDuration", 2.0f * kMotionShowSeconds)},
                                                {Written("transitionHideDuration", kMotionHideSeconds), Written("transitionHideDuration", 2.0f * kMotionHideSeconds)},
                                                {Written("transitionEase", kMotionEase), Written("transitionEase", "Linear")},
                                                {scale, Written("transitionScaleFrom", kMotionScaleFrom / 2.0f)},
                                                {scale, Written("transitionSlideY", 8)}};
        for (const auto& [from, to] : defects) {
            const Report report = CheckStyle(Broken(sound, from, to));
            EXPECT_FALSE(Of(report, Rule::Motion).empty()) << to.c_str();
            EXPECT_TRUE(Of(report, Rule::Colour).empty()) << to.c_str();
            EXPECT_TRUE(Of(report, Rule::Grid).empty()) << to.c_str();
        }
    }

    TEST_F(MahjongUiStyleTest, TheMotionRuleKnowsCardsPlatesAndTheCanvasesWithNone) {
        EXPECT_TRUE(CheckStyle(OneCanvas("Setup", RiseMotion())).violations.empty());
        EXPECT_TRUE(CheckStyle(OneCanvas("HandOver", FadeMotion())).violations.empty());
        EXPECT_TRUE(CheckStyle(OneCanvas("HudMenu", "visible=\"true\"")).violations.empty()) << "a state bound canvas has none";
        EXPECT_FALSE(CheckStyle(OneCanvas("Setup", FadeMotion())).violations.empty()) << "a card must rise";
        EXPECT_FALSE(CheckStyle(OneCanvas("HandOver", RiseMotion())).violations.empty()) << "a plate must not scale";
        EXPECT_FALSE(CheckStyle(OneCanvas("HudMenu", FadeMotion())).violations.empty()) << "a state bound canvas must not fade";
        EXPECT_FALSE(CheckStyle(OneCanvas("Setup", "")).violations.empty()) << "a card without its motion";
    }

    TEST_F(MahjongUiStyleTest, TheGroundOfTheTablePaintsInTheMarksAndTokensOfTheTable) {
        const GroundMark marks[] = {{"PanelLight", "color", kPanelTurnLight},   {"PanelDealer", "color", kPanelDealerMark}, {"Turn", "color", kTurnMark},
                                    {"Turn", "borderColor", kSeatTurnFrame},    {"Dealer", "color", kDealerMark},           {"CallingBox", "borderColor", kCallingFrame},
                                    {"Blink", "color", kClaimHighlight},        {"Lost", "borderColor", kClaimLostFrame},   {"Acting", "color", kTurnMark},
                                    {"NewSet", "color", kClaimHighlight},       {"Calling0", "borderColor", kCallingFrame}, {"Calling1", "borderColor", kCallingFrame},
                                    {"Calling2", "borderColor", kCallingFrame}, {"Calling3", "borderColor", kCallingFrame}};
        const String corner = Format("{}", kSeatPlateCorner);
        const String calling = Format("{}", kCallingFrameWidth);
        const String turnWidth = Format("{}", kSeatTurnFrameWidth);
        const String shadow = Format("0,{},{},0,@plateShadow", kShadowOffsetY, kShadowBlur);
        const String emblem = Format("{}", kEmblemBoxSize);
        // Every element of the name has each of its sizes
        Vector<GroundSize> sizes = {{"RackWood", "margin", Format("{},0,{},{}", kHandRackLipWidth, kHandRackLipWidth, kHandRackLipWidth)},
                                    {"Turn", "cornerRadius", corner},
                                    {"Turn", "borderWidth", turnWidth},
                                    {"Dealer", "margin", Format("{},0,{},0", kSeatPlateCorner, kSeatPlateCorner)},
                                    {"Dealer", "height", Format("{}", kDealerMarkHeight)},
                                    {"Blink", "cornerRadius", corner},
                                    {"Lost", "cornerRadius", corner},
                                    {"Lost", "borderWidth", turnWidth},
                                    {"CallingBox", "borderWidth", calling},
                                    {"Calling0", "borderWidth", calling},
                                    {"Calling1", "borderWidth", calling},
                                    {"Calling2", "borderWidth", calling},
                                    {"Calling3", "borderWidth", calling}};
        // The rim round the view and the lip inside it
        const String rimMargin = Format("0,{},0,{}", kRimWidth, kRimWidth);
        const String lipMargin = Format("0,{},0,{}", kRimWidth + kFeltLipWidth, kRimWidth + kFeltLipWidth);
        const String lipAlong = Format("{},0,{},0", kRimWidth, kRimWidth);
        const String rimWidth = Format("{}", kRimWidth);
        const String lipWidth = Format("{}", kFeltLipWidth);
        const String back = Format("{}", -kRimWidth);
        sizes.insert(sizes.end(), {{"RimTop", "height", rimWidth},
                                   {"RimBottom", "height", rimWidth},
                                   {"RimLeft", "width", rimWidth},
                                   {"RimLeft", "margin", rimMargin},
                                   {"RimRight", "width", rimWidth},
                                   {"RimRight", "margin", rimMargin},
                                   {"LipTop", "height", lipWidth},
                                   {"LipTop", "y", rimWidth},
                                   {"LipTop", "margin", lipAlong},
                                   {"LipBottom", "height", lipWidth},
                                   {"LipBottom", "y", back},
                                   {"LipBottom", "margin", lipAlong},
                                   {"LipLeft", "width", lipWidth},
                                   {"LipLeft", "x", rimWidth},
                                   {"LipLeft", "margin", lipMargin},
                                   {"LipRight", "width", lipWidth},
                                   {"LipRight", "x", back},
                                   {"LipRight", "margin", lipMargin}});
        for (const char* box : {"Emblem", "TurnRing", "CallingRing", "CallingBox"}) {
            sizes.push_back({box, "y", Format("{}", kEmblemBoxTop)});
            sizes.push_back({box, "width", emblem});
            sizes.push_back({box, "height", emblem});
        }
        for (const char* panel : {"CenterPanel", "Plate0", "Plate1", "Plate2", "Plate3"}) {
            sizes.push_back({panel, "cornerRadius", corner});
            sizes.push_back({panel, "borderWidth", Format("{}", kSeatPlateBorder)});
            sizes.push_back({panel, "shadow", shadow});
        }
        pugi::xml_document document;
        ASSERT_TRUE(document.load_string(_text.c_str()));
        const pugi::xpath_node_set elements = document.select_nodes(Format("//node[@name='{}']//element", kGroundNode).c_str());
        ASSERT_FALSE(elements.empty());

        Array<int, std::size(marks)> painted{};
        for (const pugi::xpath_node& found : elements) {
            const pugi::xml_node element = found.node();
            const String name = AttributeOf(element, "name");
            for (const char* attribute : {"color", "gradientColor", "borderColor", "highlight"}) {
                const String text = AttributeOf(element, attribute);
                if (text.empty() || IsGroundRole(text.c_str())) {
                    continue;
                }
                const auto mark = std::find_if(std::begin(marks), std::end(marks), [&](const GroundMark& entry) { return name == entry.element && StringView(attribute) == entry.attribute; });
                ASSERT_NE(mark, std::end(marks)) << name.c_str() << " " << attribute << ": a literal of no mark, a token of no palette";
                const Optional<Color> color = UIText::ParseColor(text.c_str());
                ASSERT_TRUE(color) << name.c_str() << " " << attribute;
                EXPECT_TRUE(SameColor(*color, mark->color)) << name.c_str() << " " << attribute;
                ++painted[static_cast<size_t>(mark - std::begin(marks))];
            }
        }
        for (size_t i = 0; i < std::size(marks); ++i) {
            EXPECT_GT(painted[i], 0) << marks[i].element << " " << marks[i].attribute << ": painted by no element";
        }
        for (const GroundSize& size : sizes) {
            const pugi::xpath_node_set named = document.select_nodes(Format("//node[@name='{}']//element[@name='{}']", kGroundNode, size.element).c_str());
            EXPECT_FALSE(named.empty()) << size.element;
            for (const pugi::xpath_node& element : named) {
                EXPECT_EQ(AttributeOf(element.node(), size.attribute), size.value) << size.element << " " << size.attribute;
            }
        }
    }

    TEST_F(MahjongUiStyleTest, TheNamesOfThePaletteAreUniqueAndItsColoursAreDifferent) {
        for (size_t i = 0; i < kUiPaletteNames.size(); ++i) {
            for (size_t j = i + 1; j < kUiPaletteNames.size(); ++j) {
                EXPECT_STRNE(kUiPaletteNames[i], kUiPaletteNames[j]);
                EXPECT_FALSE(SameColor(PaletteColor(kUiPaletteNames[i]), PaletteColor(kUiPaletteNames[j]))) << kUiPaletteNames[i] << " and " << kUiPaletteNames[j] << " are one colour";
            }
        }
    }

}  // namespace BECore::Mahjong::Tests
