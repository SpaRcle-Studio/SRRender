//
// Created by Monika on 06.05.2023.
//

#include <Graphics/Animations/AnimationStateCondition.h>
#include <Graphics/Animations/AnimationState.h>

#include <Codegen/AnimationStateCondition.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationStateCondition::AnimationStateCondition() { }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationStateConditionAnd::~AnimationStateConditionAnd() = default;

    bool AnimationStateConditionAnd::IsSuitable(const StateConditionContext& context) const noexcept {
        for (auto&& pCondition : m_conditions) {
            if (pCondition && !pCondition->IsSuitable(context)) {
                return false;
            }
        }

        return true;
    }

    void AnimationStateConditionAnd::ConsumeTriggers(AnimationParameterValues& parameters) const {
        for (auto&& pCondition : m_conditions) {
            if (pCondition) {
                pCondition->ConsumeTriggers(parameters);
            }
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationStateConditionOr::~AnimationStateConditionOr() = default;

    void AnimationStateConditionOr::ConsumeTriggers(AnimationParameterValues& parameters) const {
        StateConditionContext context;
        context.pParameters = &parameters;

        for (auto&& pCondition : m_conditions) {
            if (pCondition && pCondition->IsSuitable(context)) {
                pCondition->ConsumeTriggers(parameters);
            }
        }
    }

    bool AnimationStateConditionOr::IsSuitable(const StateConditionContext& context) const noexcept {
        for (auto&& pCondition : m_conditions) {
            if (pCondition && pCondition->IsSuitable(context)) {
                return true;
            }
        }

        return false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationStateConditionNot::~AnimationStateConditionNot() = default;

    bool AnimationStateConditionNot::IsSuitable(const StateConditionContext& context) const noexcept {
        if (!m_condition) {
            return false;
        }
        return !m_condition->IsSuitable(context);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationTransitionRuntime::Reset() {
        isActive = false;
        dtCapacity = 0.f;
        dtDuration = -1.f;
        lastSourceProgress = -1.f;
        sourceLoops = 0;
        exitTimeReached = false;
    }

    float_t AnimationTransitionExitTime::GetSourceProgress(const StateConditionContext& context) noexcept {
        if (!context.pStateRuntime || !context.pStateRuntime->IsReady()) {
            return 0.f;
        }
        return SR_CLAMP(context.pStateRuntime->GetProgress(), 0.f, 1.f);
    }

    bool AnimationTransitionExitTime::IsSuitable(const AnimationTransitionRuntime& runtime) const noexcept {
        return !m_hasExitTime || runtime.exitTimeReached;
    }

    float_t AnimationTransitionExitTime::GetBlendDuration(float_t sourceDuration) const noexcept {
        return SR_MAX(m_fixedDuration ? m_duration : m_duration * sourceDuration, 0.f);
    }

    float_t AnimationTransitionExitTime::GetProgress(const AnimationTransitionRuntime& runtime) const noexcept {
        /// переход еще не начинался - целевой стейт не должен вносить вклад
        if (runtime.dtDuration < 0.f) {
            return 0.f;
        }

        /// мгновенный переход без блендинга
        if (runtime.dtDuration <= 0.f) {
            return 1.f;
        }

        return SR_CLAMP(runtime.dtCapacity / runtime.dtDuration, 0.f, 1.f);
    }

    void AnimationTransitionExitTime::Evaluate(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const {
        if (!m_hasExitTime || runtime.exitTimeReached) {
            return;
        }

        /// данные стейта ещё грузятся: он не начал проигрываться
        if (context.pStateRuntime && !context.pStateRuntime->IsReady()) {
            return;
        }

        /// у стейта нет длительности (например, точка входа) - ждать нечего
        if (!context.pStateRuntime || context.pStateRuntime->GetDuration() <= 0.f) {
            runtime.exitTimeReached = true;
            return;
        }

        if (m_exitTime <= 0.f) {
            runtime.exitTimeReached = true;
            return;
        }

        const float_t progress = GetSourceProgress(context);

        /// прогресс неповторяющегося стейта стоит на 1: пересечение и зацикливание не наступят
        if (!context.pStateRuntime->IsLooping()) {
            runtime.exitTimeReached = progress >= SR_MIN(m_exitTime, 1.f);
            runtime.lastSourceProgress = progress;
            return;
        }

        /// первый кадр наблюдения - запоминаем, с какого места играет стейт, и ждем пересечения exitTime
        if (runtime.lastSourceProgress < 0.f) SR_UNLIKELY_ATTRIBUTE {
            runtime.lastSourceProgress = progress;
            return;
        }

        /// прогресс откатился назад - значит стейт зациклился, то есть доиграл до конца
        const bool looped = progress + static_cast<float_t>(SR_EPSILON) < runtime.lastSourceProgress;
        if (looped) {
            ++runtime.sourceLoops;
        }

        if (m_exitTime > 1.f) {
            /// exitTime больше единицы - стейт должен проиграться несколько раз
            runtime.exitTimeReached = static_cast<float_t>(runtime.sourceLoops) + progress >= m_exitTime;
        }
        else {
            /// стейт должен именно пересечь exitTime, а не просто оказаться за ним в момент входа в стейт,
            /// иначе переход сработает мгновенно, если стейт был начат не с нуля
            runtime.exitTimeReached = runtime.lastSourceProgress < m_exitTime && (looped || progress >= m_exitTime);
        }

        runtime.lastSourceProgress = progress;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    bool AnimationStateConditionBool::IsSuitable(const StateConditionContext& context) const noexcept {
        if (!context.pParameters) {
            return false;
        }
        auto&& value = context.pParameters->GetBool(m_variableName);
        return value.has_value() && m_value == value.value();
    }

    bool AnimationStateConditionFloat::IsSuitable(const StateConditionContext& context) const noexcept {
        if (!context.pParameters) {
            return false;
        }

        auto&& value = context.pParameters->GetFloat(m_variableName);
        if (!value) {
            return false;
        }

        switch (m_comparison) {
            case CompareType::Equal:
                return SR_MATH_NS::IsEquals(value.value(), m_value);
            case CompareType::NotEqual:
                return !SR_MATH_NS::IsEquals(value.value(), m_value);
            case CompareType::Less:
                return value.value() < m_value;
            case CompareType::LessOrEqual:
                return value.value() <= m_value;
            case CompareType::Greater:
                return value.value() > m_value;
            case CompareType::GreaterOrEqual:
                return value.value() >= m_value;
            default:
                SRHaltOnce("AnimationStateConditionFloat::IsSuitable() : unknown comparison type!");
                return false;
        }
    }

    bool AnimationStateConditionInt::IsSuitable(const StateConditionContext& context) const noexcept {
        if (!context.pParameters) {
            return false;
        }

        auto&& value = context.pParameters->GetInt(m_variableName);
        if (!value) {
            return false;
        }

        switch (m_comparison) {
            case CompareType::Equal:
                return value.value() == m_value;
            case CompareType::NotEqual:
                return value.value() != m_value;
            case CompareType::Less:
                return value.value() < m_value;
            case CompareType::LessOrEqual:
                return value.value() <= m_value;
            case CompareType::Greater:
                return value.value() > m_value;
            case CompareType::GreaterOrEqual:
                return value.value() >= m_value;
            default:
                SRHaltOnce("AnimationStateConditionInt::IsSuitable() : unknown comparison type!");
                return false;
        }
    }

    bool AnimationStateConditionTrigger::IsSuitable(const StateConditionContext& context) const noexcept {
        if (!context.pParameters) {
            return false;
        }

        auto&& value = context.pParameters->GetBool(m_variableName);
        return value.has_value() && value.value();
    }

    void AnimationStateConditionTrigger::ConsumeTriggers(AnimationParameterValues& parameters) const {
        parameters.ResetTrigger(m_variableName);
    }
}
