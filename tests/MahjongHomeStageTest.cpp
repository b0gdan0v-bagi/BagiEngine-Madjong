#include <BECore/Logger/LogEvent.h>
#include <BECore/Model/GltfImport.h>
#include <BECore/Renderer/Render3D/Camera3D.h>
#include <BECore/Scene/Components/ParticleEmitterComponent.h>
#include <BECore/Scene/Components/TransformComponent.h>
#include <BECore/Scene/Spatial/Camera3DComponent.h>
#include <BECore/Scene/Spatial/DirectionalLightComponent.h>
#include <BECore/Scene/Spatial/MeshRendererComponent.h>
#include <BECore/Scene/Spatial/ModelRendererComponent.h>
#include <BECore/Time/FrameDemand.h>
#include <BECore/Time/Time.h>
#include <BECore/UI/UIThemes.h>
#include <Common/LogRecorder.h>
#include <Common/TempPath.h>
#include <Common/TestFiles.h>
#include <Mahjong/Components/HomeStageState.h>
#include <Mahjong/Components/MahjongHomeStageComponent.h>
#include <Mahjong/Components/MahjongHomeTurnComponent.h>
#include <Mahjong/Table/HomeStage.h>
#include <Mahjong/Table/TablePalette.h>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <tests/AtlasTestSupport.h>
#include <tests/ComputerTestSupport.h>
#include <tests/MahjongControlTestSupport.h>
#include <tests/MahjongHomeStageTestSupport.h>
#include <tests/MahjongTableTestSupport.h>
#include <tests/MahjongTouchTestSupport.h>
#include <tests/StringsTestSupport.h>
#include <tests/UiStyleTestSupport.h>

/**
 * The 3D table behind the menu of Home: the pure rules of `Table/HomeStage.h` (here, against the engine's own camera) and the scene
 * that carries them out (below).
 */
namespace BECore::Mahjong::Tests {

    namespace {

        constexpr float kPixelTolerance = 0.5f;
        /// The fit is exact at the table's centre depth; the tilt brings the front of the rim nearer, so it is a few percent larger there (most at the lowest pitch a drag allows), and the share
        /// `kStageFill` leaves room for that: the rim stays inside the smaller side of the stage.
        constexpr float kPerspectiveSlack = 1.08f;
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

