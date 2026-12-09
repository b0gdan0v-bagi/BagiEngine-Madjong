#include <Common/TempPath.h>
#include <Events/ClipboardEvents.h>
#include <Mahjong/Components/MahjongOnlineComponent.h>
#include <Mahjong/Components/MahjongTableComponent.h>
#include <Mahjong/Components/MahjongUploadComponent.h>
#include <tests/GameFileEnvironments.h>
#include <tests/MahjongOnlineTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/MatchLogTestSupport.h>
#include <tests/StringsTestSupport.h>

/**
 * The `Screen` canvases of the shipped scene on dense screens: the touch floor counts window units (`Components/CanvasTouchFloor.h`), so
 * a density changes no layout in canvas units, and the small phone windows, where the floor holds, keep every control a touch target with
 * nothing cut, overlapped or off the window.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kDenseDensity = 2.0f;
        constexpr float kKeyAir = 4.0f;

        /// The window of the same window units at `density` times the output pixels per unit.
        MatrixWindow AtDensity(MatrixWindow window, float density) {
            window.outputWidth *= density;
            window.outputHeight *= density;
            window.safeArea = {window.safeArea.x * density, window.safeArea.y * density, window.safeArea.w * density, window.safeArea.h * density};
            window.pixelDensity *= density;
            return window;
        }

        void CollectElements(UIElement& element, Vector<UIElement*>& found) {
            found.push_back(&element);
            for (const auto& child : element.children) {
                CollectElements(*child, found);
            }
        }

        using ScreenCanvas = Pair<String, IntrusivePtr<UICanvasComponent>>;

        /// Every `Screen` canvas on a node of the scene, with the name of the node.
        Vector<ScreenCanvas> ScreenCanvasesOf(Scene& scene) {
            Vector<ScreenCanvas> canvases;
            for (const auto& child : scene.GetRootNode().GetChildren()) {
                const auto canvas = child->GetComponent<UICanvasComponent>();
                if (canvas && canvas->_space == CanvasSpace::Screen) {
                    const StringView name = child->GetName().ToStringView();
                    canvases.push_back({String(name.data(), name.size()), canvas});
                }
            }
            return canvases;
        }

        /// A screen in a window where its card is too tall at the touch floor: it is fitted down and controls fall under the touch minimum,
        /// at a density of 1 too. Only a compact landscape layout of the card removes a row; the touch size is all it excuses.
        struct SmallControls {
            StringView node;
            StringView state;
            StringView window;
        };

        constexpr SmallControls kSmallControls[] = {
            {"Setup", "with Continue", "phone 780x300 @2.6"},
            {"Setup", "with Continue", "phone 780x300 @2.6 notch"},
            {"Setup", "with Continue", "phone 915x330 @2.6"},
            {"Setup", "with Continue", "phone 915x330 @2.6 side insets"},
            {"Options", "with the rows of the upload", "phone 780x300 @2.6"},
            {"Options", "with the rows of the upload", "phone 780x300 @2.6 notch"},
            {"Options", "with the rows of the upload", "phone 915x330 @2.6"},
            {"Options", "with the rows of the upload", "phone 915x330 @2.6 side insets"},
            {"Online", "host", "phone 780x300 @2.6 notch"},
            {"Online", "the lobby of the host", "phone 780x300 @2.6 notch"},
            // The Russian words alone push the name pad over
            {"OnlineEntry", "the name", "phone 780x300 @2.6"},
            {"OnlineEntry", "the name", "phone 780x300 @2.6 notch"},
        };

    }  // namespace

    class MahjongCanvasDensityTest : public MahjongTableTestBase {
    protected:
        Vector<ScreenCanvas> ScreenCanvases() const {
            Scene* scene = TableScene();
            if (scene == nullptr) {
                return {};
            }
            return ScreenCanvasesOf(*scene);
        }

        void DrawIn(const MatrixWindow& window) {
            SetWindow(*_renderer, window);
            Draw();
        }
    };

    TEST_F(MahjongCanvasDensityTest, TheButtonsOfTheHudMenuAreTouchTargetsInASmallWindowAtADensityOf2) {
        const MatrixWindow dense = MakePhoneWindow(360.0f, 640.0f, kDenseDensity);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        DrawIn(dense);
        const UICanvasComponent& menu = Require(Canvas("HudMenu"));
        const float scale = menu.GetLayout().GetResolved().scale;
        for (const char* name : {"Rules", "Options", "NewGame"}) {
            const UIElement& button = Require(Element("HudMenu", name));
            ASSERT_FALSE(button.rect.IsEmpty()) << name;
            EXPECT_GE(std::min(button.rect.w, button.rect.h) * scale / dense.pixelDensity, EngineTouchMinimum()) << name;
        }
    }

    TEST_F(MahjongCanvasDensityTest, TheFloorOfEveryScreenCanvasFollowsTheDensityAndComesBackToTheFiles) {
        const Vector<ScreenCanvas> canvases = ScreenCanvases();  // before the first draw: the floors are the files'
        ASSERT_GE(canvases.size(), 10u);
        Vector<float> files;
        for (const auto& [node, canvas] : canvases) {
            EXPECT_GT(canvas->_minScale, 0.0f) << node.c_str();
            files.push_back(canvas->_minScale);
        }
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        for (const float density : {kDenseDensity, 1.0f, kDenseDensity, 2.6f, 1.0f}) {
            DrawIn(MakePhoneWindow(360.0f, 640.0f, density));
            Draw();  // a second frame at the same density must not scale a floor again
            for (size_t i = 0; i < canvases.size(); ++i) {
                const auto& [node, canvas] = canvases[i];
                EXPECT_FLOAT_EQ(canvas->_minScale, CanvasFloor(files[i], density)) << node.c_str() << " at " << density;
                if (canvas->_visible) {  // a hidden canvas does not lay out
                    EXPECT_FLOAT_EQ(canvas->GetLayout().params.minScale, canvas->_minScale) << node.c_str() << " lays out with it in the same frame, at " << density;
                }
                EXPECT_FLOAT_EQ(_table->GetTouchFloor().FileFloorOf(*canvas), files[i]) << node.c_str();
            }
        }
    }

    TEST_F(MahjongCanvasDensityTest, AScreenCanvasAtADensityOf2LaysOutAsAtADensityOf1InTheSameWindowUnits) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        size_t compared = 0;
        size_t capped = 0;
        Vector<UIElement*> elements;
        Vector<Rect> atOne;
        for (const auto& [node, canvas] : ScreenCanvases()) {
            elements.clear();
            CollectElements(canvas->GetRoot(), elements);
            ForEachMatrixWindow([&](const MatrixWindow& window) {
                for (const float userScale : {1.0f, 1.5f}) {
                    const float one = LayOutInWindow(*canvas, window, canvas->_scaleMode, userScale).scale;
                    atOne.clear();
                    for (const UIElement* element : elements) {
                        atOne.push_back(element->rect);
                    }
                    const float two = LayOutInWindow(*canvas, AtDensity(window, kDenseDensity), canvas->_scaleMode, userScale).scale;
                    // `maxScale` counts output pixels too, so the doubled window of a very large one stops at it
                    if (kDenseDensity * one > canvas->_maxScale) {
                        EXPECT_FLOAT_EQ(two, canvas->_maxScale) << node.c_str() << " " << window.label.c_str();
                        ++capped;
                        continue;
                    }
                    const String label = Format("{} {} x{}", node.c_str(), window.label.c_str(), userScale);
                    EXPECT_NEAR(two, kDenseDensity * one, 0.0001f) << label.c_str();
                    for (size_t i = 0; i < elements.size(); ++i) {
                        EXPECT_TRUE(SameRect(elements[i]->rect, atOne[i], kLayoutTolerance)) << label.c_str() << " " << elements[i]->name.ToStringView().data();
                    }
                    ++compared;
                }
            });
        }
        EXPECT_LT(capped, compared);
    }

    /// The screens of the game with every part a player can meet: a hub world for the rooms and a page that can post, so the tester's
    /// question and its rows of `Options` show.
    class MahjongDenseScreensTest : public MahjongHubSceneLayer<MahjongTableTestBase> {
    protected:
        void SetUp() override {
            _prefsFolder = BECore::Tests::TestTempDirectory("bagi-mahjong-density-prefs");
            BECore::Tests::MakeEmptyDirectory(_prefsFolder);
            MahjongUploadComponent::Overrides& overrides = MahjongUploadComponent::TestOverrides();
            overrides.poster = &_poster;
            overrides.folder = _prefsFolder;
            overrides.remembered = true;
            MahjongHubSceneLayer::SetUp();
        }

        void TearDown() override {
            _hosts.clear();
            MahjongUploadComponent::TestOverrides() = {};
            MahjongHubSceneLayer::TearDown();
            BECore::Tests::RemoveDirectory(_prefsFolder);
        }

        void Frame() {
            HubFrame(_hosts);
        }

        void Act(const char* action, const char* value = "") {
            EmitAction(action, value);
            Frame();
        }

        /// The panel closed and opened again by the button of `Setup`: its first page.
        void ReopenPanel() {
            Act("MahjongOnlineClose");
            ASSERT_NO_FATAL_FAILURE(Press("Setup", "SetupOnline"));
        }

        /// The panel is on `page` and what shows it fits (`ExpectFitsThePhones`).
        void ExpectPage(OnlinePage page, const char* state, const char* node = "Online", float air = kButtonAir) {
            ASSERT_EQ(Require(MahjongOnlineComponent::GetActive()).Screens().Page(), page) << state;
            ExpectFitsThePhones(node, state, air);
        }

        void Press(const char* node, const char* element) {
            SettleTransitions();
            ASSERT_TRUE(ClickElement(node, element)) << node << " " << element;
            Frame();
        }

        /// In both languages, the screen on `node` as the game shows it now, laid out in each of the small phone windows: nothing the
        /// validator finds (outside the canvas, an overlap, a text that does not fit, a control under the touch minimum) and no word cut,
        /// `air` units kept free each side of a control. A row of `kSmallControls` lets its window have small controls, and fails when
        /// no language has one there.
        void ExpectFitsThePhones(const char* node, const char* state, float air = kButtonAir) {
            Vector<const SmallControls*> excused;
            for (const SmallControls& row : kSmallControls) {
                if (row.node == node && row.state == state) {
                    excused.push_back(&row);
                }
            }
            Vector<const SmallControls*> met;
            ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
                ASSERT_TRUE(_game->SetLanguage(language));
                Frame();
                SettleTransitions();
                ASSERT_TRUE(CanvasShown(node)) << state;
                UICanvasComponent& canvas = Require(Canvas(node));
                for (const MatrixWindow& window : PhoneWindows()) {
                    const String label = Format("{} ({}) {} {}", node, state, window.label.c_str(), language.ToStringView().data());
                    const float scale = LayOutInWindow(canvas, window).scale;
                    UILayoutValidatorOptions options;
                    options.minTouchSize = EngineTouchMinimum();
                    options.pixelDensity = window.pixelDensity;
                    Vector<UILayoutIssue> issues = canvas.GetLayout().Validate(options);
                    for (const SmallControls* row : excused) {
                        if (row->window != StringView(window.label.c_str())) {
                            continue;
                        }
                        const auto small = eastl::remove_if(issues.begin(), issues.end(), [](const UILayoutIssue& issue) { return issue.kind == UILayoutIssueKind::TouchTargetTooSmall; });
                        if (small != issues.end()) {
                            met.push_back(row);
                            issues.erase(small, issues.end());
                        }
                    }
                    EXPECT_TRUE(issues.empty()) << BECore::Tests::DescribeMatrixFailures({{label, issues}}).c_str();
                    Vector<const UIElement*> controls;
                    CollectTextControls(canvas.GetRoot(), controls);
                    for (const UIElement* control : controls) {
                        if (control->rect.IsEmpty()) {
                            continue;
                        }
                        const float spare = control->IsInteractive() ? air : 0.0f;
                        const UIContentFit fit = control->CheckContent(control->rect.w - 2.0f * spare, control->rect.h, scale);
                        EXPECT_TRUE(!fit.hasContent || fit.fits) << label.c_str() << ": " << control->name.ToStringView().data() << " cuts its text";
                    }
                }
                Draw();  // the next click needs the rects of the fixture's own window
            });
            for (const SmallControls* row : excused) {
                EXPECT_NE(eastl::find(met.begin(), met.end(), row), met.end())
                    << node << " (" << state << ") " << row->window.data() << ": no control is small there, remove the row of kSmallControls";
            }
        }

        FakeUploadPoster _poster;
        Path _prefsFolder;
        Vector<UniquePtr<HubPlayer>> _hosts;
    };

    TEST_F(MahjongDenseScreensTest, TheQuestionTheHomeScreenTheSeatChoiceAndTheOptionsFitTheSmallPhoneWindows) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Frame();
        ExpectFitsThePhones("Consent", "the question");
        ASSERT_NO_FATAL_FAILURE(Press("Consent", "ConsentDecline"));

        // The HUD does not show the home screen yet: the test does, with the row of a saved match
        Scene* scene = TableScene();
        ASSERT_NE(scene, nullptr);
        ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*scene, "Home"_intern, true));
        Require(Canvas("Home")).SetElementVisible("HomeContinue"_intern, true);
        Frame();
        ExpectFitsThePhones("Home", "with Continue");
        ASSERT_TRUE(UICanvasComponent::SetVisibleByName(*scene, "Home"_intern, false));

        _game->OpenSetup();
        Frame();
        Require(Canvas("Setup")).SetElementVisible("Continue"_intern, true);  // the row of a saved match
        ExpectFitsThePhones("Setup", "with Continue");
        _game->CloseSetup();
        _game->OpenOptions();
        Frame();
        ExpectFitsThePhones("Options", "with the rows of the upload");

        ASSERT_TRUE(_game->OpenStats());
        Frame();
        ExpectFitsThePhones("Stats", "the first page");
        _game->GetStatsScreen().StepPage(_game->GetStats(), static_cast<int>(StatsSection::BestHand) - static_cast<int>(StatsSection::Matches));
        Frame();
        ExpectFitsThePhones("Stats", "the best hand");
        _game->GetStatsScreen().Restart(StatsSource::Online);
        Frame();
        ExpectFitsThePhones("Stats", "the rating");
    }

    TEST_F(MahjongDenseScreensTest, ThePagesOfTheOnlinePanelFitTheSmallPhoneWindows) {
        Frame();
        ASSERT_NO_FATAL_FAILURE(Press("Consent", "ConsentDecline"));
        for (const char* name : {"Ann", "Bo", "Cy", "Di"}) {
            _hosts.push_back(MakeUnique<HubPlayer>(_world));
            OnlineRoomOptions options{kShortMatchHands, kMinLevel};
            options.isPublic = true;
            OnlineClient& host = _hosts.back()->Client();
            ASSERT_TRUE(host.Host(kUrl, name, options));
            ASSERT_TRUE(PumpFrames([&] { return host.Stage() == OnlineStage::Lobby; }, _hosts));
        }
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenSetup();
        Frame();
        ASSERT_NO_FATAL_FAILURE(Press("Setup", "SetupOnline"));
        ExpectPage(OnlinePage::Menu, "menu");
        Act("MahjongOnlineJoin");
        ExpectPage(OnlinePage::Join, "join");
        ASSERT_NO_FATAL_FAILURE(Press("Online", "OnlineCode"));
        ClipboardEvents::PasteEvent::Emit("hello world");  // no code in it: the pad says so in its note
        Frame();
        ExpectPage(OnlinePage::Entry, "the code with a note", "OnlineEntry", kKeyAir);
        Act("MahjongOnlineDone");
        ASSERT_NO_FATAL_FAILURE(ReopenPanel());
        Act("MahjongOnlineHost");
        ExpectPage(OnlinePage::Host, "host");
        ASSERT_NO_FATAL_FAILURE(Press("Online", "OnlineName"));
        ExpectPage(OnlinePage::Entry, "the name", "OnlineEntry", kKeyAir);
        Act("MahjongOnlineDone");
        ASSERT_NO_FATAL_FAILURE(Press("Online", "OnlineCreate"));
        ASSERT_TRUE(PumpFrames([&] { return _game->GetOnline().Stage() == OnlineStage::Lobby; }, _hosts));
        Frame();
        ExpectPage(OnlinePage::Lobby, "the lobby of the host");
        ASSERT_NO_FATAL_FAILURE(Press("Online", "OnlineLeave"));
        ASSERT_TRUE(PumpFrames([&] { return _game->GetOnline().Stage() == OnlineStage::Idle; }, _hosts));
        Act("MahjongOnlineRooms");
        ASSERT_TRUE(PumpFrames([&] { return _game->GetOnline().Rooms().loaded; }, _hosts));
        Frame();
        ExpectPage(OnlinePage::Rooms, "rooms");
    }

    TEST_F(MahjongDenseScreensTest, TheButtonsOverTheTableFitTheSmallPhoneWindows) {
        Frame();
        ASSERT_NO_FATAL_FAILURE(Press("Consent", "ConsentDecline"));
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Frame();
        ExpectFitsThePhones("HudMenu", "in play");
        _game->OpenRules();
        Frame();
        ExpectFitsThePhones("RulesAction", "the rules");
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        TableSession& session = _game->GetSession();
        for (int guard = 0; guard < 600 && session.GetPhase() == SessionPhase::Playing; ++guard) {
            session.RunComputers();
            if (session.GetPhase() == SessionPhase::Playing) {
                const TableView view = MakeTableView(Hand(), session.Actor());
                ASSERT_TRUE(session.PerformPerson(view.legal.front()).has_value());
            }
        }
        ASSERT_EQ(session.GetPhase(), SessionPhase::HandOver);
        Frame();
        ExpectFitsThePhones("HandOverAction", "a hand a person played");
        ASSERT_TRUE(_game->CanReview());
        _game->OpenReview();
        Frame();
        ExpectFitsThePhones("ReviewAction", "the review");
    }

    TEST_F(MahjongDenseScreensTest, TheCoverAndTheStandingsFitTheSmallPhoneWindows) {
        Frame();
        ASSERT_NO_FATAL_FAILURE(Press("Consent", "ConsentDecline"));
        constexpr SeatSetup kPeopleAtSeats1And2{SeatKind::Computer, SeatKind::Person, SeatKind::Person, SeatKind::Computer};
        ASSERT_NO_FATAL_FAILURE(StartWith(kPeopleAtSeats1And2, ClaimWindowModel()));
        Frame();
        ExpectFitsThePhones("Handoff", "the cover");

        MahjongSettings settings = _game->GetSettings();
        settings.handsPerMatch = kShortMatchHands;
        _game->SetSettings(settings);
        ASSERT_NO_FATAL_FAILURE(Start(kAllComputers));
        TableSession& session = _game->GetSession();
        for (int hand = 0; hand < kHandLimitPerMatch && _game->GetMatch().GetPhase() != MatchPhase::Finished; ++hand) {
            session.RunComputers();
            ASSERT_TRUE(session.NextHand().has_value());
        }
        ASSERT_EQ(_game->GetMatch().GetPhase(), MatchPhase::Finished);
        Frame();
        Require(Canvas("MatchOver")).SetElementVisible("MatchCoachRow"_intern, true);
        ExpectFitsThePhones("MatchOver", "the standings");
    }

}  // namespace BECore::Mahjong::Tests
