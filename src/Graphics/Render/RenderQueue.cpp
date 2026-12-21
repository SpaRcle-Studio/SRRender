//
// Created by Monika on 02.06.2024.
//

#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Pass/MeshDrawerPass.h>
#include <Graphics/Render/RenderQueue.h>
#include <Graphics/Render/RenderStrategy.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Render/RenderScene.h>
#include <Graphics/Types/Mesh.h>
#include <Graphics/Types/Framebuffer.h>
#include <Graphics/Utils/Frustum.h>
#include <Graphics/Material/BaseMaterial.h>
#include <Graphics/Window/Window.h>
#include <Graphics/Window/BasicWindowImpl.h>

#include <Utils/ECS/LayerManager.h>
#include <Utils/Common/Features.h>

namespace SR_GRAPH_NS {
    RenderQueue::RenderQueue(RenderStrategy* pStrategy, MeshDrawerPass* pDrawer)
        : m_uboManager(Memory::UBOManager::Instance())
        , m_meshDrawerPass(pDrawer)
        , m_renderStrategy(pStrategy)
    {
        SRAssert(pStrategy && pDrawer);
        m_renderContext = pStrategy->GetRenderContext();
        m_renderScene = pStrategy->GetRenderScene();
        m_pipeline = m_renderContext->GetPipeline().Get();
        m_dirtyObjects.reserve(512);
        m_objects.reserve(512);
        m_queues.reserve(32);
    }

    RenderQueue::~RenderQueue() {
        SR_TRACY_ZONE;

        m_renderStrategy->RemoveQueue(this);

        for (auto&& object : m_objects) {
            if (!object.pObject) {
                continue;
            }

            object.pObject->GetRenderQueues().erase_if([this](const RenderQueueLink& link) {
                return link.pQueue == this;
            });
        }
    }

    void RenderQueue::Register(const RenderObjectRegistrationInfo& info) {
        SR_TRACY_ZONE;

        if (!IsSuitable(info)) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        PrepareLayers();

        auto&& links = info.pObject->GetRenderQueues();
        for (auto&& link : links) {
            if (link.pQueue == this) SR_UNLIKELY_ATTRIBUTE {
                SRHalt("RenderQueue::Register() : mesh already registered!");
                return;
            }
        }

        SR_GTYPES_NS::Shader* pShader = nullptr;
        if (info.internal.pMaterial) {
            m_cachedShaderParams.SetFrom(m_meshDrawerPass->GetShaderParams());
            m_cachedShaderParams.SetVertexLayoutDescriptions(info.pObject->GetShaderVertexLayoutDescriptions());
            pShader = info.internal.pMaterial->GetShader(m_cachedShaderParams);
        }

        const uint32_t objectIndex = AllocateObject();

        auto&& object = m_objects[objectIndex];
        object.pObject = info.pObject;
        object.pShader = pShader;
        object.poolId = info.internal.poolId;

        links.emplace_back(RenderQueueLink { .pQueue = this, .objectIndex = objectIndex });

        MeshInfo meshInfo;
        meshInfo.pObject = info.pObject;
        meshInfo.pShader = pShader;
        meshInfo.objectIndex = objectIndex;
        meshInfo.vbo = info.internal.VBO.has_value() ? static_cast<VBO>(info.internal.VBO.value()) : NoVBO;
        meshInfo.priority = info.internal.priority.value_or(0);

        for (auto&& [layer, queue] : m_queues) {
            if (layer == info.internal.layer) {
                queue.Add(meshInfo);
                break;
            }
        }
    }

