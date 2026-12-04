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
