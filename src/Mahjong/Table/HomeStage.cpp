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

        [[nodiscard]] float WrapDegrees(float degrees) noexcept {
            float wrapped = std::fmod(degrees, 360.0f);
            if (wrapped < 0.0f) {
                wrapped += 360.0f;
            }
            // A tiny negative value adds up to exactly 360 in a float
            return wrapped >= 360.0f ? 0.0f : wrapped;
        }

        /// The share of the way to the target that an exponential ease with time constant @p tau covers in @p seconds.
        [[nodiscard]] float EaseShare(float seconds, float tau) noexcept {
            return 1.0f - std::exp(-seconds / tau);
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

    Entrance EntranceAt(float seconds) noexcept {
        if (!(seconds > 0.0f)) {
            return {kEntranceScaleFrom, kEntranceYawDegrees};
        }
        if (!EntranceActive(seconds)) {
            return {};
        }
        // A cubic ease out: the slope is zero at the end, so the table settles into the rest pose with no jolt
        const float left = 1.0f - seconds / kEntranceSeconds;
        const float eased = 1.0f - left * left * left;
        return {kEntranceScaleFrom + (1.0f - kEntranceScaleFrom) * eased, kEntranceYawDegrees * (1.0f - eased)};
    }

    StageShadow ShadowFor(const StageFit& fit) noexcept {
        StageShadow shadow;
        if (fit.valid) {
            shadow.center = {fit.x, fit.y, -kStageTableDepth};
            shadow.radius = kTableRadius * fit.scale * kStageShadowMargin;
        } else {
            shadow.center = {0.0f, 0.0f, -kStageTableDepth};
        }
        shadow.bias = shadow.radius / static_cast<float>(kStageShadowResolution) * kStageShadowBiasTexels;
        return shadow;
    }

    Vec2 BackdropSizeFor(float outputWidth, float outputHeight) noexcept {
        if (!IsPositive(outputWidth) || !IsPositive(outputHeight)) {
            return {};
        }
        const float height = FrustumHeightAt(kStageBackdropDepth) * kBackdropMargin;
        return {height * (outputWidth / outputHeight), height};
    }

    TurnState DragTurn(const TurnState& state, float dxPixels, float dyPixels, float outputHeight) noexcept {
        if (!IsPositive(outputHeight) || !std::isfinite(dxPixels) || !std::isfinite(dyPixels)) {
            return state;
        }
        TurnState moved = state;
        const float yaw = dxPixels / outputHeight * kDragYawDegreesPerOutputHeight;
        moved.yawDegrees = WrapDegrees(state.yawDegrees + yaw);
        moved.draggedYawDegrees += yaw;
        moved.pitchDegrees = eastl::clamp(state.pitchDegrees + dyPixels / outputHeight * kDragPitchDegreesPerOutputHeight, kStagePitchMinDegrees, kStagePitchMaxDegrees);
        moved.secondsSinceTouch = 0.0f;
        return moved;
    }

    TurnState StepTurn(const TurnState& state, float seconds, bool dragging, bool autoTurnAllowed) noexcept {
        if (!(seconds > 0.0f)) {
            return state;
        }
        const float dt = eastl::min(seconds, kMaxTurnStepSeconds);
        TurnState next = state;
        const float dragged = next.draggedYawDegrees;
        next.draggedYawDegrees = 0.0f;
        if (dragging) {
            const float blend = EaseShare(dt, kFlingAverageSeconds);
            const float measured = dragged / dt;
            next.flingDegreesPerSecond = eastl::clamp(next.flingDegreesPerSecond + (measured - next.flingDegreesPerSecond) * blend, -kFlingMaxDegreesPerSecond, kFlingMaxDegreesPerSecond);
            next.secondsSinceTouch = 0.0f;
            return next;
        }
        if (next.flingDegreesPerSecond != 0.0f) {
            next.yawDegrees = WrapDegrees(next.yawDegrees + next.flingDegreesPerSecond * dt);
            next.flingDegreesPerSecond *= std::exp(-dt / kFlingDecaySeconds);
            if (std::abs(next.flingDegreesPerSecond) < kFlingStopDegreesPerSecond) {
                next.flingDegreesPerSecond = 0.0f;
            }
        }
        if (next.pitchDegrees != kStagePitchDegrees) {
            next.pitchDegrees += (kStagePitchDegrees - next.pitchDegrees) * EaseShare(dt, kPitchEaseSeconds);
            if (std::abs(next.pitchDegrees - kStagePitchDegrees) < kPitchSnapDegrees) {
                next.pitchDegrees = kStagePitchDegrees;
            }
        }
        // Capped at the pause: once it is over, the state stops changing in what it counts
        next.secondsSinceTouch = eastl::min(next.secondsSinceTouch + dt, kAutoTurnPauseSeconds);
        if (autoTurnAllowed && next.secondsSinceTouch >= kAutoTurnPauseSeconds) {
            next.yawDegrees = WrapDegrees(next.yawDegrees + kAutoTurnDegreesPerSecond * dt);
        }
        return next;
    }

    TurnActivity TurnActivityOf(const TurnState& state, bool dragging, bool autoTurnAllowed) noexcept {
        if (dragging || state.flingDegreesPerSecond != 0.0f || state.pitchDegrees != kStagePitchDegrees) {
            return TurnActivity::Easing;
        }
        return autoTurnAllowed ? TurnActivity::AutoTurn : TurnActivity::None;
    }

    TurnRotations RotationsOf(const TurnState& state) noexcept {
        return {Quat::FromAxisAngle({1.0f, 0.0f, 0.0f}, state.pitchDegrees * kRadiansPerDegree), Quat::FromAxisAngle({0.0f, 1.0f, 0.0f}, state.yawDegrees * kRadiansPerDegree)};
    }

}  // namespace BECore::Mahjong
