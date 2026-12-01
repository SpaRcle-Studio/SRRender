//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_VALUES_H
#define SR_ENGINE_GRAPHICS_PARTICLE_VALUES_H

#include <Graphics/stdInclude.h>

#include <Utils/Serialization/Serializable.h>
#include <Utils/Common/Enumerations.h>
#include <Utils/Math/Vector4.h>

namespace SR_GRAPH_NS {
    SR_ENUM_NS_CLASS_T(ParticleCurveMode, uint8_t,
        Constant, RandomBetweenConstants, Curve, RandomBetweenCurves
    )

    SR_ENUM_NS_CLASS_T(ParticleGradientMode, uint8_t,
        Color, RandomBetweenColors, Gradient, RandomBetweenGradients
    )

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleCurveKey : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleCurveKey() = default;
        ParticleCurveKey(float_t time, float_t value)
            : time(time)
            , value(value)
        { }

        /// @property @drag(0.01f) @range(0.f, 1.f)
        float_t time = 0.f;
        /// @property @drag(0.01f)
        float_t value = 0.f;
    };

    /// Кривая на отрезке [0, 1]: кусочно-линейная или гладкая через ключи. Ключи должны идти по возрастанию времени.
    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleCurve : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        SR_NODISCARD float_t Evaluate(float_t t) const noexcept;
        /// Наклон гладкой кривой в ключе index
        SR_NODISCARD float_t GetSmoothTangent(uint64_t index) const noexcept;

        SR_NODISCARD static ParticleCurve Linear(float_t from, float_t to);

        /// @property
        SR_UTILS_NS::Vector<ParticleCurveKey> keys;
        /// @property @tooltip(Гладкая кривая через ключи без выбросов за их значения, иначе - отрезки между ключами)
        bool smooth = false;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleMinMaxCurve : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleMinMaxCurve() = default;
        explicit ParticleMinMaxCurve(float_t constant);
        ParticleMinMaxCurve(float_t minimum, float_t maximum);
        ParticleMinMaxCurve(const ParticleCurve& curve, float_t multiplier);

        /// t — нормированное время (жизни частицы или цикла эмиттера), random01 — постоянное случайное число частицы.
        SR_NODISCARD float_t Evaluate(float_t t, float_t random01) const noexcept;
        SR_NODISCARD float_t GetMaxValue() const noexcept;

        SR_NODISCARD bool IsConstantMode() const noexcept { return mode == ParticleCurveMode::Constant || mode == ParticleCurveMode::RandomBetweenConstants; }
        SR_NODISCARD bool IsCurveMode() const noexcept { return !IsConstantMode(); }

        /// @property
        ParticleCurveMode mode = ParticleCurveMode::Constant;
        /// @property @drag(0.01f) @condition(This.IsConstantMode())
        float_t constantMin = 0.f;
        /// @property @drag(0.01f) @condition(This.mode == ParticleCurveMode::RandomBetweenConstants)
        float_t constantMax = 0.f;
        /// @property @condition(This.IsCurveMode())
        ParticleCurve curveMin;
        /// @property @condition(This.mode == ParticleCurveMode::RandomBetweenCurves)
        ParticleCurve curveMax;
        /// @property @drag(0.01f) @condition(This.IsCurveMode())
        float_t multiplier = 1.f;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleGradientKey : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleGradientKey() = default;
        ParticleGradientKey(float_t time, const SR_MATH_NS::FColor& color)
            : time(time)
            , color(color)
        { }

        /// @property @drag(0.01f) @range(0.f, 1.f)
        float_t time = 0.f;
        /// @property
        SR_MATH_NS::FColor color = SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f);
    };

    /// Кусочно-линейный градиент на отрезке [0, 1]. Ключи должны идти по возрастанию времени.
    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleGradient : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        SR_NODISCARD SR_MATH_NS::FVector4 Evaluate(float_t t) const noexcept;

        /// @property
        SR_UTILS_NS::Vector<ParticleGradientKey> keys;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API ParticleMinMaxGradient : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        ParticleMinMaxGradient() = default;
        explicit ParticleMinMaxGradient(const SR_MATH_NS::FColor& color);
        explicit ParticleMinMaxGradient(const ParticleGradient& gradient);

        SR_NODISCARD SR_MATH_NS::FVector4 Evaluate(float_t t, float_t random01) const noexcept;

        SR_NODISCARD bool IsColorMode() const noexcept { return mode == ParticleGradientMode::Color || mode == ParticleGradientMode::RandomBetweenColors; }
        SR_NODISCARD bool IsGradientMode() const noexcept { return !IsColorMode(); }

        /// @property
        ParticleGradientMode mode = ParticleGradientMode::Color;
        /// @property @condition(This.IsColorMode())
        SR_MATH_NS::FColor colorMin = SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f);
        /// @property @condition(This.mode == ParticleGradientMode::RandomBetweenColors)
        SR_MATH_NS::FColor colorMax = SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f);
        /// @property @condition(This.IsGradientMode())
        ParticleGradient gradientMin;
        /// @property @condition(This.mode == ParticleGradientMode::RandomBetweenGradients)
        ParticleGradient gradientMax;
    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_VALUES_H
