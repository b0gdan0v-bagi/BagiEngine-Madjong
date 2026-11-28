#pragma once

// The includes below are kept on purpose so that this header stands alone: do not strip them.
#include <BECore/Math/Rect.h>
#include <Mahjong/Table/UiPalette.h>
#include <cmath>

namespace BECore::Mahjong::Tests {

    /// What two computations of one layout number may differ by: the order of the float operations (a fused multiply-add, another platform), never a unit of the design.
    inline constexpr float kLayoutTolerance = 0.001f;

    /// What a draw call may differ by from the layout slot it was made for.
    inline constexpr float kDrawCallTolerance = 0.01f;

    /// The smallest touch target, in window units, that the touch tests hand to the rules under test.
    inline constexpr float kMinTouch = 32.0f;

    struct ViewSize {
        float width;
        float height;
    };

    /// Whether each of x, y, w and h of `a` is within `tolerance` of the same of `b`.
    inline bool SameRect(const Rect& a, const Rect& b, float tolerance) {
        return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance && std::abs(a.w - b.w) <= tolerance && std::abs(a.h - b.h) <= tolerance;
    }

    /// Whether two rects share more than `tolerance` along both axes; with 0, touching edges do not overlap.
    inline bool Overlaps(const Rect& a, const Rect& b, float tolerance) {
        return a.x < b.x + b.w - tolerance && b.x < a.x + a.w - tolerance && a.y < b.y + b.h - tolerance && b.y < a.y + a.h - tolerance;
    }

    /// Whether two rects share no area (touching edges are apart).
    inline bool Apart(const Rect& a, const Rect& b) {
        return !Overlaps(a, b, 0.0f);
    }

    /// Whether `inner` lies in `outer`, sticking out of no edge by more than `tolerance`.
    inline bool Holds(const Rect& outer, const Rect& inner, float tolerance) {
        return inner.x >= outer.x - tolerance && inner.y >= outer.y - tolerance && inner.x + inner.w <= outer.x + outer.w + tolerance && inner.y + inner.h <= outer.y + outer.h + tolerance;
    }

    /// `Holds` for a view of `width` x `height` with its corner at the origin.
    inline bool InView(const Rect& rect, float width, float height, float tolerance) {
        return Holds(Rect(0.0f, 0.0f, width, height), rect, tolerance);
    }

    /// `rect` grown by `margin` on every side.
    inline Rect Grown(const Rect& rect, float margin) {
        return Rect(rect.x - margin, rect.y - margin, rect.w + 2.0f * margin, rect.h + 2.0f * margin);
    }

    /// Whether a length is within `tolerance` of a whole number of `kGridUnit`.
    inline bool OnGridWithin(float units, float tolerance) {
        constexpr float kStep = static_cast<float>(kGridUnit);
        return std::abs(units - std::round(units / kStep) * kStep) <= tolerance;
    }

}  // namespace BECore::Mahjong::Tests
