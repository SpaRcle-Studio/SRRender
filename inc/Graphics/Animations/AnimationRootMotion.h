//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_ROOT_MOTION_H
#define SR_ENGINE_GRAPHICS_ANIMATION_ROOT_MOTION_H

#include <Graphics/Animations/AnimationCommon.h>

#include <Utils/Math/Quaternion.h>

namespace SR_ANIMATIONS_NS {
    class AnimationChannel;
    class AnimationPose;

    /// Какие оси перемещения кости переносятся на объект: Horizontal - X и Z объекта скелета, Full - все
    SR_ENUM_NS_CLASS_T(AnimationRootMotionMode, uint8_t,
        None,
        Horizontal,
        Full
    );

    /// Перемещение объекта скелета за кадр в его собственном пространстве
    struct SR_GRAPHICS_DLL_API AnimationRootMotion {
        void Reset() noexcept;
        SR_NODISCARD bool IsIdentity() const noexcept;
        /// Перемещение this, затем next в пространстве объекта после this
        SR_NODISCARD AnimationRootMotion Then(const AnimationRootMotion& next) const;
        SR_NODISCARD AnimationRootMotion Blend(const AnimationRootMotion& other, float_t factor) const;

        SR_MATH_NS::FVector3 translation = SR_MATH_NS::FVector3::Zero();
        SR_MATH_NS::Quaternion rotation = SR_MATH_NS::Quaternion::Identity();
    };

    /// Локальный трансформ предка кости в reference pose
    struct AnimationRootMotionParent {
        SR_MATH_NS::FVector3 translation;
        SR_MATH_NS::Quaternion rotation = SR_MATH_NS::Quaternion::Identity();
        SR_MATH_NS::FVector3 scale = SR_MATH_NS::FVector3::One();
    };

    /// Перенос движения кости клипа на объект скелета: траектория - смещение кости (по осям режима) и её поворот
    /// вокруг оси Y объекта от начала клипа; из позы кости траектория вычитается
    class SR_GRAPHICS_DLL_API AnimationRootMotionBinding final {
    public:
        void Clear();
        /// translationChannel, rotationChannel - индексы каналов кости в клипе (SR_ID_INVALID - канала нет, берётся reference).
        /// parents - предки кости от родителя вверх, без корня скелета: его трансформ - трансформ объекта
        void Build(AnimationRootMotionMode mode, bool isRotation, uint16_t bone, uint32_t translationChannel, uint32_t rotationChannel,
            const SR_MATH_NS::FVector3& referenceTranslation, const SR_MATH_NS::Quaternion& referenceRotation,
            const SR_UTILS_NS::Vector<AnimationRootMotionParent>& parents, const SR_UTILS_NS::Vector<AnimationChannel>& channels);

        SR_NODISCARD bool IsValid() const noexcept { return m_bone != SR_UINT16_MAX; }
        SR_NODISCARD uint16_t GetBone() const noexcept { return m_bone; }

        /// Перемещение при продвижении клипа от from на delta секунд (без заворачивания, знак - направление)
        SR_NODISCARD AnimationRootMotion Extract(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t from, float_t delta, float_t duration, bool isLooping);
        /// Убирает траекторию из кости сэмплированной позы
        void Remove(AnimationPose& pose) const;

    private:
        /// Траектория во время time: смещение объекта и его поворот относительно начала клипа
        struct Frame {
            SR_MATH_NS::FVector3 position;
            SR_MATH_NS::Quaternion rotation = SR_MATH_NS::Quaternion::Identity();
        };

        SR_NODISCARD Frame SampleFrame(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time);
        SR_NODISCARD Frame MakeFrame(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::Quaternion& rotation) const;
        SR_NODISCARD AnimationRootMotion Delta(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t from, float_t to);
        SR_NODISCARD SR_MATH_NS::FVector3 SampleTranslation(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time);
        SR_NODISCARD SR_MATH_NS::Quaternion SampleRotation(const SR_UTILS_NS::Vector<AnimationChannel>& channels, float_t time);
        SR_NODISCARD SR_MATH_NS::FVector3 ToObject(const SR_MATH_NS::FVector3& local) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ToLocal(const SR_MATH_NS::FVector3& object) const;
        SR_NODISCARD static SR_MATH_NS::Quaternion ExtractYaw(const SR_MATH_NS::Quaternion& rotation);

    private:
        SR_UTILS_NS::Vector<AnimationRootMotionParent> m_parents;
        SR_MATH_NS::Quaternion m_parentsRotation = SR_MATH_NS::Quaternion::Identity();
        SR_MATH_NS::FVector3 m_referenceTranslation;
        SR_MATH_NS::Quaternion m_referenceRotation = SR_MATH_NS::Quaternion::Identity();
        /// кость в пространстве объекта в начале клипа
        SR_MATH_NS::FVector3 m_startPosition;
        SR_MATH_NS::Quaternion m_inverseStartRotation = SR_MATH_NS::Quaternion::Identity();
        AnimationRootMotionMode m_mode = AnimationRootMotionMode::None;
        bool m_isRotation = false;
        uint16_t m_bone = SR_UINT16_MAX;
        uint32_t m_translationChannel = SR_ID_INVALID;
        uint32_t m_rotationChannel = SR_ID_INVALID;
        uint32_t m_translationHint = 0;
        uint32_t m_rotationHint = 0;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_ROOT_MOTION_H
