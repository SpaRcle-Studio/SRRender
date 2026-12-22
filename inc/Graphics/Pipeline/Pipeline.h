//
// Created by Monika on 07.12.2022.
//

#ifndef SR_ENGINE_PIPELINE_H
#define SR_ENGINE_PIPELINE_H

#include <Graphics/Pipeline/PipelineState.h>
#include <Graphics/Pipeline/FrameBufferQueue.h>
#include <Graphics/Pipeline/ShaderUtils.h>
#include <Graphics/Pipeline/Upscaler.h>
#include <Graphics/Overlay/OverlayType.h>
#include <Graphics/Memory/SSBOUsage.h>
#include <Graphics/Utils/FrameBufferAccessMode.h>

#include <Utils/Math/Vector3.h>
#include <Utils/Math/Rect.h>
#include <Utils/Types/PoolSet.h>
#include <Utils/Types/SortedVector.h>

namespace SR_GTYPES_NS {
    class Shader;
    class Camera;
    class Framebuffer;
}

namespace SR_GRAPH_NS {
    class RenderStrategy;
    class RenderContext;
    class Overlay;
    class Window;
    class DescriptorManager;

    struct SRShaderCreateInfo;

    namespace Memory {
        class UBOManager;
    }

    struct UsedVideoMemoryInfo {
        uint64_t videoMemoryUsed = 0;
        uint64_t videoMemoryHeaps = 0;
        uint32_t descriptorSetsCount = 0;
        uint32_t shaderProgramsCount = 0;
        uint32_t UBOsCount = 0;
        uint32_t VBOsCount = 0;
        uint32_t IBOsCount = 0;
        uint32_t SSBOsCount = 0;
        uint32_t FBOsCount = 0;
        uint32_t texturesCount = 0;
    };

    #define SR_MAX_VERTEX_INPUT_BINDINGS 8

    SR_ENUM_NS_CLASS_T(MemoryBarrierType, uint8_t,
        ReadAttachmentToCompute,
        ComputeToReadAttachment,
        ComputeToCompute
    );

    SR_ENUM_NS_CLASS_T(VertexInputRate, uint8_t,
        Vertex,
        Instance
    );

    class SR_GRAPHICS_DLL_API Pipeline : public SR_HTYPES_NS::RefObject<Pipeline, SR_UTILS_NS::RefOwnership::External> {
    public:
        using Super = SR_HTYPES_NS::RefObject<Pipeline, SR_UTILS_NS::RefOwnership::External>;
        using ClearColors = SR_UTILS_NS::Vector<SR_MATH_NS::FColor>;
        using Ptr = SR_HTYPES_NS::Ref<Pipeline>;
        using ShaderPtr = SR_GTYPES_NS::Shader*;
        using FramebufferPtr = SR_GTYPES_NS::Framebuffer*;
        using RenderContextPtr = SR_HTYPES_NS::Ref<SR_GRAPH_NS::RenderContext>;
        using WindowPtr = SR_HTYPES_NS::Ref<Window>;
        using ShaderProgram = int32_t;
    public:
        explicit Pipeline(const RenderContextPtr& pContext);
        virtual ~Pipeline();

        /// ---------------------------------------- Инициализация рендера ---------------------------------------------

        /// Предназначено для инициализации всех структур и классов
        virtual bool PreInit(const PipelinePreInitInfo& info);

        virtual bool IsAsyncEarlyInit() const { return false; }

        /// Подключаем окно и настраиваем взаимодействие рендера с ним
        virtual bool Init();

        /// Профайлинг и прочие пост-штучки
        virtual bool PostInit() { return true; }

        /// Чистим все данные графического конфейера и де-инициализируем его
        virtual bool Destroy() { return true; }

        SR_NODISCARD virtual PipelineType GetType() const noexcept = 0;

        /// --------------------------------------- Главные методы рендера ---------------------------------------------

        /// Вызывается перед началом рендера, подготовка к рендеру
        virtual void PrepareFrame();
        SR_NODISCARD virtual bool IsFrameReady() const { return true; }

        /// Отрисовка кадра на экран
        /// После вызова функции кадр считается законченным и PipelineState очищается
        virtual void DrawFrame();

