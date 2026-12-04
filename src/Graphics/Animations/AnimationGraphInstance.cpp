//
// Created by Monika on 05.12.2026.
//

#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/Skeleton.h>

namespace SR_ANIMATIONS_NS {
    AnimationGraphInstance::AnimationGraphInstance(const AnimationGraph::Ptr& pGraph)
        : m_graph(pGraph)
    {
        Rebuild();
    }

    AnimationGraphInstance::~AnimationGraphInstance() {
        m_stateMachines.clear();
    }

    AnimationParameterValues& AnimationGraphInstance::GetParameters() {
        SyncParameters();
        return m_parameters;
    }

    void AnimationGraphInstance::SyncParameters() {
        if (m_graph && m_parametersRevision != m_graph->GetParametersRevision()) {
            m_parametersRevision = m_graph->GetParametersRevision();
            m_parameters.Build(m_graph->GetParameters());
        }
    }

    void AnimationGraphInstance::PrepareStates(const UpdateContext& context) const {
        SR_TRACY_ZONE;

        for (auto&& pNode : m_graph->GetNodes()) {
            if (!pNode || pNode->GetMeta() != AnimationGraphNodeStateMachine::GetMetaStatic()) {
                continue;
            }

            if (auto&& pMachine = pNode.StaticCast<AnimationGraphNodeStateMachine>()->GetMachine()) {
                pMachine->Prepare(context);
            }
        }
    }

    void AnimationGraphInstance::SetGraph(const AnimationGraph::Ptr& pGraph) {
        m_graph = pGraph;
        m_parametersRevision = SR_UINT64_MAX;
        Rebuild();
    }

    bool AnimationGraphInstance::IsActual() const noexcept {
        return m_graph && m_revision == m_graph->GetRevision();
    }

    void AnimationGraphInstance::Rebuild() {
        SR_TRACY_ZONE;

        m_stateMachines.clear();
        m_animatedBones.clear();
        m_isPrepared = false;

        if (!m_graph) {
            return;
        }

        m_revision = m_graph->GetRevision();
        SyncParameters();

        auto&& nodes = m_graph->GetNodes();
        m_stateMachines.resize(nodes.size());

        for (uint32_t i = 0; i < nodes.size(); ++i) {
            if (!nodes[i] || nodes[i]->GetMeta() != AnimationGraphNodeStateMachine::GetMetaStatic()) {
                continue;
            }

            auto&& pMachine = nodes[i].StaticCast<AnimationGraphNodeStateMachine>()->GetMachine();
            if (pMachine) {
                m_stateMachines[i] = pMachine->CreateRuntime(true);
            }
        }
    }

    void AnimationGraphInstance::Update(UpdateContext& context) {
        SR_TRACY_ZONE;

        if (!m_graph || !context.pSkeleton) {
            return;
        }

        if (!IsActual()) {
            Rebuild();
        }

        SyncParameters();

        if (!m_isPrepared) {
            PrepareStates(context);
            m_isPrepared = true;
        }

        auto&& pFinal = m_graph->GetFinal();
        if (!pFinal) {
            return;
        }

        auto&& referencePose = context.pSkeleton->GetReferencePose();
        const uint16_t bonesCount = referencePose.GetBonesCount();
        if (bonesCount == 0) {
            return;
        }

        if (m_animatedBones.size() != bonesCount) {
            m_animatedBones.resize(bonesCount);
            memset(m_animatedBones.data(), AnimationPoseComponent::None, bonesCount * sizeof(uint8_t));
        }

        m_pose.CopyFrom(referencePose);

        context.pInstance = this;
        context.pGraph = m_graph.Get();
        context.pParameters = &m_parameters;
        context.pStateEvents = &m_stateEvents;
        context.pPose = &m_pose;
        context.pPosePool = &m_posePool;
        context.pReferencePose = &referencePose;
        context.pAnimatedBones = &m_animatedBones;

        if (pFinal->Update(context)) {
            context.pSkeleton->ApplyPose(m_pose, m_animatedBones, context.tolerance);
        }
    }

