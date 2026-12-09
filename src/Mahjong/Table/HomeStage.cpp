#include "HomeStage.h"

#include <EASTL/algorithm.h>
#include <cmath>
#include <numbers>

namespace BECore::Mahjong {

    namespace {

        constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

        /// The height in the camera's space that the whole picture covers at @p depth.
        [[nodiscard]] float FrustumHeightAt(float depth) noexcept {
            return 2.0f * depth * std::tan(kStageFovYDegrees * kRadiansPerDegree * 0.5f);
        }

        [[nodiscard]] bool IsPositive(float value) noexcept {
            return value > 0.0f && std::isfinite(value);
        }

    }  // namespace

    StageFit FitTableToStage(const Rect& stage, float outputWidth, float outputHeight) noexcept {
        if (!IsPositive(stage.w) || !IsPositive(stage.h) || !IsPositive(outputWidth) || !IsPositive(outputHeight)) {
            return {};
        }
        // Pixels of the output to units of the camera's space at the table's depth
        const float unitsPerPixel = FrustumHeightAt(kStageTableDepth) / outputHeight;
        const float centreX = stage.x + stage.w * 0.5f;
        const float centreY = stage.y + stage.h * 0.5f;
        StageFit fit;
        fit.valid = true;
        fit.x = (centreX - outputWidth * 0.5f) * unitsPerPixel;
        fit.y = -(centreY - outputHeight * 0.5f) * unitsPerPixel;
        const float circleRadius = kStageFill * eastl::min(stage.w, stage.h) * 0.5f * unitsPerPixel;
        fit.scale = circleRadius / kTableRadius;
        return fit;
    }

    Vec2 BackdropSizeFor(float outputWidth, float outputHeight) noexcept {
        if (!IsPositive(outputWidth) || !IsPositive(outputHeight)) {
            return {};
        }
        const float height = FrustumHeightAt(kStageBackdropDepth) * kBackdropMargin;
        return {height * (outputWidth / outputHeight), height};
    }

}  // namespace BECore::Mahjong
