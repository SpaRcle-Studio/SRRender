//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationClipPlayback.h>
#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationBoneMask.h>
#include <Graphics/Animations/Skeleton.h>
#include <Graphics/Animations/Bone.h>

#include <Utils/Animations/SkeletonRig.h>

namespace SR_ANIMATIONS_NS {
    void AnimationClipPlayback::Update(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::AssetSlot& clip, const float_t speed, const AnimationStateLoopMode loopMode) {
        SR_TRACY_ZONE;

        auto&& pChannels = Bind(context, runtime, clip);
        if (!pChannels) {
            return;
        }

        auto&& clipData = *clip.GetData<AnimationClipData>();

        if (runtime.pendingNormalizedTime >= 0.f) {
            runtime.SetNormalizedTime(runtime.pendingNormalizedTime);
        }

        if (runtime.lastFrame != context.frame) {
            runtime.lastFrame = context.frame;
            AdvanceTime(context, runtime, clipData, speed, loopMode);
            runtime.sampleTime = runtime.time;
            CollectEvents(context, runtime, clipData, context.weight);
        }

        if (context.pPose) {
            Sample(context, runtime, clipData, *pChannels, runtime.sampleTime, *context.pPose);
            ExtractRootMotion(runtime, *pChannels, runtime.advanceFrom, runtime.advanceDelta, *context.pPose);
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

        const SR_UTILS_NS::Vector<AnimationChannel>* pAdditiveChannels = nullptr;
        uint64_t additiveSlotRevision = 0;
        uint64_t additiveRevision = 0;

        if (pClip->GetAdditiveReference() == AnimationAdditiveReference::Clip) {
            auto&& additiveSlot = pClip->GetAdditiveClip();
            if (auto&& pAdditiveClip = additiveSlot.GetData<AnimationClipData>()) {
                pAdditiveChannels = pAdditiveClip->GetChannels(context.pRig);
                if (!pAdditiveChannels) {
                    runtime.isWaiting = true;
                    runtime.isFailed = false;
                    return nullptr;
                }
                additiveRevision = pAdditiveClip->GetRevision();
            }
            additiveSlotRevision = additiveSlot.GetRevision();
        }

        const uint64_t hierarchyId = context.pSkeleton ? context.pSkeleton->GetBoneHierarchy().GetId() : SR_UINT64_MAX;

        /// ревизии берутся после GetChannels: он перезагружает каналы и меняет ревизию данных
        if (runtime.compiledSlotRevision != clip.GetRevision() || runtime.compiledClipRevision != pClip->GetRevision() ||
            runtime.compiledHierarchyId != hierarchyId || runtime.pCompiledRig != context.pRig ||
            runtime.compiledAdditiveSlotRevision != additiveSlotRevision || runtime.compiledAdditiveRevision != additiveRevision
        ) {
            runtime.compiled = false;
        }

        runtime.isFailed = !Compile(context, runtime, *pClip, *pChannels, pAdditiveChannels);
        if (runtime.isFailed) {
            return nullptr;
        }

        runtime.compiledSlotRevision = clip.GetRevision();
        runtime.compiledClipRevision = pClip->GetRevision();
        runtime.compiledHierarchyId = hierarchyId;
        runtime.pCompiledRig = context.pRig;
        runtime.compiledAdditiveSlotRevision = additiveSlotRevision;
        runtime.compiledAdditiveRevision = additiveRevision;

        if (runtime.channelBones.size() != pChannels->size() || runtime.curveIndices.size() != pClip->GetPropertyCurves().size()) SR_UNLIKELY_ATTRIBUTE {
            runtime.compiled = false;
            return nullptr;
        }

        return pChannels;
    }

    void AnimationClipPlayback::Sample(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip,
        const SR_UTILS_NS::Vector<AnimationChannel>& channels, const float_t time, AnimationPose& pose
    ) {
        pose.CopyFrom(*context.pReferencePose);

        const auto channelsCount = static_cast<uint32_t>(SR_MIN(channels.size(), runtime.channelBones.size()));
        for (uint32_t i = 0; i < channelsCount; ++i) {
            const uint16_t boneIndex = runtime.channelBones[i];
            if (boneIndex == SR_UINT16_MAX) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }
            channels[i].Sample(time, runtime.channelHints[i], pose, boneIndex);
        }

        auto&& curves = clip.GetPropertyCurves();
        const auto curvesCount = static_cast<uint32_t>(SR_MIN(curves.size(), runtime.curveIndices.size()));
        for (uint32_t i = 0; i < curvesCount; ++i) {
            const uint32_t index = runtime.curveIndices[i];
            if (index < pose.GetCurvesCount()) {
                pose.SetCurve(index, curves[i].curve.Evaluate(time, runtime.curveHints[i]), 1.f);
            }
        }

        runtime.rootMotion.Remove(pose);

        if (runtime.pAdditiveBase) {
            pose.MakeAdditive(*runtime.pAdditiveBase);
        }
    }

