//
// Created by Monika on 08.12.2026.
//

#include <Graphics/Pass/LocalShadowMapPass.h>
#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Render/RenderQueue.h>
#include <Graphics/Lighting/LightSystem.h>

#include <Codegen/LocalShadowMapPass.generated.hpp>

namespace SR_GRAPH_NS {
    void LocalShadowMapPass::SetCapacity(uint32_t lights, uint32_t layers, uint32_t resolution) {
        m_maxLights = SR_MIN(lights, LightSystem::LOCAL_SHADOW_LIGHTS_MAX);
        m_maxLayers = SR_MIN(layers, LightSystem::LOCAL_SHADOW_LAYERS_MAX);
        m_resolution = resolution;
    }

    bool LocalShadowMapPass::IsObjectAllowed(const RenderObjectRegistrationInfo& info) const {
        return info.internal.castShadows;
    }

    bool LocalShadowMapPass::Init() {
        SetRenderLayers(static_cast<uint8_t>(SR_CLAMP(m_maxLights, 1u, LightSystem::LOCAL_SHADOW_LIGHTS_MAX)));

        if (!Super::Init()) {
            return false;
        }

        if (auto&& pRenderScene = GetRenderScene()) {
            pRenderScene->GetLightSystem()->SetLocalShadowsCapacity(m_maxLights, m_maxLayers, m_resolution);
        }

        m_shadowsRevision = SR_UINT64_MAX;

        return true;
    }

    bool LocalShadowMapPass::Prepare() {
        SR_TRACY_ZONE;

        if (auto&& pRenderScene = GetRenderScene()) {
            auto&& pLightSystem = pRenderScene->GetLightSystem();
            pLightSystem->UpdateLocalShadows();

            /// Число инстансов и слои слотов записаны в командные буферы
            if (m_shadowsRevision != pLightSystem->GetLocalShadowsRevision()) {
                m_shadowsRevision = pLightSystem->GetLocalShadowsRevision();
                GetPipeline()->SetDirty(true);
            }
        }

        return Super::Prepare();
    }

    uint32_t LocalShadowMapPass::GetActiveSlotsCount() const {
        auto&& pRenderScene = GetRenderScene();
        if (!pRenderScene) {
            return 0;
        }
        return SR_MIN(pRenderScene->GetLightSystem()->GetLocalShadowsCount(), static_cast<uint32_t>(GetRenderQueues().size()));
    }

    bool LocalShadowMapPass::Render() {
        SR_TRACY_ZONE;

        auto&& pPipeline = GetPipeline();
        auto&& pLightSystem = GetRenderScene()->GetLightSystem();

        bool result = false;

        const uint32_t count = GetActiveSlotsCount();
        for (uint32_t i = 0; i < count; ++i) {
            auto&& shadow = pLightSystem->GetLocalShadow(i);

            /// Объекты со своим инстансингом рисуют только вызовы с одним инстансом, слой берут из push-константы
            if (shadow.layersCount == 1) {
                m_drawLayer = static_cast<int32_t>(shadow.firstLayer);
                pPipeline->ResetDrawInstancesCount();
            }
            else {
                m_drawLayer = -1;
                pPipeline->SetDrawInstancesCount(shadow.layersCount, shadow.firstLayer);
            }

            auto&& pQueue = GetRenderQueue(i);
            result |= pQueue && pQueue->Render();

            pPipeline->ResetDrawInstancesCount();
        }

        m_drawLayer = -1;

        return result;
    }

    void LocalShadowMapPass::Update() {
        SR_TRACY_ZONE;

        const uint32_t count = GetActiveSlotsCount();
        for (uint32_t i = 0; i < count; ++i) {
            if (auto&& pQueue = GetRenderQueue(i)) {
                pQueue->Update();
            }
        }
    }

    void LocalShadowMapPass::UseSharedUniforms(SR_GTYPES_NS::Shader& shader) {
        Super::UseSharedUniforms(shader);
        GetRenderScene()->GetLightSystem()->UseLocalShadowUniforms(shader);
    }

    void LocalShadowMapPass::UseConstants(SR_GTYPES_NS::Shader& shader) {
        Super::UseConstants(shader);
        shader.SetConstInt(SHADER_PC_SHADOW_CASCADE_INDEX, m_drawLayer);
    }

    const Frustum& LocalShadowMapPass::GetFrustum(uint32_t renderLayer, bool& isAvailable) const {
        if (renderLayer < GetActiveSlotsCount()) {
            isAvailable = true;
            return GetRenderScene()->GetLightSystem()->GetLocalShadow(renderLayer).frustum;
        }

        isAvailable = false;
        static const Frustum emptyFrustum;
        return emptyFrustum;
    }

    /// ----------------------------------------------------------------------------------------------------------------

    bool LocalShadowFrameBufferPass::HasLocalShadows() const {
        auto&& pRenderScene = GetRenderScene();
        return pRenderScene && pRenderScene->GetLightSystem()->GetLocalShadowsCount() > 0;
    }

    bool LocalShadowFrameBufferPass::Render() {
        if (!HasLocalShadows()) {
            return false;
        }
        return Super::Render();
    }

    void LocalShadowFrameBufferPass::Update() {
        if (!HasLocalShadows()) {
            return;
        }
        Super::Update();
    }
}
