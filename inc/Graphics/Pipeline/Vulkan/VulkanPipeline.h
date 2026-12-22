//
// Created by Monika on 15.09.2023.
//

#ifndef SR_ENGINE_GRAPHICS_VULKAN_PIPELINE_H
#define SR_ENGINE_GRAPHICS_VULKAN_PIPELINE_H

#include <Graphics/Pipeline/Pipeline.h>

#include <Utils/Memory/Allocator.h>

namespace SR_GRAPH_NS::VulkanTools {
    class MemoryManager;
}

namespace EvoVulkan {
    struct SubmitInfo;
}

namespace EvoVulkan::Core {
    class VulkanKernel;
}

namespace EvoVulkan::Types {
    class VmaBuffer;
    class CmdBuffer;
    class CmdPool;
}

namespace EvoVulkan::Complexes {
    class FrameBuffer;
    class Shader;
}

namespace SR_GRAPH_NS {
    struct VulkanPipelineInternalData;

    class VulkanPipeline : public Pipeline {
        using Super = Pipeline;
    public:
        explicit VulkanPipeline(const RenderContextPtr& pContext);
        ~VulkanPipeline() override;

    public:
        bool InitOverlay() override;
        bool SupportsTextureFormat(uint32_t nativeFormat) const override;

        bool PreInit(const PipelinePreInitInfo& info) override;
        bool Init() override;
        bool PostInit() override;

        bool Destroy() override;

    public:
        SR_NODISCARD PipelineType GetType() const noexcept override { return PipelineType::Vulkan; }

        SR_NODISCARD SR_UTILS_NS::String GetVendor() const override;
        SR_NODISCARD SR_UTILS_NS::String GetRenderer() const override { return "Vulkan"; }
        SR_NODISCARD SR_UTILS_NS::String GetVersion() const override { return "VK_API_VERSION_1_3"; }

        SR_NODISCARD void* GetCurrentFBOHandle() const override;
        void GetFBOHandles(SR_UTILS_NS::Vector<void*>& handles) const override;
        void GetShaderHandles(SR_UTILS_NS::Vector<void*>& handles) const override;
        SR_NODISCARD uint8_t GetFrameBufferSampleCount() const override;
        SR_NODISCARD uint8_t GetBuildIterationsCount() const noexcept override;
        SR_NODISCARD SR_MATH_NS::FColor GetPixelColor(uint32_t textureId, uint32_t x, uint32_t y) override;

