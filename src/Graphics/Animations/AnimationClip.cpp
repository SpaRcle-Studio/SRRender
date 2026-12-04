//
// Created by Monika on 08.01.2023.
//

#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationChannel.h>

#include <Utils/Types/RawMesh.h>
#include <Utils/Common/StringUtils.h>
#include <Utils/FileSystem/PathDataAccessor.h>

#ifdef SR_UTILS_ASSIMP
    #include <assimp/Importer.hpp>
    #include <assimp/scene.h>
#endif

#include <Codegen/AnimationClip.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationClipData::AnimationClipData() = default;

    AnimationClipData::~AnimationClipData() {
        UnloadClip();
    }

    void AnimationClipData::OnPostLoad() {
        Super::OnPostLoad();
        MarkDirty();
    }

    void AnimationClipData::MarkDirty() {
        m_isDirty = true;
    }

    void AnimationClipData::Preload() const {
        if (m_isDirty) {
            const_cast<AnimationClipData*>(this)->LoadClip();
        }
    }

    bool AnimationClipData::LoadChannels(SR_HTYPES_NS::RawMesh* pRawMesh, SR_UTILS_NS::StringAtom name) {
        SR_TRACY_ZONE;
    #ifdef SR_UTILS_ASSIMP
        const aiAnimation* pAnimation = nullptr;
        const aiScene* pScene = static_cast<const aiScene*>(pRawMesh->GetAssimpScene());

        for (uint32_t i = 0; i < pScene->mNumAnimations; ++i) {
            auto&& animationName = pScene->mAnimations[i]->mName;
            if (name == SR_UTILS_NS::StringView(animationName.C_Str(), animationName.length)) {
                pAnimation = pScene->mAnimations[i];
                break;
            }
        }

        if (!pAnimation) {
            return false;
        }

        uint32_t totalKeys = 0;
        uint32_t totalChannels = 0;

        SR_UTILS_NS::Vector<AnimationChannel::LoadSlot> slots;
        {
            SR_TRACY_ZONE_N("Prepare channel slots");
            slots.reserve(pAnimation->mNumChannels);
            uint32_t unnamedChannels = 0;
            for (uint32_t channelIndex = 0; channelIndex < pAnimation->mNumChannels; ++channelIndex) {
                const aiNodeAnim* pChannel = pAnimation->mChannels[channelIndex];
                if (pChannel->mNodeName.length == 0) {
                    ++unnamedChannels;
                    continue;
                }
                slots.emplace_back(AnimationChannel::PrepareLoad(pChannel, m_excludedBones, m_bonePrefixFrom.ToStringView(), m_bonePrefixTo.ToStringView(), totalChannels, totalKeys));
            }
            m_data.channels.resize(totalChannels);

            if (unnamedChannels > 0) {
                SR_LOG("AnimationClipData::LoadChannels() : animation \"{}\" has {} channels without name, they are skipped", name, unnamedChannels);
            }
        }

        m_data.pKeysPool = new KeysPool(totalKeys);

        AnimationChannel::LoadContext context(m_data.channels, *m_data.pKeysPool);
        context.translationScale = m_translationScale;
        context.invTicksPerSecond = static_cast<float_t>(pAnimation->mTicksPerSecond);
        if (context.invTicksPerSecond <= 0.f) {
            /// FBX/Mixamo (и некоторые другие источники) иногда оставляют 0.
            /// В таком случае считаем, что 1 tick == 1/25 sec (дефолт Assimp/FBX пайплайнов).
            context.invTicksPerSecond = 25.f;
        }
        context.invTicksPerSecond = 1.f / context.invTicksPerSecond;

        auto&& pRig = m_rig.GetResource();
        context.pSkeleton = GetSkeleton();
        if (!context.pSkeleton) {
            SR_ERROR("AnimationClipData::LoadChannels() : failed to get skeleton for animation \"{}\"", name);
        }
        context.meshId = pRig ? pRig->GetSkeleton().GetMeshId() : m_skeleton.GetMeshId();

        SR_UTILS_NS::ForEach<SR_UTILS_NS::ExecutionPolicy::Par>(slots.begin(), slots.end(), [&context](const AnimationChannel::LoadSlot& slot) {
            AnimationChannel::Load(slot, context);
        });

        m_data.channels.erase_if([](const AnimationChannel& channel) {
            return channel.GetKeys().empty();
        });

        PostProcess();

        return true;
    #else
        return false;
    #endif
    }

    void AnimationClipData::UnloadClip() {
        CancelRetargetBakes();

        m_skeletonReloadSubscription.Reset();
        m_clipReloadSubscription.Reset();
        m_rigReloadSubscriptions.clear();
        m_data.channels.clear();
        m_data.pKeysPool.Reset();
        m_retargetCache.clear();
        m_rawMesh = SR_UTILS_NS::ResourceRef<SR_HTYPES_NS::RawMesh>();
    }

    void AnimationClipData::ResetRetargetCache() {
        CancelRetargetBakes();
        m_retargetCache.clear();
        ++m_revision;
    }

    void AnimationClipData::CancelRetargetBakes() const {
        if (m_retargetBakes.empty()) {
            return;
        }

        SR_TRACY_ZONE;

        for (auto&& [name, pBake] : m_retargetBakes) {
            pBake->isCancelled.store(true, std::memory_order_relaxed);
        }

        for (auto&& [name, pBake] : m_retargetBakes) {
            if (!pBake->isDone.load(std::memory_order_acquire)) {
                SR_UTILS_NS::TaskManager::Instance().Wait(pBake->taskId);
            }
            RetargetAnimationSystem::Instance().Release(pBake->context);
        }

        m_retargetBakes.clear();
    }

    void AnimationClipData::StartRetargetBake(SR_UTILS_NS::StringAtom targetRigName, const SR_HTYPES_NS::Ref<SkeletonRig>& pSourceRig, const SkeletonRig& targetRig) const {
        SR_TRACY_ZONE;

        auto&& pTargetRig = SR_HTYPES_NS::Ref<SkeletonRig>(const_cast<SkeletonRig*>(&targetRig));

        const_cast<AnimationClipData*>(this)->SubscribeRigReload(*pTargetRig);

        auto&& pBake = new RetargetBake(m_data.channels, pSourceRig, pTargetRig);

        const SR_UTILS_NS::StringAtom sourceRigName = pSourceRig->GetResourceId();
        for (auto&& profile : m_retargetProfiles) {
            if (profile.targetRig.GetId() != targetRigName) {
                continue;
            }
            if (profile.sourceRig.GetId() != sourceRigName && profile.sourceRig.IsValid()) {
                continue;
            }
            profile.CloneTo(pBake->profile);
            break;
        }

        if (!pBake->profile.algorithm) {
            pBake->profile = RetargetProfileEmbedded::CreateDefault();
            pBake->profile.sourceRig = pSourceRig->GetResourcePath();
            pBake->profile.targetRig = targetRig.GetResourcePath();
        }

        pBake->context.pProfile = &pBake->profile;

        if (auto&& pClipRawMesh = m_rawMesh.GetResource()) {
            SR_HTYPES_NS::FlatHashSet<SR_UTILS_NS::StringAtom> animatedBones;
            SR_HTYPES_NS::FlatHashSet<SR_UTILS_NS::StringAtom> rotatedBones;
            for (auto&& channel : m_data.channels) {
                animatedBones.insert(channel.GetChannelName());
                if (channel.GetType() == AnimationChannelType::Rotation) {
                    rotatedBones.insert(channel.GetChannelName());
                }
            }

            const SR_UTILS_NS::StringView prefixFrom = m_bonePrefixFrom.ToStringView();
            const SR_UTILS_NS::StringView prefixTo = m_bonePrefixTo.ToStringView();

            /// узлы без каналов стоят в скелете источника как в rig: корень несёт worldSettings rig.
            /// Поворот без канала не берётся: в позе источника он остаётся из rig, и reference должен с ним совпадать
            pClipRawMesh->GetSceneStructure().ForEachNode(false, [&](const SR_HTYPES_NS::MeshSceneStructure::SceneNode& node) {
                SR_UTILS_NS::StringAtom boneName = node.name;
                const SR_UTILS_NS::StringView nodeName = node.name.ToStringView();
                if (!prefixFrom.empty() && nodeName.starts_with(prefixFrom)) {
                    SR_UTILS_NS::String renamed(prefixTo);
                    renamed += nodeName.substr(prefixFrom.size());
                    boneName = SR_UTILS_NS::StringAtom(renamed);
                }

                if (!animatedBones.contains(boneName)) {
                    return;
                }

                pBake->context.sourceRestTranslations[boneName] = node.localTransform.translation * m_translationScale;

                if (rotatedBones.contains(boneName)) {
                    pBake->context.sourceRestRotations[boneName] = node.localTransform.rotation;
                }
            });
        }

        if (!RetargetAnimationSystem::Instance().Prepare(pBake->context)) {
            SR_ERROR("AnimationClipData::StartRetargetBake() : failed to prepare retarget of animation \"{}\" ({}) to rig \"{}\"", m_clipName, m_clipPath, targetRigName);
            RetargetAnimationSystem::Instance().Release(pBake->context);
            delete pBake;
            m_retargetCache.emplace(targetRigName, AnimationData());
            return;
        }

        /// задача держит сырой указатель: CancelRetargetBakes дожидается её до удаления бейка
        pBake->taskId = SR_UTILS_NS::TaskManager::Instance().ExecuteAsync([pBake](auto&&) {
            pBake->isSuccess = RetargetAnimationSystem::Instance().Bake(pBake->context);
            pBake->isDone.store(true, std::memory_order_release);
        }, SR_UTILS_NS::TaskPriority::Normal);

        SR_UTILS_NS::TaskManager::Instance().SetDescription(pBake->taskId, m_clipName.ToStringView());

        m_retargetBakes.emplace(targetRigName, SR_UTILS_NS::RawPointerHolder<RetargetBake>(pBake));
    }

    void AnimationClipData::FinishRetargetBake(SR_UTILS_NS::StringAtom targetRigName, RetargetBake& bake) const {
        SR_TRACY_ZONE;

        RetargetAnimationSystem::Instance().Release(bake.context);

        if (!bake.isSuccess) {
            SR_ERROR("AnimationClipData::FinishRetargetBake() : failed to retarget animation \"{}\" ({}) from rig \"{}\" to rig \"{}\"", m_clipName, m_clipPath, bake.sourceRig.GetId(), targetRigName);
            m_retargetCache.emplace(targetRigName, AnimationData());
            return;
        }

        SR_LOG("AnimationClipData::FinishRetargetBake() : retargeted animation \"{}\" ({}) from rig \"{}\" to rig \"{}\"", m_clipName, m_clipPath, bake.sourceRig.GetId(), targetRigName);

        AnimationData data;
        data.channels = std::move(bake.context.targetChannels);
        data.pKeysPool = std::move(bake.context.pKeysPool);
        m_retargetCache.emplace(targetRigName, std::move(data));
    }

    void AnimationClipData::LoadClip() {
        SR_TRACY_ZONE;

        UnloadClip();
        m_isDirty = false;
        m_isSourceLoading = false;
        ++m_revision;

        if (m_clipPath.empty()) {
            return;
        }

        SR_HTYPES_NS::RawMeshParams params;
        params.animation = true;

        m_rawMesh = CoreResLoader::Load<SR_HTYPES_NS::RawMesh>(m_clipPath, &params);
        if (!m_rawMesh) {
            SR_ERROR("AnimationClipData::LoadClip() : failed to load raw mesh from path: {}", m_clipPath);
            return;
        }

        if (auto&& pRig = m_rig.GetResource()) {
            SubscribeRigReload(*pRig);
        }

        for (auto&& profile : m_retargetProfiles) {
            if (auto&& pTargetRig = profile.targetRig.GetResource()) {
                SubscribeRigReload(*pTargetRig);
            }
        }

        auto&& pRawMesh = m_rawMesh.GetResource();
        auto&& pSkeleton = GetSkeleton();

        m_clipReloadSubscription = pRawMesh->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
            MarkDirty();
        });

        m_skeletonReloadSubscription = pSkeleton ? pSkeleton->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
            MarkDirty();
        }) : SR_UTILS_NS::Subscription();

        if (!pSkeleton) {
            return;
        }

        /// загрузка FBX асинхронная: по её окончании RELOAD_DONE снова пометит данные грязными
        if (!pRawMesh->CanBeUsed() || !pSkeleton->CanBeUsed()) {
            m_isSourceLoading = true;
            return;
        }

        if (!LoadChannels(pRawMesh.Get(), m_clipName)) {
            SR_UTILS_NS::String animations;
        #ifdef SR_UTILS_ASSIMP
            const aiScene* pScene = static_cast<const aiScene*>(pRawMesh->GetAssimpScene());
            for (uint32_t i = 0; i < pScene->mNumAnimations; ++i) {
                animations += pScene->mAnimations[i]->mName.C_Str();
                if (i < pScene->mNumAnimations - 1) {
                    animations += ", ";
                }
            }
        #endif
            SR_ERROR("AnimationClipData::LoadClip() : wrong animation name \"{}\"!\n\tTotal animations: {}", m_clipName, animations);
            return;
        }
    }

    void AnimationClipData::SubscribeRigReload(SkeletonRig& rig) {
        const SR_UTILS_NS::StringAtom rigId = rig.GetResourceId();
        if (m_rigReloadSubscriptions.count(rigId) > 0) {
            return;
        }

        auto&& subscriptions = m_rigReloadSubscriptions[rigId];

        subscriptions.rigReloadBegin = rig.Subscribe(SR_UTILS_NS::IResource::RELOAD_BEGIN_EVENT, [this](auto&&) {
            CancelRetargetBakes();
        });

        subscriptions.rigReloadDone = rig.Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
            ResetRetargetCache();
        });

        /// загрузка FBX скелета пишет его данные в фоне, а бейк читает их без блокировки
        if (auto&& pSkeleton = rig.GetSkeleton().GetRawMesh()) {
            subscriptions.skeletonReloadBegin = pSkeleton->Subscribe(SR_UTILS_NS::IResource::RELOAD_BEGIN_EVENT, [this](auto&&) {
                CancelRetargetBakes();
            });
            subscriptions.skeletonReloadDone = pSkeleton->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
                ResetRetargetCache();
            });
        }
    }

    bool AnimationClipData::TryMarkBindingReported(const Channels& channels) const noexcept {
        if (m_reportedBindingRevision == m_revision && m_pReportedBindingChannels == &channels) {
            return false;
        }

        m_reportedBindingRevision = m_revision;
        m_pReportedBindingChannels = &channels;

        return true;
    }

    void AnimationClipData::PostProcess() {
        SR_TRACY_ZONE;

        if (m_startTime) {
            for (auto&& channel : m_data.channels) {
                for (auto&& key : channel.GetKeys()) {
                    key.time -= m_startTime.value();
                }
            }
            m_data.channels.erase_if([&](const AnimationChannel& channel) {
                return !channel.GetKeys().empty() && channel.GetKeys().back().time < 0.f;
            });
        }

        for (auto&& [name, lock] : m_lockedBones) {
            for (auto&& channel : m_data.channels) {
                if (channel.GetChannelName() != name) {
                    continue;
                }
                for (auto&& key : channel.GetKeys()) {
                    if (lock.translation != SR_MATH_NS::Axis::None && channel.GetType() == AnimationChannelType::Translation) {
                        key.data.translation = key.data.translation.ZeroAxis(lock.translation);
                    }
                    if (lock.rotation != SR_MATH_NS::Axis::None && channel.GetType() == AnimationChannelType::Rotation) {
                        key.data.rotation = key.data.rotation.EulerAngle().ZeroAxis(lock.rotation).ToQuat();
                    }
                    if (lock.scale != SR_MATH_NS::Axis::None && channel.GetType() == AnimationChannelType::Scaling) {
                        key.data.scaling = key.data.scaling.ZeroAxis(lock.scale);
                    }
                }
            }
        }
    }

    const AnimationClipData::Channels* AnimationClipData::GetChannels(const SkeletonRig* pTargetRig) const {
        SR_TRACY_ZONE;

        Preload();

        if (m_isSourceLoading) {
            return nullptr;
        }

        auto&& pSourceRig = m_rig.GetResource();
        if (!pTargetRig || !pSourceRig) {
            return &m_data.channels;
        }

        const SR_UTILS_NS::StringAtom targetRigName = pTargetRig->GetResourceId();
        if (pSourceRig->GetResourceId() == targetRigName) {
            return &m_data.channels;
        }

        if (auto&& pIt = m_retargetCache.find(targetRigName); pIt != m_retargetCache.end()) {
            /// неудачный бейк: каналы источника
            return pIt->second.pKeysPool ? &pIt->second.channels : &m_data.channels;
        }

        if (auto&& pIt = m_retargetBakes.find(targetRigName); pIt != m_retargetBakes.end()) {
            if (!pIt->second->isDone.load(std::memory_order_acquire)) {
                return nullptr;
            }

            FinishRetargetBake(targetRigName, *pIt->second);
            m_retargetBakes.erase(pIt);

            return GetChannels(pTargetRig);
        }

        if (m_data.channels.empty()) {
            return &m_data.channels;
        }

        auto&& pSourceSkeleton = pSourceRig->GetSkeleton().GetRawMesh();
        auto&& pTargetSkeleton = pTargetRig->GetSkeleton().GetRawMesh();
        if ((pSourceSkeleton && !pSourceSkeleton->CanBeUsed()) || (pTargetSkeleton && !pTargetSkeleton->CanBeUsed())) {
            return nullptr;
        }

        StartRetargetBake(targetRigName, pSourceRig, *pTargetRig);

        return m_retargetCache.count(targetRigName) ? GetChannels(pTargetRig) : nullptr;
    }

    SR_HTYPES_NS::RawMesh* AnimationClipData::GetSkeleton() const {
        auto&& pRig = m_rig.GetResource();
        auto&& pSkeleton = pRig ? pRig->GetSkeleton().GetRawMesh() : m_skeleton.GetRawMesh();
        return const_cast<SR_HTYPES_NS::RawMesh*>(pSkeleton.Get());
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationClip::OnAssetLoaded() {
        SR_TRACY_ZONE;

        if (!GetClip()) {
            SetData(SR_UTILS_NS::AssetData::Ptr(new AnimationClipData()));
        }

        GetClip()->Preload();

        Super::OnAssetLoaded();
    }

    AnimationClipData* AnimationClip::GetClip() const {
        return dynamic_cast<AnimationClipData*>(const_cast<SR_UTILS_NS::AssetData*>(GetData().Get()));
    }
}
