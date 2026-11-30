#include <Mahjong/Components/MahjongTableComponent.h>
#include <tests/GameFileEnvironments.h>
#include <tests/MahjongTouchTestSupport.h>

/**
 * The touch floor of the `Screen` canvases of the shipped scene on a dense screen (`Components/CanvasTouchFloor.h`), through the draw of the
 * scene.
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kDenseDensity = 2.0f;

    }  // namespace

    class MahjongCanvasDensityTest : public MahjongTableTestBase {
    protected:
        /// Every `Screen` canvas on a node of the scene, with the name of the node.
        Vector<Pair<String, IntrusivePtr<UICanvasComponent>>> ScreenCanvases() const {
            Vector<Pair<String, IntrusivePtr<UICanvasComponent>>> canvases;
            Scene* scene = _manager->GetSceneByName("MahjongScene"_intern);
            if (scene == nullptr) {
                ADD_FAILURE() << "no scene MahjongScene";
                return canvases;
            }
            for (const auto& child : scene->GetRootNode().GetChildren()) {
                const auto canvas = child->GetComponent<UICanvasComponent>();
                if (canvas && canvas->_space == CanvasSpace::Screen) {
                    const StringView name = child->GetName().ToStringView();
                    canvases.push_back({String(name.data(), name.size()), canvas});
                }
            }
            return canvases;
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
        const auto canvases = ScreenCanvases();  // before the first draw: the floors are the files'
        ASSERT_GE(canvases.size(), 10u);
        Vector<float> files;
        for (const auto& [node, canvas] : canvases) {
            EXPECT_GT(canvas->_minScale, 0.0f) << node.c_str();
            files.push_back(canvas->_minScale);
        }
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        for (const float density : {kDenseDensity, 1.0f, kDenseDensity, 2.6f, 1.0f}) {
            const MatrixWindow window = MakePhoneWindow(360.0f, 640.0f, density);
            DrawIn(window);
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

}  // namespace BECore::Mahjong::Tests
