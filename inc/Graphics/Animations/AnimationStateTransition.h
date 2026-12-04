//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATETRANSITION_H
#define SR_ENGINE_ANIMATIONSTATETRANSITION_H

#include <Graphics/Animations/AnimationStateCondition.h>

#include <Utils/Flux/Graph/FluxGraph.h>

namespace SR_ANIMATIONS_NS {
    class AnimationState;
    class AnimationStateMachine;

    /// Чьи переходы могут прервать начатый переход: исходного стейта (Current), целевого (Next) или обоих в заданном порядке
    SR_ENUM_NS_CLASS_T(AnimationInterruptionSource, uint8_t,
        None,
        Current,
        Next,
        CurrentThenNext,
        NextThenCurrent
    );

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
        /// Вызывается в момент начала перехода
        void ConsumeTriggers(AnimationParameterValues& parameters) const;
        SR_NODISCARD float_t GetProgress(const AnimationTransitionRuntime& runtime) const noexcept;

        /// Вызывается каждый кадр, пока переход не начался: следит за exit time исходного стейта
        void Evaluate(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const;

        void SetTargetIndex(int32_t index) { m_targetIndex = index; }
        SR_NODISCARD int32_t GetTargetIndex() const noexcept { return m_targetIndex; }

        void ResetCondition() { m_condition.Reset(); }
        void SetCondition(const AnimationStateCondition::Ptr& pCondition) { m_condition = pCondition; }

        /// Граф правила: переход возможен, только если и условие, и правило выполнены. nullptr - правила нет
        SR_NODISCARD SR_FLUX_NS::FluxGraph* GetRuleGraph() const noexcept { return const_cast<SR_FLUX_NS::FluxGraph*>(m_ruleGraph.Get()); }
        /// Граф с узлом Transition Result
        void CreateRuleGraph();
        void RemoveRuleGraph() { m_ruleGraph.Reset(); }

        SR_NODISCARD AnimationTransitionExitTime& GetExitTime() noexcept { return m_exitTime; }
        SR_NODISCARD const AnimationTransitionExitTime& GetExitTime() const noexcept { return m_exitTime; }

        SR_NODISCARD float_t GetOffset() const noexcept { return m_offset; }
        SR_NODISCARD AnimationInterruptionSource GetInterruptionSource() const noexcept { return m_interruptionSource; }
        SR_NODISCARD bool IsOrderedInterruption() const noexcept { return m_orderedInterruption; }
        SR_NODISCARD bool CanTransitionToSelf() const noexcept { return m_canTransitionToSelf; }

        void SetOffset(float_t offset) noexcept { m_offset = offset; }
        void SetInterruptionSource(AnimationInterruptionSource source) noexcept { m_interruptionSource = source; }
        void SetOrderedInterruption(bool ordered) noexcept { m_orderedInterruption = ordered; }
        void SetCanTransitionToSelf(bool value) noexcept { m_canTransitionToSelf = value; }

    private:
        SR_NODISCARD bool EvaluateRule(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const;

    protected:
        /// @property @hidden
        int32_t m_targetIndex = -1;
        /// @property
        AnimationStateCondition::Ptr m_condition;
        /// @property
        AnimationTransitionExitTime m_exitTime;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Нормализованное время, с которого начинает целевой стейт)
        float_t m_offset = 0.f;
        /// @property
        AnimationInterruptionSource m_interruptionSource = AnimationInterruptionSource::None;
        /// @property @tooltip(Прервать переход могут только переходы исходного стейта с более высоким приоритетом - выше в списке)
        bool m_orderedInterruption = true;
        /// @property @tooltip(Только для переходов Any State: можно ли перейти в уже текущий стейт)
        bool m_canTransitionToSelf = true;
        /// @property @hidden
        SR_FLUX_NS::FluxGraph::Ptr m_ruleGraph;

        mutable AnimationProgramCache m_ruleProgram = AnimationProgramCache(AnimationProgramKind::Rule);

    };
}

#endif //SR_ENGINE_ANIMATIONSTATETRANSITION_H
