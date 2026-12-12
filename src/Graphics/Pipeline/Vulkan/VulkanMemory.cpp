//
// Created by Nikita on 15.06.2021.
//

#include <Graphics/Pipeline/Vulkan/VulkanMemory.h>
#include <Graphics/Pipeline/PipelineType.h>
#include <Graphics/Pipeline/Vulkan/AbstractCasts.h>

#include <EvoVulkan/Types/VmaBuffer.h>

namespace SR_GRAPH_NS::VulkanTools {
    int32_t SR_GRAPH_NS::VulkanTools::MemoryManager::AllocateFBO(const VulkanFrameBufferAllocInfo& info) {
        SR_TRACY_ZONE;
        if (info.inputColorAttachments.size() != info.pOutputColorAttachments->size()) {
            SR_WARN("MemoryManager::AllocateFBO() : input colors not equal output colors count! Something went wrong...");
        }

        info.pOutputColorAttachments->clear();

        VkImageAspectFlags vkImageAspect = VulkanTools::AbstractImageAspectToVkAspect(info.pDepth->aspect);
        VkFormat vkDepthFormat = m_device->GetDepthFormat();

        if (info.pDepth->format != ImageFormat::Auto) {
            vkDepthFormat = VulkanTools::AbstractTextureFormatToVkFormat(info.pDepth->format);
        }

        static std::vector<VkFormat> formats;
        formats.clear();
        formats.reserve(info.inputColorAttachments.size());
        for (auto&& format : info.inputColorAttachments) {
            formats.emplace_back(format);
        }

        auto&& pFBO = EvoVulkan::Complexes::FrameBuffer::Create(
            m_kernel->GetDevice(),
            m_kernel->GetAllocator(),
            m_kernel->GetDescriptorManager(),
            m_kernel->GetSwapchain(),
            m_kernel->GetCmdPool(),
            m_kernel->GetFrameCmdPools(),
            info.features,
            formats,
            info.width, info.height,
            info.layersCount,
            info.arrayLayersCount,
            1.f /** scale */,
            info.sampleCount,
            vkImageAspect,
            vkDepthFormat
        );

        if (!pFBO) {
            SR_ERROR("MemoryManager::AllocateFBO() : failed to create Evo Vulkan frame buffer object!");
            return SR_ID_INVALID;
        }

        for (auto&& pTexture : pFBO->AllocateResolveTextureReferences()) {
            info.pOutputColorAttachments->emplace_back(m_texturePool.Add(pTexture));
        }

        if (info.pDepth->format != ImageFormat::None && info.pDepth->aspect != ImageAspect::None) {
            if (auto&& depthTexture = pFBO->AllocateDepthTextureReference(-1)) {
                info.pDepth->texture.resize(info.maxFrames);
                info.pDepth->texture[info.frame] = m_texturePool.Add(depthTexture);
            }
        }

        auto&& depthTextures = pFBO->AllocateDepthTextureReferences();
        info.pDepth->subLayers.resize(depthTextures.size());
        for (uint32_t i = 0; i < info.pDepth->subLayers.size(); ++i) {
            info.pDepth->subLayers[i].resize(info.maxFrames, SR_ID_INVALID);
            info.pDepth->subLayers[i][info.frame] = m_texturePool.Add(depthTextures[i]);
        }

        return m_fboPool.Add(pFBO);
    }

