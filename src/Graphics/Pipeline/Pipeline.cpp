//
// Created by Monika on 07.12.2022.
//

#include <Graphics/Pipeline/Pipeline.h>
#include <Graphics/Overlay/Overlay.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Types/Framebuffer.h>
#include <Graphics/Render/RenderContext.h>
#include <Graphics/Memory/DescriptorManager.h>

#include <Utils/Types/Time.h>
#include <Utils/Common/Features.h>

#if defined(SR_DEBUG) && defined(SR_RENDER_VALIDATION)
    #define SR_PIPELINE_RENDER_GUARD(ret)                   \
        if (!m_isRenderState) SR_UNLIKELY_ATTRIBUTE {       \
            SRHaltOnce("Missing call \"BeginRender()\"!");  \
            return ret;                                     \
        }                                                   \

#else
    #define SR_PIPELINE_RENDER_GUARD(ret)
#endif

namespace SR_GRAPH_NS {
    Pipeline::Pipeline(const RenderContextPtr& pContext)
        : m_renderContext(pContext)
    {
        m_uboManager = &Memory::UBOManager::Instance();
        m_descriptorManager = &DescriptorManager::Instance();
    }

    Pipeline::~Pipeline() {
        SRAssert(m_overlays.empty());
    }

    void Pipeline::DrawFrame() {
        SR_TRACY_ZONE;

        ++m_state.operations;
        m_previousState = m_state;
        m_state = PipelineState();

        ++m_frames;

        auto&& now = SR_HTYPES_NS::Time::ClockT::now();

        if (!m_lastSecond.has_value()) {
            m_lastSecond = now;
        }

        if (now - m_lastSecond.value() >= std::chrono::seconds(1)) {
            m_framesPerSecond = m_frames;
            m_frames = 0;
            m_lastSecond = now;
        }
    }

    uint64_t Pipeline::RequestFrameCapture(const SR_HTYPES_NS::Ref<SR_GTYPES_NS::Framebuffer>& pFramebuffer, uint32_t width, uint32_t height) {
        if (!width || !height) {
            return SR_ID_INVALID;
        }
        std::lock_guard lock(m_frameCapturesMutex);
        const uint64_t id = m_nextFrameCapture++;
        auto& request = m_frameCaptures[id];
        request.pFramebuffer = pFramebuffer;
        request.width = width;
        request.height = height;
        return id;
    }

    void Pipeline::ProcessFrameCaptures() {
        std::lock_guard lock(m_frameCapturesMutex);
        for (auto& [id, request] : m_frameCaptures) {
            if (!request.submitted) {
                request.submitted = true;
                uint32_t texture = SR_ID_INVALID;
                if (request.pFramebuffer) {
                    if (request.pFramebuffer->IsFramebufferDead() || request.pFramebuffer->GetWidth() != request.width ||
                        request.pFramebuffer->GetHeight() != request.height) {
                        continue;
                    }
                    texture = request.pFramebuffer->GetColorTexture(0, GetCurrentImageIndex());
                    if (texture == uint32_t(SR_ID_INVALID)) {
                        continue;
                    }
                }
                request.readback = RequestPixelRange(SR_ID_INVALID, texture, 0, 0, request.width, request.height);
            }
        }
    }

    bool Pipeline::IsFrameCaptureReady(uint64_t id) const {
        std::lock_guard lock(m_frameCapturesMutex);
        auto it = m_frameCaptures.find(id);
        return it != m_frameCaptures.end() && it->second.submitted &&
            (it->second.readback == SR_ID_INVALID || IsPixelRangeReady(it->second.readback));
    }

    bool Pipeline::GetFrameCaptureResult(uint64_t id, SR_MATH_NS::FColor* pixels) {
        std::lock_guard lock(m_frameCapturesMutex);
        auto it = m_frameCaptures.find(id);
        return it != m_frameCaptures.end() && it->second.readback != SR_ID_INVALID &&
            GetPixelRangeResult(it->second.readback, pixels, it->second.width, it->second.height, true);
    }

    void Pipeline::ReleaseFrameCapture(uint64_t id) {
        std::lock_guard lock(m_frameCapturesMutex);
        auto it = m_frameCaptures.find(id);
        if (it == m_frameCaptures.end()) {
            return;
        }
        if (it->second.readback != SR_ID_INVALID) {
            ReleasePixelRangeRequest(it->second.readback);
        }
        m_frameCaptures.erase(it);
    }