        /// A point of the table (model units, the table's own axes) in the camera's space: turned by `TableTurn`, tilted by `TablePitch`, scaled and
        /// placed by `TableFit`, as the node file's chain does.
        Vec3 TablePoint(const StageFit& fit, const Vec3& point, const TurnState& turn = {}) {
            const TurnRotations rotations = RotationsOf(turn);
            const Vec3 scaled = rotations.pitch.Rotate(rotations.turn.Rotate(point)) * fit.scale;
            return {fit.x + scaled.x, fit.y + scaled.y, -kStageTableDepth + scaled.z};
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

    TEST(MahjongHomeStageRulesTest, TheTiltedTableStaysInsideTheCircleOfTheFitAtEveryPitchAndYaw) {
        for (const Window& window : kWindows) {
            for (const StageFractions& fractions : kStages) {
                const Rect stage = StageIn(window, fractions);
                const StageFit fit = FitTableToStage(stage, window.width, window.height);
                const Vec2 centre = Project(TablePoint(fit, {0.0f, 0.0f, 0.0f}), window);
                for (const float pitch : {kStagePitchMinDegrees, kStagePitchDegrees, kStagePitchMaxDegrees}) {
                    for (const float yaw : {0.0f, 90.0f, 200.0f}) {
                        TurnState turn;
                        turn.pitchDegrees = pitch;
                        turn.yawDegrees = yaw;
                        for (int sample = 0; sample < kCircleSamples; ++sample) {
                            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(sample) / static_cast<float>(kCircleSamples);
                            const Vec2 point = Project(TablePoint(fit, {kTableRadius * std::cos(angle), 0.0f, kTableRadius * std::sin(angle)}, turn), window);
                            const float reach = std::hypot(point.x - centre.x, point.y - centre.y);
                            EXPECT_LE(reach, CircleRadiusPixels(stage) * kPerspectiveSlack) << window.width << "x" << window.height << " pitch " << pitch << " sample " << sample;
                            EXPECT_LT(reach, std::min(stage.w, stage.h) * 0.5f);
                        }
                    }
                }
            }
        }
    }

    TEST(MahjongHomeStageRulesTest, TheEntranceStartsSmallAndSwungEndsExactlyAtRestAndMovesMonotonically) {
        EXPECT_EQ(EntranceAt(0.0f), (Entrance{kEntranceScaleFrom, kEntranceYawDegrees}));
        EXPECT_EQ(EntranceAt(-1.0f), EntranceAt(0.0f));
        EXPECT_EQ(EntranceAt(std::numeric_limits<float>::quiet_NaN()), EntranceAt(0.0f));
        for (const float seconds : {kEntranceSeconds, kEntranceSeconds + 0.001f, 5.0f, 1000.0f}) {
            EXPECT_EQ(EntranceAt(seconds), (Entrance{1.0f, 0.0f})) << seconds;
            EXPECT_FALSE(EntranceActive(seconds)) << seconds;
        }
        Entrance before = EntranceAt(0.0f);
        constexpr int kSteps = 200;
        for (int step = 1; step <= kSteps; ++step) {
            const float seconds = kEntranceSeconds * static_cast<float>(step) / static_cast<float>(kSteps);
            const Entrance now = EntranceAt(seconds);
            EXPECT_GE(now.scale, before.scale) << seconds;
            EXPECT_LE(now.yawDegrees, before.yawDegrees) << seconds;
            EXPECT_LE(now.scale, 1.0f) << "the entrance only shrinks the table: its circle stays inside the fit";
            EXPECT_GE(now.yawDegrees, 0.0f) << seconds;
            before = now;
        }
        EXPECT_TRUE(EntranceActive(0.0f));
        EXPECT_TRUE(EntranceActive(kEntranceSeconds * 0.5f));
        EXPECT_GT(EntranceAt(kEntranceSeconds * 0.1f).scale, kEntranceScaleFrom) << "an ease out: the first moments already move";
    }

    TEST(MahjongHomeStageRulesTest, TheTableStaysInsideTheStageAtEveryMomentOfTheEntrance) {
        for (const Window& window : kWindows) {
            for (const StageFractions& fractions : kStages) {
                const Rect stage = StageIn(window, fractions);
                const StageFit fit = FitTableToStage(stage, window.width, window.height);
                const Vec2 centre = Project(TablePoint(fit, {0.0f, 0.0f, 0.0f}), window);
                for (int step = 0; step <= 20; ++step) {
                    const Entrance entrance = EntranceAt(kEntranceSeconds * static_cast<float>(step) / 20.0f);
                    StageFit shown = fit;
                    shown.scale *= entrance.scale;
                    for (const float pitch : {kStagePitchMinDegrees, kStagePitchDegrees, kStagePitchMaxDegrees}) {
                        TurnState turn;
                        turn.pitchDegrees = pitch;
                        turn.yawDegrees = entrance.yawDegrees;
                        for (int sample = 0; sample < kCircleSamples; ++sample) {
                            const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(sample) / static_cast<float>(kCircleSamples);
                            const Vec2 point = Project(TablePoint(shown, {kTableRadius * std::cos(angle), 0.0f, kTableRadius * std::sin(angle)}, turn), window);
                            const float reach = std::hypot(point.x - centre.x, point.y - centre.y);
                            EXPECT_LE(reach, CircleRadiusPixels(stage) * kPerspectiveSlack) << window.width << "x" << window.height << " step " << step << " pitch " << pitch;
                        }
                    }
                }
            }
        }
    }

    TEST(MahjongHomeStageRulesTest, TheShadowBoxHoldsTheTableAtItsPlaceInEveryWindowAndStage) {
        for (const Window& window : kWindows) {
            for (const StageFractions& fractions : kStages) {
                const StageFit fit = FitTableToStage(StageIn(window, fractions), window.width, window.height);
                ASSERT_TRUE(fit.valid);
                const StageShadow shadow = ShadowFor(fit);
                EXPECT_EQ(shadow.center, Vec3(fit.x, fit.y, -kStageTableDepth));
                EXPECT_GE(shadow.radius, kTableRadius * fit.scale) << window.width << "x" << window.height;
                EXPECT_GT(shadow.bias, 0.0f);
                EXPECT_FLOAT_EQ(shadow.bias, shadow.radius / static_cast<float>(kStageShadowResolution) * kStageShadowBiasTexels);
            }
        }
        const StageFit small = FitTableToStage({0.0f, 0.0f, 100.0f, 100.0f}, 1280.0f, 720.0f);
        const StageFit large = FitTableToStage({0.0f, 0.0f, 600.0f, 600.0f}, 1280.0f, 720.0f);
        EXPECT_LT(ShadowFor(small).radius, ShadowFor(large).radius);
        EXPECT_LT(ShadowFor(small).bias, ShadowFor(large).bias) << "the bias follows the box";
    }

    TEST(MahjongHomeStageRulesTest, AnInvalidFitGivesTheSmallestHarmlessShadowBox) {
        const StageShadow shadow = ShadowFor(StageFit{});
        EXPECT_EQ(shadow.radius, kStageShadowHiddenRadius);
        EXPECT_GT(shadow.radius, 0.0f);
        EXPECT_GT(shadow.bias, 0.0f);
        EXPECT_EQ(shadow.center, Vec3(0.0f, 0.0f, -kStageTableDepth));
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

        constexpr float kOutputHeight = 720.0f;
        constexpr float kFrameSeconds = 1.0f / 32.0f;

        /// Steps the turn for @p seconds in frames of `kFrameSeconds`.
        TurnState StepFor(TurnState state, float seconds, bool dragging, bool autoTurnAllowed) {
            for (float left = seconds; left > 0.0f; left -= kFrameSeconds) {
                state = StepTurn(state, kFrameSeconds, dragging, autoTurnAllowed);
            }
            return state;
        }

        /// A drag of @p frames frames in which the finger moves @p dxPerFrame pixels each.
        TurnState Drag(TurnState state, int frames, float dxPerFrame, float dyPerFrame = 0.0f) {
            for (int frame = 0; frame < frames; ++frame) {
                state = StepTurn(DragTurn(state, dxPerFrame, dyPerFrame, kOutputHeight), kFrameSeconds, true, true);
            }
            return state;
        }

    }  // namespace

    TEST(MahjongHomeStageRulesTest, ADragTurnsTheYawByItsPixelsOfTheOutputHeightAndClampsTheTilt) {
        const TurnState turned = DragTurn({}, kOutputHeight * 0.25f, 0.0f, kOutputHeight);
        EXPECT_NEAR(turned.yawDegrees, kDragYawDegreesPerOutputHeight * 0.25f, 1e-3f);
        EXPECT_EQ(turned.pitchDegrees, kStagePitchDegrees);
        // The same drag on another output height is the same share of it
        EXPECT_NEAR(DragTurn({}, 540.0f * 0.25f, 0.0f, 540.0f).yawDegrees, turned.yawDegrees, 1e-3f);

        const TurnState up = DragTurn({}, 0.0f, -kOutputHeight * 10.0f, kOutputHeight);
        EXPECT_EQ(up.pitchDegrees, kStagePitchMinDegrees);
        const TurnState down = DragTurn({}, 0.0f, kOutputHeight * 10.0f, kOutputHeight);
        EXPECT_EQ(down.pitchDegrees, kStagePitchMaxDegrees);
        EXPECT_EQ(DragTurn({}, 10.0f, 10.0f, 0.0f), TurnState());
        EXPECT_EQ(DragTurn({}, std::numeric_limits<float>::quiet_NaN(), 10.0f, kOutputHeight), TurnState());
    }

    TEST(MahjongHomeStageRulesTest, TheYawStaysWithinOneTurnWhateverTheDrag) {
        TurnState state;
        for (const float dx : {-3000.0f, 5000.0f, -17.0f, 720.0f, 0.0f}) {
            state = DragTurn(state, dx, 0.0f, kOutputHeight);
            EXPECT_GE(state.yawDegrees, 0.0f);
            EXPECT_LT(state.yawDegrees, 360.0f);
        }
        state = StepFor(state, 600.0f, false, true);
        EXPECT_GE(state.yawDegrees, 0.0f);
        EXPECT_LT(state.yawDegrees, 360.0f);
    }

    TEST(MahjongHomeStageRulesTest, AHugeStepMovesByTheClampOnly) {
        TurnState rested;
        rested.secondsSinceTouch = kAutoTurnPauseSeconds;
        const TurnState step = StepTurn(rested, 1000.0f, false, true);
        EXPECT_NEAR(step.yawDegrees, kAutoTurnDegreesPerSecond * kMaxTurnStepSeconds, 1e-4f);
        TurnState flung;
        flung.flingDegreesPerSecond = 300.0f;
        EXPECT_NEAR(StepTurn(flung, 1000.0f, false, false).yawDegrees, 300.0f * kMaxTurnStepSeconds, 1e-3f);
        EXPECT_EQ(StepTurn(rested, 0.0f, false, true), rested);
        EXPECT_EQ(StepTurn(rested, -1.0f, false, true), rested);
        EXPECT_EQ(StepTurn(rested, std::numeric_limits<float>::quiet_NaN(), false, true), rested);
    }

    TEST(MahjongHomeStageRulesTest, AHeldAutoTurnAdvancesNoYaw) {
        TurnState state;
        state.secondsSinceTouch = kAutoTurnPauseSeconds;
        EXPECT_EQ(StepFor(state, 20.0f, false, false).yawDegrees, 0.0f);
        EXPECT_GT(StepFor(state, 20.0f, false, true).yawDegrees, 0.0f);
    }

    TEST(MahjongHomeStageRulesTest, TheAutoTurnWaitsItsPauseAfterATouchAndThenTurnsAtItsRate) {
        const TurnState touched = DragTurn({}, 0.0f, 0.0f, kOutputHeight);
        const TurnState inPause = StepFor(touched, kAutoTurnPauseSeconds - 0.25f, false, true);
        EXPECT_EQ(inPause.yawDegrees, 0.0f);
        const TurnState turning = StepFor(inPause, 8.0f, false, true);
        EXPECT_NEAR(turning.yawDegrees, kAutoTurnDegreesPerSecond * (8.0f - (0.25f)), kAutoTurnDegreesPerSecond * 2.0f * kFrameSeconds);
        // A touch again, held without moving, stops it
        const TurnState held = StepFor(turning, 5.0f, true, true);
        EXPECT_NEAR(held.yawDegrees, turning.yawDegrees, 1e-3f);
        EXPECT_EQ(held.secondsSinceTouch, 0.0f);
    }

    TEST(MahjongHomeStageRulesTest, ADragThatLetsGoFlingsAndTheFlingDecaysToNothing) {
        const TurnState dragging = Drag({}, 12, 20.0f);
        const float released = dragging.yawDegrees;
        EXPECT_GT(dragging.flingDegreesPerSecond, 0.0f);
        EXPECT_LE(dragging.flingDegreesPerSecond, kFlingMaxDegreesPerSecond);
        EXPECT_EQ(TurnActivityOf(dragging, false, true), TurnActivity::Easing);
        const TurnState later = StepFor(dragging, 0.5f, false, false);
        EXPECT_GT(later.yawDegrees, released) << "it goes on after the finger left";
        const TurnState ended = StepFor(later, 10.0f, false, false);
        EXPECT_EQ(ended.flingDegreesPerSecond, 0.0f);
        EXPECT_EQ(StepFor(ended, 1.0f, false, false).yawDegrees, ended.yawDegrees) << "no tail";
        // A finger that stopped before it let go leaves no fling
        const TurnState stopped = StepFor(dragging, 1.0f, true, true);
        EXPECT_LT(std::abs(stopped.flingDegreesPerSecond), kFlingStopDegreesPerSecond);
    }

    TEST(MahjongHomeStageRulesTest, TheTiltEasesBackToRestExactlyAndTheActivityNamesWhatIsLeft) {
        const TurnState tilted = Drag({}, 4, 0.0f, 120.0f);
        ASSERT_NE(tilted.pitchDegrees, kStagePitchDegrees);
        EXPECT_EQ(TurnActivityOf(tilted, true, true), TurnActivity::Easing);
        EXPECT_EQ(TurnActivityOf(tilted, false, false), TurnActivity::Easing) << "an ease is no decorative loop: it runs when the loop is held too";
        TurnState state = tilted;
        float last = std::abs(state.pitchDegrees - kStagePitchDegrees);
        int frames = 0;
        while (TurnActivityOf(state, false, false) != TurnActivity::None) {
            state = StepTurn(state, kFrameSeconds, false, false);
            const float now = std::abs(state.pitchDegrees - kStagePitchDegrees);
            EXPECT_LE(now, last) << "it only comes closer";
            last = now;
            ASSERT_LT(++frames, 32 * 30) << "the ease and the fling end";
        }
        EXPECT_EQ(state.pitchDegrees, kStagePitchDegrees);
        EXPECT_EQ(state.flingDegreesPerSecond, 0.0f);
        EXPECT_EQ(TurnActivityOf(state, false, true), TurnActivity::AutoTurn);
        EXPECT_EQ(TurnActivityOf(state, true, true), TurnActivity::Easing);
    }

    TEST(MahjongHomeStageRulesTest, TheRotationsAreThePitchAboutXAndTheTurnAboutY) {
        TurnState state;
        state.yawDegrees = 90.0f;
        state.pitchDegrees = 40.0f;
        const TurnRotations rotations = RotationsOf(state);
        const Vec3 x = rotations.pitch.Rotate({1.0f, 0.0f, 0.0f});
        EXPECT_NEAR(x.x, 1.0f, 1e-5f);
        EXPECT_NEAR(x.y, 0.0f, 1e-5f);
        const Vec3 y = rotations.turn.Rotate({0.0f, 1.0f, 0.0f});
        EXPECT_NEAR(y.y, 1.0f, 1e-5f);
        const Vec3 near = rotations.turn.Rotate({0.0f, 0.0f, 1.0f});
        EXPECT_NEAR(near.x, 1.0f, 1e-5f) << "a positive yaw turns the near edge to the right";
        EXPECT_EQ(RotationsOf({}).pitch.w, Quat::FromAxisAngle({1.0f, 0.0f, 0.0f}, kStagePitchDegrees * std::numbers::pi_v<float> / 180.0f).w);
    }

    namespace {

        constexpr Window kLandscape{1280.0f, 720.0f};
        constexpr Window kPortrait{720.0f, 1280.0f};
        constexpr Window kWide{1920.0f, 1080.0f};
        /// The two variants of Home that hide `Stage` are in canvas units (at most 640 wide, 480 high in portrait), and the canvas never shrinks below
        /// 0.6 of a unit a pixel: so these small outputs.
        constexpr Window kShortLandscape{360.0f, 240.0f};
        constexpr Window kShortPortrait{240.0f, 280.0f};

        /// The play group of Home in `tools/web_smoke.py` at 1280x720 (its `PLATE_REGION`: x, y, width and height in pixels). The shots of the browser smoke are
        /// clipped to it and compared, so a table that turns by itself must never reach it.
        constexpr Rect kSmokePlayRegion{224.0f, 608.0f, 832.0f, 96.0f};

        /// Every window the table is held to (the matrix, the phones, the narrow ones) and the two short ones where Home hides `Stage`.
        void ForEachStageWindow(FunctionRef<void(const MatrixWindow&)> fn) {
            ForEachTableWindow(fn);
            for (const Window& window : {kShortLandscape, kShortPortrait}) {
                fn(MakePhoneWindow(window.width, window.height, 1.0f));
            }
        }

        /// What `ShowStage` leaves of the entrance: run out, or at its start.
        enum class EntranceAfter : uint8_t { Ran, AtItsStart };

    }  // namespace

    /// The scene of the game with its renderer as the tests have it: no GPU device, so the stage is on only when a test forces it.
    class MahjongHomeStageTest : public MahjongTableTestBase {
    protected:
        void TearDown() override {
            SetHomeStageForced(std::nullopt);
            CoreManager::GetFrameDemand().Reset();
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
            Scene* scene = TableScene();
            ASSERT_NE(scene, nullptr);
            KeepTheStage3DAsleep(*scene);
        }

        /// The drag target of the scene (`MahjongHomeTurnComponent`, node `HomeTurn`).
        MahjongHomeTurnComponent& TurnTarget() const {
            const IntrusivePtr<SceneNode> node = Stage3D("HomeTurn");
            EXPECT_TRUE(node);
            return Require(node ? node->GetComponent<MahjongHomeTurnComponent>().Get() : nullptr);
        }

        /// Whether the last press was taken by the drag target.
        bool TurnTargetTookThePress() const {
            return CoreManager::GetUIInput().LastPressTaker() == static_cast<const IUIInputHandler*>(&TurnTarget());
        }

        /// The middle of Home's `Stage` in output pixels, as the last draw laid it out.
        Pair<float, float> StageCentre() const {
            const UIElement* stage = Element("Home", "Stage");
            EXPECT_NE(stage, nullptr);
            return stage != nullptr ? OutputCenterOf(Require(Canvas("Home")), *stage) : Pair<float, float>{};
        }

        /// A pointer through the engine's input path: a press, a motion with the button held (by `dx`, `dy` output pixels) and a release. `which` is
        /// the mouse (0) or the touch's own (`SDL_TOUCH_MOUSEID`).
        bool Press(float x, float y, SDL_MouseID which = 0) {
            _pointerX = x;
            _pointerY = y;
            return CoreManager::GetUIInput().DispatchMouseButtonDown(MouseButton(x, y, true, which));
        }

        void MoveBy(float dx, float dy, SDL_MouseID which = 0) {
            SDL_MouseMotionEvent motion{};
            motion.type = SDL_EVENT_MOUSE_MOTION;
            motion.which = which;
            motion.state = SDL_BUTTON_LMASK;
            motion.x = _pointerX + dx;
            motion.y = _pointerY + dy;
            motion.xrel = dx;
            motion.yrel = dy;
            _pointerX = motion.x;
            _pointerY = motion.y;
            CoreManager::GetUIInput().DispatchMouseMotion(motion);
        }

        void Release(SDL_MouseID which = 0) {
            CoreManager::GetUIInput().DispatchMouseButtonUp(MouseButton(_pointerX, _pointerY, false, which));
        }

        /// A drag over the stage turns the table and tilts it within the limits, whether it is a mouse or a finger.
        void ExpectADragOverTheStageTurnsAndTilts(SDL_MouseID which) {
            ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
            SettleTransitions();
            const auto [x, y] = StageCentre();
            ASSERT_TRUE(Press(x, y, which));
            EXPECT_TRUE(TurnTargetTookThePress());
            for (int i = 0; i < 5; ++i) {
                MoveBy(12.0f, 6.0f, which);
            }
            ElapseFrames(1);
            EXPECT_GT(YawNow(), 10.0f);
            EXPECT_GT(PitchNow(), kStagePitchDegrees);
            EXPECT_LE(PitchNow(), kStagePitchMaxDegrees);
            MoveBy(0.0f, 100000.0f, which);
            ElapseFrames(1);
            EXPECT_NEAR(PitchNow(), kStagePitchMaxDegrees, 1e-2f);
            MoveBy(0.0f, -200000.0f, which);
            ElapseFrames(1);
            EXPECT_NEAR(PitchNow(), kStagePitchMinDegrees, 1e-2f);
            Release(which);
            ElapseFrames(32 * 30);
            EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f) << "the tilt came back";
        }

        float _pointerX = 0.0f;
        float _pointerY = 0.0f;

        /// The canvases of the scene's top nodes with a layer from `first` to `last`, in the order of the scene.
        Vector<IntrusivePtr<UICanvasComponent>> CanvasesOfLayers(int32_t first, int32_t last) const {
            Vector<IntrusivePtr<UICanvasComponent>> found;
            Scene* scene = TableScene();
            if (scene == nullptr) {
                return found;
            }
            for (const auto& child : scene->GetRootNode().GetChildren()) {
                if (child->GetLayer() >= first && child->GetLayer() <= last) {
                    if (IntrusivePtr<UICanvasComponent> canvas = child->GetComponent<UICanvasComponent>()) {
                        found.push_back(canvas);
                    }
                }
            }
            return found;
        }

        /// A frame as the game runs it: the update that follows the last draw, then the draw it governs.
        void Frame() {
            UpdateScene();
            Draw();
        }

        /// The yaw of `TableTurn` and the pitch of `TablePitch` in degrees, as the nodes hold them.
        float YawNow() const {
            return YawDegreesOf(TransformOf("TableTurn").GetRotation());
        }

        /// The scale of `TablePitch`: the entrance's.
        float ScaleNow() const {
            return TransformOf("TablePitch").GetScale().x;
        }

        float PitchNow() const {
            return PitchDegreesOf(TransformOf("TablePitch").GetRotation());
        }

        /// The loop on demand with a fake clock, one frame at a time: whether it runs another one after this (`Frame`, the full rate) or only a paced one
        /// (`Paced`, the decorative loop) or sleeps. `idle` runs the frames of the loop before the first measured one.
        void UseDemandedFrames() {
            FrameDemand& demand = CoreManager::GetFrameDemand();
            demand.Reset();
            demand.Configure({.mode = FramePacingMode::OnDemand});
            for (int i = 0; i < FrameDemand::kSettleFrames + 1; ++i) {
                OneDemandedFrame(kStepSeconds);
            }
        }

        FramePlanKind OneDemandedFrame(float seconds) {
            FrameDemand& demand = CoreManager::GetFrameDemand();
            static_cast<void>(demand.Plan(_loopNow, {}));
            demand.BeginFrame(_loopNow);
            Elapse(seconds);
            demand.EndFrame();
            return demand.Plan(_loopNow, {}).kind;
        }

        void ElapseFrames(int frames) {
            for (int i = 0; i < frames; ++i) {
                Elapse(kStepSeconds);
            }
        }

        static constexpr float kStepSeconds = 1.0f / 32.0f;
        FrameDemand::Clock::time_point _loopNow{};

        /// Home up over a started table, the stage forced on, in a window, with the draw and the update that follow the layout. The entrance has run
        /// its time when this returns, unless @p entrance says to leave it at its start.
        void ShowStage(const Window& window, EntranceAfter entrance = EntranceAfter::Ran) {
            ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
            SetHomeStageForced(true);
            ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
            _game->OpenHome();
            Resize(window);
            if (entrance == EntranceAfter::Ran) {
                RunPastTheEntrance();
            }
        }

        /// Frames that cover `kEntranceSeconds`: the table stands at its rest pose after them.
        void RunPastTheEntrance() {
            ElapseFrames(static_cast<int>(kEntranceSeconds / kStepSeconds) + 1);
        }

        /// The window changes: a draw lays Home out for it, the update after reads that layout.
        void Resize(const Window& window) {
            SetOutputSize(*_renderer, window.width, window.height);
            Draw();
            UpdateScene();
        }

        /// What the fit says for the `Stage` Home laid out in the last draw.
        StageFit ExpectedFit(const Window& window) const {
            return ExpectedFit(window.width, window.height);
        }

        StageFit ExpectedFit(float outputWidth, float outputHeight) const {
            const auto home = Canvas("Home");
            const UIElement* stage = home ? home->GetRoot().FindByName("Stage"_intern) : nullptr;
            if (stage == nullptr || !stage->active.visible || stage->rect.IsEmpty()) {
                return {};
            }
            const Rect output = home->GetLayout().GetResolved().transform.ToOutput(stage->rect.x, stage->rect.y, stage->rect.w, stage->rect.h);
            return FitTableToStage(output, outputWidth, outputHeight);
        }

        /// The engine's two complaints about a 3D pass that cannot run (a renderer without a device, no shown camera). The game's content is not mounted in the tests,
        /// so its other files fail to load there in every test: those lines are not looked at.
        static void ExpectTheEngineSaidNothingOf3D(const BECore::Tests::LogRecorder& log) {
            LogEvent::Flush();
            EXPECT_EQ(log.Count(LogLevel::Error, {"cannot draw in 3D"}), 0u);
            EXPECT_EQ(log.Count(LogLevel::Warning, {"Camera3DComponent"}), 0u);
        }

        /// The light node and its component, as the node file declares them.
        DirectionalLightComponent& SunLight() const {
            const IntrusivePtr<SceneNode> node = Stage3D("HomeSun");
            EXPECT_TRUE(node);
            return Require(node ? node->GetComponent<DirectionalLightComponent>().Get() : nullptr);
        }

        /// The sun stands at the table's place and its shadow box is `ShadowFor`'s for the fit the stage was laid out with: the box that holds the table.
        void ExpectTheShadowFollowsThe(const StageFit& fit) const {
            const StageShadow shadow = ShadowFor(fit);
            EXPECT_EQ(TransformOf("HomeSun").GetPosition(), shadow.center);
            EXPECT_EQ(SunLight()._shadowRadius, shadow.radius);
            EXPECT_EQ(SunLight()._shadowBias, shadow.bias);
            if (fit.valid) {
                EXPECT_GE(SunLight()._shadowRadius, kTableRadius * TransformOf("TableFit").GetScale().x) << "the shadow box holds the table";
            }
        }

        /// The tint of the backdrop's mesh, as the node holds it.
        Color BackdropTint() const {
            const IntrusivePtr<SceneNode> node = Stage3D("HomeBackdrop3D");
            EXPECT_TRUE(node);
            return Require(node ? node->GetComponent<MeshRendererComponent>().Get() : nullptr)._material.tint;
        }

        /// The backdrop token of the current theme.
        static Color ThemedBackdrop() {
            return MakeTablePalette(CoreManager::GetUIThemes()).stageBackdrop;
        }

        /// The window changes and Home goes off and on again, so the entrance begins in it.
        void RestartTheEntranceIn(const MatrixWindow& window) {
            SetWindow(*_renderer, window);
            CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
            _game->OpenSetup();  // the form: Home is not up
            Draw();
            UpdateScene();
            _game->OpenHome();
            Draw();
            UpdateScene();
        }

        /// A quarter of a second on the clock with a draw after each eighth: Home's own show (`kMotionShowSeconds`) is over, the entrance (`kEntranceSeconds`) is not.
        void LetHomeShow() {
            for (int step = 0; step < 2; ++step) {
                Elapse(0.125f);
                Draw();
            }
        }

        /// The table's rim as the nodes hold it now stays within the circle `kStageFill` gives it in Home's `Stage` (with the perspective's slack), from the middle of it.
        void ExpectTheTableInsideTheStage(const MatrixWindow& window) {
            const auto home = Canvas("Home");
            const UIElement* stage = Element("Home", "Stage");
            ASSERT_TRUE(home && stage != nullptr);
            const Rect rect = home->GetLayout().GetResolved().transform.ToOutput(stage->rect.x, stage->rect.y, stage->rect.w, stage->rect.h);
            const Window output{window.outputWidth, window.outputHeight};
            const TransformComponent& place = TransformOf("TableFit");
            StageFit fit;
            fit.valid = true;
            fit.x = place.GetPosition().x;
            fit.y = place.GetPosition().y;
            fit.scale = place.GetScale().x;
            const Vec2 centre = Project(TablePoint(fit, {0.0f, 0.0f, 0.0f}), output);
            fit.scale *= ScaleNow();
            TurnState turn;
            turn.pitchDegrees = PitchNow();
            turn.yawDegrees = YawNow();
            for (int sample = 0; sample < kCircleSamples; ++sample) {
                const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(sample) / static_cast<float>(kCircleSamples);
                const Vec2 point = Project(TablePoint(fit, {kTableRadius * std::cos(angle), 0.0f, kTableRadius * std::sin(angle)}, turn), output);
                EXPECT_LE(std::hypot(point.x - centre.x, point.y - centre.y), CircleRadiusPixels(rect) * kPerspectiveSlack) << "sample " << sample << " scale " << ScaleNow();
            }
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
            EXPECT_FALSE(ElementShown("Shield"));
            EXPECT_FALSE(TileCalls().empty()) << "the 2D table draws under Home";
            for (const auto& canvas : CanvasesOfLayers(0, 100)) {
                EXPECT_EQ(canvas->_opacity, 1.0f);
            }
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

    TEST_F(MahjongHomeStageTest, OnPaintsTheTableAndTheCanvasesUnderHomeAwayAndLeavingGivesThemBack) {
        ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        ASSERT_FALSE(TileCalls().empty());
        const Vector<IntrusivePtr<UICanvasComponent>> below = CanvasesOfLayers(1, 28);
        const Vector<IntrusivePtr<UICanvasComponent>> over = CanvasesOfLayers(30, 100);
        ASSERT_GE(below.size(), 8u) << "the HUD, the plates, the buttons, the score table, the standings";
        ASSERT_GE(over.size(), 5u) << "Setup, Options, Stats, Online, Rules, the consent, the tutorial";
        Vector<float> own;
        for (const auto& canvas : below) {
            own.push_back(canvas->_opacity);
        }

        SetHomeStageForced(true);
        _game->OpenHome();
        Draw();
        Frame();
        EXPECT_FALSE(ElementShown("Backdrop"));
        EXPECT_FALSE(ElementShown("StageMotif"));
        EXPECT_TRUE(ElementShown("Shield"));
        EXPECT_TRUE(TileCalls().empty()) << "no tile of the 2D table over the 3D one";
        EXPECT_TRUE(_table->GetLayout().slots.empty());
        for (const auto& canvas : below) {
            EXPECT_EQ(canvas->_opacity, 0.0f);
        }
        for (const auto& canvas : over) {
            EXPECT_EQ(canvas->_opacity, 1.0f) << "a page over Home is never touched";
        }

        _game->OpenOptions();
        Frame();
        Frame();
        EXPECT_TRUE(Shown("HomeStage3D"));
        EXPECT_EQ(Require(Canvas("Options"))._opacity, 1.0f);
        EXPECT_EQ(Require(Canvas("HudMenu"))._opacity, 0.0f);
        EXPECT_TRUE(TileCalls().empty());

        _game->OpenSetup();  // the form
        Frame();
        Frame();
        EXPECT_FALSE(Shown("HomeStage3D"));
        EXPECT_TRUE(ElementShown("Backdrop"));
        EXPECT_FALSE(ElementShown("Shield"));
        for (size_t i = 0; i < below.size(); ++i) {
            EXPECT_EQ(below[i]->_opacity, own[i]) << "canvas " << i;
        }
        EXPECT_FALSE(TileCalls().empty()) << "the table draws again";

        _game->OpenHome();
        Frame();
        Frame();
        EXPECT_TRUE(Shown("HomeStage3D"));
        EXPECT_TRUE(TileCalls().empty());
        _game->CloseSetup();
        Frame();
        Frame();
        EXPECT_FALSE(Shown("HomeStage3D"));
        for (size_t i = 0; i < below.size(); ++i) {
            EXPECT_EQ(below[i]->_opacity, own[i]) << "canvas " << i;
        }
        EXPECT_FALSE(TileCalls().empty());
    }

    TEST_F(MahjongHomeStageTest, TheShieldCoversTheWholeWindowInEveryWindowAndLanguage) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        SettleTransitions();
        const auto home = Canvas("Home");
        ASSERT_TRUE(home);
        ASSERT_GE(home->_elements.size(), 2u);
        EXPECT_EQ(home->_elements[0]->name, "Backdrop"_intern);
        EXPECT_EQ(home->_elements[1]->name, "Shield"_intern) << "right over the backdrop, under the menu";
        ForEachLanguage(CoreManager::GetUIStrings(), [&](PoolString language) {
            ForEachTableWindow([&](const MatrixWindow& window) {
                SCOPED_TRACE(Format("{} {}", language.ToStringView().data(), window.label.c_str()).c_str());
                SetWindow(*_renderer, window);
                CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
                Frame();
                const UIElement* shield = Element("Home", "Shield");
                ASSERT_NE(shield, nullptr);
                EXPECT_TRUE(shield->style.visible);
                EXPECT_TRUE(shield->blocksInput);
                const Rect covered = home->GetLayout().GetResolved().transform.ToOutput(shield->rect.x, shield->rect.y, shield->rect.w, shield->rect.h);
                EXPECT_LE(covered.x, 0.5f);
                EXPECT_LE(covered.y, 0.5f);
                EXPECT_GE(covered.x + covered.w, window.outputWidth - 0.5f) << "the bars of the window too";
                EXPECT_GE(covered.y + covered.h, window.outputHeight - 0.5f);
            });
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
    }

    TEST_F(MahjongHomeStageTest, APressAndAMotionWhereTheTableWasAreTakenByHomeAndMoveNothing) {
        ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        const uint64_t version = _game->GetSession().Version();
        const uint64_t starts = _game->GetLocalSession().StartCount();
        size_t points = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            SetWindow(*_renderer, window);
            CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
            // The places of what the 2D table has under Home, as the table lays them out while the stage is off
            SetHomeStageForced(false);
            Frame();
            Draw();
            const ViewTransform fit = TableFit(window);
            const auto centreOf = [&](const Rect& view) {
                const Rect output = fit.ToOutput(view.x, view.y, view.w, view.h);
                return Pair<float, float>{output.x + output.w * 0.5f, output.y + output.h * 0.5f};
            };
            const TileSlot* tile = HandSlot(0);
            const UIElement* newGame = Element("HudMenu", "NewGame");
            ASSERT_TRUE(tile != nullptr && newGame != nullptr);
            const TableZones& zones = _table->GetLayout().zones;
            const Pair<float, float> where[] = {centreOf(tile->rect), centreOf(zones.seatPlates[1]), OutputCenterOf(Require(Canvas("HudMenu")), *newGame), centreOf(zones.centerPanel)};

            SetHomeStageForced(true);
            Frame();
            ASSERT_TRUE(TileCalls().empty());
            SettleTransitions();
            const auto home = Canvas("Home");
            ASSERT_TRUE(home);
            Vector<Pair<float, float>> free;
            for (const Pair<float, float>& point : where) {
                const ViewTransform& canvasFit = home->GetLayout().GetResolved().transform;
                const UIElement* hit = home->GetLayout().HitTest(canvasFit.ToViewX(point.first), canvasFit.ToViewY(point.second));
                EXPECT_NE(hit, nullptr) << "Home takes the point";
                if (hit != nullptr && !hit->IsInteractive()) {
                    free.push_back(point);
                    EXPECT_EQ(hit->name, "Shield"_intern) << "the transparent shield is what takes it";
                }
            }
            for (const Pair<float, float>& point : free) {
                EXPECT_TRUE(HoverAt(point.first, point.second)) << "motion at " << point.first << "," << point.second;
            }
            Draw();
            EXPECT_FALSE(ElementShown("TileHoverPlate"));
            for (const Pair<float, float>& point : free) {
                EXPECT_TRUE(Click(point.first, point.second)) << "press at " << point.first << "," << point.second;
                ++points;
            }
            EXPECT_TRUE(HomeShown());
            EXPECT_EQ(_game->GetSession().Version(), version);
            EXPECT_EQ(_game->GetLocalSession().StartCount(), starts);
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(points, 0u);
    }

    TEST_F(MahjongHomeStageTest, AMatchUnderTheStageKeepsItsStateAndAHandTileWorksOnceHomeIsLeft) {
        ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
        SetHomeStageForced(true);
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Lay(MakeModel(SpecOf("1p 2p 3p 4s 5s 6s 7m 8m 9m Ew Ew Ew Rd", "9p")));  // seat 0 to discard
        ASSERT_EQ(_game->GetSession().Actor(), kSeat0);
        _game->OpenHome();
        for (int i = 0; i < 3; ++i) {
            Draw();
            Frame();
        }
        EXPECT_TRUE(_game->IsTablePaused()) << "Home pauses the table as it did";
        EXPECT_EQ(_game->GetSession().Actor(), kSeat0);
        const uint64_t version = _game->GetSession().Version();

        _game->CloseSetup();
        for (int i = 0; i < 2; ++i) {
            Draw();
            Frame();
        }
        ASSERT_FALSE(TileCalls().empty());
        ASSERT_NE(HandSlot(0), nullptr);
        EXPECT_FALSE(ClickHandTile(0)) << "no canvas takes the click: the table does";
        EXPECT_GT(_game->GetSession().Version(), version);
    }

    TEST_F(MahjongHomeStageTest, NoBurstShowsOverTheStageAndTheLiveOnesGoWhenHomeOpens) {
        ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        Draw();
        const IntrusivePtr<SceneNode> bursts = BurstsNodeOf(TableScene());
        ASSERT_TRUE(bursts);
        const auto aliveEmitters = [&] {
            size_t alive = 0;
            for (const auto& child : bursts->GetChildren()) {
                if (const auto emitter = child->GetComponent<ParticleEmitterComponent>()) {
                    alive += emitter->GetLiveCount();
                }
            }
            return alive;
        };
        for (const auto& child : bursts->GetChildren()) {
            if (const auto emitter = child->GetComponent<ParticleEmitterComponent>()) {
                emitter->Burst(100.0f, 100.0f, 10);
            }
        }
        ASSERT_GT(aliveEmitters(), 0u);
        SetHomeStageForced(true);
        _game->OpenHome();
        Draw();
        Frame();
        Draw();
        EXPECT_EQ(aliveEmitters(), 0u);
    }

    TEST_F(MahjongHomeStageTest, TheTableTurnsByItselfAfterItsPauseAndAsksOnlyTheDecorativeClass) {
        // The pause counts from the stage coming on, the entrance running in its first part: the yaw it adds is gone long before the pause ends
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape, EntranceAfter::AtItsStart));
        ASSERT_NO_FATAL_FAILURE(UseDemandedFrames());
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        // The frames that made the loop rest count towards the pause too: a little under it is still no turning
        ElapseFrames(static_cast<int>((kAutoTurnPauseSeconds - 0.5f) / kStepSeconds));
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f) << "the pause comes first";
        ElapseFrames(static_cast<int>(2.5f / kStepSeconds));
        EXPECT_NEAR(YawNow(), kAutoTurnDegreesPerSecond * 2.0f, kAutoTurnDegreesPerSecond * 0.3f);
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        // The updates between the loop's frames asked the full rate for the entrance: the frames that settle it run first
        for (int i = 0; i < FrameDemand::kSettleFrames + 1; ++i) {
            static_cast<void>(OneDemandedFrame(kStepSeconds));
        }
        EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Paced) << "no full-rate frame for a table that turns slowly";
    }