    bool SR_GRAPH_NS::VulkanTools::MemoryManager::ReAllocateFBO(const VulkanFrameBufferAllocInfo& info) {
        SR_TRACY_ZONE;

        auto&& vkImageAspect = VulkanTools::AbstractImageAspectToVkAspect(info.pDepth->aspect);

        auto&& pFBO = m_fboPool.At(info.FBO);
        SRAssert(pFBO);

        pFBO->SetSampleCount(info.sampleCount);
        pFBO->SetLayersCount(info.layersCount);
        pFBO->SetArrayLayersCount(info.arrayLayersCount);
        pFBO->SetDepthAspect(vkImageAspect);
        pFBO->SetFeatures(info.features);

        if (!pFBO->ReCreate(info.width, info.height)) {
            SR_ERROR("MemoryManager::ReAllocateFBO() : failed to re-create frame buffer object!");
            return false;
        }

        /// Texture attachments

        //auto&& textures = pFBO->AllocateColorTextureReferences();
        //if (textures.size() != info.oldColorAttachments.size()) {
        //    SR_ERROR("MemoryManager::ReAllocateFBO() : incorrect old color attachments!");
        //    return false;
        //}

        auto&& textures = pFBO->AllocateResolveTextureReferences();
        if (textures.size() != info.oldColorAttachments.size()) {
            SR_ERROR("MemoryManager::ReAllocateFBO() : incorrect old color attachments!");
            return false;
        }

        for (uint32_t i = 0; i < textures.size(); ++i) {
            EvoVulkan::Types::Texture*& pTextureRef = m_texturePool.At(info.oldColorAttachments[i]);
            delete pTextureRef;
            pTextureRef = textures[i];
        }

        /// Depth attachments

        auto depthTextures = pFBO->AllocateDepthTextureReferences();
        if (depthTextures.size() != info.pDepth->subLayers.size()) {
            SR_ERROR("MemoryManager::ReAllocateFBO() : incorrect old depth attachments!");
            return false;
        }

        for (uint32_t i = 0; i < depthTextures.size(); ++i) {
            if (info.pDepth->subLayers[i][info.frame] == SR_ID_INVALID) {
                continue;
            }
            EvoVulkan::Types::Texture*& pTextureRef = m_texturePool.At(info.pDepth->subLayers[i][info.frame]);
            delete pTextureRef;
            pTextureRef = depthTextures[i];
        }

        /// Depth attachment

        if (info.frame < info.pDepth->texture.size() && info.pDepth->texture[info.frame] != SR_ID_INVALID) {
            EvoVulkan::Types::Texture*& pTextureRef = m_texturePool.At(info.pDepth->texture[info.frame]);
            delete pTextureRef;
            pTextureRef = pFBO->AllocateDepthTextureReference(-1);
        }

        return true;
    }

    bool SR_GRAPH_NS::VulkanTools::MemoryManager::FreeDescriptorSet(uint32_t id) {
        auto&& descriptorSet = m_descriptorSetPool.RemoveByIndex(static_cast<int32_t>(id));
        if (!descriptorSet.Valid()) {
            SR_ERROR("MemoryManager::FreeDescriptorSet() : invalid descriptor set!");
            return false;
        }
        m_retiredDescriptorSets.emplace_back(RetiredDescriptorSet { .descriptorSet = descriptorSet, .freeFrame = GetRetireFrame() });
        return true;
    }

    bool MemoryManager::FreeSSBO(uint32_t id) {
        delete m_ssboPool.RemoveByIndex(static_cast<int32_t>(id));
        return true;
    }

    bool MemoryManager::FreeVBO(uint32_t id) {
        RetireBuffer(m_vboPool.RemoveByIndex(static_cast<int32_t>(id)));
        return true;
    }

    bool MemoryManager::FreeUBO(uint32_t id) {
        RetireBuffer(m_uboPool.RemoveByIndex(static_cast<int32_t>(id)));
        return true;
    }

    bool MemoryManager::FreeIBO(uint32_t id) {
        RetireBuffer(m_iboPool.RemoveByIndex(static_cast<int32_t>(id)));
        return true;
    }

    bool MemoryManager::FreeFBO(uint32_t id) {
        delete m_fboPool.RemoveByIndex(static_cast<int32_t>(id));
        return true;
    }

    bool MemoryManager::FreeShaderProgram(uint32_t id) {
        delete m_shaderProgramPool.RemoveByIndex(static_cast<int32_t>(id));
        return true;
    }

    bool MemoryManager::FreeTexture(uint32_t id) {
        delete m_texturePool.RemoveByIndex(static_cast<int32_t>(id));
        return true;
    }

    int32_t MemoryManager::AllocateUBO(uint32_t UBOSize) {
        SR_TRACY_ZONE;

        /// UBO объектов пишутся каждый кадр: map/unmap на каждую запись — вызовы драйвера на объект
        auto&& pBuffer = EvoVulkan::Types::VmaBuffer::Create(
            m_kernel->GetAllocator(),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VMA_MEMORY_USAGE_CPU_TO_GPU,
            UBOSize,
            VK_SHARING_MODE_EXCLUSIVE,
            0,
            VMA_ALLOCATION_CREATE_MAPPED_BIT
        );

        if (!pBuffer) {
            SR_ERROR("MemoryManager::AllocateUBO() : failed to create uniform buffer object!");
            return SR_ID_INVALID;
        }

        return m_uboPool.Add(pBuffer);
    }

