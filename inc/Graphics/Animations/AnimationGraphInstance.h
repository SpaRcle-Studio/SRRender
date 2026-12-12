//
// Created by Monika on 05.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H

#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/Animations/AnimationPose.h>
#include <Graphics/Animations/AnimationProgramRuntime.h>
#include <Graphics/Animations/AnimationPropertyBinding.h>
#include <Graphics/Animations/AnimationClipEvents.h>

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

        /// Значения всех ячеек корневой программы на этот кадр; вызывается до фазы обновления узлов позы
        void EvaluateValues(UpdateContext& context) { m_root.EvaluateValues(context); }
        /// Фаза обновления узла корневой программы; повторный вызов в том же кадре узел не обновляет
        void UpdateNode(UpdateContext& context, uint32_t nodeIndex, float_t weight) { m_root.UpdateNode(context, this, nodeIndex, weight); }
        /// Фаза позы узла корневой программы; поза узла с несколькими потребителями вычисляется один раз за кадр
        SR_NODISCARD bool EvaluateNode(UpdateContext& context, uint32_t nodeIndex, AnimationPose& pose) { return m_root.EvaluateNode(context, this, nodeIndex, pose); }

        /// Фаза обновления: узел предлагает себя лидером группы синхронизации, лидером кадра становится узел с наибольшим весом
        void ProposeSyncLeader(const UpdateContext& context, SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode, float_t weight, const AnimationSyncRange& range);
        /// Фаза позы: продвижение лидера группы в этом кадре; false - лидер сам узел или группа в кадре не обновлялась
        SR_NODISCARD bool GetSyncLeader(const UpdateContext& context, SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode, AnimationSyncRange& range) const;
        SR_NODISCARD bool IsSyncLeader(const UpdateContext& context, SR_UTILS_NS::StringAtom group, const AnimationProgramNode* pNode) const;

        /// Стейт ищется по всем стейт-машинам графа, включая вложенные; срабатывает в первой, где найден
        bool Play(SR_UTILS_NS::StringAtom stateName, float_t normalizedTime);
        bool CrossFade(SR_UTILS_NS::StringAtom stateName, float_t duration, bool fixedDuration);
        SR_NODISCARD bool IsStateActive(SR_UTILS_NS::StringAtom stateName) const;
        SR_NODISCARD bool IsInTransition() const;
        /// Текущий стейт первой стейт-машины графа
        SR_NODISCARD const AnimationState* GetCurrentState() const;
        SR_NODISCARD const AnimationStateRuntime* GetCurrentStateRuntime() const;

        /// Запускает клип во всех узлах Slot с этим именем; false - слота нет или клип не загрузился
        bool PlayOneShot(SR_UTILS_NS::StringAtom slotName, const SR_UTILS_NS::Path& clipPath);
        void StopSlot(SR_UTILS_NS::StringAtom slotName);
        SR_NODISCARD bool IsSlotPlaying(SR_UTILS_NS::StringAtom slotName) const;
        /// Нормализованное время всех узлов Clip Player корневого графа позы; false - таких узлов нет
        bool SetClipNormalizedTime(float_t normalizedTime);
        /// Время первого узла Clip Player корневого графа позы (0..1); 0 - узла нет
        SR_NODISCARD float_t GetClipNormalizedTime() const;

        /// События входа и выхода стейтов последнего обновления и вызовов Play/CrossFade после него
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationStateEvent>& GetStateEvents() const noexcept { return m_stateEvents; }
        void ClearStateEvents() { m_stateEvents.clear(); }

        /// События клипов, накопленные с последней очистки
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationEvent>& GetEvents() const noexcept { return m_events; }
        void ClearEvents() { m_events.clear(); }

        /// Root motion последнего обновления в пространстве объекта скелета
        SR_NODISCARD const AnimationRootMotion& GetRootMotion() const noexcept { return m_rootMotion; }

        /// Объект, от которого ищутся пути анимируемых свойств; смена объекта сбрасывает привязки свойств
        void SetPropertiesRoot(SR_UTILS_NS::SceneObject* pRoot);
        /// Возвращает анимируемым свойствам значения до анимации
        void RestoreProperties();

        /// Поза клипа во время time сразу в кости и свойства, без графа и продвижения времени (предпросмотр в редакторе).
        /// false - данные клипа ещё не готовы
        bool PreviewClip(UpdateContext& context, const SR_UTILS_NS::AssetSlot& clip, float_t time);
        /// Возвращает кости и свойства, которые трогал предпросмотр, к позе до него
        void StopPreview(UpdateContext& context);

        /// Пересобирает значения, если список параметров графа изменился
        SR_NODISCARD AnimationParameterValues& GetParameters();
        SR_NODISCARD const AnimationParameterValues& GetParameters() const noexcept { return m_parameters; }

        SR_NODISCARD const AnimationGraph::Ptr& GetGraph() const noexcept { return m_graph; }
        /// Стейты начинают с точки входа, значения параметров сохраняются
        void SetGraph(const AnimationGraph::Ptr& pGraph);

        /// nullptr, если рантайм ещё не пересоздан после изменения структуры графа
        SR_NODISCARD AnimationStateMachineRuntime* FindStateMachineRuntime(const AnimationStateMachine* pMachine) const;
        /// Рантайм узла корневого графа позы по идентификатору узла Flux-графа; nullptr - узел не в программе или рантайм устарел
        SR_NODISCARD AnimationNodeRuntime* FindNodeRuntime(uint32_t graphNodeId) const;

    private:
        struct SyncGroup {
            const AnimationProgramNode* pLeader = nullptr;
            uint64_t frame = SR_UINT64_MAX;
            float_t weight = 0.f;
            AnimationSyncRange range;
        };

        void Rebuild();
        void SyncParameters();
        /// reference pose скелета и свойств в m_referencePose, маска костей и поля контекста экземпляра; false - скелет не построен
        SR_NODISCARD bool PrepareFrame(UpdateContext& context);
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
        AnimationProgramRuntime m_root;
        /// индексы узлов корневой программы со стейт-машинами в порядке программы
        SR_UTILS_NS::Vector<uint32_t> m_machineNodes;
        SR_UTILS_NS::Vector<uint32_t> m_slotNodes;
        SR_UTILS_NS::Vector<uint32_t> m_clipPlayerNodes;
        SR_HTYPES_NS::FlatHashMap<SR_UTILS_NS::StringAtom, SyncGroup> m_syncGroups;

        SR_UTILS_NS::Vector<AnimationEvent> m_events;
        AnimationPropertyBindings m_properties;
        AnimationRootMotion m_rootMotion;

        AnimationPose m_pose;
        /// reference pose скелета со значениями свойств до анимации
        AnimationPose m_referencePose;
        AnimationPosePool m_posePool;
        SR_UTILS_NS::Vector<uint8_t> m_animatedBones;
        uint64_t m_animatedBonesHierarchyId = SR_UINT64_MAX;

        AnimationClipStateRuntime m_previewRuntime;
        /// локальные трансформы костей перед первым кадром предпросмотра
        AnimationPose m_previewRestorePose;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_GRAPH_INSTANCE_H
