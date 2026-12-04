//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODES_H
#define SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODES_H

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationState.h>
#include <Graphics/Animations/AnimationStateMachine.h>

#include <Utils/Resources/AssetSlot.h>

namespace SR_ANIMATIONS_NS {
    /// Поза, которую граф отдаёт скелету. В графе ровно один такой узел
    class SR_GRAPHICS_DLL_API AnimationOutputNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Output Pose"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationClipPlayerRuntime final : public AnimationNodeRuntime {
    public:
        AnimationClipStateRuntime playback;

    };

    class SR_GRAPHICS_DLL_API AnimationClipPlayerNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        AnimationClipPlayerNode();

    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Clip Player"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Prepare(const UpdateContext& context) const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        void SetClip(const SR_UTILS_NS::AssetSlot& source);
        SR_NODISCARD const SR_UTILS_NS::AssetSlot& GetClipSlot() const noexcept { return m_clip; }

    private:
        SR_NODISCARD float_t GetSpeed(const AnimationNodeContext& context) const;

    private:
        /// @property
        SR_UTILS_NS::AssetSlot m_clip;
        /// @property @drag(0.01f) @tooltip(Множитель скорости клипа; пин Play Rate умножается на него)
        float_t m_speed = 1.f;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Нормализованное время, с которого клип начинает)
        float_t m_startPosition = 0.f;
        /// @property
        AnimationStateLoopMode m_loopMode = AnimationStateLoopMode::FromClip;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// Смешивание двух поз по Alpha: 0 - только A, 1 - только B
    class SR_GRAPHICS_DLL_API AnimationBlendNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Blend"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        void SetAlpha(float_t alpha) noexcept { m_alpha = alpha; }
        SR_NODISCARD float_t GetAlpha() const noexcept { return m_alpha; }

    private:
        SR_NODISCARD float_t GetAlpha(const AnimationNodeContext& context) const;

    private:
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Используется, если пин Alpha не подключен)
        float_t m_alpha = 0.5f;
        /// @property
        QuaternionBlendMode m_blendMode = QuaternionBlendMode::Nlerp;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateMachineNodeRuntime final : public AnimationNodeRuntime {
    public:
        AnimationStateMachineRuntime::Ptr machine;

    };

    /// Стейт-машина как узел графа позы. Машина редактируется в AnimatorEditor
    class SR_GRAPHICS_DLL_API AnimationStateMachineNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        AnimationStateMachineNode();
        ~AnimationStateMachineNode() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;

        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "State Machine"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Prepare(const UpdateContext& context) const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        SR_NODISCARD const AnimationStateMachine::Ptr& GetMachine() const noexcept { return m_stateMachine; }
        void SetMachine(const AnimationStateMachine::Ptr& pMachine);

    private:
        /// @property @notNull @dontInitNull @hidden
        AnimationStateMachine::Ptr m_stateMachine;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODES_H
