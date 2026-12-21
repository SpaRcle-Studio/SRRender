//
// Created by Monika on 11.04.2026.
//

#include <Graphics/Particles/ParticleSystem.h>
#include <Graphics/Particles/ParticleUpdater.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/Memory/DescriptorManager.h>
#include <Graphics/Memory/UBOManager.h>
#include <Graphics/Utils/MeshUtils.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Types/Camera.h>

#include <Utils/World/WorldShape.h>
#include <Utils/World/WorldWind.h>
#include <Utils/Types/RawMesh.h>
#include <Utils/Types/Time.h>
#include <Utils/Common/Hashes.h>
#include <Utils/FileSystem/PathDataAccessor.h>
#include <Utils/ECS/SceneObject.h>

#include <Codegen/ParticleSystem.generated.hpp>

namespace SR_GRAPH_NS {
    static const auto ParticleInstanceLayout = SR_UTILS_NS::VertexLayoutDescription()
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Position1, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Custom0, SR_UTILS_NS::VertexAttributeFormat::Float32, 4)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Color0, SR_UTILS_NS::VertexAttributeFormat::Float32, 4)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Custom1, SR_UTILS_NS::VertexAttributeFormat::Float32, 4)
        .SetInstanced(true);

    /// Те же атрибуты, но по вершинам: у каждой точки ленты своя пара вершин. Смещения полей совпадают с инстансными
    static const auto ParticleRibbonLayout = SR_UTILS_NS::VertexLayoutDescription(ParticleInstanceLayout).SetInstanced(false);

    /// Меш с векторами движения: те же поля и прошлое состояние частицы. Смещения общих полей совпадают с ParticleInstanceLayout
    static const auto ParticleMeshMotionLayout = SR_UTILS_NS::VertexLayoutDescription(ParticleInstanceLayout)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Custom2, SR_UTILS_NS::VertexAttributeFormat::Float32, 4)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Custom3, SR_UTILS_NS::VertexAttributeFormat::Float32, 4)
        .SetInstanced(true);

    static const auto ParticleGeometryLayout = SR_UTILS_NS::VertexLayoutDescription()
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Position, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::UV0, SR_UTILS_NS::VertexAttributeFormat::Float32, 2)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Normal, SR_UTILS_NS::VertexAttributeFormat::Float32, 3)
        .AddAttribute(SR_UTILS_NS::VertexAttribute::Tangent, SR_UTILS_NS::VertexAttributeFormat::Float32, 4);

    /// AddAttribute выравнивает каждый атрибут по 16 байт: смещения и шаг берутся из раскладки, а не из порядка полей
    static const uint32_t ParticleInstanceFloats = static_cast<uint32_t>(ParticleInstanceLayout.GetStride() / sizeof(float_t));
    static const uint32_t ParticlePositionOffset = ParticleInstanceLayout.Find(SR_UTILS_NS::VertexAttribute::Position1)->offset / sizeof(float_t);
    /// size xy, rotation, frame
    static const uint32_t ParticleParamsOffset = ParticleInstanceLayout.Find(SR_UTILS_NS::VertexAttribute::Custom0)->offset / sizeof(float_t);
    static const uint32_t ParticleColorOffset = ParticleInstanceLayout.Find(SR_UTILS_NS::VertexAttribute::Color0)->offset / sizeof(float_t);
    /// velocity xyz, age 0..1
    static const uint32_t ParticleMotionOffset = ParticleInstanceLayout.Find(SR_UTILS_NS::VertexAttribute::Custom1)->offset / sizeof(float_t);
    static const uint32_t ParticleMeshMotionFloats = static_cast<uint32_t>(ParticleMeshMotionLayout.GetStride() / sizeof(float_t));
    /// прошлые позиция xyz и поворот вокруг Y
    static const uint32_t ParticlePreviousTransformOffset = ParticleMeshMotionLayout.Find(SR_UTILS_NS::VertexAttribute::Custom2)->offset / sizeof(float_t);
    /// прошлые повороты вокруг X и Z, w - 1 (прошлое состояние задано)
    static const uint32_t ParticlePreviousRotationOffset = ParticleMeshMotionLayout.Find(SR_UTILS_NS::VertexAttribute::Custom3)->offset / sizeof(float_t);
    static constexpr float_t ParticleGravity = 9.81f;
    /// Сегмент ленты - два треугольника без индексов: номер точки сегмента и сторона ленты для каждой вершины
    static constexpr uint32_t ParticleRibbonSegmentVertices = 6;
    static constexpr std::array<uint32_t, ParticleRibbonSegmentVertices> ParticleRibbonSegmentPoints = { 0, 1, 1, 0, 1, 0 };
    static constexpr std::array<float_t, ParticleRibbonSegmentVertices> ParticleRibbonSegmentSides = { -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f };

    ParticleSystem::ParticleSystem()
        : Super()
        , m_effect(ParticleEffectAsset::GetClassStaticName(), ParticleEffect::GetClassStaticName())
    {
        m_VBOs.fill(SR_ID_INVALID);
        m_indirectVBOs.fill(SR_ID_INVALID);
        m_effect.SetEmbedded(SRNew<ParticleEffect>());
        SetCastShadows(false);
    }

    ParticleEffect* ParticleSystem::GetEffect() const {
        return m_effect.GetData<ParticleEffect>();
    }

    void ParticleSystem::Play() {
        if (auto&& pEffect = GetEffect()) {
            UpdateMeshShape(*pEffect);
            m_simulation.Play(*pEffect, MakeContext(0.f));
        }
    }

    void ParticleSystem::Stop() {
        m_simulation.Stop(false);
    }

    void ParticleSystem::Pause() {
        m_simulation.SetPaused(true);
    }

    void ParticleSystem::Clear() {
        m_simulation.Clear();
        m_dirtyFramesMask = SR_UINT32_MAX;
    }

    void ParticleSystem::Restart() {
        m_simulation.Stop(true);
        Play();
    }

    void ParticleSystem::Emit(uint32_t count) {
        if (auto&& pEffect = GetEffect()) {
            UpdateMeshShape(*pEffect);
            m_simulation.Emit(*pEffect, MakeContext(0.f), count);
        }
    }

    void ParticleSystem::EmitAt(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t count) {
        auto&& pEffect = GetEffect();
        if (!pEffect) {
            return;
        }

        UpdateMeshShape(*pEffect);

        ParticleSpawnOrigin origin;
        origin.position = position;
        origin.velocity = velocity;
        origin.inheritVelocity = 1.f;

        m_simulation.EmitAt(*pEffect, MakeContext(0.f), origin, count);
    }

    void ParticleSystem::TriggerSubEmitter(uint32_t particleIndex) {
        if (auto&& pEffect = GetEffect()) {
            m_simulation.AddManualEvent(*pEffect, MakeContext(0.f), particleIndex);
        }
    }

    bool ParticleSystem::IsValidParticle(uint32_t index) const {
        return GetEffect() && index < m_simulation.GetParticles().count;
    }

    bool ParticleSystem::IsWorldSpace() const {
        auto&& pEffect = GetEffect();
        return pEffect && pEffect->main.simulationSpace == ParticleSimulationSpace::World;
    }

    SR_MATH_NS::FVector3 ParticleSystem::ToSimulationPosition(const SR_MATH_NS::FVector3& position) const {
        auto&& pTransform = GetTransform();
        if (IsWorldSpace() || !pTransform) {
            return position;
        }

        const auto point = pTransform->GetMatrix().Inverse().TransformPoint(position);
        return SR_MATH_NS::FVector3(point.x, point.y, point.z);
    }

    SR_MATH_NS::FVector3 ParticleSystem::ToSimulationDirection(const SR_MATH_NS::FVector3& direction) const {
        return ToSimulationPosition(direction) - ToSimulationPosition(SR_MATH_NS::FVector3(0.f, 0.f, 0.f));
    }

    SR_MATH_NS::FVector3 ParticleSystem::ToWorldPosition(const SR_MATH_NS::FVector3& position) const {
        auto&& pTransform = GetTransform();
        if (IsWorldSpace() || !pTransform) {
            return position;
        }

        const auto point = pTransform->GetMatrix().TransformPoint(position);
        return SR_MATH_NS::FVector3(point.x, point.y, point.z);
    }

    SR_MATH_NS::FVector3 ParticleSystem::ToWorldDirection(const SR_MATH_NS::FVector3& direction) const {
        return ToWorldPosition(direction) - ToWorldPosition(SR_MATH_NS::FVector3(0.f, 0.f, 0.f));
    }

    SR_MATH_NS::FVector3 ParticleSystem::GetParticlePosition(uint32_t index) const {
        if (!IsValidParticle(index)) {
            return SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        }
        return ToWorldPosition(m_simulation.GetParticles().positions[index]);
    }

    void ParticleSystem::SetParticlePosition(uint32_t index, const SR_MATH_NS::FVector3& position) {
        if (!IsValidParticle(index)) {
            return;
        }
        auto&& particles = m_simulation.GetParticles();
        particles.positions[index] = ToSimulationPosition(position);
        particles.collisionStarts[index] = particles.positions[index];
    }

    SR_MATH_NS::FVector3 ParticleSystem::GetParticleVelocity(uint32_t index) const {
        if (!IsValidParticle(index)) {
            return SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        }
        auto&& particles = m_simulation.GetParticles();
        return ToWorldDirection(particles.velocities[index] + particles.animatedVelocities[index]);
    }

    void ParticleSystem::SetParticleVelocity(uint32_t index, const SR_MATH_NS::FVector3& velocity) {
        if (!IsValidParticle(index)) {
            return;
        }

        /// Добавочная скорость модулей пересчитывается каждый шаг, поэтому задаётся накопленная часть
        auto&& particles = m_simulation.GetParticles();
        particles.velocities[index] = ToSimulationDirection(velocity) - particles.animatedVelocities[index];
    }

    SR_MATH_NS::FColor ParticleSystem::GetParticleColor(uint32_t index) const {
        if (!IsValidParticle(index)) {
            return SR_MATH_NS::FColor(1.f, 1.f, 1.f, 1.f);
        }
        auto&& color = m_simulation.GetParticles().colors[index];
        return SR_MATH_NS::FColor(color.x, color.y, color.z, color.w);
    }

    void ParticleSystem::SetParticleColor(uint32_t index, const SR_MATH_NS::FColor& color) {
        if (!IsValidParticle(index)) {
            return;
        }

        auto&& particles = m_simulation.GetParticles();
        const SR_MATH_NS::FVector4 value(
            static_cast<float_t>(color.r), static_cast<float_t>(color.g),
            static_cast<float_t>(color.b), static_cast<float_t>(color.a)
        );

        /// Без модулей цвета текущий цвет не пересчитывается из начального
        particles.startColors[index] = value;
        particles.colors[index] = value;
    }

    float_t ParticleSystem::GetParticleSize(uint32_t index) const {
        if (!IsValidParticle(index)) {
            return 0.f;
        }
        return m_simulation.GetParticles().sizes[index];
    }

    void ParticleSystem::SetParticleSize(uint32_t index, float_t size) {
        if (!IsValidParticle(index)) {
            return;
        }

        auto&& particles = m_simulation.GetParticles();
        size = SR_MAX(size, 0.f);

        particles.startSizes[index] = size;
        particles.sizes[index] = size;
        particles.startSizesYZ[index] = SR_MATH_NS::FVector2(size, size);
        particles.sizesYZ[index] = SR_MATH_NS::FVector2(size, size);
    }

    float_t ParticleSystem::GetParticleRemainingLifetime(uint32_t index) const {
        if (!IsValidParticle(index)) {
            return 0.f;
        }
        auto&& particles = m_simulation.GetParticles();
        return SR_MAX(particles.lifetimes[index] - particles.ages[index], 0.f);
    }

    void ParticleSystem::SetParticleRemainingLifetime(uint32_t index, float_t seconds) {
        if (!IsValidParticle(index)) {
            return;
        }

        auto&& particles = m_simulation.GetParticles();
        seconds = SR_MAX(seconds, 0.f);

        /// Оставшееся время больше прожитого удлиняет жизнь, а не уводит возраст в минус
        if (seconds > particles.lifetimes[index]) {
            particles.lifetimes[index] = seconds;
        }
        particles.ages[index] = particles.lifetimes[index] - seconds;
    }

    void ParticleSystem::KillParticle(uint32_t index) {
        if (!IsValidParticle(index)) {
            return;
        }
        m_simulation.GetParticles().flags[index] |= ParticleDeadFlag;
    }

    void ParticleSystem::SetSubEmitter(ParticleSubEmitterEvent event, uint32_t count, float_t inheritVelocity) {
        m_subEmitterEvent = event;
        m_subEmitterCount = SR_MAX(count, 1U);
        m_subEmitterInheritVelocity = inheritVelocity;
    }

    ParticleSimulationContext ParticleSystem::MakeContext(float_t deltaTime) const {
        ParticleSimulationContext context;
        context.deltaTime = deltaTime;

        if (auto&& pTransform = GetTransform()) {
            context.emitterMatrix = pTransform->GetMatrix();
            context.emitterInverseMatrix = context.emitterMatrix.Inverse();
            context.emitterPosition = context.emitterMatrix.GetTranslate();
        }

        context.gravity = SR_UTILS_NS::WorldShape::FindUp(TryGetScene(), context.emitterPosition) * -ParticleGravity;
        context.isSubEmitter = m_subEmitterEvent != ParticleSubEmitterEvent::None;
        context.emissionScale = m_emissionScale;
        context.emitterVelocity = m_emitterVelocity;
        context.pMeshShape = &m_meshShape;

        return context;
    }

    void ParticleSystem::UpdateEmitterVelocity(float_t deltaTime) {
        const SR_MATH_NS::FVector3 position = m_context.emitterPosition;

        if (m_hasLastEmitterPosition && deltaTime > 1e-6f) {
            m_emitterVelocity = (position - m_lastEmitterPosition) / deltaTime;
        }
        else {
            m_emitterVelocity = SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        }

        m_lastEmitterPosition = position;
        m_hasLastEmitterPosition = true;
    }

    void ParticleSystem::UpdateMeshShape(const ParticleEffect& effect) {
        auto&& shape = effect.shape;

        if (!shape.enabled || shape.shapeType != ParticleShapeType::Mesh) {
            if (!m_meshShape.IsEmpty()) {
                m_meshShape.Clear();
            }
            return;
        }

        if (!m_meshShape.IsBuiltFrom(shape.mesh)) {
            m_meshShape.Build(shape.mesh);
        }
    }

    void ParticleSystem::ApplyStopAction(const ParticleEffect& effect) {
        /// В редакторе вне запуска эффект проигрывается для предпросмотра: объект не трогается
        if (effect.main.stopAction == ParticleStopAction::None || !IsPlayingMode()) {
            return;
        }

        auto&& pSceneObject = GetSceneObject();
        if (!pSceneObject) {
            return;
        }

        switch (effect.main.stopAction) {
            case ParticleStopAction::Disable:
                pSceneObject->SetEnabled(false);
                break;
            case ParticleStopAction::Destroy:
                pSceneObject->Destroy();
                break;
            default:
                break;
        }
    }

    void ParticleSystem::Simulate(float_t deltaTime) {
        PrepareUpdate(deltaTime, nullptr);
        SimulateParticles();
        EmitSubEmitterParticles();
        PrepareInstances();
        FinishUpdate();
    }

    ParticleCullingMode ParticleSystem::GetCullingMode(const ParticleEffect& effect) const {
        /// Частицы дочернего эмиттера рождаются там, где события родителя, а не в его собственных границах
        if (m_subEmitterEvent != ParticleSubEmitterEvent::None) {
            return ParticleCullingMode::AlwaysSimulate;
        }

        if (effect.main.cullingMode == ParticleCullingMode::Automatic) {
            return effect.main.looping ? ParticleCullingMode::Pause : ParticleCullingMode::AlwaysSimulate;
        }

        return effect.main.cullingMode;
    }

    bool ParticleSystem::IsVisibleForCulling() const {
        auto&& pRenderScene = TryGetRenderScene();
        if (!pRenderScene) {
            return true;
        }

        /// GetMainCamera отдаёт редакторную камеру, пока она есть, и в режиме игры тоже: эффект рисуется и в окне
        /// сцены, и в окне игры, поэтому замирает, только если его не видит ни одна из них
        auto&& pMainCamera = pRenderScene->GetMainCamera();
        auto&& pGameCamera = pRenderScene->GetGameCamera();
        if (!pMainCamera && !pGameCamera) {
            return true;
        }

        auto&& pSceneObject = GetSceneObject();

        /// Эмиттеры одного эффекта (иерархия объектов) замирают только вместе: иначе, пока часть эффекта
        /// вне камеры, их циклы расходятся и больше не совпадают
        SR_UTILS_NS::SceneObject* pRoot = pSceneObject ? pSceneObject.Get() : nullptr;
        while (pRoot && pRoot->GetParent() && pRoot->GetParent()->GetComponent<ParticleSystem>()) {
            pRoot = const_cast<SR_UTILS_NS::SceneObject*>(pRoot->GetParent().Get());
        }

        auto&& isVisible = [this, pRoot](const Frustum& frustum) {
            return pRoot ? IsEffectVisible(*pRoot, frustum) : frustum.IsAABBVisible(GetAABB());
        };

        if (pMainCamera && isVisible(pMainCamera->GetFrustum())) {
            return true;
        }

        return pGameCamera && pGameCamera.Get() != pMainCamera.Get() && isVisible(pGameCamera->GetFrustum());
    }

    bool ParticleSystem::IsEffectVisible(SR_UTILS_NS::SceneObject& object, const Frustum& frustum) {
        if (auto&& pSystem = object.GetComponent<ParticleSystem>()) {
            if (pSystem->IsActive() && frustum.IsAABBVisible(pSystem->GetAABB())) {
                return true;
            }
        }

        for (auto&& pChild : object.GetChildrenRef()) {
            if (pChild && IsEffectVisible(*pChild, frustum)) {
                return true;
            }
        }

        return false;
    }

    void ParticleSystem::PrepareUpdate(float_t deltaTime, const SR_UTILS_NS::Vector<ParticleForceFieldData>* pForceFields) {
        SR_TRACY_ZONE;

        m_simulateTime = 0.f;
        m_pSubEmitterParent = nullptr;
        m_pUpdateEffect = nullptr;
        m_isInstancesChanged = false;

        auto&& pEffect = GetEffect();

        /// Источник эффекта сменился или файл перезагрузился: состояние прежнего эффекта не переносится
        if (m_effect.GetRevision() != m_effectRevision) {
            m_effectRevision = m_effect.GetRevision();
            m_simulation.Stop(true);
            if (pEffect && m_playOnEnable) {
                m_simulation.Play(*pEffect, MakeContext(0.f));
            }
        }

        if (!pEffect) {
            return;
        }

        const uint32_t capacity = GetBufferCapacity(*pEffect);
        if (capacity != m_instanceCapacity && TryGetPipeline()) {
            FreeInstanceBuffers();
            AllocateInstanceBuffers(capacity);
            ReRegisterRenderObject();
        }

        /// В режимах меша и ленты меняются вершинные буферы и раскладка — нужна перерегистрация, остальное — uniform'ы
        const bool isMeshMode = IsMeshMode();
        const bool isRibbonMode = IsRibbonMode();
        auto&& pRenderScene = TryGetRenderScene();
        const bool isMeshMotionLayout = isMeshMode && pRenderScene && pRenderScene->IsMotionVectorsEnabled();
        if (isMeshMode != m_isMeshMode || isRibbonMode != m_isRibbonMode || isMeshMotionLayout != m_isMeshMotionLayout) {
            const bool isStrideChanged = isMeshMotionLayout != m_isMeshMotionLayout;
            m_isMeshMode = isMeshMode;
            m_isRibbonMode = isRibbonMode;
            m_isMeshMotionLayout = isMeshMotionLayout;
            m_simulation.GetParticles().SetPreviousStateEnabled(isMeshMotionLayout);

            if (isStrideChanged && m_instanceCapacity > 0 && TryGetPipeline()) {
                const uint32_t instanceCapacity = m_instanceCapacity;
                FreeInstanceBuffers();
                AllocateInstanceBuffers(instanceCapacity);
            }

            m_dirtyFramesMask = SR_UINT32_MAX;
            ReRegisterRenderObject();
        }

        const uint64_t renderParamsHash = GetRenderParamsHash();
        if (renderParamsHash != m_renderParamsHash) {
            m_renderParamsHash = renderParamsHash;
            MarkUniformsDirty();
        }

        m_pUpdateEffect = pEffect;
        m_context = MakeContext(deltaTime);

        UpdateEmitterVelocity(deltaTime);
        m_context.emitterVelocity = m_emitterVelocity;
        m_context.pForceFields = pForceFields;

        if (pEffect->externalForces.enabled && pEffect->externalForces.windInfluence > 0.f) {
            if (auto&& pRenderScene = TryGetRenderScene()) {
                m_context.wind = SR_UTILS_NS::WorldWind::FindVelocity(TryGetScene(), pRenderScene->GetWind(), m_context.emitterPosition);
            }
        }

        /// Вершины меша читаются здесь: рабочим потокам кеш RawMesh недоступен
        UpdateMeshShape(*pEffect);

        if (m_subEmitterEvent != ParticleSubEmitterEvent::None) {
            if (auto&& pSceneObject = GetSceneObject()) {
                if (auto&& pParentObject = pSceneObject->GetParent()) {
                    if (auto&& pParentSystem = pParentObject->GetComponent<ParticleSystem>()) {
                        m_pSubEmitterParent = pParentSystem.Get();
                        m_pSubEmitterParent->m_requestedEventsMask |= 1U << static_cast<uint32_t>(m_subEmitterEvent);

                        if (m_subEmitterEvent == ParticleSubEmitterEvent::Trail) {
                            const float_t spacing = SR_MAX(m_subEmitterTrailSpacing, 0.01f);
                            auto&& requested = m_pSubEmitterParent->m_requestedTrailSpacing;
                            requested = requested > 0.f ? SR_MIN(requested, spacing) : spacing;
                        }
                    }
                }
            }
        }

        if (pEffect->renderer.sortMode == ParticleSortMode::ByDistance) {
            if (auto&& pRenderScene = TryGetRenderScene()) {
                if (auto&& pCamera = pRenderScene->GetMainCamera()) {
                    m_cameraPosition = pCamera->GetPosition();

                    if (pEffect->main.simulationSpace != ParticleSimulationSpace::World) {
                        const auto localPosition = m_context.emitterInverseMatrix.TransformPoint(m_cameraPosition);
                        m_cameraPosition = SR_MATH_NS::FVector3(localPosition.x, localPosition.y, localPosition.z);
                    }
                }
            }
        }

        /// Не дольше нескольких секунд: догоняющая симуляция идёт в одном кадре
        static constexpr float_t maxCatchupTime = 10.f;
        /// Длинный кадр (загрузка, остановка в отладчике) не догоняется, в отличие от времени вне камеры
        static constexpr float_t maxFrameTime = 0.1f;

        deltaTime = SR_MIN(deltaTime, maxFrameTime);

        const ParticleCullingMode cullingMode = GetCullingMode(*pEffect);

        if (cullingMode != ParticleCullingMode::AlwaysSimulate && !IsVisibleForCulling()) {
            if (cullingMode == ParticleCullingMode::PauseAndCatchup) {
                m_catchupTime = SR_MIN(m_catchupTime + deltaTime, maxCatchupTime);
            }
            return;
        }

        m_simulateTime = deltaTime + m_catchupTime;
        m_catchupTime = 0.f;
    }

    void ParticleSystem::SimulateParticles() {
        SR_TRACY_ZONE;

        auto&& pEffect = m_pUpdateEffect;

        if (!pEffect || m_simulateTime <= 0.f) {
            /// Иначе дочерние эмиттеры повторно получат события прошлого кадра
            m_simulation.ClearEvents();
            return;
        }

        m_isInstancesChanged = true;

        /// Симуляция ограничивает шаг, поэтому долгий пропуск отрабатывается несколькими шагами
        static constexpr float_t maxStep = 0.1f;

        ParticleSimulationContext context = m_context;
        context.eventsMask = m_requestedEventsMask;
        context.trailSpacing = m_requestedTrailSpacing;

        float_t remaining = m_simulateTime;

        do {
            const float_t speed = SR_MAX(pEffect->main.simulationSpeed, 0.001f);
            context.deltaTime = SR_MIN(remaining, maxStep / speed);
            remaining -= context.deltaTime;
            m_simulation.Simulate(*pEffect, context);
        }
        while (remaining > 1e-4f);
    }

    void ParticleSystem::EmitSubEmitterParticles() {
        if (!m_pSubEmitterParent) {
            return;
        }

        auto&& pEffect = m_pUpdateEffect;
        if (!pEffect) {
            return;
        }

        auto&& events = m_pSubEmitterParent->m_simulation.GetEvents(m_subEmitterEvent);
        if (events.GetCount() == 0) {
            return;
        }

        SR_TRACY_ZONE;

        m_isInstancesChanged = true;

        ParticleSpawnOrigin origin;
        origin.inheritVelocity = m_subEmitterInheritVelocity;
        origin.inheritColor = m_subEmitterInheritColor;
        origin.inheritSize = m_subEmitterInheritSize;
        origin.inheritRotation = m_subEmitterInheritRotation;
        origin.inheritLifetime = m_subEmitterInheritLifetime;

        for (uint32_t i = 0; i < events.GetCount(); ++i) {
            origin.position = events.positions[i];
            origin.velocity = events.velocities[i];
            origin.ribbonId = events.sources[i];
            origin.attributes = events.attributes[i];
            m_simulation.EmitAt(*pEffect, m_context, origin, SR_MAX(m_subEmitterCount, 1U));
        }
    }

    void ParticleSystem::PrepareInstances() {
        SR_TRACY_ZONE;

        auto&& pEffect = m_pUpdateEffect;
        if (!pEffect) {
            return;
        }

        /// Границы нужны и замершему эмиттеру: по ним он узнаёт, что снова попал в камеру
        m_pendingBounds = ComputeLocalBounds(*pEffect);

        if (!m_isInstancesChanged) {
            return;
        }

        if (m_simulation.GetParticles().count > 0 || m_filledInstances > 0) {
            FillInstanceData(pEffect);
            m_dirtyFramesMask = SR_UINT32_MAX;
        }
    }

    void ParticleSystem::FinishUpdate() {
        SR_TRACY_ZONE;

        m_requestedEventsMask = 0;
        m_requestedTrailSpacing = 0.f;

        /// Дочерние эмиттеры уже прочитали события Manual этого кадра
        m_simulation.ClearManualEvents();

        if (m_pUpdateEffect && m_pendingBounds != m_bounds) {
            m_bounds = m_pendingBounds;
            SetAABBDirty();
        }

        if (m_pUpdateEffect) {
            const bool isAlive = m_simulation.IsAlive();
            if (m_wasAlive && !isAlive) {
                ApplyStopAction(*m_pUpdateEffect);
            }
            m_wasAlive = isAlive;
        }

        /// Командные буферы кешируются: Draw()/Bind() вызываются только при их перезаписи,
        /// поэтому буфер текущего кадра загружается здесь, каждый кадр
        UpdateBuffers();
    }

    SR_MATH_NS::AABB ParticleSystem::ComputeLocalBounds(const ParticleEffect& effect) const {
        auto&& shape = effect.shape;

        /// Форма излучения входит в границы всегда: иначе пустой эмиттер, замерший вне камеры, не проснётся
        float_t shapeExtent = 0.f;
        if (shape.enabled) {
            shapeExtent = shape.HasRadius() ? shape.radius : 0.f;
            if (shape.shapeType == ParticleShapeType::Box || shape.shapeType == ParticleShapeType::Rectangle) {
                shapeExtent = shape.boxSize.Length() * 0.5f;
            }
            if (shape.shapeType == ParticleShapeType::Mesh && shape.mesh.IsValidMeshId()) {
                auto&& meshBounds = shape.mesh.GetRawMesh()->GetAABB(static_cast<uint32_t>(shape.mesh.GetMeshId()));
                shapeExtent = SR_MAX(meshBounds.min.Length(), meshBounds.max.Length()) + SR_MAX(shape.meshNormalOffset, 0.f);
            }
        }

        const SR_MATH_NS::FVector3 shapeCenter = shape.enabled ? shape.position : SR_MATH_NS::FVector3(0.f, 0.f, 0.f);
        const SR_MATH_NS::FVector3 shapeMargin(shapeExtent + 0.5f, shapeExtent + 0.5f, shapeExtent + 0.5f);
        SR_MATH_NS::AABB bounds(shapeCenter - shapeMargin, shapeCenter + shapeMargin);

        SR_MATH_NS::AABB particleBounds;
        if (m_simulation.ComputeBounds(particleBounds)) {
            if (effect.main.simulationSpace == ParticleSimulationSpace::World) {
                particleBounds = m_context.emitterInverseMatrix.TransformAABB(particleBounds);
            }

            bounds.min = SR_MATH_NS::FVector3(
                SR_MIN(bounds.min.x, particleBounds.min.x),
                SR_MIN(bounds.min.y, particleBounds.min.y),
                SR_MIN(bounds.min.z, particleBounds.min.z)
            );
            bounds.max = SR_MATH_NS::FVector3(
                SR_MAX(bounds.max.x, particleBounds.max.x),
                SR_MAX(bounds.max.y, particleBounds.max.y),
                SR_MAX(bounds.max.z, particleBounds.max.z)
            );
        }

        return bounds;
    }

    const uint32_t* ParticleSystem::SortParticles(const ParticleEffect& effect) {
        const ParticleSortMode sortMode = effect.renderer.sortMode;
        if (sortMode == ParticleSortMode::None) {
            return nullptr;
        }

        SR_TRACY_ZONE;

        auto&& particles = m_simulation.GetParticles();
        const uint32_t count = particles.count;

        if (m_sortIndices.size() < count) {
            m_sortIndices.resize(count);
            m_sortKeys.resize(count);
        }

        for (uint32_t i = 0; i < count; ++i) {
            m_sortIndices[i] = i;

            /// Ключ по возрастанию: первыми рисуются частицы с меньшим ключом, последние оказываются сверху
            switch (sortMode) {
                case ParticleSortMode::ByDistance: {
                    const auto offset = particles.positions[i] - m_cameraPosition;
                    m_sortKeys[i] = -offset.Dot(offset);
                    break;
                }
                case ParticleSortMode::OldestInFront:
                    m_sortKeys[i] = particles.ages[i];
                    break;
                case ParticleSortMode::YoungestInFront:
                    m_sortKeys[i] = -particles.ages[i];
                    break;
                default:
                    m_sortKeys[i] = 0.f;
                    break;
            }
        }

        const float_t* pKeys = m_sortKeys.data();
        std::sort(m_sortIndices.data(), m_sortIndices.data() + count, [pKeys](uint32_t left, uint32_t right) {
            return pKeys[left] < pKeys[right];
        });

        return m_sortIndices.data();
    }

    void ParticleSystem::FillInstanceData(const ParticleEffect* pEffect) {
        SR_TRACY_ZONE;

        if (pEffect && GetRenderMode(*pEffect) == ParticleRenderMode::Ribbon) {
            FillRibbonData(*pEffect);
            return;
        }

        auto&& particles = m_simulation.GetParticles();
        const uint32_t count = SR_MIN(particles.count, m_instanceCapacity);

        float_t* pData = m_instanceData.data();

        const uint32_t* pOrder = pEffect ? SortParticles(*pEffect) : nullptr;
        const bool isMeshMode = m_isMeshMode;
        const uint32_t instanceFloats = GetInstanceFloats();
        const bool hasPreviousState = m_isMeshMotionLayout && particles.IsPreviousStateEnabled();

        for (uint32_t instance = 0; instance < count; ++instance) {
            float_t* pInstance = pData + instance * instanceFloats;
            const uint32_t i = pOrder ? pOrder[instance] : instance;

            auto&& position = particles.positions[i];
            auto&& color = particles.colors[i];
            const auto velocity = particles.velocities[i] + particles.animatedVelocities[i];

            float_t* pPosition = pInstance + ParticlePositionOffset;
            pPosition[0] = position.x;
            pPosition[1] = position.y;
            pPosition[2] = position.z;

            float_t* pParams = pInstance + ParticleParamsOffset;
            pParams[0] = particles.sizes[i];
            pParams[1] = particles.sizesYZ[i].x;
            pParams[2] = particles.rotations[i];
            pParams[3] = particles.frames[i];

            float_t* pColor = pInstance + ParticleColorOffset;
            pColor[0] = color.x;
            pColor[1] = color.y;
            pColor[2] = color.z;
            pColor[3] = color.w;

            /// Мешу скорость не нужна: на её месте поворот вокруг X и Z и размер по Z
            float_t* pMotion = pInstance + ParticleMotionOffset;
            if (isMeshMode) {
                pMotion[0] = particles.rotationsXZ[i].x;
                pMotion[1] = particles.rotationsXZ[i].y;
                pMotion[2] = particles.sizesYZ[i].y;
            }
            else {
                pMotion[0] = velocity.x;
                pMotion[1] = velocity.y;
                pMotion[2] = velocity.z;
            }
            pMotion[3] = particles.ages[i] / particles.lifetimes[i];

            /// Запись прошлого состояния принадлежит другой частице (новая или переставленная удалением) - истории нет
            if (hasPreviousState) {
                const SR_MATH_NS::FVector4 transform(position.x, position.y, position.z, particles.rotations[i]);
                if (particles.previousBirths[i] != particles.births[i]) {
                    particles.previousTransforms[i] = transform;
                    particles.previousRotationsXZ[i] = particles.rotationsXZ[i];
                    particles.previousBirths[i] = particles.births[i];
                }

                auto&& previousTransform = particles.previousTransforms[i];
                float_t* pPreviousTransform = pInstance + ParticlePreviousTransformOffset;
                pPreviousTransform[0] = previousTransform.x;
                pPreviousTransform[1] = previousTransform.y;
                pPreviousTransform[2] = previousTransform.z;
                pPreviousTransform[3] = previousTransform.w;

                float_t* pPreviousRotation = pInstance + ParticlePreviousRotationOffset;
                pPreviousRotation[0] = particles.previousRotationsXZ[i].x;
                pPreviousRotation[1] = particles.previousRotationsXZ[i].y;
                pPreviousRotation[2] = 0.f;
                pPreviousRotation[3] = 1.f;

                particles.previousTransforms[i] = transform;
                particles.previousRotationsXZ[i] = particles.rotationsXZ[i];
            }
        }

        m_filledInstances = count;
    }

    void ParticleSystem::FillRibbonData(const ParticleEffect& effect) {
        SR_TRACY_ZONE;

        m_ribbonBuilder.Build(m_simulation.GetParticles(), effect.renderer.ribbonWidthOverTrail);

        const ParticleRibbonPoint* pPoints = m_ribbonBuilder.GetPoints();
        const uint32_t pointsCount = m_ribbonBuilder.GetPointsCount();

        float_t* pData = m_instanceData.data();
        uint32_t vertex = 0;

        for (uint32_t segment = 1; segment < pointsCount; ++segment) {
            if (pPoints[segment].isRibbonStart) {
                continue;
            }

            if (vertex + ParticleRibbonSegmentVertices > m_instanceCapacity) {
                break;
            }

            for (uint32_t corner = 0; corner < ParticleRibbonSegmentVertices; ++corner) {
                auto&& point = pPoints[segment - 1 + ParticleRibbonSegmentPoints[corner]];
                float_t* pVertex = pData + vertex * GetInstanceFloats();

                float_t* pPosition = pVertex + ParticlePositionOffset;
                pPosition[0] = point.position.x;
                pPosition[1] = point.position.y;
                pPosition[2] = point.position.z;

                /// width, сторона ленты -0.5 или 0.5, U вдоль ленты, кадр
                float_t* pParams = pVertex + ParticleParamsOffset;
                pParams[0] = point.width;
                pParams[1] = ParticleRibbonSegmentSides[corner];
                pParams[2] = point.u;
                pParams[3] = point.frame;

                float_t* pColor = pVertex + ParticleColorOffset;
                pColor[0] = point.color.x;
                pColor[1] = point.color.y;
                pColor[2] = point.color.z;
                pColor[3] = point.color.w;

                float_t* pMotion = pVertex + ParticleMotionOffset;
                pMotion[0] = point.tangent.x;
                pMotion[1] = point.tangent.y;
                pMotion[2] = point.tangent.z;
                pMotion[3] = point.age01;

                ++vertex;
            }
        }

        m_filledInstances = vertex;
    }

    ParticleRenderMode ParticleSystem::GetRenderMode(const ParticleEffect& effect) {
        return effect.renderer.renderMode;
    }

    bool ParticleSystem::IsMeshMode() const {
        auto&& pEffect = GetEffect();
        return pEffect && GetRenderMode(*pEffect) == ParticleRenderMode::Mesh && IsValidMeshId();
    }

    bool ParticleSystem::IsRibbonMode() const {
        auto&& pEffect = GetEffect();
        return pEffect && GetRenderMode(*pEffect) == ParticleRenderMode::Ribbon;
    }

    uint32_t ParticleSystem::GetBufferCapacity(const ParticleEffect& effect) {
        const uint32_t maxParticles = SR_MAX(effect.main.maxParticles, 1U);
        if (GetRenderMode(effect) == ParticleRenderMode::Ribbon) {
            return maxParticles * ParticleRibbonSegmentVertices;
        }
        return maxParticles;
    }

    uint64_t ParticleSystem::GetRenderParamsHash() const {
        auto&& pEffect = GetEffect();
        if (!pEffect) {
            return 0;
        }

        auto&& renderer = pEffect->renderer;
        auto&& sheet = pEffect->textureSheetAnimation;

        uint64_t hash = 0;
        hash = SR_UTILS_NS::HashCombine(static_cast<uint32_t>(GetRenderMode(*pEffect)), hash);
        hash = SR_UTILS_NS::HashCombine(renderer.lengthScale, hash);
        hash = SR_UTILS_NS::HashCombine(renderer.velocityScale, hash);
        hash = SR_UTILS_NS::HashCombine(sheet.enabled ? sheet.tilesX : 1U, hash);
        hash = SR_UTILS_NS::HashCombine(sheet.enabled ? sheet.tilesY : 1U, hash);
        hash = SR_UTILS_NS::HashCombine(sheet.frameBlending, hash);
        hash = SR_UTILS_NS::HashCombine(static_cast<uint32_t>(pEffect->main.simulationSpace), hash);

        return hash;
    }

    uint32_t ParticleSystem::GetFramesCount() const {
        auto&& pPipeline = TryGetPipeline();
        const uint32_t framesCount = pPipeline ? pPipeline->GetSwapchainImagesCount() : 0;
        /// На бэкендах без свапчейна (headless, WebGPU) кадр всегда один
        return SR_MATH_NS::Clamp<uint32_t>(framesCount, 1, static_cast<uint32_t>(m_VBOs.size()));
    }

    uint32_t ParticleSystem::GetCurrentFrameSlot() const {
        auto&& pPipeline = TryGetPipeline();
        const uint32_t frameIndex = pPipeline ? pPipeline->GetCurrentImageIndex() : 0;
        const uint32_t framesCount = GetFramesCount();

        if (frameIndex >= framesCount) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("ParticleSystem::GetCurrentFrameSlot() : frame index out of range! Index: {}, count: {}", frameIndex, framesCount);
            return 0;
        }

        return frameIndex;
    }

    void ParticleSystem::AllocateInstanceBuffers(uint32_t capacity) {
        SR_TRACY_ZONE;

        auto&& pPipeline = TryGetPipeline();
        if (!pPipeline) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        m_instanceCapacity = capacity;
        m_filledInstances = 0;
        m_instanceData.clear();
        m_instanceData.resize(static_cast<uint64_t>(capacity) * GetInstanceFloats(), 0.f);

        FillInstanceData(GetEffect());

        /// Буферы выделяются сразу для всех кадров: GetVBO() должен возвращать стабильный идентификатор,
        /// RenderQueue использует его как ключ сортировки и удаления
        const uint64_t size = m_instanceData.size() * sizeof(float_t);
        const uint32_t framesCount = GetFramesCount();

        for (uint32_t i = 0; i < framesCount; ++i) {
            m_VBOs[i] = pPipeline->AllocateVBO(m_VBOs[i], size, m_instanceData.data());

            if (m_VBOs[i] == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
                SR_ERROR("ParticleSystem::AllocateInstanceBuffers() : failed to allocate VBO for frame {}!", i);
                m_hasErrors = true;
                return;
            }

            WriteIndirectArguments(i);

            if (m_indirectVBOs[i] == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
                SR_ERROR("ParticleSystem::AllocateInstanceBuffers() : failed to allocate indirect buffer for frame {}!", i);
                m_hasErrors = true;
                return;
            }
        }

        m_dirtyFramesMask = 0;
    }

    void ParticleSystem::FreeInstanceBuffers() {
        auto&& pPipeline = TryGetPipeline();

        for (auto&& VBO : m_VBOs) {
            if (VBO != SR_ID_INVALID && pPipeline) {
                pPipeline->FreeVBO(&VBO);
            }
            VBO = SR_ID_INVALID;
        }

        for (auto&& VBO : m_indirectVBOs) {
            if (VBO != SR_ID_INVALID && pPipeline) {
                pPipeline->FreeVBO(&VBO);
            }
            VBO = SR_ID_INVALID;
        }

        m_instanceCapacity = 0;
    }

    uint32_t ParticleSystem::GetInstanceFloats() const noexcept {
        return m_isMeshMotionLayout ? ParticleMeshMotionFloats : ParticleInstanceFloats;
    }

    uint32_t ParticleSystem::GetDrawElementsCount() const {
        if (IsMeshMode()) {
            return static_cast<uint32_t>(GetRawMesh()->GetIndices(GetMeshId()).size());
        }
        return 6;
    }

    void ParticleSystem::WriteIndirectArguments(uint32_t frameSlot) {
        auto&& pPipeline = TryGetPipeline();
        if (!pPipeline) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        /// Раскладка VkDrawIndexedIndirectCommand. Неиндексированная отрисовка читает первые четыре поля,
        /// и нулевой vertexOffset там служит её firstInstance
        std::array<uint32_t, 5> arguments = { GetDrawElementsCount(), m_filledInstances, 0, 0, 0 };

        if (IsRibbonMode()) {
            arguments[0] = m_filledInstances;
            arguments[1] = 1;
        }

        m_indirectVBOs[frameSlot] = pPipeline->AllocateVBO(m_indirectVBOs[frameSlot], sizeof(arguments), arguments.data());
    }

    void ParticleSystem::UpdateBuffers() {
        auto&& pPipeline = TryGetPipeline();
        if (!pPipeline) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        if (m_VBOs[0] == SR_ID_INVALID) {
            auto&& pEffect = GetEffect();
            AllocateInstanceBuffers(pEffect ? GetBufferCapacity(*pEffect) : 1U);
        }

        /// Обновляется только буфер текущего кадра, и только его заполненная часть: число элементов для GPU
        /// задают аргументы непрямой отрисовки. Запись идёт прямо в живой буфер, его не читает ни один кадр в полёте
        const uint32_t frameSlot = GetCurrentFrameSlot();
        const uint32_t frameBit = 1U << frameSlot;

        if ((m_dirtyFramesMask & frameBit) != 0 && m_VBOs[frameSlot] != SR_ID_INVALID) {
            const uint64_t filledSize = static_cast<uint64_t>(SR_MIN(m_filledInstances, m_instanceCapacity)) * GetInstanceFloats() * sizeof(float_t);
            if (filledSize > 0 && !pPipeline->WriteVBO(m_VBOs[frameSlot], m_instanceData.data(), filledSize)) {
                m_VBOs[frameSlot] = pPipeline->AllocateVBO(m_VBOs[frameSlot], m_instanceData.size() * sizeof(float_t), m_instanceData.data());
            }
            WriteIndirectArguments(frameSlot);
            m_dirtyFramesMask &= ~frameBit;
        }

        if (m_isGeometryDirty && IsValidMeshId()) {
            if (m_geometryIBO != SR_ID_INVALID) {
                pPipeline->FreeIBO(&m_geometryIBO);
            }

            auto&& meshBuffer = GetVertexBuffer(ParticleGeometryLayout);
            auto&& indices = GetRawMesh()->GetIndices(GetMeshId());

            m_geometryVBO = pPipeline->AllocateVBO(m_geometryVBO, meshBuffer.GetDataSize(), meshBuffer.GetRawData());
            m_geometryIBO = pPipeline->AllocateIBO(indices.data(), sizeof(uint32_t), indices.size(), m_geometryVBO);
            m_isGeometryDirty = false;
        }
    }

    void ParticleSystem::Draw() {
        UpdateBuffers();

        if (m_instanceCapacity == 0) {
            return;
        }

        /// Число инстансов читается GPU из буфера при каждом исполнении закешированного командного буфера
        const int32_t indirectVBO = m_indirectVBOs[GetCurrentFrameSlot()];
        if (indirectVBO == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        auto&& pPipeline = GetPipeline();

        const bool isMeshMode = IsMeshMode();

        if (isMeshMode) {
            pPipeline->BindVBO(m_geometryVBO, 1, VertexInputRate::Vertex);
            pPipeline->BindIBO(m_geometryIBO);
        }

        DrawIndirect(indirectVBO);

        if (isMeshMode) {
            pPipeline->BindVBO(SR_ID_INVALID, 1, VertexInputRate::Vertex);
        }
    }

    void ParticleSystem::DrawIndirect(int32_t indirectVBO) {
        auto&& pPipeline = GetPipeline();

        pPipeline->SetDrawIndirectBuffer(indirectVBO);

        /// Проход теней рисует все каскады одним вызовом, выбирая каскад номером инстанса. Номер инстанса
        /// занят частицами, поэтому каскады рисуются отдельными вызовами с номером в push-константе
        const uint32_t layersCount = pPipeline->GetDrawInstancesCount();
        const uint32_t firstLayer = pPipeline->GetDrawInstancesStart();
        auto&& pShader = pPipeline->GetCurrentShader();
        const bool isLayered = layersCount > 1 && pShader;

        if (isLayered) {
            pShader->SetConstInt(SHADER_PC_SHADOW_CASCADE_INDEX, static_cast<int32_t>(firstLayer));
        }

        DrawRenderObject(this, GetDrawElementsCount(), m_virtualUBO, m_virtualDescriptor, m_dirtyMaterial, m_hasErrors);

        if (isLayered && !m_hasErrors) {
            const bool isIndexed = GetIBO().has_value();

            for (uint32_t layer = firstLayer + 1; layer < firstLayer + layersCount; ++layer) {
                pShader->SetConstInt(SHADER_PC_SHADOW_CASCADE_INDEX, static_cast<int32_t>(layer));
                pShader->FlushConstants();

                if (isIndexed) {
                    pPipeline->DrawIndices(GetDrawElementsCount());
                }
                else {
                    pPipeline->Draw(GetDrawElementsCount());
                }
            }
        }

        if (isLayered) {
            /// Значение прохода для слоя со всеми каскадами
            pShader->SetConstInt(SHADER_PC_SHADOW_CASCADE_INDEX, -1);
        }

        pPipeline->SetDrawIndirectBuffer(SR_ID_INVALID);
    }

    bool ParticleSystem::Bind() {
        UpdateBuffers();

        const int32_t VBO = m_VBOs[GetCurrentFrameSlot()];
        if (VBO == SR_ID_INVALID) {
            return false;
        }

        GetPipeline()->BindVBO(VBO, 0, IsRibbonMode() ? VertexInputRate::Vertex : VertexInputRate::Instance);
        return true;
    }

    SR_UTILS_NS::Optional<int32_t> ParticleSystem::GetVBO() const {
        const_cast<ParticleSystem&>(*this).UpdateBuffers();

        /// Ключ сортировки и удаления в RenderQueue обязан быть стабильным, поэтому всегда буфер нулевого кадра.
        /// Буфер текущего кадра привязывается в Bind()
        if (m_VBOs[0] == SR_ID_INVALID) {
            return {};
        }

        return m_VBOs[0];
    }

    SR_UTILS_NS::Optional<int32_t> ParticleSystem::GetIBO() const {
        if (!IsMeshMode()) {
            return SR_UTILS_NS::NullOpt;
        }

        const_cast<ParticleSystem&>(*this).UpdateBuffers();

        if (m_geometryIBO == SR_ID_INVALID) {
            return SR_UTILS_NS::NullOpt;
        }

        return m_geometryIBO;
    }

    SR_UTILS_NS::VertexLayoutDescriptionsRef ParticleSystem::GetShaderVertexLayoutDescriptions() const noexcept {
        if (IsMeshMode()) {
            if (m_isMeshMotionLayout) {
                static const std::array<SR_UTILS_NS::VertexLayoutDescription, 2> motionLayouts = { ParticleMeshMotionLayout, ParticleGeometryLayout };
                return SR_UTILS_NS::VertexLayoutDescriptionsRef(motionLayouts);
            }
            static const std::array<SR_UTILS_NS::VertexLayoutDescription, 2> layouts = { ParticleInstanceLayout, ParticleGeometryLayout };
            return SR_UTILS_NS::VertexLayoutDescriptionsRef(layouts);
        }
        if (IsRibbonMode()) {
            return SR_UTILS_NS::VertexLayoutDescriptionsRef(ParticleRibbonLayout);
        }
        return SR_UTILS_NS::VertexLayoutDescriptionsRef(ParticleInstanceLayout);
    }

    void ParticleSystem::UseMaterial(SR_GTYPES_NS::Shader& shader) {
        Super::UseMaterial(shader);
        UseModelMatrix(shader);

        static const SR_UTILS_NS::StringAtom renderModeId = "PARTICLE_RENDER_MODE";
        static const SR_UTILS_NS::StringAtom sheetId = "PARTICLE_SHEET";
        static const SR_UTILS_NS::StringAtom stretchId = "PARTICLE_STRETCH";

        auto&& pEffect = GetEffect();
        if (!pEffect) {
            return;
        }

        auto&& renderer = pEffect->renderer;
        auto&& sheet = pEffect->textureSheetAnimation;

        const ParticleRenderMode renderMode = GetRenderMode(*pEffect) == ParticleRenderMode::Mesh && !IsMeshMode()
            ? ParticleRenderMode::Billboard
            : GetRenderMode(*pEffect);

        shader.SetInt(renderModeId, static_cast<int32_t>(renderMode));
        shader.SetVec4(sheetId, SR_MATH_NS::FVector4(
            sheet.enabled ? static_cast<float_t>(SR_MAX(sheet.tilesX, 1U)) : 1.f,
            sheet.enabled ? static_cast<float_t>(SR_MAX(sheet.tilesY, 1U)) : 1.f,
            sheet.enabled && sheet.frameBlending ? 1.f : 0.f,
            0.f
        ));
        shader.SetVec4(stretchId, SR_MATH_NS::FVector4(renderer.lengthScale, renderer.velocityScale, 0.f, 0.f));
    }

    void ParticleSystem::UseModelMatrix(SR_GTYPES_NS::Shader& shader) {
        Super::UseModelMatrix(shader);

        auto&& pEffect = GetEffect();
        const bool isWorldSpace = pEffect && pEffect->main.simulationSpace == ParticleSimulationSpace::World;

        if (isWorldSpace) {
            shader.SetMat4(SHADER_MODEL_MATRIX, SR_MATH_NS::Matrix4x4::Identity());
        }
        else if (auto&& pTransform = GetTransform()) SR_LIKELY_ATTRIBUTE {
            shader.SetMat4(SHADER_MODEL_MATRIX, pTransform->GetMatrix());
        }
    }

    void ParticleSystem::OnEnable() {
        Super::OnEnable();

        if (auto&& pRenderScene = TryGetRenderScene()) {
            pRenderScene->GetParticleUpdater().Register(this);
        }

        if (m_playOnEnable) {
            m_effectRevision = m_effect.GetRevision();
            Restart();
        }
    }

    void ParticleSystem::OnDisable() {
        if (auto&& pRenderScene = TryGetRenderScene()) {
            pRenderScene->GetParticleUpdater().Unregister(this);
        }

        m_simulation.Stop(true);
        m_filledInstances = 0;
        m_dirtyFramesMask = SR_UINT32_MAX;
        m_wasAlive = false;
        m_hasLastEmitterPosition = false;

        Super::OnDisable();
    }

    void ParticleSystem::OnDestroy() {
        if (auto&& pRenderScene = TryGetRenderScene()) {
            pRenderScene->GetParticleUpdater().Unregister(this);
        }

        Super::OnDestroy();
    }

    void ParticleSystem::OnOriginShifted(const SR_MATH_NS::FVector3& delta) {
        /// Частицы в мировых координатах не связаны с трансформом и сдвигаются вместе с миром сами
        auto&& pEffect = GetEffect();
        if (pEffect && pEffect->main.simulationSpace == ParticleSimulationSpace::World) {
            m_simulation.Translate(-delta);
        }

        /// Иначе сдвиг мира будет принят за движение эмиттера
        m_lastEmitterPosition -= delta;

        Super::OnOriginShifted(delta);
    }

    void ParticleSystem::FreeVideoMemory() {
        Super::FreeVideoMemory();

        FreeInstanceBuffers();

        auto&& pPipeline = TryGetPipeline();

        if (m_geometryVBO != SR_ID_INVALID && pPipeline) {
            pPipeline->FreeVBO(&m_geometryVBO);
        }

        if (m_geometryIBO != SR_ID_INVALID && pPipeline) {
            pPipeline->FreeIBO(&m_geometryIBO);
        }

        m_isGeometryDirty = true;

        auto&& uboManager = Memory::UBOManager::Instance();
        auto&& descriptorManager = SR_GRAPH_NS::DescriptorManager::Instance();

        if (m_virtualUBO != SR_ID_INVALID && !uboManager.FreeUBO(&m_virtualUBO)) {
            SR_ERROR("ParticleSystem::FreeVideoMemory() : failed to free virtual uniform buffer object!");
        }

        if (m_virtualDescriptor != SR_ID_INVALID && !descriptorManager.FreeDescriptorSet(&m_virtualDescriptor)) {
            SR_ERROR("ParticleSystem::FreeVideoMemory() : failed to free virtual descriptor set!");
        }
    }

    void ParticleSystem::OnRawMeshChanged() {
        IRawMeshHolder::OnRawMeshChanged();
        m_isGeometryDirty = true;
        m_dirtyFramesMask = SR_UINT32_MAX;
        ReRegisterRenderObject();
        MarkMaterialDirty();
    }
}
