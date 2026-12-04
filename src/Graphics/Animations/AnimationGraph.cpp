//
// Created by Monika on 05.05.2023.
//

#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/Animator.h>

#include <Utils/ECS/Transform.h>
#include <Utils/ECS/GameObject.h>

#include <Codegen/AnimationGraph.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationGraph::AnimationGraph()
        : Super()
    {
        m_nodes.emplace_back(SRNew<AnimationGraphNodeFinal>());
    }

    AnimationGraph::~AnimationGraph() {
        m_nodes.clear();
        SetAsset(nullptr);
    }

    uint64_t AnimationGraph::GetNodeIndex(const AnimationGraphNode* pNode) const {
        for (uint32_t i = 0; i < m_nodes.size(); ++i) {
            if (m_nodes[i] == pNode) {
                return i;
            }
        }

        SRHalt("Node not found!");
        return SR_ID_INVALID;
    }

    AnimationGraphNode* AnimationGraph::GetFinal() const {
        if (m_nodes.empty()) {
            SRHaltOnce("AnimationGraph::GetFinal() : no nodes in graph!");
            return nullptr;
        }
        if (m_nodes.front()->GetMeta() != AnimationGraphNodeFinal::GetMetaStatic()) {
            SRHaltOnce("AnimationGraph::GetFinal() : first node is not final!");
            return nullptr;
        }
        return const_cast<AnimationGraphNode*>(m_nodes.front().Get());
    }

    AnimationGraphNode* AnimationGraph::GetNode(uint64_t index) const {
        if (index < m_nodes.size()) {
            return const_cast<AnimationGraphNode*>(m_nodes.at(index).Get());
        }

        SRHaltOnce("Out of range!");

        return nullptr;
    }

    void AnimationGraph::SetAsset(AnimationGraphAsset* pAsset) {
        if (m_pAsset) {
            m_pAsset->RemoveUsePoint();
        }
        m_pAsset = pAsset;
        if (m_pAsset) {
            m_pAsset->AddUsePoint();
        }
    }

    void AnimationGraph::OnPostLoad() {
        Super::OnPostLoad();

        if (m_nodes.empty() || m_nodes.front()->GetMeta() != AnimationGraphNodeFinal::GetMetaStatic()) {
            SR_ERROR("AnimationGraph::OnPostLoad() : broken graph! Final node is nullptr! Trying to fix...");
            RemoveNodes(AnimationGraphNodeFinal::GetMetaStatic()->GetFactoryName());
            m_nodes.insert(m_nodes.begin(), SRNew<AnimationGraphNodeFinal>());
        }

        for (auto&& pNode : m_nodes) {
            pNode->SetGraph(this);
        }

        IncrementRevision();
    }

    void AnimationGraph::ForEachNode(const SR_HTYPES_NS::Function<void(AnimationGraphNode&)>& callback) {
        SR_TRACY_ZONE;
        for (auto&& pNode : m_nodes) {
            if (!pNode) {
                continue;
            }
            callback(*pNode);
        }
    }

    void AnimationGraph::ForEachNode(const SR_HTYPES_NS::Function<void(const AnimationGraphNode&)>& callback) const {
        for (auto&& pNode : m_nodes) {
            if (!pNode) {
                continue;
            }
            callback(*pNode);
        }
    }

    void AnimationGraph::SetSimpleClip(const SR_HTYPES_NS::Ref<AnimationClip>& pClip) {
        SR_TRACY_ZONE;

        if (m_nodes.empty()) {
            m_nodes.emplace_back(SRNew<AnimationGraphNodeFinal>());
        }

        if (m_nodes.size() < 2) {
            m_nodes.emplace_back(SRNew<AnimationGraphNodeStateMachine>());
        }

        if (m_nodes[1]->GetMeta() != AnimationGraphNodeStateMachine::GetMetaStatic()) {
            m_nodes[1] = SRNew<AnimationGraphNodeStateMachine>();
        }

        m_nodes.resize(2);

        m_nodes[0]->SetGraph(this);
        m_nodes[1]->SetGraph(this);

        m_nodes[1].StaticCast<AnimationGraphNodeStateMachine>()->SetSimpleClip(pClip);

        m_nodes[0]->ClearInputPins();
        m_nodes[0]->ClearOutputPins();

        m_nodes[1]->ClearInputPins();
        m_nodes[1]->ClearOutputPins();

        m_nodes[0]->AddInputPin(AnimationLink(1, 0));

        IncrementRevision();
    }

    void AnimationGraph::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        auto&& cloneGraph = static_cast<AnimationGraph&>(clone);
        for (auto&& pNode : cloneGraph.m_nodes) {
            pNode->SetGraph(&cloneGraph);
        }
        cloneGraph.SetAsset(m_pAsset);
        cloneGraph.IncrementRevision();
    }

    const SR_UTILS_NS::Path& AnimationGraph::GetPath() const noexcept {
        if (auto&& pAsset = GetAsset()) {
            return pAsset->GetResourcePath();
        }
        static const SR_UTILS_NS::Path emptyPath;
        return emptyPath;
    }

    bool AnimationGraph::RemoveNode(uint64_t index) {
        if (index >= m_nodes.size()) {
            SRHalt("AnimationGraph::RemoveNode() : index out of range!");
            return true;
        }

        if (GetFinal() == m_nodes[index].Get()) {
            return false;
        }

        /// remove links to this node
        for (auto&& pNode : m_nodes) {
            if (pNode == m_nodes[index]) {
                continue;
            }
            pNode->OnNodeRemoved(m_nodes[index].Get());
        }

        m_nodes.erase(m_nodes.begin() + index);
        IncrementRevision();

        return true;
    }

    bool AnimationGraph::RemoveNode(AnimationGraphNode* pNode) {
        if (!SRVerify(pNode)) {
            return false;
        }
        return RemoveNode(GetNodeIndex(pNode));
    }

    bool AnimationGraph::RemoveNodes(SR_UTILS_NS::StringAtom name) {
        SR_UTILS_NS::SmallVector<AnimationGraphNode*, 16> nodesToRemove;
        for (auto&& pNode : m_nodes) {
            if (pNode->GetMeta()->GetFactoryName() == name) {
                nodesToRemove.emplace_back(pNode.Get());
            }
        }
        for (auto&& pNode : nodesToRemove) {
            RemoveNode(pNode);
        }
        return !nodesToRemove.empty();
    }

    const AnimationGraph& AnimationGraphAsset::GetData() const noexcept {
        return *GetDataPtr();
    }

    AnimationGraph& AnimationGraphAsset::GetDataMutable() const noexcept {
        return *GetDataPtr();
    }

    const AnimationGraph::Ptr& AnimationGraphAsset::GetDataPtr() const noexcept {
        if (!m_data) {
            m_data = new AnimationGraph();
        }
        m_data->SetOwnerAsset(const_cast<AnimationGraphAsset*>(this));
        return m_data;
    }

    AnimationGraphAsset::AnimationGraphAsset() {
        m_data = new AnimationGraph();
        m_data->SetOwnerAsset(this);
    }

    void AnimationGraphAsset::OnAssetLoaded() {
        Super::OnAssetLoaded();
        if (m_data) {
            m_data->SetOwnerAsset(this);
        }
    }

    AnimationGraphAsset::~AnimationGraphAsset() {
        if (m_data) {
            m_data->SetOwnerAsset(nullptr);
        }
    }
}