//
// Created by Monika on 06.05.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATECONDITION_H
#define SR_ENGINE_ANIMATIONSTATECONDITION_H

#include <Graphics/Animations/AnimationContext.h>
#include <Graphics/Animations/AnimationParameters.h>
#include <Graphics/Animations/AnimationProgramRuntime.h>

namespace SR_ANIMATIONS_NS {
    SR_ENUM_NS_CLASS_T(CompareType, uint8_t,
        Equal,
        NotEqual,
        Less,
        LessOrEqual,
        Greater,
        GreaterOrEqual
    );

    class AnimationStateTransition;

    /// Условие вычисляется заново при каждом вызове и не хранит состояния: одно определение
    /// перехода разделяют все экземпляры графа
    /// @abstract @dontScript
    class SR_GRAPHICS_DLL_API AnimationStateCondition : public SR_UTILS_NS::Serializable, public SR_HTYPES_NS::RefObject<AnimationStateCondition> {
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationStateCondition>;

    public:
        AnimationStateCondition();

    public:
        SR_NODISCARD virtual bool IsSuitable(const StateConditionContext& context) const noexcept { return false; }
        /// Сбрасывает триггеры, которые проверяет условие: вызывается при начале перехода
        virtual void ConsumeTriggers(AnimationParameterValues& parameters) const { }

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateConditionTrue : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override { return true; }

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateConditionAnd : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        ~AnimationStateConditionAnd() override;

    public:
        void AddCondition(const AnimationStateCondition::Ptr& pCondition) { m_conditions.emplace_back(pCondition); }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;
        void ConsumeTriggers(AnimationParameterValues& parameters) const override;

    protected:
        /// @property @notNull
        SR_UTILS_NS::Vector<AnimationStateCondition::Ptr> m_conditions;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateConditionOr : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        ~AnimationStateConditionOr() override;

    public:
        void AddCondition(const AnimationStateCondition::Ptr& pCondition) { m_conditions.emplace_back(pCondition); }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;
        /// Сбрасывает триггеры только выполненных веток
        void ConsumeTriggers(AnimationParameterValues& parameters) const override;

    protected:
        /// @property @notNull
        SR_UTILS_NS::Vector<AnimationStateCondition::Ptr> m_conditions;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateConditionNot : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        ~AnimationStateConditionNot() override;

    public:
        void SetCondition(const AnimationStateCondition::Ptr& pCondition) { m_condition = pCondition; }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;

    protected:
        /// @property @notNull
        AnimationStateCondition::Ptr m_condition;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// Состояние перехода в экземпляре графа
    struct SR_GRAPHICS_DLL_API AnimationTransitionRuntime {
        void Reset();

        /// переход сейчас выполняется; время и длительность ведёт машина, они здесь для отображения
        bool isActive = false;
        /// накопленное время блендинга в секундах
        float_t dtCapacity = 0.f;
        /// длительность блендинга в секундах, фиксируется в момент начала перехода; -1 - переход ещё не начался
        float_t dtDuration = -1.f;
        /// прогресс исходного стейта на прошлом кадре, ловит пересечение exitTime и зацикливание; -1 - ещё не опрашивался
        float_t lastSourceProgress = -1.f;
        uint32_t sourceLoops = 0;
        bool exitTimeReached = false;

        /// граф правила перехода в этом экземпляре; создаётся при первой проверке
        SR_UTILS_NS::RawPointerHolder<AnimationNestedGraphRuntime> pRule;
        /// результат правила за кадр ruleFrame: переход проверяется несколько раз за кадр при прерываниях
        bool isRuleSuitable = false;
        uint64_t ruleFrame = SR_UINT64_MAX;
    };

    /**
        Работает по аналогии с Unity.

        exitTime измеряется в нормализованном времени исходного стейта (0..1, значения больше 1
        означают проигрывание нескольких циклов). Переход не может начаться, пока исходный стейт
        не проиграется до exitTime. Если hasExitTime = false, то переход начнется сразу же,
        как только выполнятся условия.

        duration - длительность блендинга: в секундах при fixedDuration, иначе в долях от длительности
        исходного стейта. Если duration = 0, то переход происходит мгновенно, без блендинга.
    */
    class SR_GRAPHICS_DLL_API AnimationTransitionExitTime : public SR_UTILS_NS::Serializable {
        SR_CLASS()
    public:
        /// Достигнуто ли время выхода, то есть можно ли начинать переход.
        SR_NODISCARD bool IsSuitable(const AnimationTransitionRuntime& runtime) const noexcept;

        /// Прогресс блендинга (0 - полностью исходный стейт, 1 - полностью целевой).
        SR_NODISCARD float_t GetProgress(const AnimationTransitionRuntime& runtime) const noexcept;
        /// Длительность блендинга в секундах для исходного стейта с длительностью sourceDuration
        SR_NODISCARD float_t GetBlendDuration(float_t sourceDuration) const noexcept;

        SR_NODISCARD bool HasExitTime() const noexcept { return m_hasExitTime; }

        void SetExitTime(float_t exitTime) noexcept { m_exitTime = exitTime; }
        void SetHasExitTime(bool hasExitTime) noexcept { m_hasExitTime = hasExitTime; }
        void SetDuration(float_t duration) noexcept { m_duration = duration; }
        void SetFixedDuration(bool fixedDuration) noexcept { m_fixedDuration = fixedDuration; }

        /// Вызывается каждый кадр, пока переход еще не начался. Следит за проигрыванием исходного стейта.
        void Evaluate(const StateConditionContext& context, AnimationTransitionRuntime& runtime) const;

    private:
        SR_NODISCARD static float_t GetSourceProgress(const StateConditionContext& context) noexcept;

    protected:
        /// @property
        float_t m_duration = 0.25f;
        /// @property @tooltip(Длительность в секундах, а не в долях длительности исходного стейта)
        bool m_fixedDuration = false;
        /// @property
        float_t m_exitTime = 0.75f;
        /// @property
        bool m_hasExitTime = true;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationStateConditionBool : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        void SetVariable(SR_UTILS_NS::StringAtom name, bool value) {
            m_variableName = name;
            m_value = value;
        }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_variableName;
        /// @property
        bool m_value = false;

    };

    class SR_GRAPHICS_DLL_API AnimationStateConditionFloat : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        void SetVariable(SR_UTILS_NS::StringAtom name, float_t value, CompareType comparison) {
            m_variableName = name;
            m_value = value;
            m_comparison = comparison;
        }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_variableName;
        /// @property
        float_t m_value = 0.f;
        /// @property
        CompareType m_comparison = CompareType::Equal;

    };

    class SR_GRAPHICS_DLL_API AnimationStateConditionInt : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        void SetVariable(SR_UTILS_NS::StringAtom name, int32_t value, CompareType comparison) {
            m_variableName = name;
            m_value = value;
            m_comparison = comparison;
        }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_variableName;
        /// @property
        int32_t m_value = 0;
        /// @property
        CompareType m_comparison = CompareType::Equal;

    };

    /// Выполнено, пока триггер взведён; начатый переход его сбрасывает
    class SR_GRAPHICS_DLL_API AnimationStateConditionTrigger : public AnimationStateCondition {
        SR_CLASS()
        using Super = AnimationStateCondition;
    public:
        void SetVariable(SR_UTILS_NS::StringAtom name) { m_variableName = name; }

        SR_NODISCARD bool IsSuitable(const StateConditionContext& context) const noexcept override;
        void ConsumeTriggers(AnimationParameterValues& parameters) const override;

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_variableName;

    };
}

#endif //SR_ENGINE_ANIMATIONSTATECONDITION_H