    void RenderQueue::UnRegister(const RenderObjectRegistrationInfo& info, bool* pInUpdateQueue) {
        SR_TRACY_ZONE;

        auto&& links = info.pObject->GetRenderQueues();
        auto&& pLink = links.find_if([this](const RenderQueueLink& link) {
            return link.pQueue == this;
        });

        if (pLink == links.end()) {
            return;
        }

        const uint32_t objectIndex = pLink->objectIndex;
        links.erase(pLink);

        const ObjectState object = m_objects[objectIndex];
        FreeObject(objectIndex);

        MeshInfo meshInfo;
        meshInfo.pObject = info.pObject;
        meshInfo.vbo = info.internal.VBO.has_value() ? static_cast<VBO>(info.internal.VBO.value()) : NoVBO;
        meshInfo.priority = info.internal.priority.value_or(0);
        meshInfo.pShader = object.pShader;

        for (auto&& [layer, queue] : m_queues) {
            if (layer != info.internal.layer) {
                continue;
            }

            if (!queue.Remove(meshInfo)) {
                SRHalt("RenderQueue::UnRegister() : mesh not found!");
            }

            break;
        }

        if (object.inUpdateQueue) {
            if (pInUpdateQueue) {
                *pInUpdateQueue = true;
            }

            for (auto pIt = m_dirtyObjects.begin(); pIt != m_dirtyObjects.end(); ) {
                if (*pIt == objectIndex) {
                    pIt = m_dirtyObjects.erase(pIt);
                }
                else {
                    ++pIt;
                }
            }
        }
    }

    void RenderQueue::Init() {
        SRAssert(!m_isInitialized);
        m_isInitialized = true;
        m_multiFrameMode = SR_UTILS_NS::Features::Instance().Enabled("MultiFrameResources", true);
        m_updateMeshesOnDemand = SR_UTILS_NS::Features::Instance().Enabled("UpdateMeshesOnDemand", false);
    }

    bool RenderQueue::Render() {
        SR_TRACY_ZONE;
        SRAssert(m_isInitialized);

        PrepareLayers();

        m_rendered = false;

        m_shaders.Clear();

        for (auto&& [layer, queue] : m_queues) {
            Render(layer, queue);
        }

        return m_rendered;
    }

    void RenderQueue::Update() {
        SR_TRACY_ZONE;

        if (!m_rendered) {
            return;
        }

        m_pipeline->SetCurrentCamera(m_meshDrawerPass->GetCamera());

        UpdateShaders();

        if (m_updateMeshesOnDemand) {
            UpdateMeshes();
        }
        else {
            UpdateAllMeshes();
        }
    }

    void RenderQueue::MarkObjectDirty(uint32_t objectIndex) {
        auto&& object = m_objects[objectIndex];

        if (!object.isVisible) SR_UNLIKELY_ATTRIBUTE {
            return;
        }

        object.dirtyUniformsFrames = UINT16_MAX;
        EnqueueUpdate(objectIndex);
    }

    void RenderQueue::EnqueueUpdate(uint32_t objectIndex) {
        auto&& object = m_objects[objectIndex];

        if (object.inUpdateQueue) {
            return;
        }

        object.inUpdateQueue = true;
        m_dirtyObjects.emplace_back(objectIndex);
    }

    uint32_t RenderQueue::AllocateObject() {
        if (!m_freeObjects.empty()) {
            const uint32_t objectIndex = m_freeObjects.back();
            m_freeObjects.pop_back();
            return objectIndex;
        }

        m_objects.emplace_back(ObjectState());

        return static_cast<uint32_t>(m_objects.size() - 1);
    }

    void RenderQueue::FreeObject(uint32_t objectIndex) {
        m_objects[objectIndex] = ObjectState();
        m_freeObjects.emplace_back(objectIndex);
    }

    void RenderQueue::UpdateShaders() {
        SR_TRACY_ZONE;

        auto pStart = m_shaders.data();
        auto pEnd = pStart + m_shaders.size();

        for (auto pElement = pStart; pElement < pEnd; ++pElement) {
            if ((*pElement)->BeginSharedUBO()) SR_LIKELY_ATTRIBUTE {
                m_meshDrawerPass->UseSharedUniforms(**pElement);
                (*pElement)->EndSharedUBO();
            }
        }
    }

