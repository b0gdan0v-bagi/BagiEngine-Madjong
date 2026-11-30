#include "CanvasTouchFloor.h"

#include <BECore/Scene/Scene.h>
#include <BECore/Scene/SceneNode.h>
#include <Mahjong/Table/TouchRegime.h>

namespace BECore::Mahjong {

    void CanvasTouchFloor::Apply(Scene& scene, float pixelDensity) {
        if (_density == pixelDensity) {
            return;
        }
        if (!_density) {
            Take(scene.GetRootNode());
        }
        _density = pixelDensity;
        for (const Taken& taken : _canvases) {
            taken.canvas->_minScale = CanvasFloor(taken.fileFloor, pixelDensity);
        }
    }

    float CanvasTouchFloor::FileFloorOf(const UICanvasComponent& canvas) const {
        for (const Taken& taken : _canvases) {
            if (taken.canvas.Get() == &canvas) {
                return taken.fileFloor;
            }
        }
        return canvas._minScale;
    }

    void CanvasTouchFloor::Take(const SceneNode& node) {
        const IntrusivePtr<UICanvasComponent> canvas = node.GetComponent<UICanvasComponent>();
        if (canvas && canvas->_space == CanvasSpace::Screen) {
            _canvases.push_back({canvas, canvas->_minScale});
        }
        for (const auto& child : node.GetChildren()) {
            Take(*child);
        }
    }

}  // namespace BECore::Mahjong
