//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Particles/ParticleSimulation.h>

#include <Utils/Common/Numeric.h>
#include <Utils/Math/Noise.h>

namespace SR_GRAPH_NS {
    void ParticleBuffer::Reserve(uint32_t capacity) {
        SR_TRACY_ZONE;

        count = SR_MIN(count, capacity);

        positions.resize(capacity);
        velocities.resize(capacity);
        animatedVelocities.resize(capacity);
        axes.resize(capacity);
        segmentStarts.resize(capacity);
        segmentEnds.resize(capacity);
        segmentPoints.resize(capacity);
        segmentWiggles.resize(capacity);
        trailDistances.resize(capacity);
        startColors.resize(capacity);
        colors.resize(capacity);
        ages.resize(capacity);
        lifetimes.resize(capacity);
        startSizes.resize(capacity);
        sizes.resize(capacity);
        rotations.resize(capacity);
        frames.resize(capacity);
        seeds.resize(capacity);
        ribbonIds.resize(capacity);
        births.resize(capacity);
    }

    void ParticleBuffer::Remove(uint32_t index) noexcept {
        const uint32_t last = count - 1;

        if (index != last) {
            positions[index] = positions[last];
            velocities[index] = velocities[last];
            animatedVelocities[index] = animatedVelocities[last];
            axes[index] = axes[last];
            segmentStarts[index] = segmentStarts[last];
            segmentEnds[index] = segmentEnds[last];
            segmentPoints[index] = segmentPoints[last];
            segmentWiggles[index] = segmentWiggles[last];
            trailDistances[index] = trailDistances[last];
            startColors[index] = startColors[last];
            colors[index] = colors[last];
            ages[index] = ages[last];
            lifetimes[index] = lifetimes[last];
            startSizes[index] = startSizes[last];
            sizes[index] = sizes[last];
            rotations[index] = rotations[last];
            frames[index] = frames[last];
            seeds[index] = seeds[last];
            ribbonIds[index] = ribbonIds[last];
            births[index] = births[last];
        }

        --count;
    }

