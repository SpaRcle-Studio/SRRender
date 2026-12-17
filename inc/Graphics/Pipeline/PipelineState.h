//
// Created by Monika on 07.12.2022.
//

#ifndef SR_ENGINE_PIPELINE_STATE_H
#define SR_ENGINE_PIPELINE_STATE_H

#include <Graphics/Pipeline/PipelineType.h>
#include <Graphics/Pipeline/FrameBufferFeatures.h>
#include <Graphics/Pipeline/TextureHelper.h>
#include <Graphics/Types/Descriptors.h>
#include <Graphics/Types/Texture.h>

#include <Utils/FileSystem/Path.h>
#include <Utils/Math/Vector2.h>

namespace SR_GTYPES_NS {
    class Shader;
    class Camera;
    class Framebuffer;
}

namespace SR_GRAPH_NS {
    class RenderStrategy;

    struct SRFrameBufferCreateInfo {
        SR_UTILS_NS::StringAtom name;
        SR_MATH_NS::IVector2 size;
        SR_UTILS_NS::Vector<int32_t>* pFBO = nullptr;
        DepthLayer* pDepth = nullptr;
        SR_UTILS_NS::Vector<ColorLayer>* colors = nullptr;
        uint8_t sampleCount = 0;
        uint32_t layersCount = 0;
        uint32_t arrayLayersCount = 0;
        FrameBufferFeatures features;

    };

    struct SRTextureCreateInfo {
        SR_HTYPES_NS::Ref<SR_GTYPES_NS::Texture> pTexture;
        const uint8_t* pData = nullptr;
        ImageFormat format = ImageFormat::None;
        TextureFilter filter = TextureFilter::Unknown;
        TextureCompression compression = TextureCompression::None;
        AddressMode addressMode = AddressMode::Repeat;
        uint32_t width = 0;
        uint32_t height = 0;
        uint64_t imageSize = 0;
        uint8_t mipLevels = 0;
        /// 0 - обычная 2D-текстура; иначе массив (sampler2DArray): слои по height строк подряд в pData, без готовых мипов
        uint32_t arrayLayers = 0;
        bool alpha = false;
        bool preparedMipChain = false;
        bool cpuUsage = false;
        bool async = false;
        int32_t replaceId = SR_ID_INVALID;
    };

    struct SRCubeMapCreateInfo {
        std::array<const uint8_t*, 6> data = {};
        uint32_t width = 0;
        uint32_t height = 0;
        bool cpuUsage = false;
        ImageFormat format = ImageFormat::RGBA8_UNORM;
        uint8_t mipLevels = 0;
        TextureFilter filter = TextureFilter::LINEAR_MIPMAP_LINEAR;
        std::array<uint64_t, 6> faceSizes = {};
    };

    struct SRDescriptorUpdateInfo {
        DescriptorType descriptorType = DescriptorType::Unknown;
        uint32_t binding = 0;
        uint32_t ubo = 0;
    };

    using SRDescriptorUpdateInfos = std::initializer_list<SRDescriptorUpdateInfo>;

    struct PipelinePreInitInfo {
        uint32_t samplesCount = 0;
        SR_UTILS_NS::String appName;
        SR_UTILS_NS::String engineName;
        bool vsync = false;
        bool multisampling = false;
        SR_UTILS_NS::Path GLSLCompilerPath;
    };

    struct PipelineTextureCreateInfo {
        uint8_t* pData = nullptr;
        ImageFormat format = ImageFormat::Unknown;
        SR_MATH_NS::IVector2 size;
        TextureFilter filter = TextureFilter::Unknown;
        TextureCompression compression = TextureCompression::None;
        uint8_t mipLevels = 0;
        bool alpha = false;
        bool cpuUsage = false;
    };

    /// Состояние графического конвейера
    /// Сбрасывается каждый кадр
    struct PipelineState {
    public:
        using ShaderPtr = SR_GTYPES_NS::Shader*;
        using FramebufferPtr = SR_GTYPES_NS::Framebuffer*;

    public:
        ShaderPtr pShader = nullptr;
        FramebufferPtr pFrameBuffer = nullptr;

        bool hasRenderData = false;

        int32_t UBOId = SR_ID_INVALID;
        int32_t FBOId = SR_ID_INVALID;
        int32_t SSBOId = SR_ID_INVALID;
        int32_t IBOId = SR_ID_INVALID;
        int32_t VBOId = SR_ID_INVALID;
        int32_t descriptorSetId = SR_ID_INVALID;
        int32_t shaderId = SR_ID_INVALID;
        int32_t frameBufferId = SR_ID_INVALID;
        int32_t cmdBufferId = SR_ID_INVALID;

        uint32_t frameBufferLayer = 0;

        RenderStrategy* pRenderStrategy = nullptr;
        SR_GTYPES_NS::Camera* pCamera = nullptr;

        /// Количество вызовов Draw и подобное
        mutable uint32_t drawCalls = 0;
        /// Количество вершин, которые были отрисованы
        mutable uint32_t vertices = 0;
        /// Количество всех обращений к API в процессе отрисовки
        mutable uint32_t operations = 0;

        /// Объем данных, который был передан на видеокарту в процессе отрисовки
        mutable uint32_t transferredMemory = 0;
        /// Количество обращений по передаче данных
        mutable uint32_t transferredCount = 0;
        /// Объем выделенной памяти
        mutable uint32_t allocatedMemory = 0;

        mutable uint32_t usedTextures = 0;
        mutable uint32_t usedShaders = 0;

        /// Сколько было произведено выделений памяти
        mutable uint32_t allocations = 0;
        /// Сколько было произведено удалений памяти
        mutable uint32_t deletions = 0;

    };
}

#endif //SR_ENGINE_PIPELINE_STATE_H
