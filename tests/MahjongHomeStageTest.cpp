#include <BECore/Logger/LogEvent.h>
#include <BECore/Model/GltfImport.h>
#include <BECore/Renderer/Render3D/Camera3D.h>
#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Scene/Spatial/Camera3DComponent.h>
#include <BECore/Scene/Spatial/MeshRendererComponent.h>
#include <BECore/Scene/Spatial/ModelRendererComponent.h>
#include <Common/LogRecorder.h>
#include <Common/TestFiles.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Table/HomeStage.h>
#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <tests/AtlasTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>

/**
 * The 3D table behind the menu of Home: the pure rules of `Table/HomeStage.h` (here, against the engine's own camera) and the scene
 * that carries them out (below).
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kPixelTolerance = 0.5f;
        /// The fit is exact at the table's centre depth; the tilt brings the front of the rim nearer, so it is a few percent larger there, and the share
        /// `kStageFill` leaves room for that: the rim stays inside the smaller side of the stage.
        constexpr float kPerspectiveSlack = 1.06f;
        constexpr int kCircleSamples = 32;

        struct Window {
            float width = 0.0f;
            float height = 0.0f;
        };

        constexpr Window kWindows[] = {{1920.0f, 1080.0f}, {1280.0f, 720.0f}, {720.0f, 1280.0f}, {2520.0f, 1080.0f}, {640.0f, 360.0f}};

        /// A rect of the window as fractions of its size: at the left (the landscape stage), in the middle and along the top (the portrait one).
        struct StageFractions {
            float x = 0.0f;
            float y = 0.0f;
            float w = 0.0f;
            float h = 0.0f;
        };

        constexpr StageFractions kStages[] = {{0.04f, 0.15f, 0.45f, 0.7f}, {0.25f, 0.2f, 0.5f, 0.6f}, {0.1f, 0.02f, 0.8f, 0.4f}};

        Rect StageIn(const Window& window, const StageFractions& stage) {
            return {stage.x * window.width, stage.y * window.height, stage.w * window.width, stage.h * window.height};
        }

        Camera3D StageCamera() {
            Camera3D camera;
            camera.position = {0.0f, 0.0f, 0.0f};
            camera.target = {0.0f, 0.0f, -1.0f};
            camera.fovYRadians = kStageFovYDegrees * std::numbers::pi_v<float> / 180.0f;
            camera.nearPlane = kStageNearPlane;
            camera.farPlane = kStageFarPlane;
            return camera;
        }

        /// Where a point of the camera's space lands in the output, in pixels (y down), through the engine's projection.
        Vec2 Project(const Vec3& point, const Window& window) {
            const Camera3D camera = StageCamera();
            const Vec3 ndc = (camera.ProjectionMatrix(window.width / window.height) * camera.ViewMatrix()).TransformPoint(point);
            return {(ndc.x * 0.5f + 0.5f) * window.width, (0.5f - ndc.y * 0.5f) * window.height};
        }

        /// A point of the table (model units, the table's own axes) in the camera's space: scaled, tilted by `TablePitch`, placed by `TableFit`.
        Vec3 TablePoint(const StageFit& fit, const Vec3& point) {
            const float pitch = kStagePitchDegrees * std::numbers::pi_v<float> / 180.0f;
            const Vec3 scaled = point * fit.scale;
            return {fit.x + scaled.x, fit.y + scaled.y * std::cos(pitch) - scaled.z * std::sin(pitch), -kStageTableDepth + scaled.y * std::sin(pitch) + scaled.z * std::cos(pitch)};
        }

        float CircleRadiusPixels(const Rect& stage) {
            return kStageFill * std::min(stage.w, stage.h) * 0.5f;
        }

    }  // namespace

    TEST(MahjongHomeStageRulesTest, TheStageIsOnOnlyWithHomeUpAndAGpuOrAForce) {
        for (const bool homeUp : {false, true}) {
            for (const bool gpu : {false, true}) {
                EXPECT_EQ(StageOn(homeUp, gpu, std::nullopt), homeUp && gpu);
                EXPECT_EQ(StageOn(homeUp, gpu, true), homeUp);
                EXPECT_FALSE(StageOn(homeUp, gpu, false));
            }
        }
    }

    TEST(MahjongHomeStageRulesTest, TheTableCircleSitsInTheMiddleOfTheStageAndFillsItsShare) {
        for (const Window& window : kWindows) {
            for (const StageFractions& fractions : kStages) {
                const Rect stage = StageIn(window, fractions);
                const StageFit fit = FitTableToStage(stage, window.width, window.height);
                ASSERT_TRUE(fit.valid);
                const Vec2 centre = Project(TablePoint(fit, {0.0f, 0.0f, 0.0f}), window);
                EXPECT_NEAR(centre.x, stage.x + stage.w * 0.5f, kPixelTolerance) << window.width << "x" << window.height;
                EXPECT_NEAR(centre.y, stage.y + stage.h * 0.5f, kPixelTolerance) << window.width << "x" << window.height;
                const Vec2 edge = Project(TablePoint(fit, {kTableRadius, 0.0f, 0.0f}), window);
                EXPECT_NEAR(edge.x - centre.x, CircleRadiusPixels(stage), kPixelTolerance) << window.width << "x" << window.height;
                EXPECT_NEAR(edge.y, centre.y, kPixelTolerance);
            }
        }
    }

    TEST(MahjongHomeStageRulesTest, TheTiltedTableStaysInsideTheCircleOfTheFit) {
        for (const Window& window : kWindows) {
            for (const StageFractions& fractions : kStages) {
                const Rect stage = StageIn(window, fractions);
                const StageFit fit = FitTableToStage(stage, window.width, window.height);
                const Vec2 centre = Project(TablePoint(fit, {0.0f, 0.0f, 0.0f}), window);
                for (int sample = 0; sample < kCircleSamples; ++sample) {
                    const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(sample) / static_cast<float>(kCircleSamples);
                    const Vec2 point = Project(TablePoint(fit, {kTableRadius * std::cos(angle), 0.0f, kTableRadius * std::sin(angle)}), window);
                    const float reach = std::hypot(point.x - centre.x, point.y - centre.y);
                    EXPECT_LE(reach, CircleRadiusPixels(stage) * kPerspectiveSlack) << window.width << "x" << window.height << " sample " << sample;
                    EXPECT_LT(reach, std::min(stage.w, stage.h) * 0.5f);
                }
            }
        }
    }

    TEST(MahjongHomeStageRulesTest, AnEmptyRectOrOutputGivesNoFit) {
        EXPECT_FALSE(FitTableToStage({0.0f, 0.0f, 0.0f, 100.0f}, 1280.0f, 720.0f).valid);
        EXPECT_FALSE(FitTableToStage({0.0f, 0.0f, 100.0f, 0.0f}, 1280.0f, 720.0f).valid);
        EXPECT_FALSE(FitTableToStage({0.0f, 0.0f, 100.0f, 100.0f}, 0.0f, 720.0f).valid);
        EXPECT_FALSE(FitTableToStage({0.0f, 0.0f, 100.0f, 100.0f}, 1280.0f, 0.0f).valid);
        EXPECT_EQ(BackdropSizeFor(0.0f, 720.0f), Vec2());
        EXPECT_EQ(BackdropSizeFor(1280.0f, 0.0f), Vec2());
    }

    TEST(MahjongHomeStageRulesTest, TheBackdropCoversTheFourCornersOfEveryWindow) {
        for (const Window& window : kWindows) {
            const Vec2 size = BackdropSizeFor(window.width, window.height);
            for (const float cornerX : {0.0f, window.width}) {
                for (const float cornerY : {0.0f, window.height}) {
                    // The ray through a corner meets the plane at the backdrop's depth
                    const Camera3D camera = StageCamera();
                    const Vec2 ndc{cornerX / window.width * 2.0f - 1.0f, 1.0f - cornerY / window.height * 2.0f};
                    const Ray3 ray = camera.MakeRay(ndc, window.width / window.height);
                    const Vec3 hit = ray.origin + ray.direction * kStageBackdropDepth;
                    EXPECT_LE(std::abs(hit.x), size.x * 0.5f) << window.width << "x" << window.height;
                    EXPECT_LE(std::abs(hit.y), size.y * 0.5f) << window.width << "x" << window.height;
                }
            }
        }
    }

    TEST(MahjongHomeStageRulesTest, TheTableRadiusIsTheRadiusOfTheBoundsOfTheModel) {
        const Vector<uint8_t> bytes = BECore::Tests::ReadFileBytes(GameRoot() / "assets" / "models" / "mahjong_table.glb");
        auto imported = ImportGlb(Span<const uint8_t>(bytes.data(), bytes.size()));
        ASSERT_TRUE(imported.has_value()) << imported.error().c_str();
        ASSERT_FALSE(imported->meshes.empty());
        const ModelBounds& bounds = imported->meshes[0].bounds;
        const float farthest = std::max(std::abs(bounds.min.x), std::abs(bounds.max.x));
        const float deepest = std::max(std::abs(bounds.min.z), std::abs(bounds.max.z));
        EXPECT_NEAR(std::hypot(farthest, deepest), kTableRadius, 1e-3f);
    }

    namespace {

        /// What the stage's nodes are called in `config/nodes/MahjongHomeStage.xml`.
        IntrusivePtr<SceneNode> FindNodeBelow(SceneNode& from, PoolString name) {
            for (const auto& child : from.GetChildren()) {
                if (child->GetName() == name) {
                    return child;
                }
                if (IntrusivePtr<SceneNode> found = FindNodeBelow(*child, name)) {
                    return found;
                }
            }
            return {};
        }

        constexpr Window kLandscape{1280.0f, 720.0f};
        constexpr Window kPortrait{720.0f, 1280.0f};
        constexpr Window kWide{1920.0f, 1080.0f};
        /// The two variants of Home that hide `Stage` are in canvas units (at most 640 wide, 480 high in portrait), and the canvas never shrinks below
        /// 0.6 of a unit a pixel: so these small outputs.
        constexpr Window kShortLandscape{360.0f, 240.0f};
        constexpr Window kShortPortrait{240.0f, 280.0f};

    }  // namespace

    /// The scene of the game with its renderer as the tests have it: no GPU device, so the stage is on only when a test forces it.
    class MahjongHomeStageTest : public MahjongTableTestBase {
    protected:
        void TearDown() override {
            SetHomeStageForced(std::nullopt);
            MahjongTableTestBase::TearDown();
        }

        IntrusivePtr<SceneNode> Stage3D(const char* name) const {
            Scene* scene = TableScene();
            return scene != nullptr ? FindNodeBelow(scene->GetRootNode(), PoolString::Intern(name)) : IntrusivePtr<SceneNode>();
        }

        bool Shown(const char* name) const {
            const IntrusivePtr<SceneNode> node = Stage3D(name);
            return node && node->IsVisible();
        }

        TransformComponent& TransformOf(const char* name) const {
            const IntrusivePtr<SceneNode> node = Stage3D(name);
            EXPECT_TRUE(node) << name;
            return Require(node ? node->GetComponent<TransformComponent>().Get() : nullptr);
        }

        bool ElementShown(const char* element) const {
            const UIElement* found = Element("Home", element);
            return found != nullptr && found->style.visible;
        }

        /// The renderer of the tests has no GPU device, so the engine would log an error at each drawn mesh or model: the components that draw are asleep and
        /// the rest of the stage (nodes, camera, fit) runs as in the game.
        void KeepThe3DDrawOut() const {
            for (const char* name : {"HomeBackdrop3D", "TableModel"}) {
                const IntrusivePtr<SceneNode> node = Stage3D(name);
                ASSERT_TRUE(node) << name;
                if (auto mesh = node->GetComponent<MeshRendererComponent>()) {
                    mesh->SetEnabled(false);
                }
                if (auto model = node->GetComponent<ModelRendererComponent>()) {
                    model->SetEnabled(false);
                }
            }
        }

        /// Home up over a started table, the stage forced on, in a window, with the draw and the update that follow the layout.
        void ShowStage(const Window& window) {
            ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
            SetHomeStageForced(true);
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->OpenHome();
            Resize(window);
        }

        /// The window changes: a draw lays Home out for it, the update after reads that layout.
        void Resize(const Window& window) {
            SetOutputSize(*_renderer, window.width, window.height);
            Draw();
            UpdateScene();
        }

        /// What the fit says for the `Stage` Home laid out in the last draw.
        StageFit ExpectedFit(const Window& window) const {
            const auto home = Canvas("Home");
            const UIElement* stage = home ? home->GetRoot().FindByName("Stage"_intern) : nullptr;
            if (stage == nullptr || !stage->active.visible || stage->rect.IsEmpty()) {
                return {};
            }
            const Rect output = home->GetLayout().GetResolved().transform.ToOutput(stage->rect.x, stage->rect.y, stage->rect.w, stage->rect.h);
            return FitTableToStage(output, window.width, window.height);
        }

        /// The engine's two complaints about a 3D pass that cannot run (a renderer without a device, no shown camera). The game's content is not mounted in the tests,
        /// so its other files fail to load there in every test: those lines are not looked at.
        static void ExpectTheEngineSaidNothingOf3D(const BECore::Tests::LogRecorder& log) {
            LogEvent::Flush();
            EXPECT_EQ(log.Count(LogLevel::Error, {"cannot draw in 3D"}), 0u);
            EXPECT_EQ(log.Count(LogLevel::Warning, {"Camera3DComponent"}), 0u);
        }

        void ExpectTableAt(const StageFit& fit) const {
            ASSERT_TRUE(fit.valid);
            const TransformComponent& table = TransformOf("TableFit");
            EXPECT_EQ(table.GetPosition(), Vec3(fit.x, fit.y, -kStageTableDepth));
            EXPECT_EQ(table.GetScale(), Vec3(fit.scale, fit.scale, fit.scale));
            EXPECT_TRUE(Shown("TableFit"));
        }
    };

    TEST_F(MahjongHomeStageTest, OffIsHomeAsItWasAndTheEngineLogsNothing) {
        BECore::Tests::LogRecorder log;
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        for (int round = 0; round < 2; ++round) {
            _game->OpenHome();
            Draw();
            UpdateScene();
            Draw();
            EXPECT_FALSE(Shown("HomeStage3D"));
            EXPECT_TRUE(ElementShown("Backdrop"));
            EXPECT_TRUE(ElementShown("StageMotif"));
            _game->CloseSetup();
            Draw();
            UpdateScene();
            EXPECT_FALSE(Shown("HomeStage3D"));
            EXPECT_TRUE(ElementShown("Backdrop"));
        }
        ExpectTheEngineSaidNothingOf3D(log);
    }

    TEST_F(MahjongHomeStageTest, ForcedOnShowsTheTableWhereTheFitPutsItInEveryWindow) {
        BECore::Tests::LogRecorder log;
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        EXPECT_TRUE(Shown("HomeStage3D"));
        EXPECT_FALSE(ElementShown("Backdrop"));
        EXPECT_FALSE(ElementShown("StageMotif"));
        StageFit before;
        for (const Window& window : {kLandscape, kPortrait, kWide, kLandscape}) {
            Resize(window);
            const StageFit fit = ExpectedFit(window);
            ASSERT_TRUE(fit.valid) << window.width << "x" << window.height;
            ExpectTableAt(fit);
            EXPECT_NE(fit, before) << "the window changed the fit";
            before = fit;
            const Vec2 backdrop = BackdropSizeFor(window.width, window.height);
            EXPECT_EQ(TransformOf("HomeBackdrop3D").GetScale(), Vec3(backdrop.x, 1.0f, backdrop.y));
        }
        ExpectTheEngineSaidNothingOf3D(log);
    }

    TEST_F(MahjongHomeStageTest, TheTableIsHiddenWhereAVariantHidesTheStage) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ASSERT_TRUE(Shown("TableFit"));
        for (const Window& window : {kShortLandscape, kShortPortrait}) {
            Resize(window);
            EXPECT_FALSE(Shown("TableFit")) << window.width << "x" << window.height;
            EXPECT_TRUE(Shown("HomeStage3D")) << "the background alone stays";
        }
        Resize(kLandscape);
        EXPECT_TRUE(Shown("TableFit"));
        ExpectTableAt(ExpectedFit(kLandscape));
    }

    TEST_F(MahjongHomeStageTest, TheStageGoesOffWithHomeAndGivesHomeItsOwnBackgroundBack) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ASSERT_TRUE(Shown("HomeStage3D"));
        _game->OpenSetup();  // the form: Home is not up
        Draw();
        UpdateScene();
        EXPECT_FALSE(Shown("HomeStage3D"));
        EXPECT_TRUE(ElementShown("Backdrop"));
        EXPECT_TRUE(ElementShown("StageMotif"));
        _game->OpenHome();
        Draw();
        UpdateScene();
        EXPECT_TRUE(Shown("HomeStage3D"));
        _game->CloseSetup();  // the table
        Draw();
        UpdateScene();
        EXPECT_FALSE(Shown("HomeStage3D"));
        EXPECT_TRUE(ElementShown("Backdrop"));
    }

    TEST_F(MahjongHomeStageTest, APageOverHomeKeepsTheStageAndALanguageMovesNothing) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        const StageFit fit = ExpectedFit(kLandscape);
        _game->OpenOptions();
        Draw();
        UpdateScene();
        EXPECT_TRUE(Shown("HomeStage3D"));
        ASSERT_TRUE(CoreManager::GetUIStrings().SetLanguage("ru"_intern));
        Draw();
        UpdateScene();
        Draw();
        UpdateScene();
        EXPECT_TRUE(Shown("HomeStage3D"));
        ExpectTableAt(fit);
    }

    TEST_F(MahjongHomeStageTest, TheNodeFileHoldsTheNumbersOfTheRules) {
        const IntrusivePtr<SceneNode> camera = Stage3D("HomeCamera");
        ASSERT_TRUE(camera);
        const Camera3DComponent& eye = Require(camera->GetComponent<Camera3DComponent>().Get());
        EXPECT_EQ(eye._fovYDegrees, kStageFovYDegrees);
        EXPECT_EQ(eye._nearPlane, kStageNearPlane);
        EXPECT_EQ(eye._farPlane, kStageFarPlane);
        EXPECT_EQ(TransformOf("HomeCamera").GetPosition(), Vec3());
        EXPECT_EQ(TransformOf("TableFit").GetPosition().z, -kStageTableDepth);
        EXPECT_EQ(TransformOf("HomeBackdrop3D").GetPosition().z, -kStageBackdropDepth);
        EXPECT_FALSE(Shown("HomeStage3D")) << "off until Home is up on a renderer with a device";
        EXPECT_TRUE(Shown("HomeStage"));
    }

}  // namespace BECore::Mahjong::Tests
