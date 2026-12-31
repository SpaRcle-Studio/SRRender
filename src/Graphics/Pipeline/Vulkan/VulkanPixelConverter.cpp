//
// Created by Monika on 31.12.2026.
//

#include <Graphics/macros.h>

#ifdef SR_USE_VULKAN

#include <Graphics/Pipeline/Vulkan/VulkanPixelConverter.h>

#include <EvoVulkan/Tools/VulkanTools.h>

namespace SR_GRAPH_NS::VulkanTools {
    /// Мантисса приведена к 10 битам, экспонента 31 (inf/NaN) не поддерживается
    static float_t UnpackSmallFloat(uint32_t exponent, uint32_t mantissa) {
        if (exponent == 0) {
            return static_cast<float_t>(mantissa) * (1.f / 16777216.f);
        }

        const uint32_t bits = ((exponent + 112u) << 23u) | (mantissa << 13u);
        float_t value = 0.f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    static float_t UnpackUnsignedFloat(uint32_t component, uint32_t mantissaBits) {
        const uint32_t exponent = component >> mantissaBits;
        const uint32_t mantissa = component & ((1u << mantissaBits) - 1u);
        if (exponent == 31u) {
            return mantissa ? std::numeric_limits<float_t>::quiet_NaN() : std::numeric_limits<float_t>::infinity();
        }
        return UnpackSmallFloat(exponent, mantissa << (10u - mantissaBits));
    }

    static float_t UnpackHalfFloat(uint16_t half) {
        const uint32_t exponent = (half >> 10u) & 31u;
        const float_t value = exponent == 31u ? 1.f : UnpackSmallFloat(exponent, half & 1023u);
        return half & 0x8000u ? -value : value;
    }

    static void ConvertPackedFloatPixels(const uint32_t* pValues, SR_MATH_NS::FColor* pColors, uint64_t count) {
        for (uint64_t i = 0; i < count; ++i) {
            const uint32_t value = pValues[i];
            float_t* pColor = pColors[i].coord;
            pColor[0] = UnpackUnsignedFloat(value & 2047u, 6u);
            pColor[1] = UnpackUnsignedFloat((value >> 11u) & 2047u, 6u);
            pColor[2] = UnpackUnsignedFloat(value >> 22u, 5u);
            pColor[3] = 1.f;
        }
    }

    static void ConvertPackedUnormPixels(const uint32_t* pValues, SR_MATH_NS::FColor* pColors, uint64_t count, bool redFirst, bool normalized) {
        const uint32_t redShift = redFirst ? 0u : 20u;
        const uint32_t blueShift = redFirst ? 20u : 0u;
        const float_t colorMaximum = normalized ? 1023.f : 1.f;
        const float_t alphaMaximum = normalized ? 3.f : 1.f;

        for (uint64_t i = 0; i < count; ++i) {
            const uint32_t value = pValues[i];
            float_t* pColor = pColors[i].coord;
            pColor[0] = static_cast<float_t>((value >> redShift) & 1023u) / colorMaximum;
            pColor[1] = static_cast<float_t>((value >> 10u) & 1023u) / colorMaximum;
            pColor[2] = static_cast<float_t>((value >> blueShift) & 1023u) / colorMaximum;
            pColor[3] = static_cast<float_t>(value >> 30u) / alphaMaximum;
        }
    }

    static void ConvertHalfFloatPixels(const uint16_t* pValues, SR_MATH_NS::FColor* pColors, uint64_t count, uint32_t channels) {
        for (uint64_t i = 0; i < count; ++i, pValues += channels) {
            float_t* pColor = pColors[i].coord;
            pColor[0] = UnpackHalfFloat(pValues[0]);
            pColor[1] = channels > 1 ? UnpackHalfFloat(pValues[1]) : 0.f;
            pColor[2] = channels > 2 ? UnpackHalfFloat(pValues[2]) : 0.f;
            pColor[3] = channels > 3 ? UnpackHalfFloat(pValues[3]) : 1.f;
        }
    }

    static void ConvertFloatPixels(const float_t* pValues, SR_MATH_NS::FColor* pColors, uint64_t count, uint32_t channels) {
        if (channels == 4) {
            std::memcpy(pColors, pValues, count * sizeof(SR_MATH_NS::FColor));
            return;
        }

        for (uint64_t i = 0; i < count; ++i, pValues += channels) {
            float_t* pColor = pColors[i].coord;
            pColor[0] = pValues[0];
            pColor[1] = channels > 1 ? pValues[1] : 0.f;
            pColor[2] = channels > 2 ? pValues[2] : 0.f;
            pColor[3] = 1.f;
        }
    }

    template<uint32_t Channels, typename T> static void ConvertRawPixels(const T* pValues, SR_MATH_NS::FColor* pColors, uint64_t count) {
        for (uint64_t i = 0; i < count; ++i, pValues += Channels) {
            float_t* pColor = pColors[i].coord;
            pColor[0] = static_cast<float_t>(pValues[0]);

            if constexpr (Channels > 1) {
                pColor[1] = static_cast<float_t>(pValues[1]);
            }
            else {
                pColor[1] = 0.f;
            }

            if constexpr (Channels > 2) {
                pColor[2] = static_cast<float_t>(pValues[2]);
            }
            else {
                pColor[2] = 0.f;
            }

            if constexpr (Channels > 3) {
                pColor[3] = static_cast<float_t>(pValues[3]);
            }
            else {
                pColor[3] = 255.f;
            }
        }
    }

    template<uint32_t Channels, typename T> static void ConvertNormalizedPixels(const T* pValues, SR_MATH_NS::FColor* pColors, uint64_t count, bool blueFirst) {
        /// 32-битный максимум не представим в float_t точно
        using Real = std::conditional_t<sizeof(T) <= sizeof(uint16_t), float_t, double_t>;
        constexpr Real maximum = static_cast<Real>(std::numeric_limits<T>::max());

        const uint32_t redIndex = blueFirst ? 2u : 0u;
        const uint32_t blueIndex = blueFirst ? 0u : 2u;

        for (uint64_t i = 0; i < count; ++i, pValues += Channels) {
            float_t* pColor = pColors[i].coord;

            if constexpr (Channels > 2) {
                pColor[0] = static_cast<float_t>(static_cast<Real>(pValues[redIndex]) / maximum);
                pColor[2] = static_cast<float_t>(static_cast<Real>(pValues[blueIndex]) / maximum);
            }
            else {
                pColor[0] = static_cast<float_t>(static_cast<Real>(pValues[0]) / maximum);
                pColor[2] = 0.f;
            }

            if constexpr (Channels > 1) {
                pColor[1] = static_cast<float_t>(static_cast<Real>(pValues[1]) / maximum);
            }
            else {
                pColor[1] = 0.f;
            }

            if constexpr (Channels > 3) {
                pColor[3] = static_cast<float_t>(static_cast<Real>(pValues[3]) / maximum);
            }
            else {
                pColor[3] = 1.f;
            }
        }
    }

    template<uint32_t Channels, typename T> static void ConvertIntegerPixels(const T* pValues, SR_MATH_NS::FColor* pColors, uint64_t count, bool blueFirst, bool normalized) {
        if (normalized) {
            ConvertNormalizedPixels<Channels>(pValues, pColors, count, blueFirst);
        }
        else {
            ConvertRawPixels<Channels>(pValues, pColors, count);
        }
    }

    template<typename T> static bool ConvertIntegerPixels(const void* pSource, SR_MATH_NS::FColor* pColors, uint64_t count, uint32_t channels, bool blueFirst, bool normalized) {
        auto&& pValues = static_cast<const T*>(pSource);
        switch (channels) {
            case 1: ConvertIntegerPixels<1>(pValues, pColors, count, blueFirst, normalized); return true;
            case 2: ConvertIntegerPixels<2>(pValues, pColors, count, blueFirst, normalized); return true;
            case 3: ConvertIntegerPixels<3>(pValues, pColors, count, blueFirst, normalized); return true;
            case 4: ConvertIntegerPixels<4>(pValues, pColors, count, blueFirst, normalized); return true;
            default: return false;
        }
    }

    static uint32_t GetPixelStride(VkFormat format) {
        switch (format) {
            case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
            case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
                return sizeof(uint32_t);
            default:
                return static_cast<uint32_t>(EvoVulkan::Tools::GetPixelChannelsCount(format)) * EvoVulkan::Tools::GetPixelTypeSize(format);
        }
    }

    static bool ConvertPixelBlock(VkFormat format, const void* pSource, SR_MATH_NS::FColor* pColors, uint64_t count, bool normalized) {
        switch (format) {
            case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
            case VK_FORMAT_A2R10G10B10_UNORM_PACK32:
                ConvertPackedUnormPixels(static_cast<const uint32_t*>(pSource), pColors, count, format == VK_FORMAT_A2B10G10R10_UNORM_PACK32, normalized);
                return true;
            case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
                ConvertPackedFloatPixels(static_cast<const uint32_t*>(pSource), pColors, count);
                return true;
            default:
                break;
        }

        const uint32_t channels = EvoVulkan::Tools::GetPixelChannelsCount(format);

        if (normalized) {
            switch (format) {
                case VK_FORMAT_R16_SFLOAT:
                case VK_FORMAT_R16G16_SFLOAT:
                case VK_FORMAT_R16G16B16_SFLOAT:
                case VK_FORMAT_R16G16B16A16_SFLOAT:
                    ConvertHalfFloatPixels(static_cast<const uint16_t*>(pSource), pColors, count, channels);
                    return true;
                case VK_FORMAT_R32_SFLOAT:
                case VK_FORMAT_R32G32_SFLOAT:
                case VK_FORMAT_R32G32B32_SFLOAT:
                case VK_FORMAT_R32G32B32A32_SFLOAT:
                    ConvertFloatPixels(static_cast<const float_t*>(pSource), pColors, count, channels);
                    return true;
                default:
                    break;
            }
        }

        const bool blueFirst = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB ||
            format == VK_FORMAT_B8G8R8_UNORM || format == VK_FORMAT_B8G8R8_SRGB;

        switch (EvoVulkan::Tools::GetPixelTypeSize(format)) {
            case 1: return ConvertIntegerPixels<uint8_t>(pSource, pColors, count, channels, blueFirst, normalized);
            case 2: return ConvertIntegerPixels<uint16_t>(pSource, pColors, count, channels, blueFirst, normalized);
            case 4: return ConvertIntegerPixels<uint32_t>(pSource, pColors, count, channels, blueFirst, normalized);
            case 8: return ConvertIntegerPixels<uint64_t>(pSource, pColors, count, channels, blueFirst, normalized);
            default: return false;
        }
    }

    bool ConvertPixelsToColors(VkFormat format, const void* pSource, SR_MATH_NS::FColor* pColors, uint64_t count, bool normalized) {
        SR_TRACY_ZONE;

        constexpr uint64_t minBlockSize = 16384;
        constexpr uint64_t maxBlocksCount = 64;

        if (count <= minBlockSize) {
            return ConvertPixelBlock(format, pSource, pColors, count, normalized);
        }

        const uint32_t pixelStride = GetPixelStride(format);
        if (pixelStride == 0) {
            return false;
        }

        const uint64_t blockSize = SR_MAX(minBlockSize, (count + maxBlocksCount - 1) / maxBlocksCount);
        const uint64_t blocksCount = (count + blockSize - 1) / blockSize;

        std::array<uint64_t, maxBlocksCount> offsets = { };
        for (uint64_t i = 0; i < blocksCount; ++i) {
            offsets[i] = i * blockSize;
        }

        std::atomic<bool> isConverted = true;
        SR_UTILS_NS::ForEach<SR_UTILS_NS::ExecutionPolicy::Par>(offsets.begin(), offsets.begin() + blocksCount, [&](uint64_t offset) {
            const void* pBlock = static_cast<const uint8_t*>(pSource) + offset * pixelStride;
            if (!ConvertPixelBlock(format, pBlock, pColors + offset, SR_MIN(blockSize, count - offset), normalized)) {
                isConverted = false;
            }
        });

        return isConverted;
    }
}

#endif //SR_USE_VULKAN
