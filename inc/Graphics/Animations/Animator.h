//
// Created by Monika on 07.01.2023.
//

#ifndef SR_ENGINE_ANIMATOR_H
#define SR_ENGINE_ANIMATOR_H

#include <Graphics/Animations/AnimationKey.h>
#include <Graphics/Animations/Skeleton.h>
#include <Graphics/Animations/AnimationGraph.h>
#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationStateMachine.h>
#include <Graphics/IK/IKSystem.h>

#include <Utils/Animations/PosePostProcessor.h>
#include <Utils/ECS/EntityRef.h>
#include <Utils/ECS/Component.h>
#include <Utils/Flux/Runtime/FluxRuntime.h>

namespace SR_ANIMATIONS_NS {
    class AnimationClip;
    class AnimationChannel;

    /// @category(Animations)
    class SR_GRAPHICS_DLL_API Animator : public SR_UTILS_NS::Component {
        SR_CLASS()
        using Super = SR_UTILS_NS::Component;
    public:
        Animator();
        ~Animator() override;

    public:
        void FixedUpdate() override;
        void Update(float_t dt) override;

        void OnAttached() override;
        void OnDestroy() override;

        void Start() override;

        /// @method
        void SetGraph(const SR_UTILS_NS::Path& path);
        /// @method
        void SetClip(const SR_UTILS_NS::Path& path);

        /// @method
        void SetBool(SR_UTILS_NS::StringAtom name, bool value);
        /// @method
        void SetInt(SR_UTILS_NS::StringAtom name, int32_t value);
        /// @method
        void SetFloat(SR_UTILS_NS::StringAtom name, float_t value);
        /// @method
        void SetTrigger(SR_UTILS_NS::StringAtom name);
        /// @method
        void ResetTrigger(SR_UTILS_NS::StringAtom name);
        /// Алиас Play(name, 0)
        /// @method
        void FastForwardState(SR_UTILS_NS::StringAtom name);
        /// Мгновенно переводит в стейт (ищется и во вложенных машинах), normalizedTime - время, с которого он начнёт
        /// @method
        bool Play(SR_UTILS_NS::StringAtom name, float_t normalizedTime);
        /// Плавный переход в стейт: duration в секундах при fixedDuration, иначе в долях длительности текущего стейта
        /// @method
        bool CrossFade(SR_UTILS_NS::StringAtom name, float_t duration, bool fixedDuration);
        /// Клип поверх входной позы узлов Slot с этим именем, с их маской костей и временем входа и выхода
        /// @method
        bool PlayOneShot(SR_UTILS_NS::StringAtom slotName, const SR_UTILS_NS::Path& clipPath);
        /// Плавный выход клипа слота за время выхода узла
        /// @method
        void StopSlot(SR_UTILS_NS::StringAtom slotName);
        /// @method @evaluate
        SR_NODISCARD bool IsSlotPlaying(SR_UTILS_NS::StringAtom slotName) const;

        /// Время клипа (0..1) в режиме клипа и у узлов Clip Player корневого графа: клип продолжит с него без событий пропущенного отрезка
        /// @method
        bool SetClipNormalizedTime(float_t normalizedTime);
        /// Время клипа в режиме клипа или первого узла Clip Player корневого графа (0..1)
        /// @method @evaluate
        SR_NODISCARD float_t GetClipNormalizedTime() const;

        void SetQueueEvents(bool isQueueEvents) noexcept { m_queueEvents = isQueueEvents; }
        /// События клипов, накопленные при Queue Events с последнего ClearQueuedEvents
        /// @method @evaluate
        SR_NODISCARD uint32_t GetQueuedEventsCount() const noexcept { return static_cast<uint32_t>(m_queuedEvents.size()); }
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::StringAtom GetQueuedEventName(uint32_t index) const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::StringAtom GetQueuedEventPayload(uint32_t index) const;
        /// @method
        void ClearQueuedEvents() { m_queuedEvents.clear(); }
        /// @method
        void SetSpeed(float_t speed) { m_speed = speed; }
        /// @method
        void SetApplyRootMotion(bool apply) { m_applyRootMotion = apply; }

        /// Перемещение root motion последнего обновления в мировом пространстве
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetRootMotionTranslation() const noexcept { return m_rootMotionTranslation; }
        /// Поворот root motion последнего обновления в мировом пространстве
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::Quaternion GetRootMotionRotation() const noexcept { return m_rootMotionRotation; }
        /// @method @evaluate
        SR_NODISCARD bool IsApplyRootMotion() const noexcept { return m_applyRootMotion; }

        /// @method @evaluate
        SR_NODISCARD float_t GetSpeed() const noexcept { return m_speed; }
        /// Текущий стейт первой стейт-машины графа, самый вложенный
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::StringAtom GetCurrentStateName() const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::StringAtom GetCurrentStateTag() const;
        /// Нормализованное время текущего стейта внутри цикла (0..1)
        /// @method @evaluate
        SR_NODISCARD float_t GetCurrentStateNormalizedTime() const;
        /// @method @evaluate
        SR_NODISCARD bool IsInTransition() const;
        /// Стейт текущий или целевой для идущего перехода
        /// @method @evaluate
        SR_NODISCARD bool IsStateActive(SR_UTILS_NS::StringAtom name) const;

        /// Индекс параметра для SetBoolById/SetIntById/SetFloatById, -1 - параметр не объявлен.
        /// Действителен до изменения списка параметров графа или смены графа
        /// @method @evaluate
        SR_NODISCARD int32_t GetParameterId(SR_UTILS_NS::StringAtom name);
        /// @method
        void SetBoolById(int32_t id, bool value);
        /// @method
        void SetIntById(int32_t id, int32_t value);
        /// @method
        void SetFloatById(int32_t id, float_t value);

        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<bool> GetBool(const SR_UTILS_NS::StringAtom& name) const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<int32_t> GetInt(const SR_UTILS_NS::StringAtom& name) const;
        /// @method @evaluate
        SR_NODISCARD SR_UTILS_NS::Optional<float_t> GetFloat(const SR_UTILS_NS::StringAtom& name) const;

