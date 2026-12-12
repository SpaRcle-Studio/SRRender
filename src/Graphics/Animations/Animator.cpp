//
// Created by Monika on 07.01.2023.
//

#include <Graphics/Animations/Animator.h>

#include <Utils/FileSystem/PathDataAccessor.h>
#include <Utils/ECS/GameObject.h>
#include <Utils/ECS/Transform.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/Common/SubscriptionMessage.h>

#include <Codegen/Animator.generated.hpp>

namespace SR_ANIMATIONS_NS {
    Animator::Animator()
        : Super()
        , m_animationClip(AnimationClip::GetClassStaticName(), AnimationClipData::GetClassStaticName())
        , m_animationGraph(AnimationGraphAsset::GetClassStaticName(), AnimationGraph::GetClassStaticName())
    { }

    Animator::~Animator() {
        m_instance.Reset();
        m_graph = AnimationGraph::Ptr();
    }

    void Animator::OnDestroy() {
        Super::OnDestroy();
    }

    void Animator::FixedUpdate() {
        if (m_sync) {
            UpdateInternal(1.f / 60.f);
        }

        Super::FixedUpdate();
    }

    void Animator::Update(float_t dt) {
        SR_TRACY_ZONE;

        if (!m_skeleton) {
            if (auto&& pSkeleton = FindParentSkeleton()) {
                m_skeleton.SetEntityId(pSkeleton->GetEntityId());
            }
        }

        if (!m_sync) {
            UpdateInternal(dt);
        }

        Super::Update(dt);
    }

    void Animator::UpdateInternal(float_t dt) {
        SR_TRACY_ZONE;

        /// объект уничтожен, но сцена ещё не удалила его: дочерние объекты уже уничтожены, и пути кривых свойств не находятся
        if (auto&& pSceneObject = GetSceneObject(); !pSceneObject || pSceneObject->IsDestroyed()) {
            return;
        }

        /// скелет задан, но ещё не найден; без скелета анимируются только свойства
        if (!m_skeleton && m_skeleton.GetEntityId() != SR_ID_INVALID) {
            return;
        }

        SyncSources();

        if (!m_instance) {
            return;
        }

        m_preparedIKSystems.resize(m_IKSystems.size());
        for (size_t i = 0; i < m_IKSystems.size(); ++i) {
            if (auto&& pSystem = m_IKSystems[i].Get(); pSystem && pSystem->IsActive()) {
                if (!m_preparedIKSystems[i]) {
                    pSystem->UpdateIK(dt);
                    m_preparedIKSystems[i] = true;
                }
            }
        }

        UpdateContext context;

        if (auto&& pSkeleton = m_skeleton.Get()) {
            context.pRig = pSkeleton->GetRig();
            context.pSkeleton = pSkeleton.Get();
        }

        context.tolerance = m_tolerance / 1000.f / 1000.f;
        context.dt = dt * m_speed;
        context.frame = ++m_frame;

        UpdateEventGraph(dt);

        m_instance->SetPropertiesRoot(GetSceneObject().Get());
        m_instance->Update(context);

        UpdateRootMotion(context.pSkeleton);

        for (auto&& pIK : m_IKSystems) {
            if (auto&& pSystem = pIK.Get()) {
                if (pSystem->IsActive()) {
                    pSystem->UpdateIK(dt);
                }
            }
        }

        for (auto&& pProcessorRef : m_posePostProcessors) {
            if (auto&& pProcessor = pProcessorRef.Get(); pProcessor && pProcessor->IsActive()) {
                pProcessor->SetControlledByAnimator(true);
                pProcessor->UpdatePose(dt);
            }
        }

        DispatchStateEvents();
        DispatchClipEvents();
    }

    UpdateContext Animator::MakePreviewContext() {
        UpdateContext context;
        if (auto&& pSkeleton = GetSkeleton()) {
            context.pRig = pSkeleton->GetRig();
            context.pSkeleton = pSkeleton.Get();
        }
        context.frame = ++m_frame;
        return context;
    }

    bool Animator::PreviewClip(const SR_UTILS_NS::AssetSlot& clip, float_t time) {
        SR_TRACY_ZONE;

        if (!m_previewInstance) {
            m_previewInstance = new AnimationGraphInstance(AnimationGraph::Ptr());
        }

        UpdateContext context = MakePreviewContext();
        m_previewInstance->SetPropertiesRoot(GetSceneObject().Get());

        return m_previewInstance->PreviewClip(context, clip, time);
    }