        /// Начало записи в буфер команд. Разделение необходимо некоторым графическим API
        virtual bool BeginCmdBuffer();

        /// Конец записи в буфер команд. Разделение необходимо некоторым графическим API
        virtual void EndCmdBuffer();

        /// Call EndGpuZone only when BeginGpuZone returns true; zones must be nested within one command buffer.
        virtual bool BeginGpuZone(SR_UTILS_NS::StringAtom name) {
            return false;
        }
        virtual void EndGpuZone() { }

        /// Начало рендера в кадровый буфер или в SwapChain
        virtual bool BeginRender();

        /// Начало вычислений в Compute Shader
        virtual bool BeginCompute();

        /// Конец вычислений в Compute Shader
        virtual void EndCompute();

        /// Обязательно нужно вызвать после успешного вызова BeginRender
        virtual void EndRender();

        virtual void SetViewport(int32_t width = -1, int32_t height = -1) { ++m_state.operations; }
        virtual void SetScissor(int32_t width = -1, int32_t height = -1);

        virtual void SwitchWindow(const WindowPtr& pWindow);

        virtual void WaitDeviceIdle();
        virtual void WaitComputeIdle();
        virtual void WaitRenderIdle();

        /// ------------------------------------- Асинхронные вычисления -----------------------------------------------
        /// Между BeginAsyncCompute и SubmitAsyncCompute все BeginCompute/EndCompute пишут в один отдельный командный буфер,
        /// который отправляется без ожидания. Готовность проверяется IsAsyncComputeComplete, после чего задачу нужно
        /// освободить ReleaseAsyncCompute. Ресурсы, которые читает/пишет задача (SSBO, дескрипторы), нельзя менять до её завершения.
        /// Между зависимыми диспатчами одной задачи нужен WriteMemoryBarrier(ComputeToCompute).
        /// SR_ID_INVALID - API не поддерживает асинхронные вычисления, вызывающий работает синхронно (как без BeginAsyncCompute).
        virtual int32_t BeginAsyncCompute() { return SR_ID_INVALID; }
        virtual bool SubmitAsyncCompute() { return false; }
        SR_NODISCARD virtual bool IsAsyncComputeRecording() const noexcept { return false; }
        SR_NODISCARD virtual bool IsAsyncComputeComplete(int32_t taskId) const { return true; }
        virtual void WaitAsyncCompute(int32_t taskId) { }
        virtual void ReleaseAsyncCompute(int32_t taskId) { }

        /// ------------------------------------------- Апскейлер (FSR) ------------------------------------------------
        /// Апскейлер хранит историю кадров, поэтому его команды пишутся заново каждый кадр: DispatchUpscaler во время
        /// построения (вне render pass) делит закешированный командный буфер, параметры кадра — SetUpscalerFrameParams
        /// после построения. SR_ID_INVALID из AllocateUpscaler - апскейлер недоступен.
        SR_NODISCARD virtual bool IsUpscalerSupported() const { return false; }
        SR_NODISCARD virtual int32_t AllocateUpscaler() { return SR_ID_INVALID; }
        virtual bool FreeUpscaler(int32_t* id) { return false; }
        virtual void SetUpscalerFrameParams(int32_t id, const UpscalerFrameParams& params) { }
        virtual bool DispatchUpscaler(int32_t id, const UpscalerTargets& targets) { return false; }

        virtual void OnFrameBuildEnd();
        virtual void OnFrameBuildBegin();

        /// ------------------------------------------ Работа с Overlay ------------------------------------------------

        virtual bool InitOverlay();
        virtual void DestroyOverlay();
        virtual void ReCreateOverlay();
        virtual void SetOverlaySurfaceDirty();

        virtual const SR_HTYPES_NS::Ref<Overlay>& GetOverlay(OverlayType overlayType) const;
        virtual void PrepareOverlay(OverlayType overlayType);
        virtual bool BeginDrawOverlay(OverlayType overlayType);
        virtual void EndDrawOverlay(OverlayType overlayType);
        virtual bool HasActiveOverlay() const;

        virtual void SetOverlayEnabled(OverlayType overlayType, bool enabled);

        /// --------------------------------------- Вспомогательные методы ---------------------------------------------

