//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_SIMULATION_H
#define SR_ENGINE_GRAPHICS_PARTICLE_SIMULATION_H

#include <Graphics/Particles/ParticleEffect.h>
#include <Graphics/Particles/ParticleRandom.h>

#include <Utils/Math/Matrix4x4.h>

namespace SR_GRAPH_NS {
    /// Атрибуты хранятся отдельными массивами: модули проходят по одному-двум атрибутам всех частиц подряд.
    struct ParticleBuffer {
        void Reserve(uint32_t capacity);
        void Clear() noexcept { count = 0; }
        void Remove(uint32_t index) noexcept;
        void Translate(const SR_MATH_NS::FVector3& offset) noexcept;

        SR_NODISCARD uint32_t GetCapacity() const noexcept { return static_cast<uint32_t>(positions.size()); }

        uint32_t count = 0;

        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> positions;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> velocities;
        /// Скорость от VelocityOverLifetime: не накапливается, добавляется к velocities при перемещении.
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> animatedVelocities;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> startColors;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> colors;
        SR_UTILS_NS::Vector<float_t> ages;
        SR_UTILS_NS::Vector<float_t> lifetimes;
        SR_UTILS_NS::Vector<float_t> startSizes;
        SR_UTILS_NS::Vector<float_t> sizes;
        SR_UTILS_NS::Vector<float_t> rotations;
        SR_UTILS_NS::Vector<float_t> frames;
        SR_UTILS_NS::Vector<uint32_t> seeds;
    };

    struct ParticleSimulationContext {
        SR_MATH_NS::Matrix4x4 emitterMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::Matrix4x4 emitterInverseMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::FVector3 emitterPosition;
        /// Ускорение свободного падения в мировых осях, без множителя эффекта.
        SR_MATH_NS::FVector3 gravity;
        float_t deltaTime = 0.f;
    };

    class SR_GRAPHICS_DLL_API ParticleSimulation final : public SR_UTILS_NS::NonCopyable {
    public:
        void Play(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void Stop(bool clear);
        void SetPaused(bool paused) noexcept { m_isPaused = paused; }
        void Clear();

        void Simulate(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void Emit(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count);
        void Translate(const SR_MATH_NS::FVector3& offset) noexcept;

        SR_NODISCARD bool IsPlaying() const noexcept { return m_isPlaying; }
        SR_NODISCARD bool IsPaused() const noexcept { return m_isPaused; }
        SR_NODISCARD bool IsEmitting() const noexcept { return m_isPlaying && m_isEmitting; }
        SR_NODISCARD bool IsAlive() const noexcept { return IsEmitting() || m_particles.count > 0; }
        SR_NODISCARD float_t GetTime() const noexcept { return m_time; }
        SR_NODISCARD const ParticleBuffer& GetParticles() const noexcept { return m_particles; }

    private:
        void Step(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        void UpdateEmission(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        void UpdateParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        /// Цвет, размер и кадр по возрасту для частиц начиная с first
        void UpdateAppearance(const ParticleEffect& effect, uint32_t first);
        void SpawnParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count, float_t cycle01);
        void ResetBursts(const ParticleEffect& effect);

        void GenerateShapePoint(const ParticleShapeModule& shape, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& direction);
        SR_NODISCARD SR_MATH_NS::FVector3 RandomUnitVector();

    private:
        ParticleBuffer m_particles;
        ParticleRng m_rng;

        SR_UTILS_NS::Vector<float_t> m_burstNextTime;
        SR_UTILS_NS::Vector<uint32_t> m_burstFiredCount;

        SR_MATH_NS::FVector3 m_lastEmitterPosition;
        float_t m_time = 0.f;
        float_t m_delay = 0.f;
        float_t m_rateAccumulator = 0.f;
        float_t m_distanceAccumulator = 0.f;

        bool m_isPlaying = false;
        bool m_isEmitting = false;
        bool m_isPaused = false;
        bool m_hasLastEmitterPosition = false;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_SIMULATION_H
