//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationProgramRuntime.h>
#include <Graphics/Animations/AnimationValueNodes.h>

#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Reflection/Method.h>

namespace SR_ANIMATIONS_NS {
    AnimationProgramRuntime::~AnimationProgramRuntime() {
        Clear();
    }

    void AnimationProgramRuntime::Clear() {
        m_nodes.clear();
        m_values.clear();
        m_valueRuntimes.clear();
        m_pProgram = nullptr;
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

        for (uint32_t i = 0; i < programNodes.size(); ++i) {
            m_nodes[i].pRuntime = programNodes[i].pNode->CreateRuntime();
            if (programNodes[i].consumers > 1) {
                m_nodes[i].pCachedPose = new AnimationPose();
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

            for (uint32_t argument = 0; argument < op.argumentCount; ++argument) {
                AnimationScalar::Write(op.argumentKinds[argument], m_values[op.inputs[argument]], &arguments[argument]);
                pArguments[argument] = &arguments[argument];
            }

            op.pMethod->InvokeRaw(*op.pOwner, pArguments.data(), &result);
            m_values[op.output] = AnimationScalar::Read(op.resultKind, &result);
        }
    }

    void AnimationProgramRuntime::UpdateNode(UpdateContext& context, AnimationGraphInstance* pInstance, const uint32_t nodeIndex, const float_t weight) {
        auto&& state = m_nodes[nodeIndex];
        if (state.updatedFrame == context.frame) {
            return;
        }
        state.updatedFrame = context.frame;

        auto&& programNode = m_pProgram->GetNodes()[nodeIndex];
        programNode.pNode->Update(AnimationNodeContext(context, *this, pInstance, programNode, state.pRuntime.Get()), weight);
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