        SR_NODISCARD virtual SR_UTILS_NS::String GetVendor() const { return "None"; }
        SR_NODISCARD virtual SR_UTILS_NS::String GetRenderer() const { return "None"; }
        SR_NODISCARD virtual SR_UTILS_NS::String GetVersion() const { return "None"; }

        SR_NODISCARD RenderContextPtr GetRenderContext() const noexcept;
        SR_NODISCARD WindowPtr GetWindow() const;
        SR_NODISCARD ShaderPtr GetCurrentShader() const { ++m_state.operations; return m_state.pShader; }
        SR_NODISCARD FramebufferPtr GetCurrentFrameBuffer() const noexcept { ++m_state.operations; return m_state.pFrameBuffer; }
        SR_NODISCARD int32_t GetCurrentShaderId() const { ++m_state.operations; return m_state.shaderId; }
        SR_NODISCARD int32_t GetCurrentFrameBufferId() const noexcept { ++m_state.operations; return m_state.frameBufferId; }
        SR_NODISCARD int32_t GetCurrentUBO() const { ++m_state.operations; return m_state.UBOId; }
        SR_NODISCARD int32_t GetCurrentDescriptorSet() const noexcept { ++m_state.operations; return m_state.descriptorSetId; }
        SR_NODISCARD uint32_t GetCurrentFrameBufferLayer() const noexcept { ++m_state.operations; return m_state.frameBufferLayer; }
        SR_NODISCARD bool IsDirty() const noexcept { ++m_state.operations; return m_dirty; }
        SR_NODISCARD RenderStrategy* GetCurrentRenderStrategy() const noexcept { ++m_state.operations; return m_state.pRenderStrategy; }
        SR_NODISCARD SR_GTYPES_NS::Camera* GetCurrentCamera() const { ++m_state.operations; return m_state.pCamera; }
        SR_NODISCARD SR_FORCE_INLINE DescriptorManager& GetDescriptorManager() const noexcept { return *m_descriptorManager; }
        SR_NODISCARD SR_FORCE_INLINE Memory::UBOManager& GetUBOManager() const noexcept { return *m_uboManager; }

        SR_NODISCARD virtual uint8_t GetCurrentFrameIndex() const { return 0; }
        SR_NODISCARD virtual uint8_t GetCurrentImageIndex() const { return 0; }
        SR_NODISCARD virtual void* GetCurrentShaderHandle() const { return nullptr; }
        SR_NODISCARD virtual void* GetCurrentFBOHandle() const { return nullptr; }
        virtual void GetFBOHandles(SR_UTILS_NS::Vector<void*>& handles) const { }
        virtual void GetShaderHandles(SR_UTILS_NS::Vector<void*>& handles) const { }
        SR_NODISCARD virtual uint8_t GetFrameBufferSampleCount() const { ++m_state.operations; return 0; }
        SR_NODISCARD virtual uint8_t GetBuildIterationsCount() const noexcept { ++m_state.operations; return 0; }
        SR_NODISCARD virtual uint8_t GetSupportedSamples() const noexcept { return m_supportedSampleCount; }
        SR_NODISCARD virtual bool IsShaderConstantSupport() const { ++m_state.operations; return false; }
        SR_NODISCARD virtual bool IsShaderViewportIndexLayerSupported() const { ++m_state.operations; return false; }
        SR_NODISCARD virtual SR_MATH_NS::FColor GetPixelColor(uint32_t textureId, uint32_t x, uint32_t y) { return SR_MATH_NS::FColor(0.f); }
        
        /// Асинхронный запрос диапазона пикселей
        SR_NODISCARD virtual uint64_t RequestPixelRange(uint64_t workId, uint32_t textureId, uint32_t x, uint32_t y, uint32_t width, uint32_t height) { return SR_ID_INVALID; }
        SR_NODISCARD virtual bool IsPixelRangeReady(uint64_t workId) const { return false; }
        /// Normalized color readback leaves the default numeric picking contract unchanged.
        virtual bool GetPixelRangeResult(uint64_t workId, SR_MATH_NS::FColor* pixels, uint32_t width, uint32_t height, bool normalized = false) { return false; }
        virtual void ReleasePixelRangeRequest(uint64_t workId) { }