    void RenderQueue::UpdateMeshes() {
        SR_TRACY_ZONE;

        m_tempDirtyObjects.clear();

        const uint8_t frameIndex = m_pipeline->GetCurrentImageIndex();
        const uint8_t maxFrames = m_pipeline->GetSwapchainImagesCount();
        const uint16_t framesMask = static_cast<uint16_t>((1u << maxFrames) - 1u);
        const uint16_t currentFrameMask = static_cast<uint16_t>(1u << frameIndex);

        const uint32_t* pStart = m_dirtyObjects.data();
        const uint32_t* pEnd = pStart + m_dirtyObjects.size();

        for (const uint32_t* pElement = pStart; pElement < pEnd; ++pElement) {
            auto&& object = m_objects[*pElement];

            if (!object.isVisible) SR_UNLIKELY_ATTRIBUTE {
                object.inUpdateQueue = false;
                continue;
            }

            bool isNeedReUpdate = false;

            if (m_multiFrameMode) {
                object.dirtyUniformsFrames &= static_cast<uint16_t>(~currentFrameMask);
                isNeedReUpdate = (object.dirtyUniformsFrames & framesMask) != 0;
            }

            if (!isNeedReUpdate) {
                object.inUpdateQueue = false;
            }
            else {
                m_tempDirtyObjects.emplace_back(*pElement);
            }

            const auto pObject = object.pObject;

            auto&& virtualUbo = pObject->GetVirtualUBO();
            if (virtualUbo == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }

            const auto pShader = object.pShader;
            if (!pShader || pShader->HasErrors()) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }
            m_pipeline->SetCurrentShader(pShader);

            /// Если меш не был отрисован, то бинд не пройдет
            if (m_uboManager.BindNoDublicateUBO(virtualUbo) == Memory::UBOManager::BindResult::Success) SR_UNLIKELY_ATTRIBUTE {
                m_meshDrawerPass->UseUniforms(*pShader, pObject);
                SR_MAYBE_UNUSED_VAR pShader->Flush();
            }

            /// В UBO этого кадра записана матрица прошлого кадра, отличная от текущей: после остановки объекта
            /// его UBO к этому кадру вернётся с устаревшим движением, если не перезаписать
            if (m_multiFrameMode && pObject->HasMotion()) SR_UNLIKELY_ATTRIBUTE {
                object.dirtyUniformsFrames |= currentFrameMask;
                if (!isNeedReUpdate) {
                    object.inUpdateQueue = true;
                    m_tempDirtyObjects.emplace_back(*pElement);
                }
            }
        }

        m_dirtyObjects.clear();

