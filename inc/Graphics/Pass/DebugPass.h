//
// Created by Monika on 19.09.2022.
//

#ifndef SR_ENGINE_GRAPHICS_DEBUG_PASS_H
#define SR_ENGINE_GRAPHICS_DEBUG_PASS_H

#include <Graphics/Render/DebugRenderer.h>
#include <Graphics/Pass/BasePass.h>
#include <Graphics/Memory/DescriptorManager.h>

namespace SR_GRAPH_NS {
    class DebugPass;

    struct DebugPassShaderInfo : public SR_UTILS_NS::Serializable {
        SR_STRUCT()

        DebugPassShaderInfo() = default;
        ~DebugPassShaderInfo() override;

        void SetShader(const SR_UTILS_NS::Path& path);
        void LoadShader(const DebugPass* pPass);

        struct MemInfo {
            Memory::UBOManager::VirtualUBO virtualUBO = SR_ID_INVALID;
            DescriptorManager::VirtualDescriptorSet virtualDescriptor = SR_ID_INVALID;
            bool isDirty = true;
        };

        SR_GTYPES_NS::Shader::Ptr pShader;
        uint32_t uboUsed = 0;
        SR_UTILS_NS::Vector<MemInfo> UBOs;
        SR_UTILS_NS::Vector<SR_UTILS_NS::Vector<DebugRenderer::DrawInfo>> drawQueues;

        void Reset();

        /// @property
        /// @customArgs(pick: enabled, filter name: Shader, relative: resources)
        /// @customArg(filter value: srsl)
        SR_UTILS_NS::Path shaderPath;
    };

    class DebugPass : public BasePass {
        SR_CLASS()
        using Super = BasePass;
    protected:
        bool Prepare() override;
        bool Render() override;
        void Update() override;

        bool Init() override;
        void DeInit() override;

        void OnResize(const SR_MATH_NS::UVector2& size) override;

        void BuildQueues();
        void DrawQueue(Pipeline& pipeline, const SR_UTILS_NS::Vector<DebugRenderer::DrawInfo>& queue, DebugPassShaderInfo& shaderInfo, uint32_t indicesCount);
        void UpdateUBO(DebugPassShaderInfo& shaderInfo, DebugRenderer::DrawType type);

    private:
        SR_NODISCARD DebugRenderer* GetDebugRenderer() const;

    private:
        SR_UTILS_NS::Pair<uint32_t, uint32_t> m_linesCountCache = { 0u, 0u };
        SR_UTILS_NS::Vector<SR_UTILS_NS::Pair<uint32_t, uint32_t>> m_meshesCountCache;
        bool m_hasRendered = false;
        bool m_isNeedUpdate = false;
        bool m_isValid = false;
        bool m_updateMeshesOnDemand = false;

        /// @property
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, DebugPassShaderInfo> m_shaders;
        /// @property
        bool m_isOverlay = false;

    };
}

#endif //SR_ENGINE_GRAPHICS_DEBUG_PASS_H
