//
// Created by Monika on 30.11.2026.
//

#include <Graphics/Particles/ParticleSimulation.h>

#include <Utils/Common/Numeric.h>
#include <Utils/Math/Noise.h>
#include <Utils/Types/RawMesh.h>

namespace SR_GRAPH_NS {
    static std::atomic<ParticleWorldCollider*> ParticleWorldColliderInstance = nullptr;

    void ParticleWorldCollider::SetInstance(ParticleWorldCollider* pCollider) noexcept {
        ParticleWorldColliderInstance.store(pCollider);
    }

    ParticleWorldCollider* ParticleWorldCollider::GetInstance() noexcept {
        return ParticleWorldColliderInstance.load();
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void ParticleBuffer::Reserve(uint32_t capacity) {
        SR_TRACY_ZONE;

        count = SR_MIN(count, capacity);

        positions.resize(capacity);
        velocities.resize(capacity);
        animatedVelocities.resize(capacity);
        displacements.resize(capacity);
        jitterKeys.resize(capacity);
        jitterWeights.resize(capacity);
        flags.resize(capacity);
        impactNormals.resize(capacity);
        trailDistances.resize(capacity);
        collisionStarts.resize(capacity);
        startColors.resize(capacity);
        colors.resize(capacity);
        ages.resize(capacity);
        lifetimes.resize(capacity);
        startSizes.resize(capacity);
        sizes.resize(capacity);
        startSizesYZ.resize(capacity);
        sizesYZ.resize(capacity);
        rotations.resize(capacity);
        rotationsXZ.resize(capacity);
        frames.resize(capacity);
        seeds.resize(capacity);
        ribbonIds.resize(capacity);
        births.resize(capacity);

        if (IsPreviousStateEnabled()) {
            previousTransforms.resize(capacity);
            previousRotationsXZ.resize(capacity);
            previousBirths.resize(capacity, SR_UINT32_MAX);
        }
    }

    void ParticleBuffer::SetPreviousStateEnabled(bool enabled) {
        if (enabled == IsPreviousStateEnabled()) {
            return;
        }

        if (!enabled) {
            previousTransforms.clear();
            previousRotationsXZ.clear();
            previousBirths.clear();
            return;
        }

        /// Номер рождения, которого нет ни у одной частицы: первая запись каждой частицы - без истории
        const uint32_t capacity = GetCapacity();
        previousTransforms.resize(capacity);
        previousRotationsXZ.resize(capacity);
        previousBirths.resize(capacity, SR_UINT32_MAX);
    }

    void ParticleBuffer::Remove(uint32_t index) noexcept {
        const uint32_t last = count - 1;

        if (index != last) {
            positions[index] = positions[last];
            velocities[index] = velocities[last];
            animatedVelocities[index] = animatedVelocities[last];
            displacements[index] = displacements[last];
            jitterKeys[index] = jitterKeys[last];
            jitterWeights[index] = jitterWeights[last];
            flags[index] = flags[last];
            impactNormals[index] = impactNormals[last];
            trailDistances[index] = trailDistances[last];
            collisionStarts[index] = collisionStarts[last];
            startColors[index] = startColors[last];
            colors[index] = colors[last];
            ages[index] = ages[last];
            lifetimes[index] = lifetimes[last];
            startSizes[index] = startSizes[last];
            sizes[index] = sizes[last];
            startSizesYZ[index] = startSizesYZ[last];
            sizesYZ[index] = sizesYZ[last];
            rotations[index] = rotations[last];
            rotationsXZ[index] = rotationsXZ[last];
            frames[index] = frames[last];
            seeds[index] = seeds[last];
            ribbonIds[index] = ribbonIds[last];
            births[index] = births[last];

            if (IsPreviousStateEnabled()) {
                previousTransforms[index] = previousTransforms[last];
                previousRotationsXZ[index] = previousRotationsXZ[last];
                previousBirths[index] = previousBirths[last];
            }
        }

        --count;
    }

    void ParticleBuffer::Translate(const SR_MATH_NS::FVector3& offset) noexcept {
        const bool hasPreviousState = IsPreviousStateEnabled();
        for (uint32_t i = 0; i < count; ++i) {
            positions[i] += offset;
            collisionStarts[i] += offset;

            if (hasPreviousState) {
                previousTransforms[i] = previousTransforms[i] + SR_MATH_NS::FVector4(offset.x, offset.y, offset.z, 0.f);
            }
        }
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void ParticleEventBuffer::Clear() noexcept {
        positions.clear();
        velocities.clear();
        sources.clear();
        attributes.clear();
    }

    void ParticleEventBuffer::Add(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t source, const ParticleEventAttributes& eventAttributes) {
        if (positions.size() >= MaxEvents) {
            return;
        }

        positions.emplace_back(position);
        velocities.emplace_back(velocity);
        sources.emplace_back(source);
        attributes.emplace_back(eventAttributes);
    }

    /// ----------------------------------------------------------------------------------------------------------------

    void ParticleMeshShape::Clear() {
        m_positions.clear();
        m_normals.clear();
        m_triangles.clear();
        m_cumulativeAreas.clear();
        m_pSource = nullptr;
        m_sourceMeshId = -1;
        m_sourceVerticesCount = 0;
    }

    bool ParticleMeshShape::IsBuiltFrom(const SR_HTYPES_NS::IRawMeshHolder& holder) const noexcept {
        if (!holder.IsValidMeshId()) {
            return m_pSource == nullptr;
        }

        auto&& pRawMesh = holder.GetRawMesh();

        /// Перезагруженный файл остаётся тем же ресурсом: изменение видно по числу вершин
        return m_pSource == pRawMesh.Get()
            && m_sourceMeshId == holder.GetMeshId()
            && m_sourceVerticesCount == pRawMesh->GetVerticesCount(static_cast<uint32_t>(holder.GetMeshId()));
    }

    void ParticleMeshShape::Build(const SR_HTYPES_NS::IRawMeshHolder& holder) {
        SR_TRACY_ZONE;

        Clear();

        if (!holder.IsValidMeshId()) {
            return;
        }

        static const auto layout = SR_UTILS_NS::VertexLayoutDescription()
            .AddAttribute(SR_UTILS_NS::VertexAttribute::Position, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
            .AddAttribute(SR_UTILS_NS::VertexAttribute::Normal, SR_UTILS_NS::VertexAttributeFormat::Float32, 3);

        auto&& pPositionAttribute = layout.Find(SR_UTILS_NS::VertexAttribute::Position);
        auto&& pNormalAttribute = layout.Find(SR_UTILS_NS::VertexAttribute::Normal);
        const uint64_t stride = layout.GetStride();

        auto&& vertexBuffer = holder.GetVertexBuffer(layout);
        if (!pPositionAttribute || !pNormalAttribute || stride == 0 || vertexBuffer.GetDataSize() < stride) {
            return;
        }

        const uint64_t verticesCount = vertexBuffer.GetDataSize() / stride;
        auto&& pData = static_cast<const uint8_t*>(vertexBuffer.GetRawData());

        const auto readVector = [pData, stride](uint64_t vertex, uint64_t offset) {
            std::array<float_t, 3> values = { };
            memcpy(values.data(), pData + vertex * stride + offset, sizeof(values));
            return SR_MATH_NS::FVector3(values[0], values[1], values[2]);
        };

        m_positions.resize(verticesCount);
        m_normals.resize(verticesCount);

        for (uint64_t vertex = 0; vertex < verticesCount; ++vertex) {
            m_positions[vertex] = readVector(vertex, pPositionAttribute->offset);

            const SR_MATH_NS::FVector3 normal = readVector(vertex, pNormalAttribute->offset);
            const float_t length = normal.Length();
            m_normals[vertex] = length > 1e-6f ? normal / length : SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
        }

        auto&& pRawMesh = holder.GetRawMesh();
        auto&& indices = pRawMesh->GetIndices(static_cast<uint32_t>(holder.GetMeshId()));
        const uint64_t indicesCount = indices.size() - indices.size() % 3;

        m_triangles.reserve(indicesCount);
        m_cumulativeAreas.reserve(indicesCount / 3);

        float_t totalArea = 0.f;

        for (uint64_t i = 0; i < indicesCount; i += 3) {
            const uint32_t a = indices.data()[i];
            const uint32_t b = indices.data()[i + 1];
            const uint32_t c = indices.data()[i + 2];

            if (a >= verticesCount || b >= verticesCount || c >= verticesCount) {
                continue;
            }

            const SR_MATH_NS::FVector3 edgeA = m_positions[b] - m_positions[a];
            const SR_MATH_NS::FVector3 edgeB = m_positions[c] - m_positions[a];
            const float_t area = edgeA.Cross(edgeB).Length() * 0.5f;

            /// Вырожденные треугольники не участвуют в выборке поверхности
            if (area <= 0.f) {
                continue;
            }

            totalArea += area;

            m_triangles.emplace_back(a);
            m_triangles.emplace_back(b);
            m_triangles.emplace_back(c);
            m_cumulativeAreas.emplace_back(totalArea);
        }

        m_pSource = pRawMesh.Get();
        m_sourceMeshId = holder.GetMeshId();
        m_sourceVerticesCount = pRawMesh->GetVerticesCount(static_cast<uint32_t>(holder.GetMeshId()));
    }

    uint32_t ParticleMeshShape::PickTriangle(ParticleRng& rng) const {
        const float_t target = rng.Float01() * m_cumulativeAreas.back();

        const float_t* pBegin = m_cumulativeAreas.data();
        const float_t* pEnd = pBegin + m_cumulativeAreas.size();
        const float_t* pFound = std::upper_bound(pBegin, pEnd, target);

        const auto triangle = static_cast<uint32_t>(pFound - pBegin);
        return SR_MIN(triangle, static_cast<uint32_t>(m_cumulativeAreas.size() - 1));
    }

    void ParticleMeshShape::Sample(ParticleMeshShapeMode mode, ParticleRng& rng, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& normal) const {
        if (m_positions.empty()) {
            position = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            normal = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
            return;
        }

        if (mode == ParticleMeshShapeMode::Vertex || m_triangles.empty()) {
            const uint32_t vertex = rng.Next() % static_cast<uint32_t>(m_positions.size());
            position = m_positions[vertex];
            normal = m_normals[vertex];
            return;
        }

        const uint32_t first = PickTriangle(rng) * 3;

        if (mode == ParticleMeshShapeMode::Edge) {
            const uint32_t edge = rng.Next() % 3;
            const uint32_t from = m_triangles[first + edge];
            const uint32_t to = m_triangles[first + (edge + 1) % 3];
            const float_t factor = rng.Float01();

            position = m_positions[from] + (m_positions[to] - m_positions[from]) * factor;
            normal = m_normals[from] + (m_normals[to] - m_normals[from]) * factor;
        }
        else {
            /// Равномерная точка треугольника по барицентрическим координатам
            const float_t root = std::sqrt(rng.Float01());
            const float_t blend = rng.Float01();
            const float_t weightA = 1.f - root;
            const float_t weightB = root * (1.f - blend);
            const float_t weightC = root * blend;

            const uint32_t a = m_triangles[first];
            const uint32_t b = m_triangles[first + 1];
            const uint32_t c = m_triangles[first + 2];

            position = m_positions[a] * weightA + m_positions[b] * weightB + m_positions[c] * weightC;
            normal = m_normals[a] * weightA + m_normals[b] * weightB + m_normals[c] * weightC;
        }

        const float_t length = normal.Length();
        normal = length > 1e-6f ? normal / length : SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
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
        ClearManualEvents();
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

    void ParticleSimulation::AddManualEvent(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t index) {
        auto&& buffer = m_particles;
        if (index >= buffer.count) {
            return;
        }

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;
        const auto velocity = buffer.velocities[index] + buffer.animatedVelocities[index];

        WriteEvent(m_manualEvents, context, buffer.positions[index], velocity, buffer.seeds[index], index, isWorldSpace);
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
            case ParticleSubEmitterEvent::Manual:
                return m_manualEvents;
            default:
                return m_emptyEvents;
        }
    }

    void ParticleSimulation::AddEvent(const ParticleSimulationContext& context, ParticleSubEmitterEvent event, uint32_t index, bool isWorldSpace) {
        if ((context.eventsMask & (1U << static_cast<uint32_t>(event))) == 0) {
            return;
        }

        const auto velocity = m_particles.velocities[index] + m_particles.animatedVelocities[index];
        AddEventAt(context, event, m_particles.positions[index], velocity, m_particles.seeds[index], index, isWorldSpace);
    }

    void ParticleSimulation::AddEventAt(const ParticleSimulationContext& context, ParticleSubEmitterEvent event, const SR_MATH_NS::FVector3& position,
        const SR_MATH_NS::FVector3& velocity, uint32_t source, uint32_t index, bool isWorldSpace
    ) {
        if ((context.eventsMask & (1U << static_cast<uint32_t>(event))) == 0) {
            return;
        }

        WriteEvent(GetEventBuffer(event), context, position, velocity, source, index, isWorldSpace);
    }

    void ParticleSimulation::WriteEvent(ParticleEventBuffer& events, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& position,
        const SR_MATH_NS::FVector3& velocity, uint32_t source, uint32_t index, bool isWorldSpace
    ) const {
        auto&& buffer = m_particles;

        /// Событие без частицы-источника (начало цепочки) передаёт нейтральные свойства
        ParticleEventAttributes attributes;
        if (index < buffer.count) {
            attributes.color = buffer.colors[index];
            attributes.size = buffer.sizes[index];
            attributes.rotation = buffer.rotations[index];
            attributes.lifetime01 = SR_CLAMP(1.f - buffer.ages[index] / buffer.lifetimes[index], 0.f, 1.f);
        }

        if (isWorldSpace) {
            events.Add(position, velocity, source, attributes);
        }
        else {
            events.Add(TransformPosition(context.emitterMatrix, position), TransformDirection(context.emitterMatrix, velocity), source, attributes);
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
            AddEventAt(context, ParticleSubEmitterEvent::Trail, start + direction * offset, velocity, buffer.seeds[index], index, isWorldSpace);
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

        for (uint32_t i = 0; i < buffer.count; ++i) {
            auto&& position = buffer.positions[i];

            minimum.x = SR_MIN(minimum.x, position.x);
            minimum.y = SR_MIN(minimum.y, position.y);
            minimum.z = SR_MIN(minimum.z, position.z);

            maximum.x = SR_MAX(maximum.x, position.x);
            maximum.y = SR_MAX(maximum.y, position.y);
            maximum.z = SR_MAX(maximum.z, position.z);

            maxSize = SR_MAX(maxSize, buffer.sizes[i]);
            maxSize = SR_MAX(maxSize, buffer.sizesYZ[i].x);
            maxSize = SR_MAX(maxSize, buffer.sizesYZ[i].y);
        }

        /// Полный размер, а не половина: повёрнутый и вытянутый квад выходит за радиус
        const SR_MATH_NS::FVector3 margin(maxSize, maxSize, maxSize);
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

    float_t ParticleSimulation::GetRotationSign(const ParticleEffect& effect, uint32_t seed) {
        const float_t flip = effect.main.flipRotation;
        return flip > 0.f && ParticleRandomFloat01(seed, ParticleRandomStream::FlipRotation) < flip ? -1.f : 1.f;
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
            m_rateAccumulator += SR_MAX(rate, 0.f) * context.emissionScale * deltaTime;

            if (m_hasLastEmitterPosition) {
                const float_t distance = (context.emitterPosition - m_lastEmitterPosition).Length();
                const float_t distanceRate = emission.rateOverDistance.Evaluate(cycle01, m_rng.Float01());
                m_distanceAccumulator += SR_MAX(distanceRate, 0.f) * context.emissionScale * distance;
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

    uint32_t ParticleSimulation::AllocateParticle(const ParticleEffect& effect) {
        auto&& buffer = m_particles;

        if (buffer.count < buffer.GetCapacity()) {
            return buffer.count++;
        }

        if (effect.main.ringBufferMode == ParticleRingBufferMode::Disabled || buffer.count == 0) {
            return SR_UINT32_MAX;
        }

        uint32_t oldest = 0;
        for (uint32_t i = 1; i < buffer.count; ++i) {
            if (buffer.births[i] < buffer.births[oldest]) {
                oldest = i;
            }
        }

        return oldest;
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

        /// В локальном пространстве частицы и так движутся вместе с эмиттером
        auto&& inheritVelocity = effect.inheritVelocity;
        const bool isInheritInitial = inheritVelocity.enabled && isWorldSpace && inheritVelocity.mode == ParticleInheritVelocityMode::Initial;

        const auto toVector3 = [](const SR_MATH_NS::FVector4& vector) {
            return SR_MATH_NS::FVector3(vector.x, vector.y, vector.z);
        };

        const auto multiply = [](const SR_MATH_NS::FVector4& left, const SR_MATH_NS::FVector4& right) {
            return SR_MATH_NS::FVector4(left.x * right.x, left.y * right.y, left.z * right.z, left.w * right.w);
        };

        auto&& chain = effect.chain;

        /// Цепочка занимает много частиц и сама проверяет, сколько точек поместится
        if (chain.enabled) {
            BuildCollisionPlanes(effect, context);
        }
        else if (main.ringBufferMode == ParticleRingBufferMode::Disabled) {
            const uint32_t available = buffer.GetCapacity() - buffer.count;
            count = SR_MIN(count, available);
        }
        else {
            count = SR_MIN(count, buffer.GetCapacity());
        }

        /// В кольцевом буфере новые частицы занимают места старых, и первая изменённая может стоять раньше конца
        uint32_t firstChanged = buffer.count;

        for (uint32_t i = 0; i < count; ++i) {
            SR_MATH_NS::FVector3 position(0.f, 0.f, 0.f);
            SR_MATH_NS::FVector3 direction(0.f, 1.f, 0.f);

            if (shape.enabled) {
                GenerateShapePoint(shape, context.pMeshShape, position, direction);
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

            if (chain.enabled) {
                /// Одно событие рождения на цепочку, в её начале: по нему дочерний эмиттер даёт вспышку у источника
                AddEventAt(context, ParticleSubEmitterEvent::Birth, position, SR_MATH_NS::FVector3(0.f, 0.f, 0.f), 0, SR_UINT32_MAX, isWorldSpace);

                const float_t length = chain.length.Evaluate(cycle01, m_rng.Float01());
                SpawnChain(effect, context, position, direction, inheritedVelocity, length, chain.subdivisions, 1.f, cycle01, m_rng.Next(), 0, 0, 0.f);
                continue;
            }

            const uint32_t seed = m_rng.Next();
            const uint32_t index = AllocateParticle(effect);

            if (index == SR_UINT32_MAX) {
                break;
            }

            firstChanged = SR_MIN(firstChanged, index);

            const float_t startSpeed = main.startSpeed.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSpeed));
            float_t lifetime = main.startLifetime.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartLifetime));
            float_t startSize = main.startSize.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSize));
            SR_MATH_NS::FVector2 startSizeYZ(startSize, startSize);

            if (main.startSize3D) {
                startSizeYZ = SR_MATH_NS::FVector2(
                    main.startSizeY.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSizeY)),
                    main.startSizeZ.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSizeZ))
                );
            }

