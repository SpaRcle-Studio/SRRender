//
// Created by Monika on 11.04.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_SYSTEM_H
#define SR_ENGINE_GRAPHICS_PARTICLE_SYSTEM_H

#include <Graphics/Particles/ParticleSimulation.h>
#include <Graphics/Particles/ParticleRibbon.h>
#include <Graphics/Types/IRenderComponent.h>
#include <Graphics/Types/Geometry/IndexedMesh.h>

#include <Utils/Resources/AssetSlot.h>
#include <Utils/Types/IRawMeshHolder.h>

namespace SR_GRAPH_NS {
    struct Frustum;

    /// Один эмиттер. Эффект из нескольких эмиттеров собирается иерархией объектов.
    /// @category(Render.Particles)
    class SR_GRAPHICS_DLL_API ParticleSystem : public SR_GTYPES_NS::IRenderComponent, public SR_HTYPES_NS::IRawMeshHolder {
        SR_CLASS()
        using Super = SR_GTYPES_NS::IRenderComponent;
    public:
        ParticleSystem();

    public:
        /// @method
        void Play();
        /// @method
        void Stop();
        /// @method
        void Pause();
        /// @method
        void Clear();
        /// @method
        void Restart();
        /// @method
        void Emit(uint32_t count);
        /// Частицы формы эмиттера, перенесённые в точку position (мировые координаты); velocity добавляется к их скорости
        /// @method
        void EmitAt(const SR_MATH_NS::FVector3& position, const SR_MATH_NS::FVector3& velocity, uint32_t count);
        /// Событие Manual от частицы particleIndex для дочерних эмиттеров с этим событием
        /// @method
        void TriggerSubEmitter(uint32_t particleIndex);

        /// Множитель частоты излучения (rateOverTime, rateOverDistance) поверх эффекта: интенсивность
        /// излучения меняется без правки общего ассета эффекта
        /// @method
        void SetEmissionScale(float_t scale) noexcept { m_emissionScale = SR_MAX(scale, 0.f); }
        /// @method @evaluate
        SR_NODISCARD float_t GetEmissionScale() const noexcept { return m_emissionScale; }

        /// @method @evaluate
        SR_NODISCARD bool IsPlaying() const noexcept { return m_simulation.IsPlaying(); }
        /// @method @evaluate
        SR_NODISCARD bool IsEmitting() const noexcept { return m_simulation.IsEmitting(); }
        /// @method @evaluate
        SR_NODISCARD bool IsAlive() const noexcept { return m_simulation.IsAlive(); }
        /// @method @evaluate
        SR_NODISCARD uint32_t GetParticleCount() const noexcept { return m_simulation.GetParticles().count; }

        /// Доступ к частицам по номеру 0..GetParticleCount()-1. Номера действительны до следующего обновления частиц:
        /// погибшую частицу заменяет последняя. Координаты и скорости - мировые
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetParticlePosition(uint32_t index) const;
        /// @method
        void SetParticlePosition(uint32_t index, const SR_MATH_NS::FVector3& position);
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FVector3 GetParticleVelocity(uint32_t index) const;
        /// @method
        void SetParticleVelocity(uint32_t index, const SR_MATH_NS::FVector3& velocity);
        /// Текущий цвет с модулями цвета
        /// @method @evaluate
        SR_NODISCARD SR_MATH_NS::FColor GetParticleColor(uint32_t index) const;
        /// Начальный цвет: модули цвета дальше умножают его
        /// @method
        void SetParticleColor(uint32_t index, const SR_MATH_NS::FColor& color);
        /// Текущий размер по оси X с модулями размера
        /// @method @evaluate
        SR_NODISCARD float_t GetParticleSize(uint32_t index) const;
        /// Начальный размер по всем осям: модули размера дальше умножают его
        /// @method
        void SetParticleSize(uint32_t index, float_t size);
        /// @method @evaluate
        SR_NODISCARD float_t GetParticleRemainingLifetime(uint32_t index) const;
        /// @method
        void SetParticleRemainingLifetime(uint32_t index, float_t seconds);
        /// Частица погибнет на следующем обновлении, с событием Death
        /// @method
        void KillParticle(uint32_t index);

        void SetSubEmitter(ParticleSubEmitterEvent event, uint32_t count, float_t inheritVelocity);

        SR_NODISCARD SR_UTILS_NS::AssetSlot& GetEffectSlot() noexcept { return m_effect; }
        SR_NODISCARD ParticleEffect* GetEffect() const;

        /// Обновление разбито на фазы ParticleUpdater: Prepare, EmitSubEmitterParticles и Finish вызываются
        /// последовательно, SimulateParticles и PrepareInstances - параллельно для разных эмиттеров.
        void PrepareUpdate(float_t deltaTime, const SR_UTILS_NS::Vector<ParticleForceFieldData>* pForceFields);
        void SimulateParticles();
        void EmitSubEmitterParticles();
        void PrepareInstances();
        void FinishUpdate();

        void Simulate(float_t deltaTime);

