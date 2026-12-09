//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationPoseNodes.h>
#include <Graphics/Animations/AnimationValueNodes.h>

#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Flux/Graph/FluxCompileUtils.h>
#include <Utils/Reflection/Method.h>
#include <Utils/TypeTraits/Factory.h>

namespace SR_ANIMATIONS_NS {
    void AnimationProgram::Clear() {
        m_nodes.clear();
        m_valueOps.clear();
        m_initialValues.clear();
        m_indices.clear();
        m_valueSlots.clear();
        m_output = SR_ID_INVALID;
    }

    bool AnimationProgram::Compile(const SR_FLUX_NS::FluxGraph& graph, const AnimationProgramKind kind) {
        SR_TRACY_ZONE;

        Clear();

        if (graph.GetDomain() != SR_FLUX_NS::FluxGraphDomain::Animation) {
            SR_ERROR("AnimationProgram::Compile() : graph must be in Animation domain!");
            return false;
        }

        SR_UTILS_NS::Vector<SR_UTILS_NS::String> errors;
        if (!graph.ValidateDomain(&errors)) {
            for (auto&& error : errors) {
                SR_ERROR("AnimationProgram::Compile() : {}", error);
            }
            return false;
        }

        const SR_UTILS_NS::StringView outputName = kind == AnimationProgramKind::Rule ? "Transition Result" : "Output Pose";

        uint32_t outputId = SR_ID_INVALID;
        for (auto&& node : graph.GetNodes()) {
            auto&& pNative = node.GetNative().Get();
            const bool isOutput = kind == AnimationProgramKind::Rule
                ? dynamic_cast<const AnimationTransitionResultNode*>(pNative) != nullptr
                : dynamic_cast<const AnimationOutputNode*>(pNative) != nullptr;
            if (!isOutput) {
                continue;
            }
            if (outputId != SR_ID_INVALID) {
                SR_ERROR("AnimationProgram::Compile() : graph has more than one {} node!", outputName);
                return false;
            }
            outputId = node.GetId();
        }

        if (outputId == SR_ID_INVALID) {
            SR_ERROR("AnimationProgram::Compile() : graph has no {} node!", outputName);
            return false;
        }

        const uint32_t output = CompileNode(graph, outputId);
        m_indices.clear();
        m_valueSlots.clear();

        if (output == SR_ID_INVALID) {
            Clear();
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
                input.value = CompileValue(graph, pLink->GetSourceNode(), pLink->GetSourcePin());
                if (input.value == SR_ID_INVALID) {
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

    uint32_t AnimationProgram::CompileValue(const SR_FLUX_NS::FluxGraph& graph, const uint32_t nodeId, const uint32_t pin) {
        const uint64_t key = SR_FLUX_NS::MakeFluxValueKey(nodeId, pin);
        if (auto&& pIt = m_valueSlots.find(key); pIt != m_valueSlots.end()) {
            if (pIt->second == SR_ID_INVALID) {
                SR_ERROR("AnimationProgram::Compile() : values have a cycle through node {}!", nodeId);
            }
            return pIt->second;
        }

        auto&& pNode = graph.GetNode(nodeId);
        if (!pNode) {
            SR_ERROR("AnimationProgram::Compile() : value source {} is not found!", nodeId);
            return SR_ID_INVALID;
        }

        m_valueSlots.emplace(key, SR_ID_INVALID);

        uint32_t slot = SR_ID_INVALID;

        switch (pNode->GetType()) {
            case SR_FLUX_NS::FluxGraphNodeType::Constant: {
                float_t value = 0.f;
                if (ReadConstant(pNode->GetConstant(), value)) {
                    slot = AddConstant(value);
                }
                else {
                    SR_ERROR("AnimationProgram::Compile() : constant of node {} is not a number or bool!", nodeId);
                }
                break;
            }
            case SR_FLUX_NS::FluxGraphNodeType::ReadVariable: {
                float_t value = 0.f;
                auto&& pIt = graph.GetVariables().find(pNode->GetName());
                if (pIt != graph.GetVariables().end() && ReadConstant(pIt->second, value)) {
                    slot = AddConstant(value);
                }
                else {
                    SR_ERROR("AnimationProgram::Compile() : variable \"{}\" of node {} is not found or is not a number or bool!", pNode->GetName(), nodeId);
                }
                break;
            }
            case SR_FLUX_NS::FluxGraphNodeType::Evaluate:
                if (pin == 0) {
                    slot = CompileMethod(graph, *pNode);
                }
                else {
                    SR_ERROR("AnimationProgram::Compile() : output arguments of node {} are not supported in Animation domain!", nodeId);
                }
                break;
            case SR_FLUX_NS::FluxGraphNodeType::Native:
                if (auto&& pValueNode = dynamic_cast<const AnimationValueNode*>(pNode->GetNative().Get()); pValueNode && pin == 0) {
                    slot = CompileValueNode(graph, *pNode, *pValueNode);
                }
                else {
                    SR_ERROR("AnimationProgram::Compile() : node {} does not produce a value!", nodeId);
                }
                break;
            default:
                SR_ERROR("AnimationProgram::Compile() : node {} can not be a value source in Animation domain!", nodeId);
                break;
        }

        if (slot != SR_ID_INVALID) {
            m_valueSlots.find(key)->second = slot;
        }

        return slot;
    }

    uint32_t AnimationProgram::CompileMethod(const SR_FLUX_NS::FluxGraph& graph, const SR_FLUX_NS::FluxGraphNode& node) {
        const SR_FLUX_NS::FluxCallable callable = node.GetCallable();

        auto&& pMethod = callable.FindMethodMeta();
        if (!SR_FLUX_NS::IsSingletonCallable(callable) || !pMethod) {
            SR_ERROR("AnimationProgram::Compile() : method \"{}::{}\" of node {} is not found or its owner is not a singleton!", callable.object, callable.function, node.GetId());
            return SR_ID_INVALID;
        }

        const uint32_t count = pMethod->GetParamsCount();
        if (!SR_FLUX_NS::IsFluxScalarMethod(*pMethod) || count > AnimationValueOp::MaxInputs) {
            SR_ERROR("AnimationProgram::Compile() : method \"{}::{}\" of node {} must take and return only numbers or bool and have at most {} arguments!",
                callable.object, callable.function, node.GetId(), AnimationValueOp::MaxInputs);
            return SR_ID_INVALID;
        }

        AnimationValueOp op;
        op.pMethod = pMethod;
        op.pOwnerMeta = SR_UTILS_NS::Factory::Instance().GetType(callable.object);
        op.argumentCount = count;
        op.resultKind = pMethod->GetReturnType()->kind;

        const uint32_t firstPin = SR_FLUX_NS::GetFirstArgumentPin(SR_FLUX_NS::FluxGraphNodeType::Evaluate, callable);

        for (uint32_t i = 0; i < count; ++i) {
            op.argumentKinds[i] = pMethod->GetParam(i).pTypeInfo->kind;

            if (auto&& pLink = graph.FindInputLink(node.GetId(), firstPin + i)) {
                op.inputs[i] = CompileValue(graph, pLink->GetSourceNode(), pLink->GetSourcePin());
                if (op.inputs[i] == SR_ID_INVALID) {
                    return SR_ID_INVALID;
                }
            }
            else {
                op.inputs[i] = AddConstant(0.f);
            }
        }

        op.output = AddConstant(0.f);
        m_valueOps.emplace_back(op);

        return op.output;
    }

    uint32_t AnimationProgram::CompileValueNode(const SR_FLUX_NS::FluxGraph& graph, const SR_FLUX_NS::FluxGraphNode& node, const AnimationValueNode& valueNode) {
        SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin> inputPins;
        SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin> outputPins;
        valueNode.GetPins(inputPins, outputPins);

        if (inputPins.size() > AnimationValueOp::MaxInputs) {
            SR_ERROR("AnimationProgram::Compile() : value node {} has too many inputs!", node.GetId());
            return SR_ID_INVALID;
        }

        AnimationValueOp op;
        op.pNode = &valueNode;

        for (uint32_t pin = 0; pin < inputPins.size(); ++pin) {
            if (auto&& pLink = graph.FindInputLink(node.GetId(), pin)) {
                op.inputs[pin] = CompileValue(graph, pLink->GetSourceNode(), pLink->GetSourcePin());
                if (op.inputs[pin] == SR_ID_INVALID) {
                    return SR_ID_INVALID;
                }
            }
        }

        op.output = AddConstant(0.f);
        m_valueOps.emplace_back(op);

        return op.output;
    }

    uint32_t AnimationProgram::AddConstant(const float_t value) {
        m_initialValues.emplace_back(value);
        return static_cast<uint32_t>(m_initialValues.size() - 1);
    }

    bool AnimationProgram::ReadConstant(const SR_UTILS_NS::Reflection::Value& value, float_t& result) {
        if (!value.IsValid() || !SR_FLUX_NS::IsFluxScalarType(&value.GetTypeInfo())) {
            return false;
        }

        result = AnimationScalar::Read(value.GetTypeInfo().kind, value.Cast<void>());
        return true;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    template<typename T> T AnimationScalar::ToInteger(const float_t value) {
        const double_t rounded = std::round(static_cast<double_t>(value));
        if (std::isnan(rounded)) {
            return 0;
        }

        const auto lowest = static_cast<double_t>(std::numeric_limits<T>::lowest());
        /// max + 1 - степень двойки, точно представимая в double, в отличие от самого max у 64-битных типов
        const double_t upperBound = static_cast<double_t>(std::numeric_limits<T>::max() / 2 + 1) * 2.0;

        if (rounded <= lowest) {
            return std::numeric_limits<T>::lowest();
        }

        if (rounded >= upperBound) {
            return std::numeric_limits<T>::max();
        }

        return static_cast<T>(rounded);
    }

    void AnimationScalar::Write(const SR_UTILS_NS::Reflection::TypeKind kind, const float_t value, void* pData) {
        switch (kind) {
            case SR_UTILS_NS::Reflection::TypeKind::Bool:
                *static_cast<bool*>(pData) = !SR_EQUALS(value, 0.f);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::Int8:
                *static_cast<int8_t*>(pData) = ToInteger<int8_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::Int16:
                *static_cast<int16_t*>(pData) = ToInteger<int16_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::Int32:
                *static_cast<int32_t*>(pData) = ToInteger<int32_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::Int64:
                *static_cast<int64_t*>(pData) = ToInteger<int64_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt8:
                *static_cast<uint8_t*>(pData) = ToInteger<uint8_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt16:
                *static_cast<uint16_t*>(pData) = ToInteger<uint16_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt32:
                *static_cast<uint32_t*>(pData) = ToInteger<uint32_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::UInt64:
                *static_cast<uint64_t*>(pData) = ToInteger<uint64_t>(value);
                break;
            case SR_UTILS_NS::Reflection::TypeKind::Float:
                *static_cast<float_t*>(pData) = value;
                break;
            case SR_UTILS_NS::Reflection::TypeKind::Double:
                *static_cast<double_t*>(pData) = value;
                break;
            default:
                break;
        }
    }

    float_t AnimationScalar::Read(const SR_UTILS_NS::Reflection::TypeKind kind, const void* pData) {
        switch (kind) {
            case SR_UTILS_NS::Reflection::TypeKind::Bool: return *static_cast<const bool*>(pData) ? 1.f : 0.f;
            case SR_UTILS_NS::Reflection::TypeKind::Int8: return *static_cast<const int8_t*>(pData);
            case SR_UTILS_NS::Reflection::TypeKind::Int16: return *static_cast<const int16_t*>(pData);
            case SR_UTILS_NS::Reflection::TypeKind::Int32: return static_cast<float_t>(*static_cast<const int32_t*>(pData));
            case SR_UTILS_NS::Reflection::TypeKind::Int64: return static_cast<float_t>(*static_cast<const int64_t*>(pData));
            case SR_UTILS_NS::Reflection::TypeKind::UInt8: return *static_cast<const uint8_t*>(pData);
            case SR_UTILS_NS::Reflection::TypeKind::UInt16: return *static_cast<const uint16_t*>(pData);
            case SR_UTILS_NS::Reflection::TypeKind::UInt32: return static_cast<float_t>(*static_cast<const uint32_t*>(pData));
            case SR_UTILS_NS::Reflection::TypeKind::UInt64: return static_cast<float_t>(*static_cast<const uint64_t*>(pData));
            case SR_UTILS_NS::Reflection::TypeKind::Float: return *static_cast<const float_t*>(pData);
            case SR_UTILS_NS::Reflection::TypeKind::Double: return static_cast<float_t>(*static_cast<const double_t*>(pData));
            default:
                return 0.f;
        }
    }
}
