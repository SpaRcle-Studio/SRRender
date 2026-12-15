//
// Created by Nikita on 17.11.2020.
//

#ifndef SR_ENGINE_TEXTURE_H
#define SR_ENGINE_TEXTURE_H

#include <Graphics/Utils/ImageMetaInfo.h>
#include <Graphics/Memory/IGraphicsResource.h>

#include <Utils/Resources/IResource.h>
#include <Utils/Types/Optional.h>

namespace SR_GRAPH_NS {
    class TextureLoader;
    class RenderContext;
    class Render;
    class TextureData;
    class FontAsset;
}

namespace SR_GTYPES_NS {
    class TextureImpl;

    struct SR_GRAPHICS_DLL_API TextureArrayLayer : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        /// @property
        SR_UTILS_NS::Path path;
        /// @property @tooltip(Множитель цвета в линейном пространстве, применяется при загрузке; результат выше 1 обрезается)
        SR_MATH_NS::FVector3 color = SR_MATH_NS::FVector3(1.f);
    };

    /// Содержимое файла .srtexarray - массива текстур (sampler2DArray). Слои одного размера, без готовых мипов и сжатия;
    /// формат, фильтр и мипы берутся из .meta самого файла массива, а не слоёв
    struct SR_GRAPHICS_DLL_API TextureArrayDescription : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        /// @property
        SR_UTILS_NS::Vector<TextureArrayLayer> layers;
    };

    /// @extension(png, jpg, jpeg, tga, bmp, hdr, srtexarray)
    class SR_GRAPHICS_DLL_API Texture : public SR_UTILS_NS::IResource, public Memory::IGraphicsResource {
        SR_CLASS()
        friend class TextureImpl;
        friend class ::SR_GRAPH_NS::TextureLoader;
    public:
        using Ptr = SR_HTYPES_NS::Ref<Texture>;

    public:
        Texture();
        ~Texture() override;

    public:
        static Texture::Ptr LoadFromMemory(const SR_UTILS_NS::String& data, const ImageMetaInfo& config);
        /// Массив из одного слоя - заглушка для sampler2DArray
        static Texture::Ptr LoadArrayFromMemory(const SR_UTILS_NS::String& data, const ImageMetaInfo& config);

    public:
        SR_NODISCARD SR_MATH_NS::FRect GetBorder() const noexcept;
        SR_NODISCARD float_t GetPPU() const noexcept;
        SR_NODISCARD uint32_t GetWidth() const noexcept;
        /// У массива - высота одного слоя
        SR_NODISCARD uint32_t GetHeight() const noexcept;
        SR_NODISCARD bool IsArray() const noexcept { return m_arrayLayers > 0; }
        SR_NODISCARD uint32_t GetArrayLayers() const noexcept { return m_arrayLayers; }
        SR_NODISCARD uint32_t GetChannels() const noexcept;
        SR_NODISCARD int32_t GetId() noexcept;
        SR_NODISCARD void* GetDescriptor();
        SR_NODISCARD SR_UTILS_NS::Path GetAssociatedPath() const override;
        SR_NODISCARD const ImageMetaInfo& GetImageMetaInfo() const noexcept { return m_imageMetaInfo; }

        SR_NODISCARD bool IsAllowedToRevive() const override { return true; }

        /// @method @evaluate
        SR_NODISCARD bool CanBeUsed() const;

        void FreeVMemory() override;
        void SetImageMetaInfo(const ImageMetaInfo& meta);
        void PrepareFrame();
        void OnAsyncCalculated();

    protected:
        bool Unload() override;
        bool Load() override;

    private:
        bool Calculate();
        void FreeTextureData();
        void SetImageMetaInfoInternal(const ImageMetaInfo& meta);
        void OnAsyncLoaded(SR_HTYPES_NS::Ref<TextureData>&& pTextureData, uint32_t arrayLayers);

    public:
        /// Слои .srtexarray друг под другом в одних данных (высота - слой × число слоёв). nullptr - ошибка
        SR_NODISCARD static SR_HTYPES_NS::Ref<TextureData> LoadArrayLayers(const SR_UTILS_NS::Path& path, const TextureLoadInfo& info, uint32_t& layers);

    private:
        /// TextureArrayLayer::color: множитель RGB в линейном пространстве (RGBA8_SRGB декодируется и кодируется обратно)
        static void TintArrayLayer(uint8_t* pPixels, uint64_t size, const TextureLoadInfo& info, const SR_MATH_NS::FVector3& color);

    private:
        SR_HTYPES_NS::Ref<TextureData> m_textureData;
        /// 0 - обычная 2D-текстура
        std::atomic<uint32_t> m_arrayLayers = 0;

        SR_UTILS_NS::RawPointerHolder<TextureImpl> m_impl;
        int32_t m_id = SR_ID_INVALID;

        std::atomic<bool> m_hasErrors = false;
        std::atomic<bool> m_isDirty = true;

        SR_UTILS_NS::Optional<uint64_t> m_syncLoadTaskId;

        ImageFormat m_format = ImageFormat::Unknown;
        ImageMetaInfo m_imageMetaInfo;
        ImageMetaInfo m_activeImageMetaInfo;

    };
}

#endif //SR_ENGINE_TEXTURE_H
