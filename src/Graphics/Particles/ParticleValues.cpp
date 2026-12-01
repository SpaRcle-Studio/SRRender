//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Particles/ParticleValues.h>

#include <Codegen/ParticleValues.generated.hpp>

namespace SR_GRAPH_NS {
    float_t ParticleCurve::Evaluate(float_t t) const noexcept {
        const uint64_t count = keys.size();
        if (count == 0) {
            return 0.f;
        }

        if (t <= keys[0].time || count == 1) {
            return keys[0].value;
        }

        auto&&last = keys[count - 1];
        if (t >= last.time) {
            return last.value;
        }

        for (uint64_t i = 1; i < count; ++i) {
            auto&&right = keys[i];
            if (t > right.time) {
                continue;
            }

            auto&&left = keys[i - 1];
            const float_t span = right.time - left.time;
            if (span <= 0.f) {
                return right.value;
            }

            const float_t factor = (t - left.time) / span;

            if (!smooth) {
                return left.value + (right.value - left.value) * factor;
            }

            /// Кубический Эрмит: касательные заданы в единицах значения на единицу времени
            const float_t factor2 = factor * factor;
            const float_t factor3 = factor2 * factor;

            const float_t h00 = 2.f * factor3 - 3.f * factor2 + 1.f;
            const float_t h10 = factor3 - 2.f * factor2 + factor;
            const float_t h01 = -2.f * factor3 + 3.f * factor2;
            const float_t h11 = factor3 - factor2;

            return h00 * left.value + h10 * span * GetSmoothTangent(i - 1) + h01 * right.value + h11 * span * GetSmoothTangent(i);
        }

        return last.value;
    }

    float_t ParticleCurve::GetSmoothTangent(uint64_t index) const noexcept {
        const uint64_t count = keys.size();

        const auto getSlope = [this](uint64_t right) {
            const float_t span = keys[right].time - keys[right - 1].time;
            return span > 1e-6f ? (keys[right].value - keys[right - 1].value) / span : 0.f;
        };

        if (index == 0) {
            return count > 1 ? getSlope(1) : 0.f;
        }

        if (index + 1 >= count) {
            return getSlope(index);
        }

        const float_t leftSlope = getSlope(index);
        const float_t rightSlope = getSlope(index + 1);

        /// Монотонная интерполяция (Фрич-Карлсон): в экстремуме касательная горизонтальна, кривая не выходит за значения ключей
        if (leftSlope * rightSlope <= 0.f) {
            return 0.f;
        }

        const float_t tangent = (leftSlope + rightSlope) * 0.5f;
        const float_t limit = 3.f * SR_MIN(std::abs(leftSlope), std::abs(rightSlope));

        return tangent > 0.f ? SR_MIN(tangent, limit) : SR_MAX(tangent, -limit);
    }

