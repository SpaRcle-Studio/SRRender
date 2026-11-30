//
// Created by Monika on 11.04.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PARTICLE_SYSTEM_H
#define SR_ENGINE_GRAPHICS_PARTICLE_SYSTEM_H

#include <Graphics/Particles/ParticleSimulation.h>
#include <Graphics/Types/IRenderComponent.h>
#include <Graphics/Types/Geometry/IndexedMesh.h>

#include <Utils/Resources/AssetSlot.h>
#include <Utils/Types/IRawMeshHolder.h>

namespace SR_GRAPH_NS {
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

        /// @method @evaluate
        SR_NODISCARD bool IsPlaying() const noexcept { return m_simulation.IsPlaying(); }
        /// @method @evaluate
        SR_NODISCARD bool IsEmitting() const noexcept { return m_simulation.IsEmitting(); }
        /// @method @evaluate
        SR_NODISCARD bool IsAlive() const noexcept { return m_simulation.IsAlive(); }
        /// @method @evaluate
        SR_NODISCARD uint32_t GetParticleCount() const noexcept { return m_simulation.GetParticles().count; }

        SR_NODISCARD SR_UTILS_NS::AssetSlot& GetEffectSlot() noexcept { return m_effect; }
        SR_NODISCARD ParticleEffect* GetEffect() const;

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
        SR_NODISCARD std::optional<int32_t> GetIBO() const override;
        SR_NODISCARD int32_t GetVirtualUBO() const override { return m_virtualUBO; }
        SR_NODISCARD SR_UTILS_NS::VertexLayoutDescriptionsRef GetShaderVertexLayoutDescriptions() const noexcept override;

    private:
        SR_NODISCARD bool IsMeshMode() const;
        SR_NODISCARD ParticleSimulationContext MakeContext(float_t deltaTime) const;
        SR_NODISCARD uint64_t GetRenderParamsHash() const;
        SR_NODISCARD uint32_t GetFramesCount() const;
        SR_NODISCARD uint32_t GetCurrentFrameSlot() const;

        void UpdateBuffers();
        void AllocateInstanceBuffers(uint32_t capacity);
        void FreeInstanceBuffers();
        void FillInstanceData();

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

        ParticleSimulation m_simulation;
        uint64_t m_effectRevision = SR_UINT64_MAX;
        uint64_t m_renderParamsHash = 0;
        bool m_isMeshMode = false;

        /// Число инстансов запекается в кешируемый командный буфер, поэтому рисуется вся ёмкость,
        /// а мёртвые слоты гасятся нулевым размером.
        uint32_t m_instanceCapacity = 0;
        uint32_t m_filledInstances = 0;
        SR_UTILS_NS::Vector<float_t> m_instanceData;

        /// Свой буфер на каждый кадр свапчейна: в буфер кадра, который ещё читает GPU, писать нельзя.
        std::array<int32_t, SR_MAX_FRAMES_IN_FLIGHT> m_VBOs;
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
