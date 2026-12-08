//
// Created by Monika on 08.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_LOCAL_SHADOW_MAP_PASS_H
#define SR_ENGINE_GRAPHICS_LOCAL_SHADOW_MAP_PASS_H

#include <Graphics/Pass/MeshDrawerPass.h>
#include <Graphics/Pass/FrameBufferPass.h>

namespace SR_GRAPH_NS {
    /// Нужен gl_Layer из вершинного шейдера (Pipeline::IsShaderViewportIndexLayerSupported)
    class LocalShadowMapPass : public MeshDrawerPass {
        SR_CLASS()
        using Super = MeshDrawerPass;
    public:
        using Ptr = SR_HTYPES_NS::Ref<LocalShadowMapPass>;

    public:
        bool Init() override;
        bool Prepare() override;
        bool Render() override;
        void Update() override;
        void UseSharedUniforms(SR_GTYPES_NS::Shader& shader) override;
        void UseConstants(SR_GTYPES_NS::Shader& shader) override;

        void SetCapacity(uint32_t lights, uint32_t layers, uint32_t resolution);

        SR_NODISCARD bool IsObjectAllowed(const RenderObjectRegistrationInfo& info) const override;

    protected:
        SR_NODISCARD const Frustum& GetFrustum(uint32_t renderLayer, bool& isAvailable) const override;

    private:
        SR_NODISCARD uint32_t GetActiveSlotsCount() const;

    private:
        /// @property
        uint32_t m_maxLights = 4;
        /// @property
        uint32_t m_maxLayers = 12;
        /// @property
        uint32_t m_resolution = 1024;

        int32_t m_drawLayer = -1;
        uint64_t m_shadowsRevision = SR_UINT64_MAX;

    };

    /// Кадровый буфер теней локальных источников: без источников с тенью не записывается совсем, даже очистка
    class LocalShadowFrameBufferPass : public FrameBufferPass {
        SR_CLASS()
        using Super = FrameBufferPass;
    public:
        bool Render() override;
        void Update() override;

    private:
        SR_NODISCARD bool HasLocalShadows() const;

    };
}

#endif //SR_ENGINE_GRAPHICS_LOCAL_SHADOW_MAP_PASS_H
