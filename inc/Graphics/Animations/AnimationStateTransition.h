//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATETRANSITION_H
#define SR_ENGINE_ANIMATIONSTATETRANSITION_H

#include <Graphics/Animations/AnimationStateCondition.h>

namespace SR_ANIMATIONS_NS {
    class AnimationState;
    class AnimationStateMachine;

    /// @dontScript
    class SR_GRAPHICS_DLL_API AnimationStateTransition : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<AnimationStateTransition> {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationStateTransition>;

    public:
        AnimationStateTransition();
        ~AnimationStateTransition() override;

    public:
        SR_NODISCARD bool IsSuitable(const StateConditionContext& context, const AnimationTransitionRuntime& runtime) const noexcept;
        SR_NODISCARD bool IsFinished(const AnimationTransitionRuntime& runtime) const noexcept;
        SR_NODISCARD float_t GetProgress(const AnimationTransitionRuntime& runtime) const noexcept;

        void Evaluate(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const;
        void Update(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const;

        void SetTargetIndex(int32_t index) { m_targetIndex = index; }
        SR_NODISCARD int32_t GetTargetIndex() const noexcept { return m_targetIndex; }

        void ResetCondition() { m_condition.Reset(); }
        void SetCondition(const AnimationStateCondition::Ptr& pCondition) { m_condition = pCondition; }

        SR_NODISCARD AnimationTransitionExitTime& GetExitTime() noexcept { return m_exitTime; }

    protected:
        /// @property @hidden
        int32_t m_targetIndex = -1;
        /// @property
        AnimationStateCondition::Ptr m_condition;
        /// @property
        AnimationTransitionExitTime m_exitTime;

    };
}

#endif //SR_ENGINE_ANIMATIONSTATETRANSITION_H
