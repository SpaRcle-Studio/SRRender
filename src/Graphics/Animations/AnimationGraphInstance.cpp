//
// Created by Monika on 05.12.2026.
//

#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/AnimationPoseNodes.h>
#include <Graphics/Animations/AnimationValueNodes.h>
#include <Graphics/Animations/AnimationSlotNode.h>
#include <Graphics/Animations/Skeleton.h>

namespace SR_ANIMATIONS_NS {
    AnimationGraphInstance::AnimationGraphInstance(const AnimationGraph::Ptr& pGraph)
        : m_graph(pGraph)
    {
        Rebuild();
    }

    AnimationGraphInstance::~AnimationGraphInstance() {
        m_root.Clear();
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

        m_root.Clear();
        m_machineNodes.clear();
        m_slotNodes.clear();
        m_syncGroups.clear();
        m_animatedBones.clear();
        m_pProgram = nullptr;
        m_isPrepared = false;

        if (!m_graph) {
            return;
        }

        m_revision = m_graph->GetRevision();
        SyncParameters();

        m_pProgram = m_graph->GetProgram();
        if (!m_pProgram) {
            return;
        }

        m_root.Build(m_pProgram);

        auto&& programNodes = m_pProgram->GetNodes();
        for (uint32_t i = 0; i < programNodes.size(); ++i) {
            if (dynamic_cast<const AnimationStateMachineNode*>(programNodes[i].pNode)) {
                m_machineNodes.emplace_back(i);
            }
            else if (dynamic_cast<const AnimationSlotNode*>(programNodes[i].pNode)) {
                m_slotNodes.emplace_back(i);
            }
        }
    }

    void AnimationGraphInstance::ProposeSyncLeader(const UpdateContext& context, const SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode, const float_t weight, const float_t phase) {
        auto&& state = m_syncGroups[group];
        if (state.frame != context.frame || weight > state.weight) {
            state.frame = context.frame;
            state.pLeader = pNode;
            state.weight = weight;
            state.phase = phase;
        }
    }

    bool AnimationGraphInstance::GetSyncLeaderPhase(const UpdateContext& context, const SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode, float_t& phase) const {
        auto&& pIt = m_syncGroups.find(group);
        if (pIt == m_syncGroups.end() || pIt->second.frame != context.frame || pIt->second.pLeader == pNode) {
            return false;
        }
        phase = pIt->second.phase;
        return true;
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

        if (!m_pProgram) {
            return;
        }

        if (!m_isPrepared) {
            m_root.Prepare(context);
            m_isPrepared = true;
        }

        auto&& referencePose = context.pSkeleton->GetReferencePose();
        const uint16_t bonesCount = referencePose.GetBonesCount();
        if (bonesCount == 0) {
            return;
        }

        /// маску заполняют привязки клипов, а они перекомпилируются при смене иерархии
        const uint64_t hierarchyId = context.pSkeleton->GetBoneHierarchy().GetId();
        if (m_animatedBones.size() != bonesCount || m_animatedBonesHierarchyId != hierarchyId) {
            m_animatedBones.resize(bonesCount);
            memset(m_animatedBones.data(), AnimationPoseComponent::None, bonesCount * sizeof(uint8_t));
            m_animatedBonesHierarchyId = hierarchyId;
        }

        m_pose.CopyFrom(referencePose);

        context.pInstance = this;
        context.pGraph = m_graph.Get();
        context.pParameters = &m_parameters;
        context.pStateEvents = &m_stateEvents;
        context.pPose = nullptr;
        context.pPosePool = &m_posePool;
        context.pReferencePose = &referencePose;
        context.pAnimatedBones = &m_animatedBones;
        context.pBoneHierarchy = &context.pSkeleton->GetBoneHierarchy();

        EvaluateValues(context);

        const uint32_t output = m_pProgram->GetOutput();
        UpdateNode(context, output, 1.f);

        if (EvaluateNode(context, output, m_pose)) {
            context.pSkeleton->ApplyPose(m_pose, m_animatedBones, context.tolerance);
        }
    }

    const AnimationStateMachine* AnimationGraphInstance::GetMachine(const uint32_t machineIndex) const {
        if (!m_pProgram || machineIndex >= m_machineNodes.size()) {
            return nullptr;
        }
        auto&& pNode = static_cast<const AnimationStateMachineNode*>(m_pProgram->GetNodes()[m_machineNodes[machineIndex]].pNode);
        return pNode->GetMachine().Get();
    }

    AnimationStateMachineRuntime* AnimationGraphInstance::GetMachineRuntime(const uint32_t machineIndex) const {
        if (machineIndex >= m_machineNodes.size()) {
            return nullptr;
        }
        auto&& pRuntime = static_cast<AnimationStateMachineNodeRuntime*>(m_root.GetNodeRuntime(m_machineNodes[machineIndex]));
        return pRuntime ? pRuntime->machine.Get() : nullptr;
    }

    bool AnimationGraphInstance::Play(SR_UTILS_NS::StringAtom stateName, float_t normalizedTime) {
        if (!IsActual()) {
            Rebuild();
        }

        for (uint32_t i = 0; i < m_machineNodes.size(); ++i) {
            auto&& pMachine = GetMachine(i);
            auto&& pRuntime = GetMachineRuntime(i);
            if (pMachine && pRuntime && pMachine->HasState(stateName)) {
                return pMachine->Play(stateName, normalizedTime, *pRuntime, &m_stateEvents);
            }
        }

        return false;
    }

