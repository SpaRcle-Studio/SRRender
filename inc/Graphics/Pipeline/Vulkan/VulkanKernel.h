//
// Created by Monika on 16.09.2023.
//

#ifndef SR_ENGINE_GRAPHICS_VULKAN_KERNEL_H
#define SR_ENGINE_GRAPHICS_VULKAN_KERNEL_H

#include <Graphics/macros.h>

#include <EvoVulkan/VulkanKernel.h>

#include <Utils/Types/RefObject.h>

namespace SR_GRAPH_NS {
    class Pipeline;

    class VulkanKernel : public EvoVulkan::Core::VulkanKernel {
        using Super = EvoVulkan::Core::VulkanKernel;
        using PipelinePtr = SR_HTYPES_NS::Ref<Pipeline>;
    public:
        explicit VulkanKernel(PipelinePtr pPipeline);
        ~VulkanKernel() override = default;

    public:
        bool OnResize() override;
        SR_NODISCARD bool HasAcquiredImage() const { return m_hasAcquiredImage; }
    #ifdef SR_ANDROID
        bool ChangeAndroidSurface(void* window);
        bool ReCreate(EvoVulkan::Core::FrameResult reason) override;
    #endif

        void PollWindowEvents() override;

        SR_NODISCARD bool IsWindowValid() const override;
        SR_NODISCARD bool IsRayTracingRequired() const noexcept override;

        bool BuildCmdBuffers() override {
            return true;
        }

        bool OnComplete() override {
            return true;
        }

        void SetGUIEnabled(bool enabled) override;

        bool Destroy() override {
            return EvoVulkan::Core::VulkanKernel::Destroy();
        }

        /// Потерянное устройство не восстанавливается, а дальнейшие отправки мешают драйверу вернуть GPU системе
        void TerminateIfDeviceLost() const;

    private:
        SR_NODISCARD bool SurfaceIsAvailable() const;

    private:
        void WaitFences() override;
        void WaitAllFences() override;
        void WaitDeviceIdle() override;

        EvoVulkan::Core::RenderResult Render() override;
        EvoVulkan::Core::FrameResult PrepareFrame() override;
        EvoVulkan::Core::FrameResult SubmitFrame() override;
        EvoVulkan::Core::FrameResult QueuePresent() override;
        EvoVulkan::Core::FrameResult WaitIdle() override;

    private:
        bool m_isSwapchainSuboptimal = false;
        bool m_hasAcquiredImage = false;
        PipelinePtr m_pipeline;

    };
}

#endif //SR_ENGINE_GRAPHICS_VULKAN_KERNEL_H
