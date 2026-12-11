//
// Created by Monika on 11.12.2026.
//

#include <Graphics/Animations/AnimationRootMotion.h>
#include <Graphics/Animations/AnimationChannel.h>
#include <Graphics/Animations/AnimationPose.h>

namespace SR_ANIMATIONS_NS {
    void AnimationRootMotion::Reset() noexcept {
        translation = SR_MATH_NS::FVector3::Zero();
        rotation = SR_MATH_NS::Quaternion::Identity();
    }

    bool AnimationRootMotion::IsIdentity() const noexcept {
        return translation.IsEquals(SR_MATH_NS::FVector3::Zero(), SR_FLT_EPSILON) && rotation.IsIdentity();
    }

    AnimationRootMotion AnimationRootMotion::Then(const AnimationRootMotion& next) const {
        AnimationRootMotion result;
        result.translation = translation + rotation * next.translation;
        result.rotation = (rotation * next.rotation).Normalized();
        return result;
    }

    AnimationRootMotion AnimationRootMotion::Blend(const AnimationRootMotion& other, float_t factor) const {
        AnimationRootMotion result;
        result.translation = translation.Lerp(other.translation, factor);
        result.rotation = rotation.Nlerp(other.rotation, factor);
        return result;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void AnimationRootMotionBinding::Clear() {
        m_parents.clear();
        m_bone = SR_UINT16_MAX;
        m_translationChannel = SR_ID_INVALID;
        m_rotationChannel = SR_ID_INVALID;
        m_translationHint = 0;
        m_rotationHint = 0;
    }

    void AnimationRootMotionBinding::Build(AnimationRootMotionMode mode, bool isRotation, uint16_t bone, uint32_t translationChannel, uint32_t rotationChannel,
        const SR_MATH_NS::FVector3& referenceTranslation, const SR_MATH_NS::Quaternion& referenceRotation,
        const SR_UTILS_NS::Vector<AnimationRootMotionParent>& parents, const SR_UTILS_NS::Vector<AnimationChannel>& channels
    ) {
        Clear();

        if ((mode == AnimationRootMotionMode::None && !isRotation) || bone == SR_UINT16_MAX) {
            return;
        }

        m_mode = mode;
        m_isRotation = isRotation;
        m_bone = bone;
        m_translationChannel = translationChannel < channels.size() ? translationChannel : SR_ID_INVALID;
        m_rotationChannel = rotationChannel < channels.size() ? rotationChannel : SR_ID_INVALID;
        m_referenceTranslation = referenceTranslation;
        m_referenceRotation = referenceRotation;
        m_parents = parents;

        m_parentsRotation = SR_MATH_NS::Quaternion::Identity();
        for (auto&& parent : m_parents) {
            m_parentsRotation = parent.rotation * m_parentsRotation;
        }

        m_startPosition = ToObject(SampleTranslation(channels, 0.f));
        m_inverseStartRotation = (m_parentsRotation * SampleRotation(channels, 0.f)).Inverse();
    }

    SR_MATH_NS::FVector3 AnimationRootMotionBinding::SampleTranslation(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time) {
        if (m_translationChannel == SR_ID_INVALID) {
            return m_referenceTranslation;
        }
        return channels[m_translationChannel].SampleVector(time, m_translationHint);
    }

    SR_MATH_NS::Quaternion AnimationRootMotionBinding::SampleRotation(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time) {
        if (m_rotationChannel == SR_ID_INVALID) {
            return m_referenceRotation;
        }
        return channels[m_rotationChannel].SampleRotation(time, m_rotationHint);
    }

    SR_MATH_NS::FVector3 AnimationRootMotionBinding::ToObject(const SR_MATH_NS::FVector3& local) const {
        SR_MATH_NS::FVector3 position = local;
        for (auto&& parent : m_parents) {
            position = parent.translation + parent.rotation * (position * parent.scale);
        }
        return position;
    }

    SR_MATH_NS::FVector3 AnimationRootMotionBinding::ToLocal(const SR_MATH_NS::FVector3& object) const {
        SR_MATH_NS::FVector3 position = object;
        for (uint32_t i = static_cast<uint32_t>(m_parents.size()); i-- > 0; ) {
            auto&& parent = m_parents[i];
            position = parent.rotation.Inverse() * (position - parent.translation);
            for (uint8_t axis = 0; axis < 3; ++axis) {
                position[axis] = SR_EQUALS(parent.scale[axis], 0.f) ? 0.f : position[axis] / parent.scale[axis];
            }
        }
        return position;
    }

    SR_MATH_NS::Quaternion AnimationRootMotionBinding::ExtractYaw(const SR_MATH_NS::Quaternion& rotation) {
        const float_t length = std::sqrt(rotation.y * rotation.y + rotation.w * rotation.w);
        if (length <= SR_FLT_EPSILON) {
            return SR_MATH_NS::Quaternion::Identity();
        }
        return SR_MATH_NS::Quaternion(0.f, rotation.y / length, 0.f, rotation.w / length);
    }

    AnimationRootMotionBinding::Frame AnimationRootMotionBinding::MakeFrame(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::Quaternion& rotation) const {
        Frame frame;

        if (m_isRotation) {
            frame.rotation = ExtractYaw(rotation * m_inverseStartRotation);
        }

        frame.position = position - frame.rotation * m_startPosition;

        switch (m_mode) {
            case AnimationRootMotionMode::Horizontal:
                frame.position.y = 0.f;
                break;
            case AnimationRootMotionMode::Full:
                break;
            default:
                frame.position = SR_MATH_NS::FVector3::Zero();
                break;
        }

        return frame;
    }

    AnimationRootMotionBinding::Frame AnimationRootMotionBinding::SampleFrame(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time) {
        const SR_MATH_NS::FVector3 position = ToObject(SampleTranslation(channels, time));
        const SR_MATH_NS::Quaternion rotation = m_parentsRotation * SampleRotation(channels, time);
        return MakeFrame(position, rotation);
    }

    AnimationRootMotion AnimationRootMotionBinding::Delta(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t from, float_t to) {
        const Frame fromFrame = SampleFrame(channels, from);
        const Frame toFrame = SampleFrame(channels, to);

        const SR_MATH_NS::Quaternion inverseFrom = fromFrame.rotation.Inverse();

        AnimationRootMotion delta;
        delta.translation = inverseFrom * (toFrame.position - fromFrame.position);
        delta.rotation = (inverseFrom * toFrame.rotation).Normalized();
        return delta;
    }

    AnimationRootMotion AnimationRootMotionBinding::Extract(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t from, float_t delta, float_t duration, bool isLooping) {
        constexpr uint32_t maxCycles = 16;

        AnimationRootMotion result;

        if (!IsValid() || duration <= 0.f || SR_EQUALS(delta, 0.f)) {
            return result;
        }

        float_t cursor = SR_CLAMP(from, 0.f, duration);
        float_t remaining = SR_ABS(delta);
        const bool isForward = delta > 0.f;

        for (uint32_t i = 0; i < maxCycles && remaining > 0.f; ++i) {
            if (isForward) {
                const float_t end = SR_MIN(cursor + remaining, duration);
                result = result.Then(Delta(channels, cursor, end));
                remaining -= end - cursor;
                cursor = end;

                if (cursor < duration) {
                    break;
                }
                if (!isLooping) {
                    break;
                }
                cursor = 0.f;
            }
            else {
                const float_t end = SR_MAX(cursor - remaining, 0.f);
                result = result.Then(Delta(channels, cursor, end));
                remaining -= cursor - end;
                cursor = end;

                if (cursor > 0.f) {
                    break;
                }
                if (!isLooping) {
                    break;
                }
                cursor = duration;
            }
        }

        return result;
    }

    void AnimationRootMotionBinding::Remove(AnimationPose& pose) const {
        if (!IsValid() || m_bone >= pose.GetBonesCount()) {
            return;
        }

        auto&& translation = pose.GetTranslations()[m_bone];
        auto&& rotation = pose.GetRotations()[m_bone];

        const SR_MATH_NS::FVector3 objectPosition = ToObject(translation);
        const SR_MATH_NS::Quaternion objectRotation = m_parentsRotation * rotation;
        const Frame frame = MakeFrame(objectPosition, objectRotation);
        const SR_MATH_NS::Quaternion inverseFrame = frame.rotation.Inverse();

        translation = ToLocal(inverseFrame * (objectPosition - frame.position));
        rotation = (m_parentsRotation.Inverse() * inverseFrame * objectRotation).Normalized();
    }
}
