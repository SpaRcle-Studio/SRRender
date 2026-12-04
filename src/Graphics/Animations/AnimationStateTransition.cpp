//
// Created by Monika on 06.05.2023.
//

#include <Graphics/Animations/AnimationStateTransition.h>
#include <Graphics/Animations/AnimationState.h>
#include <Graphics/Animations/AnimationPoseNodes.h>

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

        if (m_ruleGraph && !runtime.isRuleSuitable) {
            return false;
        }

        return m_exitTime.IsSuitable(runtime);
    }

    float_t AnimationStateTransition::GetProgress(const AnimationTransitionRuntime& runtime) const noexcept {
        return m_exitTime.GetProgress(runtime);
    }

    void AnimationStateTransition::Evaluate(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const {
        m_exitTime.Evaluate(context, runtime);

        if (m_ruleGraph) {
            runtime.isRuleSuitable = EvaluateRule(context, runtime);
        }
    }

    bool AnimationStateTransition::EvaluateRule(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const {
        if (!context.pUpdate) {
            return false;
        }

        if (runtime.ruleFrame == context.pUpdate->frame) {
            return runtime.isRuleSuitable;
        }
        runtime.ruleFrame = context.pUpdate->frame;

        if (!runtime.pRule) {
            runtime.pRule = new AnimationNestedGraphRuntime();
        }

        auto&& pProgram = runtime.pRule->Sync(m_ruleProgram, m_ruleGraph.Get(), *context.pUpdate);
        if (!pProgram) {
            return false;
        }

        pProgram->EvaluateValues(*context.pUpdate);

        auto&& result = pProgram->GetProgram()->GetNodes()[pProgram->GetProgram()->GetOutput()];
        const uint32_t slot = result.inputs.empty() ? SR_ID_INVALID : result.inputs.front().value;
        return slot != SR_ID_INVALID && !SR_EQUALS(pProgram->GetValue(slot), 0.f);
    }

    void AnimationStateTransition::CreateRuleGraph() {
        m_ruleGraph = new SR_FLUX_NS::FluxGraph();
        m_ruleGraph->SetDomain(SR_FLUX_NS::FluxGraphDomain::Animation);

        SR_FLUX_NS::FluxGraphNode result;
        result.SetType(SR_FLUX_NS::FluxGraphNodeType::Native);
        result.SetNative(new AnimationTransitionResultNode());
        result.SetPosition(SR_MATH_NS::FVector2(300.f, 0.f));
        SR_MAYBE_UNUSED const uint32_t resultId = m_ruleGraph->AddNode(result);
    }
}
