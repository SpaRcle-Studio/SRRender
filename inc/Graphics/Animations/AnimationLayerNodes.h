//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_LAYER_NODES_H
#define SR_ENGINE_GRAPHICS_ANIMATION_LAYER_NODES_H

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationBoneMask.h>

namespace SR_ANIMATIONS_NS {
    class SR_GRAPHICS_DLL_API AnimationLayeredBlendRuntime final : public AnimationNodeRuntime {
    public:
        SR_UTILS_NS::Vector<AnimationBoneMaskCache> masks;

    };

    /// Пин 0 - базовая поза, пины 1..N - позы слоёв, пины N+1..2N - веса слоёв. Слой смешивается
    /// поверх предыдущих в локальном пространстве костей своей маски
    /// @category(Blends)
    class SR_GRAPHICS_DLL_API AnimationLayeredBlendNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Layered Blend per Bone"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        SR_NODISCARD SR_UTILS_NS::Vector<AnimationBoneMask>& GetLayers() noexcept { return m_layers; }

    private:
        SR_NODISCARD float_t GetLayerWeight(const AnimationNodeContext& context, uint32_t layer) const;

    private:
        /// @property @onChanged(MarkGraphDirty) @tooltip(Маска костей каждого слоя; пустая маска - все кости)
        SR_UTILS_NS::Vector<AnimationBoneMask> m_layers;
        /// @property
        QuaternionBlendMode m_blendMode = QuaternionBlendMode::Nlerp;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// Разница позы Target относительно Base; Base не подключен - относительно reference pose
    /// @category(Additive)
    class SR_GRAPHICS_DLL_API AnimationMakeAdditiveNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Make Additive"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

    };

    /// Пин 0 - базовая поза, пин 1 - additive-поза из Make Additive, пин 2 - Alpha
    /// @category(Additive)
    class SR_GRAPHICS_DLL_API AnimationApplyAdditiveNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Apply Additive"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        void SetAlpha(float_t alpha) noexcept { m_alpha = alpha; }

    private:
        SR_NODISCARD float_t GetAlpha(const AnimationNodeContext& context) const;

    private:
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Используется, если пин Alpha не подключен)
        float_t m_alpha = 1.f;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_LAYER_NODES_H
