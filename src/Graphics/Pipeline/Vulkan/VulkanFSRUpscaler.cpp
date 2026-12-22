//
// Created by Monika on 22.12.2026.
//

#ifdef SR_RENDER_USE_FIDELITYFX

#include <Graphics/Pipeline/Vulkan/VulkanFSRUpscaler.h>
#include <Graphics/Pipeline/FidelityFXLibrary.h>

#include <EvoVulkan/Types/Device.h>

#include <api/include/ffx_api.h>
#include <api/include/vk/ffx_api_vk.h>
#include <upscalers/include/ffx_upscale.h>

namespace SR_GRAPH_NS {
    static void OnFidelityFXMessage(uint32_t type, const wchar_t* pMessage) {
        SR_UTILS_NS::String message;
        for (const wchar_t* pSymbol = pMessage; pSymbol && *pSymbol; ++pSymbol) {
            message.append(static_cast<char>(*pSymbol < 128 ? *pSymbol : '?'));
        }

        if (type == FFX_API_MESSAGE_TYPE_ERROR) {
            SR_ERROR("VulkanFSRUpscaler::OnFidelityFXMessage() : {}", message);
        }
        else {
            SR_WARN("VulkanFSRUpscaler::OnFidelityFXMessage() : {}", message);
        }
    }

    static FfxApiResource GetFidelityFXResource(const VulkanUpscalerImage& image, uint32_t additionalUsages) {
        VkImageCreateInfo createInfo = { };
        createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        createInfo.imageType = VK_IMAGE_TYPE_2D;
        createInfo.format = image.format;
        createInfo.extent = { image.width, image.height, 1 };
        createInfo.mipLevels = 1;
        createInfo.arrayLayers = 1;
        createInfo.usage = image.usage;

        /// Состояние, в котором FSR читает входы: при другом он сам переводит глубину барьером только по её аспекту
        return ffxApiGetResourceVK(
            reinterpret_cast<void*>(image.image),
            ffxApiGetImageResourceDescriptionVK(image.image, createInfo, additionalUsages),
            FFX_API_RESOURCE_STATE_COMPUTE_READ
        );
    }