    ParticleCurve ParticleCurve::Linear(float_t from, float_t to) {
        ParticleCurve curve;
        curve.keys.emplace_back(0.f, from);
        curve.keys.emplace_back(1.f, to);
        return curve;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    ParticleMinMaxCurve::ParticleMinMaxCurve(float_t constant)
        : mode(ParticleCurveMode::Constant)
        , constantMin(constant)
        , constantMax(constant)
    { }

    ParticleMinMaxCurve::ParticleMinMaxCurve(float_t minimum, float_t maximum)
        : mode(ParticleCurveMode::RandomBetweenConstants)
        , constantMin(minimum)
        , constantMax(maximum)
    { }

    ParticleMinMaxCurve::ParticleMinMaxCurve(const ParticleCurve& curve, float_t multiplier)
        : mode(ParticleCurveMode::Curve)
        , curveMin(curve)
        , curveMax(curve)
        , multiplier(multiplier)
    { }

    float_t ParticleMinMaxCurve::Evaluate(float_t t, float_t random01) const noexcept {
        switch (mode) {
            case ParticleCurveMode::Constant:
                return constantMin;
            case ParticleCurveMode::RandomBetweenConstants:
                return constantMin + (constantMax - constantMin) * random01;
            case ParticleCurveMode::Curve:
                return curveMin.Evaluate(t) * multiplier;
            case ParticleCurveMode::RandomBetweenCurves: {
                const float_t minimum = curveMin.Evaluate(t);
                const float_t maximum = curveMax.Evaluate(t);
                return (minimum + (maximum - minimum) * random01) * multiplier;
            }
            default:
                return 0.f;
        }
    }

    float_t ParticleMinMaxCurve::GetMaxValue() const noexcept {
        switch (mode) {
            case ParticleCurveMode::Constant:
                return constantMin;
            case ParticleCurveMode::RandomBetweenConstants:
                return SR_MAX(constantMin, constantMax);
            default: {
                float_t maximum = 0.f;
                for (auto&& key : curveMin.keys) {
                    maximum = SR_MAX(maximum, key.value);
                }
                if (mode == ParticleCurveMode::RandomBetweenCurves) {
                    for (auto&& key : curveMax.keys) {
                        maximum = SR_MAX(maximum, key.value);
                    }
                }
                return maximum * multiplier;
            }
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    SR_MATH_NS::FVector4 ParticleGradient::Evaluate(float_t t) const noexcept {
        const auto toVector = [](const SR_MATH_NS::FColor& color) {
            return SR_MATH_NS::FVector4(
                static_cast<float_t>(color.r), static_cast<float_t>(color.g),
                static_cast<float_t>(color.b), static_cast<float_t>(color.a)
            );
        };

        const uint64_t count = keys.size();
        if (count == 0) {
            return SR_MATH_NS::FVector4(1.f, 1.f, 1.f, 1.f);
        }

        if (t <= keys[0].time || count == 1) {
            return toVector(keys[0].color);
        }

        auto&&last = keys[count - 1];
        if (t >= last.time) {
            return toVector(last.color);
        }

        for (uint64_t i = 1; i < count; ++i) {
            auto&&right = keys[i];
            if (t > right.time) {
                continue;
            }

            auto&&left = keys[i - 1];
            const float_t span = right.time - left.time;
            if (span <= 0.f) {
                return toVector(right.color);
            }

            const float_t factor = (t - left.time) / span;
            const auto leftColor = toVector(left.color);
            return leftColor + (toVector(right.color) - leftColor) * factor;
        }

        return toVector(last.color);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    ParticleMinMaxGradient::ParticleMinMaxGradient(const SR_MATH_NS::FColor& color)
        : mode(ParticleGradientMode::Color)
        , colorMin(color)
        , colorMax(color)
    { }

    ParticleMinMaxGradient::ParticleMinMaxGradient(const ParticleGradient& gradient)
        : mode(ParticleGradientMode::Gradient)
        , gradientMin(gradient)
        , gradientMax(gradient)
    { }

    SR_MATH_NS::FVector4 ParticleMinMaxGradient::Evaluate(float_t t, float_t random01) const noexcept {
        const auto toVector = [](const SR_MATH_NS::FColor& color) {
            return SR_MATH_NS::FVector4(
                static_cast<float_t>(color.r), static_cast<float_t>(color.g),
                static_cast<float_t>(color.b), static_cast<float_t>(color.a)
            );
        };

        switch (mode) {
            case ParticleGradientMode::Color:
                return toVector(colorMin);
            case ParticleGradientMode::RandomBetweenColors: {
                const auto minimum = toVector(colorMin);
                return minimum + (toVector(colorMax) - minimum) * random01;
            }
            case ParticleGradientMode::Gradient:
                return gradientMin.Evaluate(t);
            case ParticleGradientMode::RandomBetweenGradients: {
                const auto minimum = gradientMin.Evaluate(t);
                return minimum + (gradientMax.Evaluate(t) - minimum) * random01;
            }
            default:
                return SR_MATH_NS::FVector4(1.f, 1.f, 1.f, 1.f);
        }
    }
}
