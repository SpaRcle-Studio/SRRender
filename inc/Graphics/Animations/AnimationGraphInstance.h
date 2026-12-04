//
// Created by Monika on 05.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H

#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/Animations/AnimationPose.h>

namespace SR_ANIMATIONS_NS {
    /// Проигрывание графа одним Animator: параметры, состояние стейт-машин, позы.
    /// Определение графа не меняется; при смене его ревизии рантайм пересоздаётся, значения параметров сохраняются
    class SR_GRAPHICS_DLL_API AnimationGraphInstance final : public SR_UTILS_NS::NonCopyable {
    public:
        using Ptr = SR_UTILS_NS::RawPointerHolder<AnimationGraphInstance>;

    public:
        explicit AnimationGraphInstance(const AnimationGraph::Ptr& pGraph);
        ~AnimationGraphInstance() override;

    public:
        void Update(UpdateContext& context);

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

        SR_NODISCARD AnimationStateMachineRuntime* GetStateMachineRuntime(uint64_t nodeIndex) const;
        /// nullptr, если рантайм ещё не пересоздан после изменения структуры графа
        SR_NODISCARD AnimationStateMachineRuntime* FindStateMachineRuntime(const AnimationStateMachine* pMachine) const;

    private:
        void Rebuild();
        void SyncParameters();
        /// Стейты запускают фоновую подготовку (ретаргет) до того, как их начнут проигрывать
        void PrepareStates(const UpdateContext& context) const;
        SR_NODISCARD bool IsActual() const noexcept;
        SR_NODISCARD const AnimationStateMachine* GetMachine(uint32_t nodeIndex) const;

    private:
        SR_UTILS_NS::Vector<AnimationStateEvent> m_stateEvents;

        AnimationGraph::Ptr m_graph;
        uint64_t m_revision = SR_UINT64_MAX;
        uint64_t m_parametersRevision = SR_UINT64_MAX;
        bool m_isPrepared = false;

        AnimationParameterValues m_parameters;
        /// выровнен по нодам графа, nullptr у нод без стейт-машины
        SR_UTILS_NS::Vector<AnimationStateMachineRuntime::Ptr> m_stateMachines;

        AnimationPose m_pose;
        AnimationPosePool m_posePool;
        SR_UTILS_NS::Vector<uint8_t> m_animatedBones;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
