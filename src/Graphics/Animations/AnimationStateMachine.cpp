//
// Created by Monika on 08.05.2023.
//

#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Utils/Flux/Graph/FluxNativeNode.h>

#include <Codegen/AnimationStateMachine.generated.hpp>

namespace SR_ANIMATIONS_NS {
    /// мгновенные переходы через служебные стейты (Entry, Exit) выполняются цепочкой в одном обновлении
    static constexpr uint32_t SR_ANIMATION_MAX_INSTANT_TRANSITIONS = 8;

    void AnimationStateMachineRuntime::Restart() {
        for (auto&& stateTransitions : transitions) {
            for (auto&& transition : stateTransitions) {
                transition.Reset();
            }
        }

        currentState = SR_ID_INVALID;
        transitionDestination = SR_ID_INVALID;
        transitionOwner = SR_ID_INVALID;
        transitionIndex = SR_ID_INVALID;
        transitionTime = 0.f;
        transitionDuration = 0.f;
        lastPoseFrame = SR_UINT64_MAX;
        isSourceSnapshot = false;
        started = false;
        exitReached = false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationStateMachine::AnimationStateMachine()
        : Super()
    {
        m_states.emplace_back(SRNew<AnimationEntryPointState>());
        m_states.back()->SetMachine(this);
        EnsureServiceStates();
    }

    AnimationStateMachine::~AnimationStateMachine() {
        m_states.clear();
    }

    void AnimationStateMachine::OnPostLoad() {
        Super::OnPostLoad();

        if (m_states.empty() || !dynamic_cast<AnimationEntryPointState*>(m_states.front().Get())) {
            SR_ERROR("AnimationStateMachine::OnPostLoad() : no entry point state found! Trying to fix...");
            m_states.insert(m_states.begin(), SRNew<AnimationEntryPointState>());
        }

        EnsureServiceStates();

        for (auto&& pState : m_states) {
            pState->SetMachine(this);
        }

        MarkDirty();
    }

    void AnimationStateMachine::EnsureServiceStates() {
        /// новые служебные стейты добавляются в конец: индексы стейтов, на которые ссылаются переходы, не меняются
        if (!GetAnyState()) {
            m_states.emplace_back(SRNew<AnimationAnyState>());
            m_states.back()->SetMachine(this);
            m_states.back()->SetEditorPosition(SR_MATH_NS::FVector2(-200.f, 0.f));
        }

        if (!GetExitState()) {
            m_states.emplace_back(SRNew<AnimationExitState>());
            m_states.back()->SetMachine(this);
            m_states.back()->SetEditorPosition(SR_MATH_NS::FVector2(400.f, 0.f));
        }
    }

    void AnimationStateMachine::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        for (auto&& pState : static_cast<AnimationStateMachine&>(clone).m_states) {
            pState->SetMachine(&static_cast<AnimationStateMachine&>(clone));
        }
    }

    void AnimationStateMachine::MarkDirty() {
        if (m_pNode) {
            m_pNode->MarkGraphDirty();
        }
        else if (m_ownerState) {
            if (auto&& pParent = m_ownerState->GetMachine()) {
                pParent->MarkDirty();
            }
        }
    }

    AnimationStateMachineRuntime::Ptr AnimationStateMachine::CreateRuntime(bool isRoot) const {
        SR_TRACY_ZONE;

        auto&& pRuntime = new AnimationStateMachineRuntime();
        pRuntime->isRoot = isRoot;

        pRuntime->states.resize(m_states.size());
        pRuntime->transitions.resize(m_states.size());

        for (uint32_t i = 0; i < m_states.size(); ++i) {
            if (!m_states[i]) {
                pRuntime->states[i] = AnimationStateRuntime::Ptr(new AnimationStateRuntime());
                continue;
            }

            pRuntime->states[i] = m_states[i]->CreateRuntime();
            pRuntime->transitions[i].resize(m_states[i]->GetTransitions().size());

            if (dynamic_cast<const AnimationAnyState*>(m_states[i].Get())) {
                pRuntime->anyStateIndex = i;
            }
            else if (dynamic_cast<const AnimationExitState*>(m_states[i].Get())) {
                pRuntime->exitStateIndex = i;
            }
        }

        return AnimationStateMachineRuntime::Ptr(pRuntime);
    }

    void AnimationStateMachine::PushEvent(SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents, AnimationStateEventType type, uint32_t stateIndex) const {
        auto&& pState = GetStateOrNull(stateIndex);
        if (!pEvents || !pState || pState->IsService()) {
            return;
        }

        AnimationStateEvent event;
        event.type = type;
        event.stateName = pState->GetStateName();
        pEvents->emplace_back(event);
    }

