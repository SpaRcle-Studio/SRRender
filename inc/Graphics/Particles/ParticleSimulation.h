//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_SIMULATION_H
#define SR_ENGINE_GRAPHICS_PARTICLE_SIMULATION_H

#include <Graphics/Particles/ParticleEffect.h>
#include <Graphics/Particles/ParticleRandom.h>

#include <Utils/Math/Matrix4x4.h>
#include <Utils/Math/AABB.h>

namespace SR_GRAPH_NS {
    /// Конец цепочки, упёршийся в плоскость столкновений: порождает события удара, пока жив.
    static constexpr uint32_t ParticleChainImpactFlag = 1U << 0U;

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
        /// Смещение Jitter, входящее в positions: перед перемещением вычитается, после - считается заново.
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> displacements;
        /// Ключ случайного блуждания Jitter: частицы с одним ключом смещаются одинаково.
        SR_UTILS_NS::Vector<uint32_t> jitterKeys;
        SR_UTILS_NS::Vector<float_t> jitterWeights;
        /// Биты ParticleChainImpactFlag.
        SR_UTILS_NS::Vector<uint32_t> flags;
        /// Путь с последней точки события Trail, м.
        SR_UTILS_NS::Vector<float_t> trailDistances;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> startColors;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> colors;
        SR_UTILS_NS::Vector<float_t> ages;
        SR_UTILS_NS::Vector<float_t> lifetimes;
        SR_UTILS_NS::Vector<float_t> startSizes;
        SR_UTILS_NS::Vector<float_t> sizes;
        SR_UTILS_NS::Vector<float_t> rotations;
        SR_UTILS_NS::Vector<float_t> frames;
        SR_UTILS_NS::Vector<uint32_t> seeds;
        /// Лента частицы в режиме Ribbon.
        SR_UTILS_NS::Vector<uint32_t> ribbonIds;
        /// Порядковый номер рождения: точки ленты соединяются от старых к новым.
        SR_UTILS_NS::Vector<uint32_t> births;
    };

    /// События частиц в мировых координатах, для дочерних эмиттеров.
    struct ParticleEventBuffer {
        static constexpr uint32_t MaxEvents = 1024;

        void Clear() noexcept;
        void Add(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t source);

        SR_NODISCARD uint32_t GetCount() const noexcept { return static_cast<uint32_t>(positions.size()); }

        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> positions;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> velocities;
        /// Seed частицы, породившей событие: частицы дочернего эмиттера от одного источника образуют одну ленту.
        SR_UTILS_NS::Vector<uint32_t> sources;
    };

    /// Рождение частиц не у эмиттера, а в заданной точке (дочерний эмиттер в месте события).
    struct ParticleSpawnOrigin {
        /// Точка и скорость в мировых координатах.
        SR_MATH_NS::FVector3 position;
        SR_MATH_NS::FVector3 velocity;
        float_t inheritVelocity = 0.f;
        uint32_t ribbonId = 0;
    };

    struct ParticleSimulationContext {
        SR_MATH_NS::Matrix4x4 emitterMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::Matrix4x4 emitterInverseMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::FVector3 emitterPosition;
        /// Ускорение свободного падения в мировых осях, без множителя эффекта.
        SR_MATH_NS::FVector3 gravity;
        float_t deltaTime = 0.f;
        /// Биты ParticleSubEmitterEvent, которые нужно записывать в буферы событий.
        uint32_t eventsMask = 0;
        /// Расстояние между точками события Trail в пространстве симуляции, м.
        float_t trailSpacing = 0.f;
        /// Дочерний эмиттер рождает частицы только по событиям родителя, собственное излучение выключено.
        bool isSubEmitter = false;
    };

    class SR_GRAPHICS_DLL_API ParticleSimulation final : public SR_UTILS_NS::NonCopyable {
    public:
        void Play(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void Stop(bool clear);
        void SetPaused(bool paused) noexcept { m_isPaused = paused; }
        void Clear();
        void ClearEvents() noexcept;

        void Simulate(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void Emit(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count);
        void EmitAt(const ParticleEffect& effect, const ParticleSimulationContext& context, const ParticleSpawnOrigin& origin, uint32_t count);
        void Translate(const SR_MATH_NS::FVector3& offset) noexcept;

        /// Границы живых частиц в пространстве симуляции с запасом на их размер. false - частиц нет.
        SR_NODISCARD bool ComputeBounds(SR_MATH_NS::AABB& bounds) const noexcept;
        SR_NODISCARD const ParticleEventBuffer& GetEvents(ParticleSubEmitterEvent event) const noexcept;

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
        void SpawnParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count, float_t cycle01, const ParticleSpawnOrigin* pOrigin = nullptr);
        /// branchId 0 - основная цепочка, иначе ответвление. Ответвление получает seed основной цепочки, а его первая точка -
        /// ключ и вес Jitter точки крепления (anchorKey, anchorWeight), чтобы смещаться вместе с ней.
        void SpawnChain(const ParticleEffect& effect, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& start,
            const SR_MATH_NS::FVector3& direction, const SR_MATH_NS::FVector3& velocity, float_t length, uint32_t subdivisions,
            float_t widthScale, float_t cycle01, uint32_t seed, uint32_t branchId, uint32_t anchorKey, float_t anchorWeight);
        /// События удара концов цепочек, касающихся плоскостей
        void UpdateChainImpacts(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        /// Убирает из позиций смещение Jitter прошлого шага: перемещение и столкновения идут без него
        void RemoveDisplacements();
        void ApplyJitter(const ParticleEffect& effect);
        void BuildCollisionPlanes(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void AddEventAt(const ParticleSimulationContext& context, ParticleSubEmitterEvent event,
            const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t source, bool isWorldSpace);
        /// Скорость вращения вокруг центра и радиальная из VelocityOverLifetime, в пространстве симуляции
        SR_NODISCARD SR_MATH_NS::FVector3 GetOrbitalVelocity(const ParticleEffect& effect, const ParticleSimulationContext& context,
            uint32_t index, float_t t, float_t deltaTime) const;
        /// Возвращает true, если после ударов есть частицы с исчерпанным временем жизни
        SR_NODISCARD bool UpdateCollisions(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void RemoveDead(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void ResetBursts(const ParticleEffect& effect);
        void AddEvent(const ParticleSimulationContext& context, ParticleSubEmitterEvent event, uint32_t index, bool isWorldSpace);
        /// События Trail на отрезке пути частицы за шаг: точки через context.trailSpacing с учётом пройденного раньше
        void AddTrailEvents(const ParticleSimulationContext& context, uint32_t index, const SR_MATH_NS::FVector3& start, bool isWorldSpace);
        SR_NODISCARD ParticleEventBuffer& GetEventBuffer(ParticleSubEmitterEvent event) noexcept;

        void GenerateShapePoint(const ParticleShapeModule& shape, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& direction);
        SR_NODISCARD SR_MATH_NS::FVector3 RandomUnitVector();

        SR_NODISCARD static SR_MATH_NS::FVector3 TransformDirection(const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& direction);
        SR_NODISCARD static SR_MATH_NS::FVector3 TransformPosition(const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& position);
        /// Плавное случайное блуждание по ключу: компоненты в -1..1, phase - число смен направления
        SR_NODISCARD static SR_MATH_NS::FVector3 GetJitterOffset(uint32_t key, float_t phase);
        SR_NODISCARD static uint32_t GetChainPointKey(uint32_t seed, uint32_t branchId, uint32_t pointIndex);
        SR_NODISCARD static SR_MATH_NS::FVector3 SampleCurlNoise(const ParticleNoiseModule& noise, const SR_MATH_NS::FVector3& position, float_t time);

    private:
        ParticleBuffer m_particles;
        ParticleRng m_rng;

        SR_UTILS_NS::Vector<float_t> m_burstNextTime;
        SR_UTILS_NS::Vector<uint32_t> m_burstFiredCount;

        ParticleEventBuffer m_birthEvents;
        ParticleEventBuffer m_deathEvents;
        ParticleEventBuffer m_collisionEvents;
        ParticleEventBuffer m_trailEvents;
        ParticleEventBuffer m_emptyEvents;

        /// Плоскости столкновений в пространстве симуляции: xyz - нормаль, w - смещение вдоль неё
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> m_collisionPlanes;

        SR_MATH_NS::FVector3 m_lastEmitterPosition;
        float_t m_time = 0.f;
        float_t m_noiseTime = 0.f;
        float_t m_delay = 0.f;
        float_t m_rateAccumulator = 0.f;
        float_t m_distanceAccumulator = 0.f;
        uint32_t m_birthCounter = 0;

        bool m_isPlaying = false;
        bool m_isEmitting = false;
        bool m_isPaused = false;
        bool m_hasLastEmitterPosition = false;
        /// В позициях есть смещение Jitter, которое нужно убрать перед следующим перемещением
        bool m_hasDisplacements = false;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_SIMULATION_H