    bool AnimationGraphInstance::CrossFade(SR_UTILS_NS::StringAtom stateName, float_t duration, bool fixedDuration) {
        if (!IsActual()) {
            Rebuild();
        }

        for (uint32_t i = 0; i < m_machineNodes.size(); ++i) {
            auto&& pMachine = GetMachine(i);
            auto&& pRuntime = GetMachineRuntime(i);
            if (pMachine && pRuntime && pMachine->HasState(stateName)) {
                return pMachine->CrossFade(stateName, duration, fixedDuration, *pRuntime, &m_stateEvents);
            }
        }

        return false;
    }

    bool AnimationGraphInstance::IsStateActive(SR_UTILS_NS::StringAtom stateName) const {
        if (!IsActual()) {
            return false;
        }

        for (uint32_t i = 0; i < m_machineNodes.size(); ++i) {
            auto&& pMachine = GetMachine(i);
            auto&& pRuntime = GetMachineRuntime(i);
            if (pMachine && pRuntime && pMachine->IsStateActive(stateName, *pRuntime)) {
                return true;
            }
        }

        return false;
    }

    bool AnimationGraphInstance::IsInTransition() const {
        if (!IsActual()) {
            return false;
        }

        auto&& pMachine = GetMachine(0);
        auto&& pRuntime = GetMachineRuntime(0);
        return pMachine && pRuntime && pMachine->IsInTransition(*pRuntime);
    }

    const AnimationState* AnimationGraphInstance::GetCurrentState() const {
        if (!IsActual()) {
            return nullptr;
        }

        auto&& pMachine = GetMachine(0);
        auto&& pRuntime = GetMachineRuntime(0);
        return pMachine && pRuntime ? pMachine->GetCurrentState(*pRuntime) : nullptr;
    }

    const AnimationStateRuntime* AnimationGraphInstance::GetCurrentStateRuntime() const {
        if (!IsActual()) {
            return nullptr;
        }

        auto&& pMachine = GetMachine(0);
        auto&& pRuntime = GetMachineRuntime(0);
        return pMachine && pRuntime ? pMachine->GetCurrentStateRuntime(*pRuntime) : nullptr;
    }

    bool AnimationGraphInstance::PlayOneShot(const SR_UTILS_NS::StringAtom slotName, const SR_UTILS_NS::Path& clipPath) {
        if (!IsActual()) {
            Rebuild();
        }

        bool isPlayed = false;

        for (const uint32_t nodeIndex : m_slotNodes) {
            auto&& pNode = static_cast<const AnimationSlotNode*>(m_pProgram->GetNodes()[nodeIndex].pNode);
            auto&& pRuntime = static_cast<AnimationSlotRuntime*>(m_root.GetNodeRuntime(nodeIndex));
            if (pRuntime && pNode->GetSlotName() == slotName && pNode->Play(*pRuntime, clipPath)) {
                isPlayed = true;
            }
        }

        return isPlayed;
    }

    void AnimationGraphInstance::StopSlot(const SR_UTILS_NS::StringAtom slotName) {
        if (!IsActual()) {
            return;
        }

        for (const uint32_t nodeIndex : m_slotNodes) {
            auto&& pNode = static_cast<const AnimationSlotNode*>(m_pProgram->GetNodes()[nodeIndex].pNode);
            auto&& pRuntime = static_cast<AnimationSlotRuntime*>(m_root.GetNodeRuntime(nodeIndex));
            if (pRuntime && pNode->GetSlotName() == slotName) {
                pNode->Stop(*pRuntime);
            }
        }
    }

    bool AnimationGraphInstance::IsSlotPlaying(const SR_UTILS_NS::StringAtom slotName) const {
        if (!IsActual()) {
            return false;
        }

        for (const uint32_t nodeIndex : m_slotNodes) {
            auto&& pNode = static_cast<const AnimationSlotNode*>(m_pProgram->GetNodes()[nodeIndex].pNode);
            auto&& pRuntime = static_cast<const AnimationSlotRuntime*>(m_root.GetNodeRuntime(nodeIndex));
            if (pRuntime && pNode->GetSlotName() == slotName && pRuntime->isPlaying) {
                return true;
            }
        }

        return false;
    }

    AnimationNodeRuntime* AnimationGraphInstance::FindNodeRuntime(const uint32_t graphNodeId) const {
        if (!IsActual() || !m_pProgram) {
            return nullptr;
        }

        auto&& nodes = m_pProgram->GetNodes();
        for (uint32_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].graphNodeId == graphNodeId) {
                return m_root.GetNodeRuntime(i);
            }
        }

        return nullptr;
    }

    AnimationStateMachineRuntime* AnimationGraphInstance::FindStateMachineRuntime(const AnimationStateMachine* pMachine) const {
        if (!pMachine || !IsActual()) {
            return nullptr;
        }

        for (uint32_t i = 0; i < m_machineNodes.size(); ++i) {
            if (GetMachine(i) == pMachine) {
                return GetMachineRuntime(i);
            }
        }

        return nullptr;
    }
}
