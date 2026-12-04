//
// Created by Monika on 04.12.2026.
//

#include <Graphics/Animations/AnimationBlendSpaceNodes.h>
#include <Graphics/Animations/AnimationClipPlayback.h>
#include <Graphics/Animations/AnimationClip.h>
#include <Graphics/Animations/AnimationPose.h>

#include <Utils/Reflection/ReflectedType.h>

#include <Codegen/AnimationBlendSpaceNodes.generated.hpp>

namespace SR_ANIMATIONS_NS {
    AnimationBlendSample::AnimationBlendSample()
        : clip(AnimationClip::GetClassStaticName(), AnimationClipData::GetClassStaticName())
    { }

    /// ----------------------------------------------------------------------------------------------------------------

    AnimationNodeRuntime::Ptr AnimationBlendSpaceNode::CreateRuntime() const {
        auto&& pRuntime = new AnimationBlendSpaceRuntime();

        const auto count = static_cast<uint32_t>(m_samples.size());
        pRuntime->samples.resize(count);
        pRuntime->weights.resize(count);
        pRuntime->order.resize(count);

        for (uint32_t i = 0; i < count; ++i) {
            pRuntime->samples[i] = new AnimationClipStateRuntime();
            pRuntime->samples[i]->Reset();
            pRuntime->order[i] = i;
        }

        return AnimationNodeRuntime::Ptr(pRuntime);
    }

    void AnimationBlendSpaceRuntime::Reset() {
        for (auto&& pSample : samples) {
            pSample->Reset();
        }
        phase = 0.f;
    }

    void AnimationBlendSpaceNode::Prepare(const UpdateContext& context) const {
        for (auto&& sample : m_samples) {
            AnimationClipPlayback::Prepare(context, sample.clip);
        }
    }

    void AnimationBlendSpaceNode::Update(const AnimationNodeContext& context, const float_t weight) const {
        auto&& runtime = context.GetRuntime<AnimationBlendSpaceRuntime>();
        if (runtime.samples.size() != m_samples.size()) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        ComputeWeights(context, runtime);

        float_t weightedDuration = 0.f;
        float_t totalWeight = 0.f;

        for (uint32_t i = 0; i < m_samples.size(); ++i) {
            const float_t sampleWeight = runtime.weights[i];
            if (sampleWeight <= 0.f) {
                continue;
            }

            auto&& sampleRuntime = *runtime.samples[i];
            if (!AnimationClipPlayback::Bind(context.update, sampleRuntime, m_samples[i].clip) || sampleRuntime.duration <= 0.f) {
                continue;
            }

            const float_t clipSpeed = m_samples[i].clip.GetData<AnimationClipData>()->GetSpeed();
            weightedDuration += sampleWeight * sampleRuntime.duration / (clipSpeed > 0.f ? clipSpeed : 1.f);
            totalWeight += sampleWeight;
        }

        if (totalWeight > 0.f && weightedDuration > 0.f) {
            const float_t cycle = weightedDuration / totalWeight;
            runtime.phase = std::fmod(runtime.phase + context.update.dt * m_speed / cycle, 1.f);
            if (runtime.phase < 0.f) {
                runtime.phase += 1.f;
            }
        }

        context.ProposeSyncLeader(m_syncGroup, weight, runtime.phase);
    }

    bool AnimationBlendSpaceNode::Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const {
        SR_TRACY_ZONE;

        auto&& runtime = context.GetRuntime<AnimationBlendSpaceRuntime>();
        if (runtime.samples.size() != m_samples.size()) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        SR_MAYBE_UNUSED const bool isFollower = context.GetSyncLeaderPhase(m_syncGroup, runtime.phase);

        float_t accumulated = 0.f;
        bool hasPose = false;
        AnimationPose* pTemporary = nullptr;

        for (uint32_t i = 0; i < m_samples.size(); ++i) {
            const float_t sampleWeight = runtime.weights[i];
            if (sampleWeight <= 0.f) {
                continue;
            }

            auto&& sampleRuntime = *runtime.samples[i];
            auto&& pChannels = AnimationClipPlayback::Bind(context.update, sampleRuntime, m_samples[i].clip);
            if (!pChannels) {
                continue;
            }

            const float_t time = std::fmod(runtime.phase + m_samples[i].phaseOffset, 1.f) * sampleRuntime.duration;

            if (!hasPose) {
                AnimationClipPlayback::Sample(context.update, sampleRuntime, *pChannels, time, pose);
                hasPose = true;
                accumulated = sampleWeight;
                continue;
            }

            if (!pTemporary) {
                pTemporary = context.update.pPosePool->Acquire(pose.GetBonesCount());
            }

            AnimationClipPlayback::Sample(context.update, sampleRuntime, *pChannels, time, *pTemporary);
            accumulated += sampleWeight;
            pose.BlendTo(*pTemporary, sampleWeight / accumulated, QuaternionBlendMode::Nlerp);
        }

        if (pTemporary) {
            context.update.pPosePool->Release(pTemporary);
        }

        return hasPose;
    }