    static void TransitionImage(VkCommandBuffer cmd, const VulkanUpscalerImage& image, VkImageLayout from, VkImageLayout to,
        VkPipelineStageFlags srcStage, VkAccessFlags srcAccess, VkPipelineStageFlags dstStage, VkAccessFlags dstAccess
    ) {
        VkImageMemoryBarrier barrier = { };
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = srcAccess;
        barrier.dstAccessMask = dstAccess;
        barrier.oldLayout = from;
        barrier.newLayout = to;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image.image;
        barrier.subresourceRange = { image.aspect, 0, 1, 0, 1 };

        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    /// Версии упорядочены от новой к старой, имя начинается с мажорной версии ("4.1.2")
    static bool FindVersionId(PfnFfxQuery query, VkDeviceContext* pDeviceContext, uint8_t majorVersion, uint64_t& versionId) {
        uint64_t count = 0;
        ffxQueryDescGetVersions versionsQuery = { };
        versionsQuery.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
        versionsQuery.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
        versionsQuery.device = pDeviceContext;
        versionsQuery.outputCount = &count;
        if (query(nullptr, &versionsQuery.header) != FFX_API_RETURN_OK || count == 0) {
            return false;
        }

        SR_UTILS_NS::Vector<uint64_t> ids(static_cast<SR_UTILS_NS::SizeType>(count), 0);
        SR_UTILS_NS::Vector<const char*> names(static_cast<SR_UTILS_NS::SizeType>(count), nullptr);
        versionsQuery.versionIds = ids.data();
        versionsQuery.versionNames = names.data();
        if (query(nullptr, &versionsQuery.header) != FFX_API_RETURN_OK) {
            return false;
        }

        for (uint64_t i = 0; i < count && i < static_cast<uint64_t>(ids.size()); ++i) {
            const char* pName = names[static_cast<SR_UTILS_NS::SizeType>(i)];
            if (pName && pName[0] == static_cast<char>('0' + majorVersion)) {
                versionId = ids[static_cast<SR_UTILS_NS::SizeType>(i)];
                return true;
            }
        }

        return false;
    }

    VulkanFSRUpscaler::VulkanFSRUpscaler(EvoVulkan::Core::VulkanKernel* pKernel)
        : m_pKernel(pKernel)
    { }

    VulkanFSRUpscaler::~VulkanFSRUpscaler() {
        if (!m_context && m_retiredContexts.empty()) {
            return;
        }

        /// Вне отправки кадра: внутренние ресурсы контекстов читают кадры в полёте
        m_pKernel->WaitAllFences();

        DestroyContext(m_context);
        m_context = nullptr;

        for (auto&& retired : m_retiredContexts) {
            DestroyContext(retired.context);
        }
        m_retiredContexts.clear();
    }

    bool VulkanFSRUpscaler::EnsureContext(const VulkanUpscalerDispatch& dispatch) {
        uint32_t flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
        if (m_params.depthInverted) {
            flags |= FFX_UPSCALE_ENABLE_DEPTH_INVERTED;
        }
        if (m_params.depthInfinite) {
            flags |= FFX_UPSCALE_ENABLE_DEPTH_INFINITE;
        }

        const VkExtent2D renderSize = { dispatch.color.width, dispatch.color.height };
        const VkExtent2D upscaleSize = { dispatch.output.width, dispatch.output.height };

        const bool isSame = m_contextFlags == flags
            && m_contextMajorVersion == m_params.majorVersion
            && m_contextRenderSize.width == renderSize.width && m_contextRenderSize.height == renderSize.height
            && m_contextUpscaleSize.width == upscaleSize.width && m_contextUpscaleSize.height == upscaleSize.height;

        if (isSame && (m_context || m_hasFailed)) {
            return m_context != nullptr;
        }

        RetireContext();

        m_contextFlags = flags;
        m_contextMajorVersion = m_params.majorVersion;
        m_contextRenderSize = renderSize;
        m_contextUpscaleSize = upscaleSize;
        m_hasFailed = true;

        auto&& functions = FidelityFXLibrary::Instance().GetFunctions();
        if (!FidelityFXLibrary::Instance().IsReady()) {
            return false;
        }

        auto&& pDevice = m_pKernel->GetDevice();

        ffxCreateBackendVKDesc backendDesc = { };
        backendDesc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
        backendDesc.deviceContext.vkDevice = *pDevice;
        backendDesc.deviceContext.vkPhysicalDevice = *pDevice;
        backendDesc.deviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

        ffxCreateContextDescUpscaleVersion versionDesc = { };
        versionDesc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
        versionDesc.header.pNext = &backendDesc.header;
        versionDesc.version = FFX_UPSCALER_VERSION;

        ffxCreateContextDescUpscale createDesc = { };
        createDesc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
        createDesc.header.pNext = &versionDesc.header;
        createDesc.flags = flags;
        createDesc.maxRenderSize = { renderSize.width, renderSize.height };
        createDesc.maxUpscaleSize = { upscaleSize.width, upscaleSize.height };
        createDesc.fpMessage = &OnFidelityFXMessage;

        auto&& query = reinterpret_cast<PfnFfxQuery>(functions.pQuery);
        auto&& createContext = reinterpret_cast<PfnFfxCreateContext>(functions.pCreateContext);

        ffxOverrideVersion overrideDesc = { };
        overrideDesc.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION;
        overrideDesc.header.pNext = &backendDesc.header;

        ffxReturnCode_t result = FFX_API_RETURN_ERROR;
        if (m_params.majorVersion != 0) {
            if (FindVersionId(query, &backendDesc.deviceContext, m_params.majorVersion, overrideDesc.versionId)) {
                versionDesc.header.pNext = &overrideDesc.header;
                result = createContext(&m_context, &createDesc.header, nullptr);
                versionDesc.header.pNext = &backendDesc.header;
                if (result != FFX_API_RETURN_OK) {
                    SR_WARN("VulkanFSRUpscaler::EnsureContext() : FSR {} failed to start (code {}), the newest available version is used", m_params.majorVersion, result);
                    m_context = nullptr;
                }
            }
            else {
                SR_WARN("VulkanFSRUpscaler::EnsureContext() : FSR {} is not available on this device, the newest available version is used", m_params.majorVersion);
            }
        }

        if (!m_context) {
            result = createContext(&m_context, &createDesc.header, nullptr);
        }

        if (result != FFX_API_RETURN_OK) {
            SR_ERROR("VulkanFSRUpscaler::EnsureContext() : failed to create upscaler context! Code: {}", result);
            m_context = nullptr;
            FidelityFXLibrary::Instance().MarkUnsupported("ffxCreateContext failed");
            return false;
        }

        ffxQueryGetProviderVersion versionQuery = { };
        versionQuery.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
        if (query(&m_context, &versionQuery.header) == FFX_API_RETURN_OK && versionQuery.versionName) {
            FidelityFXLibrary::Instance().SetActiveVersionName(versionQuery.versionName);
            SR_INFO("VulkanFSRUpscaler::EnsureContext() : {} ({}x{} -> {}x{}), depth {}x{} format {}, motion vectors {}x{} format {}, color format {}",
                versionQuery.versionName, renderSize.width, renderSize.height, upscaleSize.width, upscaleSize.height,
                dispatch.depth.width, dispatch.depth.height, static_cast<int32_t>(dispatch.depth.format),
                dispatch.motionVectors.width, dispatch.motionVectors.height, static_cast<int32_t>(dispatch.motionVectors.format),
                static_cast<int32_t>(dispatch.color.format));
        }

        m_hasFailed = false;
        return true;
    }

    void VulkanFSRUpscaler::RetireContext() {
        if (!m_context) {
            return;
        }

        RetiredContext retired;
        retired.context = m_context;
        retired.framesLeft = m_pKernel->GetCountBuildIterations() + m_pKernel->GetMaxFramesInFlight() + 1;
        m_retiredContexts.emplace_back(retired);

        m_context = nullptr;
    }

    void VulkanFSRUpscaler::UpdateRetiredContexts() {
        for (uint32_t i = 0; i < static_cast<uint32_t>(m_retiredContexts.size()); ) {
            auto&& retired = m_retiredContexts[i];
            if (retired.framesLeft > 0) {
                --retired.framesLeft;
                ++i;
                continue;
            }

            DestroyContext(retired.context);
            m_retiredContexts.erase(m_retiredContexts.begin() + i);
        }
    }

    void VulkanFSRUpscaler::DestroyContext(void* context) {
        if (!context) {
            return;
        }

        auto&& destroyContext = reinterpret_cast<PfnFfxDestroyContext>(FidelityFXLibrary::Instance().GetFunctions().pDestroyContext);
        destroyContext(&context, nullptr);
    }

    bool VulkanFSRUpscaler::Record(VkCommandBuffer cmd, const VulkanUpscalerDispatch& dispatch) {
        SR_TRACY_ZONE;

        UpdateRetiredContexts();

        if (!EnsureContext(dispatch)) {
            return false;
        }

        VkMemoryBarrier inputBarrier = { };
        inputBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        inputBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        inputBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &inputBarrier, 0, nullptr, 0, nullptr);

        /// Глубина читается компьютом только в SHADER_READ_ONLY
        const bool transitionDepth = dispatch.depth.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        if (transitionDepth) {
            TransitionImage(cmd, dispatch.depth, dispatch.depth.layout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, 0,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        }

        ffxDispatchDescUpscale dispatchDesc = { };
        dispatchDesc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
        dispatchDesc.commandList = cmd;
        dispatchDesc.color = GetFidelityFXResource(dispatch.color, FFX_API_RESOURCE_USAGE_READ_ONLY);
        dispatchDesc.depth = GetFidelityFXResource(dispatch.depth, FFX_API_RESOURCE_USAGE_READ_ONLY);
        dispatchDesc.motionVectors = GetFidelityFXResource(dispatch.motionVectors, FFX_API_RESOURCE_USAGE_READ_ONLY);
        dispatchDesc.output = GetFidelityFXResource(dispatch.output, FFX_API_RESOURCE_USAGE_UAV);
        /// Пиксели входа в осях экрана (y вниз), знак - как у сдвига проекции: с другим FSR 4 не сходится
        dispatchDesc.jitterOffset = {
            m_params.jitterNDC.x * 0.5f * static_cast<float_t>(dispatch.color.width),
            m_params.jitterNDC.y * 0.5f * static_cast<float_t>(dispatch.color.height)
        };
        dispatchDesc.motionVectorScale = { static_cast<float_t>(dispatch.color.width), static_cast<float_t>(dispatch.color.height) };
        dispatchDesc.renderSize = { dispatch.color.width, dispatch.color.height };
        dispatchDesc.upscaleSize = { dispatch.output.width, dispatch.output.height };
        dispatchDesc.enableSharpening = m_params.sharpness > 0.f;
        dispatchDesc.sharpness = SR_CLAMP(m_params.sharpness, 0.f, 1.f);
        dispatchDesc.frameTimeDelta = m_params.frameTimeDeltaMs;
        dispatchDesc.preExposure = 1.f;
        dispatchDesc.reset = m_params.reset;
        dispatchDesc.cameraNear = m_params.cameraNear;
        dispatchDesc.cameraFar = m_params.cameraFar;
        dispatchDesc.cameraFovAngleVertical = m_params.verticalFovRadians;
        dispatchDesc.viewSpaceToMetersFactor = 1.f;

        auto&& dispatchFunction = reinterpret_cast<PfnFfxDispatch>(FidelityFXLibrary::Instance().GetFunctions().pDispatch);
        const ffxReturnCode_t result = dispatchFunction(&m_context, &dispatchDesc.header);
        if (result != FFX_API_RETURN_OK) {
            SR_ERROR("VulkanFSRUpscaler::Record() : dispatch failed! Code: {}", result);
            FidelityFXLibrary::Instance().MarkUnsupported("ffxDispatch failed");
        }

        if (transitionDepth) {
            TransitionImage(cmd, dispatch.depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, dispatch.depth.layout,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT);
        }

        VkMemoryBarrier outputBarrier = { };
        outputBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        outputBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        outputBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0, 1, &outputBarrier, 0, nullptr, 0, nullptr);

        return result == FFX_API_RETURN_OK;
    }
}

#endif
