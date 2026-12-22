//
// Created by Monika on 15.09.2023.
//

#include <Graphics/Render/RenderContext.h>
#include <Graphics/Types/Framebuffer.h>
#include <Graphics/Types/Shader.h>
#include <Graphics/Window/Window.h>
#include <Graphics/Pipeline/Vulkan/VulkanPipeline.h>
#include <Graphics/Loaders/TextureContainer.h>
#include <Graphics/Pipeline/Vulkan/VulkanKernel.h>
#include <Graphics/Pipeline/Vulkan/AbstractCasts.h>
#include <Graphics/Pipeline/Vulkan/VulkanTracy.h>
#include <Graphics/Pipeline/Vulkan/VulkanMemory.h>
#include <Graphics/Pipeline/Vulkan/VulkanFSRUpscaler.h>
#include <Graphics/Pipeline/FidelityFXLibrary.h>
#include <Graphics/Overlay/Overlay.h>

#include <EvoVulkan/Types/CmdBuffer.h>
#include <EvoVulkan/Types/CmdPool.h>
#include <EvoVulkan/Types/VmaBuffer.h>
#include <EvoVulkan/Types/Surface.h>
#include <EvoVulkan/Tools/VulkanTools.h>
#include <EvoVulkan/Complexes/Shader.h>

#ifdef SR_USE_IMGUI
    #include <Graphics/Overlay/VulkanImGuiOverlay.h>
#endif

#ifdef SR_LINUX
    #include <Graphics/Window/GLFWWindow.h>
#endif

#ifdef SR_WIN32
    #include <Graphics/Window/Win32Window.h>
#endif

#ifdef SR_RENDER_USE_GLSL_LANG_LIB
    #include <Graphics/Pipeline/GLSLDefaultTBuiltInResource.h>
#endif

#ifdef SR_COMMON_USE_NATIVE_WAYLAND
    #include <Graphics/Window/WaylandWindow.h>
#endif

#ifdef SR_ANDROID
    #include <Graphics/Window/AndroidWindow.h>
    #include <Utils/Platform/AndroidLifecycle.h>
#endif

#include <Utils/Common/Features.h>
#include <Utils/Common/CLIManager.h>
#include <Utils/Common/StoreUtils.h>
#include <Utils/Common/Vertices.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Memory/Allocator.h>
#include <Utils/Memory/MemoryLiterals.h>
#include <Utils/TaskManager/TaskManager.h>
#include <Utils/Platform/Platform.h>

namespace SR_GRAPH_NS {
    /// Структура для хранения состояния асинхронного запроса пикселей
    struct PixelRangeRequest {
        uint32_t textureId = 0;
        uint32_t x = 0;
        uint32_t y = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        VkFence fence = VK_NULL_HANDLE;
        EvoVulkan::Types::VmaBuffer* pBuffer = nullptr;
        EvoVulkan::Types::CmdBuffer* pCmdBuffer = nullptr;
        VkImageLayout originalLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkFormat format = VK_FORMAT_UNDEFINED;
        bool isReady = false;
        bool submitted = false;
    };

    struct VulkanPipelineInternalData {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        tracy::VkCtx* pTracyContext = nullptr;
        alignas(tracy::VkCtxScope) uint8_t tracyFrameStorage[sizeof(tracy::VkCtxScope)];
        alignas(tracy::VkCtxScope) uint8_t tracyRenderStorage[sizeof(tracy::VkCtxScope)];
        tracy::VkCtxScope* pTracyFrameZone = nullptr;
        tracy::VkCtxScope* pTracyRenderZone = nullptr;
        bool tracyComputeZone = false;
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, SR_UTILS_NS::Map<uint64_t, tracy::SourceLocationData>> tracyRenderSources;
        struct TracyPassSlot {
            alignas(tracy::VkCtxScope) uint8_t storage[sizeof(tracy::VkCtxScope)];
            tracy::VkCtxScope* pZone = nullptr;
        };
        uint32_t tracyPassDepth = 0;
        SR_UTILS_NS::Map<uint32_t, TracyPassSlot> tracyPassSlots;
        SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, tracy::SourceLocationData> tracyPassSources;
	#endif
        VkViewport viewport = { };
        VkRect2D scissor = { };
        VkRect2D activeScissor = { };
        VkRenderPassBeginInfo renderPassBI = { };
        VkCommandBufferBeginInfo cmdBufInfo = { };

        struct VBOBind {
            VkBuffer pBuffer = VK_NULL_HANDLE;
            VertexInputRate inputRate = VertexInputRate::Vertex;
            bool operator==(const VBOBind& other) const {
                return pBuffer == other.pBuffer && inputRate == other.inputRate;
            }
            bool operator!=(const VBOBind& other) const { return !(*this == other); }
        };
        std::array<VBOBind, SR_MAX_VERTEX_INPUT_BINDINGS> VBOs;
        bool isVBOsDirty = true;

        VkDescriptorSet currentDescriptorSet = VK_NULL_HANDLE;
        /// Набор, привязанный к графической точке currentCmd. Сбрасывается при смене шейдера и начале записи буфера
        VkDescriptorSet boundGraphicsDescriptorSet = VK_NULL_HANDLE;
        VkCommandBuffer boundGraphicsDescriptorCmd = VK_NULL_HANDLE;

        VkCommandBuffer currentCmd  = VK_NULL_HANDLE;
        VkPipelineLayout currentLayout = VK_NULL_HANDLE;

        SR_UTILS_NS::Vector<VkWriteDescriptorSet> writeDescriptorSets;
        mutable SR_HTYPES_NS::FlatHashMap<uint64_t, PixelRangeRequest> pixelRequests;
        SR_UTILS_NS::Vector<VkClearValue> clearValues;
        SR_UTILS_NS::Vector<VkDescriptorType> descriptorTypes;

        /// Асинхронная задача вычислений: свой командный буфер и фенс, переиспользуется после ReleaseAsyncCompute
        struct AsyncCompute {
            VkCommandBuffer cmd = VK_NULL_HANDLE;
            VkFence fence = VK_NULL_HANDLE;
            bool isBusy = false;
            bool isSubmitted = false;
        };
        SR_UTILS_NS::Vector<AsyncCompute> asyncComputes;
        /// Отдельный пул семейства compute с поштучным сбросом: пул kernel'а сбрасывается целиком в каждом BeginCompute
        EvoVulkan::Types::CmdPool* pAsyncComputePool = nullptr;
        /// Командный буфер, который был текущим до BeginAsyncCompute (восстанавливается в SubmitAsyncCompute)
        VkCommandBuffer cmdBeforeAsyncCompute = VK_NULL_HANDLE;

	#ifdef SR_RENDER_USE_FIDELITYFX
        struct UpscalerPoint {
            int32_t upscalerId = SR_ID_INVALID;
            VulkanUpscalerDispatch dispatch;
        };
        /// Кадр изображения свапчейна: основной буфер, затем по точке апскейлера — его покадровый буфер
        /// upscalerCommands[i] и закешированная часть segments[i]
        struct FrameCommands {
            SR_UTILS_NS::Vector<UpscalerPoint> upscalerPoints;
            SR_UTILS_NS::Vector<VkCommandBuffer> segments;
            SR_UTILS_NS::Vector<VkCommandBuffer> upscalerCommands;
        };
        SR_UTILS_NS::Vector<FrameCommands> frameCommands;
        /// Пул частей кадра с поштучным сбросом: пул кадра kernel'а сбрасывается только при перестроении
        EvoVulkan::Types::CmdPool* pSegmentsPool = nullptr;
        SR_HTYPES_NS::FlatHashMap<int32_t, SR_UTILS_NS::RawPointerHolder<VulkanFSRUpscaler>> upscalers;
        int32_t nextUpscalerId = 0;
	#endif
    };

    namespace Details {
        VkRect2D ToVkRect2D(const SR_MATH_NS::IRect& rect) {
            return EvoVulkan::Tools::Initializers::Rect2D(
                static_cast<int32_t>(rect.position.x),
                static_cast<int32_t>(rect.position.y),
                static_cast<uint32_t>(rect.size.x),
                static_cast<uint32_t>(rect.size.y)
            );
        }

        bool CompareVkRect2D(const VkRect2D& a, const VkRect2D& b) {
            return a.offset.x == b.offset.x &&
                   a.offset.y == b.offset.y &&
                   a.extent.width == b.extent.width &&
                   a.extent.height == b.extent.height;
        }
    }

    SR_UTILS_NS::String VulkanPipeline::GetVendor() const {
        if (m_kernel && m_kernel->GetDevice()) {
            return m_kernel->GetDevice()->GetName();
        }
        return "Invalid";
    }

    VulkanPipeline::VulkanPipeline(const Pipeline::RenderContextPtr& pContext)
        : Super(pContext)
    {
        m_internalData = new VulkanPipelineInternalData();
    }

    VulkanPipeline::~VulkanPipeline() {
        SR_SAFE_DELETE_PTR(m_kernel);
        SR_SAFE_DELETE_PTR(m_internalData);
    }

    bool VulkanPipeline::InitOverlay() {
        SR_TRACY_ZONE;

    #ifdef SR_USE_IMGUI
        if (SR_UTILS_NS::StoreUtils::Temp::GetBool("ImGuiOverlayEnabled")) {
            auto&& pImGuiOverlay = m_overlays[OverlayType::ImGui];
            pImGuiOverlay = new VulkanImGuiOverlay(GetThis());
            if (!pImGuiOverlay->Init()) {
                PipelineError("VulkanPipeline::InitOverlay() : failed to initialize ImGui overlay!");
                return false;
            }
            SR_LOG("VulkanPipeline::InitOverlay() : imgui overlay initialized!");
        }
        else {
            SR_LOG("VulkanPipeline::InitOverlay() : imgui overlay is disabled!");
        }
    #endif

        return Pipeline::InitOverlay();
    }

    bool VulkanPipeline::Destroy() {
        SR_INFO("VulkanPipeline::Destroy() : destroying vulkan pipeline...");

    #ifdef SR_RENDER_USE_GLSL_LANG_LIB
        if (m_isGlslLangInit) {
            SR_UTILS_NS::TaskManager::Instance().Wait(m_glslLangInitTaskId);
            m_isGlslLangInit = false;
            m_isGlslLangCached = false;
            SR_UTILS_NS::SetThreadLocalAllocator(m_glslLangAllocator.Get());
            glslang::FinalizeProcess();
            SR_UTILS_NS::SetThreadLocalAllocator(nullptr);
            m_glslLangAllocator.Reset();
        }
    #endif

        WaitDeviceIdle();
        SR_TRACY_DESTROY(SR_UTILS_NS::TracyType::Vulkan);
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        m_internalData->pTracyContext = nullptr;
	#endif

        // Освобождаем все активные запросы пикселей
        if (m_kernel && m_kernel->GetDevice()) {
            for (auto&& [workId, request] : m_internalData->pixelRequests) {
                // Ждем завершения операции перед освобождением ресурсов
                if (request.submitted && !request.isReady && request.fence != VK_NULL_HANDLE) {
                    vkWaitForFences(*m_kernel->GetDevice(), 1, &request.fence, VK_TRUE, UINT64_MAX);
                }

                if (request.pBuffer) {
                    delete request.pBuffer;
                }
                if (request.pCmdBuffer) {
                    delete request.pCmdBuffer;
                }
                if (request.fence != VK_NULL_HANDLE) {
                    EvoVulkan::Tools::DestroyVulkanFence(*m_kernel->GetDevice(), &request.fence);
                }
            }
            m_internalData->pixelRequests.clear();
        }

        DestroyAsyncComputes();
        DestroyUpscalers();

        DestroyOverlay();

        if (m_memory) {
            m_memory->Free();
            m_memory = nullptr;
        }

        if (m_kernel) {
            m_kernel->Destroy();
        }
    #ifdef SR_ANDROID
        if (m_window) {
            if (const auto window = m_window->GetImplementation<AndroidWindow>()) {
                window->SetSurfaceChangeCallback(nullptr);
            }
        }
    #endif

        EvoVulkan::Complexes::GLSLCompiler::Instance().compileFunction = nullptr;

        return Super::Destroy();
    }

    bool VulkanPipeline::PreInit(const PipelinePreInitInfo& info) {
        SR_TRACY_ZONE;

    #if defined(SR_VULKAN_LAYER_PATH)
        if (SR_PLATFORM_NS::IsFileExists(SR_UTILS_NS::Path(SR_VULKAN_LAYER_PATH).Concat("/VkLayer_khronos_validation.json"))) {
            SR_INFO("VulkanPipeline::PreInit() : found built-in vulkan sdk: {}", SR_VULKAN_LAYER_PATH);
        #if defined(_WIN32)
            SetEnvironmentVariableA("VK_ADD_LAYER_PATH", SR_VULKAN_LAYER_PATH);
        #else
            setenv("VK_ADD_LAYER_PATH", SR_VULKAN_LAYER_PATH, 1);
        #endif
        }
    #endif

    #ifdef SR_RENDER_USE_GLSL_LANG_LIB
        if (!m_isGlslLangInit) {
            SR_TRACY_ZONE_N("GLSL Init")
            m_isGlslLangInit = true;
            glslang::InitializeProcess();
            m_glslLangInitTaskId = SR_UTILS_NS::TaskManager::Instance().ExecuteAsync([this](auto&&) {
                InitGLSLCompiler();
            }, SR_UTILS_NS::TaskPriority::High);
            SR_UTILS_NS::TaskManager::Instance().SetDescription(m_glslLangInitTaskId, "Init GLSL compiler");
        }
    #endif

        if (!Pipeline::PreInit(info)) {
            PipelineError("VulkanPipeline::PreInit() : failed to pre-initialize pipeline!");
            return false;
        }

        InitEvoVulkanHooks();

        m_enableValidationDebug = SR_UTILS_NS::Features::Instance().Enabled("VulkanValidation", false);
        m_enableGPUAssist = SR_UTILS_NS::Features::Instance().Enabled("VulkanGPUAssist", false) &&
            !SR_UTILS_NS::CLIManager::Instance().IsFlagPresent(SR_UTILS_NS::CLIFlags::NoGpuAssist);

    #ifdef SR_ANDROID
        m_enableGPUAssist = false;
        m_enableValidationLayers = false;
    #else
        m_enableValidationLayers = m_enableValidationDebug;
    #endif

        m_kernel = new SR_GRAPH_NS::VulkanKernel(GetThis());

        if (m_enableValidationLayers) {
            m_kernel->SetValidationLayersEnabled(true);
        }

        if (m_enableValidationDebug) {
            m_kernel->SetValidationDebugEnabled(true);
        }

        if (m_enableGPUAssist) {
            m_kernel->SetGPUAssistEnabled(true);
        }

        m_internalData->viewport = EvoVulkan::Tools::Initializers::Viewport(1, 1, 0, 0);
        m_internalData->scissor = EvoVulkan::Tools::Initializers::Rect2D(0, 0, 0, 0);
        m_internalData->cmdBufInfo = EvoVulkan::Tools::Initializers::CommandBufferBeginInfo();
        m_internalData->renderPassBI = EvoVulkan::Tools::Insert::RenderPassBeginInfo(0, 0, VK_NULL_HANDLE, VK_NULL_HANDLE, nullptr, 0);

        m_kernel->SetMultisampling(m_requiredSampleCount);
        m_kernel->SetSwapchainImagesCount(m_renderContext->GetActiveGraphicsSettings().swapchainImages);

        SR_UTILS_NS::Vector<const char*> validationLayers;
        SR_UTILS_NS::Vector<const char*> instanceExtensions;

        validationLayers.reserve(32);
        instanceExtensions.reserve(32);

    #ifndef SR_LINUX
        instanceExtensions = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            /// VK_KHR_SEPARATE_DEPTH_STENCIL_LAYOUTS_EXTENSION_NAME,
        #ifdef SR_WIN32
            VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
        #endif
        #ifdef SR_ANDROID
            #ifdef VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
                VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
            #else
                #error VK_KHR_ANDROID_SURFACE_EXTENSION_NAME is not available!
            #endif
        #endif
        };
    #elif defined(SR_RENDER_GLFW)
        uint32_t count = 0;
        auto&& glfwInstanceExtensions = glfwGetRequiredInstanceExtensions(&count);

        if (!glfwInstanceExtensions) {
            PipelineError("VulkanPipeline::PreInit() : failed to get required instance extensions!");
            return false;
        }

        for (uint32_t i = 0; i < count; ++i) {
            instanceExtensions.emplace_back(glfwInstanceExtensions[i]);
        }
    #elif defined(SR_COMMON_USE_NATIVE_WAYLAND)
        instanceExtensions.emplace_back(VK_KHR_SURFACE_EXTENSION_NAME);
        instanceExtensions.emplace_back(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME);
    #endif //SR_LINUX

        if (m_enableValidationLayers) {
            instanceExtensions.emplace_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            if (m_enableGPUAssist) {
                instanceExtensions.emplace_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
            }
            validationLayers.emplace_back("VK_LAYER_KHRONOS_validation");
        }

        if (!m_kernel->PreInit(info.appName, info.engineName, info.GLSLCompilerPath.ToStringRef(),
            instanceExtensions,
            validationLayers
        )) {
            PipelineError("VulkanPipeline::PreInit() : failed to pre-init Evo Vulkan kernel!");
            return false;
        }

