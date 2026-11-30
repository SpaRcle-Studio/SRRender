//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Particles/ParticleSimulation.h>

#include <Utils/Common/Numeric.h>

namespace SR_GRAPH_NS {
    void ParticleBuffer::Reserve(uint32_t capacity) {
        SR_TRACY_ZONE;

        count = SR_MIN(count, capacity);

        positions.resize(capacity);
        velocities.resize(capacity);
        animatedVelocities.resize(capacity);
        startColors.resize(capacity);
        colors.resize(capacity);
        ages.resize(capacity);
        lifetimes.resize(capacity);
        startSizes.resize(capacity);
        sizes.resize(capacity);
        rotations.resize(capacity);
        frames.resize(capacity);
        seeds.resize(capacity);
    }

    void ParticleBuffer::Remove(uint32_t index) noexcept {
        const uint32_t last = count - 1;

        if (index != last) {
            positions[index] = positions[last];
            velocities[index] = velocities[last];
            animatedVelocities[index] = animatedVelocities[last];
            startColors[index] = startColors[last];
            colors[index] = colors[last];
            ages[index] = ages[last];
            lifetimes[index] = lifetimes[last];
            startSizes[index] = startSizes[last];
            sizes[index] = sizes[last];
            rotations[index] = rotations[last];
            frames[index] = frames[last];
            seeds[index] = seeds[last];
        }

        --count;
    }

    void ParticleBuffer::Translate(const SR_MATH_NS::FVector3& offset) noexcept {
        for (uint32_t i = 0; i < count; ++i) {
            positions[i] += offset;
        }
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
    }

    void ParticleSimulation::Translate(const SR_MATH_NS::FVector3& offset) noexcept {
        m_particles.Translate(offset);
        m_lastEmitterPosition += offset;
    }

    void ParticleSimulation::Simulate(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        SR_TRACY_ZONE;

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

    void ParticleSimulation::Step(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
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

        if (!m_isEmitting) {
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

    void ParticleSimulation::SpawnParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t count, float_t cycle01) {
        SR_TRACY_ZONE;

        auto&& main = effect.main;
        auto&& shape = effect.shape;
        auto&& buffer = m_particles;

        const bool isWorldSpace = main.simulationSpace == ParticleSimulationSpace::World;
        const auto shapeRotation = SR_MATH_NS::Matrix4x4::FromEulers(shape.rotation);

        const auto toVector3 = [](const SR_MATH_NS::FVector4& vector) {
            return SR_MATH_NS::FVector3(vector.x, vector.y, vector.z);
        };

        const uint32_t available = buffer.GetCapacity() - buffer.count;
        count = SR_MIN(count, available);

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
                if (m_hasLastEmitterPosition) {
                    position += (m_lastEmitterPosition - context.emitterPosition) * m_rng.Float01();
                }
            }

            const float_t directionLength = direction.Length();
            direction = directionLength > 1e-6f ? direction / directionLength : SR_MATH_NS::FVector3(0.f, 1.f, 0.f);

            const uint32_t seed = m_rng.Next();
            const uint32_t index = buffer.count++;

            const float_t startSpeed = main.startSpeed.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSpeed));
            const float_t lifetime = main.startLifetime.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartLifetime));
            const float_t startSize = main.startSize.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSize));

            buffer.positions[index] = position;
            buffer.velocities[index] = direction * startSpeed;
            buffer.animatedVelocities[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.ages[index] = 0.f;
            buffer.lifetimes[index] = SR_MAX(lifetime, 0.001f);
            buffer.startSizes[index] = SR_MAX(startSize, 0.f);
            buffer.sizes[index] = buffer.startSizes[index];
            buffer.rotations[index] = main.startRotation.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartRotation));
            buffer.startColors[index] = main.startColor.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartColor));
            buffer.colors[index] = buffer.startColors[index];
            buffer.frames[index] = 0.f;
            buffer.seeds[index] = seed;
        }

        /// Иначе до следующего шага частица видна со стартовыми размером и цветом, без модулей по времени жизни
        UpdateAppearance(effect, first);
    }

    void ParticleSimulation::UpdateParticles(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
        SR_TRACY_ZONE;

        auto&& buffer = m_particles;

        for (uint32_t i = 0; i < buffer.count;) {
            buffer.ages[i] += deltaTime;

            if (buffer.ages[i] >= buffer.lifetimes[i]) {
                buffer.Remove(i);
                continue;
            }

            ++i;
        }

        if (buffer.count == 0) {
            return;
        }

        auto&& main = effect.main;
        const bool isWorldSpace = main.simulationSpace == ParticleSimulationSpace::World;

        const auto transformDirection = [](const SR_MATH_NS::Matrix4x4& matrix, const SR_MATH_NS::FVector3& direction) {
            const auto origin = matrix.TransformPoint(SR_MATH_NS::FVector3(0.f, 0.f, 0.f));
            const auto point = matrix.TransformPoint(direction);
            return SR_MATH_NS::FVector3(point.x - origin.x, point.y - origin.y, point.z - origin.z);
        };

        /// Векторы модулей задаются в своём пространстве, а интегрирование идёт в пространстве симуляции
        const auto toSimulationSpace = [&](const SR_MATH_NS::FVector3& vector, ParticleSimulationSpace space) {
            if (space == main.simulationSpace) {
                return vector;
            }
            return transformDirection(isWorldSpace ? context.emitterMatrix : context.emitterInverseMatrix, vector);
        };

        SR_MATH_NS::FVector3 gravity = context.gravity * main.gravityModifier;
        if (!isWorldSpace) {
            gravity = transformDirection(context.emitterInverseMatrix, gravity);
        }

        auto&& force = effect.forceOverLifetime;
        auto&& velocityOverLifetime = effect.velocityOverLifetime;
        auto&& limitVelocity = effect.limitVelocityOverLifetime;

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
            }
            else {
                buffer.animatedVelocities[i] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            }

            buffer.positions[i] += (velocity + buffer.animatedVelocities[i]) * deltaTime;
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

    void ParticleSimulation::UpdateAppearance(const ParticleEffect& effect, uint32_t first) {
        auto&& buffer = m_particles;

        if (effect.colorOverLifetime.enabled) {
            auto&& color = effect.colorOverLifetime.color;
            for (uint32_t i = first; i < buffer.count; ++i) {
                const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                const auto multiplier = color.Evaluate(t, ParticleRandomFloat01(buffer.seeds[i], ParticleRandomStream::Color));
                auto&& startColor = buffer.startColors[i];
                buffer.colors[i] = SR_MATH_NS::FVector4(
                    startColor.x * multiplier.x, startColor.y * multiplier.y,
                    startColor.z * multiplier.z, startColor.w * multiplier.w
                );
            }
        }

        if (effect.sizeOverLifetime.enabled) {
            auto&& size = effect.sizeOverLifetime.size;
            for (uint32_t i = first; i < buffer.count; ++i) {
                const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                buffer.sizes[i] = buffer.startSizes[i] * SR_MAX(size.Evaluate(t, ParticleRandomFloat01(buffer.seeds[i], ParticleRandomStream::Size)), 0.f);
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