    int32_t MemoryManager::AllocateDescriptorSet(uint32_t shaderProgram, const std::vector<uint64_t>& types) {
        SR_TRACY_ZONE;

        auto&& pShaderProgram = m_shaderProgramPool.At(static_cast<int32_t>(shaderProgram));
        auto&& pLayout = pShaderProgram->GetDescriptorSetLayout();
        auto&& pDescriptorSet = m_descriptorManager->AllocateDescriptorSet(pLayout, types);

        if (!pDescriptorSet) {
            SR_ERROR("MemoryManager::AllocateDescriptorSet() : failed to allocate descriptor set!");
            return SR_ID_INVALID;
        }

        return m_descriptorSetPool.Add(pDescriptorSet);
    }

    int32_t MemoryManager::AllocateVBO(int32_t VBO, uint64_t size, const void* pData) {
        SR_TRACY_ZONE;

        if (VBO != SR_ID_INVALID) {
            auto&& pVBO = m_vboPool.At(VBO);
            if (pVBO && pVBO->GetSize() == size) {
                pVBO->CopyToDevice(pData, size, true);
                return VBO;
            }
        }

        VkBufferUsageFlags bufferUsageFlagBits = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
        if (m_kernel->GetDevice()->IsRayTracingSupported()) {
            bufferUsageFlagBits |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        }

        auto&& pVBO = EvoVulkan::Types::VmaBuffer::Create(
            m_kernel->GetAllocator(),
            bufferUsageFlagBits,
            VMA_MEMORY_USAGE_CPU_TO_GPU,
            size, pData
        );

        if (!pVBO) {
            SR_ERROR("MemoryManager::AllocateVBO() : failed to create vertex buffer object!");
            return SR_ID_INVALID;
        }

        if (VBO != SR_ID_INVALID) {
            /// Без ожидания GPU: старый буфер удаляется отложенно, ID остаётся тем же
            RetireBuffer(m_vboPool.At(VBO));
            m_vboPool.At(VBO) = pVBO;
            return VBO;
        }

        return m_vboPool.Add(pVBO);
    }

    void MemoryManager::RetireBuffer(EvoVulkan::Types::VmaBuffer* pBuffer, bool isReusable) {
        if (!pBuffer) {
            return;
        }

        m_retiredBuffers.emplace_back(RetiredBuffer { .pBuffer = pBuffer, .freeFrame = GetRetireFrame(), .isReusable = isReusable });
    }

    EvoVulkan::Types::VmaBuffer* MemoryManager::TakeReusableBuffer(const EvoVulkan::Types::VmaBuffer* pBuffer) {
        for (uint64_t i = 0; i < m_reusableBuffers.size(); ++i) {
            EvoVulkan::Types::VmaBuffer* pCandidate = m_reusableBuffers[i].pBuffer;
            if (pCandidate->GetSize() != pBuffer->GetSize() || pCandidate->GetUsage() != pBuffer->GetUsage() ||
                pCandidate->GetMemoryUsage() != pBuffer->GetMemoryUsage()
            ) {
                continue;
            }

            m_reusableBuffers[i] = m_reusableBuffers.back();
            m_reusableBuffers.pop_back();
            return pCandidate;
        }

        return nullptr;
    }

    uint64_t MemoryManager::GetRetireFrame() const {
        /// Кадры в полёте + закешированные командные буферы всех изображений свапчейна (пересобираются после SetDirty)
        const uint64_t delay = static_cast<uint64_t>(m_kernel->GetSwapchainImagesCount()) + m_kernel->GetMaxFramesInFlight() + 1;
        return m_frame + delay;
    }

    void MemoryManager::OnFrameEnd() {
        ++m_frame;

        if (m_retiredBuffers.empty() && m_retiredDescriptorSets.empty() && m_reusableBuffers.empty()) {
            return;
        }

        SR_TRACY_ZONE;

        /// Буфер, который за это число кадров не понадобился для замены, удаляется
        constexpr uint64_t reuseFrames = 120;

        for (uint64_t i = 0; i < m_reusableBuffers.size();) {
            if (m_reusableBuffers[i].expireFrame > m_frame) {
                ++i;
                continue;
            }
            delete m_reusableBuffers[i].pBuffer;
            m_reusableBuffers[i] = m_reusableBuffers.back();
            m_reusableBuffers.pop_back();
        }

        for (uint64_t i = 0; i < m_retiredBuffers.size();) {
            if (m_retiredBuffers[i].freeFrame > m_frame) {
                ++i;
                continue;
            }
            if (m_retiredBuffers[i].isReusable) {
                m_reusableBuffers.emplace_back(ReusableBuffer { .pBuffer = m_retiredBuffers[i].pBuffer, .expireFrame = m_frame + reuseFrames });
            }
            else {
                delete m_retiredBuffers[i].pBuffer;
            }
            m_retiredBuffers[i] = m_retiredBuffers.back();
            m_retiredBuffers.pop_back();
        }

        for (uint64_t i = 0; i < m_retiredDescriptorSets.size();) {
            if (m_retiredDescriptorSets[i].freeFrame > m_frame) {
                ++i;
                continue;
            }
            if (!m_descriptorManager->FreeDescriptorSet(&m_retiredDescriptorSets[i].descriptorSet)) {
                SR_ERROR("MemoryManager::OnFrameEnd() : failed to free descriptor set!");
            }
            m_retiredDescriptorSets[i] = m_retiredDescriptorSets.back();
            m_retiredDescriptorSets.pop_back();
        }
    }

