//
// Created by Monika on 11.12.2026.
//

#include <Graphics/Animations/AnimationCurve.h>

#include <Codegen/AnimationCurve.generated.hpp>

namespace SR_ANIMATIONS_NS {
    float_t AnimationCurve::Evaluate(float_t time) const {
        uint32_t hint = 0;
        return Evaluate(time, hint);
    }

    float_t AnimationCurve::Evaluate(float_t time, uint32_t& hint) const {
        const auto count = static_cast<uint32_t>(keys.size());
        if (count == 0) {
            return 0.f;
        }

        const uint32_t index = AnimationCurveUtils::FindKey(keys.data(), count, time, hint);
        hint = index;

        auto&& key = keys[index];
        if (index + 1 >= count || time <= key.time) {
            return key.value;
        }

        auto&& next = keys[index + 1];
        const float_t duration = next.time - key.time;
        if (duration <= 0.f) {
            return next.value;
        }

        const float_t t = SR_CLAMP01((time - key.time) / duration);

        switch (key.interpolation) {
            case AnimationInterpolation::Constant:
                return key.value;
            case AnimationInterpolation::Linear:
                return key.value + (next.value - key.value) * t;
            default:
                break;
        }

        auto&& tangent = [this, count](uint32_t i, bool isOut) {
            auto&& current = keys[i];
            if (current.interpolation != AnimationInterpolation::Auto) {
                return isOut ? current.outTangent : current.inTangent;
            }
            if (i == 0 || i + 1 >= count) {
                return 0.f;
            }
            return AnimationCurveUtils::AutoTangent(keys[i - 1].time, keys[i - 1].value, current.time, current.value, keys[i + 1].time, keys[i + 1].value);
        };

        return AnimationCurveUtils::Hermite(key.value, tangent(index, true), next.value, tangent(index + 1, false), t, duration);
    }

    void AnimationCurve::SortKeys() {
        std::stable_sort(keys.begin(), keys.end(), [](const AnimationCurveKey& left, const AnimationCurveKey& right) {
            return left.time < right.time;
        });
    }

    void AnimationVectorCurve::SortKeys() {
        std::stable_sort(keys.begin(), keys.end(), [](const AnimationVectorKey& left, const AnimationVectorKey& right) {
            return left.time < right.time;
        });
    }

    void AnimationRotationCurve::SortKeys() {
        std::stable_sort(keys.begin(), keys.end(), [](const AnimationRotationKey& left, const AnimationRotationKey& right) {
            return left.time < right.time;
        });
    }

    void AnimationBoneTrack::SortKeys() {
        translation.SortKeys();
        rotation.SortKeys();
        scale.SortKeys();
    }

    /// ----------------------------------------------------------------------------------------------------------------

    float_t AnimationCurveUtils::Hermite(float_t from, float_t outTangent, float_t to, float_t inTangent, float_t t, float_t duration) noexcept {
        const float_t t2 = t * t;
        const float_t t3 = t2 * t;

        const float_t h00 = 2.f * t3 - 3.f * t2 + 1.f;
        const float_t h10 = t3 - 2.f * t2 + t;
        const float_t h01 = -2.f * t3 + 3.f * t2;
        const float_t h11 = t3 - t2;

        return h00 * from + h10 * duration * outTangent + h01 * to + h11 * duration * inTangent;
    }

    float_t AnimationCurveUtils::AutoTangent(float_t previousTime, float_t previousValue, float_t time, float_t value, float_t nextTime, float_t nextValue) noexcept {
        const float_t previousSpan = time - previousTime;
        const float_t nextSpan = nextTime - time;
        if (previousSpan <= 0.f || nextSpan <= 0.f) {
            return 0.f;
        }

        const float_t previousSlope = (value - previousValue) / previousSpan;
        const float_t nextSlope = (nextValue - value) / nextSpan;
        if (previousSlope * nextSlope <= 0.f) {
            return 0.f;
        }

        const float_t slope = (previousSlope * nextSpan + nextSlope * previousSpan) / (previousSpan + nextSpan);
        const float_t limit = 3.f * SR_MIN(SR_ABS(previousSlope), SR_ABS(nextSlope));

        return SR_CLAMP(slope, -limit, limit);
    }

    void AnimationCurveUtils::BuildVectorShapes(const SR_UTILS_NS::Vector<AnimationVectorKey>& keys, AnimationKeyShape* pShapes) {
        const auto count = static_cast<uint32_t>(keys.size());

        for (uint32_t i = 0; i < count; ++i) {
            auto&& key = keys[i];
            auto&& shape = pShapes[i];
            shape.interpolation = key.interpolation;

            for (uint8_t axis = 0; axis < 3; ++axis) {
                if (key.interpolation != AnimationInterpolation::Auto) {
                    shape.inTangent[axis] = key.inTangent[axis];
                    shape.outTangent[axis] = key.outTangent[axis];
                    continue;
                }

                float_t tangent = 0.f;
                if (i > 0 && i + 1 < count) {
                    tangent = AutoTangent(keys[i - 1].time, keys[i - 1].value[axis], key.time, key.value[axis], keys[i + 1].time, keys[i + 1].value[axis]);
                }

                shape.inTangent[axis] = tangent;
                shape.outTangent[axis] = tangent;
            }
        }
    }

