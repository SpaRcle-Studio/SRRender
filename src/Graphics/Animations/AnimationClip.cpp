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
            slots.resize(pAnimation->mNumChannels);
            for (uint32_t channelIndex = 0; channelIndex < pAnimation->mNumChannels; ++channelIndex) {
                slots[channelIndex] = AnimationChannel::PrepareLoad(pAnimation->mChannels[channelIndex], m_excludedBones, m_bonePrefixFrom.ToStringView(), m_bonePrefixTo.ToStringView(), totalChannels, totalKeys);
            }
            m_data.channels.resize(totalChannels);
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

        aiNodeAnim** pChannelsBegin = pAnimation->mChannels;
        aiNodeAnim** pChannelsEnd = pAnimation->mChannels + pAnimation->mNumChannels;
        SR_UTILS_NS::ForEach<SR_UTILS_NS::ExecutionPolicy::ParUnSeq>(pChannelsBegin, pChannelsEnd, [&](aiNodeAnim* const& pChannel) {
            const auto channelIndex = &pChannel - pChannelsBegin;
            if (pChannel->mNodeName.length == 0) {
                SR_LOG("AnimationClipData::LoadChannels() : channel name is empty! Animation name: {}, Channel index: {}", name, channelIndex);
                return;
            }
            AnimationChannel::Load(pChannel, slots[channelIndex], context);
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
        m_duration = 0.f;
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
        auto&& pBake = new RetargetBake(m_data.channels, pSourceRig, pTargetRig);

        const SR_UTILS_NS::StringAtom sourceRigName = pSourceRig->GetResourceId();
        for (auto&& profile : m_retargetProfiles) {
            if (profile.targetRig.GetId() != targetRigName) {
                continue;
            }
            if (profile.sourceRig.GetId() != sourceRigName && profile.sourceRig.IsValid()) {
                continue;
            }
            pBake->profile = profile;
            break;
        }

        if (!pBake->profile.algorithm) {
            pBake->profile = RetargetProfileEmbedded::CreateDefault();
            pBake->profile.sourceRig = pSourceRig->GetResourcePath();
            pBake->profile.targetRig = targetRig.GetResourcePath();
        }

        pBake->context.pProfile = &pBake->profile;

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

        if (m_rig.IsValid()) {
            auto&& pRig = m_rig.GetResource();
            m_rigReloadSubscriptions.emplace_back(pRig->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
                ResetRetargetCache();
            }));
        }

        for (auto&& profile : m_retargetProfiles) {
            if (profile.targetRig.IsValid()) {
                auto&& pTargetRig = profile.targetRig.GetResource();
                m_rigReloadSubscriptions.emplace_back(pTargetRig->Subscribe(SR_UTILS_NS::IResource::RELOAD_DONE_EVENT, [this](auto&&) {
                    ResetRetargetCache();
                }));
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

        for (auto&& channel : m_data.channels) {
            if (!channel.GetKeys().empty()) {
                m_duration = SR_MAX(m_duration, channel.GetKeys().back().time);
            }
        }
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

    float_t AnimationClipData::GetDuration() const {
        Preload();
        return m_duration;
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