        /// Асинхронный запрос диапазона пикселей
        /// Возвращает workId для отслеживания запроса
        SR_NODISCARD uint64_t RequestPixelRange(uint64_t workId, uint32_t textureId, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
        
        /// Проверяет, готов ли запрос с указанным workId
        SR_NODISCARD bool IsPixelRangeReady(uint64_t workId) const;
        
        /// Получает результат запроса. Возвращает true если данные готовы и скопированы в pixels
        /// pixels должен быть достаточно большим для хранения width * height пикселей
        bool GetPixelRangeResult(uint64_t workId, SR_MATH_NS::FColor* pixels, uint32_t width, uint32_t height, bool normalized = false) override;
        
        /// Освобождает ресурсы запроса
        void ReleasePixelRangeRequest(uint64_t workId);
        SR_NODISCARD void* GetCurrentShaderHandle() const override;
        SR_NODISCARD uint16_t GetSwapchainImagesCount() const override;
        SR_NODISCARD uint16_t GetMaxFramesInFlight() const override;
        SR_NODISCARD uint8_t GetCurrentFrameIndex() const override;
        SR_NODISCARD uint8_t GetCurrentImageIndex() const override;

        SR_NODISCARD EvoVulkan::Core::VulkanKernel* GetKernel() const noexcept { return m_kernel; }
        SR_NODISCARD bool IsFrameReady() const override;
        SR_NODISCARD VulkanTools::MemoryManager* GetMemoryManager() const noexcept { return m_memory; }
        SR_NODISCARD bool IsShaderConstantSupport() const noexcept override { ++m_state.operations; return true; }
        SR_NODISCARD bool IsShaderViewportIndexLayerSupported() const noexcept override;

        SR_NODISCARD UsedVideoMemoryInfo GetUsedVideoMemoryInfo() const override;

        SR_NODISCARD int32_t AllocateUBO(uint32_t uboSize) override;
        SR_NODISCARD int32_t AllocateVBO(int32_t VBO, uint64_t size, const void* pData) override;
        SR_NODISCARD int32_t AllocateIBO(const void* pIndices, uint32_t indexSize, size_t count, int32_t VBO) override;
        bool UpdateVBO(int32_t VBO, const void* pData, uint64_t size) override;
        bool WriteVBO(int32_t VBO, const void* pData, uint64_t size, uint64_t offset = 0) override;
        SR_NODISCARD bool IsIndirectFirstInstanceSupported() const override;
        SR_NODISCARD bool IsMultiDrawIndirectSupported() const;
        bool UpdateIBO(int32_t IBO, const void* pData, uint64_t size) override;
        SR_NODISCARD int32_t AllocDescriptorSet(const SR_UTILS_NS::Vector<DescriptorType>& types) override;
        SR_NODISCARD int32_t AllocateShaderProgram(const SRShaderCreateInfo& createInfo, int32_t fbo) override;
        SR_NODISCARD int32_t AllocateTexture(const SRTextureCreateInfo& createInfo) override;
        SR_NODISCARD int32_t AllocateFrameBuffer(const SRFrameBufferCreateInfo& createInfo) override;
        SR_NODISCARD int32_t AllocateCubeMap(const SRCubeMapCreateInfo& createInfo) override;
        SR_NODISCARD int32_t AllocateSSBO(uint32_t size, SSBOUsage usage) override;

        bool FreeDescriptorSet(int32_t* id) override;
        bool FreeVBO(int32_t* id) override;
        bool FreeIBO(int32_t* id) override;
        bool FreeUBO(int32_t* id) override;
        bool FreeFBO(int32_t* id) override;
        bool FreeSSBO(int32_t* id) override;
        bool FreeCubeMap(int32_t* id) override;
        bool FreeShader(int32_t* id) override;
        bool FreeTexture(int32_t* id) override;
        bool IsSamplerValid(int32_t id) const override;

    public:
        void SetVSyncEnabled(bool enabled) override;
        SR_NODISCARD bool IsVSyncEnabled() const override;

        void SetOverlayEnabled(OverlayType overlayType, bool enabled) override;
        void SetDirty(bool dirty, const char* pCaller = __builtin_FUNCTION()) override;

        void OnResize(const SR_MATH_NS::UVector2& size) override;

        void WaitDeviceIdle() override;
        void WaitComputeIdle() override;
        void WaitRenderIdle() override;

        void OnFrameBuildBegin() override;

        bool BeginCompute() override;
        void EndCompute() override;

        int32_t BeginAsyncCompute() override;
        bool SubmitAsyncCompute() override;
        SR_NODISCARD bool IsAsyncComputeRecording() const noexcept override { return m_asyncComputeRecording != SR_ID_INVALID; }
        SR_NODISCARD bool IsAsyncComputeComplete(int32_t taskId) const override;
        void WaitAsyncCompute(int32_t taskId) override;
        void ReleaseAsyncCompute(int32_t taskId) override;

        SR_NODISCARD bool IsUpscalerSupported() const override;
        SR_NODISCARD int32_t AllocateUpscaler() override;
        bool FreeUpscaler(int32_t* id) override;
        void SetUpscalerFrameParams(int32_t id, const UpscalerFrameParams& params) override;
        bool DispatchUpscaler(int32_t id, const UpscalerTargets& targets) override;

        /// Командные буферы изображения свапчейна после основного: покадровые вызовы апскейлеров и
        /// закешированные части кадра между ними (см. DispatchUpscaler)
        void AppendFrameCommandBuffers(uint32_t imageIndex, EvoVulkan::SubmitInfo& submitInfo);

        bool BeginCmdBuffer() override;
        void EndCmdBuffer() override;

        bool BeginGpuZone(SR_UTILS_NS::StringAtom name) override;
        void EndGpuZone() override;

        bool BeginRender() override;
        void EndRender() override;

        void PrepareFrame() override;
        void DrawFrame() override;

        void CrashDriver() override;

        void OnMultiSampleChanged() override;
        void SetCurrentFrameBuffer(FramebufferPtr pFrameBuffer) override;
        void SetSwapchainImagesCount(uint16_t count) override;
        void SetFrameBufferAccessMode(FrameBufferAccessMode mode) override;

        void SetViewport(int32_t width, int32_t height) override;
        void SetScissor(int32_t width, int32_t height) override;

        void ClearBuffers() override;
        void ClearBuffers(float_t r, float_t g, float_t b, float_t a, float_t depth, uint8_t colorCount) override;
        void ClearBuffers(const ClearColors& clearColors, SR_UTILS_NS::Optional<float_t> depth) override;
        void ClearDepthBuffer(float_t depth) override;
        void ClearColorBuffer(const ClearColors& clearColors) override;
        void ClearDepthAttachment(float_t depth) override;

        void WriteMemoryBarrier(MemoryBarrierType type) override;

        void UpdateDescriptorSets(uint32_t descriptorSet, const SRDescriptorUpdateInfos& updateInfo) override;
        void UpdateUBO(uint32_t UBO, void* pData, uint64_t size, bool sizesMustBeEqual) override;
        void UpdateSSBO(uint32_t SSBO, void* pData, uint64_t size) override;
        void ReadSSBO(uint32_t SSBO, void* pData, uint64_t size) override;
        void FlushSSBO(uint32_t SSBO, uint64_t offset, uint64_t size) override;

        bool MapSSBO(uint32_t SSBO, void** ppData) override;
        void UnMapSSBO(uint32_t SSBO) override;

        void PushConstants(void* pData, uint64_t size) override;

        void UseShader(uint32_t shaderProgram) override;
        void UnUseShader() override;

        void Draw(uint32_t count) override;
        void DrawIndices(uint32_t count) override;

        void Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) override;

