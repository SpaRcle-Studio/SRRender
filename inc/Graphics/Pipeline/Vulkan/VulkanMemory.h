//
// Created by Nikita on 27.05.2021.
//

#ifndef SR_ENGINE_GRAPHICS_VULKAN_MEMORY_H
#define SR_ENGINE_GRAPHICS_VULKAN_MEMORY_H

#include <Graphics/Pipeline/TextureHelper.h>
#include <Graphics/Pipeline/Vulkan/DynamicTextureDescriptorSet.h>

#include <Utils/Common/NonCopyable.h>
#include <Utils/Types/Function.h>
#include <Utils/Types/ObjectPool.h>
#include <Utils/Types/Vector.h>

#include <EvoVulkan/Complexes/Framebuffer.h>
#include <EvoVulkan/VulkanKernel.h>
#include <EvoVulkan/Complexes/Shader.h>
#include <EvoVulkan/Types/Texture.h>
#include <EvoVulkan/DescriptorManager.h>
#include <EvoVulkan/Types/DescriptorSet.h>

namespace SR_GRAPH_NS::VulkanTools {
    struct VulkanFrameBufferAllocInfo {
        int32_t FBO = SR_ID_INVALID;
        uint8_t frame = 0;
        uint8_t maxFrames = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        DepthLayer* pDepth = nullptr;
        uint8_t sampleCount = 0;
        uint32_t layersCount = 0;
        uint32_t arrayLayersCount = 0;
        SR_UTILS_NS::Vector<int32_t> oldColorAttachments;
        SR_UTILS_NS::Vector<VkFormat> inputColorAttachments;
        SR_UTILS_NS::Vector<int32_t>* pOutputColorAttachments = nullptr;
        EvoVulkan::Complexes::FrameBufferFeatures features;
    };

    class MemoryManager : SR_UTILS_NS::NonCopyable {
    private:
        MemoryManager() = default;
        ~MemoryManager() override = default;

    private:
        bool Initialize(EvoVulkan::Core::VulkanKernel* kernel);

        SR_NODISCARD VkFormat GetDepthFormat(const DepthLayer& depthLayer) const;

    public:
        static MemoryManager* Create(EvoVulkan::Core::VulkanKernel* kernel) {
            SR_TRACY_ZONE;

            auto&& pMemory = new MemoryManager();

            if (!pMemory->Initialize(kernel)) {
                SR_ERROR("MemoryManager::Create() : failed to initialize memory!");
                pMemory->Free();
                return nullptr;
            }

            return pMemory;
        }
        void Free();

    public:
        SR_NODISCARD bool FreeDescriptorSet(uint32_t id);

        SR_NODISCARD bool FreeShaderProgram(uint32_t id);

        SR_NODISCARD bool FreeVBO(uint32_t id);
        SR_NODISCARD bool FreeUBO(uint32_t id);
        SR_NODISCARD bool FreeIBO(uint32_t id);
        SR_NODISCARD bool FreeFBO(uint32_t id);
        SR_NODISCARD bool FreeSSBO(uint32_t id);

        SR_NODISCARD bool FreeTexture(uint32_t id);

    public:
        SR_NODISCARD int32_t AllocateDescriptorSet(uint32_t shaderProgram, const SR_UTILS_NS::Vector<VkDescriptorType>& types);

        SR_NODISCARD int32_t AllocateShaderProgram(EvoVulkan::Types::RenderPass renderPass);

        SR_NODISCARD int32_t AllocateVBO(int32_t VBO, uint64_t size, const void* pData);
        SR_NODISCARD int32_t AllocateUBO(uint32_t UBOSize);
        SR_NODISCARD int32_t AllocateIBO(uint32_t buffSize, const void* data);
        SR_NODISCARD bool UpdateVBO(uint32_t id, const void* pData, uint64_t size);
        SR_NODISCARD bool WriteVBO(uint32_t id, const void* pData, uint64_t size, uint64_t offset);
        SR_NODISCARD bool UpdateIBO(uint32_t id, const void* pData, uint64_t size);

        /// Вызывается раз в кадр после отправки: удаляет буферы, которые GPU больше не может читать
        void OnFrameEnd();
        SR_NODISCARD int32_t AllocateSSBO(uint32_t size, SSBOUsage usage);

        SR_NODISCARD bool ReAllocateFBO(const VulkanFrameBufferAllocInfo& info);

        SR_NODISCARD int32_t AllocateFBO(const VulkanFrameBufferAllocInfo& info);

        SR_NODISCARD int32_t AllocateTexture(
            SRTextureCreateInfo createInfo,
            VkFormat format,
            VkSamplerAddressMode addressMode,
            VkFilter filter);

        SR_NODISCARD int32_t AllocateTextureClone(int32_t noneTexture);

        SR_NODISCARD int32_t AllocateTexture(
                std::array<const uint8_t*, 6> pixels,
                uint32_t w,
                uint32_t h,
                VkFormat format,
                VkFilter filter,
                uint8_t mipLevels,
                bool cpuUsage);

