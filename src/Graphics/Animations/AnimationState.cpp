//
// Created by Monika on 08.05.2023.
//

#include <Graphics/Animations/AnimationState.h>
#include <Graphics/Animations/AnimationClipPlayback.h>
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
        advanceFrom = 0.f;
        advanceDelta = 0.f;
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
        advanceFrom = time;
        advanceDelta = 0.f;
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
        float_t speed = m_speed;
        if (!m_speedParameter.empty() && context.pParameters) {
            speed *= context.pParameters->GetFloat(m_speedParameter).value_or(1.f);
        }

        auto&& clipRuntime = static_cast<AnimationClipStateRuntime&>(runtime);
        AnimationClipPlayback::Update(context, clipRuntime, m_clip, speed, m_loopMode);

        if (m_loopMode == AnimationStateLoopMode::FromClip) {
            auto&& pClip = m_clip.GetData<AnimationClipData>();
            clipRuntime.isLooping = !pClip || pClip->GetLoopMode() != AnimationLoopMode::Once;
        }
        else {
            clipRuntime.isLooping = m_loopMode != AnimationStateLoopMode::Once;
        }
    }

    void AnimationClipState::Prepare(const UpdateContext& context) const {
        AnimationClipPlayback::Prepare(context, m_clip);
    }

    void AnimationClipState::SetClip(const SR_UTILS_NS::AssetSlot& source) {
        AnimationClipPlayback::AssignClip(m_clip, source);
        MarkMachineDirty();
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