        /// A null framebuffer selects the presented surface.
        SR_NODISCARD uint64_t RequestFrameCapture(const SR_HTYPES_NS::Ref<SR_GTYPES_NS::Framebuffer>& pFramebuffer, uint32_t width, uint32_t height);
        SR_NODISCARD bool IsFrameCaptureReady(uint64_t request) const;
        bool GetFrameCaptureResult(uint64_t request, SR_MATH_NS::FColor* pixels);
        void ReleaseFrameCapture(uint64_t request);
        void ProcessFrameCaptures();
        SR_NODISCARD virtual uint16_t GetSwapchainImagesCount() const { return 0; }
        SR_NODISCARD virtual uint16_t GetMaxFramesInFlight() const { return 3; }

        SR_FORCE_INLINE void SetCurrentShader(ShaderPtr pShader) { ++m_state.operations; m_state.pShader = pShader; }
        SR_FORCE_INLINE void SetCurrentShaderId(int32_t id) { ++m_state.operations; m_state.shaderId = id; }
        SR_FORCE_INLINE void SetCurrentCamera(SR_GTYPES_NS::Camera* pCamera) { ++m_state.operations; m_state.pCamera = pCamera; }

        virtual void SetSwapchainImagesCount(uint16_t count) { }
        virtual void SetCurrentFrameBufferLayer(uint32_t layer);
        virtual void SetCurrentFrameBuffer(FramebufferPtr pFrameBuffer);
        virtual void SetCurrentRenderStrategy(RenderStrategy* pStrategy) { ++m_state.operations; m_state.pRenderStrategy = pStrategy; }
        virtual void SetFrameBufferAccessMode(FrameBufferAccessMode mode) { ++m_state.operations; }

        virtual void* GetOverlayTextureDescriptorSet(uint32_t textureId, OverlayType overlayType) const;

        virtual void PipelineError(const SR_UTILS_NS::String& msg) const;

        virtual void OnResize(const SR_MATH_NS::UVector2& size);

        virtual void CrashDriver() { }

        /// Очистка кадрового буфера цветом. Если у буфера несколько attachment'ов,
        /// то в colorCount нужно задать их количество
        virtual void ClearBuffers();
        virtual void ClearBuffers(float_t r, float_t g, float_t b, float_t a, float_t depth, uint8_t colorCount);
        virtual void ClearBuffers(const ClearColors& clearColors, SR_UTILS_NS::Optional<float_t> depth);

        virtual void ClearDepthBuffer(float_t depth);
        virtual void ClearColorBuffer(const ClearColors& clearColors);

        //virtual void TransitionImage(uint32_t textureId);
        virtual void WriteMemoryBarrier(MemoryBarrierType type) { ++m_state.operations; }

        /// Clear depth attachment inside active RenderPass using vkCmdClearAttachments
        /// This is the correct way to clear attachments during rendering without ending RenderPass
        virtual void ClearDepthAttachment(float_t depth);

        /// Устанавливает состояние графического конвейера.
        /// Если грязный, то будет перестроена сцена
        /// Если чистый, то считаем, что постороение сцены завершено
        /// pCaller - имя Tracy-зоны "SetDirty <- pCaller", по ней видно, кто вызывает перестроение
        virtual void SetDirty(bool dirty, const char* pCaller = __builtin_FUNCTION());

        /// ---------------------------------------- Мультисемплинг и VSync --------------------------------------------

        virtual void OnMultiSampleChanged();
        virtual void UpdateMultiSampling();
        virtual void SetSampleCount(uint8_t count);

        virtual void SetVSyncEnabled(bool enabled) { }

        /// ------------------------------------------------ Глубина ---------------------------------------------------

        /// Reverse-Z: ближняя плоскость в глубине 1, дальняя (бесконечность) в 0. Движок везде мыслит обычной
        /// глубиной (1 - дальняя, сравнение Less), конвейер сам переводит значения очистки и сравнения.
        /// Меняется до создания шейдерных программ, иначе нужна их перезагрузка.
        void SetReverseDepth(bool enabled) noexcept { m_reverseDepth = enabled; }
        SR_NODISCARD bool IsReverseDepth() const noexcept { return m_reverseDepth; }
        SR_NODISCARD float_t ResolveDepthValue(float_t depth) const noexcept { return m_reverseDepth ? 1.f - depth : depth; }
        SR_NODISCARD DepthCompare ResolveDepthCompare(DepthCompare depthCompare) const noexcept;