    void AnimationStateMachine::ResetStateTransitions(AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const {
        if (stateIndex < runtime.transitions.size()) {
            for (auto&& transition : runtime.transitions[stateIndex]) {
                transition.Reset();
            }
        }

        if (runtime.anyStateIndex < runtime.transitions.size()) {
            for (auto&& transition : runtime.transitions[runtime.anyStateIndex]) {
                transition.Reset();
            }
        }
    }

    void AnimationStateMachine::Start(AnimationStateMachineRuntime& runtime) const {
        runtime.Restart();
        runtime.started = true;

        if (!GetEntryPoint()) {
            SR_WARN("AnimationStateMachine::Start() : entry point state not found!");
            return;
        }

        runtime.currentState = 0;
        runtime.states[0]->Reset();
        ResetStateTransitions(runtime, 0);
    }

    void AnimationStateMachine::Update(UpdateContext& context, AnimationStateMachineRuntime& runtime) const {
        SR_TRACY_ZONE;

        if (runtime.states.size() != m_states.size()) SR_UNLIKELY_ATTRIBUTE {
            SRHaltOnce("AnimationStateMachine::Update() : runtime does not match the state machine!");
            return;
        }

        if (!runtime.started) {
            Start(runtime);
        }

        runtime.updateFrame = context.frame;

        for (uint32_t step = 0; step < SR_ANIMATION_MAX_INSTANT_TRANSITIONS; ++step) {
            const StepResult result = Step(context, runtime);
            if (result == StepResult::None) {
                break;
            }

            if (result == StepResult::Restarted) {
                continue;
            }

            /// мгновенный переход в грузящийся стейт завершится в AdvanceTransition, когда стейт будет готов
            if (!runtime.HasTransition() || runtime.transitionDuration > 0.f || !IsStateReady(runtime, runtime.transitionDestination)) {
                break;
            }

            CompleteTransition(runtime, context.pStateEvents);

            /// в обычный стейт - один переход за обновление, иначе условие, которое не снимается, гоняет цикл
            auto&& pCurrent = GetStateOrNull(runtime.currentState);
            if (!pCurrent || !pCurrent->IsService()) {
                break;
            }
        }

        AnimationPose* const pPose = context.pPose;
        const float_t weight = context.weight;
        context.pPose = nullptr;

        if (runtime.HasTransition()) {
            /// вес стейтов - прогресс после продвижения перехода в этом кадре: с ним смешивается поза в Evaluate и по нему отсекаются события
            const float_t progress = GetTransitionProgress(runtime, IsStateReady(runtime, runtime.transitionDestination) ? context.dt : 0.f);

            if (!runtime.isSourceSnapshot) {
                context.weight = weight * (1.f - progress);
                UpdateState(context, runtime, runtime.currentState);
            }

            context.weight = weight * progress;
            UpdateState(context, runtime, runtime.transitionDestination);
        }
        else {
            UpdateState(context, runtime, runtime.currentState);
        }

        context.weight = weight;
        context.pPose = pPose;

        /// после обновления стейтов: готовность целевого известна только после его первого обновления
        AdvanceTransition(context, runtime);
    }

    void AnimationStateMachine::AdvanceTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime) const {
        if (!runtime.HasTransition()) {
            return;
        }

        /// пока целевой стейт грузится, переход не идёт
        if (!IsStateReady(runtime, runtime.transitionDestination)) {
            return;
        }

        runtime.transitionTime += context.dt;

        if (runtime.transitionOwner < runtime.transitions.size() && runtime.transitionIndex < runtime.transitions[runtime.transitionOwner].size()) {
            runtime.transitions[runtime.transitionOwner][runtime.transitionIndex].dtCapacity = runtime.transitionTime;
        }

        if (GetTransitionProgress(runtime) >= 1.f) {
            CompleteTransition(runtime, context.pStateEvents);
        }
    }

    float_t AnimationStateMachine::GetTransitionProgress(const AnimationStateMachineRuntime& runtime, float_t advance) const {
        return runtime.transitionDuration > 0.f ? SR_CLAMP((runtime.transitionTime + advance) / runtime.transitionDuration, 0.f, 1.f) : 1.f;
    }

