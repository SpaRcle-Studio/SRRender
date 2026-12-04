//
// Created by Monika on 08.05.2023.
//

#include <Graphics/Animations/AnimationState.h>
#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/Skeleton.h>
#include <Graphics/Animations/Bone.h>
#include <Graphics/Animations/AnimationStateMachine.h>

#include <Utils/FileSystem/PathDataAccessor.h>

#include <Codegen/AnimationState.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationState::AnimationState() { }

    AnimationState::~AnimationState() = default;

    SR_UTILS_NS::StringAtom AnimationState::GetStateName() const noexcept {
        return m_stateName.empty() ? GetDefaultStateName() : m_stateName;
    }

    SR_UTILS_NS::StringAtom AnimationState::GetDefaultStateName() const noexcept {
        return GetMeta()->GetFactoryName();
    }

    uint32_t AnimationState::GetStateIndex() const noexcept {
        if (!m_machine) {
            return SR_ID_INVALID;
        }

        auto&& states = m_machine->GetStates();
        for (uint32_t i = 0; i < states.size(); ++i) {
            if (states[i].Get() == this) {
                return i;
            }
        }

        return SR_ID_INVALID;
    }

    void AnimationState::OnStateRemoved(uint32_t stateIndex) {
        m_transitions.erase_if([stateIndex](const SR_HTYPES_NS::Ref<AnimationStateTransition>& pTransition) {
            return pTransition->GetTargetIndex() == static_cast<int32_t>(stateIndex);
        });
    }

    void AnimationState::RemoveTransition(AnimationStateTransition* pTransition) {
        m_transitions.erase_if([pTransition](const SR_HTYPES_NS::Ref<AnimationStateTransition>& pT) {
            return pT.Get() == pTransition;
        });
        MarkMachineDirty();
    }

    void AnimationState::MarkMachineDirty() {
        if (m_machine) {
            m_machine->MarkDirty();
        }
    }

    AnimationStateRuntime::Ptr AnimationState::CreateRuntime() const {
        return AnimationStateRuntime::Ptr(new AnimationStateRuntime());
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationClipStateRuntime::Reset() {
        time = 0.f;
        sampleTime = 0.f;
        lastFrame = SR_UINT64_MAX;
    }

    float_t AnimationClipStateRuntime::GetProgress() const noexcept {
        if (duration <= 0.f) {
            return 1.f;
        }
        return time / duration;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationClipState::~AnimationClipState() {
        SetClip(nullptr);
    }

    AnimationStateRuntime::Ptr AnimationClipState::CreateRuntime() const {
        auto&& pRuntime = new AnimationClipStateRuntime();
        pRuntime->duration = m_clip ? m_clip->GetDuration() : 0.f;
        return AnimationStateRuntime::Ptr(pRuntime);
    }

    void AnimationClipState::Update(UpdateContext& context, AnimationStateRuntime& runtime) const {
        SR_TRACY_ZONE;

        auto&& clipRuntime = static_cast<AnimationClipStateRuntime&>(runtime);

        if (!Compile(context, clipRuntime)) {
            return;
        }

        auto&& channels = m_clip->GetChannels(context.pRig);
        const auto channelsCount = static_cast<uint32_t>(channels.size());

        if (clipRuntime.channelBones.size() != channelsCount) SR_UNLIKELY_ATTRIBUTE {
            clipRuntime.compiled = false;
            return;
        }

        if (clipRuntime.lastFrame != context.frame) {
            clipRuntime.lastFrame = context.frame;
            clipRuntime.sampleTime = clipRuntime.time;
            AdvanceTime(clipRuntime, context.dt);
        }

        auto&& pose = *context.pPose;
        pose.CopyFrom(*context.pReferencePose);

        for (uint32_t i = 0; i < channelsCount; ++i) {
            const uint16_t boneIndex = clipRuntime.channelBones[i];
            if (boneIndex == SR_UINT16_MAX) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }
            channels[i].Sample(clipRuntime.sampleTime, clipRuntime.channelHints[i], pose, boneIndex);
        }
    }

    void AnimationClipState::AdvanceTime(AnimationClipStateRuntime& runtime, float_t dt) const {
        const float_t time = runtime.time + dt * m_clip->GetSpeed();

        if (runtime.duration <= 0.f) {
            runtime.time = 0.f;
            return;
        }

        if (m_clip->GetLoopMode() == AnimationLoopMode::Once) {
            runtime.time = SR_CLAMP(time, 0.f, runtime.duration);
            return;
        }

        runtime.time = std::fmod(time, runtime.duration);
        if (runtime.time < 0.f) {
            runtime.time += runtime.duration;
        }
    }

    bool AnimationClipState::SetClip(const SR_HTYPES_NS::Ref<AnimationClip>& pClip) {
        SR_TRACY_ZONE;

        if (m_clip == pClip) {
            return false;
        }

        if (m_clip) {
            m_clip->RemoveUsePoint();
        }

        if (pClip) {
            pClip->AddUsePoint();
        }

        m_clip = pClip;
        MarkMachineDirty();

        return true;
    }

    bool AnimationClipState::Compile(UpdateContext& context, AnimationClipStateRuntime& runtime) const {
        if (runtime.compiled) {
            return true;
        }

        SR_TRACY_ZONE;

        if (!m_clip) {
            SR_ERROR("AnimationClipState::Compile() : clip is nullptr! Clip name: {}", m_animation);
            return false;
        }

        if (!context.pSkeleton) {
            SR_WARN("AnimationClipState::Compile() : skeleton is nullptr!");
            return false;
        }

        auto&& channels = m_clip->GetChannels(context.pRig);
        if (channels.empty()) {
            return false;
        }

        /// ретаргет бейкает каналы с другим набором ключей, поэтому длительность считается по каналам, которые будут играть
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
                SR_ERROR("AnimationClipState::Compile() : channel \"{}\" has no bone index!", channel.GetChannelName());
                continue;
            }

            const uint16_t boneIndex = context.pSkeleton->GetAnimationBoneIndex(channel.GetChannelName());
            if (boneIndex == SR_UINT16_MAX) {
                SR_WARN("AnimationClipState::Compile() : bone \"{}\" not found in skeleton \"{}\"!", channel.GetChannelName(), context.pSkeleton->GetGameObject()->GetName());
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

        runtime.compiled = true;

        return true;
    }

    void AnimationClipState::OnPostLoad() {
        UpdateClip();
        Super::OnPostLoad();
    }

    void AnimationClipState::UpdateClip() {
        SR_TRACY_ZONE;
        if (!m_animation.empty()) {
            if (auto&& pClip = SR_UTILS_NS::Asset::Load<AnimationClip>(m_animation)) {
                SetClip(pClip);
            }
            else {
                SR_ERROR("AnimationClipState::OnPostLoad() : failed to load clip \"{}\"!", m_animation);
            }
        }
    }

    void AnimationClipState::CloneTo(SR_UTILS_NS::SRClass& clone) const {
        Super::CloneTo(clone);
        static_cast<AnimationClipState&>(clone).UpdateClip();
    }

    SR_UTILS_NS::StringAtom AnimationClipState::GetDefaultStateName() const noexcept {
        return m_clip ? m_clip->GetClipName() : Super::GetDefaultStateName();
    }
}