    void Animator::StopPreview() {
        if (!m_previewInstance) {
            return;
        }

        UpdateContext context = MakePreviewContext();
        m_previewInstance->StopPreview(context);
        m_previewInstance.Reset();
    }

    void Animator::UpdateRootMotion(const Skeleton* pSkeleton) {
        m_rootMotionTranslation = SR_MATH_NS::FVector3::Zero();
        m_rootMotionRotation = SR_MATH_NS::Quaternion::Identity();

        auto&& motion = m_instance->GetRootMotion();
        if (!pSkeleton || motion.IsIdentity()) {
            return;
        }

        auto&& pSkeletonObject = pSkeleton->GetGameObject();
        auto&& pSkeletonTransform = pSkeletonObject ? pSkeletonObject->GetTransform().Get() : nullptr;
        if (!pSkeletonTransform) {
            return;
        }

        SR_TRACY_ZONE;

        const SR_MATH_NS::Quaternion skeletonRotation = pSkeletonTransform->GetGlobalRotation();
        m_rootMotionTranslation = skeletonRotation * (motion.translation * pSkeletonTransform->GetGlobalScale());
        m_rootMotionRotation = (skeletonRotation * motion.rotation * skeletonRotation.Inverse()).Normalized();

        auto&& pTransform = GetTransform();
        if (!m_applyRootMotion || !pTransform) {
            return;
        }

        pTransform->SetGlobalTranslation(pTransform->GetGlobalTranslation() + m_rootMotionTranslation);

        if (!motion.rotation.IsIdentity()) {
            pTransform->SetGlobalRotation((m_rootMotionRotation * pTransform->GetGlobalRotation()).Normalized());
        }
    }

    void Animator::DispatchClipEvents() {
        if (!m_instance || m_instance->GetEvents().empty()) {
            return;
        }

        SR_TRACY_ZONE;

        /// обработчик может вызвать Play и добавить события: рассылается копия
        m_dispatchedClipEvents = m_instance->GetEvents();
        m_instance->ClearEvents();

        if (m_queueEvents) {
            constexpr SR_UTILS_NS::SizeType maxQueuedEvents = 256;
            for (auto&& event : m_dispatchedClipEvents) {
                if (m_queuedEvents.size() >= maxQueuedEvents) {
                    if (!m_isQueueOverflowReported) {
                        m_isQueueOverflowReported = true;
                        SR_ERROR("Animator::DispatchClipEvents() : the event queue is full, new events are dropped! Read them and call ClearQueuedEvents.");
                    }
                    break;
                }
                m_queuedEvents.emplace_back(event);
            }
        }

        auto&& pParent = GetParent();

        for (auto&& event : m_dispatchedClipEvents) {
            if (m_eventRuntime && m_hasAnimationEvent) {
                m_eventArguments.resize(2);
                /// Value::Create от const lvalue хранит ссылку, а не копию
                m_eventArguments[0] = SR_UTILS_NS::Reflection::Value::Create(SR_UTILS_NS::StringAtom(event.name));
                m_eventArguments[1] = SR_UTILS_NS::Reflection::Value::Create(SR_UTILS_NS::StringAtom(event.payload));
                SR_MAYBE_UNUSED const bool isExecuted = m_eventRuntime->RunToCompletion("AnimationEvent", m_eventArguments);
            }

            if (!pParent) {
                continue;
            }

            /// обработчик может добавить или удалить компонент: RemoveComponent сразу меняет список
            for (SR_UTILS_NS::SizeType i = 0; i < pParent->GetComponents().size(); ++i) {
                const SR_UTILS_NS::Component::Ptr pComponent = pParent->GetComponents()[i];
                if (pComponent) {
                    pComponent->OnAnimationEvent(event.name, event.payload);
                }
            }
        }

        m_dispatchedClipEvents.clear();
    }

