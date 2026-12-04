//
// Created by Monika on 05.12.2026.
//

#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/Skeleton.h>

namespace SR_ANIMATIONS_NS {
    AnimationGraphInstance::AnimationGraphInstance(const AnimationGraph::Ptr& pGraph)
        : m_graph(pGraph)
        , m_parameters(SRNew<IAnimationDataSet>())
    {
        Rebuild();
    }

    AnimationGraphInstance::~AnimationGraphInstance() {
        m_stateMachines.clear();
        m_parameters.Reset();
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

        if (m_isBuilt) {
            m_parameters->AddMissingParametersFrom(*m_graph);
        }
        else {
            m_parameters->CopyParametersFrom(*m_graph);
            m_isBuilt = true;
        }

        auto&& nodes = m_graph->GetNodes();
        m_stateMachines.resize(nodes.size());

        for (uint32_t i = 0; i < nodes.size(); ++i) {
            if (!nodes[i] || nodes[i]->GetMeta() != AnimationGraphNodeStateMachine::GetMetaStatic()) {
                continue;
            }

            auto&& pMachine = nodes[i].StaticCast<AnimationGraphNodeStateMachine>()->GetMachine();
            if (pMachine) {
                m_stateMachines[i] = pMachine->CreateRuntime(m_parameters.Get());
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
        context.pPose = &m_pose;
        context.pPosePool = &m_posePool;
        context.pReferencePose = &referencePose;
        context.pAnimatedBones = &m_animatedBones;

        if (pFinal->Update(context)) {
            context.pSkeleton->ApplyPose(m_pose, m_animatedBones, context.tolerance);
        }
    }

    void AnimationGraphInstance::FastForwardState(SR_UTILS_NS::StringAtom stateName) {
        if (!IsActual()) {
            Rebuild();
        }

        auto&& nodes = m_graph->GetNodes();
        for (uint32_t i = 0; i < nodes.size() && i < m_stateMachines.size(); ++i) {
            if (!m_stateMachines[i]) {
                continue;
            }

            auto&& pMachine = nodes[i].StaticCast<AnimationGraphNodeStateMachine>()->GetMachine();
            const uint32_t stateIndex = pMachine->FindStateIndex(stateName);
            if (stateIndex != SR_ID_INVALID) {
                pMachine->FastForwardState(stateIndex, *m_stateMachines[i]);
            }
        }
    }

    bool AnimationGraphInstance::IsStateActive(SR_UTILS_NS::StringAtom stateName) const {
        if (!IsActual()) {
            return false;
        }

        auto&& nodes = m_graph->GetNodes();
        for (uint32_t i = 0; i < nodes.size() && i < m_stateMachines.size(); ++i) {
            if (!m_stateMachines[i]) {
                continue;
            }

            auto&& pMachine = nodes[i].StaticCast<AnimationGraphNodeStateMachine>()->GetMachine();
            if (pMachine->IsStateActive(stateName, *m_stateMachines[i])) {
                return true;
            }
        }

        return false;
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