    AnimationStateMachine::StepResult AnimationStateMachine::Step(UpdateContext& context, AnimationStateMachineRuntime& runtime) const {
        Candidate candidate;

        if (runtime.HasTransition()) {
            /// переходы Any State прерывают идущий переход независимо от его interruptionSource
            const uint32_t source = runtime.currentState != SR_ID_INVALID ? runtime.currentState : runtime.transitionDestination;
            if (FindTransition(context, runtime, runtime.anyStateIndex, source, SR_ID_INVALID, candidate)) {
                return StartTransition(context, runtime, candidate);
            }

            if (!FindInterruption(context, runtime, candidate)) {
                return StepResult::None;
            }
            return StartTransition(context, runtime, candidate);
        }

        if (runtime.currentState == SR_ID_INVALID) {
            return StepResult::None;
        }

        if (FindTransition(context, runtime, runtime.anyStateIndex, runtime.currentState, SR_ID_INVALID, candidate)) {
            return StartTransition(context, runtime, candidate);
        }

        auto&& pCurrent = GetStateOrNull(runtime.currentState);
        if (pCurrent && pCurrent->CanExit(*runtime.states[runtime.currentState])) {
            if (FindTransition(context, runtime, runtime.currentState, runtime.currentState, SR_ID_INVALID, candidate)) {
                return StartTransition(context, runtime, candidate);
            }
        }

        return StepResult::None;
    }