    public:
        void OnEnable() override;
        void OnDisable() override;
        void OnDestroy() override;
        void OnOriginShifted(const SR_MATH_NS::FVector3& delta) override;
        SR_NODISCARD bool ExecuteInEditMode() const override { return true; }

        void FreeVideoMemory() override;
        bool Bind() override;
        void Draw() override;

        void UseMaterial(SR_GTYPES_NS::Shader& shader) override;
        void UseModelMatrix(SR_GTYPES_NS::Shader& shader) override;

        void OnRawMeshChanged() override;

        SR_NODISCARD SR_UTILS_NS::Optional<int32_t> GetVBO() const override;
        SR_NODISCARD SR_UTILS_NS::Optional<int32_t> GetIBO() const override;
        SR_NODISCARD int32_t GetVirtualUBO() const override { return m_virtualUBO; }
        SR_NODISCARD SR_UTILS_NS::VertexLayoutDescriptionsRef GetShaderVertexLayoutDescriptions() const noexcept override;

        SR_NODISCARD bool IsSupportShadows() const override { return true; }
        SR_NODISCARD const SR_MATH_NS::AABB* GetCustomBounds() const override { return &m_bounds; }
        SR_NODISCARD FrustumCullingType GetFrustumCullingType() const noexcept override { return FrustumCullingType::AABB; }

    private:
        SR_NODISCARD static ParticleRenderMode GetRenderMode(const ParticleEffect& effect);
        SR_NODISCARD bool IsMeshMode() const;
        SR_NODISCARD bool IsRibbonMode() const;
        /// Ёмкость буфера в элементах: инстансах, а в режиме Ribbon - вершинах
        SR_NODISCARD static uint32_t GetBufferCapacity(const ParticleEffect& effect);
        SR_NODISCARD bool IsVisibleForCulling() const;
        /// Виден ли хотя бы один эмиттер объекта и его потомков
        SR_NODISCARD static bool IsEffectVisible(SR_UTILS_NS::SceneObject& object, const Frustum& frustum);
        SR_NODISCARD ParticleCullingMode GetCullingMode(const ParticleEffect& effect) const;
        SR_NODISCARD SR_MATH_NS::AABB ComputeLocalBounds(const ParticleEffect& effect) const;
        SR_NODISCARD const uint32_t* SortParticles(const ParticleEffect& effect);
        SR_NODISCARD ParticleSimulationContext MakeContext(float_t deltaTime) const;
        SR_NODISCARD uint64_t GetRenderParamsHash() const;
        /// Частица index существует, а эффект задан
        SR_NODISCARD bool IsValidParticle(uint32_t index) const;
        SR_NODISCARD bool IsWorldSpace() const;
        /// Перевод из мировых координат в пространство симуляции и обратно
        SR_NODISCARD SR_MATH_NS::FVector3 ToSimulationPosition(const SR_MATH_NS::FVector3& position) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ToSimulationDirection(const SR_MATH_NS::FVector3& direction) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ToWorldPosition(const SR_MATH_NS::FVector3& position) const;
        SR_NODISCARD SR_MATH_NS::FVector3 ToWorldDirection(const SR_MATH_NS::FVector3& direction) const;
        void UpdateEmitterVelocity(float_t deltaTime);
        void UpdateMeshShape(const ParticleEffect& effect);
        void ApplyStopAction(const ParticleEffect& effect);
        SR_NODISCARD uint32_t GetFramesCount() const;
        SR_NODISCARD uint32_t GetCurrentFrameSlot() const;

        SR_NODISCARD uint32_t GetDrawElementsCount() const;
        SR_NODISCARD uint32_t GetInstanceFloats() const noexcept;
        void DrawIndirect(int32_t indirectVBO);
        void UpdateBuffers();
        void WriteIndirectArguments(uint32_t frameSlot);
        void AllocateInstanceBuffers(uint32_t capacity);
        void FreeInstanceBuffers();
        void FillInstanceData(const ParticleEffect* pEffect);
        void FillRibbonData(const ParticleEffect& effect);

    private:
        /// @virtualProperty(geometryName) @getter(GetGeometryName) @dontSave @readOnly
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(meshPath) @getter(GetMeshPath) @setter(SetRawMesh)
        /// @customArgs(pick: enabled, filter name: Meshes, relative: resources)
        /// @customArg(filter value: fbx,blend,obj,pmx,stl,dae)
        SR_VIRTUAL_PROPERTY
        /// @virtualProperty(meshId) @getter(GetMeshId) @setter(SetMeshId)
        SR_VIRTUAL_PROPERTY

