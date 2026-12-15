//
// Created by Nikita on 03.12.2020.
//

#ifndef SR_GRAPHICS_TEXTURE_LOADER_H
#define SR_GRAPHICS_TEXTURE_LOADER_H

#include <Graphics/Utils/ImageMetaInfo.h>

#include <Utils/Types/RefObject.h>
#include <Utils/Types/Function.h>
#include <Utils/FileSystem/Path.h>

namespace SR_GRAPH_NS {
    struct TextureSourceInfo {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t channels = 0;
        bool hdr = false;
        bool sixteenBit = false;
    };

    class TextureData final : public SR_HTYPES_NS::RefObject<TextureData>, SR_UTILS_NS::NonCopyable {
        using Super = SR_HTYPES_NS::RefObject<TextureData>;
        using DeleterFn = SR_HTYPES_NS::Function<void(uint8_t*)>;
    private:
        TextureData();

    public:
        ~TextureData();

    public:
        static TextureData::Ptr Create(uint32_t width, uint32_t height, uint8_t* pData, DeleterFn&& deleter, TextureLoadInfo info);
        static TextureData::Ptr CreateEmpty();

        void SetData(uint32_t width, uint32_t height, uint8_t* pData, DeleterFn&& deleter, TextureLoadInfo info);

        SR_NODISCARD bool Save(const SR_UTILS_NS::Path& path) const;

    public:
        SR_NODISCARD SR_MATH_NS::UVector2 GetSize() const { return { m_width, m_height }; }
        SR_NODISCARD uint32_t GetWidth() const { return m_width; }
        SR_NODISCARD uint32_t GetHeight() const { return m_height; }
        SR_NODISCARD uint8_t GetChannels() const;
        SR_NODISCARD const uint8_t* GetData() const { return m_data; }
        SR_NODISCARD uint8_t* GetDataMutable() { return m_data; }
        SR_NODISCARD uint32_t GetNumberOfBytes() const;
        SR_NODISCARD SR_UTILS_NS::Path GetPath() const { return m_path; }
        SR_NODISCARD const TextureLoadInfo& GetInfo() const { return m_info; }

        void SetPath(const SR_UTILS_NS::Path& path) { m_path = path; }

    private:
        uint32_t m_width = 0;
        uint32_t m_height = 0;
        uint8_t* m_data = nullptr;
        SR_UTILS_NS::Path m_path;
        TextureLoadInfo m_info;
        DeleterFn m_deleter;
    };

    class SR_GRAPHICS_DLL_API TextureLoader {
    public:
        TextureLoader() = delete;
        TextureLoader(const TextureLoader&) = delete;
        TextureLoader(TextureLoader&&) = delete;
        ~TextureLoader() = delete;

    public:
        static TextureData::Ptr Load(const SR_UTILS_NS::Path& path, TextureLoadInfo info);
        static TextureData::Ptr LoadFromMemory(const SR_UTILS_NS::String& data, const ImageMetaInfo& meta);
        static bool ReadSourceInfo(SR_UTILS_NS::StringView bytes, TextureSourceInfo& info);
        static bool DecodeSource(SR_UTILS_NS::StringView bytes, TextureSourceInfo& info, SR_UTILS_NS::Vector<float_t>& pixels);
        static SR_UTILS_NS::String EncodeRgbPng(const uint8_t* pPixels, uint32_t width, uint32_t height);
        static SR_UTILS_NS::String EncodeRgbaPng(const uint8_t* pPixels, uint32_t width, uint32_t height);

        /// Большие буферы пикселей: в отладочной CRT - мимо malloc, который заполняет блок под общей блокировкой кучи
        static uint8_t* AllocatePixels(uint64_t size);
        static void FreePixels(uint8_t* pPixels);

        static bool Free(uint8_t* data, TextureLoadMode mode);
        static uint8_t* LoadRaw(SR_UTILS_NS::StringView buffer, uint32_t& width, uint32_t& height, uint8_t& channels, const SR_UTILS_NS::Path& path, TextureLoadMode mode);
        static int GetAlignedChannels(ImageFormat format);
        static bool IsAllowedChannelsCount(uint8_t channels);

    private:
        static TextureData::Ptr LoadSource(const SR_UTILS_NS::Path& path, SR_UTILS_NS::StringView bytes, TextureLoadInfo info);
        static TextureData::Ptr LoadPrepared(const SR_UTILS_NS::Path& path, const TextureLoadInfo& info);
        static TextureData::Ptr LoadHalf(SR_UTILS_NS::StringView bytes, TextureLoadInfo info);
        /// RGBA8 -> первый или первые два канала
        static void PackChannels(const uint8_t* pSource, uint8_t* pTarget, uint64_t pixelCount, uint8_t channels);

    };
}

#endif //SR_GRAPHICS_TEXTURE_LOADER_H