        if (m_multiFrameMode) {
            std::swap(m_tempDirtyObjects, m_dirtyObjects);
        }
    }

    bool RenderQueue::IsSuitable(const RenderObjectRegistrationInfo &info) const {
        SR_TRACY_ZONE;

        if (!m_meshDrawerPass->IsObjectAllowed(info)) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        if (!m_meshDrawerPass->IsLayerAllowed(info.internal.layer)) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        if (info.internal.priority.has_value() && !m_meshDrawerPass->IsPriorityAllowed(info.internal.priority.value())) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        return true;
    }

    void RenderQueue::Render(const SR_UTILS_NS::StringAtom& layer, RenderQueue::Queue& queue) {
        SR_TRACY_ZONE_S(layer.c_str());

        SR_GTYPES_NS::Shader* pCurrentShader = nullptr;
        VBO currentVBO = 0;

        auto&& pCurrentFramebuffer = m_pipeline->GetCurrentFrameBuffer();
        SR_MATH_NS::IVector2 viewportSize;
        if (pCurrentFramebuffer) {
            viewportSize = pCurrentFramebuffer->GetSize();
        }
        else if (auto&& pWindow = m_pipeline->GetWindow()) {
            const auto window = pWindow->GetBaseWindow();
            viewportSize = SR_MATH_NS::IVector2(window->GetSurfaceWidth(), window->GetSurfaceHeight());
        }

        MeshInfo* pStart = queue.data();
        const MeshInfo* pEnd = pStart + queue.size();
        bool shaderOk = false;
        bool shaderGpuZone = false;

        for (MeshInfo* pElement = pStart; pElement < pEnd; ) {
            const MeshInfo info = *pElement;

            if (!m_objects[info.objectIndex].isVisible) SR_UNLIKELY_ATTRIBUTE {
                pElement->state = QUEUE_STATE_INVISIBLE;
                ++pElement;
                continue;
            }

            if (info.pObject->IsWaitReRegister()) SR_UNLIKELY_ATTRIBUTE {
                pElement->state = QUEUE_STATE_WAIT_REGISTER;
                ++pElement;
                continue;
            }

            if (!info.pObject->IsActive()) {
                pElement->state = QUEUE_STATE_NOT_RENDERED;
                ++pElement;
                continue;
            }

            if (!info.pShader) SR_UNLIKELY_ATTRIBUTE {
                pElement->state = QUEUE_STATE_MISSING_SHADER;
                ++pElement;
                continue;
            }

            const bool invalidVBO = info.vbo == SR_INVALID_VBO;
            if (invalidVBO) SR_UNLIKELY_ATTRIBUTE {
                pElement->state = QUEUE_STATE_VBO_ERROR;
                ++pElement;
                continue;
            }

            if (info.pShader != pCurrentShader) SR_UNLIKELY_ATTRIBUTE {
                if (shaderGpuZone) {
                    m_pipeline->EndGpuZone();
                    shaderGpuZone = false;
                }

                /// Тип известен после загрузки шейдера; до неё вариант не готов, и UseShader его всё равно не нарисует
                const bool isLoaded = info.pShader->GetType() != SR_SRSL_NS::ShaderType::Unknown;
                if (m_meshDrawerPass->IsDepthPrepass() && isLoaded && !info.pShader->IsDepthPrepass()) {
                    pElement = FindNextShader(queue, pElement);
                    continue;
                }

                pCurrentShader = info.pShader;
                shaderOk = UseShader(pCurrentShader);
                currentVBO = SR_ID_INVALID;
                if (!shaderOk) SR_UNLIKELY_ATTRIBUTE {
                    pElement->state = QUEUE_STATE_SHADER_ERROR;
                    pElement = FindNextShader(queue, pElement);
                    continue;
                }

                shaderGpuZone = m_pipeline->BeginGpuZone(pCurrentShader->GetResourceId());

                const auto pIt = m_shaders.LowerBound(pCurrentShader);
                if (pIt == m_shaders.end() || *pIt != pCurrentShader) {
                    m_shaders.Insert(pIt, pCurrentShader);
                }
            }

            if (info.vbo != currentVBO) SR_UNLIKELY_ATTRIBUTE {
                if (!info.pObject->Bind()) SR_UNLIKELY_ATTRIBUTE {
                    pElement->state = QUEUE_STATE_VBO_ERROR;
                    /// Не пропускаем соседей по закешированному VBO: у динамических объектов (TextMesh) он пустой
                    /// или устаревший, и ошибка бинда одного объекта (например, пустого текста) скрывала остальные.
                    ++pElement;
                    continue;
                }
                /// Объекты без своего VBO не группируются: каждый биндится сам
                currentVBO = info.vbo == NoVBO ? SR_INVALID_VBO : info.vbo;
            }

            const SR_UTILS_NS::UI::MaskInfo& mask = info.pObject->GetMaskInfo();
            const bool hasMask = mask.hasMask && mask.scissor;
            if (hasMask) {
                SR_MATH_NS::FVector2 multiplier = viewportSize.CastToFloat() / mask.referenceSize.CastToFloat();
                const int32_t minX = static_cast<int32_t>(std::floor(static_cast<float_t>(mask.rect.Left()) * multiplier.x));
                const int32_t minY = static_cast<int32_t>(std::floor(static_cast<float_t>(mask.rect.Bottom()) * multiplier.y));
                const int32_t maxX = static_cast<int32_t>(std::ceil(static_cast<float_t>(mask.rect.Right()) * multiplier.x));
                const int32_t maxY = static_cast<int32_t>(std::ceil(static_cast<float_t>(mask.rect.Top()) * multiplier.y));
                const SR_MATH_NS::IRect rect(minX, minY, maxX - minX, maxY - minY);
                m_pipeline->PushScissor(rect);
            }

            if (m_customMeshDraw) SR_UNLIKELY_ATTRIBUTE {
                CustomDrawMesh(info);
            }
            else {
                info.pObject->Draw();
            }

            if (hasMask) {
                m_pipeline->PopScissor();
            }

            pElement->state = QUEUE_STATE_OK;
            ++pElement;
            m_rendered = true;
        }

        if (shaderGpuZone) {
            m_pipeline->EndGpuZone();
        }

        if (pCurrentShader && shaderOk) SR_LIKELY_ATTRIBUTE {
            pCurrentShader->UnUse();
        }
    }

    RenderQueue::MeshInfo* RenderQueue::FindNextShader(Queue& queue, MeshInfo* pElement) {
        SR_TRACY_ZONE;

        auto pEnd = queue.data() + queue.size();
        auto pShader = pElement->pShader;

        ++pElement;

        while (pElement != pEnd) SR_UNLIKELY_ATTRIBUTE {
            if (pElement->pShader != pShader) SR_UNLIKELY_ATTRIBUTE {
                return pElement;
            }
            ++pElement;
        }

        return pEnd;
    }

    RenderQueue::MeshInfo* RenderQueue::FindNextVBO(Queue& queue, MeshInfo* pElement) {
        SR_TRACY_ZONE;

        auto pEnd = queue.data() + queue.size();
        auto vbo = pElement->vbo;

        while (pElement != pEnd) {
            if (pElement->vbo != vbo) {
                return pElement;
            }
            ++pElement;
        }

        return pEnd;
    }

    bool RenderQueue::UseShader(SR_GTYPES_NS::Shader* pShader) {
        SR_TRACY_ZONE;

        if (pShader->Use() == ShaderBindResult::Failed) {
            return false;
        }

        m_renderContext->SetCurrentShader(pShader);

        m_meshDrawerPass->UseConstants(*pShader);

        if (m_pipeline->IsShaderChanged()) { /// TODO: potentially not working
            m_meshDrawerPass->UseSamplers(*pShader);
        }

        if (!pShader->IsSamplersValid()) {
            SR_TRACY_ZONE_S("Shader error");
            SR_TRACY_ZONE_COLOR(0xFF0000);

            SR_UTILS_NS::String message = "Shader samplers is not valid!\n\tPath: {}"_format(pShader->GetResourcePath());
            for (auto&& sampler : pShader->GetSamplers()) {
                if (m_pipeline->IsSamplerValid(sampler.samplerId)) {
                    continue;
                }

                message += "\n\tSampler is not set: ";
                message += sampler.name.ToStringView();
            }
            m_renderStrategy->AddError(message);
            pShader->UnUse();
            return false;
        }

        return true;
    }

    void RenderQueue::PrepareLayers() {
        SR_TRACY_ZONE;

        auto&& layerManager = SR_UTILS_NS::LayerManager::Instance();

        if (layerManager.GetHashState() == m_layersStateHash) {
            return;
        }

        SR_MAYBE_UNUSED auto&& guard = SR_UTILS_NS::LayerManager::ScopeLockSingleton();

        m_layersStateHash = layerManager.GetHashState();

        auto stash = std::move(m_queues);

        for (auto&& layer : layerManager.GetLayers()) {
            if (!m_meshDrawerPass->IsLayerAllowed(layer)) {
                continue;
            }
            m_queues.emplace_back(layer, Queue());
            m_queues.back().second.Reserve(512);
        }

        for (auto&& [layer, queue] : stash) {
            for (auto&& [newLayer, newQueue] : m_queues) {
                if (layer == newLayer) {
                    newQueue = std::move(queue);
                    break;
                }
            }
        }
    }

    void RenderQueue::UpdateAllMeshes() {
        SR_TRACY_ZONE;

        m_dirtyObjects.clear();

        for (auto&& [layer, queue] : m_queues) {
            for (auto&& meshInfo : queue) {
                auto&& virtualUbo = meshInfo.pObject->GetVirtualUBO();
                if (virtualUbo == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
                    continue;
                }

                m_pipeline->SetCurrentShader(meshInfo.pShader);

                /// Если меш не был отрисован, то бинд не пройдет
                if (m_uboManager.BindNoDublicateUBO(virtualUbo) == Memory::UBOManager::BindResult::Success) SR_UNLIKELY_ATTRIBUTE {
                    m_meshDrawerPass->UseUniforms(*meshInfo.pShader, meshInfo.pObject);
                    SR_MAYBE_UNUSED_VAR meshInfo.pShader->Flush();
                }
            }
        }
    }

    bool RenderQueue::UpdateFrustumCulling(const Frustum& frustum) {
        SR_TRACY_ZONE;

        if (!m_isFrustumAllowed) {
            return false;
        }

        auto&& pCullingData = m_renderStrategy->GetCullingData().data();

        bool changed = false;

        ObjectState* pStart = m_objects.data();
        ObjectState* pEnd = pStart + m_objects.size();

        for (ObjectState* pState = pStart; pState < pEnd; ++pState) {
            if (!pState->pObject) SR_UNLIKELY_ATTRIBUTE {
                continue;
            }

            auto&& data = pCullingData[pState->poolId];

            bool isVisible = true;

            if (data.type == FrustumCullingType::None) {
                /// nothing
            }
            else if (pState->isVisible) { /// TODO: support other types of frustum culling
                isVisible = frustum.IsAABBVisible(data.aabb, FrustumCullingHideMargin);
            }
            else {
                isVisible = frustum.IsAABBVisible(data.aabb);
            }

            if (pState->isVisible == isVisible) SR_LIKELY_ATTRIBUTE {
                continue;
            }

            pState->isVisible = isVisible;
            changed = true;

            if (isVisible) {
                pState->dirtyUniformsFrames = UINT16_MAX;
                EnqueueUpdate(static_cast<uint32_t>(pState - pStart));
            }
        }

        return changed;
    }

    bool RenderQueue::MeshInfo::operator==(const RenderQueue::MeshInfo &other) const noexcept {
        return
            pShader == other.pShader &&
            vbo == other.vbo &&
            pObject == other.pObject &&
            priority == other.priority;
    }

    bool RenderQueue::RenderQueueLessPredicate::operator()(const RenderQueue::MeshInfo& left, const RenderQueue::MeshInfo& right) const noexcept {
        /// Сравниваем приоритеты
        if (left.priority != right.priority) SR_UNLIKELY_ATTRIBUTE {
            return left.priority < right.priority;
        }

        /// Сравниваем указатели на шейдеры
        if (left.pShader != right.pShader) SR_LIKELY_ATTRIBUTE {
            return left.pShader < right.pShader;
        }

        /// Если шейдеры одинаковые, сравниваем VBO
        if (left.vbo != right.vbo) SR_UNLIKELY_ATTRIBUTE {
            return left.vbo < right.vbo;
        }

        /// Если и VBO одинаковые, сравниваем указатели на меши
        return left.pObject < right.pObject;
    }
}
