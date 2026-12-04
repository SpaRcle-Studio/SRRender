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

        void FastForwardState(SR_UTILS_NS::StringAtom stateName);
        SR_NODISCARD bool IsStateActive(SR_UTILS_NS::StringAtom stateName) const;

        SR_NODISCARD IAnimationDataSet& GetParameters() noexcept { return *m_parameters; }
        SR_NODISCARD const IAnimationDataSet& GetParameters() const noexcept { return *m_parameters; }

        SR_NODISCARD const AnimationGraph::Ptr& GetGraph() const noexcept { return m_graph; }
        /// Стейты начинают с точки входа, значения параметров сохраняются
        void SetGraph(const AnimationGraph::Ptr& pGraph);

        SR_NODISCARD AnimationStateMachineRuntime* GetStateMachineRuntime(uint64_t nodeIndex) const;
        /// nullptr, если рантайм ещё не пересоздан после изменения структуры графа
        SR_NODISCARD AnimationStateMachineRuntime* FindStateMachineRuntime(const AnimationStateMachine* pMachine) const;

    private:
        void Rebuild();
        /// Стейты запускают фоновую подготовку (ретаргет) до того, как их начнут проигрывать
        void PrepareStates(const UpdateContext& context) const;
        SR_NODISCARD bool IsActual() const noexcept;

    private:
        AnimationGraph::Ptr m_graph;
        uint64_t m_revision = SR_UINT64_MAX;
        bool m_isBuilt = false;
        bool m_isPrepared = false;

        SR_HTYPES_NS::Ref<IAnimationDataSet> m_parameters;
        /// выровнен по нодам графа, nullptr у нод без стейт-машины
        SR_UTILS_NS::Vector<AnimationStateMachineRuntime::Ptr> m_stateMachines;

        AnimationPose m_pose;
        AnimationPosePool m_posePool;
        SR_UTILS_NS::Vector<uint8_t> m_animatedBones;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
