//
// Created by Monika on 08.05.2023.
//

#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/Animations/AnimationGraphNode.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Codegen/AnimationStateMachine.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationStateMachineRuntime::ResetActiveTransition() {
        if (HasActiveTransition() && activeTransitionState < transitions.size() && activeTransitionIndex < transitions[activeTransitionState].size()) {
            transitions[activeTransitionState][activeTransitionIndex].Reset();
        }
        activeTransitionState = SR_ID_INVALID;
        activeTransitionIndex = SR_ID_INVALID;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationStateMachine::AnimationStateMachine()
        : Super()
    {
        m_states.emplace_back(SRNew<AnimationEntryPointState>());
        m_states.back()->SetMachine(this);
    }

    AnimationStateMachine::~AnimationStateMachine() {
        m_states.clear();
    }

    void AnimationStateMachine::OnPostLoad() {
        Super::OnPostLoad();

        if (m_states.empty()) {
            SR_ERROR("AnimationStateMachine::OnPostLoad() : no entry point state found! Trying to fix...");
            m_states.emplace_back(SRNew<AnimationEntryPointState>());
        }

        for (auto&& pState : m_states) {
            pState->SetMachine(this);
        }

        MarkDirty();
    }

    void AnimationStateMachine::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        for (auto&& pState : static_cast<AnimationStateMachine&>(clone).m_states) {
            pState->SetMachine(&static_cast<AnimationStateMachine&>(clone));
        }
    }

    void AnimationStateMachine::MarkDirty() {
        if (m_node) {
            m_node->MarkGraphDirty();
        }
    }

    AnimationStateMachineRuntime::Ptr AnimationStateMachine::CreateRuntime(IAnimationDataSet* pParentParameters) const {
        SR_TRACY_ZONE;

        auto&& pRuntime = new AnimationStateMachineRuntime();

        pRuntime->pParameters = SRNew<IAnimationDataSet>();
        pRuntime->pParameters->CopyParametersFrom(*this);
        pRuntime->pParameters->SetAnimationDataSetParent(pParentParameters);

        pRuntime->states.resize(m_states.size());
        pRuntime->transitions.resize(m_states.size());

        for (uint32_t i = 0; i < m_states.size(); ++i) {
            if (!m_states[i]) {
                pRuntime->states[i] = AnimationStateRuntime::Ptr(new AnimationStateRuntime());
                continue;
            }
            pRuntime->states[i] = m_states[i]->CreateRuntime();
            pRuntime->transitions[i].resize(m_states[i]->GetTransitions().size());
        }

        return AnimationStateMachineRuntime::Ptr(pRuntime);
    }

    void AnimationStateMachine::Update(UpdateContext& context, AnimationStateMachineRuntime& runtime) const {
        SR_TRACY_ZONE;

        if (!runtime.started && runtime.activeStates.empty()) {
            if (GetEntryPoint()) {
                runtime.activeStates.emplace_back(0);
            }
            else {
                SR_WARN("AnimationStateMachine::Update() : entry point state not found!");
            }
            runtime.started = true;
        }

        uint32_t retryCount = 0;
    retry:
        for (uint32_t activeIndex = 0; activeIndex < runtime.activeStates.size(); ++activeIndex) {
            const uint32_t stateIndex = runtime.activeStates[activeIndex];
            auto&& pState = GetStateOrNull(stateIndex);
            if (!pState || stateIndex >= runtime.states.size()) SR_UNLIKELY_ATTRIBUTE {
                SRHaltOnce("AnimationStateMachine::Update() : invalid active state!");
                runtime.activeStates.erase(runtime.activeStates.begin() + activeIndex);
                goto retry;
            }

            bool hasActiveTransitions = false;

            for (uint32_t transitionIndex = 0; transitionIndex < pState->GetTransitions().size(); ++transitionIndex) {
                if (!UpdateTransition(context, runtime, stateIndex, transitionIndex, hasActiveTransitions)) {
                    continue;
                }

                const auto destinationIndex = static_cast<uint32_t>(pState->GetTransitions()[transitionIndex]->GetTargetIndex());
                if (runtime.activeStates.index_of(destinationIndex) != static_cast<SR_UTILS_NS::SizeType>(-1)) {
                    runtime.activeStates.erase(runtime.activeStates.begin() + activeIndex);
                }
                else {
                    runtime.activeStates[activeIndex] = destinationIndex;
                }

                if (++retryCount > 512) {
                    SRHalt("Too many retries!");
                    return;
                }

                goto retry;
            }

            if (!hasActiveTransitions) {
                pState->Update(context, *runtime.states[stateIndex]);
            }
        }
    }

    bool AnimationStateMachine::UpdateTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t stateIndex, uint32_t transitionIndex, bool& hasActiveTransitions) const {
        SR_TRACY_ZONE;

        if (runtime.HasActiveTransition() && (runtime.activeTransitionState != stateIndex || runtime.activeTransitionIndex != transitionIndex)) {
            return false;
        }

        auto&& pTransition = m_states[stateIndex]->GetTransitions()[transitionIndex];
        if (!pTransition) {
            return false;
        }

        const auto destinationIndex = static_cast<uint32_t>(pTransition->GetTargetIndex());
        auto&& pDestinationState = GetStateOrNull(destinationIndex);
        if (!pDestinationState || destinationIndex >= runtime.states.size()) {
            SRHaltOnce("AnimationStateMachine::UpdateTransition() : transition destination state is nullptr!");
            return false;
        }

        auto&& transitionRuntime = runtime.transitions[stateIndex][transitionIndex];
        auto&& sourceRuntime = *runtime.states[stateIndex];
        auto&& destinationRuntime = *runtime.states[destinationIndex];

        StateConditionContext conditionContext;
        conditionContext.dt = context.dt;
        conditionContext.pParameters = runtime.pParameters.Get();
        conditionContext.pStateRuntime = &sourceRuntime;

        if (!transitionRuntime.isActive) {
            pTransition->Evaluate(conditionContext, transitionRuntime);
            if (!pTransition->IsSuitable(conditionContext, transitionRuntime)) {
                return false;
            }

            transitionRuntime.isActive = true;
            runtime.activeTransitionState = stateIndex;
            runtime.activeTransitionIndex = transitionIndex;

            if (pDestinationState->IsResetOnPlay()) {
                destinationRuntime.Reset();
            }
        }

        hasActiveTransitions = true;

        pTransition->Update(conditionContext, transitionRuntime);

        const float_t progress = pTransition->GetProgress(transitionRuntime);
        if (progress < 0.f || progress > 1.f) {
            SRHaltOnce("AnimationStateMachine::Update() : invalid progress!");
            return false;
        }

        if (pTransition->IsFinished(transitionRuntime)) {
            pDestinationState->Update(context, destinationRuntime);

            for (auto&& sourceTransitionRuntime : runtime.transitions[stateIndex]) {
                sourceTransitionRuntime.Reset();
            }
            runtime.activeTransitionState = SR_ID_INVALID;
            runtime.activeTransitionIndex = SR_ID_INVALID;

            return true;
        }

        m_states[stateIndex]->Update(context, sourceRuntime);

        if (progress > 0.f) {
            AnimationPose* const pPose = context.pPose;
            auto&& pDestinationPose = context.pPosePool->Acquire(pPose->GetBonesCount());
            pDestinationPose->CopyFrom(*context.pReferencePose);

            context.pPose = pDestinationPose;
            pDestinationState->Update(context, destinationRuntime);
            context.pPose = pPose;

            pPose->BlendTo(*pDestinationPose, progress, QuaternionBlendMode::Nlerp);
            context.pPosePool->Release(pDestinationPose);
        }

        return false;
    }

    void AnimationStateMachine::FastForwardState(uint32_t stateIndex, AnimationStateMachineRuntime& runtime) const {
        if (stateIndex >= runtime.states.size() || !GetStateOrNull(stateIndex)) {
            return;
        }

        runtime.states[stateIndex]->Reset();
        runtime.ResetActiveTransition();
        runtime.activeStates.clear();
        runtime.activeStates.emplace_back(stateIndex);
        runtime.started = true;
    }

    bool AnimationStateMachine::IsStateActive(SR_UTILS_NS::StringAtom name, const AnimationStateMachineRuntime& runtime) const {
        SR_TRACY_ZONE;

        for (const uint32_t stateIndex : runtime.activeStates) {
            auto&& pState = GetStateOrNull(stateIndex);
            if (!pState) {
                continue;
            }

            if (pState->GetStateName() == name) {
                return true;
            }

            if (runtime.activeTransitionState != stateIndex || runtime.activeTransitionIndex >= pState->GetTransitions().size()) {
                continue;
            }

            auto&& pTransition = pState->GetTransitions()[runtime.activeTransitionIndex];
            if (auto&& pDestinationState = pTransition ? GetStateOrNull(static_cast<uint32_t>(pTransition->GetTargetIndex())) : nullptr) {
                if (pDestinationState->GetStateName() == name) {
                    return true;
                }
            }
        }

        return false;
    }

    void AnimationStateMachine::ForEachState(const SR_HTYPES_NS::Function<void(AnimationState&)>& callback) {
        for (auto&& pState : m_states) {
            if (!pState) {
                continue;
            }
            callback(*pState);
        }
    }

    void AnimationStateMachine::Prepare(const UpdateContext& context) const {
        for (auto&& pState : m_states) {
            if (pState) {
                pState->Prepare(context);
            }
        }
    }

    void AnimationStateMachine::SetSimpleClip(const SR_UTILS_NS::AssetSlot& clip) {
        SR_TRACY_ZONE;

        m_states.resize(2);

        if (!m_states[0]) {
            m_states[0] = SRNew<AnimationEntryPointState>();
            m_states[0]->SetMachine(this);
        }

        if (!m_states[1] || m_states[1]->GetMeta() != AnimationClipState::GetMetaStatic()) {
            m_states[1] = SRNew<AnimationClipState>();
            m_states[1]->SetMachine(this);
        }

        m_states[1]->GetTransitions().clear();

        auto&& pEntryPoint = m_states[0].StaticCast<AnimationEntryPointState>();
        pEntryPoint->GetTransitions().resize(1);
        auto&& pTransition = pEntryPoint->GetTransitions()[0];
        if (!pTransition) {
            pTransition = SRNew<AnimationStateTransition>();
        }

        pTransition->ResetCondition();
        pTransition->SetTargetIndex(1);

        m_states[1].StaticCast<AnimationClipState>()->SetClip(clip);

        MarkDirty();
    }

    bool AnimationStateMachine::RemoveState(AnimationState* pState) {
        if (!pState) {
            return false;
        }

        for (uint32_t i = 0; i < m_states.size(); ++i) {
            if (m_states[i] == pState) {
                return RemoveState(i);
            }
        }

        return false;
    }

    bool AnimationStateMachine::RemoveState(const uint32_t index) {
        if (index >= m_states.size()) {
            return false;
        }

        /// точка входа обязана быть первым стейтом
        if (index == 0) {
            return false;
        }

        for (auto&& pState : m_states) {
            if (!pState) {
                continue;
            }
            pState->OnStateRemoved(index);
        }

        m_states.erase(m_states.begin() + static_cast<int64_t>(index));

        for (auto&& pState : m_states) {
            if (!pState) {
                continue;
            }

            for (auto&& pTransition : pState->GetTransitions()) {
                if (!pTransition) {
                    continue;
                }

                const int32_t target = pTransition->GetTargetIndex();
                if (target < 0) {
                    continue;
                }

                if (static_cast<uint32_t>(target) == index) {
                    pTransition->SetTargetIndex(-1);
                }
                else if (static_cast<uint32_t>(target) > index) {
                    pTransition->SetTargetIndex(target - 1);
                }
            }
        }

        MarkDirty();

        return true;
    }

    AnimationEntryPointState* AnimationStateMachine::GetEntryPoint() const {
        if (m_states.empty()) {
            SRHalt("Entry point not exists!");
            return nullptr;
        }

        if (auto&& pState = dynamic_cast<const AnimationEntryPointState*>(m_states.front().Get())) {
            return const_cast<AnimationEntryPointState*>(pState);
        }

        SRHalt("Failed to get entry point!");

        return nullptr;
    }

    AnimationState* AnimationStateMachine::FindState(SR_UTILS_NS::StringAtom name) const {
        return GetStateOrNull(FindStateIndex(name));
    }

    uint32_t AnimationStateMachine::FindStateIndex(SR_UTILS_NS::StringAtom name) const {
        for (uint32_t i = 0; i < m_states.size(); ++i) {
            if (m_states[i] && m_states[i]->GetStateName() == name) {
                return i;
            }
        }

        return SR_ID_INVALID;
    }

    AnimationState* AnimationStateMachine::GetState(uint32_t index) const {
        if (auto&& pState = GetStateOrNull(index)) {
            return pState;
        }
        SRHalt("AnimationStateMachine::GetState() : state index \"{}\" out of bounds!", index);
        return nullptr;
    }

    AnimationState* AnimationStateMachine::GetStateOrNull(uint32_t index) const {
        return index < m_states.size() ? const_cast<AnimationState*>(m_states[index].Get()) : nullptr;
    }

    void AnimationStateMachine::AddTransition(AnimationState* pFrom, AnimationState* pTo) {
        if (!pFrom || !pTo) {
            return;
        }

        const auto targetIndex = static_cast<int32_t>(pTo->GetStateIndex());

        for (auto&& pTransition : pFrom->GetTransitions()) {
            if (pTransition && pTransition->GetTargetIndex() == targetIndex) {
                return;
            }
        }

        auto&& pTransition = SRNew<AnimationStateTransition>();
        pTransition->SetTargetIndex(targetIndex);
        pFrom->GetTransitions().emplace_back(pTransition);

        MarkDirty();
    }
}
