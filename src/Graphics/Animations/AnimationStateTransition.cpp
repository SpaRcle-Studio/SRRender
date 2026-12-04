//
// Created by Monika on 06.05.2023.
//

#include <Graphics/Animations/AnimationStateTransition.h>
#include <Graphics/Animations/AnimationState.h>

#include <Codegen/AnimationStateTransition.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationStateTransition::AnimationStateTransition() { }

    AnimationStateTransition::~AnimationStateTransition() = default;

    void AnimationStateTransition::ConsumeTriggers(AnimationParameterValues& parameters) const {
        if (m_condition) {
            m_condition->ConsumeTriggers(parameters);
        }
    }

    bool AnimationStateTransition::IsSuitable(const StateConditionContext& context, const AnimationTransitionRuntime& runtime) const noexcept {
        if (m_condition && !m_condition->IsSuitable(context)) {
            return false;
        }

        return m_exitTime.IsSuitable(runtime);
    }

    float_t AnimationStateTransition::GetProgress(const AnimationTransitionRuntime& runtime) const noexcept {
        return m_exitTime.GetProgress(runtime);
    }

    void AnimationStateTransition::Evaluate(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const {
        m_exitTime.Evaluate(context, runtime);
    }
}