        SR_NODISCARD const EvoVulkan::Types::Texture* GetTexture(uint32_t id) const { return m_texturePool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Types::VmaBuffer* GetVBO(uint32_t id) const { return m_vboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Types::VmaBuffer* GetUBO(uint32_t id) const { return m_uboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Types::VmaBuffer* GetIBO(uint32_t id) const { return m_iboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Types::VmaBuffer* GetSSBO(uint32_t id) const { return m_ssboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Complexes::FrameBuffer* GetFBO(uint32_t id) const { return m_fboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Complexes::Shader* GetShaderProgram(uint32_t id) const { return m_shaderProgramPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD const EvoVulkan::Types::DescriptorSet& GetDescriptorSet(uint32_t id) const { return m_descriptorSetPool.At(static_cast<int32_t>(id)); }

        SR_NODISCARD EvoVulkan::Types::Texture* GetTexture(uint32_t id) { return m_texturePool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* GetVBO(uint32_t id) { return m_vboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* GetUBO(uint32_t id) { return m_uboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* GetIBO(uint32_t id) { return m_iboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* GetSSBO(uint32_t id) { return m_ssboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Complexes::FrameBuffer* GetFBO(uint32_t id) { return m_fboPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Complexes::Shader* GetShaderProgram(uint32_t id) { return m_shaderProgramPool.At(static_cast<int32_t>(id)); }
        SR_NODISCARD EvoVulkan::Types::DescriptorSet& GetDescriptorSet(uint32_t id) { return m_descriptorSetPool.At(static_cast<int32_t>(id)); }

        SR_NODISCARD bool IsTextureValid(uint32_t id) const { return m_texturePool.IsAlive(id); }

        void ForEachFBO(const SR_HTYPES_NS::Function<void(int32_t, EvoVulkan::Complexes::FrameBuffer*)>& func) const {
            m_fboPool.ForEach(func);
        }

        void ForEachShader(const SR_HTYPES_NS::Function<void(int32_t, EvoVulkan::Complexes::Shader*)>& func) const {
            m_shaderProgramPool.ForEach(func);
        }

        SR_NODISCARD uint32_t GetDescriptorSetsCount() const { return m_descriptorSetPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetShaderProgramsCount() const { return m_shaderProgramPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetVBOsCount() const { return m_vboPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetUBOsCount() const { return m_uboPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetIBOsCount() const { return m_iboPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetSSBOsCount() const { return m_ssboPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetFBOsCount() const { return m_fboPool.GetAliveCount(); }
        SR_NODISCARD uint32_t GetTexturesCount() const { return m_texturePool.GetAliveCount(); }

    private:
        EvoVulkan::Core::DescriptorManager* m_descriptorManager = nullptr;
        EvoVulkan::Types::Device* m_device = nullptr;
        EvoVulkan::Memory::Allocator* m_allocator = nullptr;
        EvoVulkan::Memory::UploadQueue* m_pUploadQueue = nullptr;

        SR_HTYPES_NS::ObjectPool<EvoVulkan::Types::DescriptorSet, int32_t> m_descriptorSetPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Complexes::Shader*, int32_t> m_shaderProgramPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Types::VmaBuffer*, int32_t> m_vboPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Types::VmaBuffer*, int32_t> m_uboPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Types::VmaBuffer*, int32_t> m_iboPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Types::VmaBuffer*, int32_t> m_ssboPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Complexes::FrameBuffer*, int32_t> m_fboPool;
        SR_HTYPES_NS::ObjectPool<EvoVulkan::Types::Texture*, int32_t> m_texturePool;

    private:
        /// Буфер может читать кадр в полёте или закешированный командный буфер другого изображения свапчейна.
        /// Вместо ожидания GPU (WaitAllFences) он удаляется через несколько кадров
        void RetireBuffer(EvoVulkan::Types::VmaBuffer* pBuffer, bool isReusable = false);
        void RetireTexture(EvoVulkan::Types::Texture* pTexture);
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* CreateMappedBuffer(VkBufferUsageFlags usage, VmaMemoryUsage memoryUsage, uint64_t size, const void* pData);
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* ReplaceBuffer(EvoVulkan::Types::VmaBuffer* pBuffer, const void* pData, uint64_t size);
        SR_NODISCARD EvoVulkan::Types::VmaBuffer* TakeReusableBuffer(const EvoVulkan::Types::VmaBuffer* pBuffer);

        SR_NODISCARD uint64_t GetRetireFrame() const;

        struct RetiredBuffer {
            EvoVulkan::Types::VmaBuffer* pBuffer = nullptr;
            uint64_t freeFrame = 0;
            bool isReusable = false;
        };

        struct ReusableBuffer {
            EvoVulkan::Types::VmaBuffer* pBuffer = nullptr;
            uint64_t expireFrame = 0;
        };

        struct RetiredDescriptorSet {
            EvoVulkan::Types::DescriptorSet descriptorSet;
            uint64_t freeFrame = 0;
        };

        struct RetiredTexture {
            EvoVulkan::Types::Texture* pTexture = nullptr;
            uint64_t freeFrame = 0;
        };

        SR_UTILS_NS::Vector<RetiredBuffer> m_retiredBuffers;
        /// Освободившиеся после ReplaceBuffer буферы, которые GPU уже не читает: следующая замена буфера той же ёмкости
        /// берёт их вместо создания нового
        SR_UTILS_NS::Vector<ReusableBuffer> m_reusableBuffers;
        /// Как и буферы: сет может быть привязан в кадре в полёте или закешированном командном буфере
        SR_UTILS_NS::Vector<RetiredDescriptorSet> m_retiredDescriptorSets;
        SR_UTILS_NS::Vector<RetiredTexture> m_retiredTextures;
        uint64_t m_frame = 0;

    private:
        bool m_isInit = false;
        EvoVulkan::Core::VulkanKernel* m_kernel = nullptr;

    };
}

#endif //SR_ENGINE_GRAPHICS_VULKAN_MEMORY_H