    bool Pipeline::BeginRender() {
        SR_TRACY_ZONE;

        ++m_state.operations;

        m_bindedDescriptors.Fill(false);

        if (m_isComputeState) {
            SRHalt("Pipeline::BeginRender() : is compute state now!");
            return false;
        }

        if (!m_isCmdState) {
            SRHalt("Pipeline::BeginRender() : missing call \"BeginCmdBuffer\"!");
            return false;
        }

        if (m_isRenderState) {
            SRHalt("Pipeline::BeginRender() : missing call \"EndRender\"!");
            return false;
        }

        m_isRenderState = true;

        return true;
    }

    void Pipeline::EndRender() {
        SR_PIPELINE_RENDER_GUARD(void())
        m_isRenderState = false;
        ++m_state.operations;
    }

    void Pipeline::DrawIndices(uint32_t count) {
        SR_PIPELINE_RENDER_GUARD(void())
        ++m_state.operations;
        ++m_state.drawCalls;
        m_state.vertices += count;
    }

    void Pipeline::Draw(uint32_t count) {
        SR_PIPELINE_RENDER_GUARD(void())
        ++m_state.operations;
        ++m_state.drawCalls;
        m_state.vertices += count;
    }

    void Pipeline::Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) {
        ++m_state.operations;
    }

    bool Pipeline::BeginCmdBuffer() {
        ++m_state.operations;

        if (m_isRenderState) {
            SRHalt("Pipeline::BeginCmdBuffer() : is render state now!");
            return false;
        }

        if (m_isCmdState) {
            SRHalt("Pipeline::BeginCmdBuffer() : missing call \"EndCmdBuffer\"!");
            return false;
        }

        m_isCmdState = true;
        return true;
    }

    void Pipeline::EndCmdBuffer() {
        ++m_state.operations;
        if (!m_isCmdState) {
            SRHalt("Pipeline::EndCmdBuffer() : missing call \"BeginCmdBuffer\"!");
        }
        m_isCmdState = false;
    }

    void Pipeline::ClearBuffers() {
        ++m_state.operations;
    }

    void Pipeline::ClearBuffers(float_t r, float_t g, float_t b, float_t a, float_t depth, uint8_t colorCount) {
        ++m_state.operations;
    }

    void Pipeline::ClearBuffers(const ClearColors& clearColors, SR_UTILS_NS::Optional<float_t> depth) {
        ++m_state.operations;
    }

    void Pipeline::PrepareFrame() {
        ++m_state.operations;
        UpdateMultiSampling();
    }

    void Pipeline::BindVBO(uint32_t VBO, uint32_t slot, VertexInputRate inputRate) {
        ++m_state.operations;
        m_state.VBOId = static_cast<int32_t>(VBO);
    }

    void Pipeline::BindIBO(uint32_t IBO) {
        ++m_state.operations;
        m_state.IBOId = static_cast<int32_t>(IBO);
    }

    void Pipeline::BindUBO(uint32_t UBO) {
        ++m_state.operations;
        m_state.UBOId = static_cast<int32_t>(UBO);
    }

    void Pipeline::BindSSBO(uint32_t SSBO) {
        ++m_state.operations;
        m_state.SSBOId = static_cast<int32_t>(SSBO);
    }

    void Pipeline::UpdateUBO(uint32_t UBO, void* pData, uint64_t size, bool sizesMustBeEqual) {
        SRAssert(pData != nullptr && size > 0);
        ++m_state.operations;
        m_state.transferredMemory += size;
        ++m_state.transferredCount;
    }

    void Pipeline::UpdateSSBO(uint32_t SSBO, void *pData, uint64_t size) {
        SRAssert(pData != nullptr && size > 0);
        ++m_state.operations;
        m_state.transferredMemory += size;
        ++m_state.transferredCount;
    }

    void Pipeline::ReadSSBO(uint32_t SSBO, void *pData, uint64_t size) {
        SRAssert(pData != nullptr && size > 0);
        ++m_state.operations;
        m_state.transferredMemory += size;
        ++m_state.transferredCount;
    }

    void Pipeline::PushConstants(void* pData, uint64_t size) {
        ++m_state.operations;
        m_state.transferredMemory += size;
        ++m_state.transferredCount;
    }

    void Pipeline::BindTexture(uint8_t activeTexture, uint32_t textureId) {
        ++m_state.operations;
        ++m_state.usedTextures;
    }

    void Pipeline::BindAttachment(uint8_t activeTexture, uint32_t textureId) {
        ++m_state.operations;
        ++m_state.usedTextures;
    }

    bool Pipeline::BindDescriptorSet(uint32_t descriptorSet) {
        ++m_state.operations;

        m_bindedDescriptors.Set(descriptorSet, true);

        /// Номер, освобождённый внутри кадра, достаётся новому сету, поэтому текущим он становится и при повторной привязке:
        /// иначе дескрипторы запишутся в предыдущий сет, а этот уйдёт на GPU незаполненным
        m_state.descriptorSetId = static_cast<int32_t>(descriptorSet);

        return true;
    }

    void Pipeline::UseShader(uint32_t shaderProgram) {
        ++m_state.operations;
        ++m_state.usedShaders;
        m_state.shaderId = static_cast<int32_t>(shaderProgram);
    }

    void Pipeline::OnResize(const SR_MATH_NS::UVector2& size) {

    }

    void Pipeline::DestroyOverlay() {
        for (auto&& [type, pOverlay] : m_overlays) {
            pOverlay.AutoFree([](Overlay* pData, SR_HTYPES_NS::RefControlBlock* pControl) {
                pData->Destroy();
                pControl->DeleteObject();
            });
        }

        m_overlays.clear();
    }

    void Pipeline::OnMultiSampleChanged() {
        SR_INFO("Pipeline::OnMultiSampleChanged() : samples count was changed to {}", GetSamplesCount());
        SetDirty(true);
        m_renderContext->OnMultiSampleChanged();
    }

    uint8_t Pipeline::GetSamplesCount() const {
        SRAssert(m_currentSampleCount >= 1 && m_currentSampleCount <= 64);
        return m_currentSampleCount;
    }

    void Pipeline::UpdateMultiSampling() {
        const bool isMultiSampleSupported = m_isMultiSampleSupported;

        m_isMultiSampleSupported = true;

        if (!m_preInitInfo.multisampling) {
            m_isMultiSampleSupported = false;
        }

        const bool multiSampleSupportsChanged = isMultiSampleSupported != m_isMultiSampleSupported;

        if (m_newSampleCount.has_value() || multiSampleSupportsChanged) {
            const uint8_t oldSampleCount = m_currentSampleCount;

            if (multiSampleSupportsChanged) {
                if (!IsMultiSamplingSupported()) {
                    m_currentSampleCount = 1;
                }
                else if (m_newSampleCount.has_value()) {
                    m_currentSampleCount = m_newSampleCount.value();
                }
                else {
                    m_currentSampleCount = m_requiredSampleCount;
                }
            }
            else if (m_newSampleCount.has_value()) {
                m_currentSampleCount = m_newSampleCount.value();
            }

            m_currentSampleCount = SR_MIN(m_currentSampleCount, m_supportedSampleCount);

            if (oldSampleCount != m_currentSampleCount) {
                OnMultiSampleChanged();
            }

            m_newSampleCount = SR_UTILS_NS::NullOpt;
        }
    }

    bool Pipeline::BeginDrawOverlay(OverlayType overlayType) {
        ++m_state.operations;

        auto&& pIt = m_overlays.find(overlayType);
        if (pIt == m_overlays.end() || !pIt->second) {
            return false;
        }

        return pIt->second->BeginDraw();
    }

    void Pipeline::EndDrawOverlay(OverlayType overlayType) {
        ++m_state.operations;

        auto&& pIt = m_overlays.find(overlayType);
        if (pIt == m_overlays.end() || !pIt->second) {
            return;
        }

        pIt->second->EndDraw();
    }

    bool Pipeline::InitOverlay() {
        return true;
    }

    void Pipeline::ReCreateOverlay() {
        ++m_state.operations;

        for (auto&& [type, pOverlay] : m_overlays) {
            if (pOverlay->ReCreate()) {
                continue;
            }

            PipelineError("Pipeline::ReCreateOverlay() : failed to re-create \"" + pOverlay->GetName() + "\" overlay!");
        }
    }

    void Pipeline::SetOverlaySurfaceDirty() {
        ++m_state.operations;

        for (auto&& [type, pOverlay] : m_overlays) {
            pOverlay->SetSurfaceDirty();
        }
    }

    void Pipeline::SetDirty(bool dirty, const char* pCaller) {
        ++m_state.operations;
        m_dirty = dirty;

    #ifdef SR_TRACY_ENABLE
        if (dirty && pCaller) {
            static SR_THREAD_LOCAL SR_UTILS_NS::String zoneName;
            zoneName.clear();
            zoneName += "SetDirty <- ";
            zoneName += pCaller;
            SR_TRACY_ZONE_S(zoneName.c_str());
        }
    #endif
    }

    bool Pipeline::PreInit(const PipelinePreInitInfo& info) {
        m_requiredSampleCount = info.samplesCount;
        m_preInitInfo = info;
        SRAssert2(m_requiredSampleCount >= 1 && m_requiredSampleCount <= 64, "Sample count must be greater 0 and less or equals 64!");
        return true;
    }

    const SR_HTYPES_NS::Ref<Overlay>& Pipeline::GetOverlay(OverlayType overlayType) const {
        SR_TRACY_ZONE;
        auto&& pIt = m_overlays.find(overlayType);
        if (pIt == m_overlays.end() || !pIt->second) {
            static SR_HTYPES_NS::Ref<Overlay> pEmpty;
            return pEmpty;
        }
        return pIt->second;
    }

    void Pipeline::PrepareOverlay(OverlayType overlayType) {
        SR_TRACY_ZONE;
        auto&& pIt = m_overlays.find(overlayType);
        if (pIt == m_overlays.end() || !pIt->second) {
            return;
        }
        pIt->second->Prepare();
    }

    void Pipeline::PipelineError(const SR_UTILS_NS::String& msg) const {
        ++m_errorsCount;
        SR_ERROR(msg);
    }

    void Pipeline::ResetLastShader() {
        ++m_state.operations;
    }

    void Pipeline::UnUseShader() {
        ++m_state.operations;
        m_state.shaderId = SR_ID_INVALID;
        m_state.pShader = nullptr;
    }

    void Pipeline::UpdateDescriptorSets(uint32_t descriptorSet, const SRDescriptorUpdateInfos& updateInfo) {
        ++m_state.operations;
    }

    void Pipeline::SetOverlayEnabled(OverlayType overlayType, bool enabled) {
        ++m_state.operations;

        auto&& pIt = m_overlays.find(overlayType);
        if (pIt == m_overlays.end() || !pIt->second) {
            return;
        }
        return pIt->second->SetEnabled(enabled);
    }

    Pipeline::RenderContextPtr Pipeline::GetRenderContext() const noexcept {
        return m_renderContext;
    }

    Pipeline::WindowPtr Pipeline::GetWindow() const {
        return m_window;
    }

    void Pipeline::SetCurrentFrameBuffer(Pipeline::FramebufferPtr pFrameBuffer) {
        ++m_state.operations;
        m_state.pFrameBuffer = pFrameBuffer;

        if (m_state.pFrameBuffer) {
            SRAssert(!m_state.pFrameBuffer->IsDirty());
        }
        else {
            SetCurrentFrameBufferLayer(0);
        }
    }

    void Pipeline::BindFrameBuffer(Pipeline::FramebufferPtr pFBO) {
        SR_TRACY_ZONE;
        ++m_state.operations;

        FBOBindingValidation validation = { pFBO, m_state.frameBufferLayer };
        if (m_bindedFrameBuffers.Contains(validation)) {
            SRHaltOnce("Pipeline::BindFrameBuffer() : framebuffer already binded!\nFramebuffer: {}\nLayer: {}", pFBO ? pFBO->GetName() : "nullptr (Swapchain)", m_state.frameBufferLayer);
            return;
        }
        m_bindedFrameBuffers.Add(validation);

        m_state.pFrameBuffer = pFBO;
    }

    void* Pipeline::GetOverlayTextureDescriptorSet(uint32_t textureId, OverlayType overlayType) const {
        ++m_state.operations;
        auto&& pIt = m_overlays.find(overlayType);
        if (pIt == m_overlays.end() || !pIt->second) {
            return nullptr;
        }
        return pIt->second->GetTextureDescriptorSet(textureId);
    }

    void Pipeline::SetSampleCount(uint8_t count) {
        ++m_state.operations;
        m_newSampleCount = m_requiredSampleCount = count;
    }

    void Pipeline::ClearDepthBuffer(float_t depth) {
        ++m_state.operations;
    }

    void Pipeline::ClearColorBuffer(const ClearColors& clearColors) {
        ++m_state.operations;
    }

    void Pipeline::ClearDepthAttachment(float_t depth) {
        ++m_state.operations;
    }

    DepthCompare Pipeline::ResolveDepthCompare(DepthCompare depthCompare) const noexcept {
        if (!m_reverseDepth) {
            return depthCompare;
        }

        switch (depthCompare) {
            case DepthCompare::Less:
                return DepthCompare::Greater;
            case DepthCompare::LessOrEqual:
                return DepthCompare::GreaterOrEqual;
            case DepthCompare::Greater:
                return DepthCompare::Less;
            case DepthCompare::GreaterOrEqual:
                return DepthCompare::LessOrEqual;
            default:
                return depthCompare;
        }
    }

    bool Pipeline::Init() {
        return true;
    }

    bool Pipeline::IsMultiSamplingSupported() const noexcept {
        return m_isMultiSampleSupported;
    }

    void Pipeline::SwitchWindow(const Pipeline::WindowPtr& pWindow) {
        ++m_state.operations;
        m_window = pWindow;
    }

    bool Pipeline::BeginCompute() {
        if (m_isRenderState) {
            SRHalt("Pipeline::BeginCompute() : is render state now!");
            return false;
        }

        if (m_isComputeState) {
            SRHalt("Pipeline::BeginCompute() : missing call \"EndCompute\"!");
            return false;
        }

        m_bindedDescriptors.Fill(false);
        m_state.descriptorSetId = SR_ID_INVALID;

        m_isComputeState = true;
        ++m_state.operations;

        return true;
    }

    void Pipeline::EndCompute() {
        if (!m_isComputeState) {
            SRHalt("Pipeline::EndCompute() : missing call \"BeginCompute\"!");
            return;
        }
        ++m_state.operations;
        m_isComputeState = false;
    }

    void Pipeline::WaitDeviceIdle() {
        m_state.operations++;
    }

    void Pipeline::WaitComputeIdle() {
        m_state.operations++;
    }

    void Pipeline::WaitRenderIdle() {
        m_state.operations++;
    }

    void Pipeline::FlushSSBO(uint32_t SSBO, uint64_t offset, uint64_t size) {
        m_state.operations++;
    }

    bool Pipeline::HasActiveOverlay() const {
        for (auto&& pOverlay : m_overlays) {
            if (pOverlay.second && pOverlay.second->IsEnabled()) {
                return true;
            }
        }
        return false;
    }

    const PipelineState& Pipeline::GetBuildState(uint8_t frameIndex) const {
        static PipelineState emptyState;
        if (frameIndex >= m_buildStates.size()) {
            SRHalt("Pipeline::GetBuildState() : frame index out of range! Index: {}, Size: {}", frameIndex, m_buildStates.size());
            return emptyState;
        }
        return m_buildStates[frameIndex];
    }

    void Pipeline::OnFrameBuildBegin() {
        SR_TRACY_ZONE;
        ++m_state.operations;
        m_cmdBuffersQueue.clear();
        m_bindedFrameBuffers.clear();
    }

    void Pipeline::OnFrameBuildEnd() {
        m_buildStates.resize(GetSwapchainImagesCount());
        const uint8_t frameIndex = GetCurrentImageIndex();
        if (frameIndex >= m_buildStates.size()) {
            SRHalt("Pipeline::OnFrameBuildEnd() : frame index out of range! Index: {}, Size: {}", frameIndex, m_buildStates.size());
            return;
        }
        m_buildStates[frameIndex] = m_state;
    }

    void Pipeline::SetDrawInstancesCount(uint32_t count, uint32_t start) {
        ++m_state.operations;
        m_drawInstancesCount = count;
        m_drawInstancesStart = start;
    }

    void Pipeline::ResetDrawInstancesCount() {
        ++m_state.operations;
        m_drawInstancesCount = 1;
        m_drawInstancesStart = 0;
    }

    void Pipeline::SetScissor(int32_t width, int32_t height) {
        if (!m_scissorsStack.empty()) {
            SRHaltOnce("Pipeline::SetScissor() : scissors stack is not empty!");
            m_scissorsStack.clear();
        }
        ++m_state.operations;
    }

    void Pipeline::PushScissor(const SR_MATH_NS::IRect& scissor) {
        ++m_state.operations;
        m_scissorsStack.emplace_back(scissor);
    }

    void Pipeline::PopScissor() {
        ++m_state.operations;
        if (m_scissorsStack.empty()) {
            SRHaltOnce("Pipeline::PopScissor() : scissors stack is empty!");
            return;
        }
        m_scissorsStack.pop_back();
    }

    void Pipeline::BindCmdBuffer(uint32_t cmdBuffer) {
        ++m_state.operations;
        m_state.cmdBufferId = static_cast<int32_t>(cmdBuffer);
        for (auto&& buffer : m_cmdBuffersQueue) {
            if (buffer == cmdBuffer) {
                SRHalt("Pipeline::BindCmdBuffer() : cmd buffer already binded! CmdBuffer: {}", cmdBuffer);
                return;
            }
        }
        m_cmdBuffersQueue.emplace_back(cmdBuffer);
    }

    void Pipeline::SetCurrentFrameBufferLayer(uint32_t layer) {
        ++m_state.operations;
        m_state.frameBufferLayer = layer;
    }
}
