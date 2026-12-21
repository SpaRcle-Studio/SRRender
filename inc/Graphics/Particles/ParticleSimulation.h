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
    /// Конец цепочки, упёршийся в поверхность: порождает события удара, пока жив.
    static constexpr uint32_t ParticleChainImpactFlag = 1U << 0U;
    /// Частица должна погибнуть на следующем шаге, даже если кольцевой буфер держит её после конца жизни.
    static constexpr uint32_t ParticleDeadFlag = 1U << 1U;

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
        /// Скорость от VelocityOverLifetime, шума и наследования: не накапливается, добавляется к velocities при перемещении.
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> animatedVelocities;
        /// Смещение Jitter, входящее в positions: перед перемещением вычитается, после - считается заново.
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> displacements;
        /// Ключ случайного блуждания Jitter: частицы с одним ключом смещаются одинаково.
        SR_UTILS_NS::Vector<uint32_t> jitterKeys;
        SR_UTILS_NS::Vector<float_t> jitterWeights;
        /// Биты ParticleChainImpactFlag, ParticleDeadFlag.
        SR_UTILS_NS::Vector<uint32_t> flags;
        /// Нормаль поверхности в конце цепочки, для событий удара.
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> impactNormals;
        /// Путь с последней точки события Trail, м.
        SR_UTILS_NS::Vector<float_t> trailDistances;
        /// Позиция на последней проверке столкновений с миром: при ограничении запросов на шаг луч идёт отсюда,
        /// и путь за пропущенные шаги тоже проверяется.
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> collisionStarts;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> startColors;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> colors;
        SR_UTILS_NS::Vector<float_t> ages;
        SR_UTILS_NS::Vector<float_t> lifetimes;
        /// Размер по оси X; по Y и Z - в startSizesYZ и sizesYZ.
        SR_UTILS_NS::Vector<float_t> startSizes;
        SR_UTILS_NS::Vector<float_t> sizes;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector2> startSizesYZ;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector2> sizesYZ;
        /// Поворот билборда в плоскости экрана или меша вокруг Y, градусы; повороты меша вокруг X и Z - в rotationsXZ.
        SR_UTILS_NS::Vector<float_t> rotations;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector2> rotationsXZ;
        SR_UTILS_NS::Vector<float_t> frames;
        SR_UTILS_NS::Vector<uint32_t> seeds;
        /// Лента частицы в режиме Ribbon.
        SR_UTILS_NS::Vector<uint32_t> ribbonIds;
        /// Порядковый номер рождения: точки ленты соединяются от старых к новым.
        SR_UTILS_NS::Vector<uint32_t> births;

        /// Состояние на прошлом заполнении инстансов для векторов движения; пусто - не ведётся (SetPreviousStateEnabled).
        /// xyz - позиция, w - поворот вокруг Y; повороты вокруг X и Z; номер рождения частицы, которой принадлежит запись
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> previousTransforms;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector2> previousRotationsXZ;
        SR_UTILS_NS::Vector<uint32_t> previousBirths;

        void SetPreviousStateEnabled(bool enabled);
        SR_NODISCARD bool IsPreviousStateEnabled() const noexcept { return !previousTransforms.empty(); }
    };

    /// Свойства частицы-источника события, которые может унаследовать дочерний эмиттер.
    struct SR_GRAPHICS_DLL_API ParticleEventAttributes {
        SR_MATH_NS::FVector4 color = SR_MATH_NS::FVector4(1.f, 1.f, 1.f, 1.f);
        float_t size = 1.f;
        float_t rotation = 0.f;
        /// Доля оставшегося времени жизни, 0..1.
        float_t lifetime01 = 1.f;
    };

    /// События частиц в мировых координатах, для дочерних эмиттеров.
    struct SR_GRAPHICS_DLL_API ParticleEventBuffer {
        static constexpr uint32_t MaxEvents = 1024;

        void Clear() noexcept;
        void Add(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t source, const ParticleEventAttributes& attributes);

        SR_NODISCARD uint32_t GetCount() const noexcept { return static_cast<uint32_t>(positions.size()); }

        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> positions;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> velocities;
        /// Seed частицы, породившей событие: частицы дочернего эмиттера от одного источника образуют одну ленту.
        SR_UTILS_NS::Vector<uint32_t> sources;
        SR_UTILS_NS::Vector<ParticleEventAttributes> attributes;
    };

    /// Рождение частиц не у эмиттера, а в заданной точке (дочерний эмиттер в месте события).
    struct ParticleSpawnOrigin {
        /// Точка и скорость в мировых координатах.
        SR_MATH_NS::FVector3 position;
        SR_MATH_NS::FVector3 velocity;
        float_t inheritVelocity = 0.f;
        uint32_t ribbonId = 0;

        ParticleEventAttributes attributes;
        bool inheritColor = false;
        bool inheritSize = false;
        bool inheritRotation = false;
        bool inheritLifetime = false;
    };

    /// Поверхность меша формы излучения, подготовленная для выборки точек.
    class SR_GRAPHICS_DLL_API ParticleMeshShape final : public SR_UTILS_NS::NonCopyable {
    public:
        /// Читает вершины меша: обращается к кешу RawMesh, поэтому вызывается не из рабочих потоков частиц.
        void Build(const SR_HTYPES_NS::IRawMeshHolder& holder);
        void Clear();

        SR_NODISCARD bool IsEmpty() const noexcept { return m_triangles.empty() && m_positions.empty(); }
        /// Тот же меш, из которого форма уже построена.
        SR_NODISCARD bool IsBuiltFrom(const SR_HTYPES_NS::IRawMeshHolder& holder) const noexcept;

        void Sample(ParticleMeshShapeMode mode, ParticleRng& rng, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& normal) const;

    private:
        SR_NODISCARD uint32_t PickTriangle(ParticleRng& rng) const;

    private:
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> m_positions;
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector3> m_normals;
        SR_UTILS_NS::Vector<uint32_t> m_triangles;
        /// Накопленная площадь треугольников: выборка поверхности равномерна по площади.
        SR_UTILS_NS::Vector<float_t> m_cumulativeAreas;

        const void* m_pSource = nullptr;
        int32_t m_sourceMeshId = -1;
        uint32_t m_sourceVerticesCount = 0;

    };

    /// Поле сил в мировых координатах, собранное с компонента ParticleForceField на кадр.
    struct ParticleForceFieldData {
        SR_MATH_NS::Matrix4x4 inverseMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::FVector3 center;
        /// Ось вращения вихря (ось Y поля), единичная.
        SR_MATH_NS::FVector3 axis = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
        /// Постоянное ускорение в мировых осях.
        SR_MATH_NS::FVector3 directional;
        /// Половина размеров коробки или радиус сферы по x, в локальных осях поля.
        SR_MATH_NS::FVector3 extents = SR_MATH_NS::FVector3(1.f, 1.f, 1.f);
        float_t gravity = 0.f;
        /// Угловая скорость вихря, рад/с.
        float_t rotationSpeed = 0.f;
        /// Скорость подстройки частицы под вращение вихря, 1/с.
        float_t rotationAttraction = 0.f;
        float_t drag = 0.f;
        uint64_t tagMask = 0;
        bool isBox = false;
    };

    /// Запросы столкновений частиц с миром. Реализацию подключает модуль с физикой; вызывается из рабочих потоков частиц.
    class SR_GRAPHICS_DLL_API ParticleWorldCollider {
    public:
        virtual ~ParticleWorldCollider() = default;

        /// Луч в мировых координатах, direction - единичный. Возвращает ближайшее попадание.
        virtual bool Raycast(const SR_MATH_NS::FVector3& origin, const SR_MATH_NS::FVector3& direction, float_t distance,
            const SR_UTILS_NS::LayerMask& layerMask, SR_MATH_NS::FVector3& hitPosition, SR_MATH_NS::FVector3& hitNormal) = 0;

        static void SetInstance(ParticleWorldCollider* pCollider) noexcept;
        SR_NODISCARD static ParticleWorldCollider* GetInstance() noexcept;
    };

    struct ParticleSimulationContext {
        SR_MATH_NS::Matrix4x4 emitterMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::Matrix4x4 emitterInverseMatrix = SR_MATH_NS::Matrix4x4::Identity();
        SR_MATH_NS::FVector3 emitterPosition;
        /// Скорость эмиттера в мировых осях, м/с.
        SR_MATH_NS::FVector3 emitterVelocity;
        /// Ускорение свободного падения в мировых осях, без множителя эффекта.
        SR_MATH_NS::FVector3 gravity;
        /// Скорость ветра у эмиттера в мировых осях, м/с. Одна на все частицы: порывы крупнее эффекта.
        SR_MATH_NS::FVector3 wind;
        float_t deltaTime = 0.f;
        /// Множитель rateOverTime и rateOverDistance.
        float_t emissionScale = 1.f;
        /// Биты ParticleSubEmitterEvent, которые нужно записывать в буферы событий.
        uint32_t eventsMask = 0;
        /// Расстояние между точками события Trail в пространстве симуляции, м.
        float_t trailSpacing = 0.f;
        /// Дочерний эмиттер рождает частицы только по событиям родителя, собственное излучение выключено.
        bool isSubEmitter = false;
        const ParticleMeshShape* pMeshShape = nullptr;
        const SR_UTILS_NS::Vector<ParticleForceFieldData>* pForceFields = nullptr;
    };

    class SR_GRAPHICS_DLL_API ParticleSimulation final : public SR_UTILS_NS::NonCopyable {
    public:
        void Play(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void Stop(bool clear);
        void SetPaused(bool paused) noexcept { m_isPaused = paused; }
        void Clear();
        /// Кроме событий Manual: их добавляют между обновлениями, а читают дочерние эмиттеры в обновлении
        void ClearEvents() noexcept;
        void ClearManualEvents() noexcept { m_manualEvents.Clear(); }

        void Simulate(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void Emit(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count);
        void EmitAt(const ParticleEffect& effect, const ParticleSimulationContext& context, const ParticleSpawnOrigin& origin, uint32_t count);
        void Translate(const SR_MATH_NS::FVector3& offset) noexcept;
        /// Событие Manual от частицы index, независимо от запрошенных событий
        void AddManualEvent(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t index);

        /// Границы живых частиц в пространстве симуляции с запасом на их размер. false - частиц нет.
        SR_NODISCARD bool ComputeBounds(SR_MATH_NS::AABB& bounds) const noexcept;
        SR_NODISCARD const ParticleEventBuffer& GetEvents(ParticleSubEmitterEvent event) const noexcept;

        SR_NODISCARD bool IsPlaying() const noexcept { return m_isPlaying; }
        SR_NODISCARD bool IsPaused() const noexcept { return m_isPaused; }
        SR_NODISCARD bool IsEmitting() const noexcept { return m_isPlaying && m_isEmitting; }
        SR_NODISCARD bool IsAlive() const noexcept { return IsEmitting() || m_particles.count > 0; }
        SR_NODISCARD float_t GetTime() const noexcept { return m_time; }
        SR_NODISCARD const ParticleBuffer& GetParticles() const noexcept { return m_particles; }
        SR_NODISCARD ParticleBuffer& GetParticles() noexcept { return m_particles; }

    private:
        void Step(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        void UpdateEmission(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        void UpdateParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        void UpdateRotations(const ParticleEffect& effect, float_t deltaTime);
        /// Цвет, размер и кадр по возрасту для частиц начиная с first
        void UpdateAppearance(const ParticleEffect& effect, uint32_t first);
        void SpawnParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count, float_t cycle01, const ParticleSpawnOrigin* pOrigin = nullptr);
        /// Место для новой частицы: следующее свободное или, в режиме кольцевого буфера, самой старой. SR_UINT32_MAX - места нет
        SR_NODISCARD uint32_t AllocateParticle(const ParticleEffect& effect);
        /// branchId 0 - основная цепочка, иначе ответвление. Ответвление получает seed основной цепочки, а его первая точка -
        /// ключ и вес Jitter точки крепления (anchorKey, anchorWeight), чтобы смещаться вместе с ней.
        void SpawnChain(const ParticleEffect& effect, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& start,
            const SR_MATH_NS::FVector3& direction, const SR_MATH_NS::FVector3& velocity, float_t length, uint32_t subdivisions,
            float_t widthScale, float_t cycle01, uint32_t seed, uint32_t branchId, uint32_t anchorKey, float_t anchorWeight);
        /// События удара концов цепочек, касающихся поверхностей
        void UpdateChainImpacts(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime);
        /// Убирает из позиций смещение Jitter прошлого шага: перемещение и столкновения идут без него
        void RemoveDisplacements();
        void ApplyJitter(const ParticleEffect& effect);
        void BuildCollisionPlanes(const ParticleEffect& effect, const ParticleSimulationContext& context);
        /// Луч из start в направлении direction длиной length в пространстве симуляции по коллайдерам сцены.
        /// Расстояние и нормаль попадания - тоже в пространстве симуляции
        SR_NODISCARD bool RaycastWorld(const ParticleEffect& effect, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& start,
            const SR_MATH_NS::FVector3& direction, float_t length, float_t& hitDistance, SR_MATH_NS::FVector3& hitNormal) const;
        void AddEventAt(const ParticleSimulationContext& context, ParticleSubEmitterEvent event, const SR_MATH_NS::FVector3& position,
            const SR_MATH_NS::FVector3& velocity, uint32_t source, uint32_t index, bool isWorldSpace);
        void WriteEvent(ParticleEventBuffer& events, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& position,
            const SR_MATH_NS::FVector3& velocity, uint32_t source, uint32_t index, bool isWorldSpace) const;
        /// Скорость вращения вокруг центра и радиальная из VelocityOverLifetime, в пространстве симуляции
        SR_NODISCARD SR_MATH_NS::FVector3 GetOrbitalVelocity(const ParticleEffect& effect, const ParticleSimulationContext& context,
            uint32_t index, float_t t, float_t deltaTime) const;
        /// Ускорение от полей сил в пространстве симуляции; drag - суммарное сопротивление полей
        SR_NODISCARD SR_MATH_NS::FVector3 GetExternalForce(const ParticleEffect& effect, const ParticleSimulationContext& context,
            uint32_t index, float_t& drag) const;
        /// Отклик частицы на удар о поверхность с нормалью normal. Возвращает true, если частица погибла
        bool ApplyCollisionResponse(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t index, const SR_MATH_NS::FVector3& normal);
        /// Возвращает true, если после ударов есть погибшие частицы
        SR_NODISCARD bool UpdateCollisions(const ParticleEffect& effect, const ParticleSimulationContext& context);
        SR_NODISCARD bool UpdateWorldCollisions(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void RemoveDead(const ParticleEffect& effect, const ParticleSimulationContext& context);
        void ResetBursts(const ParticleEffect& effect);
        void AddEvent(const ParticleSimulationContext& context, ParticleSubEmitterEvent event, uint32_t index, bool isWorldSpace);
        /// События Trail на отрезке пути частицы за шаг: точки через context.trailSpacing с учётом пройденного раньше
        void AddTrailEvents(const ParticleSimulationContext& context, uint32_t index, const SR_MATH_NS::FVector3& start, bool isWorldSpace);
        SR_NODISCARD ParticleEventBuffer& GetEventBuffer(ParticleSubEmitterEvent event) noexcept;

        void GenerateShapePoint(const ParticleShapeModule& shape, const ParticleMeshShape* pMeshShape, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& direction);
        SR_NODISCARD SR_MATH_NS::FVector3 RandomUnitVector();

        SR_NODISCARD static SR_MATH_NS::FVector3 TransformDirection(const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& direction);
        SR_NODISCARD static SR_MATH_NS::FVector3 TransformPosition(const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& position);
        /// Плавное случайное блуждание по ключу: компоненты в -1..1, phase - число смен направления
        SR_NODISCARD static SR_MATH_NS::FVector3 GetJitterOffset(uint32_t key, float_t phase);
        SR_NODISCARD static uint32_t GetChainPointKey(uint32_t seed, uint32_t branchId, uint32_t pointIndex);
        SR_NODISCARD static SR_MATH_NS::FVector3 SampleCurlNoise(const ParticleNoiseModule& noise, const SR_MATH_NS::FVector3& position, float_t time);
        /// -1 у частиц с обратным вращением (flipRotation), иначе 1
        SR_NODISCARD static float_t GetRotationSign(const ParticleEffect& effect, uint32_t seed);

    private:
        ParticleBuffer m_particles;
        ParticleRng m_rng;

        SR_UTILS_NS::Vector<float_t> m_burstNextTime;
        SR_UTILS_NS::Vector<uint32_t> m_burstFiredCount;

        ParticleEventBuffer m_birthEvents;
        ParticleEventBuffer m_deathEvents;
        ParticleEventBuffer m_collisionEvents;
        ParticleEventBuffer m_trailEvents;
        ParticleEventBuffer m_manualEvents;
        ParticleEventBuffer m_emptyEvents;

        /// Плоскости столкновений в пространстве симуляции: xyz - нормаль, w - смещение вдоль неё
        SR_UTILS_NS::Vector<SR_MATH_NS::FVector4> m_collisionPlanes;
        /// С какой частицы начинать запросы к физике на следующем шаге, если все за шаг не помещаются
        uint32_t m_worldCollisionCursor = 0;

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
