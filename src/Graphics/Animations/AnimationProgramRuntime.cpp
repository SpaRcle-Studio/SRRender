//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationProgramRuntime.h>
#include <Graphics/Animations/AnimationValueNodes.h>
#include <Graphics/Animations/AnimationSubGraph.h>

#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Common/Singleton.h>
#include <Utils/Reflection/Method.h>

namespace SR_ANIMATIONS_NS {
    AnimationProgramRuntime::~AnimationProgramRuntime() {
        Clear();
    }

    void AnimationProgramRuntime::Clear() {
        m_nodes.clear();
        m_values.clear();
        m_valueRuntimes.clear();
        m_valueOwners.clear();
        m_parentInputs.clear();
        m_pProgram = nullptr;
    }

    void AnimationProgramRuntime::Reset() {
        for (auto&& state : m_nodes) {
            if (state.pRuntime) {
                state.pRuntime->Reset();
            }
            state.updatedFrame = SR_UINT64_MAX;
            state.evaluatedFrame = SR_UINT64_MAX;
            state.requestedFrame = SR_UINT64_MAX;
            state.requestedWeight = 0.f;
            state.cachedResult = false;
        }

        for (auto&& pRuntime : m_valueRuntimes) {
            if (pRuntime) {
                pRuntime->Reset();
            }
        }

        for (auto&& input : m_parentInputs) {
            input.evaluatedFrame = SR_UINT64_MAX;
            input.cachedResult = false;
        }

        if (!m_pProgram) {
            return;
        }

        /// программа могла быть пересобрана на месте: тогда рантайм пересоздаст Sync
        auto&& initialValues = m_pProgram->GetInitialValues();
        if (initialValues.size() == m_values.size()) {
            for (uint32_t i = 0; i < m_values.size(); ++i) {
                m_values[i] = initialValues[i];
            }
        }
    }

    void AnimationProgramRuntime::Build(const AnimationProgram* pProgram) {
        SR_TRACY_ZONE;

        Clear();

        m_pProgram = pProgram;
        if (!m_pProgram) {
            return;
        }

        auto&& programNodes = m_pProgram->GetNodes();
        m_nodes.resize(programNodes.size());

        SR_UTILS_NS::Vector<uint32_t> parentInputReaders;

        for (uint32_t i = 0; i < programNodes.size(); ++i) {
            m_nodes[i].pRuntime = programNodes[i].pNode->CreateRuntime();
            if (programNodes[i].consumers > 1) {
                m_nodes[i].pCachedPose = new AnimationPose();
            }

            if (auto&& pInputPose = dynamic_cast<const AnimationInputPoseNode*>(programNodes[i].pNode)) {
                const uint32_t index = pInputPose->GetIndex();
                if (index >= parentInputReaders.size()) {
                    parentInputReaders.resize(index + 1, 0);
                }
                ++parentInputReaders[index];
            }
        }

        m_parentInputs.resize(parentInputReaders.size());
        for (uint32_t i = 0; i < parentInputReaders.size(); ++i) {
            if (parentInputReaders[i] > 1) {
                m_parentInputs[i].pCachedPose = new AnimationPose();
            }
        }

        m_values = m_pProgram->GetInitialValues();

        auto&& valueOps = m_pProgram->GetValueOps();
        m_valueRuntimes.resize(valueOps.size());
        m_valueOwners.resize(valueOps.size(), nullptr);
        for (uint32_t i = 0; i < valueOps.size(); ++i) {
            if (valueOps[i].pNode) {
                m_valueRuntimes[i] = valueOps[i].pNode->CreateRuntime();
            }
            else {
                m_valueOwners[i] = SR_UTILS_NS::GetSingletonManager()->GetSingletonMeta(valueOps[i].ownerHash);
            }
        }
    }

    void AnimationProgramRuntime::Prepare(const UpdateContext& context) const {
        SR_TRACY_ZONE;

        if (!m_pProgram) {
            return;
        }

        for (auto&& node : m_pProgram->GetNodes()) {
            node.pNode->Prepare(context);
        }
    }

