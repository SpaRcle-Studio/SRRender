//
// Created by Monika on 01.03.2026.
//

#ifndef SR_ENGINE_GRAPHICS_WEB_GPU_PIPELINE_H
#define SR_ENGINE_GRAPHICS_WEB_GPU_PIPELINE_H

#include <Graphics/Pipeline/Pipeline.h>

#if defined(SR_RENDER_USE_WEBGPU)
    #include <webgpu/webgpu.h>
#endif

namespace wgpu { class Buffer; }

namespace SR_GRAPH_NS {
    struct WebGPUPipelineInternalData;

    class WebGPUPipeline : public Pipeline {
        using Super = Pipeline;
    public:
        explicit WebGPUPipeline(RenderContextPtr pRenderContext);
        ~WebGPUPipeline() override;

        bool PreInit(const PipelinePreInitInfo& info) override;
        bool IsAsyncEarlyInit() const override;
        bool Init() override;
        bool PostInit() override;
        bool Destroy() override;

        bool InitOverlay() override;

        void DrawFrame() override;
        void OnFrameBuildBegin() override;
        void OnFrameBuildEnd() override;

        SR_NODISCARD PipelineType GetType() const noexcept override;

        SR_NODISCARD int32_t AllocateVBO(int32_t VBO, uint64_t size, const void* pData) override;
        SR_NODISCARD int32_t AllocateIBO(const void* pIndices, uint32_t indexSize, size_t count, int32_t VBO) override;
        bool UpdateVBO(int32_t VBO, const void* pData, uint64_t size) override;
        /// Пишет на месте, упорядоченно с отправленными командами
        bool WriteVBO(int32_t VBO, const void* pData, uint64_t size, uint64_t offset = 0) override;
        bool UpdateIBO(int32_t IBO, const void* pData, uint64_t size) override;
        SR_NODISCARD int32_t AllocateUBO(uint32_t uboSize) override;
        SR_NODISCARD int32_t AllocateSSBO(uint32_t ssboSize, SSBOUsage usage) override;
        SR_NODISCARD int32_t AllocDescriptorSet(const SR_UTILS_NS::Vector<DescriptorType>& types) override;
        SR_NODISCARD int32_t AllocateShaderProgram(const SRShaderCreateInfo& createInfo, int32_t fbo) override;
        SR_NODISCARD int32_t AllocateTexture(const SRTextureCreateInfo& createInfo) override;
        bool SupportsTextureFormat(uint32_t nativeFormat) const override;
        bool RequiresBlockAlignedTextures() const override { return true; }
        SR_NODISCARD int32_t AllocateFrameBuffer(const SRFrameBufferCreateInfo& createInfo) override;
        SR_NODISCARD int32_t AllocateCubeMap(const SRCubeMapCreateInfo& createInfo) override;
        SR_NODISCARD int32_t AllocateCmdBuffer() override;

        bool FreeDescriptorSet(int32_t* id) override;
        bool FreeVBO(int32_t* id) override;
        bool FreeIBO(int32_t* id) override;
        bool FreeUBO(int32_t* id) override;
        bool FreeFBO(int32_t* id) override;
        bool FreeSSBO(int32_t* id) override;
        bool FreeCubeMap(int32_t* id) override;
        bool FreeShader(int32_t* id) override;
        bool FreeTexture(int32_t* id) override;
        bool FreeCmdBuffer(int32_t* id) override;

        void GetFBOHandles(SR_UTILS_NS::Vector<void*>& handles) const override;
        void GetShaderHandles(SR_UTILS_NS::Vector<void*>& handles) const override;
        SR_NODISCARD UsedVideoMemoryInfo GetUsedVideoMemoryInfo() const override;

        bool IsSamplerValid(int32_t id) const override { return id >= 0; }

        void UpdateUBO(uint32_t UBO, void* pData, uint64_t size, bool sizesMustBeEqual) override;
        void UpdateSSBO(uint32_t SSBO, void* pData, uint64_t size) override;
        void PushConstants(void* pData, uint64_t size) override;

        bool MapSSBO(uint32_t SSBO, void** ppData) override;
        void UnMapSSBO(uint32_t SSBO) override;
        void FlushSSBO(uint32_t SSBO, uint64_t offset, uint64_t size) override;

        void BindFrameBuffer(FramebufferPtr pFBO) override;
        bool BeginRender() override;
        void EndRender() override;
        bool BeginCompute() override;
        void EndCompute() override;
        void WaitComputeIdle() override;
        void ClearBuffers() override;
        void ClearBuffers(float_t r, float_t g, float_t b, float_t a, float_t depth, uint8_t colorCount) override;
        void ClearBuffers(const ClearColors& clearColors, SR_UTILS_NS::Optional<float_t> depth) override;
        void SetViewport(int32_t width, int32_t height) override;
        void SetScissor(int32_t width, int32_t height) override;
        void SetSampleCount(uint8_t count) override;

