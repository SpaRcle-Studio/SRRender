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
        pendingNormalizedTime = -1.f;
        if (cycleOffset > 0.f) {
            SetNormalizedTime(cycleOffset);
        }
    }

    void AnimationClipStateRuntime::SetNormalizedTime(float_t normalizedTime) {
        lastFrame = SR_UINT64_MAX;

        if (!compiled || duration <= 0.f) {
            pendingNormalizedTime = SR_MAX(normalizedTime, 0.f);
            return;
        }

        pendingNormalizedTime = -1.f;
        time = SR_CLAMP(normalizedTime, 0.f, 1.f) * duration;
        sampleTime = time;
    }

    float_t AnimationClipStateRuntime::GetProgress() const noexcept {
        if (isWaiting) {
            return 0.f;
        }
        if (duration <= 0.f) {
            return 1.f;
        }
        return time / duration;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationClipState::AnimationClipState()
        : Super()
        , m_clip(AnimationClip::GetClassStaticName(), AnimationClipData::GetClassStaticName())
    { }

    AnimationClipState::~AnimationClipState() = default;

    AnimationStateRuntime::Ptr AnimationClipState::CreateRuntime() const {
        auto&& pRuntime = new AnimationClipStateRuntime();
        pRuntime->cycleOffset = m_cycleOffset;
        pRuntime->Reset();
        return AnimationStateRuntime::Ptr(pRuntime);
    }

    void AnimationClipState::Update(UpdateContext& context, AnimationStateRuntime& runtime) const {
        SR_TRACY_ZONE;

        auto&& clipRuntime = static_cast<AnimationClipStateRuntime&>(runtime);

        auto&& pClip = m_clip.GetData<AnimationClipData>();
        if (!pClip) {
            clipRuntime.isWaiting = false;
            return;
        }

        auto&& pChannels = pClip->GetChannels(context.pRig);
        clipRuntime.isWaiting = !pChannels;
        if (!pChannels) {
            return;
        }

        auto&& channels = *pChannels;
        const auto channelsCount = static_cast<uint32_t>(channels.size());

        /// ревизии берутся после GetChannels: он перезагружает каналы и меняет ревизию данных
        if (clipRuntime.compiledSlotRevision != m_clip.GetRevision() || clipRuntime.compiledClipRevision != pClip->GetRevision()) {
            clipRuntime.compiled = false;
        }

        if (!Compile(context, clipRuntime, channels)) {
            return;
        }

        clipRuntime.compiledSlotRevision = m_clip.GetRevision();
        clipRuntime.compiledClipRevision = pClip->GetRevision();

        if (clipRuntime.channelBones.size() != channelsCount) SR_UNLIKELY_ATTRIBUTE {
            clipRuntime.compiled = false;
            return;
        }

        if (clipRuntime.pendingNormalizedTime >= 0.f) {
            clipRuntime.SetNormalizedTime(clipRuntime.pendingNormalizedTime);
        }

        if (clipRuntime.lastFrame != context.frame) {
            clipRuntime.lastFrame = context.frame;
            clipRuntime.sampleTime = clipRuntime.time;
            AdvanceTime(context, clipRuntime, *pClip);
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

    void AnimationClipState::AdvanceTime(const UpdateContext& context, AnimationClipStateRuntime& runtime, const AnimationClipData& clip) const {
        float_t speed = clip.GetSpeed() * m_speed;
        if (!m_speedParameter.empty() && context.pParameters) {
            speed *= context.pParameters->GetFloat(m_speedParameter).value_or(1.f);
        }

        const float_t time = runtime.time + context.dt * speed;

        if (runtime.duration <= 0.f) {
            runtime.time = 0.f;
            return;
        }

        const bool isOnce = m_loopMode == AnimationStateLoopMode::FromClip ? clip.GetLoopMode() == AnimationLoopMode::Once : m_loopMode == AnimationStateLoopMode::Once;
        if (isOnce) {
            runtime.time = SR_CLAMP(time, 0.f, runtime.duration);
            return;
        }

        runtime.time = std::fmod(time, runtime.duration);
        if (runtime.time < 0.f) {
            runtime.time += runtime.duration;
        }
    }

    void AnimationClipState::Prepare(const UpdateContext& context) const {
        if (auto&& pClip = m_clip.GetData<AnimationClipData>()) {
            SR_MAYBE_UNUSED auto&& pChannels = pClip->GetChannels(context.pRig);
        }
    }

    void AnimationClipState::SetClip(const SR_UTILS_NS::AssetSlot& source) {
        SR_TRACY_ZONE;

        switch (source.GetMode()) {
            case SR_UTILS_NS::AssetSlotMode::File:
                m_clip.SetFile(source.GetPath());
                break;
            case SR_UTILS_NS::AssetSlotMode::Embedded:
                m_clip.SetEmbedded(SR_UTILS_NS::AssetData::Ptr(source.GetDataBase()));
                break;
            default:
                m_clip.Reset();
                break;
        }

        MarkMachineDirty();
    }

    bool AnimationClipState::Compile(UpdateContext& context, AnimationClipStateRuntime& runtime, const SR_UTILS_NS::Vector<AnimationChannel>& channels) const {
        if (runtime.compiled) {
            return true;
        }

        SR_TRACY_ZONE;

        if (!context.pSkeleton) {
            SR_WARN("AnimationClipState::Compile() : skeleton is nullptr!");
            return false;
        }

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

    SR_UTILS_NS::StringAtom AnimationClipState::GetDefaultStateName() const noexcept {
        if (auto&& pClip = m_clip.GetData<AnimationClipData>()) {
            return pClip->GetClipName();
        }
        return Super::GetDefaultStateName();
    }

    /// ----------------------------------------------------------------------------------------------------------------

    SR_UTILS_NS::StringAtom AnimationAnyState::GetDefaultStateName() const noexcept {
        static const SR_UTILS_NS::StringAtom name = "Any State";
        return name;
    }

    SR_UTILS_NS::StringAtom AnimationExitState::GetDefaultStateName() const noexcept {
        static const SR_UTILS_NS::StringAtom name = "Exit";
        return name;
    }
}