        SR_NODISCARD uint32_t GetFramesPerSecond() const noexcept { return m_framesPerSecond; }
        SR_NODISCARD const PipelineState& GetPreviousState() const { return m_previousState; }
        SR_NODISCARD const PipelineState& GetBuildState(uint8_t frameIndex) const;
        SR_NODISCARD const PipelineState& GetState() const { return m_state; }
        SR_NODISCARD uint8_t GetSamplesCount() const;
        SR_NODISCARD bool IsMultiSamplingSupported() const noexcept;
        SR_NODISCARD virtual bool IsVSyncEnabled() const { return false; }
        /// Изменился ли текущий шейдер после UseShader. Даже если был вызван UnUseShader. Низкоуровневая проверка.
        SR_NODISCARD bool IsShaderChanged() const noexcept { return m_isShaderChanged; }
        SR_NODISCARD bool IsRenderState() const noexcept { return m_isRenderState; }
        SR_NODISCARD bool IsFBOQueueValid() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::Vector<uint32_t>& GetCmdBuffersQueue() const noexcept { return m_cmdBuffersQueue; }

        /// ------------------------------------------ Работа с памятью ------------------------------------------------

        SR_NODISCARD virtual UsedVideoMemoryInfo GetUsedVideoMemoryInfo() const { return UsedVideoMemoryInfo(); }

        SR_NODISCARD virtual int32_t AllocateVBO(int32_t VBO, uint64_t size, const void* pData) { return SR_ID_INVALID; }
        SR_NODISCARD virtual int32_t AllocateIBO(const void* pIndices, uint32_t indexSize, size_t count, int32_t VBO) { return SR_ID_INVALID; }
        /// Запись данных в начало уже выделенного буфера без пересоздания. false - буфер меньше данных или не существует
        virtual bool UpdateVBO(int32_t VBO, const void* pData, uint64_t size) { return false; }
        /// Запись по смещению offset на месте, без замены буфера. Вызывающий гарантирует, что GPU записываемую часть сейчас
        /// не читает (например, свой буфер на каждый кадр). false - буфер меньше, не существует или запись не поддерживается
        virtual bool WriteVBO(int32_t VBO, const void* pData, uint64_t size, uint64_t offset = 0) { return false; }
        virtual bool UpdateIBO(int32_t IBO, const void* pData, uint64_t size) { return false; }
        SR_NODISCARD virtual int32_t AllocateUBO(uint32_t uboSize) { return SR_ID_INVALID; }
        SR_NODISCARD virtual int32_t AllocateSSBO(uint32_t ssboSize, SSBOUsage usage) { return SR_ID_INVALID; }
        SR_NODISCARD virtual int32_t AllocDescriptorSet(const SR_UTILS_NS::Vector<DescriptorType>& types) { return SR_ID_INVALID; }
        SR_NODISCARD virtual int32_t AllocateShaderProgram(const SRShaderCreateInfo& createInfo, int32_t fbo) { return SR_ID_INVALID; };
        SR_NODISCARD virtual bool SupportsTextureFormat(uint32_t nativeFormat) const { return false; }
        SR_NODISCARD virtual bool RequiresBlockAlignedTextures() const { return false; }
        SR_NODISCARD virtual int32_t AllocateTexture(const SRTextureCreateInfo& createInfo) { return SR_ID_INVALID; };
        SR_NODISCARD virtual int32_t AllocateFrameBuffer(const SRFrameBufferCreateInfo& createInfo) { return SR_ID_INVALID; };
        SR_NODISCARD virtual int32_t AllocateCubeMap(const SRCubeMapCreateInfo& createInfo) { return SR_ID_INVALID; };
        SR_NODISCARD virtual int32_t AllocateCmdBuffer() { return SR_ID_INVALID; }

        virtual bool FreeDescriptorSet(int32_t* id) { return false; }
        virtual bool FreeVBO(int32_t* id) { return false; }
        virtual bool FreeIBO(int32_t* id) { return false; }
        virtual bool FreeUBO(int32_t* id) { return false; }
        virtual bool FreeFBO(int32_t* id) { return false; }
        virtual bool FreeSSBO(int32_t* id) { return false; }
        virtual bool FreeCubeMap(int32_t* id) { return false; }
        virtual bool FreeShader(int32_t* id) { return false; }
        virtual bool FreeTexture(int32_t* id) { return false; }
        virtual bool FreeCmdBuffer(int32_t* id) { return false; }

