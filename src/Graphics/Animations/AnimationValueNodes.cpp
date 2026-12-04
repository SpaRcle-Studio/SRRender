//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationValueNodes.h>
#include <Graphics/Animations/AnimationProgram.h>

#include <Utils/Reflection/ReflectedType.h>

#include <Codegen/AnimationValueNodes.generated.hpp>

namespace SR_ANIMATIONS_NS {
    float_t AnimationValueContext::GetInput(const uint32_t pin, const float_t fallback) const {
        if (pin >= op.inputs.size() || op.inputs[pin] == SR_ID_INVALID) {
            return fallback;
        }
        return pValues[op.inputs[pin]];
    }

    /// ----------------------------------------------------------------------------------------------------------------

    bool AnimationValueNode::SupportsDomain(const SR_FLUX_NS::FluxGraphDomain domain) const {
        return domain == SR_FLUX_NS::FluxGraphDomain::Animation;
    }

    AnimationNodeRuntime::Ptr AnimationValueNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr();
    }

    /// ----------------------------------------------------------------------------------------------------------------

    SR_UTILS_NS::StringAtom AnimationGetParameterNode::GetTitle() const {
        if (m_parameter.empty()) {
            return "Get Parameter";
        }
        return SR_FORMAT("Get {}", m_parameter);
    }

    void AnimationGetParameterNode::SetParameter(const SR_UTILS_NS::StringAtom name, const AnimationParameterType type) {
        m_parameter = name;
        m_type = type;
        MarkGraphDirty();
    }

    void AnimationGetParameterNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        SR_FLUX_NS::FluxNativePin pin;
        pin.name = "Value";

        switch (m_type) {
            case AnimationParameterType::Bool:
            case AnimationParameterType::Trigger:
                pin.pTypeInfo = SR_UTILS_NS::Reflection::TypeOf<bool>();
                break;
            case AnimationParameterType::Int:
                pin.pTypeInfo = SR_UTILS_NS::Reflection::TypeOf<int32_t>();
                break;
            default:
                pin.pTypeInfo = SR_UTILS_NS::Reflection::TypeOf<float_t>();
                break;
        }

        outputs.emplace_back(pin);
    }

    AnimationNodeRuntime::Ptr AnimationGetParameterNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr(new AnimationGetParameterRuntime());
    }

    float_t AnimationGetParameterNode::Compute(const AnimationValueContext& context) const {
        auto&& pParameters = context.update.pParameters;
        if (!pParameters) {
            return 0.f;
        }

        auto&& runtime = context.GetRuntime<AnimationGetParameterRuntime>();
        if (runtime.generation != pParameters->GetGeneration()) {
            runtime.generation = pParameters->GetGeneration();
            runtime.id = pParameters->FindReadable(m_parameter, m_type);
        }

        return runtime.id == AnimationParameterValues::InvalidId ? 0.f : pParameters->GetNumber(runtime.id);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationInterpToNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(SR_FLUX_NS::FluxNativePin { "Target", SR_UTILS_NS::Reflection::TypeOf<float_t>(), false });
        inputs.emplace_back(SR_FLUX_NS::FluxNativePin { "Speed", SR_UTILS_NS::Reflection::TypeOf<float_t>(), false });
        outputs.emplace_back(SR_FLUX_NS::FluxNativePin { "Value", SR_UTILS_NS::Reflection::TypeOf<float_t>(), false });
    }

    AnimationNodeRuntime::Ptr AnimationInterpToNode::CreateRuntime() const {
        return AnimationNodeRuntime::Ptr(new AnimationInterpToRuntime());
    }

    float_t AnimationInterpToNode::Compute(const AnimationValueContext& context) const {
        auto&& runtime = context.GetRuntime<AnimationInterpToRuntime>();

        const float_t target = context.GetInput(0, 0.f);
        const float_t speed = context.GetInput(1, m_speed);

        if (!runtime.isInitialized || speed <= 0.f) {
            runtime.isInitialized = true;
            runtime.current = target;
            return runtime.current;
        }

        const float_t factor = SR_CLAMP(context.update.dt * speed, 0.f, 1.f);
        runtime.current += (target - runtime.current) * factor;

        return runtime.current;
    }
}