        SR_NODISCARD SR_UTILS_NS::Path GetGraphPath() const noexcept;
        SR_NODISCARD AnimationGraph* GetGraph() const noexcept;
        SR_NODISCARD AnimationGraphInstance* GetGraphInstance() const noexcept { return m_instance.Get(); }
        SR_NODISCARD SR_UTILS_NS::AssetSlot& GetGraphSlot() noexcept { return m_animationGraph; }
        /// Заданный скелет, а если он не задан - скелет родителя
        SR_NODISCARD SR_HTYPES_NS::Ref<Skeleton> GetSkeleton() noexcept;
        SR_NODISCARD bool CanInspectGraph() const noexcept;

        /// @method @editorButton @condition(This.CanInspectGraph())
        void InspectGraph();
        /// Открывает окно Animation с клипом этого Animator
        /// @method @editorButton
        void EditAnimation();

        /// Применяет изменения источников графа и клипа: смену файла, режима, перезагрузку файла
        void SyncSources();

        /// Предпросмотр клипа в редакторе: поза клипа во время time сразу в кости и свойства объекта, без графа.
        /// false - данные клипа ещё не готовы
        bool PreviewClip(const SR_UTILS_NS::AssetSlot& clip, float_t time);
        /// Возвращает кости и свойства к состоянию до предпросмотра
        void StopPreview();
        SR_NODISCARD bool IsPreviewing() const noexcept { return m_previewInstance.Get() != nullptr; }
        SR_NODISCARD SR_UTILS_NS::AssetSlot& GetClipSlot() noexcept { return m_animationClip; }

    private:
        void UpdateInternal(float_t dt);
        /// Event Graph графа до обновления позы: параметры, заданные в нём, действуют в этом же кадре
        void UpdateEventGraph(float_t dt);
        void SetGraphInternal(const AnimationGraph::Ptr& pGraph);
        void DispatchStateEvents();
        void DispatchClipEvents();
        /// Переводит root motion экземпляра в мировое пространство и при m_applyRootMotion двигает объект Animator
        void UpdateRootMotion(const Skeleton* pSkeleton);
        SR_NODISCARD UpdateContext MakePreviewContext();
        SR_NODISCARD SR_HTYPES_NS::Ref<Skeleton> FindParentSkeleton() const;

    private:
        /// @property
        SR_UTILS_NS::EntityRef<Skeleton> m_skeleton;
        /// @property @drag(0.01f) @tooltip(Множитель скорости всех стейтов и переходов)
        float_t m_speed = 1.f;
        /// @property @tooltip(Root motion клипов двигает и поворачивает объект Animator. Без него перемещение доступно через GetRootMotionTranslation/Rotation)
        bool m_applyRootMotion = false;

        /// @property @group(Advanced) @drag(0.01f)
        float_t m_tolerance = 1.0f;
        /// @property @group(Advanced)
        bool m_sync = false;
        /// @property @tooltip(События клипов копятся в очереди для скрипта вне объекта Animator: GetQueuedEventsCount, GetQueuedEventName/Payload, ClearQueuedEvents)
        bool m_queueEvents = false;
        /// @property @group(Advanced)
        SR_UTILS_NS::Vector<SR_UTILS_NS::EntityRef<IKSystem>> m_IKSystems;
        /// @property @group(Advanced) @tooltip(Вызываются после анимации и IK. Например Bone Dynamics)
        SR_UTILS_NS::Vector<SR_UTILS_NS::EntityRef<PosePostProcessor>> m_posePostProcessors;

        /// @property @tooltip(Клип перекрывает граф: Animator проигрывает только его)
        SR_UTILS_NS::AssetSlot m_animationClip;
        /// @property
        SR_UTILS_NS::AssetSlot m_animationGraph;

        SR_UTILS_NS::Vector<bool> m_preparedIKSystems;

        SR_HTYPES_NS::Ref<AnimationGraph> m_graph;
        AnimationGraphInstance::Ptr m_instance;
        /// свой экземпляр предпросмотра: кости и свойства, которые он тронул, возвращаются при остановке
        AnimationGraphInstance::Ptr m_previewInstance;
        uint64_t m_syncedRevision = SR_UINT64_MAX;
        bool m_isSimpleClipGraph = false;
        uint64_t m_frame = 0;

        SR_HTYPES_NS::Ref<SR_FLUX_NS::FluxRuntime> m_eventRuntime;
        const SR_FLUX_NS::FluxGraph* m_pEventGraph = nullptr;
        uint64_t m_eventProgramRevision = SR_UINT64_MAX;
        SR_UTILS_NS::Vector<SR_UTILS_NS::Reflection::Value> m_eventArguments;
        bool m_hasUpdateEvent = false;
        bool m_hasAnimationEvent = false;
        SR_UTILS_NS::Vector<AnimationStateEvent> m_dispatchedEvents;
        SR_UTILS_NS::Vector<AnimationEvent> m_dispatchedClipEvents;
        SR_UTILS_NS::Vector<AnimationEvent> m_queuedEvents;
        bool m_isQueueOverflowReported = false;

        SR_MATH_NS::FVector3 m_rootMotionTranslation = SR_MATH_NS::FVector3::Zero();
        SR_MATH_NS::Quaternion m_rootMotionRotation = SR_MATH_NS::Quaternion::Identity();

    };
}

#endif //SR_ENGINE_ANIMATOR_H