    void Animator::UpdateEventGraph(const float_t dt) {
        auto&& pGraph = m_graph && !m_isSimpleClipGraph ? m_graph->GetEventGraph() : nullptr;
        /// ревизия берётся после GetProgram: он пересобирает программу изменённого графа
        auto&& pProgram = pGraph ? pGraph->GetProgram() : nullptr;
        const uint64_t programRevision = pGraph ? pGraph->GetProgramRevision() : 0;

        /// программа графа пересобирается на месте, поэтому рантайм со старой программой исполнять нельзя
        if (m_pEventGraph != pGraph || m_eventProgramRevision != programRevision) {
            SR_TRACY_ZONE_N("Create event graph runtime");

            m_eventRuntime.Reset();
            m_pEventGraph = pGraph;
            m_eventProgramRevision = programRevision;
            m_hasUpdateEvent = false;
            m_hasAnimationEvent = false;

            if (!pProgram) {
                return;
            }

            /// FluxRuntime пишет ошибку на каждый запуск отсутствующей метки
            bool hasStartEvent = false;
            for (auto&& label : pProgram->labels) {
                if (label.name == "Start") {
                    hasStartEvent = true;
                }
                else if (label.name == "Update") {
                    m_hasUpdateEvent = true;
                }
                else if (label.name == "AnimationEvent") {
                    m_hasAnimationEvent = true;
                }
            }

            m_eventRuntime = new SR_FLUX_NS::FluxRuntime(pProgram);
            m_eventRuntime->SetOwner(this);

            if (hasStartEvent) {
                SR_MAYBE_UNUSED const bool isStarted = m_eventRuntime->RunToCompletion("Start", { });
            }
        }

        if (!m_eventRuntime || !m_hasUpdateEvent) {
            return;
        }

        SR_TRACY_ZONE;

        m_eventArguments.resize(1);
        /// Value::Create от const lvalue хранит ссылку, а не копию
        m_eventArguments[0] = SR_UTILS_NS::Reflection::Value::Create(static_cast<float_t>(dt));
        SR_MAYBE_UNUSED const bool isUpdated = m_eventRuntime->RunToCompletion("Update", m_eventArguments);
    }

    void Animator::DispatchStateEvents() {
        if (!m_instance || m_instance->GetStateEvents().empty()) {
            return;
        }

        SR_TRACY_ZONE;

        /// обработчик может вызвать Play и добавить события: рассылается копия
        m_dispatchedEvents = m_instance->GetStateEvents();
        m_instance->ClearStateEvents();

        auto&& pParent = GetParent();
        if (!pParent) {
            m_dispatchedEvents.clear();
            return;
        }

        for (auto&& event : m_dispatchedEvents) {
            /// обработчик может добавить или удалить компонент: RemoveComponent сразу меняет список
            for (SR_UTILS_NS::SizeType i = 0; i < pParent->GetComponents().size(); ++i) {
                const SR_UTILS_NS::Component::Ptr pComponent = pParent->GetComponents()[i];
                if (!pComponent) {
                    continue;
                }
                if (event.type == AnimationStateEventType::Enter) {
                    pComponent->OnAnimationStateEnter(event.stateName);
                }
                else {
                    pComponent->OnAnimationStateExit(event.stateName);
                }
            }
        }

        m_dispatchedEvents.clear();
    }

    void Animator::OnAttached() {
        Super::OnAttached();
    }

    void Animator::Start() {
        Super::Start();

        for (auto&& pIK : m_IKSystems) {
            if (auto&& pSystem = pIK.Get()) {
                pSystem->SetControlledByAnimator(true);
            }
        }
    }

    void Animator::SyncSources() {
        SR_TRACY_ZONE;

        if (m_animationClip.GetMode() != SR_UTILS_NS::AssetSlotMode::None) {
            /// ревизия берётся после GetDataBase: первое обращение загружает файл, и в ревизию входит счётчик его перезагрузок
            const bool hasData = m_animationClip.GetDataBase();
            const uint64_t revision = m_animationClip.GetRevision();
            if (m_isSimpleClipGraph && revision == m_syncedRevision) {
                return;
            }

            if (!m_isSimpleClipGraph) {
                SetGraphInternal(AnimationGraph::Ptr(new AnimationGraph()));
                m_isSimpleClipGraph = true;
            }

            if (hasData) {
                m_graph->SetSimpleClip(m_animationClip);
            }

            m_syncedRevision = revision;
            return;
        }

        auto&& pGraph = m_animationGraph.GetData<AnimationGraph>();
        const uint64_t revision = m_animationGraph.GetRevision();
        if (!m_isSimpleClipGraph && revision == m_syncedRevision) {
            return;
        }

        m_isSimpleClipGraph = false;
        m_syncedRevision = revision;

        SetGraphInternal(AnimationGraph::Ptr(pGraph));
    }

    void Animator::SetBool(SR_UTILS_NS::StringAtom name, const bool value) {
        SyncSources();
        if (m_instance) {
            m_instance->GetParameters().SetBool(name, value);
        }
    }

    void Animator::SetInt(SR_UTILS_NS::StringAtom name, const int32_t value) {
        SyncSources();
        if (m_instance) {
            m_instance->GetParameters().SetInt(name, value);
        }
    }

