//
// Created by Monika on 22.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_PIPELINE_VULKAN_FSR_UPSCALER_H
#define SR_ENGINE_GRAPHICS_PIPELINE_VULKAN_FSR_UPSCALER_H

#include <Graphics/Pipeline/Upscaler.h>

#include <Utils/Common/NonCopyable.h>

#include <EvoVulkan/VulkanKernel.h>

namespace SR_GRAPH_NS {
    struct VulkanUpscalerImage {
        VkImage image = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImageUsageFlags usage = 0;
        VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        uint32_t width = 0;
        uint32_t height = 0;
    };

    struct VulkanUpscalerDispatch {
        VulkanUpscalerImage color;
        VulkanUpscalerImage depth;
        VulkanUpscalerImage motionVectors;
        VulkanUpscalerImage output;
    };

    /// Контекст AMD FSR (ffx-api) одного прохода. Команды пишутся заново каждый кадр: FSR кладёт константы и
    /// дескрипторы кадра в кольцевые буферы при записи, повтор старого буфера читал бы чужие данные.
    class VulkanFSRUpscaler : public SR_UTILS_NS::NonCopyable {
    public:
        explicit VulkanFSRUpscaler(EvoVulkan::Core::VulkanKernel* pKernel);
        ~VulkanFSRUpscaler() override;

    public:
        void SetFrameParams(const UpscalerFrameParams& params) { m_params = params; }

        /// false - контекст не создан, команды не записаны
        bool Record(VkCommandBuffer cmd, const VulkanUpscalerDispatch& dispatch);

    private:
        struct RetiredContext {
            void* context = nullptr;
            uint32_t framesLeft = 0;
        };

    private:
        bool EnsureContext(const VulkanUpscalerDispatch& dispatch);
        /// Record идёт между сбросом фенса кадра и отправкой: ждать GPU там нельзя, старый контекст удаляется через кадры
        void RetireContext();
        void UpdateRetiredContexts();
        void DestroyContext(void* context);

    private:
        EvoVulkan::Core::VulkanKernel* m_pKernel = nullptr;

        SR_UTILS_NS::Vector<RetiredContext> m_retiredContexts;
        void* m_context = nullptr;
        bool m_hasFailed = false;
        uint32_t m_contextFlags = 0;
        uint8_t m_contextMajorVersion = 0;
        VkExtent2D m_contextRenderSize = { };
        VkExtent2D m_contextUpscaleSize = { };

        UpscalerFrameParams m_params;

    };
}

#endif //SR_ENGINE_GRAPHICS_PIPELINE_VULKAN_FSR_UPSCALER_H
