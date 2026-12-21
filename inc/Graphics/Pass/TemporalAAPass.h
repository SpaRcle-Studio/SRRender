//
// Created by Monika on 22.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_TEMPORAL_AA_PASS_H
#define SR_ENGINE_GRAPHICS_TEMPORAL_AA_PASS_H

#include <Graphics/Pass/PostProcessPass.h>

namespace SR_GRAPH_NS {
    SR_ENUM_NS_CLASS_T(TemporalAAPassStage, uint8_t,
        Resolve,
        CopyHistory
    );

    /// Временное сглаживание (TAA/taa.srsl). Resolve смешивает собранный кадр SceneColor с историей прошлых кадров,
    /// перепроецированной по векторам движения и ограниченной разбросом цветов соседей. CopyHistory переносит
    /// результат в буфер истории: проход не может читать изображение, в которое пишет.
    class TemporalAAPass : public PostProcessPass {
        SR_CLASS()
        using Super = PostProcessPass;
    public:
        using Ptr = SR_HTYPES_NS::Ref<TemporalAAPass>;

    public:
        bool Init() override;
        void OnResize(const SR_MATH_NS::UVector2& size) override;

    protected:
        void UseSharedUniforms(SR_GTYPES_NS::Shader& shader) override;

    public:
        /// @property
        TemporalAAPassStage stage = TemporalAAPassStage::Resolve;
        /// @property @tooltip(Доля текущего кадра в покое: меньше - глаже, но дольше сходится)
        float_t currentFrameWeight = 0.08f;
        /// @property @tooltip(Доля текущего кадра при быстром движении: больше - меньше шлейфов)
        float_t movingFrameWeight = 0.25f;
        /// @property @tooltip(Смещение пикселя за кадр, при котором доля текущего кадра максимальна)
        float_t movingPixels = 16.f;
        /// @property @tooltip(Насколько покрытие полупрозрачных объектов поднимает долю текущего кадра)
        float_t reactiveWeight = 0.9f;
        /// @property @tooltip(Ширина допустимого разброса истории в среднеквадратичных отклонениях цветов соседей)
        float_t varianceClipGamma = 1.25f;

    private:
        /// После ресайза и при создании буфер истории не содержит прошлых кадров
        uint32_t m_resetFrames = 2;
    };
}

#endif //SR_ENGINE_GRAPHICS_TEMPORAL_AA_PASS_H