    EvoVulkan::Types::VmaBuffer* MemoryManager::ReplaceBuffer(EvoVulkan::Types::VmaBuffer* pBuffer, const void* pData, uint64_t size) {
        SR_TRACY_ZONE;

        if (!pBuffer || !pData || size == 0 || pBuffer->GetSize() < size) {
            return nullptr;
        }

        /// Писать в старый буфер нельзя - его может читать GPU. Новый буфер той же ёмкости, старый удаляется отложенно.
        /// ID в пуле не меняется, поэтому меш не перерегистрируется
        auto&& pNewBuffer = TakeReusableBuffer(pBuffer);
        if (!pNewBuffer) {
            pNewBuffer = EvoVulkan::Types::VmaBuffer::Create(
                m_kernel->GetAllocator(),
                pBuffer->GetUsage(),
                pBuffer->GetMemoryUsage(),
                pBuffer->GetSize(),
                nullptr
            );
        }

        if (!pNewBuffer) {
            return nullptr;
        }

        pNewBuffer->CopyToDevice(pData, size, true);
        pNewBuffer->SetDebugInfo(pBuffer->GetDebugInfo());

        RetireBuffer(pBuffer, true);

        return pNewBuffer;
    }

    bool MemoryManager::UpdateVBO(uint32_t id, const void* pData, uint64_t size) {
        auto&& pBuffer = m_vboPool.At(static_cast<int32_t>(id));
        if (auto&& pNewBuffer = ReplaceBuffer(pBuffer, pData, size)) {
            pBuffer = pNewBuffer;
            return true;
        }
        return false;
    }

    bool MemoryManager::WriteVBO(uint32_t id, const void* pData, uint64_t size, uint64_t offset) {
        auto&& pBuffer = m_vboPool.At(static_cast<int32_t>(id));
        if (!pBuffer || !pData || size == 0 || pBuffer->GetSize() < offset + size) {
            return false;
        }

        if (offset == 0) {
            pBuffer->CopyToDevice(pData, size, true);
            return true;
        }

        auto&& pMapped = static_cast<uint8_t*>(pBuffer->MapData());
        if (!pMapped) {
            return false;
        }

        memcpy(pMapped + offset, pData, size);
        pBuffer->Flush(offset, size);
        pBuffer->Unmap();
        return true;
    }

    bool MemoryManager::UpdateIBO(uint32_t id, const void* pData, uint64_t size) {
        auto&& pBuffer = m_iboPool.At(static_cast<int32_t>(id));
        if (auto&& pNewBuffer = ReplaceBuffer(pBuffer, pData, size)) {
            pBuffer = pNewBuffer;
            return true;
        }
        return false;
    }

    int32_t MemoryManager::AllocateIBO(uint32_t buffSize, const void *data)  {
        SR_TRACY_ZONE;

        VkBufferUsageFlags bufferUsageFlagBits = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;

        if (m_kernel->GetDevice()->IsRayTracingSupported()) {
            bufferUsageFlagBits |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        }

        auto&& pIBO = EvoVulkan::Types::VmaBuffer::Create(
            m_kernel->GetAllocator(),
            bufferUsageFlagBits,
            VMA_MEMORY_USAGE_CPU_TO_GPU,
            buffSize, data
        );

        if (!pIBO) {
            SR_ERROR("MemoryManager::AllocateIBO() : failed to create index buffer object!");
            return SR_ID_INVALID;
        }

        EvoVulkan::Types::VmaBufferDebugInfo debugInfo;
        debugInfo.itemCount = buffSize / sizeof(uint32_t);
        debugInfo.itemSize = sizeof(uint32_t);
        pIBO->SetDebugInfo(debugInfo);

        return m_iboPool.Add(pIBO);
    }

