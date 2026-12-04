//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationClipPlayback.h>
#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/Skeleton.h>
#include <Graphics/Animations/Bone.h>

namespace SR_ANIMATIONS_NS {
    void AnimationClipPlayback::Update(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip, const float_t speed, const AnimationStateLoopMode loopMode) {
        SR_TRACY_ZONE;

        auto&& pChannels = Bind(context, runtime, clip);
        if (!pChannels) {
            return;
        }

        if (runtime.pendingNormalizedTime >= 0.f) {
            runtime.SetNormalizedTime(runtime.pendingNormalizedTime);
        }

        if (runtime.lastFrame != context.frame) {
            runtime.lastFrame = context.frame;
            AdvanceTime(context, runtime, *clip.GetData<AnimationClipData>(), speed, loopMode);
            runtime.sampleTime = runtime.time;
        }

        if (context.pPose) {
            Sample(context, runtime, *pChannels, runtime.sampleTime, *context.pPose);
        }
    }

    const SR_UTILS_NS::Vector<AnimationChannel>* AnimationClipPlayback::Bind(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip) {
        auto&& pClip = clip.GetData<AnimationClipData>();
        if (!pClip) {
            runtime.isWaiting = false;
            runtime.isFailed = false;
            return nullptr;
        }

        auto&& pChannels = pClip->GetChannels(context.pRig);
        runtime.isWaiting = !pChannels;
        if (!pChannels) {
            runtime.isFailed = false;
            return nullptr;
        }

        const uint64_t hierarchyId = context.pSkeleton ? context.pSkeleton->GetBoneHierarchy().GetId() : SR_UINT64_MAX;

        /// ревизии берутся после GetChannels: он перезагружает каналы и меняет ревизию данных
        if (runtime.compiledSlotRevision != clip.GetRevision() || runtime.compiledClipRevision != pClip->GetRevision() ||
            runtime.compiledHierarchyId != hierarchyId || runtime.pCompiledRig != context.pRig
        ) {
            runtime.compiled = false;
        }

        runtime.isFailed = !Compile(context, runtime, *pClip, *pChannels);
        if (runtime.isFailed) {
            return nullptr;
        }

        runtime.compiledSlotRevision = clip.GetRevision();
        runtime.compiledClipRevision = pClip->GetRevision();
        runtime.compiledHierarchyId = hierarchyId;
        runtime.pCompiledRig = context.pRig;

        if (runtime.channelBones.size() != pChannels->size()) SR_UNLIKELY_ATTRIBUTE {
            runtime.compiled = false;
            return nullptr;
        }

        return pChannels;
    }