    void AnimationCurveUtils::BuildRotationShapes(const SR_UTILS_NS::Vector<AnimationRotationKey>& keys, AnimationKeyShape* pShapes) {
        const auto count = static_cast<uint32_t>(keys.size());

        auto&& aligned = [](const SR_MATH_NS::Quaternion& value, const SR_MATH_NS::Quaternion& reference) {
            return value.Dot(reference) < 0.f ? -value : value;
        };

        for (uint32_t i = 0; i < count; ++i) {
            auto&& key = keys[i];
            auto&& shape = pShapes[i];
            shape.interpolation = key.interpolation;

            for (uint8_t axis = 0; axis < 4; ++axis) {
                shape.inTangent[axis] = 0.f;
                shape.outTangent[axis] = 0.f;
            }

            if (key.interpolation != AnimationInterpolation::Cubic && key.interpolation != AnimationInterpolation::Auto) {
                continue;
            }

            if (count < 2) {
                continue;
            }

            const uint32_t previous = i > 0 ? i - 1 : i;
            const uint32_t next = i + 1 < count ? i + 1 : i;
            const float_t span = keys[next].time - keys[previous].time;
            if (span <= 0.f) {
                continue;
            }

            const SR_MATH_NS::Quaternion from = aligned(keys[previous].value, key.value);
            const SR_MATH_NS::Quaternion to = aligned(keys[next].value, key.value);

            const float_t tangent[4] = {
                (to.x - from.x) / span,
                (to.y - from.y) / span,
                (to.z - from.z) / span,
                (to.w - from.w) / span
            };

            for (uint8_t axis = 0; axis < 4; ++axis) {
                shape.inTangent[axis] = tangent[axis];
                shape.outTangent[axis] = tangent[axis];
            }
        }
    }

    void AnimationCurveUtils::ReduceLinear(SR_UTILS_NS::Vector<AnimationVectorKey>& keys, float_t tolerance) {
        SR_TRACY_ZONE;

        constexpr uint32_t maxSpan = 256;

        const auto count = static_cast<uint32_t>(keys.size());
        if (count <= 2) {
            return;
        }

        SR_UTILS_NS::Vector<AnimationVectorKey> result;
        result.reserve(count);
        result.emplace_back(keys.front());

        uint32_t anchor = 0;

        for (uint32_t end = 2; end < count; ++end) {
            bool isReducible = end - anchor <= maxSpan;

            const float_t span = keys[end].time - keys[anchor].time;
            for (uint32_t middle = anchor + 1; isReducible && middle < end; ++middle) {
                const float_t t = span > 0.f ? (keys[middle].time - keys[anchor].time) / span : 0.f;
                const SR_MATH_NS::FVector3 expected = keys[anchor].value.Lerp(keys[end].value, t);
                const SR_MATH_NS::FVector3 difference = expected - keys[middle].value;
                isReducible = SR_ABS(difference.x) <= tolerance && SR_ABS(difference.y) <= tolerance && SR_ABS(difference.z) <= tolerance;
            }

            if (!isReducible) {
                anchor = end - 1;
                result.emplace_back(keys[anchor]);
            }
        }

        result.emplace_back(keys.back());
        keys = std::move(result);
    }

    void AnimationCurveUtils::ReduceLinear(SR_UTILS_NS::Vector<AnimationRotationKey>& keys, float_t tolerance) {
        SR_TRACY_ZONE;

        constexpr uint32_t maxSpan = 256;

        const auto count = static_cast<uint32_t>(keys.size());
        if (count <= 2) {
            return;
        }

        const float_t minDot = std::cos(tolerance * 0.5f);

        SR_UTILS_NS::Vector<AnimationRotationKey> result;
        result.reserve(count);
        result.emplace_back(keys.front());

        uint32_t anchor = 0;

        for (uint32_t end = 2; end < count; ++end) {
            bool isReducible = end - anchor <= maxSpan;

            const float_t span = keys[end].time - keys[anchor].time;
            for (uint32_t middle = anchor + 1; isReducible && middle < end; ++middle) {
                const float_t t = span > 0.f ? (keys[middle].time - keys[anchor].time) / span : 0.f;
                const SR_MATH_NS::Quaternion expected = keys[anchor].value.Nlerp(keys[end].value, t);
                isReducible = SR_ABS(expected.Normalized().Dot(keys[middle].value.Normalized())) >= minDot;
            }

            if (!isReducible) {
                anchor = end - 1;
                result.emplace_back(keys[anchor]);
            }
        }

        result.emplace_back(keys.back());
        keys = std::move(result);
    }
}
