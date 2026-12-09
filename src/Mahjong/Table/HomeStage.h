#pragma once

#include <BECore/Math/Quat.h>
#include <BECore/Math/Rect.h>
#include <BECore/Math/Vec2.h>
#include <BECore/Math/Vec3.h>
#include <BECore/Types/Types.h>
#include <BECore/Utils/EnumUtils.h>

namespace BECore::Mahjong {

    /**
     * The 3D table behind the menu of Home, as pure numbers (`config/nodes/MahjongHomeStage.xml` holds the nodes, `MahjongHomeStageComponent`
     * writes what is computed here). Everything 3D is in the camera's space: the camera stands at the origin and looks down -Z, so the
     * table's place and size are plain numbers of the camera and need no world.
     */

    /// Whether Home shows its 3D table: Home is up and the renderer draws 3D, or `forced` says so (a test). Off is Home of the still motif.
    [[nodiscard]] constexpr bool StageOn(bool homeUp, bool gpu, Optional<bool> forced) noexcept {
        return homeUp && forced.value_or(gpu);
    }

    /// The camera's vertical field of view, near and far plane: the numbers of `HomeCamera` in the node file (held to it by a test).
    inline constexpr float kStageFovYDegrees = 24.0f;
    inline constexpr float kStageNearPlane = 1.0f;
    inline constexpr float kStageFarPlane = 150.0f;

    /// The distance of the table's centre and of the backdrop's plane in front of the camera. The table is far and small in the field of view,
    /// so its perspective stays mild and its walls do not swell at the front.
    inline constexpr float kStageTableDepth = 36.0f;
    inline constexpr float kStageBackdropDepth = 90.0f;

    /// The tilt of `TablePitch` in degrees about X: the table's top turned to the camera, so the walls and the tiles lying face up show.
    inline constexpr float kStagePitchDegrees = 55.0f;

    /// The limits of the tilt a drag may give `TablePitch`, about the rest value above. The lowest keeps the near rim, which perspective brings closer,
    /// inside the stage's smaller side within the slack the fit leaves (`kStageFill`); the highest stops short of the table's top facing the camera squarely.
    inline constexpr float kStagePitchMinDegrees = 40.0f;
    inline constexpr float kStagePitchMaxDegrees = 80.0f;

    /// The radius of the table's bounding circle in the model's units: `TABLE_RADIUS` of `tools/make_table_models.py`.
    inline constexpr float kTableRadius = 11.349064f;

    /// The share of the smaller side of the stage's rect that the table's circle fills.
    inline constexpr float kStageFill = 0.9f;

    /// How much larger than the frustum at its depth the backdrop is, so no seam shows at a corner.
    inline constexpr float kBackdropMargin = 1.02f;

    /// Where `TableFit` stands (x and y in the camera's space, at `-kStageTableDepth` in z) and its uniform scale.
    struct StageFit {
        bool valid = false;  ///< false for an empty rect or output: the table is hidden then
        float x = 0.0f;
        float y = 0.0f;
        float scale = 1.0f;

        bool operator==(const StageFit&) const = default;
    };

    /// The place and scale that put the table's circle in the middle of @p stage (output pixels, y down) filling `kStageFill` of its smaller
    /// side, for an output of @p outputWidth x @p outputHeight pixels. The pitch turns the table about its centre, whose x and y are
    /// the circle's, so the circle's horizontal edge is where the fit says.
    [[nodiscard]] StageFit FitTableToStage(const Rect& stage, float outputWidth, float outputHeight) noexcept;

    /// The entrance: when the stage comes on the table grows from `kEntranceScaleFrom` of its fit to the whole of it and swings `kEntranceYawDegrees`
    /// into its rest yaw, over `kEntranceSeconds` and an ease out. It only shrinks the table, so the circle stays inside the fit's at every moment, and it
    /// ends exactly at the rest pose (no tail), so a steady frame afterwards writes nothing.
    inline constexpr float kEntranceSeconds = 0.7f;
    inline constexpr float kEntranceScaleFrom = 0.82f;
    inline constexpr float kEntranceYawDegrees = 50.0f;

    /// The entrance at @p seconds since the stage came on: the factor on the fit's scale and the yaw added to the table's own.
    struct Entrance {
        float scale = 1.0f;
        float yawDegrees = 0.0f;

        bool operator==(const Entrance&) const = default;
    };

    /// `{kEntranceScaleFrom, kEntranceYawDegrees}` at 0 (and for a time before it or not a number), `{1, 0}` from `kEntranceSeconds` on; both move
    /// monotonically between.
    [[nodiscard]] Entrance EntranceAt(float seconds) noexcept;

    /// Whether the entrance still moves things at @p seconds: what the stage asks the loop for frames for (`Interactive`) and no longer.
    [[nodiscard]] constexpr bool EntranceActive(float seconds) noexcept {
        return !(seconds >= kEntranceSeconds);
    }

    /// The shadow of the table on its own felt: the sun's shadow map covers a box around the table, so the table's own fit sizes it. A surface outside
    /// the box is lit, so the backdrop far behind takes no shadow.
    inline constexpr uint32_t kStageShadowResolution = 1024;
    /// The box is a little larger than the table's bounding circle (a tilted rim and a wall's top reach past it).
    inline constexpr float kStageShadowMargin = 1.15f;
    /// The bias in texels of the map (`radius / resolution` of them), the engine's `DirectionalShadow` asks it to follow the box.
    inline constexpr float kStageShadowBiasTexels = 5.0f;
    /// The box of a hidden table (an invalid fit): the smallest that is still a valid one.
    inline constexpr float kStageShadowHiddenRadius = 0.1f;