        /// @property
        SR_UTILS_NS::AssetSlot m_effect;
        /// @property
        bool m_playOnEnable = true;
        /// @property @drag(0.01f) @range(0.f, 1000.f) @tooltip(Множитель частоты излучения эффекта: rateOverTime и rateOverDistance)
        float_t m_emissionScale = 1.f;
        /// @property @tooltip(Событие эмиттера на родительском объекте, по которому рождаются частицы этого эмиттера. Собственное излучение при этом выключено)
        ParticleSubEmitterEvent m_subEmitterEvent = ParticleSubEmitterEvent::None;
        /// @property @range(1, 1000) @condition(This.m_subEmitterEvent != ParticleSubEmitterEvent::None) @tooltip(Частиц на одно событие)
        uint32_t m_subEmitterCount = 1;
        /// @property @drag(0.01f) @range(0.f, 1.f) @condition(This.m_subEmitterEvent != ParticleSubEmitterEvent::None) @tooltip(Доля скорости родительской частицы, передаваемая новым)
        float_t m_subEmitterInheritVelocity = 0.f;
        /// @property @drag(0.01f) @range(0.01f, 100.f) @condition(This.m_subEmitterEvent == ParticleSubEmitterEvent::Trail)
        /// @tooltip(Расстояние между точками шлейфа вдоль пути родительской частицы, м)
        float_t m_subEmitterTrailSpacing = 0.1f;
        /// @property @condition(This.m_subEmitterEvent != ParticleSubEmitterEvent::None) @tooltip(Начальный цвет умножается на цвет родительской частицы)
        bool m_subEmitterInheritColor = false;
        /// @property @condition(This.m_subEmitterEvent != ParticleSubEmitterEvent::None) @tooltip(Начальный размер умножается на размер родительской частицы)
        bool m_subEmitterInheritSize = false;
        /// @property @condition(This.m_subEmitterEvent != ParticleSubEmitterEvent::None) @tooltip(К начальному повороту добавляется поворот родительской частицы)
        bool m_subEmitterInheritRotation = false;
        /// @property @condition(This.m_subEmitterEvent != ParticleSubEmitterEvent::None) @tooltip(Время жизни умножается на оставшуюся долю жизни родительской частицы)
        bool m_subEmitterInheritLifetime = false;

        ParticleSimulation m_simulation;
        ParticleMeshShape m_meshShape;
        SR_MATH_NS::FVector3 m_lastEmitterPosition;
        SR_MATH_NS::FVector3 m_emitterVelocity;
        bool m_hasLastEmitterPosition = false;
        /// Эффект был жив в прошлом обновлении: его окончание запускает stopAction
        bool m_wasAlive = false;
        ParticleSimulationContext m_context;
        /// Эффект текущего обновления: параллельные фазы не обращаются к AssetSlot
        ParticleEffect* m_pUpdateEffect = nullptr;
        ParticleSystem* m_pSubEmitterParent = nullptr;
        bool m_isInstancesChanged = false;
        /// Биты ParticleSubEmitterEvent, запрошенные дочерними эмиттерами на текущий кадр
        uint32_t m_requestedEventsMask = 0;
        /// Наименьший шаг шлейфа среди дочерних эмиттеров с событием Trail, 0 - не запрошен
        float_t m_requestedTrailSpacing = 0.f;
        float_t m_simulateTime = 0.f;
        float_t m_catchupTime = 0.f;

        SR_MATH_NS::AABB m_bounds;
        SR_MATH_NS::AABB m_pendingBounds;
        /// Камера в пространстве симуляции, для сортировки по расстоянию
        SR_MATH_NS::FVector3 m_cameraPosition;
        SR_UTILS_NS::Vector<uint32_t> m_sortIndices;
        SR_UTILS_NS::Vector<float_t> m_sortKeys;
        uint64_t m_effectRevision = SR_UINT64_MAX;
        uint64_t m_renderParamsHash = 0;
        bool m_isMeshMode = false;
        bool m_isRibbonMode = false;
        /// Меш при включённых векторах движения: инстанс с прошлым состоянием частицы (своя раскладка и шаг)
        bool m_isMeshMotionLayout = false;
        ParticleRibbonBuilder m_ribbonBuilder;

        /// В режиме Ribbon - вершины лент, а не инстансы
        uint32_t m_instanceCapacity = 0;
        uint32_t m_filledInstances = 0;
        SR_UTILS_NS::Vector<float_t> m_instanceData;

        /// Свой буфер на каждый кадр свапчейна: в буфер кадра, который ещё читает GPU, писать нельзя.
        std::array<int32_t, SR_MAX_FRAMES_IN_FLIGHT> m_VBOs;
        /// Аргументы непрямой отрисовки по кадрам: командный буфер кешируется, а число живых частиц меняется каждый кадр
        std::array<int32_t, SR_MAX_FRAMES_IN_FLIGHT> m_indirectVBOs;
        uint32_t m_dirtyFramesMask = 0;
        bool m_isInstanceBufferDirty = true;

        int32_t m_virtualUBO = SR_ID_INVALID;
        int32_t m_virtualDescriptor = SR_ID_INVALID;

        int32_t m_geometryVBO = SR_ID_INVALID;
        int32_t m_geometryIBO = SR_ID_INVALID;
        bool m_isGeometryDirty = true;

    };
}

#endif //SR_ENGINE_GRAPHICS_PARTICLE_SYSTEM_H
