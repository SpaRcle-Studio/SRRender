//
// Created by Monika on 11.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_CURVE_H
#define SR_ENGINE_GRAPHICS_ANIMATION_CURVE_H

#include <Graphics/Animations/AnimationCommon.h>

#include <Utils/Math/Quaternion.h>

namespace SR_ANIMATIONS_NS {
    /// Отрезок от ключа до следующего: Constant - значение ключа, Linear - прямая, Cubic - кривая Эрмита по
    /// тангентам ключей, Auto - кривая Эрмита с тангентами, рассчитанными по соседям без выбросов за их значения.
    /// Тангенты ключа Auto всегда рассчитываются, у остальных берутся заданные
    SR_ENUM_NS_CLASS_T(AnimationInterpolation, uint8_t,
        Constant,
        Linear,
        Cubic,
        Auto
    );

    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationCurveKey : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        AnimationCurveKey() = default;
        AnimationCurveKey(float_t time, float_t value, AnimationInterpolation interpolation)
            : time(time)
            , value(value)
            , interpolation(interpolation)
        { }

        /// @property @drag(0.01f)
        float_t time = 0.f;
        /// @property @drag(0.01f)
        float_t value = 0.f;
        /// @property @drag(0.01f) @tooltip(Наклон кривой слева от ключа, единиц значения в секунду)
        float_t inTangent = 0.f;
        /// @property @drag(0.01f) @tooltip(Наклон кривой справа от ключа, единиц значения в секунду)
        float_t outTangent = 0.f;
        /// @property
        AnimationInterpolation interpolation = AnimationInterpolation::Linear;
    };

    /// Ключи должны идти по возрастанию времени: загрузка их сортирует. До первого ключа и после последнего - их значения
    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationCurve : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        /// hint - индекс ключа прошлого вычисления, ускоряет поиск при времени, идущем вперёд
        SR_NODISCARD float_t Evaluate(float_t time, uint32_t& hint) const;
        SR_NODISCARD float_t Evaluate(float_t time) const;
        SR_NODISCARD float_t GetDuration() const noexcept { return keys.empty() ? 0.f : keys.back().time; }
        void SortKeys();

        /// @property
        SR_UTILS_NS::Vector<AnimationCurveKey> keys;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationVectorKey : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        AnimationVectorKey() = default;
        AnimationVectorKey(float_t time, const SR_MATH_NS::FVector3& value, AnimationInterpolation interpolation)
            : time(time)
            , value(value)
            , interpolation(interpolation)
        { }

        /// @property @drag(0.01f)
        float_t time = 0.f;
        /// @property @drag(0.01f)
        SR_MATH_NS::FVector3 value;
        /// @property @drag(0.01f)
        SR_MATH_NS::FVector3 inTangent;
        /// @property @drag(0.01f)
        SR_MATH_NS::FVector3 outTangent;
        /// @property
        AnimationInterpolation interpolation = AnimationInterpolation::Linear;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationVectorCurve : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        void SortKeys();

        /// @property
        SR_UTILS_NS::Vector<AnimationVectorKey> keys;
    };

    /// Поворот: Linear - nlerp, Cubic и Auto - кривая Эрмита по компонентам кватерниона с тангентами по соседям
    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationRotationKey : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        AnimationRotationKey() = default;
        AnimationRotationKey(float_t time, const SR_MATH_NS::Quaternion& value, AnimationInterpolation interpolation)
            : time(time)
            , value(value)
            , interpolation(interpolation)
        { }

        /// @property @drag(0.01f)
        float_t time = 0.f;
        /// @property
        SR_MATH_NS::Quaternion value = SR_MATH_NS::Quaternion::Identity();
        /// @property
        AnimationInterpolation interpolation = AnimationInterpolation::Linear;
    };

    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationRotationCurve : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        void SortKeys();

        /// @property
        SR_UTILS_NS::Vector<AnimationRotationKey> keys;
    };

    /// Ключи кости в authored-клипе. Время в секундах, трансляция в единицах сцены
    /// @dontScript
    struct SR_GRAPHICS_DLL_API AnimationBoneTrack : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        void SortKeys();

        /// @property
        SR_UTILS_NS::StringAtom bone;
        /// @property
        AnimationVectorCurve translation;
        /// @property
        AnimationRotationCurve rotation;
        /// @property
        AnimationVectorCurve scale;
        /// @property @hidden @tooltip(Rest кости в скелете, с которого сняты ключи: нужен ретаргету на другой скелет)
        SR_UTILS_NS::Optional<SR_MATH_NS::FVector3> restTranslation;
        /// @property @hidden
        SR_UTILS_NS::Optional<SR_MATH_NS::Quaternion> restRotation;
    };

    /// Форма отрезка ключа канала: интерполяция и тангенты по компонентам (x, y, z или x, y, z, w кватерниона)
    struct AnimationKeyShape {
        AnimationInterpolation interpolation = AnimationInterpolation::Linear;
        float_t inTangent[4] = { 0.f, 0.f, 0.f, 0.f };
        float_t outTangent[4] = { 0.f, 0.f, 0.f, 0.f };
    };

    class SR_GRAPHICS_DLL_API AnimationCurveUtils final {
    public:
        AnimationCurveUtils() = delete;

    public:
        /// Кривая Эрмита на отрезке длиной duration, t - доля отрезка
        SR_NODISCARD static float_t Hermite(float_t from, float_t outTangent, float_t to, float_t inTangent, float_t t, float_t duration) noexcept;
        /// Наклон Auto в ключе по соседям: 0 на краях и в экстремумах, без выбросов за значения соседей
        SR_NODISCARD static float_t AutoTangent(float_t previousTime, float_t previousValue, float_t time, float_t value, float_t nextTime, float_t nextValue) noexcept;

        /// Индекс последнего ключа со временем не больше time (0, если time раньше первого ключа)
        template<typename Key> SR_NODISCARD static uint32_t FindKey(const Key* pKeys, uint32_t count, float_t time, uint32_t hint) noexcept {
            if (count == 0) {
                return 0;
            }

            uint32_t low = hint < count ? hint : 0;
            uint32_t high = count;

            if (pKeys[low].time > time) {
                if (low == 0 || pKeys[0].time > time) {
                    return 0;
                }
                if (pKeys[low - 1].time <= time) {
                    return low - 1;
                }
                high = low;
                low = 0;
            }
            else {
                for (uint32_t step = 0; step < 4; ++step) {
                    if (low + 1 >= count || pKeys[low + 1].time > time) {
                        return low;
                    }
                    ++low;
                }
            }

            while (high - low > 1) {
                const uint32_t middle = low + (high - low) / 2;
                if (pKeys[middle].time <= time) {
                    low = middle;
                }
                else {
                    high = middle;
                }
            }

            return low;
        }

        /// Формы ключей канала поворота: тангенты по соседям с выравниванием полушарий
        static void BuildRotationShapes(const SR_UTILS_NS::Vector<AnimationRotationKey>& keys, AnimationKeyShape* pShapes);
        static void BuildVectorShapes(const SR_UTILS_NS::Vector<AnimationVectorKey>& keys, AnimationKeyShape* pShapes);

        /// Удаляет ключи, которые линейная интерполяция соседних оставшихся воспроизводит с точностью tolerance.
        /// Первый и последний ключи остаются всегда
        static void ReduceLinear(SR_UTILS_NS::Vector<AnimationVectorKey>& keys, float_t tolerance);
        /// tolerance - допустимый угол в радианах
        static void ReduceLinear(SR_UTILS_NS::Vector<AnimationRotationKey>& keys, float_t tolerance);

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_CURVE_H
