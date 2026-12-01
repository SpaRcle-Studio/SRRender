//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_RANDOM_H
#define SR_ENGINE_GRAPHICS_PARTICLE_RANDOM_H

#include <Graphics/stdInclude.h>

namespace SR_GRAPH_NS {
    /// Случайные числа частиц выводятся из seed частицы и номера потока, а не хранятся:
    /// каждое свойство с режимом Random получает своё постоянное на всю жизнь частицы значение.
    namespace ParticleRandom {
        SR_NODISCARD SR_FORCE_INLINE uint32_t Hash(uint32_t value) noexcept {
            value ^= value >> 16U;
            value *= 0x7feb352dU;
            value ^= value >> 15U;
            value *= 0x846ca68bU;
            value ^= value >> 16U;
            return value;
        }

        SR_NODISCARD SR_FORCE_INLINE float_t ToFloat01(uint32_t value) noexcept {
            return static_cast<float_t>(value >> 8U) * (1.f / 16777216.f);
        }

        SR_NODISCARD SR_FORCE_INLINE float_t Float01(uint32_t seed, uint32_t stream) noexcept {
            return ToFloat01(Hash(seed ^ (stream * 0x9E3779B9U)));
        }
    }

    enum class ParticleRandomStream : uint32_t {
        StartLifetime = 1, StartSpeed, StartSize, StartRotation, StartColor,
        VelocityX, VelocityY, VelocityZ, ForceX, ForceY, ForceZ,
        LimitVelocity, Color, Size, RotationSpeed, Frame, StartFrame, Noise,
        ColorBySpeed, SizeBySpeed, OrbitalX, OrbitalY, OrbitalZ, Radial, Jitter,
        FlipRotation, StartSizeY, StartSizeZ, StartRotationX, StartRotationZ, SizeY, SizeZ,
        RotationSpeedX, RotationSpeedZ, RotationBySpeed, InheritVelocity, NoiseY, NoiseZ
    };

    SR_NODISCARD SR_FORCE_INLINE float_t ParticleRandomFloat01(uint32_t seed, ParticleRandomStream stream) noexcept {
        return ParticleRandom::Float01(seed, static_cast<uint32_t>(stream));
    }

    /// Последовательный генератор эмиттера (позиции рождения, seed частиц, всплески).
    struct ParticleRng {
        uint32_t state = 1;

        SR_NODISCARD SR_FORCE_INLINE uint32_t Next() noexcept {
            state = state * 747796405U + 2891336453U;
            return ParticleRandom::Hash(state);
        }

        SR_NODISCARD SR_FORCE_INLINE float_t Float01() noexcept {
            return ParticleRandom::ToFloat01(Next());
        }

        SR_NODISCARD SR_FORCE_INLINE float_t Range(float_t minimum, float_t maximum) noexcept {
            return minimum + (maximum - minimum) * Float01();
        }
    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_RANDOM_H
