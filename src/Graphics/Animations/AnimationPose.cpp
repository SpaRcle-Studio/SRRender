//
// Created by Monika on 26.04.2023.
//

#include <Graphics/Animations/AnimationPose.h>

namespace SR_ANIMATIONS_NS {
    void AnimationPose::SetBonesCount(uint16_t count) {
        m_translations.resize(count);
        m_rotations.resize(count);
        m_scales.resize(count);
    }

    void AnimationPose::CopyFrom(const AnimationPose& other) {
        SR_TRACY_ZONE;

        const uint16_t count = other.GetBonesCount();
        SetBonesCount(count);

        memcpy(m_translations.data(), other.m_translations.data(), count * sizeof(SR_MATH_NS::FVector3));
        memcpy(m_rotations.data(), other.m_rotations.data(), count * sizeof(SR_MATH_NS::Quaternion));
        memcpy(m_scales.data(), other.m_scales.data(), count * sizeof(SR_MATH_NS::FVector3));

        const uint32_t curvesCount = other.GetCurvesCount();
        SetCurvesCount(curvesCount);
        if (curvesCount > 0) {
            memcpy(m_curveValues.data(), other.m_curveValues.data(), curvesCount * sizeof(float_t));
            memcpy(m_curveWeights.data(), other.m_curveWeights.data(), curvesCount * sizeof(float_t));
        }

        m_rootMotion = other.m_rootMotion;
    }

    void AnimationPose::SetCurvesCount(uint32_t count) {
        m_curveValues.resize(count, 0.f);
        m_curveWeights.resize(count, 0.f);
    }

    void AnimationPose::SetCurve(uint32_t index, float_t value, float_t weight) {
        if (index >= m_curveValues.size()) SR_UNLIKELY_ATTRIBUTE {
            return;
        }
        m_curveValues[index] = value;
        m_curveWeights[index] = weight;
    }

    void AnimationPose::BlendTo(const AnimationPose& other, float_t factor, QuaternionBlendMode quaternionBlendMode) {
        SR_TRACY_ZONE;

        const uint16_t count = SR_MIN(GetBonesCount(), other.GetBonesCount());

        for (uint16_t i = 0; i < count; ++i) {
            m_translations[i] = m_translations[i].Lerp(other.m_translations[i], factor);
            m_scales[i] = m_scales[i].Lerp(other.m_scales[i], factor);
        }

        if (quaternionBlendMode == QuaternionBlendMode::Slerp) {
            for (uint16_t i = 0; i < count; ++i) {
                m_rotations[i] = m_rotations[i].Slerp(other.m_rotations[i], factor);
            }
        }
        else {
            for (uint16_t i = 0; i < count; ++i) {
                m_rotations[i] = m_rotations[i].Nlerp(other.m_rotations[i], factor);
            }
        }

        const uint32_t curvesCount = SR_MIN(GetCurvesCount(), other.GetCurvesCount());
        for (uint32_t i = 0; i < curvesCount; ++i) {
            m_curveValues[i] += (other.m_curveValues[i] - m_curveValues[i]) * factor;
            m_curveWeights[i] += (other.m_curveWeights[i] - m_curveWeights[i]) * factor;
        }

        m_rootMotion = m_rootMotion.Blend(other.m_rootMotion, factor);
    }

