//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationLayerNodes.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Codegen/AnimationLayerNodes.generated.hpp>

namespace SR_ANIMATIONS_NS {
    void AnimationLayeredBlendNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakePosePin("Base Pose"));
        for (uint32_t i = 0; i < m_layers.size(); ++i) {
            inputs.emplace_back(MakePosePin(SR_FORMAT("Layer {}", i)));
        }
        for (uint32_t i = 0; i < m_layers.size(); ++i) {
            inputs.emplace_back(MakeFloatPin(SR_FORMAT("Weight {}", i)));
        }
        outputs.emplace_back(MakePosePin("Pose"));
    }

    AnimationNodeRuntime::Ptr AnimationLayeredBlendNode::CreateRuntime() const {
        auto&& pRuntime = new AnimationLayeredBlendRuntime();
        pRuntime->masks.resize(m_layers.size());
        return AnimationNodeRuntime::Ptr(pRuntime);
    }

    float_t AnimationLayeredBlendNode::GetLayerWeight(const AnimationNodeContext& context, const uint32_t layer) const {
        const auto pin = static_cast<uint32_t>(1 + m_layers.size() + layer);
        return SR_CLAMP(context.GetFloat(pin, 1.f), 0.f, 1.f);
    }

    void AnimationLayeredBlendNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        context.UpdateInput(0, weight);
        for (uint32_t i = 0; i < m_layers.size(); ++i) {
            context.UpdateInput(1 + i, weight * GetLayerWeight(context, i));
        }
    }

    bool AnimationLayeredBlendNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        SR_TRACY_ZONE;

        auto&& runtime = context.GetRuntime<AnimationLayeredBlendRuntime>();
        if (runtime.masks.size() != m_layers.size()) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        bool hasPose = context.EvaluateInput(0, pose);
        AnimationPose* pLayer = nullptr;

        for (uint32_t i = 0; i < m_layers.size(); ++i) {
            const float_t layerWeight = GetLayerWeight(context, i);
            if (layerWeight <= 0.f || !context.HasPoseInput(1 + i)) {
                continue;
            }

            if (!pLayer) {
                pLayer = context.update.pPosePool->Acquire(pose.GetBonesCount());
            }
            pLayer->CopyFrom(*context.update.pReferencePose);

            if (!context.EvaluateInput(1 + i, *pLayer)) {
                continue;
            }

            if (auto&& pBoneWeights = runtime.masks[i].Get(m_layers[i], context.update.pBoneHierarchy)) {
                pose.BlendTo(*pLayer, layerWeight, *pBoneWeights, m_blendMode);
            }
            else {
                pose.BlendTo(*pLayer, layerWeight, m_blendMode);
            }

            hasPose = true;
        }

        if (pLayer) {
            context.update.pPosePool->Release(pLayer);
        }

        return hasPose;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationMakeAdditiveNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakePosePin("Base"));
        inputs.emplace_back(MakePosePin("Target"));
        outputs.emplace_back(MakePosePin("Additive"));
    }

    bool AnimationMakeAdditiveNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        SR_TRACY_ZONE;

        if (!context.EvaluateInput(1, pose)) {
            return false;
        }

        auto&& pBase = context.update.pPosePool->Acquire(pose.GetBonesCount());
        pBase->CopyFrom(*context.update.pReferencePose);
        SR_MAYBE_UNUSED const bool hasBase = context.EvaluateInput(0, *pBase);

        pose.MakeAdditive(*pBase);

        context.update.pPosePool->Release(pBase);

        return true;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationApplyAdditiveNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakePosePin("Base"));
        inputs.emplace_back(MakePosePin("Additive"));
        inputs.emplace_back(MakeFloatPin("Alpha"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    float_t AnimationApplyAdditiveNode::GetAlpha(const AnimationNodeContext& context) const {
        return SR_CLAMP(context.GetFloat(2, m_alpha), 0.f, 1.f);
    }

    void AnimationApplyAdditiveNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        context.UpdateInput(0, weight);
        context.UpdateInput(1, weight * GetAlpha(context));
    }

    bool AnimationApplyAdditiveNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        SR_TRACY_ZONE;

        const bool hasBase = context.EvaluateInput(0, pose);

        const float_t alpha = GetAlpha(context);
        if (alpha <= 0.f || !context.HasPoseInput(1)) {
            return hasBase;
        }

        auto&& pAdditive = context.update.pPosePool->Acquire(pose.GetBonesCount());
        pAdditive->CopyFrom(*context.update.pReferencePose);

        const bool hasAdditive = context.EvaluateInput(1, *pAdditive);
        if (hasAdditive) {
            pose.ApplyAdditive(*pAdditive, alpha);
        }

        context.update.pPosePool->Release(pAdditive);

        return hasBase || hasAdditive;
    }
}