        virtual bool IsSamplerValid(int32_t id) const { return false; }

        /// ------------------------------------------ Вызовы отрисовки ------------------------------------------------

        /// Отрисовка вершин по индексам
        virtual void DrawIndices(uint32_t count);

        /// Обычная отрисовка вершин
        virtual void Draw(uint32_t count);

        /// -------------------------------------------- Вычисления ----------------------------------------------------

        virtual void Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ);

        /// --------------------------------------------- Биндинги -----------------------------------------------------

        virtual void UseShader(uint32_t shaderProgram);
        virtual void UnUseShader();

        virtual void BindFrameBuffer(FramebufferPtr pFBO);
        virtual void BindCmdBuffer(uint32_t cmdBuffer);

        /// Vertex Buffer Object - биндими для рендера вершин
        virtual void BindVBO(uint32_t VBO, uint32_t slot, VertexInputRate inputRate);

        /// Index Buffer Object - биндим для рендера вершин по индексам
        virtual void BindIBO(uint32_t IBO);

        /// Uniform Buffer Object - обеспечивает привязку для передачм данных в шейдеры
        virtual void BindUBO(uint32_t UBO);

        /// Shader Storage Buffer Object - обеспечивает привязку для передачм данных в шейдеры
        virtual void BindSSBO(uint32_t SSBO);

        virtual bool MapSSBO(uint32_t SSBO, void** ppData) { return false; }
        virtual void UnMapSSBO(uint32_t SSBO) {}

        virtual void FlushSSBO(uint32_t SSBO, uint64_t offset, uint64_t size);

        /// Обеспечивает обновление данных в шейдере
        virtual void UpdateUBO(uint32_t UBO, void* pData, uint64_t size, bool sizesMustBeEqual);

        /// Обеспечивает обновление данных в шейдере
        virtual void UpdateSSBO(uint32_t SSBO, void* pData, uint64_t size);

        /// Читает данные из SSBO в память
        virtual void ReadSSBO(uint32_t SSBO, void* pData, uint64_t size);

        /// Привязываем к дескриптору юниформы. Работает не во всех API
        virtual void UpdateDescriptorSets(uint32_t descriptorSet, const SRDescriptorUpdateInfos& updateInfo);

        /// Передает данные в шейдер, которые не будут обновляться до следующего перерисовывания сцены.
        /// Поддерживается не всеми API
        virtual void PushConstants(void* pData, uint64_t size);

        void PushScissor(const SR_MATH_NS::IRect& scissor);
        void PopScissor();

        virtual void BindTexture(uint8_t activeTexture, uint32_t textureId);
        virtual void BindAttachment(uint8_t activeTexture, uint32_t textureId);

        /// Привязка UBO к набору дескрипторов. Поддерживается не всеми API
        virtual bool BindDescriptorSet(uint32_t descriptorSet);

        virtual void ResetLastShader();

        void SetNoneTextureId(int32_t id) { m_noneTextureId = id; }
        /// Заглушка для слотов sampler2DArray
        void SetNoneTextureArrayId(int32_t id) { m_noneTextureArrayId = id; }

        void SetDrawInstancesCount(uint32_t count, uint32_t start = 0);
        void ResetDrawInstancesCount();
        /// Текущее число инстансов draw call. Не 1 - проход рисует объекты инстансингом сам (например, несколько каскадов теней)
        SR_NODISCARD uint32_t GetDrawInstancesCount() const noexcept { return m_drawInstancesCount; }
        SR_NODISCARD uint32_t GetDrawInstancesStart() const noexcept { return m_drawInstancesStart; }