    void AnimationClipPlayback::Sample(const UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::Vector<AnimationChannel>& channels, const float_t time, AnimationPose& pose) {
        pose.CopyFrom(*context.pReferencePose);

        const auto channelsCount = static_cast<uint32_t>(channels.size());
        for (uint32_t i = 0; i < channelsCount; ++i) {
            const uint16_t boneIndex = runtime.channelBones[i];
            if (boneIndex == SR_UINT16_MAX) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }
            channels[i].Sample(time, runtime.channelHints[i], pose, boneIndex);
        }
    }

    void AnimationClipPlayback::AdvanceTime(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const float_t speed, const AnimationStateLoopMode loopMode) {
        const float_t time = runtime.time + context.dt * clip.GetSpeed() * speed;

        if (runtime.duration <= 0.f) {
            runtime.time = 0.f;
            return;
        }

        const bool isOnce = loopMode == AnimationStateLoopMode::FromClip ? clip.GetLoopMode() == AnimationLoopMode::Once : loopMode == AnimationStateLoopMode::Once;
        if (isOnce) {
            runtime.time = SR_CLAMP(time, 0.f, runtime.duration);
            return;
        }

        runtime.time = std::fmod(time, runtime.duration);
        if (runtime.time < 0.f) {
            runtime.time += runtime.duration;
        }
    }

    void AnimationClipPlayback::Prepare(const UpdateContext& context, const SR_UTILS_NS::AssetSlot& clip) {
        if (auto&& pClip = clip.GetData<AnimationClipData>()) {
            SR_MAYBE_UNUSED auto&& pChannels = pClip->GetChannels(context.pRig);
        }
    }

    void AnimationClipPlayback::AssignClip(SR_UTILS_NS::AssetSlot& target, const SR_UTILS_NS::AssetSlot& source) {
        switch (source.GetMode()) {
            case SR_UTILS_NS::AssetSlotMode::File:
                target.SetFile(source.GetPath());
                break;
            case SR_UTILS_NS::AssetSlotMode::Embedded:
                target.SetEmbedded(SR_UTILS_NS::AssetData::Ptr(source.GetDataBase()));
                break;
            default:
                target.Reset();
                break;
        }
    }

    bool AnimationClipPlayback::Compile(UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const SR_UTILS_NS::Vector<AnimationChannel>& channels) {
        if (runtime.compiled) {
            return true;
        }

        SR_TRACY_ZONE;

        if (!context.pSkeleton) {
            SR_WARN("AnimationClipPlayback::Compile() : skeleton is nullptr!");
            return false;
        }

        if (channels.empty()) {
            return false;
        }

        const bool isReport = clip.TryMarkBindingReported(channels);
        uint32_t channelsWithoutBone = 0;
        SR_UTILS_NS::String missingBones;
        SR_UTILS_NS::StringAtom lastMissingBone;

        /// у каналов после ретаргета другой набор ключей
        runtime.duration = 0.f;
        for (auto&& channel : channels) {
            if (!channel.GetKeys().empty()) {
                runtime.duration = SR_MAX(runtime.duration, channel.GetKeys().back().time);
            }
        }

        runtime.channelBones.resize(channels.size());
        runtime.channelHints.resize(channels.size());

        for (uint32_t i = 0; i < channels.size(); ++i) {
            auto&& channel = channels[i];
            runtime.channelBones[i] = SR_UINT16_MAX;
            runtime.channelHints[i] = 0;

            if (!channel.HasBoneIndex()) {
                ++channelsWithoutBone;
                continue;
            }

            const uint16_t boneIndex = context.pSkeleton->GetAnimationBoneIndex(channel.GetChannelName());
            if (boneIndex == SR_UINT16_MAX) {
                if (isReport && channel.GetChannelName() != lastMissingBone) {
                    if (!missingBones.empty()) {
                        missingBones += ", ";
                    }
                    missingBones += channel.GetChannelName().ToStringView();
                    lastMissingBone = channel.GetChannelName();
                }
                continue;
            }

            runtime.channelBones[i] = boneIndex;

            if (context.pAnimatedBones && boneIndex < context.pAnimatedBones->size()) {
                auto&& components = (*context.pAnimatedBones)[boneIndex];
                switch (channel.GetType()) {
                    case AnimationChannelType::Translation: components |= AnimationPoseComponent::Translation; break;
                    case AnimationChannelType::Rotation: components |= AnimationPoseComponent::Rotation; break;
                    case AnimationChannelType::Scaling: components |= AnimationPoseComponent::Scale; break;
                    default: break;
                }
            }
        }

        if (isReport && channelsWithoutBone > 0) {
            SR_LOG("AnimationClipPlayback::Compile() : clip \"{}\" has {} channels without mesh bone, they are not bound to the skeleton", clip.GetClipName(), channelsWithoutBone);
        }

        if (isReport && !missingBones.empty()) {
            SR_WARN("AnimationClipPlayback::Compile() : bones of clip \"{}\" not found in skeleton \"{}\": {}", clip.GetClipName(), context.pSkeleton->GetGameObject()->GetName(), missingBones);
        }

        runtime.compiled = true;

        return true;
    }
}
