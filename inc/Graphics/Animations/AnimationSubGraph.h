//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_SUB_GRAPH_H
#define SR_ENGINE_GRAPHICS_ANIMATION_SUB_GRAPH_H

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationProgramRuntime.h>
#include <Graphics/Animations/AnimationState.h>

#include <Utils/Flux/Graph/FluxGraph.h>

namespace SR_ANIMATIONS_NS {
    /// Исполнение вложенного графа позы в экземпляре: пересобирается, когда программа графа собрана заново
    class SR_GRAPHICS_DLL_API AnimationNestedGraphRuntime final : public SR_UTILS_NS::NonCopyable {
    public:
        /// nullptr - граф с ошибками
        SR_NODISCARD AnimationProgramRuntime* Sync(AnimationProgramCache& cache, const SR_FLUX_NS::FluxGraph* pGraph, const UpdateContext& context);
        /// Следующий Sync создаст рантайм узлов заново
        void Reset() noexcept { m_buildId = SR_UINT64_MAX; }

    private:
        AnimationProgramRuntime m_program;
        uint64_t m_buildId = SR_UINT64_MAX;

    };

    /// Вложенный граф позы домена Animation с узлом Output Pose
    class SR_GRAPHICS_DLL_API AnimationNestedGraph final {
    public:
        AnimationNestedGraph() = delete;

    public:
        SR_NODISCARD static SR_FLUX_NS::FluxGraph::Ptr Create();
        static void Ensure(SR_FLUX_NS::FluxGraph::Ptr& pGraph);
        static void Prepare(AnimationProgramCache& cache, const SR_FLUX_NS::FluxGraph* pGraph, const UpdateContext& context);

    };

    /// ----------------------------------------------------------------------------------------------------------------

    /// Вход позы узла Sub-graph с номером Index; в корневом графе и в стейте позы не даёт
    /// @category(Pose)
    class SR_GRAPHICS_DLL_API AnimationInputPoseNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Input Pose"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        void SetIndex(uint32_t index) noexcept { m_index = index; }

    private:
        /// @property @range(0, 15)
        uint32_t m_index = 0;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationSubGraphRuntime final : public AnimationNodeRuntime {
    public:
        AnimationNestedGraphRuntime nested;

    };

    /// Граф позы внутри узла; входы позы узла читает Input Pose вложенного графа
    /// @category(Pose)
    class SR_GRAPHICS_DLL_API AnimationSubGraphNode final : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        AnimationSubGraphNode();

    public:
        void OnPostLoad() override;

        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override;
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Prepare(const UpdateContext& context) const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        SR_NODISCARD SR_FLUX_NS::FluxGraph* GetSubGraph() const noexcept { return const_cast<SR_FLUX_NS::FluxGraph*>(m_graph.Get()); }
        void SetInputCount(uint32_t count) noexcept { m_inputCount = count; }

    private:
        /// @property
        SR_UTILS_NS::StringAtom m_name;
        /// @property @range(0, 16) @onChanged(MarkGraphDirty)
        uint32_t m_inputCount = 1;
        /// @property @hidden @notNull @dontInitNull
        SR_FLUX_NS::FluxGraph::Ptr m_graph;

        mutable AnimationProgramCache m_program;

    };

    /// ----------------------------------------------------------------------------------------------------------------

    class SR_GRAPHICS_DLL_API AnimationGraphStateRuntime final : public AnimationStateRuntime {
    public:
        void Reset() override;
        void SetNormalizedTime(float_t normalizedTime) override { time = normalizedTime * cycleDuration; }

        SR_NODISCARD float_t GetProgress() const noexcept override;
        SR_NODISCARD float_t GetDuration() const noexcept override { return cycleDuration; }
        SR_NODISCARD float_t GetTime() const noexcept override { return time; }

    public:
        AnimationNestedGraphRuntime nested;
        float_t cycleDuration = 1.f;
        float_t time = 0.f;
        uint64_t lastFrame = SR_UINT64_MAX;

    };

    /// Стейт, позу которого даёт вложенный граф позы (blend space, слои и т.п.)
    class SR_GRAPHICS_DLL_API AnimationGraphState : public AnimationState {
        SR_CLASS()
        using Super = AnimationState;
    public:
        AnimationGraphState();

    public:
        void OnPostLoad() override;

        SR_NODISCARD SR_UTILS_NS::StringAtom GetDefaultStateName() const noexcept override;
        SR_NODISCARD AnimationStateRuntime::Ptr CreateRuntime() const override;
        void Update(UpdateContext& context, AnimationStateRuntime& runtime) const override;
        void Prepare(const UpdateContext& context) const override;

        SR_NODISCARD SR_FLUX_NS::FluxGraph* GetSubGraph() const noexcept { return const_cast<SR_FLUX_NS::FluxGraph*>(m_graph.Get()); }

    private:
        /// @property @drag(0.01f) @range(0.01f, 100.f) @tooltip(Длительность цикла стейта в секундах: по ней считаются exit time и длительность переходов в долях)
        float_t m_cycleDuration = 1.f;
        /// @property @hidden @notNull @dontInitNull
        SR_FLUX_NS::FluxGraph::Ptr m_graph;

        mutable AnimationProgramCache m_program;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_SUB_GRAPH_H