    const AnimationStateMachine* AnimationGraphInstance::GetMachine(uint32_t nodeIndex) const {
        if (!m_graph || nodeIndex >= m_stateMachines.size() || !m_stateMachines[nodeIndex]) {
            return nullptr;
        }
        return m_graph->GetNodes()[nodeIndex].StaticCast<AnimationGraphNodeStateMachine>()->GetMachine().Get();
    }

    bool AnimationGraphInstance::Play(SR_UTILS_NS::StringAtom stateName, float_t normalizedTime) {
        if (!IsActual()) {
            Rebuild();
        }

        for (uint32_t i = 0; i < m_stateMachines.size(); ++i) {
            auto&& pMachine = GetMachine(i);
            if (pMachine && pMachine->HasState(stateName)) {
                return pMachine->Play(stateName, normalizedTime, *m_stateMachines[i], &m_stateEvents);
            }
        }

        return false;
    }

    bool AnimationGraphInstance::CrossFade(SR_UTILS_NS::StringAtom stateName, float_t duration, bool fixedDuration) {
        if (!IsActual()) {
            Rebuild();
        }

        for (uint32_t i = 0; i < m_stateMachines.size(); ++i) {
            auto&& pMachine = GetMachine(i);
            if (pMachine && pMachine->HasState(stateName)) {
                return pMachine->CrossFade(stateName, duration, fixedDuration, *m_stateMachines[i], &m_stateEvents);
            }
        }

        return false;
    }

    bool AnimationGraphInstance::IsStateActive(SR_UTILS_NS::StringAtom stateName) const {
        if (!IsActual()) {
            return false;
        }

        for (uint32_t i = 0; i < m_stateMachines.size(); ++i) {
            auto&& pMachine = GetMachine(i);
            if (pMachine && pMachine->IsStateActive(stateName, *m_stateMachines[i])) {
                return true;
            }
        }

        return false;
    }

    bool AnimationGraphInstance::IsInTransition() const {
        if (!IsActual()) {
            return false;
        }

        for (uint32_t i = 0; i < m_stateMachines.size(); ++i) {
            if (auto&& pMachine = GetMachine(i)) {
                return pMachine->IsInTransition(*m_stateMachines[i]);
            }
        }

        return false;
    }

    const AnimationState* AnimationGraphInstance::GetCurrentState() const {
        if (!IsActual()) {
            return nullptr;
        }

        for (uint32_t i = 0; i < m_stateMachines.size(); ++i) {
            if (auto&& pMachine = GetMachine(i)) {
                return pMachine->GetCurrentState(*m_stateMachines[i]);
            }
        }

        return nullptr;
    }

    const AnimationStateRuntime* AnimationGraphInstance::GetCurrentStateRuntime() const {
        if (!IsActual()) {
            return nullptr;
        }

        for (uint32_t i = 0; i < m_stateMachines.size(); ++i) {
            if (auto&& pMachine = GetMachine(i)) {
                return pMachine->GetCurrentStateRuntime(*m_stateMachines[i]);
            }
        }

        return nullptr;
    }

    AnimationStateMachineRuntime* AnimationGraphInstance::GetStateMachineRuntime(uint64_t nodeIndex) const {
        if (nodeIndex >= m_stateMachines.size()) {
            return nullptr;
        }
        return m_stateMachines[nodeIndex].Get();
    }

    AnimationStateMachineRuntime* AnimationGraphInstance::FindStateMachineRuntime(const AnimationStateMachine* pMachine) const {
        if (!pMachine || !IsActual()) {
            return nullptr;
        }

        auto&& nodes = m_graph->GetNodes();
        for (uint32_t i = 0; i < nodes.size() && i < m_stateMachines.size(); ++i) {
            if (!m_stateMachines[i]) {
                continue;
            }
            if (nodes[i].StaticCast<AnimationGraphNodeStateMachine>()->GetMachine().Get() == pMachine) {
                return m_stateMachines[i].Get();
            }
        }

        return nullptr;
    }
}
