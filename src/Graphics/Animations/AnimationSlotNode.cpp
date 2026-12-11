//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationSlotNode.h>
#include <Graphics/Animations/AnimationClipPlayback.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Codegen/AnimationSlotNode.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationSlotRuntime::AnimationSlotRuntime()
        : clip(AnimationClip::GetClassStaticName(), AnimationClipData::GetClassStaticName())
    { }

    void AnimationSlotRuntime::Reset() {
        weight = 0.f;
        elapsed = 0.f;
        stopElapsed = 0.f;
        isPlaying = false;
        isStopping = false;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationSlotNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakePosePin("Source"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    AnimationNodeRuntime::Ptr AnimationSlotNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr(new AnimationSlotRuntime());
    }

    bool AnimationSlotNode::Play(AnimationSlotRuntime& runtime, const SR_UTILS_NS::Path& clipPath) const {
        SR_UTILS_NS::AssetSlot clip(runtime.clip.GetAssetType(), runtime.clip.GetDataType());
        if (!clip.SetFile(clipPath) || !clip.GetData<AnimationClipData>()) {
            SR_WARN("AnimationSlotNode::Play() : failed to load clip \"{}\" for slot \"{}\"!", clipPath, m_slotName);
            return false;
        }

        runtime.clip = std::move(clip);
        runtime.playback.Reset();
        runtime.elapsed = runtime.isPlaying ? runtime.weight * m_blendIn : 0.f;
        runtime.stopElapsed = 0.f;
        runtime.isStopping = false;
        runtime.isPlaying = true;

        return true;
    }

    void AnimationSlotNode::Stop(AnimationSlotRuntime& runtime) const {
        if (!runtime.isPlaying) {
            return;
        }

        if (m_blendOut <= 0.f) {
            runtime.isPlaying = false;
            runtime.weight = 0.f;
            return;
        }

        runtime.isStopping = true;
        runtime.stopElapsed = 0.f;
    }

    void AnimationSlotNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        context.UpdateInput(0, weight);

        auto&& runtime = context.GetRuntime<AnimationSlotRuntime>();
        if (!runtime.isPlaying) {
            runtime.weight = 0.f;
            return;
        }

        AnimationPose* const pPose = context.update.pPose;
        const float_t parentWeight = context.update.weight;

        context.update.pPose = nullptr;
        context.update.weight = weight;
        AnimationClipPlayback::Update(context.update, runtime.playback, runtime.clip, 1.f, AnimationStateLoopMode::Once);
        context.update.pPose = pPose;
        context.update.weight = parentWeight;

        auto&& playback = runtime.playback;
        if (!playback.compiled) {
            runtime.weight = 0.f;
            if (!playback.isWaiting) {
                runtime.isPlaying = false;
            }
            return;
        }

        runtime.elapsed += context.update.dt;

        float_t slotWeight = m_blendIn > 0.f ? SR_MIN(runtime.elapsed / m_blendIn, 1.f) : 1.f;

        const float_t remaining = playback.duration - playback.time;
        if (m_blendOut > 0.f) {
            slotWeight = SR_MIN(slotWeight, remaining / m_blendOut);
        }

        if (runtime.isStopping) {
            runtime.stopElapsed += context.update.dt;
            slotWeight = SR_MIN(slotWeight, 1.f - runtime.stopElapsed / m_blendOut);
        }

        if (remaining <= 0.f || (runtime.isStopping && slotWeight <= 0.f)) {
            runtime.isPlaying = false;
            runtime.weight = 0.f;
            return;
        }

        runtime.weight = SR_CLAMP(slotWeight, 0.f, 1.f);
    }

    bool AnimationSlotNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        SR_TRACY_ZONE;

        const bool hasSource = context.EvaluateInput(0, pose);

        auto&& runtime = context.GetRuntime<AnimationSlotRuntime>();
        if (!runtime.isPlaying || runtime.weight <= 0.f) {
            return hasSource;
        }

        auto&& pClipPose = context.update.pPosePool->Acquire(pose.GetBonesCount());

        AnimationPose* const pPose = context.update.pPose;
        context.update.pPose = pClipPose;
        AnimationClipPlayback::Update(context.update, runtime.playback, runtime.clip, 1.f, AnimationStateLoopMode::Once);
        context.update.pPose = pPose;

        const bool hasClip = runtime.playback.compiled;
        if (hasClip) {
            if (auto&& pBoneWeights = runtime.mask.Get(m_boneMask, context.update)) {
                pose.BlendTo(*pClipPose, runtime.weight, *pBoneWeights, QuaternionBlendMode::Nlerp);
            }
            else {
                pose.BlendTo(*pClipPose, runtime.weight, QuaternionBlendMode::Nlerp);
            }
        }

        context.update.pPosePool->Release(pClipPose);

        return hasSource || hasClip;
    }
}
