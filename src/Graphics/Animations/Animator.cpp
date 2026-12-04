//
// Created by Monika on 07.01.2023.
//

#include <Graphics/Animations/Animator.h>

#include <Utils/FileSystem/PathDataAccessor.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/Common/SubscriptionMessage.h>

#include <Codegen/Animator.generated.hpp>

namespace SR_ANIMATIONS_NS {
    Animator::~Animator() {
        SetGraph(SR_UTILS_NS::Path());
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
            if (auto&& pSkeleton = GetParent()->GetComponent<Skeleton>()) {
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

        if (!m_skeleton) {
            return;
        }

        if (!m_graph && !m_clip.IsValid()) {
            return;
        }

        if (m_clip.IsValid()) {
            auto&& pClip = m_clip.GetResource();
            if (!m_graph || m_simpleClip != pClip) {
                if (!m_graph || m_graphAsset) {
                    SetGraphInternal(SRNew<AnimationGraph>());
                }
                m_graph->SetSimpleClip(pClip);
                m_simpleClip = pClip;
            }
        }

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
        context.dt = dt;
        context.frame = ++m_frame;

        m_instance->Update(context);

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

    void Animator::SetBool(SR_UTILS_NS::StringAtom name, const bool value) {
        if (m_instance) {
            m_instance->GetParameters().SetBool(name, value);
        }
    }

    void Animator::SetInt(SR_UTILS_NS::StringAtom name, const int32_t value) {
        if (m_instance) {
            m_instance->GetParameters().SetInt(name, value);
        }
    }

    void Animator::SetFloat(SR_UTILS_NS::StringAtom name, const float_t value) {
        if (m_instance) {
            m_instance->GetParameters().SetFloat(name, value);
        }
    }

    void Animator::SetString(SR_UTILS_NS::StringAtom name, SR_UTILS_NS::StringView value) {
        if (m_instance) {
            m_instance->GetParameters().SetString(name, value);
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

    SR_NODISCARD SR_UTILS_NS::Optional<SR_UTILS_NS::String> Animator::GetString(const SR_UTILS_NS::StringAtom& name) const {
        return m_instance ? m_instance->GetParameters().GetString(name) : SR_UTILS_NS::Optional<SR_UTILS_NS::String>();
    }

    void Animator::SetClip(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;
        m_clip = CoreResLoader::Load<AnimationClip>(path);
    }

    void Animator::SetGraph(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;

        SetGraphInternal(AnimationGraph::Ptr());

        if (path.IsEmpty()) {
            return;
        }

        auto&& loadPath = path.RemoveSubPath(SR_UTILS_NS::ResourceManager::Instance().GetResPath());
        if (auto&& pAsset = SR_UTILS_NS::Asset::Load<AnimationGraphAsset>(loadPath)) {
            m_graphAsset = pAsset;
            m_graphAsset->AddUsePoint();
            SetGraphInternal(m_graphAsset->GetDataPtr());
        }
        else {
            SR_ERROR("Animator::SetGraph() : failed to load animation graph asset: {}", loadPath);
        }
    }

    void Animator::SetGraphInternal(const AnimationGraph::Ptr& pGraph) {
        m_instance.Reset();
        m_simpleClip.Reset();

        if (m_graphAsset && m_graphAsset->GetDataPtr() != pGraph) {
            m_graphAsset->RemoveUsePoint();
            m_graphAsset.Reset();
        }

        m_graph = pGraph;

        if (m_graph) {
            m_instance = new AnimationGraphInstance(m_graph);
        }
    }

    SR_UTILS_NS::Path Animator::GetGraphPath() const noexcept {
        return m_graphAsset ? m_graphAsset->GetResourcePath() : SR_UTILS_NS::Path();
    }

    AnimationGraph* Animator::GetGraph() const noexcept {
        return const_cast<AnimationGraph*>(m_graph.Get());
    }

    SR_HTYPES_NS::Ref<Skeleton> Animator::GetSkeleton() noexcept {
        return m_skeleton.Get();
    }

    void Animator::InspectGraph() {
        SR_UTILS_NS::SubscriptionMessage message;
        message.SetStringAtom("ClassName", Animator::GetClassStaticName());
        message.SetInt("EntityId", GetEntityId());
        SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_DO_INSPECT_ENTITY_ID, message);
    }

    void Animator::FastForwardState(SR_UTILS_NS::StringAtom name) {
        if (m_instance) {
            m_instance->FastForwardState(name);
        }
    }
}