    #if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        SR_UTILS_NS::TracyContextManager::Instance().VulkanDestroy = [](void* pContext) {
            TracyVkDestroy((tracy::VkCtx*)pContext);
        };
    #endif

        return true;
    }

    bool VulkanPipeline::Init() {
        SR_TRACY_ZONE;

        SR_GRAPH_LOG("VulkanPipeline::Init() : initializing vulkan...");

        auto&& createSurfaceFn = [this](const VkInstance &instance) -> VkSurfaceKHR {
    #ifdef VK_USE_PLATFORM_WIN32_KHR
            if (auto&& pImpl = m_window->GetImplementation<Win32Window>()) {
                VkWin32SurfaceCreateInfoKHR surfaceInfo = { };
                surfaceInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
                surfaceInfo.pNext = nullptr;
                surfaceInfo.flags = 0;
                surfaceInfo.hinstance = pImpl->GetHINSTANCE();
                surfaceInfo.hwnd = pImpl->GetHWND();

                VkSurfaceKHR surface = VK_NULL_HANDLE;
                VkResult result = vkCreateWin32SurfaceKHR(instance, &surfaceInfo, nullptr, &surface);
                if (result != VK_SUCCESS) {
                    return VK_NULL_HANDLE;
                }
                else
                    return surface;
            }
            else {
                PipelineError("VulkanPipeline::Init() : window is not support this architecture!");
                return VK_NULL_HANDLE;
            }
    #elif defined(SR_ANDROID)
            if (auto&& pImpl = m_window->GetImplementation<AndroidWindow>()) {
                VkAndroidSurfaceCreateInfoKHR surfaceInfo = { };
                surfaceInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
                surfaceInfo.pNext = nullptr;
                surfaceInfo.flags = 0;
                surfaceInfo.window = pImpl->GetNativeWindow();
                if (!SR_PLATFORM_NS::TryAttachAndroidRenderer(surfaceInfo.window)) {
                    return VK_NULL_HANDLE;
                }

                VkSurfaceKHR surface = VK_NULL_HANDLE;
                VkResult result = vkCreateAndroidSurfaceKHR(instance, &surfaceInfo, nullptr, &surface);
                if (result != VK_SUCCESS) {
                    SR_PLATFORM_NS::SetAndroidRendererAttached(false);
                    return VK_NULL_HANDLE;
                }
                return surface;
            }
            else {
                PipelineError("VulkanPipeline::Init() : window is not support this architecture!");
                return VK_NULL_HANDLE;
            }
    #elif defined(SR_LINUX)
        #ifdef SR_RENDER_GLFW
            if (auto&& pImpl = m_window->GetImplementation<GLFWWindow>()) {
                VkSurfaceKHR surface;
                VkResult error = glfwCreateWindowSurface(instance, pImpl->GetWindow(), nullptr, &surface);

                if (error != VK_SUCCESS) {
                    PipelineError("VulkanPipeline::Init() : GLFW window surface initialization failed!");
                    return VK_NULL_HANDLE;
                }

                return surface;
            }
            else {
                PipelineError("VulkanPipeline::Init() : failed to get window implementation!");
                return VK_NULL_HANDLE;
            }
        #elif defined(SR_COMMON_USE_NATIVE_WAYLAND)
            if (auto&& pImpl = m_window->GetImplementation<WaylandWindow>()) {
                VkWaylandSurfaceCreateInfoKHR surfaceInfo = { };
                surfaceInfo.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
                surfaceInfo.pNext = nullptr;
                surfaceInfo.flags = 0;
                surfaceInfo.display = pImpl->GetDisplay();
                surfaceInfo.surface = pImpl->IsUseClientDecorations() ? pImpl->GetClientSurface() : pImpl->GetSurface();

                VkSurfaceKHR surface = VK_NULL_HANDLE;
                VkResult result = vkCreateWaylandSurfaceKHR(instance, &surfaceInfo, nullptr, &surface);
                if (result != VK_SUCCESS) {
                    PipelineError("VulkanPipeline::Init() : failed to create wayland surface! Reason: " + SR_UTILS_NS::String(EvoVulkan::Tools::Convert::result_to_description(result)));
                    return VK_NULL_HANDLE;
                }
                return surface;
            }
            PipelineError("VulkanPipeline::Init() : window is not support this architecture!");
            return VK_NULL_HANDLE;
        #endif
    #endif
            SRHalt("Unsupported platform!");
            return VK_NULL_HANDLE;
        };

        if (m_window) {
            if (auto&& pImpl = m_window->GetImplementation<BasicWindowImpl>()) {
                m_kernel->SetSize(pImpl->GetSurfaceWidth(), pImpl->GetSurfaceHeight());
            }
        }
        else {
            SR_LOG("VulkanPipeline::Init() : window is not exists. Continuing without creating surface...");
        }

        const SR_UTILS_NS::Vector<const char*> deviceExtensions;
        const bool dynamicRenderingRequire = SR_UTILS_NS::Features::Instance().Enabled("VulkanDynamicRendering", false);

        if (!m_kernel->Init(createSurfaceFn, m_window ? m_window->GetHandle() : nullptr, deviceExtensions, dynamicRenderingRequire, m_preInitInfo.multisampling, m_preInitInfo.vsync)) {
            PipelineError("VulkanPipeline::Init() : failed to initialize Evo Vulkan kernel!");
            return false;
        }

        /// Под Wayland'ом нужно самостоятельно отслеживать изменение размеров окна
        m_kernel->SetAutoSwapChainResize(m_window && m_window->GetImplementation() && m_window->GetImplementation()->GetType() == WindowType::Wayland);

        if (auto&& pSwapchain = m_kernel->GetSwapchain()) {
            pSwapchain->SetVSync(m_preInitInfo.vsync);
        }

        SR_INFO("VulkanPipeline::Init() : creating vulkan memory manager...");
        m_memory = VulkanTools::MemoryManager::Create(m_kernel);
        if (!m_memory) {
            PipelineError("VulkanPipeline::Init() : failed to create vulkan memory manager!");
            return false;
        }

        m_supportedSampleCount = m_kernel->GetDevice()->GetMSAASamplesCount();

    #ifdef SR_ANDROID
        if (m_window) {
            if (const auto window = m_window->GetImplementation<AndroidWindow>()) {
                window->SetSurfaceChangeCallback([this](ANativeWindow* native) {
                    return static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->ChangeAndroidSurface(native);
                });
            }
        }
    #endif

        return Super::Init();
    }

    UsedVideoMemoryInfo VulkanPipeline::GetUsedVideoMemoryInfo() const {
        SR_TRACY_ZONE;

        UsedVideoMemoryInfo info = { };

        info.videoMemoryUsed = m_kernel->GetAllocator() ? m_kernel->GetAllocator()->GetAllocatedMemorySize() : 0;
        info.videoMemoryHeaps = m_kernel->GetAllocator() ? m_kernel->GetAllocator()->GetAllocatedHeapsCount() : 0;
        info.shaderProgramsCount = m_memory ? m_memory->GetShaderProgramsCount() : 0;
        info.descriptorSetsCount = m_memory ? m_memory->GetDescriptorSetsCount() : 0;
        info.UBOsCount = m_memory ? m_memory->GetUBOsCount() : 0;
        info.VBOsCount = m_memory ? m_memory->GetVBOsCount() : 0;
        info.IBOsCount = m_memory ? m_memory->GetIBOsCount() : 0;
        info.SSBOsCount = m_memory ? m_memory->GetSSBOsCount() : 0;
        info.FBOsCount = m_memory ? m_memory->GetFBOsCount() : 0;
        info.texturesCount = m_memory ? m_memory->GetTexturesCount() : 0;

        return info;
    }

    int32_t VulkanPipeline::AllocateUBO(uint32_t uboSize) {
        if (!m_isComputeState && !m_isRenderState) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::AllocateUBO() : render or compute state isn't active!");
            SRHaltOnce0();
            return SR_ID_INVALID;
        }

        if (!m_memory) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("VulkanPipeline::AllocateUBO() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        ++m_state.operations;
        ++m_state.allocations;
        m_state.allocatedMemory += uboSize;

        SRAssert2(uboSize > 0, "Incorrect UBO size!");

        if (auto&& id = m_memory->AllocateUBO(uboSize); id >= 0) {
            return id;
        }

        PipelineError("VulkanPipeline::AllocateUBO() : failed to allocate uniform buffer object!");
        return SR_ID_INVALID;
    }

    int32_t VulkanPipeline::AllocDescriptorSet(const SR_UTILS_NS::Vector<DescriptorType>& types) {
        SR_TRACY_ZONE;

        if (!m_isComputeState && !m_isRenderState) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::AllocDescriptorSet() : render state isn't active or isn't in first build iteration!");
            SRHaltOnce0();
            return SR_ID_INVALID;
        }

        if (!m_memory) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("VulkanPipeline::AllocDescriptorSet() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        ++m_state.operations;
        ++m_state.allocations;

        if (m_state.shaderId < 0) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::AllocDescriptorSet() : shader program is not set!");
            SRHaltOnce0();
            return SR_ID_INVALID;
        }

        auto&& descriptorTypes = m_internalData->descriptorTypes;
        descriptorTypes.clear();
        for (auto&& type : types) {
            descriptorTypes.emplace_back(VulkanTools::CastAbsDescriptorTypeToVk(type));
        }

        if (auto&& id = m_memory->AllocateDescriptorSet(m_state.shaderId, descriptorTypes); id >= 0) {
            return id;
        }

        PipelineError("VulkanPipeline::AllocDescriptorSet() : failed to allocate descriptor set!");
        return SR_ID_INVALID;
    }

    void* VulkanPipeline::GetCurrentFBOHandle() const {
        if (m_state.pFrameBuffer) SR_LIKELY_ATTRIBUTE {
            auto&& FBO = m_state.pFrameBuffer->GetId();

            if (FBO == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
                PipelineError("Vulkan::GetCurrentFBOHandle() : invalid FBO!");
                return nullptr;
            }

            auto&& framebuffer = m_memory->GetFBO(FBO - 1);

            if (auto&& layers = framebuffer->GetLayers(); !layers.empty()) SR_LIKELY_ATTRIBUTE {
                return (void*)layers[SR_MIN(layers.size() - 1, m_state.frameBufferLayer)]->GetRenderPass();
            }

            PipelineError("Vulkan::GetCurrentFBOHandle() : frame buffer has no layers!");
            return nullptr;
        }

        return (void*)(VkRenderPass)m_kernel->GetRenderPass(); /// Ну типо кадровый буфер
    }

    void VulkanPipeline::GetFBOHandles(SR_UTILS_NS::Vector<void*>& handles) const {
        SR_TRACY_ZONE;

        handles.reserve(m_memory->GetFBOsCount() + 1);
        handles.clear();

        if (void* pHandle = (void*)(VkRenderPass)m_kernel->GetRenderPass()) {
            handles.emplace_back(pHandle);
        }

        m_memory->ForEachFBO([&handles](int32_t index, auto&& pFBO) {
            handles.emplace_back((void*)pFBO->GetRenderPass());
        });

        {
            SR_TRACY_ZONE_N("Sort");
            std::sort(handles.begin(), handles.end());
        }
    }

    void VulkanPipeline::GetShaderHandles(SR_UTILS_NS::Vector<void*>& handles) const {
        SR_TRACY_ZONE;

        handles.reserve(m_memory->GetShaderProgramsCount() + 1);
        handles.clear();

        m_memory->ForEachShader([&handles](int32_t index, auto&& pShader) {
            handles.emplace_back(pShader->GetHandle());
        });

        {
            SR_TRACY_ZONE_N("Sort");
            std::sort(handles.begin(), handles.end());
        }
    }

    void VulkanPipeline::UseShader(uint32_t shaderProgram) {
        Pipeline::UseShader(shaderProgram);

        m_pCachedHandleShader = nullptr;
        m_internalData->currentDescriptorSet = VK_NULL_HANDLE;
        m_internalData->boundGraphicsDescriptorSet = VK_NULL_HANDLE;

        m_currentVkShader = m_memory->GetShaderProgram(shaderProgram);
        m_internalData->currentLayout = m_currentVkShader->GetPipelineLayout();

        if (m_currentVkShader == m_lastVkShader) {
            m_isShaderChanged = false;
            return;
        }

        m_currentVkShader->Bind(m_internalData->currentCmd);

        m_lastVkShader = m_currentVkShader;
        m_isShaderChanged = true;
    }

    VkFormat ToVkFormat(SR_UTILS_NS::VertexAttributeFormat format, uint8_t count) {
        switch (format) {
            case SR_UTILS_NS::VertexAttributeFormat::Float32:
                switch (count) {
                    case 1: return VK_FORMAT_R32_SFLOAT;
                    case 2: return VK_FORMAT_R32G32_SFLOAT;
                    case 3: return VK_FORMAT_R32G32B32_SFLOAT;
                    case 4: return VK_FORMAT_R32G32B32A32_SFLOAT;
                }
                break;

            case SR_UTILS_NS::VertexAttributeFormat::Float16:
                switch (count) {
                    case 1: return VK_FORMAT_R16_SFLOAT;
                    case 2: return VK_FORMAT_R16G16_SFLOAT;
                    case 3: return VK_FORMAT_R16G16B16_SFLOAT;
                    case 4: return VK_FORMAT_R16G16B16A16_SFLOAT;
                }
                break;

            case SR_UTILS_NS::VertexAttributeFormat::UInt32:
                switch (count) {
                    case 1: return VK_FORMAT_R32_UINT;
                    case 2: return VK_FORMAT_R32G32_UINT;
                    case 3: return VK_FORMAT_R32G32B32_UINT;
                    case 4: return VK_FORMAT_R32G32B32A32_UINT;
                }
                break;

            case SR_UTILS_NS::VertexAttributeFormat::UInt8:
                if (count == 4)
                    return VK_FORMAT_R8G8B8A8_UINT;
                break;
            case SR_UTILS_NS::VertexAttributeFormat::UNorm8:
                if (count == 4)
                    return VK_FORMAT_R8G8B8A8_UNORM;
                break;

            case SR_UTILS_NS::VertexAttributeFormat::SNorm8:
                if (count == 4)
                    return VK_FORMAT_R8G8B8A8_SNORM;
                break;

            case SR_UTILS_NS::VertexAttributeFormat::R10G10B10A2_UNorm:
                return VK_FORMAT_A2B10G10R10_UNORM_PACK32;

            default:
                break;
        }

        SRHalt("Unsupported vertex format!");
        return VK_FORMAT_UNDEFINED;
    }

    void BuildVkVertexInput(const SR_UTILS_NS::VertexLayoutDescriptions& descriptions,
        SR_UTILS_NS::Vector<VkVertexInputBindingDescription>& bindings,
        SR_UTILS_NS::Vector<VkVertexInputAttributeDescription>& attributes
    ) {
        bindings.clear();
        attributes.clear();

        bindings.reserve(descriptions.GetLayoutsCount());
        attributes.reserve(descriptions.GetAttributesCount());

        for (auto&& layout : descriptions.GetLayouts()) {
            if (layout.attributesCount == 0) {
                continue;
            }
            VkVertexInputBindingDescription binding = {};
            binding.binding = bindings.size();
            binding.stride = static_cast<uint32_t>(layout.GetStride());
            binding.inputRate = layout.instanced ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;

            for (uint32_t i = 0; i < layout.attributesCount; ++i) {
                const auto& attributeDescription = layout.attributes[i];

                VkVertexInputAttributeDescription vkAttributeDescription = {};
                vkAttributeDescription.binding = binding.binding;
                vkAttributeDescription.location = attributes.size();
                vkAttributeDescription.format = ToVkFormat(attributeDescription.format, attributeDescription.count);
                vkAttributeDescription.offset = static_cast<uint32_t>(attributeDescription.offset);

                attributes.push_back(vkAttributeDescription);
            }

            bindings.push_back(binding);
        }
    }

    int32_t VulkanPipeline::AllocateShaderProgram(const SRShaderCreateInfo& createInfo, int32_t fbo) {
        if (!m_memory) {
            SR_ERROR("VulkanPipeline::AllocateShaderProgram() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.allocations;

        if (fbo < 0 && createInfo.shaderType != SR_SRSL_NS::ShaderType::Compute) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("VulkanPipeline::AllocateShaderProgram() : vulkan requires valid FBO for shaders!");
            return SR_ID_INVALID;
        }

        if (!createInfo.Validate()) {
            PipelineError("VulkanPipeline::AllocateShaderProgram() : failed to validate shader create info! Create info:"
                 "\n\tPolygon mode: " + SR_UTILS_NS::String(SR_UTILS_NS::EnumReflector::ToStringAtom(createInfo.polygonMode)) +
                          "\n\tCull mode: " + SR_UTILS_NS::String(SR_UTILS_NS::EnumReflector::ToStringAtom(createInfo.cullMode)) +
                          "\n\tDepth compare: " + SR_UTILS_NS::String(SR_UTILS_NS::EnumReflector::ToStringAtom(createInfo.depthCompare)) +
                          "\n\tPrimitive topology: " + SR_UTILS_NS::String(SR_UTILS_NS::EnumReflector::ToStringAtom(createInfo.primitiveTopology))
            );
            return SR_ID_INVALID;
        }

        EvoVulkan::Types::RenderPass renderPass = m_kernel->GetRenderPass();
        if (fbo > 0) {
            renderPass = m_memory->GetFBO(fbo - 1)->GetRenderPass();
        }

        if (!renderPass.IsReady()) {
            PipelineError("VulkanPipeline::CompileShader() : internal Evo Vulkan error! Render pass isn't ready!");
            return SR_ID_INVALID;
        }

        SR_UTILS_NS::Vector<EvoVulkan::Complexes::SourceShader> modules;
        modules.reserve(createInfo.stages.size());

        for (auto&& [shaderStage, stage] : createInfo.stages) {
            modules.emplace_back(EvoVulkan::Complexes::SourceShader { stage.path.ToString(), VulkanTools::VkShaderShaderTypeToStage(shaderStage) });
        }

        if (modules.empty()) {
            SRHalt("No shader modules were found!");
            return SR_ID_INVALID;
        }

        SR_UTILS_NS::Vector<VkDescriptorSetLayoutBinding> descriptorLayoutBindings;
        if (!VulkanTools::UniformsToDescriptorLayoutBindings(createInfo.uniforms, descriptorLayoutBindings)) {
            SRHalt("VulkanPipeline::AllocateShaderProgram() : failed to create descriptor layout bindings!");
            return SR_ID_INVALID;
        }

        SR_UTILS_NS::Vector<VkPushConstantRange> pushConstants;
        VulkanTools::AbstractPushConstantToVkPushConstants(createInfo, pushConstants);

        ShaderProgram shaderProgram = m_memory->AllocateShaderProgram(renderPass);
        if (shaderProgram < 0) {
            PipelineError("VulkanPipeline::CompileShader() : failed to allocate shader program ID!");
            return SR_ID_INVALID;
        }

        auto&& pShaderProgram = m_memory->GetShaderProgram(shaderProgram);

        const EvoVulkan::Tools::ScopedLogLevel logLevelScope(EvoVulkan::Tools::LogLevel::ErrorsOnly);

        {
            SR_TRACY_ZONE_N("Load Evo Vulkan shader");

            auto&& cacheShaders = SR_UTILS_NS::ResourceManager::Instance().GetCachePath();
            SR_UTILS_NS::VFS::Instance().ResolvePath(cacheShaders, SR_UTILS_NS::FileMode::Write);
            cacheShaders = cacheShaders.Concat("Shaders");

            if (!pShaderProgram->Load(
                cacheShaders.ToString(),
                modules,
                descriptorLayoutBindings,
                pushConstants
            )) {
                FreeShader(&shaderProgram);
                PipelineError("VulkanPipeline::CompileShader() : failed to load Evo Vulkan shader!");
                return SR_ID_INVALID;
            }
        }

        if (createInfo.shaderType == SR_SRSL_NS::ShaderType::Compute) {
            SR_TRACY_ZONE_N("Compile Evo Vulkan compute shader");

            if (!pShaderProgram->CompileCompute()) {
                PipelineError("VulkanPipeline::LinkShader() : failed to compile Evo Vulkan compute shader!");
                FreeShader(&shaderProgram);
                return SR_ID_INVALID;
            }
        }
        else {
            SR_UTILS_NS::Vector<VkVertexInputBindingDescription> vkVertexDescriptions;
            SR_UTILS_NS::Vector<VkVertexInputAttributeDescription> vkVertexAttributes;
            BuildVkVertexInput(createInfo.vertexLayoutDescriptions, vkVertexDescriptions, vkVertexAttributes);

            if (!pShaderProgram->SetVertexDescriptions(vkVertexDescriptions, vkVertexAttributes)) {
                PipelineError("VulkanPipeline::LinkShader() : failed to set vertex descriptions!");
                FreeShader(&shaderProgram);
                return SR_ID_INVALID;
            }

            const CullMode cullMode = createInfo.cullMode;
            const uint8_t sampleCount = GetFrameBufferSampleCount();
            const VkSampleCountFlagBits vkSampleCount = EvoVulkan::Tools::Convert::IntToSampleCount(sampleCount);
            const bool depthEnabled = m_currentVkFrameBuffer ? m_currentVkFrameBuffer->IsDepthEnabled() : true; /// NOLINT

            switch (createInfo.blendMode) {
                case BlendMode::Additive:
                    pShaderProgram->SetBlendFactors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE);
                    break;
                case BlendMode::Premultiplied:
                    pShaderProgram->SetBlendFactors(VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
                    break;
                default:
                    pShaderProgram->SetBlendFactors(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA);
                    break;
            }

            pShaderProgram->SetColorWriteEnabled(createInfo.colorWrite);

            {
                SR_TRACY_ZONE_N("Compile Evo Vulkan shader");

                if (!pShaderProgram->Compile(
                    VulkanTools::AbstractPolygonModeToVk(createInfo.polygonMode),
                    VulkanTools::AbstractCullModeToVk(cullMode),
                    VulkanTools::AbstractDepthOpToVk(ResolveDepthCompare(createInfo.depthCompare)),
                    createInfo.blendEnabled && depthEnabled,
                    createInfo.depthWrite,
                    createInfo.depthTest,
                    createInfo.alphaCoverage,
                    VulkanTools::AbstractPrimitiveTopologyToVk(createInfo.primitiveTopology),
                    vkSampleCount
                )) {
                    PipelineError("VulkanPipeline::LinkShader() : failed to compile Evo Vulkan shader!");
                    FreeShader(&shaderProgram);
                    return SR_ID_INVALID;
                }
            }
        }

        return shaderProgram;
    }

    uint8_t VulkanPipeline::GetFrameBufferSampleCount() const {
        ++m_state.operations;

        if (m_state.pFrameBuffer) {
            return m_state.pFrameBuffer->GetSamplesCount();
        }

        return GetSamplesCount();
    }

    bool VulkanPipeline::SupportsTextureFormat(uint32_t nativeFormat) const {
        if (!m_kernel || !m_kernel->GetDevice() || nativeFormat == 0) {
            return false;
        }
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(static_cast<VkPhysicalDevice>(*m_kernel->GetDevice()),
            static_cast<VkFormat>(nativeFormat), &properties);
        const VkFormatFeatureFlags required = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        return (properties.optimalTilingFeatures & required) == required;
    }

    int32_t VulkanPipeline::AllocateTexture(const SRTextureCreateInfo& createInfo) {
        SR_TRACY_ZONE;

        if (!m_memory) {
            SR_ERROR("VulkanPipeline::AllocateTexture() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        SRAssert(createInfo.compression >= TextureCompression::None && createInfo.compression < TextureCompression::TextureCompressionMAX);

        /// заглушка на время асинхронной загрузки - 2D, а массиву нужен вид 2D_ARRAY
        if (createInfo.async && createInfo.arrayLayers == 0) {
            m_asyncTextureCreateInfos.emplace_back(createInfo);
            SRAssert(m_noneTextureId != SR_ID_INVALID);
            return m_memory->AllocateTextureClone(m_noneTextureId);
        }

        SRTextureCreateInfo textureCreateInfo = createInfo;

        ++m_state.allocations;
        ++m_state.operations;

        auto vkFormat = VulkanTools::AbstractTextureFormatToVkFormat(textureCreateInfo.format);
        if (vkFormat == VK_FORMAT_MAX_ENUM) {
            SRHalt("VulkanPipeline::AllocateTexture() : unsupported format!");
            return SR_ID_INVALID;
        }

        if (textureCreateInfo.preparedMipChain) {
            const uint32_t nativeFormat = TextureContainer::GetNativeFormat(textureCreateInfo.compression, textureCreateInfo.format);
            if (!SupportsTextureFormat(nativeFormat)) {
                SR_ERROR("VulkanPipeline::AllocateTexture() : unsupported prepared format {}", nativeFormat);
                return SR_ID_INVALID;
            }
            vkFormat = static_cast<VkFormat>(nativeFormat);
        }
        else if (textureCreateInfo.compression != TextureCompression::None) {
            vkFormat = VulkanTools::AbstractTextureCompToVkFormat(textureCreateInfo.compression, vkFormat);
            if (vkFormat == VK_FORMAT_MAX_ENUM) {
                SRHalt("VulkanPipeline::AllocateTexture() : unsupported format with compression!");
                return SR_ID_INVALID;
            }
        }

        m_state.allocatedMemory += textureCreateInfo.imageSize;

        const VkSamplerAddressMode addressMode = VulkanTools::AbstractAddressModeToVkAddressMode(textureCreateInfo.addressMode);
        if (addressMode == VK_SAMPLER_ADDRESS_MODE_MAX_ENUM) {
            PipelineError("VulkanPipeline::AllocateTexture() : invalid address mode!");
            return SR_ID_INVALID;
        }

        const EvoVulkan::Tools::ScopedLogLevel logLevelScope(EvoVulkan::Tools::LogLevel::ErrorsOnly);

        auto&& id = m_memory->AllocateTexture(textureCreateInfo, vkFormat, addressMode, VulkanTools::AbstractTextureFilterToVkFilter(textureCreateInfo.filter));

        if (id < 0) {
            PipelineError("VulkanPipeline::AllocateTexture() : failed to allocate texture!");
            return SR_ID_INVALID;
        }

        return id;
    }

    void VulkanPipeline::UnUseShader() {
        Super::UnUseShader();
        m_pCachedHandleShader = nullptr;
        m_currentVkShader = nullptr;
        m_internalData->currentLayout = VK_NULL_HANDLE;
    }

    void VulkanPipeline::UpdateDescriptorSets(uint32_t descriptorSet, const SRDescriptorUpdateInfos& updateInfo) {
        SR_TRACY_ZONE;

        Super::UpdateDescriptorSets(descriptorSet, updateInfo);

        if (!m_isComputeState && !m_isRenderState) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::UpdateDescriptorSets() : render state isn't active or not in first build iteration!");
            SRHaltOnce0();
            return;
        }

        auto&& vkDescriptorSet = m_memory->GetDescriptorSet(descriptorSet).descriptorSet;

        m_internalData->writeDescriptorSets.clear();

        for (auto&& info : updateInfo) {
            switch (info.descriptorType) {
                case DescriptorType::Storage: {
                    auto&& vkStorageBuffer = m_memory->GetSSBO(info.ubo)->GetDescriptorRef();

                    m_internalData->writeDescriptorSets.emplace_back(EvoVulkan::Tools::Initializers::WriteDescriptorSet(
                        vkDescriptorSet,
                        VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                        info.binding,
                        vkStorageBuffer
                    ));

                    break;
                }
                case DescriptorType::Uniform: {
                    auto&& vkUBODescriptor = m_memory->GetUBO(info.ubo)->GetDescriptorRef();

                    m_internalData->writeDescriptorSets.emplace_back(EvoVulkan::Tools::Initializers::WriteDescriptorSet(
                        vkDescriptorSet,
                        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                        info.binding,
                        vkUBODescriptor
                    ));

                    break;
                }
                default:
                    SRHalt("VulkanPipeline::UpdateDescriptorSets() : unknown type!");
                    return;
            }
        }

        if (m_internalData->writeDescriptorSets.empty()) {
            SRHalt("writeDescriptorSets is empty!");
            return;
        }

        vkUpdateDescriptorSets(*m_kernel->GetDevice(), m_internalData->writeDescriptorSets.size(), m_internalData->writeDescriptorSets.data(), 0, nullptr);
    }

    void VulkanPipeline::UpdateUBO(uint32_t UBO, void* pData, uint64_t size, bool sizesMustBeEqual) {
        SR_TRACY_ZONE;
        SRAssert2(UBO != SR_ID_INVALID, "Invalid UBO ID!");
        Super::UpdateUBO(UBO, pData, size, sizesMustBeEqual);
        auto&& pUBO = m_memory->GetUBO(UBO);
        if (sizesMustBeEqual && pUBO->GetSize() != size) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("VulkanPipeline::UpdateUBO() : UBO size mismatch! Expected: {}, provided: {}", pUBO->GetSize(), size);
            return;
        }
        pUBO->CopyToDevice(pData, size, true);
    }

    void VulkanPipeline::UpdateSSBO(uint32_t SSBO, void *pData, uint64_t size) {
        SR_TRACY_ZONE;
        SRAssert2(SSBO != SR_ID_INVALID, "Invalid SSBO ID!");
        Super::UpdateSSBO(SSBO, pData, size);
        m_memory->GetSSBO(SSBO)->CopyToDevice(pData, size, true);
    }

    void VulkanPipeline::ReadSSBO(uint32_t SSBO, void* pData, uint64_t size) {
        SR_TRACY_ZONE;
        SRAssert2(SSBO != SR_ID_INVALID, "Invalid SSBO ID!");
        Super::ReadSSBO(SSBO, pData, size);
        m_memory->GetSSBO(SSBO)->CopyFromDevice(pData, size);
    }

    void VulkanPipeline::FlushSSBO(uint32_t SSBO, uint64_t offset, uint64_t size) {
        SR_TRACY_ZONE;
        SRAssert2(SSBO != SR_ID_INVALID, "Invalid SSBO ID!");
        Super::FlushSSBO(SSBO, offset, size);
        m_memory->GetSSBO(SSBO)->Flush(offset, size);
    }

    uint8_t VulkanPipeline::GetBuildIterationsCount() const noexcept {
        return m_kernel ? m_kernel->GetCountBuildIterations() : 0;
    }

    void VulkanPipeline::SetViewport(int32_t width, int32_t height) {
        Super::SetViewport(width, height);

        if (width > 0 && height > 0) {
            m_internalData->viewport = EvoVulkan::Tools::Initializers::Viewport(
                static_cast<float_t>(width),
                static_cast<float_t>(height),
                0.f, 1.f
            );
        }
        else {
            if (m_state.frameBufferId == 0) {
                m_internalData->viewport = m_kernel->GetViewport();
            }
            else if (m_state.pFrameBuffer && m_currentVkFrameBuffer) {
                m_internalData->viewport = m_currentVkFrameBuffer->GetViewport();
            }
            else {
                SRHalt("Unresolved situation!");
                return;
            }
        }

        vkCmdSetViewport(m_internalData->currentCmd, 0, 1, &m_internalData->viewport);
    }

    void VulkanPipeline::SetScissor(int32_t width, int32_t height) {
        Super::SetScissor(width, height);

        if (width > 0 && height > 0) {
            m_internalData->scissor = EvoVulkan::Tools::Initializers::Rect2D(0, 0, width, height);
        }
        else {
            if (m_state.frameBufferId == 0) {
                m_internalData->scissor = m_kernel->GetScissor();
            }
            else if (m_state.pFrameBuffer && m_currentVkFrameBuffer) {
                m_internalData->scissor = m_currentVkFrameBuffer->GetScissor();
            }
            else {
                SRHalt("Unresolved situation!");
                return;
            }
        }

        vkCmdSetScissor(m_internalData->currentCmd, 0, 1, &m_internalData->scissor);
        m_internalData->activeScissor = m_internalData->scissor;
    }

    void VulkanPipeline::BindFrameBuffer(Pipeline::FramebufferPtr pFBO) {
        Super::BindFrameBuffer(pFBO);

        const auto frameIndex = GetCurrentImageIndex();

        if (!pFBO) {
            if (m_kernel->m_frameBuffers.size() <= frameIndex) {
                SRHalt("VulkanPipeline::BindFrameBuffer() : frame buffer index out of range! Current build iteration: {}", frameIndex);
                return;
            }
            m_internalData->renderPassBI.framebuffer = m_kernel->m_frameBuffers[frameIndex];
            m_internalData->renderPassBI.renderPass  = m_kernel->GetRenderPass();
            m_internalData->renderPassBI.renderArea  = m_kernel->GetRenderArea();

            m_currentVkFrameBuffer = nullptr;
            m_state.frameBufferId = 0;
        }
        else {
            auto&& FBO = pFBO->GetId();
            if (FBO == UINT32_MAX) {
                PipelineError("VulkanPipeline::BindFrameBuffer() : frame buffer index equals UINT32_MAX! Something went wrong...");
                return;
            }

            auto&& pFrameBuffer = m_memory->GetFBO(FBO - 1);
            auto&& layers = pFrameBuffer->GetLayers();

            uint32_t layerIndex = SR_MIN(m_state.frameBufferLayer, layers.size() - 1);

            auto&& vkFrameBuffer = layers.at(layerIndex)->GetFramebuffer();

            m_internalData->renderPassBI.framebuffer = vkFrameBuffer;
            m_internalData->renderPassBI.renderPass  = pFrameBuffer->GetRenderPass();
            m_internalData->renderPassBI.renderArea  = pFrameBuffer->GetRenderPassArea();

            m_currentVkFrameBuffer = pFrameBuffer;
            m_state.frameBufferId = FBO;
        }
    }

    int32_t VulkanPipeline::AllocateFrameBuffer(const SRFrameBufferCreateInfo& createInfo) {
        SR_TRACY_ZONE;

        m_tmpFormatBuffer.clear();
        SR_UTILS_NS::FormatTo(m_tmpFormatBuffer, "{}: {}x{}", createInfo.name, createInfo.size.x, createInfo.size.y);
        SR_TRACY_ZONE_TEXT_VIEW(m_tmpFormatBuffer);

        if (!m_memory) {
            SR_ERROR("VulkanPipeline::AllocateFrameBuffer() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        WaitRenderIdle();

        ++m_state.allocations;
        ++m_state.operations;

        for (auto&& color : (*createInfo.colors)) {
            for (const auto textureId : color.texture) {
                for (auto&& [type, pOverlay] : m_overlays) {
                    SR_TRACY_ZONE_N("OnTextureFreed")
                    pOverlay->OnTextureFreed(textureId);
                }
            }
        }

        SR_UTILS_NS::Vector<VkFormat> formats;
        SR_UTILS_NS::Vector<int32_t> colorBuffers;
        colorBuffers.reserve((*createInfo.colors).size());
        formats.reserve((*createInfo.colors).size());

        const uint8_t maxFrames = createInfo.pFBO->size();
        for (uint8_t frame = 0; frame < maxFrames; ++frame) {
            formats.clear();
            colorBuffers.clear();

            for (auto&& color : (*createInfo.colors)) {
                color.texture.resize(maxFrames, SR_ID_INVALID);
                colorBuffers.emplace_back(color.texture[frame]);
                formats.emplace_back(VulkanTools::AbstractTextureFormatToVkFormat(color.format));
            }

            if (createInfo.size.x == 0 || createInfo.size.y == 0) {
                PipelineError("VulkanPipeline::AllocateFrameBuffer() : width or height equals zero!");
                return false;
            }

            if ((*createInfo.pFBO)[frame] == 0) {
                PipelineError("VulkanPipeline::AllocateFrameBuffer() : zero frame buffer are default frame buffer!");
                return false;
            }

            const EvoVulkan::Tools::ScopedLogLevel logLevelScope(EvoVulkan::Tools::LogLevel::ErrorsOnly);

            VulkanTools::VulkanFrameBufferAllocInfo info = {
                .FBO = ((*createInfo.pFBO)[frame] - 1),
                .frame = frame,
                .maxFrames = maxFrames,
                .width = static_cast<uint32_t>(createInfo.size.x),
                .height = static_cast<uint32_t>(createInfo.size.y),
                .pDepth = createInfo.pDepth,
                .sampleCount = createInfo.sampleCount,
                .layersCount = createInfo.layersCount,
                .arrayLayersCount = createInfo.arrayLayersCount,
                .oldColorAttachments = colorBuffers,
                .inputColorAttachments = std::move(formats),
                .pOutputColorAttachments = &colorBuffers,
            };

            info.features.depthLoad = createInfo.features.depthLoad;
            info.features.colorLoad = createInfo.features.colorLoad;
            info.features.depthTransferSrc = createInfo.features.depthTransferSrc;
            info.features.colorTransferSrc = true;
            info.features.depthTransferDst = createInfo.features.depthTransferDst;
            info.features.colorTransferDst = createInfo.features.colorTransferDst;
            info.features.depthShaderRead = createInfo.features.depthShaderRead;
            info.features.colorShaderRead = createInfo.features.colorShaderRead;
            info.features.colorStorage = createInfo.features.colorStorage;

            if ((*createInfo.pFBO)[frame] > 0) {
                if (!m_memory->ReAllocateFBO(info)) {
                    PipelineError("VulkanPipeline::AllocateFrameBuffer() : failed to re-allocate frame buffer object!");
                }
                goto success;
            }

            (*createInfo.pFBO)[frame] = m_memory->AllocateFBO(info) + 1;
            if ((*createInfo.pFBO)[frame] <= 0) {
                (*createInfo.pFBO)[frame] = SR_ID_INVALID;
                PipelineError("VulkanPipeline::AllocateFrameBuffer() : failed to allocate FBO!");
                return false;
            }

        success:
            for (uint32_t i = 0; i < static_cast<uint32_t>((*createInfo.colors).size()); ++i) {
                (*createInfo.colors)[i].texture[frame] = colorBuffers[i];
            }
        }

        return true;
    }

    SR_MATH_NS::FColor VulkanPipeline::GetPixelColor(uint32_t textureId, uint32_t x, uint32_t y) {
        SR_TRACY_ZONE;

        ++m_state.operations;

        auto&& pTexture = m_memory->GetTexture(textureId);
        auto&& pixel = pTexture->GetPixel(x, y, 0);
        return SR_MATH_NS::FColor(
            static_cast<SR_MATH_NS::Unit>(pixel.r),
            static_cast<SR_MATH_NS::Unit>(pixel.g),
            static_cast<SR_MATH_NS::Unit>(pixel.b),
            static_cast<SR_MATH_NS::Unit>(pixel.a)
        );
    }

    uint64_t VulkanPipeline::RequestPixelRange(uint64_t workId, uint32_t textureId, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
        SR_TRACY_ZONE;

        ++m_state.operations;

        const bool surface = textureId == uint32_t(SR_ID_INVALID);
        auto pTexture = surface ? nullptr : m_memory->GetTexture(textureId);
        if (!surface && !pTexture) {
            PipelineError("VulkanPipeline::RequestPixelRange() : invalid texture id!");
            return SR_ID_INVALID;
        }

        auto pSwapchain = m_kernel->GetSwapchain();
        if (surface && (!static_cast<VulkanKernel*>(m_kernel)->HasAcquiredImage() ||
            x + width > pSwapchain->GetSurfaceWidth() || y + height > pSwapchain->GetSurfaceHeight())) {
            return SR_ID_INVALID;
        }
        const VkImageLayout originalLayout = surface ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : pTexture->GetImage().GetLayout();
        const VkFormat format = surface ? pSwapchain->GetColorFormat() : pTexture->GetImage().GetFormat();
        const VkImage image = surface ? pSwapchain->GetBuffers()[GetCurrentImageIndex()].m_image : static_cast<VkImage>(pTexture->GetImage());
        const bool packedUnorm = format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || format == VK_FORMAT_A2R10G10B10_UNORM_PACK32;
        const uint8_t channels = packedUnorm ? 4 : EvoVulkan::Tools::GetPixelChannelsCount(format);
        const uint8_t pixelTypeSize = packedUnorm ? sizeof(uint32_t) : EvoVulkan::Tools::GetPixelTypeSize(format);

        if (!channels || !pixelTypeSize) {
            PipelineError(SR_FORMAT("VulkanPipeline::RequestPixelRange() : unsupported format {}!", static_cast<int32_t>(format)));
            return SR_ID_INVALID;
        }

        if (surface) {
            VkSurfaceCapabilitiesKHR capabilities{};
            if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(*m_kernel->GetDevice(), *m_kernel->GetSurface(), &capabilities) != VK_SUCCESS ||
                !(capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
                return SR_ID_INVALID;
            }
        }

        if (!surface && !(pTexture->GetImage().GetInfo().usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
            PipelineError("VulkanPipeline::RequestPixelRange() : image does not support VK_IMAGE_USAGE_TRANSFER_SRC_BIT!");
            return SR_ID_INVALID;
        }

        if (!surface && (x + width > pTexture->GetImage().GetInfo().width || y + height > pTexture->GetImage().GetInfo().height)) {
            PipelineError("VulkanPipeline::RequestPixelRange() : incorrect pixel range!");
            return SR_ID_INVALID;
        }

        if (workId == SR_ID_INVALID) {
            workId = m_nextWorkId.fetch_add(1);
        }

        const uint32_t pixelStride = packedUnorm || format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 ? sizeof(uint32_t) : channels * pixelTypeSize;
        const uint64_t bufferSize = uint64_t(width) * height * pixelStride;

        PixelRangeRequest* pRequest = nullptr;

        auto it = m_internalData->pixelRequests.find(workId);
        if (it == m_internalData->pixelRequests.end()) {
            auto [iter, _] = m_internalData->pixelRequests.emplace(workId, PixelRangeRequest{});
            pRequest = &iter->second;
        }
        else {
            pRequest = &it->second;
            if (!pRequest->isReady) {
                PipelineError("VulkanPipeline::RequestPixelRange() : previous request is not ready yet!");
                return SR_ID_INVALID;
            }
        }

        /* ---------- buffer ---------- */

        pRequest->submitted = false;

        if (!pRequest->pBuffer || pRequest->pBuffer->GetSize() < bufferSize) {
            delete pRequest->pBuffer;

            pRequest->pBuffer = EvoVulkan::Types::VmaBuffer::Create(
                m_kernel->GetAllocator(),
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VMA_MEMORY_USAGE_CPU_ONLY,
                bufferSize
            );

            if (!pRequest->pBuffer) {
                PipelineError("VulkanPipeline::RequestPixelRange() : buffer alloc failed!");
                ReleasePixelRangeRequest(workId);
                return SR_ID_INVALID;
            }
        }

        /* ---------- fence ---------- */

        if (!pRequest->fence) {
            pRequest->fence = EvoVulkan::Tools::CreateVulkanFence(*m_kernel->GetDevice(), 0);
            if (!pRequest->fence) {
                PipelineError("VulkanPipeline::RequestPixelRange() : fence create failed!");
                ReleasePixelRangeRequest(workId);
                return SR_ID_INVALID;
            }
        }
        else {
            vkResetFences(*m_kernel->GetDevice(), 1, &pRequest->fence);
        }

        /* ---------- command buffer ---------- */

        if (!pRequest->pCmdBuffer) {
            pRequest->pCmdBuffer = EvoVulkan::Types::CmdBuffer::Create(
                m_kernel->GetDevice(),
                m_kernel->GetResettableCmdPool(),
                VK_COMMAND_BUFFER_LEVEL_PRIMARY
            );

            if (!pRequest->pCmdBuffer) {
                PipelineError("VulkanPipeline::RequestPixelRange() : cmd buffer create failed!");
                ReleasePixelRangeRequest(workId);
                return SR_ID_INVALID;
            }
        }
        else {
            vkResetCommandBuffer(*pRequest->pCmdBuffer, 0);
        }

        auto&& cmd = pRequest->pCmdBuffer;

        if (!cmd->Begin(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT)) {
            PipelineError("VulkanPipeline::RequestPixelRange() : begin failed!");
            ReleasePixelRangeRequest(workId);
            return SR_ID_INVALID;
        }

        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout = originalLayout;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(*cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkBufferImageCopy region = {};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = { int32_t(x), int32_t(y), 0 };
        region.imageExtent = { width, height, 1 };

        vkCmdCopyImageToBuffer(
            *cmd,
            image,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            *pRequest->pBuffer,
            1,
            &region
        );

        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = originalLayout;
        vkCmdPipelineBarrier(*cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkMemoryBarrier hostBarrier{};
        hostBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        hostBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        hostBarrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(*cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hostBarrier, 0, nullptr, 0, nullptr);
        cmd->End();

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = cmd->GetCmdRef();

        if (vkQueueSubmit(
            m_kernel->GetDevice()->GetQueues()->GetGraphicsQueue(),
            1,
            &submitInfo,
            pRequest->fence
        ) != VK_SUCCESS) {
            PipelineError("VulkanPipeline::RequestPixelRange() : submit failed!");
            ReleasePixelRangeRequest(workId);
            return SR_ID_INVALID;
        }

        pRequest->textureId = textureId;
        pRequest->x = x;
        pRequest->y = y;
        pRequest->width = width;
        pRequest->height = height;
        pRequest->originalLayout = originalLayout;
        pRequest->format = format;
        pRequest->isReady = false;
        pRequest->submitted = true;

        // The presentation semaphore belongs to the draw submission. Finish the
        // surface copy before QueuePresent can hand this acquired image back.
        if (surface) {
            pRequest->isReady = vkWaitForFences(*m_kernel->GetDevice(), 1, &pRequest->fence, VK_TRUE, UINT64_MAX) == VK_SUCCESS;
        }

        return workId;
    }

    bool VulkanPipeline::IsPixelRangeReady(uint64_t workId) const {
        SR_TRACY_ZONE;

        auto it = m_internalData->pixelRequests.find(workId);
        if (it == m_internalData->pixelRequests.end()) {
            return false;
        }

        auto&& request = it->second;
        
        // Если уже помечен как готовый, возвращаем true
        if (request.isReady) {
            return true;
        }

        // Проверяем статус fence
        VkResult result = vkGetFenceStatus(*m_kernel->GetDevice(), request.fence);
        
        if (result == VK_SUCCESS) {
            // Fence сигнализирован - операция завершена
            request.isReady = true;
            return true;
        }
        else if (result == VK_NOT_READY) {
            // Fence еще не сигнализирован
            return false;
        }
        else {
            // Ошибка
            PipelineError("VulkanPipeline::IsPixelRangeReady() : failed to get fence status!");
            return false;
        }
    }

    bool VulkanPipeline::GetPixelRangeResult(uint64_t workId, SR_MATH_NS::FColor* pixels, uint32_t width, uint32_t height, bool normalized) {
        SR_TRACY_ZONE;

        if (!pixels) {
            PipelineError("VulkanPipeline::GetPixelRangeResult() : pixels is nullptr!");
            return false;
        }

        auto it = m_internalData->pixelRequests.find(workId);
        if (it == m_internalData->pixelRequests.end()) {
            PipelineError("VulkanPipeline::GetPixelRangeResult() : invalid workId!");
            return false;
        }

        auto&& request = it->second;

        // Проверяем размеры
        if (request.width != width || request.height != height) {
            PipelineError("VulkanPipeline::GetPixelRangeResult() : size mismatch!");
            return false;
        }

        // Если еще не готов, проверяем еще раз
        if (!request.isReady) {
            VkResult result = vkGetFenceStatus(*m_kernel->GetDevice(), request.fence);
            if (result == VK_SUCCESS) {
                request.isReady = true;
            }
            else if (result == VK_NOT_READY) {
                return false;  // Еще не готов
            }
            else {
                PipelineError("VulkanPipeline::GetPixelRangeResult() : failed to get fence status!");
                return false;
            }
        }

        // Получаем информацию о формате текстуры
        const VkFormat format = request.format;
        const bool packedUnorm = format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || format == VK_FORMAT_A2R10G10B10_UNORM_PACK32;
        const uint8_t channels = packedUnorm ? 4 : EvoVulkan::Tools::GetPixelChannelsCount(format);
        const uint8_t pixelTypeSize = packedUnorm ? sizeof(uint32_t) : EvoVulkan::Tools::GetPixelTypeSize(format);

        // Маппим буфер и копируем данные
        if (auto&& pData = request.pBuffer->MapData()) {
            const auto&& GetPixelValue = [pixelTypeSize](void* pData, uint8_t offset) -> int64_t {
                switch (pixelTypeSize) {
                    case 1: return ((uint8_t*)pData)[offset];
                    case 2: return ((uint16_t*)pData)[offset];
                    case 4: return ((uint32_t*)pData)[offset];
                    case 8: return ((uint64_t*)pData)[offset];
                    default: return 0;
                }
            };

            const bool packedFloat = format == VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            const uint32_t pixelStride = packedFloat || packedUnorm ? sizeof(uint32_t) : channels * pixelTypeSize;
            const uint32_t rowStride = width * pixelStride;
            const bool halfFloat = format == VK_FORMAT_R16_SFLOAT || format == VK_FORMAT_R16G16_SFLOAT ||
                format == VK_FORMAT_R16G16B16_SFLOAT || format == VK_FORMAT_R16G16B16A16_SFLOAT;
            const bool fullFloat = format == VK_FORMAT_R32_SFLOAT || format == VK_FORMAT_R32G32_SFLOAT ||
                format == VK_FORMAT_R32G32B32_SFLOAT || format == VK_FORMAT_R32G32B32A32_SFLOAT;
            const double_t maximum = std::ldexp(1.0, pixelTypeSize * 8) - 1.0;

            for (uint32_t py = 0; py < height; ++py) {
                for (uint32_t px = 0; px < width; ++px) {
                    const uint32_t bufferOffset = py * rowStride + px * pixelStride;
                    uint8_t* pPixelData = static_cast<uint8_t*>(pData) + bufferOffset;

                    if (packedUnorm) {
                        uint32_t packedValue = 0;
                        std::memcpy(&packedValue, pPixelData, sizeof(packedValue));
                        const bool redFirst = format == VK_FORMAT_A2B10G10R10_UNORM_PACK32;
                        const uint32_t red = (packedValue >> (redFirst ? 0 : 20)) & 1023u;
                        const uint32_t green = (packedValue >> 10) & 1023u;
                        const uint32_t blue = (packedValue >> (redFirst ? 20 : 0)) & 1023u;
                        const uint32_t alpha = (packedValue >> 30) & 3u;
                        pixels[py * width + px] = SR_MATH_NS::FColor(
                            normalized ? static_cast<float_t>(red) / 1023.f : static_cast<float_t>(red),
                            normalized ? static_cast<float_t>(green) / 1023.f : static_cast<float_t>(green),
                            normalized ? static_cast<float_t>(blue) / 1023.f : static_cast<float_t>(blue),
                            normalized ? static_cast<float_t>(alpha) / 3.f : static_cast<float_t>(alpha)
                        );
                        continue;
                    }

                    if (normalized || packedFloat) {
                        float_t values[4] = { 0.f, 0.f, 0.f, 1.f };
                        uint32_t packedValue = 0;
                        if (packedFloat) {
                            std::memcpy(&packedValue, pPixelData, sizeof(packedValue));
                        }
                        for (uint8_t channel = 0; channel < channels; ++channel) {
                            if (packedFloat) {
                                const uint32_t mantissaBits = channel == 2 ? 5 : 6;
                                const uint32_t shift = channel == 0 ? 0 : channel == 1 ? 11 : 22;
                                const uint32_t component = (packedValue >> shift) & ((1u << (mantissaBits + 5)) - 1);
                                const uint32_t exponent = component >> mantissaBits;
                                const uint32_t mantissa = component & ((1u << mantissaBits) - 1);
                                if (exponent == 0) {
                                    values[channel] = std::ldexp(static_cast<float_t>(mantissa), -14 - static_cast<int32_t>(mantissaBits));
                                }
                                else if (exponent == 31) {
                                    values[channel] = mantissa ? std::numeric_limits<float_t>::quiet_NaN() : std::numeric_limits<float_t>::infinity();
                                }
                                else {
                                    values[channel] = std::ldexp(1.f + static_cast<float_t>(mantissa) / (1u << mantissaBits), static_cast<int32_t>(exponent) - 15);
                                }
                            }
                            else if (halfFloat) {
                                uint16_t half;
                                std::memcpy(&half, pPixelData + channel * 2, 2);
                                const uint32_t exponent = (half >> 10) & 31;
                                const uint32_t mantissa = half & 1023;
                                const float_t value = exponent == 0 ? std::ldexp(static_cast<float_t>(mantissa), -24)
                                    : exponent == 31 ? 1.f
                                    : std::ldexp(1.f + static_cast<float_t>(mantissa) / 1024.f, static_cast<int32_t>(exponent) - 15);
                                values[channel] = half & 0x8000 ? -value : value;
                            }
                            else if (fullFloat) {
                                std::memcpy(&values[channel], pPixelData + channel * 4, 4);
                            }
                            else {
                                values[channel] = static_cast<float_t>(static_cast<double_t>(GetPixelValue(pPixelData, channel)) / maximum);
                            }
                        }
                        if (format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB ||
                            format == VK_FORMAT_B8G8R8_UNORM || format == VK_FORMAT_B8G8R8_SRGB) {
                            std::swap(values[0], values[2]);
                        }
                        pixels[py * width + px] = SR_MATH_NS::FColor(values[0], values[1], values[2], values[3]);
                        continue;
                    }

                    uint64_t r = 0, g = 0, b = 0, a = 255;
                    if (channels >= 1) { r = GetPixelValue(pPixelData, 0); }
                    if (channels >= 2) { g = GetPixelValue(pPixelData, 1); }
                    if (channels >= 3) { b = GetPixelValue(pPixelData, 2); }
                    if (channels >= 4) { a = GetPixelValue(pPixelData, 3); }

                    pixels[py * width + px] = SR_MATH_NS::FColor(
                        static_cast<SR_MATH_NS::Unit>(r),
                        static_cast<SR_MATH_NS::Unit>(g),
                        static_cast<SR_MATH_NS::Unit>(b),
                        static_cast<SR_MATH_NS::Unit>(a)
                    );
                }
            }

            request.pBuffer->Unmap();
        }
        else {
            PipelineError("VulkanPipeline::GetPixelRangeResult() : failed to map buffer!");
            return false;
        }

        return true;
    }

    void VulkanPipeline::ReleasePixelRangeRequest(uint64_t workId) {
        SR_TRACY_ZONE;

        auto it = m_internalData->pixelRequests.find(workId);
        if (it == m_internalData->pixelRequests.end()) {
            return;  // Уже удален или не существует
        }

        auto&& request = it->second;

        // Ждем завершения операции перед освобождением ресурсов
        if (request.submitted && !request.isReady) {
            vkWaitForFences(*m_kernel->GetDevice(), 1, &request.fence, VK_TRUE, UINT64_MAX);
        }

        // Освобождаем ресурсы
        if (request.pBuffer) {
            delete request.pBuffer;
        }
        if (request.pCmdBuffer) {
            delete request.pCmdBuffer;
        }
        if (request.fence != VK_NULL_HANDLE) {
            EvoVulkan::Tools::DestroyVulkanFence(*m_kernel->GetDevice(), &request.fence);
        }

        m_internalData->pixelRequests.erase(it);
    }

    void VulkanPipeline::CleanupCompletedRequests() {
        SR_TRACY_ZONE;

        auto it = m_internalData->pixelRequests.begin();
        while (it != m_internalData->pixelRequests.end()) {
            auto&& request = it->second;

            // Проверяем статус fence
            VkResult result = vkGetFenceStatus(*m_kernel->GetDevice(), request.fence);
            
            if (result == VK_SUCCESS && request.isReady) {
                // Операция завершена и данные уже получены - можно удалить
                if (request.pBuffer) {
                    delete request.pBuffer;
                }
                if (request.pCmdBuffer) {
                    delete request.pCmdBuffer;
                }
                if (request.fence != VK_NULL_HANDLE) {
                    EvoVulkan::Tools::DestroyVulkanFence(*m_kernel->GetDevice(), &request.fence);
                }
                it = m_internalData->pixelRequests.erase(it);
            }
            else {
                ++it;
            }
        }
    }

#ifdef SR_RENDER_USE_GLSL_LANG_LIB
    static EShLanguage GetShaderStageFromFileExtension(const SR_UTILS_NS::String& filename) {
        if (filename.ends_with(".vert")) return EShLangVertex;
        if (filename.ends_with(".frag")) return EShLangFragment;
        if (filename.ends_with(".comp")) return EShLangCompute;
        if (filename.ends_with(".geom")) return EShLangGeometry;
        if (filename.ends_with(".tesc")) return EShLangTessControl;
        if (filename.ends_with(".tese")) return EShLangTessEvaluation;
        if (filename.ends_with(".mesh")) return EShLangMesh;
        if (filename.ends_with(".task")) return EShLangTask;
        if (filename.ends_with(".rgen")) return EShLangRayGen;
        if (filename.ends_with(".rint")) return EShLangIntersect;
        if (filename.ends_with(".rahit")) return EShLangAnyHit;
        if (filename.ends_with(".rchit")) return EShLangClosestHit;
        if (filename.ends_with(".rmiss")) return EShLangMiss;
        if (filename.ends_with(".rcall")) return EShLangCallable;
        SRHalt("Unknown shader file extension: " + filename);
        return EShLangCount;
    }

    SR_UTILS_NS::Vector<uint32_t> VulkanPipeline::CompileSpirV(const SR_UTILS_NS::String& path, uint32_t threadIndex) {
        SR_TRACY_ZONE;
        SR_TRACY_ZONE_TEXT(path);

        InitGLSLCompiler();

        SR_UTILS_NS::String source;
        if (!SR_UTILS_NS::FileSystem::ReadFile(path, source)) {
            SR_ERROR("VulkanPipeline::CompileSpirV() : failed to read shader file: {}", path);
            return { };
        }

        const EShLanguage stage = GetShaderStageFromFileExtension(path);
        if (stage == EShLangCount) {
            return { };
        }

        auto&& pAllocator = m_glslLangAllocators[threadIndex];
        if (!pAllocator) {
            pAllocator = new SR_UTILS_NS::MonotonicAllocator(32_MB);
        }

        SR_UTILS_NS::Vector<uint32_t> spirV;
        SR_UTILS_NS::String error;

        /// Memory that outlives the compilation must not be taken from its allocator
        auto&& setError = [&](const char* pReason, const char* pInfoLog, const char* pDebugLog) {
            SR_UTILS_NS::SetThreadLocalAllocator(nullptr);
            error = SR_FORMAT("{}: {}\n{}\n{}", pReason, path, pInfoLog, pDebugLog);
            SR_UTILS_NS::SetThreadLocalAllocator(pAllocator.Get());
        };

        SR_UTILS_NS::SetThreadLocalAllocator(pAllocator.Get());
        {
            const char* strings[] = { source.c_str() };
            const char* names[] = { path.c_str() };

            glslang::TShader shader(stage);
            shader.setStringsWithLengthsAndNames(strings, nullptr, names, 1);
            shader.setPreamble("#line 1\n");
            shader.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 450);
            shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_2);
            shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_5);

            const bool isDebugInfoEnabled = m_kernel->IsValidationLayersEnabled();

            glslang::SpvOptions spvOptions{};
            spvOptions.generateDebugInfo = isDebugInfoEnabled;
            spvOptions.stripDebugInfo = !isDebugInfoEnabled;
            spvOptions.disableOptimizer = isDebugInfoEnabled;

            const auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules | (isDebugInfoEnabled ? EShMsgDebugInfo : 0));

            bool isParsed = false;
            {
                SR_TRACY_ZONE_N("Parse shader");
                isParsed = shader.parse(&DefaultTBuiltInResource, 450, false, messages);
            }

            if (!isParsed) {
                setError("failed to parse shader", shader.getInfoLog(), shader.getInfoDebugLog());
            }

            /// must be destroyed before the shader
            glslang::TProgram program;

            if (isParsed) {
                SR_TRACY_ZONE_N("Link shader program");
                program.addShader(&shader);
                if (!program.link(messages)) {
                    setError("failed to link shader program", program.getInfoLog(), program.getInfoDebugLog());
                }
                else if (auto&& pIntermediate = program.getIntermediate(stage)) {
                    SR_TRACY_ZONE_N("GlslangToSpv");
                    /// glslang accepts only this type
                    std::vector<uint32_t> output;
                    glslang::GlslangToSpv(*pIntermediate, output, &spvOptions);

                    SR_UTILS_NS::SetThreadLocalAllocator(nullptr);
                    spirV.resize(output.size());
                    memcpy(spirV.data(), output.data(), output.size() * sizeof(uint32_t));
                    SR_UTILS_NS::SetThreadLocalAllocator(pAllocator.Get());
                }
                else {
                    setError("failed to get intermediate representation", "", "");
                }
            }
        }
        SR_UTILS_NS::SetThreadLocalAllocator(nullptr);
        pAllocator->ResetMemory();

        if (!error.empty()) {
            SR_ERROR("VulkanPipeline::CompileSpirV() : {}", error);
        }

        return spirV;
    }
#endif

    void VulkanPipeline::InitEvoVulkanHooks() {
        SR_TRACY_ZONE;
        SR_GRAPH("VulkanPipeline::InitEvoVulkanHooks() : initializing evo vulkan hooks...");

        auto&& validationSettings = EvoVulkan::Tools::GetValidationSettings();
        validationSettings.errorAsAssert = SR_UTILS_NS::Features::Instance().Enabled("VulkanValidationErrorAsAssert", false) &&
            SR_PLATFORM_NS::IsRunningUnderDebugger();
        validationSettings.muteSmallMemoryAllocations = true;

    #ifdef SR_RENDER_USE_GLSL_LANG_LIB
        if (SR_UTILS_NS::Features::Instance().Enabled("UseGLSLangCompiler", true)) {
            m_glslLangAllocators.resize(8);
            EvoVulkan::Complexes::GLSLCompiler::Instance().compileFunction = [this](const SR_UTILS_NS::String& path, uint32_t threadIndex) {
                return CompileSpirV(path, threadIndex);
            };
        }
    #endif
    }

    bool VulkanPipeline::PostInit() {
        SR_TRACY_ZONE;

        SR_GRAPH_LOG("VulkanPipeline::PostInit() : post-initializing vulkan...");

        if (!m_kernel || !m_kernel->PostInit()) {
            SR_ERROR("VulkanPipeline::PostInit() : failed to post-initialize Evo Vulkan kernel!");
            return false;
        }

    #if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (SR_UTILS_NS::Features::Instance().Enabled("VulkanTracy", false)) {
            uint32_t queueFamilyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(*m_kernel->GetDevice(), &queueFamilyCount, nullptr);
            SR_UTILS_NS::Vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(*m_kernel->GetDevice(), &queueFamilyCount, queueFamilies.data());
            const uint32_t graphicsFamily = static_cast<uint32_t>(m_kernel->GetDevice()->GetQueues()->GetGraphicsIndex());
            if (graphicsFamily >= queueFamilyCount || queueFamilies[graphicsFamily].timestampValidBits == 0) {
                SR_WARN("VulkanPipeline::PostInit() : graphics queue does not support timestamps; Tracy GPU profiling disabled.");
                return Super::PostInit();
            }
            SR_GRAPH_LOG("VulkanPipeline::PostInit() : initializing Tracy Vulkan GPU profiling...");
            SR_TRACY_VK_CREATE(m_kernel, "EvoVulkan");
            m_internalData->pTracyContext = (tracy::VkCtx*)pTracyVkCreateContext;
        }
    #endif

        return Super::PostInit();
    }

    void VulkanPipeline::WaitComputeIdle() {
        SR_TRACY_ZONE;
        if (m_kernel) {
            m_kernel->WaitComputeIdle();
        }
    }

    void VulkanPipeline::WaitDeviceIdle() {
        SR_TRACY_ZONE;
        if (m_kernel) {
            m_kernel->WaitDeviceIdle();
        }
    }

    void VulkanPipeline::OnFrameBuildBegin() {
        SR_TRACY_ZONE;

        Super::OnFrameBuildBegin();

        auto&& pFrameCmdPool = m_kernel->GetCurrentFrameCmdPool();
        vkResetCommandPool(*m_kernel->GetDevice(), *pFrameCmdPool, 0);
    }

    void VulkanPipeline::WaitRenderIdle() {
        SR_TRACY_ZONE;
        if (m_kernel) {
            m_kernel->WaitAllFences();
        }
    }

    bool VulkanPipeline::BeginCmdBuffer() {
        SR_TRACY_ZONE;

        const auto frameIndex = GetCurrentImageIndex();

        m_internalData->isVBOsDirty = true;
        m_internalData->boundGraphicsDescriptorSet = VK_NULL_HANDLE;

        if (!m_isComputeState) {
            if (m_state.cmdBufferId == SR_ID_INVALID) {
                m_internalData->currentCmd = m_kernel->m_drawCmdBuffs[frameIndex];
			#ifdef SR_RENDER_USE_FIDELITYFX
                if (frameIndex >= m_internalData->frameCommands.size()) {
                    m_internalData->frameCommands.resize(frameIndex + 1);
                }
                m_internalData->frameCommands[frameIndex].upscalerPoints.clear();
			#endif
            }
            else {
                SRHalt("VulkanPipeline::BeginCmdBuffer() : TODO! Support custom command buffers for graphics pipeline!");
            }

            //if (m_currentVkFrameBuffer) {
            //    m_internalData->currentCmd = m_currentVkFrameBuffer->GetCommandBuffer(frameIndex);
            //}
            //else {
            //    m_internalData->currentCmd = m_kernel->m_drawCmdBuffs[frameIndex];
            //}
        }

        if (!m_internalData->currentCmd) {
            PipelineError("VulkanPipeline::BeginCmdBuffer() : cmd buffer is nullptr!");
            return false;
        }

        m_lastVkShader = nullptr;
        m_isShaderChanged = true;

        if (!m_isComputeState && !m_state.hasRenderData) {
            for (uint32_t i = 0; i < m_kernel->GetCountBuildIterations(); ++i) {
                if (m_kernel->m_drawCmdBuffs[i] == m_internalData->currentCmd) {
                    m_state.hasRenderData = true;
                    break;
                }
            }
        }

        if (vkBeginCommandBuffer(m_internalData->currentCmd, &m_internalData->cmdBufInfo) != VK_SUCCESS) {
            PipelineError("VulkanPipeline::BeginCmdBuffer() : failed to begin command buffer!");
            return false;
        }

        if (!m_isComputeState) {
            BeginTracyFrameZone();
        }

        if (!m_isComputeState && m_kernel->GetSwapchain() && frameIndex < m_kernel->GetSwapchain()->GetCountImages()) {
            VkImageMemoryBarrier presentBarrier{};
            presentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            presentBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            presentBarrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            presentBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            presentBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            presentBarrier.image = m_kernel->GetSwapchain()->GetBuffers()[frameIndex].m_image;
            presentBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            presentBarrier.subresourceRange.baseMipLevel = 0;
            presentBarrier.subresourceRange.levelCount = 1;
            presentBarrier.subresourceRange.baseArrayLayer = 0;
            presentBarrier.subresourceRange.layerCount = 1;

            vkCmdPipelineBarrier(
                m_internalData->currentCmd,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                0,
                0, nullptr,
                0, nullptr,
                1, &presentBarrier
            );
        }
        return Super::BeginCmdBuffer();
    }

    void VulkanPipeline::EndCmdBuffer() {
        SR_TRACY_ZONE;

        if (!m_internalData->currentCmd) {
            PipelineError("VulkanPipeline::EndCmdBuffer() : cmd buffer is nullptr!");
            return;
        }

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->pTracyFrameZone) {
            EndTracyFrameZone();
            m_internalData->pTracyContext->Collect(m_internalData->currentCmd);
        }
	#endif

        vkEndCommandBuffer(m_internalData->currentCmd);
        Super::EndCmdBuffer();
    }

    void VulkanPipeline::BeginTracyFrameZone() {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->pTracyContext) {
            static constexpr tracy::SourceLocationData source = {
                "Scene GPU", TracyFunction, TracyFile, (uint32_t)TracyLine, 0x4080c0
            };
            m_internalData->pTracyFrameZone = new (m_internalData->tracyFrameStorage) tracy::VkCtxScope(
                m_internalData->pTracyContext, &source, m_internalData->currentCmd, true);
        }
	#endif
    }

    void VulkanPipeline::EndTracyFrameZone() {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->pTracyFrameZone) {
            SRAssert(m_internalData->tracyPassDepth == 0 && !m_internalData->pTracyRenderZone);
            m_internalData->pTracyFrameZone->~VkCtxScope();
            m_internalData->pTracyFrameZone = nullptr;
        }
	#endif
    }

    bool VulkanPipeline::SplitFrameCmdBuffer() {
	#ifdef SR_RENDER_USE_FIDELITYFX
        const uint8_t imageIndex = GetCurrentImageIndex();
        if (imageIndex >= m_internalData->frameCommands.size()) {
            return false;
        }

        auto&& frameCommands = m_internalData->frameCommands[imageIndex];
        const uint32_t segmentIndex = static_cast<uint32_t>(frameCommands.upscalerPoints.size());

        if (!m_internalData->pSegmentsPool) {
            auto&& pDevice = m_kernel->GetDevice();
            m_internalData->pSegmentsPool = EvoVulkan::Types::CmdPool::Create(pDevice, static_cast<uint32_t>(pDevice->GetQueues()->GetGraphicsIndex()), true);
            if (!m_internalData->pSegmentsPool) {
                PipelineError("VulkanPipeline::SplitFrameCmdBuffer() : failed to create command pool!");
                return false;
            }
        }

        auto&& allocate = [this](SR_UTILS_NS::Vector<VkCommandBuffer>& commandBuffers, uint32_t count) -> bool {
            while (commandBuffers.size() < count) {
                VkCommandBufferAllocateInfo allocateInfo = EvoVulkan::Tools::Initializers::CommandBufferAllocateInfo(
                    *m_internalData->pSegmentsPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1);
                VkCommandBuffer cmd = VK_NULL_HANDLE;
                if (vkAllocateCommandBuffers(*m_kernel->GetDevice(), &allocateInfo, &cmd) != VK_SUCCESS) {
                    PipelineError("VulkanPipeline::SplitFrameCmdBuffer() : failed to allocate command buffer!");
                    return false;
                }
                commandBuffers.emplace_back(cmd);
            }
            return true;
        };

        if (!allocate(frameCommands.segments, segmentIndex + 1) || !allocate(frameCommands.upscalerCommands, segmentIndex + 1)) {
            return false;
        }

        EndTracyFrameZone();
        vkEndCommandBuffer(m_internalData->currentCmd);

        m_internalData->currentCmd = frameCommands.segments[segmentIndex];
        m_internalData->isVBOsDirty = true;
        m_internalData->boundGraphicsDescriptorSet = VK_NULL_HANDLE;
        m_lastVkShader = nullptr;
        m_isShaderChanged = true;

        if (vkBeginCommandBuffer(m_internalData->currentCmd, &m_internalData->cmdBufInfo) != VK_SUCCESS) {
            PipelineError("VulkanPipeline::SplitFrameCmdBuffer() : failed to begin command buffer!");
            return false;
        }

        BeginTracyFrameZone();
        return true;
	#else
        return false;
	#endif
    }

    bool VulkanPipeline::IsUpscalerSupported() const {
	#ifdef SR_RENDER_USE_FIDELITYFX
        return FidelityFXLibrary::Instance().IsReady();
	#else
        return false;
	#endif
    }

    int32_t VulkanPipeline::AllocateUpscaler() {
	#ifdef SR_RENDER_USE_FIDELITYFX
        if (!IsUpscalerSupported()) {
            return SR_ID_INVALID;
        }
        const int32_t id = m_internalData->nextUpscalerId++;
        m_internalData->upscalers[id] = new VulkanFSRUpscaler(m_kernel);
        return id;
	#else
        return SR_ID_INVALID;
	#endif
    }

    bool VulkanPipeline::FreeUpscaler(int32_t* id) {
	#ifdef SR_RENDER_USE_FIDELITYFX
        if (!id || *id == SR_ID_INVALID) {
            return false;
        }
        m_internalData->upscalers.erase(*id);
        *id = SR_ID_INVALID;
        return true;
	#else
        return false;
	#endif
    }

    void VulkanPipeline::SetUpscalerFrameParams(int32_t id, const UpscalerFrameParams& params) {
	#ifdef SR_RENDER_USE_FIDELITYFX
        if (auto&& pIt = m_internalData->upscalers.find(id); pIt != m_internalData->upscalers.end()) {
            pIt->second->SetFrameParams(params);
        }
	#endif
    }

    bool VulkanPipeline::DispatchUpscaler(int32_t id, const UpscalerTargets& targets) {
	#ifdef SR_RENDER_USE_FIDELITYFX
        if (m_isComputeState || !m_internalData->currentCmd || m_internalData->upscalers.count(id) == 0) {
            return false;
        }

        auto&& getImage = [this](int32_t textureId, VulkanUpscalerImage& image) -> bool {
            auto&& pTexture = textureId == SR_ID_INVALID ? nullptr : m_memory->GetTexture(static_cast<uint32_t>(textureId));
            if (!pTexture) {
                return false;
            }
            auto&& vkImage = pTexture->GetImage();
            image.image = vkImage;
            image.format = vkImage.GetFormat();
            image.usage = vkImage.GetInfo().usage;
            image.layout = vkImage.GetLayout();
            image.aspect = vkImage.GetAspect() ? vkImage.GetAspect() : VK_IMAGE_ASPECT_COLOR_BIT;
            image.width = vkImage.GetInfo().width;
            image.height = vkImage.GetInfo().height;
            return image.image != VK_NULL_HANDLE;
        };

        VulkanPipelineInternalData::UpscalerPoint point;
        point.upscalerId = id;

        if (!getImage(targets.colorTexture, point.dispatch.color) ||
            !getImage(targets.depthTexture, point.dispatch.depth) ||
            !getImage(targets.motionVectorsTexture, point.dispatch.motionVectors) ||
            !getImage(targets.outputTexture, point.dispatch.output)
        ) {
            PipelineError("VulkanPipeline::DispatchUpscaler() : invalid targets!");
            return false;
        }

        if ((point.dispatch.output.usage & VK_IMAGE_USAGE_STORAGE_BIT) == 0) {
            PipelineError("VulkanPipeline::DispatchUpscaler() : the output frame buffer has no colorStorage feature!");
            return false;
        }

        if (!SplitFrameCmdBuffer()) {
            return false;
        }

        m_internalData->frameCommands[GetCurrentImageIndex()].upscalerPoints.emplace_back(point);
        return true;
	#else
        return false;
	#endif
    }

    void VulkanPipeline::AppendFrameCommandBuffers(uint32_t imageIndex, EvoVulkan::SubmitInfo& submitInfo) {
	#ifdef SR_RENDER_USE_FIDELITYFX
        if (imageIndex >= m_internalData->frameCommands.size()) {
            return;
        }

        auto&& frameCommands = m_internalData->frameCommands[imageIndex];
        for (uint32_t i = 0; i < static_cast<uint32_t>(frameCommands.upscalerPoints.size()); ++i) {
            auto&& point = frameCommands.upscalerPoints[i];
            VkCommandBuffer cmd = frameCommands.upscalerCommands[i];

            VkCommandBufferBeginInfo beginInfo = EvoVulkan::Tools::Initializers::CommandBufferBeginInfo();
            beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            if (vkBeginCommandBuffer(cmd, &beginInfo) == VK_SUCCESS) {
                if (auto&& pIt = m_internalData->upscalers.find(point.upscalerId); pIt != m_internalData->upscalers.end()) {
				#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
                    if (m_internalData->pTracyContext) {
                        static constexpr tracy::SourceLocationData source = {
                            "Upscaler", TracyFunction, TracyFile, (uint32_t)TracyLine, 0xc04040
                        };
                        tracy::VkCtxScope zone(m_internalData->pTracyContext, &source, cmd, true);
                        pIt->second->Record(cmd, point.dispatch);
                    }
                    else {
                        pIt->second->Record(cmd, point.dispatch);
                    }
				#else
                    pIt->second->Record(cmd, point.dispatch);
				#endif
                }
                vkEndCommandBuffer(cmd);
                submitInfo.commandBuffers.emplace_back(cmd);
            }

            submitInfo.commandBuffers.emplace_back(frameCommands.segments[i]);
        }
	#endif
    }

    void VulkanPipeline::DestroyUpscalers() {
	#ifdef SR_RENDER_USE_FIDELITYFX
        m_internalData->upscalers.clear();
        m_internalData->frameCommands.clear();
        SR_SAFE_DELETE_PTR(m_internalData->pSegmentsPool);
	#endif
    }

    bool VulkanPipeline::BeginGpuZone(SR_UTILS_NS::StringAtom name) {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->pTracyFrameZone) {
            auto&& source = m_internalData->tracyPassSources[name];
            if (!source.name) {
                source = { name.c_str(), TracyFunction, TracyFile, (uint32_t)TracyLine, 0xc09040 };
            }
            auto&& slot = m_internalData->tracyPassSlots[m_internalData->tracyPassDepth++];
            slot.pZone = new (slot.storage) tracy::VkCtxScope(
                m_internalData->pTracyContext, &source, m_internalData->currentCmd, true);
            return true;
        }
	#endif
        return false;
    }

    void VulkanPipeline::EndGpuZone() {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        SRAssert(m_internalData->tracyPassDepth > 0);
        auto&& slot = m_internalData->tracyPassSlots[--m_internalData->tracyPassDepth];
        slot.pZone->~VkCtxScope();
        slot.pZone = nullptr;
	#endif
    }

    bool VulkanPipeline::BeginRender() {
        SR_TRACY_ZONE;

        if (!Super::BeginRender()) {
            return false;
        }

        m_pCachedHandleShader = nullptr;

        if (!m_internalData->renderPassBI.pClearValues) {
            SRHaltOnce("pClearValues is nullptr! Please, call ClearBuffers before BeginRender");
            return false;
        }

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->pTracyFrameZone) {
            const uint64_t key = (uint64_t(uint32_t(m_state.frameBufferId)) << 32) | m_state.frameBufferLayer;
            const SR_UTILS_NS::StringAtom targetName = m_state.pFrameBuffer
                ? m_state.pFrameBuffer->GetName() : SR_UTILS_NS::StringAtom("Swapchain");
            auto&& source = m_internalData->tracyRenderSources[targetName][key];
            if (!source.name) {
                const SR_UTILS_NS::StringAtom name = m_state.pFrameBuffer
                    ? SR_UTILS_NS::StringAtom(SR_FORMAT("{} [FBO {}, layer {}]", targetName, m_state.frameBufferId, m_state.frameBufferLayer))
                    : targetName;
                source = { name.c_str(), TracyFunction, TracyFile, (uint32_t)TracyLine, 0x60b060 };
            }
            m_internalData->pTracyRenderZone = new (m_internalData->tracyRenderStorage) tracy::VkCtxScope(
                m_internalData->pTracyContext, &source, m_internalData->currentCmd, true);
        }
        static const SR_UTILS_NS::StringAtom beginZoneName("Render pass begin (load / clear / dependencies)");
        const bool beginZone = BeginGpuZone(beginZoneName);
	#endif

        vkCmdBeginRenderPass(m_internalData->currentCmd, &m_internalData->renderPassBI, VK_SUBPASS_CONTENTS_INLINE);

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (beginZone) {
            EndGpuZone();
        }
	#endif
        return true;
    }

    void VulkanPipeline::EndRender() {
        SR_TRACY_ZONE;

        Super::EndRender();

        if (!m_internalData->currentCmd) {
            PipelineError("VulkanPipeline::EndRender() : cmd buffer is nullptr!");
            return;
        }

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        static const SR_UTILS_NS::StringAtom endZoneName("Render pass end (store / resolve / dependencies)");
        const bool endZone = BeginGpuZone(endZoneName);
	#endif

        vkCmdEndRenderPass(m_internalData->currentCmd);

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (endZone) {
            EndGpuZone();
        }
        if (m_internalData->pTracyRenderZone) {
            m_internalData->pTracyRenderZone->~VkCtxScope();
            m_internalData->pTracyRenderZone = nullptr;
        }
	#endif
    }

    void VulkanPipeline::DrawFrame() {
        Super::DrawFrame();

        if (m_memory) {
            m_memory->OnFrameEnd();
        }

        const EvoVulkan::Core::RenderResult renderResult = m_kernel->NextFrame();

        /// Пересоздание свопчейна внутри кадра сообщает о потере устройства общей ошибкой Fatal
        static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->TerminateIfDeviceLost();

        switch (renderResult) {
            case EvoVulkan::Core::RenderResult::Fatal:
                PipelineError("VulkanPipeline::DrawFrame() : an fatal error has been occurred!");
                ++m_errorsCount;
                break;
            case EvoVulkan::Core::RenderResult::Error:
                PipelineError("VulkanPipeline::DrawFrame() : an error has been occurred!");
                break;
            case EvoVulkan::Core::RenderResult::DeviceLost:
                PipelineError("VulkanPipeline::DrawFrame() : device lost! Terminate...");
                SR_PLATFORM_NS::Terminate();
                break;
            default:
                break;
        }
    }

    void VulkanPipeline::ClearBuffers() {
        Super::ClearBuffers();

        if (m_state.frameBufferId < 0) {
            PipelineError("VulkanPipeline::ClearBuffers() : frame buffer is not attached!");
            return;
        }
        else if (m_state.frameBufferId > 0) {
            int32_t fbo = m_state.frameBufferId - 1;
            auto&& pFrameBuffer = m_memory->GetFBO(fbo);
            m_internalData->renderPassBI.clearValueCount = pFrameBuffer->GetCountClearValues();
            m_internalData->renderPassBI.pClearValues = pFrameBuffer->GetClearValues();

            /// Значения по умолчанию у кадрового буфера - обычная глубина (1), при reverse-Z дальняя - 0
            if (IsReverseDepth() && pFrameBuffer->IsDepthEnabled() && pFrameBuffer->GetCountClearValues() > 0) {
                const uint32_t count = pFrameBuffer->GetCountClearValues();
                m_internalData->clearValues.resize(count);
                for (uint32_t i = 0; i < count; ++i) {
                    m_internalData->clearValues[i] = pFrameBuffer->GetClearValues()[i];
                }
                m_internalData->clearValues[count - 1].depthStencil.depth = ResolveDepthValue(m_internalData->clearValues[count - 1].depthStencil.depth);
                m_internalData->renderPassBI.pClearValues = m_internalData->clearValues.data();
            }
        }
        else {
            /// в какой ситуации это может случиться?
            SRHalt("VulkanPipeline::ClearBuffers() : TODO!");
        }
    }

    void VulkanPipeline::ClearBuffers(float_t r, float_t g, float_t b, float_t a, float_t depth, uint8_t colorCount) {
        Super::ClearBuffers(r, g, b, a, depth, colorCount);

        const uint8_t sampleCount = GetFrameBufferSampleCount();

        colorCount *= sampleCount > 1 ? 2 : 1;

        m_internalData->clearValues.resize(colorCount + 1);

        for (uint8_t i = 0; i < colorCount; ++i) {
            m_internalData->clearValues[i] = { .color = {{ r, g, b, a }} };
        }

        if (depth < 0.0f || depth > 1.0f) {
            SR_ERROR("VulkanPipeline::ClearBuffers() : depth value must be in range [0.0, 1.0]!");
            depth = std::clamp(depth, 0.0f, 1.0f);
        }

        m_internalData->clearValues[colorCount] = VkClearValue { .depthStencil = { ResolveDepthValue(depth), 0 } };

        m_internalData->renderPassBI.clearValueCount = colorCount + 1;
        m_internalData->renderPassBI.pClearValues    = m_internalData->clearValues.data();
    }

    void VulkanPipeline::ClearBuffers(const ClearColors& clearColors, SR_UTILS_NS::Optional<float_t> depth) {
        Super::ClearBuffers(clearColors, depth);

        const uint8_t sampleCount = GetFrameBufferSampleCount();

        auto colorCount = static_cast<uint8_t>(clearColors.size());
        colorCount *= sampleCount > 1 ? 2 : 1;

        const bool hasDepth = depth.has_value();

        m_internalData->clearValues.resize(colorCount + static_cast<uint8_t>(hasDepth));

        for (uint8_t i = 0; i < colorCount; ++i) {
            auto&& color = clearColors[i / (sampleCount > 1 ? 2 : 1)];

            m_internalData->clearValues[i] = {
                .color = { {
                       static_cast<float_t>(color.r),
                       static_cast<float_t>(color.g),
                       static_cast<float_t>(color.b),
                       static_cast<float_t>(color.a)
                   }
                }
            };
        }

        if (hasDepth) {
            m_internalData->clearValues[colorCount] = VkClearValue { .depthStencil = { ResolveDepthValue(depth.value()), 0 } };
        }

        m_internalData->renderPassBI.clearValueCount = colorCount + static_cast<uint8_t>(hasDepth);
        m_internalData->renderPassBI.pClearValues = m_internalData->clearValues.data();
    }

    void VulkanPipeline::OnResize(const SR_MATH_NS::UVector2& size) {
        if (m_kernel) {
            m_kernel->SetSize(size.x, size.y);
        }
        Super::OnResize(size);
    }

    bool VulkanPipeline::FreeTexture(int32_t *id) {
        ++m_state.operations;
        ++m_state.deletions;

        /// Без ожидания GPU: текстура удаляется отложенно (MemoryManager::OnFrameEnd)

        const uint32_t textureId = static_cast<uint32_t>(*id);
        for (auto&& [type, pOverlay] : m_overlays) {
            pOverlay->OnTextureFreed(textureId);
        }

        if (!m_memory || !m_memory->FreeTexture(static_cast<uint32_t>(*id))) {
            SR_ERROR("VulkanPipeline::FreeTexture() : failed to free texture!");
            return false;
        }

        *id = SR_ID_INVALID;

        return true;
    }

    void VulkanPipeline::SetCurrentFrameBuffer(Pipeline::FramebufferPtr pFrameBuffer) {
        Super::SetCurrentFrameBuffer(pFrameBuffer);

        if (pFrameBuffer && pFrameBuffer->GetId() != SR_ID_INVALID) {
            int32_t id = pFrameBuffer->GetId() - 1;
            m_currentVkFrameBuffer = m_memory->GetFBO(id);
        }
        else {
            m_currentVkFrameBuffer = nullptr;
        }
    }

    bool VulkanPipeline::FreeFBO(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        WaitRenderIdle();

        bool hasErrors = !m_memory->FreeFBO(*id - 1);
        *id = SR_ID_INVALID;
        return !hasErrors;
    }

    bool VulkanPipeline::FreeShader(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        WaitRenderIdle();
        /// Асинхронные вычисления идут в своей очереди и в WaitRenderIdle не входят: программа, уничтоженная
        /// под выполняющейся задачей, портит её результат (перезагрузка шейдеров при смене пресета качества)
        WaitAllAsyncComputes();

        if (!m_memory->FreeShaderProgram(*id)) {
            PipelineError("VulkanPipeline::FreeShader() : failed free shader program!");
            return false;
        }

        *id = SR_ID_INVALID;

        return true;
    }

    int32_t VulkanPipeline::AllocateCubeMap(const SRCubeMapCreateInfo& createInfo) {
        if (!m_memory) {
            SR_ERROR("VulkanPipeline::AllocateCubeMap() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        ++m_state.operations;
        ++m_state.allocations;

        if (auto id = m_memory->AllocateTexture(createInfo.data, createInfo.width, createInfo.height, VK_FORMAT_R8G8B8A8_UNORM, VK_FILTER_LINEAR, 1, createInfo.cpuUsage); id >= 0) {
            return id;
        }

        PipelineError("VulkanPipeline::AllocateCubeMap() : failed to allocate texture!");
        return SR_ID_INVALID;
    }

    bool VulkanPipeline::FreeCubeMap(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        /// Без ожидания GPU: текстура удаляется отложенно (MemoryManager::OnFrameEnd)

        for (auto&& [type, pOverlay] : m_overlays) {
            pOverlay->OnTextureFreed(*id);
        }

        const int32_t textureId = std::exchange(*id, SR_ID_INVALID);

        if (!m_memory->FreeTexture(textureId)) {
            PipelineError(SR_FORMAT("VulkanPipeline::FreeCubeMap() : failed to free texture! ({})", textureId));
            return false;
        }

        return true;
    }

    int32_t VulkanPipeline::AllocateVBO(int32_t VBO, uint64_t size, const void* pData) {
        SR_TRACY_ZONE;

        if (!m_memory) {
            SR_ERROR("VulkanPipeline::AllocateVBO() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        if (size == 0 || !pData) {
            SRHalt("VulkanPipeline::AllocateVBO() : size is zero or pData is nullptr!");
            return SR_ID_INVALID;
        }

        ++m_state.operations;
        ++m_state.allocations;
        m_state.allocatedMemory += size;

        if (auto&& id = m_memory->AllocateVBO(VBO, size, pData); id >= 0) {
            return id;
        }

        return SR_ID_INVALID;
    }

    int32_t VulkanPipeline::AllocateIBO(const void* pIndices, uint32_t indexSize, size_t count, int32_t VBO) {
        SR_TRACY_ZONE;

        if (!m_memory) {
            SR_ERROR("VulkanPipeline::AllocateIBO() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        ++m_state.operations;
        ++m_state.allocations;
        m_state.allocatedMemory += indexSize * count;

        if (auto&& id = m_memory->AllocateIBO(indexSize * count, pIndices); id >= 0) {
            return id;
        }

        return SR_ID_INVALID;
    }

    bool VulkanPipeline::UpdateVBO(int32_t VBO, const void* pData, uint64_t size) {
        SR_TRACY_ZONE;

        if (!m_memory || VBO == SR_ID_INVALID) {
            return false;
        }

        ++m_state.operations;

        return m_memory->UpdateVBO(static_cast<uint32_t>(VBO), pData, size);
    }

    bool VulkanPipeline::WriteVBO(int32_t VBO, const void* pData, uint64_t size, uint64_t offset) {
        SR_TRACY_ZONE;

        if (!m_memory || VBO == SR_ID_INVALID) {
            return false;
        }

        ++m_state.operations;

        return m_memory->WriteVBO(static_cast<uint32_t>(VBO), pData, size, offset);
    }

    bool VulkanPipeline::IsIndirectFirstInstanceSupported() const {
        return m_kernel && m_kernel->GetDevice() && m_kernel->GetDevice()->GetFeatures().drawIndirectFirstInstance;
    }

    bool VulkanPipeline::IsMultiDrawIndirectSupported() const {
        return m_kernel && m_kernel->GetDevice() && m_kernel->GetDevice()->GetFeatures().multiDrawIndirect;
    }

    bool VulkanPipeline::UpdateIBO(int32_t IBO, const void* pData, uint64_t size) {
        SR_TRACY_ZONE;

        if (!m_memory || IBO == SR_ID_INVALID) {
            return false;
        }

        ++m_state.operations;

        return m_memory->UpdateIBO(static_cast<uint32_t>(IBO), pData, size);
    }

    bool VulkanPipeline::FreeDescriptorSet(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        /// Без ожидания GPU: сет освобождается отложенно (MemoryManager::OnFrameEnd)

        const EvoVulkan::Tools::ScopedLogLevel logLevelScope(EvoVulkan::Tools::LogLevel::ErrorsOnly);

        if (!m_memory->FreeDescriptorSet(*id)) {
            SR_ERROR("Vulkan::FreeDescriptorSet() : failed to free descriptor set!");
            *id = SR_ID_INVALID;
            return false;
        }

        *id = SR_ID_INVALID;

        return true;
    }

    bool VulkanPipeline::FreeVBO(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        /// Без ожидания GPU: буфер удаляется отложенно (MemoryManager::OnFrameEnd)

        const int32_t VBO = std::exchange(*id, SR_ID_INVALID);

        if (!m_memory->FreeVBO(VBO)) {
            PipelineError(SR_FORMAT("VulkanPipeline::FreeVBO() : failed to free VBO! ({})", VBO));
            return false;
        }

        return true;
    }

    bool VulkanPipeline::FreeIBO(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        /// Без ожидания GPU: буфер удаляется отложенно (MemoryManager::OnFrameEnd)

        const int32_t IBO = std::exchange(*id, SR_ID_INVALID);

        if (!m_memory->FreeIBO(IBO)) {
            PipelineError(SR_FORMAT("VulkanPipeline::FreeIBO() : failed to free IBO! ({})", IBO));
            return false;
        }

        return true;
    }

    bool VulkanPipeline::FreeUBO(int32_t* id) {
        SR_TRACY_ZONE;

        /// Без ожидания GPU: буфер удаляется отложенно (MemoryManager::OnFrameEnd)

        ++m_state.operations;
        ++m_state.deletions;

        const int32_t UBO = std::exchange(*id, SR_ID_INVALID);

        if (!m_memory->FreeUBO(UBO)) {
            PipelineError(SR_FORMAT("VulkanPipeline::FreeUBO() : failed to free UBO! ({})", UBO));
            return false;
        }

        return true;
    }

    void VulkanPipeline::SetOverlayEnabled(OverlayType overlayType, bool enabled) {
        Super::SetOverlayEnabled(overlayType, enabled);

        bool hasEnabled = false;
        for (auto&& [type, pOverlay] : m_overlays) {
            hasEnabled |= pOverlay->IsEnabled();
        }

        if (m_kernel && m_kernel->IsGUIEnabled() != hasEnabled) {
            m_kernel->SetGUIEnabled(hasEnabled);
        }
    }

    void VulkanPipeline::SetDirty(bool dirty, const char* pCaller) {
        Super::SetDirty(dirty, pCaller);
    }

    void VulkanPipeline::PushConstants(void* pData, uint64_t size) {
        Super::PushConstants(pData, size);

        if (!m_currentVkShader) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("Shader is nullptr!");
            return;
        }

        auto&& pushConstants = m_currentVkShader->GetPushConstants();

        if (pushConstants.size() != 1) SR_UNLIKELY_ATTRIBUTE {
            SRHaltOnce("Unsupported!");
            return;
        }

        if (size > pushConstants.data()->size) SR_UNLIKELY_ATTRIBUTE {
            SRHalt("Push constants size is too big! Expected: {}, got: {}", pushConstants.data()->size, size);
            return;
        }

        vkCmdPushConstants(m_internalData->currentCmd, m_internalData->currentLayout,
            pushConstants.data()->stageFlags,
            0, size, pData
        );
    }

    void VulkanPipeline::CrashDriver() {
        if (m_kernel) {
            m_kernel->GetDevice()->SimulateDeviceLost();
        }
        else {
            SRHalt("VulkanPipeline::CrashDriver() : kernel is nullptr!");
        }
    }

    bool VulkanPipeline::IsFrameReady() const {
        return m_kernel && static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->HasAcquiredImage();
    }

    void VulkanPipeline::PrepareFrame() {
        SR_TRACY_ZONE;

    #ifdef SR_ANDROID
        if (m_window && !m_window->GetBaseWindow()->IsSurfaceAvailable()) {
            return;
        }
    #endif

        Super::PrepareFrame();

    #if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->pTracyContext) {
            /// Tracy query IDs describe one submission; recorded timestamps cannot be replayed.
            SetDirty(true);
        }
    #endif

        if (m_kernel && (m_kernel->IsDirty() || (m_kernel->GetSwapchain() && m_kernel->GetSwapchain()->IsDirty()))) {
            m_kernel->ReCreate(EvoVulkan::Core::FrameResult::Dirty);
            static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->TerminateIfDeviceLost();
        }

        for (auto&& [type, pOverlay] : m_overlays) {
            if (!pOverlay->IsSurfaceDirty()) {
                continue;
            }

            if (!pOverlay->ReCreate()) {
                PipelineError("VulkanPipeline::PrepareFrame() : failed to re-create \"" + pOverlay->GetName() + "\" overlay!");
            }
        }

        if (m_kernel) {
            m_kernel->PrepareFrame();
            static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->TerminateIfDeviceLost();
        }

        constexpr auto asyncTexturesBudget = std::chrono::milliseconds(4);
        const auto asyncTexturesStart = std::chrono::steady_clock::now();

        while (!m_asyncTextureCreateInfos.empty() && std::chrono::steady_clock::now() - asyncTexturesStart < asyncTexturesBudget) {
            SRTextureCreateInfo createInfo = m_asyncTextureCreateInfos.back();
            m_asyncTextureCreateInfos.pop_back();

            if (createInfo.pTexture && !createInfo.pTexture->IsDestroyed()) {
                SR_LOG("VulkanPipeline::PrepareFrame() : processing async texture \"{}\" creation...", createInfo.pTexture->GetResourceId());
                createInfo.async = false;
                createInfo.replaceId = createInfo.pTexture->GetId();
                if (AllocateTexture(createInfo) == SR_ID_INVALID) {
                    SR_ERROR("VulkanPipeline::PrepareFrame() : failed to allocate async texture \"{}\"!", createInfo.pTexture->GetResourceId());
                }
                createInfo.pTexture->OnAsyncCalculated();
            }
        }
    }

    void VulkanPipeline::OnMultiSampleChanged() {
        SR_INFO("VulkanPipeline::OnMultiSampleChanged() : samples count was changed to " + SR_UTILS_NS::ToString(GetSamplesCount()));
        if (m_kernel) {
            m_kernel->SetMultisampling(GetSamplesCount());
        }
        Super::OnMultiSampleChanged();
    }

    bool VulkanPipeline::BindDescriptorSet(uint32_t descriptorSet) {
        if (!Super::BindDescriptorSet(descriptorSet)) {
            return false;
        }

        SRAssert(m_isComputeState || m_isRenderState);

        m_internalData->currentDescriptorSet = m_memory->GetDescriptorSet(descriptorSet).descriptorSet;

        return true;
    }

    void VulkanPipeline::BindAttachment(uint8_t activeTexture, uint32_t textureId) {
        SR_TRACY_ZONE;

        Super::BindAttachment(activeTexture, textureId);

        if (!m_bindedDescriptors.Get(m_state.descriptorSetId, false)) {
            PipelineError("Pipeline::BindAttachment() : descriptor set not binded!");
            return;
        }

        if (!m_isComputeState && !m_isRenderState) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::BindAttachment() : render state isn't active!");
            SRHaltOnce0();
            return;
        }

        if (!IsSamplerValid(static_cast<int32_t>(textureId))) {
            PipelineError("VulkanPipeline::BindAttachment() : texture is not exists!");
            return;
        }

        auto&& descriptorSet = m_memory->GetDescriptorSet(m_state.descriptorSetId);
        auto&& imageDescriptorRef = m_memory->GetTexture(textureId)->GetDescriptorRef();

        const auto&& descriptorSetWrite = EvoVulkan::Tools::Initializers::WriteDescriptorSet(
                descriptorSet.descriptorSet,
                VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, activeTexture,
                imageDescriptorRef);

        vkUpdateDescriptorSets(*m_kernel->GetDevice(), 1, &descriptorSetWrite, 0, nullptr);
    }

    void VulkanPipeline::BindVBO(uint32_t VBO, uint32_t slot, VertexInputRate inputRate) {
        Super::BindVBO(VBO, slot, inputRate);

        VulkanPipelineInternalData::VBOBind previousBind = m_internalData->VBOs[slot];

        if (VBO == SR_UINT32_MAX) {
            m_internalData->VBOs[slot] = {};
        }
        else {
            m_internalData->VBOs[slot].pBuffer = *m_memory->GetVBO(VBO)->GetCRef();
            m_internalData->VBOs[slot].inputRate = inputRate;
        }

        if (previousBind != m_internalData->VBOs[slot]) {
            m_internalData->isVBOsDirty = true;
        }
    }

    void VulkanPipeline::BindIBO(uint32_t IBO) {
        Super::BindIBO(IBO);
        vkCmdBindIndexBuffer(m_internalData->currentCmd, *m_memory->GetIBO(IBO), 0, VK_INDEX_TYPE_UINT32);
    }

    bool VulkanPipeline::IsSamplerValid(int32_t id) const {
        return m_memory->IsTextureValid(id);
    }

    void VulkanPipeline::BindTexture(uint8_t activeTexture, uint32_t textureId) {
        SR_TRACY_ZONE;

        Super::BindTexture(activeTexture, textureId);

        if (!m_bindedDescriptors.Get(m_state.descriptorSetId, false)) {
            PipelineError("VulkanPipeline::BindTexture() : descriptor set not binded!");
            return;
        }

        if (!m_isRenderState && !m_isComputeState) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::UpdateDescriptorSets() : render or compute state isn't active!");
            SRHaltOnce0();
            return;
        }

        if (!IsSamplerValid(static_cast<int32_t>(textureId))) {
            PipelineError("VulkanPipeline::BindTexture() : texture is not exists! Id: " + SR_UTILS_NS::ToString(textureId));
            SRHaltOnce0();
            return;
        }

        auto&& descriptorSet = m_memory->GetDescriptorSet(m_state.descriptorSetId);
        auto&& pTexture = m_memory->GetTexture(textureId);

        // if (pTexture->GetImage().GetAspect() == (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) SR_UNLIKELY_ATTRIBUTE {
        //     SRHalt("You are trying to use depth and stencil texture as sampler! Id: " + SR_UTILS_NS::ToString(textureId) +
        //         "\n\tOnly one of these aspects can be used as sampler!");
        //     return;
        // }

        auto&& imageDescriptorRef = pTexture->GetDescriptorRef();

        const bool isLayoutAllowed = imageDescriptorRef->imageLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ||
            imageDescriptorRef->imageLayout == VK_IMAGE_LAYOUT_GENERAL ||
            imageDescriptorRef->imageLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        if (!isLayoutAllowed) {
            PipelineError("VulkanPipeline::BindTexture() : texture has invalid layout! Id: " + SR_UTILS_NS::ToString(textureId) +
                "\n\tCheck \"Depth read\" option in your framebuffer if you are trying to use depth texture as sampler.");
            SRHaltOnce0();
            return;
        }

        const auto&& descriptorSetWrite = EvoVulkan::Tools::Initializers::WriteDescriptorSet(
                descriptorSet.descriptorSet,
                VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, activeTexture,
                imageDescriptorRef);

        vkUpdateDescriptorSets(*m_kernel->GetDevice(), 1, &descriptorSetWrite, 0, nullptr);
    }

    void VulkanPipeline::Draw(uint32_t count) {
        Super::Draw(count);

        FlushGraphicsDescriptorSet();

        const VkRect2D scissor = m_scissorsStack.empty() ? m_internalData->scissor : Details::ToVkRect2D(m_scissorsStack.back());
        if (!Details::CompareVkRect2D(m_internalData->activeScissor, scissor)) {
            m_internalData->activeScissor = scissor;
            uint64_t xOverflow = static_cast<uint64_t>(scissor.offset.x) + static_cast<uint64_t>(scissor.extent.width);
            uint64_t yOverflow = static_cast<uint64_t>(scissor.offset.y) + static_cast<uint64_t>(scissor.extent.height);
            const bool isScissorOk = xOverflow <= static_cast<uint64_t>(std::numeric_limits<int32_t>::max()) &&
                                     yOverflow <= static_cast<uint64_t>(std::numeric_limits<int32_t>::max()) &&
                                     scissor.extent.width > 0 && scissor.extent.height > 0 &&
                                     scissor.offset.x >= 0 && scissor.offset.y >= 0;
            if (isScissorOk) {
                vkCmdSetScissor(m_internalData->currentCmd, 0, 1, &m_internalData->activeScissor);
            }
        }

        FlushVBOBuffers();

        if (m_drawIndirectVBO != SR_ID_INVALID) {
            if (auto&& pIndirectBuffer = m_memory->GetVBO(static_cast<uint32_t>(m_drawIndirectVBO))) SR_LIKELY_ATTRIBUTE {
                if (IsMultiDrawIndirectSupported()) {
                    vkCmdDrawIndirect(m_internalData->currentCmd, *pIndirectBuffer->GetCRef(), m_drawIndirectOffset, m_drawIndirectCount, sizeof(VkDrawIndirectCommand));
                }
                else {
                    for (uint32_t i = 0; i < m_drawIndirectCount; ++i) {
                        vkCmdDrawIndirect(m_internalData->currentCmd, *pIndirectBuffer->GetCRef(), m_drawIndirectOffset + i * sizeof(VkDrawIndirectCommand), 1, sizeof(VkDrawIndirectCommand));
                    }
                }
            }
            return;
        }

        vkCmdDraw(m_internalData->currentCmd, count, m_drawInstancesCount, 0, m_drawInstancesStart);
    }

    void VulkanPipeline::DrawIndices(uint32_t count) {
        Super::DrawIndices(count);

    #ifdef SR_RENDER_VALIDATION
        if (m_state.IBOId != SR_ID_INVALID) {
            auto&& pIBO = m_memory->GetIBO(m_state.IBOId);
            if (!pIBO) SR_UNLIKELY_ATTRIBUTE {
                SRHalt("VulkanPipeline::DrawIndices() : IBO is nullptr!");
                return;
            }

            if (pIBO->GetDebugInfo().itemCount < count) SR_UNLIKELY_ATTRIBUTE {
                SRHalt("VulkanPipeline::DrawIndices() : trying to draw more indices than IBO has! Has: {}, Draw: {}", pIBO->GetDebugInfo().itemCount, count);
                return;
            }
        }
    #endif

        FlushGraphicsDescriptorSet();

        const VkRect2D scissor = m_scissorsStack.empty() ? m_internalData->scissor : Details::ToVkRect2D(m_scissorsStack.back());
        if (!Details::CompareVkRect2D(m_internalData->activeScissor, scissor)) {
            m_internalData->activeScissor = scissor;
            vkCmdSetScissor(m_internalData->currentCmd, 0, 1, &m_internalData->activeScissor);
        }

        FlushVBOBuffers();

        if (m_drawIndirectVBO != SR_ID_INVALID) {
            if (auto&& pIndirectBuffer = m_memory->GetVBO(static_cast<uint32_t>(m_drawIndirectVBO))) SR_LIKELY_ATTRIBUTE {
                if (IsMultiDrawIndirectSupported()) {
                    vkCmdDrawIndexedIndirect(m_internalData->currentCmd, *pIndirectBuffer->GetCRef(), m_drawIndirectOffset, m_drawIndirectCount, sizeof(VkDrawIndexedIndirectCommand));
                }
                else {
                    for (uint32_t i = 0; i < m_drawIndirectCount; ++i) {
                        vkCmdDrawIndexedIndirect(m_internalData->currentCmd, *pIndirectBuffer->GetCRef(), m_drawIndirectOffset + i * sizeof(VkDrawIndexedIndirectCommand), 1, sizeof(VkDrawIndexedIndirectCommand));
                    }
                }
            }
            return;
        }

        vkCmdDrawIndexed(m_internalData->currentCmd, count, m_drawInstancesCount, 0, 0, m_drawInstancesStart);
    }

    void VulkanPipeline::SetVSyncEnabled(bool enabled) {
        if (!m_kernel) {
            return;
        }

        SR_LOG("VulkanPipeline::SetVSyncEnabled() : setting VSync to {}", enabled ? "enabled" : "disabled");

        auto&& pSwapChain = m_kernel->GetSwapchain();
        if (!pSwapChain) {
            return;
        }

        pSwapChain->SetVSync(enabled);
    }

    bool VulkanPipeline::IsVSyncEnabled() const {
        SR_TRACY_ZONE;

        if (!m_kernel) {
            return false;
        }

        auto&& pSwapChain = m_kernel->GetSwapchain();
        if (!pSwapChain) {
            return false;
        }

        return pSwapChain->IsVSyncEnabled();
    }

    void VulkanPipeline::ResetLastShader() {
        m_lastVkShader = nullptr;
        Super::ResetLastShader();
    }

    void VulkanPipeline::ClearDepthBuffer(float_t depth) {
        SR_TRACY_ZONE;

        const uint32_t layer = m_state.frameBufferLayer == SR_ID_INVALID ? 0 : m_state.frameBufferLayer;
        auto&& pLayer = m_currentVkFrameBuffer->GetLayers()[layer];
        auto&& image = pLayer->GetDepthAttachment()->GetImage();

        if (image.GetLayout() == VK_IMAGE_LAYOUT_UNDEFINED) {
            SR_ERROR("VulkanPipeline::ClearDepthBuffer() : image layout is VK_IMAGE_LAYOUT_UNDEFINED!");
            return;
        }

        if (!(image.GetInfo().usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
            SR_ERROR("VulkanPipeline::ClearDepthBuffer() : image usage don't contain VK_IMAGE_USAGE_TRANSFER_DST_BIT!");
            return;
        }

        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = image.GetLayout();
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

        // --- determine proper srcAccessMask & srcStage depending on oldLayout ---
        VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        VkAccessFlags srcAccess = 0;

        if (barrier.oldLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
            srcAccess = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        } else if (barrier.oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            srcAccess = VK_ACCESS_SHADER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; // or relevant shader stage
        } else {
            srcAccess = 0;
            srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        }

        barrier.srcAccessMask = srcAccess;

        vkCmdPipelineBarrier(
                m_internalData->currentCmd,
                //VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                srcStage,
                VK_PIPELINE_STAGE_TRANSFER_BIT,
                0,
                0, nullptr,
                0, nullptr,
                1, &barrier
        );

        if (depth < 0.0f || depth > 1.0f) {
            SR_ERROR("VulkanPipeline::ClearDepthBuffer() : depth value must be in range [0.0, 1.0]!");
            depth = std::clamp(depth, 0.0f, 1.0f);
        }

        VkClearDepthStencilValue depthStencilValue;
        depthStencilValue.depth = ResolveDepthValue(depth);
        depthStencilValue.stencil = 0;

        vkCmdClearDepthStencilImage(
                m_internalData->currentCmd,
                image,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                &depthStencilValue,
                1,
                &barrier.subresourceRange
        );

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = image.GetLayout();
        //barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        //barrier.dstAccessMask = 0;


        //barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        //barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = srcAccess;// VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        //barrier.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        vkCmdPipelineBarrier(
                m_internalData->currentCmd,
                //VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,

                VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,

                0,
                0, nullptr,
                0, nullptr,
                1, &barrier
        );

        Super::ClearDepthBuffer(depth);
    }

    void VulkanPipeline::ClearColorBuffer(const ClearColors& clearColors) {
        SR_TRACY_ZONE;

        const uint32_t layer = m_state.frameBufferLayer == SR_ID_INVALID ? 0 : m_state.frameBufferLayer;
        auto&& pLayer = m_currentVkFrameBuffer->GetLayers()[layer];

        auto&& clearBufferFunction = [this](const EvoVulkan::Types::Image& image, VkClearColorValue clearColor) {
            if (image.GetLayout() == VK_IMAGE_LAYOUT_UNDEFINED) {
                SR_ERROR("VulkanPipeline::ClearColorBuffer() : image layout is VK_IMAGE_LAYOUT_UNDEFINED!");
                return;
            }

            if (!(image.GetInfo().usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
                SRHalt("VulkanPipeline::ClearColorBuffer() : image usage don't contain VK_IMAGE_USAGE_TRANSFER_DST_BIT!");
                return;
            }

            const VkImageLayout oldLayout = image.GetLayout();

            // --- determine proper srcAccessMask & srcStage depending on oldLayout ---
            VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            VkAccessFlags srcAccess = 0;

            if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
                srcAccess = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
                srcStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            } else if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
                srcAccess = VK_ACCESS_SHADER_READ_BIT;
                srcStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            } else {
                srcAccess = 0;
                srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            }

            VkImageMemoryBarrier barrier = {};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.oldLayout = oldLayout;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = 1;
            barrier.srcAccessMask = srcAccess;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

            vkCmdPipelineBarrier(
                    m_internalData->currentCmd,
                    srcStage, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    0,
                    0, nullptr,
                    0, nullptr,
                    1, &barrier
            );

            vkCmdClearColorImage(
                    m_internalData->currentCmd,
                    image,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    &clearColor,
                    1,
                    &barrier.subresourceRange
            );

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = image.GetLayout();
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = 0;

            vkCmdPipelineBarrier(
                    m_internalData->currentCmd,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                    0,
                    0, nullptr,
                    0, nullptr,
                    1, &barrier
                );
        };

        for (uint32_t i = 0; i < clearColors.size(); ++i) {
            auto&& color = clearColors[i];

            if (i >= pLayer->GetColorAttachments().size()) {
                PipelineError("VulkanPipeline::ClearColorBuffer() : color attachment index is out of range!");
                continue;
            }

            auto&& pColorAttachment = pLayer->GetColorAttachments()[i];
            if (!pColorAttachment) {
                PipelineError("VulkanPipeline::ClearColorBuffer() : color attachment is nullptr!");
                continue;
            }

            clearBufferFunction(pColorAttachment->GetImage(), VkClearColorValue {
                .float32 = { color.r, color.g, color.b, color.a }
            });

            if (!pLayer->GetResolveAttachments().empty()) {
                auto&& pResolveAttachment = pLayer->GetResolveAttachments()[i];
                if (pResolveAttachment) {
                    clearBufferFunction(pResolveAttachment->GetImage(), VkClearColorValue{
                            .float32 = {color.r, color.g, color.b, color.a}
                    });
                }
            }
        }

        Super::ClearColorBuffer(clearColors);
    }

    void VulkanPipeline::ClearDepthAttachment(float_t depth) {
        SR_TRACY_ZONE;

        if (!m_isRenderState) {
            PipelineError("VulkanPipeline::ClearDepthAttachment() : RenderPass is not active!");
            return;
        }

        if (!m_internalData->currentCmd) {
            PipelineError("VulkanPipeline::ClearDepthAttachment() : cmd buffer is nullptr!");
            return;
        }

        if (depth < 0.0f || depth > 1.0f) {
            SR_ERROR("VulkanPipeline::ClearDepthAttachment() : depth value must be in range [0.0, 1.0]!");
            depth = std::clamp(depth, 0.0f, 1.0f);
        }

        // Use vkCmdClearAttachments to clear depth inside active RenderPass
        // This is the correct Vulkan way to clear attachments during rendering
        // Works for both framebuffers and swapchain (when m_currentVkFrameBuffer is nullptr)
        VkClearAttachment clearAttachment = {};
        clearAttachment.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        clearAttachment.clearValue.depthStencil.depth = ResolveDepthValue(depth);
        clearAttachment.clearValue.depthStencil.stencil = 0;

        // Clear the entire render area
        VkClearRect clearRect = {};
        clearRect.rect = m_internalData->renderPassBI.renderArea;
        clearRect.baseArrayLayer = 0;
        clearRect.layerCount = 1;

        vkCmdClearAttachments(
            m_internalData->currentCmd,
            1,
            &clearAttachment,
            1,
            &clearRect
        );

        Super::ClearDepthAttachment(depth);
    }

    bool VulkanPipeline::FreeSSBO(int32_t* id) {
        SR_TRACY_ZONE;

        ++m_state.operations;
        ++m_state.deletions;

        WaitRenderIdle();

        const int32_t SSBO = std::exchange(*id, SR_ID_INVALID);

        if (!m_memory->FreeSSBO(SSBO)) {
            PipelineError(SR_FORMAT("VulkanPipeline::FreeSSBO() : failed to free SSBO! ({})", SSBO));
            return false;
        }

        return true;
    }

    int32_t VulkanPipeline::AllocateSSBO(uint32_t size, SSBOUsage usage) {
        if (!m_memory) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("VulkanPipeline::AllocateSSBO() : memory manager is nullptr!");
            return SR_ID_INVALID;
        }

        ++m_state.operations;
        ++m_state.allocations;
        m_state.allocatedMemory += size;

        SRAssert2(size > 0, "Incorrect SSBO size!");

        if (auto&& id = m_memory->AllocateSSBO(size, usage); id >= 0) SR_LIKELY_ATTRIBUTE {
            return id;
        }

        PipelineError("VulkanPipeline::AllocateSSBO() : failed to allocate shader storage buffer object!");
        return SR_ID_INVALID;
    }

    void VulkanPipeline::BindSSBO(uint32_t SSBO) {
        Super::BindSSBO(SSBO);
    }

    uint16_t VulkanPipeline::GetSwapchainImagesCount() const {
        SR_TRACY_ZONE;
        return m_kernel ? m_kernel->GetSwapchainImagesCount() : 0;
    }

    uint8_t VulkanPipeline::GetCurrentFrameIndex() const {
        return m_kernel ? m_kernel->GetCurrentFrameIndex() : 0;
    }

    uint8_t VulkanPipeline::GetCurrentImageIndex() const {
        return m_kernel ? m_kernel->GetCurrentImageIndex() : 0;
    }

    void* VulkanPipeline::GetCurrentShaderHandle() const {
        ++m_state.operations;

        if (!m_state.pShader) SR_UNLIKELY_ATTRIBUTE {
            return nullptr;
        }

        if (m_isRenderState && m_pCachedHandleShader == m_state.pShader) SR_LIKELY_ATTRIBUTE {
            return m_cachedShaderHandle;
        }

        auto&& shaderProgram = m_state.pShader->GetId();
        if (shaderProgram == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
            return nullptr;
        }

        void* pHandle = (void*)m_memory->GetShaderProgram(shaderProgram)->GetHandle();

        if (m_isRenderState) {
            m_pCachedHandleShader = m_state.pShader;
            m_cachedShaderHandle = pHandle;
        }

        return pHandle;
    }

    void VulkanPipeline::WriteMemoryBarrier(MemoryBarrierType type) {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        static const SR_UTILS_NS::StringAtom toComputeName("Barrier: attachment write -> compute read");
        static const SR_UTILS_NS::StringAtom fromComputeName("Barrier: compute write -> shader read");
        const bool barrierZone = (type == MemoryBarrierType::ReadAttachmentToCompute || type == MemoryBarrierType::ComputeToReadAttachment)
            && BeginGpuZone(type == MemoryBarrierType::ReadAttachmentToCompute ? toComputeName : fromComputeName);
	#endif

        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;

        switch (type) {
            case MemoryBarrierType::ReadAttachmentToCompute:
                barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
                barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

                vkCmdPipelineBarrier(
                    m_internalData->currentCmd,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    0,
                    1, &barrier,
                    0, nullptr,
                    0, nullptr
                );
                break;
            case MemoryBarrierType::ComputeToReadAttachment:
                barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;  // защита от незавершенных записей compute
                barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;   // для чтения следующими шейдерами

                vkCmdPipelineBarrier(
                    m_internalData->currentCmd,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,                  // кто пишет
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, // кто читает
                    0,
                    1, &barrier,
                    0, nullptr,
                    0, nullptr
                );
                break;
            case MemoryBarrierType::ComputeToCompute: {
                /// Результат одного диспатча (SSBO) читает следующий в том же командном буфере
                VkMemoryBarrier computeBarrier = { };
                computeBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
                computeBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
                computeBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                vkCmdPipelineBarrier(
                    m_internalData->currentCmd,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    0,
                    1, &computeBarrier,
                    0, nullptr,
                    0, nullptr
                );
                break;
            }
            default:
                SRHalt("VulkanPipeline::WriteMemoryBarrier() : unsupported memory barrier type!");
                return;
        }

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (barrierZone) {
            EndGpuZone();
        }
	#endif

        //auto&& pTexture = m_memory->GetTexture(textureId);
        //if (!pTexture) SR_UNLIKELY_ATTRIBUTE {
        //    SR_ERROR("VulkanPipeline::TransitionImage() : texture is nullptr! Id: {}", textureId);
        //    return;
        //}

        //VkImageMemoryBarrier barrier{};
        //barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;

        //barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        //barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        //// layout НЕ меняем
        //barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        //barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        //barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        //barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;

        //barrier.image = pTexture->GetImage();
        //barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        //barrier.subresourceRange.baseMipLevel = 0;
        //barrier.subresourceRange.levelCount = 1;
        //barrier.subresourceRange.baseArrayLayer = 0;
        //barrier.subresourceRange.layerCount = 1;

        //vkCmdPipelineBarrier(
        //    m_internalData->currentCmd,
        //    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        //    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        //    0,
        //    0, nullptr,
        //    0, nullptr,
        //    1, &barrier
        //);
    }

    void VulkanPipeline::Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) {
        SR_TRACY_ZONE;

        if (!m_internalData->currentCmd) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::Dispatch() : cmd buffer is nullptr!");
            return;
        }

        if (!m_currentVkShader) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::Dispatch() : current shader is nullptr!");
            return;
        }

        if (!m_state.pShader) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::Dispatch() : shader program is nullptr!");
            return;
        }

        if (m_state.pShader->GetType() != SR_SRSL_NS::ShaderType::Compute) SR_UNLIKELY_ATTRIBUTE {
            PipelineError("VulkanPipeline::Dispatch() : current shader is not a compute shader!");
            return;
        }

        Super::Dispatch(groupCountX, groupCountY, groupCountZ);

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        const bool dispatchZone = BeginGpuZone(m_state.pShader->GetResourceId());
	#endif

        if (m_internalData->currentDescriptorSet) {
            vkCmdBindDescriptorSets(m_internalData->currentCmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_internalData->currentLayout, 0, 1, &m_internalData->currentDescriptorSet, 0, nullptr);
        }

        vkCmdDispatch(m_internalData->currentCmd, groupCountX, groupCountY, groupCountZ);

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (dispatchZone) {
            EndGpuZone();
        }
	#endif
    }

    bool VulkanPipeline::BeginCompute() {
        SR_TRACY_ZONE;

        if (!Super::BeginCompute()) {
            return false;
        }

        m_lastVkShader = nullptr;
        m_isShaderChanged = true;

        if (m_asyncComputeRecording != SR_ID_INVALID) {
            /// команды пишутся в буфер асинхронной задачи, он начат в BeginAsyncCompute
            m_internalData->currentCmd = m_internalData->asyncComputes[m_asyncComputeRecording].cmd;
        }
        else if (m_isCmdState) {
            /// nothing to do, just continue using current command buffer
        }
        else {
            m_internalData->currentCmd = m_kernel->GetComputeCmdBuffer();
            vkResetCommandPool(*m_kernel->GetDevice(), *m_kernel->GetComputeCmdPool(), 0);
            vkBeginCommandBuffer(m_internalData->currentCmd, &m_internalData->cmdBufInfo);
        }

	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        static const SR_UTILS_NS::StringAtom computeZoneName("Compute");
        m_internalData->tracyComputeZone = m_isCmdState && BeginGpuZone(computeZoneName);
	#endif
        return true;
    }

    void VulkanPipeline::EndCompute() {
	#if defined(SR_TRACY_ENABLE) && defined(SR_USE_VULKAN) && defined(EVO_VULKAN_TRACY_GPU_PROFILER)
        if (m_internalData->tracyComputeZone) {
            EndGpuZone();
            m_internalData->tracyComputeZone = false;
        }
	#endif
        if (m_isCmdState || m_asyncComputeRecording != SR_ID_INVALID) {
            /// nothing to do, just continue using current command buffer
        }
        else {
            vkEndCommandBuffer(m_internalData->currentCmd);
        }
        Super::EndCompute();
    }

    int32_t VulkanPipeline::BeginAsyncCompute() {
        SR_TRACY_ZONE;

        if (m_asyncComputeRecording != SR_ID_INVALID) {
            SRHalt("VulkanPipeline::BeginAsyncCompute() : previous async compute is not submitted!");
            return SR_ID_INVALID;
        }

        if (m_isComputeState || m_isRenderState) {
            SRHalt("VulkanPipeline::BeginAsyncCompute() : compute or render state is active!");
            return SR_ID_INVALID;
        }

        auto&& pDevice = m_kernel ? m_kernel->GetDevice() : nullptr;
        if (!pDevice) {
            return SR_ID_INVALID;
        }

        if (!m_internalData->pAsyncComputePool) {
            m_internalData->pAsyncComputePool = EvoVulkan::Types::CmdPool::Create(pDevice, pDevice->GetQueues()->GetComputeIndex(), true);
            if (!m_internalData->pAsyncComputePool) {
                PipelineError("VulkanPipeline::BeginAsyncCompute() : failed to create command pool!");
                return SR_ID_INVALID;
            }
        }

        auto&& asyncComputes = m_internalData->asyncComputes;

        int32_t taskId = SR_ID_INVALID;
        for (uint32_t i = 0; i < asyncComputes.size(); ++i) {
            if (!asyncComputes[i].isBusy) {
                taskId = static_cast<int32_t>(i);
                break;
            }
        }

        if (taskId == SR_ID_INVALID) {
            VulkanPipelineInternalData::AsyncCompute asyncCompute;

            VkCommandBufferAllocateInfo allocateInfo = { };
            allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocateInfo.commandPool = *m_internalData->pAsyncComputePool;
            allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocateInfo.commandBufferCount = 1;
            if (vkAllocateCommandBuffers(*pDevice, &allocateInfo, &asyncCompute.cmd) != VK_SUCCESS) {
                PipelineError("VulkanPipeline::BeginAsyncCompute() : failed to allocate command buffer!");
                return SR_ID_INVALID;
            }

            asyncCompute.fence = EvoVulkan::Tools::CreateVulkanFence(*pDevice, 0);
            if (!asyncCompute.fence) {
                vkFreeCommandBuffers(*pDevice, *m_internalData->pAsyncComputePool, 1, &asyncCompute.cmd);
                PipelineError("VulkanPipeline::BeginAsyncCompute() : failed to create fence!");
                return SR_ID_INVALID;
            }

            taskId = static_cast<int32_t>(asyncComputes.size());
            asyncComputes.emplace_back(asyncCompute);
        }

        auto&& asyncCompute = asyncComputes[taskId];

        vkResetCommandBuffer(asyncCompute.cmd, 0);

        VkCommandBufferBeginInfo beginInfo = { };
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(asyncCompute.cmd, &beginInfo) != VK_SUCCESS) {
            PipelineError("VulkanPipeline::BeginAsyncCompute() : failed to begin command buffer!");
            return SR_ID_INVALID;
        }

        asyncCompute.isBusy = true;
        asyncCompute.isSubmitted = false;

        m_internalData->cmdBeforeAsyncCompute = m_internalData->currentCmd;
        m_internalData->currentCmd = asyncCompute.cmd;
        m_asyncComputeRecording = taskId;

        return taskId;
    }

    bool VulkanPipeline::SubmitAsyncCompute() {
        SR_TRACY_ZONE;

        if (m_asyncComputeRecording == SR_ID_INVALID) {
            SRHalt("VulkanPipeline::SubmitAsyncCompute() : async compute is not recording!");
            return false;
        }

        auto&& asyncCompute = m_internalData->asyncComputes[m_asyncComputeRecording];
        m_asyncComputeRecording = SR_ID_INVALID;
        m_internalData->currentCmd = m_internalData->cmdBeforeAsyncCompute;
        m_internalData->cmdBeforeAsyncCompute = VK_NULL_HANDLE;

        vkEndCommandBuffer(asyncCompute.cmd);

        VkSubmitInfo submitInfo = { };
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &asyncCompute.cmd;

        vkResetFences(*m_kernel->GetDevice(), 1, &asyncCompute.fence);

        /// Загрузки идут в графической очереди, очередь вычислений их сама не дожидается
        m_kernel->GetUploadQueue()->WaitIdle();

        const VkResult result = vkQueueSubmit(m_kernel->GetDevice()->GetQueues()->GetComputeQueue(), 1, &submitInfo, asyncCompute.fence);
        if (result != VK_SUCCESS) {
            PipelineError("VulkanPipeline::SubmitAsyncCompute() : failed to submit command buffer!");
            if (result == VK_ERROR_DEVICE_LOST) {
                m_kernel->GetDevice()->OnDeviceLost();
                static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->TerminateIfDeviceLost();
            }
            return false;
        }

        asyncCompute.isSubmitted = true;
        return true;
    }

    bool VulkanPipeline::IsAsyncComputeComplete(int32_t taskId) const {
        if (taskId < 0 || static_cast<uint32_t>(taskId) >= m_internalData->asyncComputes.size()) {
            return true;
        }

        auto&& asyncCompute = m_internalData->asyncComputes[taskId];
        if (!asyncCompute.isSubmitted) {
            /// не отправленная (запись прервана ошибкой) задача ничего не выполнит
            return true;
        }

        return vkGetFenceStatus(*m_kernel->GetDevice(), asyncCompute.fence) == VK_SUCCESS;
    }

    void VulkanPipeline::WaitAsyncCompute(int32_t taskId) {
        SR_TRACY_ZONE;

        if (taskId < 0 || static_cast<uint32_t>(taskId) >= m_internalData->asyncComputes.size()) {
            return;
        }

        auto&& asyncCompute = m_internalData->asyncComputes[taskId];
        if (asyncCompute.isSubmitted && !m_kernel->GetDevice()->WaitForFence(asyncCompute.fence)) {
            static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->TerminateIfDeviceLost();
        }
    }

    void VulkanPipeline::ReleaseAsyncCompute(int32_t taskId) {
        if (taskId < 0 || static_cast<uint32_t>(taskId) >= m_internalData->asyncComputes.size()) {
            return;
        }

        if (taskId == m_asyncComputeRecording) {
            SRHalt("VulkanPipeline::ReleaseAsyncCompute() : async compute is still recording!");
            return;
        }

        /// Командный буфер нельзя сбрасывать, пока GPU его выполняет
        WaitAsyncCompute(taskId);

        auto&& asyncCompute = m_internalData->asyncComputes[taskId];
        asyncCompute.isBusy = false;
        asyncCompute.isSubmitted = false;
    }

    void VulkanPipeline::WaitAllAsyncComputes() {
        SR_TRACY_ZONE;

        if (!m_kernel || !m_kernel->GetDevice()) {
            return;
        }

        /// Задачи остаются за владельцами: ReleaseAsyncCompute вызывают они, здесь только ожидание
        for (auto&& asyncCompute : m_internalData->asyncComputes) {
            if (asyncCompute.isSubmitted && !m_kernel->GetDevice()->WaitForFence(asyncCompute.fence)) {
                static_cast<SR_GRAPH_NS::VulkanKernel*>(m_kernel)->TerminateIfDeviceLost();
            }
        }
    }

    void VulkanPipeline::DestroyAsyncComputes() {
        if (!m_kernel || !m_kernel->GetDevice()) {
            return;
        }

        auto&& pDevice = m_kernel->GetDevice();

        for (auto&& asyncCompute : m_internalData->asyncComputes) {
            if (asyncCompute.isSubmitted) {
                vkWaitForFences(*pDevice, 1, &asyncCompute.fence, VK_TRUE, UINT64_MAX);
            }
            if (asyncCompute.fence != VK_NULL_HANDLE) {
                EvoVulkan::Tools::DestroyVulkanFence(*pDevice, &asyncCompute.fence);
            }
            if (asyncCompute.cmd != VK_NULL_HANDLE && m_internalData->pAsyncComputePool) {
                vkFreeCommandBuffers(*pDevice, *m_internalData->pAsyncComputePool, 1, &asyncCompute.cmd);
            }
        }
        m_internalData->asyncComputes.clear();

        SR_SAFE_DELETE_PTR(m_internalData->pAsyncComputePool);
    }

    bool VulkanPipeline::MapSSBO(uint32_t SSBO, void **ppData) {
        SR_TRACY_ZONE;

        if (!ppData) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("VulkanPipeline::MapSSBO() : ppData is nullptr!");
            return false;
        }

        if (SSBO == SR_ID_INVALID) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("VulkanPipeline::MapSSBO() : invalid SSBO ID!");
            return false;
        }

        *ppData = m_memory->GetSSBO(SSBO)->MapData();
        return true;
    }

    void VulkanPipeline::UnMapSSBO(uint32_t SSBO) {
        SR_TRACY_ZONE;
        SRAssert2(SSBO != SR_ID_INVALID, "Invalid SSBO ID!");
        m_memory->GetSSBO(SSBO)->Unmap();
    }

    void VulkanPipeline::SetFrameBufferAccessMode(FrameBufferAccessMode mode) {
        /// Необходимо поменять режим доступа к текущему фреймбуферу
        /// VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL - для рендеринга (Write)
        /// VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL - для чтения в шейдере (Read)

        SR_TRACY_ZONE;

        auto&& pCurrentFBO = GetCurrentFrameBuffer();
        if (!m_currentVkFrameBuffer) {
            SRHalt("VulkanPipeline::SetFrameBufferAccessMode() : current frame buffer is nullptr!");
            return;
        }

        auto&& features = pCurrentFBO->GetFeatures();

        const auto newColorLayout = (mode == FrameBufferAccessMode::Read && features.colorShaderRead) ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        for (uint32_t layer = 0; layer < pCurrentFBO->GetColorLayersCount(); ++layer) {
            int32_t colorTexture = pCurrentFBO->GetColorTexture(layer, GetCurrentImageIndex());
            if (colorTexture == SR_ID_INVALID) {
                continue;
            }
            m_memory->GetTexture(colorTexture)->GetImage().TransitionImageLayout(newColorLayout, m_internalData->currentCmd);
        }

        //for (auto&& colorAttachment : pLayer->GetColorAttachments()) {
        //    const auto newLayout = (mode == FrameBufferAccessMode::Read && features.colorShaderRead) ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        //    colorAttachment->GetImage().TransitionImageLayout(newLayout, m_internalData->currentCmd);
        //}

        //if (auto&& pDepth = pLayer->GetDepthAttachment()) {
        //    const auto newLayout = (mode == FrameBufferAccessMode::Read && features.depthShaderRead) ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        //    pDepth->GetImage().TransitionImageLayout(newLayout, m_internalData->currentCmd);
        //}

        Super::SetFrameBufferAccessMode(mode);
    }

    void VulkanPipeline::SetSwapchainImagesCount(uint16_t count) {
        if (m_kernel) {
            m_kernel->SetSwapchainImagesCount(count);
        }

        Super::SetSwapchainImagesCount(count);
    }

    bool VulkanPipeline::IsShaderViewportIndexLayerSupported() const noexcept {
        ++m_state.operations;
        return m_kernel && m_kernel->GetDevice() && m_kernel->GetDevice()->IsShaderViewportIndexLayerSupported();
    }

    uint16_t VulkanPipeline::GetMaxFramesInFlight() const {
        if (m_kernel) {
            return m_kernel->GetMaxFramesInFlight();
        }
        return 0;
    }

    void VulkanPipeline::FlushVBOBuffers() {
        if (!m_internalData->isVBOsDirty) {
            return;
        }
        std::array<VkBuffer, SR_MAX_VERTEX_INPUT_BINDINGS> buffers = { };
        uint32_t buffersCount = 0;
        for (auto&& vboBind : m_internalData->VBOs) {
            if (!vboBind.pBuffer) {
                continue;
            }
            buffers[buffersCount++] = vboBind.pBuffer;
        }
        if (buffersCount > 0) {
            static VkDeviceSize offsets[SR_MAX_VERTEX_INPUT_BINDINGS] = { 0 };
            vkCmdBindVertexBuffers(m_internalData->currentCmd, 0, buffersCount, buffers.data(), offsets);
        }
        m_internalData->isVBOsDirty = false;
    }

    void VulkanPipeline::FlushGraphicsDescriptorSet() {
        auto&& data = *m_internalData;
        if (!data.currentDescriptorSet) {
            return;
        }

        if (data.boundGraphicsDescriptorSet == data.currentDescriptorSet && data.boundGraphicsDescriptorCmd == data.currentCmd) {
            return;
        }

        vkCmdBindDescriptorSets(data.currentCmd, VK_PIPELINE_BIND_POINT_GRAPHICS, data.currentLayout, 0, 1, &data.currentDescriptorSet, 0, nullptr);
        data.boundGraphicsDescriptorSet = data.currentDescriptorSet;
        data.boundGraphicsDescriptorCmd = data.currentCmd;
    }

    void VulkanPipeline::InitGLSLCompiler() {
        SR_TRACY_ZONE;
        std::lock_guard<std::mutex> lock(m_glslLangMutex);
        if (m_isGlslLangCached) {
            return;
        }
        SR_LOG("VulkanPipeline::InitGLSLCompiler() : initializing GLSL compiler...");
        m_isGlslLangCached = true;
    #ifdef SR_RENDER_USE_GLSL_LANG_LIB
        m_glslLangAllocator = new SR_UTILS_NS::MonotonicAllocator(64_MB);
        SR_UTILS_NS::SetThreadLocalAllocator(m_glslLangAllocator.Get());
        {
            /// кешируем компилятор шейдеров, пробуем скомпилировать пустой шейдер, чтобы прогрузить все необходимые библиотеки
            const char* shaderStrings = "#version 450\nvoid main() {}";
            const char* strings[] = { shaderStrings };

            EShLanguage stage = EShLanguage::EShLangCompute;
            auto shader = glslang::TShader(stage);
            glslang::SpvOptions spvOptions{};

            shader.setStrings(strings, 1);
            shader.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 450);
            shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_2);
            shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_5);

            EShMessages messages = (EShMessages)(EShMsgSpvRules | EShMsgVulkanRules);
            shader.parse(&DefaultTBuiltInResource, 450, false, messages);
        }
        SR_UTILS_NS::SetThreadLocalAllocator(nullptr);
    #endif
    }
}