    void Animator::SetFloat(SR_UTILS_NS::StringAtom name, const float_t value) {
        SyncSources();
        if (m_instance) {
            m_instance->GetParameters().SetFloat(name, value);
        }
    }

    void Animator::SetTrigger(SR_UTILS_NS::StringAtom name) {
        SyncSources();
        if (m_instance) {
            m_instance->GetParameters().SetTrigger(name);
        }
    }

    void Animator::ResetTrigger(SR_UTILS_NS::StringAtom name) {
        SyncSources();
        if (m_instance) {
            m_instance->GetParameters().ResetTrigger(name);
        }
    }

    int32_t Animator::GetParameterId(SR_UTILS_NS::StringAtom name) {
        SyncSources();
        if (!m_instance) {
            return -1;
        }
        const uint32_t id = m_instance->GetParameters().Find(name);
        return id == AnimationParameterValues::InvalidId ? -1 : static_cast<int32_t>(id);
    }

    void Animator::SetBoolById(int32_t id, bool value) {
        if (m_instance && id >= 0) {
            m_instance->GetParameters().SetBool(static_cast<uint32_t>(id), value);
        }
    }

    void Animator::SetIntById(int32_t id, int32_t value) {
        if (m_instance && id >= 0) {
            m_instance->GetParameters().SetInt(static_cast<uint32_t>(id), value);
        }
    }

    void Animator::SetFloatById(int32_t id, float_t value) {
        if (m_instance && id >= 0) {
            m_instance->GetParameters().SetFloat(static_cast<uint32_t>(id), value);
        }
    }

    SR_NODISCARD SR_UTILS_NS::Optional<bool> Animator::GetBool(const SR_UTILS_NS::StringAtom& name) const {
        return m_instance ? m_instance->GetParameters().GetBool(name) : SR_UTILS_NS::Optional<bool>();
    }

    SR_NODISCARD SR_UTILS_NS::Optional<int32_t> Animator::GetInt(const SR_UTILS_NS::StringAtom& name) const {
        return m_instance ? m_instance->GetParameters().GetInt(name) : SR_UTILS_NS::Optional<int32_t>();
    }

    SR_NODISCARD SR_UTILS_NS::Optional<float_t> Animator::GetFloat(const SR_UTILS_NS::StringAtom& name) const {
        return m_instance ? m_instance->GetParameters().GetFloat(name) : SR_UTILS_NS::Optional<float_t>();
    }

    void Animator::SetClip(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;

        if (path.IsEmpty()) {
            m_animationClip.Reset();
            return;
        }

        if (!m_animationClip.SetFile(path.RemoveSubPath(SR_UTILS_NS::ResourceManager::Instance().GetResPath()))) {
            SR_ERROR("Animator::SetClip() : failed to load animation clip: {}", path);
        }
    }

    void Animator::SetGraph(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;

        if (path.IsEmpty()) {
            m_animationGraph.Reset();
            return;
        }

        if (!m_animationGraph.SetFile(path.RemoveSubPath(SR_UTILS_NS::ResourceManager::Instance().GetResPath()))) {
            SR_ERROR("Animator::SetGraph() : failed to load animation graph asset: {}", path);
        }
    }

    void Animator::SetGraphInternal(const AnimationGraph::Ptr& pGraph) {
        m_graph = pGraph;

        if (!m_graph) {
            if (m_instance) {
                m_instance->RestoreProperties();
            }
            m_instance.Reset();
            return;
        }

        if (m_instance) {
            m_instance->SetGraph(m_graph);
        }
        else {
            m_instance = new AnimationGraphInstance(m_graph);
        }
    }

    SR_UTILS_NS::Path Animator::GetGraphPath() const noexcept {
        return m_animationGraph.GetMode() == SR_UTILS_NS::AssetSlotMode::File ? m_animationGraph.GetPath() : SR_UTILS_NS::Path();
    }

    bool Animator::CanInspectGraph() const noexcept {
        return m_animationClip.GetMode() == SR_UTILS_NS::AssetSlotMode::None && m_animationGraph.GetMode() != SR_UTILS_NS::AssetSlotMode::None;
    }

    AnimationGraph* Animator::GetGraph() const noexcept {
        return const_cast<AnimationGraph*>(m_graph.Get());
    }

    SR_HTYPES_NS::Ref<Skeleton> Animator::GetSkeleton() noexcept {
        if (m_skeleton || m_skeleton.GetEntityId() != SR_ID_INVALID) {
            return m_skeleton.Get();
        }
        return FindParentSkeleton();
    }

