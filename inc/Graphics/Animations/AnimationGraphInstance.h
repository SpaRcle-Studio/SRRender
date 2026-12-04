//
// Created by Monika on 05.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H

#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/Animations/AnimationPose.h>

namespace SR_ANIMATIONS_NS {
    class AnimationStateMachineNode;

    /// Проигрывание графа одним Animator: параметры, состояние узлов, позы.
    /// Определение графа не меняется; при смене его ревизии рантайм пересоздаётся, значения параметров сохраняются
    class SR_GRAPHICS_DLL_API AnimationGraphInstance final : public SR_UTILS_NS::NonCopyable {
    public:
        using Ptr = SR_UTILS_NS::RawPointerHolder<AnimationGraphInstance>;

    public:
        explicit AnimationGraphInstance(const AnimationGraph::Ptr& pGraph);
        ~AnimationGraphInstance() override;

    public:
        void Update(UpdateContext& context);

        /// Значения всех ячеек программы на этот кадр; вызывается до фазы обновления узлов позы
        void EvaluateValues(UpdateContext& context);
        SR_NODISCARD float_t GetValue(uint32_t slot) const noexcept { return m_values[slot]; }

        /// Фаза обновления узла программы; повторный вызов в том же кадре узел не обновляет
        void UpdateNode(UpdateContext& context, uint32_t nodeIndex, float_t weight);
        /// Фаза позы узла программы; поза узла с несколькими потребителями вычисляется один раз за кадр
        SR_NODISCARD bool EvaluateNode(UpdateContext& context, uint32_t nodeIndex, AnimationPose& pose);

        /// Фаза обновления: узел предлагает себя лидером группы синхронизации, лидером кадра становится узел с наибольшим весом
        void ProposeSyncLeader(const UpdateContext& context, SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode, float_t weight, float_t phase);
        /// Фаза позы: нормализованное время лидера группы в этом кадре; false - лидер сам узел или группа в кадре не обновлялась
        SR_NODISCARD bool GetSyncLeaderPhase(const UpdateContext& context, SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode, float_t& phase) const;

        /// Стейт ищется по всем стейт-машинам графа, включая вложенные; срабатывает в первой, где найден
        bool Play(SR_UTILS_NS::StringAtom stateName, float_t normalizedTime);
        bool CrossFade(SR_UTILS_NS::StringAtom stateName, float_t duration, bool fixedDuration);
        SR_NODISCARD bool IsStateActive(SR_UTILS_NS::StringAtom stateName) const;
        SR_NODISCARD bool IsInTransition() const;
        /// Текущий стейт первой стейт-машины графа
        SR_NODISCARD const AnimationState* GetCurrentState() const;
        SR_NODISCARD const AnimationStateRuntime* GetCurrentStateRuntime() const;

        /// События входа и выхода стейтов последнего обновления и вызовов Play/CrossFade после него
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationStateEvent>& GetStateEvents() const noexcept { return m_stateEvents; }
        void ClearStateEvents() { m_stateEvents.clear(); }

        /// Пересобирает значения, если список параметров графа изменился
        SR_NODISCARD AnimationParameterValues& GetParameters();
        SR_NODISCARD const AnimationParameterValues& GetParameters() const noexcept { return m_parameters; }

        SR_NODISCARD const AnimationGraph::Ptr& GetGraph() const noexcept { return m_graph; }
        /// Стейты начинают с точки входа, значения параметров сохраняются
        void SetGraph(const AnimationGraph::Ptr& pGraph);

        /// nullptr, если рантайм ещё не пересоздан после изменения структуры графа
        SR_NODISCARD AnimationStateMachineRuntime* FindStateMachineRuntime(const AnimationStateMachine* pMachine) const;

    private:
        struct NodeState {
            AnimationNodeRuntime::Ptr pRuntime;
            /// поза за кадр evaluatedFrame, только у узла с несколькими потребителями
            SR_UTILS_NS::RawPointerHolder<AnimationPose> pCachedPose;
            uint64_t updatedFrame = SR_UINT64_MAX;
            uint64_t evaluatedFrame = SR_UINT64_MAX;
            bool cachedResult = false;
        };

        struct SyncGroup {
            const AnimationProgramNode* pLeader = nullptr;
            uint64_t frame = SR_UINT64_MAX;
            float_t weight = 0.f;
            float_t phase = 0.f;
        };

        void Rebuild();
        void SyncParameters();
        /// Узлы запускают фоновую подготовку (ретаргет) до того, как их начнут проигрывать
        void PrepareNodes(const UpdateContext& context) const;
        SR_NODISCARD bool IsActual() const noexcept;
        SR_NODISCARD const AnimationStateMachine* GetMachine(uint32_t machineIndex) const;
        SR_NODISCARD AnimationStateMachineRuntime* GetMachineRuntime(uint32_t machineIndex) const;

    private:
        SR_UTILS_NS::Vector<AnimationStateEvent> m_stateEvents;

        AnimationGraph::Ptr m_graph;
        const AnimationProgram* m_pProgram = nullptr;
        uint64_t m_revision = SR_UINT64_MAX;
        uint64_t m_parametersRevision = SR_UINT64_MAX;
        bool m_isPrepared = false;

        AnimationParameterValues m_parameters;
        /// выровнен по узлам программы
        SR_UTILS_NS::Vector<NodeState> m_nodes;
        /// индексы узлов программы со стейт-машинами в порядке программы
        SR_UTILS_NS::Vector<uint32_t> m_machineNodes;
        SR_UTILS_NS::Vector<float_t> m_values;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SyncGroup> m_syncGroups;
        /// выровнен по операциям значений программы
        SR_UTILS_NS::Vector<AnimationNodeRuntime::Ptr> m_valueRuntimes;

        AnimationPose m_pose;
        AnimationPosePool m_posePool;
        SR_UTILS_NS::Vector<uint8_t> m_animatedBones;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