            const float_t rotationSign = GetRotationSign(effect, seed);
            float_t rotation = main.startRotation.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartRotation)) * rotationSign;
            SR_MATH_NS::FVector2 rotationXZ(0.f, 0.f);

            if (main.startRotation3D) {
                rotationXZ = SR_MATH_NS::FVector2(
                    main.startRotationX.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartRotationX)),
                    main.startRotationZ.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartRotationZ))
                ) * rotationSign;
            }

            SR_MATH_NS::FVector4 color = main.startColor.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartColor));
            SR_MATH_NS::FVector3 velocity = direction * startSpeed + inheritedVelocity;

            if (isInheritInitial) {
                velocity += context.emitterVelocity * inheritVelocity.multiplier.Evaluate(0.f, ParticleRandomFloat01(seed, ParticleRandomStream::InheritVelocity));
            }

            if (pOrigin) {
                auto&& attributes = pOrigin->attributes;

                if (pOrigin->inheritColor) {
                    color = multiply(color, attributes.color);
                }

                if (pOrigin->inheritSize) {
                    startSize *= attributes.size;
                    startSizeYZ *= attributes.size;
                }

                if (pOrigin->inheritRotation) {
                    rotation += attributes.rotation;
                }

                if (pOrigin->inheritLifetime) {
                    lifetime *= attributes.lifetime01;
                }
            }

            buffer.positions[index] = position;
            buffer.collisionStarts[index] = position;
            buffer.velocities[index] = velocity;
            buffer.animatedVelocities[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.displacements[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.jitterKeys[index] = seed;
            buffer.jitterWeights[index] = 1.f;
            buffer.flags[index] = 0;
            buffer.impactNormals[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.trailDistances[index] = 0.f;
            buffer.ages[index] = 0.f;
            buffer.lifetimes[index] = SR_MAX(lifetime, 0.001f);
            buffer.startSizes[index] = SR_MAX(startSize, 0.f);
            buffer.sizes[index] = buffer.startSizes[index];
            buffer.startSizesYZ[index] = SR_MATH_NS::FVector2(SR_MAX(startSizeYZ.x, 0.f), SR_MAX(startSizeYZ.y, 0.f));
            buffer.sizesYZ[index] = buffer.startSizesYZ[index];
            buffer.rotations[index] = rotation;
            buffer.rotationsXZ[index] = rotationXZ;
            buffer.startColors[index] = color;
            buffer.colors[index] = color;
            buffer.frames[index] = 0.f;
            buffer.seeds[index] = seed;
            buffer.births[index] = m_birthCounter++;
            buffer.ribbonIds[index] = pOrigin ? pOrigin->ribbonId : buffer.births[index] % ribbonCount;

            AddEvent(context, ParticleSubEmitterEvent::Birth, index, isWorldSpace);
        }

        /// Иначе до следующего шага частица видна со стартовыми размером и цветом, без модулей по времени жизни
        UpdateAppearance(effect, firstChanged);
    }

    void ParticleSimulation::UpdateChainImpacts(const ParticleEffect& effect, const ParticleSimulationContext& context, float_t deltaTime) {
        auto&& chain = effect.chain;
        auto&& buffer = m_particles;

        /// Касание поверхности порождает события удара всю жизнь цепочки: искры сыплются, пока дуга держится
        const float_t impactChance = SR_MAX(chain.impactEventRate, 0.f) * deltaTime;
        if (!chain.enabled || impactChance <= 0.f || buffer.count == 0) {
            return;
        }

        SR_TRACY_ZONE;

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            if ((buffer.flags[i] & ParticleChainImpactFlag) == 0 || m_rng.Float01() >= impactChance) {
                continue;
            }

            /// Смещение Jitter не учитывается: точка удара остаётся на поверхности
            const SR_MATH_NS::FVector3 position = buffer.positions[i] - buffer.displacements[i];
            AddEventAt(context, ParticleSubEmitterEvent::Collision, position, buffer.impactNormals[i] * chain.impactSpeed, buffer.seeds[i], i, isWorldSpace);
        }
    }

    void ParticleSimulation::RemoveDisplacements() {
        if (!m_hasDisplacements) {
            return;
        }

        auto&& buffer = m_particles;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            buffer.positions[i] -= buffer.displacements[i];
            buffer.displacements[i] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        }

        m_hasDisplacements = false;
    }

    void ParticleSimulation::ApplyJitter(const ParticleEffect& effect) {
        auto&& jitter = effect.jitter;
        if (!jitter.enabled) {
            return;
        }

        SR_TRACY_ZONE;

        auto&& buffer = m_particles;
        const float_t frequency = SR_MAX(jitter.frequency, 0.1f);

        for (uint32_t i = 0; i < buffer.count; ++i) {
            const float_t t = buffer.ages[i] / buffer.lifetimes[i];
            const float_t amplitude = jitter.amplitude.Evaluate(t, ParticleRandomFloat01(buffer.seeds[i], ParticleRandomStream::Jitter));

            /// Фаза от возраста: у точек, рождённых вместе (начало ответвления и точка крепления), она совпадает
            const SR_MATH_NS::FVector3 displacement = GetJitterOffset(buffer.jitterKeys[i], buffer.ages[i] * frequency) * (amplitude * buffer.jitterWeights[i]);

            buffer.displacements[i] = displacement;
            buffer.positions[i] += displacement;
        }

        m_hasDisplacements = true;
    }

    uint32_t ParticleSimulation::GetChainPointKey(uint32_t seed, uint32_t branchId, uint32_t pointIndex) {
        return ParticleRandom::Hash(seed ^ (branchId * 0x85EBCA6BU) ^ (pointIndex * 0x9E3779B9U));
    }

    SR_MATH_NS::FVector3 ParticleSimulation::GetJitterOffset(uint32_t key, float_t phase) {
        const auto sample = [key](uint32_t frame) {
            const uint32_t frameKey = ParticleRandom::Hash(key + frame * 0x85EBCA6BU);
            return SR_MATH_NS::FVector3(
                ParticleRandom::Float01(frameKey, 1) * 2.f - 1.f,
                ParticleRandom::Float01(frameKey, 2) * 2.f - 1.f,
                ParticleRandom::Float01(frameKey, 3) * 2.f - 1.f
            );
        };

        const float_t frameFloor = std::floor(phase);
        const auto frame = static_cast<uint32_t>(frameFloor);
        const float_t blend = phase - frameFloor;
        const float_t smoothBlend = blend * blend * (3.f - 2.f * blend);

        const auto from = sample(frame);
        const auto to = sample(frame + 1);

        return from + (to - from) * smoothBlend;
    }

    void ParticleSimulation::BuildCollisionPlanes(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        auto&& collision = effect.collision;

        m_collisionPlanes.clear();

        if (!collision.enabled || collision.type != ParticleCollisionType::Planes) {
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

    bool ParticleSimulation::RaycastWorld(const ParticleEffect& effect, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& start,
        const SR_MATH_NS::FVector3& direction, float_t length, float_t& hitDistance, SR_MATH_NS::FVector3& hitNormal
    ) const {
        auto&& pCollider = ParticleWorldCollider::GetInstance();
        if (!pCollider || length <= 0.f) {
            return false;
        }

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;

        const SR_MATH_NS::FVector3 worldStart = isWorldSpace ? start : TransformPosition(context.emitterMatrix, start);
        const SR_MATH_NS::FVector3 worldOffset = isWorldSpace ? direction * length : TransformDirection(context.emitterMatrix, direction * length);
        const float_t worldLength = worldOffset.Length();

        if (worldLength < 1e-6f) {
            return false;
        }

        SR_MATH_NS::FVector3 hitPosition;
        SR_MATH_NS::FVector3 worldNormal;

        if (!pCollider->Raycast(worldStart, worldOffset / worldLength, worldLength, effect.collision.collidesWith, hitPosition, worldNormal)) {
            return false;
        }

        /// Масштаб эмиттера может быть неравномерным: расстояние переводится долей пути, а не длиной
        hitDistance = length * SR_CLAMP((hitPosition - worldStart).Length() / worldLength, 0.f, 1.f);

        hitNormal = isWorldSpace ? worldNormal : TransformDirection(context.emitterInverseMatrix, worldNormal);
        const float_t normalLength = hitNormal.Length();
        hitNormal = normalLength > 1e-6f ? hitNormal / normalLength : -direction;

        return true;
    }

    void ParticleSimulation::SpawnChain(const ParticleEffect& effect, const ParticleSimulationContext& context, const SR_MATH_NS::FVector3& start,
        const SR_MATH_NS::FVector3& direction, const SR_MATH_NS::FVector3& velocity, float_t length, uint32_t subdivisions,
        float_t widthScale, float_t cycle01, uint32_t seed, uint32_t branchId, uint32_t anchorKey, float_t anchorWeight
    ) {
        static constexpr uint32_t maxSubdivisions = 6;

        auto&& main = effect.main;
        auto&& chain = effect.chain;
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

        if (effect.collision.enabled && effect.collision.type == ParticleCollisionType::World) {
            float_t worldHitDistance = 0.f;
            SR_MATH_NS::FVector3 worldHitNormal;

            if (RaycastWorld(effect, context, start, direction, hitDistance, worldHitDistance, worldHitNormal)) {
                hitDistance = SR_MAX(worldHitDistance, 0.01f);
                hitNormal = worldHitNormal;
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
        float_t amplitude = hitDistance * SR_CLAMP(chain.jaggedness, 0.f, 1.f);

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

        /// Один seed на всю цепочку с ответвлениями: модули по времени жизни меняют все её точки одинаково
        const float_t lifetime = SR_MAX(main.startLifetime.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartLifetime)), 0.001f);
        const float_t width = SR_MAX(main.startSize.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartSize)), 0.f) * widthScale;
        const auto color = main.startColor.Evaluate(cycle01, ParticleRandomFloat01(seed, ParticleRandomStream::StartColor));
        const float_t taper = SR_CLAMP(chain.taper, 0.f, 1.f);

        /// Вес Jitter: концы основной цепочки неподвижны, начало ответвления движется вместе с точкой крепления
        const auto getJitterWeight = [isBranch, anchorWeight](float_t t) {
            const float_t envelope = std::sin(static_cast<float_t>(SR_PI) * t);
            return isBranch ? anchorWeight * (1.f - t) + envelope * 0.5f : envelope;
        };

        for (uint32_t point = 0; point <= segmentsCount; ++point) {
            if (buffer.count >= buffer.GetCapacity()) {
                return;
            }

            const uint32_t index = buffer.count++;
            const float_t t = static_cast<float_t>(point) / static_cast<float_t>(segmentsCount);
            const bool isImpactPoint = isHit && point == segmentsCount;
            const float_t pointWidth = width * (1.f - taper * t);

            buffer.positions[index] = points[point];
            buffer.collisionStarts[index] = points[point];
            buffer.velocities[index] = velocity;
            buffer.animatedVelocities[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.displacements[index] = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.jitterKeys[index] = isBranch && point == 0 ? anchorKey : GetChainPointKey(seed, branchId, point);
            buffer.jitterWeights[index] = getJitterWeight(t);
            buffer.flags[index] = isImpactPoint ? ParticleChainImpactFlag : 0;
            buffer.impactNormals[index] = isImpactPoint ? hitNormal : SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
            buffer.trailDistances[index] = 0.f;
            buffer.ages[index] = 0.f;
            buffer.lifetimes[index] = lifetime;
            buffer.startSizes[index] = pointWidth;
            buffer.sizes[index] = pointWidth;
            buffer.startSizesYZ[index] = SR_MATH_NS::FVector2(pointWidth, pointWidth);
            buffer.sizesYZ[index] = buffer.startSizesYZ[index];
            buffer.rotations[index] = 0.f;
            buffer.rotationsXZ[index] = SR_MATH_NS::FVector2(0.f, 0.f);
            buffer.startColors[index] = color;
            buffer.colors[index] = color;
            buffer.frames[index] = 0.f;
            buffer.seeds[index] = seed;
            /// Точки рождаются от начала к концу: лента основной цепочки и каждого ответвления соединяет их по порядку
            buffer.births[index] = m_birthCounter++;
            buffer.ribbonIds[index] = seed + branchId * 0x9E3779B9U;
        }

        if (isHit) {
            const SR_MATH_NS::FVector3 impactVelocity = (direction - hitNormal * (2.f * direction.Dot(hitNormal))) * chain.impactSpeed;
            AddEventAt(context, ParticleSubEmitterEvent::Collision, end, impactVelocity, seed, SR_UINT32_MAX, isWorldSpace);
        }

        if (isBranch) {
            return;
        }

        for (uint32_t branch = 0; branch < chain.maxBranches; ++branch) {
            if (m_rng.Float01() >= chain.branchProbability) {
                continue;
            }

            /// Ответвление уходит от основной цепочки в сторону, начинаясь не у самого источника
            const uint32_t pointIndex = 1 + m_rng.Next() % (segmentsCount - 1);
            SR_MATH_NS::FVector3 branchDirection = direction + RandomUnitVector() * 0.8f;
            const float_t branchDirectionLength = branchDirection.Length();
            branchDirection = branchDirectionLength > 1e-6f ? branchDirection / branchDirectionLength : direction;

            const float_t pointT = static_cast<float_t>(pointIndex) / static_cast<float_t>(segmentsCount);
            const float_t branchLength = hitDistance * SR_CLAMP(chain.branchLength, 0.f, 1.f) * m_rng.Range(0.5f, 1.f);

            SpawnChain(effect, context, points[pointIndex], branchDirection, velocity, branchLength,
                subdivisions > 1 ? subdivisions - 1 : 1, widthScale * 0.6f * (1.f - taper * pointT), cycle01,
                seed, branch + 1, GetChainPointKey(seed, branchId, pointIndex), getJitterWeight(pointT));
        }
    }

    void ParticleSimulation::RemoveDead(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        auto&& buffer = m_particles;
        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;
        const ParticleRingBufferMode ringBufferMode = effect.main.ringBufferMode;

        for (uint32_t i = 0; i < buffer.count;) {
            const bool isKilled = (buffer.flags[i] & ParticleDeadFlag) != 0;

            if (buffer.ages[i] < buffer.lifetimes[i] && !isKilled) {
                ++i;
                continue;
            }

            /// Кольцевой буфер держит частицу до замены: время жизни замирает у конца или идёт по кругу
            if (!isKilled && ringBufferMode != ParticleRingBufferMode::Disabled) {
                if (ringBufferMode == ParticleRingBufferMode::PauseUntilReplaced) {
                    buffer.ages[i] = buffer.lifetimes[i] * 0.9999f;
                }
                else {
                    buffer.ages[i] = std::fmod(buffer.ages[i], buffer.lifetimes[i]);
                }
                ++i;
                continue;
            }

            AddEvent(context, ParticleSubEmitterEvent::Death, i, isWorldSpace);
            buffer.Remove(i);
        }
    }

    bool ParticleSimulation::ApplyCollisionResponse(const ParticleEffect& effect, const ParticleSimulationContext& context, uint32_t index, const SR_MATH_NS::FVector3& normal) {
        auto&& collision = effect.collision;
        auto&& buffer = m_particles;
        auto&& velocity = buffer.velocities[index];

        const float_t normalSpeed = normal.Dot(velocity);
        if (normalSpeed >= 0.f) {
            return false;
        }

        const float_t dampen = SR_CLAMP(collision.dampen, 0.f, 1.f);
        const float_t bounce = SR_MAX(collision.bounce, 0.f);
        const float_t lifetimeLoss = SR_CLAMP(collision.lifetimeLoss, 0.f, 1.f);

        const SR_MATH_NS::FVector3 normalVelocity = normal * normalSpeed;
        const SR_MATH_NS::FVector3 tangentVelocity = velocity - normalVelocity;
        velocity = tangentVelocity * (1.f - dampen) - normalVelocity * bounce;

        buffer.ages[index] += buffer.lifetimes[index] * lifetimeLoss;

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;
        AddEvent(context, ParticleSubEmitterEvent::Collision, index, isWorldSpace);

        const bool isTooSlow = collision.minKillSpeed > 0.f && velocity.Length() < collision.minKillSpeed;

        /// Гибель от удара не задерживается кольцевым буфером
        if (isTooSlow || buffer.ages[index] >= buffer.lifetimes[index]) {
            buffer.flags[index] |= ParticleDeadFlag;
            return true;
        }

        return false;
    }

    bool ParticleSimulation::UpdateCollisions(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        auto&& collision = effect.collision;
        auto&& buffer = m_particles;

        if (!collision.enabled || collision.type != ParticleCollisionType::Planes || collision.planes.empty() || buffer.count == 0) {
            return false;
        }

        SR_TRACY_ZONE;

        BuildCollisionPlanes(effect, context);

        const float_t radiusScale = SR_MAX(collision.radiusScale, 0.f);

        bool hasDead = false;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            auto&& position = buffer.positions[i];
            const float_t radius = buffer.sizes[i] * radiusScale;

            for (auto&& plane : m_collisionPlanes) {
                const SR_MATH_NS::FVector3 normal(plane.x, plane.y, plane.z);
                const float_t distance = normal.Dot(position) - plane.w - radius;

                if (distance >= 0.f) {
                    continue;
                }

                position = position - normal * distance;

                hasDead |= ApplyCollisionResponse(effect, context, i, normal);
            }
        }

        return hasDead;
    }

    bool ParticleSimulation::UpdateWorldCollisions(const ParticleEffect& effect, const ParticleSimulationContext& context) {
        auto&& collision = effect.collision;
        auto&& buffer = m_particles;

        if (!collision.enabled || collision.type != ParticleCollisionType::World || buffer.count == 0 || !ParticleWorldCollider::GetInstance()) {
            return false;
        }

        SR_TRACY_ZONE;

        const float_t radiusScale = SR_MAX(collision.radiusScale, 0.f);
        const uint32_t count = buffer.count;
        const uint32_t queries = collision.maxQueriesPerStep == 0 ? count : SR_MIN(count, collision.maxQueriesPerStep);

        uint32_t index = m_worldCollisionCursor % count;
        bool hasDead = false;

        /// Луч по пути частицы с её прошлой проверки: быстрая частица не проскакивает тонкую стену, как при проверке
        /// одной точки, а частица, пропустившая шаги из-за ограничения запросов, - поверхность за эти шаги
        for (uint32_t query = 0; query < queries; ++query, index = (index + 1) % count) {
            const SR_MATH_NS::FVector3 start = buffer.collisionStarts[index];
            const SR_MATH_NS::FVector3 offset = buffer.positions[index] - start;
            const float_t length = offset.Length();

            buffer.collisionStarts[index] = buffer.positions[index];

            if (length < 1e-6f) {
                continue;
            }

            const SR_MATH_NS::FVector3 direction = offset / length;
            const float_t radius = buffer.sizes[index] * radiusScale;

            float_t hitDistance = 0.f;
            SR_MATH_NS::FVector3 normal;

            if (!RaycastWorld(effect, context, start, direction, length + radius, hitDistance, normal)) {
                continue;
            }

            buffer.positions[index] = start + direction * hitDistance + normal * radius;
            buffer.collisionStarts[index] = buffer.positions[index];

            hasDead |= ApplyCollisionResponse(effect, context, index, normal);
        }

        m_worldCollisionCursor = index;

        return hasDead;
    }

    SR_MATH_NS::FVector3 ParticleSimulation::GetExternalForce(const ParticleEffect& effect, const ParticleSimulationContext& context,
        uint32_t index, float_t& drag
    ) const {
        auto&& externalForces = effect.externalForces;
        auto&& buffer = m_particles;

        const bool isWorldSpace = effect.main.simulationSpace == ParticleSimulationSpace::World;
        const SR_MATH_NS::FVector3 position = isWorldSpace ? buffer.positions[index] : TransformPosition(context.emitterMatrix, buffer.positions[index]);
        const SR_MATH_NS::FVector3 velocity = isWorldSpace ? buffer.velocities[index] : TransformDirection(context.emitterMatrix, buffer.velocities[index]);

        SR_MATH_NS::FVector3 acceleration(0.f, 0.f, 0.f);
        drag = 0.f;

        for (auto&& field : *context.pForceFields) {
            if (!SR_MATH_NS::IsMaskIncludedSubMask(externalForces.influenceMask.mask, field.tagMask)) {
                continue;
            }

            const SR_MATH_NS::FVector3 local = TransformPosition(field.inverseMatrix, position);

            const bool isInside = field.isBox
                ? std::abs(local.x) <= field.extents.x && std::abs(local.y) <= field.extents.y && std::abs(local.z) <= field.extents.z
                : local.Length() <= field.extents.x;

            if (!isInside) {
                continue;
            }

            acceleration += field.directional;

            const SR_MATH_NS::FVector3 toCenter = field.center - position;
            const float_t distance = toCenter.Length();

            if (distance > 1e-4f) {
                acceleration += toCenter * (field.gravity / distance);
            }

            /// Вихрь задаёт целевую скорость вращения, а не постоянное ускорение: иначе скорость растёт без предела
            /// и частицы вылетают из поля. Подтягивается только движение поперёк оси, вдоль неё частица свободна
            if (field.rotationAttraction > 0.f) {
                SR_MATH_NS::FVector3 radial = position - field.center;
                radial = radial - field.axis * field.axis.Dot(radial);

                const SR_MATH_NS::FVector3 targetVelocity = field.axis.Cross(radial) * field.rotationSpeed;
                const SR_MATH_NS::FVector3 crossVelocity = velocity - field.axis * field.axis.Dot(velocity);

                acceleration += (targetVelocity - crossVelocity) * field.rotationAttraction;

                /// Поворот скорости вместе с вихрем: на окружности это центростремительное ускорение. Без него
                /// подтянутая к касательной частица уходит по инерции наружу и вылетает из поля
                acceleration += field.axis.Cross(crossVelocity) * field.rotationSpeed;
            }

            drag += field.drag;
        }

        acceleration *= externalForces.multiplier;
        drag *= externalForces.multiplier;

        return isWorldSpace ? acceleration : TransformDirection(context.emitterInverseMatrix, acceleration);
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

        RemoveDisplacements();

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

        /// Ветер увлекает частицу только поперёк вертикали: падение и подъём остаются за эффектом
        const float_t windShare = effect.externalForces.enabled ? 1.f - std::exp(-SR_MAX(effect.externalForces.windInfluence, 0.f) * deltaTime) : 0.f;
        SR_MATH_NS::FVector3 wind = context.wind;
        SR_MATH_NS::FVector3 up = context.gravity * -1.f;
        if (!isWorldSpace) {
            wind = TransformDirection(context.emitterInverseMatrix, wind);
            up = TransformDirection(context.emitterInverseMatrix, up);
        }
        up = up.Normalized();

        auto&& force = effect.forceOverLifetime;
        auto&& velocityOverLifetime = effect.velocityOverLifetime;
        auto&& limitVelocity = effect.limitVelocityOverLifetime;
        auto&& noise = effect.noise;
        auto&& inheritVelocity = effect.inheritVelocity;
        auto&& collision = effect.collision;

        const uint32_t trailBit = 1U << static_cast<uint32_t>(ParticleSubEmitterEvent::Trail);
        const bool isTrailRequested = (context.eventsMask & trailBit) != 0 && context.trailSpacing > 0.f;
        const bool hasForceFields = effect.externalForces.enabled && context.pForceFields && !context.pForceFields->empty();
        const bool isInheritCurrent = inheritVelocity.enabled && isWorldSpace && inheritVelocity.mode == ParticleInheritVelocityMode::Current;
        const bool isWorldCollision = collision.enabled && collision.type == ParticleCollisionType::World && ParticleWorldCollider::GetInstance();

        for (uint32_t i = 0; i < buffer.count; ++i) {
            const float_t t = buffer.ages[i] / buffer.lifetimes[i];
            const uint32_t seed = buffer.seeds[i];

            SR_MATH_NS::FVector3 acceleration = gravity;
            float_t fieldDrag = 0.f;

            if (force.enabled) {
                const SR_MATH_NS::FVector3 localForce(
                    force.x.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::ForceX)),
                    force.y.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::ForceY)),
                    force.z.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::ForceZ))
                );
                acceleration += toSimulationSpace(localForce, force.space);
            }

            if (hasForceFields) {
                acceleration += GetExternalForce(effect, context, i, fieldDrag);
            }

            auto&& velocity = buffer.velocities[i];
            velocity += acceleration * deltaTime;

            if (fieldDrag > 0.f) {
                velocity = velocity * SR_MAX(1.f - fieldDrag * deltaTime, 0.f);
            }

            if (windShare > 0.f) {
                velocity += (wind - velocity + up * up.Dot(velocity)) * windShare;
            }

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
                const float_t strengthX = noise.strength.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Noise));
                float_t strengthY = strengthX;
                float_t strengthZ = strengthX;

                if (noise.separateAxes) {
                    strengthY = noise.strengthY.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::NoiseY));
                    strengthZ = noise.strengthZ.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::NoiseZ));
                }

                const SR_MATH_NS::FVector3 curl = SampleCurlNoise(noise, buffer.positions[i], m_noiseTime);
                buffer.animatedVelocities[i] += SR_MATH_NS::FVector3(curl.x * strengthX, curl.y * strengthY, curl.z * strengthZ);
            }

            if (isInheritCurrent) {
                buffer.animatedVelocities[i] += context.emitterVelocity * inheritVelocity.multiplier.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::InheritVelocity));
            }

            const SR_MATH_NS::FVector3 start = buffer.positions[i];
            buffer.positions[i] += (velocity + buffer.animatedVelocities[i]) * deltaTime;

            if (isTrailRequested) {
                AddTrailEvents(context, i, start, isWorldSpace);
            }
        }

        const bool hasPlaneDead = UpdateCollisions(effect, context);
        const bool hasWorldDead = isWorldCollision && UpdateWorldCollisions(effect, context);

        if (hasPlaneDead || hasWorldDead) {
            RemoveDead(effect, context);
        }

        ApplyJitter(effect);
        UpdateChainImpacts(effect, context, deltaTime);
        UpdateRotations(effect, deltaTime);
        UpdateAppearance(effect, 0);
    }

    void ParticleSimulation::UpdateRotations(const ParticleEffect& effect, float_t deltaTime) {
        auto&& rotationOverLifetime = effect.rotationOverLifetime;
        auto&& rotationBySpeed = effect.rotationBySpeed;

        if (!rotationOverLifetime.enabled && !rotationBySpeed.enabled) {
            return;
        }

        auto&& buffer = m_particles;

        const float_t speedSpan = rotationBySpeed.speedRange.y - rotationBySpeed.speedRange.x;

        for (uint32_t i = 0; i < buffer.count; ++i) {
            const float_t t = buffer.ages[i] / buffer.lifetimes[i];
            const uint32_t seed = buffer.seeds[i];
            const float_t step = GetRotationSign(effect, seed) * deltaTime;

            if (rotationOverLifetime.enabled) {
                buffer.rotations[i] += rotationOverLifetime.angularVelocity.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::RotationSpeed)) * step;

                if (rotationOverLifetime.separateAxes) {
                    buffer.rotationsXZ[i] += SR_MATH_NS::FVector2(
                        rotationOverLifetime.angularVelocityX.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::RotationSpeedX)),
                        rotationOverLifetime.angularVelocityZ.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::RotationSpeedZ))
                    ) * step;
                }
            }

            if (rotationBySpeed.enabled) {
                const float_t speed = (buffer.velocities[i] + buffer.animatedVelocities[i]).Length();
                const float_t speed01 = std::abs(speedSpan) < 1e-6f
                    ? (speed >= rotationBySpeed.speedRange.x ? 1.f : 0.f)
                    : SR_CLAMP((speed - rotationBySpeed.speedRange.x) / speedSpan, 0.f, 1.f);

                buffer.rotations[i] += rotationBySpeed.angularVelocity.Evaluate(speed01, ParticleRandomFloat01(seed, ParticleRandomStream::RotationBySpeed)) * step;
            }
        }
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
                float_t scaleX = 1.f;
                float_t scaleY = 1.f;
                float_t scaleZ = 1.f;

                if (sizeOverLifetime.enabled) {
                    const float_t t = buffer.ages[i] / buffer.lifetimes[i];
                    scaleX = SR_MAX(sizeOverLifetime.size.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::Size)), 0.f);
                    scaleY = scaleX;
                    scaleZ = scaleX;

                    if (sizeOverLifetime.separateAxes) {
                        scaleY = SR_MAX(sizeOverLifetime.sizeY.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::SizeY)), 0.f);
                        scaleZ = SR_MAX(sizeOverLifetime.sizeZ.Evaluate(t, ParticleRandomFloat01(seed, ParticleRandomStream::SizeZ)), 0.f);
                    }
                }

                if (sizeBySpeed.enabled) {
                    const float_t speedScale = SR_MAX(sizeBySpeed.size.Evaluate(speed01(i, sizeBySpeed.speedRange), ParticleRandomFloat01(seed, ParticleRandomStream::SizeBySpeed)), 0.f);
                    scaleX *= speedScale;
                    scaleY *= speedScale;
                    scaleZ *= speedScale;
                }

                buffer.sizes[i] = buffer.startSizes[i] * scaleX;
                buffer.sizesYZ[i] = SR_MATH_NS::FVector2(buffer.startSizesYZ[i].x * scaleY, buffer.startSizesYZ[i].y * scaleZ);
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

    void ParticleSimulation::GenerateShapePoint(const ParticleShapeModule& shape, const ParticleMeshShape* pMeshShape, SR_MATH_NS::FVector3& position, SR_MATH_NS::FVector3& direction) {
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
            case ParticleShapeType::Mesh: {
                /// Частицы летят вдоль нормали поверхности
                if (pMeshShape && !pMeshShape->IsEmpty()) {
                    pMeshShape->Sample(shape.meshMode, m_rng, position, direction);
                    position += direction * shape.meshNormalOffset;
                }
                else {
                    position = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
                    direction = SR_MATH_NS::FVector3(0.f, 1.f, 0.f);
                }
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
