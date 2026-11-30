#pragma once

#include <BECore/RefCounted/IntrusivePtr.h>
#include <BECore/Types/Types.h>
#include <BECore/UI/UICanvasComponent.h>

namespace BECore {

    class Scene;
    class SceneNode;

}  // namespace BECore

namespace BECore::Mahjong {

    /**
     * @brief Keeps the `minScale` of every `Screen` canvas of a scene at `CanvasFloor` of the floor its file wrote (`Table/TouchRegime.h`).
     *
     * The canvases and their floors are taken at the first `Apply`, before any write, so a floor is never multiplied twice and density 1
     * gives the file's back. A canvas added to the scene after that keeps its file's floor.
     */
    class CanvasTouchFloor {
    public:
        /// Call before the canvases of @p scene draw. Writes only when the density moved, and allocates only at the first call.
        void Apply(Scene& scene, float pixelDensity);

        /// The `minScale` the file of @p canvas wrote; the field itself for a canvas that was not taken.
        [[nodiscard]] float FileFloorOf(const UICanvasComponent& canvas) const;

    private:
        struct Taken {
            IntrusivePtr<UICanvasComponent> canvas;
            float fileFloor = 0.0f;
        };

        void Take(const SceneNode& node);

        Vector<Taken> _canvases;
        Optional<float> _density;  // the one the floors are made for; none before the first `Apply`
    };

}  // namespace BECore::Mahjong
