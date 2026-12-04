//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_RUNTIME_H
#define SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_RUNTIME_H

#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationPose.h>

namespace SR_ANIMATIONS_NS {
    class AnimationGraphInstance;

    /// Исполнение одной программы графа позы: рантайм узлов, ячейки значений, кэш поз узлов с несколькими потребителями.
    /// Корневой граф исполняет AnimationGraphInstance, вложенный - рантайм узла или стейта, который им владеет
    class SR_GRAPHICS_DLL_API AnimationProgramRuntime final : public SR_UTILS_NS::NonCopyable {
    public:
        ~AnimationProgramRuntime() override;

    public:
        /// pProgram должен жить, пока рантайм не пересобран или не очищен
        void Build(const AnimationProgram* pProgram);
        void Clear();
        void Reset();

        SR_NODISCARD const AnimationProgram* GetProgram() const noexcept { return m_pProgram; }
        SR_NODISCARD uint32_t GetNodesCount() const noexcept { return static_cast<uint32_t>(m_nodes.size()); }
        SR_NODISCARD AnimationNodeRuntime* GetNodeRuntime(uint32_t nodeIndex) const noexcept { return m_nodes[nodeIndex].pRuntime.Get(); }

        /// Узлы запускают фоновую подготовку (ретаргет) до того, как их начнут проигрывать
        void Prepare(const UpdateContext& context) const;

        /// Значения всех ячеек программы на этот кадр; вызывается до фазы обновления узлов позы
        void EvaluateValues(UpdateContext& context);
        SR_NODISCARD float_t GetValue(uint32_t slot) const noexcept { return m_values[slot]; }

        /// Фаза обновления узла программы и всех запрошенных им входов: каждый узел обновляется один раз за кадр
        /// с наибольшим весом среди потребителей. Повторный вызов в том же кадре узел не обновляет
        void UpdateNode(UpdateContext& context, AnimationGraphInstance* pInstance, uint32_t nodeIndex, float_t weight);
        /// Запрос обновления узла потребителем в этом кадре; сам узел обновит ближайший UpdateNode его потребителя
        void RequestNode(uint64_t frame, uint32_t nodeIndex, float_t weight);
        /// Фаза позы узла программы; поза узла с несколькими потребителями вычисляется один раз за кадр
        SR_NODISCARD bool EvaluateNode(UpdateContext& context, AnimationGraphInstance* pInstance, uint32_t nodeIndex, AnimationPose& pose);

        /// Вызов узла-владельца вложенного графа: его входы позы отдаёт узел Input Pose. Задаётся владельцем на время вызова
        void SetParentContext(const AnimationNodeContext* pParent) noexcept { m_pParent = pParent; }
        SR_NODISCARD const AnimationNodeContext* GetParentContext() const noexcept { return m_pParent; }
        /// Поза входа index узла-владельца; вход, который читают несколько Input Pose, вычисляется один раз за кадр
        SR_NODISCARD bool EvaluateParentInput(UpdateContext& context, uint32_t index, AnimationPose& pose);

    private:
        struct NodeState {
            AnimationNodeRuntime::Ptr pRuntime;
            /// поза за кадр evaluatedFrame, только у узла с несколькими потребителями
            SR_UTILS_NS::RawPointerHolder<AnimationPose> pCachedPose;
            uint64_t updatedFrame = SR_UINT64_MAX;
            uint64_t evaluatedFrame = SR_UINT64_MAX;
            uint64_t requestedFrame = SR_UINT64_MAX;
            /// наибольший вес среди потребителей за кадр requestedFrame
            float_t requestedWeight = 0.f;
            bool cachedResult = false;
        };

        struct ParentInputState {
            /// только у входа, который читают несколько Input Pose
            SR_UTILS_NS::RawPointerHolder<AnimationPose> pCachedPose;
            uint64_t evaluatedFrame = SR_UINT64_MAX;
            bool cachedResult = false;
        };

    private:
        const AnimationProgram* m_pProgram = nullptr;
        const AnimationNodeContext* m_pParent = nullptr;

        /// выровнен по узлам программы
        SR_UTILS_NS::Vector<NodeState> m_nodes;
        SR_UTILS_NS::Vector<float_t> m_values;
        /// выровнен по операциям значений программы
        SR_UTILS_NS::Vector<AnimationNodeRuntime::Ptr> m_valueRuntimes;
        /// владельцы методов по операциям значений; nullptr - синглтон ещё не создан
        SR_UTILS_NS::Vector<SR_UTILS_NS::SRClass*> m_valueOwners;
        /// по номеру входа узла-владельца
        SR_UTILS_NS::Vector<ParentInputState> m_parentInputs;

    };

    /// Программа вложенного графа, собранная по его ревизии. Копия кэша пустая
    class SR_GRAPHICS_DLL_API AnimationProgramCache final {
    public:
        explicit AnimationProgramCache(AnimationProgramKind kind = AnimationProgramKind::Pose)
            : m_kind(kind)
        { }

        AnimationProgramCache(const AnimationProgramCache& other)
            : m_kind(other.m_kind)
        { }

        AnimationProgramCache& operator=(const AnimationProgramCache& other) {
            m_kind = other.m_kind;
            m_pGraph = nullptr;
            m_graphRevision = SR_UINT64_MAX;
            return *this;
        }

    public:
        /// nullptr, если граф с ошибками
        SR_NODISCARD const AnimationProgram* Get(const SR_FLUX_NS::FluxGraph* pGraph);
        /// Растёт при каждой пересборке: рантайм, собранный по прошлой программе, пересоздаётся
        SR_NODISCARD uint64_t GetBuildId() const noexcept { return m_buildId; }

    private:
        AnimationProgram m_program;
        AnimationProgramKind m_kind = AnimationProgramKind::Pose;
        const SR_FLUX_NS::FluxGraph* m_pGraph = nullptr;
        uint64_t m_graphRevision = SR_UINT64_MAX;
        uint64_t m_buildId = 0;

    };

    /// Исполнение вложенного графа в экземпляре: пересобирается, когда программа графа собрана заново
    class SR_GRAPHICS_DLL_API AnimationNestedGraphRuntime final : public SR_UTILS_NS::NonCopyable {
    public:
        /// nullptr - граф с ошибками
        SR_NODISCARD AnimationProgramRuntime* Sync(AnimationProgramCache& cache, const SR_FLUX_NS::FluxGraph* pGraph, const UpdateContext& context);
        /// Сбрасывает рантайм узлов на месте; пересоздаёт его только Sync после пересборки программы
        void Reset() { m_program.Reset(); }

    private:
        AnimationProgramRuntime m_program;
        uint64_t m_buildId = SR_UINT64_MAX;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_PROGRAM_RUNTIME_H
