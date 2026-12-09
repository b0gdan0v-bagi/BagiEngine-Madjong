#include <BECore/Model/GltfImport.h>
#include <BECore/Renderer/Render3D/Camera3D.h>
#include <Common/TestFiles.h>
#include <Mahjong/Table/HomeStage.h>
#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <tests/AtlasTestSupport.h>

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

}  // namespace BECore::Mahjong::Tests
