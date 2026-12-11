//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATEMACHINE_H
#define SR_ENGINE_ANIMATIONSTATEMACHINE_H

#include <Graphics/Animations/AnimationState.h>
#include <Graphics/Animations/AnimationParameters.h>
#include <Graphics/Animations/AnimationPose.h>

namespace SR_FLUX_NS {
    class FluxNativeNode;
}

namespace SR_ANIMATIONS_NS {
    class AnimationGraph;

    SR_ENUM_NS_CLASS_T(AnimationStateEventType, uint8_t,
        Enter,
        Exit
    );

    /// Вход в стейт - в момент начала перехода в него, выход - по завершении перехода из него
    struct AnimationStateEvent {
        AnimationStateEventType type = AnimationStateEventType::Enter;
        SR_UTILS_NS::StringAtom stateName;
    };

    /// Состояние стейт-машины в экземпляре графа. Массивы states и transitions выровнены по индексам
    /// стейтов и переходов определения и пересоздаются при изменении его структуры
    struct SR_GRAPHICS_DLL_API AnimationStateMachineRuntime : public SR_UTILS_NS::NonCopyable {
        using Ptr = SR_UTILS_NS::RawPointerHolder<AnimationStateMachineRuntime>;

        ~AnimationStateMachineRuntime() override = default;

        SR_NODISCARD bool HasTransition() const noexcept { return transitionDestination != SR_ID_INVALID; }
        /// Следующее обновление начнёт машину с Entry
        void Restart();

        SR_UTILS_NS::Vector<AnimationStateRuntime::Ptr> states;
        SR_UTILS_NS::Vector<SR_UTILS_NS::Vector<AnimationTransitionRuntime>> transitions;

        /// во время перехода - исходный стейт; SR_ID_INVALID, если исходник перехода - снимок позы (прерывание, переход в себя) или его нет
        uint32_t currentState = SR_ID_INVALID;

        uint32_t transitionDestination = SR_ID_INVALID;
        /// стейт, которому принадлежит активный переход (исходный или Any State); SR_ID_INVALID - CrossFade из скрипта
        uint32_t transitionOwner = SR_ID_INVALID;
        uint32_t transitionIndex = SR_ID_INVALID;
        float_t transitionTime = 0.f;
        float_t transitionDuration = 0.f;
        AnimationInterruptionSource interruptionSource = AnimationInterruptionSource::None;
        bool orderedInterruption = true;

        /// поза, записанная последним Evaluate в кадре lastPoseFrame; SR_UINT64_MAX - позы нет
        AnimationPose lastPose;
        uint64_t lastPoseFrame = SR_UINT64_MAX;
        uint64_t updateFrame = SR_UINT64_MAX;
        /// снимок lastPose в начале перехода, из которого смешивается переход при isSourceSnapshot
        AnimationPose sourcePose;
        bool isSourceSnapshot = false;

        uint32_t anyStateIndex = SR_ID_INVALID;
        uint32_t exitStateIndex = SR_ID_INVALID;
        /// корневая машина по достижении Exit начинает с Entry, вложенная - сообщает родителю
        bool isRoot = true;
        bool started = false;
        bool exitReached = false;
    };

    /// @noCopyable @noMovable @dontScript
    class SR_GRAPHICS_DLL_API AnimationStateMachine : public SR_UTILS_NS::AssetData, public SR_UTILS_NS::NonCopyable {
        SR_CLASS()
        using Super = SR_UTILS_NS::AssetData;
    public:
        using Ptr = SR_HTYPES_NS::Ref<AnimationStateMachine>;

    public:
        AnimationStateMachine();
        ~AnimationStateMachine() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;