    void AnimationProgramRuntime::EvaluateValues(UpdateContext& context) {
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

            auto&& pOwner = m_valueOwners[i];
            if (!pOwner) SR_UNLIKELY_ATTRIBUTE {
                pOwner = SR_UTILS_NS::GetSingletonManager()->GetSingletonMeta(op.ownerHash);
                if (!pOwner) {
                    m_values[op.output] = 0.f;
                    continue;
                }
            }

            for (uint32_t argument = 0; argument < op.argumentCount; ++argument) {
                AnimationScalar::Write(op.argumentKinds[argument], m_values[op.inputs[argument]], &arguments[argument]);
                pArguments[argument] = &arguments[argument];
            }

            op.pMethod->InvokeRaw(*pOwner, pArguments.data(), &result);
            m_values[op.output] = AnimationScalar::Read(op.resultKind, &result);
        }
    }

    void AnimationProgramRuntime::RequestNode(const uint64_t frame, const uint32_t nodeIndex, const float_t weight) {
        auto&& state = m_nodes[nodeIndex];
        if (state.requestedFrame != frame) {
            state.requestedFrame = frame;
            state.requestedWeight = weight;
            return;
        }
        state.requestedWeight = SR_MAX(state.requestedWeight, weight);
    }

    void AnimationProgramRuntime::UpdateNode(UpdateContext& context, AnimationGraphInstance* pInstance, const uint32_t nodeIndex, const float_t weight) {
        if (m_nodes[nodeIndex].updatedFrame == context.frame) {
            return;
        }

        RequestNode(context.frame, nodeIndex, weight);

        /// входы в программе раньше потребителей: к обратному проходу все потребители узла уже запросили его со своими весами
        auto&& programNodes = m_pProgram->GetNodes();
        for (uint32_t i = nodeIndex + 1; i-- > 0; ) {
            auto&& state = m_nodes[i];
            if (state.requestedFrame != context.frame || state.updatedFrame == context.frame) {
                continue;
            }
            state.updatedFrame = context.frame;

            auto&& programNode = programNodes[i];
            programNode.pNode->Update(AnimationNodeContext(context, *this, pInstance, programNode, state.pRuntime.Get()), state.requestedWeight);
        }
    }

    bool AnimationProgramRuntime::EvaluateNode(UpdateContext& context, AnimationGraphInstance* pInstance, const uint32_t nodeIndex, AnimationPose& pose) {
        auto&& state = m_nodes[nodeIndex];

        if (state.pCachedPose && state.evaluatedFrame == context.frame) {
            if (state.cachedResult) {
                pose.CopyFrom(*state.pCachedPose);
            }
            return state.cachedResult;
        }

        /// узел, вход которого не обновил потребитель, обновляется перед вычислением позы
        UpdateNode(context, pInstance, nodeIndex, 1.f);

        auto&& programNode = m_pProgram->GetNodes()[nodeIndex];
        const bool result = programNode.pNode->Evaluate(AnimationNodeContext(context, *this, pInstance, programNode, state.pRuntime.Get()), pose);

        if (state.pCachedPose) {
            state.evaluatedFrame = context.frame;
            state.cachedResult = result;
            if (result) {
                state.pCachedPose->CopyFrom(pose);
            }
        }

        return result;
    }

    bool AnimationProgramRuntime::EvaluateParentInput(UpdateContext& context, const uint32_t index, AnimationPose& pose) {
        if (!m_pParent) {
            return false;
        }

        if (index >= m_parentInputs.size() || !m_parentInputs[index].pCachedPose) {
            return m_pParent->EvaluateInput(index, pose);
        }

        auto&& input = m_parentInputs[index];

        if (input.evaluatedFrame == context.frame) {
            if (input.cachedResult) {
                pose.CopyFrom(*input.pCachedPose);
            }
            return input.cachedResult;
        }

        input.evaluatedFrame = context.frame;
        input.cachedResult = m_pParent->EvaluateInput(index, pose);
        if (input.cachedResult) {
            input.pCachedPose->CopyFrom(pose);
        }

        return input.cachedResult;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    const AnimationProgram* AnimationProgramCache::Get(const SR_FLUX_NS::FluxGraph* pGraph) {
        if (!pGraph) {
            return nullptr;
        }

        if (m_pGraph != pGraph || m_graphRevision != pGraph->GetRevision()) {
            m_pGraph = pGraph;
            m_graphRevision = pGraph->GetRevision();
            ++m_buildId;
            if (!m_program.Compile(*pGraph, m_kind)) {
                m_program.Clear();
            }
        }

        return m_program.IsValid() ? &m_program : nullptr;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationProgramRuntime* AnimationNestedGraphRuntime::Sync(AnimationProgramCache& cache, const SR_FLUX_NS::FluxGraph* pGraph, const UpdateContext& context) {
        auto&& pProgram = cache.Get(pGraph);
        if (!pProgram) {
            m_program.Clear();
            m_buildId = SR_UINT64_MAX;
            return nullptr;
        }

        if (m_buildId != cache.GetBuildId() || m_program.GetProgram() != pProgram) {
            m_buildId = cache.GetBuildId();
            m_program.Build(pProgram);
            m_program.Prepare(context);
        }

        return &m_program;
    }
}