    int32_t MemoryManager::AllocateShaderProgram(EvoVulkan::Types::RenderPass renderPass)  {
        SR_TRACY_ZONE;

        auto&& pShaderProgram = new EvoVulkan::Complexes::Shader(
            m_kernel->GetDevice(),
            renderPass,
            m_kernel->GetPipelineCache()
        );

        if (!pShaderProgram) {
            SR_ERROR("MemoryManager::AllocateShaderProgram() : failed to create shader program!");
            return SR_ID_INVALID;
        }

        return m_shaderProgramPool.Add(pShaderProgram);
    }

    int32_t MemoryManager::AllocateTexture(
            std::array<const uint8_t*, 6> pixels,
            uint32_t w,
            uint32_t h,
            VkFormat format,
            VkFilter filter,
            uint8_t mipLevels,
            bool cpuUsage)
    {
        EvoVulkan::Types::TextureLoadInfo info;
        info.width = w;
        info.height = h;
        info.format = format;
        info.mipLevels = mipLevels;
        info.cpuUsage = cpuUsage;
        info.filter = filter;
        info.pPool = m_pool;
        info.pAllocator = m_allocator;
        info.pDevice = m_device;
        info.pDescriptorManager = m_descriptorManager;
        info.pStagingBuffer = m_stagingBuffer;

        auto&& pTexture = EvoVulkan::Types::Texture::LoadCubeMap(info, pixels);
        if (!pTexture) {
            SR_ERROR("MemoryManager::AllocateTexture() : failed to load Evo Vulkan texture!");
            return SR_ID_INVALID;
        }

        return m_texturePool.Add(pTexture);
    }

    int32_t MemoryManager::AllocateTexture(
        SRTextureCreateInfo createInfo,
        VkFormat format,
        VkSamplerAddressMode addressMode,
        VkFilter filter)
    {
        SR_TRACY_ZONE;

        EvoVulkan::Types::TextureLoadInfo info;
        info.width = createInfo.width;
        info.height = createInfo.height;
        info.format = format;
        info.mipLevels = createInfo.mipLevels;
        info.arrayLayers = createInfo.arrayLayers;
        info.imageSize = createInfo.imageSize;
        info.preparedMipChain = createInfo.preparedMipChain;
        info.cpuUsage = createInfo.cpuUsage;
        info.filter = filter;
        info.addressMode = addressMode;
        info.pPool = m_pool;
        info.pAllocator = m_allocator;
        info.pDevice = m_device;
        info.pDescriptorManager = m_descriptorManager;
        info.pStagingBuffer = m_stagingBuffer;

        EvoVulkan::Types::Texture* pTexture = nullptr;

        if (createInfo.mipLevels == 0) {
            pTexture = EvoVulkan::Types::Texture::LoadAutoMip(info, createInfo.pData);
        }
        else if (createInfo.mipLevels == 1) {
            pTexture = EvoVulkan::Types::Texture::LoadWithoutMip(info, createInfo.pData);
        }
        else {
            pTexture = EvoVulkan::Types::Texture::Load(info, createInfo.pData);
        }

        if (!pTexture) {
            SR_ERROR("MemoryManager::AllocateTexture() : failed to load Evo Vulkan texture!");
            return SR_ID_INVALID;
        }

        if (createInfo.replaceId != SR_ID_INVALID) {
            m_kernel->WaitAllFences();
            delete m_texturePool.At(createInfo.replaceId);
            m_texturePool.At(createInfo.replaceId) = pTexture;
            return createInfo.replaceId;
        }
        return m_texturePool.Add(pTexture);
    }

    void MemoryManager::Free() {
        if ((!m_retiredBuffers.empty() || !m_retiredDescriptorSets.empty()) && m_kernel) {
            m_kernel->WaitDeviceIdle();
        }

        for (auto&& retired : m_retiredBuffers) {
            delete retired.pBuffer;
        }
        m_retiredBuffers.clear();

        for (auto&& reusable : m_reusableBuffers) {
            delete reusable.pBuffer;
        }
        m_reusableBuffers.clear();

        for (auto&& retired : m_retiredDescriptorSets) {
            if (!m_descriptorManager->FreeDescriptorSet(&retired.descriptorSet)) {
                SR_ERROR("MemoryManager::Free() : failed to free descriptor set!");
            }
        }
        m_retiredDescriptorSets.clear();

        if (m_stagingBuffer) {
            delete m_stagingBuffer;
            m_stagingBuffer = nullptr;
        }

        SRAssert2(m_fboPool.IsEmpty(), "FBOs are not empty!");
        SRAssert2(m_uboPool.IsEmpty(), "UBOs are not empty!");
        SRAssert2(m_iboPool.IsEmpty(), "IBOs are not empty!");
        SRAssert2(m_vboPool.IsEmpty(), "VBOs are not empty!");
        SRAssert2(m_texturePool.IsEmpty(), "Textures are not empty!");
        SRAssert2(m_descriptorSetPool.IsEmpty(), "Descriptor sets are not empty!");
        SRAssert2(m_shaderProgramPool.IsEmpty(), "Shaders are not empty!");
        SRAssert2(m_ssboPool.IsEmpty(), "SSBOs are not empty!");
        delete this;
    }