        SR_NODISCARD AnimationEntryPointState* GetEntryPoint() const;
        SR_NODISCARD AnimationState* GetAnyState() const;
        SR_NODISCARD AnimationState* GetExitState() const;
        SR_NODISCARD AnimationState* FindState(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD uint32_t FindStateIndex(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD AnimationState* GetState(uint32_t index) const;
        SR_NODISCARD AnimationState* GetStateOrNull(uint32_t index) const;
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationState::Ptr>& GetStates() const noexcept { return m_states; }
        SR_NODISCARD SR_UTILS_NS::Vector<AnimationState::Ptr>& GetStatesMutable() noexcept { return m_states; }

        void ForEachState(const SR_HTYPES_NS::Function<void(AnimationState&)>& callback);

        SR_NODISCARD AnimationStateMachineRuntime::Ptr CreateRuntime(bool isRoot = true) const;
        /// Переходы, время стейтов и перехода; поза не пишется. Параметры и сбор событий берутся из
        /// context.pParameters и context.pStateEvents
        void Update(UpdateContext& context, AnimationStateMachineRuntime& runtime) const;
        /// Записывает позу в context.pPose по состоянию после Update этого же context.frame.
        /// false - позы нет: нет текущего стейта или все участвующие стейты ещё грузятся
        bool Evaluate(UpdateContext& context, AnimationStateMachineRuntime& runtime) const;
        void Prepare(const UpdateContext& context) const;

        /// Мгновенно переводит машину в стейт (ищется и во вложенных машинах) с нормализованного времени
        bool Play(SR_UTILS_NS::StringAtom name, float_t normalizedTime, AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        /// Плавный переход в стейт: duration в секундах при fixedDuration, иначе в долях длительности текущего стейта
        bool CrossFade(SR_UTILS_NS::StringAtom name, float_t duration, bool fixedDuration, AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void FastForwardState(uint32_t stateIndex, AnimationStateMachineRuntime& runtime) const;

        /// Стейт текущий или целевой для активного перехода, в том числе во вложенных машинах
        SR_NODISCARD bool IsStateActive(SR_UTILS_NS::StringAtom name, const AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD bool HasState(SR_UTILS_NS::StringAtom name) const;
        /// Самый вложенный текущий стейт; во время перехода - исходный, если он не снимок позы
        SR_NODISCARD const AnimationState* GetCurrentState(const AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD const AnimationStateRuntime* GetCurrentStateRuntime(const AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD bool IsInTransition(const AnimationStateMachineRuntime& runtime) const;

        void SetSimpleClip(const SR_UTILS_NS::AssetSlot& clip);

        void AddTransition(AnimationState* pFrom, AnimationState* pTo);

        bool RemoveState(uint32_t index);
        bool RemoveState(AnimationState* pState);

        template<class T, typename... Args> T* CreateState(Args&& ...args) {
            return AddState(new T(std::forward<Args>(args)...));
        }

        template<class T> T* AddState(T* pState) {
            SR_STATIC_ASSERT2((std::is_base_of_v<AnimationState, T>), "T must be derived from AnimationState");
            m_states.emplace_back(dynamic_cast<AnimationState*>(pState));
            pState->SetMachine(this);
            MarkDirty();
            return pState;
        }

        /// Узел графа, в котором лежит машина: изменение её структуры поднимает ревизию графа
        void SetNode(const SR_FLUX_NS::FluxNativeNode* pNode) { m_pNode = pNode; }
        /// Стейт родительской машины, внутри которого эта машина вложена
        void SetOwnerState(AnimationState* pState) { m_ownerState = pState; }
        /// Структура машины изменилась: экземпляры графа пересоздадут её рантайм
        void MarkDirty();

    private:
        struct Candidate {
            uint32_t owner = SR_ID_INVALID;
            uint32_t index = SR_ID_INVALID;
            /// стейт, относительно которого считаются exit time и длительность перехода
            uint32_t source = SR_ID_INVALID;
        };

        enum class StepResult : uint8_t {
            None, Started, Restarted
        };

        void EnsureServiceStates();
        void Start(AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD StepResult Step(UpdateContext& context, AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD bool FindTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t owner, uint32_t source, uint32_t limit, Candidate& candidate) const;
        SR_NODISCARD bool FindInterruption(UpdateContext& context, AnimationStateMachineRuntime& runtime, Candidate& candidate) const;
        SR_NODISCARD StepResult StartTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime, const Candidate& candidate) const;
        void BeginTransition(AnimationStateMachineRuntime& runtime, uint32_t destination, float_t duration, float_t offset, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void CompleteTransition(AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void PlayIndex(uint32_t stateIndex, float_t normalizedTime, bool resetState, AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void ResetStateTransitions(AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const;
        void AdvanceTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD float_t GetTransitionProgress(const AnimationStateMachineRuntime& runtime, float_t advance = 0.f) const;
        void UpdateState(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const;
        /// true - стейт записал свою позу в context.pPose
        SR_NODISCARD bool EvaluateState(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const;
        SR_NODISCARD bool IsStateReady(const AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const;
        /// Копирует lastPose в sourcePose, если она записана в прошлом или этом обновлении
        SR_NODISCARD bool TakeSnapshot(AnimationStateMachineRuntime& runtime) const;
        /// Выход из стейта; активные стейты его вложенной машины выходят раньше, и она начнёт заново
        void ExitState(AnimationStateMachineRuntime& runtime, uint32_t stateIndex, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void ExitNestedStates(AnimationStateMachineRuntime& runtime, uint32_t stateIndex, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void ExitActiveStates(AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const;
        void PushEvent(SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents, AnimationStateEventType type, uint32_t stateIndex) const;

    private:
        const SR_FLUX_NS::FluxNativeNode* m_pNode = nullptr;
        AnimationState* m_ownerState = nullptr;

        /// @property @hidden
        SR_UTILS_NS::Vector<AnimationState::Ptr> m_states;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationSubStateMachineRuntime final : public AnimationStateRuntime {
    public:
        void Reset() override;

        SR_NODISCARD float_t GetProgress() const noexcept override;
        SR_NODISCARD float_t GetDuration() const noexcept override;
        SR_NODISCARD float_t GetTime() const noexcept override;
        SR_NODISCARD bool IsReady() const noexcept override;
        SR_NODISCARD bool HasPose() const noexcept override { return hasPose; }

    public:
        const AnimationStateMachine* pMachine = nullptr;
        AnimationStateMachineRuntime::Ptr machine;
        uint64_t lastFrame = SR_UINT64_MAX;
        bool hasPose = false;

    };

    /// Стейт с вложенной машиной. Его собственные переходы срабатывают, когда вложенная машина дошла до Exit
    class SR_GRAPHICS_DLL_API AnimationSubStateMachineState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:
        AnimationSubStateMachineState();
        ~AnimationSubStateMachineState() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;

        SR_NODISCARD AnimationStateRuntime::Ptr CreateRuntime() const override;
        void Update(UpdateContext& context, AnimationStateRuntime& runtime) const override;
        void Prepare(const UpdateContext& context) const override;
        SR_NODISCARD bool CanExit(const AnimationStateRuntime& runtime) const noexcept override;
        SR_NODISCARD bool IsExitGated() const noexcept override { return true; }

        SR_NODISCARD const AnimationStateMachine::Ptr& GetSubMachine() const noexcept { return m_subMachine; }
        SR_NODISCARD AnimationStateMachine* GetSubMachineMutable() noexcept { return m_subMachine.Get(); }

    private:
        /// @property @notNull @dontInitNull @hidden
        AnimationStateMachine::Ptr m_subMachine;

    };
}

#endif //SR_ENGINE_ANIMATIONSTATEMACHINE_H