    TEST_F(MahjongHomeStageTest, AHeldDecorativeLoopMovesNothingWritesNothingAndSleeps) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ASSERT_NO_FATAL_FAILURE(UseDemandedFrames());
        ElapseFrames(static_cast<int>((kAutoTurnPauseSeconds + 1.0f) / kStepSeconds));
        const float yaw = YawNow();
        ASSERT_GT(yaw, 0.0f);
        const Quat turn = TransformOf("TableTurn").GetRotation();
        CoreManager::GetFrameDemand().SetLowPower(true);
        for (int i = 0; i < 3; ++i) {
            static_cast<void>(OneDemandedFrame(kStepSeconds));
        }
        ElapseFrames(200);
        EXPECT_EQ(TransformOf("TableTurn").GetRotation(), turn);
        EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Sleep);
        CoreManager::GetFrameDemand().SetLowPower(false);
        ElapseFrames(10);
        EXPECT_GT(YawNow(), yaw) << "it goes on when the hold ends";
    }

    TEST_F(MahjongHomeStageTest, ADragTurnsAndTiltsWithinTheLimitsAsksTheFullRateAndTheTiltComesBack) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ASSERT_NO_FATAL_FAILURE(UseDemandedFrames());
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        ASSERT_NE(stage, nullptr);
        stage->BeginDrag();
        for (int i = 0; i < 10; ++i) {
            stage->DragBy(40.0f, 12.0f);
            EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Frame);
        }
        EXPECT_GT(YawNow(), 10.0f);
        EXPECT_GT(PitchNow(), kStagePitchDegrees);
        stage->DragBy(0.0f, 1.0e6f);
        ElapseFrames(1);
        EXPECT_NEAR(PitchNow(), kStagePitchMaxDegrees, 1e-2f);
        stage->DragBy(0.0f, -1.0e6f);
        ElapseFrames(1);
        EXPECT_NEAR(PitchNow(), kStagePitchMinDegrees, 1e-2f);

        stage->EndDrag();
        EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Frame) << "the fling and the ease run at the full rate";
        int frames = 0;
        while (OneDemandedFrame(kStepSeconds) == FramePlanKind::Frame) {
            ASSERT_LT(++frames, 32 * 30) << "the fling and the ease end";
        }
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Paced);
    }

    TEST_F(MahjongHomeStageTest, AChangeOfTheModeStartsFromTheRestPoseAndAnEndedDragStaysEnded) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        ASSERT_NE(stage, nullptr);
        stage->BeginDrag();
        stage->DragBy(200.0f, 100.0f);
        ElapseFrames(2);
        ASSERT_GT(YawNow(), 1.0f);
        ASSERT_NE(PitchNow(), kStagePitchDegrees);
        _game->OpenSetup();  // the form: Home is not up
        Draw();
        UpdateScene();
        stage->DragBy(500.0f, 500.0f);  // the stage is off: nothing is taken
        _game->OpenHome();
        Draw();
        UpdateScene();
        RunPastTheEntrance();
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f);
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        stage->DragBy(100.0f, 100.0f);
        ElapseFrames(1);
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f) << "the drag ended with the mode";
    }

    TEST_F(MahjongHomeStageTest, TheEntranceGrowsAndSwingsTheTableToItsRestPoseAskingTheFullRateForItsTimeOnly) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape, EntranceAfter::AtItsStart));
        EXPECT_FLOAT_EQ(ScaleNow(), kEntranceScaleFrom);
        EXPECT_NEAR(YawNow(), kEntranceYawDegrees, 1e-3f);
        FrameDemand& demand = CoreManager::GetFrameDemand();
        demand.Reset();
        demand.Configure({.mode = FramePacingMode::OnDemand});
        float scale = ScaleNow();
        float yaw = YawNow();
        int fullRateFrames = 0;
        while (OneDemandedFrame(kStepSeconds) == FramePlanKind::Frame) {
            ASSERT_LT(++fullRateFrames, 64) << "the entrance ends";
            EXPECT_GE(ScaleNow(), scale);
            EXPECT_LE(ScaleNow(), 1.0f);
            EXPECT_LE(YawNow(), yaw + 1e-3f);
            scale = ScaleNow();
            yaw = YawNow();
        }
        EXPECT_GE(fullRateFrames, static_cast<int>(kEntranceSeconds / kStepSeconds) - 2);
        EXPECT_LE(fullRateFrames, static_cast<int>(kEntranceSeconds / kStepSeconds) + 4) << "the full rate is asked for the entrance only";
        EXPECT_EQ(TransformOf("TablePitch").GetScale(), Vec3(1.0f, 1.0f, 1.0f));
        const TurnRotations rest = RotationsOf({});
        EXPECT_EQ(TransformOf("TablePitch").GetRotation(), rest.pitch);
        EXPECT_EQ(TransformOf("TableTurn").GetRotation(), rest.turn);
        for (int i = 0; i < 10; ++i) {
            EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Paced) << "only the decorative loop is left";
        }
        EXPECT_EQ(TransformOf("TablePitch").GetScale(), Vec3(1.0f, 1.0f, 1.0f));
        EXPECT_EQ(TransformOf("TableTurn").GetRotation(), rest.turn);
    }

    TEST_F(MahjongHomeStageTest, AWindowResizeAndADragDuringTheEntranceKeepTheFitAndTheEntranceEndsAtRest) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape, EntranceAfter::AtItsStart));
        ElapseFrames(5);
        const float scale = ScaleNow();
        ASSERT_LT(scale, 1.0f);
        ASSERT_GT(scale, kEntranceScaleFrom);
        for (const Window& window : {kPortrait, kWide}) {
            Resize(window);
            ExpectTableAt(ExpectedFit(window));
            EXPECT_GE(ScaleNow(), scale);
            EXPECT_LT(ScaleNow(), 1.0f);
        }
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        ASSERT_NE(stage, nullptr);
        stage->BeginDrag();
        stage->DragBy(60.0f, 20.0f);
        ElapseFrames(2);
        ExpectTableAt(ExpectedFit(kWide));
        EXPECT_GT(PitchNow(), kStagePitchDegrees);
        stage->EndDrag();
        ElapseFrames(32 * 20);
        EXPECT_EQ(TransformOf("TablePitch").GetScale(), Vec3(1.0f, 1.0f, 1.0f));
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        ExpectTableAt(ExpectedFit(kWide));
    }

    TEST_F(MahjongHomeStageTest, AHeldDecorativeLoopOrLowPowerStillEndsTheEntrance) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape, EntranceAfter::AtItsStart));
        ASSERT_NO_FATAL_FAILURE(UseDemandedFrames());
        CoreManager::GetFrameDemand().SetLowPower(true);
        for (int i = 0; i < 3; ++i) {
            static_cast<void>(OneDemandedFrame(kStepSeconds));
        }
        RunPastTheEntrance();
        EXPECT_EQ(TransformOf("TablePitch").GetScale(), Vec3(1.0f, 1.0f, 1.0f));
        EXPECT_EQ(TransformOf("TableTurn").GetRotation(), RotationsOf({}).turn);
        CoreManager::GetFrameDemand().SetLowPower(false);
    }

    TEST_F(MahjongHomeStageTest, TheBackdropIsTintedWithTheThemesTokenWhenTheStageBeginsAndNotBefore) {
        const Color untouched = BackdropTint();
        EXPECT_TRUE(SameColor(untouched, Color(255, 255, 255, 255))) << "the file's white: the stage is off, nothing written";
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        EXPECT_TRUE(SameColor(BackdropTint(), ThemedBackdrop()));
        EXPECT_FALSE(SameColor(BackdropTint(), untouched));
    }

    TEST_F(MahjongHomeStageTest, ASwitchOfTheThemeRetintsTheBackdropAtTheNextUpdateAndAsksAFrameThenAFrameAtRestWritesNothing) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        const Color classic = BackdropTint();
        ASSERT_NO_FATAL_FAILURE(UseDemandedFrames());
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        EXPECT_EQ(OneDemandedFrame(kStepSeconds), FramePlanKind::Frame) << "the switch asks for the frame that shows it";
        EXPECT_TRUE(SameColor(BackdropTint(), ThemedBackdrop()));
        EXPECT_FALSE(SameColor(BackdropTint(), classic)) << "navy is not the lacquer";
        const Color navy = BackdropTint();
        // A value left at a mark is still there after frames: nothing is written at rest
        const IntrusivePtr<SceneNode> node = Stage3D("HomeBackdrop3D");
        node->GetComponent<MeshRendererComponent>()->_material.tint = Color(1, 2, 3, 255);
        ElapseFrames(10);
        EXPECT_TRUE(SameColor(BackdropTint(), Color(1, 2, 3, 255)));
        ASSERT_TRUE(_game->SetTheme("classic"_intern));
        ElapseFrames(2);
        EXPECT_TRUE(SameColor(BackdropTint(), classic));
        EXPECT_FALSE(SameColor(BackdropTint(), navy));
    }

    TEST_F(MahjongHomeStageTest, AThemeSwitchWithTheStageOffWritesNoTintAndTheNextBeginShowsTheCurrentTheme) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        Draw();
        UpdateScene();
        ASSERT_TRUE(_game->SetTheme("navy"_intern));
        ElapseFrames(3);
        EXPECT_TRUE(SameColor(BackdropTint(), Color(255, 255, 255, 255)));
        ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
        SetHomeStageForced(true);
        ElapseFrames(2);
        EXPECT_TRUE(SameColor(BackdropTint(), ThemedBackdrop()));
    }

    TEST_F(MahjongHomeStageTest, AStageThatGoesOffAndOnStartsTheEntranceAgain) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ASSERT_EQ(ScaleNow(), 1.0f);
        _game->OpenSetup();
        Draw();
        UpdateScene();
        _game->OpenHome();
        Draw();
        UpdateScene();
        EXPECT_FLOAT_EQ(ScaleNow(), kEntranceScaleFrom);
        EXPECT_NEAR(YawNow(), kEntranceYawDegrees, 1e-3f);
        RunPastTheEntrance();
        EXPECT_EQ(ScaleNow(), 1.0f);
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f);
    }

    TEST_F(MahjongHomeStageTest, TheEntranceLogsNothing) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape, EntranceAfter::AtItsStart));
        ElapseFrames(1);
        BECore::Tests::LogRecorder log;
        ElapseFrames(32 * 3);
        ExpectTheEngineSaidNothingOf3D(log);
        for (const LogLevel level : {LogLevel::Debug, LogLevel::Info, LogLevel::Warning, LogLevel::Error}) {
            EXPECT_EQ(log.Count(level, {}), 0u);
        }
    }

    TEST_F(MahjongHomeStageTest, WithTheStageOffNothingTurnsAsksAFrameOrIsLogged) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        Draw();
        UpdateScene();
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        ASSERT_NE(stage, nullptr);
        ASSERT_NO_FATAL_FAILURE(UseDemandedFrames());
        BECore::Tests::LogRecorder log;
        stage->BeginDrag();
        stage->DragBy(300.0f, 300.0f);
        ElapseFrames(static_cast<int>((kAutoTurnPauseSeconds + 2.0f) / kStepSeconds));
        stage->EndDrag();
        EXPECT_EQ(YawNow(), 0.0f);
        EXPECT_EQ(TransformOf("TablePitch").GetRotation(), Quat());
        EXPECT_EQ(TransformOf("TablePitch").GetScale(), Vec3(1.0f, 1.0f, 1.0f)) << "no entrance either";
        EXPECT_NE(OneDemandedFrame(kStepSeconds), FramePlanKind::Paced) << "no decorative loop";
        LogEvent::Flush();
        for (const LogLevel level : {LogLevel::Debug, LogLevel::Info, LogLevel::Warning, LogLevel::Error}) {
            EXPECT_EQ(log.Count(level, {}), 0u);
        }
    }

    TEST_F(MahjongHomeStageTest, AMouseDragOverTheStageTurnsAndTiltsTheTable) {
        ExpectADragOverTheStageTurnsAndTilts(0);
    }

    TEST_F(MahjongHomeStageTest, ATouchDragOverTheStageTurnsAndTiltsTheTable) {
        ExpectADragOverTheStageTurnsAndTilts(SDL_TOUCH_MOUSEID);
    }

    TEST_F(MahjongHomeStageTest, APressOffTheStageOrOnAButtonTurnsNothingAndTheButtonStillActs) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        SettleTransitions();
        ASSERT_TRUE(Press(1.0f, 1.0f));
        EXPECT_FALSE(TurnTargetTookThePress()) << "the shield takes a press in the corner";
        MoveBy(200.0f, 100.0f);
        Release();
        const UIElement* options = Element("Home", "HomeOptions");
        ASSERT_NE(options, nullptr);
        const auto [x, y] = OutputCenterOf(Require(Canvas("Home")), *options);
        ASSERT_TRUE(Press(x, y));
        EXPECT_FALSE(TurnTargetTookThePress());
        MoveBy(0.0f, 0.0f);
        Release();
        ElapseFrames(1);
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f);
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
        Draw();
        SettleTransitions();
        EXPECT_TRUE(OptionsShown()) << "the button of Home acted";
    }

    TEST_F(MahjongHomeStageTest, APageOverHomeTakesTheDragFromTheTable) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        _game->OpenOptions();
        Draw();
        SettleTransitions();
        ASSERT_TRUE(OptionsShown());
        UpdateScene();
        const auto [x, y] = StageCentre();
        ASSERT_TRUE(Press(x, y));
        EXPECT_FALSE(TurnTargetTookThePress());
        MoveBy(150.0f, 80.0f);
        Release();
        ElapseFrames(1);
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f);
        EXPECT_NEAR(PitchNow(), kStagePitchDegrees, 1e-3f);
    }

    TEST_F(MahjongHomeStageTest, WithTheStageOffTheTargetTakesNothingAndHomeTakesThePress) {
        ASSERT_NO_FATAL_FAILURE(Start(kDefaultSeatSetup));
        _game->OpenHome();
        Draw();
        UpdateScene();
        Draw();
        SettleTransitions();
        const auto [x, y] = StageCentre();
        EXPECT_FALSE(TurnTarget().ContainsPoint(x, y));
        EXPECT_TRUE(Press(x, y)) << "Home takes it, as before";
        EXPECT_FALSE(TurnTargetTookThePress());
        MoveBy(100.0f, 100.0f);
        Release();
        ElapseFrames(1);
        EXPECT_EQ(YawNow(), 0.0f);
        EXPECT_EQ(TransformOf("TablePitch").GetRotation(), Quat());
    }

    TEST_F(MahjongHomeStageTest, ADragEndsWhenHomeClosesAndTheTableDoesNotFollowTheFingerBack) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        SettleTransitions();
        const auto [x, y] = StageCentre();
        ASSERT_TRUE(Press(x, y));
        MoveBy(40.0f, 10.0f);
        ElapseFrames(1);
        ASSERT_GT(YawNow(), 1.0f);
        _game->OpenSetup();  // the form: Home is closed under the held finger
        Draw();
        UpdateScene();
        MoveBy(60.0f, 10.0f);
        Release();
        _game->OpenHome();
        Draw();
        UpdateScene();
        RunPastTheEntrance();
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f) << "the table starts from its rest pose";
        MoveBy(300.0f, 300.0f);
        ElapseFrames(1);
        EXPECT_NEAR(YawNow(), 0.0f, 1e-3f) << "a motion without a press turns nothing";
    }

    TEST_F(MahjongHomeStageTest, TheTargetLiesOnTheLaidOutStageAloneInEveryWindowAndBeyondHomesButtons) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        SettleTransitions();
        size_t withStage = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            SetWindow(*_renderer, window);
            CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
            Frame();
            Frame();
            const auto home = Canvas("Home");
            ASSERT_TRUE(home);
            const UIElement* stage = Element("Home", "Stage");
            ASSERT_NE(stage, nullptr);
            const MahjongHomeTurnComponent& target = TurnTarget();
            if (!stage->active.visible || stage->rect.IsEmpty()) {
                EXPECT_FALSE(target.ContainsPoint(window.outputWidth * 0.5f, window.outputHeight * 0.5f)) << "a variant hides Stage: nothing is taken";
                return;
            }
            ++withStage;
            const ViewTransform& fit = home->GetLayout().GetResolved().transform;
            const Rect output = fit.ToOutput(stage->rect.x, stage->rect.y, stage->rect.w, stage->rect.h);
            constexpr float kInset = 3.0f;
            const float xs[] = {output.x + kInset, output.x + output.w * 0.5f, output.x + output.w - kInset};
            const float ys[] = {output.y + kInset, output.y + output.h * 0.5f, output.y + output.h - kInset};
            for (const float px : xs) {
                for (const float py : ys) {
                    EXPECT_TRUE(target.ContainsPoint(px, py)) << px << "," << py;
                    const UIElement* hit = home->GetLayout().HitTest(fit.ToViewX(px), fit.ToViewY(py));
                    ASSERT_NE(hit, nullptr);
                    EXPECT_FALSE(hit->IsInteractive()) << "no button of Home lies in the stage";
                }
            }
            EXPECT_FALSE(target.ContainsPoint(output.x - kInset, output.y + output.h * 0.5f)) << "outside the rect";
            EXPECT_FALSE(target.ContainsPoint(output.x + output.w * 0.5f, output.y + output.h + kInset));
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(withStage, 0u);
    }

    TEST_F(MahjongHomeStageTest, AStageOnOverHundredsOfFramesLogsNothing) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ElapseFrames(2);
        BECore::Tests::LogRecorder log;
        MahjongHomeStageComponent* stage = MahjongHomeStageComponent::GetActive();
        ASSERT_NE(stage, nullptr);
        stage->BeginDrag();
        for (int i = 0; i < 100; ++i) {
            stage->DragBy(7.0f, 3.0f);
            ElapseFrames(1);
        }
        stage->EndDrag();
        ElapseFrames(400);
        ExpectTheEngineSaidNothingOf3D(log);
        for (const LogLevel level : {LogLevel::Debug, LogLevel::Info, LogLevel::Warning, LogLevel::Error}) {
            EXPECT_EQ(log.Count(level, {}), 0u);
        }
    }

    TEST_F(MahjongHomeStageTest, TheSunStandsAtTheTableWithAShadowBoxThatHoldsItInEveryWindow) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ExpectTheShadowFollowsThe(ExpectedFit(kLandscape));
        size_t withTable = 0;
        ForEachTableWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            SetWindow(*_renderer, window);
            CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
            Frame();
            Frame();
            const StageFit fit = ExpectedFit(window.outputWidth, window.outputHeight);
            ExpectTheShadowFollowsThe(fit);
            withTable += fit.valid ? 1 : 0;
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(withTable, 0u);
    }

    TEST_F(MahjongHomeStageTest, AResizeMovesTheSunAndItsBoxWithTheFitAndASteadyFrameWritesNoneOfThem) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        const Vec3 landscapeAt = TransformOf("HomeSun").GetPosition();
        const float landscapeRadius = SunLight()._shadowRadius;
        Resize(kPortrait);
        ExpectTheShadowFollowsThe(ExpectedFit(kPortrait));
        EXPECT_NE(TransformOf("HomeSun").GetPosition(), landscapeAt);
        EXPECT_NE(SunLight()._shadowRadius, landscapeRadius);
        // A steady frame writes nothing: a value left at a mark is still there after frames
        TransformOf("HomeSun").SetPosition({1.0f, 2.0f, 3.0f});
        SunLight()._shadowRadius = 123.0f;
        SunLight()._shadowBias = 0.5f;
        ElapseFrames(10);
        EXPECT_EQ(TransformOf("HomeSun").GetPosition(), Vec3(1.0f, 2.0f, 3.0f));
        EXPECT_EQ(SunLight()._shadowRadius, 123.0f);
        EXPECT_EQ(SunLight()._shadowBias, 0.5f);
        Resize(kLandscape);
        ExpectTheShadowFollowsThe(ExpectedFit(kLandscape));
    }

    TEST_F(MahjongHomeStageTest, AHiddenTableLeavesTheHarmlessBoxAndTheStageGoingOffAndOnFitsTheSunAgain) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        Resize(kShortLandscape);
        ASSERT_FALSE(Shown("TableFit"));
        ExpectTheShadowFollowsThe({});
        EXPECT_EQ(SunLight()._shadowRadius, kStageShadowHiddenRadius);
        Resize(kLandscape);
        _game->OpenSetup();
        Draw();
        UpdateScene();
        SunLight()._shadowRadius = 123.0f;
        _game->OpenHome();
        Draw();
        UpdateScene();
        ExpectTheShadowFollowsThe(ExpectedFit(kLandscape));
    }

    TEST_F(MahjongHomeStageTest, TheSunLightIsWarmAmbientCoolAndCastsAShadowAsTheFileSays) {
        const DirectionalLightComponent& sun = SunLight();
        EXPECT_TRUE(sun._castShadow);
        EXPECT_EQ(sun._shadowResolution, kStageShadowResolution);
        EXPECT_EQ(sun._color.r, 255);
        EXPECT_EQ(sun._color.g, 244);
        EXPECT_EQ(sun._color.b, 226);
        EXPECT_EQ(sun._ambientColor.r, 205);
        EXPECT_EQ(sun._ambientColor.g, 218);
        EXPECT_EQ(sun._ambientColor.b, 242);
        EXPECT_GT(sun._ambientIntensity, 0.0f) << "the shaded felt does not go black";
        EXPECT_GT(sun._color.r, sun._color.b) << "warm";
        EXPECT_GT(sun._ambientColor.b, sun._ambientColor.r) << "cool";
    }

    /// A scene whose light node has another name when the stage first looks for its nodes (the first update, in `SetUp`).
    class MahjongHomeStageNoSunTest : public MahjongHomeStageTest {
    protected:
        void BeforeFirstUpdate() override {
            _log.emplace();
            const IntrusivePtr<SceneNode> sun = Stage3D("HomeSun");
            ASSERT_TRUE(sun);
            sun->SetName("NotTheSun"_intern);
        }

        Optional<BECore::Tests::LogRecorder> _log;
    };

    TEST_F(MahjongHomeStageNoSunTest, AStageWithoutItsSunLogsOnceAndGoesOnWithNoShadow) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        ElapseFrames(40);
        Resize(kPortrait);
        LogEvent::Flush();
        EXPECT_EQ(_log->Count(LogLevel::Error, {"HomeSun"}), 1u);
        EXPECT_TRUE(Shown("HomeStage3D"));
        ExpectTableAt(ExpectedFit(kPortrait));
        const IntrusivePtr<SceneNode> sun = Stage3D("NotTheSun");
        ASSERT_TRUE(sun);
        EXPECT_EQ(sun->GetComponent<DirectionalLightComponent>()->_shadowRadius, DirectionalShadow::kDefaultRadius) << "nothing was written to it";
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
        EXPECT_EQ(SunLight()._shadowResolution, kStageShadowResolution);
        EXPECT_FALSE(Shown("HomeStage3D")) << "off until Home is up on a renderer with a device";
        EXPECT_TRUE(Shown("HomeStage"));
    }

    TEST_F(MahjongHomeStageTest, TheTableStaysInsideTheStageAtEveryMomentOfTheEntranceInEveryWindowAndOnEveryPhone) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        size_t withTable = 0;
        size_t hidden = 0;
        ForEachStageWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            RestartTheEntranceIn(window);
            ASSERT_FLOAT_EQ(ScaleNow(), kEntranceScaleFrom) << "the entrance begins with the stage";
            if (!Shown("TableFit")) {
                ++hidden;
                return;
            }
            ++withTable;
            for (int frame = 0; frame <= static_cast<int>(kEntranceSeconds / kStepSeconds) + 1; ++frame) {
                ExpectTheTableInsideTheStage(window);
                EXPECT_LE(ScaleNow(), 1.0f);
                Elapse(kStepSeconds);
            }
            EXPECT_EQ(ScaleNow(), 1.0f);
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(withTable, 0u);
        EXPECT_GT(hidden, 0u) << "the short windows hide the table";
    }

    TEST_F(MahjongHomeStageTest, AClickOnPlayActsAtOnceWhileTheEntranceRunsInEveryWindowAndOnEveryPhone) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        size_t windows = 0;
        ForEachStageWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            RestartTheEntranceIn(window);
            LetHomeShow();
            ASSERT_LT(ScaleNow(), 1.0f) << "the entrance is running";
            const UIElement* play = Element("Home", "HomePlay");
            ASSERT_TRUE(play != nullptr && play->style.visible);
            const uint64_t starts = _game->GetLocalSession().StartCount();
            const auto [x, y] = OutputCenterOf(Require(Canvas("Home")), *play);
            EXPECT_TRUE(Click(x, y)) << "Home takes it";
            Draw();
            EXPECT_EQ(_game->GetLocalSession().StartCount(), starts + 1) << "Play started the match: nothing delayed the click";
            EXPECT_FALSE(_game->IsSetupOpen());
            EXPECT_FALSE(HomeShown());
            ++windows;
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(windows, 10u);
    }

    /// A saved match is on offer in every window of a case: the game starts over it again each time.
    class MahjongHomeStageContinueTest : public MahjongHomeStageTest {
    protected:
        void SetUp() override {
            _folder = TestTempDirectory("BagiMahjongHomeStageContinueTest");
            BECore::Tests::RemoveDirectory(_folder);
            SetMatchSaveDirectory(_folder);
            MahjongHomeStageTest::SetUp();
        }

        void TearDown() override {
            MahjongHomeStageTest::TearDown();  // the game stops: its last flush still goes to the folder
            SetMatchSaveDirectory(Path());
            BECore::Tests::RemoveDirectory(_folder);
        }

        /// A match saved by an earlier run, and Home over it in @p window.
        void StartOverASaveIn(const MatrixWindow& window) {
            {
                IntrusivePtr<MahjongGame> saver = New<MahjongGame>();
                ASSERT_TRUE(ResetText(*saver->AsControllable(), R"({"seed": 5, "seats": "PCCC", "hands": 8})").has_value());
                saver->FlushSave();
            }
            SetWindow(*_renderer, window);
            CoreManager::GetUIEnvironment().SetSafeAreaOverride(window.safeArea);
            _game->Start();
            Draw();
            UpdateScene();
            ASSERT_TRUE(_game->CanContinue());
        }

    private:
        Path _folder;
    };

    TEST_F(MahjongHomeStageContinueTest, AClickOnContinueActsAtOnceWhileTheEntranceRunsInEveryWindowAndOnEveryPhone) {
        ASSERT_NO_FATAL_FAILURE(KeepThe3DDrawOut());
        SetHomeStageForced(true);
        size_t windows = 0;
        ForEachStageWindow([&](const MatrixWindow& window) {
            SCOPED_TRACE(window.label.c_str());
            ASSERT_NO_FATAL_FAILURE(StartOverASaveIn(window));
            LetHomeShow();
            ASSERT_LT(ScaleNow(), 1.0f) << "the entrance is running";
            const UIElement* proceed = Element("Home", "HomeContinue");
            ASSERT_TRUE(proceed != nullptr && proceed->style.visible);
            const auto [x, y] = OutputCenterOf(Require(Canvas("Home")), *proceed);
            EXPECT_TRUE(Click(x, y)) << "Home takes it";
            Draw();
            UpdateScene();  // Home is closed: the stage goes off, so the next window begins it again
            EXPECT_FALSE(_game->CanContinue()) << "the saved match is on the table";
            EXPECT_FALSE(_game->IsSetupOpen());
            EXPECT_EQ(_game->GetLocalMatch().GetPhase(), MatchPhase::InHand);
            ++windows;
        });
        CoreManager::GetUIEnvironment().SetSafeAreaOverride(Optional<Rect>());
        EXPECT_GT(windows, 10u);
    }

    TEST_F(MahjongHomeStageTest, TheTableAtItsWidestStaysClearOfThePlayRegionOfTheBrowserSmoke) {
        ASSERT_NO_FATAL_FAILURE(ShowStage(kLandscape));
        const auto home = Canvas("Home");
        const UIElement* group = Element("Home", "PlayGroup");
        ASSERT_TRUE(home && group != nullptr);
        const Rect laid = home->GetLayout().GetResolved().transform.ToOutput(group->rect.x, group->rect.y, group->rect.w, group->rect.h);
        EXPECT_NEAR(laid.x, kSmokePlayRegion.x, 1.0f) << "the smoke's region is the play group of Home: `PLATE_REGION` of tools/web_smoke.py is out of date";
        EXPECT_NEAR(laid.y, kSmokePlayRegion.y, 1.0f);
        EXPECT_NEAR(laid.w, kSmokePlayRegion.w, 1.0f);
        EXPECT_NEAR(laid.h, kSmokePlayRegion.h, 1.0f);

        const StageFit fit = ExpectedFit(kLandscape);
        ASSERT_TRUE(fit.valid);
        float lowest = 0.0f;
        for (const float pitch : {kStagePitchMinDegrees, kStagePitchDegrees, kStagePitchMaxDegrees}) {
            for (const float yaw : {0.0f, 90.0f, 200.0f}) {
                TurnState turn;
                turn.pitchDegrees = pitch;
                turn.yawDegrees = yaw;
                for (int sample = 0; sample < kCircleSamples; ++sample) {
                    const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(sample) / static_cast<float>(kCircleSamples);
                    lowest = std::max(lowest, Project(TablePoint(fit, {kTableRadius * std::cos(angle), 0.0f, kTableRadius * std::sin(angle)}, turn), kLandscape).y);
                }
            }
        }
        EXPECT_LT(lowest, kSmokePlayRegion.y) << "the turning table never reaches the region the smoke compares";
    }

}  // namespace BECore::Mahjong::Tests