    void ParticleBuffer::Translate(const SR_MATH_NS::FVector3& offset) noexcept {
        for (uint32_t i = 0; i < count; ++i) {
            positions[i] += offset;
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void ParticleEventBuffer::Clear() noexcept {
        positions.clear();
        velocities.clear();
        sources.clear();
    }

    void ParticleEventBuffer::Add(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t source) {
        if (positions.size() >= MaxEvents) {
            return;
        }

        positions.emplace_back(position);
        velocities.emplace_back(velocity);
        sources.emplace_back(source);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void ParticleSimulation::Play(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        SR_TRACY_ZONE;

        if (m_isPlaying && m_isPaused) {
            m_isPaused = false;
            return;
        }

        if (m_isPlaying && m_isEmitting) {
            return;
        }

        auto&& main = effect.main;

        m_rng.state = main.randomSeed != 0 ? main.randomSeed : SR_UTILS_NS::Random::Instance().UInt32();
        m_particles.Reserve(main.maxParticles);

        m_time = 0.f;
        m_rateAccumulator = 0.f;
        m_distanceAccumulator = 0.f;
        m_hasLastEmitterPosition = false;
        m_isPlaying = true;
        m_isEmitting = true;
        m_isPaused = false;

        ResetBursts(effect);

        if (main.prewarm && main.looping) {
            static constexpr float_t prewarmStep = 1.f / 30.f;
            static constexpr uint32_t maxPrewarmSteps = 3000;

            m_delay = 0.f;

            const uint32_t steps = SR_MIN(static_cast<uint32_t>(main.duration / prewarmStep) + 1, maxPrewarmSteps);
            for (uint32_t i = 0; i < steps; ++i) {
                Step(effect, context, prewarmStep);
            }
        }
        else {
            m_delay = main.startDelay.Evaluate(0.f, m_rng.Float01());
        }
    }

    void ParticleSimulation::Stop(bool clear) {
        m_isEmitting = false;
        m_isPaused = false;

        if (clear) {
            Clear();
            m_isPlaying = false;
        }
    }

    void ParticleSimulation::Clear() {
        m_particles.Clear();
        ClearEvents();
    }

    void ParticleSimulation::ClearEvents() noexcept {
        m_birthEvents.Clear();
        m_deathEvents.Clear();
        m_collisionEvents.Clear();
        m_trailEvents.Clear();
    }

    void ParticleSimulation::Translate(const SR_MATH_NS::FVector3& offset) noexcept {
        m_particles.Translate(offset);
        m_lastEmitterPosition += offset;
    }

    void ParticleSimulation::Simulate(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        SR_TRACY_ZONE;

        ClearEvents();

        if (!m_isPlaying || m_isPaused) {
            return;
        }

        auto&& main = effect.main;

        if (m_particles.GetCapacity() != main.maxParticles) {
            m_particles.Reserve(main.maxParticles);
        }

        if (m_burstNextTime.size() != effect.emission.bursts.size()) {
            ResetBursts(effect);
        }

        /// Длинный кадр (загрузка, остановка в отладчике) не должен выбрасывать частицы далеко за пределы формы
        static constexpr float_t maxDeltaTime = 0.1f;
        const float_t deltaTime = SR_MIN(context.deltaTime * SR_MAX(main.simulationSpeed, 0.f), maxDeltaTime);

        if (deltaTime > 0.f) {
            Step(effect, context, deltaTime);
        }

        if (!m_isEmitting && m_particles.count == 0) {
            m_isPlaying = false;
        }
    }

    void ParticleSimulation::Emit(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count) {
        if (m_particles.GetCapacity() != effect.main.maxParticles) {
            m_particles.Reserve(effect.main.maxParticles);
        }

        const float_t cycle01 = SR_CLAMP(m_time / SR_MAX(effect.main.duration, 0.05f), 0.f, 1.f);
        SpawnParticles(effect, context, count, cycle01);

        m_isPlaying = true;
    }

    void ParticleSimulation::EmitAt(const ParticleEffect& effect, const ParticleSimulationContext& context, const ParticleSpawnOrigin& origin, uint32_t count) {
        if (m_particles.GetCapacity() != effect.main.maxParticles) {
            m_particles.Reserve(effect.main.maxParticles);
        }

        const float_t cycle01 = SR_CLAMP(m_time / SR_MAX(effect.main.duration, 0.05f), 0.f, 1.f);
        SpawnParticles(effect, context, count, cycle01, &origin);

        m_isPlaying = true;
    }

    const ParticleEventBuffer& ParticleSimulation::GetEvents(ParticleSubEmitterEvent event) const noexcept {
        return const_cast<ParticleSimulation&>(*this).GetEventBuffer(event);
    }

    ParticleEventBuffer& ParticleSimulation::GetEventBuffer(ParticleSubEmitterEvent event) noexcept {
        switch (event) {
            case ParticleSubEmitterEvent::Birth:
                return m_birthEvents;
            case ParticleSubEmitterEvent::Death:
                return m_deathEvents;
            case ParticleSubEmitterEvent::Collision:
                return m_collisionEvents;
            case ParticleSubEmitterEvent::Trail:
                return m_trailEvents;
            default:
                return m_emptyEvents;
        }
    }

    void ParticleSimulation::AddEvent(const ParticleSimulationContext& context, ParticleSubEmitterEvent event, uint32_t index, bool isWorldSpace) {
        if ((context.eventsMask & (1U << static_cast<uint32_t>(event))) == 0) {
            return;
        }

        const auto velocity = m_particles.velocities[index] + m_particles.animatedVelocities[index];
        AddEventAt(context, event, m_particles.positions[index], velocity, m_particles.seeds[index], isWorldSpace);
    }

    void ParticleSimulation::AddEventAt(const ParticleSimulationContext& context, ParticleSubEmitterEvent event,
        const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t source, bool isWorldSpace
    ) {
        if ((context.eventsMask & (1U << static_cast<uint32_t>(event))) == 0) {
            return;
        }

        if (isWorldSpace) {
            GetEventBuffer(event).Add(position, velocity, source);
        }
        else {
            GetEventBuffer(event).Add(TransformPosition(context.emitterMatrix, position), TransformDirection(context.emitterMatrix, velocity), source);
        }
    }

    void ParticleSimulation::AddTrailEvents(const ParticleSimulationContext& context, uint32_t index, const SR_MATH_NS::FVector3& start, bool isWorldSpace) {
        auto&& buffer = m_particles;

        const SR_MATH_NS::FVector3 step = buffer.positions[index] - start;
        const float_t stepLength = step.Length();
        float_t& travelled = buffer.trailDistances[index];

        if (stepLength < 1e-6f || travelled + stepLength < context.trailSpacing) {
            travelled += stepLength;
            return;
        }

        /// Точки ставятся внутри шага, а не в конце: у быстрой частицы иначе шлейф рвётся на пунктир
        const SR_MATH_NS::FVector3 direction = step * (1.f / stepLength);
        const SR_MATH_NS::FVector3 velocity = buffer.velocities[index] + buffer.animatedVelocities[index];

        float_t offset = SR_MAX(context.trailSpacing - travelled, 0.f);
        while (offset <= stepLength) {
            AddEventAt(context, ParticleSubEmitterEvent::Trail, start + direction * offset, velocity, buffer.seeds[index], isWorldSpace);
            offset += context.trailSpacing;
        }

        travelled = stepLength - (offset - context.trailSpacing);
    }

    bool ParticleSimulation::ComputeBounds(SR_MATH_NS::AABB& bounds) const noexcept {
        auto&& buffer = m_particles;
        if (buffer.count == 0) {
            return false;
        }

        SR_MATH_NS::FVector3 minimum = buffer.positions[0];
        SR_MATH_NS::FVector3 maximum = buffer.positions[0];
        float_t maxSize = 0.f;
        float_t maxAxisSquared = 0.f;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            auto&& position = buffer.positions[i];

            minimum.x = SR_MIN(minimum.x, position.x);
            minimum.y = SR_MIN(minimum.y, position.y);
            minimum.z = SR_MIN(minimum.z, position.z);

            maximum.x = SR_MAX(maximum.x, position.x);
            maximum.y = SR_MAX(maximum.y, position.y);
            maximum.z = SR_MAX(maximum.z, position.z);

            maxSize = SR_MAX(maxSize, buffer.sizes[i]);
            maxAxisSquared = SR_MAX(maxAxisSquared, buffer.axes[i].Dot(buffer.axes[i]));
        }

        /// Полный размер, а не половина: повёрнутый и вытянутый квад выходит за радиус
        const float_t marginSize = maxSize + std::sqrt(maxAxisSquared) * 0.5f;
        const SR_MATH_NS::FVector3 margin(marginSize, marginSize, marginSize);
        bounds = SR_MATH_NS::AABB(minimum - margin, maximum + margin);

        return true;
    }

    SR_MATH_NS::FVector3 ParticleSimulation::TransformDirection(const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& direction) {
        const auto origin = matrix.TransformPoint(SR_MATH_NS::FVector3(0.f, 0.f, 0.f));
        const auto point = matrix.TransformPoint(direction);
        return SR_MATH_NS::FVector3(point.x - origin.x, point.y - origin.y, point.z - origin.z);
    }

    SR_MATH_NS::FVector3 ParticleSimulation::TransformPosition(const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& position) {
        const auto point = matrix.TransformPoint(position);
        return SR_MATH_NS::FVector3(point.x, point.y, point.z);
    }

    SR_MATH_NS::FVector3 ParticleSimulation::SampleCurlNoise(const ParticleNoiseModule& noise, const SR_MATH_NS::FVector3& position, float_t time) {
        /// Три независимых скалярных шума как векторный потенциал; сдвиги разводят их между собой
        static constexpr double_t offsetY = 31.416;
        static constexpr double_t offsetZ = 47.853;
        static constexpr double_t epsilon = 0.05;

        const auto potential = [](double_t x, double_t y, double_t z, uint32_t component) {
            switch (component) {
                case 0: return SR_MATH_NS::SNoise(x, y, z);
                case 1: return SR_MATH_NS::SNoise(x + offsetY, y - offsetY, z + offsetY);
                default: return SR_MATH_NS::SNoise(x - offsetZ, y + offsetZ, z - offsetZ);
            }
        };

        /// Производная компоненты potential по оси axis центральной разностью
        const auto derivative = [&](double_t x, double_t y, double_t z, uint32_t component, uint32_t axis) {
            const double_t dx = axis == 0 ? epsilon : 0.0;
            const double_t dy = axis == 1 ? epsilon : 0.0;
            const double_t dz = axis == 2 ? epsilon : 0.0;
            return (potential(x + dx, y + dy, z + dz, component) - potential(x - dx, y - dy, z - dz, component)) / (2.0 * epsilon);
        };

        const uint32_t octaves = SR_CLAMP(noise.octaves, 1U, 4U);

        double_t frequency = static_cast<double_t>(SR_MAX(noise.frequency, 0.001f));
        double_t amplitude = 1.0;
        double_t amplitudeSum = 0.0;

        double_t curlX = 0.0;
        double_t curlY = 0.0;
        double_t curlZ = 0.0;

        const double_t scroll = static_cast<double_t>(time) * static_cast<double_t>(noise.scrollSpeed);

        for (uint32_t octave = 0; octave < octaves; ++octave) {
            const double_t x = static_cast<double_t>(position.x) * frequency + scroll;
            const double_t y = static_cast<double_t>(position.y) * frequency + scroll;
            const double_t z = static_cast<double_t>(position.z) * frequency + scroll;

            curlX += (derivative(x, y, z, 2, 1) - derivative(x, y, z, 1, 2)) * amplitude;
            curlY += (derivative(x, y, z, 0, 2) - derivative(x, y, z, 2, 0)) * amplitude;
            curlZ += (derivative(x, y, z, 1, 0) - derivative(x, y, z, 0, 1)) * amplitude;

            amplitudeSum += amplitude;
            amplitude *= static_cast<double_t>(SR_CLAMP(noise.octaveMultiplier, 0.f, 1.f));
            frequency *= static_cast<double_t>(SR_CLAMP(noise.octaveScale, 1.f, 4.f));
        }

        const double_t normalization = amplitudeSum > 0.0 ? 1.0 / amplitudeSum : 0.0;

        return SR_MATH_NS::FVector3(
            static_cast<float_t>(curlX * normalization),
            static_cast<float_t>(curlY * normalization),
            static_cast<float_t>(curlZ * normalization)
        );
    }

    void ParticleSimulation::Step(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
        m_noiseTime += deltaTime;

        UpdateParticles(effect, context, deltaTime);
        UpdateEmission(effect, context, deltaTime);

        m_lastEmitterPosition = context.emitterPosition;
        m_hasLastEmitterPosition = true;
    }

    void ParticleSimulation::ResetBursts(const ParticleEffect& effect) {
        auto&& bursts = effect.emission.bursts;

        m_burstNextTime.resize(bursts.size());
        m_burstFiredCount.resize(bursts.size());

        for (uint64_t i = 0; i < bursts.size(); ++i) {
            m_burstNextTime[i] = bursts[i].time;
            m_burstFiredCount[i] = 0;
        }
    }

    void ParticleSimulation::UpdateEmission(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
        SR_TRACY_ZONE;

        if (!m_isEmitting || context.isSubEmitter) {
            return;
        }

        if (m_delay > 0.f) {
            m_delay -= deltaTime;
            if (m_delay > 0.f) {
                return;
            }
            deltaTime = -m_delay;
            m_delay = 0.f;
        }

        auto&& main = effect.main;
        auto&& emission = effect.emission;

        const float_t duration = SR_MAX(main.duration, 0.05f);

        m_time += deltaTime;

        const float_t cycle01 = SR_CLAMP(m_time / duration, 0.f, 1.f);

        if (emission.enabled) {
            const float_t rate = emission.rateOverTime.Evaluate(cycle01, m_rng.Float01());
            m_rateAccumulator += SR_MAX(rate, 0.f) * deltaTime;

            if (m_hasLastEmitterPosition) {
                const float_t distance = (context.emitterPosition - m_lastEmitterPosition).Length();
                const float_t distanceRate = emission.rateOverDistance.Evaluate(cycle01, m_rng.Float01());
                m_distanceAccumulator += SR_MAX(distanceRate, 0.f) * distance;
            }

            const auto rateCount = static_cast<uint32_t>(m_rateAccumulator);
            const auto distanceCount = static_cast<uint32_t>(m_distanceAccumulator);

            m_rateAccumulator -= static_cast<float_t>(rateCount);
            m_distanceAccumulator -= static_cast<float_t>(distanceCount);

            if (rateCount + distanceCount > 0) {
                SpawnParticles(effect, context, rateCount + distanceCount, cycle01);
            }

            for (uint64_t i = 0; i < emission.bursts.size(); ++i) {
                auto&& burst = emission.bursts[i];
                const float_t interval = SR_MAX(burst.interval, 0.01f);

                while (m_time >= m_burstNextTime[i] && m_burstNextTime[i] <= duration && (burst.cycles == 0 || m_burstFiredCount[i] < burst.cycles)) {
                    if (m_rng.Float01() <= burst.probability) {
                        const uint32_t minimum = SR_MIN(burst.countMin, burst.countMax);
                        const uint32_t maximum = SR_MAX(burst.countMin, burst.countMax);
                        const uint32_t count = minimum + m_rng.Next() % (maximum - minimum + 1);
                        SpawnParticles(effect, context, count, cycle01);
                    }

                    ++m_burstFiredCount[i];
                    m_burstNextTime[i] += interval;
                }
            }
        }

        if (m_time >= duration) {
            if (main.looping) {
                m_time -= duration;
                ResetBursts(effect);
            }
            else {
                m_isEmitting = false;
            }
        }
    }

    void ParticleSimulation::SpawnParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count, float_t cycle01, const ParticleSpawnOrigin* pOrigin) {
        SR_TRACY_ZONE;

        auto&& main = effect.main;
        auto&& shape = effect.shape;
        auto&& buffer = m_particles;

        const bool isWorldSpace = main.simulationSpace == ParticleSimulationSpace::World;
        const auto shapeRotation = SR_MATH_NS::Matrix4x4::FromEulers(shape.rotation);
        const uint32_t ribbonCount = SR_MAX(effect.renderer.ribbonCount, 1U);

        /// Форма строится у эмиттера и переносится в точку события вместе с частицами
        SR_MATH_NS::FVector3 originOffset(0.f, 0.f, 0.f);
        SR_MATH_NS::FVector3 inheritedVelocity(0.f, 0.f, 0.f);

        if (pOrigin) {
            if (isWorldSpace) {
                originOffset = pOrigin->position - context.emitterPosition;
                inheritedVelocity = pOrigin->velocity * pOrigin->inheritVelocity;
            }
            else {
                originOffset = TransformPosition(context.emitterInverseMatrix, pOrigin->position);
                inheritedVelocity = TransformDirection(context.emitterInverseMatrix, pOrigin->velocity) * pOrigin->inheritVelocity;
            }
        }

        const auto toVector3 = [](const SR_MATH_NS::FVector4& vector) {
            return SR_MATH_NS::FVector3(vector.x, vector.y, vector.z);
        };

        auto&& lightning = effect.lightning;

        /// Молния занимает много частиц и сама проверяет, сколько сегментов поместится
        if (lightning.enabled) {
            BuildCollisionPlanes(effect, context);
        }
        else {
            const uint32_t available = buffer.GetCapacity() - buffer.count;
            count = SR_MIN(count, available);
        }

        const uint32_t first = buffer.count;

        for (uint32_t i = 0; i < count; ++i) {
            SR_MATH_NS::FVector3 position(0.f, 0.f, 0.f);
            SR_MATH_NS::FVector3 direction(0.f, 1.f, 0.f);

            if (shape.enabled) {
                GenerateShapePoint(shape, position, direction);
                position = toVector3(shapeRotation.TransformPoint(position)) + shape.position;
                direction = toVector3(shapeRotation.TransformPoint(direction));
            }

            if (isWorldSpace) {
                position = toVector3(context.emitterMatrix.TransformPoint(position));
                direction = toVector3(context.emitterMatrix.TransformPoint(direction)) - context.emitterPosition;

                /// Частицы кадра распределяются по пути эмиттера за кадр, иначе быстрый эмиттер оставляет сгустки
                if (m_hasLastEmitterPosition && !pOrigin) {
                    position += (m_lastEmitterPosition - context.emitterPosition) * m_rng.Float01();
                }
            }

            position += originOffset;

            const float_t directionLength = direction.Length();
            direction = directionLength > 1e-6f ? direction / directionLength : SR_MATH_NS::FVector3(0.f, 1.f, 0.f);

            if (lightning.enabled) {
                /// Одно событие рождения на молнию, в её начале: по нему дочерний эмиттер даёт вспышку у источника
                AddEventAt(context, ParticleSubEmitterEvent::Birth, position, SR_MATH_NS::FVector3(0.f, 0.f, 0.f), 0, isWorldSpace);

                const float_t length = lightning.length.Evaluate(cycle01, m_rng.Float01());
                SpawnBolt(effect, context, position, direction, length, lightning.subdivisions, 1.f, cycle01, m_rng.Next(), 0, 0, 0, 0.f);
                continue;
            }

            if (buffer.count >= buffer.GetCapacity()) {
                break;
            }

            const uint32_t seed = m_rng.Next();
            const uint32_t index = buffer.count++;

            const float_t startSpeed = main.startSpeed.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSpeed));
            const float_t lifetime = main.startLifetime.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartLifetime));
            const float_t startSize = main.startSize.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSize));

            buffer.positions[index] = position;
            buffer.velocities[index] = direction * startSpeed + inheritedVelocity;
            buffer.animatedVelocities[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.axes[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.trailDistances[index] = 0.f;
            buffer.ages[index] = 0.f;
            buffer.lifetimes[index] = SR_MAX(lifetime, 0.001f);
            buffer.startSizes[index] = SR_MAX(startSize, 0.f);
            buffer.sizes[index] = buffer.startSizes[index];
            buffer.rotations[index] = main.startRotation.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartRotation));
            buffer.startColors[index] = main.startColor.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartColor));
            buffer.colors[index] = buffer.startColors[index];
            buffer.frames[index] = 0.f;
            buffer.seeds[index] = seed;
            buffer.births[index] = m_birthCounter++;
            buffer.ribbonIds[index] = pOrigin ? pOrigin->ribbonId : buffer.births[index] % ribbonCount;

            AddEvent(context, ParticleSubEmitterEvent::Birth, index, isWorldSpace);
        }

        /// Иначе до следующего шага частица видна со стартовыми размером и цветом, без модулей по времени жизни
        UpdateAppearance(effect, first);
    }

    void ParticleSimulation::UpdateLightning(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
        SR_TRACY_ZONE;

        auto&& lightning = effect.lightning;
        auto&& buffer = m_particles;

        /// Касание поверхности порождает события удара всю жизнь молнии: искры сыплются, пока дуга держится.
        /// Точка удара не блуждает, поэтому берётся неподвижный конец сегмента
        const float_t impactChance = SR_MAX(lightning.impactEventRate, 0.f) * deltaTime;
        if (impactChance > 0.f) {
            const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;

            for (uint32_t i = 0; i < buffer.count; ++i) {
                if ((buffer.segmentPoints[i] & ParticleBoltImpactFlag) == 0) {
                    continue;
                }

                if (m_rng.Float01() < impactChance) {
                    AddEventAt(context, ParticleSubEmitterEvent::Collision, buffer.segmentEnds[i], buffer.velocities[i], buffer.seeds[i], isWorldSpace);
                }
            }
        }

        if (lightning.wiggle <= 0.f) {
            return;
        }

        const float_t frequency = SR_MAX(lightning.wiggleFrequency, 0.1f);

        for (uint32_t i = 0; i < buffer.count; ++i) {
            const uint32_t packedPoints = buffer.segmentPoints[i];
            const uint32_t pointIndex = packedPoints & 0x7FU;
            const float_t amplitude = buffer.segmentWiggles[i];

            /// Сегменты одной молнии рождены вместе и с одним seed: общая точка соседей смещается одинаково
            const float_t phase = buffer.ages[i] * frequency;
            const uint32_t seed = buffer.seeds[i];

            const auto start = buffer.segmentStarts[i] + GetBoltPointOffset(seed, packedPoints, pointIndex, amplitude, phase);
            const auto end = buffer.segmentEnds[i] + GetBoltPointOffset(seed, packedPoints, pointIndex + 1, amplitude, phase);

            buffer.positions[i] = (start + end) * 0.5f;
            buffer.axes[i] = end - start;
        }
    }

    uint32_t ParticleSimulation::PackSegmentPoints(uint32_t pointIndex, uint32_t subdivisions, uint32_t anchorPoint, uint32_t anchorSubdivisions, uint32_t branchId) {
        return (pointIndex & 0x7FU)
            | ((subdivisions & 0x7U) << 7U)
            | ((anchorPoint & 0x7FU) << 10U)
            | ((anchorSubdivisions & 0x7U) << 17U)
            | ((branchId & 0xFFU) << 20U);
    }

    SR_MATH_NS::FVector3 ParticleSimulation::GetBoltPointOffset(uint32_t seed, uint32_t packedPoints, uint32_t pointIndex, float_t amplitude, float_t phase) {
        const uint32_t segmentsCount = 1U << ((packedPoints >> 7U) & 0x7U);
        const uint32_t anchorPoint = (packedPoints >> 10U) & 0x7FU;
        const uint32_t anchorSegmentsCount = 1U << ((packedPoints >> 17U) & 0x7U);
        const uint32_t branchId = (packedPoints & ~ParticleBoltImpactFlag) >> 20U;

        if (branchId == 0) {
            return GetWiggleOffset(seed, pointIndex, segmentsCount, phase) * amplitude;
        }

        /// Ответвление тянется за точкой крепления на основной молнии, к своему концу всё меньше, и блуждает само вдвое слабее
        const float_t anchorWeight = 1.f - static_cast<float_t>(pointIndex) / static_cast<float_t>(segmentsCount);
        const auto anchorOffset = GetWiggleOffset(seed, anchorPoint, anchorSegmentsCount, phase) * (amplitude * anchorWeight);
        const auto ownOffset = GetWiggleOffset(ParticleRandom::Hash(seed + branchId), pointIndex, segmentsCount, phase) * (amplitude * 0.5f);

        return anchorOffset + ownOffset;
    }

    SR_MATH_NS::FVector3 ParticleSimulation::GetWiggleOffset(uint32_t seed, uint32_t pointIndex, uint32_t segmentsCount, float_t phase) {
        if (pointIndex == 0 || pointIndex >= segmentsCount) {
            return SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        }

        const uint32_t pointKey = ParticleRandom::Hash(seed ^ (pointIndex * 0x9E3779B9U));

        const auto sample = [pointKey](uint32_t frame) {
            const uint32_t key = ParticleRandom::Hash(pointKey + frame * 0x85EBCA6BU);
            return SR_MATH_NS::FVector3(
                ParticleRandom::Float01(key, 1) * 2.f - 1.f,
                ParticleRandom::Float01(key, 2) * 2.f - 1.f,
                ParticleRandom::Float01(key, 3) * 2.f - 1.f
            );
        };

        const float_t frameFloor = std::floor(phase);
        const auto frame = static_cast<uint32_t>(frameFloor);
        const float_t blend = phase - frameFloor;
        const float_t smoothBlend = blend * blend * (3.f - 2.f * blend);

        const auto from = sample(frame);
        const auto to = sample(frame + 1);

        /// К концам блуждание затухает, чтобы источник и точка удара оставались на месте
        const float_t envelope = std::sin(static_cast<float_t>(SR_PI) * static_cast<float_t>(pointIndex) / static_cast<float_t>(segmentsCount));

        return (from + (to - from) * smoothBlend) * envelope;
    }

    void ParticleSimulation::BuildCollisionPlanes(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        auto&& collision = effect.collision;

        m_collisionPlanes.clear();

        if (!collision.enabled) {
            return;
        }

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;
        const bool isSameSpace = collision.space == effect.main.simulationSpace;
        auto&& toSimulation = isWorldSpace ? context.emitterMatrix : context.emitterInverseMatrix;

        for (auto&& plane : collision.planes) {
            SR_MATH_NS::FVector3 point = plane.point;
            SR_MATH_NS::FVector3 normal = plane.normal;

            if (!isSameSpace) {
                point = TransformPosition(toSimulation, point);
                normal = TransformDirection(toSimulation, normal);
            }

            const float_t length = normal.Length();
            if (length < 1e-6f) {
                continue;
            }

            normal = normal / length;
            m_collisionPlanes.emplace_back(normal.x, normal.y, normal.z, normal.Dot(point));
        }
    }

    void ParticleSimulation::SpawnBolt(const ParticleEffect& effect, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& start,
        const SR_MATH_NS::FVector3& direction, float_t length, uint32_t subdivisions, float_t widthScale, float_t cycle01,
        uint32_t seed, uint32_t branchId, uint32_t anchorPoint, uint32_t anchorSubdivisions, float_t wiggleAmplitude
    ) {
        static constexpr uint32_t maxSubdivisions = 6;

        auto&& main = effect.main;
        auto&& lightning = effect.lightning;
        auto&& buffer = m_particles;

        const bool isWorldSpace = main.simulationSpace == ParticleSimulationSpace::World;

        length = SR_MAX(length, 0.01f);

        /// Ближайшая плоскость, в которую смотрит луч и перед которой стоит начало
        float_t hitDistance = length;
        SR_MATH_NS::FVector3 hitNormal(0.f, 0.f, 0.f);
        bool isHit = false;

        for (auto&& plane : m_collisionPlanes) {
            const SR_MATH_NS::FVector3 normal(plane.x, plane.y, plane.z);
            const float_t startDistance = normal.Dot(start) - plane.w;
            const float_t approach = normal.Dot(direction);

            if (startDistance < 0.f || approach > -1e-4f) {
                continue;
            }

            const float_t distance = startDistance / -approach;
            if (distance < hitDistance) {
                hitDistance = distance;
                hitNormal = normal;
                isHit = true;
            }
        }

        const SR_MATH_NS::FVector3 end = start + direction * hitDistance;

        subdivisions = SR_CLAMP(subdivisions, 1U, maxSubdivisions);
        const uint32_t segmentsCount = 1U << subdivisions;

        std::array<SR_MATH_NS::FVector3, (1U << maxSubdivisions) + 1> points;
        points[0] = start;
        points[segmentsCount] = end;

        /// Деление пополам со случайным смещением поперёк луча: крупные изломы от первых делений, мелкая дрожь от последних
        float_t amplitude = hitDistance * SR_CLAMP(lightning.jaggedness, 0.f, 1.f);

        for (uint32_t step = segmentsCount; step > 1; step /= 2) {
            const uint32_t half = step / 2;

            for (uint32_t i = half; i < segmentsCount; i += step) {
                SR_MATH_NS::FVector3 offset = RandomUnitVector();
                offset = offset - direction * offset.Dot(direction);

                points[i] = (points[i - half] + points[i + half]) * 0.5f + offset * (amplitude * m_rng.Range(-1.f, 1.f));
            }

            amplitude *= 0.5f;
        }

        const bool isBranch = branchId != 0;
        if (!isBranch) {
            wiggleAmplitude = hitDistance * SR_MAX(lightning.wiggle, 0.f);
        }

        /// Один seed на всю молнию с ответвлениями: модули по времени жизни меняют все её сегменты одинаково
        const float_t lifetime = SR_MAX(main.startLifetime.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartLifetime)), 0.001f);
        const float_t width = SR_MAX(main.startSize.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSize)), 0.f) * widthScale;
        const auto color = main.startColor.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartColor));
        const float_t taper = SR_CLAMP(lightning.taper, 0.f, 1.f);

        const SR_MATH_NS::FVector3 impactVelocity = isHit
            ? (direction - hitNormal * (2.f * direction.Dot(hitNormal))) * lightning.impactSpeed
            : SR_MATH_NS::FVector3(0.f, 0.f, 0.f);

        for (uint32_t segment = 0; segment < segmentsCount; ++segment) {
            if (buffer.count >= buffer.GetCapacity()) {
                return;
            }

            const uint32_t index = buffer.count++;
            const float_t t = static_cast<float_t>(segment) / static_cast<float_t>(segmentsCount);

            buffer.positions[index] = (points[segment] + points[segment + 1]) * 0.5f;
            buffer.axes[index] = points[segment + 1] - points[segment];
            buffer.segmentStarts[index] = points[segment];
            buffer.segmentEnds[index] = points[segment + 1];
            buffer.segmentPoints[index] = PackSegmentPoints(segment, subdivisions, anchorPoint, anchorSubdivisions, branchId);
            buffer.segmentWiggles[index] = wiggleAmplitude;
            buffer.velocities[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);

            if (isHit && segment + 1 == segmentsCount) {
                buffer.segmentPoints[index] |= ParticleBoltImpactFlag;
                buffer.velocities[index] = impactVelocity;
            }
            buffer.animatedVelocities[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.ages[index] = 0.f;
            buffer.lifetimes[index] = lifetime;
            buffer.startSizes[index] = width * (1.f - taper * t);
            buffer.sizes[index] = buffer.startSizes[index];
            buffer.rotations[index] = 0.f;
            buffer.startColors[index] = color;
            buffer.colors[index] = color;
            buffer.frames[index] = 0.f;
            buffer.seeds[index] = seed;
            /// Сегменты рождаются от начала к концу: лента основной молнии и каждого ответвления соединяет их по порядку
            buffer.births[index] = m_birthCounter++;
            buffer.ribbonIds[index] = seed + branchId * 0x9E3779B9U;
        }

        if (isHit) {
            AddEventAt(context, ParticleSubEmitterEvent::Collision, end, impactVelocity, seed, isWorldSpace);
        }

        if (isBranch) {
            return;
        }

        for (uint32_t branch = 0; branch < lightning.maxBranches; ++branch) {
            if (m_rng.Float01() >= lightning.branchProbability) {
                continue;
            }

            /// Ответвление уходит от основного луча в сторону, начинаясь не у самого источника
            const uint32_t pointIndex = 1 + m_rng.Next() % (segmentsCount - 1);
            SR_MATH_NS::FVector3 branchDirection = direction + RandomUnitVector() * 0.8f;
            const float_t branchDirectionLength = branchDirection.Length();
            branchDirection = branchDirectionLength > 1e-6f ? branchDirection / branchDirectionLength : direction;

            const float_t pointT = static_cast<float_t>(pointIndex) / static_cast<float_t>(segmentsCount);
            const float_t branchLength = hitDistance * SR_CLAMP(lightning.branchLength, 0.f, 1.f) * m_rng.Range(0.5f, 1.f);

            SpawnBolt(effect, context, points[pointIndex], branchDirection, branchLength,
                subdivisions > 1 ? subdivisions - 1 : 1, widthScale * 0.6f * (1.f - taper * pointT), cycle01,
                seed, branch + 1, pointIndex, subdivisions, wiggleAmplitude);
        }
    }

    void ParticleSimulation::RemoveDead(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        auto&& buffer = m_particles;
        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;

        for (uint32_t i = 0; i < buffer.count;) {
            if (buffer.ages[i] >= buffer.lifetimes[i]) {
                AddEvent(context, ParticleSubEmitterEvent::Death, i, isWorldSpace);
                buffer.Remove(i);
                continue;
            }

            ++i;
        }
    }

    bool ParticleSimulation::UpdateCollisions(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        SR_TRACY_ZONE;

        auto&& collision = effect.collision;
        auto&& buffer = m_particles;

        if (!collision.enabled || collision.planes.empty() || buffer.count == 0) {
            return false;
        }

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;

        BuildCollisionPlanes(effect, context);

        const float_t dampen = SR_CLAMP(collision.dampen, 0.f, 1.f);
        const float_t bounce = SR_MAX(collision.bounce, 0.f);
        const float_t lifetimeLoss = SR_CLAMP(collision.lifetimeLoss, 0.f, 1.f);
        const float_t radiusScale = SR_MAX(collision.radiusScale, 0.f);

        bool hasDead = false;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            auto&& position = buffer.positions[i];
            auto&& velocity = buffer.velocities[i];
            const float_t radius = buffer.sizes[i] * radiusScale;

            for (auto&& plane : m_collisionPlanes) {
                const SR_MATH_NS::FVector3 normal(plane.x, plane.y, plane.z);
                const float_t distance = normal.Dot(position) - plane.w - radius;

                if (distance >= 0.f) {
                    continue;
                }

                position = position - normal * distance;

                const float_t normalSpeed = normal.Dot(velocity);
                if (normalSpeed >= 0.f) {
                    continue;
                }

                const SR_MATH_NS::FVector3 normalVelocity = normal * normalSpeed;
                const SR_MATH_NS::FVector3 tangentVelocity = velocity - normalVelocity;
                velocity = tangentVelocity * (1.f - dampen) - normalVelocity * bounce;

                buffer.ages[i] += buffer.lifetimes[i] * lifetimeLoss;

                AddEvent(context, ParticleSubEmitterEvent::Collision, i, isWorldSpace);

                if (collision.minKillSpeed > 0.f && velocity.Length() < collision.minKillSpeed) {
                    buffer.ages[i] = buffer.lifetimes[i];
                }

                hasDead |= buffer.ages[i] >= buffer.lifetimes[i];
            }
        }

        return hasDead;
    }

    void ParticleSimulation::UpdateParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
        SR_TRACY_ZONE;

        auto&& buffer = m_particles;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            buffer.ages[i] += deltaTime;
        }

        RemoveDead(effect, context);

        if (buffer.count == 0) {
            return;
        }

        /// Сегменты молнии не интегрируются: смещение одного разорвало бы ломаную, двигаются только её точки
        if (effect.lightning.enabled) {
            UpdateLightning(effect, context, deltaTime);
            UpdateAppearance(effect, 0);
            return;
        }

        auto&& main = effect.main;
        const bool isWorldSpace = main.simulationSpace == ParticleSimulationSpace::World;

        /// Векторы модулей задаются в своём пространстве, а интегрирование идёт в пространстве симуляции
        const auto toSimulationSpace = [&](const SR_MATH_NS::FVector3& vector, ParticleSimulationSpace space) {
            if (space == main.simulationSpace) {
                return vector;
            }
            return TransformDirection(isWorldSpace ? context.emitterMatrix : context.emitterInverseMatrix, vector);
        };

        SR_MATH_NS::FVector3 gravity = context.gravity * main.gravityModifier;
        if (!isWorldSpace) {
            gravity = TransformDirection(context.emitterInverseMatrix, gravity);
        }

        auto&& force = effect.forceOverLifetime;
        auto&& velocityOverLifetime = effect.velocityOverLifetime;
        auto&& limitVelocity = effect.limitVelocityOverLifetime;
        auto&& noise = effect.noise;

        const uint32_t trailBit = 1U << static_cast<uint32_t>(ParticleSubEmitterEvent::Trail);
        const bool isTrailRequested = (context.eventsMask & trailBit) != 0 && context.trailSpacing > 0.f;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            const float_t t = buffer.ages[i] / buffer.lifetimes[i];
            const uint32_t seed = buffer.seeds[i];

            SR_MATH_NS::FVector3 acceleration = gravity;

            if (force.enabled) {
                const SR_MATH_NS::FVector3 localForce(
                    force.x.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::ForceX)),
                    force.y.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::ForceY)),
                    force.z.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::ForceZ))
                );
                acceleration += toSimulationSpace(localForce, force.space);
            }

            auto&& velocity = buffer.velocities[i];
            velocity += acceleration * deltaTime;

            if (limitVelocity.enabled) {
                const float_t limit = limitVelocity.speed.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::LimitVelocity));
                const float_t speed = velocity.Length();

                if (speed > limit && speed > 1e-6f) {
                    /// dampen задан как доля превышения, гасимая за кадр при 60 FPS: результат не зависит от частоты кадров
                    const float_t factor = 1.f - std::pow(1.f - SR_CLAMP(limitVelocity.dampen, 0.f, 1.f), deltaTime * 60.f);
                    const float_t newSpeed = speed - (speed - limit) * factor;
                    velocity = velocity * (newSpeed / speed);
                }

                const float_t drag = limitVelocity.drag.Evaluate(t, 0.f);
                if (drag > 0.f) {
                    velocity = velocity * SR_MAX(1.f - drag * deltaTime, 0.f);
                }
            }

            if (velocityOverLifetime.enabled) {
                const SR_MATH_NS::FVector3 animatedVelocity(
                    velocityOverLifetime.x.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::VelocityX)),
                    velocityOverLifetime.y.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::VelocityY)),
                    velocityOverLifetime.z.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::VelocityZ))
                );
                buffer.animatedVelocities[i] = toSimulationSpace(animatedVelocity, velocityOverLifetime.space);
                buffer.animatedVelocities[i] += GetOrbitalVelocity(effect, context, i, t, deltaTime);
            }
            else {
                buffer.animatedVelocities[i] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            }

            if (noise.enabled) {
                const float_t strength = noise.strength.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Noise));
                buffer.animatedVelocities[i] += SampleCurlNoise(noise, buffer.positions[i], m_noiseTime) * strength;
            }

            const SR_MATH_NS::FVector3 start = buffer.positions[i];
            buffer.positions[i] += (velocity + buffer.animatedVelocities[i]) * deltaTime;

            if (isTrailRequested) {
                AddTrailEvents(context, i, start, isWorldSpace);
            }
        }

        if (UpdateCollisions(effect, context)) {
            RemoveDead(effect, context);
        }

        if (effect.rotationOverLifetime.enabled) {
            auto&& angularVelocity = effect.rotationOverLifetime.angularVelocity;
            for (uint32_t i = 0; i < buffer.count; ++i) {
                const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                buffer.rotations[i] += angularVelocity.Evaluate(t, ParticleRandomFloat01(buffer.seeds[i], ParticleRandomStream::RotationSpeed)) * deltaTime;
            }
        }

        UpdateAppearance(effect, 0);
    }

    SR_MATH_NS::FVector3 ParticleSimulation::GetOrbitalVelocity(const ParticleEffect& effect, const ParticleSimulationContext& context,
        uint32_t index, float_t t, float_t deltaTime
    ) const {
        static constexpr float_t degreesToRadians = static_cast<float_t>(SR_PI / 180.0);

        auto&& velocityOverLifetime = effect.velocityOverLifetime;
        auto&& buffer = m_particles;

        const uint32_t seed = buffer.seeds[index];
        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;

        const SR_MATH_NS::FVector3 angularVelocity(
            velocityOverLifetime.orbitalX.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::OrbitalX)),
            velocityOverLifetime.orbitalY.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::OrbitalY)),
            velocityOverLifetime.orbitalZ.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::OrbitalZ))
        );
        const float_t radialSpeed = velocityOverLifetime.radial.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Radial));
        const float_t angularSpeed = angularVelocity.Length();

        SR_MATH_NS::FVector3 velocity(0.f, 0.f, 0.f);

        if (angularSpeed < 1e-4f && std::abs(radialSpeed) < 1e-6f) {
            return velocity;
        }

        SR_MATH_NS::FVector3 center = velocityOverLifetime.orbitalOffset;
        if (isWorldSpace) {
            center = TransformPosition(context.emitterMatrix, center);
        }

        const SR_MATH_NS::FVector3 offset = buffer.positions[index] - center;

        if (angularSpeed >= 1e-4f && deltaTime > 0.f) {
            SR_MATH_NS::FVector3 axis = angularVelocity / angularSpeed;

            /// Переводится только направление оси: масштаб объекта не должен менять угловую скорость
            if (velocityOverLifetime.space != effect.main.simulationSpace) {
                axis = TransformDirection(isWorldSpace ? context.emitterMatrix : context.emitterInverseMatrix, axis);
                const float_t axisLength = axis.Length();
                axis = axisLength > 1e-6f ? axis / axisLength : angularVelocity / angularSpeed;
            }

            const float_t angle = angularSpeed * degreesToRadians * deltaTime;
            const float_t cosAngle = std::cos(angle);
            const float_t sinAngle = std::sin(angle);
            const SR_MATH_NS::FVector3 rotated = offset * cosAngle + axis.Cross(offset) * sinAngle + axis * (axis.Dot(offset) * (1.f - cosAngle));

            /// Хорда поворота за шаг, а не касательная скорость: с ней частица остаётся на окружности, а не уходит по спирали наружу
            velocity = (rotated - offset) / deltaTime;
        }

        const float_t distance = offset.Length();
        if (distance > 1e-6f) {
            velocity += offset * (radialSpeed / distance);
        }

        return velocity;
    }

    void ParticleSimulation::UpdateAppearance(const ParticleEffect& effect, uint32_t first) {
        auto&& buffer = m_particles;

        const auto multiply = [](const SR_MATH_NS::FVector4& left, const SR_MATH_NS::FVector4& right) {
            return SR_MATH_NS::FVector4(left.x * right.x, left.y * right.y, left.z * right.z, left.w * right.w);
        };

        const auto speed01 = [&buffer](uint32_t index, const SR_MATH_NS::FVector2& range) {
            const float_t speed = (buffer.velocities[index] + buffer.animatedVelocities[index]).Length();
            const float_t span = range.y - range.x;
            if (std::abs(span) < 1e-6f) {
                return speed >= range.x ? 1.f : 0.f;
            }
            return SR_CLAMP((speed - range.x) / span, 0.f, 1.f);
        };

        auto&& colorOverLifetime = effect.colorOverLifetime;
        auto&& colorBySpeed = effect.colorBySpeed;

        if (colorOverLifetime.enabled || colorBySpeed.enabled) {
            for (uint32_t i = first; i < buffer.count; ++i) {
                const uint32_t seed = buffer.seeds[i];
                SR_MATH_NS::FVector4 color = buffer.startColors[i];

                if (colorOverLifetime.enabled) {
                    const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                    color = multiply(color, colorOverLifetime.color.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Color)));
                }

                if (colorBySpeed.enabled) {
                    color = multiply(color, colorBySpeed.color.Evaluate(speed01(i, colorBySpeed.speedRange), ParticleRandomFloat01(seed, ParticleRandomStream::ColorBySpeed)));
                }

                buffer.colors[i] = color;
            }
        }

        auto&& sizeOverLifetime = effect.sizeOverLifetime;
        auto&& sizeBySpeed = effect.sizeBySpeed;

        if (sizeOverLifetime.enabled || sizeBySpeed.enabled) {
            for (uint32_t i = first; i < buffer.count; ++i) {
                const uint32_t seed = buffer.seeds[i];
                float_t size = buffer.startSizes[i];

                if (sizeOverLifetime.enabled) {
                    const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                    size *= SR_MAX(sizeOverLifetime.size.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Size)), 0.f);
                }

                if (sizeBySpeed.enabled) {
                    size *= SR_MAX(sizeBySpeed.size.Evaluate(speed01(i, sizeBySpeed.speedRange), ParticleRandomFloat01(seed, ParticleRandomStream::SizeBySpeed)), 0.f);
                }

                buffer.sizes[i] = size;
            }
        }

        if (effect.textureSheetAnimation.enabled) {
            auto&& sheet = effect.textureSheetAnimation;
            const float_t framesCount = static_cast<float_t>(SR_MAX(sheet.tilesX, 1U) * SR_MAX(sheet.tilesY, 1U));
            const float_t cycles = SR_MAX(sheet.cycles, 0.f);

            for (uint32_t i = first; i < buffer.count; ++i) {
                const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                const uint32_t seed = buffer.seeds[i];

                float_t frame01 = sheet.startFrame.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::StartFrame));
                frame01 += sheet.frameOverTime.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Frame)) * cycles;

                /// Последний кадр одного цикла не должен сворачиваться в первый
                frame01 = frame01 >= 1.f && cycles <= 1.f ? 0.99999f : frame01 - std::floor(frame01);

                buffer.frames[i] = frame01 * framesCount;
            }
        }
    }

    SR_MATH_NS::FVector3 ParticleSimulation::RandomUnitVector() {
        const float_t z = m_rng.Range(-1.f, 1.f);
        const float_t angle = m_rng.Range(0.f, static_cast<float_t>(2.0 * SR_PI));
        const float_t radius = std::sqrt(SR_MAX(1.f - z * z, 0.f));
        return SR_MATH_NS::FVector3(radius * std::cos(angle), z, radius * std::sin(angle));
    }

    void ParticleSimulation::GenerateShapePoint(const ParticleShapeModule& shape, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& direction) {
        static constexpr float_t degreesToRadians = static_cast<float_t>(SR_PI / 180.0);

        const float_t thickness = SR_CLAMP(shape.radiusThickness, 0.f, 1.f);
        const float_t arc = SR_CLAMP(shape.arc, 0.f, 360.f) * degreesToRadians;

        switch (shape.shapeType) {
            case ParticleShapeType::Point: {
                position = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
                direction = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
                break;
            }
            case ParticleShapeType::Sphere:
            case ParticleShapeType::Hemisphere: {
                direction = RandomUnitVector();
                if (shape.shapeType == ParticleShapeType::Hemisphere) {
                    direction.y = std::abs(direction.y);
                }
                /// Равномерно по объёму шарового слоя от (1 - thickness) * radius до radius
                const float_t inner = 1.f - thickness;
                const float_t radius01 = std::cbrt(inner * inner * inner + (1.f - inner * inner * inner) * m_rng.Float01());
                position = direction * (shape.radius * radius01);
                break;
            }
            case ParticleShapeType::Cone:
            case ParticleShapeType::Circle: {
                const float_t angle = arc * m_rng.Float01();
                const float_t inner = 1.f - thickness;
                const float_t radius01 = std::sqrt(inner * inner + (1.f - inner * inner) * m_rng.Float01());
                const float_t cosAngle = std::cos(angle);
                const float_t sinAngle = std::sin(angle);

                position = SR_MATH_NS::FVector3(cosAngle, 0.f, sinAngle) * (shape.radius * radius01);

                if (shape.shapeType == ParticleShapeType::Circle) {
                    direction = SR_MATH_NS::FVector3(cosAngle, 0.f, sinAngle);
                }
                else {
                    /// Наклон растёт к краю основания, как у лучей из вершины конуса
                    const float_t tilt = SR_CLAMP(shape.angle, 0.f, 90.f) * degreesToRadians * radius01;
                    direction = SR_MATH_NS::FVector3(std::sin(tilt) * cosAngle, std::cos(tilt), std::sin(tilt) * sinAngle);
                }
                break;
            }
            case ParticleShapeType::Box: {
                position = SR_MATH_NS::FVector3(
                    m_rng.Range(-0.5f, 0.5f) * shape.boxSize.x,
                    m_rng.Range(-0.5f, 0.5f) * shape.boxSize.y,
                    m_rng.Range(-0.5f, 0.5f) * shape.boxSize.z
                );
                direction = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
                break;
            }
            case ParticleShapeType::Edge: {
                position = SR_MATH_NS::FVector3(m_rng.Range(-1.f, 1.f) * shape.radius, 0.f, 0.f);
                direction = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
                break;
            }
            case ParticleShapeType::Rectangle: {
                position = SR_MATH_NS::FVector3(
                    m_rng.Range(-0.5f, 0.5f) * shape.boxSize.x,
                    0.f,
                    m_rng.Range(-0.5f, 0.5f) * shape.boxSize.z
                );
                direction = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
                break;
            }
            default:
                break;
        }

        if (shape.sphericalizeDirection > 0.f) {
            const float_t length = position.Length();
            if (length > 1e-6f) {
                direction = direction + (position / length - direction) * SR_CLAMP(shape.sphericalizeDirection, 0.f, 1.f);
            }
        }

        if (shape.randomizeDirection > 0.f) {
            direction = direction + (RandomUnitVector() - direction) * SR_CLAMP(shape.randomizeDirection, 0.f, 1.f);
        }
    }
}
