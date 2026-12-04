//
// Created by Monika on 23.04.2023.
//

#ifndef SR_ENGINE_ANIMATIONSTATEMACHINE_H
#define SR_ENGINE_ANIMATIONSTATEMACHINE_H

#include <Graphics/Animations/AnimationState.h>

namespace SR_ANIMATIONS_NS {
    class AnimationGraph;

    /// Состояние стейт-машины в экземпляре графа. Массивы states и transitions выровнены по индексам
    /// стейтов и переходов определения и пересоздаются при изменении его структуры
    struct SR_GRAPHICS_DLL_API AnimationStateMachineRuntime : public SR_UTILS_NS::NonCopyable {
        using Ptr = SR_UTILS_NS::RawPointerHolder<AnimationStateMachineRuntime>;

        ~AnimationStateMachineRuntime() override = default;

        SR_NODISCARD bool HasActiveTransition() const noexcept { return activeTransitionState != SR_ID_INVALID; }
        void ResetActiveTransition();

        SR_HTYPES_NS::Ref<IAnimationDataSet> pParameters;
        SR_UTILS_NS::Vector<AnimationStateRuntime::Ptr> states;
        SR_UTILS_NS::Vector<SR_UTILS_NS::Vector<AnimationTransitionRuntime>> transitions;
        SR_UTILS_NS::Vector<uint32_t> activeStates;
        uint32_t activeTransitionState = SR_ID_INVALID;
        uint32_t activeTransitionIndex = SR_ID_INVALID;
        bool started = false;
    };

    class SR_GRAPHICS_DLL_API AnimationStateMachine : public IAnimationDataSet {
        SR_CLASS()
        using Super = IAnimationDataSet;
    public:
        AnimationStateMachine();
        ~AnimationStateMachine() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SR_UTILS_NS::SRClass& clone) const override;

        SR_NODISCARD AnimationEntryPointState* GetEntryPoint() const;
        SR_NODISCARD AnimationState* FindState(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD uint32_t FindStateIndex(SR_UTILS_NS::StringAtom name) const;
        SR_NODISCARD AnimationState* GetState(uint32_t index) const;
        SR_NODISCARD AnimationState* GetStateOrNull(uint32_t index) const;
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationState::Ptr>& GetStates() const noexcept { return m_states; }
        SR_NODISCARD SR_UTILS_NS::Vector<AnimationState::Ptr>& GetStatesMutable() noexcept { return m_states; }

        void ForEachState(const SR_HTYPES_NS::Function<void(AnimationState&)>& callback);

        SR_NODISCARD AnimationStateMachineRuntime::Ptr CreateRuntime(IAnimationDataSet* pParentParameters) const;
        void Update(UpdateContext& context, AnimationStateMachineRuntime& runtime) const;
        void Prepare(const UpdateContext& context) const;
        void FastForwardState(uint32_t stateIndex, AnimationStateMachineRuntime& runtime) const;
        SR_NODISCARD bool IsStateActive(SR_UTILS_NS::StringAtom name, const AnimationStateMachineRuntime& runtime) const;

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

        void SetNode(AnimationGraphNode* pNode) { m_node = pNode; }
        /// Структура машины изменилась: экземпляры графа пересоздадут её рантайм
        void MarkDirty();

    private:
        bool UpdateTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t stateIndex, uint32_t transitionIndex, bool& hasActiveTransitions) const;

    private:
        AnimationGraphNode* m_node = nullptr;

        /// @property @hidden
        SR_UTILS_NS::Vector<AnimationState::Ptr> m_states;

    };
}

#endif //SR_ENGINE_ANIMATIONSTATEMACHINE_H
