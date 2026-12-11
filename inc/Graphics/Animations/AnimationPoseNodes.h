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
    /// @category(Pose)
    class SR_GRAPHICS_DLL_API AnimationOutputNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Output Pose"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

    };

    /// Результат правила перехода. В графе правила ровно один такой узел; неподключенный вход - переход запрещён
    /// @category(Rules)
    class SR_GRAPHICS_DLL_API AnimationTransitionResultNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Transition Result"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override { }

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// @category(Pose)
    class SR_GRAPHICS_DLL_API AnimationReferencePoseNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Reference Pose"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override { return true; }

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationClipPlayerRuntime final : public AnimationNodeRuntime {
    public:
        void Reset() override { playback.Reset(); }

    public:
        AnimationClipStateRuntime playback;
        /// вес узла в фазе обновления этого кадра
        float_t weight = 0.f;

    };

    /// @category(Pose)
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
        /// @property @tooltip(Узлы одной группы играют со временем узла с наибольшим весом: по меткам синхронизации клипов, без меток - по нормализованному времени. События клипа даёт только он)
        SR_UTILS_NS::StringAtom m_syncGroup;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// Смешивание двух поз по Alpha: 0 - только A, 1 - только B
    /// @category(Blends)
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

    class SR_GRAPHICS_DLL_API AnimationBlendListRuntime final : public AnimationNodeRuntime {
    public:
        void Reset() override { isInitialized = false; }

    public:
        SR_UTILS_NS::Vector<float_t> weights;
        bool isInitialized = false;

    };

    /// Выбор одной из поз по значению пина 0 с плавным переходом за Blend Time. Позы - пины 1..N,
    /// невыбранные входы обновляются с весом 0. Вес выбранной позы растёт линейно за Blend Time,
    /// остальные уменьшаются пропорционально своим весам
    /// @abstract
    class SR_GRAPHICS_DLL_API AnimationBlendListNode : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        void SetBlendTime(float_t blendTime) noexcept { m_blendTime = blendTime; }

    protected:
        SR_NODISCARD virtual uint32_t GetPoseCount() const { return 0; }
        SR_NODISCARD virtual uint32_t GetActiveIndex(const AnimationNodeContext& context) const { return 0; }

    private:
        /// @property @drag(0.01f) @range(0.f, 10.f) @tooltip(Длительность перехода между позами в секундах)
        float_t m_blendTime = 0.2f;

    };

    /// Пин 0 - условие, пин 1 - поза при true, пин 2 - поза при false
    /// @category(Blends)
    class SR_GRAPHICS_DLL_API AnimationBlendByBoolNode final : public AnimationBlendListNode {
        SR_CLASS()
        using Super = AnimationBlendListNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Blend by Bool"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

    protected:
        SR_NODISCARD uint32_t GetPoseCount() const override { return 2; }
        SR_NODISCARD uint32_t GetActiveIndex(const AnimationNodeContext& context) const override;

    };

    /// Пин 0 - индекс позы (ограничивается числом поз), пины 1..N - позы
    /// @category(Blends)
    class SR_GRAPHICS_DLL_API AnimationBlendByIntNode final : public AnimationBlendListNode {
        SR_CLASS()
        using Super = AnimationBlendListNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Blend by Int"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        void SetPoseCount(uint32_t count) noexcept { m_poseCount = count; }

    protected:
        SR_NODISCARD uint32_t GetPoseCount() const override { return m_poseCount; }
        SR_NODISCARD uint32_t GetActiveIndex(const AnimationNodeContext& context) const override;

    private:
        /// @property @range(1, 16) @onChanged(MarkGraphDirty)
        uint32_t m_poseCount = 2;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateMachineNodeRuntime final : public AnimationNodeRuntime {
    public:
        void Reset() override;

    public:
        AnimationStateMachineRuntime::Ptr machine;
        /// вес узла в фазе обновления этого кадра, отдаётся стейтам и в фазе позы
        float_t weight = 1.f;

    };

    /// Стейт-машина как узел графа позы
    /// @category(Pose)
    class SR_GRAPHICS_DLL_API AnimationStateMachineNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        AnimationStateMachineNode();
        ~AnimationStateMachineNode() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;

        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override;
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Prepare(const UpdateContext& context) const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        SR_NODISCARD const AnimationStateMachine::Ptr& GetMachine() const noexcept { return m_stateMachine; }
        void SetMachine(const AnimationStateMachine::Ptr& pMachine);

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_name;
        /// @property @notNull @dontInitNull @hidden
        AnimationStateMachine::Ptr m_stateMachine;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_POSE_NODES_H
