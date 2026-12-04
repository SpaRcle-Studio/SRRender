//
// Created by Monika on 06.05.2023.
//

#include <Graphics/Animations/AnimationGraphNode.h>
#include <Graphics/Animations/AnimationPose.h>
#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/Animations/AnimationGraphInstance.h>

#include <Codegen/AnimationGraphNode.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationGraphNode::AnimationGraphNode()
        : AnimationGraphNode(0, 0)
    { }

    AnimationGraphNode::AnimationGraphNode(uint16_t input, uint16_t output) {
        m_inputPins.resize(input);
        m_outputPins.resize(output);
    }

    AnimationGraphNode::~AnimationGraphNode() = default;

    void AnimationGraphNode::MarkGraphDirty() {
        if (m_graph) {
            m_graph->IncrementRevision();
        }
    }

    uint64_t AnimationGraphNode::GetIndex() const {
        SRAssert(m_graph);
        return m_graph->GetNodeIndex(this);
    }

    void AnimationGraphNode::ConnectTo(AnimationGraphNode* pNode, uint16_t fromPinIndex, uint16_t toPinIndex) {
        if (!pNode) {
            SRHalt("Invalid node!");
            return;
        }

        if (fromPinIndex >= m_outputPins.size()) {
            SRHalt("Out of range!");
            return;
        }

        if (toPinIndex >= pNode->m_inputPins.size()) {
            SRHalt("Out of range!");
            return;
        }

        m_outputPins[fromPinIndex].Connect(pNode->GetIndex(), toPinIndex);
        pNode->m_inputPins[toPinIndex].Connect(GetIndex(), fromPinIndex);
    }

    void AnimationGraphNode::OnNodeRemoved(AnimationGraphNode* pNode) {
        for (auto&& pin : m_inputPins) {
            if (pin.m_targetNodeIndex == pNode->GetIndex()) {
                pin.Disconnect();
            }
        }

        for (auto&& pin : m_outputPins) {
            if (pin.m_targetNodeIndex == pNode->GetIndex()) {
                pin.Disconnect();
            }
        }

        const auto index = m_graph->GetNodeIndex(pNode);
        for (auto&& pin : m_inputPins) {
            if (pin.m_targetNodeIndex > index) {
                --pin.m_targetNodeIndex;
            }
        }
        for (auto&& pin : m_outputPins) {
            if (pin.m_targetNodeIndex > index) {
                --pin.m_targetNodeIndex;
            }
        }
    }

    void AnimationGraphNode::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Serializable::CloneTo(clone);
        auto&& target = static_cast<AnimationGraphNode&>(clone);
        for (size_t i = 0; i < m_inputPins.size(); ++i) {
            target.m_inputPins[i].name = m_inputPins[i].name;
        }
        for (size_t i = 0; i < m_outputPins.size(); ++i) {
            target.m_outputPins[i].name = m_outputPins[i].name;
        }
    }

    void AnimationGraphNode::BreakLink(uint32_t inputPinIndex) {
        if (inputPinIndex >= m_inputPins.size()) {
            SRHalt("Out of range!");
            return;
        }

        auto&& link = m_inputPins[inputPinIndex];
        if (!link.IsConnected()) {
            return;
        }

        if (auto&& pNode = m_graph->GetNode(link.m_targetNodeIndex)) {
            if (link.m_targetPinIndex < pNode->m_outputPins.size()) {
                pNode->m_outputPins[link.m_targetPinIndex].Disconnect();
            }
        }

        link.Disconnect();
    }

    bool AnimationGraphNode::Update(UpdateContext& context) const {
        return false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationGraphNodeFinal::OnPostLoad() {
        Super::OnPostLoad();
        if (m_inputPins.empty()) {
            m_inputPins.emplace_back(AnimationLink());
        }
        m_inputPins[0].name = "Pose";
    }

    bool AnimationGraphNodeFinal::Update(UpdateContext& context) const {
        SR_TRACY_ZONE;

        if (m_inputPins.front().IsConnected()) {
            if (auto&& pNode = m_graph->GetNode(m_inputPins.front().m_targetNodeIndex)) {
                return pNode->Update(context);
            }
        }

        return false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    bool AnimationGraphNodeStateMachine::Update(UpdateContext& context) const {
        SR_TRACY_ZONE;

        if (!m_stateMachine || !context.pInstance) {
            return false;
        }

        auto&& pRuntime = context.pInstance->GetStateMachineRuntime(GetIndex());
        if (!pRuntime) {
            return false;
        }

        m_stateMachine->Update(context, *pRuntime);

        return true;
    }

    void AnimationGraphNodeStateMachine::SetSimpleClip(const SR_UTILS_NS::AssetSlot& clip) {
        SR_TRACY_ZONE;

        if (!m_stateMachine) {
            SetStateMachine(new AnimationStateMachine());
        }

        m_stateMachine->SetSimpleClip(clip);
    }

    AnimationGraphNodeStateMachine::~AnimationGraphNodeStateMachine() = default;

    void AnimationGraphNodeStateMachine::SetStateMachine(AnimationStateMachine* pMachine) {
        m_stateMachine.AutoFree();
        m_stateMachine = pMachine;
        if (m_stateMachine) {
            m_stateMachine->SetNode(this);
        }
        MarkGraphDirty();
    }

    AnimationGraphNodeStateMachine::AnimationGraphNodeStateMachine()
        : Super(0, 1)
    {
        SetStateMachine(new AnimationStateMachine());
    }

    void AnimationGraphNodeStateMachine::OnPostLoad() {
        Super::OnPostLoad();
        m_outputPins[0].name = "Pose";
        if (m_stateMachine) {
            m_stateMachine->SetNode(this);
        }
    }

    void AnimationGraphNodeStateMachine::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        if (auto&& pStateMachine = static_cast<AnimationGraphNodeStateMachine&>(clone).m_stateMachine) {
            pStateMachine->SetNode(static_cast<AnimationGraphNodeStateMachine*>(&clone));
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationGraphNodeExternalPose::AnimationGraphNodeExternalPose()
        : Super(0, 1)
    { }

    void AnimationGraphNodeExternalPose::OnPostLoad() {
        m_outputPins[0].name = "Pose";
        Super::OnPostLoad();
    }

    bool AnimationGraphNodeExternalPose::Update(UpdateContext& context) const {
        return false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationGraphNodeLinearBlend::AnimationGraphNodeLinearBlend()
        : Super(2, 1)
    { }

    void AnimationGraphNodeLinearBlend::OnPostLoad() {
        m_inputPins[0].name = "Pose A";
        m_inputPins[1].name = "Pose B";
        m_outputPins[0].name = "Pose";
        Super::OnPostLoad();
    }

    bool AnimationGraphNodeLinearBlend::Update(UpdateContext& context) const {
        SR_TRACY_ZONE;

        auto&& updateInput = [this, &context](uint32_t pinIndex) -> bool {
            if (pinIndex >= m_inputPins.size() || !m_inputPins[pinIndex].IsConnected()) {
                return false;
            }
            if (auto&& pNode = m_graph->GetNode(m_inputPins[pinIndex].m_targetNodeIndex)) {
                return pNode->Update(context);
            }
            return false;
        };

        if (SR_MATH_NS::IsEquals(m_blendFactor, 0.f)) {
            return updateInput(0);
        }

        if (SR_MATH_NS::IsEquals(m_blendFactor, 1.f)) {
            return updateInput(1);
        }

        AnimationPose* const pPose = context.pPose;
        if (!updateInput(0)) {
            return false;
        }

        auto&& pSecondPose = context.pPosePool->Acquire(pPose->GetBonesCount());
        pSecondPose->CopyFrom(*context.pReferencePose);

        context.pPose = pSecondPose;
        const bool hasSecondPose = updateInput(1);
        context.pPose = pPose;

        if (hasSecondPose) {
            pPose->BlendTo(*pSecondPose, m_blendFactor, m_blendMode);
        }

        context.pPosePool->Release(pSecondPose);

        return hasSecondPose;
    }
}
