//
// Created by Monika on 22.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_UPSCALER_PASS_H
#define SR_ENGINE_GRAPHICS_UPSCALER_PASS_H

#include <Graphics/Pass/BasePass.h>

namespace SR_GRAPH_NS {
    /// Временной апскейлер (Pipeline::AllocateUpscaler): сглаживание с апскейлом собранного HDR-кадра из разрешения
    /// сцены в разрешение вывода. Стоит вне render pass: делит закешированный командный буфер, сам вызов пишется
    /// каждый кадр (Pipeline::DispatchUpscaler).
    class UpscalerPass : public BasePass {
        SR_CLASS()
        using Super = BasePass;
    public:
        using Ptr = SR_HTYPES_NS::Ref<UpscalerPass>;

    public:
        bool Init() override;
        void DeInit() override;

        bool HasPreRender() const noexcept override { return false; }
        bool HasPostRender() const noexcept override { return false; }
        bool HasGpuZone() const noexcept override { return false; }

        bool Render() override;
        void Update() override;
        void OnResize(const SR_MATH_NS::UVector2& size) override;

    public:
        /// @property
        SR_UTILS_NS::StringAtom colorFrameBuffer;
        /// @property
        SR_UTILS_NS::StringAtom depthFrameBuffer;
        /// @property
        SR_UTILS_NS::StringAtom motionVectorsFrameBuffer;
        /// @property
        SR_UTILS_NS::StringAtom outputFrameBuffer;
        /// @property @range(0.f, 1.f) @tooltip(Дополнительная резкость после апскейла, 0 - выключена)
        float_t sharpness = 0.f;

    private:
        int32_t m_upscalerId = SR_ID_INVALID;
        /// После ресайза и при создании прошлые кадры не совпадают с буферами
        uint32_t m_resetFrames = 2;

    };
}

#endif //SR_ENGINE_GRAPHICS_UPSCALER_PASS_H