        /// Draw/DrawIndices берут аргументы из VBO (раскладка VkDrawIndirectCommand / VkDrawIndexedIndirectCommand),
        /// их число вершин и инстансов игнорируется. Буфер можно переписывать после записи
        /// командного буфера - так меняется число инстансов без его перезаписи. SR_ID_INVALID - обычный вызов.
        /// count команд подряд с offset (байты) рисуются одним вызовом, если API умеет multi-draw, иначе по одной.
        /// firstInstance не 0 - только при IsIndirectFirstInstanceSupported
        void SetDrawIndirectBuffer(int32_t VBO, uint64_t offset = 0, uint32_t count = 1) noexcept {
            m_drawIndirectVBO = VBO;
            m_drawIndirectOffset = offset;
            m_drawIndirectCount = count;
        }
        SR_NODISCARD int32_t GetDrawIndirectBuffer() const noexcept { return m_drawIndirectVBO; }
        SR_NODISCARD virtual bool IsIndirectFirstInstanceSupported() const { return false; }

    protected:
        Memory::UBOManager* m_uboManager = nullptr;
        struct FrameCaptureRequest {
            SR_HTYPES_NS::Ref<SR_GTYPES_NS::Framebuffer> pFramebuffer;
            uint32_t width = 0;
            uint32_t height = 0;
            uint64_t readback = SR_ID_INVALID;
            bool submitted = false;
        };
        /// Запросы создаются и читаются из потока движка, а отправляются из потока рендера (ProcessFrameCaptures)
        mutable std::mutex m_frameCapturesMutex;
        SR_UTILS_NS::Map<uint64_t, FrameCaptureRequest> m_frameCaptures;
        uint64_t m_nextFrameCapture = 0;
        DescriptorManager* m_descriptorManager = nullptr;

        SR_UTILS_NS::Map<OverlayType, SR_HTYPES_NS::Ref<Overlay>> m_overlays;

        PipelinePreInitInfo m_preInitInfo;

        SR_UTILS_NS::Vector<uint32_t> m_cmdBuffersQueue;

        bool m_isComputeState = false;
        bool m_isRenderState = false;
        bool m_isCmdState = false;
        bool m_enableGPUAssist = false;
        bool m_enableValidationLayers = false;
        bool m_enableValidationDebug = false;

        mutable uint64_t m_errorsCount = 0;

        std::atomic<bool> m_dirty = false;

        WindowPtr m_window;
        RenderContextPtr m_renderContext;

        SR_HTYPES_NS::PoolSet<bool> m_bindedDescriptors;

        struct FBOBindingValidation {
            FramebufferPtr pFrameBuffer = nullptr;
            uint32_t layer = 0;
            bool operator==(const FBOBindingValidation& other) const {
                return pFrameBuffer == other.pFrameBuffer && layer == other.layer;
            }
            bool operator<(const FBOBindingValidation& other) const {
                if (pFrameBuffer == other.pFrameBuffer) {
                    return layer < other.layer;
                }
                return pFrameBuffer < other.pFrameBuffer;
            }
        };
        SR_UTILS_NS::SortedVector<FBOBindingValidation> m_bindedFrameBuffers;

        PipelineState m_state;
        PipelineState m_previousState;
        /// Состояние, которое было на момент постоения сцены рендера
        SR_UTILS_NS::Vector<PipelineState> m_buildStates;

        /// Все параметры, относящиется к мультисемплингу
        SR_UTILS_NS::Optional<uint8_t> m_newSampleCount;
        uint8_t m_currentSampleCount = 1;
        uint8_t m_requiredSampleCount = 1;
        uint8_t m_supportedSampleCount = 0;
        bool m_isMultiSampleSupported = false;

        uint32_t m_frames = 0;
        uint32_t m_drawInstancesCount = 1;
        uint32_t m_drawInstancesStart = 0;
        int32_t m_drawIndirectVBO = SR_ID_INVALID;
        uint64_t m_drawIndirectOffset = 0;
        uint32_t m_drawIndirectCount = 1;
        uint32_t m_framesPerSecond = 0;
        SR_UTILS_NS::Optional<SR_UTILS_NS::TimePointType> m_lastSecond;

        int32_t m_noneTextureId = SR_ID_INVALID;
        int32_t m_noneTextureArrayId = SR_ID_INVALID;

        bool m_isShaderChanged = true;
        bool m_reverseDepth = false;

        SR_UTILS_NS::Vector<SR_MATH_NS::IRect> m_scissorsStack;

    };
}

#endif //SR_ENGINE_PIPELINE_H