    bool AnimationStateMachine::FindTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t owner, uint32_t source, uint32_t limit, Candidate& candidate) const {
        auto&& pOwner = GetStateOrNull(owner);
        if (!pOwner || source >= runtime.states.size()) {
            return false;
        }

        /// к моменту CanExit стейт уже доиграл: пересечение exit time его переходы не поймают
        const bool isExitGated = owner == source && pOwner->IsExitGated();
        if (isExitGated && !pOwner->CanExit(*runtime.states[source])) {
            return false;
        }

        StateConditionContext conditionContext;
        conditionContext.dt = context.dt;
        conditionContext.pParameters = context.pParameters;
        conditionContext.pStateRuntime = runtime.states[source].Get();
        conditionContext.pUpdate = &context;

        const bool isAnyState = owner == runtime.anyStateIndex;
        auto&& transitions = pOwner->GetTransitions();
        const uint32_t count = SR_MIN(static_cast<uint32_t>(transitions.size()), limit);

        for (uint32_t i = 0; i < count; ++i) {
            auto&& pTransition = transitions[i];
            if (!pTransition) {
                continue;
            }

            const auto target = static_cast<uint32_t>(pTransition->GetTargetIndex());
            if (!GetStateOrNull(target) || target == runtime.anyStateIndex || target == 0) {
                continue;
            }

            if (isAnyState && !pTransition->CanTransitionToSelf() && (target == runtime.currentState || target == runtime.transitionDestination)) {
                continue;
            }

            /// прерывание не может вести в стейт, в который переход уже идёт
            if (runtime.HasTransition() && target == runtime.transitionDestination) {
                continue;
            }

            auto&& transitionRuntime = runtime.transitions[owner][i];
            pTransition->Evaluate(conditionContext, transitionRuntime);
            if (isExitGated) {
                transitionRuntime.exitTimeReached = true;
            }

            if (pTransition->IsSuitable(conditionContext, transitionRuntime)) {
                candidate.owner = owner;
                candidate.index = i;
                candidate.source = source;
                return true;
            }
        }

        return false;
    }

    bool AnimationStateMachine::FindInterruption(UpdateContext& context, AnimationStateMachineRuntime& runtime, Candidate& candidate) const {
        if (runtime.interruptionSource == AnimationInterruptionSource::None) {
            return false;
        }

        auto&& findCurrent = [&]() -> bool {
            if (runtime.currentState == SR_ID_INVALID) {
                return false;
            }

            const bool isOwnTransition = runtime.transitionOwner == runtime.currentState;
            const uint32_t limit = runtime.orderedInterruption && isOwnTransition ? runtime.transitionIndex : SR_ID_INVALID;
            return FindTransition(context, runtime, runtime.currentState, runtime.currentState, limit, candidate);
        };

        auto&& findNext = [&]() -> bool {
            return FindTransition(context, runtime, runtime.transitionDestination, runtime.transitionDestination, SR_ID_INVALID, candidate);
        };

        switch (runtime.interruptionSource) {
            case AnimationInterruptionSource::Current: return findCurrent();
            case AnimationInterruptionSource::Next: return findNext();
            case AnimationInterruptionSource::CurrentThenNext: return findCurrent() || findNext();
            case AnimationInterruptionSource::NextThenCurrent: return findNext() || findCurrent();
            default: return false;
        }
    }

    AnimationStateMachine::StepResult AnimationStateMachine::StartTransition(UpdateContext& context, AnimationStateMachineRuntime& runtime, const Candidate& candidate) const {
        auto&& pTransition = m_states[candidate.owner]->GetTransitions()[candidate.index];
        uint32_t destination = static_cast<uint32_t>(pTransition->GetTargetIndex());
        float_t offset = pTransition->GetOffset();

        if (context.pParameters) {
            pTransition->ConsumeTriggers(*context.pParameters);
        }

        if (destination == runtime.exitStateIndex) {
            if (!runtime.isRoot) {
                if (runtime.HasTransition()) {
                    CompleteTransition(runtime, context.pStateEvents);
                }
                runtime.exitReached = true;
                return StepResult::None;
            }

            Candidate entry;
            auto&& pEntryTransition = FindTransition(context, runtime, 0, 0, SR_ID_INVALID, entry) ? m_states[0]->GetTransitions()[entry.index].Get() : nullptr;
            const uint32_t entryTarget = pEntryTransition ? static_cast<uint32_t>(pEntryTransition->GetTargetIndex()) : SR_ID_INVALID;

            if (entryTarget == SR_ID_INVALID || entryTarget == runtime.exitStateIndex) {
                ExitActiveStates(runtime, context.pStateEvents);
                Start(runtime);
                return StepResult::Restarted;
            }

            if (context.pParameters) {
                pEntryTransition->ConsumeTriggers(*context.pParameters);
            }

            destination = entryTarget;
            offset = pEntryTransition->GetOffset();
        }

        const float_t sourceDuration = candidate.source < runtime.states.size() ? runtime.states[candidate.source]->GetDuration() : 0.f;
        const float_t duration = pTransition->GetExitTime().GetBlendDuration(sourceDuration);

        BeginTransition(runtime, destination, duration, offset, context.pStateEvents);

        runtime.transitionOwner = candidate.owner;
        runtime.transitionIndex = candidate.index;
        runtime.interruptionSource = pTransition->GetInterruptionSource();
        runtime.orderedInterruption = pTransition->IsOrderedInterruption();

        auto&& transitionRuntime = runtime.transitions[candidate.owner][candidate.index];
        transitionRuntime.isActive = true;
        transitionRuntime.dtCapacity = 0.f;
        transitionRuntime.dtDuration = runtime.transitionDuration;

        return StepResult::Started;
    }

    void AnimationStateMachine::BeginTransition(AnimationStateMachineRuntime& runtime, uint32_t destination, float_t duration, float_t offset, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        const bool isInterruption = runtime.HasTransition();
        const bool isReentry = destination == runtime.currentState || destination == runtime.transitionDestination;

        /// у прерванного перехода нет одного исходного стейта, а стейт, в который входят заново, сбрасывается:
        /// исходником становится поза машины прошлого обновления
        bool hasSnapshot = false;
        if (isInterruption || isReentry) {
            hasSnapshot = TakeSnapshot(runtime) || (isInterruption && runtime.isSourceSnapshot);
        }

        if (isInterruption) {
            if (runtime.transitionOwner < runtime.transitions.size() && runtime.transitionIndex < runtime.transitions[runtime.transitionOwner].size()) {
                runtime.transitions[runtime.transitionOwner][runtime.transitionIndex].Reset();
            }
            ExitState(runtime, runtime.transitionDestination, pEvents);
        }

        if (hasSnapshot || runtime.currentState == destination) {
            ExitState(runtime, runtime.currentState, pEvents);
            runtime.currentState = SR_ID_INVALID;
        }

        runtime.isSourceSnapshot = hasSnapshot;

        if (!hasSnapshot && runtime.currentState == SR_ID_INVALID) {
            duration = 0.f;
        }

        auto&& destinationRuntime = *runtime.states[destination];
        destinationRuntime.Reset();

        if (offset > 0.f) {
            destinationRuntime.SetNormalizedTime(offset);
        }

        ResetStateTransitions(runtime, destination);

        PushEvent(pEvents, AnimationStateEventType::Enter, destination);

        runtime.transitionDestination = destination;
        runtime.transitionOwner = SR_ID_INVALID;
        runtime.transitionIndex = SR_ID_INVALID;
        runtime.transitionTime = 0.f;
        runtime.transitionDuration = duration;
        runtime.interruptionSource = AnimationInterruptionSource::None;
        runtime.orderedInterruption = true;
    }

    void AnimationStateMachine::CompleteTransition(AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        const uint32_t destination = runtime.transitionDestination;

        if (runtime.currentState != destination) {
            ExitState(runtime, runtime.currentState, pEvents);
        }

        if (runtime.transitionOwner < runtime.transitions.size() && runtime.transitionIndex < runtime.transitions[runtime.transitionOwner].size()) {
            runtime.transitions[runtime.transitionOwner][runtime.transitionIndex].Reset();
        }

        runtime.currentState = destination;
        runtime.transitionDestination = SR_ID_INVALID;
        runtime.transitionOwner = SR_ID_INVALID;
        runtime.transitionIndex = SR_ID_INVALID;
        runtime.transitionTime = 0.f;
        runtime.transitionDuration = 0.f;
        runtime.isSourceSnapshot = false;

        ResetStateTransitions(runtime, destination);
    }

    void AnimationStateMachine::UpdateState(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const {
        if (auto&& pState = GetStateOrNull(stateIndex)) {
            pState->Update(context, *runtime.states[stateIndex]);
        }
    }

    bool AnimationStateMachine::EvaluateState(UpdateContext& context, AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const {
        auto&& pState = GetStateOrNull(stateIndex);
        if (!pState || pState->IsService()) {
            return false;
        }

        auto&& stateRuntime = *runtime.states[stateIndex];
        pState->Update(context, stateRuntime);

        return stateRuntime.HasPose();
    }

    bool AnimationStateMachine::IsStateReady(const AnimationStateMachineRuntime& runtime, uint32_t stateIndex) const {
        return stateIndex < runtime.states.size() && runtime.states[stateIndex]->IsReady();
    }

    bool AnimationStateMachine::TakeSnapshot(AnimationStateMachineRuntime& runtime) const {
        if (runtime.lastPoseFrame == SR_UINT64_MAX || runtime.lastPose.GetBonesCount() == 0) {
            return false;
        }

        /// поза старше прошлого обновления устарела: машину не вычисляли, пока вход имел нулевой вес
        if (runtime.lastPoseFrame != runtime.updateFrame && runtime.lastPoseFrame + 1 != runtime.updateFrame) {
            return false;
        }

        runtime.sourcePose.CopyFrom(runtime.lastPose);
        /// снимок не движется: перемещение кадра, в котором он снят, не повторяется в следующих кадрах перехода
        runtime.sourcePose.SetRootMotion(AnimationRootMotion());

        return true;
    }

    void AnimationStateMachine::ExitState(AnimationStateMachineRuntime& runtime, uint32_t stateIndex, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        ExitNestedStates(runtime, stateIndex, pEvents);
        PushEvent(pEvents, AnimationStateEventType::Exit, stateIndex);
    }

    void AnimationStateMachine::ExitNestedStates(AnimationStateMachineRuntime& runtime, uint32_t stateIndex, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(GetStateOrNull(stateIndex));
        if (!pSubState || !pSubState->GetSubMachine() || stateIndex >= runtime.states.size()) {
            return;
        }

        auto&& subRuntime = static_cast<AnimationSubStateMachineRuntime&>(*runtime.states[stateIndex]);
        if (subRuntime.machine) {
            pSubState->GetSubMachine()->ExitActiveStates(*subRuntime.machine, pEvents);
        }
    }

    void AnimationStateMachine::ExitActiveStates(AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        if (runtime.transitionDestination != runtime.currentState) {
            ExitState(runtime, runtime.transitionDestination, pEvents);
        }
        ExitState(runtime, runtime.currentState, pEvents);

        runtime.Restart();
    }

    bool AnimationStateMachine::Evaluate(UpdateContext& context, AnimationStateMachineRuntime& runtime) const {
        SR_TRACY_ZONE;

        if (!context.pPose || runtime.states.size() != m_states.size()) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        AnimationPose* const pPose = context.pPose;

        if (!runtime.HasTransition()) {
            if (!EvaluateState(context, runtime, runtime.currentState)) {
                return false;
            }

            runtime.lastPose.CopyFrom(*pPose);
            runtime.lastPoseFrame = context.frame;

            return true;
        }

        bool hasSource = false;
        if (runtime.isSourceSnapshot) {
            hasSource = runtime.sourcePose.GetBonesCount() == pPose->GetBonesCount();
            if (hasSource) {
                pPose->CopyFrom(runtime.sourcePose);
            }
        }
        else {
            hasSource = EvaluateState(context, runtime, runtime.currentState);
        }

        auto&& pDestinationPose = context.pPosePool->Acquire(pPose->GetBonesCount());
        pDestinationPose->CopyFrom(*context.pReferencePose);

        context.pPose = pDestinationPose;
        const bool hasDestination = EvaluateState(context, runtime, runtime.transitionDestination);
        context.pPose = pPose;

        if (hasDestination && hasSource) {
            pPose->BlendTo(*pDestinationPose, GetTransitionProgress(runtime), QuaternionBlendMode::Nlerp);
        }
        else if (hasDestination) {
            pPose->CopyFrom(*pDestinationPose);
        }

        context.pPosePool->Release(pDestinationPose);

        if (!hasSource && !hasDestination) {
            return false;
        }

        runtime.lastPose.CopyFrom(*pPose);
        runtime.lastPoseFrame = context.frame;

        return true;
    }

    void AnimationStateMachine::PlayIndex(uint32_t stateIndex, float_t normalizedTime, bool resetState, AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        if (!runtime.started) {
            Start(runtime);
        }

        const bool wasActive = stateIndex == runtime.currentState || stateIndex == runtime.transitionDestination;

        if (runtime.HasTransition()) {
            if (runtime.transitionDestination != stateIndex) {
                ExitState(runtime, runtime.transitionDestination, pEvents);
            }
            if (runtime.transitionOwner < runtime.transitions.size() && runtime.transitionIndex < runtime.transitions[runtime.transitionOwner].size()) {
                runtime.transitions[runtime.transitionOwner][runtime.transitionIndex].Reset();
            }
            runtime.transitionDestination = SR_ID_INVALID;
            runtime.transitionOwner = SR_ID_INVALID;
            runtime.transitionIndex = SR_ID_INVALID;
            runtime.transitionTime = 0.f;
            runtime.transitionDuration = 0.f;
            runtime.isSourceSnapshot = false;
        }

        if (runtime.currentState != stateIndex) {
            ExitState(runtime, runtime.currentState, pEvents);
        }

        if (!wasActive) {
            PushEvent(pEvents, AnimationStateEventType::Enter, stateIndex);
        }
        else if (resetState) {
            ExitNestedStates(runtime, stateIndex, pEvents);
        }

        runtime.currentState = stateIndex;
        runtime.exitReached = false;
        /// поза прошлого кадра больше не продолжает текущий стейт и не годится в исходник перехода
        runtime.lastPoseFrame = SR_UINT64_MAX;

        if (resetState) {
            runtime.states[stateIndex]->Reset();
        }

        if (normalizedTime > 0.f) {
            runtime.states[stateIndex]->SetNormalizedTime(normalizedTime);
        }

        ResetStateTransitions(runtime, stateIndex);
    }

    void AnimationStateMachine::FastForwardState(uint32_t stateIndex, AnimationStateMachineRuntime& runtime) const {
        if (stateIndex >= runtime.states.size() || !GetStateOrNull(stateIndex)) {
            return;
        }

        PlayIndex(stateIndex, 0.f, true, runtime, nullptr);
    }

    bool AnimationStateMachine::Play(SR_UTILS_NS::StringAtom name, float_t normalizedTime, AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        const uint32_t stateIndex = FindStateIndex(name);
        if (stateIndex != SR_ID_INVALID && !m_states[stateIndex]->IsService()) {
            PlayIndex(stateIndex, normalizedTime, true, runtime, pEvents);
            return true;
        }

        for (uint32_t i = 0; i < m_states.size(); ++i) {
            auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(m_states[i].Get());
            if (!pSubState || !pSubState->GetSubMachine() || !pSubState->GetSubMachine()->HasState(name)) {
                continue;
            }

            auto&& subRuntime = static_cast<AnimationSubStateMachineRuntime&>(*runtime.states[i]);
            PlayIndex(i, 0.f, false, runtime, pEvents);
            return pSubState->GetSubMachine()->Play(name, normalizedTime, *subRuntime.machine, pEvents);
        }

        return false;
    }

    bool AnimationStateMachine::CrossFade(SR_UTILS_NS::StringAtom name, float_t duration, bool fixedDuration, AnimationStateMachineRuntime& runtime, SR_UTILS_NS::Vector<AnimationStateEvent>* pEvents) const {
        if (!runtime.started) {
            Start(runtime);
        }

        auto&& getDuration = [&]() -> float_t {
            if (fixedDuration) {
                return SR_MAX(duration, 0.f);
            }
            const uint32_t source = runtime.currentState != SR_ID_INVALID ? runtime.currentState : runtime.transitionDestination;
            return source < runtime.states.size() ? SR_MAX(duration * runtime.states[source]->GetDuration(), 0.f) : 0.f;
        };

        const uint32_t stateIndex = FindStateIndex(name);
        if (stateIndex != SR_ID_INVALID && !m_states[stateIndex]->IsService()) {
            BeginTransition(runtime, stateIndex, getDuration(), 0.f, pEvents);
            return true;
        }

        for (uint32_t i = 0; i < m_states.size(); ++i) {
            auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(m_states[i].Get());
            if (!pSubState || !pSubState->GetSubMachine() || !pSubState->GetSubMachine()->HasState(name)) {
                continue;
            }

            auto&& subRuntime = static_cast<AnimationSubStateMachineRuntime&>(*runtime.states[i]);
            if (runtime.currentState == i && !runtime.HasTransition()) {
                return pSubState->GetSubMachine()->CrossFade(name, duration, fixedDuration, *subRuntime.machine, pEvents);
            }

            BeginTransition(runtime, i, getDuration(), 0.f, pEvents);
            return pSubState->GetSubMachine()->Play(name, 0.f, *subRuntime.machine, pEvents);
        }

        return false;
    }

    bool AnimationStateMachine::HasState(SR_UTILS_NS::StringAtom name) const {
        for (auto&& pState : m_states) {
            if (!pState) {
                continue;
            }

            if (!pState->IsService() && pState->GetStateName() == name) {
                return true;
            }

            if (auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(pState.Get())) {
                if (pSubState->GetSubMachine() && pSubState->GetSubMachine()->HasState(name)) {
                    return true;
                }
            }
        }

        return false;
    }

    bool AnimationStateMachine::IsStateActive(SR_UTILS_NS::StringAtom name, const AnimationStateMachineRuntime& runtime) const {
        SR_TRACY_ZONE;

        for (const uint32_t stateIndex : { runtime.currentState, runtime.transitionDestination }) {
            auto&& pState = GetStateOrNull(stateIndex);
            if (!pState || stateIndex >= runtime.states.size()) {
                continue;
            }

            if (pState->GetStateName() == name) {
                return true;
            }

            if (auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(pState)) {
                auto&& subRuntime = static_cast<const AnimationSubStateMachineRuntime&>(*runtime.states[stateIndex]);
                if (subRuntime.machine && pSubState->GetSubMachine()->IsStateActive(name, *subRuntime.machine)) {
                    return true;
                }
            }
        }

        return false;
    }

    const AnimationState* AnimationStateMachine::GetCurrentState(const AnimationStateMachineRuntime& runtime) const {
        const uint32_t stateIndex = runtime.currentState != SR_ID_INVALID ? runtime.currentState : runtime.transitionDestination;
        auto&& pState = GetStateOrNull(stateIndex);
        if (!pState || stateIndex >= runtime.states.size()) {
            return nullptr;
        }

        if (auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(pState)) {
            auto&& subRuntime = static_cast<const AnimationSubStateMachineRuntime&>(*runtime.states[stateIndex]);
            if (subRuntime.machine) {
                if (auto&& pNested = pSubState->GetSubMachine()->GetCurrentState(*subRuntime.machine)) {
                    return pNested;
                }
            }
        }

        return pState;
    }

    const AnimationStateRuntime* AnimationStateMachine::GetCurrentStateRuntime(const AnimationStateMachineRuntime& runtime) const {
        const uint32_t stateIndex = runtime.currentState != SR_ID_INVALID ? runtime.currentState : runtime.transitionDestination;
        auto&& pState = GetStateOrNull(stateIndex);
        if (!pState || stateIndex >= runtime.states.size()) {
            return nullptr;
        }

        if (auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(pState)) {
            auto&& subRuntime = static_cast<const AnimationSubStateMachineRuntime&>(*runtime.states[stateIndex]);
            if (subRuntime.machine) {
                if (auto&& pNested = pSubState->GetSubMachine()->GetCurrentStateRuntime(*subRuntime.machine)) {
                    return pNested;
                }
            }
        }

        return runtime.states[stateIndex].Get();
    }

    bool AnimationStateMachine::IsInTransition(const AnimationStateMachineRuntime& runtime) const {
        if (runtime.HasTransition()) {
            return true;
        }

        auto&& pState = GetStateOrNull(runtime.currentState);
        if (auto&& pSubState = dynamic_cast<const AnimationSubStateMachineState*>(pState)) {
            auto&& subRuntime = static_cast<const AnimationSubStateMachineRuntime&>(*runtime.states[runtime.currentState]);
            return subRuntime.machine && pSubState->GetSubMachine()->IsInTransition(*subRuntime.machine);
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

        EnsureServiceStates();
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

        /// Entry, Any State и Exit есть в каждой машине
        if (!m_states[index] || m_states[index]->IsService()) {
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

    AnimationState* AnimationStateMachine::GetAnyState() const {
        for (auto&& pState : m_states) {
            if (dynamic_cast<const AnimationAnyState*>(pState.Get())) {
                return const_cast<AnimationState*>(pState.Get());
            }
        }
        return nullptr;
    }

    AnimationState* AnimationStateMachine::GetExitState() const {
        for (auto&& pState : m_states) {
            if (dynamic_cast<const AnimationExitState*>(pState.Get())) {
                return const_cast<AnimationState*>(pState.Get());
            }
        }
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

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationSubStateMachineRuntime::Reset() {
        if (machine) {
            machine->Restart();
        }
        lastFrame = SR_UINT64_MAX;
        hasPose = false;
    }

    float_t AnimationSubStateMachineRuntime::GetProgress() const noexcept {
        if (machine && machine->exitReached) {
            return 1.f;
        }
        auto&& pCurrent = pMachine && machine ? pMachine->GetCurrentStateRuntime(*machine) : nullptr;
        return pCurrent ? pCurrent->GetProgress() : 0.f;
    }

    float_t AnimationSubStateMachineRuntime::GetDuration() const noexcept {
        auto&& pCurrent = pMachine && machine ? pMachine->GetCurrentStateRuntime(*machine) : nullptr;
        return pCurrent ? pCurrent->GetDuration() : 0.f;
    }

    float_t AnimationSubStateMachineRuntime::GetTime() const noexcept {
        auto&& pCurrent = pMachine && machine ? pMachine->GetCurrentStateRuntime(*machine) : nullptr;
        return pCurrent ? pCurrent->GetTime() : 0.f;
    }

    bool AnimationSubStateMachineRuntime::IsReady() const noexcept {
        auto&& pCurrent = pMachine && machine ? pMachine->GetCurrentStateRuntime(*machine) : nullptr;
        return !pCurrent || pCurrent->IsReady();
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationSubStateMachineState::AnimationSubStateMachineState()
        : Super()
        , m_subMachine(SRNew<AnimationStateMachine>())
    {
        m_subMachine->SetOwnerState(this);
    }

    AnimationSubStateMachineState::~AnimationSubStateMachineState() {
        if (m_subMachine) {
            m_subMachine->SetOwnerState(nullptr);
        }
    }

    void AnimationSubStateMachineState::OnPostLoad() {
        Super::OnPostLoad();
        if (!m_subMachine) {
            m_subMachine = SRNew<AnimationStateMachine>();
        }
        m_subMachine->SetOwnerState(this);
    }

    void AnimationSubStateMachineState::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        auto&& cloneState = static_cast<AnimationSubStateMachineState&>(clone);
        if (cloneState.m_subMachine) {
            cloneState.m_subMachine->SetOwnerState(&cloneState);
        }
    }

    AnimationStateRuntime::Ptr AnimationSubStateMachineState::CreateRuntime() const {
        auto&& pRuntime = new AnimationSubStateMachineRuntime();
        pRuntime->pMachine = m_subMachine.Get();
        if (m_subMachine) {
            pRuntime->machine = m_subMachine->CreateRuntime(false);
        }
        return AnimationStateRuntime::Ptr(pRuntime);
    }

    void AnimationSubStateMachineState::Update(UpdateContext& context, AnimationStateRuntime& runtime) const {
        auto&& subRuntime = static_cast<AnimationSubStateMachineRuntime&>(runtime);
        if (!m_subMachine || !subRuntime.machine) {
            subRuntime.hasPose = false;
            return;
        }

        if (context.pPose) {
            subRuntime.hasPose = m_subMachine->Evaluate(context, *subRuntime.machine);
            return;
        }

        if (subRuntime.lastFrame == context.frame) {
            return;
        }

        subRuntime.lastFrame = context.frame;
        m_subMachine->Update(context, *subRuntime.machine);
    }

    void AnimationSubStateMachineState::Prepare(const UpdateContext& context) const {
        if (m_subMachine) {
            m_subMachine->Prepare(context);
        }
    }

    bool AnimationSubStateMachineState::CanExit(const AnimationStateRuntime& runtime) const noexcept {
        auto&& subRuntime = static_cast<const AnimationSubStateMachineRuntime&>(runtime);
        return !subRuntime.machine || subRuntime.machine->exitReached;
    }
}