        void BindAttachment(uint8_t activeTexture, uint32_t textureId) override;
        void BindVBO(uint32_t VBO, uint32_t slot, VertexInputRate inputRate) override;
        void BindIBO(uint32_t IBO) override;
        void BindTexture(uint8_t activeTexture, uint32_t textureId) override;
        bool BindDescriptorSet(uint32_t descriptorSet) override;
        void BindFrameBuffer(FramebufferPtr pFBO) override;
        void BindSSBO(uint32_t SSBO) override;

        void ResetLastShader() override;

    private:
        void InitGLSLCompiler();
        void InitEvoVulkanHooks();
    #ifdef SR_RENDER_USE_GLSL_LANG_LIB
        SR_NODISCARD SR_UTILS_NS::Vector<uint32_t> CompileSpirV(const SR_UTILS_NS::String& path, uint32_t threadIndex);
    #endif
        void FlushVBOBuffers();
        void FlushGraphicsDescriptorSet();

        void CleanupCompletedRequests();
        void DestroyAsyncComputes();
        void WaitAllAsyncComputes();
        void DestroyUpscalers();
        /// Закрывает текущую часть закешированного буфера кадра и начинает следующую
        bool SplitFrameCmdBuffer();
        void BeginTracyFrameZone();
        void EndTracyFrameZone();

    private:
        /// Задача, в которую сейчас пишутся команды вычислений (см. BeginAsyncCompute), SR_ID_INVALID - нет
        int32_t m_asyncComputeRecording = SR_ID_INVALID;

        bool m_isGlslLangInit = false;
        bool m_isGlslLangCached = false;
        uint64_t m_glslLangInitTaskId = SR_ID_INVALID;
        std::mutex m_glslLangMutex;
        SR_UTILS_NS::RawPointerHolder<SR_UTILS_NS::MonotonicAllocator> m_glslLangAllocator;
        SR_UTILS_NS::Vector<SR_UTILS_NS::RawPointerHolder<SR_UTILS_NS::MonotonicAllocator>> m_glslLangAllocators;
        SR_UTILS_NS::Vector<SRTextureCreateInfo> m_asyncTextureCreateInfos;

        VulkanPipelineInternalData* m_internalData = nullptr;

        EvoVulkan::Complexes::FrameBuffer* m_currentVkFrameBuffer = nullptr;
        EvoVulkan::Complexes::Shader* m_currentVkShader = nullptr;
        EvoVulkan::Complexes::Shader* m_lastVkShader = nullptr;
        /// Хендл зависит и от кадрового буфера, поэтому кеш действует только внутри render pass
        mutable const SR_GTYPES_NS::Shader* m_pCachedHandleShader = nullptr;
        mutable void* m_cachedShaderHandle = nullptr;
        EvoVulkan::Core::VulkanKernel* m_kernel = nullptr;

        VulkanTools::MemoryManager* m_memory = nullptr;

        std::atomic<uint64_t> m_nextWorkId;
        SR_UTILS_NS::String m_tmpFormatBuffer;

    };
}

#endif //SR_ENGINE_GRAPHICS_VULKAN_PIPELINE_H
