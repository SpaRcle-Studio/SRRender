//
// Created by Monika on 21.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_MOTION_VECTORS_PASS_H
#define SR_ENGINE_GRAPHICS_MOTION_VECTORS_PASS_H

#include <Graphics/Pass/PostProcessPass.h>

namespace SR_GRAPH_NS {
    /// Экранное смещение каждого пикселя к его положению в прошлом кадре (uv прошлого кадра - uv текущего):
    /// вектор объекта из слоя 4 G-buffer, где его нет - по позиции G-buffer и камере прошлого кадра (Camera::UpdateMotionHistory).
    class MotionVectorsPass : public PostProcessPass {
        SR_CLASS()
        using Super = PostProcessPass;
    public:
        using Ptr = SR_HTYPES_NS::Ref<MotionVectorsPass>;

    public:
        bool Init() override;

    protected:
        void UseSharedUniforms(SR_GTYPES_NS::Shader& shader) override;

    };
}

#endif //SR_ENGINE_GRAPHICS_MOTION_VECTORS_PASS_H