    void AnimationBlendSpaceNode::SortByX(const SR_UTILS_NS::Vector<AnimationBlendSample>& samples, SR_UTILS_NS::Vector<uint32_t>& order) {
        for (uint32_t i = 1; i < order.size(); ++i) {
            const uint32_t index = order[i];
            const float_t x = samples[index].position.x;

            uint32_t j = i;
            while (j > 0 && samples[order[j - 1]].position.x > x) {
                order[j] = order[j - 1];
                --j;
            }

            order[j] = index;
        }
    }

    void AnimationBlendSpaceNode::ComputeWeights1D(const SR_UTILS_NS::Vector<AnimationBlendSample>& samples, const SR_UTILS_NS::Vector<uint32_t>& order, const float_t x, SR_UTILS_NS::Vector<float_t>& weights) {
        weights.resize(samples.size());
        for (auto&& weight : weights) {
            weight = 0.f;
        }

        if (order.empty()) {
            return;
        }

        const uint32_t first = order.front();
        const uint32_t last = order.back();

        if (x <= samples[first].position.x) {
            weights[first] = 1.f;
            return;
        }

        if (x >= samples[last].position.x) {
            weights[last] = 1.f;
            return;
        }

        for (uint32_t i = 0; i + 1 < order.size(); ++i) {
            const uint32_t a = order[i];
            const uint32_t b = order[i + 1];
            const float_t xa = samples[a].position.x;
            const float_t xb = samples[b].position.x;

            if (x < xa || x > xb) {
                continue;
            }

            const float_t span = xb - xa;
            const float_t t = span > SR_FLT_EPSILON ? (x - xa) / span : 0.f;
            weights[a] = 1.f - t;
            weights[b] = t;
            return;
        }
    }

    void AnimationBlendSpaceNode::ComputeWeights2D(const SR_UTILS_NS::Vector<AnimationBlendSample>& samples, const SR_MATH_NS::FVector2& point, SR_UTILS_NS::Vector<float_t>& weights) {
        const auto count = static_cast<uint32_t>(samples.size());
        weights.resize(count);

        float_t total = 0.f;

        for (uint32_t i = 0; i < count; ++i) {
            const SR_MATH_NS::FVector2 toPoint = point - samples[i].position;
            float_t weight = 1.f;

            for (uint32_t j = 0; j < count; ++j) {
                if (i == j) {
                    continue;
                }

                const SR_MATH_NS::FVector2 edge = samples[j].position - samples[i].position;
                const float_t lengthSquared = edge.x * edge.x + edge.y * edge.y;
                if (lengthSquared <= SR_FLT_EPSILON) {
                    continue;
                }

                const float_t projection = (toPoint.x * edge.x + toPoint.y * edge.y) / lengthSquared;
                weight = SR_MIN(weight, 1.f - projection);
            }

            weights[i] = SR_MAX(weight, 0.f);
            total += weights[i];
        }

        if (total > SR_FLT_EPSILON) {
            for (auto&& weight : weights) {
                weight /= total;
            }
            return;
        }

        uint32_t nearest = 0;
        float_t nearestDistance = SR_FLOAT_MAX;
        for (uint32_t i = 0; i < count; ++i) {
            const SR_MATH_NS::FVector2 delta = point - samples[i].position;
            const float_t distance = delta.x * delta.x + delta.y * delta.y;
            if (distance < nearestDistance) {
                nearestDistance = distance;
                nearest = i;
            }
        }

        for (uint32_t i = 0; i < count; ++i) {
            weights[i] = i == nearest ? 1.f : 0.f;
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationBlendSpace1DNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakeFloatPin("X"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    void AnimationBlendSpace1DNode::ComputeWeights(const AnimationNodeContext& context, AnimationBlendSpaceRuntime& runtime) const {
        SortByX(m_samples, runtime.order);
        ComputeWeights1D(m_samples, runtime.order, context.GetFloat(0, 0.f), runtime.weights);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationBlendSpace2DNode::GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const {
        inputs.emplace_back(MakeFloatPin("X"));
        inputs.emplace_back(MakeFloatPin("Y"));
        outputs.emplace_back(MakePosePin("Pose"));
    }

    void AnimationBlendSpace2DNode::ComputeWeights(const AnimationNodeContext& context, AnimationBlendSpaceRuntime& runtime) const {
        ComputeWeights2D(m_samples, SR_MATH_NS::FVector2(context.GetFloat(0, 0.f), context.GetFloat(1, 0.f)), runtime.weights);
    }
}
