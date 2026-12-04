//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationSubGraph.h>
#include <Graphics/Animations/AnimationPoseNodes.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Codegen/AnimationSubGraph.generated.hpp>

namespace SR_ANIMATIONS_NS {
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

    /// ----------------------------------------------------------------------------------------------------------------

    SR_FLUX_NS::FluxGraph::Ptr AnimationNestedGraph::Create() {
        SR_FLUX_NS::FluxGraph::Ptr pGraph = new SR_FLUX_NS::FluxGraph();
        pGraph->SetDomain(SR_FLUX_NS::FluxGraphDomain::Animation);

        SR_FLUX_NS::FluxGraphNode output;
        output.SetType(SR_FLUX_NS::FluxGraphNodeType::Native);
        output.SetNative(new AnimationOutputNode());
        output.SetPosition(SR_MATH_NS::FVector2(400.f, 0.f));
        SR_MAYBE_UNUSED const uint32_t outputId = pGraph->AddNode(output);

        return pGraph;
    }

    void AnimationNestedGraph::Ensure(SR_FLUX_NS::FluxGraph::Ptr& pGraph) {
        if (!pGraph) {
            pGraph = Create();
            return;
        }
        pGraph->SetDomain(SR_FLUX_NS::FluxGraphDomain::Animation);
    }

    void AnimationNestedGraph::Prepare(AnimationProgramCache& cache, const SR_FLUX_NS::FluxGraph* pGraph, const UpdateContext& context) {
        if (auto&& pProgram = cache.Get(pGraph)) {
            for (auto&& node : pProgram->GetNodes()) {
                node.pNode->Prepare(context);
            }
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationInputPoseNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        outputs.emplace_back(MakePosePin("Pose"));
    }

    void AnimationInputPoseNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        if (auto&& pParent = context.program.GetParentContext()) {
            pParent->UpdateInput(m_index, weight);
        }
    }

    bool AnimationInputPoseNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        auto&& pParent = context.program.GetParentContext();
        return pParent && pParent->EvaluateInput(m_index, pose);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationSubGraphNode::AnimationSubGraphNode()
        : Super()
        , m_graph(AnimationNestedGraph::Create())
    { }

    void AnimationSubGraphNode::OnPostLoad() {
        Super::OnPostLoad();
        AnimationNestedGraph::Ensure(m_graph);
    }

    SR_UTILS_NS::StringAtom AnimationSubGraphNode::GetTitle() const {
        static const SR_UTILS_NS::StringAtom title = "Sub-graph";
        return m_name.empty() ? title : m_name;
    }

    void AnimationSubGraphNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        for (uint32_t i = 0; i < m_inputCount; ++i) {
            inputs.emplace_back(MakePosePin(SR_FORMAT("Input {}", i)));
        }
        outputs.emplace_back(MakePosePin("Pose"));
    }

    AnimationNodeRuntime::Ptr AnimationSubGraphNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr(new AnimationSubGraphRuntime());
    }

    void AnimationSubGraphNode::Prepare(const UpdateContext& context) const {
        AnimationNestedGraph::Prepare(m_program, m_graph.Get(), context);
    }

    void AnimationSubGraphNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        auto&& runtime = context.GetRuntime<AnimationSubGraphRuntime>();

        auto&& pProgram = runtime.nested.Sync(m_program, m_graph.Get(), context.update);
        if (!pProgram) {
            return;
        }

        pProgram->SetParentContext(&context);
        pProgram->EvaluateValues(context.update);
        pProgram->UpdateNode(context.update, context.pInstance, pProgram->GetProgram()->GetOutput(), weight);
        pProgram->SetParentContext(nullptr);
    }

    bool AnimationSubGraphNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        auto&& runtime = context.GetRuntime<AnimationSubGraphRuntime>();

        auto&& pProgram = runtime.nested.Sync(m_program, m_graph.Get(), context.update);
        if (!pProgram) {
            return false;
        }

        pProgram->SetParentContext(&context);
        const bool result = pProgram->EvaluateNode(context.update, context.pInstance, pProgram->GetProgram()->GetOutput(), pose);
        pProgram->SetParentContext(nullptr);

        return result;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationGraphStateRuntime::Reset() {
        time = 0.f;
        lastFrame = SR_UINT64_MAX;
        nested.Reset();
    }

    float_t AnimationGraphStateRuntime::GetProgress() const noexcept {
        if (cycleDuration <= 0.f) {
            return 1.f;
        }
        return std::fmod(time, cycleDuration) / cycleDuration;
    }

    AnimationGraphState::AnimationGraphState()
        : Super()
        , m_graph(AnimationNestedGraph::Create())
    { }

    void AnimationGraphState::OnPostLoad() {
        Super::OnPostLoad();
        AnimationNestedGraph::Ensure(m_graph);
    }

    SR_UTILS_NS::StringAtom AnimationGraphState::GetDefaultStateName() const noexcept {
        static const SR_UTILS_NS::StringAtom name = "Graph";
        return name;
    }

    AnimationStateRuntime::Ptr AnimationGraphState::CreateRuntime() const {
        auto&& pRuntime = new AnimationGraphStateRuntime();
        pRuntime->cycleDuration = m_cycleDuration;
        return AnimationStateRuntime::Ptr(pRuntime);
    }

    void AnimationGraphState::Prepare(const UpdateContext& context) const {
        AnimationNestedGraph::Prepare(m_program, m_graph.Get(), context);
    }

    void AnimationGraphState::Update(UpdateContext& context, AnimationStateRuntime& runtime) const {
        auto&& stateRuntime = static_cast<AnimationGraphStateRuntime&>(runtime);
        stateRuntime.cycleDuration = m_cycleDuration;

        auto&& pProgram = stateRuntime.nested.Sync(m_program, m_graph.Get(), context);
        if (!pProgram) {
            return;
        }

        const uint32_t output = pProgram->GetProgram()->GetOutput();
        AnimationPose* const pPose = context.pPose;

        if (stateRuntime.lastFrame != context.frame) {
            stateRuntime.lastFrame = context.frame;
            stateRuntime.time += context.dt;

            context.pPose = nullptr;
            pProgram->EvaluateValues(context);
            pProgram->UpdateNode(context, context.pInstance, output, 1.f);
            context.pPose = pPose;
        }

        if (pPose) {
            SR_MAYBE_UNUSED const bool hasPose = pProgram->EvaluateNode(context, context.pInstance, output, *pPose);
        }
    }
}
