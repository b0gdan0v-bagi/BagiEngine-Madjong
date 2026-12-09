#pragma once

#include <BECore/Math/Rect.h>
#include <BECore/Math/Vec2.h>
#include <BECore/Types/Types.h>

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

    /// The width and height of the backdrop plane at `kStageBackdropDepth` that cover the whole frustum for an output of the given size;
    /// zero for an empty output.
    [[nodiscard]] Vec2 BackdropSizeFor(float outputWidth, float outputHeight) noexcept;

}  // namespace BECore::Mahjong