    /// Where the sun node stands and how large its shadow box is: the sphere of @p radius around @p center holds the table.
    struct StageShadow {
        Vec3 center;
        float radius = kStageShadowHiddenRadius;
        float bias = 0.0f;

        bool operator==(const StageShadow&) const = default;
    };

    /// The box that holds the table at @p fit (the centre is the table's place, the radius `kTableRadius * scale * kStageShadowMargin`) and the bias that
    /// follows it; an invalid fit gives the hidden box at the table's depth.
    [[nodiscard]] StageShadow ShadowFor(const StageFit& fit) noexcept;

    /// The width and height of the backdrop plane at `kStageBackdropDepth` that cover the whole frustum for an output of the given size;
    /// zero for an empty output.
    [[nodiscard]] Vec2 BackdropSizeFor(float outputWidth, float outputHeight) noexcept;

    /// What a drag gives the table: across the output's full height the table turns this many degrees about its vertical axis and tilts this many.
    /// Per output height, not per pixel, so a phone and a desktop feel alike.
    inline constexpr float kDragYawDegreesPerOutputHeight = 360.0f;
    inline constexpr float kDragPitchDegreesPerOutputHeight = 90.0f;

    /// The slow turn the table has by itself, in degrees a second, and the seconds after the last touch before it starts.
    inline constexpr float kAutoTurnDegreesPerSecond = 7.0f;
    inline constexpr float kAutoTurnPauseSeconds = 2.0f;

    /// The ease of the tilt back to `kStagePitchDegrees` and the decay of the turn a drag leaves (time constants of an exponential), and what they
    /// are cut at: below the snap the pitch is the rest pitch exactly, below the stop the fling is zero, so neither has an endless tail.
    inline constexpr float kPitchEaseSeconds = 0.35f;
    inline constexpr float kPitchSnapDegrees = 0.05f;
    inline constexpr float kFlingDecaySeconds = 0.6f;
    inline constexpr float kFlingStopDegreesPerSecond = 3.0f;
    /// The fling is the turn the drag had over the last moments (an average over this time constant), at most this fast.
    inline constexpr float kFlingAverageSeconds = 0.08f;
    inline constexpr float kFlingMaxDegreesPerSecond = 540.0f;

    /// The longest step of the turn: a frame that comes after a long wait (a held loop, a sleeping window) moves the table by this much, no jump.
    inline constexpr float kMaxTurnStepSeconds = 0.1f;

    /// Where the table stands in its turning: `TableTurn` is `yawDegrees` about the table's vertical axis and `TablePitch` `pitchDegrees` about X.
    struct TurnState {
        float yawDegrees = 0.0f;                  ///< in [0, 360): wrapped, so it never grows without bound
        float pitchDegrees = kStagePitchDegrees;  ///< within `kStagePitchMinDegrees` .. `kStagePitchMaxDegrees`
        float flingDegreesPerSecond = 0.0f;       ///< the turn a released drag goes on with, decaying
        float draggedYawDegrees = 0.0f;           ///< the yaw drags added since the last step: what a step makes the fling of
        float secondsSinceTouch = 0.0f;           ///< since the last drag motion, a held finger included

        bool operator==(const TurnState&) const = default;
    };

    /// What the loop is asked for. `Easing`: a drag, a fling or the tilt's ease lasts, every frame matters (`Interactive`). `AutoTurn`: only the slow
    /// turn, or the pause before it, moves things (`DecorativeLoop`, which the engine caps and holds when idle). `None`: nothing moves.
    CORE_ENUM(TurnActivity, uint8_t, None, Easing, AutoTurn)

    /// A drag motion of @p dxPixels, @p dyPixels in an output @p outputHeight pixels high: a motion to the right turns the table's near edge to the right,
    /// one down raises the tilt (more of the table's top shows). The tilt stays within its limits. An output of no height changes nothing.
    [[nodiscard]] TurnState DragTurn(const TurnState& state, float dxPixels, float dyPixels, float outputHeight) noexcept;

    /**
     * One step of @p seconds, cut at `kMaxTurnStepSeconds`. While @p dragging nothing moves by itself (the drag does, through `DragTurn`) and the
     * fling is what the drag turned lately. After it the fling decays and the tilt eases to rest; after `kAutoTurnPauseSeconds` without a touch the
     * table turns by itself, unless @p autoTurnAllowed is false (the engine holds its decorative loops: then it must not advance in a frame
     * that runs for another reason).
     */
    [[nodiscard]] TurnState StepTurn(const TurnState& state, float seconds, bool dragging, bool autoTurnAllowed) noexcept;

    /// What @p state asks of the loop; `None` is only a table at rest with its turn by itself not allowed (a held decorative loop).
    [[nodiscard]] TurnActivity TurnActivityOf(const TurnState& state, bool dragging, bool autoTurnAllowed) noexcept;

    /// The two rotations the node file's chain takes: `TablePitch` about X, `TableTurn` (below it) about Y.
    struct TurnRotations {
        Quat pitch;
        Quat turn;
    };

    [[nodiscard]] TurnRotations RotationsOf(const TurnState& state) noexcept;

}  // namespace BECore::Mahjong
