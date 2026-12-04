//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationPoseNodes.h>

#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Reflection/ReflectedType.h>

namespace SR_ANIMATIONS_NS {
    void AnimationProgram::Clear() {
        m_nodes.clear();
        m_indices.clear();
        m_output = SR_ID_INVALID;
    }

    bool AnimationProgram::Compile(const SR_FLUX_NS::FluxGraph& graph) {
        SR_TRACY_ZONE;

        Clear();

        if (graph.GetDomain() != SR_FLUX_NS::FluxGraphDomain::Animation) {
            SR_ERROR("AnimationProgram::Compile() : pose graph must be in Animation domain!");
            return false;
        }

        SR_UTILS_NS::Vector<SR_UTILS_NS::String> errors;
        if (!graph.ValidateDomain(&errors)) {
            for (auto&& error : errors) {
                SR_ERROR("AnimationProgram::Compile() : {}", error);
            }
            return false;
        }

        uint32_t outputId = SR_ID_INVALID;
        for (auto&& node : graph.GetNodes()) {
            if (!dynamic_cast<const AnimationOutputNode*>(node.GetNative().Get())) {
                continue;
            }
            if (outputId != SR_ID_INVALID) {
                SR_ERROR("AnimationProgram::Compile() : pose graph has more than one Output node!");
                return false;
            }
            outputId = node.GetId();
        }

        if (outputId == SR_ID_INVALID) {
            SR_ERROR("AnimationProgram::Compile() : pose graph has no Output node!");
            return false;
        }

        const uint32_t output = CompileNode(graph, outputId);
        m_indices.clear();

        if (output == SR_ID_INVALID) {
            m_nodes.clear();
            return false;
        }

        m_output = output;
        return true;
    }

    uint32_t AnimationProgram::CompileNode(const SR_FLUX_NS::FluxGraph& graph, const uint32_t nodeId) {
        if (auto&& pIt = m_indices.find(nodeId); pIt != m_indices.end()) {
            if (pIt->second == SR_ID_INVALID) {
                SR_ERROR("AnimationProgram::Compile() : pose graph has a cycle through node {}!", nodeId);
            }
            return pIt->second;
        }

        auto&& pGraphNode = graph.GetNode(nodeId);
        auto&& pNode = pGraphNode ? dynamic_cast<const AnimationPoseNode*>(pGraphNode->GetNative().Get()) : nullptr;
        if (!pNode) {
            SR_ERROR("AnimationProgram::Compile() : node {} is not a pose node!", nodeId);
            return SR_ID_INVALID;
        }

        m_indices.emplace(nodeId, SR_ID_INVALID);

        SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin> inputPins;
        SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin> outputPins;
        pNode->GetPins(inputPins, outputPins);

        AnimationProgramNode programNode;
        programNode.pNode = pNode;
        programNode.graphNodeId = nodeId;
        programNode.inputs.resize(inputPins.size());

        auto&& pPoseType = SR_FLUX_NS::FluxNativeNode::GetPoseType();

        for (uint32_t pin = 0; pin < inputPins.size(); ++pin) {
            auto&& pLink = graph.FindInputLink(nodeId, pin);
            if (!pLink) {
                continue;
            }

            auto&& input = programNode.inputs[pin];

            if (inputPins[pin].pTypeInfo != pPoseType) {
                if (!CompileValue(graph, pLink->GetSourceNode(), input)) {
                    SR_ERROR("AnimationProgram::Compile() : unsupported value source of pin \"{}\" of node {}!", inputPins[pin].name, nodeId);
                    return SR_ID_INVALID;
                }
                continue;
            }

            const uint32_t source = CompileNode(graph, pLink->GetSourceNode());
            if (source == SR_ID_INVALID) {
                return SR_ID_INVALID;
            }

            input.node = source;
            ++m_nodes[source].consumers;
        }

        const auto index = static_cast<uint32_t>(m_nodes.size());
        m_nodes.emplace_back(std::move(programNode));
        m_indices.find(nodeId)->second = index;

        return index;
    }

    bool AnimationProgram::CompileValue(const SR_FLUX_NS::FluxGraph& graph, const uint32_t sourceNodeId, AnimationProgramInput& input) const {
        auto&& pSource = graph.GetNode(sourceNodeId);
        if (!pSource) {
            return false;
        }

        const SR_UTILS_NS::Reflection::Value* pValue = nullptr;

        switch (pSource->GetType()) {
            case SR_FLUX_NS::FluxGraphNodeType::Constant:
                pValue = &pSource->GetConstant();
                break;
            case SR_FLUX_NS::FluxGraphNodeType::ReadVariable:
                if (auto&& pIt = graph.GetVariables().find(pSource->GetName()); pIt != graph.GetVariables().end()) {
                    pValue = &pIt->second;
                }
                break;
            default:
                break;
        }

        if (!pValue || !pValue->IsValid()) {
            return false;
        }

        double_t value = 0.0;
        switch (pValue->GetTypeInfo().kind) {
            case SR_UTILS_NS::Reflection::TypeKind::Bool: value = *pValue->Cast<bool>() ? 1.0 : 0.0; break;
            case SR_UTILS_NS::Reflection::TypeKind::Int8: value = *pValue->Cast<int8_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::Int16: value = *pValue->Cast<int16_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::Int32: value = *pValue->Cast<int32_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::Int64: value = static_cast<double_t>(*pValue->Cast<int64_t>()); break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt8: value = *pValue->Cast<uint8_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt16: value = *pValue->Cast<uint16_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt32: value = *pValue->Cast<uint32_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt64: value = static_cast<double_t>(*pValue->Cast<uint64_t>()); break;
            case SR_UTILS_NS::Reflection::TypeKind::Float: value = *pValue->Cast<float_t>(); break;
            case SR_UTILS_NS::Reflection::TypeKind::Double: value = *pValue->Cast<double_t>(); break;
            default:
                return false;
        }

        input.hasValue = true;
        input.floatValue = static_cast<float_t>(value);
        input.intValue = static_cast<int32_t>(value);
        input.boolValue = !SR_EQUALS(value, 0.0);

        return true;
    }
}