        void UseShader(uint32_t shaderProgram) override;
        void BindVBO(uint32_t VBO, uint32_t slot, VertexInputRate inputRate) override;
        void BindIBO(uint32_t IBO) override;
        void BindTexture(uint8_t activeTexture, uint32_t textureId) override;
        void BindAttachment(uint8_t activeTexture, uint32_t textureId) override;
        bool BindDescriptorSet(uint32_t descriptorSet) override;
        void Draw(uint32_t count) override;
        void DrawIndices(uint32_t count) override;
        void Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) override;
        void UpdateDescriptorSets(uint32_t descriptorSet, const SRDescriptorUpdateInfos& updateInfo) override;

        SR_NODISCARD void* GetCurrentShaderHandle() const override;
        SR_NODISCARD void* GetCurrentFBOHandle() const override;
        SR_NODISCARD uint8_t GetFrameBufferSampleCount() const override;

        SR_NODISCARD uint16_t GetSwapchainImagesCount() const override { return 1; }
        SR_NODISCARD uint8_t GetCurrentImageIndex() const override { return 0; }

        /// WebGPU helpers for overlay/backends (Emscripten).
        SR_NODISCARD WGPUDevice GetWGPUDevice() const;
        SR_NODISCARD int32_t GetFramesInFlightCount() const { return 3; }
        SR_NODISCARD WGPUTextureFormat GetSurfaceFormat() const;

        /// Returns the WGPUTextureView for the texture with the given pool id,
        /// or nullptr if the id is invalid / not alive.
        SR_NODISCARD WGPUTextureView GetTextureView(uint32_t textureId) const;
        SR_NODISCARD SR_MATH_NS::FColor GetPixelColor(uint32_t textureId, uint32_t x, uint32_t y) override;
        SR_NODISCARD uint64_t RequestPixelRange(uint64_t workId, uint32_t textureId, uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;
        SR_NODISCARD bool IsPixelRangeReady(uint64_t workId) const override;
        bool GetPixelRangeResult(uint64_t workId, SR_MATH_NS::FColor* pixels, uint32_t width, uint32_t height, bool normalized = false) override;
        void ReleasePixelRangeRequest(uint64_t workId) override;


    private:
        /// Запоминает текстуру в привязанном наборе дескрипторов. Как и в Vulkan, текстуры
        /// принадлежат набору, а не шейдеру: движок привязывает их только при изменении.
        void BindTextureToDescriptorSet(uint8_t binding, uint32_t textureId, bool isAttachment);

        /// Пересобирает (если нужно) и привязывает BindGroup набора дескрипторов к @group(0).
        void FlushDescriptorBindGroup();

        /// Привязывает эмулированную группу push constants к @group(2).
        void FlushPushConstantBindGroup();

        /// Создает (или достает из кеша) BindGroup для @group(1) и привязывает его к активному проходу.
        /// В WebGPU все группы, объявленные в layout'е пайплайна, обязаны быть привязаны перед отрисовкой.
        void FlushTextureBindGroup();
        bool FlushScissor();

        /// Сбрасывает кеш BindGroup'ов текстур. Обязательно вызывать при удалении текстур,
        /// иначе в кеше останутся группы со ссылками на уничтоженные ресурсы.
        void InvalidateTextureBindGroups();

        /// То же самое для BindGroup'ов буферов (UBO/SSBO).
        void InvalidateBufferBindGroups();
        void StartReadbackMappings();
        void WriteBufferOrdered(const wgpu::Buffer& buffer, uint64_t offset, const void* data, uint64_t size);

        void ProbeSupportedSampleCount(uint8_t sampleCount);
        SR_NODISCARD uint8_t ResolveSupportedSampleCount(uint8_t requested) const noexcept;

        /// SRTextureCreateInfo::arrayLayers > 0: вид e2DArray
        SR_NODISCARD int32_t AllocateTextureArray(const SRTextureCreateInfo& createInfo);

    private:
        WebGPUPipelineInternalData* m_internalData = nullptr;
        uint64_t m_supportedSampleCounts = 1;
        uint8_t m_sampleProbePending = 0;
        uint8_t m_requestedSampleCount = 1;

    };
}

#endif //SR_ENGINE_GRAPHICS_WEB_GPU_PIPELINE_H
