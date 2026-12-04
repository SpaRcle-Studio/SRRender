//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationProgram.h>
#include <Graphics/Animations/AnimationGraphInstance.h>

#include <Utils/Reflection/ReflectedType.h>

#include <Codegen/AnimationPoseNode.generated.hpp>

namespace SR_ANIMATIONS_NS {
    bool AnimationNodeContext::HasPoseInput(const uint32_t pin) const {
        return pin < node.inputs.size() && node.inputs[pin].node != SR_ID_INVALID;
    }

    void AnimationNodeContext::UpdateInput(const uint32_t pin, const float_t weight) const {
        if (HasPoseInput(pin)) {
            instance.UpdateNode(update, node.inputs[pin].node, weight);
        }
    }

    bool AnimationNodeContext::EvaluateInput(const uint32_t pin, AnimationPose& pose) const {
        return HasPoseInput(pin) && instance.EvaluateNode(update, node.inputs[pin].node, pose);
    }

    float_t AnimationNodeContext::GetFloat(const uint32_t pin, const float_t fallback) const {
        return pin < node.inputs.size() && node.inputs[pin].hasValue ? node.inputs[pin].floatValue : fallback;
    }

    int32_t AnimationNodeContext::GetInt(const uint32_t pin, const int32_t fallback) const {
        return pin < node.inputs.size() && node.inputs[pin].hasValue ? node.inputs[pin].intValue : fallback;
    }

    bool AnimationNodeContext::GetBool(const uint32_t pin, const bool fallback) const {
        return pin < node.inputs.size() && node.inputs[pin].hasValue ? node.inputs[pin].boolValue : fallback;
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
}
