//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationGraphInstance.h>
#include <Graphics/Animations/AnimationProgramRuntime.h>

#include <Utils/Reflection/ReflectedType.h>

#include <Codegen/AnimationPoseNode.generated.hpp>

namespace SR_ANIMATIONS_NS {
    bool AnimationNodeContext::HasPoseInput(const uint32_t pin) const {
        return pin < node.inputs.size() && node.inputs[pin].node != SR_ID_INVALID;
    }

    void AnimationNodeContext::UpdateInput(const uint32_t pin, const float_t weight) const {
        if (HasPoseInput(pin)) {
            program.RequestNode(update.frame, node.inputs[pin].node, weight);
        }
    }

    bool AnimationNodeContext::EvaluateInput(const uint32_t pin, AnimationPose& pose) const {
        return HasPoseInput(pin) && program.EvaluateNode(update, pInstance, node.inputs[pin].node, pose);
    }

    void AnimationNodeContext::ProposeSyncLeader(const SR_UTILS_NS::StringAtom group, const float_t weight, const float_t phase) const {
        AnimationSyncRange range;
        range.from.phase = phase;
        range.to.phase = phase;
        ProposeSyncLeader(group, weight, range);
    }

    void AnimationNodeContext::ProposeSyncLeader(const SR_UTILS_NS::StringAtom group, const float_t weight, const AnimationSyncRange& range) const {
        if (!group.empty() && pInstance) {
            pInstance->ProposeSyncLeader(update, group, &node, weight, range);
        }
    }

    bool AnimationNodeContext::GetSyncLeaderPhase(const SR_UTILS_NS::StringAtom group, float_t& phase) const {
        AnimationSyncRange range;
        if (!GetSyncLeader(group, range)) {
            return false;
        }
        phase = range.to.phase;
        return true;
    }

    bool AnimationNodeContext::GetSyncLeader(const SR_UTILS_NS::StringAtom group, AnimationSyncRange& range) const {
        return !group.empty() && pInstance && pInstance->GetSyncLeader(update, group, &node, range);
    }

    bool AnimationNodeContext::IsSyncLeader(const SR_UTILS_NS::StringAtom group) const {
        return !group.empty() && pInstance && pInstance->IsSyncLeader(update, group, &node);
    }

    float_t AnimationNodeContext::GetFloat(const uint32_t pin, const float_t fallback) const {
        if (pin >= node.inputs.size() || node.inputs[pin].value == SR_ID_INVALID) {
            return fallback;
        }
        return program.GetValue(node.inputs[pin].value);
    }

    int32_t AnimationNodeContext::GetInt(const uint32_t pin, const int32_t fallback) const {
        if (pin >= node.inputs.size() || node.inputs[pin].value == SR_ID_INVALID) {
            return fallback;
        }
        return static_cast<int32_t>(std::round(program.GetValue(node.inputs[pin].value)));
    }

    bool AnimationNodeContext::GetBool(const uint32_t pin, const bool fallback) const {
        if (pin >= node.inputs.size() || node.inputs[pin].value == SR_ID_INVALID) {
            return fallback;
        }
        return !SR_EQUALS(program.GetValue(node.inputs[pin].value), 0.f);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    bool AnimationPoseNode::SupportsDomain(const SR_FLUX_NS::FluxGraphDomain domain) const {
        return domain == SR_FLUX_NS::FluxGraphDomain::Animation;
    }

    AnimationNodeRuntime::Ptr AnimationPoseNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr();
    }

    void AnimationPoseNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        for (uint32_t pin = 0; pin < context.node.inputs.size(); ++pin) {
            context.UpdateInput(pin, weight);
        }
    }

    SR_FLUX_NS::FluxNativePin AnimationPoseNode::MakePosePin(const SR_UTILS_NS::StringAtom name) {
        SR_FLUX_NS::FluxNativePin pin;
        pin.name = name;
        pin.pTypeInfo = GetPoseType();
        return pin;
    }

    SR_FLUX_NS::FluxNativePin AnimationPoseNode::MakeFloatPin(const SR_UTILS_NS::StringAtom name) {
        SR_FLUX_NS::FluxNativePin pin;
        pin.name = name;
        pin.pTypeInfo = SR_UTILS_NS::Reflection::TypeOf<float_t>();
        return pin;
    }

    SR_FLUX_NS::FluxNativePin AnimationPoseNode::MakeBoolPin(const SR_UTILS_NS::StringAtom name) {
        SR_FLUX_NS::FluxNativePin pin;
        pin.name = name;
        pin.pTypeInfo = SR_UTILS_NS::Reflection::TypeOf<bool>();
        return pin;
    }

    SR_FLUX_NS::FluxNativePin AnimationPoseNode::MakeIntPin(const SR_UTILS_NS::StringAtom name) {
        SR_FLUX_NS::FluxNativePin pin;
        pin.name = name;
        pin.pTypeInfo = SR_UTILS_NS::Reflection::TypeOf<int32_t>();
        return pin;
    }

    bool AnimationPoseNode::EvaluateWeighted(const AnimationNodeContext& context, AnimationPose& pose, const uint32_t firstPin, const float_t* pWeights, const uint32_t count) {
        SR_TRACY_ZONE;

        float_t accumulated = 0.f;
        bool hasPose = false;
        AnimationPose* pTemporary = nullptr;

        for (uint32_t i = 0; i < count; ++i) {
            const float_t weight = pWeights[i];
            const uint32_t pin = firstPin + i;
            if (weight <= 0.f || !context.HasPoseInput(pin)) {
                continue;
            }

            if (!hasPose) {
                hasPose = context.EvaluateInput(pin, pose);
                accumulated = hasPose ? weight : 0.f;
                continue;
            }

            if (!pTemporary) {
                pTemporary = context.update.pPosePool->Acquire(pose.GetBonesCount());
            }
            pTemporary->CopyFrom(*context.update.pReferencePose);

            if (!context.EvaluateInput(pin, *pTemporary)) {
                continue;
            }

            accumulated += weight;
            pose.BlendTo(*pTemporary, weight / accumulated, QuaternionBlendMode::Nlerp);
        }

        if (pTemporary) {
            context.update.pPosePool->Release(pTemporary);
        }

        return hasPose;
    }
}