    void AnimationPose::BlendTo(const AnimationPose& other, const float_t factor, const SR_UTILS_NS::Vector<float_t>& boneWeights, const QuaternionBlendMode quaternionBlendMode) {
        SR_TRACY_ZONE;

        const uint16_t count = static_cast<uint16_t>(SR_MIN(SR_MIN(GetBonesCount(), other.GetBonesCount()), boneWeights.size()));

        for (uint16_t i = 0; i < count; ++i) {
            const float_t boneFactor = factor * boneWeights[i];
            if (boneFactor <= 0.f) {
                continue;
            }

            m_translations[i] = m_translations[i].Lerp(other.m_translations[i], boneFactor);
            m_scales[i] = m_scales[i].Lerp(other.m_scales[i], boneFactor);

            if (quaternionBlendMode == QuaternionBlendMode::Slerp) {
                m_rotations[i] = m_rotations[i].Slerp(other.m_rotations[i], boneFactor);
            }
            else {
                m_rotations[i] = m_rotations[i].Nlerp(other.m_rotations[i], boneFactor);
            }
        }

        const uint32_t curvesCount = SR_MIN(GetCurvesCount(), other.GetCurvesCount());
        for (uint32_t i = 0; i < curvesCount; ++i) {
            const float_t curveFactor = factor * other.m_curveWeights[i];
            m_curveValues[i] += (other.m_curveValues[i] - m_curveValues[i]) * curveFactor;
            m_curveWeights[i] += (1.f - m_curveWeights[i]) * curveFactor;
        }

        const float_t rootFactor = boneWeights.empty() ? factor : factor * boneWeights[0];
        m_rootMotion = m_rootMotion.Blend(other.m_rootMotion, rootFactor);
    }

    void AnimationPose::MakeAdditive(const AnimationPose& base) {
        SR_TRACY_ZONE;

        const uint16_t count = SR_MIN(GetBonesCount(), base.GetBonesCount());

        for (uint16_t i = 0; i < count; ++i) {
            m_translations[i] = m_translations[i] - base.m_translations[i];
            m_rotations[i] = base.m_rotations[i].Inverse() * m_rotations[i];

            for (uint8_t axis = 0; axis < 3; ++axis) {
                const float_t baseScale = base.m_scales[i][axis];
                m_scales[i][axis] = SR_EQUALS(baseScale, 0.f) ? 1.f : m_scales[i][axis] / baseScale;
            }
        }

        const uint32_t curvesCount = SR_MIN(GetCurvesCount(), base.GetCurvesCount());
        for (uint32_t i = 0; i < curvesCount; ++i) {
            m_curveValues[i] -= base.m_curveValues[i];
        }

        m_rootMotion.Reset();
    }

    void AnimationPose::ApplyAdditive(const AnimationPose& additive, const float_t alpha) {
        SR_TRACY_ZONE;

        const uint16_t count = SR_MIN(GetBonesCount(), additive.GetBonesCount());
        const SR_MATH_NS::Quaternion identity = SR_MATH_NS::Quaternion::Identity();
        const SR_MATH_NS::FVector3 one = SR_MATH_NS::FVector3(1.f, 1.f, 1.f);

        for (uint16_t i = 0; i < count; ++i) {
            m_translations[i] = m_translations[i] + additive.m_translations[i] * alpha;
            m_rotations[i] = m_rotations[i] * identity.Nlerp(additive.m_rotations[i], alpha);
            m_scales[i] = m_scales[i] * one.Lerp(additive.m_scales[i], alpha);
        }

        const uint32_t curvesCount = SR_MIN(GetCurvesCount(), additive.GetCurvesCount());
        for (uint32_t i = 0; i < curvesCount; ++i) {
            const float_t curveAlpha = alpha * additive.m_curveWeights[i];
            m_curveValues[i] += additive.m_curveValues[i] * curveAlpha;
            m_curveWeights[i] += (1.f - m_curveWeights[i]) * curveAlpha;
        }
    }

    AnimationPose* AnimationPosePool::Acquire(uint16_t bonesCount) {
        AnimationPose* pPose = nullptr;

        if (m_free.empty()) {
            pPose = m_poses.emplace_back(new AnimationPose()).Get();
        }
        else {
            pPose = m_free.back();
            m_free.pop_back();
        }

        pPose->SetBonesCount(bonesCount);

        return pPose;
    }

    void AnimationPosePool::Release(AnimationPose* pPose) {
        if (pPose) {
            m_free.emplace_back(pPose);
        }
    }
}
