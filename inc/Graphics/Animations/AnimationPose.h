//
// Created by Monika on 25.04.2023.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_POSE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_POSE_H

#include <Graphics/Animations/AnimationCommon.h>
#include <Graphics/Animations/AnimationRootMotion.h>

#include <Utils/Math/Quaternion.h>
#include <Utils/Types/RawPointerHolder.h>

namespace SR_ANIMATIONS_NS {
    /// Маска компонентов кости, которые анимация записывает в трансформ
    struct AnimationPoseComponent {
        static constexpr uint8_t None = 0;
        static constexpr uint8_t Translation = 1 << 0;
        static constexpr uint8_t Rotation = 1 << 1;
        static constexpr uint8_t Scale = 1 << 2;
    };

    /// Локальные трансформы костей скелета, индекс — индекс кости в Skeleton::GetAnimationBones().
    /// Кроме костей поза несёт значения анимируемых свойств (индекс - AnimationPropertyBindings экземпляра) с весом
    /// их присутствия и перемещение root motion за кадр: всё это смешивается вместе с костями
    class SR_GRAPHICS_DLL_API AnimationPose final : public SR_UTILS_NS::NonCopyable {
    public:
        AnimationPose() = default;
        ~AnimationPose() override = default;

    public:
        void SetBonesCount(uint16_t count);
        void CopyFrom(const AnimationPose& other);
        /// this = this * (1 - factor) + other * factor
        void BlendTo(const AnimationPose& other, float_t factor, QuaternionBlendMode quaternionBlendMode);
        /// Как BlendTo, но фактор кости умножается на её вес; кости за пределами весов не меняются.
        /// Свойство смешивается с фактором, умноженным на вес его присутствия в other; root motion - с весом корневой кости
        void BlendTo(const AnimationPose& other, float_t factor, const SR_UTILS_NS::Vector<float_t>& boneWeights, QuaternionBlendMode quaternionBlendMode);
        /// this = разница this относительно base: translation - разность, rotation - inverse(base) * this, scale - отношение.
        /// Root motion сбрасывается
        void MakeAdditive(const AnimationPose& base);
        /// this = this + additive * alpha в тех же величинах, что даёт MakeAdditive
        void ApplyAdditive(const AnimationPose& additive, float_t alpha);

        /// Новые значения - 0 с нулевым весом
        void SetCurvesCount(uint32_t count);
        void SetCurve(uint32_t index, float_t value, float_t weight);
        SR_NODISCARD uint32_t GetCurvesCount() const noexcept { return static_cast<uint32_t>(m_curveValues.size()); }
        SR_NODISCARD const SR_UTILS_NS::Vector<float_t>& GetCurveValues() const noexcept { return m_curveValues; }
        SR_NODISCARD const SR_UTILS_NS::Vector<float_t>& GetCurveWeights() const noexcept { return m_curveWeights; }

        SR_NODISCARD const AnimationRootMotion& GetRootMotion() const noexcept { return m_rootMotion; }
        void SetRootMotion(const AnimationRootMotion& rootMotion) noexcept { m_rootMotion = rootMotion; }

        SR_NODISCARD uint16_t GetBonesCount() const noexcept { return static_cast<uint16_t>(m_translations.size()); }

        SR_NODISCARD SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& GetTranslations() noexcept { return m_translations; }
        SR_NODISCARD SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion>& GetRotations() noexcept { return m_rotations; }
        SR_NODISCARD SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& GetScales() noexcept { return m_scales; }

        SR_NODISCARD const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& GetTranslations() const noexcept { return m_translations; }
        SR_NODISCARD const SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion>& GetRotations() const noexcept { return m_rotations; }
        SR_NODISCARD const SR_UTILS_NS::Vector<SR_MATH_NS::FVector3>& GetScales() const noexcept { return m_scales; }

    private:
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> m_translations;
        SR_UTILS_NS::Vector<SR_MATH_NS::Quaternion> m_rotations;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> m_scales;
        SR_UTILS_NS::Vector<float_t> m_curveValues;
        SR_UTILS_NS::Vector<float_t> m_curveWeights;
        AnimationRootMotion m_rootMotion;

    };

    /// Временные позы для смешивания. Поза, взятая через Acquire, возвращается через Release
    class SR_GRAPHICS_DLL_API AnimationPosePool final : public SR_UTILS_NS::NonCopyable {
    public:
        AnimationPosePool() = default;
        ~AnimationPosePool() override = default;

    public:
        SR_NODISCARD AnimationPose* Acquire(uint16_t bonesCount);
        void Release(AnimationPose* pPose);

    private:
        SR_UTILS_NS::Vector<SR_UTILS_NS::RawPointerHolder<AnimationPose>> m_poses;
        SR_UTILS_NS::Vector<AnimationPose*> m_free;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_POSE_H