    SR_HTYPES_NS::Ref<Skeleton> Animator::FindParentSkeleton() const {
        auto&& pParent = GetParent();
        return pParent ? pParent->GetComponent<Skeleton>() : SR_HTYPES_NS::Ref<Skeleton>();
    }

    void Animator::InspectGraph() {
        SR_UTILS_NS::SubscriptionMessage message;
        message.SetStringAtom("ClassName", Animator::GetClassStaticName());
        message.SetInt("EntityId", GetEntityId());
        SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_DO_INSPECT_ENTITY_ID, message);
    }

    void Animator::EditAnimation() {
        SR_UTILS_NS::SubscriptionMessage message;
        message.SetStringAtom("ClassName", "AnimationEditor");
        message.SetInt("EntityId", GetEntityId());
        SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_DO_INSPECT_ENTITY_ID, message);
    }

    void Animator::FastForwardState(SR_UTILS_NS::StringAtom name) {
        Play(name, 0.f);
    }

    bool Animator::Play(SR_UTILS_NS::StringAtom name, float_t normalizedTime) {
        SyncSources();
        if (!m_instance) {
            return false;
        }
        if (!m_instance->Play(name, normalizedTime)) {
            SR_WARN("Animator::Play() : state \"{}\" not found!", name);
            return false;
        }
        return true;
    }

    bool Animator::CrossFade(SR_UTILS_NS::StringAtom name, float_t duration, bool fixedDuration) {
        SyncSources();
        if (!m_instance) {
            return false;
        }
        if (!m_instance->CrossFade(name, duration, fixedDuration)) {
            SR_WARN("Animator::CrossFade() : state \"{}\" not found!", name);
            return false;
        }
        return true;
    }

    SR_UTILS_NS::StringAtom Animator::GetCurrentStateName() const {
        auto&& pState = m_instance ? m_instance->GetCurrentState() : nullptr;
        return pState ? pState->GetStateName() : SR_UTILS_NS::StringAtom();
    }

    SR_UTILS_NS::StringAtom Animator::GetCurrentStateTag() const {
        auto&& pState = m_instance ? m_instance->GetCurrentState() : nullptr;
        return pState ? pState->GetTag() : SR_UTILS_NS::StringAtom();
    }

    bool Animator::SetClipNormalizedTime(const float_t normalizedTime) {
        SyncSources();
        if (!m_instance) {
            return false;
        }

        if (!m_instance->SetClipNormalizedTime(normalizedTime)) {
            SR_WARN("Animator::SetClipNormalizedTime() : the animator has neither a clip nor a Clip Player node!");
            return false;
        }

        return true;
    }

    float_t Animator::GetClipNormalizedTime() const {
        return m_instance ? m_instance->GetClipNormalizedTime() : 0.f;
    }

    SR_UTILS_NS::StringAtom Animator::GetQueuedEventName(const uint32_t index) const {
        return index < m_queuedEvents.size() ? m_queuedEvents[index].name : SR_UTILS_NS::StringAtom();
    }

    SR_UTILS_NS::StringAtom Animator::GetQueuedEventPayload(const uint32_t index) const {
        return index < m_queuedEvents.size() ? m_queuedEvents[index].payload : SR_UTILS_NS::StringAtom();
    }

    float_t Animator::GetCurrentStateNormalizedTime() const {
        auto&& pRuntime = m_instance ? m_instance->GetCurrentStateRuntime() : nullptr;
        return pRuntime ? pRuntime->GetProgress() : 0.f;
    }

    bool Animator::IsInTransition() const {
        return m_instance && m_instance->IsInTransition();
    }

    bool Animator::IsStateActive(SR_UTILS_NS::StringAtom name) const {
        return m_instance && m_instance->IsStateActive(name);
    }

    bool Animator::PlayOneShot(SR_UTILS_NS::StringAtom slotName, const SR_UTILS_NS::Path& clipPath) {
        SyncSources();
        if (!m_instance) {
            return false;
        }
        if (!m_instance->PlayOneShot(slotName, clipPath)) {
            SR_WARN("Animator::PlayOneShot() : failed to play \"{}\" in slot \"{}\"!", clipPath, slotName);
            return false;
        }
        return true;
    }

    void Animator::StopSlot(SR_UTILS_NS::StringAtom slotName) {
        if (m_instance) {
            m_instance->StopSlot(slotName);
        }
    }

    bool Animator::IsSlotPlaying(SR_UTILS_NS::StringAtom slotName) const {
        return m_instance && m_instance->IsSlotPlaying(slotName);
    }
}