    void AnimationClipPlayback::ExtractRootMotion(AnimationClipStateRuntime& runtime, const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t from, float_t delta, AnimationPose& pose) {
        if (!runtime.rootMotion.IsValid() || runtime.pAdditiveBase) {
            return;
        }
        pose.SetRootMotion(runtime.rootMotion.Extract(channels, from, delta, runtime.duration, runtime.isLooping));
    }

    void AnimationClipPlayback::CollectEvents(const UpdateContext& context, const AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const float_t weight) {
        if (!context.pEvents) {
            return;
        }
        AnimationClipEventsUtils::Collect(clip.GetEvents(), runtime.advanceFrom, runtime.advanceDelta, runtime.duration, runtime.isLooping, weight, *context.pEvents);
    }

    void AnimationClipPlayback::AdvanceTime(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const float_t speed, const AnimationStateLoopMode loopMode) {
        const float_t delta = context.dt * clip.GetSpeed() * speed;
        const float_t time = runtime.time + delta;

        runtime.advanceFrom = runtime.time;
        runtime.advanceDelta = 0.f;

        const bool isOnce = loopMode == AnimationStateLoopMode::FromClip ? clip.GetLoopMode() == AnimationLoopMode::Once : loopMode == AnimationStateLoopMode::Once;
        runtime.isLooping = !isOnce;

        if (runtime.duration <= 0.f) {
            runtime.time = 0.f;
            return;
        }

        if (isOnce) {
            runtime.time = SR_CLAMP(time, 0.f, runtime.duration);
            runtime.advanceDelta = runtime.time - runtime.advanceFrom;
            return;
        }

        runtime.advanceDelta = delta;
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

    bool AnimationClipPlayback::Compile(UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip,
        const SR_UTILS_NS::Vector<AnimationChannel>& channels, const SR_UTILS_NS::Vector<AnimationChannel>* pAdditiveChannels
    ) {
        if (runtime.compiled) {
            return true;
        }

        SR_TRACY_ZONE;

        auto&& curves = clip.GetPropertyCurves();
        if (channels.empty() && curves.empty()) {
            return false;
        }

        const bool isReport = clip.TryMarkBindingReported(channels);

        if (!context.pSkeleton && !channels.empty()) {
            if (isReport) {
                SR_WARN("AnimationClipPlayback::Compile() : clip \"{}\" animates bones, but the animator has no skeleton!", clip.GetClipName());
            }
            return false;
        }

        uint32_t channelsWithoutBone = 0;
        SR_UTILS_NS::String missingBones;
        SR_UTILS_NS::StringAtom lastMissingBone;

        /// у каналов после ретаргета другой набор ключей
        runtime.duration = clip.GetCurvesDuration();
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

        runtime.curveIndices.resize(curves.size());
        runtime.curveHints.resize(curves.size());
        for (uint32_t i = 0; i < curves.size(); ++i) {
            runtime.curveIndices[i] = context.pProperties ? context.pProperties->Register(curves[i]) : SR_ID_INVALID;
            runtime.curveHints[i] = 0;
        }

        runtime.syncTrack.Build(clip.GetSyncMarkers(), runtime.duration);

        CompileRootMotion(context, runtime, clip, channels, isReport);
        CompileAdditive(context, runtime, clip, channels, pAdditiveChannels);

        runtime.compiled = true;

        return true;
    }

    void AnimationClipPlayback::CompileRootMotion(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip, const SR_UTILS_NS::Vector<AnimationChannel>& channels, bool isReport) {
        runtime.rootMotion.Clear();

        if (!clip.HasRootMotion() || !context.pSkeleton || !context.pReferencePose) {
            return;
        }

        const SR_UTILS_NS::StringAtom boneName = clip.GetRootMotionBone();
        uint16_t bone = context.pSkeleton->GetAnimationBoneIndex(boneName);
        if (bone == SR_UINT16_MAX && context.pRig) {
            if (const SR_UTILS_NS::StringAtom rigBone = context.pRig->GetBoneName(boneName); !rigBone.empty()) {
                bone = context.pSkeleton->GetAnimationBoneIndex(rigBone);
            }
        }

        auto&& referencePose = *context.pReferencePose;

        /// кость 0 - сам объект скелета: её движение и есть перемещение объекта
        if (bone == SR_UINT16_MAX || bone == 0 || bone >= referencePose.GetBonesCount()) {
            if (isReport) {
                SR_WARN("AnimationClipPlayback::CompileRootMotion() : root motion bone \"{}\" of clip \"{}\" not found in the skeleton!", boneName, clip.GetClipName());
            }
            return;
        }

        uint32_t translationChannel = SR_ID_INVALID;
        uint32_t rotationChannel = SR_ID_INVALID;
        for (uint32_t i = 0; i < runtime.channelBones.size(); ++i) {
            if (runtime.channelBones[i] != bone) {
                continue;
            }
            if (channels[i].GetType() == AnimationChannelType::Translation) {
                translationChannel = i;
            }
            else if (channels[i].GetType() == AnimationChannelType::Rotation) {
                rotationChannel = i;
            }
        }

        SR_UTILS_NS::Vector<AnimationRootMotionParent> parents;
        auto&& hierarchy = context.pSkeleton->GetBoneHierarchy();
        for (uint16_t parent = hierarchy.GetParent(bone); parent != SR_UINT16_MAX && parent != 0 && parent < referencePose.GetBonesCount(); parent = hierarchy.GetParent(parent)) {
            auto&& transform = parents.emplace_back();
            transform.translation = referencePose.GetTranslations()[parent];
            transform.rotation = referencePose.GetRotations()[parent];
            transform.scale = referencePose.GetScales()[parent];
        }

        runtime.rootMotion.Build(clip.GetRootMotionMode(), clip.IsRootMotionRotation(), bone, translationChannel, rotationChannel,
            referencePose.GetTranslations()[bone], referencePose.GetRotations()[bone], parents, channels);
    }

    void AnimationClipPlayback::CompileAdditive(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip,
        const SR_UTILS_NS::Vector<AnimationChannel>& channels, const SR_UTILS_NS::Vector<AnimationChannel>* pAdditiveChannels
    ) {
        runtime.pAdditiveBase.Reset();

        if (!context.pReferencePose) {
            return;
        }

        switch (clip.GetAdditiveReference()) {
            case AnimationAdditiveReference::FirstFrame: {
                auto&& pBase = new AnimationPose();
                Sample(context, runtime, clip, channels, 0.f, *pBase);
                runtime.pAdditiveBase = pBase;
                break;
            }
            case AnimationAdditiveReference::Clip: {
                auto&& pBase = new AnimationPose();
                pBase->CopyFrom(*context.pReferencePose);

                if (pAdditiveChannels && context.pSkeleton) {
                    const float_t time = clip.GetAdditiveTime();
                    for (auto&& channel : *pAdditiveChannels) {
                        if (!channel.HasBoneIndex()) {
                            continue;
                        }
                        const uint16_t boneIndex = context.pSkeleton->GetAnimationBoneIndex(channel.GetChannelName());
                        uint32_t hint = 0;
                        channel.Sample(time, hint, *pBase, boneIndex);
                    }
                }

                runtime.rootMotion.Remove(*pBase);
                runtime.pAdditiveBase = pBase;
                break;
            }
            default:
                break;
        }
    }
}
