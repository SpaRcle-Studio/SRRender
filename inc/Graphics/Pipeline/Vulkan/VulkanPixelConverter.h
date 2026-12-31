//
// Created by Monika on 31.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_VULKAN_PIXEL_CONVERTER_H
#define SR_ENGINE_GRAPHICS_VULKAN_PIXEL_CONVERTER_H

#include <Graphics/macros.h>

#include <Utils/Math/Vector4.h>

#include <EvoVulkan/Memory/Allocator.h>

namespace SR_GRAPH_NS::VulkanTools {
    /// Каналы без normalized отдаются сырыми целыми значениями в порядке памяти (кроме упакованных форматов).
    /// Пиксели источника лежат плотно, без выравнивания строк
    bool ConvertPixelsToColors(VkFormat format, const void* pSource, SR_MATH_NS::FColor* pColors, uint64_t count, bool normalized);
}

#endif //SR_ENGINE_GRAPHICS_VULKAN_PIXEL_CONVERTER_H
