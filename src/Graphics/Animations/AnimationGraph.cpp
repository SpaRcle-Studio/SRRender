//
// Created by Monika on 05.05.2023.
//

#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationPoseNodes.h>

#include <Codegen/AnimationGraph.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationGraph::AnimationGraph()
        : Super()
    {
        EnsurePoseGraph();
        AddNode(new AnimationOutputNode());
    }

    AnimationGraph::~AnimationGraph() = default;

    void AnimationGraph::EnsurePoseGraph() {
        if (!m_graph) {
            m_graph = new SR_FLUX_NS::FluxGraph();
        }
        m_graph->SetDomain(SR_FLUX_NS::FluxGraphDomain::Animation);
    }

    void AnimationGraph::OnPostLoad() {
        Super::OnPostLoad();
        EnsurePoseGraph();
        IncrementRevision();
        MarkParametersDirty();
    }

    void AnimationGraph::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        auto&& cloneGraph = static_cast<AnimationGraph&>(clone);
        cloneGraph.EnsurePoseGraph();
        cloneGraph.IncrementRevision();
        cloneGraph.MarkParametersDirty();
    }

    uint64_t AnimationGraph::GetRevision() const noexcept {
        const uint64_t poseGraphRevision = m_graph ? m_graph->GetRevision() : 0;
        if (poseGraphRevision != m_poseGraphRevision) {
            m_poseGraphRevision = poseGraphRevision;
            ++m_revision;
        }
        return m_revision;
    }

    const AnimationProgram* AnimationGraph::GetProgram() const {
        const uint64_t revision = GetRevision();
        if (m_programRevision != revision) {
            m_programRevision = revision;
            if (!m_graph || !m_program.Compile(*m_graph)) {
                m_program.Clear();
            }
        }
        return m_program.IsValid() ? &m_program : nullptr;
    }

    void AnimationGraph::AddParameter(const AnimationParameter& parameter) {
        m_parameters.emplace_back(parameter);
        MarkParametersDirty();
    }

    uint32_t AnimationGraph::AddNode(const SR_FLUX_NS::FluxNativeNode::Ptr& pNode, const SR_MATH_NS::FVector2& position) {
        SR_FLUX_NS::FluxGraphNode node;
        node.SetType(SR_FLUX_NS::FluxGraphNodeType::Native);
        node.SetNative(pNode);
        node.SetPosition(position);
        return m_graph->AddNode(node);
    }

    void AnimationGraph::Link(const uint32_t sourceNode, const uint32_t targetNode, const uint32_t targetPin) {
        SR_FLUX_NS::FluxGraphLink link;
        link.SetSourceNode(sourceNode);
        link.SetSourcePin(0);
        link.SetTargetNode(targetNode);
        link.SetTargetPin(targetPin);
        m_graph->AddLink(link);
    }

    void AnimationGraph::CreateEventGraph() {
        m_eventGraph = new SR_FLUX_NS::FluxGraph();
        m_eventGraph->SetDomain(SR_FLUX_NS::FluxGraphDomain::Logic);

        SR_FLUX_NS::FluxGraphNode update;
        update.SetType(SR_FLUX_NS::FluxGraphNodeType::Event);
        update.SetName("Update");
        SR_MAYBE_UNUSED const uint32_t updateId = m_eventGraph->AddNode(update);
    }

    uint32_t AnimationGraph::FindOutputNode() const {
        for (auto&& node : m_graph->GetNodes()) {
            if (dynamic_cast<const AnimationOutputNode*>(node.GetNative().Get())) {
                return node.GetId();
            }
        }
        return SR_ID_INVALID;
    }

    void AnimationGraph::SetSimpleClip(const SR_UTILS_NS::AssetSlot& clip) {
        SR_TRACY_ZONE;

        for (auto&& node : m_graph->GetNodes()) {
            if (auto&& pPlayer = dynamic_cast<AnimationClipPlayerNode*>(const_cast<SR_FLUX_NS::FluxNativeNode*>(node.GetNative().Get()))) {
                pPlayer->SetClip(clip);
                return;
            }
        }

        const uint32_t output = FindOutputNode();
        if (output == SR_ID_INVALID) {
            return;
        }

        auto&& pPlayer = new AnimationClipPlayerNode();
        pPlayer->SetClip(clip);
        Link(AddNode(pPlayer), output, 0);
    }

    void AnimationGraphAsset::OnAssetLoaded() {
        Super::OnAssetLoaded();

        if (!GetGraph()) {
            SetData(SR_UTILS_NS::AssetData::Ptr(new AnimationGraph()));
        }
    }

    AnimationGraph* AnimationGraphAsset::GetGraph() const {
        return dynamic_cast<AnimationGraph*>(const_cast<SR_UTILS_NS::AssetData*>(GetData().Get()));
    }
}
