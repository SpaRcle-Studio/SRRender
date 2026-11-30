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

            return left.value + (right.value - left.value) * ((t - left.time) / span);
        }

        return last.value;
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