    bool MemoryManager::Initialize(EvoVulkan::Core::VulkanKernel *kernel) {
        SR_TRACY_ZONE;

        if (m_isInit) {
            return false;
        }

        m_kernel = kernel;
        m_descriptorManager = m_kernel->GetDescriptorManager();
        m_allocator = m_kernel->GetAllocator();
        m_device = m_kernel->GetDevice();
        m_pool = m_kernel->GetCmdPool();

        if (!m_stagingBuffer) {
            const uint64_t mb64 = 64ull * 1024ull * 1024ull;
            m_stagingBuffer = EvoVulkan::Types::VmaBuffer::Create(m_allocator, mb64);
            if (!m_stagingBuffer) {
                SR_ERROR("MemoryManager::Initialize() : failed to create staging buffer!");
                return false;
            }
        }

        if (!m_descriptorManager || !m_device || !m_pool) {
            SR_ERROR("MemoryManager::Initialize() : failed to get a (descriptor manager/device/cmd pool)!");
            return false;
        }

        m_isInit = true;
        return true;
    }

    int32_t MemoryManager::AllocateSSBO(uint32_t size, SSBOUsage usage) {
        SR_TRACY_ZONE;

        VmaMemoryUsage memoryUsage;

        switch (usage) {
            case SSBOUsage::CPUToGPU:
                memoryUsage = VMA_MEMORY_USAGE_CPU_TO_GPU;
                break;
            case SSBOUsage::GPUToCPU:
                memoryUsage = VMA_MEMORY_USAGE_GPU_TO_CPU;
                break;
            case SSBOUsage::AutoPreferDevice:
                memoryUsage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
                break;
            case SSBOUsage::AutoPreferHost:
                memoryUsage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
                break;
            case SSBOUsage::Auto:
                memoryUsage = VMA_MEMORY_USAGE_AUTO;
                break;
            case SSBOUsage::CPUCopy:
                memoryUsage = VMA_MEMORY_USAGE_CPU_COPY;
                break;;
            case SSBOUsage::GPUOnly:
                memoryUsage = VMA_MEMORY_USAGE_GPU_ONLY;
                break;
            case SSBOUsage::CPUOnly:
                memoryUsage = VMA_MEMORY_USAGE_CPU_ONLY;
                break;
            case SSBOUsage::GPULazyAlloc:
                memoryUsage = VMA_MEMORY_USAGE_GPU_LAZILY_ALLOCATED;
                break;
            case SSBOUsage::Unknown:
                memoryUsage = VMA_MEMORY_USAGE_UNKNOWN;
                break;
            default:
                SR_ERROR("MemoryManager::AllocateSSBO() : unknown usage!");
                return SR_ID_INVALID;
        }

        auto&& pBuffer = EvoVulkan::Types::VmaBuffer::Create(
            m_kernel->GetAllocator(),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            memoryUsage,
            size,
            /// TODO: я не уверен зачем это нужно
            VK_SHARING_MODE_EXCLUSIVE,
            static_cast<VkBufferCreateFlags>(0),
            /// TODO: я не уверен зачем это нужно
            //VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
            nullptr
        );

        if (!pBuffer) {
            SR_ERROR("MemoryManager::AllocateSSBO() : failed to create storage buffer object!");
            return SR_ID_INVALID;
        }

        return m_ssboPool.Add(pBuffer);
    }

    int32_t MemoryManager::AllocateTextureClone(int32_t noneTexture) {
        auto&& pTexture = m_texturePool.At(noneTexture);
        if (!pTexture) {
            SR_ERROR("MemoryManager::AllocateTextureClone() : failed to get texture by id: {}", noneTexture);
            return SR_ID_INVALID;
        }

        return m_texturePool.Add(pTexture->Clone());
    }
}
