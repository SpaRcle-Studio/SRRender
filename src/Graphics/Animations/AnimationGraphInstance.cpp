//
// Created by Monika on 05.12.2026.
//

#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/AnimationPoseNodes.h>
#include <Graphics/Animations/AnimationValueNodes.h>
#include <Graphics/Animations/Skeleton.h>

#include <Utils/Reflection/Method.h>

namespace SR_ANIMATIONS_NS {
    AnimationGraphInstance::AnimationGraphInstance(const AnimationGraph::Ptr& pGraph)
        : m_graph(pGraph)
    {
        Rebuild();
    }

    AnimationGraphInstance::~AnimationGraphInstance() {
        m_nodes.clear();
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

    void AnimationGraphInstance::PrepareNodes(const UpdateContext& context) const {
        SR_TRACY_ZONE;

        if (!m_pProgram) {
            return;
        }

        for (auto&& node : m_pProgram->GetNodes()) {
            node.pNode->Prepare(context);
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

        m_nodes.clear();
        m_machineNodes.clear();
        m_values.clear();
        m_valueRuntimes.clear();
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

        auto&& programNodes = m_pProgram->GetNodes();
        m_nodes.resize(programNodes.size());

        for (uint32_t i = 0; i < programNodes.size(); ++i) {
            auto&& programNode = programNodes[i];
            m_nodes[i].pRuntime = programNode.pNode->CreateRuntime();

            if (programNode.consumers > 1) {
                m_nodes[i].pCachedPose = new AnimationPose();
            }

            if (dynamic_cast<const AnimationStateMachineNode*>(programNode.pNode)) {
                m_machineNodes.emplace_back(i);
            }
        }

        m_values = m_pProgram->GetInitialValues();

        auto&& valueOps = m_pProgram->GetValueOps();
        m_valueRuntimes.resize(valueOps.size());
        for (uint32_t i = 0; i < valueOps.size(); ++i) {
            if (valueOps[i].pNode) {
                m_valueRuntimes[i] = valueOps[i].pNode->CreateRuntime();
            }
        }
    }

    void AnimationGraphInstance::EvaluateValues(UpdateContext& context) {
        if (!m_pProgram) {
            return;
        }

        auto&& valueOps = m_pProgram->GetValueOps();

        std::array<uint64_t, AnimationValueOp::MaxInputs> arguments = { };
        std::array<void*, AnimationValueOp::MaxInputs> pArguments = { };
        uint64_t result = 0;

        for (uint32_t i = 0; i < valueOps.size(); ++i) {
            auto&& op = valueOps[i];

            if (op.pNode) {
                m_values[op.output] = op.pNode->Compute(AnimationValueContext(context, op, m_values.data(), m_valueRuntimes[i].Get()));
                continue;
            }

            for (uint32_t argument = 0; argument < op.argumentCount; ++argument) {
                AnimationScalar::Write(op.argumentKinds[argument], m_values[op.inputs[argument]], &arguments[argument]);
                pArguments[argument] = &arguments[argument];
            }

            op.pMethod->InvokeRaw(*op.pOwner, pArguments.data(), &result);
            m_values[op.output] = AnimationScalar::Read(op.resultKind, &result);
        }
    }

    void AnimationGraphInstance::UpdateNode(UpdateContext& context, const uint32_t nodeIndex, const float_t weight) {
        auto&& state = m_nodes[nodeIndex];
        if (state.updatedFrame == context.frame) {
            return;
        }
        state.updatedFrame = context.frame;

        auto&& programNode = m_pProgram->GetNodes()[nodeIndex];
        programNode.pNode->Update(AnimationNodeContext(context, *this, programNode, state.pRuntime.Get()), weight);
    }

    bool AnimationGraphInstance::EvaluateNode(UpdateContext& context, const uint32_t nodeIndex, AnimationPose& pose) {
        auto&& state = m_nodes[nodeIndex];

        if (state.pCachedPose && state.evaluatedFrame == context.frame) {
            if (state.cachedResult) {
                pose.CopyFrom(*state.pCachedPose);
            }
            return state.cachedResult;
        }

        /// узел, вход которого не обновил потребитель, обновляется перед вычислением позы
        UpdateNode(context, nodeIndex, 1.f);

        auto&& programNode = m_pProgram->GetNodes()[nodeIndex];
        const bool result = programNode.pNode->Evaluate(AnimationNodeContext(context, *this, programNode, state.pRuntime.Get()), pose);

        if (state.pCachedPose) {
            state.evaluatedFrame = context.frame;
            state.cachedResult = result;
            if (result) {
                state.pCachedPose->CopyFrom(pose);
            }
        }

        return result;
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
            PrepareNodes(context);
            m_isPrepared = true;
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
        context.pPose = nullptr;
        context.pPosePool = &m_posePool;
        context.pReferencePose = &referencePose;
        context.pAnimatedBones = &m_animatedBones;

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
        auto&& pRuntime = static_cast<AnimationStateMachineNodeRuntime*>(m_nodes[m_machineNodes[machineIndex]].pRuntime.Get());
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
